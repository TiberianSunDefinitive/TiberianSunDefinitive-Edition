/*
 * The narrow elevated road bridges: the two-lane concrete one and the one-lane steel truss.
 *
 * Both stand on a tile set of their own (theatre key NarrowBridgeSet), twelve tiles each, the two-lane ones first:
 *
 *   0 west end   1 east end   2 pier    3 north end   4 south end   5 pier        6 - 11 pieces of road
 *
 * and after those the same ends and piers with railway track, six tiles each, the two-track ones first. The end or pier a span
 * starts from tells whether trains run over it; the deck overlays are the same.
 *
 * One row of cells along the crossing -- the deck row -- carries the deck overlays, and the bank ends and piers have one
 * solid cell on it, the anchor. A span is the decks between two anchors. Ends and piers are solid ground that nothing
 * damages; a span cracks and then falls whole, and a repair hut beside either end brings every span back.
 */

#ifndef NARROWHIGH_H
#define NARROWHIGH_H

#include "cell.h"

namespace NarrowHigh {

	enum {
		TILES = 12,				// Tiles of one kind of bridge.
		RAIL_FIRST = 2 * TILES,	// The railway tiles.
		RAIL_TILES = 6,
		SET_COUNT = RAIL_FIRST + 2 * RAIL_TILES,	// Tiles of the whole set.
		MAX_SPAN = 30,			// Cells looked over for the far anchor of a span.
		TRUSS_SHORTEST = 2,		// Deck cells the truss pictures are drawn for.
		TRUSS_LONGEST = 6
	};

	// Where the pictures of the railway versions begin.
	enum {
		RAIL_DECK_FRAMES = 18,		// Two lanes: after the road's decks, axis and damage as there.
		RAIL_TRUSS_FRAMES = 360,	// Truss: the layer with the roadway, a frame a slice.
		RAIL_WRECK_FRAMES = 68		// The whole set of wrecks and torn ends again.
	};

	enum PieceType {
		PIECE_NONE = -1,
		PIECE_WEST = 0,
		PIECE_EAST,
		PIECE_PIER_EW,
		PIECE_NORTH,
		PIECE_SOUTH,
		PIECE_PIER_NS,
		PIECE_ROAD
	};

	struct SpanStruct {
		Cell From;			// The anchors, west to east or north to south.
		Cell To;
		bool IsEastWest;
		int Lanes;
		bool IsRail;		// Does it carry railway track?
		bool IsHung = false;	// Does it stand on set 180 (Pacific Northwest suspension bridge)?
		int Length;			// Deck cells between them.
		bool IsWhole;		// Does every one of them carry its deck?

		Cell Step(void) const { return(IsEastWest ? Cell(1, 0) : Cell(0, 1)); }
		Cell Deck_Cell(int index) const { return(IsEastWest ? Cell(From.X + 1 + index, From.Y) : Cell(From.X, From.Y + 1 + index)); }
		OverlayType Deck(void) const;
	};

	/// The piece this cell's tile is, and how many lanes its bridge has; road pieces all answer PIECE_ROAD.
	PieceType Piece(CellClass const & cell, int * lanes = nullptr);

	/// Does the deck over this cell carry railway track?
	bool Is_Rail_Deck(CellClass const & cell);

	/// Is this cell the anchor of a bank end or a pier?
	bool Is_Anchor(CellClass const & cell);

	/// Does a span run east or south from this anchor? A fallen span still answers.
	bool Span_From(CellClass const & cell, SpanStruct & span);

	/// The span that holds this cell of the deck row, standing or fallen.
	bool Span_At(Cell const & cell, SpanStruct & span);

	/// The span a hit on this cell reaches: the deck over it, or a standing span beside the pier it belongs to.
	bool Span_Hit(Cell const & cell, SpanStruct & span, int & index);

	/// The deck cell of a fallen span this is, counted from 0, and the span; its wreck is drawn cell by cell.
	bool Fallen_At(CellClass const & cell, SpanStruct & span, int & index);

	/// The pictures of what is left of a fallen span, for the theatre being played; NULL when there are none.
	/// WRECK_ROAD and WRECK_RAIL in place of the lanes: the heaps under the stock elevated bridges.
	enum { WRECK_ROAD = 3, WRECK_RAIL = 4, WRECK_VARIANTS = 3 };
	ShapeSet const * Wreck_Shapes(int lanes);
	void Read_Wrecks(void);		// At the end of a map's load.

	/*
	 * The stock elevated road and railway bridges lose one deck piece at a time, and each comes down the way a narrow span
	 * does: it drops, lies there as a heap, goes under on water and breaks through ice.
	 */

	/// Clears local bridge fall animation records.
	void Clear(void);

	/// Is this the deck row cell of a piece of a stock elevated bridge that is gone?
	bool Stock_Fallen_At(CellClass const & cell, bool & is_rail);

	/// A deck piece of a stock elevated bridge comes down now. Called while the cell still carries its overlay.
	void Stock_Deck_Falls(CellClass const & deck);

	/// A piece of a low bridge breaks away now: it goes under on water and breaks the ice it lies over.
	void Low_Piece_Falls(CellClass const & cell);

	/// The piece that fell last at a cell, and the game frames since; OVERLAY_NONE when that was long ago. Drawing only.
	OverlayType Piece_Falling(Cell const & cell, float & age);

	enum { FALL_FRAMES = 12 };		// Game frames a piece of the deck takes to the ground.
	enum { SINK_FRAMES = 20 };		// Game frames a piece that came down on water takes to go under.
	bool Sinks_At(CellClass const & cell);

	/// Game frames since this piece of a span let go, negative while it still hangs; large once it all lies. Drawing only.
	float Fall_Age(SpanStruct const & span, int index);

	/// The first span of the crossing whose end or pier stands nearest to this cell.
	bool First_Span_Near(Cell const & cell, SpanStruct & span);

	/// Tile index offset within NarrowBridgeSet for a railway bank end or pier (24..29 for 2-track, 30..35 for 1-track truss).
	constexpr int Rail_Piece_Offset(PieceType piece, int lanes)
	{
		if (piece < PIECE_WEST || piece > PIECE_PIER_NS || (lanes != 1 && lanes != 2)) {
			return(-1);
		}
		return(RAIL_FIRST + (lanes == 1 ? RAIL_TILES : 0) + (int)piece);
	}

	/// Stamps a 1-track or 2-track elevated railway bridge (Set 102 tiles 24..35): bank ends, optional piers, and deck overlays.
	bool Stamp_Rail_Bridge(Cell const & at, bool is_east_west, int lanes, int gap, int bank_height, int const * piers, int pier_count);
}

#endif
