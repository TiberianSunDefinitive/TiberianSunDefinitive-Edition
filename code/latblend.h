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
#include <vector>

/*
 * Ground blending (docs/gpu_ground_shading.md, "Blended ground"). The classic mosaic gives every pixel a ground
 * group: a plain tile is its group throughout, a transition piece is its family or clear ground pixel by pixel,
 * as a share measured from the piece's own art. From that picture the cover map builds a fine field, FINE texels
 * a cell: each family's coverage smoothed over about a cell, so the half-cell steps of the painted pieces are
 * gone from it, then rescaled place by place so the ground above a half share has the area the painted ground has
 * there. Two families side by side are smoothed alike, so they meet in the same soft line as a family and clear
 * ground, and three or four share a corner. The terrain shader reads the field at a map position bent by smooth
 * noise fixed to the map, mixes in a share of the pixel's own painted ground (Detail_Mix: grass keeps its fronds),
 * pushes each partial share with blotchy noise that is round on the screen, and cross-fades the grounds over a
 * narrow band. A patch of a few cells keeps more of its painted picture the smaller it is, and a tuft all of it.
 * A pixel that is wholly its own classic ground keeps the classic art. A cell that is not open ground (slope,
 * cliff, shore, road) whose art is not a family's ground counts as clear ground, so a patch beside it draws back
 * from it; one whose art looks like a family does so for sand and rough ground when it is not theirs, and
 * under one that cannot be read the field carries on. A stock slope is drawn from the field too (CODE_SLOPE): one
 * that takes a family's ground on all edges but two at most stands in for that family and counts as all of it, any
 * other cannot be read, so the ground round it carries on over it. A painted family (the snow theatre's rock and grey ground)
 * keeps its cells' art, and another family beside it runs up to its painted ground. This header holds the
 * render-only bookkeeping that needs no engine types, so a test can run it. The map is never written.
 */
namespace LatBlend
{
	enum Group : uint8_t {
		NONE = 0,
		CLEAR,
		SAND,
		ROUGH,
		GREEN,
		CRYSTAL,
		MOLD,
		GROUP_COUNT
	};

	int const FAMILY_COUNT = GROUP_COUNT - SAND;

	int const ATLAS_LIMIT = 4096;

	// The field texel's fourth channel: the ground class of the tile the cell drew, the flags, then the group from bit 8.
	int const CODE_CLASS = 15;
	int const CODE_OPEN = 16;			// The cell drew an open ground diamond this frame (its art may be read).
	int const CODE_SLOPE = 32;			// The cell is a stock slope drawn as clear ground under the blend; the texel holds its light box instead.
	int const CODE_PIECE = 64;			// The cell's tile is a transition piece.
	int const CODE_PURE = 128;			// The cell and a 5x5 neighbourhood are pure single non-rough ground (no pieces or slopes).
	int const CODE_GROUP_SHIFT = 8;
	int const CODE_BASE_SHIFT = 11;		// Optional background group for non-clear transition sets (e.g. SandGreen: green under sand).
	int const CODE_GROUP_MASK = 7;

	/*
	 * The neighbours of an open cell that are stock slopes drawn under the blend (a bit each): across its edges, map
	 * offsets (0, -1), (1, 0), (0, 1), (-1, 0), then at its corners (-1, -1), (1, -1), (1, 1), (-1, 1). Toward them
	 * the cell's own painted picture gives way to the field, as the slope's ground has no painted picture.
	 */
	int const SLOPE_NEAR_DX[8] = { 0, 1, 0, -1, -1, 1, 1, -1 };
	int const SLOPE_NEAR_DY[8] = { -1, 0, 1, 0, -1, -1, 1, 1 };

	/*
	 * The field texel, 16 bits a channel: the atlas x and y of the cell's drawn diamond, the cell's share mask slot
	 * in the high byte of the third and its neighbours that are slopes drawn under the blend in the low byte
	 * (SLOPE_NEAR_*), and the code above. A cell that is not open holds only the group it stands in for
	 * (Pack_Closed; NONE: it cannot be read).
	 */
	inline void Pack(int atlas_x, int atlas_y, int ground_class, int group, bool piece, int slot, uint16_t out[4], int slopes_near = 0, bool pure = false, int base_group = CLEAR)
	{
		int const bg = (base_group > CLEAR && base_group < GROUP_COUNT) ? base_group : 0;
		out[0] = uint16_t(atlas_x);
		out[1] = uint16_t(atlas_y);
		out[2] = uint16_t(((slot & 255) << 8) | (slopes_near & 255));
		out[3] = uint16_t((ground_class & CODE_CLASS) | CODE_OPEN | (piece ? CODE_PIECE : 0) | ((pure && !piece) ? CODE_PURE : 0)
			| ((group & CODE_GROUP_MASK) << CODE_GROUP_SHIFT) | (bg << CODE_BASE_SHIFT));
	}

	/*
	 * A stock slope drawn under the blend: its own art is clear ground (or its generated slope group), and another
	 * family's plain tile drawn on it takes the light of its art, read from its light box (LatGen_Slope_Light).
	 */
	inline void Pack_Slope(int box_x, int box_y, int box_top, int ground_class, uint16_t out[4], int group = CLEAR)
	{
		out[0] = uint16_t(box_x);
		out[1] = uint16_t(box_y);
		out[2] = uint16_t(std::clamp(-box_top, 0, 255));
		out[3] = uint16_t((ground_class & CODE_CLASS) | CODE_OPEN | CODE_SLOPE | ((group & CODE_GROUP_MASK) << CODE_GROUP_SHIFT));
	}

	inline void Pack_Closed(int stand_in, uint16_t out[4])
	{
		out[0] = out[1] = out[2] = 0;
		out[3] = uint16_t((stand_in & CODE_GROUP_MASK) << CODE_GROUP_SHIFT);
	}

	inline void Unpack(uint16_t const in[4], int & atlas_x, int & atlas_y, int & ground_class, int & group, bool & open, bool & piece, int & slot)
	{
		atlas_x = in[0];
		atlas_y = in[1];
		slot = in[2] >> 8;
		ground_class = in[3] & CODE_CLASS;
		open = (in[3] & CODE_OPEN) != 0;
		piece = (in[3] & CODE_PIECE) != 0;
		group = (in[3] >> CODE_GROUP_SHIFT) & CODE_GROUP_MASK;
	}

	int const TILE_W = 48;
	int const TILE_H = 24;

	/// Half the width of row y of a tile's diamond (rows 0 to 22 hold art, 4 to 48 to 4 pixels; row 23 is empty).
	inline int Half_Span(int y)
	{
		if (y < 0 || y > 22) {
			return 0;
		}
		return y < 12 ? 2 * (y + 1) : 2 * (23 - y);
	}

	inline bool In_Diamond(int x, int y)
	{
		int const hs = Half_Span(y);
		return x >= TILE_W / 2 - hs && x < TILE_W / 2 + hs;
	}

	/*
	 * The noise: a repeating NOISE_N x NOISE_N field of two values a texel, two bytes (128: none), NOISE_FINE texels
	 * to a wave. It is the curl of a smooth random potential, so as a shift it turns ground about without squeezing
	 * or spreading it. The shader reads it bilinearly.
	 */
	int const NOISE_N = 256;
	int const NOISE_FINE = 8;
	int const NOISE_WAVES = NOISE_N / NOISE_FINE;
	float const NOISE_SCALE = 2.2f;		// Brings the potential's steepest slopes to a shift of about one.

	inline void Noise_Fill(uint8_t * out)
	{
		std::vector<float> lattice(size_t(NOISE_WAVES) * size_t(NOISE_WAVES));
		uint32_t state = 0x9E3779B9u;
		for (float & v : lattice) {
			state = state * 1664525u + 1013904223u;
			v = float(state >> 8) / 16777216.0f;
		}
		std::vector<float> potential(size_t(NOISE_N) * size_t(NOISE_N));
		auto ease = [](float f) { return f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f); };
		for (int y = 0; y < NOISE_N; ++y) {
			for (int x = 0; x < NOISE_N; ++x) {
				int const x0 = x / NOISE_FINE;
				int const y0 = y / NOISE_FINE;
				int const x1 = (x0 + 1) % NOISE_WAVES;
				int const y1 = (y0 + 1) % NOISE_WAVES;
				float const ex = ease(float(x % NOISE_FINE) / float(NOISE_FINE));
				float const ey = ease(float(y % NOISE_FINE) / float(NOISE_FINE));
				float const top = lattice[size_t(x0 + y0 * NOISE_WAVES)] + (lattice[size_t(x1 + y0 * NOISE_WAVES)] - lattice[size_t(x0 + y0 * NOISE_WAVES)]) * ex;
				float const bottom = lattice[size_t(x0 + y1 * NOISE_WAVES)] + (lattice[size_t(x1 + y1 * NOISE_WAVES)] - lattice[size_t(x0 + y1 * NOISE_WAVES)]) * ex;
				potential[size_t(x + y * NOISE_N)] = top + (bottom - top) * ey;
			}
		}
		auto at = [&](int x, int y) { return potential[size_t((x + NOISE_N) % NOISE_N) + size_t((y + NOISE_N) % NOISE_N) * size_t(NOISE_N)]; };
		for (int y = 0; y < NOISE_N; ++y) {
			for (int x = 0; x < NOISE_N; ++x) {
				float const sx = (at(x, y + 1) - at(x, y - 1)) * NOISE_SCALE;
				float const sy = (at(x - 1, y) - at(x + 1, y)) * NOISE_SCALE;
				out[(x + y * NOISE_N) * 2 + 0] = uint8_t(std::clamp(128.0f + sx * 127.0f, 1.0f, 255.0f));
				out[(x + y * NOISE_N) * 2 + 1] = uint8_t(std::clamp(128.0f + sy * 127.0f, 1.0f, 255.0f));
			}
		}
	}

	/// One octave of the noise at q (waves), two values -1 to 1 (fs_gputerrain.sc, Lat_Octave).
	inline void Noise_Octave(uint8_t const * field, float qx, float qy, float out[2])
	{
		float const tx = qx * float(NOISE_FINE) - 0.5f;
		float const ty = qy * float(NOISE_FINE) - 0.5f;
		float const fx = std::floor(tx);
		float const fy = std::floor(ty);
		float const ex = tx - fx;
		float const ey = ty - fy;
		int const x0 = int(fx) & (NOISE_N - 1);
		int const y0 = int(fy) & (NOISE_N - 1);
		int const x1 = (x0 + 1) & (NOISE_N - 1);
		int const y1 = (y0 + 1) & (NOISE_N - 1);
		for (int c = 0; c < 2; ++c) {
			auto at = [&](int x, int y) { return float(field[(size_t(x) + size_t(y) * size_t(NOISE_N)) * 2u + size_t(c)]); };
			float const top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * ex;
			float const bottom = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * ex;
			out[c] = (top + (bottom - top) * ey - 128.0f) / 127.0f;
		}
	}

	/*
	 * An octave of the noise that is round on the screen: one cell along map x is (+24, +12) pixels, along map y
	 * (-24, +12), so the octave is read at the pixel position of the map place over `wave` pixels a wave.
	 */
	inline void Screen_Octave(uint8_t const * field, float qx, float qy, float wave, float ox, float oy, float out[2])
	{
		Noise_Octave(field, (qx - qy) * 24.0f / wave + ox, (qx + qy) * 12.0f / wave + oy, out);
	}

	// What shapes the bend and the fade (GpuGroundLook BLEND_*).
	struct Look
	{
		float Waves;		// Waves per cell of the bend's first octave.
		float Shift[2];		// Cells.
		float Step;			// Wave number ratio between the bend's octaves.
		float Band;			// Share difference over which two grounds cross-fade.
		float Noise;		// How far the blotch noise pushes a half share.
		float NoiseWave;	// Pixels a wave of the blotch noise.
		float NoiseEdge;	// How fast the push grows as a share leaves none or all.
	};

	float const NOISE_SECOND = 0.5f;		// The blotch noise's second octave, and its wave number ratio.
	float const NOISE_SECOND_STEP = 2.1f;

	/// The bend of the map position (qx, qy), in cells.
	inline void Bend(uint8_t const * lattice, Look const & look, float qx, float qy, float out[2])
	{
		static float const ox[2] = { 3.1f, 5.3f };
		static float const oy[2] = { 7.7f, 1.1f };
		out[0] = out[1] = 0.0f;
		float wave = look.Waves;
		for (int k = 0; k < 2; ++k) {
			float n[2];
			Noise_Octave(lattice, qx * wave + ox[k], qy * wave + oy[k], n);
			out[0] += n[0] * look.Shift[k];
			out[1] += n[1] * look.Shift[k];
			wave *= look.Step;
		}
	}

	/// The place in its cell (0 .. 1 on both map axes) of the centre of pixel (x, y) of a diamond.
	inline void Pixel_Place(int x, int y, float & u, float & v)
	{
		float const px = float(x) + 0.5f - 24.0f;
		float const py = float(y) + 1.0f;
		u = 0.5f * (py / 12.0f + px / 24.0f);
		v = 0.5f * (py / 12.0f - px / 24.0f);
	}

	/*
	 * The pixel (tx, ty) of a cell's diamond that holds the place (u, v) of the cell, 0 .. 1 on both map axes. One
	 * cell along map x is (+24, +12) pixels, along map y (-24, +12); the diamonds as drawn sit half a row above
	 * the geometric diamond (the vertex shader gives a pixel the same map position).
	 */
	inline void Mask_Texel(float u, float v, int & tx, int & ty)
	{
		ty = std::clamp(int(std::floor((u + v) * 12.0f - 0.5f)), 0, TILE_H - 2);
		int const hs = Half_Span(ty);
		tx = std::clamp(int(std::floor((u - v) * 24.0f + 24.0f)), TILE_W / 2 - hs, TILE_W / 2 + hs - 1);
	}

	// The share masks: MASK_SLOTS_X x MASK_SLOTS_Y slots of one diamond each, one byte a pixel. Slot 0 is all family ground.
	int const MASK_SLOTS_X = 16;
	int const MASK_SLOTS_Y = 16;
	int const MASK_SLOTS = MASK_SLOTS_X * MASK_SLOTS_Y;
	int const MASK_W = MASK_SLOTS_X * TILE_W;
	int const MASK_H = MASK_SLOTS_Y * TILE_H;

	inline size_t Mask_Index(int slot, int tx, int ty)
	{
		return size_t((slot % MASK_SLOTS_X) * TILE_W + tx) + size_t((slot / MASK_SLOTS_X) * TILE_H + ty) * size_t(MASK_W);
	}

	/// Adds the palette indices of one diamond (TILE_W x TILE_H, row major) to a histogram of 256 counts.
	inline void Histogram_Add(uint8_t const * indices, uint32_t * counts)
	{
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				if (In_Diamond(x, y)) {
					counts[indices[x + y * TILE_W]]++;
				}
			}
		}
	}

	float const SCORE_LIMIT = 3.0f;
	float const SCORE_SOFT = 1.5f;			// A mean score of +/- this is full family or full clear ground.
	float const SCORE_SEEN = 2.0e-4f;		// Share of a group's plain pixels below which a colour counts as not seen in it.
	int const SCORE_RADIUS_Y = 2;
	int const SCORE_RADIUS_X = 4;

	/// The mean colour (r, g, b, 0 to 255) of a histogram's pixels; rgb holds 256 palette entries of three bytes.
	inline void Histogram_Mean(uint32_t const * counts, uint8_t const * rgb, float out[3])
	{
		double total = 0.0;
		double sum[3] = { 0.0, 0.0, 0.0 };
		for (int i = 0; i < 256; ++i) {
			total += double(counts[i]);
			for (int c = 0; c < 3; ++c) {
				sum[c] += double(counts[i]) * double(rgb[i * 3 + c]);
			}
		}
		for (int c = 0; c < 3; ++c) {
			out[c] = total > 0.0 ? float(sum[c] / total) : 0.0f;
		}
	}

	/*
	 * How much each palette index speaks for the family's ground (positive) or clear ground (negative), from
	 * the art alone: the log of how much more often the family's plain tiles use it than the clear tiles do. A
	 * colour neither uses (the painted in-between colours of a soft piece) is placed by where it lies between
	 * the two grounds' mean colours instead.
	 */
	inline void Piece_Scores(uint32_t const * family_counts, uint32_t const * clear_counts, uint8_t const * rgb, float * out_256)
	{
		double family_total = 0.0;
		double clear_total = 0.0;
		for (int i = 0; i < 256; ++i) {
			family_total += double(family_counts[i]);
			clear_total += double(clear_counts[i]);
		}
		float mf[3];
		float mc[3];
		Histogram_Mean(family_counts, rgb, mf);
		Histogram_Mean(clear_counts, rgb, mc);
		float const axis[3] = { mf[0] - mc[0], mf[1] - mc[1], mf[2] - mc[2] };
		float const len2 = std::max(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2], 1.0e-6f);
		for (int i = 0; i < 256; ++i) {
			double const f = family_total > 0.0 ? double(family_counts[i]) / family_total : 0.0;
			double const c = clear_total > 0.0 ? double(clear_counts[i]) / clear_total : 0.0;
			float v;
			if (f + c > double(SCORE_SEEN)) {
				v = float(std::log((f + 1e-3) / (c + 1e-3)));
			} else {
				float t = 0.0f;
				for (int k = 0; k < 3; ++k) {
					t += (float(rgb[i * 3 + k]) - mc[k]) * axis[k];
				}
				v = (t / len2 - 0.5f) * 2.0f * SCORE_LIMIT;
			}
			out_256[i] = std::clamp(v, -SCORE_LIMIT, SCORE_LIMIT);
		}
	}

	/*
	 * The family's share of each pixel of a piece's diamond, 0 to 255 (TILE_W x TILE_H, row major; 0 outside the
	 * diamond): the scores averaged over the diamond pixels round the pixel. 128 and above reads as family ground.
	 * Returns the mean share over the diamond.
	 */
	inline int Piece_Shares(uint8_t const * indices, float const * scores, uint8_t * out_shares)
	{
		int total = 0;
		int pixels = 0;
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				out_shares[x + y * TILE_W] = 0;
				if (!In_Diamond(x, y)) {
					continue;
				}
				float s = 0.0f;
				int n = 0;
				for (int dy = -SCORE_RADIUS_Y; dy <= SCORE_RADIUS_Y; ++dy) {
					for (int dx = -SCORE_RADIUS_X; dx <= SCORE_RADIUS_X; ++dx) {
						int const nx = x + dx;
						int const ny = y + dy;
						if (nx >= 0 && ny >= 0 && nx < TILE_W && ny < TILE_H && In_Diamond(nx, ny)) {
							s += scores[indices[nx + ny * TILE_W]];
							++n;
						}
					}
				}
				float const share = std::clamp(0.5f + (s / float(n)) / (2.0f * SCORE_SOFT), 0.0f, 1.0f);
				uint8_t const b = uint8_t(share * 255.0f + 0.5f);
				out_shares[x + y * TILE_W] = b;
				total += b;
				++pixels;
			}
		}
		return pixels > 0 ? (total + pixels / 2) / pixels : 0;
	}

	/// The mean share, 0 to 1, of a diamond's pixels that speak for the family (no smoothing): how close any tile's art is to that ground.
	inline float Tile_Share(uint8_t const * indices, float const * scores)
	{
		float total = 0.0f;
		int pixels = 0;
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				if (In_Diamond(x, y)) {
					total += std::clamp(0.5f + scores[indices[x + y * TILE_W]] / (2.0f * SCORE_SOFT), 0.0f, 1.0f);
					++pixels;
				}
			}
		}
		return pixels > 0 ? total / float(pixels) : 0.0f;
	}

	// A cell that is not open stands in for clear ground when no family holds this much of its art. One that looks like a family cannot be read: its family must not spread into the clear ground beside it, and clear ground must not cut into that family there.
	float const STAND_IN_SHARE = 0.5f;

	// The fine field: FINE texels a cell along each map axis.
	int const FINE = 2;
	int const FINE_SUBS = FINE * FINE;

	/// The mean share, 0 to 255, of each of the FINE x FINE quarters of a piece's diamond (index: map x part + FINE * map y part).
	inline void Piece_Subs(uint8_t const * shares, uint8_t out[FINE_SUBS])
	{
		int sum[FINE_SUBS] = {};
		int count[FINE_SUBS] = {};
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				if (!In_Diamond(x, y)) {
					continue;
				}
				float u = 0.0f;
				float v = 0.0f;
				Pixel_Place(x, y, u, v);
				int const i = std::clamp(int(u * float(FINE)), 0, FINE - 1) + FINE * std::clamp(int(v * float(FINE)), 0, FINE - 1);
				sum[i] += shares[x + y * TILE_W];
				++count[i];
			}
		}
		for (int i = 0; i < FINE_SUBS; ++i) {
			out[i] = uint8_t(count[i] > 0 ? (sum[i] + count[i] / 2) / count[i] : 0);
		}
	}

	/*
	 * The painted fringe of a family: how much darker or lighter its pieces are painted than an even mix of the
	 * two grounds, by the family's share of the pixel, in FRINGE_BINS steps. Add every piece, then Finish.
	 */
	int const FRINGE_BINS = 8;

	struct Fringe
	{
		double Sum[FRINGE_BINS] = {};
		double Count[FRINGE_BINS] = {};

		void Add(uint8_t const * indices, uint8_t const * shares, uint8_t const * rgb, float const family_mean[3], float const clear_mean[3])
		{
			for (int y = 0; y < TILE_H; ++y) {
				for (int x = 0; x < TILE_W; ++x) {
					if (!In_Diamond(x, y)) {
						continue;
					}
					float const share = float(shares[x + y * TILE_W]) / 255.0f;
					uint8_t const * const c = rgb + size_t(indices[x + y * TILE_W]) * 3u;
					float ref = 0.0f;
					for (int k = 0; k < 3; ++k) {
						ref += clear_mean[k] + (family_mean[k] - clear_mean[k]) * share;
					}
					int const bin = std::clamp(int(share * float(FRINGE_BINS)), 0, FRINGE_BINS - 1);
					Sum[bin] += double(float(c[0]) + float(c[1]) + float(c[2])) / double(std::max(ref, 1.0f));
					Count[bin] += 1.0;
				}
			}
		}

		/// The tone of each bin over the tone the pieces have far from the border (1: as an even mix).
		void Finish(float out[FRINGE_BINS]) const
		{
			float r[FRINGE_BINS];
			for (int i = 0; i < FRINGE_BINS; ++i) {
				r[i] = Count[i] > 0.0 ? float(Sum[i] / Count[i]) : 1.0f;
			}
			for (int i = 0; i < FRINGE_BINS; ++i) {
				float const base = r[0] + (r[FRINGE_BINS - 1] - r[0]) * float(i) / float(FRINGE_BINS - 1);
				out[i] = std::clamp(r[i] / std::max(base, 0.01f), 0.5f, 1.5f);
			}
		}
	};

	/*
	 * The fringe tone at a family's share of a pixel, drawn out by `strength`; 1 where the share is none or all.
	 * `blotch` (-1 to 1, noise fixed to the map) with `swing` makes the tone come and go along the border as painted
	 * blotches do: the strength is scaled by 1 + swing * blotch, held to 0 .. FRINGE_PEAK.
	 */
	float const FRINGE_PEAK = 2.5f;

	inline float Fringe_Tone(float const curve[FRINGE_BINS], float share, float strength, float blotch = 0.0f, float swing = 0.0f)
	{
		float const x = std::clamp(share * float(FRINGE_BINS) - 0.5f, 0.0f, float(FRINGE_BINS - 1));
		int const i0 = int(x);
		int const i1 = std::min(i0 + 1, FRINGE_BINS - 1);
		float const t = curve[i0] + (curve[i1] - curve[i0]) * (x - float(i0));
		float const k = std::clamp(1.0f + swing * blotch, 0.0f, FRINGE_PEAK);
		return 1.0f + strength * k * (t - 1.0f) * std::clamp(16.0f * share * (1.0f - share), 0.0f, 1.0f);
	}

	/*
	 * A texel of the wide or fine field, 8 bits a channel: sand, rough and green ground in r, g and b; a holds
	 * crystal ground above COVER_MID and mold ground below it, so one channel carries both and still filters
	 * linearly. Clear ground is what is left of 1. The shader decodes it the same way (fs_gputerrain.sc, Lat_Cover).
	 */
	int const COVER_MID = 128;
	int const COVER_SPAN = 127;

	inline void Cover_Encode(int group, int cover, uint8_t out[4])
	{
		out[0] = out[1] = out[2] = 0;
		out[3] = uint8_t(COVER_MID);
		switch (group) {
			case SAND: out[0] = uint8_t(cover); break;
			case ROUGH: out[1] = uint8_t(cover); break;
			case GREEN: out[2] = uint8_t(cover); break;
			case CRYSTAL: out[3] = uint8_t(COVER_MID + (cover * COVER_SPAN + 127) / 255); break;
			case MOLD: out[3] = uint8_t(COVER_MID - (cover * COVER_SPAN + 127) / 255); break;
			default: break;
		}
	}

	/// A texel holding several families at once, each 0 to 255 by family (index group - SAND); crystal and mold ground in one place cancel.
	inline void Cover_Encode_All(int const cover[FAMILY_COUNT], uint8_t out[4])
	{
		out[0] = uint8_t(cover[SAND - SAND]);
		out[1] = uint8_t(cover[ROUGH - SAND]);
		out[2] = uint8_t(cover[GREEN - SAND]);
		int const a = (cover[CRYSTAL - SAND] - cover[MOLD - SAND]) * COVER_SPAN;
		out[3] = uint8_t(COVER_MID + (a >= 0 ? (a + 127) / 255 : -((-a + 127) / 255)));
	}

	/// The coverage of every group at a (filtered) texel given as four values 0 to 1; out[NONE] is 0.
	inline void Cover_Decode(float const rgba[4], float out[GROUP_COUNT])
	{
		float const a = rgba[3] * 255.0f - float(COVER_MID);
		out[NONE] = 0.0f;
		out[SAND] = rgba[0];
		out[ROUGH] = rgba[1];
		out[GREEN] = rgba[2];
		out[CRYSTAL] = std::max(a, 0.0f) / float(COVER_SPAN);
		out[MOLD] = std::max(-a, 0.0f) / float(COVER_SPAN);
		out[CLEAR] = std::max(1.0f - out[SAND] - out[ROUGH] - out[GREEN] - out[CRYSTAL] - out[MOLD], 0.0f);
	}

	/*
	 * The share of each group in a pixel from its coverages: a group within its band of the highest takes part,
	 * linearly, so two grounds cross-fade about the line where they are equal and three or four share a corner.
	 * The band of a pair is the wider of the two groups' bands; clear_bias holds clear ground back (0: the fade is
	 * centred on the line). The shader does the same arithmetic.
	 */
	inline void Weights(float const cover[GROUP_COUNT], float const band[GROUP_COUNT], float clear_bias, float out[GROUP_COUNT])
	{
		float c[GROUP_COUNT];
		int top = CLEAR;
		for (int g = CLEAR; g < GROUP_COUNT; ++g) {
			c[g] = cover[g] - (g == CLEAR ? clear_bias : 0.0f);
			if (c[g] > c[top]) {
				top = g;
			}
		}
		float total = 0.0f;
		out[NONE] = 0.0f;
		for (int g = CLEAR; g < GROUP_COUNT; ++g) {
			float const b = std::max(std::max(band[g], band[top]), 1.0e-4f);
			out[g] = std::clamp((c[g] - c[top]) / b + 1.0f, 0.0f, 1.0f);
			total += out[g];
		}
		for (int g = CLEAR; g < GROUP_COUNT; ++g) {
			out[g] /= total;
		}
	}

	// The share of its own painted picture a family keeps in the redrawn outline, by group: grass, crystal and mold ground are painted with fronds and lobes; sand and rough ground with half-cell steps.
	float const DETAIL[GROUP_COUNT] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.45f, 0.45f };
	// Where the painted share and the smoothed coverage of such a family differ by DETAIL_FAR or more (a frond, a notch, a hole) the pixel is the painted picture alone; the mix begins at DETAIL_NEAR.
	float const DETAIL_NEAR = 0.35f;
	float const DETAIL_FAR = 0.65f;

	/// A family's coverage at a pixel from its smoothed coverage and the pixel's painted share of it.
	inline float Detail_Mix(int group, float smoothed, float painted)
	{
		if (DETAIL[group] <= 0.0f) {
			return smoothed;
		}
		float const t = std::clamp((std::fabs(painted - smoothed) - DETAIL_NEAR) / (DETAIL_FAR - DETAIL_NEAR), 0.0f, 1.0f);
		float const keep = DETAIL[group] + (1.0f - DETAIL[group]) * t * t * (3.0f - 2.0f * t);
		return smoothed + keep * (painted - smoothed);
	}

	// Family coverage, in cells, of the joined-up ground within PATCH_REACH cells, by group: at or under PATCH_NONE the patch is drawn as painted, at or over PATCH_FULL it is redrawn whole. Sand and rough ground have no painted shape to keep: a lone piece of either is a diamond with hard edges.
	float const PATCH_NONE[GROUP_COUNT] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 2.0f };
	float const PATCH_FULL[GROUP_COUNT] = { 0.0f, 0.0f, 0.0f, 0.0f, 1.5f, 4.0f, 4.0f };
	int const PATCH_REACH = 2;			// A tuft joined to a broad patch by a thin strip is still a tuft: only the ground close by counts.
	int const PATCH_SEARCH = (2 * PATCH_REACH + 1) * (2 * PATCH_REACH + 1);

	int const SMOOTH_KERNEL[5] = { 4, 31, 64, 31, 4 };	// The fine field's smoothing along each axis: a bell 0.42 cell wide (one standard deviation).
	int const STAND_IN_WEIGHT = 2;		// A stand-in cell counts double, so the border beside it lies inside the open cell, where it can be drawn.
	/*
	 * Ground that cannot be read (a stock slope, which the blend draws from the field; water; past the map). Its texels
	 * also take a broad bell (BROAD_KERNEL, two cells each way) of the readable cells round them, more of it the less of
	 * the narrow one they have (none from half of its weight up, which every open cell's texel has), so the ground beside a band of slopes a few cells wide carries on across it with no step
	 * along the texels. Below BLUR_TOTAL_MIN of weight in all (deep inside a wide slope) the coverage fades toward
	 * none. An open cell's own texels always weigh more (64 + 31 squared), so open ground is smoothed as before.
	 */
	int const BROAD_KERNEL[9] = { 1, 4, 10, 18, 22, 18, 10, 4, 1 };
	int const BROAD_REACH = 4;			// Texels each way.
	int const NEAR_FULL = 134 * 134;	// SMOOTH_KERNEL's whole weight.
	int const BLUR_TOTAL_MIN = 1500;
	int const BLUR_ROWS = 3;			// Cells each way a changed cell changes the smoothed coverage.
	int const LEVEL_LOW = 31;			// The local level (of 255) is held between these: a speck of coverage is not blown up, a pinhole not kept.
	int const LEVEL_HIGH = 224;
	int const LEVEL_SAMPLES = 4;		// Samples a cell along each axis when the local level is measured.
	int const FIELD_REACH = BLUR_ROWS + 4;	// A changed cell changes the fine field this many cells away at most.

	/*
	 * Painted families (CoverMap::Set_Painted). Beside another family the painted ground counts as that family's
	 * where that family's coverage is PAINTED_ZONE_FULL or more, and not at all at PAINTED_ZONE_NONE or less, so
	 * the other family runs up to the painted ground instead of leaving the clear strip both sets of pieces fade
	 * into. In a painted family's own cell the other family takes only the part of a pixel the painted family
	 * does not hold: none where its painted share is PAINTED_OWN_FULL or more, all at PAINTED_OWN_NONE or less.
	 */
	float const PAINTED_ZONE_NONE = 0.04f;
	float const PAINTED_ZONE_FULL = 0.30f;
	float const PAINTED_OWN_NONE = 0.20f;
	float const PAINTED_OWN_FULL = 0.65f;

	inline float Smooth_Step(float lo, float hi, float v)
	{
		float const t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	/*
	 * The ground under a tile of the shore where the ground is HD: sand or stones when the nearest of them lies no more than BEACH_LEAD cells
	 * further from the place than any other ground. So a beach meets its water, and ends along the shore instead of at the edge of a tile.
	 */
	int const BEACH_REACH = 3;			// Rings of cells looked at.
	float const BEACH_LEAD = 1.0f;

	class BeachSearch
	{
	public:
		/// Takes in the ground of the cell dx, dy away; NONE says nothing.
		void See(int group, int dx, int dy)
		{
			if (group > NONE && group < GROUP_COUNT) {
				Nearest[group] = std::min(Nearest[group], std::sqrt(float(dx * dx + dy * dy)));
			}
		}

		/// Nothing in this ring of cells or beyond it changes the answer any more.
		bool Is_Settled(int ring) const
		{
			return Beach() < FAR_OFF || Other() + BEACH_LEAD < float(ring);
		}

		/// SAND or ROUGH where a beach runs on, else NONE.
		int Ground(void) const
		{
			if (Beach() >= FAR_OFF || Beach() > Other() + BEACH_LEAD) {
				return NONE;
			}
			return Nearest[SAND] <= Nearest[ROUGH] ? SAND : ROUGH;
		}

	private:
		static constexpr float FAR_OFF = 1000.0f;

		float Beach(void) const { return std::min(Nearest[SAND], Nearest[ROUGH]); }
		float Other(void) const { return std::min({ Nearest[CLEAR], Nearest[GREEN], Nearest[CRYSTAL], Nearest[MOLD] }); }

		float Nearest[GROUP_COUNT] = { FAR_OFF, FAR_OFF, FAR_OFF, FAR_OFF, FAR_OFF, FAR_OFF, FAR_OFF };
	};

	/*
	 * The ground of a square map: each cell's group, whether its tile is a transition piece, its share mask slot
	 * and the group a cell that is not open stands in for; from those, the fields the shader reads, in one image
	 * 2 * Dimension() wide and 3 * Dimension() high. Rows 0 to 2 * Dimension() - 1 are the fine field (FINE texels
	 * a cell, Cover_Encode_All): each family's smoothed, levelled coverage. Below it lie two squares, one texel a
	 * cell: the mean coverage of the open cells round the cell, then (b) how much of the redrawn border a patch
	 * takes there, 0 to 255, the rest being its painted art. Cells off the grid count as not open.
	 */
	class CoverMap
	{
	public:
		void Reset(int size)
		{
			Size = size;
			size_t const cells = size_t(size) * size_t(size);
			Groups.assign(cells, 0);
			BaseGroups.assign(cells, CLEAR);
			Pieces.assign(cells, 0);
			Slots.assign(cells, 0);
			StandIns.assign(cells, 0);
			Looks.assign(cells, 0);
			Covers.assign(cells, 0);
			Means.assign(cells * 4u, 0);
			Blur.assign(cells * size_t(FINE_SUBS) * size_t(FAMILY_COUNT), 0);
			Levels.assign(cells * size_t(FAMILY_COUNT), uint8_t(0));
			Smooth.assign(cells * size_t(FAMILY_COUNT), uint8_t(128));
			Image.assign(cells * 2u * 3u * 4u, 0);
			Pures.assign(cells, 0);
			SlotSubs.assign(size_t(MASK_SLOTS) * size_t(FINE_SUBS), uint8_t(255));
			for (size_t i = 3; i < Means.size(); i += 4) {
				Means[i] = uint8_t(COVER_MID);
			}
			for (size_t i = 3; i < Image.size(); i += 4) {
				Image[i] = uint8_t(COVER_MID);
			}
			for (int y = 0; y < size; ++y) {
				for (int x = 0; x < size; ++x) {
					Wide_At(x + size, y)[2] = 255;
				}
			}
		}

		int Dimension(void) const { return Size; }
		int Image_Width(void) const { return Size * 2; }
		int Image_Height(void) const { return Size * 3; }
		uint8_t const * Image_Data(void) const { return Image.data(); }
		uint8_t const * Image_Row(int row) const { return &Image[size_t(row) * size_t(Size) * 8u]; }
		// The fine field's texel (fx, fy), each up to FINE * Dimension().
		uint8_t const * Fine_At(int fx, int fy) const { return &Image[(size_t(fx) + size_t(fy) * size_t(Size) * 2u) * 4u]; }
		// The wide field's texel (x, y); x from Dimension() on is the second square.
		uint8_t * Wide_At(int x, int y) { return &Image[(size_t(x) + size_t(y + Size * FINE) * size_t(Size) * 2u) * 4u]; }
		uint8_t const * Wide_At(int x, int y) const { return &Image[(size_t(x) + size_t(y + Size * FINE) * size_t(Size) * 2u) * 4u]; }

		int Group(int x, int y) const { return Inside(x, y) ? Groups[Index(x, y)] : 0; }
		int Base_Group(int x, int y) const { return Inside(x, y) ? BaseGroups[Index(x, y)] : int(CLEAR); }
		bool Open(int x, int y) const { return Group(x, y) != NONE; }
		bool Piece(int x, int y) const { return Inside(x, y) && Pieces[Index(x, y)] != 0; }
		int Slot(int x, int y) const { return Inside(x, y) ? Slots[Index(x, y)] : 0; }
		int Stand_In(int x, int y) const { return Inside(x, y) ? StandIns[Index(x, y)] : 0; }

		/*
		 * Names the painted families (a bit each, 1 << group): their pieces are wide soft fades, so their cells keep
		 * their art, and another family beside them runs up to their painted ground (Shares_At). Set it before the cells.
		 */
		void Set_Painted(unsigned groups) { PaintedGroups = groups; }
		unsigned Painted(void) const { return PaintedGroups; }
		bool Is_Painted(int group) const { return (PaintedGroups >> group & 1u) != 0; }

		/// Do cells that stand in for a family count as ground of it for the open cells round them (the beaches of HD ground)? Set it before the cells.
		void Set_Beaches(bool on) { IsBeaches = on; }
		bool Pure(int x, int y) const { return Inside(x, y) && Pures[Index(x, y)] != 0; }

		/// Records the mean share of each quarter of the piece in a mask slot (Piece_Subs). Set a slot before the cells that use it are finished.
		void Set_Slot_Subs(int slot, uint8_t const subs[FINE_SUBS])
		{
			if (slot > 0 && slot < MASK_SLOTS && !SlotSubs.empty()) {
				std::copy(subs, subs + FINE_SUBS, SlotSubs.begin() + ptrdiff_t(slot) * FINE_SUBS);
			}
		}

		/*
		 * Sets a cell: its group (NONE: not open), whether it is a piece and, for a piece, its share mask slot and
		 * the family's mean share of it, 0 to 255 (Piece_Shares); for a cell that is not open, the group it stands
		 * in for (NONE: it cannot be read) and, when that is NONE, the families its art looks like (a bit each,
		 * 1 << group): it cannot be read for those, and is ground without it for any other family that keeps no
		 * share of its painted outline (DETAIL). Returns true when anything changed.
		 */
		bool Set_Cell(int x, int y, int group, bool piece, int slot, int cover, int stand_in = NONE, unsigned looks = 0, int base_group = CLEAR)
		{
			if (!Inside(x, y)) {
				return false;
			}
			size_t const at = Index(x, y);
			int const bg = (group != NONE && piece && base_group > CLEAR && base_group < GROUP_COUNT && base_group != group) ? base_group : int(CLEAR);
			uint8_t px[4] = { 0, 0, 0, uint8_t(COVER_MID) };
			if (group != NONE) {
				if (bg > CLEAR) {
					int all_covers[FAMILY_COUNT] = {};
					if (group > CLEAR) {
						all_covers[group - SAND] = cover;
					}
					all_covers[bg - SAND] = 255 - cover;
					Cover_Encode_All(all_covers, px);
				} else {
					Cover_Encode(group, piece ? cover : 255, px);
				}
			}
			uint8_t const s = uint8_t(piece ? slot : 0);
			uint8_t const v = uint8_t(group == NONE ? stand_in : int(NONE));
			uint8_t const c = uint8_t(group > CLEAR ? (piece ? cover : 255) : 0);
			uint8_t const l = uint8_t(group == NONE && v == NONE ? looks : 0u);
			bool changed = Groups[at] != uint8_t(group) || BaseGroups[at] != uint8_t(bg) || Pieces[at] != uint8_t(piece ? 1 : 0) || Slots[at] != s || StandIns[at] != v || Covers[at] != c || Looks[at] != l;
			Looks[at] = l;
			Groups[at] = uint8_t(group);
			BaseGroups[at] = uint8_t(bg);
			Pieces[at] = piece ? 1 : 0;
			Slots[at] = s;
			StandIns[at] = v;
			Covers[at] = c;
			for (int k = 0; k < 4; ++k) {
				changed = changed || Means[at * 4u + size_t(k)] != px[k];
				Means[at * 4u + size_t(k)] = px[k];
			}
			return changed;
		}

		/// Rebuilds the fields after cells in rows y0 to y1 changed; first and last receive the cell rows that may have changed.
		void Finish_Rows(int y0, int y1, int & first, int & last)
		{
			first = std::max(y0 - FIELD_REACH, 0);
			last = std::min(y1 + FIELD_REACH, Size - 1);
			for (int y = std::max(y0 - BLUR_ROWS, 0); y <= std::min(y1 + BLUR_ROWS, Size - 1); ++y) {
				for (int x = 0; x < Size; ++x) {
					Blur_Cell(x, y);
				}
			}
			for (int y = std::max(y0 - BLUR_ROWS - 2, 0); y <= std::min(y1 + BLUR_ROWS + 2, Size - 1); ++y) {
				for (int x = 0; x < Size; ++x) {
					Level_Cell(x, y);
				}
			}
			for (int y = std::max(y0 - BLUR_ROWS - 3, 0); y <= std::min(y1 + BLUR_ROWS + 3, Size - 1); ++y) {
				for (int x = 0; x < Size; ++x) {
					Smooth_Level(x, y);
				}
			}
			for (int y = first; y <= last; ++y) {
				for (int x = 0; x < Size; ++x) {
					Fine_Cell(x, y);
					Smooth_Cell(x, y);
					Wide_At(x + Size, y)[2] = uint8_t(Patch_Scale(x, y) * 255.0f + 0.5f);
					Pures[Index(x, y)] = Compute_Pure(x, y) ? 1 : 0;
				}
			}
		}

		/// The coverage of every group round a map position, as the shader's bilinear read of the wide field gives it.
		void Cover_At(float px, float py, float out[GROUP_COUNT]) const
		{
			float rgba[4];
			Wide_Read(0, px, py, rgba);
			Cover_Decode(rgba, out);
		}

		/// The smoothed, levelled coverage of every group at a map position, as the shader's bilinear read of the fine field gives it.
		void Fine_At_Place(float px, float py, float out[GROUP_COUNT]) const
		{
			int const n = Size * FINE;
			float const tx = std::clamp(px * float(FINE), 0.5f, float(n) - 0.5f) - 0.5f;
			float const ty = std::clamp(py * float(FINE), 0.5f, float(n) - 0.5f) - 0.5f;
			int const x0 = std::min(int(tx), n - 1);
			int const y0 = std::min(int(ty), n - 1);
			int const x1 = std::min(x0 + 1, n - 1);
			int const y1 = std::min(y0 + 1, n - 1);
			float const fx = tx - float(x0);
			float const fy = ty - float(y0);
			float rgba[4];
			for (int c = 0; c < 4; ++c) {
				float const top = float(Fine_At(x0, y0)[c]) + (float(Fine_At(x1, y0)[c]) - float(Fine_At(x0, y0)[c])) * fx;
				float const bottom = float(Fine_At(x0, y1)[c]) + (float(Fine_At(x1, y1)[c]) - float(Fine_At(x0, y1)[c])) * fx;
				rgba[c] = (top + (bottom - top) * fy) / 255.0f;
			}
			Cover_Decode(rgba, out);
		}

		/// The share of the redrawn border a patch takes at a map position, 0 to 1: none for a tuft, which keeps its painted art.
		float Patch_At(float px, float py) const
		{
			float rgba[4];
			Wide_Read(Size, px, py, rgba);
			return rgba[2];
		}

	private:
		bool Inside(int x, int y) const { return x >= 0 && y >= 0 && x < Size && y < Size; }
		size_t Index(int x, int y) const { return size_t(x) + size_t(y) * size_t(Size); }
		uint8_t * Fine_Texel(int fx, int fy) { return &Image[(size_t(fx) + size_t(fy) * size_t(Size) * 2u) * 4u]; }
		uint8_t * Blur_Texel(int fx, int fy) { return &Blur[(size_t(fx) + size_t(fy) * size_t(Size) * size_t(FINE)) * size_t(FAMILY_COUNT)]; }
		uint8_t const * Blur_Texel(int fx, int fy) const { return &Blur[(size_t(fx) + size_t(fy) * size_t(Size) * size_t(FINE)) * size_t(FAMILY_COUNT)]; }

		void Wide_Read(int square, float px, float py, float rgba[4]) const
		{
			float const tx = std::clamp(px, 0.5f, float(Size) - 0.5f) - 0.5f;
			float const ty = std::clamp(py, 0.5f, float(Size) - 0.5f) - 0.5f;
			int const x0 = std::min(int(tx), Size - 1);
			int const y0 = std::min(int(ty), Size - 1);
			int const x1 = std::min(x0 + 1, Size - 1);
			int const y1 = std::min(y0 + 1, Size - 1);
			float const fx = tx - float(x0);
			float const fy = ty - float(y0);
			for (int c = 0; c < 4; ++c) {
				float const top = float(Wide_At(square + x0, y0)[c]) + (float(Wide_At(square + x1, y0)[c]) - float(Wide_At(square + x0, y0)[c])) * fx;
				float const bottom = float(Wide_At(square + x0, y1)[c]) + (float(Wide_At(square + x1, y1)[c]) - float(Wide_At(square + x0, y1)[c])) * fx;
				rgba[c] = (top + (bottom - top) * fy) / 255.0f;
			}
		}

		// How much a cell counts in the fine field: an open cell once, a stand-in for clear ground more, one that cannot be read not at all.
		int Weight(int x, int y) const
		{
			if (!Inside(x, y)) {
				return 0;
			}
			size_t const at = Index(x, y);
			return Groups[at] != NONE ? 1 : (StandIns[at] != NONE ? STAND_IN_WEIGHT : 0);
		}

		// Does a cell that stands in for the family lie beside this quarter of a piece on a beach? The family's ground runs on there, so the piece does not fade out.
		bool Runs_On(int x, int y, int quarter_x, int quarter_y, int group) const
		{
			if (!IsBeaches) {
				return false;
			}
			int const dx = quarter_x != 0 ? 1 : -1;
			int const dy = quarter_y != 0 ? 1 : -1;
			return Stand_In(x + dx, y) == group || Stand_In(x, y + dy) == group || Stand_In(x + dx, y + dy) == group;
		}

		// The painted coverage, 0 to 255, of a family in the fine texel (fx, fy).
		int Raw(int fx, int fy, int group) const
		{
			int const x = fx / FINE;
			int const y = fy / FINE;
			if (!Inside(x, y)) {
				return 0;
			}
			size_t const at = Index(x, y);
			int const share = Pieces[at] != 0 ? SlotSubs[size_t(Slots[at]) * size_t(FINE_SUBS) + size_t(fx % FINE) + size_t(fy % FINE) * size_t(FINE)] : 255;
			if (Groups[at] == uint8_t(group)) {
				return (share < 255 && Runs_On(x, y, fx % FINE, fy % FINE, group)) ? 255 : share;
			}
			if (Pieces[at] != 0 && BaseGroups[at] == uint8_t(group)) {
				return 255 - share;
			}
			return 0;
		}

		bool Family_Near(int x, int y, int reach) const
		{
			for (int dy = -reach; dy <= reach; ++dy) {
				for (int dx = -reach; dx <= reach; ++dx) {
					if (Group(x + dx, y + dy) > CLEAR || Base_Group(x + dx, y + dy) > CLEAR || (IsBeaches && Stand_In(x + dx, y + dy) > CLEAR)) {
						return true;
					}
				}
			}
			return false;
		}

		// Each family's painted coverage smoothed over the cells that can be read, for the texels of one cell.
		void Blur_Cell(int x, int y)
		{
			// A cell that is not counted at all cannot be read for some family at least (for every one, or the ones it looks like).
			bool const unread = Weight(x, y) == 0;
			unsigned const own_looks = Inside(x, y) ? Looks[Index(x, y)] : 0u;
			bool const any = Family_Near(x, y, unread ? BLUR_ROWS : 1);
			for (int sy = 0; sy < FINE; ++sy) {
				for (int sx = 0; sx < FINE; ++sx) {
					int const fx = x * FINE + sx;
					int const fy = y * FINE + sy;
					uint8_t * const out = Blur_Texel(fx, fy);
					std::fill(out, out + FAMILY_COUNT, uint8_t(0));
					if (!any) {
						continue;
					}
					int total = 0;
					int sum[FAMILY_COUNT] = {};
					// A cell that looks like a family counts, as a stand-in does, for the families it does not look like.
					int looked = 0;
					int looked_as[FAMILY_COUNT] = {};
					for (int dy = -2; dy <= 2; ++dy) {
						for (int dx = -2; dx <= 2; ++dx) {
							int const tx = fx + dx;
							int const ty = fy + dy;
							if (tx < 0 || ty < 0) {
								continue;
							}
							int const k = SMOOTH_KERNEL[dx + 2] * SMOOTH_KERNEL[dy + 2];
							unsigned const looks = Inside(tx / FINE, ty / FINE) ? Looks[Index(tx / FINE, ty / FINE)] : 0u;
							if (looks != 0u) {
								looked += STAND_IN_WEIGHT * k;
								for (int f = 0; f < FAMILY_COUNT; ++f) {
									looked_as[f] += (looks >> (f + SAND) & 1u) != 0 ? STAND_IN_WEIGHT * k : 0;
								}
								continue;
							}
							int const w = Weight(tx / FINE, ty / FINE) * k;
							if (w == 0) {
								continue;
							}
							total += w;
							// A cell that is not open but stands in for a family (a slope laid with that ground) counts as all of it.
							int g = Group(tx / FINE, ty / FINE);
							int const raw = (g != NONE) ? (g > CLEAR ? Raw(tx, ty, g) : 0) : 255;
							int const bg = (g != NONE && Piece(tx / FINE, ty / FINE)) ? Base_Group(tx / FINE, ty / FINE) : int(CLEAR);
							if (g == NONE) {
								g = Stand_In(tx / FINE, ty / FINE);
							}
							if (g > CLEAR) {
								sum[g - SAND] += w * raw;
							}
							if (bg > CLEAR && bg != g) {
								sum[bg - SAND] += w * (255 - raw);
							}
						}
					}
					// The broad bell, where the texel cannot be read and the narrow one finds little.
					float broad = 0.0f;
					float broad_total = 0.0f;
					float broad_sum[FAMILY_COUNT] = {};
					if (unread && total < NEAR_FULL / 2) {
						float const lack = 1.0f - float(total) / float(NEAR_FULL / 2);
						broad = lack * lack * float(NEAR_FULL) / 7744.0f;		// 7744: BROAD_KERNEL's whole weight.
						for (int dy = -BROAD_REACH; dy <= BROAD_REACH; ++dy) {
							for (int dx = -BROAD_REACH; dx <= BROAD_REACH; ++dx) {
								int const tx = fx + dx;
								int const ty = fy + dy;
								if (tx < 0 || ty < 0 || !Inside(tx / FINE, ty / FINE) || Looks[Index(tx / FINE, ty / FINE)] != 0u) {
									continue;
								}
								float const w = float(Weight(tx / FINE, ty / FINE) * BROAD_KERNEL[dx + BROAD_REACH] * BROAD_KERNEL[dy + BROAD_REACH]);
								if (w == 0.0f) {
									continue;
								}
								broad_total += w;
								int g = Group(tx / FINE, ty / FINE);
								int const raw = (g != NONE) ? (g > CLEAR ? Raw(tx, ty, g) : 0) : 255;
								int const bg = (g != NONE && Piece(tx / FINE, ty / FINE)) ? Base_Group(tx / FINE, ty / FINE) : int(CLEAR);
								if (g == NONE) {
									g = Stand_In(tx / FINE, ty / FINE);
								}
								if (g > CLEAR) {
									broad_sum[g - SAND] += w * float(raw);
								}
								if (bg > CLEAR && bg != g) {
									broad_sum[bg - SAND] += w * float(255 - raw);
								}
							}
						}
					}
					for (int f = 0; f < FAMILY_COUNT; ++f) {
						// A family that keeps a share of its painted outline (DETAIL) is not drawn back from such a cell.
						bool const blind = own_looks == 0u || (own_looks >> (f + SAND) & 1u) != 0 || DETAIL[f + SAND] > 0.0f;
						float const fb = blind ? broad : 0.0f;
						float const weight = float(total) + fb * broad_total;
						float const all = (weight > 0.0f ? std::max(weight, float(BLUR_TOTAL_MIN)) : 0.0f) + float(DETAIL[f + SAND] > 0.0f ? 0 : looked - looked_as[f]);
						if (all > 0.0f) {
							out[f] = uint8_t(std::clamp(int((float(sum[f]) + fb * broad_sum[f]) / all + 0.5f), 0, 255));
						}
					}
				}
			}
		}

		// The smoothed coverage of a family between fine texel centres, as a bilinear read gives it.
		float Blur_Read(float tx, float ty, int f) const
		{
			int const n = Size * FINE;
			float const ax = std::clamp(tx, 0.5f, float(n) - 0.5f) - 0.5f;
			float const ay = std::clamp(ty, 0.5f, float(n) - 0.5f) - 0.5f;
			int const x0 = std::min(int(ax), n - 1);
			int const y0 = std::min(int(ay), n - 1);
			int const x1 = std::min(x0 + 1, n - 1);
			int const y1 = std::min(y0 + 1, n - 1);
			float const ex = ax - float(x0);
			float const ey = ay - float(y0);
			float const top = float(Blur_Texel(x0, y0)[f]) + (float(Blur_Texel(x1, y0)[f]) - float(Blur_Texel(x0, y0)[f])) * ex;
			float const bottom = float(Blur_Texel(x0, y1)[f]) + (float(Blur_Texel(x1, y1)[f]) - float(Blur_Texel(x0, y1)[f])) * ex;
			return top + (bottom - top) * ey;
		}

		/*
		 * The level of each family's smoothed coverage in the cells round one cell above which lies as much ground
		 * as the painted picture holds there: a thin strip, whose smoothed coverage never reaches a half, keeps its
		 * area, and so does a hole. The coverage is sampled as the shader reads it, LEVEL_SAMPLES times a cell each way.
		 */
		void Level_Cell(int x, int y)
		{
			uint8_t * const out = &Levels[Index(x, y) * size_t(FAMILY_COUNT)];
			std::fill(out, out + FAMILY_COUNT, uint8_t(0));
			if (!Family_Near(x, y, 1)) {
				return;
			}
			for (int f = 0; f < FAMILY_COUNT; ++f) {
				float values[9 * LEVEL_SAMPLES * LEVEL_SAMPLES];
				int count = 0;
				int painted = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						if (!Open(x + dx, y + dy)) {
							continue;
						}
						for (int s = 0; s < LEVEL_SAMPLES * LEVEL_SAMPLES; ++s) {
							float const tx = (float(x + dx) + (float(s % LEVEL_SAMPLES) + 0.5f) / float(LEVEL_SAMPLES)) * float(FINE);
							float const ty = (float(y + dy) + (float(s / LEVEL_SAMPLES) + 0.5f) / float(LEVEL_SAMPLES)) * float(FINE);
							values[count++] = Blur_Read(tx, ty, f);
							painted += Raw(int(tx), int(ty), f + SAND);
						}
					}
				}
				if (count == 0 || painted * 100 < count * 255 || painted * 100 > count * 255 * 99) {
					continue;
				}
				std::sort(values, values + count);
				float const share = float(painted) / float(count * 255);
				// Half way between the last sample left out and the first taken in.
				int const at = std::clamp(int((1.0f - share) * float(count) + 0.5f), 1, count - 1);
				out[f] = uint8_t(std::clamp(int((values[at - 1] + values[at]) * 0.5f + 0.5f), LEVEL_LOW, LEVEL_HIGH));
			}
		}

		void Smooth_Level(int x, int y)
		{
			for (int f = 0; f < FAMILY_COUNT; ++f) {
				// A cell with no level of its own (0: the family is absent round it, or covers everything) takes its neighbours'.
				int sum = 0;
				int count = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						int const v = Inside(x + dx, y + dy) ? Levels[Index(x + dx, y + dy) * size_t(FAMILY_COUNT) + size_t(f)] : 0;
						sum += v;
						count += v != 0 ? 1 : 0;
					}
				}
				Smooth[Index(x, y) * size_t(FAMILY_COUNT) + size_t(f)] = uint8_t(count > 0 ? (sum + count / 2) / count : 128);
			}
		}

		// The fine field's texels of one cell: the smoothed coverage mapped so that the local level becomes a half share, none stays none and all stays all.
		void Fine_Cell(int x, int y)
		{
			for (int sy = 0; sy < FINE; ++sy) {
				for (int sx = 0; sx < FINE; ++sx) {
					int const fx = x * FINE + sx;
					int const fy = y * FINE + sy;
					uint8_t const * const blur = Blur_Texel(fx, fy);
					// The level between cell centres, at the texel's centre.
					float const cx = (float(fx) + 0.5f) / float(FINE) - 0.5f;
					float const cy = (float(fy) + 0.5f) / float(FINE) - 0.5f;
					int const x0 = int(std::floor(cx));
					int const y0 = int(std::floor(cy));
					float const ex = cx - float(x0);
					float const ey = cy - float(y0);
					int cover[FAMILY_COUNT];
					for (int f = 0; f < FAMILY_COUNT; ++f) {
						auto level = [&](int ax, int ay) { return float(Smooth[Index(std::clamp(ax, 0, Size - 1), std::clamp(ay, 0, Size - 1)) * size_t(FAMILY_COUNT) + size_t(f)]); };
						float const top = level(x0, y0) + (level(x0 + 1, y0) - level(x0, y0)) * ex;
						float const bottom = level(x0, y0 + 1) + (level(x0 + 1, y0 + 1) - level(x0, y0 + 1)) * ex;
						float const t = (top + (bottom - top) * ey) / 255.0f;
						float const b = float(blur[f]) / 255.0f;
						float const v = b <= t ? b * 0.5f / t : 1.0f - (1.0f - b) * 0.5f / (1.0f - t);
						cover[f] = std::clamp(int(v * 255.0f + 0.5f), 0, 255);
					}
					Cover_Encode_All(cover, Fine_Texel(fx, fy));
				}
			}
		}

		// Cells that are not open take no part in the 3x3 average; where closed neighbours break that window,
		// use the cell's multi-cell fine average instead so Wide_At never snaps across step(0.998) at slopes.
		void Smooth_Cell(int x, int y)
		{
			static int const kernel[3] = { 1, 2, 1 };
			int sum[4] = { 0, 0, 0, 0 };
			int total = 0;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (!Open(x + dx, y + dy)) {
						continue;
					}
					int const k = kernel[dx + 1] * kernel[dy + 1];
					total += k;
					for (int c = 0; c < 4; ++c) {
						sum[c] += k * Means[Index(x + dx, y + dy) * 4u + size_t(c)];
					}
				}
			}
			if (total > 0 && total < 16) {
				int fine_sum[4] = { 0, 0, 0, 0 };
				for (int sy = 0; sy < FINE; ++sy) {
					for (int sx = 0; sx < FINE; ++sx) {
						uint8_t const * const ft = Fine_Texel(x * FINE + sx, y * FINE + sy);
						for (int c = 0; c < 4; ++c) {
							fine_sum[c] += ft[c];
						}
					}
				}
				int const sub_total = FINE * FINE;
				for (int c = 0; c < 4; ++c) {
					Wide_At(x, y)[c] = uint8_t((fine_sum[c] + sub_total / 2) / sub_total);
				}
				return;
			}
			for (int c = 0; c < 4; ++c) {
				uint8_t const none = c == 3 ? uint8_t(COVER_MID) : uint8_t(0);
				Wide_At(x, y)[c] = total > 0 ? uint8_t((sum[c] + total / 2) / total) : none;
			}
		}

		// The family coverage, in cells, of the ground joined to a family cell within PATCH_REACH cells of it, counted up to `full`.
		float Patch_Cover(int x, int y, float full) const
		{
			int const group = Group(x, y);
			int cells[PATCH_SEARCH];
			int count = 0;
			int cover = 0;
			cells[count++] = int(Index(x, y));
			for (int head = 0; head < count; ++head) {
				cover += Covers[size_t(cells[head])];
				if (cover >= int(full * 255.0f)) {
					return full;
				}
				int const cx = cells[head] % Size;
				int const cy = cells[head] / Size;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						int const nx = cx + dx;
						int const ny = cy + dy;
						if ((dx == 0 && dy == 0) || Group(nx, ny) != group || std::abs(nx - x) > PATCH_REACH || std::abs(ny - y) > PATCH_REACH) {
							continue;
						}
						int const at = int(Index(nx, ny));
						if (std::find(cells, cells + count, at) == cells + count) {
							cells[count++] = at;
						}
					}
				}
			}
			return float(cover) / 255.0f;
		}

		// The smallest patch among those within a cell of this one sets how much of the redrawn border the place takes.
		float Patch_Scale(int x, int y) const
		{
			float scale = 1.0f;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const g = Group(x + dx, y + dy);
					if (g > CLEAR && PATCH_FULL[g] > 0.0f && !Is_Painted(g)) {
						scale = std::min(scale, std::clamp((Patch_Cover(x + dx, y + dy, PATCH_FULL[g]) - PATCH_NONE[g]) / (PATCH_FULL[g] - PATCH_NONE[g]), 0.0f, 1.0f));
					}
				}
			}
			return scale;
		}

		int Size = 0;
		unsigned PaintedGroups = 0;
		bool IsBeaches = false;
		std::vector<uint8_t> Groups;
		std::vector<uint8_t> BaseGroups;
		std::vector<uint8_t> Pieces;
		std::vector<uint8_t> Slots;
		std::vector<uint8_t> StandIns;
		std::vector<uint8_t> Looks;		// Per cell that is not open and stands in for nothing: the families its art looks like.
		std::vector<uint8_t> Covers;
		std::vector<uint8_t> Means;
		std::vector<uint8_t> Blur;		// Per fine texel and family: the smoothed painted coverage.
		std::vector<uint8_t> Levels;	// Per cell and family: the level that keeps the painted area (0: none).
		std::vector<uint8_t> Smooth;	// The levels averaged over the cells round each cell.
		bool Compute_Pure(int x, int y) const
		{
			uint8_t const g = Groups[Index(x, y)];
			if (g == NONE || g == ROUGH || Pieces[Index(x, y)] != 0) {
				return false;
			}
			int const x0 = x - 2;
			int const y0 = y - 2;
			if (x0 < 0 || y0 < 0 || x + 2 >= Size || y + 2 >= Size) {
				return false;
			}
			for (int dy = 0; dy < 5; ++dy) {
				size_t const row = size_t(y0 + dy) * size_t(Size) + size_t(x0);
				for (int dx = 0; dx < 5; ++dx) {
					size_t const idx = row + size_t(dx);
					if (Groups[idx] != g || Pieces[idx] != 0) {
						return false;
					}
				}
			}
			return true;
		}

		std::vector<uint8_t> SlotSubs;
		std::vector<uint8_t> Image;
		std::vector<uint8_t> Pures;
	};

	/*
	 * The classic picture at a map position: the family of the cell there and that family's share of the pixel,
	 * 0 to 1; the rest of the pixel is clear ground. A cell that is not open reads as all the ground it stands in
	 * for (NONE: it cannot be read). masks holds the share masks (MASK_W x MASK_H).
	 */
	inline int Classic_At(CoverMap const & map, uint8_t const * masks, float px, float py, float & share)
	{
		int const cx = int(std::floor(px));
		int const cy = int(std::floor(py));
		int group = map.Group(cx, cy);
		if (group == NONE) {
			group = map.Stand_In(cx, cy);
			share = group != NONE ? 1.0f : 0.0f;
			return group;
		}
		share = 1.0f;
		if (map.Piece(cx, cy)) {
			int tx = 0;
			int ty = 0;
			Mask_Texel(px - float(cx), py - float(cy), tx, ty);
			share = float(masks[Mask_Index(map.Slot(cx, cy), tx, ty)]) / 255.0f;
		}
		return group;
	}

	/// The classic ground of a map position in an open cell (NONE elsewhere): the group that holds half or more of the pixel there.
	inline int Classic_Group_At(CoverMap const & map, uint8_t const * masks, float px, float py)
	{
		if (!map.Open(int(std::floor(px)), int(std::floor(py)))) {
			return NONE;
		}
		float share = 0.0f;
		int const group = Classic_At(map, masks, px, py, share);
		return share >= 0.5f ? group : int(CLEAR);
	}

	/// The blotch noise of each group at a map position, about -1.5 to 1.5 (fs_gputerrain.sc does the same).
	inline void Share_Noise(uint8_t const * lattice, Look const & look, float qx, float qy, float out[GROUP_COUNT])
	{
		float a[2];
		float b[2];
		float c[2];
		float d[2];
		float const w2 = look.NoiseWave / NOISE_SECOND_STEP;
		Screen_Octave(lattice, qx, qy, look.NoiseWave, 2.3f, 9.1f, a);
		Screen_Octave(lattice, qx, qy, look.NoiseWave, 17.3f, 31.7f, b);
		Screen_Octave(lattice, qx, qy, w2, 5.5f, 1.5f, c);
		Screen_Octave(lattice, qx, qy, w2, 23.5f, 11.5f, d);
		out[NONE] = 0.0f;
		out[CLEAR] = a[0] + NOISE_SECOND * c[0];
		out[SAND] = a[1] + NOISE_SECOND * c[1];
		out[ROUGH] = b[0] + NOISE_SECOND * d[0];
		out[GREEN] = b[1] + NOISE_SECOND * d[1];
		out[CRYSTAL] = a[0] - NOISE_SECOND * d[1];
		out[MOLD] = b[1] - NOISE_SECOND * c[0];
	}

	/*
	 * The share of each group in the pixel at a map position of an open cell, as the shader blends it: the fine
	 * field read at the bent position (in place for a family that keeps a share of its painted ground), each family mixed with its share of the pixel's own painted ground (Detail_Mix),
	 * each partial share pushed by the blotch noise, then Weights; last, a small patch's painted picture. cover_out,
	 * when given, receives the coverages before the noise. out is all zero where the cell is not open.
	 */
	inline void Shares_At(CoverMap const & map, uint8_t const * masks, uint8_t const * lattice, Look const & look, float px, float py, float out[GROUP_COUNT], float * cover_out = nullptr)
	{
		std::fill(out, out + GROUP_COUNT, 0.0f);
		int const cx = int(std::floor(px));
		int const cy = int(std::floor(py));
		if (!map.Open(cx, cy)) {
			return;
		}
		float own_share = 0.0f;
		int const own = Classic_At(map, masks, px, py, own_share);
		float bend[2];
		Bend(lattice, look, px, py, bend);
		float cover[GROUP_COUNT];
		float in_place[GROUP_COUNT];
		map.Fine_At_Place(px + bend[0], py + bend[1], cover);
		map.Fine_At_Place(px, py, in_place);
		float families = 0.0f;
		unsigned const painted = map.Painted();
		for (int g = SAND; g < GROUP_COUNT; ++g) {
			// A family that keeps a share of its painted picture is read where that picture is: in place. With painted families none does.
			if (painted == 0u) {
				cover[g] = Detail_Mix(g, DETAIL[g] > 0.0f ? in_place[g] : cover[g], g == own ? own_share : 0.0f);
			}
			families += cover[g];
		}
		cover[CLEAR] = std::max(1.0f - families, 0.0f);
		if (painted != 0u) {
			// The painted ground goes to the other families beside it, by their coverage there, and the rest of it to clear ground.
			float painted_cover = 0.0f;
			float others = 0.0f;
			for (int g = SAND; g < GROUP_COUNT; ++g) {
				(map.Is_Painted(g) ? painted_cover : others) += cover[g];
			}
			float const zone = Smooth_Step(PAINTED_ZONE_NONE, PAINTED_ZONE_FULL, others);
			for (int g = SAND; g < GROUP_COUNT; ++g) {
				cover[g] = map.Is_Painted(g) ? 0.0f : cover[g] + (others > 0.0f ? painted_cover * zone * cover[g] / others : 0.0f);
			}
			cover[CLEAR] += painted_cover * (1.0f - zone);
		}
		if (cover_out != nullptr) {
			std::copy(cover, cover + GROUP_COUNT, cover_out);
		}
		float noise[GROUP_COUNT];
		Share_Noise(lattice, look, px, py, noise);
		for (int g = CLEAR; g < GROUP_COUNT; ++g) {
			// A ground that is not there stays out, however far the noise pushes the others down.
			cover[g] = cover[g] > 0.0005f ? cover[g] + look.Noise * noise[g] * std::clamp(4.0f * look.NoiseEdge * cover[g] * (1.0f - cover[g]), 0.0f, 1.0f) : -9.0f;
		}
		float band[GROUP_COUNT];
		std::fill(band, band + GROUP_COUNT, look.Band);
		Weights(cover, band, 0.0f, out);
		int const classic = own_share >= 0.5f ? own : int(CLEAR);
		if (painted != 0u && (map.Is_Painted(own) || own == CLEAR)) {
			// The cell's own art is what clear ground and its painted family show; another family takes only the part of the pixel the painted family does not hold.
			float const free = map.Is_Painted(own) ? 1.0f - Smooth_Step(PAINTED_OWN_NONE, PAINTED_OWN_FULL, own_share) : 1.0f;
			float taken = 0.0f;
			for (int g = SAND; g < GROUP_COUNT; ++g) {
				out[g] *= free;
				taken += out[g];
			}
			out[CLEAR] = 0.0f;
			out[classic] += 1.0f - taken;
		}
		// A small patch keeps its painted picture: the pixel's classic ground takes what the patch does not give to the redrawn border.
		float const keep = 1.0f - map.Patch_At(px, py);
		for (int g = CLEAR; g < GROUP_COUNT; ++g) {
			out[g] = out[g] * (1.0f - keep) + (g == classic ? keep : 0.0f);
		}
	}
}
