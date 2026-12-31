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
#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define SIGNSHEETBC7_SSE2 1
#else
#define SIGNSHEETBC7_SSE2 0
#endif

/*
 * Fast BC7 encoder and decoder for RGBA8 neon sign sheets (all four channels weighted equally because premultiplied colour and alpha both
 * carry visual meaning). Mode 6 handles constant, smooth, and single-axis blocks directly; hard blocks (opaque art against transparent edges
 * or two-colour transitions) also try modes 4, 5, 7 (and modes 1, 3 when fully opaque) and keep the lowest-error block.
 */
namespace SignSheetBc7
{
	inline constexpr uint8_t WEIGHTS2[4] = { 0, 21, 43, 64 };
	inline constexpr uint8_t WEIGHTS3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
	inline constexpr uint8_t WEIGHTS4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

	inline constexpr float WEIGHTS2_F[4] = { 0.0f / 64.0f, 21.0f / 64.0f, 43.0f / 64.0f, 64.0f / 64.0f };
	inline constexpr float WEIGHTS3_F[8] = {
		0.0f / 64.0f, 9.0f / 64.0f, 18.0f / 64.0f, 27.0f / 64.0f,
		37.0f / 64.0f, 46.0f / 64.0f, 55.0f / 64.0f, 64.0f / 64.0f
	};
	inline constexpr float WEIGHTS4_F[16] = {
		0.0f / 64.0f,  4.0f / 64.0f,  9.0f / 64.0f, 13.0f / 64.0f,
		17.0f / 64.0f, 21.0f / 64.0f, 26.0f / 64.0f, 30.0f / 64.0f,
		34.0f / 64.0f, 38.0f / 64.0f, 43.0f / 64.0f, 47.0f / 64.0f,
		51.0f / 64.0f, 55.0f / 64.0f, 60.0f / 64.0f, 64.0f / 64.0f
	};

	// Standard BC7 2-subset 64 partition masks (bit i = subset of pixel i) and subset-1 anchor indices.
	inline constexpr uint16_t PART2[64] = {
		0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80,
		0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
		0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce,
		0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
		0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a,
		0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
		0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c,
		0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22
	};

	inline constexpr uint8_t PART2_ANCHOR[64] = {
		15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
		15,  2,  8,  2,  2,  8,  8, 15,  2,  8,  2,  2,  8,  8,  2,  2,
		15, 15,  6,  8,  2,  8, 15, 15,  2,  8,  2,  2,  2, 15, 15,  6,
		 6,  2,  6,  8, 15, 15,  2,  2, 15, 15, 15, 15, 15,  2,  2, 15
	};

	struct BitWriter
	{
		uint64_t Lo = 0u, Hi = 0u;
		int Pos = 0;

		void Write(uint32_t val, int bits)
		{
			uint64_t const v = uint64_t(val) & ((1ull << bits) - 1ull);
			if (Pos < 64) {
				Lo |= v << Pos;
				if (Pos + bits > 64) {
					Hi |= v >> (64 - Pos);
				}
			} else {
				Hi |= v << (Pos - 64);
			}
			Pos += bits;
		}

		void Store(uint8_t out[16]) const
		{
			std::memcpy(out, &Lo, 8u);
			std::memcpy(out + 8, &Hi, 8u);
		}
	};

	struct BitReader
	{
		uint64_t Lo = 0u, Hi = 0u;
		int Pos = 0;

		explicit BitReader(uint8_t const in[16])
		{
			std::memcpy(&Lo, in, 8u);
			std::memcpy(&Hi, in + 8, 8u);
		}

		uint32_t Read(int bits)
		{
			uint64_t v = 0u;
			if (Pos < 64) {
				v = Lo >> Pos;
				if (Pos + bits > 64) {
					v |= Hi << (64 - Pos);
				}
			} else {
				v = Hi >> (Pos - 64);
			}
			Pos += bits;
			return(uint32_t(v & ((1ull << bits) - 1ull)));
		}
	};

	inline uint8_t Unquantize(int v, int bits)
	{
		return(uint8_t((v << (8 - bits)) | (v >> (2 * bits - 8))));
	}

	inline uint8_t Lerp_W(int e0, int e1, int w)
	{
		return(uint8_t(((64 - w) * e0 + w * e1 + 32) >> 6));
	}

	// Decodes BC7 modes 1, 3, 4, 5, 6, 7 into 16 RGBA8 pixels (row-major 4x4). Returns false for unsupported/invalid modes.
	inline bool Decode_Block(uint8_t const block[16], uint8_t rgba[64])
	{
		BitReader br(block);
		int mode = 0;
		while (mode < 8 && br.Read(1) == 0u) {
			++mode;
		}
		if (mode != 1 && mode != 3 && mode != 4 && mode != 5 && mode != 6 && mode != 7) {
			std::memset(rgba, 0, 64u);
			return(false);
		}

		int const subsets = (mode == 1 || mode == 3 || mode == 7) ? 2 : 1;
		int const part_bits = (subsets == 2) ? 6 : 0;
		int const rot_bits = (mode == 4 || mode == 5) ? 2 : 0;
		int const idx_sel_bits = (mode == 4) ? 1 : 0;
		int const col_bits = (mode == 1) ? 6 : (mode == 3 || mode == 5 || mode == 6) ? 7 : 5;
		int const alpha_bits = (mode == 4) ? 6 : (mode == 5) ? 8 : (mode == 6) ? 7 : (mode == 7) ? 5 : 0;
		int const ep_p = (mode == 3 || mode == 6 || mode == 7) ? 1 : 0;
		int const sh_p = (mode == 1) ? 1 : 0;
		int const p_bits = ep_p | sh_p;
		int const idx0_bits = (mode == 6) ? 4 : (mode == 1) ? 3 : 2;
		int const idx1_bits = (mode == 4) ? 3 : (mode == 5) ? 2 : 0;

		int const part = part_bits ? int(br.Read(part_bits)) : 0;
		int const rot = rot_bits ? int(br.Read(rot_bits)) : 0;
		int const idx_sel = idx_sel_bits ? int(br.Read(idx_sel_bits)) : 0;

		int ep[4][4] = {}; // [channel][subset*2 + end]
		for (int c = 0; c < 3; ++c) {
			for (int i = 0; i < subsets * 2; ++i) {
				ep[c][i] = int(br.Read(col_bits)) << p_bits;
			}
		}
		if (alpha_bits > 0) {
			for (int i = 0; i < subsets * 2; ++i) {
				ep[3][i] = int(br.Read(alpha_bits)) << p_bits;
			}
		} else {
			for (int i = 0; i < subsets * 2; ++i) {
				ep[3][i] = 255;
			}
		}
		if (p_bits != 0) {
			for (int s = 0; s < subsets; ++s) {
				int const pa = int(br.Read(1));
				int const pb = sh_p ? pa : int(br.Read(1));
				for (int c = 0; c < 3; ++c) {
					ep[c][s * 2 + 0] |= pa;
					ep[c][s * 2 + 1] |= pb;
				}
				if (alpha_bits > 0) {
					ep[3][s * 2 + 0] |= pa;
					ep[3][s * 2 + 1] |= pb;
				}
			}
		}
		for (int i = 0; i < subsets * 2; ++i) {
			for (int c = 0; c < 3; ++c) {
				ep[c][i] = Unquantize(ep[c][i], col_bits + p_bits);
			}
			if (alpha_bits > 0) {
				ep[3][i] = Unquantize(ep[3][i], alpha_bits + p_bits);
			}
		}

		uint8_t idx0[16] = {}, idx1[16] = {};
		int const anchor1 = (subsets == 2) ? int(PART2_ANCHOR[part]) : -1;
		for (int i = 0; i < 16; ++i) {
			int const is_anchor = (i == 0 || i == anchor1) ? 1 : 0;
			idx0[i] = uint8_t(br.Read(idx0_bits - is_anchor));
		}
		if (idx1_bits > 0) {
			for (int i = 0; i < 16; ++i) {
				int const is_anchor = (i == 0) ? 1 : 0;
				idx1[i] = uint8_t(br.Read(idx1_bits - is_anchor));
			}
		}

		uint8_t const * const w0_tbl = (idx0_bits == 4) ? WEIGHTS4 : (idx0_bits == 3) ? WEIGHTS3 : WEIGHTS2;
		uint8_t const * const w1_tbl = (idx1_bits == 3) ? WEIGHTS3 : (idx1_bits == 2) ? WEIGHTS2 : w0_tbl;
		uint16_t const pmask = (subsets == 2) ? PART2[part] : 0u;
		for (int i = 0; i < 16; ++i) {
			int const s = ((pmask >> i) & 1u) * 2;
			int const wc = idx_sel ? w1_tbl[idx1[i]] : w0_tbl[idx0[i]];
			int const wa = (idx1_bits == 0) ? wc : (idx_sel ? w0_tbl[idx0[i]] : w1_tbl[idx1[i]]);
			uint8_t r = Lerp_W(ep[0][s], ep[0][s + 1], wc);
			uint8_t g = Lerp_W(ep[1][s], ep[1][s + 1], wc);
			uint8_t b = Lerp_W(ep[2][s], ep[2][s + 1], wc);
			uint8_t a = (alpha_bits > 0) ? Lerp_W(ep[3][s], ep[3][s + 1], wa) : 255u;
			if (rot == 1) std::swap(a, r);
			else if (rot == 2) std::swap(a, g);
			else if (rot == 3) std::swap(a, b);
			rgba[i * 4 + 0] = r;
			rgba[i * 4 + 1] = g;
			rgba[i * 4 + 2] = b;
			rgba[i * 4 + 3] = a;
		}
		return(true);
	}

	namespace Detail
	{
		// Fits float endpoints (a, b) along the principal axis for a set of n points of dim 3 or 4, with `rounds` of least squares.
		template<int DIM>
		inline void Fit_Axis_LS(float const (*pts)[4], int n, int levels, float const * weights_f, int rounds, float a[4], float b[4])
		{
			if (n <= 0) {
				for (int c = 0; c < DIM; ++c) a[c] = b[c] = 0.0f;
				return;
			}
			float mean[4] = {};
			for (int i = 0; i < n; ++i) {
				for (int c = 0; c < DIM; ++c) mean[c] += pts[i][c];
			}
			float const inv_n = 1.0f / float(n);
			for (int c = 0; c < DIM; ++c) mean[c] *= inv_n;

			float cov[4][4] = {};
			for (int i = 0; i < n; ++i) {
				float d[4];
				for (int c = 0; c < DIM; ++c) d[c] = pts[i][c] - mean[c];
				for (int r = 0; r < DIM; ++r) {
					for (int c = r; c < DIM; ++c) cov[r][c] += d[r] * d[c];
				}
			}
			for (int r = 0; r < DIM; ++r) {
				for (int c = 0; c < r; ++c) cov[r][c] = cov[c][r];
			}

			int best_var = 0;
			for (int c = 1; c < DIM; ++c) {
				if (cov[c][c] > cov[best_var][best_var]) best_var = c;
			}
			if (cov[best_var][best_var] < 1.0e-5f) {
				for (int c = 0; c < DIM; ++c) a[c] = b[c] = mean[c];
				return;
			}

			float axis[4] = {};
			for (int c = 0; c < DIM; ++c) axis[c] = cov[c][best_var];
			for (int iter = 0; iter < 6; ++iter) {
				float next[4] = {};
				float norm2 = 0.0f;
				for (int r = 0; r < DIM; ++r) {
					float sum = 0.0f;
					for (int c = 0; c < DIM; ++c) sum += cov[r][c] * axis[c];
					next[r] = sum;
					norm2 += sum * sum;
				}
				if (norm2 < 1.0e-12f) break;
				float const inv = 1.0f / std::sqrt(norm2);
				for (int c = 0; c < DIM; ++c) axis[c] = next[c] * inv;
			}
			float norm2 = 0.0f;
			for (int c = 0; c < DIM; ++c) norm2 += axis[c] * axis[c];
			if (norm2 > 1.0e-12f) {
				float const inv = 1.0f / std::sqrt(norm2);
				for (int c = 0; c < DIM; ++c) axis[c] *= inv;
			} else {
				for (int c = 0; c < DIM; ++c) axis[c] = (c == best_var) ? 1.0f : 0.0f;
			}

			float t_min = 1.0e30f, t_max = -1.0e30f;
			for (int i = 0; i < n; ++i) {
				float t = 0.0f;
				for (int c = 0; c < DIM; ++c) t += (pts[i][c] - mean[c]) * axis[c];
				t_min = std::min(t_min, t);
				t_max = std::max(t_max, t);
			}
			for (int c = 0; c < DIM; ++c) {
				a[c] = std::clamp(mean[c] + t_min * axis[c], 0.0f, 255.0f);
				b[c] = std::clamp(mean[c] + t_max * axis[c], 0.0f, 255.0f);
			}

			uint8_t idx[16] = {};
			float const max_idx = float(levels - 1);
			for (int round = 0; round < rounds; ++round) {
				float d[4] = {}, len2 = 0.0f;
				for (int c = 0; c < DIM; ++c) { d[c] = b[c] - a[c]; len2 += d[c] * d[c]; }
				if (len2 < 1.0e-5f) break;
				float const scale = max_idx / len2;
				bool changed = false;
				for (int i = 0; i < n; ++i) {
					float dot = 0.0f;
					for (int c = 0; c < DIM; ++c) dot += (pts[i][c] - a[c]) * d[c];
					uint8_t const k = uint8_t(std::clamp(int(dot * scale + 0.5f), 0, levels - 1));
					if (k != idx[i]) { idx[i] = k; changed = true; }
				}
				if (round > 0 && !changed) break;

				float a00 = 0.0f, a01 = 0.0f, a11 = 0.0f;
				float r0[4] = {}, r1[4] = {};
				for (int i = 0; i < n; ++i) {
					float const t = weights_f[idx[i]];
					float const s = 1.0f - t;
					a00 += s * s; a01 += s * t; a11 += t * t;
					for (int c = 0; c < DIM; ++c) {
						r0[c] += s * pts[i][c];
						r1[c] += t * pts[i][c];
					}
				}
				float const det = a00 * a11 - a01 * a01;
				if (det < 1.0e-5f) break;
				float const inv = 1.0f / det;
				for (int c = 0; c < DIM; ++c) {
					a[c] = std::clamp((a11 * r0[c] - a01 * r1[c]) * inv, 0.0f, 255.0f);
					b[c] = std::clamp((a00 * r1[c] - a01 * r0[c]) * inv, 0.0f, 255.0f);
				}
			}
		}

		// Quantize float [0..255] to `bits` bits (no P-bit).
		inline int Quantize_N(float v, int bits)
		{
			int const max_q = (1 << bits) - 1;
			return(std::clamp(int(std::floor(v * float(max_q) / 255.0f + 0.5f)), 0, max_q));
		}

		// Quantize float [0..255] to `bits` top bits given fixed LSB `p` (total precision bits + 1).
		inline int Quantize_NP(float v, int bits, int p)
		{
			int const max_full = (1 << (bits + 1)) - 1;
			float const scaled = v * float(max_full) / 255.0f;
			return(std::clamp(int(std::floor((scaled - float(p)) * 0.5f + 0.5f)), 0, (1 << bits) - 1));
		}

		// Exact 16-entry RGBA palette search (Mode 6), with SSE2 acceleration.
		inline uint32_t Assign_Mode6(uint8_t const rgba[64], int const e0[4], int const e1[4], uint32_t limit, uint8_t out_idx[16])
		{
			uint8_t pal[16][4];
			for (int k = 0; k < 16; ++k) {
				int const w = WEIGHTS4[k], iw = 64 - w;
				pal[k][0] = uint8_t((iw * e0[0] + w * e1[0] + 32) >> 6);
				pal[k][1] = uint8_t((iw * e0[1] + w * e1[1] + 32) >> 6);
				pal[k][2] = uint8_t((iw * e0[2] + w * e1[2] + 32) >> 6);
				pal[k][3] = uint8_t((iw * e0[3] + w * e1[3] + 32) >> 6);
			}
#if SIGNSHEETBC7_SSE2
			__m128i const zero = _mm_setzero_si128();
			__m128i pal16[8];
			for (int k = 0; k < 8; ++k) {
				pal16[k] = _mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<__m128i const *>(pal[2 * k])), zero);
			}
			uint32_t total = 0u;
			for (int i = 0; i < 16; ++i) {
				uint32_t px32;
				std::memcpy(&px32, rgba + i * 4, 4u);
				__m128i const px_pair = _mm_unpacklo_epi8(_mm_set1_epi32(int(px32)), zero);
				uint32_t best_d = UINT32_MAX;
				uint8_t best_k = 0u;
				for (int k = 0; k < 8; ++k) {
					__m128i const diff = _mm_sub_epi16(px_pair, pal16[k]);
					__m128i const sq = _mm_madd_epi16(diff, diff);
					__m128i const sum = _mm_add_epi32(sq, _mm_shuffle_epi32(sq, _MM_SHUFFLE(3, 3, 1, 1)));
					uint32_t const d0 = uint32_t(_mm_cvtsi128_si32(sum));
					uint32_t const d1 = uint32_t(_mm_cvtsi128_si32(_mm_srli_si128(sum, 8)));
					if (d0 < best_d) { best_d = d0; best_k = uint8_t(2 * k); }
					if (d1 < best_d) { best_d = d1; best_k = uint8_t(2 * k + 1); }
				}
				total += best_d;
				if (total >= limit) return(total);
				out_idx[i] = best_k;
			}
			return(total);
#else
			uint32_t total = 0u;
			for (int i = 0; i < 16; ++i) {
				int const r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2], a = rgba[i * 4 + 3];
				uint32_t best_d = UINT32_MAX;
				uint8_t best_k = 0u;
				for (int k = 0; k < 16; ++k) {
					int const dr = r - pal[k][0], dg = g - pal[k][1], db = b - pal[k][2], da = a - pal[k][3];
					uint32_t const d = uint32_t(dr * dr + dg * dg + db * db + da * da);
					if (d < best_d) { best_d = d; best_k = uint8_t(k); }
				}
				total += best_d;
				if (total >= limit) return(total);
				out_idx[i] = best_k;
			}
			return(total);
#endif
		}

		inline void Pack_Mode6(int const q0[4], int const q1[4], int p0, int p1, uint8_t const idx[16], uint8_t out[16])
		{
			int a0[4] = { q0[0], q0[1], q0[2], q0[3] };
			int a1[4] = { q1[0], q1[1], q1[2], q1[3] };
			uint8_t id[16];
			if ((idx[0] & 8u) != 0u) {
				for (int c = 0; c < 4; ++c) std::swap(a0[c], a1[c]);
				std::swap(p0, p1);
				for (int i = 0; i < 16; ++i) id[i] = uint8_t(15u - idx[i]);
			} else {
				std::memcpy(id, idx, 16u);
			}
			uint64_t lo = 0x40ull
				| (uint64_t(a0[0] & 0x7f) << 7)  | (uint64_t(a1[0] & 0x7f) << 14)
				| (uint64_t(a0[1] & 0x7f) << 21) | (uint64_t(a1[1] & 0x7f) << 28)
				| (uint64_t(a0[2] & 0x7f) << 35) | (uint64_t(a1[2] & 0x7f) << 42)
				| (uint64_t(a0[3] & 0x7f) << 49) | (uint64_t(a1[3] & 0x7f) << 56)
				| (uint64_t(p0 & 1) << 63);
			uint64_t hi = uint64_t(p1 & 1) | (uint64_t(id[0] & 7u) << 1);
			for (int i = 1; i < 16; ++i) hi |= uint64_t(id[i] & 15u) << (4 * i);
			std::memcpy(out, &lo, 8u);
			std::memcpy(out + 8, &hi, 8u);
		}

		// Fits Mode 6 (1 subset, 7+1 RGBA, 4-bit indices).
		inline uint32_t Try_Mode6(uint8_t const rgba[64], float const px[16][4], uint8_t out[16])
		{
			float a[4], b[4];
			Fit_Axis_LS<4>(px, 16, 16, WEIGHTS4_F, 2, a, b);

			int best_q0[4] = {}, best_q1[4] = {}, best_p0 = 0, best_p1 = 0;
			uint8_t best_idx[16] = {}, idx[16];
			uint32_t best_err = UINT32_MAX;

			auto eval_pair = [&](float const fa[4], float const fb[4]) {
				for (int p0 = 0; p0 < 2; ++p0) {
					int q0[4], e0[4];
					for (int c = 0; c < 4; ++c) {
						q0[c] = Quantize_NP(fa[c], 7, p0);
						e0[c] = (q0[c] << 1) | p0;
					}
					for (int p1 = 0; p1 < 2; ++p1) {
						int q1[4], e1[4];
						for (int c = 0; c < 4; ++c) {
							q1[c] = Quantize_NP(fb[c], 7, p1);
							e1[c] = (q1[c] << 1) | p1;
						}
						uint32_t const err = Assign_Mode6(rgba, e0, e1, best_err, idx);
						if (err < best_err) {
							best_err = err;
							best_p0 = p0; best_p1 = p1;
							std::memcpy(best_q0, q0, sizeof(q0));
							std::memcpy(best_q1, q1, sizeof(q1));
							std::memcpy(best_idx, idx, 16u);
							if (best_err == 0u) return;
						}
					}
				}
			};
			eval_pair(a, b);
			if (best_err > 16u) {
				// One least-squares step on exact integer indices.
				float a00 = 0.0f, a01 = 0.0f, a11 = 0.0f, r0[4] = {}, r1[4] = {};
				for (int i = 0; i < 16; ++i) {
					float const t = WEIGHTS4_F[best_idx[i]], s = 1.0f - t;
					a00 += s * s; a01 += s * t; a11 += t * t;
					for (int c = 0; c < 4; ++c) { r0[c] += s * px[i][c]; r1[c] += t * px[i][c]; }
				}
				float const det = a00 * a11 - a01 * a01;
				if (det >= 1.0e-5f) {
					float const inv = 1.0f / det;
					for (int c = 0; c < 4; ++c) {
						a[c] = std::clamp((a11 * r0[c] - a01 * r1[c]) * inv, 0.0f, 255.0f);
						b[c] = std::clamp((a00 * r1[c] - a01 * r0[c]) * inv, 0.0f, 255.0f);
					}
					eval_pair(a, b);
				}
			}
			Pack_Mode6(best_q0, best_q1, best_p0, best_p1, best_idx, out);
			return(best_err);
		}

		// Fits scalar 1D channel with `bits` endpoint bits and `levels` (4 or 8) weights.
		inline uint32_t Fit_Scalar_1D(uint8_t const vals[16], int bits, int levels, uint8_t const * weights,
			int & out_q0, int & out_q1, uint8_t out_idx[16])
		{
			uint8_t vmin = 255, vmax = 0;
			for (int i = 0; i < 16; ++i) {
				vmin = std::min(vmin, vals[i]);
				vmax = std::max(vmax, vals[i]);
			}
			int q0 = Quantize_N(float(vmin), bits);
			int q1 = Quantize_N(float(vmax), bits);
			int const max_q = (1 << bits) - 1;
			auto eval = [&](int a_q, int b_q, uint8_t id[16]) -> uint32_t {
				int const e0 = Unquantize(a_q, bits), e1 = Unquantize(b_q, bits);
				uint8_t pal[8];
				for (int k = 0; k < levels; ++k) pal[k] = Lerp_W(e0, e1, weights[k]);
				uint32_t err = 0u;
				for (int i = 0; i < 16; ++i) {
					int const v = vals[i];
					uint32_t bd = UINT32_MAX;
					uint8_t bk = 0u;
					for (int k = 0; k < levels; ++k) {
						int const d = v - int(pal[k]);
						uint32_t const dd = uint32_t(d * d);
						if (dd < bd) { bd = dd; bk = uint8_t(k); }
					}
					err += bd;
					id[i] = bk;
				}
				return(err);
			};
			uint32_t best = eval(q0, q1, out_idx);
			out_q0 = q0; out_q1 = q1;
			if (best > 0u) {
				// One least-squares refinement + +/-1 nudge.
				float a00 = 0.0f, a01 = 0.0f, a11 = 0.0f, r0 = 0.0f, r1 = 0.0f;
				for (int i = 0; i < 16; ++i) {
					float const t = float(weights[out_idx[i]]) / 64.0f, s = 1.0f - t;
					a00 += s * s; a01 += s * t; a11 += t * t;
					r0 += s * float(vals[i]); r1 += t * float(vals[i]);
				}
				float const det = a00 * a11 - a01 * a01;
				uint8_t tmp[16];
				if (det >= 1.0e-5f) {
					int const nq0 = Quantize_N(std::clamp((a11 * r0 - a01 * r1) / det, 0.0f, 255.0f), bits);
					int const nq1 = Quantize_N(std::clamp((a00 * r1 - a01 * r0) / det, 0.0f, 255.0f), bits);
					uint32_t const e = eval(nq0, nq1, tmp);
					if (e < best) { best = e; out_q0 = nq0; out_q1 = nq1; std::memcpy(out_idx, tmp, 16u); }
				}
				for (int d0 = -1; d0 <= 1 && best > 0u; ++d0) {
					int const ca = std::clamp(out_q0 + d0, 0, max_q);
					for (int d1 = -1; d1 <= 1 && best > 0u; ++d1) {
						if (d0 == 0 && d1 == 0) continue;
						int const cb = std::clamp(out_q1 + d1, 0, max_q);
						uint32_t const e = eval(ca, cb, tmp);
						if (e < best) { best = e; out_q0 = ca; out_q1 = cb; std::memcpy(out_idx, tmp, 16u); }
					}
				}
			}
			return(best);
		}

		// Fits 3-channel RGB (no P-bit) with `bits` endpoint bits and `levels` (4 or 8) weights.
		inline uint32_t Fit_Rgb_NoP(uint8_t const rgb[16][3], float const fpts[16][4], int bits, int levels,
			uint8_t const * weights, float const * weights_f, uint32_t limit, int out_q0[3], int out_q1[3], uint8_t out_idx[16])
		{
			float a[4] = {}, b[4] = {};
			Fit_Axis_LS<3>(fpts, 16, levels, weights_f, 2, a, b);
			int q0[3], q1[3], e0[3], e1[3];
			for (int c = 0; c < 3; ++c) {
				q0[c] = Quantize_N(a[c], bits);
				q1[c] = Quantize_N(b[c], bits);
				e0[c] = Unquantize(q0[c], bits);
				e1[c] = Unquantize(q1[c], bits);
			}
			auto eval = [&](int const ca[3], int const cb[3], uint32_t lim, uint8_t id[16]) -> uint32_t {
				uint8_t pal[8][3];
				for (int k = 0; k < levels; ++k) {
					int const w = weights[k];
					pal[k][0] = Lerp_W(ca[0], cb[0], w);
					pal[k][1] = Lerp_W(ca[1], cb[1], w);
					pal[k][2] = Lerp_W(ca[2], cb[2], w);
				}
				uint32_t err = 0u;
				for (int i = 0; i < 16; ++i) {
					int const r = rgb[i][0], g = rgb[i][1], bl = rgb[i][2];
					uint32_t bd = UINT32_MAX;
					uint8_t bk = 0u;
					for (int k = 0; k < levels; ++k) {
						int const dr = r - pal[k][0], dg = g - pal[k][1], db = bl - pal[k][2];
						uint32_t const d = uint32_t(dr * dr + dg * dg + db * db);
						if (d < bd) { bd = d; bk = uint8_t(k); }
					}
					err += bd;
					if (err >= lim) return(err);
					id[i] = bk;
				}
				return(err);
			};
			uint32_t best = eval(e0, e1, limit, out_idx);
			if (best >= limit) return(best);
			std::memcpy(out_q0, q0, sizeof(q0));
			std::memcpy(out_q1, q1, sizeof(q1));
			// One least-squares pass on quantized indices.
			if (best > 16u) {
				float a00 = 0.0f, a01 = 0.0f, a11 = 0.0f, r0[3] = {}, r1[3] = {};
				for (int i = 0; i < 16; ++i) {
					float const t = weights_f[out_idx[i]], s = 1.0f - t;
					a00 += s * s; a01 += s * t; a11 += t * t;
					for (int c = 0; c < 3; ++c) { r0[c] += s * fpts[i][c]; r1[c] += t * fpts[i][c]; }
				}
				float const det = a00 * a11 - a01 * a01;
				if (det >= 1.0e-5f) {
					float const inv = 1.0f / det;
					int nq0[3], nq1[3], ne0[3], ne1[3];
					for (int c = 0; c < 3; ++c) {
						nq0[c] = Quantize_N(std::clamp((a11 * r0[c] - a01 * r1[c]) * inv, 0.0f, 255.0f), bits);
						nq1[c] = Quantize_N(std::clamp((a00 * r1[c] - a01 * r0[c]) * inv, 0.0f, 255.0f), bits);
						ne0[c] = Unquantize(nq0[c], bits);
						ne1[c] = Unquantize(nq1[c], bits);
					}
					uint8_t tmp[16];
					uint32_t const e = eval(ne0, ne1, best, tmp);
					if (e < best) {
						best = e;
						std::memcpy(out_q0, nq0, sizeof(nq0));
						std::memcpy(out_q1, nq1, sizeof(nq1));
						std::memcpy(out_idx, tmp, 16u);
					}
				}
			}
			return(best);
		}

		// Tries Mode 5 (7-bit RGB + 8-bit A, 2+2 indices) and Mode 4 (5-bit RGB + 6-bit A, 2+3 / 3+2 indices).
		// Rotation 0 (separate Alpha from RGB) solves almost all premultiplied-alpha edges; extra rotations run only if error stays high.
		inline void Try_Modes45(uint8_t const rgba[64], uint8_t best_out[16], uint32_t & best_err, int max_rot = 2, uint32_t stop_err = 96u)
		{
			for (int rot = 0; rot < max_rot && best_err > 0u; ++rot) {
				if (rot > 0 && best_err <= stop_err) {
					break;
				}
				uint8_t rgb[16][3], alpha[16];
				float fpts[16][4];
				for (int i = 0; i < 16; ++i) {
					uint8_t r = rgba[i * 4 + 0], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2], a = rgba[i * 4 + 3];
					if (rot == 1) std::swap(a, r);
					else if (rot == 2) std::swap(a, g);
					else if (rot == 3) std::swap(a, b);
					rgb[i][0] = r; rgb[i][1] = g; rgb[i][2] = b;
					alpha[i] = a;
					fpts[i][0] = float(r); fpts[i][1] = float(g); fpts[i][2] = float(b); fpts[i][3] = 0.0f;
				}

				// Mode 5: 7-bit RGB (2-bit idx), 8-bit A (2-bit idx).
				{
					int aq0 = 0, aq1 = 0;
					uint8_t aidx[16];
					uint32_t const aerr = Fit_Scalar_1D(alpha, 8, 4, WEIGHTS2, aq0, aq1, aidx);
					if (aerr < best_err) {
						int cq0[3], cq1[3];
						uint8_t cidx[16];
						uint32_t const cerr = Fit_Rgb_NoP(rgb, fpts, 7, 4, WEIGHTS2, WEIGHTS2_F, best_err - aerr, cq0, cq1, cidx);
						if (aerr + cerr < best_err) {
							best_err = aerr + cerr;
							if ((cidx[0] & 2u) != 0u) {
								for (int c = 0; c < 3; ++c) std::swap(cq0[c], cq1[c]);
								for (int i = 0; i < 16; ++i) cidx[i] = uint8_t(3u - cidx[i]);
							}
							if ((aidx[0] & 2u) != 0u) {
								std::swap(aq0, aq1);
								for (int i = 0; i < 16; ++i) aidx[i] = uint8_t(3u - aidx[i]);
							}
							BitWriter bw;
							bw.Write(0x20u, 6);
							bw.Write(uint32_t(rot), 2);
							for (int c = 0; c < 3; ++c) { bw.Write(uint32_t(cq0[c]), 7); bw.Write(uint32_t(cq1[c]), 7); }
							bw.Write(uint32_t(aq0), 8); bw.Write(uint32_t(aq1), 8);
							for (int i = 0; i < 16; ++i) bw.Write(cidx[i], i == 0 ? 1 : 2);
							for (int i = 0; i < 16; ++i) bw.Write(aidx[i], i == 0 ? 1 : 2);
							bw.Store(best_out);
						}
					}
				}

				// Mode 4: idx_sel=1 gives 3-bit RGB (8 levels) + 2-bit A (4 levels); idx_sel=0 gives 2-bit RGB + 3-bit A.
				for (int idx_sel = 1; idx_sel >= 0 && best_err > 0u; --idx_sel) {
					int const c_levels = idx_sel ? 8 : 4;
					int const a_levels = idx_sel ? 4 : 8;
					uint8_t const * const cw = idx_sel ? WEIGHTS3 : WEIGHTS2;
					float const * const cwf = idx_sel ? WEIGHTS3_F : WEIGHTS2_F;
					uint8_t const * const aw = idx_sel ? WEIGHTS2 : WEIGHTS3;
					int aq0 = 0, aq1 = 0;
					uint8_t aidx[16];
					uint32_t const aerr = Fit_Scalar_1D(alpha, 6, a_levels, aw, aq0, aq1, aidx);
					if (aerr < best_err) {
						int cq0[3], cq1[3];
						uint8_t cidx[16];
						uint32_t const cerr = Fit_Rgb_NoP(rgb, fpts, 5, c_levels, cw, cwf, best_err - aerr, cq0, cq1, cidx);
						if (aerr + cerr < best_err) {
							best_err = aerr + cerr;
							uint8_t const c_msb = uint8_t(c_levels >> 1);
							uint8_t const a_msb = uint8_t(a_levels >> 1);
							if ((cidx[0] & c_msb) != 0u) {
								for (int c = 0; c < 3; ++c) std::swap(cq0[c], cq1[c]);
								for (int i = 0; i < 16; ++i) cidx[i] = uint8_t((c_levels - 1) - cidx[i]);
							}
							if ((aidx[0] & a_msb) != 0u) {
								std::swap(aq0, aq1);
								for (int i = 0; i < 16; ++i) aidx[i] = uint8_t((a_levels - 1) - aidx[i]);
							}
							BitWriter bw;
							bw.Write(0x10u, 5);
							bw.Write(uint32_t(rot), 2);
							bw.Write(uint32_t(idx_sel), 1);
							for (int c = 0; c < 3; ++c) { bw.Write(uint32_t(cq0[c]), 5); bw.Write(uint32_t(cq1[c]), 5); }
							bw.Write(uint32_t(aq0), 6); bw.Write(uint32_t(aq1), 6);
							// Plane 0 (2-bit indices) always precedes plane 1 (3-bit indices).
							uint8_t const * const p0_idx = idx_sel ? aidx : cidx;
							uint8_t const * const p1_idx = idx_sel ? cidx : aidx;
							for (int i = 0; i < 16; ++i) bw.Write(p0_idx[i], i == 0 ? 1 : 2);
							for (int i = 0; i < 16; ++i) bw.Write(p1_idx[i], i == 0 ? 2 : 3);
							bw.Store(best_out);
						}
					}
				}
			}
		}

		// Ranks the 64 2-subset partitions by minimum within-subset variance, returning top K indices.
		template<int DIM, int K>
		inline void Top_Partitions(float const px[16][4], int out_parts[K])
		{
			float tot[4] = {};
			for (int i = 0; i < 16; ++i) {
				for (int c = 0; c < DIM; ++c) tot[c] += px[i][c];
			}
			float best_scores[K];
			for (int k = 0; k < K; ++k) { best_scores[k] = -1.0f; out_parts[k] = k; }
			for (int p = 0; p < 64; ++p) {
				uint16_t const mask = PART2[p];
				float s1[4] = {};
				int n1 = 0;
				for (int i = 0; i < 16; ++i) {
					if ((mask >> i) & 1u) {
						for (int c = 0; c < DIM; ++c) s1[c] += px[i][c];
						++n1;
					}
				}
				int const n0 = 16 - n1;
				float d0 = 0.0f, d1 = 0.0f;
				for (int c = 0; c < DIM; ++c) {
					float const s0c = tot[c] - s1[c];
					d0 += s0c * s0c;
					d1 += s1[c] * s1[c];
				}
				float const score = d0 / float(n0) + d1 / float(n1);
				if (score > best_scores[K - 1]) {
					int at = K - 1;
					while (at > 0 && score > best_scores[at - 1]) {
						best_scores[at] = best_scores[at - 1];
						out_parts[at] = out_parts[at - 1];
						--at;
					}
					best_scores[at] = score;
					out_parts[at] = p;
				}
			}
		}

		// Fits one subset of a 2-subset mode (DIM=4 Mode 7: 5+1 bits 2-bit idx; DIM=3 Mode 1: 6+1 shared P 3-bit idx; DIM=3 Mode 3: 7+1 bits 2-bit idx).
		template<int DIM>
		inline uint32_t Fit_Subset(uint8_t const rgba[64], float const px[16][4], uint8_t const members[16], int n,
			int bits, bool shared_p, int levels, uint8_t const * weights, float const * weights_f, uint32_t limit,
			int out_q0[4], int out_q1[4], int & out_p0, int & out_p1, uint8_t out_idx[16])
		{
			float sub_f[16][4];
			for (int i = 0; i < n; ++i) {
				std::memcpy(sub_f[i], px[members[i]], 16u);
			}
			float fa[4] = {}, fb[4] = {};
			Fit_Axis_LS<DIM>(sub_f, n, levels, weights_f, 1, fa, fb);

			uint32_t best_err = limit;
			uint8_t tmp_idx[16];
			int const p_combos = shared_p ? 2 : 4;
			for (int pc = 0; pc < p_combos; ++pc) {
				int const p0 = pc & 1;
				int const p1 = shared_p ? p0 : ((pc >> 1) & 1);
				int q0[4] = {}, q1[4] = {}, e0[4] = {}, e1[4] = {};
				for (int c = 0; c < DIM; ++c) {
					q0[c] = Quantize_NP(fa[c], bits, p0);
					q1[c] = Quantize_NP(fb[c], bits, p1);
					e0[c] = Unquantize((q0[c] << 1) | p0, bits + 1);
					e1[c] = Unquantize((q1[c] << 1) | p1, bits + 1);
				}
				uint8_t pal[8][4];
				for (int k = 0; k < levels; ++k) {
					int const w = weights[k];
					for (int c = 0; c < DIM; ++c) pal[k][c] = Lerp_W(e0[c], e1[c], w);
				}
				uint32_t err = 0u;
				for (int i = 0; i < n; ++i) {
					uint8_t const * const s = rgba + members[i] * 4;
					uint32_t bd = UINT32_MAX;
					uint8_t bk = 0u;
					for (int k = 0; k < levels; ++k) {
						uint32_t d = 0u;
						for (int c = 0; c < DIM; ++c) {
							int const dc = int(s[c]) - int(pal[k][c]);
							d += uint32_t(dc * dc);
						}
						if (d < bd) { bd = d; bk = uint8_t(k); }
					}
					err += bd;
					if (err >= best_err) break;
					tmp_idx[i] = bk;
				}
				if (err < best_err) {
					best_err = err;
					out_p0 = p0; out_p1 = p1;
					std::memcpy(out_q0, q0, sizeof(q0));
					std::memcpy(out_q1, q1, sizeof(q1));
					for (int i = 0; i < n; ++i) out_idx[members[i]] = tmp_idx[i];
					if (best_err == 0u) break;
				}
			}
			return(best_err);
		}

		// Mode 7: 2 subsets, 5-bit RGBA + unique P-bit, 2-bit indices.
		inline void Try_Mode7(uint8_t const rgba[64], float const px[16][4], uint8_t best_out[16], uint32_t & best_err)
		{
			int parts[4];
			Top_Partitions<4, 4>(px, parts);
			for (int pi = 0; pi < 4 && best_err > 0u; ++pi) {
				int const part = parts[pi];
				uint16_t const mask = PART2[part];
				uint8_t mem[2][16];
				int cnt[2] = {};
				for (int i = 0; i < 16; ++i) {
					int const s = (mask >> i) & 1u;
					mem[s][cnt[s]++] = uint8_t(i);
				}
				int q0[2][4], q1[2][4], p0[2] = {}, p1[2] = {};
				uint8_t idx[16] = {};
				uint32_t const e0 = Fit_Subset<4>(rgba, px, mem[0], cnt[0], 5, false, 4, WEIGHTS2, WEIGHTS2_F, best_err, q0[0], q1[0], p0[0], p1[0], idx);
				if (e0 >= best_err) continue;
				uint32_t const e1 = Fit_Subset<4>(rgba, px, mem[1], cnt[1], 5, false, 4, WEIGHTS2, WEIGHTS2_F, best_err - e0, q0[1], q1[1], p0[1], p1[1], idx);
				if (e0 + e1 >= best_err) continue;

				best_err = e0 + e1;
				int const anchors[2] = { 0, int(PART2_ANCHOR[part]) };
				for (int s = 0; s < 2; ++s) {
					if ((idx[anchors[s]] & 2u) != 0u) {
						for (int c = 0; c < 4; ++c) std::swap(q0[s][c], q1[s][c]);
						std::swap(p0[s], p1[s]);
						for (int i = 0; i < cnt[s]; ++i) idx[mem[s][i]] = uint8_t(3u - idx[mem[s][i]]);
					}
				}
				BitWriter bw;
				bw.Write(0x80u, 8);
				bw.Write(uint32_t(part), 6);
				for (int c = 0; c < 4; ++c) {
					for (int s = 0; s < 2; ++s) {
						bw.Write(uint32_t(q0[s][c]), 5);
						bw.Write(uint32_t(q1[s][c]), 5);
					}
				}
				for (int s = 0; s < 2; ++s) {
					bw.Write(uint32_t(p0[s]), 1);
					bw.Write(uint32_t(p1[s]), 1);
				}
				for (int i = 0; i < 16; ++i) {
					int const is_a = (i == 0 || i == anchors[1]) ? 1 : 0;
					bw.Write(idx[i], 2 - is_a);
				}
				bw.Store(best_out);
			}
		}

		// Mode 1 (6+1 shared P, 3-bit idx) and Mode 3 (7+1 unique P, 2-bit idx) for fully opaque (A == 255) blocks.
		inline void Try_Modes13_Opaque(uint8_t const rgba[64], float const px[16][4], uint8_t best_out[16], uint32_t & best_err)
		{
			int parts[4];
			Top_Partitions<3, 4>(px, parts);
			for (int pi = 0; pi < 4 && best_err > 0u; ++pi) {
				int const part = parts[pi];
				uint16_t const mask = PART2[part];
				uint8_t mem[2][16];
				int cnt[2] = {};
				for (int i = 0; i < 16; ++i) {
					int const s = (mask >> i) & 1u;
					mem[s][cnt[s]++] = uint8_t(i);
				}
				int const anchors[2] = { 0, int(PART2_ANCHOR[part]) };

				// Mode 1: 6-bit RGB + shared P, 3-bit indices.
				{
					int q0[2][4], q1[2][4], p0[2] = {}, p1[2] = {};
					uint8_t idx[16] = {};
					uint32_t const e0 = Fit_Subset<3>(rgba, px, mem[0], cnt[0], 6, true, 8, WEIGHTS3, WEIGHTS3_F, best_err, q0[0], q1[0], p0[0], p1[0], idx);
					if (e0 < best_err) {
						uint32_t const e1 = Fit_Subset<3>(rgba, px, mem[1], cnt[1], 6, true, 8, WEIGHTS3, WEIGHTS3_F, best_err - e0, q0[1], q1[1], p0[1], p1[1], idx);
						if (e0 + e1 < best_err) {
							best_err = e0 + e1;
							for (int s = 0; s < 2; ++s) {
								if ((idx[anchors[s]] & 4u) != 0u) {
									for (int c = 0; c < 3; ++c) std::swap(q0[s][c], q1[s][c]);
									for (int i = 0; i < cnt[s]; ++i) idx[mem[s][i]] = uint8_t(7u - idx[mem[s][i]]);
								}
							}
							BitWriter bw;
							bw.Write(0x02u, 2);
							bw.Write(uint32_t(part), 6);
							for (int c = 0; c < 3; ++c) {
								for (int s = 0; s < 2; ++s) {
									bw.Write(uint32_t(q0[s][c]), 6);
									bw.Write(uint32_t(q1[s][c]), 6);
								}
							}
							bw.Write(uint32_t(p0[0]), 1);
							bw.Write(uint32_t(p0[1]), 1);
							for (int i = 0; i < 16; ++i) {
								int const is_a = (i == 0 || i == anchors[1]) ? 1 : 0;
								bw.Write(idx[i], 3 - is_a);
							}
							bw.Store(best_out);
						}
					}
				}

				// Mode 3: 7-bit RGB + unique P, 2-bit indices.
				if (best_err > 0u) {
					int q0[2][4], q1[2][4], p0[2] = {}, p1[2] = {};
					uint8_t idx[16] = {};
					uint32_t const e0 = Fit_Subset<3>(rgba, px, mem[0], cnt[0], 7, false, 4, WEIGHTS2, WEIGHTS2_F, best_err, q0[0], q1[0], p0[0], p1[0], idx);
					if (e0 < best_err) {
						uint32_t const e1 = Fit_Subset<3>(rgba, px, mem[1], cnt[1], 7, false, 4, WEIGHTS2, WEIGHTS2_F, best_err - e0, q0[1], q1[1], p0[1], p1[1], idx);
						if (e0 + e1 < best_err) {
							best_err = e0 + e1;
							for (int s = 0; s < 2; ++s) {
								if ((idx[anchors[s]] & 2u) != 0u) {
									for (int c = 0; c < 3; ++c) std::swap(q0[s][c], q1[s][c]);
									std::swap(p0[s], p1[s]);
									for (int i = 0; i < cnt[s]; ++i) idx[mem[s][i]] = uint8_t(3u - idx[mem[s][i]]);
								}
							}
							BitWriter bw;
							bw.Write(0x08u, 4);
							bw.Write(uint32_t(part), 6);
							for (int c = 0; c < 3; ++c) {
								for (int s = 0; s < 2; ++s) {
									bw.Write(uint32_t(q0[s][c]), 7);
									bw.Write(uint32_t(q1[s][c]), 7);
								}
							}
							for (int s = 0; s < 2; ++s) {
								bw.Write(uint32_t(p0[s]), 1);
								bw.Write(uint32_t(p1[s]), 1);
							}
							for (int i = 0; i < 16; ++i) {
								int const is_a = (i == 0 || i == anchors[1]) ? 1 : 0;
								bw.Write(idx[i], 2 - is_a);
							}
							bw.Store(best_out);
						}
					}
				}
			}
		}
	}

	// Encodes a single 4x4 RGBA8 block (64 bytes, row-major) into BC7 (16 bytes).
	// Returns the exact sum of squared errors across all 16 pixels and all 4 channels.
	// When `fast` is true (smooth light cells and coarse tail mips), skips extra rotations and 2-subset searches.
	inline uint32_t Encode_Block(uint8_t const rgba[64], uint8_t out[16], bool fast = false)
	{
		uint32_t p0_val;
		std::memcpy(&p0_val, rgba, 4u);
		bool constant = true;
		bool all_opaque = (rgba[3] == 255u);
		for (int i = 1; i < 16; ++i) {
			uint32_t v;
			std::memcpy(&v, rgba + i * 4, 4u);
			if (v != p0_val) constant = false;
			if (rgba[i * 4 + 3] != 255u) all_opaque = false;
		}
		if (constant) {
			if (p0_val == 0u) {
				std::memset(out, 0, 16u);
				out[0] = 0x40u;
				return(0u);
			}
			int const c0[4] = { rgba[0], rgba[1], rgba[2], rgba[3] };
			int const lsb0 = c0[0] & 1;
			if ((c0[1] & 1) == lsb0 && (c0[2] & 1) == lsb0 && (c0[3] & 1) == lsb0) {
				int q[4] = { c0[0] >> 1, c0[1] >> 1, c0[2] >> 1, c0[3] >> 1 };
				uint8_t const z[16] = {};
				Detail::Pack_Mode6(q, q, lsb0, lsb0, z, out);
				return(0u);
			}
			// Index 5 (w=21/64) reproduces every value 0..254 with P=(0,1) and 1..255 with P=(1,0) exactly.
			int best_q0[4] = {}, best_q1[4] = {}, best_p0 = 0, best_p1 = 1;
			uint32_t best_err = UINT32_MAX;
			for (int mode = 0; mode < 2; ++mode) {
				int const p0 = mode, p1 = 1 - mode;
				int q0[4], q1[4];
				uint32_t err1 = 0u;
				for (int c = 0; c < 4; ++c) {
					int const v = c0[c];
					int e0, e1;
					if (p0 == 0) {
						e0 = ((v & 1) == 0) ? v : (v < 255 ? v - 1 : 254);
						e1 = ((v & 1) == 0) ? v + 1 : (v < 255 ? v + 2 : 255);
					} else {
						e0 = ((v & 1) != 0) ? v : (v > 0 ? v + 1 : 1);
						e1 = ((v & 1) != 0) ? v - 1 : (v > 0 ? v - 2 : 0);
					}
					q0[c] = e0 >> 1; q1[c] = e1 >> 1;
					int const d = int(Lerp_W(e0, e1, WEIGHTS4[5])) - v;
					err1 += uint32_t(d * d);
				}
				if (err1 * 16u < best_err) {
					best_err = err1 * 16u;
					best_p0 = p0; best_p1 = p1;
					std::memcpy(best_q0, q0, sizeof(q0));
					std::memcpy(best_q1, q1, sizeof(q1));
				}
			}
			uint8_t idx5[16];
			std::memset(idx5, 5, 16u);
			Detail::Pack_Mode6(best_q0, best_q1, best_p0, best_p1, idx5, out);
			return(best_err);
		}

		float px[16][4];
		for (int i = 0; i < 16; ++i) {
			px[i][0] = float(rgba[i * 4 + 0]);
			px[i][1] = float(rgba[i * 4 + 1]);
			px[i][2] = float(rgba[i * 4 + 2]);
			px[i][3] = float(rgba[i * 4 + 3]);
		}

		uint32_t best_err = Detail::Try_Mode6(rgba, px, out);
		if (best_err <= (fast ? 128u : 48u)) {
			return(best_err);
		}
		Detail::Try_Modes45(rgba, out, best_err, fast ? 1 : 2, fast ? 256u : 96u);
		if (fast || best_err <= 96u) {
			return(best_err);
		}
		if (all_opaque) {
			Detail::Try_Modes13_Opaque(rgba, px, out, best_err);
		} else {
			Detail::Try_Mode7(rgba, px, out, best_err);
		}
		return(best_err);
	}

	inline size_t Mip_Bytes(int w, int h)
	{
		size_t const bw = size_t((std::max(1, w) + 3) / 4);
		size_t const bh = size_t((std::max(1, h) + 3) / 4);
		return(bw * bh * 16u);
	}

	inline size_t Chain_Bytes(int width, int height)
	{
		size_t total = 0u;
		for (int w = width, h = height;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
			total += Mip_Bytes(w, h);
			if (w == 1 && h == 1) {
				break;
			}
		}
		return(total);
	}

	// Encodes one RGBA8 mip (w x h, tightly packed) into BC7 blocks (ceil(w/4) * ceil(h/4) * 16 bytes).
	// Edge blocks of non-multiple-of-4 mips clamp coordinates to the mip's border.
	inline void Encode_Mip(uint8_t const * rgba, int w, int h, uint8_t * out,
		uint64_t * sum_sq = nullptr, uint32_t * worst_block_sq = nullptr, bool fast = false)
	{
		int const bw = (w + 3) / 4;
		int const bh = (h + 3) / 4;
		uint64_t total_sq = 0u;
		uint32_t worst = 0u;
		uint8_t tile[64];
		for (int by = 0; by < bh; ++by) {
			int const y0 = by * 4;
			bool const full_y = (y0 + 4 <= h);
			for (int bx = 0; bx < bw; ++bx) {
				int const x0 = bx * 4;
				bool const full_x = (x0 + 4 <= w);
				if (full_x && full_y) {
					for (int r = 0; r < 4; ++r) {
						std::memcpy(tile + r * 16, rgba + (size_t(y0 + r) * size_t(w) + size_t(x0)) * 4u, 16u);
					}
					uint32_t const err = Encode_Block(tile, out + (size_t(by) * size_t(bw) + size_t(bx)) * 16u, fast);
					total_sq += err;
					worst = std::max(worst, err);
				} else {
					for (int r = 0; r < 4; ++r) {
						int const sy = std::min(y0 + r, h - 1);
						for (int c = 0; c < 4; ++c) {
							int const sx = std::min(x0 + c, w - 1);
							std::memcpy(tile + (r * 4 + c) * 4, rgba + (size_t(sy) * size_t(w) + size_t(sx)) * 4u, 4u);
						}
					}
					uint8_t * const dst = out + (size_t(by) * size_t(bw) + size_t(bx)) * 16u;
					Encode_Block(tile, dst, fast);
					if (sum_sq != nullptr || worst_block_sq != nullptr) {
						uint8_t dec[64];
						Decode_Block(dst, dec);
						uint32_t err = 0u;
						for (int r = 0; r < 4 && y0 + r < h; ++r) {
							for (int c = 0; c < 4 && x0 + c < w; ++c) {
								int const at = (r * 4 + c) * 4;
								for (int ch = 0; ch < 4; ++ch) {
									int const d = int(tile[at + ch]) - int(dec[at + ch]);
									err += uint32_t(d * d);
								}
							}
						}
						total_sq += err;
						worst = std::max(worst, err);
					}
				}
			}
		}
		if (sum_sq != nullptr) {
			*sum_sq = total_sq;
		}
		if (worst_block_sq != nullptr) {
			*worst_block_sq = worst;
		}
	}

	inline double Psnr(uint64_t sum_sq, size_t texels)
	{
		if (sum_sq == 0u || texels == 0u) {
			return(99.99);
		}
		double const mse = double(sum_sq) / (double(texels) * 4.0);
		return(10.0 * std::log10((255.0 * 255.0) / mse));
	}
}
