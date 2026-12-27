/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Does something the random map generator wants to put down shut the way between two pieces of land? The cells are a
// template, so a test can run it without the engine.

#include <cstddef>
#include <map>
#include <vector>


namespace RMGWay
{
	// A side with fewer cells than this may be shut in; it is a corner and not a piece of land.
	constexpr int POCKET = 60;

	// The way round is looked for within this many cells, not over the whole of a large map.
	constexpr int STRETCH = 20000;

	/// <summary>
	/// Can a unit still get from any side of these cells to every other that it reaches across them now, once they
	/// are closed?
	/// </summary>
	/// <param name="count">How many cells the map has; `index` gives each its own number below that.</param>
	/// <param name="inside">Is this cell on the map?</param>
	/// <param name="next">The neighbor of a cell in one of the eight directions.</param>
	/// <param name="step">Can a unit go from the one cell to the other beside it, as the map is now?</param>
	template<typename Place, typename Index, typename Inside, typename Next, typename Step>
	bool Is_Way_Round_Left(std::vector<Place> const & closed, int count, Index && index, Inside && inside, Next && next, Step && step)
	{
		enum : unsigned char { FREE = 0, CLOSED, RIM, SEEN, HERE };

		std::vector<unsigned char> state(count, FREE);
		auto mark = [&](Place const & cell) -> unsigned char & { return(state[index(cell)]); };
		std::vector<Place> cells;
		std::map<int, std::size_t> order;
		for (Place const & cell : closed) {
			if (inside(cell) && mark(cell) == FREE) {
				mark(cell) = CLOSED;
				order[index(cell)] = cells.size();
				cells.push_back(cell);
			}
		}

		std::vector<char> done(cells.size(), 0);
		for (std::size_t first = 0; first < cells.size(); first++) {
			if (done[first] || !step(cells[first], cells[first])) {
				continue;
			}

			// The sides that a body of closed cells joins today; only those must stay joined.
			std::vector<Place> body(1, cells[first]);
			std::vector<Place> rim;
			done[first] = 1;
			for (std::size_t at = 0; at < body.size(); at++) {
				for (int dir = 0; dir < 8; dir++) {
					Place const from = body[at];
					Place const to = next(from, dir);
					if (!inside(to) || !step(from, to)) {
						continue;
					}
					if (mark(to) == CLOSED) {
						std::size_t const number = order[index(to)];
						if (!done[number]) {
							done[number] = 1;
							body.push_back(to);
						}
					} else if (mark(to) == FREE) {
						mark(to) = RIM;
						rim.push_back(to);
					}
				}
			}

			int sides = 0;
			int left = (int)rim.size();
			std::vector<Place> seen;
			for (Place const & start : rim) {
				if (mark(start) != RIM) {
					continue;
				}
				std::size_t const begin = seen.size();
				bool joined = false;
				mark(start) = HERE;
				left--;
				seen.push_back(start);
				// The first side is done once it has met all the others. A later one is followed until it is seen to be no pocket.
				for (std::size_t at = begin; at < seen.size() && !joined && (int)(seen.size() - begin) < STRETCH; at++) {
					if (left == 0 && (begin == 0 || (int)(seen.size() - begin) >= POCKET)) {
						break;
					}
					for (int dir = 0; dir < 8; dir++) {
						Place const from = seen[at];
						Place const to = next(from, dir);
						if (!inside(to) || mark(to) == CLOSED || mark(to) == HERE || !step(from, to)) {
							continue;
						}
						if (mark(to) == SEEN) {
							joined = true;
							continue;
						}
						left -= mark(to) == RIM ? 1 : 0;
						mark(to) = HERE;
						seen.push_back(to);
					}
				}
				for (std::size_t at = begin; at < seen.size(); at++) {
					mark(seen[at]) = SEEN;
				}
				sides += !joined && (int)(seen.size() - begin) >= POCKET ? 1 : 0;
				if (sides > 1) {
					return(false);
				}
			}
			for (Place const & cell : seen) {
				mark(cell) = FREE;
			}
		}
		return(true);
	}
}
