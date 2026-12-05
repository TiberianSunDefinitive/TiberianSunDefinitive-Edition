/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Colour table slots of the GPU sprite pass: where a slot sits in the table texture, the code the
// shader decodes it from, and that a frame with far more tables than slots still gives every sprite one.

#include "lutslots.h"

#include <cmath>
#include <cstdio>
#include <set>
#include <utility>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// What Lut_Uv in fs_gpusprite.sc computes, in texels: (column offset + palette index, row).
std::pair<int, int> Decode(float code, int level)
{
	float const col = std::floor((code + 0.5f) / 16384.0f);
	return { int(col) * 256, int(code - col * 16384.0f) + level };
}


struct Table
{
	int Group;
	int Remap;
	int Tint;
};

}


int main()
{
	Check(LUT_HEIGHT <= 16384, "table is no taller than a Direct3D 11/12 texture");
	Check(LUT_WIDTH <= 16384, "table is no wider than a Direct3D 11/12 texture");
	Check(LUT_SLOTS > 252 && LUT_SLOTS == LUT_SLOTS_PER_COLUMN * LUT_COLUMNS, "more slots than the old 252");
	Check(LUT_CODE_STRIDE >= LUT_HEIGHT, "a slot code's row part never reaches the column step");

	{
		// The table starts small and doubles: every size holds its slots inside its own height, and a slot keeps its place.
		bool fits = true;
		int sizes = 0;
		int rows = LUT_FIRST_SLOT_ROWS;
		for (;;) {
			++sizes;
			for (int slot = 0; slot < Lut_Slots_Held(rows); ++slot) {
				fits = fits && Lut_Slot_Row(slot) + LUT_ROWS <= Lut_Table_Height(rows) && Lut_Slot_Column(slot) * 256 + 256 <= LUT_WIDTH;
			}
			int const grown = Lut_Grown_Slot_Rows(rows);
			if (grown == rows) {
				break;
			}
			fits = fits && grown > rows;
			rows = grown;
		}
		Check(fits, "at every size the slots it holds lie inside its texture");
		Check(rows == LUT_SLOTS_PER_COLUMN && Lut_Slots_Held(rows) == LUT_SLOTS && Lut_Table_Height(rows) == LUT_HEIGHT, "the last size is the whole table");
		Check(sizes == 5 && Lut_Slots_Held(LUT_FIRST_SLOT_ROWS) == 256, "256 slots at first, the whole table after four doublings");
		Check(Lut_Table_Height(LUT_FIRST_SLOT_ROWS) * LUT_WIDTH * 4 < 18 * 1024 * 1024, "the first size is under 18 MB (the whole table is 268 MB)");
	}

	{
		// Which slot a new table takes.
		struct Slot { bool Empty; uint32_t Used; };
		std::vector<Slot> slots(size_t(LUT_SLOTS), Slot{ true, 0 });
		uint32_t const now = 5000;
		bool grow = false;
		auto const choose = [&](int held, bool can_grow) {
			return Lut_Choose_Slot(held, now, can_grow, grow, [&](int i) { return slots[size_t(i)].Empty; }, [&](int i) { return slots[size_t(i)].Used; });
		};
		Check(choose(256, true) == 0 && !grow, "an empty table gives its first slot");
		for (int i = 0; i < 256; ++i) {
			slots[size_t(i)] = Slot{ false, now };
		}
		slots[100].Empty = true;
		Check(choose(256, true) == 100 && !grow, "an empty slot is taken before anything else");
		slots[100] = Slot{ false, now - 10 };
		slots[7] = Slot{ false, now - 50 };
		Check(choose(256, true) == 256 && grow, "every slot in recent use: the table grows and gives the first new slot");
		Check(choose(256, false) == 7 && !grow, "a table that cannot grow gives the slot unused the longest");
		slots[7].Used = now - uint32_t(LUT_STALE_FRAMES) - 1;
		Check(choose(256, true) == 7 && !grow, "a slot unused for long is taken before the table grows");
		for (int i = 0; i < 256; ++i) {
			slots[size_t(i)] = Slot{ false, now };
		}
		Check(choose(256, false) == -1 && !grow, "every slot used by this frame and no room to grow: none");

		// Tables that come and go: the table grows only as far as the frames' own need.
		std::vector<int> owner(size_t(LUT_SLOTS), -1);
		for (int i = 0; i < LUT_SLOTS; ++i) {
			slots[size_t(i)] = Slot{ true, 0 };
		}
		int held = Lut_Slots_Held(LUT_FIRST_SLOT_ROWS);
		int rows = LUT_FIRST_SLOT_ROWS;
		bool placed = true;
		for (uint32_t frame = 1; frame <= 6000; ++frame) {
			// 300 tables a frame; every 100 frames 20 of them are replaced by tables never seen before.
			for (int k = 0; k < 300; ++k) {
				int const id = k + ((k < 20) ? int(frame / 100) * 1000 : 0);
				int at = -1;
				for (int i = 0; i < held && at < 0; ++i) {
					at = (!slots[size_t(i)].Empty && owner[size_t(i)] == id) ? i : -1;
				}
				if (at < 0) {
					bool g = false;
					at = Lut_Choose_Slot(held, frame, rows < LUT_SLOTS_PER_COLUMN, g, [&](int i) { return slots[size_t(i)].Empty; }, [&](int i) { return slots[size_t(i)].Used; });
					if (g) {
						rows = Lut_Grown_Slot_Rows(rows);
						held = Lut_Slots_Held(rows);
					}
					placed = placed && at >= 0 && at < held;
					if (at >= 0) {
						owner[size_t(at)] = id;
						slots[size_t(at)].Empty = false;
					}
				}
				if (at >= 0) {
					slots[size_t(at)].Used = frame;
				}
			}
		}
		std::printf("  300 tables a frame, 1500 different ones over 6000 frames: the table holds %d slots\n", held);
		Check(placed, "every table of every frame got a slot of its own");
		Check(held == 512, "it grew once, to 512 slots, and the tables no longer used made room for the new ones");
	}

	{
		std::set<std::pair<int, int>> origins;
		bool inside = true;
		bool decoded = true;
		for (int slot = 0; slot < LUT_SLOTS; ++slot) {
			int const x = Lut_Slot_Column(slot) * 256;
			int const y = Lut_Slot_Row(slot);
			origins.insert({ x, y });
			inside = inside && x + 256 <= LUT_WIDTH && y + LUT_ROWS <= LUT_HEIGHT;
			for (int level = 0; level < LUT_ROWS; level += 16) {
				decoded = decoded && Decode(Lut_Slot_Code(slot), level) == std::make_pair(x, y + level);
			}
			decoded = decoded && Decode(Lut_Slot_Code(slot), LUT_BANDS) == std::make_pair(x, y + LUT_BANDS);
		}
		Check(int(origins.size()) == LUT_SLOTS, "every slot has its own place");
		Check(inside, "every slot lies inside the table");
		Check(decoded, "the shader's decode finds each slot's rows, last row included");
	}

	{
		// A frame of 2000 distinct tables in 7 arts and 3 house remaps, each used by a sprite: the
		// first ones take free slots, the rest borrow, none may come back without a table.
		int const tables = LUT_SLOTS + 1000;
		std::vector<Table> held(size_t(LUT_SLOTS), Table{ -1, -1, -1 });
		int next_free = 0;
		int own = 0;
		int borrowed = 0;
		int foreign = 0;
		int missing = 0;
		bool valid = true;
		for (int i = 0; i < tables; ++i) {
			Table const want = { i % 7, i % 3, i };
			if (next_free < LUT_SLOTS) {
				held[size_t(next_free++)] = want;
				++own;
				continue;
			}
			std::vector<LutCandidate> candidates;
			for (int slot = 0; slot < LUT_SLOTS; ++slot) {
				Table const & have = held[size_t(slot)];
				LutCandidate candidate = { slot, (have.Remap == want.Remap) ? 1 : 2, 0 };
				if (have.Group == want.Group && have.Remap == want.Remap) {
					candidate.Tier = 0;
					candidate.Distance = int64_t(have.Tint - want.Tint) * (have.Tint - want.Tint);
				}
				candidates.push_back(candidate);
			}
			int const slot = Lut_Pick_Fallback(candidates);
			if (slot < 0) {
				++missing;
			} else {
				valid = valid && slot < LUT_SLOTS;
				++borrowed;
				foreign += (held[size_t(slot)].Group != want.Group || held[size_t(slot)].Remap != want.Remap) ? 1 : 0;
			}
		}
		Check(own == LUT_SLOTS, "the first tables fill every slot");
		Check(missing == 0 && borrowed == tables - LUT_SLOTS, "2000 tables: every sprite gets a table");
		Check(valid, "every borrowed slot is a real slot");
		Check(foreign == 0, "with all arts held, a borrow stays within its own art and remap");
	}

	{
		std::vector<LutCandidate> const none;
		Check(Lut_Pick_Fallback(none) == -1, "no slot in use, no table");

		std::vector<LutCandidate> mixed = { { 9, 2, 0 }, { 5, 1, 400 }, { 7, 1, 100 }, { 3, 0, 900 }, { 4, 0, 900 } };
		Check(Lut_Pick_Fallback(mixed) == 3, "same art beats a nearer tint of another art; ties go to the lower slot");
		mixed.pop_back();
		mixed.pop_back();
		Check(Lut_Pick_Fallback(mixed) == 7, "else the nearest tint with the same remap");
		mixed.pop_back();
		mixed.pop_back();
		Check(Lut_Pick_Fallback(mixed) == 9, "else any slot in use");
	}

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
