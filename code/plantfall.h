/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class TechnoClass;
class TerrainClass;

/*
 * The death of a plant. The simulation takes a destroyed one off the map at once, as in 1999. What the player saw of it goes on being drawn
 * for the seconds it takes to fall over, burst, break up or burn down: its model (treemesh.h), or its picture as long as it has none.
 *
 * Render-only: nothing here is saved, checksummed or read back, and every choice is a hash of the cell and the kind.
 */
namespace PlantFall
{
	// TerrainClass::Take_Damage, while the destroyed object is still there. It falls away from the source.
	void Destroyed(TerrainClass const & plant, TechnoClass const * source);
	// Tactical::Render after Draw_Objects, GPU world view.
	void Draw(void);
	// A new scenario or a load.
	void Clear(void);
}
