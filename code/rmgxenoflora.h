/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgundergrowth.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

// Rules of the random map generator for the plants Tiberium brings with it: the list [XenoFlora] of the rules, which species a map
// has, how many colonies stand at a field, and how a colony stands. A colony is of one species: a big plant with middle and small
// ones round it. Species of the shores and of the blue fields are not drawn: they stand wherever there is a shore or such a field.
//
// As for the undergrowth, whole numbers only and every choice from the caller's roll(min, max).

namespace RMGXenoFlora
{
	// How grown a plant is, by its place in SIZES.
	constexpr int SMALL = 0;
	constexpr int MIDDLE = 1;
	constexpr int BIG = 2;
	constexpr int SIZE_COUNT = 3;

	// Where it stands, as bits.
	constexpr unsigned TIBERIUM = 1;		// near Tiberium
	constexpr unsigned CLOSE = 2;			// right beside it
	constexpr unsigned WATER = 4;			// by a swamp, a creek, a river or a lake
	constexpr unsigned SHORE = 8;			// on the shore of whatever holds water, the sea too, and not by a dry river
	constexpr unsigned BLUE_FIELD = 16;		// a single one in the heart of a field of blue Tiberium

	constexpr int TIBERIUM_REACH = 5;		// cells from Tiberium
	constexpr int CLOSE_REACH = 2;

	constexpr int FIELD_LEAST = 6;			// cells of a field that has any
	constexpr int SHORE_LEAST = 10;			// the same for a shore,
	constexpr int SHORE_CELLS = 30;			// how many of them bring one more colony,
	constexpr int SHORE_MOST = 12;			// and the most

	constexpr int LINES = 300;
	constexpr int MOST_SPRITES = 8;
	constexpr int COLONY_LEAST = 3;
	constexpr int COLONY_MOST = 7;
	constexpr int COLONY_REACH = 3;			// cells from the big one
	constexpr int COLONY_ROOM = 10;			// cells between two big ones


	// One line of the list.
	struct Plant
	{
		std::string Species;
		int Size = SMALL;
		std::vector<std::string> Sprites;	// terrain types that show it from different sides
		int Height = 0;						// in pixels
		int Weight = 0;
		unsigned Places = 0;
		bool IsSolid = false;				// Does it stop vehicles? Then no other one of these stands beside it.
	};

	using Table = std::vector<Plant>;


	/*
	 * Reads a line of the list: species, size, sprites, height, weight, where, blocks. Whatever is not exactly that is refused, for
	 * anyone may have written it.
	 */
	inline bool Read_Plant(std::string_view text, Plant & plant)
	{
		using RMGUndergrowth::Is_Word;
		using RMGUndergrowth::Next_Part;
		using RMGUndergrowth::Read_Bits;
		using RMGUndergrowth::Read_Number;
		constexpr std::string_view SIZES[SIZE_COUNT] = {"S", "M", "L"};
		constexpr std::string_view PLACES[] = {"tiberium", "close", "water", "shore", "bluefield"};

		plant = Plant();
		if (text.size() > 400 || std::count(text.begin(), text.end(), ',') != 6) return(false);
		std::string_view const species = Next_Part(text, ',');
		std::string_view const size = Next_Part(text, ',');
		std::string_view sprites = Next_Part(text, ',');
		if (!Is_Word(species)) return(false);
		plant.Species = species;
		plant.Size = (int)(std::find(SIZES, SIZES + SIZE_COUNT, size) - SIZES);
		if (plant.Size == SIZE_COUNT) return(false);
		bool is_more = true;
		while (is_more) {
			is_more = sprites.find('+') != std::string_view::npos;
			std::string_view const name = Next_Part(sprites, '+');
			if (!Is_Word(name) || (int)plant.Sprites.size() == MOST_SPRITES) return(false);
			plant.Sprites.emplace_back(name);
		}
		plant.Height = Read_Number(Next_Part(text, ','));
		plant.Weight = Read_Number(Next_Part(text, ','));
		plant.Places = Read_Bits(Next_Part(text, ','), PLACES);
		std::string_view const blocks = Next_Part(text, ',');
		plant.IsSolid = blocks == "yes";
		return(plant.Height >= 1 && plant.Height <= 200 && plant.Weight >= 1 && plant.Weight <= 100 && plant.Places != 0 && (blocks == "yes" || blocks == "no"));
	}


	// The lines of one species. It has a big plant, and a middle or a small one.
	struct Kind
	{
		int Lines[SIZE_COUNT] = {-1, -1, -1};
	};

	inline std::vector<Kind> Kinds_Of(Table const & table)
	{
		std::vector<Kind> kinds;
		for (int line = 0; line < (int)table.size(); line++) {
			auto const same = std::find_if(kinds.begin(), kinds.end(), [&](Kind const & kind) {
				return(std::any_of(kind.Lines, kind.Lines + SIZE_COUNT, [&](int own) { return(own >= 0 && table[own].Species == table[line].Species); }));
			});
			Kind & kind = (same != kinds.end()) ? *same : kinds.emplace_back();
			if (kind.Lines[table[line].Size] < 0) kind.Lines[table[line].Size] = line;
		}
		std::erase_if(kinds, [](Kind const & kind) { return(kind.Lines[BIG] < 0 || (kind.Lines[MIDDLE] < 0 && kind.Lines[SMALL] < 0)); });
		return(kinds);
	}


	inline bool Is_Of_Blue_Field(Table const & table, Kind const & kind)
	{
		return((table[kind.Lines[BIG]].Places & BLUE_FIELD) != 0);
	}

	inline bool Is_Of_Shore(Table const & table, Kind const & kind)
	{
		return(table[kind.Lines[BIG]].Places == SHORE);
	}

	// Does any of these species stand on a shore, if only among other places?
	inline bool Has_Shore(Table const & table, std::vector<Kind> const & kinds)
	{
		return(std::any_of(kinds.begin(), kinds.end(), [&](Kind const & kind) { return((table[kind.Lines[BIG]].Places & SHORE) != 0); }));
	}

	// Takes the species that are not drawn out of the list, and returns those of the sort asked for.
	template<class Test>
	std::vector<Kind> Take_Kinds(std::vector<Kind> & kinds, Test && test)
	{
		std::vector<Kind> taken;
		std::copy_if(kinds.begin(), kinds.end(), std::back_inserter(taken), test);
		std::erase_if(kinds, test);
		return(taken);
	}


	// Draws a place in a row of weights. -1 where they are all 0.
	template<class Roll>
	int Draw(std::vector<int> const & weights, Roll && roll)
	{
		int total = 0;
		for (int const weight : weights) total += weight;
		if (total <= 0) return(-1);
		int pick = (int)roll(0, total - 1);
		for (int i = 0; i < (int)weights.size(); i++) {
			pick -= weights[i];
			if (pick < 0) return(i);
		}
		return(-1);
	}

	// The species of one map, two or three of them, by the weights of their big plants.
	template<class Roll>
	std::vector<Kind> Choose_Kinds(Table const & table, std::vector<Kind> kinds, Roll && roll)
	{
		std::vector<Kind> chosen;
		for (int left = (int)roll(2, 3); left > 0 && !kinds.empty(); left--) {
			std::vector<int> weights;
			for (Kind const & kind : kinds) weights.push_back(table[kind.Lines[BIG]].Weight);
			int const pick = Draw(weights, roll);
			chosen.push_back(kinds[pick]);
			kinds.erase(kinds.begin() + pick);
		}
		return(chosen);
	}


	// How many colonies stand at a field of so many cells.
	template<class Roll>
	int Colonies_At(int cells, Roll && roll)
	{
		return(cells < FIELD_LEAST ? 0 : (int)roll(1, cells < 30 ? 1 : cells < 90 ? 2 : 3));
	}

	// How many colonies stand along the shores of a map that have so many cells.
	template<class Roll>
	int Shore_Colonies(int cells, Roll && roll)
	{
		if (cells < SHORE_LEAST) return(0);
		int const most = std::min(1 + cells / SHORE_CELLS, SHORE_MOST);
		return((int)roll((most + 1) / 2, most));
	}

	// The lines that may stand in a blue field of so many cells, the best first: the larger the field, the more its one has grown. Less
	// grown ones follow for where that finds no room. None for a mere patch.
	inline std::vector<int> Heart_Lines(Kind const & kind, int cells)
	{
		std::vector<int> lines;
		if (cells < FIELD_LEAST) return(lines);
		for (int size = cells < 25 ? SMALL : cells < 60 ? MIDDLE : BIG; size >= SMALL; size--) {
			if (kind.Lines[size] >= 0) lines.push_back(kind.Lines[size]);
		}
		if (lines.empty()) lines.push_back(kind.Lines[kind.Lines[MIDDLE] >= 0 ? MIDDLE : BIG]);
		return(lines);
	}


	struct Member
	{
		RMGUndergrowth::Offset At;		// from the big one
		int Line = -1;
		int Sprite = 0;
	};

	// The side a plant shows here: one that shows least among its neighbours of the colony, those of its own size before all.
	template<class Roll>
	int Pick_Sprite(Plant const & plant, int line, RMGUndergrowth::Offset const & at, std::vector<Member> const & colony, Roll && roll)
	{
		int const count = (int)plant.Sprites.size();
		int seen[MOST_SPRITES] = {};
		for (Member const & other : colony) {
			int const x = std::abs(other.At.X - at.X);
			int const y = std::abs(other.At.Y - at.Y);
			int const cells = std::max(x, y);
			if (cells <= 2 && other.Sprite < count) seen[other.Sprite] += (cells <= 1 ? 4 : 1) * (other.Line == line ? 8 : 1);
		}
		int const least = *std::min_element(seen, seen + count);
		int const first = (int)roll(0, count - 1);
		for (int i = 0; i < count; i++) {
			if (seen[(first + i) % count] == least) return((first + i) % count);
		}
		return(first);
	}

	/*
	 * Lays a colony round its big plant, a middle one first and then as the weights have it. fits(offset, plant) says whether that plant may
	 * stand there. Whatever stops vehicles keeps a cell free round it for others of that sort, so nothing here ever makes a wall. Empty where
	 * no three of them find room.
	 */
	template<class Roll, class Fits>
	std::vector<Member> Lay_Colony(Table const & table, Kind const & kind, Roll && roll, Fits && fits)
	{
		std::vector<Member> colony;
		int const wanted = (int)roll(COLONY_LEAST, COLONY_MOST);
		std::vector<RMGUndergrowth::Offset> const cells = RMGUndergrowth::Group_Cells(COLONY_REACH, roll);
		RMGUndergrowth::Offset const middle;
		Plant const & big = table[kind.Lines[BIG]];
		if (!fits(middle, big)) return(colony);
		colony.push_back(Member{middle, kind.Lines[BIG], Pick_Sprite(big, kind.Lines[BIG], middle, colony, roll)});
		auto const distance = [](RMGUndergrowth::Offset const & a, RMGUndergrowth::Offset const & b) { return(std::max(std::abs(a.X - b.X), std::abs(a.Y - b.Y))); };
		auto const has_room = [&](RMGUndergrowth::Offset const & cell, int line) {
			return(line >= 0 && std::none_of(colony.begin(), colony.end(), [&](Member const & other) {
				int const cells = distance(other.At, cell);
				return(cells == 0 || (cells == 1 && table[other.Line].IsSolid && table[line].IsSolid));
			}) && fits(cell, table[line]));
		};
		auto const add = [&](RMGUndergrowth::Offset const & cell, int line) { colony.push_back(Member{cell, line, Pick_Sprite(table[line], line, cell, colony, roll)}); };
		auto const first = std::find_if(cells.begin(), cells.end(), [&](RMGUndergrowth::Offset const & cell) { return(has_room(cell, kind.Lines[MIDDLE])); });
		if (first != cells.end()) add(*first, kind.Lines[MIDDLE]);
		for (RMGUndergrowth::Offset const & cell : cells) {
			if ((int)colony.size() == wanted) break;
			std::vector<int> weights;
			for (int const size : {SMALL, MIDDLE}) {
				int const line = kind.Lines[size];
				weights.push_back(has_room(cell, line) ? table[line].Weight : 0);
			}
			int const size = Draw(weights, roll);
			if (size < 0) continue;
			add(cell, kind.Lines[size == 0 ? SMALL : MIDDLE]);
		}
		if ((int)colony.size() < COLONY_LEAST) colony.clear();
		return(colony);
	}
}
