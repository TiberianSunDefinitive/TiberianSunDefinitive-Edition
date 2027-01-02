/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "trafficsignal.h"

#include <cstdint>

class TerrainTypeClass;


// The lights of the roads on this map. The rules are in trafficsignal.h; this looks up the tiles and the poles for them.
// Cars and synchronised people ask with Frame, the picture, the lamp light and the drawn people with Shown_Tick.
namespace RoadSignals
{
	/*
	 * The tick of the simulation the frame being drawn shows. RenderInterp's clock runs on over a load and from match to match,
	 * so it does not tell the simulation's time. Render use only.
	 */
	std::int64_t Shown_Tick(void);

	/*
	 * The picture of a pole at a junction or crossing. Returns false for a pole that belongs to neither.
	 */
	bool Pole_Frame(TerrainTypeClass const & type, Cell const & at, std::int64_t tick, int & frame);

	/*
	 * Must a car in this cell, going dx, dy (one cell along one axis), wait for its light?
	 */
	bool Car_Must_Wait(Cell const & at, int dx, int dy, std::int64_t tick);

	/*
	 * Must somebody going dx, dy wait before stepping on this cell of a road?
	 */
	bool Walker_Must_Wait(int x, int y, int dx, int dy, int ticks_per_cell, std::int64_t tick, int speed = 0);

	/*
	 * True when a Tokyo LHT stop sign (TKYSTOP01..04) stands on the driver's left curb for approach (dx, dy).
	 */
	bool Has_Stop_Sign(Cell const & at, int dx, int dy);
}
