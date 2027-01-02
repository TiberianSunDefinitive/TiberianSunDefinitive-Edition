/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Offline multithreaded TSM1 -> TSM2 pre-mipped BC7 transcoder with fast analytical
// Mode 6 / Mode 5 encoders, NVTT AVPCL fallback for sharp multi-color blocks,
// optional embedded night emission maps (FLAG_NIGHT), and parallel file jobs.
// Never overwrites hardlinked files in place: writes <out>.tmp, unlinks, renames.

#include "../../code/meshformat.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "bc7/avpcl.h"
#include "nvmath/vector.inl"
#include "stb_image.h"
#pragma warning(pop)

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace {

inline constexpr int W4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };
inline constexpr int W2[4] = { 0, 21, 43, 64 };

std::mutex g_log_mtx;

struct Stats
{
	std::atomic<int> Ok{ 0 };
	std::atomic<int> Skipped{ 0 };
	std::atomic<int> Failed{ 0 };
	std::atomic<int> NightEmbedded{ 0 };
	std::atomic<uint64_t> BytesIn{ 0 };
	std::atomic<uint64_t> BytesOut{ 0 };
	std::mutex PsnrMtx;
	double MinPsnr[4] = { 999.0, 999.0, 999.0, 999.0 };
	bool HasPsnr[4] = { false, false, false, false };

	void Record_Psnr(int ch, double v)
	{
		std::lock_guard<std::mutex> lock(PsnrMtx);
		if (!HasPsnr[ch] || v < MinPsnr[ch]) {
			MinPsnr[ch] = v;
			HasPsnr[ch] = true;
		}
	}
};

std::string To_Upper(std::string s)
{
	for (char & c : s) {
		c = char(std::toupper(static_cast<unsigned char>(c)));
	}
	return s;
}

std::string Trim(std::string s)
{
	while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
		s.erase(s.begin());
	}
	while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
		s.pop_back();
	}
	return s;
}

// Parse buildings.ini to map Body*/Winter* .TSM filenames (uppercase) -> paired Night*/NightWinter* .PNG filenames.
std::unordered_map<std::string, std::string> Parse_Night_Manifest(fs::path const & path)
{
	std::unordered_map<std::string, std::string> out;
	std::ifstream in(path);
	if (!in) {
		return out;
	}
	std::unordered_map<std::string, std::string> cur;
	auto flush = [&]() {
		static char const * const STAGES[4] = { "100", "75", "50", "25" };
		for (char const * st : STAGES) {
			std::string const bk = std::string("BODY") + st;
			std::string const nk = std::string("NIGHT") + st;
			auto bi = cur.find(bk);
			auto ni = cur.find(nk);
			if (bi != cur.end() && ni != cur.end()) {
				out[To_Upper(bi->second)] = ni->second;
			}
			std::string const bwk = std::string("WINTER") + st;
			std::string const nwk = std::string("NIGHTWINTER") + st;
			auto bwi = cur.find(bwk);
			auto nwi = cur.find(nwk);
			if (bwi != cur.end() && nwi != cur.end()) {
				out[To_Upper(bwi->second)] = nwi->second;
			}
		}
		cur.clear();
	};
	std::string line;
	while (std::getline(in, line)) {
		size_t const semi = line.find(';');
		if (semi != std::string::npos) {
			line.resize(semi);
		}
		line = Trim(line);
		if (line.empty()) {
			continue;
		}
		if (line.front() == '[' && line.back() == ']') {
			flush();
			continue;
		}
		size_t const eq = line.find('=');
		if (eq != std::string::npos) {
			std::string const k = To_Upper(Trim(line.substr(0, eq)));
			std::string const v = Trim(line.substr(eq + 1));
			if (!k.empty() && !v.empty()) {
				cur[k] = v;
			}
		}
	}
	flush();
	return out;
}

bool Read_File(fs::path const & path, std::vector<uint8_t> & out)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	if (!in) {
		return false;
	}
	std::streamoff const sz = in.tellg();
	if (sz <= 0 || size_t(sz) > GpuMeshFormat::FILE_BYTES_MAX) {
		return false;
	}
	out.resize(size_t(sz));
	in.seekg(0, std::ios::beg);
	return bool(in.read(reinterpret_cast<char *>(out.data()), sz));
}

bool Write_File_Atomic(fs::path const & out_path, std::vector<uint8_t> const & data)
{
	fs::path tmp = out_path;
	tmp += ".tmp";
	fs::create_directories(out_path.parent_path());
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if (!out) {
			return false;
		}
		out.write(reinterpret_cast<char const *>(data.data()), std::streamsize(data.size()));
		if (!out.good()) {
			return false;
		}
	}
	std::error_code ec;
	if (fs::exists(out_path, ec)) {
		fs::remove(out_path, ec);
		if (ec) {
			fs::remove(tmp, ec);
			return false;
		}
	}
	fs::rename(tmp, out_path, ec);
	if (ec) {
		fs::remove(tmp, ec);
		return false;
	}
	return true;
}

inline void Write_Bits(uint8_t out_block[16], int & bit, uint32_t val, int count)
{
	for (int i = 0; i < count; ++i, ++bit) {
		if ((val >> i) & 1u) {
			out_block[bit >> 3] = uint8_t(out_block[bit >> 3] | uint8_t(1u << (bit & 7)));
		}
	}
}

void Read_Block_Pixels(uint8_t const * level_rgba, int w, int h, int bx, int by, uint8_t px[16][4], bool & is_const)
{
	uint8_t const * p0 = level_rgba + (size_t(std::min(by * 4, h - 1)) * size_t(w) + size_t(std::min(bx * 4, w - 1))) * 4u;
	is_const = true;
	for (int y = 0; y < 4; ++y) {
		int const sy = std::min(by * 4 + y, h - 1);
		for (int x = 0; x < 4; ++x) {
			int const sx = std::min(bx * 4 + x, w - 1);
			uint8_t const * p = level_rgba + (size_t(sy) * size_t(w) + size_t(sx)) * 4u;
			uint8_t * dst = px[y * 4 + x];
			dst[0] = p[0];
			dst[1] = p[1];
			dst[2] = p[2];
			dst[3] = p[3];
			if (p[0] != p0[0] || p[1] != p0[1] || p[2] != p0[2] || p[3] != p0[3]) {
				is_const = false;
			}
		}
	}
}

void Fill_Avpcl_Tile(uint8_t const px[16][4], AVPCL::Tile & tile)
{
	tile.size_x = 4;
	tile.size_y = 4;
	for (int y = 0; y < 4; ++y) {
		for (int x = 0; x < 4; ++x) {
			uint8_t const * p = px[y * 4 + x];
			tile.data[y][x] = nv::Vector4(float(p[0]), float(p[1]), float(p[2]), float(p[3]));
			tile.importance_map[y][x] = 1.0f;
		}
	}
}

void Encode_Const_Mode6(uint8_t const rgba[4], char out_block[16])
{
	uint8_t * ob = reinterpret_cast<uint8_t *>(out_block);
	std::memset(ob, 0, 16);
	int const ones = (rgba[0] & 1) + (rgba[1] & 1) + (rgba[2] & 1) + (rgba[3] & 1);
	uint32_t const pbit = (ones >= 2) ? 1u : 0u;
	int bit = 0;
	Write_Bits(ob, bit, 0x40u, 7);
	for (int c = 0; c < 4; ++c) {
		uint32_t const ep = uint32_t(rgba[c] >> 1);
		Write_Bits(ob, bit, ep, 7);
		Write_Bits(ob, bit, ep, 7);
	}
	Write_Bits(ob, bit, pbit, 1);
	Write_Bits(ob, bit, pbit, 1);
}

template<int N>
void Fit_Principal_Axis(uint8_t const px[16][4], int const ch[N], float mean[N], float axis[N], float ep0[N], float ep1[N])
{
	for (int c = 0; c < N; ++c) {
		float s = 0.0f;
		for (int i = 0; i < 16; ++i) s += float(px[i][ch[c]]);
		mean[c] = s * (1.0f / 16.0f);
	}
	float cov[N][N] = {};
	float vmin[N], vmax[N];
	for (int c = 0; c < N; ++c) {
		vmin[c] = 255.0f;
		vmax[c] = 0.0f;
	}
	for (int i = 0; i < 16; ++i) {
		float d[N];
		for (int c = 0; c < N; ++c) {
			float const v = float(px[i][ch[c]]);
			vmin[c] = std::min(vmin[c], v);
			vmax[c] = std::max(vmax[c], v);
			d[c] = v - mean[c];
		}
		for (int r = 0; r < N; ++r) {
			for (int c = 0; c < N; ++c) {
				cov[r][c] += d[r] * d[c];
			}
		}
	}
	int seed = 0;
	for (int c = 1; c < N; ++c) {
		if (cov[c][c] > cov[seed][seed]) seed = c;
	}
	for (int c = 0; c < N; ++c) axis[c] = (c == seed) ? 1.0f : 0.0f;
	for (int it = 0; it < 3; ++it) {
		float next[N] = {};
		float n2 = 0.0f;
		for (int r = 0; r < N; ++r) {
			float s = 0.0f;
			for (int c = 0; c < N; ++c) s += cov[r][c] * axis[c];
			next[r] = s;
			n2 += s * s;
		}
		if (n2 > 1.0e-6f) {
			float const inv = 1.0f / std::sqrt(n2);
			for (int r = 0; r < N; ++r) axis[r] = next[r] * inv;
		}
	}
	float tmin = 1.0e30f, tmax = -1.0e30f;
	for (int i = 0; i < 16; ++i) {
		float p = 0.0f;
		for (int c = 0; c < N; ++c) p += (float(px[i][ch[c]]) - mean[c]) * axis[c];
		tmin = std::min(tmin, p);
		tmax = std::max(tmax, p);
	}
	if (tmax - tmin < 1.0e-4f) {
		for (int c = 0; c < N; ++c) {
			ep0[c] = vmin[c];
			ep1[c] = vmax[c];
		}
		return;
	}
	for (int c = 0; c < N; ++c) {
		ep0[c] = std::clamp(mean[c] + tmin * axis[c], 0.0f, 255.0f);
		ep1[c] = std::clamp(mean[c] + tmax * axis[c], 0.0f, 255.0f);
	}
}

template<int N>
void Least_Squares_Refit(uint8_t const px[16][4], int const ch[N], int const idx[16], int const * weights, int max_idx, float ep0[N], float ep1[N])
{
	float a2 = 0.0f, b2 = 0.0f, ab = 0.0f;
	float ra[N] = {}, rb[N] = {};
	for (int i = 0; i < 16; ++i) {
		int const k = std::clamp(idx[i], 0, max_idx);
		float const w = float(weights[k]) * (1.0f / 64.0f);
		float const o = 1.0f - w;
		a2 += o * o;
		b2 += w * w;
		ab += o * w;
		for (int c = 0; c < N; ++c) {
			float const v = float(px[i][ch[c]]);
			ra[c] += o * v;
			rb[c] += w * v;
		}
	}
	float const det = a2 * b2 - ab * ab;
	if (det > 1.0e-5f) {
		float const inv = 1.0f / det;
		for (int c = 0; c < N; ++c) {
			ep0[c] = std::clamp((b2 * ra[c] - ab * rb[c]) * inv, 0.0f, 255.0f);
			ep1[c] = std::clamp((a2 * rb[c] - ab * ra[c]) * inv, 0.0f, 255.0f);
		}
	}
}

// Fast analytical BC7 Mode 6 (7.7.7.7.1 x 2, 4-bit indices). Returns exact 64-sample SSE.
float Encode_Fast_Mode6(uint8_t const px[16][4], char out_block[16])
{
	static int const CH[4] = { 0, 1, 2, 3 };
	float mean[4], axis[4], ep0[4], ep1[4];
	Fit_Principal_Axis<4>(px, CH, mean, axis, ep0, ep1);

	float dir[4];
	float d2 = 0.0f;
	for (int c = 0; c < 4; ++c) {
		dir[c] = ep1[c] - ep0[c];
		d2 += dir[c] * dir[c];
	}
	int init_idx[16] = {};
	if (d2 > 1.0e-4f) {
		float const inv = 15.0f / d2;
		for (int i = 0; i < 16; ++i) {
			float dot = 0.0f;
			for (int c = 0; c < 4; ++c) dot += (float(px[i][c]) - ep0[c]) * dir[c];
			init_idx[i] = std::clamp(int(std::lround(dot * inv)), 0, 15);
		}
		Least_Squares_Refit<4>(px, CH, init_idx, W4, 15, ep0, ep1);
	}

	int best_sse = std::numeric_limits<int>::max();
	int best_e0[4] = {}, best_e1[4] = {};
	int best_p0 = 0, best_p1 = 0;
	int best_idx[16] = {};

	for (int p0 = 0; p0 <= 1; ++p0) {
		int q0[4], r0[4];
		for (int c = 0; c < 4; ++c) {
			q0[c] = std::clamp(int(std::lround((ep0[c] - float(p0)) * 0.5f)), 0, 127);
			r0[c] = (q0[c] << 1) | p0;
		}
		for (int p1 = 0; p1 <= 1; ++p1) {
			int q1[4], r1[4];
			for (int c = 0; c < 4; ++c) {
				q1[c] = std::clamp(int(std::lround((ep1[c] - float(p1)) * 0.5f)), 0, 127);
				r1[c] = (q1[c] << 1) | p1;
			}
			int pal[16][4];
			for (int k = 0; k < 16; ++k) {
				int const w = W4[k];
				int const iw = 64 - w;
				for (int c = 0; c < 4; ++c) {
					pal[k][c] = (iw * r0[c] + w * r1[c] + 32) >> 6;
				}
			}
			int sse = 0;
			int idx[16];
			for (int i = 0; i < 16; ++i) {
				int bi = 0;
				int be = std::numeric_limits<int>::max();
				for (int k = 0; k < 16; ++k) {
					int const dr = int(px[i][0]) - pal[k][0];
					int const dg = int(px[i][1]) - pal[k][1];
					int const db = int(px[i][2]) - pal[k][2];
					int const da = int(px[i][3]) - pal[k][3];
					int const e = dr * dr + dg * dg + db * db + da * da;
					if (e < be) {
						be = e;
						bi = k;
					}
				}
				idx[i] = bi;
				sse += be;
				if (sse >= best_sse) break;
			}
			if (sse < best_sse) {
				best_sse = sse;
				best_p0 = p0;
				best_p1 = p1;
				for (int c = 0; c < 4; ++c) {
					best_e0[c] = q0[c];
					best_e1[c] = q1[c];
				}
				std::memcpy(best_idx, idx, sizeof(idx));
			}
		}
	}

	if (best_idx[0] >= 8) {
		for (int c = 0; c < 4; ++c) std::swap(best_e0[c], best_e1[c]);
		std::swap(best_p0, best_p1);
		for (int i = 0; i < 16; ++i) best_idx[i] = 15 - best_idx[i];
	}

	uint8_t * ob = reinterpret_cast<uint8_t *>(out_block);
	std::memset(ob, 0, 16);
	int bit = 0;
	Write_Bits(ob, bit, 0x40u, 7);
	for (int c = 0; c < 4; ++c) {
		Write_Bits(ob, bit, uint32_t(best_e0[c]), 7);
		Write_Bits(ob, bit, uint32_t(best_e1[c]), 7);
	}
	Write_Bits(ob, bit, uint32_t(best_p0), 1);
	Write_Bits(ob, bit, uint32_t(best_p1), 1);
	Write_Bits(ob, bit, uint32_t(best_idx[0]), 3);
	for (int i = 1; i < 16; ++i) {
		Write_Bits(ob, bit, uint32_t(best_idx[i]), 4);
	}
	return float(best_sse);
}

// Fast analytical BC7 Mode 5 (2-bit rotation, RGB 7.7.7 + A 8.8, 2-bit indices). Returns exact 64-sample SSE.
float Encode_Fast_Mode5_Rot(uint8_t const px[16][4], int rot, char out_block[16])
{
	int rgb_ch[3] = { 0, 1, 2 };
	int sep_ch = 3;
	if (rot == 1) { rgb_ch[0] = 3; sep_ch = 0; }
	else if (rot == 2) { rgb_ch[1] = 3; sep_ch = 1; }
	else if (rot == 3) { rgb_ch[2] = 3; sep_ch = 2; }

	// 3-channel RGB fit.
	float mean[3], axis[3], ep0[3], ep1[3];
	Fit_Principal_Axis<3>(px, rgb_ch, mean, axis, ep0, ep1);
	float dir[3];
	float d2 = 0.0f;
	for (int c = 0; c < 3; ++c) {
		dir[c] = ep1[c] - ep0[c];
		d2 += dir[c] * dir[c];
	}
	int cidx[16] = {};
	if (d2 > 1.0e-4f) {
		float const inv = 3.0f / d2;
		for (int i = 0; i < 16; ++i) {
			float dot = 0.0f;
			for (int c = 0; c < 3; ++c) dot += (float(px[i][rgb_ch[c]]) - ep0[c]) * dir[c];
			cidx[i] = std::clamp(int(std::lround(dot * inv)), 0, 3);
		}
		Least_Squares_Refit<3>(px, rgb_ch, cidx, W2, 3, ep0, ep1);
	}
	int q0[3], q1[3], r0[3], r1[3];
	for (int c = 0; c < 3; ++c) {
		q0[c] = std::clamp(int(std::lround(ep0[c] * (127.0f / 255.0f))), 0, 127);
		q1[c] = std::clamp(int(std::lround(ep1[c] * (127.0f / 255.0f))), 0, 127);
		r0[c] = (q0[c] << 1) | (q0[c] >> 6);
		r1[c] = (q1[c] << 1) | (q1[c] >> 6);
	}
	int cpal[4][3];
	for (int k = 0; k < 4; ++k) {
		int const w = W2[k];
		int const iw = 64 - w;
		for (int c = 0; c < 3; ++c) cpal[k][c] = (iw * r0[c] + w * r1[c] + 32) >> 6;
	}
	int sse = 0;
	for (int i = 0; i < 16; ++i) {
		int bi = 0;
		int be = std::numeric_limits<int>::max();
		for (int k = 0; k < 4; ++k) {
			int const d0 = int(px[i][rgb_ch[0]]) - cpal[k][0];
			int const d1 = int(px[i][rgb_ch[1]]) - cpal[k][1];
			int const d2c = int(px[i][rgb_ch[2]]) - cpal[k][2];
			int const e = d0 * d0 + d1 * d1 + d2c * d2c;
			if (e < be) {
				be = e;
				bi = k;
			}
		}
		cidx[i] = bi;
		sse += be;
	}

	// Separated 8-bit scalar channel fit.
	int amin = 255, amax = 0;
	for (int i = 0; i < 16; ++i) {
		int const v = int(px[i][sep_ch]);
		amin = std::min(amin, v);
		amax = std::max(amax, v);
	}
	int aidx[16] = {};
	float aep0[1] = { float(amin) };
	float aep1[1] = { float(amax) };
	if (amax > amin) {
		float const inv = 3.0f / float(amax - amin);
		for (int i = 0; i < 16; ++i) {
			aidx[i] = std::clamp(int(std::lround((float(px[i][sep_ch]) - float(amin)) * inv)), 0, 3);
		}
		int const sch[1] = { sep_ch };
		Least_Squares_Refit<1>(px, sch, aidx, W2, 3, aep0, aep1);
	}
	int const aq0 = std::clamp(int(std::lround(aep0[0])), 0, 255);
	int const aq1 = std::clamp(int(std::lround(aep1[0])), 0, 255);
	int apal[4];
	for (int k = 0; k < 4; ++k) {
		apal[k] = ((64 - W2[k]) * aq0 + W2[k] * aq1 + 32) >> 6;
	}
	for (int i = 0; i < 16; ++i) {
		int bi = 0;
		int be = std::numeric_limits<int>::max();
		for (int k = 0; k < 4; ++k) {
			int const d = int(px[i][sep_ch]) - apal[k];
			int const e = d * d;
			if (e < be) {
				be = e;
				bi = k;
			}
		}
		aidx[i] = bi;
		sse += be;
	}

	int oq0[3] = { q0[0], q0[1], q0[2] };
	int oq1[3] = { q1[0], q1[1], q1[2] };
	int oa0 = aq0, oa1 = aq1;
	if (cidx[0] >= 2) {
		for (int c = 0; c < 3; ++c) std::swap(oq0[c], oq1[c]);
		for (int i = 0; i < 16; ++i) cidx[i] = 3 - cidx[i];
	}
	if (aidx[0] >= 2) {
		std::swap(oa0, oa1);
		for (int i = 0; i < 16; ++i) aidx[i] = 3 - aidx[i];
	}

	uint8_t * ob = reinterpret_cast<uint8_t *>(out_block);
	std::memset(ob, 0, 16);
	int bit = 0;
	Write_Bits(ob, bit, 0x20u, 6);
	Write_Bits(ob, bit, uint32_t(rot), 2);
	for (int c = 0; c < 3; ++c) {
		Write_Bits(ob, bit, uint32_t(oq0[c]), 7);
		Write_Bits(ob, bit, uint32_t(oq1[c]), 7);
	}
	Write_Bits(ob, bit, uint32_t(oa0), 8);
	Write_Bits(ob, bit, uint32_t(oa1), 8);
	Write_Bits(ob, bit, uint32_t(cidx[0]), 1);
	for (int i = 1; i < 16; ++i) Write_Bits(ob, bit, uint32_t(cidx[i]), 2);
	Write_Bits(ob, bit, uint32_t(aidx[0]), 1);
	for (int i = 1; i < 16; ++i) Write_Bits(ob, bit, uint32_t(aidx[i]), 2);
	return float(sse);
}

float Encode_Fast_Mode5(uint8_t const px[16][4], bool is_mask, char out_block[16])
{
	float best = Encode_Fast_Mode5_Rot(px, 0, out_block);
	if (is_mask || best > 1200.0f) {
		char tmp[16];
		for (int rot = 1; rot <= 3; ++rot) {
			float const s = Encode_Fast_Mode5_Rot(px, rot, tmp);
			if (s < best) {
				best = s;
				std::memcpy(out_block, tmp, 16);
			}
		}
	}
	return best;
}

void Encode_Block(uint8_t const px[16][4], bool is_const, bool is_mask, AVPCL::Tile & tile, char out_block[16])
{
	if (is_const) {
		Encode_Const_Mode6(px[0], out_block);
		return;
	}
	char tmp[16];
	// AVPCL::compress_mode* and our fast encoders return TOTAL 16-px x 4-ch SSE (64 samples).
	// 640 SSE ~ per-sample MSE 10 (~38 dB PSNR); 2560 SSE ~ per-sample MSE 40 (~32 dB PSNR).
	float best_sse = Encode_Fast_Mode6(px, out_block);
	if (best_sse <= 640.0f) {
		return;
	}
	float const sse5 = Encode_Fast_Mode5(px, is_mask, tmp);
	if (sse5 < best_sse) {
		best_sse = sse5;
		std::memcpy(out_block, tmp, 16);
	}
	if (best_sse <= 2560.0f) {
		return;
	}
	Fill_Avpcl_Tile(px, tile);
	float const sse_alt = is_mask ? AVPCL::compress_mode7(tile, tmp) : AVPCL::compress_mode1(tile, tmp);
	if (sse_alt < best_sse) {
		std::memcpy(out_block, tmp, 16);
	}
}

void Encode_Mip_Chain_Bc7(uint8_t const * rgba_chain, int w0, int h0, bool is_mask, int num_threads, std::vector<uint8_t> & out_bc7)
{
	size_t const total_bytes = GpuMeshFormat::Mip_Chain_Bytes_Fmt(w0, h0, GpuMeshFormat::TEXFMT_BC7);
	out_bc7.assign(total_bytes, 0u);

	struct Job { uint8_t const * Src; uint8_t * Dst; int W; int H; int BlocksX; int BlocksY; int BlockStart; int BlockEnd; };
	std::vector<Job> jobs;
	size_t src_off = 0u;
	size_t dst_off = 0u;
	int w = w0, h = h0;
	int total_blocks = 0;
	for (;;) {
		int const bx = (w + 3) / 4;
		int const by = (h + 3) / 4;
		int const cnt = bx * by;
		jobs.push_back({ rgba_chain + src_off, out_bc7.data() + dst_off, w, h, bx, by, total_blocks, total_blocks + cnt });
		total_blocks += cnt;
		src_off += size_t(w) * size_t(h) * 4u;
		dst_off += size_t(cnt) * 16u;
		if (w == 1 && h == 1) {
			break;
		}
		w = std::max(1, w / 2);
		h = std::max(1, h / 2);
	}

	auto run_range = [&](int start, int end, AVPCL::Tile & tile, size_t & cur_job) {
		uint8_t px[16][4];
		for (int gi = start; gi < end; ++gi) {
			while (gi >= jobs[cur_job].BlockEnd) {
				++cur_job;
			}
			Job const & job = jobs[cur_job];
			int const bi = gi - job.BlockStart;
			int const by = bi / job.BlocksX;
			int const bx = bi - by * job.BlocksX;
			bool is_const = false;
			Read_Block_Pixels(job.Src, job.W, job.H, bx, by, px, is_const);
			Encode_Block(px, is_const, is_mask, tile, reinterpret_cast<char *>(job.Dst + size_t(bi) * 16u));
		}
	};

	int const threads = std::clamp(num_threads, 1, 64);
	if (threads == 1 || total_blocks < 256) {
		AVPCL::Tile tile(4, 4);
		size_t cur_job = 0u;
		run_range(0, total_blocks, tile, cur_job);
		return;
	}

	std::atomic<int> next_block{ 0 };
	std::vector<std::thread> workers;
	workers.reserve(size_t(threads));
	for (int t = 0; t < threads; ++t) {
		workers.emplace_back([&]() {
			AVPCL::Tile tile(4, 4);
			size_t cur_job = 0u;
			for (;;) {
				int const start = next_block.fetch_add(128, std::memory_order_relaxed);
				if (start >= total_blocks) {
					break;
				}
				run_range(start, std::min(start + 128, total_blocks), tile, cur_job);
			}
		});
	}
	for (auto & th : workers) {
		th.join();
	}
}

double Sample_Psnr_Level0(uint8_t const * ref_rgba, uint8_t const * bc7_l0, int w, int h)
{
	int const bx_n = (w + 3) / 4;
	int const by_n = (h + 3) / 4;
	int const total_blocks = bx_n * by_n;
	int const stride = std::max(1, total_blocks / 4096);
	double sse = 0.0;
	double samples = 0.0;
	AVPCL::Tile tile(4, 4);
	for (int bi = 0; bi < total_blocks; bi += stride) {
		int const by = bi / bx_n;
		int const bx = bi - by * bx_n;
		AVPCL::decompress(reinterpret_cast<char const *>(bc7_l0 + size_t(bi) * 16u), tile);
		for (int y = 0; y < 4; ++y) {
			int const py = by * 4 + y;
			if (py >= h) continue;
			for (int x = 0; x < 4; ++x) {
				int const px = bx * 4 + x;
				if (px >= w) continue;
				uint8_t const * p = ref_rgba + (size_t(py) * size_t(w) + size_t(px)) * 4u;
				float const dr = tile.data[y][x].x - float(p[0]);
				float const dg = tile.data[y][x].y - float(p[1]);
				float const db = tile.data[y][x].z - float(p[2]);
				float const da = tile.data[y][x].w - float(p[3]);
				sse += double(dr * dr + dg * dg + db * db + da * da);
				samples += 4.0;
			}
		}
	}
	if (samples <= 0.0 || sse <= 1.0e-9) {
		return 99.9;
	}
	double const mse = sse / samples;
	return 10.0 * std::log10((255.0 * 255.0) / mse);
}

bool Transcode_One(fs::path const & in_path, fs::path const & out_path, fs::path const & night_path,
	int threads, bool skip_existing, bool verify, Stats * stats)
{
	bool const want_night = !night_path.empty() && fs::is_regular_file(night_path);
	std::error_code ec;
	if (skip_existing && fs::exists(out_path, ec)) {
		std::vector<uint8_t> existing;
		if (Read_File(out_path, existing)) {
			GpuMeshFormat::Layout elay;
			if (GpuMeshFormat::Validate_And_Parse(existing.data(), existing.size(), elay)
				&& elay.Hdr.Version == GpuMeshFormat::VERSION_2
				&& elay.TexFmt == GpuMeshFormat::TEXFMT_BC7
				&& (!want_night || elay.NightOffset != 0u)) {
				if (stats != nullptr) {
					stats->Skipped.fetch_add(1, std::memory_order_relaxed);
					stats->BytesOut.fetch_add(existing.size(), std::memory_order_relaxed);
					if (fs::is_regular_file(in_path, ec)) {
						stats->BytesIn.fetch_add(fs::file_size(in_path, ec), std::memory_order_relaxed);
					}
					if (elay.NightOffset != 0u) {
						stats->NightEmbedded.fetch_add(1, std::memory_order_relaxed);
					}
				}
				return true;
			}
		}
	}

	auto const t0 = std::chrono::steady_clock::now();
	std::vector<uint8_t> raw;
	if (!Read_File(in_path, raw)) {
		std::lock_guard<std::mutex> lock(g_log_mtx);
		std::fprintf(stderr, "ERROR: failed to read %s\n", in_path.string().c_str());
		if (stats != nullptr) stats->Failed.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	GpuMeshFormat::Layout lay;
	if (!GpuMeshFormat::Validate_And_Parse(raw.data(), raw.size(), lay)) {
		std::lock_guard<std::mutex> lock(g_log_mtx);
		std::fprintf(stderr, "ERROR: invalid TSM %s\n", in_path.string().c_str());
		if (stats != nullptr) stats->Failed.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	if (lay.Hdr.Version == GpuMeshFormat::VERSION_2 && lay.TexFmt == GpuMeshFormat::TEXFMT_BC7 && (!want_night || lay.NightOffset != 0u)) {
		bool const ok = Write_File_Atomic(out_path, raw);
		if (stats != nullptr) {
			if (ok) stats->Ok.fetch_add(1, std::memory_order_relaxed);
			else stats->Failed.fetch_add(1, std::memory_order_relaxed);
		}
		return ok;
	}
	if (lay.Hdr.Version != GpuMeshFormat::VERSION_1) {
		std::lock_guard<std::mutex> lock(g_log_mtx);
		std::fprintf(stderr, "ERROR: unsupported input version %u in %s\n", lay.Hdr.Version, in_path.string().c_str());
		if (stats != nullptr) stats->Failed.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
	if ((lay.Hdr.TexW % 4u) != 0u || (lay.Hdr.TexH % 4u) != 0u) {
		std::lock_guard<std::mutex> lock(g_log_mtx);
		std::fprintf(stderr, "ERROR: non-multiple-of-4 texture %ux%u in %s\n", lay.Hdr.TexW, lay.Hdr.TexH, in_path.string().c_str());
		if (stats != nullptr) stats->Failed.fetch_add(1, std::memory_order_relaxed);
		return false;
	}

	int const tex_w = int(lay.Hdr.TexW);
	int const tex_h = int(lay.Hdr.TexH);
	bool const has_detail = lay.DetailOffset != 0u;
	int const num_maps = has_detail ? 3 : 2;

	std::vector<GpuMeshFormat::Vertex> verts(lay.Hdr.VertexCount);
	std::memcpy(verts.data(), raw.data() + lay.VertsOffset, verts.size() * sizeof(GpuMeshFormat::Vertex));
	std::vector<uint32_t> indices(lay.Hdr.IndexCount);
	std::memcpy(indices.data(), raw.data() + lay.IndicesOffset, indices.size() * sizeof(uint32_t));

	std::vector<uint8_t> const used = GpuMeshFormat::Used_Texels(verts.data(), indices.data(), indices.size(), tex_w, tex_h);
	size_t const chain_rgba = GpuMeshFormat::Mip_Chain_Bytes(tex_w, tex_h);
	size_t const map_offsets[3] = { lay.AlbedoOffset, lay.MaskOffset, lay.DetailOffset };
	std::vector<uint8_t> rgba_chains[4];
	for (int k = 0; k < num_maps; ++k) {
		rgba_chains[k].resize(chain_rgba);
		GpuMeshFormat::Build_Mip_Chain(raw.data() + map_offsets[k], used, tex_w, tex_h, k == 0, rgba_chains[k].data());
	}
	if (has_detail) {
		GpuMeshFormat::Filter_Mip_Roughness(rgba_chains[1].data(), raw.data() + lay.DetailOffset, used, tex_w, tex_h);
	}

	bool has_night = false;
	uint64_t night_png_bytes = 0u;
	if (want_night) {
		std::vector<uint8_t> nraw;
		if (Read_File(night_path, nraw)) {
			night_png_bytes = nraw.size();
			int nw = 0, nh = 0, nc = 0;
			stbi_uc * const nrgba = stbi_load_from_memory(nraw.data(), int(nraw.size()), &nw, &nh, &nc, 4);
			if (nrgba != nullptr) {
				if (nw == tex_w && nh == tex_h) {
					rgba_chains[3].resize(chain_rgba);
					GpuMeshFormat::Build_Mip_Chain(nrgba, used, tex_w, tex_h, true, rgba_chains[3].data());
					has_night = true;
				} else {
					std::lock_guard<std::mutex> lock(g_log_mtx);
					std::fprintf(stderr, "WARN: night PNG %s dims %dx%d != %dx%d for %s\n",
						night_path.filename().string().c_str(), nw, nh, tex_w, tex_h, in_path.filename().string().c_str());
				}
				stbi_image_free(nrgba);
			}
		}
	}

	std::vector<uint8_t> bc7_chains[4];
	for (int k = 0; k < num_maps; ++k) {
		Encode_Mip_Chain_Bc7(rgba_chains[k].data(), tex_w, tex_h, k >= 1, threads, bc7_chains[k]);
	}
	if (has_night) {
		Encode_Mip_Chain_Bc7(rgba_chains[3].data(), tex_w, tex_h, false, threads, bc7_chains[3]);
	}

	GpuMeshFormat::Header out_hdr = lay.Hdr;
	out_hdr.Version = GpuMeshFormat::VERSION_2;
	out_hdr.Flags = (lay.Hdr.Flags & (GpuMeshFormat::FLAG_DETAIL | GpuMeshFormat::FLAG_TRACK | GpuMeshFormat::FLAG_SKIN))
		| GpuMeshFormat::FLAG_PREMIPPED
		| (has_night ? GpuMeshFormat::FLAG_NIGHT : 0u)
		| (uint32_t(GpuMeshFormat::TEXFMT_BC7) << GpuMeshFormat::TEXFMT_SHIFT);

	size_t const geo_bytes = lay.AlbedoOffset - GpuMeshFormat::HEADER_BYTES;
	size_t const way_bytes = (lay.TrackOffset != 0u) ? size_t(lay.Hdr.VertexCount) * GpuMeshFormat::WAY_BYTES : 0u;
	size_t const skin_bytes = (lay.SkinOffset != 0u) ? size_t(lay.Hdr.VertexCount) * GpuMeshFormat::SKIN_BYTES : 0u;
	size_t const total_maps = size_t(num_maps) + (has_night ? 1u : 0u);
	size_t const bc7_total = GpuMeshFormat::HEADER_BYTES + geo_bytes + bc7_chains[0].size() * total_maps + way_bytes + skin_bytes;
	std::vector<uint8_t> out_blob;
	out_blob.reserve(bc7_total);
	out_blob.insert(out_blob.end(), reinterpret_cast<uint8_t const *>(&out_hdr), reinterpret_cast<uint8_t const *>(&out_hdr) + sizeof(out_hdr));
	out_blob.insert(out_blob.end(), raw.begin() + std::ptrdiff_t(GpuMeshFormat::HEADER_BYTES), raw.begin() + std::ptrdiff_t(lay.AlbedoOffset));
	for (int k = 0; k < num_maps; ++k) {
		out_blob.insert(out_blob.end(), bc7_chains[k].begin(), bc7_chains[k].end());
	}
	if (has_night) {
		out_blob.insert(out_blob.end(), bc7_chains[3].begin(), bc7_chains[3].end());
	}
	if (way_bytes > 0u) {
		out_blob.insert(out_blob.end(), raw.begin() + std::ptrdiff_t(lay.TrackOffset), raw.begin() + std::ptrdiff_t(lay.TrackOffset + way_bytes));
	}
	if (skin_bytes > 0u) {
		out_blob.insert(out_blob.end(), raw.begin() + std::ptrdiff_t(lay.SkinOffset), raw.begin() + std::ptrdiff_t(lay.SkinOffset + skin_bytes));
	}

	if (verify) {
		GpuMeshFormat::Layout check_lay;
		if (!GpuMeshFormat::Validate_And_Parse(out_blob.data(), out_blob.size(), check_lay)) {
			std::lock_guard<std::mutex> lock(g_log_mtx);
			std::fprintf(stderr, "ERROR: output validation failed for %s\n", out_path.string().c_str());
			if (stats != nullptr) stats->Failed.fetch_add(1, std::memory_order_relaxed);
			return false;
		}
		double const p0 = Sample_Psnr_Level0(rgba_chains[0].data(), bc7_chains[0].data(), tex_w, tex_h);
		double const p1 = Sample_Psnr_Level0(rgba_chains[1].data(), bc7_chains[1].data(), tex_w, tex_h);
		double const p2 = has_detail ? Sample_Psnr_Level0(rgba_chains[2].data(), bc7_chains[2].data(), tex_w, tex_h) : 99.9;
		double const p3 = has_night ? Sample_Psnr_Level0(rgba_chains[3].data(), bc7_chains[3].data(), tex_w, tex_h) : 99.9;
		if (stats != nullptr) {
			stats->Record_Psnr(0, p0);
			stats->Record_Psnr(1, p1);
			if (has_detail) stats->Record_Psnr(2, p2);
			if (has_night) stats->Record_Psnr(3, p3);
		}
		double const ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		std::lock_guard<std::mutex> lock(g_log_mtx);
		if (has_night) {
			std::printf("OK %-24s %.1f MB -> %.1f MB (%.0f ms) +N PSNR A=%.2f M=%.2f D=%.2f N=%.2f dB\n",
				out_path.filename().string().c_str(),
				double(raw.size() + night_png_bytes) / (1024.0 * 1024.0),
				double(out_blob.size()) / (1024.0 * 1024.0),
				ms, p0, p1, p2, p3);
		} else {
			std::printf("OK %-24s %.1f MB -> %.1f MB (%.0f ms) PSNR A=%.2f M=%.2f D=%.2f dB\n",
				out_path.filename().string().c_str(),
				double(raw.size()) / (1024.0 * 1024.0),
				double(out_blob.size()) / (1024.0 * 1024.0),
				ms, p0, p1, p2);
		}
		std::fflush(stdout);
	} else {
		double const ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		if (stats == nullptr) {
			std::lock_guard<std::mutex> lock(g_log_mtx);
			std::printf("OK %-24s %.1f MB -> %.1f MB (%.0f ms)%s\n",
				out_path.filename().string().c_str(),
				double(raw.size() + night_png_bytes) / (1024.0 * 1024.0),
				double(out_blob.size()) / (1024.0 * 1024.0),
				ms, has_night ? " +N" : "");
			std::fflush(stdout);
		}
	}

	if (!Write_File_Atomic(out_path, out_blob)) {
		std::lock_guard<std::mutex> lock(g_log_mtx);
		std::fprintf(stderr, "ERROR: failed to write %s\n", out_path.string().c_str());
		if (stats != nullptr) stats->Failed.fetch_add(1, std::memory_order_relaxed);
		return false;
	}

	if (stats != nullptr) {
		int const done = stats->Ok.fetch_add(1, std::memory_order_relaxed) + 1;
		stats->BytesIn.fetch_add(raw.size() + night_png_bytes, std::memory_order_relaxed);
		stats->BytesOut.fetch_add(out_blob.size(), std::memory_order_relaxed);
		if (has_night) stats->NightEmbedded.fetch_add(1, std::memory_order_relaxed);
		if (!verify && (done % 50 == 0)) {
			std::lock_guard<std::mutex> lock(g_log_mtx);
			std::printf("PROGRESS ok=%d skip=%d fail=%d night=%d (%.2f -> %.2f GB)\n",
				done,
				stats->Skipped.load(std::memory_order_relaxed),
				stats->Failed.load(std::memory_order_relaxed),
				stats->NightEmbedded.load(std::memory_order_relaxed),
				double(stats->BytesIn.load(std::memory_order_relaxed)) / (1024.0 * 1024.0 * 1024.0),
				double(stats->BytesOut.load(std::memory_order_relaxed)) / (1024.0 * 1024.0 * 1024.0));
			std::fflush(stdout);
		}
	}
	return true;
}

}	// namespace

int main(int argc, char ** argv)
{
	// Configure global AVPCL flags once before any worker thread runs.
	AVPCL::mode_rgb = false;
	AVPCL::flag_premult = false;
	AVPCL::flag_nonuniform = false;
	AVPCL::flag_nonuniform_ati = false;

	fs::path in_dir, out_dir, list_file, night_file, manifest_file;
	std::vector<std::string> positional;
	int threads = int(std::max(1u, std::thread::hardware_concurrency()));
	int jobs = 1;
	bool skip_existing = false;
	bool verify = false;

	for (int i = 1; i < argc; ++i) {
		std::string arg = argv[i];
		if (arg == "--in-dir" && i + 1 < argc) {
			in_dir = argv[++i];
		} else if (arg == "--out-dir" && i + 1 < argc) {
			out_dir = argv[++i];
		} else if (arg == "--list" && i + 1 < argc) {
			list_file = argv[++i];
		} else if (arg == "--night" && i + 1 < argc) {
			night_file = argv[++i];
		} else if (arg == "--manifest" && i + 1 < argc) {
			manifest_file = argv[++i];
		} else if (arg == "--threads" && i + 1 < argc) {
			threads = std::max(1, std::atoi(argv[++i]));
		} else if (arg == "--jobs" && i + 1 < argc) {
			jobs = std::clamp(std::atoi(argv[++i]), 1, 16);
		} else if (arg == "--skip-existing") {
			skip_existing = true;
		} else if (arg == "--verify") {
			verify = true;
		} else {
			positional.push_back(std::move(arg));
		}
	}

	if (!in_dir.empty() && !out_dir.empty()) {
		std::unordered_map<std::string, std::string> night_map;
		if (!manifest_file.empty()) {
			night_map = Parse_Night_Manifest(manifest_file);
			std::printf("Manifest night pairs loaded: %zu\n", night_map.size());
			std::fflush(stdout);
		}
		std::vector<std::string> names;
		if (!list_file.empty()) {
			std::ifstream lf(list_file);
			if (!lf) {
				std::fprintf(stderr, "ERROR: cannot open list file %s\n", list_file.string().c_str());
				return 1;
			}
			std::string line;
			while (std::getline(lf, line)) {
				line = Trim(line);
				if (!line.empty()) names.push_back(std::move(line));
			}
		} else {
			for (auto const & entry : fs::directory_iterator(in_dir)) {
				if (entry.is_regular_file()) {
					std::string ext = To_Upper(entry.path().extension().string());
					if (ext == ".TSM") names.push_back(entry.path().filename().string());
				}
			}
			std::sort(names.begin(), names.end());
		}

		auto const t_start = std::chrono::steady_clock::now();
		Stats stats;
		int const active_jobs = std::min(jobs, std::max(1, int(names.size())));
		int const threads_per_job = std::max(1, threads / active_jobs);
		std::atomic<size_t> next_idx{ 0 };
		std::vector<std::thread> workers;
		workers.reserve(size_t(active_jobs));
		for (int j = 0; j < active_jobs; ++j) {
			workers.emplace_back([&]() {
				for (;;) {
					size_t const i = next_idx.fetch_add(1, std::memory_order_relaxed);
					if (i >= names.size()) break;
					std::string const & nm = names[i];
					fs::path const src = in_dir / nm;
					if (!fs::is_regular_file(src)) {
						std::lock_guard<std::mutex> lock(g_log_mtx);
						std::fprintf(stderr, "WARN: missing %s\n", src.string().c_str());
						continue;
					}
					fs::path np;
					auto it = night_map.find(To_Upper(nm));
					if (it != night_map.end()) {
						np = in_dir / it->second;
					}
					Transcode_One(src, out_dir / nm, np, threads_per_job, skip_existing, verify, &stats);
				}
			});
		}
		for (auto & th : workers) th.join();

		double const secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
		std::printf("Done: %d succeeded, %d skipped, %d failed, %d with FLAG_NIGHT (%.2f -> %.2f GB) in %.1f s\n",
			stats.Ok.load(), stats.Skipped.load(), stats.Failed.load(), stats.NightEmbedded.load(),
			double(stats.BytesIn.load()) / (1024.0 * 1024.0 * 1024.0),
			double(stats.BytesOut.load()) / (1024.0 * 1024.0 * 1024.0),
			secs);
		if (verify) {
			static char const * const NAMES[4] = { "A", "M", "D", "N" };
			std::printf("Min PSNR:");
			for (int c = 0; c < 4; ++c) {
				if (stats.HasPsnr[c]) std::printf(" %s=%.2f", NAMES[c], stats.MinPsnr[c]);
			}
			std::printf(" dB\n");
		}
		return stats.Failed.load() == 0 ? 0 : 1;
	}

	if (positional.size() == 2) {
		return Transcode_One(positional[0], positional[1], night_file, threads, skip_existing, verify, nullptr) ? 0 : 1;
	}

	std::fprintf(stderr,
		"Usage:\n"
		"  tsm_compress in.tsm out.tsm [--night path.png] [--threads N] [--skip-existing] [--verify]\n"
		"  tsm_compress --in-dir DIR --out-dir DIR [--list FILE] [--manifest buildings.ini] [--jobs N] [--threads N] [--skip-existing] [--verify]\n");
	return 1;
}
