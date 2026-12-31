/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "point.h"
#include "rect.h"

class AnimClass;


/*
 * The signs over a crate that has been picked up ([Powerups] animations) as 3D models, HD\Vehicles\SIGN_<NAME>.TSM, moved as
 * their 1999 pictures move (signcourse.h). The animation itself runs, sounds and ends as before; without a model its picture is
 * drawn. For drawing only: nothing here is saved, synchronized or read by the simulation.
 */
namespace Sign3D {

void Preload_Scenario(void);

void Clear(void);

/// Draws the sign in place of its picture. nearer: how far a machine drawn as a model stands out before it (Vehicle3D::Cover).
bool Draw(AnimClass const & anim, Point2D const & point, Rect const & clip, int nearer);

/// Once a picture, after the objects: at the fast game speeds the animation is over before the sign has run its course, and the rest is drawn here.
void Draw_Rest(void);

}
