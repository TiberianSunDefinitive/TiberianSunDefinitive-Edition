/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class Coord;
class HouseClass;

// Jumps preserve zoom and the watched house, and remember the last view for Back.
bool Observer_Camera_Center(Coord const & where);
bool Observer_Camera_Base(HouseClass const * house);
bool Observer_Camera_Has_Back();
bool Observer_Camera_Back();

bool Observer_Camera_Can_Follow();
bool Observer_Camera_Follow();
bool Observer_Camera_Following();
void Observer_Camera_Stop();

// Run in the input pass, before the terrain and units are drawn.
void Observer_Camera_Update();
