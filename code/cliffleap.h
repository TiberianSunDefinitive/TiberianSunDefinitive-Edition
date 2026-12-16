/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Cliff leaps for unit types with CliffLeap=yes: where a leap may be made, which movement zones the leaps join,
// which leap a route takes next, and the arc of the leap. Everything here is whole numbers in a fixed order, so
// every machine of a network game gets the same links, zones, routes and positions.
//
// A link joins a low cell to a high cell 2 or more levels up, across at most SPAN_MAX cells along one of the eight
// directions, where the cells in between are not open ground at the low level (the cliff face). A link is stored
// once, from its low end. A type that leaps both ways (CliffLeap=both) uses it up and down, and the zones it joins
// are one symmetric set (union-find). A type that only drops (CliffLeap=down) uses it from the high end only, so
// the zones it joins form a one-way graph: Reach answers "can a unit get from this zone to that one by drops",
// and a unit at the foot of a cliff never counts the top as reachable. The map builds the links once, when a type
// that leaps first asks (MapClass, mapleap.cpp).

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace CliffLeap
{
	constexpr int SPAN_MAX = 4;		// cells from the low cell to the high cell
	constexpr int LEVELS_MIN = 2;	// a smaller step is a ramp the zones already join
	constexpr int LEVELS_MAX = 8;	// the most a type may ask for (CliffLeapLevels=)
	constexpr int TICKS_MIN = 12;
	constexpr int TICKS_MAX = 45;
	constexpr int LEPTONS_PER_TICK = 32;

	// The eight directions in the order the scan tries them (N, NE, E, SE, S, SW, W, NW).
	constexpr int DirX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
	constexpr int DirY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

	struct Link
	{
		int LowX, LowY;
		int HighX, HighY;
		int Levels;
		int Dir;
		int Span;
	};

	struct OutEdge
	{
		int ToX;
		int ToY;
		int Levels;
		int Span;
		int Dir;
		bool Rising;
	};

	// Builds a deterministic CSR table of outgoing directed leap edges indexed by (y * stride + x).
	inline void Build_Cell_Index(int stride, std::vector<Link> const & links, std::vector<int> & offsets, std::vector<OutEdge> & edges)
	{
		edges.clear();
		offsets.assign(stride > 0 ? (size_t(stride) * size_t(stride) + 1) : 1, 0);
		if (stride <= 0 || links.empty()) {
			return;
		}
		auto valid_cell = [&](int x, int y) {
			return(x >= 0 && y >= 0 && x < stride && y < stride);
		};
		for (Link const & link : links) {
			if (valid_cell(link.HighX, link.HighY)) {
				offsets[size_t(link.HighY * stride + link.HighX + 1)]++;
			}
			if (valid_cell(link.LowX, link.LowY)) {
				offsets[size_t(link.LowY * stride + link.LowX + 1)]++;
			}
		}
		for (size_t i = 1; i < offsets.size(); i++) {
			offsets[i] += offsets[i - 1];
		}
		edges.resize(size_t(offsets.back()));
		std::vector<int> cursor(offsets.begin(), offsets.end() - 1);
		for (Link const & link : links) {
			if (valid_cell(link.HighX, link.HighY)) {
				int const slot = cursor[size_t(link.HighY * stride + link.HighX)]++;
				edges[size_t(slot)] = OutEdge{link.LowX, link.LowY, link.Levels, link.Span, (link.Dir + 4) & 7, false};
			}
			if (valid_cell(link.LowX, link.LowY)) {
				int const slot = cursor[size_t(link.LowY * stride + link.LowX)]++;
				edges[size_t(slot)] = OutEdge{link.HighX, link.HighY, link.Levels, link.Span, link.Dir, true};
			}
		}
	}

	// What the scan needs to know about one cell.
	struct Probe
	{
		bool Inside;	// on the map
		bool Landing;	// open land a vehicle may stand on: no water, bridge, tube or blockage
		int Height;		// in levels
	};

	// Which way a type may leap.
	enum Mode
	{
		MODE_NONE = 0,	// no leaps (the default)
		MODE_DOWN = 1,	// only from the high end of a link to its low end (a drop)
		MODE_BOTH = 2,	// up and down
	};

	// Reads CliffLeap= (no, down, both, or a yes/no value) and CliffLeapUp= (up: -1 when the key is absent, else
	// 0 or 1). "yes" leaps both ways unless CliffLeapUp=no; "down" and "both" ignore CliffLeapUp=.
	inline Mode Parse_Mode(char const * text, int up)
	{
		if (text == nullptr) return(MODE_NONE);
		while (*text == ' ' || *text == '\t') text++;
		char word[8] = {};
		int length = 0;
		while (text[length] != '\0' && text[length] != ' ' && text[length] != '\t' && text[length] != ';' && length < 7) {
			char c = text[length];
			word[length] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
			length++;
		}
		auto is = [&](char const * name) {
			int index = 0;
			while (name[index] != '\0' && word[index] == name[index]) index++;
			return(name[index] == '\0' && word[index] == '\0');
		};
		if (is("down")) return(MODE_DOWN);
		if (is("both")) return(MODE_BOTH);
		if (is("yes") || is("y") || is("true") || is("t") || is("1")) return(up == 0 ? MODE_DOWN : MODE_BOTH);
		return(MODE_NONE);
	}

	// Clamps a type's CliffLeapLevels= to what a leap may span; 0 means the type does not leap.
	constexpr int Clamp_Levels(int levels)
	{
		if (levels < LEVELS_MIN) return(0);
		return(levels > LEVELS_MAX ? LEVELS_MAX : levels);
	}

	// Scans every cell in row order and each of its eight directions in order, and adds a link from each low cell
	// to the nearest high cell in that direction. probe(x, y) returns a Probe.
	template<typename ProbeFn>
	void Find_Links(int width, int height, int max_levels, ProbeFn const & probe, std::vector<Link> & out)
	{
		max_levels = Clamp_Levels(max_levels);
		if (max_levels == 0) {
			return;
		}
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				Probe const low = probe(x, y);
				if (!low.Inside || !low.Landing) {
					continue;
				}
				for (int dir = 0; dir < 8; dir++) {
					for (int span = 1; span <= SPAN_MAX; span++) {
						int const hx = x + DirX[dir] * span;
						int const hy = y + DirY[dir] * span;
						Probe const high = probe(hx, hy);
						if (!high.Inside) {
							break;
						}
						if (!high.Landing) {
							continue;
						}
						int const levels = high.Height - low.Height;
						if (levels >= LEVELS_MIN && levels <= max_levels) {
							out.push_back(Link{x, y, hx, hy, levels, dir, span});
						}
						break;
					}
				}
			}
		}
	}

	// Union-find over node numbers; the smaller root always wins, so the result does not depend on the order of
	// the unions.
	class Joiner
	{
		public:
			explicit Joiner(int count) : Parent(count > 0 ? count : 0)
			{
				for (int index = 0; index < (int)Parent.size(); index++) {
					Parent[index] = index;
				}
			}

			int Root(int node)
			{
				if (node < 0 || node >= (int)Parent.size()) {
					return(-1);
				}
				while (Parent[node] != node) {
					Parent[node] = Parent[Parent[node]];
					node = Parent[node];
				}
				return(node);
			}

			void Join(int a, int b)
			{
				int ra = Root(a);
				int rb = Root(b);
				if (ra < 0 || rb < 0 || ra == rb) {
					return;
				}
				if (ra < rb) {
					Parent[rb] = ra;
				} else {
					Parent[ra] = rb;
				}
			}

		private:
			std::vector<int> Parent;
	};

	// The node after start on a shortest route (fewest leaps) from start to goal, or -1. Undirected edges are used
	// both ways; directed ones only from first to second. Neighbours are taken in edge order and the queue is first
	// in, first out, so the answer is fixed.
	inline int First_Hop(int node_count, std::vector<std::pair<int, int>> const & edges, int start, int goal, bool directed = false)
	{
		if (start < 0 || goal < 0 || start >= node_count || goal >= node_count || start == goal) {
			return(-1);
		}
		std::vector<int> head(node_count, -1);
		std::vector<int> next(edges.size() * 2, -1);
		std::vector<int> to(edges.size() * 2, -1);
		int slot = 0;
		// Inserted in reverse so that walking a node's list gives its edges in edge order.
		for (int index = (int)edges.size() - 1; index >= 0; index--) {
			int const a = edges[index].first;
			int const b = edges[index].second;
			if (a < 0 || b < 0 || a >= node_count || b >= node_count || a == b) {
				continue;
			}
			to[slot] = b; next[slot] = head[a]; head[a] = slot++;
			if (!directed) {
				to[slot] = a; next[slot] = head[b]; head[b] = slot++;
			}
		}
		std::vector<int> from(node_count, -2);
		std::vector<int> queue;
		queue.reserve(node_count);
		queue.push_back(start);
		from[start] = -1;
		for (size_t at = 0; at < queue.size(); at++) {
			int const node = queue[at];
			if (node == goal) {
				break;
			}
			for (int edge = head[node]; edge != -1; edge = next[edge]) {
				int const other = to[edge];
				if (from[other] == -2) {
					from[other] = node;
					queue.push_back(other);
				}
			}
		}
		if (from[goal] == -2) {
			return(-1);
		}
		int node = goal;
		while (from[node] != start) {
			node = from[node];
		}
		return(node);
	}

	// Which nodes reach which over one-way edges (a drop from the first node to the second). Only nodes that touch
	// an edge are indexed, so the table stays small (a few cliffs join a few zones); a node reaches itself.
	class Reach
	{
		public:
			Reach(void) = default;

			Reach(int node_count, std::vector<std::pair<int, int>> const & edges)
			{
				Index.assign(node_count > 0 ? node_count : 0, -1);
				for (std::pair<int, int> const & edge : edges) {
					for (int node : {edge.first, edge.second}) {
						if (node >= 0 && node < (int)Index.size() && Index[node] < 0) {
							Index[node] = Count++;
						}
					}
				}
				std::vector<std::vector<int>> out(Count);
				for (std::pair<int, int> const & edge : edges) {
					if (edge.first < 0 || edge.second < 0 || edge.first >= (int)Index.size() || edge.second >= (int)Index.size()) continue;
					out[Index[edge.first]].push_back(Index[edge.second]);
				}
				Table.assign((size_t)Count * Count, 0);
				std::vector<int> queue;
				for (int source = 0; source < Count; source++) {
					unsigned char * row = &Table[(size_t)source * Count];
					queue.clear();
					queue.push_back(source);
					row[source] = 1;
					for (size_t at = 0; at < queue.size(); at++) {
						for (int other : out[queue[at]]) {
							if (!row[other]) {
								row[other] = 1;
								queue.push_back(other);
							}
						}
					}
				}
			}

			// Can a unit in zone from get to zone to? Always true for the same zone.
			bool Reaches(int from, int to) const
			{
				if (from == to) return(true);
				if (from < 0 || to < 0 || from >= (int)Index.size() || to >= (int)Index.size()) return(false);
				int const a = Index[from];
				int const b = Index[to];
				if (a < 0 || b < 0) return(false);
				return(Table[(size_t)a * Count + b] != 0);
			}

			int Nodes(void) const {return(Count);}

		private:
			std::vector<int> Index;
			std::vector<unsigned char> Table;
			int Count = 0;
	};

	// Distance in leptons a leap covers on the ground; span cells along dir (a diagonal cell counts 362 of 256).
	constexpr int Ground_Leptons(int dir, int span)
	{
		return((dir & 1) ? span * 362 : span * 256);
	}

	// How many game ticks a leap lasts.
	constexpr int Duration(int ground_leptons, int rise_leptons)
	{
		int const total = ground_leptons + (rise_leptons < 0 ? -rise_leptons : rise_leptons);
		int const ticks = total / LEPTONS_PER_TICK;
		return(ticks < TICKS_MIN ? TICKS_MIN : (ticks > TICKS_MAX ? TICKS_MAX : ticks));
	}

	// How far above the straight line from take-off to landing the arc peaks: half the rise plus one level,
	// so a leap up clears the cliff top before it comes down on it.
	constexpr int Apex(int rise_leptons, int level_leptons)
	{
		return((rise_leptons < 0 ? -rise_leptons : rise_leptons) / 2 + level_leptons);
	}

	// a moved toward b by tick of ticks.
	constexpr int Lerp(int a, int b, int tick, int ticks)
	{
		if (ticks <= 0 || tick >= ticks) return(b);
		if (tick <= 0) return(a);
		return(a + (int)(((int64_t)(b - a) * tick) / ticks));
	}

	// Height of the arc at tick: the straight line from z0 to z1 plus a parabola that is apex at the middle.
	constexpr int Arc_Z(int z0, int z1, int apex, int tick, int ticks)
	{
		if (ticks <= 0 || tick >= ticks) return(z1);
		if (tick <= 0) return(z0);
		int64_t const lift = ((int64_t)4 * apex * tick * (ticks - tick)) / ((int64_t)ticks * ticks);
		return(Lerp(z0, z1, tick, ticks) + (int)lift);
	}

	// How a type that leaps moves. One that only drops (CliffLeap=down) gathers speed over its take-off cell and runs
	// off the edge; one that leaps both ways crouches where it stands and springs.
	enum Style
	{
		STYLE_DROP,
		STYLE_SPRING,
		STYLE_HOP,		// The short side step to a free cell: straight into the air.
	};

	constexpr int CROUCH_TICKS = 15;		// A spring gathers where it stands for a second (TICKS_PER_SECOND) before it leaps.
	constexpr double CRASH_THROTTLE = 0.3;	// Share of its speed a vehicle drives on with after a drop; its own acceleration brings back the rest.
	constexpr int RUNUP_MIN = 5;
	constexpr int RUNUP_MAX = 9;
	constexpr int RUNUP_LEPTONS = 112;		// Length of the run-up along the longer axis: it stays inside the take-off cell.
	constexpr int DROP_AIR_MIN = 10;
	constexpr int DROP_AIR_MAX = 30;
	constexpr int DROP_LEPTONS_PER_TICK = 40;	// Fastest a dropping vehicle crosses the ground in the air.
	constexpr int DROP_GRAVITY = 5;			// Leptons per tick per tick.

	// The timeline and shape of one leap. All of it follows from the two ends and the style, so a save needs none of it.
	struct Flight
	{
		int Lead;		// Ticks on the ground before the vehicle is in the air (run-up or crouch).
		int Air;		// Ticks in the air.
		int Apex;		// See Arc_Z.
		int RunX;		// Leptons the run-up covers on each axis.
		int RunY;

		constexpr int Ticks(void) const {return(Lead + Air);}
	};

	constexpr Flight Plan(Style style, int dx, int dy, int rise, int level_leptons)
	{
		int const ax = dx < 0 ? -dx : dx;
		int const ay = dy < 0 ? -dy : dy;
		int const longer = ax > ay ? ax : ay;
		int const ground = longer + (ax > ay ? ay : ax) / 2;
		if (style == STYLE_HOP) {
			return(Flight{0, Duration(ground, rise), level_leptons / 2, 0, 0});
		}
		if (style == STYLE_SPRING || rise >= 0 || longer <= RUNUP_LEPTONS) {
			return(Flight{style == STYLE_SPRING ? CROUCH_TICKS : 0, Duration(ground, rise), Apex(rise, level_leptons), 0, 0});
		}
		int const fall = -rise;
		int const run = (int)((int64_t)ground * RUNUP_LEPTONS / longer);
		int const rest = ground - run;
		int air = rest / DROP_LEPTONS_PER_TICK;
		while (DROP_GRAVITY * air * air < 2 * fall && air < DROP_AIR_MAX) {
			air++;
		}
		air = air < DROP_AIR_MIN ? DROP_AIR_MIN : (air > DROP_AIR_MAX ? DROP_AIR_MAX : air);
		// From rest to the speed of the flight: twice the time that speed would take.
		int lead = 2 * run * air / rest;
		lead = lead < RUNUP_MIN ? RUNUP_MIN : (lead > RUNUP_MAX ? RUNUP_MAX : lead);
		// A third of the fall: a small kick off the lip that still clears the rim of a wide face.
		return(Flight{lead, air, fall / 3 + level_leptons / 2, dx * RUNUP_LEPTONS / longer, dy * RUNUP_LEPTONS / longer});
	}

	struct Point
	{
		int X;
		int Y;
		int Z;
	};

	// Where the vehicle is at a tick of its leap from a to b.
	constexpr Point Position(Flight const & flight, Point const & a, Point const & b, int tick)
	{
		if (tick <= 0) return(a);
		if (tick < flight.Lead) {
			int64_t const done = (int64_t)tick * tick;
			int64_t const all = (int64_t)flight.Lead * flight.Lead;
			return(Point{a.X + (int)(flight.RunX * done / all), a.Y + (int)(flight.RunY * done / all), a.Z});
		}
		int const t = tick - flight.Lead;
		return(Point{Lerp(a.X + flight.RunX, b.X, t, flight.Air), Lerp(a.Y + flight.RunY, b.Y, t, flight.Air),
			Arc_Z(a.Z, b.Z, flight.Apex, t, flight.Air)});
	}

	// Is this arc a side step to a cell beside a blocked landing rather than a leap? A leap always spans 2 or more
	// levels (the link rule), a side step stays on its level, so less than one level of rise tells them apart.
	constexpr bool Is_Side_Step(int rise_leptons, int level_leptons)
	{
		return((rise_leptons < 0 ? -rise_leptons : rise_leptons) < level_leptons);
	}

	// The first of the 8 directions, in order 0..7, whose neighbour cell is_free(dir) accepts; -1 when none does.
	template<typename Free>
	inline int First_Free_Direction(Free const & is_free)
	{
		for (int dir = 0; dir < 8; dir++) {
			if (is_free(dir)) {
				return(dir);
			}
		}
		return(-1);
	}

	// A leap between two cells that the ground already joins (a ramp somewhere) is taken only when it saves at
	// least this many cells of driving.
	constexpr int SHORTCUT_GAIN_MIN = 10;

	// How many shortcut candidates, cheapest straight-line bound first, get a measured walk.
	constexpr int SHORTCUT_TRIES = 4;

	// Cells a vehicle drives at the least between two cells (a diagonal step is one cell).
	constexpr int Steps(int ax, int ay, int bx, int by)
	{
		int const dx = ax > bx ? ax - bx : bx - ax;
		int const dy = ay > by ? ay - by : by - ay;
		return(dx > dy ? dx : dy);
	}

	// Does a leap route of to_takeoff cells, the leap itself (span cells) and after_landing cells beat the ground
	// route of ground cells by SHORTCUT_GAIN_MIN? A negative or unknown ground route never does.
	constexpr bool Shortcut_Pays(int ground, int to_takeoff, int span, int after_landing)
	{
		if (ground <= 0 || to_takeoff < 0 || after_landing < 0 || span < 0) return(false);
		long long const leap = (long long)to_takeoff + span + after_landing;
		return((long long)ground - leap >= SHORTCUT_GAIN_MIN);
	}

	// A link a unit could use as a shortcut, the end it takes off from, and the least cells the route through it
	// drives (straight lines to the take-off and from the landing, plus the span).
	struct Shortcut
	{
		int Link;
		bool Rising;	// takes off from the low end
		int Bound;
	};

	// The links whose both ends usable(x, y) accepts (the start's movement zone), each with its cheapest usable
	// direction, sorted by bound and then link index. A down-only type (up false) takes off from the high end only.
	// With from_only, only a direction that takes off on the start cell (fx, fy) counts, and a link with no end there
	// is dropped before usable() is asked (a vehicle standing still asks this every frame).
	template<typename Usable>
	inline std::vector<Shortcut> Shortcut_Candidates(std::vector<Link> const & links, int levels, bool up, int fx, int fy, int tx, int ty, Usable const & usable, bool from_only = false)
	{
		std::vector<Shortcut> out;
		levels = Clamp_Levels(levels);
		if (levels == 0) {
			return(out);
		}
		for (int index = 0; index < (int)links.size(); index++) {
			Link const & link = links[index];
			bool const down_ok = !from_only || (link.HighX == fx && link.HighY == fy);
			bool const rise_ok = up && (!from_only || (link.LowX == fx && link.LowY == fy));
			if (link.Levels > levels || (!down_ok && !rise_ok)) {
				continue;
			}
			if (!usable(link.LowX, link.LowY) || !usable(link.HighX, link.HighY)) {
				continue;
			}
			int const down = Steps(fx, fy, link.HighX, link.HighY) + link.Span + Steps(link.LowX, link.LowY, tx, ty);
			int const rise = Steps(fx, fy, link.LowX, link.LowY) + link.Span + Steps(link.HighX, link.HighY, tx, ty);
			Shortcut best = down_ok ? Shortcut{index, false, down} : Shortcut{index, true, rise};
			if (down_ok && rise_ok && rise < down) {
				best = Shortcut{index, true, rise};
			}
			out.push_back(best);
		}
		std::stable_sort(out.begin(), out.end(), [](Shortcut const & a, Shortcut const & b) {
			return(a.Bound < b.Bound);
		});
		return(out);
	}

	// Damage a vehicle of max_strength takes landing a leap: percent of its full strength, at least 1, but never so
	// much that it drops below 1. 0 when percent is 0 or the vehicle has 1 or less left.
	constexpr int Landing_Damage(int max_strength, int percent, int strength)
	{
		if (percent <= 0 || max_strength <= 0 || strength <= 1) return(0);
		int damage = (int)(((long long)max_strength * percent) / 100);
		if (damage < 1) damage = 1;
		return(damage > strength - 1 ? strength - 1 : damage);
	}
}
