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
#include <cstddef>
#include <cstdint>
#include <vector>

// Colour table slots of the GPU sprite pass (gpusprite.cpp). One slot is 256 palette columns by
// LUT_ROWS rows (64 lit levels and the unlit row). A Direct3D 11/12 texture is at most 16384 texels
// tall, so a single column of slots holds 252; the table texture is LUT_COLUMNS slot columns wide
// instead. The slot number a sprite record carries to the shader is Lut_Slot_Code: the row of the
// slot's first level plus LUT_CODE_STRIDE times its column.
//
// Slots are numbered across the columns first, so the first slots lie in the table's top rows and
// the texture only needs to be as tall as the highest slot in use. It starts LUT_FIRST_SLOT_ROWS
// rows of slots tall and doubles when a frame needs more (Lut_Choose_Slot), up to the full
// LUT_SLOTS_PER_COLUMN rows; the whole table is 268 MB a colour mode, the first size 17 MB. The
// shader takes the texture's height from a uniform and its width is fixed, so a slot's code does
// not change when the table grows.

int const LUT_BANDS = 64;										// Lit rows per slot.
int const LUT_ROWS = LUT_BANDS + 1;								// The last row is the unlit translator.
int const LUT_SLOTS_PER_COLUMN = 252;							// 252 x 65 = 16380 rows, the most a 16384-row texture holds.
int const LUT_COLUMNS = 16;
int const LUT_SLOTS = LUT_SLOTS_PER_COLUMN * LUT_COLUMNS;
int const LUT_HEIGHT = LUT_SLOTS_PER_COLUMN * LUT_ROWS;
int const LUT_WIDTH = 256 * LUT_COLUMNS;
int const LUT_CODE_STRIDE = 16384;								// Also in fs_gpusprite.sc (Lut_Uv).
int const LUT_FIRST_SLOT_ROWS = 16;								// Rows of slots a table starts with: 256 slots, more than the 252 of a single column.
int const LUT_STALE_FRAMES = 900;								// A slot no sprite used for this many drawn frames is handed to a new table before the texture grows.

inline int Lut_Slot_Column(int slot)
{
	return slot % LUT_COLUMNS;
}

inline int Lut_Slot_Row(int slot)
{
	return (slot / LUT_COLUMNS) * LUT_ROWS;
}

// Slots a table slot_rows rows of slots tall holds, and its texture height.
inline int Lut_Slots_Held(int slot_rows)
{
	return slot_rows * LUT_COLUMNS;
}

inline int Lut_Table_Height(int slot_rows)
{
	return slot_rows * LUT_ROWS;
}

// The size a table of slot_rows grows to: twice as tall, at most the whole table. The same size when it is whole.
inline int Lut_Grown_Slot_Rows(int slot_rows)
{
	return std::min(std::max(slot_rows * 2, LUT_FIRST_SLOT_ROWS), LUT_SLOTS_PER_COLUMN);
}

/*
 * The slot a new (drawer, remap) pair takes in a table that holds `held` slots, in the frame of emit serial
 * `serial`: an empty slot; else the slot unused the longest if no sprite used it for LUT_STALE_FRAMES frames;
 * else, when the table can grow, the first slot of the part it gains (grow is set, the caller grows the table
 * first); else the slot unused the longest by an earlier frame; -1 when this frame uses every slot.
 * empty(i) and last_used(i) describe slot i.
 */
template <typename Empty, typename LastUsed>
int Lut_Choose_Slot(int held, uint32_t serial, bool can_grow, bool & grow, Empty && empty, LastUsed && last_used)
{
	grow = false;
	int oldest_slot = -1;
	uint32_t oldest = 0xFFFFFFFFu;
	for (int i = 0; i < held; ++i) {
		if (empty(i)) {
			return i;
		}
		uint32_t const used = last_used(i);
		if (used != serial && used < oldest) {
			oldest = used;
			oldest_slot = i;
		}
	}
	if (oldest_slot >= 0 && serial - oldest > uint32_t(LUT_STALE_FRAMES)) {
		return oldest_slot;
	}
	if (can_grow) {
		grow = true;
		return held;
	}
	return oldest_slot;
}

inline float Lut_Slot_Code(int slot)
{
	return float(Lut_Slot_Row(slot) + Lut_Slot_Column(slot) * LUT_CODE_STRIDE);
}

// What a sprite record asks of its table when the pair has no slot of its own, in order: a slot of
// the same art and house remap (Tier 0, nearest tint wins), a slot of the same house remap (1), any
// slot the frame already uses (2). Only a frame with no slot in use at all gets -1.
struct LutCandidate
{
	int Slot;
	int Tier;
	int64_t Distance;
};

inline int Lut_Pick_Fallback(std::vector<LutCandidate> const & candidates)
{
	int best = -1;
	for (size_t i = 0; i < candidates.size(); ++i) {
		if (best < 0) {
			best = int(i);
			continue;
		}
		LutCandidate const & a = candidates[i];
		LutCandidate const & b = candidates[size_t(best)];
		if (a.Tier < b.Tier || (a.Tier == b.Tier && (a.Distance < b.Distance || (a.Distance == b.Distance && a.Slot < b.Slot)))) {
			best = int(i);
		}
	}
	return (best < 0) ? -1 : candidates[size_t(best)].Slot;
}
