/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "urbandirector.h"

#include "_infantr.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "anim.h"
#include "animtype.h"
#include "atmosphere.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "cloak.hh"
#include "crowdmath.h"
#include "dbgprint.h"
#include "elevrail.h"
#include "fog.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "ini.h"
#include "ion.h"
#include "isotype.h"
#include "observerzoom.h"
#include "overlay.h"
#include "overlay.hh"
#include "overtype.h"
#include "quarantine.h"
#include "railtraffic.h"
#include "ramp.hh"
#include "rulegate.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "simcrowd.h"
#include "super.hh"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "trafficsignal.h"
#include "unit.h"
#include "unittype.h"
#include "visual.hh"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

	using namespace UrbanDirectorMath;
	using namespace UrbanGeofence;

	struct DirectorRuntime {
		Capability Cap = Capability::Disabled;
		ScenarioOverrides Overrides{};
		uint32_t TickCount = 0u;
		uint16_t SliceCursor = 0u;
		uint16_t TibSliceCursor = 0u;
		uint8_t PostStormInspectPending = 0u;
		uint8_t WasSevereWeather = 0u;
		uint8_t CrossingCount = 0u;
		uint8_t TransitHubCount = 0u;
		uint8_t IncidentHead = 0u;
		uint8_t IncidentCount = 0u;
		uint8_t IslandsDirty = 0u;
		uint8_t StaticDirty = 0u;

		int OriginX = 0;
		int OriginY = 0;
		int MapW = 0;
		int MapH = 0;
		int SectorW = 0;
		int SectorH = 0;
		int DistrictW = 0;
		int DistrictH = 0;

		DiurnalRegime Diurnal = DiurnalRegime::Midday;
		WeatherRegime Weather = WeatherRegime::Clear;
		int16_t HourMinutes = 720;
		int16_t CloudLevel = 0;
		int16_t RainLevel = 0;
		int16_t DustLevel = 0;
		int16_t MorningFogLevel = 0;
		int8_t WeatherSysType = 0;
		uint8_t IonApproaching = 0u;
		uint8_t IonActive = 0u;

		std::vector<SectorCell> Sectors;
		std::vector<DistrictAlert> Districts;
		std::vector<uint16_t> RoadIslands;
		std::vector<uint16_t> WalkIslands;

		std::array<GradeCrossingDef, MAX_GRADE_CROSSINGS> Crossings{};
		std::array<CrossingRuntime, MAX_GRADE_CROSSINGS> CrossingStates{};
		std::array<TransitHubDef, MAX_TRANSIT_HUBS> TransitHubs{};
		std::array<TransitArrivalEvent, MAX_TRANSIT_ARRIVALS> TransitArrivals{};
		std::array<UrbanIncident, MAX_URBAN_INCIDENTS> Incidents{};

		UrbanGeofence::Engine Geofence{};
	};

	// Pre-allocated scratch buffers (never allocated per tick).
	struct ScratchBuffers {
		std::vector<int32_t> IslandBfsQueue;
		std::vector<uint16_t> SectorGeoBits;
		std::vector<uint8_t> KosenkyoMask;
		std::array<BaseMemberFootprint, 96> HouseCands{};
		std::array<LocalBaseBox, MAX_LOCAL_BASE_BOXES> RawBaseBoxes{};
	};

	DirectorRuntime _State{};
	ScratchBuffers _Scratch{};
	PresentationSnapshot _Snapshot{};
	void (*_CrossingEventSink)(Coord const &) = nullptr;

	// Presentation/diagnostic telemetry counters (never serialized, excluded from SIMCRC).
	int _DiagArrivalWaves = 0;
	int _ReportedGpuPeds = 0;

	// Pending INI overrides & authored fences read during Read_Map(ini), consumed in Init().
	ScenarioOverrides _PendingOverrides{};
	std::array<AuthoredFence, MAX_AUTHORED_FENCES> _PendingAuthored{};
	uint8_t _PendingAuthoredCount = 0u;
	bool _HasPendingMapRead = false;

	bool Cell_In_Play(Cell const & c)
	{
		return c.X >= 0 && c.Y >= 0 && c.X < MAP_CELL_W && c.Y < MAP_CELL_H
			&& Map.Is_Valid(c) && Map.In_Radar(c);
	}

	bool Is_Tokyo_Map(void)
	{
		return Scen != nullptr && (Scen->Theater == THEATER_TOKYO || IonStormClass::Sim_Env() == Atmosphere::ENV_TOKYO);
	}

	// Rule S1: Absolute Stealth Blindness in simulation logic.
	bool Is_Stealthed_Techno(TechnoClass const * t)
	{
		return t == nullptr || t->Cloak != UNCLOAKED || t->Is_Using_Stealth();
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
		if (HalfCliff::Is_Quarantine_Pad(further) || HalfCliff::Is_Airport_Ground(further)
			|| further == HalfCliff::FURTHER_FARM_TRACKS
			|| further == HalfCliff::FURTHER_QUAYS || further == HalfCliff::FURTHER_WHARVES) {
			return false;
		}
		if (IsometricTileTypeClass::DirtRoadSlopes != ISOTILE_INVALID
			&& cell.ITType >= IsometricTileTypeClass::DirtRoadSlopes
			&& cell.ITType < IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_SLOPES_COUNT) {
			return false;
		}
		return cell.Land_Type() == LAND_ROAD || cell.Is_Tile_Narrow_Road();
	}

	bool Is_Arterial_Road_Tile(CellClass const & cell)
	{
		if (!Is_Road_Tile(cell)) {
			return false;
		}
		return cell.Is_Tile_Paved_Road()
			|| cell.Is_Tile_Paved_Road_End()
			|| cell.Is_Tile_Paved_Road_Slope();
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

	bool Is_Ground_Rail_Cell(CellClass const & cell)
	{
		if (cell.Is_Overlay_Rail_Bridge() || Overlay_Is_Elevated_Rail(cell.Overlay)) {
			return false;
		}
		return cell.Land_Type() == LAND_RAILROAD
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12);
	}

	bool Is_Road_Or_RoadBridge(Cell const & c)
	{
		if (!Cell_In_Play(c)) return false;
		CellClass const & cell = Map[c];
		return Is_Road_Tile(cell) || Is_Traversable_Road_Bridge(cell);
	}

	// Supports 1..3 consecutive parallel ground-rail tracks crossed by a N-S or E-W road (fixes T-01).
	bool Is_Multi_Track_Crossing(Cell const & where, bool & out_ns, int & out_tracks)
	{
		out_ns = false;
		out_tracks = 0;
		if (!Cell_In_Play(where) || !Is_Ground_Rail_Cell(Map[where])) {
			return false;
		}
		auto check_axis = [&](int dx, int dy, int & span_len) -> bool {
			int neg = 0;
			while (neg < 3) {
				Cell const c(where.X - dx * (neg + 1), where.Y - dy * (neg + 1));
				if (Cell_In_Play(c) && Is_Ground_Rail_Cell(Map[c])) {
					++neg;
				} else {
					break;
				}
			}
			int pos = 0;
			while (pos < 3) {
				Cell const c(where.X + dx * (pos + 1), where.Y + dy * (pos + 1));
				if (Cell_In_Play(c) && Is_Ground_Rail_Cell(Map[c])) {
					++pos;
				} else {
					break;
				}
			}
			int const total = neg + 1 + pos;
			if (total < 1 || total > 3) {
				return false;
			}
			Cell const end_a(where.X - dx * (neg + 1), where.Y - dy * (neg + 1));
			Cell const end_b(where.X + dx * (pos + 1), where.Y + dy * (pos + 1));
			if (Is_Road_Or_RoadBridge(end_a) && Is_Road_Or_RoadBridge(end_b)) {
				span_len = total;
				return true;
			}
			return false;
		};

		int ns_len = 0, ew_len = 0;
		if (check_axis(0, 1, ns_len)) {
			out_ns = true;
			out_tracks = ns_len;
			return true;
		}
		if (check_axis(1, 0, ew_len)) {
			out_ns = false;
			out_tracks = ew_len;
			return true;
		}
		return false;
	}

	bool Has_Wall_Overlay(CellClass const & cell)
	{
		if (cell.Land_Type() == LAND_WALL) return true;
		if (cell.Overlay != OVERLAY_NONE && cell.Overlay < OverlayTypes.Count()
			&& OverlayTypes[cell.Overlay] != nullptr && OverlayTypes[cell.Overlay]->IsWall) {
			return true;
		}
		return false;
	}

	bool Is_Drivable_Road_For_Island(Cell const & where)
	{
		if (!Cell_In_Play(where)) return false;
		CellClass const & cell = Map[where];
		if (cell.Cell_Building() != nullptr || cell.Flag.Occupy.Building) return false;
		if (Has_Wall_Overlay(cell)) return false;
		if (cell.Cell_Solid_Terrain() != nullptr) return false;
		if (cell.Passability == PASSABLE_NO || cell.Passability == PASSABLE_BLOCKED) return false;
		// Reject steep artillery craters / broken ramps (G-03).
		if (cell.Ramp > RAMP_SOUTH) return false;
		if (Is_Traversable_Road_Bridge(cell)) return true;

		bool x_ns = false;
		int x_tracks = 0;
		bool const rail_xng = Is_Multi_Track_Crossing(where, x_ns, x_tracks);
		if (!rail_xng && !Is_Road_Tile(cell)) return false;
		if (cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_ROCK || cell.Land_Type() == LAND_ICE
			|| cell.Is_Tile_Water() || cell.Is_Tile_Cliff() || cell.Is_Tile_Swamp()) {
			return false;
		}
		if (!rail_xng && (cell.Land_Type() == LAND_RAILROAD || cell.Is_Overlay_Rail_Bridge())) {
			return false;
		}
		if (!rail_xng && cell.Overlay != OVERLAY_NONE) {
			if (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS
				|| cell.Overlay == OVERLAY_VEINHOLE
				|| cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
				return false;
			}
		}
		return true;
	}

	bool Is_Walkable_Urban_For_Island(Cell const & where)
	{
		if (!Cell_In_Play(where)) return false;
		CellClass const & cell = Map[where];
		if (cell.Cell_Building() != nullptr || cell.Flag.Occupy.Building) return false;
		if (Has_Wall_Overlay(cell)) return false;
		if (cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_ROCK || cell.Land_Type() == LAND_ICE
			|| cell.Is_Tile_Water() || cell.Is_Tile_Cliff() || cell.Is_Tile_Swamp()) {
			return false;
		}
		if (cell.Tiberium_Type_Here() != TIBERIUM_NONE
			|| cell.Overlay == OVERLAY_VEINS || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
			return false;
		}
		// Kosenkyo pedestrian overpasses (JPRP10 spans over ground rail + JPRP11 stair towers)
		// connect Walk_Island across ground JR tracks cleanly (matches SimCrowd & GpuCrowds).
		int const lx = where.X - _State.OriginX;
		int const ly = where.Y - _State.OriginY;
		if (lx >= 0 && ly >= 0 && lx < _State.MapW && ly < _State.MapH
			&& !_Scratch.KosenkyoMask.empty()
			&& _Scratch.KosenkyoMask[static_cast<size_t>(ly) * static_cast<size_t>(_State.MapW) + static_cast<size_t>(lx)] != 0u) {
			return true;
		}
		if (cell.Cell_Solid_Terrain() != nullptr) return false;
		if (cell.Passability == PASSABLE_NO || cell.Passability == PASSABLE_BLOCKED) return false;
		bool x_ns = false;
		int x_tracks = 0;
		bool const rail_xng = Is_Multi_Track_Crossing(where, x_ns, x_tracks);
		if (!rail_xng && (cell.Land_Type() == LAND_RAILROAD || cell.Is_Overlay_Rail_Bridge()
			|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12))) {
			return false;
		}
		bool const is_pave = cell.Is_Tile_Pavement() || cell.Is_Tile_Misc_Pavement() || cell.Is_Tile_Footpath();
		bool const is_road = !cell.Is_Tile_Dirt_Road() && (cell.Land_Type() == LAND_ROAD
			|| cell.Is_Tile_Paved_Road() || cell.Is_Tile_Paved_Road_End()
			|| cell.Is_Tile_Paved_Road_Slope() || cell.Is_Tile_Narrow_Road()
			|| cell.Is_Tile_Road_Median());
		return is_pave || is_road || rail_xng || Is_Traversable_Road_Bridge(cell);
	}

	bool Map_Has_Any_Rails(void)
	{
		if (Scen == nullptr) return false;
		Rect const & area = Map.MapRect;
		int const x0 = std::max(0, area.X);
		int const y0 = std::max(0, area.Y);
		int const x1 = std::min(MAP_CELL_W, area.X + area.Width);
		int const y1 = std::min(MAP_CELL_H, area.Y + area.Height);
		for (int cy = y0; cy < y1; ++cy) {
			for (int cx = x0; cx < x1; ++cx) {
				Cell const c(cx, cy);
				if (!Map.Is_Valid(c)) continue;
				CellClass const & cell = Map[c];
				if (cell.Land_Type() == LAND_RAILROAD || cell.Is_Overlay_Rail_Bridge()
					|| Overlay_Is_Elevated_Rail(cell.Overlay)
					|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
					return true;
				}
			}
		}
		return false;
	}

	Capability Determine_Capability(ScenarioOverrides const & ovr)
	{
		if (Scen == nullptr || Debug_Map) {
			return Capability::Disabled;
		}
		if (!Rulesets::Is_Definitive() || Session.IsWDT) {
			return Capability::Disabled;
		}
		if (ovr.Enabled == EnabledOverride::No) {
			return Capability::Disabled;
		}
		bool const is_tokyo = Is_Tokyo_Map();
		int const crowd_mode = (ovr.CrowdModeOverride > static_cast<int>(CrowdMath::MODE_AUTO))
			? ovr.CrowdModeOverride
			: IonStormClass::Sim_Crowds_Mode();

		if (Session.Type == GAME_NORMAL) {
			// Campaign maps stay bit-identical unless explicitly opted in via INI.
			if (ovr.Enabled == EnabledOverride::Yes) {
				return Capability::FullUrban;
			}
			if (is_tokyo && (crowd_mode == static_cast<int>(CrowdMath::MODE_RICH)
				|| crowd_mode == static_cast<int>(CrowdMath::MODE_SPARSE))) {
				return Capability::FullUrban;
			}
			if (ovr.RailEnabled == EnabledOverride::Yes && Map_Has_Any_Rails()) {
				return Capability::RailAndSignals;
			}
			return Capability::Disabled;
		}

		// Definitive Skirmish / Multiplayer.
		if (ovr.Enabled == EnabledOverride::Yes) {
			return Capability::FullUrban;
		}
		if (is_tokyo && Session.Options.UrbanCivilians && crowd_mode != static_cast<int>(CrowdMath::MODE_NONE)) {
			return Capability::FullUrban;
		}
		if ((Session.Options.AmbientTrains || ovr.RailEnabled == EnabledOverride::Yes) && Map_Has_Any_Rails()) {
			return Capability::RailAndSignals;
		}
		return Capability::Disabled;
	}

	void Resize_Grids(void)
	{
		if (Scen == nullptr) return;
		Rect const & area = Map.MapRect;
		_State.OriginX = std::max(0, area.X);
		_State.OriginY = std::max(0, area.Y);
		_State.MapW = std::max(0, std::min(MAP_CELL_W, area.X + area.Width) - _State.OriginX);
		_State.MapH = std::max(0, std::min(MAP_CELL_H, area.Y + area.Height) - _State.OriginY);
		_State.SectorW = (_State.MapW + SECTOR_CELLS - 1) / SECTOR_CELLS;
		_State.SectorH = (_State.MapH + SECTOR_CELLS - 1) / SECTOR_CELLS;
		_State.DistrictW = (_State.MapW + DISTRICT_CELLS - 1) / DISTRICT_CELLS;
		_State.DistrictH = (_State.MapH + DISTRICT_CELLS - 1) / DISTRICT_CELLS;

		size_t const cell_n = static_cast<size_t>(_State.MapW) * static_cast<size_t>(_State.MapH);
		size_t const sec_n = static_cast<size_t>(_State.SectorW) * static_cast<size_t>(_State.SectorH);
		size_t const dist_n = static_cast<size_t>(_State.DistrictW) * static_cast<size_t>(_State.DistrictH);

		_State.Sectors.assign(sec_n, SectorCell{});
		_State.Districts.assign(dist_n, DistrictAlert{});
		_State.RoadIslands.assign(cell_n, 0u);
		_State.WalkIslands.assign(cell_n, 0u);
		_State.Geofence.Resize(_State.OriginX, _State.OriginY, _State.MapW, _State.MapH);
		_State.Geofence.Set_Sync_Mode(_State.Overrides.FenceSyncMode);

		_Scratch.IslandBfsQueue.resize(cell_n);
		_Scratch.SectorGeoBits.assign(sec_n, 0u);
		_Scratch.KosenkyoMask.assign(cell_n, 0u);
	}

	int Sector_Index_Of(int cx, int cy)
	{
		if (_State.SectorW <= 0 || _State.SectorH <= 0) return -1;
		int const sx = (cx - _State.OriginX) / SECTOR_CELLS;
		int const sy = (cy - _State.OriginY) / SECTOR_CELLS;
		if (sx < 0 || sy < 0 || sx >= _State.SectorW || sy >= _State.SectorH) return -1;
		return sy * _State.SectorW + sx;
	}

	int District_Index_Of(int cx, int cy)
	{
		if (_State.DistrictW <= 0 || _State.DistrictH <= 0) return -1;
		int const dx = (cx - _State.OriginX) / DISTRICT_CELLS;
		int const dy = (cy - _State.OriginY) / DISTRICT_CELLS;
		if (dx < 0 || dy < 0 || dx >= _State.DistrictW || dy >= _State.DistrictH) return -1;
		return dy * _State.DistrictW + dx;
	}

	void Gather_House_Base_Candidates(int house_idx, int & out_count)
	{
		out_count = 0;
		if (house_idx < 0 || house_idx >= UrbanDirectorMath::MAX_HOUSES || house_idx >= Houses.Count()) {
			return;
		}
		HouseClass const * h = Houses[house_idx];
		if (h == nullptr || h->Class == nullptr || h->Class->IsMultiplayPassive) {
			return;
		}
		for (int i = 0; i < Buildings.Count() && out_count < static_cast<int>(_Scratch.HouseCands.size()); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0
				|| b->Class == nullptr || b->House != h) {
				continue;
			}
			// Rule S1: Absolute Stealth Blindness — cloaked/stealthed enemy buildings never stamp GF_BASE_CORE!
			if (Is_Stealthed_Techno(b)) {
				continue;
			}
			BuildingTypeClass const * bt = b->Class;
			BuildingQualTraits traits{};
			traits.IsNeutralOrPassive = h->Class->IsMultiplayPassive;
			traits.IsWall = bt->IsWall;
			traits.IsLaserFence = bt->IsLaserFence || bt->IsLaserFencePost;
			traits.IsFirestormWall = bt->IsFirestormWall;
			traits.IsSilo = bt->IsSiloDamage;
			traits.IsPavingPlugOrRubble = b->IsRubble || bt->IsInvisibleInGame || !bt->PowersUpBuilding.empty() || bt->ToTile != nullptr;
			traits.IsConsideredVehicle = b->Considered_Vehicle();
			traits.IsConstructionYard = bt->IsConstructionYard;
			traits.IsWeaponsFactory = bt->IsWeaponsFactory;
			traits.IsAirstrip = bt->IsAirstrip;
			traits.IsTemple = bt->IsTemple;
			traits.IsNukeSilo = bt->IsNukeSilo;
			traits.HasSuperWeapon = (bt->SuperWeapon != SUPER_NONE || bt->SuperWeapon2 != SUPER_NONE || bt->SuperWeapon3 != SUPER_NONE);
			traits.IsRadar = bt->IsRadar;
			traits.IsRefinery = bt->IsRefinery;
			traits.IsWeeder = bt->IsWeeder;
			traits.IsFactory = (bt->ToBuild != RTTI_NONE);
			traits.IsHelipad = bt->IsHelipad;
			traits.IsCanUnitRepair = bt->IsCanUnitRepair;
			traits.IsCloakGenerator = bt->IsCloakGenerator;
			traits.PowerOutput = bt->Power;
			traits.IsArmedDefense = bt->IsBaseDefense && (b->Is_Weapon_Equipped() || b->Is_Garrison_Firing());
			traits.IsSAM = bt->IsSAM;
			traits.IsEMPulseCannon = bt->IsEMPulseCannon;

			uint8_t w = 0u, r = 0u, flags = BMF_NONE;
			Classify_Building_Weight(traits, w, r, flags);
			if (w == 0u) continue;

			Cell const origin = b->Get_Cell();
			int min_x = origin.X, min_y = origin.Y;
			int max_x = origin.X, max_y = origin.Y;
			Cell const * occ = bt->Occupy_List(false);
			if (occ != nullptr) {
				for (Cell const * p = occ; *p != REFRESH_EOL; ++p) {
					int const cx = origin.X + p->X;
					int const cy = origin.Y + p->Y;
					min_x = std::min(min_x, cx);
					min_y = std::min(min_y, cy);
					max_x = std::max(max_x, cx);
					max_y = std::max(max_y, cy);
				}
			}
			BaseMemberFootprint & m = _Scratch.HouseCands[out_count++];
			m.MinX = static_cast<int16_t>(min_x);
			m.MinY = static_cast<int16_t>(min_y);
			m.MaxX = static_cast<int16_t>(max_x);
			m.MaxY = static_cast<int16_t>(max_y);
			m.HouseIndex = static_cast<int8_t>(house_idx);
			m.Weight = w;
			m.CoreRadius = r;
			m.Flags = flags;
		}
	}

	void Rebuild_Islands(void)
	{
		_State.IslandsDirty = 0u;
		if (_State.MapW <= 0 || _State.MapH <= 0) return;

		size_t const total = static_cast<size_t>(_State.MapW) * static_cast<size_t>(_State.MapH);
		std::fill(_State.RoadIslands.begin(), _State.RoadIslands.end(), static_cast<uint16_t>(0u));
		std::fill(_State.WalkIslands.begin(), _State.WalkIslands.end(), static_cast<uint16_t>(0u));

		if (_State.Cap != Capability::FullUrban) {
			return;
		}

		// Mark JPRP10/10B (overpass spans) & JPRP11/11B (stair towers) for Walk_Island connectivity.
		if (_Scratch.KosenkyoMask.size() != total) {
			_Scratch.KosenkyoMask.assign(total, 0u);
		} else {
			std::fill(_Scratch.KosenkyoMask.begin(), _Scratch.KosenkyoMask.end(), static_cast<uint8_t>(0u));
		}
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * t = Terrains[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr) continue;
			char const * tname = t->Class->IniName;
			if (!CrowdMath::Starts_With_NoCase(tname, "JPRP10")
				&& !CrowdMath::Starts_With_NoCase(tname, "JPRP11")) {
				continue;
			}
			Cell const tc = t->Get_Cell();
			int const lx = tc.X - _State.OriginX;
			int const ly = tc.Y - _State.OriginY;
			if (lx >= 0 && ly >= 0 && lx < _State.MapW && ly < _State.MapH) {
				_Scratch.KosenkyoMask[static_cast<size_t>(ly) * static_cast<size_t>(_State.MapW) + static_cast<size_t>(lx)] = 1u;
			}
		}

		constexpr int DX4[4] = { 0, 1, 0, -1 };
		constexpr int DY4[4] = { -1, 0, 1, 0 };

		auto flood_fill = [&](std::vector<uint16_t> & out_grid, auto && passable_fn) {
			uint16_t next_id = 1u;
			int const q_cap = static_cast<int>(_Scratch.IslandBfsQueue.size());
			for (int ly = 0; ly < _State.MapH; ++ly) {
				for (int lx = 0; lx < _State.MapW; ++lx) {
					size_t const idx = static_cast<size_t>(ly) * static_cast<size_t>(_State.MapW) + static_cast<size_t>(lx);
					if (out_grid[idx] != 0u) continue;
					Cell const c(_State.OriginX + lx, _State.OriginY + ly);
					if (!passable_fn(c)) continue;

					uint16_t const id = next_id;
					if (next_id < 65535u) ++next_id;

					int head = 0, tail = 0;
					out_grid[idx] = id;
					if (tail < q_cap) _Scratch.IslandBfsQueue[tail++] = static_cast<int32_t>(idx);
					while (head < tail) {
						int32_t const cur = _Scratch.IslandBfsQueue[head++];
						int const cx = cur % _State.MapW;
						int const cy = cur / _State.MapW;
						for (int d = 0; d < 4; ++d) {
							int const nx = cx + DX4[d];
							int const ny = cy + DY4[d];
							if (nx < 0 || ny < 0 || nx >= _State.MapW || ny >= _State.MapH) continue;
							size_t const nidx = static_cast<size_t>(ny) * static_cast<size_t>(_State.MapW) + static_cast<size_t>(nx);
							if (out_grid[nidx] != 0u) continue;
							Cell const nc(_State.OriginX + nx, _State.OriginY + ny);
							if (!passable_fn(nc)) continue;
							out_grid[nidx] = id;
							if (tail < q_cap) _Scratch.IslandBfsQueue[tail++] = static_cast<int32_t>(nidx);
						}
					}
				}
			}
		};

		flood_fill(_State.RoadIslands, Is_Drivable_Road_For_Island);
		flood_fill(_State.WalkIslands, Is_Walkable_Urban_For_Island);
	}

	bool Has_Crossing_Guard_Prop_Near(int min_x, int min_y, int max_x, int max_y)
	{
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * t = Terrains[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr) continue;
			bool const is_gate = (t->Class->TrafficSignalMode == TrafficSignal::Mode::RAIL_GATE)
				|| TrafficSignal::Is_Rail_Crossing_Prop(t->Class->IniName)
				|| CrowdMath::Starts_With_NoCase(t->Class->IniName, "TKYXNG")
				|| CrowdMath::Starts_With_NoCase(t->Class->IniName, "JPSB6");
			if (!is_gate) continue;
			Cell const tc = t->Get_Cell();
			if (tc.X >= min_x - 3 && tc.X <= max_x + 3 && tc.Y >= min_y - 3 && tc.Y <= max_y + 3) {
				return true;
			}
		}
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) continue;
			char const * bname = b->Class->IniName;
			bool const is_gatehouse = CrowdMath::Starts_With_NoCase(bname, "TKGATE")
				|| CrowdMath::Starts_With_NoCase(bname, "JPGATE")
				|| TrafficSignal::Is_Rail_Crossing_Prop(bname);
			if (!is_gatehouse) continue;
			Cell const bc = b->Get_Cell();
			int const b_max_x = bc.X + std::max(1, b->Class->Width()) - 1;
			int const b_max_y = bc.Y + std::max(1, b->Class->Height()) - 1;
			if (b_max_x >= min_x - 3 && bc.X <= max_x + 3 && b_max_y >= min_y - 3 && bc.Y <= max_y + 3) {
				return true;
			}
		}
		return false;
	}

	void Sample_Weather_And_Diurnal(bool update_storm_trigger)
	{
		if (Scen == nullptr) return;
		int day_u = 0;
		bool clock_running = false;
		IonStormClass::Sim_Day_Phase(day_u, clock_running);
		_State.HourMinutes = static_cast<int16_t>(IonStormClass::Sim_Hour_Minutes());
		_State.CloudLevel = static_cast<int16_t>(IonStormClass::Sim_Cloud_Level());
		_State.RainLevel = static_cast<int16_t>(IonStormClass::Sim_Rain_Level());
		_State.DustLevel = static_cast<int16_t>(IonStormClass::Sim_Dust_Level());
		_State.MorningFogLevel = static_cast<int16_t>(IonStormClass::Sim_Morning_Fog_Level());
		_State.WeatherSysType = static_cast<int8_t>(IonStormClass::Sim_Weather_System_Type());
		_State.IonApproaching = IonStormClass::Sim_Ion_Approaching() ? 1u : 0u;
		_State.IonActive = IonStormClass::Is_Ion_Storm_Active() ? 1u : 0u;

		bool const is_snow = (Scen->Theater == THEATER_SNOW);
		_State.Diurnal = Classify_Diurnal_Regime(_State.HourMinutes);
		_State.Weather = Classify_Weather_Regime(
			_State.WeatherSysType, _State.RainLevel, _State.DustLevel,
			_State.CloudLevel, _State.MorningFogLevel,
			_State.IonApproaching != 0u, _State.IonActive != 0u, is_snow);

		if (update_storm_trigger) {
			bool const severe_now = Is_Severe_Weather(_State.Weather);
			if (_State.WasSevereWeather != 0u && !severe_now && _State.IonApproaching == 0u) {
				// Trigger Doctor Yellow (TKMAINT) post-storm rail inspection once storm clears.
				_State.PostStormInspectPending = 1u;
			}
			_State.WasSevereWeather = severe_now ? 1u : 0u;
		}
	}

	void Sync_Stealth_Base_Changes(void)
	{
		// Periodically reconcile mid-match cloaking/uncloaking (e.g. Stealth Generator power changes)
		// so cloaked Nod bases drop out of GF_BASE_CORE and uncloaked bases re-fence cleanly.
		uint32_t house_has_stealth = 0u;
		int const house_limit = std::min(Houses.Count(), UrbanDirectorMath::MAX_HOUSES);
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0
				|| b->Class == nullptr || b->House == nullptr || b->House->Class == nullptr
				|| b->House->Class->IsMultiplayPassive) {
				continue;
			}
			int const hi = static_cast<int>(b->House->HeapID);
			if (hi < 0 || hi >= house_limit) continue;
			if (Is_Stealthed_Techno(b) || b->Class->IsCloakGenerator || b->IsCloakable) {
				house_has_stealth |= (1u << static_cast<unsigned>(hi));
			}
		}
		if (house_has_stealth == 0u) {
			return;
		}
		for (int h = 0; h < house_limit; ++h) {
			if ((house_has_stealth & (1u << static_cast<unsigned>(h))) == 0u) continue;
			if (_State.Geofence.House_Debounce_Ticks(h) > 0u) continue;
			HouseClass const * house = Houses[h];
			if (house == nullptr) continue;

			bool mismatch = false;
			uint16_t const ccnt = _State.Geofence.Base_Cluster_Count();
			// 1. Check if any currently cloaked/stealthed building still overlaps an active cluster member.
			for (int i = 0; i < Buildings.Count() && !mismatch; ++i) {
				BuildingClass const * b = Buildings[i];
				if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0
					|| b->Class == nullptr || b->House != house) {
					continue;
				}
				if (!Is_Stealthed_Techno(b)) continue;
				Cell const bc = b->Get_Cell();
				for (uint16_t ci = 0u; ci < ccnt && !mismatch; ++ci) {
					BaseCluster const & c = _State.Geofence.Get_Base_Cluster(ci);
					if (c.HouseIndex != h || (c.Flags & BCF_ACTIVE) == 0u) continue;
					for (uint16_t mi = 0u; mi < c.MemberCount; ++mi) {
						BaseMemberFootprint const & m = _State.Geofence.Get_Base_Member(c.MemberStart + mi);
						if (bc.X >= m.MinX && bc.X <= m.MaxX && bc.Y >= m.MinY && bc.Y <= m.MaxY) {
							mismatch = true;
							break;
						}
					}
				}
			}
			// 2. Check if newly uncloaked qualifying buildings can form an active cluster not yet present.
			if (!mismatch) {
				int cand_count = 0;
				Gather_House_Base_Candidates(h, cand_count);
				for (int i = 0; i < cand_count && !mismatch; ++i) {
					BaseMemberFootprint const & m = _Scratch.HouseCands[i];
					bool in_active = false;
					for (uint16_t ci = 0u; ci < ccnt && !in_active; ++ci) {
						BaseCluster const & c = _State.Geofence.Get_Base_Cluster(ci);
						if (c.HouseIndex != h || (c.Flags & BCF_ACTIVE) == 0u) continue;
						if (m.MinX <= c.MaxX && m.MaxX >= c.MinX && m.MinY <= c.MaxY && m.MaxY >= c.MinY) {
							in_active = true;
						}
					}
					if (in_active) continue;
					if (m.Weight >= BASE_QUALIFY_WEIGHT) {
						mismatch = true;
					} else if (m.Weight >= 5u) {
						for (int j = 0; j < cand_count; ++j) {
							if (j == i) continue;
							BaseMemberFootprint const & o = _Scratch.HouseCands[j];
							if (Box_Chebyshev_Dist(m.MinX, m.MinY, m.MaxX, m.MaxY,
								o.MinX, o.MinY, o.MaxX, o.MaxY) <= BASE_CLUSTER_LINK_DIST) {
								mismatch = true;
								break;
							}
						}
					}
				}
			}
			if (mismatch) {
				_State.Geofence.Mark_House_Dirty(h, true);
			}
		}
	}

	void Build_Static_World(bool rebuild_bases, bool rebuild_derived = true)
	{
		_State.StaticDirty = 0u;
		if (_State.MapW <= 0 || _State.MapH <= 0) return;

		_State.CrossingCount = 0u;
		_State.TransitHubCount = 0u;
		_State.Crossings = {};
		_State.TransitHubs = {};

		// 1. Populate 1x1 StaticCellBits & discover GradeCrossingDef[64].
		for (int ly = 0; ly < _State.MapH; ++ly) {
			int const cy = _State.OriginY + ly;
			for (int lx = 0; lx < _State.MapW; ++lx) {
				int const cx = _State.OriginX + lx;
				Cell const where(cx, cy);
				if (!Map.Is_Valid(where)) {
					_State.Geofence.Set_Static_Cell(cx, cy, SGF_NONE);
					continue;
				}
				CellClass const & cell = Map[where];
				uint8_t sbits = SGF_NONE;

				bool const is_ground_rail = Is_Ground_Rail_Cell(cell);
				if (is_ground_rail) {
					sbits |= SGF_RAIL_ROW;
				}

				// Viaduct ramp exclusion for low steps 0..3 only (elevated +2/+4 decks span freely overhead).
				if (ElevRail::Is_Elevated_Ramp(cell.Overlay) && ElevRail::Ramp_Step(cell.OverlayData) <= 3) {
					sbits |= SGF_VIADUCT_RAMP_EXCL;
				}

				if (cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_ROCK
					|| cell.Is_Tile_Water() || cell.Is_Tile_Cliff() || cell.Is_Tile_Swamp()
					|| cell.Ramp > RAMP_SOUTH) {
					sbits |= SGF_WATERFRONT_CLIFF;
				}

				if (Is_Arterial_Road_Tile(cell)) {
					sbits |= SGF_ARTERIAL_ROAD;
				}

				// Urban keep-in: streets, sidewalks, plazas, excluding runways/farms/quarantine pads/wilderness.
				int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
				bool const excluded_further = HalfCliff::Is_Quarantine_Pad(further)
					|| HalfCliff::Is_Airport_Ground(further)
					|| further == HalfCliff::FURTHER_FARM_TRACKS
					|| further == HalfCliff::FURTHER_QUAYS
					|| further == HalfCliff::FURTHER_WHARVES;
				bool const is_pave = cell.Is_Tile_Pavement() || cell.Is_Tile_Misc_Pavement() || cell.Is_Tile_Footpath();
				if (!excluded_further && (sbits & SGF_WATERFRONT_CLIFF) == 0u && (Is_Road_Tile(cell) || is_pave)) {
					sbits |= SGF_URBAN_KEEP_IN;
				}

				// Multi-track crossing discovery & grouping.
				bool x_ns = false;
				int x_tracks = 0;
				if (is_ground_rail && Is_Multi_Track_Crossing(where, x_ns, x_tracks)) {
					sbits |= SGF_RAIL_XING_PORTAL;
					bool merged = false;
					for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
						GradeCrossingDef & def = _State.Crossings[ci];
						bool const same_axis = (((def.Flags & XFLAG_AXIS_NS) != 0u) == x_ns);
						if (!same_axis) continue;
						if (cx >= def.SpanMinX - 1 && cx <= def.SpanMaxX + 1
							&& cy >= def.SpanMinY - 1 && cy <= def.SpanMaxY + 1) {
							def.SpanMinX = std::min<int16_t>(def.SpanMinX, static_cast<int16_t>(cx));
							def.SpanMinY = std::min<int16_t>(def.SpanMinY, static_cast<int16_t>(cy));
							def.SpanMaxX = std::max<int16_t>(def.SpanMaxX, static_cast<int16_t>(cx));
							def.SpanMaxY = std::max<int16_t>(def.SpanMaxY, static_cast<int16_t>(cy));
							def.CellX = static_cast<int16_t>((def.SpanMinX + def.SpanMaxX) / 2);
							def.CellY = static_cast<int16_t>((def.SpanMinY + def.SpanMaxY) / 2);
							def.TrackCount = static_cast<uint8_t>(std::max<int>(def.TrackCount, x_tracks));
							if (def.TrackCount > 1u) def.Flags |= XFLAG_MULTI_TRACK;
							merged = true;
							break;
						}
					}
					if (!merged && _State.CrossingCount < MAX_GRADE_CROSSINGS) {
						GradeCrossingDef & def = _State.Crossings[_State.CrossingCount++];
						def.CellX = static_cast<int16_t>(cx);
						def.CellY = static_cast<int16_t>(cy);
						def.SpanMinX = static_cast<int16_t>(cx);
						def.SpanMinY = static_cast<int16_t>(cy);
						def.SpanMaxX = static_cast<int16_t>(cx);
						def.SpanMaxY = static_cast<int16_t>(cy);
						def.TrackCount = static_cast<uint8_t>(std::clamp(x_tracks, 1, 3));
						def.Flags = static_cast<uint8_t>((x_ns ? XFLAG_AXIS_NS : 0u) | (x_tracks > 1 ? XFLAG_MULTI_TRACK : 0u));
					}
				}

				_State.Geofence.Set_Static_Cell(cx, cy, sbits);
			}
		}

		// Precompute HasGuardProp on every crossing once (breaks ambience -> shaderfx coupling).
		for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
			GradeCrossingDef & def = _State.Crossings[ci];
			if (Has_Crossing_Guard_Prop_Near(def.SpanMinX, def.SpanMinY, def.SpanMaxX, def.SpanMaxY)) {
				def.Flags |= XFLAG_HAS_GUARD_PROP;
				if (rebuild_derived) {
					_State.CrossingStates[ci].Flags |= XFLAG_HAS_GUARD_PROP;
				}
			}
		}

		// Solid monorail pillars exclude pedestrians (excluding TKPG* portal gantries spanning over streets/tracks).
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * t = Terrains[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr) continue;
			if (!t->Class->IsRailPillar) continue;
			if (CrowdMath::Starts_With_NoCase(t->Class->IniName, "TKPG")) continue;
			Cell const tc = t->Get_Cell();
			_State.Geofence.Or_Static_Cell(tc.X, tc.Y, SGF_VIADUCT_RAMP_EXCL);
		}

		// Stamp initial Tiberium contamination radius (3 cells).
		constexpr int TIB_R = Quarantine::CROWD_EXCLUSION_REACH;
		for (int ly = 0; ly < _State.MapH; ++ly) {
			int const cy = _State.OriginY + ly;
			for (int lx = 0; lx < _State.MapW; ++lx) {
				int const cx = _State.OriginX + lx;
				Cell const c(cx, cy);
				if (!Map.Is_Valid(c)) continue;
				CellClass const & cell = Map[c];
				bool const has_tib = (cell.Tiberium_Type_Here() != TIBERIUM_NONE)
					|| cell.Overlay == OVERLAY_VEINS || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY;
				if (!has_tib) continue;
				for (int dy = -TIB_R; dy <= TIB_R; ++dy) {
					for (int dx = -TIB_R; dx <= TIB_R; ++dx) {
						_State.Geofence.Or_Static_Cell(cx + dx, cy + dy, SGF_TIB_CONTAM);
					}
				}
			}
		}

		// 2. Discover TransitHubDef[32] & seed tile WardIDs from Tokyo urban architecture.
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
				continue;
			}
			char const * name = b->Class->IniName;
			Cell const bc = b->Get_Cell();

			// Tag 2x2 GeoTiles around civic buildings with authentic district WardID (0..15).
			uint8_t const ward = static_cast<uint8_t>(CrowdMath::Classify_Building_Zone(name, b->Class->IsHospital) & 0x0Fu);
			if (ward != static_cast<uint8_t>(CrowdMath::UZONE_GENERAL)) {
				int const tx0 = std::clamp((bc.X - 4 - _State.OriginX) / 2, 0, std::max(0, _State.Geofence.Tile_W() - 1));
				int const ty0 = std::clamp((bc.Y - 4 - _State.OriginY) / 2, 0, std::max(0, _State.Geofence.Tile_H() - 1));
				int const tx1 = std::clamp((bc.X + b->Class->Width() + 4 - _State.OriginX) / 2, 0, std::max(0, _State.Geofence.Tile_W() - 1));
				int const ty1 = std::clamp((bc.Y + b->Class->Height() + 4 - _State.OriginY) / 2, 0, std::max(0, _State.Geofence.Tile_H() - 1));
				for (int ty = ty0; ty <= ty1; ++ty) {
					for (int tx = tx0; tx <= tx1; ++tx) {
						_State.Geofence.Set_Tile_Ward(tx, ty, ward);
					}
				}
			}

			if (_State.TransitHubCount >= MAX_TRANSIT_HUBS) continue;
			uint8_t hub_flags = THUB_NONE;
			if (CrowdMath::Starts_With_NoCase(name, "TKSUBW")) {
				hub_flags = THUB_SUBWAY | THUB_INTACT;
			} else if (CrowdMath::Starts_With_NoCase(name, "TKTERM")) {
				hub_flags = THUB_TERMINAL | THUB_RAIL_STATION | THUB_ELEVATED | THUB_INTACT;
			} else if (CrowdMath::Starts_With_NoCase(name, "TKSTNH") || CrowdMath::Starts_With_NoCase(name, "TKSTN")) {
				hub_flags = THUB_RAIL_STATION | THUB_ELEVATED | THUB_INTACT;
			} else if (CrowdMath::Starts_With_NoCase(name, "JPSTNG") || CrowdMath::Starts_With_NoCase(name, "TKCONC")) {
				hub_flags = THUB_RAIL_STATION | THUB_INTACT;
			}
			if (hub_flags != THUB_NONE) {
				TransitHubDef & hub = _State.TransitHubs[_State.TransitHubCount++];
				hub.BuildingID = b->Fetch_ID();
				hub.CellX = static_cast<int16_t>(bc.X);
				hub.CellY = static_cast<int16_t>(bc.Y);
				Compute_Oriented_Door_Cell(bc.X, bc.Y, b->Class->Width(), b->Class->Height(), name, hub.DoorCellX, hub.DoorCellY);
				hub.Demand = 100u;
				hub.HubType = hub_flags;
				hub.WardID = ward;
			}
		}

		// Resolve waypoint coordinates for any authored Waypoint geofences.
		if (Scen != nullptr) {
			for (uint8_t i = 0u; i < _State.Geofence.Authored_Fence_Count(); ++i) {
				AuthoredFence & af = _State.Geofence.Mutable_Authored_Fence(i);
				if (af.Active && af.Shape == ASHAPE_WAYPOINT && af.WaypointID >= 0) {
					WAYPOINT const wp = static_cast<WAYPOINT>(af.WaypointID);
					if (Scen->Is_Valid_Waypoint(wp)) {
						Cell const wc = Scen->Get_Waypoint_Cell(wp);
						af.X0 = static_cast<int16_t>(wc.X);
						af.Y0 = static_cast<int16_t>(wc.Y);
					}
				}
			}
		}

		_State.Geofence.Recount_Urban_Tiles();

		if (rebuild_bases) {
			int const house_limit = std::min(Houses.Count(), UrbanDirectorMath::MAX_HOUSES);
			for (int h = 0; h < house_limit; ++h) {
				int cand_count = 0;
				Gather_House_Base_Candidates(h, cand_count);
				_State.Geofence.Rebuild_House_Bases(h, _Scratch.HouseCands.data(), cand_count, false);
			}
		}

		if (rebuild_derived) {
			_State.Geofence.Rebuild_Derived_Grids();
			Rebuild_Islands();
		}
	}

	void Step_Sliced_Object_Sweep(void)
	{
		if (_State.SectorW <= 0 || _State.SectorH <= 0) return;

		// Clear ArmedUnitCount for sectors covered on the start of a new 15-tick sweep cycle.
		if ((_State.TickCount % static_cast<uint32_t>(SLICE_PERIOD_TICKS)) == 0u) {
			for (SectorCell & sc : _State.Sectors) {
				sc.ArmedUnitCount = 0u;
			}
		}

		int const anim_cnt = Anims.Count();
		int const unit_cnt = Units.Count();
		int const inf_cnt = Infantry.Count();
		int const total = anim_cnt + unit_cnt + inf_cnt;
		if (total <= 0) return;

		int const batch = std::min(SLICE_MAX_OBJS_PER_TICK, std::max(1, (total + SLICE_PERIOD_TICKS - 1) / SLICE_PERIOD_TICKS));
		int cursor = static_cast<int>(_State.SliceCursor) % total;

		for (int step = 0; step < batch; ++step) {
			int const idx = (cursor + step) % total;
			if (idx < anim_cnt) {
				AnimClass const * anim = Anims[idx];
				if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) continue;
				if (!(anim->Class->Damage > 0)) continue;
				Cell const ac = anim->PositionCoord.As_Cell();
				Add_Sector_Heat(_State.Sectors.data(), _State.SectorW, _State.SectorH,
					_State.OriginX, _State.OriginY, ac.X, ac.Y, 6, 0, 110);
			} else if (idx < anim_cnt + unit_cnt) {
				UnitClass const * u = Units[idx - anim_cnt];
				if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr) continue;
				// Rule S1: Absolute Stealth Blindness — strictly skip cloaked/stealthed units!
				if (Is_Stealthed_Techno(u)) continue;
				if (u->House == nullptr || u->House->Class == nullptr || u->House->Class->IsMultiplayPassive) continue;
				if (!u->Is_Weapon_Equipped()) continue;
				Cell const uc = u->Get_Cell();
				int const sidx = Sector_Index_Of(uc.X, uc.Y);
				if (sidx >= 0) {
					SectorCell & sc = _State.Sectors[static_cast<size_t>(sidx)];
					if (sc.ArmedUnitCount < 255u) ++sc.ArmedUnitCount;
					sc.Flags |= SFLAG_MILITARY_PRESENCE;
				}
			} else {
				InfantryClass const * inf = Infantry[idx - anim_cnt - unit_cnt];
				if (inf == nullptr || !inf->IsActive || inf->IsInLimbo || inf->Strength <= 0 || inf->Class == nullptr) continue;
				// Rule S1: Absolute Stealth Blindness — strictly skip cloaked/stealthed infantry!
				if (Is_Stealthed_Techno(inf)) continue;
				if (inf->House == nullptr || inf->House->Class == nullptr || inf->House->Class->IsMultiplayPassive) continue;
				if (!inf->Is_Weapon_Equipped()) continue;
				Cell const ic = inf->Get_Cell();
				int const sidx = Sector_Index_Of(ic.X, ic.Y);
				if (sidx >= 0) {
					SectorCell & sc = _State.Sectors[static_cast<size_t>(sidx)];
					if (sc.ArmedUnitCount < 255u) ++sc.ArmedUnitCount;
					sc.Flags |= SFLAG_MILITARY_PRESENCE;
				}
			}
		}

		_State.SliceCursor = static_cast<uint16_t>((cursor + batch) % total);
	}

	void Step_Sliced_Tiberium_Sector_Sweep(void)
	{
		int const sec_count = _State.SectorW * _State.SectorH;
		if (sec_count <= 0) return;

		int const batch = std::max(1, (sec_count + TIB_SWEEP_PERIOD_TICKS - 1) / TIB_SWEEP_PERIOD_TICKS);
		int cursor = static_cast<int>(_State.TibSliceCursor) % sec_count;
		for (int step = 0; step < batch; ++step) {
			int const sidx = (cursor + step) % sec_count;
			int const sx = sidx % _State.SectorW;
			int const sy = sidx / _State.SectorW;
			int const cx0 = _State.OriginX + sx * SECTOR_CELLS;
			int const cy0 = _State.OriginY + sy * SECTOR_CELLS;
			int const cx1 = std::min(_State.OriginX + _State.MapW - 1, cx0 + SECTOR_CELLS - 1);
			int const cy1 = std::min(_State.OriginY + _State.MapH - 1, cy0 + SECTOR_CELLS - 1);
			int tib_cells = 0;
			for (int cy = cy0; cy <= cy1; ++cy) {
				for (int cx = cx0; cx <= cx1; ++cx) {
					if ((_State.Geofence.Static_Cell_At(cx, cy) & SGF_TIB_CONTAM) != 0u) {
						++tib_cells;
					}
				}
			}
			SectorCell & sc = _State.Sectors[static_cast<size_t>(sidx)];
			sc.TibContam = static_cast<uint16_t>(std::min(MAX_HEAT, (tib_cells * MAX_HEAT) / 32));
			if (sc.TibContam >= 64u) sc.Flags |= SFLAG_TIB_CONTAM;
			else sc.Flags &= static_cast<uint16_t>(~SFLAG_TIB_CONTAM);
		}
		_State.TibSliceCursor = static_cast<uint16_t>((cursor + batch) % sec_count);
	}

	void Update_District_Alerts(void)
	{
		if (_State.DistrictW <= 0 || _State.DistrictH <= 0 || _State.SectorW <= 0 || _State.SectorH <= 0) {
			return;
		}
		uint32_t const now = static_cast<uint32_t>(std::max<int>(Frame, 0));
		constexpr uint32_t INCIDENT_WINDOW = 600u; // 40 s local incident memory.

		for (int dy = 0; dy < _State.DistrictH; ++dy) {
			int const sy0 = dy * 2;
			int const sy1 = std::min(_State.SectorH - 1, sy0 + 1);
			int const d_min_y = _State.OriginY + dy * DISTRICT_CELLS;
			int const d_max_y = d_min_y + DISTRICT_CELLS - 1;
			for (int dx = 0; dx < _State.DistrictW; ++dx) {
				int const sx0 = dx * 2;
				int const sx1 = std::min(_State.SectorW - 1, sx0 + 1);
				int const d_min_x = _State.OriginX + dx * DISTRICT_CELLS;
				int const d_max_x = d_min_x + DISTRICT_CELLS - 1;

				uint16_t max_combat = 0u;
				uint16_t max_fire = 0u;
				uint16_t min_clear = static_cast<uint16_t>(MAX_ALL_CLEAR_TICKS);
				uint8_t cordons = 0u;
				for (int sy = sy0; sy <= sy1; ++sy) {
					for (int sx = sx0; sx <= sx1; ++sx) {
						SectorCell const & sc = _State.Sectors[static_cast<size_t>(sy * _State.SectorW + sx)];
						max_combat = std::max(max_combat, sc.CombatHeat);
						max_fire = std::max(max_fire, sc.FireHeat);
						min_clear = std::min(min_clear, sc.AllClearTicks);
						cordons = static_cast<uint8_t>(std::min<int>(255, cordons + sc.CordonCount));
					}
				}

				uint16_t local_incidents = 0u;
				for (uint8_t i = 0u; i < _State.IncidentCount; ++i) {
					UrbanIncident const & inc = _State.Incidents[i];
					if (now >= inc.Frame && (now - inc.Frame) <= INCIDENT_WINDOW) {
						int const icx = inc.X / LEPTONS_PER_CELL;
						int const icy = inc.Y / LEPTONS_PER_CELL;
						if (icx >= d_min_x && icx <= d_max_x && icy >= d_min_y && icy <= d_max_y) {
							++local_incidents;
						}
					}
				}

				DistrictAlert & da = _State.Districts[static_cast<size_t>(dy * _State.DistrictW + dx)];
				Update_District_Alert(da, max_combat, max_fire, min_clear, cordons, local_incidents);
			}
		}
	}

	void Scan_Preplaced_Train_Crossings(void)
	{
		if (_State.CrossingCount == 0u) return;

		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass const * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr) continue;
			if (!u->Class->IsTrain) continue;
			// Rule S1: Absolute Stealth Blindness — cloaked trains never trip crossing warnings!
			if (Is_Stealthed_Techno(u)) continue;
			if (RailTraffic::Is_Managed_Unit(u->Fetch_ID())) continue;

			Cell const uc = u->Get_Cell();
			if (!Map.Is_Valid(uc)) continue;
			// Skip elevated viaduct trains passing overhead above ground streets.
			if (u->IsOnBridge && ElevRail::Is_Elevated_Deck(Map[uc].Overlay)) continue;

			int const dir8 = static_cast<int>(u->PrimaryFacing.Current().As_Facing()) & 7;
			for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
				GradeCrossingDef const & def = _State.Crossings[ci];
				int const dist = Box_Chebyshev_Dist(uc.X, uc.Y, uc.X, uc.Y,
					def.SpanMinX, def.SpanMinY, def.SpanMaxX, def.SpanMaxY);
				if (dist <= RailTraffic::CROSSING_WARN_CELLS) {
					CrossingRuntime & rt = _State.CrossingStates[ci];
					rt.PendingFlags |= XFLAG_WARN_PREPLACED;
					uint8_t const d8 = static_cast<uint8_t>(std::min(dist, 255));
					if (d8 < rt.PendingMinDist) {
						rt.PendingMinDist = d8;
						rt.PendingDir8 = static_cast<uint8_t>(dir8);
					}
				}
			}
		}
	}

	bool Is_Cell_Locally_Visible(int cx, int cy)
	{
		if (TacticalMap == nullptr) return false;
		Cell const cell(cx, cy);
		if (!Map.In_Radar(cell)) return false;
		if (Debug_Map || Debug_Unshroud) return true;
		Coord const c = Map[cell].Cell_Coord();
		if (MainWindow) {
			if (!Map.In_Local_Radar(cell, true) || Map.Is_Shrouded_Apparent(c)) {
				return false;
			}
		}
		if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
			return false;
		}
		return true;
	}

	bool Is_Base_Locally_Known(int min_x, int min_y, int max_x, int max_y, int house_idx)
	{
		if (Debug_Map || Debug_Unshroud || PlayerPtr == nullptr) return true;
		if (house_idx >= 0 && house_idx < Houses.Count() && Houses[house_idx] != nullptr) {
			HouseClass const * h = Houses[house_idx];
			if (h == PlayerPtr || PlayerPtr->Is_Ally(h)) {
				return true;
			}
		}
		// Check if any active non-hidden building of this base is currently visible to the local player.
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr || b->House == nullptr) continue;
			if (b->House->HeapID != house_idx) continue;
			// Rule S1 & S5: cloaked/stealthed/hidden enemy buildings NEVER leak via LocalGeoView!
			if (Is_Stealthed_Techno(b) || b->Visual_Character(false, PlayerPtr) == VISUAL_HIDDEN) continue;
			Cell const bc = b->Get_Cell();
			Cell const * occ = b->Class->Occupy_List(false);
			if (occ != nullptr && *occ != REFRESH_EOL) {
				for (Cell const * p = occ; *p != REFRESH_EOL; ++p) {
					int const cx = bc.X + p->X;
					int const cy = bc.Y + p->Y;
					if (cx < min_x || cx > max_x || cy < min_y || cy > max_y) continue;
					if (Is_Cell_Locally_Visible(cx, cy)) {
						return true;
					}
				}
			} else if (bc.X >= min_x && bc.X <= max_x && bc.Y >= min_y && bc.Y <= max_y
				&& Is_Cell_Locally_Visible(bc.X, bc.Y)) {
				return true;
			}
		}
		// Under Fog of War, also respect previously seen enemy buildings held in FoggyObjects.
		if (Scen != nullptr && Scen->Special.IsFogOfWar) {
			for (int i = 0; i < FoggedObjectClass::FoggyObjects.Count(); ++i) {
				FoggedObjectClass const * f = FoggedObjectClass::FoggyObjects[i];
				if (f == nullptr || !f->CanDraw || f->RTTI != RTTI_BUILDING || f->House == nullptr) continue;
				if (f->House->HeapID != house_idx) continue;
				Cell const fc = f->Position.As_Cell();
				if (fc.X >= min_x && fc.X <= max_x && fc.Y >= min_y && fc.Y <= max_y) {
					return true;
				}
			}
		}
		return false;
	}

} // namespace


void UrbanDirector::Read_Map(CCINIClass const & ini)
{
	_PendingOverrides = ScenarioOverrides{};
	_PendingAuthored = {};
	_PendingAuthoredCount = 0u;
	_HasPendingMapRead = true;

	char buf[160];

	// [UrbanDirector] Layer-1 INI overrides with map-authoring validation warnings.
	if (ini.Is_Present("UrbanDirector", "Enabled")) {
		if (ini.Get_String("UrbanDirector", "Enabled", "auto", buf, sizeof(buf)) > 0) {
			if (!Is_Known_Enabled_Override(buf)) {
				DebugString("[URBANDIRECTOR] Warning: [UrbanDirector] Enabled='%s' is unknown (expected auto/yes/no); using auto.\n", buf);
			}
			_PendingOverrides.Enabled = Parse_Enabled_Override(buf);
		}
	}
	if (ini.Is_Present("UrbanDirector", "BaseFenceSyncMode")) {
		if (ini.Get_String("UrbanDirector", "BaseFenceSyncMode", "tight", buf, sizeof(buf)) > 0) {
			if (!Is_Known_Base_Fence_Sync_Mode(buf)) {
				DebugString("[URBANDIRECTOR] Warning: [UrbanDirector] BaseFenceSyncMode='%s' is unknown (expected tight/strict_fog); using tight.\n", buf);
			}
			_PendingOverrides.FenceSyncMode = Parse_Base_Fence_Sync_Mode(buf);
		}
	}
	if (ini.Is_Present("UrbanDirector", "Density")) {
		int const raw_dens = ini.Get_Int("UrbanDirector", "Density", 100);
		int const clamped = std::clamp(raw_dens, 0, 127);
		if (raw_dens != clamped) {
			DebugString("[URBANDIRECTOR] Warning: [UrbanDirector] Density=%d out of range [0..127]; clamped to %d.\n", raw_dens, clamped);
		}
		_PendingOverrides.DensityPercent = static_cast<int8_t>(clamped);
	}
	if (ini.Is_Present("UrbanDirector", "CrowdMode")) {
		if (ini.Get_String("UrbanDirector", "CrowdMode", "auto", buf, sizeof(buf)) > 0) {
			if (!Is_Known_Crowd_Mode_Name(buf)) {
				DebugString("[URBANDIRECTOR] Warning: [UrbanDirector] CrowdMode='%s' is unknown (expected auto/none/sparse/rich); using auto.\n", buf);
			}
			_PendingOverrides.CrowdModeOverride = static_cast<int8_t>(CrowdMath::Mode_From_Name(buf));
		}
	}

	// [RailTraffic] Layer-1 INI overrides.
	if (ini.Is_Present("RailTraffic", "Enabled")) {
		if (ini.Get_String("RailTraffic", "Enabled", "auto", buf, sizeof(buf)) > 0) {
			if (!Is_Known_Enabled_Override(buf)) {
				DebugString("[URBANDIRECTOR] Warning: [RailTraffic] Enabled='%s' is unknown (expected auto/yes/no); using auto.\n", buf);
			}
			_PendingOverrides.RailEnabled = Parse_Enabled_Override(buf);
		}
	}
	if (ini.Is_Present("RailTraffic", "BrakeForHeavy")) {
		_PendingOverrides.BrakeForHeavy = ini.Get_Bool("RailTraffic", "BrakeForHeavy", false) ? 1 : 0;
	}
	if (ini.Is_Present("RailTraffic", "Density")) {
		int const raw_dens = ini.Get_Int("RailTraffic", "Density", 100);
		int const clamped = std::clamp(raw_dens, 0, 127);
		if (raw_dens != clamped) {
			DebugString("[URBANDIRECTOR] Warning: [RailTraffic] Density=%d out of range [0..127]; clamped to %d.\n", raw_dens, clamped);
		}
		_PendingOverrides.RailDensity = static_cast<int8_t>(clamped);
	}
	if (ini.Is_Present("RailTraffic", "ExcludeCorridorWaypoints")) {
		if (ini.Get_String("RailTraffic", "ExcludeCorridorWaypoints", "", buf, sizeof(buf)) > 0) {
			_PendingOverrides.ExcludeWaypointCount = Parse_Waypoint_List(
				buf, _PendingOverrides.ExcludeCorridorWaypoints.data(), MAX_EXCLUDED_WAYPOINTS);
			if (Scen != nullptr) {
				for (uint8_t wi = 0u; wi < _PendingOverrides.ExcludeWaypointCount; ++wi) {
					int16_t const wp_id = _PendingOverrides.ExcludeCorridorWaypoints[wi];
					WAYPOINT const wp = static_cast<WAYPOINT>(wp_id);
					if (wp_id < 0 || !Scen->Is_Valid_Waypoint(wp)) {
						DebugString("[URBANDIRECTOR] Warning: [RailTraffic] ExcludeCorridorWaypoints references unset/invalid waypoint %d.\n",
							static_cast<int>(wp_id));
					}
				}
			}
		}
	}

	// [RoadTraffic] Layer-1 INI overrides.
	if (ini.Is_Present("RoadTraffic", "Enabled")) {
		if (ini.Get_String("RoadTraffic", "Enabled", "auto", buf, sizeof(buf)) > 0) {
			if (!Is_Known_Enabled_Override(buf)) {
				DebugString("[URBANDIRECTOR] Warning: [RoadTraffic] Enabled='%s' is unknown (expected auto/yes/no); using auto.\n", buf);
			}
			_PendingOverrides.RoadEnabled = Parse_Enabled_Override(buf);
		}
	}
	if (ini.Is_Present("RoadTraffic", "Density")) {
		int const raw_dens = ini.Get_Int("RoadTraffic", "Density", 100);
		int const clamped = std::clamp(raw_dens, 0, 127);
		if (raw_dens != clamped) {
			DebugString("[URBANDIRECTOR] Warning: [RoadTraffic] Density=%d out of range [0..127]; clamped to %d.\n", raw_dens, clamped);
		}
		_PendingOverrides.RoadDensity = static_cast<int8_t>(clamped);
	}
	if (ini.Is_Present("RoadTraffic", "Responders")) {
		_PendingOverrides.RespondersEnabled = ini.Get_Bool("RoadTraffic", "Responders", true) ? 1 : 0;
	}

	// [UrbanGeofences] authorable map-INI geofences (up to 32).
	int const gf_count = ini.Entry_Count("UrbanGeofences");
	if (gf_count > MAX_AUTHORED_FENCES) {
		DebugString("[URBANDIRECTOR] Warning: [UrbanGeofences] has %d entries; truncating to MAX_AUTHORED_FENCES (%d).\n",
			gf_count, MAX_AUTHORED_FENCES);
	}
	for (int i = 0; i < gf_count && _PendingAuthoredCount < MAX_AUTHORED_FENCES; ++i) {
		char const * key = ini.Get_Entry("UrbanGeofences", i);
		if (key == nullptr) continue;
		if (ini.Get_String("UrbanGeofences", key, "", buf, sizeof(buf)) <= 0) continue;
		AuthoredFence parsed{};
		if (!Parse_Authored_Fence(buf, parsed)) {
			DebugString("[URBANDIRECTOR] Warning: [UrbanGeofences] entry '%s=%s' failed to parse; ignored.\n", key, buf);
			continue;
		}
		if (parsed.Shape == ASHAPE_WAYPOINT) {
			WAYPOINT const wp = static_cast<WAYPOINT>(parsed.WaypointID);
			if (Scen != nullptr) {
				if (parsed.WaypointID < 0 || !Scen->Is_Valid_Waypoint(wp)) {
					DebugString("[URBANDIRECTOR] Warning: [UrbanGeofences] entry '%s' references unset/invalid waypoint %d; ignored.\n",
						key, static_cast<int>(parsed.WaypointID));
					continue;
				}
				Cell const wc = Scen->Get_Waypoint_Cell(wp);
				parsed.X0 = static_cast<int16_t>(wc.X);
				parsed.Y0 = static_cast<int16_t>(wc.Y);
			}
		}
		_PendingAuthored[_PendingAuthoredCount++] = parsed;
	}
}


void UrbanDirector::Reset(void)
{
	_State = DirectorRuntime{};
	_State.Geofence.Reset();
	_Scratch = ScratchBuffers{};
	_Snapshot = PresentationSnapshot{};
	_PendingOverrides = ScenarioOverrides{};
	_PendingAuthored = {};
	_PendingAuthoredCount = 0u;
	_HasPendingMapRead = false;
	_DiagArrivalWaves = 0;
	_ReportedGpuPeds = 0;
}


void UrbanDirector::Init(void)
{
	ScenarioOverrides const ovr = _HasPendingMapRead ? _PendingOverrides : ScenarioOverrides{};
	std::array<AuthoredFence, MAX_AUTHORED_FENCES> const authored = _PendingAuthored;
	uint8_t const authored_cnt = _HasPendingMapRead ? _PendingAuthoredCount : 0u;

	_State = DirectorRuntime{};
	_State.Geofence.Reset();
	_State.Overrides = ovr;
	_Snapshot = PresentationSnapshot{};
	_DiagArrivalWaves = 0;
	_ReportedGpuPeds = 0;

	_State.Cap = Determine_Capability(_State.Overrides);
	if (_State.Cap == Capability::Disabled) {
		return;
	}

	Resize_Grids();
	for (uint8_t i = 0u; i < authored_cnt; ++i) {
		_State.Geofence.Add_Authored_Fence(authored[i]);
	}
	Sample_Weather_And_Diurnal(false);
	Build_Static_World(true, true);
	Export_Presentation_Snapshot();
}


void UrbanDirector::Post_Load(void)
{
	if (_State.Cap == Capability::Disabled) {
		_Snapshot = PresentationSnapshot{};
		return;
	}
	// Preserve serialized primitives & runtime state while rebuilding derived grids deterministically.
	std::vector<SectorCell> saved_sectors = _State.Sectors;
	std::vector<DistrictAlert> saved_districts = _State.Districts;
	int const saved_sw = _State.SectorW;
	int const saved_sh = _State.SectorH;
	int const saved_dw = _State.DistrictW;
	int const saved_dh = _State.DistrictH;

	std::array<GradeCrossingDef, MAX_GRADE_CROSSINGS> const saved_crossings = _State.Crossings;
	std::array<CrossingRuntime, MAX_GRADE_CROSSINGS> const saved_crossing_states = _State.CrossingStates;
	uint8_t const saved_crossing_count = _State.CrossingCount;

	std::array<TransitHubDef, MAX_TRANSIT_HUBS> const saved_hubs = _State.TransitHubs;
	uint8_t const saved_hub_count = _State.TransitHubCount;

	if (Scen != nullptr) {
		Rect const & area = Map.MapRect;
		_State.OriginX = std::max(0, area.X);
		_State.OriginY = std::max(0, area.Y);
		_State.MapW = std::max(0, std::min(MAP_CELL_W, area.X + area.Width) - _State.OriginX);
		_State.MapH = std::max(0, std::min(MAP_CELL_H, area.Y + area.Height) - _State.OriginY);
		_State.SectorW = (_State.MapW + SECTOR_CELLS - 1) / SECTOR_CELLS;
		_State.SectorH = (_State.MapH + SECTOR_CELLS - 1) / SECTOR_CELLS;
		_State.DistrictW = (_State.MapW + DISTRICT_CELLS - 1) / DISTRICT_CELLS;
		_State.DistrictH = (_State.MapH + DISTRICT_CELLS - 1) / DISTRICT_CELLS;

		size_t const cell_n = static_cast<size_t>(_State.MapW) * static_cast<size_t>(_State.MapH);
		size_t const sec_n = static_cast<size_t>(_State.SectorW) * static_cast<size_t>(_State.SectorH);
		size_t const dist_n = static_cast<size_t>(_State.DistrictW) * static_cast<size_t>(_State.DistrictH);

		if (saved_sw == _State.SectorW && saved_sh == _State.SectorH && saved_sectors.size() == sec_n) {
			_State.Sectors = std::move(saved_sectors);
		} else {
			_State.Sectors.assign(sec_n, SectorCell{});
		}
		if (saved_dw == _State.DistrictW && saved_dh == _State.DistrictH && saved_districts.size() == dist_n) {
			_State.Districts = std::move(saved_districts);
		} else {
			_State.Districts.assign(dist_n, DistrictAlert{});
		}
		_State.RoadIslands.assign(cell_n, 0u);
		_State.WalkIslands.assign(cell_n, 0u);
		_State.Geofence.Resize(_State.OriginX, _State.OriginY, _State.MapW, _State.MapH);
		_State.Geofence.Set_Sync_Mode(_State.Overrides.FenceSyncMode);
		_Scratch.IslandBfsQueue.resize(cell_n);
		_Scratch.SectorGeoBits.assign(sec_n, 0u);
		_Scratch.KosenkyoMask.assign(cell_n, 0u);

		// Discover live crossings & transit hubs without rasterizing yet.
		_State.CrossingStates = {};
		Build_Static_World(false, false);

		// Remap serialized CrossingStates by cell key (immune to cratered crossing index shifts!)
		// and restore TransitHubs[].Demand by BuildingID / cell key for exact save/load SIMCRC parity.
		Remap_Crossings_By_Cell_Key(
			saved_crossings.data(), saved_crossing_states.data(), saved_crossing_count,
			_State.Crossings.data(), _State.CrossingStates.data(), _State.CrossingCount);
		Restore_Transit_Hub_Demands(
			saved_hubs.data(), saved_hub_count,
			_State.TransitHubs.data(), _State.TransitHubCount);

		// Re-apply active GF_CROSSING_LOCK states from remapped CrossingStates BEFORE derived grid rebuild.
		_State.Geofence.Clear_Crossing_Locks();
		for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
			if ((_State.CrossingStates[ci].Flags & XFLAG_ACTIVE) != 0u) {
				GradeCrossingDef const & def = _State.Crossings[ci];
				_State.Geofence.Set_Crossing_Lock(ci, def.SpanMinX, def.SpanMinY, def.SpanMaxX, def.SpanMaxY, true);
			}
		}

		Sample_Weather_And_Diurnal(false);
		_State.Geofence.Rebuild_Derived_Grids();
		Rebuild_Islands();
		Export_Presentation_Snapshot();
	}
}


std::function<void()> UrbanDirector::Keep(void)
{
	auto restore = Keep_State(_State, _PendingOverrides, _PendingAuthored, _PendingAuthoredCount, _HasPendingMapRead);
	return [restore = std::move(restore)]() mutable {
		restore();
		if (_State.Cap != Capability::Disabled) {
			Export_Presentation_Snapshot();
		} else {
			_Snapshot = PresentationSnapshot{};
		}
	};
}


void UrbanDirector::Tick(void)
{
	if (_State.Cap == Capability::Disabled || Scen == nullptr || ScenarioInit || Scen->IsReadingScenario) {
		return;
	}

	++_State.TickCount;

	// 1. Sample lockstep pure-integer weather & diurnal clock (never reads presentation state or _BenchDayU!).
	Sample_Weather_And_Diurnal(true);

	// 2. Rebuild static structures if editor/Frame-0 invalidated them.
	if (_State.StaticDirty != 0u) {
		Build_Static_World(true, true);
	}

	// 3. Reset per-tick pending crossing accumulator, then scan uncloaked pre-placed/player trains.
	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		CrossingRuntime & rt = _State.CrossingStates[ci];
		rt.PendingFlags = XFLAG_NONE;
		rt.PendingMinDist = 255u;
		rt.PendingDir8 = 0u;
	}
	Scan_Preplaced_Train_Crossings();

	if (_State.Cap == Capability::FullUrban) {
		// 4. Decay 8x8 ThreatSectorGrid & run one shared sliced 1/15-per-tick object sweep (<= 64 objs/tick).
		for (SectorCell & sc : _State.Sectors) {
			Decay_Sector(sc);
		}
		Step_Sliced_Object_Sweep();

		// 5. Incremental TibDirtyRing[64] drain + 1/45 Tiberium sector contamination sweep.
		_State.Geofence.Drain_Tiberium_Dirty([](int cx, int cy) -> bool {
			Cell const c(cx, cy);
			if (!Map.Is_Valid(c)) return false;
			CellClass const & cell = Map[c];
			return cell.Tiberium_Type_Here() != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY;
		}, Quarantine::CROWD_EXCLUSION_REACH);
		Step_Sliced_Tiberium_Sector_Sweep();

		// 6. Event-driven dirty house military base clustering (+ periodic stealth cloak reconciliation).
		if ((_State.TickCount % 30u) == 0u) {
			Sync_Stealth_Base_Changes();
		}
		int const house_limit = std::min(Houses.Count(), UrbanDirectorMath::MAX_HOUSES);
		for (int h = 0; h < house_limit; ++h) {
			if (!_State.Geofence.Is_House_Dirty(h)) continue;
			int cand_count = 0;
			Gather_House_Base_Candidates(h, cand_count);
			_State.Geofence.Rebuild_House_Bases(h, _Scratch.HouseCands.data(), cand_count, false);
		}

		// 7. Capped dirty-sector geofence rasterization (<= 24 sectors/tick).
		_State.Geofence.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);

		// 8. Rebuild RoadIsland / WalkIsland ONLY when Scen->IsBridgeChanged or building-blocking dirty flag fires.
		if (Scen->IsBridgeChanged || _State.IslandsDirty != 0u) {
			Rebuild_Islands();
		}

		// 9. Update 16x16 district-local DistrictAlert grid (Rule S3).
		Update_District_Alerts();

		// 10. Decay TransitHub demand & expire stale TransitArrivalEvents (> 150 ticks = 10 s).
		uint32_t const now_frame = static_cast<uint32_t>(std::max<int>(Frame, 0));
		for (uint8_t hi = 0u; hi < _State.TransitHubCount; ++hi) {
			if (_State.TransitHubs[hi].Demand > 0u) {
				--_State.TransitHubs[hi].Demand;
			}
		}
		for (TransitArrivalEvent & ev : _State.TransitArrivals) {
			if (ev.Active && now_frame >= ev.Frame && (now_frame - ev.Frame) > 150u) {
				ev.Active = 0u;
			}
		}
	}
}


void UrbanDirector::Finalize_Crossings(void)
{
	if (_State.Cap == Capability::Disabled || Scen == nullptr) {
		return;
	}
	uint32_t const now_frame = static_cast<uint32_t>(std::max<int>(Frame, 0));
	bool any_lock_changed = false;

	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		GradeCrossingDef const & def = _State.Crossings[ci];
		CrossingRuntime & rt = _State.CrossingStates[ci];
		bool const was_active = (rt.Flags & XFLAG_ACTIVE) != 0u;
		Finalize_Crossing_Slot(def, rt, now_frame);
		bool const now_active = (rt.Flags & XFLAG_ACTIVE) != 0u;

		if (now_active != was_active) {
			_State.Geofence.Set_Crossing_Lock(ci, def.SpanMinX, def.SpanMinY, def.SpanMaxX, def.SpanMaxY, now_active);
			any_lock_changed = true;
		}
		if ((rt.Flags & XFLAG_RISING_EDGE) != 0u && (rt.Flags & XFLAG_HAS_GUARD_PROP) != 0u && _CrossingEventSink != nullptr) {
			Coord at(static_cast<int>(def.CellX) * LEPTONS_PER_CELL + 128,
				static_cast<int>(def.CellY) * LEPTONS_PER_CELL + 128, 0);
			at.Z = Map.Get_Height_GL(at);
			_CrossingEventSink(at);
		}
	}

	if (any_lock_changed) {
		_State.Geofence.Rasterize_Dirty_Sectors(MAX_DIRTY_SECTORS_PER_TICK);
	}

	Export_Presentation_Snapshot();
}


unsigned UrbanDirector::CRC(void)
{
	if (_State.Cap == Capability::Disabled) {
		return 0u;
	}
	uint32_t h = 0x55524244u; // "URBD"
	h = Mix_U32(h, static_cast<uint32_t>(_State.Cap));
	h = Mix_U32(h, _State.TickCount);
	h = Mix_U32(h, static_cast<uint32_t>(_State.SliceCursor) | (static_cast<uint32_t>(_State.TibSliceCursor) << 16));
	h = Mix_U32(h, static_cast<uint32_t>(_State.PostStormInspectPending) | (static_cast<uint32_t>(_State.WasSevereWeather) << 8));
	h = Mix_U32(h, static_cast<uint32_t>(_State.CrossingCount)
		| (static_cast<uint32_t>(_State.TransitHubCount) << 8)
		| (static_cast<uint32_t>(_State.IncidentHead) << 16)
		| (static_cast<uint32_t>(_State.IncidentCount) << 24));

	// Hash all ScenarioOverrides fields.
	ScenarioOverrides const & ov = _State.Overrides;
	h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint8_t>(ov.Enabled))
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.FenceSyncMode)) << 8)
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.DensityPercent)) << 16)
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.CrowdModeOverride)) << 24));
	h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint8_t>(ov.RailEnabled))
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.BrakeForHeavy)) << 8)
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.RailDensity)) << 16)
		| (static_cast<uint32_t>(ov.ExcludeWaypointCount) << 24));
	for (uint8_t wi = 0u; wi < ov.ExcludeWaypointCount && wi < MAX_EXCLUDED_WAYPOINTS; ++wi) {
		h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(ov.ExcludeCorridorWaypoints[wi])));
	}
	h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint8_t>(ov.RoadEnabled))
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.RoadDensity)) << 8)
		| (static_cast<uint32_t>(static_cast<uint8_t>(ov.RespondersEnabled)) << 16));

	// Hash all non-default ThreatSectorGrid cells (all 11 synced fields + sector index).
	for (size_t si = 0u; si < _State.Sectors.size(); ++si) {
		SectorCell const & sc = _State.Sectors[si];
		if (sc.CombatHeat == 0u && sc.FireHeat == 0u && sc.TibContam == 0u && sc.AllClearTicks == 600u
			&& sc.ThreatVecX == 0 && sc.ThreatVecY == 0 && sc.ThreatOriginX == -1 && sc.ThreatOriginY == -1
			&& sc.CordonCount == 0u && sc.ArmedUnitCount == 0u && sc.Flags == SFLAG_ALL_CLEAR) {
			continue;
		}
		h = Mix_U32(h, static_cast<uint32_t>(si));
		h = Mix_U32(h, static_cast<uint32_t>(sc.CombatHeat) | (static_cast<uint32_t>(sc.FireHeat) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(sc.TibContam) | (static_cast<uint32_t>(sc.AllClearTicks) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(sc.ThreatVecX)) | (static_cast<uint32_t>(static_cast<uint16_t>(sc.ThreatVecY)) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(sc.ThreatOriginX)) | (static_cast<uint32_t>(static_cast<uint16_t>(sc.ThreatOriginY)) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(sc.CordonCount) | (static_cast<uint32_t>(sc.ArmedUnitCount) << 8) | (static_cast<uint32_t>(sc.Flags) << 16));
	}

	// Hash all non-default DistrictAlert cells (all 5 synced fields + district index).
	for (size_t di = 0u; di < _State.Districts.size(); ++di) {
		DistrictAlert const & da = _State.Districts[di];
		if (da.Level == 0u && da.HeatPeak == 0u && da.AllClearTicks == 600u && da.RecentIncidents == 0u && da.ActiveCordons == 0u) {
			continue;
		}
		h = Mix_U32(h, static_cast<uint32_t>(di));
		h = Mix_U32(h, static_cast<uint32_t>(da.Level) | (static_cast<uint32_t>(da.ActiveCordons) << 8) | (static_cast<uint32_t>(da.HeatPeak) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(da.AllClearTicks) | (static_cast<uint32_t>(da.RecentIncidents) << 16));
	}

	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		CrossingRuntime const & rt = _State.CrossingStates[ci];
		h = Mix_U32(h, rt.WarnStartFrame);
		h = Mix_U32(h, static_cast<uint32_t>(rt.ClearHoldTicks) | (static_cast<uint32_t>(rt.MinDistCells) << 16) | (static_cast<uint32_t>(rt.Flags) << 24));
		h = Mix_U32(h, static_cast<uint32_t>(rt.TrainDir8));
	}
	for (uint8_t hi = 0u; hi < _State.TransitHubCount; ++hi) {
		h = Mix_U32(h, static_cast<uint32_t>(_State.TransitHubs[hi].Demand));
	}
	for (TransitArrivalEvent const & ev : _State.TransitArrivals) {
		if (!ev.Active) continue;
		h = Mix_U32(h, ev.Frame);
		h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(ev.CellX)) | (static_cast<uint32_t>(static_cast<uint16_t>(ev.CellY)) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(ev.HubIndex))
			| (static_cast<uint32_t>(ev.PassengerCount) << 16)
			| (static_cast<uint32_t>(ev.Kind) << 24));
		h = Mix_U32(h, static_cast<uint32_t>(ev.ConsumedMask));
	}
	for (uint8_t i = 0u; i < _State.IncidentCount; ++i) {
		UrbanIncident const & inc = _State.Incidents[i];
		h = Mix_U32(h, inc.Frame);
		h = Mix_U32(h, static_cast<uint32_t>(inc.Kind) | (static_cast<uint32_t>(inc.Severity) << 8) | (static_cast<uint32_t>(inc.Flags) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(static_cast<uint16_t>(inc.InstigatorHouse)) | (static_cast<uint32_t>(static_cast<uint16_t>(inc.AttackerRTTI)) << 16));
		h = Mix_U32(h, static_cast<uint32_t>(inc.AttackerID));
		h = Mix_U32(h, static_cast<uint32_t>(inc.X));
		h = Mix_U32(h, static_cast<uint32_t>(inc.Y));
	}
	h = Mix_U32(h, _State.Geofence.Compute_CRC());
	return h == 0u ? 1u : h;
}


void UrbanDirector::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Urban_Director) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}

	stream.Serialize(_State.Cap);
	stream.Serialize(_State.Overrides.Enabled);
	stream.Serialize(_State.Overrides.FenceSyncMode);
	stream.Serialize(_State.Overrides.DensityPercent);
	stream.Serialize(_State.Overrides.CrowdModeOverride);
	stream.Serialize(_State.Overrides.RailEnabled);
	stream.Serialize(_State.Overrides.BrakeForHeavy);
	stream.Serialize(_State.Overrides.RailDensity);
	stream.Serialize(_State.Overrides.ExcludeWaypointCount);
	if (stream.Is_Loading()) {
		_State.Overrides.ExcludeWaypointCount = std::min<uint8_t>(_State.Overrides.ExcludeWaypointCount, static_cast<uint8_t>(MAX_EXCLUDED_WAYPOINTS));
	}
	for (uint8_t i = 0u; i < _State.Overrides.ExcludeWaypointCount; ++i) {
		stream.Serialize(_State.Overrides.ExcludeCorridorWaypoints[i]);
	}
	stream.Serialize(_State.Overrides.RoadEnabled);
	stream.Serialize(_State.Overrides.RoadDensity);
	stream.Serialize(_State.Overrides.RespondersEnabled);

	if (_State.Cap == Capability::Disabled) {
		if (stream.Is_Loading()) {
			_State.Sectors.clear();
			_State.Districts.clear();
			_State.RoadIslands.clear();
			_State.WalkIslands.clear();
			_State.Geofence.Reset();
			_DiagArrivalWaves = 0;
			_ReportedGpuPeds = 0;
		}
		return;
	}

	stream.Serialize(_State.TickCount);
	stream.Serialize(_State.SliceCursor);
	stream.Serialize(_State.TibSliceCursor);
	stream.Serialize(_State.PostStormInspectPending);
	stream.Serialize(_State.WasSevereWeather);
	stream.Serialize(_State.SectorW);
	stream.Serialize(_State.SectorH);
	stream.Serialize(_State.DistrictW);
	stream.Serialize(_State.DistrictH);
	stream.Serialize(_State.CrossingCount);
	stream.Serialize(_State.TransitHubCount);
	stream.Serialize(_State.IncidentHead);
	stream.Serialize(_State.IncidentCount);

	if (stream.Is_Loading()) {
		_State.SectorW = std::clamp(_State.SectorW, 0, 128);
		_State.SectorH = std::clamp(_State.SectorH, 0, 128);
		_State.DistrictW = std::clamp(_State.DistrictW, 0, 64);
		_State.DistrictH = std::clamp(_State.DistrictH, 0, 64);
		_State.CrossingCount = std::min<uint8_t>(_State.CrossingCount, static_cast<uint8_t>(MAX_GRADE_CROSSINGS));
		_State.TransitHubCount = std::min<uint8_t>(_State.TransitHubCount, static_cast<uint8_t>(MAX_TRANSIT_HUBS));
		_State.IncidentCount = std::min<uint8_t>(_State.IncidentCount, static_cast<uint8_t>(MAX_URBAN_INCIDENTS));
		_State.IncidentHead = static_cast<uint8_t>(_State.IncidentHead % MAX_URBAN_INCIDENTS);
		_State.Sectors.assign(static_cast<size_t>(_State.SectorW) * static_cast<size_t>(_State.SectorH), SectorCell{});
		_State.Districts.assign(static_cast<size_t>(_State.DistrictW) * static_cast<size_t>(_State.DistrictH), DistrictAlert{});
		_State.Crossings = {};
		_State.CrossingStates = {};
		_State.TransitHubs = {};
		_DiagArrivalWaves = 0;
		_ReportedGpuPeds = 0;
	}

	for (SectorCell & sc : _State.Sectors) {
		stream.Serialize(sc.CombatHeat);
		stream.Serialize(sc.FireHeat);
		stream.Serialize(sc.TibContam);
		stream.Serialize(sc.AllClearTicks);
		stream.Serialize(sc.ThreatVecX);
		stream.Serialize(sc.ThreatVecY);
		stream.Serialize(sc.ThreatOriginX);
		stream.Serialize(sc.ThreatOriginY);
		stream.Serialize(sc.CordonCount);
		stream.Serialize(sc.ArmedUnitCount);
		stream.Serialize(sc.Flags);
	}
	for (DistrictAlert & da : _State.Districts) {
		stream.Serialize(da.HeatPeak);
		stream.Serialize(da.AllClearTicks);
		stream.Serialize(da.RecentIncidents);
		stream.Serialize(da.Level);
		stream.Serialize(da.ActiveCordons);
	}
	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		GradeCrossingDef & def = _State.Crossings[ci];
		CrossingRuntime & rt = _State.CrossingStates[ci];
		stream.Serialize(def.CellX);
		stream.Serialize(def.CellY);
		stream.Serialize(def.SpanMinX);
		stream.Serialize(def.SpanMinY);
		stream.Serialize(def.SpanMaxX);
		stream.Serialize(def.SpanMaxY);
		stream.Serialize(rt.WarnStartFrame);
		stream.Serialize(rt.ClearHoldTicks);
		stream.Serialize(rt.MinDistCells);
		stream.Serialize(rt.TrainDir8);
		stream.Serialize(rt.Flags);
	}
	for (uint8_t hi = 0u; hi < _State.TransitHubCount; ++hi) {
		TransitHubDef & hub = _State.TransitHubs[hi];
		stream.Serialize(hub.BuildingID);
		stream.Serialize(hub.CellX);
		stream.Serialize(hub.CellY);
		stream.Serialize(hub.Demand);
	}
	for (TransitArrivalEvent & ev : _State.TransitArrivals) {
		stream.Serialize(ev.HubIndex);
		stream.Serialize(ev.CellX);
		stream.Serialize(ev.CellY);
		stream.Serialize(ev.Frame);
		stream.Serialize(ev.PassengerCount);
		stream.Serialize(ev.Kind);
		stream.Serialize(ev.ConsumedMask);
		stream.Serialize(ev.Active);
	}
	for (uint8_t i = 0u; i < _State.IncidentCount; ++i) {
		UrbanIncident & inc = _State.Incidents[i];
		stream.Serialize(inc.Kind);
		stream.Serialize(inc.Severity);
		stream.Serialize(inc.Flags);
		stream.Serialize(inc.InstigatorHouse);
		stream.Serialize(inc.AttackerRTTI);
		stream.Serialize(inc.AttackerID);
		stream.Serialize(inc.X);
		stream.Serialize(inc.Y);
		stream.Serialize(inc.Frame);
	}

	_State.Geofence.Serialize_State(stream);
}


void UrbanDirector::Export_Presentation_Snapshot(void)
{
	_Snapshot.TickFrame = static_cast<uint32_t>(std::max<int>(Frame, 0));
	_Snapshot.Cap = _State.Cap;
	_Snapshot.Diurnal = _State.Diurnal;
	_Snapshot.Weather = _State.Weather;
	_Snapshot.HourMinutes = _State.HourMinutes;
	_Snapshot.CloudLevel = _State.CloudLevel;
	_Snapshot.RainLevel = _State.RainLevel;
	_Snapshot.DustLevel = _State.DustLevel;
	_Snapshot.MorningFogLevel = _State.MorningFogLevel;
	_Snapshot.WeatherSystemType = _State.WeatherSysType;
	_Snapshot.IonApproaching = _State.IonApproaching;
	_Snapshot.IonActive = _State.IonActive;
	_Snapshot.PostStormInspectPending = _State.PostStormInspectPending;

	_Snapshot.CrossingCount = _State.CrossingCount;
	uint8_t active_x = 0u;
	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		_Snapshot.Crossings[ci] = _State.Crossings[ci];
		_Snapshot.CrossingStates[ci] = _State.CrossingStates[ci];
		if ((_State.CrossingStates[ci].Flags & XFLAG_ACTIVE) != 0u) {
			++active_x;
		}
	}
	_Snapshot.ActiveCrossingCount = active_x;

	// Build camera-bounded client-local shroud/fog-filtered LocalGeoView (Rule S5, <= 64 sectors, zero heap allocs).
	_Snapshot.LocalGeo = LocalGeoView{};
	if (_State.Cap == Capability::Disabled || TacticalMap == nullptr || Scen == nullptr || _State.SectorW <= 0 || _State.SectorH <= 0) {
		return;
	}

	Rect const shown = Camera_Zoom_Shown_Rect();
	int const max_vx = std::max(0, TacticalRect.Width - 1);
	int const max_vy = std::max(0, TacticalRect.Height - 1);
	int const vx0 = std::clamp(shown.X - TacticalRect.X, 0, max_vx);
	int const vy0 = std::clamp(shown.Y - TacticalRect.Y, 0, max_vy);
	int const vx1 = std::clamp(shown.X - TacticalRect.X + shown.Width - 1, vx0, max_vx);
	int const vy1 = std::clamp(shown.Y - TacticalRect.Y + shown.Height - 1, vy0, max_vy);
	Point2D const samples[5] = {
		Point2D(vx0, vy0), Point2D(vx1, vy0),
		Point2D(vx0, vy1), Point2D(vx1, vy1),
		Point2D((vx0 + vx1) / 2, (vy0 + vy1) / 2)
	};
	int cmin_x = MAP_CELL_W, cmin_y = MAP_CELL_H, cmax_x = -1, cmax_y = -1;
	for (Point2D const & pt : samples) {
		Cell const cell = TacticalMap->Pixel_To_Coord(pt).As_Cell();
		cmin_x = std::min(cmin_x, static_cast<int>(cell.X));
		cmin_y = std::min(cmin_y, static_cast<int>(cell.Y));
		cmax_x = std::max(cmax_x, static_cast<int>(cell.X));
		cmax_y = std::max(cmax_y, static_cast<int>(cell.Y));
	}
	if (cmax_x < 0) {
		return;
	}

	int const sec_n = _State.SectorW * _State.SectorH;
	if (static_cast<int>(_Scratch.SectorGeoBits.size()) == sec_n) {
		for (int sy = 0; sy < _State.SectorH; ++sy) {
			for (int sx = 0; sx < _State.SectorW; ++sx) {
				_Scratch.SectorGeoBits[static_cast<size_t>(sy * _State.SectorW + sx)] = _State.Geofence.Sector_Any_Bits(sx, sy);
			}
		}
	}

	int raw_bases = 0;
	uint16_t const cluster_cnt = _State.Geofence.Base_Cluster_Count();
	for (uint16_t i = 0u; i < cluster_cnt && raw_bases < MAX_LOCAL_BASE_BOXES; ++i) {
		BaseCluster const & c = _State.Geofence.Get_Base_Cluster(i);
		if ((c.Flags & (BCF_ACTIVE | BCF_DECAYING)) == 0u || (c.Flags & BCF_SUPPRESSED) != 0u) continue;
		LocalBaseBox & b = _Scratch.RawBaseBoxes[raw_bases++];
		b.MinX = c.MinX;
		b.MinY = c.MinY;
		b.MaxX = c.MaxX;
		b.MaxY = c.MaxY;
		b.HouseIndex = c.HouseIndex;
	}

	Build_Local_Geo_View(
		_Snapshot.LocalGeo,
		_Snapshot.TickFrame,
		_State.OriginX,
		_State.OriginY,
		_State.SectorW,
		_State.SectorH,
		cmin_x, cmin_y, cmax_x, cmax_y,
		_State.Sectors.data(),
		_Scratch.SectorGeoBits.data(),
		GF_BASE_MASK,
		_State.Districts.data(),
		_State.DistrictW,
		_State.DistrictH,
		_Scratch.RawBaseBoxes.data(),
		raw_bases,
		Is_Cell_Locally_Visible,
		Is_Base_Locally_Known);
}


void UrbanDirector::Mark_Base_Dirty(int house_index, Cell const & cell, bool clean_packup)
{
	if (_State.Cap == Capability::Disabled || ScenarioInit) {
		return;
	}
	if (house_index >= 0 && house_index < UrbanDirectorMath::MAX_HOUSES) {
		_State.Geofence.Mark_House_Dirty(house_index, clean_packup);
	}
	_State.Geofence.Mark_Cell_Rect_Dirty(cell.X - 3, cell.Y - 3, cell.X + 3, cell.Y + 3);
	_State.IslandsDirty = 1u;
}


void UrbanDirector::Mark_Base_Dirty(HouseClass const * house, Cell const & cell, bool clean_packup)
{
	int const idx = (house != nullptr) ? static_cast<int>(house->HeapID) : -1;
	Mark_Base_Dirty(idx, cell, clean_packup);
}


void UrbanDirector::Mark_Tiberium_Dirty(Cell const & cell)
{
	if (_State.Cap == Capability::Disabled || ScenarioInit) {
		return;
	}
	_State.Geofence.Queue_Tiberium_Dirty(cell.X, cell.Y);
	_State.IslandsDirty = 1u;
}


void UrbanDirector::Invalidate_Static_Geofences(void)
{
	if (_State.Cap == Capability::Disabled) {
		return;
	}
	_State.StaticDirty = 1u;
	_State.IslandsDirty = 1u;
	_State.Geofence.Mark_All_Dirty();
}


void UrbanDirector::Post_Crossing_Warning(Cell const & cell, int dist_cells, int dir8, bool managed_train)
{
	if (_State.Cap == Capability::Disabled || _State.CrossingCount == 0u) {
		return;
	}
	uint8_t const flag = managed_train ? XFLAG_WARN_MANAGED : XFLAG_WARN_PREPLACED;
	uint8_t const d8 = static_cast<uint8_t>(std::clamp(dist_cells, 0, 255));
	uint8_t const h8 = static_cast<uint8_t>(dir8 & 7);

	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		GradeCrossingDef const & def = _State.Crossings[ci];
		if (cell.X >= def.SpanMinX - 1 && cell.X <= def.SpanMaxX + 1
			&& cell.Y >= def.SpanMinY - 1 && cell.Y <= def.SpanMaxY + 1) {
			CrossingRuntime & rt = _State.CrossingStates[ci];
			rt.PendingFlags |= flag;
			if (d8 < rt.PendingMinDist) {
				rt.PendingMinDist = d8;
				rt.PendingDir8 = h8;
			}
		}
	}
}


bool UrbanDirector::Post_Transit_Arrival(Cell const & station_cell, int passenger_count, uint8_t kind)
{
	if (_State.Cap != Capability::FullUrban) {
		return false;
	}
	// Suppress transit arrivals inside active combat or military base core fences.
	GeoQueryResult const gq = _State.Geofence.Query_Cell(station_cell.X, station_cell.Y);
	if ((gq.LayerBits & (GF_BASE_CORE | GF_HARD_CIV_EXCLUDE | GF_MAP_EXCLUDE | GF_MAP_NO_SPAWN)) != 0u) {
		return false;
	}
	if (Scene_Threat_State(station_cell) == SceneThreatLevel::Hot) {
		return false;
	}

	int hub_idx = -1;
	int best_d = 9;
	for (uint8_t hi = 0u; hi < _State.TransitHubCount; ++hi) {
		TransitHubDef const & hub = _State.TransitHubs[hi];
		int const d = Box_Chebyshev_Dist(station_cell.X, station_cell.Y, station_cell.X, station_cell.Y,
			hub.CellX, hub.CellY, hub.CellX, hub.CellY);
		if (d < best_d) {
			best_d = d;
			hub_idx = static_cast<int>(hi);
		}
	}
	if (hub_idx >= 0) {
		_State.TransitHubs[hub_idx].Demand = static_cast<uint16_t>(std::min(1000, static_cast<int>(_State.TransitHubs[hub_idx].Demand) + 150));
	}

	int slot = -1;
	uint32_t oldest_frame = 0xFFFFFFFFu;
	for (int i = 0; i < MAX_TRANSIT_ARRIVALS; ++i) {
		if (!_State.TransitArrivals[i].Active) {
			slot = i;
			break;
		}
		if (_State.TransitArrivals[i].Frame < oldest_frame) {
			oldest_frame = _State.TransitArrivals[i].Frame;
			slot = i;
		}
	}
	if (slot < 0) return false;

	TransitArrivalEvent & ev = _State.TransitArrivals[slot];
	ev.HubIndex = static_cast<int16_t>(hub_idx);
	ev.CellX = static_cast<int16_t>(hub_idx >= 0 ? _State.TransitHubs[hub_idx].DoorCellX : station_cell.X);
	ev.CellY = static_cast<int16_t>(hub_idx >= 0 ? _State.TransitHubs[hub_idx].DoorCellY : station_cell.Y);
	ev.Frame = static_cast<uint32_t>(std::max<int>(Frame, 0));
	ev.PassengerCount = static_cast<uint8_t>(std::clamp(passenger_count, 1, 16));
	ev.Kind = kind;
	ev.ConsumedMask = 0u;
	ev.Active = 1u;
	++_DiagArrivalWaves;
	return true;
}


bool UrbanDirector::Consume_Transit_Arrival(uint8_t consumer_bit, TransitArrivalEvent & out_event)
{
	if (_State.Cap != Capability::FullUrban || consumer_bit == 0u) {
		return false;
	}
	for (TransitArrivalEvent & ev : _State.TransitArrivals) {
		if (!ev.Active || (ev.ConsumedMask & consumer_bit) != 0u) continue;
		ev.ConsumedMask |= consumer_bit;
		out_event = ev;
		if ((ev.ConsumedMask & (ARRIVAL_CONSUMER_ROAD | ARRIVAL_CONSUMER_SIMCROWD)) == (ARRIVAL_CONSUMER_ROAD | ARRIVAL_CONSUMER_SIMCROWD)) {
			ev.Active = 0u;
		}
		return true;
	}
	return false;
}


void UrbanDirector::Record_Incident(
	uint8_t kind,
	Coord const & where,
	int instigator_house,
	int attacker_rtti,
	int32_t attacker_id,
	uint8_t severity,
	uint8_t flags)
{
	if (_State.Cap != Capability::FullUrban) {
		return;
	}
	UrbanIncident & dst = _State.Incidents[_State.IncidentHead];
	dst.Kind = kind;
	dst.Severity = severity;
	dst.Flags = flags;
	dst.Reserved = 0u;
	dst.InstigatorHouse = static_cast<int16_t>(instigator_house);
	dst.AttackerRTTI = static_cast<int16_t>(attacker_rtti);
	dst.AttackerID = attacker_id;
	dst.X = where.X;
	dst.Y = where.Y;
	dst.Frame = static_cast<uint32_t>(std::max<int>(Frame, 0));

	_State.IncidentHead = static_cast<uint8_t>((_State.IncidentHead + 1u) % MAX_URBAN_INCIDENTS);
	if (_State.IncidentCount < MAX_URBAN_INCIDENTS) {
		++_State.IncidentCount;
	}

	Cell const c = where.As_Cell();
	int const combat_add = (severity > 0u) ? std::min(500, static_cast<int>(severity) * 120) : 100;
	int const fire_add = ((flags & UINC_FIRE) != 0u) ? 220 : 0;
	Add_Sector_Heat(_State.Sectors.data(), _State.SectorW, _State.SectorH,
		_State.OriginX, _State.OriginY, c.X, c.Y, 8, combat_add, fire_add);
}


void UrbanDirector::Record_Incident(
	uint8_t kind,
	Coord const & where,
	int instigator_house,
	TechnoClass const * attacker,
	uint8_t severity,
	uint8_t flags)
{
	int rtti = 0;
	int32_t id = -1;
	// Rule S1: never record cloaked/stealthed attacker identity into synced civilian incidents.
	if (attacker != nullptr && !Is_Stealthed_Techno(attacker)) {
		rtti = static_cast<int>(attacker->Fetch_RTTI());
		id = attacker->Fetch_ID();
	}
	Record_Incident(kind, where, instigator_house, rtti, id, severity, flags);
}


int UrbanDirector::Recent_Incident_Count(void)
{
	return static_cast<int>(_State.IncidentCount);
}


UrbanIncident const * UrbanDirector::Recent_Incident(int index)
{
	if (index < 0 || index >= static_cast<int>(_State.IncidentCount)) {
		return nullptr;
	}
	// Index 0 = most recent incident.
	int const pos = (static_cast<int>(_State.IncidentHead) - 1 - index + MAX_URBAN_INCIDENTS * 2) % MAX_URBAN_INCIDENTS;
	return &_State.Incidents[pos];
}


bool UrbanDirector::Recent_Incident_Attacker(int index, int & out_rtti, int32_t & out_id)
{
	out_rtti = 0;
	out_id = -1;
	UrbanIncident const * inc = Recent_Incident(index);
	if (inc == nullptr || inc->AttackerID < 0) {
		return false;
	}
	out_rtti = static_cast<int>(inc->AttackerRTTI);
	out_id = inc->AttackerID;
	return true;
}


void UrbanDirector::Add_Combat_Heat(Coord const & where, int radius_cells, int combat_add, int fire_add)
{
	if (_State.Cap != Capability::FullUrban) {
		return;
	}
	Cell const c = where.As_Cell();
	Add_Sector_Heat(_State.Sectors.data(), _State.SectorW, _State.SectorH,
		_State.OriginX, _State.OriginY, c.X, c.Y, radius_cells, combat_add, fire_add);
}


void UrbanDirector::Set_Sector_Cordon(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban) return;
	int const sidx = Sector_Index_Of(cell.X, cell.Y);
	if (sidx < 0) return;
	SectorCell & sc = _State.Sectors[static_cast<size_t>(sidx)];
	if (sc.CordonCount < 255u) {
		++sc.CordonCount;
	}
	sc.Flags |= SFLAG_CORDON;
}


void UrbanDirector::Clear_Sector_Cordon(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban) return;
	int const sidx = Sector_Index_Of(cell.X, cell.Y);
	if (sidx < 0) return;
	SectorCell & sc = _State.Sectors[static_cast<size_t>(sidx)];
	if (sc.CordonCount > 0u) {
		--sc.CordonCount;
	}
	if (sc.CordonCount == 0u) {
		sc.Flags &= static_cast<uint16_t>(~SFLAG_CORDON);
	}
}


uint16_t UrbanDirector::Add_Dynamic_Fence(
	uint16_t layer_bits,
	Cell const & center,
	int half_w,
	int half_h,
	uint16_t duration_ticks,
	uint8_t agent_mask,
	bool is_rect)
{
	if (_State.Cap == Capability::Disabled) return 0u;
	return _State.Geofence.Add_Dynamic_Fence(layer_bits, center.X, center.Y, half_w, half_h, duration_ticks, agent_mask, is_rect);
}


bool UrbanDirector::Remove_Dynamic_Fence(uint16_t fence_id)
{
	if (_State.Cap == Capability::Disabled) return false;
	return _State.Geofence.Remove_Dynamic_Fence(fence_id);
}


GeoQueryResult UrbanDirector::Query_Geofence(Cell const & cell)
{
	if (_State.Cap == Capability::Disabled) {
		return GeoQueryResult{};
	}
	return _State.Geofence.Query_Cell(cell.X, cell.Y);
}


MovePermit UrbanDirector::Evaluate_Move(Cell const & from, Cell const & to, uint8_t agent_mask)
{
	if (_State.Cap == Capability::Disabled) {
		return MovePermit::Allow;
	}
	return _State.Geofence.Evaluate_Move(from.X, from.Y, to.X, to.Y, agent_mask);
}


int UrbanDirector::Road_Step_Cost(Cell const & from, Cell const & to, uint8_t agent_mask)
{
	if (_State.Cap == Capability::Disabled) {
		return 0;
	}
	SectorCell const sc = Sector_At(to);
	return _State.Geofence.Road_Step_Cost(from.X, from.Y, to.X, to.Y, agent_mask, sc.CombatHeat);
}


int UrbanDirector::Ped_Node_Cost(Cell const & from, Cell const & to, uint8_t agent_mask)
{
	if (_State.Cap == Capability::Disabled) {
		return 0;
	}
	SectorCell const sc = Sector_At(to);
	return _State.Geofence.Ped_Node_Cost(from.X, from.Y, to.X, to.Y, agent_mask, sc.CombatHeat);
}


uint16_t UrbanDirector::Road_Island(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban || _State.MapW <= 0 || _State.MapH <= 0) {
		return 0u;
	}
	int const lx = cell.X - _State.OriginX;
	int const ly = cell.Y - _State.OriginY;
	if (lx < 0 || ly < 0 || lx >= _State.MapW || ly >= _State.MapH) {
		return 0u;
	}
	return _State.RoadIslands[static_cast<size_t>(ly) * static_cast<size_t>(_State.MapW) + static_cast<size_t>(lx)];
}


uint16_t UrbanDirector::Walk_Island(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban || _State.MapW <= 0 || _State.MapH <= 0) {
		return 0u;
	}
	int const lx = cell.X - _State.OriginX;
	int const ly = cell.Y - _State.OriginY;
	if (lx < 0 || ly < 0 || lx >= _State.MapW || ly >= _State.MapH) {
		return 0u;
	}
	return _State.WalkIslands[static_cast<size_t>(ly) * static_cast<size_t>(_State.MapW) + static_cast<size_t>(lx)];
}


Capability UrbanDirector::Get_Capability(void)
{
	return _State.Cap;
}


bool UrbanDirector::Is_Active(void)
{
	return _State.Cap != Capability::Disabled;
}


DistrictAlert UrbanDirector::District_Alert_At(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban) {
		return DistrictAlert{};
	}
	int const idx = District_Index_Of(cell.X, cell.Y);
	if (idx < 0) {
		return DistrictAlert{};
	}
	return _State.Districts[static_cast<size_t>(idx)];
}


SceneThreatLevel UrbanDirector::Scene_Threat_State(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban) {
		return SceneThreatLevel::Clear;
	}
	return Evaluate_Scene_Threat(Sector_At(cell));
}


SectorCell UrbanDirector::Sector_At(Cell const & cell)
{
	if (_State.Cap != Capability::FullUrban) {
		return SectorCell{};
	}
	int const idx = Sector_Index_Of(cell.X, cell.Y);
	if (idx < 0) {
		return SectorCell{};
	}
	return _State.Sectors[static_cast<size_t>(idx)];
}


bool UrbanDirector::Has_Crossing_Warning_At(Cell const & cell)
{
	if (_State.Cap == Capability::Disabled) {
		return false;
	}
	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		if ((_State.CrossingStates[ci].Flags & XFLAG_ACTIVE) == 0u) continue;
		GradeCrossingDef const & def = _State.Crossings[ci];
		if (cell.X >= def.SpanMinX && cell.X <= def.SpanMaxX
			&& cell.Y >= def.SpanMinY && cell.Y <= def.SpanMaxY) {
			return true;
		}
	}
	return false;
}


bool UrbanDirector::Post_Storm_Inspect_Pending(void)
{
	return _State.Cap != Capability::Disabled && _State.PostStormInspectPending != 0u;
}


bool UrbanDirector::Consume_Post_Storm_Inspect(void)
{
	if (_State.Cap == Capability::Disabled || _State.PostStormInspectPending == 0u) {
		return false;
	}
	_State.PostStormInspectPending = 0u;
	return true;
}


ScenarioOverrides const & UrbanDirector::Scenario_Overrides(void)
{
	return _State.Overrides;
}


PresentationSnapshot const & UrbanDirector::Get_Presentation_Snapshot(void)
{
	return _Snapshot;
}


void UrbanDirector::Set_Crossing_Event_Sink(void (*sink)(Coord const &))
{
	_CrossingEventSink = sink;
}


void UrbanDirector::Report_Active_Gpu_Peds(int count)
{
	_ReportedGpuPeds = std::max(0, count);
}


UrbanDirector::TelemetryStats UrbanDirector::Get_Telemetry_Stats()
{
	TelemetryStats out{};
	if (_State.Cap == Capability::Disabled) {
		return out;
	}
	for (uint8_t ci = 0u; ci < _State.CrossingCount; ++ci) {
		uint8_t const f = _State.CrossingStates[ci].Flags;
		if ((f & XFLAG_ACTIVE) != 0u) {
			++out.ActiveCrossings;
		}
		if ((f & (XFLAG_WARN_MANAGED | XFLAG_WARN_PREPLACED)) != 0u) {
			++out.ActiveTrainWarn;
		}
	}
	for (SectorCell const & sc : _State.Sectors) {
		out.ActiveCordons += static_cast<int>(sc.CordonCount);
	}
	uint32_t const now = static_cast<uint32_t>(std::max<int>(Frame, 0));
	constexpr uint32_t INCIDENT_WINDOW = 600u;
	for (uint8_t i = 0u; i < _State.IncidentCount; ++i) {
		UrbanIncident const & inc = _State.Incidents[i];
		if (now >= inc.Frame && (now - inc.Frame) <= INCIDENT_WINDOW) {
			++out.ActiveIncidents;
		}
	}
	out.DirtyGeoSectors = _State.Geofence.Dirty_Sector_Count();
	out.ArrivalWaves = _DiagArrivalWaves;
	out.ActiveCivilians = SimCrowd::Live_Count();
	out.ActiveGpuPeds = _ReportedGpuPeds;
	return out;
}


int UrbanDirector::Active_Crowd_Density_Percent()
{
	if (_State.Cap != Capability::FullUrban) {
		return 0;
	}
	int const effective_crowd_mode = (_State.Overrides.CrowdModeOverride > static_cast<int>(CrowdMath::MODE_AUTO))
		? static_cast<int>(_State.Overrides.CrowdModeOverride)
		: IonStormClass::Sim_Crowds_Mode();
	int const urban_total = _State.Geofence.Urban_Tile_Total();
	int const sup_tiles = _State.Geofence.Suppressed_Urban_Tiles();
	int const sup_pct = (urban_total > 0) ? ((sup_tiles * 100) / urban_total) : 0;
	return Compute_Crowd_Density_Percent(
		_State.Cap,
		_State.Diurnal,
		_State.Weather,
		effective_crowd_mode,
		static_cast<int>(_State.Overrides.DensityPercent),
		sup_pct,
		SimCrowd::Is_Active(),
		SimCrowd::Live_Count());
}


UrbanDirector::DiagStats UrbanDirector::Get_Diag_Stats()
{
	DiagStats out{};
	if (_State.Cap == Capability::Disabled) {
		return out;
	}
	_State.Geofence.Cluster_Counts(out.ActiveClusters, out.DecayingClusters, out.SuppressedClusters);
	out.SuppressedUrbanTiles = _State.Geofence.Suppressed_Urban_Tiles();
	out.UrbanTileTotal = _State.Geofence.Urban_Tile_Total();
	out.SuppressedPercent = (out.UrbanTileTotal > 0)
		? ((out.SuppressedUrbanTiles * 100) / out.UrbanTileTotal)
		: 0;
	out.DirtySectorsPending = _State.Geofence.Dirty_Sector_Count();
	out.DirtySectorsRasterized = _State.Geofence.Last_Rasterized_Sectors();
	out.TibDirtyOverflows = _State.Geofence.Tib_Dirty_Overflows();
	out.CrossingCount = static_cast<int>(_State.CrossingCount);
	out.DynamicFenceCount = _State.Geofence.Active_Dynamic_Fence_Count();
	out.AuthoredFenceCount = static_cast<int>(_State.Geofence.Authored_Fence_Count());
	return out;
}
