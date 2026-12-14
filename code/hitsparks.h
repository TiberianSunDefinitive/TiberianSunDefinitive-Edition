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
#include "shaderfx.h"

class ObjectClass;
class TechnoClass;
class WarheadTypeClass;
class WeaponTypeClass;

/*
 * Sharp sparks off vehicles and structures struck by lasers, railguns, energy weapons and cannon
 * shells (GPU world view): hot metal sparks that fly and fall, and thin electric arcs that crackle
 * round the hit (hitsparksmath.h holds the weapon table). They fly from the point where the shot
 * meets the target, on its side facing the shot, and a beam held on a target keeps sparking. Only
 * the object a shot ended on sparks (one event a shot): a neighbour caught in the splash does not,
 * except in an Ion Cannon strike, where every vehicle and structure in the blast crackles on its
 * side facing it. An EMP pulse crackles on each vehicle and structure it disables.
 *
 * Render-only: the simulation calls Struck, Struck_Direct and Pulsed, which only record a cosmetic
 * event; nothing is saved or read back, and every random choice is a hash of ids, positions and
 * frames. Ages count game frames, so the sparks follow game speed and stop while paused. One fixed
 * pool of events (the oldest is overwritten) and a cap on streaks a frame. Strength: [Video]
 * ImpactSparks (Off, Normal, Strong) times the Developer page's "Tracers and impacts".
 */
namespace HitSparks {
	// combat.cpp Explosion_Damage, after the object took the hit; source fired the shot (may be null).
	void Struck(ShaderFX::HitInfo const & hit, int damage, WarheadTypeClass const * warhead, TechnoClass const * source);
	// A hit that bypasses Explosion_Damage, before the object takes it: each object a railgun slug passes through
	// (TechnoClass::Railgun_Beam_Damage, from = the muzzle) and an object caught in a Firestorm wall (from = the wall).
	void Struck_Direct(ObjectClass const & object, Coord const & from, WeaponTypeClass const * weapon, WarheadTypeClass const * warhead);
	// empulse.cpp EMPulseClass::Create: a vehicle or structure the pulse centred on 'center' disables.
	void Pulsed(ObjectClass const & object, Coord const & center);
	// combatfx.cpp, once per rendered frame after DamageFX::Render. A benchmark run logs its cost ("BENCH hitsparks").
	void Render(void);
	// Scenario start (scenario.cpp Clear_Scenario) and load (saveload.cpp): drops every event.
	void Clear(void);
	// Streaks and arcs drawn in the last rendered frame.
	int Drawn_Count(void);
}
