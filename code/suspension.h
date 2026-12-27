/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Pacific Northwest Lions Gate two-lane suspension bridge (tile set 180, wave 8600 part A).
 * Builds a render-only lookup table from set-180 anchors after map/save load and draws
 * towers, cables, hangers, stays, lamp posts, rails, water reflections, tilt and sunk slabs.
 * Nothing here touches simulation state, saves, or checksums.
 */

#ifndef SUSPENSION_H
#define SUSPENSION_H

#include "cell.h"
#include "narrowhigh.h"
#include "suspension_math.h"

struct GpuWorldLight;

namespace Suspension {

	/// Rebuilds the crossing table from map tiles and preloads SUSPDK/SUSPWK/SUSPTW.
	/// Call beside ArchBridge::Read_Map() on map load and savegame load.
	void Read_Map(void);

	/// Clears cached crossing data.
	void Clear(void);

	/// True when the loaded map contains at least one hung suspension crossing.
	bool Has_Any(void);

	/// True if this cell is a deck cell (standing or fallen) of a hung suspension crossing.
	bool Is_Hung_Deck(Cell const & cell);

	/// True if this span belongs to a hung suspension crossing.
	bool Is_Hung_Span(NarrowHigh::SpanStruct const & span);

	/// Art packs for the current theatre; NULL when unavailable.
	ShapeSet const * Deck_Shapes(void);
	ShapeSet const * Wreck_Shapes(void);
	ShapeSet const * Tower_Shapes(void);

	/// Rows the suspension tower stands above cell (for Hidden_Cover_Near); 0 elsewhere.
	int Tower_Rise_At(Cell const & cell);

	/// True if this cell belongs to a hung bridge's sun-shadow footprint (lanes 0..2 or pier anchor).
	bool Is_Sun_Deck_Cell(Cell const & cell);

	/// If this cell is governed by a hung bridge sun-shadow rule (lanes 0..2, pier anchor, or excluded across2),
	/// writes the deck top height in leptons (0 when fallen or excluded across2) and returns true.
	bool Sun_Deck_Top(Cell const & cell, int & out_leptons);

	/// Draws solid tower legs, crossbars, painted shadows, water reflections, tilted waiting pieces,
	/// and sunk water slabs associated with a deck cell (standing or fallen).
	void Draw_Deck_Extras(CellClass & cell, Point2D const & xpoint, Rect const & cliprect, bool fallen_pass);

	/// Late pass invoked after ground units and before aircraft: depth-tested with no depth write.
	/// Draws far cables/hangers/stays/lamps, near rail, and near cables/hangers/stays/lamps (75% alpha).
	void Draw_Late(Rect const & cliprect);

	/// Emits night roadway pools, tower portal uplights, and lamp/necklace/beacon flares for hung crossings.
	/// Render-only; call beside Gpu_Light_Terrain_Lamps() when GPU night lights are active.
	void Collect_Night_Lights(float night, float zpx, void (*add_light)(GpuWorldLight const &, void const *));

	/// Expanded screen rectangle covering tower height, mirror reflection, and sunrise shadow smear.
	Rect Render_Rect(Point2D const & middle);

	/// Feeds suspension deck cables, towers, and bank backstays into Air_Clear_Pass.
	void Query_Air_Lift(Coord const & air_pos, int air_px, int agl_px, int fl_px, int & lift);
	void Query_Air_Clamp(Coord const & air_pos, int air_px, int lift,
		int & clamp, int & guard, Point2D const & ref,
		int box_l, int box_t, int box_r, int box_b);
}

#endif
