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
 * Ground variation (docs/gpu_ground_shading.md, "Ground variation"): render-only helpers that need no engine
 * types, so a test can run them. Everything is a function of the map seed and the cell, never of time or of
 * the simulation's random numbers.
 */
namespace GroundVar
{
	inline uint32_t Hash(uint32_t a, uint32_t b, uint32_t c)
	{
		uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
		h ^= h >> 15;
		h *= 0x2C1B3C6Du;
		h ^= h >> 12;
		h *= 0x297A2D39u;
		h ^= h >> 15;
		return h;
	}

	/*
	 * A phase that advances with a clock at a speed that may change. While the speed holds, the phase is a function
	 * of the clock alone (speed x clock from a restart), whichever frames were drawn and however many; a change of
	 * speed carries the phase over without a jump.
	 */
	struct PhaseClock
	{
		double Base = 0.0;
		double Anchor = 0.0;
		double Speed = 0.0;

		void Restart(double speed)
		{
			Base = 0.0;
			Anchor = 0.0;
			Speed = speed;
		}

		/// The new speed applies from the clock value previous on.
		void Set_Speed(double speed, double previous)
		{
			if (speed != Speed) {
				Base += Speed * (previous - Anchor);
				Anchor = previous;
				Speed = speed;
			}
		}

		double At(double clock) const { return Base + Speed * (clock - Anchor); }

		/// The phase at clock, wrapped into 0 .. period.
		double Wrapped(double clock, double period) const
		{
			double const p = At(clock);
			return p - period * std::floor(p / period);
		}
	};

	constexpr float CLOCK_SLACK = 2.0f;		// Game frames the render clock may step back without it meaning a new game.
	constexpr float CLOCK_JUMP = 120.0f;	// A step ahead of this many frames or more is a new game or a load.

	/// Does a step of the render clock mean a new game or a load? The clock carries the render interpolation's share of
	/// a frame, which is dropped while a screen is up over a running game, so it may step back by part of a frame.
	inline bool Clock_Restarts(float previous, float clock)
	{
		return previous < 0.0f || clock < previous - CLOCK_SLACK || clock - previous >= CLOCK_JUMP;
	}

	/// Smooth value noise, 0 .. 1, one lattice point a unit, from integer hashes: the same on every machine.
	inline float Value_Noise(float x, float y, uint32_t salt)
	{
		float const fx = std::floor(x);
		float const fy = std::floor(y);
		int const ix = int(fx);
		int const iy = int(fy);
		float const tx = x - fx;
		float const ty = y - fy;
		float const sx = tx * tx * (3.0f - 2.0f * tx);
		float const sy = ty * ty * (3.0f - 2.0f * ty);
		auto at = [salt](int a, int b) { return float(Hash(uint32_t(a), uint32_t(b), salt) >> 8) * (1.0f / 16777215.0f); };
		float const top = at(ix, iy) + (at(ix + 1, iy) - at(ix, iy)) * sx;
		float const bottom = at(ix, iy + 1) + (at(ix + 1, iy + 1) - at(ix, iy + 1)) * sx;
		return top + (bottom - top) * sy;
	}

	constexpr float MACRO_PEAK = 1.6f;		// The macro drift's largest value either way.

	/// The macro drift at a map position (cells): brightness, saturation and hue, each -MACRO_PEAK .. MACRO_PEAK, two
	/// octaves of noise with near_wave and far_wave lattice points a cell, fixed to the map by its seed.
	inline void Macro_Drift(uint32_t seed, float x, float y, float near_wave, float far_wave, float far_share, float out[3])
	{
		for (uint32_t k = 0; k < 3u; ++k) {
			float const n = Value_Noise(x * near_wave, y * near_wave, seed + 2u * k + 1u) - 0.5f;
			float const f = Value_Noise(x * far_wave, y * far_wave, seed + 2u * k + 2u) - 0.5f;
			out[k] = (n * (1.0f - far_share) + f * far_share) * (2.0f * MACRO_PEAK);
		}
	}

	struct Place
	{
		double X;
		double Y;
	};

	/// The map position (cells) of a point of a cell's diamond, local pixels from the diamond's top left (48 x 24), as
	/// the terrain vertex shader gives it: the top corner is the cell's corner.
	inline Place Diamond_Place(int cell_x, int cell_y, double local_x, double local_y)
	{
		double const du = (local_x - 24.0) / 24.0;
		double const dv = local_y / 12.0;
		return Place{ cell_x + 0.5 * (dv + du), cell_y + 0.5 * (dv - du) };
	}

	/// The map position of an absolute pixel on the plane of a tile lifted by lift_pixels, as the terrain fragment
	/// shader finds it for an extra image; corner is the absolute pixel of cell (0, 0)'s corner at level 0.
	inline Place Plane_Place(double pixel_x, double pixel_y, double corner_x, double corner_y, double lift_pixels)
	{
		double const dx = pixel_x - corner_x;
		double const dy = pixel_y + lift_pixels - corner_y;
		return Place{ dy / 24.0 + dx / 48.0, dy / 24.0 - dx / 48.0 };
	}

	/// Where an extra image's pixel takes its cell light: its plane position moved straight toward the viewer onto its
	/// own cell's diamond (the point of the diamond below the pixel on the screen).
	inline Place Light_Place(Place plane, int cell_x, int cell_y)
	{
		double const back = (std::max)((std::max)(cell_x - plane.X, cell_y - plane.Y), 0.0);
		return Place{ (std::min)((std::max)(plane.X + back, double(cell_x)), cell_x + 1.0), (std::min)((std::max)(plane.Y + back, double(cell_y)), cell_y + 1.0) };
	}

	/// A seed from a scenario name and the map's size: the same map always gives the same seed.
	inline uint32_t Map_Seed(char const * name, int width, int height)
	{
		uint32_t h = 2166136261u;
		for (char const * p = name; p != nullptr && *p != '\0'; ++p) {
			char c = *p;
			if (c >= 'a' && c <= 'z') {
				c = char(c - 'a' + 'A');
			}
			h = (h ^ uint32_t(uint8_t(c))) * 16777619u;
		}
		return Hash(h, uint32_t(width), uint32_t(height));
	}

	/*
	 * The variant of the plain tile set drawn at a cell (count variants, 0 .. count - 1). Cells split into four
	 * independent classes by (x & 1, y & 1) and are resolved in order (0,0) -> (1,1) -> (1,0) -> (0,1):
	 *   - Class (0,0): hashed freely (from count - 1 when count < 6 so odd-parity cells always have a free variant).
	 *   - Class (1,1): excludes its four Class (0,0) diagonal neighbours (screen-horizontal and screen-vertical).
	 *   - Class (1,0): excludes its four orthogonal neighbours (two (0,0) and two (1,1)).
	 *   - Class (0,1): excludes all eight neighbours (four orthogonal + four (1,0) diagonals), falling back to
	 *     orthogonal + screen-horizontal (x+-1, y-+1) when count <= 8, then orthogonal-only when count <= 6.
	 * Orthogonal neighbours never repeat for count >= 2, screen-horizontal neighbours (x+-1, y-+1) never repeat
	 * for count >= 7 (eliminating side-by-side Clear01f.SNO comb repeats), and no 8-neighbours repeat for count >= 9.
	 */
	inline int Free_Variant(uint32_t seed, int x, int y, int count)
	{
		int const span = (count < 6) ? count - 1 : count;
		return int(Hash(seed, uint32_t(x), uint32_t(y)) % uint32_t(span));
	}

	inline int Pick_Allowed(uint32_t seed, uint32_t salt, int x, int y, int span, bool const * used)
	{
		int allowed[64];
		int m = 0;
		for (int i = 0; i < span; ++i) {
			if (!used[i]) {
				allowed[m++] = i;
			}
		}
		if (m == 0) {
			return -1;
		}
		return allowed[Hash(seed ^ salt, uint32_t(x), uint32_t(y)) % uint32_t(m)];
	}

	inline int Class3_Variant(uint32_t seed, int x, int y, int count)
	{
		int const span = (count < 6) ? count - 1 : count;
		int const n = (span < 64) ? span : 64;
		bool used[64] = {};
		used[Free_Variant(seed, x - 1, y - 1, count) % n] = true;
		used[Free_Variant(seed, x + 1, y - 1, count) % n] = true;
		used[Free_Variant(seed, x - 1, y + 1, count) % n] = true;
		used[Free_Variant(seed, x + 1, y + 1, count) % n] = true;
		int const pick = Pick_Allowed(seed, 0x3C3C3C3Cu, x, y, n, used);
		return (pick >= 0) ? pick : Free_Variant(seed, x, y, count);
	}

	inline int Class1_Variant(uint32_t seed, int x, int y, int count)
	{
		int const n = (count < 64) ? count : 64;
		bool used[64] = {};
		used[Free_Variant(seed, x - 1, y, count) % n] = true;
		used[Free_Variant(seed, x + 1, y, count) % n] = true;
		used[Class3_Variant(seed, x, y - 1, count) % n] = true;
		used[Class3_Variant(seed, x, y + 1, count) % n] = true;
		int const pick = Pick_Allowed(seed, 0x5A5A5A5Au, x, y, n, used);
		return (pick >= 0) ? pick : Free_Variant(seed, x, y, count);
	}

	inline int Plain_Variant(uint32_t seed, int x, int y, int count)
	{
		if (count <= 1) {
			return 0;
		}
		int const cls = (x & 1) | ((y & 1) << 1);
		if (cls == 0) {
			return Free_Variant(seed, x, y, count);
		}
		if (cls == 3) {
			return Class3_Variant(seed, x, y, count);
		}
		if (cls == 1) {
			return Class1_Variant(seed, x, y, count);
		}
		// cls == 2: (even, odd) — exclude all 8 neighbours, with clean fallback for count <= 8.
		int const n = (count < 64) ? count : 64;
		bool used_ortho[64] = {};
		used_ortho[Class3_Variant(seed, x - 1, y, count) % n] = true;
		used_ortho[Class3_Variant(seed, x + 1, y, count) % n] = true;
		used_ortho[Free_Variant(seed, x, y - 1, count) % n] = true;
		used_ortho[Free_Variant(seed, x, y + 1, count) % n] = true;

		bool used_horiz[64];
		for (int i = 0; i < n; ++i) {
			used_horiz[i] = used_ortho[i];
		}
		used_horiz[Class1_Variant(seed, x + 1, y - 1, count) % n] = true;
		used_horiz[Class1_Variant(seed, x - 1, y + 1, count) % n] = true;

		bool used_all[64];
		for (int i = 0; i < n; ++i) {
			used_all[i] = used_horiz[i];
		}
		used_all[Class1_Variant(seed, x - 1, y - 1, count) % n] = true;
		used_all[Class1_Variant(seed, x + 1, y + 1, count) % n] = true;

		int pick = Pick_Allowed(seed, 0xA5A5A5A5u, x, y, n, used_all);
		if (pick >= 0) {
			return pick;
		}
		pick = Pick_Allowed(seed, 0xA5A5A5A5u, x, y, n, used_horiz);
		if (pick >= 0) {
			return pick;
		}
		pick = Pick_Allowed(seed, 0xA5A5A5A5u, x, y, n, used_ortho);
		return (pick >= 0) ? pick : Free_Variant(seed, x, y, count);
	}

	/*
	 * The detail layer the ground shader samples stochastically (fs_gputerrain.sc, Ground_Detail): a tileable
	 * DETAIL_SIZE square RGBA8 texture whose four channels are zero-mean noises of different character, each
	 * scaled to the same Gaussian-like spread (centre 128, one standard deviation about DETAIL_SIGMA levels). The
	 * shader blends three hash-offset reads on a triangle grid by variance-preserving weights (Heitz and Neyret),
	 * so the blend keeps that spread and the layer has no repeat period. R fine grain, G small blotches, B
	 * gravel (sharp small peaks), A fibres and cracks (ridged lines).
	 */
	int const DETAIL_SIZE = 128;
	float const DETAIL_SIGMA = 40.0f;

	inline float Detail_Hash(int x, int y, int period, uint32_t salt)
	{
		x = ((x % period) + period) % period;
		y = ((y % period) + period) % period;
		return float(Hash(salt, uint32_t(x), uint32_t(y)) >> 8) * (1.0f / 16777216.0f);
	}

	// Value noise that repeats every `period` lattice steps.
	inline float Detail_Value(float px, float py, int period, uint32_t salt)
	{
		int const ix = int(std::floor(px));
		int const iy = int(std::floor(py));
		float const fx = px - float(ix);
		float const fy = py - float(iy);
		float const ux = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
		float const uy = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
		float const a = Detail_Hash(ix, iy, period, salt);
		float const b = Detail_Hash(ix + 1, iy, period, salt);
		float const c = Detail_Hash(ix, iy + 1, period, salt);
		float const d = Detail_Hash(ix + 1, iy + 1, period, salt);
		return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
	}

	// Fractal noise of `octaves` octaves, the first with `cells` lattice steps across the texture.
	inline float Detail_Fbm(int x, int y, int cells, int octaves, uint32_t salt)
	{
		float sum = 0.0f;
		float amp = 1.0f;
		float norm = 0.0f;
		int period = cells;
		for (int o = 0; o < octaves; ++o) {
			float const s = float(period) / float(DETAIL_SIZE);
			sum += amp * Detail_Value((float(x) + 0.5f) * s, (float(y) + 0.5f) * s, period, salt + uint32_t(o) * 977u);
			norm += amp;
			amp *= 0.5f;
			period *= 2;
		}
		return sum / norm;
	}

	/// Fills `out` (DETAIL_SIZE x DETAIL_SIZE x 4 bytes) with the detail layer.
	inline void Make_Detail(std::vector<uint8_t> & out)
	{
		int const N = DETAIL_SIZE;
		std::vector<float> raw(size_t(N) * size_t(N) * 4u);
		for (int y = 0; y < N; ++y) {
			for (int x = 0; x < N; ++x) {
				float * p = &raw[(size_t(y) * size_t(N) + size_t(x)) * 4u];
				p[0] = Detail_Fbm(x, y, 32, 3, 11u);
				p[1] = Detail_Fbm(x, y, 8, 3, 23u);
				float const g = Detail_Fbm(x, y, 16, 2, 37u);
				p[2] = g * g * g;
				float const r = Detail_Fbm(x, y, 8, 3, 51u);
				p[3] = 1.0f - std::fabs(2.0f * r - 1.0f);
			}
		}
		out.assign(size_t(N) * size_t(N) * 4u, 128);
		for (int c = 0; c < 4; ++c) {
			double mean = 0.0;
			double sq = 0.0;
			size_t const count = size_t(N) * size_t(N);
			for (size_t i = 0; i < count; ++i) {
				double const v = raw[i * 4u + size_t(c)];
				mean += v;
				sq += v * v;
			}
			mean /= double(count);
			double const sd = std::sqrt(std::fmax(sq / double(count) - mean * mean, 1e-12));
			for (size_t i = 0; i < count; ++i) {
				double const z = (double(raw[i * 4u + size_t(c)]) - mean) / sd;
				double const v = 128.0 + z * double(DETAIL_SIGMA);
				out[i * 4u + size_t(c)] = uint8_t(v < 0.0 ? 0.0 : (v > 255.0 ? 255.0 : v + 0.5));
			}
		}
	}
}
