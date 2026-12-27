/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Downscaling of the map render into a preview picture.

#include "previewscale.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Fill(PreviewScale::Accumulator & acc, int w, int h, int red, int green, int blue)
{
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			acc.Add(x, y, red, green, blue);
		}
	}
}

}


int main()
{
	// Size keeps the aspect ratio of the map.
	Check(PreviewScale::Output_Size(4800, 4) == 800, "4800 map pixels at scale 4 give 800");
	Check(PreviewScale::Output_Size(2400, 4) == 400, "2400 map pixels at scale 4 give 400");
	Check(PreviewScale::Output_Size(1, 1) == 1, "a tiny map still gets one pixel");

	// A stored picture has both sides from 1 to the limit.
	Check(PreviewScale::Is_Stored_Size(1, 1), "a one pixel picture is stored");
	Check(PreviewScale::Is_Stored_Size(328, 200), "an ordinary stored picture is accepted");
	Check(PreviewScale::Is_Stored_Size(4096, 4096), "a picture at the limit is accepted");
	Check(!PreviewScale::Is_Stored_Size(4097, 1) && !PreviewScale::Is_Stored_Size(1, 4097), "a side above the limit is refused");
	Check(!PreviewScale::Is_Stored_Size(0, 200) && !PreviewScale::Is_Stored_Size(200, 0), "an empty side is refused");
	Check(!PreviewScale::Is_Stored_Size(-1, 200) && !PreviewScale::Is_Stored_Size(200, -1), "a negative side is refused");

	// A preview keeps its scale up to the largest map of the old limits, and a larger map takes the scale that fits.
	Check(PreviewScale::Fit_Scale(255 * 48, 256 * 24, 4) == 4, "a 255 x 256 map keeps scale 4");
	Check(PreviewScale::Fit_Scale(510 * 48, 1 * 24, 4) == 4, "a 510 x 1 map keeps scale 4");
	Check(PreviewScale::Fit_Scale(500 * 48, 499 * 24, 4) == 2, "a 500 x 499 map takes scale 2");
	Check(PreviewScale::Fit_Scale(500 * 48, 499 * 24, 1) == 1, "the map file's own preview stays at scale 1");

	// A flat colour survives the average unchanged.
	{
		PreviewScale::Accumulator acc(96, 48, 4);
		Fill(acc, 96, 48, 90, 140, 60);
		int r, g, b;
		bool const ok = acc.Resolve(3, 2, r, g, b);
		Check(ok && r == 90 && g == 140 && b == 60, "a flat area keeps its colour");
		Check(acc.Out_Width() == 16 && acc.Out_Height() == 8, "96x48 at scale 4 is 16x8");
	}

	// Black and white in equal parts average in linear light, not in the stored values.
	{
		PreviewScale::Accumulator acc(12, 6, 4);
		for (int y = 0; y < 6; y++) {
			for (int x = 0; x < 12; x++) {
				int const v = (x & 1) ? 255 : 0;
				acc.Add(x, y, v, v, v);
			}
		}
		int r, g, b;
		bool const ok = acc.Resolve(0, 0, r, g, b);
		Check(ok && r >= 186 && r <= 190 && r == g && g == b, "half black half white averages to about 188");
	}

	// Pixels that no map pixel reached stay unresolved.
	{
		PreviewScale::Accumulator acc(48, 24, 4);
		acc.Add(0, 0, 255, 255, 255);
		int r, g, b;
		Check(!acc.Resolve(5, 3, r, g, b), "an untouched preview pixel is reported empty");
		Check(acc.Resolve(0, 0, r, g, b) && r == 255, "a touched preview pixel resolves");
	}

	// A scale that does not divide 24 still covers every pixel with full weight.
	{
		PreviewScale::Accumulator acc(120, 60, 5);
		Fill(acc, 120, 60, 200, 10, 30);
		int r, g, b;
		bool all = true;
		for (int y = 0; y < acc.Out_Height(); y++) {
			for (int x = 0; x < acc.Out_Width(); x++) {
				if (!acc.Resolve(x, y, r, g, b) || r != 200 || g != 10 || b != 30) all = false;
			}
		}
		Check(all, "scale 5 covers the picture evenly");
	}

	// Whole rows of pixels give the very picture that single pixels give, at every scale.
	{
		std::vector<PreviewScale::Accumulator::Light> linear(256);
		for (int i = 0; i < 256; i++) {
			linear[i] = { PreviewScale::To_Linear(i), PreviewScale::To_Linear(255 - i), PreviewScale::To_Linear(i / 2) };
		}
		bool same = true;
		for (int scale : { 1, 2, 3, 4, 5, 7, 24 }) {
			int const width = 1031;
			int const height = 61;
			PreviewScale::Accumulator single(width, height, scale);
			PreviewScale::Accumulator rows(width, height, scale);
			unsigned seed = 12345;
			std::vector<unsigned short> line(width);
			for (int y = 0; y < height; y++) {
				for (int x = 0; x < width; x++) {
					seed = seed * 1664525u + 1013904223u;
					line[x] = (unsigned short)(seed >> 24);
					single.Add(x, y, line[x], 255 - line[x], line[x] / 2);
				}
				rows.Add_Row(0, y, 600, line.data(), linear.data());
				rows.Add_Row(600, y, width - 600, line.data() + 600, linear.data());
			}
			for (int y = 0; y < single.Out_Height(); y++) {
				for (int x = 0; x < single.Out_Width(); x++) {
					int r0 = -1, g0 = -1, b0 = -1, r1 = -1, g1 = -1, b1 = -1;
					bool const ok0 = single.Resolve(x, y, r0, g0, b0);
					bool const ok1 = rows.Resolve(x, y, r1, g1, b1);
					if (ok0 != ok1 || r0 != r1 || g0 != g1 || b0 != b1) same = false;
				}
			}
		}
		Check(same, "rows of map pixels add up as single ones do");
	}

	// Playable preview bounds crop to Edge_Box so sawtooth margins stay out, falling back on tiny maps.
	{
		MapBounds::Box const duel_play = MapBounds::Play_Area(88, 2, 4, 84, 59);
		MapBounds::Box const duel_edge = PreviewScale::Preview_Bounds(duel_play, 84, 59);
		Check(duel_edge.X == duel_play.X + MapBounds::TILE_W / 2 &&
			duel_edge.Y == duel_play.Y + MapBounds::TILE_H / 2 &&
			duel_edge.Width == duel_play.Width - MapBounds::TILE_W &&
			duel_edge.Height == duel_play.Height - MapBounds::TILE_H,
			"preview bounds inset Play_Area by half a tile on every side");
		Check(duel_edge.Width == 3984 && duel_edge.Height == 1428, "DUEL preview bounds match Edge_Box size");
		Check(PreviewScale::Output_Size(duel_edge.Width, 4) == 664 &&
			PreviewScale::Output_Size(duel_edge.Height, 4) == 238,
			"DUEL cropped preview output at scale 4 is 664x238");
		Check(PreviewScale::Output_Size(duel_edge.Width, 1) == 166 &&
			PreviewScale::Output_Size(duel_edge.Height, 1) == 60,
			"DUEL cropped preview output at scale 1 is 166x60");

		MapBounds::Box const gdi10b_play = MapBounds::Play_Area(144, 2, 14, 140, 69);
		MapBounds::Box const gdi10b_edge = PreviewScale::Preview_Bounds(gdi10b_play, 140, 69);
		MapBounds::Box const expected = MapBounds::Edge_Box(gdi10b_play);
		Check(gdi10b_edge.X == expected.X && gdi10b_edge.Y == expected.Y &&
			gdi10b_edge.Width == expected.Width && gdi10b_edge.Height == expected.Height,
			"GDI10B preview bounds match MapBounds::Edge_Box");

		MapBounds::Box const one_by_one = MapBounds::Play_Area(10, 2, 2, 1, 1);
		MapBounds::Box const tiny_w = PreviewScale::Preview_Bounds(one_by_one, 1, 1);
		Check(tiny_w.X == one_by_one.X && tiny_w.Y == one_by_one.Y &&
			tiny_w.Width == one_by_one.Width && tiny_w.Height == one_by_one.Height,
			"1x1 tiny map falls back to uncropped Play_Area");

		MapBounds::Box const narrow_h = MapBounds::Play_Area(10, 2, 2, 4, 1);
		MapBounds::Box const tiny_h = PreviewScale::Preview_Bounds(narrow_h, 4, 1);
		Check(tiny_h.X == narrow_h.X && tiny_h.Width == narrow_h.Width && tiny_h.Height == narrow_h.Height,
			"map under 2 cells high falls back to uncropped Play_Area");

		MapBounds::Box const collapsed{ 100, 200, 30, 10 };
		MapBounds::Box const kept = PreviewScale::Preview_Bounds(collapsed, 4, 4);
		Check(kept.X == collapsed.X && kept.Y == collapsed.Y && kept.Width == collapsed.Width && kept.Height == collapsed.Height,
			"collapsed Edge_Box falls back to input bounds");

		// First and last playable cell centers lie cleanly on the cropped edge bounds (0.0 and 1.0).
		float const left_norm = float(duel_edge.X - duel_edge.X) / float(duel_edge.Width);
		float const right_norm = float((duel_edge.X + duel_edge.Width) - duel_edge.X) / float(duel_edge.Width);
		Check(left_norm == 0.0f && right_norm == 1.0f, "cropped bounds span [0, 1] at outermost cell centers");
	}

	// To_Srgb LUT matches exact std::pow across [0, 1] and clamps boundaries.
	{
		auto exact = [](float linear) -> float {
			linear = std::clamp(linear, 0.0f, 1.0f);
			float const s = (linear <= 0.0031308f) ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
			return s * 255.0f;
		};
		float max_err = 0.0f;
		int max_round_diff = 0;
		constexpr int SAMPLES = 100000;
		for (int i = 0; i <= SAMPLES; ++i) {
			float const x = static_cast<float>(i) / static_cast<float>(SAMPLES);
			float const got = PreviewScale::To_Srgb(x);
			float const want = exact(x);
			max_err = std::max(max_err, std::fabs(got - want));
			int const round_diff = std::abs(static_cast<int>(got + 0.5f) - static_cast<int>(want + 0.5f));
			max_round_diff = std::max(max_round_diff, round_diff);
		}
		for (float x : { -0.5f, 0.0f, 0.0031308f, 1.0f, 2.0f }) {
			float const got = PreviewScale::To_Srgb(x);
			float const want = exact(x);
			max_err = std::max(max_err, std::fabs(got - want));
			int const round_diff = std::abs(static_cast<int>(got + 0.5f) - static_cast<int>(want + 0.5f));
			max_round_diff = std::max(max_round_diff, round_diff);
		}
		int roundtrip_mismatch = 0;
		for (int v = 0; v <= 255; ++v) {
			int const out = static_cast<int>(PreviewScale::To_Srgb(PreviewScale::To_Linear(v)) + 0.5f);
			if (out != v) {
				++roundtrip_mismatch;
			}
		}
		std::printf("To_Srgb max error: %.6f, max round diff: %d, roundtrip mismatches: %d\n", max_err, max_round_diff, roundtrip_mismatch);
		Check(max_err < 1e-3f && max_round_diff <= 1 && roundtrip_mismatch == 0, "To_Srgb LUT matches exact pow within 1e-3 and round-trips 0..255");
		float const nan_out = PreviewScale::To_Srgb(std::numeric_limits<float>::quiet_NaN());
		float const ninf_out = PreviewScale::To_Srgb(-std::numeric_limits<float>::infinity());
		float const pinf_out = PreviewScale::To_Srgb(std::numeric_limits<float>::infinity());
		Check(nan_out == 0.0f && ninf_out == 0.0f && pinf_out == 255.0f, "To_Srgb handles NaN and infinities safely");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
