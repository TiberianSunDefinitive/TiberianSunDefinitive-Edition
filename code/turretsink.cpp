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
#include "_tactica.h"
#include "_weapon.h"
#include "bgfxbackend.h"
#include "building.h"
#include "building3d.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "hdpictures.h"
#include "house.h"
#include "houstype.h"
#include "laser.h"
#include "meshrigs.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "shapeset.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "voxel.h"
#include "weapon.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>


namespace
{
	using namespace TurretSinkLogic;

	struct TypeData
	{
		signed char State = -1;				// -1 not looked at, 0 not a sinking turret, 1 a sinking turret.
		int Theater = -1;					// The theater the pictures of the lift were looked up for; -1 none yet.
		ShapeSet const * Rise = nullptr;	// The body on the lift and its gun: both, or neither (see Find_Pictures).
		ShapeSet const * Gun = nullptr;
	};

	struct Entry
	{
		BuildingClass const * Object = nullptr;
		float Sink = 0.0f;
		Aim Look;					// Where the gun with a picture of its own looks when it is up.
		float Offset = 0.0f;		// What that heading has more than the game's, as its last target left it.
		AbstractClass const * Target = nullptr;	// What it aims at: compared, never read.
		bool Reached = false;		// The game's turret has come to its aim at it (Line_Heading).
		float Turn = 0.0f;			// Its way there from where it folds (Gun_Turn).
		bool Late = false;			// It was kept on a beam and has not caught up with the game's turret yet.
		Coord Stand;				// The building's draw point,
		Point2D Place;				// and the middle of the gun's picture from there, in pixels.
		bool Lifted = false;		// The gun has a picture of its own, or it is a 3D model.
		bool Modeled = false;		// It is a 3D model.
		double Last = -1.0;			// Game seconds of the last update.
		double LastBusy = -1.0e9;	// Game seconds when an enemy was last near, it had a target or was damaged.
		int ScanFrame = -1;
		bool EnemyNear = false;
		bool Held = false;			// Its weapon was off at the last update, so it stays where it was (Is_Forgotten).
	};

	constexpr double SEEN_GAP = 0.5;		// Not updated for longer than this: it was out of view, so it takes its state at once.
	constexpr double PRUNE_EVERY = 10.0;
	constexpr int GUN_LEAD = 3;				// Rows of depth the gun is in front of its body: less than a structure standing in front of both is.
	constexpr int Z_SHAPE_AT_POINT = 8;		// Rows the building z-shape brings a body nearer by at its draw point.

	std::vector<TypeData> _Types;
	bool _Found = false;		// The pictures of every type's lift were looked up for this scenario.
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


	// Its own copy of the build-up, because the game frees its copy after use. Always the 1999 art.
	ShapeSet const * Buildup_Shape(BuildingTypeClass const * type)
	{
		if (Scen == nullptr) {
			return(nullptr);
		}
		return(HdPictures::Kept(HdPictures::Theater_File(*type, std::string(type->BuildupFilename.c_str()), Scen->Theater), [](ShapeSet const * shape, size_t) {
			return(shape->Get_Count() >= 2 * (_Profile.UpFrame + 1));
		}));
	}


	/*
	 * Looks up the pictures of a type's lift, once per theater. They are used whole or not at all: the raised body, the rise
	 * set and the gun, each with its true-colour twin. When one is missing the turret stays 1999 whole, its body too.
	 */
	void Find_Pictures(BuildingTypeClass const * type, TypeData & data)
	{
		if (Scen == nullptr || data.Theater == static_cast<int>(Scen->Theater)) {
			return;
		}
		TheaterType const theater = Scen->Theater;
		data.Theater = static_cast<int>(theater);
		data.Rise = nullptr;
		data.Gun = nullptr;

		std::string name(type->BuildupFilename.c_str());
		ShapeSet const * const body = static_cast<ShapeSet const *>(type->Get_Image_Data());
		if (Tc32_Has_Twin(body) && name.size() > 2 && _stricmp(name.c_str() + name.size() - 2, "MK") == 0) {
			name.replace(name.size() - 2, 2, _Profile.RiseName);
			ShapeSet const * const rise = HdPictures::Kept_For_Theater(*type, name, theater, body->Get_Width(), body->Get_Height(), RISE_FRAMES);
			ShapeSet const * const gun = (rise != nullptr) ? HdPictures::Kept_Hd(std::string(_Profile.GunName) + ".SHP", GUN_WIDTH, GUN_HEIGHT, GUN_FRAMES) : nullptr;
			if (gun != nullptr) {
				data.Rise = rise;
				data.Gun = gun;
			}
		}
		if (data.Rise == nullptr) {
			HdPictures::Refuse_Structure(*type, theater);
		}
		DebugString("[TURRETSINK] %s: %s\n", type->Name(), data.Rise != nullptr ? "drawn with its lift and gun pictures" : "HD pictures missing, drawn with its 1999 art");
	}


	/*
	 * Reading the pictures takes a moment (the gun's are some 20 MB), so every sinking type's are looked up with the first
	 * structure drawn while the HD artwork is on, whatever it is: its first turret must not hold the game up, nor give itself
	 * away by that.
	 */
	void Find_All_Pictures(void)
	{
		if (_Found) {
			return;
		}
		_Found = true;
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			TypeData * const data = Type_Data(BuildingTypes[index]);
			if (data != nullptr && data->State == 1) {
				Find_Pictures(BuildingTypes[index], *data);
			}
		}
	}


	// A sinking turret's data; null when the building is not drawn by this module.
	TypeData const * Turret_Data(BuildingClass const * building)
	{
		if (building == nullptr || building->Class == nullptr) {
			return(nullptr);
		}
		if (Tc32_Is_Shown()) {
			Find_All_Pictures();
		}
		TypeData * data = Type_Data(building->Class);
		if (data == nullptr || data->State != 1) {
			return(nullptr);
		}
		if (Tc32_Is_Shown()) {
			Find_Pictures(building->Class, *data);
		}
		return(data);
	}


	// Whether it is drawn with the pictures of the lift. Only the GPU world view draws a structure's true-colour twin.
	bool On_Lift(TypeData const & data)
	{
		return(Tc32_Is_Shown() && data.Rise != nullptr && GpuTerrain_World_View_Active());
	}


	// Whether the game takes its picture from the build-up (BuildingClass::Get_Image_Data).
	bool In_Buildup(BuildingClass const * building)
	{
		return(building->BState == BSTATE_CONSTRUCTION || building->CurrentMission == MISSION_CONSTRUCTION || building->MissionQueue == MISSION_CONSTRUCTION);
	}


	bool Is_Constructing(BuildingClass const * building)
	{
		return((building->BState == BSTATE_CONSTRUCTION && building->Get_Mission() != MISSION_DECONSTRUCTION)
			|| building->CurrentMission == MISSION_CONSTRUCTION || building->MissionQueue == MISSION_CONSTRUCTION);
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
			if (Is_Forgotten(it->second.Lifted && it->second.Held, now - it->second.Last)) {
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


	float Sink_Of(BuildingClass const * building, bool lifted)
	{
		Entry const * const entry = Find(building);
		if (entry != nullptr) {
			return(entry->Sink);
		}
		return((lifted && Is_Constructing(building)) ? Sink_At_Step(Buildup_Step(building->Shape_Number(), _Profile)) : 0.0f);
	}


	// A facing of the game in the gun set's headings.
	float Heading_Of(DirType facing)
	{
		return(static_cast<float>(VoxelFacing::Exact_Radian(facing) * GUN_FACINGS / (2.0 * M_PI)));
	}


	float Real_Heading(BuildingClass const * building)
	{
		return(Heading_Of(building->PrimaryFacing.Current()));
	}


	// The aim from where the gun is drawn to a point of the map.
	Aim Aim_At(BuildingClass const * building, Coord const & at)
	{
		Coord from = building->Render_Coord();
		from += TacticalMap->Pixel_To_Lepton(building->Class->AnimData[BANIM_TURRET].Location);
		return(Aim_Along(static_cast<float>(at.X - from.X), static_cast<float>(at.Y - from.Y), static_cast<float>(at.Z - from.Z) - GUN_LINE_LEPTONS));
	}


	// The newest beam of a building that still burns.
	LaserDrawClass const * Beam_Of(BuildingClass const * building)
	{
		for (int index = LaserDrawClass::LaserDraws.Count() - 1; index >= 0; index--) {
			LaserDrawClass const * const beam = LaserDrawClass::LaserDraws[index];
			if (beam != nullptr && beam->FxSource == building->ID) {
				return(beam);
			}
		}
		return(nullptr);
	}


	/*
	 * Turns the gun with a picture of its own over dt game seconds. It comes to the line to its target together with the game's turret
	 * and then stays on it; without a target it turns with the game's, keeping the offset and the pitch it had. A beam stays where it was
	 * fired, so while it burns the gun stays on its line, and then catches up. The game's own pitch is that of a lobbed shot and is not used.
	 */
	void Turn_Gun(BuildingClass const * building, Entry & entry, float dt, bool unseen)
	{
		float const real = Real_Heading(building);
		Aim look = entry.Look;
		look.Heading = real + entry.Offset;
		// While its weapon is off the game takes a target and drops it again every other tick, and the turret stands still.
		AbstractClass * const target = entry.Held ? nullptr : building->TarCom;
		if (target != entry.Target) {
			entry.Target = target;
			entry.Reached = false;
		}
		if (target != nullptr) {
			ObjectClass const * const object = target->As_ObjectClass();
			look = Aim_At(building, object != nullptr ? object->Target_Coord() : target->Center_Coord());
			float const tick_turn = static_cast<float>(building->Class->ROT * GUN_FACINGS) / 256.0f;
			look.Heading = Line_Heading(look.Heading, Heading_Of(building->Aim_Direction(target)), real, tick_turn, entry.Reached);
			entry.Offset = Heading_Way(real, look.Heading);
		}
		LaserDrawClass const * const beam = Beam_Of(building);
		if (beam != nullptr) {
			look = Aim_At(building, beam->End);
		}
		if (unseen) {
			entry.Look = look;
			entry.Late = beam != nullptr;
			return;
		}
		dt = std::max(dt, 0.0f);
		// Faster than the game's turret turns, so it is never left behind; after a beam slower, or it would jump to a target that moved on.
		bool const late = beam == nullptr && entry.Late;
		float const rate = (late ? 0.6f : 1.6f) * static_cast<float>(std::max<int>(building->Class->ROT, 5) * TICKS_PER_SECOND) * GUN_FACINGS / 256.0f;
		entry.Look.Heading = Turn_Toward(entry.Look.Heading, look.Heading, rate * dt);
		entry.Look.Pitch = Step_Toward(entry.Look.Pitch, look.Pitch, GUN_PITCH_RATE * dt);
		entry.Late = beam != nullptr || (late && entry.Look.Heading != look.Heading);
	}


	// How far the build-up or the sale has come at a frame of its pictures. A 3D model goes on between them.
	float Sink_While_Built(BuildingClass const * building, Entry const & entry, int frame)
	{
		if (entry.Modeled && In_Buildup(building)) {
			return(Sink_At_Place(static_cast<float>(STEP_BODY) * Building3D::Built_Share(*building)));
		}
		return(Sink_At_Step(Buildup_Step(frame, _Profile)));
	}


	// Moves the turret's sink amount to the frame being drawn. known: the entry holds where it was last seen; lifted: drawn with the
	// pictures of the lift.
	void Move(BuildingClass const * building, Entry & entry, double now, double dt, bool known, bool unseen, bool lifted)
	{
		entry.Held = false;
		if (_Force >= 0.0f) {
			entry.Sink = _Force;
			return;
		}
		if (Is_Constructing(building)) {
			// It finishes raised and stays up for the idle time before it first sinks. On its lift it comes up as it is built.
			entry.Sink = lifted ? Sink_While_Built(building, entry, building->Shape_Number()) : 0.0f;
			entry.LastBusy = now;
			return;
		}
		MissionType const mission = building->Get_Mission();
		if (lifted && mission == MISSION_DECONSTRUCTION) {
			int const frame = (building->BState == BSTATE_CONSTRUCTION) ? building->Shape_Number() : _Profile.UpFrame;
			entry.Sink = Sale_Sink(entry.Sink, Sink_While_Built(building, entry, frame), unseen ? FAST_RISE_SECONDS : static_cast<float>(dt));
			return;
		}

		if (unseen || Scan_Due(Frame, entry.ScanFrame)) {
			// Turrets coming into view together are spread over the scan frames by ID.
			entry.ScanFrame = unseen ? Scan_First(Frame, static_cast<unsigned>(building->ID)) : Frame;
			entry.EnemyNear = Enemy_Near(building);
		}

		// On its lift it is held by a weapon that is off: short of power it still fires. The voxel turret is held when its lamps are out.
		bool const ending = mission == MISSION_DECONSTRUCTION || building->Strength <= 0 || building->IsInLimbo;
		bool const held = ending || (lifted ? !building->Is_Weapon_Powered_On(0) : building->Lights_Dark());
		entry.Held = held && !ending;
		bool const damaged = building->HealthRatio <= Rule->ConditionYellow;
		bool const has_target = building->TarCom != nullptr;
		if (damaged || has_target || entry.EnemyNear) {
			entry.LastBusy = now;
		}
		float const idle_for = static_cast<float>(now - entry.LastBusy);
		if (unseen) {
			entry.Sink = Sink_In_View(entry.Sink, known || !lifted, held, damaged, has_target, entry.EnemyNear, idle_for);
			return;
		}
		entry.Sink = Step(entry.Sink, Choose(held, damaged, has_target, entry.EnemyNear, idle_for), static_cast<float>(std::max(dt, 0.0)), lifted ? LIFT_PACE : VOXEL_PACE);
	}
}


bool TurretSink::Applies(BuildingClass const * building)
{
	return(Turret_Data(building) != nullptr);
}


void TurretSink::Update(BuildingClass const * building)
{
	TypeData const * const data = Turret_Data(building);
	if (data == nullptr) {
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
	bool const modeled = Building3D::Stands_In(*building);
	bool const lifted = modeled || On_Lift(*data);
	// Changed over from one kind of drawing to the other, it takes its state at once, as a turret never seen before: what holds the
	// one still does not always hold the other.
	bool const changed = !fresh && entry.Lifted != lifted;
	if (changed) {
		entry.Sink = 0.0f;
	}
	bool const unseen = fresh || changed || dt > SEEN_GAP || dt < -1.0;
	entry.Last = now;

	entry.Lifted = lifted;
	entry.Modeled = modeled;
	entry.Stand = building->Render_Coord();
	entry.Place = building->Class->AnimData[BANIM_TURRET].Location;
	Move(building, entry, now, dt, !fresh && !changed, unseen, lifted);
	if (!lifted) {
		return;
	}
	Turn_Gun(building, entry, static_cast<float>(dt), unseen);
	float const turned = Aim_Turned(entry.Sink);
	entry.Turn = Gun_Turn(entry.Look.Heading, entry.Turn, unseen || turned <= 0.0f || turned >= 1.0f);
}


TurretSinkLogic::Pose TurretSink::Pose(BuildingClass const * building)
{
	TypeData const * const data = Turret_Data(building);
	if (data == nullptr) {
		return(TurretSinkLogic::Pose());
	}
	Entry const * const entry = Find(building);
	bool const lifted = On_Lift(*data) || (entry != nullptr ? entry->Modeled : Building3D::Stands_In(*building));
	float const sink = Sink_Of(building, lifted);
	return(lifted ? Lift_Pose(sink, _Profile) : Pose_For(sink, _Profile));
}


bool TurretSink::Body(BuildingClass const * building, ShapeSet const *& shape, int & frame)
{
	TypeData const * const data = Turret_Data(building);
	if (data == nullptr) {
		return(false);
	}
	if (On_Lift(*data)) {
		int const step = Lift_Step(Sink_Of(building, true));
		// Raised, the body is drawn as the game draws it, but never with the game's build-up: that is the older picture.
		if (step >= STEP_BODY && !In_Buildup(building)) {
			return(false);
		}
		shape = data->Rise;
		frame = std::min(step, STEP_BODY);
		return(true);
	}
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
	ShapeSet const * const buildup = Buildup_Shape(building->Class);
	if (buildup == nullptr) {
		return(false);
	}
	shape = buildup;
	frame = pose.BodyFrame;
	return(true);
}


bool TurretSink::Gun(BuildingClass const * building, bool zshaped, ShapeSet const *& shape, int & frame, int & zadjust)
{
	TypeData const * const data = Turret_Data(building);
	if (data == nullptr || !On_Lift(*data)) {
		return(false);
	}
	ShapeSet const * body = static_cast<ShapeSet const *>(building->Get_Image_Data());
	int body_frame = building->Shape_Number();
	Body(building, body, body_frame);
	if (body == nullptr) {
		return(false);
	}
	Entry const * const entry = Find(building);
	shape = data->Gun;
	frame = Gun_Frame(Sink_Of(building, true), entry != nullptr ? entry->Turn : Gun_Turn(Real_Heading(building), 0.0f, true),
		entry != nullptr ? entry->Look.Pitch : 0.0f);

	/*
	 * An upright picture has the depth of its lowest row, and the gun's is far above its body's. So it is given its body's
	 * and a little more: in front of its own body, and behind a structure that stands in front of both.
	 */
	Rect const stand = body->Get_Rect(std::min(body_frame, body->Get_Count() / 2));
	Rect const image = shape->Get_Rect(frame);
	int const stand_foot = stand.Y + stand.Height - body->Get_Height() / 2;
	int const gun_foot = building->Class->AnimData[BANIM_TURRET].Location.Y + image.Y + image.Height - shape->Get_Height() / 2;
	zadjust = HdPictures::Body_ZAdjust(*building->Class, body) + gun_foot - stand_foot - GUN_LEAD;
	if (!zshaped) {
		// Without the z-shape the depth rises a row for every three from the picture's own foot, not from the draw point.
		zadjust += gun_foot / 3 - Z_SHAPE_AT_POINT;
	}
	return(image.Width > 0 && image.Height > 0);
}


void TurretSink::Draw_Gun(BuildingClass const * building, Point2D const & xy, Rect const & rect)
{
	ShapeSet const * gun = nullptr;
	int frame = 0;
	int zadjust = 0;
	if (!Gun(building, true, gun, frame, zadjust)) {
		return;
	}
	BuildingTypeClass const & type = *building->Class;
	Point2D const at = type.AnimData[BANIM_TURRET].Location;
	// The z-shape stands where BuildingClass::Draw_It puts it for the body.
	Point2D zpoint = Point2D(144, 172) + type.ZShapePointMove + at;
	zpoint -= TacticalMap->Coord_To_Pixel_Absolute(Coord(type.Width() * CELL_LEPTON - CELL_LEPTON, type.Height() * CELL_LEPTON - CELL_LEPTON, 0));
	// It counts as its building's animation (AnimClass::Draw_It), so the camera zoom's full detail draws it with the body it lies on as
	// one picture (zoomdetail.cpp). As two, neither is read from the pixels they share, which left gaps and gleams beside a low gun.
	GpuSprite_Set_Building_Anim(GpuSprite_Skip_Cpu);
	building->Techno_Draw_Object(gun, frame, xy + at, rect, DIR_N, 256, zadjust - TacticalMap->Z_Lepton_To_Pixel(building->Height), ZGRAD_90DEG, false,
		Map[building->PositionCell].Display_Object_Brightness(), static_cast<ShapeSet const *>(BuildingTypeClass::BuildingZShape), 0, zpoint);
	GpuSprite_Set_Building_Anim(false);
}


bool TurretSink::Has_Lens(int building_id)
{
	auto const found = _Entries.find(building_id);
	return(found != _Entries.end() && found->second.Lifted && (found->second.Modeled || Tc32_Is_Shown()) && GpuTerrain_World_View_Active());
}


void TurretSink::Rig(BuildingClass const * building, GpuMeshRigs::RigInput & rig)
{
	Entry const * const entry = Find(building);
	float const sink = Sink_Of(building, true);
	rig.LiftStep = Lift_Place(sink);
	rig.GunHeading = Gun_Heading(sink, entry != nullptr ? entry->Turn : Gun_Turn(Real_Heading(building), 0.0f, true));
	rig.GunPitch = Gun_Tilt(sink, entry != nullptr ? entry->Look.Pitch : 0.0f);
}


bool TurretSink::Lens(int building_id, float & x, float & y, GunPose & gun)
{
	if (!Has_Lens(building_id)) {
		return(false);
	}
	Entry const & entry = _Entries.find(building_id)->second;
	gun = entry.Modeled ? Gun_Pose(Lift_Place(entry.Sink), Gun_Heading(entry.Sink, entry.Turn), Gun_Tilt(entry.Sink, entry.Look.Pitch))
		: Gun_Pose(Gun_Frame(entry.Sink, entry.Turn, entry.Look.Pitch));
	Point2D at(0, 0);
	TacticalMap->Coord_To_Pixel(entry.Stand, at);
	at += entry.Place;
	Spot const lens = Gun_Lens(gun);
	x = static_cast<float>(at.X) + lens.X;
	y = static_cast<float>(at.Y) + lens.Y;
	return(true);
}


int TurretSink::Turret_Foot(BuildingClass const *)
{
	return(_Foot);
}


void TurretSink::Clear(void)
{
	_Entries.clear();
	_Types.clear();
	_Found = false;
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
