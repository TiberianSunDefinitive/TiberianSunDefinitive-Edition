/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "hdterrain.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

/*
 * What moves in the pictures of a theatre's tiles (presentation only; tests/motionmap; motion_maps.sh). HD/Terrain/<EXT>/motion.hdp stands beside
 * terrain.hdp and has its container, version 3. An entry has the name, slot and size of the picture it belongs to; its kind is 0 for the
 * diamond's picture, 1 for the raised one. r and g: an arrow on the screen, (v - 128) / 127, x to the right and y down, as long as 0 to 1; b: the
 * kind of motion, the same over the whole map; a: how much of the place moves. The 4x stream is empty, the fields being smooth.
 *
 * On a page a map lies below its picture at half the density of the page.
 */
namespace MotionMap {

enum KindType : int {
	KIND_NONE = 0,
	KIND_WHITE_WATER = 1,	// Falls: the arrow is their way and speed, 1 free fall.
	KIND_LIQUID = 2,		// Liquid Tiberium, the same.
	KIND_CREEK = 3,			// Clear running water, the same; the bed below it rests.
	KIND_HANGS = 4,			// The arrow runs from the hold (0) to the loose end (1).
	KIND_BREATHES = 5,		// From the middle of the body (0) to its rim (1).
	KIND_SEA_FOAM = 6,		// From the rock (0) to the outer rim of its foam (1).
	KIND_COUNT = 7
};

inline constexpr uint64_t BYTES_MAX = 192u * 1024u * 1024u;		// Per shard file; each shard stays in memory.
inline constexpr uint64_t TOTAL_BYTES_MAX = 512u * 1024u * 1024u;	// Combined cap across all shards in one Pack.
inline constexpr uint16_t THING_LIGHT_MAX_1X = 1024u;				// Max 1x canvas edge for glow_things packs (2x sharp mip1 <= 2048, fits TC RGBA page).

/// Water, that is, not something that lives.
inline bool Is_Water(int kind)
{
	return kind == KIND_WHITE_WATER || kind == KIND_LIQUID || kind == KIND_CREEK || kind == KIND_SEA_FOAM;
}


/// The rows (1x) a map takes below a picture h high.
inline int Rows(int h)
{
	return (h + 1) / 2;
}


/// What an instance carries of its picture's motion (GpuField::Code_Cell). against: a creek that runs the other way than its map.
inline int Instance_Code(int kind, bool against)
{
	return kind + (against ? 8 : 0);
}


/// A motion.hdp in memory, still packed.
class Pack
{
public:
	typedef int (*UnpackFunction)(char * to, int size, char const * from, int from_size);

	/// Takes the bytes of the file. False: they are none, and nothing moves.
	bool Load(std::vector<uint8_t> bytes, uint16_t max_dim_1x = uint16_t(HdTerrain::PAGE_1X - 2 * HdTerrain::PAD_1X))
	{
		Clear();
		return Append(std::move(bytes), max_dim_1x);
	}

	/// Appends a shard pack's bytes. On failure existing entries stay intact. Later shards may add or override keys.
	bool Append(std::vector<uint8_t> bytes, uint16_t max_dim_1x = uint16_t(HdTerrain::PAGE_1X - 2 * HdTerrain::PAD_1X))
	{
		std::vector<HdTerrain::HdpEntryRef> entries;
		if (bytes.size() > BYTES_MAX || bytes.size() > TOTAL_BYTES_MAX - TotalBytes || Buffers.size() >= 65535u
			|| !HdTerrain::Parse_Hdp_Index(bytes.data(), bytes.size(), uint64_t(bytes.size()), HdTerrain::HDP_VERSION_PACKED, entries, max_dim_1x)) {
			return false;
		}
		uint16_t const buf_idx = uint16_t(Buffers.size());
		size_t const base = Entries.size();
		TotalBytes += bytes.size();
		Buffers.push_back(std::move(bytes));
		Entries.reserve(base + entries.size());
		EntryBuffer.reserve(base + entries.size());
		for (HdTerrain::HdpEntryRef const & entry : entries) {
			int const idx = int(Entries.size());
			Entries.push_back(entry);
			EntryBuffer.push_back(buf_idx);
			if (entry.IsExtra <= 1u) {
				At[Key(entry.Filename, entry.Slot, entry.IsExtra)] = idx;
			}
		}
		return true;
	}

	void Clear(void)
	{
		At.clear();
		Entries.clear();
		EntryBuffer.clear();
		Buffers = std::vector<std::vector<uint8_t>>();
		TotalBytes = 0;
	}

	int Count(void) const { return int(At.size()); }
	int Entry_Count(void) const { return int(Entries.size()); }
	uint64_t Bytes(void) const { return TotalBytes; }

	/// Compacts loaded shard buffers down to only the entries flagged in `keep`, preserving entry indices for kept entries.
	void Keep_Only(std::vector<uint8_t> const & keep)
	{
		uint64_t kept_bytes = 0u;
		for (size_t i = 0; i < Entries.size(); ++i) {
			if (i < keep.size() && keep[i] != 0u && EntryBuffer[i] < Buffers.size()) {
				HdTerrain::HdpEntryRef const & e = Entries[i];
				kept_bytes += uint64_t(e.MipBytes[0]) + e.MipBytes[1] + e.MipBytes[2];
			}
		}
		std::vector<uint8_t> compacted;
		if (kept_bytes > 0u) {
			compacted.reserve(size_t(kept_bytes));
		}
		for (size_t i = 0; i < Entries.size(); ++i) {
			HdTerrain::HdpEntryRef & e = Entries[i];
			if (i < keep.size() && keep[i] != 0u && EntryBuffer[i] < Buffers.size()) {
				uint64_t const bytes = uint64_t(e.MipBytes[0]) + e.MipBytes[1] + e.MipBytes[2];
				uint8_t const * const src = Buffers[EntryBuffer[i]].data() + e.DataOffset;
				e.DataOffset = uint32_t(compacted.size());
				compacted.insert(compacted.end(), src, src + size_t(bytes));
				EntryBuffer[i] = 0u;
			} else {
				EntryBuffer[i] = 0xFFFFu;
				e.DataOffset = 0u;
				e.MipBytes[0] = e.MipBytes[1] = e.MipBytes[2] = 0u;
			}
		}
		std::erase_if(At, [this](auto const & kv) {
			return size_t(kv.second) >= EntryBuffer.size() || EntryBuffer[size_t(kv.second)] == 0xFFFFu;
		});
		std::vector<std::vector<uint8_t>> fresh;
		if (!compacted.empty()) {
			fresh.push_back(std::move(compacted));
		}
		Buffers.swap(fresh);
		TotalBytes = Buffers.empty() ? 0u : uint64_t(Buffers[0].size());
	}

	/// The map of a picture of that name (in capitals), slot, part and size; -1 when it rests.
	int Find(char const * name, int slot, int part, int w, int h) const
	{
		auto const it = At.find(Key(name, slot, part));
		return (it != At.end() && int(Entries[size_t(it->second)].W1x) == w && int(Entries[size_t(it->second)].H1x) == h) ? it->second : -1;
	}

	/// Writes a map as it lies on a page of that density, in rows `stride` bytes apart. KIND_NONE, and nothing is written, when it cannot be unpacked or its motion is not known.
	int Unpack(int index, int density, UnpackFunction unpack, uint8_t * to, size_t stride) const
	{
		std::vector<uint8_t> map;
		int w = 0;
		int h = 0;
		int const kind = Read(index, density, unpack, map, w, h) ? int(map[2]) : int(KIND_NONE);
		if (kind <= KIND_NONE || kind >= KIND_COUNT) {
			return KIND_NONE;
		}
		for (int y = 0; y < h; ++y) {
			std::memcpy(to + size_t(y) * stride, map.data() + size_t(y) * size_t(w) * 4u, size_t(w) * 4u);
		}
		return kind;
	}

	/// Takes a map out of the pack, w x h texels large, half a page's density. False when it cannot be unpacked.
	bool Read(int index, int density, UnpackFunction unpack, std::vector<uint8_t> & map, int & w, int & h) const
	{
		if (index < 0 || size_t(index) >= Entries.size() || EntryBuffer[size_t(index)] >= Buffers.size()) {
			return false;
		}
		HdTerrain::HdpEntryRef const & entry = Entries[size_t(index)];
		int const held = (density >= 4) ? 2 : 1;
		uint32_t const size = HdTerrain::Picture_Bytes(entry.W1x, entry.H1x, held);
		uint8_t const * const from = Buffers[EntryBuffer[size_t(index)]].data() + entry.DataOffset + HdTerrain::Picture_Offset(entry.MipBytes, held);
		map.resize(size);
		if (unpack(reinterpret_cast<char *>(map.data()), int(size), reinterpret_cast<char const *>(from), int(entry.MipBytes[HdTerrain::Picture_Stream(held)])) != int(size)) {
			return false;
		}
		w = entry.W1x * held;
		h = entry.H1x * held;
		if (density < 2) {
			std::vector<uint8_t> half;
			HdTerrain::Box_Downsample_2x(map.data(), w, h, half);
			map = std::move(half);
			w = std::max(1, w / 2);
			h = std::max(1, h / 2);
		}
		return true;
	}

private:
	static std::string Key(char const * name, int slot, int part)
	{
		return std::string(name) + "/" + std::to_string(slot) + "/" + std::to_string(part);
	}

	std::vector<std::vector<uint8_t>> Buffers;
	std::vector<uint16_t> EntryBuffer;
	uint64_t TotalBytes = 0;
	std::vector<HdTerrain::HdpEntryRef> Entries;
	std::unordered_map<std::string, int> At;
};


/*
 * How things move. Lengths are 1x pixels, times seconds of the game's clock, which stands still in a pause. Running water is read at two places
 * that wander along the arrow, half a period apart, each at its faintest when it jumps back.
 */
struct Look
{
	// Running water: pixels a second at an arrow of 1, and the period.
	static constexpr float WHITE_SPEED = 34.0f;
	static constexpr float WHITE_PERIOD = 0.55f;
	static constexpr float LIQUID_SPEED = 15.0f;
	static constexpr float LIQUID_PERIOD = 1.3f;
	static constexpr float CREEK_SPEED = 54.0f;
	static constexpr float CREEK_PERIOD = 0.9f;
	static constexpr float LEAF_PERIOD = 1.7f;
	static constexpr float RAGGED = 0.6f;			// Periods by which slow noise sets places apart, so that they do not pulse together.
	static constexpr float PLACE = 1.0f / 34.0f;	// The waves a pixel of that noise.

	// White water: the light and shade of its streaks, the foam in them, the waves a pixel across them, the steps along them.
	static constexpr float WHITE_SHADE = 0.55f;
	static constexpr float WHITE_FOAM = 0.60f;
	static constexpr float WHITE_WAVES = 1.0f / 2.4f;
	static constexpr float WHITE_STEP = 2.6f;

	// Liquid Tiberium: light and shade of what boils up in it, the waves a pixel, and the share that glows.
	static constexpr float LIQUID_SHADE = 0.34f;
	static constexpr float LIQUID_SHINE = 0.30f;
	static constexpr float LIQUID_WAVES = 1.0f / 5.5f;
	static constexpr float LIQUID_GLOW = 1.0f;

	// A creek: its glints, the shade between them, the waves a pixel across, the steps along.
	static constexpr float CREEK_GLINT = 0.42f;
	static constexpr float CREEK_SHADE = 0.22f;
	static constexpr float CREEK_WAVES = 1.0f / 2.0f;
	static constexpr float CREEK_STEP = 2.4f;
	static constexpr float CREEK_FOAM = 0.75f;		// The foam of a rapid.
	static constexpr float LEAF_GRID = 17.0f;		// One leaf at most in a square of so many pixels,
	static constexpr float LEAF_SHARE = 0.22f;		// and in this share of them.

	// What lives: the shift of a loose end, of a rim, of foam; how long a breath takes (two waves, each place its own mix) and a swing.
	static constexpr float SWING = 1.25f;
	static constexpr float SWELL = 1.0f;
	static constexpr float SURGE = 1.5f;
	static constexpr float BREATH_SHORT = 4.4f;
	static constexpr float BREATH_LONG = 6.8f;
	static constexpr float BREATH_IN = 0.62f;		// The share of a breath that is drawn in.
	static constexpr float SWING_LONG = 4.6f;
	static constexpr float SWING_SHORT = 1.9f;
	static constexpr float SWING_CALM = 0.45f;		// The share of the swing without wind.
	static constexpr float LOOSE_LAG = 0.22f;		// The loose end is so many swings behind the hold.

	// Foam round a rock: the seconds between two waves of the surf, and the share left of it before the next one.
	static constexpr float SURF_PERIOD = 7.5f;
	static constexpr float FOAM_LEFT = 0.45f;
};

inline constexpr int PARAM_ROWS = 9;


/// Where a period of that length stands, 0 to 1.
inline float Phase(double seconds, double period)
{
	double const turns = seconds / period;
	return float(turns - std::floor(turns));
}


/// The shader's table (motion_maps.sh u_motion). wind: 0 calm .. 1 storm.
inline void Fill_Params(double seconds, float wind, float * out)
{
	typedef Look L;
	float const swing = L::SWING * (L::SWING_CALM + (1.0f - L::SWING_CALM) * std::clamp(wind, 0.0f, 1.0f));
	double const leaf = std::fmod(seconds / double(L::LEAF_PERIOD), 1024.0);
	double const surf = std::fmod(seconds / double(L::SURF_PERIOD), 1024.0);
	float const rows[PARAM_ROWS * 4] = {
		Phase(seconds, L::WHITE_PERIOD), Phase(seconds, L::LIQUID_PERIOD), Phase(seconds, L::CREEK_PERIOD), float(leaf),
		L::WHITE_SPEED * L::WHITE_PERIOD, L::LIQUID_SPEED * L::LIQUID_PERIOD, L::CREEK_SPEED * L::CREEK_PERIOD, L::CREEK_SPEED * L::LEAF_PERIOD,
		Phase(seconds, L::BREATH_SHORT), Phase(seconds, L::BREATH_LONG), Phase(seconds, L::SWING_LONG), Phase(seconds, L::SWING_SHORT),
		swing, L::SWELL, L::SURGE, L::BREATH_IN,
		L::WHITE_SHADE, L::WHITE_FOAM, L::WHITE_WAVES, L::WHITE_STEP,
		L::LIQUID_SHADE, L::LIQUID_SHINE, L::LIQUID_WAVES, L::LIQUID_GLOW,
		L::CREEK_GLINT, L::CREEK_SHADE, L::CREEK_WAVES, L::CREEK_STEP,
		L::CREEK_FOAM, 1.0f / L::LEAF_GRID, L::LEAF_SHARE, L::FOAM_LEFT,
		L::RAGGED, L::PLACE, L::LOOSE_LAG, float(surf)
	};
	std::copy(std::begin(rows), std::end(rows), out);
}


/// How far a body has swollen at a place of its breath (0 .. 1), 0 at rest .. 1: drawn in slowly, let out quicker (motion_maps.sh Motion_Breath).
inline float Breath(float place)
{
	float const t = (place < Look::BREATH_IN) ? place / Look::BREATH_IN : (1.0f - place) / (1.0f - Look::BREATH_IN);
	return t * t * (3.0f - 2.0f * t);
}

}	// namespace MotionMap
