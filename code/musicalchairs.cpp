/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "musicalchairs.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "base.h"
#include "building.h"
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
#include "musicalchairsmath.h"
#include "overtype.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "tactical.h"
#include "team.h"
#include "techno.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

namespace
{
	// Save format that added the mode's state (saveload.cpp, SaveFormat_MusicalChairs).
	constexpr unsigned SAVE_FORMAT = 0x00022E;
	constexpr int SLOTS = MusicalChairsMath::MAX_SEATS;

	/*
	 * Configuration: [MusicalChairs] in the mode's rule overlay (MUSCHAIR.INI), in game seconds.
	 * The code defaults are the same values, so a missing file plays the same match. Read again
	 * for each match and after a load; it only seeds the saved state below.
	 */
	char const * const SECTION = "MusicalChairs";

	struct ChairsConfigType
	{
		bool Loaded;
		int Mode;
		int FirstLo;
		int FirstHi;
		int GapLo;
		int GapHi;
		int ShrinkPermille;
		int FloorLo;
		int FloorHi;
	};
	ChairsConfigType Config{};

	/*
	 * Match state: saved (MusicalChairs::Serialize) and in the sync check (MusicalChairs::CRC).
	 * Times are game frames, never the modes' clock, which reads the wall clock in skirmish.
	 */
	struct ChairsStateType
	{
		bool Started;
		unsigned Random;			// The mode's own stream; the scenario's stream is never drawn.
		int NextSwapFrame;
		int Swaps;
		int GapLo;					// The current gap range in frames; it shrinks after every swap.
		int GapHi;
		int Received[SLOTS];		// Per house: HeapID of the house whose holdings it took at the last swap, or -1.
	};
	ChairsStateType State{};

	bool Swapping = false;

	void Load_Config(void)
	{
		int const mode = Session.Options.GameMode;
		if (Config.Loaded && Config.Mode == mode) {
			return;
		}
		Config.Loaded = true;
		Config.Mode = mode;

		CCINIClass ini;
		GameModes::Rules_Overlay(ini);
		auto range = [&](char const * key, int lo, int hi, int & out_lo, int & out_hi) {
			char text[32];
			std::snprintf(text, sizeof(text), "%d-%d", lo, hi);
			ini.Get_String(SECTION, key, text, text, sizeof(text));
			int a = lo;
			int b = hi;
			if (std::sscanf(text, "%d-%d", &a, &b) < 2) {
				b = a;
			}
			out_lo = std::clamp(std::min(a, b), 10, 3600);
			out_hi = std::clamp(std::max(a, b), out_lo, 3600);
		};
		range("FirstSwapSeconds", 240, 360, Config.FirstLo, Config.FirstHi);
		range("SwapSeconds", 120, 300, Config.GapLo, Config.GapHi);
		range("SwapFloorSeconds", 45, 90, Config.FloorLo, Config.FloorHi);
		Config.ShrinkPermille = std::clamp((int)(ini.Get_Float(SECTION, "SwapShrink", 0.85) * 1000.0 + 0.5), 100, 1000);
	}

	// A house that holds a seat in the rotation: a player or computer still in the match.
	bool Is_Seat(HouseClass const * house)
	{
		return(house != NULL && house->HeapID >= 0 && house->HeapID < SLOTS && !house->IsObserver && !house->IsDefeated
			&& !house->IsToDie && house->Class->IsMultiplay && !house->Class->IsMultiplayPassive);
	}

	std::vector<HouseClass *> Seats(void)
	{
		std::vector<HouseClass *> seats;
		for (int index = 0; index < Houses.Count(); index++) {
			if (Is_Seat(Houses[index])) {
				seats.push_back(Houses[index]);
			}
		}
		return(seats);
	}

	int Seconds_To_Frames(int seconds)
	{
		return(seconds * TICKS_PER_SECOND);
	}

	void Draw_Next_Swap(int lo, int hi)
	{
		State.NextSwapFrame = Frame + MusicalChairsMath::Range(State.Random, lo, hi);
	}

	// Puts the computer's base plan on the base it now holds: nodes of a type it owns go onto its
	// own buildings of that type, the rest move with the construction yard.
	void Rebase_Computer(HouseClass * house, Cell const & old_yard)
	{
		BuildingClass * yard = NULL;
		for (int index = 0; index < house->ConYards.Count(); index++) {
			if (house->ConYards[index] != NULL && !house->ConYards[index]->IsInLimbo) {
				yard = house->ConYards[index];
				break;
			}
		}
		if (yard == NULL) {
			return;
		}
		Cell const center = yard->PositionCoord.As_Cell();
		house->Center = Coord(center, 0);
		int const dx = (old_yard.X != 0 || old_yard.Y != 0) ? center.X - old_yard.X : 0;
		int const dy = (old_yard.X != 0 || old_yard.Y != 0) ? center.Y - old_yard.Y : 0;

		std::vector<BuildingClass const *> used;
		for (int node = 0; node < house->Base.Nodes.Count(); node++) {
			BaseNodeClass & entry = house->Base.Nodes[node];
			BuildingClass const * match = NULL;
			for (int index = 0; index < Buildings.Count() && match == NULL; index++) {
				BuildingClass const * building = Buildings[index];
				if (building->House == house && !building->IsInLimbo && building->Class->HeapID == entry.Type
					&& std::find(used.begin(), used.end(), building) == used.end()) {
					match = building;
				}
			}
			if (match != NULL) {
				used.push_back(match);
				entry.CellID = match->PositionCoord.As_Cell();
			} else if (entry.CellID.X != 0 || entry.CellID.Y != 0) {
				Cell const moved(entry.CellID.X + dx, entry.CellID.Y + dy);
				if (Map.In_Radar(moved)) {
					entry.CellID = moved;
				}
			}
		}
	}

	Cell Yard_Node_Cell(HouseClass const * house)
	{
		for (int node = 0; node < house->Base.Nodes.Count(); node++) {
			int const type = house->Base.Nodes[node].Type;
			if (type >= 0 && type < BuildingTypes.Count() && BuildingTypes[type]->IsConstructionYard) {
				return(house->Base.Nodes[node].CellID);
			}
		}
		return(Cell(0, 0));
	}

	// Brings the local player's view to the holdings it was just given. Presentation only.
	void Local_Apply(HouseClass const * from)
	{
		if (PlayerPtr == NULL || TacticalMap == NULL) {
			return;
		}
		char text[128];
		std::snprintf(text, sizeof(text), "Musical Chairs: you now hold the holdings of %s.", from != NULL ? (char const *)from->IniName : "another player");
		Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
		Unselect_All();
		Map.IsTargettingMode = SUPER_NONE;
		Coord where = COORD_NONE;
		for (int index = 0; index < Buildings.Count() && where == COORD_NONE; index++) {
			BuildingClass const * building = Buildings[index];
			if (building->House == PlayerPtr && !building->IsInLimbo && building->Class->IsConstructionYard) {
				where = building->Center_Coord();
			}
		}
		for (int index = 0; index < Technos.Count() && where == COORD_NONE; index++) {
			TechnoClass const * techno = Technos[index];
			if (techno->House == PlayerPtr && !techno->IsInLimbo) {
				where = techno->Center_Coord();
			}
		}
		if (where != COORD_NONE) {
			TacticalMap->Set_Tactical_Position(where);
		}
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}

	/*
	 * Hands every seat's holdings to another seat: seat i takes the holdings of seat perm[i].
	 * Production is abandoned first (refunded to the house that paid), so what is in a factory
	 * never changes hands half built. Then every object, the walls and the credits move.
	 */
	void Swap(std::vector<HouseClass *> const & seats)
	{
		int const count = (int)seats.size();
		int perm[SLOTS];
		MusicalChairsMath::Derange(State.Random, count, perm);

		HouseClass * target[SLOTS] = {};		// By the HeapID of the house the holdings come from.
		for (int seat = 0; seat < count; seat++) {
			target[seats[perm[seat]]->HeapID] = seats[seat];
		}
		auto target_of = [&](HouseClass const * house) -> HouseClass * {
			return((house != NULL && house->HeapID >= 0 && house->HeapID < SLOTS) ? target[house->HeapID] : NULL);
		};

		bool const local = target_of(PlayerPtr) != NULL;
		if (local) {
			Map.PendingObjectPtr = NULL;
			Map.PendingObject = NULL;
			Map.PendingHouse = HOUSE_NONE;
			Map.Set_Cursor_Shape(NULL);
		}

		Cell old_yard[SLOTS];
		for (HouseClass * house : seats) {
			old_yard[house->HeapID] = Yard_Node_Cell(house);
		}

		for (int index = Factories.Count() - 1; index >= 0; index--) {
			FactoryClass * factory = Factories[index];
			if (target_of(factory->Get_House()) != NULL) {
				factory->Suspend(true);
				factory->Abandon();
				if (factory->Get_House() == PlayerPtr) {
					Map.Abandon_Production(RTTI_NONE, factory);
				}
				delete factory;
			}
		}

		std::vector<std::pair<TechnoClass *, HouseClass *>> moves;
		for (int index = 0; index < Technos.Count(); index++) {
			TechnoClass * techno = Technos[index];
			HouseClass * to = target_of(techno->House);
			if (to != NULL && techno->IsActive) {
				moves.push_back({techno, to});
			}
		}

		Swapping = true;
		for (auto const & move : moves) {
			TechnoClass * techno = move.first;
			if (Technos.ID(techno) < 0 || !techno->IsActive) {
				continue;
			}
			if (techno->House != move.second) {
				techno->Captured(move.second);
			}
			techno->Group = -1;
			if (techno->Is_Foot() && ((FootClass *)techno)->Team != NULL) {
				((FootClass *)techno)->Team->Remove((FootClass *)techno);
			}
		}
		Swapping = false;

		Map.Reset_Iterator();
		for (CellClass * cell = Map.Iterate(); cell != NULL; cell = Map.Iterate()) {
			if (cell->Overlay != OVERLAY_NONE && OverlayTypes[cell->Overlay]->IsWall) {
				HouseClass * to = (cell->Owner >= 0 && cell->Owner < Houses.Count()) ? target_of(Houses[cell->Owner]) : NULL;
				if (to != NULL) {
					cell->Owner = (HousesType)to->HeapID;
				}
			}
		}

		int credits[SLOTS] = {};
		for (HouseClass * house : seats) {
			credits[target_of(house)->HeapID] = house->Credits;
		}
		for (int seat = 0; seat < count; seat++) {
			HouseClass * house = seats[seat];
			HouseClass const * from = seats[perm[seat]];
			house->Credits = credits[house->HeapID];
			house->ToCapture = NULL;
			house->IsRecalcNeeded = true;
			house->Recalc_Center();
			if (!house->Is_Human_Player()) {
				// What it had picked to build was chosen for the base it gave away.
				house->BuildStructure = STRUCT_NONE;
				house->BuildUnit = UNIT_NONE;
				house->BuildInfantry = INFANTRY_NONE;
				house->BuildAircraft = AIRCRAFT_NONE;
				Rebase_Computer(house, old_yard[house->HeapID]);
			}
			State.Received[house->HeapID] = from->HeapID;
			DebugString("Musical Chairs: swap %d at frame %d, %s takes the holdings of %s\n", State.Swaps + 1, Frame,
				(char const *)house->IniName, (char const *)from->IniName);
		}

		if (local) {
			Local_Apply(PlayerPtr->HeapID < SLOTS && State.Received[PlayerPtr->HeapID] >= 0 ? Houses[State.Received[PlayerPtr->HeapID]] : NULL);
		}
	}
}


bool MusicalChairs::Is_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && GameModes::Active().MusicalChairs);
}


bool MusicalChairs::Is_Swapping(void)
{
	return(Swapping);
}


void MusicalChairs::Reset(void)
{
	State = ChairsStateType{};
	std::fill(std::begin(State.Received), std::end(State.Received), -1);
	Config.Loaded = false;
	Swapping = false;
}


void MusicalChairs::Start_Match(void)
{
	Reset();
	if (!Is_Active()) {
		return;
	}
	Load_Config();
	State.Started = true;
	State.Random = (unsigned)Seed ^ 0x4D435331u;
	State.GapLo = Seconds_To_Frames(Config.GapLo);
	State.GapHi = Seconds_To_Frames(Config.GapHi);
	Draw_Next_Swap(Seconds_To_Frames(Config.FirstLo), Seconds_To_Frames(Config.FirstHi));
	DebugString("Musical Chairs: first swap %d-%d s, then %d-%d s shrinking by %d/1000 to %d-%d s\n", Config.FirstLo, Config.FirstHi,
		Config.GapLo, Config.GapHi, Config.ShrinkPermille, Config.FloorLo, Config.FloorHi);
}


void MusicalChairs::AI(void)
{
	if (!State.Started || !Is_Active() || Frame < State.NextSwapFrame) {
		return;
	}
	Load_Config();
	std::vector<HouseClass *> const seats = Seats();
	if (seats.size() < 2) {
		return;
	}
	Swap(seats);
	State.Swaps++;
	MusicalChairsMath::GapType const shrunk = MusicalChairsMath::Shrink({State.GapLo, State.GapHi}, Config.ShrinkPermille,
		{Seconds_To_Frames(Config.FloorLo), Seconds_To_Frames(Config.FloorHi)});
	Draw_Next_Swap(State.GapLo, State.GapHi);
	State.GapLo = shrunk.Lo;
	State.GapHi = shrunk.Hi;
}


unsigned MusicalChairs::CRC(void)
{
	unsigned crc = State.Random;
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	mix(State.Started ? 1 : 0);
	mix(State.NextSwapFrame);
	mix(State.Swaps);
	mix(State.GapLo);
	mix(State.GapHi);
	for (int received : State.Received) {
		mix(received);
	}
	return(crc);
}


void MusicalChairs::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SAVE_FORMAT) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	stream.Serialize(State.Started);
	stream.Serialize(State.Random);
	stream.Serialize(State.NextSwapFrame);
	stream.Serialize(State.Swaps);
	stream.Serialize(State.GapLo);
	stream.Serialize(State.GapHi);
	stream.Serialize(State.Received);
	if (stream.Is_Loading()) {
		for (int & received : State.Received) {
			if (received < -1 || received >= SLOTS || (Houses.Count() > 0 && received >= Houses.Count())) {
				received = -1;
			}
		}
		Config.Loaded = false;
		Swapping = false;
	}
}


bool MusicalChairs::Status(HouseClass const * house, MusicalChairsStatusType & status)
{
	status = MusicalChairsStatusType{};
	status.Received = -1;
	if (!State.Started || !Is_Active()) {
		return(false);
	}
	status.Left = (int)Seats().size();
	status.Swaps = State.Swaps;
	if (house != NULL && house->HeapID >= 0 && house->HeapID < SLOTS) {
		status.Received = State.Received[house->HeapID];
	}
	return(true);
}
