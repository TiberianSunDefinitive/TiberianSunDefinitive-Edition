/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carpath.h"
#include "devoptions.h"
#include "ilocos.h"
#include "wheelspin.h"
#include "wheelturn.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>


DevOptionsType DevOptions;


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Guid_Equals(GUID const & a, GUID const & b)
{
	return(std::memcmp(&a, &b, sizeof(GUID)) == 0);
}

} // namespace


int main()
{
	// 1. CLSID_WheeledLocomotion matches standard RA2/TS GUID {4A58274B-9839-11D1-B709-00A024DDAFD1}.
	GUID const expected_wheel_clsid = {0x4A58274B, 0x9839, 0x11D1, {0xB7, 0x09, 0x00, 0xA0, 0x24, 0xDD, 0xAF, 0xD1}};
	Check(Guid_Equals(CLSID_WheeledLocomotion, expected_wheel_clsid), "CLSID_WheeledLocomotion matches expected COM GUID");
	Check(!Guid_Equals(CLSID_WheeledLocomotion, CLSID_DriveLocomotion)
		&& !Guid_Equals(CLSID_WheeledLocomotion, CLSID_HoverLocomotion),
		"CLSID_WheeledLocomotion is distinct from Drive and Hover CLSIDs");

	// 1b. The motorcycle locomotor has its own CLSID {4A58274C-...} and counts as a car-mode wheeled locomotor.
	GUID const expected_bike_clsid = {0x4A58274C, 0x9839, 0x11D1, {0xB7, 0x09, 0x00, 0xA0, 0x24, 0xDD, 0xAF, 0xD1}};
	Check(Guid_Equals(CLSID_MotorcycleLocomotion, expected_bike_clsid), "CLSID_MotorcycleLocomotion matches expected COM GUID");
	Check(Is_Wheeled_Locomotion(CLSID_WheeledLocomotion) && Is_Wheeled_Locomotion(CLSID_MotorcycleLocomotion)
		&& !Is_Wheeled_Locomotion(CLSID_DriveLocomotion) && !Is_Wheeled_Locomotion(CLSID_HoverLocomotion),
		"Is_Wheeled_Locomotion covers Wheeled and Motorcycle only");

	// 2. Small sub-octant heading deltas (< 22.5 deg) skip short-track arcs.
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, 0) == 0, "Zero delta produces 0 short-turn steps");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, 0x0800) == 0
		&& WheeledTurn::Clamped_Short_Turn_Steps(0, -0x0800) == 0,
		"Sub-22.5-degree delta skips short track");
	Check(WheeledTurn::Next_Short_Track_Facing(0, 0x0800) == FACING_NONE,
		"Next_Short_Track_Facing returns FACING_NONE below 22.5 degrees");

	// 3. 16-bit binary angles map to exact +/-1 (45 deg) and +/-2 (90 deg) octant steps.
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, 0x2000) == 1, "+45 deg delta yields +1 octant step");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, 0x4000) == 2, "+90 deg delta yields +2 octant steps");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, -0x2000) == -1, "-45 deg delta yields -1 octant step");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, -0x4000) == -2, "-90 deg delta yields -2 octant steps");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, 0x6000) == 2, "+135 deg delta clamps to +2 octant steps");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, -0x6000) == -2, "-135 deg delta clamps to -2 octant steps");
	Check(WheeledTurn::Clamped_Short_Turn_Steps(0, -32768) == 2, "180 deg turnaround picks deterministic +2 half-turn");

	// 4. Negative and positive wrap-around across North (0 <-> NW/W) stays in [0, 7] and [0, 63].
	Check(WheeledTurn::Next_Short_Track_Facing(0x0000, -0x2000) == FACING_NW, "0 -> -45 deg wraps cleanly to FACING_NW");
	Check(WheeledTurn::Next_Short_Track_Facing(0x0000, -0x4000) == FACING_W, "0 -> -90 deg wraps cleanly to FACING_W");
	Check(WheeledTurn::Next_Short_Track_Facing(-0x2000, 0x2000) == FACING_NE, "NW (-45) -> NE (+45) clamps +2 -> FACING_NE");
	Check(WheeledTurn::Next_Short_Track_Facing(-0x4000, 0x0000) == FACING_N, "W -> N (+90) arrives at FACING_N");

	// 5. Exhaustively check all 8 starting facings and +/-45, +/-90, +/-135, 180 turns produce valid TrackControl indices.
	bool all_valid = true;
	for (int f = 0; f < FACING_COUNT; f++) {
		int const cur16 = f * WheeledTurn::OCTANT_ANGLE;
		int const deltas[7] = {-0x6000, -0x4000, -0x2000, 0x2000, 0x4000, 0x6000, -32768};
		for (int d : deltas) {
			FacingType const next = WheeledTurn::Next_Short_Track_Facing(cur16, cur16 + d);
			if (next < FACING_FIRST || next >= FACING_COUNT || next == f) {
				all_valid = false;
			}
			int const idx = WheeledTurn::Short_Track_Control_Index(static_cast<FacingType>(f), next);
			if (idx < 0 || idx >= 64) {
				all_valid = false;
			}
			int const oct_diff = ((static_cast<int>(next) - f + 12) % 8) - 4;
			if (oct_diff < -2 || oct_diff > 2 || oct_diff == 0) {
				all_valid = false;
			}
		}
	}
	Check(all_valid, "All 8 facings x 7 turn angles map to valid [-2..2] TrackControl indices");

	// 6. Negative rolled distance (e.g. 3-point turn reverse leg) rolls wheels backward cleanly.
	Check(WheelSpin::Variant(10.0, 36.0, 8) == 0 && WheelSpin::Variant(-10.0, 36.0, 8) == 7,
		"Negative rolled distance wraps backward through wheel variants");

	// 7. DevOptionsType remains trivially copyable after removing the WheeledCarTurn demo toggle,
	//    and civilian (ROT=5) plus recon (ROT=8) car-turning blend horizons stay smooth and bounded.
	static_assert(std::is_trivially_copyable_v<DevOptionsType>);
	{
		DevOptionsType defaults;
		Check(defaults.Enabled == false, "DevOptionsType::Enabled defaults to false");
		double const bike_buggy_blend = WheeledTurn::ROT_Turn_Blend_Steps(0x2000, 8, 10);
		double const civ_blend = WheeledTurn::ROT_Turn_Blend_Steps(0x2000, 5, 8);
		double const truck_blend = WheeledTurn::ROT_Turn_Blend_Steps(0x2000, 5, 4);
		Check(bike_buggy_blend >= 6.0 && bike_buggy_blend <= 22.0,
			"Recon wheeled (ROT=8) 45 deg blend stays bounded within 1 cell");
		Check(truck_blend > bike_buggy_blend && civ_blend > truck_blend && civ_blend <= 22.0,
			"Civilian wheeled (ROT=5, Speed=4..8) bend horizons scale cleanly within [6, 22]");
	}

	// Simple BFS next-step grid simulator to verify multi-cell paths converge without within-cell turns or loops.
	auto greedy_step_dir = [](int x, int y, int dx, int dy, auto const & passable) -> FacingType {
		int const sx = (dx > x) ? 1 : (dx < x ? -1 : 0);
		int const sy = (dy > y) ? 1 : (dy < y ? -1 : 0);
		for (int f = 0; f < FACING_COUNT; f++) {
			FacingType const ft = static_cast<FacingType>(f);
			if (WheeledTurn::Facing_Offset_X(ft) == sx && WheeledTurn::Facing_Offset_Y(ft) == sy
				&& passable(x + sx, y + sy, ft)) {
				return(ft);
			}
		}
		int best_dist = 1000000;
		FacingType best = FACING_NONE;
		for (int f = 0; f < FACING_COUNT; f++) {
			FacingType const ft = static_cast<FacingType>(f);
			int const nx = x + WheeledTurn::Facing_Offset_X(ft);
			int const ny = y + WheeledTurn::Facing_Offset_Y(ft);
			if (!passable(nx, ny, ft)) continue;
			int const d = (dx - nx) * (dx - nx) + (dy - ny) * (dy - ny);
			if (d < best_dist) {
				best_dist = d;
				best = ft;
			}
		}
		return(best);
	};

	auto simulate_drive = [&](int start_x, int start_y, FacingType start_face, int dest_x, int dest_y, auto const & passable, int & cells_moved, int & kturns, int & pivots) -> bool {
		int x = start_x;
		int y = start_y;
		FacingType face = start_face;
		cells_moved = 0;
		kturns = 0;
		pivots = 0;
		for (int iter = 0; iter < 64; iter++) {
			if (x == dest_x && y == dest_y) {
				return(true);
			}
			FacingType const p0 = greedy_step_dir(x, y, dest_x, dest_y, passable);
			if (p0 == FACING_NONE) {
				return(false);
			}
			WheeledTurn::CarTurnPlan const plan = WheeledTurn::Plan_Car_Turn(x, y, face, p0, dest_x, dest_y, false, passable);
			if (plan.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_2CELL) {
				x += WheeledTurn::Facing_Offset_X(plan.ArcStepFace) + WheeledTurn::Facing_Offset_X(plan.ArcExitFace);
				y += WheeledTurn::Facing_Offset_Y(plan.ArcStepFace) + WheeledTurn::Facing_Offset_Y(plan.ArcExitFace);
				face = plan.ArcExitFace;
				cells_moved += 2;
			} else if (plan.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_1CELL) {
				x += WheeledTurn::Facing_Offset_X(plan.ArcStepFace);
				y += WheeledTurn::Facing_Offset_Y(plan.ArcStepFace);
				face = plan.ArcExitFace;
				cells_moved += 1;
			} else {
				// Sharp (> 90 deg) or blocked-arc turns rotate cleanly in place before advancing.
				face = p0;
				pivots++;
				(void)kturns;
			}
		}
		return(false);
	};

	auto open_grid = [](int x, int y, FacingType) {
		return(x >= 0 && x < 32 && y >= 0 && y < 32);
	};

	// 8. Shroud/cloak enterability helper accepts MOVE_OK and MOVE_CLOAK while rejecting blocked cells.
	{
		Check(WheeledTurn::Is_Car_Arc_Cell_Enterable(MOVE_OK),
			"Is_Car_Arc_Cell_Enterable accepts clear MOVE_OK cells");
		Check(WheeledTurn::Is_Car_Arc_Cell_Enterable(MOVE_CLOAK),
			"Is_Car_Arc_Cell_Enterable accepts shrouded/cloaked MOVE_CLOAK cells");
		Check(!WheeledTurn::Is_Car_Arc_Cell_Enterable(MOVE_MOVING_BLOCK)
			&& !WheeledTurn::Is_Car_Arc_Cell_Enterable(MOVE_NO),
			"Is_Car_Arc_Cell_Enterable rejects blocked and occupied cells");

		auto shroud_enter = [&](int x, int y, FacingType) {
			if (!open_grid(x, y, FACING_N)) return(false);
			MoveType const mv = (x >= 11 || y <= 9) ? MOVE_CLOAK : MOVE_OK;
			return(WheeledTurn::Is_Car_Arc_Cell_Enterable(mv));
		};
		WheeledTurn::CarTurnPlan const shroud_45 = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_NE, 12, 8, false, shroud_enter);
		Check(shroud_45.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_1CELL
			&& shroud_45.ArcStepFace == FACING_NE && shroud_45.ArcExitFace == FACING_NE,
			"Gentle 45-deg turn rolls smoothly into MOVE_CLOAK shrouded cells");

		WheeledTurn::CarTurnPlan const shroud_90 = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_E, 16, 10, false, shroud_enter);
		Check(shroud_90.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_2CELL
			&& shroud_90.ArcStepFace == FACING_N && shroud_90.ArcExitFace == FACING_E,
			"Smooth 90-deg car arc traverses MOVE_CLOAK shrouded cells without stalling");
	}

	// 9. Gentle <= 90-deg turns roll forward smoothly; > 90-deg and blocked lookaheads return NONE for clean pre-move rotation.
	{
		WheeledTurn::CarTurnPlan const p45 = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_NE, 14, 6, false, open_grid);
		Check(p45.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_1CELL
			&& p45.ArcStepFace == FACING_NE && p45.ArcExitFace == FACING_NE,
			"Gentle 45-deg forward turn chooses FORWARD_ARC_1CELL directly onto Path[0]");

		WheeledTurn::CarTurnPlan const p90 = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_E, 16, 10, false, open_grid);
		Check(p90.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_2CELL
			&& p90.ArcStepFace == FACING_N && p90.ArcExitFace == FACING_E,
			"Open 90-deg turn starts a 2-cell forward N->E car arc");

		int moved = 0, kturns = 0, pivots = 0;
		bool const reached90_lane = simulate_drive(11, 9, p90.ArcExitFace, 15, 9, open_grid, moved, kturns, pivots);
		Check(reached90_lane && moved == 4 && pivots == 0,
			"90-deg car turn exit at (11,9) drives cleanly to (15,9) with 0 in-place turns");

		WheeledTurn::CarTurnPlan const p135 = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_SE, 15, 15, false, open_grid);
		WheeledTurn::CarTurnPlan const p180 = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_S, 10, 16, false, open_grid);
		Check(p135.Action == WheeledTurn::CarTurnAction::NONE && p180.Action == WheeledTurn::CarTurnAction::NONE,
			"Sharp > 90-deg turns return NONE so pre-move rotation aligns hull before moving (no K-turn/crabbing)");

		bool const reached180 = simulate_drive(10, 10, FACING_N, 10, 16, open_grid, moved, kturns, pivots);
		Check(reached180 && pivots == 1 && moved == 6,
			"180-deg reversal aligns once cleanly in place then drives straight without K-turns");

		auto front_wall = [](int x, int y, FacingType) {
			return(x >= 0 && x < 32 && y >= 0 && y < 32 && !(x == 10 && y == 9));
		};
		WheeledTurn::CarTurnPlan const p_blocked = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_E, 15, 10, false, front_wall);
		Check(p_blocked.Action == WheeledTurn::CarTurnAction::NONE,
			"Blocked 90-deg forward arc returns NONE so unit aligns in place before driving East");

		WheeledTurn::CarTurnPlan const p_adj = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_E, 11, 10, false, open_grid);
		Check(p_adj.Action == WheeledTurn::CarTurnAction::NONE,
			"Adjacent 1-cell perpendicular step returns NONE to rotate cleanly without overshooting");

		WheeledTurn::CarTurnPlan const p_rev = WheeledTurn::Plan_Car_Turn(10, 10, FACING_N, FACING_E, 16, 10, true, open_grid);
		Check(p_rev.Action == WheeledTurn::CarTurnAction::NONE,
			"Reverse step returns NONE so pre-move reverse alignment is preserved");
	}

	// 10. ROT_Turn_Blend_Steps scales turn alignment horizon with ROT rate and Substep_Coord_Lerp stays monotonic.
	{
		double const fast_rot = WheeledTurn::ROT_Turn_Blend_Steps(0x2000, 10, 10);
		double const slow_rot = WheeledTurn::ROT_Turn_Blend_Steps(0x2000, 2, 7);
		Check(fast_rot >= 6.0 && slow_rot > fast_rot && slow_rot <= 22.0,
			"ROT_Turn_Blend_Steps scales smoothly with unit ROT rate without snapping or exceeding 1 cell");

		int last_y = 2560;
		bool mono_pos = true;
		for (int acc = 0; acc <= 7; acc++) {
			int ox = 0, oy = 0;
			WheeledTurn::Substep_Coord_Lerp(2560, 2560, 2560, 2549, acc / 7.0, ox, oy);
			if (oy > last_y || oy < 2549 || ox != 2560) {
				mono_pos = false;
			}
			last_y = oy;
		}
		Check(mono_pos && last_y == 2549, "Substep_Coord_Lerp advances monotonically from 0/7 to 7/7");

		int const wrap_mid = WheeledTurn::Interpolate_Dir16(0xF000, 0x1000, 0.5);
		Check(wrap_mid == 0x0000, "Interpolate_Dir16 takes shortest arc across 0/65536 North wrap");
	}

	// 11. Sanitize, Track6[0] skip, path deferral, and jump-continuity guards prevent track snaps.
	{
		Check(WheeledTurn::Sanitize_Track_Raw_Facing(4, 31, 66) == 64
			&& WheeledTurn::Sanitize_Track_Raw_Facing(4, 26, 60) == 60,
			"Sanitize_Track_Raw_Facing eliminates Track4[31] wobble without altering valid curve steps");
		Check(WheeledTurn::Should_Skip_Track_Zero(6, 0, false)
			&& !WheeledTurn::Should_Skip_Track_Zero(1, 0, false)
			&& !WheeledTurn::Should_Skip_Track_Zero(6, 0, true),
			"Should_Skip_Track_Zero skips only Track6[0] duplicate start offset");
		FacingType pbuf[8] = { FACING_E, FACING_E, FACING_NONE, FACING_NONE, FACING_NONE, FACING_NONE, FACING_NONE, FACING_NONE };
		WheeledTurn::Apply_Path_Deferral(pbuf, 8, FACING_N, FACING_E);
		Check(pbuf[0] == FACING_N && pbuf[1] == FACING_E && pbuf[2] == FACING_NONE,
			"Apply_Path_Deferral installs 2-cell corner deferral before replanning");

		Check(WheeledTurn::Is_Continuous_Track_Jump(0, 0, 32, 32), "Allows exact Track3/5 -> Track5/6 track jump");
		Check(WheeledTurn::Is_Continuous_Track_Jump(12, 0, 64, 64), "Allows collinear Track6 -> Track3 track jump");
		Check(!WheeledTurn::Is_Continuous_Track_Jump(20, 3, 0, 5), "Rejects snapping Track1 -> Track4 jump");
		Check(!WheeledTurn::Is_Continuous_Track_Jump(2, 20, 64, 69), "Rejects snapping Track6 -> Track4 jump");
		Check(!WheeledTurn::Is_Continuous_Track_Jump(-9, -20, 60, 64), "Rejects snapping Track4 -> Track3 jump");
	}

	// 12. Car-mode movement speed matches classic DriveLocomotionClass cadence on straight, diagonal, and turning paths.
	{
		// Classic DriveLocomotionClass Track1 (24 steps, cost 7, end refund +5 -> 163/cell)
		// and Track2 (32 steps, cost 7, end adjust -3 -> 227/cell).
		auto sim_drive_exact_ticks = [](int cells, int cost_per_cell, int speed) -> int {
			int const total_cost = cells * cost_per_cell;
			return((total_cost + speed - 1) / speed);
		};
		auto sim_car_straight_ticks = [](int cells, int seg_len, int speed) -> int {
			int accum = 0;
			int rem = 0;
			int ticks = 0;
			for (int c = 0; c < cells; c++) {
				int dist = accum;
				accum = 0;
				while (dist < seg_len) {
					ticks++;
					int const step = WheeledTurn::Car_Step_Advance(speed, rem);
					dist += step;
				}
				accum = (std::min)(dist - seg_len, WheeledTurn::Car_Max_Step_Leptons(speed));
			}
			return(ticks);
		};

		for (int const speed : { 10, 15, 20, 25, 30 }) {
			int const drive_ortho = sim_drive_exact_ticks(10, 163, speed);
			int const car_ortho = sim_car_straight_ticks(10, CarPath::CELL, speed);
			int const drive_diag = sim_drive_exact_ticks(10, 227, speed);
			int const car_diag = sim_car_straight_ticks(10, CarPath::Length(CarPath::CELL, CarPath::CELL), speed);
			int const ortho_tol = (std::max)(2, drive_ortho / 40);
			int const diag_tol = (std::max)(2, drive_diag / 40);
			Check(std::abs(car_ortho - drive_ortho) <= ortho_tol,
				"Car-mode orthogonal straight speed matches DriveLocomotionClass within 2.5%");
			Check(std::abs(car_diag - drive_diag) <= diag_tol,
				"Car-mode diagonal straight speed matches DriveLocomotionClass within 2.5%");
		}

		// Cornering floor stays brisk (>= 80% speed) and 3-point turns complete crisply.
		Check(WheeledTurn::CAR_CORNER_FLOOR_Q8 >= 208 && WheeledTurn::CAR_CORNER_FLOOR_Q8 <= 232,
			"Car-mode corner speed floor stays brisk (~81-91% full speed)");
		CarPath::Vec2 const cell_centre{ 5 * CarPath::CELL + CarPath::HALF_CELL, 5 * CarPath::CELL + CarPath::HALF_CELL };
		CarPath::ThreePointTurn const turn = CarPath::Plan_Fitted_Three_Point_Turn(cell_centre, 0, 0x8000);
		int turn_ticks = 0;
		for (int leg_i = 0; leg_i < turn.Count; leg_i++) {
			int d = 0;
			while (d < turn.Leg[leg_i].Length && turn_ticks < 200) {
				d += WheeledTurn::Car_Three_Point_Turn_Step(25, d, turn.Leg[leg_i].Length);
				turn_ticks++;
			}
		}
		Check(turn.Count == 3 && turn_ticks > 0 && turn_ticks <= 22,
			"180-degree car three-point turn completes crisply (<= 22 ticks at Speed=10)");

		// 90-degree corner segment traverses briskly at near-full DriveLocomotionClass speed.
		CarPath::Vec2 const prev_c{ 5 * CarPath::CELL + CarPath::HALF_CELL, 6 * CarPath::CELL + CarPath::HALF_CELL };
		CarPath::Vec2 const next_c{ 6 * CarPath::CELL + CarPath::HALF_CELL, 5 * CarPath::CELL + CarPath::HALF_CELL };
		int const arrive16 = CarPath::Arrival_Heading(prev_c, cell_centre, true, next_c);
		CarPath::Segment const bend = CarPath::Plan_Segment(prev_c, 0, cell_centre, arrive16, false);
		int bend_rem = 0;
		int bend_dist = 0;
		int bend_ticks = 0;
		while (bend_dist < bend.Length && bend_ticks < 100) {
			int const rad = CarPath::Radius_At(bend, bend_dist);
			int const frac_q8 = std::clamp<int>(
				static_cast<int>(CarPath::Isqrt(std::int64_t((std::max)(0, rad)) * 65536 / WheeledTurn::CAR_FULL_SPEED_RADIUS)),
				WheeledTurn::CAR_CORNER_FLOOR_Q8, 256);
			int const eff_speed = (std::max)(1, (25 * frac_q8) >> 8);
			bend_dist += WheeledTurn::Car_Step_Advance(eff_speed, bend_rem);
			bend_ticks++;
		}
		Check(bend_ticks > 0 && bend_ticks <= 10,
			"90-degree car turn segment completes briskly (<= 10 ticks at Speed=10)");
	}

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
