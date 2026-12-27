/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for Stage 9 Part A pure tactical rules (aitactics.h, aisearch.h Stage 1b, aistyles.h home sensor).

#include "aitactics.h"
#include "aisearch.h"
#include "aistyles.h"

#include <cstdio>
#include <utility>
#include <vector>

namespace
{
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
	using namespace AITactics;
	Values const values;

	// 1. Defaults & TACT record serialization / digest.
	Check(values.Powers && values.EMPMinWorth == 1500 && values.SuperWaveHold == 600
		&& values.LevelSuperWave[0] == 0 && values.LevelSuperWave[1] == 0 && values.LevelSuperWave[2] == 1
		&& values.Retreat && values.RetreatHealthPct == 35 && values.FallbackRange == 14
		&& values.FactionTools && values.AirStrikeMin == 2 && values.SearchFields,
		"default rules values match stage 9A plan");

	{
		Record empty;
		Check(Empty(empty) && Digest(empty) == 0, "empty TACT record has zero digest");

		Record filled;
		filled.SetupKnown = 1;
		filled.SetupNodMask = 0x6u;
		filled.SeenNodMask = 0x2u;
		filled.FieldsKnown = 1;
		filled.Fields = { { 21, 22 }, { 81, 71 }, { 112, 48 } };
		filled.ScanX = 44;
		filled.ScanY = 58;
		filled.ScanRadius = 9;
		filled.ScanUntil = 1200;
		filled.FirestormOnAt = 900;
		filled.FirestormThreatAt = 930;
		filled.SwHoldArmy = 2;
		filled.SwHoldPhase = 1;
		filled.SwHoldStart = 1000;
		filled.SwHoldUntil = 1400;
		filled.SwSuperSlot = 3;
		filled.SwFiredArmy = 1;
		Set_Cooldown(filled, 77, COOLDOWN_RETREAT, 1800);
		Set_Cooldown(filled, 88, COOLDOWN_FALLBACK, 1500);
		Mark_Unhealed_Retreat(filled, 77);
		filled.SubState = SUB_MOVING;
		filled.SubApcId = 101;
		filled.SubTargetId = 202;
		filled.SubTargetX = 60;
		filled.SubTargetY = 70;
		filled.SubStartedAt = 1100;
		filled.SubPassengers = { 301, 302, 303 };
		filled.EmpShots = 2;
		filled.FirestormOns = 3;
		filled.FirestormOffs = 2;
		filled.RadarScans = 4;
		filled.SuperWaveHolds = 1;
		filled.SuperWaveFires = 1;
		filled.Retreats = 5;
		filled.Fallbacks = 2;
		filled.SubDrops = 1;
		filled.AirStrikes = 3;

		uint32_t const d1 = Digest(filled);
		AIBlock::Writer writer;
		Write(filled, writer);
		AIBlock::Reader reader(writer.Bytes.data(), writer.Bytes.size());
		Record loaded;
		bool const ok = Read(loaded, reader);
		Check(ok && loaded == filled && Digest(loaded) == d1 && d1 != 0, "TACT record round-trips through AIBlock with identical digest");

		loaded.EmpShots++;
		Check(Digest(loaded) != d1, "TACT digest changes when a saved field changes");

		Record field_mutated = filled;
		field_mutated.Fields[1].X++;
		Check(Digest(field_mutated) != d1, "TACT digest changes when a saved Stage 1b field centre changes");

		AIBlock::Reader short_reader(writer.Bytes.data(), writer.Bytes.size() / 2);
		Record rejected;
		Check(!Read(rejected, short_reader) && Empty(rejected), "truncated TACT body loads as empty");
	}

	// 2. EMP targeting: range, minimum worth, collateral exclusion.
	{
		std::vector<EmpCannon> const cannons = { { 10, 20, 20, 30, 4 } };
		std::vector<EmpObject> objs = {
			{ 35, 25, 900, true },
			{ 36, 26, 800, true },
			{ 80, 80, 3000, true },	// out of range
		};
		EmpPick const hit = Pick_EMP_Target(cannons, objs, values.EMPMinWorth);
		Check(hit.Valid && hit.EnemyWorth == 1700 && hit.OwnWorth == 0 && hit.Count == 2 && hit.CannonId == 10,
			"EMP fires on in-range enemy cluster >= AIEMPMinWorth and ignores out-of-range cluster");

		// Collateral >= half enemy worth blocks firing at that cluster.
		objs.push_back({ 35, 26, 900, false });
		EmpPick const blocked = Pick_EMP_Target(cannons, objs, values.EMPMinWorth);
		Check(!blocked.Valid, "EMP skips blast cell where own/allied units are worth >= half enemy value");

		// Small friendly presence (< half enemy worth) still allows the shot.
		objs.back().Worth = 400;
		EmpPick const net_ok = Pick_EMP_Target(cannons, objs, values.EMPMinWorth);
		Check(net_ok.Valid && net_ok.Score == 1300, "EMP fires when friendly collateral is strictly below half enemy value");

		// Strict Euclidean range (< RangeCells^2, matching suprtype.cpp:824).
		EmpCannon const edge_cannon{ 11, 20, 20, 30, 4 };
		Check(Emp_Cannon_Reaches(edge_cannon, 49, 20)
			&& !Emp_Cannon_Reaches(edge_cannon, 50, 20)
			&& !Emp_Cannon_Reaches(edge_cannon, 42, 42),
			"EMP range enforces strict Euclidean < RangeCells^2 matching suprtype.cpp");
		std::vector<EmpObject> const edge_objs = { { 50, 20, 2000, true }, { 42, 42, 2000, true } };
		Check(!Pick_EMP_Target({ edge_cannon }, edge_objs, values.EMPMinWorth).Valid,
			"Pick_EMP_Target rejects clusters at or outside Euclidean RangeCells^2");
	}

	// 3. Firestorm Defense activation and charge conservation.
	{
		std::vector<WallPoint> const walls = { { 30, 30 }, { 31, 30 }, { 32, 30 } };
		std::vector<IncomingThreat> const far_enemy = { { 60, 60, 60, 60, false } };
		Check(!Threatens_Firestorm_Walls(walls, far_enemy, values.FirestormTriggerCells),
			"distant enemy does not trigger Firestorm wall");

		std::vector<IncomingThreat> const near_unit = { { 32, 33, 32, 33, false } };
		Check(Threatens_Firestorm_Walls(walls, near_unit, values.FirestormTriggerCells),
			"enemy unit near Firestorm wall triggers defense");

		std::vector<IncomingThreat> const crossing_missile = { { 31, 15, 31, 45, true } };
		Check(Threatens_Firestorm_Walls(walls, crossing_missile, values.FirestormTriggerCells),
			"incoming missile crossing Firestorm wall line triggers defense");

		Check(Firestorm_Charge_Pct(false, true, 0, 1000, 2) == 100
			&& Firestorm_Charge_Pct(false, true, 400, 1000, 2) == 60
			&& Firestorm_Charge_Pct(true, true, 1000, 1000, 2) == 50,
			"Firestorm charge percentage handles full, conserved partial, and draining states");

		Check(Firestorm_Decide(false, true, true, true, 100, 500, -1, -1, values) == FS_ACTIVATE,
			"Firestorm activates when ready, walled, threatened, and sufficiently charged");
		Check(Firestorm_Decide(false, true, true, true, 10, 500, -1, -1, values) == FS_NONE,
			"Firestorm holds off when remaining charge is below AIFirestormMinChargePct");
		Check(Firestorm_Decide(true, true, true, false, 80, 550, 500, 510, values) == FS_NONE,
			"Firestorm stays on during minimum hold and quiet window");
		Check(Firestorm_Decide(true, true, true, false, 70, 700, 500, 520, values) == FS_DEACTIVATE,
			"Firestorm deactivates once quiet window passes to conserve charge");
	}

	// 4. Radar Scan priority ordering.
	{
		std::vector<ScanCandidate> const scans = {
			{ SCAN_STALE_BASE, 50, 50, 1200, 30 },
			{ SCAN_CLOAK_BASE, 60, 60, 600, 40 },
			{ SCAN_WALL_START, 70, 70, 300, 45 },
		};
		Check(Pick_Radar_Scan(scans, values.ScanStaleFrames) == 2,
			"Radar Scan prefers unconfirmed walled start over cloaked or stale base");

		std::vector<ScanCandidate> const fresh_only = {
			{ SCAN_STALE_BASE, 50, 50, 300, 20 },
		};
		Check(Pick_Radar_Scan(fresh_only, values.ScanStaleFrames) == -1,
			"Radar Scan does not waste scan on a recently seen enemy base");
	}

	// 5. Superweapon-timed wave (sw_wave).
	{
		Check(!Level_Allows_Super_Wave(values, 0) && !Level_Allows_Super_Wave(values, 1) && Level_Allows_Super_Wave(values, 2),
			"AILevelSuperWave defaults to Hard only (0,0,1)");

		std::vector<SuperCandidate> const supers = {
			{ 0, SW_KIND_EMP, 100, false },		// EMP out of range
			{ 1, SW_KIND_MULTI, 420, true },	// Multi-Missile within 600 frames
			{ 2, SW_KIND_ION, 750, true },		// Ion Cannon too far from ready
		};
		int const pick = Pick_Wave_Super(supers, values.SuperWaveHold);
		Check(pick == 1, "Pick_Wave_Super selects in-range offensive superweapon within AISuperWaveHold");

		Record rec;
		SuperCandidate charging{ 1, SW_KIND_ION, 300, true };
		Check(Wave_Super_Step(rec, 5, 1, 1000, false, &charging, values.SuperWaveHold) == SWHOLD_WAIT
			&& rec.SwHoldArmy == 5 && rec.SuperWaveHolds == 1,
			"wave holds when offensive superweapon is within AISuperWaveHold frames");

		charging.FramesLeft = 0;
		Check(Wave_Super_Step(rec, 5, 1, 1300, false, &charging, values.SuperWaveHold) == SWHOLD_FIRE_AND_GO
			&& rec.SwFiredArmy == 5 && rec.SuperWaveFires == 1,
			"wave fires superweapon and commits once charge finishes");

		Check(Wave_Super_Step(rec, 5, 2, 1600, false, &charging, values.SuperWaveHold) == SWHOLD_GO,
			"same wave does not hold a second time after its coordinated strike fired");
	}

	// 6. Retreat & fallback classification and geometry.
	{
		UnitFacts air;
		air.Armed = true;
		air.IsAircraft = true;
		air.HealthPct = 80;
		air.MaxAmmo = 6;
		air.Ammo = 0;
		Check(Decide_Retreat(air, false, false, values) == TACTIC_RETREAT_REARM,
			"armed aircraft out of ammo retreats to rearm");

		air.Ammo = 4;
		air.HealthPct = 30;
		Check(Decide_Retreat(air, false, false, values) == TACTIC_RETREAT_HURT,
			"armed aircraft below AIRetreatHealthPct retreats to repair");

		air.CanRepair = false;
		Check(Decide_Retreat(air, false, false, values) == TACTIC_STAY,
			"hurt aircraft with ammo stays in action when house has no operational repair bay");
		air.Ammo = 0;
		Check(Decide_Retreat(air, false, false, values) == TACTIC_RETREAT_REARM,
			"hurt aircraft without repair bay still retreats to helipad when out of ammo");

		UnitFacts raider;
		raider.Armed = true;
		raider.InRaidOrSmallTeam = true;
		raider.Speed = Speed_Scaled(8);
		raider.HealthPct = 25;
		Check(Decide_Retreat(raider, false, false, values) == TACTIC_RETREAT_HURT,
			"fast ground raider below AIRetreatHealthPct disengages");

		raider.CanRepair = false;
		Check(Decide_Retreat(raider, false, false, values) == TACTIC_STAY,
			"fast raider does not enter hurt-retreat loop when house cannot repair it");
		raider.CanRepair = true;
		raider.RetreatedUnhealed = true;
		Check(Decide_Retreat(raider, false, false, values) == TACTIC_STAY,
			"unit that never healed since its last hurt retreat does not re-trigger hurt retreat");

		Record cd_rec;
		Mark_Unhealed_Retreat(cd_rec, 501);
		Check(Has_Unhealed_Retreat(cd_rec, 501) && Clear_Unhealed_Retreat(cd_rec, 501) && !Has_Unhealed_Retreat(cd_rec, 501),
			"UnhealedRetreats latches and clears cleanly once unit heals");
		bool none_evicted = true;
		for (int i = 0; i < MAX_COOLDOWNS; i++) {
			none_evicted = none_evicted && (Set_Cooldown(cd_rec, 1000 + i, COOLDOWN_RETREAT, 500 + i) == -1);
		}
		int const update_existing = Set_Cooldown(cd_rec, 1005, COOLDOWN_RETREAT, 900);
		int const evicted_id = Set_Cooldown(cd_rec, 2000, COOLDOWN_RETREAT, 950);
		Check(none_evicted && update_existing == -1 && evicted_id == 1000 && (int)cd_rec.Cooldowns.size() == MAX_COOLDOWNS,
			"Set_Cooldown reports evicted unit ID at MAX_COOLDOWNS so recruitability can be restored");

		UnitFacts harv = raider;
		harv.IsHarvester = true;
		Check(Decide_Retreat(harv, true, true, values) == TACTIC_STAY,
			"harvesters are excluded from tactical raider retreat");

		UnitFacts slow;
		slow.Armed = true;
		slow.InRaidOrSmallTeam = false;
		slow.Speed = Speed_Scaled(4);
		slow.HealthPct = 38;
		Check(Decide_Retreat(slow, true, true, values) == TACTIC_FALLBACK,
			"hurt outnumbered slow unit near friendly base defence falls back");
		Check(Decide_Retreat(slow, false, true, values) == TACTIC_STAY,
			"hurt slow unit far from base defences fights on");
		slow.AllOut = true;
		Check(Decide_Retreat(slow, true, true, values) == TACTIC_STAY,
			"all-out remnant units never fall back");

		int fx = 0;
		int fy = 0;
		Fallback_Point(40, 20, 30, 20, 20, 20, 3, fx, fy);
		Check(fx == 27 && fy == 20, "Fallback_Point places slow unit behind friendly defence away from enemy");
	}

	// 7. Faction tools: subterranean drops & aircraft strike leader.
	{
		Check(Is_Subterranean_Transport(true, 5, false, false)
			&& !Is_Subterranean_Transport(true, 0, false, false)
			&& !Is_Subterranean_Transport(false, 5, false, false),
			"subterranean transport identified by subterranean + passenger capacity properties");

		std::vector<SubdropCandidate> const drops = {
			{ 1, 50, 50, 300, 100, 20, false },	// paved (!CanBurrow)
			{ 2, 52, 52, 260, 900, 20, true },	// too heavily guarded
			{ 3, 55, 55, 220, 200, 25, true },	// unpaved & lightly guarded
		};
		Check(Pick_Subdrop_Target(drops, values.SubDropMaxGuard) == 2,
			"Pick_Subdrop_Target rejects paved and heavily guarded spots, picking lightly guarded burrowable cell");

		Check(Is_Strike_Aircraft(true, true, false, false, 0, false)
			&& !Is_Strike_Aircraft(true, true, true, false, 0, false)
			&& !Is_Strike_Aircraft(true, true, false, true, 0, false)
			&& !Is_Strike_Aircraft(true, false, false, false, 0, false),
			"strike aircraft filter excludes dropships, carryalls, and unarmed scouts");

		std::vector<AirTargetCandidate> const targets = {
			{ 10, 60, 60, 2500, 4000, 25 },		// heavy SAM umbrella (> 150% of 1800)
			{ 11, 64, 62, 1800, 300, 28 },		// lightly defended refinery/factory
		};
		Check(Pick_Air_Strike_Target(targets, 1800, values.AirMaxThreatPct) == 1,
			"aircraft strike leader avoids heavy AA cluster and groups onto manageable high-value target");
	}

	// 8. Far-side wave raid, precaution sensor, and Stage 1b search.
	{
		int const near_side = Score_Far_Raid_Target(10, 50, 60, 50, 48, 50, false);
		int const far_side = Score_Far_Raid_Target(10, 50, 60, 50, 74, 52, false);
		int const across_map = Score_Far_Raid_Target(10, 50, 60, 50, 115, 50, false);
		Check(far_side > near_side && far_side > across_map,
			"raid_far scores economic targets on the far side of the enemy base above near-side and distant bases");

		Check(AIStyles::Home_Sensor_Wanted(AIStyles::SENSOR_PRECAUTION, true, true, 0)
			&& !AIStyles::Home_Sensor_Wanted(AIStyles::SENSOR_PRECAUTION, false, true, 0)
			&& !AIStyles::Home_Sensor_Wanted(AIStyles::SENSOR_PRECAUTION, true, false, 0)
			&& !AIStyles::Home_Sensor_Wanted(AIStyles::SENSOR_NEVER, true, true, 4),
			"precaution home sensor wanted for Turtle/Urbanist with radar + Nod/Random enemy, never for Rusher/Guerrilla");

		std::vector<std::pair<int, int>> tib;
		for (int dy = 0; dy < 3; dy++) {
			for (int dx = 0; dx < 3; dx++) {
				tib.emplace_back(20 + dx, 20 + dy);
				tib.emplace_back(80 + dx, 70 + dy);
			}
		}
		tib.emplace_back(50, 50);	// stray single cell
		std::vector<AISearch::FieldPoint> const fields = AISearch::Cluster_Fields(tib, 12, 6, 16);
		Check(fields.size() == 2 && fields[0].Cells == 9 && fields[1].Cells == 9,
			"Stage 1b Cluster_Fields groups Tiberium patches into compact centres and drops stray cells");

		// Cells in row order take the short way, which ends at the first row out of reach. A far stray cell at the end breaks
		// the order and forces the long way over every cell; the fields must come out the same.
		uint32_t seed = 12345;
		bool same = true;
		for (int round = 0; round < 40; round++) {
			std::vector<std::pair<int, int>> rows;
			int const side = 40 + round * 4;
			for (int y = 0; y < side; y++) {
				for (int x = 0; x < side; x++) {
					seed = seed * 1664525u + 1013904223u;
					if ((seed >> 24) < 20u + (uint32_t)((x / 9 + y / 7) % 5) * 30u) {
						rows.emplace_back(x + 100, y + 100);
					}
				}
			}
			std::vector<AISearch::FieldPoint> const quick = AISearch::Cluster_Fields(rows, 3 + round % 12, 6, 64);
			rows.emplace_back(0, 0);
			std::vector<AISearch::FieldPoint> const slow = AISearch::Cluster_Fields(rows, 3 + round % 12, 6, 64);
			same = same && !quick.empty() && quick.size() == slow.size();
			for (size_t i = 0; same && i < quick.size(); i++) {
				same = quick[i].X == slow[i].X && quick[i].Y == slow[i].Y && quick[i].Cells == slow[i].Cells;
			}
		}
		Check(same, "Cluster_Fields finds the same fields by rows as by looking at every cell");

		std::vector<std::pair<int, int>> const anchors = { { 90, 20 } };
		std::vector<AISearch::Landmark> const lms = {
			{ AISearch::LANDMARK_FIELD, 50, 20, -1, false, true },	// claimed by ally
			{ AISearch::LANDMARK_FIELD, 52, 24, -1, false, false },	// free between-base field
		};
		Check(AISearch::Pick_Secondary_Landmark(lms, 20, 20, 10, 20, anchors, 1000, 1800, 30) == 1,
			"allied computers split unvisited Tiberium fields instead of targeting the same field");

		int const fresh_sector = AISearch::Sector_Age_Score(20, 4000, 6000, 30, 0);
		int const stale_sector = AISearch::Sector_Age_Score(50, 500, 6000, 30, 0);
		int const never_sector = AISearch::Sector_Age_Score(90, -1, 6000, 30, 0);
		Check(never_sector < stale_sector && stale_sector < fresh_sector,
			"Sector_Age_Score prioritizes never-seen ground, then older unseen sectors over closer fresher ones");
	}

	if (Failures != 0) {
		std::printf("\n%d test(s) FAILED\n", Failures);
		return(1);
	}
	std::printf("\nAll AITactics tests passed.\n");
	return(0);
}
