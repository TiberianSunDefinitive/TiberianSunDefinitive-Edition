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
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

/*
 * The ground round Tiberium in a theatre whose ground is made of sheets (presentation only; tests/groundgrowth). Where Tiberium stands the sheet
 * of the growth comes through, and the ground has some of the crystals' light. A cell's strength goes by its crop, follows the map over a second
 * or two and is softened over a cell, so it dies out one cell beyond the field. Green and blue stay apart: the growth takes the colour of the
 * crystals on it (ground_sheets.sh Sheet_Growth).
 */
struct GrowthLook
{
	static constexpr float BARE = 0.55f;			// The strength of a cell with the smallest crop ...
	static constexpr float STAGE = 0.05f;			// ... and what each further stage adds.
	static constexpr int STAGE_LAST = 11;
	static constexpr float STRENGTH_MAX = BARE + STAGE * float(STAGE_LAST);
	static constexpr float SPREAD = 0.35f;			// The least strength of a cell beside a stronger one, as a share of that one's.
	static constexpr float NEIGHBOR = 0.2f;			// What a softened cell takes from each neighbour along an axis.
	static constexpr float EASE_SECONDS = 0.5f;		// A change is all but over after three of these.
	static constexpr float STEP_SECONDS = 0.05f;	// The cells move on this often.
	static constexpr int ROWS_PER_FRAME = 2;		// Rows of the map checked for a changed crop each frame. Where Tiberium comes or goes a row is read at once.

	static constexpr float SHARE = 0.62f;			// The most of the ground the growth takes ...
	static constexpr float FROM = 0.12f;			// ... the strength where it begins ...
	static constexpr float FULL = 0.95f;			// ... and the one where it takes the most.
	static constexpr float RAGGED = 0.5f;			// Slow noise on the strength, so its border is ragged ...
	static constexpr float WAVE = 2.4f;				// ... and the noise's waves in cells.
	static constexpr float BLUE_FROM = 0.12f;		// On blue Tiberium: how far the sheet's green may lie over its blue before it turns,
	static constexpr float BLUE_R = -0.8f, BLUE_G = -0.4f, BLUE_B = 0.6f;	// what each colour gets of the rest, the deep blue of the crystals,
	static constexpr float BLUE_GREY = 0.85f;		// and how much of its colour the whole growth loses there: its moss is grey earth under them.
	static constexpr float GREEN_DULL = 0.85f;		// On green Tiberium: how far the whole growth goes over to earth, so that the crystals are the greener.

	static constexpr float WEB = 0.55f;				// What the web in the growth keeps of its brightness by day, so that the crystals on it are brighter,
	static constexpr float WEB_NIGHT = 0.30f;		// at full night, when the haze lies on it too,
	static constexpr float WEB_GLOW = 0.25f;		// and of its glow then.
	static constexpr float LIGHT_DAY = 0.15f;		// The crystals' light on the ground at strength 1, by day ...
	static constexpr float LIGHT = 0.20f;			// ... and at full night: colour x (1 + gain) + more, by the kind.
	static constexpr float GAIN[2][3] = { { 0.62f, 1.02f, 0.42f }, { 0.35f, 0.75f, 1.25f } };
	static constexpr float MORE[2][3] = { { 0.05f, 0.13f, 0.02f }, { 0.00f, 0.05f, 0.13f } };
};


class GroundGrowth
{
	public:
		enum Kind { GREEN, BLUE, KIND_COUNT };

		/// The strength of a cell by the stage of its crop.
		static float Strength_Of(int stage)
		{
			return GrowthLook::BARE + GrowthLook::STAGE * float(std::clamp(stage, 0, GrowthLook::STAGE_LAST));
		}

		/// Size x size cells without any growth.
		void Reset(int size)
		{
			Size = size;
			Pitch = size + 2 * RIM;
			for (int k = 0; k < KIND_COUNT; ++k) {
				Goal[k].assign(size_t(size) * size_t(size), uint8_t(0));
				Now[k].assign(size_t(Pitch) * size_t(Pitch), uint16_t(0));
			}
			Texels.assign(size_t(size) * size_t(size) * 4u, uint8_t(0));
			Moves.assign(size_t(size), Run());
			Stale.assign(size_t(size), Run());
			Spread.assign(size_t(Pitch) * 3u, 0);
			First = 0;
			Last = size - 1;
		}

		int Dimension(void) const { return Size; }

		/// Where a cell goes from now on (strength 0: nothing grows there).
		void Set_Cell(int x, int y, Kind kind, float strength)
		{
			size_t const at = size_t(x) + size_t(y) * size_t(Size);
			for (int k = 0; k < KIND_COUNT; ++k) {
				uint8_t const goal = (k == kind) ? uint8_t(std::clamp(strength / GrowthLook::STRENGTH_MAX, 0.0f, 1.0f) * 255.0f + 0.5f) : uint8_t(0);
				if (Goal[k][at] != goal) {
					Goal[k][at] = goal;
					Moves[size_t(y)].Take(x, x);
				}
			}
		}

		/// Every cell is where it goes, at once.
		void Settle(void) { Move(1.0f); }

		/// Moves the cells on by so many seconds.
		void Ease(float seconds) { Move(1.0f - std::exp(-std::max(seconds, 0.0f) / GrowthLook::EASE_SECONDS)); }

		/// The rows of the field that changed since the last call; false when none did.
		bool Take_Rows(int & first, int & last)
		{
			if (Last < First) {
				return false;
			}
			first = First;
			last = Last;
			First = Size;
			Last = -1;
			return true;
		}

		/// Row y of the field, four bytes a cell: the softened strengths of green and of blue, 255 for STRENGTH_MAX, then two of 0.
		uint8_t const * Row(int y) const { return &Texels[size_t(y) * size_t(Size) * 4u]; }

	private:
		static constexpr int FINE = 256;				// Steps of Now to one of Goal.
		static constexpr int RIM = 2;					// Empty cells round the map in Now, as far as a cell reaches.

		/// Cells of a row, from the first to the last of them.
		struct Run
		{
			int From = INT_MAX;
			int To = -1;

			bool Is_Empty(void) const { return To < From; }
			void Take(int from, int to)
			{
				From = std::min(From, from);
				To = std::max(To, to);
			}
		};

		int Size = 0;
		int Pitch = 0;
		std::vector<uint8_t> Goal[KIND_COUNT];
		std::vector<uint16_t> Now[KIND_COUNT];
		std::vector<uint8_t> Texels;
		std::vector<Run> Moves;							// The cells of each row that are not where they go,
		std::vector<Run> Stale;							// and those to be softened again.
		std::vector<int> Spread;						// Three rows, while one is softened.
		int First = 0;
		int Last = -1;

		void Move(float share)
		{
			for (int y = 0; y < Size; ++y) {
				Run const moving = Moves[size_t(y)];
				if (moving.Is_Empty()) {
					continue;
				}
				Run left;
				for (int k = 0; k < KIND_COUNT; ++k) {
					uint8_t const * const goals = &Goal[k][size_t(y) * size_t(Size)];
					uint16_t * const now = &Now[k][size_t(RIM) + size_t(y + RIM) * size_t(Pitch)];
					for (int x = moving.From; x <= moving.To; ++x) {
						int const goal = int(goals[x]) * FINE;
						int const way = goal - int(now[x]);
						bool const there = std::abs(way) <= FINE || share >= 1.0f;
						now[x] = uint16_t(there ? goal : int(now[x]) + int(float(way) * share));
						if (!there) {
							left.Take(x, x);
						}
					}
				}
				Moves[size_t(y)] = left;
				for (int r = std::max(y - RIM, 0); r <= std::min(y + RIM, Size - 1); ++r) {
					Stale[size_t(r)].Take(std::max(moving.From - RIM, 0), std::min(moving.To + RIM, Size - 1));
				}
			}
			for (int y = 0; y < Size; ++y) {
				if (!Stale[size_t(y)].Is_Empty()) {
					Soften(y, Stale[size_t(y)]);
					Stale[size_t(y)] = Run();
					First = std::min(First, y);
					Last = std::max(Last, y);
				}
			}
		}

		void Soften(int y, Run const & cells)
		{
			static constexpr int LENT = int(GrowthLook::SPREAD * 256.0f + 0.5f);
			static constexpr int SIDE = int(GrowthLook::NEIGHBOR * 256.0f + 0.5f);
			static constexpr int OWN = 256 - 2 * SIDE;
			uint8_t * const out = &Texels[size_t(y) * size_t(Size) * 4u];
			for (int k = 0; k < KIND_COUNT; ++k) {
				// The strengths of this row and of those beside it, each no less than what the strongest neighbour lends.
				for (int r = 0; r < 3; ++r) {
					uint16_t const * const now = &Now[k][size_t(y + r - 1 + RIM) * size_t(Pitch)];
					int * const to = &Spread[size_t(r) * size_t(Pitch)];
					for (int i = cells.From + RIM - 1; i <= cells.To + RIM + 1; ++i) {
						int const most = std::max(std::max(int(now[i - 1]), int(now[i + 1])), std::max(int(now[i - Pitch]), int(now[i + Pitch])));
						to[i] = std::max(int(now[i]), (most * LENT) >> 8);
					}
				}
				int const * const above = &Spread[0];
				int const * const here = &Spread[size_t(Pitch)];
				int const * const below = &Spread[size_t(Pitch) * 2u];
				auto const across = [above, here, below](int i) { return (SIDE * (above[i] + below[i]) + OWN * here[i]) >> 8; };
				for (int x = cells.From; x <= cells.To; ++x) {
					int const i = x + RIM;
					out[x * 4 + k] = uint8_t((SIDE * (across(i - 1) + across(i + 1)) + OWN * across(i) + 32768) >> 16);
				}
			}
		}
};
