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
#include <cstdio>

/*
 * The parts of the per-frame checksum the players exchange. The checksum is made of four part digests
 * (units, credits, power and ore) so a mismatch can be traced to the part that differs first.
 *
 * Every machine must compute the same value, so a change to what goes into a part, or to how the parts
 * are folded, is a new CHECK_REVISION. The revision is folded into the match identity at the first sync
 * (queue.cpp), so machines on different revisions refuse to start a match together.
 *
 * Only values that every machine holds identically may go in: nothing drawn, nothing read through the
 * local player, nothing the observer sees differently.
 */

namespace SyncParts
{
	/// The revision of what the per-frame check contains. 2 added credits, stored Tiberium, power and the map's Tiberium.
	constexpr unsigned int CHECK_REVISION = 2;

	enum Part {
		UNITS,			// Objects: places and facings, map layers, the logic layer, the generator, the game modes.
		CREDITS,		// Every house's credits and stored Tiberium per type.
		POWER,			// Every house's power output and drain.
		ORE,			// The map's Tiberium: type and growth stage per cell.
		COUNT
	};

	inline char const * Name(int part)
	{
		static char const * const names[COUNT] = { "units", "credits", "power", "ore" };
		return(part >= 0 && part < COUNT ? names[part] : "?");
	}

	/// A running digest; every value mixed in changes it for good.
	inline unsigned int Mix(unsigned int hash, unsigned int value)
	{
		hash ^= value;
		hash *= 16777619u;
		hash ^= hash >> 15;
		hash *= 2246822519u;
		hash ^= hash >> 13;
		return(hash);
	}

	inline constexpr unsigned int SEED = 2166136261u;

	/// One frame's digest of each part.
	struct Digests
	{
		unsigned int Value[COUNT] = {};

		/// The checksum that is exchanged and compared.
		unsigned int Combined(void) const
		{
			unsigned int hash = Value[UNITS];
			for (int part = CREDITS; part < COUNT; part++) {
				hash = Mix(hash, Value[part] + static_cast<unsigned int>(part));
			}
			return(hash);
		}

		/// Two bits of each part's digest: enough to tell, with no false naming, which parts differ.
		unsigned char Hint(void) const
		{
			unsigned int hint = 0;
			for (int part = 0; part < COUNT; part++) {
				hint |= (((Value[part] * 2654435761u) >> 30) & 3u) << (part * 2);
			}
			return(static_cast<unsigned char>(hint));
		}
	};

	/// The parts whose hints differ, one bit per part. A part that differs shows here with three chances in four,
	/// and a part that is equal never does, so a named part is always one that really differs.
	inline unsigned int Differing(unsigned char mine, unsigned char theirs)
	{
		unsigned int mask = 0;
		for (int part = 0; part < COUNT; part++) {
			if (((mine >> (part * 2)) & 3u) != ((theirs >> (part * 2)) & 3u)) {
				mask |= 1u << part;
			}
		}
		return(mask);
	}

	/// Names the parts in a mask, for example "credits, ore"; empty for none.
	inline void Describe(unsigned int mask, char * out, std::size_t size)
	{
		if (size == 0) {
			return;
		}
		out[0] = '\0';
		std::size_t used = 0;
		for (int part = 0; part < COUNT; part++) {
			if ((mask & (1u << part)) == 0) {
				continue;
			}
			int const wrote = std::snprintf(out + used, size - used, "%s%s", used != 0 ? ", " : "", Name(part));
			if (wrote < 0 || static_cast<std::size_t>(wrote) >= size - used) {
				break;
			}
			used += static_cast<std::size_t>(wrote);
		}
	}

	/// The parts that differ between two frames' digests, one bit per part, exact.
	inline unsigned int Differing(Digests const & a, Digests const & b)
	{
		unsigned int mask = 0;
		for (int part = 0; part < COUNT; part++) {
			if (a.Value[part] != b.Value[part]) {
				mask |= 1u << part;
			}
		}
		return(mask);
	}


	/*
	 * A digest of the map's Tiberium kept as SLICES slices of the cell array. Each frame recomputes the one slice
	 * that frame number picks and the digest folds all of them, so a change shows within SLICES frames at a cost of
	 * a slice of the map per frame (1/64 of it) instead of all of it. The slice depends only on the frame number, so
	 * every machine computes the same thing. The first step after a reset computes every slice.
	 */
	class OreDigest
	{
	public:
		static constexpr int SLICES = 64;

		/// Forgets everything; the next Step computes all slices. Called when a match or a load starts.
		void Reset(void) { Primed = false; LastFrame = -1; }

		/// Brings the digest up to the frame. cell_value(index) gives the packed Tiberium of a cell, zero for none.
		/// A frame stepped twice is computed once.
		template<typename CellValue>
		void Step(int frame, int cell_count, CellValue cell_value)
		{
			if (!Primed) {
				for (int slice = 0; slice < SLICES; slice++) {
					Compute_Slice(slice, cell_count, cell_value);
				}
				Primed = true;
			} else if (frame != LastFrame) {
				Compute_Slice(((frame % SLICES) + SLICES) % SLICES, cell_count, cell_value);
			}
			LastFrame = frame;
		}

		unsigned int Value(void) const
		{
			unsigned int hash = SEED;
			for (int slice = 0; slice < SLICES; slice++) {
				hash = Mix(hash, Slice[slice]);
			}
			return(hash);
		}

		/// Packs a cell's Tiberium type (0 to 255) and growth stage (0 to 255) into one non-zero value.
		static unsigned int Pack(int tiberium_type, int stage)
		{
			return(0x10000u | ((static_cast<unsigned int>(tiberium_type) & 0xFFu) << 8) | (static_cast<unsigned int>(stage) & 0xFFu));
		}

	private:
		template<typename CellValue>
		void Compute_Slice(int slice, int cell_count, CellValue cell_value)
		{
			int const first = static_cast<int>(static_cast<long long>(cell_count) * slice / SLICES);
			int const last = static_cast<int>(static_cast<long long>(cell_count) * (slice + 1) / SLICES);
			unsigned int hash = SEED;
			for (int index = first; index < last; index++) {
				unsigned int const value = cell_value(index);
				if (value != 0) {
					hash = Mix(Mix(hash, static_cast<unsigned int>(index)), value);
				}
			}
			Slice[slice] = hash;
		}

		unsigned int Slice[SLICES] = {};
		bool Primed = false;
		int LastFrame = -1;
	};
}
