/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgshorefit.h"

class Cell;

// The pieces of shore on the map, as rmgshorefit.h knows them (rmgshore.cpp).
RMGShoreFit::Spot RMG_Shore_Spot(Cell const & cell);

// The straight cuts through the shores of the map.
std::vector<RMGShoreFit::Cut> RMG_Shore_Cuts(void);

// Lays other pieces where two do not fit (rmgshoremend.h). For the end of the water pass, before anything stands on the ground.
void RMG_Mend_Shores(void);
