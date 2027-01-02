/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/OPTIONS.H 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : OPTIONS.H                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : June 8, 1994                                                 *
 *                                                                                             *
 *                  Last Update : June 8, 1994   [JLB]                                         *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "aa3d.h"
#include "evaregistry.h"
#include "keyboard.h"

#include "diff.hh"

#include <set>
#include <string>

class OptionsClass {
	public:
		enum {
			MAX_SCROLL_SETTING=7,
			MAX_SPEED_SETTING=7,
			MAX_DETAIL_SETTING=3,
			MAX_DIFFICULTY_SETTING=DIFF_COUNT
		};

		OptionsClass(void);

		void One_Time(void);

		void Fixup_Palette(void) const;
		void Set_Shuffle(bool on);
		void Set_Repeat(bool on);
		void Set_Repeat_Mode(int mode);
		void Set_Score_Fade(bool on);
		bool Is_Theme_Enabled(char const * name) const;
		void Set_Theme_Enabled(char const * name, bool on);
		void Set_Score_Volume(float volume, bool feedback);
		void Set_Sound_Volume(float volume, bool feedback);
		void Set_Voice_Volume(float volume, bool feedback);
		int Normalize_Delay(int delay) const;
		int Normalize_Volume(int volume) const;
		int Get_Scroll_Method(void) const;

		bool Hotkey_Dialog(void);

		/*
		**	File I/O routines
		*/
		void Load_Settings(void);
		void Save_Settings(void);

		void Set(void);

		/*
		**	This is actually the delay between game frames expressed as 1/60 of
		**	a second. The default value is 4 (1/15 second).
		*/
		int GameSpeed;

		/*
		 * This is the campaign difficulty the player has picked, expressed as the slider
		 * position (0 - 4). It sets both the scenario's difficulty and the computer's when a
		 * single player game starts; multiplay takes its difficulty from the session options.
		 */
		int Difficulty;

		/*
		 * These control how the tactical map scrolls. The method (0 - 2) selects what holding
		 * the right mouse button does: 0 scrolls the map alone, while 1 and 2 also drag the
		 * mouse pointer along so that the map appears to move under it (2 reverses the sense).
		 */
		int ScrollMethod;
		int ScrollRate;					// Distance to scroll.
		bool AutoScroll;				// Does map autoscroll?
		bool DisableEdgeScrolling;		// [Options] DisableEdgeScrolling; mouse at the screen edge does not scroll.

		/*
		 * Camera zoom for players under the Definitive rules (observerzoom.h), [Options] CameraZoom.
		 * CameraZoomStart, [Options] CameraZoomStart, picks the zoom each match starts at: 0 automatic
		 * (1.5x on a frame at least 2160 pixels high, else 1x), then 1x, 1.25x, 1.5x, 2x. Local input
		 * and display settings; never in saves or multiplayer sync.
		 */
		bool CameraZoom;
		int CameraZoomStart;

		/*
		 * This is which mouse button gives orders on the battlefield ([Options] ClickScheme).
		 * 0 is the classic scheme: the left button selects and orders, the right button cancels
		 * and deselects. 1 is the modern scheme: the left button only selects (a click on open
		 * ground deselects), the right button gives the selection its order and still cancels a
		 * placement or targeting mode. Read at every click, so a change takes effect at once.
		 */
		enum {
			CLICK_SCHEME_CLASSIC = 0,
			CLICK_SCHEME_MODERN = 1
		};
		int ClickScheme;

		/*
		 * If damaged vehicles and aircraft are to show a small health bar without being
		 * selected, then this flag will be true ([Options] DamagedHealthBars). Render-only.
		 */
		bool DamagedHealthBars;

		/*
		 * If the health bars, pips, marks and labels over units and structures are drawn as HD
		 * indicators in the look of the HD pointers, then this flag will be true ([Options]
		 * HdUnitIndicators). Off draws the stock art. Render-only.
		 */
		bool HdUnitIndicators;

		/*
		 * How a selected unit, soldier or aircraft is marked while HdUnitIndicators is on ([Options]
		 * UnitIndicatorStyle): 0 = Classic, 1 = Ring, 2 = Arrow, 3 = Outline. Render-only.
		 */
		int UnitIndicatorStyle;

		/*
		 * If a campaign mission gives each factory building its own build queue, then this flag will
		 * be true ([Options] CampaignBuildQueues). Skirmish and network games take the lobby rule.
		 */
		bool CampaignBuildQueues;

		/*
		 * If a won Firestorm mission leads to the mission selection map, then this flag will be true
		 * ([Options] FirestormMissionMap, default yes). Off goes straight to the next mission.
		 */
		bool FirestormMissionMap;

		/*
		 * Draw the key chips on the v2 HUD (build tabs, grid cards, command bar, selection
		 * commands, superweapon cards) ([Options] ShowKeyHints, default no). Render-only;
		 * tooltips carry the keys either way.
		 */
		bool ShowKeyHints;

		/*
		 * A finished any-slot upgrade (Power Turbine, Upgrade Center plug) is placed on its
		 * building without a placement click, and its cameo greys when no building has room
		 * ([Options] AutoAssignUpgrades, default yes). Local: it only decides whether this client
		 * sends the PLACE event itself.
		 */
		bool AutoAssignUpgrades;

		/*
		 * Whether skirmish computers remember seen player habits across single-player skirmishes
		 * ([Options] RememberHabits, default yes). Read once at skirmish start and once at match end;
		 * never read during simulation or in network, campaign, replay, or observer matches.
		 */
		bool RememberHabits;

		/*
		 * Whether computer commanders send occasional text-only taunts and callouts during
		 * skirmish matches ([Options] AIChatter, default yes). Presentation-only; zero VO audio.
		 */
		bool AIChatter;

		/*
		 * The cheats a skirmish or campaign match starts with, as CheatType bits ([Cheats] in
		 * SUN.INI, all off by default). The simulation never reads this: a new match takes it up
		 * once, at its start, through the CHEATS event (cheats.h); a loaded save keeps its own.
		 */
		int CheatFlags;

		/*
		 * This is how much detail the renderer is allowed to draw (0 - 2). Animations, particle
		 * systems and translucency carry a detail level of their own and are skipped when it
		 * exceeds this one, so a lower setting buys frame rate at the cost of eye candy.
		 */
		int DetailLevel;

		/*
		 * If the sidebar is to be drawn down the right hand edge of the screen, then this flag
		 * will be true. Tiberian Sun offers no way to move it, so it is always true.
		 */
		bool IsSidebarOnRight;

		/*
		 * If each sidebar cameo is to be captioned with the name of what it builds, then this
		 * flag will be true.
		 */
		bool SidebarCameoText;

		/*
		 * If selected objects are to draw a line to their target, then this flag will be true.
		 */
		bool ActionLines;

		/*
		 * If units with TargetLaser=yes draw their brief firing targeting laser line, then this
		 * flag will be true. Local presentation only; never in saves or multiplayer sync.
		 */
		bool TargetLasers;

		/*
		 * A drag box leaves harvesters out when it also holds another unit.
		 */
		bool BoxSelectSkipsHarvesters;

		// Presentation option controlling tactical super-weapon recharge timers.
		bool ShowSuperTimers;

		/*
		 * A drag box leaves types with FilterFromBandBoxSelection=yes out of a mixed selection.
		 */
		bool FilterBandBoxSelection;

		/*
		 * Holding the order button on open ground shows where a selected group will go (moveprev.h).
		 * Local input and presentation only; never in saves or multiplayer sync.
		 */
		bool MovePreview;

		// The game holds the keyboard while it is in front (keyhold.h).
		bool HoldKeyboard;

		/*
		 * If tooltips are to pop up over the user interface, then this flag will be true.
		 */
		bool ToolTips;
		EvaRegistry::SubtitleMode SubtitleMode;

		/*
		 * The palette index drawn behind each glyph of the in-game message list, or zero for
		 * none. The CnCNet client writes 12, black, for its chat background option.
		 */
		int TextBackgroundColor;

		/*
		 * Frames between automatic saves of a game started from the menu, or zero for none.
		 * A launch file's own interval takes its place.
		 */
		int AutoSaveInterval;

		/*
		 * Is the game saved by itself now and then ([Options] AutoSave, on unless said
		 * otherwise), and how often, in minutes ([Options] AutoSaveMinutes). AutoSaveInterval
		 * is worked out from these, so the rest of the game reads that one as before.
		 */
		bool AutoSave;

		/*
		 * Do the video feeds of the menu pages have scanlines over them ([Options] MenuScanlines, on
		 * unless said otherwise).
		 */
		bool MenuScanlines;

		/*
		 * Are the main menu and the World Domination Tour drawn on the GPU holotable ([Options]
		 * HoloShell, on unless said otherwise)? Off, or without the GPU pass, they are the flat screens.
		 */
		bool HoloShell;

		/*
		 * MenuStudio shell theme ([Options] ShellTheme: 0 Auto/Follow Tour, 1 Unassigned, 2 GDI, 3 Nod).
		 */
		int ShellTheme;

		/*
		 * Does a burst of noise cover the video feeds of the menu pages where they cut from one stretch
		 * to the next ([Options] MenuNoise, on unless said otherwise). Off is a plain cut.
		 */
		bool MenuNoise;

		/*
		 * Does the game start at the main menu without the startup movies
		 * ([Options] SkipIntro, on unless said otherwise)?
		 */
		bool SkipIntro;
		int AutoSaveMinutes;
		int AutoSaveCount;
		bool AutoSaveInSkirmish;
		static int const AUTOSAVE_FRAMES_PER_MINUTE = 900;
		void Apply_AutoSave(void);

		/*
		 * These are the dimensions of the game screen, expressed in pixels. The tactical
		 * view, the sidebar and the tabs are all laid out against them.
		 */
		int ScreenWidth;
		int ScreenHeight;

		/*
		 * If the movies are to be stretched to fill the screen, then this flag will be true.
		 */
		bool StretchMovies;

		/*
		 * Full-screen movie GPU restoration/upscale preset ([Video] MovieFilter, MovieView::Filter,
		 * default Restore) and display aspect shape ([Video] MovieShape, MovieView::Shape, default
		 * Original 16:10). Presentation only; never reaches simulation or saves.
		 */
		int MovieFilter;
		int MovieShape;

		/*
		 * If the game is to cover the whole screen rather than sit in a window, then this
		 * flag will be true. Either way the window is borderless and the desktop keeps its
		 * own resolution; the frame is scaled to fit.
		 */
		bool Fullscreen;

		/*
		 * These are the dimensions of the window the game runs in, expressed in pixels. A
		 * negative value tracks the size of the frame instead. They have no effect while
		 * the game covers the screen.
		 */
		int WindowWidth;
		int WindowHeight;

		/*
		 * This is how the frame is filtered when the window is larger than it, as one of
		 * the VideoScaleMode values.
		 */
		int ScaleMode;

		/*
		 * If the frame may only be enlarged by whole multiples, then this flag will be
		 * true. It keeps every game pixel the same size at the cost of a wider border.
		 */
		bool IntegerScaling;

		/*
		 * If presents are to wait for the display's refresh, then this flag will be true.
		 * Presents are already limited to the refresh rate without it.
		 */
		bool VSync;

		/*
		 * GPU world view only: ground-layer objects are drawn in screen-depth order (X + Y)
		 * instead of the simulation list order. Render-only, kept in [Video] IsoSort.
		 */
		bool IsoSort;

		/*
		 * GPU world view only: units hidden behind buildings, trees, cliffs or bridges are shown
		 * as a quiet outline, and underground units the player may know about as a ground mark
		 * (docs/gpu_hidden_objects.md). Render-only local display setting, kept in [Video]
		 * ShowHiddenObjects; never in saves or multiplayer sync.
		 */
		bool ShowHiddenObjects;

		/*
		 * GPU world view only: subterranean units travelling below ground push up a moving ridge
		 * of broken soil and leave a settling furrow behind them for viewers entitled to track
		 * them. Render-only local display setting, kept in [Video] BurrowTrail; never in saves
		 * or multiplayer sync.
		 */
		bool BurrowTrail;

		/*
		 * GPU world view only: windows, lamps and signs of buildings glow at night, in storms and in
		 * dark places (docs/gpu_material_maps.md section 13). Render-only local display setting, kept
		 * in [Video] BuildingNightLights; never in saves or multiplayer sync.
		 */
		bool BuildingNightLights;

		// GPU world view only: ambient crimson emergency flares beside crash sites and critical/blackout structure strobes.
		// Render-only local display setting, kept in [Video] EmergencyFlares; never in saves or multiplayer sync.
		bool EmergencyFlares;

		/*
		 * GPU world view only: some vehicles' headlights show a short beam in the air at night
		 * (docs/gpu_lighting.md, headlight beams). Render-only local display setting, kept in
		 * [Video] HeadlightBeams; never in saves or multiplayer sync.
		 */
		bool HeadlightBeams;

		/*
		 * Smooth animation. GPU world view, Modern HD look only: radar dishes and soft effects (smoke, steam, flames,
		 * glows) cross-fade between their art frames at render rate, effects attached to a moving object follow its
		 * smoothed position, and a walking soldier's or sprite walker's frame follows the distance it moves
		 * (docs/gpu_combat_effects.md section 24.5, framesmooth.h). Render-only local display setting, kept in [Video]
		 * SmoothStructureAnims; never in saves or multiplayer sync.
		 */
		bool SmoothStructureAnims;

		// GPU world view, Modern HD look only: ground tiles that fade into another ground (sand, rough, green) blend
		// in the shader instead of ending in a diamond outline. Permanently enabled; legacy [Video] BlendGround entries
		// in SUN.INI are ignored.
		bool BlendGround;

		// GPU world view, true-colour look: smooth C1 terrain slope mesh, normals and animated crater slump
		// (softterrain.h). Render-only local display setting in [Video] SoftTerrain; never in saves or sync.
		bool SoftTerrain;

		// GPU world view, Modern HD look: water, wet pavement, rain puddles and ice mirror what stands upright behind them
		// (structures, trees, walls, bridges, vehicles; infantry and sprite units as a mirror copy). A local display
		// setting in [Video] Reflections.
		bool Reflections;
		// GPU world view, true-colour look: the ground under shallow water and the waterline on vehicles in it
		// (docs/gpu_water_stealth.md section 3.19). Permanently off: the terrain sheets
		// draw no bed and 3D vehicles no such line; legacy [Video] WaterDepth entries in SUN.INI are ignored. [Video]
		// WaterDepthStrength (0 .. 1) is a test key for the strength captures until a strength is chosen, not a player setting.
		bool WaterDepth;
		float WaterDepthStrength;

		// GPU world view, true-colour look: hulls, blasts, washes and broken dams move the water (waterdisp.h,
		// docs/gpu_water_displacement.md). A local display setting in [Video] WaterDisplacement.
		bool WaterDisplacement;

		// On maps made for it the view shows the land beyond the playable edge in place of the black border
		// (edgescenery.h). A local display setting in [Video] EdgeScenery.
		bool EdgeScenery;

		// GPU world view, true-colour look: map-fixed ground variation (macro colour drift, stochastic detail, varied plain
		// tiles, micro scatter, context tint). A local display setting in [Video] GroundVariation.
		bool GroundVariation;

		// GPU world view, true-colour look: grass clumps, blades and trails on temperate grass (gpugrass.h). A local
		// display setting in [Video] GrassBlades.
		bool GrassBlades;

		// GPU world view: render-only urban street pedestrians who react to combat, shelter indoors, and scatter
		// from blasts and crushers (gpucrowds.h). Local display setting in [Video] CrowdDensity (0 Off, 1 Low,
		// 2 Standard, 3 Dense).
		int CrowdDensity;

		// GPU world view: vehicle tyre and tread tracks (trackmath.h, partsys.cpp): 0 Off, 1 Standard (lighter
		// flat bands), 2 High (shaded soil ruts with tread texture). Local display setting in [Video] TrackQuality.
		int TrackQuality;

		// Deprecated toggle: true-colour HD artwork (.TC32 sidecars, fortified/clean civilian building art, and HD terrain/sprites/voxels)
		// is permanently enabled; legacy [Video] HdArtwork entries in SUN.INI are ignored.
		bool HdArtwork;
		// The walls between high and low ground as models where a theatre has them (cliff3d.h). A local display setting in [Video] Cliffs3D, off as shipped.
		bool Cliffs3D;

		// Are garrisoned civilian structures drawn with their own fortified artwork, where a drawing exists? When off they
		// take the sandbag ring, window plates and roof band instead. [Video] GarrisonArt.
		bool GarrisonArt;

		// GPU world view, true-colour look: are structures whose true-colour art is larger than 1x shown at the art's own
		// detail while the camera zoom magnifies the battlefield (zoomdetail.h)? [Video] ZoomDetail.
		bool ZoomDetail;

		// GPU world view, true-colour look: damage look of bridges, walls, fences, structures and terrain objects by their
		// own damage stage (damagefx.h, docs/gpu_damage_look.md). A local display setting in [Video] DamageDetail.
		bool DamageDetail;

		// GPU world view: a destroyed structure the player sees sinks into its footprint in a cloud of dust instead of
		// vanishing (collapsefx.h, docs/_triage/plan-building-destruction.md). A local display setting in [Video] BuildingCollapse.
		bool BuildingCollapse;

		// GPU world view, with BuildingCollapse: how the destroyed structure's body breaks (collapsesurf.h): 0 classic
		// upright slabs, 1 crush (walls fold floor by floor, the roof comes down on them), 2 walls fall (walls fall
		// outward, the roof drops inside). A local display setting in [Video] CollapseStyle (Classic, Crush, Fall).
		int CollapseStyle;

		// GPU world view: destroyed vehicles and walkers play blast-reaction, turret blow-off, and buckling animations
		// instead of disappearing instantly (collapsefx.h). A local display setting in [Video] VehicleDestruction.
		bool VehicleDestruction;

		// GPU world view: soldiers killed by a blast are thrown through the air
		// (infantryphysicsfx.h). Render-only local display setting in [Video] InfantryRagdolls.
		bool InfantryRagdolls;

		// GPU world view: sharp sparks off vehicles and structures struck by lasers, railguns, energy weapons and
		// cannon shells (hitsparks.h): 0 off, 1 normal, 2 strong. A local display setting in [Video] ImpactSparks.
		int ImpactSparks;

		/*
		 * Real-time GPU 3D vehicle meshes (gpumesh.h): permanently enabled (legacy [Video] Vehicle3D entries in SUN.INI are ignored).
		 */
		bool Vehicle3D;

		/*
		 * Real-time GPU 3D building meshes (building3d.h): permanently enabled (legacy [Video] Building3D entries in SUN.INI are ignored).
		 */
		bool Building3D;

		/*
		 * The walk of the 3D Titan, a row of GpuMeshPose::GAITS: Classic (the default), Heavy, Stalker, March or
		 * V2Heavy. The other walkers have their own. Development switch, not in the menus, [Video] Vehicle3DGait by name.
		 */
		int Vehicle3DGait;

		/*
		 * Smooth turning. Modern visual mode: vehicles, hovercraft and aircraft are drawn at their exact turn angle
		 * (no 128-pose snap) and moving vehicles follow a spline through their tick positions, heading along its
		 * tangent within a few degrees of the simulation's facing (docs/smooth_turning.md). Render-only local display
		 * setting, kept in [Video] SmoothTurning; never in saves or multiplayer sync.
		 */
		bool SmoothTurning;

		/*
		 * Vehicle idle animations (docs/idle_animations.md): 0 off, 1 subtle only, 2 subtle and character.
		 * Render-only local display setting, kept in [Video] VehicleIdleAnimations (Off, Subtle, All);
		 * never in saves or multiplayer sync.
		 */
		int VehicleIdleAnimations;

		/*
		 * Deprecated: volumetric god rays have been removed; kept as false for legacy compatibility.
		 */
		bool GodRays;

		/*
		 * Subtle CRT/screen scan interference and static hum while the player's base is short
		 * of power. Presentation-only, kept in [Video] LowPowerInterference.
		 */
		bool LowPowerInterference;

		/*
		 * This is the graphics interface the renderer is asked for, as one of the
		 * BackendRenderer values. It exists to work around a driver, and is best left
		 * choosing for itself.
		 */
		int Renderer;

		/*
		 * This is how many times larger than its artwork the mouse pointer is drawn.
		 * Zero follows the size of the picture on screen; 1 to 8 set it by hand.
		 */
		int CursorScale;

		/*
		 * Are the mouse pointers the vector set (vcursor.cpp)? Off draws the MOUSE.SHP frames.
		 */
		bool VectorCursor;

		/*
		 * This is how many frames a second are drawn between game ticks, from [Video]
		 * RenderFPS. Zero or less follows the display's refresh rate. It never changes the
		 * game speed.
		 */
		int RenderFPS;

		/*
		 * HDR10 output (hdrencode.h): HdrOutput 0 follows the display, 1 always, 2 never. HdrPaperWhite is
		 * where SDR white is shown, in nits (0: Windows' SDR content brightness); HdrPeakBrightness is the
		 * brightest a bright world pixel may become (0, the default: the display's peak; -1: none raised). Local display
		 * settings in [Video] HdrOutput, HdrPaperWhite and HdrPeakBrightness; never in saves or sync.
		 */
		int HdrOutput;
		int HdrPaperWhite;
		int HdrPeakBrightness;

		/*
		 * Soft shroud presentation tunables read from [Video].
		 */
		float ShroudFeatherWidth;
		float ShroudBorderWidth;
		float ShroudHaze;
		bool ShroudDebugOverlay;

		float SoundVolume;				// Volume for sound effects.
		float VoiceVolume;				/// Volume for voices.
		float ScoreVolume;				// Volume for scores.
		bool IsScoreRepeat;				// Score should repeat?
		int ScoreRepeatMode;			// ThemeRepeatType: off, all (default) or one.
		bool IsScoreShuffle;			// Score list should shuffle?
		bool IsScoreFade;				// Scores should fade/crossfade into each other (on by default)?
		bool IsAmbient;					// Ambient sound layer (engines, movement); off by default.
		bool IsExtendedAnnouncer;		// Speak the Definitive Edition announcer lines (Speech\EVA, Speech\CABAL).
		bool IsAnnouncerDuck;			// Music, effects and ambience dip while an EVA or CABAL line is heard (announceduck.h).
		float AnnouncerDuckAmount;		// How far they dip, 0 (none) to 1 (the full depth of announceduck.h).
		bool IsExtendedUnitVoices;		// Units answer and react with the extra lines of CHATTER.INI (unitchatter.h).
		bool IsIdleChatter;				// Idle infantry and civilians talk, alone and in exchanges (unitchatter.h).
		float ChatterVolume;			// Level of unit reactions and idle chatter, 0..1, under the effects volume.
		bool IsBuildingSelectSounds;	// A short sound by kind when you select one of your own structures (BUILDSEL.INI).
		bool IsIonStormRadio;			// An ion storm breaks up unit voices, EVA and the music (ionradio.h).
		float AmbientVolume;			// Level of the ambient layer, as a fraction of the effects volume.
		float AmbientVehicles;		// Ambient layer trims by kind, each 0..1 on top of AmbientVolume.
		float AmbientInfantry;
		float AmbientAircraft;
		float AmbientWeather;
		float AmbientBase;
		float AmbientEnvironment;	// Water, Tiberium and contaminated ground (half by default: a bed under the rest).
	float EffectsWeapons;			// Levels of the game's own world sounds by kind, each 0..1 on top of SoundVolume.
	float EffectsExplosions;
	float EffectsOther;
	float EffectsIncome;			// Level of the money counter tick, 0..1; 1 is the original level.
	int AudioMixPreset;				// 0=Standard, 1=Cinematic, 2=Competitive, 3=Headphones/Night.
	bool IsDynamicMusic;			// Combat-reactive Music Director (opt-in, off by default).
	bool IsAcousticReverb;			// Distance-weighted biome-adaptive outdoor FDN reverb.
	bool IsSuperweaponConcussion;	// Superweapon & massive blast concussion wave + sub-bass thump.
	bool IsHeadphoneCrossfeed;		// Binaural ITD + head-shadow crossfeed for headphones.
	bool IsFoleyDestruction;		// Collapse, death, crash, impact, brass, and idle foley.
	bool IsRadioVoiceFilter;		// Helmet/cockpit radio coloration for armored/air/cyborg comms.
	bool IsSpatialCommandVoices;	// Subtle directional pan on unit command responses.
	bool IsDiegeticUiAudio;			// Diegetic HoloShell/HUD audio cues on BUS_UI.
		std::set<std::string> DisabledThemes;	// Uppercase theme base names excluded from playlist.

		/*
		 * This is how far ahead of the movie the sound card is assumed to be running, expressed
		 * in VQA time ticks. The audio position is backed off by it so that a software emulated
		 * sound driver stays in step with the video; a real driver has it zeroed instead.
		 */
		unsigned short SoundLatency;

		/*
		**	These are the hotkeys used for keyboard control.
		*/
		KeyNumType KeyForceMove1;
		KeyNumType KeyForceMove2;
		KeyNumType KeyForceAttack1;
		KeyNumType KeyForceAttack2;
		KeyNumType KeySelect1;
		KeyNumType KeySelect2;
		KeyNumType KeyQueueMove1;
		KeyNumType KeyQueueMove2;
		void Reset_Modifier_Keys(void);

	private:

		static char const * const HotkeyName;
};

/*
 * 3D Anti-Aliasing & Filtering Suite settings (aa3d.h), persisted under [Video] in SUN.INI.
 * Kept as plain data outside OptionsClass because init.cpp writes OptionsClass raw into RECORD.BIN.
 * Render-only local display settings; never in saves, recordings, or multiplayer sync.
 */
extern AA3D::Settings AA3DOptions;

// AudioDsp::ClassicMusicMode (0=Off, 1=Subtle, 2=Rich), persisted under [Audio] ClassicMusicEnhance.
// Kept outside OptionsClass so RECORD.BIN binary layout stays unchanged.
extern int ClassicMusicEnhance;

// Player's own saved game speed, kept outside OptionsClass so RECORD.BIN layout stays unchanged.
int Options_Own_Game_Speed(void);
void Options_Set_Own_Game_Speed(int speed);

// Presentation-only capture settings persisted under [Capture] in SUN.INI.
// Kept outside OptionsClass so RECORD.BIN binary layout stays unchanged.
struct CaptureOptionsType
{
	bool CopyToClipboard = true;
	int ClipQuality = -1;			// -1 = auto (1080p30 on HW encoder, 720p30 on SW-only); 0=720p30, 1=1080p30, 2=1080p60.
	bool IncludeGameAudio = true;
	int ReplayBufferSeconds = 0;	// 0 = Off (default, zero cost); 15, 30, or 60 seconds rolling instant-replay buffer.
};
extern CaptureOptionsType CaptureOptions;

// Presentation-only performance monitoring settings persisted under [Monitor] in SUN.INI.
// Kept outside OptionsClass so RECORD.BIN binary layout stays unchanged.
struct PerfMonOptionsType
{
	int Mode = 0;				// 0=Off, 1=Compact, 2=Graphs, 3=Full.
	int Corner = 1;				// 0=Top-Right, 1=Top-Left, 2=Bottom-Left, 3=Bottom-Right.
	int Opacity = 85;			// Panel background opacity, 50..100 percent.
	int Scale = 100;			// Overlay scale: 75, 100, 125, or 150 percent.
	bool AutoLog = false;		// Auto-record CSV+JSON session log for each match.
	int SpikeThresholdMs = 50;	// Frame spike marker threshold: 0=Off, 25, 33, 50, or 100 ms.
};
extern PerfMonOptionsType PerfMonOptions;
