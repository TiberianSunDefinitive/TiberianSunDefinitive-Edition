/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef COLLAPSEMATH_H
#define COLLAPSEMATH_H

/*
 * A destroyed structure collapsing in place (collapsefx.h, GPU world view, render only): the timeline of its
 * last picture (the body and every part drawn with it) sinking into its footprint in vertical bands, of the dust
 * and debris round it, and of the smoke that rises from the wreck long after the blasts. Times are seconds of game
 * time after the structure died. Pure: no engine types.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace CollapseMath
{

enum Kind {
	KIND_SMALL = 0,		// Up to four cells and not tall: a quick drop.
	KIND_LARGE = 1,		// A wide footprint: the middle gives way first and the sides follow.
	KIND_TALL = 2		// Much taller than its footprint: it drops and leans as it goes.
};

enum Mode {
	COLLAPSE_SINK = 0,		// Classic progressive vertical band collapse + flung masonry/roof chunks.
	COLLAPSE_BLOWOUT = 1,	// Outward ballistic shatter of irregular multi-window sprite chunks.
	COLLAPSE_TOPPLE = 2,	// Asymmetric mid-height tower shear & sideways topple + crumbling stump.
	COLLAPSE_IMPLODE = 3	// Staggered internal cook-off blasts + roof panel eject + inward wall buckling.
};

enum EffectKind {
	EFFECT_NONE = 0,		// Standard concrete/metal rubble & warm fire flashes.
	EFFECT_POWER = 1,		// Power plants & turbines: blue-white electrical arcs + cyan flash + turbine chunks.
	EFFECT_TIBERIUM = 2,	// Refineries & Tiberium silos: emerald/teal (or blue) energy flash, shards & lit dust.
	EFFECT_DEFENSE = 3		// Energy / defense towers: red/amber capacitor discharge flash & sparking coils.
};

/// Pure engine-free description of a dying structure used to select destruction mode and secondary visuals.
struct BuildingProfile {
	int FootprintW = 1;
	int FootprintH = 1;
	int ArtHeightPx = 40;
	int PowerOutput = 0;		// > 0 for power plants / turbines.
	int TiberiumCapacity = 0;	// > 0 for silos / storage.
	bool IsRefinery = false;	// Refineries & silo-damage storage structures.
	bool IsIndustrial = false;	// War Factory, ConYard, Helipad, Airstrip, Barracks, Service Depot, Refinery.
	bool IsTower = false;		// Radar, Obelisk, SAM/component tower, Tech Center spire, Temple spire.
	bool IsDefense = false;		// Turret / base defense structure.
	bool IsEnergyDefense = false;	// Obelisk, powered defense, or upgradeable defense tower.
	bool IsBunker = false;		// Heavy concrete bunker / hardened fortification.
	bool IsTurreted = false;	// Turret-equipped small structure / deployed artillery.
	bool IsVolatile = false;	// Exploding structure (Class->IsExploding).
	bool IsC4Kill = false;		// C4 / demolition charge internal kill (building.IsGoingToBlow).
};

namespace Look
{
	inline constexpr float DELAY_S = 0.35f;				// The structure stands this long while the blasts go off.
	inline constexpr float DROP_S[3] = {1.40f, 2.40f, 2.20f};		// A band takes this long to sink out of sight ...
	inline constexpr float STAGGER_S[3] = {0.20f, 0.70f, 0.30f};	// ... and starts up to this much after the first.
	inline constexpr float SPEED_SPREAD = 0.15f;			// Bands sink this much faster or slower than the mean.
	inline constexpr int BAND_PX = 6;					// Width of a band, sprite pixels.
	inline constexpr float TALL_RISE = 0.9f;				// Tall: the art rises above its footprint this many times the footprint's own height.
	inline constexpr float LEAN_SHARE = 0.18f;			// Tall: sideways lean at the end, share of the art's rise.
	inline constexpr float DUST_S = 7.0f;				// Dust lasts this long after the drop starts ...
	inline constexpr float DUST_PEAK_S = 0.8f;			// ... thickest this long after.
	inline constexpr float DUST_A = 0.88f;
	inline constexpr int SKIRT_MIN = 8, SKIRT_PER_CELL = 3, SKIRT_MAX = 40;	// Dust puffs round the footprint.
	inline constexpr float SKIRT_PX = 12.0f, SKIRT_GROW_PX = 30.0f, SKIRT_RISE_PX = 18.0f;
	inline constexpr int BILLOW_MIN = 5, BILLOW_MAX = 16;	// Dust thrown up from the falling top.
	inline constexpr float BILLOW_PX = 14.0f, BILLOW_GROW_PX = 38.0f, BILLOW_RISE_PX = 70.0f, BILLOW_S = 5.0f;
	inline constexpr int CHUNK_MIN = 6, CHUNK_MAX = 20;	// Pieces flung off the falling structure.
	inline constexpr float CHUNK_S = 1.2f, CHUNK_VX = 40.0f, CHUNK_VY = 60.0f, CHUNK_G = 260.0f;	// px/s, px/s^2
	// Smoke rising from the wreck: puffs leave the footprint one after another, rise, spread and thin out, long after
	// the explosions are over.
	inline constexpr float SMOKE_START_S = 0.6f;			// After death, the first smoke ...
	inline constexpr float SMOKE_S = 14.0f;				// ... and the last puff leaves this long after it.
	inline constexpr float SMOKE_FULL_S = 1.2f;			// It takes this long to reach full strength ...
	inline constexpr float SMOKE_FADE_S = 6.0f;			// ... and thins out over its last this many seconds.
	inline constexpr float SMOKE_PUFF_S = 4.5f;			// One puff's life.
	inline constexpr float SMOKE_A = 0.62f;
	inline constexpr float SMOKE_PX = 12.0f, SMOKE_GROW_PX = 46.0f, SMOKE_RISE_PX = 130.0f, SMOKE_DRIFT_PX = 40.0f;
	inline constexpr int SMOKE_MIN = 5, SMOKE_PER_CELL = 1, SMOKE_MAX = 18;	// Puffs alive at once.
	inline constexpr int MAX_COLLAPSES = 512;			// At once (far past any real base); the oldest is dropped.

	// Phase B/C: outward ballistic shatter / blowout (COLLAPSE_BLOWOUT).
	inline constexpr float BLOWOUT_PRE_C4_S = 0.24f;		// White-orange C4 core ignition pulse before shatter.
	inline constexpr float BLOWOUT_PRE_S = 0.10f;			// Standard pre-shatter rupture flash.
	inline constexpr float BLOWOUT_CHUNK_LIFE_S = 2.15f;		// Ballistic flight + ground bounce + char settle.
	inline constexpr float BLOWOUT_GRAVITY_PX = 310.0f;		// Screen-space vertical acceleration (px/s^2).
	inline constexpr float BLOWOUT_BOUNCE = 0.34f;			// Rebound elasticity off ground plane.
	inline constexpr float BLOWOUT_SETTLE_S = 0.42f;		// Smooth ground bury/fade at end of chunk life.
	inline constexpr int BLOWOUT_MAX_COLS = 5;
	inline constexpr int BLOWOUT_MAX_ROWS = 4;

	// Phase B/C: asymmetric mid-height tower shear & topple (COLLAPSE_TOPPLE).
	inline constexpr float TOPPLE_DELAY_S = 0.26f;			// Fracture seam flash & tremor before tip.
	inline constexpr float TOPPLE_FALL_S = 1.35f;			// Upper spire shear + sideways arc to ground crash.
	inline constexpr float TOPPLE_SETTLE_S = 0.55f;			// Fallen spire sinks into directional impact dust.
	inline constexpr float TOPPLE_MAX_ANGLE_RAD = 1.44f;		// ~82.5 deg topple arc.
	inline constexpr float TOPPLE_SLIP_PX = 7.0f;			// Horizontal shear slip at fracture plane.
	inline constexpr int TOPPLE_SLICE_PX = 4;			// Horizontal slice band height (px).

	// Phase B/C: staggered cook-off & inward industrial implosion (COLLAPSE_IMPLODE).
	inline constexpr float IMPLODE_COOK_S = 0.78f;			// Staggered internal blasts & roof panel ejection.
	inline constexpr float IMPLODE_BUCKLE_S = 1.55f;		// Core drop & inward wall buckling duration.
	inline constexpr float IMPLODE_INWARD_SHARE = 0.22f;		// Outer wall inward fold share of body width.
	inline constexpr float IMPLODE_PANEL_LIFE_S = 1.85f;		// Ejected roof/wall panel ballistic life.

	// Phase C: kind/cause secondary visual & GPU flash light windows.
	inline constexpr float EFFECT_POWER_S = 1.25f;
	inline constexpr float EFFECT_TIB_S = 1.40f;
	inline constexpr float EFFECT_DEFENSE_S = 1.00f;
	inline constexpr float LIGHT_C4_S = 0.56f;
	inline constexpr float LIGHT_POWER_S = 1.20f;
	inline constexpr float LIGHT_TIB_S = 1.05f;
	inline constexpr float LIGHT_DEFENSE_S = 0.95f;
	inline constexpr float LIGHT_BLAST_S = 0.45f;
}

inline constexpr int FOOT_PX_PER_CELL = 12;				// Half a cell's screen height: the footprint diamond is this times (w + h) tall.


/// The kind of collapse for a footprint of w x h cells and art image_h pixels tall.
inline Kind Kind_Of(int w, int h, int image_h)
{
	int const foot = FOOT_PX_PER_CELL * std::max(2, w + h);	// The footprint diamond's height on screen (cells are 48 x 24 px).
	if (static_cast<float>(image_h - foot) > Look::TALL_RISE * static_cast<float>(foot)) {
		return KIND_TALL;
	}
	return (w * h > 4) ? KIND_LARGE : KIND_SMALL;
}


/// Seconds from death until the last of the picture and its dust are gone.
inline float Life(Kind kind)
{
	float const picture = Look::DELAY_S + std::max(Look::STAGGER_S[kind] + Look::DROP_S[kind] / (1.0f - Look::SPEED_SPREAD), Look::DUST_S + 0.5f);
	return std::max(picture, Look::SMOKE_START_S + Look::SMOKE_S + Look::SMOKE_PUFF_S);
}


inline float Hash01(uint32_t a, uint32_t b)
{
	uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	x ^= x >> 15;
	x *= 0x2C1B3C6Du;
	x ^= x >> 12;
	x *= 0x297A2D39u;
	x ^= x >> 15;
	return static_cast<float>(x >> 8) / 16777216.0f;
}


/// When a band starts to sink, seconds after death. across is the band's centre from -1 (left edge) to 1 (right edge).
inline float Band_Start(Kind kind, float across, uint32_t seed, int band)
{
	float const r = Hash01(seed, static_cast<uint32_t>(band));
	float share = r;
	if (kind == KIND_LARGE) {
		share = 0.75f * std::min(std::fabs(across), 1.0f) + 0.25f * r;		// The middle gives way first.
	}
	return Look::DELAY_S + Look::STAGGER_S[kind] * share;
}


/// How far a band has sunk, 0 (standing) .. 1 (out of sight), t seconds after death: it falls, faster and faster.
inline float Band_Sink(Kind kind, float t, float start, uint32_t seed, int band)
{
	float const speed = 1.0f + Look::SPEED_SPREAD * (2.0f * Hash01(seed + 17u, static_cast<uint32_t>(band)) - 1.0f);
	float const u = std::clamp((t - start) * speed / Look::DROP_S[kind], 0.0f, 1.0f);
	return u * u;
}


/// Bands across a picture this many pixels wide, and the band a column (pixels from the picture's left edge) falls in.
inline int Band_Count(int width) { return std::max(1, (width + Look::BAND_PX - 1) / Look::BAND_PX); }
inline int Band_Of(int column, int width)
{
	int const band = (column >= 0) ? column / Look::BAND_PX : -((-column + Look::BAND_PX - 1) / Look::BAND_PX);
	return std::clamp(band, 0, Band_Count(width) - 1);
}


/// A band's centre from -1 (left edge) to 1 (right edge).
inline float Band_Across(int band, int width)
{
	int const bands = Band_Count(width);
	return (bands > 1) ? 2.0f * (static_cast<float>(band) + 0.5f) / static_cast<float>(bands) - 1.0f : 0.0f;
}


/// Pixels a band of a picture tall pixels high (its opaque rows) has sunk, t seconds after death: at 1 it is out of sight.
inline int Sink_Px(Kind kind, float t, uint32_t seed, int band, int width, int tall)
{
	float const start = Band_Start(kind, Band_Across(band, width), seed, band);
	return static_cast<int>(std::lround(Band_Sink(kind, t, start, seed, band) * static_cast<float>(std::max(tall, 0) + 2)));
}


/// Sideways shift in pixels of a tall structure's picture as it drops (0 for the others): it leans one way, by its seed.
inline float Lean_Px(Kind kind, float sink_share, int rise_px, uint32_t seed)
{
	if (kind != KIND_TALL) {
		return 0.0f;
	}
	float const side = (Hash01(seed, 99u) < 0.5f) ? -1.0f : 1.0f;
	return side * Look::LEAN_SHARE * static_cast<float>(std::max(rise_px, 0)) * std::clamp(sink_share, 0.0f, 1.0f);
}


/// Opacity share 0..1 of the dust, t seconds after death: up fast once the drop starts, thinning out over DUST_S.
inline float Dust_Level(float t)
{
	float const u = t - Look::DELAY_S;
	if (u <= 0.0f || u >= Look::DUST_S) {
		return 0.0f;
	}
	if (u < Look::DUST_PEAK_S) {
		return u / Look::DUST_PEAK_S;
	}
	float const v = (u - Look::DUST_PEAK_S) / (Look::DUST_S - Look::DUST_PEAK_S);
	return (1.0f - v) * (1.0f - v);
}


/// Puffs round the footprint, billows off the top and flung pieces for a footprint of this many cells.
/// <summary>
/// Strength 0..1 of the smoke leaving the wreck t seconds after death: it builds up as the drop starts, stays at
/// full strength while the wreck burns and thins out over SMOKE_FADE_S; 0 before SMOKE_START_S and after SMOKE_S.
/// </summary>
inline float Smoke_Level(float t)
{
	float const u = t - Look::SMOKE_START_S;
	if (u <= 0.0f || u >= Look::SMOKE_S) {
		return 0.0f;
	}
	float const up = std::min(1.0f, u / Look::SMOKE_FULL_S);
	float const left = (Look::SMOKE_S - u) / Look::SMOKE_FADE_S;
	return up * std::min(1.0f, left * left);
}


/// <summary>
/// Smoke puff slot (0 .. puffs - 1) t seconds after death: the share 0..1 of its life it has run (age) and the
/// time it left the wreck (born), so its strength is the smoke's level then (Smoke_Level(born)). Each slot restarts when its puff is
/// gone, staggered evenly. False while the slot has no puff (before the first or once the smoke has stopped).
/// </summary>
inline bool Smoke_Puff(float t, int slot, int puffs, float & age, float & born, int & cycle)
{
	if (puffs <= 0) {
		return false;
	}
	float const u = t - Look::SMOKE_START_S - Look::SMOKE_PUFF_S * static_cast<float>(slot) / static_cast<float>(puffs);
	if (u < 0.0f) {
		return false;
	}
	float const k = std::floor(u / Look::SMOKE_PUFF_S);
	age = u / Look::SMOKE_PUFF_S - k;
	born = t - age * Look::SMOKE_PUFF_S;
	cycle = static_cast<int>(k);
	return born < Look::SMOKE_START_S + Look::SMOKE_S;
}


/// The pixels a collapse sinks its whole picture by: from the highest top row of any part to the body's lowest base
/// row, so a part rising above the body (a dish, a smokestack) goes out of sight too.
inline int Sink_Span(int body_top, int body_bottom, int parts_top)
{
	return std::max(body_bottom - std::min(body_top, parts_top), 0);
}


inline int Skirt_Puffs(int cells) { return std::clamp(Look::SKIRT_MIN + Look::SKIRT_PER_CELL * cells, Look::SKIRT_MIN, Look::SKIRT_MAX); }
inline int Billows(int cells) { return std::clamp(Look::BILLOW_MIN + cells / 2, Look::BILLOW_MIN, Look::BILLOW_MAX); }
inline int Chunks(int cells) { return std::clamp(Look::CHUNK_MIN + cells, Look::CHUNK_MIN, Look::CHUNK_MAX); }
inline int Smoke_Puffs(int cells) { return std::clamp(Look::SMOKE_MIN + Look::SMOKE_PER_CELL * cells, Look::SMOKE_MIN, Look::SMOKE_MAX); }


/// Secondary visual flavor for a dying structure based on power output, Tiberium storage, or defense coils.
inline EffectKind Effect_Of(BuildingProfile const & p)
{
	if (p.PowerOutput > 0) {
		return EFFECT_POWER;
	}
	if (p.IsRefinery || p.TiberiumCapacity > 0) {
		return EFFECT_TIBERIUM;
	}
	if (p.IsEnergyDefense) {
		return EFFECT_DEFENSE;
	}
	return EFFECT_NONE;
}


/// Selects the structural destruction mode deterministically from building archetype, aspect ratio, and cause.
inline Mode Select_Mode(BuildingProfile const & p, uint32_t seed)
{
	int const cells = std::max(1, p.FootprintW) * std::max(1, p.FootprintH);
	Kind const aspect = Kind_Of(p.FootprintW, p.FootprintH, p.ArtHeightPx);

	if (p.IsC4Kill || p.IsVolatile) {
		return COLLAPSE_BLOWOUT;
	}
	if (p.IsTower) {
		return COLLAPSE_TOPPLE;
	}
	if (p.IsIndustrial) {
		return COLLAPSE_IMPLODE;
	}
	if (p.IsBunker) {
		return COLLAPSE_SINK;
	}
	if (p.TiberiumCapacity > 0) {
		return (Hash01(seed, 19u) < 0.55f) ? COLLAPSE_BLOWOUT : COLLAPSE_IMPLODE;
	}
	if (p.PowerOutput > 0) {
		if (aspect == KIND_TALL) {
			return COLLAPSE_TOPPLE;
		}
		return (cells > 4 || Hash01(seed, 17u) < 0.75f) ? COLLAPSE_IMPLODE : COLLAPSE_SINK;
	}
	if (p.IsTurreted || p.IsDefense) {
		if (aspect == KIND_TALL) {
			return COLLAPSE_TOPPLE;
		}
		return (Hash01(seed, 23u) < 0.55f) ? COLLAPSE_IMPLODE : COLLAPSE_SINK;
	}
	if (aspect == KIND_TALL) {
		return COLLAPSE_TOPPLE;
	}
	if (cells > 4) {
		return (Hash01(seed, 29u) < 0.45f) ? COLLAPSE_SINK : COLLAPSE_IMPLODE;
	}
	return (Hash01(seed, 31u) < 0.55f) ? COLLAPSE_SINK : COLLAPSE_IMPLODE;
}


/// Total lifetime in seconds before the destruction record is retired (covers both structural motion and smoke).
inline float Mode_Life(Mode mode, Kind kind)
{
	float const base = Life(kind);
	switch (mode) {
		case COLLAPSE_BLOWOUT:
			return std::max(base, Look::BLOWOUT_PRE_C4_S + Look::BLOWOUT_CHUNK_LIFE_S + 0.5f);
		case COLLAPSE_TOPPLE:
			return std::max(base, Look::TOPPLE_DELAY_S + Look::TOPPLE_FALL_S + Look::TOPPLE_SETTLE_S + 0.5f);
		case COLLAPSE_IMPLODE:
			return std::max(base, Look::IMPLODE_COOK_S + Look::IMPLODE_BUCKLE_S + 0.5f);
		case COLLAPSE_SINK:
		default:
			return base;
	}
}


/// Sub-rectangle inside a building frame produced by irregular staggered fracture partitioning.
struct SpriteChunkRect {
	int X = 0;
	int Y = 0;
	int W = 0;
	int H = 0;
	float NormX = 0.0f;		// -1 (left) .. +1 (right) relative to sprite center.
	float NormY = 0.0f;		// -1 (top) .. +1 (bottom) relative to sprite center.
};


/// Partitions a w x h sprite rectangle into irregular staggered masonry/panel chunks with exact full coverage.
/// Returns the number of chunks written to out (at most max_out).
inline int Build_Fracture_Rects(int w, int h, int cols, int rows, uint32_t seed, SpriteChunkRect * out, int max_out)
{
	if (w <= 0 || h <= 0 || out == nullptr || max_out <= 0) {
		return 0;
	}
	int const c_count = std::clamp(cols, 1, std::min(w, Look::BLOWOUT_MAX_COLS));
	int const r_count = std::clamp(rows, 1, std::min(h, Look::BLOWOUT_MAX_ROWS));

	int ys[Look::BLOWOUT_MAX_ROWS + 1] = {};
	ys[0] = 0;
	ys[r_count] = h;
	float const row_span = static_cast<float>(h) / static_cast<float>(r_count);
	for (int r = 1; r < r_count; r++) {
		float const jit = (Hash01(seed, 400u + static_cast<uint32_t>(r)) * 2.0f - 1.0f) * 0.22f * row_span;
		int const raw = static_cast<int>(std::lround(static_cast<float>(r) * row_span + jit));
		ys[r] = std::clamp(raw, ys[r - 1] + 1, h - (r_count - r));
	}

	int count = 0;
	float const col_span = static_cast<float>(w) / static_cast<float>(c_count);
	for (int r = 0; r < r_count; r++) {
		int xs[Look::BLOWOUT_MAX_COLS + 1] = {};
		xs[0] = 0;
		xs[c_count] = w;
		for (int c = 1; c < c_count; c++) {
			float const jit = (Hash01(seed, 500u + static_cast<uint32_t>(r * 16 + c)) * 2.0f - 1.0f) * 0.28f * col_span;
			int const raw = static_cast<int>(std::lround(static_cast<float>(c) * col_span + jit));
			xs[c] = std::clamp(raw, xs[c - 1] + 1, w - (c_count - c));
		}
		for (int c = 0; c < c_count; c++) {
			if (count >= max_out) {
				return count;
			}
			SpriteChunkRect & cr = out[count++];
			cr.X = xs[c];
			cr.Y = ys[r];
			cr.W = xs[c + 1] - xs[c];
			cr.H = ys[r + 1] - ys[r];
			cr.NormX = 2.0f * (static_cast<float>(cr.X) + 0.5f * static_cast<float>(cr.W)) / static_cast<float>(w) - 1.0f;
			cr.NormY = 2.0f * (static_cast<float>(cr.Y) + 0.5f * static_cast<float>(cr.H)) / static_cast<float>(h) - 1.0f;
		}
	}
	return count;
}


/// Ballistic trajectory parameters for a fractured sprite/turret/masonry chunk.
struct ChunkParams {
	float StartTime = 0.0f;
	float Life = Look::BLOWOUT_CHUNK_LIFE_S;
	float StartHeightPx = 12.0f;
	float VxPx = 0.0f;
	float GroundVyPx = 0.0f;
	float VzPx = 90.0f;
	float GravityPx = Look::BLOWOUT_GRAVITY_PX;
	float Restitution = Look::BLOWOUT_BOUNCE;
};

struct ChunkState {
	bool Active = false;
	bool Airborne = false;
	bool Bounced = false;
	bool JustImpacted = false;
	float ImpactAge = 0.0f;
	float ImpactTime = 0.0f;
	float GroundDxPx = 0.0f;
	float GroundDyPx = 0.0f;
	float HeightPx = 0.0f;
	float ScreenDxPx = 0.0f;
	float ScreenDyPx = 0.0f;
	float FadeShare = 1.0f;
	float SettleSinkPx = 0.0f;
};


/// Evaluates deterministic ballistic flight, single ground bounce, damped slide, and settle fade for a chunk.
inline void Eval_Chunk(ChunkParams const & p, float t, ChunkState & out)
{
	out = ChunkState{};
	float const dt = t - p.StartTime;
	if (p.Life <= 0.0f || dt >= p.Life) {
		out.FadeShare = 0.0f;
		return;
	}
	float const h0 = std::max(0.0f, p.StartHeightPx);
	if (dt < 0.0f) {
		out.Active = true;
		out.HeightPx = h0;
		out.FadeShare = 1.0f;
		return;
	}

	out.Active = true;
	float const g = std::max(p.GravityPx, 10.0f);
	float const disc = std::max(0.0f, p.VzPx * p.VzPx + 2.0f * g * h0);
	float const t_hit = (p.VzPx + std::sqrt(disc)) / g;

	if (dt < t_hit) {
		out.Airborne = true;
		out.HeightPx = std::max(0.0f, h0 + p.VzPx * dt - 0.5f * g * dt * dt);
		out.GroundDxPx = p.VxPx * dt;
		out.GroundDyPx = p.GroundVyPx * dt;
	} else {
		out.Bounced = true;
		out.ImpactTime = t_hit;
		out.ImpactAge = dt - t_hit;
		out.JustImpacted = (out.ImpactAge >= 0.0f && out.ImpactAge < 0.24f);
		float const v_imp = std::sqrt(disc);
		float const v_reb = v_imp * std::clamp(p.Restitution, 0.0f, 0.85f);
		float const hang2 = (2.0f * v_reb) / g;
		float const tb = dt - t_hit;
		if (v_reb < 18.0f || tb >= hang2) {
			out.Airborne = false;
			out.HeightPx = 0.0f;
			float const slide_end = std::min(dt, t_hit + hang2 * 1.15f);
			float const slide_t = t_hit + (slide_end - t_hit) * 0.42f;
			out.GroundDxPx = p.VxPx * slide_t;
			out.GroundDyPx = p.GroundVyPx * slide_t;
		} else {
			out.Airborne = true;
			out.HeightPx = std::max(0.0f, v_reb * tb - 0.5f * g * tb * tb);
			float const slide_t = t_hit + tb * 0.42f;
			out.GroundDxPx = p.VxPx * slide_t;
			out.GroundDyPx = p.GroundVyPx * slide_t;
		}
	}

	float const settle_start = std::max(0.0f, p.Life - Look::BLOWOUT_SETTLE_S);
	if (dt > settle_start && p.Life > settle_start) {
		float const su = std::clamp((dt - settle_start) / (p.Life - settle_start), 0.0f, 1.0f);
		out.FadeShare = 1.0f - su;
		out.SettleSinkPx = 10.0f * su * su;
	} else {
		out.FadeShare = 1.0f;
		out.SettleSinkPx = 0.0f;
	}
	out.ScreenDxPx = out.GroundDxPx;
	out.ScreenDyPx = out.GroundDyPx + (h0 - out.HeightPx) + out.SettleSinkPx;
}


/// Computes outward ballistic launch parameters for a chunk at normalized sprite position (norm_x, norm_y).
inline ChunkParams Make_Chunk_Params(Mode mode, EffectKind effect, bool is_c4_kill, float norm_x, float norm_y,
	float start_height_px, float pre_delay_s, uint32_t seed, int index)
{
	ChunkParams cp;
	uint32_t const idx = static_cast<uint32_t>(index);
	float const jx = (Hash01(seed, 600u + idx) - 0.5f) * 0.65f;
	float const jy = (Hash01(seed, 640u + idx) - 0.5f) * 0.65f;
	float dir_x = norm_x + jx;
	float dir_y = norm_y + jy;
	float const len = std::sqrt(dir_x * dir_x + dir_y * dir_y);
	if (len > 0.001f) {
		dir_x /= len;
		dir_y /= len;
	} else {
		float const ang = Hash01(seed, 680u + idx) * 6.2831853f;
		dir_x = std::cos(ang);
		dir_y = std::sin(ang);
	}

	float const c4_boost = is_c4_kill ? 1.22f : 1.0f;
	float const power_boost = (effect == EFFECT_POWER && norm_y < 0.0f) ? 1.25f : 1.0f;
	float const upper_share = std::clamp(0.5f * (1.0f - norm_y), 0.1f, 1.0f);

	cp.StartHeightPx = std::max(0.0f, start_height_px);
	cp.GravityPx = Look::BLOWOUT_GRAVITY_PX;
	cp.Restitution = Look::BLOWOUT_BOUNCE;

	if (mode == COLLAPSE_BLOWOUT) {
		float const speed_xy = (26.0f + 44.0f * Hash01(seed, 720u + idx)) * (0.65f + 0.45f * std::min(1.0f, std::fabs(norm_x) + 0.35f)) * c4_boost;
		cp.VxPx = dir_x * speed_xy;
		cp.GroundVyPx = dir_y * speed_xy * 0.52f;
		cp.VzPx = (78.0f + 92.0f * upper_share + 32.0f * Hash01(seed, 760u + idx)) * c4_boost * power_boost;
		cp.StartTime = pre_delay_s + 0.08f * Hash01(seed, 800u + idx);
		cp.Life = Look::BLOWOUT_CHUNK_LIFE_S;
	} else if (mode == COLLAPSE_IMPLODE) {
		float const speed_xy = (22.0f + 34.0f * Hash01(seed, 720u + idx)) * power_boost;
		cp.VxPx = dir_x * speed_xy;
		cp.GroundVyPx = dir_y * speed_xy * 0.52f;
		cp.VzPx = (105.0f + 70.0f * Hash01(seed, 760u + idx)) * power_boost;
		cp.StartTime = 0.12f + 0.40f * Hash01(seed, 800u + idx);
		cp.Life = Look::IMPLODE_PANEL_LIFE_S;
	} else {
		float const speed_xy = 18.0f + 30.0f * Hash01(seed, 720u + idx);
		cp.VxPx = dir_x * speed_xy;
		cp.GroundVyPx = dir_y * speed_xy * 0.50f;
		cp.VzPx = 58.0f + 54.0f * Hash01(seed, 760u + idx);
		cp.StartTime = pre_delay_s + 0.36f * Hash01(seed, 800u + idx);
		cp.Life = 1.45f;
	}
	return cp;
}


/// Staggered rapid multi-band structural shatter downward inside the building footprint (COLLAPSE_BLOWOUT).
inline float Blowout_Band_Start(float across, uint32_t seed, int band, float pre_delay_s)
{
	return pre_delay_s * 0.5f + 0.14f * std::fabs(across) + 0.06f * Hash01(seed + 43u, static_cast<uint32_t>(band));
}

inline float Blowout_Band_Sink(float t, float band_start, uint32_t seed, int band)
{
	float const speed = 1.0f + 0.22f * (2.0f * Hash01(seed + 53u, static_cast<uint32_t>(band)) - 1.0f);
	float const u = std::clamp((t - band_start) * speed / 0.58f, 0.0f, 1.0f);
	return u * u;
}

inline float Blowout_Band_Shear_X(float across, float sink_share, uint32_t seed, int band, int body_width_px)
{
	float const jitter = 2.0f * Hash01(seed + 67u, static_cast<uint32_t>(band)) - 1.0f;
	float const spread = std::min(7.0f, 0.06f * static_cast<float>(std::max(body_width_px, 1)));
	return (across * 0.70f + jitter * 0.45f) * spread * std::sin(sink_share * 1.5707963f);
}


/// Mid-height tower fracture row inside [body_top, body_bottom], leaving both upper spire and lower stump substantial.
inline int Topple_Split_Row(int body_top, int body_bottom, uint32_t seed)
{
	int const tall = std::max(0, body_bottom - body_top);
	if (tall < 16) {
		return body_top + tall / 2;
	}
	float const frac = 0.42f + 0.14f * Hash01(seed, 51u);
	int const split = body_top + static_cast<int>(std::lround(static_cast<float>(tall) * frac));
	return std::clamp(split, body_top + 8, body_bottom - 8);
}


struct ToppleParams {
	float DelayS = Look::TOPPLE_DELAY_S;
	float FallS = Look::TOPPLE_FALL_S;
	float SettleS = Look::TOPPLE_SETTLE_S;
	float Side = 1.0f;
	float MaxAngleRad = Look::TOPPLE_MAX_ANGLE_RAD;
	float ShearSlipPx = Look::TOPPLE_SLIP_PX;
};

struct ToppleSliceState {
	float DxPx = 0.0f;
	float DyPx = 0.0f;
	float TiltAngleRad = 0.0f;
	float CrashProgress = 0.0f;
	float FadeShare = 1.0f;
	bool Crashed = false;
};


inline ToppleParams Make_Topple_Params(uint32_t seed)
{
	ToppleParams tp;
	tp.Side = (Hash01(seed, 99u) < 0.5f) ? -1.0f : 1.0f;
	tp.MaxAngleRad = Look::TOPPLE_MAX_ANGLE_RAD + (Hash01(seed, 101u) - 0.5f) * 0.10f;
	tp.ShearSlipPx = Look::TOPPLE_SLIP_PX * (0.85f + 0.35f * Hash01(seed, 103u));
	return tp;
}


/// Evaluates horizontal shear displacement and downward rotational arc for an upper tower slice above split_row.
inline void Eval_Topple_Slice(ToppleParams const & p, float t, float height_above_split_px, uint32_t seed, ToppleSliceState & out)
{
	out = ToppleSliceState{};
	float const tc = std::max(t, 0.0f);
	float const h = std::max(0.0f, height_above_split_px);
	if (tc < p.DelayS) {
		float const u = tc / std::max(p.DelayS, 0.01f);
		out.DxPx = std::sin(58.0f * tc + Hash01(seed, 55u) * 6.2831853f) * (1.2f + 1.4f * u) * u;
		out.DyPx = 1.2f * u;
		out.TiltAngleRad = p.Side * 0.04f * u * u;
		out.FadeShare = 1.0f;
		return;
	}
	float const after = tc - p.DelayS;
	if (after < p.FallS) {
		float const u = after / std::max(p.FallS, 0.01f);
		float const ang_u = 0.14f * u + 0.86f * u * u;
		float const theta = p.MaxAngleRad * ang_u;
		float const shear = p.ShearSlipPx * std::min(1.0f, u * 2.2f);
		out.TiltAngleRad = p.Side * theta;
		out.DxPx = p.Side * (shear + h * std::sin(theta));
		out.DyPx = h * (1.0f - std::cos(theta)) + 8.0f * u * u;
		out.FadeShare = 1.0f;
		return;
	}
	out.Crashed = true;
	out.CrashProgress = std::clamp((after - p.FallS) / std::max(p.SettleS, 0.01f), 0.0f, 1.0f);
	float const theta = p.MaxAngleRad;
	out.TiltAngleRad = p.Side * theta;
	out.DxPx = p.Side * (p.ShearSlipPx + h * std::sin(theta));
	out.DyPx = h * (1.0f - std::cos(theta)) + 8.0f + out.CrashProgress * out.CrashProgress * 18.0f;
	out.FadeShare = 1.0f - out.CrashProgress;
}


/// Lower stump progressive crumble sink (pixels) for a band of a toppled tower.
inline int Topple_Stump_Sink_Px(float t, uint32_t seed, int band, int width, int stump_tall)
{
	float const r = Hash01(seed + 19u, static_cast<uint32_t>(band));
	float const across = std::fabs(Band_Across(band, width));
	float const start = Look::TOPPLE_DELAY_S + 0.25f * (0.65f * across + 0.35f * r);
	float const speed = 1.0f + 0.18f * (2.0f * Hash01(seed + 37u, static_cast<uint32_t>(band)) - 1.0f);
	float const u = std::clamp((t - start) * speed / 1.25f, 0.0f, 1.0f);
	return static_cast<int>(std::lround((u * u) * static_cast<float>(std::max(stump_tall, 0) + 2)));
}


/// Staggered cook-off blast timings & inward wall buckling for COLLAPSE_IMPLODE.
inline int Implode_Cook_Blast_Count(int cells) { return std::clamp(3 + cells / 4, 3, 6); }

inline float Implode_Cook_Blast_Time(int index, int count, uint32_t seed)
{
	int const n = std::max(1, count);
	float const base = 0.06f + 0.56f * static_cast<float>(index) / static_cast<float>(n);
	return base + 0.08f * Hash01(seed, 310u + static_cast<uint32_t>(index));
}

inline float Implode_Blast_Pulse(float t, float t_blast)
{
	float const dt = t - t_blast;
	if (dt < 0.0f || dt >= 0.28f) {
		return 0.0f;
	}
	float const up = std::min(1.0f, dt / 0.035f);
	float const down = std::exp(-9.0f * dt);
	return up * down;
}

inline float Implode_Band_Start(float across, uint32_t seed, int band)
{
	float const r = Hash01(seed, 240u + static_cast<uint32_t>(band));
	float const edge_share = 0.78f * std::min(std::fabs(across), 1.0f) + 0.22f * r;
	return 0.26f + 0.62f * edge_share;
}

inline float Implode_Band_Sink(float t, float start, uint32_t seed, int band)
{
	float const speed = 1.0f + 0.16f * (2.0f * Hash01(seed + 43u, static_cast<uint32_t>(band)) - 1.0f);
	float const u = std::clamp((t - start) * speed / 1.35f, 0.0f, 1.0f);
	return u * u;
}

inline float Implode_Band_Buckle_X(float across, float sink_share, int width_px)
{
	return -across * static_cast<float>(std::max(width_px, 0)) * Look::IMPLODE_INWARD_SHARE * std::clamp(sink_share, 0.0f, 1.0f);
}


/// Dynamic GPU flash light state for CollapseFX::Add_Lights().
struct LightPulse {
	bool Active = false;
	float R = 0.0f;
	float G = 0.0f;
	float B = 0.0f;
	float Strength = 0.0f;
	float ReachLeptons = 0.0f;
	float HeightLeptons = 96.0f;
};


/// Evaluates deterministic dynamic GPU light color, intensity, and reach for a collapsing structure at time t.
inline LightPulse Eval_Building_Light(Mode mode, EffectKind effect, bool is_c4_kill, bool blue_tiberium,
	float t, int cells, uint32_t seed)
{
	LightPulse out;
	if (t < 0.0f) {
		return out;
	}
	float const footprint_scale = 1.0f + 0.18f * std::sqrt(static_cast<float>(std::max(1, cells)));
	float const base_reach = 360.0f * footprint_scale;

	float r = 0.0f, g = 0.0f, b = 0.0f, strength = 0.0f, reach = base_reach, height = 96.0f;

	// 1. C4 internal ignition core pulse (white-orange) right before/across blowout.
	if (is_c4_kill && t < Look::LIGHT_C4_S) {
		float s = 0.0f;
		if (t < Look::BLOWOUT_PRE_C4_S) {
			float const u = t / std::max(Look::BLOWOUT_PRE_C4_S, 0.01f);
			s = 0.35f + 0.60f * u * u;
		} else {
			float const u = (t - Look::BLOWOUT_PRE_C4_S) / std::max(Look::LIGHT_C4_S - Look::BLOWOUT_PRE_C4_S, 0.01f);
			s = 0.95f * (1.0f - u) * (1.0f - u);
		}
		r = 1.00f;
		g = 0.86f;
		b = 0.56f;
		strength = s;
		reach = base_reach * 1.25f;
		height = 112.0f;
	}

	// 2. Kind-specific electrical, Tiberium, or defense capacitor discharge lights.
	if (effect == EFFECT_POWER && t < Look::LIGHT_POWER_S) {
		float const env = 1.0f - t / Look::LIGHT_POWER_S;
		unsigned const step = static_cast<unsigned>(t * 18.0f);
		float const flicker = 0.52f + 0.48f * Hash01(seed ^ step, 811u);
		float const s = 0.88f * env * flicker;
		if (s > strength) {
			r = 0.36f;
			g = 0.86f;
			b = 1.00f;
			strength = s;
			reach = base_reach * 1.15f;
			height = 128.0f;
		}
	} else if (effect == EFFECT_TIBERIUM && t < Look::LIGHT_TIB_S) {
		float const rise = std::min(1.0f, t / 0.08f);
		float const fall = 1.0f - t / Look::LIGHT_TIB_S;
		float const s = 0.92f * rise * fall * fall;
		if (s > strength) {
			if (blue_tiberium) {
				r = 0.14f;
				g = 0.72f;
				b = 1.00f;
			} else {
				r = 0.22f;
				g = 0.98f;
				b = 0.44f;
			}
			strength = s;
			reach = base_reach * 1.20f;
			height = 104.0f;
		}
	} else if (effect == EFFECT_DEFENSE && t < Look::LIGHT_DEFENSE_S) {
		float const env = 1.0f - t / Look::LIGHT_DEFENSE_S;
		float const osc = 0.58f + 0.42f * std::fabs(std::sin(19.0f * t + Hash01(seed, 823u) * 3.14159f));
		float const s = 0.88f * env * osc;
		if (s > strength) {
			r = 1.00f;
			g = 0.34f;
			b = 0.10f;
			strength = s;
			reach = base_reach * 1.10f;
			height = 120.0f;
		}
	}

	// 3. Staggered cook-off flashes for industrial implosions, or initial blast / topple crash flash.
	if (mode == COLLAPSE_IMPLODE && t < Look::IMPLODE_COOK_S + 0.28f) {
		int const blasts = Implode_Cook_Blast_Count(cells);
		float cook_s = 0.0f;
		for (int i = 0; i < blasts; i++) {
			cook_s = std::max(cook_s, Implode_Blast_Pulse(t, Implode_Cook_Blast_Time(i, blasts, seed)));
		}
		cook_s *= 0.85f;
		if (cook_s > strength) {
			r = 1.00f;
			g = 0.62f;
			b = 0.24f;
			strength = cook_s;
			reach = base_reach * 1.10f;
		}
	} else if (t < Look::LIGHT_BLAST_S) {
		float const f = 1.0f - t / Look::LIGHT_BLAST_S;
		float const s = 0.74f * f * f;
		if (s > strength) {
			r = 1.00f;
			g = 0.60f;
			b = 0.22f;
			strength = s;
			reach = base_reach;
		}
	}

	if (mode == COLLAPSE_TOPPLE) {
		float const crash_t = Look::TOPPLE_DELAY_S + Look::TOPPLE_FALL_S;
		float const ct = t - crash_t;
		if (ct >= 0.0f && ct < 0.24f) {
			float const cf = 1.0f - ct / 0.24f;
			float const s = 0.42f * cf * cf;
			if (s > strength) {
				r = 1.00f;
				g = 0.65f;
				b = 0.30f;
				strength = s;
				reach = base_reach * 0.90f;
				height = 48.0f;
			}
		}
	}

	strength = std::clamp(strength, 0.0f, 0.95f);
	if (strength <= 0.01f) {
		return out;
	}
	out.Active = true;
	out.R = r * strength;
	out.G = g * strength;
	out.B = b * strength;
	out.Strength = strength;
	out.ReachLeptons = reach;
	out.HeightLeptons = height;
	return out;
}


/*
 * Who owns the body picture. A structure that dies while its build-up still plays is drawn with its type's build-up
 * art (BuildingClass::Get_Image_Data). A type that loads that art on demand and frees it after use (DemandLoadBuildup
 * and FreeBuildup in art.ini) frees it as the dead building is deleted, the frame after the collapse began, so the
 * collapse must draw its own copy. Every other picture (the type's own image, the deploying picture, build-up art
 * that is kept) lives as long as the type and is borrowed.
 */
inline bool Body_Needs_Own_Copy(void const * body, void const * type_buildup, bool demand_load_buildup, bool free_buildup)
{
	return body != nullptr && body == type_buildup && demand_load_buildup && free_buildup;
}


/// A copy read again from the same file stands in for the art only if it has the same frames and canvas.
inline bool Body_Copy_Fits(int count, int width, int height, int copy_count, int copy_width, int copy_height)
{
	return count > 0 && copy_count == count && copy_width == width && copy_height == height;
}

}

#include "vehicledeathmath.h"

#endif
