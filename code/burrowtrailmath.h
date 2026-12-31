/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

/*
 * Pure presentation math for subterranean units travelling below ground: surface classification,
 * viewer entitlement checks, ridge and furrow sizing, settlement curves over ~3 seconds, and
 * segment continuity across ramps and height steps. No engine types, nothing saved, never read
 * by the simulation. Unit-tested standalone in tests/burrowtrailmath.
 */
namespace BurrowTrailMath {

enum class SurfaceMode : uint8_t {
	NONE = 0,		// Over a building or outside the map: draw nothing.
	DUST_ONLY = 1,	// Pavement, roads, bridges, water, cliffs, ice, walls: faint dust only.
	SOIL = 2		// Liftable ground (dirt, grass, sand, snow, tiberium, ramps): broken ridge and furrow.
};

namespace Look {
	static constexpr int NODE_POOL = 2048;				// Furrow samples alive at once across all diggers.
	static constexpr float NODE_SPACING_LEPTONS = 42.0f;// Distance between consecutive furrow ribbon samples.
	static constexpr int MAX_BRIDGE_LEPTONS = 320;		// Beyond this gap a new ribbon starts (teleport/pause).
	static constexpr int MAX_STEP_DZ_LEPTONS = 160;		// Cliff height jump above this breaks the ribbon cleanly.
	static constexpr int TRACK_GAP_MAX = 8;				// Undrawn ticks still bridged cleanly.

	static constexpr float FURROW_SETTLE_S = 3.0f;		// Furrow settles back into the ground over ~3 seconds.
	static constexpr float FURROW_HOLD_SHARE = 0.22f;	// Fresh share before alpha begins fading out.
	static constexpr float ENTRY_RAMP_S = 0.28f;		// Smooth handoff as the entry hole closes.
	static constexpr float EXIT_BLEND_S = 0.28f;		// Smooth handoff into the exit pre-breach heave.

	static constexpr float W_DEFAULT_PX = 22.0f;		// Base footprint half-width when MaxSize is unknown.
	static constexpr float W_MIN_PX = 16.0f;
	static constexpr float W_MAX_PX = 28.0f;
	static constexpr float W_MONTAUK_PX = 36.0f;		// Montauk is noticeably wider than APC and Devil's Tongue.
	static constexpr float W_PER_SIZE = 0.48f;

	// Moving soil ridge dimensions relative to unit footprint half-width W (world ground pixels).
	static constexpr float RIDGE_HALF_W_K = 1.15f;		// Half-width across travel axis.
	static constexpr float RIDGE_REAR_K = 1.10f;		// Extent behind unit center into the furrow.
	static constexpr float RIDGE_FRONT_K = 1.48f;		// Tapered prow ahead of unit center.
	static constexpr float RIDGE_LIFT_K = 0.27f;		// Low broken ridge lift height, in W.

	// Settling furrow ribbon dimensions relative to W.
	static constexpr float FURROW_HALF_W_K = 0.88f;		// Furrow width across travel axis.
	static constexpr float FURROW_LIFT_K = 0.16f;		// Initial berm relief right behind the ridge, in W.

	// Head crumbs and low dust while travelling over liftable soil.
	static constexpr float CRUMB_RATE = 24.0f;			// Hopping soil crumbs per second at the prow.
	static constexpr float CRUMB_FLIGHT_MIN_S = 0.26f;
	static constexpr float CRUMB_FLIGHT_MAX_S = 0.44f;
	static constexpr float CRUMB_PX_MIN = 1.4f;
	static constexpr float CRUMB_PX_MAX = 2.7f;
	static constexpr float CRUMB_RISE_MIN_K = 0.24f;
	static constexpr float CRUMB_RISE_MAX_K = 0.56f;
	static constexpr float CRUMB_A = 0.92f;

	static constexpr float HEAD_DUST_RATE = 14.0f;		// Low earthy dust puffs per second at the prow.
	static constexpr float HEAD_DUST_LIFE_S = 0.85f;
	static constexpr float HEAD_DUST_R0_K = 0.30f;
	static constexpr float HEAD_DUST_R1_K = 0.64f;
	static constexpr float HEAD_DUST_A = 0.48f;

	// Faint dust on unliftable surfaces (pavement, roads, bridges, water).
	static constexpr float FAINT_DUST_RATE = 10.5f;
	static constexpr float FAINT_DUST_LIFE_S = 0.72f;
	static constexpr float FAINT_DUST_R0_K = 0.26f;
	static constexpr float FAINT_DUST_R1_K = 0.54f;
	static constexpr float FAINT_DUST_A = 0.30f;

	// Sensed enemy underground silhouette outline (drawn over the ridge for sensor viewers only).
	static constexpr float SENSOR_OUTLINE_FADE_IN_S = 0.25f;	// Quarter-second fade-in on detection; instant cut-out on loss.
	static constexpr float SENSOR_OUTLINE_PULSE_HZ = 1.0f;		// Calm pulse, about once a second.
	static constexpr float SENSOR_OUTLINE_PULSE_MIN = 0.62f;	// Never fully gone at pulse trough.
	static constexpr float SENSOR_OUTLINE_PULSE_MAX = 1.00f;
	static constexpr float SENSOR_OUTLINE_MIN_PEAK = 0.62f;		// Minimum brightest channel so dark hues brighten without washing out vivid house colours.
	static constexpr float SENSOR_OUTLINE_MIN_LUMA = 0.20f;		// Minimum luma floor for near-black or deep-indigo house colours.
}

inline SurfaceMode Classify_Surface(
	bool in_map,
	bool has_building,
	bool is_bridge,
	bool allow_burrowing,
	bool is_water,
	bool is_road,
	bool is_rail,
	bool is_tunnel,
	bool is_rock,
	bool is_wall,
	bool is_ice)
{
	if (!in_map || has_building) {
		return(SurfaceMode::NONE);
	}
	if (is_bridge || !allow_burrowing || is_water || is_road || is_rail || is_tunnel || is_rock || is_wall || is_ice) {
		return(SurfaceMode::DUST_ONLY);
	}
	return(SurfaceMode::SOIL);
}

// Live entitlement check matching what the game already shows underground (owner, allies, or sensors).
inline bool Can_Show_Unit(
	bool is_friendly,
	bool cell_sensed,
	int height_agl,
	bool visual_hidden,
	bool shrouded,
	bool fogged)
{
	if (visual_hidden || shrouded || fogged) {
		return(false);
	}
	return(is_friendly || (height_agl < -20 && cell_sensed));
}

// Live entitlement check applied per furrow node every frame so losing sensors, alliance, or vision hides it at once.
inline bool Can_Show_Furrow_Node(
	bool is_friendly,
	bool cell_sensed,
	bool shrouded,
	bool fogged)
{
	if (shrouded || fogged) {
		return(false);
	}
	return(is_friendly || cell_sensed);
}

inline float Trail_Half_Width_Px(bool is_montauk, int max_size)
{
	if (is_montauk) {
		return(Look::W_MONTAUK_PX);
	}
	if (max_size <= 0) {
		return(Look::W_DEFAULT_PX);
	}
	return(std::clamp(static_cast<float>(max_size) * Look::W_PER_SIZE, Look::W_MIN_PX, Look::W_MAX_PX));
}

inline float Furrow_Settle_Age(float age_s)
{
	return(std::clamp(age_s / Look::FURROW_SETTLE_S, 0.0f, 1.0f));
}

inline float Furrow_Relief_Share(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::FURROW_SETTLE_S) {
		return(0.0f);
	}
	float const left = 1.0f - Furrow_Settle_Age(age_s);
	return(left * left);
}

inline float Furrow_Alpha(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::FURROW_SETTLE_S) {
		return(0.0f);
	}
	float const u = age_s / Look::FURROW_SETTLE_S;
	if (u <= Look::FURROW_HOLD_SHARE) {
		return(1.0f);
	}
	float const t = std::clamp((u - Look::FURROW_HOLD_SHARE) / (1.0f - Look::FURROW_HOLD_SHARE), 0.0f, 1.0f);
	return(1.0f - t * t * (3.0f - 2.0f * t));
}

inline float Ridge_Entry_Scale(float since_under_s)
{
	float const t = std::clamp(since_under_s / Look::ENTRY_RAMP_S, 0.0f, 1.0f);
	float const s = t * t * (3.0f - 2.0f * t);
	return(0.35f + 0.65f * s);
}

inline float Ridge_Exit_Scale(float since_exit_s)
{
	if (since_exit_s <= 0.0f) {
		return(1.0f);
	}
	if (since_exit_s >= Look::EXIT_BLEND_S) {
		return(0.0f);
	}
	float const t = since_exit_s / Look::EXIT_BLEND_S;
	return(1.0f - t * t * (3.0f - 2.0f * t));
}

inline bool Heading_From_Step(int dx, int dy, float & ux, float & uy)
{
	long long const d2 = static_cast<long long>(dx) * dx + static_cast<long long>(dy) * dy;
	if (d2 < 4LL) {
		return(false);
	}
	float const inv = 1.0f / std::sqrt(static_cast<float>(d2));
	ux = static_cast<float>(dx) * inv;
	uy = static_cast<float>(dy) * inv;
	return(true);
}

inline bool Can_Connect_Nodes(int dist_leptons, int dz_leptons)
{
	if (dist_leptons <= 2 || dist_leptons > Look::MAX_BRIDGE_LEPTONS) {
		return(false);
	}
	return(std::abs(dz_leptons) <= Look::MAX_STEP_DZ_LEPTONS);
}

// Smooth heading update so sudden 1-tick retargets swing the ridge naturally without snapping.
inline void Smooth_Heading(float & cur_x, float & cur_y, float dst_x, float dst_y, float blend)
{
	float const b = std::clamp(blend, 0.0f, 1.0f);
	float const x = cur_x + (dst_x - cur_x) * b;
	float const y = cur_y + (dst_y - cur_y) * b;
	float const len = std::sqrt(x * x + y * y);
	if (len > 1.0e-4f) {
		cur_x = x / len;
		cur_y = y / len;
	} else {
		cur_x = dst_x;
		cur_y = dst_y;
	}
}

// Enemy-only sensor highlight gate: shows on both soil and dust-only ground (pavement, roads, bridges)
// when an enemy underground digger is detected by the viewer's or an ally's sensor, never for owner or allies,
// never under buildings, never through shroud or fog, and obeys the BurrowTrail switch.
inline bool Should_Highlight_Enemy_Sensor(
	bool trails_on,
	bool is_friendly,
	bool cell_sensed,
	int height_agl,
	bool visual_hidden,
	bool shrouded,
	bool fogged,
	SurfaceMode surface)
{
	if (!trails_on || is_friendly || !cell_sensed || height_agl >= -20) {
		return(false);
	}
	if (visual_hidden || shrouded || fogged || surface == SurfaceMode::NONE) {
		return(false);
	}
	return(true);
}

// Sensor outline visibility step: ramps 0 -> 1 over ~0.25 s on detection, drops to 0 at once on loss.
inline float Sensor_Outline_Fade_Step(float cur, bool active, float dt_s)
{
	if (!active) {
		return(0.0f);
	}
	float const step = (dt_s > 0.0f) ? (dt_s / Look::SENSOR_OUTLINE_FADE_IN_S) : 0.0f;
	return(std::clamp(cur + step, 0.0f, 1.0f));
}

inline float Sensor_Outline_Fade_Curve(float t)
{
	float const u = std::clamp(t, 0.0f, 1.0f);
	return(u * u * (3.0f - 2.0f * u));
}

// Calm ~1 Hz pulse in [SENSOR_OUTLINE_PULSE_MIN, SENSOR_OUTLINE_PULSE_MAX], never dropping to zero.
inline float Sensor_Outline_Pulse(double now_s)
{
	double const phase = std::fmod(std::max(now_s, 0.0) * static_cast<double>(Look::SENSOR_OUTLINE_PULSE_HZ), 1.0);
	float const wave = 0.5f + 0.5f * std::sin(static_cast<float>(phase * 6.283185307179586));
	return(Look::SENSOR_OUTLINE_PULSE_MIN + (Look::SENSOR_OUTLINE_PULSE_MAX - Look::SENSOR_OUTLINE_PULSE_MIN) * wave);
}

// Preserves the owner's true house hue without washing out vivid reds/blues, while lifting dark or near-black colours so they stay legible inside the dark outer edge.
inline void Sensor_Outline_Color(float r, float g, float b, float & out_r, float & out_g, float & out_b)
{
	float cr = std::clamp(r, 0.0f, 1.0f);
	float cg = std::clamp(g, 0.0f, 1.0f);
	float cb = std::clamp(b, 0.0f, 1.0f);
	float const max_c = std::max({ cr, cg, cb });
	if (max_c <= 0.02f) {
		out_r = 0.28f;
		out_g = 0.28f;
		out_b = 0.28f;
		return;
	}
	if (max_c < Look::SENSOR_OUTLINE_MIN_PEAK) {
		float const gain = Look::SENSOR_OUTLINE_MIN_PEAK / max_c;
		cr = std::min(1.0f, cr * gain);
		cg = std::min(1.0f, cg * gain);
		cb = std::min(1.0f, cb * gain);
	}
	float const luma = 0.299f * cr + 0.587f * cg + 0.114f * cb;
	if (luma < Look::SENSOR_OUTLINE_MIN_LUMA) {
		float const max_c2 = std::max({ cr, cg, cb });
		if (max_c2 < 0.999f) {
			float const gain = std::min(Look::SENSOR_OUTLINE_MIN_LUMA / std::max(luma, 0.04f), 1.0f / max_c2);
			cr = std::min(1.0f, cr * gain);
			cg = std::min(1.0f, cg * gain);
			cb = std::min(1.0f, cb * gain);
		}
		float const luma2 = 0.299f * cr + 0.587f * cg + 0.114f * cb;
		if (luma2 < Look::SENSOR_OUTLINE_MIN_LUMA) {
			float const lift = (Look::SENSOR_OUTLINE_MIN_LUMA - luma2) * 0.70f;
			cr = std::min(1.0f, cr + lift);
			cg = std::min(1.0f, cg + lift);
			cb = std::min(1.0f, cb + lift);
		}
	}
	out_r = cr;
	out_g = cg;
	out_b = cb;
}

}	// namespace BurrowTrailMath
