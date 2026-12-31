/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgshorefit.h"

#include <algorithm>
#include <array>
#include <utility>

// Mends a finished shore where two pieces lie side by side that do not belong together: a cell or two beside the cut get another
// cell of the shore set, one that fits all its neighbors.
//
// No random numbers are drawn, and the order is fixed, so every machine mends alike.

namespace RMGShoreFit
{
	// A cell counts by how far its edges are off, the wide gaps more than the narrow ones.
	constexpr int Strain(int gap)
	{
		return(gap >= CUT ? 100 + gap * gap : gap * gap);
	}


	// Everything that may lie on a cell of a shore.
	inline std::vector<Spot> const & Choices(void)
	{
		static std::vector<Spot> const _choices = [] {
			std::vector<Spot> choices;
			choices.push_back({OPEN_LAND, 0});
			choices.push_back({OPEN_WATER, 0});
			for (int piece = 0; piece < PIECES; piece++) {
				for (int cell = 0; cell < SHORES[piece].Width * SHORES[piece].Height; cell++) {
					choices.push_back({(signed char)piece, (signed char)cell});
				}
			}
			return(choices);
		}();
		return(_choices);
	}


	template<class Look>
	int Strain_At(int x, int y, Spot const & spot, Look && look, int skip = -1)
	{
		int strain = 0;
		for (int side = 0; side < SIDES; side++) {
			if (side != skip) {
				strain += Strain(Gap(spot, look(x + STEP_X[side], y + STEP_Y[side]), side));
			}
		}
		return(strain);
	}


	/*
	 * Mends the cuts of an area and returns how many are left. Look(x, y) gives a Spot, Set(x, y, spot) lays one, May(x, y) says
	 * whether a cell may be changed. Set is called for changed cells only.
	 */
	template<class Look, class Set, class May>
	int Mend(int left, int top, int width, int height, Look && look, Set && set, May && may)
	{
		int const ROUNDS = 4;
		int const KEEP = 24;		// so many of the best cells beside a cut are tried with each other

		std::vector<Cut> cuts = Cuts_In(left, top, width, height, look);
		for (int round = 0; round < ROUNDS && !cuts.empty(); round++) {
			bool is_changed = false;
			for (Cut const & cut : cuts) {
				struct End
				{
					int X;
					int Y;
					int Side;
					Spot Now;
					std::vector<std::pair<int, Spot>> Best;
				};
				std::array<End, 2> ends;
				ends[0] = {cut.X, cut.Y, cut.Side, look(cut.X, cut.Y), {}};
				ends[1] = {cut.X + STEP_X[cut.Side], cut.Y + STEP_Y[cut.Side], cut.Side ^ 2, {}, {}};
				ends[1].Now = look(ends[1].X, ends[1].Y);
				if (Gap(ends[0].Now, ends[1].Now, cut.Side) < CUT) {
					continue;		// went away with another one
				}

				for (End & end : ends) {
					end.Best.push_back({Strain_At(end.X, end.Y, end.Now, look, end.Side), end.Now});
					if (!may(end.X, end.Y)) {
						continue;
					}
					for (Spot const & choice : Choices()) {
						if (!(choice == end.Now)) {
							end.Best.push_back({Strain_At(end.X, end.Y, choice, look, end.Side), choice});
						}
					}
					std::stable_sort(end.Best.begin() + 1, end.Best.end(), [](auto const & a, auto const & b) { return(a.first < b.first); });
					if ((int)end.Best.size() > KEEP) {
						end.Best.resize(KEEP);
					}
				}

				int const now = ends[0].Best[0].first + ends[1].Best[0].first + Strain(Gap(ends[0].Now, ends[1].Now, cut.Side));
				int best = now;
				int first = 0;
				int second = 0;
				for (int a = 0; a < (int)ends[0].Best.size(); a++) {
					for (int b = 0; b < (int)ends[1].Best.size(); b++) {
						int const CHANGED = 4;		// what is there stays unless the other is better by this much
						int const strain = ends[0].Best[a].first + ends[1].Best[b].first + (a != 0 ? CHANGED : 0) + (b != 0 ? CHANGED : 0)
							+ Strain(Gap(ends[0].Best[a].second, ends[1].Best[b].second, cut.Side));
						if (strain < best) {
							best = strain;
							first = a;
							second = b;
						}
					}
				}
				if (first != 0) {
					set(ends[0].X, ends[0].Y, ends[0].Best[first].second);
				}
				if (second != 0) {
					set(ends[1].X, ends[1].Y, ends[1].Best[second].second);
				}
				is_changed |= (first != 0 || second != 0);
			}
			cuts = Cuts_In(left, top, width, height, look);
			if (!is_changed) {
				break;
			}
		}
		return((int)cuts.size());
	}
}
