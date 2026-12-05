/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "turretsink.h"
#include "_map.h"
#include "_rules.h"
#include "_weapon.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "ccfile.h"
#include "cell.h"
#include "data.h"
#include "globals.h"
#include "goptions.h"
#include "gpumaterial.h"
#include "house.h"
#include "houstype.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "shapeset.h"
#include "weapon.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>


namespace
{
	using namespace TurretSinkLogic;

	// Its own copy of a type's build-up art for one theater (the game frees its copy after use).
	struct BuildupCopy
	{
		int Theater = -1;
		ShapeSet const * Shape = nullptr;	// Null when the file was missing or did not fit the profile.
	};

	struct TypeData
	{
		signed char State = -1;				// -1 not looked at, 0 not a sinking turret, 1 a sinking turret.
		/*
		 * One copy per theater, loaded the first time it is drawn there and kept for the session. A copy is never
		 * freed: pointer-keyed caches (lamps, materials) may still hold its address, and a theater change only
		 * picks an existing copy again, so memory stays at one copy per theater played (a few kilobytes each).
		 */
		std::vector<BuildupCopy> Buildups;
	};

	struct Entry
	{
		BuildingClass const * Object = nullptr;
		float Sink = 0.0f;
		double Last = -1.0;			// Game seconds of the last update.
		double LastBusy = -1.0e9;	// Game seconds when an enemy was last near, it had a target or was damaged.
		int ScanFrame = -1;
		bool EnemyNear = false;
	};

	constexpr double SEEN_GAP = 0.5;		// Not updated for longer than this: it was out of view, so it takes its state at once.
	constexpr double PRUNE_EVERY = 10.0;
	constexpr double PRUNE_AFTER = 5.0;

	std::vector<TypeData> _Types;
	std::unordered_map<int, Entry> _Entries;
	double _LastPrune = 0.0;
	Profile _Profile = Profile_NALASR();
	int _Foot = -2;			// Turret foot line below the draw point (screen pixels at zoom 1).
	float _Force = -1.0f;


	double Clock(void)
	{
		return((static_cast<double>(Frame) - 1.0 + std::clamp(static_cast<double>(RenderInterp::Alpha()), 0.0, 1.0)) / TICKS_PER_SECOND);
	}


	TypeData * Type_Data(BuildingTypeClass const * type)
	{
		if (type == nullptr || type->HeapID < 0) {
			return nullptr;
		}
		size_t const index = static_cast<size_t>(type->HeapID);
		if (index >= _Types.size()) {
			_Types.resize(index + 1);
		}
		TypeData & data = _Types[index];
		if (data.State < 0) {
			// The Nod Laser Turret's art: a voxel turret on a pylon whose build-up raises it out of a plate.
			bool const art = _stricmp(type->Graphic_Name(), "NALASR") == 0 || _stricmp(type->IniName, "NALASR") == 0;
			data.State = (art && type->IsTurretAnimAVoxel && !type->BuildupFilename.empty()) ? 1 : 0;
		}
		return(&data);
	}


	ShapeSet const * Buildup_Shape(BuildingTypeClass const * type, TypeData & data)
	{
		if (Scen == nullptr) {
			return(nullptr);
		}
		int const theater = static_cast<int>(Scen->Theater);
		for (BuildupCopy const & copy : data.Buildups) {
			if (copy.Theater == theater) {
				return(copy.Shape);
			}
		}
		BuildupCopy copy;
		copy.Theater = theater;
		char fullname[MAX_PATH];
		_makepath(fullname, NULL, NULL, type->BuildupFilename, ".SHP");
		type->Theater_Naming_Convention(fullname, Scen->Theater);
		CCFileClass file(fullname);
		if (file.Is_Available()) {
			ShapeSet const * shape = static_cast<ShapeSet const *>(Load_Alloc_Data(file));
			if (shape != nullptr && shape->Get_Count() >= 2 * (_Profile.UpFrame + 1)) {
				GpuMaterial_On_Shp_Retrieved(fullname, shape);
				copy.Shape = shape;
			} else if (shape != nullptr) {
				delete [] (char *)shape;	// Not the art the profile is for: never handed out, so freed at once.
			}
		}
		data.Buildups.push_back(copy);
		return(copy.Shape);
	}


	bool Is_Threat(ObjectClass const * object, HouseClass const * owner)
	{
		if (object == nullptr || !object->Is_Techno() || object->RTTI == RTTI_BUILDING || object->IsInLimbo || object->Strength <= 0) {
			return(false);
		}
		TechnoClass const * techno = static_cast<TechnoClass const *>(object);
		if (techno->House == nullptr || techno->House->Class == nullptr || owner->Is_Ally(techno->House) || techno->House->Class->IsMultiplayPassive) {
			return(false);
		}
		// A unit it cannot see does not raise it: a cloaked one rises it only once it uncloaks (then it is a target).
		if (techno->Cloak == CLOAKED || techno->HeightAGL < -4) {
			return(false);
		}
		/*
		 * Nor does one the local player cannot see: the rise must not show where a hidden unit stands, whoever owns
		 * the turret. A unit under the shroud, or under the fog of war when it is on, is not counted (the apparent
		 * shroud and fog, as drawn for the local player; an observer sees everything on the map).
		 */
		Coord const at = techno->PositionCoord;
		if (Map.Is_Shrouded_Apparent(at)) {
			return(false);
		}
		return(Scen == nullptr || !Scen->Special.IsFogOfWar || !Map.Is_Fogged_Apparent(at));
	}


	bool Enemy_Near(BuildingClass const * building)
	{
		HouseClass const * owner = building->House;
		if (owner == nullptr) {
			return(false);
		}
		int range = 0;
		WeaponDataStruct const * weapon = building->Get_Class_Weapon_Data(0);
		if (weapon != nullptr && weapon->Weapon != nullptr) {
			range = weapon->Weapon->Range;
		}
		int const radius = Watch_Radius(building->Class->SightRange, range);
		Cell const centre = building->Center_Coord().As_Cell();
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				if (dx * dx + dy * dy > radius * radius) {
					continue;
				}
				Cell const at(static_cast<int>(centre.X) + dx, static_cast<int>(centre.Y) + dy);
				if (!Map.In_Radar(at)) {
					continue;
				}
				CellClass const & cell = Map[at];
				for (int bridge = 0; bridge < 2; bridge++) {
					for (ObjectClass const * object = cell.Cell_Occupier(bridge != 0); object != nullptr; object = object->Next) {
						if (Is_Threat(object, owner)) {
							return(true);
						}
					}
				}
			}
		}
		return(false);
	}


	void Prune(double now)
	{
		if (now >= _LastPrune && now - _LastPrune < PRUNE_EVERY) {
			return;
		}
		_LastPrune = now;
		for (auto it = _Entries.begin(); it != _Entries.end(); ) {
			if (now < it->second.Last || now - it->second.Last > PRUNE_AFTER) {
				it = _Entries.erase(it);
			} else {
				++it;
			}
		}
	}


	Entry const * Find(BuildingClass const * building)
	{
		auto it = _Entries.find(building->ID);
		if (it == _Entries.end() || it->second.Object != building) {
			return(nullptr);
		}
		return(&it->second);
	}
}


bool TurretSink::Applies(BuildingClass const * building)
{
	if (!Options.SinkingLaserTurrets || building == nullptr || building->Class == nullptr || Backend_Get_Visual_Mode() == VISUAL_MODE_CLASSIC_1999) {
		return(false);
	}
	TypeData const * data = Type_Data(building->Class);
	return(data != nullptr && data->State == 1);
}


void TurretSink::Update(BuildingClass const * building)
{
	if (!Applies(building)) {
		return;
	}
	double const now = Clock();
	Prune(now);

	Entry & entry = _Entries[building->ID];
	bool const fresh = entry.Object != building;
	if (fresh) {
		entry = Entry();
		entry.Object = building;
	}
	double const dt = entry.Last < 0.0 ? 0.0 : now - entry.Last;
	bool const unseen = fresh || dt > SEEN_GAP || dt < -1.0;
	entry.Last = now;

	if (_Force >= 0.0f) {
		entry.Sink = _Force;
		return;
	}

	MissionType const mission = building->Get_Mission();
	bool const constructing = (building->BState == BSTATE_CONSTRUCTION && mission != MISSION_DECONSTRUCTION)
		|| building->CurrentMission == MISSION_CONSTRUCTION || building->MissionQueue == MISSION_CONSTRUCTION;
	if (constructing) {
		// It finishes raised and stays up for the idle time before it first sinks.
		entry.Sink = 0.0f;
		entry.LastBusy = now;
		return;
	}

	if (unseen || Scan_Due(Frame, entry.ScanFrame)) {
		// Turrets coming into view together are spread over the scan frames by ID.
		entry.ScanFrame = unseen ? Scan_First(Frame, static_cast<unsigned>(building->ID)) : Frame;
		entry.EnemyNear = Enemy_Near(building);
	}

	bool const held = mission == MISSION_DECONSTRUCTION || building->Strength <= 0 || building->IsInLimbo || building->Lights_Dark();
	bool const damaged = building->HealthRatio <= Rule->ConditionYellow;
	bool const has_target = building->TarCom != nullptr;
	if (damaged || has_target || entry.EnemyNear) {
		entry.LastBusy = now;
	}
	Want const want = Choose(held, damaged, has_target, entry.EnemyNear, static_cast<float>(now - entry.LastBusy));

	if (unseen) {
		// Out of view it has long reached what it wants: no animation is shown for it.
		if (want == WANT_DOWN) {
			entry.Sink = 1.0f;
		} else if (want != WANT_HOLD) {
			entry.Sink = 0.0f;
		}
		return;
	}
	entry.Sink = Step(entry.Sink, want, static_cast<float>(std::max(dt, 0.0)));
}


TurretSinkLogic::Pose TurretSink::Pose(BuildingClass const * building)
{
	if (!Applies(building)) {
		return(TurretSinkLogic::Pose());
	}
	Entry const * entry = Find(building);
	if (entry == nullptr) {
		return(TurretSinkLogic::Pose());
	}
	return(Pose_For(entry->Sink, _Profile));
}


bool TurretSink::Body(BuildingClass const * building, ShapeSet const *& shape, int & frame)
{
	TurretSinkLogic::Pose const pose = Pose(building);
	if (pose.BodyFrame < 0) {
		return(false);
	}
	if (building->BState == BSTATE_CONSTRUCTION) {
		if (building->Get_Mission() != MISSION_DECONSTRUCTION) {
			return(false);
		}
		// The sale's own build-up frames run (the game's copy): a lowered turret waits at its frame until they pass it.
		int const sale = Sale_Frame(frame, pose);
		bool const changed = sale != frame;
		frame = sale;
		return(changed);
	}
	/*
	 * Idle, or sold but the sale's frames have not begun: Do_MISSION_DECONSTRUCTION spends a tick or more (INITIAL,
	 * then HOLDING while the crew leaves) on the raised body before Begin_Mode(BSTATE_CONSTRUCTION). The lowered frame
	 * is drawn from the kept copy all the while, so the sold turret never pops up.
	 */
	TypeData * data = Type_Data(building->Class);
	ShapeSet const * buildup = (data != nullptr) ? Buildup_Shape(building->Class, *data) : nullptr;
	if (buildup == nullptr) {
		return(false);
	}
	shape = buildup;
	frame = pose.BodyFrame;
	return(true);
}


int TurretSink::Turret_Foot(BuildingClass const *)
{
	return(_Foot);
}


void TurretSink::Clear(void)
{
	_Entries.clear();
	_LastPrune = 0.0;
}


void TurretSink::Bench_Tune(int turret_pixels, int foot)
{
	_Profile.TurretPixels = std::clamp(turret_pixels, 1, 64);
	_Foot = std::clamp(foot, -64, 64);
}


void TurretSink::Bench_Force(float sink)
{
	_Force = sink < 0.0f ? -1.0f : TurretSinkLogic::Clamp01(sink);
}
