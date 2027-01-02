/*
 * The two kinds of railway in Tokyo (groundrail.h) and shared 3D (Cell, Layer)
 * track graph builder used by both GroundRail and RailTraffic.
 */

#include "always.h"

#include "groundrail.h"

#include "_map.h"
#include "cell.h"
#include "elevrail.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "map.h"
#include "mapgen.h"
#include "narrowhigh.h"
#include "overlay.h"
#include "overtype.h"
#include "scenario.h"
#include "shapeset.h"
#include "tube.h"
#include "tunnelset.h"

#include <algorithm>
#include <unordered_set>
#include <vector>

namespace {

	enum { FRAME_CROSSING_Y = 26, FRAME_CROSSING_X = 27 };		// The first twelve frames are the twelve pieces, these the level crossings.

	OverlayType _TwoRails = OVERLAY_NONE;
	std::unordered_set<int> _Monorail;


	int Key(Cell const & at)
	{
		return((int(at.Y) << 16) | (int(at.X) & 0xFFFF));
	}


	bool Cell_In_Map_Array(Cell const & c)
	{
		return(c.X >= 0 && c.Y >= 0 && c.X < (int)MapCellStride && c.Y < (int)MapCellStride && Map.In_Radar(c));
	}


	bool Is_Road_Cell(CellClass const & cell)
	{
		// Exclude non-road pavement (PaveTile / MiscPaveTile rail yards, plazas, sidewalks) which also carry LAND_ROAD.
		return(cell.Is_Tile_Paved_Road()
			|| cell.Is_Tile_Paved_Road_End()
			|| cell.Is_Tile_Paved_Road_Slope()
			|| cell.Is_Tile_Dirt_Road()
			|| cell.Is_Tile_Narrow_Road());
	}


	bool Is_Road(int x, int y)
	{
		Cell const at(x, y);
		return(Map.Is_Valid(at) && Is_Road_Cell(Map[at]));
	}


	bool Is_Ground_Rail_Track(int x, int y)
	{
		Cell const at(x, y);
		if (!Map.Is_Valid(at)) {
			return(false);
		}
		CellClass const & cell = Map[at];
		if (ElevRail::Is_Elevated_Rail(cell.Overlay) || cell.IsBridgeDeck || cell.IsUnderBridge) {
			return(false);
		}
		return((cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_16)
			|| cell.Land_Type() == LAND_RAILROAD);
	}


	// Recognizes 1..3 consecutive parallel ground-rail tracks bounded by road tiles on both sides along (dx, dy),
	// mirroring UrbanDirector's Is_Multi_Track_Crossing so multi-track JR crossings draw asphalt crossing planks.
	bool Is_Multi_Track_Road_Crossing(int x, int y, int dx, int dy)
	{
		int neg = 0;
		while (neg < 3 && Is_Ground_Rail_Track(x - dx * (neg + 1), y - dy * (neg + 1))) {
			++neg;
		}
		int pos = 0;
		while (pos < 3 && Is_Ground_Rail_Track(x + dx * (pos + 1), y + dy * (pos + 1))) {
			++pos;
		}
		int const total = neg + 1 + pos;
		if (total < 1 || total > 3) {
			return(false);
		}
		return(Is_Road(x - dx * (neg + 1), y - dy * (neg + 1))
			&& Is_Road(x + dx * (pos + 1), y + dy * (pos + 1)));
	}


	bool Is_Road_Adjacent(Cell const & cell)
	{
		if (Cell_In_Map_Array(cell) && Is_Road_Cell(Map[cell])) {
			return(true);
		}
		constexpr int CARD[4] = { 0, 2, 4, 6 };
		for (int d : CARD) {
			Cell const nb(cell.X + RailNetwork::DX[d], cell.Y + RailNetwork::DY[d]);
			if (Cell_In_Map_Array(nb) && Is_Road_Cell(Map[nb])) {
				return(true);
			}
		}
		return(false);
	}


	// Detects whether a TrainBridgeSet span connects to approach tracks on its across1 centerline (RMG)
	// or directly on its IsBridgeDeck row (stock TS maps), keeping the corridor a clean degree-2 chain.
	bool Stock_Bridge_Connects_On_Centerline(Cell const & deck_cell)
	{
		CellClass const & deck = Map[deck_cell];
		bool const ew = deck.IsBridgeEastWest;
		FacingType const step_pos = ew ? FACING_E : FACING_S;
		FacingType const step_neg = ew ? FACING_W : FACING_N;
		FacingType const across = ew ? FACING_N : FACING_W;
		Cell const center = deck.Adjacent_Cell(across).Fetch_CellID();

		auto leads_to_rail = [](Cell start, FacingType dir) {
			Cell cur = start;
			for (int k = 0; k < 20; k++) {
				cur = Adjacent_Cell(cur, dir);
				if (!Cell_In_Map_Array(cur)) return(false);
				CellClass const & cc = Map[cur];
				if (cc.IsUnderBridge) continue;
				if (cc.Land_Type() == LAND_RAILROAD) return(true);
				// Step past 1-2 bank tile subtiles to reach the approach track.
				if (cc.Is_Tile_Train_Bridge()) {
					Cell const next = Adjacent_Cell(cur, dir);
					if (Cell_In_Map_Array(next) && Map[next].Land_Type() == LAND_RAILROAD) return(true);
					Cell const next2 = Adjacent_Cell(next, dir);
					if (Cell_In_Map_Array(next2) && Map[next2].Land_Type() == LAND_RAILROAD) return(true);
				}
				return(false);
			}
			return(false);
		};

		bool const center_hits = leads_to_rail(center, step_pos) || leads_to_rail(center, step_neg);
		bool const deck_hits = leads_to_rail(deck_cell, step_pos) || leads_to_rail(deck_cell, step_neg);
		return(center_hits && !deck_hits);
	}
}


void GroundRail::Build_Map_Graph(RailNetwork::Graph3D & graph)
{
	using namespace RailNetwork;

	int const side = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	if (side <= 0) {
		graph.Resize(0, 0);
		return;
	}
	graph.Resize(side, side);

	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const at(x, y);
			if (!Cell_In_Map_Array(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			if (Map.In_Local_Radar(at)) {
				graph.Set_Playable(x, y);
			}
			std::int16_t const ground_h = static_cast<std::int16_t>(cell.Height);
			int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
			std::uint8_t const tunnel_seed_aux = Is_Monorail_Only_Tunnel_Further(further)
				? static_cast<std::uint8_t>(AUX_MONORAIL_SEED | AUX_TUNNEL_MOUTH)
				: (TunnelSet::Bed_Of_Further(further) == TunnelSet::Bed::RAIL ? AUX_TUNNEL_MOUTH : AUX_NONE);

			// 1. Standard TRACKS01..16 overlays (incl. X-crossings TRACKS13..16) with exact edge heading masks.
			if (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_16) {
				int const piece = (int)cell.Overlay - (int)OVERLAY_TRAIN_01 + 1;
				std::uint8_t const mask = Ground_Track_Allowed_Dirs(piece);
				std::uint8_t flags = NODE_RAIL;
				if (piece == 3 || piece == 4 || piece == 1 || piece == 2) {
					flags |= NODE_STRAIGHT;
				}
				if (piece >= 13 && piece <= 16) {
					flags |= NODE_X_CROSSING;
				}
				if (Is_Road_Adjacent(at)) {
					flags |= NODE_ROAD_ADJ;
				}
				graph.Set_Node(x, y, Layer::Ground, flags, mask != 0u ? mask : 0xFFu, ground_h, true, tunnel_seed_aux);
				continue;
			}

			// 1b. Elevated monorail decks (ERAILH/ERAILM) and cardinal/diagonal transition ramps (ERAILR).
			if (ElevRail::Is_Elevated_Rail(cell.Overlay)) {
				std::uint8_t const mask = ElevRail::Track_Allowed_Dirs(cell.Overlay, cell.OverlayData);
				if (mask != 0u) {
					bool const is_deck = ElevRail::Is_Elevated_Deck(cell.Overlay)
						|| (ElevRail::Is_Elevated_Ramp(cell.Overlay) && ElevRail::Ramp_Step(cell.OverlayData) > 0);
					std::uint8_t flags = NODE_RAIL | (is_deck ? NODE_BRIDGE_DECK : 0u);
					if (ElevRail::Is_Straight_Deck_Data(cell.OverlayData) || ElevRail::Is_Elevated_Ramp(cell.Overlay)) {
						flags |= NODE_STRAIGHT;
					}
					if (ElevRail::Is_Elevated_Deck(cell.Overlay)) {
						if (ElevRail::Is_X_Crossing_Deck_Data(cell.OverlayData)) flags |= NODE_X_CROSSING;
						if (ElevRail::Is_Y_Switch_Deck_Data(cell.OverlayData)) flags |= NODE_Y_SWITCH;
						if (ElevRail::Is_Buffer_Deck_Data(cell.OverlayData)) flags |= NODE_BUFFER_STOP;
					}
					Layer const layer = Layer_For_ElevRail(cell.Overlay, cell.OverlayData);
					int const deck_lvl = ElevRail::Deck_Height_Levels(cell.Overlay, cell.OverlayData);
					std::uint8_t aux = AUX_MONORAIL_SEED;
					if (ElevRail::Is_Elevated_Ramp(cell.Overlay)) {
						aux |= AUX_RAMP;
					}
					graph.Set_Node(
						x, y, layer, flags, mask,
						static_cast<std::int16_t>(ground_h + deck_lvl), true, aux);
				}
				continue;
			}

			// 2. NarrowHigh elevated rail bridge deck row.
			if (cell.IsBridgeDeck && NarrowHigh::Is_Rail_Deck(cell)) {
				std::uint8_t const mask = cell.IsBridgeEastWest
					? static_cast<std::uint8_t>((1u << 2) | (1u << 6))
					: static_cast<std::uint8_t>((1u << 0) | (1u << 4));
				int const deck_lvl = cell.Bridge_Height_Levels();
				graph.Set_Node(
					x, y, Layer::Max, NODE_RAIL | NODE_BRIDGE_DECK, mask,
					static_cast<std::int16_t>(ground_h + (deck_lvl > 0 ? deck_lvl : 4)), true, AUX_NONE);
				continue;
			}

			// 3. Stock TrainBridgeSet rail bridge deck row or RMG centerline row.
			if (cell.IsBridgeDeck && cell.Is_Overlay_Rail_Bridge()) {
				std::uint8_t const mask = cell.IsBridgeEastWest
					? static_cast<std::uint8_t>((1u << 2) | (1u << 6))
					: static_cast<std::uint8_t>((1u << 0) | (1u << 4));
				if (Stock_Bridge_Connects_On_Centerline(at)) {
					Cell const center = cell.Adjacent_Cell(cell.IsBridgeEastWest ? FACING_N : FACING_W).Fetch_CellID();
					if (graph.In_Bounds(center.X, center.Y)) {
						int const ch = Cell_In_Map_Array(center) ? static_cast<int>(Map[center].Height) : static_cast<int>(ground_h);
						int const deck_lvl = Cell_In_Map_Array(center) ? Map[center].Bridge_Height_Levels() : 4;
						graph.Set_Node(
							center.X, center.Y, Layer::Max, NODE_RAIL | NODE_BRIDGE_DECK, mask,
							static_cast<std::int16_t>(ch + (deck_lvl > 0 ? deck_lvl : 4)), true, AUX_NONE);
					}
				} else {
					int const deck_lvl = cell.Bridge_Height_Levels();
					graph.Set_Node(
						x, y, Layer::Max, NODE_RAIL | NODE_BRIDGE_DECK, mask,
						static_cast<std::int16_t>(ground_h + (deck_lvl > 0 ? deck_lvl : 4)), true, AUX_NONE);
				}
				continue;
			}

			// 4. MonorailSlopes, bridge bank anchors, and any other LAND_RAILROAD tiles.
			if (cell.Land_Type() == LAND_RAILROAD) {
				std::uint8_t mask = 0xFFu;
				std::uint8_t flags = NODE_RAIL;
				std::uint8_t aux = tunnel_seed_aux;
				bool const is_monorail_slope = IsometricTileTypeClass::MonorailSlopes != ISOTILE_INVALID
					&& cell.ITType >= IsometricTileTypeClass::MonorailSlopes
					&& cell.ITType < IsometricTileTypeClass::MonorailSlopes + 4;
				if (is_monorail_slope) {
					int const ramp = (int)cell.ITType - (int)IsometricTileTypeClass::MonorailSlopes;
					mask = Monorail_Slope_Allowed_Dirs(ramp);
					flags |= NODE_STRAIGHT;
					aux |= AUX_RAMP;
				} else if (cell.Is_Tile_Narrow_Bridge() || cell.Is_Tile_Train_Bridge()) {
					mask = static_cast<std::uint8_t>((1u << 0) | (1u << 2) | (1u << 4) | (1u << 6));
				} else {
					flags |= NODE_STRAIGHT;
					if (Is_Road_Adjacent(at)) {
						flags |= NODE_ROAD_ADJ;
					}
				}
				graph.Set_Node(x, y, Layer::Ground, flags, mask != 0u ? mask : 0xFFu, ground_h, true, aux);
			}
		}
	}

	// 5. Connect bank subtiles of TrainBridgeSet / NarrowHigh bridges that carry non-RAILROAD land
	// on intermediate bank cells between the approach track and the deck span.
	for (int y = 0; y < side; ++y) {
		for (int x = 0; x < side; ++x) {
			if ((graph.Flags[graph.Index(x, y, Layer::Max)] & NODE_BRIDGE_DECK) == 0u) continue;
			std::size_t const deck_idx = graph.Index(x, y, Layer::Max);
			std::uint8_t const mask = graph.AllowedDirs[deck_idx];
			std::int16_t const deck_wh = graph.WorldHeight[deck_idx];
			for (int h = 0; h < HEADING_COUNT; h += 2) {
				if ((mask & static_cast<std::uint8_t>(1u << h)) == 0u) continue;
				int const nx = x + DX[h];
				int const ny = y + DY[h];
				if (!graph.In_Bounds(nx, ny) || graph.Has_Any_Rail_At(nx, ny)) continue;
				// Check if stepping 1..3 cells along h hits an existing rail track over bridge bank tiles.
				int bridge_steps = 0;
				bool reached_rail = false;
				for (int s = 1; s <= 3; s++) {
					int const px = x + DX[h] * s;
					int const py = y + DY[h] * s;
					if (!graph.In_Bounds(px, py)) break;
					if (graph.Has_Any_Rail_At(px, py)) {
						reached_rail = true;
						break;
					}
					Cell const pc(px, py);
					if (Cell_In_Map_Array(pc) && (Map[pc].Is_Tile_Train_Bridge() || Map[pc].Is_Tile_Narrow_Bridge())) {
						bridge_steps = s;
					} else {
						break;
					}
				}
				if (reached_rail && bridge_steps > 0) {
					std::uint8_t const axis_mask = static_cast<std::uint8_t>((1u << h) | (1u << Opposite_Heading(h)));
					for (int s = 1; s <= bridge_steps; s++) {
						int const bx = x + DX[h] * s;
						int const by = y + DY[h] * s;
						graph.Set_Node(bx, by, Layer::Ground, NODE_RAIL, axis_mask, deck_wh, true, AUX_NONE);
					}
				}
			}
		}
	}

	// 6. Rail tunnels via TubeClass (jump cleanly from Enter to Exit as a single edge).
	for (int i = 0; i < Tubes.Count(); i++) {
		TubeClass const * tube = Tubes[i];
		if (tube == NULL) continue;
		Cell const enter = tube->Enter;
		Cell const exit = tube->Exit;
		if (enter == exit || !graph.In_Bounds(enter.X, enter.Y) || !graph.In_Bounds(exit.X, exit.Y)) {
			continue;
		}
		if (!Cell_In_Map_Array(enter) || !Cell_In_Map_Array(exit)) {
			continue;
		}

		TunnelSet::Tile const t_enter = IsometricTileTypeClass::Tunnel_At(Map[enter].ITType);
		TunnelSet::Tile const t_exit = IsometricTileTypeClass::Tunnel_At(Map[exit].ITType);
		// Reject any confirmed road tunnel immediately so nearby tracks never attach to road tubes.
		if (t_enter.Is == TunnelSet::Bed::ROAD || t_exit.Is == TunnelSet::Bed::ROAD) {
			continue;
		}
		bool const is_rail_tile = IsometricTileTypeClass::Tunnel_At(Map[enter].ITType).Is == TunnelSet::Bed::RAIL
			|| IsometricTileTypeClass::Tunnel_At(Map[exit].ITType).Is == TunnelSet::Bed::RAIL;
		if (!is_rail_tile) {
			continue;
		}

		int const enter_h = Wrap_Heading((int)tube->EnterDir);
		int const out_h = Opposite_Heading(enter_h);
		int approach_steps = 0;
		bool connects_rail = false;
		Layer approach_layer = Layer::Ground;
		std::int16_t approach_wh = static_cast<std::int16_t>(Map[enter].Height);
		for (int s = 1; s <= 3; s++) {
			int const px = enter.X + DX[out_h] * s;
			int const py = enter.Y + DY[out_h] * s;
			if (!graph.In_Bounds(px, py)) break;
			// Match approach rail on any height-compatible layer.
			for (int l = 0; l < RailNetwork::LAYER_COUNT; ++l) {
				Layer const cand_l = static_cast<Layer>(l);
				if (!graph.Is_Rail(px, py, cand_l)) continue;
				std::size_t const pidx = graph.Index(px, py, cand_l);
				if ((graph.AllowedDirs[pidx] & static_cast<std::uint8_t>(1u << enter_h)) == 0u) continue;
				if (ElevRail::Can_Train_Step_Height(static_cast<int>(graph.WorldHeight[pidx]), static_cast<int>(Map[enter].Height))) {
					connects_rail = true;
					approach_steps = s - 1;
					approach_layer = cand_l;
					approach_wh = graph.WorldHeight[pidx];
					break;
				}
			}
			if (connects_rail) break;
		}
		if (!connects_rail) {
			// Still keep confirmed rail tunnel mouths when directly on a rail node.
			if (!graph.Has_Any_Rail_At(enter.X, enter.Y)) {
				continue;
			}
		}

		int const enter_further = IsometricTileTypeClass::Further_Set(Map[enter].ITType);
		int const exit_further = IsometricTileTypeClass::Further_Set(Map[exit].ITType);
		std::uint8_t const enter_aux = static_cast<std::uint8_t>(
			AUX_TUNNEL_MOUTH | (Is_Monorail_Only_Tunnel_Further(enter_further) ? AUX_MONORAIL_SEED : AUX_NONE));
		std::uint8_t const exit_aux = static_cast<std::uint8_t>(
			AUX_TUNNEL_MOUTH | (Is_Monorail_Only_Tunnel_Further(exit_further) ? AUX_MONORAIL_SEED : AUX_NONE));

		// Mark tunnel mouth lane cells from approach track up to Enter along the mouth axis.
		std::uint8_t const mouth_mask = static_cast<std::uint8_t>((1u << enter_h) | (1u << out_h));
		std::int16_t const enter_wh = static_cast<std::int16_t>(Map[enter].Height);
		std::int16_t const exit_wh = static_cast<std::int16_t>(Map[exit].Height);

		graph.Set_Node(enter.X, enter.Y, Layer::Ground, NODE_RAIL, static_cast<std::uint8_t>(1u << out_h), enter_wh, true, enter_aux);
		for (int s = 1; s <= approach_steps; s++) {
			int const ax = enter.X + DX[out_h] * s;
			int const ay = enter.Y + DY[out_h] * s;
			graph.Set_Node(ax, ay, Layer::Ground, NODE_RAIL, mouth_mask, approach_wh, true, AUX_NONE);
		}
		// Mark exit cell (the opposing TubeClass entry will also link its own approach lane).
		if (!graph.Is_Rail(exit.X, exit.Y, Layer::Ground)) {
			graph.Set_Node(exit.X, exit.Y, Layer::Ground, NODE_RAIL, 0xFFu, exit_wh, true, exit_aux);
		} else {
			graph.AuxFlags[graph.Index(exit.X, exit.Y, Layer::Ground)] |= exit_aux;
		}
		(void)approach_layer;
		graph.Tunnels.push_back({ { enter.X, enter.Y, Layer::Ground }, { exit.X, exit.Y, Layer::Ground } });
	}
}


void GroundRail::Read_Map(void)
{
	_TwoRails = OVERLAY_NONE;
	_Monorail.clear();
	if (Scen == NULL || Scen->Theater != THEATER_TOKYO) {
		return;
	}
	_TwoRails = OverlayTypeClass::From_Name("JPRAIL");
	if (_TwoRails == OVERLAY_NONE) {
		return;
	}

	RailNetwork::Graph3D graph;
	Build_Map_Graph(graph);
	if (graph.Total_Nodes() == 0u) {
		return;
	}

	std::vector<std::vector<int>> adj;
	std::vector<RailNetwork::Gauge> gauges;
	RailNetwork::Build_And_Classify(graph, adj, gauges);

	for (int y = 0; y < graph.Height; ++y) {
		for (int x = 0; x < graph.Width; ++x) {
			std::size_t const idx = graph.Index(x, y, RailNetwork::Layer::Ground);
			if (gauges[idx] == RailNetwork::Gauge::Monorail) {
				_Monorail.insert(Key(Cell(x, y)));
			}
		}
	}
}


bool GroundRail::Look(CellClass const & cell, ShapeSet const * & shape, int & frame)
{
	if (_TwoRails == OVERLAY_NONE || cell.Overlay < OVERLAY_TRAIN_01 || cell.Overlay > OVERLAY_TRAIN_12 || Scen == NULL || Scen->Theater != THEATER_TOKYO
		|| _TwoRails >= OverlayTypes.Count() || _Monorail.count(Key(cell.CellID)) != 0) {
		return(false);
	}
	ShapeSet const * const rails = (ShapeSet const *)OverlayTypes[_TwoRails]->Get_Image_Data();
	if (rails == NULL || rails->Get_Count() <= FRAME_CROSSING_X) {
		return(false);
	}

	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	shape = rails;
	frame = int(cell.Overlay) - int(OVERLAY_TRAIN_01);
	if (cell.Overlay == OVERLAY_TRAIN_03 && Is_Multi_Track_Road_Crossing(x, y, 1, 0)) {
		frame = FRAME_CROSSING_Y;
	} else if (cell.Overlay == OVERLAY_TRAIN_04 && Is_Multi_Track_Road_Crossing(x, y, 0, 1)) {
		frame = FRAME_CROSSING_X;
	}
	return(true);
}
