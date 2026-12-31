// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace MapFile {

enum class Kind {BATTLE, MISSION};		// Maps\Custom\<name>.map; Maps\Custom\Missions\<name>.map, so that a mission does not turn up among the skirmish maps.
enum class Result {OK, BAD_NAME, STOCK_NAME, EXISTS, NO_FOLDER, WRITE_FAILED, NOT_A_MAP};

std::string File_Name(std::string_view title);	// The file name (without folder) for a title the player typed; empty if nothing usable is left.
bool Is_Own(char const * scenario_name);		// A file the player may write over: lies in one of the two folders and is no stock map.
Result Save(Kind kind, std::string_view title, std::string const & bytes, bool replace, std::string & scenario_name);	// Fills in the name the game opens it with.
char const * Text(Result result);				// One plain sentence for the player.
std::vector<std::string> Own_Missions();		// The scenario names of the maps in Maps\Custom\Missions.

}
