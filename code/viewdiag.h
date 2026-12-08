/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class INIClass;
class ObjectClass;

// Unattended view diagnosis for benchmark launches (SPAWN.INI [Benchmark]). A shot list moves
// the view, saves the presented frame as an image and logs, for every object in the scenario,
// whether the frame's draw passes reached it. Presentation only: nothing here touches the
// simulation, and without [Benchmark] ShotFrames every call does nothing.
//
//   ShotFrames=60,120      game frames that take a shot
//   ShotViews=cx:cy,...    optional view centre cell for each shot, in the same order
//   ShotDir=path           folder for VIEWDIAG_<n>.BMP (default: the game folder)
//   ShotWx<n>=Env:Kind:Level:Hour:Mode[:Moon]   weather look for shot n, forced 150 frames before it: environment
//                          (Tundra, Taiga, Temperate, Desert, Mutated or Auto), pinned atmosphere event
//                          (a name with underscores for spaces, None for the dusting only, Keep; a trailing ! also starts a sky flash on the shot), level 0..100,
//                          hour 0..23, Weather option 0..3 and moon phase 0 new .. 4 full .. 7 (lunar.h) (-1 keeps each). Bench only.
//   ScrollPath=yes         moves the view along a fixed back-and-forth path every game frame, to
//                          exercise scrolling (the camera is not simulation state)
//   ScrollSpeed=n          pixels per frame along the path, 1 to 64 (default 6)
//   EffectsOff=n           sum of the VIEWDIAG_OFF_ values below: draws the picture without those effects, to
//                          tell in a capture which effect a shape belongs to

void Viewdiag_Configure(INIClass const & ini);

// Called once per game frame after the simulation; arms the shot for the frame it names.
void Viewdiag_Tick(void);

enum : int {
	VIEWDIAG_OFF_SLIME = 1,				// Visceroid slime trails.
	VIEWDIAG_OFF_CRACKLE = 2,			// Ion storm crackles on vehicles, aircraft and structures.
	VIEWDIAG_OFF_AURORA = 4,			// The ion storm's aurora light.
	VIEWDIAG_OFF_TIBERIUM_GLOW = 8,		// Tiberium's haze, patch lights and flora glow.
};

// [Benchmark] EffectsOff: the VIEWDIAG_OFF_ values in force, 0 in play.
int Viewdiag_Effects_Off(void);

// [Benchmark] DrawEvery=n (1 to 4): draw one tick in n, as a paced draw that falls behind does. 1 in play.
int Viewdiag_Draw_Every(void);

// [Benchmark] IonStrength=n (percent, 25 to 250, default 100): scales the ion storm's colour, darkness and aurora together. 1 in play.
float Viewdiag_Ion_Strength(void);

// [Benchmark] MutatedLook=n (0 to 2): the Mutated light's variant (mutatedlook.h Variant). 2 (light shafts, the owner's choice) in play; 0 and 1 for comparison.
int Viewdiag_Mutated_Look(void);

// [Benchmark] GodRays=0|1|2|3: optional override (-1 follows Options.GodRays); 0 off, 1 Method A (air light), 2 Method B (beam sheets), 3 A+B.
int Viewdiag_God_Rays(void);
// [Benchmark] GodRaysGain=f (default 1.0): optional multiplier for A/B visual tuning.
float Viewdiag_God_Rays_Gain(void);

// [Benchmark] SlotReserve=no runs the sprite pass without its colour table reservation, to compare before and after.
bool Viewdiag_Slot_Reserve(void);

// Does this launch take shots (or skip movies in an unattended benchmark)? It then skips the briefing and its movies.
bool Viewdiag_Active(void);

// [Benchmark] SkipMovies=yes skips briefing and mid-mission full-screen VQA cutscenes during unattended benchmark runs.
bool Viewdiag_Skip_Movies(void);

// Is the frame being drawn one that is logged?
bool Viewdiag_Logging(void);

// Called when a render pass has finished drawing the logged frame.
void Viewdiag_Frame_Drawn(void);

// A draw pass reached (or turned away) an object while a frame is logged. what names the pass and the test.
void Viewdiag_Event(ObjectClass const * object, char const * what, int value = 0);

// Sprite records made so far, for the difference a render call leaves; 0 when no frame is logged.
int Viewdiag_Records(void);

// Logs the records a render call made since before (only for the object type named by [Benchmark] ShotType).
void Viewdiag_Describe(ObjectClass const * object, char const * pass, int before);

// [Benchmark] ShotFull=yes: the images are the backbuffer at full size (the engine halves them by default).
// [Benchmark] Zoom=n: the camera zoomed in n times at frame 3 (1 to 4).
// [Benchmark] ShotLag=n: frames between arming a shot and taking it (1 to 6, default 6); 1 for a fixed view, so shots can be 2 frames apart.
// [Benchmark] LampDebug=yes: while a frame is logged, the structure lamp pass writes one "[LAMPDBG]" line for every
//   lamp site it considers (kind, place, strength, what became of it) and for every structure and animation it
//   skips; LampMarks=yes also draws a coloured marker at every site (green: flare and light submitted, yellow:
//   flare only, red: dropped). A hidden bench aid: presentation only.
// Bench only: true once the in-game menu that [Benchmark] PauseAt opened has stood for PauseHold passes of its loop; the menu then closes as if resumed.
bool Viewdiag_Menu_Done(void);
bool Viewdiag_Lamp_Debug(void);
bool Viewdiag_Lamp_Marks(void);
// [Benchmark] GarrisonShow=yes: every garrisonable civilian structure is drawn with the held look (sandbags, barricades, flag,
//   roof colour) and every tech structure with its flag and roof colour, as held by the player, and frame 10 writes the
//   "[GARRISONLOOK]" lines of Garrison_Look_Dump. A hidden bench aid: presentation only.
bool Viewdiag_Garrison_Show(void);
// [Benchmark] LampsOff=yes: the structure lamp pass throws nothing (the baseline of a lamp wash comparison; every other light stays).
bool Viewdiag_Lamps_Off(void);
// [Benchmark] EdgeDebug=n: the terrain pass shows how the map edge is built (fs_gputerrain.sc u_edgeFade.y): 1 tints the tiles of
//   cells outside the playable map magenta, 3 paints playable tiles white and the rest black,
//   4 leaves the sun shadow block out, 5 the ambient darkening, 6 reads a tile's own height as zero for the sun shadow as before the top
//   band fix, 7 lets the camera zoom place the view as release 26.11.27 did (a scroll during a zoom is put back, the shown part is not kept
//   in the camera box), 9 draws the sun shadow lift on tiles outside the map as release 26.11.21 did. A hidden bench aid: presentation only.
int Viewdiag_Edge_Debug(void);
// [Benchmark] ReflectDebug=1: the world view shows the reflection source mask (fs_waterfx.sc kind 4): how a mirror reads each pixel;
//   2: each pixel's lift over the ground plane, coded three bits a channel (fs_waterfx.sc kind 6); 3: the reflections show what each
//   mirroring pixel took (fs_waterfx.sc kind 7: a hit, a deck's side face or underside, a bridge head's road). A hidden bench aid:
//   presentation only.
int Viewdiag_Reflect_Debug(void);
// [Benchmark] EdgeOverscroll=n: the view may run n pixels past every scroll limit, so a shot can show what lies beyond the map edge
//   with the sidebar out of the way. Bench only: 0 (the default) leaves the limits as they are.
int Viewdiag_Edge_Overscroll(void);
// Bench only ([Benchmark] SpotDebug): bit 1 leaves the shadow trace out of a light tower's pool, bit 2 projects its cone from the lamp itself.
int Viewdiag_Spot_Debug(void);
// Bench only ([Benchmark] LightTune=a,b,...): the run's value for a look constant under test, else the constant.
float Viewdiag_Light_Tune(int index, float fallback);
// [Benchmark] ShotViews entry 900:n puts the camera on a scroll limit (1 left, 2 right, 3 top, 4 bottom, 5 to 8 the corners).
// [Benchmark] ShotViews entry 901:n steps the camera zoom by n - 8 notches about the view's centre and scrolls east 16 pixels a frame for
//   120 frames; every drawn frame logs a "[ZOOMTEST]" line with the zoom and the top left of the shown part (Viewdiag_Zoom_Placed).
void Viewdiag_Zoom_Placed(float zoom, double left, double top, bool gesture);
// [Benchmark] DriveFrame=n with DriveType, DriveFromX/Y, DriveCount and DriveX/Y: at that frame DriveCount units of DriveType are made for the
//   local house near DriveFrom and ordered to DriveX,DriveY (bench only, changes that run's simulation), so shroud is revealed by a unit moving.
