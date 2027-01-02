/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "roadtraffic.h"

#include "_infantr.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "anim.h"
#include "animtype.h"
#include "armor.hh"
#include "atmosphere.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "cloak.hh"
#include "crowdmath.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "gpucfx.h"
#include "gputerrain.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "map.h"
#include "moveprev.h"
#include "observerzoom.h"
#include "overlay.h"
#include "overlay.hh"
#include "overtype.h"
#include "passblty.hh"
#include "railtraffic.h"
#include "ramp.hh"
#include "renderinterp.h"
#include "roadsignals.h"
#include "roadtrafficmath.h"
#include "rulegate.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "simcrowd.h"
#include "smudge.hh"
#include "spawner.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "tube.h"
#include "tube.hh"
#include "unit.h"
#include "unitind.h"
#include "unittype.h"
#include "urbandirector.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace {

	using namespace RoadTrafficMath;

	constexpr uint32_t RNG_SALT = 0x524F4144u;	// "ROAD"
	constexpr uint8_t RCELL_NONE = 0x00u;
	constexpr uint8_t RCELL_ROAD = 0x01u;
	constexpr uint8_t RCELL_PAVE = 0x02u;

	struct DirectorState {
		bool Active = false;
		uint8_t Mode = static_cast<uint8_t>(CrowdMath::MODE_AUTO);
		bool IsUrbanTheater = false;
		uint8_t CivicAlert = static_cast<uint8_t>(ALERT_CALM);
		uint32_t RngState = 1u;
		uint32_t TickCount = 0u;
		uint32_t LastIncidentFrame = 0u;
		uint16_t SpawnCooldown = 0u;
		uint8_t SpawnFailStreak = 0u;
		uint16_t UrbanHubCount = 0u;
		uint16_t RoadCellCount = 0u;
		uint16_t PortalCount = 0u;
		uint16_t WaypointCount = 0u;
		std::array<uint16_t, MAX_ROLES> RoleCooldown{};
		std::array<RoadPortal, MAX_ROAD_PORTALS> Portals{};
		std::array<int32_t, MAX_ROAD_WAYPOINTS> Waypoints{};	// Packed (cx << 16) | cy
		std::array<VehicleSlot, MAX_TOTAL_SLOTS> Slots{};
		std::array<RiotSlot, MAX_RIOT_SLOTS> RiotSlots{};
		std::array<NarrowSegmentReservation, MAX_NARROW_RESERVATIONS> NarrowReservations{};
		uint16_t RiotCooldown = 0u;
		uint32_t DispatchesTotal = 0u;
		uint32_t FiresExtinguished = 0u;
		uint32_t CiviliansStabilized = 0u;
		uint32_t PatientsDelivered = 0u;
		uint32_t TransitStops = 0u;
		uint32_t DriversBailed = 0u;
		uint32_t RiotDispatches = 0u;
		uint32_t StationsDestroyed = 0u;
	};

	struct RoadTubeEdge {
		Cell Enter = CELL_NONE;
		Cell Exit = CELL_NONE;
		int TubeIndex = -1;
		int Cost = 4;
	};

	struct RoadGrid {
		bool Built = false;
		int X0 = 0;
		int Y0 = 0;
		int W = 0;
		int H = 0;
		std::vector<uint8_t> Flags;
		std::vector<RoadTubeEdge> RoadTubes;
		std::vector<int32_t> BusStops;		// Packed (cx << 16) | cy adjacent to TKYBUS01..06
	};

	// Pre-allocated generation-stamped Dial-bucket Dijkstra buffers (zero per-tick heap allocs, zero 177 KB memset).
	struct DijkstraScratch {
		static constexpr int NUM_BUCKETS = 64;
		static constexpr int POOL_CAP = 2048;
		uint32_t CurGen = 1u;
		int SearchesThisTick = 0;
		std::vector<uint32_t> SeenGen;
		std::vector<uint32_t> ClosedGen;
		std::vector<uint16_t> Dist;
		std::vector<int32_t> Parent;
		int BucketHead[NUM_BUCKETS] = {};
		int PoolNode[POOL_CAP] = {};
		int PoolNext[POOL_CAP] = {};
		uint16_t PoolDist[POOL_CAP] = {};

		void Resize_For_Grid(size_t cell_count)
		{
			size_t const node_count = cell_count * 2u;
			if (SeenGen.size() != node_count) {
				SeenGen.assign(node_count, 0u);
				ClosedGen.assign(node_count, 0u);
				Dist.assign(node_count, 0u);
				Parent.assign(node_count, -1);
				CurGen = 1u;
			}
		}

		uint32_t Next_Gen(void)
		{
			++CurGen;
			if (CurGen == 0u) {
				std::fill(SeenGen.begin(), SeenGen.end(), 0u);
				std::fill(ClosedGen.begin(), ClosedGen.end(), 0u);
				CurGen = 1u;
			}
			return CurGen;
		}
	};

	struct FleetRoster {
		int UnitTypeCountSnap = -1;
		int InfTypeCountSnap = -1;
		bool HasTokyoFleet = false;
		std::vector<UnitTypeClass const *> AmbientPool;
		UnitTypeClass const * Police = nullptr;
		UnitTypeClass const * Fire = nullptr;
		UnitTypeClass const * Ambulance = nullptr;
		UnitTypeClass const * Sweeper = nullptr;
		UnitTypeClass const * Recovery = nullptr;
		InfantryTypeClass const * RiotPolice = nullptr;
	};

	// Presentation-only hospital dropoff pulse (never affects simulation or CRC).
	struct HospitalPulse {
		bool Active = false;
		Coord At = COORD_NONE;
		int StartFrame = 0;
	};

	DirectorState _State;
	RoadGrid _Grid;
	DijkstraScratch _Search;
	FleetRoster _Roster;
	void (*_EventSink)(RoadTraffic::EventKind, Coord const &) = nullptr;
	HospitalPulse _HospitalPulses[4];
	int _DiagFrame = -1000;
	bool _HasLastRiotCoord = false;
	Coord _LastRiotCoord = COORD_NONE;
	bool _HasLastStationLossCoord = false;
	Coord _LastStationLossCoord = COORD_NONE;
	bool _HasLastEvacCoord = false;
	Coord _LastEvacCoord = COORD_NONE;

	void Emit_Event(RoadTraffic::EventKind kind, Coord const & where)
	{
		if (_EventSink != nullptr) {
			_EventSink(kind, where);
		}
	}

	void Trigger_Hospital_Pulse(Coord const & at)
	{
		int slot = 0;
		int oldest = 0x7FFFFFFF;
		for (int i = 0; i < 4; ++i) {
			if (!_HospitalPulses[i].Active) {
				slot = i;
				break;
			}
			if (_HospitalPulses[i].StartFrame < oldest) {
				oldest = _HospitalPulses[i].StartFrame;
				slot = i;
			}
		}
		_HospitalPulses[slot].Active = true;
		_HospitalPulses[slot].At = at;
		_HospitalPulses[slot].StartFrame = static_cast<int>(Frame);
	}

	HouseClass * Neutral_House(void)
	{
		HousesType const ht = HouseTypeClass::From_Name("Neutral");
		if (ht == HOUSE_NONE) {
			return nullptr;
		}
		return House_From_HousesType(ht);
	}

	UnitTypeClass const * Lookup_Unit_Type(char const * name)
	{
		if (name == nullptr || (CrowdMath::Starts_With_NoCase(name, "TK") && (Scen == nullptr || Scen->Theater != THEATER_TOKYO))) {
			return nullptr;
		}
		UnitType const ut = UnitTypeClass::From_Name(name);
		if (ut >= UNIT_FIRST && ut < UnitTypes.Count()) {
			return UnitTypes[ut];
		}
		return nullptr;
	}

	void Resolve_Roster(void)
	{
		int const cnt = UnitTypes.Count();
		int const icnt = InfantryTypes.Count();
		if (_Roster.UnitTypeCountSnap == cnt && _Roster.InfTypeCountSnap == icnt) {
			return;
		}
		_Roster = FleetRoster();
		_Roster.UnitTypeCountSnap = cnt;
		_Roster.InfTypeCountSnap = icnt;

		static char const * const TOKYO_AMBIENT[] = {
			"TKSEDN", "TKHATC", "TKKBOX", "TKMPV", "TKCPEX",
			"TKCVAN", "TKCROS", "TKKTR", "TKKEI", "TKTAXI",
			"TKDELV", "TKSHTL"
		};
		for (char const * name : TOKYO_AMBIENT) {
			if (UnitTypeClass const * ut = Lookup_Unit_Type(name)) {
				_Roster.AmbientPool.push_back(ut);
				_Roster.HasTokyoFleet = true;
			}
		}

		if (_Roster.AmbientPool.empty()) {
			static char const * const STOCK_AMBIENT[] = {
				"CAR", "PICK", "BUS", "WINI", "TRUCKA", "TRUCKB"
			};
			for (char const * name : STOCK_AMBIENT) {
				if (UnitTypeClass const * ut = Lookup_Unit_Type(name)) {
					_Roster.AmbientPool.push_back(ut);
				}
			}
		}

		static char const * const POLICE_CHAIN[] = { "TKKOBV", "CAR", "PICK", "TDJEEP" };
		for (char const * name : POLICE_CHAIN) {
			if (UnitTypeClass const * ut = Lookup_Unit_Type(name)) {
				_Roster.Police = ut;
				break;
			}
		}

		static char const * const FIRE_CHAIN[] = { "TKSHOB", "TRUCKB", "TRUCKA", "BUS" };
		for (char const * name : FIRE_CHAIN) {
			if (UnitTypeClass const * ut = Lookup_Unit_Type(name)) {
				_Roster.Fire = ut;
				break;
			}
		}

		static char const * const AMBU_CHAIN[] = { "TKAMBU", "AMBU", "TKCVAN", "WINI", "CAR" };
		for (char const * name : AMBU_CHAIN) {
			if (UnitTypeClass const * ut = Lookup_Unit_Type(name)) {
				_Roster.Ambulance = ut;
				break;
			}
		}

		_Roster.Sweeper = Lookup_Unit_Type("TKCLNR");
		_Roster.Recovery = Lookup_Unit_Type("TKMAIV");

		_Roster.RiotPolice = nullptr;
		if (Scen != nullptr && Scen->Theater == THEATER_TOKYO) {
			InfantryType const it = InfantryTypeClass::From_Name("TKRIOT");
			if (it >= INFANTRY_FIRST && it < InfantryTypes.Count() && InfantryTypes[it] != nullptr) {
				_Roster.RiotPolice = InfantryTypes[it];
			}
		}
	}

	UnitTypeClass const * Unit_Type_For_Role(VehicleRole role)
	{
		Resolve_Roster();
		switch (role) {
			case ROLE_POLICE: return _Roster.Police;
			case ROLE_FIRE: return _Roster.Fire;
			case ROLE_AMBULANCE: return _Roster.Ambulance;
			case ROLE_SWEEPER: return _Roster.Sweeper;
			case ROLE_RECOVERY: return _Roster.Recovery;
			case ROLE_AMBIENT:
			default:
				if (_Roster.AmbientPool.empty()) {
					return nullptr;
				}
				return _Roster.AmbientPool[Lcg_Next(_State.RngState) % _Roster.AmbientPool.size()];
		}
	}

	bool Cell_In_Play(Cell const & c)
	{
		return c.X >= 0 && c.Y >= 0 && c.X < MAP_CELL_W && c.Y < MAP_CELL_H
			&& Map.Is_Valid(c) && Map.In_Radar(c);
	}

	uint8_t Grid_At(int cx, int cy)
	{
		if (!_Grid.Built) {
			return RCELL_NONE;
		}
		int const lx = cx - _Grid.X0;
		int const ly = cy - _Grid.Y0;
		if (lx < 0 || ly < 0 || lx >= _Grid.W || ly >= _Grid.H) {
			return RCELL_NONE;
		}
		return _Grid.Flags[static_cast<size_t>(ly) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(lx)];
	}

	bool Is_Road_Tile(CellClass const & cell)
	{
		if (cell.Is_Tile_Dirt_Road()
			|| cell.Is_Tile_Pavement()
			|| cell.Is_Tile_Misc_Pavement()
			|| cell.Is_Tile_Footpath()) {
			return false;
		}
		if (IsometricTileTypeClass::ClearToPaveLat != ISOTILE_INVALID
			&& cell.ITType >= IsometricTileTypeClass::ClearToPaveLat
			&& cell.ITType < IsometricTileTypeClass::ClearToPaveLat + 16) {
			return false;
		}
		int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
		if (HalfCliff::Is_Quarantine_Pad(further) || HalfCliff::Is_Airport_Ground(further) || further == HalfCliff::FURTHER_FARM_TRACKS
			|| further == HalfCliff::FURTHER_QUAYS || further == HalfCliff::FURTHER_WHARVES) {
			return false;
		}
		if (IsometricTileTypeClass::DirtRoadSlopes != ISOTILE_INVALID
			&& cell.ITType >= IsometricTileTypeClass::DirtRoadSlopes
			&& cell.ITType < IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_SLOPES_COUNT) {
			return false;
		}
		// The tiles of a paved road hold its verge as well.
		return cell.Land_Type() == LAND_ROAD || cell.Is_Tile_Narrow_Road();
	}

	// Rule S1: Absolute Stealth Blindness in synced road traffic, responders, and TKRIOT.
	bool Is_Stealthed_Techno(TechnoClass const * t)
	{
		return t == nullptr || !Can_Civilian_Detect_Unit(t->Cloak == UNCLOAKED, t->Is_Using_Stealth());
	}

	bool Is_Stealthed_Object(ObjectClass const * obj)
	{
		if (obj == nullptr) {
			return false;
		}
		RTTIType const r = obj->RTTI;
		if (r == RTTI_UNIT || r == RTTI_INFANTRY || r == RTTI_BUILDING || r == RTTI_AIRCRAFT) {
			return Is_Stealthed_Techno(static_cast<TechnoClass const *>(obj));
		}
		return false;
	}

	// Rule S1: walks Cell_Occupier() skipping ground cover, self, and any cloaked/stealthed TechnoClass.
	ObjectClass const * First_Visible_Solid_Occupier(Cell const & c, ObjectClass const * self = nullptr, bool on_bridge = false)
	{
		if (!Cell_In_Play(c)) {
			return nullptr;
		}
		for (ObjectClass const * occ = Map[c].Cell_Occupier(on_bridge); occ != nullptr; occ = occ->Next) {
			if (occ == self || Is_Ground_Cover(occ) || Is_Stealthed_Object(occ)) {
				continue;
			}
			return occ;
		}
		return nullptr;
	}

	bool Has_Visible_Solid_Occupier(Cell const & c, ObjectClass const * self = nullptr, bool on_bridge = false)
	{
		return First_Visible_Solid_Occupier(c, self, on_bridge) != nullptr;
	}

	bool Has_Wall_Overlay(CellClass const & cell)
	{
		if (cell.Land_Type() == LAND_WALL) {
			return true;
		}
		if (cell.Overlay != OVERLAY_NONE && static_cast<int>(cell.Overlay) < OverlayTypes.Count()
			&& OverlayTypes[cell.Overlay] != nullptr && OverlayTypes[cell.Overlay]->IsWall) {
			return true;
		}
		return false;
	}

	bool Is_High_Road_Bridge(CellClass const & cell)
	{
		if (cell.Is_Overlay_Rail_Bridge()
			|| Overlay_Is_Elevated_Rail(cell.Overlay)
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
			return false;
		}
		if (cell.IsUnderBridge && cell.IsBridgeTraversable) {
			if (cell.BridgeFlag.Occupy.Building) {
				return false;
			}
			CellClass const * deck = cell.IsBridgeDeck ? &cell : cell.BridgeDeckCell;
			if (deck != nullptr && (deck->Is_Overlay_Rail_Bridge()
				|| Overlay_Is_Elevated_Rail(deck->Overlay)
				|| (deck->Overlay >= OVERLAY_TRAIN_01 && deck->Overlay <= OVERLAY_TRAIN_12))) {
				return false;
			}
			return true;
		}
		return false;
	}

	bool Is_Low_Road_Bridge(CellClass const & cell)
	{
		if (cell.Is_Overlay_Rail_Bridge()
			|| Overlay_Is_Elevated_Rail(cell.Overlay)
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
			return false;
		}
		if (!Overlay_Is_Any_Low_Bridge(cell.Overlay) || !Overlay_Is_Standing_Low_Bridge(cell.Overlay)) {
			return false;
		}
		return cell.Cell_Building() == nullptr && !cell.Flag.Occupy.Building
			&& cell.Cell_Solid_Terrain() == nullptr && !Has_Wall_Overlay(cell);
	}

	bool Is_Traversable_Road_Bridge(CellClass const & cell)
	{
		return Is_High_Road_Bridge(cell) || Is_Low_Road_Bridge(cell);
	}

	bool Is_Ground_Rail_Cell(CellClass const & cell)
	{
		if (cell.Is_Overlay_Rail_Bridge() || Overlay_Is_Elevated_Rail(cell.Overlay)) {
			return false;
		}
		return cell.Land_Type() == LAND_RAILROAD
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12);
	}

	bool Is_Road_Tunnel_Cell(Cell const & where)
	{
		if (!Cell_In_Play(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		if (cell.Land_Type() != LAND_TUNNEL || cell.Tube < TUBE_FIRST || cell.Tube >= Tubes.Count()) {
			return false;
		}
		if (cell.Is_Overlay_Rail_Bridge() || Overlay_Is_Elevated_Rail(cell.Overlay)
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
			return false;
		}
		int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
		if (further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS
			|| further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
			|| further == HalfCliff::FURTHER_ERAIL_TUNA_MAX
			|| further == HalfCliff::FURTHER_ERAIL_TUNB_MAX
			|| further == HalfCliff::FURTHER_ERAIL_TUNC_MAX
			|| further == HalfCliff::FURTHER_ERAIL_TUNA_HALF
			|| further == HalfCliff::FURTHER_ERAIL_TUNB_HALF
			|| further == HalfCliff::FURTHER_ERAIL_TUNC_HALF
			|| further == HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX
			|| further == HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF) {
			return false;
		}
		if (further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || further == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS) {
			return true;
		}
		// Stock tunnel mouth: accept as road tunnel only when adjacent to a road tile (and not rails).
		static constexpr int DX4[4] = { 0, 1, 0, -1 };
		static constexpr int DY4[4] = { -1, 0, 1, 0 };
		bool adj_road = false;
		for (int d = 0; d < 4; ++d) {
			Cell const nb(static_cast<short>(where.X + DX4[d]), static_cast<short>(where.Y + DY4[d]));
			if (!Cell_In_Play(nb)) continue;
			if (Is_Ground_Rail_Cell(Map[nb])) return false;
			if (Is_Road_Tile(Map[nb])) adj_road = true;
		}
		return adj_road;
	}

	bool Is_Ground_Rail_Crossing(Cell const & where)
	{
		if (!Cell_In_Play(where)) {
			return false;
		}
		auto is_rail = [](int x, int y) -> bool {
			Cell const c(static_cast<short>(x), static_cast<short>(y));
			return Cell_In_Play(c) && Is_Ground_Rail_Cell(Map[c]);
		};
		auto is_road_end = [](int x, int y) -> bool {
			Cell const c(static_cast<short>(x), static_cast<short>(y));
			if (!Cell_In_Play(c)) return false;
			CellClass const & cell = Map[c];
			return Is_Road_Tile(cell) || Is_Traversable_Road_Bridge(cell);
		};
		return Is_Multi_Track_Crossing_Cell(where.X, where.Y, is_rail, is_road_end);
	}

	bool Is_Drivable_Road_Cell_Impl(Cell const & where, bool allow_bridge, bool require_bridge)
	{
		if (!Cell_In_Play(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		bool const high_bridge = Is_High_Road_Bridge(cell);
		bool const low_bridge = Is_Low_Road_Bridge(cell);
		if (require_bridge) {
			return high_bridge || low_bridge;
		}
		if (allow_bridge && high_bridge) {
			return true;
		}
		if (low_bridge) {
			return true;
		}
		// G-03: reject buildings, Occupy.Building, IsWall, solid terrain, PASSABLE_NO/BLOCKED, and steep craters (Ramp > RAMP_SOUTH).
		if (!Is_Ground_Road_Cell_Clear(
			cell.Cell_Building() != nullptr,
			cell.Flag.Occupy.Building != 0,
			Has_Wall_Overlay(cell),
			cell.Cell_Solid_Terrain() != nullptr,
			cell.Passability == PASSABLE_NO || cell.Passability == PASSABLE_BLOCKED,
			static_cast<int>(cell.Ramp),
			static_cast<int>(RAMP_SOUTH))) {
			return false;
		}
		bool const rail_xng = Is_Ground_Rail_Crossing(where);
		bool const road_tun = Is_Road_Tunnel_Cell(where);
		if ((!rail_xng && !road_tun && !Is_Road_Tile(cell))
			|| cell.Land_Type() == LAND_WATER
			|| cell.Land_Type() == LAND_ROCK
			|| (cell.Land_Type() == LAND_RAILROAD && !rail_xng)
			|| cell.Land_Type() == LAND_ICE
			|| cell.Is_Tile_Water()
			|| cell.Is_Tile_Cliff()
			|| cell.Is_Tile_Swamp()
			|| cell.Is_Overlay_Rail_Bridge()
			|| (!rail_xng && cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
			return false;
		}
		if (cell.Overlay != OVERLAY_NONE && !rail_xng && !road_tun) {
			if (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS
				|| cell.Overlay == OVERLAY_VEINHOLE
				|| cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
				return false;
			}
		}
		return true;
	}

	RoadTileKind Classify_Road_Tile_LHT(CellClass const & cell, uint8_t & out_subtile)
	{
		out_subtile = cell.SubTile;
		int const set = IsometricTileTypeClass::Further_Set(cell.ITType);
		if (set == HalfCliff::FURTHER_WIDE_ROADS) {
			int const piece = static_cast<int>(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile;
			if (piece == 0) return RoadTileKind::Nrd2EW;
			if (piece == 1) return RoadTileKind::Nrd2NS;
			if (piece >= 2 && piece <= 14) return RoadTileKind::Nrd2Junction;
			return RoadTileKind::Generic;
		}
		if (set == HalfCliff::FURTHER_WIDE_CROSSWALKS) {
			int const piece = static_cast<int>(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile;
			bool const along_x = (piece <= 1 || piece == 4 || piece == 6 || piece == 7);
			return along_x ? RoadTileKind::Nrd2EW : RoadTileKind::Nrd2NS;
		}
		if (set == HalfCliff::FURTHER_SMALL_BRIDGES) {
			int const piece = static_cast<int>(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile;
			return Classify_Small_Bridge_LHT(piece, cell.SubTile, out_subtile);
		}
		if (set == HalfCliff::FURTHER_NARROW_ROADS) {
			int const piece = static_cast<int>(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile;
			if (piece == 0) return RoadTileKind::Nrd1EW;
			if (piece == 1) return RoadTileKind::Nrd1NS;
			return RoadTileKind::Generic;
		}
		if (set == HalfCliff::FURTHER_NARROW_CROSSWALKS) {
			int const piece = static_cast<int>(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile;
			bool const along_x = (piece <= 1 || piece == 4 || piece == 6 || piece == 7);
			return along_x ? RoadTileKind::Nrd1EW : RoadTileKind::Nrd1NS;
		}
		if (IsometricTileTypeClass::PavedRoads != ISOTILE_INVALID) {
			int const piece = static_cast<int>(cell.ITType) - static_cast<int>(IsometricTileTypeClass::PavedRoads);
			if (piece == 0) {
				if (cell.SubTile == 0) { out_subtile = 0u; return RoadTileKind::Nrd2EW; }
				if (cell.SubTile == 2) { out_subtile = 1u; return RoadTileKind::Nrd2EW; }
				return RoadTileKind::Generic;
			}
			if (piece == 1) {
				if (cell.SubTile == 0) { out_subtile = 0u; return RoadTileKind::Nrd2NS; }
				if (cell.SubTile == 2) { out_subtile = 1u; return RoadTileKind::Nrd2NS; }
				return RoadTileKind::Generic;
			}
			if (piece == 2 && cell.SubTile < 9) {
				return RoadTileKind::Paved3x3;
			}
		}
		return RoadTileKind::Generic;
	}

	bool Is_Narrow_Road_Cell(Cell const & c, bool & out_is_ns)
	{
		out_is_ns = false;
		if (!Cell_In_Play(c)) return false;
		uint8_t sub = 0u;
		RoadTileKind const k = Classify_Road_Tile_LHT(Map[c], sub);
		if (k == RoadTileKind::Nrd1EW) { out_is_ns = false; return true; }
		if (k == RoadTileKind::Nrd1NS) { out_is_ns = true; return true; }
		return false;
	}

	bool Is_Junction_Road_Cell(Cell const & c)
	{
		if (!Cell_In_Play(c)) return false;
		uint8_t sub = 0u;
		RoadTileKind const k = Classify_Road_Tile_LHT(Map[c], sub);
		return k == RoadTileKind::Nrd2Junction || k == RoadTileKind::Paved3x3;
	}

	bool Is_Drivable_Road_Cell(Cell const & where)
	{
		return Is_Drivable_Road_Cell_Impl(where, true, false);
	}

	bool Is_Urban_Pave_Tile(CellClass const & cell)
	{
		return cell.Is_Tile_Pavement()
			|| cell.Is_Tile_Misc_Pavement()
			|| cell.Is_Tile_Footpath();
	}

	UnitClass * Find_Unit_By_ID(int32_t id)
	{
		if (id < 0) {
			return nullptr;
		}
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * u = Units[i];
			if (u != nullptr && u->IsActive && !u->IsInLimbo && u->Strength > 0 && u->Fetch_ID() == id) {
				return u;
			}
		}
		return nullptr;
	}

	BuildingClass * Find_Building_By_ID(int32_t id)
	{
		if (id < 0) {
			return nullptr;
		}
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass * b = Buildings[i];
			if (b != nullptr && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->Fetch_ID() == id) {
				return b;
			}
		}
		return nullptr;
	}

	bool Is_Tokyo(void)
	{
		return Scen != nullptr && (IonStormClass::Sim_Env() == Atmosphere::ENV_TOKYO || Scen->Theater == THEATER_TOKYO);
	}

	bool Is_Eligible_Match(CrowdMath::ModeOverride mode)
	{
		if (Debug_Map || !RuleGate::Urban_Road_Traffic() || Session.IsWDT) {
			return false;
		}
		UrbanDirectorMath::ScenarioOverrides const & ovr = UrbanDirector::Scenario_Overrides();
		if (ovr.Enabled == UrbanDirectorMath::EnabledOverride::No
			|| ovr.RoadEnabled == UrbanDirectorMath::EnabledOverride::No) {
			return false;
		}
		if (ovr.RoadEnabled == UrbanDirectorMath::EnabledOverride::Yes) {
			return Is_Tokyo() || ovr.Enabled == UrbanDirectorMath::EnabledOverride::Yes;
		}
		if (mode == CrowdMath::MODE_NONE || !Is_Tokyo()) {
			return false;
		}
		if (Session.Type == GAME_NORMAL) {
			return mode == CrowdMath::MODE_RICH || mode == CrowdMath::MODE_SPARSE
				|| ovr.Enabled == UrbanDirectorMath::EnabledOverride::Yes;
		}
		return Session.Options.UrbanCivilians;
	}

	bool Responders_Allowed(void)
	{
		return UrbanDirector::Scenario_Overrides().RespondersEnabled != 0;
	}

	SimCrowdMath::SimRole Sim_Role_For_Vehicle(VehicleRole role)
	{
		switch (role) {
			case ROLE_POLICE: return SimCrowdMath::SROLE_POLICE;
			case ROLE_FIRE: return SimCrowdMath::SROLE_FIREFIGHTER;
			case ROLE_AMBULANCE: return SimCrowdMath::SROLE_PARAMEDIC;
			case ROLE_SWEEPER:
			case ROLE_RECOVERY: return SimCrowdMath::SROLE_MAINTENANCE;
			default: return SimCrowdMath::SROLE_CIVILIAN;
		}
	}

	void Activate_Slot_Cordon(VehicleSlot & slot, Cell const & at)
	{
		if (slot.Role != ROLE_POLICE) {
			return;
		}
		if (slot.CordonSectorActive == 0u) {
			UrbanDirector::Set_Sector_Cordon(at);
			slot.CordonSectorActive = 1u;
			slot.CordonCellX = static_cast<int16_t>(at.X);
			slot.CordonCellY = static_cast<int16_t>(at.Y);
		}
		if (slot.CordonFenceID == 0u) {
			slot.CordonFenceID = UrbanDirector::Add_Dynamic_Fence(
				UrbanGeofence::GF_POLICE_CORDON,
				at,
				CORDON_AVOID_CELLS,
				CORDON_AVOID_CELLS,
				600u,
				UrbanGeofence::AGENT_ALL_CIV,
				false);
		}
	}

	void Clear_Slot_Cordon(VehicleSlot & slot)
	{
		if (slot.CordonSectorActive != 0u) {
			UrbanDirector::Clear_Sector_Cordon(Cell(slot.CordonCellX, slot.CordonCellY));
			slot.CordonSectorActive = 0u;
		}
		if (slot.CordonFenceID != 0u) {
			UrbanDirector::Remove_Dynamic_Fence(slot.CordonFenceID);
			slot.CordonFenceID = 0u;
		}
	}

	void Recall_Slot_Crew(VehicleSlot & slot, Coord const & pos, bool destroyed)
	{
		Clear_Slot_Cordon(slot);
		if ((slot.Flags & VFLAG_CREW_DEPLOYED) != 0u && slot.UnitID >= 0) {
			SimCrowd::Recall_Responder_Crew(slot.UnitID, pos, destroyed);
			slot.Flags &= static_cast<uint8_t>(~VFLAG_CREW_DEPLOYED);
		}
	}

	bool Near_Transit_Curb(int cx, int cy)
	{
		for (int32_t packed : _Grid.BusStops) {
			int const bx = packed >> 16;
			int const by = packed & 0xFFFF;
			if (Chebyshev_Cells(cx, cy, bx, by) <= 2) {
				return true;
			}
		}
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if ((p.Flags & PFLAG_VALID) == 0u) {
				continue;
			}
			if ((p.Flags & (PFLAG_TRANSIT_HUB | PFLAG_GARAGE)) != 0u && Chebyshev_Cells(cx, cy, p.CellX, p.CellY) <= 3) {
				return true;
			}
		}
		return false;
	}

	// A junction, its zebras and the place before them are each next to one of its lights.
	bool Is_Beside_Signal(Cell const & at)
	{
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				Cell const cell(at.X + dx, at.Y + dy);
				if (!Map.Is_Valid(cell)) {
					continue;
				}
				TerrainClass const * const thing = Map[cell].Cell_Terrain();
				if (thing != nullptr && thing->Class != nullptr && thing->Class->Has_Traffic_Signal()) {
					return true;
				}
			}
		}
		return false;
	}

	bool Find_Adjacent_Road_For_Building(BuildingClass const * b, int & out_x, int & out_y)
	{
		if (b == nullptr || b->Class == nullptr) {
			return false;
		}
		Cell const origin = b->Get_Cell();
		int const bw = std::max(1, static_cast<int>(b->Class->Width()));
		int const bh = std::max(1, static_cast<int>(b->Class->Height()));
		int nearest = 3;
		for (int dy = -2; dy <= bh + 1; ++dy) {
			for (int dx = -2; dx <= bw + 1; ++dx) {
				if (dx >= 0 && dx < bw && dy >= 0 && dy < bh) {
					continue;
				}
				int const cx = static_cast<int>(origin.X) + dx;
				int const cy = static_cast<int>(origin.Y) + dy;
				int const distance = std::abs(dx - std::clamp(dx, 0, bw - 1)) + std::abs(dy - std::clamp(dy, 0, bh - 1));
				if (distance < nearest && (Grid_At(cx, cy) & RCELL_ROAD) && Map.In_Local_Radar(Cell(cx, cy), false)
					&& ((Grid_At(cx - 1, cy) | Grid_At(cx + 1, cy) | Grid_At(cx, cy - 1) | Grid_At(cx, cy + 1)) & RCELL_ROAD)) {
					out_x = cx;
					out_y = cy;
					nearest = distance;
				}
			}
		}
		return nearest < 3;
	}

	uint8_t Heading_Along_Road(int cx, int cy)
	{
		static int const DX4[4] = { 1, 0, -1, 0 };
		static int const DY4[4] = { 0, 1, 0, -1 };
		for (int d = 0; d < 4; ++d) {
			if ((Grid_At(cx + DX4[d], cy + DY4[d]) & RCELL_ROAD) != 0u) {
				return static_cast<uint8_t>((2 + d * 2) & 7);
			}
		}
		return 2u;
	}

	void Rebuild_Road_Grid(bool populate_portals)
	{
		_Grid = RoadGrid();
		if (Scen == nullptr) {
			return;
		}
		Rect const & area = Map.MapRect;
		_Grid.X0 = std::max(0, area.X);
		_Grid.Y0 = std::max(0, area.Y);
		_Grid.W = std::max(0, std::min(MAP_CELL_W, area.X + area.Width) - _Grid.X0);
		_Grid.H = std::max(0, std::min(MAP_CELL_H, area.Y + area.Height) - _Grid.Y0);
		if (_Grid.W <= 0 || _Grid.H <= 0) {
			return;
		}
		_Grid.Flags.assign(static_cast<size_t>(_Grid.W) * static_cast<size_t>(_Grid.H), RCELL_NONE);

		uint16_t road_count = 0u;
		std::vector<int32_t> candidate_roads;
		candidate_roads.reserve(1024);

		for (int y = 0; y < _Grid.H; ++y) {
			for (int x = 0; x < _Grid.W; ++x) {
				Cell const where(_Grid.X0 + x, _Grid.Y0 + y);
				if (!Cell_In_Play(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(x);
				if (Is_Drivable_Road_Cell(where) || Is_Traversable_Road_Bridge(cell)) {
					_Grid.Flags[idx] = RCELL_ROAD;
					if (road_count < 60000u) {
						++road_count;
					}
					candidate_roads.push_back((static_cast<int32_t>(where.X) << 16) | (static_cast<int32_t>(where.Y) & 0xFFFF));
				} else if (Is_Urban_Pave_Tile(cell) && cell.Cell_Building() == nullptr) {
					_Grid.Flags[idx] = RCELL_PAVE;
				}
			}
		}
		_Grid.Built = true;
		_Search.Resize_For_Grid(_Grid.Flags.size());

		// Discover drivable road Tubes (D4: excludes rail tunnels) so Road_Leg can traverse road tunnels seamlessly.
		_Grid.RoadTubes.clear();
		for (int ti = 0; ti < Tubes.Count(); ++ti) {
			TubeClass const * tube = Tubes[ti];
			if (tube == nullptr || !tube->Fits_Map() || tube->Count <= 0) {
				continue;
			}
			if (!Is_Road_Tunnel_Cell(tube->Enter)) {
				continue;
			}
			if (!Is_Road_Tunnel_Cell(tube->Exit) && !Is_Drivable_Road_Cell_Impl(tube->Exit, false, false)) {
				continue;
			}
			RoadTubeEdge edge;
			edge.Enter = tube->Enter;
			edge.Exit = tube->Exit;
			edge.TubeIndex = ti;
			edge.Cost = std::clamp(tube->Count, 2, 24);
			_Grid.RoadTubes.push_back(edge);
		}

		// Discover road cells adjacent to Tokyo bus shelters (TKYBUS01..06) for shuttle/taxi curb snapping.
		_Grid.BusStops.clear();
		for (int ti = 0; ti < Terrains.Count(); ++ti) {
			TerrainClass const * t = Terrains[ti];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr) {
				continue;
			}
			if (!CrowdMath::Starts_With_NoCase(t->Class->IniName, "TKYBUS")) {
				continue;
			}
			Cell const tc = t->Get_Cell();
			int best_x = -1, best_y = -1, best_d = 99;
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					int const cx = tc.X + dx;
					int const cy = tc.Y + dy;
					int const d = std::abs(dx) + std::abs(dy);
					if (d < best_d && (Grid_At(cx, cy) & RCELL_ROAD) != 0u && Map.In_Local_Radar(Cell(cx, cy), false)) {
						best_d = d;
						best_x = cx;
						best_y = cy;
					}
				}
			}
			if (best_x >= 0) {
				int32_t const packed = (static_cast<int32_t>(best_x) << 16) | (static_cast<int32_t>(best_y) & 0xFFFF);
				if (std::find(_Grid.BusStops.begin(), _Grid.BusStops.end(), packed) == _Grid.BusStops.end()) {
					_Grid.BusStops.push_back(packed);
				}
			}
		}

		if (!populate_portals) {
			return;
		}

		_State.RoadCellCount = road_count;
		_State.PortalCount = 0u;
		_State.WaypointCount = 0u;
		_State.UrbanHubCount = 0u;

		// Pass 1: Register dedicated municipal emergency stations first (Police Koban, Fire Station, Hospitals)
		// so they are never crowded out of MAX_ROAD_PORTALS by generic garages.
		for (int pass = 0; pass < 3; ++pass) {
			for (int i = 0; i < Buildings.Count(); ++i) {
				BuildingClass const * b = Buildings[i];
				if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
					continue;
				}
				if (pass == 0) {
					bool comm = false;
					bool subway = false;
					uint16_t const hub = CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway);
					if (hub > 0u && _State.UrbanHubCount < 1000u) {
						++_State.UrbanHubCount;
					}
				}
				if (_State.PortalCount >= MAX_ROAD_PORTALS) {
					continue;
				}
				if (Scen->Theater != THEATER_TOKYO && CrowdMath::Starts_With_NoCase(b->Class->IniName, "TK")) {
					continue;
				}
				uint8_t const sflag = Classify_Station_Flag(b->Class->IniName, b->Class->IsHospital);
				bool const is_emergency_station = (sflag & (PFLAG_POLICE_STATION | PFLAG_FIRE_STATION | PFLAG_HOSPITAL)) != 0u;
				if (is_emergency_station && _State.PortalCount >= MAX_STATION_PORTALS) {
					continue;
				}
				int const priority = is_emergency_station ? 0 : (sflag == PFLAG_GARAGE ? 1 : 2);
				if (sflag == PFLAG_NONE || pass != priority) {
					continue;
				}
				int road_x = -1;
				int road_y = -1;
				if (!Find_Adjacent_Road_For_Building(b, road_x, road_y)) {
					continue;
				}
				// Transit stops and emergency stations cannot displace a nearby garage.
				int const min_sep = is_emergency_station ? 3 : 10;
				bool too_close = false;
				for (uint16_t p = 0u; p < _State.PortalCount; ++p) {
					if ((_State.Portals[p].Flags & sflag)
						&& Manhattan_Cells(_State.Portals[p].CellX, _State.Portals[p].CellY, road_x, road_y) < min_sep) {
						too_close = true;
						break;
					}
				}
				if (!too_close) {
					RoadPortal & pt = _State.Portals[_State.PortalCount++];
					pt.CellX = static_cast<int16_t>(road_x);
					pt.CellY = static_cast<int16_t>(road_y);
					pt.BuildingID = b->Fetch_ID();
					pt.Heading = Heading_Along_Road(road_x, road_y);
					pt.Flags = static_cast<uint8_t>(sflag | PFLAG_VALID);
				}
			}
		}

		// Pass 2: Map-edge road entry/exit portals (last playable road cell).
		for (int32_t packed : candidate_roads) {
			if (_State.PortalCount >= MAX_ROAD_PORTALS) {
				break;
			}
			int const cx = packed >> 16;
			int const cy = packed & 0xFFFF;
			Cell const c(cx, cy);
			if (!Map.In_Local_Radar(c, false)) {
				continue;
			}
			static int const DX4[4] = { 0, 1, 0, -1 };
			static int const DY4[4] = { -1, 0, 1, 0 };
			static uint8_t const INWARD_H[4] = { 4u, 6u, 0u, 2u };
			int edge_dir = -1;
			for (int d = 0; d < 4; ++d) {
				Cell const out_c(cx + DX4[d], cy + DY4[d]);
				if ((!Cell_In_Play(out_c) || !Map.In_Local_Radar(out_c, false))
					&& (Grid_At(cx - DX4[d], cy - DY4[d]) & RCELL_ROAD) != 0u) {
					edge_dir = d;
					break;
				}
			}
			if (edge_dir < 0) {
				continue;
			}
			bool too_close = false;
			for (uint16_t p = 0u; p < _State.PortalCount; ++p) {
				if ((_State.Portals[p].Flags & PFLAG_EDGE)
					&& Manhattan_Cells(_State.Portals[p].CellX, _State.Portals[p].CellY, cx, cy) < 12) {
					too_close = true;
					break;
				}
			}
			if (!too_close) {
				RoadPortal & pt = _State.Portals[_State.PortalCount++];
				pt.CellX = static_cast<int16_t>(cx);
				pt.CellY = static_cast<int16_t>(cy);
				pt.BuildingID = -1;
				pt.Heading = INWARD_H[edge_dir];
				pt.Flags = PFLAG_EDGE | PFLAG_VALID;
			}
		}

		// Pass 3: Sample urban road waypoints along arteries & intersections.
		if (!candidate_roads.empty()) {
			size_t const step = std::max<size_t>(1u, candidate_roads.size() / static_cast<size_t>(MAX_ROAD_WAYPOINTS));
			for (size_t i = 0; i < candidate_roads.size() && _State.WaypointCount < MAX_ROAD_WAYPOINTS; i += step) {
				int32_t const packed = candidate_roads[i];
				int const cx = packed >> 16;
				int const cy = packed & 0xFFFF;
				Cell const c(cx, cy);
				if (!Map.In_Local_Radar(c, false)) {
					continue;
				}
				int road_nb = 0;
				if ((Grid_At(cx + 1, cy) & RCELL_ROAD) != 0u) ++road_nb;
				if ((Grid_At(cx - 1, cy) & RCELL_ROAD) != 0u) ++road_nb;
				if ((Grid_At(cx, cy + 1) & RCELL_ROAD) != 0u) ++road_nb;
				if ((Grid_At(cx, cy - 1) & RCELL_ROAD) != 0u) ++road_nb;
				if (road_nb < 2) {
					continue;
				}
				_State.Waypoints[_State.WaypointCount++] = packed;
			}
		}
	}

	void Refresh_Station_Portals(void)
	{
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal & p = _State.Portals[i];
			if ((p.Flags & PFLAG_VALID) == 0u || p.BuildingID < 0) {
				continue;
			}
			BuildingClass const * b = Find_Building_By_ID(p.BuildingID);
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr
				|| ((p.Flags & PFLAG_GARAGE) && !(Classify_Station_Flag(b->Class->IniName, b->Class->IsHospital) & PFLAG_GARAGE))) {
				bool const was_emergency = (p.Flags & (PFLAG_POLICE_STATION | PFLAG_FIRE_STATION | PFLAG_HOSPITAL)) != 0u;
				p.Flags &= static_cast<uint8_t>(~PFLAG_VALID);
				if (was_emergency) {
					++_State.StationsDestroyed;
					Coord c(static_cast<int>(p.CellX) * LEPTONS_PER_CELL + 128,
						static_cast<int>(p.CellY) * LEPTONS_PER_CELL + 128, 0);
					c.Z = Map.Get_Height_GL(c);
					_LastStationLossCoord = c;
					_HasLastStationLossCoord = true;
				}
			}
		}
	}

	bool Has_Intact_Station_For_Role(VehicleRole role)
	{
		uint8_t const want = Station_Flag_For_Role(role);
		if (want == PFLAG_NONE) {
			return true;
		}
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if ((p.Flags & PFLAG_VALID) != 0u && (p.Flags & want) != 0u) {
				return true;
			}
		}
		return false;
	}

	bool Is_Portal_Clear_Of_Combat(int cx, int cy, bool allow_responder = false)
	{
		Cell const c(cx, cy);
		if (!Is_Drivable_Road_Cell(c) || Has_Visible_Solid_Occupier(c)) {
			return false;
		}
		if (!allow_responder) {
			UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(c);
			if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_NO_SPAWN
				| UrbanGeofence::GF_MAP_NO_SPAWN | UrbanGeofence::GF_HARD_CIV_EXCLUDE
				| UrbanGeofence::GF_MAP_EXCLUDE | UrbanGeofence::GF_CROSSING_LOCK)) != 0u) {
				return false;
			}
			if (UrbanDirector::Sector_At(c).CombatHeat >= 220u) {
				return false;
			}
		}
		HouseClass const * neutral = Neutral_House();
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0) {
				continue;
			}
			// Rule S1: Absolute Stealth Blindness — cloaked/stealthed military units never suppress portals.
			if (u->House != neutral && Is_Stealthed_Techno(u)) {
				continue;
			}
			Cell const uc = u->Get_Cell();
			int const d = Chebyshev_Cells(cx, cy, uc.X, uc.Y);
			if (d <= 2) {
				return false;
			}
			if (u->House != neutral && d < COMBAT_SPAWN_EXCLUSION_CELLS && u->TarCom != nullptr) {
				return false;
			}
		}
		return true;
	}

	bool Find_Nearest_Drivable_Cell(int cx, int cy, int max_radius, Cell & out_cell)
	{
		for (int r = 0; r <= max_radius; ++r) {
			for (int dy = -r; dy <= r; ++dy) {
				for (int dx = -r; dx <= r; ++dx) {
					if (std::abs(dx) != r && std::abs(dy) != r) {
						continue;
					}
					Cell const c(cx + dx, cy + dy);
					if (!Is_Drivable_Road_Cell(c) || !Map.In_Local_Radar(c, false)) {
						continue;
					}
					if ((Grid_At(c.X, c.Y) & RCELL_ROAD) == 0u && !Is_Traversable_Road_Bridge(Map[c])) {
						continue;
					}
					if (Has_Visible_Solid_Occupier(c)) {
						continue;
					}
					out_cell = c;
					return true;
				}
			}
		}
		return false;
	}

	constexpr int ROAD_DX[] = {0, 1, 0, -1};
	constexpr int ROAD_DY[] = {-1, 0, 1, 0};
	constexpr int LEG_CELLS = 14;
	constexpr int OFFROAD_RECOVERY_RADIUS_CELLS = 3;
	constexpr uint8_t MAX_AMBIENT_STRANDED_RETRIES = 3u;
	constexpr uint8_t VFLAG_STRANDED_SHIFT = 4u;
	constexpr uint8_t VFLAG_STRANDED_MASK = 0x70u;

	uint8_t Get_Stranded_Retries(VehicleSlot const & slot)
	{
		return static_cast<uint8_t>((slot.Flags & VFLAG_STRANDED_MASK) >> VFLAG_STRANDED_SHIFT);
	}

	void Set_Stranded_Retries(VehicleSlot & slot, uint8_t retries)
	{
		uint8_t const clamped = static_cast<uint8_t>(std::min<uint8_t>(retries, 7u));
		slot.Flags = static_cast<uint8_t>((slot.Flags & ~VFLAG_STRANDED_MASK) | (clamped << VFLAG_STRANDED_SHIFT));
	}

	bool In_Road_Grid(Cell const & c)
	{
		return _Grid.Built && c.X >= _Grid.X0 && c.Y >= _Grid.Y0
			&& c.X < _Grid.X0 + _Grid.W && c.Y < _Grid.Y0 + _Grid.H;
	}

	int Cell_Layer_Height(Cell const & c, bool on_bridge)
	{
		if (!Cell_In_Play(c)) {
			return 0;
		}
		CellClass const & cell = Map[c];
		return on_bridge
			? (static_cast<int>(cell.Height) + cell.Bridge_Height_Levels())
			: static_cast<int>(cell.Height);
	}

	bool Road_Node_Layer(Cell const & c, bool on_bridge)
	{
		if (!Cell_In_Play(c) || !Map.In_Local_Radar(c, false)) {
			return false;
		}
		if (on_bridge) {
			return Is_High_Road_Bridge(Map[c]);
		}
		return ((Grid_At(c.X, c.Y) & RCELL_ROAD) != 0u || Is_Low_Road_Bridge(Map[c]) || Is_Road_Tunnel_Cell(c))
			&& Is_Drivable_Road_Cell_Impl(c, false, false);
	}

	bool Road_Node(Cell const & c)
	{
		return Road_Node_Layer(c, false) || Road_Node_Layer(c, true);
	}

	bool Same_Road_Island(Cell const & a, Cell const & b)
	{
		if (UrbanDirector::Get_Capability() != UrbanDirectorMath::Capability::FullUrban) {
			return true;
		}
		uint16_t const ia = UrbanDirector::Road_Island(a);
		uint16_t const ib = UrbanDirector::Road_Island(b);
		if (ia == 0u || ib == 0u) {
			// Road tunnel mouths (LAND_TUNNEL) are not tagged in RoadIslands; allow them to check tubes/Dijkstra.
			return Is_Road_Tunnel_Cell(a) || Is_Road_Tunnel_Cell(b);
		}
		if (ia == ib) {
			return true;
		}
		if (_Grid.RoadTubes.empty()) {
			return false;
		}
		// Check whether a discovered road tube links islands ia and ib via adjacent road cells.
		auto tube_side_island = [](Cell const & mouth) -> uint16_t {
			uint16_t isl = UrbanDirector::Road_Island(mouth);
			if (isl != 0u) return isl;
			for (int d = 0; d < 4; ++d) {
				Cell const nb(static_cast<short>(mouth.X + ROAD_DX[d]), static_cast<short>(mouth.Y + ROAD_DY[d]));
				isl = UrbanDirector::Road_Island(nb);
				if (isl != 0u) return isl;
			}
			return 0u;
		};
		for (RoadTubeEdge const & e : _Grid.RoadTubes) {
			uint16_t const ie = tube_side_island(e.Enter);
			uint16_t const ix = tube_side_island(e.Exit);
			if ((ie == ia && ix == ib) || (ie == ib && ix == ia)) {
				return true;
			}
		}
		return false;
	}

	bool Is_Unit_Slot_Responder(int unit_id)
	{
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			if (_State.Slots[i].Phase != VPHASE_INACTIVE && _State.Slots[i].UnitID == unit_id) {
				return true;
			}
		}
		return false;
	}

	void Tick_Narrow_Reservations(void)
	{
		for (NarrowSegmentReservation & res : _State.NarrowReservations) {
			if (res.Active == 0u) continue;
			if (res.HoldTicks > 0u) {
				--res.HoldTicks;
			}
			if (res.HoldTicks == 0u || Find_Unit_By_ID(res.OwnerUnitID) == nullptr) {
				res = NarrowSegmentReservation();
			}
		}
	}

	void Release_Narrow_Reservation(int unit_id)
	{
		for (NarrowSegmentReservation & res : _State.NarrowReservations) {
			if (res.Active != 0u && res.OwnerUnitID == unit_id) {
				res = NarrowSegmentReservation();
			}
		}
	}

	// Checks for an opposing NRD1 NarrowSegment reservation; claims/refreshes reservation when clear.
	bool Check_Or_Claim_Narrow_Segment(UnitClass const * u, VehicleSlot const & slot, Cell const & at, int step_dx, int step_dy)
	{
		if ((step_dx == 0 && step_dy == 0) || u == nullptr) {
			return false;
		}
		bool seg_ns = false;
		if (!Is_Narrow_Road_Cell(at, seg_ns)) {
			Cell const next(static_cast<short>(at.X + step_dx), static_cast<short>(at.Y + step_dy));
			if (!Is_Narrow_Road_Cell(next, seg_ns)) {
				return false;
			}
		}
		int const axis_coord = seg_ns ? at.X : at.Y;
		int const pos_along = seg_ns ? at.Y : at.X;
		int const dir_sign = seg_ns ? (step_dy > 0 ? 1 : (step_dy < 0 ? -1 : 0))
			: (step_dx > 0 ? 1 : (step_dx < 0 ? -1 : 0));
		if (dir_sign == 0) {
			return false;
		}
		bool const is_resp = (slot.Role != ROLE_AMBIENT);
		int const uid = slot.UnitID;

		// Check opposing reservations first.
		for (NarrowSegmentReservation const & res : _State.NarrowReservations) {
			if (res.Active == 0u) continue;
			bool const owner_resp = Is_Unit_Slot_Responder(res.OwnerUnitID);
			if (Narrow_Segment_Should_Backoff(res, uid, is_resp, owner_resp, seg_ns, axis_coord, pos_along, dir_sign)) {
				return true;
			}
		}

		// Measure contiguous NRD1 span (capped at 10 cells) and claim/refresh reservation.
		int span_min = pos_along;
		int span_max = pos_along;
		for (int k = 1; k <= 5; ++k) {
			bool ns2 = false;
			Cell const c(static_cast<short>(seg_ns ? at.X : at.X - k), static_cast<short>(seg_ns ? at.Y - k : at.Y));
			if (Is_Narrow_Road_Cell(c, ns2) && ns2 == seg_ns) span_min = pos_along - k;
			else break;
		}
		for (int k = 1; k <= 5; ++k) {
			bool ns2 = false;
			Cell const c(static_cast<short>(seg_ns ? at.X : at.X + k), static_cast<short>(seg_ns ? at.Y + k : at.Y));
			if (Is_Narrow_Road_Cell(c, ns2) && ns2 == seg_ns) span_max = pos_along + k;
			else break;
		}

		int slot_idx = -1;
		for (int i = 0; i < MAX_NARROW_RESERVATIONS; ++i) {
			if (_State.NarrowReservations[i].Active != 0u && _State.NarrowReservations[i].OwnerUnitID == uid) {
				slot_idx = i;
				break;
			}
			if (slot_idx < 0 && _State.NarrowReservations[i].Active == 0u) {
				slot_idx = i;
			}
		}
		if (slot_idx >= 0) {
			NarrowSegmentReservation & r = _State.NarrowReservations[slot_idx];
			r.OwnerUnitID = uid;
			r.AxisCoord = static_cast<int16_t>(axis_coord);
			r.MinSpan = static_cast<int16_t>(span_min);
			r.MaxSpan = static_cast<int16_t>(span_max);
			r.IsNS = seg_ns ? 1u : 0u;
			r.DirSign = static_cast<int8_t>(dir_sign);
			r.HoldTicks = 30u;
			r.Active = 1u;
		}
		return false;
	}

	int Narrow_Opposing_Edge_Penalty(Cell const & to, int dx, int dy, int unit_id)
	{
		bool seg_ns = false;
		if (!Is_Narrow_Road_Cell(to, seg_ns)) {
			return 0;
		}
		int const axis_coord = seg_ns ? to.X : to.Y;
		int const pos_along = seg_ns ? to.Y : to.X;
		int const dir_sign = seg_ns ? dy : dx;
		if (dir_sign == 0) {
			return 0;
		}
		for (NarrowSegmentReservation const & res : _State.NarrowReservations) {
			if (res.Active == 0u || res.OwnerUnitID == unit_id) continue;
			if ((res.IsNS != 0u) == seg_ns && res.AxisCoord == axis_coord
				&& pos_along >= res.MinSpan && pos_along <= res.MaxSpan
				&& res.DirSign == -dir_sign) {
				return 14;
			}
		}
		return 0;
	}

	bool Is_Cell_Blocked_By_Police_Cordon(int cx, int cy, int & out_cordon_x, int & out_cordon_y)
	{
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			VehicleSlot const & s = _State.Slots[i];
			if (s.Role == ROLE_POLICE && (s.Phase == VPHASE_ON_SCENE || s.Phase == VPHASE_STAGING || s.Phase == VPHASE_RESPONDING)) {
				int const ref_x = s.CordonSectorActive ? s.CordonCellX : s.SceneCellX;
				int const ref_y = s.CordonSectorActive ? s.CordonCellY : s.SceneCellY;
				if (Is_Inside_Cordon(cx, cy, ref_x, ref_y)) {
					out_cordon_x = ref_x;
					out_cordon_y = ref_y;
					return true;
				}
			}
		}
		return false;
	}

	int Compute_Weighted_Road_Edge_Cost(
		Cell const & uc,
		Cell const & nc,
		bool n_bridge,
		int dx,
		int dy,
		uint8_t agent_mask,
		int unit_id)
	{
		CellClass const & from_cell = Map[uc];
		CellClass const & to_cell = Map[nc];

		// Crossing-Clearance Supremacy: stepping off ground rail tracks ALWAYS takes minimum cost.
		if (Is_Ground_Rail_Cell(from_cell) && !Is_Ground_Rail_Cell(to_cell)) {
			return 1;
		}

		int const geo_cost = UrbanDirector::Road_Step_Cost(uc, nc, agent_mask);
		if (geo_cost >= UrbanGeofence::COST_IMPASSABLE) {
			return UrbanGeofence::COST_IMPASSABLE;
		}

		bool const is_resp = (agent_mask & (UrbanGeofence::AGENT_RESPONDER | UrbanGeofence::AGENT_RIOT)) != 0u;
		int cost = 2 + std::min(24, geo_cost);

		// Exact isometric Tokyo LHT lane weights (T-04).
		if (_State.IsUrbanTheater && !n_bridge) {
			uint8_t sub = 0u;
			RoadTileKind const kind = Classify_Road_Tile_LHT(to_cell, sub);
			cost += Tokyo_LHT_Step_Penalty(kind, sub, nc.X, nc.Y, dx, dy);
			cost += Narrow_Opposing_Edge_Penalty(nc, dx, dy, unit_id);
		}

		// Dynamic road penalties: craters/ramps (+4), stationary military columns (+10), police cordons (+16).
		if (!n_bridge && (to_cell.Ramp != RAMP_NONE || to_cell.Smudge != SMUDGE_NONE)) {
			cost += 4;
		}
		HouseClass const * const neutral = Neutral_House();
		for (ObjectClass const * obj = to_cell.Cell_Occupier(n_bridge); obj != nullptr; obj = obj->Next) {
			if (obj->RTTI != RTTI_UNIT || Is_Stealthed_Object(obj)) {
				continue;
			}
			UnitClass const * occ = static_cast<UnitClass const *>(obj);
			if (occ->IsActive && !occ->IsInLimbo && occ->Strength > 0
				&& occ->Fetch_ID() != unit_id && occ->House != neutral) {
				bool const stationary = (occ->Locomotion == nullptr || !occ->Locomotion->Is_Moving());
				if (stationary) {
					cost += 10;
					break;
				}
			}
		}
		if (!is_resp && geo_cost == 0) {
			int cord_x = 0, cord_y = 0;
			if (Is_Cell_Blocked_By_Police_Cordon(nc.X, nc.Y, cord_x, cord_y)) {
				cost += 16;
			}
		}

		return std::clamp(cost, 1, DijkstraScratch::NUM_BUCKETS - 2);
	}

	// Zero-memset generation-stamped 2-layer Dial-bucket weighted Dijkstra (hard budget <= 2/tick, max 256 pops).
	bool Road_Leg_Weighted(
		Cell const & from,
		bool from_bridge,
		Cell const & goal,
		bool goal_bridge,
		uint8_t agent_mask,
		int unit_id,
		Cell & leg,
		bool * out_budget_exhausted = nullptr)
	{
		if (out_budget_exhausted != nullptr) {
			*out_budget_exhausted = false;
		}
		bool const goal_ok = Road_Node_Layer(goal, goal_bridge) || Road_Node_Layer(goal, !goal_bridge);
		if (!goal_ok) {
			return false;
		}
		bool start_bridge = from_bridge;
		if (!Road_Node_Layer(from, start_bridge)) {
			if (Road_Node_Layer(from, !start_bridge)) {
				start_bridge = !start_bridge;
			} else {
				return Find_Nearest_Drivable_Cell(from.X, from.Y, OFFROAD_RECOVERY_RADIUS_CELLS, leg);
			}
		}
		if (from == goal) {
			leg = goal;
			return true;
		}
		if (!In_Road_Grid(from) || !In_Road_Grid(goal)) {
			return false;
		}

		// O(1) RoadIsland pre-rejection (G-02) before consuming any Dijkstra budget.
		bool const island_active = (UrbanDirector::Get_Capability() == UrbanDirectorMath::Capability::FullUrban)
			&& _Grid.RoadTubes.empty()
			&& !Is_Road_Tunnel_Cell(from) && !Is_Road_Tunnel_Cell(goal);
		if (!Same_Road_Island(from, goal)) {
			return false;
		}

		// Fast path for clean collinear straight stretches (zero Dijkstra budget).
		if ((from.X == goal.X || from.Y == goal.Y) && Manhattan_Cells(from.X, from.Y, goal.X, goal.Y) <= LEG_CELLS) {
			int const sdx = std::clamp(goal.X - from.X, -1, 1);
			int const sdy = std::clamp(goal.Y - from.Y, -1, 1);
			Cell step = from;
			bool cur_b = start_bridge;
			int cur_h = Cell_Layer_Height(step, cur_b);
			bool straight_ok = true;
			while (step != goal) {
				Cell const next(static_cast<short>(step.X + sdx), static_cast<short>(step.Y + sdy));
				bool next_b = cur_b;
				if (!Road_Node_Layer(next, next_b) || !Is_Elevation_Step_Valid(cur_h, Cell_Layer_Height(next, next_b))) {
					next_b = !cur_b;
					if (!Road_Node_Layer(next, next_b) || !Is_Elevation_Step_Valid(cur_h, Cell_Layer_Height(next, next_b))) {
						straight_ok = false;
						break;
					}
				}
				int const ecost = Compute_Weighted_Road_Edge_Cost(step, next, next_b, sdx, sdy, agent_mask, unit_id);
				if (ecost >= 10) {
					straight_ok = false;
					break;
				}
				step = next;
				cur_b = next_b;
				cur_h = Cell_Layer_Height(step, cur_b);
			}
			if (straight_ok) {
				leg = goal;
				return true;
			}
		}

		uint16_t const from_isl = island_active ? UrbanDirector::Road_Island(from) : 1u;
		uint16_t const goal_isl = island_active ? UrbanDirector::Road_Island(goal) : 1u;
		if (!Try_Acquire_Dijkstra_Budget(_Search.SearchesThisTick, from_isl, goal_isl, island_active)) {
			if (out_budget_exhausted != nullptr && (!island_active || (from_isl != 0u && from_isl == goal_isl))) {
				*out_budget_exhausted = true;
			}
			return false;
		}

		int const W = _Grid.W;
		int const X0 = _Grid.X0;
		int const Y0 = _Grid.Y0;
		if (_Search.SeenGen.size() != _Grid.Flags.size() * 2u) {
			_Search.Resize_For_Grid(_Grid.Flags.size());
		}

		auto node_of = [W, X0, Y0](int cx, int cy, bool br) -> int {
			return (((cy - Y0) * W + (cx - X0)) << 1) | (br ? 1 : 0);
		};
		auto cell_of = [W, X0, Y0](int node, bool & out_br) -> Cell {
			out_br = (node & 1) != 0;
			int const flat = node >> 1;
			return Cell(static_cast<short>(X0 + (flat % W)), static_cast<short>(Y0 + (flat / W)));
		};

		uint32_t const gen = _Search.Next_Gen();
		for (int b = 0; b < DijkstraScratch::NUM_BUCKETS; ++b) {
			_Search.BucketHead[b] = -1;
		}
		int pool_top = 0;
		auto push_bucket = [&](int node, uint16_t dist) {
			if (pool_top >= DijkstraScratch::POOL_CAP) {
				return;
			}
			int const b = static_cast<int>(dist % static_cast<uint16_t>(DijkstraScratch::NUM_BUCKETS));
			int const e = pool_top++;
			_Search.PoolNode[e] = node;
			_Search.PoolDist[e] = dist;
			_Search.PoolNext[e] = _Search.BucketHead[b];
			_Search.BucketHead[b] = e;
		};

		int const start_node = node_of(from.X, from.Y, start_bridge);
		_Search.SeenGen[static_cast<size_t>(start_node)] = gen;
		_Search.Dist[static_cast<size_t>(start_node)] = 0u;
		_Search.Parent[static_cast<size_t>(start_node)] = -1;
		push_bucket(start_node, 0u);

		int cur_bucket = 0;
		int pops = 0;
		int found_node = -1;
		int best_partial_node = -1;
		int best_partial_score = 0x7FFFFFFF;
		int const start_manh = Manhattan_Cells(from.X, from.Y, goal.X, goal.Y);

		while (pops < MAX_DIJKSTRA_POPS) {
			int entry = -1;
			for (int step = 0; step < DijkstraScratch::NUM_BUCKETS; ++step) {
				int const b = (cur_bucket + step) % DijkstraScratch::NUM_BUCKETS;
				if (_Search.BucketHead[b] >= 0) {
					cur_bucket = b;
					entry = _Search.BucketHead[b];
					_Search.BucketHead[b] = _Search.PoolNext[entry];
					break;
				}
			}
			if (entry < 0) {
				break;
			}
			int const u = _Search.PoolNode[entry];
			uint16_t const u_dist = _Search.PoolDist[entry];
			if (_Search.ClosedGen[static_cast<size_t>(u)] == gen || u_dist != _Search.Dist[static_cast<size_t>(u)]) {
				continue;
			}
			_Search.ClosedGen[static_cast<size_t>(u)] = gen;
			++pops;

			bool u_bridge = false;
			Cell const uc = cell_of(u, u_bridge);
			if (uc == goal && (u_bridge == goal_bridge || !Road_Node_Layer(goal, goal_bridge))) {
				found_node = u;
				break;
			}

			int const rem = Manhattan_Cells(uc.X, uc.Y, goal.X, goal.Y);
			if (u != start_node && rem < start_manh) {
				int const pscore = rem * 4 + static_cast<int>(u_dist);
				if (pscore < best_partial_score) {
					best_partial_score = pscore;
					best_partial_node = u;
				}
			}

			int const hu = Cell_Layer_Height(uc, u_bridge);
			for (int d = 0; d < 4; ++d) {
				Cell const nc(static_cast<short>(uc.X + ROAD_DX[d]), static_cast<short>(uc.Y + ROAD_DY[d]));
				if (!In_Road_Grid(nc)) {
					continue;
				}
				for (int nl = 0; nl < 2; ++nl) {
					bool const n_br = (nl != 0);
					if (!Road_Node_Layer(nc, n_br)) {
						continue;
					}
					int const hv = Cell_Layer_Height(nc, n_br);
					if (!Is_Elevation_Step_Valid(hu, hv)) {
						continue;
					}
					int const v = node_of(nc.X, nc.Y, n_br);
					if (_Search.ClosedGen[static_cast<size_t>(v)] == gen) {
						continue;
					}
					int const ecost = Compute_Weighted_Road_Edge_Cost(uc, nc, n_br, ROAD_DX[d], ROAD_DY[d], agent_mask, unit_id);
					if (ecost >= UrbanGeofence::COST_IMPASSABLE) {
						continue;
					}
					uint32_t const cand_d = static_cast<uint32_t>(u_dist) + static_cast<uint32_t>(ecost);
					if (cand_d >= 65000u) {
						continue;
					}
					uint16_t const nd = static_cast<uint16_t>(cand_d);
					if (_Search.SeenGen[static_cast<size_t>(v)] != gen || nd < _Search.Dist[static_cast<size_t>(v)]) {
						_Search.SeenGen[static_cast<size_t>(v)] = gen;
						_Search.Dist[static_cast<size_t>(v)] = nd;
						_Search.Parent[static_cast<size_t>(v)] = u;
						push_bucket(v, nd);
					}
				}
			}

			// Road tunnel edges (D4): traverse drivable road Tubes when standing at tunnel Enter mouth.
			if (!u_bridge && Map[uc].Tube >= TUBE_FIRST && !_Grid.RoadTubes.empty()) {
				for (RoadTubeEdge const & te : _Grid.RoadTubes) {
					if (te.Enter != uc || !In_Road_Grid(te.Exit)) {
						continue;
					}
					int const v = node_of(te.Exit.X, te.Exit.Y, false);
					if (_Search.ClosedGen[static_cast<size_t>(v)] == gen) {
						continue;
					}
					uint32_t const cand_d = static_cast<uint32_t>(u_dist) + static_cast<uint32_t>(te.Cost);
					if (cand_d >= 65000u) {
						continue;
					}
					uint16_t const nd = static_cast<uint16_t>(cand_d);
					if (_Search.SeenGen[static_cast<size_t>(v)] != gen || nd < _Search.Dist[static_cast<size_t>(v)]) {
						_Search.SeenGen[static_cast<size_t>(v)] = gen;
						_Search.Dist[static_cast<size_t>(v)] = nd;
						_Search.Parent[static_cast<size_t>(v)] = u;
						push_bucket(v, nd);
					}
				}
			}
		}

		int const end_node = (found_node >= 0) ? found_node : best_partial_node;
		if (end_node < 0 || end_node == start_node) {
			return false;
		}

		// Stack-allocated path reconstruction (zero heap churn).
		int32_t chain[MAX_DIJKSTRA_POPS + 4];
		int chain_len = 0;
		for (int cur = end_node; cur >= 0 && chain_len < (MAX_DIJKSTRA_POPS + 4); cur = _Search.Parent[static_cast<size_t>(cur)]) {
			chain[chain_len++] = cur;
			if (cur == start_node) {
				break;
			}
		}
		if (chain_len < 2 || chain[chain_len - 1] != start_node) {
			return false;
		}

		// Reverse chain into forward order: chain[0] = start_node, chain[chain_len - 1] = end_node.
		for (int i = 0; i < chain_len / 2; ++i) {
			std::swap(chain[i], chain[chain_len - 1 - i]);
		}

		bool dummy_br = false;
		Cell const c0 = cell_of(chain[0], dummy_br);
		Cell const c1 = cell_of(chain[1], dummy_br);
		// Immediate road-tube jump: target the tunnel exit so A* enters the mouth cleanly.
		if (Manhattan_Cells(c0.X, c0.Y, c1.X, c1.Y) > 1) {
			leg = c1;
			return true;
		}

		int const step_dx = c1.X - c0.X;
		int const step_dy = c1.Y - c0.Y;
		leg = c1;
		for (int i = 2; i < chain_len; ++i) {
			Cell const prev = cell_of(chain[i - 1], dummy_br);
			Cell const cur = cell_of(chain[i], dummy_br);
			int const md = Manhattan_Cells(prev.X, prev.Y, cur.X, cur.Y);
			if (md > 1) {
				// Tube jump immediately following our straight approach: extend leg to tube Exit.
				leg = cur;
				break;
			}
			if ((cur.X - prev.X) != step_dx || (cur.Y - prev.Y) != step_dy
				|| Manhattan_Cells(c0.X, c0.Y, cur.X, cur.Y) > LEG_CELLS) {
				break;
			}
			leg = cur;
		}
		return true;
	}

	bool Issue_Move_Cell(UnitClass * u, VehicleSlot & slot, int cx, int cy, bool * out_budget_exhausted = nullptr)
	{
		if (u == nullptr || !u->IsActive || u->IsInLimbo || u->CurrentTube >= TUBE_FIRST) {
			return false;
		}
		Cell const cc = u->Get_Cell();
		Cell const goal(static_cast<short>(cx), static_cast<short>(cy));
		uint8_t const agent_mask = (slot.Role == ROLE_AMBIENT)
			? UrbanGeofence::AGENT_CAR_AMBIENT
			: UrbanGeofence::AGENT_RESPONDER;
		Cell leg(goal);
		if (!Road_Leg_Weighted(cc, u->IsOnBridge != 0, goal, Is_High_Road_Bridge(Map[goal]), agent_mask, slot.UnitID, leg, out_budget_exhausted)) {
			return false;
		}

		int const ldx = leg.X - cc.X;
		int const ldy = leg.Y - cc.Y;
		if (ldx != 0 || ldy != 0) {
			if (std::abs(ldx) >= std::abs(ldy)) {
				slot.CachedStepDX = static_cast<int8_t>(ldx > 0 ? 1 : -1);
				slot.CachedStepDY = 0;
			} else {
				slot.CachedStepDX = 0;
				slot.CachedStepDY = static_cast<int8_t>(ldy > 0 ? 1 : -1);
			}
			// Dead-end Tokyo LHT turnaround permission (VFLAG_TURNAROUND_OK): enable only when genuinely stalled on road.
			static constexpr int DIR8_DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
			static constexpr int DIR8_DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
			int const facing = std::clamp(static_cast<int>(u->PrimaryFacing.Current().As_Dir8()), 0, 7);
			int const dot = slot.CachedStepDX * DIR8_DX[facing] + slot.CachedStepDY * DIR8_DY[facing];
			if (Should_Allow_Leg_Turnaround(dot, slot.StuckTicks, Is_Drivable_Road_Cell(cc))) {
				slot.Flags |= VFLAG_TURNAROUND_OK;
			} else if (dot >= 0) {
				slot.Flags &= static_cast<uint8_t>(~VFLAG_TURNAROUND_OK);
			}
		}

		// Never re-issue an unchanged destination while the vehicle is already moving to that leg.
		if (u->Mission == MISSION_MOVE && u->NavCom != nullptr
			&& u->NavCom->Center_Coord().As_Cell() == leg
			&& u->Locomotion != nullptr && u->Locomotion->Is_Moving()) {
			return true;
		}
		u->Assign_Mission(MISSION_MOVE);
		u->Assign_Destination(&Map[leg]);
		return true;
	}

	void Despawn_Unit_Cleanly(UnitClass * u)
	{
		if (u == nullptr || !u->IsActive || u->IsInLimbo) {
			return;
		}
		Release_Narrow_Reservation(u->Fetch_ID());
		u->Mark(MARK_UP);
		u->Delete_Me();
	}

	bool Pick_Cruise_Waypoint(UnitClass * unit, VehicleSlot & slot)
	{
		Cell const from = unit->Get_Cell();
		int const facing = unit->PrimaryFacing.Current().As_Dir8();
		static int const DIR8_DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		static int const DIR8_DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		int const fdx = DIR8_DX[std::clamp(facing, 0, 7)];
		int const fdy = DIR8_DY[std::clamp(facing, 0, 7)];

		// Transit vehicles (TKTAXI/TKSHTL) preferentially visit reachable TKYBUS01..06 stops when ready.
		if ((slot.Flags & VFLAG_TRANSIT_CAPABLE) != 0u && slot.TransitCooldown == 0u && !_Grid.BusStops.empty()) {
			int best_bus_score = -1;
			Cell best_bus(0, 0);
			for (int32_t packed : _Grid.BusStops) {
				Cell const cand(static_cast<short>(packed >> 16), static_cast<short>(packed & 0xFFFF));
				int const dist = Manhattan_Cells(from.X, from.Y, cand.X, cand.Y);
				if (dist < 6 || dist > 26 || !Road_Node(cand) || !Same_Road_Island(from, cand)) {
					continue;
				}
				if ((UrbanDirector::Query_Geofence(cand).LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
					continue;
				}
				if (UrbanDirector::Sector_At(cand).CombatHeat >= 220u) {
					continue;
				}
				int const align = (cand.X - from.X) * fdx + (cand.Y - from.Y) * fdy;
				int const sc = (align > 0 ? 50 : 20) + (28 - std::abs(dist - 14)) + Lcg_Range(_State.RngState, 0, 8);
				if (sc > best_bus_score) {
					best_bus_score = sc;
					best_bus = cand;
				}
			}
			if (best_bus_score >= 0) {
				slot.GoalCellX = best_bus.X;
				slot.GoalCellY = best_bus.Y;
				slot.StuckTicks = 0u;
				slot.StateTicks = 0u;
				return true;
			}
		}

		// Prefer O(1)-island-connected road waypoints 10..26 cells ahead (zero BFS inside candidate loop!).
		if (_State.WaypointCount > 0u) {
			int best_wp_score = -1;
			Cell best_wp(0, 0);
			int const probes = std::min<int>(static_cast<int>(_State.WaypointCount), 24);
			uint32_t const start_i = Lcg_Next(_State.RngState) % _State.WaypointCount;
			for (int k = 0; k < probes; ++k) {
				int32_t const packed = _State.Waypoints[(start_i + static_cast<uint32_t>(k)) % _State.WaypointCount];
				Cell const cand(static_cast<short>(packed >> 16), static_cast<short>(packed & 0xFFFF));
				int const dist = Manhattan_Cells(from.X, from.Y, cand.X, cand.Y);
				if (dist < 10 || dist > 26 || !Road_Node(cand) || !Same_Road_Island(from, cand) || Has_Visible_Solid_Occupier(cand, unit)) {
					continue;
				}
				UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(cand);
				if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
					continue;
				}
				if (UrbanDirector::Sector_At(cand).CombatHeat >= 220u) {
					continue;
				}
				int cord_x = 0, cord_y = 0;
				if (Is_Cell_Blocked_By_Police_Cordon(cand.X, cand.Y, cord_x, cord_y)
					&& Manhattan_Cells(cand.X, cand.Y, cord_x, cord_y) <= Manhattan_Cells(from.X, from.Y, cord_x, cord_y)) {
					continue;
				}
				int const align = (cand.X - from.X) * fdx + (cand.Y - from.Y) * fdy;
				int const dist_bonus = 24 - std::abs(dist - 15);
				int const buf_pen = ((gq.LayerBits & UrbanGeofence::GF_BASE_BUFFER) != 0u) ? 20 : 0;
				int const score = (align > 0 ? 40 : (align == 0 ? 15 : 0)) + dist_bonus - buf_pen + Lcg_Range(_State.RngState, 0, 10);
				if (score > best_wp_score) {
					best_wp_score = score;
					best_wp = cand;
				}
			}
			if (best_wp_score >= 0) {
				slot.GoalCellX = best_wp.X;
				slot.GoalCellY = best_wp.Y;
				slot.StuckTicks = 0u;
				slot.StateTicks = 0u;
				return true;
			}
		}

		int best = -1;
		for (int d = 0; d < 4; ++d) {
			int const turn = std::abs(2 * d - facing);
			int const bias = std::min(turn, 8 - turn) >= 3 ? 0 : 12;
			int const variation = Lcg_Range(_State.RngState, 0, 6);
			for (int n = 1; n <= LEG_CELLS; ++n) {
				Cell const c(static_cast<short>(from.X + n * ROAD_DX[d]), static_cast<short>(from.Y + n * ROAD_DY[d]));
				int cord_x = 0, cord_y = 0;
				if (!Road_Node(c) || Has_Visible_Solid_Occupier(c, unit)
					|| UrbanDirector::Evaluate_Move(from, c, UrbanGeofence::AGENT_CAR_AMBIENT) == UrbanGeofence::MovePermit::Deny
					|| (Is_Cell_Blocked_By_Police_Cordon(c.X, c.Y, cord_x, cord_y)
						&& Manhattan_Cells(c.X, c.Y, cord_x, cord_y) <= Manhattan_Cells(from.X, from.Y, cord_x, cord_y))) {
					break;
				}
				int const score = bias + variation + n;
				if (score > best) {
					best = score;
					slot.GoalCellX = c.X;
					slot.GoalCellY = c.Y;
				}
			}
		}
		if (best < 0) {
			return false;
		}
		slot.StuckTicks = 0u;
		slot.StateTicks = 0u;
		return true;
	}


	bool Usable_Portal(RoadPortal const & p, VehicleRole role)
	{
		uint8_t const kinds = PFLAG_EDGE | PFLAG_GARAGE | Station_Flag_For_Role(role);
		return (p.Flags & PFLAG_VALID) && (p.Flags & kinds) && Road_Node(Cell(p.CellX, p.CellY));
	}


	// Civilian cars come out of garages and go back into them, falling back cleanly to PFLAG_EDGE when garages are blocked (G-02).
	bool Has_Garage()
	{
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if ((p.Flags & PFLAG_GARAGE) != 0u && Usable_Portal(p, ROLE_AMBIENT)) {
				return true;
			}
		}
		return false;
	}


	int Pick_Ambient_Portal()
	{
		if (_State.PortalCount == 0) {
			return -1;
		}
		auto try_kind = [&](uint8_t wanted) -> int {
			int const start = static_cast<int>(Lcg_Next(_State.RngState) % _State.PortalCount);
			for (int i = 0; i < _State.PortalCount; ++i) {
				int const idx = (start + i) % _State.PortalCount;
				RoadPortal const & p = _State.Portals[idx];
				Cell const pc(p.CellX, p.CellY);
				// Rule S3: respect 16x16 district-local DistrictAlert instead of map-wide lockdown.
				UrbanDirectorMath::DistrictAlert const da = UrbanDirector::District_Alert_At(pc);
				if (da.Level >= static_cast<uint8_t>(UrbanDirectorMath::DistrictAlertLevel::Lockdown)) {
					continue;
				}
				if (da.Level == static_cast<uint8_t>(UrbanDirectorMath::DistrictAlertLevel::Emergency)
					&& (Lcg_Next(_State.RngState) % 100u) >= 40u) {
					continue;
				}
				if (da.Level == static_cast<uint8_t>(UrbanDirectorMath::DistrictAlertLevel::Caution)
					&& (Lcg_Next(_State.RngState) % 100u) >= 75u) {
					continue;
				}
				int cord_x = 0, cord_y = 0;
				if ((p.Flags & wanted) != 0u && Usable_Portal(p, ROLE_AMBIENT)
					&& !Has_Visible_Solid_Occupier(pc)
					&& Is_Portal_Clear_Of_Combat(p.CellX, p.CellY, false)
					&& !Is_Cell_Blocked_By_Police_Cordon(p.CellX, p.CellY, cord_x, cord_y)) {
					return idx;
				}
			}
			return -1;
		};

		if (Has_Garage()) {
			int const g_idx = try_kind(PFLAG_GARAGE);
			if (g_idx >= 0) {
				return g_idx;
			}
		}
		return try_kind(PFLAG_EDGE);
	}


	bool At_Exit(VehicleSlot const & slot, Cell const & cc)
	{
		for (uint16_t i = 0; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if (cc.X == p.CellX && cc.Y == p.CellY && Usable_Portal(p, static_cast<VehicleRole>(slot.Role))) {
				return true;
			}
		}
		return false;
	}

	bool Near_Any_Portal(Cell const & cc, int radius_cells)
	{
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if ((p.Flags & PFLAG_VALID) != 0u && Chebyshev_Cells(cc.X, cc.Y, p.CellX, p.CellY) <= radius_cells) {
				return true;
			}
		}
		return false;
	}

	bool Can_Despawn_At_Exit(VehicleSlot const & slot, Cell const & cc, int dist_goal)
	{
		if (dist_goal == 0 && At_Exit(slot, cc)) {
			return true;
		}
		if (dist_goal <= 1) {
			Cell const goal(slot.GoalCellX, slot.GoalCellY);
			if (At_Exit(slot, goal) && Has_Visible_Solid_Occupier(goal)) {
				return true;
			}
		}
		return false;
	}

	// Uses O(1) UrbanDirector::Road_Island reachability instead of per-portal BFS (fixes 144-BFS freeze G-02).
	int Pick_Portal_For_Target(int tgt_x, int tgt_y, VehicleRole role, int min_dist, bool prefer_near, bool require_clear, Cell const * from = nullptr, uint8_t kinds = 0xFFu, int max_dist = 0)
	{
		int best_free_idx = -1;
		int32_t best_free_score = -99999;
		int best_occ_idx = -1;
		int32_t best_occ_score = -99999;
		bool const is_responder = (role != ROLE_AMBIENT);
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if ((p.Flags & kinds & ~PFLAG_VALID) == 0u || !Usable_Portal(p, role)) {
				continue;
			}
			if (max_dist > 0 && Chebyshev_Cells(p.CellX, p.CellY, tgt_x, tgt_y) > max_dist) {
				continue;
			}
			if (require_clear && !Is_Portal_Clear_Of_Combat(p.CellX, p.CellY, is_responder)) {
				continue;
			}
			int32_t const sc = Score_Portal_For_Role(p.CellX, p.CellY, p.Flags, role, tgt_x, tgt_y, min_dist, prefer_near);
			if (sc <= -50000) {
				continue;
			}
			Cell const pcell(p.CellX, p.CellY);
			if (from != nullptr && (!Road_Node(*from) || !Same_Road_Island(*from, pcell))) {
				continue;
			}
			bool const occupied = Has_Visible_Solid_Occupier(pcell)
				&& (from == nullptr || from->X != p.CellX || from->Y != p.CellY);
			int32_t const cur_best = occupied ? best_occ_score : best_free_score;
			if (sc > cur_best) {
				if (occupied) {
					best_occ_score = sc;
					best_occ_idx = static_cast<int>(i);
				} else {
					best_free_score = sc;
					best_free_idx = static_cast<int>(i);
				}
			}
		}
		return (best_free_idx >= 0) ? best_free_idx : best_occ_idx;
	}

	UnitClass * Spawn_Managed_Vehicle(VehicleRole role, int portal_idx, uint32_t & out_seed)
	{
		if (portal_idx < 0 || portal_idx >= static_cast<int>(_State.PortalCount)) {
			return nullptr;
		}
		HouseClass * neutral = Neutral_House();
		UnitTypeClass const * utype = Unit_Type_For_Role(role);
		if (neutral == nullptr || utype == nullptr) {
			return nullptr;
		}
		RoadPortal const & p = _State.Portals[portal_idx];
		Cell const cell(p.CellX, p.CellY);
		if (!Usable_Portal(p, role) || Has_Visible_Solid_Occupier(cell)) {
			return nullptr;
		}
		UnitClass * unit = new UnitClass(utype, neutral);
		if (unit == nullptr) {
			return nullptr;
		}
		Coord coord(cell, 0);
		coord.Z = Map.Get_Height_GL(coord);
		ScenarioInit++;
		bool const placed = unit->Unlimbo(coord, static_cast<Dir256>((p.Heading & 7u) * 32u));
		ScenarioInit--;
		if (!placed) {
			delete unit;
			return nullptr;
		}
		out_seed = Lcg_Next(_State.RngState);
		if (out_seed == 0u) {
			out_seed = 1u;
		}
		return unit;
	}

	// Resolves immediate cardinal travel step without running Road_Leg BFS (T-05, T-07).
	bool Get_Immediate_Step_Dir(UnitClass const * car, VehicleSlot const & slot, Cell const & at, int & out_dx, int & out_dy)
	{
		out_dx = 0;
		out_dy = 0;
		if (car != nullptr && car->NavCom != nullptr) {
			Cell const leg = car->NavCom->Center_Coord().As_Cell();
			int const dx = leg.X - at.X;
			int const dy = leg.Y - at.Y;
			if (dx != 0 || dy != 0) {
				if (std::abs(dx) >= std::abs(dy)) {
					out_dx = dx > 0 ? 1 : -1;
				} else {
					out_dy = dy > 0 ? 1 : -1;
				}
				return true;
			}
		}
		if (slot.CachedStepDX != 0 || slot.CachedStepDY != 0) {
			out_dx = slot.CachedStepDX;
			out_dy = slot.CachedStepDY;
			return true;
		}
		if (car != nullptr) {
			static constexpr int DIR8_DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
			static constexpr int DIR8_DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
			int const f = std::clamp(static_cast<int>(car->PrimaryFacing.Current().As_Dir8()), 0, 7);
			int const fx = DIR8_DX[f];
			int const fy = DIR8_DY[f];
			if (fx != 0 || fy != 0) {
				if (std::abs(fx) >= std::abs(fy)) out_dx = fx > 0 ? 1 : -1;
				else out_dy = fy > 0 ? 1 : -1;
				return true;
			}
		}
		return false;
	}

	bool Check_Rail_Crossing_Active(UnitClass const * car, VehicleSlot const & slot, Cell const & cur_cell)
	{
		if (!Cell_In_Play(cur_cell)) {
			return false;
		}
		bool const on_rail = Is_Ground_Rail_Cell(Map[cur_cell]);
		if (on_rail) {
			// Crossing-Clearance Supremacy: never stop while occupying railway tracks.
			return false;
		}
		int sdx = 0, sdy = 0;
		if (!Get_Immediate_Step_Dir(car, slot, cur_cell, sdx, sdy)) {
			return false;
		}
		if (UrbanDirector::Is_Active()) {
			for (int k = 1; k <= 2; ++k) {
				Cell const probe(static_cast<short>(cur_cell.X + sdx * k), static_cast<short>(cur_cell.Y + sdy * k));
				if (Cell_In_Play(probe) && UrbanDirector::Has_Crossing_Warning_At(probe)) {
					return true;
				}
			}
			return false;
		}
		for (int k = 1; k <= 2; ++k) {
			Cell const probe(static_cast<short>(cur_cell.X + sdx * k), static_cast<short>(cur_cell.Y + sdy * k));
			if (Cell_In_Play(probe) && RailTraffic::Is_Crossing_Warning_Active(probe)) {
				return true;
			}
		}
		return false;
	}

	// Anti-box-blocking (T-05): verify downstream exit cell beyond 1..3-track rail crossings and 2x2/3x3 junctions is clear.
	bool Needs_Box_Clearance_Hold(UnitClass const * car, VehicleSlot const & slot, Cell const & at)
	{
		if (car == nullptr || !Cell_In_Play(at)) {
			return false;
		}
		if (car->Locomotion != nullptr && car->Locomotion->Head_To_Coord().As_Cell() != at) {
			return false;
		}
		int sdx = 0, sdy = 0;
		if (!Get_Immediate_Step_Dir(car, slot, at, sdx, sdy)) {
			return false;
		}
		auto exit_blocked = [car](int x, int y) -> bool {
			Cell const c(static_cast<short>(x), static_cast<short>(y));
			if (!Cell_In_Play(c) || !Is_Drivable_Road_Cell(c)) {
				return true;
			}
			return Has_Visible_Solid_Occupier(c, car);
		};
		auto in_rail = [](int x, int y) -> bool {
			Cell const c(static_cast<short>(x), static_cast<short>(y));
			return Cell_In_Play(c) && Is_Ground_Rail_Cell(Map[c]);
		};
		if (!Has_Downstream_Exit_Clearance(at.X, at.Y, sdx, sdy, 3, in_rail, exit_blocked)) {
			return true;
		}
		auto in_junc = [](int x, int y) -> bool {
			Cell const c(static_cast<short>(x), static_cast<short>(y));
			return Cell_In_Play(c) && Is_Junction_Road_Cell(c);
		};
		if (!Has_Downstream_Exit_Clearance(at.X, at.Y, sdx, sdy, 3, in_junc, exit_blocked)) {
			return true;
		}
		return false;
	}

	// Checks whether cross-traffic currently occupies the immediate intersection cells ahead (for TKYSTOP & Code-3 caution).
	bool Has_Cross_Traffic_Ahead(UnitClass const * car, Cell const & at, int sdx, int sdy)
	{
		if ((sdx == 0 && sdy == 0) || !Cell_In_Play(at)) {
			return false;
		}
		int const cx = at.X + sdx;
		int const cy = at.Y + sdy;
		int const px = sdy;
		int const py = -sdx;
		for (int side = -1; side <= 1; ++side) {
			Cell const probe(static_cast<short>(cx + px * side), static_cast<short>(cy + py * side));
			if (!Cell_In_Play(probe)) continue;
			for (ObjectClass const * obj = Map[probe].Cell_Occupier(); obj != nullptr; obj = obj->Next) {
				if (obj->RTTI != RTTI_UNIT || obj == car || Is_Stealthed_Object(obj)) {
					continue;
				}
				UnitClass const * other = static_cast<UnitClass const *>(obj);
				if (other->IsActive && !other->IsInLimbo && other->Strength > 0) {
					return true;
				}
			}
		}
		return false;
	}

	// Is the light ahead against this car while it can still halt in its cell? Uses CachedStepDX/DY (zero BFS while stopped, T-07).
	bool Is_Held_By_Light(UnitClass * car, VehicleSlot const & slot, Cell const & at)
	{
		if (car == nullptr) {
			return false;
		}
		if (car->Locomotion != nullptr && car->Locomotion->Is_Moving() && car->Locomotion->Head_To_Coord().As_Cell() != at) {
			return false;
		}
		int sdx = 0, sdy = 0;
		if (!Get_Immediate_Step_Dir(car, slot, at, sdx, sdy)) {
			return false;
		}
		return RoadSignals::Car_Must_Wait(at, sdx, sdy, Frame);
	}

	// Does the car stand in the queue behind one that waits for a light, crossing, stop sign, or walker? (T-07)
	bool Is_In_Queue(UnitClass const * car, Cell const & at)
	{
		if (car->NavCom == nullptr) {
			return false;
		}
		Cell const leg = car->NavCom->Center_Coord().As_Cell();
		for (Cell ahead = at; ahead != leg; ) {
			ahead.X += std::clamp(leg.X - ahead.X, -1, 1);
			ahead.Y += std::clamp(leg.Y - ahead.Y, -1, 1);
			if (!Cell_In_Play(ahead)) {
				return false;
			}
			bool in_line = false;
			for (ObjectClass const * obj = Map[ahead].Cell_Occupier(); obj != nullptr; obj = obj->Next) {
				if (obj->RTTI != RTTI_UNIT || Is_Stealthed_Object(obj)) {
					continue;
				}
				UnitClass const * const other = static_cast<UnitClass const *>(obj);
				for (VehicleSlot const & slot : _State.Slots) {
					if (slot.Phase != VPHASE_INACTIVE && slot.UnitID == other->Fetch_ID()) {
						if (slot.WaitState != WAIT_NONE || slot.Phase == VPHASE_SIGNAL_WAIT) {
							return true;
						}
						in_line = slot.Phase == VPHASE_CRUISING || slot.Phase == VPHASE_RETURNING
							|| slot.Phase == VPHASE_RESPONDING || slot.Phase == VPHASE_EVACUATING;
					}
				}
			}
			if (!in_line) {
				return false;
			}
		}
		return false;
	}

	void Enter_Wait_State(UnitClass * car, VehicleSlot & slot, WaitKind kind)
	{
		slot.WaitState = static_cast<uint8_t>(kind);
		slot.WaitTicks = 0u;
		slot.StuckTicks = 0u;
		if (car != nullptr) {
			car->Assign_Mission(MISSION_GUARD);
			car->Assign_Destination(nullptr);
			if (car->Locomotion != nullptr) {
				car->Locomotion->Stop_Moving();
			}
		}
	}

	// Resumes driving after a yield/transit stop, preserving WaitState if a light or crossing holds.
	void Drive_On(UnitClass * car, VehicleSlot & slot, Cell const & at)
	{
		slot.StateTicks = 0u;
		slot.Phase = VPHASE_CRUISING;
		if (Check_Rail_Crossing_Active(car, slot, at)) {
			Enter_Wait_State(car, slot, WAIT_RAIL_CROSSING);
			return;
		}
		if (Is_Held_By_Light(car, slot, at)) {
			Enter_Wait_State(car, slot, WAIT_TRAFFIC_LIGHT);
			return;
		}
		slot.WaitState = WAIT_NONE;
		slot.WaitTicks = 0u;
		Issue_Move_Cell(car, slot, slot.GoalCellX, slot.GoalCellY);
	}

	// Is there somebody in the first cell the car can still halt before? Uses CachedStepDX/DY (zero BFS while stopped).
	bool Is_Walker_Ahead(UnitClass * car, VehicleSlot const & slot, Cell const & at)
	{
		int sdx = 0, sdy = 0;
		if (!Get_Immediate_Step_Dir(car, slot, at, sdx, sdy)) {
			return false;
		}
		Cell ahead = at;
		if (car->Locomotion != nullptr && car->Locomotion->Is_Moving()) {
			ahead = car->Locomotion->Head_To_Coord().As_Cell();
		}
		ahead.X = static_cast<short>(ahead.X + sdx);
		ahead.Y = static_cast<short>(ahead.Y + sdy);
		return Cell_In_Play(ahead) && SimCrowd::Is_Anybody_In_Cell(ahead);
	}

	bool Is_Safe_Shoulder_Cell(Cell const & c)
	{
		if (!Cell_In_Play(c) || !Map.In_Local_Radar(c, false)) {
			return false;
		}
		CellClass const & cell = Map[c];
		if (Has_Visible_Solid_Occupier(c) || Is_Ground_Rail_Cell(cell)) {
			return false;
		}
		if (!Is_Ground_Road_Cell_Clear(
			cell.Cell_Building() != nullptr,
			cell.Flag.Occupy.Building != 0,
			Has_Wall_Overlay(cell),
			cell.Cell_Solid_Terrain() != nullptr,
			cell.Passability == PASSABLE_NO || cell.Passability == PASSABLE_BLOCKED,
			static_cast<int>(cell.Ramp),
			static_cast<int>(RAMP_SOUTH))) {
			return false;
		}
		if (cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_ROCK || cell.Land_Type() == LAND_ICE
			|| cell.Is_Tile_Water() || cell.Is_Tile_Cliff() || cell.Is_Tile_Swamp()) {
			return false;
		}
		if (cell.Overlay != OVERLAY_NONE && (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
			|| cell.Overlay == OVERLAY_VEINS || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY)) {
			return false;
		}
		return (Grid_At(c.X, c.Y) & (RCELL_ROAD | RCELL_PAVE)) != 0u;
	}

	// Priority yield across all wait states (AI-22, Rule S1): pulls onto LHT shoulder/sidewalk for military convoys,
	// harvesters in NRD1 alleys, and active Code-3 sirens.
	bool Check_Priority_Yield(UnitClass * car, VehicleSlot & slot)
	{
		if (car == nullptr || slot.YieldCooldown > 0u || car->CurrentTube >= TUBE_FIRST) {
			return false;
		}
		Cell const cc = car->Get_Cell();
		if (Is_Ground_Rail_Cell(Map[cc])) {
			return false;
		}
		HouseClass const * neutral = Neutral_House();
		bool seg_ns = false;
		bool const in_narrow = Is_Narrow_Road_Cell(cc, seg_ns);

		UnitClass const * priority_unit = nullptr;
		Cell priority_cell = cc;
		bool siren_yield = false;

		// 1. Check active Code-3 emergency responders within 4 cells (siren pull-over).
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			VehicleSlot const & rs = _State.Slots[i];
			if (rs.Phase != VPHASE_RESPONDING && rs.Phase != VPHASE_EVACUATING) {
				continue;
			}
			UnitClass const * ru = Find_Unit_By_ID(rs.UnitID);
			if (ru == nullptr || ru == car) continue;
			Cell const rc = ru->Get_Cell();
			if (Chebyshev_Cells(cc.X, cc.Y, rc.X, rc.Y) <= 4) {
				priority_unit = ru;
				priority_cell = rc;
				siren_yield = true;
				break;
			}
		}

		// 2. Check uncloaked military units (and harvesters in NRD1 alleys within 4 cells) — Rule S1 stealth blindness.
		if (priority_unit == nullptr) {
			for (int i = 0; i < Units.Count(); ++i) {
				UnitClass const * other = Units[i];
				if (other == nullptr || other == car || !other->IsActive || other->IsInLimbo || other->Strength <= 0) {
					continue;
				}
				if (other->House == neutral || Is_Stealthed_Techno(other)) {
					continue;
				}
				Cell const oc = other->Get_Cell();
				bool const is_harv = (other->Class != nullptr && (other->Class->IsToHarvest || other->Class->IsToVeinHarvest));
				bool const narrow_harv = in_narrow && is_harv && Chebyshev_Cells(cc.X, cc.Y, oc.X, oc.Y) <= 4;
				if (!narrow_harv && !Should_Yield_To_Military(cc.X, cc.Y, slot.GoalCellX, slot.GoalCellY, oc.X, oc.Y)) {
					continue;
				}
				priority_unit = other;
				priority_cell = oc;
				break;
			}
		}

		if (priority_unit == nullptr) {
			return false;
		}

		int sdx = 0, sdy = 0;
		Get_Immediate_Step_Dir(car, slot, cc, sdx, sdy);
		int lx = 0, ly = 0;
		LHT_Left_Vector(sdx, sdy, lx, ly);

		int best_x = -1;
		int best_y = -1;
		int best_score = -9999;
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				if (dx == 0 && dy == 0) continue;
				Cell const cand(static_cast<short>(cc.X + dx), static_cast<short>(cc.Y + dy));
				bool const is_road = Road_Node(cand) && !Has_Visible_Solid_Occupier(cand, car);
				bool const is_shoulder = (std::abs(dx) <= 1 && std::abs(dy) <= 1) && Is_Safe_Shoulder_Cell(cand);
				if (!is_road && !is_shoulder) {
					continue;
				}
				if (Is_Ground_Rail_Cell(Map[cand]) || UrbanDirector::Has_Crossing_Warning_At(cand)) {
					continue;
				}
				if (UrbanDirector::Evaluate_Move(cc, cand, UrbanGeofence::AGENT_CAR_AMBIENT) == UrbanGeofence::MovePermit::Deny) {
					continue;
				}
				int const dist_away = Manhattan_Cells(cand.X, cand.Y, priority_cell.X, priority_cell.Y);
				int const lht_bonus = (dx * lx + dy * ly > 0) ? 14 : 0;
				int const shoulder_bonus = (!is_road && (in_narrow || siren_yield)) ? 10 : (is_road ? 6 : 0);
				int const score = dist_away * 8 + lht_bonus + shoulder_bonus - Manhattan_Cells(cc.X, cc.Y, cand.X, cand.Y) * 2;
				if (score > best_score) {
					best_score = score;
					best_x = cand.X;
					best_y = cand.Y;
				}
			}
		}
		if (best_x >= 0) {
			Cell const dest(static_cast<short>(best_x), static_cast<short>(best_y));
			slot.WaitState = WAIT_NONE;
			slot.WaitTicks = 0u;
			slot.Phase = VPHASE_YIELDING;
			slot.StateTicks = 0u;
			slot.YieldCooldown = 45u;
			car->Assign_Mission(MISSION_MOVE);
			car->Assign_Destination(&Map[dest]);
			if (!siren_yield) {
				Emit_Event(RoadTraffic::EventKind::Horn, car->Center_Coord());
			}
			return true;
		}
		return false;
	}

	int Count_Close_Hostiles(Cell const & at)
	{
		HouseClass const * neutral = Neutral_House();
		int count = 0;
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->House == neutral) {
				continue;
			}
			// Rule S1: Absolute Stealth Blindness.
			if (Is_Stealthed_Techno(u)) {
				continue;
			}
			if (u->TarCom != nullptr && Chebyshev_Cells(at.X, at.Y, u->Get_Cell().X, u->Get_Cell().Y) <= 4) {
				++count;
			}
		}
		return count;
	}

	bool Is_In_Active_Turret_Range(Cell const & at)
	{
		HouseClass const * neutral = Neutral_House();
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
				continue;
			}
			if (b->House == nullptr || b->House == neutral || (b->House->Class != nullptr && b->House->Class->IsMultiplayPassive)) {
				continue;
			}
			if (!b->Class->IsBaseDefense || Is_Stealthed_Techno(b)) {
				continue;
			}
			if (!b->Is_Weapon_Equipped() && !b->Is_Garrison_Firing()) {
				continue;
			}
			int const w_lep = b->Weapon_Range(0);
			int const range_c = (w_lep > 0) ? std::clamp(w_lep / LEPTONS_PER_CELL, 4, 10) : 7;
			Cell const bc = b->Get_Cell();
			if (Chebyshev_Cells(at.X, at.Y, bc.X, bc.Y) <= range_c) {
				return true;
			}
		}
		return false;
	}

	bool Has_Active_Role(VehicleRole role, int max_allowed)
	{
		int count = 0;
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			if (_State.Slots[i].Phase != VPHASE_INACTIVE && _State.Slots[i].Role == static_cast<uint8_t>(role)) {
				++count;
			}
		}
		return count >= max_allowed;
	}

	void Emit_Responder_Siren(VehicleRole role, Coord const & at)
	{
		if (role == ROLE_POLICE) {
			Emit_Event(RoadTraffic::EventKind::PoliceSiren, at);
		} else if (role == ROLE_FIRE) {
			Emit_Event(RoadTraffic::EventKind::FireSiren, at);
		} else if (role == ROLE_AMBULANCE) {
			Emit_Event(RoadTraffic::EventKind::AmbulanceSiren, at);
		}
	}

	// Allocates role-specific curb slot (Fire/Ambu/Recovery: 2..3c inner ring; Police: 4..6c outer ring)
	// enforcing Chebyshev >= 2 separation from every other active responder.
	bool Allocate_Role_Curb_Slot(VehicleRole role, int portal_x, int portal_y, int scene_x, int scene_y, int self_slot_idx, Cell & out_dest)
	{
		int other_xs[MAX_RESPONDER_SLOTS];
		int other_ys[MAX_RESPONDER_SLOTS];
		int other_n = 0;
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			if (i == self_slot_idx || _State.Slots[i].Phase == VPHASE_INACTIVE) continue;
			other_xs[other_n] = _State.Slots[i].GoalCellX;
			other_ys[other_n] = _State.Slots[i].GoalCellY;
			++other_n;
		}

		int const min_r = (role == ROLE_POLICE) ? 4 : 2;
		int const max_r = (role == ROLE_POLICE) ? 6 : 3;
		int best_score = -99999;
		Cell best_c = CELL_NONE;
		for (int dy = -max_r; dy <= max_r; ++dy) {
			for (int dx = -max_r; dx <= max_r; ++dx) {
				Cell const cand(static_cast<short>(scene_x + dx), static_cast<short>(scene_y + dy));
				if (!Curb_Slot_Fits_Role_And_Spacing(cand.X, cand.Y, scene_x, scene_y, role, other_xs, other_ys, other_n)) {
					continue;
				}
				if (!Road_Node(cand) || Has_Visible_Solid_Occupier(cand) || Is_Ground_Rail_Cell(Map[cand])) {
					continue;
				}
				int const dist_portal = Manhattan_Cells(cand.X, cand.Y, portal_x, portal_y);
				int const ring_d = Chebyshev_Cells(cand.X, cand.Y, scene_x, scene_y);
				int const sc = 2000 - dist_portal * 10 - (ring_d - min_r) * 20;
				if (sc > best_score) {
					best_score = sc;
					best_c = cand;
				}
			}
		}
		if (best_c != CELL_NONE) {
			out_dest = best_c;
			return true;
		}
		// Fallback to standoff search if ideal ring is blocked.
		int sx = scene_x, sy = scene_y;
		Compute_StandOff_Cell(portal_x, portal_y, scene_x, scene_y, min_r, sx, sy);
		if (Find_Nearest_Drivable_Cell(sx, sy, 3, out_dest)) {
			return true;
		}
		return Find_Nearest_Drivable_Cell(scene_x, scene_y, role == ROLE_POLICE ? POLICE_WALK_CELLS : 4, out_dest);
	}

	bool Find_Upstream_Staging_Cell(int portal_x, int portal_y, int scene_x, int scene_y, Cell & out_stage)
	{
		int sx = scene_x, sy = scene_y;
		Compute_StandOff_Cell(portal_x, portal_y, scene_x, scene_y, 7, sx, sy);
		Cell best = CELL_NONE;
		int best_score = -99999;
		for (int dy = -3; dy <= 3; ++dy) {
			for (int dx = -3; dx <= 3; ++dx) {
				Cell const cand(static_cast<short>(sx + dx), static_cast<short>(sy + dy));
				int const d_scene = Chebyshev_Cells(cand.X, cand.Y, scene_x, scene_y);
				if (d_scene < STAGING_MIN_CELLS || d_scene > STAGING_MAX_CELLS) {
					continue;
				}
				if (!Road_Node(cand) || Has_Visible_Solid_Occupier(cand) || Is_Ground_Rail_Cell(Map[cand])) {
					continue;
				}
				if (UrbanDirector::Sector_At(cand).CombatHeat >= HOT_COMBAT_HEAT || Is_In_Active_Turret_Range(cand)) {
					continue;
				}
				int const sc = 2000 - Manhattan_Cells(cand.X, cand.Y, portal_x, portal_y) * 10 - std::abs(d_scene - 7) * 20;
				if (sc > best_score) {
					best_score = sc;
					best = cand;
				}
			}
		}
		if (best != CELL_NONE) {
			out_stage = best;
			return true;
		}
		return false;
	}

	bool Dispatch_Responder(VehicleRole role, int scene_x, int scene_y, int32_t target_bid)
	{
		if (!Responders_Allowed()) {
			return false;
		}
		int const role_idx = static_cast<int>(role);
		if (role_idx <= 0 || role_idx >= MAX_ROLES || _State.RoleCooldown[role_idx] > 0u) {
			return false;
		}
		int const role_cap = (role == ROLE_FIRE) ? 2 : 1;
		if (Has_Active_Role(role, role_cap)) {
			return false;
		}
		if (Unit_Type_For_Role(role) == nullptr) {
			return false;
		}
		int free_slot = -1;
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			if (_State.Slots[i].Phase == VPHASE_INACTIVE) {
				free_slot = i;
				break;
			}
		}
		if (free_slot < 0) {
			return false;
		}

		// Rule S3: cap responder dispatch range to <= 16 cells.
		int portal_idx = Pick_Portal_For_Target(scene_x, scene_y, role, 4, true, true, nullptr, 0xFFu, RESPONDER_MAX_DISPATCH_CELLS);
		if (portal_idx < 0) {
			return false;
		}
		RoadPortal const & initial_portal = _State.Portals[portal_idx];

		Cell const scene_c(static_cast<short>(scene_x), static_cast<short>(scene_y));
		uint16_t const scene_heat = UrbanDirector::Sector_At(scene_c).CombatHeat;
		bool const in_turret = Is_In_Active_Turret_Range(scene_c);
		uint8_t const scene_threat = static_cast<uint8_t>(UrbanDirector::Scene_Threat_State(scene_c));
		bool const must_stage = Should_Stage_Responder(scene_heat, in_turret, scene_threat);

		// Never dispatch fragile responders directly into CombatHeat >= 600 or active turret range;
		// stage 6..9 cells upstream (Police deploys upstream cordon; Fire/Ambu hold until Clear).
		Cell dest_cell = CELL_NONE;
		if (must_stage) {
			if (role == ROLE_RECOVERY || role == ROLE_SWEEPER) {
				return false;
			}
			if (!Find_Upstream_Staging_Cell(initial_portal.CellX, initial_portal.CellY, scene_x, scene_y, dest_cell)) {
				return false;
			}
		} else {
			if (!Allocate_Role_Curb_Slot(role, initial_portal.CellX, initial_portal.CellY, scene_x, scene_y, free_slot, dest_cell)) {
				return false;
			}
		}

		portal_idx = Pick_Portal_For_Target(scene_x, scene_y, role, 4, true, true, &dest_cell, 0xFFu, RESPONDER_MAX_DISPATCH_CELLS);
		if (portal_idx < 0) {
			return false;
		}
		uint32_t seed_u = 1u;
		UnitClass * unit = Spawn_Managed_Vehicle(role, portal_idx, seed_u);
		if (unit == nullptr) {
			return false;
		}

		VehicleSlot & slot = _State.Slots[free_slot];
		slot = VehicleSlot();
		slot.UnitID = unit->Fetch_ID();
		slot.Role = static_cast<uint8_t>(role);
		slot.Phase = VPHASE_RESPONDING;
		slot.GoalCellX = static_cast<int16_t>(dest_cell.X);
		slot.GoalCellY = static_cast<int16_t>(dest_cell.Y);
		slot.SceneCellX = static_cast<int16_t>(scene_x);
		slot.SceneCellY = static_cast<int16_t>(scene_y);
		slot.LastCellX = _State.Portals[portal_idx].CellX;
		slot.LastCellY = _State.Portals[portal_idx].CellY;
		slot.TargetBuildingID = target_bid;
		slot.LifeTicks = 1650u;
		slot.SeedU = seed_u;

		bool const has_station = Has_Intact_Station_For_Role(role);
		UrbanDirectorMath::DistrictAlert const local_alert = UrbanDirector::District_Alert_At(scene_c);
		_State.RoleCooldown[role_idx] = Compute_Responder_Cooldown(has_station, static_cast<CivicAlertLevel>(local_alert.Level));
		++_State.DispatchesTotal;
		Issue_Move_Cell(unit, slot, slot.GoalCellX, slot.GoalCellY);
		if (role != ROLE_RECOVERY) {
			Emit_Responder_Siren(role, unit->Center_Coord());
		}
		if (role == ROLE_POLICE) {
			SimCrowd::Answer_Deaths_Near(Coord(scene_x * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2, scene_y * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2, 0),
				CORDON_AVOID_CELLS * LEPTONS_PER_CELL);
		}
		return true;
	}

	// Its time runs from the call, so a crew that worked long had none left for the way home and was gone in the middle of the road.
	void Allow_Way_Home(VehicleSlot & slot, Cell const & from, RoadPortal const & exit)
	{
		if (slot.Role == ROLE_AMBIENT || slot.Phase == VPHASE_RETURNING || slot.Phase == VPHASE_FLEEING || slot.Phase == VPHASE_EVACUATING) {
			return;
		}
		int const way = std::min(150 + 20 * Manhattan_Cells(from.X, from.Y, exit.CellX, exit.CellY), 1200);
		slot.LifeTicks = std::max(slot.LifeTicks, static_cast<uint16_t>(slot.AgeTicks + way));
	}

	void Send_Vehicle_Home(UnitClass * u, VehicleSlot & slot, bool fleeing, int threat_x, int threat_y)
	{
		Recall_Slot_Crew(slot, u->Center_Coord(), false);
		slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
		slot.WaitState = WAIT_NONE;
		slot.WaitTicks = 0u;
		Cell const cc = u->Get_Cell();
		Cell from_cell = cc;
		bool const has_road_base = Road_Node(from_cell)
			|| Find_Nearest_Drivable_Cell(cc.X, cc.Y, OFFROAD_RECOVERY_RADIUS_CELLS, from_cell);
		VehicleRole const role = static_cast<VehicleRole>(slot.Role);
		int portal_idx = -1;
		if (has_road_base) {
			auto const pick = [&](uint8_t kinds) {
				return fleeing
					? Pick_Portal_For_Target(threat_x, threat_y, role, 8, false, false, &from_cell, kinds)
					: Pick_Portal_For_Target(cc.X, cc.Y, role, 0, true, false, &from_cell, kinds);
			};
			if (role == ROLE_AMBIENT) {
				portal_idx = pick(PFLAG_GARAGE);
			}
			if (portal_idx < 0) {
				portal_idx = pick(0xFFu);
			}
			if (portal_idx < 0 && fleeing) {
				portal_idx = Pick_Portal_For_Target(cc.X, cc.Y, role, 0, true, false, &from_cell);
			}
		}
		if (portal_idx < 0) {
			if (role == ROLE_AMBIENT) {
				// Bounded deterministic retirement for permanently stranded ambient cars (off-road or isolated from all exits).
				uint8_t const retries = static_cast<uint8_t>(std::min<uint8_t>(Get_Stranded_Retries(slot) + 1u, 7u));
				Set_Stranded_Retries(slot, retries);
				bool budget_hit = false;
				bool const can_resume = has_road_base && retries <= MAX_AMBIENT_STRANDED_RETRIES
					&& Pick_Cruise_Waypoint(u, slot) && (Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY, &budget_hit) || budget_hit);
				if (!can_resume) {
					Despawn_Unit_Cleanly(u);
					slot = VehicleSlot();
					return;
				}
				slot.Phase = VPHASE_CRUISING;
				slot.StuckTicks = 0u;
				slot.StateTicks = 0u;
				slot.YieldCooldown = std::max<uint8_t>(slot.YieldCooldown, 90u);
				uint32_t const next_retry = static_cast<uint32_t>(slot.AgeTicks) + 180u;
				if (next_retry >= 60000u) {
					slot.AgeTicks = 0u;
					slot.LifeTicks = 180u;
				} else {
					slot.LifeTicks = static_cast<uint16_t>(next_retry);
				}
				return;
			}
			// Stranded responder with no reachable exit portal: pull away once, then retire cleanly so the sole role slot is never locked.
			bool const already_leaving = (slot.Phase == VPHASE_RETURNING || slot.Phase == VPHASE_FLEEING || slot.Phase == VPHASE_EVACUATING);
			bool budget_hit = false;
			if (already_leaving || slot.AgeTicks >= slot.LifeTicks || !Pick_Cruise_Waypoint(u, slot)
				|| (!Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY, &budget_hit) && !budget_hit)) {
				Despawn_Unit_Cleanly(u);
				slot = VehicleSlot();
				return;
			}
			slot.Phase = VPHASE_RETURNING;
			slot.StuckTicks = 0u;
			slot.StateTicks = 0u;
			return;
		}
		Set_Stranded_Retries(slot, 0u);
		slot.StuckTicks = 0u;
		slot.GoalCellX = _State.Portals[portal_idx].CellX;
		slot.GoalCellY = _State.Portals[portal_idx].CellY;
		Allow_Way_Home(slot, cc, _State.Portals[portal_idx]);
		slot.Phase = fleeing ? VPHASE_FLEEING : VPHASE_RETURNING;
		slot.StateTicks = 0u;
		bool budget_hit = false;
		if (!Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY, &budget_hit) && !budget_hit) {
			Despawn_Unit_Cleanly(u);
			slot = VehicleSlot();
		}
	}

	void Send_Ambulance_To_Hospital(UnitClass * u, VehicleSlot & slot)
	{
		Recall_Slot_Crew(slot, u->Center_Coord(), false);
		slot.WaitState = WAIT_NONE;
		slot.WaitTicks = 0u;
		Cell const cc = u->Get_Cell();
		Cell from_cell = cc;
		bool const has_road_base = Road_Node(from_cell)
			|| Find_Nearest_Drivable_Cell(cc.X, cc.Y, OFFROAD_RECOVERY_RADIUS_CELLS, from_cell);
		int const portal_idx = has_road_base
			? Pick_Portal_For_Target(cc.X, cc.Y, ROLE_AMBULANCE, 0, true, false, &from_cell)
			: -1;
		if (portal_idx >= 0) {
			slot.StuckTicks = 0u;
			slot.GoalCellX = _State.Portals[portal_idx].CellX;
			slot.GoalCellY = _State.Portals[portal_idx].CellY;
			Allow_Way_Home(slot, cc, _State.Portals[portal_idx]);
			slot.Phase = VPHASE_EVACUATING;
			slot.StateTicks = 0u;
			bool budget_hit = false;
			if (Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY, &budget_hit) || budget_hit) {
				Emit_Event(RoadTraffic::EventKind::AmbulanceSiren, u->Center_Coord());
				return;
			}
		}
		Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
	}

	bool Has_Active_Fire_Near(int sx, int sy, int32_t target_bid)
	{
		BuildingClass const * tb = Find_Building_By_ID(target_bid);
		HouseClass const * neutral = Neutral_House();
		for (int i = 0; i < Anims.Count(); ++i) {
			AnimClass const * anim = Anims[i];
			if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) {
				continue;
			}
			if (anim->Class->Damage <= 0.0) {
				continue;
			}
			if (tb != nullptr && (anim->BuildingOwner == tb || anim->xObject == tb)) {
				return true;
			}
			Cell const ac = anim->PositionCoord.As_Cell();
			if (Chebyshev_Cells(ac.X, ac.Y, sx, sy) <= 3
				&& (anim->BuildingOwner == nullptr || anim->BuildingOwner->House == neutral)) {
				return true;
			}
		}
		return false;
	}

	void Perform_On_Scene_Work(UnitClass * u, VehicleSlot & slot)
	{
		Coord const scene_coord(
			static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
			static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128,
			0);
		Coord const unit_coord = u->Center_Coord();

		if (slot.Role == ROLE_FIRE) {
			SimCrowd::Extinguish_Near(scene_coord, 4 * LEPTONS_PER_CELL);
			SimCrowd::Extinguish_Near(unit_coord, 4 * LEPTONS_PER_CELL);
			Emit_Event(RoadTraffic::EventKind::WaterSpray, unit_coord);

			BuildingClass * tb = Find_Building_By_ID(slot.TargetBuildingID);
			HouseClass const * neutral = Neutral_House();
			for (int i = Anims.Count() - 1; i >= 0; --i) {
				AnimClass * anim = Anims[i];
				if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) {
					continue;
				}
				if (anim->Class->Damage <= 0.0) {
					continue;
				}
				bool match = (tb != nullptr && (anim->BuildingOwner == tb || anim->xObject == tb));
				if (!match) {
					Cell const ac = anim->PositionCoord.As_Cell();
					if (Chebyshev_Cells(ac.X, ac.Y, slot.SceneCellX, slot.SceneCellY) <= 3) {
						if (anim->BuildingOwner == nullptr || anim->BuildingOwner->House == neutral) {
							match = true;
						}
					}
				}
				if (match) {
					anim->Delete_Me();
					++_State.FiresExtinguished;
					break;
				}
			}
			if (tb != nullptr && tb->House == neutral && tb->Class != nullptr) {
				int const cap_hp = (static_cast<int>(tb->Class->MaxStrength) * 3) / 4;
				if (tb->Strength < cap_hp) {
					tb->Strength = std::min(cap_hp, tb->Strength + 12);
				}
			}
		} else if (slot.Role == ROLE_AMBULANCE) {
			// Give dismounted medics time to reach patients before loading the ambulance.
			int boarded = 0;
			if (slot.StateTicks >= 60u && slot.PatientsOnboard < MAX_PATIENTS_PER_AMBULANCE) {
				int const room = MAX_PATIENTS_PER_AMBULANCE - static_cast<int>(slot.PatientsOnboard);
				boarded = SimCrowd::Evacuate_Wounded_Near(scene_coord, 5 * LEPTONS_PER_CELL, room);
				if (boarded < room) {
					boarded += SimCrowd::Evacuate_Wounded_Near(unit_coord, 5 * LEPTONS_PER_CELL, room - boarded);
				}
				if (boarded > 0) {
					slot.PatientsOnboard = static_cast<uint8_t>(slot.PatientsOnboard + boarded);
					_State.CiviliansStabilized += static_cast<uint32_t>(boarded);
				}
			}

			int const treated = slot.StateTicks >= 60u ? SimCrowd::Stabilize_Near(scene_coord, 4 * LEPTONS_PER_CELL, 15) : 0;
			_State.CiviliansStabilized += static_cast<uint32_t>(treated);

			if (treated > 0 || boarded > 0) {
				Emit_Event(RoadTraffic::EventKind::TriageChime, unit_coord);
			}

			HouseClass const * neutral = Neutral_House();
			Cell const u_cell = u->Get_Cell();
			for (int i = 0; i < Infantry.Count(); ++i) {
				InfantryClass * inf = Infantry[i];
				if (inf == nullptr || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0 || inf->Class == nullptr) {
					continue;
				}
				if (inf->House != neutral && Is_Stealthed_Techno(inf)) {
					continue;
				}
				if (inf->Strength >= inf->Class->MaxStrength) {
					continue;
				}
				Cell const ic = inf->Get_Cell();
				bool const near_work = (Chebyshev_Cells(ic.X, ic.Y, slot.SceneCellX, slot.SceneCellY) <= 4)
					|| (Chebyshev_Cells(ic.X, ic.Y, u_cell.X, u_cell.Y) <= 4);
				if (!near_work) {
					continue;
				}
				if (inf->Class->IsCivilian && inf->House == neutral) {
					inf->Strength = std::min(static_cast<int>(inf->Class->MaxStrength), inf->Strength + 20);
					++_State.CiviliansStabilized;
				} else if (!inf->Class->IsCivilian && inf->House != nullptr && inf->House != neutral) {
					int const hid = static_cast<int>(inf->House->HeapID);
					bool aggressor = false;
					for (int j = 0; j < SimCrowd::Recent_Incident_Count(); ++j) {
						auto const * inc = SimCrowd::Recent_Incident(j);
						if (inc != nullptr && inc->InstigatorHouse == hid && static_cast<uint32_t>(Frame) - inc->Frame <= 450u
							&& (inc->Kind == SimCrowdMath::INC_FATALITY || inc->Kind == SimCrowdMath::INC_COLLAPSE)) {
							aggressor = true;
							break;
						}
					}
					if (!aggressor) {
						inf->Strength = std::min(static_cast<int>(inf->Class->MaxStrength), inf->Strength + 12);
						Emit_Event(RoadTraffic::EventKind::TriageChime, inf->Center_Coord());
					}
				}
			}
		} else if (slot.Role == ROLE_POLICE) {
			SimCrowd::Herd_Away_From(scene_coord, unit_coord, 6 * LEPTONS_PER_CELL);
		} else if (slot.Role == ROLE_SWEEPER) {
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					Cell const c(static_cast<short>(slot.SceneCellX + dx), static_cast<short>(slot.SceneCellY + dy));
					if (!Cell_In_Play(c)) {
						continue;
					}
					if ((Grid_At(c.X, c.Y) & (RCELL_ROAD | RCELL_PAVE)) == 0u) {
						continue;
					}
					CellClass & cell = Map[c];
					if (cell.Overlay != OVERLAY_NONE && Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE && cell.OverlayData <= 3) {
						cell.Overlay = OVERLAY_NONE;
						cell.OverlayData = 0;
						cell.Recalc_Attributes();
						UrbanDirector::Mark_Tiberium_Dirty(c);
						return;
					}
				}
			}
		} else if (slot.Role == ROLE_RECOVERY) {
			// TKMAIV post-battle municipal recovery: lightly repair intact Neutral civic buildings & clear road smudges.
			HouseClass const * neutral = Neutral_House();
			BuildingClass * tb = Find_Building_By_ID(slot.TargetBuildingID);
			if (tb != nullptr && tb->House == neutral && tb->Class != nullptr && tb->Strength > 0) {
				int const cap_hp = (static_cast<int>(tb->Class->MaxStrength) * 85) / 100;
				if (tb->Strength < cap_hp) {
					tb->Strength = std::min(cap_hp, tb->Strength + 10);
				}
			}
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					Cell const c(static_cast<short>(slot.SceneCellX + dx), static_cast<short>(slot.SceneCellY + dy));
					if (!Cell_In_Play(c) || (Grid_At(c.X, c.Y) & RCELL_ROAD) == 0u) {
						continue;
					}
					CellClass & cell = Map[c];
					if (cell.Smudge != SMUDGE_NONE) {
						cell.Smudge = SMUDGE_NONE;
						cell.SmudgeData = 0;
						cell.Register_As_Dirty();
						return;
					}
				}
			}
		}
	}

	void Poll_Emergency_Incidents(bool ion_danger)
	{
		if (ion_danger || !Responders_Allowed()) {
			return;
		}
		int const inc_count = SimCrowd::Recent_Incident_Count();
		uint32_t newest_seen = _State.LastIncidentFrame;
		for (int i = 0; i < inc_count; ++i) {
			SimCrowdMath::SimIncident const * inc = SimCrowd::Recent_Incident(i);
			if (inc == nullptr || inc->Frame <= _State.LastIncidentFrame) {
				continue;
			}
			if (inc->Frame > newest_seen) {
				newest_seen = inc->Frame;
			}
			int const cx = inc->X / LEPTONS_PER_CELL;
			int const cy = inc->Y / LEPTONS_PER_CELL;
			SimCrowdMath::IncidentKind const kind = static_cast<SimCrowdMath::IncidentKind>(inc->Kind);
			VehicleRole const primary = Primary_Role_For_Incident(kind);
			if (primary != ROLE_AMBIENT) {
				Dispatch_Responder(primary, cx, cy, -1);
			}
			if (Incident_Warrants_Police(kind)) {
				Dispatch_Responder(ROLE_POLICE, cx, cy, -1);
			}
		}
		_State.LastIncidentFrame = newest_seen;

		// No car could start when it happened: the last death that waits is tried again every second.
		if ((_State.TickCount % TICKS_PER_SEC) == 3u && _State.RoleCooldown[ROLE_POLICE] == 0u) {
			for (int i = inc_count - 1; i >= 0; --i) {
				SimCrowdMath::SimIncident const * inc = SimCrowd::Recent_Incident(i);
				if (inc != nullptr && Is_Death_Open(*inc, static_cast<uint32_t>(Frame))) {
					Dispatch_Responder(ROLE_POLICE, inc->X / LEPTONS_PER_CELL, inc->Y / LEPTONS_PER_CELL, -1);
					break;
				}
			}
		}

		if ((_State.TickCount % 30u) == 0u && _State.RoleCooldown[ROLE_FIRE] == 0u) {
			HouseClass const * neutral = Neutral_House();
			for (int i = 0; i < Anims.Count(); ++i) {
				AnimClass const * anim = Anims[i];
				if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) {
					continue;
				}
				if (anim->Class->Damage <= 0.0) {
					continue;
				}
				BuildingClass const * b = anim->BuildingOwner;
				if (b != nullptr && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->House == neutral) {
					Cell const bc = b->Get_Cell();
					if (Dispatch_Responder(ROLE_FIRE, bc.X, bc.Y, b->Fetch_ID())) {
						break;
					}
				}
			}
		}
	}

	// Promotes TKMAIV to post-battle municipal recovery (AllClearTicks >= 180, inside existing MAX_RESPONDER_SLOTS = 5).
	void Poll_Recovery_Dispatches(bool ion_danger)
	{
		if (ion_danger || !Responders_Allowed() || !_State.IsUrbanTheater) {
			return;
		}
		if (_State.RoleCooldown[ROLE_RECOVERY] > 0u || Has_Active_Role(ROLE_RECOVERY, 1)) {
			return;
		}
		if (Unit_Type_For_Role(ROLE_RECOVERY) == nullptr) {
			return;
		}
		HouseClass const * neutral = Neutral_House();
		// 1. Prefer intact damaged Neutral civic structures in cleared sectors (AllClearTicks >= 180).
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr || b->House != neutral) {
				continue;
			}
			int const cap_hp = (static_cast<int>(b->Class->MaxStrength) * 80) / 100;
			if (b->Strength >= cap_hp) {
				continue;
			}
			Cell const bc = b->Get_Cell();
			UrbanDirectorMath::SectorCell const sc = UrbanDirector::Sector_At(bc);
			if (sc.AllClearTicks < static_cast<uint16_t>(RECOVERY_ALL_CLEAR_TICKS)
				|| sc.CombatHeat >= 120u || sc.FireHeat > 0u || Is_In_Active_Turret_Range(bc)) {
				continue;
			}
			if (Dispatch_Responder(ROLE_RECOVERY, bc.X, bc.Y, b->Fetch_ID())) {
				return;
			}
		}
		// 2. Otherwise inspect cratered/smudged road waypoints in cleared sectors.
		if (_State.WaypointCount > 0u) {
			uint32_t const start_i = Lcg_Next(_State.RngState) % _State.WaypointCount;
			int const probes = std::min<int>(static_cast<int>(_State.WaypointCount), 16);
			for (int k = 0; k < probes; ++k) {
				int32_t const packed = _State.Waypoints[(start_i + static_cast<uint32_t>(k)) % _State.WaypointCount];
				Cell const wc(static_cast<short>(packed >> 16), static_cast<short>(packed & 0xFFFF));
				if (!Cell_In_Play(wc) || Map[wc].Smudge == SMUDGE_NONE) {
					continue;
				}
				UrbanDirectorMath::SectorCell const sc = UrbanDirector::Sector_At(wc);
				if (sc.AllClearTicks < static_cast<uint16_t>(RECOVERY_ALL_CLEAR_TICKS)
					|| sc.CombatHeat >= 120u || sc.FireHeat > 0u || Is_In_Active_Turret_Range(wc)) {
					continue;
				}
				if (Dispatch_Responder(ROLE_RECOVERY, wc.X, wc.Y, -1)) {
					return;
				}
			}
		}
	}

	bool Has_Adjacent_Military(Cell const & cc)
	{
		HouseClass const * neutral = Neutral_House();
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->House == neutral) {
				continue;
			}
			if (Is_Stealthed_Techno(u)) {
				continue;
			}
			Cell const uc = u->Get_Cell();
			if (Chebyshev_Cells(cc.X, cc.Y, uc.X, uc.Y) <= 2) {
				return true;
			}
		}
		return false;
	}

	// Rule S2: calm egress out of newly formed GF_BASE_CORE (zero panic/sirens/flee tells).
	bool Step_Calm_Base_Egress(UnitClass * u, VehicleSlot & slot, Cell const & cc, UrbanGeofence::GeoQueryResult const & gq)
	{
		if (slot.StuckTicks >= ABANDONED_TIMEOUT_PRIORITY) {
			Despawn_Unit_Cleanly(u);
			slot = VehicleSlot();
			return true;
		}
		// Pick the nearest drivable road neighbor along monotonic egress (EgressOnly or Allow).
		int best_x = -1, best_y = -1;
		int best_depth = 999;
		for (int d = 0; d < 4; ++d) {
			Cell const nb(static_cast<short>(cc.X + ROAD_DX[d]), static_cast<short>(cc.Y + ROAD_DY[d]));
			if (!Road_Node(nb) || Has_Visible_Solid_Occupier(nb, u)) {
				continue;
			}
			UrbanGeofence::MovePermit const permit = UrbanDirector::Evaluate_Move(cc, nb, UrbanGeofence::AGENT_CAR_AMBIENT);
			if (permit == UrbanGeofence::MovePermit::Deny) {
				continue;
			}
			UrbanGeofence::GeoQueryResult const nq = UrbanDirector::Query_Geofence(nb);
			int const score_d = (permit == UrbanGeofence::MovePermit::Allow) ? -1 : static_cast<int>(nq.EgressDepth);
			if (score_d < best_depth) {
				best_depth = score_d;
				best_x = nb.X;
				best_y = nb.Y;
			}
		}
		if (best_x >= 0) {
			slot.WaitState = WAIT_NONE;
			slot.WaitTicks = 0u;
			slot.Phase = VPHASE_CRUISING;
			slot.GoalCellX = static_cast<int16_t>(best_x);
			slot.GoalCellY = static_cast<int16_t>(best_y);
			Cell const dest(static_cast<short>(best_x), static_cast<short>(best_y));
			u->Assign_Mission(MISSION_MOVE);
			u->Assign_Destination(&Map[dest]);
			return true;
		}
		if (gq.EgressDir8 < 8u) {
			Cell const nb(
				static_cast<short>(cc.X + UrbanDirectorMath::DIR8_DX[gq.EgressDir8]),
				static_cast<short>(cc.Y + UrbanDirectorMath::DIR8_DY[gq.EgressDir8]));
			if (Road_Node(nb)) {
				slot.GoalCellX = nb.X;
				slot.GoalCellY = nb.Y;
				u->Assign_Mission(MISSION_MOVE);
				u->Assign_Destination(&Map[nb]);
				return true;
			}
		}
		return false;
	}

	void Step_Slot(int slot_idx, VehicleSlot & slot, bool ion_danger)
	{
		if (slot.Phase == VPHASE_INACTIVE) {
			return;
		}
		HouseClass const * neutral = Neutral_House();
		UnitClass * u = Find_Unit_By_ID(slot.UnitID);
		if (u == nullptr) {
			Coord const last_c(static_cast<int>(slot.LastCellX) * LEPTONS_PER_CELL + 128,
				static_cast<int>(slot.LastCellY) * LEPTONS_PER_CELL + 128, 0);
			Release_Narrow_Reservation(slot.UnitID);
			Recall_Slot_Crew(slot, last_c, true);
			slot = VehicleSlot();
			return;
		}
		if (u->House != neutral || u->CommandeeredFrom != HOUSE_NONE) {
			Release_Narrow_Reservation(slot.UnitID);
			Recall_Slot_Crew(slot, u->Center_Coord(), false);
			slot = VehicleSlot();
			return;
		}

		++slot.AgeTicks;
		// Pause responder 450t abort timer while halted at active railway crossings (T-07).
		if (slot.Phase != VPHASE_RESPONDING || Should_Advance_Responder_Abort_Timer(slot.WaitState)) {
			++slot.StateTicks;
		}
		if (slot.YieldCooldown > 0u) {
			--slot.YieldCooldown;
		}
		if (slot.TransitCooldown > 0u) {
			--slot.TransitCooldown;
		}
		if (slot.StopSignCooldown > 0u) {
			--slot.StopSignCooldown;
		}

		// D4: never interrupt, halt, or timeout vehicles traversing a road Tube tunnel.
		if (u->CurrentTube >= TUBE_FIRST) {
			slot.StuckTicks = 0u;
			slot.WaitState = WAIT_NONE;
			slot.WaitTicks = 0u;
			Cell const tc = u->Get_Cell();
			slot.LastCellX = static_cast<int16_t>(tc.X);
			slot.LastCellY = static_cast<int16_t>(tc.Y);
			return;
		}

		Cell const cc = u->Get_Cell();
		bool const moved = (cc.X != slot.LastCellX || cc.Y != slot.LastCellY);
		if (moved) {
			slot.LastCellX = static_cast<int16_t>(cc.X);
			slot.LastCellY = static_cast<int16_t>(cc.Y);
			slot.StuckTicks = 0u;
			slot.Flags &= static_cast<uint8_t>(~VFLAG_TURNAROUND_OK);
		} else if (slot.WaitState == WAIT_NONE
			&& slot.Phase != VPHASE_SIGNAL_WAIT
			&& slot.Phase != VPHASE_ON_SCENE
			&& slot.Phase != VPHASE_STAGING
			&& slot.Phase != VPHASE_TRANSIT_STOP
			&& slot.Phase != VPHASE_ABANDONED) {
			if (slot.StuckTicks < 255u
				&& !((slot.Phase == VPHASE_CRUISING || slot.Phase == VPHASE_RETURNING
					|| slot.Phase == VPHASE_RESPONDING || slot.Phase == VPHASE_EVACUATING) && Is_In_Queue(u, cc))) {
				++slot.StuckTicks;
			}
			// Dead-end Tokyo LHT turnaround: arm VFLAG_TURNAROUND_OK on dead-end stall (strictly road-bound).
			if (slot.StuckTicks >= 30u && Is_Drivable_Road_Cell(cc)) {
				int sdx = 0, sdy = 0;
				if (Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy)) {
					Cell const fwd(static_cast<short>(cc.X + sdx), static_cast<short>(cc.Y + sdy));
					if (!Road_Node(fwd) || Has_Visible_Solid_Occupier(fwd, u)) {
						slot.Flags |= VFLAG_TURNAROUND_OK;
					}
				}
			}
		}

		bool const is_responder = (slot.Role != ROLE_AMBIENT);
		int const dist_goal = Manhattan_Cells(cc.X, cc.Y, slot.GoalCellX, slot.GoalCellY);

		// Legacy save migration: convert old VPHASE_SIGNAL_WAIT into orthogonal WaitState on VPHASE_CRUISING.
		if (slot.Phase == VPHASE_SIGNAL_WAIT) {
			slot.Phase = VPHASE_CRUISING;
			if (slot.WaitState == WAIT_NONE) {
				slot.WaitState = Check_Rail_Crossing_Active(u, slot, cc) ? WAIT_RAIL_CROSSING : WAIT_TRAFFIC_LIGHT;
				slot.WaitTicks = 0u;
			}
		}

		// Damaged ambient car pulls over so its driver bails out on foot away from the real threat (Rule S1).
		if (!is_responder && slot.Phase != VPHASE_ABANDONED) {
			int const max_hp = (u->Class != nullptr) ? static_cast<int>(u->Class->MaxStrength) : 100;
			if (Should_Car_Bailout(u->Strength, max_hp, slot.Flags)) {
				slot.Flags |= VFLAG_BAILED_OUT;
				Coord const car_c = u->Center_Coord();
				Coord threat_c(car_c.X + 512, car_c.Y + 512, car_c.Z);
				if (slot.SceneCellX != 0 || slot.SceneCellY != 0) {
					threat_c = Coord(static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
						static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128, car_c.Z);
				} else {
					int best_d = 11;
					for (int ui = 0; ui < Units.Count(); ++ui) {
						UnitClass const * other = Units[ui];
						if (other == nullptr || !other->IsActive || other->IsInLimbo || other->Strength <= 0 || other->House == neutral) {
							continue;
						}
						// Rule S1: Absolute Stealth Blindness on bailout threat scan.
						if (Is_Stealthed_Techno(other)) {
							continue;
						}
						int const d = Chebyshev_Cells(cc.X, cc.Y, other->Get_Cell().X, other->Get_Cell().Y);
						if (d < best_d) {
							best_d = d;
							threat_c = other->Center_Coord();
						}
					}
				}
				char const * const veh_ini = (u->Class != nullptr) ? u->Class->IniName : nullptr;
				if (SimCrowd::Spawn_Fleeing_Driver(car_c, threat_c, veh_ini)) {
					++_State.DriversBailed;
				}
				Release_Narrow_Reservation(slot.UnitID);
				slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
				slot.Phase = VPHASE_ABANDONED;
				slot.WaitState = WAIT_NONE;
				slot.WaitTicks = 0u;
				slot.StateTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				return;
			}
		}

		// Fast abandoned-car tow (AI-22): 120t default, 60t inside GF_BASE_CORE, near portals, or adjacent to military.
		if (slot.Phase == VPHASE_ABANDONED) {
			bool const near_portal = At_Exit(slot, cc) || Near_Any_Portal(cc, 2);
			bool const in_base = (UrbanDirector::Query_Geofence(cc).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u;
			bool const adj_mil = ((slot.StateTicks % 10u) == 0u || slot.StateTicks >= ABANDONED_TIMEOUT_PRIORITY) && Has_Adjacent_Military(cc);
			uint16_t const timeout = Compute_Abandoned_Timeout(in_base, near_portal, adj_mil);
			if (ion_danger || slot.StateTicks >= timeout) {
				Despawn_Unit_Cleanly(u);
				slot = VehicleSlot();
			}
			return;
		}

		// Ion storm sends ambient commuters home off the streets.
		if (!is_responder && ion_danger
			&& slot.Phase != VPHASE_RETURNING && slot.Phase != VPHASE_FLEEING
			&& slot.YieldCooldown == 0u) {
			Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
			return;
		}

		// Orthogonal WaitState handler (T-07): preserves Phase (RETURNING/RESPONDING/EVACUATING/CRUISING),
		// runs Check_Priority_Yield during waits, decouples 60t walker timeout, and uses zero Road_Leg BFS!
		if (slot.WaitState != WAIT_NONE) {
			if (slot.WaitTicks < 255u) {
				++slot.WaitTicks;
			}
			if (!is_responder && (slot.WaitTicks % 5u) == 0u && slot.WaitState != WAIT_RAIL_CROSSING
				&& Check_Priority_Yield(u, slot)) {
				return;
			}
			bool release = false;
			if (slot.WaitState == WAIT_RAIL_CROSSING) {
				release = !Check_Rail_Crossing_Active(u, slot, cc) && !Needs_Box_Clearance_Hold(u, slot, cc);
			} else if (slot.WaitState == WAIT_TRAFFIC_LIGHT) {
				if ((slot.WaitTicks % 5u) == 0u) {
					release = !Is_Held_By_Light(u, slot, cc) && !Check_Rail_Crossing_Active(u, slot, cc)
						&& !Needs_Box_Clearance_Hold(u, slot, cc);
				}
			} else if (slot.WaitState == WAIT_WALKER) {
				if (slot.WaitTicks >= 60u) {
					slot.YieldCooldown = std::max<uint8_t>(slot.YieldCooldown, 30u);
					release = true;
				} else if ((slot.WaitTicks % 5u) == 0u && !Is_Walker_Ahead(u, slot, cc)) {
					release = true;
				}
			} else if (slot.WaitState == WAIT_STOP_SIGN) {
				if (slot.WaitTicks >= static_cast<uint8_t>(STOP_SIGN_HOLD_TICKS)) {
					int sdx = 0, sdy = 0;
					Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy);
					if (slot.WaitTicks >= 45u || !Has_Cross_Traffic_Ahead(u, cc, sdx, sdy)) {
						slot.StopSignCooldown = 25u;
						release = true;
					}
				}
			} else if (slot.WaitState == WAIT_BOX_CLEAR) {
				int const max_box_wait = is_responder ? 15 : 45;
				if (slot.WaitTicks >= static_cast<uint8_t>(max_box_wait)) {
					release = !Check_Rail_Crossing_Active(u, slot, cc);
				} else if ((slot.WaitTicks % 5u) == 0u) {
					int sdx = 0, sdy = 0;
					Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy);
					release = !Needs_Box_Clearance_Hold(u, slot, cc)
						&& (!is_responder || !Has_Cross_Traffic_Ahead(u, cc, sdx, sdy));
				}
			} else if (slot.WaitState == WAIT_NARROW_BACKOFF) {
				if (slot.WaitTicks >= static_cast<uint8_t>(NARROW_BACKOFF_TICKS)) {
					release = true;
				}
			}
			if (!release) {
				return;
			}
			slot.WaitState = WAIT_NONE;
			slot.WaitTicks = 0u;
			Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
			return;
		}

		// Responder self-preservation (Rule S1 stealth-blind Count_Close_Hostiles).
		if (is_responder && (slot.Phase == VPHASE_RESPONDING || slot.Phase == VPHASE_ON_SCENE || slot.Phase == VPHASE_STAGING)
			&& (slot.StateTicks % 15u) == 0u) {
			int const max_hp = (u->Class != nullptr) ? static_cast<int>(u->Class->MaxStrength) : 100;
			if (Should_Responder_Retreat(u->Strength, max_hp, Count_Close_Hostiles(cc))) {
				if (slot.Role == ROLE_AMBULANCE && slot.PatientsOnboard > 0u) {
					Send_Ambulance_To_Hospital(u, slot);
				} else {
					Send_Vehicle_Home(u, slot, true, slot.SceneCellX, slot.SceneCellY);
				}
				return;
			}
		}

		// Ambulance evacuating stabilized patients to the nearest intact Hospital (or edge).
		if (slot.Phase == VPHASE_EVACUATING) {
			if ((slot.StateTicks % 75u) == 15u) {
				Emit_Event(RoadTraffic::EventKind::AmbulanceSiren, u->Center_Coord());
			}
			if (Check_Rail_Crossing_Active(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_RAIL_CROSSING);
				return;
			}
			if (Needs_Box_Clearance_Hold(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_BOX_CLEAR);
				return;
			}
			// Code-3 cautious red-light crossing: pause briefly only if cross-traffic is actively inside intersection.
			if (Is_Held_By_Light(u, slot, cc)) {
				int sdx = 0, sdy = 0;
				if (Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy) && Has_Cross_Traffic_Ahead(u, cc, sdx, sdy)) {
					Enter_Wait_State(u, slot, WAIT_BOX_CLEAR);
					return;
				}
			}
			if (Can_Despawn_At_Exit(slot, cc, dist_goal)) {
				_State.PatientsDelivered += static_cast<uint32_t>(slot.PatientsOnboard);
				_LastEvacCoord = u->Center_Coord();
				_HasLastEvacCoord = true;
				Trigger_Hospital_Pulse(u->Center_Coord());
				Emit_Event(RoadTraffic::EventKind::TriageChime, u->Center_Coord());
				Despawn_Unit_Cleanly(u);
				slot = VehicleSlot();
				return;
			}
			if (slot.AgeTicks >= slot.LifeTicks) {
				Despawn_Unit_Cleanly(u);
				slot = VehicleSlot();
				return;
			}
			if (slot.StuckTicks >= STUCK_LIMIT_TICKS || (dist_goal == 0 && slot.StateTicks >= 30u)) {
				slot.StuckTicks = 0u;
				Send_Ambulance_To_Hospital(u, slot);
			} else if ((slot.StateTicks % 10u) == 0u && (u->Locomotion == nullptr || !u->Locomotion->Is_Moving())) {
				Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Returning / fleeing vehicles despawn cleanly at their exit portal.
		if (slot.Phase == VPHASE_RETURNING || slot.Phase == VPHASE_FLEEING) {
			if (!is_responder && (slot.AgeTicks % 5u) == 0u && Check_Priority_Yield(u, slot)) {
				return;
			}
			if (Check_Rail_Crossing_Active(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_RAIL_CROSSING);
				return;
			}
			if (slot.Phase == VPHASE_RETURNING && !ion_danger && Is_Held_By_Light(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_TRAFFIC_LIGHT);
				return;
			}
			if (Needs_Box_Clearance_Hold(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_BOX_CLEAR);
				return;
			}
			if (Can_Despawn_At_Exit(slot, cc, dist_goal)) {
				Despawn_Unit_Cleanly(u);
				slot = VehicleSlot();
				return;
			}
			if (is_responder && slot.AgeTicks >= slot.LifeTicks) {
				Despawn_Unit_Cleanly(u);
				slot = VehicleSlot();
				return;
			}
			if (slot.StuckTicks >= STUCK_LIMIT_TICKS || (dist_goal == 0 && slot.StateTicks >= 30u)) {
				slot.StuckTicks = 0u;
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
			} else if ((slot.StateTicks % 10u) == 0u && (u->Locomotion == nullptr || !u->Locomotion->Is_Moving())) {
				Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Threat-aware upstream staging (VPHASE_STAGING): strobes ON, sirens MUTED.
		// Police (TKKOBV) deploys upstream TKPOLC cordon + GF_POLICE_CORDON fence; Fire/Ambu hold until Scene_Threat_State == Clear.
		if (slot.Phase == VPHASE_STAGING) {
			if (ion_danger || slot.StateTicks >= static_cast<uint16_t>(STAGING_MAX_WAIT_TICKS)) {
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				return;
			}
			Cell const scene_c(slot.SceneCellX, slot.SceneCellY);
			if (slot.Role == ROLE_POLICE) {
				Activate_Slot_Cordon(slot, cc);
				if ((slot.Flags & VFLAG_CREW_DEPLOYED) == 0u) {
					Coord const scene_coord(
						static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
						static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128, 0);
					if (SimCrowd::Deploy_Responder_Crew(slot.UnitID, SimCrowdMath::SROLE_POLICE, u->Center_Coord(), scene_coord, 2) > 0) {
						slot.Flags |= VFLAG_CREW_DEPLOYED;
					}
				}
				if ((slot.StateTicks % 15u) == 5u) {
					Coord const scene_coord(
						static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
						static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128, 0);
					SimCrowd::Herd_Away_From(scene_coord, u->Center_Coord(), 6 * LEPTONS_PER_CELL);
				}
			}
			if ((slot.StateTicks % 15u) == 0u) {
				bool const scene_clear = (UrbanDirector::Scene_Threat_State(scene_c) == UrbanDirectorMath::SceneThreatLevel::Clear)
					&& !Is_In_Active_Turret_Range(scene_c)
					&& Count_Close_Hostiles(scene_c) == 0;
				if (scene_clear) {
					// Building collapsed while staged: Fire leaves cleanly instead of advancing into rubble.
					if (slot.Role == ROLE_FIRE && slot.TargetBuildingID >= 0
						&& Find_Building_By_ID(slot.TargetBuildingID) == nullptr
						&& !Has_Active_Fire_Near(slot.SceneCellX, slot.SceneCellY, slot.TargetBuildingID)) {
						Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
						return;
					}
					if (slot.Role == ROLE_POLICE) {
						if (slot.StateTicks >= ON_SCENE_DURATION_TICKS) {
							Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
							return;
						}
					} else {
						Cell curb_cell = CELL_NONE;
						if (Allocate_Role_Curb_Slot(static_cast<VehicleRole>(slot.Role), cc.X, cc.Y, slot.SceneCellX, slot.SceneCellY, slot_idx, curb_cell)) {
							slot.GoalCellX = curb_cell.X;
							slot.GoalCellY = curb_cell.Y;
							slot.Phase = VPHASE_RESPONDING;
							slot.StateTicks = 0u;
							Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
						} else {
							Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
						}
						return;
					}
				}
			}
			return;
		}

		// Responder en route to incident: Code-3 cautious red-light crossing, respects active rail crossings,
		// stages 6..9 cells upstream if scene is Hot/turret-covered, pauses 450t abort timer at rail crossings.
		if (slot.Phase == VPHASE_RESPONDING) {
			if (ion_danger) {
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				return;
			}
			if (slot.Role != ROLE_RECOVERY && (slot.StateTicks % 75u) == 25u) {
				Emit_Responder_Siren(static_cast<VehicleRole>(slot.Role), u->Center_Coord());
			}
			if (Check_Rail_Crossing_Active(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_RAIL_CROSSING);
				return;
			}
			if (Needs_Box_Clearance_Hold(u, slot, cc)) {
				Enter_Wait_State(u, slot, WAIT_BOX_CLEAR);
				return;
			}
			if (slot.Role == ROLE_RECOVERY) {
				if (Is_Held_By_Light(u, slot, cc)) {
					Enter_Wait_State(u, slot, WAIT_TRAFFIC_LIGHT);
					return;
				}
			} else if (Is_Held_By_Light(u, slot, cc)) {
				int sdx = 0, sdy = 0;
				if (Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy) && Has_Cross_Traffic_Ahead(u, cc, sdx, sdy)) {
					Enter_Wait_State(u, slot, WAIT_BOX_CLEAR);
					return;
				}
			}

			Cell const scene_c(slot.SceneCellX, slot.SceneCellY);
			int const cheb_scene = Chebyshev_Cells(cc.X, cc.Y, slot.SceneCellX, slot.SceneCellY);
			uint16_t const scene_heat = UrbanDirector::Sector_At(scene_c).CombatHeat;
			bool const in_turret = Is_In_Active_Turret_Range(scene_c);
			uint8_t const scene_threat = static_cast<uint8_t>(UrbanDirector::Scene_Threat_State(scene_c));
			bool const scene_unsafe = Should_Stage_Responder(scene_heat, in_turret, scene_threat);

			// Never enter active combat killzones or turret rings: hold at 6..9 cell upstream staging point.
			if (scene_unsafe && (dist_goal <= 2 || (cheb_scene >= STAGING_MIN_CELLS && cheb_scene <= STAGING_MAX_CELLS))) {
				if (slot.Role == ROLE_RECOVERY || slot.Role == ROLE_SWEEPER) {
					Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
					return;
				}
				slot.Phase = VPHASE_STAGING;
				slot.StateTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				if (slot.Role == ROLE_POLICE) {
					Activate_Slot_Cordon(slot, cc);
				}
				return;
			}

			int const max_scene_reach = (slot.Role == ROLE_POLICE) ? 6 : 4;
			// If combat cooled while en route to an upstream staging cell, smoothly retarget to the actual incident curb.
			if (!scene_unsafe && (slot.StateTicks % 15u) == 0u
				&& Chebyshev_Cells(slot.GoalCellX, slot.GoalCellY, slot.SceneCellX, slot.SceneCellY) > max_scene_reach) {
				if (slot.Role == ROLE_FIRE && slot.TargetBuildingID >= 0
					&& Find_Building_By_ID(slot.TargetBuildingID) == nullptr
					&& !Has_Active_Fire_Near(slot.SceneCellX, slot.SceneCellY, slot.TargetBuildingID)) {
					Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
					return;
				}
				Cell curb_cell = CELL_NONE;
				if (Allocate_Role_Curb_Slot(static_cast<VehicleRole>(slot.Role), cc.X, cc.Y, slot.SceneCellX, slot.SceneCellY, slot_idx, curb_cell)
					&& (curb_cell.X != slot.GoalCellX || curb_cell.Y != slot.GoalCellY)) {
					slot.GoalCellX = curb_cell.X;
					slot.GoalCellY = curb_cell.Y;
					slot.StuckTicks = 0u;
					Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
					return;
				}
			}

			if (!scene_unsafe && (dist_goal <= 2 || Manhattan_Cells(cc.X, cc.Y, slot.SceneCellX, slot.SceneCellY) <= 3)) {
				if (cheb_scene > max_scene_reach) {
					if (slot.Role == ROLE_FIRE && slot.TargetBuildingID >= 0
						&& Find_Building_By_ID(slot.TargetBuildingID) == nullptr
						&& !Has_Active_Fire_Near(slot.SceneCellX, slot.SceneCellY, slot.TargetBuildingID)) {
						Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
						return;
					}
					Cell curb_cell = CELL_NONE;
					if (Allocate_Role_Curb_Slot(static_cast<VehicleRole>(slot.Role), cc.X, cc.Y, slot.SceneCellX, slot.SceneCellY, slot_idx, curb_cell)
						&& (curb_cell.X != slot.GoalCellX || curb_cell.Y != slot.GoalCellY)) {
						slot.GoalCellX = curb_cell.X;
						slot.GoalCellY = curb_cell.Y;
						slot.StuckTicks = 0u;
						Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
						return;
					}
					if (slot.Role != ROLE_POLICE || cheb_scene > POLICE_WALK_CELLS) {
						Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
						return;
					}
				}
				slot.Phase = VPHASE_ON_SCENE;
				slot.StateTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				if (slot.Role == ROLE_POLICE) {
					Activate_Slot_Cordon(slot, cc);
				}
				SimCrowdMath::SimRole const crew_role = Sim_Role_For_Vehicle(static_cast<VehicleRole>(slot.Role));
				if (crew_role != SimCrowdMath::SROLE_CIVILIAN && (slot.Flags & VFLAG_CREW_DEPLOYED) == 0u) {
					Coord const scene_coord(
						static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
						static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128,
						0);
					if (SimCrowd::Deploy_Responder_Crew(slot.UnitID, crew_role, u->Center_Coord(), scene_coord, 2) > 0) {
						slot.Flags |= VFLAG_CREW_DEPLOYED;
					}
				}
				return;
			}
			if (slot.StuckTicks >= STUCK_LIMIT_TICKS || slot.StateTicks >= 450u) {
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				return;
			}
			if ((slot.StateTicks % 10u) == 0u && (u->Locomotion == nullptr || !u->Locomotion->Is_Moving())) {
				Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Responder performing active scene work.
		if (slot.Phase == VPHASE_ON_SCENE) {
			if ((slot.StateTicks % 12u) == 6u) {
				Perform_On_Scene_Work(u, slot);
			}
			// Early departure on building collapse (Fire/Recovery): don't spray empty rubble for 16 s.
			if ((slot.Role == ROLE_FIRE || slot.Role == ROLE_RECOVERY)
				&& slot.TargetBuildingID >= 0 && slot.StateTicks >= 30u && (slot.StateTicks % 15u) == 0u
				&& Find_Building_By_ID(slot.TargetBuildingID) == nullptr
				&& (slot.Role == ROLE_RECOVERY || !Has_Active_Fire_Near(slot.SceneCellX, slot.SceneCellY, slot.TargetBuildingID))) {
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				return;
			}
			bool const ambu_full = (slot.Role == ROLE_AMBULANCE && slot.PatientsOnboard >= MAX_PATIENTS_PER_AMBULANCE && slot.StateTicks >= 45u);
			// The car waits for officers whose scene is a walk away.
			int const walk = slot.Role != ROLE_POLICE ? 0 : SimCrowdMath::Dist2D_Leptons(
				(slot.SceneCellX - cc.X) * LEPTONS_PER_CELL, (slot.SceneCellY - cc.Y) * LEPTONS_PER_CELL) / LEPTONS_PER_CELL;
			int const work_ends = ON_SCENE_DURATION_TICKS + Crew_Way_There(walk);
			if (Crew_Way_Back(walk) > 0 && slot.StateTicks >= work_ends) {
				Recall_Slot_Crew(slot, u->Center_Coord(), false);
			}
			if (ambu_full || slot.StateTicks >= work_ends + Crew_Way_Back(walk) || ion_danger) {
				if (slot.Role == ROLE_AMBULANCE && slot.PatientsOnboard > 0u) {
					Send_Ambulance_To_Hospital(u, slot);
				} else {
					Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				}
			}
			return;
		}

		// Ambient car yielding to military convoy / harvester / Code-3 siren.
		if (slot.Phase == VPHASE_YIELDING) {
			if (slot.StateTicks >= 36u || (u->Locomotion != nullptr && !u->Locomotion->Is_Moving())) {
				Drive_On(u, slot, cc);
			}
			return;
		}

		// Transit vehicle (taxi / shuttle / bus) brief curb stop dropping off commuters directly into SimCrowd.
		// Never also post Post_Transit_Arrival(kind=2) for the same stop (eliminates double-spawning).
		if (slot.Phase == VPHASE_TRANSIT_STOP) {
			slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
			// AI-22: run Check_Priority_Yield during TRANSIT_STOP so transit vehicles immediately clear out for armies/sirens!
			if ((slot.StateTicks % 5u) == 0u && Check_Priority_Yield(u, slot)) {
				return;
			}
			if (slot.StateTicks == 12u) {
				UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(cc);
				bool const curb_ok = (gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_HARD_CIV_EXCLUDE
					| UrbanGeofence::GF_MAP_EXCLUDE | UrbanGeofence::GF_MAP_NO_SPAWN)) == 0u
					&& UrbanDirector::Scene_Threat_State(cc) != UrbanDirectorMath::SceneThreatLevel::Hot;
				if (curb_ok) {
					int const drop_n = static_cast<int>(Lcg_Range(_State.RngState, 1, 2));
					int const spawned = SimCrowd::Spawn_Commuters_At(u->Center_Coord(), drop_n);
					if (spawned > 0) {
						++_State.TransitStops;
					}
				}
			}
			if (slot.StateTicks >= 45u) {
				slot.TransitCooldown = 180u;
				Drive_On(u, slot, cc);
			}
			return;
		}

		// Rule S2: calm monotonic egress when caught inside a newly formed GF_BASE_CORE (zero panic/sirens).
		if (!is_responder && (slot.AgeTicks % 6u) == 0u) {
			UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(cc);
			if ((gq.LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u) {
				if (Step_Calm_Base_Egress(u, slot, cc, gq)) {
					return;
				}
			}
		}

		// Ambient cruising: check active Police cordons and divert away from active emergency zones.
		if ((slot.AgeTicks % 10u) == 0u) {
			int cord_x = 0, cord_y = 0;
			if (Is_Cell_Blocked_By_Police_Cordon(cc.X, cc.Y, cord_x, cord_y)
				|| Is_Cell_Blocked_By_Police_Cordon(slot.GoalCellX, slot.GoalCellY, cord_x, cord_y)) {
				slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
				if (Pick_Cruise_Waypoint(u, slot)) {
					Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
				} else {
					Send_Vehicle_Home(u, slot, true, cord_x, cord_y);
				}
				return;
			}
		}

		// Transit curb stop: either an intermodal rail->taxi/shuttle station pickup arrival (VFLAG_TRANSIT_PICKUP)
		// or a regular stop at a TKYBUS01..06 / intact station in a calm local ward (Rule S3).
		if ((slot.Flags & VFLAG_TRANSIT_CAPABLE) != 0u
			&& slot.TransitCooldown == 0u
			&& UrbanDirector::District_Alert_At(cc).Level <= static_cast<uint8_t>(UrbanDirectorMath::DistrictAlertLevel::Caution)
			&& !Is_Beside_Signal(cc)
			&& ((((slot.Flags & VFLAG_TRANSIT_PICKUP) != 0u) && dist_goal <= 2)
				|| ((slot.AgeTicks % 6u) == 0u && Near_Transit_Curb(cc.X, cc.Y)))) {
			slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
			slot.Phase = VPHASE_TRANSIT_STOP;
			slot.StateTicks = 0u;
			u->Assign_Mission(MISSION_GUARD);
			u->Assign_Destination(nullptr);
			if (u->Locomotion != nullptr) {
				u->Locomotion->Stop_Moving();
			}
			return;
		}

		if (slot.AgeTicks >= slot.LifeTicks) {
			Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
			return;
		}
		if ((slot.AgeTicks % 5u) == 0u && Check_Priority_Yield(u, slot)) {
			return;
		}
		if ((slot.AgeTicks % 3u) == 0u && slot.YieldCooldown == 0u && Is_Walker_Ahead(u, slot, cc)) {
			Enter_Wait_State(u, slot, WAIT_WALKER);
			return;
		}
		if (Check_Rail_Crossing_Active(u, slot, cc)) {
			Enter_Wait_State(u, slot, WAIT_RAIL_CROSSING);
			return;
		}
		if (Is_Held_By_Light(u, slot, cc)) {
			Enter_Wait_State(u, slot, WAIT_TRAFFIC_LIGHT);
			return;
		}
		if (Needs_Box_Clearance_Hold(u, slot, cc)) {
			Enter_Wait_State(u, slot, WAIT_BOX_CLEAR);
			return;
		}
		// TKYSTOP01..04 rolling 10-tick stop + cross-traffic yield.
		if (slot.StopSignCooldown == 0u && (u->Locomotion == nullptr || u->Locomotion->Head_To_Coord().As_Cell() == cc)) {
			int sdx = 0, sdy = 0;
			if (Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy) && RoadSignals::Has_Stop_Sign(cc, sdx, sdy)) {
				Enter_Wait_State(u, slot, WAIT_STOP_SIGN);
				return;
			}
		}
		// NRD1 narrow-alley directional reservation + 15-tick backoff on head-on conflict (T-04).
		if (_State.IsUrbanTheater && (slot.AgeTicks % 4u) == 0u) {
			int sdx = 0, sdy = 0;
			if (Get_Immediate_Step_Dir(u, slot, cc, sdx, sdy) && Check_Or_Claim_Narrow_Segment(u, slot, cc, sdx, sdy)) {
				Enter_Wait_State(u, slot, WAIT_NARROW_BACKOFF);
				return;
			}
		}

		if (dist_goal <= 2 || slot.StuckTicks >= 60u) {
			slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
			bool budget_hit = false;
			if (Pick_Cruise_Waypoint(u, slot) && (Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY, &budget_hit) || budget_hit)) {
				Set_Stranded_Retries(slot, 0u);
			} else if (slot.StuckTicks >= STUCK_LIMIT_TICKS) {
				slot.StuckTicks = 0u;
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
			}
		} else {
			bool advance_leg = false;
			if (u->NavCom != nullptr) {
				Cell const leg_c = u->NavCom->Center_Coord().As_Cell();
				if (leg_c.X != slot.GoalCellX || leg_c.Y != slot.GoalCellY) {
					int const d_leg = Manhattan_Cells(cc.X, cc.Y, leg_c.X, leg_c.Y);
					if (d_leg <= 1) {
						advance_leg = true;
					}
				}
			}
			if (advance_leg || ((slot.StateTicks % 45u) == 0u && (u->Locomotion == nullptr || !u->Locomotion->Is_Moving()))) {
				bool budget_hit = false;
				if (!Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY, &budget_hit) && !budget_hit && slot.StuckTicks >= STUCK_LIMIT_TICKS) {
					slot.StuckTicks = 0u;
					Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				}
			}
		}
	}

	InfantryClass * Find_Infantry_By_ID(int32_t id)
	{
		if (id < 0) {
			return nullptr;
		}
		for (int i = 0; i < Infantry.Count(); ++i) {
			InfantryClass * inf = Infantry[i];
			if (inf != nullptr && inf->IsActive && !inf->IsInLimbo && inf->Strength > 0 && inf->Fetch_ID() == id) {
				return inf;
			}
		}
		return nullptr;
	}

	void Despawn_Infantry_Cleanly(InfantryClass * inf)
	{
		if (inf == nullptr || !inf->IsActive || inf->IsInLimbo) {
			return;
		}
		inf->Mark(MARK_UP);
		inf->Delete_Me();
	}

	bool Is_Violent_Riot_Incident(SimCrowdMath::IncidentKind kind)
	{
		return kind == SimCrowdMath::INC_FATALITY
			|| kind == SimCrowdMath::INC_COLLAPSE
			|| kind == SimCrowdMath::INC_BURN
			|| kind == SimCrowdMath::INC_INJURY;
	}

	int Count_Heavy_Armor_Near(Cell const & at, HouseClass const * house)
	{
		int count = 0;
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr) {
				continue;
			}
			if (u->House != house || Is_Stealthed_Techno(u) || !u->Is_Weapon_Equipped()) {
				continue;
			}
			bool const heavy = (u->Class->MaxStrength >= 300)
				|| (u->Class->Armor == ARMOR_STEEL || u->Class->Armor == ARMOR_CONCRETE);
			if (heavy && Chebyshev_Cells(at.X, at.Y, u->Get_Cell().X, u->Get_Cell().Y) <= 4) {
				++count;
			}
		}
		return count;
	}

	// Anti-suicide TKRIOT target validation (Rule S1 stealth blindness + no ConYard/turret/heavy-armor/Heat>=600 suicide).
	bool Is_Safe_Riot_Target(FootClass const * cand)
	{
		if (cand == nullptr || !cand->IsActive || cand->IsInLimbo || cand->Strength <= 0) {
			return false;
		}
		Cell const cc = cand->Get_Cell();
		bool const in_base = (UrbanDirector::Query_Geofence(cc).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u;
		bool const in_turret = Is_In_Active_Turret_Range(cc);
		uint16_t const heat = UrbanDirector::Sector_At(cc).CombatHeat;
		int const heavy_armor = Count_Heavy_Armor_Near(cc, cand->House);
		return Is_Safe_Riot_Target_Pure(
			cand->Cloak == UNCLOAKED,
			cand->Is_Using_Stealth(),
			in_base,
			in_turret,
			heat,
			heavy_armor);
	}

	FootClass * Resolve_Exact_Attacker(int rtti, int32_t id, HouseClass const * expected_house, int cx, int cy, int radius_cells)
	{
		if (id < 0 || expected_house == nullptr) {
			return nullptr;
		}
		if (rtti == static_cast<int>(RTTI_INFANTRY)) {
			InfantryClass * inf = Find_Infantry_By_ID(id);
			if (inf != nullptr && inf->House == expected_house && inf->Class != nullptr && !inf->Class->IsCivilian
				&& Is_Safe_Riot_Target(inf)) {
				Cell const cc = inf->Get_Cell();
				if (Chebyshev_Cells(cx, cy, cc.X, cc.Y) <= radius_cells) {
					return inf;
				}
			}
		} else if (rtti == static_cast<int>(RTTI_UNIT)) {
			UnitClass * u = Find_Unit_By_ID(id);
			if (u != nullptr && u->House == expected_house && u->Class != nullptr && !RoadTraffic::Is_Managed_Unit(id)
				&& Is_Safe_Riot_Target(u)) {
				Cell const cc = u->Get_Cell();
				if (Chebyshev_Cells(cx, cy, cc.X, cc.Y) <= radius_cells) {
					return u;
				}
			}
		}
		return nullptr;
	}

	FootClass * Find_Aggressor_Techno_Near(int house_idx, int cx, int cy, int radius_cells, int preferred_rtti = static_cast<int>(RTTI_NONE), int32_t preferred_id = -1)
	{
		if (house_idx < 0 || house_idx >= Houses.Count()) {
			return nullptr;
		}
		HouseClass const * aggressor = Houses[house_idx];
		if (aggressor == nullptr) {
			return nullptr;
		}
		// Always prioritize the exact validated attacker recorded on the incident before scanning nearby armed hostiles.
		if (FootClass * exact = Resolve_Exact_Attacker(preferred_rtti, preferred_id, aggressor, cx, cy, radius_cells)) {
			return exact;
		}
		FootClass * best_armed = nullptr;
		int best_armed_d = radius_cells + 1;
		for (int i = 0; i < Infantry.Count(); ++i) {
			InfantryClass * cand = Infantry[i];
			if (cand == nullptr || !cand->IsActive || cand->IsInLimbo || cand->Strength <= 0 || cand->Class == nullptr) {
				continue;
			}
			if (cand->House != aggressor || cand->Class->IsCivilian || !cand->Is_Weapon_Equipped() || !Is_Safe_Riot_Target(cand)) {
				continue;
			}
			Cell const cc = cand->Get_Cell();
			int const d = Chebyshev_Cells(cx, cy, cc.X, cc.Y);
			if (d <= radius_cells && d < best_armed_d) {
				best_armed_d = d;
				best_armed = cand;
			}
		}
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * cand = Units[i];
			if (cand == nullptr || !cand->IsActive || cand->IsInLimbo || cand->Strength <= 0 || cand->Class == nullptr) {
				continue;
			}
			if (cand->House != aggressor || RoadTraffic::Is_Managed_Unit(cand->Fetch_ID())) {
				continue;
			}
			// Never fall back to unarmed harvesters/MCVs/utility vehicles or unsafe heavy-armor blobs.
			if (!cand->Is_Weapon_Equipped() || cand->Class->IsToHarvest
				|| (cand->Class->DeploysInto != NULL && cand->Class->DeploysInto->IsConstructionYard)
				|| !Is_Safe_Riot_Target(cand)) {
				continue;
			}
			Cell const cc = cand->Get_Cell();
			int const d = Chebyshev_Cells(cx, cy, cc.X, cc.Y);
			if (d <= radius_cells && d < best_armed_d) {
				best_armed_d = d;
				best_armed = cand;
			}
		}
		return best_armed;
	}

	bool Can_Mobilize_Riot_Police(void)
	{
		if (!_State.IsUrbanTheater || !Responders_Allowed()) {
			return false;
		}
		if (Has_Intact_Station_For_Role(ROLE_POLICE)) {
			return true;
		}
		// Require a real intact Police Station or an intact Tokyo urban district (never rural/snow maps).
		return _State.UrbanHubCount >= 4u && _State.StationsDestroyed == 0u;
	}

	// The street in front of the nearest MZONE_INFANTRY-reachable police station, else the nearest reachable road edge.
	int Pick_Riot_Portal(int x, int y, int max_dist)
	{
		Cell target_cell(static_cast<short>(x), static_cast<short>(y));
		if (!Cell_In_Play(target_cell) || Map[target_cell].Passability == PASSABLE_NO || Map[target_cell].Passability == PASSABLE_BLOCKED) {
			Cell alt = target_cell;
			if (Find_Nearest_Drivable_Cell(x, y, 4, alt)) {
				target_cell = alt;
			}
		}
		bool const check_zone = Cell_In_Play(target_cell)
			&& Map[target_cell].Passability != PASSABLE_NO
			&& Map[target_cell].Passability != PASSABLE_BLOCKED;

		int best = -1;
		int best_dist = 0;
		bool best_is_station = false;
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			bool const is_station = (p.Flags & PFLAG_POLICE_STATION) != 0u;
			if ((p.Flags & PFLAG_VALID) == 0u || (!is_station && (p.Flags & PFLAG_EDGE) == 0u)) {
				continue;
			}
			int const dist = Chebyshev_Cells(x, y, p.CellX, p.CellY);
			if (dist > max_dist) {
				continue;
			}
			Cell const pc(p.CellX, p.CellY);
			if (check_zone && !Map.Is_Same_Cell_Zone(pc, target_cell, MZONE_INFANTRY, false, false, false)) {
				continue;
			}
			if (best < 0 || (is_station && !best_is_station) || (is_station == best_is_station && dist < best_dist)) {
				best = static_cast<int>(i);
				best_dist = dist;
				best_is_station = is_station;
			}
		}
		return best;
	}

	// Reads real attacker identity and UINC_AI_ACCIDENTAL from UrbanDirector::Recent_Incident* (C-06, AI-16).
	// Matches closest frame to target_frame (preferring <= 15 ticks delta) so an unrelated newer accidental
	// squish cannot shadow an earlier intentional kill.
	bool Lookup_Urban_Incident_For_House(int house_idx, int sx, int sy, uint32_t target_frame, int & out_rtti, int32_t & out_id, bool & out_ai_accidental)
	{
		out_rtti = static_cast<int>(RTTI_NONE);
		out_id = -1;
		out_ai_accidental = false;
		int const ucnt = UrbanDirector::Recent_Incident_Count();
		uint32_t const now = static_cast<uint32_t>(std::max<int>(Frame, 0));
		int best_idx = -1;
		uint32_t best_dt = 0xFFFFFFFFu;
		int best_dist = 99;
		for (int i = 0; i < ucnt; ++i) {
			UrbanDirectorMath::UrbanIncident const * uinc = UrbanDirector::Recent_Incident(i);
			if (uinc == nullptr || uinc->InstigatorHouse != house_idx) {
				continue;
			}
			if (now >= uinc->Frame && (now - uinc->Frame) > 450u) {
				continue;
			}
			int const ucx = uinc->X / LEPTONS_PER_CELL;
			int const ucy = uinc->Y / LEPTONS_PER_CELL;
			int const dist = Chebyshev_Cells(ucx, ucy, sx, sy);
			if (dist > 6) {
				continue;
			}
			uint32_t const dt = (uinc->Frame >= target_frame) ? (uinc->Frame - target_frame) : (target_frame - uinc->Frame);
			if (dt > 15u && best_dt <= 15u) {
				continue;
			}
			if (best_idx < 0 || dt < best_dt || (dt == best_dt && dist < best_dist)) {
				best_idx = i;
				best_dt = dt;
				best_dist = dist;
			}
		}
		if (best_idx < 0) {
			return false;
		}
		UrbanDirectorMath::UrbanIncident const * matched = UrbanDirector::Recent_Incident(best_idx);
		out_ai_accidental = (matched != nullptr && (matched->Flags & UrbanDirectorMath::UINC_AI_ACCIDENTAL) != 0u);
		UrbanDirector::Recent_Incident_Attacker(best_idx, out_rtti, out_id);
		return true;
	}

	void Trigger_Riot_Squad_Withdrawal(int16_t aggressor_house)
	{
		for (RiotSlot & member : _State.RiotSlots) {
			if (member.Active != 0u && member.AggressorHouse == aggressor_house) {
				member.LifeTicks = std::min(member.LifeTicks, member.AgeTicks);
				member.Engaging = 0u;
			}
		}
	}

	bool Dispatch_Riot_Squad(int house_idx, int scene_x, int scene_y, int attacker_rtti = static_cast<int>(RTTI_NONE), int32_t attacker_id = -1)
	{
		if (!Can_Mobilize_Riot_Police()) {
			return false;
		}
		Cell const scene_c(static_cast<short>(scene_x), static_cast<short>(scene_y));
		if (UrbanDirector::Sector_At(scene_c).CombatHeat >= HOT_COMBAT_HEAT
			|| (UrbanDirector::Query_Geofence(scene_c).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u
			|| Is_In_Active_Turret_Range(scene_c)) {
			return false;
		}
		Resolve_Roster();
		HouseClass * neutral = Neutral_House();
		if (neutral == nullptr || _Roster.RiotPolice == nullptr) {
			return false;
		}
		int const portal_idx = Pick_Riot_Portal(scene_x, scene_y, RIOT_MARCH_CELLS);
		if (portal_idx < 0) {
			return false;
		}
		int const spawn_cx = _State.Portals[portal_idx].CellX;
		int const spawn_cy = _State.Portals[portal_idx].CellY;

		int deployed = 0;
		for (int i = 0; i < MAX_RIOT_SLOTS && deployed < 2; ++i) {
			if (_State.RiotSlots[i].Active != 0u) {
				continue;
			}
			Cell place_c(static_cast<short>(spawn_cx), static_cast<short>(spawn_cy));
			if (!Find_Nearest_Drivable_Cell(spawn_cx + deployed, spawn_cy, 4, place_c)) {
				continue;
			}
			InfantryClass * officer = new InfantryClass(_Roster.RiotPolice, neutral);
			if (officer == nullptr) {
				continue;
			}
			Coord coord(place_c, 0);
			coord.Z = Map.Get_Height_GL(coord);
			ScenarioInit++;
			bool const placed = officer->Unlimbo(coord, DIR_S);
			ScenarioInit--;
			if (!placed) {
				delete officer;
				continue;
			}

			RiotSlot & rs = _State.RiotSlots[i];
			rs = RiotSlot();
			rs.InfantryID = officer->Fetch_ID();
			rs.AggressorHouse = static_cast<int16_t>(house_idx);
			rs.SceneCellX = static_cast<int16_t>(scene_x);
			rs.SceneCellY = static_cast<int16_t>(scene_y);
			rs.LifeTicks = static_cast<uint16_t>(900 + RIOT_MARCH_TICKS_PER_CELL * Chebyshev_Cells(spawn_cx, spawn_cy, scene_x, scene_y));
			rs.Active = 1u;

			FootClass * tgt = Find_Aggressor_Techno_Near(house_idx, scene_x, scene_y, RIOT_ENGAGE_RADIUS_CELLS, attacker_rtti, attacker_id);
			if (tgt != nullptr) {
				rs.Engaging = 1u;
				officer->Assign_Mission(MISSION_ATTACK);
				officer->Assign_Target(tgt);
			} else {
				Cell move_c(static_cast<short>(scene_x), static_cast<short>(scene_y));
				if (Find_Nearest_Drivable_Cell(scene_x, scene_y, 4, move_c)) {
					officer->Assign_Mission(MISSION_MOVE);
					officer->Assign_Destination(&Map[move_c]);
				}
			}
			++deployed;
		}

		if (deployed > 0) {
			_State.RiotCooldown = RIOT_COOLDOWN_TICKS;
			++_State.RiotDispatches;
			Coord sc(scene_x * LEPTONS_PER_CELL + 128, scene_y * LEPTONS_PER_CELL + 128, 0);
			sc.Z = Map.Get_Height_GL(sc);
			_LastRiotCoord = sc;
			_HasLastRiotCoord = true;
			Emit_Event(RoadTraffic::EventKind::PoliceSiren, sc);
			return true;
		}
		return false;
	}

	void Step_Riot_Slot(int, RiotSlot & rs, bool ion_danger)
	{
		if (rs.Active == 0u) {
			return;
		}
		HouseClass const * neutral = Neutral_House();
		InfantryClass * officer = Find_Infantry_By_ID(rs.InfantryID);
		if (officer == nullptr || officer->House != neutral) {
			// Partner loss triggers coherent withdrawal of any remaining outmatched officer if hot.
			int16_t const agg_h = rs.AggressorHouse;
			Cell const sc(rs.SceneCellX, rs.SceneCellY);
			rs = RiotSlot();
			if (UrbanDirector::Sector_At(sc).CombatHeat >= HOT_COMBAT_HEAT) {
				Trigger_Riot_Squad_Withdrawal(agg_h);
			}
			return;
		}
		++rs.AgeTicks;
		int const max_hp = (officer->Class != nullptr) ? static_cast<int>(officer->Class->MaxStrength) : 140;
		Cell const oc = officer->Get_Cell();
		bool const outmatched = (UrbanDirector::Sector_At(oc).CombatHeat >= HOT_COMBAT_HEAT)
			|| (UrbanDirector::Query_Geofence(oc).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u
			|| Is_In_Active_Turret_Range(oc)
			|| (rs.AggressorHouse >= 0 && rs.AggressorHouse < Houses.Count()
				&& Count_Heavy_Armor_Near(oc, Houses[rs.AggressorHouse]) >= 2);
		if (outmatched || Should_Riot_Retreat(officer->Strength, max_hp, rs.AgeTicks, rs.LifeTicks, rs.IdleTicks, ion_danger)) {
			// Coherent squad withdrawal: all officers targeting this house withdraw together.
			bool const newly_retreating = (rs.AgeTicks < rs.LifeTicks);
			rs.LifeTicks = std::min(rs.LifeTicks, rs.AgeTicks);
			rs.Engaging = 0u;
			if (newly_retreating) {
				Trigger_Riot_Squad_Withdrawal(rs.AggressorHouse);
			}
			int const way = rs.AgeTicks - rs.LifeTicks;
			int const home = Pick_Riot_Portal(oc.X, oc.Y, MAP_CELL_W);
			if (home < 0 || way >= RIOT_WITHDRAW_TICKS
				|| Chebyshev_Cells(oc.X, oc.Y, _State.Portals[home].CellX, _State.Portals[home].CellY) <= 1) {
				Despawn_Infantry_Cleanly(officer);
				rs = RiotSlot();
			} else if (way % 45 == 0) {
				officer->Assign_Target(nullptr);
				officer->Assign_Mission(MISSION_MOVE);
				officer->Assign_Destination(&Map[Cell(_State.Portals[home].CellX, _State.Portals[home].CellY)]);
			}
			return;
		}

		if ((rs.AgeTicks % 10u) != 0u) {
			return;
		}
		// Keep tracking the officer's already-serialized TarCom if it remains a safe valid aggressor in range,
		// otherwise acquire the nearest safe armed combat threat from the aggressor house.
		FootClass * tgt = nullptr;
		if (officer->TarCom != nullptr && rs.AggressorHouse >= 0 && rs.AggressorHouse < Houses.Count()) {
			HouseClass const * aggressor = Houses[rs.AggressorHouse];
			int const cur_rtti = static_cast<int>(officer->TarCom->RTTI);
			if (cur_rtti == static_cast<int>(RTTI_INFANTRY) || cur_rtti == static_cast<int>(RTTI_UNIT)) {
				int32_t const cur_id = officer->TarCom->Fetch_ID();
				tgt = Resolve_Exact_Attacker(cur_rtti, cur_id, aggressor, oc.X, oc.Y, RIOT_ENGAGE_RADIUS_CELLS);
				if (tgt == nullptr) {
					tgt = Resolve_Exact_Attacker(cur_rtti, cur_id, aggressor, rs.SceneCellX, rs.SceneCellY, RIOT_ENGAGE_RADIUS_CELLS);
				}
			}
		}
		if (tgt == nullptr) {
			tgt = Find_Aggressor_Techno_Near(rs.AggressorHouse, oc.X, oc.Y, RIOT_ENGAGE_RADIUS_CELLS);
		}
		if (tgt == nullptr) {
			tgt = Find_Aggressor_Techno_Near(rs.AggressorHouse, rs.SceneCellX, rs.SceneCellY, RIOT_ENGAGE_RADIUS_CELLS);
		}
		if (tgt != nullptr) {
			rs.IdleTicks = 0u;
			rs.Engaging = 1u;
			if (officer->TarCom != tgt) {
				officer->Assign_Mission(MISSION_ATTACK);
				officer->Assign_Target(tgt);
			}
		} else {
			rs.Engaging = 0u;
			rs.IdleTicks = static_cast<uint16_t>(rs.IdleTicks + 10u);
			if (officer->TarCom != nullptr) {
				officer->Assign_Target(nullptr);
				officer->Assign_Mission(MISSION_GUARD);
			}
		}
	}

	void Poll_Riot_Escalation(bool ion_danger)
	{
		if (ion_danger || _State.RiotCooldown > 0u || !Can_Mobilize_Riot_Police()) {
			return;
		}
		int active_riot = 0;
		for (RiotSlot const & rs : _State.RiotSlots) {
			if (rs.Active != 0u) {
				++active_riot;
			}
		}
		if (active_riot >= MAX_RIOT_SLOTS) {
			return;
		}
		HouseClass const * neutral = Neutral_House();
		for (int hid = 0; hid < Houses.Count() && hid < SimCrowdMath::MAX_HOUSES; ++hid) {
			HouseClass const * h = Houses[hid];
			if (h == nullptr || h == neutral || h->Class == nullptr || h->Class->IsMultiplayPassive || h->IsDefeated) {
				continue;
			}
			SimCrowdMath::HouseCollateral const stats = SimCrowd::House_Stats(hid);
			if (!Should_Deploy_Riot_Police(static_cast<int>(stats.Killed), ion_danger, active_riot, _State.RiotCooldown)) {
				continue;
			}
			// Require a fresh, unconsumed violent incident (never stale, generic panic, or UINC_AI_ACCIDENTAL).
			int sx = -1;
			int sy = -1;
			int chosen_inc = -1;
			int att_rtti = static_cast<int>(RTTI_NONE);
			int32_t att_id = -1;
			bool ai_accidental = false;
			int const inc_n = SimCrowd::Recent_Incident_Count();
			for (int i = inc_n - 1; i >= 0; --i) {
				SimCrowdMath::SimIncident const * inc = SimCrowd::Recent_Incident(i);
				if (inc == nullptr || inc->InstigatorHouse != hid) {
					continue;
				}
				if (static_cast<uint32_t>(Frame) - inc->Frame > 450u) {
					continue;
				}
				if (!Is_Violent_Riot_Incident(static_cast<SimCrowdMath::IncidentKind>(inc->Kind))) {
					continue;
				}
				if (SimCrowd::Is_Incident_Escalation_Consumed(i)) {
					continue;
				}
				int const cand_x = inc->X / LEPTONS_PER_CELL;
				int const cand_y = inc->Y / LEPTONS_PER_CELL;
				int rtti_u = static_cast<int>(RTTI_NONE);
				int32_t id_u = -1;
				bool acc_u = false;
				Lookup_Urban_Incident_For_House(hid, cand_x, cand_y, inc->Frame, rtti_u, id_u, acc_u);
				if (acc_u) {
					SimCrowd::Consume_Incident_Escalation(i);
					continue;
				}
				sx = cand_x;
				sy = cand_y;
				chosen_inc = i;
				att_rtti = rtti_u;
				att_id = id_u;
				ai_accidental = acc_u;
				break;
			}
			if (sx < 0 || chosen_inc < 0) {
				continue;
			}
			Cell const sc(static_cast<short>(sx), static_cast<short>(sy));
			uint16_t const heat = UrbanDirector::Sector_At(sc).CombatHeat;
			bool const in_base = (UrbanDirector::Query_Geofence(sc).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u;
			bool const in_turret = Is_In_Active_Turret_Range(sc);
			if (!Should_Deploy_Riot_In_Scene(static_cast<int>(stats.Killed), ion_danger, active_riot, _State.RiotCooldown,
				heat, in_base, in_turret, ai_accidental)) {
				continue;
			}
			if (Find_Aggressor_Techno_Near(hid, sx, sy, RIOT_ENGAGE_RADIUS_CELLS + 2, att_rtti, att_id) == nullptr) {
				continue;
			}
			if (Dispatch_Riot_Squad(hid, sx, sy, att_rtti, att_id)) {
				SimCrowd::Consume_Incident_Escalation(chosen_inc);
				return;
			}
		}
	}

	bool Is_Locally_Visible_Coord(Coord const & c)
	{
		if (TacticalMap == nullptr) {
			return false;
		}
		Cell const cell = c.As_Cell();
		if (!Map.In_Radar(cell)) {
			return false;
		}
		if (Debug_Map || Debug_Unshroud) {
			return true;
		}
		if (MainWindow && (!Map.In_Local_Radar(cell, true) || Map.Is_Shrouded_Apparent(c))) {
			return false;
		}
		if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
			return false;
		}
		return true;
	}

	float Ground_Depth_At(Coord const & c, float sx, float sy)
	{
		Cell const cell = c.As_Cell();
		int stored = 0;
		if (Map.In_Radar(cell) && GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(sx), static_cast<int>(sy), &stored)) {
			return static_cast<float>(stored) - (32768.0f - std::floor(sy)) - 4.0f;
		}
		return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(c.Z)) - 4.0f;
	}

	int Apply_Road_Density_Override(int cap)
	{
		UrbanDirectorMath::ScenarioOverrides const & ovr = UrbanDirector::Scenario_Overrides();
		int const pct = (ovr.RoadDensity >= 0) ? ovr.RoadDensity : ovr.DensityPercent;
		if (pct >= 0) {
			cap = (cap * pct + 50) / 100;
		}
		return std::clamp(cap, 0, MAX_AMBIENT_SLOTS);
	}

	// Finds a clean drivable pickup curb cell beside a rail/subway station door (Rule S1 stealth-blind).
	bool Find_Station_Pickup_Curb(Cell const & stn_cell, Cell & out_curb)
	{
		Cell best = CELL_NONE;
		int best_score = -99999;
		for (int r = 1; r <= 4; ++r) {
			for (int dy = -r; dy <= r; ++dy) {
				for (int dx = -r; dx <= r; ++dx) {
					if (std::abs(dx) != r && std::abs(dy) != r) {
						continue;
					}
					Cell const cand(static_cast<short>(stn_cell.X + dx), static_cast<short>(stn_cell.Y + dy));
					if (!Road_Node(cand) || Has_Visible_Solid_Occupier(cand) || Is_Ground_Rail_Cell(Map[cand])) {
						continue;
					}
					UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(cand);
					if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_HARD_CIV_EXCLUDE
						| UrbanGeofence::GF_MAP_EXCLUDE | UrbanGeofence::GF_CROSSING_LOCK)) != 0u) {
						continue;
					}
					int cord_x = 0, cord_y = 0;
					if (Is_Cell_Blocked_By_Police_Cordon(cand.X, cand.Y, cord_x, cord_y)) {
						continue;
					}
					int const sc = 200 - Manhattan_Cells(stn_cell.X, stn_cell.Y, cand.X, cand.Y) * 16
						- (Is_Beside_Signal(cand) ? 60 : 0);
					if (sc > best_score) {
						best_score = sc;
						best = cand;
					}
				}
			}
			if (best != CELL_NONE && !Is_Beside_Signal(best)) {
				break;
			}
		}
		if (best != CELL_NONE) {
			out_curb = best;
			return true;
		}
		return false;
	}

	// Tier 2B Intermodal Rail -> Taxi/Shuttle pickup via ARRIVAL_CONSUMER_ROAD:
	// always drains UrbanDirector transit arrival events so ARRIVAL_CONSUMER_ROAD is never leaked,
	// and redirects 1 nearby cruising TKTAXI/TKSHTL to the station pickup curb on rail/subway arrivals.
	void Poll_Transit_Arrivals(bool ion_danger)
	{
		if (!UrbanDirector::Is_Active()) {
			return;
		}
		HouseClass const * const neutral = Neutral_House();
		UrbanDirectorMath::TransitArrivalEvent ev{};
		for (int ev_i = 0; ev_i < UrbanDirectorMath::MAX_TRANSIT_ARRIVALS
			&& UrbanDirector::Consume_Transit_Arrival(UrbanDirectorMath::ARRIVAL_CONSUMER_ROAD, ev); ++ev_i) {
			if (ion_danger || (ev.Kind != 0u && ev.Kind != 1u)) {
				continue;
			}
			Cell const stn_cell(ev.CellX, ev.CellY);
			if (!Cell_In_Play(stn_cell)) {
				continue;
			}
			uint8_t const ward_alert = UrbanDirector::District_Alert_At(stn_cell).Level;
			uint16_t const stn_heat = UrbanDirector::Sector_At(stn_cell).CombatHeat;
			if (ward_alert > static_cast<uint8_t>(UrbanDirectorMath::DistrictAlertLevel::Caution) || stn_heat >= 220u) {
				continue;
			}
			if ((UrbanDirector::Query_Geofence(stn_cell).LayerBits & (UrbanGeofence::GF_BASE_CORE
				| UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
				continue;
			}
			Cell curb = CELL_NONE;
			if (!Find_Station_Pickup_Curb(stn_cell, curb)) {
				continue;
			}

			int best_slot = -1;
			UnitClass * best_unit = nullptr;
			int best_dist = 17;
			for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
				VehicleSlot const & s = _State.Slots[i];
				if (s.Phase != VPHASE_CRUISING || s.Role != ROLE_AMBIENT) {
					continue;
				}
				UnitClass * u = Find_Unit_By_ID(s.UnitID);
				if (u == nullptr || u->House != neutral || u->CommandeeredFrom != HOUSE_NONE || u->CurrentTube >= TUBE_FIRST) {
					continue;
				}
				Cell const uc = u->Get_Cell();
				int const dist = Chebyshev_Cells(uc.X, uc.Y, curb.X, curb.Y);
				if (!Can_Dispatch_Transit_Pickup(ev.Kind, ward_alert, stn_heat,
					s.Role, s.Phase, s.WaitState, s.Flags, s.TransitCooldown, dist, Same_Road_Island(uc, curb))) {
					continue;
				}
				if (dist < best_dist) {
					best_dist = dist;
					best_slot = i;
					best_unit = u;
				}
			}
			if (best_slot >= 0 && best_unit != nullptr) {
				VehicleSlot & chosen = _State.Slots[best_slot];
				chosen.GoalCellX = curb.X;
				chosen.GoalCellY = curb.Y;
				chosen.StuckTicks = 0u;
				chosen.StateTicks = 0u;
				chosen.Flags |= VFLAG_TRANSIT_PICKUP;
				Issue_Move_Cell(best_unit, chosen, curb.X, curb.Y);
			}
		}
	}

} // namespace


void RoadTraffic::Set_Event_Sink(void (*sink)(EventKind, Coord const &))
{
	_EventSink = sink;
}


void RoadTraffic::Reset(void)
{
	_State = DirectorState();
	_Grid = RoadGrid();
	_Search.SearchesThisTick = 0;
	_Roster = FleetRoster();
	for (HospitalPulse & hp : _HospitalPulses) {
		hp = HospitalPulse();
	}
	_HasLastRiotCoord = false;
	_LastRiotCoord = COORD_NONE;
	_HasLastStationLossCoord = false;
	_LastStationLossCoord = COORD_NONE;
	_HasLastEvacCoord = false;
	_LastEvacCoord = COORD_NONE;
	_DiagFrame = -1000;
}


void RoadTraffic::Init(void)
{
	Reset();
	CrowdMath::ModeOverride const mode = static_cast<CrowdMath::ModeOverride>(std::clamp(IonStormClass::Sim_Crowds_Mode(), 0, 3));
	if (!Is_Eligible_Match(mode)) {
		return;
	}
	Resolve_Roster();
	if (_Roster.AmbientPool.empty()) {
		return;
	}
	Rebuild_Road_Grid(true);
	if (!_Grid.Built || _State.RoadCellCount < 24u || _State.PortalCount == 0u || _State.WaypointCount < 4u) {
		return;
	}

	uint32_t name_h = 2166136261u;
	if (Scen != nullptr) {
		for (char const * p = Scen->ScenarioName; *p != '\0'; ++p) {
			name_h ^= static_cast<uint32_t>(std::toupper(static_cast<unsigned char>(*p)));
			name_h *= 16777619u;
		}
	}
	_State.RngState = (static_cast<uint32_t>(Seed) ^ name_h ^ RNG_SALT);
	if (_State.RngState == 0u) {
		_State.RngState = RNG_SALT;
	}
	_State.Active = true;
	_State.Mode = static_cast<uint8_t>(mode);
	_State.IsUrbanTheater = Scen->Theater == THEATER_TOKYO;
	_State.TickCount = 0u;
	_State.SpawnCooldown = 15u;
	_State.SpawnFailStreak = 0u;

	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	_State.CivicAlert = static_cast<uint8_t>(Compute_Civic_Alert_Level(0, 0, 0, ion_danger));

	int const cap = Apply_Road_Density_Override(Compute_Ambient_Cap(
		_State.RoadCellCount, _State.UrbanHubCount, _State.IsUrbanTheater,
		IonStormClass::Sim_Darkness(), IonStormClass::Sim_Rain_Level(), IonStormClass::Sim_Dust_Level(),
		ion_danger, mode));

	_Search.SearchesThisTick = 0;
	int const initial_cars = std::min(cap, std::max(1, cap / 2));
	for (int k = 0; k < initial_cars && k < MAX_AMBIENT_SLOTS; ++k) {
		int const pidx = Pick_Ambient_Portal();
		if (pidx < 0) {
			break;
		}
		RoadPortal const & p = _State.Portals[pidx];
		uint32_t seed_u = 1u;
		UnitClass * u = Spawn_Managed_Vehicle(ROLE_AMBIENT, pidx, seed_u);
		if (u == nullptr) {
			continue;
		}
		VehicleSlot & slot = _State.Slots[k];
		slot = VehicleSlot();
		slot.UnitID = u->Fetch_ID();
		slot.Role = ROLE_AMBIENT;
		slot.Phase = VPHASE_CRUISING;
		if (u->Class != nullptr && Is_Transit_Vehicle_Name(u->Class->IniName)) {
			slot.Flags |= VFLAG_TRANSIT_CAPABLE;
			slot.TransitCooldown = 30u;
		}
		slot.LastCellX = p.CellX;
		slot.LastCellY = p.CellY;
		slot.LifeTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 2700, 4500));
		slot.SeedU = seed_u;
		if (Pick_Cruise_Waypoint(u, slot)) {
			Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
		}
	}

	int st_pol = 0, st_fire = 0, st_hosp = 0;
	for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
		if ((_State.Portals[i].Flags & PFLAG_POLICE_STATION) != 0u) ++st_pol;
		if ((_State.Portals[i].Flags & PFLAG_FIRE_STATION) != 0u) ++st_fire;
		if ((_State.Portals[i].Flags & PFLAG_HOSPITAL) != 0u) ++st_hosp;
	}
	DebugString("[ROADTRAFFIC] initialized: tokyo_fleet=%d roads=%d hubs=%d portals=%d (pol=%d fire=%d hosp=%d) tubes=%d bus_stops=%d waypoints=%d initial_cap=%d ion=%d\n",
		_Roster.HasTokyoFleet ? 1 : 0, static_cast<int>(_State.RoadCellCount), static_cast<int>(_State.UrbanHubCount),
		static_cast<int>(_State.PortalCount), st_pol, st_fire, st_hosp,
		static_cast<int>(_Grid.RoadTubes.size()), static_cast<int>(_Grid.BusStops.size()),
		static_cast<int>(_State.WaypointCount), cap, ion_danger ? 1 : 0);
}


void RoadTraffic::Tick(void)
{
	if (!_State.Active || Scen == nullptr) {
		return;
	}
	if (!Is_Eligible_Match(static_cast<CrowdMath::ModeOverride>(_State.Mode))) {
		// A save brings its traffic along, also one from before traffic was kept to Tokyo: cars and riot police leave the map with it.
		HouseClass const * const neutral = Neutral_House();
		for (VehicleSlot & slot : _State.Slots) {
			if (slot.Phase != VPHASE_INACTIVE) {
				Clear_Slot_Cordon(slot);
				UnitClass * const u = Find_Unit_By_ID(slot.UnitID);
				if (u != nullptr && u->House == neutral && u->CommandeeredFrom == HOUSE_NONE) {
					Despawn_Unit_Cleanly(u);
				}
			}
		}
		for (RiotSlot const & rs : _State.RiotSlots) {
			if (rs.Active != 0u) {
				InfantryClass * const officer = Find_Infantry_By_ID(rs.InfantryID);
				if (officer != nullptr && officer->House == neutral) {
					Despawn_Infantry_Cleanly(officer);
				}
			}
		}
		Reset();
		return;
	}
	if (!_Grid.Built || Scen->IsBridgeChanged) {
		Rebuild_Road_Grid(false);
	}

	++_State.TickCount;
	_Search.SearchesThisTick = 0;
	for (uint16_t & cd : _State.RoleCooldown) {
		if (cd > 0u) {
			--cd;
		}
	}
	if (_State.RiotCooldown > 0u) {
		--_State.RiotCooldown;
	}
	Tick_Narrow_Reservations();

	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	int const rain = IonStormClass::Sim_Rain_Level();
	int const dust = IonStormClass::Sim_Dust_Level();
	int const dark = IonStormClass::Sim_Darkness();

	if ((_State.TickCount % 30u) == 0u) {
		Refresh_Station_Portals();
	}

	// Update summary alert metric without map-wide ambient suppression or map-center lockdown audio (Rule S3).
	if ((_State.TickCount % 15u) == 1u) {
		int const recent_inc = SimCrowd::Recent_Incidents_Within(900u);
		int casualties = 0;
		uint32_t const now = static_cast<uint32_t>(Frame);
		for (int i = 0; i < SimCrowd::Recent_Incident_Count(); ++i) {
			auto const * inc = SimCrowd::Recent_Incident(i);
			if (inc != nullptr && now - inc->Frame <= 900u
				&& (inc->Kind == SimCrowdMath::INC_FATALITY || inc->Kind == SimCrowdMath::INC_COLLAPSE)) {
				++casualties;
			}
		}
		int const responders = Responder_Count();
		_State.CivicAlert = static_cast<uint8_t>(Compute_Civic_Alert_Level(recent_inc, casualties, responders, ion_danger));
	}

	Poll_Transit_Arrivals(ion_danger);

	for (int i = 0; i < MAX_TOTAL_SLOTS; ++i) {
		if (_State.Slots[i].Phase != VPHASE_INACTIVE) {
			Step_Slot(i, _State.Slots[i], ion_danger);
		}
	}

	for (int i = 0; i < MAX_RIOT_SLOTS; ++i) {
		if (_State.RiotSlots[i].Active != 0u) {
			Step_Riot_Slot(i, _State.RiotSlots[i], ion_danger);
		}
	}

	Poll_Emergency_Incidents(ion_danger);
	if ((_State.TickCount % 15u) == 7u) {
		Poll_Riot_Escalation(ion_danger);
	}
	if ((_State.TickCount % 45u) == 22u) {
		Poll_Recovery_Dispatches(ion_danger);
	}

	// Replenish ambient traffic using 16x16 district-local alerts (Rule S3), Scenario_Overrides, and exponential backoff (G-02).
	if (!ion_danger && _State.PortalCount > 0u) {
		int const cap = Apply_Road_Density_Override(Compute_Ambient_Cap(
			_State.RoadCellCount, _State.UrbanHubCount, _State.IsUrbanTheater,
			dark, rain, dust, false, static_cast<CrowdMath::ModeOverride>(_State.Mode)));
		int const live_amb = Ambient_Count();
		if (live_amb < cap) {
			if (_State.SpawnCooldown > 0u) {
				--_State.SpawnCooldown;
			} else {
				int free_slot = -1;
				for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
					if (_State.Slots[i].Phase == VPHASE_INACTIVE) {
						free_slot = i;
						break;
					}
				}
				bool spawned_ok = false;
				if (free_slot >= 0) {
					int const pidx = Pick_Ambient_Portal();
					if (pidx >= 0) {
						RoadPortal const & p = _State.Portals[pidx];
						uint32_t seed_u = 1u;
						UnitClass * u = Spawn_Managed_Vehicle(ROLE_AMBIENT, pidx, seed_u);
						if (u != nullptr) {
							VehicleSlot & slot = _State.Slots[free_slot];
							slot = VehicleSlot();
							slot.UnitID = u->Fetch_ID();
							slot.Role = ROLE_AMBIENT;
							slot.Phase = VPHASE_CRUISING;
							if (u->Class != nullptr && Is_Transit_Vehicle_Name(u->Class->IniName)) {
								slot.Flags |= VFLAG_TRANSIT_CAPABLE;
								slot.TransitCooldown = 30u;
							}
							slot.LastCellX = p.CellX;
							slot.LastCellY = p.CellY;
							slot.LifeTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 2700, 4500));
							slot.SeedU = seed_u;
							if (Pick_Cruise_Waypoint(u, slot)) {
								Issue_Move_Cell(u, slot, slot.GoalCellX, slot.GoalCellY);
							}
							spawned_ok = true;
						}
					}
				}
				if (spawned_ok) {
					_State.SpawnFailStreak = 0u;
					_State.SpawnCooldown = 45u;
				} else {
					if (_State.SpawnFailStreak < 5u) {
						++_State.SpawnFailStreak;
					}
					_State.SpawnCooldown = Compute_Spawn_Backoff_Ticks(_State.SpawnFailStreak);
				}
			}
		}
	}

	if (Spawner_Background() && static_cast<int>(Frame) - _DiagFrame >= 60) {
		_DiagFrame = static_cast<int>(Frame);
		DebugString("[ROADTRAFFIC] frame=%d alert=%d ambient=%d responders=%d riot=%d dispatches=%u riot_disp=%u st_lost=%u fires_out=%u healed=%u rescued=%u stops=%u bailouts=%u ion=%d\n",
			static_cast<int>(Frame), static_cast<int>(_State.CivicAlert), Ambient_Count(), Responder_Count(), Riot_Active_Count(),
			_State.DispatchesTotal, _State.RiotDispatches, _State.StationsDestroyed,
			_State.FiresExtinguished, _State.CiviliansStabilized, _State.PatientsDelivered,
			_State.TransitStops, _State.DriversBailed, ion_danger ? 1 : 0);
	}
}


namespace RoadTraffic {
	void Report_Incident(SimCrowdMath::IncidentKind kind, Coord const & where, int instigator_house);
}

void RoadTraffic::Report_Incident(SimCrowdMath::IncidentKind kind, Coord const & where, int instigator_house, TechnoClass * attacker)
{
	if (!_State.Active || IonStormClass::Sim_Ion_Approaching() || !Responders_Allowed()) {
		return;
	}
	int const cx = where.X / LEPTONS_PER_CELL;
	int const cy = where.Y / LEPTONS_PER_CELL;
	VehicleRole const primary = Primary_Role_For_Incident(kind);
	if (primary != ROLE_AMBIENT) {
		Dispatch_Responder(primary, cx, cy, -1);
	}
	if (Incident_Warrants_Police(kind)) {
		Dispatch_Responder(ROLE_POLICE, cx, cy, -1);
	}
	// Anti-suicide TKRIOT escalation: requires >= 5 intentional casualties, skips AI accidental squishes and stealthed/hot/base scenes.
	bool const violent_offense = Is_Violent_Riot_Incident(kind)
		&& kind != SimCrowdMath::INC_INJURY;
	if (violent_offense && Can_Mobilize_Riot_Police()
		&& instigator_house >= 0 && instigator_house < Houses.Count() && instigator_house < SimCrowdMath::MAX_HOUSES) {
		HouseClass const * h = Houses[instigator_house];
		HouseClass const * neutral = Neutral_House();
		if (h != nullptr && h != neutral && h->Class != nullptr && !h->Class->IsMultiplayPassive && !h->IsDefeated) {
			if (attacker != nullptr && Is_Stealthed_Techno(attacker)) {
				return;
			}
			// Skip accidental moving-vehicle squishes by non-human Skirmish AI houses (AI-16).
			bool ai_accidental = false;
			if (!h->Is_Human_Player() && attacker != nullptr && attacker->RTTI == RTTI_UNIT) {
				UnitClass const * au = static_cast<UnitClass const *>(attacker);
				if (au->Locomotion != nullptr && au->Locomotion->Is_Moving()) {
					ai_accidental = true;
				}
			}
			int att_rtti = (attacker != nullptr && (attacker->RTTI == RTTI_INFANTRY || attacker->RTTI == RTTI_UNIT))
				? static_cast<int>(attacker->RTTI) : static_cast<int>(RTTI_NONE);
			int32_t att_id = (att_rtti != static_cast<int>(RTTI_NONE)) ? attacker->Fetch_ID() : -1;
			int ud_rtti = static_cast<int>(RTTI_NONE);
			int32_t ud_id = -1;
			bool ud_acc = false;
			if (Lookup_Urban_Incident_For_House(instigator_house, cx, cy, static_cast<uint32_t>(std::max<int>(Frame, 0)), ud_rtti, ud_id, ud_acc)) {
				ai_accidental = ai_accidental || ud_acc;
				if (att_id < 0 && ud_id >= 0) {
					att_rtti = ud_rtti;
					att_id = ud_id;
				}
			}

			int active_riot = 0;
			for (RiotSlot const & rs : _State.RiotSlots) {
				if (rs.Active != 0u) {
					++active_riot;
				}
			}
			SimCrowdMath::HouseCollateral const stats = SimCrowd::House_Stats(instigator_house);
			Cell const sc(static_cast<short>(cx), static_cast<short>(cy));
			uint16_t const heat = UrbanDirector::Sector_At(sc).CombatHeat;
			bool const in_base = (UrbanDirector::Query_Geofence(sc).LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u;
			bool const in_turret = Is_In_Active_Turret_Range(sc);
			if (Should_Deploy_Riot_In_Scene(static_cast<int>(stats.Killed), false, active_riot, _State.RiotCooldown,
				heat, in_base, in_turret, ai_accidental)
				&& Find_Aggressor_Techno_Near(instigator_house, cx, cy, RIOT_ENGAGE_RADIUS_CELLS + 2, att_rtti, att_id) != nullptr) {
				if (Dispatch_Riot_Squad(instigator_house, cx, cy, att_rtti, att_id)) {
					SimCrowd::Consume_Latest_Incident_Escalation(instigator_house);
				}
			}
		}
	}
}


void RoadTraffic::On_Explosion(Coord const & coord, int strength)
{
	if (!_State.Active || strength <= 0) {
		return;
	}
	int const tx = coord.X / LEPTONS_PER_CELL;
	int const ty = coord.Y / LEPTONS_PER_CELL;

	for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
		VehicleSlot & slot = _State.Slots[i];
		if (slot.Phase == VPHASE_INACTIVE || slot.Phase == VPHASE_FLEEING || slot.Phase == VPHASE_ABANDONED) {
			continue;
		}
		UnitClass * u = Find_Unit_By_ID(slot.UnitID);
		if (u == nullptr || u->CurrentTube >= TUBE_FIRST) {
			continue;
		}
		Cell const cc = u->Get_Cell();
		if (Chebyshev_Cells(cc.X, cc.Y, tx, ty) <= 8) {
			slot.SceneCellX = static_cast<int16_t>(tx);
			slot.SceneCellY = static_cast<int16_t>(ty);
			Send_Vehicle_Home(u, slot, true, tx, ty);
		}
	}
}


void RoadTraffic::Flush_For_Placement(Cell const & anchor, int width, int height)
{
	if (!_State.Active || anchor == CELL_NONE || width <= 0 || height <= 0) {
		return;
	}
	HouseClass const * const neutral = Neutral_House();
	if (neutral == nullptr) {
		return;
	}
	int const min_x = static_cast<int>(anchor.X);
	int const min_y = static_cast<int>(anchor.Y);
	int const max_x = min_x + width - 1;
	int const max_y = min_y + height - 1;
	auto in_footprint = [min_x, min_y, max_x, max_y](Cell const & c) -> bool {
		return c.X >= min_x && c.X <= max_x && c.Y >= min_y && c.Y <= max_y;
	};

	for (int i = 0; i < MAX_TOTAL_SLOTS; ++i) {
		VehicleSlot & slot = _State.Slots[i];
		if (slot.Phase == VPHASE_INACTIVE || slot.UnitID < 0) {
			continue;
		}
		UnitClass * const u = Find_Unit_By_ID(slot.UnitID);
		if (u == nullptr || u->House != neutral || u->CommandeeredFrom != HOUSE_NONE || u->CurrentTube >= TUBE_FIRST) {
			continue;
		}
		Cell const uc = u->Get_Cell();
		bool const loco_moving = (u->Locomotion != nullptr && u->Locomotion->Is_Moving());
		Cell const hc = loco_moving ? u->Locomotion->Head_To_Coord().As_Cell() : uc;
		if (!in_footprint(uc) && !in_footprint(hc)) {
			continue;
		}

		// Tow abandoned neutral cars occupying a placement footprint immediately.
		if (slot.Phase == VPHASE_ABANDONED) {
			Despawn_Unit_Cleanly(u);
			slot = VehicleSlot();
			continue;
		}

		// Leave a vehicle already actively driving out of the footprint undisturbed.
		if (loco_moving && u->NavCom != nullptr) {
			Cell const nav_c = u->NavCom->Center_Coord().As_Cell();
			if (!in_footprint(nav_c) && !in_footprint(hc)) {
				continue;
			}
		}

		// Find the nearest clear drivable road cell outside the placement footprint (Rule S1 stealth-blind).
		Cell escape = CELL_NONE;
		int best_score = -99999;
		for (int r = 1; r <= 3 && escape == CELL_NONE; ++r) {
			for (int dy = -r; dy <= r; ++dy) {
				for (int dx = -r; dx <= r; ++dx) {
					if (std::abs(dx) != r && std::abs(dy) != r) {
						continue;
					}
					Cell const cand(static_cast<short>(uc.X + dx), static_cast<short>(uc.Y + dy));
					if (in_footprint(cand) || !Road_Node(cand) || Has_Visible_Solid_Occupier(cand, u)) {
						continue;
					}
					if (Is_Ground_Rail_Cell(Map[cand]) || UrbanDirector::Has_Crossing_Warning_At(cand)) {
						continue;
					}
					uint8_t const amask = (slot.Role == ROLE_AMBIENT)
						? UrbanGeofence::AGENT_CAR_AMBIENT
						: UrbanGeofence::AGENT_RESPONDER;
					if (UrbanDirector::Evaluate_Move(uc, cand, amask) == UrbanGeofence::MovePermit::Deny) {
						continue;
					}
					int const sc = 100 - Manhattan_Cells(uc.X, uc.Y, cand.X, cand.Y) * 10;
					if (sc > best_score) {
						best_score = sc;
						escape = cand;
					}
				}
			}
		}

		// If boxed in or already stalled on the footprint, retire cleanly so placement never deadlocks.
		bool const already_stalled = (slot.StuckTicks >= 20u)
			|| (slot.Phase == VPHASE_YIELDING && slot.StateTicks >= 15u && !loco_moving);
		if (escape == CELL_NONE || (in_footprint(uc) && already_stalled)) {
			Recall_Slot_Crew(slot, u->Center_Coord(), false);
			Despawn_Unit_Cleanly(u);
			slot = VehicleSlot();
			continue;
		}

		Recall_Slot_Crew(slot, u->Center_Coord(), false);
		slot.Flags &= static_cast<uint8_t>(~VFLAG_TRANSIT_PICKUP);
		slot.WaitState = WAIT_NONE;
		slot.WaitTicks = 0u;
		slot.StateTicks = 0u;
		slot.YieldCooldown = 45u;
		slot.GoalCellX = escape.X;
		slot.GoalCellY = escape.Y;
		slot.Phase = (slot.Role == ROLE_AMBIENT) ? VPHASE_YIELDING : VPHASE_RETURNING;
		u->Assign_Mission(MISSION_MOVE);
		u->Assign_Destination(&Map[escape]);
	}
}


void RoadTraffic::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Road_Traffic) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	bool const has_civic = (stream.Version() >= SaveStamps::Road_Traffic_Civic);
	bool const has_wave_c = (stream.Version() >= SaveStamps::Urban_Civilians_WaveC);
	bool const has_wave_e = (stream.Version() >= SaveStamps::Urban_Civilians_WaveE);
	bool const has_urban_director = (stream.Version() >= SaveStamps::Urban_Director);

	stream.Serialize(_State.Active);
	stream.Serialize(_State.Mode);
	stream.Serialize(_State.IsUrbanTheater);
	if (has_civic) {
		stream.Serialize(_State.CivicAlert);
	} else if (stream.Is_Loading()) {
		_State.CivicAlert = static_cast<uint8_t>(ALERT_CALM);
	}
	stream.Serialize(_State.RngState);
	stream.Serialize(_State.TickCount);
	stream.Serialize(_State.LastIncidentFrame);
	stream.Serialize(_State.SpawnCooldown);
	stream.Serialize(_State.UrbanHubCount);
	stream.Serialize(_State.RoadCellCount);
	stream.Serialize(_State.PortalCount);
	stream.Serialize(_State.WaypointCount);
	stream.Serialize(_State.DispatchesTotal);
	stream.Serialize(_State.FiresExtinguished);
	stream.Serialize(_State.CiviliansStabilized);
	if (has_civic) {
		stream.Serialize(_State.PatientsDelivered);
	} else if (stream.Is_Loading()) {
		_State.PatientsDelivered = 0u;
	}
	if (has_wave_c) {
		stream.Serialize(_State.TransitStops);
		stream.Serialize(_State.DriversBailed);
	} else if (stream.Is_Loading()) {
		_State.TransitStops = 0u;
		_State.DriversBailed = 0u;
	}
	if (has_wave_e) {
		stream.Serialize(_State.RiotCooldown);
		stream.Serialize(_State.RiotDispatches);
		stream.Serialize(_State.StationsDestroyed);
	} else if (stream.Is_Loading()) {
		_State.RiotCooldown = 0u;
		_State.RiotDispatches = 0u;
		_State.StationsDestroyed = 0u;
	}
	if (has_urban_director) {
		stream.Serialize(_State.SpawnFailStreak);
	} else if (stream.Is_Loading()) {
		_State.SpawnFailStreak = 0u;
	}
	if (_State.Active) {
		for (int ri = 0; ri < 5; ++ri) {
			stream.Serialize(_State.RoleCooldown[static_cast<size_t>(ri)]);
		}
		if (has_urban_director) {
			stream.Serialize(_State.RoleCooldown[ROLE_RECOVERY]);
		} else if (stream.Is_Loading()) {
			_State.RoleCooldown[ROLE_RECOVERY] = 0u;
		}
		uint16_t const pc = std::min<uint16_t>(_State.PortalCount, static_cast<uint16_t>(MAX_ROAD_PORTALS));
		_State.PortalCount = pc;
		for (uint16_t i = 0u; i < pc; ++i) {
			RoadPortal & p = _State.Portals[i];
			stream.Serialize(p.CellX);
			stream.Serialize(p.CellY);
			stream.Serialize(p.BuildingID);
			stream.Serialize(p.Heading);
			stream.Serialize(p.Flags);
		}
		uint16_t const wc = std::min<uint16_t>(_State.WaypointCount, static_cast<uint16_t>(MAX_ROAD_WAYPOINTS));
		_State.WaypointCount = wc;
		for (uint16_t i = 0u; i < wc; ++i) {
			stream.Serialize(_State.Waypoints[i]);
		}
		for (VehicleSlot & s : _State.Slots) {
			Serialize_Vehicle_Slot(stream, s, has_civic, has_wave_c, has_urban_director);
		}
		if (has_wave_e) {
			for (RiotSlot & rs : _State.RiotSlots) {
				stream.Serialize(rs.InfantryID);
				stream.Serialize(rs.AggressorHouse);
				stream.Serialize(rs.SceneCellX);
				stream.Serialize(rs.SceneCellY);
				stream.Serialize(rs.IdleTicks);
				stream.Serialize(rs.AgeTicks);
				stream.Serialize(rs.LifeTicks);
				stream.Serialize(rs.Active);
				stream.Serialize(rs.Engaging);
			}
		} else if (stream.Is_Loading()) {
			_State.RiotSlots = {};
		}
		if (has_urban_director) {
			for (NarrowSegmentReservation & nr : _State.NarrowReservations) {
				stream.Serialize(nr.OwnerUnitID);
				stream.Serialize(nr.AxisCoord);
				stream.Serialize(nr.MinSpan);
				stream.Serialize(nr.MaxSpan);
				stream.Serialize(nr.IsNS);
				stream.Serialize(nr.DirSign);
				stream.Serialize(nr.HoldTicks);
				stream.Serialize(nr.Active);
			}
		} else if (stream.Is_Loading()) {
			_State.NarrowReservations = {};
		}
	}
	if (stream.Is_Loading()) {
		_Grid = RoadGrid();
		_Search.SearchesThisTick = 0;
		_Roster = FleetRoster();
		for (HospitalPulse & hp : _HospitalPulses) {
			hp = HospitalPulse();
		}
		_HasLastRiotCoord = false;
		_LastRiotCoord = COORD_NONE;
		_HasLastStationLossCoord = false;
		_LastStationLossCoord = COORD_NONE;
		_HasLastEvacCoord = false;
		_LastEvacCoord = COORD_NONE;
		_DiagFrame = -1000;
		if (_State.Active) {
			_State.IsUrbanTheater = Scen != nullptr && Scen->Theater == THEATER_TOKYO;
		}
	}
}


// These values are read before the buildings and the overlay types, so what goes by them has to wait until the load is through.
void RoadTraffic::Post_Load(void)
{
	if (_State.Active) {
		Rebuild_Road_Grid(false);
	}
}


std::function<void()> RoadTraffic::Keep(void)
{
	return Keep_State(_State, _Grid);
}


unsigned RoadTraffic::CRC(void)
{
	if (!_State.Active) {
		return 0u;
	}
	uint32_t h = 2166136261u;
	h = Mix_CRC(h, static_cast<uint32_t>(_State.Mode)
		| (static_cast<uint32_t>(_State.IsUrbanTheater ? 1u : 0u) << 8)
		| (static_cast<uint32_t>(_State.CivicAlert) << 16)
		| (static_cast<uint32_t>(_State.SpawnFailStreak) << 24));
	h = Mix_CRC(h, _State.RngState);
	h = Mix_CRC(h, _State.TickCount);
	h = Mix_CRC(h, _State.LastIncidentFrame);
	h = Mix_CRC(h, static_cast<uint32_t>(_State.SpawnCooldown) | (static_cast<uint32_t>(_State.RiotCooldown) << 16));
	h = Mix_CRC(h, static_cast<uint32_t>(_State.UrbanHubCount) | (static_cast<uint32_t>(_State.RoadCellCount) << 16));
	h = Mix_CRC(h, static_cast<uint32_t>(_State.PortalCount) | (static_cast<uint32_t>(_State.WaypointCount) << 16));
	h = Mix_CRC(h, _State.DispatchesTotal);
	h = Mix_CRC(h, _State.FiresExtinguished);
	h = Mix_CRC(h, _State.CiviliansStabilized);
	h = Mix_CRC(h, _State.PatientsDelivered);
	h = Mix_CRC(h, _State.TransitStops | (_State.DriversBailed << 16));
	h = Mix_CRC(h, _State.RiotDispatches | (_State.StationsDestroyed << 16));
	for (int ri = 0; ri < MAX_ROLES; ++ri) {
		h = Mix_CRC(h, static_cast<uint32_t>(_State.RoleCooldown[static_cast<size_t>(ri)]));
	}
	uint16_t const pc = std::min<uint16_t>(_State.PortalCount, static_cast<uint16_t>(MAX_ROAD_PORTALS));
	for (uint16_t i = 0u; i < pc; ++i) {
		RoadPortal const & p = _State.Portals[i];
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(p.CellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(p.CellY)));
		h = Mix_CRC(h, static_cast<uint32_t>(p.BuildingID));
		h = Mix_CRC(h, static_cast<uint32_t>(p.Heading) | (static_cast<uint32_t>(p.Flags) << 8));
	}
	uint16_t const wc = std::min<uint16_t>(_State.WaypointCount, static_cast<uint16_t>(MAX_ROAD_WAYPOINTS));
	for (uint16_t i = 0u; i < wc; ++i) {
		h = Mix_CRC(h, static_cast<uint32_t>(_State.Waypoints[i]));
	}
	for (VehicleSlot const & s : _State.Slots) {
		if (s.Phase == VPHASE_INACTIVE) {
			continue;
		}
		h = Mix_CRC(h, static_cast<uint32_t>(s.UnitID));
		h = Mix_CRC(h, static_cast<uint32_t>(s.Role) | (static_cast<uint32_t>(s.Phase) << 8)
			| (static_cast<uint32_t>(s.StuckTicks) << 16) | (static_cast<uint32_t>(s.YieldCooldown) << 24));
		h = Mix_CRC(h, static_cast<uint32_t>(s.PatientsOnboard) | (static_cast<uint32_t>(s.Flags) << 8)
			| (static_cast<uint32_t>(s.TransitCooldown) << 16) | (static_cast<uint32_t>(s.StopSignCooldown) << 24));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(s.GoalCellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(s.GoalCellY)));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(s.SceneCellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(s.SceneCellY)));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(s.LastCellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(s.LastCellY)));
		h = Mix_CRC(h, static_cast<uint32_t>(s.TargetBuildingID));
		h = Mix_CRC(h, static_cast<uint32_t>(s.StateTicks) | (static_cast<uint32_t>(s.AgeTicks) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(s.LifeTicks) | (static_cast<uint32_t>(s.CordonSectorActive) << 16)
			| (static_cast<uint32_t>(static_cast<uint8_t>(s.CachedStepDX)) << 24));
		h = Mix_CRC(h, s.SeedU);
		h = Mix_CRC(h, static_cast<uint32_t>(s.WaitState) | (static_cast<uint32_t>(s.WaitTicks) << 8)
			| (static_cast<uint32_t>(s.CordonFenceID) << 16));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(s.CordonCellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(s.CordonCellY)));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint8_t>(s.CachedStepDY)));
	}
	for (RiotSlot const & rs : _State.RiotSlots) {
		if (rs.Active == 0u) {
			continue;
		}
		h = Mix_CRC(h, static_cast<uint32_t>(rs.InfantryID));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(rs.AggressorHouse)) | (static_cast<uint32_t>(rs.Engaging) << 16));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(rs.SceneCellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(rs.SceneCellY)));
		h = Mix_CRC(h, static_cast<uint32_t>(rs.IdleTicks) | (static_cast<uint32_t>(rs.AgeTicks) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(rs.LifeTicks));
	}
	for (NarrowSegmentReservation const & nr : _State.NarrowReservations) {
		if (nr.Active == 0u) continue;
		h = Mix_CRC(h, static_cast<uint32_t>(nr.OwnerUnitID));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(nr.AxisCoord))
			| (static_cast<uint32_t>(nr.IsNS) << 16) | (static_cast<uint32_t>(static_cast<uint8_t>(nr.DirSign)) << 24));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(nr.MinSpan)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(nr.MaxSpan)));
		h = Mix_CRC(h, static_cast<uint32_t>(nr.HoldTicks));
	}
	return (h == 0u) ? 1u : h;
}


bool RoadTraffic::Is_Active(void)
{
	return _State.Active;
}


int RoadTraffic::Ambient_Count(void)
{
	if (!_State.Active) {
		return 0;
	}
	int count = 0;
	for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
		if (_State.Slots[i].Phase != VPHASE_INACTIVE) {
			++count;
		}
	}
	return count;
}


int RoadTraffic::Responder_Count(void)
{
	if (!_State.Active) {
		return 0;
	}
	int count = 0;
	for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
		if (_State.Slots[i].Phase != VPHASE_INACTIVE) {
			++count;
		}
	}
	return count;
}


bool RoadTraffic::Has_Active_Responders(void)
{
	return Responder_Count() > 0;
}


bool RoadTraffic::Has_Active_Lighting(void)
{
	if (!_State.Active) {
		return false;
	}
	for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
		if (_State.Slots[i].Phase != VPHASE_INACTIVE) {
			return true;
		}
	}
	for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
		VehicleSlot const & s = _State.Slots[i];
		if (s.Phase == VPHASE_INACTIVE) continue;
		if (s.WaitState != WAIT_NONE || s.Phase == VPHASE_SIGNAL_WAIT || s.Phase == VPHASE_YIELDING
			|| s.Phase == VPHASE_TRANSIT_STOP || s.Phase == VPHASE_ABANDONED) {
			return true;
		}
		UnitClass const * u = Find_Unit_By_ID(s.UnitID);
		if (u != nullptr && u->CurrentTube < TUBE_FIRST) {
			if (u->Locomotion == nullptr || !u->Locomotion->Is_Moving()) {
				return true;
			}
			Cell const cc = u->Get_Cell();
			if (Is_Junction_Road_Cell(cc)) {
				return true;
			}
			if (s.CachedStepDX != 0 || s.CachedStepDY != 0) {
				Cell const ahead1(static_cast<short>(cc.X + s.CachedStepDX), static_cast<short>(cc.Y + s.CachedStepDY));
				Cell const ahead2(static_cast<short>(cc.X + s.CachedStepDX * 2), static_cast<short>(cc.Y + s.CachedStepDY * 2));
				if (Is_Junction_Road_Cell(ahead1) || Is_Junction_Road_Cell(ahead2)) {
					return true;
				}
			}
		}
	}
	return false;
}


bool RoadTraffic::Is_Managed_Unit(int unit_id)
{
	if (!_State.Active || unit_id < 0) {
		return false;
	}
	for (VehicleSlot const & s : _State.Slots) {
		if (s.Phase != VPHASE_INACTIVE && s.UnitID == unit_id) {
			return true;
		}
	}
	return false;
}


bool RoadTraffic::Is_Managed_Ambient_Unit(int unit_id)
{
	if (!_State.Active || unit_id < 0) {
		return false;
	}
	for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
		VehicleSlot const & s = _State.Slots[i];
		if (s.Phase != VPHASE_INACTIVE && s.Role == ROLE_AMBIENT && s.UnitID == unit_id) {
			return true;
		}
	}
	return false;
}


bool RoadTraffic::Is_Moving_Ambient(int unit_id)
{
	if (!_State.Active || unit_id < 0) {
		return false;
	}
	HouseClass const * const neutral = Neutral_House();
	if (neutral == nullptr) {
		return false;
	}
	for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
		VehicleSlot const & s = _State.Slots[i];
		if (s.Phase == VPHASE_INACTIVE || s.UnitID != unit_id) {
			continue;
		}
		UnitClass const * const u = Find_Unit_By_ID(unit_id);
		if (u == nullptr) {
			return false;
		}
		bool const is_neutral_uncommandeered = (u->House == neutral && u->CommandeeredFrom == HOUSE_NONE);
		bool const loco_moving = (u->Locomotion != nullptr && u->Locomotion->Is_Moving());
		bool const in_tube = (u->CurrentTube >= TUBE_FIRST);
		return Is_Slot_Moving_Ambient(s.Role, s.Phase, s.WaitState, is_neutral_uncommandeered, loco_moving, in_tube);
	}
	return false;
}


bool RoadTraffic::Is_Managed_Infantry(int infantry_id)
{
	if (!_State.Active || infantry_id < 0) return false;
	for (RiotSlot const & rs : _State.RiotSlots) {
		if (rs.Active != 0u && rs.InfantryID == infantry_id) return true;
	}
	return false;
}


bool RoadTraffic::Allow_Turnaround(int unit_id)
{
	if (!_State.Active || unit_id < 0) {
		return false;
	}
	for (VehicleSlot const & s : _State.Slots) {
		if (s.Phase != VPHASE_INACTIVE && s.UnitID == unit_id) {
			if ((s.Flags & VFLAG_TURNAROUND_OK) == 0u) {
				return false;
			}
			UnitClass const * u = Find_Unit_By_ID(unit_id);
			return u != nullptr && Is_Drivable_Road_Cell(u->Get_Cell());
		}
	}
	return false;
}


bool RoadTraffic::Is_Drivable_Road_Cell(Cell const & cell)
{
	return Is_Drivable_Road_Cell_Impl(cell, true, false);
}


bool RoadTraffic::Is_Drivable_Road_Cell(Cell const & cell, bool on_bridge)
{
	return Is_Drivable_Road_Cell_Impl(cell, on_bridge, on_bridge);
}


CivicAlertLevel RoadTraffic::Civic_Alert_Level(void)
{
	return _State.Active ? static_cast<CivicAlertLevel>(_State.CivicAlert) : ALERT_CALM;
}


uint32_t RoadTraffic::Patients_Delivered(void)
{
	return _State.Active ? _State.PatientsDelivered : 0u;
}


uint32_t RoadTraffic::Riot_Dispatches(void)
{
	return _State.Active ? _State.RiotDispatches : 0u;
}


int RoadTraffic::Riot_Active_Count(void)
{
	if (!_State.Active) {
		return 0;
	}
	int count = 0;
	for (RiotSlot const & rs : _State.RiotSlots) {
		if (rs.Active != 0u) {
			++count;
		}
	}
	return count;
}


uint32_t RoadTraffic::Stations_Destroyed(void)
{
	return _State.Active ? _State.StationsDestroyed : 0u;
}


bool RoadTraffic::Last_Riot_Coord(Coord & out)
{
	if (!_State.Active || !_HasLastRiotCoord) {
		return false;
	}
	out = _LastRiotCoord;
	return true;
}


bool RoadTraffic::Last_Station_Loss_Coord(Coord & out)
{
	if (!_State.Active || !_HasLastStationLossCoord) {
		return false;
	}
	out = _LastStationLossCoord;
	return true;
}


bool RoadTraffic::Last_Evacuation_Coord(Coord & out)
{
	if (!_State.Active || !_HasLastEvacCoord) {
		return false;
	}
	out = _LastEvacCoord;
	return true;
}


bool RoadTraffic::Evaluate_Status_Light(
	int unit_id,
	double game_s,
	uint32_t unit_hash,
	float night_level,
	float emp_mul,
	bool calm,
	bool has_specialty_lights,
	TokyoVehLight::Result & out)
{
	out = TokyoVehLight::Result();
	if (!_State.Active || unit_id < 0 || emp_mul <= 0.002f) {
		return false;
	}
	VehicleSlot const * found = nullptr;
	for (int i = 0; i < MAX_TOTAL_SLOTS; ++i) {
		if (_State.Slots[i].Phase != VPHASE_INACTIVE && _State.Slots[i].UnitID == unit_id) {
			found = &_State.Slots[i];
			break;
		}
	}
	if (found == nullptr) {
		return false;
	}

	UnitClass const * const u = Find_Unit_By_ID(unit_id);
	char const * const ini_name = (u != nullptr && u->Class != nullptr) ? u->Class->IniName : nullptr;
	int rear_fwd = -64;
	int front_fwd = 62;
	int side_off = 20;
	if (ini_name != nullptr) {
		if (TokyoVehLight::Name_Equals(ini_name, "TKSHTL")) {
			rear_fwd = -114; front_fwd = 114; side_off = 24;
		} else if (TokyoVehLight::Name_Equals(ini_name, "TKAMBU")) {
			rear_fwd = -92; front_fwd = 84; side_off = 22;
		} else if (TokyoVehLight::Name_Equals(ini_name, "TKSHOB")) {
			rear_fwd = -86; front_fwd = 82; side_off = 22;
		} else if (TokyoVehLight::Name_Equals(ini_name, "TKCLNR")) {
			rear_fwd = -84; front_fwd = 94; side_off = 22;
		} else if (TokyoVehLight::Name_Equals(ini_name, "BUS")) {
			rear_fwd = -96; front_fwd = 96; side_off = 24;
		}
	}

	int const dir256 = (u != nullptr) ? static_cast<int>(u->PrimaryFacing.Current().As_Dir256()) : 224;
	float const rear_gain = TokyoVehLight::Rear_Facing_Gain(dir256);
	float const front_gain = TokyoVehLight::Rear_Facing_Gain(dir256 + 128);
	float const night = std::clamp(night_level, 0.0f, 1.0f);
	float const emp = std::clamp(emp_mul, 0.0f, 1.0f);
	float const phase = static_cast<float>(unit_hash & 255u) / 255.0f;

	// Render-only platoon brake-light cascade & LHT junction turn-signal evaluation (zero sim mutation).
	bool loco_moving = true;
	bool in_queue = false;
	bool leader_braking = false;
	int turn_dir = 0;
	if (u != nullptr && u->CurrentTube < TUBE_FIRST) {
		Cell const cc = u->Get_Cell();
		loco_moving = (u->Locomotion != nullptr && u->Locomotion->Is_Moving());
		in_queue = Is_In_Queue(u, cc);
		int sdx = 0, sdy = 0;
		bool const has_step = Get_Immediate_Step_Dir(u, *found, cc, sdx, sdy);
		if (has_step && !in_queue) {
			for (int k = 1; k <= 2 && !leader_braking; ++k) {
				Cell const probe(static_cast<short>(cc.X + sdx * k), static_cast<short>(cc.Y + sdy * k));
				if (!Cell_In_Play(probe)) break;
				for (ObjectClass const * obj = Map[probe].Cell_Occupier(); obj != nullptr; obj = obj->Next) {
					if (obj->RTTI != RTTI_UNIT || obj == u || Is_Stealthed_Object(obj)) continue;
					UnitClass const * other = static_cast<UnitClass const *>(obj);
					if (!other->IsActive || other->IsInLimbo || other->Strength <= 0) continue;
					if (other->Locomotion == nullptr || !other->Locomotion->Is_Moving()) {
						leader_braking = true;
						break;
					}
					int const oid = other->Fetch_ID();
					for (VehicleSlot const & os : _State.Slots) {
						if (os.Phase != VPHASE_INACTIVE && os.UnitID == oid) {
							if (os.WaitState != WAIT_NONE || os.Phase == VPHASE_SIGNAL_WAIT || os.Phase == VPHASE_YIELDING
								|| os.Phase == VPHASE_TRANSIT_STOP || os.Phase == VPHASE_ABANDONED) {
								leader_braking = true;
							}
							break;
						}
					}
					if (leader_braking) break;
				}
			}
		}
		if (found->Phase != VPHASE_ABANDONED && found->Phase != VPHASE_TRANSIT_STOP
			&& found->Phase != VPHASE_ON_SCENE && found->Phase != VPHASE_STAGING) {
			bool near_junc = Is_Junction_Road_Cell(cc);
			if (!near_junc && has_step) {
				for (int k = 1; k <= 2; ++k) {
					Cell const probe(static_cast<short>(cc.X + sdx * k), static_cast<short>(cc.Y + sdy * k));
					if (Is_Junction_Road_Cell(probe)) {
						near_junc = true;
						break;
					}
				}
			}
			int const dir8 = static_cast<int>(u->PrimaryFacing.Current().As_Dir8());
			turn_dir = Evaluate_Turn_Signal_Dir(dir8, found->CachedStepDX, found->CachedStepDY,
				cc.X, cc.Y, found->GoalCellX, found->GoalCellY, near_junc);
		}
	}

	auto emit_brake_lights = [&]() {
		float const vis = (0.48f + 0.52f * night) * emp;
		if (out.Count + 2 > TokyoVehLight::MAX_EMITTERS) return;
		TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
		e0.FwdLeptons = rear_fwd; e0.SideLeptons = -side_off; e0.HeightLeptons = 36;
		e0.R = 1.00f; e0.G = 0.06f; e0.B = 0.04f;
		e0.FlareStrength = std::clamp(0.88f * vis * rear_gain, 0.0f, 1.0f);
		e0.FlareRadiusPx = 1.85f;
		e0.GroundStrength = std::clamp(0.18f * vis * (0.35f + 0.65f * rear_gain), 0.0f, 0.30f);
		e0.GroundReach = 96.0f;

		TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
		e1.FwdLeptons = rear_fwd; e1.SideLeptons = side_off; e1.HeightLeptons = 36;
		e1.R = 1.00f; e1.G = 0.06f; e1.B = 0.04f;
		e1.FlareStrength = std::clamp(0.88f * vis * rear_gain, 0.0f, 1.0f);
		e1.FlareRadiusPx = 1.85f;
	};

	auto emit_turn_blinkers = [&](bool braking_already) {
		if (turn_dir == 0) return;
		float const blink = TokyoVehLight::Blinker_Wave(game_s, calm ? 0.70f : 1.40f, phase, calm);
		if (blink <= 0.02f) return;
		float const vis = (0.50f + 0.50f * night) * emp;
		int const tside = turn_dir * (side_off + 2);
		if (braking_already) {
			if (out.Count >= TokyoVehLight::MAX_EMITTERS) return;
			bool const use_rear = (rear_gain >= front_gain);
			float const gain = use_rear ? rear_gain : front_gain;
			TokyoVehLight::Emitter & eb = out.Emitters[out.Count++];
			eb.FwdLeptons = use_rear ? rear_fwd : front_fwd;
			eb.SideLeptons = tside;
			eb.HeightLeptons = 36;
			eb.R = 1.00f; eb.G = 0.60f; eb.B = 0.05f;
			eb.FlareStrength = std::clamp(0.90f * blink * vis * gain, 0.0f, 1.0f);
			eb.FlareRadiusPx = 1.70f;
			eb.GroundStrength = std::clamp(0.10f * blink * vis, 0.0f, 0.22f);
			eb.GroundReach = 72.0f;
		} else {
			if (out.Count < TokyoVehLight::MAX_EMITTERS && rear_gain > 0.02f) {
				TokyoVehLight::Emitter & er = out.Emitters[out.Count++];
				er.FwdLeptons = rear_fwd; er.SideLeptons = tside; er.HeightLeptons = 36;
				er.R = 1.00f; er.G = 0.60f; er.B = 0.05f;
				er.FlareStrength = std::clamp(0.90f * blink * vis * rear_gain, 0.0f, 1.0f);
				er.FlareRadiusPx = 1.70f;
				er.GroundStrength = std::clamp(0.10f * blink * vis, 0.0f, 0.22f);
				er.GroundReach = 72.0f;
			}
			if (out.Count < TokyoVehLight::MAX_EMITTERS && front_gain > 0.02f) {
				TokyoVehLight::Emitter & ef = out.Emitters[out.Count++];
				ef.FwdLeptons = front_fwd; ef.SideLeptons = tside; ef.HeightLeptons = 36;
				ef.R = 1.00f; ef.G = 0.60f; ef.B = 0.05f;
				ef.FlareStrength = std::clamp(0.90f * blink * vis * front_gain, 0.0f, 1.0f);
				ef.FlareRadiusPx = 1.70f;
				ef.GroundStrength = (out.Count == 1) ? std::clamp(0.10f * blink * vis, 0.0f, 0.22f) : 0.0f;
				ef.GroundReach = (out.Count == 1) ? 72.0f : 0.0f;
			}
		}
	};

	bool const show_brakes = Should_Show_Brake_Lights(
		found->Role, found->Phase, found->WaitState, loco_moving, in_queue, leader_braking);

	// Ambient civilian vehicle additive status lights: amber hazards on transit stop/abandoned,
	// platoon brake-light cascade, and LHT junction turn-signal blinkers.
	if (found->Role == ROLE_AMBIENT) {
		if (found->Phase == VPHASE_TRANSIT_STOP || found->Phase == VPHASE_ABANDONED) {
			float const haz = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.60f : 1.45f, phase, calm);
			float const vis = (0.52f + 0.48f * night) * emp;
			TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = rear_fwd; e0.SideLeptons = -(side_off + 2); e0.HeightLeptons = 38;
			e0.R = 1.00f; e0.G = 0.58f; e0.B = 0.06f;
			e0.FlareStrength = std::clamp(0.92f * haz * vis * rear_gain, 0.0f, 1.0f);
			e0.FlareRadiusPx = 1.95f;
			e0.GroundStrength = std::clamp(0.18f * haz * vis, 0.0f, 0.28f);
			e0.GroundReach = 105.0f;

			TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = rear_fwd; e1.SideLeptons = (side_off + 2); e1.HeightLeptons = 38;
			e1.R = 1.00f; e1.G = 0.58f; e1.B = 0.06f;
			e1.FlareStrength = std::clamp(0.92f * haz * vis * rear_gain, 0.0f, 1.0f);
			e1.FlareRadiusPx = 1.95f;

			if (found->Phase == VPHASE_ABANDONED) {
				TokyoVehLight::Emitter & e2 = out.Emitters[out.Count++];
				e2.FwdLeptons = front_fwd; e2.SideLeptons = 0; e2.HeightLeptons = 36;
				e2.R = 1.00f; e2.G = 0.54f; e2.B = 0.06f;
				e2.FlareStrength = std::clamp(0.84f * haz * vis * front_gain, 0.0f, 1.0f);
				e2.FlareRadiusPx = 1.80f;
			}
			return out.Count > 0;
		}
		if (show_brakes) {
			emit_brake_lights();
		}
		if (turn_dir != 0) {
			emit_turn_blinkers(show_brakes);
		}
		return out.Count > 0;
	}

	// Pass 1 (TokyoVehLight::Evaluate) already emits bespoke patlites/strobes for specialty Tokyo responders;
	// Pass 2 adds rear brake lights (including platoon cascade) and turn blinkers without overwriting Pass 1 (T-08).
	if (has_specialty_lights) {
		if (show_brakes) {
			emit_brake_lights();
		}
		if (turn_dir != 0) {
			emit_turn_blinkers(show_brakes);
		}
		return out.Count > 0;
	}

	bool const urgent = (found->Phase == VPHASE_RESPONDING || found->Phase == VPHASE_ON_SCENE
		|| found->Phase == VPHASE_STAGING || found->Phase == VPHASE_EVACUATING);
	float const vis = (urgent ? (0.64f + 0.36f * night) : (0.28f + 0.55f * night)) * std::clamp(emp_mul, 0.0f, 1.0f);

	if (found->Role == ROLE_POLICE) {
		float const r_p = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.65f : 2.0f, phase, calm);
		float const b_p = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.65f : 2.0f, phase + 0.5f, calm);

		TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
		e0.FwdLeptons = 10; e0.SideLeptons = -18; e0.HeightLeptons = 82;
		e0.R = 1.00f; e0.G = 0.10f; e0.B = 0.08f;
		e0.FlareStrength = std::clamp(0.95f * r_p * vis, 0.0f, 1.0f);
		e0.FlareRadiusPx = 2.55f;
		e0.GroundStrength = std::clamp(0.32f * r_p * vis, 0.0f, 0.45f);
		e0.GroundReach = 165.0f;
		e0.Streak = !calm && r_p > 0.60f;

		TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
		e1.FwdLeptons = 10; e1.SideLeptons = 18; e1.HeightLeptons = 82;
		e1.R = 0.18f; e1.G = 0.56f; e1.B = 1.00f;
		e1.FlareStrength = std::clamp(0.90f * b_p * vis, 0.0f, 1.0f);
		e1.FlareRadiusPx = 2.40f;
		e1.GroundStrength = std::clamp(0.28f * b_p * vis, 0.0f, 0.42f);
		e1.GroundReach = 155.0f;
		e1.Streak = !calm && b_p > 0.60f;
		return true;
	}

	if (found->Role == ROLE_FIRE) {
		float const l_p = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.70f : 2.25f, phase, calm);
		float const r_p = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.70f : 2.25f, phase + 0.5f, calm);

		TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
		e0.FwdLeptons = 56; e0.SideLeptons = -22; e0.HeightLeptons = 92;
		e0.R = 1.00f; e0.G = 0.14f; e0.B = 0.06f;
		e0.FlareStrength = std::clamp(0.96f * l_p * vis, 0.0f, 1.0f);
		e0.FlareRadiusPx = 2.65f;
		e0.GroundStrength = std::clamp(0.34f * l_p * vis, 0.0f, 0.46f);
		e0.GroundReach = 180.0f;
		e0.Streak = !calm && l_p > 0.60f;

		TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
		e1.FwdLeptons = 56; e1.SideLeptons = 22; e1.HeightLeptons = 92;
		e1.R = 1.00f; e1.G = 0.28f; e1.B = 0.10f;
		e1.FlareStrength = std::clamp(0.92f * r_p * vis, 0.0f, 1.0f);
		e1.FlareRadiusPx = 2.55f;
		e1.GroundStrength = std::clamp(0.30f * r_p * vis, 0.0f, 0.45f);
		e1.GroundReach = 175.0f;
		e1.Streak = !calm && r_p > 0.60f;
		return true;
	}

	if (found->Role == ROLE_AMBULANCE) {
		float const r_p = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.65f : 2.10f, phase, calm);
		float const w_p = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.65f : 2.10f, phase + 0.5f, calm);

		TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
		e0.FwdLeptons = 26; e0.SideLeptons = -20; e0.HeightLeptons = 86;
		e0.R = 1.00f; e0.G = 0.12f; e0.B = 0.16f;
		e0.FlareStrength = std::clamp(0.94f * r_p * vis, 0.0f, 1.0f);
		e0.FlareRadiusPx = 2.50f;
		e0.GroundStrength = std::clamp(0.28f * r_p * vis, 0.0f, 0.42f);
		e0.GroundReach = 160.0f;
		e0.Streak = !calm && r_p > 0.62f;

		TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
		e1.FwdLeptons = 26; e1.SideLeptons = 20; e1.HeightLeptons = 86;
		e1.R = 0.94f; e1.G = 0.98f; e1.B = 1.00f;
		e1.FlareStrength = std::clamp(0.90f * w_p * vis, 0.0f, 1.0f);
		e1.FlareRadiusPx = 2.35f;
		e1.GroundStrength = std::clamp(0.24f * w_p * vis, 0.0f, 0.38f);
		e1.GroundReach = 150.0f;
		e1.Streak = !calm && w_p > 0.62f;
		return true;
	}

	if (found->Role == ROLE_SWEEPER || found->Role == ROLE_RECOVERY) {
		float const amb = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.55f : 1.50f, phase, calm);
		TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
		e0.FwdLeptons = -18; e0.SideLeptons = 0; e0.HeightLeptons = 84;
		e0.R = 1.00f; e0.G = 0.70f; e0.B = 0.12f;
		e0.FlareStrength = std::clamp(0.84f * amb * vis, 0.0f, 1.0f);
		e0.FlareRadiusPx = 2.00f;
		e0.Streak = !calm && amb > 0.68f;
		return true;
	}

	return false;
}


bool RoadTraffic::Evaluate_Responder_Light(
	int unit_id,
	double game_s,
	uint32_t unit_hash,
	float night_level,
	float emp_mul,
	bool calm,
	TokyoVehLight::Result & out)
{
	return Evaluate_Status_Light(unit_id, game_s, unit_hash, night_level, emp_mul, calm, false, out);
}


void RoadTraffic::Render_FX(void)
{
	if (!_State.Active || !GpuCfx_Recording() || !GpuCfx_Can_Record(8) || TacticalMap == nullptr || Scen == nullptr) {
		return;
	}
	float const now_s = static_cast<float>(std::fmod(std::max(0.0, RenderInterp::Game_Seconds()), 10000.0));

	// Render brief emerald hospital intake pulses when an ambulance delivers evacuated survivors.
	int const cur_frame = static_cast<int>(Frame);
	for (HospitalPulse & hp : _HospitalPulses) {
		if (!hp.Active) {
			continue;
		}
		int const age_f = cur_frame - hp.StartFrame;
		if (age_f < 0 || age_f > 28) {
			hp.Active = false;
			continue;
		}
		if (!Is_Locally_Visible_Coord(hp.At)) {
			continue;
		}
		Point2D pp(0, 0);
		if (!TacticalMap->Coord_To_Pixel(hp.At, pp)) {
			continue;
		}
		float const t = static_cast<float>(age_f) / 28.0f;
		float const z = Ground_Depth_At(hp.At, static_cast<float>(pp.X), static_cast<float>(pp.Y)) - 8.0f;
		GpuCfxShape ring;
		ring.List = GPU_CFX_LIGHT;
		ring.Blend = GPU_CFX_SCREEN;
		ring.Kind = GPU_CFX_RING;
		ring.Seed = 0.37f;
		ring.Age = t;
		ring.Time = now_s;
		ring.R = 0.24f; ring.G = 0.98f; ring.B = 0.56f; ring.A = 0.68f * (1.0f - t);
		GpuCfx_Box(ring, static_cast<float>(pp.X), static_cast<float>(pp.Y), 20.0f + t * 28.0f, 12.0f + t * 16.0f, z);
	}

	for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
		VehicleSlot const & slot = _State.Slots[i];
		bool const active_fx_phase = (slot.Phase == VPHASE_ON_SCENE)
			|| (slot.Phase == VPHASE_STAGING && slot.Role == ROLE_POLICE);
		if (!active_fx_phase) {
			continue;
		}
		UnitClass const * u = Find_Unit_By_ID(slot.UnitID);
		if (u == nullptr) {
			continue;
		}
		Coord const from_c = u->Render_Coord();
		Coord to_c(
			static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
			static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128,
			0);
		to_c.Z = Map.Get_Height_GL(to_c) + 48;
		// Rule S5: gate Render_FX on local visibility of BOTH endpoints (from_c and to_c) so effects never leak shrouded scenes!
		if (!Is_Locally_Visible_Coord(from_c) || !Is_Locally_Visible_Coord(to_c)) {
			continue;
		}
		Coord nozzle_c = from_c;
		nozzle_c.Z += 64;

		Point2D p0(0, 0);
		Point2D p1(0, 0);
		if (!TacticalMap->Coord_To_Pixel(nozzle_c, p0) || !TacticalMap->Coord_To_Pixel(to_c, p1)) {
			continue;
		}
		float const z0 = Ground_Depth_At(from_c, static_cast<float>(p0.X), static_cast<float>(p0.Y)) - 12.0f;
		float const z1 = Ground_Depth_At(to_c, static_cast<float>(p1.X), static_cast<float>(p1.Y)) - 12.0f;
		float const seed_f = CrowdMath::Hash_Float(slot.SeedU);

		if (slot.Role == ROLE_FIRE) {
			GpuCfxShape jet;
			jet.List = GPU_CFX_WORLD;
			jet.Blend = GPU_CFX_ALPHA;
			jet.Kind = GPU_CFX_SPRAY;
			jet.Seed = seed_f;
			jet.Age = std::fmod(now_s * 1.8f + seed_f, 1.0f);
			jet.Time = now_s;
			jet.R = 0.78f; jet.G = 0.92f; jet.B = 1.00f; jet.A = 0.72f;
			jet.Upright = true;
			GpuCfx_Line(jet, static_cast<float>(p0.X), static_cast<float>(p0.Y),
				static_cast<float>(p1.X), static_cast<float>(p1.Y), 7.5f, 3.0f, z0, z1);

			GpuCfxShape steam;
			steam.List = GPU_CFX_WORLD;
			steam.Blend = GPU_CFX_ALPHA;
			steam.Kind = GPU_CFX_PUFF;
			steam.Seed = CrowdMath::Hash_Float(slot.SeedU ^ 0x57EAu);
			steam.Age = std::fmod(now_s * 0.9f + seed_f, 1.0f);
			steam.Time = now_s;
			steam.R = 0.88f; steam.G = 0.93f; steam.B = 0.98f; steam.A = 0.42f;
			steam.Upright = true;
			GpuCfx_Box(steam, static_cast<float>(p1.X), static_cast<float>(p1.Y) - 4.0f, 18.0f, 14.0f, z1 - 4.0f);
		} else if (slot.Role == ROLE_AMBULANCE) {
			float const pulse = std::fmod(now_s * 0.85f + seed_f, 1.0f);
			GpuCfxShape ring;
			ring.List = GPU_CFX_LIGHT;
			ring.Blend = GPU_CFX_SCREEN;
			ring.Kind = GPU_CFX_RING;
			ring.Seed = seed_f;
			ring.Age = pulse;
			ring.Time = now_s;
			ring.R = 0.28f; ring.G = 0.95f; ring.B = 0.62f; ring.A = 0.55f * (1.0f - pulse);
			GpuCfx_Box(ring, static_cast<float>(p1.X), static_cast<float>(p1.Y), 24.0f + pulse * 14.0f, 14.0f + pulse * 8.0f, z1);
		} else if (slot.Role == ROLE_POLICE) {
			// Two pulsing crimson-amber street road flares flanking the parked patrol cruiser to mark the active traffic cordon.
			float const dx_f = static_cast<float>(to_c.X - from_c.X);
			float const dy_f = static_cast<float>(to_c.Y - from_c.Y);
			float const len_f = std::max(std::hypot(dx_f, dy_f), 1.0f);
			float const ux = dx_f / len_f;
			float const uy = dy_f / len_f;
			float const rx = -uy;
			float const ry = ux;
			for (int k = 0; k < 2; ++k) {
				float const side = (k == 0) ? -192.0f : 192.0f;
				Coord fc(
					from_c.X + static_cast<int>(std::lround(ux * 210.0f + rx * side)),
					from_c.Y + static_cast<int>(std::lround(uy * 210.0f + ry * side)),
					0);
				fc.Z = Map.Get_Height_GL(fc);
				if (!Is_Locally_Visible_Coord(fc)) {
					continue;
				}
				Point2D fp(0, 0);
				if (!TacticalMap->Coord_To_Pixel(fc, fp)) {
					continue;
				}
				float const fz = Ground_Depth_At(fc, static_cast<float>(fp.X), static_cast<float>(fp.Y)) - 4.0f;
				float const flicker = 0.65f + 0.35f * std::sin(now_s * 11.0f + seed_f * 6.28f + static_cast<float>(k) * 2.1f);
				float const pulse = std::fmod(now_s * 1.4f + seed_f + static_cast<float>(k) * 0.45f, 1.0f);

				GpuCfxShape glow;
				glow.List = GPU_CFX_LIGHT;
				glow.Blend = GPU_CFX_SCREEN;
				glow.Kind = GPU_CFX_RING;
				glow.Seed = CrowdMath::Hash_Float(slot.SeedU ^ (0xF1A2u + static_cast<uint32_t>(k)));
				glow.Age = pulse;
				glow.Time = now_s;
				glow.R = 1.00f; glow.G = 0.28f; glow.B = 0.12f; glow.A = 0.62f * flicker * (1.0f - 0.45f * pulse);
				GpuCfx_Box(glow, static_cast<float>(fp.X), static_cast<float>(fp.Y), 10.0f + pulse * 8.0f, 6.0f + pulse * 5.0f, fz);

				GpuCfxShape spark;
				spark.List = GPU_CFX_WORLD;
				spark.Blend = GPU_CFX_ALPHA;
				spark.Kind = GPU_CFX_PUFF;
				spark.Seed = CrowdMath::Hash_Float(slot.SeedU ^ (0xC04Eu + static_cast<uint32_t>(k)));
				spark.Age = std::fmod(now_s * 2.4f + static_cast<float>(k) * 0.5f, 1.0f);
				spark.Time = now_s;
				spark.R = 1.00f; spark.G = 0.54f; spark.B = 0.26f; spark.A = 0.72f * flicker;
				spark.Upright = true;
				GpuCfx_Box(spark, static_cast<float>(fp.X), static_cast<float>(fp.Y) - 2.0f, 4.5f, 5.5f, fz - 3.0f);
			}
		} else if (slot.Role == ROLE_SWEEPER || slot.Role == ROLE_RECOVERY) {
			float const pulse = std::fmod(now_s * 1.15f + seed_f, 1.0f);
			GpuCfxShape ring;
			ring.List = GPU_CFX_LIGHT;
			ring.Blend = GPU_CFX_SCREEN;
			ring.Kind = GPU_CFX_RING;
			ring.Seed = seed_f;
			ring.Age = pulse;
			ring.Time = now_s;
			if (slot.Role == ROLE_RECOVERY) {
				ring.R = 1.00f; ring.G = 0.74f; ring.B = 0.16f; ring.A = 0.56f * (1.0f - pulse);
			} else {
				ring.R = 0.18f; ring.G = 0.90f; ring.B = 1.00f; ring.A = 0.60f * (1.0f - pulse);
			}
			GpuCfx_Box(ring, static_cast<float>(p1.X), static_cast<float>(p1.Y), 22.0f + pulse * 12.0f, 13.0f + pulse * 7.0f, z1);
		}
	}
}


char const * RoadTraffic::Hover_Name(int object_id, bool infantry)
{
	if (!_State.Active || object_id < 0) {
		return nullptr;
	}
	auto is_scene_visible = [](int16_t sx, int16_t sy) -> bool {
		if (sx == 0 && sy == 0) {
			return false;
		}
		Coord const sc(
			static_cast<int>(sx) * LEPTONS_PER_CELL + 128,
			static_cast<int>(sy) * LEPTONS_PER_CELL + 128, 0);
		return Is_Locally_Visible_Coord(sc);
	};
	if (infantry) {
		for (RiotSlot const & rs : _State.RiotSlots) {
			if (rs.Active != 0u && rs.InfantryID == object_id) {
				// Rule S5: never reveal shrouded/fogged/cloaked engagement targets in Riot Police tooltip.
				if (rs.Engaging != 0u) {
					InfantryClass const * officer = Find_Infantry_By_ID(object_id);
					bool target_vis = false;
					if (officer != nullptr && officer->TarCom != nullptr) {
						target_vis = Is_Locally_Visible_Coord(officer->TarCom->Center_Coord());
						if (target_vis) {
							RTTIType const tr = officer->TarCom->RTTI;
							if (tr == RTTI_UNIT || tr == RTTI_INFANTRY || tr == RTTI_BUILDING || tr == RTTI_AIRCRAFT) {
								TechnoClass const * tt = static_cast<TechnoClass const *>(officer->TarCom);
								if (tt->Cloak != UNCLOAKED || tt->Visual_Character() == VISUAL_HIDDEN) {
									target_vis = false;
								}
							}
						}
					} else {
						target_vis = is_scene_visible(rs.SceneCellX, rs.SceneCellY);
					}
					if (target_vis) {
						return "Riot Police - Engaging";
					}
				}
				return "Riot Police";
			}
		}
		return nullptr;
	}
	for (VehicleSlot const & s : _State.Slots) {
		if (s.Phase == VPHASE_INACTIVE || s.UnitID != object_id) {
			continue;
		}
		bool const scene_vis = is_scene_visible(s.SceneCellX, s.SceneCellY);
		switch (s.Role) {
			case ROLE_POLICE:
				if (s.Phase == VPHASE_STAGING) return scene_vis ? "Police Patrol - Staging" : "Police Patrol";
				return (s.Phase == VPHASE_ON_SCENE && scene_vis) ? "Police Patrol - Cordon" : "Police Patrol";
			case ROLE_FIRE:
				if (s.Phase == VPHASE_STAGING) return scene_vis ? "Fire Rescue - Staging" : "Fire Rescue";
				return (s.Phase == VPHASE_ON_SCENE && scene_vis) ? "Fire Rescue - Extinguishing" : "Fire Rescue";
			case ROLE_AMBULANCE:
				if (s.Phase == VPHASE_STAGING) return scene_vis ? "Ambulance - Staging" : "Ambulance";
				if (s.Phase == VPHASE_EVACUATING) return scene_vis ? "Ambulance - Evacuating" : "Ambulance";
				return (s.Phase == VPHASE_ON_SCENE && scene_vis) ? "Ambulance - Triage" : "Ambulance";
			case ROLE_SWEEPER: return "Hazard Sweeper";
			case ROLE_RECOVERY:
				return (s.Phase == VPHASE_ON_SCENE && scene_vis) ? "Municipal Recovery - Repairing" : "Municipal Recovery Rig";
			default:
				if (s.Phase == VPHASE_TRANSIT_STOP) return "Transit - Boarding";
				if (s.Phase == VPHASE_ABANDONED) return "Abandoned Vehicle";
				if (s.Phase == VPHASE_FLEEING && scene_vis) {
					return "Civilian Vehicle - Fleeing";
				}
				break;
		}
		UnitClass const * u = Find_Unit_By_ID(object_id);
		if (u != nullptr && u->Class != nullptr) {
			struct VehicleName { char const * Ini; char const * Label; };
			static constexpr VehicleName names[] = {
				{"TKSEDN", "Sedan"}, {"TKHATC", "Hatchback"}, {"TKKBOX", "Micro Wagon"},
				{"TKMPV", "Minivan"}, {"TKCPEX", "Coupe"}, {"TKCVAN", "Cargo Van"},
				{"TKCROS", "Crossover"}, {"TKKTR", "Mini Truck"}, {"TKKEI", "Compact Car"},
				{"TKTAXI", "Taxi"}, {"TKDELV", "Delivery Van"}, {"TKSHTL", "Shuttle"},
				{"TKMAIV", "Maintenance Rig"}, {"CAR", "Civilian Car"}, {"PICK", "Pickup Truck"},
				{"BUS", "Bus"}, {"WINI", "Motorhome"}, {"TRUCKA", "Truck"}, {"TRUCKB", "Truck"}
			};
			for (VehicleName const & name : names) {
				if (CrowdMath::Str_Eq_NoCase(u->Class->IniName, name.Ini)) {
					return name.Label;
				}
			}
		}
		return "Civilian Vehicle";
	}
	return nullptr;
}


void RoadTraffic::Draw_Hover_Hint(Surface &)
{
	// DisplayClass::Help_Text supplies the single cursor label.
}
