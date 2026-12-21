/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "compositedirty.h"

#include "sun.h"
#include "_surface.h"
#include "bgfxbackend.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "gpucompare.h"
#include "surface.h"
#include "video.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace {

static CompositeDirtyGrid _CompositeRestoreGrid;
static CompositeDirtyGrid _CompositeUploadGrid;
static CompositeDirtyGrid _SidebarUploadGrid;
static thread_local int _KnownLockDepth = 0;

// GPU world view, slice 2 (CompositeDirty_Set_Overlay_Key).
static bool _OverlayKeyOn = false;
static bool _OverlayKeyFilled = false;
static unsigned short _OverlayKey = 0;
static bool _LastRestoreTracked = false;		// CompositeDirty_Pending_Restore_Rects.

static unsigned int _RestoreRectsAccum = 0;
static uint64_t _RestoreBytesAccum = 0;
static unsigned int _RestoreFramesAccum = 0;
static unsigned int _UploadRectsAccum = 0;
static uint64_t _UploadBytesAccum = 0;
static unsigned int _UploadFramesAccum = 0;
static int _FullFallbacksThisWindow = 0;

/*
 * Why the restore grid is full-dirty, so the BENCH window can say what made its frames fall
 * back. The first cause to force the grid wins; the restore clears it again.
 */
enum RestoreFullCause {
	CAUSE_NONE = 0,
	CAUSE_RESET,
	CAUSE_RAW_COMPOSITE,
	CAUSE_RAW_TILE,
	CAUSE_TACTICAL,
	CAUSE_OTHER
};
static int _RestoreCause = CAUSE_NONE;
static int _FullByReset = 0;
static int _FullByRawLockComposite = 0;
static int _FullByRawLockTile = 0;
static int _FullByTacticalFull = 0;
static int _FullByCoverage = 0;
static int _FullByRectOverflow = 0;
static int _FullByUntracked = 0;
static int _FullByOther = 0;

/*
 * Unannounced locks seen in the window, and where they came from (module relative return
 * addresses of the code that called Lock or GetDC; best effort, an optimised build may skip
 * frames). Only the first event of a frame is recorded, the later ones find the grid full.
 */
struct RawLockCaller {
	unsigned int Rva[3];		// Innermost first: normally DSurface::Lock, then its caller, then that caller's.
	unsigned int Count;
	bool Tile;
};
static RawLockCaller _RawLockCallers[8];
static int _RawLockCallerCount = 0;
static unsigned int _RawLockEventsComposite = 0;
static unsigned int _RawLockEventsTile = 0;

static void Note_Raw_Lock_Caller(bool tile)
{
	void * frames[4] = { nullptr, nullptr, nullptr, nullptr };
	USHORT const got = RtlCaptureStackBackTrace(1, 4, frames, nullptr);
	if (got < 3) {
		return;
	}
	uintptr_t const base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
	unsigned int rva[3];
	for (int i = 0; i < 3; ++i) {
		rva[i] = (frames[i + 1] != nullptr) ? static_cast<unsigned int>(reinterpret_cast<uintptr_t>(frames[i + 1]) - base) : 0u;
	}
	for (int i = 0; i < _RawLockCallerCount; ++i) {
		if (_RawLockCallers[i].Rva[1] == rva[1] && _RawLockCallers[i].Tile == tile) {
			++_RawLockCallers[i].Count;
			return;
		}
	}
	if (_RawLockCallerCount < 8) {
		RawLockCaller & entry = _RawLockCallers[_RawLockCallerCount++];
		entry.Rva[0] = rva[0];
		entry.Rva[1] = rva[1];
		entry.Rva[2] = rva[2];
		entry.Count = 1u;
		entry.Tile = tile;
	}
}

static void Ensure_Composite_Configured(int width, int height)
{
	if (_CompositeRestoreGrid.Width != width || _CompositeRestoreGrid.Height != height) {
		_CompositeRestoreGrid.Configure(width, height);
	}
	if (_CompositeUploadGrid.Width != width || _CompositeUploadGrid.Height != height) {
		_CompositeUploadGrid.Configure(width, height);
	}
}

static void Ensure_Sidebar_Configured(int width, int height)
{
	if (_SidebarUploadGrid.Width != width || _SidebarUploadGrid.Height != height) {
		_SidebarUploadGrid.Configure(width, height);
	}
}

// Makes the next restore and the next upload full, remembering what asked for it.
static void Force_Composite_Grids(int cause)
{
	if (_CompositeRestoreGrid.ForceFull && _CompositeUploadGrid.ForceFull) {
		return;
	}
	if (!_CompositeRestoreGrid.ForceFull) {
		_RestoreCause = cause;
	}
	_CompositeRestoreGrid.Clear(true);
	_CompositeUploadGrid.Clear(true);
}

static void Check_Clean_Tile_Parity(Surface & composite, Surface const & tiles, Rect const & bounds, int sim_frame)
{
	if (_CompositeRestoreGrid.ForceFull || _CompositeRestoreGrid.Oversized || !bounds.Is_Valid()) {
		return;
	}

	int const tc0 = bounds.X >> CompositeDirtyGrid::TILE_SHIFT;
	int const tc1 = (bounds.X + bounds.Width - 1) >> CompositeDirtyGrid::TILE_SHIFT;
	int const tr0 = bounds.Y >> CompositeDirtyGrid::TILE_SHIFT;
	int const tr1 = (bounds.Y + bounds.Height - 1) >> CompositeDirtyGrid::TILE_SHIFT;

	uint8_t const * comp_base = nullptr;
	uint8_t const * tile_base = nullptr;
	{
		CompositeDirtyKnownLockScope known_lock;
		comp_base = static_cast<uint8_t const *>(composite.Lock(bounds.Top_Left()));
		tile_base = static_cast<uint8_t const *>(const_cast<Surface &>(tiles).Lock(bounds.Top_Left()));
	}

	int const bpp = composite.Bytes_Per_Pixel();
	int const comp_stride = composite.Stride();
	int const tile_stride = tiles.Stride();
	int mismatch_tiles = 0;
	int first_x = 0;
	int first_y = 0;

	if (comp_base != nullptr && tile_base != nullptr && bpp > 0 && bpp == tiles.Bytes_Per_Pixel()) {
		for (int r = tr0; r <= tr1; ++r) {
			for (int c = tc0; c <= tc1; ++c) {
				if (_CompositeRestoreGrid.Is_Tile_Dirty(c, r)) {
					continue;
				}
				Rect const tile_rect(
					c << CompositeDirtyGrid::TILE_SHIFT,
					r << CompositeDirtyGrid::TILE_SHIFT,
					CompositeDirtyGrid::TILE_SIZE,
					CompositeDirtyGrid::TILE_SIZE);
				Rect const clip = Intersect(bounds, tile_rect);
				if (!clip.Is_Valid()) {
					continue;
				}
				size_t const x_off = static_cast<size_t>(clip.X - bounds.X) * static_cast<size_t>(bpp);
				size_t const row_bytes = static_cast<size_t>(clip.Width) * static_cast<size_t>(bpp);
				int const y_off = clip.Y - bounds.Y;
				bool matched = true;
				for (int y = 0; y < clip.Height; ++y) {
					uint8_t const * c_row = comp_base + static_cast<size_t>(y_off + y) * static_cast<size_t>(comp_stride) + x_off;
					uint8_t const * t_row = tile_base + static_cast<size_t>(y_off + y) * static_cast<size_t>(tile_stride) + x_off;
					if (std::memcmp(c_row, t_row, row_bytes) != 0) {
						matched = false;
						break;
					}
				}
				if (!matched) {
					if (mismatch_tiles == 0) {
						first_x = clip.X;
						first_y = clip.Y;
					}
					++mismatch_tiles;
				}
			}
		}
	}

	if (tile_base != nullptr) {
		const_cast<Surface &>(tiles).Unlock();
	}
	if (comp_base != nullptr) {
		composite.Unlock();
	}

	if (mismatch_tiles > 0) {
		DebugString("CompositeDirty parity mismatch at frame=%d clean_tiles=%d first=(%d,%d)\n", sim_frame, mismatch_tiles, first_x, first_y);
		Force_Composite_Grids(CAUSE_OTHER);
	}
}

} // namespace

void CompositeDirty_Reset(void)
{
	Force_Composite_Grids(CAUSE_RESET);
	_SidebarUploadGrid.Clear(true);
}

void CompositeDirty_Mark_Surface(Surface const * surface, Rect const & rect)
{
	if (surface == nullptr || !rect.Is_Valid()) {
		return;
	}
	if (CompositeSurface != nullptr && surface == CompositeSurface) {
		if (Video_Ui_Lifts_Composite_Rect(rect.X, rect.Y, rect.Width, rect.Height)) {
			return;
		}
		Ensure_Composite_Configured(surface->Get_Width(), surface->Get_Height());
		_CompositeRestoreGrid.Mark_Rect(rect);
		_CompositeUploadGrid.Mark_Rect(rect);
	} else if (SidebarSurface != nullptr && surface == SidebarSurface) {
		Ensure_Sidebar_Configured(surface->Get_Width(), surface->Get_Height());
		_SidebarUploadGrid.Mark_Rect(rect);
	} else if (TileSurface != nullptr && surface == TileSurface) {
		if (!_OverlayKeyOn) {
			CompositeDirty_Notify_Tile_Updated(rect);
		}
	}
}

void CompositeDirty_Mark_Surface_Point(Surface const * surface, int x, int y)
{
	if (surface == nullptr) {
		return;
	}
	CompositeDirty_Mark_Surface(surface, Rect(x, y, 1, 1));
}

void CompositeDirty_Force_Full_Surface(Surface const * surface)
{
	if (surface == nullptr) {
		return;
	}
	if (CompositeSurface != nullptr && surface == CompositeSurface) {
		Ensure_Composite_Configured(surface->Get_Width(), surface->Get_Height());
		++_RawLockEventsComposite;
		if (!_CompositeRestoreGrid.ForceFull) {
			Note_Raw_Lock_Caller(false);
		}
		Force_Composite_Grids(CAUSE_RAW_COMPOSITE);
	} else if (TileSurface != nullptr && surface == TileSurface) {
		if (_OverlayKeyOn) {
			return;		// The tile layer is not shown while the GPU world view draws the world.
		}
		Surface const * ref = (CompositeSurface != nullptr) ? CompositeSurface : TileSurface;
		Ensure_Composite_Configured(ref->Get_Width(), ref->Get_Height());
		++_RawLockEventsTile;
		if (!_CompositeRestoreGrid.ForceFull) {
			Note_Raw_Lock_Caller(true);
		}
		Force_Composite_Grids(CAUSE_RAW_TILE);
	} else if (SidebarSurface != nullptr && surface == SidebarSurface) {
		Ensure_Sidebar_Configured(surface->Get_Width(), surface->Get_Height());
		_SidebarUploadGrid.Clear(true);
	}
}

void CompositeDirty_Push_Known_Lock(void)
{
	++_KnownLockDepth;
}

void CompositeDirty_Pop_Known_Lock(void)
{
	if (_KnownLockDepth > 0) {
		--_KnownLockDepth;
	}
}

bool CompositeDirty_Is_Known_Lock(void)
{
	return _KnownLockDepth > 0;
}

void CompositeDirty_Set_Overlay_Key(bool on, unsigned short key)
{
	if (on && !_OverlayKeyOn) {
		_OverlayKeyFilled = false;	// The tactical view still holds the CPU picture: key all of it.
	}
	_OverlayKeyOn = on;
	_OverlayKey = key;
}

void CompositeDirty_Notify_Full_Tactical(void)
{
	if (_OverlayKeyOn) {
		return;		// Pans and full redraws change the tile layer only; the overlay is redrawn as before.
	}
	Surface const * ref = (CompositeSurface != nullptr) ? CompositeSurface : TileSurface;
	if (ref != nullptr) {
		Ensure_Composite_Configured(ref->Get_Width(), ref->Get_Height());
	}
	Force_Composite_Grids(CAUSE_TACTICAL);
}

void CompositeDirty_Notify_Tile_Updated(Rect const & rect)
{
	if (!rect.Is_Valid() || _OverlayKeyOn) {
		return;
	}
	Surface const * ref = (CompositeSurface != nullptr) ? CompositeSurface : TileSurface;
	if (ref == nullptr) {
		return;
	}
	Ensure_Composite_Configured(ref->Get_Width(), ref->Get_Height());
	_CompositeRestoreGrid.Mark_Rect(rect);
	_CompositeUploadGrid.Mark_Rect(rect);
}

void CompositeDirty_Begin_Foreground_Restore(Surface & composite, Surface const & tiles, Rect const & tactical_rect, int sim_frame)
{
	int const cw = composite.Get_Width();
	int const ch = composite.Get_Height();
	int const tw = tiles.Get_Width();
	int const th = tiles.Get_Height();
	Rect const bounds = Intersect(tactical_rect, Rect(0, 0, std::min(cw, tw), std::min(ch, th)));
	_LastRestoreTracked = false;
	if (!bounds.Is_Valid()) {
		return;
	}

	bool const tracked = (CompositeSurface != nullptr && &composite == CompositeSurface && TileSurface != nullptr && &tiles == TileSurface && cw == tw && ch == th);
	if (!tracked) {
		{
			CompositeDirtyKnownLockScope known_lock;
			if (_OverlayKeyOn) {
				composite.Fill_Rect(bounds, _OverlayKey);
			} else {
				composite.Blit_From(bounds, tiles, bounds);
			}
		}
		if (CompositeSurface != nullptr && &composite == CompositeSurface) {
			Ensure_Composite_Configured(cw, ch);
			_CompositeRestoreGrid.Clear(false);
			_CompositeUploadGrid.Mark_Rect(bounds);
		}
		++_RestoreRectsAccum;
		_RestoreBytesAccum += static_cast<uint64_t>(bounds.Width) * static_cast<uint64_t>(bounds.Height) * static_cast<uint64_t>(std::max(1, composite.Bytes_Per_Pixel()));
		++_RestoreFramesAccum;
		++_FullFallbacksThisWindow;
		++_FullByUntracked;
		return;
	}

	Ensure_Composite_Configured(cw, ch);

	// GPU world view, slice 2: the first keyed frame keys the whole view (CAUSE_OTHER in the stats).
	if (_OverlayKeyOn && !_OverlayKeyFilled) {
		Force_Composite_Grids(CAUSE_OTHER);
		_OverlayKeyFilled = true;
	}

	int const compare_interval = GpuCompare_Get_Interval();
	if (compare_interval > 0 && (sim_frame % compare_interval) == 0) {
		Check_Clean_Tile_Parity(composite, tiles, bounds, sim_frame);
	}

	_CompositeUploadGrid.Or_With(_CompositeRestoreGrid);

	Rect restore_rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const restore_count = _CompositeRestoreGrid.Build_Rects(bounds, restore_rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40);
	bool const triggered_full = _CompositeRestoreGrid.ForceFull || _CompositeRestoreGrid.Oversized
		|| (restore_count == 1 && restore_rects[0] == bounds && _CompositeRestoreGrid.Count_Dirty_Tiles(bounds) > 0);
	if (triggered_full) {
		++_FullFallbacksThisWindow;
		if (_CompositeRestoreGrid.ForceFull || _CompositeRestoreGrid.Oversized) {
			switch (_RestoreCause) {
				case CAUSE_RESET:			++_FullByReset; break;
				case CAUSE_RAW_COMPOSITE:	++_FullByRawLockComposite; break;
				case CAUSE_RAW_TILE:		++_FullByRawLockTile; break;
				case CAUSE_TACTICAL:		++_FullByTacticalFull; break;
				default:				++_FullByOther; break;
			}
		} else if (_CompositeRestoreGrid.Count_Dirty_Tiles(bounds) * 100 > _CompositeRestoreGrid.Total_Tiles_In(bounds) * 40) {
			++_FullByCoverage;
		} else {
			++_FullByRectOverflow;
		}
	}

	int const bpp = std::max(1, composite.Bytes_Per_Pixel());
	uint64_t restore_bytes = 0;
	if (restore_count > 0) {
		CompositeDirtyKnownLockScope known_lock;
		for (int i = 0; i < restore_count; ++i) {
			if (_OverlayKeyOn) {
				composite.Fill_Rect(restore_rects[i], _OverlayKey);
				restore_bytes += static_cast<uint64_t>(restore_rects[i].Width) * static_cast<uint64_t>(restore_rects[i].Height) * static_cast<uint64_t>(bpp);
				continue;
			}
			composite.Blit_From(restore_rects[i], tiles, restore_rects[i]);
			restore_bytes += static_cast<uint64_t>(restore_rects[i].Width) * static_cast<uint64_t>(restore_rects[i].Height) * static_cast<uint64_t>(bpp);
		}
	}

	// Clear after Blit_From so the copy itself does not keep restored tiles dirty for the next frame.
	_CompositeRestoreGrid.Clear(false);
	_RestoreCause = CAUSE_NONE;
	_LastRestoreTracked = true;

	_RestoreRectsAccum += static_cast<unsigned int>(restore_count);
	_RestoreBytesAccum += restore_bytes;
	++_RestoreFramesAccum;
}

int CompositeDirty_Pending_Restore_Rects(Rect const & bounds, Rect * out_rects, int max_rects)
{
	if (!_LastRestoreTracked || CompositeSurface == nullptr || out_rects == nullptr || max_rects <= 0) {
		return -1;
	}
	if (_CompositeRestoreGrid.ForceFull || _CompositeRestoreGrid.Oversized) {
		return -1;
	}
	if (_CompositeRestoreGrid.Width != CompositeSurface->Get_Width() || _CompositeRestoreGrid.Height != CompositeSurface->Get_Height()) {
		return -1;
	}
	return _CompositeRestoreGrid.Build_Rects(bounds, out_rects, max_rects, 40);
}

/*
 * Fewer, larger texture updates (dx12_gpu_plan.md section 12, 2026-11-14 normal-play regression).
 * Every update costs a fixed price in bgfx's Direct3D 12 backend (renderer_d3d12.cpp
 * TextureD3D12::update): a new committed upload buffer, a map, a copy and two state transitions of
 * the whole frame texture. The 13-14 Nov BENCH lines fit about 0.2 ms of submit (CPU) and 0.07 ms
 * of GPU per update, and one full-frame upload (13 Nov: submit 3.3 ms, gpu 0.44 ms) was cheaper than
 * seven small ones (14 Nov: 3.7 ms, 1.0 ms). So rectangles are joined, cheapest first, while the
 * joined box adds at most UPLOAD_MERGE_EXTRA_PIXELS that are not being sent anyway; if more than
 * UPLOAD_MERGE_MAX_RECTS remain, the rows they span are sent as one full-width band (contiguous, so
 * the backend can reference the surface instead of copying it). Sending more of the surface than
 * changed is always correct: the texture only mirrors the surface.
 */
static int const UPLOAD_MERGE_EXTRA_PIXELS = 512 * 1024;
static int const UPLOAD_MERGE_MAX_RECTS = 6;

static int Merge_Upload_Rects(Rect * rects, int count, int surface_width)
{
	if (rects == nullptr || count <= 1) {
		return count;
	}
	auto area = [](Rect const & r) -> int64_t {
		return static_cast<int64_t>(r.Width) * static_cast<int64_t>(r.Height);
	};
	auto join = [](Rect const & a, Rect const & b) -> Rect {
		int const x0 = std::min(a.X, b.X);
		int const y0 = std::min(a.Y, b.Y);
		int const x1 = std::max(a.X + a.Width, b.X + b.Width);
		int const y1 = std::max(a.Y + a.Height, b.Y + b.Height);
		return Rect(x0, y0, x1 - x0, y1 - y0);
	};

	if (count <= 48) {
		while (count > 1) {
			int best_i = -1;
			int best_j = -1;
			int64_t best_extra = static_cast<int64_t>(UPLOAD_MERGE_EXTRA_PIXELS) + 1;
			for (int i = 0; i < count; ++i) {
				for (int j = i + 1; j < count; ++j) {
					int64_t const extra = area(join(rects[i], rects[j])) - area(rects[i]) - area(rects[j]);
					if (extra < best_extra) {
						best_extra = extra;
						best_i = i;
						best_j = j;
					}
				}
			}
			if (best_i < 0) {
				break;
			}
			Rect const joined = join(rects[best_i], rects[best_j]);
			rects[best_i] = joined;
			rects[best_j] = rects[--count];
			// Drop what now lies inside the joined box.
			for (int k = 0; k < count;) {
				Rect const & r = rects[k];
				if (k != best_i && r.X >= joined.X && r.Y >= joined.Y && r.X + r.Width <= joined.X + joined.Width && r.Y + r.Height <= joined.Y + joined.Height) {
					--count;
					rects[k] = rects[count];
					if (best_i == count) {
						best_i = k;
					}
				} else {
					++k;
				}
			}
		}
	}

	if (count > UPLOAD_MERGE_MAX_RECTS) {
		int y0 = rects[0].Y;
		int y1 = rects[0].Y + rects[0].Height;
		for (int i = 1; i < count; ++i) {
			y0 = std::min(y0, rects[i].Y);
			y1 = std::max(y1, rects[i].Y + rects[i].Height);
		}
		rects[0] = Rect(0, y0, surface_width, y1 - y0);
		count = 1;
	}
	return count;
}

void CompositeDirty_Upload_Playfield(int mapx, DSurface * map, DSurface * side, int sidex)
{
	if (map == nullptr) {
		return;
	}

	unsigned int upload_rects_total = 0;
	uint64_t upload_bytes_total = 0;

	int const map_w = map->Get_Width();
	int const map_h = map->Get_Height();
	int const map_stride = map->Stride();
	int const map_bpp = std::max(1, map->Bytes_Per_Pixel());
	uint8_t const * map_bytes = static_cast<uint8_t const *>(map->Get_Buffer());

	if (map_bytes != nullptr && map_w > 0 && map_h > 0) {
		if (CompositeSurface != nullptr && static_cast<Surface const *>(map) == CompositeSurface) {
			Ensure_Composite_Configured(map_w, map_h);
			Rect const map_bounds(0, 0, map_w, map_h);
			Rect upload_rects[CompositeDirtyGrid::MAX_OUT_RECTS];
			int const upload_count = Merge_Upload_Rects(upload_rects, _CompositeUploadGrid.Build_Rects(map_bounds, upload_rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40), map_w);
			for (int i = 0; i < upload_count; ++i) {
				Rect const & r = upload_rects[i];
				void const * ptr = map_bytes + static_cast<size_t>(r.Y) * static_cast<size_t>(map_stride) + static_cast<size_t>(r.X) * static_cast<size_t>(map_bpp);
				Backend_Update_Rect(mapx + r.X, r.Y, r.Width, r.Height, ptr, map_stride);
				++upload_rects_total;
				upload_bytes_total += static_cast<uint64_t>(r.Width) * static_cast<uint64_t>(r.Height) * static_cast<uint64_t>(map_bpp);
			}
			_CompositeUploadGrid.Clear(false);
		} else {
			Backend_Update_Rect(mapx, 0, map_w, map_h, map_bytes, map_stride);
			++upload_rects_total;
			upload_bytes_total += static_cast<uint64_t>(map_w) * static_cast<uint64_t>(map_h) * static_cast<uint64_t>(map_bpp);
		}
	}

	if (side != nullptr) {
		int const side_w = side->Get_Width();
		int const side_h = side->Get_Height();
		int const side_stride = side->Stride();
		int const side_bpp = std::max(1, side->Bytes_Per_Pixel());
		uint8_t const * side_bytes = static_cast<uint8_t const *>(side->Get_Buffer());
		if (side_bytes != nullptr && side_w > 0 && side_h > 0) {
			if (SidebarSurface != nullptr && static_cast<Surface const *>(side) == SidebarSurface) {
				Ensure_Sidebar_Configured(side_w, side_h);
				Rect const side_bounds(0, 0, side_w, side_h);
				Rect upload_rects[CompositeDirtyGrid::MAX_OUT_RECTS];
				int const upload_count = Merge_Upload_Rects(upload_rects, _SidebarUploadGrid.Build_Rects(side_bounds, upload_rects, CompositeDirtyGrid::MAX_OUT_RECTS, 40), side_w);
				for (int i = 0; i < upload_count; ++i) {
					Rect const & r = upload_rects[i];
					void const * ptr = side_bytes + static_cast<size_t>(r.Y) * static_cast<size_t>(side_stride) + static_cast<size_t>(r.X) * static_cast<size_t>(side_bpp);
					Backend_Update_Rect(sidex + r.X, r.Y, r.Width, r.Height, ptr, side_stride);
					++upload_rects_total;
					upload_bytes_total += static_cast<uint64_t>(r.Width) * static_cast<uint64_t>(r.Height) * static_cast<uint64_t>(side_bpp);
				}
				_SidebarUploadGrid.Clear(false);
			} else {
				Backend_Update_Rect(sidex, 0, side_w, side_h, side_bytes, side_stride);
				++upload_rects_total;
				upload_bytes_total += static_cast<uint64_t>(side_w) * static_cast<uint64_t>(side_h) * static_cast<uint64_t>(side_bpp);
			}
		}
	}

	_UploadRectsAccum += upload_rects_total;
	_UploadBytesAccum += upload_bytes_total;
	++_UploadFramesAccum;
}

CompositeDirtyPerfStats CompositeDirty_Take_Perf_Stats(void)
{
	CompositeDirtyPerfStats stats;
	if (_RestoreFramesAccum > 0) {
		stats.RestoreRectsAvg = (_RestoreRectsAccum + (_RestoreFramesAccum / 2)) / _RestoreFramesAccum;
		uint64_t const avg_bytes = _RestoreBytesAccum / _RestoreFramesAccum;
		stats.RestoreKbAvg = static_cast<unsigned int>((avg_bytes + 512ULL) / 1024ULL);
	}
	if (_UploadFramesAccum > 0) {
		stats.UploadRectsAvg = (_UploadRectsAccum + (_UploadFramesAccum / 2)) / _UploadFramesAccum;
		uint64_t const avg_bytes = _UploadBytesAccum / _UploadFramesAccum;
		stats.UploadKbAvg = static_cast<unsigned int>((avg_bytes + 512ULL) / 1024ULL);
	}
	stats.FullFallbacks = _FullFallbacksThisWindow;
	stats.FullByReset = _FullByReset;
	stats.FullByRawLockComposite = _FullByRawLockComposite;
	stats.FullByRawLockTile = _FullByRawLockTile;
	stats.FullByTacticalFull = _FullByTacticalFull;
	stats.FullByCoverage = _FullByCoverage;
	stats.FullByRectOverflow = _FullByRectOverflow;
	stats.FullByUntracked = _FullByUntracked;
	stats.FullByOther = _FullByOther;

	/*
	 * One extra line per window that had full restores, written just before the BENCH line it
	 * explains. The counts add up to cfull; "rawlock" ones are writers that locked the
	 * composite or tile surface without announcing it, and each caller line gives the module
	 * relative addresses of the Lock call, its caller and that one's caller (resolve them
	 * against Game.pdb).
	 */
	if (_FullFallbacksThisWindow > 0) {
		DebugString("BENCH cfull_cause reset=%d rawlock_composite=%d rawlock_tile=%d tactical_full=%d coverage=%d rect_overflow=%d untracked=%d other=%d lock_events_composite=%u lock_events_tile=%u\n",
			_FullByReset, _FullByRawLockComposite, _FullByRawLockTile, _FullByTacticalFull, _FullByCoverage, _FullByRectOverflow, _FullByUntracked, _FullByOther,
			_RawLockEventsComposite, _RawLockEventsTile);
		for (int i = 0; i < _RawLockCallerCount; ++i) {
			DebugString("BENCH cfull_rawlock surface=%s count=%u lock=+0x%x caller=+0x%x outer=+0x%x\n",
				_RawLockCallers[i].Tile ? "tile" : "composite", _RawLockCallers[i].Count,
				_RawLockCallers[i].Rva[0], _RawLockCallers[i].Rva[1], _RawLockCallers[i].Rva[2]);
		}
	}
	_FullByReset = 0;
	_FullByRawLockComposite = 0;
	_FullByRawLockTile = 0;
	_FullByTacticalFull = 0;
	_FullByCoverage = 0;
	_FullByRectOverflow = 0;
	_FullByUntracked = 0;
	_FullByOther = 0;
	_RawLockCallerCount = 0;
	_RawLockEventsComposite = 0;
	_RawLockEventsTile = 0;

	_RestoreRectsAccum = 0;
	_RestoreBytesAccum = 0;
	_RestoreFramesAccum = 0;
	_UploadRectsAccum = 0;
	_UploadBytesAccum = 0;
	_UploadFramesAccum = 0;
	_FullFallbacksThisWindow = 0;
	return stats;
}
