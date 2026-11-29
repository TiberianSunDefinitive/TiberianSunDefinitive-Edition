/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef IONAURORA_H
#define IONAURORA_H

/*
 * The ion storm's aurora as light (render only). fs_worldfx_scene.sc Aurora_Light draws it per
 * pixel; Light below is the same field with the same numbers, so its statistics can be tested
 * without a GPU. A change to one must be made in the other. Nothing here is saved or read by
 * the simulation.
 *
 * The field lives on the map's ground plane (map pixels, y doubled, so a cell is 48 by 48) and on
 * the render clock in seconds. The plane is turned to the curtain heading, bent by a broad and a
 * finer warp of hashed value noise, and divided into a lattice whose rows are shifted against each
 * other. Each lattice cell holds at most one curtain: a short curved arc with a place, heading,
 * length, width, bend and life of its own, all hashed from the cell, so no two are alike and
 * nothing repeats in space or time. A curtain is never longer than its cell allows, about fifteen
 * map cells. Each one brightens and fades by itself within half a minute, and the whole lattice
 * drifts across the curtains at about a third of a cell a second. One side of a curtain fades
 * quickly and the other over a longer distance.
 * The storm's weather light is a grade of the whole scene: the picture is darkened (Storm_Dim) and
 * coloured between green and amber (Grade), the amber end being the map's own ion tint where the map
 * authors one. The aurora is light on top of that: it runs from the green of ionized air to amber and
 * never rests on one hue (Warmth says where between the two a place is at a time). The light is a
 * share, never negative: the shader adds it to the picture, mostly as a multiple of the colour already
 * there, so under a curtain the ground stands out lit from the darkened ground around it.
 */

#include <algorithm>
#include <cmath>

namespace IonAurora
{

// Look values. The shader holds the same literals.
inline constexpr float SCALE_PX = 960.0f;		// Ground pixels per noise unit (20 cells).
inline constexpr float WARP = 0.45f;			// Broad domain warp, noise units: what bends the curtains ...
inline constexpr float WARP_FINE = 0.12f;		// ... and a finer one ...
inline constexpr float WARP_FINE_FREQ = 1.9f;	// ... with a knot every 10 cells.
inline constexpr float CELL_ALONG = 1.00f;		// The lattice cell along the curtain heading, noise units (20 cells) ...
inline constexpr float CELL_ACROSS = 0.56f;		// ... and across it (11 cells).
inline constexpr float JITTER = 0.30f;			// A curtain's centre lies this share of a lattice cell from the cell's centre at most.
inline constexpr float HALF_LO = 0.23f;			// Half length of the shortest curtain, noise units (4.6 cells) ...
inline constexpr float HALF_HI = 0.37f;			// ... and of the longest (7.4 cells).
inline constexpr float WIDTH_LO = 0.13f;		// Half width of a curtain's near side where it is narrowest, noise units (2.6 cells) ...
inline constexpr float WIDTH_HI = 0.18f;		// ... and where it is widest (3.5 cells).
inline constexpr float TAIL = 1.6f;				// The far side of a curtain fades over this many half widths.
inline constexpr float TURN = 0.55f;			// A curtain's own heading differs from the sky's by this many radians at most.
inline constexpr float BEND = 0.6f;				// How far a curtain's ends curve away from its middle, as a share of its half length.
inline constexpr float END_FADE = 0.30f;		// A curtain fades out along its length from this share of its half length, so its ends are as soft as its sides.
inline constexpr float LIFE_S = 19.0f;			// Seconds per step of the noise a curtain brightens and fades by.
inline constexpr float LIFE_LO = 0.10f;			// A curtain is dark below this level of that noise ...
inline constexpr float LIFE_HI = 0.42f;			// ... and at its full light from this one.
inline constexpr float DRIFT_ALONG = 0.006f;	// Noise units a second the lattice moves along the heading ...
inline constexpr float DRIFT = 0.016f;			// ... and across it (15 px/s).
inline constexpr float WASH_SHARE = 0.50f;		// Light at the middle of a curtain ...
inline constexpr float FILAMENT_SHARE = 0.16f;	// ... and what its fine rays add at their brightest (times 1.15).
inline constexpr float GREEN[3] = { 0.52f, 0.96f, 0.30f };	// A band's core where the storm is greenest.
inline constexpr float AMBER[3] = { 1.00f, 0.74f, 0.30f };	// A band's fading edge, and its core's lean where the storm is warmest.
inline constexpr float GATE_LO = 0.14f;			// The slow gate on how active the sky is opens from this noise level ...
inline constexpr float GATE_HI = 0.40f;			// ... and is fully open from this one.
inline constexpr float GATE_FLOOR = 0.85f;		// Share of the light left where the gate is shut: no part of the map is without curtains.
inline constexpr float CORE_WARM = 0.40f;		// How far a band's core goes from green to amber at full warmth.
inline constexpr float EDGE_WARM = 0.45f;		// Amber share of a band's fading edge where the storm is greenest (1 at full warmth).

// Where between green (0) and amber (1) the storm is: a slow field over the map plus a drift of the whole sky.
inline constexpr float HUE_SCALE = 0.31f;		// Noise units of the hue field per unit of the bands' (a knot every 43 cells).
inline constexpr float HUE_DRIFT_X = 0.014f;	// The hue field moves this many of its units a second (a knot passes in about 56 s).
inline constexpr float HUE_DRIFT_Y = 0.011f;
inline constexpr float HUE_SPREAD = 1.6f;		// How far a place departs from the sky's warmth.

// Bright ground (snow, sand, concrete) shows a coloured light in full and has little room left under full light.
inline constexpr float BRIGHT_LO = 0.20f;		// Luma of the picture from which ground counts as bright ...
inline constexpr float BRIGHT_HI = 0.60f;		// ... and as bright in full.
inline constexpr float LIGHT_SOFTEN = 0.50f;	// Share of the aurora's colour taken to its own grey on bright ground.
inline constexpr float LIGHT_HOLD = 0.40f;		// Share of the aurora's light held back on bright ground ...
inline constexpr float LIGHT_HOLD_WHITE = 0.85f;	// ... rising to this on ground near full light ...
inline constexpr float WHITE_LO = 0.60f;			// ... from this luma ...
inline constexpr float WHITE_HI = 0.90f;			// ... to this one, so the brightest snow is not blown out.
inline constexpr float NIGHT_LO = 0.10f;		// At full night ground counts as bright from this luma ...
inline constexpr float NIGHT_HI = 0.40f;		// ... and in full from this one: snow at night is no brighter.
inline constexpr float NEUTRAL_NIGHT = 0.35f;	// Share of its own colour bright ground gives up to its grey at full night (a green light on the moon's blue snow is teal); none by day.

// What the shader does with the light: picture += (picture * LIGHT_MUL + LIGHT_ADD) * light.
inline constexpr float LIGHT_MUL = 1.70f;		// Multiple of what is there the light adds, so texture and relief stay.
inline constexpr float LIGHT_ADD = 0.09f;		// Share that glows in the air: the band's own colour over any ground, about 5 percent of full light at most.
inline constexpr float NIGHT_GAIN = 0.0f;		// Change of the light at full night: none, the glow in the air already counts for more on dark ground.

// The surge after a lightning strike: more light around where the bolt landed, nowhere else.
inline constexpr float SURGE_GAIN = 0.60f;		// Extra share of the aurora's light at the strike at the height of the surge ...
inline constexpr float SURGE_GLOW = 0.10f;		// ... and light of its own there, aurora or not.
inline constexpr float SURGE_RADIUS_PX = 1200.0f;	// It is down to 1/e this far from the strike, ground pixels (25 cells).
inline constexpr float SURGE_RGB[3] = { 1.00f, 0.90f, 0.66f };	// The surge's light: amber-white.

// How dark the storm is: the picture as a share of the same hour without a storm, before its colour.
inline constexpr float DIM_DAY = 0.62f;			// By day, where the map authors no storm ambient of its own.
inline constexpr float DIM_MAP_LO = 0.50f;		// A map's own storm ambient over its ambient is taken as the day's dim between this ...
inline constexpr float DIM_MAP_HI = 0.75f;		// ... and this.
inline constexpr float DIM_NIGHT_SHARE = 0.40f;	// Share of the day's darkening a storm takes at night, which is dark already.
inline constexpr float DIM_FLOOR = 0.30f;		// No strength darkens the picture below this.
inline constexpr float DAY_AMBIENT = 85.0f;		// A storm-free scenario ambient from here up is day ...
inline constexpr float NIGHT_AMBIENT = 45.0f;	// ... and from here down night.

// The storm's colour on the whole scene: a multiply per channel between two colours, each brought to luma 1 so the dim alone sets how dark the storm is.
inline constexpr float GRADE_GREEN[3] = { 0.80f, 1.00f, 0.45f };	// Where the storm is greenest.
inline constexpr float GRADE_AMBER[3] = { 1.00f, 0.80f, 0.40f };	// Where it is most amber, on a map that authors no ion tint of its own (or a blue one).
inline constexpr float GRADE_SHARE = 0.60f;		// Share of that colour on the scene in a full storm.
inline constexpr float GRADE_LEAN = 0.50f;		// The grade is at least this far toward its amber end (the map's colour) everywhere.

// Firelight (a bright, strongly warm pixel: a fire's or an explosion's pool) takes none of the exposure's gain above 1.
inline constexpr float FIRE_RED_LO = 0.35f;		// Red level from which a pixel can count as firelight ...
inline constexpr float FIRE_RED_HI = 0.65f;		// ... and counts in full.
inline constexpr float FIRE_WARM_LO = 0.22f;	// Red less blue from which it counts ...
inline constexpr float FIRE_WARM_HI = 0.45f;	// ... and counts in full.

// A lightning flash in a full ion storm, as shares of a plain storm's flash.
inline constexpr float FLASH_FAR_DAY = 1.0f;	// The lift of the whole view away from the strike by day ...
inline constexpr float FLASH_FAR_NIGHT = 1.0f;	// ... and at night.
inline constexpr float FLASH_NEAR_DAY = 1.0f;	// The lift at the strike by day (1 at night).
inline constexpr float FLASH_RADIUS = 1.0f;		// How far the strike's glow reaches.

// Tiberium in the storm (crystals, their haze and their light): share of its storm-free brightness.
inline constexpr float TIBERIUM_DAY = 0.85f;
inline constexpr float TIBERIUM_NIGHT = 0.75f;

// Drift of the slow parameters, seconds per noise step. The heading turns the field about the map's
// origin, so its rate times the distance from there is how fast far ground sweeps: keep it slow.
inline constexpr float HEADING_PERIOD_S = 600.0f;
inline constexpr float HEADING_SWING = 0.80f;	// Radians from the narrowest to the widest heading.
inline constexpr float WARM_PERIOD_S = 53.0f;
inline constexpr float ACTIVITY_PERIOD_S = 61.0f;

inline float Fract(float x)
{
	return x - std::floor(x);
}

inline float Smooth(float e0, float e1, float x)
{
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

inline float Hash(float x, float y)
{
	float a = Fract(x * 0.1031f);
	float b = Fract(y * 0.1031f);
	float c = Fract(x * 0.1031f);
	float const d = a * (b + 33.33f) + b * (c + 33.33f) + c * (a + 33.33f);
	a += d;
	b += d;
	c += d;
	return Fract((a + b) * c);
}

// Value noise 0..1, one hashed knot per unit, quintic fade.
inline float Noise(float x, float y)
{
	float const ix = std::floor(x);
	float const iy = std::floor(y);
	float fx = x - ix;
	float fy = y - iy;
	fx = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
	fy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
	float const a = Hash(ix, iy);
	float const b = Hash(ix + 1.0f, iy);
	float const c = Hash(ix, iy + 1.0f);
	float const d = Hash(ix + 1.0f, iy + 1.0f);
	return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

struct Sample
{
	float Rgb[3];	// The light's colour times its strength.
	float Light;	// Strength, 0 .. WASH_SHARE + 1.15 FILAMENT_SHARE (more in a surge beside the strike).
	float Wash;		// The curtains alone, 0 beside them .. 1 at the middle of one at its full light.
	float Warm;		// Where the place is between green (0) and amber (1).
};

/// <summary>
/// The slowly drifting parameters at t seconds: curtain heading (radians), the sky's warmth (0.2 .. 0.8)
/// and activity (0.75 .. 1.25). Smooth and without a period.
/// </summary>
inline void Drift(double t, float drift[3])
{
	auto slow = [t](float period, float lane) {
		return Noise(static_cast<float>(t / static_cast<double>(period)), lane);
	};
	drift[0] = 0.35f + HEADING_SWING * (slow(HEADING_PERIOD_S, 3.5f) - 0.5f);
	drift[1] = 0.20f + 0.60f * slow(WARM_PERIOD_S, 17.5f);
	drift[2] = 0.75f + 0.50f * slow(ACTIVITY_PERIOD_S, 41.5f);
}

/// <summary>
/// How much of a strike's surge reaches a point (dx, dy) ground pixels from where the bolt landed: 1 there, 0 far away.
/// </summary>
inline float Surge_Local(float dx, float dy)
{
	return std::exp(-(dx * dx + dy * dy) / (SURGE_RADIUS_PX * SURGE_RADIUS_PX));
}

/// <summary>
/// Where the storm's colour is between green (0) and amber (1) at ground point (gx, gy) (map pixels, y doubled)
/// and time t (seconds), for the drift parameters of that time.
/// </summary>
inline float Warmth(float gx, float gy, float t, float const drift[3])
{
	float const hx = gx / SCALE_PX * HUE_SCALE + 60.0f + t * HUE_DRIFT_X;
	float const hy = gy / SCALE_PX * HUE_SCALE + 3.0f - t * HUE_DRIFT_Y;
	return std::clamp((Noise(hx, hy) - 0.5f) * HUE_SPREAD + drift[1], 0.0f, 1.0f);
}

/// <summary>
/// The colour of a band's light for a warmth (0 .. 1) and the band's level there (0 at its fading edge .. 1).
/// </summary>
inline void Band_Rgb(float warm, float wash, float rgb[3])
{
	float const edge = 1.0f - Smooth(0.08f, 0.40f, wash);
	float const k = std::clamp(std::max(CORE_WARM * warm, edge * (EDGE_WARM + (1.0f - EDGE_WARM) * warm)), 0.0f, 1.0f);
	for (int c = 0; c < 3; ++c) {
		rgb[c] = GREEN[c] + (AMBER[c] - GREEN[c]) * k;
	}
}

/// <summary>
/// How much of a coloured light's colour bright ground of luma lum takes away: 0 on dark and middle ground, 1 from BRIGHT_HI up.
/// </summary>
inline float Bright(float lum)
{
	return Smooth(BRIGHT_LO, BRIGHT_HI, lum);
}

/// <summary>
/// How bright ground of luma lum counts for the aurora's softening and the neutral step: 0 dark .. 1 bright. At night (0 .. 1) from a lower level.
/// </summary>
inline float Night_Bright(float lum, float night)
{
	float const n = std::clamp(night, 0.0f, 1.0f);
	return Smooth(BRIGHT_LO + (NIGHT_LO - BRIGHT_LO) * n, BRIGHT_HI + (NIGHT_HI - BRIGHT_HI) * n, lum);
}

/// <summary>
/// The share of its own colour a pixel of luma lum gives up to its grey under aurora light of luma light, in a full storm:
/// none by day, on dark ground and away from the light, NEUTRAL_NIGHT on bright ground under a curtain at full night.
/// </summary>
inline float Neutral(float lum, float night, float light)
{
	float const n = std::clamp(night, 0.0f, 1.0f);
	return NEUTRAL_NIGHT * n * Night_Bright(lum, n) * std::clamp(light * 4.0f, 0.0f, 1.0f);
}

/// <summary>
/// How much a pixel of red r and blue b counts as firelight, 0 .. 1: that share of the exposure's gain above 1 is withheld from it.
/// </summary>
inline float Fire_Hold(float r, float b)
{
	return Smooth(FIRE_RED_LO, FIRE_RED_HI, r) * Smooth(FIRE_WARM_LO, FIRE_WARM_HI, r - b);
}

/// <summary>
/// The share of the aurora's light a pixel of luma lum takes, for how bright it counts (Night_Bright): all of it on dark and middle ground.
/// </summary>
inline float Light_Taken(float lum, float bright)
{
	return 1.0f - (LIGHT_HOLD + (LIGHT_HOLD_WHITE - LIGHT_HOLD) * Smooth(WHITE_LO, WHITE_HI, lum)) * bright;
}

/// <summary>
/// The curtain of lattice cell (ju, jv) at lattice position (cu, cv) and time t: 0 beside it .. 1 at its middle at full light.
/// </summary>
inline float Curtain(float cu, float cv, float ju, float jv, float t)
{
	float const h1 = Hash(ju, jv);
	float const h2 = Hash(ju + 37.0f, jv + 11.0f);
	float const h3 = Hash(ju + 71.0f, jv + 53.0f);
	float const h4 = Hash(ju + 113.0f, jv + 29.0f);
	float const h5 = Hash(ju + 5.0f, jv + 89.0f);
	float const ou = (cu - (ju + 0.5f + (h1 - 0.5f) * 2.0f * JITTER)) * CELL_ALONG;
	float const ov = (cv - (jv + 0.5f + (h2 - 0.5f) * 2.0f * JITTER)) * CELL_ACROSS;
	float const ang = (h3 - 0.5f) * 2.0f * TURN;
	float const ca = std::cos(ang);
	float const sa = std::sin(ang);
	float const u = ca * ou + sa * ov;
	float const half = HALF_LO + (HALF_HI - HALF_LO) * h4;
	float const v = (-sa * ou + ca * ov) - (h5 - 0.5f) * 2.0f * BEND * u * u / half;
	float const width = WIDTH_LO + (WIDTH_HI - WIDTH_LO) * Fract(h4 * 7.0f + h1 * 3.0f);
	float d = v / width;
	d = (d > 0.0f) ? d / TAIL : d;
	float const ends = 1.0f - Smooth(END_FADE, 1.0f, std::fabs(u) / half);
	float const life = Smooth(LIFE_LO, LIFE_HI, Noise(t / LIFE_S + h2 * 91.0f, h3 * 57.0f + ju * 0.37f));
	return std::exp(-d * d) * ends * life;
}

/// <summary>
/// The aurora's light at ground point (gx, gy) (map pixels, y doubled) and time t (seconds), for the
/// drift parameters of that time. surge is the surge that reaches the point (0 .. 1: the strike's surge
/// times Surge_Local); shimmer false holds the fine rays still (Reduce flashes).
/// </summary>
inline Sample Light(float gx, float gy, float t, float const drift[3], float surge, bool shimmer)
{
	float const qx = gx / SCALE_PX;
	float const qy = gy / SCALE_PX;
	float const w1x = Noise(qx * 0.47f + t * 0.006f, qy * 0.47f + 7.3f) - 0.5f;
	float const w1y = Noise(qx * 0.47f + 31.7f, qy * 0.47f - t * 0.005f) - 0.5f;
	float const ca = std::cos(drift[0]);
	float const sa = std::sin(drift[0]);
	float const w2x = Noise(qx * WARP_FINE_FREQ + 53.1f, qy * WARP_FINE_FREQ + t * 0.004f) - 0.5f;
	float const w2y = Noise(qx * WARP_FINE_FREQ - t * 0.003f, qy * WARP_FINE_FREQ + 87.7f) - 0.5f;
	float const px = (ca * qx + sa * qy) + w1x * WARP + w2x * WARP_FINE + t * DRIFT_ALONG;
	float const py = (-sa * qx + ca * qy) + w1y * WARP + w2y * WARP_FINE + t * DRIFT;

	// The curtains of the nine lattice cells around the point, joined so that overlapping ones never pass full light.
	float const cv = py / CELL_ACROSS;
	float const iv = std::floor(cv);
	float dark = 1.0f;
	for (int dj = -1; dj <= 1; ++dj) {
		float const jv = iv + static_cast<float>(dj);
		// Every other row is shifted half a cell.
		float const cu = px / CELL_ALONG + 0.5f * (jv - 2.0f * std::floor(jv * 0.5f));
		float const iu = std::floor(cu);
		for (int di = -1; di <= 1; ++di) {
			dark *= 1.0f - Curtain(cu, cv, iu + static_cast<float>(di), jv, t);
		}
	}
	float const wash = 1.0f - dark;
	// How active the sky is: a slow, large gate on rotated, warped coordinates, never shut.
	float const ax = (0.4267f * qx + 0.9044f * qy) * 0.17f + w1x * 0.3f;
	float const ay = (-0.9044f * qx + 0.4267f * qy) * 0.17f + w1y * 0.3f;
	float const gate = GATE_FLOOR + (1.0f - GATE_FLOOR) * Smooth(GATE_LO, GATE_HI, Noise(ax + 91.0f - t * 0.004f, ay + t * 0.003f));
	float const act = std::clamp(gate * drift[2], 0.0f, 1.0f);
	float const rays = shimmer ? 1.15f * Noise(px * 9.0f + t * 0.6f, py * 1.5f - t * 0.15f) : 0.5f;

	float const k = std::clamp(surge, 0.0f, 1.0f);
	float const calm = act * wash * (WASH_SHARE + FILAMENT_SHARE * rays);
	float const light = calm * (1.0f + SURGE_GAIN * k) + SURGE_GLOW * k;
	float const struck = calm * SURGE_GAIN * k + SURGE_GLOW * k;

	Sample s;
	s.Warm = Warmth(gx, gy, t, drift);
	float band[3];
	Band_Rgb(s.Warm, wash, band);
	for (int c = 0; c < 3; ++c) {
		s.Rgb[c] = band[c] * calm + SURGE_RGB[c] * struck;
	}
	s.Light = light;
	s.Wash = wash;
	return s;
}

/// <summary>
/// How much of the night a storm-free scenario ambient is: 0 by day (DAY_AMBIENT and up), 1 at night (NIGHT_AMBIENT and down).
/// </summary>
inline float Night_Share(int storm_free)
{
	return 1.0f - Smooth(NIGHT_AMBIENT, DAY_AMBIENT, static_cast<float>(storm_free));
}

/// <summary>
/// The day's dim on a map whose scenario ambient is ambient and whose storm ambient is ion_ambient: their ratio where the
/// map authors a darker storm, kept between DIM_MAP_LO and DIM_MAP_HI, and DIM_DAY where it authors none.
/// </summary>
inline float Day_Dim(int ion_ambient, int ambient)
{
	if (ambient <= 0 || ion_ambient <= 0 || ion_ambient >= ambient) {
		return DIM_DAY;
	}
	return std::clamp(static_cast<float>(ion_ambient) / static_cast<float>(ambient), DIM_MAP_LO, DIM_MAP_HI);
}

/// <summary>
/// The storm's dim for a storm-free scenario ambient: day_dim by day and DIM_NIGHT_SHARE of that darkening at night,
/// the darkening scaled by strength (1 as tuned).
/// </summary>
inline float Storm_Dim(int storm_free, float day_dim = DIM_DAY, float strength = 1.0f)
{
	float const dark = (1.0f - day_dim) * std::max(strength, 0.0f);
	return std::max(1.0f - dark * (1.0f + (DIM_NIGHT_SHARE - 1.0f) * Night_Share(storm_free)), DIM_FLOOR);
}

/// <summary>
/// The share of the storm's colour on the scene in a storm of strength storm (0 .. 1), scaled by strength (1 as tuned).
/// </summary>
inline float Grade_Share(float storm, float strength = 1.0f)
{
	return std::clamp(GRADE_SHARE * std::max(strength, 0.0f), 0.0f, 1.0f) * std::clamp(storm, 0.0f, 1.0f);
}

/// <summary>
/// A grade colour brought to luma 1, so multiplying by it changes the colour and not the level.
/// </summary>
inline void Grade_Level(float const rgb[3], float out[3])
{
	float const luma = std::max(0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2], 0.05f);
	for (int c = 0; c < 3; ++c) {
		out[c] = rgb[c] / luma;
	}
}

/// <summary>
/// The amber end of the grade at luma 1: the map's ion tint (percent a channel, 100 neutral) where the map authors a
/// storm colour that is not blue, GRADE_AMBER otherwise.
/// </summary>
inline void Grade_Amber(int const ion_tint[3], float out[3])
{
	float rel[3];
	for (int c = 0; c < 3; ++c) {
		rel[c] = static_cast<float>(std::max(ion_tint[c], 0)) / 100.0f;
	}
	float const hi = std::max(rel[0], std::max(rel[1], rel[2]));
	float const lo = std::min(rel[0], std::min(rel[1], rel[2]));
	bool const authored = hi > 0.0f && hi - lo > 0.04f * hi && rel[2] <= rel[0] && rel[2] <= rel[1];
	Grade_Level(authored ? rel : GRADE_AMBER, out);
}

/// <summary>
/// The grade's multiply per channel where the storm's warmth is warm (0 .. 1), for its share on the scene and its amber
/// end (Grade_Amber).
/// </summary>
inline void Grade(float warm, float share, float const amber[3], float out[3])
{
	float green[3];
	Grade_Level(GRADE_GREEN, green);
	float const k = GRADE_LEAN + (1.0f - GRADE_LEAN) * std::clamp(warm, 0.0f, 1.0f);
	for (int c = 0; c < 3; ++c) {
		out[c] = 1.0f + (green[c] + (amber[c] - green[c]) * k - 1.0f) * share;
	}
}

/// <summary>
/// The aurora's strength for a storm-free scenario ambient: 1 by day, 1 + NIGHT_GAIN at night, scaled by strength (1 as tuned).
/// </summary>
inline float Aurora_Gain(int storm_free, float strength = 1.0f)
{
	return (1.0f + NIGHT_GAIN * Night_Share(storm_free)) * std::max(strength, 0.0f);
}

/// <summary>
/// In an ion storm of strength storm (0 .. 1), a flash's lift of the whole view away from its strike as a share of a plain storm's.
/// </summary>
inline float Flash_Far(int storm_free, float storm)
{
	float const full = FLASH_FAR_DAY + (FLASH_FAR_NIGHT - FLASH_FAR_DAY) * Night_Share(storm_free);
	return 1.0f + (full - 1.0f) * std::clamp(storm, 0.0f, 1.0f);
}

/// <summary>
/// Likewise the lift at the strike itself.
/// </summary>
inline float Flash_Near(int storm_free, float storm)
{
	float const full = FLASH_NEAR_DAY + (1.0f - FLASH_NEAR_DAY) * Night_Share(storm_free);
	return 1.0f + (full - 1.0f) * std::clamp(storm, 0.0f, 1.0f);
}

/// <summary>
/// Tiberium's brightness in a storm of strength storm (0 .. 1) as a share of its storm-free brightness.
/// </summary>
inline float Tiberium_Share(int storm_free, float storm)
{
	float const full = TIBERIUM_DAY + (TIBERIUM_NIGHT - TIBERIUM_DAY) * Night_Share(storm_free);
	return 1.0f + (full - 1.0f) * std::clamp(storm, 0.0f, 1.0f);
}

/// <summary>
/// The storm's exposure gain on the picture: the scene is shown at dim (0 .. 1) of what the same hour
/// gives without a storm, whatever ambient the storm left in the cells. storm_free and current are
/// scenario ambient levels; share (0 .. 1) eases the gain in and out with the storm.
/// </summary>
inline float Exposure_Gain(int storm_free, int current, float dim, float share, float max_gain)
{
	float const ratio = std::clamp(static_cast<float>(std::max(storm_free, 1)) / static_cast<float>(std::max(current, 1)), 1.0f, max_gain);
	float const k = std::clamp(share, 0.0f, 1.0f);
	return std::clamp(1.0f + (ratio * dim - 1.0f) * k, 0.25f, max_gain);
}

/// <summary>
/// The exposure curve the shader applies per channel: a plain multiply below 1; above 1 the dark and
/// middle tones take the whole gain, bright ground (snow, concrete) most of it, and 1 stays 1, so
/// lights, fires and Tiberium are not pushed to white. The shader first withholds Fire_Hold of the gain above 1.
/// </summary>
inline float Expose(float c, float gain)
{
	if (gain <= 1.0f) {
		return c * gain;
	}
	float const g2 = gain * gain;
	float const c2 = c * c;
	return c * gain / std::sqrt(std::sqrt(1.0f + (g2 * g2 - 1.0f) * c2 * c2));
}

}	// namespace IonAurora

#endif
