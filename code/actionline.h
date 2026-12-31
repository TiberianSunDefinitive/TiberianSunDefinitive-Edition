/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once

#include "actionlinemath.h"
#include "coord.h"

class AbstractClass;
class Surface;
struct UILineStyleType;


// Where an order line pointing at the target ends: its center, lifted onto a bridge deck
// when the cell lies under one.
Coord Action_Line_Coord(AbstractClass const * target);

// The same place where this picture draws it (actionspot.h): the middle of a vehicle, soldier or aircraft.
ActionSpot Action_Line_Spot(AbstractClass const * target);

// Draws one order line between two places of the tactical window, clipped to it, with a
// square of point_size pixels on each end. Dashes are dash_length pixels long and march by
// the wall clock at dash_rate milliseconds a step, or by game frame when dash_rate is zero.
// The line and its shadow are blended at alpha out of 256; the end squares stay opaque.
void Draw_Action_Line_Segment(Surface & surface, Coord const & start, Coord const & end, UILineStyleType const & style, int point_size, int dash_length, int dash_rate, int alpha = 256);
void Draw_Action_Line_Segment(Surface & surface, ActionSpot const & start, ActionSpot const & end, UILineStyleType const & style, int point_size, int dash_length, int dash_rate, int alpha = 256);
