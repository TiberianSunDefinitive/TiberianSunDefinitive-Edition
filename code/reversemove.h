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
**	The arithmetic of the reverse move order (ordermode.h, FootClass::ReverseCell), kept free of
**	engine types so that it can be tested alone.
**
**	Facings are DirType's 16 bit binary angles: 0 is north, the value rises clockwise and 0x8000
**	is the opposite direction. A unit that reverses holds its hull at the direction of travel
**	plus half a turn, so the same flip turns a travel direction into the hull's facing and the
**	hull's facing back into the direction of travel.
*/
namespace ReverseMove
{
	constexpr int HALF_TURN = 0x8000;
	constexpr int FULL_TURN = 0x10000;


	// The facing on the far side of the circle, as a 16 bit binary angle.
	constexpr int Flip(int facing)
	{
		return(static_cast<short>(facing + HALF_TURN));
	}


	// The same flip for the eight path facings (FacingType, 0 north to 7 north-west).
	constexpr int Flip8(int facing)
	{
		return((facing + 4) & 7);
	}


	/*
	**	The half-width of a fire arc in binary angle units, from degrees either side of the gun.
	**	The result stays below half a turn so that a target straight behind is always outside.
	*/
	constexpr int Arc_From_Degrees(double degrees)
	{
		if (!(degrees > 0.0)) {
			return(0);
		}
		double const units = degrees * FULL_TURN / 360.0 + 0.5;
		return(units >= HALF_TURN - 1 ? HALF_TURN - 1 : static_cast<int>(units));
	}


	// The aim tolerance of a fixed gun that reverses or fires from its route: the wider of its own and the arc.
	constexpr int Fixed_Gun_Arc(int aim, int arc)
	{
		int const own = aim < 0 ? -aim : aim;
		return(arc > own ? arc : own);
	}


	// Is the target direction within arc of the gun's direction, either side? Matches UnitClass::Can_Fire.
	constexpr bool In_Arc(int gun, int target, int arc)
	{
		int const diff = static_cast<short>(target - gun);
		return((diff < 0 ? -diff : diff) <= arc);
	}


	// Clamps a target facing into [hull - arc, hull + arc] for a fixed gun with a gimbaled forward cone.
	constexpr int Clamp_To_Arc(int hull, int target, int arc)
	{
		int const diff = static_cast<short>(target - hull);
		int const clamped = diff < -arc ? -arc : (diff > arc ? arc : diff);
		return(static_cast<unsigned short>(hull + clamped));
	}


	/*
	**	The frame of a walk cycle of frames frames after step steps; a negative step counts back
	**	round the cycle. A reversing walker counts its steps down (FootClass::AI), which plays the
	**	cycle backwards from the frame it shows; reverse gives the mirrored frame instead.
	*/
	constexpr int Walk_Frame(int step, int frames, bool reverse = false)
	{
		if (frames <= 0) {
			return(0);
		}
		int frame = step % frames;
		if (frame < 0) {
			frame += frames;
		}
		return(reverse ? frames - 1 - frame : frame);
	}


	// Does walk beat beat advance the cycle of a unit moving at speed times its usual pace (0 to 1)?
	constexpr bool Walk_Beat_Steps(int beat, double speed)
	{
		return(static_cast<int>(beat * speed) != static_cast<int>((beat - 1) * speed));
	}
}
