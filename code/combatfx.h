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
#include "rect.h"


class Surface;
class WarheadTypeClass;


/*
 * Cosmetic combat effects layered on top of the game's own animations and particle
 * systems: projectile tracer glows, missile vapour trails, layered impact effects (sparks,
 * embers, shockwave ring, dust, water splash, smoke column drifting with the wind) and
 * ambient smoke, fire flicker and EMP sparks on damaged or stunned objects.
 *
 * DETERMINISM: nothing here is saved, checksummed or read by the simulation. The pool has
 * its own random generator and never touches Scen->RandomNumber. Particles advance once
 * per game frame (so they freeze while paused) and are smoothed between frames with
 * RenderInterp::Alpha(). The sim only calls Impact/Blast, which merely record cosmetic
 * particles.
 *
 * BUDGET: one fixed pool (CombatFX::POOL_MAX); when it is full the oldest particle is
 * overwritten. Optional emitters (trails, damage smoke) back off above 75% load, and the
 * draw pass stops drawing smoke once a per-frame pixel budget is used up.
 */
namespace CombatFX
{
	static const int POOL_MAX = 5120;

	/*
	 * A projectile has detonated. land is the land type under the blast, LAND_NONE for an
	 * airburst. bright is true when the warhead also made a dynamic light flash.
	 */
	void Impact(Coord const & coord, int strength, WarheadTypeClass const * warhead, int land, bool bright);

	/*
	 * A non-projectile blast (destroyed unit or building, crash, scripted explosion).
	 */
	void Blast(Coord const & coord, int damage, WarheadTypeClass const * warhead);

	/*
	 * A vehicle comes down hard on its undercarriage (leapfx.cpp): metal sparks scraped forward along its heading, in
	 * radians.
	 */
	void Crash(Coord const & coord, float heading, float power);

	/*
	 * Advances the pool to the current game frame, emits trails and damage smoke, and draws
	 * everything into the composite. Called once per drawn frame from the tactical
	 * foreground pass; tactical_rect is the tactical view on the composite.
	 */
	void Render(Surface & composite, Rect const & tactical_rect);

	/*
	 * Forgets every particle (new scenario, load, restart).
	 */
	void Clear(void);

	/*
	 * Live particle count and particles dropped to the budget since the last call (BENCH).
	 */
	int Live_Count(void);
	int Take_Dropped_Count(void);
}
