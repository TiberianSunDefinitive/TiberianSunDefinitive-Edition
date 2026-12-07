/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "tacitus.h"

#include "_map.h"
#include "_rules.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "buildgrid.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "conquer.h"
#include "dbgprint.h"
#include "factory.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "ilocos.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "stimer.h"
#include "tacitusmath.h"
#include "unit.h"
#include "unittype.h"
#include "vox.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <vector>

namespace
{
	// Save format that added the mode's state (saveload.cpp, SaveFormat_TacitusFragments).
	constexpr unsigned SAVE_FORMAT = 0x000230;
	constexpr int MAX_FRAGMENTS = TacitusMath::MAX_FRAGMENTS;
	constexpr int AI_TICK = 45;

	/*
	 * Configuration: [TacitusFragments] in the mode's rule overlay (TACITUS.INI). The code
	 * defaults are the same values, so a missing file plays the same match. Read again for each
	 * match and after a load.
	 */
	char const * const SECTION = "TacitusFragments";

	struct TacitusConfigType
	{
		bool Loaded;
		int Mode;
		int Fragments;			// The match's fragment count the ladder was read for.
		TacitusMath::LadderType Ladder;
		int RaidSeconds;
		int DecodeSeconds;
		int CarrierPercent;
	};
	TacitusConfigType Config{};

	enum FragmentStateType : int {
		FRAGMENT_GROUND,
		FRAGMENT_CARRIED,
		FRAGMENT_STORED
	};

	/*
	 * Match state: saved (Tacitus::Serialize) and in the sync check (Tacitus::CRC). Times are
	 * game frames, never the modes' clock, which reads the wall clock in skirmish.
	 */
	struct FragmentType
	{
		int State;					// FragmentStateType
		short X;					// On the ground: where it lies. Carried: the carrier's cell at the last
		short Y;					// frame. Stored: the store's centre cell.
		TechnoClass * Holder;		// The carrier or the store; NULL on the ground.
		int Owner;					// HeapID of the house whose unit picked it up, -1 on the ground.
		TechnoClass * Raider;		// An enemy unit taking it out of its store, or NULL.
		int RaidFrames;
		bool Settle;				// Dropped: to be moved to the nearest open cell at the next frame.
	};

	struct TacitusStateType
	{
		bool Started;
		bool Decided;
		int Total;
		int DecodeHouse;			// HeapID of a house of the decoding team, or -1.
		int DecodeEnd;				// The frame the countdown ends, or -1.
		int Winner;					// HeapID of a house of the winning team, or -1.
		FragmentType Fragments[MAX_FRAGMENTS];
	};
	TacitusStateType State{};

	void Clear_Fragment(FragmentType & fragment)
	{
		fragment = FragmentType{};
		fragment.Owner = -1;
	}

	void Load_Config(void)
	{
		int const mode = Session.Options.GameMode;
		if (Config.Loaded && Config.Mode == mode && Config.Fragments == State.Total) {
			return;
		}
		Config.Loaded = true;
		Config.Mode = mode;
		Config.Fragments = State.Total;

		CCINIClass ini;
		GameModes::Rules_Overlay(ini);
		char text[64];
		ini.Get_String(SECTION, State.Total >= 7 ? "Ladder7" : "Ladder5", "", text, sizeof(text));
		Config.Ladder = TacitusMath::Parse_Ladder(text, State.Total >= 7 ? 7 : 5);
		Config.RaidSeconds = std::clamp(ini.Get_Int(SECTION, "RaidSeconds", 6), 1, 120);
		Config.DecodeSeconds = std::clamp(ini.Get_Int(SECTION, "DecodeSeconds", 90), 0, 1800);
		Config.CarrierPercent = std::clamp(ini.Get_Int(SECTION, "CarrierSpeed", 75), 10, 100);
	}

	bool Takes_Part(HouseClass const * house)
	{
		return(house != NULL && !house->IsObserver && !house->IsDefeated && house->Class->IsMultiplay && !house->Class->IsMultiplayPassive);
	}

	bool Same_Team(HouseClass const * a, HouseClass const * b)
	{
		return(a != NULL && b != NULL && (a == b || (a->Is_Ally(b) && b->Is_Ally(a))));
	}

	HouseClass * House_Of(int id)
	{
		return((id >= 0 && id < Houses.Count()) ? Houses[id] : NULL);
	}

	// Speech only: is the house on the team of the player at this machine?
	bool Is_Local_Team(HouseClass const * house)
	{
		return(PlayerPtr != NULL && !PlayerPtr->IsObserver && Same_Team(PlayerPtr, house));
	}

	CDTimerClass<SystemTimerClass> RaidVoiceDelay;

	Cell Cell_Of(FragmentType const & fragment)
	{
		return(Cell(fragment.X, fragment.Y));
	}

	void Set_Cell(FragmentType & fragment, Cell const & cell)
	{
		fragment.X = cell.X;
		fragment.Y = cell.Y;
	}

	void Announce(char const * text)
	{
		if (PlayerPtr == NULL) {
			return;
		}
		char buffer[128];
		std::snprintf(buffer, sizeof(buffer), "%s", text);
		Session.Messages.Add_Message(NULL, 0, buffer, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	bool Is_Ground_Locomotor(TechnoTypeClass const * type)
	{
		CLSID const & loco = type->Locomotor;
		return(loco == CLSID_DriveLocomotion || loco == CLSID_WheeledLocomotion || loco == CLSID_HoverLocomotion || loco == CLSID_WalkLocomotion || loco == CLSID_MechLocomotion);
	}

	// A ground unit on the map that may carry: not an aircraft, jumpjet or subterranean unit, not a
	// harvester and not a base unit.
	bool Can_Carry(ObjectClass const * object)
	{
		if (object == NULL || !object->Is_Foot() || object->IsInLimbo || object->Strength <= 0) {
			return(false);
		}
		if (object->RTTI != RTTI_UNIT && object->RTTI != RTTI_INFANTRY) {
			return(false);
		}
		FootClass const * foot = (FootClass const *)object;
		if (!foot->IsActive || !Takes_Part(foot->House)) {
			return(false);
		}
		TechnoTypeClass const * type = foot->TClass;
		if (type == NULL || type->IsSubterranean || !Is_Ground_Locomotor(type) || Rule->Is_Base_Unit(type)) {
			return(false);
		}
		if (object->RTTI == RTTI_INFANTRY && ((InfantryClass const *)object)->Class->IsJumpJet) {
			return(false);
		}
		if (object->RTTI == RTTI_UNIT) {
			UnitTypeClass const * utype = ((UnitClass const *)object)->Class;
			if (utype->IsToHarvest || utype->IsToVeinHarvest || utype->DeploysInto != NULL) {
				return(false);
			}
		}
		return(true);
	}

	bool Carries(TechnoClass const * techno)
	{
		for (int index = 0; index < State.Total; index++) {
			FragmentType const & fragment = State.Fragments[index];
			if (fragment.State == FRAGMENT_CARRIED && fragment.Holder == techno) {
				return(true);
			}
		}
		return(false);
	}

	bool Raids(TechnoClass const * techno)
	{
		for (int index = 0; index < State.Total; index++) {
			if (State.Fragments[index].Raider == techno) {
				return(true);
			}
		}
		return(false);
	}

	// Where a building ranks as a store: 0 construction yard, then war factory, barracks, refinery
	// and power plant; -1 when it cannot store.
	int Store_Rank(BuildingClass const * building)
	{
		BuildingTypeClass const * type = building->Class;
		if (type->IsConstructionYard) return(0);
		auto listed = [&](TypeList<BuildingTypeClass const *> const & list) {
			for (int index = 0; index < list.Count(); index++) {
				if (list[index] == type) return(true);
			}
			return(false);
		};
		if (listed(Rule->BuildWeapons)) return(1);
		if (listed(Rule->BuildBarracks)) return(2);
		if (listed(Rule->BuildRefinery) || type->IsRefinery) return(3);
		if (listed(Rule->BuildPower)) return(4);
		return(-1);
	}

	bool Is_Standing(BuildingClass const * building)
	{
		return(building != NULL && !building->IsInLimbo && building->IsActive && building->Strength > 0);
	}

	// The best store rank among the team's standing buildings, or -1 when it has none.
	int Team_Store_Rank(HouseClass const * house)
	{
		int best = -1;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (!Is_Standing(building) || !Same_Team(house, building->House)) continue;
			int const rank = Store_Rank(building);
			if (rank >= 0 && (best < 0 || rank < best)) {
				best = rank;
			}
		}
		return(best);
	}

	bool Is_Store_For(BuildingClass const * building, HouseClass const * house)
	{
		if (!Is_Standing(building) || !Same_Team(house, building->House)) {
			return(false);
		}
		int const rank = Store_Rank(building);
		return(rank >= 0 && rank == Team_Store_Rank(house));
	}

	bool Is_Next_To(Cell const & cell, BuildingClass const * building)
	{
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				Cell const beside(cell.X + dx, cell.Y + dy);
				if (Map.In_Local_Radar(beside) && Map[beside].Cell_Building() == building) {
					return(true);
				}
			}
		}
		return(false);
	}

	int Store_Reach(BuildingClass const * building)
	{
		return((std::max(building->Class->Width(), building->Class->Height()) + 1) / 2 + 2);
	}

	bool Is_Fragment_Cell(Cell const & cell, int except)
	{
		for (int index = 0; index < State.Total; index++) {
			FragmentType const & fragment = State.Fragments[index];
			if (index != except && fragment.State == FRAGMENT_GROUND && Cell_Of(fragment) == cell) {
				return(true);
			}
		}
		return(false);
	}

	bool Is_Open(Cell const & cell)
	{
		return(Map.In_Local_Radar(cell) && Map[cell].Is_Clear_To_Move(SPEED_TRACK, true, true) && Map[cell].Cell_Building() == NULL);
	}

	Cell Open_Cell(Cell const & want, int except, int reach, bool plateau);

	// As Open_Cell, then without the plateau and over a wider reach, so a fragment ends on a cell a
	// ground unit can stand on wherever the map has one.
	Cell Land_Cell(Cell const & want, int except, int reach, bool plateau)
	{
		Cell cell = Open_Cell(want, except, reach, plateau);
		if (!Is_Open(cell) || Is_Fragment_Cell(cell, except)) {
			cell = Open_Cell(want, except, 64, false);
		}
		return(cell);
	}

	// The nearest open cell to the wanted one that no other ground fragment lies on, or the wanted
	// cell when none is found. With plateau set the cells around it must be open too.
	Cell Open_Cell(Cell const & want, int except, int reach, bool plateau)
	{
		for (int radius = 0; radius <= reach; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
					Cell const cell(want.X + dx, want.Y + dy);
					if (!Is_Open(cell) || Is_Fragment_Cell(cell, except)) continue;
					bool open = true;
					for (int ny = -1; ny <= 1 && open && plateau; ny++) {
						for (int nx = -1; nx <= 1 && open; nx++) {
							open = Is_Open(Cell(cell.X + nx, cell.Y + ny));
						}
					}
					if (open) return(cell);
				}
			}
		}
		return(want);
	}

	void Drop(FragmentType & fragment, char const * why)
	{
		HouseClass const * owner = House_Of(fragment.Owner);
		bool const stored = fragment.State == FRAGMENT_STORED;
		fragment.State = FRAGMENT_GROUND;
		fragment.Holder = NULL;
		fragment.Owner = -1;
		fragment.Raider = NULL;
		fragment.RaidFrames = 0;
		fragment.Settle = true;
		if (owner != NULL) {
			char text[128];
			std::snprintf(text, sizeof(text), stored ? "%s lost a Tacitus fragment (%s)." : "%s dropped a Tacitus fragment (%s).", (char const *)owner->IniName, why);
			Announce(text);
			if (Is_Local_Team(owner)) {
				Speak(VOX_TACITUS_FRAGMENT_LOST);
			}
		}
	}

	struct TeamTableType
	{
		HouseClass * Lead[MAX_PLAYERS * 2];		// The first house of each team, in house order.
		int Stored[MAX_PLAYERS * 2];
		int Count;
	};

	TeamTableType Team_Table(void)
	{
		TeamTableType table{};
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Takes_Part(house)) continue;
			bool known = false;
			for (int team = 0; team < table.Count && !known; team++) {
				known = Same_Team(table.Lead[team], house);
			}
			if (!known && table.Count < (int)std::size(table.Lead)) {
				table.Lead[table.Count++] = house;
			}
		}
		for (int index = 0; index < State.Total; index++) {
			FragmentType const & fragment = State.Fragments[index];
			if (fragment.State != FRAGMENT_STORED) continue;
			for (int team = 0; team < table.Count; team++) {
				if (Same_Team(table.Lead[team], House_Of(fragment.Owner))) {
					table.Stored[team]++;
					break;
				}
			}
		}
		return(table);
	}

	int Team_Stored(TeamTableType const & table, HouseClass const * house)
	{
		for (int team = 0; team < table.Count; team++) {
			if (Same_Team(table.Lead[team], house)) return(table.Stored[team]);
		}
		return(0);
	}

	int Leader_Stored(TeamTableType const & table)
	{
		int best = 0;
		for (int team = 0; team < table.Count; team++) {
			best = std::max(best, table.Stored[team]);
		}
		return(best);
	}

	// A drop or a raid that set a house back: what it no longer may build leaves its factories,
	// paid in full. A factory of a build queue that is not selected is left alone.
	void Cancel_Above(HouseClass * house, int level)
	{
		std::vector<FactoryClass *> factories;
		for (int index = 0; index < Factories.Count(); index++) {
			if (Factories[index] != NULL && Factories[index]->Get_House() == house) {
				factories.push_back(Factories[index]);
			}
		}
		auto unqueue = [&](FactoryClass * factory, TechnoTypeClass const * type) {
			if (type->Level > level) {
				while (factory->Remove_From_Queue(type)) {}
			}
		};
		for (FactoryClass * factory : factories) {
			for (int index = 0; index < BuildingTypes.Count(); index++) unqueue(factory, BuildingTypes[index]);
			for (int index = 0; index < UnitTypes.Count(); index++) unqueue(factory, UnitTypes[index]);
			for (int index = 0; index < InfantryTypes.Count(); index++) unqueue(factory, InfantryTypes[index]);
			for (int index = 0; index < AircraftTypes.Count(); index++) unqueue(factory, AircraftTypes[index]);
		}
		for (FactoryClass * factory : factories) {
			TechnoClass const * object = factory->Get_Object();
			if (object == NULL || object->TClass->Level <= level) continue;
			RTTIType const rtti = object->TClass->RTTI;
			int const id = object->TClass->Fetch_Heap_ID();
			if (house->Fetch_Factory(rtti, id) == factory) {
				house->Abandon_Production(rtti, id);
			}
		}
		if (house == PlayerPtr) {
			Map.Column[0].Flag_To_Redraw();
			Map.Column[1].Flag_To_Redraw();
		}
	}

	void Apply_Levels(TeamTableType const & table)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Takes_Part(house)) continue;
			int const level = TacitusMath::Level_For(Config.Ladder, Team_Stored(table, house));
			int const before = house->Control.TechLevel;
			if (level == before) continue;
			house->Control.TechLevel = level;
			house->IsRecalcNeeded = true;
			if (level < before) {
				Cancel_Above(house, level);
			}
			DebugString("Tacitus Fragments: %s tech level %d -> %d at frame %d\n", (char const *)house->IniName, before, level, (int)Frame);
			if (house == PlayerPtr) {
				char text[96];
				std::snprintf(text, sizeof(text), "Tacitus Fragments: tech level %d.", level);
				Announce(text);
				if (level > before) {
					Speak(VOX_NEW_CONSTRUCT);
				}
			}
		}
	}

	void Pick_Up(FragmentType & fragment, FootClass * carrier, bool quiet)
	{
		fragment.State = FRAGMENT_CARRIED;
		fragment.Holder = carrier;
		fragment.Owner = carrier->House->HeapID;
		fragment.Raider = NULL;
		fragment.RaidFrames = 0;
		fragment.Settle = false;
		Set_Cell(fragment, carrier->Center_Coord().As_Cell());
		if (carrier->Cloak == CLOAKED || carrier->Cloak == CLOAKING) {
			carrier->Do_Uncloak(true);
		}
		if (quiet) {
			return;
		}
		char text[128];
		std::snprintf(text, sizeof(text), "%s picked up a Tacitus fragment.", (char const *)carrier->House->IniName);
		Announce(text);
	}

	void Store(FragmentType & fragment, BuildingClass * store)
	{
		fragment.State = FRAGMENT_STORED;
		fragment.Holder = store;
		fragment.Raider = NULL;
		fragment.RaidFrames = 0;
		Set_Cell(fragment, store->Center_Coord().As_Cell());
		HouseClass const * owner = House_Of(fragment.Owner);
		char text[128];
		std::snprintf(text, sizeof(text), "%s stored a Tacitus fragment.", owner != NULL ? (char const *)owner->IniName : "A player");
		Announce(text);
		if (Is_Local_Team(owner)) {
			Speak(VOX_TACITUS_FRAGMENT_RECOVERED);
		}
	}

	// Ground fragments go to the first unit able to carry that stands on their cell, in the cell's
	// occupier order.
	void Pickups(void)
	{
		for (int index = 0; index < State.Total; index++) {
			FragmentType & fragment = State.Fragments[index];
			if (fragment.State != FRAGMENT_GROUND) continue;
			// Also one a building, a wall or a fallen bridge has since closed off.
			if (fragment.Settle || !Is_Open(Cell_Of(fragment))) {
				Set_Cell(fragment, Land_Cell(Cell_Of(fragment), index, 16, false));
				fragment.Settle = false;
			}
			Cell const cell = Cell_Of(fragment);
			if (!Map.In_Local_Radar(cell)) continue;
			for (ObjectClass * object = Map[cell].Cell_Occupier(); object != NULL; object = object->Next) {
				if (Can_Carry(object) && !Carries((TechnoClass const *)object)) {
					Pick_Up(fragment, (FootClass *)object, false);
					break;
				}
			}
		}
	}

	// Carriers: dropped when they left play or changed side, stored when next to a store.
	void Carriers(void)
	{
		for (int index = 0; index < State.Total; index++) {
			FragmentType & fragment = State.Fragments[index];
			if (fragment.State != FRAGMENT_CARRIED) continue;
			TechnoClass * carrier = fragment.Holder;
			if (carrier == NULL || carrier->IsInLimbo || !carrier->IsActive || carrier->Strength <= 0
				|| !Same_Team(carrier->House, House_Of(fragment.Owner))) {
				Drop(fragment, "carrier lost");
				continue;
			}
			Cell const at = carrier->Center_Coord().As_Cell();
			Set_Cell(fragment, at);
			for (int dy = -1; dy <= 1 && fragment.State == FRAGMENT_CARRIED; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					Cell const beside(at.X + dx, at.Y + dy);
					if (!Map.In_Local_Radar(beside)) continue;
					BuildingClass * building = Map[beside].Cell_Building();
					if (building != NULL && Is_Store_For(building, carrier->House)) {
						Store(fragment, building);
						break;
					}
				}
			}
		}
	}

	bool Is_Raider_For(ObjectClass const * object, FragmentType const & fragment, BuildingClass const * store)
	{
		if (!Can_Carry(object)) {
			return(false);
		}
		FootClass const * foot = (FootClass const *)object;
		return(!Same_Team(foot->House, House_Of(fragment.Owner)) && !Same_Team(foot->House, store->House) && !Carries(foot)
			&& !foot->Locomotion->Is_Moving() && Is_Next_To(foot->Center_Coord().As_Cell(), store));
	}

	// Stores: fragments dropped when the store left play or changed side; an enemy unit standing
	// next to one long enough leaves carrying a fragment.
	void Stores(TeamTableType const & table)
	{
		int const leader = Leader_Stored(table);
		for (int index = 0; index < State.Total; index++) {
			FragmentType & fragment = State.Fragments[index];
			if (fragment.State != FRAGMENT_STORED) continue;
			BuildingClass * store = (BuildingClass *)fragment.Holder;
			if (store == NULL || !Is_Standing(store) || !Same_Team(store->House, House_Of(fragment.Owner))) {
				Drop(fragment, "store lost");
				continue;
			}
			if (fragment.Raider != NULL && !Is_Raider_For(fragment.Raider, fragment, store)) {
				fragment.Raider = NULL;
				fragment.RaidFrames = 0;
			}
			if (fragment.Raider == NULL) {
				Cell const middle = store->Center_Coord().As_Cell();
				int const reach = Store_Reach(store);
				for (int dy = -reach; dy <= reach && fragment.Raider == NULL; dy++) {
					for (int dx = -reach; dx <= reach && fragment.Raider == NULL; dx++) {
						Cell const cell(middle.X + dx, middle.Y + dy);
						if (!Map.In_Local_Radar(cell)) continue;
						for (ObjectClass * object = Map[cell].Cell_Occupier(); object != NULL; object = object->Next) {
							if (Is_Raider_For(object, fragment, store) && !Raids((TechnoClass const *)object)) {
								fragment.Raider = (TechnoClass *)object;
								fragment.RaidFrames = 0;
								break;
							}
						}
					}
				}
				if (fragment.Raider == NULL) continue;
				if (Is_Local_Team(store->House) && RaidVoiceDelay == 0) {
					RaidVoiceDelay = TIMER_SECOND * 30;
					Speak(VOX_TACITUS_BASE_RAIDED);
				}
			}
			fragment.RaidFrames++;
			int const need = TacitusMath::Raid_Frames(Config.RaidSeconds, TICKS_PER_SECOND, Team_Stored(table, fragment.Raider->House), leader);
			if (fragment.RaidFrames >= need) {
				HouseClass const * loser = House_Of(fragment.Owner);
				FootClass * raider = (FootClass *)fragment.Raider;
				char text[128];
				std::snprintf(text, sizeof(text), "%s raided a Tacitus fragment from %s.", (char const *)raider->House->IniName,
					loser != NULL ? (char const *)loser->IniName : "a store");
				fragment.State = FRAGMENT_GROUND;
				fragment.Holder = NULL;
				Pick_Up(fragment, raider, true);
				Announce(text);
				if (Is_Local_Team(loser)) {
					Speak(VOX_TACITUS_FRAGMENT_LOST);
				}
			}
		}
	}

	void Decode(TeamTableType const & table)
	{
		int const team = TacitusMath::Decoding_Team(table.Stored, table.Count, State.Total);
		HouseClass * lead = team >= 0 ? table.Lead[team] : NULL;
		if (lead == NULL) {
			if (State.DecodeEnd >= 0) {
				Announce("Tacitus decoding stopped.");
			}
			State.DecodeHouse = -1;
			State.DecodeEnd = -1;
			return;
		}
		if (State.DecodeEnd < 0 || !Same_Team(lead, House_Of(State.DecodeHouse))) {
			State.DecodeHouse = lead->HeapID;
			State.DecodeEnd = (int)Frame + Config.DecodeSeconds * TICKS_PER_SECOND;
			char text[128];
			std::snprintf(text, sizeof(text), "%s holds every Tacitus fragment: decoding, %d seconds.", (char const *)lead->IniName, Config.DecodeSeconds);
			Announce(text);
			if (PlayerPtr != NULL && !PlayerPtr->IsObserver && !Same_Team(PlayerPtr, lead)) {
				Speak(VOX_TACITUS_ENEMY_DECODING);
			}
		}
		int const left = State.DecodeEnd - (int)Frame;
		if (left == 30 * TICKS_PER_SECOND) Speak(VOX_TIME_30_SEC);
		if (left == 10 * TICKS_PER_SECOND) Speak(VOX_TIME_10_SEC);
		if (left > 0) {
			return;
		}
		State.Decided = true;
		State.Winner = lead->HeapID;
		char text[128];
		std::snprintf(text, sizeof(text), "%s has decoded the Tacitus.", (char const *)lead->IniName);
		Announce(text);
		DebugString("Tacitus Fragments: %s decoded the Tacitus at frame %d\n", (char const *)lead->IniName, (int)Frame);
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (Takes_Part(house) && !Same_Team(lead, house)) {
				house->Flag_To_Die();
			}
		}
	}

	// The cell next to the store nearest the given one that a unit can stand on, or the store's
	// own centre cell.
	Cell Approach_Cell(BuildingClass const * store, Cell const & from)
	{
		Cell const middle = store->Center_Coord().As_Cell();
		int const reach = Store_Reach(store);
		Cell best = middle;
		int bestdist = -1;
		for (int dy = -reach; dy <= reach; dy++) {
			for (int dx = -reach; dx <= reach; dx++) {
				Cell const cell(middle.X + dx, middle.Y + dy);
				if (!Is_Open(cell) || !Is_Next_To(cell, store)) continue;
				int const dist = Distance(cell, from);
				if (bestdist < 0 || dist < bestdist) {
					best = cell;
					bestdist = dist;
				}
			}
		}
		return(best);
	}

	BuildingClass * Own_Store(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building->House == house && Is_Store_For(building, house)) return(building);
		}
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (Is_Store_For(building, house)) return(building);
		}
		return(NULL);
	}

	void Order_Move(FootClass * foot, Cell const & cell)
	{
		foot->Assign_Target(NULL);
		foot->Assign_Destination(&Map[cell]);
		foot->Assign_Mission(MISSION_MOVE);
	}

	/*
	 * A computer sends its carriers home and, while none of its units carries or is bound for a
	 * fragment, sends its nearest idle unit to the ground fragment nearest its store. It does not
	 * raid or escort.
	 */
	void House_AI(HouseClass * house)
	{
		BuildingClass * store = Own_Store(house);
		bool busy = false;
		for (int index = 0; index < State.Total; index++) {
			FragmentType const & fragment = State.Fragments[index];
			if (fragment.State != FRAGMENT_CARRIED || fragment.Holder == NULL || fragment.Holder->House != house) continue;
			busy = true;
			FootClass * carrier = (FootClass *)fragment.Holder;
			if (store != NULL && (carrier->NavCom == NULL || carrier->Get_Mission() != MISSION_MOVE)) {
				Order_Move(carrier, Approach_Cell(store, carrier->Center_Coord().As_Cell()));
			}
		}
		if (busy || store == NULL) {
			return;
		}

		Cell const home = store->Center_Coord().As_Cell();
		int target = -1;
		int targetdist = 0;
		for (int index = 0; index < State.Total; index++) {
			FragmentType const & fragment = State.Fragments[index];
			if (fragment.State != FRAGMENT_GROUND) continue;
			int const dist = Distance(Cell_Of(fragment), home);
			if (target < 0 || dist < targetdist) {
				target = index;
				targetdist = dist;
			}
		}
		if (target < 0) {
			return;
		}
		Cell const goalcell = Cell_Of(State.Fragments[target]);
		CellClass * goal = &Map[goalcell];

		FootClass * best = NULL;
		int bestdist = 0;
		auto look_at = [&](FootClass * foot) {
			if (foot->House != house || !Can_Carry(foot)) return;
			if (foot->NavCom == goal) {
				busy = true;
				return;
			}
			MissionType const mission = foot->Get_Mission();
			bool const standing = mission == MISSION_MOVE && foot->NavCom == NULL && !foot->Locomotion->Is_Moving();
			if (foot->Team != NULL || !(mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || standing)) return;
			int const dist = Distance(foot->Center_Coord().As_Cell(), goalcell);
			if (best == NULL || dist < bestdist) {
				best = foot;
				bestdist = dist;
			}
		};
		for (int index = 0; index < Units.Count(); index++) look_at(Units[index]);
		for (int index = 0; index < Infantry.Count(); index++) look_at(Infantry[index]);
		if (!busy && best != NULL) {
			Order_Move(best, goalcell);
		}
	}

	/*
	 * The paper's fallback layout, free of random numbers: one fragment in the middle of the start
	 * positions, two to either side of it square to the line to the first start, then mirrored
	 * pairs along that line and its diagonal. Each moves to the nearest open ground.
	 */
	void Place_Fragments(void)
	{
		Cell const middle = GameModes::Hill_Cell();
		Cell home = middle;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (Takes_Part(house) && house->SpawnWaypoint >= 0) {
				home = Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint);
				break;
			}
		}
		int vx = home.X - middle.X;
		int vy = home.Y - middle.Y;
		int length = Distance(home, middle);
		if (length <= 0) {
			vx = 1;
			vy = 0;
			length = 1;
		}
		int const side = std::max(6, length * 7 / 10);
		int const along = std::max(5, length / 2);
		int const slant = std::max(4, length * 9 / 20);
		Cell const raw[MAX_FRAGMENTS] = {
			middle,
			Cell(middle.X - vy * side / length, middle.Y + vx * side / length),
			Cell(middle.X + vy * side / length, middle.Y - vx * side / length),
			Cell(middle.X + vx * along / length, middle.Y + vy * along / length),
			Cell(middle.X - vx * along / length, middle.Y - vy * along / length),
			Cell(middle.X + (vx - vy) * slant / length, middle.Y + (vy + vx) * slant / length),
			Cell(middle.X - (vx - vy) * slant / length, middle.Y - (vy + vx) * slant / length),
		};
		for (int index = 0; index < State.Total; index++) {
			FragmentType & fragment = State.Fragments[index];
			Clear_Fragment(fragment);
			fragment.State = FRAGMENT_GROUND;
			Set_Cell(fragment, Land_Cell(raw[index], index, 12, true));
			DebugString("Tacitus Fragments: fragment %d at %d,%d\n", index + 1, (int)fragment.X, (int)fragment.Y);
		}
	}
}


bool Tacitus::Is_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && GameModes::Active().TacitusFragments);
}


void Tacitus::Reset(void)
{
	State = TacitusStateType{};
	for (FragmentType & fragment : State.Fragments) {
		Clear_Fragment(fragment);
	}
	State.DecodeHouse = -1;
	State.DecodeEnd = -1;
	State.Winner = -1;
	Config.Loaded = false;
}


void Tacitus::Start_Match(void)
{
	Reset();
	if (!Is_Active()) {
		return;
	}
	int players = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		if (Takes_Part(Houses[index])) players++;
	}
	State.Total = std::min(TacitusMath::Fragment_Count(players), MAX_FRAGMENTS);
	Load_Config();
	State.Started = true;
	Place_Fragments();
	int const level = TacitusMath::Level_For(Config.Ladder, 0);
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (Takes_Part(house)) {
			house->Control.TechLevel = level;
			house->IsRecalcNeeded = true;
		}
	}
	DebugString("Tacitus Fragments: %d fragments, %d players, start level %d, raid %d s, decode %d s, carrier speed %d%%\n", State.Total, players,
		level, Config.RaidSeconds, Config.DecodeSeconds, Config.CarrierPercent);
}


void Tacitus::AI(void)
{
	if (!State.Started || State.Decided || !Is_Active()) {
		return;
	}
	Load_Config();
	Pickups();
	Carriers();
	TeamTableType table = Team_Table();
	Stores(table);
	table = Team_Table();
	Apply_Levels(table);
	Decode(table);
	if (State.Decided) {
		return;
	}
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (Takes_Part(house) && !house->Is_Human_Player() && ((int)Frame + index * 7) % AI_TICK == 0) {
			House_AI(house);
		}
	}
}


void Tacitus::Detach(AbstractClass const * target, bool all)
{
	// A partial detach (an object cloaking) leaves the object in play; a store keeps its fragments.
	if (!State.Started || target == NULL || !all) {
		return;
	}
	for (int index = 0; index < State.Total; index++) {
		FragmentType & fragment = State.Fragments[index];
		if (fragment.Raider != NULL && (AbstractClass const *)fragment.Raider == target) {
			fragment.Raider = NULL;
			fragment.RaidFrames = 0;
		}
		// The next frame drops it (Carriers, Stores); the object may be going away with the scenario.
		if (fragment.Holder != NULL && (AbstractClass const *)fragment.Holder == target) {
			fragment.Holder = NULL;
		}
	}
}


bool Tacitus::Is_Carrier(TechnoClass const * techno)
{
	return(State.Started && techno != NULL && Carries(techno) && Is_Active());
}


int Tacitus::Carrier_Speed(int speed)
{
	return(TacitusMath::Carrier_Speed(speed, Config.Loaded ? Config.CarrierPercent : 75));
}


bool Tacitus::Bars_Level(HouseClass const * house, ObjectTypeClass const * type)
{
	if (!State.Started || house == NULL || type == NULL || !Is_Active() || !house->Class->IsMultiplay || house->Class->IsMultiplayPassive) {
		return(false);
	}
	RTTIType const rtti = type->RTTI;
	if (rtti != RTTI_BUILDINGTYPE && rtti != RTTI_UNITTYPE && rtti != RTTI_INFANTRYTYPE && rtti != RTTI_AIRCRAFTTYPE) {
		return(false);
	}
	return(((TechnoTypeClass const *)type)->Level > house->Control.TechLevel);
}


unsigned Tacitus::CRC(void)
{
	unsigned crc = 0x54414349u;
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	mix(State.Started ? 1 : 0);
	mix(State.Decided ? 1 : 0);
	mix(State.Total);
	mix(State.DecodeHouse);
	mix(State.DecodeEnd);
	mix(State.Winner);
	for (int index = 0; index < State.Total; index++) {
		FragmentType const & fragment = State.Fragments[index];
		mix(fragment.State);
		mix(fragment.X);
		mix(fragment.Y);
		mix(fragment.Holder != NULL ? fragment.Holder->ID : -1);
		mix(fragment.Owner);
		mix(fragment.Raider != NULL ? fragment.Raider->ID : -1);
		mix(fragment.RaidFrames);
		mix(fragment.Settle ? 1 : 0);
	}
	for (int index = 0; index < Houses.Count(); index++) {
		mix(Houses[index]->Control.TechLevel);
	}
	return(crc);
}


void Tacitus::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SAVE_FORMAT) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	stream.Serialize(State.Started);
	stream.Serialize(State.Decided);
	stream.Serialize(State.Total);
	stream.Serialize(State.DecodeHouse);
	stream.Serialize(State.DecodeEnd);
	stream.Serialize(State.Winner);
	for (FragmentType & fragment : State.Fragments) {
		stream.Serialize(fragment.State);
		stream.Serialize(fragment.X);
		stream.Serialize(fragment.Y);
		stream.Serialize(fragment.Holder);
		stream.Serialize(fragment.Owner);
		stream.Serialize(fragment.Raider);
		stream.Serialize(fragment.RaidFrames);
		stream.Serialize(fragment.Settle);
	}
	if (stream.Is_Loading()) {
		State.Total = std::clamp(State.Total, 0, MAX_FRAGMENTS);
		Config.Loaded = false;
	}
}


void Tacitus::Draw(Surface & composite)
{
	if (!State.Started || !Is_Active()) {
		return;
	}
	using namespace std::chrono;
	static steady_clock::time_point const epoch = steady_clock::now();
	float const seconds = duration<float>(steady_clock::now() - epoch).count();
	float const pulse = 0.5f + 0.5f * std::sin(seconds * 6.2831853f / 1.2f);

	for (int index = 0; index < State.Total; index++) {
		FragmentType const & fragment = State.Fragments[index];
		BuildGridZoneStyle style;
		style.Red = 120;
		style.Green = 255;
		style.Blue = 150;
		style.Progress = 0.0f;
		style.LineAlpha = 0.0f;
		if (fragment.State == FRAGMENT_GROUND) {
			style.FillAlpha = 0.18f + 0.18f * pulse;
			style.ProgressAlpha = style.FillAlpha;
			style.EdgeAlpha = 0.65f + 0.30f * pulse;
			style.EdgeHalfWidth = 1.25f;
			BuildGrid_Draw_Zone(composite, Cell_Of(fragment), 0, style);
		} else if (fragment.State == FRAGMENT_CARRIED && fragment.Holder != NULL && !fragment.Holder->IsInLimbo) {
			HouseClass const * house = fragment.Holder->House;
			if (house != NULL) {
				style.Red = (house->RemapColorRGB.Get_Red() + 120) / 2;
				style.Green = (house->RemapColorRGB.Get_Green() + 255) / 2;
				style.Blue = (house->RemapColorRGB.Get_Blue() + 150) / 2;
			}
			style.FillAlpha = 0.14f + 0.10f * pulse;
			style.ProgressAlpha = style.FillAlpha;
			style.EdgeAlpha = 0.80f;
			style.EdgeHalfWidth = 1.0f;
			BuildGrid_Draw_Zone(composite, fragment.Holder->Center_Coord().As_Cell(), 0, style);
		}
	}
}


bool Tacitus::Status(HouseClass const * house, TacitusStatusType & status)
{
	status = TacitusStatusType{};
	status.DecodeSeconds = -1;
	if (!State.Started || !Is_Active() || house == NULL) {
		return(false);
	}
	TeamTableType const table = Team_Table();
	status.Total = State.Total;
	status.Level = house->Control.TechLevel;
	status.Stored = Team_Stored(table, house);
	for (int team = 0; team < table.Count; team++) {
		if (!Same_Team(table.Lead[team], house)) {
			status.LeaderStored = std::max(status.LeaderStored, table.Stored[team]);
		}
	}
	for (int index = 0; index < State.Total; index++) {
		FragmentType const & fragment = State.Fragments[index];
		if (fragment.State == FRAGMENT_CARRIED && fragment.Holder != NULL && Same_Team(fragment.Holder->House, house)) {
			status.Carried++;
		}
	}
	if (State.DecodeEnd >= 0) {
		status.DecodeSeconds = std::max(0, (State.DecodeEnd - (int)Frame + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND);
		status.DecodeOwn = Same_Team(House_Of(State.DecodeHouse), house);
	}
	status.Decided = State.Decided;
	return(true);
}
