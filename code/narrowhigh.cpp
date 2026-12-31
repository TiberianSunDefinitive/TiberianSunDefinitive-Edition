/*
 * The narrow elevated road bridges (narrowhigh.h): reading a crossing from its tiles, and its damage, collapse and repair.
 */

#include "always.h"

#include "narrowhigh.h"
#include "bridgeimpact.h"

#include "_map.h"
#include "_tactica.h"
#include "cell.h"
#include "building3d.h"
#include "ccfile.h"
#include "damagefx.h"
#include "data.h"
#include "globals.h"
#include "gpumesh.h"
#include "gputerrain.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "map.h"
#include "overlay.h"
#include "overtype.h"
#include "shroudsync.h"
#include "renderinterp.h"
#include "scenario.h"
#include "tactical.h"
#include "tc32/tc_read_policy.hpp"
#include "tc_engine_glue.h"
#include "_theater.h"

#include <algorithm>
#include <cstdlib>
#include <vector>


using namespace NarrowHigh;


OverlayType SpanStruct::Deck(void) const
{
	if (Lanes == 1) {
		return(IsEastWest ? OVERLAY_HIGHBRIDGE_TRUSS_EW : OVERLAY_HIGHBRIDGE_TRUSS_NS);
	}
	return(IsEastWest ? OVERLAY_HIGHBRIDGE_TWO_EW : OVERLAY_HIGHBRIDGE_TWO_NS);
}


PieceType NarrowHigh::Piece(CellClass const & cell, int * lanes)
{
	if (!cell.Is_Tile_Narrow_Bridge()) {
		return(PIECE_NONE);
	}
	IsometricTileType const twin = IsometricTileTypeClass::Plain_Twin(cell.ITType);
	int const index = twin - IsometricTileTypeClass::NarrowBridgeSet;
	if (index >= RAIL_FIRST) {
		if (lanes != nullptr) {
			*lanes = (index < RAIL_FIRST + RAIL_TILES) ? 2 : 1;
		}
		return(PieceType((index - RAIL_FIRST) % RAIL_TILES));
	}
	if (lanes != nullptr) {
		*lanes = (index < TILES) ? 2 : 1;
	}
	return(PieceType(std::min(index % TILES, int(PIECE_ROAD))));
}


/*
 * The anchor's place in its tile. The tiles reach across the whole bridge: the two-lane one has a far railing, two lanes
 * and a near railing, the truss a lane between two edges; the deck row is the lane on the near side.
 */
static int Anchor_Subtile(PieceType piece, int lanes)
{
	int const rows = lanes + 2;
	int const deck = lanes;

	switch (piece) {
		case PIECE_WEST:
			return(deck * 3 + 1);		// Three cells long: road, anchor, the ground under the first deck.

		case PIECE_EAST:
		case PIECE_PIER_EW:
			return(deck * 2);

		case PIECE_NORTH:
			return(rows + deck);

		case PIECE_SOUTH:
		case PIECE_PIER_NS:
			return(deck);

		default:
			return(-1);
	}
}


bool NarrowHigh::Is_Anchor(CellClass const & cell)
{
	int lanes = 0;
	PieceType const piece = Piece(cell, &lanes);
	return(piece != PIECE_NONE && piece != PIECE_ROAD && cell.SubTile == Anchor_Subtile(piece, lanes));
}


bool NarrowHigh::Span_From(CellClass const & cell, SpanStruct & span)
{
	if (!Is_Anchor(cell)) {
		return(false);
	}
	PieceType const piece = Piece(cell, &span.Lanes);
	if (piece == PIECE_EAST || piece == PIECE_SOUTH) {
		return(false);
	}
	span.IsEastWest = (piece == PIECE_WEST || piece == PIECE_PIER_EW);
	bool const is_hung_from = (IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_SUSPENSION_BRIDGES);
	span.IsRail = (!is_hung_from && cell.ITType >= IsometricTileTypeClass::NarrowBridgeSet + RAIL_FIRST);
	span.IsHung = is_hung_from;
	span.From = cell.CellID;
	span.IsWhole = true;
	OverlayType const deck = span.Deck();
	for (span.Length = 0; span.Length <= MAX_SPAN; span.Length++) {
		Cell const at = span.Deck_Cell(span.Length);
		if (!Map.In_Radar(at)) {
			return(false);
		}
		CellClass const & probe = Map[at];
		int lanes = 0;
		PieceType const other = Piece(probe, &lanes);
		if (other != PIECE_NONE && lanes == span.Lanes && Is_Anchor(probe)
			&& (span.IsEastWest ? (other == PIECE_EAST || other == PIECE_PIER_EW) : (other == PIECE_SOUTH || other == PIECE_PIER_NS))) {
			bool const is_hung_to = (IsometricTileTypeClass::Further_Set(probe.ITType) == HalfCliff::FURTHER_SUSPENSION_BRIDGES);
			if (is_hung_from != is_hung_to) {
				return(false);		// Mixed set-102 and set-180 anchors are no span.
			}
			span.To = at;
			return(span.Length > 0);
		}
		if (!probe.IsBridgeDeck || probe.Overlay != deck) {
			span.IsWhole = false;
		}
	}
	return(false);
}


static bool Span_Back(Cell const & cell, bool east_west, SpanStruct & span)
{
	Cell at = cell;
	for (int guard = 0; guard <= MAX_SPAN; guard++) {
		at -= east_west ? Cell(1, 0) : Cell(0, 1);
		if (!Map.In_Radar(at)) {
			return(false);
		}
		if (Is_Anchor(Map[at])) {
			return(Span_From(Map[at], span) && span.IsEastWest == east_west && guard < span.Length);
		}
	}
	return(false);
}


bool NarrowHigh::Span_At(Cell const & cell, SpanStruct & span)
{
	return(!Is_Anchor(Map[cell]) && (Span_Back(cell, true, span) || Span_Back(cell, false, span)));
}


bool NarrowHigh::Is_Rail_Deck(CellClass const & cell)
{
	CellClass const * const deck = cell.Get_Bridge_Deck_CellClass();
	SpanStruct span;
	return(deck != nullptr && Overlay_Is_Narrow_High_Bridge(deck->Overlay) && Span_At(deck->CellID, span) && span.IsRail);
}


/*
 * The anchor of the tile a cell belongs to.
 */
static Cell Anchor_Of(CellClass const & cell)
{
	int lanes = 0;
	PieceType const piece = Piece(cell, &lanes);
	int const anchor = Anchor_Subtile(piece, lanes);
	if (anchor < 0) {
		return(CELL_NONE);
	}
	int const width = IsometricTileTypes[cell.ITType]->Width;
	int const at = cell.SubTile;
	return(cell.CellID + Cell(anchor % width - at % width, anchor / width - at / width));
}


/*
 * The span that ends at an anchor.
 */
static bool Span_To(Cell const & anchor, SpanStruct & span)
{
	PieceType const piece = Piece(Map[anchor]);
	if (piece == PIECE_WEST || piece == PIECE_NORTH) {
		return(false);
	}
	bool const east_west = (piece == PIECE_EAST || piece == PIECE_PIER_EW);
	return(Span_Back(anchor - (east_west ? Cell(1, 0) : Cell(0, 1)), east_west, span) && span.To == anchor);
}


bool NarrowHigh::Span_Hit(Cell const & cell, SpanStruct & span, int & index)
{
	CellClass const & at = Map[cell];
	CellClass const * deck = at.Get_Bridge_Deck_CellClass();
	if (deck != nullptr && Overlay_Is_Narrow_High_Bridge(deck->Overlay)) {
		if (!Span_At(deck->CellID, span)) {
			return(false);
		}
		index = span.IsEastWest ? deck->CellID.X - span.From.X - 1 : deck->CellID.Y - span.From.Y - 1;
		return(true);
	}

	PieceType const piece = Piece(at);
	if (piece == PIECE_PIER_EW || piece == PIECE_PIER_NS) {
		Cell const anchor = Anchor_Of(at);
		if (anchor != CELL_NONE && Map.In_Radar(anchor) && Is_Anchor(Map[anchor])) {
			if (Span_From(Map[anchor], span) && span.IsWhole) {
				index = 0;
				return(true);
			}
			if (Span_To(anchor, span) && span.IsWhole) {
				index = span.Length - 1;
				return(true);
			}
		}
	}
	return(false);
}


bool NarrowHigh::First_Span_Near(Cell const & cell, SpanStruct & span)
{
	enum { REACH = 3 };

	Cell anchor = CELL_NONE;
	int best = 0;
	for (int y = -REACH; y <= REACH; y++) {
		for (int x = -REACH; x <= REACH; x++) {
			Cell const probe = cell + Cell(x, y);
			if (!Map.In_Radar(probe)) {
				continue;
			}
			Cell const found = Anchor_Of(Map[probe]);
			int const dist = std::max(abs(x), abs(y)) * 4 + abs(x) + abs(y);
			if (found != CELL_NONE && Map.In_Radar(found) && Is_Anchor(Map[found]) && (anchor == CELL_NONE || dist < best)) {
				anchor = found;
				best = dist;
			}
		}
	}
	if (anchor == CELL_NONE) {
		return(false);
	}
	SpanStruct before;
	for (int guard = 0; guard < MAP_CELL_W && Span_To(anchor, before); guard++) {
		anchor = before.From;
	}
	return(Span_From(Map[anchor], span));
}


/*
 * The zone connection a span was recorded as.
 */
static ZoneConnectionClass * Span_Connection(SpanStruct const & span)
{
	for (int attempt = 0; attempt < 2; attempt++) {
		for (int index = 0; index < Map.ZoneConnections.Count(); index++) {
			ZoneConnectionClass & con = Map.ZoneConnections[index];
			if (con.Type == 0 && con.From == span.From && con.To == span.To) {
				return(&con);
			}
		}
		if (attempt == 0) {
			Map.Compute_Zone_Connections();
		}
	}
	return(nullptr);
}


/*
 * The screen area of a span, the truss over it and the dust below it.
 */
static void Redraw_Span(SpanStruct const & span)
{
	if (TacticalMap == NULL) {
		return;
	}
	Point2D from;
	Point2D to;
	TacticalMap->Coord_To_Pixel(Coord(span.From, LEVEL_LEPTON_H * Map[span.From].Height), from);
	TacticalMap->Coord_To_Pixel(Coord(span.To, LEVEL_LEPTON_H * Map[span.To].Height), to);
	int const pad_side = span.IsHung ? 290 : 80;
	int const pad_up = span.IsHung ? 230 : 112;
	int const pad_down = span.IsHung ? 200 : 112;
	Rect const area(std::min(from.X, to.X) - pad_side, std::min(from.Y, to.Y) - pad_up, abs(from.X - to.X) + 2 * pad_side, abs(from.Y - to.Y) + pad_up + pad_down);
	TacticalMap->Register_Dirty_Area(area, false);
}


bool NarrowHigh::Fallen_At(CellClass const & cell, SpanStruct & span, int & index)
{
	if (!cell.WasUnderBridge || cell.IsUnderBridge || cell.IsBridgeDeck || !Span_At(cell.CellID, span) || span.IsWhole) {
		return(false);
	}
	index = span.IsEastWest ? cell.CellID.X - span.From.X - 1 : cell.CellID.Y - span.From.Y - 1;
	return(true);
}


ShapeSet const * NarrowHigh::Wreck_Shapes(int lanes)
{
	if (Scen == NULL || lanes < 1 || lanes > 4) {
		return(NULL);
	}
	struct Entry {
		TheaterType Theater;
		int Lanes;
		ShapeSet const * Shapes;
	};
	static std::vector<Entry> _loaded;		// Kept for the session: the sprite atlas knows shapes by their address.

	for (Entry const & entry : _loaded) {
		if (entry.Theater == Scen->Theater && entry.Lanes == lanes) {
			return(entry.Shapes);
		}
	}
	char fullname[_MAX_FNAME+_MAX_EXT];
	static char const * const _names[] = { "THWRCK", "NHWRCK", "HBWRCK", "RBWRCK" };
	_makepath(fullname, NULL, NULL, _names[lanes - 1], Theater_Art_Suffix(_names[lanes - 1], Scen->Theater));
	CCFileClass file(fullname);
	ShapeSet const * shapes = file.Is_Available() ? (ShapeSet const *)Load_Alloc_Data(file) : NULL;
	Tc32_On_Shp_Demand_Loaded(fullname, shapes);
	_loaded.push_back({ Scen->Theater, lanes, shapes });
	return(shapes);
}


/// <summary>
/// Reads the wreck pictures of every kind of elevated bridge on the map, their HD art too, when no 3D bridge model draws the
/// collapse. One kind of those is a hundred megabytes, so when 2D wrecks are needed it is read with the map and not on collapse.
/// </summary>
void NarrowHigh::Read_Wrecks(void)
{
	bool const mesh_on = GpuTerrain_World_View_Active() && GpuMesh_Available();
	bool const b3d_on = Building3D::Enabled();
	bool const narrow_3d = tc32::BridgeWreckHas3D(mesh_on, b3d_on, Debug_Map, Building3D::Bridge_Ending("NHRD01"), false);
	bool const wide_3d = tc32::BridgeWreckHas3D(mesh_on, b3d_on, Debug_Map, Building3D::Bridge_Ending("BRIDGE"), false);
	if (narrow_3d && wide_3d) {
		return;
	}
	bool stands[WRECK_RAIL + 1] = {};
	Map.Reset_Iterator();
	for (CellClass * cell = Map.Iterate(); cell != NULL; cell = Map.Iterate()) {
		int lanes = 0;
		if (IsometricTileTypeClass::Further_Set(cell->ITType) != HalfCliff::FURTHER_SUSPENSION_BRIDGES
			&& Piece(*cell, &lanes) != PIECE_NONE) {
			stands[lanes] = true;
		} else if (cell->Is_Tile_Train_Bridge()) {
			stands[WRECK_RAIL] = true;
		} else if (cell->Is_Tile_Bridge()) {
			stands[WRECK_ROAD] = true;
		}
	}
	for (int kind = 1; kind <= WRECK_RAIL; kind++) {
		bool const has_3d = (kind <= 2) ? narrow_3d : wide_3d;
		if (stands[kind] && !has_3d) {
			Tc32_Sprite(Wreck_Shapes(kind));	// The shapes stay for the session, their HD art only while its theatre is played.
		}
	}
}


/*
 * The spans that came down last, for drawing their fall. Never saved and never read by the simulation.
 */
struct FallStruct {
	Cell From;
	int Hit;
	int Started;
};
static std::vector<FallStruct> _Falls;
static int _LastFrame = -1;


static void Check_Frame(void)
{
	int const now = (int)Frame;
	if (_LastFrame >= 0 && now < _LastFrame) {
		NarrowHigh::Clear();
	}
	_LastFrame = now;
}


/*
 * The slab breaks up from the cell that was hit, the steel frame goes as one, its hit part a little ahead.
 */
static float Fall_Delay(NarrowHigh::SpanStruct const & span, int hit, int index)
{
	return(BridgeImpact::Delay_Tenths(span.Lanes == 1, abs(index - hit)) / 10.0f);
}


/// <summary>
/// Does a piece of a narrow elevated bridge that falls on this cell go under? Open water swallows it, ice breaks under it; a shore
/// does not.
/// </summary>
bool NarrowHigh::Sinks_At(CellClass const & cell)
{
	return(cell.Land_Type() == LAND_WATER || cell.Is_Tile_Water() || (Scen->Theater == THEATER_SNOW && MapClass::Is_Tile_Water_Ice(cell.ITType)));
}


float NarrowHigh::Fall_Age(SpanStruct const & span, int index)
{
	Check_Frame();
	for (FallStruct const & fall : _Falls) {
		if (fall.From == span.From && Frame >= fall.Started && Frame - fall.Started < 90) {
			return(float(Frame - fall.Started) + RenderInterp::Alpha() - Fall_Delay(span, fall.Hit, index));
		}
	}
	return(1.0e6f);
}


/*
 * The single pieces of stock bridges that came down last. Never saved and never read by the simulation.
 */
struct PieceFallStruct {
	Cell At;
	OverlayType Type;
	int Started;
};
static std::vector<PieceFallStruct> _PieceFalls;


static void Note_Piece_Fall(CellClass const & cell)
{
	_PieceFalls.erase(std::remove_if(_PieceFalls.begin(), _PieceFalls.end(), [&](PieceFallStruct const & fall) {
		return(fall.At == cell.CellID || Frame < fall.Started || Frame - fall.Started >= 90);
	}), _PieceFalls.end());
	_PieceFalls.push_back({ cell.CellID, cell.Overlay, Frame });
}


void NarrowHigh::Clear(void)
{
	_Falls.clear();
	_PieceFalls.clear();
	_LastFrame = -1;
}


OverlayType NarrowHigh::Piece_Falling(Cell const & cell, float & age)
{
	Check_Frame();
	for (PieceFallStruct const & fall : _PieceFalls) {
		if (fall.At == cell && Frame >= fall.Started && Frame - fall.Started < 90) {
			age = float(Frame - fall.Started) + RenderInterp::Alpha();
			return(fall.Type);
		}
	}
	age = 1.0e6f;
	return(OVERLAY_NONE);
}


bool NarrowHigh::Stock_Fallen_At(CellClass const & cell, bool & is_rail)
{
	if (!cell.WasUnderBridge || cell.IsUnderBridge || cell.IsBridgeDeck || cell.Overlay != OVERLAY_NONE || cell.Is_Tile_High_Bridge()) {
		return(false);
	}

	/*
	 * The strip under a piece is four cells wide, the deck row is the third of them, counted from the far side.
	 */
	bool const east_west = cell.IsBridgeEastWest;
	Cell const across = east_west ? Cell(0, 1) : Cell(1, 0);
	auto const in_strip = [&](Cell const & at) {
		return(Map.Is_Valid(at) && Map[at].WasUnderBridge && bool(Map[at].IsBridgeEastWest) == east_west);
	};
	if (!in_strip(cell.CellID + across) || in_strip(cell.CellID + across + across) || !in_strip(cell.CellID - across) || !in_strip(cell.CellID - across - across)) {
		return(false);
	}

	/*
	 * The nearest end or pier on the deck row tells which of the two bridges this was.
	 */
	Cell const along = east_west ? Cell(1, 0) : Cell(0, 1);
	for (int way = 0; way < 2; way++) {
		Cell at = cell.CellID;
		for (int step = 0; step < MAX_SPAN; step++) {
			at = (way == 0) ? at - along : at + along;
			if (!Map.Is_Valid(at)) {
				break;
			}
			CellClass const & there = Map[at];
			if (there.Is_Tile_Train_Bridge() || there.Is_Tile_Bridge()) {
				is_rail = there.Is_Tile_Train_Bridge();
				return(true);
			}
			if (!there.WasUnderBridge && !there.IsUnderBridge) {
				break;
			}
		}
	}
	return(false);
}


void NarrowHigh::Stock_Deck_Falls(CellClass const & deck)
{
	if (deck.Overlay == OVERLAY_NONE) {
		return;
	}
	Note_Piece_Fall(deck);
	DamageFX::Span_Piece_Fell(deck.CellID, 3, 0.0f, false);
	Cell const across = deck.IsBridgeEastWest ? Cell(0, 1) : Cell(1, 0);
	for (int row = -1; row <= 1; row++) {
		Cell const at = (row < 0) ? deck.CellID - across : (row > 0) ? deck.CellID + across : deck.CellID;
		if (Map.Is_Valid(at)) {
			Map.Schedule_Bridge_Impact(at, FALL_FRAMES);
		}
	}
}


void NarrowHigh::Low_Piece_Falls(CellClass const & cell)
{
	Note_Piece_Fall(cell);
	DamageFX::Low_Piece_Fell(cell.CellID);
	if (Scen->Theater == THEATER_SNOW && !cell.Is_Tile_Water() && MapClass::Is_Tile_Water_Ice(cell.ITType)) {
		Map.Schedule_Bridge_Impact(cell.CellID, 1);
	}
}


static void Start_Fall(SpanStruct const & span, int hit)
{
	_Falls.erase(std::remove_if(_Falls.begin(), _Falls.end(), [&](FallStruct const & fall) {
		return(fall.From == span.From || Frame < fall.Started || Frame - fall.Started >= 90);
	}), _Falls.end());
	_Falls.push_back({ span.From, hit, Frame });
	for (int index = 0; index < span.Length; index++) {
		DamageFX::Span_Piece_Fell(span.Deck_Cell(index), span.Lanes, Fall_Delay(span, hit, index), index == 0 || index == span.Length - 1);
	}
}


/// <summary>
/// Damages the narrow elevated bridge at a cell.
/// The first hit cracks the deck, the second one on the cracked part brings the whole span down, from pier to pier. The
/// truss is one frame, so it is bent over its full length at once. Banks and piers are never hurt.
/// </summary>
/// <param name="cell">The cell of the bridge, of the ground beneath it, or of one of its piers.</param>
/// <returns>bool; Did the span come down this time?</returns>
bool MapClass::Damage_Narrow_Bridge(Cell const & cell)
{
	SpanStruct span;
	int hit = 0;
	if (!Span_Hit(cell, span, hit) || !span.IsWhole) {
		return(false);
	}

	int const base = span.IsEastWest ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1;
	int const damaged = base + (OVERLAYDATA_BRIDGE_EW_DAMAGED - OVERLAYDATA_BRIDGE_EW_FULL1);

	if (Map[span.Deck_Cell(hit)].OverlayData != damaged) {
		for (int index = 0; index < span.Length; index++) {
			CellClass & deck = Map[span.Deck_Cell(index)];
			if (index == hit || span.Lanes == 1) {
				deck.OverlayData = damaged;
			} else if (deck.OverlayData != damaged && abs(index - hit) == 1) {
				deck.OverlayData = base + (index < hit ? OVERLAYDATA_BRIDGE_EW_TRANSITION2 : OVERLAYDATA_BRIDGE_EW_TRANSITION1);
			}
		}
		Redraw_Span(span);
		return(false);
	}

	for (int index = 0; index < span.Length; index++) {
		CellClass & deck = Map[span.Deck_Cell(index)];
		deck.Set_Under_Bridge(High_Bridge_Facing(span.Deck()), false, span.Lanes);
		deck.OverlayData = 0;
		deck.Overlay = OVERLAY_NONE;
		Map.Radar_Background(deck.CellID);
	}
	Start_Fall(span, hit);
	for (int index = 0; index < span.Length; index++) {
		// Whole frames, rounded up, of the delay the pieces are drawn with (Fall_Delay).
		int const away = abs(index - hit);
		int const lands = BridgeImpact::Landing_Frame(NarrowHigh::FALL_FRAMES, span.Lanes == 1, away);
		CellClass const * lane = &Map[span.Deck_Cell(index)];
		for (int k = 0; k < span.Lanes; k++) {
			Map.Schedule_Bridge_Impact(lane->CellID, lands);
			lane = &lane->Adjacent_Cell(High_Bridge_Facing(span.Deck()));
		}
	}
	Spring_Bridge_Destruction_Triggers(span.Deck_Cell(0), span.To);

	ZoneConnectionClass * con = Span_Connection(span);
	if (con != nullptr && con->IsPassable) {
		Unregister_Subzone_Connection(con);
		con->IsPassable = false;
	}
	Zone_Reset();
	Redraw_Span(span);
	return(true);
}


/// <summary>
/// Repairs the narrow elevated bridge whose end or pier stands by a cell.
/// Every span of the crossing is put back whole, from one bank to the other.
/// </summary>
/// <param name="cell">The cell of the repair hut or the engineer.</param>
/// <param name="check">Only look: is there a fallen span to put back?</param>
/// <returns>bool; Was this a narrow elevated bridge? With check, is one of its spans down?</returns>
bool MapClass::Repair_Narrow_Bridge(Cell const & cell, bool check)
{
	SpanStruct span;
	if (!First_Span_Near(cell, span)) {
		return(false);
	}

	bool reset = false;
	if (!check) {
		ShroudSync::Touch_All();
	}
	for (int guard = 0; guard < MAP_CELL_W; guard++) {
		if (check) {
			if (!span.IsWhole) {
				return(true);
			}
		} else {
			OverlayType const type = span.Deck();
			for (int index = 0; index < span.Length; index++) {
				CellClass & deck = Map[span.Deck_Cell(index)];
				if (!deck.IsBridgeDeck || deck.Overlay != type) {
					OverlayType const before = deck.Overlay;
					new OverlayClass(OverlayTypes[type], deck.CellID, HOUSE_NONE);
					DamageFX::Bridge_Built(deck.CellID, before);
				}
				if (deck.Overlay == type) {
					deck.OverlayData = span.IsEastWest ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1;
				}
				deck.BridgeHealth = 0;
			}
			ZoneConnectionClass * con = Span_Connection(span);
			if (con != nullptr && !con->IsPassable) {
				con->IsPassable = true;
				Register_Subzone_Connection(con);
				reset = true;
			}
			Redraw_Span(span);
		}
		if (!Span_From(Map[span.To], span)) {
			break;
		}
	}
	if (reset) {
		Zone_Reset();
	}
	return(!check);
}


static void Place_Narrow_Rail_Tile(IsometricTileType ittype, Cell const & origin, int bank_height)
{
	IsometricTileTypeClass * itype = IsometricTileTypes[ittype];
	IsoTileSet * set = (IsoTileSet *)itype->Get_Image_Data();
	if (set == NULL) {
		return;
	}
	for (int y = 0; y < itype->Height; y++) {
		for (int x = 0; x < itype->Width; x++) {
			Cell const ncell = origin + Cell(x, y);
			if (!Map.In_Radar(ncell)) {
				continue;
			}
			int const subtile = itype->SubTile_Index(x, y);
			IsoTileRecord const * record = set->Fetch_Record_Pointer_Unsafe(subtile);
			if (record == NULL) {
				continue;
			}
			CellClass & cell = Map[ncell];
			cell.ITType = itype->HeapID;
			cell.SubTile = (unsigned char)subtile;
			cell.Height = (char)(bank_height + record->Height - 4);
			cell.Ramp = record->RampType;
		}
	}
}


bool NarrowHigh::Stamp_Rail_Bridge(Cell const & at, bool is_east_west, int lanes, int gap, int bank_height, int const * piers, int pier_count)
{
	if ((lanes != 1 && lanes != 2) || gap < 1 || gap > MAX_SPAN || IsometricTileTypeClass::NarrowBridgeSet == ISOTILE_INVALID
		|| IsometricTileTypeClass::NarrowBridgeSet + SET_COUNT > IsometricTileTypes.Count()
		|| OverlayTypes.Count() <= OVERLAY_HIGHBRIDGE_TRUSS_NS) {
		return(false);
	}

	auto spot = [&](int along, int row) { return(is_east_west ? at + Cell(along, row) : at + Cell(row, along)); };
	auto tile_of = [&](PieceType piece) { return(IsometricTileType((int)IsometricTileTypeClass::NarrowBridgeSet + Rail_Piece_Offset(piece, lanes))); };

	int const rows = lanes + 2;
	int const last = gap + 1;

	Place_Narrow_Rail_Tile(tile_of(is_east_west ? PIECE_WEST : PIECE_NORTH), spot(-1, 0), bank_height);
	Place_Narrow_Rail_Tile(tile_of(is_east_west ? PIECE_EAST : PIECE_SOUTH), spot(last, 0), bank_height);
	for (int index = 0; index < pier_count; index++) {
		if (piers != nullptr && piers[index] > 0 && piers[index] < last) {
			Place_Narrow_Rail_Tile(tile_of(is_east_west ? PIECE_PIER_EW : PIECE_PIER_NS), spot(piers[index], 0), bank_height);
		}
	}

	for (int along = -1; along <= last + 1; along++) {
		for (int row = 0; row < rows; row++) {
			Cell const c = spot(along, row);
			if (Map.In_Radar(c)) {
				Map[c].Recalc_Attributes(-1);
			}
		}
	}

	OverlayType const deck = is_east_west
		? (lanes == 1 ? OVERLAY_HIGHBRIDGE_TRUSS_EW : OVERLAY_HIGHBRIDGE_TWO_EW)
		: (lanes == 1 ? OVERLAY_HIGHBRIDGE_TRUSS_NS : OVERLAY_HIGHBRIDGE_TWO_NS);
	for (int along = 1; along < last; along++) {
		Cell const c = spot(along, lanes);
		if (Map.In_Radar(c) && !Is_Anchor(Map[c])) {
			new OverlayClass(OverlayTypes[deck], c, HOUSE_NONE);
		}
	}
	return(true);
}
