/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Conservative coarse screen-space frustum bounds for Tactical::Draw_Objects.
// Presentation only: preserves simulation state and every visible body, shadow,
// mirror reflection, light caster, and UI decoration overlapping the viewport.

#pragma once

#include <algorithm>
#include <cmath>

namespace DrawCull
{
	// Tactical::Coord_To_Pixel edge zone (ISO_TILE_PIXEL_W * 6 = 288, ISO_TILE_PIXEL_H * 6 = 144).
	inline constexpr int EDGE_ZONE_W = 48 * 6;
	inline constexpr int EDGE_ZONE_H = 24 * 6;

	// Generous bound on single-tick RenderInterp::Lerp / Host_Shift screen displacement.
	inline constexpr int LERP_PAD_PX = 64;

	// Dynamic interpolation pad scaled by active multi-tick RenderInterp::Behind() lag
	// (0 when Behind() == 0, 64 at <=1 tick, up to 320 >= 272 px at PRESENT_MAX_BEHIND = 5 ticks).
	inline int Lerp_Pad_For_Lag(double behind_ticks)
	{
		if (behind_ticks <= 0.0) {
			return 0;
		}
		return static_cast<int>(std::ceil(behind_ticks)) * LERP_PAD_PX;
	}

	// How far beside its true place an aircraft is drawn at most in a dogfight: AirMotion::LEASH_END cells along a row of the screen, and as much of its height.
	inline constexpr int DOGFIGHT_PAD_PX = 112;

	// Margin around BuildingClass::Get_Render_Rect() for selection brackets, block health bar,
	// pips, power/queue readouts, turrets, and exiting factory units.
	inline constexpr int BUILDING_MARGIN_PX = 96;

	// Margin around a building anchor for off-screen dynamic light pools (lamps/windows/beacons up to ~420 leptons).
	inline constexpr int BUILDING_LIGHT_MARGIN_PX = 384;

	// Tall RTTI_ANIM upward reach (Ion beams, nuke clouds, skyscraper fire plumes, drop-pod entry streaks).
	inline constexpr int ANIM_TOP_PAD_PX = 432;

	// GpuWaterLook::REFLECT_COPY_HALF_W / REFLECT_COPY_TALL from gputerrain.h.
	inline constexpr int MIRROR_HALF_W_PX = 96;
	inline constexpr int MIRROR_TALL_PX = 160;

	// GpuLightLook::CAST_MAX_LEN (768 leptons = 3 cells): 3 * 48 = 144px X, 3 * 24 = 72px Y.
	inline constexpr int CAST_SHADOW_HALF_W_PX = 144;
	inline constexpr int CAST_SHADOW_HALF_H_PX = 96;

	enum MobileKind
	{
		MOBILE_INFANTRY = 0,
		MOBILE_UNIT = 1,
		MOBILE_AIRCRAFT = 2
	};

	struct ScreenBox
	{
		int Left;
		int Top;
		int Right;
		int Bottom;
	};

	inline constexpr bool Overlaps_View(ScreenBox const & box, int view_w, int view_h)
	{
		return box.Right >= 0 && box.Left <= view_w && box.Bottom >= 0 && box.Top <= view_h;
	}

	inline constexpr bool Overlaps_View_X(ScreenBox const & box, int view_w)
	{
		return box.Right >= 0 && box.Left <= view_w;
	}

	inline ScreenBox Edge_Zone_Box(int px, int py, int extra_pad = 0)
	{
		int const pad_w = EDGE_ZONE_W + extra_pad;
		int const pad_h = EDGE_ZONE_H + extra_pad;
		return ScreenBox{ px - pad_w, py - pad_h, px + pad_w, py + pad_h };
	}

	// Conservative screen bounding box for an RTTI_ANIM anchored at (px, py) with optional art dimensions.
	// Prevents tall beams/plumes/drop-pod trails from clipping at EDGE_ZONE_H (-144 px).
	inline ScreenBox Anim_Box(int px, int py, int shape_w, int shape_h, int lerp_pad_px = 0)
	{
		int const pad = std::max(0, lerp_pad_px);
		int const half_w = std::max(EDGE_ZONE_W, std::max(0, shape_w) / 2 + 64) + pad;
		int const top_pad = std::max(ANIM_TOP_PAD_PX, std::max(0, shape_h) + 96) + pad;
		int const bottom_pad = std::max(EDGE_ZONE_H, std::max(0, shape_h) / 2 + 64) + pad;
		return ScreenBox{ px - half_w, py - top_pad, px + half_w, py + bottom_pad };
	}

	inline ScreenBox Building_Box(int rx, int ry, int rw, int rh)
	{
		return ScreenBox{
			rx - BUILDING_MARGIN_PX,
			ry - BUILDING_MARGIN_PX,
			rx + rw + BUILDING_MARGIN_PX,
			ry + rh + BUILDING_MARGIN_PX
		};
	}

	// Screen box for keeping 3D building dynamic ground lights alive while illuminating visible ground.
	inline ScreenBox Building_Light_Box(int px, int py, int reach_pad_px = BUILDING_LIGHT_MARGIN_PX)
	{
		int const pad = std::max(BUILDING_MARGIN_PX, reach_pad_px);
		return ScreenBox{ px - pad, py - pad, px + pad, py + pad };
	}

	// Conservative screen bounding box for a mobile TechnoClass (infantry, unit, aircraft)
	// anchored at tactical-relative screen pixel (px, py) of its Center_Coord().
	// agl_px is signed: positive = Z_Lepton_To_Pixel(HeightAGL) downward to its ground shadow,
	// negative = -Z_Lepton_To_Pixel(-HeightAGL) upward to its subterranean ground indicator.
	inline ScreenBox Mobile_Box(int px, int py, MobileKind kind, int agl_px, bool mirror_possible, bool lights_active, int lerp_pad_px)
	{
		int const lerp_pad = std::max(0, lerp_pad_px);
		int const safe_agl = std::max(0, agl_px);
		int const below_ground = std::max(0, -agl_px);

		int half_w = 112;
		int top_pad = 128;
		int bottom_pad = safe_agl + 96;

		if (kind == MOBILE_INFANTRY) {
			half_w = 96;	// Covers projected Modern HD infantry shadows (up to ~91 px right on tall units at MAX_STRETCH) even on bridges without lights.
			top_pad = 80;
			bottom_pad = safe_agl + 64;
		} else if (kind == MOBILE_AIRCRAFT) {
			half_w = 128;
			top_pad = 128;
			bottom_pad = safe_agl + 96;
		}

		if (below_ground > 0) {
			// Subterranean unit under an elevated plateau: Hidden_Ground_Mark and click-picking
			// project upward by below_ground pixels to surface elevation.
			top_pad = std::max(top_pad, below_ground + 64);
		}

		if (mirror_possible) {
			half_w = std::max(half_w, MIRROR_HALF_W_PX);
			// Mirror copy extends down to foot.Y + lift + REFLECT_COPY_TALL = py + 2 * agl_px + 160.
			bottom_pad = std::max(bottom_pad, 2 * safe_agl + MIRROR_TALL_PX);
		}

		if (lights_active) {
			half_w = std::max(half_w, CAST_SHADOW_HALF_W_PX);
			top_pad = std::max(top_pad, CAST_SHADOW_HALF_H_PX + 32);
			bottom_pad = std::max(bottom_pad, safe_agl + CAST_SHADOW_HALF_H_PX);
		}

		return ScreenBox{
			px - (half_w + lerp_pad),
			py - (top_pad + lerp_pad),
			px + (half_w + lerp_pad),
			py + (bottom_pad + lerp_pad)
		};
	}
}
