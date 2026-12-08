/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure, render-only math for GPU re-projection of Modern HD ground infantry
// shadows onto PAINTED_SHADOW_DIR = (+0.9597, -0.2809), anchored at the feet.
// Kept free of engine and bgfx types so unit tests can include it directly.

#pragma once

#include <algorithm>
#include <cmath>

namespace ProjShadowMath
{
	// Matches gpusprite.cpp PAINTED_SHADOW_DIR_X / _Y and SunShadow::PAINTED_DIR_X / _Y.
	inline constexpr float DIR_X = 0.9597f;
	inline constexpr float DIR_Y = -0.2809f;

	// Conservative stretch clamp and penumbra quad margin (pixels).
	inline constexpr float MIN_STRETCH = 0.5f;
	inline constexpr float MAX_STRETCH = 2.0f;
	inline constexpr float PENUMBRA_MAX_PX = 2.8f;
	inline constexpr float QUAD_MARGIN_PX = 4.0f;

	struct Params
	{
		float FootY = 0.5f;		// Center of lowest opaque body row (lowest_row + 0.5f).
		float Sx = DIR_X;		// Stretch * DIR_X (> 0).
		float Sy = DIR_Y;		// Stretch * DIR_Y (< 0).
	};

	/// Builds affine projection parameters for a body frame whose lowest opaque row is `lowest_row`.
	inline Params Make_Params(int lowest_row, float stretch)
	{
		float const s = std::clamp(stretch, MIN_STRETCH, MAX_STRETCH);
		Params p;
		p.FootY = static_cast<float>(std::max(lowest_row, 0)) + 0.5f;
		p.Sx = s * DIR_X;
		p.Sy = s * DIR_Y;
		return p;
	}

	/// Projects body-local point `(bx, by)` at height `h = FootY - by` onto ground `(qx, qy)`.
	inline void Forward(Params const & p, float bx, float by, float & qx, float & qy)
	{
		float const h = p.FootY - by;
		qx = bx + h * p.Sx;
		qy = p.FootY + h * p.Sy;
	}

	/// Inverse-maps ground point `(qx, qy)` back to body-local `(bx, by)`.
	inline bool Inverse(Params const & p, float qx, float qy, float & bx, float & by)
	{
		if (p.Sy >= -1.0e-6f) {
			return false;
		}
		float const h = (qy - p.FootY) / p.Sy;
		by = p.FootY - h;
		bx = qx - h * p.Sx;
		return true;
	}

	struct Bounds
	{
		int X0 = 0;
		int Y0 = 0;
		int X1 = 0;
		int Y1 = 0;
	};

	/// Computes exclusive body-local bounding box `[X0, X1) x [Y0, Y1)` enclosing all projected
	/// corners of `[0, body_w] x [0, FootY]` plus the penumbra margin.
	inline Bounds Projected_Bounds(Params const & p, int body_w, int body_h, float margin = QUAD_MARGIN_PX)
	{
		if (body_w <= 0 || body_h <= 0 || p.Sy >= -1.0e-6f) {
			return Bounds{};
		}
		float const pad = std::max(margin, 0.0f);
		float const xs[4] = { 0.0f, static_cast<float>(body_w), 0.0f, static_cast<float>(body_w) };
		float const ys[4] = { 0.0f, 0.0f, p.FootY, p.FootY };
		float min_x = 1.0e9f;
		float min_y = 1.0e9f;
		float max_x = -1.0e9f;
		float max_y = -1.0e9f;
		for (int i = 0; i < 4; ++i) {
			float qx = 0.0f;
			float qy = 0.0f;
			Forward(p, xs[i], ys[i], qx, qy);
			min_x = std::min(min_x, qx);
			min_y = std::min(min_y, qy);
			max_x = std::max(max_x, qx);
			max_y = std::max(max_y, qy);
		}
		max_y = std::max(max_y, p.FootY + 0.5f);
		Bounds b;
		b.X0 = static_cast<int>(std::floor(min_x - pad));
		b.Y0 = static_cast<int>(std::floor(min_y - pad));
		b.X1 = static_cast<int>(std::ceil(max_x + pad));
		b.Y1 = static_cast<int>(std::ceil(max_y + pad));
		return b;
	}
}
