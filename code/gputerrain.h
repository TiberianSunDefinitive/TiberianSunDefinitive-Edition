// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "land.hh"
#include "screenblocks.h"
#include "sunshadow.h"
#include "waterglint.h"

#ifndef OPENTS_GPU_TERRAIN
#define OPENTS_GPU_TERRAIN 1
#endif

class Surface;
class CellClass;

struct GpuTerrainView
{
	int TactX;
	int TactY;
	int TactW;
	int TactH;
	int TacPixelX;
	int TacPixelY;
	int FrameW;
	int FrameH;
	int FrameNumber;
	bool ReplaceEdges;
	bool FogOfWar;
	bool ObiWan;
	// Water treatment (docs/gpu_water_stealth.md section 3): on only on frames the GPU draws the
	// world in Modern HD (never on compare frames), on the game's render clock (WaterClock: game
	// frames plus the render interpolation, so it holds still when the game is paused).
	bool Water = false;
	float WaterClock = 0.0f;
	// Wet pavement (docs/gpu_weather_surfaces.md section 2): how wet the surfaces are and how hard
	// rain is falling now, 0..1 (IonStormClass::Render_Surface_State). Zero on every frame the GPU
	// does not draw the world in Modern HD, and in dry weather: then no tile is touched.
	float PaveWet = 0.0f;
	float PaveRain = 0.0f;
	bool UrbanRain = false;		// True on THEATER_TOKYO: soaked dark wet asphalt, neon puddles & canal ripples (rainlook.h).
	float SnowCover = 0.0f;
	// Dew and dust of the atmosphere options on open ground, 0..1 (IonStormClass::Render_Ground_Film).
	// Zero unless the options draw now; taken on Modern HD frames only, like the pavement's.
	float FilmDew = 0.0f;
	float FilmDust = 0.0f;
	// Layered water, waterfalls, puddles and mist (docs/gpu_water_stealth.md section 3), all
	// taken when the frame is recorded. SnowTheatre: the snow theatre's water tint. Night 0 day
	// .. 1 night (IonStormClass::Render_Night_Level). WindX/WindY: the wind the match began with (Render_Base_Wind,
	// it must not turn) as a unit direction on the ground in screen axes (x right, y down the screen). Dust 0..1, Storm: an
	// ion storm or a blizzard is raging (mist stays away). DepthBias / ZPixPerLepton: as the
	// light pass (world depth = 0x8000 - ground row + bias).
	bool SnowTheatre = false;
	bool ClearGrass = false;	// TheaterTraits::IsClearGrass: ClearTile paints green turf (grass shading and blades).
	float Night = 0.0f;
	float WindX = 1.0f;
	float WindY = 0.0f;
	float Dust = 0.0f;
	// The light wind storm with its gusts, 0..1 (IonStormClass::Render_Wind_Storm): steeper, foamier
	// water, a livelier ground and no mist while it blows.
	float Wind = 0.0f;
	float AtmoRain = 0.0f;		// Atmosphere's drizzle and dust as sea state inputs (atmosphere.h); the sea only.
	float AtmoDust = 0.0f;
	bool Storm = false;
	// Sea state inputs (seastate.h): the ion storm's strength 0..1, the lightning flash now 0..1 (0 with Reduce
	// flashes) and the storm kind's colour (IonStormClass::Render_Storm_Palette Sheen).
	float Ion = 0.0f;
	float Flash = 0.0f;
	float StormTint[3] = { 0.55f, 0.45f, 1.0f };
	// The hour's colours on water (IonStormClass::Render_Daylight_Look): the sky's and the sun's or moon's colour
	// over noon's (1 at noon), and the lit share of the moon tonight (0 new .. 1 full).
	float SkyRel[3] = { 1.0f, 1.0f, 1.0f };
	float SunRel[3] = { 1.0f, 1.0f, 1.0f };
	float MoonLight = 1.0f;
	float LowSun = 0.0f;		// How low the sun stands, 0 (09:00 to 15:00, and without the clock) .. 1 (06:00 and 18:00): the hour's painted shadow length.
	WaterGlint::Look Glint;		// The sun's and moon's glint by the clock (waterglint.h).
	float ShownX = 0.0f;		// The part of the drawn view on screen (Camera_Zoom_Shown), view pixels from its top left.
	float ShownY = 0.0f;
	float ShownW = 1.0f;
	float ShownH = 1.0f;
	float DepthBias = 0.0f;
	float ZPixPerLepton = 0.0f;
	// Sun shading (docs/gpu_material_maps.md section 14): the ground relief is lit from the sun's ground
	// direction (unit, toward the light, x right, y toward the viewer) instead of GpuGroundLook RELIEF_LIGHT_*.
	bool Sun = false;
	float SunX = 0.0f;
	float SunY = 0.0f;
	// True when the GPU world light pass draws positive LightSourceClass lights (skip baking them into s_cellLight).
	bool GpuLights = false;
};

/*
 * Weather on surfaces: look values (docs/gpu_weather_surfaces.md sections 2 and 3), all in one
 * place. The state they scale (wet, falling rain, snow dusting, dust film, each 0..1) comes from
 * IonStormClass::Render_Surface_State. PAVE_*: wet pavement, in the terrain pass (fs_gputerrain.sc)
 * and the light pass (fs_worldlight.sc). The rest: temporary weathering of vehicles and
 * structures, in the sprite pass (fs_gpusprite.sc). All get them as uniforms.
 */
struct GpuSurfaceLook
{
	static constexpr float MIN_STATE = 0.01f;			// A state below this draws nothing (no tile or sprite is tagged).

	static constexpr float PAVE_CODE = 32.0f;			// Terrain instance code of a paved diamond (water uses 1 .. 16).
	static constexpr float PAVE_DRY_CODE = 36.0f;		// Kind of a dry paved diamond: drawn as kind 0, its relief goes to the G-buffer (fs_gputerrain.sc).
	static constexpr float PAVE_MARK = 5.0f / 255.0f;	// World target alpha written on wet pavement (light pass reads it; water is 2/255).
	static constexpr float PAVE_DARKEN = 0.10f;			// Wet pavement is this much darker at full wetness ...
	static constexpr float PAVE_SATURATE = 0.18f;		// ... and this much more saturated.
	static constexpr float PAVE_SHEEN = 0.16f;			// Sky sheen inside a puddle patch, times the pavement's own lit brightness.
	static constexpr float PAVE_FILM_MIN = 0.35f;		// Share of the sheen kept between the puddle patches.
	static constexpr float PAVE_PUDDLE_SCALE = 0.045f;	// Puddle patch wave number, radians per world pixel (patches about 140 px).
	static constexpr float PAVE_RAIN_SHEEN = 0.03f;		// Extra sheen while rain falls, at full rain, times the lit brightness (drops are the splash pass's).
	static constexpr float PAVE_LIGHT = 0.55f;			// Light pass: reflection per unit of a light's weight at full wetness.
	static constexpr float PAVE_LIGHT_BASE = 0.35f;		// Share of it that is an even sheen everywhere ...
	static constexpr float PAVE_LIGHT_PATCH = 0.2f;		// ... and the rest, times this, in the puddle patches (still; same average as before).
	static constexpr float PAVE_LIGHT_RAIN = 0.6f;		// The patches reflect this much more in full rain.

	static constexpr float WET_DARKEN = 0.07f;			// A wet vehicle or structure is this much darker ...
	static constexpr float WET_SATURATE = 0.12f;		// ... and this much more saturated.
	static constexpr float WET_SHEEN = 0.10f;			// Sky sheen on upward-facing parts, times the scene's light level.
	static constexpr float RAIN_SHIMMER = 0.5f;			// The sheen flickers by this share in full rain.
	static constexpr float SNOW_COVER = 0.55f;			// Most of a fully upward-facing pixel that snow covers.
	static constexpr float SNOW_UP_LO = 0.35f;			// Voxel normals: upward share (normal . up) where snow starts ...
	static constexpr float SNOW_UP_HI = 0.85f;			// ... and where it is full.
	static constexpr float SNOW_GRAIN = 0.25f;			// Per-pixel variation of the cover (0 = an even film).
	static constexpr float DUST_COVER = 0.30f;			// Most of a pixel a dust film covers.
	static constexpr float DUST_SIDE = 0.45f;			// Share of it on parts that do not face up (dust clings to sides too).
	static constexpr float HOUSE_KEEP = 0.65f;			// Share of every film removed on house colour (and TC32 accent / emissive) pixels.
	static constexpr float ROW_SHARE = 0.6f;			// No normals (shapes): the screen-row guess gets this share of the cover.
	static constexpr float ROW_LO = 0.45f;				// Screen-row guess: height up the object (0 base .. 1 top) where "facing up" starts ...
	static constexpr float ROW_HI = 1.0f;				// ... and where it is full.
	static constexpr float NIGHT_DIM = 0.55f;			// Films are this much darker at full night (they follow the scene's light).
	static constexpr float SNOW_R = 0.76f;				// Snow colour at full light: red,
	static constexpr float SNOW_G = 0.80f;				// green,
	static constexpr float SNOW_B = 0.86f;				// blue (slightly cold).
	static constexpr float DUST_R = 0.66f;				// Dust colour at full light: red,
	static constexpr float DUST_G = 0.55f;				// green,
	static constexpr float DUST_B = 0.40f;				// blue (the dust storm's tan).
	static constexpr float ION_ARC = 1.30f;				// Ion storm charge (ioncharge.h says when an object crackles): an arc's brightness at the event's peak on full metal (past 1, so its core is white on any surface) ...
	static constexpr float ION_EDGE = 0.40f;			// ... the edge flicker's ...
	static constexpr float ION_BASE_METAL = 0.35f;		// ... and the metal share of a pixel with no material texel (TC32 frames).
};

/*
 * Water look values (docs/gpu_water_stealth.md section 3), all in one place: the layered water
 * of the terrain pass (fs_gputerrain.sc), its light reflections (fs_worldlight.sc), waterfalls,
 * rain puddles in craters and mist (fs_waterfx.sc). The shaders get them as uniforms. Distances
 * in "cells" are in map cells (one cell is a 48 x 24 diamond); "ground px" are screen pixels with
 * the screen's vertical squash undone (x, 2y), so patterns are round on the ground.
 */
struct GpuWaterLook
{
	// Shore distance field (CPU, gputerrain.cpp): per cell, rebuilt when the map's water changes.
	static constexpr float FIELD_REACH = 6.0f;			// Shore distance is measured up to this many cells.
	static constexpr float MIST_REACH = 4.0f;			// Mist proximity reaches this many cells inland from water.
	static constexpr float SHORE_LO = 0.42f;			// Every water layer is 0 at this shore distance (cells; 0.5 is the cell edge) ...
	static constexpr float SHORE_HI = 0.62f;			// ... and full from here.

	// 1. Depth tint: multiplies the lit art (so light level, fog and shroud darkness stay). Its colours are the theatre's
	// (theatertraits.h WaterShallow, WaterDeep), and so is the bed's (WaterBed).
	static constexpr float TINT = 0.55f;				// Share of the tint applied.
	static constexpr float DEPTH_SHALLOW = 0.6f;		// Shore distance (cells) where the water is fully "shallow" ...
	static constexpr float DEPTH_DEEP = 4.0f;			// ... and fully "deep".

	// 2. Wave surface: two drifting noise layers (two octaves each) give a height field whose
	// slopes shade the water and reflect the sky. Layer A runs with the wind, B at an angle to it.
	static constexpr float WAVE_A_SCALE = 0.025f;		// Layer A wave number, per ground px (features about 40 px).
	static constexpr float WAVE_A_STRETCH = 0.55f;		// Its wave number across the wind, share (long crests).
	static constexpr float WAVE_A_SPEED = 0.012f;		// Its drift, noise units per game frame (about 0.5 ground px).
	static constexpr float WAVE_A_HEIGHT = 5.0f;		// Its height, ground px.
	static constexpr float WAVE_B_SCALE = 0.058f;		// Layer B wave number (features about 17 px).
	static constexpr float WAVE_B_ANGLE = 0.65f;		// Its heading off the wind, radians.
	static constexpr float WAVE_B_SPEED = 0.018f;		// Its drift, noise units per game frame.
	static constexpr float WAVE_B_HEIGHT = 2.2f;		// Its height, ground px.
	static constexpr float WAVE_SHADE = 0.10f;			// Brightness swing of slopes facing toward / away from the light.
	static constexpr float SKY_REFLECT = 0.22f;			// Sky caught by tilted facets (Fresnel change), times the lit brightness.
	static constexpr float SKY_SHEEN = 0.10f;			// Broad sky sheen on facets facing the bright sky, times the lit brightness.
	static constexpr float SKY_SHEEN_SHARP = 24.0f;		// Its sharpness.
	static constexpr float SKY_GLINT = 0.45f;			// Sun sparkles on the steepest facets, times the lit brightness and daylight.
	static constexpr float GLINT_SHARP = 220.0f;		// Their sharpness (specular power).
	static constexpr float SHEEN_SUN_SHARE = 0.6f;		// The broad sheen takes this share of the sun's hour colour, the rest the sky's.
	// The low light's path on the water: a broad glitter on the facets turned to a low sun (dawn, dusk) or to the moon.
	// Nothing from 09:00 to 15:00: it scales with how low the sun stands, and at night with the moon's lit share.
	static constexpr float PATH_GLINT = 0.55f;			// Its strength at 06:00 and 18:00, times the water's lit brightness.
	static constexpr float PATH_SHARP = 14.0f;			// Its sharpness: wide, so level water takes about a tenth and a facet turned to the light more (the day's sparkles use GLINT_SHARP).
	static constexpr float MOON_GLINT = 0.9f;			// The moon's share of that path at full night under a full moon (the water's lit brightness is low then).
	static constexpr float DIFF_STRENGTH = 1.0f;		// Multi-lobe water light diffusion gain (sun & moon GGX + circumsolar scatter).
	static constexpr float ART_RIPPLE_PX = 0.6f;		// The art itself still moves this much along the wave slope (rounded: 0 or 1 px).
	static constexpr float NOMINAL_LUM = 0.32f;			// Lit brightness of water art in full daylight (sets "lit brightness" = lum / this, capped at 1.25).

	// 3. Caustics: a shifting light net in the shallows, by day only.
	static constexpr float CAUSTIC = 0.22f;				// Brightening at full (share of the pixel's own colour).
	static constexpr float CAUSTIC_SCALE = 0.07f;		// Wave number, per ground px.
	static constexpr float CAUSTIC_SPEED = 0.02f;		// Drift, noise units per game frame.
	static constexpr float CAUSTIC_SHARP = 5.0f;		// Line sharpness.
	static constexpr float CAUSTIC_DEPTH = 2.2f;		// Gone at this shore distance (cells).

	// 4. Shore foam: soft lines lapping in and out along the shore distance field.
	static constexpr float FOAM = 0.38f;				// Line opacity at full.
	static constexpr float FOAM_NEAR = 0.58f;			// Shore distance (cells) of the line at its highest reach ...
	static constexpr float FOAM_REACH = 0.32f;			// ... and how far out it falls back.
	static constexpr float FOAM_WIDTH = 0.07f;			// Line half width (cells; about 3 px).
	static constexpr float FOAM_RATE = 0.035f;			// Lapping rhythm, radians per game frame.
	static constexpr float FOAM_SECOND = 0.5f;			// A second, fainter line further out: its strength ...
	static constexpr float FOAM_GAP = 0.28f;			// ... and its distance behind the first (cells).
	static constexpr float FOAM_BREAK = 0.09f;			// Break-up noise wave number, per ground px.

	// 5. Reflections and rain.
	static constexpr float LIGHT_GLINT = 0.9f;			// Light pass: reflection per unit of a light's weight on water.
	static constexpr float LIGHT_SHARP = 48.0f;			// Its specular power on the wave normal.
	static constexpr float LIGHT_LIFT = 150.0f;			// Lights are reflected as if this many leptons above their pool.
	static constexpr float RAIN_ROUGH = 0.6f;			// Waves are this much steeper in full rain.
	static constexpr float WIND_CALM = 0.215f;			// Below this share of the simulated wind the water is calm (WeatherWind::Force_Label).
	static constexpr float WIND_CHOP = 0.45f;			// Wind at full strength: both wave layers are this much higher ...
	static constexpr float WIND_SPEED = 0.25f;			// ... and wave phase speed increases by this share (integrated monotonically) ...
	static constexpr float WIND_FOAM = 0.20f;			// ... the shore foam this much brighter ...
	static constexpr float WIND_FOAM_REACH = 0.10f;		// ... and its lapping line falls back this much further.
	static constexpr float WIND_MIST_OFF = 0.25f;		// Mist is gone at this gust level (it eases out from half of it).
	// 5b. Sea state (seastate.h): every term below is multiplied by the sea state 0..1 (rivers and ponds take SEA_RIVER_SHARE
	// of it), so 0 leaves the calm constants above untouched.
	static constexpr float SEA_HEIGHT = 0.30f;			// Layers A and B this much higher at full, on top of WIND_CHOP (larger, steeper waves).
	static constexpr float SEA_CHOP_SCALE = 0.13f;		// Added short crests: wave number, per ground px (features about 8 px) ...
	static constexpr float SEA_CHOP_STRETCH = 0.45f;	// ... their wave number across the wind, share ...
	static constexpr float SEA_CHOP_SPEED = 0.034f;		// ... their drift, noise units per game frame ...
	static constexpr float SEA_CHOP_HEIGHT = 1.1f;		// ... and height at full, ground px (a second set at 0.71 of the wave number runs across at 0.6 of it).
	static constexpr float SEA_PATCH = 0.7f;			// Gust patches: chop height varies by this share over a slow noise (irregular, never repeating).
	static constexpr float SEA_CLASS_LO = 0.15f;		// Water body class (waterbody.h, 0 stream .. 1 open sea): at or below this ...
	static constexpr float SEA_CLASS_HI = 0.95f;		// ... the sea state acts at SEA_RIVER_SHARE, and fully from here (smooth between).
	static constexpr float SEA_RIVER_SHARE = 0.40f;
	static constexpr float SIZE_SWELL = 0.35f;			// Layer A (the long swell) keeps this share of its height on the smallest water, and all of it on open water ...
	static constexpr float SIZE_HEIGHT = 0.75f;			// ... layer B this share: small water shows short low ripples, in calm weather too.
	static constexpr float SEA_CAP_START = 0.30f;		// Whitecaps and foam streaks appear above this sea state ...
	static constexpr float SEA_CAP_FULL = 0.75f;		// ... and are full from here.
	static constexpr float SEA_CAP_OPACITY = 0.55f;
	static constexpr float SEA_CAP_SLOPE = 0.45f;		// Whitecaps only on crests steeper than this (slope; calm waves are about 0.2).
	static constexpr float SEA_CAP_ALONG = 0.05f;		// Whitecap wave number along the wind ...
	static constexpr float SEA_CAP_ACROSS = 0.08f;		// ... and across it (streaks are 0.18 and 1.1 times these).
	static constexpr float SEA_CAP_SPEED = 0.05f;		// Their drift downwind, noise units per (game frame plus sea time).
	static constexpr float SEA_DARKEN = 0.22f;			// Darker water at full ...
	static constexpr float SEA_DESATURATE = 0.25f;		// ... and greyer ...
	static constexpr float SEA_CAUSTIC_LOSS = 0.85f;	// ... caustics lost (the shallows turn opaque) ...
	static constexpr float SEA_DEEPEN = 0.5f;			// ... and the shallows tinted this share toward deep water.
	static constexpr float SEA_GLINT_DULL = 0.75f;		// Sun glints this much weaker ...
	static constexpr float SEA_SHEEN_DULL = 0.35f;		// ... and the sky sheen and reflection (the sky turns grey).
	static constexpr float SEA_SPRAY = 0.40f;			// Spray flecks at a windward shore, opacity.
	static constexpr float SEA_SHORE_FOAM = 0.42f;		// Shore foam this much brighter at full ...
	static constexpr float SEA_SHORE_REACH = 0.45f;		// ... its wash reaches this much further ...
	static constexpr float SEA_SHORE_WIDTH = 0.35f;		// ... and its lines are this much wider.
	static constexpr float SEA_ION_TINT = 0.5f;			// Share of the ion storm's colour in crests, foam and the sky reflection at a full ion storm.
	static constexpr float SEA_GROUND_SHARE = 0.75f;	// Grass and flora sway follow the sea state by this share (as they follow the wind storm).
	static constexpr float SEA_FLASH_GAIN = 0.45f;		// A lightning flash lifts whitecaps and steep crests by this much (water lit value) at its peak.

	static constexpr float RING = 1.0f;					// Drop ring slope at full rain.
	static constexpr float RING_CELL = 26.0f;			// Drop grid, ground px (at most one drop per grid cell at a time).
	static constexpr float RING_RADIUS = 9.0f;			// Largest ring radius, ground px.
	static constexpr float RING_RATE = 0.045f;			// Drop life per game frame (a drop lasts about 22 frames).
	static constexpr float RING_DENSITY = 0.55f;		// Share of grid cells holding a drop in full rain.

	// Waterfalls (data: the theatre's WaterfallEast/West/North/South tile sets).
	static constexpr float FALL_CHURN = 0.45f;			// Churn foam opacity at a waterfall's foot.
	static constexpr float FALL_CHURN_CELLS = 3.2f;		// How far (cells) the churn spreads into the water below.
	static constexpr float FALL_RAIN_BOOST = 0.8f;		// Churn and foot mist this much stronger at full wetness (rain and after; mist: fallmist.h).

	// Current round a waterfall (the flow field: gputerrain.cpp Water_Build_Flow, fs_gputerrain.sc).
	static constexpr float FLOW_DOWN_CELLS = 9.0f;		// How far downstream of the foot the current reaches.
	static constexpr float FLOW_UP_CELLS = 3.0f;		// How far upstream of the lip the water is pulled.
	static constexpr float FLOW_UP_SHARE = 0.45f;		// Pull toward the lip, share of the foot's current.
	static constexpr float FLOW_WIDTH = 2.2f;			// Half width of the current at the foot, cells.
	static constexpr float FLOW_SPREAD = 0.22f;			// Half width gained per cell downstream.
	static constexpr float FLOW_DISTANCE = 130.0f;		// Pattern travel over one blend cycle at full strength, ground px.
	static constexpr float FLOW_CYCLE = 40.0f;			// One blend cycle in 1/15 s of real time (two phases half a cycle apart).
	static constexpr float FLOW_TURBULENCE = 1.1f;		// Extra wave height at full strength (choppy fast water).
	static constexpr float FLOW_FOAM = 0.45f;			// Foam flecks carried by the current, opacity at full strength.
	static constexpr float FLOW_FLECK_SCALE = 0.026f;	// Foam fleck wave number, per ground px.

	// Water near shores and at a fall's foot (b23-static-water; fs_gputerrain.sc).
	static constexpr float SHORE_CODE = 33.0f;			// Terrain instance code kind of a shore tile (water is 1, ground 2 .. 17, paved 32).
	// Kinds of the extra image of a shore cell (a cliff/water, cave, bridge head or water slope piece) drawn as kind 0, as
	// GpuGroundLook::KIND_FIRST and as a bridge head (BRIDGE_PIECE_CODE): its water pixels at the water's level take the water layers.
	// Kinds 18 to 29 (between the ground classes, 2 .. 17, and wet pavement, 32): 37 .. 44 and 48 .. 63 are the water pieces'
	// (GpuGroundLook::SHORE_FALL_CODE, WATER_PIECE_CODE).
	static constexpr float SHORE_EXTRA_CODE = 18.0f;
	static constexpr float SHORE_EXTRA_TONED_CODE = 19.0f;
	static constexpr float SHORE_EXTRA_BRIDGE_CODE = 20.0f;
	// Kind of the diamond of a water tile that paints a rock standing in the water: drawn as a shore (SHORE_CODE), its rock pixels
	// marked in the G-buffer so the reflections mirror the rock about the line where it meets the water (fs_waterfx.sc kind 5).
	static constexpr float WATER_ROCK_CODE = 21.0f;
	// Kind of such an extra image that is also a water piece's (gputerrain.cpp Water_Piece_Tile): 22, plus 1 when drawn as
	// KIND_FIRST, plus the open ends of the piece's run (sunshadow.h FALL_ENDS_OPEN_LEFT 2, FALL_ENDS_OPEN_RIGHT 4): 22 .. 29.
	static constexpr float SHORE_EXTRA_PIECE_CODE = 22.0f;
	static constexpr float SHORE_BAND = 0.9f;			// Shore distance (cells) written on a shore, cliff/water or waterfall cell next to water.
	static constexpr float SHORE_ART_LO = 0.04f;		// Blue share (b - r) / (r + g + b) of a shore pixel: none of the water layers below this...
	static constexpr float SHORE_ART_HI = 0.16f;		// ...all of them above this (temperate water art 0.27 to 0.46, lit at night about 0.2; sand and rock -0.33 to 0).
	static constexpr float NEAR_AMP = 0.8f;				// Wave height share at the shore line (open water is 1).
	static constexpr float NEAR_AMP_CELLS = 1.5f;		// Shore distance (cells) at which the waves reach full height.
	static constexpr float FALL_CHOP = 1.0f;			// Extra wave height at the foot of a fall, fading out with the churn.
	static constexpr float FALL_RIPPLE_SLOPE = 0.32f;	// Outward ripple slope at the foot (waves are about 0.25).
	static constexpr float FALL_RIPPLE_WAVE = 6.0f;		// Outward ripple wave number, radians per cell (about one cell long).

	// Rain puddles in craters (smudges whose type IsCrater; scorch marks do not pool).
	static constexpr float PUDDLE_DARKEN = 0.30f;		// Wet centre darker by this at full wetness.
	static constexpr float PUDDLE_SHEEN = 0.20f;		// Sky sheen at the centre, times the lit brightness.
	static constexpr float PUDDLE_SIZE = 0.62f;			// Puddle threshold on the crater field (higher: smaller puddles).
	static constexpr float PUDDLE_SHRINK = 0.30f;		// Threshold rises by this as the ground dries (puddles shrink).
	static constexpr float PUDDLE_EDGE = 0.10f;			// Soft edge width on the field.
	static constexpr float PUDDLE_LIGHT = 0.32f;		// Light pass: reflection per unit of a light's weight in a puddle (even sheen).
	static constexpr float PUDDLE_MIN_WET = 0.15f;		// No puddle below this wetness.
	static constexpr float SCORCH_DARKEN = 0.10f;		// Scorch marks and the soil round a puddle: darker by this when wet (no puddle).

	// Still water painted into a tile's own picture (hdterrain.h Holds_Pools): out of the wind, so without waves and foam.
	static constexpr float STILL_SKY = 0.10f;			// The sky it mirrors, times the light that falls on the place ...
	static constexpr float STILL_CLOUD = 0.14f;			// ... and what a bright cloud adds.
	static constexpr float STILL_CLOUD_SCALE = 0.011f;	// The clouds' wave number, per ground px (about 90 px) ...
	static constexpr float STILL_CLOUD_SPEED = 0.0011f;	// ... and drift, noise units per game frame.
	static constexpr float STILL_RING_SHADE = 0.30f;	// Brightness swing on the flanks of a drop's ring ...
	static constexpr float STILL_RING_SHEEN = 0.30f;	// ... and the sky its flank toward the light catches.
	static constexpr float STILL_RING_SOFT = 0.10f;		// Slope of a flank that takes half of the swing.
	static constexpr int STILL_LEAST = 77;				// The least of 255 that carries the water mark: duckweed does.

	// Mist over and near water.
	static constexpr float MIST = 0.30f;				// Opacity at the densest point before the cap.
	static constexpr float MIST_CAP = 0.28f;			// Hard cap on mist opacity anywhere (units and buildings stay at least 72% visible).
	static constexpr float MIST_SCALE = 0.0065f;		// Bank wave number, per ground px (banks about 150 px).
	static constexpr float MIST_SPEED = 0.0008f;		// Drift of the lowest slab, noise units per game frame (the others 0.65 and 1.35 times).
	static constexpr float MIST_FADE_FRAMES = 450.0f;	// Fade in / out time constant, game frames (about 30 s at 15 frames/s).
	static constexpr float MIST_NIGHT = 0.6f;			// Extra likelihood at night ...
	static constexpr float MIST_RAIN = 0.5f;			// ... after rain (wetness) ...
	static constexpr float MIST_DUST_OFF = 0.15f;		// Gone above this dust level (and in a storm).
	static constexpr float MIST_PERIOD = 5400.0f;		// Length of a mist "spell" cycle, game frames (about 6 min at 15 frames/s).

	static constexpr float WATER_MARK = 2.0f / 255.0f;	// World target alpha written under water (light pass reads it).

	// Reflections of what stands upright behind water, wet pavement, puddles and ice (fs_waterfx.sc kind 3).
	static constexpr float REFLECT_WATER = 0.36f;		// Share of the mirrored picture on open water ...
	static constexpr float REFLECT_SEA_DULL = 0.6f;		// ... less this share at full sea state.
	static constexpr float REFLECT_REACH = 520.0f;		// Longest reflection searched on water, view pixels (an object 260 px tall: high cliffs, bridge decks).
	static constexpr float REFLECT_FADE = 0.6f;			// A reflection fades out from this share of its reach to the reach ...
	static constexpr float REFLECT_FADE_TOP = 64.0f;	// ... and over this many pixels below the top of the view, above which nothing is seen.
	static constexpr float REFLECT_WOBBLE = 12.0f;		// The mirrored picture moves with the wave slope times this, pixels.
	static constexpr float REFLECT_TOLERANCE = 2.5f;	// A mirror point may miss its pixel by this many rows.
	static constexpr float REFLECT_PUDDLE = 0.40f;		// Share in a rain puddle at full wetness.
	static constexpr float REFLECT_PAVE = 0.30f;		// Share on wet pavement inside a puddle patch at full wetness ...
	static constexpr float REFLECT_PAVE_FILM = 0.35f;	// ... and this share of it between the patches.
	static constexpr float REFLECT_ICE = 0.09f;			// Share on ice (snow theatre): frosted, far fainter than water ...
	static constexpr float REFLECT_ICE_CRACKED = 0.5f;	// ... times this on cracked ice.
	static constexpr float REFLECT_ICE_BLUR = 6.0f;		// Ice blurs the mirrored picture over this radius at its foot (pixels), more with height; no waves move it.
	static constexpr float REFLECT_SHORT = 72.0f;		// Longest reflection in puddles, on pavement and on ice, view pixels.
	// Churned water below a waterfall and its spray mirror nothing clearly: the reflection fades out with the fall's churn
	// (water field g, 1 at the foot .. 0 FALL_CHURN_CELLS out), its contour broken by slow drifting noise so no cell shows.
	static constexpr float REFLECT_CHURN_FROM = 0.04f;	// Churn where the reflection starts to fade ...
	static constexpr float REFLECT_CHURN_TO = 0.5f;		// ... and where none is left.
	static constexpr float REFLECT_CHURN_BREAK = 0.32f;	// Churn added or taken by the break-up noise (either way half of it).
	static constexpr float REFLECT_CHURN_SCALE = 0.012f;	// Break-up noise wave number, per ground px (a swirl about two cells across).
	static constexpr float REFLECT_TOP_SOFT = 10.0f;		// A terrain face's image fades out over this many rows below its top edge (cliff and fall tops run along the cells).
	static constexpr int REFLECT_ROCK_REACH = 40;		// A rock painted in a water tile is mirrored at most this far below its diamond (pixels): rocks stand lower.
	static constexpr int REFLECT_COPY_HALF_W = 96;		// A unit gets a mirror copy when the screen within this many pixels either side ...
	static constexpr int REFLECT_COPY_TALL = 160;		// ... and from its ground row to this far below it (plus a flier's height) holds a reflecting surface.

	// The bed under shallow water ([Video] WaterDepth, fs_gputerrain.sc u_wdepth, waterdepthfield.h): it fades out within
	// BED_REACH cells of the bank, through the water's own lit brightness; rain takes BED_RAIN of it at full rain.
	static constexpr float BED_REACH = 1.25f;
	static constexpr float BED_RAIN = 0.6f;
	static constexpr float BED_DESERT[3] = { 0.50f, 0.44f, 0.31f };	// The desert environment: paler sand than the theatre's bed.
};

/*
 * Ground shading (docs/gpu_ground_shading.md), all look values in one place: relief lighting from
 * the tile art's own luminance, wind ripples on grass, a living look on the Firestorm Tiberium
 * ground, and large-scale tint variation with soil bleeding near water and Tiberium. Terrain pass
 * only (fs_gputerrain.sc), true-colour frames of the GPU world view only, under the weather grade,
 * lights, shroud and interface: every effect multiplies the lit art, except the Tiberium glow,
 * which is gated by the pixel's own lit brightness so it never shows under shroud. Render-only.
 * Each tile's ground class (below, from the theatre's tile sets and the tile's land type) travels
 * in the instance's surface code: kind = KIND_FIRST + class, plus its cell above the low six bits.
 */
enum GpuGroundClassId
{
	GROUND_NONE = 0,		// Water, pavement, roads, cliffs, shores, ramps, bridges, tunnels, extras: untouched.
	GROUND_CLEAR,			// The theatre's clear tile (bare brown dirt in the temperate theatre, not grass).
	GROUND_GREEN,			// Grass: the temperate Green tile set (GREEN01 and its variants, dark olive with tan flecks).
	GROUND_LAT_ROUGH,		// Clear / rough blend tiles.
	GROUND_LAT_SAND,		// Clear / sand blend tiles (in the snow theatre: rock blend).
	GROUND_LAT_GREEN,		// Grass / clear blend tiles (GLAT01 to 16): grass in part of the tile.
	GROUND_LAT_PAVE,		// Clear / pavement blend tiles (the pavement part is left alone).
	GROUND_ROUGH,			// Rough and cracked ground.
	GROUND_SAND,			// Sand.
	GROUND_ROCK,			// Rocky ground (snow theatre rock and grey tiles).
	GROUND_CRYSTAL,			// Firestorm crystal ground and its blend with clear.
	GROUND_SWAMP,			// Firestorm swampy ground and its blend with water; fs_gputerrain.sc keys its liquid goo look on this class number (11).
	GROUND_MOLD,			// Firestorm blue mold ground and its blend with clear; as above (12).
	GROUND_PLAIN,			// Other clear tiles (the temperate ground sets).
	GROUND_ICE,				// Whole ice tiles (the snow theatre's frozen lakes); fs_gputerrain.sc keys on this kind.
	GROUND_ICE_CRACKED,		// Cracked ice tiles.
	GROUND_CLASS_COUNT
};

struct GpuGroundClass
{
	float Relief;			// Relief shading strength, 0 off .. 1 (rough ground).
	float Grass;			// Share of the tile that is grass for the blade shading and wind ripples (0 none); the ground field's B channel.
	float GrassMasked;		// 1: the tile mixes grass with other ground, so the grass look follows the art's own greenness.
	float Plain;			// Plain ground: takes the large-scale tint and the soil bleeding (0 none).
	float Living;			// Firestorm Tiberium ground: wet sheen and slow glow (0 none).
	float GlowR, GlowG, GlowB;	// Glow colour of that ground.
};

struct GpuGroundLook
{
	static constexpr float KIND_FIRST = 2.0f;			// Surface kind of class 0 (water is 1, wet pavement 32). Class 0 itself is drawn for natural ground of no class: cliffs, rock slopes, the images over plain ground.
	static constexpr float PEAK_STRIP_KIND = 30.0f;		// Kind of the raised extra image of a high mountain massif piece (MountainSet place >= 49): light is painted, so no game sun shadow or self-shade.
	static constexpr float CRYSTAL_CLIFF_CODE = 34.0f;	// Surface kind of a Firestorm crystal cliff piece and its cliff face (shore is 33): its crystal goo glows at night.
	static constexpr float BRIDGE_PIECE_CODE = 35.0f;	// Kind of the extra image of a bridge head tile (deck edge, rail ends, abutment): the sun shadow takes it for no cliff face.
	static constexpr float WATER_PIECE_CODE = 48.0f;	// Added to the kind (0 or KIND_FIRST) of the diamond and extra image of a piece with water painted on it (gputerrain.cpp Water_Piece_Tile), with the run's ends (sunshadow.h Fall_Piece_Code: kinds 48 .. 63): the shader takes the face shade off its water and lightens shadows on it.
	static constexpr float SHORE_FALL_CODE = 37.0f;		// Kind of a shore diamond (SHORE_CODE) of such a piece, plus the run's ends (sunshadow.h Fall_Shore_Code: kinds 37 .. 44): shore water, and a water piece.

	static constexpr GpuGroundClass CLASSES[GROUND_CLASS_COUNT] = {
		//                 relief grass masked plain living  glow r    g     b
		/* NONE      */ { 0.00f, 0.0f, 0.0f, 0.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* CLEAR     */ { 0.35f, 0.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* GREEN     */ { 0.35f, 1.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* LAT_ROUGH */ { 0.60f, 0.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* LAT_SAND  */ { 0.45f, 0.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* LAT_GREEN */ { 0.40f, 0.9f, 1.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* LAT_PAVE  */ { 0.00f, 0.0f, 0.0f, 0.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* ROUGH     */ { 1.00f, 0.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* SAND      */ { 0.45f, 0.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* ROCK      */ { 0.90f, 0.0f, 0.0f, 0.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* CRYSTAL   */ { 0.50f, 0.0f, 0.0f, 0.0f, 0.55f, 0.32f, 1.00f, 0.52f },
		/* SWAMP     */ { 0.30f, 0.0f, 0.0f, 0.0f, 0.45f, 0.32f, 0.95f, 0.52f },
		/* MOLD      */ { 0.30f, 0.0f, 0.0f, 0.0f, 1.00f, 0.40f, 0.80f, 1.00f },
		/* PLAIN     */ { 0.35f, 0.0f, 0.0f, 1.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* ICE       */ { 0.30f, 0.0f, 0.0f, 0.0f, 0.00f, 0.0f, 0.0f, 0.0f },
		/* ICE_CRACK */ { 0.80f, 0.0f, 0.0f, 0.0f, 0.00f, 0.0f, 0.0f, 0.0f },
	};

	// Blended ground (fs_gputerrain.sc, Lat_*; docs/gpu_ground_shading.md, Blended ground): each family's smoothed
	// coverage (latblend.h, the fine field) is read at a map position bent by two octaves of noise fixed to the map.
	static constexpr float BLEND_WAVES = 0.45f;			// Waves per cell of the bend's first octave (a wave is a little over two cells).
	static constexpr float BLEND_SHIFT_BROAD = 0.30f;	// Cells, at the noise's rare peaks; a typical shift is a quarter of that.
	static constexpr float BLEND_SHIFT_MID = 0.12f;
	static constexpr float BLEND_OCTAVE_STEP = 2.3f;	// Wave number ratio between the two octaves.
	static constexpr float BLEND_BAND = 0.16f;			// Share difference over which two grounds cross-fade: a few pixels at a border.
	static constexpr float BLEND_NOISE = 0.45f;			// How far the blotch noise pushes a half share: the border is an irregular, blotchy fringe, not an even fade.
	static constexpr float BLEND_NOISE_WAVE = 13.0f;	// Pixels a wave of the blotch noise (round on the screen); its second octave is half as long.
	static constexpr float BLEND_NOISE_EDGE = 3.0f;		// How fast the push grows as a share leaves none or all: the blotches stay inside the fade.
	static constexpr float BLEND_FRINGE = 2.0f;			// How strongly the pieces' painted fringe tone is laid along a redrawn border (1: as measured, an average over the fringe).
	static constexpr float BLEND_FRINGE_SWING = 1.9f;	// How much the fringe comes and goes along the border (0: an even band).
	static constexpr float BLEND_FRINGE_WAVE = 11.0f;	// Pixels a wave of that.
	static constexpr float BLEND_ROUGH_TINT = 0.06f;	// Peak brightness swing of rough ground's slow tint (features several cells wide).
	static constexpr float BLEND_SOLID = 0.86f;			// Share above which a piece's pixel is its ground through and through (keeps its art away from the border).
	static constexpr float BLEND_DRIFT_CLEAR = 0.10f;	// Share by which a ground's tone moves toward the mean tone of the earth round it, at a border only.
	static constexpr float BLEND_DRIFT_SAND = 0.12f;
	static constexpr float BLEND_DRIFT_ROUGH = 0.15f;
	static constexpr int BLEND_ROWS_PER_FRAME = 4;		// Rows of the map checked for changed ground tiles each frame.
	static constexpr float BLEND_TINT_MID = 0.04f;		// Peak brightness swing of the tint's extra octave (features a few cells wide).

	// Ground variation (fs_gputerrain.sc "6. Ground variation", docs/gpu_ground_shading.md, Ground variation). Every
	// term is hashed from the map's seed and the cell position: no time, no simulation random numbers.
	static constexpr float VAR_MACRO_NEAR = 1.0f / 36.0f;	// Macro noise, first octave: wave number per cell (features of tens of cells).
	static constexpr float VAR_MACRO_FAR = 1.0f / 210.0f;	// Second octave: hundreds of cells.
	static constexpr float VAR_MACRO_FAR_SHARE = 0.55f;		// Weight of the second octave against the first.
	static constexpr float VAR_SNOW_SCALE = 0.35f;			// Macro and detail strength in the snow theatre.
	static constexpr float VAR_SEED_RANGE = 400.0f;			// The map seed shifts the noise window by up to this many cells.
	static constexpr float VAR_DETAIL_CELLS = 4.0f;			// Cells per repeat of the detail texture (the stochastic blend hides it).
	static constexpr float VAR_SCATTER_CELLS = 2.0f;		// Scatter grid: sub-cells per cell along each axis.
	static constexpr float VAR_SCATTER_FADE_LO = 0.55f;		// Scatter fades out where the ground field's plain share falls from this ...
	static constexpr float VAR_SCATTER_FADE_HI = 0.95f;		// ... to this (roads, pavement, cliffs and other ground nearby).
	static constexpr float VAR_SCATTER_AO = 0.12f;			// ... and where the ambient darkening field (structures, cliff feet) reaches this.
	static constexpr float VAR_SCATTER_SOFT = 0.045f;		// Decal edge softness in cells.
	static constexpr float VAR_WEAR = 0.07f;				// Context tint: wear beside pavement and roads (brightness, grey and dry).
	static constexpr float VAR_WEAR_SAT = 0.10f;			// ... its desaturation.
	static constexpr float VAR_FOOT_DARKEN = 0.07f;			// Context tint: darker at a cliff's foot ...
	static constexpr float VAR_FOOT_SAT = 0.08f;			// ... and more saturated (damp).
	static constexpr float VAR_FOOT_REACH = 0.5f;			// Share of the pixel's four nearest cells that are cliff tops at which the foot effect is full.
	static constexpr float VAR_FIELD_RANGE = 0.2f;			// The macro drift that the ends of a byte of the ground field's second square stand for (at least GroundVar::MACRO_PEAK times every class's Bright, Sat and Hue).

	enum VarScatterKind { SCATTER_NONE = 0, SCATTER_PEBBLES, SCATTER_TUFTS, SCATTER_CRACKS, SCATTER_DRIFT };

	struct VarClass
	{
		float Bright, Sat, Hue;		// Macro swing: brightness (+/- share), saturation (+/- share), hue (+/- radians).
		float Detail;				// Detail layer swing (+/- share of the lit colour).
		float DetailW[4];			// Weights of the detail texture's channels (fine grain, blotches, gravel, fibres).
		float Scatter;				// Decal density, share of scatter sub-cells that hold one.
		int ScatterKind;			// VarScatterKind (the snow theatre draws drift lines in place of pebbles).
	};

	static constexpr VarClass VAR[GROUND_CLASS_COUNT] = {
		//             bright  sat    hue    detail  grain blot  grav  fibre  scatter kind
		/* NONE      */ { 0.00f, 0.00f, 0.00f, 0.00f, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
		/* CLEAR     */ { 0.050f, 0.10f, 0.030f, 0.050f, { 0.6f, 0.7f, 0.2f, 0.0f }, 0.07f, SCATTER_PEBBLES },
		/* GREEN     */ { 0.050f, 0.12f, 0.050f, 0.050f, { 0.7f, 0.6f, 0.0f, 0.3f }, 0.09f, SCATTER_TUFTS },
		/* LAT_ROUGH */ { 0.050f, 0.08f, 0.030f, 0.050f, { 0.5f, 0.5f, 0.5f, 0.3f }, 0.07f, SCATTER_PEBBLES },
		/* LAT_SAND  */ { 0.050f, 0.08f, 0.025f, 0.045f, { 0.7f, 0.5f, 0.2f, 0.0f }, 0.06f, SCATTER_DRIFT },
		/* LAT_GREEN */ { 0.050f, 0.12f, 0.040f, 0.050f, { 0.7f, 0.6f, 0.0f, 0.3f }, 0.08f, SCATTER_TUFTS },
		/* LAT_PAVE  */ { 0.000f, 0.00f, 0.000f, 0.000f, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
		/* ROUGH     */ { 0.060f, 0.08f, 0.030f, 0.055f, { 0.4f, 0.4f, 0.7f, 0.5f }, 0.08f, SCATTER_CRACKS },
		/* SAND      */ { 0.050f, 0.08f, 0.025f, 0.045f, { 0.8f, 0.5f, 0.1f, 0.0f }, 0.06f, SCATTER_DRIFT },
		/* ROCK      */ { 0.040f, 0.05f, 0.020f, 0.050f, { 0.4f, 0.4f, 0.6f, 0.5f }, 0.05f, SCATTER_PEBBLES },
		/* CRYSTAL   */ { 0.025f, 0.03f, 0.000f, 0.025f, { 0.6f, 0.6f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
		/* SWAMP     */ { 0.025f, 0.03f, 0.000f, 0.025f, { 0.6f, 0.6f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
		/* MOLD      */ { 0.025f, 0.03f, 0.000f, 0.025f, { 0.6f, 0.6f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
		/* PLAIN     */ { 0.050f, 0.10f, 0.030f, 0.050f, { 0.6f, 0.7f, 0.2f, 0.0f }, 0.07f, SCATTER_PEBBLES },
		/* ICE       */ { 0.020f, 0.03f, 0.010f, 0.000f, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
		/* ICE_CRACK */ { 0.020f, 0.03f, 0.010f, 0.000f, { 0.0f, 0.0f, 0.0f, 0.0f }, 0.00f, SCATTER_NONE },
	};

	// 1. Relief lighting. The tile art's luminance is a height hint; its slope (central differences
	// over one art pixel, relative to the local mean) is dotted with a fixed light direction.
	static constexpr float RELIEF_GAIN = 0.30f;			// Shade per unit of relative slope, times the class strength.
	static constexpr float RELIEF_MAX = 0.10f;			// Largest swing of the shade (+/- share of the lit colour).
	static constexpr float RELIEF_LIGHT_X = 0.55f;		// Direction toward the light on the ground (x right, y toward the viewer): up and left,
	static constexpr float RELIEF_LIGHT_Y = 0.83f;		// as the water's slope shading (magnitudes; the signs are in the shader).
	static constexpr float RELIEF_Y_SQUASH = 0.5f;		// Art pixels are twice as tall on the ground as they are on screen.

	// 2. Grass wind ripples: bands travelling with the director's wind, gusts, crest shimmer.
	static constexpr float GRASS_WAVE = 0.022f;			// Band wave number, radians per ground px (bands about 285 px apart).
	static constexpr float GRASS_SPEED = 0.020f;		// Band speed, radians per game frame (about 14 ground px per second at 15 frames/s).
	static constexpr float GRASS_AMP = 0.045f;			// Brightness swing of the bands (+/-), at full gust.
	static constexpr float GRASS_GUST_SCALE = 0.0045f;	// Gust patch wave number per ground px (patches about 220 px).
	static constexpr float GRASS_WARP = 2.2f;			// How far noise bends the band lines (radians).
	static constexpr float GRASS_STORM_AMP = 1.2f;		// The swing is this much larger in a full storm ...
	static constexpr float GRASS_STORM_SPEED = 0.8f;	// ... and the bands this much faster.
	static constexpr float SHIMMER_SCALE = 0.30f;		// Crest shimmer wave number per ground px (features about 3 px).
	static constexpr float SHIMMER_SPEED = 0.020f;		// Its drift, noise units per game frame.
	static constexpr float SHIMMER_AMP = 0.030f;		// Its swing in the crests.
	static constexpr float GREEN_LO = 0.10f;			// Masked tiles: greenness (green over the larger of red and blue, relative to luminance) where grass starts ...
	static constexpr float GREEN_HI = 0.28f;			// ... and where it is full.

	// 2b. Grass blades (GROUND_GREEN and GROUND_LAT_GREEN only; fs_gputerrain.sc u_grass[4]). Everything is derived from
	// the tile's own pixels: the same four-neighbour luminance slope the relief uses, so it faces the same light.
	static constexpr float BLADE_SWAY_PX = 0.95f;		// Sway: the art moves up to one pixel along the wind in the gust crests (0 in calm air).
	static constexpr float BLADE_SWAY_VARY = 0.55f;		// How far a per-tuft noise offsets each tuft's phase, so crest edges are not straight lines.
	static constexpr float BLADE_SHEEN = 0.13f;			// Sheen added on blades facing the light, times the pixel's own luminance.
	static constexpr float BLADE_SHEEN_LO = 0.10f;		// Relative slope toward the light where the sheen starts ...
	static constexpr float BLADE_SHEEN_HI = 0.55f;		// ... and where it is full.
	static constexpr float BLADE_SHEEN_NIGHT = 0.75f;	// Share of the sheen lost at full night.
	static constexpr float BLADE_DEPTH = 0.14f;			// Tuft depth: darker between tufts (the art's own dark pixels), a little lighter on crests.
	static constexpr float BLADE_DEPTH_MAX = 0.10f;		// Largest depth swing (+/-).
	static constexpr float BLADE_CREST = 0.35f;			// Crest lift as a share of the cavity darkening.
	static constexpr float BLADE_WET_DARKEN = 0.12f;	// Wet grass: this much darker at full wetness ...
	static constexpr float BLADE_WET_SATURATE = 0.16f;	// ... this much more saturated ...
	static constexpr float BLADE_WET_SHEEN = 1.1f;		// ... with this much more sheen (wet blades gloss) ...
	static constexpr float BLADE_WET_SWAY = 0.5f;		// ... and this share of the sway lost (heavy blades).
	static constexpr float BLADE_STORM_SWAY = 0.6f;		// More sway in a full storm.

	// 2c. Grass clumps (grass_common.sh, fs_gputerrain.sc u_grass[4..6]; the blade layer, gpugrass.h, reads the same clumps).
	static constexpr float CLUMP_SIZE = 13.0f;			// Ground px between clump centres (a tuft about 13 px wide and 6 px tall on screen); 0 turns clumps off.
	static constexpr float CLUMP_OUTWARD = 0.9f;		// Lean outward from the clump's centre, per clump unit of offset.
	static constexpr float CLUMP_OWN = 0.6f;			// Each clump's own slant (+/- half of this).
	static constexpr float CLUMP_WIND = 0.45f;			// The wind's push on the lean in calm air, rising to about twice that in a band's crest.
	static constexpr float CLUMP_LIGHT = 0.12f;			// Largest lit / shaded swing of a tuft (+/- share of the lit colour).
	static constexpr float CLUMP_GAP = 0.10f;			// Darkening in the gaps between tufts.
	static constexpr float CLUMP_PHASE = 1.4f;			// Spread of the wind band's phase between clumps (radians): neighbours move a little out of step.
	static constexpr float CLUMP_STORM = 0.8f;			// More push in a full storm.
	static constexpr float CLUMP_DRY_SHARE = 0.18f;		// Share of clumps that are drier ...
	static constexpr float CLUMP_DRY = 0.16f;			// ... and how far they turn yellow-olive (red up 0.55 x, blue down 1 x this).
	static constexpr float CLUMP_WILT = 0.8f;			// Extra dryness next to Tiberium (the ground field's Tiberium proximity).
	static constexpr float CLUMP_BACKLIT = 0.10f;		// Warm rim on tufts leaning away from a low sun (dawn and dusk, none at night).

	// 3. Firestorm Tiberium ground: a slow wet sheen and an internal glow that pulses unevenly.
	static constexpr float LIVE_SHEEN = 0.10f;			// Sky sheen added, times the pixel's own luminance.
	static constexpr float LIVE_SHEEN_SCALE = 0.012f;	// Sheen patch wave number per ground px.
	static constexpr float LIVE_SHEEN_SPEED = 0.004f;	// Sheen patch drift, noise units per game frame.
	static constexpr float LIVE_DARKEN = 0.05f;			// The ground is this much darker (wet) ...
	static constexpr float LIVE_SATURATE = 0.12f;		// ... and this much more saturated.
	static constexpr float LIVE_GLOW = 0.040f;			// Glow added at full pulse and full night (share of white).
	static constexpr float LIVE_GLOW_DAY = 0.40f;		// Share of it kept in full daylight.
	static constexpr float LIVE_PULSE_SPEED = 0.0035f;	// Pulse drift, noise units per game frame (a swell about 1 min).
	static constexpr float LIVE_PULSE_SCALE = 0.010f;	// Pulse patch wave number per ground px (patches about 100 px).
	static constexpr float LIVE_VIS_LO = 0.020f;		// The glow is gated by the pixel's lit luminance: nothing below this (shroud) ...
	static constexpr float LIVE_VIS_HI = 0.080f;		// ... and all of it above this.

	// 4. Large-scale tint variation (plain ground only). A second, broader layer at about 2400 px
	// (fs_gputerrain.sc, 0.29 x the wave number, 0.6 x the swing) breaks the repeat over whole fields.
	static constexpr float TINT_SCALE = 0.0014f;		// Noise wave number per ground px (features about 700 px, about 20 cells).
	static constexpr float TINT_BRIGHT = 0.09f;			// Peak brightness swing (+/-; typical about half of it).
	static constexpr float TINT_WARM = 0.030f;			// Peak warm / cool swing (red up and blue down, or the reverse).
	static constexpr float TINT_DRIFT = 0.00003f;		// Drift, noise units per game frame (a shift of one feature in about 40 min at 15 frames/s).

	// Bleeding near features (plain ground only; per-cell maps like the water's).
	static constexpr float DAMP_DARKEN = 0.08f;			// Soil beside water: this much darker at the shore ...
	static constexpr float DAMP_SATURATE = 0.08f;		// ... and this much more saturated.
	static constexpr float DAMP_NEAR = 0.7f;			// Full dampness out to this many cells from water ...
	static constexpr float DAMP_FAR = 2.4f;				// ... none from here.
	// Dew and dust of the atmosphere options on open ground (plain ground only; atmosfeatures.h Dew_Wet, Dust_Film).
	static constexpr float FILM_DEW_DARKEN = 0.16f;		// Dew at 1: the ground this much darker ...
	static constexpr float FILM_DEW_SATURATE = 0.14f;	// ... and this much more saturated.
	static constexpr float FILM_DUST_SHARE = 0.35f;		// Dust at 1: this share toward the dust's colour ...
	static constexpr float FILM_DUST_LIFT = 1.08f;		// ... taken at the ground's own brightness times this.
	static constexpr float TIB_REACH = 3.0f;			// Tiberium and veins: the sickly look reaches this many cells.
	static constexpr float TIB_DESATURATE = 0.22f;		// Share of colour lost beside Tiberium (full at the Tiberium).
	static constexpr float TIB_DARKEN = 0.04f;			// And this much darker.
	static constexpr float TIB_SICK_R = 1.00f, TIB_SICK_G = 1.00f, TIB_SICK_B = 0.92f;	// Slight yellow-grey cast.
	static constexpr int TIB_ROWS_PER_FRAME = 32;		// Rows of the map checked for Tiberium changes each frame.
	static constexpr int TIB_MIN_FRAMES = 6;			// Fewest frames between two rebuilds of the Tiberium field.

	// 5. Ice (GROUND_ICE, GROUND_ICE_CRACKED; fs_gputerrain.sc u_ice[3]).
	static constexpr float ICE_SHEEN = 0.08f;			// Moving highlight band, times the pixel's own luminance.
	static constexpr float ICE_SHEEN_SCALE = 0.010f;	// Band wave number per ground px.
	static constexpr float ICE_SHEEN_SPEED = 0.004f;	// Band drift, per game frame of the ground clock.
	static constexpr float ICE_SHEEN_STORM = 0.45f;		// Extra sheen share in a full storm (wet ice).
	static constexpr float ICE_TINT = 0.42f;			// Share of the blue-green subsurface tint at full thickness.
	static constexpr float ICE_TINT_SCALE = 0.004f;		// Thickness noise wave number per ground px.
	static constexpr float ICE_RIPPLE = 0.045f;			// Dark-blue ripple of the water below.
	static constexpr float ICE_RIPPLE_SCALE = 0.05f;	// Its wave number per ground px.
	static constexpr float ICE_GLINT = 0.28f;			// Hairline highlight along the art's crack lines (cracked tiles).
	static constexpr float ICE_CRAQUELURE = 0.055f;		// Fine dark ridges on whole ice.
	static constexpr float ICE_CRACK_TINT = 1.15f;		// Cracked tiles deepen the cold water tint ...
	static constexpr float ICE_CRACK_RIPPLE = 3.2f;		// ... and show this multiple of the ripple.
};

struct GpuShelfPacker
{
	int Width = 0;
	int Height = 0;
	int Padding = 1;
	int CursorX = 0;
	int CursorY = 0;
	int RowHeight = 0;

	inline void Init(int w, int h, int padding = 1)
	{
		Width = w;
		Height = h;
		Padding = padding;
		Reset();
	}

	inline void Reset(void)
	{
		CursorX = 0;
		CursorY = 0;
		RowHeight = 0;
	}

	inline bool Alloc(int w, int h, int & out_x, int & out_y)
	{
		if (w <= 0 || h <= 0 || w > Width || h > Height) {
			return false;
		}
		if (CursorX + w > Width) {
			CursorX = 0;
			CursorY += RowHeight + Padding;
			RowHeight = 0;
		}
		if (CursorY + h > Height) {
			return false;
		}
		out_x = CursorX;
		out_y = CursorY;
		CursorX += w + Padding;
		RowHeight = std::max(RowHeight, h);
		return true;
	}
};

inline uint32_t GpuTerrain_Rgb565_To_Bgra8(uint16_t color565)
{
	uint32_t const r5 = (uint32_t(color565) >> 11) & 0x1Fu;
	uint32_t const g6 = (uint32_t(color565) >> 5) & 0x3Fu;
	uint32_t const b5 = uint32_t(color565) & 0x1Fu;
	uint32_t const r8 = (r5 << 3) | (r5 >> 2);
	uint32_t const g8 = (g6 << 2) | (g6 >> 4);
	uint32_t const b8 = (b5 << 3) | (b5 >> 2);
	return (0xFF000000u | (r8 << 16) | (g8 << 8) | b8);
}

inline uint16_t GpuTerrain_Bgra8_To_Rgb565(uint32_t bgra8)
{
	uint32_t const b8 = bgra8 & 0xFFu;
	uint32_t const g8 = (bgra8 >> 8) & 0xFFu;
	uint32_t const r8 = (bgra8 >> 16) & 0xFFu;
	uint32_t const r5 = (r8 >> 3) & 0x1Fu;
	uint32_t const g6 = (g8 >> 2) & 0x3Fu;
	uint32_t const b5 = (b8 >> 3) & 0x1Fu;
	return static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
}

inline int GpuTerrain_Compute_Shade(int brightness)
{
	return std::clamp((261 * std::clamp(brightness, 0, 2000)) >> 11, 0, 254);
}

inline uint16_t GpuTerrain_Compute_Base_Depth(int drawpoint_y, int set_height, int cell_height, int scroll_offset = 0x8000)
{
	return uint16_t((uint16_t)scroll_offset - drawpoint_y - set_height + (cell_height * set_height) / -2);
}

inline int GpuTerrain_Quantize_Light(float rt_light)
{
	return std::clamp(static_cast<int>(std::floor(rt_light * 127.0f + 0.5f)), 0, 255);
}

inline void GpuTerrain_Unpack_Diamond_Rg8(uint8_t const * src_576, uint8_t * dst_48x24_rg8)
{
	uint8_t const * src = src_576;
	for (int y = 0; y < 24; ++y) {
		int half = 0;
		if (y <= 11) {
			half = 2 * (y + 1);
		} else if (y <= 22) {
			half = 2 * (23 - y);
		}
		int const min_x = 24 - half;
		int const max_x = 24 + half;
		for (int x = 0; x < 48; ++x) {
			size_t const idx = (size_t(y) * 48u + size_t(x)) * 2u;
			if (x >= min_x && x < max_x) {
				uint8_t const px = (src != nullptr) ? *src++ : 0;
				dst_48x24_rg8[idx + 0] = px;
				dst_48x24_rg8[idx + 1] = 255;
			} else {
				dst_48x24_rg8[idx + 0] = 0;
				dst_48x24_rg8[idx + 1] = 0;
			}
		}
	}
}

inline void GpuTerrain_Unpack_Diamond_Z8(uint8_t const * src_576, uint8_t * dst_48x24_r8)
{
	uint8_t const * src = src_576;
	for (int y = 0; y < 24; ++y) {
		int half = 0;
		if (y <= 11) {
			half = 2 * (y + 1);
		} else if (y <= 22) {
			half = 2 * (23 - y);
		}
		int const min_x = 24 - half;
		int const max_x = 24 + half;
		for (int x = 0; x < 48; ++x) {
			dst_48x24_r8[size_t(y) * 48u + size_t(x)] = (x >= min_x && x < max_x) ? ((src != nullptr) ? *src++ : 0) : 0;
		}
	}
}

inline void GpuTerrain_Unpack_Extra_Rg8(uint8_t const * src, int width, int height, uint8_t * dst_rg8)
{
	if (src == nullptr || dst_rg8 == nullptr || width <= 0 || height <= 0) {
		return;
	}
	size_t const count = size_t(width) * size_t(height);
	for (size_t i = 0; i < count; ++i) {
		uint8_t const px = src[i];
		dst_rg8[i * 2u + 0] = (px != 0) ? px : 0;
		dst_rg8[i * 2u + 1] = (px != 0) ? 255 : 0;
	}
}

/// Unpacks a 576 byte diamond and its depth bytes into a 48x24 RG8 block: R is the palette
/// index, G the tile's Z byte (0 when the tile has none). Pixels outside the diamond are 0; the
/// shader decides coverage from the diamond shape itself, since index 0 inside it is drawn.
inline void GpuTerrain_Unpack_Diamond_Index_Z(uint8_t const * src_576, uint8_t const * z_576, uint8_t * dst_48x24_rg8)
{
	uint8_t const * src = src_576;
	uint8_t const * zsrc = z_576;
	for (int y = 0; y < 24; ++y) {
		int half = 0;
		if (y <= 11) {
			half = 2 * (y + 1);
		} else if (y <= 22) {
			half = 2 * (23 - y);
		}
		int const min_x = 24 - half;
		int const max_x = 24 + half;
		for (int x = 0; x < 48; ++x) {
			size_t const idx = (size_t(y) * 48u + size_t(x)) * 2u;
			if (x >= min_x && x < max_x) {
				dst_48x24_rg8[idx + 0] = (src != nullptr) ? *src++ : 0;
				dst_48x24_rg8[idx + 1] = (zsrc != nullptr) ? *zsrc++ : 0;
			} else {
				dst_48x24_rg8[idx + 0] = 0;
				dst_48x24_rg8[idx + 1] = 0;
			}
		}
	}
}

/// Interleaves an extra image and its depth bytes into RG8: R is the palette index (0 is
/// transparent, as in Draw_Tile), G the Z byte (0 when there is none).
inline void GpuTerrain_Unpack_Extra_Index_Z(uint8_t const * src, uint8_t const * zsrc, int width, int height, uint8_t * dst_rg8)
{
	if (src == nullptr || dst_rg8 == nullptr || width <= 0 || height <= 0) {
		return;
	}
	size_t const count = size_t(width) * size_t(height);
	for (size_t i = 0; i < count; ++i) {
		dst_rg8[i * 2u + 0] = src[i];
		dst_rg8[i * 2u + 1] = (zsrc != nullptr) ? zsrc[i] : 0;
	}
}

/// Lays an unpacked extra image (RG8 as GpuTerrain_Unpack_Extra_Index_Z leaves it) flat on its cell's ground: each
/// row's Z byte becomes that of flat ground at the row, set_height - 1 - row, the row counted on the cell (top_row is
/// ExtraY - Y), as a flat diamond's bytes are. A paved road end's extra image is the rounded end of the road lying
/// beside its diamond, but its bytes put it up to eight rows nearer than the ground, and a structure's bib (drawn one
/// row above the ground) lost to it where it lies on the bib.
inline void GpuTerrain_Flatten_Extra_Z(uint8_t * rg8, int width, int height, int top_row, int set_height)
{
	if (rg8 == nullptr || width <= 0 || height <= 0) {
		return;
	}
	for (int ry = 0; ry < height; ++ry) {
		int const z = set_height - 1 - (top_row + ry);
		uint8_t const zb = uint8_t((z < 0) ? 0 : ((z > 255) ? 255 : z));
		for (int rx = 0; rx < width; ++rx) {
			rg8[(size_t(ry) * size_t(width) + size_t(rx)) * 2u + 1u] = zb;
		}
	}
}

bool GpuTerrain_Init(void);
void GpuTerrain_Shutdown(void);
bool GpuTerrain_Is_Available(void);
// Diagnostic ground view for the benchmark harness (fs_gputerrain.sc, the debug view at the end of main): 0 off.
void GpuTerrain_Set_Debug_View(int mode);
// Bench only: replaces the blend constants in the order of fs_gputerrain.sc u_latBlend, from [0].y on (up to 23 values).
void GpuTerrain_Set_Blend_Tuning(float const * values, int count);
void GpuTerrain_Invalidate_Drawers(void);
void GpuTerrain_Invalidate_Theater(void);
// Starts HD terrain sheet loading and tile read-ahead during scenario/save load before Frame 1. Main thread only.
void GpuTerrain_Start_Read_Ahead(void);
void GpuTerrain_On_Tile_Loaded(int tile_index);
void GpuTerrain_Prepare_Tactical(GpuTerrainView const & view);
struct FpsViewState;
struct FpsFrustum;
struct GpuFpsTerrainData;
void GpuTerrain_Prepare_Fps(FpsViewState const & state, FpsFrustum const & frustum, GpuTerrainView const & view);
bool GpuTerrain_Get_Fps_Data(GpuFpsTerrainData & out);
/// Forgets every per-cell field and its texture: their side has changed (GpuField_Follow_Map).
void GpuTerrain_Drop_Fields(void);
// The frame's wet pavement wetness (0: dry, nothing carries the wet pavement mark), as GpuTerrain_Prepare_Tactical took it.
float GpuTerrain_Pave_Wet(void);
// The frame's sun shadow on the ground (docs/gpu_lighting.md section 27); off clears it. Taken by the next ground draw.
void GpuTerrain_Set_Sun_Shadow(SunShadow::State const & state);
// True while the ground draw casts the cliffs' shadows itself, so the stock cliff shadow shapes must not be drawn as well.
bool GpuTerrain_Sun_Shadow_Casts(void);
// The ground heights the sun shadow is cast from, one a cell (GPU_LIGHT_OCC_W by GPU_LIGHT_OCC_H, leptons x GPU_LIGHT_OCC_SCALE), kept by the light pass: its ground map with the mountains' rock on it (rockrise.h), marked there with RockRise::MARK.
uint16_t * GpuTerrain_Sun_Relief(void);
// Those heights changed somewhere in cells [x0, x1) x [y0, y1): the sun shadow's maps follow the cells that differ (sunshadow.h Ground); with the shadow off they wait until it is used.
void GpuTerrain_Sun_Ground_Changed(int x0, int y0, int x1, int y1);
// Cell (x, y) carries the deck of an intact elevated span (road or rail) whose top is `top` leptons high, or none (0); revealed cells only. thin: mark bit 0 for thin suspension deck slabs (70 leptons). The sun shadow's maps take it within their frame budget.
void GpuTerrain_Sun_Deck(int x, int y, int top, bool thin = false);
// Every deck is about to be given again (a new map or a loaded game): a deck not given again goes.
void GpuTerrain_Sun_Decks_Reset(void);
// The sun shadow's fine height map and cell heights as the CPU holds them; false while there are none.
bool GpuTerrain_Sun_Fine(SunShadow::Fine & fine);
// Monotonic revision bumped whenever sun-shadow terrain/deck heights change.
uint32_t GpuTerrain_Sun_Height_Revision(void);
// Monotonic revision bumped whenever terrain heights, tiles, ice, or soft-terrain deformation change.
uint32_t GpuTerrain_Ground_Change_Revision(void);
// Read-only accessor to the terrain sun-shadow fine heightfield texture and uniforms for 3D cliff shadow receiving.
bool GpuTerrain_Get_Sun_Occ(uint16_t & tex_idx, float (&sun_params)[16], float (&sun_page)[4]);
// Read-only accessor to the live theater clear-ground mean RGB albedo (.xyz) and snow flag (.w: 1 dry, 2 snow) for 3D cliff earth wrapping.
void GpuTerrain_Get_Ground_Tone(float (&tone)[4]);
bool GpuTerrain_Want_Compare(int frame);
void GpuTerrain_Capture_Cpu_Compare(int frame, Surface & cpu_terrain_surface);
void GpuTerrain_Submit_Shadow(uint16_t view_waves, uint16_t view_light, uint16_t view_world, uint16_t view_objects, uint16_t view_readback);
// The frame's recording is over (GScreenClass::Render, before its present): its sprites are
// emitted now, while what they point at is alive (gpusprite.h, record lifetime).
void GpuTerrain_End_Recording(void);
void GpuTerrain_On_Frame_End(uint32_t completed_frame);

/*
 * Stage 5, first slice: the GPU world view. While it is on, the terrain, light and sprite passes
 * run on every frame (not only on compare frames) and the backend shows the world target inside
 * the tactical rectangle instead of the CPU composite. Render-only: nothing here touches
 * simulation state, saves or network sync. It is the only world renderer: inactive only when
 * the terrain or sprite pass failed to start, and then the game exits (video.cpp).
 */
bool GpuTerrain_World_View_Active(void);
int GpuTerrain_Cliff_Stage(int x, int y);

// The world colour target, if it holds a finished frame drawn for the view (the last prepared
// tactical frame was drawn with the view on). tex_idx is a bgfx texture index; width/height are
// always the logical 1x tactical dimensions. GpuTerrain_Get_World_Supersample returns the native
// HD world supersample factor (1, 2 or 4) of _RtWorldColor/_RtWorldDepth/_RtWorldGeom.
bool GpuTerrain_Get_World_Texture(uint16_t * tex_idx, int * width, int * height);
int GpuTerrain_Get_World_Supersample(void);

/*
 * Layered water (docs/gpu_water_stealth.md section 3). The water uniform block of the last
 * prepared frame (64 floats, layout in shaders/fs_gputerrain.sc u_water; [0].w = 0 when the
 * water is off), shared with the light pass so every pass sees the same moving surface; and the
 * per-cell water field texture (2N x 3N RGBA8, gpufield.h: two fields side by side, the surf's below them: shore distance, waterfall churn, mist proximity,
 * crater puddles; current, body class, body shape; water_common.sh WATER_FIELD_UV), false when the water is off this frame. Render-only.
 */
void GpuTerrain_Water_Params(float * out64);

// The sea state for the light pass (fs_worldlight.sc u_wlSea): 16 floats, all 0 when the water treatment is off.
void GpuTerrain_Sea_Params(float * out16);
bool GpuTerrain_Get_Water_Field(uint16_t * idx);
/// Does the cell's own tile paint water, whatever stands on it?
bool GpuTerrain_Cell_Is_Water(CellClass const & cell);
/// Does this waterfall cell lie behind or under a dam that stands (as far as the player has seen)?
bool GpuTerrain_Fall_Is_Dammed(int cell_x, int cell_y);
// The fine water depth (cells from the bank) at a map position in leptons: 0 on a bank or dry ground, -1 when the field is
// off or not built (docs/gpu_water_stealth.md section 3.19). Render-only; game thread.
float GpuTerrain_Water_Depth_At(int lepton_x, int lepton_y);
// The share of water the ground's own picture shows at a map position in leptons, shore pieces included: above 0.5 water, -1 when
// not known. Render-only; game thread.
float GpuTerrain_Water_Share_At(int lepton_x, int lepton_y);

// Soft terrain (softterrain.h): render-only queries for unit/prop grounding and CliffFX ghost handoff.
bool GpuTerrain_Soft_Mesh_Active(void);
bool GpuTerrain_Soft_Cell_Meshed(int cell_x, int cell_y);
float GpuTerrain_Soft_Delta_Levels(int lepton_x, int lepton_y);
// The height of the smoothed surface itself, in levels, in a cell that is meshed.
float GpuTerrain_Soft_Levels(int lepton_x, int lepton_y);
// The same at the 5 x 5 corners it is drawn with, row by row.
void GpuTerrain_Soft_Cell_Levels(int cell_x, int cell_y, float levels[25]);
bool GpuTerrain_Soft_Residual_Grad(int lepton_x, int lepton_y, float & out_dhx, float & out_dhy);


/*
 * Water effects drawn over the shown world (docs/gpu_water_stealth.md sections 3.6 to 3.8), in
 * the presenter's world view (frame pixels, world target at origin_x / origin_y, cut to pieces):
 * stage 0, before the light pass: rain puddles in craters; stage 1, after it: mist over and near
 * water and the mist at waterfall feet. Nothing is drawn when there is nothing to draw.
 */
struct GpuPostRect;
void GpuTerrain_Submit_Water_Fx(int stage, uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count);

// The world depth target (same size as the colour target), under the same conditions, when it
// can be sampled (z-buffer units / 65535, cleared to 1.0). Render-only (the weather layer's
// per-pixel occlusion test); nothing reads it back.
bool GpuTerrain_Get_World_Depth(uint16_t * idx);

// Attach only the world colour, for effects that sample the world depth.
bool GpuTerrain_Bind_Effects(uint16_t view);
bool GpuTerrain_World_Depth_Sampleable(void);
uint16_t GpuTerrain_World_Depth_Index(void);	// The depth target the world is drawn with this frame, before the world is ready to show.

// The partial G-buffer (gpumaterial.h layout; docs/gpu_material_maps.md), under the same
// conditions, when it exists. Render-only: the light pass samples it; nothing reads it back.
bool GpuTerrain_Get_World_Geom(uint16_t * idx);

// How much of its own light changed growth shows now, 0 .. 1 (growthlight.h).
float GpuTerrain_Growth_Light(void);

// Has the theatre light maps, and has any picture of a tile type (IsometricTileTypes index) one?
bool GpuTerrain_Has_Growth_Light(void);
bool GpuTerrain_Tile_Shines(int type);

/// Reads the light maps of a theatre's things (glow_things.hdp). False: it has none.
namespace MotionMap { class Pack; }
bool GpuTerrain_Read_Light_Of_Things(int theater, MotionMap::Pack & pack);

/// Unpacks a zlib stream (MotionMap::Pack::UnpackFunction): the bytes written, below 0 when it is broken.
int GpuTerrain_Inflate(char * to, int size, char const * from, int from_size);
struct GpuReflectTopFade
{
	float ShownTopPx = 0.0f;
	float FadePx = GpuWaterLook::REFLECT_FADE_TOP;
};

/// Top-edge reflection fade parameters in tactical-target space for the shown camera viewport.
inline GpuReflectTopFade GpuWater_Reflect_Top_Fade(float shown_y, int tact_y, float zoom, float base_fade_top = GpuWaterLook::REFLECT_FADE_TOP)
{
	GpuReflectTopFade r;
	r.ShownTopPx = std::max(0.0f, shown_y - static_cast<float>(tact_y));
	r.FadePx = std::max(base_fade_top / std::max(zoom, 1.0f), 8.0f);
	return r;
}

/// Checks whether a tactical-relative mirror box [x0, x1) x [y0, y1) in the current view (new_w x new_h)
/// overlaps marked reflecting/puddle blocks from the previous prepared view (old_w x old_h, shifted by dx, dy).
/// Conservatively returns true across view dimension changes or full camera jumps so mirror copies are not
/// dropped before GpuTerrain_Prepare_Tactical rebuilds the blocks for the new view.
inline bool GpuTerrain_Mirror_Near_In_Blocks(
	ScreenBlocks::Grid const & reflect_blocks,
	bool check_puddles,
	ScreenBlocks::Grid const & puddle_blocks,
	int old_w,
	int old_h,
	int new_w,
	int new_h,
	int dx,
	int dy,
	int x0,
	int y0,
	int x1,
	int y1)
{
	if (x1 <= x0 || y1 <= y0) {
		return false;
	}
	if (old_w <= 0 || old_h <= 0 || new_w != old_w || new_h != old_h) {
		return true;
	}
	x0 += dx;
	x1 += dx;
	y0 += dy;
	y1 += dy;
	if (x1 <= 0 || y1 <= 0 || x0 >= old_w || y0 >= old_h) {
		return true;
	}
	if (reflect_blocks.Any(x0, y0, x1, y1)) {
		return true;
	}
	return check_puddles && puddle_blocks.Any(x0, y0, x1, y1);
}

// Reflections: may a mirror image lying in the tactical-view rectangle [x0, x1) x [y0, y1) fall on a reflecting surface
// in view this frame (water, shore water, wet pavement, ice, a rain pool or crater puddle while puddles reflect)? Read
// from the screen blocks the terrain pass marked; false with [Video] Reflections off. Render-only.
bool GpuTerrain_Mirrors_Near(int x0, int y0, int x1, int y1);
// The framebuffer {G-buffer, world depth} the sprites' material pass draws into, when it exists.
bool GpuTerrain_Get_Material_Fb(uint16_t * idx);

// The depth the terrain pass writes at tactical-view pixel (vx, vy) for the tile of the given
// cell (its diamond only, Z data only), in the pass's domain (0x8000 - tactical row based).
// False where that tile writes no depth there. Render-only, read-only map queries.
bool GpuTerrain_Ground_Depth(int cell_x, int cell_y, int vx, int vy, int * z);
// The ground class (GroundClassId) of the cell's tile as the terrain pass sees it; GROUND_NONE for water and anything unclassed. Render-only.
int GpuTerrain_Ground_Class_At(int cell_x, int cell_y);
// Marks a snow ice cell dirty so the GPU ice/water fields refresh on the next frame instead of waiting for the rolling row sweep. Render-only.
void GpuTerrain_Note_Ice_Change(int cell_x, int cell_y, bool water_changed);
// Marks map rows [y0, y1] dirty after terrain height/ramp/cliff changes so the GPU LAT/Tiberium fields and
// sun-shadow occluder rows refresh on the next frame instead of waiting for the rolling row sweep. Render-only.
void GpuTerrain_Note_Ground_Change(int y0, int y1);
bool GpuTerrain_Pop_Occ_Dirty_Rows(int & y0, int & y1);
// Marks edited terrain cells [x0, x1] x [y0, y1] dirty for live map editing so ground, LAT, Tiberium,
// soft terrain, rain pools, water/shores/surf, and sun-shadow bridge decks refresh on the next frame. Render-only.
void GpuTerrain_Note_Terrain_Edit(int x0, int y0, int x1, int y1, bool water_changed, bool bridge_changed);
bool GpuTerrain_Pop_Bridge_Edit(void);
// File name of the picture this cell is drawn from ("CLIFF06~2D.PNW"), the cell of the tile it shows and the cell where its block of ground begins.
// Null while the ground does not come from sheets, or where the pack holds no picture. The plain tile's variants of the ground variation are not told apart. Render-only.
char const * GpuTerrain_Cell_Picture(int cell_x, int cell_y, int * slot, int * block_x, int * block_y);
// Tunnel roofs lit per pixel (tunnelroofgpu.h): this frame draws its tiles through the cell light field in true colour,
// and the one colour table every tile then uses (nullptr when it does not). Render-only.
bool GpuTerrain_Roof_Fields_On(void);
class LightConvertClass * GpuTerrain_Roof_Base_Drawer(void);
// Is the cell sand or a clear / sand blend tile (never in the snow theatre)? Render-only.
bool GpuTerrain_Cell_Is_Sand(int cell_x, int cell_y);
// Is the cell's tile a Firestorm crystal cliff piece (its green goo glows at night)? Render-only.
bool GpuTerrain_Cell_Is_Crystal_Cliff(CellClass const & cell);
// Holds that answer for every tile type, so that worker threads may ask it until the tile types are loaded again.
void GpuTerrain_Crystal_Cliffs_Prepare(void);
// True when any loaded tile type is a Firestorm crystal cliff piece.
bool GpuTerrain_Has_Crystal_Cliffs(void);

// Non-water surface ground class for Firestorm green goop sets (`CrystalTile` / `ClearToCrystalLat` and
// `SwampTile` / `WaterToSwampLat`): `LAND_WATER` subtiles remain on the water path (`GROUND_NONE`), while
// `LAND_CLEAR`, `LAND_ROUGH`, `LAND_TIBERIUM`, and `LAND_BEACH` on swamp tiles resolve to `GROUND_SWAMP`.
inline GpuGroundClassId GpuTerrain_Classify_Green_Goo_Ground(
	bool is_crystal_set,
	bool is_swamp_set,
	LandType land,
	bool snow)
{
	if (snow) {
		return GROUND_NONE;
	}
	if (is_crystal_set && (land == LAND_CLEAR || land == LAND_ROUGH || land == LAND_TIBERIUM)) {
		return GROUND_CRYSTAL;
	}
	if (is_swamp_set && (land == LAND_CLEAR || land == LAND_ROUGH || land == LAND_TIBERIUM || land == LAND_BEACH)) {
		return GROUND_SWAMP;
	}
	return GROUND_NONE;
}

// Tiberium-equivalent weight for green goop haze, bounce lighting, and sparse spores (~185 solid, ~105 LAT).
inline int GpuTerrain_Green_Goo_Weight_For_Class(GpuGroundClassId ground_class, bool is_lat)
{
	if (ground_class != GROUND_CRYSTAL && ground_class != GROUND_SWAMP) {
		return 0;
	}
	return is_lat ? 105 : 185;
}

// Non-water green goop weight for the cell's tile+subtile (0 if none, snow, water subtile, or unloaded). Render-only.
int GpuTerrain_Cell_Green_Goo_Weight(CellClass const & cell);
// The shade the GPU ground gives a cell (0 .. 254, 127 daylight), from last frame's cell light. Render-only.
int GpuTerrain_Cell_Shade(CellClass const & cell);
// Pre-populates non-water green goop tile weights so worker threads never touch tile loading globals.
void GpuTerrain_Green_Goo_Prepare(void);
// True when any resident tile type carries non-water Firestorm green goop.
bool GpuTerrain_Has_Green_Goo(void);

/*
 * Colour precision (modernization/docs/true_32bit_colour.md). Each prepared frame is drawn in
 * one of two modes. Parity: the drawers' 565 tables and the CPU's integer lighting bands, what
 * the compare measures; every compare frame uses it. True colour: palette x tint x level at 8
 * bits per channel and the lighting band as a float, interpolated between level rows; every
 * other frame of the world view uses it. Render-only, like the rest of the view.
 */
class ConvertClass;

// True when the last prepared frame was drawn in true colour.
bool GpuTerrain_True_Colour_Frame(void);

// Fills rows x 256 BGRA8 entries (as GpuTerrain_Rgb565_To_Bgra8 packs them) with the drawer's
// table at 8 bits per channel. False (out unspecified) when the inputs cannot be recovered or do
// not reproduce the drawer's own 565 table exactly; the caller then uses the 565 values.
bool GpuTerrain_Build_True_Colour_Table(ConvertClass const * drawer, int rows, uint32_t * out_bgra8);

// Hash of the true-colour table's inputs beyond the 565 table (palette, tint mask, level scales).
uint64_t GpuTerrain_True_Colour_Inputs_Hash(ConvertClass const * drawer);

// Mist source classification for a waterfall cell (x, y): W-A / W-B lower rows have fall_top[i] > height[i] and drain away
// from higher fall cells within 2 cells; W-C / W-D sit at their upper rim (fall_top[i] == height[i]) next to 8-neighbour low
// plunge water cells (kind == k_water, height < height[i]) and place mist at that low plunge height drifting into the pool.
inline bool GpuTerrain_Fall_Mist_Cell(
	uint8_t const * kind,
	int8_t const * height,
	int8_t const * fall_top,
	int n,
	int x,
	int y,
	uint8_t k_water,
	uint8_t k_fall,
	float & dir_x,
	float & dir_y,
	int & mist_height)
{
	dir_x = 0.0f;
	dir_y = 0.0f;
	mist_height = 0;
	if (kind == nullptr || height == nullptr || fall_top == nullptr || x < 0 || y < 0 || x >= n || y >= n) {
		return false;
	}
	size_t const i = size_t(x) + size_t(y) * size_t(n);
	if (kind[i] != k_fall) {
		return false;
	}
	int const own_h = int(height[i]);
	if (int(fall_top[i]) > own_h) {
		float ux = 0.0f;
		float uy = 0.0f;
		int up = 0;
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				int const nx = x + dx;
				int const ny = y + dy;
				if (nx >= 0 && ny >= 0 && nx < n && ny < n) {
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (kind[j] == k_fall && int(height[j]) > own_h) {
						ux += float(dx);
						uy += float(dy);
						++up;
					}
				}
			}
		}
		float const ul = std::sqrt(ux * ux + uy * uy);
		dir_x = (up > 0 && ul > 0.001f) ? -ux / ul : 0.0f;
		dir_y = (up > 0 && ul > 0.001f) ? -uy / ul : 0.0f;
		mist_height = own_h;
		return true;
	}
	if (int(fall_top[i]) == own_h) {
		float lx = 0.0f;
		float ly = 0.0f;
		int low = 0;
		int low_h = own_h;
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				int const nx = x + dx;
				int const ny = y + dy;
				if (nx >= 0 && ny >= 0 && nx < n && ny < n) {
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (kind[j] == k_water && int(height[j]) < own_h) {
						lx += float(dx);
						ly += float(dy);
						low_h = (low == 0) ? int(height[j]) : std::max(low_h, int(height[j]));
						++low;
					}
				}
			}
		}
		if (low > 0) {
			float const ll = std::sqrt(lx * lx + ly * ly);
			dir_x = (ll > 0.001f) ? lx / ll : 0.0f;
			dir_y = (ll > 0.001f) ? ly / ll : 0.0f;
			mist_height = low_h;
			return true;
		}
	}
	return false;
}

// Dilates water-body class (cls) and shape (shp) onto non-water cells within 2 cells so bilinear
// reads along shores, coves and shore pieces never dip sea-state fetch across a 1-cell border.
inline void GpuTerrain_Dilate_Water_Class(
	uint8_t const * kind,
	float const * src_cls,
	uint8_t const * src_shp,
	float * dst_cls,
	uint8_t * dst_shp,
	int n,
	uint8_t water_kind = 2)
{
	if (kind == nullptr || src_cls == nullptr || src_shp == nullptr || dst_cls == nullptr || dst_shp == nullptr || n <= 0) {
		return;
	}
	size_t const count = size_t(n) * size_t(n);
	for (size_t i = 0; i < count; ++i) {
		dst_cls[i] = src_cls[i];
		dst_shp[i] = src_shp[i];
	}
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] == water_kind) {
				continue;
			}
			for (int dy = -2; dy <= 2; ++dy) {
				int const ny = y + dy;
				if (ny < 0 || ny >= n) {
					continue;
				}
				for (int dx = -2; dx <= 2; ++dx) {
					int const nx = x + dx;
					if (nx < 0 || nx >= n) {
						continue;
					}
					size_t const j = size_t(nx) + size_t(ny) * size_t(n);
					if (kind[j] == water_kind && src_cls[j] > dst_cls[i]) {
						dst_cls[i] = src_cls[j];
						dst_shp[i] = src_shp[j];
					}
				}
			}
		}
	}
}

/// Pure-snow skirt subtile of a Snow tunnel set (0..8 pixels out of 576 outside the ClearTile palette).
inline bool GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(
	uint8_t const * diamond_576,
	uint32_t const * clear_counts_256)
{
	if (diamond_576 == nullptr || clear_counts_256 == nullptr) {
		return false;
	}
	int non_clear = 0;
	for (int i = 0; i < 576; ++i) {
		if (clear_counts_256[diamond_576[i]] == 0u) {
			if (++non_clear > 8) {
				return false;
			}
		}
	}
	return true;
}

/// Clamps TUNNEX01 ST=0 (Height == 4 above base) receiver height in s_cellHeight to the tunnel mouth floor.
inline uint8_t GpuTerrain_Cell_Light_Height(int cell_height, int record_height, bool is_tunnex01_st0)
{
	int h = cell_height;
	if (is_tunnex01_st0 && record_height == 4) {
		h -= record_height;
	}
	return uint8_t(std::clamp(h, 0, 254));
}

// 256 x 256 floats (row = shade, column = alpha): the CPU's lighting band before rounding.
// Returns how many entries had to be kept at the CPU's integer band.
int GpuTerrain_Build_Smooth_Band(int levels, float * out_65536);
