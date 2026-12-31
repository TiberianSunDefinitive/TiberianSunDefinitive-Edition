/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure range and multi-heap placement allocator for render targets, free of D3D and bgfx types
// so it can be shared between the D3D12 renderer patch and unit tests.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace TargetHeap {

inline constexpr uint64_t ALIGN_DEFAULT           = 64ull * 1024ull;			// 64 KB for standard textures.
inline constexpr uint64_t ALIGN_MSAA              = 4ull * 1024ull * 1024ull;	// 4 MB for multisampled textures.
inline constexpr uint64_t NORMAL_GROW_HEAP_BYTES  = 128ull * 1024ull * 1024ull;	// Normal growth chunk (keeps total capacity within 256 MB of peak).
inline constexpr uint64_t DEFAULT_HEAP_BYTES      = 256ull * 1024ull * 1024ull;	// Mid-size normal heap chunk (1080p/1440p startup and >128 MB wide normal targets).
inline constexpr uint64_t NORMAL_BASE_HEAP_BYTES  = 576ull * 1024ull * 1024ull;	// Initial 4K match-load normal heap chunk (2 x 576 MB = 1,152 MB minimizes heap-boundary fragmentation).
inline constexpr uint64_t LARGE_HEAP_BYTES        = 512ull * 1024ull * 1024ull;	// Large heap chunk (packs 6144 2x = 504+432 MB and 8192 1x = 384+256 MB into 2 heaps).
inline constexpr uint64_t LARGE_ALLOC_BYTES       = 128ull * 1024ull * 1024ull;	// Minimum size of a huge square tile texture in the large class.
inline constexpr uint32_t LARGE_TILE_MIN_SIDE     = 6144u;						// Only 6144x6144+ square tiles belong in 512 MB large heaps; 4096 tiles and >4K light targets stay normal.
inline constexpr uint64_t LOW_END_ALLOC_BYTES     = 24ull * 1024ull * 1024ull;	// Screen/zoom/world/tile (>= 24 MB) or 4 MB-aligned targets pack from the low end; <= 18 MB water/shadow/UI/bloom from the high end.
inline constexpr uint32_t IDLE_DROP_FRAMES        = 300u;						// Frames outside zoom before an empty excess heap or unadopted ready heap is retired (~5 s at 60 fps).
inline constexpr uint32_t ASYNC_BACKOFF_FRAMES    = 300u;						// Frames to pause background CreateHeap attempts after a failure.
inline constexpr uint64_t OVER_BUDGET_MARGIN_BYTES = 64ull * 1024ull * 1024ull;	// Extra margin above CurrentUsage - Budget when trimming empty heaps over budget.
inline constexpr uint32_t RESIZE_SETTLE_FRAMES    = 15u;						// Presents after window resize stops before rebuilding the match-load reserve.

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

inline constexpr uint64_t Align_Down(uint64_t value, uint64_t align)
{
	if (align <= 1ull) {
		return value;
	}
	return value & ~(align - 1ull);
}

inline constexpr uint32_t Class_Index(bool is_large)
{
	return is_large ? 1u : 0u;
}

// Only huge square model-tile textures (>= 6144x6144, plus their single-sample MSAA resolves)
// or allocations larger than NORMAL_BASE_HEAP_BYTES belong in 512 MB large heaps.
// 4096x4096 2x tiles (<= 128 MB per texture) and wide >4K light targets stay in normal heaps.
inline constexpr bool Use_Large_Heap(uint64_t size, uint32_t width, uint32_t height, bool is_large_resolve = false)
{
	return is_large_resolve
		|| size > NORMAL_BASE_HEAP_BYTES
		|| (size >= LARGE_ALLOC_BYTES && width >= LARGE_TILE_MIN_SIDE && width == height);
}

inline constexpr uint64_t Normal_Startup_Heap_Bytes(uint64_t first_alloc_bytes)
{
	return first_alloc_bytes >= (24ull << 20) ? NORMAL_BASE_HEAP_BYTES : DEFAULT_HEAP_BYTES;
}

inline constexpr uint64_t Normal_Reserve_Chunk_Bytes(uint64_t remaining_bytes)
{
	if (remaining_bytes <= NORMAL_GROW_HEAP_BYTES) {
		return NORMAL_GROW_HEAP_BYTES;
	}
	if (remaining_bytes <= NORMAL_BASE_HEAP_BYTES) {
		return Align_Up(remaining_bytes, 64ull * 1024ull * 1024ull);
	}
	if (remaining_bytes - NORMAL_BASE_HEAP_BYTES < NORMAL_GROW_HEAP_BYTES) {
		return Align_Up((remaining_bytes + 1ull) / 2ull, 64ull * 1024ull * 1024ull);
	}
	return NORMAL_BASE_HEAP_BYTES;
}

inline constexpr uint64_t Normal_Grow_Bytes_For(uint64_t min_bytes)
{
	uint64_t const chunk = min_bytes <= NORMAL_GROW_HEAP_BYTES
		? NORMAL_GROW_HEAP_BYTES
		: (min_bytes <= DEFAULT_HEAP_BYTES ? DEFAULT_HEAP_BYTES : NORMAL_BASE_HEAP_BYTES);
	uint64_t const base = min_bytes > chunk ? min_bytes : chunk;
	return Align_Up(base, ALIGN_MSAA);
}

inline constexpr uint64_t Heap_Bytes_For(uint64_t min_bytes, bool use_large, uint64_t chunk_bytes = 0ull)
{
	uint64_t const chunk = chunk_bytes != 0ull
		? chunk_bytes
		: (use_large ? LARGE_HEAP_BYTES : Normal_Grow_Bytes_For(min_bytes));
	uint64_t const base = min_bytes > chunk ? min_bytes : chunk;
	return Align_Up(base, ALIGN_MSAA);
}

inline constexpr uint64_t Heap_Bytes_For(uint64_t min_bytes, uint64_t chunk_bytes = 0ull)
{
	return Heap_Bytes_For(min_bytes, min_bytes > DEFAULT_HEAP_BYTES, chunk_bytes);
}

// Peak zoom floor in live used bytes rounded up to whole chunks, rather than raw heap capacity,
// so a transient fragmentation spike or speculative heap never ratchets the floor up permanently.
inline constexpr uint64_t Zoom_Peak_Floor(uint64_t used_bytes, uint64_t chunk_bytes)
{
	return used_bytes == 0ull ? 0ull : Align_Up(used_bytes, chunk_bytes);
}

// Effective floor for idle-heap retention outside zoom. A recent async reserve request (within
// hold_frames, even when already satisfied) raises the floor so requested heaps never cycle.
inline constexpr uint64_t Effective_Keep_Floor(
	uint64_t base_floor_bytes,
	uint64_t zoom_peak_floor_bytes,
	uint64_t recent_request_bytes,
	uint32_t current_frame,
	uint32_t recent_request_frame,
	uint32_t hold_frames = IDLE_DROP_FRAMES)
{
	uint64_t floor = base_floor_bytes > zoom_peak_floor_bytes ? base_floor_bytes : zoom_peak_floor_bytes;
	if (recent_request_bytes > floor && current_frame >= recent_request_frame
		&& (current_frame - recent_request_frame) < hold_frames) {
		floor = recent_request_bytes;
	}
	return floor;
}

inline constexpr bool Can_Idle_Drop_Heap(
	uint32_t empty_frames,
	uint64_t class_capacity,
	uint64_t heap_cap,
	uint64_t keep_floor,
	uint32_t idle_frames = IDLE_DROP_FRAMES)
{
	return empty_frames >= idle_frames && class_capacity >= heap_cap + keep_floor;
}

// Bytes of empty/ready heaps to drop when usage (+ extra_bytes) exceeds budget, with a small
// margin and subtracting heaps already retired and awaiting GPU completion.
inline constexpr uint64_t Over_Budget_Drop_Bytes(
	uint64_t current_usage,
	uint64_t extra_bytes,
	uint64_t budget,
	uint64_t retired_bytes,
	uint64_t margin_bytes = OVER_BUDGET_MARGIN_BYTES)
{
	uint64_t const projected = extra_bytes > UINT64_MAX - current_usage ? UINT64_MAX : (current_usage + extra_bytes);
	if (projected <= budget) {
		return 0ull;
	}
	uint64_t const excess = projected - budget;
	uint64_t const need = margin_bytes > UINT64_MAX - excess ? UINT64_MAX : (excess + margin_bytes);
	return need > retired_bytes ? (need - retired_bytes) : 0ull;
}

struct EmptyHeapCandidate
{
	int32_t  Id = -1;
	uint64_t Capacity = 0;
	uint32_t EmptyFrames = 0;
	uint64_t LastFence = 0;
};

// Picks the next active empty heap to retire: longest empty first, tie-breaking by oldest fence.
inline int32_t Pick_Longest_Empty_Heap(EmptyHeapCandidate const * candidates, size_t count)
{
	int32_t best = -1;
	for (size_t i = 0; i < count; ++i) {
		if (candidates[i].Id < 0 || candidates[i].Capacity == 0ull) {
			continue;
		}
		if (best < 0
			|| candidates[i].EmptyFrames > candidates[size_t(best)].EmptyFrames
			|| (candidates[i].EmptyFrames == candidates[size_t(best)].EmptyFrames
				&& candidates[i].LastFence < candidates[size_t(best)].LastFence)) {
			best = int32_t(i);
		}
	}
	return best < 0 ? -1 : candidates[size_t(best)].Id;
}

// Budget available for target reserves while preserving max(512 MB, budget/8) headroom.
inline constexpr uint64_t Reserve_Budget_Available(uint64_t current_usage, uint64_t budget)
{
	uint64_t const eighth = budget / 8ull;
	uint64_t const margin = eighth > (512ull << 20) ? eighth : (512ull << 20);
	uint64_t const floor = current_usage > UINT64_MAX - margin ? UINT64_MAX : (current_usage + margin);
	return budget > floor ? (budget - floor) : 0ull;
}

// True when the background worker may start creating a heap of want_size bytes:
// no worker is running, that class's ready slot is empty, back-off has expired, and budget allows it.
inline constexpr bool Can_Start_Async_Heap(
	bool worker_running,
	bool class_slot_occupied,
	uint32_t backoff_frames,
	uint64_t current_usage,
	uint64_t want_size,
	uint64_t budget)
{
	if (worker_running || class_slot_occupied || backoff_frames > 0u || want_size == 0ull) {
		return false;
	}
	uint64_t const twelfth = budget / 12ull;
	uint64_t const margin = twelfth > (256ull << 20) ? twelfth : (256ull << 20);
	if (want_size > UINT64_MAX - margin || current_usage > UINT64_MAX - (want_size + margin)) {
		return false;
	}
	return budget > current_usage + want_size + margin;
}

// Room check for the sharp zoomed scene target: counts free spans inside partly used normal heaps
// (which are not subtracted from gpuMemoryUsed) so a second zoom is not refused when its memory
// is already free inside an active normal heap.
inline constexpr bool Has_Dense_Scene_Room(
	int64_t gpu_memory_max,
	int64_t gpu_memory_used,
	int64_t normal_partial_free,
	int64_t need_bytes,
	int64_t safety_margin = 256ll << 20)
{
	int64_t const extra = normal_partial_free > 0 ? normal_partial_free : 0;
	return (gpu_memory_max - gpu_memory_used + extra) > (need_bytes + safety_margin);
}

// On Heap Tier 1, grows a 75%-full tile one step ahead; evaluating this before the idle-shrink
// check keeps an intentionally enlarged tile from cycling every 900 presents.
inline constexpr int Tier1_Grown_Tile_Side(
	int side,
	int kind,
	int max_side_for_kind,
	bool packed_three_quarters_full,
	int const * sides,
	size_t side_count,
	int max_room_side)
{
	if (!packed_three_quarters_full || kind != 0 || side >= max_side_for_kind) {
		return side;
	}
	for (size_t i = 0; i < side_count; ++i) {
		if (sides[i] > side && sides[i] <= max_room_side) {
			return sides[i];
		}
	}
	return side;
}

// True when a square CardShelf packing has filled at least three quarters of the tile texture
// (by total occupied shelf area or committed completed rows), so the next size can be prepared ahead.
inline constexpr bool Tile_Three_Quarters_Full(int used_y, int used_x, int row_high, int shelf_size)
{
	if (shelf_size <= 0 || used_y < 0 || used_x < 0 || row_high < 0) {
		return false;
	}
	int64_t const side = int64_t(shelf_size);
	int64_t const total = side * side;
	int64_t const filled = int64_t(used_y) * side + int64_t(used_x) * int64_t(row_high);
	return 4 * filled >= 3 * total || 4 * int64_t(used_y) >= 3 * side;
}

struct Span
{
	uint64_t Offset = 0;
	uint64_t Size = 0;
};

// Free-list range allocator over [0, Capacity) with bidirectional alignment-aware best-fit selection
// (large / 4 MB MSAA targets from the low end, small 64 KB targets from the high end) and eager coalescing.
class RangeAllocator
{
public:
	void Reset(uint64_t capacity)
	{
		Capacity_ = capacity;
		Used_ = 0;
		Free_.clear();
		if (capacity > 0ull) {
			Free_.push_back({ 0ull, capacity });
		}
	}

	bool Find_Best(uint64_t size, uint64_t alignment, bool from_high, size_t & out_idx, uint64_t & out_aligned, uint64_t & out_span_size, uint64_t & out_pad) const
	{
		if (size == 0ull || !Is_Power_Of_Two(alignment) || size > Capacity_ - Used_) {
			return false;
		}
		bool found = false;
		size_t best_idx = 0;
		uint64_t best_aligned = 0;
		uint64_t best_span_size = UINT64_MAX;
		uint64_t best_pad = UINT64_MAX;

		for (size_t i = 0; i < Free_.size(); ++i) {
			Span const & s = Free_[i];
			if (s.Size < size) {
				continue;
			}
			uint64_t aligned = 0;
			uint64_t pad = 0;
			if (!from_high) {
				aligned = Align_Up(s.Offset, alignment);
				if (aligned == UINT64_MAX || aligned < s.Offset) {
					continue;
				}
				pad = aligned - s.Offset;
				if (pad > s.Size || s.Size - pad < size) {
					continue;
				}
			} else {
				uint64_t const span_end = s.Offset + s.Size;
				if (span_end < size) {
					continue;
				}
				uint64_t const raw_start = span_end - size;
				aligned = Align_Down(raw_start, alignment);
				if (aligned < s.Offset) {
					continue;
				}
				pad = raw_start - aligned;
			}
			bool const better = !found
				|| s.Size < best_span_size
				|| (s.Size == best_span_size && pad < best_pad)
				|| (s.Size == best_span_size && pad == best_pad && (from_high ? aligned > best_aligned : aligned < best_aligned));
			if (better) {
				found = true;
				best_idx = i;
				best_aligned = aligned;
				best_span_size = s.Size;
				best_pad = pad;
			}
		}

		if (!found) {
			return false;
		}
		out_idx = best_idx;
		out_aligned = best_aligned;
		out_span_size = best_span_size;
		out_pad = best_pad;
		return true;
	}

	bool Find_Best(uint64_t size, uint64_t alignment, size_t & out_idx, uint64_t & out_aligned, uint64_t & out_span_size, uint64_t & out_pad) const
	{
		return Find_Best(size, alignment, false, out_idx, out_aligned, out_span_size, out_pad);
	}

	bool Alloc_At(size_t idx, uint64_t aligned, uint64_t size)
	{
		if (idx >= Free_.size() || size == 0ull) {
			return false;
		}
		Span const s = Free_[idx];
		if (aligned < s.Offset || aligned - s.Offset > s.Size || s.Size - (aligned - s.Offset) < size) {
			return false;
		}
		uint64_t const left_size = aligned - s.Offset;
		uint64_t const right_offset = aligned + size;
		uint64_t const right_size = (s.Offset + s.Size) - right_offset;

		if (left_size == 0ull && right_size == 0ull) {
			Free_.erase(Free_.begin() + ptrdiff_t(idx));
		} else if (left_size > 0ull && right_size == 0ull) {
			Free_[idx] = { s.Offset, left_size };
		} else if (left_size == 0ull && right_size > 0ull) {
			Free_[idx] = { right_offset, right_size };
		} else {
			Free_[idx] = { s.Offset, left_size };
			Free_.insert(Free_.begin() + ptrdiff_t(idx + 1u), { right_offset, right_size });
		}
		Used_ += size;
		return true;
	}

	bool Alloc(uint64_t size, uint64_t alignment, bool from_high, uint64_t & out_offset)
	{
		size_t idx = 0;
		uint64_t aligned = 0;
		uint64_t span_size = 0;
		uint64_t pad = 0;
		if (!Find_Best(size, alignment, from_high, idx, aligned, span_size, pad)) {
			return false;
		}
		if (!Alloc_At(idx, aligned, size)) {
			return false;
		}
		out_offset = aligned;
		return true;
	}

	bool Alloc(uint64_t size, uint64_t alignment, uint64_t & out_offset)
	{
		return Alloc(size, alignment, false, out_offset);
	}

	bool Free(uint64_t offset, uint64_t size)
	{
		if (size == 0ull || offset > Capacity_ || size > Capacity_ - offset || size > Used_) {
			return false;
		}
		uint64_t const end = offset + size;

		auto it = std::lower_bound(Free_.begin(), Free_.end(), offset,
			[](Span const & s, uint64_t off) { return s.Offset < off; });

		bool const has_prev = (it != Free_.begin());
		bool const has_next = (it != Free_.end());
		if (has_prev) {
			Span const & prev = *(it - 1);
			if (prev.Offset + prev.Size > offset) {
				return false;	// Overlaps an already-free span.
			}
		}
		if (has_next) {
			if (end > it->Offset) {
				return false;	// Overlaps an already-free span.
			}
		}

		bool const merge_prev = has_prev && ((it - 1)->Offset + (it - 1)->Size == offset);
		bool const merge_next = has_next && (end == it->Offset);

		if (merge_prev && merge_next) {
			(it - 1)->Size += size + it->Size;
			Free_.erase(it);
		} else if (merge_prev) {
			(it - 1)->Size += size;
		} else if (merge_next) {
			it->Offset = offset;
			it->Size += size;
		} else {
			Free_.insert(it, { offset, size });
		}
		Used_ -= size;
		return true;
	}

	uint64_t Largest_Free(uint64_t alignment) const
	{
		if (!Is_Power_Of_Two(alignment)) {
			return 0ull;
		}
		uint64_t largest = 0ull;
		for (size_t i = 0; i < Free_.size(); ++i) {
			Span const & s = Free_[i];
			uint64_t const aligned = Align_Up(s.Offset, alignment);
			if (aligned == UINT64_MAX || aligned < s.Offset) {
				continue;
			}
			uint64_t const pad = aligned - s.Offset;
			if (pad <= s.Size && s.Size - pad > largest) {
				largest = s.Size - pad;
			}
		}
		return largest;
	}

	uint64_t Capacity(void) const { return Capacity_; }
	uint64_t Used(void) const { return Used_; }
	uint64_t Free_Bytes(void) const { return Capacity_ - Used_; }
	bool Empty(void) const { return Used_ == 0ull; }
	size_t Span_Count(void) const { return Free_.size(); }
	Span const * Spans(void) const { return Free_.empty() ? nullptr : Free_.data(); }

	bool Check_Invariants(void) const
	{
		uint64_t free_sum = 0ull;
		for (size_t i = 0; i < Free_.size(); ++i) {
			Span const & s = Free_[i];
			if (s.Size == 0ull || s.Offset > Capacity_ || s.Size > Capacity_ - s.Offset) {
				return false;
			}
			if (i > 0u) {
				Span const & prev = Free_[i - 1u];
				if (prev.Offset + prev.Size >= s.Offset) {
					return false;	// Overlapping, unsorted, or uncoalesced adjacent spans.
				}
			}
			free_sum += s.Size;
		}
		return Used_ <= Capacity_ && free_sum == Capacity_ - Used_;
	}

private:
	uint64_t Capacity_ = 0;
	uint64_t Used_ = 0;
	std::vector<Span> Free_;
};

// Multi-heap pool: separates normal (<= 256 MB) and large (> 256 MB) heaps so giant tile targets
// pack tightly at the low end of 512 MB heaps without being fragmented by small screen/world targets,
// while always preferring non-empty heaps so empty heaps remain reclaimable.
class Pool
{
public:
	void Reset(void)
	{
		Heaps_.clear();
		TotalCapacity_ = 0;
		TotalUsed_ = 0;
		PeakUsed_ = 0;
	}

	int32_t Add_Heap(uint64_t capacity, bool is_large = false)
	{
		if (capacity == 0ull) {
			return -1;
		}
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (!Heaps_[i].Active) {
				Heaps_[i].Active = true;
				Heaps_[i].IsLarge = is_large;
				Heaps_[i].LastFence = 0;
				Heaps_[i].Alloc.Reset(capacity);
				TotalCapacity_ += capacity;
				return int32_t(i);
			}
		}
		HeapSlot slot;
		slot.Active = true;
		slot.IsLarge = is_large;
		slot.LastFence = 0;
		slot.Alloc.Reset(capacity);
		Heaps_.push_back(std::move(slot));
		TotalCapacity_ += capacity;
		return int32_t(Heaps_.size() - 1u);
	}

	bool Remove_Heap(int32_t id)
	{
		if (id < 0 || size_t(id) >= Heaps_.size()) {
			return false;
		}
		HeapSlot & slot = Heaps_[size_t(id)];
		if (!slot.Active || !slot.Alloc.Empty()) {
			return false;
		}
		TotalCapacity_ -= slot.Alloc.Capacity();
		slot.Active = false;
		slot.IsLarge = false;
		slot.LastFence = 0;
		slot.Alloc.Reset(0);
		return true;
	}

	bool Alloc(uint64_t size, uint64_t alignment, int32_t & out_heap, uint64_t & out_offset, bool use_large = false)
	{
		if (size == 0ull || !Is_Power_Of_Two(alignment)) {
			return false;
		}
		bool const is_huge = use_large || (size > NORMAL_BASE_HEAP_BYTES);
		bool const from_low = is_huge || (size >= LOW_END_ALLOC_BYTES) || (alignment >= ALIGN_MSAA);

		// Keep normal and large heap classes strictly segregated: non-tile targets never settle in
		// 512 MB tile heaps, and huge tile textures never fragment normal heaps.
		struct PassSpec
		{
			bool WantLarge;
			bool WantEmpty;
			bool FromHigh;
		};
		PassSpec const huge_passes[2] = {
			{ true, false, false },
			{ true, true,  false },
		};
		PassSpec const normal_passes[2] = {
			{ false, false, !from_low },
			{ false, true,  !from_low },
		};
		PassSpec const * const passes = is_huge ? huge_passes : normal_passes;

		for (int p = 0; p < 2; ++p) {
			bool found = false;
			int32_t best_heap = -1;
			size_t best_idx = 0;
			uint64_t best_aligned = 0;
			uint64_t best_span_size = UINT64_MAX;
			uint64_t best_pad = UINT64_MAX;

			for (size_t h = 0; h < Heaps_.size(); ++h) {
				HeapSlot const & slot = Heaps_[h];
				if (!slot.Active) {
					continue;
				}
				if (slot.IsLarge != passes[p].WantLarge || slot.Alloc.Empty() != passes[p].WantEmpty) {
					continue;
				}
				size_t idx = 0;
				uint64_t aligned = 0;
				uint64_t span_size = 0;
				uint64_t pad = 0;
				if (!slot.Alloc.Find_Best(size, alignment, passes[p].FromHigh, idx, aligned, span_size, pad)) {
					continue;
				}
				if (!found || span_size < best_span_size || (span_size == best_span_size && pad < best_pad)) {
					found = true;
					best_heap = int32_t(h);
					best_idx = idx;
					best_aligned = aligned;
					best_span_size = span_size;
					best_pad = pad;
				}
			}

			if (found) {
				if (!Heaps_[size_t(best_heap)].Alloc.Alloc_At(best_idx, best_aligned, size)) {
					return false;
				}
				TotalUsed_ += size;
				if (TotalUsed_ > PeakUsed_) {
					PeakUsed_ = TotalUsed_;
				}
				out_heap = best_heap;
				out_offset = best_aligned;
				return true;
			}
		}
		return false;
	}

	bool Free(int32_t heap_id, uint64_t offset, uint64_t size, uint64_t fence)
	{
		if (heap_id < 0 || size_t(heap_id) >= Heaps_.size()) {
			return false;
		}
		HeapSlot & slot = Heaps_[size_t(heap_id)];
		if (!slot.Active || !slot.Alloc.Free(offset, size)) {
			return false;
		}
		if (fence > slot.LastFence) {
			slot.LastFence = fence;
		}
		TotalUsed_ -= size;
		return true;
	}

	size_t Slot_Count(void) const { return Heaps_.size(); }

	bool Is_Active(int32_t id) const
	{
		return id >= 0 && size_t(id) < Heaps_.size() && Heaps_[size_t(id)].Active;
	}

	bool Is_Empty_Active(int32_t id) const
	{
		return Is_Active(id) && Heaps_[size_t(id)].Alloc.Empty();
	}

	bool Is_Large_Heap(int32_t id) const
	{
		return Is_Active(id) && Heaps_[size_t(id)].IsLarge;
	}

	uint64_t Heap_Capacity(int32_t id) const
	{
		return Is_Active(id) ? Heaps_[size_t(id)].Alloc.Capacity() : 0ull;
	}

	uint64_t Heap_Used(int32_t id) const
	{
		return Is_Active(id) ? Heaps_[size_t(id)].Alloc.Used() : 0ull;
	}

	uint64_t Heap_Last_Fence(int32_t id) const
	{
		return Is_Active(id) ? Heaps_[size_t(id)].LastFence : 0ull;
	}

	uint64_t Empty_Capacity(void) const
	{
		uint64_t bytes = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && Heaps_[i].Alloc.Empty()) {
				bytes += Heaps_[i].Alloc.Capacity();
			}
		}
		return bytes;
	}

	uint64_t Normal_Capacity(void) const
	{
		uint64_t bytes = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && !Heaps_[i].IsLarge) {
				bytes += Heaps_[i].Alloc.Capacity();
			}
		}
		return bytes;
	}

	uint64_t Normal_Used(void) const
	{
		uint64_t bytes = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && !Heaps_[i].IsLarge) {
				bytes += Heaps_[i].Alloc.Used();
			}
		}
		return bytes;
	}

	uint64_t Normal_Free(void) const
	{
		return Normal_Capacity() - Normal_Used();
	}

	// Free bytes inside partly used (non-empty) normal heaps, which are not part of Empty_Capacity.
	uint64_t Normal_Partial_Free(void) const
	{
		uint64_t bytes = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && !Heaps_[i].IsLarge && !Heaps_[i].Alloc.Empty()) {
				bytes += Heaps_[i].Alloc.Free_Bytes();
			}
		}
		return bytes;
	}

	uint64_t Normal_Largest_Free(uint64_t alignment) const
	{
		uint64_t largest = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && !Heaps_[i].IsLarge) {
				uint64_t const v = Heaps_[i].Alloc.Largest_Free(alignment);
				if (v > largest) {
					largest = v;
				}
			}
		}
		return largest;
	}

	uint64_t Large_Capacity(void) const
	{
		uint64_t bytes = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && Heaps_[i].IsLarge) {
				bytes += Heaps_[i].Alloc.Capacity();
			}
		}
		return bytes;
	}

	uint64_t Large_Used(void) const
	{
		uint64_t bytes = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active && Heaps_[i].IsLarge) {
				bytes += Heaps_[i].Alloc.Used();
			}
		}
		return bytes;
	}

	uint64_t Largest_Free_Span(uint64_t alignment) const
	{
		uint64_t largest = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active) {
				uint64_t const v = Heaps_[i].Alloc.Largest_Free(alignment);
				if (v > largest) {
					largest = v;
				}
			}
		}
		return largest;
	}

	uint32_t Active_Heap_Count(void) const
	{
		uint32_t n = 0u;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active) {
				++n;
			}
		}
		return n;
	}

	uint64_t Total_Capacity(void) const { return TotalCapacity_; }
	uint64_t Total_Used(void) const { return TotalUsed_; }
	uint64_t Total_Free(void) const { return TotalCapacity_ - TotalUsed_; }
	uint64_t Peak_Used(void) const { return PeakUsed_; }

	bool Check_Invariants(void) const
	{
		uint64_t cap = 0ull;
		uint64_t used = 0ull;
		for (size_t i = 0; i < Heaps_.size(); ++i) {
			if (Heaps_[i].Active) {
				if (!Heaps_[i].Alloc.Check_Invariants()) {
					return false;
				}
				cap += Heaps_[i].Alloc.Capacity();
				used += Heaps_[i].Alloc.Used();
			}
		}
		return cap == TotalCapacity_ && used == TotalUsed_ && TotalUsed_ <= PeakUsed_;
	}

private:
	struct HeapSlot
	{
		bool Active = false;
		bool IsLarge = false;
		uint64_t LastFence = 0;
		RangeAllocator Alloc;
	};

	std::vector<HeapSlot> Heaps_;
	uint64_t TotalCapacity_ = 0;
	uint64_t TotalUsed_ = 0;
	uint64_t PeakUsed_ = 0;
};

}	// namespace TargetHeap
