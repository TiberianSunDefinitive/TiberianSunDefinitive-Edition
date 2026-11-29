/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <vector>

// Needs Surface and Rect declared (function.h) before it is included.

/*
 * Stealth distortion (Modern HD, CPU composite). A cloaked unit the local player may see (own or
 * allied; others are never drawn, see TechnoClass::Visual_Character) is drawn as a shimmering
 * refraction of what is behind it instead of a plain translucent sprite.
 *
 *     StealthFxSnapshot snap;
 *     bool fx = Stealth_Fx_Begin(*LogicalSurface, area, snap);
 *     obj->Render(...);
 *     if (fx) Stealth_Fx_End(*LogicalSurface, snap, strength, keep, seed);
 *
 * Begin copies the pixels under area. End finds the pixels the draw changed (the silhouette) and
 * replaces them with the saved background sampled through a moving ripple, keeping a little of the
 * sprite, plus a faint rim on the silhouette edge. Render only; 16-bit surfaces.
 */
struct StealthFxSnapshot
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	std::vector<unsigned short> Pixels;
};

bool Stealth_Fx_Begin(Surface & surface, Rect const & area, StealthFxSnapshot & snap);

/// strength 0..1: 1 fully cloaked, lower while fading. keep 0..1: share of the sprite kept.
void Stealth_Fx_End(Surface & surface, StealthFxSnapshot const & snap, float strength, float keep, int seed);
