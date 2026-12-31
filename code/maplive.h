// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapland.h"

#include <string>
#include <vector>

// Live ground display while the map editor holds time at frame 0.
namespace MapLive {

struct HutSpec {
	int X = 0;
	int Y = 0;
	std::string Type;
	std::string House;
};

void Show(MapLand::Change const & change, bool dragging = false);	// Any mouse move. The cells' After values appear on the field.
void Finish();													// Once at the end of a stroke, an undo or a redo.
void Show_Tubes(std::vector<MapLand::Tube> const & tubes);		// What the field draws of tunnels, nothing of the simulation.
void Sync_Huts(std::vector<HutSpec> const & huts);				// Bridge repair huts on the field while time is held.
void Remember_Ground();
void Check_Remembered_Ground();									// Compare at frame 0 right after reload, before tick 1 runs.
bool Same_Ground(std::string & first);

}
