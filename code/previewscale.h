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
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>


namespace PreviewScale
{
	// One preview pixel covers this many map pixels at scale 1 (the original two-by-one pixels per cell).
	int const MAP_PIXELS_PER_PREVIEW_PIXEL = 24;

	// The longest side of a picture stored in a map file.
	int const STORED_SIDE_MAX = 4096;

	// More red pixels than the start markers of a stored picture ever have.
	std::size_t const MARKER_PIXELS_MAX = 4096;

	inline bool Is_Stored_Size(int width, int height)
	{
		return(width > 0 && height > 0 && width <= STORED_SIDE_MAX && height <= STORED_SIDE_MAX);
	}

	// The preview size for a map rectangle, which keeps the aspect ratio of the map.
	inline int Output_Size(int map_pixels, int scale)
	{
		scale = std::clamp(scale, 1, MAP_PIXELS_PER_PREVIEW_PIXEL);
		return(std::max(1, (map_pixels * scale + MAP_PIXELS_PER_PREVIEW_PIXEL - 1) / MAP_PIXELS_PER_PREVIEW_PIXEL));
	}


	// The most pixels of a preview: a 256 x 256 map at scale 4 (two by one pixels per cell at scale 1).
	int const MAX_PREVIEW_PIXELS = 1 << 21;

	// The largest scale up to `scale` whose preview keeps within MAX_PREVIEW_PIXELS; 1 at the least.
	inline int Fit_Scale(int map_width, int map_height, int scale)
	{
		scale = std::clamp(scale, 1, MAP_PIXELS_PER_PREVIEW_PIXEL);
		while (scale > 1 && (long long)Output_Size(map_width, scale) * Output_Size(map_height, scale) > MAX_PREVIEW_PIXELS) {
			scale--;
		}
		return(scale);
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
		static constexpr int LUT_STEPS = 4096;
		static std::array<float, LUT_STEPS + 1> const table = [] {
			std::array<float, LUT_STEPS + 1> t{};
			for (int i = 0; i <= LUT_STEPS; ++i) {
				double const x = static_cast<double>(i) / static_cast<double>(LUT_STEPS);
				double const s = 1.055 * std::pow(x, 2.0 / 2.4) - 0.055;
				t[static_cast<std::size_t>(i)] = static_cast<float>(s * 255.0);
			}
			return t;
		}();

		if (!(linear > 0.0f)) {
			return(0.0f);
		}
		if (linear >= 1.0f) {
			return(255.0f);
		}
		if (linear <= 0.0031308f) {
			return(linear * (12.92f * 255.0f));
		}
		float const pos = std::sqrt(linear) * static_cast<float>(LUT_STEPS);
		int const idx = std::min(static_cast<int>(pos), LUT_STEPS - 1);
		float const frac = pos - static_cast<float>(idx);
		return(table[static_cast<std::size_t>(idx)] + (table[static_cast<std::size_t>(idx + 1)] - table[static_cast<std::size_t>(idx)]) * frac);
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
			Sums((size_t)Width * Height * 4, 0.0f),
			Columns((size_t)std::max(map_width, 0))
		{
			float const k = (float)Scale / (float)MAP_PIXELS_PER_PREVIEW_PIXEL;
			for (size_t x = 0; x < Columns.size(); x++) {
				Columns[x] = Span_Of((int)x, k, Width);
			}
		}

		int Out_Width(void) const { return(Width); }
		int Out_Height(void) const { return(Height); }

		// Adds a run of map pixels from (x, y) to the right, each through the linear light of its value in `linear`. The
		// sums come out exactly as from Add for each pixel in turn; a large map has hundreds of millions of them.
		struct Light
		{
			float R;
			float G;
			float B;
		};

		void Add_Row(int x, int y, int count, unsigned short const * pixels, Light const * linear)
		{
			if (x < 0 || y < 0 || (size_t)x + (size_t)std::max(count, 0) > Columns.size()) {
				return;
			}
			Span const row = Span_Of(y, (float)Scale / (float)MAP_PIXELS_PER_PREVIEW_PIXEL, Height);
			for (int part = 0; part < row.Count; part++) {
				float * const line = &Sums[(size_t)(row.First + part) * Width * 4];
				float const wy = row.Weight[part];
				for (int i = 0; i < count; i++) {
					Span const & column = Columns[(size_t)x + i];
					Light const & light = linear[pixels[i]];
					for (int side = 0; side < column.Count; side++) {
						float const w = column.Weight[side] * wy;
						float * const cell = &line[(size_t)(column.First + side) * 4];
						cell[0] += light.R * w;
						cell[1] += light.G * w;
						cell[2] += light.B * w;
						cell[3] += w;
					}
				}
			}
		}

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
		// The preview pixels that one map pixel falls on along an axis, with its share in each. It is at most as large as
		// one of them, so there are at most two.
		struct Span
		{
			int First = 0;
			int Count = 0;
			float Weight[2] = {};
		};

		static Span Span_Of(int at, float k, int limit)
		{
			Span span;
			float const f0 = (float)at * k;
			float const f1 = f0 + k;
			span.First = (int)std::floor(f0);
			for (int d = span.First; span.Count < 2 && d < limit && (float)d < f1; d++) {
				float const w = std::min(f1, (float)(d + 1)) - std::max(f0, (float)d);
				if (w <= 0.0f) {
					if (span.Count == 0) {
						span.First = d + 1;
						continue;
					}
					break;
				}
				span.Weight[span.Count++] = w;
			}
			return(span);
		}

		int Scale;
		int Width;
		int Height;
		std::vector<float> Sums;
		std::vector<Span> Columns;
	};
}
