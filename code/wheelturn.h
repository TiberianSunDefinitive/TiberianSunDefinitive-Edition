/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "facing.hh"
#include "move.hh"

#include <algorithm>
#include <cmath>
#include <cstdlib>


/*
**	Pure direction-math helpers for wheeled 3-point turn short tracks (Track7..10).
**	Isolated in a small header so unit tests can exercise angle wrapping and track
**	indices without pulling in the simulation globals.
*/
namespace WheeledTurn
{
	/*
	**	Minimum 16-bit binary-angle magnitude (22.5 degrees = 0x1000) before a stationary
	**	wheeled vehicle takes a 45- or 90-degree 3-point turn arc instead of fine-tuning
	**	its heading in place.
	*/
	inline constexpr int MIN_SHORT_TURN_ANGLE = 0x1000;
	inline constexpr int OCTANT_ANGLE = 0x2000;

	/*
	**	Converts a signed 16-bit binary angle difference into the clamped 8-way step
	**	count [-2, 2] needed for the next 45- or 90-degree short turn track.
	**	Returns 0 when the turn is smaller than 22.5 degrees (no short track needed).
	*/
	inline constexpr int Clamped_Short_Turn_Steps(int current_dir16, int desired_dir16)
	{
		short const raw_diff = static_cast<short>(desired_dir16 - current_dir16);
		int const diff = static_cast<int>(raw_diff);
		if (diff > -MIN_SHORT_TURN_ANGLE && diff < MIN_SHORT_TURN_ANGLE) {
			return(0);
		}
		if (diff == -32768) {
			return(2);
		}
		int const rounded = (diff >= 0) ? (diff + MIN_SHORT_TURN_ANGLE) : (diff - MIN_SHORT_TURN_ANGLE);
		return(std::clamp(rounded / OCTANT_ANGLE, -2, 2));
	}


	/*
	**	Rounds a 16-bit binary angle to its 8-way FacingType (matches DirType::As_Facing).
	*/
	inline constexpr FacingType Dir16_To_Facing8(int dir16)
	{
		unsigned int const u = static_cast<unsigned int>(static_cast<unsigned short>(dir16));
		return(static_cast<FacingType>((((u >> 12) + 1) >> 1) % FACING_COUNT));
	}


	/*
	**	Wraps an 8-way facing plus signed octant step into [0, FACING_COUNT - 1].
	*/
	inline constexpr FacingType Wrap_Facing_Step(FacingType face, int steps)
	{
		int const raw = (static_cast<int>(face) + steps) % FACING_COUNT;
		return(static_cast<FacingType>(raw < 0 ? raw + FACING_COUNT : raw));
	}


	/*
	**	Returns the intermediate target facing for a stationary wheeled vehicle's next
	**	3-point turn track, or FACING_NONE if the angular delta is below 22.5 degrees.
	*/
	inline constexpr FacingType Next_Short_Track_Facing(int current_dir16, int desired_dir16)
	{
		int const steps = Clamped_Short_Turn_Steps(current_dir16, desired_dir16);
		if (steps == 0) {
			return(FACING_NONE);
		}
		return(Wrap_Facing_Step(Dir16_To_Facing8(current_dir16), steps));
	}


	/*
	**	Computes the DriveLocomotionClass::TrackControl index (0..63) for turning from
	**	`from_face` to `to_face`. Assumes both facings are in [0, FACING_COUNT - 1].
	*/
	inline constexpr int Short_Track_Control_Index(FacingType from_face, FacingType to_face)
	{
		return(static_cast<int>(from_face) * FACING_COUNT + static_cast<int>(to_face));
	}


	/*-------------------------------------------------------------------------
	**	Car-like forward arc turning, track-jump continuity,
	**	and monotonic sub-step / ROT-rate alignment helpers.
	*/

	inline constexpr int TRACK1_STEP_COUNT = 23; // Track1[0..22] before {0,0} terminator
	inline constexpr int TRACK2_STEP_COUNT = 31; // Track2[0..30] before {0,0} terminator


	// Returns signed octant delta from `from` to `to` in [-3, +4] (+4 = 180 deg).
	inline constexpr int Signed_Octant_Diff(FacingType from, FacingType to)
	{
		int diff = (static_cast<int>(to) - static_cast<int>(from)) % FACING_COUNT;
		if (diff <= -4) {
			diff += FACING_COUNT;
		} else if (diff > 4) {
			diff -= FACING_COUNT;
		}
		return(diff);
	}


	// Shortest signed 16-bit binary-angle delta in [-32768, 32767].
	inline constexpr int Angle_Delta16(int from16, int to16)
	{
		return(static_cast<int>(static_cast<short>(static_cast<unsigned short>(to16 - from16))));
	}


	// Converts an 8-way facing into exact 16-bit binary angle [0, 65535].
	inline constexpr int Facing8_To_Dir16(FacingType face)
	{
		return((static_cast<int>(face) * OCTANT_ANGLE) & 0xFFFF);
	}


	// Converts an 8-bit Dir256 value into 16-bit binary angle [0, 65535].
	inline constexpr int Dir256_To_Dir16(int dir256)
	{
		return((dir256 & 0xFF) << 8);
	}


	// Smoothly interpolates between two 16-bit binary angles across north wrap.
	inline int Interpolate_Dir16(int from16, int to16, double t)
	{
		double const clamped = std::clamp(t, 0.0, 1.0);
		int const delta = Angle_Delta16(from16, to16);
		int const raw = (from16 & 0xFFFF) + static_cast<int>(std::lround(static_cast<double>(delta) * clamped));
		return(raw & 0xFFFF);
	}


	// Cell coordinate delta in X for an 8-way FacingType (0=N clockwise).
	inline constexpr int Facing_Offset_X(FacingType face)
	{
		int const kOffsets[FACING_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		int const idx = static_cast<int>(face);
		return((idx >= 0 && idx < FACING_COUNT) ? kOffsets[idx] : 0);
	}


	// Cell coordinate delta in Y for an 8-way FacingType (0=N clockwise).
	inline constexpr int Facing_Offset_Y(FacingType face)
	{
		int const kOffsets[FACING_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		int const idx = static_cast<int>(face);
		return((idx >= 0 && idx < FACING_COUNT) ? kOffsets[idx] : 0);
	}


	// Both completely clear (MOVE_OK) and shrouded / friendly-cloak (MOVE_CLOAK) cells are enterable.
	inline constexpr bool Is_Car_Arc_Cell_Enterable(MoveType mv)
	{
		return(mv <= MOVE_CLOAK);
	}


	// Computes the track-step blend horizon needed for a StartHeading16 -> target16 turn at the unit's ROT rate.
	inline double ROT_Turn_Blend_Steps(int angle_delta16, int rot_rate, int max_speed_leptons)
	{
		int const abs_delta = std::abs(angle_delta16);
		if (abs_delta == 0) {
			return(1.0);
		}
		int const rot16_per_tick = (std::max)(1, rot_rate) * 256;
		double const speed_per_tick = static_cast<double>((std::max)(7, max_speed_leptons));
		double const ticks_needed = static_cast<double>(abs_delta) / static_cast<double>(rot16_per_tick);
		return(std::clamp(ticks_needed * (speed_per_tick / 7.0), 6.0, 22.0));
	}


	// Eliminates the single-tick 2.8-deg heading wobble in Track4[31] (Dir256 66 -> 64).
	inline constexpr int Sanitize_Track_Raw_Facing(int tracknum, int track_index, int raw_dir256)
	{
		int const masked = raw_dir256 & 0xFF;
		if (tracknum == 4 && track_index == 31 && masked == 66) {
			return(64);
		}
		return(masked);
	}


	// Track6[0] duplicates the starting cell offset (-512, 256); skipping it prevents a zero-motion stall tick.
	inline constexpr bool Should_Skip_Track_Zero(int tracknum, int track_index, bool is_short)
	{
		return(!is_short && tracknum == 6 && track_index == 0);
	}


	// Monotonically interpolates sub-step coordinates between unmutated step anchors.
	inline void Substep_Coord_Lerp(int prev_x, int prev_y, int next_x, int next_y, double t, int & out_x, int & out_y)
	{
		double const clamped = std::clamp(t, 0.0, 1.0);
		out_x = prev_x + static_cast<int>(std::lround(static_cast<double>(next_x - prev_x) * clamped));
		out_y = prev_y + static_cast<int>(std::lround(static_cast<double>(next_y - prev_y) * clamped));
	}


	// Rejects discontinuous track jumps (such as onto or off Track4) that snap +-20 leptons sideways.
	inline bool Is_Continuous_Track_Jump(int dx, int dy, int from_dir256, int to_dir256)
	{
		double const two_pi_over_256 = (2.0 * 3.14159265358979323846) / 256.0;
		double const theta = static_cast<double>(from_dir256 & 0xFF) * two_pi_over_256;
		double const vx = std::sin(theta);
		double const vy = -std::cos(theta);
		double const forward = static_cast<double>(dx) * vx + static_cast<double>(dy) * vy;
		double const perp = std::abs(static_cast<double>(dx) * vy - static_cast<double>(dy) * vx);
		int const dist_sq = dx * dx + dy * dy;
		int const dir_delta = std::abs(Angle_Delta16(Dir256_To_Dir16(from_dir256), Dir256_To_Dir16(to_dir256)));
		return(dist_sq <= 16 * 16 && forward >= -1.0 && perp <= 2.5 && dir_delta <= 512);
	}


	// Defers a tight corner through an initial forward curve (`first_step` -> `second_step`) then replans.
	inline void Apply_Path_Deferral(FacingType * path, int capacity, FacingType first_step, FacingType second_step)
	{
		if (path == nullptr || capacity < 3) {
			return;
		}
		path[0] = first_step;
		path[1] = second_step;
		path[2] = FACING_NONE;
	}


	enum class CarTurnAction
	{
		NONE,
		FORWARD_ARC_1CELL,
		FORWARD_ARC_2CELL
	};


	struct CarTurnPlan
	{
		CarTurnAction Action = CarTurnAction::NONE;
		FacingType ArcStepFace = FACING_NONE;
		FacingType ArcExitFace = FACING_NONE;
	};


	/*
	**	Plans smooth forward car entry for gentle turns (abs_delta <= 2, i.e., <= 90 deg) when the
	**	lookahead cell(s) are enterable. Sharp turns (> 90 deg), reverse steps, or blocked lookaheads
	**	return NONE so the caller turns cleanly in place before entering the track.
	*/
	template <typename CanEnterFn>
	inline CarTurnPlan Plan_Car_Turn(
		int cur_x, int cur_y,
		FacingType cur_face,
		FacingType path0,
		int dest_x, int dest_y,
		bool is_reverse_order,
		CanEnterFn can_enter)
	{
		CarTurnPlan plan;
		if (is_reverse_order || cur_face < FACING_FIRST || cur_face >= FACING_COUNT || path0 < FACING_FIRST || path0 >= FACING_COUNT) {
			return(plan);
		}

		auto adj_x = [](int x, FacingType f) { return(x + Facing_Offset_X(f)); };
		auto adj_y = [](int y, FacingType f) { return(y + Facing_Offset_Y(f)); };

		int const abs_diff = std::abs(Signed_Octant_Diff(cur_face, path0));
		if (abs_diff > 2) {
			return(plan);
		}

		// 1. 0-deg or 45-deg gentle forward entry: roll directly onto the Path[0] step if clear.
		if (abs_diff <= 1) {
			int const sx = adj_x(cur_x, path0);
			int const sy = adj_y(cur_y, path0);
			if (can_enter(sx, sy, path0)) {
				plan.Action = CarTurnAction::FORWARD_ARC_1CELL;
				plan.ArcStepFace = path0;
				plan.ArcExitFace = path0;
			}
			return(plan);
		}

		// 2. 90-deg forward 2-cell car arc when destination is >= 2 cells away and both arc cells are clear.
		int const cheb = (std::max)(std::abs(dest_x - cur_x), std::abs(dest_y - cur_y));
		if (cheb >= 2) {
			int const c1x = adj_x(cur_x, cur_face);
			int const c1y = adj_y(cur_y, cur_face);
			int const c2x = adj_x(c1x, path0);
			int const c2y = adj_y(c1y, path0);
			if (can_enter(c1x, c1y, cur_face) && can_enter(c2x, c2y, path0)) {
				plan.Action = CarTurnAction::FORWARD_ARC_2CELL;
				plan.ArcStepFace = cur_face;
				plan.ArcExitFace = path0;
			}
		}
		return(plan);
	}


	/*-------------------------------------------------------------------------
	**	Car-mode travel speed parity with DriveLocomotionClass RawTracks.
	**	Track1 consumes 24*7 - 5 = 163 speed units per 256-lepton orthogonal cell
	**	(1.571 leptons/speed unit), and Track2 consumes 32*7 + 3 = 227 speed units
	**	per 362-lepton diagonal cell (1.595 leptons/speed unit). Scaling car-mode
	**	step advancement by 19/12 (1.583 leptons/speed unit) with exact remainder
	**	carry matches DriveLocomotionClass within < 1% on both straight and diagonal runs.
	*/
	inline constexpr int CAR_STEP_NUM = 19;
	inline constexpr int CAR_STEP_DEN = 12;
	inline constexpr int CAR_FULL_SPEED_RADIUS = 144;	// Turns at least this wide hold full speed.
	inline constexpr int CAR_CORNER_FLOOR_Q8 = 216;		// ~84% speed floor on tight bends.
	inline constexpr int CAR_STOP_DISTANCE = 48;		// Short final braking horizon into cell centre.
	inline constexpr int CAR_TURN_SPEED_Q8 = 208;		// Crisp three-point turn leg speed.
	inline constexpr int CAR_TURN_EASE_FLOOR_Q8 = 160;	// Gear-change ease floor on three-point turns.

	inline int Car_Step_Advance(int speed_units, int & remainder)
	{
		int const s = (std::max)(1, speed_units);
		int const num = s * CAR_STEP_NUM + remainder;
		remainder = num % CAR_STEP_DEN;
		return(num / CAR_STEP_DEN);
	}

	inline int Car_Max_Step_Leptons(int speed_units)
	{
		int const s = (std::max)(1, speed_units);
		return((std::max)(1, (s * CAR_STEP_NUM + CAR_STEP_DEN - 1) / CAR_STEP_DEN));
	}

	inline int Car_Three_Point_Turn_Step(int max_speed, int turn_distance, int leg_length)
	{
		int const scaled_max = (std::max)(1, ((std::max)(1, max_speed) * CAR_STEP_NUM + CAR_STEP_DEN / 2) / CAR_STEP_DEN);
		int const edge = (std::min)(turn_distance, leg_length - turn_distance);
		int const half_leg = (std::max)(1, leg_length / 2);
		int const ease_q8 = std::clamp(CAR_TURN_EASE_FLOOR_Q8 + (edge * (256 - CAR_TURN_EASE_FLOOR_Q8)) / half_leg,
			CAR_TURN_EASE_FLOOR_Q8, 256);
		return((std::max)(1, (scaled_max * CAR_TURN_SPEED_Q8 * ease_q8) >> 16));
	}

	// A forward U-turn must not swing out onto a cell that can trip a scenario trigger.
	inline constexpr bool UTurn_Side_Cell_Safe(bool has_tag, bool horizontal_line, bool vertical_line)
	{
		return(!has_tag && !horizontal_line && !vertical_line);
	}

	// Fire cell triggers mid-segment only when entering a cell that is neither the step origin nor head-to cell.
	inline constexpr bool Needs_Intermediate_Cell_Triggers(bool changed_cell, bool is_head_to_cell,
		bool is_origin_cell, bool already_fired)
	{
		return(changed_cell && !is_head_to_cell && !is_origin_cell && !already_fired);
	}
}
