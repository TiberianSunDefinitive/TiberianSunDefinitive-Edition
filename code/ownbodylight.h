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
#include <vector>

/*
 * A structure's light on its own art (GPU world view, docs/gpu_lighting.md "Own-body light"; gpulight.h
 * GPU_LIGHT_OWN_BODY). Render only. A lamp, beacon or flame on a structure lights the ground through the world light
 * pass, whose point lights are weighed by the 3D point each pixel's depth key decodes to; on upright structure art that
 * point is not where the art is drawn, so the owner's own body took none of it. This light lights only that building's
 * body pixels, falling off in screen space from the pixel where the lamp or flame is drawn and shaped by the baked
 * normal map, as the body key light of the window lamps is (fs_worldlight.sc).
 */
namespace OwnBodyLight {
	// Share of the light a lamp or flame throws on the ground that it throws on its own body: one strength for all.
	constexpr float SHARE = 0.5f;
	// Lights of this kind a building throws at most (strongest first, then by place).
	constexpr int PER_BUILDING = 3;
	// Screen radius, as a reach in leptons (a lamp's light falls off within about a cell and a half of it).
	constexpr float LAMP_REACH = 384.0f;

	// View columns per lepton of X - Y and view rows per lepton of X + Y (gpulight.cpp ISO_X, ISO_Y).
	constexpr float ISO_X = 24.0f / 256.0f;
	constexpr float ISO_Y = 12.0f / 256.0f;

	/*
	 * The world point at height z whose view pixel is (view_x, view_y): the inverse of the light pass's projection
	 * (sx = (X - Y) x ISO_X - tac_x, sy = (X + Y) x ISO_Y - tac_y - z x zpx). The pass reads this light at that pixel.
	 */
	inline void Place_At_Pixel(float view_x, float view_y, float tac_x, float tac_y, float z, float zpx, float & x, float & y)
	{
		float const d = (view_x + tac_x) / ISO_X;
		float const s = (view_y + tac_y + z * zpx) / ISO_Y;
		x = (s + d) * 0.5f;
		y = (s - d) * 0.5f;
	}


	/*
	 * The building's key in the light pass's building records (tactical.cpp GpuLight_Add_Building, the body key light):
	 * its footprint's centre across and into the screen, from the footprint's corner (leptons) and size (cells).
	 */
	inline void Building_Key(float corner_x, float corner_y, float cells_w, float cells_h, float & across, float & into)
	{
		across = (corner_x - corner_y + 128.0f * (cells_w - cells_h)) * 0.70710678f;
		into = (corner_x + corner_y + 128.0f * (cells_w + cells_h)) * 0.70710678f;
	}


	// The falloff the pass applies at a screen offset (dx, dy) from the lamp's pixel within a radius of r pixels.
	inline float Falloff(float dx, float dy, float r)
	{
		float const q = std::min((dx * dx + dy * dy) / std::max(r * r, 1.0f), 1.0f);
		return((1.0f - q) * (1.0f - q));
	}


	struct Candidate {
		float Strength = 0.0f;		// Ranks the candidates: the light's peak channel.
		float ViewX = 0.0f;			// The lamp's place across and into the view, any scale (equals are kept by place, so the choice holds from frame to frame).
		float ViewY = 0.0f;
		int Index = 0;				// The caller's own index of the light.
	};

	// Keeps the n strongest candidates, then the leftmost and topmost of equals.
	inline void Keep_Strongest(std::vector<Candidate> & list, int n)
	{
		std::sort(list.begin(), list.end(), [](Candidate const & a, Candidate const & b) {
			if (a.Strength != b.Strength) return a.Strength > b.Strength;
			if (a.ViewX != b.ViewX) return a.ViewX < b.ViewX;
			return a.ViewY < b.ViewY;
		});
		if (static_cast<int>(list.size()) > n) {
			list.resize(static_cast<size_t>(std::max(n, 0)));
		}
	}
}
