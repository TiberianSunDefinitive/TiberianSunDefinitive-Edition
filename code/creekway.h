/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgcreek.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>

class Cell;

// Which way the water runs in the creeks of a map, for their picture only. The motion map of a piece shows it from the
// first open side to the last, and into an end. A map stores no more than its tiles, so the way is found from how they
// meet: slopes, falls, mouths and springs give it, and everything else follows.

namespace CreekWay
{
	// What an end of a creek lies by. Water comes out at the foot of a rock and seeps away in a bog; elsewhere it may do either.
	enum class Place : signed char { ROCK = -1, GROUND, BOG };

	// A piece of a creek as a map holds it.
	struct Stretch
	{
		RMGCreek::Part Laid;
		Place By = Place::GROUND;
	};

	/*
	 * Finds the way of the water through all the pieces of a map. It runs to the nearest mouth; where it comes to none, to
	 * an end, or without one out where a piece meets nothing. Of several such places the one counts that most of the creek
	 * can run to, for nothing runs up a slope or a fall; then the one with the fewest meetings left by a wrong side, then
	 * one by a bog and last of all one at the foot of a rock, and then the one nearest to the viewer.
	 */
	class Net
	{
	public:
		explicit Net(std::vector<Stretch> const & pieces) :
			Pieces(pieces),
			Links(pieces.size()),
			Outs(pieces.size(), UNKNOWN)
		{
			std::map<std::tuple<int, int, int>, Link> gates;
			for (int n = 0; n < (int)Pieces.size(); n++) {
				for (int open = 0; open < Shape(n).Count; open++) {
					RMGCreek::Gate const gate = RMGCreek::Gate_At(Pieces[n].Laid, open);
					gates[{gate.X, gate.Y, gate.At}] = {n, open};
				}
			}
			for (int n = 0; n < (int)Pieces.size(); n++) {
				for (int open = 0; open < Shape(n).Count; open++) {
					RMGCreek::Gate const gate = RMGCreek::Across(RMGCreek::Gate_At(Pieces[n].Laid, open));
					auto const other = gates.find({gate.X, gate.Y, gate.At});
					Links[n].Next[open] = other != gates.end() ? other->second : Link();
				}
			}

			std::vector<Link> mouths;
			for (int n = 0; n < (int)Pieces.size(); n++) {
				if (Shape(n).Is == RMGCreek::Kind::MOUTH) mouths.push_back({n, 1});
			}
			Flow(mouths, Outs);
			for (std::vector<int> const & creek : Creeks()) {
				while (Settle(creek)) {}
			}
		}

		// Does the water in a piece run against its motion map?
		bool Is_Against(int piece) const
		{
			return(Outs[piece] == 0 && Shape(piece).Is != RMGCreek::Kind::SPRING);
		}

		// The open side its water leaves by: -1 in an end where it seeps away, -2 where nothing tells.
		int Way_Out(int piece) const { return(Outs[piece]); }

	private:
		static constexpr int NOWHERE = -1;
		static constexpr int UNKNOWN = -2;
		static constexpr int WRONG = 100000;		// what it costs to leave a meeting by another side than the last

		struct Link
		{
			int Piece = NOWHERE;
			int Open = NOWHERE;
		};
		struct Neighbors
		{
			Link Next[3];
		};

		RMGCreek::Piece const & Shape(int piece) const { return(RMGCreek::PIECES[Pieces[piece].Laid.Piece]); }

		// Can water leave a piece by this open side?
		bool Is_Exit(int piece, int open) const
		{
			return(open == 1 || !RMGCreek::Is_One_Way(Shape(piece).Is));
		}

		/*
		 * Lets the water of all the pieces whose way is not known run to these places, each by the shortest way. Returns how
		 * many can, and what their ways cost together.
		 */
		std::pair<int, long long> Flow(std::vector<Link> const & sinks, std::vector<int> & outs) const
		{
			using Place = std::tuple<int, int, int>;		// cost, piece, the side it leaves by
			std::priority_queue<Place, std::vector<Place>, std::greater<Place>> waiting;
			std::vector<int> const known = outs;
			std::vector<int> costs(Pieces.size(), INT_MAX);
			for (Link const & sink : sinks) {
				costs[sink.Piece] = 0;
				waiting.push({0, sink.Piece, sink.Open});
			}
			int reached = 0;
			long long all = 0;
			std::vector<unsigned char> is_done(Pieces.size(), 0);
			while (!waiting.empty()) {
				auto const [cost, piece, out] = waiting.top();
				waiting.pop();
				if (is_done[piece]) continue;
				is_done[piece] = 1;
				outs[piece] = out;
				reached++;
				all += cost;
				for (int in = 0; in < Shape(piece).Count; in++) {
					Link const & above = Links[piece].Next[in];
					if (in == out || (RMGCreek::Is_One_Way(Shape(piece).Is) && in != 0) || Shape(piece).Is == RMGCreek::Kind::SPRING) continue;
					if (above.Piece == NOWHERE || is_done[above.Piece] || known[above.Piece] != UNKNOWN || !Is_Exit(above.Piece, above.Open)) continue;
					int const more = cost + 1 + (Shape(above.Piece).Is == RMGCreek::Kind::MEET && above.Open != 2 ? WRONG : 0);
					if (more < costs[above.Piece]) {
						costs[above.Piece] = more;
						waiting.push({more, above.Piece, above.Open});
					}
				}
			}
			return(std::pair(reached, all));
		}

		// The pieces that hang together, creek by creek.
		std::vector<std::vector<int>> Creeks(void) const
		{
			std::vector<std::vector<int>> creeks;
			std::vector<unsigned char> is_taken(Pieces.size(), 0);
			for (int n = 0; n < (int)Pieces.size(); n++) {
				if (is_taken[n]) continue;
				is_taken[n] = 1;
				std::vector<int> creek(1, n);
				for (std::size_t k = 0; k < creek.size(); k++) {
					for (Link const & next : Links[creek[k]].Next) {
						if (next.Piece != NOWHERE && !is_taken[next.Piece]) {
							is_taken[next.Piece] = 1;
							creek.push_back(next.Piece);
						}
					}
				}
				creeks.push_back(creek);
			}
			return(creeks);
		}

		// Lets what is left of a creek run to the best place it has. False when nothing is left, or no such place.
		bool Settle(std::vector<int> const & creek)
		{
			std::vector<Link> sinks[2];		// ends, and open sides that meet nothing
			for (int const piece : creek) {
				if (Outs[piece] != UNKNOWN) continue;
				if (Shape(piece).Is == RMGCreek::Kind::END) {
					sinks[0].push_back({piece, NOWHERE});
				}
				for (int open = 0; open < Shape(piece).Count; open++) {
					if (Shape(piece).Count > 1 && Links[piece].Next[open].Piece == NOWHERE && Is_Exit(piece, open)) {
						sinks[1].push_back({piece, open});
					}
				}
			}
			for (std::vector<Link> const & kind : sinks) {
				using Worth = std::tuple<int, long long, Place, int, int, int>;
				std::vector<int> best;
				Worth best_worth;
				for (Link const & sink : kind) {
					std::vector<int> outs = Outs;
					auto const [reached, cost] = Flow({sink}, outs);
					RMGCreek::Part const & at = Pieces[sink.Piece].Laid;
					Worth const worth(reached, -(cost / WRONG), Pieces[sink.Piece].By, at.X + at.Y, at.X, sink.Open);
					if (best.empty() || worth > best_worth) {
						best_worth = worth;
						best = outs;
					}
				}
				if (!best.empty()) {
					Outs = best;
					return(true);
				}
			}
			return(false);
		}

		std::vector<Stretch> const & Pieces;
		std::vector<Neighbors> Links;
		std::vector<int> Outs;
	};


	// Finds the ways on the map in use. To be called when there is another one: read, generated or loaded.
	void Look_At_Map(void);

	// Does the water in this cell run against the motion map of its tile? For the picture; nothing a match goes by asks this.
	bool Against(Cell const & cell);
}
