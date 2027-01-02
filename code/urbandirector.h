/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "keepstate.h"
#include "urbandirectormath.h"
#include "urbangeofence.h"

#include <cstdint>
#include <functional>

class CCINIClass;
class HouseClass;
class SaveStreamClass;
class TechnoClass;

/// <summary>
/// Unified deterministic UrbanDirector blackboard & spatial geofence coordinator.
///
/// Coordinates lockstep weather/diurnal regimes (from IonStormClass pure-integer APIs),
/// the single 8x8 ThreatSectorGrid, 16x16 district-local DistrictAlert (Rule S3),
/// 3-tier UrbanGeofence::Engine (anti-cheese base clustering, MovePermit egress,
/// [UrbanGeofences] INI), GradeCrossingDef/CrossingRuntime (CROSSING_CLEAR_HOLD = 15),
/// TransitHubDef/TransitArrivalEvent, UrbanIncident (with real AttackerRTTI/ID),
/// RoadIsland/WalkIsland connectivity caches, and the read-only client-local
/// shroud/fog-filtered PresentationSnapshot (Rule S5).
///
/// Strictly SimLint-clean, zero per-tick heap allocations, zero behavior/CRC impact
/// on Classic/CnCNet/Campaign/WDT or rail-free non-urban maps (Capability::Disabled).
/// </summary>
namespace UrbanDirector {

	/// Simulation lifecycle (called from scenario.cpp, logic.cpp, saveload.cpp, queue.cpp, liveplayfield.cpp).
	void Read_Map(CCINIClass const & ini);
	void Reset(void);
	void Init(void);
	void Post_Load(void);
	std::function<void()> Keep(void);
	void Tick(void);
	void Finalize_Crossings(void);
	unsigned CRC(void);
	void Serialize(SaveStreamClass & stream);
	void Export_Presentation_Snapshot(void);

	/// Dirty notifications (1-line hooks in building.cpp, cell.cpp, mapobjlive.cpp).
	void Mark_Base_Dirty(int house_index, Cell const & cell, bool clean_packup = false);
	void Mark_Base_Dirty(HouseClass const * house, Cell const & cell, bool clean_packup = false);
	void Mark_Tiberium_Dirty(Cell const & cell);
	void Invalidate_Static_Geofences(void);

	/// Cross-director blackboard posting & consumption (RailTraffic, RoadTraffic, SimCrowd).
	void Post_Crossing_Warning(Cell const & cell, int dist_cells, int dir8, bool managed_train = true);
	bool Post_Transit_Arrival(Cell const & station_cell, int passenger_count, uint8_t kind = 0u);
	bool Consume_Transit_Arrival(uint8_t consumer_bit, UrbanDirectorMath::TransitArrivalEvent & out_event);

	void Record_Incident(
		uint8_t kind,
		Coord const & where,
		int instigator_house,
		int attacker_rtti = 0,
		int32_t attacker_id = -1,
		uint8_t severity = 1u,
		uint8_t flags = 0u);
	void Record_Incident(
		uint8_t kind,
		Coord const & where,
		int instigator_house,
		TechnoClass const * attacker,
		uint8_t severity = 1u,
		uint8_t flags = 0u);
	int Recent_Incident_Count(void);
	UrbanDirectorMath::UrbanIncident const * Recent_Incident(int index);
	bool Recent_Incident_Attacker(int index, int & out_rtti, int32_t & out_id);

	void Add_Combat_Heat(Coord const & where, int radius_cells, int combat_add, int fire_add = 0);
	void Set_Sector_Cordon(Cell const & cell);
	void Clear_Sector_Cordon(Cell const & cell);

	/// Dynamic & static geofence queries.
	uint16_t Add_Dynamic_Fence(
		uint16_t layer_bits,
		Cell const & center,
		int half_w,
		int half_h,
		uint16_t duration_ticks,
		uint8_t agent_mask = UrbanGeofence::AGENT_ALL_CIV,
		bool is_rect = false);
	bool Remove_Dynamic_Fence(uint16_t fence_id);
	UrbanGeofence::GeoQueryResult Query_Geofence(Cell const & cell);
	UrbanGeofence::MovePermit Evaluate_Move(Cell const & from, Cell const & to, uint8_t agent_mask);
	int Road_Step_Cost(Cell const & from, Cell const & to, uint8_t agent_mask);
	int Ped_Node_Cost(Cell const & from, Cell const & to, uint8_t agent_mask);

	/// Connected component island caches (0 = non-road / non-walkable).
	uint16_t Road_Island(Cell const & cell);
	uint16_t Walk_Island(Cell const & cell);

	/// Threat, alert, crossing, and storm-inspection queries.
	UrbanDirectorMath::Capability Get_Capability(void);
	bool Is_Active(void);
	UrbanDirectorMath::DistrictAlert District_Alert_At(Cell const & cell);
	UrbanDirectorMath::SceneThreatLevel Scene_Threat_State(Cell const & cell);
	UrbanDirectorMath::SectorCell Sector_At(Cell const & cell);
	bool Has_Crossing_Warning_At(Cell const & cell);
	bool Post_Storm_Inspect_Pending(void);
	bool Consume_Post_Storm_Inspect(void);
	UrbanDirectorMath::ScenarioOverrides const & Scenario_Overrides(void);

	/// Read-only presentation snapshot & crossing bell audio sink (never affects sim).
	UrbanDirectorMath::PresentationSnapshot const & Get_Presentation_Snapshot(void);
	void Set_Crossing_Event_Sink(void (*sink)(Coord const &));

	/// Telemetry & presentation-safe crowd density modulation (pinned inter-lane contracts).
	struct TelemetryStats {
		int ActiveCrossings = 0;
		int ActiveTrainWarn = 0;
		int ActiveCordons = 0;
		int ActiveIncidents = 0;
		int DirtyGeoSectors = 0;
		int ArrivalWaves = 0;
		int ActiveCivilians = 0;
		int ActiveGpuPeds = 0;
	};
	TelemetryStats Get_Telemetry_Stats();
	int Active_Crowd_Density_Percent(); // 0..100, deterministic/presentation-safe for Env_UrbanDay/Night audio modulation.
	void Report_Active_Gpu_Peds(int count);

	struct DiagStats {
		int ActiveClusters = 0;
		int DecayingClusters = 0;
		int SuppressedClusters = 0;
		int SuppressedUrbanTiles = 0;
		int UrbanTileTotal = 0;
		int SuppressedPercent = 0;
		int DirtySectorsPending = 0;
		int DirtySectorsRasterized = 0;
		uint32_t TibDirtyOverflows = 0u;
		int CrossingCount = 0;
		int DynamicFenceCount = 0;
		int AuthoredFenceCount = 0;
	};
	DiagStats Get_Diag_Stats();

} // namespace UrbanDirector
