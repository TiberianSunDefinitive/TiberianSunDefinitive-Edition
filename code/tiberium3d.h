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
#include "tiberium.hh"

#include <cstring>

class AnimTypeClass;
class CellClass;
class TerrainTypeClass;

namespace Tiberium3D {
	inline int Visual_Species(TiberiumType type, char const * name)
	{
		if (type == TIBERIUM_RIPARIUS) return 0;
		if (type == TIBERIUM_VINIFERA) return 1;
		if (name && (std::strstr(name, "Red") || std::strstr(name, "RED"))) return 2;
		if (type == TIBERIUM_CRUENTUS || (name && (std::strstr(name, "Blue")
			|| std::strstr(name, "BLUE") || std::strstr(name, "Cyan")))) return 1;
		return 0;
	}

	void Preload_Scenario(void);
	bool Is_Large_Crystal(AnimTypeClass const * anim);
	bool Is_Large_Crystal(TerrainTypeClass const & terrain);
	bool Draw_Cell(CellClass const & cell, TiberiumType type, Point2D point, Rect const & clip, int z);
	/// Did Draw_Cell draw this cell with the whole field (tibmodels.h), which throws its own shadow?
	bool Is_Field_Cell(CellClass const & cell, TiberiumType type);
	/// Does this Tiberium type have a ready or loading 3D field model (independent of shroud or current picture)?
	bool Has_Field(TiberiumType type);
	/// Draws the large blue crystal in the light of the field's own crystals, whatever the hour.
	bool Draw_Monolith(CellClass const & cell, Point2D point, Rect const & clip, int z);
}
