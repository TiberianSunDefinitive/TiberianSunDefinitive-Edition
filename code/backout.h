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

#include <algorithm>
#include <cmath>

/*
 * How a vehicle on tracks or wheels sets off when its route begins behind it (DriveLocomotionClass::Choose_Course). With room beside it
 * it comes round in a curve and drives off forwards, unless a single cell is done clearly sooner in reverse (backtime.h). Boxed in it backs: a
 * short way all the way, a longer one until it can swing its tail into the first free cell beside it, and forwards from there. To turn on the
 * spot is its last resort.
 *
 * The swing stands in the route itself, as the step into that cell and the opposite step out of it. No route of the pathfinder's doubles
 * back on itself, so nothing else has to be kept or saved, and whoever else reads the route sees where the vehicle goes.
 *
 * Pure route arithmetic without engine types, so that it can be tested alone. Headings are DirType's 16 bit angles, steps are the eight
 * directions of FacingType, and a route ends at the first entry that is no direction.
 */
namespace BackOut
{

inline constexpr int BEHIND = 0x5800;			// A route that begins this far off the hull, 124 degrees, begins behind it.
inline constexpr int SHORT_WAY = 3;				// So many steps it may back all the way,
inline constexpr int LONG_WAY = 8;				// and so many at the most.
inline constexpr int SMOOTH = 2;				// Bends up to a right angle, two eighths of a circle, are driven as a curve.
inline constexpr double STOPS_WITHIN = 96.0;	// Leptons in which it comes to a stand from full speed to change gear.

// What a cell is to a vehicle that would use it.
enum class Ground : unsigned char
{
	FREE,
	BUSY,	// Something on the move is in it, or has booked it.
	SHUT
};

enum class Course : unsigned char
{
	AHEAD,	// The route does not begin behind it.
	ROUND,	// It has the room to come round.
	BACK,	// It backs the next step.
	WAIT,	// It waits for the only cell it could swing into.
	ABOUT	// It turns on the spot.
};


constexpr bool Is_Step(FacingType step)
{
	return(step >= FACING_FIRST && step < FACING_COUNT);
}


constexpr FacingType Opposite(FacingType step)
{
	return(static_cast<FacingType>((step + FACING_180) % FACING_COUNT));
}


// The bend from one direction to another, in eighths of a circle: 0 to 4.
constexpr int Bend(FacingType from, FacingType to)
{
	int const turn = (to - from + FACING_COUNT) % FACING_COUNT;
	return(turn > FACING_180 ? FACING_COUNT - turn : turn);
}


// How far a step leads off a heading, 0 to 0x8000.
constexpr int Off(int heading16, FacingType step)
{
	int const off = static_cast<short>(static_cast<unsigned short>(step * 0x2000 - heading16));
	return(off < 0 ? -off : off);
}


constexpr int Length(FacingType const * path, int capacity)
{
	int length = 0;
	while (length < capacity && Is_Step(path[length])) {
		length++;
	}
	return(length);
}


constexpr bool Is_Smooth(FacingType const * path, int steps, int bend)
{
	for (int i = 1; i < steps; i++) {
		if (Bend(path[i - 1], path[i]) > bend) {
			return(false);
		}
	}
	return(true);
}


// Where in a route the step stands that swings the tail aside, or -1.
constexpr int Swing_At(FacingType const * path, int length)
{
	for (int i = 0; i + 1 < length; i++) {
		if (path[i + 1] == Opposite(path[i])) {
			return(i);
		}
	}
	return(-1);
}


// What no longer fits into the array is planned again when the vehicle gets there.
constexpr void Put_Swing_In(FacingType * path, int capacity, int at, FacingType side)
{
	for (int i = capacity - 1; i >= at + 2; i--) {
		path[i] = path[i - 2];
	}
	path[at] = side;
	path[at + 1] = Opposite(side);
}


constexpr void Take_Swing_Out(FacingType * path, int capacity, int at)
{
	for (int i = at; i < capacity; i++) {
		path[i] = (i + 2 < capacity) ? path[i + 2] : FACING_NONE;
	}
}


// It backs in the direction last and its route goes on with path: does it back the next step too, or come to a stand first?
constexpr bool Backs_On(FacingType last, FacingType const * path, int capacity)
{
	int const length = Length(path, capacity);
	if (length == 0 || Bend(last, path[0]) > SMOOTH) {
		return(false);
	}
	int const swing = Swing_At(path, length);
	if (swing >= 0) {
		return(Is_Smooth(path, swing + 1, SMOOTH));
	}
	return(length <= LONG_WAY && length < capacity && path[length] == FACING_NONE && Is_Smooth(path, length, SMOOTH));
}


// Is that all of its way, from a hull that points to ahead, and short enough to back it?
constexpr bool Is_Short_Way_Back(int heading16, FacingType const * path, int capacity)
{
	int const length = Length(path, capacity);
	return(length > 0 && length <= SHORT_WAY && length < capacity && path[length] == FACING_NONE && Off(heading16, path[0]) >= BEHIND
		&& Is_Smooth(path, length, 1));
}


/*
 * Has a vehicle that points to ahead the room for its curve (driveturn.h), to go on in the direction step? open(side) tells whether the next
 * cell on that side is free for it. The curve is as good as whole within the cell it stands in and the one beside it: what is in front of a
 * hull that stands straight on the cells does not matter, and one that stands slanting to them cuts the corner of the cell in between. On
 * wheels (sweeps) that one comes round farther ahead and on half a turn cuts the corner behind its side as well.
 * It takes the shorter way round, half a turn to either side. The longer way it never goes, but comes about where it stands: that is asked
 * for only in the open.
 */
template<class Open>
constexpr bool Has_Room_On(FacingType ahead, bool right, bool sweeps, Open && open)
{
	auto const at = [&](int turn) { return(open(static_cast<FacingType>((ahead + (right ? turn : FACING_COUNT - turn)) % FACING_COUNT))); };
	return(at(2) && ((ahead & 1) == 0 || (at(1) && (!sweeps || at(3)))));
}


template<class Open>
constexpr bool Has_Room(int heading16, FacingType step, bool wheels, Open && open)
{
	FacingType const ahead = static_cast<FacingType>((((heading16 & 0xFFFF) + 0x1000) >> 13) & 7);
	int const turn = static_cast<short>(static_cast<unsigned short>(step * 0x2000 - heading16));
	bool const half = (turn == -0x8000);
	if ((turn < 0 && Has_Room_On(ahead, false, wheels && half, open)) || ((turn > 0 || half) && Has_Room_On(ahead, true, wheels && half, open))) {
		return(true);
	}
	bool const far_side = (turn < 0);
	return(!half && open(ahead) && open(static_cast<FacingType>((ahead + (far_side ? 1 : FACING_COUNT - 1)) % FACING_COUNT)) && Has_Room_On(ahead, far_side, false, open));
}


// The share of full speed from which it still comes to a stand in so many leptons.
inline double Stopping_Speed(double leptons)
{
	return(std::sqrt(std::clamp(leptons / STOPS_WITHIN, 0.0, 1.0)));
}


// The cell it is about to swing into has to be free now. What is on the move farther along its way will have moved on.
constexpr bool Is_Open(Ground ground, int along)
{
	return(ground == Ground::FREE || (ground == Ground::BUSY && along > 1));
}


/*
 * Chooses how it sets off, and puts a swing into its route or takes out one that no longer holds. may_arrive: the route leads to its goal,
 * where it may stand with its back first. farthest: no swing after more steps than that. look(along, side) tells what the cell on that side
 * of the one after so many steps is to it, room() whether it can come round where it stands; that may change the route if it can. sooner()
 * tells whether it is at its goal clearly sooner if it backs there than if it comes round; asked for a short way only.
 */
template<class Look, class Room, class Sooner>
Course Choose(int heading16, FacingType * path, int capacity, bool may_arrive, int farthest, Look && look, Room && room, Sooner && sooner)
{
	int length = Length(path, capacity);
	for (int swing = Swing_At(path, length); swing >= 0; swing = Swing_At(path, length)) {
		if (Off(heading16, path[0]) >= BEHIND && Is_Smooth(path, swing + 1, SMOOTH) && Is_Open(look(swing, path[swing]), swing)) {
			return(Course::BACK);
		}
		Take_Swing_Out(path, capacity, swing);
		length = Length(path, capacity);
	}
	if (length == 0 || Off(heading16, path[0]) < BEHIND) {
		return(Course::AHEAD);
	}
	bool const short_way = may_arrive && Is_Short_Way_Back(heading16, path, capacity);
	if (short_way && sooner()) {
		return(Course::BACK);
	}
	if (room()) {
		return(Course::ROUND);
	}
	if (short_way) {
		return(Course::BACK);
	}

	bool waits = false;
	for (int along = 1; along <= std::min(farthest, LONG_WAY) && along < length && Is_Smooth(path, along, SMOOTH); along++) {
		FacingType best = FACING_NONE;
		int least = 0;
		for (int i = FACING_FIRST; i < FACING_COUNT; i++) {
			FacingType const side = static_cast<FacingType>(i);
			int const backing = Bend(path[along - 1], side);
			int const leaving = Bend(Opposite(side), path[along]);
			if (backing > SMOOTH || leaving > SMOOTH) {
				continue;
			}
			// The least turning, and straight aside rather than past a corner.
			int const effort = 2 * (backing + leaving) + (i & 1);
			if (best != FACING_NONE && effort >= least) {
				continue;
			}
			Ground const ground = look(along, side);
			if (Is_Open(ground, along)) {
				best = side;
				least = effort;
			} else if (ground == Ground::BUSY) {
				waits = true;
			}
		}
		if (best != FACING_NONE) {
			Put_Swing_In(path, capacity, along, best);
			return(Course::BACK);
		}
	}

	if (may_arrive && length <= LONG_WAY && length < capacity && path[length] == FACING_NONE && Is_Smooth(path, length, SMOOTH)) {
		return(Course::BACK);
	}
	return(waits ? Course::WAIT : Course::ABOUT);
}

}
