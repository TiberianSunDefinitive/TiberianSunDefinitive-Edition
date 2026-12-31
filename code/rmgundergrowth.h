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
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

// Rules of the random map generator for undergrowth: the plants a theater's control file lists, which of them grows
// where, how a group of them stands, and how Tiberium changes them and the trees.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), which draws from the map's own
// random numbers and takes both ends in, so a seed gives the same map on every machine.

namespace RMGUndergrowth
{
	// What a plant grows on, as bits. A cell has one of them.
	constexpr unsigned CLEAR = 1;
	constexpr unsigned GREEN = 2;
	constexpr unsigned ROUGH = 4;
	constexpr unsigned SAND = 8;
	constexpr unsigned SWAMP = 16;
	constexpr unsigned DRY = 32;			// the bed of a dry river

	// Where it grows, as bits. A cell can have several, but OPEN neither with WOOD nor with BANK or SHORE.
	constexpr unsigned OPEN = 1;
	constexpr unsigned WOOD = 2;			// among trees
	constexpr unsigned BANK = 4;			// by a river, a lake or a pool
	constexpr unsigned LOG = 8;				// beside a plant of the kind "log"
	constexpr unsigned SHORE = 16;			// on a beach
	constexpr unsigned TIBERIUM = 32;		// near Tiberium
	constexpr int PLACE_COUNT = 6;

	constexpr int LINES = 300;				// the plants a table may have
	constexpr int MOST_PLANTS = 700;		// and a map
	constexpr int CELLS_FOR_ONE = 20;


	// One line of the table. A plant is a type of the terrain objects, as the trees are.
	struct Plant
	{
		std::string Name;
		std::string Kind;		// plants of one kind stand together
		unsigned Grounds = 0;
		unsigned Places = 0;
		int Height = 0;			// in pixels; the tallest stands in the middle of a group
		int Clump = 1;			// how many stand together at most
		int Weight = 0;			// how often it is taken, against the others that fit
		bool IsSolid = false;	// Does it stop everybody? Then no other one stands beside it.
	};

	using Table = std::vector<Plant>;


	constexpr std::string_view Trimmed(std::string_view text)
	{
		while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
		while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
		return(text);
	}

	// Cuts the text in front of the next mark off. Without one that is all of it.
	constexpr std::string_view Next_Part(std::string_view & text, char mark)
	{
		std::size_t const at = text.find(mark);
		std::string_view const part = Trimmed(text.substr(0, at));
		text = (at == std::string_view::npos) ? std::string_view() : text.substr(at + 1);
		return(part);
	}

	// A name as the rules have them, short enough to take the ending of a stage.
	constexpr bool Is_Word(std::string_view text)
	{
		if (text.empty() || text.size() > 15) return(false);
		return(std::all_of(text.begin(), text.end(), [](char letter) {
			return((letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '_');
		}));
	}

	// Reads names out of a list, joined with +, as bits: the first name of the list is 1, the next one 2. 0 for anything else.
	template<std::size_t Count>
	constexpr unsigned Read_Bits(std::string_view text, std::string_view const (&names)[Count])
	{
		if (text.size() > 60) return(0);
		unsigned bits = 0;
		bool is_more = true;
		while (is_more) {
			is_more = text.find('+') != std::string_view::npos;
			std::string_view const name = Next_Part(text, '+');
			unsigned bit = 0;
			for (std::size_t i = 0; i < Count; i++) {
				if (names[i] == name) bit = 1u << i;
			}
			if (bit == 0) return(0);
			bits |= bit;
		}
		return(bits);
	}

	// Reads a whole number from 0 to 9999. -1 for anything else.
	constexpr int Read_Number(std::string_view text)
	{
		if (text.empty() || text.size() > 4) return(-1);
		int number = 0;
		for (char const digit : text) {
			if (digit < '0' || digit > '9') return(-1);
			number = number * 10 + (digit - '0');
		}
		return(number);
	}

	/*
	 * Reads a line of the table: name, kind, grounds, places, height, clump, weight, blocks. It comes from a file anyone
	 * may have written, so whatever is not exactly that is refused.
	 */
	inline bool Read_Plant(std::string_view text, Plant & plant)
	{
		constexpr std::string_view GROUNDS[] = {"clear", "green", "rough", "sand", "swamp", "dry"};
		constexpr std::string_view PLACES[PLACE_COUNT] = {"open", "wood", "bank", "log", "shore", "tiberium"};

		if (std::count(text.begin(), text.end(), ',') != 7) return(false);
		std::string_view const name = Next_Part(text, ',');
		std::string_view const kind = Next_Part(text, ',');
		if (!Is_Word(name) || !Is_Word(kind)) return(false);
		plant = Plant();
		plant.Name = name;
		plant.Kind = kind;
		plant.Grounds = Read_Bits(Next_Part(text, ','), GROUNDS);
		plant.Places = Read_Bits(Next_Part(text, ','), PLACES);
		plant.Height = Read_Number(Next_Part(text, ','));
		plant.Clump = Read_Number(Next_Part(text, ','));
		plant.Weight = Read_Number(Next_Part(text, ','));
		std::string_view const blocks = Next_Part(text, ',');
		plant.IsSolid = blocks == "yes";
		return(plant.Grounds != 0 && plant.Places != 0 && plant.Height >= 1 && plant.Height <= 200 && plant.Clump >= 1 && plant.Clump <= 20
			&& plant.Weight >= 1 && plant.Weight <= 100 && (blocks == "yes" || blocks == "no"));
	}


	// What is asked of a plant for a cell.
	struct Need
	{
		unsigned Ground = 0;
		unsigned Places = 0;
		int Lowest = 0;							// in pixels
		int Highest = 200;
		std::string_view Kind;					// empty: any
		bool IsLow = false;						// no solid ones
		bool IsInGroup = false;					// none that stand alone
		int const * Beside = NULL;				// the lines standing round the cell, not to be taken again
		int BesideCount = 0;
	};

	// Picks the line of a plant that fits by the weights. -1 without one.
	template<class Roll>
	int Choose_Plant(Table const & table, Need const & need, Roll && roll)
	{
		auto fits = [&](int line) {
			Plant const & plant = table[line];
			return((plant.Grounds & need.Ground) != 0 && (plant.Places & need.Places) != 0 && plant.Height >= need.Lowest && plant.Height <= need.Highest
				&& (need.Kind.empty() || plant.Kind == need.Kind) && !(need.IsLow && plant.IsSolid) && !(need.IsInGroup && plant.Clump == 1)
				&& std::find(need.Beside, need.Beside + need.BesideCount, line) == need.Beside + need.BesideCount);
		};
		int total = 0;
		for (int line = 0; line < (int)table.size(); line++) {
			total += fits(line) ? table[line].Weight : 0;
		}
		if (total <= 0) return(-1);
		int pick = (int)roll(0, total - 1);
		for (int line = 0; line < (int)table.size(); line++) {
			if (!fits(line)) continue;
			pick -= table[line].Weight;
			if (pick < 0) return(line);
		}
		return(-1);
	}


	// How many plants stand in a group round this one, itself included.
	template<class Roll>
	int Group_Size(Plant const & first, Roll && roll)
	{
		return((int)roll((first.Clump + 2) / 3, first.Clump));
	}

	struct Offset
	{
		int X = 0;
		int Y = 0;
	};

	/*
	 * The cells a group takes round its first plant, from the inside out. Some are left out, and one side of the group
	 * stays open.
	 */
	template<class Roll>
	std::vector<Offset> Group_Cells(int reach, Roll && roll)
	{
		struct Place
		{
			Offset At;
			int Order;
		};

		reach = std::clamp(reach, 1, 8);
		int const open = (int)roll(0, 7);
		constexpr Offset SIDES[8] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
		Offset const side = SIDES[open];
		std::vector<Place> places;
		for (int y = -reach; y <= reach; y++) {
			for (int x = -reach; x <= reach; x++) {
				int const square = x * x + y * y;
				int const towards = x * side.X + y * side.Y;
				if (square == 0 || square > reach * reach + 1 || (towards > 0 && 2 * towards * towards >= square * (side.X * side.X + side.Y * side.Y))) continue;
				if (roll(0, 99) < 25) continue;
				int const jitter = (int)roll(0, 5);
				places.push_back(Place{{x, y}, square * 2 + jitter});
			}
		}
		std::stable_sort(places.begin(), places.end(), [](Place const & a, Place const & b) { return(a.Order < b.Order); });
		std::vector<Offset> cells;
		for (Place const & place : places) cells.push_back(place.At);
		return(cells);
	}

	/*
	 * How tall a plant of a group may be, by the square of its distance to the first one: the sizes fall outward. Low
	 * growth counts as one height.
	 */
	constexpr int Highest_At(int first, int square)
	{
		return(square <= 2 ? std::max(first, 28) : square <= 5 ? std::max(first * 3 / 4, 28) : std::max(first / 2, 22));
	}

	/*
	 * How likely a group begins on a cell, against the others: plants stand thick by water, less so in the shade, and
	 * thinly in the open.
	 */
	constexpr int Moisture(unsigned ground, unsigned places)
	{
		if (ground == DRY) return(3);
		return((places & SHORE) != 0 ? 12 : (places & BANK) != 0 ? 8 : (places & WOOD) != 0 ? 4 : 1);
	}

	// How many plants a map takes, all its copies together.
	constexpr int Plant_Limit(int cells)
	{
		return(std::clamp(cells / CELLS_FOR_ONE, 0, MOST_PLANTS));
	}


	// What gathers at the feet of the mountains: one thing for three cells, boulders and plants of the woods.
	constexpr int FOOT_CELLS_FOR_ONE = 3;
	constexpr int MOST_AT_FEET = 160;
	constexpr int TONGUE_REACH = 2;			// cells the rough ground runs out from a mountain

	constexpr int Things_At_Feet(int cells)
	{
		return(std::clamp(cells / FOOT_CELLS_FOR_ONE, 0, MOST_AT_FEET));
	}


	constexpr int STAGES = 3;				// healthy, touched, changed
	constexpr int CHANGED_REACH = 2;		// cells from Tiberium
	constexpr int TOUCHED_REACH = 5;

	/*
	 * What Tiberium that many cells away has made of a plant. The belts are uneven: a few healthy ones live on inside,
	 * and a few touched ones run ahead.
	 */
	template<class Roll>
	int Stage_Of(int distance, Roll && roll)
	{
		int const chance = (int)roll(0, 99);
		if (distance <= CHANGED_REACH) return(chance < 75 ? 2 : chance < 93 ? 1 : 0);
		if (distance <= TOUCHED_REACH) return(chance < 10 ? 2 : chance < 75 ? 1 : 0);
		return(distance <= TOUCHED_REACH + 2 && chance < 12 ? 1 : 0);
	}


	// The undergrowth of a wood changes no further from a field than its trees do. The open Badlands keep the wide belts.
	constexpr int WOODS_CHANGED_REACH = 1;
	constexpr int WOODS_TOUCHED_REACH = 3;

	template<class Roll>
	int Woods_Stage_Of(int distance, Roll && roll)
	{
		int const chance = (int)roll(0, 99);
		if (distance <= WOODS_CHANGED_REACH) return(chance < 75 ? 2 : chance < 93 ? 1 : 0);
		return(distance <= WOODS_TOUCHED_REACH && chance < 60 ? 1 : 0);
	}


	// The generator's trees, TREE01 to TREE20: conifers, but for two dead trunks and two arbutus.
	constexpr int TREES = 20;
	constexpr int TREE_ROOM = 2;			// cells between two of one picture,
	constexpr int DEAD_ROOM = 3;			// and between two dead trunks

	constexpr bool Is_Dead_Tree(int tree)
	{
		return(tree == 12 || tree == 13);
	}

	constexpr bool Is_Conifer(int tree)
	{
		return(tree >= 1 && tree <= TREES && !Is_Dead_Tree(tree) && tree != 11 && tree != 18);
	}

	/*
	 * The picture a tree gets: its own, unless the same one stands close by or another dead trunk does. Then it is a
	 * conifer that is not among its neighbors, whose bits are 1 << tree.
	 */
	template<class Roll>
	int Tree_Of(int tree, unsigned beside, bool is_dead_near, Roll && roll)
	{
		if (((beside >> tree) & 1) == 0 && !(is_dead_near && Is_Dead_Tree(tree))) return(tree);
		int free[TREES];
		int count = 0;
		for (int other = 1; other <= TREES; other++) {
			if (Is_Conifer(other) && ((beside >> other) & 1) == 0) free[count++] = other;
		}
		return(count > 0 ? free[(int)roll(0, count - 1)] : tree);
	}

	// How far Tiberium reaches into a wood, in hundredths of a cell: most trees are changed up to the first of them, most are touched
	// up to the second, and single ones up to the last.
	constexpr int TREES_CHANGED = 150;
	constexpr int TREES_TOUCHED = 320;
	constexpr int TREES_LAST = 480;
	constexpr int TREE_REACH = 5;			// cells looked at round a tree, for the edge is ragged

	// The distance of two cells in hundredths of one.
	constexpr int Distance(int x, int y)
	{
		int const square = (x * x + y * y) * 10000;
		int root = 0;
		for (int bit = 1 << 14; bit > 0; bit >>= 1) {
			if ((root + bit) * (root + bit) <= square) root += bit;
		}
		return(root);
	}

	/*
	 * A slow noise over the cells of a map, from -100 to 100, that comes from one number. Its hills lie nine cells apart.
	 */
	constexpr int Slow_Noise(int x, int y, std::uint32_t salt)
	{
		constexpr int SIZE = 9;
		auto const knot = [salt](int i, int j) {
			std::uint32_t bits = salt ^ ((std::uint32_t)i * 0x9E3779B1u) ^ ((std::uint32_t)j * 0x85EBCA77u);
			bits = (bits ^ (bits >> 15)) * 0x2C1B3C6Du;
			bits = (bits ^ (bits >> 12)) * 0x297A2D39u;
			return((int)((bits ^ (bits >> 15)) % 201) - 100);
		};
		auto const share = [](int part) { return(part * part * (3 * SIZE - 2 * part)); };		// of SIZE * SIZE * SIZE
		constexpr int ALL = SIZE * SIZE * SIZE;
		int const i = std::max(x, 0) / SIZE;
		int const j = std::max(y, 0) / SIZE;
		int const u = share(std::max(x, 0) % SIZE);
		int const v = share(std::max(y, 0) % SIZE);
		int const upper = (knot(i, j) * (ALL - u) + knot(i + 1, j) * u) / ALL;
		int const lower = (knot(i, j + 1) * (ALL - u) + knot(i + 1, j + 1) * u) / ALL;
		return((upper * (ALL - v) + lower * v) / ALL);
	}

	/*
	 * Does the rough ground of a mountain's foot reach out this far here? It ends in tongues about three cells wide.
	 */
	constexpr bool Is_Tongue(int cells, int x, int y, std::uint32_t salt)
	{
		int const noise = Slow_Noise(3 * x, 3 * y, salt);
		return(cells <= 1 ? noise > -45 : cells <= TONGUE_REACH && noise > 20);
	}

	/*
	 * What Tiberium at a distance in hundredths of a cell has made of a tree. The noise moves the edge of the belt by up
	 * to 0.85 cells and a draw by another quarter cell.
	 */
	template<class Roll>
	int Tree_Stage(int distance, int noise, Roll && roll)
	{
		int const jitter = (int)roll(-25, 25);
		int const chance = (int)roll(0, 99);
		int const edge = distance + noise * 17 / 20 + jitter;
		if (edge < TREES_CHANGED && chance < 72) return(2);
		if (edge < TREES_TOUCHED && chance < 86) return(1);
		return(edge < TREES_LAST && chance < 18 ? 1 : 0);
	}
}
