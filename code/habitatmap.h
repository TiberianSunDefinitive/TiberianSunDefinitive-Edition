/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "habitat.h"

#include "facing.h"

class AbstractClass;
class Cell;
class CellClass;
class FootClass;
class SaveStreamClass;
class TechnoClass;
class TechnoTypeClass;

#include <vector>


// Habitat= in the running game: the map's cells sorted once, when the scenario has been loaded, and the lock that keeps
// an animal on the cells that suit it. Part of the simulation. A type without Habitat= is never looked at.
namespace Habitat {

/// <summary>
/// May this type stand on this cell? Until the map is sorted (while a scenario loads) only the theater is judged.
/// </summary>
/// <param name="on_deck">The spot is a bridge deck above the cell, which suits only a type of the air.</param>
bool Allows(TechnoTypeClass const & type, CellClass const & cell, bool on_deck = false);

/// May this type step onto this cell in this direction? A slanting step brushes the two cells beside it, so they must suit it too.
bool Allows_Step(TechnoTypeClass const & type, CellClass const & cell, FacingType facing, bool on_deck);

/// Is a spot of this level a bridge deck above the cell? A level of -1, which callers pass for "any", is the ground.
bool On_Deck(CellClass const & cell, int cell_height);

/// Is any vehicle or infantry type of the current rules bound to a habitat?
bool In_Use(void);

/// The kinds of one cell; nothing for a cell off the map or before the map is sorted.
CellKinds Kinds_At(Cell const & cell);

/// Cells in play that suit these terms, storm or not. The number of animals follows from it.
int Count_Cells(Terms const & terms);

/// Does the cell belong to the ground that is played on? The strip along the edge of the map does not, though it has ground.
bool Is_In_Play(Cell const & cell);

/// The cells round `middle` that a locked animal can walk to from where it stands now. A way that leads through cells
/// farther than `radius` from the middle does not count.
class Territory {

	public:
		Territory(FootClass const & foot, Cell const & middle, int radius);

		bool Includes(Cell const & cell) const;

		/// Can it stand on this cell or right beside it, on the same level?
		bool Touches(Cell const & cell) const;

	private:
		int CornerX;
		int CornerY;
		int Width;
		std::vector<bool> Cells;
};

/// The nearest cell within `radius` that suits the type, or CELL_NONE. Rings outward, in a fixed order.
Cell Nearest(TechnoTypeClass const & type, Cell const & around, int radius, Territory const * within = nullptr);

/// The nearest cell within 3 where a drop pod can bring this type down: ground that suits it with nothing in the way.
Cell Landing_Cell(TechnoTypeClass const & type, Cell const & around);

/// Is this animal coming down in a drop pod? Its habitat counts where it lands, not on the way.
bool Is_In_Pod(FootClass const & foot);

/// <summary>
/// Where a locked animal goes when it is sent to `target`: the target, a cell close by that suits it, or null when the
/// target stands outside its habitat.
/// </summary>
AbstractClass * Destination_For(FootClass const & foot, AbstractClass * target);

/// Can a locked animal get at this target: does it stand in the habitat, or within range from where the animal is?
bool Can_Hunt(TechnoClass const & hunter, AbstractClass * target);

/// Is the target within the range of the animal's weapon from where it stands?
bool Is_In_Range(TechnoClass const & hunter, AbstractClass * target);

/// Sends a locked animal back to the cell it came into the game on. One that is cut off from it settles where it stands.
void Go_Home(FootClass & foot);

/// The lock's part of an animal's frame: it lets go of prey that left, and one whose ground is gone walks off it or dies.
void AI(FootClass & foot);

/// Sorts the map, then removes animals that the map file placed where they may not stand.
void Build(void);
void Reset(void);

/// Sorts the map of a saved game that is older than the lock.
void Post_Load(void);
void Serialize(SaveStreamClass & stream);

/// The sorted map's part of the sync check; 0 when no type uses it.
unsigned CRC(void);

}
