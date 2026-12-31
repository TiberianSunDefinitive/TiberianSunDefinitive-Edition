/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "halfcliff.h"
#include "rmgroadside.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Rules of the random map generator for the small harbors on its coasts: what a harbor is made of, where its pieces, boats and
// sheds go, and the checks that keep every way on land and water open round it.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

namespace RMGHarbor
{
	using RMGRoadside::Offset;
	using RMGRoadside::SIDES;
	using RMGRoadside::Step;
	using RMGRoadside::Turned;
	using RMGRoadside::Way;

	constexpr int ROAD_TO_QUAY = 26;		// longest approach to a quay
	constexpr int LINES = 128;				// the boats, sheds, terminals and things a table may have
	constexpr int START_ROOM = 20;			// cells between a harbor and any start
	constexpr int HARBOR_ROOM = 30;			// and between two harbors
	constexpr int CANNERY_REACH = 5;		// so near to a cannery its wharf begins
	constexpr int ROUND = 12;				// cells round a harbor its checks look at
	constexpr int REACH = 32;				// what they see, from the first cell of its front
	constexpr int YARD = 4;					// the side of the place a shipyard needs
	constexpr int DETOUR = 3;				// so many steps longer a way on land may become
	constexpr int LONGEST_WAY_IN = 900;
	constexpr int TRIES = 60;				// places whose ways are checked, for each sort of harbor

	enum class Style : unsigned char { COASTAL = 0, TOKYO = 1 };

	inline Style Parse_Style(std::string_view text)
	{
		while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
		while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
		auto eq_ci = [](std::string_view a, std::string_view b) {
			if (a.size() != b.size()) return(false);
			for (size_t i = 0; i < a.size(); i++) {
				char ca = a[i];
				char cb = b[i];
				if (ca >= 'A' && ca <= 'Z') ca = char(ca - 'A' + 'a');
				if (cb >= 'A' && cb <= 'Z') cb = char(cb - 'A' + 'a');
				if (ca != cb) return(false);
			}
			return(true);
		};
		if (eq_ci(text, "tokyo") || eq_ci(text, "bluezone") || eq_ci(text, "metro")) {
			return(Style::TOKYO);
		}
		return(Style::COASTAL);
	}

	// ---- The table of what lies in a harbor ----

	// Where a boat or a thing has its place, as bits.
	constexpr unsigned MOORED = 1;			// in the water beside a deck, a float or a quay
	constexpr unsigned SUNK = 2;			// in the water by itself
	constexpr unsigned BEACH = 4;			// on sand or level ground
	constexpr unsigned INLAND = 8;			// on level ground
	constexpr unsigned GEAR = 16;			// on a deck, a quay or level ground
	constexpr unsigned CRANE = 32;			// at the edge of a deck
	constexpr unsigned LIGHT = 64;			// at the end of a breakwater
	constexpr unsigned SHED = 128;			// behind the shore, on level ground, as the two behind it
	constexpr unsigned ICE = 256;
	constexpr unsigned FUEL = 512;
	constexpr unsigned GANTRY = 1024;		// ship-to-shore container gantry behind the quay (metro ports)
	constexpr unsigned TERMINAL = 2048;		// passenger water-bus / ferry terminal (metro ports)
	constexpr unsigned SILO = 4096;			// bulk grain / LNG silo terminal (metro ports)
	constexpr unsigned GATE = 8192;			// automated OCR port customs gatehouse (metro ports)
	constexpr unsigned POWER = 16384;		// shore-power substation / desalination plant (metro ports)
	constexpr unsigned YARD_WORK = 32768;	// automated container-yard RMG gantry or marine repair hall
	constexpr unsigned LANDMARK = 65536;	// port control & VTS tower

	/*
	 * One line of the table: a type of the terrain objects or of the buildings. Faces is the side its front looks to, which is
	 * the water, or the way of the map it lies along. Lines of one kind are the same thing, turned.
	 */
	struct Item
	{
		std::string Name;
		std::string Kind;
		Way Faces = Way::ANY;
		unsigned Places = 0;
		int Weight = 0;			// how often it is taken, against the others that fit
		int Width = 0;			// in cells, 0 for a type the rules do not know
		int Height = 0;
	};

	using Table = std::vector<Item>;

	// Reads a line of the table: name, kind, side, places, weight. Whatever is not exactly that is refused.
	inline bool Read_Item(std::string_view text, Item & item)
	{
		using namespace RMGUndergrowth;
		constexpr std::string_view PLACES[] = {
			"moored", "sunk", "beach", "inland", "gear", "crane", "light", "shed", "ice", "fuel",
			"gantry", "terminal", "silo", "gate", "power", "yard", "landmark"
		};
		constexpr std::string_view FACES[] = {"N", "E", "S", "W", "x", "y", "-"};

		if (std::count(text.begin(), text.end(), ',') != 4) return(false);
		std::string_view const name = Next_Part(text, ',');
		std::string_view const kind = Next_Part(text, ',');
		if (!Is_Word(name) || !Is_Word(kind)) return(false);
		item = Item();
		item.Name = name;
		item.Kind = kind;
		std::string_view const faces = Next_Part(text, ',');
		std::string_view const * const face = std::find(std::begin(FACES), std::end(FACES), faces);
		if (face == std::end(FACES)) return(false);
		item.Faces = (Way)(face - std::begin(FACES));
		item.Places = Read_Bits(Next_Part(text, ','), PLACES);
		item.Weight = Read_Number(Next_Part(text, ','));
		return(item.Places != 0 && item.Weight >= 1 && item.Weight <= 100);
	}

	// ---- The ground ----

	enum class Land : unsigned char { CLOSED, GROUND, BEACH, WATER };

	// What the rules ask of a cell.
	struct Ground
	{
		Land Is = Land::CLOSED;
		signed char Level = 0;
		unsigned char Ramp = 0;			// as RampType, 0 where it is level
		signed char Shore = -1;			// the shore piece it belongs to, counted from 0; a wall counts as the piece it stands on
		unsigned char SubTile = 0;
		bool IsWall = false;			// of the walls that carry a road
		bool IsEnd = false;				// the end of one
		bool IsBarred = false;			// no harbor may lie on it, nor go on beside it
		bool IsFree = false;			// bare ground, or sand: something may be put on it
		bool IsOpenWater = false;		// no shore, but a rock may stand in it
		bool IsReached = false;			// over land by the players
		bool IsRoad = false;
		short Front = -1;				// the building by the water it lies before
	};

	// The ground of a part of the map.
	struct Board
	{
		int Left = 0;
		int Top = 0;
		int Width = 0;
		int Height = 0;
		std::vector<Ground> Cells;

		Board(void) = default;
		Board(int left, int top, int width, int height) : Left(left), Top(top), Width(width), Height(height), Cells((size_t)width * height) {}

		bool Is_Inside(int x, int y) const { return(x >= Left && y >= Top && x < Left + Width && y < Top + Height); }
		int Index(int x, int y) const { return((y - Top) * Width + x - Left); }
		Ground const & At(int x, int y) const
		{
			static Ground const NOWHERE = Ground();
			return(Is_Inside(x, y) ? Cells[Index(x, y)] : NOWHERE);
		}
	};

	// The order in which the tiles have the sides the water may lie on: south, east, north, west.
	constexpr Way WATERS[SIDES] = {Way::SOUTH, Way::EAST, Way::NORTH, Way::WEST};

	constexpr int Water_Order(Way water)
	{
		return(water == Way::SOUTH ? 0 : water == Way::EAST ? 1 : water == Way::NORTH ? 2 : 3);
	}

	constexpr bool Is_Straight_Shore(int shore)
	{
		return(shore >= 0 && shore < HalfCliff::WALL_COPIES && shore % 8 < 4 && shore / 8 < SIDES);
	}

	constexpr bool Is_Long_Shore(int shore)
	{
		return(Is_Straight_Shore(shore) && shore % 8 < 3);
	}

	// The side the water lies on, for a cell of land in a straight piece of shore. ANY for every other cell.
	constexpr Way Water_Beside(Ground const & ground)
	{
		if (!Is_Straight_Shore(ground.Shore)) return(Way::ANY);
		Way const water = WATERS[ground.Shore / 8];
		bool const is_along_x = water == Way::SOUTH || water == Way::NORTH;
		int const width = is_along_x && !Is_Long_Shore(ground.Shore) ? 1 : 2;
		int const out = is_along_x ? ground.SubTile / width : ground.SubTile % width;
		return(out == (water == Way::SOUTH || water == Way::EAST ? 0 : 1) ? water : Way::ANY);
	}

	// ---- The frame a harbor is planned in ----

	/*
	 * U runs along the shore, v goes out to the sea: v is 0 on the land cell of a shore piece, 1 on its sea cell, 2 where open
	 * water begins and -1 on the ground behind.
	 */
	struct Frame
	{
		int X = 0;				// the cell of u 0 and v 0
		int Y = 0;
		Way Water = Way::SOUTH;
		int Dir = 1;			// 1 where u runs to larger x or y, else -1

		constexpr Offset Along(void) const { return(Water == Way::SOUTH || Water == Way::NORTH ? Offset{Dir, 0} : Offset{0, Dir}); }
		constexpr Offset Out(void) const { return(Step(Water)); }
		constexpr Offset At(int u, int v) const
		{
			return(Offset{X + Along().X * u + Out().X * v, Y + Along().Y * u + Out().Y * v});
		}
		// The side of the map a step of one cell in the frame goes to.
		constexpr Way Side(int du, int dv) const
		{
			int const x = Along().X * du + Out().X * dv;
			int const y = Along().Y * du + Out().Y * dv;
			return(y < 0 ? Way::NORTH : x > 0 ? Way::EAST : y > 0 ? Way::SOUTH : Way::WEST);
		}
	};

	// The same frame on another side of a symmetric map.
	constexpr Frame Copy_Of(Frame const & frame, int sum, RMGSymmetry::Mode mode, int copy)
	{
		RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({frame.X, frame.Y}, 1, 1, sum, mode, copy);
		return(Frame{at.X, at.Y, Turned(frame.Water, copy), (copy & 1) != 0 ? -frame.Dir : frame.Dir});
	}

	// ---- The plan ----

	enum class Front : unsigned char
	{
		NONE,
		QUAY,
		HEAD,			// the slope up to a wharf, on a quay
		PIER,			// the same on the plain beach
		RAMP,			// for boats, two cells long
		END_PLUS,		// the end of a sea wall that goes on toward larger u
		END_MINUS
	};

	enum class Raft : unsigned char { ALONG, SEAWARD, GANGWAY_PLUS, GANGWAY_MINUS };		// a gangway leads away from a deck, toward larger or smaller u

	struct FrontPiece { int U; Front Is; };
	struct RaftPiece { int U; int V; Raft Is; };
	struct Spot { int U; int V; };

	// A place for a boat, a shed or a thing.
	struct Berth
	{
		unsigned Places;
		bool IsAlong;			// a boat lies along the shore, not out to the sea
		int U;
		int V;
		int Least;				// how many cells long it may be
		int Most;
		int Line = -1;			// what lies there: any line of its kind
	};

	struct Plan
	{
		std::vector<FrontPiece> Fronts;
		std::vector<Spot> Deck;
		std::vector<Spot> Piles;
		std::vector<RaftPiece> Rafts;
		std::vector<Spot> Mole;				// a breakwater, from its one end to the other
		std::vector<Berth> Berths;
	};

	inline Plan Joined(Plan const & a, Plan const & b)
	{
		Plan plan = a;
		plan.Fronts.insert(plan.Fronts.end(), b.Fronts.begin(), b.Fronts.end());
		plan.Deck.insert(plan.Deck.end(), b.Deck.begin(), b.Deck.end());
		plan.Piles.insert(plan.Piles.end(), b.Piles.begin(), b.Piles.end());
		plan.Rafts.insert(plan.Rafts.end(), b.Rafts.begin(), b.Rafts.end());
		plan.Mole.insert(plan.Mole.end(), b.Mole.begin(), b.Mole.end());
		plan.Berths.insert(plan.Berths.end(), b.Berths.begin(), b.Berths.end());
		return(plan);
	}

	enum class Sort : unsigned char { VILLAGE, CANNERY, LANDING };

	// A sort of harbor on a stretch of shore: the core has to fit, the parts are tried after it, each in several ways.
	struct Design
	{
		Plan Core;
		std::vector<std::vector<Plan>> Parts;
		int Needs = 0;			// parts without which it is too poor
	};

	inline void Add_Deck(Plan & plan, int from_u, int to_u, int from_v, int to_v)
	{
		for (int v = from_v; v <= to_v; v++) {
			for (int u = from_u; u <= to_u; u++) {
				plan.Deck.push_back({u, v});
			}
		}
	}

	inline Plan Breakwater(int u, int reach, int turn)
	{
		Plan plan;
		// The shore or quay tile already occupies v=1.
		for (int v = 2; v <= reach; ++v) plan.Mole.push_back({u, v});
		for (int i = 1; i <= turn; ++i) plan.Mole.push_back({u + i, reach});
		return plan;
	}


	inline Plan Only(Berth const & berth)
	{
		Plan plan;
		plan.Berths.push_back(berth);
		return(plan);
	}

	inline Plan Only(RaftPiece const & raft)
	{
		Plan plan;
		plan.Rafts.push_back(raft);
		return(plan);
	}

	inline Plan Only(FrontPiece const & front)
	{
		Plan plan;
		plan.Fronts.push_back(front);
		return(plan);
	}

	// The ways to put one thing at one of several places along the shore.
	inline std::vector<Plan> Ways_Along(std::vector<int> const & places, Berth const & berth)
	{
		std::vector<Plan> ways;
		for (int const u : places) {
			Berth own = berth;
			own.U += u;
			ways.push_back(Only(own));
		}
		return(ways);
	}

	/*
	 * Draws a harbor. Length counts the cells of straight shore from u 0 on, reach is how far its wharf goes out, and is_walled
	 * says that a sea wall stands there. False where the shore is too short for the sort.
	 */
	inline bool Draw(Sort sort, int length, int reach, bool is_walled, Design & design, Style style = Style::COASTAL)
	{
		design = Design();
		if (style == Style::TOKYO) {
			if (sort == Sort::LANDING) {
				if (length < 1 || is_walled) return(false);
				design.Core.Fronts.push_back({0, Front::PIER});
				Add_Deck(design.Core, 0, 0, 2, reach - 1);
				Add_Deck(design.Core, -1, 2, reach, reach);
				std::vector<Plan> ramps;
				for (int const u : {2, 1, -2, -3}) ramps.push_back(Only(FrontPiece{u, Front::RAMP}));
				design.Parts = {
					ramps,
					{Only(RaftPiece{3, reach, Raft::GANGWAY_PLUS}), Only(RaftPiece{-2, reach, Raft::GANGWAY_MINUS})},
					Ways_Along({-1, 1, 2}, {MOORED, false, 0, reach - 2, 2, 4}),
					Ways_Along({0, -2, 2, -3}, {SHED, true, 0, -3, 2, 2}),
					Ways_Along({3, -2, -4, 4}, {FUEL, true, 0, -2, 1, 1}),
					{Only(Berth{CRANE, true, 2, reach, 1, 1}), Only(Berth{GEAR, true, 2, reach, 1, 1})},
					{Only(Berth{GEAR, true, -1, reach, 1, 1})},
					Ways_Along({3, -5, 4, -6}, {BEACH | INLAND, true, 0, -3, 2, 4}),
				};
				design.Needs = 4;
				return(true);
			}

			int const most = sort == Sort::CANNERY ? 12 : 10;
			int const first = is_walled ? 0 : 1;
			if (length < 5 + 2 * first) return(false);
			int const cells = std::min(length - 2 * first, most);
			if (!is_walled) {
				design.Core.Fronts.push_back({0, Front::END_PLUS});
				design.Core.Fronts.push_back({cells + 1, Front::END_MINUS});
			}
			int const head = first + 1;
			bool const dual_head = (cells >= 11);
			int const head2 = first + cells - 2;
			for (int i = 0; i < cells; i++) {
				bool const is_h = (i == 1) || (dual_head && i == cells - 2);
				design.Core.Fronts.push_back({first + i, is_h ? Front::HEAD : Front::QUAY});
			}

			if (sort == Sort::VILLAGE) {
				// Takeshiba / Odaiba Commercial & Water-Bus Maritime Hub (up to 10-cell seawall quay + 2-tier backland)
				Add_Deck(design.Core, head, head, 2, reach + 1);
				Add_Deck(design.Core, head + 1, head + 3, reach, reach + 1);
				if (dual_head) {
					Add_Deck(design.Core, head2, head2, 2, reach);
					Add_Deck(design.Core, head2 - 1, head2 - 1, reach, reach);
				}
				Plan rafts;
				rafts.Rafts = {{head - 1, 3, Raft::GANGWAY_MINUS}, {head - 2, 4, Raft::SEAWARD}, {head - 2, 6, Raft::SEAWARD}};
				std::vector<Plan> moles;
				for (int const u : {7, 8, 6}) {
					Plan mole = Breakwater(head - u, 7, 2);
					moles.push_back(Joined(mole, Only(Berth{LIGHT, true, head - u + 2, 7, 1, 1})));
					moles.push_back(mole);
				}
				Plan piles;
				piles.Piles = {{head + 4, reach + 1}, {head + 5, reach + 1}};
				Plan gear = Only(Berth{GEAR, true, head + 3, reach + 1, 1, 1});
				gear.Berths.push_back({CRANE, true, head + 2, reach + 1, 1, 1});
				design.Parts = {
					// Waterfront Tier 1 (v=-3): Water-Bus Terminal, Port VTS Tower, Customs Shed, Cold Storage, Fuel
					Ways_Along({2, 3, 1, 4}, {TERMINAL, true, head, -3, 3, 4}),
					Ways_Along({-2, -3, 6, 7}, {LANDMARK, true, head, -3, 2, 3}),
					Ways_Along({6, 7, -4, 8}, {SHED, true, head, -3, 2, 2}),
					Ways_Along({8, -5, 5, -6}, {ICE, true, head, -3, 2, 2}),
					Ways_Along({0, 5, 9, -1}, {FUEL, true, head, -2, 1, 1}),
					// Backland Tier 2 (v=-6): Shore-Power Plant, Customs Gatehouse, Container Yard Stacks
					Ways_Along({1, 2, 0, 3}, {POWER, true, head, -6, 2, 3}),
					Ways_Along({5, 6, -3, 4}, {GATE, true, head, -6, 3, 4}),
					Ways_Along({-3, 8, -4, 9}, {INLAND, true, head, -6, 2, 3}),
					// Water & Pier Infrastructure: Floating pontoons, Tetrapod breakwater + lighthouse, cranes, vessels
					{rafts, Only(RaftPiece{head - 1, 4, Raft::GANGWAY_MINUS})},
					moles,
					{Only(Berth{MOORED, true, head + 1, reach + 2, 3, 7})},
					{Only(Berth{MOORED, false, head - 1, 5, 3, 5})},
					Ways_Along({1, 4, -1}, {SUNK, true, head, reach + 6, 4, 7}),
					{piles},
					{gear, Only(Berth{GEAR, true, head + 3, reach + 1, 1, 1})},
				};
				design.Needs = 6;
				return(true);
			}

			// Sort::CANNERY (Tokyo Bay Oi / Shinagawa Container Super-Terminal — up to 12-cell dual-pier quay + 2-tier yard!)
			Add_Deck(design.Core, head, head, 2, 3);
			Add_Deck(design.Core, head - 2, head + 3, 4, 5);
			if (dual_head) {
				Add_Deck(design.Core, head2, head2, 2, 4);
				Add_Deck(design.Core, head2 - 1, head2 - 1, 4, 4);
			}
			std::vector<Plan> moles;
			for (int const u : {6, 7, 5}) {
				Plan mole = Breakwater(head - u, 7, 2);
				moles.push_back(Joined(mole, Only(Berth{LIGHT, true, head - u + 2, 7, 1, 1})));
				moles.push_back(mole);
			}
			Plan gear = Only(Berth{CRANE, true, head - 2, 4, 1, 1});
			gear.Berths.push_back({GEAR, true, head + 3, 4, 1, 1});
			design.Parts = {
				// Waterfront Tier 1: Super-Post-Panamax 3x5 STS Gantry (booms seaward!), Port VTS, Bulk Silos, Customs/Cold
				Ways_Along({1, 2, 0, 3}, {GANTRY, true, head, -6, 3, 5}),
				Ways_Along({6, 5, -3, 7}, {LANDMARK, true, head, -3, 2, 3}),
				Ways_Along({-4, 9, -5, 8}, {SILO, true, head, -3, 2, 3}),
				Ways_Along({9, 8, -2, -5}, {SHED | ICE, true, head, -3, 2, 2}),
				// Backland Tier 2: Wide-Span 4x3 RMG Container Yard Gantry / Repair Hall, OCR Gatehouse, Power Plant, 5-High Container Canyons
				Ways_Along({4, 5, 6, -5}, {YARD_WORK, true, head, -7, 3, 4}),
				Ways_Along({8, 9, -5, -4}, {GATE, true, head, -7, 3, 4}),
				Ways_Along({-4, 10, 8, -6}, {POWER, true, head, -7, 2, 3}),
				Ways_Along({-5, 9, 4, -6}, {INLAND, true, head, -7, 2, 4}),
				// Offshore & Quay Equipment: Deep-draft 7x2 container freighters, 5x2 feeders, 4x1 cutters/water-buses, 3x1 tugs, breakwater lighthouse, cranes, ramp
				Ways_Along({-1, 0, 1}, {MOORED | SUNK, true, head - 1, 6, 4, 7}),
				Ways_Along({4, -4, 5}, {MOORED, false, head, 4, 3, 5}),
				Ways_Along({-6, 6, 2}, {SUNK, true, head, 8, 4, 7}),
				moles,
				{Only(FrontPiece{cells + 2, Front::RAMP})},
				{gear, Only(Berth{GEAR, true, head + 3, 4, 1, 1})},
			};
			design.Needs = 5;
			return(true);
		}

		if (sort == Sort::LANDING) {
			if (length < 1 || is_walled) return(false);
			design.Core.Fronts.push_back({0, Front::PIER});
			Add_Deck(design.Core, 0, 0, 2, reach - 1);
			Add_Deck(design.Core, -1, 1, reach, reach);
			std::vector<Plan> ramps;
			for (int const u : {2, 1, -2, -3}) {
				ramps.push_back(Only(FrontPiece{u, Front::RAMP}));
			}
			design.Parts = {
				ramps,
				{Only(RaftPiece{2, reach, Raft::GANGWAY_PLUS}), Only(RaftPiece{-2, reach, Raft::GANGWAY_MINUS})},
				Ways_Along({-1, 1}, {MOORED, false, 0, reach - 2, 2, 2}),
				Ways_Along({3, 4, -2, -3}, {BEACH, true, 0, -1, 1, 1}),
				Ways_Along({-1, 1, -2, 2}, {FUEL, true, 0, -2, 1, 1}),
				{Only(Berth{GEAR, true, -1, reach, 1, 1})},
				Ways_Along({3, -5, 4, -6}, {BEACH | INLAND, true, 0, -3, 2, 4}),
			};
			design.Needs = 3;
			return(true);
		}

		int const most = sort == Sort::VILLAGE ? 6 : 5;
		int const first = is_walled ? 0 : 1;			// The ends of a wall that stands on plain shore take a cell each.
		if (length < 3 + 2 * first) return(false);
		int const cells = std::min(length - 2 * first, most);
		if (!is_walled) {
			design.Core.Fronts.push_back({0, Front::END_PLUS});
			design.Core.Fronts.push_back({cells + 1, Front::END_MINUS});
		}
		for (int i = 0; i < cells; i++) {
			design.Core.Fronts.push_back({first + i, i == 1 ? Front::HEAD : Front::QUAY});
		}
		int const head = first + 1;

		if (sort == Sort::VILLAGE) {
			Add_Deck(design.Core, head, head, 2, reach + 1);
			Add_Deck(design.Core, head + 1, head + 3, reach, reach + 1);
			Plan rafts;
			rafts.Rafts = {{head - 1, 3, Raft::GANGWAY_MINUS}, {head - 2, 4, Raft::SEAWARD}, {head - 2, 6, Raft::SEAWARD}};
			std::vector<Plan> moles;
			for (int const u : {8, 9, 7}) {
				Plan mole = Breakwater(head - u, 7, 1);
				moles.push_back(Joined(mole, Only(Berth{LIGHT, true, head - u + 1, 7, 1, 1})));
				moles.push_back(mole);
			}
			Plan piles;
			piles.Piles = {{head + 4, reach + 1}, {head + 5, reach + 1}};
			Plan gear = Only(Berth{GEAR, true, head + 3, reach + 1, 1, 1});
			gear.Berths.push_back({CRANE, true, head + 2, reach + 1, 1, 1});
			design.Parts = {
				Ways_Along({0, 1, -1, 2, -2, 3}, {SHED, true, head, -3, 2, 2}),
				Ways_Along({3, 4, -3, 5, -4}, {ICE, true, head, -3, 2, 2}),
				{rafts, Only(RaftPiece{head - 1, 4, Raft::GANGWAY_MINUS})},
				moles,
				{Only(Berth{MOORED, true, head + 1, reach + 2, 3, 3})},
				{Only(Berth{MOORED, false, head - 1, 5, 2, 2})},
				Ways_Along({2, 5, 0}, {SUNK, true, head, reach + 6, 3, 3}),
				{piles},
				{gear, Only(Berth{GEAR, true, head + 3, reach + 1, 1, 1})},
				Ways_Along({6, -6, 7, -7}, {BEACH | INLAND, true, head, -3, 2, 3}),
			};
			design.Needs = 4;
			return(true);
		}

		Add_Deck(design.Core, head, head, 2, 3);
		Add_Deck(design.Core, head - 3, head + 2, 4, 5);
		Plan gear = Only(Berth{GEAR, true, head - 3, 4, 1, 1});
		gear.Berths.push_back({GEAR, true, head + 2, 4, 1, 1});
		design.Parts = {
			Ways_Along({0, -1, 1}, {SUNK, true, head - 2, 6, 4, 4}),
			Ways_Along({3, -4}, {MOORED, false, head, 4, 2, 2}),
			Ways_Along({-7, 5}, {SUNK, true, head, 6, 3, 3}),
			Ways_Along({5, 4, -6, -7}, {BEACH | INLAND, true, head, -3, 2, 4}),
			{Only(FrontPiece{cells + 2, Front::RAMP})},
			{gear},
		};
		design.Needs = 2;
		return(true);
	}

	// The sister of a line that is to lie in this berth of a harbor with this frame, or -1.
	inline int Find_Line(Table const & table, int line, Berth const & berth, Frame const & frame)
	{
		Way const axis = (berth.IsAlong ? frame.Along() : frame.Out()).X != 0 ? Way::X : Way::Y;
		for (int i = 0; i < (int)table.size(); i++) {
			Item const & item = table[i];
			if (item.Width > 0 && item.Kind == table[line].Kind && (item.Places & berth.Places) != 0
				&& (item.Faces == Way::ANY || item.Faces == axis || item.Faces == frame.Water)) {
				return(i);
			}
		}
		return(-1);
	}

	// ---- A harbor on the map ----

	constexpr int PLAIN_SHORE = -1;			// for Put::Set: a piece of the plain shore,
	constexpr int PLAIN_WATER = -2;			// or open water in the place of a rock

	// A cell of a tile that is laid. The set is one of the further sets (halfcliff.h), the piece counted from 0.
	struct Put
	{
		int X;
		int Y;
		int Set;
		int Piece;
		int SubTile;
		Ground Is;
	};

	struct Object
	{
		int Line;
		int X;					// its upper corner
		int Y;
	};

	struct Harbor
	{
		Frame At;
		std::vector<Put> Puts;
		std::vector<Object> Objects;
		std::vector<Offset> Bare;		// Its cells and one round them, where nothing may rise or grow later,
		std::vector<Offset> Open;		// and those of the ways that lead to it.
	};

	enum class Fault : unsigned char
	{
		NONE,
		SHORE,			// no straight shore of one height
		MEETS,			// its front does not go on as the shore beside it does
		WATER,			// no open water under a deck, a raft, a breakwater or a boat
		PIECES,			// two on one cell, or one without the deck it needs
		ROOM,			// no level free ground for a boat or a shed
		START,			// too near to a start
		BEHIND,			// no open ground behind the head of a wharf
		FRONT,			// before a building by the water
		APART,			// what hung together does not any more
		LOST,			// a part of it cannot be reached
		EDGE,			// one leaves the deck beside its head
		SHIPS,			// a wide way for ships is cut
		YARDS,			// too little room for a shipyard
		AROUND			// a way on land gets longer
	};

	// Lays a plan on the ground and checks what becomes of it.
	class Builder
	{
	public:
		Builder(Board const & board, Table const & table, std::vector<Offset> const & starts, Frame const & frame, int own_front)
			: Things(table), Starts(starts), At(frame), OwnFront(own_front), Before(frame.X - REACH, frame.Y - REACH, 2 * REACH + 1, 2 * REACH + 1)
		{
			for (int y = 0; y < Before.Height; y++) {
				for (int x = 0; x < Before.Width; x++) {
					Before.Cells[(size_t)y * Before.Width + x] = board.At(Before.Left + x, Before.Top + y);
				}
			}
			After = Before;
			Of.assign(Before.Cells.size(), NOTHING);
			Mine.assign(Before.Cells.size(), 0);
			Level = Before.At(At.X, At.Y).Level;
			Made.At = At;
		}

		Fault Lay(Plan const & plan)
		{
			Fault fault = Lay_Front(plan);
			if (fault == Fault::NONE) fault = Lay_Deck(plan);
			if (fault == Fault::NONE) fault = Lay_Rafts(plan);
			if (fault == Fault::NONE) fault = Lay_Mole(plan);
			if (fault == Fault::NONE) fault = Lay_Objects(plan);
			return(fault);
		}

		// The ways round the harbor, and the ground that has to stay bare for them.
		Fault Check(Plan const & plan)
		{
			Measure_Box();
			for (int i = 0; i < (int)Mine.size(); i++) {
				if (Mine[i] == 0) continue;
				Offset const cell = Cell_Of(i);
				for (Offset const & start : Starts) {
					if (std::max(std::abs(start.X - cell.X), std::abs(start.Y - cell.Y)) < START_ROOM) return(Fault::START);
				}
				if (Before.Cells[i].Front >= 0 && Before.Cells[i].Front != OwnFront) return(Fault::FRONT);
			}
			for (FrontPiece const & front : plan.Fronts) {
				if (front.Is != Front::PIER) continue;
				int open = 0;
				for (int k = -1; k <= 1; k++) {
					Offset const cell = At.At(front.U + k, -1);
					open += After.At(cell.X, cell.Y).Is == Land::GROUND ? 1 : 0;
				}
				if (open < 2) return(Fault::BEHIND);
			}
			Fault fault = Check_Areas();
			if (fault == Fault::NONE) fault = Check_Edge();
			if (fault == Fault::NONE) fault = Check_Ships();
			if (fault == Fault::NONE) fault = Check_Ways();
			if (fault == Fault::NONE) fault = Open_Ways(plan);
			return(fault);
		}

		Harbor const & Result(void) const { return(Made); }

	private:
		enum What : unsigned char { NOTHING, QUAY, SLOPE, DECK, CLOSED_WORK, MOLE, HALF, END };

		static constexpr unsigned WALK = 1u << (int)Land::GROUND;
		static constexpr unsigned HOVER = WALK | 1u << (int)Land::BEACH | 1u << (int)Land::WATER;
		static constexpr unsigned SHIP = 1u << (int)Land::WATER;

		Offset Cell_Of(int index) const { return(Offset{Before.Left + index % Before.Width, Before.Top + index / Before.Width}); }
		static bool Is_In(Ground const & ground, unsigned kinds) { return(((kinds >> (int)ground.Is) & 1u) != 0 && ground.Is != Land::CLOSED); }

		// Level, or one level up or down over a slope, which is the lower cell.
		static bool Is_Step(Ground const & a, Ground const & b)
		{
			return(a.Level == b.Level || (a.Level - b.Level == 1 && b.Ramp != 0) || (b.Level - a.Level == 1 && a.Ramp != 0));
		}

		bool Put_Cell(Offset const & cell, int set, int piece, int subtile, What what, Land land, int level, int ramp)
		{
			if (!Before.Is_Inside(cell.X, cell.Y)) return(false);
			int const index = Before.Index(cell.X, cell.Y);
			if (Of[index] != NOTHING || (Before.Cells[index].Is == Land::CLOSED && !Before.Cells[index].IsOpenWater)) return(false);
			Ground & ground = After.Cells[index];
			ground.Is = land;
			ground.Level = (signed char)level;
			ground.Ramp = (unsigned char)ramp;
			ground.IsFree = false;
			ground.IsOpenWater = false;
			Of[index] = what;
			Mine[index] = 1;
			Made.Puts.push_back({cell.X, cell.Y, set, piece, subtile, ground});
			return(true);
		}

		// Calls look(cell, index, subtile) for the cells of a piece. Its subtiles count from the upper corner.
		template<class Look>
		static bool Put_Piece(std::vector<Offset> const & cells, Look && look)
		{
			int left = INT_MAX;
			int top = INT_MAX;
			int right = INT_MIN;
			for (Offset const & cell : cells) {
				left = std::min(left, cell.X);
				top = std::min(top, cell.Y);
				right = std::max(right, cell.X);
			}
			for (int i = 0; i < (int)cells.size(); i++) {
				if (!look(cells[i], i, (cells[i].Y - top) * (right - left + 1) + cells[i].X - left)) return(false);
			}
			return(true);
		}

		// How a piece meets the one beside it: a wall goes on, or plain sand does.
		static bool Is_Walled(Front is, bool is_plus_side)
		{
			switch (is) {
				case Front::QUAY:
				case Front::HEAD: return(true);
				case Front::END_PLUS: return(is_plus_side);
				case Front::END_MINUS: return(!is_plus_side);
				default: return(false);
			}
		}

		Fault Lay_Front(Plan const & plan)
		{
			int const order = Water_Order(At.Water);
			constexpr int RISES[SIDES] = {4, 1, 2, 3};			// the ramp that rises to the north, east, south, west
			std::vector<std::pair<int, Front>> taken;
			for (FrontPiece const & front : plan.Fronts) {
				int const count = front.Is == Front::RAMP ? 2 : 1;
				std::vector<Offset> cells;
				for (int k = 0; k < count; k++) {
					Offset const land = At.At(front.U + k, 0);
					Ground const & ground = Before.At(land.X, land.Y);
					Offset const sea = At.At(front.U + k, 1);
					if (Water_Beside(ground) != At.Water || ground.IsBarred || ground.IsEnd || ground.Level != Level
						|| ground.Is == Land::CLOSED || Before.At(sea.X, sea.Y).Is == Land::CLOSED) return(Fault::SHORE);
					taken.push_back({front.U + k, front.Is});
					cells.push_back(land);
					cells.push_back(sea);
				}
				int set = HalfCliff::FURTHER_QUAYS;
				int piece = order;
				switch (front.Is) {
					case Front::HEAD: piece += HalfCliff::QUAY_HEADS; break;
					case Front::PIER: piece += HalfCliff::QUAY_BEACH_HEADS; break;
					case Front::RAMP: piece += HalfCliff::QUAY_RAMPS; break;
					case Front::END_PLUS:
					case Front::END_MINUS: {
						Way const wall = At.Side(front.Is == Front::END_PLUS ? 1 : -1, 0);
						set = HalfCliff::FURTHER_SEA_WALLS;
						piece = HalfCliff::WALL_ENDS + 2 * order + (wall == Way::EAST || wall == Way::SOUTH ? 1 : 0);
						break;
					}
					default: break;
				}
				bool const is_laid = Put_Piece(cells, [&](Offset const & cell, int i, int subtile) {
					bool const is_sea = i % 2 != 0;
					bool const is_end = set == HalfCliff::FURTHER_SEA_WALLS;
					bool const is_head = front.Is == Front::HEAD || front.Is == Front::PIER;
					Land const land = !is_sea || is_head || front.Is == Front::RAMP ? Land::GROUND : is_end ? Land::BEACH : Land::WATER;
					What const what = is_end ? END : is_head && is_sea ? SLOPE : QUAY;
					return(Put_Cell(cell, set, piece, subtile, what, land, Level, is_head && is_sea ? RISES[(int)At.Water] : 0));
				});
				if (!is_laid) return(Fault::PIECES);
			}

			auto find = [&taken](int u) {
				for (auto const & [at, is] : taken) {
					if (at == u) return(is);
				}
				return(Front::NONE);
			};
			for (auto const & [u, is] : taken) {
				for (int const du : {-1, 1}) {
					Front const other = find(u + du);
					bool const is_walled = Is_Walled(is, du > 0);
					if (other != Front::NONE) {
						if (Is_Walled(other, du < 0) != is_walled) return(Fault::MEETS);
						continue;
					}
					Offset const cell = At.At(u + du, 0);
					Ground const & beside = Before.At(cell.X, cell.Y);
					if (beside.Shore < 0 || beside.IsEnd || beside.IsBarred || beside.IsWall != is_walled) return(Fault::MEETS);
				}
				// Half of a piece two cells long is left over: the piece of one cell takes its place.
				Offset const own = At.At(u, 0);
				Ground const & ground = Before.At(own.X, own.Y);
				if (!Is_Long_Shore(ground.Shore)) continue;
				bool const is_along_x = At.Along().X != 0;
				int const step = (is_along_x ? ground.SubTile % 2 : ground.SubTile / 2) == 0 ? 1 : -1;
				Offset const half = {own.X + (is_along_x ? step : 0), own.Y + (is_along_x ? 0 : step)};
				if (Of[Before.Index(half.X, half.Y)] != NOTHING) continue;
				Offset const sea = {half.X + At.Out().X, half.Y + At.Out().Y};
				int const set = ground.IsWall ? HalfCliff::FURTHER_SEA_WALLS : PLAIN_SHORE;
				int const piece = HalfCliff::SHORE_STRAIGHT[order];
				bool const is_laid = Put_Piece({half, sea}, [&](Offset const & cell, int, int subtile) {
					Ground const & old = Before.At(cell.X, cell.Y);
					return(Put_Cell(cell, set, piece, subtile, HALF, old.Is, old.Level, old.Ramp));
				});
				if (!is_laid) return(Fault::PIECES);
			}
			return(Fault::NONE);
		}

		bool Is_Open_Water(Offset const & cell) const
		{
			Ground const & ground = Before.At(cell.X, cell.Y);
			if (!ground.IsOpenWater || ground.Level != Level) return false;
			// Leave a cell of water beside existing rocks and bridge works.
			for (int y = -1; y <= 1; ++y) {
				for (int x = -1; x <= 1; ++x) {
					if (Before.At(cell.X + x, cell.Y + y).Is == Land::CLOSED) return false;
				}
			}
			return true;
		}

		Fault Lay_Deck(Plan const & plan)
		{
			auto is_deck = [&plan](int u, int v) {
				return(std::any_of(plan.Deck.begin(), plan.Deck.end(), [=](Spot const & spot) { return(spot.U == u && spot.V == v); }));
			};
			auto is_head = [&plan](int u) {
				return(std::any_of(plan.Fronts.begin(), plan.Fronts.end(), [=](FrontPiece const & front) {
					return(front.U == u && (front.Is == Front::HEAD || front.Is == Front::PIER));
				}));
			};
			for (Spot const & spot : plan.Deck) {
				int on = 0;
				for (Offset const & step : {Offset{1, 0}, Offset{-1, 0}, Offset{0, 1}, Offset{0, -1}}) {
					if (is_deck(spot.U + step.X, spot.V + step.Y) || (step.Y < 0 && spot.V == 2 && is_head(spot.U))) {
						on |= 1 << (int)At.Side(step.X, step.Y);
					}
				}
				Offset const cell = At.At(spot.U, spot.V);
				if (!Is_Open_Water(cell)) return(Fault::WATER);
				if (on == 0 || !Put_Cell(cell, HalfCliff::FURTHER_WHARVES, on, 0, DECK, Land::GROUND, Level + 1, 0)) return(Fault::PIECES);
			}
			for (FrontPiece const & front : plan.Fronts) {
				if (is_head(front.U) && !is_deck(front.U, 2)) return(Fault::PIECES);
			}
			for (Spot const & spot : plan.Piles) {
				Offset const cell = At.At(spot.U, spot.V);
				if (!Is_Open_Water(cell)) return(Fault::WATER);
				if (!Put_Cell(cell, HalfCliff::FURTHER_WHARVES, 0, 0, CLOSED_WORK, Land::CLOSED, Level, 0)) return(Fault::PIECES);
			}
			return(Fault::NONE);
		}

		Fault Lay_Rafts(Plan const & plan)
		{
			for (RaftPiece const & raft : plan.Rafts) {
				bool const is_gangway = raft.Is == Raft::GANGWAY_PLUS || raft.Is == Raft::GANGWAY_MINUS;
				int const du = raft.Is == Raft::SEAWARD ? 0 : raft.Is == Raft::GANGWAY_MINUS ? -1 : 1;
				int const dv = raft.Is == Raft::SEAWARD ? 1 : 0;
				std::vector<Offset> const cells = {At.At(raft.U, raft.V), At.At(raft.U + du, raft.V + dv)};
				if (!Is_Open_Water(cells[0]) || !Is_Open_Water(cells[1])) return(Fault::WATER);
				int piece = cells[0].Y == cells[1].Y ? 0 : 1;
				if (is_gangway) {
					Offset const deck = At.At(raft.U - du, raft.V);
					if (Of[Before.Index(deck.X, deck.Y)] != DECK) return(Fault::PIECES);
					piece = 2 + (int)At.Side(-du, 0);
				}
				bool const is_laid = Put_Piece(cells, [&](Offset const & cell, int, int subtile) {
					return(Put_Cell(cell, HalfCliff::FURTHER_FLOATS, piece, subtile, CLOSED_WORK, Land::CLOSED, Level, 0));
				});
				if (!is_laid) return(Fault::PIECES);
			}
			return(Fault::NONE);
		}

		Fault Lay_Mole(Plan const & plan)
		{
			// The sides a piece goes on to, as bits in the order of Way: along x, along y, four bends, four ends.
			constexpr int PIECES[] = {2 | 8, 1 | 4, 1 | 2, 2 | 4, 4 | 8, 1 | 8, 1, 2, 4, 8};
			if (plan.Mole.empty()) return Fault::NONE;
			Spot const root = plan.Mole.front();
			Offset const land = At.At(root.U, 0);
			Offset const sea = At.At(root.U, 1);
			Ground const & shore = Before.At(land.X, land.Y);
			Ground const & edge = After.At(sea.X, sea.Y);
			if (root.V != 2 || Water_Beside(shore) != At.Water || shore.IsBarred || shore.IsEnd
				|| shore.Is == Land::CLOSED || shore.Level != Level || edge.Level != Level
				|| (edge.Is != Land::WATER && edge.Is != Land::BEACH)) return Fault::SHORE;
			for (int i = 0; i < int(plan.Mole.size()); ++i) {
				Spot const & spot = plan.Mole[i];
				if (i > 0 && std::abs(spot.U - plan.Mole[i - 1].U) + std::abs(spot.V - plan.Mole[i - 1].V) != 1) {
					return Fault::PIECES;
				}
				int on = i == 0 ? 1 << int(At.Side(0, -1)) : 0;
				for (int const k : {i - 1, i + 1}) {
					if (k >= 0 && k < (int)plan.Mole.size()) on |= 1 << (int)At.Side(plan.Mole[k].U - spot.U, plan.Mole[k].V - spot.V);
				}
				int const piece = (int)(std::find(std::begin(PIECES), std::end(PIECES), on) - std::begin(PIECES));
				Offset const cell = At.At(spot.U, spot.V);
				if (!Is_Open_Water(cell)) return(Fault::WATER);
				if (piece >= (int)std::size(PIECES) || !Put_Cell(cell, HalfCliff::FURTHER_BREAKWATERS, piece, 0, MOLE, Land::CLOSED, Level, 0)) return(Fault::PIECES);
			}
			return(Fault::NONE);
		}

		Fault Lay_Objects(Plan const & plan)
		{
			for (Berth const & berth : plan.Berths) {
				int const line = berth.Line < 0 ? -1 : Find_Line(Things, berth.Line, berth, At);
				if (line < 0) return(Fault::ROOM);
				Item const & item = Things[line];
				if ((item.Places & berth.Places & LIGHT) != 0
					&& (plan.Mole.empty() || berth.U != plan.Mole.back().U || berth.V != plan.Mole.back().V)) return Fault::ROOM;
				bool const is_along_x = At.Along().X != 0;
				int const cells_along = is_along_x ? item.Width : item.Height;
				int const cells_out = is_along_x ? item.Height : item.Width;
				Object object = {line, INT_MAX, INT_MAX};
				for (int v = 0; v < cells_out; v++) {
					for (int u = 0; u < cells_along; u++) {
						Offset const cell = At.At(berth.U + u, berth.V + v);
						if (!Before.Is_Inside(cell.X, cell.Y)) return(Fault::ROOM);
						int const index = Before.Index(cell.X, cell.Y);
						Fault const fault = Find_Room(index, item.Places & berth.Places);
						if (fault != Fault::NONE) return(fault);
						if ((item.Places & berth.Places & (MOORED | SUNK)) != 0 && Before.Cells[index].Is != Land::WATER) {
							Ground water = Before.Cells[index];
							water.Is = Land::WATER;
							Made.Puts.push_back({cell.X, cell.Y, PLAIN_WATER, 0, 0, water});
						}
						After.Cells[index].Is = Land::CLOSED;
						Mine[index] = 1;
						object.X = std::min(object.X, cell.X);
						object.Y = std::min(object.Y, cell.Y);
					}
				}
				Made.Objects.push_back(object);
			}
			return(Fault::NONE);
		}

		// May something stand or lie on this cell?
		Fault Find_Room(int index, unsigned places) const
		{
			Ground const & old = Before.Cells[index];
			Ground const & now = After.Cells[index];
			bool const is_bare = Of[index] == NOTHING && Mine[index] == 0 && old.IsFree && old.Level == Level && old.Ramp == 0;
			if ((places & (MOORED | SUNK)) != 0) {
				return(Of[index] == NOTHING && Mine[index] == 0 && Is_Open_Water(Cell_Of(index)) ? Fault::NONE : Fault::WATER);
			}
			if ((places & LIGHT) != 0) {
				return(Of[index] == MOLE ? Fault::NONE : Fault::ROOM);
			}
			if ((places & (GEAR | CRANE)) != 0 && (Of[index] == DECK || Of[index] == QUAY) && now.Is == Land::GROUND) {
				return(Fault::NONE);
			}
			if ((places & BEACH) != 0 && is_bare && old.Is == Land::BEACH) {
				return(Fault::NONE);
			}
			return((places & ~LIGHT) != 0 && is_bare && old.Is == Land::GROUND ? Fault::NONE : Fault::ROOM);
		}

		void Measure_Box(void)
		{
			BoxLeft = BoxTop = INT_MAX;
			BoxRight = BoxBottom = INT_MIN;
			for (int i = 0; i < (int)Mine.size(); i++) {
				if (Mine[i] == 0) continue;
				Offset const cell = Cell_Of(i);
				BoxLeft = std::min(BoxLeft, cell.X);
				BoxTop = std::min(BoxTop, cell.Y);
				BoxRight = std::max(BoxRight, cell.X);
				BoxBottom = std::max(BoxBottom, cell.Y);
			}
			BoxLeft = std::max(BoxLeft - ROUND, Before.Left);
			BoxTop = std::max(BoxTop - ROUND, Before.Top);
			BoxRight = std::min(BoxRight + ROUND, Before.Left + Before.Width - 1);
			BoxBottom = std::min(BoxBottom + ROUND, Before.Top + Before.Height - 1);
		}

		bool Is_In_Box(int x, int y) const { return(x >= BoxLeft && y >= BoxTop && x <= BoxRight && y <= BoxBottom); }
		bool Is_On_Rim(Offset const & cell) const { return(cell.X == BoxLeft || cell.Y == BoxTop || cell.X == BoxRight || cell.Y == BoxBottom); }

		/*
		 * Numbers the areas that hang together, from 1 on, 0 for every other cell. By the sides of cells alone a way counts that
		 * squeezes through nowhere.
		 */
		std::vector<int> Areas_Of(Board const & board, unsigned kinds, bool is_over_corners) const
		{
			std::vector<int> areas(board.Cells.size(), 0);
			std::vector<int> line;
			int number = 0;
			for (int y = BoxTop; y <= BoxBottom; y++) {
				for (int x = BoxLeft; x <= BoxRight; x++) {
					int const first = board.Index(x, y);
					if (areas[first] != 0 || !Is_In(board.Cells[first], kinds)) continue;
					areas[first] = ++number;
					line.assign(1, first);
					for (size_t i = 0; i < line.size(); i++) {
						int const from = line[i];
						Offset const cell = Cell_Of(from);
						For_Beside(cell, is_over_corners, [&](int next) {
							if (areas[next] == 0 && Is_In(board.Cells[next], kinds) && Is_Step(board.Cells[from], board.Cells[next])) {
								areas[next] = number;
								line.push_back(next);
							}
						});
					}
				}
			}
			return(areas);
		}

		template<class Work>
		void For_Beside(Offset const & cell, bool is_over_corners, Work && work) const
		{
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if ((dx == 0 && dy == 0) || (!is_over_corners && dx != 0 && dy != 0) || !Is_In_Box(cell.X + dx, cell.Y + dy)) continue;
					work(Before.Index(cell.X + dx, cell.Y + dy));
				}
			}
		}

		// Has one of the old areas come apart?
		static bool Is_Apart(std::vector<int> const & before, std::vector<int> const & after)
		{
			std::vector<int> now;
			for (size_t i = 0; i < before.size(); i++) {
				if (before[i] == 0 || after[i] == 0) continue;
				if ((int)now.size() <= before[i]) now.resize((size_t)before[i] + 1, 0);
				if (now[before[i]] == 0) now[before[i]] = after[i];
				if (now[before[i]] != after[i]) return(true);
			}
			return(false);
		}

		Fault Check_Areas(void) const
		{
			for (unsigned const kinds : {WALK, HOVER, SHIP}) {
				std::vector<int> const after = Areas_Of(After, kinds, false);
				if (Is_Apart(Areas_Of(Before, kinds, false), after)) return(Fault::APART);
				if (kinds != WALK) continue;
				std::vector<unsigned char> is_home;
				for (size_t i = 0; i < after.size(); i++) {
					if (after[i] >= (int)is_home.size()) is_home.resize((size_t)after[i] + 1, 0);
					if (Before.Cells[i].IsReached && Mine[i] == 0) is_home[after[i]] = 1;
				}
				for (size_t i = 0; i < after.size(); i++) {
					if (after[i] != 0 && Of[i] != NOTHING && Of[i] != HALF && is_home[after[i]] == 0) return(Fault::LOST);
				}
			}
			return(Fault::NONE);
		}

		// The deck is left by the slopes of its heads alone, also over the corners of cells.
		Fault Check_Edge(void) const
		{
			for (int i = 0; i < (int)Of.size(); i++) {
				if (Of[i] != DECK) continue;
				bool is_open = false;
				For_Beside(Cell_Of(i), true, [&](int next) {
					Ground const own = {Land::GROUND, After.Cells[i].Level};
					is_open = is_open || (Of[next] != DECK && Of[next] != SLOPE && Is_In(After.Cells[next], HOVER) && Is_Step(own, After.Cells[next]));
				});
				if (is_open) return(Fault::EDGE);
			}
			return(Fault::NONE);
		}

		std::vector<int> Wide_Water(Board const & board) const
		{
			Board wide = board;
			for (int y = BoxTop; y <= BoxBottom; y++) {
				for (int x = BoxLeft; x <= BoxRight; x++) {
					bool is_wide = board.At(x, y).Is == Land::WATER;
					for (int k = 0; k < 9 && is_wide; k++) {
						is_wide = board.At(x + k % 3 - 1, y + k / 3 - 1).Is == Land::WATER;
					}
					if (!is_wide) wide.Cells[wide.Index(x, y)].Is = Land::CLOSED;
				}
			}
			return(Areas_Of(wide, SHIP, false));
		}

		// Places of free water beside a shore in which a shipyard has room. None on the sea cells of a quay.
		int Count_Yards(Board const & board) const
		{
			int count = 0;
			for (int y = BoxTop; y + YARD - 1 <= BoxBottom; y++) {
				for (int x = BoxLeft; x + YARD - 1 <= BoxRight; x++) {
					bool is_free = true;
					for (int k = 0; k < YARD * YARD && is_free; k++) {
						Ground const & ground = board.At(x + k % YARD, y + k / YARD);
						is_free = ground.Is == Land::WATER && (&board == &Before || Of[Before.Index(x + k % YARD, y + k / YARD)] != QUAY);
					}
					bool is_by_shore = false;
					for (int dy = -1; dy <= YARD && is_free && !is_by_shore; dy++) {
						for (int dx = -1; dx <= YARD && !is_by_shore; dx++) {
							bool const is_rim = dx < 0 || dy < 0 || dx == YARD || dy == YARD;
							Ground const & ground = board.At(x + dx, y + dy);
							is_by_shore = is_rim && ground.Shore >= 0 && (ground.Is == Land::BEACH || ground.Is == Land::WATER);
						}
					}
					count += is_by_shore ? 1 : 0;
				}
			}
			return(count);
		}

		Fault Check_Ships(void) const
		{
			if (Is_Apart(Wide_Water(Before), Wide_Water(After))) return(Fault::SHIPS);
			return(Count_Yards(After) * 2 < Count_Yards(Before) ? Fault::YARDS : Fault::NONE);
		}

		std::vector<int> Steps_From(Board const & board, int from) const
		{
			std::vector<int> steps(board.Cells.size(), -1);
			std::vector<int> line(1, from);
			steps[from] = 0;
			for (size_t i = 0; i < line.size(); i++) {
				int const at = line[i];
				For_Beside(Cell_Of(at), true, [&](int next) {
					if (steps[next] < 0 && Is_In(board.Cells[next], WALK) && Is_Step(board.Cells[at], board.Cells[next])) {
						steps[next] = steps[at] + 1;
						line.push_back(next);
					}
				});
			}
			return(steps);
		}

		// Does a way on land from one side of the harbor to another get longer?
		Fault Check_Ways(void) const
		{
			constexpr int POINTS = 12;
			std::vector<int> rim;
			for (int i = 0; i < (int)Before.Cells.size(); i++) {
				Offset const cell = Cell_Of(i);
				if (Is_In_Box(cell.X, cell.Y) && Is_On_Rim(cell) && Is_In(Before.Cells[i], WALK)) rim.push_back(i);
			}
			std::vector<int> points;
			for (size_t i = 0; i < rim.size(); i += std::max<size_t>(1, rim.size() / POINTS)) {
				points.push_back(rim[i]);
			}
			for (int const from : points) {
				std::vector<int> const before = Steps_From(Before, from);
				std::vector<int> const after = Steps_From(After, from);
				for (int const to : rim) {
					if (before[to] >= 0 && (after[to] < 0 || after[to] > before[to] + DETOUR)) return(Fault::AROUND);
				}
			}
			return(Fault::NONE);
		}

		// Finds the ground to keep bare: the harbor with one cell round it, and from every head and ramp the way to open country.
		Fault Open_Ways(Plan const & plan)
		{
			constexpr int NARROW = 3;		// Rock or water so near to the way makes a place narrow.
			std::vector<unsigned char> bare(Mine.size(), 0);
			std::vector<unsigned char> open(Mine.size(), 0);
			auto mark = [this](std::vector<unsigned char> & marks, int index) {
				marks[index] = 1;
				For_Beside(Cell_Of(index), true, [&marks](int next) { marks[next] = 1; });
			};
			for (int i = 0; i < (int)Mine.size(); i++) {
				if (Mine[i] != 0) mark(bare, i);
			}
			auto is_narrow = [&](int index) {
				Offset const cell = Cell_Of(index);
				for (int y = -NARROW; y <= NARROW; y++) {
					for (int x = -NARROW; x <= NARROW; x++) {
						Ground const & ground = After.At(cell.X + x, cell.Y + y);
						bool const is_mine = After.Is_Inside(cell.X + x, cell.Y + y) && Mine[After.Index(cell.X + x, cell.Y + y)] != 0;
						if (ground.Is != Land::GROUND && !is_mine) return(true);
					}
				}
				return(false);
			};
			for (FrontPiece const & front : plan.Fronts) {
				if (front.Is != Front::HEAD && front.Is != Front::PIER && front.Is != Front::RAMP) continue;
				Offset const start = At.At(front.U, 0);
				std::vector<int> back(Mine.size(), -1);
				std::vector<int> line(1, After.Index(start.X, start.Y));
				back[line[0]] = line[0];
				int end = -1;
				for (size_t i = 0; i < line.size() && end < 0; i++) {
					int const at = line[i];
					if (Mine[at] == 0 && !is_narrow(at)) {
						end = at;
						break;
					}
					For_Beside(Cell_Of(at), false, [&](int next) {
						if (back[next] < 0 && (int)line.size() < LONGEST_WAY_IN && Of[next] != DECK && Is_In(After.Cells[next], WALK) && Is_Step(After.Cells[at], After.Cells[next])) {
							back[next] = at;
							line.push_back(next);
						}
					});
				}
				for (int at = end; at >= 0; at = back[at] == at ? -1 : back[at]) {
					mark(open, at);
				}
			}

			// The deck is reached from the country round the harbor, not only from its own yard.
			std::vector<int> const areas = Areas_Of(After, WALK, true);
			std::vector<unsigned char> is_country;
			for (int i = 0; i < (int)areas.size(); i++) {
				if (areas[i] >= (int)is_country.size()) is_country.resize((size_t)areas[i] + 1, 0);
				if (areas[i] != 0 && Before.Cells[i].IsReached && Mine[i] == 0 && Is_On_Rim(Cell_Of(i))) is_country[areas[i]] = 1;
			}
			for (int i = 0; i < (int)areas.size(); i++) {
				if (Of[i] == DECK && After.Cells[i].Is == Land::GROUND && is_country[areas[i]] == 0) return(Fault::LOST);
			}

			for (int i = 0; i < (int)Mine.size(); i++) {
				if (bare[i] != 0) {
					Made.Bare.push_back(Cell_Of(i));
				} else if (open[i] != 0 && After.Cells[i].Is == Land::GROUND) {
					Made.Open.push_back(Cell_Of(i));
				}
			}
			return(Fault::NONE);
		}

		Table const & Things;
		std::vector<Offset> const & Starts;
		Frame At;
		int OwnFront;
		int Level = 0;
		Board Before;
		Board After;
		std::vector<What> Of;
		std::vector<unsigned char> Mine;
		int BoxLeft = 0;
		int BoxTop = 0;
		int BoxRight = 0;
		int BoxBottom = 0;
		Harbor Made;
	};

	// ---- The search for a place ----

	// A building by the water. Its number is the one Ground::Front has.
	struct House
	{
		Offset At;
		int Number;
	};

	// What the generator knows of the map.
	struct Country
	{
		Board Area;
		std::vector<Offset> Starts;
		std::vector<Offset> Settled;		// where houses stand
		std::vector<House> Canneries;
		std::vector<Offset> Taken;			// the harbors laid so far
		std::vector<Offset> Refused;		// places whose quay no road reaches
		RMGSymmetry::Mode Mode = RMGSymmetry::Mode::None;
		int Sum = 0;
	};

	inline int Cells_To(Offset const & cell, std::vector<Offset> const & list)
	{
		int nearest = 999;
		for (Offset const & other : list) {
			nearest = std::min(nearest, std::max(std::abs(cell.X - other.X), std::abs(cell.Y - other.Y)));
		}
		return(nearest);
	}

	// Lays a plan on every side of the map. The faults of any side count.
	inline Fault Lay_On_All_Sides(Country const & map, Table const & table, Sort sort, Frame const & frame, Plan const & plan, bool is_checked, std::vector<Harbor> & harbors)
	{
		harbors.clear();
		std::vector<Offset> others;
		for (int copy = 0; copy < RMGSymmetry::Copy_Count(map.Mode); copy++) {
			Frame const own = Copy_Of(frame, map.Sum, map.Mode, copy);
			if (Cells_To({own.X, own.Y}, others) < HARBOR_ROOM) return(Fault::START);
			others.push_back({own.X, own.Y});
			int front = -1;
			int nearest = CANNERY_REACH + 1;
			for (House const & house : map.Canneries) {
				int const away = Cells_To({own.X, own.Y}, {house.At});
				if (sort == Sort::CANNERY && away < nearest) {
					nearest = away;
					front = house.Number;
				}
			}
			Builder builder(map.Area, table, map.Starts, own, front);
			Fault fault = builder.Lay(plan);
			if (fault == Fault::NONE && is_checked) fault = builder.Check(plan);
			if (fault != Fault::NONE) return(fault);
			harbors.push_back(builder.Result());
		}
		return(Fault::NONE);
	}

	/*
	 * Settles what lies in the berths of a part: one line of the table for each, by their weights, of those not refused before.
	 * False when nothing is left for one of them.
	 */
	template<class Roll>
	bool Fill_Berths(Plan & part, Table const & table, Frame const & frame, std::vector<int> const & refused, Roll && roll)
	{
		for (Berth & berth : part.Berths) {
			std::vector<int> lines;
			int sum = 0;
			for (int i = 0; i < (int)table.size(); i++) {
				if ((table[i].Places & berth.Places) == 0 || table[i].Width <= 0 || Find_Line(table, i, berth, frame) != i
					|| std::max(table[i].Width, table[i].Height) < berth.Least || std::max(table[i].Width, table[i].Height) > berth.Most
					|| std::find(refused.begin(), refused.end(), i) != refused.end()) continue;
				lines.push_back(i);
				sum += table[i].Weight;
			}
			if (lines.empty()) return(false);
			int left = roll(1, sum);
			for (int const line : lines) {
				berth.Line = line;
				left -= table[line].Weight;
				if (left <= 0) break;
			}
		}
		return(true);
	}

	// What came of the search, for the log.
	struct Report
	{
		int Sites = 0;
		int Tried = 0;
		int Poor = 0;					// too little fitted round it
		int Faults[(int)Fault::AROUND + 1] = {};
	};

	/*
	 * Finds the best place for a harbor of a sort: near to houses, with open water before it. Gives the harbor on every side of
	 * the map, or an empty list.
	 */
	template<class Roll>
	std::vector<Harbor> Find_Harbor(Country const & map, Table const & table, Sort sort, Report & report, Roll && roll, Style style = Style::COASTAL)
	{
		constexpr int BY_HOUSES = 40;		// Houses farther away than this count no more,
		constexpr int DEEP = 12;			// nor does more open water.
		int const max_shore = style == Style::TOKYO ? 18 : DEEP;
		constexpr int KINDS_TRIED = 3;		// Things tried in one berth.
		constexpr int REFUSED_ROOM = 6;		// Cells kept from a place that was refused.
		constexpr int REACHES[] = {5, 6, 4};
		struct Site
		{
			bool HasRoad;
			int Score;
			int Turn;
			Frame At;
			int Length;
			bool IsWalled;
			int Reach;
		};

		std::vector<Offset> canneries;
		for (House const & house : map.Canneries) {
			canneries.push_back(house.At);
		}
		std::vector<Site> sites;
		Board const & land = map.Area;
		for (int y = land.Top; y < land.Top + land.Height; y++) {
			for (int x = land.Left; x < land.Left + land.Width; x++) {
				Ground const & ground = land.At(x, y);
				Way const water = Water_Beside(ground);
				if (water == Way::ANY || ground.Is == Land::CLOSED || ground.IsBarred || ground.IsEnd || !RMGSymmetry::Is_Canonical_Cell({x, y}, map.Sum, map.Mode)) continue;
				Offset const out = Step(water);
				if ((!ground.IsReached && !land.At(x - out.X, y - out.Y).IsReached) || Cells_To({x, y}, map.Taken) < HARBOR_ROOM
					|| Cells_To({x, y}, map.Refused) < REFUSED_ROOM || Cells_To({x, y}, map.Starts) < START_ROOM || (sort == Sort::CANNERY && Cells_To({x, y}, canneries) > CANNERY_REACH)) continue;
				int deep = 0;
				while (deep < DEEP && land.At(x + out.X * (deep + 2), y + out.Y * (deep + 2)).IsOpenWater) {
					deep++;
				}
				for (int const dir : {1, -1}) {
					Frame const frame = {x, y, water, dir};
					int length = 0;
					for (;; length++) {
						Offset const cell = frame.At(length, 0);
						Ground const & next = land.At(cell.X, cell.Y);
						if (length > max_shore || Water_Beside(next) != water || next.IsWall != ground.IsWall || next.IsBarred || next.IsEnd || next.Level != ground.Level) break;
					}
					int flat = 0;
					int approach = ground.IsWall ? 9 : 0;
					for (int u = 0; u < std::min(length, 8); ++u) {
						for (int back = 1; back <= 8; ++back) {
							Offset const at = frame.At(u, -back);
							Ground const & rear = land.At(at.X, at.Y);
							if (rear.Is != Land::GROUND || rear.Ramp != 0 || rear.Level != ground.Level || !rear.IsReached) continue;
							if (rear.IsFree) ++flat;
							if (rear.IsRoad) approach = std::max(approach, 9 - back);
						}
					}
					int shelter = 0;
					for (int side : {-1, 1}) {
						for (int distance = 5; distance <= DEEP; ++distance) {
							Offset const at = frame.At(side * distance, 5);
							Ground const & flank = land.At(at.X, at.Y);
							if (flank.Shore >= 0 || flank.Is == Land::GROUND) {
								shelter += DEEP + 1 - distance;
								break;
							}
						}
					}
					int const nearby = std::max(0, BY_HOUSES - Cells_To({x, y}, map.Settled));
					// A quay with a road behind it comes before any other; a landing on the beach needs none.
					bool const has_road = sort != Sort::LANDING && approach > 0;
					int const score = nearby * 2 + flat / 3 + approach * 2 + shelter + std::min(deep, 7);
					for (int const reach : REACHES) {
						Design design;
						if (!Draw(sort, length, reach, ground.IsWall, design, style)) break;
						sites.push_back({has_road, score, roll(0, 250), frame, length, ground.IsWall, reach});
					}
				}
			}
		}
		std::stable_sort(sites.begin(), sites.end(), [](Site const & a, Site const & b) { return(a.HasRoad != b.HasRoad ? a.HasRoad : a.Score != b.Score ? a.Score > b.Score : a.Turn < b.Turn); });
		report.Sites = (int)sites.size();

		std::vector<Harbor> harbors;
		for (Site const & site : sites) {
			if (report.Tried >= TRIES) break;
			Design design;
			Draw(sort, site.Length, site.Reach, site.IsWalled, design, style);
			Fault fault = Lay_On_All_Sides(map, table, sort, site.At, design.Core, false, harbors);
			if (fault == Fault::NONE) {
				report.Tried++;
				fault = Lay_On_All_Sides(map, table, sort, site.At, design.Core, true, harbors);
			}
			if (fault != Fault::NONE) {
				report.Faults[(int)fault]++;
				continue;
			}
			Plan plan = design.Core;
			std::vector<Harbor> best = harbors;
			int fitting = 0;
			for (std::vector<Plan> const & ways : design.Parts) {
				bool is_in = false;
				for (int way = 0; way < (int)ways.size() && !is_in; way++) {
					std::vector<int> refused;
					for (int tries = 0; tries < (ways[way].Berths.empty() ? 1 : KINDS_TRIED) && !is_in; tries++) {
						Plan part = ways[way];
						if (!Fill_Berths(part, table, site.At, refused, roll)) break;
						for (Berth const & berth : part.Berths) {
							refused.push_back(berth.Line);
						}
						Plan const more = Joined(plan, part);
						if (Lay_On_All_Sides(map, table, sort, site.At, more, false, harbors) == Fault::NONE
							&& Lay_On_All_Sides(map, table, sort, site.At, more, true, harbors) == Fault::NONE) {
							plan = more;
							best = harbors;
							is_in = true;
						}
					}
				}
				fitting += is_in ? 1 : 0;
			}
			if (fitting >= design.Needs) return(best);
			report.Poor++;
		}
		return(std::vector<Harbor>());
	}

	// How many harbors a map of so many cells may have on each of its sides.
	constexpr int Most_Harbors(int cells, int copies)
	{
		int const all = cells < 15000 ? 1 : cells < 30000 ? 2 : 3;
		return(std::max(1, all / std::max(1, copies)));
	}
}
