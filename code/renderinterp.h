/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"


class ObjectClass;


/*
 * Render-only smoothing of mobile objects between simulation ticks. After every tick the
 * positions and facings of units, infantry and aircraft are recorded; a frame drawn before
 * the next tick shows them part of the way from the previous tick's state to this one's.
 *
 * Nothing here is saved, checksummed or read by the simulation. Hit testing, selection and
 * every game rule keep using the simulation's own coordinates.
 */
namespace RenderInterp
{
	/*
	 * Records the moment the tick that is about to run started. The interpolation fraction
	 * is measured from it, so it carries on smoothly from the previous tick's last frame.
	 */
	void Mark_Tick_Start(void);

	/*
	 * Records the state of every mobile object after the tick has run. The tick length is in
	 * milliseconds; zero or less means ticks are not paced, so frames show the tick as is.
	 */
	void Capture(int frame, double tick_ms);

	/*
	 * Fetches how far the frame being drawn lies between the last two ticks, from 0 to 1.
	 * It is 1 in the classic visual mode, while a frame checksum is being taken, while a
	 * dialog holds the game and whenever the simulation is not advancing.
	 */
	float Alpha(void);

	/*
	 * Seconds of real time for looping render effects. It stands still while no simulation
	 * tick has been captured for half a second (pause, dialogs) and a stall adds at most
	 * a quarter second. Render use only.
	 */
	double Wall_Seconds(void);

	/*
	 * Fetches the interpolated center coordinate of an object, and optionally its 16 bit
	 * body and turret facings. Returns false when the object is not tracked.
	 */
	bool Lerp(ObjectClass const * object, Coord & coord, unsigned short * body = nullptr, unsigned short * turret = nullptr);

	/*
	 * How far the interpolated position of a tracked host lies from its simulation position, in leptons.
	 * An animation attached to the host is moved by the same amount so it keeps pace with it. Returns
	 * false, leaving the shift zero, when the host is not tracked or Smooth animation is off.
	 */
	bool Host_Shift(ObjectClass const * host, int & dx, int & dy, int & dz);

	/*
	 * Forgets every recorded object. Called when a scenario is cleared and after a load.
	 */
	void Clear(void);

	/*
	 * The pixel shift applied by Tactical::Coord_To_Pixel to everything drawn for the object
	 * being rendered. The tactical draw loop sets it per object and puts it back to zero.
	 */
	extern Point2D DrawOffset;
}
