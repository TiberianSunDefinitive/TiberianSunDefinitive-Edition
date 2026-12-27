/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Deterministic contour-ordered cliff variant anti-repetition and straight-piece
// cadence selection for MapClass::Place_Cliff. Pure integer logic with no engine
// dependencies so unit tests exercise the exact rules the generator uses.

#pragma once

#include <cstddef>

namespace RMGCliffTile
{
	// Per-cell cliff stretch classification written by RMGTopo before Build_All_Cliffs.
	enum class StretchKind : unsigned char
	{
		PLAIN = 0,
		FEATURE = 1,
		SHEER = 2
	};

	// 1-indexed cliff variants matching MapClass::Place_Cliff and CliffVariantOffsets[variant - 1].
	// CLIFF03/04 share the exact 2x3 footprint/anchor of CLIFF01 (RMGSlopes::SHAPES[0/2/3] = {2, 3, 0x09, 0x24}).
	// CLIFF19/20 share the exact 3x2 footprint/anchor of CLIFF21 (RMGSlopes::SHAPES[18/19/20] = {3, 2, 0x11, 0x22}).
	constexpr int CLIFF01_SHEER_POOL[3] = {1, 3, 4};
	constexpr int CLIFF01_PLAIN_POOL[1] = {1};
	constexpr int CLIFF21_SHEER_POOL[3] = {19, 20, 21};
	constexpr int CLIFF21_PLAIN_POOL[1] = {21};

	constexpr int NORTH_TWO_POOL[3] = {5, 6, 7};
	constexpr int NORTH_ONE = 8;
	constexpr int WEST_TWO_POOL[3] = {15, 16, 17};
	constexpr int WEST_ONE = 18;
	constexpr int SOUTH_TWO_POOL[3] = {23, 24, 25};
	constexpr int SOUTH_ONE = 26;
	constexpr int EAST_TWO_POOL[3] = {35, 36, 37};
	constexpr int EAST_ONE = 38;

	constexpr int IN_NW_POOL[3] = {9, 10, 11};
	constexpr int OUT_NW_POOL[3] = {12, 13, 14};
	constexpr int OUT_SE_POOL[2] = {29, 30};

	/*
	 * Deterministic sliding-window picker (prev1, prev2) that prevents adjacent
	 * variant repeats for pool size >= 2, prevents repeats within 2 steps for
	 * pool size >= 3, and mixes 2-cell and 1-cell straight cliff pieces in an
	 * irregular cadence (2-1-2-2-1 rather than 2-2-2-2).
	 */
	class HistoryPicker
	{
	public:
		int Prev1 = -1;
		int Prev2 = -1;
		int TwosInRun = 0;
		int TargetTwos = 0;
		int LastSpan = 0;

		void Reset(void)
		{
			Prev1 = -1;
			Prev2 = -1;
			TwosInRun = 0;
			TargetTwos = 0;
			LastSpan = 0;
		}

		// Syncs the sliding window and cadence state from already-placed upstream cliff cells on the same contour.
		void Seed_Contour(int prev1, int prev2, int last_span, int twos_in_run)
		{
			Prev1 = prev1;
			Prev2 = prev2;
			LastSpan = last_span;
			TwosInRun = twos_in_run;
			TargetTwos = 0;
		}

		// Picks an index in [0, count - 1], forbidding Prev1 when count >= 2 and both Prev1 and Prev2 when count >= 3.
		template<class Roll>
		int Pick_Index(int count, Roll && roll)
		{
			if (count <= 0) {
				return(-1);
			}
			if (count == 1) {
				Prev2 = Prev1;
				Prev1 = 0;
				return(0);
			}

			bool const forbid_two = count >= 3;
			int eligible = 0;
			for (int i = 0; i < count; i++) {
				if (i != Prev1 && (!forbid_two || i != Prev2)) {
					eligible++;
				}
			}

			int choice = 0;
			if (eligible > 0) {
				int target = eligible == 1 ? 0 : roll(0, eligible - 1);
				for (int i = 0; i < count; i++) {
					if (i != Prev1 && (!forbid_two || i != Prev2)) {
						if (target == 0) {
							choice = i;
							break;
						}
						target--;
					}
				}
			} else {
				choice = roll(0, count - 1);
			}

			Prev2 = Prev1;
			Prev1 = choice;
			return(choice);
		}

		// Picks a variant ID from pool[0..count-1], forbidding Prev1 when count >= 2 and both Prev1 and Prev2 when count >= 3.
		template<class Roll>
		int Pick_Variant(int const * pool, int count, Roll && roll)
		{
			if (pool == nullptr || count <= 0) {
				return(-1);
			}
			if (count == 1) {
				Prev2 = Prev1;
				Prev1 = pool[0];
				return(pool[0]);
			}

			auto pick_with_rule = [&](bool forbid_prev1, bool forbid_prev2, int & out_variant) -> bool {
				int eligible = 0;
				for (int i = 0; i < count; i++) {
					if ((!forbid_prev1 || pool[i] != Prev1) && (!forbid_prev2 || pool[i] != Prev2)) {
						eligible++;
					}
				}
				if (eligible <= 0) {
					return(false);
				}
				int target = eligible == 1 ? 0 : roll(0, eligible - 1);
				for (int i = 0; i < count; i++) {
					if ((!forbid_prev1 || pool[i] != Prev1) && (!forbid_prev2 || pool[i] != Prev2)) {
						if (target == 0) {
							out_variant = pool[i];
							return(true);
						}
						target--;
					}
				}
				return(false);
			};

			int chosen = pool[0];
			if (!pick_with_rule(true, count >= 3, chosen)) {
				if (!pick_with_rule(true, false, chosen)) {
					chosen = pool[roll(0, count - 1)];
				}
			}

			Prev2 = Prev1;
			Prev1 = chosen;
			return(chosen);
		}

		// Returns 1 or 2 for the next straight cliff piece span, producing an irregular mix
		// of 2-1 and 2-2-1 runs without consecutive 1-cell pieces or monotonous 2-2-2-2 walls.
		template<class Roll>
		int Pick_Straight_Span(Roll && roll)
		{
			if (LastSpan == 1) {
				LastSpan = 2;
				TwosInRun = 1;
				if (TargetTwos <= 0) {
					TargetTwos = roll(1, 2);
				}
				return(2);
			}
			if (TargetTwos <= 0) {
				TargetTwos = roll(1, 2);
			}
			if (TwosInRun < TargetTwos) {
				LastSpan = 2;
				TwosInRun++;
				return(2);
			}
			LastSpan = 1;
			TwosInRun = 0;
			TargetTwos = roll(1, 2);
			return(1);
		}
	};

	// Chooses a 2x3 CLIFF01-family variant: unlocked {1, 3, 4} on sheer stretches, plain {1} on feature stretches.
	template<class Roll>
	inline int Pick_Cliff01(HistoryPicker & picker, bool is_sheer, Roll && roll)
	{
		if (is_sheer) {
			return(picker.Pick_Variant(CLIFF01_SHEER_POOL, 3, roll));
		}
		return(picker.Pick_Variant(CLIFF01_PLAIN_POOL, 1, roll));
	}

	// Chooses a 3x2 CLIFF21-family variant: unlocked {19, 20, 21} on sheer stretches, plain {21} on feature stretches.
	template<class Roll>
	inline int Pick_Cliff21(HistoryPicker & picker, bool is_sheer, Roll && roll)
	{
		if (is_sheer) {
			return(picker.Pick_Variant(CLIFF21_SHEER_POOL, 3, roll));
		}
		return(picker.Pick_Variant(CLIFF21_PLAIN_POOL, 1, roll));
	}

	// Chooses a straight cliff variant, mixing 2-cell pool and 1-cell piece in irregular cadence when enabled.
	template<class Roll>
	inline int Pick_Straight(HistoryPicker & picker, int const (&two_pool)[3], int one_variant, bool mix_cadence, Roll && roll)
	{
		if (mix_cadence && picker.Pick_Straight_Span(roll) == 1) {
			return(one_variant);
		}
		return(picker.Pick_Variant(two_pool, 3, roll));
	}
}
