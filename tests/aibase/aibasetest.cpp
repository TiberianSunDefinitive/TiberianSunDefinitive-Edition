/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "aibase.h"

#include <cstdio>
#include <cstdlib>

namespace
{
	int Checks = 0;
	int Failures = 0;

	void Check(bool ok, char const * expr, int line)
	{
		Checks++;
		if (!ok) {
			Failures++;
			std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		}
	}

	#define EXPECT(expr) Check((expr), #expr, __LINE__)

	void Test_Silo_Need(void)
	{
		// A refinery's 80 bails with 28-bail loads: a silo is wanted once fewer than two loads (56) fit.
		EXPECT(!AIBase::Wants_Silo(80, 0, 28, 0, false));
		EXPECT(!AIBase::Wants_Silo(80, 24, 28, 0, false));
		EXPECT(AIBase::Wants_Silo(80, 25, 28, 0, false));
		EXPECT(AIBase::Wants_Silo(80, 80, 28, 0, false));
		// One already on the way, no storage at all, or the cap reached: none.
		EXPECT(!AIBase::Wants_Silo(80, 80, 28, 0, true));
		EXPECT(!AIBase::Wants_Silo(0, 0, 28, 0, false));
		EXPECT(!AIBase::Wants_Silo(80, 80, 0, 0, false));
		EXPECT(!AIBase::Wants_Silo(1280, 1280, 28, AIBase::SILO_MAX, false));
		EXPECT(AIBase::Wants_Silo(1160, 1160, 28, AIBase::SILO_MAX - 1, false));
	}

	void Test_Low_Power_Interrupt(void)
	{
		AIBase::Values v;

		// Power < Drain while building a non-power structure at 20/54 completion -> interrupt.
		EXPECT(AIBase::Should_Interrupt_For_Power(v, 100, 180, true, false, 12, 20, 54, 400, 300, 300, true));

		// Sufficient power -> no interrupt.
		EXPECT(!AIBase::Should_Interrupt_For_Power(v, 200, 180, true, false, 12, 20, 54, 400, 300, 300, true));

		// Already building a power structure -> no interrupt.
		EXPECT(!AIBase::Should_Interrupt_For_Power(v, 100, 180, true, true, 5, 10, 54, 400, 100, 300, true));

		// No Construction Yard -> no interrupt.
		EXPECT(!AIBase::Should_Interrupt_For_Power(v, 100, 180, false, false, 12, 20, 54, 400, 300, 300, true));

		// Nearly finished building (>= 85% = 46/54) finishes first rather than throwing away completion.
		EXPECT(!AIBase::Should_Interrupt_For_Power(v, 100, 180, true, false, 12, 48, 54, 400, 300, 300, true));
		EXPECT(AIBase::Should_Interrupt_For_Power(v, 100, 180, true, false, 12, 45, 54, 400, 300, 300, true));

		// Broke and no income -> do not thrash.
		EXPECT(!AIBase::Should_Interrupt_For_Power(v, 50, 150, true, false, 12, 2, 54, 10, 10, 300, false));
		// Broke in cash on hand, but refunded progress covers quarter of power plant -> interrupt.
		EXPECT(AIBase::Should_Interrupt_For_Power(v, 50, 150, true, false, 12, 15, 54, 10, 120, 300, false));

		// Switch disabled -> off.
		AIBase::Values off = v;
		off.LowPowerInterrupt = false;
		EXPECT(!AIBase::Should_Interrupt_For_Power(off, 100, 180, true, false, 12, 10, 54, 1000, 100, 300, true));
	}

	void Test_Engineer_Sell(void)
	{
		AIBase::Values v;

		// Footprint Chebyshev distance.
		EXPECT(AIBase::Footprint_Distance(10, 10, 10, 10, 3, 3) == 0);
		EXPECT(AIBase::Footprint_Distance(12, 12, 10, 10, 3, 3) == 0);
		EXPECT(AIBase::Footprint_Distance(13, 11, 10, 10, 3, 3) == 1);
		EXPECT(AIBase::Footprint_Distance(14, 11, 10, 10, 3, 3) == 2);
		EXPECT(AIBase::Footprint_Distance(7, 10, 10, 10, 3, 3) == 3);

		// Easy disabled by default (AIEngineerSellLevels = 0,1,1), Medium = 45 frames, Hard = 15 frames.
		bool en = true;
		EXPECT(AIBase::Engineer_Delay_For_Level(v, 0, en) == 0 && !en);
		EXPECT(AIBase::Engineer_Delay_For_Level(v, 1, en) == 45 && en);
		EXPECT(AIBase::Engineer_Delay_For_Level(v, 2, en) == 15 && en);

		// Easy never reflex-sells.
		AIBase::Record easy_rec;
		EXPECT(!AIBase::Check_Engineer_Sell(easy_rec, v, 0, 100, 50, 99, 1, false, false));
		EXPECT(!AIBase::Check_Engineer_Sell(easy_rec, v, 0, 200, 50, 99, 1, false, false));
		EXPECT(easy_rec.Watches.empty());

		// Medium waits 45 frames, then sells when no defender is poised.
		AIBase::Record med_rec;
		EXPECT(!AIBase::Check_Engineer_Sell(med_rec, v, 1, 100, 50, 99, 2, false, false));
		EXPECT(med_rec.Watches.size() == 1);
		EXPECT(!AIBase::Check_Engineer_Sell(med_rec, v, 1, 144, 50, 99, 1, false, false));
		EXPECT(AIBase::Check_Engineer_Sell(med_rec, v, 1, 145, 50, 99, 1, false, false));

		// Hard waits 15 frames; poised turret holds off selling; multi-engineer damage-only holds off selling.
		AIBase::Record hard_rec;
		EXPECT(!AIBase::Check_Engineer_Sell(hard_rec, v, 2, 500, 77, 88, 2, false, false));
		EXPECT(!AIBase::Check_Engineer_Sell(hard_rec, v, 2, 514, 77, 88, 1, false, false));
		// Poised turret blocks sale at frame 515.
		EXPECT(!AIBase::Check_Engineer_Sell(hard_rec, v, 2, 515, 77, 88, 1, true, false));
		// Multi-engineer only damaging healthy building blocks sale.
		EXPECT(!AIBase::Check_Engineer_Sell(hard_rec, v, 2, 515, 77, 88, 1, false, true));
		// Clear to capture with no defender -> sell!
		EXPECT(AIBase::Check_Engineer_Sell(hard_rec, v, 2, 515, 77, 88, 1, false, false));

		// Engineer walking away (dist increased from 1 to 2) does not trigger reflex sell.
		AIBase::Record walk_away;
		EXPECT(!AIBase::Check_Engineer_Sell(walk_away, v, 2, 600, 10, 20, 1, false, false));
		EXPECT(!AIBase::Check_Engineer_Sell(walk_away, v, 2, 620, 10, 20, 2, false, false));

		// Defender_Poised_To_Kill checks.
		EXPECT(!AIBase::Defender_Poised_To_Kill(100, 1, 0, false));
		EXPECT(AIBase::Defender_Poised_To_Kill(100, 2, 60, true));
		EXPECT(!AIBase::Defender_Poised_To_Kill(100, 0, 120, true));
		EXPECT(AIBase::Defender_Poised_To_Kill(100, 0, 220, true));

		// Sequential Multi-Engineer simulation (stock: capture_level = 0.25, engineer_damage = 1/3):
		// On a full 1000/1000 HP structure, 1..3 engineers only wear it down (1000 -> 667 -> 334 -> 125) without capturing;
		// the 4th engineer enters at 125/1000 (12.5% <= 25%) and captures.
		float const cap = 0.25f;
		float const dmg = 1.0f / 3.0f;
		EXPECT(AIBase::Engineers_Only_Damage(true, false, 1000, 1000, 0, cap, dmg));
		EXPECT(AIBase::Engineers_Only_Damage(true, false, 1000, 1000, 1, cap, dmg));
		EXPECT(AIBase::Engineers_Only_Damage(true, false, 1000, 1000, 2, cap, dmg));
		EXPECT(AIBase::Engineers_Only_Damage(true, false, 1000, 1000, 3, cap, dmg));
		EXPECT(!AIBase::Engineers_Only_Damage(true, false, 1000, 1000, 4, cap, dmg));
		// Pre-damaged 500/1000 HP structure: 1 engineer drops to 167 (only damages), 2nd engineer captures.
		EXPECT(AIBase::Engineers_Only_Damage(true, false, 500, 1000, 1, cap, dmg));
		EXPECT(!AIBase::Engineers_Only_Damage(true, false, 500, 1000, 2, cap, dmg));
		// Structure already in red health (250/1000 == 25%): 1 engineer captures immediately.
		EXPECT(!AIBase::Engineers_Only_Damage(true, false, 250, 1000, 1, cap, dmg));
		// Classic single-engineer capture (multi_engineer == false): 1 engineer captures at full health.
		EXPECT(!AIBase::Engineers_Only_Damage(false, false, 1000, 1000, 1, cap, dmg));
	}

	void Test_Yard_Rebuild_And_All_Out(void)
	{
		AIBase::Values v;
		AIBase::Record r;

		// Before ever owning a yard (e.g. Bases=Off), never orders MCV or fire-sales.
		EXPECT(AIBase::Decide_Yard_Action(r, v, false, false, true, true, false) == AIBase::YardAction::NONE);

		// Owned a yard, lost it for the first time, has War Factory & funding -> ORDER_MCV.
		r.YardHadAny = 1;
		EXPECT(AIBase::Decide_Yard_Action(r, v, false, false, true, true, true) == AIBase::YardAction::ORDER_MCV);

		// While MCV is alive or ordered -> NONE.
		EXPECT(AIBase::Decide_Yard_Action(r, v, false, true, true, true, true) == AIBase::YardAction::NONE);
		r.YardMcvState = AIBase::MCV_ORDERED;
		EXPECT(AIBase::Decide_Yard_Action(r, v, false, false, true, true, true) == AIBase::YardAction::NONE);
		r.YardMcvState = AIBase::MCV_NONE;

		// Already rebuilt once (YardRebuilds == 1) and lost yard again -> ALL_OUT even if War Factory remains.
		r.YardRebuilds = 1;
		EXPECT(AIBase::Decide_Yard_Action(r, v, false, false, true, true, true) == AIBase::YardAction::ALL_OUT);

		// Once AllOutDone == 1, never triggers a second time.
		r.AllOutDone = 1;
		EXPECT(AIBase::Decide_Yard_Action(r, v, false, false, true, true, true) == AIBase::YardAction::NONE);

		// First yard loss with NO War Factory and NO viable combat production -> ALL_OUT.
		AIBase::Record no_prod;
		no_prod.YardHadAny = 1;
		EXPECT(AIBase::Decide_Yard_Action(no_prod, v, false, false, false, false, false) == AIBase::YardAction::ALL_OUT);

		// First yard loss with NO War Factory, but still has viable Barracks production & cash -> keeps fighting without fire sale.
		EXPECT(AIBase::Decide_Yard_Action(no_prod, v, false, false, false, false, true) == AIBase::YardAction::NONE);
	}

	void Test_Harvesters_By_Distance(void)
	{
		AIBase::Values v;

		// 0 refineries -> 0 harvesters.
		int const d_close[2] = { 10, 12 };
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_close, 0, 0, false) == 0);

		// Close fields (<= 14 cells): Easy = 1 per ref, Medium/Hard = 2 per ref.
		EXPECT(AIBase::Wanted_Harvesters(v, 0, d_close, 1, 1, false) == 1);
		EXPECT(AIBase::Wanted_Harvesters(v, 1, d_close, 1, 1, false) == 2);
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_close, 2, 2, false) == 4);

		// Medium distance (15..30 cells): +1 per ref (Easy: 1->2, Med/Hard: 2->3).
		int const d_med[2] = { 20, 25 };
		EXPECT(AIBase::Wanted_Harvesters(v, 0, d_med, 1, 1, false) == 2);
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_med, 1, 1, false) == 3);
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_med, 2, 2, false) == 6);

		// Far distance (> 30 cells): +2 capped by AIHarvestersPerRefMax=3 (Easy capped at 2), total capped at 8.
		int const d_far[4] = { 40, 45, 50, 55 };
		EXPECT(AIBase::Wanted_Harvesters(v, 0, d_far, 1, 1, false) == 2);
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_far, 1, 1, false) == 3);
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_far, 4, 4, false) == 8);

		// Custom higher per-ref cap allows +2 -> 4 on far fields.
		AIBase::Values high_cap = v;
		high_cap.HarvestersPerRefMax = 4;
		EXPECT(AIBase::Wanted_Harvesters(high_cap, 2, d_far, 1, 1, false) == 4);

		// Unknown/unsafe field (-1) stays conservative at 1 per refinery.
		int const d_none[2] = { -1, -1 };
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_none, 2, 1, false) == 2);

		// Under active attack with >= 1 harvester per refinery: holds off extra distance harvesters.
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_far, 2, 2, true) == 2);
		// Under active attack with 0 harvesters: still replaces up to at least 1 per refinery / normal quota.
		EXPECT(AIBase::Wanted_Harvesters(v, 2, d_close, 1, 0, true) == 2);
	}

	void Test_Layout_And_Paving(void)
	{
		// War Factory (4x3 at 20,30): bib exit is (23,31), 3-cell clear exit lane is (24,31), (25,31), (26,31).
		int lx[8] = {};
		int ly[8] = {};
		int const n_wf = AIBase::Exit_Lane_Cells(AIBase::ExitKind::WEAPONS_FACTORY, 20, 30, 4, 3, 3, lx, ly, 8);
		EXPECT(n_wf == 3);
		EXPECT(lx[0] == 24 && ly[0] == 31);
		EXPECT(lx[1] == 25 && ly[1] == 31);
		EXPECT(lx[2] == 26 && ly[2] == 31);

		// Candidate 2x2 Power Plant at (24,30) covers (24..25, 30..31) -> blocks War Factory exit lane!
		EXPECT(AIBase::Footprint_Blocks_Exit_Lane(24, 30, 2, 2, AIBase::ExitKind::WEAPONS_FACTORY, 20, 30, 4, 3, 3));
		// Candidate 2x2 Power Plant north of War Factory at (20,27) -> clear!
		EXPECT(!AIBase::Footprint_Blocks_Exit_Lane(20, 27, 2, 2, AIBase::ExitKind::WEAPONS_FACTORY, 20, 30, 4, 3, 3));

		// GDI Barracks (2x2 at 10,10): 3-cell lane south from (11,12..14).
		EXPECT(AIBase::Footprint_Blocks_Exit_Lane(11, 13, 2, 2, AIBase::ExitKind::GDI_BARRACKS, 10, 10, 2, 2, 3));
		EXPECT(!AIBase::Footprint_Blocks_Exit_Lane(8, 10, 2, 2, AIBase::ExitKind::GDI_BARRACKS, 10, 10, 2, 2, 3));

		// Nod Hand of Nod (3x2 at 10,10): 3-cell lane south from (12,12..14).
		EXPECT(AIBase::Footprint_Blocks_Exit_Lane(12, 12, 1, 1, AIBase::ExitKind::NOD_BARRACKS, 10, 10, 3, 2, 3));
		EXPECT(!AIBase::Footprint_Blocks_Exit_Lane(10, 12, 2, 2, AIBase::ExitKind::NOD_BARRACKS, 10, 10, 3, 2, 3));

		// Refinery (4x3 at 20,30): 3-row East dock corridor [24..26, 30..32] matching HarvWait::Lane_Of (9 cells).
		int rx[AIBase::MAX_LANE_CELLS] = {};
		int ry[AIBase::MAX_LANE_CELLS] = {};
		int const n_ref = AIBase::Exit_Lane_Cells(AIBase::ExitKind::REFINERY, 20, 30, 4, 3, 3, rx, ry, AIBase::MAX_LANE_CELLS);
		EXPECT(n_ref == 9);
		EXPECT(rx[0] == 24 && ry[0] == 30);
		EXPECT(rx[1] == 24 && ry[1] == 31);
		EXPECT(rx[2] == 24 && ry[2] == 32);
		EXPECT(rx[8] == 26 && ry[8] == 32);
		// Candidate structure overlapping any cell in [24..26, 30..32] blocks Refinery dock corridor.
		EXPECT(AIBase::Footprint_Blocks_Exit_Lane(24, 32, 2, 2, AIBase::ExitKind::REFINERY, 20, 30, 4, 3, 3));
		EXPECT(AIBase::Footprint_Blocks_Exit_Lane(26, 30, 2, 2, AIBase::ExitKind::REFINERY, 20, 30, 4, 3, 3));
		// Candidate structure north or west of Refinery does not block East dock corridor.
		EXPECT(!AIBase::Footprint_Blocks_Exit_Lane(20, 27, 3, 3, AIBase::ExitKind::REFINERY, 20, 30, 4, 3, 3));
		EXPECT(!AIBase::Footprint_Blocks_Exit_Lane(27, 30, 2, 3, AIBase::ExitKind::REFINERY, 20, 30, 4, 3, 3));

		// Lane-tip 1-cell NRD1 pinch detection (< 2 passable orthogonal exits from lane tip).
		int ex[8] = {};
		int ey[8] = {};
		int const n_wf_ex = AIBase::Exit_Lane_Tip_Exits(AIBase::ExitKind::WEAPONS_FACTORY, 20, 30, 4, 3, 3, ex, ey, 8);
		EXPECT(n_wf_ex == 3);
		EXPECT(ex[0] == 27 && ey[0] == 31);
		EXPECT(ex[1] == 26 && ey[1] == 30);
		EXPECT(ex[2] == 26 && ey[2] == 32);
		int const n_ref_ex = AIBase::Exit_Lane_Tip_Exits(AIBase::ExitKind::REFINERY, 20, 30, 4, 3, 3, ex, ey, 8);
		EXPECT(n_ref_ex == 5);
		EXPECT(ex[0] == 27 && ey[0] == 30);
		EXPECT(ex[3] == 26 && ey[3] == 29);
		EXPECT(ex[4] == 26 && ey[4] == 33);
		EXPECT(AIBase::Exit_Lane_Tip_Pinched(0));
		EXPECT(AIBase::Exit_Lane_Tip_Pinched(1));		// 1-cell NRD1 alley pinch
		EXPECT(!AIBase::Exit_Lane_Tip_Pinched(2));		// NRD2 boulevard / T-junction
		EXPECT(!AIBase::Exit_Lane_Tip_Pinched(3));		// Open ground
		EXPECT(AIBase::EXPAND_MIN_BUILDABLE_CELLS == 16 && AIBase::EXPAND_BUILDABLE_RADIUS == 6);
		EXPECT(AIBase::RECORD_VERSION == 1u);

		// Two-tier LayoutReject: URBAN_SOFT (road overlap/rail proximity) always beats EXIT_HARD (factory exit block).
		EXPECT(AIBase::Combine_Layout_Reject(AIBase::LayoutReject::NONE, AIBase::LayoutReject::URBAN_SOFT) == AIBase::LayoutReject::URBAN_SOFT);
		EXPECT(AIBase::Combine_Layout_Reject(AIBase::LayoutReject::URBAN_SOFT, AIBase::LayoutReject::EXIT_HARD) == AIBase::LayoutReject::EXIT_HARD);
		EXPECT(!AIBase::Better_Layout_Fallback(false, AIBase::LayoutReject::NONE, AIBase::LayoutReject::NONE));
		EXPECT(AIBase::Better_Layout_Fallback(false, AIBase::LayoutReject::NONE, AIBase::LayoutReject::EXIT_HARD));
		EXPECT(AIBase::Better_Layout_Fallback(true, AIBase::LayoutReject::EXIT_HARD, AIBase::LayoutReject::URBAN_SOFT));
		EXPECT(!AIBase::Better_Layout_Fallback(true, AIBase::LayoutReject::URBAN_SOFT, AIBase::LayoutReject::EXIT_HARD));
		EXPECT(!AIBase::Better_Layout_Fallback(true, AIBase::LayoutReject::URBAN_SOFT, AIBase::LayoutReject::URBAN_SOFT));
		EXPECT(!AIBase::Better_Layout_Fallback(true, AIBase::LayoutReject::EXIT_HARD, AIBase::LayoutReject::EXIT_HARD));

		// Centralized Is_Walkable_Bridge_For: standard bridges allow ground/train (not ships); elevated rail is train-only.
		EXPECT(!AIBase::Is_Walkable_Bridge_For(false, false, false, false));
		EXPECT(!AIBase::Is_Walkable_Bridge_For(false, true, true, false));
		EXPECT(AIBase::Is_Walkable_Bridge_For(true, false, false, false));
		EXPECT(AIBase::Is_Walkable_Bridge_For(true, false, true, false));
		EXPECT(!AIBase::Is_Walkable_Bridge_For(true, false, false, true));
		EXPECT(!AIBase::Is_Walkable_Bridge_For(true, true, false, false));
		EXPECT(AIBase::Is_Walkable_Bridge_For(true, true, true, false));
		EXPECT(!AIBase::Is_Walkable_Bridge_For(true, true, true, true));

		// Garrison-aware AIKnowControl danger risk & selective cover garrison cap (Cargo < 3).
		EXPECT(AIBase::Building_Danger_Risk(0, 120, false) == 0);
		EXPECT(AIBase::Building_Danger_Risk(0, 120, true) == 120);
		EXPECT(AIBase::Building_Danger_Risk(0, 0, true) == 1);
		EXPECT(AIBase::Building_Danger_Risk(45, 0, false) == 45);
		EXPECT(AIBase::Building_Danger_Risk(45, 60, true) == 105);
		EXPECT(AIBase::Cover_Garrison_Has_Room(0));
		EXPECT(AIBase::Cover_Garrison_Has_Room(2));
		EXPECT(!AIBase::Cover_Garrison_Has_Room(3));
		EXPECT(!AIBase::Cover_Garrison_Has_Room(5));
		EXPECT(!AIBase::Cover_Garrison_Has_Room(-1));

		// AA quadrant spread picks the allowed quadrant with fewest AA structures, tie-breaking by AA value.
		int const aa_count[4] = { 2, 1, 0, 1 };
		int const aa_val[4] = { 70, 35, 0, 20 };
		EXPECT(AIBase::Pick_AA_Quadrant(aa_count, aa_val, 0xF, 0) == 2);
		// If quadrant 2 is disallowed (0xB = bits 0,1,3), picks quadrant 3 (count 1, value 20 < 35).
		EXPECT(AIBase::Pick_AA_Quadrant(aa_count, aa_val, 0xB, 0) == 3);

		// Paving conditions.
		AIBase::Values v;
		AIBase::Record r;
		// Neither Urbanist nor subterranean threat -> off.
		EXPECT(!AIBase::Should_Pave_Now(r, v, 100, 4000, false, true));
		// Urbanist with >= 2500 credits and burrow-blocking tile -> on.
		EXPECT(AIBase::Should_Pave_Now(r, v, 100, 2500, true, true));
		// Non-Urbanist after seeing/taking subterranean hit -> on at >= 2500 credits, off below 2500 or before NextPaveFrame.
		r.SubThreat = 1;
		r.NextPaveFrame = 200;
		EXPECT(!AIBase::Should_Pave_Now(r, v, 150, 3000, false, true));
		EXPECT(!AIBase::Should_Pave_Now(r, v, 200, 2499, false, true));
		EXPECT(AIBase::Should_Pave_Now(r, v, 200, 2500, false, true));
		// Tile that allows burrowing -> never paves against subterranean threat.
		EXPECT(!AIBase::Should_Pave_Now(r, v, 200, 5000, false, false));
	}

	void Test_Field_Creep_And_Second_Base(void)
	{
		AIBase::Values v;
		AIBase::TibPatch const patches[3] = {
			{ 54, 50, 5 },		// local remnant (4 cells away)
			{ 74, 50, 18 },		// creep band: 24 cells east (in 18..35, >= 8 cells)
			{ 105, 50, 30 }		// distant band: 55 cells east (> 35, >= 12 cells)
		};

		AIBase::FieldAnalysis const fa = AIBase::Classify_Tiberium_Patches(v, 50, 50, 5, patches, 3);
		EXPECT(fa.LocalCells == 5);
		EXPECT(fa.CreepX == 74 && fa.CreepY == 50 && fa.CreepCells == 18);
		EXPECT(fa.ExpandX == 105 && fa.ExpandY == 50 && fa.ExpandCells == 30);

		AIBase::Record rec;
		rec.HomeX = 50;
		rec.HomeY = 50;
		rec.LocalTibCells = fa.LocalCells;
		rec.CreepX = fa.CreepX;
		rec.CreepY = fa.CreepY;
		rec.ExpandFieldX = fa.ExpandX;
		rec.ExpandFieldY = fa.ExpandY;

		// Local Tiberium is thin (5 < 12) and creep field exists -> creep active, second base waits while creep field remains.
		EXPECT(AIBase::Should_Creep_Toward_Field(rec, v));
		EXPECT(!AIBase::Should_Order_Second_Base(rec, v, 2, 6000, false, true, false, true));

		// Creep scoring pulls Refineries/defences toward (74,50): cell (56,50) beats cell (44,50).
		int const w_toward = AIBase::Creep_Cell_Weight(50, 50, 74, 50, 56, 50, 0);
		int const w_away = AIBase::Creep_Cell_Weight(50, 50, 74, 50, 44, 50, 0);
		EXPECT(w_toward < w_away);

		// Once creep field is depleted (CreepX = -1), Medium and Hard with >= 5000 credits order 1 escorted second base
		// once SecondBaseMinFrame (12000) is reached; Easy does not.
		rec.CreepX = -1;
		rec.CreepY = -1;
		EXPECT(!AIBase::Should_Order_Second_Base(rec, v, 2, 6000, false, true, false, true, 11999));	// before Wave 1 gate
		EXPECT(!AIBase::Should_Order_Second_Base(rec, v, 0, 8000, false, true, false, true, 12000));	// Easy off
		EXPECT(!AIBase::Should_Order_Second_Base(rec, v, 1, 4999, false, true, false, true, 12000));	// short of 5000 credits
		EXPECT(!AIBase::Should_Order_Second_Base(rec, v, 2, 6000, true, true, false, true, 12000));	// under attack
		EXPECT(AIBase::Should_Order_Second_Base(rec, v, 1, 5000, false, true, false, true, 12000));	// Medium ok
		EXPECT(AIBase::Should_Order_Second_Base(rec, v, 2, 6000, false, true, false, true, 12000));	// Hard ok

		// At most 1 expansion base per match.
		rec.SecondBases = 1;
		EXPECT(!AIBase::Should_Order_Second_Base(rec, v, 2, 9000, false, true, false, true, 12000));
	}

	void Test_Memory_Serialization_And_Digest(void)
	{
		AIBase::Record empty;
		EXPECT(AIBase::Empty(empty));
		EXPECT(AIBase::Digest(empty) == 0u);

		AIBase::Record full;
		full.HomeX = 42;
		full.HomeY = 64;
		full.HeldStructure = 7;
		full.LowPowerFrame = 1350;
		full.LowPowerCount = 2;
		full.EngSellCount = 1;
		full.Watches.push_back(AIBase::EngWatch{ 101, 202, 1400, 2 });
		full.YardHadAny = 1;
		full.YardRebuilds = 1;
		full.YardMcvState = AIBase::MCV_MOVING;
		full.YardMcvType = 14;
		full.YardMcvId = 555;
		full.YardDeployX = 48;
		full.YardDeployY = 60;
		full.LastHarvQuota = 5;
		full.LayoutLaneSkips = 3;
		full.LayoutAASpreads = 2;
		full.SubThreat = 4;
		full.NextPaveFrame = 1800;
		full.PavedCells = 16;
		full.FieldScanFrame = 1500;
		full.LocalTibCells = 6;
		full.ExpandFieldX = 110;
		full.ExpandFieldY = 95;
		full.SecondBases = 1;
		full.ExpandState = AIBase::MCV_MOVING;
		full.ExpandMcvId = 777;
		full.EscortIds[0] = 801;
		full.EscortIds[1] = 802;

		EXPECT(!AIBase::Empty(full));
		uint32_t const d1 = AIBase::Digest(full);
		EXPECT(d1 != 0u);

		AIBlock::Writer writer;
		AIBase::Write(full, writer);

		AIBlock::Reader reader(writer.Bytes.data(), writer.Bytes.size());
		AIBase::Record loaded;
		EXPECT(AIBase::Read(loaded, reader));
		EXPECT(reader.At_End());
		EXPECT(AIBase::Digest(loaded) == d1);
		EXPECT(loaded.Watches.size() == 1 && loaded.Watches[0] == full.Watches[0]);
		EXPECT(loaded.EscortIds[0] == 801 && loaded.EscortIds[1] == 802 && loaded.EscortIds[2] == -1);

		// Changing any field changes the digest.
		loaded.PavedCells = 17;
		EXPECT(AIBase::Digest(loaded) != d1);

		// Truncated or wrong-version bytes fail cleanly to an empty record with digest 0.
		AIBlock::Reader truncated(writer.Bytes.data(), 12);
		EXPECT(!AIBase::Read(loaded, truncated));
		EXPECT(AIBase::Empty(loaded));
		EXPECT(AIBase::Digest(loaded) == 0u);
	}
}

int main(void)
{
	Test_Low_Power_Interrupt();
	Test_Engineer_Sell();
	Test_Yard_Rebuild_And_All_Out();
	Test_Harvesters_By_Distance();
	Test_Layout_And_Paving();
	Test_Field_Creep_And_Second_Base();
	Test_Memory_Serialization_And_Digest();
	Test_Silo_Need();

	std::printf("aibase: %d checks, %d failures\n", Checks, Failures);
	return(Failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE);
}
