/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Area-averaged downscaling of the map render into a preview picture, in linear light.
// Pure: no engine types. Presentation only.

#include "mapbounds.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>


namespace PreviewScale
{
	// One preview pixel covers this many map pixels at scale 1 (the original two-by-one pixels per cell).
	int const MAP_PIXELS_PER_PREVIEW_PIXEL = 24;

	// The preview size for a map rectangle, which keeps the aspect ratio of the map.
	inline int Output_Size(int map_pixels, int scale)
	{
		scale = std::clamp(scale, 1, MAP_PIXELS_PER_PREVIEW_PIXEL);
		return(std::max(1, (map_pixels * scale + MAP_PIXELS_PER_PREVIEW_PIXEL - 1) / MAP_PIXELS_PER_PREVIEW_PIXEL));
	}


	// Crops a playable map rectangle to the centres of its outermost playable cells (MapBounds::Edge_Box)
	// so outer sawtooth gaps and border cells stay out of previews. Falls back to `play` when the playable
	// area is smaller than two cells on either axis or Edge_Box collapses.
	inline MapBounds::Box Preview_Bounds(MapBounds::Box const & play, int local_width, int local_height)
	{
		if (local_width < 2 || local_height < 2) {
			return(play);
		}
		MapBounds::Box const edge = MapBounds::Edge_Box(play);
		if (edge.Width <= 0 || edge.Height <= 0) {
			return(play);
		}
		return(edge);
	}


	inline float To_Linear(int value)
	{
		static std::vector<float> table;
		if (table.empty()) {
			table.resize(256);
			for (int i = 0; i < 256; i++) {
				float const s = (float)i / 255.0f;
				table[i] = (s <= 0.04045f) ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
			}
		}
		return(table[std::clamp(value, 0, 255)]);
	}


	inline float To_Srgb(float linear)
	{
		linear = std::clamp(linear, 0.0f, 1.0f);
		float const s = (linear <= 0.0031308f) ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
		return(s * 255.0f);
	}


	// Collects map pixels (8 bits per channel) into the preview and resolves each preview pixel to the mean of
	// the light that fell on it, every map pixel weighted by the share of it that lies inside the preview pixel.
	class Accumulator
	{
	public:
		Accumulator(int map_width, int map_height, int scale) :
			Scale(std::clamp(scale, 1, MAP_PIXELS_PER_PREVIEW_PIXEL)),
			Width(Output_Size(map_width, scale)),
			Height(Output_Size(map_height, scale)),
			Sums((size_t)Width * Height * 4, 0.0f)
		{
		}

		int Out_Width(void) const { return(Width); }
		int Out_Height(void) const { return(Height); }

		// Adds the map pixel at (x, y) of the rectangle the accumulator was sized for.
		void Add(int x, int y, int red, int green, int blue)
		{
			float const k = (float)Scale / (float)MAP_PIXELS_PER_PREVIEW_PIXEL;
			float const fx0 = (float)x * k;
			float const fy0 = (float)y * k;
			float const fx1 = fx0 + k;
			float const fy1 = fy0 + k;
			int const ix0 = (int)std::floor(fx0);
			int const iy0 = (int)std::floor(fy0);
			float const r = To_Linear(red);
			float const g = To_Linear(green);
			float const b = To_Linear(blue);

			for (int dy = iy0; dy < Height && (float)dy < fy1; dy++) {
				float const wy = std::min(fy1, (float)(dy + 1)) - std::max(fy0, (float)dy);
				if (wy <= 0.0f || dy < 0) continue;
				for (int dx = ix0; dx < Width && (float)dx < fx1; dx++) {
					float const wx = std::min(fx1, (float)(dx + 1)) - std::max(fx0, (float)dx);
					if (wx <= 0.0f || dx < 0) continue;
					float const w = wx * wy;
					float * cell = &Sums[((size_t)dy * Width + dx) * 4];
					cell[0] += r * w;
					cell[1] += g * w;
					cell[2] += b * w;
					cell[3] += w;
				}
			}
		}

		// The preview pixel at (x, y) as 8-bit channels; false when no map pixel reached it.
		bool Resolve(int x, int y, int & red, int & green, int & blue) const
		{
			float const * cell = &Sums[((size_t)y * Width + x) * 4];
			if (cell[3] <= 0.0f) {
				return(false);
			}
			red = (int)(To_Srgb(cell[0] / cell[3]) + 0.5f);
			green = (int)(To_Srgb(cell[1] / cell[3]) + 0.5f);
			blue = (int)(To_Srgb(cell[2] / cell[3]) + 0.5f);
			return(true);
		}

	private:
		int Scale;
		int Width;
		int Height;
		std::vector<float> Sums;
	};
}
