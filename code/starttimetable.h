/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The timetable of a delivered match start (startdelivery.h): which unit leaves its transport in which seat, and on
 * which frame. Pure: whole numbers only, nothing here reads game state, so every side and machine gets the same answer.
 */
namespace StartTimetable
{
	struct Timing
	{
		int TouchDown = 200;	// Frames from the start of the match until every transport is down.
		int HatchOpen = 20;		// From touch down until the first seat leaves.
		int SeatGap = 10;		// Between one seat and the next.
		int Settle = 20;		// From the last seat until the transports leave and orders may open.
		int GatherLimit = 240;	// How much longer orders wait, at most, for units still driving to their places.
	};

	// The frame a seat leaves its transport, counted from the start of the match.
	constexpr int Seat_Frame(Timing const & timing, int seat)
	{
		return(timing.TouchDown + timing.HatchOpen + seat * timing.SeatGap);
	}

	// The frame the transports leave and orders may open: the fullest transport of the match sets it.
	constexpr int Release_Frame(Timing const & timing, int most_seats)
	{
		return(most_seats > 0 ? Seat_Frame(timing, most_seats - 1) + timing.Settle : timing.TouchDown);
	}

	// Do orders open on this frame? Once everybody stands in its place, for all players at once; units that cannot get to
	// their places hold the match up no longer than the limit, when they are set on them.
	constexpr bool Opens(Timing const & timing, int now, int release, bool everybody_in_place)
	{
		return(now >= release && (everybody_in_place || now >= release + timing.GatherLimit));
	}

	enum ClassType
	{
		CLASS_BASE,			// A unit that deploys into a construction yard.
		CLASS_VEHICLE,
		CLASS_INFANTRY
	};

	struct Passenger
	{
		int Class;
		int Cost;
		int Type;			// Place in the type list.
		int Made;			// Order it was made in, the last tie-break.
	};

	// Does a leave before b? Base units, vehicles, infantry; the dearest first in each.
	constexpr bool Leaves_Before(Passenger const & a, Passenger const & b)
	{
		if (a.Class != b.Class) return(a.Class < b.Class);
		if (a.Cost != b.Cost) return(a.Cost > b.Cost);
		if (a.Type != b.Type) return(a.Type < b.Type);
		return(a.Made < b.Made);
	}

	// The exit tried at the given attempt (0-7) by a seat, as eighths of a turn from the hatch: straight out first, then
	// either side of it in turn. Seats alternate sides, so a slow unit does not stand in the next one's way.
	constexpr int Exit_Turn(int seat, int attempt)
	{
		int const step = ((seat % 3) + attempt) % 8;
		int const out = (step + 1) / 2;
		return((step & 1) ? out : (8 - out) % 8);
	}
}
