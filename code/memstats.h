/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

/*
 * What the game holds of the graphics card's memory and of the computer's, by what it is for. Whoever makes or gives back such memory says so here;
 * the "BENCH mem" line (gscreen.cpp) prints it beside what Windows counts for the process. For measuring only: nothing decides by it.
 */
namespace MemStats {

enum Kind
{
	TARGETS,			// Textures that are drawn to, in use (renderer).
	TARGETS_KEPT,		// Those that wait for their next use, or the free part of the memory kept for them.
	MODELS,				// Textures and buffers of the 3D models, wrecks not counted.
	WRECKS,				// The second bodies that buildings break into.
	SIGNS,				// Loops of the lit signs.
	SPRITE_PAGE,		// The page of HD pictures and its companion.
	GROUND_PAGES,		// Pictures of the ground's tiles.
	GROUND_SHEETS,
	GROUND_TABLES,		// Colour tables of the ground.
	TRANSIENT,			// Vertices and indices of one picture.
	SPRITE_FILES,		// TC32 files kept in memory.
	SPRITE_SCALED,		// Frames built from them at two and four times the size,
	SPRITE_PLAIN,		// and at their own.
	READ_AHEAD,			// Pictures of the ground, unpacked before they are wanted.
	MODEL_CACHE,		// CPU prefix/metadata caches (TsmFile::PrefixCache, pre-Paint SignSheet staging).
	KINDS
};

inline constexpr char const * NAMES[KINDS] = { "targets", "targets_kept", "models", "wrecks", "signs", "sprite_page", "ground_pages", "ground_sheets",
	"ground_tables", "transient", "sprite_files", "sprite_scaled", "sprite_plain", "read_ahead", "model_cache" };

inline std::atomic<int64_t> Card[KINDS];		// Bytes on the graphics card,
inline std::atomic<int64_t> Ram[KINDS];			// and in the computer's memory.

// What Windows says of the process and the card, as it is: bgfx's own figure leaves TARGETS_KEPT out.
inline std::atomic<int64_t> Card_Used = 0;
inline std::atomic<int64_t> Card_Budget = 0;
// [Benchmark] CardMB: the game takes the card for one with so much memory. 0: as it is.
inline std::atomic<int64_t> Card_Limit = 0;

// Unified effective GPU memory budget in bytes: consistently applies [Benchmark] CardMB (Card_Limit)
// across all VRAM allocators (gpumesh, signsheet, gputerrain, gpusprite, bgfxbackend, zoomdetail,
// and D3D12 target_stats/cardMemory). Never inflates past a smaller real hardware budget.
inline uint64_t Effective_Card_Budget(uint64_t raw_max)
{
	int64_t const limit = Card_Limit.load(std::memory_order_relaxed);
	if (limit > 0) {
		uint64_t const ulimit = static_cast<uint64_t>(limit);
		return (raw_max > 0ull) ? std::min<uint64_t>(raw_max, ulimit) : ulimit;
	}
	return raw_max;
}

// Signed convenience wrapper for bgfx::Stats::gpuMemoryMax (which may be <= 0 when unknown).
inline int64_t Effective_Card_Budget_Signed(int64_t raw_max)
{
	uint64_t const raw = (raw_max > 0) ? static_cast<uint64_t>(raw_max) : 0ull;
	return static_cast<int64_t>(Effective_Card_Budget(raw));
}

// The most vertices and indices (bytes) that one picture has wanted.
inline std::atomic<int64_t> Vertices_Peak = 0;
inline std::atomic<int64_t> Indices_Peak = 0;

inline void Note_Peak(std::atomic<int64_t> & peak, int64_t value)
{
	int64_t before = peak.load(std::memory_order_relaxed);
	while (before < value && !peak.compare_exchange_weak(before, value, std::memory_order_relaxed)) {
	}
}

/// "card=9954MB budget=22301MB targets=... ram_sprite_files=...": what is 0 is left out.
inline std::string Line(void)
{
	auto const mb = [](std::atomic<int64_t> const & bytes) { return static_cast<long long>(bytes.load(std::memory_order_relaxed) / (1024 * 1024)); };
	char text[96];
	std::snprintf(text, sizeof(text), "card=%lldMB budget=%lldMB", mb(Card_Used), mb(Card_Budget));
	std::string line = text;
	for (int i = 0; i < 2 * KINDS; ++i) {
		std::atomic<int64_t> const & bytes = (i < KINDS) ? Card[i] : Ram[i - KINDS];
		if (bytes.load(std::memory_order_relaxed) != 0) {
			std::snprintf(text, sizeof(text), " %s%s=%lldMB", (i < KINDS) ? "" : "ram_", NAMES[i % KINDS], mb(bytes));
			line += text;
		}
	}
	std::snprintf(text, sizeof(text), " vertices_peak=%lldKB indices_peak=%lldKB", static_cast<long long>(Vertices_Peak.load() / 1024), static_cast<long long>(Indices_Peak.load() / 1024));
	return line + text;
}

}	// namespace MemStats
