/*
 * The stock elevated road and railway bridges as models: deck, piers and heads (HD\Bridges\, made to the pictures of 1999).
 * Each set stands in only when every one of its models is loaded; until then, and without them, the pictures are drawn.
 * Nothing here reaches the simulation, a save or a checksum.
 */

#ifndef BRIDGE3D_H
#define BRIDGE3D_H

#include "cell.h"

#include <functional>

class LightConvertClass;

namespace Bridge3D {

	/// Forgets the bridges of the map before. At the end of a map's load.
	void Read_Map(void);

	/// Queues the bridge model sets actually present on the loaded map before GpuMesh_Preload_Flush().
	void Preload_Scenario(void);

	/// Once a picture, before the ground is walked: finds the heads and piers and settles which sets are drawn from models.
	void Update(void);

	/// Is this cell's raised picture part of a head or pier that a model stands for? Only reads, for the workers that walk the ground.
	bool Covers(CellClass const & cell);

	/// Is the deck over this cell drawn as a model?
	bool Is_Deck(CellClass const & cell);

	/// Does a model of any elevated bridge, wide or narrow, stand for the span over this cell? Then the span throws its shadow itself.
	bool Span_Is_Model(CellClass const & cell);

	/// Is the road at this place, of any bridge, the model's own? on_bridge: up on the deck, else down on the cell.
	bool Road_Is_Model(CellClass const & cell, bool on_bridge);

	/// The deck piece over a cell. frame is the one of its picture; nothing is drawn while a repaired piece is still to come.
	bool Draw_Deck(CellClass const & cell, int frame, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// A deck piece on its way down, fallen 0 .. 1 of the drop.
	bool Draw_Falling(CellClass const & cell, bool is_rail, float fallen, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// What lies where a piece came down: sunk by some pixels, and gone is the share of it that has faded.
	bool Draw_Heap(CellClass const & cell, bool is_rail, float sunk, float gone, Point2D const & xpoint, Rect const & cliprect, LightConvertClass const & drawer, int brightness);

	/// The heads and piers in the view. shows tells whether the ground of a cell is drawn.
	void Draw_Supports(Rect const & cliprect, std::function<bool(Cell const &)> const & shows);
}

#endif
