/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bgfxhooks.h"
#include "d3d12tiled.h"
#include "memstats.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <set>
#include <sstream>
#include <string>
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

uint64_t Next_Rng(uint64_t & state)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return state;
}

struct MockTexHandle
{
	uint16_t idx = 0xFFFFu;
};

void Test_TilePool_Alloc_Free_Demote_And_Zero_Fragmentation(void)
{
	D3D12Tiled::TilePool pool;
	CHECK(pool.Check_Invariants());
	CHECK(pool.Mapped_Bytes() == 0ull);
	CHECK(pool.Reserved_Bytes() == 0ull);

	int32_t const h0 = pool.Add_Heap(D3D12Tiled::DEFAULT_HEAP_TILES);
	int32_t const h1 = pool.Add_Heap(D3D12Tiled::DEFAULT_HEAP_TILES);
	CHECK(h0 == 0 && h1 == 1);
	CHECK(pool.Active_Heap_Count() == 2u);
	CHECK(pool.Reserved_Bytes() == 2ull * D3D12Tiled::DEFAULT_HEAP_BYTES);
	CHECK(pool.Check_Invariants());

	// Simulate 4 textures of 2048x2048 BC7: 2-tile tail (128 KB) + 84 higher tiles (512/1024/2048).
	struct SimTex
	{
		std::vector<D3D12Tiled::TileRef> Tail;
		std::vector<D3D12Tiled::TileRef> High;
	};
	SimTex tex[4];
	for (int i = 0; i < 4; ++i) {
		CHECK(pool.Alloc_Tiles(2u, tex[i].Tail));
		CHECK(pool.Alloc_Tiles(84u, tex[i].High));
		CHECK(pool.Check_Invariants());
	}
	CHECK(pool.Mapped_Tiles() == 4u * 86u);
	CHECK(pool.Mapped_Bytes() == 4ull * 86ull * D3D12Tiled::TILE_BYTES);

	// Demote textures 0 and 2 (reclaim 2 * 84 = 168 tiles) with fence 10; tails remain resident!
	pool.Retire_Tiles(tex[0].High.data(), tex[0].High.size(), 10u, false);
	tex[0].High.clear();
	pool.Retire_Tiles(tex[2].High.data(), tex[2].High.size(), 10u, false);
	tex[2].High.clear();
	CHECK(pool.Mapped_Tiles() == 4u * 2u + 2u * 84u);
	CHECK(pool.Retired_Tiles() == 168u);
	CHECK(pool.Check_Invariants());

	// Before fence 10 completes, retired tiles must NOT be returned to the free stack.
	CHECK(pool.Drain_Retired(9u, false) == 0u);
	CHECK(pool.Retired_Tiles() == 168u);
	CHECK(!pool.Is_Empty_Retirable(h0));
	CHECK(!pool.Is_Empty_Retirable(h1));

	// Once fence 10 completes, all 168 tiles return to the free stack.
	CHECK(pool.Drain_Retired(10u, false) == 168u);
	CHECK(pool.Retired_Tiles() == 0u);
	CHECK(pool.Free_Tiles() == 512u - (4u * 2u + 2u * 84u));
	CHECK(pool.Check_Invariants());

	// Zero external fragmentation: allocate a brand-new 256-tile (16 MB) mip across scattered holes spanning h0 & h1!
	std::vector<D3D12Tiled::TileRef> huge;
	CHECK(pool.Alloc_Tiles(256u, huge));
	CHECK(huge.size() == 256u);
	CHECK(pool.Check_Invariants());

	// Verify Compact_Tile_Runs preserves exact logical coverage and merges contiguous runs.
	std::vector<D3D12Tiled::TileRangeRun> runs;
	D3D12Tiled::Compact_Tile_Runs(huge.data(), huge.size(), runs);
	uint32_t covered = 0u;
	for (D3D12Tiled::TileRangeRun const & r : runs) {
		CHECK(r.LogicalStartTile == covered);
		CHECK(r.TileCount > 0u);
		for (uint32_t k = 0u; k < r.TileCount; ++k) {
			CHECK(huge[r.LogicalStartTile + k].HeapId == r.HeapId);
			CHECK(huge[r.LogicalStartTile + k].TileIndex == r.HeapStartTile + k);
		}
		covered += r.TileCount;
	}
	CHECK(covered == 256u);

	// Free everything at fence 20, drain, and verify idle empty heap retirement keeps >= 1 heap.
	pool.Retire_Tiles(huge.data(), huge.size(), 20u, false);
	for (int i = 0; i < 4; ++i) {
		pool.Retire_Tiles(tex[i].Tail.data(), tex[i].Tail.size(), 20u, false);
		pool.Retire_Tiles(tex[i].High.data(), tex[i].High.size(), 20u, false);
	}
	CHECK(pool.Mapped_Tiles() == 0u);
	CHECK(!pool.Is_Empty_Retirable(h0));
	CHECK(pool.Drain_Retired(20u, false) > 0u);
	CHECK(pool.Is_Empty_Retirable(h0) && pool.Is_Empty_Retirable(h1));

	int32_t dropped = -1;
	for (uint32_t f = 0u; f < D3D12Tiled::IDLE_HEAP_DROP_FRAMES; ++f) {
		dropped = pool.Tick_And_Pick_Idle_Heap();
	}
	CHECK(dropped == h0 || dropped == h1);
	CHECK(pool.Remove_Heap(dropped));
	CHECK(pool.Active_Heap_Count() == 1u);
	// Last active heap is preserved by default min_keep_heaps = 1.
	CHECK(pool.Tick_And_Pick_Idle_Heap() == -1);
	CHECK(pool.Check_Invariants());
}

void Test_TilePool_Randomized_Stress(void)
{
	D3D12Tiled::TilePool pool;
	pool.Add_Heap(128u);
	pool.Add_Heap(128u);
	pool.Add_Heap(128u);

	struct Slot
	{
		std::vector<D3D12Tiled::TileRef> Tail;
		std::vector<D3D12Tiled::TileRef> Mips;
	};
	Slot slots[32];
	uint64_t rng = 0x517CC1B727220A95ull;
	uint64_t fence = 1u;

	for (int step = 0; step < 500; ++step) {
		++fence;
		if (fence > 4u) {
			pool.Drain_Retired(fence - 3u, false);
		}
		int const idx = int(Next_Rng(rng) % 32u);
		int const action = int(Next_Rng(rng) % 4u);
		if (action == 0 && slots[idx].Tail.empty()) {
			if (pool.Alloc_Tiles(2u, slots[idx].Tail)) {
				uint32_t const high = (Next_Rng(rng) % 2u == 0u) ? 20u : 4u;
				pool.Alloc_Tiles(high, slots[idx].Mips);
			}
		} else if (action == 1 && !slots[idx].Tail.empty() && slots[idx].Mips.empty()) {
			uint32_t const high = (Next_Rng(rng) % 3u == 0u) ? 64u : 16u;
			pool.Alloc_Tiles(high, slots[idx].Mips);
		} else if (action == 2 && !slots[idx].Mips.empty()) {
			// Mip demotion: reclaim higher mips while keeping tail intact.
			pool.Retire_Tiles(slots[idx].Mips.data(), slots[idx].Mips.size(), fence, false);
			slots[idx].Mips.clear();
		} else if (action == 3 && !slots[idx].Tail.empty()) {
			// Full destroy.
			pool.Retire_Tiles(slots[idx].Mips.data(), slots[idx].Mips.size(), fence, false);
			pool.Retire_Tiles(slots[idx].Tail.data(), slots[idx].Tail.size(), fence, false);
			slots[idx].Mips.clear();
			slots[idx].Tail.clear();
		}
		CHECK(pool.Check_Invariants());
	}

	// Verify zero duplicate physical tiles across all currently live slots.
	std::set<uint64_t> live_keys;
	for (int i = 0; i < 32; ++i) {
		for (D3D12Tiled::TileRef const & t : slots[i].Tail) {
			uint64_t const k = (uint64_t(uint32_t(t.HeapId)) << 32) | t.TileIndex;
			CHECK(live_keys.insert(k).second);
		}
		for (D3D12Tiled::TileRef const & t : slots[i].Mips) {
			uint64_t const k = (uint64_t(uint32_t(t.HeapId)) << 32) | t.TileIndex;
			CHECK(live_keys.insert(k).second);
		}
	}
	CHECK(live_keys.size() == pool.Mapped_Tiles());
}

void Test_SmallTexPool_4KB_Placed(void)
{
	D3D12Tiled::SmallTexPool pool;
	int32_t const h0 = pool.Add_Heap(D3D12Tiled::SMALL_HEAP_BYTES);
	CHECK(h0 == 0);
	CHECK(pool.Capacity_Bytes() == 4ull * 1024ull * 1024ull);

	// Pack 512 small 4 KB textures into a single 4 MB heap (2 MB total vs 32 MB with 64 KB alignment!).
	struct SmallAlloc { int32_t Heap; uint64_t Off; uint64_t Size; };
	std::vector<SmallAlloc> live;
	for (int i = 0; i < 512; ++i) {
		int32_t hid = -1;
		uint64_t off = 0u;
		CHECK(pool.Alloc(4096u, D3D12Tiled::SMALL_ALIGN_BYTES, hid, off));
		CHECK(hid == h0);
		CHECK((off % D3D12Tiled::SMALL_ALIGN_BYTES) == 0u);
		live.push_back({ hid, off, 4096u });
	}
	CHECK(pool.Used_Bytes() == 512ull * 4096ull);
	CHECK(pool.Check_Invariants());

	// Also allocate mixed 16 KB & 64 KB small textures in the same 4 MB heap.
	for (int i = 0; i < 16; ++i) {
		int32_t hid = -1;
		uint64_t off = 0u;
		uint64_t const sz = (i % 2 == 0) ? 16384ull : 65536ull;
		CHECK(pool.Alloc(sz, D3D12Tiled::SMALL_ALIGN_BYTES, hid, off));
		CHECK(hid == h0);
		live.push_back({ hid, off, sz });
	}
	CHECK(pool.Check_Invariants());

	// Verify no overlaps among all live small textures.
	for (size_t i = 0; i < live.size(); ++i) {
		for (size_t j = i + 1; j < live.size(); ++j) {
			uint64_t const a0 = live[i].Off, a1 = a0 + live[i].Size;
			uint64_t const b0 = live[j].Off, b1 = b0 + live[j].Size;
			CHECK(a1 <= b0 || b1 <= a0);
		}
	}

	// Free all with fence 5: heap cannot retire until fence 5 drains.
	for (SmallAlloc const & a : live) {
		CHECK(pool.Free(a.Heap, a.Off, a.Size, 5u, false));
	}
	CHECK(pool.Used_Bytes() == 0u);
	CHECK(pool.Retired_Bytes() > 0u);
	CHECK(!pool.Is_Empty_Retirable(h0));
	CHECK(pool.Drain_Retired(4u, false) == 0u);
	CHECK(pool.Drain_Retired(5u, false) == live.size());
	CHECK(pool.Retired_Bytes() == 0u);
	CHECK(pool.Free_Bytes() == pool.Capacity_Bytes());
	CHECK(pool.Is_Empty_Retirable(h0));
	CHECK(pool.Check_Invariants());
}

void Test_ResourceMinLodClamp_Monotonic_Ramp(void)
{
	// Smooth upgrade from tailMip 3.0 -> 0.0 over 0.20 s at 60 fps.
	float cur = 3.0f;
	float const dt = 1.0f / 60.0f;
	for (int f = 0; f < 12; ++f) {
		float const next = D3D12Tiled::Advance_Lod_Clamp(cur, 0.0f, dt, 0.20f, 3.0f);
		float const next_hook = BgfxHooks::Advance_Min_Lod_Clamp(cur, 0.0f, dt, 0.20f, 3.0f);
		CHECK(std::fabs(next - next_hook) < 1e-6f);
		CHECK(next <= cur);
		CHECK(next >= 0.0f);
		cur = next;
	}
	CHECK(std::fabs(cur) < 1e-5f);

	// Linear Eval_Lod_Ramp monotonic from 3.0 -> 0.0 across [0, 0.20 s].
	float prev = 3.0f;
	for (int i = 0; i <= 20; ++i) {
		float const t = float(i) * 0.01f;
		float const v = D3D12Tiled::Eval_Lod_Ramp(3.0f, 0.0f, t, 0.20f);
		float const vh = BgfxHooks::Eval_Min_Lod_Ramp(3.0f, 0.0f, t, 0.20f);
		CHECK(std::fabs(v - vh) < 1e-6f);
		CHECK(v <= prev + 1e-6f);
		CHECK(v >= 0.0f && v <= 3.0f);
		prev = v;
	}
	CHECK(std::fabs(prev) < 1e-5f);

	// Demotion must snap upward IMMEDIATELY so unmapped higher mips are never sampled.
	CHECK(D3D12Tiled::Advance_Lod_Clamp(0.0f, 3.0f, dt) == 3.0f);
	CHECK(D3D12Tiled::Advance_Lod_Clamp(1.25f, 3.0f, 0.0f) == 3.0f);
	CHECK(BgfxHooks::Advance_Min_Lod_Clamp(0.5f, 2.0f, dt) == 2.0f);
	CHECK(D3D12Tiled::Eval_Lod_Ramp(0.0f, 3.0f, 0.0f, 0.20f) == 3.0f);

	// NaN / negative inputs clamp cleanly to 0.
	float const nan_v = std::numeric_limits<float>::quiet_NaN();
	CHECK(D3D12Tiled::Advance_Lod_Clamp(nan_v, 0.0f, dt) == 0.0f);
	CHECK(D3D12Tiled::Advance_Lod_Clamp(2.0f, -1.0f, 0.0f) == 2.0f);
}

void Test_MemStats_Effective_Card_Budget_And_ModelCache(void)
{
	uint64_t const MB = 1024ull * 1024ull;
	uint64_t const card_8g  = 7168ull * MB;
	uint64_t const card_12g = 11264ull * MB;
	uint64_t const card_16g = 15360ull * MB;
	uint64_t const card_24g = 22300ull * MB;

	// CardMB = 0 (native hardware budget passes through unchanged).
	MemStats::Card_Limit.store(0, std::memory_order_relaxed);
	CHECK(MemStats::Effective_Card_Budget(card_8g)  == card_8g);
	CHECK(MemStats::Effective_Card_Budget(card_12g) == card_12g);
	CHECK(MemStats::Effective_Card_Budget(card_16g) == card_16g);
	CHECK(MemStats::Effective_Card_Budget(card_24g) == card_24g);
	CHECK(MemStats::Effective_Card_Budget(0ull)     == 0ull);
	CHECK(MemStats::Effective_Card_Budget_Signed(-1) == 0);

	// CardMB = 7168 (simulating 8 GB tier).
	MemStats::Card_Limit.store(int64_t(7168ull * MB), std::memory_order_relaxed);
	CHECK(MemStats::Effective_Card_Budget(card_8g)  == 7168ull * MB);
	CHECK(MemStats::Effective_Card_Budget(card_12g) == 7168ull * MB);
	CHECK(MemStats::Effective_Card_Budget(card_16g) == 7168ull * MB);
	CHECK(MemStats::Effective_Card_Budget(card_24g) == 7168ull * MB);
	CHECK(MemStats::Effective_Card_Budget(0ull)     == 7168ull * MB);
	CHECK(MemStats::Effective_Card_Budget_Signed(-1) == int64_t(7168ull * MB));

	// CardMB = 11264 (simulating 12 GB tier): never inflates an 8 GB GPU!
	MemStats::Card_Limit.store(int64_t(11264ull * MB), std::memory_order_relaxed);
	CHECK(MemStats::Effective_Card_Budget(card_8g)  == card_8g);
	CHECK(MemStats::Effective_Card_Budget(card_12g) == 11264ull * MB);
	CHECK(MemStats::Effective_Card_Budget(card_16g) == 11264ull * MB);
	CHECK(MemStats::Effective_Card_Budget(card_24g) == 11264ull * MB);

	// CardMB = 15360 (simulating 16 GB tier): never inflates 8 GB or 12 GB GPUs!
	MemStats::Card_Limit.store(int64_t(15360ull * MB), std::memory_order_relaxed);
	CHECK(MemStats::Effective_Card_Budget(card_8g)  == card_8g);
	CHECK(MemStats::Effective_Card_Budget(card_12g) == card_12g);
	CHECK(MemStats::Effective_Card_Budget(card_16g) == 15360ull * MB);
	CHECK(MemStats::Effective_Card_Budget(card_24g) == 15360ull * MB);

	// Restore Card_Limit.
	MemStats::Card_Limit.store(0, std::memory_order_relaxed);

	// MODEL_CACHE bucket check.
	CHECK(std::strcmp(MemStats::NAMES[MemStats::MODEL_CACHE], "model_cache") == 0);
	MemStats::Ram[MemStats::MODEL_CACHE].store(int64_t(32ull * MB), std::memory_order_relaxed);
	std::string const line = MemStats::Line();
	CHECK(line.find("ram_model_cache=32MB") != std::string::npos);
	MemStats::Ram[MemStats::MODEL_CACHE].store(0, std::memory_order_relaxed);
}

void Test_BgfxHooks_Contract_And_Eligibility(void)
{
	CHECK(D3D12Tiled::Default_Tail_Mip(2048u, 2048u, 12u) == 3u);
	CHECK(D3D12Tiled::Default_Tail_Mip(1024u, 1024u, 11u) == 2u);
	CHECK(D3D12Tiled::Default_Tail_Mip(512u,  512u,  10u) == 1u);
	CHECK(D3D12Tiled::Default_Tail_Mip(256u,  256u,  9u)  == 0u);

	CHECK(D3D12Tiled::Eligible_For_Tiled(2048u, 2048u, 1u, 1u, 12u, false, false, false, false, false, false, false));
	CHECK(!D3D12Tiled::Eligible_For_Tiled(256u, 256u, 1u, 1u, 9u, false, false, false, false, false, false, false));
	CHECK(!D3D12Tiled::Eligible_For_Tiled(2048u, 2048u, 1u, 1u, 12u, false, true, false, false, false, false, false));

	CHECK(D3D12Tiled::Eligible_For_Small_Placed(256u, 256u, 1u, 1u, 1u, false, false, false, false, false, false));
	CHECK(D3D12Tiled::Eligible_For_Small_Placed(64u, 64u, 1u, 1u, 1u, false, false, false, false, false, false));
	CHECK(!D3D12Tiled::Eligible_For_Small_Placed(512u, 512u, 1u, 1u, 1u, false, false, false, false, false, false));
	CHECK(!D3D12Tiled::Eligible_For_Small_Placed(128u, 128u, 1u, 1u, 1u, true, false, false, false, false, false));

	auto hooks_ptr = std::make_unique<BgfxHooks>();
	BgfxHooks & hooks = *hooks_ptr;
	hooks.Reset_Tiled_State();
	// Default switches are enabled; capability starts false until D3D12 init enables it.
	CHECK(hooks.Tiled_Streaming_Enabled());
	CHECK(hooks.Async_Copy_Enabled());
	CHECK(!hooks.Tiled_Streaming_Available());
	CHECK(!hooks.Async_Copy_Available());

	MockTexHandle h{ 42u };
	CHECK(!hooks.Register_Tiled_Texture(h, 3u));
	uint8_t dummy[16] = { 1, 2, 3, 4 };
	CHECK(!hooks.Upload_Tiled_Mip(h, 3u, dummy, sizeof(dummy)));
	CHECK(!hooks.Demote_Tiled_Mips(h));

	// Simulate D3D12 Tier 1+ hardware + Async Copy initialized.
	hooks.Tiled_Streaming_Supported.store(true, std::memory_order_relaxed);
	hooks.Async_Copy_Supported.store(true, std::memory_order_relaxed);
	CHECK(hooks.Tiled_Streaming_Available());
	CHECK(hooks.Async_Copy_Available());

	// [Debug] switches override availability cleanly.
	hooks.Set_Tiled_Streaming_Enabled(false);
	CHECK(!hooks.Tiled_Streaming_Available());
	hooks.Set_Tiled_Streaming_Enabled(true);
	CHECK(hooks.Tiled_Streaming_Available());
	hooks.Set_Async_Copy_Enabled(false);
	CHECK(!hooks.Async_Copy_Available());
	hooks.Set_Async_Copy_Enabled(true);
	CHECK(hooks.Async_Copy_Available());

	// Register + upload + clamp + demote flow via SFINAE HandleT overloads.
	hooks.Submit_Frame_Num.store(7u, std::memory_order_relaxed);
	CHECK(hooks.Register_Tiled_Texture(h, 3u, 3.0f));
	CHECK(hooks.Get_Texture_Min_Lod_Clamp(h) == 3.0f);
	CHECK(hooks.Tiled_Pending_Count.load(std::memory_order_relaxed) == 1u);

	BgfxHooks::TiledMipUpload batch[2] = {
		{ 3u, 256u, 256u, 0u, dummy, sizeof(dummy) },
		{ 2u, 512u, 512u, 0u, dummy, sizeof(dummy) },
	};
	CHECK(hooks.Map_And_Upload_Tiled_Mips(h, batch, 2u));
	hooks.Set_Texture_Min_Lod_Clamp(h, 1.5f);
	CHECK(hooks.Get_Texture_Min_Lod_Clamp(h) == 1.5f);
	CHECK(hooks.Demote_Tiled_Mips(h, 3u));
	CHECK(hooks.Tiled_Op_Queue.size() == 3u);
	CHECK(hooks.Tiled_Op_Queue[0].Kind == BgfxHooks::TiledOpKind::UploadMip && hooks.Tiled_Op_Queue[0].Mip == 3u);
	CHECK(hooks.Tiled_Op_Queue[1].Kind == BgfxHooks::TiledOpKind::UploadMip && hooks.Tiled_Op_Queue[1].Mip == 2u);
	CHECK(hooks.Tiled_Op_Queue[2].Kind == BgfxHooks::TiledOpKind::DemoteMips && hooks.Tiled_Op_Queue[2].Mip == 3u);

	hooks.Reset_Tiled_State();
	CHECK(hooks.Tiled_Op_Queue.empty());
	CHECK(hooks.Tiled_Pending_Count.load(std::memory_order_relaxed) == 0u);
}

std::string Read_File_Lf(std::filesystem::path const & p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f) {
		return {};
	}
	std::ostringstream ss;
	ss << f.rdbuf();
	std::string s = ss.str();
	std::string out;
	out.reserve(s.size());
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n') {
			continue;
		}
		out.push_back(s[i]);
	}
	return out;
}

std::string Unescape_Cmake_String(std::string const & s, std::string const & hdr_format)
{
	std::string out;
	out.reserve(s.size());
	for (size_t i = 0; i < s.size(); ++i) {
		if (s[i] == '\\' && i + 1 < s.size()) {
			char const c = s[i + 1];
			if (c == 'n') out.push_back('\n');
			else if (c == 't') out.push_back('\t');
			else if (c == 'r') out.push_back('\r');
			else if (c == '"') out.push_back('"');
			else if (c == '\\') out.push_back('\\');
			else { out.push_back('\\'); out.push_back(c); }
			++i;
		} else {
			out.push_back(s[i]);
		}
	}
	auto replace_all = [&](std::string const & from, std::string const & to) {
		size_t pos = 0;
		while ((pos = out.find(from, pos)) != std::string::npos) {
			out.replace(pos, from.size(), to);
			pos += to.size();
		}
	};
	replace_all("${_hdr_format}", hdr_format);
	replace_all("${PROJECT_SOURCE_DIR}", OPENTS_SOURCE_DIR);
	return out;
}

bool Parse_Cmake_Arg(std::string const & txt, size_t & pos, std::string const & hdr_format, std::string & out)
{
	while (pos < txt.size() && (txt[pos] == ' ' || txt[pos] == '\t' || txt[pos] == '\r' || txt[pos] == '\n')) {
		++pos;
	}
	if (pos >= txt.size()) {
		return false;
	}
	if (txt.compare(pos, 3, "[=[") == 0) {
		size_t const end = txt.find("]=]", pos + 3);
		if (end == std::string::npos) {
			return false;
		}
		out = txt.substr(pos + 3, end - (pos + 3));
		if (!out.empty() && out[0] == '\n') {
			out.erase(0, 1);
		}
		pos = end + 3;
		return true;
	}
	if (txt[pos] == '"') {
		size_t i = pos + 1;
		while (i < txt.size()) {
			if (txt[i] == '\\') {
				i += 2;
			} else if (txt[i] == '"') {
				break;
			} else {
				++i;
			}
		}
		if (i >= txt.size()) {
			return false;
		}
		out = Unescape_Cmake_String(txt.substr(pos + 1, i - (pos + 1)), hdr_format);
		pos = i + 1;
		return true;
	}
	size_t i = pos;
	while (i < txt.size() && txt[i] != ' ' && txt[i] != '\t' && txt[i] != '\r' && txt[i] != '\n' && txt[i] != ')') {
		++i;
	}
	out = txt.substr(pos, i - pos);
	pos = i;
	return true;
}

void Test_CMake_Patch_DryRun(void)
{
	std::filesystem::path const root(OPENTS_SOURCE_DIR);
	std::string const cmake = Read_File_Lf(root / "thirdparty" / "CMakeLists.txt");
	CHECK(!cmake.empty());
	CHECK(cmake.find("MemStats::Effective_Card_Budget") != std::string::npos);
	CHECK(cmake.find("$<$<NOT:$<CONFIG:Release>>:ZSTD_DISABLE_ASM=1>") != std::string::npos);

	std::string const hdr_format = "(m_scd.format == DXGI_FORMAT_R10G10B10A2_UNORM || m_scd.format == DXGI_FORMAT_R16G16B16A16_FLOAT)";
	std::filesystem::path const bgfx_src = root / "thirdparty" / "bgfx.cmake" / "bgfx" / "src";
	bool const have_bgfx = std::filesystem::exists(bgfx_src / "renderer_d3d12.cpp")
		&& std::filesystem::exists(bgfx_src / "renderer_d3d11.cpp")
		&& std::filesystem::exists(bgfx_src / "bgfx.cpp");

	std::string buf_core = have_bgfx ? Read_File_Lf(bgfx_src / "bgfx.cpp") : std::string();
	std::string buf_d11  = have_bgfx ? Read_File_Lf(bgfx_src / "renderer_d3d11.cpp") : std::string();
	std::string buf_d12  = have_bgfx ? Read_File_Lf(bgfx_src / "renderer_d3d12.cpp") : std::string();

	size_t pos = 0;
	int patch_count = 0;
	while ((pos = cmake.find("opents_patch_bgfx(", pos)) != std::string::npos) {
		pos += std::strlen("opents_patch_bgfx(");
		std::string rend, name, old_s, new_s;
		CHECK(Parse_Cmake_Arg(cmake, pos, hdr_format, rend));
		if (rend == "_renderer") {
			continue;
		}
		CHECK(Parse_Cmake_Arg(cmake, pos, hdr_format, name));
		CHECK(Parse_Cmake_Arg(cmake, pos, hdr_format, old_s));
		CHECK(Parse_Cmake_Arg(cmake, pos, hdr_format, new_s));
		CHECK(!old_s.empty());
		++patch_count;

		if (have_bgfx) {
			std::string * target = (rend == "bgfx_core") ? &buf_core : ((rend == "d3d11") ? &buf_d11 : &buf_d12);
			size_t matches = 0;
			size_t find_pos = 0;
			while ((find_pos = target->find(old_s, find_pos)) != std::string::npos) {
				++matches;
				find_pos += old_s.size();
			}
			if (matches != 1u) {
				std::fprintf(stderr, "Patch %s/%s matched %zu times (expected 1)\n", rend.c_str(), name.c_str(), matches);
			}
			CHECK(matches == 1u);
			if (matches == 1u) {
				size_t const at = target->find(old_s);
				target->replace(at, old_s.size(), new_s);
			}
		}
	}
	// 40 existing mt-22-next patches + 5 new tiled_* patches = 50 total (including 5 async_rb_* patches).
	CHECK(patch_count >= 50);
}

}	// namespace

int main(void)
{
	Test_TilePool_Alloc_Free_Demote_And_Zero_Fragmentation();
	Test_TilePool_Randomized_Stress();
	Test_SmallTexPool_4KB_Placed();
	Test_ResourceMinLodClamp_Monotonic_Ramp();
	Test_MemStats_Effective_Card_Budget_And_ModelCache();
	Test_BgfxHooks_Contract_And_Eligibility();
	Test_CMake_Patch_DryRun();

	if (g_failed != 0) {
		std::fprintf(stderr, "D3D12TiledTest: %d check(s) FAILED\n", g_failed);
		return 1;
	}
	std::printf("D3D12TiledTest: all checks passed\n");
	return 0;
}
