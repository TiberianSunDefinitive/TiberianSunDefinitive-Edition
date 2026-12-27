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

class Surface;

/*
 * Breakable ice presentation and hover feedback (icefxmath.h). Render-only: observes ice crack,
 * break, and refreeze transitions for GPU particle, floe, splash, ripple, light, and shake cues,
 * and renders hover/MovePreview hazard overlays and tooltips for the local player. Never writes
 * simulation state or consumes simulation random numbers.
 */
namespace IceFX {

void Note_Crack(Cell const & cell, Coord const & coord, bool by_vehicle);
void Note_Break(Cell const * cells, int count, Coord const & center, bool by_vehicle);
void Note_Refreeze(Cell const & cell, Coord const & coord);

// combatfx.cpp, once per rendered frame beside CliffFX::Render.
void Render(void);
// tactical.cpp, beside CliffFX::Add_Lights.
void Add_Lights(void);
// gscreen.cpp, beside CliffFX::Shake (zero when ScreenShake is off).
void Shake(int & dx, int & dy);

// display.cpp Help_Text, for an unshrouded empty cell under the pointer.
char const * Hover_Help_Text(Cell const & cell);
// tactical.cpp, beside PavePlan::Draw_Ground: ground diamond risk marks on hover and MovePreview.
void Draw_Hover_Ground(Surface & composite);
// tactical.cpp, beside PavePlan::Draw_Hint: concise cursor-adjacent risk tag on dangerous ice.
void Draw_Hover_Hint(Surface & composite);

// scenario.cpp, on a new scenario or a load.
void Clear(void);

}	// namespace IceFX
