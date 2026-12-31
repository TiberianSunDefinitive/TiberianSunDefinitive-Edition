/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "handstairs.h"

class BuildingClass;
class InfantryClass;
class TechnoClass;

/*
 * Soldiers who leave a GDI barracks come out of the door of its model, whoever owns it. Only where they are drawn changes, and only while a
 * model with that door stands there. Nothing here is saved or read by the game.
 */
namespace BarracksDoor
{
	// He has just been put before the barracks and will walk to the cell south of it.
	void Note(BuildingClass const & barracks, TechnoClass const & soldier);

	// Whether anyone is on his way through its door.
	bool Passes(BuildingClass const & barracks);

	// False when he is drawn where he is. appears: 0, or how much of him shows already (GpuMeshInstance::LodDither).
	bool Leaves(InfantryClass const & soldier, HandStairs::Shift & shift, float & appears);

	void Clear(void);
}
