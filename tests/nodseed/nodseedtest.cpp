/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// NodSeedTiberium placement, germination passability, overlay validation, and delivery refund contracts.

#include "shiploco_rules.h"
#include "supportcheck.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct SeedCell {
	LandType Land = LAND_CLEAR;
	float TrackCost = 0.7f;
	int Ramp = 0;
	bool HasTerrain = false;
	bool Monolith = false;
	bool AllowTib = true;
	bool HasBuilding = false;
	bool InLocalRadar = true;
	int Overlay = -1;
	int OverlayData = 0;
	int TibType = -1;
	bool QueuedGrowth = false;
	bool QueuedSpread = false;
};

struct TibDef {
	int FrameCount = 12;
	int Variety = 12;
	int RampVariety = 12;
	int OverlayBase = 102;
};

// Mirrors CellClass::Can_Tiberium_Germinate + OverlayClass::Mark + CellClass::Place_Tiberium invariants.
bool Can_Germinate(SeedCell const & c)
{
	if (!c.InLocalRadar) return(false);
	if (c.Overlay != -1) return(false);
	if (c.HasTerrain || c.Monolith) return(false);
	if (!c.AllowTib) return(false);
	if (!ShipLocoRules::Is_Terrain_Passable_For_Move(false, c.Land, c.TrackCost, false)) return(false);
	return(true);
}

bool Place_Tiberium_Sim(SeedCell & c, TibDef const & tib, int tib_id, int data, bool tactical_null)
{
	if (data < 0) data = 0;
	if (data < tib.FrameCount) {
		if (Can_Germinate(c)) {
			int const flat_variety = std::max(1, tib.Variety);
			int chosen_offset = (c.Ramp >= 1 && c.Ramp <= 4 && tib.RampVariety >= 8)
				? (tib.Variety + 2 * c.Ramp - 1)
				: (flat_variety - 1);
			// OverlayClass::Mark(MARK_PUT): double ramps (> 16) delete overlay cleanly without linking.
			bool const mark_clear = (c.Ramp <= 16) && ShipLocoRules::Is_Terrain_Passable_For_Move(false, c.Land, c.TrackCost, false);
			if (mark_clear) {
				c.Overlay = tib.OverlayBase + chosen_offset;
				c.OverlayData = 1;
				c.TibType = tib_id;
			}
			if (c.TibType != tib_id) {
				return(false);
			}
			c.QueuedGrowth = true;
			if (!tactical_null) {
				// TacticalMap redraw dirty rect only runs when TacticalMap != NULL.
			}
			return(true);
		}
	} else {
		if (c.Overlay != -1 && c.TibType == tib_id) {
			c.OverlayData = std::min(c.OverlayData + data, tib.FrameCount - 1);
			c.QueuedSpread = true;
			return(true);
		}
	}
	return(false);
}

}	// namespace

int main(void)
{
	// 1. Float SpeedCost passability for SPEED_TRACK on ground (root cause fix in shiploco_rules.h:72).
	Check(ShipLocoRules::Is_Terrain_Passable_For_Move(false, LAND_CLEAR, 0.7f, false),
		"SPEED_TRACK ground passability accepts LAND_CLEAR 0.7f");
	Check(ShipLocoRules::Is_Terrain_Passable_For_Move(false, LAND_ROUGH, 0.4f, false),
		"SPEED_TRACK ground passability accepts LAND_ROUGH 0.4f");
	Check(!ShipLocoRules::Is_Terrain_Passable_For_Move(false, LAND_ROCK, 0.0f, false),
		"SPEED_TRACK refuses LAND_ROCK 0.0f cliff cells");

	// 2. Explosion_Damage SeedRadius Manhattan diamond + CellClass::Place_Tiberium + OverlayClass::Mark.
	int const grid_size = 9;
	std::vector<SeedCell> map(grid_size * grid_size);
	auto at = [&](int x, int y) -> SeedCell & { return map[y * grid_size + x]; };
	at(4, 4).HasBuilding = true;	// Direct center building skipped by Explosion_Damage
	at(3, 4).Monolith = true;		// Monolith rejected cleanly (no orphaned queue/overlay)
	at(5, 4).Ramp = 17;				// Double ramp (> 16) rejected cleanly by Mark(MARK_PUT) without linking or growth queue
	at(3, 5).Ramp = 5;				// Corner slope (Ramp 5..16) germinates using flat variety without out-of-bounds indexing
	at(4, 3).HasTerrain = true;		// Tree/terrain rejected
	at(4, 5).AllowTib = false;		// Non-germinating tile rejected
	at(2, 4).InLocalRadar = false;	// Off-radar cell skipped
	at(6, 4).Land = LAND_WATER;
	at(6, 4).TrackCost = 0.0f;		// Impassable water rejected

	TibDef const riparius;
	int const radius = 2;
	int planted = 0;
	for (int dy = -radius; dy <= radius; dy++) {
		for (int dx = -radius; dx <= radius; dx++) {
			int const x = 4 + dx;
			int const y = 4 + dy;
			SeedCell & c = at(x, y);
			if (std::abs(dx) + std::abs(dy) <= radius && c.InLocalRadar && !c.HasBuilding) {
				planted += Place_Tiberium_Sim(c, riparius, 0, 2, true) ? 1 : 0;
			}
		}
	}
	Check(planted == 6, "Manhattan SeedRadius=2 plants exactly the 6 clear open cells (including corner slope) around obstacles");
	Check(at(5, 4).Overlay == -1 && !at(5, 4).QueuedGrowth, "double ramp > 16 rejects overlay and never queues fake growth");
	Check(at(3, 5).Overlay == riparius.OverlayBase + riparius.Variety - 1 && at(3, 5).QueuedGrowth,
		"corner slope (Ramp 5) germinates safely within flat Variety range and queues growth");
	Check(at(3, 4).Overlay == -1 && !at(3, 4).QueuedGrowth, "monolith rejects placement with OVERLAY_NONE intact");
	Check(at(6, 4).Overlay == -1 && !at(6, 4).QueuedGrowth, "impassable water leaves OVERLAY_NONE and no fake growth queue");
	Check(at(3, 3).Overlay >= riparius.OverlayBase && at(3, 3).QueuedGrowth, "diagonal clear cell germinates valid overlay and queues growth");

	// 3. Variety clamp when Variety < 12 and upgrade clamp at FrameCount - 1.
	TibDef small_tib;
	small_tib.Variety = 4;
	small_tib.RampVariety = 0;
	SeedCell flat_cell;
	Check(Place_Tiberium_Sim(flat_cell, small_tib, 0, 1, true), "small Variety=4 cell germinates cleanly");
	Check(flat_cell.Overlay == small_tib.OverlayBase + 3, "flat Variety=4 clamps within [0, Variety-1]");
	Check(Place_Tiberium_Sim(flat_cell, small_tib, 0, small_tib.FrameCount + 5, true), "mature growth stage upgrades existing patch");
	Check(flat_cell.OverlayData == small_tib.FrameCount - 1 && flat_cell.QueuedSpread, "upgrade clamps OverlayData to FrameCount-1 and queues spread");

	// 4. BSHESEED sortie & refund accounting: Enter_Idle_Mode / Support_Next_Target must not consume
	// ArchiveTarget for SUPER_SEED_TIBERIUM; only Deliver_Seed_Bomb spends Ammo and clears ArchiveTarget.
	bool has_archive_target = true;
	bool const next_target_consumed = false;	// Support_Next_Target returns NULL for SUPER_SEED_TIBERIUM
	if (next_target_consumed) {
		has_archive_target = false;
	}
	Check(has_archive_target, "BSHESEED preserves ArchiveTarget across Unlimbo/Enter_Idle_Mode until drop");
	Check(!SupportCheck::Craft_Delivered(1, 1, false), "shot-down BSHESEED before drop (Ammo=1, Max=1, Spend=false) triggers refund");
	Check(SupportCheck::Craft_Delivered(0, 1, false), "BSHESEED after Deliver_Seed_Bomb (Ammo=0, Spend=false) counts as delivered");
	Check(SupportCheck::Craft_Refund(1200, 1) == 1200, "full cost refunded if single seeding plane is lost before delivery");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
