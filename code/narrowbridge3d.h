/*
 * The narrow elevated bridges as models (HD\Bridges\<SET>_<PIECE>[_W].TSM):
 *   - TRUSS_*   : one-lane steel truss road bridge (whole, damaged, falling, torn stubs, wrecks, pier, heads)
 *   - RTRUSS_*  : one-lane steel truss railway bridge (same, with 1999 single-guide-rail trough)
 *   - NROAD_*   : two-lane concrete road bridge (whole, worn, cracked, damaged, falling, torn stubs, wrecks, pier, heads)
 *   - NRAIL_*   : two-lane concrete railway bridge (same, with twin 1999 single-guide-rail troughs)
 * Each kind is an independent set that stands in only when every one of its models is loaded; until then,
 * and without them, the pictures are drawn. Once a set is in, no state falls back to pictures.
 * Nothing here reaches the simulation, a save or a checksum.
 */

#ifndef NARROWBRIDGE3D_H
#define NARROWBRIDGE3D_H

#include "cell.h"
#include "narrowhigh.h"

#include <functional>

class LightConvertClass;

namespace NarrowBridge3D {

	/// Forgets the bridges of the map before. At the end of a map's load.
	void Read_Map(void);

	/// Queues the narrow bridge model sets actually present on the loaded map before GpuMesh_Preload_Flush().
	void Preload_Scenario(void);

	/// Once a picture, before the ground is walked: finds the heads and piers and settles which sets stand in.
	void Update(void);

	/// Is this cell's raised picture part of a head or pier that a loaded set stands for? Only reads, for the ground workers.
	bool Covers(CellClass const & cell, bool replace_bank = false);

	/// Does a model stand for the deck of this two-lane span?
	bool Is_Deck(CellClass const & cell);

	/// Do models stand for the whole narrow span this deck cell belongs to, of one lane or two?
	bool Is_Span(CellClass const & deck);

	/// Draws the 3D steel truss bays (road or railway, whole or damaged) attached to this deck cell.
	bool Draw_Truss(CellClass const & cell, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// Draws a 3D two-lane narrow concrete deck cell (road or railway, whole or damaged).
	bool Draw_Deck(CellClass const & cell, int frame, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// Draws a falling narrow span cell, its ground/water/ice wreck, and its torn end stubs (all four narrow kinds).
	bool Draw_Fallen(CellClass const & cell, NarrowHigh::SpanStruct const & span, int index, float clearing,
		Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// The narrow heads and piers in the view. shows tells whether the ground of a cell is drawn.
	void Draw_Supports(Rect const & cliprect, std::function<bool(Cell const &)> const & shows);
}

#endif
