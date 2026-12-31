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
class UnitClass;

namespace DigPose { struct Pose; }
namespace GpuMeshPose { struct WalkMotion; }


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
	 * Game seconds that never pass faster than those on the wall (GameClock::Seen_Step), for machinery that runs by itself: at the fast game
	 * speeds a dish or a turbine would otherwise race. Render use only.
	 */
	double Seen_Seconds(void);

	/*
	 * Fetches the interpolated center coordinate of an object, and optionally its 16 bit
	 * body and turret facings. Returns false when the object is not tracked.
	 */
	bool Lerp(ObjectClass const * object, Coord & coord, unsigned short * body = nullptr, unsigned short * turret = nullptr);

	// How a machine that tunnels stands in the ground at that moment (digpose.h); one that is not tracked as its locomotor has it.
	DigPose::Pose Dig_Pose(UnitClass const & unit);

	/*
	 * Fetches the 16 bit elevation of an object's gun at the moment Lerp places the object. Returns false when
	 * the object is not tracked.
	 */
	bool Barrel_Pitch(ObjectClass const * object, unsigned short & pitch);

	/*
	 * Fetches what a gliding soldier was doing at the moment Lerp places it: the recorded tick at or before
	 * that moment and the share of a tick (0 to under 1) since. Returns false when the soldier does not glide.
	 */
	bool Soldier_Pose(InfantryClass const & soldier, InfantryFrames::Moment & moment, float & share);

	// What a gliding soldier does in the tick after the one of Soldier_Pose, which the frame is on its way to.
	struct SoldierStride
	{
		DoType Next = DO_NOTHING;
		float Walked = 0.0f;	// How often he has gone through the walk and the crawl by the moment shown, since he set off.
		float Crawled = 0.0f;
		bool Moves = false;		// The frame has him between two places.
	};
	bool Soldier_Stride(InfantryClass const & soldier, SoldierStride & stride);

	// Milliseconds of real time a tick takes at present. Render use only.
	double Tick_Ms(void);

	/*
	 * The motion of a tracked object around the moment the frame shows, averaged over the last few
	 * ticks: its speed in leptons per tick and its body's heading change per tick in 16-bit units
	 * (positive clockwise). Returns false when the object is not tracked or has no recorded motion.
	 */
	bool Turn_Motion(ObjectClass const * object, double & speed, double & yaw16);

	/*
	 * How a unit moves around the moment the frame shows, for the feet of a walking machine (walkfeet.h): the most it goes and turns in a
	 * tick, what its latest tick did, how long a tick takes and whether the simulation has it moving or turning now. Returns false,
	 * with only the last of these filled in, when the unit is not tracked or has no recorded motion.
	 */
	bool Stride_Motion(ObjectClass const * object, GpuMeshPose::WalkMotion & motion);

	/*
	 * Moves a place on a vehicle to where it is drawn, as of the last tick captured: a little along its way over the cells (evenway.h), and
	 * beside its place while it rolls round instead of turning on the spot (driveturn.h) or flies its own way in a dogfight (airmotion.h). In
	 * those two cases its heading and its turret's are turned too, and it returns true. Drawing only.
	 */
	bool Rolled_Aside(ObjectClass const * object, Coord & place, unsigned short & heading, unsigned short * turret = nullptr);

	// How far from its place that is, leptons: zero for whatever is drawn at its place, and for null.
	Coord Aside_Of(ObjectClass const * object);

	/*
	 * How whatever flies leans at the moment Lerp places it (airmotion.h): nose down and right side down, radians, and the pixels it has
	 * sunk in its bobbing. False, with nothing changed, for one that is not tracked or does not fly. Drawing only.
	 */
	bool Flight_Pose(ObjectClass const * object, float & pitch, float & roll, float & bob);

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
	void Pause_At_Tick(void);
	void Resume(void);

	/*
	 * Forgets every recorded object. Called when a scenario is cleared and after a load.
	 */
	void Clear(void);

	/*
	 * Forgets one object, which is drawn at its own coordinate until the next tick records it. For one that
	 * was set down somewhere else between two ticks (liveplay.h).
	 */
	void Forget(ObjectClass const * object);

	/*
	 * The pixel shift applied by Tactical::Coord_To_Pixel to everything drawn for the object
	 * being rendered. The tactical draw loop sets it per object and puts it back to zero.
	 * DrawZAdjust holds the matching depth-key compensation for vertical draw shifts (such as
	 * interpolated Z motion and SoftTerrain height offsets) so per-pixel depth and shadows stay
	 * locked to the rendered surface; always zero outside rendering.
	 */
	extern Point2D DrawOffset;
	extern int DrawZAdjust;

	/*
	 * What the whole-pixel draw point of the mover being rendered leaves out of its place, in view pixels. The
	 * 3D models add it: in the zoomed view a pixel is up to four on screen, and a body that moves by whole ones
	 * jumps between limbs and wheels that move smoothly. Zero at 1x, and for all but units, infantry and aircraft.
	 */
	extern float DrawRestX;
	extern float DrawRestY;

	// Is the view one that shows parts of a pixel?
	bool Shows_Rest(void);

	// How far a place lies from the pixel it is drawn at, with the part of a pixel its draw point was lifted short of. Zero at 1x.
	void Draw_Rest(Coord const & drawn, float lift, float & x, float & y);

	// Sets it from the place the object is drawn at and the part of a pixel its draw point was lifted short of; null clears it.
	void Set_Draw_Rest(Coord const * drawn, float lift = 0.0f);

	// Sinks the mover being rendered by a part of a pixel more. Nothing at 1x.
	void Sink_Draw_Rest(float pixels);

	// The object's PositionCoord as the picture has it (Lerp): between its ticks, and beside its true place where it is drawn there.
	Coord Drawn_Place(ObjectClass const & object);

	/*
	 * The point of the picture a place on the ground is seen at while the object above it is being drawn, with the part of a pixel it
	 * leaves out: DrawOffset holds the object's height, which has no part in where its shadow lies.
	 */
	Point2D Pixel_Under(ObjectClass const & object, Coord const & ground, float & rest_x, float & rest_y);
}
