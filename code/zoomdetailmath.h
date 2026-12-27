/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Full-detail structures in the camera zoom ([Video] ZoomDetail, zoomdetail.cpp): the arithmetic of
// the pass that does not need the GPU. Pure: no engine types. Presentation only; nothing here reaches the simulation.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>


namespace ZoomDetailMath
{
	int const MAX_SPRITES = 1000;		// The mask stores a sprite's number / 1024 in a 16-bit channel.
	int const OVERLAY = 2048;			// Added to the number of an overlay (fs_gpusprite.sc).
	int const BLOCK = 2048;				// The art page is filled and emptied in square blocks of this side.

	/*
	 * The texels per game pixel a sprite is held at for a zoom: the smallest reduction of its file that still has a
	 * texel for every screen pixel, or the file's own scale when none has. 0: the file has nothing the 1x picture lacks,
	 * or the view is not magnified.
	 */
	inline int Level(float zoom, int file_scale)
	{
		if (file_scale < 2 || zoom < 1.01f) {
			return(0);
		}
		for (int level = 2; level < file_scale; level++) {
			if (file_scale % level == 0 && float(level) >= zoom - 0.01f) {
				return(level);
			}
		}
		return(file_scale);
	}


	// A pixel of the mask, 16 bits a channel: the share that is full-detail art, its number / 1024 and the overlays' share,
	// both times the share. This is the GPU's blend and fs_zoomdetail.sc's reading of it, for the test of their arithmetic.
	struct MaskPixel
	{
		float Share = 0.0f, Number = 0.0f, Overlay = 0.0f;

		void Draw(int number, bool overlay, float alpha)		// number 0: a sprite without full-detail art
		{
			auto const blend = [alpha](float source, float old) {
				return(std::floor((source * alpha + old * (1.0f - alpha)) * 65535.0f + 0.5f) / 65535.0f);
			};
			Share = blend(number > 0 ? 1.0f : 0.0f, Share);
			Number = blend(float(number) / 1024.0f, Number);
			Overlay = blend(overlay ? 1.0f : 0.0f, Overlay);
		}

		// Nothing but this sprite, or nothing but an overlay of alpha top over a sprite of alpha below.
		bool Is(int number, bool overlay = false, float top = 0.0f, int under = 0, float below = 0.0f) const
		{
			float const slack = 0.0006f / Share;
			float const part = overlay ? top / std::max(top + below * (1.0f - top), 1.0e-4f) : 0.0f;
			float const want = (overlay && under > 0) ? float(under) + part * float(number - under) : float(number);
			return(std::fabs(Overlay / Share - part) < 0.02f + slack && std::fabs(Number / Share * 1024.0f - want) < 0.04f + 40.0f * slack);
		}
	};


	// Is a sprite an overlay on an earlier one: no larger, and at least half of it within? Positions in game pixels.
	inline bool Lies_On(int x, int y, int w, int h, int under_x, int under_y, int under_w, int under_h)
	{
		int const iw = std::min(x + w, under_x + under_w) - std::max(x, under_x);
		int const ih = std::min(y + h, under_y + under_h) - std::max(y, under_y);
		return(iw > 0 && ih > 0 && int64_t(w) * h <= int64_t(under_w) * under_h && int64_t(iw) * ih * 2 >= int64_t(w) * h);
	}


	// The block of a full page to empty for new art: the one unused the longest, or -1 while every block was used since
	// the frame given. used holds each block's last frame.
	inline int Oldest_Block(int const * used, int count, int since)
	{
		int best = -1;
		for (int i = 0; i < count; i++) {
			if (used[i] < since && (best < 0 || used[i] < used[best])) {
				best = i;
			}
		}
		return(best);
	}


	struct ArtSource
	{
		uint8_t const * Rgba = nullptr;			// Straight alpha, Width x Height x 4.
		uint8_t const * Accent = nullptr;		// Width x Height, or none.
		uint8_t const * Emissive = nullptr;		// Width x Height, or none.
		int Width = 0;
		int Height = 0;
		int X = 0, Y = 0;						// Where its first texel lies from the top left of the output, in file texels.
	};

	/*
	 * Reduces a frame by a whole step to width x height texels, premultiplied by alpha, with a border of one clear texel on
	 * every side: rgba takes (width + 2) x (height + 2) x 4 bytes, aux (accent, emissive) x 2 bytes.
	 */
	inline void Reduce(ArtSource const & source, int step, int width, int height, uint8_t * rgba, uint8_t * aux)
	{
		int const pitch = width + 2;
		std::fill(rgba, rgba + size_t(pitch) * size_t(height + 2) * 4u, uint8_t(0));
		std::fill(aux, aux + size_t(pitch) * size_t(height + 2) * 2u, uint8_t(0));
		if (step == 1) {
			// The file's own texels, the usual case at the largest zoom: no sums.
			for (int y = std::max(source.Y, 0); y < std::min(source.Y + source.Height, height); y++) {
				for (int x = std::max(source.X, 0); x < std::min(source.X + source.Width, width); x++) {
					size_t const at = size_t(y - source.Y) * size_t(source.Width) + size_t(x - source.X);
					uint32_t const a = source.Rgba[at * 4u + 3u];
					if (a == 0) {
						continue;
					}
					size_t const out = size_t(y + 1) * size_t(pitch) + size_t(x + 1);
					rgba[out * 4u + 0u] = uint8_t((source.Rgba[at * 4u + 0u] * a + 127u) / 255u);
					rgba[out * 4u + 1u] = uint8_t((source.Rgba[at * 4u + 1u] * a + 127u) / 255u);
					rgba[out * 4u + 2u] = uint8_t((source.Rgba[at * 4u + 2u] * a + 127u) / 255u);
					rgba[out * 4u + 3u] = uint8_t(a);
					aux[out * 2u + 0u] = (source.Accent != nullptr) ? uint8_t((source.Accent[at] * a + 127u) / 255u) : uint8_t(0);
					aux[out * 2u + 1u] = (source.Emissive != nullptr) ? uint8_t((source.Emissive[at] * a + 127u) / 255u) : uint8_t(0);
				}
			}
			return;
		}
		if (step == 2) {
			for (int y = 0; y < height; y++) {
				int const sy0 = y * 2 - source.Y;
				int const sy1 = sy0 + 1;
				bool const full_y = (sy0 >= 0 && sy1 < source.Height);
				for (int x = 0; x < width; x++) {
					int const sx0 = x * 2 - source.X;
					int const sx1 = sx0 + 1;
					uint32_t sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0, sum4 = 0, sum5 = 0;
					if (full_y && sx0 >= 0 && sx1 < source.Width) {
						size_t const r0 = size_t(sy0) * size_t(source.Width) + size_t(sx0);
						size_t const r1 = r0 + size_t(source.Width);
						size_t const idx[4] = { r0, r0 + 1u, r1, r1 + 1u };
						for (int k = 0; k < 4; k++) {
							size_t const at = idx[k];
							uint32_t const a = source.Rgba[at * 4u + 3u];
							if (a == 0) continue;
							sum0 += source.Rgba[at * 4u + 0u] * a;
							sum1 += source.Rgba[at * 4u + 1u] * a;
							sum2 += source.Rgba[at * 4u + 2u] * a;
							sum3 += a;
							if (source.Accent != nullptr) sum4 += source.Accent[at] * a;
							if (source.Emissive != nullptr) sum5 += source.Emissive[at] * a;
						}
					} else {
						int const y0 = std::max(sy0, 0);
						int const y1 = std::min(sy1 + 1, source.Height);
						int const x0 = std::max(sx0, 0);
						int const x1 = std::min(sx1 + 1, source.Width);
						for (int sy = y0; sy < y1; sy++) {
							for (int sx = x0; sx < x1; sx++) {
								size_t const at = size_t(sy) * size_t(source.Width) + size_t(sx);
								uint32_t const a = source.Rgba[at * 4u + 3u];
								if (a == 0) continue;
								sum0 += source.Rgba[at * 4u + 0u] * a;
								sum1 += source.Rgba[at * 4u + 1u] * a;
								sum2 += source.Rgba[at * 4u + 2u] * a;
								sum3 += a;
								if (source.Accent != nullptr) sum4 += source.Accent[at] * a;
								if (source.Emissive != nullptr) sum5 += source.Emissive[at] * a;
							}
						}
					}
					if (sum3 == 0) continue;
					size_t const out = size_t(y + 1) * size_t(pitch) + size_t(x + 1);
					rgba[out * 4u + 0u] = uint8_t((sum0 + 510u) / 1020u);
					rgba[out * 4u + 1u] = uint8_t((sum1 + 510u) / 1020u);
					rgba[out * 4u + 2u] = uint8_t((sum2 + 510u) / 1020u);
					rgba[out * 4u + 3u] = uint8_t((sum3 + 2u) / 4u);
					aux[out * 2u + 0u] = uint8_t((sum4 + 510u) / 1020u);
					aux[out * 2u + 1u] = uint8_t((sum5 + 510u) / 1020u);
				}
			}
			return;
		}
		uint32_t const area = uint32_t(step * step);
		uint32_t const whole = area * 255u;
		for (int y = 0; y < height; y++) {
			int const y0 = std::max(y * step - source.Y, 0);
			int const y1 = std::min((y + 1) * step - source.Y, source.Height);
			if (y0 >= y1) {
				continue;
			}
			for (int x = 0; x < width; x++) {
				int const x0 = std::max(x * step - source.X, 0);
				int const x1 = std::min((x + 1) * step - source.X, source.Width);
				uint32_t sum[6] = { 0, 0, 0, 0, 0, 0 };
				for (int sy = y0; sy < y1; sy++) {
					for (int sx = x0; sx < x1; sx++) {
						size_t const at = size_t(sy) * size_t(source.Width) + size_t(sx);
						uint32_t const a = source.Rgba[at * 4u + 3u];
						if (a == 0) {
							continue;
						}
						sum[0] += source.Rgba[at * 4u + 0u] * a;
						sum[1] += source.Rgba[at * 4u + 1u] * a;
						sum[2] += source.Rgba[at * 4u + 2u] * a;
						sum[3] += a;
						sum[4] += (source.Accent != nullptr) ? source.Accent[at] * a : 0u;
						sum[5] += (source.Emissive != nullptr) ? source.Emissive[at] * a : 0u;
					}
				}
				if (sum[3] == 0) {
					continue;
				}
				size_t const out = size_t(y + 1) * size_t(pitch) + size_t(x + 1);
				rgba[out * 4u + 0u] = uint8_t((sum[0] + whole / 2u) / whole);
				rgba[out * 4u + 1u] = uint8_t((sum[1] + whole / 2u) / whole);
				rgba[out * 4u + 2u] = uint8_t((sum[2] + whole / 2u) / whole);
				rgba[out * 4u + 3u] = uint8_t((sum[3] + area / 2u) / area);
				aux[out * 2u + 0u] = uint8_t((sum[4] + whole / 2u) / whole);
				aux[out * 2u + 1u] = uint8_t((sum[5] + whole / 2u) / whole);
			}
		}
	}


	// The side of the art page for the video memory left, in megabytes (below 0: not known). 0: too little, no pass.
	// A page of w x h texels takes 6 bytes a texel. Plants that live hold all frames of their round there, so a colony of big ones
	// seen on a large screen wants the double page, 400 MB.
	inline void Page_Size(int64_t free_mb, int max_texture, int & width, int & height)
	{
		width = 8192;
		height = (free_mb >= 4000) ? 8192 : 4096;
		if (max_texture < 8192 || (free_mb >= 0 && free_mb < 800)) {
			width = 4096;
			height = 4096;
		}
		if (max_texture < 4096 || (free_mb >= 0 && free_mb < 400)) {
			width = 0;
			height = 0;
		}
	}
}
