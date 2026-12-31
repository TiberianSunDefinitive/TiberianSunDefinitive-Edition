/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Offline converter of ground sheets (hdterrain.h 'THDG') from version 1 (RGBA8) to version 2 (BC7 colour, BC4 height).
//   ground_compress IN.hdg OUT.hdg [threads]     converts, then checks what it wrote
//   ground_compress --check ORIGINAL.hdg PACKED.hdg
// The check decodes every block of the written file with a decoder of its own and prints each sheet's errors; a sheet
// past the bounds below fails the file, which is then removed.

#include "../../code/hdterrain.h"

#include <immintrin.h>

#include <atomic>
#include <cfloat>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;

namespace {

constexpr double COLOUR_DB_LEAST = 36.0;
constexpr double HEIGHT_MEAN_MOST = 4.0;

constexpr int W4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };
constexpr int W3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };

// The two-part shapes of BC7: a bit for each pixel of the second part, and the pixel of it whose index lacks its high bit.
constexpr uint16_t SHAPES[64] = {
	0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80,
	0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
	0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE,
	0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
	0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A,
	0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
	0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C,
	0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22,
};
constexpr uint8_t ANCHORS[64] = {
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
	15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6,
	6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15,
};


// ---- colour: BC7 modes 6 (one line of 16 colours) and 1 (two lines of 8), which between them hold any opaque ground.

struct Pixels			// The pixels of a block that share a line of colours; the places past Count repeat the first and count for nothing.
{
	alignas(32) int16_t C[3][16];
	alignas(32) int16_t Counts[16];		// -1 where a pixel counts.
	int At[16];
	int Count = 0;

	void Add(int at, uint8_t const * rgb)
	{
		for (int c = 0; c < 3; ++c) {
			C[c][Count] = rgb[c];
		}
		At[Count++] = at;
	}
	void Close(void)
	{
		for (int i = 0; i < 16; ++i) {
			Counts[i] = (i < Count) ? -1 : 0;
			for (int c = 0; c < 3 && i >= Count; ++c) {
				C[c][i] = C[c][0];
			}
		}
	}
};

struct Line				// Two end points as they are stored, and what they come to.
{
	int End[2][3] = {};
	int P[2] = {};
	uint8_t Index[16] = {};
	int Error = INT_MAX;
};

template<int COLOURS>	// 16: mode 6, 7 bits and a low bit for each end; 8: mode 1, 6 bits and one low bit for both.
struct Mode
{
	static constexpr int TOP = (COLOURS == 16) ? 127 : 63;
	static constexpr int const * WEIGHTS = (COLOURS == 16) ? W4 : W3;

	static int Widen(int v, int p)
	{
		int const w = v * 2 + p;
		return (COLOURS == 16) ? w : ((w << 1) | (w >> 6));
	}

	static int Nearest(float v, int p)
	{
		int const guess = std::clamp(int(v * float(TOP) / 255.0f), 0, TOP);
		int best = guess;
		for (int g = std::max(guess - 1, 0); g <= std::min(guess + 1, TOP); ++g) {
			if (std::fabs(float(Widen(g, p)) - v) < std::fabs(float(Widen(best, p)) - v)) {
				best = g;
			}
		}
		return best;
	}

	static void Measure(Pixels const & px, Line & line)
	{
		__m256i const r = _mm256_load_si256(reinterpret_cast<__m256i const *>(px.C[0]));
		__m256i const g = _mm256_load_si256(reinterpret_cast<__m256i const *>(px.C[1]));
		__m256i const b = _mm256_load_si256(reinterpret_cast<__m256i const *>(px.C[2]));
		__m256i const none = _mm256_setzero_si256();
		__m256i best_lo = _mm256_set1_epi32(INT_MAX);
		__m256i best_hi = best_lo;
		__m256i at_lo = none;
		__m256i at_hi = none;
		int ends[2][3];
		for (int c = 0; c < 3; ++c) {
			ends[0][c] = Widen(line.End[0][c], line.P[0]);
			ends[1][c] = Widen(line.End[1][c], line.P[1]);
		}
		for (int k = 0; k < COLOURS; ++k) {
			int const w = WEIGHTS[k];
			__m256i const dr = _mm256_sub_epi16(r, _mm256_set1_epi16(int16_t(((64 - w) * ends[0][0] + w * ends[1][0] + 32) >> 6)));
			__m256i const dg = _mm256_sub_epi16(g, _mm256_set1_epi16(int16_t(((64 - w) * ends[0][1] + w * ends[1][1] + 32) >> 6)));
			__m256i const db = _mm256_sub_epi16(b, _mm256_set1_epi16(int16_t(((64 - w) * ends[0][2] + w * ends[1][2] + 32) >> 6)));
			__m256i const rg_lo = _mm256_unpacklo_epi16(dr, dg);
			__m256i const rg_hi = _mm256_unpackhi_epi16(dr, dg);
			__m256i const b_lo = _mm256_unpacklo_epi16(db, none);
			__m256i const b_hi = _mm256_unpackhi_epi16(db, none);
			__m256i const e_lo = _mm256_add_epi32(_mm256_madd_epi16(rg_lo, rg_lo), _mm256_madd_epi16(b_lo, b_lo));
			__m256i const e_hi = _mm256_add_epi32(_mm256_madd_epi16(rg_hi, rg_hi), _mm256_madd_epi16(b_hi, b_hi));
			__m256i const k8 = _mm256_set1_epi32(k);
			at_lo = _mm256_blendv_epi8(at_lo, k8, _mm256_cmpgt_epi32(best_lo, e_lo));
			at_hi = _mm256_blendv_epi8(at_hi, k8, _mm256_cmpgt_epi32(best_hi, e_hi));
			best_lo = _mm256_min_epi32(best_lo, e_lo);
			best_hi = _mm256_min_epi32(best_hi, e_hi);
		}
		__m256i const counts = _mm256_load_si256(reinterpret_cast<__m256i const *>(px.Counts));
		__m256i sum = _mm256_add_epi32(_mm256_and_si256(best_lo, _mm256_unpacklo_epi16(counts, counts)), _mm256_and_si256(best_hi, _mm256_unpackhi_epi16(counts, counts)));
		alignas(32) int part[8];
		_mm256_store_si256(reinterpret_cast<__m256i *>(part), sum);
		line.Error = part[0] + part[1] + part[2] + part[3] + part[4] + part[5] + part[6] + part[7];
		_mm256_store_si256(reinterpret_cast<__m256i *>(part), at_lo);
		for (int i = 0; i < 8; ++i) {
			line.Index[(i & 3) + (i & 4) * 2] = uint8_t(part[i]);
		}
		_mm256_store_si256(reinterpret_cast<__m256i *>(part), at_hi);
		for (int i = 0; i < 8; ++i) {
			line.Index[4 + (i & 3) + (i & 4) * 2] = uint8_t(part[i]);
		}
	}

	// The best line there is for the pixels, from the longest axis of their colours: ends fitted to the indices, then moved a step at a time.
	static Line Fit(Pixels const & px)
	{
		float mean[3] = {};
		float axis[3];
		float ends[2][3];
		for (int c = 0; c < 3; ++c) {
			for (int i = 0; i < px.Count; ++i) {
				mean[c] += float(px.C[c][i]);
			}
			mean[c] /= float(px.Count);
		}
		float cov[3][3] = {};
		for (int i = 0; i < px.Count; ++i) {
			for (int a = 0; a < 3; ++a) {
				for (int b = 0; b < 3; ++b) {
					cov[a][b] += (float(px.C[a][i]) - mean[a]) * (float(px.C[b][i]) - mean[b]);
				}
			}
		}
		int const lead = (cov[0][0] >= cov[1][1] && cov[0][0] >= cov[2][2]) ? 0 : ((cov[1][1] >= cov[2][2]) ? 1 : 2);
		for (int c = 0; c < 3; ++c) {
			axis[c] = cov[lead][c];
		}
		for (int round = 0; round < 8; ++round) {
			float next[3];
			for (int c = 0; c < 3; ++c) {
				next[c] = cov[c][0] * axis[0] + cov[c][1] * axis[1] + cov[c][2] * axis[2];
			}
			float const size = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2]);
			for (int c = 0; c < 3; ++c) {
				axis[c] = (size > 1.0e-6f) ? next[c] / size : 0.0f;
			}
		}
		float low = FLT_MAX;
		float high = -FLT_MAX;
		for (int i = 0; i < px.Count; ++i) {
			float const t = (float(px.C[0][i]) - mean[0]) * axis[0] + (float(px.C[1][i]) - mean[1]) * axis[1] + (float(px.C[2][i]) - mean[2]) * axis[2];
			low = std::min(low, t);
			high = std::max(high, t);
		}
		for (int c = 0; c < 3; ++c) {
			ends[0][c] = std::clamp(mean[c] + low * axis[c], 0.0f, 255.0f);
			ends[1][c] = std::clamp(mean[c] + high * axis[c], 0.0f, 255.0f);
		}

		Line best;
		for (int round = 0; round < 4; ++round) {
			int const before = best.Error;
			for (int p = 0; p < ((COLOURS == 16) ? 4 : 2); ++p) {
				Line line;
				line.P[0] = p & 1;
				line.P[1] = (COLOURS == 16) ? (p >> 1) : (p & 1);
				for (int c = 0; c < 3; ++c) {
					line.End[0][c] = Nearest(ends[0][c], line.P[0]);
					line.End[1][c] = Nearest(ends[1][c], line.P[1]);
				}
				Measure(px, line);
				if (line.Error < best.Error) {
					best = line;
				}
			}
			if (best.Error == 0 || best.Error >= before) {
				break;
			}
			float aa = 0.0f;
			float ab = 0.0f;
			float bb = 0.0f;
			float a_sum[3] = {};
			float b_sum[3] = {};
			for (int i = 0; i < px.Count; ++i) {
				float const b = float(WEIGHTS[best.Index[i]]) / 64.0f;
				float const a = 1.0f - b;
				aa += a * a;
				ab += a * b;
				bb += b * b;
				for (int c = 0; c < 3; ++c) {
					a_sum[c] += a * float(px.C[c][i]);
					b_sum[c] += b * float(px.C[c][i]);
				}
			}
			float const det = aa * bb - ab * ab;
			if (det < 1.0e-5f) {
				break;
			}
			for (int c = 0; c < 3; ++c) {
				ends[0][c] = std::clamp((bb * a_sum[c] - ab * b_sum[c]) / det, 0.0f, 255.0f);
				ends[1][c] = std::clamp((aa * b_sum[c] - ab * a_sum[c]) / det, 0.0f, 255.0f);
			}
		}

		for (int round = 0; round < 6 && best.Error > 0; ++round) {
			int const before = best.Error;
			for (int k = 0; k < 6; ++k) {
				for (int step = -1; step <= 1; step += 2) {
					Line line = best;
					int & v = line.End[k / 3][k % 3];
					v += step;
					if (v < 0 || v > TOP) {
						continue;
					}
					Measure(px, line);
					if (line.Error < best.Error) {
						best = line;
					}
				}
			}
			if (best.Error == before) {
				break;
			}
		}
		return best;
	}
};

struct Bits
{
	uint8_t * Out;
	int At = 0;

	void Put(uint32_t v, int count)
	{
		for (int i = 0; i < count; ++i, ++At) {
			Out[At >> 3] = uint8_t(Out[At >> 3] | (((v >> i) & 1u) << (At & 7)));
		}
	}
};

// Turns a line round where the index of that pixel would need its high bit, which is not stored.
void Turn(Line & line, int anchor, int colours)
{
	if (line.Index[anchor] < colours / 2) {
		return;
	}
	std::swap(line.P[0], line.P[1]);
	for (int c = 0; c < 3; ++c) {
		std::swap(line.End[0][c], line.End[1][c]);
	}
	for (uint8_t & i : line.Index) {
		i = uint8_t(colours - 1 - i);
	}
}

// How far the pixels of a part lie from their best line, from the sums of 1, r, g, b and their products over it.
float Off_Line(float const * s)
{
	if (s[0] < 2.5f) {
		return 0.0f;
	}
	float const n = 1.0f / s[0];
	float const xx = s[4] - s[1] * s[1] * n;
	float const xy = s[5] - s[1] * s[2] * n;
	float const xz = s[6] - s[1] * s[3] * n;
	float const yy = s[7] - s[2] * s[2] * n;
	float const yz = s[8] - s[2] * s[3] * n;
	float const zz = s[9] - s[3] * s[3] * n;
	float a[3] = { xx + 1.0e-3f, xy + 1.1e-3f, xz + 0.9e-3f };
	float const most = std::max(xx, std::max(yy, zz));
	if (most == yy) {
		a[0] = xy; a[1] = yy + 1.0e-3f; a[2] = yz;
	} else if (most == zz) {
		a[0] = xz; a[1] = yz; a[2] = zz + 1.0e-3f;
	}
	float value = 0.0f;
	for (int round = 0; round < 4; ++round) {
		float const size = 1.0f / std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
		float const u[3] = { a[0] * size, a[1] * size, a[2] * size };
		a[0] = xx * u[0] + xy * u[1] + xz * u[2];
		a[1] = xy * u[0] + yy * u[1] + yz * u[2];
		a[2] = xz * u[0] + yz * u[1] + zz * u[2] + 1.0e-9f;
		value = a[0] * u[0] + a[1] * u[1] + a[2] * u[2];
	}
	return std::max(xx + yy + zz - value, 0.0f);
}

constexpr int SHAPES_TRIED = 12;

void Pack_Colour(uint8_t const (&rgb)[16][3], uint8_t * out)
{
	std::memset(out, 0, HdTerrain::BC7_BLOCK_BYTES);
	Pixels all;
	for (int i = 0; i < 16; ++i) {
		all.Add(i, rgb[i]);
	}
	all.Close();
	Line one = Mode<16>::Fit(all);

	Line two[2];
	int shape = -1;
	int two_error = one.Error;
	if (one.Error > 8) {
		float sums[16][10];
		float total[10] = {};
		for (int i = 0; i < 16; ++i) {
			float const r = rgb[i][0];
			float const g = rgb[i][1];
			float const b = rgb[i][2];
			float const s[10] = { 1.0f, r, g, b, r * r, r * g, r * b, g * g, g * b, b * b };
			for (int k = 0; k < 10; ++k) {
				sums[i][k] = s[k];
				total[k] += s[k];
			}
		}
		std::pair<float, int> order[64];
		for (int s = 0; s < 64; ++s) {
			float second[10] = {};
			float first[10];
			for (int i = 0; i < 16; ++i) {
				if ((SHAPES[s] >> i) & 1) {
					for (int k = 0; k < 10; ++k) {
						second[k] += sums[i][k];
					}
				}
			}
			for (int k = 0; k < 10; ++k) {
				first[k] = total[k] - second[k];
			}
			order[s] = { Off_Line(first) + Off_Line(second), s };
		}
		std::partial_sort(order, order + SHAPES_TRIED, order + 64);
		for (int t = 0; t < SHAPES_TRIED; ++t) {
			int const s = order[t].second;
			Pixels part[2];
			for (int i = 0; i < 16; ++i) {
				part[(SHAPES[s] >> i) & 1].Add(i, rgb[i]);
			}
			part[0].Close();
			part[1].Close();
			Line const a = Mode<8>::Fit(part[0]);
			if (a.Error >= two_error) {
				continue;
			}
			Line const b = Mode<8>::Fit(part[1]);
			if (a.Error + b.Error < two_error) {
				two_error = a.Error + b.Error;
				shape = s;
				two[0] = Line();
				two[1] = Line();
				for (int k = 0; k < 2; ++k) {
					Line const & from = (k == 0) ? a : b;
					two[k] = from;
					std::memset(two[k].Index, 0, sizeof(two[k].Index));
					for (int i = 0; i < part[k].Count; ++i) {
						two[k].Index[part[k].At[i]] = from.Index[i];
					}
				}
			}
		}
	}

	Bits bits{ out };
	if (shape < 0) {
		Turn(one, 0, 16);
		bits.Put(1u << 6, 7);
		for (int c = 0; c < 3; ++c) {
			bits.Put(uint32_t(one.End[0][c]), 7);
			bits.Put(uint32_t(one.End[1][c]), 7);
		}
		bits.Put(127u, 7);
		bits.Put(127u, 7);
		bits.Put(uint32_t(one.P[0]), 1);
		bits.Put(uint32_t(one.P[1]), 1);
		for (int i = 0; i < 16; ++i) {
			bits.Put(one.Index[i], (i == 0) ? 3 : 4);
		}
		return;
	}
	Turn(two[0], 0, 8);
	Turn(two[1], ANCHORS[shape], 8);
	bits.Put(1u << 1, 2);
	bits.Put(uint32_t(shape), 6);
	for (int c = 0; c < 3; ++c) {
		for (Line const & line : two) {
			bits.Put(uint32_t(line.End[0][c]), 6);
			bits.Put(uint32_t(line.End[1][c]), 6);
		}
	}
	bits.Put(uint32_t(two[0].P[0]), 1);
	bits.Put(uint32_t(two[1].P[0]), 1);
	for (int i = 0; i < 16; ++i) {
		bits.Put(two[(SHAPES[shape] >> i) & 1].Index[i], (i == 0 || i == ANCHORS[shape]) ? 2 : 3);
	}
}


// ---- height: BC4, every pair of end points near the block's range.

// The heights a pair of end points gives: eight where the first is higher, else six with 0 and 255.
void Height_Steps(int a, int b, float (&step)[8])
{
	step[0] = float(a);
	step[1] = float(b);
	int const parts = (a > b) ? 7 : 5;
	for (int i = 2; i <= parts; ++i) {
		step[i] = float((parts + 1 - i) * a + (i - 1) * b) / float(parts);
	}
	if (a <= b) {
		step[6] = 0.0f;
		step[7] = 255.0f;
	}
}

float Height_Error(uint8_t const (&h)[16], int a, int b, float worst)
{
	float step[8];
	Height_Steps(a, b, step);
	__m256 const s = _mm256_loadu_ps(step);
	__m256 const sign = _mm256_set1_ps(-0.0f);
	float sum = 0.0f;
	for (int i = 0; i < 16 && sum < worst; ++i) {
		__m256 const d = _mm256_andnot_ps(sign, _mm256_sub_ps(_mm256_set1_ps(float(h[i])), s));
		__m128 m = _mm_min_ps(_mm256_castps256_ps128(d), _mm256_extractf128_ps(d, 1));
		m = _mm_min_ps(m, _mm_movehl_ps(m, m));
		m = _mm_min_ss(m, _mm_shuffle_ps(m, m, 1));
		float const e = _mm_cvtss_f32(m);
		sum += e * e;
	}
	return sum;
}

void Pack_Height(uint8_t const (&h)[16], uint8_t * out)
{
	int const low = *std::min_element(h, h + 16);
	int const high = *std::max_element(h, h + 16);
	int best_a = high;
	int best_b = low;
	float best = Height_Error(h, high, low, FLT_MAX);
	int const reach = std::clamp((high - low) / 4 + 2, 2, 14);
	for (int a = std::min(high + 2, 255); a >= std::max(high - reach, 1) && best > 0.0f; --a) {
		for (int b = std::max(low - 2, 0); b <= low + reach && b < a; ++b) {
			float const e = Height_Error(h, a, b, best);
			if (e < best) {
				best = e;
				best_a = a;
				best_b = b;
			}
		}
	}
	if (best > 0.0f && (low == 0 || high == 255)) {
		int low_in = 255;
		int high_in = 0;
		for (uint8_t v : h) {
			if (v != 0 && v != 255) {
				low_in = std::min(low_in, int(v));
				high_in = std::max(high_in, int(v));
			}
		}
		for (int a = std::max(low_in - 2, 0); a <= std::min(low_in + reach, 255); ++a) {
			for (int b = std::max(high_in - reach, a); b <= std::min(high_in + 2, 255); ++b) {
				float const e = Height_Error(h, a, b, best);
				if (e < best) {
					best = e;
					best_a = a;
					best_b = b;
				}
			}
		}
	}
	float step[8];
	Height_Steps(best_a, best_b, step);
	std::memset(out, 0, HdTerrain::BC4_BLOCK_BYTES);
	Bits bits{ out };
	bits.Put(uint32_t(best_a), 8);
	bits.Put(uint32_t(best_b), 8);
	for (uint8_t v : h) {
		int at = 0;
		for (int i = 1; i < 8; ++i) {
			if (std::fabs(step[i] - float(v)) < std::fabs(step[at] - float(v))) {
				at = i;
			}
		}
		bits.Put(uint32_t(at), 3);
	}
}


// ---- the check's decoder

uint32_t Take(uint8_t const * in, int & at, int count)
{
	uint32_t v = 0;
	for (int i = 0; i < count; ++i, ++at) {
		v |= uint32_t((in[at >> 3] >> (at & 7)) & 1) << i;
	}
	return v;
}

// False for a block of another mode than the two written here.
bool Unpack_Colour(uint8_t const * in, uint8_t (&rgb)[16][3])
{
	bool const one = (in[0] & 0x7F) == 0x40;
	if (!one && (in[0] & 3) != 2) {
		return false;
	}
	int at = one ? 7 : 2;
	int const shape = one ? 0 : int(Take(in, at, 6));
	int const width = one ? 7 : 6;
	int ends[2][2][3] = {};
	for (int c = 0; c < 3; ++c) {
		for (int part = 0; part < (one ? 1 : 2); ++part) {
			ends[part][0][c] = int(Take(in, at, width)) * 2;
			ends[part][1][c] = int(Take(in, at, width)) * 2;
		}
	}
	at += one ? 14 : 0;
	int const p0 = int(Take(in, at, 1));
	int const p1 = int(Take(in, at, 1));
	for (int part = 0; part < 2; ++part) {
		for (int end = 0; end < 2; ++end) {
			for (int c = 0; c < 3; ++c) {
				int v = ends[part][end][c] + (one ? (end == 0 ? p0 : p1) : (part == 0 ? p0 : p1));
				ends[part][end][c] = one ? v : (v << 1 | v >> 6);
			}
		}
	}
	for (int i = 0; i < 16; ++i) {
		int const part = one ? 0 : (SHAPES[shape] >> i) & 1;
		bool const anchor = i == 0 || (!one && i == ANCHORS[shape]);
		int const index = int(Take(in, at, (one ? 4 : 3) - (anchor ? 1 : 0)));
		int const w = one ? W4[index] : W3[index];
		for (int c = 0; c < 3; ++c) {
			rgb[i][c] = uint8_t(((64 - w) * ends[part][0][c] + w * ends[part][1][c] + 32) >> 6);
		}
	}
	return true;
}

void Unpack_Height(uint8_t const * in, float (&h)[16])
{
	float step[8];
	Height_Steps(in[0], in[1], step);
	int at = 16;
	for (float & v : h) {
		v = step[Take(in, at, 3)];
	}
}


// ---- files

struct HdgFile
{
	std::ifstream In;
	std::vector<uint8_t> Head;
	std::vector<HdTerrain::SheetRef> Sheets;

	bool Open(char const * path)
	{
		In.open(path, std::ios::binary | std::ios::ate);
		if (!In) {
			return false;
		}
		uint64_t const bytes = uint64_t(In.tellg());
		Head.resize(size_t(std::min<uint64_t>(bytes, HdTerrain::HDG_INDEX_BYTES_MAX)));
		In.seekg(0);
		In.read(reinterpret_cast<char *>(Head.data()), std::streamsize(Head.size()));
		return In.good() && HdTerrain::Parse_Hdg_Index(Head.data(), Head.size(), bytes, Sheets, false);
	}

	bool Read(HdTerrain::SheetRef const & sheet, std::vector<uint8_t> & out)
	{
		out.resize(sheet.Packed ? HdTerrain::SHEET_BYTES_BC : HdTerrain::SHEET_BYTES);
		In.seekg(std::streamoff(sheet.DataOffset));
		return bool(In.read(reinterpret_cast<char *>(out.data()), std::streamsize(out.size())));
	}
};

// Puts the last level, averaged from the one above it, behind the three of a sheet of version 1, as the game does.
void Add_Last_Level(std::vector<uint8_t> & rgba)
{
	int const side = HdTerrain::PAGE_1X;
	int const half = side / 2;
	size_t const above = rgba.size() - size_t(side) * size_t(side) * 4u;
	size_t const last = rgba.size();
	rgba.resize(last + size_t(half) * size_t(half) * 4u);
	for (int y = 0; y < half; ++y) {
		for (int x = 0; x < half; ++x) {
			uint8_t const * const top = rgba.data() + above + (size_t(y) * size_t(side) + size_t(x)) * 8u;
			uint8_t const * const bottom = top + side * 4;
			for (int c = 0; c < 4; ++c) {
				rgba[last + (size_t(y) * size_t(half) + size_t(x)) * 4u + size_t(c)] = uint8_t((top[c] + top[c + 4] + bottom[c] + bottom[c + 4] + 2) / 4);
			}
		}
	}
}

// Calls work(level, block x, block y, blocks a row, first texel's offset, block's number) for every block of a sheet with its levels.
template<class Work>
void For_Each_Block(int threads, Work const & work)
{
	std::atomic<int> next{ 0 };
	auto const run = [&]() {
		for (;;) {
			int at = next.fetch_add(64, std::memory_order_relaxed);
			int const end = std::min(at + 64, int(HdTerrain::SHEET_BLOCKS));
			if (at >= end) {
				return;
			}
			for (; at < end; ++at) {
				int level = 0;
				size_t texels = 0;
				int block = at;
				while (block >= int(HdTerrain::Sheet_Blocks(level))) {
					block -= int(HdTerrain::Sheet_Blocks(level));
					texels += size_t(HdTerrain::Sheet_Blocks(level)) * 16u;
					++level;
				}
				int const side = HdTerrain::PAGE_4X >> level;
				work(level, side, texels + (size_t(block / (side / 4)) * size_t(side) + size_t(block % (side / 4))) * 4u, at);
			}
		}
	};
	std::vector<std::thread> workers;
	for (int i = 1; i < threads; ++i) {
		workers.emplace_back(run);
	}
	run();
	for (std::thread & worker : workers) {
		worker.join();
	}
}

struct Tally
{
	std::atomic<uint64_t> Colour{ 0 };
	std::atomic<uint64_t> ColourSquares{ 0 };
	std::atomic<uint64_t> Height{ 0 };		// In 1/16.
	std::atomic<int> ColourMost{ 0 };
	std::atomic<int> HeightMost{ 0 };
	std::atomic<bool> Known{ true };

	static void Raise(std::atomic<int> & most, int v)
	{
		int now = most.load();
		while (v > now && !most.compare_exchange_weak(now, v)) {
		}
	}
};

bool Check(char const * original, char const * packed, int threads)
{
	HdgFile from;
	HdgFile to;
	if (!from.Open(original) || !to.Open(packed) || from.Sheets.size() != to.Sheets.size() || from.Sheets[0].Packed || !to.Sheets[0].Packed) {
		std::printf("%s and %s are not an original and its packed file\n", original, packed);
		return false;
	}
	bool good = true;
	for (size_t s = 0; s < from.Sheets.size(); ++s) {
		HdTerrain::SheetRef const & a = from.Sheets[s];
		HdTerrain::SheetRef const & b = to.Sheets[s];
		std::vector<uint8_t> rgba;
		std::vector<uint8_t> bc;
		if (std::strcmp(a.Name, b.Name) != 0 || a.Role != b.Role || a.Index != b.Index || a.Shines != b.Shines || !from.Read(a, rgba) || !to.Read(b, bc)) {
			std::printf("sheet %d differs or cannot be read\n", int(s));
			return false;
		}
		Add_Last_Level(rgba);
		Tally tally[HdTerrain::SHEET_LEVELS];
		For_Each_Block(threads, [&](int level, int side, size_t first, int block) {
			uint8_t rgb[16][3];
			float h[16];
			if (!Unpack_Colour(bc.data() + size_t(block) * HdTerrain::BC7_BLOCK_BYTES, rgb)) {
				tally[level].Known = false;
				return;
			}
			Unpack_Height(bc.data() + size_t(HdTerrain::SHEET_BLOCKS) * HdTerrain::BC7_BLOCK_BYTES + size_t(block) * HdTerrain::BC4_BLOCK_BYTES, h);
			uint64_t colour = 0;
			uint64_t squares = 0;
			float height = 0.0f;
			int colour_most = 0;
			float height_most = 0.0f;
			for (int i = 0; i < 16; ++i) {
				uint8_t const * const p = rgba.data() + (first + size_t(i / 4) * size_t(side) + size_t(i % 4)) * 4u;
				for (int c = 0; c < 3; ++c) {
					int const d = std::abs(int(p[c]) - int(rgb[i][c]));
					colour += uint64_t(d);
					squares += uint64_t(d * d);
					colour_most = std::max(colour_most, d);
				}
				float const d = std::fabs(float(p[3]) - h[i]);
				height += d;
				height_most = std::max(height_most, d);
			}
			tally[level].Colour += colour;
			tally[level].ColourSquares += squares;
			tally[level].Height += uint64_t(height * 16.0f + 0.5f);
			Tally::Raise(tally[level].ColourMost, colour_most);
			Tally::Raise(tally[level].HeightMost, int(height_most + 0.5f));
		});
		for (int level = 0; level < HdTerrain::SHEET_LEVELS; ++level) {
			Tally const & t = tally[level];
			double const texels = double(HdTerrain::Sheet_Blocks(level)) * 16.0;
			double const mse = double(t.ColourSquares) / (texels * 3.0);
			double const db = (mse > 0.0) ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.0;
			double const height = double(t.Height) / 16.0 / texels;
			bool const fits = t.Known && db >= COLOUR_DB_LEAST && height <= HEIGHT_MEAN_MOST;
			good = good && fits;
			std::printf("%-16s role %2d.%d level %d: colour %5.1f dB, error %.2f, most %3d; height error %.2f, most %3d%s\n",
				a.Name, a.Role, a.Index, level, db, double(t.Colour) / (texels * 3.0), int(t.ColourMost), height, int(t.HeightMost), fits ? "" : "  <-- NOT GOOD ENOUGH");
		}
	}
	return good;
}

bool Convert(char const * in_path, char const * out_path, int threads)
{
	HdgFile from;
	if (!from.Open(in_path) || from.Sheets[0].Packed) {
		std::printf("%s is damaged or not of version %d\n", in_path, int(HdTerrain::HDG_VERSION));
		return false;
	}
	std::error_code error;
	if (fs::exists(out_path, error)) {
		std::printf("%s is there already\n", out_path);
		return false;
	}
	fs::create_directories(fs::path(out_path).parent_path(), error);
	std::ofstream out(out_path, std::ios::binary);
	std::vector<uint8_t> head(from.Head.begin(), from.Head.begin() + std::ptrdiff_t(HdTerrain::HDG_HEADER_BYTES + from.Sheets.size() * HdTerrain::HDG_ENTRY_BYTES));
	auto const put = [&head](size_t at, uint32_t v, int bytes) {
		for (int i = 0; i < bytes; ++i) {
			head[at + size_t(i)] = uint8_t(v >> (8 * i));
		}
	};
	put(4, HdTerrain::HDG_VERSION_BC, 2);
	put(10, uint32_t(HdTerrain::SHEET_LEVELS), 2);
	for (size_t s = 0; s < from.Sheets.size(); ++s) {
		size_t const entry = HdTerrain::HDG_HEADER_BYTES + s * HdTerrain::HDG_ENTRY_BYTES;
		put(entry + 20, uint32_t(head.size() + s * HdTerrain::SHEET_BYTES_BC), 4);
		put(entry + 24, HdTerrain::SHEET_BYTES_BC, 4);
	}
	out.write(reinterpret_cast<char const *>(head.data()), std::streamsize(head.size()));
	for (HdTerrain::SheetRef const & sheet : from.Sheets) {
		std::vector<uint8_t> rgba;
		if (!from.Read(sheet, rgba)) {
			std::printf("%s cannot be read\n", in_path);
			return false;
		}
		Add_Last_Level(rgba);
		std::vector<uint8_t> bc(HdTerrain::SHEET_BYTES_BC);
		For_Each_Block(threads, [&](int, int side, size_t first, int block) {
			uint8_t rgb[16][3];
			uint8_t h[16];
			for (int i = 0; i < 16; ++i) {
				uint8_t const * const p = rgba.data() + (first + size_t(i / 4) * size_t(side) + size_t(i % 4)) * 4u;
				std::memcpy(rgb[i], p, 3);
				h[i] = p[3];
			}
			Pack_Colour(rgb, bc.data() + size_t(block) * HdTerrain::BC7_BLOCK_BYTES);
			Pack_Height(h, bc.data() + size_t(HdTerrain::SHEET_BLOCKS) * HdTerrain::BC7_BLOCK_BYTES + size_t(block) * HdTerrain::BC4_BLOCK_BYTES);
		});
		out.write(reinterpret_cast<char const *>(bc.data()), std::streamsize(bc.size()));
	}
	out.close();
	return bool(out);
}

} // namespace


int main(int argc, char ** argv)
{
	if (argc < 3 || (std::strcmp(argv[1], "--check") == 0 && argc < 4)) {
		std::printf("ground_compress IN.hdg OUT.hdg [threads]\nground_compress --check ORIGINAL.hdg PACKED.hdg [threads]\n");
		return 2;
	}
	bool const only_check = std::strcmp(argv[1], "--check") == 0;
	int const first = only_check ? 2 : 1;
	int const threads = std::clamp((argc > first + 2) ? std::atoi(argv[first + 2]) : int(std::thread::hardware_concurrency()) / 2, 1, 64);
	if (!only_check && !Convert(argv[first], argv[first + 1], threads)) {
		return 1;
	}
	if (!Check(argv[first], argv[first + 1], threads)) {
		std::error_code error;
		if (!only_check) {
			fs::remove(argv[first + 1], error);
		}
		return 1;
	}
	return 0;
}
