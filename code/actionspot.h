/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Where in the tactical window something is drawn in this picture, for the lines that lead to it (actionline.h). Vehicles, soldiers
// and aircraft are drawn between two ticks, on smoothed ground and with a bob of their own, and not where the simulation has them.
// Presentation only.

#pragma once

#include "actionlinemath.h"
#include "coord.h"

class AbstractClass;
class ObjectClass;
struct GpuMeshInstance;


/// A fixed place on the map.
ActionSpot Action_Spot(Coord const & at);

/// A point that moves with the object, such as its muzzle. at is where the simulation has it now.
ActionSpot Action_Spot_On(AbstractClass const * object, Coord const & at);

/// The middle of the object's model as it is drawn. Without a model it is the point given, as Action_Spot_On has it.
ActionSpot Action_Spot_Middle(AbstractClass const * object, Coord const & at);

/// The object was added to this picture as this model.
void Action_Spot_Note(ObjectClass const & object, GpuMeshInstance const & inst);

/// Forgets the models noted. With the map they stood on.
void Action_Spot_Clear(void);

/// How many pixels higher than the rules' ground it is drawn there: smoothed terrain (softterrain.h) and the decks of low bridges.
float Drawn_Ground_Rise(Coord const & at);
