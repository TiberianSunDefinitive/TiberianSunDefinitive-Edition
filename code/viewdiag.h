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
//                          (Tundra, Taiga, Temperate, Desert, Mutated, PacificNW, Tokyo or Auto), pinned atmosphere event
//                          (a name with underscores for spaces, None for the dusting only, Keep; a trailing ! also starts a sky flash on the shot), level 0..100,
//                          hour 0..23, atmosphere mode 0..3 and moon phase 0 new .. 4 full .. 7 (lunar.h) (-1 keeps each). Bench only.
//   ScrollPath=yes         moves the view along a fixed back-and-forth path every game frame, to
//                          exercise scrolling (the camera is not simulation state)
//   ScrollSpeed=n          pixels per frame along the path, 1 to 64 (default 6)
//   ScrollFrom=n           the frame the path begins with (default 2)
//   HoldDetail=yes         World supersampling = Auto keeps its step, however busy the machine is
//   EffectsOff1=frame:n    from this frame on EffectsOff is n (up to EffectsOff16, in the order of their frames), for pictures with and without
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
	VIEWDIAG_OFF_GROWTH = 16,			// The growth on the ground round Tiberium (groundgrowth.h).
	VIEWDIAG_OFF_PUFFS = 1048576,		// The gas from the mouths of Tiberium growth and from ground vents (gasfx.h).
	VIEWDIAG_OFF_GROWTH_LIGHT = 2097152,	// The light changed growth, breaking algae water and bogs give at night (growthlight.h).
	VIEWDIAG_OFF_GLOW = 32,				// The light glowing ground keeps at night (groundglow.h).
	VIEWDIAG_OFF_NIGHT_LAMPS = 64,		// Terrain lamps as lights of the night (terrainlight.h): they light their cells at every hour, as elsewhere.
	VIEWDIAG_OFF_MOONLIGHT = 128,		// The moonlight on dark tones and the shorter reach of Tiberium's light (atmosphere.h MoonLift, TiberiumLess).
	VIEWDIAG_OFF_DAY_LIFT = 256,		// The light and contrast of a theatre's own art by day (daylift.h).
	VIEWDIAG_OFF_BEACHES = 512,			// Sand and stones running on under the tiles of a shore and the pieces lying on a beach (latblend.h BeachSearch).
	VIEWDIAG_OFF_STORM_SPLIT = 1024,	// The lit and shaded tones of a theatre's own ion storm (stormlight.h SplitLook): it dyes the picture, as elsewhere.
	VIEWDIAG_OFF_SPAN_SHELTER = 2048,	// The shade under elevated bridges where the sun reaches (sunshadow.h Deck_Shelter).
	VIEWDIAG_OFF_PICTURE_DEPTH = 4096,	// The smooth depth of raised pictures drawn finer than their depth (ground_sheets.sh Sheet_Picture_Depth).
	VIEWDIAG_OFF_PICTURE_MOTION = 8192,	// What moves in the tiles' pictures: falls, creeks, liquid Tiberium, roots, mouths, foam (motionmap.h).
	VIEWDIAG_OFF_SURF = 16384,			// The surf of wide water and the algae that keep to its banks (watersurf.h): the bank's small lapping lines, as elsewhere.
	VIEWDIAG_OFF_PLANTS = 32768,		// The low plants strewn over the ground (groundplants.h).
	VIEWDIAG_OFF_GAS = 65536,			// The poison gas over swamp and hollows (gasground.h).
	VIEWDIAG_OFF_STILL_WATER = 131072,	// The sky, the mirror and the rings of rain on still water in the tiles' own pictures (gputerrain.h STILL_SKY).
	VIEWDIAG_OFF_SHEET_RELIEF = 262144,	// The relief of the ground sheets under lamps (hdterrain.h SheetLook RELIEF).
	VIEWDIAG_OFF_MOUNTAIN_RISE = 524288,	// The height of the mountains' rock for the sun, the lamps and the contact shade (rockrise.h).
	VIEWDIAG_OFF_COLOR_LUT = 4194304,		// The 3D colour grading LUT of a theatre (colorlut.h).
};

// [Benchmark] EffectsOff: the VIEWDIAG_OFF_ values in force, 0 in play.
int Viewdiag_Effects_Off(void);

// [Benchmark] GasHaste=n (1 to 20): the mouths of Tiberium growth let off gas n times as often (gasfx.h), for pictures of it. 1 in play.
int Viewdiag_Gas_Haste(void);

// [Benchmark] GasLog=yes: the log tells whom the ground vents hurt (gasvents.cpp) and how much the gas costs to draw (gasfx.cpp).
bool Viewdiag_Gas_Log(void);

// [Benchmark] DrawEvery=n (1 to 4): draw one tick in n, as a paced draw that falls behind does. 1 in play.
int Viewdiag_Draw_Every(void);

// [Benchmark] IonStrength=n (percent, 25 to 250, default 100): scales the ion storm's colour, darkness and aurora together. 1 in play.
float Viewdiag_Ion_Strength(void);

// [Benchmark] MutatedLook=n (0 to 2): the Mutated light's variant (mutatedlook.h Variant). 2 (light shafts, the owner's choice) in play; 0 and 1 for comparison.
int Viewdiag_Mutated_Look(void);

// [Benchmark] GodRays= and GodRaysGain= are still read but change nothing: the weather of the Pacific Northwest
// alone decides on god rays (Atmosphere::Sunbreak_Rays), and a run that sets either logs so.
int Viewdiag_God_Rays(void);
float Viewdiag_God_Rays_Gain(void);

// [Benchmark] SlotReserve=no runs the sprite pass without its colour table reservation, to compare before and after.
bool Viewdiag_Slot_Reserve(void);

// [Benchmark] HudWeatherCycle=N: from frame N the HUD head's weather readout steps through every weather word, 8 frames
// each (HUD stills only, hud.cpp); 0 when not set.
int Viewdiag_Hud_Weather_Cycle(void);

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
// [Benchmark] GarrisonOwner=yes: with GarrisonShow, each structure is shown as held by its own owner instead of the player.
bool Viewdiag_Garrison_Owner(void);
// [Benchmark] AirTrace=yes: every frame writes one "[AIRTRACE]" line per dropship (mission, height, speed, destination). A hidden bench aid.
bool Viewdiag_Air_Trace(void);
// [Benchmark] AirClearOff=yes: aircraft are drawn as before airclear.h (no lift, no depth clamp), for a before/after pair.
bool Viewdiag_Air_Clear_Off(void);
// [Benchmark] LampsOff=yes: the structure lamp pass throws nothing (the baseline of a lamp wash comparison; every other light stays).
bool Viewdiag_Lamps_Off(void);
// [Benchmark] AnimGroundShare=f: the share of their ground light the animations listed in StructureGroundLightShares keep,
//   in place of the listed share (-1 when unset). A hidden bench aid for comparison pictures: presentation only.
float Viewdiag_Anim_Ground_Share(void);
// [Benchmark] EdgeDebug=n: the terrain pass shows how the map edge is built (fs_gputerrain.sc u_edgeFade.y): 1 tints the tiles of
//   cells outside the playable map magenta, 3 paints playable tiles white and the rest black,
//   4 leaves the sun shadow block out, 5 the ambient darkening, 6 reads a tile's own height as zero for the sun shadow as before the top
//   band fix, 7 lets the camera zoom place the view as release 26.11.27 did (a scroll during a zoom is put back, the shown part is not kept
//   in the camera box), 9 draws the sun shadow lift on tiles outside the map as release 26.11.21 did. A hidden bench aid: presentation only.
int Viewdiag_Edge_Debug(void);
bool Viewdiag_Hold_Detail(void);

// Bench only: has the script of wheel steps (ZoomPlay) asked for the end of the run?
bool Viewdiag_Play_Over(void);
// [Benchmark] ContactDebug=n: the terrain pass paints the contact darkening's inputs (gputerrain.cpp Contact_Update_Field, on
//   even with the option off): 1 the ground reference's height (a band a level, cliff faces at their own height, tinted), 2 what
//   casts (structure bodies red, walls yellow, cliff top edges cyan) over the field in blue, 3 the field alone, 4 the G-buffer
//   normal. A hidden bench aid: presentation only.
int Viewdiag_Contact_Debug(void);
// [Benchmark] SoftTerrain=n: -1 follow [Video] SoftTerrain (default), 0 force off for parity/compare, >= 1 force soft
//   terrain mesh on. Presentation only.
int Viewdiag_Soft_Terrain(void);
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
//   Aircraft names joined by '+' make DriveCount of each, a row two cells apart per name, each flown the same offset from DriveX,DriveY.
// [Benchmark] TxTest=frame:movie[:ms]: at that frame the movie is queued as a transmission (as a map trigger queues one), the bench run is
//   paused by it as solo play is, TXTEST_PLAY.BMP is taken ms (default 2500) into it, Escape is pressed, TXTEST_END.BMP is taken if the
//   REPLAY / RESUME screen comes up and Enter is pressed there; TXTEST_AFTER.BMP is the first frame after. "[TXTEST]" lines log the window and
//   how the loop ended. Keys go in through the keyboard queue. Bench only.
bool Viewdiag_Tx_Test(void);
void Viewdiag_Tx_Dressed(int width, int height, int picture_w, int picture_h, int zoom, bool title, bool hint);
void Viewdiag_Tx_Pass(bool ended);
void Viewdiag_Tx_Done(bool ended);
// [Benchmark] GroundShift=frame:x:y:radius:levels: at that frame every shrouded cell within radius of x,y (x below 0: the local house's base)
//   that lies within two cells of explored ground is raised by levels (bench only, changes that run's simulation); the light occluders then
//   log "[OCCLUDER]" lines for ground rows whose heights reached the GPU.
bool Viewdiag_Occluder_Log(void);
// [Benchmark] WakeDemo=frame:every:x:y: from that frame, every that many frames, a wake animation (Rules Wake=) on up to 8 open water cells
//   near the first open water found from x,y (x below 0: the local house's base), away from any unit. ShotViews entry 903:0 centres on them.
//   CfxBudget=n: the shader effects take no more than n quads a frame (GpuCfx_Can_Record), to reach the past-the-budget fallbacks
//   without a large battle. RicochetDemo=frame:every[:anim]: from that frame, every that many frames, a small-arms hit animation (PIFF by
//   default) at the centre of each Jumpjet<n> soldier, a raised hit as a bullet on it makes; a fourth field of 1 draws every ricochet's smoke
//   puff opaque red, so a capture shows where its depth lets it draw; fields 5 and 6 (x:y) also put each hit on the deck of the bridge cell
//   nearest x,y (ShotViews entry 904:0 centres on it). Bench only; WakeDemo and RicochetDemo change that run's simulation.
bool Viewdiag_Ricochet_Mark(void);
