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
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <vector>


// The rules of Habitat=: the kinds of ground an animal may be bound to, how a map's cells are sorted into them and
// whether a cell suits a type. Free of game types; habitatmap.h applies it to the running game.
namespace Habitat {

enum KindType : unsigned {
	KIND_WATER = 0x01,			// Any water cell.
	KIND_OPEN_WATER = 0x02,		// Water with no land or beach within OPEN_WATER_CELLS.
	KIND_SHORE = 0x04,			// Beach, and water next to land.
	KIND_SWAMP = 0x08,
	KIND_CLIFF_EDGE = 0x10,		// Level ground at the upper rim of a cliff.
	KIND_URBAN = 0x20,			// Pavement, paved road, tunnel mouths, and ground near a civilian building.
	KIND_AIR = 0x40,			// Every cell of the map.
	KIND_FALLS = 0x80,			// In a type's terms only: a cell stores its distance instead, as the range is the type's.
};

constexpr int OPEN_WATER_CELLS = 2;
constexpr int URBAN_CELLS = 3;
constexpr int DEFAULT_RANGE = 5;
constexpr int MAX_RANGE = 15;
constexpr int CLIFF_DROP = 2;		// Levels the ground falls beyond the rim; a half cliff is two.
constexpr int CLIFF_REACH = 4;		// Cells from the rim within which it has fallen.
constexpr std::uint8_t NO_FALLS = 0xFF;


/// What a type's rules section asks for.
struct Terms
{
	bool IsLocked = false;		// A Habitat= entry was read. With no kind left in it the type may stand nowhere.
	bool IsStormOnly = false;
	std::uint8_t Kinds = 0;
	std::uint8_t Range = DEFAULT_RANGE;

	bool operator == (Terms const & that) const = default;
};


/// What the map offers at one cell. Taken once from the map as it was loaded.
struct CellKinds
{
	std::uint8_t Kinds = 0;
	std::uint8_t FallCells = NO_FALLS;	// Distance to the nearest waterfall or dam; only wet cells and swamp have one.
};


/// The state of the game when a cell is judged.
struct Conditions
{
	bool IsSnowTheater = false;
	bool IsStorm = false;
	bool IsWaterNow = false;	// The cell's land type is water at this moment.
};


inline bool Same_Word(std::string_view a, std::string_view b)
{
	auto const lower = [](char c) { return((c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c); };
	return(a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return(lower(x) == lower(y)); }));
}


/// <summary>
/// Reads a Habitat= list. Names it does not know are skipped and counted in `unknown`.
/// </summary>
/// <returns>The kinds named. An empty entry or "none" binds the type to nothing: IsLocked stays false.</returns>
inline Terms Parse(std::string_view text, int * unknown = nullptr)
{
	static constexpr struct { std::string_view Name; unsigned Kind; } names[] = {
		{ "Water", KIND_WATER },
		{ "OpenWater", KIND_OPEN_WATER },
		{ "Shore", KIND_SHORE },
		{ "Swamp", KIND_SWAMP },
		{ "Falls", KIND_FALLS },
		{ "CliffEdge", KIND_CLIFF_EDGE },
		{ "Urban", KIND_URBAN },
		{ "Air", KIND_AIR },
	};
	Terms terms;
	int bad = 0;
	while (!text.empty()) {
		std::size_t const comma = std::min(text.find(','), text.size());
		std::string_view word = text.substr(0, comma);
		text.remove_prefix(std::min(comma + 1, text.size()));
		while (!word.empty() && (word.front() == ' ' || word.front() == '\t')) word.remove_prefix(1);
		while (!word.empty() && (word.back() == ' ' || word.back() == '\t')) word.remove_suffix(1);
		if (word.empty() || Same_Word(word, "none")) {
			continue;
		}
		terms.IsLocked = true;
		bool found = false;
		for (auto const & name : names) {
			if (Same_Word(word, name.Name)) {
				terms.Kinds |= std::uint8_t(name.Kind);
				found = true;
			}
		}
		if (!found) {
			bad++;
		}
	}
	if (unknown != nullptr) {
		*unknown = bad;
	}
	return(terms);
}


inline std::uint8_t Clamp_Range(int cells)
{
	return(std::uint8_t(std::clamp(cells, 1, MAX_RANGE)));
}


/// <summary>
/// May an animal with these terms stand on this cell? A cell whose surface has changed since the map was loaded (a low
/// bridge over water, water that came or went) suits only a type of the air.
/// </summary>
inline bool Fits(Terms const & terms, CellKinds const & cell, Conditions const & now)
{
	if (!terms.IsLocked) {
		return(true);
	}
	if (now.IsSnowTheater || (terms.IsStormOnly && !now.IsStorm)) {
		return(false);
	}
	unsigned const shared = terms.Kinds & cell.Kinds;
	if (shared & KIND_AIR) {
		return(true);
	}
	if (now.IsWaterNow != ((cell.Kinds & KIND_WATER) != 0)) {
		return(false);
	}
	if (shared != 0) {
		return(true);
	}
	return((terms.Kinds & KIND_FALLS) && cell.FallCells <= terms.Range);
}


/// The ground of one cell as the map file has it, without what is built or grows on it.
struct Ground
{
	bool IsInside = false;		// Part of the playing field's diamond.
	bool IsWater = false;
	bool IsBeach = false;
	bool IsRock = false;		// Nothing can stand here.
	bool IsRamp = false;
	bool IsSwamp = false;
	bool IsCliff = false;		// Part of a cliff tile.
	bool IsPaved = false;		// Pavement, paved road or a tunnel mouth.
	bool IsTown = false;		// A civilian building stands here.
	bool IsFalls = false;		// A waterfall tile or a dam.
	std::int8_t Height = 0;
};


/// The sets of a theater's own that count as habitat beside the tiles every theater has.
struct OwnSets
{
	int SwampFirst = -1;
	int SwampCount = 0;
	int MountainFirst = -1;
	int MountainCount = 0;
	std::vector<bool> IsFalls;	// By place in the mountain set: water or liquid Tiberium runs out of the block.
};


/// <summary>
/// Adds what a tile of the theater's own sets is: a bog is swamp, a mountain is cliff, one that something runs out of a
/// waterfall as well. Any other tile leaves the ground as it is.
/// </summary>
inline void Add_Own_Sets(Ground & ground, int tile, OwnSets const & sets)
{
	auto const in_set = [tile](int first, int count) { return(first >= 0 && tile >= first && tile - first < count); };
	if (in_set(sets.SwampFirst, sets.SwampCount)) {
		ground.IsSwamp = true;
	}
	if (in_set(sets.MountainFirst, sets.MountainCount)) {
		std::size_t const place = std::size_t(tile - sets.MountainFirst);
		ground.IsCliff = true;
		ground.IsFalls = ground.IsFalls || (place < sets.IsFalls.size() && sets.IsFalls[place]);
	}
}


/// <summary>
/// Sorts a square of cells, row by row, into their kinds.
/// </summary>
/// <param name="ground">stride * stride cells.</param>
/// <returns>As many cells, in the same order.</returns>
inline std::vector<CellKinds> Classify(std::vector<Ground> const & ground, int stride)
{
	std::vector<CellKinds> cells(ground.size());
	if (stride <= 0 || ground.size() != std::size_t(stride) * std::size_t(stride)) {
		return(cells);
	}
	static constexpr Ground outside{};
	auto const at = [&](int x, int y) -> Ground const & {
		return((x < 0 || y < 0 || x >= stride || y >= stride) ? outside : ground[std::size_t(y) * stride + x]);
	};

	std::vector<bool> town(ground.size(), false);
	std::vector<std::uint8_t> falls(ground.size(), NO_FALLS);
	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			Ground const & source = at(x, y);
			int const reach = source.IsFalls ? MAX_RANGE : (source.IsTown ? URBAN_CELLS : 0);
			for (int dy = -reach; reach > 0 && dy <= reach; dy++) {
				for (int dx = -reach; dx <= reach; dx++) {
					if (!at(x + dx, y + dy).IsInside) continue;
					std::size_t const index = std::size_t(y + dy) * stride + (x + dx);
					int const square = dx * dx + dy * dy;
					if (source.IsTown && square <= URBAN_CELLS * URBAN_CELLS) {
						town[index] = true;
					}
					if (source.IsFalls && square <= MAX_RANGE * MAX_RANGE) {
						int far_cells = 0;
						while (far_cells * far_cells < square) far_cells++;
						falls[index] = std::min(falls[index], std::uint8_t(far_cells));
					}
				}
			}
		}
	}

	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			Ground const & here = at(x, y);
			if (!here.IsInside) continue;
			std::size_t const index = std::size_t(y) * stride + x;
			unsigned kinds = KIND_AIR;

			if (here.IsWater) {
				bool open = true;
				bool shore = false;
				for (int dy = -OPEN_WATER_CELLS; dy <= OPEN_WATER_CELLS; dy++) {
					for (int dx = -OPEN_WATER_CELLS; dx <= OPEN_WATER_CELLS; dx++) {
						Ground const & near_cell = at(x + dx, y + dy);
						if (near_cell.IsInside && !near_cell.IsWater) {
							open = false;
							shore = shore || (std::abs(dx) <= 1 && std::abs(dy) <= 1);
						}
					}
				}
				kinds |= KIND_WATER | (open ? KIND_OPEN_WATER : 0) | (shore ? KIND_SHORE : 0);
			} else if (!here.IsRock) {
				if (here.IsBeach) {
					kinds |= KIND_SHORE;
				}
				if (here.IsPaved || town[index]) {
					kinds |= KIND_URBAN;
				}
				if (!here.IsBeach && !here.IsRamp && !here.IsSwamp) {
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							Ground const & rim = at(x + dx, y + dy);
							if (!rim.IsInside || !rim.IsCliff || !rim.IsRock) continue;
							for (int step = 1; step <= CLIFF_REACH; step++) {
								Ground const & below = at(x + dx * step, y + dy * step);
								if (below.IsInside && below.Height <= here.Height - CLIFF_DROP) {
									kinds |= KIND_CLIFF_EDGE;
									break;
								}
							}
						}
					}
				}
			}
			if (here.IsSwamp && !here.IsRock) {
				kinds |= KIND_SWAMP;
			}

			cells[index].Kinds = std::uint8_t(kinds);
			if (kinds & (KIND_WATER | KIND_SHORE | KIND_SWAMP)) {
				cells[index].FallCells = falls[index];
			}
		}
	}
	return(cells);
}

}
