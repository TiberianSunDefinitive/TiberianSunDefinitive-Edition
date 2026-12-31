/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "explored.h"

#include "_map.h"
#include "_rules.h"
#include "aiblock.h"
#include "aimemory.h"
#include "aivision.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "exploredgrid.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "sun.h"
#include "techno.h"
#include "techtype.h"
#include "wallsight.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
	/// How often (frames) each house's ground is brought up to date, as the computers' look (aivision.cpp).
	constexpr int UPDATE_PERIOD = 6;

	/// The furthest an object's sight reaches (MapClass::Sight_From).
	constexpr int SIGHT_MAX = 10;

	/// Higher ground than this many levels above the looker stays hidden (MapClass::Sight_From).
	constexpr int HEIGHT_SEEN = 3;

	ExploredGrid SeenGround[AIVision::HOUSE_SLOTS];

	// What each object (by its place in Technos) saw from last time, so that one standing still costs no second look. The
	// value holds everything the look depends on, so another object in the same place with the same value saw the same.
	std::vector<uint64_t> LookedFrom[AIVision::HOUSE_SLOTS];

	ExploredGrid & Seen_Ground(int slot)
	{
		SeenGround[slot].Fit(Map.Table_Side());
		return(SeenGround[slot]);
	}

	int Slot_Of(HouseClass const * house)
	{
		int const slot = house != NULL ? (int)house->HeapID : -1;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? slot : -1);
	}

	bool Is_Kept_For(HouseClass const * house)
	{
		return(Session.Type != GAME_NORMAL && Slot_Of(house) >= 0 && house->Is_Human_Player() && !house->IsObserver);
	}

	// Whose sight a house has: the rule of MapClass::Sight_From.
	bool Sees_For(HouseClass const * looker, HouseClass const * house)
	{
		return(looker == house || (looker->RadarSpied & (1 << house->HeapID)) != 0 || (Rule->IsAllyReveal && looker->Is_Ally(house)));
	}

	void Look(int slot, Coord const & coord, int range, bool by_height, TechnoClass const * walled)
	{
		Cell const from = coord.As_Cell();
		int const top = coord.Z / LEVEL_LEPTON_H + HEIGHT_SEEN;
		for (int dy = -range; dy <= range; dy++) {
			for (int dx = -range; dx <= range; dx++) {
				Cell const cell(from.X + dx, from.Y + dy);
				if (::Distance(cell, from) > range || !Map.In_Radar(cell) || Seen_Ground(slot).Test(cell.X, cell.Y)) {
					continue;
				}
				if (by_height && Rule->IsRevealByHeight && Map[cell].Height > top) {
					continue;
				}
				if (walled != NULL && WallSight::Blocked(from, cell, walled->House)) {
					continue;
				}
				Seen_Ground(slot).Set(cell.X, cell.Y);
			}
		}
	}

	void Write_Ground(HouseClass const * house, AIBlock::Writer & out)
	{
		AIBlock::Put_Pairs(out, Seen_Ground(Slot_Of(house)).Pairs());
	}

	void Read_Ground(HouseClass * house, AIBlock::Reader & in)
	{
		std::vector<std::pair<int, int>> pairs;
		AIBlock::Get_Pairs(in, pairs);
		Seen_Ground(Slot_Of(house)).Set_Pairs(pairs);
	}

	void Clear_Ground(HouseClass * house)
	{
		SeenGround[Slot_Of(house)].Clear();
		LookedFrom[Slot_Of(house)].clear();
	}

	uint32_t Digest_Ground(HouseClass const * house)
	{
		return(Seen_Ground(Slot_Of(house)).Digest());
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('X', 'P', 'L', 'R'), Write_Ground, Read_Ground, Clear_Ground, Digest_Ground, true });
}


void Explored::Update(HouseClass const * house)
{
	if (!Is_Kept_For(house) || !ScenarioActive || ScenarioInit) {
		return;
	}
	int const slot = Slot_Of(house);
	if (((Frame + slot * 2) % UPDATE_PERIOD) != 0) {
		return;
	}
	std::vector<uint64_t> & looked = LookedFrom[slot];
	looked.resize((size_t)Technos.Count(), 0);
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->House == NULL || techno->House->Class->IsMultiplayPassive) {
			continue;
		}
		if (techno->RTTI != RTTI_AIRCRAFT && !techno->IsLocked) {
			continue;
		}
		bool limpet_seen = (techno->LimpetType & (1 << house->HeapID)) != 0;
		if (!limpet_seen && Session.Type != GAME_NORMAL && Rule->IsAllyReveal && techno->LimpetType != 0) {
			for (int h = 0; h < Houses.Count(); h++) {
				if (Houses[h] != NULL && Houses[h]->Is_Ally(house) && (techno->LimpetType & (1 << Houses[h]->HeapID)) != 0) {
					limpet_seen = true;
					break;
				}
			}
		}
		if (!Sees_For(techno->House, house) && !limpet_seen) {
			continue;
		}
		Coord const at = techno->PositionCoord;
		Cell const cell = at.As_Cell();
		int const range = std::min(techno->Look_Range(), SIGHT_MAX);
		if (range > 0) {
			bool const walled = WallSight::Applies(techno) && WallSight::Any_Wall_Near(cell, range + 1);
			uint64_t const from = ((uint64_t)1 << 63) | ((uint64_t)(cell.X & 0xFFFF) << 32) | ((uint64_t)(cell.Y & 0xFFFF) << 16)
				| ((uint64_t)((at.Z / LEVEL_LEPTON_H) & 0xFF) << 8) | (uint64_t)range;
			// A look past walls is taken again each time: the walls may be gone.
			if (walled || looked[index] != from) {
				Look(slot, at, range, true, walled ? techno : NULL);
				looked[index] = walled ? 0 : from;
			}
		}
		if (Rule->SensorArrayReveal && techno->RTTI == RTTI_BUILDING) {
			BuildingClass const * building = static_cast<BuildingClass const *>(techno);
			if (building->Class->IsSensorArray && building->Is_Powered_On()) {
				Look(slot, building->Center_Coord(), building->Class->CloakRadiusInCells, false, NULL);
			}
		}
	}
}


void Explored::Note_Reveal(HouseClass const * house, Coord const & coord, int radius, bool by_height)
{
	if (house == NULL || radius <= 0 || Session.Type == GAME_NORMAL) {
		return;
	}
	for (int index = 0; index < Houses.Count(); index++) {
		if (Is_Kept_For(Houses[index]) && Sees_For(house, Houses[index])) {
			Look(Slot_Of(Houses[index]), coord, std::min(radius, SIGHT_MAX), by_height, NULL);
		}
	}
}


void Explored::Note_Shot(Coord const & shooter, HouseClass const * target_owner)
{
	if (target_owner == NULL || !Is_Kept_For(target_owner)) {
		return;
	}
	Cell const cell = shooter.As_Cell();
	if (!Seen_Ground(Slot_Of(target_owner)).Test(cell.X, cell.Y)) {
		Look(Slot_Of(target_owner), shooter, 2, true, NULL);
	}
}


void Explored::Note_Map_Revealed(HouseClass const * house)
{
	if (house != NULL && Is_Kept_For(house)) {
		Seen_Ground(Slot_Of(house)).Set_All();
	}
}


void Explored::Note_Map_Shrouded(HouseClass const * house)
{
	if (house != NULL && Is_Kept_For(house)) {
		SeenGround[Slot_Of(house)].Clear();
		LookedFrom[Slot_Of(house)].clear();
	}
}


bool Explored::Has_Seen(HouseClass const * house, BuildingClass const * building)
{
	if (house == NULL || building == NULL || !Scen->Special.IsShroud) {
		return(true);
	}
	int const slot = Slot_Of(house);
	if (slot < 0) {
		return(false);
	}
	Cell const corner = building->Get_Cell();
	for (int y = 0; y < building->Class->Height(); y++) {
		for (int x = 0; x < building->Class->Width(); x++) {
			if (Seen_Ground(slot).Test(corner.X + x, corner.Y + y)) {
				return(true);
			}
		}
	}
	return(false);
}


void Explored::Reset(void)
{
	for (int slot = 0; slot < AIVision::HOUSE_SLOTS; slot++) {
		SeenGround[slot].Clear();
		LookedFrom[slot].clear();
	}
}
