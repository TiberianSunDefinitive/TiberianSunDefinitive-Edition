/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "gasvent.h"

class CCINIClass;
class SaveStreamClass;
class TerrainClass;

/*
 * The ground vents in a match (gasvent.h): terrain of a type with GasVent=yes lets off puffs of Tiberium gas that cost soldiers without
 * protection a little strength. Simulation: every machine reads the same files and no state is kept beside them.
 */
namespace GasVents
{
	/*
	 * Takes [GasVents] of a theatre's control file: Damage=, Rate= (seconds), Reach= (cells) and Floor= (percent). Without the section, or with
	 * Damage=0, the vents do nothing.
	 */
	void Read_Theater(CCINIClass const & ini);

	/*
	 * Puts the theatre's values back in force before the next map, so that nothing of the last map's own section stays.
	 */
	void Clear(void);

	/*
	 * Takes the keys a map's own [GasVents] section holds. They count until the match ends.
	 */
	void Read_Map(CCINIClass const & ini);

	/*
	 * What counts in this match, for a saved game.
	 */
	void Serialize(SaveStreamClass & stream);

	GasVent::Settings const & Settings(void);

	/*
	 * One frame of a vent: at the moments of its puff everybody in reach is hurt.
	 */
	void AI(TerrainClass const & vent);
}
