// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapsettings.h"

#include <string>

struct ShellNewMapResult {
	MapSettings::MapKind Kind = MapSettings::MapKind::BATTLE;
	std::string ScenarioName;
	bool Firestorm = false;
};

// Opens the New Map dialog over the Map Editor setup page.
// Returns true when a blank map was built and saved, filling 'result'.
bool Shell_New_Map_Dialog(MapSettings::MapKind initial_kind, bool initial_firestorm, ShellNewMapResult & result);
