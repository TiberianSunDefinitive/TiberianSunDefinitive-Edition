/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure D3D12 tiled/reserved 64 KB tile pool, 4 KB small-texture placed-heap suballocator,
// and monotonic ResourceMinLODClamp ramp policies. Free of D3D12/bgfx/Win32 headers so it
// can be shared directly between the D3D12 renderer patch and standalone unit tests.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace D3D12Tiled {

inline constexpr uint64_t TILE_BYTES            = 64ull * 1024ull;				// D3D12 standard tile size (64 KB).
inline constexpr uint32_t DEFAULT_HEAP_TILES    = 256u;							// 256 tiles = 16 MB per tile pool heap.
inline constexpr uint64_t DEFAULT_HEAP_BYTES    = uint64_t(DEFAULT_HEAP_TILES) * TILE_BYTES;
inline constexpr uint64_t SMALL_ALIGN_BYTES     = 4ull * 1024ull;				// D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT (4 KB).
inline constexpr uint64_t SMALL_MAX_BYTES       = 64ull * 1024ull;				// Max resource size eligible for 4 KB placement.
inline constexpr uint64_t SMALL_HEAP_BYTES      = 4ull * 1024ull * 1024ull;		// 4 MB placed heap for <=256px small textures.
inline constexpr uint32_t TILED_MIN_DIMENSION   = 512u;							// Default threshold for tiled streaming textures.
inline constexpr uint32_t SMALL_MAX_DIMENSION   = 256u;							// Max dimension for 4 KB small-texture placement.
inline constexpr uint32_t IDLE_HEAP_DROP_FRAMES = 300u;							// ~5 s at 60 fps before dropping idle empty heaps.
inline constexpr float    DEFAULT_LOD_RAMP_SEC  = 0.20f;						// Smooth ResourceMinLODClamp upgrade ramp duration.

inline constexpr bool Is_Power_Of_Two(uint64_t value)
{
	return value != 0ull && (value & (value - 1ull)) == 0ull;
}

inline constexpr uint64_t Align_Up(uint64_t value, uint64_t align)
{
	if (align <= 1ull) {
		return value;
	}
	uint64_t const mask = align - 1ull;
	if (value > UINT64_MAX - mask) {
		return UINT64_MAX;
	}
	return (value + mask) & ~mask;
}

// First mip level whose max(width >> mip, height >> mip) <= max_tail_dim (default 256px).
inline constexpr uint8_t Default_Tail_Mip(uint32_t width, uint32_t height, uint32_t num_mips, uint32_t max_tail_dim = 256u)
{
	if (num_mips <= 1u) {
		return 0u;
	}
	uint32_t w = width;
	uint32_t h = height;
	for (uint32_t mip = 0u; mip + 1u < num_mips; ++mip) {
		uint32_t const dim = (w > h) ? w : h;
		if (dim <= max_tail_dim) {
			return static_cast<uint8_t>(mip);
		}
		w = (w > 1u) ? (w >> 1u) : 1u;
		h = (h > 1u) ? (h >> 1u) : 1u;
	}
	return static_cast<uint8_t>(num_mips - 1u);
}

inline constexpr bool Eligible_For_Tiled(
	uint32_t width,
	uint32_t height,
	uint32_t depth,
	uint32_t num_layers,
	uint32_t num_mips,
	bool is_cube,
	bool is_rt,
	bool is_depth,
	bool is_uav,
	bool is_blit,
	bool is_write_only,
	bool is_external,
	uint32_t min_dim = TILED_MIN_DIMENSION)
{
	if (is_cube || is_rt || is_depth || is_uav || is_blit || is_write_only || is_external) {
		return false;
	}
	if (depth != 1u || num_layers != 1u || num_mips <= 1u) {
		return false;
	}
	return width >= min_dim || height >= min_dim;
}

inline constexpr bool Eligible_For_Small_Placed(
	uint32_t width,
	uint32_t height,
	uint32_t depth,
	uint32_t num_layers,
	uint32_t sample_count,
	bool is_rt,
	bool is_depth,
	bool is_uav,
	bool is_blit,
	bool is_write_only,
	bool is_external)
{
	if (is_rt || is_depth || is_uav || is_blit || is_write_only || is_external) {
		return false;
	}
	if (depth != 1u || num_layers != 1u || sample_count > 1u) {
		return false;
	}
	return width > 0u && height > 0u && width <= SMALL_MAX_DIMENSION && height <= SMALL_MAX_DIMENSION;
}

// Monotonic ResourceMinLODClamp ramp: upgrades descend smoothly toward target_lod (~0.20 s across
// a full mip span); demotions snap immediately upward so unmapped tiles are never sampled.
inline float Advance_Lod_Clamp(float current_lod, float target_lod, float dt_sec,
	float ramp_sec = DEFAULT_LOD_RAMP_SEC, float span_mips = 3.0f)
{
	float const safe_target = (target_lod > 0.0f && std::isfinite(target_lod)) ? target_lod : 0.0f;
	float const safe_cur = (current_lod > 0.0f && std::isfinite(current_lod)) ? current_lod : 0.0f;
	if (safe_target >= safe_cur) {
		return safe_target;
	}
	if (dt_sec <= 0.0f || !std::isfinite(dt_sec)) {
		return safe_cur;
	}
	if (ramp_sec <= 1e-4f) {
		return safe_target;
	}
	float const rate = std::max(1.0f, span_mips) / ramp_sec;
	float const next = safe_cur - rate * dt_sec;
	return (next < safe_target) ? safe_target : next;
}

inline float Eval_Lod_Ramp(float start_lod, float target_lod, float elapsed_sec,
	float ramp_sec = DEFAULT_LOD_RAMP_SEC)
{
	float const safe_start = (start_lod > 0.0f && std::isfinite(start_lod)) ? start_lod : 0.0f;
	float const safe_target = (target_lod > 0.0f && std::isfinite(target_lod)) ? target_lod : 0.0f;
	if (safe_target >= safe_start || ramp_sec <= 1e-4f) {
		return safe_target;
	}
	float const t = std::clamp(elapsed_sec / ramp_sec, 0.0f, 1.0f);
	return safe_start + (safe_target - safe_start) * t;
}

// Physical 64 KB tile coordinate inside one heap of TilePool.
struct TileRef
{
	int32_t HeapId = -1;
	uint32_t TileIndex = 0u;

	bool operator==(TileRef const & rhs) const
	{
		return HeapId == rhs.HeapId && TileIndex == rhs.TileIndex;
	}
};

// Contiguous logical-to-physical tile mapping run inside a single heap, ready for UpdateTileMappings.
struct TileRangeRun
{
	int32_t HeapId = -1;
	uint32_t LogicalStartTile = 0u;
	uint32_t HeapStartTile = 0u;
	uint32_t TileCount = 0u;
};

// Groups a sequence of logical tiles [0..count) into maximal contiguous (HeapId, HeapStartTile) runs.
inline void Compact_Tile_Runs(TileRef const * tiles, size_t count, std::vector<TileRangeRun> & out_runs)
{
	out_runs.clear();
	if (tiles == nullptr || count == 0u) {
		return;
	}
	for (size_t i = 0u; i < count; ) {
		int32_t const heap_id = tiles[i].HeapId;
		uint32_t const heap_start = tiles[i].TileIndex;
		uint32_t run_len = 1u;
		while (i + run_len < count
			&& tiles[i + run_len].HeapId == heap_id
			&& tiles[i + run_len].TileIndex == heap_start + run_len) {
			++run_len;
		}
		out_runs.push_back({ heap_id, static_cast<uint32_t>(i), heap_start, run_len });
		i += run_len;
	}
}

// Uniform 64 KB tile pool backed by growable DEFAULT heaps.
// - Zero external fragmentation: any free 64 KB tile can map to any mip of any reserved texture.
// - Non-empty heaps are allocated from first so idle empty heaps stay clean and reclaimable.
// - Freed/demoted tiles pass through a fence-gated deferred retire list before returning to the
//   free stack, preventing any in-flight GPU draw from reading overwritten physical tile memory.
class TilePool
{
public:
	void Reset(void)
	{
		Heaps_.clear();
		Retired_.clear();
		ReservedTiles_ = 0u;
		MappedTiles_ = 0u;
		FreeTiles_ = 0u;
		RetiredTiles_ = 0u;
		PeakMappedTiles_ = 0u;
	}

	int32_t Add_Heap(uint32_t tile_count = DEFAULT_HEAP_TILES)
	{
		if (tile_count == 0u) {
			return -1;
		}
		int32_t id = -1;
		for (size_t i = 0u; i < Heaps_.size(); ++i) {
			if (!Heaps_[i].Active) {
				id = static_cast<int32_t>(i);
				break;
			}
		}
		if (id < 0) {
			id = static_cast<int32_t>(Heaps_.size());
			Heaps_.emplace_back();
		}
		HeapSlot & slot = Heaps_[size_t(id)];
		slot.Active = true;
		slot.CapacityTiles = tile_count;
		slot.UsedTiles = 0u;
		slot.InFlightRetired = 0u;
		slot.EmptyFrames = 0u;
		slot.LastFence = 0u;
		slot.FreeStack.clear();
		slot.FreeStack.reserve(tile_count);
		// Push descending so pop_back yields tiles 0, 1, 2, ... in contiguous runs.
		for (uint32_t t = tile_count; t-- > 0u; ) {
			slot.FreeStack.push_back(t);
		}
		ReservedTiles_ += tile_count;
		FreeTiles_ += tile_count;
		return id;
	}

	bool Is_Active(int32_t id) const
	{
		return id >= 0 && size_t(id) < Heaps_.size() && Heaps_[size_t(id)].Active;
	}

	bool Is_Empty_Retirable(int32_t id) const
	{
		if (!Is_Active(id)) {
			return false;
		}
		HeapSlot const & s = Heaps_[size_t(id)];
		return s.UsedTiles == 0u && s.InFlightRetired == 0u;
	}

	bool Remove_Heap(int32_t id)
	{
		if (!Is_Empty_Retirable(id)) {
			return false;
		}
		HeapSlot & s = Heaps_[size_t(id)];
		ReservedTiles_ -= s.CapacityTiles;
		FreeTiles_ -= static_cast<uint64_t>(s.FreeStack.size());
		s.Active = false;
		s.CapacityTiles = 0u;
		s.UsedTiles = 0u;
		s.InFlightRetired = 0u;
		s.EmptyFrames = 0u;
		s.LastFence = 0u;
		s.FreeStack.clear();
		return true;
	}

	// Atomically allocates `count` 64 KB tiles into `out_tiles` (appending to out_tiles).
	// Returns false without modifying state if fewer than `count` free tiles are available.
	bool Alloc_Tiles(uint32_t count, std::vector<TileRef> & out_tiles)
	{
		if (count == 0u) {
			return true;
		}
		if (FreeTiles_ < count) {
			return false;
		}
		out_tiles.reserve(out_tiles.size() + count);
		uint32_t remaining = count;

		// Pass 0: fill partially-used active heaps first so empty heaps remain reclaimable.
		// Pass 1: draw from empty active heaps if needed.
		for (int pass = 0; pass < 2 && remaining > 0u; ++pass) {
			bool const want_empty = (pass == 1);
			for (size_t h = 0u; h < Heaps_.size() && remaining > 0u; ++h) {
				HeapSlot & s = Heaps_[h];
				if (!s.Active || s.FreeStack.empty()) {
					continue;
				}
				bool const is_empty = (s.UsedTiles == 0u && s.InFlightRetired == 0u);
				if (is_empty != want_empty) {
					continue;
				}
				uint32_t const take = std::min<uint32_t>(remaining, static_cast<uint32_t>(s.FreeStack.size()));
				for (uint32_t k = 0u; k < take; ++k) {
					uint32_t const tidx = s.FreeStack.back();
					s.FreeStack.pop_back();
					out_tiles.push_back({ static_cast<int32_t>(h), tidx });
				}
				s.UsedTiles += take;
				s.EmptyFrames = 0u;
				remaining -= take;
			}
		}

		MappedTiles_ += count;
		FreeTiles_ -= count;
		if (MappedTiles_ > PeakMappedTiles_) {
			PeakMappedTiles_ = MappedTiles_;
		}
		return true;
	}

	// Unmaps `tiles[0..count)` logically and queues them for reuse once GPU reaches `fence`
	// (or returns them to the free stack immediately when `gpu_idle` is true).
	void Retire_Tiles(TileRef const * tiles, size_t count, uint64_t fence, bool gpu_idle = false)
	{
		if (tiles == nullptr || count == 0u) {
			return;
		}
		for (size_t i = 0u; i < count; ++i) {
			int32_t const hid = tiles[i].HeapId;
			if (!Is_Active(hid)) {
				continue;
			}
			HeapSlot & s = Heaps_[size_t(hid)];
			if (s.UsedTiles == 0u) {
				continue;
			}
			--s.UsedTiles;
			--MappedTiles_;
			if (fence > s.LastFence) {
				s.LastFence = fence;
			}
			if (gpu_idle) {
				s.FreeStack.push_back(tiles[i].TileIndex);
				++FreeTiles_;
			} else {
				++s.InFlightRetired;
				++RetiredTiles_;
				Retired_.push_back({ tiles[i], fence });
			}
		}
	}

	// Returns all fence-completed retired tiles back to their heaps' free stacks.
	uint32_t Drain_Retired(uint64_t completed_fence, bool gpu_idle = false)
	{
		if (Retired_.empty()) {
			return 0u;
		}
		uint32_t reclaimed = 0u;
		size_t out = 0u;
		for (size_t i = 0u; i < Retired_.size(); ++i) {
			RetiredTile const & rt = Retired_[i];
			if (gpu_idle || completed_fence >= rt.Fence) {
				if (Is_Active(rt.Tile.HeapId)) {
					HeapSlot & s = Heaps_[size_t(rt.Tile.HeapId)];
					s.FreeStack.push_back(rt.Tile.TileIndex);
					if (s.InFlightRetired > 0u) {
						--s.InFlightRetired;
					}
					++FreeTiles_;
				}
				if (RetiredTiles_ > 0u) {
					--RetiredTiles_;
				}
				++reclaimed;
			} else {
				Retired_[out++] = rt;
			}
		}
		Retired_.resize(out);
		return reclaimed;
	}

	// Ages empty retirable heaps by one frame and returns the longest-empty heap >= min_empty_frames
	// (or -1 if none qualifies). Always keeps at least `min_keep_heaps` active heaps.
	int32_t Tick_And_Pick_Idle_Heap(uint32_t min_empty_frames = IDLE_HEAP_DROP_FRAMES, uint32_t min_keep_heaps = 1u)
	{
		uint32_t active = 0u;
		int32_t best = -1;
		uint32_t best_frames = 0u;
		uint64_t best_fence = UINT64_MAX;
		for (size_t i = 0u; i < Heaps_.size(); ++i) {
			HeapSlot & s = Heaps_[i];
			if (!s.Active) {
				continue;
			}
			++active;
			if (s.UsedTiles == 0u && s.InFlightRetired == 0u) {
				++s.EmptyFrames;
				if (s.EmptyFrames >= min_empty_frames) {
					if (best < 0 || s.EmptyFrames > best_frames || (s.EmptyFrames == best_frames && s.LastFence < best_fence)) {
						best = static_cast<int32_t>(i);
						best_frames = s.EmptyFrames;
						best_fence = s.LastFence;
					}
				}
			} else {
				s.EmptyFrames = 0u;
			}
		}
		return (active > min_keep_heaps) ? best : -1;
	}

	// Picks any empty retirable heap (longest-empty first, then oldest fence) for immediate budget trim.
	int32_t Pick_Empty_Heap(void) const
	{
		int32_t best = -1;
		uint32_t best_frames = 0u;
		uint64_t best_fence = UINT64_MAX;
		for (size_t i = 0u; i < Heaps_.size(); ++i) {
			HeapSlot const & s = Heaps_[i];
			if (!s.Active || s.UsedTiles != 0u || s.InFlightRetired != 0u) {
				continue;
			}
			if (best < 0 || s.EmptyFrames > best_frames || (s.EmptyFrames == best_frames && s.LastFence < best_fence)) {
				best = static_cast<int32_t>(i);
				best_frames = s.EmptyFrames;
				best_fence = s.LastFence;
			}
		}
		return best;
	}

	size_t Slot_Count(void) const { return Heaps_.size(); }
	uint32_t Active_Heap_Count(void) const
	{
		uint32_t n = 0u;
		for (HeapSlot const & s : Heaps_) {
			if (s.Active) { ++n; }
		}
		return n;
	}
	uint64_t Heap_Last_Fence(int32_t id) const { return Is_Active(id) ? Heaps_[size_t(id)].LastFence : 0u; }
	uint32_t Heap_Capacity_Tiles(int32_t id) const { return Is_Active(id) ? Heaps_[size_t(id)].CapacityTiles : 0u; }
	uint64_t Reserved_Tiles(void) const { return ReservedTiles_; }
	uint64_t Mapped_Tiles(void) const { return MappedTiles_; }
	uint64_t Free_Tiles(void) const { return FreeTiles_; }
	uint64_t Retired_Tiles(void) const { return RetiredTiles_; }
	uint64_t Peak_Mapped_Tiles(void) const { return PeakMappedTiles_; }
	uint64_t Reserved_Bytes(void) const { return ReservedTiles_ * TILE_BYTES; }
	uint64_t Mapped_Bytes(void) const { return MappedTiles_ * TILE_BYTES; }
	uint64_t Free_Bytes(void) const { return FreeTiles_ * TILE_BYTES; }
	uint64_t Retired_Bytes(void) const { return RetiredTiles_ * TILE_BYTES; }

	bool Check_Invariants(void) const
	{
		uint64_t sum_cap = 0u;
		uint64_t sum_used = 0u;
		uint64_t sum_free = 0u;
		uint64_t sum_ret = 0u;
		for (HeapSlot const & s : Heaps_) {
			if (!s.Active) {
				continue;
			}
			if (uint64_t(s.UsedTiles) + uint64_t(s.InFlightRetired) + uint64_t(s.FreeStack.size()) != uint64_t(s.CapacityTiles)) {
				return false;
			}
			std::vector<uint8_t> seen(s.CapacityTiles, 0u);
			for (uint32_t tidx : s.FreeStack) {
				if (tidx >= s.CapacityTiles || seen[tidx] != 0u) {
					return false;
				}
				seen[tidx] = 1u;
			}
			sum_cap += s.CapacityTiles;
			sum_used += s.UsedTiles;
			sum_free += s.FreeStack.size();
			sum_ret += s.InFlightRetired;
		}
		return sum_cap == ReservedTiles_
			&& sum_used == MappedTiles_
			&& sum_free == FreeTiles_
			&& sum_ret == RetiredTiles_
			&& sum_ret == Retired_.size()
			&& (MappedTiles_ + FreeTiles_ + RetiredTiles_ == ReservedTiles_);
	}

private:
	struct HeapSlot
	{
		bool Active = false;
		uint32_t CapacityTiles = 0u;
		uint32_t UsedTiles = 0u;
		uint32_t InFlightRetired = 0u;
		uint32_t EmptyFrames = 0u;
		uint64_t LastFence = 0u;
		std::vector<uint32_t> FreeStack;
	};

	struct RetiredTile
	{
		TileRef Tile;
		uint64_t Fence = 0u;
	};

	std::vector<HeapSlot> Heaps_;
	std::vector<RetiredTile> Retired_;
	uint64_t ReservedTiles_ = 0u;
	uint64_t MappedTiles_ = 0u;
	uint64_t FreeTiles_ = 0u;
	uint64_t RetiredTiles_ = 0u;
	uint64_t PeakMappedTiles_ = 0u;
};

// 4 KB small-texture placed-heap suballocator (4 MB DEFAULT heaps, 4 KB placement alignment)
// for <=256px textures where D3D12 GetResourceAllocationInfo reports Alignment == 4096.
// Eliminates 64 KB WDDM alignment waste per small texture with fence-gated deferred retirement.
class SmallTexPool
{
public:
	void Reset(void)
	{
		Heaps_.clear();
		Retired_.clear();
		TotalCapacity_ = 0u;
		TotalUsed_ = 0u;
		TotalRetired_ = 0u;
		PeakUsed_ = 0u;
	}

	int32_t Add_Heap(uint64_t capacity = SMALL_HEAP_BYTES)
	{
		if (capacity < SMALL_ALIGN_BYTES || (capacity % SMALL_ALIGN_BYTES) != 0ull) {
			return -1;
		}
		int32_t id = -1;
		for (size_t i = 0u; i < Heaps_.size(); ++i) {
			if (!Heaps_[i].Active) {
				id = static_cast<int32_t>(i);
				break;
			}
		}
		if (id < 0) {
			id = static_cast<int32_t>(Heaps_.size());
			Heaps_.emplace_back();
		}
		HeapSlot & s = Heaps_[size_t(id)];
		s.Active = true;
		s.Capacity = capacity;
		s.Used = 0u;
		s.InFlightRetired = 0u;
		s.EmptyFrames = 0u;
		s.LastFence = 0u;
		s.FreeSpans.clear();
		s.FreeSpans.push_back({ 0ull, capacity });
		TotalCapacity_ += capacity;
		return id;
	}

	bool Is_Active(int32_t id) const
	{
		return id >= 0 && size_t(id) < Heaps_.size() && Heaps_[size_t(id)].Active;
	}

	bool Is_Empty_Retirable(int32_t id) const
	{
		if (!Is_Active(id)) {
			return false;
		}
		HeapSlot const & s = Heaps_[size_t(id)];
		return s.Used == 0u && s.InFlightRetired == 0u;
	}

	bool Remove_Heap(int32_t id)
	{
		if (!Is_Empty_Retirable(id)) {
			return false;
		}
		HeapSlot & s = Heaps_[size_t(id)];
		TotalCapacity_ -= s.Capacity;
		s.Active = false;
		s.Capacity = 0u;
		s.Used = 0u;
		s.InFlightRetired = 0u;
		s.EmptyFrames = 0u;
		s.LastFence = 0u;
		s.FreeSpans.clear();
		return true;
	}

	// Best-fit 4 KB-aligned allocation, preferring non-empty heaps so empty heaps stay reclaimable.
	bool Alloc(uint64_t size, uint64_t alignment, int32_t & out_heap, uint64_t & out_offset)
	{
		uint64_t const align = (alignment >= SMALL_ALIGN_BYTES) ? alignment : SMALL_ALIGN_BYTES;
		uint64_t const aligned_size = Align_Up(size, SMALL_ALIGN_BYTES);
		if (aligned_size == 0u || aligned_size == UINT64_MAX || !Is_Power_Of_Two(align)) {
			return false;
		}
		for (int pass = 0; pass < 2; ++pass) {
			bool const want_empty = (pass == 1);
			int32_t best_heap = -1;
			size_t best_span = 0u;
			uint64_t best_off = 0u;
			uint64_t best_span_size = UINT64_MAX;

			for (size_t h = 0u; h < Heaps_.size(); ++h) {
				HeapSlot const & s = Heaps_[h];
				if (!s.Active) {
					continue;
				}
				bool const is_empty = (s.Used == 0u && s.InFlightRetired == 0u);
				if (is_empty != want_empty) {
					continue;
				}
				for (size_t i = 0u; i < s.FreeSpans.size(); ++i) {
					Span const & sp = s.FreeSpans[i];
					if (sp.Size < aligned_size) {
						continue;
					}
					uint64_t const off = Align_Up(sp.Offset, align);
					if (off == UINT64_MAX || off < sp.Offset) {
						continue;
					}
					uint64_t const pad = off - sp.Offset;
					if (pad > sp.Size || sp.Size - pad < aligned_size) {
						continue;
					}
					if (best_heap < 0 || sp.Size < best_span_size) {
						best_heap = static_cast<int32_t>(h);
						best_span = i;
						best_off = off;
						best_span_size = sp.Size;
					}
				}
			}

			if (best_heap >= 0) {
				HeapSlot & s = Heaps_[size_t(best_heap)];
				Span const sp = s.FreeSpans[best_span];
				uint64_t const left = best_off - sp.Offset;
				uint64_t const right_off = best_off + aligned_size;
				uint64_t const right = (sp.Offset + sp.Size) - right_off;
				if (left == 0u && right == 0u) {
					s.FreeSpans.erase(s.FreeSpans.begin() + ptrdiff_t(best_span));
				} else if (left > 0u && right == 0u) {
					s.FreeSpans[best_span] = { sp.Offset, left };
				} else if (left == 0u && right > 0u) {
					s.FreeSpans[best_span] = { right_off, right };
				} else {
					s.FreeSpans[best_span] = { sp.Offset, left };
					s.FreeSpans.insert(s.FreeSpans.begin() + ptrdiff_t(best_span + 1u), { right_off, right });
				}
				s.Used += aligned_size;
				s.EmptyFrames = 0u;
				TotalUsed_ += aligned_size;
				if (TotalUsed_ > PeakUsed_) {
					PeakUsed_ = TotalUsed_;
				}
				out_heap = best_heap;
				out_offset = best_off;
				return true;
			}
		}
		return false;
	}

	// Defers returning [offset, offset + size) to the free list until GPU completes `fence`.
	bool Free(int32_t heap_id, uint64_t offset, uint64_t size, uint64_t fence, bool gpu_idle = false)
	{
		if (!Is_Active(heap_id) || size == 0u) {
			return false;
		}
		uint64_t const aligned_size = Align_Up(size, SMALL_ALIGN_BYTES);
		HeapSlot & s = Heaps_[size_t(heap_id)];
		if (aligned_size > s.Used || offset > s.Capacity || aligned_size > s.Capacity - offset) {
			return false;
		}
		s.Used -= aligned_size;
		TotalUsed_ -= aligned_size;
		if (fence > s.LastFence) {
			s.LastFence = fence;
		}
		if (gpu_idle) {
			return Return_Span_Now(s, offset, aligned_size);
		}
		++s.InFlightRetired;
		TotalRetired_ += aligned_size;
		Retired_.push_back({ heap_id, offset, aligned_size, fence });
		return true;
	}

	uint32_t Drain_Retired(uint64_t completed_fence, bool gpu_idle = false)
	{
		if (Retired_.empty()) {
			return 0u;
		}
		uint32_t reclaimed = 0u;
		size_t out = 0u;
		for (size_t i = 0u; i < Retired_.size(); ++i) {
			RetiredSpan const & r = Retired_[i];
			if (gpu_idle || completed_fence >= r.Fence) {
				if (Is_Active(r.HeapId)) {
					HeapSlot & s = Heaps_[size_t(r.HeapId)];
					Return_Span_Now(s, r.Offset, r.Size);
					if (s.InFlightRetired > 0u) {
						--s.InFlightRetired;
					}
				}
				if (TotalRetired_ >= r.Size) {
					TotalRetired_ -= r.Size;
				}
				++reclaimed;
			} else {
				Retired_[out++] = r;
			}
		}
		Retired_.resize(out);
		return reclaimed;
	}

	int32_t Tick_And_Pick_Idle_Heap(uint32_t min_empty_frames = IDLE_HEAP_DROP_FRAMES, uint32_t min_keep_heaps = 1u)
	{
		uint32_t active = 0u;
		int32_t best = -1;
		uint32_t best_frames = 0u;
		uint64_t best_fence = UINT64_MAX;
		for (size_t i = 0u; i < Heaps_.size(); ++i) {
			HeapSlot & s = Heaps_[i];
			if (!s.Active) {
				continue;
			}
			++active;
			if (s.Used == 0u && s.InFlightRetired == 0u) {
				++s.EmptyFrames;
				if (s.EmptyFrames >= min_empty_frames) {
					if (best < 0 || s.EmptyFrames > best_frames || (s.EmptyFrames == best_frames && s.LastFence < best_fence)) {
						best = static_cast<int32_t>(i);
						best_frames = s.EmptyFrames;
						best_fence = s.LastFence;
					}
				}
			} else {
				s.EmptyFrames = 0u;
			}
		}
		return (active > min_keep_heaps) ? best : -1;
	}

	size_t Slot_Count(void) const { return Heaps_.size(); }
	uint32_t Active_Heap_Count(void) const
	{
		uint32_t n = 0u;
		for (HeapSlot const & s : Heaps_) {
			if (s.Active) { ++n; }
		}
		return n;
	}
	uint64_t Heap_Last_Fence(int32_t id) const { return Is_Active(id) ? Heaps_[size_t(id)].LastFence : 0u; }
	uint64_t Capacity_Bytes(void) const { return TotalCapacity_; }
	uint64_t Used_Bytes(void) const { return TotalUsed_; }
	uint64_t Retired_Bytes(void) const { return TotalRetired_; }
	uint64_t Free_Bytes(void) const { return TotalCapacity_ - TotalUsed_ - TotalRetired_; }
	uint64_t Peak_Used_Bytes(void) const { return PeakUsed_; }

	bool Check_Invariants(void) const
	{
		uint64_t sum_cap = 0u;
		uint64_t sum_used = 0u;
		uint64_t sum_free = 0u;
		uint64_t sum_ret_cnt = 0u;
		for (HeapSlot const & s : Heaps_) {
			if (!s.Active) {
				continue;
			}
			uint64_t hfree = 0u;
			for (size_t i = 0u; i < s.FreeSpans.size(); ++i) {
				Span const & sp = s.FreeSpans[i];
				if (sp.Size == 0u || sp.Offset > s.Capacity || sp.Size > s.Capacity - sp.Offset) {
					return false;
				}
				if (i > 0u && s.FreeSpans[i - 1u].Offset + s.FreeSpans[i - 1u].Size >= sp.Offset) {
					return false;
				}
				hfree += sp.Size;
			}
			sum_cap += s.Capacity;
			sum_used += s.Used;
			sum_free += hfree;
			sum_ret_cnt += s.InFlightRetired;
		}
		return sum_cap == TotalCapacity_
			&& sum_used == TotalUsed_
			&& sum_ret_cnt == Retired_.size()
			&& (TotalUsed_ + TotalRetired_ + sum_free == TotalCapacity_);
	}

private:
	struct Span
	{
		uint64_t Offset = 0u;
		uint64_t Size = 0u;
	};

	struct HeapSlot
	{
		bool Active = false;
		uint64_t Capacity = 0u;
		uint64_t Used = 0u;
		uint32_t InFlightRetired = 0u;
		uint32_t EmptyFrames = 0u;
		uint64_t LastFence = 0u;
		std::vector<Span> FreeSpans;
	};

	struct RetiredSpan
	{
		int32_t HeapId = -1;
		uint64_t Offset = 0u;
		uint64_t Size = 0u;
		uint64_t Fence = 0u;
	};

	static bool Return_Span_Now(HeapSlot & s, uint64_t offset, uint64_t size)
	{
		uint64_t const end = offset + size;
		auto it = std::lower_bound(s.FreeSpans.begin(), s.FreeSpans.end(), offset,
			[](Span const & sp, uint64_t off) { return sp.Offset < off; });
		bool const has_prev = (it != s.FreeSpans.begin());
		bool const has_next = (it != s.FreeSpans.end());
		if (has_prev && ((it - 1)->Offset + (it - 1)->Size > offset)) {
			return false;
		}
		if (has_next && (end > it->Offset)) {
			return false;
		}
		bool const merge_prev = has_prev && ((it - 1)->Offset + (it - 1)->Size == offset);
		bool const merge_next = has_next && (end == it->Offset);
		if (merge_prev && merge_next) {
			(it - 1)->Size += size + it->Size;
			s.FreeSpans.erase(it);
		} else if (merge_prev) {
			(it - 1)->Size += size;
		} else if (merge_next) {
			it->Offset = offset;
			it->Size += size;
		} else {
			s.FreeSpans.insert(it, { offset, size });
		}
		return true;
	}

	std::vector<HeapSlot> Heaps_;
	std::vector<RetiredSpan> Retired_;
	uint64_t TotalCapacity_ = 0u;
	uint64_t TotalUsed_ = 0u;
	uint64_t TotalRetired_ = 0u;
	uint64_t PeakUsed_ = 0u;
};

}	// namespace D3D12Tiled
