/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "railtraffic.h"

#include "_map.h"
#include "_rules.h"
#include "ccini.h"
#include "cell.h"
#include "cheats.h"
#include "dbgprint.h"
#include "elevrail.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "isotype.h"
#include "map.h"
#include "mapgen.h"
#include "narrowhigh.h"
#include "overlay.h"
#include "overtype.h"
#include "random.h"
#include "rmgrails.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "terrain.h"
#include "tube.h"
#include "tunnelset.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <cstdlib>
#include <unordered_map>
#include <vector>


namespace {

using namespace RailTraffic;

static_assert(TICKS_PER_SEC == TICKS_PER_SECOND);

// Configuration layers: Rules -> Theater -> Map override.
bool _RulesBrakeForHeavy = false;
int _TheaterBrakeForHeavy = -1;		// -1 = unset, 0 = no, 1 = yes
int _MapBrakeForHeavy = -1;			// -1 = unset, 0 = no, 1 = yes

// Simulation state (serialized and CRC-checked).
DirectorState _State;
Random2Class _Rng;

// Presentation-only state (never affects simulation or CRC).
std::vector<Cell> _ActiveWarningCrossings;
void (*_EventSink)(EventKind, Coord const &) = nullptr;


void Emit_Event(EventKind kind, Coord const & where)
{
	if (_EventSink != nullptr) {
		_EventSink(kind, where);
	}
}


int Roll(int lo, int hi)
{
	if (hi <= lo) {
		return(lo);
	}
	return(_Rng(lo, hi));
}


bool Is_Eligible_Match(void)
{
	return(Rulesets::Is_Definitive()
		&& !Session.IsWDT
		&& Session.Type != GAME_NORMAL
		&& Session.Options.AmbientTrains
		&& !Debug_Map);
}


HouseClass * Neutral_House(void)
{
	HousesType const ht = HouseTypeClass::From_Name("Neutral");
	if (ht == HOUSE_NONE) {
		return(NULL);
	}
	return(House_From_HousesType(ht));
}


UnitTypeClass const * Unit_Type_For(CarKind kind, ConsistStyle style = ConsistStyle::Passenger)
{
	auto lookup = [](char const * name) -> UnitTypeClass const * {
		if (name[0] == 'T' && name[1] == 'K' && (Scen == nullptr || Scen->Theater != THEATER_TOKYO)) {
			return nullptr;
		}
		UnitType const ut = UnitTypeClass::From_Name(name);
		return((ut >= UNIT_FIRST && ut < UnitTypes.Count()) ? UnitTypes[ut] : NULL);
	};

	auto fallback_loco = [&]() {
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO) {
			if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(CarKind::Locomotive, style))) return jp;
			if (UnitTypeClass const * emu = lookup("JPEMU1")) return emu;
		}
		return lookup("LOCOMOTIVE");
	};
	auto fallback_coach = [&]() {
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO) {
			if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(CarKind::TrainCar, style))) return jp;
			if (UnitTypeClass const * coach = lookup("JPEMU2")) return coach;
		}
		UnitTypeClass const * coach = lookup("TRAINCAR");
		return(coach != NULL ? coach : lookup("CARGOCAR"));
	};
	auto fallback_cargo = [&]() {
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO) {
			if (UnitTypeClass const * jp = lookup(Tokyo_Train_Type_Name(CarKind::CargoCar, style))) return jp;
			if (UnitTypeClass const * frt = lookup("JPFRTL")) return frt;
		}
		UnitTypeClass const * cargo = lookup("CARGOCAR");
		return(cargo != NULL ? cargo : lookup("TRAINCAR"));
	};

	switch (kind) {
		case CarKind::Locomotive:      return fallback_loco();
		case CarKind::CargoCar:        return fallback_cargo();
		case CarKind::TrainCar:        return fallback_coach();
		case CarKind::ExpressLoco:     if (auto * u = lookup("TKSHNK")) return u; return fallback_loco();
		case CarKind::CommuterLoco:    if (auto * u = lookup("TKCOMM")) return u; return fallback_loco();
		case CarKind::CommuterCoach:   if (auto * u = lookup("TKPASS")) return u; return fallback_coach();
		case CarKind::DoubleDeckCoach: if (auto * u = lookup("TKDOUB")) return u; return fallback_coach();
		case CarKind::ContainerCar:    if (auto * u = lookup("TKCONT")) return u; return fallback_cargo();
		case CarKind::TankerCar:       if (auto * u = lookup("TKTANK")) return u; return fallback_cargo();
		case CarKind::EscortCar:       if (auto * u = lookup("TKARMD")) return u; return fallback_cargo();
		case CarKind::MaintCar:        if (auto * u = lookup("TKMAINT")) return u; return fallback_loco();
	}
	return fallback_coach();
}


bool Has_Urban_Rolling_Stock(void)
{
	return(Scen != nullptr && Scen->Theater == THEATER_TOKYO && UnitTypeClass::From_Name("TKSHNK") != UNIT_NONE && UnitTypeClass::From_Name("TKPASS") != UNIT_NONE);
}


bool Has_Urban_Rolling_Stock(void);
bool Cell_In_Map_Array(Cell const & c);

bool Corridor_Has_Elevated_Rail(CorridorDef const & def)
{
	for (Point const & pt : def.Nodes) {
		Cell const c(pt.X, pt.Y);
		if (Cell_In_Map_Array(c) && ElevRail::Is_Elevated_Rail(Map[c].Overlay)) {
			return(true);
		}
	}
	return(false);
}


ConsistPlan Choose_Consist_For_Corridor(CorridorDef const & def)
{
	if (Has_Urban_Rolling_Stock() && Corridor_Has_Elevated_Rail(def)) {
		return(Plan_Urban_Consist(Roll(0, 4), Roll(0, 3)));
	}
	return(Plan_Consist(Roll(0, 2), Roll(0, 5)));
}


int Count_Active_Players(void)
{
	int count = 0;
	for (int i = 0; i < Houses.Count(); i++) {
		HouseClass const * h = Houses[i];
		if (h != NULL && h->Class != NULL && !h->Class->IsMultiplayPassive && !h->IsObserver) {
			count++;
		}
	}
	return(std::max(1, count));
}


UnitClass * Find_Unit_By_ID(int id)
{
	if (id < 0) {
		return(NULL);
	}
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * u = Units[i];
		if (u != NULL && u->IsActive && !u->IsInLimbo && u->Fetch_ID() == id) {
			return(u);
		}
	}
	return(NULL);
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


bool Is_Road_Adjacent(Cell const & cell)
{
	if (Cell_In_Map_Array(cell) && Is_Road_Cell(Map[cell])) {
		return(true);
	}
	constexpr int CARD[4] = { 0, 2, 4, 6 };
	for (int d : CARD) {
		Cell const nb(cell.X + DX[d], cell.Y + DY[d]);
		if (Cell_In_Map_Array(nb) && Is_Road_Cell(Map[nb])) {
			return(true);
		}
	}
	return(false);
}


bool Is_Stock_Rail_Bridge_Centerline(CellClass const & cell)
{
	if (!cell.IsUnderBridge || !cell.IsBridgeTraversable || cell.IsBridgeDeck) {
		return(false);
	}
	CellClass const * deck = cell.Get_Bridge_Deck_CellClass();
	if (deck == NULL || !deck->Is_Overlay_Rail_Bridge()) {
		return(false);
	}
	FacingType const across = cell.IsBridgeEastWest ? FACING_N : FACING_W;
	return(deck->Adjacent_Cell(across).Fetch_CellID() == cell.Fetch_CellID());
}


bool Is_Rail_Bridge_Cell_Intact(Cell const & c)
{
	if (!Cell_In_Map_Array(c)) {
		return(false);
	}
	CellClass const & cell = Map[c];
	if (!cell.IsUnderBridge || !cell.IsBridgeTraversable) {
		return(false);
	}
	if (cell.Is_Overlay_Rail_Bridge() || NarrowHigh::Is_Rail_Deck(cell) || ElevRail::Is_Elevated_Rail(cell.Overlay)) {
		return(true);
	}
	CellClass const * deck = cell.Get_Bridge_Deck_CellClass();
	return(deck != NULL && deck->Is_Overlay_Rail_Bridge());
}


bool Is_Cell_On_Bridge(Cell const & c)
{
	if (!Cell_In_Map_Array(c)) {
		return(false);
	}
	CellClass const & cell = Map[c];
	if (ElevRail::Is_Elevated_Ramp(cell.Overlay)) {
		return(ElevRail::Ramp_Step(cell.OverlayData) > 0);
	}
	return(cell.IsUnderBridge);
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


TrackGraph Build_Track_Graph(void)
{
	TrackGraph graph;
	int const side = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	if (side <= 0) {
		return(graph);
	}
	graph.Resize(side, side);

	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const at(x, y);
			if (!Cell_In_Map_Array(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			std::uint8_t base_flags = Map.In_Local_Radar(at) ? CELL_PLAYABLE : 0u;
			if (base_flags != 0u) {
				graph.Flags[graph.Index(x, y)] |= base_flags;
			}

			// 1. Standard TRACKS01..12 overlays with exact edge heading masks.
			if (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12) {
				int const piece = (int)cell.Overlay - (int)OVERLAY_TRAIN_01 + 1;
				int ea = 0, eb = 0;
				std::uint8_t mask = 0xFFu;
				if (RMGRails::Piece_Edges(piece, ea, eb)) {
					mask = static_cast<std::uint8_t>((1u << ea) | (1u << eb));
				}
				std::uint8_t flags = CELL_RAIL;
				if (piece == 3 || piece == 4 || piece == 1 || piece == 2) {
					flags |= CELL_STRAIGHT;
				}
				if (Is_Road_Adjacent(at)) {
					flags |= CELL_ROAD_ADJ;
				}
				graph.Set_Cell(x, y, flags, mask);
				continue;
			}

			// 1b. Elevated monorail decks (ERAILH/ERAILM) and cardinal/diagonal transition ramps (ERAILR).
			if (ElevRail::Is_Elevated_Rail(cell.Overlay)) {
				std::uint8_t const mask = ElevRail::Track_Allowed_Dirs(cell.Overlay, cell.OverlayData);
				if (mask != 0u) {
					bool const is_deck = ElevRail::Is_Elevated_Deck(cell.Overlay)
						|| (ElevRail::Is_Elevated_Ramp(cell.Overlay) && ElevRail::Ramp_Step(cell.OverlayData) > 0);
					std::uint8_t flags = CELL_RAIL | (is_deck ? CELL_BRIDGE_DECK : 0u);
					if (ElevRail::Is_Straight_Deck_Data(cell.OverlayData) || ElevRail::Is_Elevated_Ramp(cell.Overlay)) {
						flags |= CELL_STRAIGHT;
					}
					graph.Set_Cell(x, y, flags, mask);
				}
				continue;
			}

			// 2. NarrowHigh elevated rail bridge deck row.
			if (cell.IsBridgeDeck && NarrowHigh::Is_Rail_Deck(cell)) {
				std::uint8_t const mask = cell.IsBridgeEastWest
					? static_cast<std::uint8_t>((1u << 2) | (1u << 6))
					: static_cast<std::uint8_t>((1u << 0) | (1u << 4));
				graph.Set_Cell(x, y, CELL_RAIL | CELL_BRIDGE_DECK, mask);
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
						graph.Set_Cell(center.X, center.Y, CELL_RAIL | CELL_BRIDGE_DECK, mask);
					}
				} else {
					graph.Set_Cell(x, y, CELL_RAIL | CELL_BRIDGE_DECK, mask);
				}
				continue;
			}

			// 4. MonorailSlopes, bridge bank anchors, and any other LAND_RAILROAD tiles.
			if (cell.Land_Type() == LAND_RAILROAD) {
				std::uint8_t mask = 0xFFu;
				std::uint8_t flags = CELL_RAIL;
				bool const is_monorail = IsometricTileTypeClass::MonorailSlopes != ISOTILE_INVALID
					&& cell.ITType >= IsometricTileTypeClass::MonorailSlopes
					&& cell.ITType < IsometricTileTypeClass::MonorailSlopes + 4;
				if (is_monorail) {
					int const ramp = (int)cell.ITType - (int)IsometricTileTypeClass::MonorailSlopes;
					// MonorailSlopes 0/2 are NS, 1/3 are EW (or allow cardinal).
					mask = static_cast<std::uint8_t>((1u << 0) | (1u << 2) | (1u << 4) | (1u << 6));
					(void)ramp;
				} else if (cell.Is_Tile_Narrow_Bridge() || cell.Is_Tile_Train_Bridge()) {
					mask = static_cast<std::uint8_t>((1u << 0) | (1u << 2) | (1u << 4) | (1u << 6));
				} else {
					flags |= CELL_STRAIGHT;
					if (Is_Road_Adjacent(at)) {
						flags |= CELL_ROAD_ADJ;
					}
				}
				graph.Set_Cell(x, y, flags, mask);
			}
		}
	}

	// 5. Connect bank subtiles of TrainBridgeSet / NarrowHigh bridges that carry non-RAILROAD land
	// on intermediate bank cells between the approach track and the deck span.
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			if ((graph.Flags[graph.Index(x, y)] & CELL_BRIDGE_DECK) == 0u) continue;
			std::uint8_t const mask = graph.AllowedDirs[graph.Index(x, y)];
			for (int h = 0; h < HEADING_COUNT; h += 2) {
				if ((mask & static_cast<std::uint8_t>(1u << h)) == 0u) continue;
				int const nx = x + DX[h];
				int const ny = y + DY[h];
				if (!graph.In_Bounds(nx, ny) || graph.Is_Rail(nx, ny)) continue;
				// Check if stepping 1..3 cells along h hits an existing rail track over bridge bank tiles.
				int bridge_steps = 0;
				bool reached_rail = false;
				for (int s = 1; s <= 3; s++) {
					int const px = x + DX[h] * s;
					int const py = y + DY[h] * s;
					if (!graph.In_Bounds(px, py)) break;
					if (graph.Is_Rail(px, py)) {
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
						graph.Set_Cell(x + DX[h] * s, y + DY[h] * s, CELL_RAIL, axis_mask);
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
		bool const is_rail_tile = IsometricTileTypeClass::Tunnel_At(Map[enter].ITType).Is == TunnelSet::Bed::RAIL
			|| IsometricTileTypeClass::Tunnel_At(Map[exit].ITType).Is == TunnelSet::Bed::RAIL;

		int const enter_h = Wrap_Heading((int)tube->EnterDir);
		int const out_h = Opposite_Heading(enter_h);
		int approach_steps = 0;
		bool connects_rail = false;
		for (int s = 1; s <= 3; s++) {
			int const px = enter.X + DX[out_h] * s;
			int const py = enter.Y + DY[out_h] * s;
			if (!graph.In_Bounds(px, py)) break;
			if (graph.Is_Rail(px, py)) {
				connects_rail = true;
				approach_steps = s - 1;
				break;
			}
		}
		if (!is_rail_tile && !connects_rail) {
			continue;
		}

		// Mark tunnel mouth lane cells from approach track up to Enter along the mouth axis.
		std::uint8_t const mouth_mask = static_cast<std::uint8_t>((1u << enter_h) | (1u << out_h));
		graph.Set_Cell(enter.X, enter.Y, CELL_RAIL, static_cast<std::uint8_t>(1u << out_h));
		for (int s = 1; s <= approach_steps; s++) {
			graph.Set_Cell(enter.X + DX[out_h] * s, enter.Y + DY[out_h] * s, CELL_RAIL, mouth_mask);
		}
		// Mark exit cell (the opposing TubeClass entry will also link its own approach lane).
		if (!graph.Is_Rail(exit.X, exit.Y)) {
			graph.Set_Cell(exit.X, exit.Y, CELL_RAIL, 0xFFu);
		}
		graph.Tunnels.push_back({ { enter.X, enter.Y }, { exit.X, exit.Y } });
	}

	return(graph);
}


int Find_Nearest_Corridor_Node(CorridorDef const & def, Cell const & cell, int hint_idx)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0) return(0);
	Point const p{ cell.X, cell.Y };

	// Fast local window search around hint_idx first.
	if (hint_idx >= 0 && hint_idx < n) {
		int best_idx = hint_idx;
		int best_dist = Chebyshev(p, def.Nodes[static_cast<std::size_t>(hint_idx)]);
		if (best_dist == 0) return(hint_idx);
		int const window = 10;
		for (int d = -window; d <= window; d++) {
			int idx = hint_idx + d;
			if (def.Kind == CorridorKind::ClosedLoop) {
				idx = ((idx % n) + n) % n;
			} else if (idx < 0 || idx >= n) {
				continue;
			}
			int const dist = Chebyshev(p, def.Nodes[static_cast<std::size_t>(idx)]);
			if (dist < best_dist) {
				best_dist = dist;
				best_idx = idx;
				if (best_dist == 0) return(best_idx);
			}
		}
		if (best_dist <= 2) {
			return(best_idx);
		}
	}

	// Full corridor scan (handles tunnel jumps cleanly).
	int best_idx = 0;
	int best_dist = Chebyshev(p, def.Nodes[0]);
	for (int i = 1; i < n; i++) {
		int const dist = Chebyshev(p, def.Nodes[static_cast<std::size_t>(i)]);
		if (dist < best_dist) {
			best_dist = dist;
			best_idx = i;
			if (best_dist == 0) break;
		}
	}
	return(best_idx);
}


bool Is_Own_Train_Car(UnitClass const * loco, ObjectClass const * obj)
{
	if (loco == NULL || obj == NULL || obj->RTTI != RTTI_UNIT) {
		return(false);
	}
	if (obj == loco) {
		return(true);
	}
	UnitClass const * car = loco->FollowingMe;
	for (int hops = 0; car != NULL && hops < 32; hops++) {
		if (car == obj) return(true);
		if (car == car->FollowingMe) break;
		car = car->FollowingMe;
	}
	// Also check tracked train CarIDs in case a car is mid-coupling.
	int const oid = static_cast<UnitClass const *>(obj)->Fetch_ID();
	int const lid = loco->Fetch_ID();
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase == TrainPhase::Inactive) continue;
		if (t.LocoID == lid) {
			return(std::find(t.CarIDs.begin(), t.CarIDs.end(), oid) != t.CarIDs.end());
		}
	}
	return(false);
}


bool Has_Heavy_Blocker_At(UnitClass const * loco, Cell const & cell, bool on_bridge)
{
	if (!Cell_In_Map_Array(cell)) {
		return(false);
	}
	ObjectClass * occ = Map[cell].Cell_Occupier(on_bridge);
	while (occ != NULL) {
		ObstacleProbe probe;
		probe.HasOccupier = true;
		probe.IsOwnCar = Is_Own_Train_Car(loco, occ);
		probe.IsCrushable = occ->Class_Of() != NULL && occ->Class_Of()->IsCrushable;
		probe.IsGroundCover = Is_Ground_Cover(occ);
		probe.IsSpared = Cheats::Spares(occ);
		probe.DistanceCells = 0;
		if (Evaluate_Collision(CollisionPolicy::BrakeForHeavy, probe) == CollisionAction::BrakeYield) {
			return(true);
		}
		occ = occ->Next;
	}
	return(false);
}


UnitClass * Spawn_Car_On_Cell(CarKind kind, Cell const & cell, int heading, bool on_bridge, ConsistStyle style = ConsistStyle::Passenger)
{
	HouseClass * house = Neutral_House();
	UnitTypeClass const * utype = Unit_Type_For(kind, style);
	if (house == NULL || utype == NULL || !Cell_In_Map_Array(cell)) {
		return(NULL);
	}
	UnitClass * unit = new UnitClass(utype, house);
	if (unit == NULL) {
		return(NULL);
	}
	Coord coord(cell, 0);
	coord.Z = Map.Get_Height_GL(coord) + (on_bridge ? Map[cell].Bridge_Height_Leptons(coord) : 0);
	unit->IsOnBridge = on_bridge;
	ScenarioInit++;
	bool const placed = unit->Unlimbo(coord, static_cast<Dir256>(Heading_To_Dir256(heading)));
	ScenarioInit--;
	if (!placed) {
		delete unit;
		return(NULL);
	}
	return(unit);
}


void Halt_Train_Consist(ActiveTrainState const & train, UnitClass * loco)
{
	if (loco != NULL && loco->IsActive && !loco->IsInLimbo) {
		loco->Assign_Mission(MISSION_GUARD);
		loco->Assign_Destination(NULL);
		if (loco->Locomotion != NULL) {
			loco->Locomotion->Stop_Moving();
		}
	}
	for (int cid : train.CarIDs) {
		if (cid == train.LocoID) continue;
		UnitClass * car = Find_Unit_By_ID(cid);
		if (car != NULL && car->IsActive && !car->IsInLimbo) {
			car->Assign_Mission(MISSION_GUARD);
			car->Assign_Destination(NULL);
			if (car->Locomotion != NULL) {
				car->Locomotion->Stop_Moving();
			}
		}
	}
}


void Issue_Move_To_Node(UnitClass * unit, CorridorDef const & def, int node_idx)
{
	if (unit == NULL || !unit->IsActive || unit->IsInLimbo || def.Nodes.empty()) {
		return;
	}
	int const clamped = std::clamp(node_idx, 0, static_cast<int>(def.Nodes.size()) - 1);
	Point const pt = def.Nodes[static_cast<std::size_t>(clamped)];
	Cell const dest(pt.X, pt.Y);
	if (!Cell_In_Map_Array(dest)) {
		return;
	}
	unit->Assign_Mission(MISSION_MOVE);
	unit->Assign_Destination(&Map[dest]);
}


bool Has_Active_Train_On_Corridor(int cor_idx)
{
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase != TrainPhase::Inactive && t.CorridorIdx == cor_idx) {
			return(true);
		}
	}
	return(false);
}


bool Dispatch_Mainline_Train(int cor_idx, ConsistPlan const & plan, bool forward)
{
	if (cor_idx < 0 || cor_idx >= static_cast<int>(_State.Corridors.size())) {
		return(false);
	}
	CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(cor_idx)];
	if (cr.Suspended || cr.Def.Kind != CorridorKind::Mainline || cr.Def.Nodes.size() < 2u || plan.Cars.empty()) {
		return(false);
	}
	if (Has_Active_Train_On_Corridor(cor_idx)) {
		return(false);
	}

	int const n = static_cast<int>(cr.Def.Nodes.size());
	int const start_idx = forward ? 0 : (n - 1);
	int const next_idx = forward ? 1 : (n - 2);
	Point const portal_pt = cr.Def.Nodes[static_cast<std::size_t>(start_idx)];
	Point const next_pt = cr.Def.Nodes[static_cast<std::size_t>(next_idx)];
	Cell const portal_cell(portal_pt.X, portal_pt.Y);

	if (!Cell_In_Map_Array(portal_cell) || Map[portal_cell].Cell_Solid_Occupier() != NULL) {
		return(false);
	}

	int const heading = Heading_Between(portal_pt, next_pt);
	UnitClass * loco = Spawn_Car_On_Cell(plan.Cars[0], portal_cell, heading, Is_Cell_On_Bridge(portal_cell), plan.Style);
	if (loco == NULL) {
		return(false);
	}

	// Target an interior playable waypoint so FootClass::Should_Delete_Off_Map() returns false.
	int const first_target = Next_Mainline_Waypoint(start_idx, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, forward);
	Issue_Move_To_Node(loco, cr.Def, first_target);

	ActiveTrainState train;
	train.Phase = (plan.Cars.size() > 1u) ? TrainPhase::Feeding : TrainPhase::Cruising;
	train.CorridorIdx = cor_idx;
	train.Forward = forward;
	train.LocoID = loco->Fetch_ID();
	train.CarIDs.push_back(loco->Fetch_ID());
	train.PlannedCars = plan.Cars;
	train.NextFeedIdx = 1;
	train.LocoNodeIdx = start_idx;
	train.TargetNodeIdx = first_target;
	train.LastLocoCell = portal_pt;

	_State.Trains.push_back(std::move(train));
	return(true);
}


int Pick_Loop_Start_Node(CorridorDef const & def)
{
	int const n = static_cast<int>(def.Nodes.size());
	if (n <= 0) return(0);

	std::vector<Point> starts;
	for (int s = 0; s < MAX_START_POSITIONS; s++) {
		Cell const wp = Scen->Get_Waypoint_Cell(static_cast<WAYPOINT>(s));
		if (wp != CELL_NONE && wp != Cell(0, 0)) {
			starts.push_back({ wp.X, wp.Y });
		}
	}
	if (starts.empty()) {
		return(0);
	}

	int best_idx = 0;
	int best_min_dist = -1;
	for (int i = 0; i < n; i++) {
		int min_d = std::numeric_limits<int>::max();
		for (Point const & sp : starts) {
			min_d = std::min(min_d, Chebyshev(def.Nodes[static_cast<std::size_t>(i)], sp));
		}
		if (min_d > best_min_dist) {
			best_min_dist = min_d;
			best_idx = i;
		}
	}
	return(best_idx);
}


bool Spawn_Loop_Train(int cor_idx, ConsistPlan const & plan, int head_idx, bool forward)
{
	if (cor_idx < 0 || cor_idx >= static_cast<int>(_State.Corridors.size())) {
		return(false);
	}
	CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(cor_idx)];
	int const n = static_cast<int>(cr.Def.Nodes.size());
	if (cr.Suspended || cr.Def.Kind != CorridorKind::ClosedLoop || n < MIN_LOOP_LEN || plan.Cars.empty()) {
		return(false);
	}

	int const step = forward ? 1 : -1;
	int const k = static_cast<int>(plan.Cars.size());

	// Verify consecutive track cells behind head_idx are clear and not across a tunnel jump.
	for (int i = 0; i < k; i++) {
		int const idx = ((head_idx - i * step) % n + n) % n;
		Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
		Cell const c(pt.X, pt.Y);
		if (!Cell_In_Map_Array(c) || Map[c].Cell_Solid_Occupier() != NULL) {
			return(false);
		}
		if (i > 0) {
			int const prev_idx = ((head_idx - (i - 1) * step) % n + n) % n;
			if (Chebyshev(pt, cr.Def.Nodes[static_cast<std::size_t>(prev_idx)]) > 1) {
				return(false);
			}
		}
	}

	std::vector<UnitClass *> spawned;
	spawned.reserve(plan.Cars.size());
	for (int i = 0; i < k; i++) {
		int const idx = ((head_idx - i * step) % n + n) % n;
		int const ahead_idx = ((idx + step) % n + n) % n;
		Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
		Point const ahead_pt = cr.Def.Nodes[static_cast<std::size_t>(ahead_idx)];
		Cell const c(pt.X, pt.Y);
		int const heading = Heading_Between(pt, ahead_pt);
		UnitClass * u = Spawn_Car_On_Cell(plan.Cars[static_cast<std::size_t>(i)], c, heading, Is_Cell_On_Bridge(c), plan.Style);
		if (u == NULL) {
			for (UnitClass * s : spawned) {
				s->Mark(MARK_UP);
				s->Delete_Me();
			}
			return(false);
		}
		if (!spawned.empty()) {
			spawned.back()->FollowingMe = u;
			u->IsFollowing = true;
		}
		spawned.push_back(u);
	}

	int const wp_slot = Advance_Loop_Waypoint(0, head_idx, cr.Def.LoopWaypoints, n, forward);
	int const wp_node = cr.Def.LoopWaypoints[static_cast<std::size_t>(wp_slot)];
	int const target_node = Next_Loop_Waypoint_Target(head_idx, wp_node, n, forward);
	Issue_Move_To_Node(spawned[0], cr.Def, target_node);

	ActiveTrainState train;
	train.Phase = TrainPhase::Cruising;
	train.CorridorIdx = cor_idx;
	train.Forward = forward;
	train.LocoID = spawned[0]->Fetch_ID();
	for (UnitClass * s : spawned) {
		train.CarIDs.push_back(s->Fetch_ID());
	}
	train.PlannedCars = plan.Cars;
	train.NextFeedIdx = k;
	train.LocoNodeIdx = head_idx;
	train.TargetNodeIdx = target_node;
	train.LoopWaypointSlot = wp_slot;
	train.LastLocoCell = cr.Def.Nodes[static_cast<std::size_t>(head_idx)];

	_State.Trains.push_back(std::move(train));
	return(true);
}


void Schedule_Next_Mainline_Dispatch(CorridorRuntime & cr)
{
	cr.NextForward = !cr.NextForward;
	cr.NextDispatchTick = _State.TickCount + Roll(DISPATCH_INTERVAL_MIN_TICKS, DISPATCH_INTERVAL_MAX_TICKS);
}


void Move_Cars_To_Orphan_Group(int cor_idx, std::vector<int> const & car_ids)
{
	if (car_ids.empty()) {
		return;
	}
	OrphanGroup og;
	og.CorridorIdx = cor_idx;
	og.RemainingTicks = STRANDED_GRACE_TICKS;
	og.CarIDs = car_ids;
	_State.Orphans.push_back(std::move(og));
}


void Tick_Bridge_Health(void)
{
	for (int ci = 0; ci < static_cast<int>(_State.Corridors.size()); ci++) {
		CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(ci)];
		if (cr.Def.BridgeIndices.empty()) {
			continue;
		}
		std::vector<bool> intact(cr.Def.BridgeIndices.size(), true);
		for (std::size_t bi = 0; bi < cr.Def.BridgeIndices.size(); bi++) {
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(cr.Def.BridgeIndices[bi])];
			intact[bi] = Is_Rail_Bridge_Cell_Intact(Cell(pt.X, pt.Y));
		}

		bool const all_ok = All_Bridges_Intact(intact);
		if (!all_ok) {
			if (!cr.Suspended) {
				cr.Suspended = true;
				DebugString("[RAILTRAFFIC] corridor %d suspended due to damaged bridge (tick %d)\n", ci, _State.TickCount);
			}
			for (ActiveTrainState & t : _State.Trains) {
				if (t.Phase != TrainPhase::Cruising && t.Phase != TrainPhase::Feeding) continue;
				if (t.CorridorIdx != ci) continue;
				UnitClass * loco = Find_Unit_By_ID(t.LocoID);
				if (loco == NULL) continue;
				int const dist = Find_Broken_Bridge_Ahead(
					cr.Def.BridgeIndices, intact, t.LocoNodeIdx,
					static_cast<int>(cr.Def.Nodes.size()),
					cr.Def.Kind == CorridorKind::ClosedLoop, t.Forward);
				if (dist >= 0 && dist <= BRIDGE_HALT_LOOKAHEAD_CELLS && !t.HaltedForBridge) {
					t.HaltedForBridge = true;
					Halt_Train_Consist(t, loco);
					Emit_Event(EventKind::Brake, loco->Center_Coord());
				} else if (t.HaltedForBridge && loco->NavCom != NULL) {
					Halt_Train_Consist(t, loco);
				}
			}
		} else if (cr.Suspended) {
			cr.Suspended = false;
			DebugString("[RAILTRAFFIC] corridor %d bridge repaired, resuming traffic (tick %d)\n", ci, _State.TickCount);
			for (ActiveTrainState & t : _State.Trains) {
				if (t.CorridorIdx == ci && t.HaltedForBridge) {
					t.HaltedForBridge = false;
					UnitClass * loco = Find_Unit_By_ID(t.LocoID);
					if (loco != NULL) {
						Issue_Move_To_Node(loco, cr.Def, t.TargetNodeIdx);
					}
				}
			}
		}
	}
}


void Tick_Dispatches(void)
{
	int const count = static_cast<int>(_State.Corridors.size());
	for (int ci = 0; ci < count; ci++) {
		CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(ci)];

		// Closed loops initialize once shortly after match start.
		if (cr.Def.Kind == CorridorKind::ClosedLoop) {
			if (cr.LoopInitialized || cr.Suspended || _State.TickCount < cr.NextDispatchTick) {
				continue;
			}
			// Slave loop corridors are launched together with their SyncMaster.
			if (cr.Def.SyncGroup >= 0 && cr.Def.SyncMaster != ci) {
				continue;
			}
			int const n = static_cast<int>(cr.Def.Nodes.size());
			int const num_trains = Loop_Train_Count(n);
			int const base_start = Pick_Loop_Start_Node(cr.Def);
			for (int k = 0; k < num_trains; k++) {
				ConsistPlan const plan = Choose_Consist_For_Corridor(cr.Def);
				int const head = (base_start + (k * n) / num_trains) % n;
				Spawn_Loop_Train(ci, plan, head, true);
				if (cr.Def.SyncGroup >= 0) {
					for (int sj = 0; sj < count; sj++) {
						if (sj == ci) continue;
						CorridorRuntime & slave = _State.Corridors[static_cast<std::size_t>(sj)];
						if (slave.Def.SyncGroup == cr.Def.SyncGroup && !slave.Suspended) {
							int const sn = static_cast<int>(slave.Def.Nodes.size());
							int const shead = (Pick_Loop_Start_Node(slave.Def) + (k * sn) / num_trains) % sn;
							Spawn_Loop_Train(sj, plan, shead, !slave.Def.SyncReverse);
							slave.LoopInitialized = true;
						}
					}
				}
			}
			cr.LoopInitialized = true;
			continue;
		}

		// Mainline dispatch: master triggers symmetric partners simultaneously.
		if (cr.Def.SyncGroup >= 0 && cr.Def.SyncMaster != ci) {
			continue;
		}
		if (cr.Suspended || _State.TickCount < cr.NextDispatchTick || Has_Active_Train_On_Corridor(ci)) {
			continue;
		}

		ConsistPlan const plan = Choose_Consist_For_Corridor(cr.Def);
		bool const forward = cr.NextForward;
		bool const launched = Dispatch_Mainline_Train(ci, plan, forward);
		if (launched) {
			Schedule_Next_Mainline_Dispatch(cr);
			if (cr.Def.SyncGroup >= 0) {
				for (int sj = 0; sj < count; sj++) {
					if (sj == ci) continue;
					CorridorRuntime & slave = _State.Corridors[static_cast<std::size_t>(sj)];
					if (slave.Def.SyncGroup == cr.Def.SyncGroup && !slave.Suspended && !Has_Active_Train_On_Corridor(sj)) {
						bool const s_fwd = slave.Def.SyncReverse ? !forward : forward;
						Dispatch_Mainline_Train(sj, plan, s_fwd);
						slave.NextForward = !s_fwd;
						slave.NextDispatchTick = cr.NextDispatchTick;
					}
				}
			}
		} else {
			// Portal temporarily blocked: retry in 5 seconds.
			cr.NextDispatchTick = _State.TickCount + 5 * TICKS_PER_SEC;
		}
	}
}


void Tick_Train_Feed(ActiveTrainState & train, CorridorRuntime const & cr)
{
	if (train.Phase != TrainPhase::Feeding) {
		return;
	}
	int const total = static_cast<int>(train.PlannedCars.size());
	if (train.NextFeedIdx >= total) {
		train.Phase = TrainPhase::Cruising;
		return;
	}
	if (train.CarIDs.empty()) {
		train.Phase = TrainPhase::Inactive;
		return;
	}

	UnitClass * prev_car = Find_Unit_By_ID(train.CarIDs.back());
	if (prev_car == NULL) {
		train.Phase = TrainPhase::Cruising;
		return;
	}

	int const n = static_cast<int>(cr.Def.Nodes.size());
	int const start_idx = train.Forward ? 0 : (n - 1);
	int const next_idx = train.Forward ? 1 : (n - 2);
	Point const portal_pt = cr.Def.Nodes[static_cast<std::size_t>(start_idx)];
	Point const next_pt = cr.Def.Nodes[static_cast<std::size_t>(next_idx)];
	Cell const portal_cell(portal_pt.X, portal_pt.Y);
	if (!Cell_In_Map_Array(portal_cell)) {
		train.Phase = TrainPhase::Cruising;
		return;
	}

	Point const prev_pt{ prev_car->PositionCell.X, prev_car->PositionCell.Y };
	bool const occupied = Map[portal_cell].Cell_Solid_Occupier() != NULL;
	if (!Can_Feed_Next_Car(portal_pt, prev_pt, occupied, train.NextFeedIdx, total)) {
		return;
	}

	// Wait until prev_car has cleared ~1 cell of physical distance from the portal so cars couple cleanly 1 cell apart.
	bool const diagonal_portal = (portal_pt.X != next_pt.X) && (portal_pt.Y != next_pt.Y);
	int const min_gap_leptons = diagonal_portal ? 328 : 228;
	if (Distance(prev_car->Center_Coord(), Map[portal_cell].Cell_Coord()) < min_gap_leptons) {
		return;
	}

	int const heading = Heading_Between(portal_pt, next_pt);
	CarKind const kind = train.PlannedCars[static_cast<std::size_t>(train.NextFeedIdx)];
	UnitClass * car = Spawn_Car_On_Cell(kind, portal_cell, heading, Is_Cell_On_Bridge(portal_cell), Infer_Consist_Style(train.PlannedCars));
	if (car == NULL) {
		return;
	}

	prev_car->FollowingMe = car;
	car->IsFollowing = true;
	train.CarIDs.push_back(car->Fetch_ID());
	train.NextFeedIdx++;

	// Route newly coupled car directly to its offset slot at the consist's active corridor waypoint
	// (matching FootClass::Train_Route_Cars spacing) clamped to [EntryInnerIdx, ExitInnerIdx].
	UnitClass * loco = Find_Unit_By_ID(train.LocoID);
	int const car_slot = static_cast<int>(train.CarIDs.size()) - 1;
	int const car_target = Clamp_Feed_Target_Node(
		train.TargetNodeIdx, car_slot, train.Forward,
		cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, n);
	Issue_Move_To_Node(car, cr.Def, car_target);
	car->Set_Speed(loco != NULL ? loco->Speed : prev_car->Speed);

	if (train.NextFeedIdx >= total) {
		train.Phase = TrainPhase::Cruising;
	}
}


bool Is_Loco_On_Curve_Track(UnitClass const * loco)
{
	if (loco == NULL || loco->Locomotion == NULL) {
		return(false);
	}
	int const trk = loco->Locomotion->Get_Track_Number();
	return(trk >= 0 && trk < 64 && (trk / 8) != (trk % 8));
}


void Tick_Train_Exiting(ActiveTrainState & train, CorridorRuntime const & cr)
{
	int const n = static_cast<int>(cr.Def.Nodes.size());
	if (n <= 0) {
		train.CarIDs.clear();
		train.LocoID = -1;
		train.Phase = TrainPhase::Inactive;
		return;
	}

	int const exit_outer_idx = train.Forward ? (n - 1) : 0;
	Point const exit_pt = cr.Def.Nodes[static_cast<std::size_t>(exit_outer_idx)];
	Cell const exit_cell(exit_pt.X, exit_pt.Y);

	// Delete cars cleanly once they reach exit_outer_idx (or lose NavCom past LocalRect),
	// snapshotting IDs first so On_Unit_Removed re-entrancy never mutates the iterated vector.
	std::vector<int> const snapshot = train.CarIDs;
	for (int id : snapshot) {
		UnitClass * car = Find_Unit_By_ID(id);
		if (car == NULL) {
			continue;
		}
		Point const car_pt{ car->PositionCell.X, car->PositionCell.Y };
		bool const has_nav = (car->NavCom != NULL);
		bool const in_local = Map.In_Local_Radar(car->PositionCell);
		bool const in_radar = Map.In_Radar(car->PositionCell);
		if (Should_Delete_Exiting_Car(car_pt, exit_pt, has_nav, in_local, in_radar)) {
			car->Mark(MARK_UP);
			car->Delete_Me();
		}
	}

	// Rebuild surviving car list front to back and promote the next remaining car to lead cleanly.
	std::vector<int> alive;
	alive.reserve(snapshot.size());
	for (int id : snapshot) {
		if (Find_Unit_By_ID(id) != NULL) {
			alive.push_back(id);
		}
	}
	train.CarIDs = std::move(alive);
	if (train.CarIDs.empty()) {
		train.LocoID = -1;
		train.Phase = TrainPhase::Inactive;
		return;
	}

	// Ensure the leading surviving car and every trailing car drive all the way to exit_outer_idx.
	UnitClass * leader = Find_Unit_By_ID(train.CarIDs.front());
	if (leader != NULL) {
		train.LocoID = leader->Fetch_ID();
		if (leader->IsFollowing) {
			leader->IsFollowing = false;
		}
		if (leader->NavCom == NULL || leader->NavCom->Destination_Coord().As_Cell() != exit_cell) {
			Issue_Move_To_Node(leader, cr.Def, exit_outer_idx);
		}
		if (leader->Class != NULL && leader->Class->IsPassive && leader->Speed < 0.8) {
			leader->Set_Speed(1.0);
		}
		UnitClass * prev = leader;
		for (std::size_t i = 1; i < train.CarIDs.size(); i++) {
			UnitClass * car = Find_Unit_By_ID(train.CarIDs[i]);
			if (car == NULL) {
				continue;
			}
			prev->FollowingMe = car;
			car->IsFollowing = true;
			if (car->NavCom == NULL || car->NavCom->Destination_Coord().As_Cell() != exit_cell) {
				Issue_Move_To_Node(car, cr.Def, exit_outer_idx);
			}
			if (car->Speed < leader->Speed) {
				car->Set_Speed(leader->Speed);
			}
			prev = car;
		}
		prev->FollowingMe = NULL;
	}
}


void Tick_Train_Warnings_And_Policy(ActiveTrainState & train, CorridorRuntime const & cr, UnitClass * loco)
{
	int const n = static_cast<int>(cr.Def.Nodes.size());
	bool const is_loop = (cr.Def.Kind == CorridorKind::ClosedLoop);

	// 1. Grade crossing warnings (both Option A and Option B).
	for (int ci : cr.Def.Crossings) {
		int const sdist = Corridor_Signed_Distance(train.LocoNodeIdx, ci, n, is_loop, train.Forward);
		if (sdist >= -CROSSING_TAIL_CELLS && sdist <= CROSSING_WARN_CELLS) {
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(ci)];
			Cell const cc(pt.X, pt.Y);
			_ActiveWarningCrossings.push_back(cc);
			if (sdist > 0 && train.LastWarnedCrossingIdx != ci) {
				train.LastWarnedCrossingIdx = ci;
				Emit_Event(EventKind::Horn, loco->Center_Coord());
				if (Cell_In_Map_Array(cc)) {
					Emit_Event(EventKind::CrossingBell, Map[cc].Cell_Coord());
				}
			}
		}
	}

	// 2. Option B (BrakeForHeavy): lookahead 1..3 cells ahead and yield for non-crushable heavy units/buildings.
	if (_State.Policy == CollisionPolicy::BrakeForHeavy) {
		bool blocked = false;
		int const step = train.Forward ? 1 : -1;
		for (int k = 1; k <= BRAKE_LOOKAHEAD_CELLS; k++) {
			int idx = train.LocoNodeIdx + k * step;
			if (is_loop) {
				idx = ((idx % n) + n) % n;
			} else if (idx < 0 || idx >= n) {
				break;
			}
			Point const prev_pt = cr.Def.Nodes[static_cast<std::size_t>(k == 1 ? train.LocoNodeIdx : ((idx - step + n) % n))];
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
			if (Chebyshev(prev_pt, pt) > 1) {
				break;		// Tunnel jump ahead.
			}
			Cell const c(pt.X, pt.Y);
			if (Has_Heavy_Blocker_At(loco, c, Is_Cell_On_Bridge(c))) {
				blocked = true;
				break;
			}
		}

		if (blocked) {
			if (!train.IsYielding) {
				train.IsYielding = true;
				train.BrakeHornTimer = BRAKE_HORN_INTERVAL_TICKS;
				Halt_Train_Consist(train, loco);
				Emit_Event(EventKind::Brake, loco->Center_Coord());
				Emit_Event(EventKind::Horn, loco->Center_Coord());
			} else {
				if (loco->NavCom != NULL) {
					Halt_Train_Consist(train, loco);
				}
				train.BrakeHornTimer--;
				if (train.BrakeHornTimer <= 0) {
					train.BrakeHornTimer = BRAKE_HORN_INTERVAL_TICKS;
					Emit_Event(EventKind::Horn, loco->Center_Coord());
				}
			}
			return;
		}

		if (train.IsYielding) {
			train.IsYielding = false;
			train.BrakeHornTimer = 0;
			if (!train.HaltedForBridge) {
				Issue_Move_To_Node(loco, cr.Def, train.TargetNodeIdx);
			}
		}
	}

	// 3. Nudge idle crushable units 1..8 cells ahead along the corridor (runs every 3 ticks).
	if ((_State.TickCount % 3) == 0 && !train.IsYielding && !train.HaltedForBridge) {
		int const step = train.Forward ? 1 : -1;
		for (int k = NUDGE_AHEAD_MIN_CELLS; k <= NUDGE_AHEAD_MAX_CELLS; k++) {
			int idx = train.LocoNodeIdx + k * step;
			if (is_loop) {
				idx = ((idx % n) + n) % n;
			} else if (idx < 0 || idx >= n) {
				break;
			}
			Point const prev_pt = cr.Def.Nodes[static_cast<std::size_t>(k == 1 ? train.LocoNodeIdx : ((idx - step + n) % n))];
			Point const pt = cr.Def.Nodes[static_cast<std::size_t>(idx)];
			if (Chebyshev(prev_pt, pt) > 1) {
				break;		// Tunnel jump ahead.
			}
			Cell const c(pt.X, pt.Y);
			if (!Cell_In_Map_Array(c)) continue;
			bool const on_bridge = Is_Cell_On_Bridge(c);
			ObjectClass * occ = Map[c].Cell_Occupier(on_bridge);
			bool has_nudgeable = false;
			while (occ != NULL) {
				ObstacleProbe probe;
				probe.HasOccupier = true;
				probe.IsOwnCar = Is_Own_Train_Car(loco, occ);
				probe.IsCrushable = occ->Class_Of() != NULL && occ->Class_Of()->IsCrushable;
				probe.IsGroundCover = Is_Ground_Cover(occ);
				probe.IsSpared = Cheats::Spares(occ);
				probe.DistanceCells = k;
				if (Evaluate_Collision(_State.Policy, probe) == CollisionAction::NudgeClear) {
					has_nudgeable = true;
					break;
				}
				occ = occ->Next;
			}
			if (has_nudgeable) {
				Map[c].Incoming(COORD_NONE, true, false, on_bridge);
			}
		}
	}
}


void Tick_Active_Trains(void)
{
	_ActiveWarningCrossings.clear();

	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) {
			continue;
		}
		if (train.CorridorIdx < 0 || train.CorridorIdx >= static_cast<int>(_State.Corridors.size())) {
			train.Phase = TrainPhase::Inactive;
			continue;
		}
		CorridorRuntime & cr = _State.Corridors[static_cast<std::size_t>(train.CorridorIdx)];

		if (train.Phase == TrainPhase::Orphaned) {
			// Prune cars destroyed by players during the grace window.
			train.CarIDs.erase(
				std::remove_if(train.CarIDs.begin(), train.CarIDs.end(), [](int id) { return(Find_Unit_By_ID(id) == NULL); }),
				train.CarIDs.end());
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
				continue;
			}
			if (Advance_Stranded_Timer(train.OrphanTimer, 1)) {
				for (int id : train.CarIDs) {
					UnitClass * car = Find_Unit_By_ID(id);
					if (car != NULL) {
						car->Mark(MARK_UP);
						car->Delete_Me();
					}
				}
				train.CarIDs.clear();
				train.Phase = TrainPhase::Inactive;
			}
			continue;
		}

		if (train.Phase == TrainPhase::Exiting) {
			Tick_Train_Exiting(train, cr);
			continue;
		}

		UnitClass * loco = Find_Unit_By_ID(train.LocoID);
		if (loco == NULL) {
			// Locomotive disappeared unexpectedly; transition any surviving cars to orphan cleanup.
			train.CarIDs.erase(
				std::remove_if(train.CarIDs.begin(), train.CarIDs.end(), [](int id) { return(Find_Unit_By_ID(id) == NULL); }),
				train.CarIDs.end());
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
			} else {
				train.Phase = TrainPhase::Orphaned;
				train.LocoID = -1;
				train.OrphanTimer = STRANDED_GRACE_TICKS;
			}
			continue;
		}

		// Update locomotive position along the corridor.
		train.LocoNodeIdx = Find_Nearest_Corridor_Node(cr.Def, loco->PositionCell, train.LocoNodeIdx);
		Point const cur_cell{ loco->PositionCell.X, loco->PositionCell.Y };
		if (cur_cell == train.LastLocoCell) {
			train.StuckTicks++;
		} else {
			train.LastLocoCell = cur_cell;
			train.StuckTicks = 0;
		}

		// Feed remaining trailing cars through the entry portal if still feeding.
		if (train.Phase == TrainPhase::Feeding && !train.IsYielding && !train.HaltedForBridge) {
			Tick_Train_Feed(train, cr);
		}

		// Advance waypoints before hitting SlowdownDistance.
		if (!train.IsYielding && !train.HaltedForBridge) {
			int const n = static_cast<int>(cr.Def.Nodes.size());
			bool const mid_curve = Is_Loco_On_Curve_Track(loco);
			if (cr.Def.Kind == CorridorKind::ClosedLoop) {
				int const rem = Corridor_Forward_Distance(train.LocoNodeIdx, train.TargetNodeIdx, n, true, train.Forward);
				int const next_slot = Advance_Loop_Waypoint(train.LoopWaypointSlot, train.LocoNodeIdx, cr.Def.LoopWaypoints, n, train.Forward);
				int const wp_node = cr.Def.LoopWaypoints[static_cast<std::size_t>(next_slot)];
				int const next_target = Next_Loop_Waypoint_Target(train.LocoNodeIdx, wp_node, n, train.Forward);
				bool const need_advance = (next_slot != train.LoopWaypointSlot)
					|| (rem >= 0 && rem <= LOOP_WAYPOINT_ADVANCE_CELLS && next_target != train.TargetNodeIdx)
					|| (loco->NavCom == NULL);
				if (need_advance && !Should_Defer_Mid_Curve_Replan(mid_curve, loco->NavCom != NULL, rem)) {
					train.LoopWaypointSlot = next_slot;
					train.TargetNodeIdx = next_target;
					Issue_Move_To_Node(loco, cr.Def, next_target);
				}
			} else {
				if (Should_Switch_To_Exit(train.LocoNodeIdx, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, train.Forward)) {
					int const exit_outer_idx = train.Forward ? (n - 1) : 0;
					train.Phase = TrainPhase::Exiting;
					train.TargetNodeIdx = exit_outer_idx;
					Tick_Train_Exiting(train, cr);
					continue;
				} else {
					int const rem = Corridor_Forward_Distance(train.LocoNodeIdx, train.TargetNodeIdx, n, false, train.Forward);
					if ((rem < 0 || rem <= MAINLINE_WAYPOINT_ADVANCE_CELLS || loco->NavCom == NULL)
						&& !Should_Defer_Mid_Curve_Replan(mid_curve, loco->NavCom != NULL, rem)) {
						int const next_target = Next_Mainline_Waypoint(train.LocoNodeIdx, cr.Def.EntryInnerIdx, cr.Def.ExitInnerIdx, train.Forward);
						if (next_target != train.TargetNodeIdx || loco->NavCom == NULL) {
							train.TargetNodeIdx = next_target;
							Issue_Move_To_Node(loco, cr.Def, next_target);
						}
					}
				}
			}
		}

		// Grade crossing warnings, Option B braking, and Option A / crushable nudging.
		Tick_Train_Warnings_And_Policy(train, cr, loco);

		// Safety recovery: if a locomotive is permanently stuck (not yielding / not halted for bridge) for 90s, re-issue or clear.
		if (!train.IsYielding && !train.HaltedForBridge && train.StuckTicks >= 90 * TICKS_PER_SEC) {
			train.StuckTicks = 0;
			Issue_Move_To_Node(loco, cr.Def, train.TargetNodeIdx);
		}
	}

	// Compact inactive train entries.
	_State.Trains.erase(
		std::remove_if(_State.Trains.begin(), _State.Trains.end(), [](ActiveTrainState const & t) {
			return(t.Phase == TrainPhase::Inactive);
		}),
		_State.Trains.end());
}


void Tick_Orphans(void)
{
	for (OrphanGroup & og : _State.Orphans) {
		og.CarIDs.erase(
			std::remove_if(og.CarIDs.begin(), og.CarIDs.end(), [](int id) { return(Find_Unit_By_ID(id) == NULL); }),
			og.CarIDs.end());
		if (og.CarIDs.empty()) {
			continue;
		}
		if (Advance_Stranded_Timer(og.RemainingTicks, 1)) {
			for (int id : og.CarIDs) {
				UnitClass * car = Find_Unit_By_ID(id);
				if (car != NULL) {
					car->Mark(MARK_UP);
					car->Delete_Me();
				}
			}
			og.CarIDs.clear();
		}
	}
	_State.Orphans.erase(
		std::remove_if(_State.Orphans.begin(), _State.Orphans.end(), [](OrphanGroup const & og) {
			return(og.CarIDs.empty());
		}),
		_State.Orphans.end());
}

bool Corridor_Has_Preplaced_Train(CorridorDef const & def)
{
	for (int ui = 0; ui < Units.Count(); ui++) {
		UnitClass const * u = Units[ui];
		if (u == NULL || !u->IsActive || u->IsInLimbo || u->Class == NULL || !u->Class->IsTrain) {
			continue;
		}
		Point const up{ u->PositionCell.X, u->PositionCell.Y };
		for (Point const & pt : def.Nodes) {
			if (Chebyshev(up, pt) <= 1) {
				return(true);
			}
		}
	}
	return(false);
}

} // namespace


void RailTraffic::Reset_Rules(void)
{
	_RulesBrakeForHeavy = false;
}


void RailTraffic::Read_Rules(CCINIClass const & ini)
{
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_RulesBrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", _RulesBrakeForHeavy);
	}
}


void RailTraffic::Read_Theater(CCINIClass const & ini)
{
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_TheaterBrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", false) ? 1 : 0;
	} else {
		_TheaterBrakeForHeavy = -1;
	}
}


void RailTraffic::Read_Map(CCINIClass const & ini)
{
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_MapBrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", false) ? 1 : 0;
	}
}


void RailTraffic::Reset(void)
{
	_MapBrakeForHeavy = -1;
	_State = DirectorState{};
	_Rng = Random2Class(0u);
	_ActiveWarningCrossings.clear();
}


void RailTraffic::Init(void)
{
	_State = DirectorState{};
	_ActiveWarningCrossings.clear();

	if (!Is_Eligible_Match()) {
		return;
	}
	if (Neutral_House() == NULL || Unit_Type_For(CarKind::Locomotive) == NULL) {
		DebugString("[RAILTRAFFIC] skipped: Neutral house or LOCOMOTIVE type absent\n");
		return;
	}

	TrackGraph const graph = Build_Track_Graph();
	std::vector<CorridorDef> corridors = Discover_Corridors(graph);
	if (corridors.empty()) {
		return;
	}

	std::vector<CorridorDef> available;
	std::vector<int> old_to_new(corridors.size(), -1);
	int skipped_preplaced = 0;
	for (std::size_t i = 0; i < corridors.size(); i++) {
		if (Corridor_Has_Preplaced_Train(corridors[i])) {
			skipped_preplaced++;
			continue;
		}
		old_to_new[i] = static_cast<int>(available.size());
		available.push_back(std::move(corridors[i]));
	}
	if (skipped_preplaced > 0) {
		std::unordered_map<int, int> group_counts;
		for (CorridorDef & def : available) {
			if (def.SyncGroup >= 0) {
				if (def.SyncMaster < 0 || def.SyncMaster >= static_cast<int>(old_to_new.size())
					|| old_to_new[static_cast<std::size_t>(def.SyncMaster)] < 0) {
					def.SyncGroup = -1;
					def.SyncMaster = -1;
				} else {
					def.SyncMaster = old_to_new[static_cast<std::size_t>(def.SyncMaster)];
					group_counts[def.SyncGroup]++;
				}
			}
		}
		for (CorridorDef & def : available) {
			if (def.SyncGroup >= 0 && group_counts[def.SyncGroup] < 2) {
				def.SyncGroup = -1;
				def.SyncMaster = -1;
			}
		}
		if (available.empty()) {
			DebugString("[RAILTRAFFIC] skipped: all corridors host pre-existing map trains\n");
			return;
		}
		DebugString("[RAILTRAFFIC] skipped %d corridor(s) hosting pre-existing map trains\n", skipped_preplaced);
	}
	corridors = std::move(available);

	_Rng = Random2Class(static_cast<unsigned int>(Seed) ^ RNG_SEED_SALT);
	_State.Active = true;
	_State.Policy = Resolve_Collision_Policy(_RulesBrakeForHeavy, _TheaterBrakeForHeavy, _MapBrakeForHeavy);
	_State.TickCount = 0;
	_State.CratesDropped = 0;
	_State.CrateCap = Compute_Crate_Cap(Count_Active_Players());

	_State.Corridors.reserve(corridors.size());
	for (CorridorDef & def : corridors) {
		CorridorRuntime cr;
		cr.Def = std::move(def);
		cr.Suspended = false;
		cr.NextForward = (Roll(0, 1) == 0);
		if (cr.Def.Kind == CorridorKind::ClosedLoop) {
			cr.NextDispatchTick = LOOP_START_DELAY_TICKS;
		} else {
			cr.NextDispatchTick = Roll(FIRST_ARRIVAL_MIN_TICKS, FIRST_ARRIVAL_MAX_TICKS);
		}
		_State.Corridors.push_back(std::move(cr));
	}

	// Synchronize initial dispatch timers across symmetric corridor groups.
	for (std::size_t i = 0; i < _State.Corridors.size(); i++) {
		CorridorRuntime & cr = _State.Corridors[i];
		if (cr.Def.SyncGroup >= 0 && cr.Def.SyncMaster >= 0 && cr.Def.SyncMaster != static_cast<int>(i)) {
			CorridorRuntime const & master = _State.Corridors[static_cast<std::size_t>(cr.Def.SyncMaster)];
			cr.NextDispatchTick = master.NextDispatchTick;
			cr.NextForward = cr.Def.SyncReverse ? !master.NextForward : master.NextForward;
		}
	}

	DebugString("[RAILTRAFFIC] initialized: %d corridor(s), policy=%s, crate_cap=%d\n",
		(int)_State.Corridors.size(),
		_State.Policy == CollisionPolicy::BrakeForHeavy ? "BrakeForHeavy" : "Crush",
		_State.CrateCap);
}


void RailTraffic::Tick(void)
{
	if (!_State.Active || !Is_Eligible_Match()) {
		return;
	}
	_State.TickCount++;

	if ((_State.TickCount % BRIDGE_CHECK_INTERVAL_TICKS) == 0) {
		Tick_Bridge_Health();
	}
	Tick_Dispatches();
	Tick_Active_Trains();
	Tick_Orphans();
}


bool RailTraffic::Should_Brake_For_Heavy(UnitClass const * loco, Cell const & next_cell, bool is_bridge)
{
	if (!_State.Active || _State.Policy != CollisionPolicy::BrakeForHeavy || loco == NULL) {
		return(false);
	}
	int const lid = loco->Fetch_ID();
	ActiveTrainState * owner = nullptr;
	for (ActiveTrainState & t : _State.Trains) {
		if (t.Phase != TrainPhase::Inactive && t.LocoID == lid) {
			owner = &t;
			break;
		}
	}
	if (owner == nullptr) {
		return(false);
	}
	if (!Has_Heavy_Blocker_At(loco, next_cell, is_bridge)) {
		return(false);
	}
	if (!owner->IsYielding) {
		owner->IsYielding = true;
		owner->BrakeHornTimer = BRAKE_HORN_INTERVAL_TICKS;
		Emit_Event(EventKind::Brake, loco->Center_Coord());
		Emit_Event(EventKind::Horn, loco->Center_Coord());
	}
	Halt_Train_Consist(*owner, const_cast<UnitClass *>(loco));
	return(true);
}


bool RailTraffic::Allow_Cargo_Crate(UnitClass const * car)
{
	if (!_State.Active || !Is_Eligible_Match() || car == NULL) {
		return(false);
	}
	int const cid = car->Fetch_ID();
	bool owned = false;
	for (ActiveTrainState const & t : _State.Trains) {
		if (t.Phase == TrainPhase::Inactive) continue;
		if (std::find(t.CarIDs.begin(), t.CarIDs.end(), cid) != t.CarIDs.end()) {
			owned = true;
			break;
		}
	}
	if (!owned) {
		for (OrphanGroup const & og : _State.Orphans) {
			if (std::find(og.CarIDs.begin(), og.CarIDs.end(), cid) != og.CarIDs.end()) {
				owned = true;
				break;
			}
		}
	}
	return(Try_Consume_Crate_Quota(owned, Session.Options.Goodies, _State.CratesDropped, _State.CrateCap));
}


void RailTraffic::On_Unit_Destroyed(UnitClass const * unit)
{
	if (!_State.Active || unit == NULL) {
		return;
	}
	int const uid = unit->Fetch_ID();

	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) continue;
		auto it = std::find(train.CarIDs.begin(), train.CarIDs.end(), uid);
		if (it == train.CarIDs.end()) continue;

		if (train.Phase == TrainPhase::Exiting) {
			train.CarIDs.erase(it);
			if (train.LocoID == uid) {
				train.LocoID = train.CarIDs.empty() ? -1 : train.CarIDs.front();
			}
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
			}
			return;
		}

		if (train.LocoID == uid) {
			// Locomotive destroyed mid-map: remaining cars become raidable orphans for 60s.
			train.CarIDs.erase(it);
			train.LocoID = -1;
			if (train.CarIDs.empty()) {
				train.Phase = TrainPhase::Inactive;
			} else {
				train.Phase = TrainPhase::Orphaned;
				train.OrphanTimer = STRANDED_GRACE_TICKS;
			}
			return;
		}

		// A trailing car was destroyed: any cars behind it are now uncoupled and become orphans.
		std::size_t const pos = static_cast<std::size_t>(std::distance(train.CarIDs.begin(), it));
		std::vector<int> detached;
		for (std::size_t k = pos + 1; k < train.CarIDs.size(); k++) {
			detached.push_back(train.CarIDs[k]);
		}
		train.CarIDs.erase(it, train.CarIDs.end());
		if (!detached.empty()) {
			Move_Cars_To_Orphan_Group(train.CorridorIdx, detached);
		}
		return;
	}

	for (OrphanGroup & og : _State.Orphans) {
		auto it = std::find(og.CarIDs.begin(), og.CarIDs.end(), uid);
		if (it != og.CarIDs.end()) {
			og.CarIDs.erase(it);
			return;
		}
	}
}


void RailTraffic::On_Unit_Removed(UnitClass const * unit)
{
	if (!_State.Active || unit == NULL) {
		return;
	}
	int const uid = unit->Fetch_ID();

	for (ActiveTrainState & train : _State.Trains) {
		if (train.Phase == TrainPhase::Inactive) continue;
		auto it = std::find(train.CarIDs.begin(), train.CarIDs.end(), uid);
		if (it == train.CarIDs.end()) continue;

		train.CarIDs.erase(it);
		if (train.LocoID == uid) {
			if (train.Phase == TrainPhase::Exiting) {
				train.LocoID = train.CarIDs.empty() ? -1 : train.CarIDs.front();
			} else {
				train.LocoID = -1;
				if (!train.CarIDs.empty()) {
					train.Phase = TrainPhase::Orphaned;
					train.OrphanTimer = STRANDED_GRACE_TICKS;
				}
			}
		}
		if (train.CarIDs.empty()) {
			train.Phase = TrainPhase::Inactive;
		}
		return;
	}

	for (OrphanGroup & og : _State.Orphans) {
		auto it = std::find(og.CarIDs.begin(), og.CarIDs.end(), uid);
		if (it != og.CarIDs.end()) {
			og.CarIDs.erase(it);
			return;
		}
	}
}


void RailTraffic::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Rail_Traffic) {
		if (stream.Is_Loading()) {
			_State = DirectorState{};
			_Rng = Random2Class(0u);
			_ActiveWarningCrossings.clear();
		}
		return;
	}
	Serialize_State(stream, _State);
	_Rng.Serialize(stream);
	if (stream.Is_Loading()) {
		_ActiveWarningCrossings.clear();
	}
}


unsigned RailTraffic::CRC(void)
{
	if (!_State.Active) {
		return(0u);
	}
	unsigned int h = Compute_State_CRC(_State);
	h = Mix_Hash(h, static_cast<unsigned int>(_Rng.Index_1()));
	h = Mix_Hash(h, static_cast<unsigned int>(_Rng.Index_2()));
	return(h == 0u ? 1u : h);
}


bool RailTraffic::Is_Crossing_Warning_Active(Cell const & cell)
{
	return(std::find(_ActiveWarningCrossings.begin(), _ActiveWarningCrossings.end(), cell) != _ActiveWarningCrossings.end());
}


void RailTraffic::Collect_Warning_Crossings(std::vector<Cell> & out)
{
	out.insert(out.end(), _ActiveWarningCrossings.begin(), _ActiveWarningCrossings.end());
}


RailTraffic::CollisionPolicy RailTraffic::Active_Policy(void)
{
	return(_State.Policy);
}


void RailTraffic::Set_Event_Sink(void (*sink)(EventKind, Coord const &))
{
	_EventSink = sink;
}
