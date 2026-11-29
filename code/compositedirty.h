/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rect.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>


class DSurface;
class Surface;


// Fixed 64x64 pixel tile bitmask grid for zero-allocation dirty tracking up to 8192x4096.
struct CompositeDirtyGrid
{
	static constexpr int TILE_SHIFT = 6;
	static constexpr int TILE_SIZE = 1 << TILE_SHIFT;
	static constexpr int MAX_COLS = 128;
	static constexpr int MAX_ROWS = 64;
	static constexpr int MAX_OUT_RECTS = 256;

	int Width = 0;
	int Height = 0;
	int Cols = 0;
	int RowsCount = 0;
	bool ForceFull = true;
	bool Oversized = false;
	uint64_t Bits[MAX_ROWS][2] = {};

	static constexpr uint64_t Make_Word_Mask(int lo, int hi)
	{
		if (lo > hi) {
			return 0ULL;
		}
		uint64_t const mask = (~0ULL) >> (63 - (hi - lo));
		return mask << lo;
	}

	void Configure(int width, int height)
	{
		Width = std::max(0, width);
		Height = std::max(0, height);
		Cols = (Width + TILE_SIZE - 1) >> TILE_SHIFT;
		RowsCount = (Height + TILE_SIZE - 1) >> TILE_SHIFT;
		Oversized = (Cols > MAX_COLS || RowsCount > MAX_ROWS);
		ForceFull = true;
		std::memset(Bits, 0, sizeof(Bits));
	}

	void Clear(bool force_full = false)
	{
		std::memset(Bits, 0, sizeof(Bits));
		ForceFull = force_full || Oversized;
	}

	void Mark_Rect(Rect const & rect)
	{
		if (ForceFull || Oversized || !rect.Is_Valid() || Width <= 0 || Height <= 0) {
			return;
		}
		int const x0 = std::max(0, rect.X);
		int const y0 = std::max(0, rect.Y);
		int const x1 = std::min(Width, rect.X + rect.Width);
		int const y1 = std::min(Height, rect.Y + rect.Height);
		if (x0 >= x1 || y0 >= y1) {
			return;
		}
		int const c0 = x0 >> TILE_SHIFT;
		int const c1 = (x1 - 1) >> TILE_SHIFT;
		int const r0 = y0 >> TILE_SHIFT;
		int const r1 = (y1 - 1) >> TILE_SHIFT;
		uint64_t const m0 = Make_Word_Mask(std::max(c0, 0), std::min(c1, 63));
		uint64_t const m1 = (c1 >= 64) ? Make_Word_Mask(std::max(c0, 64) - 64, std::min(c1, 127) - 64) : 0ULL;
		for (int r = r0; r <= r1; ++r) {
			Bits[r][0] |= m0;
			Bits[r][1] |= m1;
		}
	}

	void Mark_Point(int x, int y)
	{
		Mark_Rect(Rect(x, y, 1, 1));
	}

	void Or_With(CompositeDirtyGrid const & other)
	{
		if (ForceFull || Oversized) {
			return;
		}
		if (other.ForceFull || other.Oversized || other.Width != Width || other.Height != Height) {
			ForceFull = true;
			return;
		}
		for (int r = 0; r < RowsCount; ++r) {
			Bits[r][0] |= other.Bits[r][0];
			Bits[r][1] |= other.Bits[r][1];
		}
	}

	bool Is_Tile_Dirty(int col, int row) const
	{
		if (ForceFull || Oversized) {
			return true;
		}
		if (col < 0 || col >= Cols || row < 0 || row >= RowsCount) {
			return false;
		}
		int const word_idx = col >> 6;
		int const bit_idx = col & 63;
		return (Bits[row][word_idx] & (1ULL << bit_idx)) != 0ULL;
	}

	int Total_Tiles_In(Rect const & clip_bounds) const
	{
		Rect const clip = Intersect(Rect(0, 0, Width, Height), clip_bounds);
		if (!clip.Is_Valid() || Oversized) {
			return 0;
		}
		int const tc0 = clip.X >> TILE_SHIFT;
		int const tc1 = (clip.X + clip.Width - 1) >> TILE_SHIFT;
		int const tr0 = clip.Y >> TILE_SHIFT;
		int const tr1 = (clip.Y + clip.Height - 1) >> TILE_SHIFT;
		return (tc1 - tc0 + 1) * (tr1 - tr0 + 1);
	}

	int Count_Dirty_Tiles(Rect const & clip_bounds) const
	{
		Rect const clip = Intersect(Rect(0, 0, Width, Height), clip_bounds);
		if (!clip.Is_Valid()) {
			return 0;
		}
		int const total = Total_Tiles_In(clip);
		if (ForceFull || Oversized) {
			return total;
		}
		int const tc0 = clip.X >> TILE_SHIFT;
		int const tc1 = (clip.X + clip.Width - 1) >> TILE_SHIFT;
		int const tr0 = clip.Y >> TILE_SHIFT;
		int const tr1 = (clip.Y + clip.Height - 1) >> TILE_SHIFT;
		uint64_t const cm0 = Make_Word_Mask(std::max(tc0, 0), std::min(tc1, 63));
		uint64_t const cm1 = (tc1 >= 64) ? Make_Word_Mask(std::max(tc0, 64) - 64, std::min(tc1, 127) - 64) : 0ULL;
		int count = 0;
		for (int r = tr0; r <= tr1; ++r) {
			count += std::popcount(Bits[r][0] & cm0) + std::popcount(Bits[r][1] & cm1);
		}
		return count;
	}

	int Build_Rects(Rect const & clip_bounds, Rect * out_rects, int max_rects, int coverage_threshold_pct = 40) const
	{
		Rect const clip = Intersect(Rect(0, 0, Width, Height), clip_bounds);
		if (!clip.Is_Valid() || out_rects == nullptr || max_rects <= 0) {
			return 0;
		}
		if (ForceFull || Oversized) {
			out_rects[0] = clip;
			return 1;
		}

		int const tc0 = clip.X >> TILE_SHIFT;
		int const tc1 = (clip.X + clip.Width - 1) >> TILE_SHIFT;
		int const tr0 = clip.Y >> TILE_SHIFT;
		int const tr1 = (clip.Y + clip.Height - 1) >> TILE_SHIFT;
		int const total_tiles = (tc1 - tc0 + 1) * (tr1 - tr0 + 1);

		uint64_t const cm0 = Make_Word_Mask(std::max(tc0, 0), std::min(tc1, 63));
		uint64_t const cm1 = (tc1 >= 64) ? Make_Word_Mask(std::max(tc0, 64) - 64, std::min(tc1, 127) - 64) : 0ULL;

		int dirty_tiles = 0;
		for (int r = tr0; r <= tr1; ++r) {
			dirty_tiles += std::popcount(Bits[r][0] & cm0) + std::popcount(Bits[r][1] & cm1);
		}
		if (dirty_tiles == 0) {
			return 0;
		}
		if (dirty_tiles * 100 > total_tiles * coverage_threshold_pct) {
			out_rects[0] = clip;
			return 1;
		}

		struct ColSpan {
			uint8_t c0;
			uint8_t c1;
		};
		struct ActiveBox {
			uint8_t c0;
			uint8_t c1;
			uint8_t r0;
			uint8_t r1;
		};

		ActiveBox active[65];
		int active_count = 0;
		int out_count = 0;

		auto emit_box = [&](ActiveBox const & box) -> bool {
			int const px0 = std::max(clip.X, static_cast<int>(box.c0) << TILE_SHIFT);
			int const py0 = std::max(clip.Y, static_cast<int>(box.r0) << TILE_SHIFT);
			int const px1 = std::min(clip.X + clip.Width, static_cast<int>(box.c1) << TILE_SHIFT);
			int const py1 = std::min(clip.Y + clip.Height, static_cast<int>(box.r1) << TILE_SHIFT);
			if (px0 < px1 && py0 < py1) {
				if (out_count >= max_rects) {
					return false;
				}
				out_rects[out_count++] = Rect(px0, py0, px1 - px0, py1 - py0);
			}
			return true;
		};

		auto extract_word_spans = [](uint64_t word, int base_col, ColSpan * spans, int & span_count) {
			while (word != 0ULL) {
				int const tz = std::countr_zero(word);
				uint64_t const shifted = word >> tz;
				int const run = std::countr_one(shifted);
				int const c0 = base_col + tz;
				int const c1 = c0 + run;
				if (span_count > 0 && spans[span_count - 1].c1 == c0) {
					spans[span_count - 1].c1 = static_cast<uint8_t>(c1);
				} else {
					spans[span_count++] = {static_cast<uint8_t>(c0), static_cast<uint8_t>(c1)};
				}
				if (tz + run >= 64) {
					break;
				}
				word &= (~0ULL) << (tz + run);
			}
		};

		for (int r = tr0; r <= tr1; ++r) {
			ColSpan spans[65];
			int span_count = 0;
			uint64_t const w0 = Bits[r][0] & cm0;
			uint64_t const w1 = Bits[r][1] & cm1;
			if (w0 != 0ULL) {
				extract_word_spans(w0, 0, spans, span_count);
			}
			if (w1 != 0ULL) {
				extract_word_spans(w1, 64, spans, span_count);
			}

			ActiveBox next_active[65];
			int next_count = 0;
			int ai = 0;
			int si = 0;
			while (ai < active_count && si < span_count) {
				if (active[ai].c0 == spans[si].c0 && active[ai].c1 == spans[si].c1) {
					ActiveBox b = active[ai];
					b.r1 = static_cast<uint8_t>(r + 1);
					next_active[next_count++] = b;
					++ai;
					++si;
				} else if (active[ai].c0 < spans[si].c0 || (active[ai].c0 == spans[si].c0 && active[ai].c1 < spans[si].c1)) {
					if (!emit_box(active[ai])) {
						out_rects[0] = clip;
						return 1;
					}
					++ai;
				} else {
					next_active[next_count++] = {spans[si].c0, spans[si].c1, static_cast<uint8_t>(r), static_cast<uint8_t>(r + 1)};
					++si;
				}
			}
			while (ai < active_count) {
				if (!emit_box(active[ai++])) {
					out_rects[0] = clip;
					return 1;
				}
			}
			while (si < span_count) {
				next_active[next_count++] = {spans[si].c0, spans[si].c1, static_cast<uint8_t>(r), static_cast<uint8_t>(r + 1)};
				++si;
			}
			if (next_count > 0) {
				std::memcpy(active, next_active, static_cast<size_t>(next_count) * sizeof(ActiveBox));
			}
			active_count = next_count;
		}

		for (int ai = 0; ai < active_count; ++ai) {
			if (!emit_box(active[ai])) {
				out_rects[0] = clip;
				return 1;
			}
		}

		return out_count;
	}
};


struct CompositeDirtyPerfStats
{
	unsigned int RestoreRectsAvg = 0;
	unsigned int RestoreKbAvg = 0;
	unsigned int UploadRectsAvg = 0;
	unsigned int UploadKbAvg = 0;
	int FullFallbacks = 0;

	/*
	 * Why the full restores of the window happened (renders, same unit as FullFallbacks). Only
	 * the first cause to force a frame full is counted, so the figures add up to FullFallbacks.
	 */
	int FullByReset = 0;			// CompositeDirty_Reset: non-playfield present, complete redraw, mode change.
	int FullByRawLockComposite = 0;	// Unannounced Lock or GetDC on CompositeSurface.
	int FullByRawLockTile = 0;		// Unannounced Lock or GetDC on TileSurface.
	int FullByTacticalFull = 0;		// Tactical::Render: pan, full redraw or first render.
	int FullByCoverage = 0;			// Dirty tiles above the coverage threshold.
	int FullByRectOverflow = 0;		// More rectangles than the output array holds.
	int FullByUntracked = 0;		// Composite and tile surface differ in size, so nothing is tracked.
	int FullByOther = 0;			// Grid configure, upload-side merge, anything else.
};


void CompositeDirty_Reset(void);
void CompositeDirty_Mark_Surface(Surface const * surface, Rect const & rect);
void CompositeDirty_Mark_Surface_Point(Surface const * surface, int x, int y);
void CompositeDirty_Force_Full_Surface(Surface const * surface);
void CompositeDirty_Push_Known_Lock(void);
void CompositeDirty_Pop_Known_Lock(void);
bool CompositeDirty_Is_Known_Lock(void);

struct CompositeDirtyKnownLockScope
{
	CompositeDirtyKnownLockScope(void) { CompositeDirty_Push_Known_Lock(); }
	~CompositeDirtyKnownLockScope(void) { CompositeDirty_Pop_Known_Lock(); }
	CompositeDirtyKnownLockScope(CompositeDirtyKnownLockScope const &) = delete;
	CompositeDirtyKnownLockScope & operator=(CompositeDirtyKnownLockScope const &) = delete;
};

/*
 * GPU world view, slice 2 (gpusprite.h GpuSprite_Skip_Cpu): while on, the tile layer is not
 * shown, so its updates no longer dirty the composite, and the foreground restore fills the
 * dirty parts of the tactical view with the key colour instead of copying the tile layer; what
 * the overlay writers draw over it is then all the composite holds there. Switching it on makes
 * the next restore full. Set once per rendered frame, before the tactical passes.
 */
void CompositeDirty_Set_Overlay_Key(bool on, unsigned short key);

void CompositeDirty_Notify_Full_Tactical(void);
void CompositeDirty_Notify_Tile_Updated(Rect const & rect);
void CompositeDirty_Begin_Foreground_Restore(Surface & composite, Surface const & tiles, Rect const & tactical_rect, int sim_frame);

/*
 * GPU world view (dx12_gpu_plan.md section 12, "closing the speed gap"): the rectangles the next
 * foreground restore will fill, clipped to bounds (composite pixels): a superset of every
 * composite pixel written since the last restore. The tactical pass uses it to reset only those
 * pixels of the depth buffer. Returns -1 when that is not known (grid full, oversized or of
 * another size, or the last restore was not tracked); the caller must then treat all of bounds
 * as written. Read-only: nothing in the grid changes.
 */
int CompositeDirty_Pending_Restore_Rects(Rect const & bounds, Rect * out_rects, int max_rects);

void CompositeDirty_Upload_Playfield(int mapx, DSurface * map, DSurface * side, int sidex);
CompositeDirtyPerfStats CompositeDirty_Take_Perf_Stats(void);
