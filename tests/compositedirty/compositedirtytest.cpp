/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "compositedirty.h"

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace {

static int g_failures = 0;

static void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		++g_failures;
	}
}

static uint16_t Pattern_Pixel(int x, int y, int frame, uint16_t tag)
{
	uint32_t v = static_cast<uint32_t>(x * 73856093 ^ y * 19349663 ^ frame * 83492791 ^ tag);
	return static_cast<uint16_t>(v & 0xFFFFu);
}

static void Blit_565(
	uint16_t * dst, int dst_pitch_bytes,
	uint16_t const * src, int src_pitch_bytes,
	Rect const & rect)
{
	size_t const row_bytes = static_cast<size_t>(rect.Width) * sizeof(uint16_t);
	for (int y = 0; y < rect.Height; ++y) {
		uint8_t * drow = reinterpret_cast<uint8_t *>(dst) + static_cast<size_t>(rect.Y + y) * static_cast<size_t>(dst_pitch_bytes) + static_cast<size_t>(rect.X) * sizeof(uint16_t);
		uint8_t const * srow = reinterpret_cast<uint8_t const *>(src) + static_cast<size_t>(rect.Y + y) * static_cast<size_t>(src_pitch_bytes) + static_cast<size_t>(rect.X) * sizeof(uint16_t);
		std::memcpy(drow, srow, row_bytes);
	}
}

// Simulates Backend_Update_Rect 565 upload, packing strided rows when width * 2 != pitch.
static void Upload_565_Rect(
	std::vector<uint16_t> & gpu_tex, int tex_width,
	void const * pixels, int pitch_bytes,
	int dst_x, int dst_y, int width, int height)
{
	size_t const row_bytes = static_cast<size_t>(width) * sizeof(uint16_t);
	std::vector<uint8_t> packed;
	uint8_t const * src = static_cast<uint8_t const *>(pixels);
	int src_pitch = pitch_bytes;
	if (pitch_bytes != static_cast<int>(row_bytes)) {
		packed.resize(row_bytes * static_cast<size_t>(height));
		for (int row = 0; row < height; ++row) {
			std::memcpy(packed.data() + static_cast<size_t>(row) * row_bytes, src + static_cast<size_t>(row) * static_cast<size_t>(pitch_bytes), row_bytes);
		}
		src = packed.data();
		src_pitch = static_cast<int>(row_bytes);
	}
	for (int row = 0; row < height; ++row) {
		uint8_t * dst_row = reinterpret_cast<uint8_t *>(gpu_tex.data() + static_cast<size_t>(dst_y + row) * static_cast<size_t>(tex_width) + static_cast<size_t>(dst_x));
		std::memcpy(dst_row, src + static_cast<size_t>(row) * static_cast<size_t>(src_pitch), row_bytes);
	}
}

static void Fill_Pattern_Rect(std::vector<uint16_t> & buf, int pitch_bytes, Rect const & rect, int frame, uint16_t tag)
{
	for (int y = rect.Y; y < rect.Y + rect.Height; ++y) {
		uint16_t * row = reinterpret_cast<uint16_t *>(reinterpret_cast<uint8_t *>(buf.data()) + static_cast<size_t>(y) * static_cast<size_t>(pitch_bytes));
		for (int x = rect.X; x < rect.X + rect.Width; ++x) {
			row[x] = Pattern_Pixel(x, y, frame, tag);
		}
	}
}

static bool Buffers_Match(std::vector<uint16_t> const & a, std::vector<uint16_t> const & b, int width, int height, int pitch_bytes)
{
	size_t const row_bytes = static_cast<size_t>(width) * sizeof(uint16_t);
	for (int y = 0; y < height; ++y) {
		uint8_t const * ra = reinterpret_cast<uint8_t const *>(a.data()) + static_cast<size_t>(y) * static_cast<size_t>(pitch_bytes);
		uint8_t const * rb = reinterpret_cast<uint8_t const *>(b.data()) + static_cast<size_t>(y) * static_cast<size_t>(pitch_bytes);
		if (std::memcmp(ra, rb, row_bytes) != 0) {
			return false;
		}
	}
	return true;
}

static void Test_Empty_Grid(void)
{
	CompositeDirtyGrid grid;
	grid.Configure(1280, 720);
	grid.Clear(false);

	Rect rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const count = grid.Build_Rects(Rect(0, 16, 1280, 704), rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(count == 0, "empty grid should emit 0 rects");
	Check(grid.Count_Dirty_Tiles(Rect(0, 0, 1280, 720)) == 0, "empty grid should report 0 dirty tiles");
}

static void Test_Single_Rect_Alignment_And_Clip(void)
{
	CompositeDirtyGrid grid;
	grid.Configure(1280, 720);
	grid.Clear(false);

	Rect const clip(10, 16, 1270, 704);
	grid.Mark_Rect(Rect(70, 70, 10, 10));

	Rect rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const count = grid.Build_Rects(clip, rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(count == 1, "single small rect should emit 1 aligned tile rect");
	Check(count == 1 && rects[0] == Rect(64, 64, 64, 64), "tile rect should align to 64x64 boundary");

	grid.Clear(false);
	grid.Mark_Point(1279, 719);
	int const edge_count = grid.Build_Rects(Rect(0, 0, 1280, 720), rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(edge_count == 1, "bottom-right edge point should emit 1 rect");
	Check(edge_count == 1 && rects[0] == Rect(1216, 704, 64, 16), "bottom-right edge tile should clip to surface height");
}

static void Test_Adjacent_Tile_Merging(void)
{
	CompositeDirtyGrid grid;
	grid.Configure(1280, 720);
	grid.Clear(false);

	// Four corner pixels touching across a 2x2 block of 64x64 tiles -> 128x128 merged rect.
	grid.Mark_Rect(Rect(60, 60, 8, 8));
	Rect rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const count = grid.Build_Rects(Rect(0, 0, 1280, 720), rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(count == 1, "2x2 dirty tiles should merge vertically and horizontally into 1 rect");
	Check(count == 1 && rects[0] == Rect(0, 0, 128, 128), "merged rect should be 128x128");

	// Vertically identical disjoint horizontal spans merge across consecutive rows, leaving separate blocks intact.
	grid.Clear(false);
	grid.Mark_Rect(Rect(64, 64, 64, 128));
	grid.Mark_Rect(Rect(320, 64, 64, 128));
	int const split_count = grid.Build_Rects(Rect(0, 0, 1280, 720), rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(split_count == 2, "two separate columns across 2 rows should emit 2 tall rects");
	Check(split_count == 2 && rects[0] == Rect(64, 64, 64, 128) && rects[1] == Rect(320, 64, 64, 128),
		"tall disjoint spans should preserve exact bounds");
}

static void Test_Coverage_Threshold_Fallback(void)
{
	CompositeDirtyGrid grid;
	grid.Configure(640, 640); // 10x10 = 100 tiles.
	Rect const clip(0, 0, 640, 640);

	// Mark 40 disjoint tiles (checkerboard across first 8 rows * 5 cols = 40 tiles = 40%): stays tiled.
	grid.Clear(false);
	for (int r = 0; r < 8; ++r) {
		for (int k = 0; k < 5; ++k) {
			int const c = k * 2 + (r & 1);
			grid.Mark_Point(c * 64 + 1, r * 64 + 1);
		}
	}
	Rect rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const at_limit = grid.Build_Rects(clip, rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(grid.Count_Dirty_Tiles(clip) == 40, "expected exact 40 dirty tiles");
	Check(at_limit == 40, "exact 40% coverage should keep dirty rects without collapsing");

	// Mark 1 more tile (41% > 40%): collapses to 1 full clip rect.
	grid.Mark_Point(1, 8 * 64 + 1);
	int const over_limit = grid.Build_Rects(clip, rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(over_limit == 1 && rects[0] == clip, ">40% coverage should collapse to single full clip rect");
}

static void Test_ForceFull_And_Or_Propagation(void)
{
	CompositeDirtyGrid a;
	CompositeDirtyGrid b;
	a.Configure(1280, 720);
	b.Configure(1280, 720);
	a.Clear(false);
	b.Clear(false);

	a.Mark_Point(10, 10);
	b.Mark_Point(650, 350);
	a.Or_With(b);

	Rect rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const count = a.Build_Rects(Rect(0, 0, 1280, 720), rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(count == 2, "Or_With should combine dirty tiles from both grids");
	Check(a.Is_Tile_Dirty(0, 0) && a.Is_Tile_Dirty(10, 5), "Is_Tile_Dirty should reflect merged tiles");

	b.Clear(true);
	a.Or_With(b);
	Check(a.ForceFull, "Or_With should propagate ForceFull");
	int const full_count = a.Build_Rects(Rect(0, 0, 1280, 720), rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	Check(full_count == 1 && rects[0] == Rect(0, 0, 1280, 720), "ForceFull should emit single clip rect");
}

static void Test_Two_Frame_Parity_And_Strided_Upload(void)
{
	// Non-multiple-of-64 playfield width with strided 565 surface pitch (pitch > width * 2).
	int const w = 1112;
	int const h = 720;
	int const stride_pixels = 1120;
	int const pitch_bytes = stride_pixels * 2;
	int const tex_w = 1280;
	int const mapx = 0;
	Rect const tactical_rect(0, 16, w, h - 16);

	std::vector<uint16_t> tile_surf(static_cast<size_t>(stride_pixels) * static_cast<size_t>(h), 0);
	std::vector<uint16_t> comp_dirty(static_cast<size_t>(stride_pixels) * static_cast<size_t>(h), 0);
	std::vector<uint16_t> comp_ref(static_cast<size_t>(stride_pixels) * static_cast<size_t>(h), 0);
	std::vector<uint16_t> gpu_dirty(static_cast<size_t>(tex_w) * static_cast<size_t>(h), 0);
	std::vector<uint16_t> gpu_ref(static_cast<size_t>(tex_w) * static_cast<size_t>(h), 0);

	CompositeDirtyGrid restore_grid;
	CompositeDirtyGrid upload_grid;
	restore_grid.Configure(w, h);
	upload_grid.Configure(w, h);

	auto run_frame = [&](int frame_id, std::vector<Rect> const & bg_updates, std::vector<std::pair<Rect, uint16_t>> const & fg_draws, int & out_restored_px, int & out_uploaded_px) {
		for (Rect const & r : bg_updates) {
			Fill_Pattern_Rect(tile_surf, pitch_bytes, r, frame_id, 0x1111u);
			restore_grid.Mark_Rect(r);
			upload_grid.Mark_Rect(r);
		}

		// Reference: copy full TacticalRect from TileSurface.
		Blit_565(comp_ref.data(), pitch_bytes, tile_surf.data(), pitch_bytes, tactical_rect);

		// Dirty path: merge restore -> upload, copy only restore rects, then clear restore grid.
		upload_grid.Or_With(restore_grid);
		Rect restore_rects[CompositeDirtyGrid::MAX_OUT_RECTS];
		int const restore_count = restore_grid.Build_Rects(tactical_rect, restore_rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
		out_restored_px = 0;
		for (int i = 0; i < restore_count; ++i) {
			Blit_565(comp_dirty.data(), pitch_bytes, tile_surf.data(), pitch_bytes, restore_rects[i]);
			out_restored_px += restore_rects[i].Width * restore_rects[i].Height;
		}
		restore_grid.Clear(false);

		// Draw identical foreground elements to both comp_ref and comp_dirty.
		for (auto const & draw : fg_draws) {
			Rect const & r = draw.first;
			uint16_t const tag = draw.second;
			Fill_Pattern_Rect(comp_ref, pitch_bytes, r, frame_id, tag);
			Fill_Pattern_Rect(comp_dirty, pitch_bytes, r, frame_id, tag);
			restore_grid.Mark_Rect(r);
			upload_grid.Mark_Rect(r);
		}

		// Reference GPU upload: full playfield.
		Upload_565_Rect(gpu_ref, tex_w, comp_ref.data(), pitch_bytes, mapx, 0, w, h);

		// Dirty GPU upload: only dirty rects (exercises partial-width row packing because rect.Width * 2 != pitch_bytes).
		Rect upload_rects[CompositeDirtyGrid::MAX_OUT_RECTS];
		int const upload_count = upload_grid.Build_Rects(Rect(0, 0, w, h), upload_rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
		out_uploaded_px = 0;
		for (int i = 0; i < upload_count; ++i) {
			Rect const & r = upload_rects[i];
			uint8_t const * ptr = reinterpret_cast<uint8_t const *>(comp_dirty.data()) + static_cast<size_t>(r.Y) * static_cast<size_t>(pitch_bytes) + static_cast<size_t>(r.X) * sizeof(uint16_t);
			Upload_565_Rect(gpu_dirty, tex_w, ptr, pitch_bytes, mapx + r.X, r.Y, r.Width, r.Height);
			out_uploaded_px += r.Width * r.Height;
		}
		upload_grid.Clear(false);
	};

	// Frame 0: initial full redraw.
	Fill_Pattern_Rect(tile_surf, pitch_bytes, Rect(0, 0, w, h), 0, 0x0001u);
	// Copy top tab strip once as TabClass does.
	Blit_565(comp_dirty.data(), pitch_bytes, tile_surf.data(), pitch_bytes, Rect(0, 0, w, 16));
	Blit_565(comp_ref.data(), pitch_bytes, tile_surf.data(), pitch_bytes, Rect(0, 0, w, 16));

	int restored0 = 0, uploaded0 = 0;
	run_frame(
		0,
		{},
		{ {Rect(130, 140, 48, 36), 0x2222u}, {Rect(900, 600, 32, 16), 0x3333u} },
		restored0, uploaded0);
	Check(Buffers_Match(comp_dirty, comp_ref, w, h, pitch_bytes), "Frame 0 CompositeSurface parity mismatch");
	Check(Buffers_Match(gpu_dirty, gpu_ref, w, h, tex_w * 2), "Frame 0 GPU texture parity mismatch");

	// Frame 1: one background tile updated + sprite moved + second foreground overlay disappeared.
	int restored1 = 0, uploaded1 = 0;
	run_frame(
		1,
		{ Rect(400, 300, 40, 40) },
		{ {Rect(145, 148, 48, 36), 0x2222u} },
		restored1, uploaded1);
	Check(Buffers_Match(comp_dirty, comp_ref, w, h, pitch_bytes), "Frame 1 incremental CompositeSurface parity mismatch");
	Check(Buffers_Match(gpu_dirty, gpu_ref, w, h, tex_w * 2), "Frame 1 incremental strided GPU upload parity mismatch");
	Check(restored1 < (w * h) / 4 && uploaded1 < (w * h) / 4, "Frame 1 incremental restore/upload should be small fraction of full screen");

	// Frame 2: foreground clears completely, nothing drawn.
	int restored2 = 0, uploaded2 = 0;
	run_frame(2, {}, {}, restored2, uploaded2);
	Check(Buffers_Match(comp_dirty, comp_ref, w, h, pitch_bytes), "Frame 2 cleanup CompositeSurface parity mismatch");
	Check(Buffers_Match(gpu_dirty, gpu_ref, w, h, tex_w * 2), "Frame 2 cleanup GPU texture parity mismatch");
}

} // namespace

int main(void)
{
	Test_Empty_Grid();
	Test_Single_Rect_Alignment_And_Clip();
	Test_Adjacent_Tile_Merging();
	Test_Coverage_Threshold_Fallback();
	Test_ForceFull_And_Or_Propagation();
	Test_Two_Frame_Parity_And_Strided_Upload();

	if (g_failures != 0) {
		std::printf("%d test(s) failed\n", g_failures);
		return 1;
	}
	std::printf("All CompositeDirty tests passed.\n");
	return 0;
}
