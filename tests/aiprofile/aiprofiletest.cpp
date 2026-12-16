/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 8 (profile-2440) unit tests: commander profile record math, 25% EMA updates,
// seen-only pooling, relative approach geometry, match deduplication, bounded expectations,
// plain-English lines, and AIMemory PROF serialization/digest.

#include "aiprofile.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main(void)
{
	using namespace AIProfile;
	Values const values;

	// 1. Default and custom commander rosters.
	{
		Dossier dossier;
		Ensure_Roster(dossier);
		Check(dossier.CommanderCount[SIDE_GDI_IDX] == DEFAULT_COMMANDERS_PER_SIDE
			&& dossier.CommanderCount[SIDE_NOD_IDX] == DEFAULT_COMMANDERS_PER_SIDE,
			"default roster seeds 6 GDI and 6 Nod commanders");
		Check(dossier.Commanders[SIDE_GDI_IDX][0].Name == "Col. Traynor"
			&& dossier.Commanders[SIDE_NOD_IDX][0].Name == "Brother Malachi",
			"default commander names match lore callsigns");
		Check(Retitled_Commander_Name("Confessor Drakov") == dossier.Commanders[SIDE_NOD_IDX][2].Name
			&& Retitled_Commander_Name("Legate Moros") == dossier.Commanders[SIDE_NOD_IDX][5].Name,
			"a dossier saved under a former title takes the current default name");
		Check(Retitled_Commander_Name("Cdr. Gideon") == "Cdr. Gideon" && Retitled_Commander_Name("Viper") == "Viper",
			"other saved commander names pass unchanged");

		Ensure_Roster(dossier, "Alpha, Bravo , Charlie", "Shadow, Viper");
		Check(dossier.CommanderCount[SIDE_GDI_IDX] == 3 && dossier.Commanders[SIDE_GDI_IDX][1].Name == "Bravo"
			&& dossier.CommanderCount[SIDE_NOD_IDX] == 2 && dossier.Commanders[SIDE_NOD_IDX][1].Name == "Viper",
			"custom rules CSV overrides commander rosters cleanly");

		// M2 parity: randomized auto choice uses seed_hash and avoids duplicates across seats on the same side.
		unsigned used = 0;
		int const first_hostile = Resolve_Commander_Choice(dossier, SIDE_GDI_IDX, CMD_CHOICE_AUTO, used, 0, values, 101ULL);
		used |= (1u << first_hostile);
		int const second_hostile = Resolve_Commander_Choice(dossier, SIDE_GDI_IDX, CMD_CHOICE_AUTO, used, 1, values, 101ULL);
		used |= (1u << second_hostile);
		int const third_hostile = Resolve_Commander_Choice(dossier, SIDE_GDI_IDX, CMD_CHOICE_AUTO, used, 2, values, 101ULL);
		Check(first_hostile >= 0 && first_hostile < 3 && second_hostile >= 0 && second_hostile < 3 && third_hostile >= 0 && third_hostile < 3
			&& first_hostile != second_hostile && first_hostile != third_hostile && second_hostile != third_hostile,
			"auto commander choice assigns unique commanders across same-side seats");
		bool varied = false;
		for (uint64_t seed = 1; seed <= 16; seed++) {
			if (Resolve_Commander_Choice(dossier, SIDE_GDI_IDX, CMD_CHOICE_AUTO, 0, 0, values, seed * 0x9E3779B97F4A7C15ULL) != first_hostile) {
				varied = true;
				break;
			}
		}
		Check(varied, "auto commander choice varies deterministically across match seeds");

		// A full match: sixteen computers, eight a side, on the default rosters of six.
		Dossier full;
		Ensure_Roster(full);
		unsigned taken[SIDES] = {};
		int repeats[SIDES] = {};
		bool seated = true;
		bool early_repeat = false;
		for (int seat = 0; seat < 16; seat++) {
			int const side = seat % SIDES;
			int const pick = Resolve_Commander_Choice(full, side, CMD_CHOICE_AUTO, taken[side], seat, values, 101ULL);
			seated = seated && pick >= 0 && pick < full.CommanderCount[side];
			if (pick >= 0 && (taken[side] & (1u << pick)) != 0) {
				repeats[side]++;
				early_repeat = early_repeat || seat / SIDES < full.CommanderCount[side];
			}
			taken[side] |= pick >= 0 ? (1u << pick) : 0u;
		}
		Check(seated, "every computer of a sixteen-computer match gets a commander");
		Check(!early_repeat && repeats[SIDE_GDI_IDX] == 2 && repeats[SIDE_NOD_IDX] == 2,
			"a commander repeats only once the side's whole roster is seated");
	}

	// 2. Integer 25% EMA convergence over 3 matches and habit shift adaptation.
	{
		Check(Ema_Update(99, 40, 0) == 40, "match 1 EMA takes exact observation");
		Check(Ema_Update(40, 80, 1) == 50, "match 2 EMA steps 25% toward new observation");
		Check(Ema_Update(50, 80, 2) == 58, "match 3 EMA steps another 25% toward observation");

		HabitRecord habits;
		MatchObservation rush;
		rush.MatchFrames = 12 * FRAMES_PER_MINUTE;
		rush.FirstAttackMin = 4;
		rush.FirstLargeAttackMin = 7;
		rush.AttacksPer10MinX10 = 30;
		rush.HasSeenUnits = true;
		rush.InfantryPct = 20;
		rush.VehiclePct = 70;
		rush.AircraftPct = 10;
		rush.EarlyHarvRaidsX10 = 20;
		rush.HasApproach = true;
		rush.ApproachPct[APPROACH_LEFT] = 80;
		rush.ApproachPct[APPROACH_FRONT] = 20;

		for (int m = 0; m < 3; m++) {
			Fold_Observation(habits, rush);
		}
		Check(habits.Matches == 3 && habits.FirstAttackMin == 4 && habits.VehiclePct == 70
			&& habits.ApproachPct[APPROACH_LEFT] == 80 && habits.EarlyHarvRaidsX10 == 20,
			"consistent 3-match habit converges to exact steady values");

		// Player shifts habits: stops rushing/raiding and switches to late air strikes for 5 matches.
		MatchObservation late_air;
		late_air.MatchFrames = 20 * FRAMES_PER_MINUTE;
		late_air.FirstAttackMin = -1;	// no early ground rush at all; late quiet game or air-only
		late_air.FirstLargeAttackMin = 15;
		late_air.AttacksPer10MinX10 = 10;
		late_air.HasSeenUnits = true;
		late_air.InfantryPct = 20;
		late_air.VehiclePct = 15;
		late_air.AircraftPct = 65;
		late_air.EarlyHarvRaidsX10 = 0;
		late_air.HasApproach = true;
		late_air.ApproachPct[APPROACH_AIR] = 90;
		late_air.ApproachPct[APPROACH_FRONT] = 10;
		late_air.SawSuperweapon = true;
		late_air.SuperweaponMin = 16;

		for (int m = 0; m < 5; m++) {
			Fold_Observation(habits, late_air);
		}
		Expectations const shifted = Derive_Expectations(habits, 2, values);
		Check(habits.FirstAttackMin > values.EarlyRushMin && shifted.EarlyAttackMin < 0,
			"stopping early rushes clears early rush expectation within a few matches");
		Check(!shifted.ExpectsRaid && shifted.ExpectsAir && shifted.ExpectedApproach == APPROACH_AIR,
			"shifting from raids/left-flank armour to air flips expectations to air");
		Check(shifted.ExpectsSuperweapon && habits.SuperweaponMin == 16,
			"repeated superweapons establish superweapon expectation and minute");
	}

	// 3. Relative approach geometry across map rotations (never depends on fixed start spot).
	{
		// Computer at south (100, 100), human seen at north (30, 30): base_vec = (-70, -70).
		// Screen North = (-70, -70), South = (+70, +70), West (left facing north) = (-70, +70), East (right) = (+70, -70).
		Check(Classify_Approach(-70, -70, -50, -50, false) == APPROACH_FRONT,
			"south-to-north: attack from north is FRONT");
		Check(Classify_Approach(-70, -70, 50, 50, false) == APPROACH_BEHIND,
			"south-to-north: attack from south is BEHIND");
		Check(Classify_Approach(-70, -70, -50, 50, false) == APPROACH_LEFT,
			"south-to-north: attack from west is LEFT");
		Check(Classify_Approach(-70, -70, 50, -50, false) == APPROACH_RIGHT,
			"south-to-north: attack from east is RIGHT");
		Check(Classify_Approach(-70, -70, 50, -50, true) == APPROACH_AIR,
			"airborne attack always classifies as AIR");

		// Rotate bases: Computer at west (30, 100), human seen at east (100, 30): base_vec = (+70, -70).
		// Facing east: left is north (-50, -50), right is south (+50, +50).
		Check(Classify_Approach(70, -70, 50, -50, false) == APPROACH_FRONT
			&& Classify_Approach(70, -70, -50, -50, false) == APPROACH_LEFT
			&& Classify_Approach(70, -70, 50, 50, false) == APPROACH_RIGHT
			&& Classify_Approach(70, -70, -50, 50, false) == APPROACH_BEHIND,
			"west-to-east rotation preserves relative FRONT/LEFT/RIGHT/BEHIND");

		// Inverse conversion back to compass octant for initial watch direction.
		Check(Approach_To_Compass(APPROACH_FRONT, -70, -70) == 0
			&& Approach_To_Compass(APPROACH_LEFT, -70, -70) == 6
			&& Approach_To_Compass(APPROACH_RIGHT, -70, -70) == 2
			&& Approach_To_Compass(APPROACH_BEHIND, -70, -70) == 4,
			"Approach_To_Compass maps relative flank back to screen compass octant");
	}

	// 4. Seen-only pooling: unseen enemy base never fabricates ground relative approach.
	{
		HouseMemory seat;
		seat.Active = 1;
		seat.HomeX = 90;
		seat.HomeY = 90;
		seat.FoundEnemyBase = 0;	// never scouted any human structure
		Note_Base_Attack_Unit(seat, 3600, 101, 800, -40, -40, false, values);
		Note_Base_Attack_Unit(seat, 3630, 102, 800, -42, -38, false, values);
		seat.SeenVehicles = 4;
		seat.SeenInfantry = 1;
		seat.EarlyHarvestersLost = 1;

		std::vector<HouseMemory const *> list = { &seat };
		MatchObservation unseen_base = Pool_Observations(list, 10800, SIDE_GDI_IDX);
		Check(!unseen_base.HasApproach && unseen_base.FirstAttackMin == 4 && unseen_base.DominantCompass == 0,
			"ground attacks without seen enemy base do not guess relative approach");

		// Once a computer seat actually sees a human building, relative approach resolves cleanly.
		seat.FoundEnemyBase = 1;
		seat.EnemyBaseX = 20;
		seat.EnemyBaseY = 20;
		MatchObservation seen_base = Pool_Observations(list, 10800, SIDE_GDI_IDX);
		Check(seen_base.HasApproach && seen_base.ApproachPct[APPROACH_FRONT] == 100
			&& seen_base.VehiclePct == 80 && seen_base.EarlyHarvRaidsX10 == 10,
			"seen enemy base resolves relative approach and seen unit shares");
	}

	// 5. Match identity ring buffer (16 entries), MinFrames gate, and named vs pooled commander updates.
	{
		Dossier dossier;
		Ensure_Roster(dossier);

		MatchObservation obs;
		obs.MatchFrames = 12000;
		obs.PlayerSide = SIDE_NOD_IDX;
		obs.FirstAttackMin = 5;
		obs.HasSeenUnits = true;
		obs.InfantryPct = 25;
		obs.VehiclePct = 35;
		obs.AircraftPct = 40;
		obs.StealthPct = 30;
		obs.HasApproach = true;
		obs.ApproachPct[APPROACH_AIR] = 75;
		obs.ApproachPct[APPROACH_RIGHT] = 25;

		uint64_t const id1 = Generate_Match_Id(dossier, "TESTMAP.MAP", 12345u, SIDE_NOD_IDX, 2, 0xABCDu);
		uint64_t const id_diff_seed = Generate_Match_Id(dossier, "TESTMAP.MAP", 67890u, SIDE_NOD_IDX, 2, 0xABCDu);
		uint64_t const id_diff_spawn = Generate_Match_Id(dossier, "TESTMAP.MAP", 12345u, SIDE_NOD_IDX, 2, 0xABCEu);
		Check(id1 != 0 && id1 != id_diff_seed && id1 != id_diff_spawn,
			"generated match identity is non-zero and varies with match Seed and SpawnWaypoints");

		// Too short (< 9000 frames = 10 game minutes) must not record.
		bool const short_ok = Record_Match(dossier, id1, 8999, SIDE_NOD_IDX, true, "2026-12-13 08:00",
			obs, { SIDE_GDI_IDX }, { 0 }, { obs }, values);
		Check(!short_ok && dossier.Overall.Matches == 0,
			"matches shorter than AIProfileMinFrames (9000) are not recorded");

		// Eligible length records once for Overall, BySide[Nod], and GDI Commander 0 (Col. Traynor).
		bool const first_ok = Record_Match(dossier, id1, 12000, SIDE_NOD_IDX, true, "2026-12-13 08:15",
			obs, { SIDE_GDI_IDX }, { 0 }, { obs }, values);
		Check(first_ok && dossier.Overall.Matches == 1
			&& dossier.BySide[SIDE_NOD_IDX].Matches == 1
			&& dossier.BySide[SIDE_GDI_IDX].Matches == 0
			&& dossier.Commanders[SIDE_GDI_IDX][0].Losses == 1
			&& dossier.Commanders[SIDE_GDI_IDX][0].Habits.Matches == 1
			&& dossier.Commanders[SIDE_GDI_IDX][1].Habits.Matches == 0,
			"match records Overall, active player side, and only facing named commander");

		// Reloading and re-finishing the same saved match must be deduplicated.
		bool const dup_ok = Record_Match(dossier, id1, 13000, SIDE_NOD_IDX, false, "2026-12-13 08:20",
			obs, { SIDE_GDI_IDX }, { 0 }, { obs }, values);
		Check(!dup_ok && dossier.Overall.Matches == 1 && dossier.Commanders[SIDE_GDI_IDX][0].Wins == 0,
			"re-finishing a saved ending with the same MatchId never counts twice");

		// Fresh named commander (index 1) has 0 matches of its own; returning commander (index 0) has 1; generic uses BySide/Overall.
		HabitRecord const & returning_h = Select_Habits_For_Seat(dossier, SIDE_GDI_IDX, 0, SIDE_NOD_IDX, values);
		HabitRecord const & fresh_h = Select_Habits_For_Seat(dossier, SIDE_GDI_IDX, 1, SIDE_NOD_IDX, values);
		HabitRecord const & generic_nod = Select_Habits_For_Seat(dossier, SIDE_GDI_IDX, -1, SIDE_NOD_IDX, values);
		HabitRecord const & generic_random = Select_Habits_For_Seat(dossier, SIDE_GDI_IDX, -1, SIDE_UNKNOWN_IDX, values);
		Check(returning_h.Matches == 1 && fresh_h.Matches == 0 && generic_nod.Matches == 1 && generic_random.Matches == 1,
			"named commanders keep own history while generic/random seats use BySide or Overall");

		// Ring buffer holds last 16 MatchIds and evicts oldest on the 17th.
		for (int i = 0; i < 16; i++) {
			uint64_t const next_id = 1000ull + (uint64_t)i;
			Push_Match_Id(dossier, next_id);
		}
		Check((int)dossier.MatchIds.size() == MATCH_RING_MAX && !Has_Match_Id(dossier, id1) && Has_Match_Id(dossier, 1015ull),
			"match ID ring buffer caps at 16 entries and evicts oldest");
	}

	// 6. Expectation influence scaling (1/2/3+ matches x Easy/Medium/Hard), fade-out, and bounded dual-use weights.
	{
		HabitRecord h;
		h.Matches = 1;
		h.AircraftPct = 30;
		h.ApproachPct[APPROACH_AIR] = 60;
		h.FirstAttackMin = 5;
		Check(Derive_Expectations(h, 2, values).InfluencePct == 10, "1 match at Hard -> 10% influence");
		h.Matches = 2;
		Check(Derive_Expectations(h, 2, values).InfluencePct == 20, "2 matches at Hard -> 20% influence");
		h.Matches = 5;
		Expectations const easy_e = Derive_Expectations(h, 0, values);
		Expectations const med_e = Derive_Expectations(h, 1, values);
		Expectations const hard_e = Derive_Expectations(h, 2, values);
		Check(easy_e.InfluencePct == 0 && med_e.InfluencePct == 15 && hard_e.InfluencePct == 30,
			"3+ matches scale to Easy 0%, Medium 15% (50% of 30), Hard 30%");

		// Fade-out over FadeSightings = 4 in-match events.
		Check(Effective_Influence(hard_e, 0, values) == 30
			&& Effective_Influence(hard_e, 2, values) == 15
			&& Effective_Influence(hard_e, 4, values) == 0,
			"influence fades linearly to 0 as in-match sightings arrive");

		// Pure single-purpose AA must NOT be boosted before actual sightings; dual-use ground+air is bounded <= +30%.
		int const pure_aa = Dual_Use_Weight(100, hard_e, 0, values, false, true, false, false, false);
		int const dual_use = Dual_Use_Weight(100, hard_e, 0, values, false, true, true, true, true);
		int const faded = Dual_Use_Weight(100, hard_e, 4, values, false, true, true, true, true);
		Check(pure_aa == 100 && dual_use == 130 && faded == 100,
			"dual-use teams receive bounded <=30% nudge while pure-AA waits for sightings");
	}

	// 7. Plain-English setup, score, and dossier lines.
	{
		HabitRecord h;
		h.Matches = 6;
		h.AircraftPct = 35;
		h.ApproachPct[APPROACH_AIR] = 55;
		Expectations const exp = Derive_Expectations(h, 2, values);
		Check(Format_Setup_Line(exp, true, true, true) == "Remembers you: 6 matches. Expects air attacks.",
			"setup subtitle formats plain-English match count and expectation");
		Check(Format_Setup_Line(exp, true, false, true) == "Remembers you: 6 matches.",
			"AIProfileShowExpects=no hides expectation clause while keeping match count");
		Check(Format_Setup_Line(exp, false, true, true) == "Habit memory is turned off in Options.",
			"RememberHabits=off reports clearly on setup screen");

		MatchObservation obs;
		obs.FirstAttackMin = 9;
		obs.DominantCompass = 0;	// north
		Check(Format_Score_Line(obs) == "Noted: you attacked from the north around game minute 9",
			"score screen line names compass direction and game minute");

		std::vector<std::string> lines;
		Format_Dossier_Lines(h, lines);
		Check(!lines.empty(), "dossier formatter produces plain-English habit bullets");
	}

	// 8. AIBlock serialization and digest determinism.
	{
		HouseMemory src;
		src.Active = 1;
		Split_Match_Id(0x1122334455667788ull, src.MatchIdLo, src.MatchIdHi);
		src.CommanderSide = SIDE_NOD_IDX;
		src.CommanderIndex = 3;
		src.PlayerHouse = 0;
		src.PlayerSide = SIDE_GDI_IDX;
		src.HomeX = 64;
		src.HomeY = 96;
		src.Expect.RemembersMatches = 4;
		src.Expect.InfluencePct = 30;
		src.Expect.ExpectedApproach = APPROACH_LEFT;
		src.Expect.ExpectsAir = true;
		src.Expect.ExpectsRaid = true;
		src.InMatchEvidence = 2;
		src.WatchSide = 6;
		src.WatchMoves = 3;
		src.FirstAttackFrame = 4500;
		src.FirstAttackCompass = 6;
		src.AttacksCount = 2;
		src.AttackOctantWorth[6] = 2400;
		src.FoundEnemyBase = 1;
		src.EnemyBaseX = 20;
		src.EnemyBaseY = 24;
		src.SeenInfantry = 8;
		src.SeenVehicles = 5;
		src.SeenDefencesAndWalls = 14;
		src.SeenWallOverlayPeak = 11;
		src.EarlyHarvestersLost = 1;
		Insert_Sorted_Id(src.SeenIds, 42, MAX_SEEN_IDS);
		Insert_Sorted_Id(src.SeenIds, 17, MAX_SEEN_IDS);

		AIBlock::Writer out;
		Write(out, src);
		AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
		HouseMemory dst;
		bool const ok = Read(in, dst);
		Check(ok && in.At_End() && Digest(src) == Digest(dst)
			&& Make_Match_Id(dst.MatchIdLo, dst.MatchIdHi) == 0x1122334455667788ull
			&& dst.Expect.ExpectedApproach == APPROACH_LEFT && dst.Expect.ExpectsAir
			&& dst.SeenDefencesAndWalls == 14 && dst.SeenWallOverlayPeak == 11
			&& dst.SeenIds.size() == 2 && dst.SeenIds[0] == 17 && dst.SeenIds[1] == 42,
			"HouseMemory AIBlock Write/Read round-trip and Digest match identically");
	}

	if (Failures > 0) {
		std::printf("\n%d check(s) FAILED.\n", Failures);
		return(1);
	}
	std::printf("\nAll aiprofile checks passed.\n");
	return(0);
}
