/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Atmosphere: the per-environment range of ambient weather the presentation layer draws on top of the
// director's rain, snow, dust storms and ion storms. Presentation only: nothing here is saved, hashed or
// read by the simulation, and no synchronised random numbers are used. The state is a pure function of
// the environment, the mode, the game frame, a seed and the day clock, so it is the same class of look
// on every peer and can be tested without the game.
//
// Every environment has a profile (the tables at the end of this file): the light dustings that are
// always in the air, and the events it can change between, each with day-part weights, an intensity
// range, a length range and a colour. Tune the tables, not the code.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace Atmosphere {

// The environments a game is played in: the random map generator's biomes (mapgen.h BiomeType) in the
// same order. Tundra and Taiga are the snow theatre, Temperate and Desert the temperate theatre,
// Mutated is the Firestorm environment (also on the temperate theatre) and Pacific Northwest is its own.
enum Env {
	ENV_TUNDRA = 0,
	ENV_TAIGA,
	ENV_TEMPERATE,
	ENV_DESERT,
	ENV_MUTATED,
	ENV_PACIFICNW,
	ENV_TOKYO,
	ENV_BADLANDS,
	ENV_COUNT
};

// How much of the atmosphere is drawn: always Varied in the game; a bench run may force another (ShotWx).
enum Mode {
	MODE_OFF = 0,
	MODE_LIGHT,		// The thin dusting, and rare mild events.
	MODE_VARIED,	// The whole range of the environment.
	MODE_HEAVY,		// Frequent, stronger events and a denser dusting.
	MODE_COUNT
};

enum Kind {
	KIND_NONE = 0,
	// Light dustings (also usable as stronger events).
	KIND_TIB_DUST,			// Green-gold Tiberium dust motes.
	KIND_POLLEN,			// Warm pale spores and pollen.
	KIND_FLURRY,			// Thin snow flurries.
	KIND_DIAMOND_DUST,		// Ice crystals that glint, most at night.
	KIND_OCHRE_DUST,		// Fine ochre desert dust.
	KIND_TEAL_SPORES,		// Cold blue-green spores of the taiga.
	KIND_SPORE_BLOOM,		// A dense release of green spores from a blossom tree (a brief event).
	KIND_TIB_SPORES,		// Drifting green Tiberium spores of the mutated lands.
	KIND_VINIFERA_SPORES,	// Rarer blue spores, as near Vinifera.
	// Events.
	KIND_GROUND_MIST,		// Green-tinged ground mist.
	KIND_ACID_DRIZZLE,		// Light yellow-green drizzle.
	KIND_ACID_SHOWER,		// Heavier acid rain with distant thunder.
	KIND_SPINDRIFT,			// Snow blown along the ground.
	KIND_ICE_FOG,			// Pale blue ice fog.
	KIND_WHITEOUT,			// Dense wind-driven snow.
	KIND_HEAT_SHIMMER,		// Heat haze over sand.
	KIND_DUST_DEVIL,		// A whirl of dust that crosses the map.
	KIND_OCHRE_STORM,		// A dry, ochre dust storm (look only; the director's dust storm cuts sight).
	KIND_DRY_LIGHTNING,		// Flashes in a dry sky.
	KIND_SLEET,				// Cold grey-blue sleet.
	KIND_WET_SNOW,			// Large, heavy flakes.
	KIND_VALLEY_MIST,		// Cold blue-green mist.
	KIND_TIB_GAS,			// Low orange-brown Tiberium gas, the colour of the veins.
	KIND_CRYSTAL_DUST,		// Fine Tiberium crystal dust, blue-green glints carried on the wind.
	KIND_ION_CHARGE,		// Ion charge: pale blue-violet motes and frequent silent sky flickers (short of a storm).
	KIND_TIB_HAZE,			// Thick Tiberium haze: a dense green-teal fog that dims the light.
	KIND_RAIN,				// Ordinary rain: neutral water streaks under an ordinary overcast.
	KIND_SAND_DRIFT,		// Fine sand skittering along the ground (atmosdemo.h demonstrator; no profile uses it).
	KIND_RIVER_FOG,			// Pale silver-green fog off the water and the forest floor.
	KIND_OLIVE_CHARGE,		// Ion charge under a yellow-olive sky: pale yellow motes and silent sky flickers.
	KIND_POISON_GAS,		// Thin yellow-green gas over swamp, in hollows and round vents, in puffs of its own (gasground.h).
	KIND_PNW_SPORES,		// Localized canopy spores drifting from infested coastal groves and Tiberium fields.
	KIND_COASTAL_SQUALL,	// Brisk onshore Pacific gale and slanted silver-grey rain, driving surf and puddles.
	KIND_MIRE_GAS,			// Low mossy yellow-green vent and bog haze pooling in hollows and wetlands.
	KIND_AUTUMN_LEAVES,		// Tumbling crimson maple, golden ginkgo and burnt-amber autumn leaves drifting on the wind.
	KIND_HARBOR_MIST,		// Crisp silver-blue morning mist lifting off Tokyo Bay, concrete canals and wooded hills.
	KIND_AUTUMN_RAIN,		// Clean neutral-cool akisame autumn rain driving wet-asphalt and canal neon reflections.
	KIND_TYPHOON_SQUALL,	// Brisk late-autumn Pacific typhoon front with slanted rain, high wind and bay whitecaps.
	KIND_COUNT
};

// How a kind's particles are drawn and move.
enum Style {
	STYLE_NONE = 0,
	STYLE_MOTE,			// Soft disc drifting with the wind and rising or sinking slowly.
	STYLE_FLAKE,		// Disc falling with sway.
	STYLE_RAIN,			// Slanted falling streak.
	STYLE_WIND_STREAK,	// Streak blown along the wind near the ground.
	STYLE_ASH,			// Flat tumbling disc falling slowly.
	STYLE_EMBER,		// Additive warm spark rising and drifting.
	STYLE_GLINT,		// Stationary additive glint that twinkles.
	STYLE_DEVIL,		// Particles orbiting a centre that crosses the view.
	STYLE_BANK,			// Large soft puff lying low on the ground, so a mist or gas reads as low and patchy.
	STYLE_SHARD,		// Sharp angular glint that drifts and turns, as a crystal fragment.
	STYLE_LEAF			// Tumbling autumn foliage disc with crimson/gold/amber variation and fluttering sway.
};

// Drawing extras of a kind. Len multiplies streak length (0 = 1), Slant the lean of rain (0 = 1), Edge is the opacity
// share of a darker outline under flakes (banks: of a darker core), Flash the gain of the sky flashes of a kind that has Strikes
// (0 = faint) and FlashRgb their colour (all 0 = the kind's own colour lightened), Splash the opacity of the glint where a raindrop
// lands (0 none), Cluster the radius in cells of the clouds the kind gathers in around Tiberium cells in view (0 = spread evenly).
struct KindLook {
	float Len;
	float Slant;
	float Edge;
	float EdgeRgb[3];
	float Flash;
	float Splash;
	float Cluster;
	float FlashRgb[3];
};

struct KindInfo {
	char const * Name;
	Style Draw;
	float Rgb[3];			// Colour 0..1 at full light.
	bool Additive;			// Drawn as light rather than as matter.
	float Count;			// Particles in a full, 4K-sized view at level 1.
	float Size;				// Radius in world pixels (the tactical view's own pixels, one per sprite pixel, so an infantryman is about 14) at mid depth; streaks: half width.
	float Speed;			// Fall (rise for embers and motes, negative) or streak speed, px per second.
	float Drift;			// Share of the wind carried, 1 = moves with it at DRIFT_PX px per second.
	float Alpha;			// Opacity at the head at level 1.
	float Life;				// Seconds a particle lives.
	float NightGain;		// Multiplies opacity at full night (additive kinds glow more in the dark).
	float Fog;				// Ground fog (DaylightLookType::Fog) at level 1, 0 .. 0.3.
	float FogRgb[3];
	float Heat;				// Heat shimmer at level 1.
	float Strikes;			// Dry flashes per minute at level 1 (0 none).
	float SeaWind;			// Sea state inputs at level 1 (seastate.h).
	float SeaRain;
	float SeaDust;
	float Wind;				// Extra wind at level 1 for trees and gusts.
	KindLook Look;
};

constexpr float DRIFT_PX = 60.0f;	// Wind carries a drift-1 particle this fast.
constexpr float FOG_MAX = 0.6f;		// The strongest fog veil any atmosphere asks for.

// The particle pool of the drawer (ion.cpp): all layers together, and one layer.
constexpr int ATMO_POOL = 84000;
constexpr int ATMO_LAYER_POOL = 64000;

// Particle execution. The view is drawn in world pixels, so a size in pixels is already a size against the
// sprites and zoom stretches both together. A particle has a depth 0 (far) .. 1 (near): near ones are larger,
// faster and stronger, far ones smaller, slower and fainter.
constexpr float DEPTH_SIZE_LO = 0.6f;	// Size factor at depth 0 ...
constexpr float DEPTH_SIZE_HI = 1.4f;	// ... and at depth 1.
constexpr float MAX_POINT_RADIUS = 2.6f;	// The largest half width or radius of a flake, mote, streak or glint at depth 1, world pixels.
constexpr float EXPOSURE_S = 0.045f;	// Motion blur: a streak is as long as the particle moves in this time.
constexpr float DEVIL_HEIGHT_PX = 84.0f;
constexpr float DEVIL_DRIFT = 0.24f;

inline float Depth_Size(float depth)  { return DEPTH_SIZE_LO + (DEPTH_SIZE_HI - DEPTH_SIZE_LO) * std::clamp(depth, 0.0f, 1.0f); }
inline float Depth_Speed(float depth) { return 0.75f + 0.5f * std::clamp(depth, 0.0f, 1.0f); }
inline float Depth_Alpha(float depth) { return 0.6f + 0.8f * std::clamp(depth, 0.0f, 1.0f); }

/// Length in pixels of the motion-blur streak of a particle moving at (vx, vy) pixels per second;
/// boost > 1 lengthens it for kinds that ask for it, and a streak is never shorter than min_len.
inline float Blur_Length(float vx, float vy, float boost, float min_len)
{
	return std::max(std::sqrt(vx * vx + vy * vy) * EXPOSURE_S * boost, min_len);
}

// Sand sweeps inward at ground level, then the lighter dust fans out in the wind.
inline float Devil_Radius(float height_px)
{
	float const h = std::clamp(height_px, 0.0f, DEVIL_HEIGHT_PX);
	float const skirt = std::max(0.0f, 1.0f - h / 23.0f);
	return 6.0f + 21.0f * skirt * skirt + 0.12f * h;
}


inline float Devil_Density(float height_px)
{
	float const t = std::clamp(height_px / DEVIL_HEIGHT_PX, 0.0f, 1.0f);
	return (1.0f - t) * (1.0f - 0.55f * t);
}


inline float Devil_Shade(float height_px)
{
	return 0.78f + 0.31f * std::clamp(height_px / DEVIL_HEIGHT_PX, 0.0f, 1.0f);
}

inline KindInfo const * Kinds()
{
		static KindInfo const table[KIND_COUNT] = {
			{"None", STYLE_NONE, {1, 1, 1}, false, 0, 0, 0, 0, 0, 1, 1, 0, {1, 1, 1}, 0, 0, 0, 0, 0, 0},
			//                                       rgb                      add    count size speed  drift alpha life night fog   fog rgb                heat strk sw    sr    sd    wind   look: len slant edge edge rgb flash
			{"Tiberium dust",  STYLE_MOTE,        {0.55f, 0.95f, 0.42f},    true,  1500, 1.3f, -9,    0.9f, 0.85f, 14, 2.6f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {0, 0, 0, {0, 0, 0}, 0, 0, 2.5f}},
			{"Pollen",         STYLE_MOTE,        {1.00f, 0.84f, 0.30f},    true,  2200, 1.6f, -6,    1.8f, 0.75f, 14, 1.2f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Flurry",         STYLE_FLAKE,       {0.88f, 0.93f, 1.00f},    false, 900,  1.2f, 38,    0.8f, 0.85f, 12, 1.0f, 0.0f,  {1, 1, 1},             0, 0,    0.18f, 0.0f, 0.0f, 0.12f, {0, 0, 0.60f, {0.50f, 0.62f, 0.82f}, 0}},
			{"Diamond dust",   STYLE_GLINT,       {0.80f, 0.94f, 1.00f},    true,  1400, 1.1f, 0,     0.0f, 1.00f, 4,  1.8f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Ochre dust",     STYLE_MOTE,        {0.38f, 0.19f, 0.08f},    false, 2000, 1.5f, 0,     1.6f, 0.70f, 10, 1.0f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.1f, 0.00f},
			{"Teal spores",    STYLE_MOTE,        {0.30f, 0.95f, 0.80f},    true,  1100,  1.5f, -7,    0.6f, 0.90f, 14, 2.2f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {0, 0, 0, {0, 0, 0}, 0, 0, 3.0f}},
			{"Spore bloom",    STYLE_MOTE,        {0.46f, 1.00f, 0.42f},    true,  2200, 1.5f, -12,   1.1f, 0.85f, 12, 1.9f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.04f, {0, 0, 0, {0, 0, 0}, 0, 0, 2.5f}},
			{"Tiberium spores", STYLE_MOTE,       {0.48f, 0.96f, 0.40f},    true,  1200, 1.4f, -9,    0.8f, 0.80f, 14, 2.0f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Vinifera spores", STYLE_MOTE,       {0.36f, 0.66f, 1.00f},    true,  300,  1.2f, -8,    0.7f, 0.85f, 14, 2.0f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f},

			{"Ground mist",    STYLE_BANK,        {0.86f, 0.84f, 0.52f},    false, 260,  150.0f, 0,   0.5f, 0.34f, 14, 1.0f, 0.12f, {0.86f, 0.84f, 0.52f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Acid drizzle",   STYLE_RAIN,        {0.78f, 0.94f, 0.40f},    false, 1100,  0.6f, 480,   0.3f, 0.55f, 2,  1.0f, 0.12f, {0.34f, 0.42f, 0.22f}, 0, 0,    0.0f, 0.25f, 0.0f, 0.05f, {2.8f, 0, 0, {0, 0, 0}, 0}},
			{"Acid shower",    STYLE_RAIN,        {0.86f, 0.98f, 0.34f},    false, 3400, 0.8f, 560,   0.5f, 0.80f, 2,  1.0f, 0.15f, {0.26f, 0.32f, 0.16f}, 0, 3.0f,  0.0f, 0.55f, 0.0f, 0.15f, {3.4f, 0, 0, {0, 0, 0}, 0.15f, 0, 0, {0.80f, 0.95f, 0.50f}}},
			{"Spindrift",      STYLE_WIND_STREAK, {0.86f, 0.93f, 1.00f},    false, 6000, 0.8f, 330,   1.0f, 0.80f, 3,  1.0f, 0.0f,  {1, 1, 1},             0, 0,    0.65f, 0.0f, 0.0f, 0.55f},
			{"Ice fog",        STYLE_BANK,        {0.97f, 0.86f, 0.92f},    false, 340,  150.0f, 0,   0.4f, 0.38f, 14, 1.0f, 0.12f, {0.97f, 0.86f, 0.92f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Whiteout",       STYLE_FLAKE,       {0.76f, 0.82f, 0.87f},    false, 20000, 1.1f, 70,    2.0f, 1.00f, 5,  1.0f, 0.50f, {0.76f, 0.82f, 0.87f}, 0, 0,    0.90f, 0.0f, 0.0f, 0.85f, {4.4f, 0, 0.50f, {0.55f, 0.64f, 0.80f}, 0}},
			{"Heat shimmer",   STYLE_GLINT,       {1.00f, 0.92f, 0.68f},    true,  420,  0.9f, 0,     0.0f, 0.70f, 3,  1.0f, 0.10f, {1.00f, 0.84f, 0.52f}, 2.4f, 0, 0.0f, 0.0f, 0.0f, 0.00f},
			{"Dust devil",     STYLE_DEVIL,       {0.90f, 0.69f, 0.49f},    false, 192, 13.0f, 36,    0.36f, 0.176f, 3.8f, 1.0f, 0.0f, {1, 1, 1},             0, 0,    0.2f, 0.0f, 0.2f, 0.25f},
			{"Ochre storm",    STYLE_WIND_STREAK, {0.82f, 0.58f, 0.30f},    false, 3200, 0.8f, 420,   1.0f, 0.32f, 3,  1.0f, 0.45f, {0.75f, 0.50f, 0.25f}, 0, 0,    0.6f, 0.0f, 0.5f, 0.70f},
			{"Dry lightning",  STYLE_NONE,        {0.95f, 0.72f, 1.00f},    false, 0,    0,    0,     0.0f, 0.00f, 10, 1.0f, 0.04f, {0.70f, 0.58f, 0.46f}, 0, 7.0f,  0.2f, 0.0f, 0.0f, 0.15f, {0, 0, 0, {0, 0, 0}, 0.20f, 0, 0, {0.96f, 0.80f, 1.00f}}},
			{"Sleet",          STYLE_RAIN,        {0.50f, 0.68f, 0.86f},    false, 3800, 0.6f, 380,   0.7f, 0.70f, 2,  1.0f, 0.12f, {0.45f, 0.56f, 0.58f}, 0, 0,    0.42f, 0.30f, 0.0f, 0.28f, {1.0f, 2.5f, 0, {0, 0, 0}, 0}},
			{"Wet snow",       STYLE_FLAKE,       {0.68f, 0.80f, 0.78f},    false, 8000, 1.7f, 55,    0.5f, 0.90f, 6,  1.0f, 0.14f, {0.46f, 0.58f, 0.52f}, 0, 0,    0.32f, 0.15f, 0.0f, 0.20f, {0.7f, 0, 0, {0, 0, 0}, 0}},
			{"Valley mist",    STYLE_BANK,        {0.50f, 0.80f, 0.72f},    false, 420,  150.0f, 0,   0.4f, 0.42f, 14, 1.0f, 0.10f, {0.50f, 0.80f, 0.72f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Tiberium gas",   STYLE_BANK,        {0.66f, 0.80f, 0.22f},    false, 360,  150.0f, 0,   0.5f, 0.50f, 14, 1.0f, 0.12f, {0.44f, 0.54f, 0.16f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {0, 0, 0.60f, {0.22f, 0.28f, 0.06f}, 0}},
			{"Crystal dust",   STYLE_SHARD,       {0.36f, 0.95f, 0.92f},    true,  900,  1.2f, 0,     1.8f, 0.90f, 8,  2.0f, 0.0f,  {1, 1, 1},             0, 0,    0.1f, 0.0f, 0.1f, 0.10f},
			{"Ion charge",     STYLE_MOTE,        {0.55f, 0.62f, 1.00f},    true,  160,  1.1f, -4,    0.6f, 0.60f, 12, 2.0f, 0.03f, {0.52f, 0.50f, 0.86f}, 0, 6.0f,  0.0f, 0.0f, 0.0f, 0.06f, {0, 0, 0, {0, 0, 0}, 0.20f, 0, 0, {0.64f, 0.95f, 0.78f}}},
			{"Tiberium haze",  STYLE_MOTE,        {0.40f, 0.82f, 0.44f},    true,  160,  1.4f, -3,    0.5f, 0.40f, 14, 1.4f, 0.30f, {0.30f, 0.56f, 0.34f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.02f},
			{"Rain",           STYLE_RAIN,        {0.67f, 0.73f, 0.83f},    false, 4100, 0.55f, 520,  0.4f, 0.50f, 2,  1.0f, 0.10f, {0.44f, 0.49f, 0.57f}, 0, 0,    0.0f, 0.45f, 0.0f, 0.12f, {0, 0, 0, {0, 0, 0}, 0, 0.12f}},
			{"Sand drift",     STYLE_WIND_STREAK, {0.76f, 0.66f, 0.48f},    false, 2600, 0.9f, 260,   1.0f, 0.26f, 3,  1.0f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {1.6f, 0, 0, {0, 0, 0}, 0}},
			{"River fog",      STYLE_BANK,        {0.74f, 0.86f, 0.82f},    false, 520,  155.0f, 0,   0.32f, 0.48f, 16, 1.10f, 0.28f, {0.68f, 0.80f, 0.78f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {0, 0, 0.35f, {0.38f, 0.52f, 0.52f}, 0}},
			{"Olive charge",   STYLE_MOTE,        {0.94f, 0.88f, 0.40f},    true,  180,  1.1f, -4,    0.6f, 0.55f, 12, 1.8f, 0.16f, {0.62f, 0.60f, 0.30f}, 0, 5.0f,  0.1f, 0.0f, 0.0f, 0.10f, {0, 0, 0, {0, 0, 0}, 0.20f, 0, 0, {0.98f, 0.92f, 0.55f}}},
			{"Poison gas",     STYLE_NONE,        {1.00f, 1.00f, 0.55f},    false, 0,    0,    0,     0.0f, 0.00f, 10, 1.0f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f},
			{"Canopy spores",  STYLE_MOTE,        {0.46f, 0.94f, 0.44f},    true,  950,  1.3f, -7,    0.7f, 0.76f, 14, 2.1f, 0.0f,  {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {0, 0, 0, {0, 0, 0}, 0, 0, 2.5f}},
			{"Coastal squall", STYLE_RAIN,        {0.60f, 0.70f, 0.80f},    false, 5400, 0.65f, 620,  0.65f, 0.60f, 2, 1.0f, 0.18f, {0.42f, 0.50f, 0.56f}, 0, 0,    0.65f, 0.72f, 0.0f, 0.45f, {1.4f, 1.9f, 0, {0, 0, 0}, 0, 0.18f}},
			{"Mire gas",       STYLE_BANK,        {0.64f, 0.78f, 0.30f},    false, 320,  135.0f, 0,   0.45f, 0.21f, 15, 1.25f, 0.10f, {0.46f, 0.56f, 0.28f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.02f, {0, 0, 0.45f, {0.28f, 0.36f, 0.14f}, 0, 0, 3.5f}},
			{"Autumn leaves",  STYLE_LEAF,        {0.94f, 0.48f, 0.16f},    false, 900,  1.75f, 24,   1.35f, 0.88f, 12, 0.70f, 0.0f, {1, 1, 1},             0, 0,    0.0f, 0.0f, 0.0f, 0.06f},
			{"Harbor mist",    STYLE_BANK,        {0.74f, 0.82f, 0.92f},    false, 420,  150.0f, 0,   0.35f, 0.40f, 15, 0.85f, 0.22f, {0.66f, 0.76f, 0.88f}, 0, 0,    0.0f, 0.0f, 0.0f, 0.00f, {0, 0, 0.28f, {0.38f, 0.48f, 0.62f}, 0}},
			{"Autumn rain",    STYLE_RAIN,        {0.68f, 0.76f, 0.90f},    false, 4400, 0.55f, 540,  0.45f, 0.54f, 2, 1.0f, 0.11f, {0.42f, 0.50f, 0.64f}, 0, 0,    0.0f, 0.52f, 0.0f, 0.14f, {0, 0, 0, {0, 0, 0}, 0, 0.16f}},
			{"Typhoon squall", STYLE_RAIN,        {0.58f, 0.68f, 0.84f},    false, 5800, 0.65f, 650,  0.75f, 0.64f, 2, 1.0f, 0.18f, {0.36f, 0.44f, 0.58f}, 0, 0,    0.75f, 0.82f, 0.0f, 0.55f, {1.5f, 2.1f, 0, {0, 0, 0}, 0, 0.22f}},
		};
	return table;
}

inline KindInfo const & Info(Kind kind)
{
	return Kinds()[std::clamp(static_cast<int>(kind), 0, static_cast<int>(KIND_COUNT) - 1)];
}

/// Quads one particle of the kind emits while it is in view (a soft streak, point, wisp or disc is one).
inline int Quads_Per_Particle(Kind kind)
{
	KindInfo const & k = Info(kind);
	switch (k.Draw) {
		case STYLE_NONE:
			return 0;
		case STYLE_FLAKE:
		case STYLE_BANK:
			return k.Look.Edge > 0.0f ? 2 : 1;
		case STYLE_SHARD:
			return 3;
		case STYLE_GLINT:
			return 4;
		default:
			return 1;
	}
}

// Quads the drawer may emit in one frame, all layers together. Four vertices of 48 bytes each,
// so the budget is 5.5 MiB of the transient vertex buffer (16 MiB, bgfxbackend.cpp), which the
// rest of the frame shares. The densest field at the largest view needs about 34000.
constexpr int ATMO_QUAD_BUDGET = 120000;
// Quads at which the drawer stops drawing whatever is left: the budget plus the splashes of landing rain.
constexpr int ATMO_QUAD_LIMIT = ATMO_QUAD_BUDGET + ATMO_QUAD_BUDGET / 8;

/// The view's size against the 3672 x 2128 reference, within 0.15 and 1.1: a bigger view holds no more particles.
inline float View_Area(int width, int height)
{
	return std::clamp(static_cast<float>(width) * static_cast<float>(height) / (3672.0f * 2128.0f), 0.15f, 1.1f);
}

/// View_Area of the unzoomed view (full_width by full_height) times the share of it a zoomed camera draws, so a
/// closer view holds as many particles per world pixel as the whole one and none of the 0.15 floor.
inline float Zoomed_View_Area(int width, int height, int full_width, int full_height)
{
	if (full_width <= 0 || full_height <= 0 || (width >= full_width && height >= full_height)) {
		return View_Area(width, height);
	}
	float const share = static_cast<float>(width) * static_cast<float>(height) / (static_cast<float>(full_width) * static_cast<float>(full_height));
	return View_Area(full_width, full_height) * std::clamp(share, 0.0f, 1.0f);
}

/// Scales horizontal spawn/cull bounds proportionally to the current drawn-view zoom ratio so zoomed views
/// do not strand particles in a fixed-pixel offscreen border or drop freshly drifted spawns on frame 1.
inline void Zoomed_Atmo_Bounds(
	int width,
	int height,
	int full_width,
	int full_height,
	float base_pad,
	float & out_margin,
	float & out_pad,
	float & out_shift_cap,
	float & out_zoom)
{
	float zoom = 1.0f;
	if (width > 0 && height > 0 && full_width > 0 && full_height > 0 && (width < full_width || height < full_height)) {
		float const ratio = (static_cast<float>(full_width) * static_cast<float>(full_height))
			/ (static_cast<float>(width) * static_cast<float>(height));
		zoom = std::max(1.0f, std::sqrt(ratio));
	}
	out_zoom = zoom;
	out_margin = 160.0f / zoom;
	out_pad = std::max(48.0f, base_pad / zoom);
	out_shift_cap = 700.0f / zoom;
}

/// How far a wisp (fs_weather.sc kinds 8 and 9) of the given irregularity (0 .. 0.6) reaches past its radius:
/// its ragged outline is drawn out to this many radii and its quad is this large plus 1.5 pixels.
inline float Wisp_Reach(float irregularity)
{
	return 1.0f / (1.0f - 0.7f * std::clamp(irregularity, 0.0f, 0.6f));
}

constexpr float BANK_IRREGULARITY = 0.5f;	// The ragged outline of a bank's wisps.
constexpr float BANK_FLAT = 0.42f;			// A bank's wisp is this flat (height over width) on the 2:1 ground.
constexpr float BANK_SHOW_SECONDS = 0.8f;	// A bank fades in at spawn, and in or out as its cell leaves or enters shroud, over this time.

/// How far past the edge of the view a particle's centre may drift before it is dropped, for a particle covering
/// extent pixels from its centre: past the last pixel it can draw, so nothing is cut off on screen.
inline float Cull_Pad(float extent)
{
	return std::max(240.0f, extent + 8.0f);
}

/// A bank's shown share (0 .. 1) after dt seconds, moving at a constant rate toward 1 while its cell is clear and
/// toward 0 while it is shrouded. dt 0 (paused) holds it.
inline float Ease_Shown(float shown, bool clear, float dt)
{
	float const step = std::max(dt, 0.0f) / BANK_SHOW_SECONDS;
	return clear ? std::min(shown + step, 1.0f) : std::max(shown - step, 0.0f);
}

/// Eases a mist bank's world altitude after drifting over a new ground surface without popping vertically.
inline float Bank_Ease_Z(float z, float surface, float zpx, float dt)
{
	float const scale = zpx > 0.001f ? zpx : 0.1f;
	float const step_z = 18.0f * std::max(dt, 0.0f) / scale;
	float const max_z = surface + 28.0f / scale;
	float const min_z = surface + 2.0f / scale;
	if (z > max_z) {
		return std::max(z - step_z, surface + 18.0f / scale);
	}
	if (z < min_z) {
		return std::min(z + step_z, surface + 6.0f / scale);
	}
	return z;
}

/// Depth reference row under a bank drawn at sy = ground_row - surface_px - height_px: matches terrain
/// drawn above surface_px (sy + surface_px = ground_row - height_px), clamping underground drift softly behind cliffs.
inline float Bank_Depth_Ground_Row(float ground_row, float surface_px, float height_px)
{
	(void)surface_px;
	return ground_row - std::max(height_px, 0.0f);
}

/// Particles a layer holds for a view of the given area (1 = the 3672 x 2128 reference): the kind's
/// density at the level, within the layer's pool.
inline int Layer_Wanted(Kind kind, float level, float area)
{
	// One local vortex has the same footprint at every zoom.
	if (kind == KIND_DUST_DEVIL && area > 0.0f) area = 1.0f;
	return std::clamp(static_cast<int>(Info(kind).Count * area * level), 0, ATMO_LAYER_POOL);
}

constexpr float CLUSTER_AMBIENT_SHARE = 0.65f;
constexpr float CLUSTER_SOURCE_SHARE = 1.0f - CLUSTER_AMBIENT_SHARE;
constexpr float CLUSTER_REF_CELLS_4K = 160.0f;

/// Returns the clustered share (0..CLUSTER_SOURCE_SHARE) of a clustered atmosphere kind's quota. Scaling by
/// revealed_cells / max(total_view_cells, revealed_cells, CLUSTER_REF_CELLS_4K * area) keeps the density over
/// revealed Tiberium/flora cells invariant when most of the map is shrouded or when camera zoom shrinks the view.
inline float Clustered_Share(Kind kind, int revealed_sources, int revealed_cells, int total_view_cells, float area)
{
	if (Info(kind).Look.Cluster <= 0.0f || revealed_sources <= 0 || revealed_cells <= 0) {
		return 0.0f;
	}
	float const denom = std::max(
		static_cast<float>(std::max(total_view_cells, revealed_cells)),
		CLUSTER_REF_CELLS_4K * std::max(area, 0.0f));
	if (denom <= 0.0f) {
		return 0.0f;
	}
	return CLUSTER_SOURCE_SHARE * std::clamp(static_cast<float>(revealed_cells) / denom, 0.0f, 1.0f);
}

/// Computes total target particles and clustered spawn share (out_cluster_prob) for an atmosphere layer.
/// Non-clustered kinds return Layer_Wanted unchanged with out_cluster_prob = 0.
inline int Clustered_Layer_Wanted(
	Kind kind,
	float level,
	float area,
	int revealed_sources,
	int revealed_cells,
	int total_view_cells,
	float & out_cluster_prob)
{
	int const base = Layer_Wanted(kind, level, area);
	if (Info(kind).Look.Cluster <= 0.0f) {
		out_cluster_prob = 0.0f;
		return base;
	}
	float const cshare = Clustered_Share(kind, revealed_sources, revealed_cells, total_view_cells, area);
	float const total_share = CLUSTER_AMBIENT_SHARE + cshare;
	out_cluster_prob = (total_share > 0.0f) ? std::clamp(cshare / total_share, 0.0f, 1.0f) : 0.0f;
	return std::clamp(static_cast<int>(std::round(static_cast<float>(base) * total_share)), 0, ATMO_LAYER_POOL);
}

/// The share of every layer's particles that fits the quad budget: 1 when all of them do.
/// Thinning every layer by the same share keeps the field even.
inline float Budget_Keep(Kind const kinds[3], int const wanted[3], int budget = ATMO_QUAD_BUDGET)
{
	long long quads = 0;
	for (int i = 0; i < 3; i++) {
		quads += static_cast<long long>(wanted[i]) * Quads_Per_Particle(kinds[i]);
	}
	if (quads <= budget) {
		return 1.0f;
	}
	return static_cast<float>(budget) / static_cast<float>(quads);
}

/// The kind whose name matches (case-insensitive, spaces and underscores ignored); KIND_NONE if none.
inline Kind Kind_From_Name(char const * name)
{
	if (name == nullptr) {
		return KIND_NONE;
	}
	auto squeeze = [](char const * s, char * out, int size) {
		int n = 0;
		for (; *s != '\0' && n < size - 1; s++) {
			char c = *s;
			if (c == ' ' || c == '_' || c == '-') {
				continue;
			}
			out[n++] = static_cast<char>((c >= 'A' && c <= 'Z') ? c + 32 : c);
		}
		out[n] = '\0';
	};
	char want[40];
	squeeze(name, want, sizeof(want));
	for (int i = 1; i < KIND_COUNT; i++) {
		char have[40];
		squeeze(Kinds()[i].Name, have, sizeof(have));
		if (std::strcmp(want, have) == 0) {
			return static_cast<Kind>(i);
		}
	}
	return KIND_NONE;
}

inline Env Env_From_Name(char const * name, Env fallback)
{
	static char const * const names[ENV_COUNT] = {"tundra", "taiga", "temperate", "desert", "mutated", "pacificnw", "tokyo", "badlands"};
	if (name == nullptr) {
		return fallback;
	}
	for (int i = 0; i < ENV_COUNT; i++) {
		char const * a = name;
		char const * b = names[i];
		while (*a != '\0' && *b != '\0' && ((*a >= 'A' && *a <= 'Z') ? *a + 32 : *a) == *b) {
			a++;
			b++;
		}
		if (*a == '\0' && *b == '\0') {
			return static_cast<Env>(i);
		}
	}
	return fallback;
}

/// One entry of an environment's event table. Weights are for dawn, day, dusk and night.
struct EventEntry {
	Kind What;
	float Weight[4];
	float LevelLo;		// Event intensity range 0..1.
	float LevelHi;
	float LengthLo;		// Seconds.
	float LengthHi;
};

struct Dusting {
	Kind What;
	float Level;		// The default level 0..1: thin, slow and low-contrast.
};

constexpr int ATMO_MAX_EVENTS = 7;
constexpr float NIGHT_FOG_LESS = 0.54f;		// The share of its veil river fog loses at full night, which it would light up.

/// Everything that makes one environment's weather its own.
struct Profile {
	char const * Name;
	Dusting Dust[2];
	float SlotSeconds;			// Length of one slot; each holds at most one event, so this is how often the weather can change.
	float EventChance;			// Chance a slot holds an event, in Varied.
	EventEntry Events[ATMO_MAX_EVENTS];
	float WindScale;			// Multiplies the director's wind for the drift of particles.
	float GustScale;			// How strongly gusts rise and fall (0 steady).
	float WindWander;			// How far the heading wanders from the wind, radians each way.
	float NightDust;			// Share of the dusting kept at full night.
	float Haze;					// Standing haze (ground fog 0 .. 0.3) in Light and Varied; it also dims the sun a little. 0 none.
	float HazeRgb[3];			// Its colour.
	float GradeSun[3];			// The environment's own light: highlight and shadow colour over the hour's, luma about 1.
	float GradeSky[3];
	float GradeGain[4];			// How much of it shows at dawn, day, dusk and night (0..1).
	float Desat;				// Share of colour the environment's air takes at all times, 0 .. 0.35.
	float NightSun[3];			// The grade at full night; it takes over from GradeSun as the night comes on.
	float NightSky[3];
	float Dim;					// Share of the sun's strength the environment's air takes at all times, 0 .. 0.3.
	float DayTint[3];			// Multiplies the whole picture by day and at full night: a map's night ambient is blue, this turns it to the environment's own.
	float NightTint[3];
	float MoonLift[3];			// The moonlight added at full night, for each part of brightness the picture has there (MoonLiftLook). 0 none.
	float TiberiumLess;			// The share of its reach the light of Tiberium loses on the ground, 0 none.
	float DawnSun[3];			// Optional twilight highlights and shadows (0 = unused, keeps GradeSun/GradeSky).
	float DawnSky[3];
	float DuskSun[3];
	float DuskSky[3];
};

/*
 * Moonlight that lets the ground be read at night (fs_worldfx_scene.sc). It is added in its own colour in proportion to the brightness of
 * the picture, so black stays black and the ground keeps its relief. What a lamp lights or Tiberium dyes takes less of it or none.
 */
struct MoonLiftLook {
	static constexpr float HELD_FROM = 0.10f;	// It grows with the brightness of the picture up to here,
	static constexpr float NONE_FROM = 0.30f;	// and is gone from here on.
	static constexpr float COLOUR_FROM = 0.10f;	// A place this coloured (its strongest channel less its weakest) takes less of it,
	static constexpr float COLOUR_NONE = 0.26f;	// and one this coloured none.
	static constexpr float PLAIN = 0.75f;		// The share of it with the atmosphere off,
	static constexpr float CLOUDED = 0.60f;		// and the share that comes through the clouds of rain and storms.

	/// What a place of this brightness and this much colour gains for each part of moonlight. No darker place comes out brighter than it.
	static float Added(float luma, float colour)
	{
		float const t = std::clamp((colour - COLOUR_FROM) / (COLOUR_NONE - COLOUR_FROM), 0.0f, 1.0f);
		return std::min(luma, HELD_FROM) * std::clamp((NONE_FROM - luma) / (NONE_FROM - HELD_FROM), 0.0f, 1.0f) * (1.0f - t * t * (3.0f - 2.0f * t));
	}
};

inline Profile const & Get_Profile(Env env)
{
	static Profile const table[ENV_COUNT] = {
		// Tundra: open frozen plains. Crisp blue-white, glints, ground blizzards, sudden whiteouts.
		{"Tundra", {{KIND_FLURRY, 0.34f}, {KIND_DIAMOND_DUST, 0.30f}}, 360.0f, 0.55f,
			{{KIND_SPINDRIFT,  {1.0f, 2.0f, 1.0f, 1.0f}, 0.30f, 0.80f, 60, 150},
			 {KIND_ICE_FOG,    {3.0f, 0.7f, 2.0f, 1.5f}, 0.40f, 0.90f, 90, 200},
			 {KIND_WHITEOUT,   {0.3f, 0.4f, 0.3f, 0.6f}, 0.50f, 1.00f, 50, 110},
			 {KIND_DIAMOND_DUST, {0.5f, 1.2f, 1.0f, 3.0f}, 0.60f, 1.00f, 80, 180},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0}},
			1.4f, 1.5f, 0.15f, 0.8f, 0.0f, {1.0f, 1.0f, 1.0f},
				{1.02f, 1.00f, 0.97f}, {0.97f, 0.98f, 1.05f}, {1.0f, 0.10f, 1.0f, 1.0f}, 0.0f,
				{0.92f, 0.98f, 1.12f}, {0.86f, 0.95f, 1.15f}, 0.0f,
				{1.00f, 1.00f, 1.00f}, {0.92f, 0.97f, 1.08f}},
		// Taiga: cold forest. Sheltered and damp, thin flurries, valley mist, sleet and heavy wet snow; no drifting motes.
		{"Taiga", {{KIND_FLURRY, 0.14f}, {KIND_NONE, 0.0f}}, 300.0f, 0.60f,
			{{KIND_VALLEY_MIST, {3.0f, 1.0f, 2.5f, 2.0f}, 0.40f, 0.90f, 120, 240},
			 {KIND_SLEET,       {1.0f, 1.5f, 1.5f, 1.0f}, 0.30f, 0.80f, 60, 150},
			 {KIND_WET_SNOW,    {1.0f, 1.4f, 1.0f, 1.2f}, 0.30f, 0.90f, 80, 180},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0}},
			0.6f, 0.7f, 0.30f, 0.9f, 0.08f, {0.42f, 0.74f, 0.66f},
				{0.94f, 1.02f, 1.02f}, {0.72f, 1.14f, 1.06f}, {1.0f, 0.90f, 1.0f, 1.0f}, 0.0f,
				{0.62f, 1.12f, 1.00f}, {0.50f, 1.18f, 1.00f}, 0.0f,
				{0.96f, 1.03f, 0.96f}, {0.95f, 1.18f, 0.84f}},
		// Temperate: green dawn mist, acid drizzle, rare thunder; no standing dusting and no drifting motes.
		{"Temperate", {{KIND_NONE, 0.0f}, {KIND_NONE, 0.0f}}, 300.0f, 0.50f,
			{{KIND_GROUND_MIST,  {3.0f, 0.4f, 1.2f, 1.5f}, 0.40f, 0.90f, 100, 220},
			 {KIND_ACID_DRIZZLE, {0.6f, 1.2f, 1.5f, 1.0f}, 0.25f, 0.70f, 70, 170},
			 {KIND_ACID_SHOWER,  {0.1f, 0.3f, 0.6f, 0.5f}, 0.60f, 1.00f, 40, 90},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0}},
			1.0f, 1.0f, 0.20f, 0.7f, 0.0f, {1.0f, 1.0f, 1.0f},
				{1.10f, 1.08f, 0.84f}, {1.04f, 1.10f, 0.88f}, {0.8f, 0.7f, 0.8f, 0.9f}, 0.0f,
				{0.94f, 1.08f, 1.00f}, {0.76f, 1.10f, 1.00f}, 0.0f,
				{1.02f, 1.03f, 0.94f}, {0.85f, 1.18f, 1.18f}},
		// Desert: dry and hot. Heat shimmer by day, dust devils, rare ochre storms, dry lightning; no drifting motes.
		{"Desert", {{KIND_NONE, 0.0f}, {KIND_NONE, 0.0f}}, 270.0f, 0.55f,
			{{KIND_HEAT_SHIMMER,  {0.0f, 3.0f, 0.6f, 0.0f}, 0.50f, 1.00f, 100, 220},
			 {KIND_DUST_DEVIL,    {0.2f, 2.0f, 1.0f, 0.0f}, 0.40f, 1.00f, 50, 110},
			 {KIND_OCHRE_STORM,   {0.3f, 0.8f, 0.8f, 0.3f}, 0.50f, 1.00f, 60, 140},
			 {KIND_DRY_LIGHTNING, {0.0f, 0.2f, 0.9f, 1.6f}, 0.40f, 1.00f, 40, 100},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0}},
			1.5f, 1.8f, 0.25f, 0.5f, 0.0f, {1.0f, 1.0f, 1.0f},
				{1.14f, 1.00f, 0.82f}, {1.30f, 0.94f, 1.16f}, {0.8f, 0.5f, 0.9f, 1.0f}, 0.0f,
				{1.30f, 0.96f, 0.86f}, {1.20f, 0.88f, 1.16f}, 0.0f,
				{1.04f, 1.00f, 0.92f}, {1.18f, 0.95f, 1.08f}},
		// Mutated (Firestorm): the Tiberian Sun-era counterpart of a red zone (Option B: Rust & Ash). Bleached rust-amber
		// sunlight with cool slate shadows so mutated moss/mold never turn muddy grey-brown, a thin uniform rust-earth veil,
		// full directional sun contrast (Dim = 0), and Tiberium spores/crystal events slicing through the wasteland.
		{"Mutated", {{KIND_TIB_SPORES, 0.28f}, {KIND_VINIFERA_SPORES, 0.10f}}, 240.0f, 0.75f,
			{{KIND_TIB_GAS,      {3.0f, 0.5f, 1.5f, 1.2f}, 0.40f, 0.90f, 100, 200},
			 {KIND_TIB_HAZE,     {2.0f, 1.2f, 1.6f, 1.4f}, 0.40f, 1.00f, 110, 200},
			 {KIND_SPORE_BLOOM,  {1.5f, 2.0f, 1.8f, 1.6f}, 0.50f, 1.00f, 25, 55},
			 {KIND_CRYSTAL_DUST, {0.6f, 1.4f, 1.0f, 1.2f}, 0.45f, 1.00f, 70, 160},
			 {KIND_ION_CHARGE,   {1.2f, 1.2f, 1.8f, 2.6f}, 0.40f, 0.85f, 80, 180},
			 {KIND_RAIN,         {2.6f, 3.0f, 3.0f, 2.6f}, 0.45f, 1.00f, 70, 160}},
			1.1f, 1.0f, 0.40f, 0.9f,
			0.04f, {0.44f, 0.29f, 0.24f},
				{1.26f, 0.98f, 0.70f}, {0.88f, 0.90f, 1.06f}, {1.0f, 1.0f, 1.0f, 0.7f}, 0.28f,
				{0.96f, 0.98f, 1.12f}, {0.86f, 0.90f, 1.16f}, 0.0f,
				{1.06f, 0.99f, 0.92f}, {1.06f, 0.98f, 1.08f}},
		// Pacific Northwest: a clean coast slipping into Tiberium's grip. Deep river fog, long rain and squalls off the sea, spores of the
		// infested trees, mire gas in the hollows and puffs of poison gas over swamp, and a yellow-olive charge before a rare storm.
		// Copper and indigo sunsets, silver-green daylight, a little dimmed by the overcast and never greyed, and silvery moonlight.
		{"Pacific Northwest", {{KIND_PNW_SPORES, 0.16f}, {KIND_NONE, 0.0f}}, 330.0f, 0.72f,
			{{KIND_RIVER_FOG,      {3.2f, 0.5f, 1.5f, 1.6f}, 0.45f, 0.90f, 110, 230},
			 {KIND_RAIN,           {1.6f, 2.2f, 2.0f, 1.8f}, 0.40f, 0.90f, 140, 280},
			 {KIND_COASTAL_SQUALL, {0.8f, 1.3f, 1.4f, 1.1f}, 0.45f, 1.00f, 70,  150},
			 {KIND_SPORE_BLOOM,    {0.6f, 1.1f, 1.2f, 1.0f}, 0.40f, 0.88f, 40,  90},
			 {KIND_MIRE_GAS,       {1.3f, 0.3f, 1.3f, 1.8f}, 0.45f, 0.95f, 90,  190},
			 {KIND_OLIVE_CHARGE,   {0.4f, 0.6f, 1.2f, 1.4f}, 0.45f, 0.95f, 80,  170},
			 {KIND_POISON_GAS,     {1.6f, 0.8f, 1.6f, 2.4f}, 0.70f, 1.00f, 140, 290}},
			0.75f, 0.90f, 0.25f, 0.9f, 0.0f, {1.0f, 1.0f, 1.0f},
				{0.97f, 1.05f, 0.96f}, {0.90f, 1.06f, 1.00f}, {0.95f, 0.70f, 1.00f, 0.90f}, 0.0f,
				{0.80f, 1.08f, 1.00f}, {0.66f, 1.12f, 1.04f}, 0.10f,
				{0.99f, 1.03f, 0.98f}, {0.86f, 1.10f, 1.00f},
				{1.30f, 1.04f, 1.40f}, 0.40f,
				{1.26f, 0.98f, 0.78f}, {0.90f, 1.01f, 0.99f},
				{1.42f, 0.92f, 0.62f}, {0.72f, 0.80f, 1.24f}},
		// Tokyo (Autumn Blue Zone): clean GDI metropolis in late autumn (koyo). Tumbling maple & ginkgo leaves,
		// silver-blue harbor dawn mist, crisp neutral-cool akisame rain and Pacific typhoon squalls; zero spores,
		// gas or ion-storm grime. Crisp autumn daylight, vermilion-indigo sunsets, and deep navy-slate neon nights.
		{"Tokyo", {{KIND_AUTUMN_LEAVES, 0.18f}, {KIND_NONE, 0.0f}}, 330.0f, 0.65f,
			{{KIND_HARBOR_MIST,    {3.0f, 0.3f, 1.0f, 1.2f}, 0.40f, 0.85f, 100, 220},
			 {KIND_AUTUMN_LEAVES,  {1.2f, 2.2f, 2.0f, 0.6f}, 0.45f, 1.00f, 90,  210},
			 {KIND_AUTUMN_RAIN,    {1.4f, 1.6f, 2.0f, 2.2f}, 0.40f, 0.90f, 120, 260},
			 {KIND_TYPHOON_SQUALL, {0.5f, 0.7f, 1.2f, 1.1f}, 0.50f, 1.00f, 60,  140},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0},
			 {KIND_NONE, {0, 0, 0, 0}, 0, 0, 0, 0}},
			0.85f, 1.00f, 0.22f, 0.65f, 0.0f, {1.0f, 1.0f, 1.0f},
				{1.03f, 1.00f, 0.95f}, {0.92f, 0.96f, 1.07f}, {0.95f, 0.75f, 1.00f, 0.95f}, 0.0f,
				{0.84f, 0.94f, 1.16f}, {0.70f, 0.82f, 1.24f}, 0.0f,
				{1.00f, 1.00f, 0.99f}, {0.84f, 0.93f, 1.14f},
				{0.82f, 0.92f, 1.18f}, 0.25f,
				{1.28f, 0.98f, 0.80f}, {0.82f, 0.92f, 1.12f},
				{1.32f, 0.94f, 0.68f}, {0.76f, 0.82f, 1.22f}},
		{"Badlands", {{KIND_TIB_SPORES, 0.09f}, {KIND_NONE, 0.0f}}, 260.0f, 0.67f,
			{{KIND_HEAT_SHIMMER, {0.0f, 2.1f, 0.4f, 0.0f}, 0.35f, 0.80f, 80, 170},
			 {KIND_DUST_DEVIL,   {0.0f, 0.48f, 0.18f, 0.0f}, 0.50f, 0.90f, 19, 42},
			 {KIND_TIB_HAZE,     {0.4f, 0.7f, 1.0f, 0.2f}, 0.35f, 0.85f, 50, 130},
			 {KIND_RAIN,         {1.0f, 0.5f, 1.3f, 0.7f}, 0.50f, 1.00f, 40, 90},
			 {KIND_CRYSTAL_DUST, {0.4f, 0.8f, 1.0f, 0.9f}, 0.35f, 0.65f, 45, 100},
			 {KIND_NONE,         {0.0f, 0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 0, 0}},
			1.20f, 1.34f, 0.26f, 0.65f, 0.0f, {1.0f, 1.0f, 1.0f},
				{1.10f, 1.01f, 0.91f}, {1.19f, 0.93f, 1.08f}, {0.8f, 0.55f, 0.95f, 1.0f}, 0.0f,
				{1.21f, 0.96f, 0.82f}, {1.08f, 0.89f, 1.09f}, 0.0f,
				{1.03f, 1.0f, 0.95f}, {0.94f, 0.95f, 1.13f}},
	};
	return table[std::clamp(static_cast<int>(env), 0, static_cast<int>(ENV_COUNT) - 1)];
}

// How a mode changes what the profile gives.
struct ModeScale {
	float DustScale;		// Dusting level multiplier (0 = none).
	float EventChance;		// Multiplies the profile's chance of an event.
	float EventLevel;		// Multiplies an event's level.
	float EventCap;			// An event's level never exceeds this.
};

inline ModeScale Get_Mode_Scale(Mode mode)
{
	switch (mode) {
		case MODE_OFF:    return {0.0f, 0.0f, 0.0f, 0.0f};
		case MODE_LIGHT:  return {1.0f, 0.40f, 0.60f, 0.55f};
		case MODE_VARIED: return {1.0f, 1.0f, 1.0f, 1.0f};
		case MODE_HEAVY:  return {1.7f, 1.5f, 1.2f, 1.0f};
		default:          return {1.0f, 0.40f, 0.60f, 0.55f};
	}
}

/// A map or mission's request: a pinned event kind and level (0..1), and a pinned environment.
struct Override {
	Kind What = KIND_NONE;
	float Level = 0.0f;
	bool Quiet = false;		// The scenario pins the director's weather: no random events, the dusting stays.
};

/// The day clock the schedule reads: hour of day at a frame, if the map has a time of day.
struct Clock {
	float DayFrames = 0.0f;		// Frames per full day; 0 = no clock (noon).
	float StartHour = 8.0f;
	float Hour_At(int frame) const
	{
		if (DayFrames <= 1.0f) {
			return 12.0f;
		}
		float h = StartHour + static_cast<float>(frame) * 24.0f / DayFrames;
		return h - 24.0f * std::floor(h / 24.0f);
	}
};

constexpr int FRAMES_PER_SECOND = 15;
constexpr float RAMP_SECONDS = 20.0f;

struct State {
	Kind Event = KIND_NONE;
	float EventLevel = 0.0f;			// 0..1 after ramps.
	Kind Dust[2] = {KIND_NONE, KIND_NONE};
	float DustLevel[2] = {0.0f, 0.0f};
	float Gust = 0.5f;					// 0..1.
	float WindScale = 1.0f;
	float WindWander = 0.0f;			// Radians, offset of the heading from the wind right now.
	float Night = 0.0f;
	float Fog = 0.0f;
	float FogRgb[3] = {1.0f, 1.0f, 1.0f};
	float Heat = 0.0f;
	float Strikes = 0.0f;				// Dry flashes per minute.
	float SeaWind = 0.0f;				// Presentation inputs for the sea state (0..1).
	float SeaRain = 0.0f;
	float SeaDust = 0.0f;
	float Wind = 0.0f;					// Extra wind for trees (0..1).
	float HazeFog = 0.0f;				// The standing haze's share of Fog.
	float GradeSun[3] = {1.0f, 1.0f, 1.0f};
	float GradeSky[3] = {1.0f, 1.0f, 1.0f};
	float GradeMix = 0.0f;				// 0..1 now: the profile's grade at this hour.
	float Desat = 0.0f;
	float Dim = 0.0f;
	float WorldTint[3] = {1.0f, 1.0f, 1.0f};	// The picture's multiply now, between DayTint and NightTint.
	float MoonLift[3] = {0.0f, 0.0f, 0.0f};		// The moonlight added now.
	float StormKeep = 1.0f;				// How much of the environment's look a director's storm leaves, 1 none .. 0.
};

inline std::uint32_t Hash3(std::uint32_t a, std::uint32_t b, std::uint32_t c)
{
	std::uint32_t h = a * 0x9E3779B1u;
	h ^= (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= (c + 0x165667B1u) * 0xC2B2AE3Du;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}

inline float Unit(std::uint32_t h)
{
	return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
}

inline float Smooth(float x)
{
	x = std::clamp(x, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

/// Day-part weight index blend: weights for dawn (4..9), day (9..17), dusk (17..21) and night (21..4) at an hour.
inline void Daypart_Mix(float hour, float mix[4])
{
	auto band = [hour](float a, float b, float c, float d) {
		// 0 below a, rising to 1 by b, 1 until c, falling to 0 by d (hours, no wrap).
		if (hour <= a || hour >= d) return 0.0f;
		if (hour < b) return Smooth((hour - a) / (b - a));
		if (hour <= c) return 1.0f;
		return 1.0f - Smooth((hour - c) / (d - c));
	};
	mix[0] = band(3.5f, 5.0f, 7.0f, 9.5f);
	mix[1] = band(7.5f, 10.0f, 15.5f, 18.0f);
	mix[2] = band(15.5f, 17.5f, 19.5f, 21.5f);
	float const night_late = band(19.5f, 22.0f, 25.0f, 26.0f);
	float const night_early = (hour < 5.0f) ? 1.0f - Smooth((hour - 3.5f) / 1.5f) : 0.0f;
	mix[3] = std::max(night_late, night_early);
	float sum = mix[0] + mix[1] + mix[2] + mix[3];
	if (sum < 0.001f) {
		mix[1] = 1.0f;
		sum = 1.0f;
	}
	for (int i = 0; i < 4; i++) {
		mix[i] /= sum;
	}
}

inline float Night_At(float hour)
{
	float mix[4];
	Daypart_Mix(hour, mix);
	return mix[3] + 0.25f * (mix[0] + mix[2]);
}

/// Smooth value noise 0..1 at t: one hashed knot per unit.
inline float Noise(float t, std::uint32_t seed, std::uint32_t salt)
{
	float const f = std::floor(t);
	float const u = Smooth(t - f);
	int const i = static_cast<int>(f);
	float const a = Unit(Hash3(seed, static_cast<std::uint32_t>(i), salt));
	float const b = Unit(Hash3(seed, static_cast<std::uint32_t>(i + 1), salt));
	return a + (b - a) * u;
}

inline float Gust_At(Profile const & p, int frame, std::uint32_t seed)
{
	float const t = static_cast<float>(frame) / static_cast<float>(FRAMES_PER_SECOND);
	float const slow = Noise(t / 7.0f, seed, 0x61u);
	float const fast = Noise(t / 2.5f, seed, 0x62u);
	float const g = Smooth((0.65f * slow + 0.35f * fast - 0.25f) / 0.5f);
	return std::clamp(0.5f + (g - 0.5f) * std::clamp(p.GustScale, 0.0f, 2.0f), 0.0f, 1.0f);
}

/// Picks the event of the slot, or KIND_NONE. Pure function of the slot, seed, environment and day part.
struct SlotEvent {
	Kind What = KIND_NONE;
	float StartSec = 0.0f;		// From the slot start.
	float LengthSec = 0.0f;
	float Level = 0.0f;
};

inline SlotEvent Slot_Event(Env env, Mode mode, int slot, std::uint32_t seed, Clock const & clock)
{
	SlotEvent ev;
	Profile const & p = Get_Profile(env);
	ModeScale const ms = Get_Mode_Scale(mode);
	std::uint32_t const k = static_cast<std::uint32_t>(slot);
	std::uint32_t const e = static_cast<std::uint32_t>(env) * 0x10001u;
	float const chance = std::clamp(p.EventChance * ms.EventChance, 0.0f, 0.9f);
	if (Unit(Hash3(seed ^ e, k, 0xA1u)) >= chance) {
		return ev;
	}
	// The day part at the middle of the slot.
	int const mid_frame = static_cast<int>((static_cast<float>(slot) + 0.5f) * p.SlotSeconds * FRAMES_PER_SECOND);
	float mix[4];
	Daypart_Mix(clock.Hour_At(mid_frame), mix);
	float weight[ATMO_MAX_EVENTS];
	float total = 0.0f;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		EventEntry const & en = p.Events[i];
		float w = 0.0f;
		if (en.What != KIND_NONE) {
			w = en.Weight[0] * mix[0] + en.Weight[1] * mix[1] + en.Weight[2] * mix[2] + en.Weight[3] * mix[3];
		}
		weight[i] = w;
		total += w;
	}
	if (total <= 0.0001f) {
		return ev;
	}
	float pick = Unit(Hash3(seed ^ e, k, 0xB2u)) * total;
	int chosen = 0;
	for (int i = 0; i < ATMO_MAX_EVENTS; i++) {
		if (weight[i] <= 0.0f) {
			continue;
		}
		chosen = i;
		if (pick < weight[i]) {
			break;
		}
		pick -= weight[i];
	}
	EventEntry const & en = p.Events[chosen];
	float const r_len = Unit(Hash3(seed ^ e, k, 0xC3u));
	float const r_lvl = Unit(Hash3(seed ^ e, k, 0xD4u));
	float const r_start = Unit(Hash3(seed ^ e, k, 0xE5u));
	float length = en.LengthLo + (en.LengthHi - en.LengthLo) * r_len;
	float const slot_s = p.SlotSeconds;
	length = std::min(length, slot_s - 2.0f * RAMP_SECONDS);
	float const room = std::max(slot_s - length, 0.0f);
	ev.What = en.What;
	ev.LengthSec = length;
	ev.StartSec = room * (0.1f + 0.8f * r_start);
	float level = (en.LevelLo + (en.LevelHi - en.LevelLo) * r_lvl) * ms.EventLevel;
	ev.Level = std::clamp(std::min(level, ms.EventCap), 0.0f, 1.0f);
	return ev;
}

/// The atmosphere at a frame.
inline State Evaluate(Env env, Mode mode, int frame, std::uint32_t seed, Clock const & clock, Override const & ovr)
{
	State s;
	Profile const & p = Get_Profile(env);
	frame = std::max(frame, 0);
	float const night = Night_At(clock.Hour_At(frame));
	// The ground has to be read at night without an atmosphere too. The light then brings the tint of the night, which nothing else gives.
	for (int c = 0; c < 3; c++) {
		s.MoonLift[c] = p.MoonLift[c] * std::clamp(night, 0.0f, 1.0f) * ((mode == MODE_OFF) ? MoonLiftLook::PLAIN * p.NightTint[c] : 1.0f);
	}
	if (mode == MODE_OFF) {
		return s;
	}
	ModeScale const ms = Get_Mode_Scale(mode);
	float const sec = static_cast<float>(frame) / static_cast<float>(FRAMES_PER_SECOND);
	float hour_mix[4];
	Daypart_Mix(clock.Hour_At(frame), hour_mix);
	s.Night = night;
	bool const has_dawn = (p.DawnSun[0] + p.DawnSun[1] + p.DawnSun[2]) > 0.01f;
	bool const has_dusk = (p.DuskSun[0] + p.DuskSun[1] + p.DuskSun[2]) > 0.01f;
	for (int c = 0; c < 3; c++) {
		float sun = p.GradeSun[c] + (p.NightSun[c] - p.GradeSun[c]) * s.Night;
		float sky = p.GradeSky[c] + (p.NightSky[c] - p.GradeSky[c]) * s.Night;
		if (has_dawn && hour_mix[0] > 0.0f) {
			sun += (p.DawnSun[c] - sun) * hour_mix[0];
			sky += (p.DawnSky[c] - sky) * hour_mix[0];
		}
		if (has_dusk && hour_mix[2] > 0.0f) {
			sun += (p.DuskSun[c] - sun) * hour_mix[2];
			sky += (p.DuskSky[c] - sky) * hour_mix[2];
		}
		s.GradeSun[c] = sun;
		s.GradeSky[c] = sky;
	}
	for (int i = 0; i < 4; i++) {
		s.GradeMix += hour_mix[i] * p.GradeGain[i];
	}
	s.GradeMix = std::clamp(s.GradeMix, 0.0f, 1.0f);
	s.Desat = p.Desat;
	s.Dim = p.Dim;
	for (int c = 0; c < 3; c++) {
		s.WorldTint[c] = p.DayTint[c] + (p.NightTint[c] - p.DayTint[c]) * std::clamp(s.Night, 0.0f, 1.0f);
	}
	s.WindScale = p.WindScale;
	s.Gust = Gust_At(p, frame, seed);
	s.WindWander = (Noise(sec / 40.0f, seed, 0x71u) - 0.5f) * 2.0f * p.WindWander;

	// The dusting breathes between 70 % and 100 % over a few minutes and thins at night.
	float const breath = 0.70f + 0.30f * Noise(sec / 90.0f, seed, 0x72u);
	float const night_keep = 1.0f - (1.0f - p.NightDust) * s.Night;
	for (int i = 0; i < 2; i++) {
		s.Dust[i] = p.Dust[i].What;
		float night_k = night_keep;
		if (p.Dust[i].What == KIND_DIAMOND_DUST || p.Dust[i].What == KIND_TEAL_SPORES
			|| p.Dust[i].What == KIND_TIB_SPORES || p.Dust[i].What == KIND_VINIFERA_SPORES
			|| p.Dust[i].What == KIND_PNW_SPORES) {
			night_k = 1.0f;		// These glow in the dark.
		}
		s.DustLevel[i] = std::clamp(p.Dust[i].Level * ms.DustScale * breath * night_k, 0.0f, 1.0f);
		if (s.Dust[i] != KIND_NONE && s.DustLevel[i] > 0.0f) {
			KindInfo const & dki = Info(s.Dust[i]);
			float const gust_k = 0.6f + 0.8f * s.Gust;
			s.SeaWind = std::max(s.SeaWind, std::clamp(dki.SeaWind * s.DustLevel[i] * gust_k, 0.0f, 1.0f));
			s.Wind = std::max(s.Wind, std::clamp(dki.Wind * s.DustLevel[i] * gust_k, 0.0f, 1.0f));
		}
	}

	// The standing haze: the environment's baseline air (Mutated: dim Tiberium green), scaled with the dusting level.
	float const haze = std::clamp(p.Haze * ms.DustScale, 0.0f, 0.3f);
	if (haze > 0.0f) {
		s.Fog = haze;
		s.HazeFog = haze;
		for (int c = 0; c < 3; c++) {
			s.FogRgb[c] = p.HazeRgb[c];
		}
	}

	Kind event = KIND_NONE;
	float level = 0.0f;
	if (ovr.What != KIND_NONE) {
		event = ovr.What;
		level = std::clamp(ovr.Level, 0.0f, 1.0f);
	} else if (!ovr.Quiet) {
		int const slot_frames = std::max(1, static_cast<int>(p.SlotSeconds * FRAMES_PER_SECOND));
		int const slot = frame / slot_frames;
		SlotEvent const ev = Slot_Event(env, mode, slot, seed, clock);
		if (ev.What != KIND_NONE) {
			float const t = static_cast<float>(frame - slot * slot_frames) / static_cast<float>(FRAMES_PER_SECOND) - ev.StartSec;
			float const rise = Smooth(t / RAMP_SECONDS);
			float const fall = Smooth((ev.LengthSec - t) / RAMP_SECONDS);
			float const k = std::min(rise, fall);
			if (t > -0.0001f && t < ev.LengthSec && k > 0.0f) {
				event = ev.What;
				level = ev.Level * k;
			}
		}
	}
	if (event != KIND_NONE && level > 0.0f) {
		KindInfo const & ki = Info(event);
		s.Event = event;
		s.EventLevel = level;
		s.Fog = ki.Fog * level * ((event == KIND_RIVER_FOG || event == KIND_HARBOR_MIST) ? 1.0f - NIGHT_FOG_LESS * night : 1.0f);
		for (int c = 0; c < 3; c++) {
			s.FogRgb[c] = ki.FogRgb[c];
		}
		if (haze > s.Fog) {
			// The standing haze is the floor; the event's fog tints it by its share.
			float const share = s.Fog / (s.Fog + haze);
			for (int c = 0; c < 3; c++) {
				s.FogRgb[c] = p.HazeRgb[c] + (ki.FogRgb[c] - p.HazeRgb[c]) * share;
			}
			s.Fog = haze;
		}
		s.Heat = ki.Heat * level * std::clamp(1.0f - 2.5f * s.Night, 0.0f, 1.0f);
		s.Strikes = ki.Strikes * level;
		float const gust_k = 0.6f + 0.8f * s.Gust;
		s.SeaWind = std::max(s.SeaWind, std::clamp(ki.SeaWind * level * gust_k, 0.0f, 1.0f));
		s.SeaRain = std::clamp(ki.SeaRain * level, 0.0f, 1.0f);
		s.SeaDust = std::clamp(ki.SeaDust * level, 0.0f, 1.0f);
		s.Wind = std::max(s.Wind, std::clamp(ki.Wind * level * gust_k, 0.0f, 1.0f));
	}
	return s;
}

/// The environment a game is in: an explicit request wins, then a biome the scenario file names
/// (the random map generator's), then the theatre's own (theatertraits.h).
inline Env Resolve_Env(int requested, int biome, Env of_theatre)
{
	if (requested >= 0 && requested < ENV_COUNT) {
		return static_cast<Env>(requested);
	}
	if (biome >= 0 && biome < ENV_COUNT) {
		return static_cast<Env>(biome);
	}
	return of_theatre;
}

/// Hook for an ion storm (or any storm the director raises): how much of the atmosphere survives it.
/// storm 0 gives 1, storm 1 gives 0, so the storm look owns the sky at its extreme.
inline float Storm_Suppression(float storm)
{
	return 1.0f - Smooth(std::clamp(storm, 0.0f, 1.0f));
}

/// The state with a storm's share taken out. storm_events (0..1) hides events as the director's
/// precipitation, dust storm or ion storm rises; storm_dust (0..1) thins the dusting less.
inline State Apply_Storm(State s, float storm_events, float storm_dust)
{
	float const k = Storm_Suppression(storm_events);
	float const d = 1.0f - 0.7f * std::clamp(storm_dust, 0.0f, 1.0f);
	s.StormKeep = k;
	s.EventLevel *= k;
	s.GradeMix *= k;
	s.Desat *= k;
	s.Dim *= k;
	for (int c = 0; c < 3; c++) {
		s.WorldTint[c] = 1.0f + (s.WorldTint[c] - 1.0f) * k;
		s.MoonLift[c] *= MoonLiftLook::CLOUDED + (1.0f - MoonLiftLook::CLOUDED) * k;
	}
	s.HazeFog *= k;
	s.Fog *= k;
	s.Heat *= k;
	s.Strikes *= k;
	s.SeaWind *= k;
	s.SeaRain *= k;
	s.SeaDust *= k;
	s.Wind *= k;
	if (s.EventLevel < 0.01f) {
		s.Event = KIND_NONE;
		s.EventLevel = 0.0f;
	}
	s.DustLevel[0] *= d;
	s.DustLevel[1] *= d;
	return s;
}

// Concrete rain/snow/dust/wind/cloud-floor contributions from an active atmosphere event.
struct WeatherInputs {
	float Rain = 0.0f;
	float Snow = 0.0f;
	float Dust = 0.0f;
	float Wind = 0.0f;
	float CloudFloor = 0.0f;
	bool Blizzard = false;
};

inline WeatherInputs Event_Weather_Inputs(State const & st)
{
	WeatherInputs out;
	out.Wind = std::clamp(std::max(st.Wind, st.SeaWind), 0.0f, 1.0f);
	out.Rain = std::clamp(st.SeaRain, 0.0f, 1.0f);
	out.Dust = std::clamp(st.SeaDust, 0.0f, 1.0f);
	float const lv = std::clamp(st.EventLevel, 0.0f, 1.0f);
	if (lv <= 0.01f) {
		return out;
	}
	switch (st.Event) {
		case KIND_RAIN:
			out.Rain = std::max(out.Rain, 0.70f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.75f * lv);
			break;
		case KIND_AUTUMN_RAIN:
			out.Rain = std::max(out.Rain, 0.75f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.78f * lv);
			break;
		case KIND_COASTAL_SQUALL:
			out.Rain = std::max(out.Rain, 0.85f * lv);
			out.Wind = std::max(out.Wind, 0.70f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.90f * lv);
			break;
		case KIND_TYPHOON_SQUALL:
			out.Rain = std::max(out.Rain, 0.92f * lv);
			out.Wind = std::max(out.Wind, 0.80f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.94f * lv);
			break;
		case KIND_MIRE_GAS:
			out.CloudFloor = std::max(out.CloudFloor, 0.22f * lv);
			break;
		case KIND_ACID_DRIZZLE:
			out.Rain = std::max(out.Rain, 0.35f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.55f * lv);
			break;
		case KIND_ACID_SHOWER:
			out.Rain = std::max(out.Rain, 0.85f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.85f * lv);
			break;
		case KIND_SLEET:
			out.Rain = std::max(out.Rain, 0.55f * lv);
			out.Snow = std::max(out.Snow, 0.35f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.70f * lv);
			break;
		case KIND_WET_SNOW:
			out.Snow = std::max(out.Snow, 0.80f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.75f * lv);
			break;
		case KIND_FLURRY:
			out.Snow = std::max(out.Snow, 0.35f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.45f * lv);
			break;
		case KIND_SPINDRIFT:
			out.Snow = std::max(out.Snow, 0.45f * lv);
			out.Wind = std::max(out.Wind, 0.55f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.45f * lv);
			break;
		case KIND_WHITEOUT:
			out.Snow = std::max(out.Snow, 0.95f * lv);
			out.Dust = std::max(out.Dust, 0.85f * lv);
			out.Wind = std::max(out.Wind, 0.85f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.90f * lv);
			out.Blizzard = lv > 0.15f;
			break;
		case KIND_OCHRE_STORM:
			out.Dust = std::max(out.Dust, 0.85f * lv);
			out.Wind = std::max(out.Wind, 0.75f * lv);
			out.CloudFloor = std::max(out.CloudFloor, 0.35f * lv);
			break;
		case KIND_GROUND_MIST:
		case KIND_ICE_FOG:
		case KIND_VALLEY_MIST:
		case KIND_TIB_HAZE:
		case KIND_RIVER_FOG:
		case KIND_HARBOR_MIST:
			out.CloudFloor = std::max(out.CloudFloor, 0.25f * lv);
			break;
		case KIND_OLIVE_CHARGE:
			out.CloudFloor = std::max(out.CloudFloor, 0.45f * lv);
			break;
		default:
			break;
	}
	return out;
}

// Color-space and rich-fog tuning for the Pacific Northwest Blue-to-Yellow transition (render-only, pure).
struct CoastalLook {
	float RichFog = 0.0f;						// 0 off (other environments and full night), 0..1 linear Beer-Lambert two-tone fog.
	float Vibrance = 0.0f;						// Selective chroma boost (+0.22 sunset, +0.12 sunbreak) or drop in rain/fog.
	float OliveShift = 0.0f;					// Subtle Blue->Yellow midtone olive souring during mire gas / olive charge.
	float FogHeightLo = 1.30f;					// Valley density multiplier (1.55 in PNW).
	float FogHeightHi = 0.45f;					// Ridge density floor (0.20 in PNW).
	float FogSunRgb[3] = {0.92f, 0.90f, 0.84f};	// Sunlit/backlit upper fog scatter colour (luma-matched to the hour).
};

inline CoastalLook Evaluate_Coastal_Look(Env env, State const & st, float hour, float wet, float precip, float cloud, float ion)
{
	CoastalLook out;
	if (env != ENV_PACIFICNW && env != ENV_TOKYO) {
		return out;
	}
	float const keep = std::clamp(st.StormKeep * (1.0f - std::clamp(ion, 0.0f, 1.0f)), 0.0f, 1.0f);
	float mix[4];
	Daypart_Mix(hour, mix);
	float const dawn = mix[0];
	float const dusk = mix[2];
	float const night = mix[3];
	float const day = 1.0f - night;

	// Post-rain sunbreak: wet ground steaming as rain clears and clouds open.
	float const sunbreak = Smooth((wet - 0.30f) / 0.40f) * (1.0f - Smooth((precip - 0.05f) / 0.17f))
		* Smooth((cloud - 0.10f) / 0.25f) * (1.0f - Smooth((cloud - 0.62f) / 0.26f)) * day;

	if (env == ENV_TOKYO) {
		// Tokyo Autumn Blue Zone: linear Beer-Lambert fog across day/twilight (and modest linear neon punch-through
		// in misty/rainy nights), crisp autumn vibrance, rich vermilion-indigo sunsets, and zero Yellow-Zone olive souring.
		out.RichFog = std::clamp(0.35f + 0.65f * day, 0.0f, 1.0f);
		out.FogHeightLo = 1.40f;
		out.FogHeightHi = 0.28f;
		float vib = 0.06f * day + 0.10f * dusk + 0.05f * dawn + 0.06f * sunbreak
			- 0.05f * std::clamp(precip, 0.0f, 1.0f) - 0.05f * Smooth((st.Fog - 0.14f) / 0.20f);
		out.Vibrance = std::clamp(vib * keep, -0.12f, 0.28f);
		out.OliveShift = 0.0f;

		static float const tky_day[3]   = {0.88f, 0.93f, 0.98f};
		static float const tky_dawn[3]  = {0.98f, 0.84f, 0.72f};
		static float const tky_dusk[3]  = {1.00f, 0.62f, 0.42f};
		static float const tky_night[3] = {0.24f, 0.34f, 0.50f};
		for (int c = 0; c < 3; c++) {
			float const rgb = mix[0] * tky_dawn[c] + mix[1] * tky_day[c] + mix[2] * tky_dusk[c] + mix[3] * tky_night[c];
			out.FogSunRgb[c] = std::clamp(rgb, 0.0f, 1.0f);
		}
		return out;
	}

	out.RichFog = day;
	out.FogHeightLo = 1.55f;
	out.FogHeightHi = 0.20f;

	// Selective vibrance: lush copper-indigo sunset, fresh rain-washed sunbreak, gentler cool rain/fog.
	float vib = 0.06f * day + 0.18f * dusk + 0.08f * dawn + 0.10f * sunbreak - 0.12f * std::clamp(precip, 0.0f, 1.0f)
		- 0.10f * Smooth((st.Fog - 0.14f) / 0.20f);
	out.Vibrance = std::clamp(vib * keep, -0.20f, 0.28f);

	// Subtle Blue->Yellow chromatic souring during Mire gas and Olive charge before a full storm takes over.
	float olive = 0.0f;
	if (st.Event == KIND_MIRE_GAS) {
		olive = std::max(olive, 0.42f * st.EventLevel);
	} else if (st.Event == KIND_OLIVE_CHARGE) {
		olive = std::max(olive, 0.65f * st.EventLevel);
	}
	out.OliveShift = std::clamp(olive * keep, 0.0f, 0.75f);

	// Upper-fog backlit scatter colour: cool silver-mist by day, copper-peach at sunset, warm mist at dawn, silver-blue at night.
	static float const day_rgb[3]   = {0.88f, 0.94f, 0.92f};
	static float const dawn_rgb[3]  = {0.98f, 0.84f, 0.68f};
	static float const dusk_rgb[3]  = {1.00f, 0.66f, 0.44f};
	static float const night_rgb[3] = {0.42f, 0.52f, 0.58f};
	static float const olive_rgb[3] = {0.72f, 0.74f, 0.36f};
	for (int c = 0; c < 3; c++) {
		float rgb = mix[0] * dawn_rgb[c] + mix[1] * day_rgb[c] + mix[2] * dusk_rgb[c] + mix[3] * night_rgb[c];
		rgb += (olive_rgb[c] - rgb) * (0.55f * out.OliveShift);
		out.FogSunRgb[c] = std::clamp(rgb, 0.0f, 1.0f);
	}
	return out;
}

// Targeted sunbreak and misty twilight volumetric shafts (PNW and Tokyo autumn rain breaks / golden hour; pure, render-only).
inline float Sunbreak_Rays(Env env, float wet, float precip, float cloud, float fog, float daylight, float low_sun, float ion)
{
	if ((env != ENV_PACIFICNW && env != ENV_TOKYO) || ion > 0.35f) {
		return 0.0f;
	}
	float const ion_keep = 1.0f - Smooth(ion / 0.35f);
	float const sun_up = Smooth((daylight - 0.25f) / 0.35f);
	// Window 1: post-rain sunbreak through parting clouds over wet valleys. An overcast that follows rain covers about 0.68 of the sky
	// and is open to it; rain itself covers 0.83 and more.
	float const cloud_break = Smooth((cloud - 0.08f) / 0.20f) * (1.0f - Smooth((cloud - 0.62f) / 0.26f));
	float const post_rain = Smooth((wet - 0.28f) / 0.38f) * (1.0f - Smooth((precip - 0.04f) / 0.18f)) * cloud_break * sun_up;
	// Window 2: vibrant low-sun dawn/sunset rays cutting through coastal mist and broken clouds.
	float const misty_twilight = Smooth((low_sun - 0.25f) / 0.45f) * (0.35f + 0.65f * Smooth((fog - 0.05f) / 0.16f))
		* (1.0f - Smooth((cloud - 0.45f) / 0.25f)) * (1.0f - Smooth((precip - 0.15f) / 0.25f)) * sun_up;
	return std::clamp(std::max(post_rain * 1.0f, misty_twilight * 0.85f) * ion_keep, 0.0f, 1.0f);
}

}	// namespace Atmosphere
