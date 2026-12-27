/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstdlib>


/*
**	Pure, deterministic tunnel traffic-control helpers (zero RNG, zero global state).
**	Shared between TubeClass / A* / CellClass / UnitClass / InfantryClass and unit tests.
*/
namespace TunnelTraffic
{
	inline constexpr int SIBLING_MOUTH_RADIUS = 2;
	inline constexpr int YIELD_MOUTH_RADIUS = 1;
	inline constexpr int EXIT_APPROACH_STEPS = 2;

	inline constexpr float SAME_TUBE_OCCUPANT_PENALTY = 4.0f;
	inline constexpr float STALLED_EXIT_PENALTY = 12.0f;
	inline constexpr float COUNTERFLOW_OCCUPANT_PENALTY = 8.0f;
	inline constexpr float COUNTERFLOW_EXIT_PENALTY = 16.0f;
	inline constexpr float SURFACE_MOUTH_QUEUE_PENALTY = 5.0f;
	inline constexpr float HARVESTER_TRAFFIC_MULTIPLIER = 3.0f;
	inline constexpr float HARVESTER_STALLED_EXIT_SURCHARGE = 60.0f;

	struct TubeEndpoints
	{
		int EnterX = 0;
		int EnterY = 0;
		int ExitX = 0;
		int ExitY = 0;
	};


	inline int Chebyshev(int x1, int y1, int x2, int y2)
	{
		return(std::max(std::abs(x1 - x2), std::abs(y1 - y2)));
	}


	inline bool Has_Span(TubeEndpoints const & a)
	{
		return(a.EnterX != a.ExitX || a.EnterY != a.ExitY);
	}


	inline int Direction_Dot(TubeEndpoints const & a, TubeEndpoints const & b)
	{
		int const ax = a.ExitX - a.EnterX;
		int const ay = a.ExitY - a.EnterY;
		int const bx = b.ExitX - b.EnterX;
		int const by = b.ExitY - b.EnterY;
		return(ax * bx + ay * by);
	}


	/*
	**	Two tubes are parallel same-direction sibling lanes if their entrances and
	**	exits sit at the same tunnel mouths and they run in the same direction.
	*/
	inline bool Are_Sibling_Tubes(TubeEndpoints const & a, TubeEndpoints const & b)
	{
		return(Has_Span(a) && Has_Span(b)
			&& Chebyshev(a.EnterX, a.EnterY, b.EnterX, b.EnterY) <= SIBLING_MOUTH_RADIUS
			&& Chebyshev(a.ExitX, a.ExitY, b.ExitX, b.ExitY) <= SIBLING_MOUTH_RADIUS
			&& Direction_Dot(a, b) > 0);
	}


	/*
	**	Two tubes are counterflow lanes if each tube's entrance sits at the other's
	**	exit mouth and they travel in opposite directions.
	*/
	inline bool Are_Counterflow_Tubes(TubeEndpoints const & a, TubeEndpoints const & b)
	{
		return(Has_Span(a) && Has_Span(b)
			&& Chebyshev(a.EnterX, a.EnterY, b.ExitX, b.ExitY) <= SIBLING_MOUTH_RADIUS
			&& Chebyshev(a.ExitX, a.ExitY, b.EnterX, b.EnterY) <= SIBLING_MOUTH_RADIUS
			&& Direction_Dot(a, b) < 0);
	}


	/*
	**	Does this lane join the ground at both ends of its tunnel for the search for a way? A lane between two others
	**	does, and the first of a mouth of two. Before and after count the lanes on its sides, 2 for more than one. A
	**	lane with none on any side is a mouth of its own and joins as well.
	*/
	inline constexpr bool Is_Joining_Lane(int before, int after)
	{
		return((before > 0 && after > 0) || (before == 0 && after == 1));
	}


	/*
	**	A tunnel of one lane is taken by those who go one way at a time, for in the lane between the rocks nobody gets
	**	past anybody. Does this object stand against one that wants to go in at the near mouth? It does when it is on
	**	its way through from the far side, when it stands in the lane of the near mouth without going in itself, and
	**	when it stands in the lane of the far mouth and goes in there, or is about to look for its way.
	*/
	inline constexpr bool Is_Against(bool is_in_tube, bool is_at_near, bool is_at_far, bool is_going_in, bool is_looking)
	{
		return(is_in_tube || (is_at_near && !is_going_in) || (is_at_far && (is_going_in || is_looking)));
	}


	/*
	**	Exiting-beats-entering yield check:
	**	If an active underground unit in another tube is approaching or stalled at an exit
	**	adjacent to this entrance, entering traffic yields outside unless the entering unit is
	**	already sitting on that exact exit cell (in which case diving clears the exit cell
	**	immediately instead of deadlocking both units).
	*/
	inline bool Should_Yield_Entrance(
		int enter_x,
		int enter_y,
		bool unit_already_on_enter,
		int active_exit_x,
		int active_exit_y,
		bool same_tube,
		int remaining_steps)
	{
		if (same_tube || remaining_steps < 0 || remaining_steps > EXIT_APPROACH_STEPS) {
			return(false);
		}
		if (Chebyshev(enter_x, enter_y, active_exit_x, active_exit_y) > YIELD_MOUTH_RADIUS) {
			return(false);
		}
		if (unit_already_on_enter && active_exit_x == enter_x && active_exit_y == enter_y) {
			return(false);
		}
		return(true);
	}


	/*
	**	Deterministic A* traversal surcharge encouraging opposing streams and trailing
	**	vehicles to spread onto free parallel sibling lanes, and routing harvesters over
	**	surface/bridge alternatives when a tunnel mouth is queued or stalled.
	*/
	inline float Edge_Traffic_Penalty(
		int same_occupants,
		bool has_stalled_exit,
		int counterflow_occupants,
		bool counterflow_approaching_exit,
		int surface_queued = 0,
		bool is_harvester = false)
	{
		float penalty = 0.0f;
		if (same_occupants > 0) {
			penalty += static_cast<float>(same_occupants) * SAME_TUBE_OCCUPANT_PENALTY;
		}
		if (has_stalled_exit) {
			penalty += STALLED_EXIT_PENALTY;
		}
		if (counterflow_occupants > 0) {
			penalty += static_cast<float>(counterflow_occupants) * COUNTERFLOW_OCCUPANT_PENALTY;
		}
		if (counterflow_approaching_exit) {
			penalty += COUNTERFLOW_EXIT_PENALTY;
		}
		if (surface_queued > 0) {
			penalty += static_cast<float>(surface_queued) * SURFACE_MOUTH_QUEUE_PENALTY;
		}
		if (is_harvester) {
			penalty *= HARVESTER_TRAFFIC_MULTIPLIER;
			if (has_stalled_exit) {
				penalty += HARVESTER_STALLED_EXIT_SURCHARGE;
			}
		}
		return(penalty);
	}


	/*
	**	Deterministic, RNG-free perpendicular-first yield direction fan around the mover's
	**	heading [0..7] so yielded blockers clear the corridor instead of backing up into it.
	*/
	inline int Pick_Lateral_Yield_Dir(int mover_dir8, int attempt)
	{
		static int const offsets[8] = {2, -2, 3, -3, 1, -1, 4, 0};
		int const clamped = std::clamp(attempt, 0, 7);
		int const base = ((mover_dir8 % 8) + 8) % 8;
		int const raw = (base + offsets[clamped]) % 8;
		return(raw < 0 ? raw + 8 : raw);
	}


	/*
	**	Deterministic, RNG-free direction fan around a preferred facing [0..7]
	**	so tunnel scatter orders never diverge or desync across clients.
	*/
	inline int Next_Tunnel_Scatter_Dir(int attempt_index, int preferred_facing)
	{
		static int const offsets[8] = {0, 1, -1, 2, -2, 3, -3, 4};
		int const clamped = std::clamp(attempt_index, 0, 7);
		int const raw = (preferred_facing + offsets[clamped]) % 8;
		return(raw < 0 ? raw + 8 : raw);
	}


	/*
	**	Tunnel walk animation advances only while moving along valid tunnel steps
	**	and pauses while stalled waiting for a blocked exit to clear.
	*/
	inline bool Should_Advance_Tunnel_Anim(bool finished, bool has_valid_step)
	{
		return(!finished && has_valid_step);
	}
}
