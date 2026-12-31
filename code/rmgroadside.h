/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgsize.h"
#include "rmgundergrowth.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

// Rules of the random map generator for the things beside its roads: the lamps, poles, rails, signs and wrecks a
// theater's control file lists, where each of them stands and which way it faces, on a turned copy of the map as well.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

namespace RMGRoadside
{
	// Where a thing stands, as bits. The first two are beside such a road outside towns.
	constexpr unsigned PAVED = 1;
	constexpr unsigned DIRT = 2;
	constexpr unsigned TOWN = 4;			// beside a road in a town
	constexpr unsigned BRIDGE = 8;			// beside a road at the end of a bridge
	constexpr unsigned YARD = 16;			// off a dirt road
	constexpr unsigned SHORE = 32;			// on a beach
	constexpr unsigned TIBERIUM = 64;		// beside a road, near Tiberium

	constexpr int LINES = 256;				// the things a table may have
	constexpr int MOST_THINGS = 260;		// and a map
	constexpr int MOST_LAMPS = 24;			// those that light the ground at night

	// Dense Tokyo urban & Giant-map budgets (non-Tokyo theaters stay locked to MOST_THINGS / MOST_LAMPS).
	constexpr int TOKYO_CLASSIC_THINGS = 420;
	constexpr int TOKYO_MAX_THINGS = 1600;
	constexpr int TOKYO_CLASSIC_LAMPS = 96;
	constexpr int TOKYO_MAX_LAMPS = 320;

	constexpr int Max_Things(int playable_cells, bool is_tokyo_urban)
	{
		if (!is_tokyo_urban) {
			return(MOST_THINGS);
		}
		return(std::clamp(RMGSize::Scaled(TOKYO_CLASSIC_THINGS, playable_cells), TOKYO_CLASSIC_THINGS, TOKYO_MAX_THINGS));
	}

	constexpr int Max_Lamps(int playable_cells, bool is_tokyo_urban)
	{
		if (!is_tokyo_urban) {
			return(MOST_LAMPS);
		}
		return(std::clamp(RMGSize::Scaled(TOKYO_CLASSIC_LAMPS, playable_cells), TOKYO_CLASSIC_LAMPS, TOKYO_MAX_LAMPS));
	}

	// The side of a thing on which its road lies, in the directions of the map, or the axis that road runs along.
	enum class Way : unsigned char { NORTH, EAST, SOUTH, WEST, X, Y, ANY };
	constexpr int SIDES = 4;

	// One line of the table. A thing is a type of the terrain objects, as the trees are.
	struct Thing
	{
		std::string Name;
		std::string Kind;
		unsigned Places = 0;
		Way Faces = Way::ANY;
		int Most = 1;			// how many stand in a row at most
		int Gap = 0;			// the free cells between two of a row
		int Weight = 0;			// how often it is taken, against the others that fit
	};

	using Table = std::vector<Thing>;

	/*
	 * Reads a line of the table: name, kind, places, way, most, gap, weight. It comes from a file anyone may have
	 * written, so whatever is not exactly that is refused.
	 */
	inline bool Read_Thing(std::string_view text, Thing & thing)
	{
		using namespace RMGUndergrowth;
		constexpr std::string_view PLACES[] = {"paved", "dirt", "town", "bridge", "yard", "shore", "tiberium"};
		constexpr std::string_view WAYS[] = {"N", "E", "S", "W", "x", "y", "-"};

		if (std::count(text.begin(), text.end(), ',') != 6) return(false);
		std::string_view const name = Next_Part(text, ',');
		std::string_view const kind = Next_Part(text, ',');
		if (!Is_Word(name) || !Is_Word(kind)) return(false);
		thing = Thing();
		thing.Name = name;
		thing.Kind = kind;
		thing.Places = Read_Bits(Next_Part(text, ','), PLACES);
		std::string_view const * const way = std::find(std::begin(WAYS), std::end(WAYS), Next_Part(text, ','));
		thing.Most = Read_Number(Next_Part(text, ','));
		thing.Gap = Read_Number(Next_Part(text, ','));
		thing.Weight = Read_Number(Next_Part(text, ','));
		if (way == std::end(WAYS)) return(false);
		thing.Faces = (Way)(way - std::begin(WAYS));
		return(thing.Places != 0 && thing.Most >= 1 && thing.Most <= 20 && thing.Gap >= 0 && thing.Gap <= 40 && thing.Weight >= 1 && thing.Weight <= 100);
	}


	using RMGUndergrowth::Offset;

	// One cell towards a side.
	constexpr Offset Step(Way side)
	{
		constexpr Offset STEPS[SIDES] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
		return(STEPS[(int)side]);
	}

	// May a thing stand where a road lies on this side of it and runs along this axis? ANY for a road without one.
	constexpr bool Is_Facing(Way faces, Way side, Way axis)
	{
		if (faces == Way::ANY || faces == side) return(true);
		return(faces == axis && (axis == Way::X ? side == Way::NORTH || side == Way::SOUTH : axis == Way::Y && (side == Way::EAST || side == Way::WEST)));
	}

	// Which way that is on a copy of the map: turned by half a circle, with x and y changed, or both (RMGSymmetry).
	constexpr Way Turned(Way way, int copy)
	{
		constexpr Way COPIES[4][7] = {
			{Way::NORTH, Way::EAST, Way::SOUTH, Way::WEST, Way::X, Way::Y, Way::ANY},
			{Way::SOUTH, Way::WEST, Way::NORTH, Way::EAST, Way::X, Way::Y, Way::ANY},
			{Way::WEST, Way::SOUTH, Way::EAST, Way::NORTH, Way::Y, Way::X, Way::ANY},
			{Way::EAST, Way::NORTH, Way::WEST, Way::SOUTH, Way::Y, Way::X, Way::ANY},
		};
		return(COPIES[copy & 3][(int)way]);
	}

	/*
	 * The line of the thing that takes the place of another one on a copy: itself where its way stays the same, else its
	 * sister, which differs in nothing but the way. Of two such the nearer one in the table, for they are listed in
	 * pairs, x before y. -1 without one.
	 */
	inline int Find_Sister(Table const & table, int line, Way faces)
	{
		Thing const & thing = table[line];
		if (thing.Faces == faces) return(line);
		int found = -1;
		for (int i = 0; i < (int)table.size(); i++) {
			Thing const & other = table[i];
			if (other.Faces != faces || other.Kind != thing.Kind || other.Places != thing.Places || other.Most != thing.Most || other.Gap != thing.Gap
				|| other.Weight != thing.Weight) {
				continue;
			}
			int const nearer = found < 0 ? 1 : std::abs(found - line) - std::abs(i - line);
			if (nearer > 0 || (nearer == 0 && (thing.Faces == Way::X) == (i > line))) found = i;
		}
		return(found);
	}

	// Picks one of the lines by the weights. -1 without any.
	template<class Roll>
	int Choose(Table const & table, std::vector<int> const & lines, Roll && roll)
	{
		int total = 0;
		for (int const line : lines) total += table[line].Weight;
		if (total <= 0) return(-1);
		int pick = (int)roll(0, total - 1);
		for (int const line : lines) {
			pick -= table[line].Weight;
			if (pick < 0) return(line);
		}
		return(-1);
	}


	// The kinds that stand by the walls of a town, whichever way they face.
	constexpr bool Is_By_Houses(std::string_view kind)
	{
		constexpr std::string_view KINDS[] = {"bench", "phone", "mail", "hydrant", "bin", "cone", "camp", "car"};
		return(std::find(std::begin(KINDS), std::end(KINDS), kind) != std::end(KINDS));
	}

	// Poles and lamps stand in rows along the roads, those of which a row has several. A lamp for dirt roads makes no row: it
	// stands beside such a road as the other things do.
	inline bool Is_In_Rows(Thing const & thing)
	{
		return(thing.Most > 1 && (thing.Kind == "pole" || (thing.Kind == "lamp" && (thing.Places & DIRT) == 0)));
	}

	// The kinds a run of rails is made of. They stand nowhere else.
	constexpr bool Is_Rail(std::string_view kind)
	{
		return(kind == "rail" || kind == "railend");
	}

	// Traffic signal, stop sign, controlled crosswalk, railway crossing mast, and barrier bullnose kinds placed by dedicated passes.
	constexpr bool Is_Traffic_Kind(std::string_view kind)
	{
		return(kind == "signal" || kind == "sigflash" || kind == "sigshort" || kind == "sigdead" || kind == "sigwreck"
			|| kind == "pedsignal" || kind == "peddead" || kind == "pedcross" || kind == "stopsign"
			|| kind == "xwalk" || kind == "xwalkdead"
			|| kind == "railxng" || kind == "railxngbad" || kind == "railxngdead" || kind == "barrierend");
	}

	// Automatic road-hierarchy classification so maps never hand-pick signal vs. stop vs. crossing types.
	enum class RoadTier : unsigned char { NONE = 0, MINOR = 1, MAJOR = 2 };
	enum class ControlKind : unsigned char { NONE = 0, TRAFFIC_SIGNAL = 1, STOP_SIGN = 2, PED_CROSSWALK = 3, RAIL_GATE = 4 };

	constexpr ControlKind Classify_Junction_Control(RoadTier approach, RoadTier cross, bool has_rail)
	{
		if (has_rail && approach != RoadTier::NONE) {
			return ControlKind::RAIL_GATE;
		}
		if (approach == RoadTier::MAJOR && cross == RoadTier::MAJOR) {
			return ControlKind::TRAFFIC_SIGNAL;
		}
		if (approach == RoadTier::MINOR && (cross == RoadTier::MAJOR || cross == RoadTier::MINOR)) {
			return ControlKind::STOP_SIGN;
		}
		return ControlKind::NONE;
	}

	// How far apart two things of one kind stand along the roads.
	constexpr int Kind_Room(std::string_view kind)
	{
		return(kind == "car" ? 5 : 9);
	}

	// How many things stand along so many cells of road, in towns and outside.
	constexpr int Things_For_Town(int cells)
	{
		return((cells * 10 + 53) / 54);
	}

	constexpr int Things_For_Road(int cells)
	{
		return((cells + 8) / 9);
	}

	// How many camps and wrecks lie off so many cells of dirt road, and boats on so many cells of sand.
	constexpr int Things_For_Yards(int cells)
	{
		return(std::min((cells + 24) / 25, 10));
	}

	constexpr int Things_For_Shore(int cells)
	{
		return((cells + 89) / 90);
	}
}
