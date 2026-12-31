/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "previewfilm.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "aa3d.h"
#include "accessoptions.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "atmosphere.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "collapsefx.h"
#include "combat.h"
#include "combatfx.h"
#include "conquer.h"
#include "coord.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "edgescenery.h"
#include "globals.h"
#include "goptions.h"
#include "hitsparks.h"
#include "house.h"
#include "houstype.h"
#include "idleanim.h"
#include "infantry.h"
#include "infantryphysicsfx.h"
#include "infatype.h"
#include "ion.h"
#include "mapbounds.h"
#include "misc.h"
#include "msgloop.h"
#include "observerzoom.h"
#include "optionchoice.h"
#include "options.h"
#include "overlay.h"
#include "overtype.h"
#include "ramp.hh"
#include "rect.h"
#include "renderjobs.h"
#include "rollerfx.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "shaderfx.h"
#include "shellholo.h"
#include "shellsetup.h"
#include "shroudfx.h"
#include "simcrowd.h"
#include "spawner.h"
#include "startdelivery.h"
#include "structfx.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "worldfilter.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <share.h>
#include <string>
#include <vector>
#include <mmsystem.h>


bool PreviewFilm::Running = false;


namespace
{
	typedef std::vector<std::string> Words;

	double const DEFAULT_TICK_MS = 1000.0 / 30.0;
	double const DEFAULT_FPS = 30.0;
	int const WEATHER_TICKS = 150;		// The weather director is settled after these (viewdiag.cpp allows the same).
	int const WAIT_EVERY = 8;			// Pictures between two waits for the writer.
	int const WAIT_MS = 15000;
	int const STILL_WARM = 2;
	double const DUE_SLACK = 0.01;		// Milliseconds; a picture this near the next tick belongs to it.

	enum TakeKind { TAKE_NONE, TAKE_RUN, TAKE_FILM };

	// What the recorder is busy with while ticks pass.
	struct Take
	{
		TakeKind Kind = TAKE_NONE;
		int Line = 0;
		std::string Reply;
		int Ticks = 0;					// A run: ticks still to pass.
		int Shot = 0;					// A film: the next picture, below zero while it warms up.
		int Count = 0;
		double NextAt = 0.0;			// When the next picture is due.
		double Step = 0.0;
		std::string Name;
		std::string Extension;
		std::string Key;
		Words Values;
	};

	// A command held for a picture of the next film.
	struct Cue
	{
		int Line = 0;
		int Shot = 0;
		Words Command;
	};

	struct Tag
	{
		std::string Name;
		int ID = 0;
	};

	bool _Started = false;
	bool _Dead = false;
	std::string _Folder;

	long long _BaseCounts = 0;
	unsigned _BaseMs = 0;
	double _CountsPerMs = 1.0;
	double _Elapsed = 0.0;				// The clock, milliseconds since the recorder took over.
	double _TickAt = 0.0;				// When the last tick ran.
	double _TickMs = DEFAULT_TICK_MS;
	double _Fps = DEFAULT_FPS;

	long _ReadAt = 0;
	std::string _Unread;
	int _Line = 0;

	Take _Take;
	std::vector<Cue> _Cues;
	std::vector<Tag> _Tags;
	std::vector<std::string> _Waiting;	// Pictures asked for and not yet seen on disk.
	std::string _Fault;
	int _Lost = 0;

	Rect _Crop(0, 0, 0, 0);
	bool _CropCentred = false;
	int _Power = 0;						// Percent of the drain the player's power covers, 0 while left alone.


	std::string Format(_Printf_format_string_ char const * text, ...)
	{
		char buffer[1024];
		va_list args;
		va_start(args, text);
		vsnprintf(buffer, sizeof(buffer), text, args);
		va_end(args);
		return(buffer);
	}


	bool Same(std::string const & a, char const * b)
	{
		return(_stricmp(a.c_str(), b) == 0);
	}


	void Say(int line, std::string const & text)
	{
		std::string const path = _Folder + "\\status.txt";
		FILE * file = _fsopen(path.c_str(), "ab", _SH_DENYNO);
		if (file != nullptr) {
			fprintf(file, "%d %s\r\n", line, text.c_str());
			fclose(file);
		}
		DebugString("PREVIEW %d %s\n", line, text.c_str());
	}


	bool Read_Int(Words const & w, size_t index, int & value)
	{
		if (index >= w.size() || w[index].empty()) {
			return(false);
		}
		char * end = nullptr;
		long const read = strtol(w[index].c_str(), &end, 10);
		if (end == w[index].c_str() || (*end != '\0' && strcmp(end, "%") != 0)) {
			return(false);
		}
		value = static_cast<int>(read);
		return(true);
	}


	bool Read_Number(Words const & w, size_t index, double & value)
	{
		if (index >= w.size() || w[index].empty()) {
			return(false);
		}
		char * end = nullptr;
		double const read = strtod(w[index].c_str(), &end);
		if (end == w[index].c_str() || *end != '\0' || !std::isfinite(read)) {
			return(false);
		}
		value = read;
		return(true);
	}


	bool Read_Cell(Words const & w, size_t index, Cell & cell, std::string & reply)
	{
		int x = 0;
		int y = 0;
		if (!Read_Int(w, index, x) || !Read_Int(w, index + 1, y)) {
			reply = "a cell X Y is missing";
			return(false);
		}
		cell = Cell(x, y);
		if (!Map.In_Radar(cell)) {
			reply = Format("cell %d %d is outside the map", x, y);
			return(false);
		}
		return(true);
	}


	Coord Ground_Coord(Cell const & cell)
	{
		Coord at(cell, 0);
		at.Z = Map.Get_Height_GL(at);
		return(at);
	}


	bool Is_File_Name(std::string const & name)
	{
		if (name.empty() || name.size() > 80) {
			return(false);
		}
		for (char c : name) {
			if (!isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') {
				return(false);
			}
		}
		return(true);
	}


	// ---------------------------------------------------------------- objects

	TechnoClass * Find_Object(std::string const & name)
	{
		int id = 0;
		for (Tag const & tag : _Tags) {
			if (Same(tag.Name, name.c_str())) {
				id = tag.ID;
			}
		}
		if (id == 0 && !name.empty() && name.find_first_not_of("0123456789") == std::string::npos) {
			id = atoi(name.c_str());
		}
		if (id == 0) {
			return(nullptr);
		}
		for (int index = 0; index < Technos.Count(); index++) {
			TechnoClass * techno = Technos[index];
			if (techno != nullptr && techno->IsActive && techno->ID == id) {
				return(techno);
			}
		}
		return(nullptr);
	}


	// The object a word names, on the map and alive.
	TechnoClass * Read_Object(Words const & w, size_t index, std::string & reply)
	{
		if (index >= w.size()) {
			reply = "an object is missing";
			return(nullptr);
		}
		TechnoClass * techno = Find_Object(w[index]);
		if (techno == nullptr || techno->IsInLimbo || techno->Strength <= 0) {
			reply = Format("no object %s on the map", w[index].c_str());
			return(nullptr);
		}
		return(techno);
	}


	HouseClass * Find_House(std::string const & name)
	{
		if (Same(name, "player")) {
			return(PlayerPtr);
		}
		bool const enemy = Same(name, "enemy");
		bool const neutral = Same(name, "neutral");
		HouseClass * passive = nullptr;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (house == nullptr || house->Class == nullptr) {
				continue;
			}
			if (enemy) {
				if (house != PlayerPtr && !house->Class->IsMultiplayPassive && !house->IsDefeated && !PlayerPtr->Is_Ally(house)) {
					return(house);
				}
			} else if (_stricmp(house->Class->Name(), name.c_str()) == 0) {
				return(house);
			} else if (neutral && passive == nullptr && house->Class->IsMultiplayPassive) {
				passive = house;
			}
		}
		return(passive);
	}


	// 0 to 7 counts eighths from north, clockwise; larger numbers are 256ths.
	Dir256 Read_Facing(int value)
	{
		return(static_cast<Dir256>((value >= 0 && value <= 7) ? value * 32 : (value & 255)));
	}


	void Set_Strength(TechnoClass * techno, int percent)
	{
		int const full = techno->TClass->MaxStrength;
		techno->Strength = std::clamp(full * percent / 100, 1, std::max(full, 1));
		if (techno->RTTI == RTTI_BUILDING) {
			static_cast<BuildingClass *>(techno)->Set_Anim_Damage_State(techno->HealthRatio <= Rule->ConditionYellow);
		}
	}


	void Take_Off_Map(TechnoClass * techno)
	{
		HouseClass * const house = techno->House;
		techno->Kill_Cargo(nullptr);
		techno->Mark(MARK_UP);
		techno->Limbo();
		techno->Delete_Me();
		if (house != nullptr) {
			house->RecalcPower = true;
			house->IsRecalcNeeded = true;
		}
	}


	bool Do_Place(Words const & w, std::string & reply)
	{
		if (w.size() < 5) {
			reply = "place NAME HOUSE X Y FACING STRENGTH [as ID]";
			return(false);
		}
		char const * const name = w[1].c_str();
		HouseClass * const house = Find_House(w[2]);
		if (house == nullptr) {
			reply = "no house " + w[2];
			return(false);
		}
		Cell cell;
		if (!Read_Cell(w, 3, cell, reply)) {
			return(false);
		}

		size_t last = w.size();
		std::string tag;
		if (last >= 2 && Same(w[last - 2], "as")) {
			tag = w[last - 1];
			last -= 2;
		}
		int facing = 0;
		int percent = 100;
		if ((last > 5 && !Read_Int(w, 5, facing)) || (last > 6 && !Read_Int(w, 6, percent))) {
			reply = "FACING and STRENGTH are numbers";
			return(false);
		}

		TerrainType const plant = TerrainTypeClass::From_Name(name);
		if (plant != TERRAIN_NONE) {
			if (Map[cell].Cell_Terrain() != nullptr) {
				reply = "a terrain object stands there";
				return(false);
			}
			new TerrainClass(TerrainTypes[static_cast<int>(plant)], cell);
			reply = "terrain, no id";
			return(true);
		}

		StructType const structure = BuildingTypeClass::From_Name(name);
		UnitType const vehicle = UnitTypeClass::From_Name(name);
		InfantryType const soldier = InfantryTypeClass::From_Name(name);
		AircraftType const craft = AircraftTypeClass::From_Name(name);
		ObjectTypeClass const * type = nullptr;
		if (structure != STRUCT_NONE) {
			type = BuildingTypes[static_cast<int>(structure)];
		} else if (vehicle != UNIT_NONE) {
			type = UnitTypes[static_cast<int>(vehicle)];
		} else if (soldier != INFANTRY_NONE) {
			type = InfantryTypes[static_cast<int>(soldier)];
		} else if (craft != AIRCRAFT_NONE) {
			type = AircraftTypes[static_cast<int>(craft)];
		}
		if (type == nullptr) {
			reply = Format("no type %s", name);
			return(false);
		}

		// Walls turn into overlay and upgrades into a part of their structure, and the object is gone after that.
		bool merges = false;
		if (structure != STRUCT_NONE) {
			BuildingTypeClass const * building = BuildingTypes[static_cast<int>(structure)];
			merges = building->IsWall || !building->PowersUpBuilding.empty();
		}

		// The scenario start puts every soldier of a cell on one spot, so the free spot is chosen here.
		Coord spot = structure != STRUCT_NONE ? Coord(cell, 0) : Ground_Coord(cell);
		if (soldier != INFANTRY_NONE && type->RTTI == RTTI_INFANTRYTYPE) {
			spot = Map[cell].Closest_Free_Spot(spot);
			if (spot == COORD_NONE) {
				reply = Format("no room for a soldier at %d %d", cell.X, cell.Y);
				return(false);
			}
			spot.Z = Map.Get_Height_GL(spot);
		}

		ScenarioInit++;
		TechnoClass * const made = static_cast<TechnoClass *>(type->Create_One_Of(house));
		bool const placed = made != nullptr && made->Unlimbo(spot, Read_Facing(facing));
		if (made != nullptr && !placed) {
			delete made;
		}
		ScenarioInit--;
		if (!placed) {
			reply = Format("%s does not fit at %d %d", name, cell.X, cell.Y);
			return(false);
		}
		house->RecalcPower = true;
		house->RecalcRadar = true;
		house->IsRecalcNeeded = true;
		if (merges) {
			reply = "placed, no id";
			return(true);
		}
		if (!made->IsActive || made->IsInLimbo) {
			reply = Format("%s left the map at once", name);
			return(false);
		}

		if (structure == STRUCT_NONE) {
			FootClass * const foot = static_cast<FootClass *>(made);
			foot->IsTeamRecruitable = false;
			foot->IsAutocreateRecruitable = false;
			foot->Stance = STANCE_HOLD_FIRE;
			foot->Assign_Mission(MISSION_GUARD);
			foot->Commence();
		} else {
			made->PrimaryFacing.Set(DirType(Read_Facing(facing)));
		}
		if (percent < 100) {
			Set_Strength(made, percent);
		}
		if (!tag.empty()) {
			Tag entry;
			entry.Name = tag;
			entry.ID = made->ID;
			_Tags.push_back(entry);
		}
		Cell const at = made->Center_Coord().As_Cell();
		reply = Format("id=%d %s at %d %d", made->ID, type->Name(), at.X, at.Y);
		return(true);
	}


	bool Do_Remove(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		Take_Off_Map(techno);
		return(true);
	}


	void Clear_Effects(void)
	{
		CollapseFX::Clear();
		InfantryPhysicsFX::Clear();
		StructFX::Clear();
		HitSparks::Clear();
		RollerFX::Clear();
		ShaderFX::Clear();
		CombatFX::Clear();
	}


	bool Do_Sweep(Words const & w, std::string & reply)
	{
		Cell centre;
		int radius = 0;
		if (!Read_Cell(w, 1, centre, reply)) {
			return(false);
		}
		if (!Read_Int(w, 3, radius) || radius < 0) {
			reply = "sweep X Y RADIUS [keep terrain]";
			return(false);
		}
		bool const keep = w.size() >= 6 && Same(w[4], "keep") && Same(w[5], "terrain");
		auto inside = [&](Cell const & cell) {
			return(std::abs(cell.X - centre.X) <= radius && std::abs(cell.Y - centre.Y) <= radius);
		};

		Unselect_All();
		int technos = 0;
		for (int index = Technos.Count() - 1; index >= 0; index--) {
			if (index >= Technos.Count()) {
				continue;
			}
			TechnoClass * techno = Technos[index];
			if (techno == nullptr || !techno->IsActive || techno->IsInLimbo || !inside(techno->Center_Coord().As_Cell())) {
				continue;
			}
			Take_Off_Map(techno);
			technos++;
		}

		int plants = 0;
		if (!keep) {
			for (int index = Terrains.Count() - 1; index >= 0; index--) {
				TerrainClass * terrain = Terrains[index];
				if (terrain == nullptr || !terrain->IsActive || terrain->IsInLimbo || !inside(terrain->Get_Cell())) {
					continue;
				}
				terrain->Limbo();
				terrain->Delete_Me();
				plants++;
			}
		}

		int ground = 0;
		for (int y = centre.Y - radius; y <= centre.Y + radius; y++) {
			for (int x = centre.X - radius; x <= centre.X + radius; x++) {
				Cell const cell(x, y);
				if (!Map.In_Radar(cell)) {
					continue;
				}
				CellClass & cc = Map[cell];
				bool changed = false;
				if (cc.Overlay != OVERLAY_NONE && OverlayTypes[cc.Overlay]->IsWall) {
					cc.Overlay = OVERLAY_NONE;
					cc.OverlayData = 0;
					cc.Flag.Occupy.Monolith = 0;
					changed = true;
				} else if (!keep && cc.Land_Type() == LAND_TIBERIUM) {
					cc.Reduce_Tiberium(100);
					changed = true;
				}
				if (cc.Smudge != SMUDGE_NONE) {
					cc.Smudge = SMUDGE_NONE;
					cc.SmudgeData = 0;
					changed = true;
				}
				if (changed) {
					cc.Recalc_Attributes();
					TacticalMap->Flag_Cell(cc);
					ground++;
				}
			}
		}

		// The wrecks and marks are drawn from lists that know no cell, so they go everywhere.
		Clear_Effects();
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		reply = Format("%d objects, %d terrain objects, %d cells cleaned", technos, plants, ground);
		return(true);
	}


	bool Do_Move(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		Cell cell;
		if (techno == nullptr || !Read_Cell(w, 2, cell, reply)) {
			return(false);
		}
		if (techno->RTTI == RTTI_BUILDING) {
			reply = "a structure cannot move";
			return(false);
		}
		techno->Assign_Target(nullptr);
		techno->Assign_Mission(MISSION_MOVE);
		techno->Assign_Destination(&Map[cell]);
		techno->Commence();
		return(true);
	}


	bool Do_Face(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		int facing = 0;
		if (!Read_Int(w, 2, facing)) {
			reply = "face ID F [turn]";
			return(false);
		}
		DirType const dir(Read_Facing(facing));
		if (w.size() > 3 && Same(w[3], "turn")) {
			if (techno->RTTI == RTTI_BUILDING) {
				techno->PrimaryFacing.Set_Desired(dir);
			} else {
				static_cast<FootClass *>(techno)->Locomotion->Do_Turn(dir);
			}
		} else {
			techno->PrimaryFacing.Set(dir);
			techno->SecondaryFacing.Set(dir);
		}
		return(true);
	}


	bool Do_Attack(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		AbstractClass * target = nullptr;
		if (w.size() > 3) {
			Cell cell;
			if (!Read_Cell(w, 2, cell, reply)) {
				return(false);
			}
			target = &Map[cell];
		} else {
			target = Read_Object(w, 2, reply);
			if (target == nullptr) {
				return(false);
			}
		}
		techno->Assign_Target(target);
		techno->Assign_Mission(MISSION_ATTACK);
		techno->Commence();
		return(true);
	}


	bool Do_Stop(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		techno->Assign_Target(nullptr);
		if (techno->RTTI != RTTI_BUILDING) {
			techno->Assign_Destination(nullptr);
		}
		techno->Assign_Mission(MISSION_GUARD);
		techno->Commence();
		return(true);
	}


	bool Do_Hurt(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		int percent = 0;
		if (techno == nullptr) {
			return(false);
		}
		if (!Read_Int(w, 2, percent)) {
			reply = "hurt ID STRENGTH";
			return(false);
		}
		Set_Strength(techno, percent);
		reply = Format("strength %d of %d", static_cast<int>(techno->Strength), static_cast<int>(techno->TClass->MaxStrength));
		return(true);
	}


	WarheadTypeClass const * Read_Warhead(Words const & w, size_t index, std::string & reply)
	{
		if (index >= w.size()) {
			return(Rule->C4Warhead);
		}
		WarheadTypeClass const * const warhead = WarheadTypeClass::From_Name(w[index].c_str());
		if (warhead == nullptr) {
			reply = "no warhead " + w[index];
		}
		return(warhead);
	}


	bool Do_Kill(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		WarheadTypeClass const * const warhead = Read_Warhead(w, 2, reply);
		if (warhead == nullptr) {
			return(false);
		}
		int damage = techno->Strength * 10 + 500;
		if (techno->Take_Damage(damage, 0, warhead, nullptr, true) != RESULT_DESTROYED) {
			reply = "it survived";
			return(false);
		}
		return(true);
	}


	bool Do_Garrison(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		int count = 0;
		if (techno->RTTI != RTTI_BUILDING || w.size() < 4 || !Read_Int(w, 3, count) || count < 1) {
			reply = "garrison ID TYPE COUNT [HOUSE], ID a structure";
			return(false);
		}
		BuildingClass * const building = static_cast<BuildingClass *>(techno);
		InfantryType const id = InfantryTypeClass::From_Name(w[2].c_str());
		HouseClass * const house = w.size() > 4 ? Find_House(w[4]) : PlayerPtr;
		if (id == INFANTRY_NONE || house == nullptr) {
			reply = "no such soldier or house";
			return(false);
		}
		int entered = 0;
		for (; entered < count; entered++) {
			ScenarioInit++;
			InfantryClass * const soldier = static_cast<InfantryClass *>(InfantryTypes[static_cast<int>(id)]->Create_One_Of(house));
			ScenarioInit--;
			if (soldier == nullptr) {
				break;
			}
			if (building->Garrison_Entry_Type(soldier) != 1 || soldier->Transmit_Message(RADIO_IM_IN, building) != RADIO_ROGER) {
				delete soldier;
				break;
			}
			building->Cargo.Attach(soldier);
			SimCrowd::On_Building_Garrisoned(building, soldier);
		}
		reply = Format("%d inside, %d let in", building->Cargo.How_Many(), entered);
		return(entered > 0);
	}


	void Deselect(void)
	{
		Unselect_All();
		for (int index = 0; index < Technos.Count(); index++) {
			if (Technos[index] != nullptr) {
				Technos[index]->IsSelected = false;
			}
		}
	}


	bool Do_Select(Words const & w, std::string & reply)
	{
		if (w.size() < 2) {
			reply = "select ID...";
			return(false);
		}
		Deselect();
		for (size_t index = 1; index < w.size(); index++) {
			TechnoClass * const techno = Read_Object(w, index, reply);
			if (techno == nullptr) {
				return(false);
			}
			// Another house's object cannot join a selection, but its marks are drawn from the flag alone.
			if (!techno->Select()) {
				techno->IsSelected = true;
			}
		}
		return(true);
	}


	bool Do_Deselect(Words const &, std::string &)
	{
		Deselect();
		return(true);
	}


	bool Do_Blast(Words const & w, std::string & reply)
	{
		Cell cell;
		int damage = 0;
		if (!Read_Cell(w, 1, cell, reply)) {
			return(false);
		}
		if (w.size() < 5 || !Read_Int(w, 4, damage)) {
			reply = "blast X Y WARHEAD DAMAGE";
			return(false);
		}
		WarheadTypeClass const * const warhead = Read_Warhead(w, 3, reply);
		if (warhead == nullptr) {
			return(false);
		}
		Coord const at = Ground_Coord(cell);
		AnimTypeClass const * const type = Combat_Anim(damage, warhead, Map[cell].Land_Type(), at);
		if (type != nullptr) {
			new AnimClass(type, at);
		}
		Explosion_Damage(at, damage, nullptr, warhead, true);
		reply = type != nullptr ? type->Name() : "no animation";
		return(true);
	}


	bool Do_Anim(Words const & w, std::string & reply)
	{
		Cell cell;
		if (w.size() < 4) {
			reply = "anim NAME X Y";
			return(false);
		}
		AnimType const id = AnimTypeClass::From_Name(w[1].c_str());
		if (id == ANIM_NONE) {
			reply = "no animation " + w[1];
			return(false);
		}
		if (!Read_Cell(w, 2, cell, reply)) {
			return(false);
		}
		new AnimClass(AnimTypes[static_cast<int>(id)], Ground_Coord(cell));
		return(true);
	}


	bool Do_Idle(Words const & w, std::string & reply)
	{
		TechnoClass * const techno = Read_Object(w, 1, reply);
		if (techno == nullptr) {
			return(false);
		}
		int const kind = w.size() > 2 ? IdleAnim::Find(w[2].c_str()) : static_cast<int>(IdleAnim::IDLE_NONE);
		if (techno->RTTI != RTTI_UNIT || kind == IdleAnim::IDLE_NONE) {
			reply = "idle ID KIND, ID a vehicle; kinds:";
			for (int anim = 0; anim < IdleAnim::IDLE_COUNT; anim++) {
				reply += std::string(" ") + IdleAnim::Info(anim).Name;
			}
			return(false);
		}
		if (!IdleAnim::Bench_Begin(*static_cast<UnitClass const *>(techno), kind)) {
			reply = "the option is off, the vehicle is busy or it cannot play this one";
			return(false);
		}
		return(true);
	}


	// ---------------------------------------------------------------- options

	void Send_AA3D(void)
	{
		Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
	}


	struct OptionType
	{
		char const * Key;
		int Low;
		int High;
		void (*Set)(int value);
	};

	OptionType const _Options[] = {
		{"detail", 0, 2, [](int v) { Options.DetailLevel = v; Map.Reinit_Cell_Drawers(); }},
		{"reflect", 0, 1, [](int v) { Options.Reflections = v != 0; }},
		{"wdepth", 0, 1, [](int v) { Options.WaterDepth = v != 0; }},
		{"waves", 0, 1, [](int v) { Options.WaterDisplacement = v != 0; }},
		{"edge", 0, 1, [](int v) { Options.EdgeScenery = v != 0; EdgeScenery::Option_Changed(); }},
		{"lamps", 0, 1, [](int v) { Options.BuildingNightLights = v != 0; }},
		{"flares", 0, 1, [](int v) { Options.EmergencyFlares = v != 0; }},
		{"lowpower", 0, 1, [](int v) { Options.LowPowerInterference = v != 0; }},
		{"slopes", 0, 1, [](int v) { Options.SoftTerrain = v != 0; }},
		{"ground", 0, 1, [](int v) { Options.GroundVariation = v != 0; }},
		{"blend", 0, 1, [](int v) { Options.BlendGround = v != 0; }},
		{"grass", 0, 1, [](int v) { Options.GrassBlades = v != 0; }},
		{"crowds", 0, 3, [](int v) { Options.CrowdDensity = v; }},
		{"smooth", 0, 1, [](int v) { Options.SmoothStructureAnims = v != 0; }},
		{"turning", 0, 1, [](int v) { Options.SmoothTurning = v != 0; }},
		{"idle", 0, 2, [](int v) { Options.VehicleIdleAnimations = v; }},
		{"garrison", 0, 1, [](int v) { Options.GarrisonArt = v != 0; }},
		{"zoomdet", 0, 1, [](int v) { Options.ZoomDetail = v != 0; }},
		{"damage", 0, 1, [](int v) { Options.DamageDetail = v != 0; }},
		{"collapse", 0, 1, [](int v) { Options.BuildingCollapse = v != 0; }},
		{"style", 0, 2, [](int v) { Options.CollapseStyle = v; }},
		{"wreck", 0, 1, [](int v) { Options.VehicleDestruction = v != 0; }},
		{"ragdoll", 0, 1, [](int v) { Options.InfantryRagdolls = v != 0; }},
		{"sparks", 0, 2, [](int v) { Options.ImpactSparks = v; }},
		{"aa", 0, 2, [](int v) { AA3DOptions.AntiAliasMode = v; Send_AA3D(); }},
		{"aniso", 0, 3, [](int v) { AA3DOptions.AnisoMode = v; Send_AA3D(); }},
		{"sharp", 0, 100, [](int v) { AA3DOptions.Sharpen3D = AA3D::Clamp_Sharpen(v); Send_AA3D(); }},
		{"ssaa", 0, 2, [](int v) { AA3DOptions.WorldSsaaMode = v; }},
		{"shroud", 5, 40, [](int v) {
			Options.ShroudFeatherWidth = std::clamp(static_cast<float>(v) * 0.1f, MapBounds::SHROUD_FEATHER_MIN, MapBounds::SHROUD_FEATHER_MAX);
			ShroudFX_Configure(Options.ShroudFeatherWidth, Options.ShroudBorderWidth, Options.ShroudHaze);
		}},
		{"bars", 0, 3, [](int v) { OptionChoice::Set_Bars(v, AccessOptions.HealthBars, Options.DamagedHealthBars); }},
		{"hdind", 0, 1, [](int v) { Options.HdUnitIndicators = v != 0; }},
		{"look", 0, 3, [](int v) { Options.UnitIndicatorStyle = v; }},
		{"hidden", 0, 1, [](int v) { Options.ShowHiddenObjects = v != 0; }},
		{"lines", 0, 1, [](int v) { Options.ActionLines = v != 0; TechnoClass::Set_Action_Lines(v != 0); if (v != 0) TechnoClass::Reset_Action_Line_Timer(); }},
		{"captions", 0, 1, [](int v) { Options.SidebarCameoText = v != 0; Map.Toggle_Cameo_Text(v != 0); }},
		{"hudhouse", 0, 1, [](int v) { AccessOptions.HudHouseColour = v != 0; }},
		{"keyhints", 0, 1, [](int v) { Options.ShowKeyHints = v != 0; }},
		{"zoomscale", 0, WorldFilter::SCALER_COUNT - 1, [](int v) { DevOptions.Enabled = true; DevOptions.WorldScaler = v; }},
		{"zoomsharp", 0, 100, [](int v) { DevOptions.Enabled = true; DevOptions.WorldSharpen = WorldFilter::Clamp_Sharpen(v); }},
		{"flashes", 0, 1, [](int v) { AccessOptions.ReduceFlashes = v != 0 ? ACCESS_FLASHES_FULL : ACCESS_FLASHES_REDUCED; }},
		{"shake", 0, 1, [](int v) { AccessOptions.ScreenShake = v != 0; }},
	};


	OptionType const * Find_Option(std::string const & key)
	{
		for (OptionType const & option : _Options) {
			if (Same(key, option.Key)) {
				return(&option);
			}
		}
		return(nullptr);
	}


	bool Set_Option(std::string const & key, std::string const & text, std::string & reply)
	{
		OptionType const * const option = Find_Option(key);
		if (option == nullptr) {
			reply = "no option " + key + "; options:";
			for (OptionType const & known : _Options) {
				reply += std::string(" ") + known.Key;
			}
			return(false);
		}
		int value = 0;
		if (!Read_Int(Words{text}, 0, value) || value < option->Low || value > option->High) {
			reply = Format("%s takes %d to %d", option->Key, option->Low, option->High);
			return(false);
		}
		option->Set(value);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}


	bool Do_Set(Words const & w, std::string & reply)
	{
		if (w.size() < 3) {
			reply = "set KEY VALUE";
			return(false);
		}
		return(Set_Option(w[1], w[2], reply));
	}


	// ---------------------------------------------------------------- drawing

	// Keeps the player short of power against the count the house makes for itself.
	void Hold_Power(void)
	{
		if (_Power > 0 && PlayerPtr != nullptr) {
			PlayerPtr->Power = std::max(PlayerPtr->Power, 100);
			PlayerPtr->Drain = PlayerPtr->Power * 100 / _Power;
		}
	}


	void Draw(void)
	{
		Hold_Power();
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		RenderJobs::Scope jobs;
		Map.Render();
	}


	Rect Crop_Rect(void)
	{
		if (!_CropCentred) {
			return(_Crop);
		}
		Rect const & area = Tactical_Screen_Rect();
		return(Rect(area.X + (area.Width - _Crop.Width) / 2, area.Y + (area.Height - _Crop.Height) / 2, _Crop.Width, _Crop.Height));
	}


	bool Is_Crop_Good(std::string & reply)
	{
		Rect const crop = Crop_Rect();
		if (crop.Width < 2 || crop.Height < 2 || crop.X < 0 || crop.Y < 0 || crop.X + crop.Width > VideoModeWidth || crop.Y + crop.Height > VideoModeHeight) {
			reply = Format("rect %d %d %d %d does not fit the %dx%d frame", crop.X, crop.Y, crop.Width, crop.Height, VideoModeWidth, VideoModeHeight);
			return(false);
		}
		return(true);
	}


	void Note_Fault(std::string const & text)
	{
		_Lost++;
		if (_Fault.empty()) {
			_Fault = text;
		}
	}


	// Waits until the asked pictures are written and notes the ones that are not there.
	void Wait_Pictures(void)
	{
		if (_Waiting.empty()) {
			return;
		}
		if (!Backend_Wait_Screenshots(WAIT_MS)) {
			Draw();
			Backend_Wait_Screenshots(WAIT_MS);
		}
		for (std::string const & path : _Waiting) {
			WIN32_FILE_ATTRIBUTE_DATA data = {};
			if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data) || (data.nFileSizeLow == 0 && data.nFileSizeHigh == 0)) {
				Note_Fault("not written: " + path);
			}
		}
		_Waiting.clear();
		Windows_Message_Handler();
	}


	// The request is made first: the frame drawn next is the one it takes.
	void Draw_Picture(std::string const & path)
	{
		DeleteFileA(path.c_str());
		Rect const crop = Crop_Rect();
		Backend_Request_Screenshot(path.c_str(), crop.X, crop.Y, crop.Width, crop.Height, VideoModeWidth, VideoModeHeight);
		Draw();
		_Waiting.push_back(path);
		if (static_cast<int>(_Waiting.size()) >= WAIT_EVERY) {
			Wait_Pictures();
		}
	}


	std::string Picture_Path(std::string const & name, std::string const & extension)
	{
		return(_Folder + "\\" + name + extension);
	}


	// Reads the words after a picture's name: warm N, png, bmp, values KEY v0,v1,...
	bool Read_Picture_Words(Words const & w, size_t index, int & warm, std::string & extension, std::string & key, Words & values, std::string & reply)
	{
		while (index < w.size()) {
			if (Same(w[index], "warm") && Read_Int(w, index + 1, warm) && warm >= 0) {
				index += 2;
			} else if (Same(w[index], "png") || Same(w[index], "bmp")) {
				extension = Same(w[index], "png") ? ".png" : ".bmp";
				index++;
			} else if (Same(w[index], "values") && index + 2 < w.size()) {
				key = w[index + 1];
				std::string value;
				for (char c : w[index + 2] + ",") {
					if (c != ',') {
						value += c;
					} else if (!value.empty()) {
						values.push_back(value);
						value.clear();
					}
				}
				index += 3;
			} else {
				reply = "cannot read from " + w[index];
				return(false);
			}
		}
		if (key.empty()) {
			return(true);
		}
		OptionType const * const option = Find_Option(key);
		if (option == nullptr || values.empty()) {
			reply = "values needs an option and its values";
			return(false);
		}
		for (std::string const & text : values) {
			int value = 0;
			if (!Is_File_Name(text) || !Read_Int(Words{text}, 0, value) || value < option->Low || value > option->High) {
				reply = Format("%s takes %d to %d", option->Key, option->Low, option->High);
				return(false);
			}
		}
		return(true);
	}


	bool Do_Still(Words const & w, std::string & reply)
	{
		if (w.size() < 2 || !Is_File_Name(w[1])) {
			reply = "still NAME [warm N] [bmp] [values KEY v0,v1,...]";
			return(false);
		}
		int warm = STILL_WARM;
		std::string extension = ".png";
		std::string key;
		Words values;
		if (!Read_Picture_Words(w, 2, warm, extension, key, values, reply) || !Is_Crop_Good(reply)) {
			return(false);
		}
		if (values.empty()) {
			values.push_back("");
		}
		_Fault.clear();
		_Lost = 0;
		for (std::string const & value : values) {
			if (!value.empty() && !Set_Option(key, value, reply)) {
				return(false);
			}
			for (int index = 0; index < warm; index++) {
				Draw();
			}
			Draw_Picture(Picture_Path(value.empty() ? w[1] : w[1] + "_" + value, extension));
		}
		Wait_Pictures();
		reply = _Fault.empty() ? Format("%d pictures", static_cast<int>(values.size())) : _Fault;
		return(_Fault.empty());
	}


	bool Do_Film(Words const & w, std::string & reply)
	{
		Take take;
		int warm = 0;
		if (w.size() < 3 || !Is_File_Name(w[1]) || !Read_Int(w, 2, take.Count) || take.Count < 1 || take.Count > 9999) {
			reply = "film NAME COUNT [warm N] [png] [values KEY v0,v1,...]";
			return(false);
		}
		take.Extension = ".bmp";
		if (!Read_Picture_Words(w, 3, warm, take.Extension, take.Key, take.Values, reply) || !Is_Crop_Good(reply)) {
			return(false);
		}
		take.Kind = TAKE_FILM;
		take.Line = _Line;
		take.Name = w[1];
		take.Shot = -warm;
		take.NextAt = _Elapsed;
		take.Step = 1000.0 / _Fps;
		_Fault.clear();
		_Lost = 0;
		_Take = take;
		return(true);
	}


	void Begin_Run(int ticks, bool fast, std::string const & reply)
	{
		_Take = Take();
		_Take.Kind = TAKE_RUN;
		_Take.Line = _Line;
		_Take.Ticks = ticks;
		_Take.NextAt = _Elapsed;
		_Take.Step = fast ? _TickMs * 4.0 : 1000.0 / _Fps;
		_Take.Reply = reply;
	}


	bool Do_Run(Words const & w, std::string & reply)
	{
		int ticks = 0;
		if (!Read_Int(w, 1, ticks) || ticks < 1) {
			reply = "run N [fast]";
			return(false);
		}
		Begin_Run(ticks, w.size() > 2 && Same(w[2], "fast"), "");
		return(true);
	}


	bool Do_Pace(Words const & w, std::string & reply)
	{
		double tick = 0.0;
		double fps = 0.0;
		if (!Read_Number(w, 1, tick) || !Read_Number(w, 2, fps) || tick < 1.0 || tick > 400.0 || fps < 1.0 || fps > 240.0) {
			reply = "pace TICKMS FPS, 1 to 400 and 1 to 240";
			return(false);
		}
		_TickMs = tick;
		_Fps = fps;
		return(true);
	}


	// ---------------------------------------------------------------- the view

	bool Settle_Zoom(void)
	{
		for (int index = 0; index < 400 && !Camera_Zoom_Bench_At_Rest(); index++) {
			Draw();
			Sleep(5);
		}
		return(Camera_Zoom_Bench_At_Rest());
	}


	bool Do_Zoom(Words const & w, std::string & reply)
	{
		double zoom = 0.0;
		if (!Read_Number(w, 1, zoom) || zoom < CAMERA_ZOOM_MIN || zoom > CAMERA_ZOOM_MAX) {
			reply = "zoom F, 1 to 4";
			return(false);
		}
		if (!Camera_Zoom_Bench_Set(static_cast<float>(zoom))) {
			reply = "the match allows no zoom now";
			return(false);
		}
		Draw();
		if (!Settle_Zoom()) {
			reply = "the zoom does not come to rest";
			return(false);
		}
		reply = Format("zoom %.2f", Camera_Zoom());
		return(true);
	}


	bool Do_Cam(Words const & w, std::string & reply)
	{
		Cell cell;
		int dx = 0;
		int dy = 0;
		if (!Read_Cell(w, 1, cell, reply)) {
			return(false);
		}
		if (w.size() > 3 && (!Read_Int(w, 3, dx) || !Read_Int(w, 4, dy))) {
			reply = "cam X Y [dx dy]";
			return(false);
		}
		// A glide still running would pull the view back.
		Settle_Zoom();
		Point2D const want = TacticalMap->Coord_To_Pixel_Absolute(Ground_Coord(cell)) + Point2D(dx, dy);
		TacticalMap->Set_Tactical_Position(want);
		Point2D const got = TacticalMap->Get_Tactical_Position();
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		if (got.X != want.X || got.Y != want.Y) {
			reply = Format("held by the map edge, off by %d %d", got.X - want.X, got.Y - want.Y);
		}
		return(true);
	}


	bool Do_Reveal(Words const &, std::string &)
	{
		Map.Reveal_The_Map(true);
		return(true);
	}


	bool Do_Shroud(Words const &, std::string &)
	{
		Map.Shroud_The_Map();
		return(true);
	}


	bool Do_Look(Words const & w, std::string & reply)
	{
		Cell cell;
		int radius = 0;
		if (!Read_Cell(w, 1, cell, reply)) {
			return(false);
		}
		if (!Read_Int(w, 3, radius) || radius < 0) {
			reply = "look X Y RADIUS";
			return(false);
		}
		// The shroud lies over the picture, so raised ground is uncovered where it appears (MapClass::Sight_From).
		int const lift = Tactical::Z_Lepton_To_Pixel(Ground_Coord(cell).Z) / CELL_PIXEL_W;
		int count = 0;
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				Cell const at(cell.X - lift + dx, cell.Y - lift + dy);
				if (dx * dx + dy * dy <= radius * radius + radius && Map.In_Playable_Radar(at) && Map.Map_Cell(at, PlayerPtr)) {
					count++;
				}
			}
		}
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		reply = Format("%d cells", count);
		return(true);
	}


	bool Do_Weather(Words const & w, std::string & reply)
	{
		int level = -1;
		int mode = -1;
		int moon = -1;
		double hour = -1.0;
		if (w.size() < 6 || !Read_Int(w, 3, level) || !Read_Number(w, 4, hour) || !Read_Int(w, 5, mode) || (w.size() > 6 && !Read_Int(w, 6, moon))) {
			reply = "weather ENV KIND LEVEL HOUR MODE [MOON]";
			return(false);
		}
		if (!Same(w[1], "Auto") && static_cast<int>(Atmosphere::Env_From_Name(w[1].c_str(), static_cast<Atmosphere::Env>(-1))) < 0) {
			reply = "no environment " + w[1];
			return(false);
		}
		if (!Same(w[2], "Keep") && !Same(w[2], "None") && Atmosphere::Kind_From_Name(w[2].c_str()) == Atmosphere::KIND_NONE) {
			reply = "no weather " + w[2];
			return(false);
		}
		IonStormClass::Bench_Set_Atmosphere(w[1].c_str(), w[2].c_str(), level, static_cast<int>(std::floor(hour)), mode);
		IonStormClass::Bench_Hold_Hour(static_cast<float>(hour));
		if (moon >= 0) {
			IonStormClass::Bench_Set_Moon(moon);
		}
		Begin_Run(WEATHER_TICKS, false, "settled");
		return(true);
	}


	bool Do_Power(Words const & w, std::string & reply)
	{
		int percent = 0;
		if (w.size() > 1 && Same(w[1], "off")) {
			_Power = 0;
			PlayerPtr->RecalcPower = true;
			return(true);
		}
		if (!Read_Int(w, 1, percent) || percent < 1 || percent > 1000) {
			reply = "power PERCENT or power off";
			return(false);
		}
		_Power = percent;
		Hold_Power();
		reply = Format("power %d drain %d", PlayerPtr->Power, PlayerPtr->Drain);
		return(true);
	}


	bool Do_Rect(Words const & w, std::string & reply)
	{
		Rect const old = _Crop;
		bool const centred = _CropCentred;
		int v[4] = {};
		if (w.size() > 1 && Same(w[1], "full")) {
			_Crop = Rect(0, 0, VideoModeWidth, VideoModeHeight);
			_CropCentred = false;
		} else if (w.size() > 1 && (Same(w[1], "centre") || Same(w[1], "center"))) {
			if (!Read_Int(w, 2, v[2]) || !Read_Int(w, 3, v[3])) {
				reply = "rect centre W H";
				return(false);
			}
			_Crop = Rect(0, 0, v[2], v[3]);
			_CropCentred = true;
		} else {
			for (int index = 0; index < 4; index++) {
				if (!Read_Int(w, index + 1, v[index])) {
					reply = "rect X Y W H, rect centre W H or rect full";
					return(false);
				}
			}
			_Crop = Rect(v[0], v[1], v[2], v[3]);
			_CropCentred = false;
		}
		if (!Is_Crop_Good(reply)) {
			_Crop = old;
			_CropCentred = centred;
			return(false);
		}
		Rect const crop = Crop_Rect();
		reply = Format("%d %d %d %d", crop.X, crop.Y, crop.Width, crop.Height);
		return(true);
	}


	// ---------------------------------------------------------------- reports

	bool Do_List(Words const & w, std::string & reply)
	{
		Cell centre;
		int radius = 0;
		if (!Read_Cell(w, 1, centre, reply)) {
			return(false);
		}
		if (!Read_Int(w, 3, radius)) {
			reply = "list X Y RADIUS";
			return(false);
		}
		int count = 0;
		for (int index = 0; index < Technos.Count(); index++) {
			TechnoClass * const techno = Technos[index];
			if (techno == nullptr || !techno->IsActive || techno->IsInLimbo || techno->TClass == nullptr) {
				continue;
			}
			Cell const at = techno->Center_Coord().As_Cell();
			if (std::abs(at.X - centre.X) > radius || std::abs(at.Y - centre.Y) > radius) {
				continue;
			}
			std::string tag;
			for (Tag const & entry : _Tags) {
				if (entry.ID == techno->ID) {
					tag = " as " + entry.Name;
				}
			}
			Say(_Line, Format("+ id=%d%s %s %s cell %d %d strength %d%% facing %d %s inside %d", techno->ID, tag.c_str(), techno->TClass->Name(),
				techno->House != nullptr && techno->House->Class != nullptr ? techno->House->Class->Name() : "-", at.X, at.Y,
				static_cast<int>(techno->HealthRatio * 100.0 + 0.5), static_cast<int>(techno->PrimaryFacing.Current().Round_To_256()),
				MissionClass::Mission_Name(techno->Get_Mission()), techno->Cargo.How_Many()));
			count++;
		}
		reply = Format("%d objects", count);
		return(true);
	}


	bool Do_Where(Words const &, std::string & reply)
	{
		Rect const & area = Tactical_Screen_Rect();
		Point2D const middle(TacticalRect.X + TacticalRect.Width / 2, TacticalRect.Y + TacticalRect.Height / 2);
		Cell const cell = TacticalMap->Pixel_To_Cell(middle);
		Rect const crop = Crop_Rect();
		int phase = -1;
		bool clock = false;
		IonStormClass::Clock_Phase(phase, clock);
		reply = Format("cell %d %d zoom %.2f tactical %d %d %d %d rect %d %d %d %d frame %dx%d night %d hour %.2f tick %d power %d/%d houses %d",
			cell.X, cell.Y, Camera_Zoom(), area.X, area.Y, area.Width, area.Height, crop.X, crop.Y, crop.Width, crop.Height,
			VideoModeWidth, VideoModeHeight, IonStormClass::Render_Night_Level(), phase >= 0 ? phase * 24.0 / 65536.0 : -1.0,
			static_cast<int>(Frame), PlayerPtr->Power, PlayerPtr->Drain, Houses.Count());
		return(true);
	}


	// One word a cell: the land's letter, its height, and a slash on a slope.
	bool Do_Terrain(Words const & w, std::string & reply)
	{
		static char const _letters[] = "CRWKLTBGIAUE";
		static_assert(sizeof(_letters) - 1 == LAND_COUNT, "one letter for each land type");
		Cell centre;
		int radius = 0;
		if (!Read_Cell(w, 1, centre, reply)) {
			return(false);
		}
		if (!Read_Int(w, 3, radius) || radius < 0 || radius > 60) {
			reply = "terrain X Y RADIUS, up to 60";
			return(false);
		}
		for (int y = centre.Y - radius; y <= centre.Y + radius; y++) {
			std::string row = Format("+ y=%d x=%d:", y, centre.X - radius);
			for (int x = centre.X - radius; x <= centre.X + radius; x++) {
				Cell const cell(x, y);
				if (!Map.In_Radar(cell)) {
					row += " --";
					continue;
				}
				CellClass const & cc = Map[cell];
				int const land = static_cast<int>(cc.Land_Type());
				row += Format(" %c%d%s", land >= 0 && land < LAND_COUNT ? _letters[land] : '?', static_cast<int>(cc.Height), cc.Ramp != RAMP_NONE ? "/" : "");
			}
			Say(_Line, row);
		}
		reply = "C clear R road W water K rock L wall T tiberium B beach G rough I ice A rails U tunnel E weeds";
		return(true);
	}


	bool Do_Clear(Words const &, std::string &)
	{
		Clear_Effects();
		return(true);
	}


	// The Options pages run on the real clock, so the recorder lets go of it for their pictures.
	bool Do_Pages(Words const &, std::string &)
	{
		Backend_Wait_Screenshots(5000);
		PreviewFilm::Running = false;
		Shell_Options_Preview_Match_Shoot();
		PreviewFilm::Running = true;
		return(true);
	}


	bool Do_Quit(Words const &, std::string &)
	{
		Backend_Wait_Screenshots(5000);
		Say(_Line, "ok");
		ExitProcess(0);
	}


	struct CommandType
	{
		char const * Name;
		bool (*Do)(Words const & w, std::string & reply);
		bool IsCue;				// May wait for a picture of a film with @N.
	};

	CommandType const _Commands[] = {
		{"run", Do_Run, false},
		{"pace", Do_Pace, false},
		{"pages", Do_Pages, false},
		{"quit", Do_Quit, false},
		{"reveal", Do_Reveal, true},
		{"shroud", Do_Shroud, true},
		{"look", Do_Look, true},
		{"cam", Do_Cam, false},
		{"zoom", Do_Zoom, false},
		{"weather", Do_Weather, false},
		{"place", Do_Place, true},
		{"remove", Do_Remove, true},
		{"sweep", Do_Sweep, true},
		{"cleareffects", Do_Clear, true},
		{"move", Do_Move, true},
		{"face", Do_Face, true},
		{"attack", Do_Attack, true},
		{"stop", Do_Stop, true},
		{"hurt", Do_Hurt, true},
		{"kill", Do_Kill, true},
		{"garrison", Do_Garrison, true},
		{"select", Do_Select, true},
		{"deselect", Do_Deselect, true},
		{"blast", Do_Blast, true},
		{"anim", Do_Anim, true},
		{"idle", Do_Idle, true},
		{"power", Do_Power, true},
		{"set", Do_Set, true},
		{"rect", Do_Rect, false},
		{"still", Do_Still, false},
		{"film", Do_Film, false},
		{"list", Do_List, false},
		{"where", Do_Where, false},
		{"terrain", Do_Terrain, false},
	};


	CommandType const * Find_Command_Type(std::string const & name)
	{
		for (CommandType const & command : _Commands) {
			if (Same(name, command.Name)) {
				return(&command);
			}
		}
		return(nullptr);
	}


	// ---------------------------------------------------------------- the command file

	void Read_File(void)
	{
		std::string const path = _Folder + "\\commands.txt";
		FILE * file = _fsopen(path.c_str(), "rb", _SH_DENYNO);
		if (file == nullptr) {
			return;
		}
		if (fseek(file, _ReadAt, SEEK_SET) == 0) {
			char buffer[4096];
			size_t count = 0;
			while ((count = fread(buffer, 1, sizeof(buffer), file)) > 0) {
				_ReadAt += static_cast<long>(count);
				for (size_t index = 0; index < count; index++) {
					// Printable characters only, which also reads what a shell wrote as UTF-16 or with a byte order mark.
					char const c = buffer[index];
					if (c == '\n' || c == '\t' || (c >= ' ' && c < 127)) {
						_Unread += c;
					}
				}
			}
		}
		fclose(file);
	}


	bool Next_Line(std::string & line)
	{
		size_t const end = _Unread.find('\n');
		if (end == std::string::npos) {
			return(false);
		}
		line = _Unread.substr(0, end);
		_Unread.erase(0, end + 1);
		_Line++;
		return(true);
	}


	Words Split(std::string const & line)
	{
		Words words;
		std::string word;
		for (char c : line + " ") {
			if (c != ' ' && c != '\t') {
				word += c;
			} else if (!word.empty()) {
				words.push_back(word);
				word.clear();
			}
		}
		return(words);
	}


	void Run_Line(std::string const & line)
	{
		Words words = Split(line);
		if (words.empty() || words[0][0] == '#') {
			return;
		}

		int shot = -1;
		size_t const at = words[0].find('@');
		if (at != std::string::npos) {
			if (!Read_Int(Words{words[0].substr(at + 1)}, 0, shot) || shot < 0) {
				Say(_Line, "ERROR the number after @ is a picture, from 0");
				return;
			}
			words[0].erase(at);
		}
		CommandType const * const command = Find_Command_Type(words[0]);
		if (command == nullptr) {
			Say(_Line, "ERROR no command " + words[0]);
			return;
		}
		if (shot >= 0) {
			if (!command->IsCue) {
				Say(_Line, "ERROR " + words[0] + " cannot wait for a picture");
				return;
			}
			Cue cue;
			cue.Line = _Line;
			cue.Shot = shot;
			cue.Command = words;
			_Cues.push_back(cue);
			Say(_Line, Format("ok waits for picture %d", shot));
			return;
		}

		std::string reply;
		bool const done = command->Do(words, reply);
		if (!done) {
			Say(_Line, "ERROR " + (reply.empty() ? std::string("failed") : reply));
		} else if (_Take.Kind == TAKE_NONE) {
			Say(_Line, reply.empty() ? "ok" : "ok " + reply);
		}
	}


	// ---------------------------------------------------------------- takes

	void Play_Cues(int shot)
	{
		for (Cue const & cue : _Cues) {
			if (cue.Shot != shot) {
				continue;
			}
			std::string reply;
			CommandType const * const command = Find_Command_Type(cue.Command[0]);
			if (command != nullptr && command->Do(cue.Command, reply)) {
				Say(cue.Line, Format("+ picture %d %s", shot, reply.c_str()));
			} else {
				Say(cue.Line, Format("ERROR picture %d %s", shot, reply.c_str()));
				Note_Fault(Format("the command of line %d failed", cue.Line));
			}
		}
	}


	void Take_Shot(void)
	{
		int const shot = _Take.Shot++;
		if (shot < 0) {
			Draw();
			return;
		}
		Play_Cues(shot);
		if (_Take.Values.empty()) {
			Draw_Picture(Picture_Path(Format("%s_%04d", _Take.Name.c_str(), shot), _Take.Extension));
			return;
		}
		for (std::string const & value : _Take.Values) {
			std::string reply;
			if (!Set_Option(_Take.Key, value, reply)) {
				Note_Fault(reply);
			}
			Draw_Picture(Picture_Path(Format("%s_%s_%04d", _Take.Name.c_str(), value.c_str(), shot), _Take.Extension));
		}
	}


	void End_Take(void)
	{
		if (_Take.Kind == TAKE_FILM) {
			Wait_Pictures();
			for (Cue const & cue : _Cues) {
				if (cue.Shot >= _Take.Count) {
					Say(cue.Line, Format("ERROR the film ended before picture %d", cue.Shot));
				}
			}
			_Cues.clear();
			if (_Fault.empty()) {
				Say(_Take.Line, Format("ok %s %d pictures", _Take.Name.c_str(), _Take.Count));
			} else {
				Say(_Take.Line, Format("ERROR %d faults, first: %s", _Lost, _Fault.c_str()));
			}
		} else {
			Say(_Take.Line, _Take.Reply.empty() ? Format("ok tick %d", static_cast<int>(Frame)) : "ok " + _Take.Reply);
		}
		_Take = Take();
	}


	// Draws what is due before the next tick. True when the take is over, false when it needs that tick.
	bool Play_Take(void)
	{
		double const end = _TickAt + _TickMs;
		for (;;) {
			if (_Take.Kind == TAKE_FILM ? _Take.Shot >= _Take.Count : _Take.Ticks <= 0) {
				End_Take();
				return(true);
			}
			if (_Take.NextAt >= end - DUE_SLACK) {
				break;
			}
			_Elapsed = std::max(_Elapsed, _Take.NextAt);
			if (_Take.Kind == TAKE_FILM) {
				Take_Shot();
			} else {
				Draw();
			}
			_Take.NextAt += _Take.Step;
		}
		_Elapsed = std::max(_Elapsed, end);
		return(false);
	}


	// Waits for the next line while the match stands still. False when the run is being closed.
	bool Wait_Line(std::string & line)
	{
		for (;;) {
			if (Next_Line(line)) {
				return(true);
			}
			Read_File();
			if (_Unread.find('\n') != std::string::npos) {
				continue;
			}
			for (int index = 0; index < 10; index++) {
				Windows_Message_Handler();
				Call_Back();
				if (!GameActive || Spawner_Background_Quit()) {
					GameActive = false;
					return(false);
				}
				Sleep(10);
			}
		}
	}


	bool Start(void)
	{
		char const * const folder = Holo_Shot_Folder();
		if (folder == nullptr || PlayerPtr == nullptr || TacticalMap == nullptr) {
			DebugString("PREVIEW not started: no folder or no match\n");
			return(false);
		}
		_Folder = folder;
		CreateDirectoryA(_Folder.c_str(), nullptr);
		DeleteFileA((_Folder + "\\status.txt").c_str());
		if (Spawner_Frame_Checksum()) {
			Say(0, "ERROR FrameChecksum is on, which stops the clocks the pictures need");
			return(false);
		}

		LARGE_INTEGER count = {};
		LARGE_INTEGER rate = {};
		QueryPerformanceFrequency(&rate);
		QueryPerformanceCounter(&count);
		_CountsPerMs = static_cast<double>(rate.QuadPart) / 1000.0;
		_BaseCounts = count.QuadPart;
		_BaseMs = static_cast<unsigned>(timeGetTime());
		PreviewFilm::Running = true;
		_Started = true;

		// The starting armies stay off the map; the stage is set by hand.
		if (StartDelivery::Is_Active()) {
			StartDelivery::Reset();
		}
		// A flying transport is already on its way after the first tick.
		for (int index = Technos.Count() - 1; index >= 0; index--) {
			TechnoClass * const techno = index < Technos.Count() ? Technos[index] : nullptr;
			if (techno == nullptr || !techno->IsActive || techno->IsInLimbo || techno->RTTI == RTTI_BUILDING || techno->House == nullptr || techno->House->Class->IsMultiplayPassive) {
				continue;
			}
			Take_Off_Map(techno);
		}
		Backend_Set_Screenshot_Full(true);
		AccessOptions.ReduceFlashes = ACCESS_FLASHES_FULL;
		AccessOptions.ScreenShake = false;
		AccessOptions.AnnouncerCaptions = false;
		AA3DOptions.WorldSsaaMode = static_cast<int>(AA3D::WorldSsaaMode::X1);
		Options.CameraZoom = true;
		Options.ToolTips = false;
		_Crop = Rect(0, 0, VideoModeWidth, VideoModeHeight);

		std::string reply;
		Do_Zoom(Words{"zoom", "1"}, reply);
		Do_Where(Words{"where"}, reply);
		Say(0, "ok ready " + reply);
		return(true);
	}
}


long long PreviewFilm::Counts(void)
{
	return(_BaseCounts + static_cast<long long>(_Elapsed * _CountsPerMs));
}


unsigned PreviewFilm::Ms(void)
{
	return(_BaseMs + static_cast<unsigned>(static_cast<long long>(_Elapsed)));
}


double PreviewFilm::Tick_Ms(void)
{
	return(_TickMs);
}


void PreviewFilm::Tick(void)
{
	if (_Dead) {
		return;
	}
	if (!_Started && !Start()) {
		_Dead = true;
		return;
	}

	_TickAt = _Elapsed;
	Hold_Power();
	if (_Take.Kind != TAKE_NONE) {
		if (_Take.Kind == TAKE_RUN) {
			_Take.Ticks--;
			Windows_Message_Handler();
		}
		if (!Play_Take()) {
			return;
		}
	}

	std::string line;
	while (Wait_Line(line)) {
		Run_Line(line);
		if (_Take.Kind != TAKE_NONE && !Play_Take()) {
			return;
		}
	}
}
