/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "targetheap.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int g_failed = 0;

void Check(bool cond, char const * msg, int line)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, msg);
		++g_failed;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

struct LiveAlloc
{
	int32_t Heap = -1;
	uint64_t Offset = 0;
	uint64_t Size = 0;
	uint64_t Align = 0;
};

uint64_t Next_Rng(uint64_t & state)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return state;
}

void Verify_No_Overlap(std::vector<LiveAlloc> const & live)
{
	for (size_t i = 0; i < live.size(); ++i) {
		CHECK(live[i].Offset % live[i].Align == 0ull);
		for (size_t j = i + 1; j < live.size(); ++j) {
			if (live[i].Heap != live[j].Heap) {
				continue;
			}
			uint64_t const a0 = live[i].Offset;
			uint64_t const a1 = a0 + live[i].Size;
			uint64_t const b0 = live[j].Offset;
			uint64_t const b1 = b0 + live[j].Size;
			CHECK(a1 <= b0 || b1 <= a0);
		}
	}
}

void Test_Basic_Coalesce_And_Best_Fit(void)
{
	TargetHeap::RangeAllocator alloc;
	uint64_t const MB = 1024ull * 1024ull;
	alloc.Reset(256 * MB);
	CHECK(alloc.Check_Invariants());
	CHECK(alloc.Empty());
	CHECK(alloc.Span_Count() == 1u);

	uint64_t a = 0, b = 0, c = 0, d = 0;
	CHECK(alloc.Alloc(64 * MB, TargetHeap::ALIGN_DEFAULT, a));
	CHECK(alloc.Alloc(32 * MB, TargetHeap::ALIGN_DEFAULT, b));
	CHECK(alloc.Alloc(16 * MB, TargetHeap::ALIGN_DEFAULT, c));
	CHECK(alloc.Alloc(64 * MB, TargetHeap::ALIGN_DEFAULT, d));
	CHECK(a == 0 && b == 64 * MB && c == 96 * MB && d == 112 * MB);
	CHECK(alloc.Used() == 176 * MB);
	CHECK(alloc.Check_Invariants());

	// Create two holes: 96 MB at 0 (coalesced from a+b) and 80 MB at 176 MB.
	CHECK(alloc.Free(a, 64 * MB));
	CHECK(alloc.Free(b, 32 * MB));
	CHECK(alloc.Span_Count() == 2u);
	CHECK(alloc.Spans()[0].Offset == 0 && alloc.Spans()[0].Size == 96 * MB);
	CHECK(alloc.Check_Invariants());

	// Best fit picks the 80 MB hole at 176 MB over the 96 MB hole at 0.
	uint64_t e = 0;
	CHECK(alloc.Alloc(16 * MB, TargetHeap::ALIGN_DEFAULT, e));
	CHECK(e == 176 * MB);

	// Double-free and out-of-range free must be rejected cleanly.
	CHECK(!alloc.Free(a, 64 * MB));
	CHECK(!alloc.Free(0, 0));
	CHECK(!alloc.Free(256 * MB, 64 * 1024));

	// Free everything: must coalesce back into a single full span.
	CHECK(alloc.Free(c, 16 * MB));
	CHECK(alloc.Free(d, 64 * MB));
	CHECK(alloc.Free(e, 16 * MB));
	CHECK(alloc.Empty());
	CHECK(alloc.Used() == 0ull);
	CHECK(alloc.Free_Bytes() == 256 * MB);
	CHECK(alloc.Span_Count() == 1u);
	CHECK(alloc.Spans()[0].Offset == 0 && alloc.Spans()[0].Size == 256 * MB);
	CHECK(alloc.Check_Invariants());
}

void Test_Bidirectional_And_Msaa_4MB_Alignment(void)
{
	TargetHeap::RangeAllocator alloc;
	uint64_t const KB = 1024ull;
	uint64_t const MB = 1024ull * 1024ull;
	alloc.Reset(256 * MB);

	// Small allocations pack from the high end; MSAA 4 MB allocations pack from the low end.
	uint64_t s0 = 0, s1 = 0, m0 = 0, m1 = 0;
	CHECK(alloc.Alloc(64 * KB, TargetHeap::ALIGN_DEFAULT, true, s0));
	CHECK(s0 == 256 * MB - 64 * KB);
	CHECK(alloc.Alloc(128 * KB, TargetHeap::ALIGN_DEFAULT, true, s1));
	CHECK(s1 == 256 * MB - 192 * KB);
	CHECK(alloc.Alloc(32 * MB, TargetHeap::ALIGN_MSAA, false, m0));
	CHECK(m0 == 0);
	CHECK(alloc.Alloc(16 * MB, TargetHeap::ALIGN_MSAA, false, m1));
	CHECK(m1 == 32 * MB);
	CHECK(alloc.Span_Count() == 1u);	// One contiguous free middle span!
	CHECK(alloc.Spans()[0].Offset == 48 * MB);
	CHECK(alloc.Check_Invariants());

	// High-end 4 MB aligned allocation inside a span ending at 256 MB - 192 KB must align down to 248 MB.
	uint64_t m2 = 0;
	CHECK(alloc.Alloc(4 * MB, TargetHeap::ALIGN_MSAA, true, m2));
	CHECK(m2 % TargetHeap::ALIGN_MSAA == 0ull);
	CHECK(m2 == 248 * MB);
	CHECK(alloc.Check_Invariants());

	CHECK(alloc.Free(s0, 64 * KB));
	CHECK(alloc.Free(m1, 16 * MB));
	CHECK(alloc.Free(m2, 4 * MB));
	CHECK(alloc.Free(s1, 128 * KB));
	CHECK(alloc.Free(m0, 32 * MB));
	CHECK(alloc.Empty());
	CHECK(alloc.Span_Count() == 1u);
	CHECK(alloc.Spans()[0].Offset == 0 && alloc.Spans()[0].Size == 256 * MB);
	CHECK(alloc.Check_Invariants());
}

void Test_Multi_Heap_Prefers_Non_Empty_And_Reclaims(void)
{
	TargetHeap::Pool pool;
	uint64_t const MB = 1024ull * 1024ull;
	int32_t const h0 = pool.Add_Heap(TargetHeap::DEFAULT_HEAP_BYTES);
	int32_t const h1 = pool.Add_Heap(TargetHeap::DEFAULT_HEAP_BYTES);
	CHECK(h0 == 0 && h1 == 1);
	CHECK(pool.Empty_Capacity() == 512 * MB);

	int32_t heap = -1;
	uint64_t off0 = 0, off1 = 0;
	CHECK(pool.Alloc(100 * MB, TargetHeap::ALIGN_DEFAULT, heap, off0));
	CHECK(heap == h0);
	CHECK(pool.Empty_Capacity() == 256 * MB);	// h1 stays completely empty!

	// Second allocation must also go into non-empty h0 rather than dirtying empty h1.
	CHECK(pool.Alloc(16 * MB, TargetHeap::ALIGN_DEFAULT, heap, off1));
	CHECK(heap == h0);
	CHECK(off1 == 256 * MB - 16 * MB);			// Small (< 24 MB) packs from the high end!
	CHECK(pool.Empty_Capacity() == 256 * MB);
	CHECK(pool.Is_Empty_Active(h1));

	// Remove empty h1, verify non-empty h0 cannot be removed.
	CHECK(!pool.Remove_Heap(h0));
	CHECK(pool.Remove_Heap(h1));
	CHECK(pool.Active_Heap_Count() == 1u);
	CHECK(pool.Total_Capacity() == 256 * MB);
	CHECK(pool.Check_Invariants());

	CHECK(pool.Free(h0, off0, 100 * MB, 10));
	CHECK(pool.Free(h0, off1, 16 * MB, 15));
	CHECK(pool.Heap_Last_Fence(h0) == 15);
	CHECK(pool.Peak_Used() == 116 * MB);
	CHECK(pool.Empty_Capacity() == 256 * MB);
	CHECK(pool.Remove_Heap(h0));
	CHECK(pool.Total_Capacity() == 0ull);
	CHECK(pool.Total_Used() == 0ull);
	CHECK(pool.Check_Invariants());
}

void Test_Tokyo_Tile_Cycling_Zero_Extra_Heaps(void)
{
	// Models Tokyo 4K: 5 x 256 MB normal heaps + 2 x 512 MB large heaps = 2,304 MB total.
	// Cycling 6144 2x (936 MB) <-> 8192 1x (640 MB) alongside ~1 GB of normal screen/world/light targets
	// must never fragment or require a third large heap.
	TargetHeap::Pool pool;
	uint64_t const MB = 1024ull * 1024ull;
	for (int i = 0; i < 5; ++i) {
		CHECK(pool.Add_Heap(TargetHeap::DEFAULT_HEAP_BYTES) >= 0);
	}
	int32_t const l0 = pool.Add_Heap(TargetHeap::LARGE_HEAP_BYTES, true);
	int32_t const l1 = pool.Add_Heap(TargetHeap::LARGE_HEAP_BYTES, true);
	CHECK(pool.Is_Large_Heap(l0) && pool.Is_Large_Heap(l1));
	CHECK(pool.Normal_Capacity() == 1280 * MB);
	CHECK(pool.Large_Capacity() == 1024 * MB);

	// Fill normal heaps with ~1,000 MB of screen/world/light/post/sprite targets including 100 MB _EnergyFb.
	std::vector<LiveAlloc> normal;
	static uint64_t const kNormal[] = {
		100 * MB, 50 * MB, 50 * MB, 48 * MB, 48 * MB, 48 * MB, 48 * MB,
		32 * MB, 32 * MB, 32 * MB, 32 * MB, 27 * MB, 27 * MB, 27 * MB,
		27 * MB, 27 * MB, 27 * MB, 27 * MB, 27 * MB, 27 * MB, 27 * MB,
		18 * MB, 18 * MB, 18 * MB, 18 * MB, 16 * MB, 12 * MB, 8 * MB,
		8 * MB, 8 * MB, 4 * MB, 4 * MB, 4 * MB, 2 * MB, 2 * MB
	};
	for (uint64_t sz : kNormal) {
		int32_t h = -1;
		uint64_t off = 0;
		CHECK(pool.Alloc(sz, TargetHeap::ALIGN_DEFAULT, h, off));
		CHECK(!pool.Is_Large_Heap(h));	// Must not pollute the 512 MB tile heaps.
		normal.push_back({ h, off, sz, TargetHeap::ALIGN_DEFAULT });
	}
	CHECK(pool.Large_Used() == 0ull);

	uint64_t fence = 1;
	for (int cycle = 0; cycle < 50; ++cycle) {
		// 6144 2x: RGBA8 2x (288), RGBA8 resolve (144), R16F 2x (144), R16F resolve (72), D32F 2x (288) = 936 MB.
		LiveAlloc t6[5];
		struct Spec { uint64_t Size; uint64_t Align; bool IsResolve; };
		Spec const s6[5] = {
			{ 288 * MB, TargetHeap::ALIGN_MSAA,    false },
			{ 144 * MB, TargetHeap::ALIGN_DEFAULT, true  },
			{ 144 * MB, TargetHeap::ALIGN_MSAA,    false },
			{  72 * MB, TargetHeap::ALIGN_DEFAULT, true  },
			{ 288 * MB, TargetHeap::ALIGN_MSAA,    false },
		};
		for (int i = 0; i < 5; ++i) {
			bool const use_large = TargetHeap::Use_Large_Heap(s6[i].Size, 6144, 6144, s6[i].IsResolve);
			CHECK(use_large);
			CHECK(pool.Alloc(s6[i].Size, s6[i].Align, t6[i].Heap, t6[i].Offset, use_large));
			CHECK(pool.Is_Large_Heap(t6[i].Heap));
			t6[i].Size = s6[i].Size;
			t6[i].Align = s6[i].Align;
		}
		CHECK(pool.Large_Used() == 936 * MB);
		CHECK(pool.Check_Invariants());

		// Pre-free 6144 2x before allocating 8192 1x (256, 128, 256 = 640 MB).
		for (int i = 0; i < 5; ++i) {
			CHECK(pool.Free(t6[i].Heap, t6[i].Offset, t6[i].Size, fence++));
		}
		CHECK(pool.Large_Used() == 0ull);

		LiveAlloc t8[3];
		uint64_t const s8[3] = { 256 * MB, 128 * MB, 256 * MB };
		for (int i = 0; i < 3; ++i) {
			bool const use_large = TargetHeap::Use_Large_Heap(s8[i], 8192, 8192, false);
			CHECK(use_large);
			CHECK(pool.Alloc(s8[i], TargetHeap::ALIGN_DEFAULT, t8[i].Heap, t8[i].Offset, use_large));
			CHECK(pool.Is_Large_Heap(t8[i].Heap));
			t8[i].Size = s8[i];
			t8[i].Align = TargetHeap::ALIGN_DEFAULT;
		}
		CHECK(pool.Large_Used() == 640 * MB);
		CHECK(pool.Check_Invariants());

		for (int i = 0; i < 3; ++i) {
			CHECK(pool.Free(t8[i].Heap, t8[i].Offset, t8[i].Size, fence++));
		}
	}

	for (LiveAlloc const & a : normal) {
		CHECK(pool.Free(a.Heap, a.Offset, a.Size, fence++));
	}
	CHECK(pool.Total_Used() == 0ull);
	CHECK(pool.Empty_Capacity() == pool.Total_Capacity());
	CHECK(pool.Check_Invariants());
}

void Test_Random_Sequences_No_Overlap_No_Leak(void)
{
	TargetHeap::Pool pool;
	uint64_t const KB = 1024ull;
	uint64_t const MB = 1024ull * 1024ull;
	uint64_t rng = 0x5EED1234ABCD9876ull;

	static uint64_t const kSizes[] = {
		64 * KB, 256 * KB, 1 * MB, 4 * MB, 14 * MB, 27 * MB, 32 * MB, 48 * MB,
		50 * MB, 72 * MB, 100 * MB, 128 * MB, 144 * MB, 256 * MB, 288 * MB
	};

	std::vector<LiveAlloc> live;
	uint64_t expected_used = 0;
	uint64_t fence = 1;

	for (int step = 0; step < 5000; ++step) {
		bool const do_alloc = live.empty() || ((Next_Rng(rng) % 100) < 55 && live.size() < 48);
		if (do_alloc) {
			uint64_t const size = kSizes[Next_Rng(rng) % (sizeof(kSizes) / sizeof(kSizes[0]))];
			bool const msaa = (size >= 32 * MB) && ((Next_Rng(rng) & 3ull) == 0ull);
			uint64_t const align = msaa ? TargetHeap::ALIGN_MSAA : TargetHeap::ALIGN_DEFAULT;
			bool const use_large = (size > TargetHeap::DEFAULT_HEAP_BYTES);
			int32_t heap = -1;
			uint64_t off = 0;
			if (!pool.Alloc(size, align, heap, off, use_large)) {
				uint64_t const chunk = TargetHeap::Heap_Bytes_For(size, use_large);
				int32_t const added = pool.Add_Heap(chunk, use_large);
				CHECK(added >= 0);
				CHECK(pool.Alloc(size, align, heap, off, use_large));
			}
			live.push_back({ heap, off, size, align });
			expected_used += size;
		} else {
			size_t const pick = size_t(Next_Rng(rng) % live.size());
			LiveAlloc const a = live[pick];
			live[pick] = live.back();
			live.pop_back();
			CHECK(pool.Free(a.Heap, a.Offset, a.Size, fence++));
			expected_used -= a.Size;

			if ((Next_Rng(rng) % 32) == 0) {
				for (int32_t h = 0; h < int32_t(pool.Slot_Count()); ++h) {
					if (pool.Is_Empty_Active(h)) {
						CHECK(pool.Remove_Heap(h));
					}
				}
			}
		}

		CHECK(pool.Total_Used() == expected_used);
		if ((step % 50) == 0) {
			CHECK(pool.Check_Invariants());
			Verify_No_Overlap(live);
		}
	}

	for (LiveAlloc const & a : live) {
		CHECK(pool.Free(a.Heap, a.Offset, a.Size, fence++));
		expected_used -= a.Size;
	}
	live.clear();

	CHECK(expected_used == 0ull);
	CHECK(pool.Total_Used() == 0ull);
	CHECK(pool.Empty_Capacity() == pool.Total_Capacity());
	CHECK(pool.Check_Invariants());

	for (int32_t h = 0; h < int32_t(pool.Slot_Count()); ++h) {
		if (pool.Is_Active(h)) {
			CHECK(pool.Is_Empty_Active(h));
			CHECK(pool.Largest_Free_Span(TargetHeap::ALIGN_MSAA) >= TargetHeap::NORMAL_GROW_HEAP_BYTES);
			CHECK(pool.Remove_Heap(h));
		}
	}
	CHECK(pool.Active_Heap_Count() == 0u);
	CHECK(pool.Total_Capacity() == 0ull);
	CHECK(pool.Check_Invariants());
}

void Test_Tile_Three_Quarters_And_Sizing(void)
{
	CHECK(TargetHeap::Align_Up(0, 65536) == 0);
	CHECK(TargetHeap::Align_Up(1, 65536) == 65536);
	CHECK(TargetHeap::Align_Up(65536, 65536) == 65536);
	CHECK(TargetHeap::Align_Up(UINT64_MAX, 65536) == UINT64_MAX);
	CHECK(TargetHeap::Align_Down(65535, 65536) == 0);
	CHECK(TargetHeap::Align_Down(65536, 65536) == 65536);
	CHECK(TargetHeap::Align_Down(100000, 65536) == 65536);
	CHECK(TargetHeap::Heap_Bytes_For(100ull << 20, false) == TargetHeap::NORMAL_GROW_HEAP_BYTES);
	CHECK(TargetHeap::Heap_Bytes_For(128ull << 20, false) == TargetHeap::NORMAL_GROW_HEAP_BYTES);
	CHECK(TargetHeap::Heap_Bytes_For(135ull << 20, false) == TargetHeap::DEFAULT_HEAP_BYTES);
	CHECK(TargetHeap::Heap_Bytes_For(300ull << 20, false) == TargetHeap::NORMAL_BASE_HEAP_BYTES);
	CHECK(TargetHeap::Normal_Startup_Heap_Bytes(32ull << 20) == TargetHeap::NORMAL_BASE_HEAP_BYTES);
	CHECK(TargetHeap::Normal_Startup_Heap_Bytes(14ull << 20) == TargetHeap::DEFAULT_HEAP_BYTES);
	CHECK(TargetHeap::Normal_Reserve_Chunk_Bytes(1152ull << 20) == TargetHeap::NORMAL_BASE_HEAP_BYTES);
	CHECK(TargetHeap::Normal_Reserve_Chunk_Bytes(640ull << 20) == (320ull << 20));
	CHECK(TargetHeap::Normal_Reserve_Chunk_Bytes(448ull << 20) == (448ull << 20));
	CHECK(TargetHeap::Normal_Reserve_Chunk_Bytes(256ull << 20) == TargetHeap::DEFAULT_HEAP_BYTES);
	CHECK(TargetHeap::Normal_Reserve_Chunk_Bytes(128ull << 20) == TargetHeap::NORMAL_GROW_HEAP_BYTES);
	CHECK(TargetHeap::Heap_Bytes_For(128ull << 20, true) == TargetHeap::LARGE_HEAP_BYTES);
	CHECK(TargetHeap::Heap_Bytes_For(288ull << 20, true) == TargetHeap::LARGE_HEAP_BYTES);
	CHECK(TargetHeap::Heap_Bytes_For(600ull << 20, true) == (600ull << 20));
	CHECK(TargetHeap::Heap_Bytes_For((512ull << 20) + 1, true) == (516ull << 20));

	CHECK(!TargetHeap::Tile_Three_Quarters_Full(0, 100, 800, 1000));
	CHECK(!TargetHeap::Tile_Three_Quarters_Full(500, 0, 0, 1000));
	CHECK(TargetHeap::Tile_Three_Quarters_Full(750, 0, 0, 1000));
	CHECK(TargetHeap::Tile_Three_Quarters_Full(650, 500, 200, 1000));
	CHECK(!TargetHeap::Tile_Three_Quarters_Full(650, 450, 200, 1000));
}

// Fault 1: At 1x with a city in view, repeated async requests (even when satisfied) keep both
// normal and large heaps from being dropped and remade every 300 frames.
void Test_Fault1_Idle_Drop_Respects_Active_Async_Reserves(void)
{
	uint64_t const MB = 1024ull * 1024ull;
	// Large class at 1x: 1024 MB requested every frame for 700 frames, zoom peak is 0.
	uint64_t const large_cap = 1024 * MB;
	uint32_t last_req_frame = 0;
	for (uint32_t f = 1; f <= 750; ++f) {
		last_req_frame = f;
		uint64_t const floor = TargetHeap::Effective_Keep_Floor(0, 0, 1024 * MB, f, last_req_frame);
		CHECK(floor == 1024 * MB);
		CHECK(!TargetHeap::Can_Idle_Drop_Heap(f, large_cap, 512 * MB, floor));
	}
	// Once the city leaves view and requests stop, the hold expires after IDLE_DROP_FRAMES.
	uint64_t const still_held = TargetHeap::Effective_Keep_Floor(0, 0, 1024 * MB, 750 + 299, last_req_frame);
	CHECK(!TargetHeap::Can_Idle_Drop_Heap(750 + 299, large_cap, 512 * MB, still_held));
	uint64_t const expired = TargetHeap::Effective_Keep_Floor(0, 0, 1024 * MB, 750 + 300, last_req_frame);
	CHECK(expired == 0ull);
	CHECK(TargetHeap::Can_Idle_Drop_Heap(750 + 300, large_cap, 512 * MB, expired));

	// Partial request (512 MB out of 1024 MB) drops only the excess 512 MB heap.
	uint64_t const half_floor = TargetHeap::Effective_Keep_Floor(0, 0, 512 * MB, 500, 500);
	CHECK(TargetHeap::Can_Idle_Drop_Heap(400, 1024 * MB, 512 * MB, half_floor));
	CHECK(!TargetHeap::Can_Idle_Drop_Heap(400, 512 * MB, 512 * MB, half_floor));

	// Normal class: async request above s_syncReserveBytes (1024 MB -> 1408 MB) must not churn either.
	uint64_t const norm_floor = TargetHeap::Effective_Keep_Floor(1024 * MB, 0, 1408 * MB, 600, 600);
	CHECK(norm_floor == 1408 * MB);
	CHECK(!TargetHeap::Can_Idle_Drop_Heap(600, 1408 * MB, 128 * MB, norm_floor));
}

// Fault 2 & Fault 5: Per-class ready slots prevent a parked normal heap from blocking 512 MB tile
// heaps, and failed CreateHeap triggers back-off for ASYNC_BACKOFF_FRAMES.
void Test_Fault2_And_Fault5_Async_Slots_And_Backoff(void)
{
	uint64_t const MB = 1024ull * 1024ull;
	uint64_t const budget = 16384 * MB;
	uint64_t const usage = 4096 * MB;

	CHECK(TargetHeap::Class_Index(false) == 0u);
	CHECK(TargetHeap::Class_Index(true) == 1u);

	// Normal slot occupied does NOT block starting a large 512 MB heap.
	bool slot_occupied[2] = { true, false };
	CHECK(!TargetHeap::Can_Start_Async_Heap(false, slot_occupied[TargetHeap::Class_Index(false)], 0, usage, 128 * MB, budget));
	CHECK(TargetHeap::Can_Start_Async_Heap(false, slot_occupied[TargetHeap::Class_Index(true)], 0, usage, 512 * MB, budget));

	// Active worker blocks any second concurrent start.
	CHECK(!TargetHeap::Can_Start_Async_Heap(true, false, 0, usage, 512 * MB, budget));

	// Failure back-off blocks retries even with huge free budget until countdown reaches 0.
	CHECK(!TargetHeap::Can_Start_Async_Heap(false, false, TargetHeap::ASYNC_BACKOFF_FRAMES, usage, 512 * MB, budget));
	CHECK(!TargetHeap::Can_Start_Async_Heap(false, false, 1u, usage, 128 * MB, budget));
	CHECK(TargetHeap::Can_Start_Async_Heap(false, false, 0u, usage, 512 * MB, budget));

	// Tight budget refuses background start cleanly.
	CHECK(!TargetHeap::Can_Start_Async_Heap(false, false, 0u, budget - 512 * MB, 512 * MB, budget));
}

// Fault 3 & Fault 4: Zoom peak floor tracks live used bytes rounded up to whole heaps (not capacity),
// and over-budget rebuild respects the 1/8 budget reserve margin so it cannot oscillate.
void Test_Fault3_And_Fault4_Used_Floor_And_Reserve_Margin(void)
{
	uint64_t const MB = 1024ull * 1024ull;
	// 1,680 MB live used rounds to 1,792 MB (14 x 128 MB); a transient extra heap at 2,048 MB stays droppable.
	uint64_t const nf = TargetHeap::Zoom_Peak_Floor(1680 * MB, TargetHeap::NORMAL_GROW_HEAP_BYTES);
	CHECK(nf == 1792 * MB);
	CHECK(TargetHeap::Can_Idle_Drop_Heap(300, 2048 * MB, 256 * MB, nf));
	CHECK(!TargetHeap::Can_Idle_Drop_Heap(300, 1792 * MB, 256 * MB, nf));

	// 936 MB large used rounds to 1,024 MB (2 x 512 MB); a third 512 MB heap stays droppable.
	uint64_t const lf = TargetHeap::Zoom_Peak_Floor(936 * MB, TargetHeap::LARGE_HEAP_BYTES);
	CHECK(lf == 1024 * MB);
	CHECK(TargetHeap::Can_Idle_Drop_Heap(300, 1536 * MB, 512 * MB, lf));
	CHECK(!TargetHeap::Can_Idle_Drop_Heap(300, 1024 * MB, 512 * MB, lf));
	CHECK(TargetHeap::Zoom_Peak_Floor(0, TargetHeap::LARGE_HEAP_BYTES) == 0ull);

	// Fault 4 over-budget rebuild margin on an 8 GB card: margin = max(512 MB, 1024 MB) = 1024 MB.
	uint64_t const budget_8g = 8192 * MB;
	CHECK(TargetHeap::Reserve_Budget_Available(7500 * MB, budget_8g) == 0ull);
	CHECK(TargetHeap::Reserve_Budget_Available(7168 * MB, budget_8g) == 0ull);
	CHECK(TargetHeap::Reserve_Budget_Available(6912 * MB, budget_8g) == 256 * MB);
}

// Fault 7: Over-budget trim releases only excess + margin minus retired bytes, longest-empty first.
void Test_Fault7_Over_Budget_Partial_Drop(void)
{
	uint64_t const MB = 1024ull * 1024ull;
	uint64_t const budget = 8192 * MB;

	// Under or at budget: drop nothing.
	CHECK(TargetHeap::Over_Budget_Drop_Bytes(budget, 0, budget, 0) == 0ull);
	CHECK(TargetHeap::Over_Budget_Drop_Bytes(budget - 100 * MB, 50 * MB, budget, 0) == 0ull);

	// 1 byte over budget: ask only for 1 B + 64 MB margin, NOT all empty heaps.
	uint64_t const need1 = TargetHeap::Over_Budget_Drop_Bytes(budget + 1, 0, budget, 0);
	CHECK(need1 == (64 * MB) + 1);

	// Next 2-3 frames while one 256 MB heap is already retired on the GPU: drop 0 more bytes!
	CHECK(TargetHeap::Over_Budget_Drop_Bytes(budget + 1, 0, budget, 256 * MB) == 0ull);
	CHECK(TargetHeap::Over_Budget_Drop_Bytes(budget + 100 * MB, 0, budget, 256 * MB) == 0ull);

	// Projected allocation over budget (targetAllocPlaced path): excess = 128 MB, + 64 MB margin - 0 = 192 MB.
	CHECK(TargetHeap::Over_Budget_Drop_Bytes(budget, 128 * MB, budget, 0) == 192 * MB);

	// Victim selection: longest empty first, tie-breaking by oldest fence.
	TargetHeap::EmptyHeapCandidate const cands[3] = {
		{ 2, 256 * MB, 40, 100 },
		{ 5, 256 * MB, 90, 200 },
		{ 7, 128 * MB, 90,  80 },
	};
	CHECK(TargetHeap::Pick_Longest_Empty_Heap(cands, 3) == 7);
}

// Fault 8: Tier 1 grown tile side computed before _TileSpare prevents 900-frame destroy/recreate cycle.
void Test_Fault8_Tier1_Tile_No_900_Frame_Cycle(void)
{
	static int const kSides[6] = { 1024, 2048, 3072, 4096, 6144, 8192 };
	// 4096 at 75% full grows to 6144; on subsequent frames where 4096 fits at >=75% full,
	// Tier1_Grown_Tile_Side returns 6144 before the _TileSpare check so 2*6144^2 > 6144^2 keeps _TileSpare == 0.
	int tile_side = 4096;
	int tile_spare = 0;
	for (int f = 0; f < 1000; ++f) {
		int side = 4096;
		side = TargetHeap::Tier1_Grown_Tile_Side(side, 0, 6144, true, kSides, 6, 6144);
		CHECK(side == 6144);
		if (2 * side * side > tile_side * tile_side) {
			tile_spare = 0;
		} else {
			++tile_spare;
		}
		if (side > tile_side) {
			tile_side = side;
		}
	}
	CHECK(tile_side == 6144);
	CHECK(tile_spare == 0);

	// Same check for 2048 -> 3072.
	int const grown_2k = TargetHeap::Tier1_Grown_Tile_Side(2048, 0, 6144, true, kSides, 6, 6144);
	CHECK(grown_2k == 3072);
	CHECK(2 * grown_2k * grown_2k > 3072 * 3072);

	// Below 75% full: side stays 4096 and _TileSpare counts up cleanly so shrinking still works.
	CHECK(TargetHeap::Tier1_Grown_Tile_Side(4096, 0, 6144, false, kSides, 6, 6144) == 4096);
}

// Fault 9 & Section 3: Only 6144+ square tiles enter 512 MB large heaps; >4K light targets and
// Temperate's 4096x4096 2x tile set stay in normal heaps with strict class segregation.
void Test_Fault9_And_Section3_Class_And_Packing(void)
{
	uint64_t const MB = 1024ull * 1024ull;

	// 5120x2160 zoom 1.5 light energy target: 6272x2816 RGBA16F = 134.8 MB -> NOT large!
	uint64_t const ultrawide_light = 135 * MB;
	CHECK(!TargetHeap::Use_Large_Heap(ultrawide_light, 6272, 2816, false));
	CHECK(TargetHeap::Heap_Bytes_For(ultrawide_light, false) == TargetHeap::DEFAULT_HEAP_BYTES);

	// Temperate 4096x4096 2x tile set (128, 64, 64, 32, 128 MB = 416 MB): all normal, 0 large heaps!
	CHECK(!TargetHeap::Use_Large_Heap(128 * MB, 4096, 4096, false));
	CHECK(!TargetHeap::Use_Large_Heap(64 * MB, 4096, 4096, false));
	CHECK(!TargetHeap::Use_Large_Heap(32 * MB, 4096, 4096, false));
	CHECK(TargetHeap::Heap_Bytes_For(128 * MB, false) == TargetHeap::NORMAL_GROW_HEAP_BYTES);

	// 6144x6144 2x and 8192x8192 1x tiles ARE large.
	CHECK(TargetHeap::Use_Large_Heap(288 * MB, 6144, 6144, false));
	CHECK(TargetHeap::Use_Large_Heap(144 * MB, 6144, 6144, false));
	CHECK(TargetHeap::Use_Large_Heap(72 * MB, 6144, 6144, true));
	CHECK(TargetHeap::Use_Large_Heap(256 * MB, 8192, 8192, false));
	CHECK(TargetHeap::Use_Large_Heap(128 * MB, 8192, 8192, false));

	// Strict segregation: a 576 MB normal base heap stays normal (not large), and a full normal
	// pool never spills into a free 512 MB large heap!
	TargetHeap::Pool pool;
	int32_t const norm_base = pool.Add_Heap(TargetHeap::NORMAL_BASE_HEAP_BYTES, false);
	int32_t const large_id = pool.Add_Heap(TargetHeap::LARGE_HEAP_BYTES, true);
	CHECK(!pool.Is_Large_Heap(norm_base));
	CHECK(pool.Is_Large_Heap(large_id));
	CHECK(pool.Normal_Capacity() == TargetHeap::NORMAL_BASE_HEAP_BYTES);
	CHECK(pool.Large_Capacity() == TargetHeap::LARGE_HEAP_BYTES);
	int32_t h = -1;
	uint64_t off = 0;
	CHECK(pool.Alloc(480 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	CHECK(!pool.Is_Large_Heap(h));
	// 135 MB ultrawide light does not fit in the remaining 96 MB of norm_base: must fail rather than pollute large_id!
	CHECK(!pool.Alloc(ultrawide_light, TargetHeap::ALIGN_DEFAULT, h, off, false));
	CHECK(pool.Large_Used() == 0ull);
	CHECK(pool.Is_Empty_Active(large_id));

	// 4K Tokyo normal peak (~1,029 MB with HDR pre-flash) fits inside 2 x 576 MB (1,152 MB) with 24 MB low-end split and zero extra heaps.
	TargetHeap::Pool tky;
	for (int i = 0; i < 2; ++i) {
		CHECK(tky.Add_Heap(TargetHeap::NORMAL_BASE_HEAP_BYTES, false) >= 0);
	}
	for (int i = 0; i < 7; ++i) {
		CHECK(tky.Alloc(32 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	}
	for (int i = 0; i < 3; ++i) {
		CHECK(tky.Alloc(18 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	}
	CHECK(tky.Alloc(16 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	CHECK(tky.Alloc(28 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	CHECK(tky.Alloc(12 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	// 10 x 49 MB zoom/world/mirror/air/fxpost/preflash + 99 MB energy + 2 x 50 MB dense/basecopy = 689 MB zoom peak.
	CHECK(tky.Alloc(99 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	CHECK(tky.Alloc(50 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	CHECK(tky.Alloc(50 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	for (int i = 0; i < 10; ++i) {
		CHECK(tky.Alloc(49 * MB, TargetHeap::ALIGN_DEFAULT, h, off, false));
	}
	CHECK(tky.Total_Used() == 1023 * MB);
	CHECK(tky.Normal_Capacity() == 1152 * MB);
	CHECK(tky.Normal_Largest_Free(TargetHeap::ALIGN_DEFAULT) >= 64 * MB);
	CHECK(tky.Check_Invariants());
}

// Fault 10: Dense zoomed scene room check includes free bytes inside partly used normal heaps,
// and Normal_Partial_Free excludes empty normal heaps and large heaps (no double-counting).
void Test_Fault10_Dense_Scene_Partial_Heap_Free(void)
{
	uint64_t const MB = 1024ull * 1024ull;
	TargetHeap::Pool pool;
	int32_t const n0 = pool.Add_Heap(TargetHeap::DEFAULT_HEAP_BYTES);
	int32_t const n1 = pool.Add_Heap(TargetHeap::DEFAULT_HEAP_BYTES);
	int32_t const l0 = pool.Add_Heap(TargetHeap::LARGE_HEAP_BYTES, true);
	CHECK(n0 >= 0 && n1 >= 0 && l0 >= 0);
	// All heaps empty: Normal_Partial_Free must be 0 (empty heaps are already in Empty_Capacity).
	CHECK(pool.Normal_Partial_Free() == 0ull);

	int32_t h = -1;
	uint64_t off_keep = 0, off_dense = 0, off_large = 0;
	CHECK(pool.Alloc(56 * MB, TargetHeap::ALIGN_DEFAULT, h, off_keep, false));
	CHECK(pool.Alloc(50 * MB, TargetHeap::ALIGN_DEFAULT, h, off_dense, false));
	CHECK(pool.Alloc(288 * MB, TargetHeap::ALIGN_MSAA, h, off_large, true));
	// n0 has 106 MB used -> 150 MB partial free; n1 is empty (excluded); l0 is large (excluded).
	CHECK(pool.Normal_Partial_Free() == 150 * MB);

	// Destroy dense scene (50 MB) at 1x -> n0 now has 200 MB partial free.
	CHECK(pool.Free(n0, off_dense, 50 * MB, 1));
	CHECK(pool.Normal_Partial_Free() == 200 * MB);

	// 8 GB card with 500 MB free outside heaps, needing 297 MB + 256 MB margin = 553 MB:
	int64_t const max_mem = 8192ll * int64_t(MB);
	int64_t const used_mem = max_mem - 500ll * int64_t(MB);
	int64_t const need = 297ll * int64_t(MB);
	CHECK(!TargetHeap::Has_Dense_Scene_Room(max_mem, used_mem, 0, need));
	CHECK(TargetHeap::Has_Dense_Scene_Room(max_mem, used_mem, int64_t(pool.Normal_Partial_Free()), need));
}

}	// namespace

int main(void)
{
	Test_Basic_Coalesce_And_Best_Fit();
	Test_Bidirectional_And_Msaa_4MB_Alignment();
	Test_Multi_Heap_Prefers_Non_Empty_And_Reclaims();
	Test_Tokyo_Tile_Cycling_Zero_Extra_Heaps();
	Test_Random_Sequences_No_Overlap_No_Leak();
	Test_Tile_Three_Quarters_And_Sizing();
	Test_Fault1_Idle_Drop_Respects_Active_Async_Reserves();
	Test_Fault2_And_Fault5_Async_Slots_And_Backoff();
	Test_Fault3_And_Fault4_Used_Floor_And_Reserve_Margin();
	Test_Fault7_Over_Budget_Partial_Drop();
	Test_Fault8_Tier1_Tile_No_900_Frame_Cycle();
	Test_Fault9_And_Section3_Class_And_Packing();
	Test_Fault10_Dense_Scene_Partial_Heap_Free();
	if (g_failed == 0) {
		std::printf("targetheap: all tests passed\n");
		return 0;
	}
	std::fprintf(stderr, "targetheap: %d failure(s)\n", g_failed);
	return 1;
}
