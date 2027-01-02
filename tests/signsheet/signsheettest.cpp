/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The loop of a sign laid out in the texture that its wall is painted with (signsheetmath.h, signsheetbc7.h).

#include "signsheetbc7.h"
#include "signsheetmath.h"
#include "zstdfile.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	Failures += condition ? 0 : 1;
}

SignSheetMath::Picture Bar(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t shine)
{
	SignSheetMath::Picture p;
	p.X = x;
	p.Y = y;
	p.W = w;
	p.H = h;
	for (int i = 0; i < w * h; i++) {
		p.Rgba.insert(p.Rgba.end(), { r, g, b, 255 });
		p.Emissive.push_back(shine);
	}
	return p;
}

uint32_t Next_Rng(uint32_t & state)
{
	state = state * 1664525u + 1013904223u;
	return(state);
}

}

int main(void)
{
	using namespace SignSheetMath;

	// Three pictures of four texels a pixel; the second one is empty and the third stands elsewhere.
	std::vector<Picture> loop(3);
	loop[0] = Bar(40, 80, 80, 8, 255, 0, 200, 255);
	loop[2] = Bar(60, 96, 80, 8, 0, 255, 255, 0);
	Layout const lay = Plan(loop, 4);
	Check(lay.Valid() && lay.X == 10 && lay.Y == 20 && lay.W == 25 && lay.H == 6, "the box holds all pictures of the loop, in pixels of the world");
	Check(lay.Scale == 4 && lay.LightScale == 2 && lay.Count == 3 && lay.Unique == 3, "a small loop keeps every texel");
	bool apart = true;
	for (int i = 0; i < 3; i++) {
		float x = 0.0f, y = 0.0f;
		lay.Light_At(i, x, y);
		apart = apart && y >= float(lay.LightTop) && x + float(lay.LightW) <= float(lay.Width) && y + float(lay.LightH) <= float(lay.Height);
		apart = apart && float((i / lay.Columns + 1) * lay.CellH) <= float(lay.LightTop) && (i % lay.Columns + 1) * lay.CellW <= lay.Width;
	}
	Check(apart, "no cell lies on another or beyond the texture");

	std::vector<uint8_t> const texels = Paint(lay, loop, 4);
	auto const at = [&](float x, float y, int c) { return int(texels[(size_t(y) * size_t(lay.Width) + size_t(x)) * 4u + size_t(c)]); };
	// A place in pixels from the box's corner with the glow's reach, as the shader counts.
	auto const colour = [&](int picture, float px, float py, int c) {
		float x = 0.0f, y = 0.0f;
		lay.Colour_At(picture, x, y);
		return at(x + px * float(lay.Scale), y + py * float(lay.Scale), c);
	};
	auto const light = [&](int picture, float px, float py, int c) {
		float x = 0.0f, y = 0.0f;
		lay.Light_At(picture, x, y);
		return at(x + px * float(lay.LightScale), y + py * float(lay.LightScale), c);
	};
	float const h = float(HALO);
	Check(colour(0, h + 10.0f, h + 1.0f, 0) == 255 && colour(0, h + 10.0f, h + 1.0f, 2) == 200 && colour(0, h + 10.0f, h + 1.0f, 3) == 255, "the art lies where the shader looks for it");
	Check(colour(0, h - 1.0f, h + 1.0f, 3) == 0 && colour(0, h + 10.0f, h + 3.0f, 3) == 0, "and is clear beside it");
	Check(colour(1, h + 10.0f, h + 1.0f, 3) == 0 && colour(2, h + 10.0f, h + 5.0f, 1) == 255, "every picture has its own cell");
	Check(light(0, h + 10.0f, h + 1.0f, 3) == 255 && light(2, h + 10.0f, h + 5.0f, 3) == 0, "the light cell tells what shines from what does not");
	int const close = light(0, h + 10.0f, h + 3.5f, 0), farther = light(0, h + 10.0f, h + 6.0f, 0), rim = light(0, 0.0f, 0.0f, 0);
	Check(close > farther && farther > 0 && rim == 0, "the glow falls off around the strip and ends before the cell does");
	Check(light(0, h + 10.0f, h + 3.5f, 1) == 0 && light(2, h + 10.0f, h + 8.0f, 1) == 0, "it has the strip's colour, and paint gives none");
	Check(texels.size() == Rgba8_Chain_Bytes(lay.Width, lay.Height), "all smaller sizes are there");

	// Equal pictures in a blinking loop share one cell with identical colour and light lookups.
	Picture const bar_a = Bar(40, 80, 80, 8, 255, 40, 180, 255);
	Picture bar_b = Bar(60, 96, 80, 8, 0, 220, 255, 0);
	Picture bar_b_no_emis = bar_b;
	bar_b_no_emis.Emissive.clear();
	std::vector<Picture> blink = { bar_a, Picture{}, bar_b, bar_a, Picture{}, bar_b_no_emis, bar_a };
	Layout const blink_lay = Plan(blink, 4);
	Check(blink_lay.Valid() && blink_lay.Count == 7 && blink_lay.Unique == 3, "equal pictures (including empty and zero-emissive) share one cell");
	float ax0 = 0, ay0 = 0, ax3 = 0, ay3 = 0, ax6 = 0, ay6 = 0, lx2 = 0, ly2 = 0, lx5 = 0, ly5 = 0;
	blink_lay.Colour_At(0, ax0, ay0);
	blink_lay.Colour_At(3, ax3, ay3);
	blink_lay.Colour_At(6, ax6, ay6);
	blink_lay.Light_At(2, lx2, ly2);
	blink_lay.Light_At(5, lx5, ly5);
	Check(ax0 == ax3 && ay0 == ay3 && ax0 == ax6 && ay0 == ay6 && lx2 == lx5 && ly2 == ly5, "Colour_At and Light_At map duplicate pictures to the shared cell");
	std::vector<uint8_t> const blink_tex = Paint(blink_lay, blink, 4);
	auto const b_col = [&](int pic, float px, float py, int c) {
		float x = 0, y = 0;
		blink_lay.Colour_At(pic, x, y);
		return int(blink_tex[(size_t(y + py * float(blink_lay.Scale)) * size_t(blink_lay.Width) + size_t(x + px * float(blink_lay.Scale))) * 4u + size_t(c)]);
	};
	Check(b_col(3, h + 10.0f, h + 1.0f, 0) == 255 && b_col(5, h + 10.0f, h + 5.0f, 1) == 220 && b_col(4, h + 10.0f, h + 1.0f, 3) == 0,
		"deduplicated cells paint exact art for every frame");

	// In slices, every byte goes to the card once and in order, each in whole rows (RGBA8) or whole 4x4 block rows (BC7).
	int const sides[4][2] = { { lay.Width, lay.Height }, { 2904, 1448 }, { 1248, 1872 }, { 8, 8192 } };
	for (auto const & side : sides) {
		size_t const all_rgba = Rgba8_Chain_Bytes(side[0], side[1]);
		size_t const all_bc7 = Bc7_Chain_Bytes(side[0], side[1]);
		for (size_t const most : { size_t(1), size_t(100000), size_t(2) << 20, size_t(1) << 30 }) {
			size_t at_b = 0;
			bool right = true;
			for (Slice s = Next_Slice(side[0], side[1], {}, most, false); s.Rows > 0; s = Next_Slice(side[0], side[1], s, most, false)) {
				right = right && s.At == at_b && s.Width == std::max(1, side[0] >> s.Mip) && s.Y + s.Rows <= std::max(1, side[1] >> s.Mip)
					&& s.Bytes == size_t(s.Width) * size_t(s.Rows) * 4u && (s.Bytes <= most || s.Rows == 1);
				at_b += s.Bytes;
			}
			Check(right && at_b == all_rgba, "an RGBA8 sheet goes to the card in slices without a gap");

			at_b = 0;
			right = true;
			for (Slice s = Next_Slice(side[0], side[1], {}, most, true); s.Rows > 0; s = Next_Slice(side[0], side[1], s, most, true)) {
				int const mw = std::max(1, side[0] >> s.Mip);
				int const mh = std::max(1, side[1] >> s.Mip);
				int const bw = (mw + 3) / 4;
				int const bh = (mh + 3) / 4;
				right = right && s.At == at_b && s.Width == bw * 4 && (s.Y % 4) == 0 && (s.Rows % 4) == 0 && s.Rows >= 4
					&& s.Y + s.Rows <= bh * 4 && s.Bytes == size_t(bw) * size_t(s.Rows / 4) * 16u
					&& (s.Bytes <= most || s.Rows == 4);
				at_b += s.Bytes;
			}
			Check(right && at_b == all_bc7, "a BC7 sheet goes to the card in whole block rows without a gap");
		}
	}

	// BC7 encoder/decoder round-trip: zero, constant (same & mixed parity), alpha-edge L-shape, two-colour, and pseudo-random blocks.
	{
		uint8_t src[64] = {}, blk[16] = {}, dec[64] = {};
		uint32_t err0 = SignSheetBc7::Encode_Block(src, blk);
		bool ok0 = SignSheetBc7::Decode_Block(blk, dec);
		Check(ok0 && err0 == 0u && std::memcmp(src, dec, 64u) == 0, "BC7 encodes an all-zero block with zero error");

		uint8_t const const_cases[3][4] = { { 120, 44, 200, 254 }, { 12, 35, 198, 255 }, { 255, 0, 128, 255 } };
		bool const_ok = true;
		for (int c = 0; c < 3; ++c) {
			for (int i = 0; i < 16; ++i) std::memcpy(src + i * 4, const_cases[c], 4u);
			uint32_t const e = SignSheetBc7::Encode_Block(src, blk);
			bool const d_ok = SignSheetBc7::Decode_Block(blk, dec);
			uint32_t check = 0u;
			int max_d = 0;
			for (int i = 0; i < 64; ++i) {
				int const d = std::abs(int(src[i]) - int(dec[i]));
				check += uint32_t(d * d);
				max_d = std::max(max_d, d);
			}
			const_ok = const_ok && d_ok && check == e && (c < 2 ? max_d == 0 : max_d <= 1);
		}
		Check(const_ok, "BC7 constant blocks round-trip accurately across parities");

		// Premultiplied opaque gradient beside transparent edge (the neon sign L-shape case).
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				uint8_t * const p = src + (r * 4 + c) * 4;
				if (c < 2) {
					p[0] = uint8_t(40 + r * 70);
					p[1] = uint8_t(30 + r * 65);
					p[2] = uint8_t(20 + r * 45);
					p[3] = 255u;
				} else {
					p[0] = p[1] = p[2] = p[3] = 0u;
				}
			}
		}
		uint32_t const edge_err = SignSheetBc7::Encode_Block(src, blk);
		bool const edge_ok = SignSheetBc7::Decode_Block(blk, dec);
		int transparent_bleed = 0;
		for (int r = 0; r < 4; ++r) {
			for (int c = 2; c < 4; ++c) {
				transparent_bleed = std::max(transparent_bleed, int(dec[(r * 4 + c) * 4 + 3]));
			}
		}
		Check(edge_ok && transparent_bleed == 0 && SignSheetBc7::Psnr(edge_err, 16u) > 40.0,
			"BC7 keeps transparent edge crisp beside a shaded opaque neon strip");

		// 1000 deterministic blocks exercising all modes (full and fast): exact SSE agreement with Decode_Block.
		uint32_t rng = 0x12345678u;
		bool all_sse_ok = true;
		for (int t = 0; t < 1000; ++t) {
			bool const opaque = (t % 3 == 0);
			bool const fast_mode = (t >= 700);
			for (int i = 0; i < 16; ++i) {
				src[i * 4 + 0] = uint8_t(Next_Rng(rng) >> 24);
				src[i * 4 + 1] = uint8_t(Next_Rng(rng) >> 24);
				src[i * 4 + 2] = uint8_t(Next_Rng(rng) >> 24);
				src[i * 4 + 3] = opaque ? 255u : ((t % 3 == 1 && (i & 2)) ? 0u : uint8_t(Next_Rng(rng) >> 24));
			}
			uint32_t const reported = SignSheetBc7::Encode_Block(src, blk, fast_mode);
			if (!SignSheetBc7::Decode_Block(blk, dec)) {
				all_sse_ok = false;
				break;
			}
			uint32_t actual = 0u;
			for (int i = 0; i < 64; ++i) {
				int const d = int(src[i]) - int(dec[i]);
				actual += uint32_t(d * d);
			}
			if (actual != reported) {
				all_sse_ok = false;
				break;
			}
		}
		Check(all_sse_ok, "BC7 encoder SSE matches decoder across 1000 mixed blocks (full and fast)");

		// Painted sign sheet compresses cleanly well above 42 dB (colour full, light fast), and tail mips match Decode_Block.
		std::vector<uint8_t> bc7_m0(SignSheetBc7::Mip_Bytes(lay.Width, lay.Height));
		uint64_t col_sq = 0u, light_sq = 0u;
		SignSheetBc7::Encode_Mip(texels.data(), lay.Width, lay.LightTop, bc7_m0.data(), &col_sq, nullptr, false);
		SignSheetBc7::Encode_Mip(texels.data() + size_t(lay.Width) * size_t(lay.LightTop) * 4u, lay.Width, lay.Height - lay.LightTop,
			bc7_m0.data() + SignSheetBc7::Mip_Bytes(lay.Width, lay.LightTop), &light_sq, nullptr, true);
		Check(SignSheetBc7::Psnr(col_sq, size_t(lay.Width) * size_t(lay.LightTop)) >= 42.0
			&& SignSheetBc7::Psnr(light_sq, size_t(lay.Width) * size_t(lay.Height - lay.LightTop)) >= 42.0,
			"a painted sign sheet encodes above 42 dB in both colour and fast light cells");

		// Non-multiple-of-4 tail mip (7x5) encodes without overrun and reports exact valid-pixel SSE.
		std::vector<uint8_t> tail(7u * 5u * 4u);
		for (size_t i = 0; i < tail.size(); ++i) tail[i] = uint8_t((i * 37u + 13u) & 255u);
		std::vector<uint8_t> tail_bc7(SignSheetBc7::Mip_Bytes(7, 5));
		uint64_t tail_sq = 0u;
		SignSheetBc7::Encode_Mip(tail.data(), 7, 5, tail_bc7.data(), &tail_sq);
		uint64_t check_tail_sq = 0u;
		for (int by = 0; by < 2; ++by) {
			for (int bx = 0; bx < 2; ++bx) {
				SignSheetBc7::Decode_Block(tail_bc7.data() + (by * 2 + bx) * 16, dec);
				for (int r = 0; r < 4 && by * 4 + r < 5; ++r) {
					for (int c = 0; c < 4 && bx * 4 + c < 7; ++c) {
						for (int ch = 0; ch < 4; ++ch) {
							int const d = int(tail[((by * 4 + r) * 7 + (bx * 4 + c)) * 4 + ch]) - int(dec[(r * 4 + c) * 4 + ch]);
							check_tail_sq += uint64_t(d * d);
						}
					}
				}
			}
		}
		Check(tail_sq == check_tail_sq, "BC7 tail mip (7x5) reports exact error over valid texels");
	}

	// Bounds: Plan_Bounds matches Plan on distinct loops, and Has_Room counts held + pending + next.
	{
		Layout const est = Plan_Bounds(40, 80, 140, 104, 3, 4);
		Check(est.Valid() && est.Width == lay.Width && est.Height == lay.Height, "Plan_Bounds matches Plan without unpacking pixels");
		size_t const room = size_t(512) << 20;
		size_t const m10 = size_t(10) << 20;
		int64_t const gpu24 = int64_t(22000) << 20;
		int64_t const gpu8 = int64_t(7500) << 20;
		Check(Has_Room(room - 2 * m10, m10, m10, room, gpu24, int64_t(8000) << 20), "Has_Room allows a sheet that fits with pending work");
		Check(!Has_Room(room - 2 * m10, m10, m10 + 1u, room, gpu24, int64_t(8000) << 20), "Has_Room rejects when held + pending + next exceeds ROOM_BYTES");
		int64_t const reserve8 = std::max(int64_t(512) << 20, gpu8 / 8);
		Check(!Has_Room(m10, m10, m10, room, gpu8, gpu8 - reserve8 - int64_t(2 * m10)), "Has_Room counts pending + next against GPU spare memory");
		Check(Has_Room(m10, m10, m10, room, gpu8, gpu8 - reserve8 - int64_t(2 * m10) - 1), "Has_Room admits when GPU spare memory exceeds reserve + pending + next");
		Check(!Has_Room(m10, SIZE_MAX - 10u, m10, room, gpu24, 0), "Has_Room resists size_t overflow");
		Check(Kept_Bytes(0) == size_t(128) << 20 && Kept_Bytes(int64_t(7168) << 20) == size_t(128) << 20, "Kept_Bytes: 8 GB tier is 128 MiB");
		Check(Kept_Bytes(int64_t(11264) << 20) == size_t(192) << 20 && Kept_Bytes(int64_t(15360) << 20) == size_t(256) << 20, "Kept_Bytes: 12 GB and 16 GB tiers are 192 and 256 MiB");
		Check(Kept_Bytes(int64_t(21840) << 20) == size_t(384) << 20, "Kept_Bytes: 24 GB tier is 384 MiB");
		Check(Idle_Evict_Seconds(int64_t(7168) << 20) == 6.0
			&& Idle_Evict_Seconds(int64_t(11264) << 20) == 10.0
			&& Idle_Evict_Seconds(int64_t(15360) << 20) == 20.0
			&& Idle_Evict_Seconds(int64_t(21840) << 20) == 60.0,
			"Idle_Evict_Seconds scales 6 / 10 / 20 / 60 s by card tier");
		Check(Loop_Range_Valid(0, 1) && Loop_Range_Valid(0, 256) && !Loop_Range_Valid(0, 257) && !Loop_Range_Valid(-1, 4) && !Loop_Range_Valid(4, 4),
			"Loop_Range_Valid accepts 1..256 frames only");
		Check(!Room_Hold_Active(false, 100u, 100u) && Room_Hold_Active(true, 100u, 100u) && Room_Hold_Active(true, 699u, 100u) && !Room_Hold_Active(true, 700u, 100u),
			"Room_Hold_Active holds off for 600 pictures after a Has_Room failure");

		// Worker_Count: quarter of hardware threads, 2..8 loading and 2..4 playing.
		Check(Worker_Count(0u, true) == 2u && Worker_Count(4u, true) == 2u && Worker_Count(16u, true) == 4u
			&& Worker_Count(24u, true) == 6u && Worker_Count(32u, true) == 8u && Worker_Count(64u, true) == 8u,
			"Worker_Count clamps loading workers to 2..8 (quarter of hw threads)");
		Check(Worker_Count(0u, false) == 2u && Worker_Count(8u, false) == 2u && Worker_Count(12u, false) == 3u
			&& Worker_Count(16u, false) == 4u && Worker_Count(32u, false) == 4u,
			"Worker_Count clamps playing workers to 2..4 (quarter of hw threads)");

		// Higher_Priority: InView > Ahead > Stale; InView newest then largest; Ahead nearest then smaller.
		RequestRank const iv_old_big{ Priority::InView, 10u, 0.0f, 8u << 20, 1u };
		RequestRank const iv_new_small{ Priority::InView, 14u, 0.0f, 1u << 20, 2u };
		RequestRank const iv_new_big{ Priority::InView, 15u, 0.0f, 6u << 20, 3u };
		RequestRank const ahead_near{ Priority::Ahead, 15u, 0.25f, 4u << 20, 4u };
		RequestRank const ahead_far{ Priority::Ahead, 15u, 1.50f, 1u << 20, 5u };
		RequestRank const ahead_near_small{ Priority::Ahead, 15u, 0.25f, 1u << 20, 6u };
		RequestRank const stale_near{ Priority::Stale, 10u, 0.0f, 1u << 20, 7u };
		Check(Higher_Priority(iv_old_big, ahead_near) && Higher_Priority(ahead_far, stale_near) && !Higher_Priority(ahead_near, iv_old_big),
			"Higher_Priority ranks InView before Ahead before Stale");
		Check(Higher_Priority(iv_new_small, iv_old_big) && Higher_Priority(iv_new_big, iv_new_small) && !Higher_Priority(iv_new_small, iv_new_big),
			"Higher_Priority prefers newest InView bucket, then largest sheet (LPT)");
		Check(Higher_Priority(ahead_near, ahead_far) && Higher_Priority(ahead_near_small, ahead_near),
			"Higher_Priority ranks Ahead nearest first, then smaller sheets first");

		// Ahead_Fits_Kept: look-ahead stops at Kept_Bytes and resists overflow.
		size_t const kept = size_t(112) << 20;
		Check(Ahead_Fits_Kept(size_t(80) << 20, size_t(20) << 20, size_t(12) << 20, kept)
			&& !Ahead_Fits_Kept(size_t(80) << 20, size_t(20) << 20, (size_t(12) << 20) + 1u, kept)
			&& !Ahead_Fits_Kept(size_t(10) << 20, SIZE_MAX - 5u, size_t(1) << 20, kept),
			"Ahead_Fits_Kept stops out-of-view work at Kept_Bytes without overflow");

		// Should_Release_On_Theater_Change: frees finished idle sheets from older match only.
		Check(Should_Release_On_Theater_Change(1024u, false, 99u, 100u)
			&& !Should_Release_On_Theater_Change(0u, false, 99u, 100u)
			&& !Should_Release_On_Theater_Change(1024u, true, 99u, 100u)
			&& !Should_Release_On_Theater_Change(1024u, false, 100u, 100u),
			"Should_Release_On_Theater_Change releases only finished sheets older than match mark");

		// Stand_In_Page_Fits and Stand_In_Emissive: bounded 24 MiB stand-in page room and smoothstep(0.06, 0.14).
		Check(Stand_In_Page_Fits(STAND_IN_PAGE_TEXELS - 1000u, 1000u)
			&& !Stand_In_Page_Fits(STAND_IN_PAGE_TEXELS - 1000u, 1001u)
			&& !Stand_In_Page_Fits(SIZE_MAX - 10u, 20u),
			"Stand_In_Page_Fits caps 2x sign stand-ins at ~24 MiB without overflow");
		bool mono = true;
		for (int v = 1; v < 256; ++v) {
			mono = mono && Stand_In_Emissive(uint8_t(v)) >= Stand_In_Emissive(uint8_t(v - 1));
		}
		Check(mono && Stand_In_Emissive(0u) == 0u && Stand_In_Emissive(15u) == 0u
			&& Stand_In_Emissive(25u) > 64u && Stand_In_Emissive(25u) < 192u
			&& Stand_In_Emissive(36u) == 255u && Stand_In_Emissive(255u) == 255u,
			"Stand_In_Emissive matches gpumesh_sign.sh smoothstep(0.06, 0.14) monotonically");

		// Stand_In_Key and Stand_In_Colour: neutral by day / identity grade / zero emissive; matches Mesh_Own_Light at Tokyo night.
		StandInLook const inactive{};
		StandInLook const day_look{ true, { 0.6025f, 0.6810f, 0.9105f }, 0.0f, 0.0f };
		StandInLook const neutral_grade{ true, { 1.0f, 1.0f, 1.0f }, 1.0f, 1.28f };
		StandInLook const night_tokyo{ true, { 0.6025f, 0.6810f, 0.9105f }, 1.0f, 1.28f };
		StandInLook const night_other{ true, { 0.75f, 0.75f, 0.90f }, 1.0f, 1.28f };
		Check(Stand_In_Key(inactive) == 0u && Stand_In_Key(day_look) == 1u && Stand_In_Key(neutral_grade) == 1u
			&& Stand_In_Key(night_tokyo) > 1u && Stand_In_Key(night_tokyo) != Stand_In_Key(night_other),
			"Stand_In_Key distinguishes inactive, day/neutral, and distinct night grades");

		uint8_t r0 = 245u, g0 = 87u, b0 = 188u;
		Stand_In_Colour(r0, g0, b0, 255u, day_look);
		Stand_In_Colour(r0, g0, b0, 255u, neutral_grade);
		Stand_In_Colour(r0, g0, b0, 0u, night_tokyo);
		Check(r0 == 245u && g0 == 87u && b0 == 188u, "Stand_In_Colour leaves day, neutral-grade, and non-emissive pixels unchanged");

		uint8_t const samples[4][3] = {
			{ 245u, 87u, 188u },	// Pink neon (TKARC2S_AN)
			{ 22u, 144u, 174u },	// Teal neon (TKARC2S_AN / TKAKI1E_AN)
			{ 136u, 112u, 32u },	// Yellow rooftop board (TKAKI1E_AN)
			{ 200u, 200u, 200u },	// White billboard text (TKAKI1E_BN)
		};
		bool match_mesh = true;
		for (auto const & s : samples) {
			uint8_t sr = s[0], sg = s[1], sb = s[2];
			Stand_In_Colour(sr, sg, sb, 255u, night_tokyo);
			float const grade[3] = { night_tokyo.Grade[0], night_tokyo.Grade[1], night_tokyo.Grade[2] };
			// Sprite shader (min(stored * 1.28, 1)) followed by GpuPost_Submit_Grade (* grade).
			float const sp[3] = {
				std::min((float(sr) / 255.0f) * 1.28f, 1.0f) * grade[0],
				std::min((float(sg) / 255.0f) * 1.28f, 1.0f) * grade[1],
				std::min((float(sb) / 255.0f) * 1.28f, 1.0f) * grade[2],
			};
			// Sheet shader (Mesh_Own_Light(min(paint * 1.28, 1))) followed by GpuPost_Submit_Grade (* grade).
			float const lit[3] = {
				std::min((float(s[0]) / 255.0f) * 1.28f, 1.0f),
				std::min((float(s[1]) / 255.0f) * 1.28f, 1.0f),
				std::min((float(s[2]) / 255.0f) * 1.28f, 1.0f),
			};
			float const kept[3] = { lit[0] / grade[0], lit[1] / grade[1], lit[2] / grade[2] };
			float const norm = std::max({ kept[0], kept[1], kept[2], 1.0f });
			for (int c = 0; c < 3; ++c) {
				float const sh = (kept[c] / norm) * grade[c];
				if (std::abs(sp[c] - sh) * 255.0f > 2.0f) {
					match_mesh = false;
				}
			}
		}
		Check(match_mesh, "Stand_In_Colour matches gpumesh_common.sh Mesh_Own_Light after world grade within 2/255");
	}

	// Tokyo neon detection and steady collapse: fills spatial chase troughs, rejects 1-frame spikes,
	// preserves damaged dead bands, and maps all loop frames to cell 0.
	{
		Check(Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAKI1E_AN.TKY.TC32")
			&& Is_Tokyo_Neon_File("F:/SUN/HD/Sprites/tkmediw_ad.tky.tc32")
			&& Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAN_NV1A.TKY.TC32")
			&& Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAN_MARQD.TKY.TC32"),
			"Is_Tokyo_Neon_File detects Tokyo neon _AN, _AD, and modular neon TKAN_* files");
		Check(!Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAKI1E_BN.TKY.TC32")
			&& !Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKMEDIS_WN.TKY.TC32")
			&& !Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAN_JUMB.TKY.TC32")
			&& !Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAN_W3NN.TKY.TC32")
			&& !Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAN_CRAN.TKY.TC32")
			&& !Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\TKAN_RBRD.TKY.TC32")
			&& !Is_Tokyo_Neon_File("C:\\Westwood\\SUN\\HD\\Sprites\\GAPOWR_A.TEM.TC32"),
			"Is_Tokyo_Neon_File excludes Tokyo billboards, weather screens, station/port anims, and classic faction buildings");

		// 8-frame scanning wave across 4 pixels:
		//  px 0: chases across frames (lit 210 on 5 frames, dim 40 on 3 frames) -> collapses steady 210
		//  px 1: single-frame sheen spike (255 on 1 frame, 180 on 5 frames, 40 on 2 frames) -> rejects 255 spike, picks 180
		//  px 2: damaged dead band (dim 30 on 7 frames, 255 spark on 1 frame) -> preserves dark 30
		//  px 3: 1-frame transient spark on transparent background -> stays transparent
		std::vector<Picture> scan_loop(8);
		for (int f = 0; f < 8; ++f) {
			Picture & p = scan_loop[size_t(f)];
			p.X = 16; p.Y = 32; p.W = 4; p.H = 1;
			p.Rgba.assign(16u, 0u);
			p.Emissive.assign(4u, 0u);
			auto const set_px = [&](int x, uint8_t r, uint8_t g, uint8_t b, uint8_t a, uint8_t e) {
				p.Rgba[size_t(x) * 4u + 0u] = r;
				p.Rgba[size_t(x) * 4u + 1u] = g;
				p.Rgba[size_t(x) * 4u + 2u] = b;
				p.Rgba[size_t(x) * 4u + 3u] = a;
				p.Emissive[size_t(x)] = e;
			};
			bool const lit0 = (f < 5);
			set_px(0, lit0 ? 210u : 40u, 20u, lit0 ? 180u : 30u, 255u, lit0 ? 220u : 40u);
			uint8_t const v1 = (f == 3) ? 255u : ((f < 6) ? 180u : 40u);
			set_px(1, v1, v1, 20u, 255u, (f == 3) ? 255u : ((f < 6) ? 190u : 35u));
			bool const spk2 = (f == 3);
			set_px(2, spk2 ? 255u : 30u, spk2 ? 230u : 25u, spk2 ? 140u : 20u, 255u, spk2 ? 255u : 10u);
			if (f == 3) {
				set_px(3, 255u, 255u, 200u, 255u, 255u);
			}
		}
		Picture const steady = Collapse_Steady(scan_loop);
		Check(steady.X == 16 && steady.Y == 32 && steady.W == 4 && steady.H == 1, "Collapse_Steady keeps union bounds");
		Check(steady.Rgba[0] == 210u && steady.Emissive[0] == 220u, "Collapse_Steady fills spatial scan troughs evenly");
		Check(steady.Rgba[4] == 180u && steady.Emissive[1] == 190u, "Collapse_Steady rejects single-frame overexposed spikes");
		Check(steady.Rgba[8] == 30u && steady.Emissive[2] == 10u, "Collapse_Steady keeps damaged dead bands dark despite 1-frame sparks");
		Check(steady.Rgba[15] == 0u && steady.Emissive[3] == 0u, "Collapse_Steady drops 1-frame transparent-background sparks");

		Layout const slay = Plan_Steady(steady, 8, 4);
		bool all_cell0 = slay.Valid() && slay.Count == 8 && slay.Unique == 1;
		for (int f = 0; f < 8; ++f) {
			all_cell0 = all_cell0 && (slay.Cell_Of(f) == 0);
		}
		Check(all_cell0, "Plan_Steady maps every frame of the loop onto a single unique cell");
		std::vector<Picture> one(1u, steady);
		std::vector<uint8_t> const stex = Paint(slay, one, 4);
		Check(stex.size() == Rgba8_Chain_Bytes(slay.Width, slay.Height), "Paint accepts a 1-picture vector for a multi-frame steady layout");
	}

	// A loop too large for its texture is kept at half the size; nothing to draw is no sheet.
	std::vector<Picture> large(24);
	for (Picture & p : large) {
		p.W = 1200;
		p.H = 900;
	}
	Layout const half = Plan(large, 4);
	Check(half.Valid() && half.Scale == 4 && half.Unique == 1, "identical large pictures collapse to one cell at full scale");
	for (size_t i = 0; i < large.size(); ++i) {
		large[i].X = int(i);
	}
	Layout const half_distinct = Plan(large, 4);
	Check(half_distinct.Valid() && half_distinct.Scale < 4 && size_t(half_distinct.Width) * size_t(half_distinct.Height) <= TEXELS_MAX,
		"a large loop of distinct pictures loses texels, not pictures");
	Check(!Plan({}, 4).Valid() && !Plan(std::vector<Picture>(3), 4).Valid(), "an empty loop has none");

	// .BCS persistent SignSheet disk cache: 128px BC7 tail prefix, Zstd round-trip, corruption/key checks, and 512 MB LRU planner.
	{
		// 1024x1024 BC7 sheet: tail starts at mip 3 (128x128) and measures 21,872 bytes (~21.4 KB).
		int const tm3 = Tail_Start_Mip(1024, 1024, TAIL_MAX_DIM);
		size_t const tail_1024 = Tail_Chain_Bytes(1024, 1024, tm3, true);
		Check(tm3 == 3 && tail_1024 == 21872u, "1024x1024 BC7 sheet has mip-3 128px tail of 21,872 bytes (~21.4 KB)");
		Check(Tail_Start_Mip(512, 256, TAIL_MAX_DIM) == 2 && Tail_Start_Mip(128, 128, TAIL_MAX_DIM) == 0,
			"Tail_Start_Mip selects first mip with max(w, h) <= 128");

		// Content-addressed key sensitivity and path/case normalization.
		BcsKey k1{ "C:\\Game\\HD\\Sprites\\TKAKI1E_AN.TKY.TC32", 0, 12, 0xCAFEBABEu, true, true, TBCS_VERSION };
		BcsKey k1_same{ "D:/GameData/HD/Sprites/tkaki1e_an.tky.tc32", 0, 12, 0xCAFEBABEu, true, true, TBCS_VERSION };
		BcsKey k_diff_crc = k1; k_diff_crc.PayloadCrc = 0xDEADBEEFu;
		BcsKey k_diff_last = k1; k_diff_last.Last = 13;
		BcsKey k_diff_bc7 = k1; k_diff_bc7.UseBc7 = false;
		BcsKey k_diff_ver = k1; k_diff_ver.Version = TBCS_VERSION + 1u;
		Check(Bcs_Key_Hash(k1) == Bcs_Key_Hash(k1_same)
			&& Bcs_Key_Hash(k1) != Bcs_Key_Hash(k_diff_crc)
			&& Bcs_Key_Hash(k1) != Bcs_Key_Hash(k_diff_last)
			&& Bcs_Key_Hash(k1) != Bcs_Key_Hash(k_diff_bc7)
			&& Bcs_Key_Hash(k1) != Bcs_Key_Hash(k_diff_ver),
			"Bcs_Key_Hash normalizes paths and distinguishes crc/range/bc7/version");

		// Build a realistic multi-mip BC7 chain (512x256 -> tail starts at mip 2, 128x64) and round-trip via Zstd .BCS record.
		Layout bcs_lay = lay;
		bcs_lay.Width = 512;
		bcs_lay.Height = 256;
		size_t const chain_bytes = Bc7_Chain_Bytes(bcs_lay.Width, bcs_lay.Height);
		std::vector<uint8_t> bc7_chain(chain_bytes);
		for (size_t i = 0u; i < chain_bytes; ++i) {
			bc7_chain[i] = uint8_t((i * 73u + (i >> 5) * 19u) & 255u);
		}
		BcsKey const rec_key{ "TKTEST_AN.TKY.TC32", 0, 3, 0x11223344u, true, false, TBCS_VERSION };
		std::vector<uint8_t> record;
		bool const built = Bcs_Build_Record(rec_key, bcs_lay, bc7_chain, true, 46.5, 48.2,
			[](uint8_t const * src, size_t sz, std::vector<uint8_t> & out) { return ZstdFile::Compress(src, sz, out, 3); },
			record);
		Check(built && record.size() > sizeof(BcsHeader), "Bcs_Build_Record builds a valid Zstd-compressed .BCS record");

		// Prefix-only decode: reads ONLY [Header][CellTable][128px Tail] without touching or decompressing the body!
		BcsHeader hdr_peek{};
		std::memcpy(&hdr_peek, record.data(), sizeof(BcsHeader));
		size_t const prefix_only_bytes = sizeof(BcsHeader) + size_t(hdr_peek.CellTableBytes) + size_t(hdr_peek.TailRawBytes);
		BcsDecodedPrefix prefix{};
		bool const pref_ok = Bcs_Decode_Prefix(record.data(), prefix_only_bytes, rec_key, prefix);
		size_t const expected_tail_off = Mip_Offset_Bytes(bcs_lay.Width, bcs_lay.Height, int(hdr_peek.TailStartMip), true);
		Check(pref_ok && prefix.Compressed && prefix.Header.TailStartMip == 2u
			&& prefix.TailTexels.size() == chain_bytes - expected_tail_off
			&& std::memcmp(prefix.TailTexels.data(), bc7_chain.data() + expected_tail_off, prefix.TailTexels.size()) == 0,
			"Bcs_Decode_Prefix recovers standalone 128px BC7 tail from front of record without decompression");

		// Full round-trip decode: bit-exact Layout + bit-exact full BC7 mip chain + PSNR.
		Layout dec_lay;
		std::vector<uint8_t> dec_chain;
		bool dec_bc7 = false;
		double dec_col = 0.0, dec_light = 0.0;
		bool const full_ok = Bcs_Decode_Full(record.data(), record.size(), rec_key,
			[](uint8_t const * src, size_t src_sz, uint8_t * dst, size_t dst_sz) {
				return ZstdFile::Decompress_Exact(src, src_sz, dst, dst_sz);
			},
			dec_lay, dec_chain, dec_bc7, dec_col, dec_light);
		Check(full_ok && dec_bc7 && dec_lay.Width == 512 && dec_lay.Height == 256 && dec_lay.Cell == bcs_lay.Cell
			&& dec_chain == bc7_chain && std::abs(dec_col - 46.5) < 0.01 && std::abs(dec_light - 48.2) < 0.01,
			"Bcs_Decode_Full round-trips layout, full BC7 chain, and PSNRs bit-identically");

		// Key mismatch and corruption rejection.
		BcsKey bad_key = rec_key; bad_key.PayloadCrc ^= 1u;
		std::vector<uint8_t> corrupt_tail = record;
		corrupt_tail[sizeof(BcsHeader) + size_t(hdr_peek.CellTableBytes) + 4u] ^= 0xFFu;
		std::vector<uint8_t> corrupt_body = record;
		corrupt_body.back() ^= 0x55u;
		auto const decomp = [](uint8_t const * src, size_t src_sz, uint8_t * dst, size_t dst_sz) {
			return ZstdFile::Decompress_Exact(src, src_sz, dst, dst_sz);
		};
		Check(!Bcs_Decode_Full(record.data(), record.size(), bad_key, decomp, dec_lay, dec_chain, dec_bc7, dec_col, dec_light)
			&& !Bcs_Decode_Full(corrupt_tail.data(), corrupt_tail.size(), rec_key, decomp, dec_lay, dec_chain, dec_bc7, dec_col, dec_light)
			&& !Bcs_Decode_Full(corrupt_body.data(), corrupt_body.size(), rec_key, decomp, dec_lay, dec_chain, dec_bc7, dec_col, dec_light),
			"Bcs_Decode_Full rejects payload_crc mismatch and corrupted tail or body bytes");

		// BcsLruPlanner enforces 512 MB cap (tested with 100-byte cap for deterministic eviction order).
		BcsLruPlanner lru(100u);
		Check(lru.Put(1u, 40u).empty() && lru.Put(2u, 40u).empty() && lru.Total_Bytes() == 80u,
			"BcsLruPlanner tracks entries within disk cap");
		lru.Touch(1u);	// Now 2 is oldest.
		std::vector<uint64_t> const ev1 = lru.Put(3u, 40u);
		Check(ev1.size() == 1u && ev1[0] == 2u && lru.Total_Bytes() == 80u,
			"BcsLruPlanner evicts least-recently-used entry when cap is exceeded");
		lru.Set_Pinned(1u, true);
		std::vector<uint64_t> const ev2 = lru.Put(4u, 40u);
		Check(ev2.size() == 1u && ev2[0] == 3u && lru.Total_Bytes() == 80u,
			"BcsLruPlanner skips pinned entries undergoing active I/O during eviction");
	}

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
