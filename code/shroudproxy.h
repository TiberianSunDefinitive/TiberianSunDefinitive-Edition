/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The apparent (drawn) shroud lookup. Near the top of the map a cell on raised ground is never
// mapped, because the reveal code uses the height-aware local radar rectangle, yet raised terrain
// from further down the map is drawn over that spot. The apparent lookup lets such a cell stand
// in for the first mappable cell down the diagonal. It is for drawing and the local interface
// only; the simulation keeps MapClass::Is_Shrouded / Is_Fogged, which read each cell's own flags.
namespace ShroudProxy
{
	constexpr int MAX_STEPS = 16;


	/// <summary>
	/// Moves (x, y) to the cell whose flags stand for it. in_local(x, y, height_aware) is
	/// MapClass::In_Local_Radar. A cell the height-aware rectangle keeps, or one outside the flat
	/// rectangle, stands for itself, as does one with no mappable cell within MAX_STEPS.
	/// </summary>
	template<class InLocal>
	void Stand_In(int & x, int & y, InLocal in_local)
	{
		if (in_local(x, y, true) || !in_local(x, y, false)) {
			return;
		}
		for (int k = 1; k <= MAX_STEPS; k++) {
			if (in_local(x + k, y + k, true)) {
				x += k;
				y += k;
				return;
			}
		}
	}


	/// <summary>
	/// Is a coordinate level_height levels above cell (cx, cy) hidden? flag(x, y) returns the
	/// mapped flag that applies to cell (x, y). A raised coordinate appears over a cell further up
	/// the diagonal, and an odd level sits between two cells.
	/// </summary>
	template<class Flag>
	bool Is_Hidden(int cx, int cy, int level_height, Flag flag)
	{
		if ((level_height & 1) != 0) {
			int const offset = level_height / 2 + 1;
			int const ax = cx - offset;
			int const ay = cy - offset;
			if (flag(ax, ay)) {
				return(false);
			}
			if (!flag(ax + 1, ay + 1)) {
				return(true);
			}
		} else {
			int const offset = level_height / 2;
			if (!flag(cx - offset, cy - offset)) {
				return(true);
			}
		}
		return(false);
	}

	/// <summary>
	/// Is a coordinate level_height levels above cell (cx, cy) past the edge of the playable map? The
	/// observer's answer in place of Is_Hidden: nothing is shrouded for them, but nothing past the edge
	/// is shown either. The cell it appears over stands in as for Is_Hidden.
	/// </summary>
	template<class InLocal>
	bool Is_Off_Map(int cx, int cy, int level_height, InLocal in_local)
	{
		return(Is_Hidden(cx, cy, level_height, [&in_local](int x, int y) {
			Stand_In(x, y, in_local);
			return(in_local(x, y, true));
		}));
	}

	enum class RadarVisibility : unsigned char {
		Unexplored = 0,
		Explored,
		Visible,
	};

	struct RadarCellFlags {
		bool Mapped = false;
		bool Visible = false;
		bool FogMapped = false;
		bool FogVisible = false;
	};

	/// <summary>
	/// Resolves radar cell (x, y) to the mappable cell whose visibility flags stand in for it.
	/// Returns false if (x, y) lies outside the flat playable bounds or no mappable stand-in
	/// exists within MAX_STEPS; otherwise moves (x, y) to the stand-in cell and returns true.
	/// </summary>
	template<class InLocal>
	bool Resolve_Radar_Cell(int & x, int & y, InLocal in_local)
	{
		if (!in_local(x, y, false)) {
			return(false);
		}
		Stand_In(x, y, in_local);
		return(in_local(x, y, true));
	}

	/// <summary>
	/// Pure minimap visibility evaluation for radar cell (x, y), enforcing flat LocalRect bounds
	/// before reveal_all (Debug_Map / Session.ObiWan) and resolving raised top-edge cells via
	/// their stand-in mappable cell.
	/// </summary>
	template<class InLocal, class ReadFlags>
	RadarVisibility Radar_Cell_Visibility(int x, int y, bool reveal_all, bool fog_of_war, InLocal in_local, ReadFlags read_flags)
	{
		if (!in_local(x, y, false)) {
			return(RadarVisibility::Unexplored);
		}
		if (reveal_all) {
			return(RadarVisibility::Visible);
		}
		if (!Resolve_Radar_Cell(x, y, in_local)) {
			return(RadarVisibility::Unexplored);
		}
		RadarCellFlags const flags = read_flags(x, y);
		if (!flags.Mapped && !flags.Visible) {
			return(RadarVisibility::Unexplored);
		}
		if (fog_of_war && !flags.FogMapped && !flags.FogVisible) {
			return(RadarVisibility::Explored);
		}
		return(RadarVisibility::Visible);
	}
}
