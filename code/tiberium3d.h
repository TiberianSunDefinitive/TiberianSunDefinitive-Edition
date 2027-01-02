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
#include "shroudproxy.h"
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

	/// Is a Tiberium cell at (cx, cy) and height `level_height` (coord.Z / LEVEL_LEPTON_H) visible enough to draw?
	/// `is_open(x, y)` reports whether Z=0 apparent cell (x, y) is explored/visible (with stand-in / edge rules).
	/// Without soft shroud this matches ShroudProxy::Is_Hidden exactly. With soft shroud (ShroudFX GPU overlay),
	/// it also includes the 1-cell border skirt around the cell's apparent Z=0 footprint so crystals under the
	/// feathered/recessed shroud edge and tall crystal spires rising into the cell above never load a tile behind,
	/// while the post-pass shroud overlay still masks every opaque black pixel per-pixel.
	template<class IsOpen>
	inline bool Visible_Near_Shroud(int cx, int cy, int level_height, bool soft_shroud, IsOpen is_open)
	{
		if (!ShroudProxy::Is_Hidden(cx, cy, level_height, is_open)) {
			return true;
		}
		if (!soft_shroud) {
			return false;
		}
		bool const odd = (level_height & 1) != 0;
		int const off0 = level_height / 2 + (odd ? 1 : 0);
		int const ax0 = cx - off0;
		int const ay0 = cy - off0;
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				if (dx == 0 && dy == 0) continue;
				if (is_open(ax0 + dx, ay0 + dy)) return true;
			}
		}
		if (odd) {
			int const ax1 = ax0 + 1;
			int const ay1 = ay0 + 1;
			static constexpr int extra[5][2] = { { 1, -1 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
			for (auto const & d : extra) {
				if (is_open(ax1 + d[0], ay1 + d[1])) return true;
			}
		}
		return false;
	}

	/// Visits every cell (cx, cy) in [0, map_side) x [0, map_side) whose apparent shroud/fog visibility
	/// (ShroudProxy::Is_Hidden + ShroudProxy::Stand_In) can depend on Z=0 shroud cell (sx, sy).
	/// `in_local(x, y, height_aware)` is MapClass::In_Local_Radar.
	template<class InLocal, class Visit>
	inline void For_Each_Shroud_Dependent(int sx, int sy, int map_side, InLocal in_local, Visit visit)
	{
		if (sx < 0 || sy < 0 || sx >= map_side || sy >= map_side) {
			return;
		}
		for (int k = 0; k <= ShroudProxy::MAX_STEPS; ++k) {
			int const cx = sx + k;
			int const cy = sy + k;
			if (cx >= map_side || cy >= map_side) {
				break;
			}
			visit(cx, cy);
		}
		for (int k = 1; k <= ShroudProxy::MAX_STEPS; ++k) {
			int const ux = sx - k;
			int const uy = sy - k;
			if (ux < 0 || uy < 0 || !in_local(ux, uy, false) || in_local(ux, uy, true)) {
				break;
			}
			visit(ux, uy);
		}
	}

	void Preload_Scenario(void);
	bool Is_Large_Crystal(AnimTypeClass const * anim);
	bool Is_Large_Crystal(TerrainTypeClass const & terrain);
	/// Is this cell's Tiberium visible enough to draw (apparently unshrouded, or within the 1-tile soft-shroud skirt)?
	bool Is_Cell_Visible(CellClass const & cell);
	bool Draw_Cell(CellClass const & cell, TiberiumType type, Point2D point, Rect const & clip, int z);
	/// Did Draw_Cell draw this cell with the whole field (tibmodels.h), which throws its own shadow?
	bool Is_Field_Cell(CellClass const & cell, TiberiumType type);
	/// Does this Tiberium type have a ready or loading 3D field model (independent of shroud or current picture)?
	bool Has_Field(TiberiumType type);
	/// Draws the large blue crystal in the light of the field's own crystals, whatever the hour.
	bool Draw_Monolith(CellClass const & cell, Point2D point, Rect const & clip, int z);
}
