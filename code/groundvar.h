/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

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
	 * The variant of the plain tile set drawn at a cell (count variants, 0 .. count - 1). Cells split by the parity of
	 * x + y: a cell of the first parity draws any variant (from the lower count - 1 when count is under 6, which keeps
	 * the last one free); a cell of the other parity draws, from a hash, one that none of its four orthogonal
	 * neighbours draws. Two orthogonal neighbours therefore never draw the same variant (for count 2 that is the
	 * checkerboard, the only way), and nothing repeats with a period because every choice is hashed from the cell.
	 */
	inline int Free_Variant(uint32_t seed, int x, int y, int count)
	{
		int const span = (count < 6) ? count - 1 : count;
		return int(Hash(seed, uint32_t(x), uint32_t(y)) % uint32_t(span));
	}

	inline int Plain_Variant(uint32_t seed, int x, int y, int count)
	{
		if (count <= 1) {
			return 0;
		}
		if (((x + y) & 1) == 0) {
			return Free_Variant(seed, x, y, count);
		}
		bool used[64] = {};
		int const n = (count < 64) ? count : 64;
		used[Free_Variant(seed, x - 1, y, count) % n] = true;
		used[Free_Variant(seed, x + 1, y, count) % n] = true;
		used[Free_Variant(seed, x, y - 1, count) % n] = true;
		used[Free_Variant(seed, x, y + 1, count) % n] = true;
		int allowed[64];
		int m = 0;
		for (int i = 0; i < n; ++i) {
			if (!used[i]) {
				allowed[m++] = i;
			}
		}
		if (m == 0) {
			return Free_Variant(seed, x, y, count);
		}
		return allowed[Hash(seed ^ 0xA5A5A5A5u, uint32_t(x), uint32_t(y)) % uint32_t(m)];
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
