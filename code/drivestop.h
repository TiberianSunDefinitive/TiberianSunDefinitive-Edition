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
**	How a Drive locomotor slows down when it is told to stop.
**
**	Stopping never moves the vehicle. It always finishes the track it is on and comes to rest at
**	the cell it was already heading to; only the speed it does that at changes. Setting the
**	position straight to the head-to cell made a vehicle given a stop or deploy order mid-move
**	skip up to a cell in one tick, and a cell more each time the order was repeated.
**
**	Stock slows to a crawl for the rest of the track. With InstantStraightTrackStop a straight
**	track is finished at the speed already held and the vehicle halts dead on the cell centre
**	(While_Moving zeroes the speed there), so it neither crawls nor skids past.
*/
namespace DriveStop
{
	inline bool Is_Straight_Track(int tracknum)
	{
		return(tracknum == 1 || tracknum == 2);
	}


	inline double Target_Speed(bool instant_straight_stop, int tracknum, double target_speed, double deaccel)
	{
		if (instant_straight_stop && Is_Straight_Track(tracknum)) {
			return(target_speed);
		}
		return(target_speed < deaccel ? target_speed : deaccel);
	}


	inline bool Should_Zero_Speed_On_Track_End(bool instant_straight_stop, int tracknum, bool arrived, bool dest_none)
	{
		return(instant_straight_stop && Is_Straight_Track(tracknum) && (arrived || dest_none));
	}


	// True when two 8-way headings are aligned within 45 degrees (convoy follow cone).
	inline bool Is_Same_Heading_Facing(int a, int b)
	{
		if (a < 0 || a >= 8 || b < 0 || b >= 8) {
			return(false);
		}
		int const diff = a > b ? a - b : b - a;
		return((diff <= 1) || (8 - diff <= 1));
	}
}
