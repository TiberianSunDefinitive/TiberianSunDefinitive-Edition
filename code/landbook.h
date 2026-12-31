// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "landplan.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Pure readers that populate LandPlan::Book from tile files and theatre control INIs.
// Both stand-alone tests and the game (landbookgame.cpp) go through these functions.
namespace LandPlan {

using FileReader = std::function<bool(std::string_view filename, std::vector<unsigned char> & out)>;

struct TheatreSpec {
	std::string Theatre;		// e.g. "TEMPERATE", "SNOW", "PACIFICNW", "TOKYO", "BADLANDS".
	std::string Suffix;			// Tile file extension without dot, e.g. "TEM", "PNW".
	std::string BaseSuffix;		// Fallback theatre extension, e.g. "TEM"; empty for none.
	std::string MarbleSuffix;	// Optional Marble Madness extension, e.g. "MMT", "MMS".
};

// Reads a TMP tile file's bytes into 'out'. Bounds checked; any broken file clears 'out' and returns false.
bool Read_Shape(std::span<unsigned char const> file, TileShape & out);

// Builds a theatre's Book from its control INI text (and optional LATGEN.INI text) using 'read_file' to fetch tile bytes.
bool Read_Book(TheatreSpec const & spec, std::string_view control_ini, std::string_view latgen_ini, FileReader const & read_file, Book & out);
bool Read_Book(TheatreSpec const & spec, std::string_view control_ini, FileReader const & read_file, Book & out);

// Engine entry point (landbookgame.cpp): Book for the theatre in play, built once per theatre without loading pictures.
Book const & Game_Book();

}
