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
#include "atmosphere.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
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
#include "railtraffic.h"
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
#include "spawner.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "unit.h"
#include "unitind.h"
#include "unittype.h"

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
		uint16_t UrbanHubCount = 0u;
		uint16_t RoadCellCount = 0u;
		uint16_t PortalCount = 0u;
		uint16_t WaypointCount = 0u;
		std::array<uint16_t, 5> RoleCooldown{};
		std::array<RoadPortal, MAX_ROAD_PORTALS> Portals{};
		std::array<int32_t, MAX_ROAD_WAYPOINTS> Waypoints{};	// Packed (cx << 16) | cy
		std::array<VehicleSlot, MAX_TOTAL_SLOTS> Slots{};
		std::array<RiotSlot, MAX_RIOT_SLOTS> RiotSlots{};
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

	struct RoadGrid {
		bool Built = false;
		int X0 = 0;
		int Y0 = 0;
		int W = 0;
		int H = 0;
		std::vector<uint8_t> Flags;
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
	FleetRoster _Roster;
	std::vector<Cell> _ActiveRailCrossings;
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
			"TKDELV", "TKSHTL", "TKMAIV"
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

	bool Is_Traversable_Road_Bridge(CellClass const & cell)
	{
		if (cell.Is_Overlay_Rail_Bridge()
			|| Overlay_Is_Elevated_Rail(cell.Overlay)
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
			return false;
		}
		if (cell.IsUnderBridge && cell.IsBridgeTraversable) {
			CellClass const * deck = cell.IsBridgeDeck ? &cell : cell.BridgeDeckCell;
			if (deck != nullptr && (deck->Is_Overlay_Rail_Bridge()
				|| Overlay_Is_Elevated_Rail(deck->Overlay)
				|| (deck->Overlay >= OVERLAY_TRAIN_01 && deck->Overlay <= OVERLAY_TRAIN_12))) {
				return false;
			}
			return true;
		}
		return Overlay_Is_Any_Low_Bridge(cell.Overlay) && Overlay_Is_Standing_Low_Bridge(cell.Overlay);
	}

	bool Is_Ground_Rail_Crossing(Cell const & where)
	{
		if (!Cell_In_Play(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		if (cell.Land_Type() != LAND_RAILROAD || cell.Is_Overlay_Rail_Bridge()) {
			return false;
		}
		Cell const n(where.X, where.Y - 1);
		Cell const s(where.X, where.Y + 1);
		Cell const w(where.X - 1, where.Y);
		Cell const e(where.X + 1, where.Y);
		bool const ns = Cell_In_Play(n) && Cell_In_Play(s) && Is_Road_Tile(Map[n]) && Is_Road_Tile(Map[s]);
		bool const ew = Cell_In_Play(w) && Cell_In_Play(e) && Is_Road_Tile(Map[w]) && Is_Road_Tile(Map[e]);
		return ns || ew;
	}

	bool Is_Drivable_Road_Cell_Impl(Cell const & where, bool allow_bridge, bool require_bridge)
	{
		if (!Cell_In_Play(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		if (cell.Cell_Building() != nullptr) {
			return false;
		}
		bool const road_bridge = Is_Traversable_Road_Bridge(cell);
		if (require_bridge) {
			return road_bridge;
		}
		if (allow_bridge && road_bridge) {
			return true;
		}
		if (!allow_bridge && Overlay_Is_Any_Low_Bridge(cell.Overlay) && Overlay_Is_Standing_Low_Bridge(cell.Overlay)) {
			return true;
		}
		bool const rail_xng = Is_Ground_Rail_Crossing(where);
		if ((!rail_xng && !Is_Road_Tile(cell))
			|| cell.Land_Type() == LAND_WATER
			|| cell.Land_Type() == LAND_ROCK
			|| cell.Land_Type() == LAND_WALL
			|| (cell.Land_Type() == LAND_RAILROAD && !rail_xng)
			|| cell.Land_Type() == LAND_ICE
			|| cell.Is_Tile_Water()
			|| cell.Is_Tile_Cliff()
			|| cell.Is_Tile_Swamp()
			|| cell.Is_Overlay_Rail_Bridge()
			|| (!rail_xng && cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
			return false;
		}
		if (cell.Overlay != OVERLAY_NONE && !rail_xng) {
			if (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS
				|| cell.Overlay == OVERLAY_VEINHOLE
				|| cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
				return false;
			}
		}
		return true;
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
		if (mode == CrowdMath::MODE_NONE || Debug_Map || !Is_Tokyo()) {
			return false;
		}
		if (!RuleGate::Urban_Road_Traffic() || Session.IsWDT) {
			return false;
		}
		if (Session.Type == GAME_NORMAL) {
			return mode == CrowdMath::MODE_RICH || mode == CrowdMath::MODE_SPARSE;
		}
		return Session.Options.UrbanCivilians;
	}

	SimCrowdMath::SimRole Sim_Role_For_Vehicle(VehicleRole role)
	{
		switch (role) {
			case ROLE_POLICE: return SimCrowdMath::SROLE_POLICE;
			case ROLE_FIRE: return SimCrowdMath::SROLE_FIREFIGHTER;
			case ROLE_AMBULANCE: return SimCrowdMath::SROLE_PARAMEDIC;
			case ROLE_SWEEPER: return SimCrowdMath::SROLE_MAINTENANCE;
			default: return SimCrowdMath::SROLE_CIVILIAN;
		}
	}

	void Recall_Slot_Crew(VehicleSlot & slot, Coord const & pos, bool destroyed)
	{
		if ((slot.Flags & VFLAG_CREW_DEPLOYED) != 0u && slot.UnitID >= 0) {
			SimCrowd::Recall_Responder_Crew(slot.UnitID, pos, destroyed);
			slot.Flags &= static_cast<uint8_t>(~VFLAG_CREW_DEPLOYED);
		}
	}

	bool Near_Transit_Curb(int cx, int cy)
	{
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

	bool Is_Portal_Clear_Of_Combat(int cx, int cy)
	{
		Cell const c(cx, cy);
		if (!Is_Drivable_Road_Cell(c) || Map[c].Cell_Solid_Occupier() != nullptr) {
			return false;
		}
		HouseClass const * neutral = Neutral_House();
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0) {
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
					if (Map[c].Cell_Solid_Occupier() != nullptr) {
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

	bool Road_Node(Cell const & c)
	{
		if (!Cell_In_Play(c) || !Map.In_Local_Radar(c, false)) {
			return false;
		}
		return ((Grid_At(c.X, c.Y) & RCELL_ROAD) != 0u || Is_Traversable_Road_Bridge(Map[c])) && Is_Drivable_Road_Cell(c);
	}


	bool Road_Leg(Cell const & from, Cell const & goal, Cell & leg)
	{
		if (!Road_Node(goal)) {
			return false;
		}
		if (!Road_Node(from)) {
			return Find_Nearest_Drivable_Cell(from.X, from.Y, OFFROAD_RECOVERY_RADIUS_CELLS, leg);
		}
		if ((from.X == goal.X || from.Y == goal.Y) && Manhattan_Cells(from.X, from.Y, goal.X, goal.Y) <= LEG_CELLS) {
			Cell step = from;
			while (step != goal) {
				step.X += std::clamp(goal.X - step.X, -1, 1);
				step.Y += std::clamp(goal.Y - step.Y, -1, 1);
				if (!Road_Node(step)) {
					break;
				}
			}
			if (step == goal) {
				leg = goal;
				return true;
			}
		}
		if (!In_Road_Grid(from) || !In_Road_Grid(goal)) {
			return false;
		}
		auto index = [](Cell const & c) { return (c.Y - _Grid.Y0) * _Grid.W + c.X - _Grid.X0; };
		// Keep only the final goal in saved slots. Reconstruct the next straight stretch on demand.
		static std::vector<int> parent;
		static std::vector<Cell> queue;
		parent.assign(_Grid.Flags.size(), -1);
		queue.clear();
		queue.push_back(from);
		parent[index(from)] = 0;
		for (size_t i = 0; i < queue.size(); ++i) {
			Cell const cur = queue[i];
			if (cur == goal) {
				leg = cur;
				for (int j = static_cast<int>(i); j > 0; j = parent[index(queue[j])]) {
					Cell const prev = queue[parent[index(queue[j])]];
					if ((prev.X != leg.X && prev.Y != leg.Y)
						|| Manhattan_Cells(prev.X, prev.Y, leg.X, leg.Y) > LEG_CELLS) {
						leg = queue[j];
					}
				}
				return true;
			}
			for (int d = 0; d < 4; ++d) {
				Cell const next(cur.X + ROAD_DX[d], cur.Y + ROAD_DY[d]);
				if (In_Road_Grid(next) && parent[index(next)] < 0 && Road_Node(next)) {
					parent[index(next)] = static_cast<int>(i);
					queue.push_back(next);
				}
			}
		}
		return false;
	}


	bool Issue_Move_Cell(UnitClass * u, int cx, int cy)
	{
		if (u == nullptr || !u->IsActive || u->IsInLimbo) {
			return false;
		}
		Cell leg(cx, cy);
		if (!Road_Leg(u->Get_Cell(), Cell(cx, cy), leg)) {
			return false;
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
		u->Mark(MARK_UP);
		u->Delete_Me();
	}

	bool Is_Cell_Blocked_By_Police_Cordon(int cx, int cy, int & out_cordon_x, int & out_cordon_y)
	{
		for (int i = MAX_AMBIENT_SLOTS; i < MAX_TOTAL_SLOTS; ++i) {
			VehicleSlot const & s = _State.Slots[i];
			if (s.Role == ROLE_POLICE && (s.Phase == VPHASE_ON_SCENE || s.Phase == VPHASE_RESPONDING)) {
				if (Is_Inside_Cordon(cx, cy, s.SceneCellX, s.SceneCellY)) {
					out_cordon_x = s.SceneCellX;
					out_cordon_y = s.SceneCellY;
					return true;
				}
			}
		}
		return false;
	}

	bool Pick_Cruise_Waypoint(UnitClass * unit, VehicleSlot & slot)
	{
		Cell const from = unit->Get_Cell();
		int const facing = unit->PrimaryFacing.Current().As_Dir8();
		static int const DIR8_DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		static int const DIR8_DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		int const fdx = DIR8_DX[std::clamp(facing, 0, 7)];
		int const fdy = DIR8_DY[std::clamp(facing, 0, 7)];

		// Prefer connected road waypoints 12..16 cells ahead along arterials so cars cruise smoothly without halting.
		if (_State.WaypointCount > 0u) {
			int best_wp_score = -1;
			Cell best_wp(0, 0);
			int const probes = std::min<int>(static_cast<int>(_State.WaypointCount), 24);
			uint32_t const start_i = Lcg_Next(_State.RngState) % _State.WaypointCount;
			for (int k = 0; k < probes; ++k) {
				int32_t const packed = _State.Waypoints[(start_i + static_cast<uint32_t>(k)) % _State.WaypointCount];
				Cell const cand(static_cast<short>(packed >> 16), static_cast<short>(packed & 0xFFFF));
				int const dist = Manhattan_Cells(from.X, from.Y, cand.X, cand.Y);
				if (dist < 10 || dist > 26 || !Road_Node(cand) || Map[cand].Cell_Solid_Occupier() != nullptr) {
					continue;
				}
				int cord_x = 0, cord_y = 0;
				if (Is_Cell_Blocked_By_Police_Cordon(cand.X, cand.Y, cord_x, cord_y)
					&& Manhattan_Cells(cand.X, cand.Y, cord_x, cord_y) <= Manhattan_Cells(from.X, from.Y, cord_x, cord_y)) {
					continue;
				}
				int const align = (cand.X - from.X) * fdx + (cand.Y - from.Y) * fdy;
				int const dist_bonus = 24 - std::abs(dist - 15);
				int const score = (align > 0 ? 40 : (align == 0 ? 15 : 0)) + dist_bonus + Lcg_Range(_State.RngState, 0, 10);
				Cell leg;
				if (score > best_wp_score && Road_Leg(from, cand, leg)) {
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
				Cell const c(from.X + n * ROAD_DX[d], from.Y + n * ROAD_DY[d]);
				int cord_x = 0, cord_y = 0;
				if (!Road_Node(c) || Map[c].Cell_Solid_Occupier() != nullptr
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


	// Civilian cars come out of garages and go back into them. The map edge serves a map without any.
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
		uint8_t const wanted = Has_Garage() ? PFLAG_GARAGE : PFLAG_EDGE;
		int const start = static_cast<int>(Lcg_Next(_State.RngState) % _State.PortalCount);
		for (int i = 0; i < _State.PortalCount; ++i) {
			int const idx = (start + i) % _State.PortalCount;
			RoadPortal const & p = _State.Portals[idx];
			int cord_x = 0, cord_y = 0;
			if ((p.Flags & wanted) != 0u && Usable_Portal(p, ROLE_AMBIENT)
				&& Map[Cell(p.CellX, p.CellY)].Cell_Solid_Occupier() == nullptr
				&& Is_Portal_Clear_Of_Combat(p.CellX, p.CellY)
				&& !Is_Cell_Blocked_By_Police_Cordon(p.CellX, p.CellY, cord_x, cord_y)) {
				return idx;
			}
		}
		return -1;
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
			if (At_Exit(slot, goal) && Map[goal].Cell_Solid_Occupier() != nullptr) {
				return true;
			}
		}
		return false;
	}

	int Pick_Portal_For_Target(int tgt_x, int tgt_y, VehicleRole role, int min_dist, bool prefer_near, bool require_clear, Cell const * from = nullptr, uint8_t kinds = 0xFFu)
	{
		int best_free_idx = -1;
		int32_t best_free_score = -99999;
		int best_occ_idx = -1;
		int32_t best_occ_score = -99999;
		for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
			RoadPortal const & p = _State.Portals[i];
			if ((p.Flags & kinds & ~PFLAG_VALID) == 0u || !Usable_Portal(p, role)) {
				continue;
			}
			if (require_clear && !Is_Portal_Clear_Of_Combat(p.CellX, p.CellY)) {
				continue;
			}
			int32_t const sc = Score_Portal_For_Role(p.CellX, p.CellY, p.Flags, role, tgt_x, tgt_y, min_dist, prefer_near);
			if (sc <= -50000) {
				continue;
			}
			Cell const pcell(p.CellX, p.CellY);
			bool const occupied = Map[pcell].Cell_Solid_Occupier() != nullptr
				&& (from == nullptr || from->X != p.CellX || from->Y != p.CellY);
			int32_t const cur_best = occupied ? best_occ_score : best_free_score;
			Cell leg;
			if (sc > cur_best && (from == nullptr || (Road_Node(*from) && Road_Leg(*from, pcell, leg)))) {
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
		if (!Usable_Portal(p, role) || Map[cell].Cell_Solid_Occupier() != nullptr) {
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

	bool Check_Rail_Crossing_Active(Cell const & cur_cell, int goal_x, int goal_y)
	{
		if (_ActiveRailCrossings.empty() || !Cell_In_Play(cur_cell)) {
			return false;
		}
		bool const on_rail = (Map[cur_cell].Land_Type() == LAND_RAILROAD);
		for (Cell const & wc : _ActiveRailCrossings) {
			if (Should_Stop_For_Rail_Crossing(cur_cell.X, cur_cell.Y, goal_x, goal_y, on_rail, wc.X, wc.Y)) {
				return true;
			}
		}
		return false;
	}

	// Is the light ahead against this car while it can still halt in its cell? Its legs are straight, so the end of the leg tells
	// which way it goes. For a car that has none the way is looked up only on every fifth tick.
	bool Is_Held_By_Light(UnitClass * car, VehicleSlot const & slot, Cell const & at)
	{
		Cell leg = car->NavCom != nullptr ? car->NavCom->Center_Coord().As_Cell() : at;
		if (leg == at && ((slot.StateTicks % 5u) != 0u || !Road_Leg(at, Cell(slot.GoalCellX, slot.GoalCellY), leg))) {
			return false;
		}
		int const dx = leg.X - at.X;
		int const dy = leg.Y - at.Y;
		if ((dx == 0 && dy == 0) || (car->Locomotion != nullptr && car->Locomotion->Head_To_Coord().As_Cell() != at)) {
			return false;
		}
		bool const along_x = std::abs(dx) >= std::abs(dy);
		return RoadSignals::Car_Must_Wait(at, along_x ? std::clamp(dx, -1, 1) : 0, along_x ? 0 : std::clamp(dy, -1, 1), Frame);
	}

	// Does the car stand in the queue behind one that waits for a light or a train?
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
			UnitClass const * const other = Map[ahead].Cell_Unit();
			if (other == nullptr) {
				return false;
			}
			bool in_line = false;
			for (VehicleSlot const & slot : _State.Slots) {
				if (slot.Phase != VPHASE_INACTIVE && slot.UnitID == other->Fetch_ID()) {
					if (slot.Phase == VPHASE_SIGNAL_WAIT) {
						return true;
					}
					in_line = slot.Phase == VPHASE_CRUISING || slot.Phase == VPHASE_RETURNING;
				}
			}
			if (!in_line) {
				return false;
			}
		}
		return false;
	}

	// Sets off again after a halt, unless the light is red.
	void Drive_On(UnitClass * car, VehicleSlot & slot, Cell const & at)
	{
		slot.StateTicks = 0u;
		if (Is_Held_By_Light(car, slot, at)) {
			slot.Phase = VPHASE_SIGNAL_WAIT;
			return;
		}
		slot.Phase = VPHASE_CRUISING;
		Issue_Move_Cell(car, slot.GoalCellX, slot.GoalCellY);
	}

	bool Check_Military_Yield(UnitClass * car, VehicleSlot & slot)
	{
		if (slot.YieldCooldown > 0u) {
			return false;
		}
		HouseClass const * neutral = Neutral_House();
		Cell const cc = car->Get_Cell();
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * other = Units[i];
			if (other == nullptr || other == car || !other->IsActive || other->IsInLimbo || other->Strength <= 0) {
				continue;
			}
			if (other->House == neutral) {
				continue;
			}
			Cell const oc = other->Get_Cell();
			if (!Should_Yield_To_Military(cc.X, cc.Y, slot.GoalCellX, slot.GoalCellY, oc.X, oc.Y)) {
				continue;
			}
			int best_x = -1;
			int best_y = -1;
			int best_d = -1;
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					if (dx == 0 && dy == 0) {
						continue;
					}
					Cell const cand(cc.X + dx, cc.Y + dy);
					if (!Road_Node(cand) || Map[cand].Cell_Solid_Occupier() != nullptr) {
						continue;
					}
					Cell leg;
					if (!Road_Leg(cc, cand, leg)) {
						continue;
					}
					int const d = Manhattan_Cells(cand.X, cand.Y, oc.X, oc.Y);
					if (d > best_d) {
						best_d = d;
						best_x = cand.X;
						best_y = cand.Y;
					}
				}
			}
			if (best_x >= 0 && Issue_Move_Cell(car, best_x, best_y)) {
				slot.Phase = VPHASE_YIELDING;
				slot.StateTicks = 0u;
				slot.YieldCooldown = 45u;
				Emit_Event(RoadTraffic::EventKind::Horn, car->Center_Coord());
				return true;
			}
		}
		return false;
	}

	// Is there somebody in the first cell the car can still halt before?
	bool Is_Walker_Ahead(UnitClass * car, VehicleSlot const & slot, Cell const & at)
	{
		Cell leg = car->NavCom != nullptr ? car->NavCom->Center_Coord().As_Cell() : at;
		if (leg == at && !Road_Leg(at, Cell(slot.GoalCellX, slot.GoalCellY), leg)) {
			return false;
		}
		Cell ahead = at;
		if (car->Locomotion != nullptr && car->Locomotion->Is_Moving()) {
			ahead = car->Locomotion->Head_To_Coord().As_Cell();
		}
		if (ahead == leg) {
			return false;
		}
		ahead.X += std::clamp(leg.X - ahead.X, -1, 1);
		ahead.Y += std::clamp(leg.Y - ahead.Y, -1, 1);
		return SimCrowd::Is_Anybody_In_Cell(ahead);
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
			if (u->TarCom != nullptr && Chebyshev_Cells(at.X, at.Y, u->Get_Cell().X, u->Get_Cell().Y) <= 4) {
				++count;
			}
		}
		return count;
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

	bool Dispatch_Responder(VehicleRole role, int scene_x, int scene_y, int32_t target_bid)
	{
		int const role_idx = static_cast<int>(role);
		if (role_idx <= 0 || role_idx >= 5 || _State.RoleCooldown[role_idx] > 0u) {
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
		int portal_idx = Pick_Portal_For_Target(scene_x, scene_y, role, 5, true, true);
		if (portal_idx < 0) {
			return false;
		}

		RoadPortal const & portal = _State.Portals[portal_idx];
		int const standoff = (role == ROLE_POLICE) ? 3 : 2;
		int sx = scene_x;
		int sy = scene_y;
		Compute_StandOff_Cell(portal.CellX, portal.CellY, scene_x, scene_y, standoff, sx, sy);
		Cell dest_cell(sx, sy);
		if (!Find_Nearest_Drivable_Cell(sx, sy, 3, dest_cell)) {
			if (!Find_Nearest_Drivable_Cell(scene_x, scene_y, role == ROLE_POLICE ? POLICE_WALK_CELLS : 4, dest_cell)) {
				return false;
			}
		}

		portal_idx = Pick_Portal_For_Target(scene_x, scene_y, role, 5, true, true, &dest_cell);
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
		_State.RoleCooldown[role_idx] = Compute_Responder_Cooldown(has_station, static_cast<CivicAlertLevel>(_State.CivicAlert));
		++_State.DispatchesTotal;
		Issue_Move_Cell(unit, slot.GoalCellX, slot.GoalCellY);
		Emit_Responder_Siren(role, unit->Center_Coord());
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
				bool const can_resume = has_road_base && retries <= MAX_AMBIENT_STRANDED_RETRIES
					&& Pick_Cruise_Waypoint(u, slot) && Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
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
			if (already_leaving || slot.AgeTicks >= slot.LifeTicks || !Pick_Cruise_Waypoint(u, slot) || !Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY)) {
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
		if (!Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY)) {
			Despawn_Unit_Cleanly(u);
			slot = VehicleSlot();
		}
	}

	void Send_Ambulance_To_Hospital(UnitClass * u, VehicleSlot & slot)
	{
		Recall_Slot_Crew(slot, u->Center_Coord(), false);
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
			if (Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY)) {
				Emit_Event(RoadTraffic::EventKind::AmbulanceSiren, u->Center_Coord());
				return;
			}
		}
		Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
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
					Cell const c(slot.SceneCellX + dx, slot.SceneCellY + dy);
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
						return;
					}
				}
			}
		}
	}

	void Poll_Emergency_Incidents(bool ion_danger)
	{
		if (ion_danger) {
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

	void Step_Slot(VehicleSlot & slot, bool ion_danger)
	{
		if (slot.Phase == VPHASE_INACTIVE) {
			return;
		}
		HouseClass const * neutral = Neutral_House();
		UnitClass * u = Find_Unit_By_ID(slot.UnitID);
		if (u == nullptr) {
			Coord const last_c(static_cast<int>(slot.LastCellX) * LEPTONS_PER_CELL + 128,
				static_cast<int>(slot.LastCellY) * LEPTONS_PER_CELL + 128, 0);
			Recall_Slot_Crew(slot, last_c, true);
			slot = VehicleSlot();
			return;
		}
		if (u->House != neutral || u->CommandeeredFrom != HOUSE_NONE) {
			Recall_Slot_Crew(slot, u->Center_Coord(), false);
			slot = VehicleSlot();
			return;
		}

		++slot.AgeTicks;
		++slot.StateTicks;
		if (slot.YieldCooldown > 0u) {
			--slot.YieldCooldown;
		}
		if (slot.TransitCooldown > 0u) {
			--slot.TransitCooldown;
		}

		Cell const cc = u->Get_Cell();
		bool const moved = (cc.X != slot.LastCellX || cc.Y != slot.LastCellY);
		if (moved) {
			slot.LastCellX = static_cast<int16_t>(cc.X);
			slot.LastCellY = static_cast<int16_t>(cc.Y);
			slot.StuckTicks = 0u;
		} else if (slot.Phase != VPHASE_SIGNAL_WAIT && slot.Phase != VPHASE_ON_SCENE
			&& slot.Phase != VPHASE_TRANSIT_STOP && slot.Phase != VPHASE_ABANDONED) {
			if (slot.StuckTicks < 255u && !((slot.Phase == VPHASE_CRUISING || slot.Phase == VPHASE_RETURNING) && Is_In_Queue(u, cc))) {
				++slot.StuckTicks;
			}
		}

		bool const is_responder = (slot.Role != ROLE_AMBIENT);
		int const dist_goal = Manhattan_Cells(cc.X, cc.Y, slot.GoalCellX, slot.GoalCellY);

		// Damaged ambient car pulls over so its driver bails out on foot away from the real threat.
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
				slot.Phase = VPHASE_ABANDONED;
				slot.StateTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				return;
			}
		}

		// Keep abandoned cars bounded inside their slot while claimable; tow them cleanly on timeout,
		// ion danger, portal proximity (<= 2 cells), or excess wrecks so portals never jam and streets stay bounded.
		if (slot.Phase == VPHASE_ABANDONED) {
			bool const near_portal = At_Exit(slot, cc) || Near_Any_Portal(cc, 2);
			int abandoned_count = 0;
			for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
				if (_State.Slots[i].Phase == VPHASE_ABANDONED) {
					++abandoned_count;
				}
			}
			uint16_t const timeout = near_portal ? 90u : (abandoned_count > 2 ? 240u : 600u);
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

		// A car that has halted stays while somebody walks before it, four seconds at most. Then it goes on for two before it looks again.
		if (slot.Phase == VPHASE_SIGNAL_WAIT) {
			if (slot.StateTicks < 60u && ((slot.StateTicks % 5u) != 0u || Is_Walker_Ahead(u, slot, cc))) {
				return;
			}
			if (slot.StateTicks == 60u) {
				slot.YieldCooldown = std::max<uint8_t>(slot.YieldCooldown, 30u);
			}
		}

		// Responder self-preservation.
		if (is_responder && (slot.Phase == VPHASE_RESPONDING || slot.Phase == VPHASE_ON_SCENE)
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
			if (Check_Rail_Crossing_Active(cc, slot.GoalCellX, slot.GoalCellY)) {
				slot.StuckTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				return;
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
				Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Returning / fleeing vehicles despawn cleanly at their exit portal.
		if (slot.Phase == VPHASE_RETURNING || slot.Phase == VPHASE_FLEEING) {
			if (Check_Rail_Crossing_Active(cc, slot.GoalCellX, slot.GoalCellY)
				|| (slot.Phase == VPHASE_RETURNING && !ion_danger && Is_Held_By_Light(u, slot, cc))) {
				slot.StuckTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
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
				Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Responder en route to incident (overrides red lights, still respects active rail crossings, pulses periodic siren; aborts cleanly on ion danger).
		if (slot.Phase == VPHASE_RESPONDING) {
			if (ion_danger) {
				Send_Vehicle_Home(u, slot, false, cc.X, cc.Y);
				return;
			}
			if ((slot.StateTicks % 75u) == 25u) {
				Emit_Responder_Siren(static_cast<VehicleRole>(slot.Role), u->Center_Coord());
			}
			if (Check_Rail_Crossing_Active(cc, slot.GoalCellX, slot.GoalCellY)) {
				slot.StuckTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				return;
			}
			if (dist_goal <= 2 || Manhattan_Cells(cc.X, cc.Y, slot.SceneCellX, slot.SceneCellY) <= 3) {
				slot.Phase = VPHASE_ON_SCENE;
				slot.StateTicks = 0u;
				u->Assign_Mission(MISSION_GUARD);
				u->Assign_Destination(nullptr);
				if (u->Locomotion != nullptr) {
					u->Locomotion->Stop_Moving();
				}
				SimCrowdMath::SimRole const crew_role = Sim_Role_For_Vehicle(static_cast<VehicleRole>(slot.Role));
				if (crew_role != SimCrowdMath::SROLE_CIVILIAN && (slot.Flags & VFLAG_CREW_DEPLOYED) == 0u) {
					Coord const scene_c(
						static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
						static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128,
						0);
					if (SimCrowd::Deploy_Responder_Crew(slot.UnitID, crew_role, u->Center_Coord(), scene_c, 2) > 0) {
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
				Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Responder performing active scene work.
		if (slot.Phase == VPHASE_ON_SCENE) {
			if ((slot.StateTicks % 12u) == 6u) {
				Perform_On_Scene_Work(u, slot);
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

		// Ambient car yielding to military unit.
		if (slot.Phase == VPHASE_YIELDING) {
			if (slot.StateTicks >= 36u || (u->Locomotion != nullptr && !u->Locomotion->Is_Moving())) {
				Drive_On(u, slot, cc);
			}
			return;
		}

		// Ambient car waiting at red crosswalk signal or active railway grade crossing.
		if (slot.Phase == VPHASE_SIGNAL_WAIT) {
			bool const rail_wait = Check_Rail_Crossing_Active(cc, slot.GoalCellX, slot.GoalCellY);
			if (!rail_wait && (slot.StateTicks % 5u) == 0u && !Is_Held_By_Light(u, slot, cc)) {
				slot.Phase = VPHASE_CRUISING;
				slot.StateTicks = 0u;
				Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
			}
			return;
		}

		// Transit vehicle (taxi / shuttle / bus) brief curb stop dropping off commuters into SimCrowd.
		if (slot.Phase == VPHASE_TRANSIT_STOP) {
			if (slot.StateTicks == 12u) {
				int const drop_n = static_cast<int>(Lcg_Range(_State.RngState, 1, 2));
				if (SimCrowd::Spawn_Commuters_At(u->Center_Coord(), drop_n) > 0) {
					++_State.TransitStops;
				}
			}
			if (slot.StateTicks >= 45u) {
				slot.TransitCooldown = 180u;
				Drive_On(u, slot, cc);
			}
			return;
		}

		// Ambient cruising: check active Police cordons and divert away from active emergency zones.
		if ((slot.AgeTicks % 10u) == 0u) {
			int cord_x = 0, cord_y = 0;
			if (Is_Cell_Blocked_By_Police_Cordon(cc.X, cc.Y, cord_x, cord_y)
				|| Is_Cell_Blocked_By_Police_Cordon(slot.GoalCellX, slot.GoalCellY, cord_x, cord_y)) {
				if (Pick_Cruise_Waypoint(u, slot)) {
					Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
				} else {
					Send_Vehicle_Home(u, slot, true, cord_x, cord_y);
				}
				return;
			}
		}

		// Transit curb stop when a taxi/shuttle/bus passes an intact station or parking hub in calm weather.
		if ((slot.Flags & VFLAG_TRANSIT_CAPABLE) != 0u
			&& slot.TransitCooldown == 0u
			&& _State.CivicAlert <= ALERT_CAUTION
			&& (slot.AgeTicks % 6u) == 0u
			&& Near_Transit_Curb(cc.X, cc.Y)
			&& !Is_Beside_Signal(cc)) {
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
		if ((slot.AgeTicks % 3u) == 0u && slot.YieldCooldown == 0u && Is_Walker_Ahead(u, slot, cc)) {
			slot.Phase = VPHASE_SIGNAL_WAIT;
			slot.StateTicks = 0u;
			u->Assign_Mission(MISSION_GUARD);
			u->Assign_Destination(nullptr);
			if (u->Locomotion != nullptr) {
				u->Locomotion->Stop_Moving();
			}
			return;
		}
		if ((slot.AgeTicks % 5u) == 0u && Check_Military_Yield(u, slot)) {
			return;
		}
		if (Check_Rail_Crossing_Active(cc, slot.GoalCellX, slot.GoalCellY)
			|| Is_Held_By_Light(u, slot, cc)) {
			slot.Phase = VPHASE_SIGNAL_WAIT;
			slot.StateTicks = 0u;
			u->Assign_Mission(MISSION_GUARD);
			u->Assign_Destination(nullptr);
			if (u->Locomotion != nullptr) {
				u->Locomotion->Stop_Moving();
			}
			return;
		}
		if (dist_goal <= 2 || slot.StuckTicks >= 60u) {
			if (Pick_Cruise_Waypoint(u, slot) && Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY)) {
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
					// Advance when reaching the junction cell, or proactively extend collinear straight stretches.
					int const d_leg = Manhattan_Cells(cc.X, cc.Y, leg_c.X, leg_c.Y);
					if (d_leg == 0) {
						advance_leg = true;
					} else if (d_leg <= 2) {
						Cell next_leg;
						if (Road_Leg(cc, Cell(slot.GoalCellX, slot.GoalCellY), next_leg) && next_leg != leg_c) {
							advance_leg = true;
						}
					}
				}
			}
			if (advance_leg || ((slot.StateTicks % 45u) == 0u && (u->Locomotion == nullptr || !u->Locomotion->Is_Moving()))) {
				if (!Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY) && slot.StuckTicks >= STUCK_LIMIT_TICKS) {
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

	FootClass * Resolve_Exact_Attacker(int rtti, int32_t id, HouseClass const * expected_house, int cx, int cy, int radius_cells)
	{
		if (id < 0 || expected_house == nullptr) {
			return nullptr;
		}
		if (rtti == static_cast<int>(RTTI_INFANTRY)) {
			InfantryClass * inf = Find_Infantry_By_ID(id);
			if (inf != nullptr && inf->House == expected_house && inf->Class != nullptr && !inf->Class->IsCivilian) {
				Cell const cc = inf->Get_Cell();
				if (Chebyshev_Cells(cx, cy, cc.X, cc.Y) <= radius_cells) {
					return inf;
				}
			}
		} else if (rtti == static_cast<int>(RTTI_UNIT)) {
			UnitClass * u = Find_Unit_By_ID(id);
			if (u != nullptr && u->House == expected_house && u->Class != nullptr && !RoadTraffic::Is_Managed_Unit(id)) {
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
			if (cand->House != aggressor || cand->Class->IsCivilian || !cand->Is_Weapon_Equipped()) {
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
			// Never fall back to unarmed harvesters/MCVs/utility vehicles when looking for an armed aggressor.
			if (!cand->Is_Weapon_Equipped() || cand->Class->IsToHarvest || (cand->Class->DeploysInto != NULL && cand->Class->DeploysInto->IsConstructionYard)) {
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
		if (!_State.IsUrbanTheater) {
			return false;
		}
		if (Has_Intact_Station_For_Role(ROLE_POLICE)) {
			return true;
		}
		// Require a real intact Police Station or an intact Tokyo urban district (never rural/snow maps).
		return _State.UrbanHubCount >= 4u && _State.StationsDestroyed == 0u;
	}

	// The street in front of the nearest police station, else the nearest road over the edge of the map.
	int Pick_Riot_Portal(int x, int y, int max_dist)
	{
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
			if (best < 0 || (is_station && !best_is_station) || (is_station == best_is_station && dist < best_dist)) {
				best = static_cast<int>(i);
				best_dist = dist;
				best_is_station = is_station;
			}
		}
		return best;
	}

	bool Dispatch_Riot_Squad(int house_idx, int scene_x, int scene_y, int attacker_rtti = static_cast<int>(RTTI_NONE), int32_t attacker_id = -1)
	{
		if (!Can_Mobilize_Riot_Police()) {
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
			Cell place_c(spawn_cx, spawn_cy);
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
				Cell move_c(scene_x, scene_y);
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
			rs = RiotSlot();
			return;
		}
		++rs.AgeTicks;
		int const max_hp = (officer->Class != nullptr) ? static_cast<int>(officer->Class->MaxStrength) : 140;
		Cell const oc = officer->Get_Cell();
		if (Should_Riot_Retreat(officer->Strength, max_hp, rs.AgeTicks, rs.LifeTicks, rs.IdleTicks, ion_danger)) {
			// The end of his duty is the moment he turned back, so he does not turn round again.
			rs.LifeTicks = std::min(rs.LifeTicks, rs.AgeTicks);
			rs.Engaging = 0u;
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
		// Keep tracking the officer's already-serialized TarCom if it remains a valid aggressor in range,
		// otherwise acquire the nearest armed combat threat from the aggressor house.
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
			// Require a fresh, unconsumed violent incident (never stale or generic panic events).
			int sx = -1;
			int sy = -1;
			int chosen_inc = -1;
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
				sx = inc->X / LEPTONS_PER_CELL;
				sy = inc->Y / LEPTONS_PER_CELL;
				chosen_inc = i;
				break;
			}
			if (sx < 0 || chosen_inc < 0) {
				continue;
			}
			if (Find_Aggressor_Techno_Near(hid, sx, sy, RIOT_ENGAGE_RADIUS_CELLS + 2) == nullptr) {
				continue;
			}
			if (Dispatch_Riot_Squad(hid, sx, sy)) {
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

} // namespace


void RoadTraffic::Set_Event_Sink(void (*sink)(EventKind, Coord const &))
{
	_EventSink = sink;
}


void RoadTraffic::Reset(void)
{
	_State = DirectorState();
	_Grid = RoadGrid();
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

	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	_State.CivicAlert = static_cast<uint8_t>(Compute_Civic_Alert_Level(0, 0, 0, ion_danger));

	int const cap = Compute_Ambient_Cap(
		_State.RoadCellCount, _State.UrbanHubCount, _State.IsUrbanTheater,
		IonStormClass::Sim_Darkness(), IonStormClass::Sim_Rain_Level(), IonStormClass::Sim_Dust_Level(),
		ion_danger, mode);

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
			Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
		}
	}

	int st_pol = 0, st_fire = 0, st_hosp = 0;
	for (uint16_t i = 0u; i < _State.PortalCount; ++i) {
		if ((_State.Portals[i].Flags & PFLAG_POLICE_STATION) != 0u) ++st_pol;
		if ((_State.Portals[i].Flags & PFLAG_FIRE_STATION) != 0u) ++st_fire;
		if ((_State.Portals[i].Flags & PFLAG_HOSPITAL) != 0u) ++st_hosp;
	}
	DebugString("[ROADTRAFFIC] initialized: tokyo_fleet=%d roads=%d hubs=%d portals=%d (pol=%d fire=%d hosp=%d) waypoints=%d initial_cap=%d ion=%d\n",
		_Roster.HasTokyoFleet ? 1 : 0, static_cast<int>(_State.RoadCellCount), static_cast<int>(_State.UrbanHubCount),
		static_cast<int>(_State.PortalCount), st_pol, st_fire, st_hosp,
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
		for (VehicleSlot const & slot : _State.Slots) {
			if (slot.Phase != VPHASE_INACTIVE) {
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
	if (!_Grid.Built) {
		Rebuild_Road_Grid(false);
	}

	++_State.TickCount;
	for (uint16_t & cd : _State.RoleCooldown) {
		if (cd > 0u) {
			--cd;
		}
	}
	if (_State.RiotCooldown > 0u) {
		--_State.RiotCooldown;
	}

	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	int const rain = IonStormClass::Sim_Rain_Level();
	int const dust = IonStormClass::Sim_Dust_Level();
	int const dark = IonStormClass::Sim_Darkness();

	if ((_State.TickCount % 30u) == 0u) {
		Refresh_Station_Portals();
	}

	// Update deterministic citywide civic alert state every 15 ticks (1 s).
	if ((_State.TickCount % 15u) == 1u) {
		uint8_t const prev_alert = _State.CivicAlert;
		int const recent_inc = SimCrowd::Recent_Incidents_Within(900u);	// Last 60 s.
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
		if (prev_alert < static_cast<uint8_t>(ALERT_LOCKDOWN) && _State.CivicAlert == static_cast<uint8_t>(ALERT_LOCKDOWN)) {
			Coord center(
				(_Grid.X0 + _Grid.W / 2) * LEPTONS_PER_CELL,
				(_Grid.Y0 + _Grid.H / 2) * LEPTONS_PER_CELL, 0);
			Emit_Event(RoadTraffic::EventKind::CivicLockdown, center);
		}
	}

	// Snapshot active railway grade crossings deterministically (RailTraffic::Tick runs right before us).
	_ActiveRailCrossings.clear();
	RailTraffic::Collect_Warning_Crossings(_ActiveRailCrossings);

	for (VehicleSlot & slot : _State.Slots) {
		if (slot.Phase != VPHASE_INACTIVE) {
			Step_Slot(slot, ion_danger);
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

	// Replenish ambient traffic scaled by deterministic citywide civic alert level.
	if (!ion_danger && _State.PortalCount > 0u) {
		int cap = Compute_Ambient_Cap(
			_State.RoadCellCount, _State.UrbanHubCount, _State.IsUrbanTheater,
			dark, rain, dust, false, static_cast<CrowdMath::ModeOverride>(_State.Mode));
		cap = (cap * Alert_Cap_Percent(static_cast<CivicAlertLevel>(_State.CivicAlert)) + 99) / 100;
		int const live_amb = Ambient_Count();
		if (live_amb < cap) {
			if (_State.SpawnCooldown > 0u) {
				--_State.SpawnCooldown;
			} else {
				_State.SpawnCooldown = 45u;
				int free_slot = -1;
				for (int i = 0; i < MAX_AMBIENT_SLOTS; ++i) {
					if (_State.Slots[i].Phase == VPHASE_INACTIVE) {
						free_slot = i;
						break;
					}
				}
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
								Issue_Move_Cell(u, slot.GoalCellX, slot.GoalCellY);
							}
						}
					}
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
	if (!_State.Active || IonStormClass::Sim_Ion_Approaching()) {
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
	// Restrict immediate Riot Police escalation to fresh lethal/violent incidents in Tokyo urban zones with a Police Station.
	bool const violent_offense = Is_Violent_Riot_Incident(kind)
		&& kind != SimCrowdMath::INC_INJURY;
	if (violent_offense && Can_Mobilize_Riot_Police()
		&& instigator_house >= 0 && instigator_house < Houses.Count() && instigator_house < SimCrowdMath::MAX_HOUSES) {
		HouseClass const * h = Houses[instigator_house];
		HouseClass const * neutral = Neutral_House();
		if (h != nullptr && h != neutral && h->Class != nullptr && !h->Class->IsMultiplayPassive && !h->IsDefeated) {
			int active_riot = 0;
			for (RiotSlot const & rs : _State.RiotSlots) {
				if (rs.Active != 0u) {
					++active_riot;
				}
			}
			SimCrowdMath::HouseCollateral const stats = SimCrowd::House_Stats(instigator_house);
			int const effective_kills = static_cast<int>(stats.Killed);
			int const att_rtti = (attacker != nullptr && (attacker->RTTI == RTTI_INFANTRY || attacker->RTTI == RTTI_UNIT))
				? static_cast<int>(attacker->RTTI) : static_cast<int>(RTTI_NONE);
			int32_t const att_id = (att_rtti != static_cast<int>(RTTI_NONE)) ? attacker->Fetch_ID() : -1;
			if (Should_Deploy_Riot_Police(effective_kills, false, active_riot, _State.RiotCooldown)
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
		if (u == nullptr) {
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
	if (_State.Active) {
		for (uint16_t & cd : _State.RoleCooldown) {
			stream.Serialize(cd);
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
			stream.Serialize(s.UnitID);
			stream.Serialize(s.Role);
			stream.Serialize(s.Phase);
			stream.Serialize(s.StuckTicks);
			stream.Serialize(s.YieldCooldown);
			if (has_civic) {
				stream.Serialize(s.PatientsOnboard);
			} else if (stream.Is_Loading()) {
				s.PatientsOnboard = 0u;
			}
			if (has_wave_c) {
				stream.Serialize(s.Flags);
				stream.Serialize(s.TransitCooldown);
			} else if (stream.Is_Loading()) {
				s.Flags = VFLAG_NONE;
				s.TransitCooldown = 0u;
			}
			stream.Serialize(s.GoalCellX);
			stream.Serialize(s.GoalCellY);
			stream.Serialize(s.SceneCellX);
			stream.Serialize(s.SceneCellY);
			stream.Serialize(s.LastCellX);
			stream.Serialize(s.LastCellY);
			stream.Serialize(s.TargetBuildingID);
			stream.Serialize(s.StateTicks);
			stream.Serialize(s.AgeTicks);
			stream.Serialize(s.LifeTicks);
			stream.Serialize(s.SeedU);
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
	}
	if (stream.Is_Loading()) {
		_Grid = RoadGrid();
		_Roster = FleetRoster();
		for (HospitalPulse & hp : _HospitalPulses) {
			hp = HospitalPulse();
		}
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
	h = Mix_CRC(h, _State.RngState);
	h = Mix_CRC(h, _State.TickCount);
	h = Mix_CRC(h, static_cast<uint32_t>(_State.CivicAlert) | (_State.DispatchesTotal << 8));
	h = Mix_CRC(h, _State.FiresExtinguished);
	h = Mix_CRC(h, _State.CiviliansStabilized);
	h = Mix_CRC(h, _State.PatientsDelivered);
	h = Mix_CRC(h, _State.TransitStops | (_State.DriversBailed << 16));
	h = Mix_CRC(h, _State.RiotDispatches | (_State.StationsDestroyed << 16));
	h = Mix_CRC(h, static_cast<uint32_t>(_State.RiotCooldown));
	for (VehicleSlot const & s : _State.Slots) {
		if (s.Phase == VPHASE_INACTIVE) {
			continue;
		}
		h = Mix_CRC(h, static_cast<uint32_t>(s.UnitID));
		h = Mix_CRC(h, static_cast<uint32_t>(s.Role) | (static_cast<uint32_t>(s.Phase) << 8)
			| (static_cast<uint32_t>(s.PatientsOnboard) << 16) | (static_cast<uint32_t>(s.Flags) << 20)
			| (static_cast<uint32_t>(s.StateTicks & 0xFu) << 28));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(s.GoalCellX)) << 16) | static_cast<uint32_t>(static_cast<uint16_t>(s.GoalCellY)));
	}
	for (RiotSlot const & rs : _State.RiotSlots) {
		if (rs.Active == 0u) {
			continue;
		}
		h = Mix_CRC(h, static_cast<uint32_t>(rs.InfantryID));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(rs.AggressorHouse)) | (static_cast<uint32_t>(rs.Engaging) << 16) | (static_cast<uint32_t>(rs.AgeTicks & 0xFFu) << 24));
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
		uint8_t const ph = _State.Slots[i].Phase;
		if (ph == VPHASE_SIGNAL_WAIT || ph == VPHASE_YIELDING
			|| ph == VPHASE_TRANSIT_STOP || ph == VPHASE_ABANDONED) {
			return true;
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


bool RoadTraffic::Evaluate_Responder_Light(
	int unit_id,
	double game_s,
	uint32_t unit_hash,
	float night_level,
	float emp_mul,
	bool calm,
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

	float const night = std::clamp(night_level, 0.0f, 1.0f);
	float const phase = static_cast<float>(unit_hash & 255u) / 255.0f;

	// Ambient civilian vehicle brake lights (red-light / military yield) and amber hazard flashers (transit stop / abandoned).
	if (found->Role == ROLE_AMBIENT) {
		if (found->Phase == VPHASE_SIGNAL_WAIT || found->Phase == VPHASE_YIELDING) {
			float const vis = (0.48f + 0.52f * night) * std::clamp(emp_mul, 0.0f, 1.0f);
			TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = -64; e0.SideLeptons = -20; e0.HeightLeptons = 36;
			e0.R = 1.00f; e0.G = 0.06f; e0.B = 0.04f;
			e0.FlareStrength = std::clamp(0.88f * vis, 0.0f, 1.0f);
			e0.FlareRadiusPx = 1.85f;
			e0.GroundStrength = std::clamp(0.18f * vis, 0.0f, 0.30f);
			e0.GroundReach = 96.0f;

			TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = -64; e1.SideLeptons = 20; e1.HeightLeptons = 36;
			e1.R = 1.00f; e1.G = 0.06f; e1.B = 0.04f;
			e1.FlareStrength = std::clamp(0.88f * vis, 0.0f, 1.0f);
			e1.FlareRadiusPx = 1.85f;
			return true;
		}
		if (found->Phase == VPHASE_TRANSIT_STOP || found->Phase == VPHASE_ABANDONED) {
			float const haz = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.60f : 1.45f, phase, calm);
			float const vis = (0.52f + 0.48f * night) * std::clamp(emp_mul, 0.0f, 1.0f);
			TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
			e0.FwdLeptons = -62; e0.SideLeptons = -22; e0.HeightLeptons = 38;
			e0.R = 1.00f; e0.G = 0.58f; e0.B = 0.06f;
			e0.FlareStrength = std::clamp(0.92f * haz * vis, 0.0f, 1.0f);
			e0.FlareRadiusPx = 1.95f;
			e0.GroundStrength = std::clamp(0.18f * haz * vis, 0.0f, 0.28f);
			e0.GroundReach = 105.0f;

			TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
			e1.FwdLeptons = -62; e1.SideLeptons = 22; e1.HeightLeptons = 38;
			e1.R = 1.00f; e1.G = 0.58f; e1.B = 0.06f;
			e1.FlareStrength = std::clamp(0.92f * haz * vis, 0.0f, 1.0f);
			e1.FlareRadiusPx = 1.95f;

			if (found->Phase == VPHASE_ABANDONED) {
				TokyoVehLight::Emitter & e2 = out.Emitters[out.Count++];
				e2.FwdLeptons = 62; e2.SideLeptons = 0; e2.HeightLeptons = 36;
				e2.R = 1.00f; e2.G = 0.54f; e2.B = 0.06f;
				e2.FlareStrength = std::clamp(0.84f * haz * vis, 0.0f, 1.0f);
				e2.FlareRadiusPx = 1.80f;
			}
			return true;
		}
		return false;
	}

	bool const urgent = (found->Phase == VPHASE_RESPONDING || found->Phase == VPHASE_ON_SCENE || found->Phase == VPHASE_EVACUATING);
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

	if (found->Role == ROLE_SWEEPER) {
		float const amb = TokyoVehLight::Strobe_Wave(game_s, calm ? 0.55f : 1.50f, phase, calm);
		TokyoVehLight::Emitter & e0 = out.Emitters[out.Count++];
		e0.FwdLeptons = 88; e0.SideLeptons = 0; e0.HeightLeptons = 12;
		e0.R = 0.14f; e0.G = 0.92f; e0.B = 1.00f;
		e0.FlareStrength = std::clamp(0.55f * vis, 0.0f, 1.0f);
		e0.FlareRadiusPx = 1.95f;
		e0.GroundStrength = std::clamp(0.32f * vis, 0.0f, 0.45f);
		e0.GroundReach = 150.0f;

		TokyoVehLight::Emitter & e1 = out.Emitters[out.Count++];
		e1.FwdLeptons = -18; e1.SideLeptons = 0; e1.HeightLeptons = 84;
		e1.R = 1.00f; e1.G = 0.70f; e1.B = 0.12f;
		e1.FlareStrength = std::clamp(0.84f * amb * vis, 0.0f, 1.0f);
		e1.FlareRadiusPx = 2.00f;
		e1.Streak = !calm && amb > 0.68f;
		return true;
	}

	return false;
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
		if (slot.Phase != VPHASE_ON_SCENE) {
			continue;
		}
		UnitClass const * u = Find_Unit_By_ID(slot.UnitID);
		if (u == nullptr) {
			continue;
		}
		Coord const from_c = u->Render_Coord();
		if (!Is_Locally_Visible_Coord(from_c)) {
			continue;
		}
		Coord to_c(
			static_cast<int>(slot.SceneCellX) * LEPTONS_PER_CELL + 128,
			static_cast<int>(slot.SceneCellY) * LEPTONS_PER_CELL + 128,
			0);
		to_c.Z = Map.Get_Height_GL(to_c) + 48;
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
		} else if (slot.Role == ROLE_SWEEPER) {
			float const pulse = std::fmod(now_s * 1.15f + seed_f, 1.0f);
			GpuCfxShape ring;
			ring.List = GPU_CFX_LIGHT;
			ring.Blend = GPU_CFX_SCREEN;
			ring.Kind = GPU_CFX_RING;
			ring.Seed = seed_f;
			ring.Age = pulse;
			ring.Time = now_s;
			ring.R = 0.18f; ring.G = 0.90f; ring.B = 1.00f; ring.A = 0.60f * (1.0f - pulse);
			GpuCfx_Box(ring, static_cast<float>(p1.X), static_cast<float>(p1.Y), 22.0f + pulse * 12.0f, 13.0f + pulse * 7.0f, z1);
		}
	}
}


char const * RoadTraffic::Hover_Name(int object_id, bool infantry)
{
	if (!_State.Active || object_id < 0) {
		return nullptr;
	}
	if (infantry) {
		for (RiotSlot const & rs : _State.RiotSlots) {
			if (rs.Active != 0u && rs.InfantryID == object_id) {
				return rs.Engaging ? "Riot Police - Engaging" : "Riot Police";
			}
		}
		return nullptr;
	}
	for (VehicleSlot const & s : _State.Slots) {
		if (s.Phase == VPHASE_INACTIVE || s.UnitID != object_id) {
			continue;
		}
		switch (s.Role) {
			case ROLE_POLICE: return s.Phase == VPHASE_ON_SCENE ? "Police Patrol - Cordon" : "Police Patrol";
			case ROLE_FIRE: return s.Phase == VPHASE_ON_SCENE ? "Fire Rescue - Extinguishing" : "Fire Rescue";
			case ROLE_AMBULANCE:
				if (s.Phase == VPHASE_EVACUATING) return "Ambulance - Evacuating";
				return s.Phase == VPHASE_ON_SCENE ? "Ambulance - Triage" : "Ambulance";
			case ROLE_SWEEPER: return "Hazard Sweeper";
			default:
				if (s.Phase == VPHASE_TRANSIT_STOP) return "Transit - Boarding";
				if (s.Phase == VPHASE_ABANDONED) return "Abandoned Vehicle";
				if (s.Phase == VPHASE_FLEEING) return "Civilian Vehicle - Fleeing";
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
