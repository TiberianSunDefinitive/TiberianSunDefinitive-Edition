// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapfile.h"

#include <string>

// Shows the Save As box over the held battle. On success, fills saved_scenario_name and saved_bytes and returns true.
bool Shell_Map_Save_Dialog(MapFile::Kind kind, std::string const & initial_title, std::string const & source_bytes,
	std::string & saved_scenario_name, std::string & saved_bytes);
