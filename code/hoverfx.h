/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rect.h"


class Surface;
class UnitClass;


namespace HoverFX
{
	/*
	 * Draws the ground disturbance under a hovering vehicle: a dust ring and swirling puffs
	 * on land, spray on water, livelier and trailing behind it while it moves. Render-only
	 * and bounded to a small patch around the ground point, which is relative to the window.
	 * dir8 is the body facing (0 north .. 7 north-west); seed varies the swirl per vehicle.
	 * strength (0..1) scales the whole effect: 0 draws nothing, for a craft resting on the ground.
	 */
	void Draw_Ground_Effect(Surface & surface, Rect const & window, Point2D const & ground, bool water, bool moving, int dir8, unsigned seed, float strength = 1.0f, UnitClass const * unit = nullptr);
}
