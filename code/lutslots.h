/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Colour table slots of the GPU sprite pass (gpusprite.cpp). One slot is 256 palette columns by
// LUT_ROWS rows (64 lit levels and the unlit row). A Direct3D 11/12 texture is at most 16384 texels
// tall, so a single column of slots holds 252; the table texture is LUT_COLUMNS slot columns wide
// instead. The slot number a sprite record carries to the shader is Lut_Slot_Code: the row of the
// slot's first level plus LUT_CODE_STRIDE times its column. Column 0 codes equal the old row
// numbers, so a scene that fitted in 252 slots reads exactly the texels it read before.

int const LUT_BANDS = 64;										// Lit rows per slot.
int const LUT_ROWS = LUT_BANDS + 1;								// The last row is the unlit translator.
int const LUT_SLOTS_PER_COLUMN = 252;							// 252 x 65 = 16380 rows, the most a 16384-row texture holds.
int const LUT_COLUMNS = 4;
int const LUT_SLOTS = LUT_SLOTS_PER_COLUMN * LUT_COLUMNS;
int const LUT_HEIGHT = LUT_SLOTS_PER_COLUMN * LUT_ROWS;
int const LUT_WIDTH = 256 * LUT_COLUMNS;
int const LUT_CODE_STRIDE = 16384;								// Also in fs_gpusprite.sc (Lut_Uv).

inline int Lut_Slot_Column(int slot)
{
	return slot / LUT_SLOTS_PER_COLUMN;
}

inline int Lut_Slot_Row(int slot)
{
	return (slot % LUT_SLOTS_PER_COLUMN) * LUT_ROWS;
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
