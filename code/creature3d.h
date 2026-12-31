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

class InfantryClass;
class UnitClass;


/*
 * The Tiberium animals as 3D models: the visceroids, the Floater, the Fiend and those bound to a habitat. A model is
 * HD\Animals\<image>.TSM with its movements in <image>.TSC (creatureclip.h), <image>_LO of both for the far view, and
 * <image>_2 and _3 for the further looks. What it does, and when, comes from the same fields that pick its picture, so
 * its actions last as long as they did. Without files the picture is drawn. For drawing only: nothing here is saved,
 * synchronized or read by the simulation.
 */
namespace Creature3D {

/// Reads the models of the animals on the map, and of those that may still come, before the match begins.
void Preload_Scenario(void);

void Clear(void);

/// Is this an animal whose model is loaded?
bool Has_Resident_Model(InfantryClass const & animal);
/// Its model is being read from the disk: until it is there nothing is drawn in its place.
bool Is_Coming(InfantryClass const & animal);

/// Draws the animal in place of its picture. False when it has no model or none may be shown now.
bool Draw(UnitClass const & animal, Point2D const & point, Rect const & clip, int brightness);
bool Draw(InfantryClass const & animal, Point2D point, Rect const & clip, int brightness, int height_agl, int glide_height);

}
