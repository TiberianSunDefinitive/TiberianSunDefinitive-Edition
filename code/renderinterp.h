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
#include "infantryframes.h"


class InfantryClass;
class ObjectClass;


/*
 * Render-only smoothing of mobile objects between simulation ticks. After every tick the
 * positions and facings of units, aircraft and gliding infantry (InfantryFrames::GLIDE_RULE)
 * are recorded; a frame drawn before the next tick shows them part of the way from the
 * previous tick's state to this one's.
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
	 * Picks, once per drawn frame, the moment of the simulation the frame shows (FrameSmooth::PresentClock).
	 * Called at the start of GScreenClass::Render; everything drawn in that frame then agrees on it.
	 */
	void Begin_Frame(void);

	/*
	 * How many ticks before the latest one the frame being drawn shows, 0 and up. It is below 1 while frames
	 * come faster than ticks; at fast game speeds with frames slower than a tick it is held back up to a few
	 * ticks so each frame moves the picture on by the same amount. It is 0 in the classic visual mode, while a
	 * frame checksum is being taken, while a dialog holds the game and when ticks are not paced.
	 */
	double Behind(void);

	/*
	 * Fetches how far the frame being drawn lies between the last two ticks, from 0 to 1: 1 - Behind(),
	 * held at 0 while the picture is more than a tick behind. Lerp and the soft fades use Behind() itself.
	 */
	float Alpha(void);

	/*
	 * Seconds of real time for looping render effects. It stands still while no simulation
	 * tick has been captured for half a second (pause, dialogs) and a stall adds at most
	 * a quarter second. Render use only.
	 */
	double Wall_Seconds(void);

	/*
	 * Game seconds for world effects (GameClock): ticks at the normal 15 a second, carried smoothly between ticks
	 * by the presentation clock, so effects follow GameSpeed and stop while the game is paused or held by a
	 * dialog. Never runs backwards; set once per drawn frame by Begin_Frame. Render use only.
	 */
	double Game_Seconds(void);

	/*
	 * Fetches the interpolated center coordinate of an object, and optionally its 16 bit
	 * body and turret facings. Returns false when the object is not tracked.
	 */
	bool Lerp(ObjectClass const * object, Coord & coord, unsigned short * body = nullptr, unsigned short * turret = nullptr);

	/*
	 * Fetches what a gliding soldier was doing at the moment Lerp places it: the recorded tick at or before
	 * that moment and the share of a tick (0 to under 1) since. Returns false when the soldier does not glide.
	 */
	bool Soldier_Pose(InfantryClass const & soldier, InfantryFrames::Moment & moment, float & share);

	/*
	 * The motion of a tracked object around the moment the frame shows, averaged over the last few
	 * ticks: its speed in leptons per tick and its body's heading change per tick in 16-bit units
	 * (positive clockwise). Returns false when the object is not tracked or has no recorded motion.
	 */
	bool Turn_Motion(ObjectClass const * object, double & speed, double & yaw16);

	/*
	 * How far the interpolated position of a tracked host lies from its simulation position, in leptons.
	 * An animation attached to the host is moved by the same amount so it keeps pace with it. Returns
	 * false, leaving the shift zero, when the host is not tracked or Smooth animation is off.
	 */
	bool Host_Shift(ObjectClass const * host, int & dx, int & dy, int & dz);

	/*
	 * Freezes and resumes the presentation clock across modal pauses (Escape menu, pausing
	 * cutscenes) so units, aircraft and shadows stay put on pause and resume without jumping.
	 */
	void Pause(void);
	void Resume(void);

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
