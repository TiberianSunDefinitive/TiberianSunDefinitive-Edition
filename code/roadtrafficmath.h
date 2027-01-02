/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "crowdmath.h"
#include "simcrowdmath.h"

#include <algorithm>
#include <cstdint>

/// <summary>
/// Pure integer deterministic math, caps, traffic-signal synchronization, military
/// right-of-way yielding, stand-off positioning, portal selection, and CRC helpers
/// for Wave A urban road traffic and emergency responders (RoadTraffic).
/// Contains zero floats, zero CRT trig, and zero engine dependencies.
/// </summary>
namespace RoadTrafficMath {

	constexpr int MAX_AMBIENT_SLOTS = 10;
	constexpr int MAX_RESPONDER_SLOTS = 5;
	constexpr int MAX_TOTAL_SLOTS = MAX_AMBIENT_SLOTS + MAX_RESPONDER_SLOTS;
	constexpr int MAX_ROLES = 6;
	constexpr int MAX_RIOT_SLOTS = 3;
	constexpr int MAX_ROAD_PORTALS = 48;
	constexpr int MAX_STATION_PORTALS = 32;	// Emergency stations leave the rest to garages and the map edge.
	constexpr int MAX_ROAD_WAYPOINTS = 192;
	constexpr int MAX_NARROW_RESERVATIONS = 16;

	constexpr int TICKS_PER_SEC = 15;
	constexpr int RESPONDER_COOLDOWN_TICKS = 225;	// 15 s cooldown per emergency role.
	constexpr int RESPONDER_MAX_DISPATCH_CELLS = 16;// Rule S3: cap responder dispatch range to <= 16 cells.
	constexpr int RIOT_COOLDOWN_TICKS = 360;		// 24 s cooldown between Riot Police deterrent dispatches.
	constexpr int RIOT_CASUALTY_THRESHOLD = 5;		// Intentional civilian kills before Riot Police mobilize (anti-suicide AI-16).
	constexpr int RIOT_ENGAGE_RADIUS_CELLS = 10;	// Maximum radius within which Riot Police pursue aggressors.
	constexpr int RIOT_IDLE_RETREAT_TICKS = 225;	// 15 s idle without aggressor infantry -> withdraw cleanly.
	constexpr int RIOT_MARCH_CELLS = 40;			// Riot Police come on foot, so only from this near.
	constexpr int RIOT_MARCH_TICKS_PER_CELL = 24;	// Added to their time on duty for the way to the scene.
	constexpr int RIOT_WITHDRAW_TICKS = 900;		// 60 s to walk back before an officer is taken off the map where he stands.
	constexpr int STUCK_LIMIT_TICKS = 120;			// 8 s boxed-in timeout.
	constexpr int ON_SCENE_DURATION_TICKS = 240;	// 16 s default active scene work.
	constexpr int DEATH_KEPT_TICKS = 300;			// 20 s in which a police car may still set out for a death.
	constexpr int POLICE_WALK_CELLS = 10;			// So far from a road the officers walk to the scene.
	constexpr int CREW_POST_CELLS = 4;				// What a crew covers without its vehicle waiting any longer.
	constexpr int COMBAT_SPAWN_EXCLUSION_CELLS = 9;	// Keep ambient spawns clear of firefights.
	constexpr int CORDON_AVOID_CELLS = 7;			// Ambient cars divert around active police cordons.
	constexpr int MAX_PATIENTS_PER_AMBULANCE = 3;	// Max stabilized casualties evacuated per ambulance run.
	constexpr int LEPTONS_PER_CELL = 256;
	constexpr int MAX_DIJKSTRA_PER_TICK = 2;		// Hard global Road_Leg weighted Dijkstra budget per tick.
	constexpr int MAX_DIJKSTRA_POPS = 256;			// Maximum node pops per Dial-bucket Road_Leg search.
	constexpr int STOP_SIGN_HOLD_TICKS = 10;		// TKYSTOP01..04 rolling 10-tick stop.
	constexpr int NARROW_BACKOFF_TICKS = 15;		// NRD1 opposing reservation backoff.
	constexpr int ABANDONED_TIMEOUT_DEFAULT = 120;	// 8 s fast abandoned-car tow (down from 600t).
	constexpr int ABANDONED_TIMEOUT_PRIORITY = 60;	// 4 s inside GF_BASE_CORE, near portals, or adjacent to military.
	constexpr int STAGING_MIN_CELLS = 6;			// Upstream threat-aware responder staging band (6..9 cells).
	constexpr int STAGING_MAX_CELLS = 9;
	constexpr int STAGING_MAX_WAIT_TICKS = 450;		// 30 s max staging hold before returning cleanly.
	constexpr int RECOVERY_ALL_CLEAR_TICKS = 180;	// TKMAIV post-battle municipal recovery threshold.
	constexpr uint16_t HOT_COMBAT_HEAT = 600u;		// Suppress responders/TKRIOT in active heavy combat.

	enum VehicleRole : uint8_t {
		ROLE_AMBIENT = 0,
		ROLE_POLICE = 1,
		ROLE_FIRE = 2,
		ROLE_AMBULANCE = 3,
		ROLE_SWEEPER = 4,
		ROLE_RECOVERY = 5
	};

	enum VehiclePhase : uint8_t {
		VPHASE_INACTIVE = 0,
		VPHASE_CRUISING = 1,
		VPHASE_SIGNAL_WAIT = 2,
		VPHASE_YIELDING = 3,
		VPHASE_FLEEING = 4,
		VPHASE_RESPONDING = 5,
		VPHASE_ON_SCENE = 6,
		VPHASE_RETURNING = 7,
		VPHASE_EVACUATING = 8,
		VPHASE_TRANSIT_STOP = 9,
		VPHASE_ABANDONED = 10,
		VPHASE_STAGING = 11
	};

	// Orthogonal wait state (T-07): preserves RETURNING/RESPONDING/EVACUATING/CRUISING while waiting.
	enum WaitKind : uint8_t {
		WAIT_NONE = 0,
		WAIT_TRAFFIC_LIGHT = 1,
		WAIT_RAIL_CROSSING = 2,
		WAIT_WALKER = 3,
		WAIT_STOP_SIGN = 4,
		WAIT_BOX_CLEAR = 5,
		WAIT_NARROW_BACKOFF = 6
	};

	enum SlotFlags : uint8_t {
		VFLAG_NONE = 0x00u,
		VFLAG_BAILED_OUT = 0x01u,
		VFLAG_CREW_DEPLOYED = 0x02u,
		VFLAG_TRANSIT_CAPABLE = 0x04u,
		VFLAG_TURNAROUND_OK = 0x08u,
		VFLAG_TRANSIT_PICKUP = 0x80u
	};

	enum class RoadTileKind : uint8_t {
		Generic = 0,
		Nrd2EW = 1,
		Nrd2NS = 2,
		Nrd2Junction = 3,
		Paved3x3 = 4,
		Nrd1EW = 5,
		Nrd1NS = 6
	};

	struct NarrowSegmentReservation {
		int32_t OwnerUnitID = -1;
		int16_t AxisCoord = 0;		// Y for EW alley, X for NS alley.
		int16_t MinSpan = 0;		// Inclusive span along travel axis.
		int16_t MaxSpan = 0;
		uint8_t IsNS = 0u;
		int8_t DirSign = 0;			// +1 or -1 along travel axis.
		uint8_t HoldTicks = 0u;
		uint8_t Active = 0u;
	};

	enum PortalFlags : uint8_t {
		PFLAG_NONE = 0x00u,
		PFLAG_EDGE = 0x01u,
		PFLAG_GARAGE = 0x02u,
		PFLAG_VALID = 0x04u,
		PFLAG_POLICE_STATION = 0x08u,
		PFLAG_FIRE_STATION = 0x10u,
		PFLAG_HOSPITAL = 0x20u,
		PFLAG_TRANSIT_HUB = 0x40u
	};

	enum CivicAlertLevel : uint8_t {
		ALERT_CALM = 0,
		ALERT_CAUTION = 1,
		ALERT_EMERGENCY = 2,
		ALERT_LOCKDOWN = 3
	};

	struct RoadPortal {
		int16_t CellX = 0;
		int16_t CellY = 0;
		int32_t BuildingID = -1;		// -1 for map-edge road portals.
		uint8_t Heading = 0;			// 0..7 initial facing into road.
		uint8_t Flags = PFLAG_NONE;
	};

	struct RiotSlot {
		int32_t InfantryID = -1;
		int16_t AggressorHouse = -1;
		int16_t SceneCellX = 0;
		int16_t SceneCellY = 0;
		uint16_t IdleTicks = 0;
		uint16_t AgeTicks = 0;
		uint16_t LifeTicks = 900;
		uint8_t Active = 0;
		uint8_t Engaging = 0;
	};

	struct VehicleSlot {
		int32_t UnitID = -1;
		uint8_t Role = ROLE_AMBIENT;
		uint8_t Phase = VPHASE_INACTIVE;
		uint8_t StuckTicks = 0;
		uint8_t YieldCooldown = 0;
		uint8_t PatientsOnboard = 0;
		uint8_t Flags = VFLAG_NONE;
		uint8_t TransitCooldown = 0;
		int16_t GoalCellX = 0;
		int16_t GoalCellY = 0;
		int16_t SceneCellX = 0;
		int16_t SceneCellY = 0;
		int16_t LastCellX = 0;
		int16_t LastCellY = 0;
		int32_t TargetBuildingID = -1;
		uint16_t StateTicks = 0;
		uint16_t AgeTicks = 0;
		uint16_t LifeTicks = 1200;
		uint32_t SeedU = 1u;
		// SaveStamps::Urban_Director (0x00027A)+ orthogonal wait/leg/cordon fields:
		uint8_t WaitState = WAIT_NONE;
		uint8_t WaitTicks = 0u;
		int8_t CachedStepDX = 0;
		int8_t CachedStepDY = 0;
		uint8_t StopSignCooldown = 0u;
		uint8_t CordonSectorActive = 0u;
		uint16_t CordonFenceID = 0u;
		int16_t CordonCellX = 0;
		int16_t CordonCellY = 0;
	};

	inline uint32_t Lcg_Next(uint32_t & state)
	{
		state = state * 1664525u + 1013904223u;
		return CrowdMath::Hash_U32(state);
	}

	inline int32_t Lcg_Range(uint32_t & state, int32_t lo, int32_t hi)
	{
		if (hi <= lo) {
			return lo;
		}
		uint32_t const span = static_cast<uint32_t>(hi - lo) + 1u;
		return lo + static_cast<int32_t>(Lcg_Next(state) % span);
	}

	inline int Manhattan_Cells(int x0, int y0, int x1, int y1)
	{
		int const dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
		int const dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
		return dx + dy;
	}

	inline int Chebyshev_Cells(int x0, int y0, int x1, int y1)
	{
		int const dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
		int const dy = (y1 >= y0) ? (y1 - y0) : (y0 - y1);
		return (dx > dy) ? dx : dy;
	}

	/// <summary>
	/// Deterministic ambient road vehicle cap (strictly bounded to avoid military gridlock).
	/// Returns 0 on Crowds=None, approaching/active ion storms, heavy dust, or sparse roads.
	/// </summary>
	inline int Compute_Ambient_Cap(
		int road_cell_count,
		int urban_hub_count,
		bool is_urban_theater,
		int darkness_1024,
		int rain_1024,
		int dust_1024,
		bool ion_danger,
		CrowdMath::ModeOverride mode)
	{
		if (mode == CrowdMath::MODE_NONE || ion_danger || road_cell_count < 24 || dust_1024 > 560) {
			return 0;
		}
		int base = 2 + std::min(6, road_cell_count / 70) + std::min(2, urban_hub_count / 12);
		if (is_urban_theater) {
			base = (base * 115) / 100;
		}
		if (mode == CrowdMath::MODE_SPARSE) {
			base = (base * 55) / 100;
		} else if (mode == CrowdMath::MODE_RICH) {
			base = (base * 120) / 100;
		}
		// Late-night road volume softens while keeping urban arteries alive.
		int const night_floor_pct = is_urban_theater ? 60 : 45;
		int const dark_clamped = std::clamp(darkness_1024, 0, 1024);
		int const night_pct = 100 - ((100 - night_floor_pct) * dark_clamped) / 1024;
		base = (base * night_pct) / 100;

		if (rain_1024 > 650) {
			int const rain_trim = ((rain_1024 - 650) * 25) / 374;
			base = (base * (100 - rain_trim)) / 100;
		}
		if (dust_1024 > 240) {
			int const dust_trim = ((dust_1024 - 240) * 85) / 320;
			base = (base * std::max(0, 100 - dust_trim)) / 100;
		}
		return std::clamp(base, 0, MAX_AMBIENT_SLOTS);
	}

	/// <summary>
	/// Maps a SimCrowd emergency incident kind to the primary emergency responder role.
	/// </summary>
	inline VehicleRole Primary_Role_For_Incident(SimCrowdMath::IncidentKind kind)
	{
		switch (kind) {
			case SimCrowdMath::INC_BURN:
				return ROLE_FIRE;
			case SimCrowdMath::INC_INJURY:
			case SimCrowdMath::INC_FATALITY:
			case SimCrowdMath::INC_COLLAPSE:
				return ROLE_AMBULANCE;
			case SimCrowdMath::INC_TIB_MELT:
				return ROLE_SWEEPER;
			case SimCrowdMath::INC_COMBAT_PANIC:
				return ROLE_POLICE;
			default:
				return ROLE_AMBIENT;
		}
	}

	/// <summary>
	/// Whether an incident also warrants a Police perimeter cordon alongside Fire/Medical.
	/// </summary>
	inline bool Incident_Warrants_Police(SimCrowdMath::IncidentKind kind)
	{
		return kind == SimCrowdMath::INC_COMBAT_PANIC
			|| kind == SimCrowdMath::INC_INJURY
			|| kind == SimCrowdMath::INC_FATALITY
			|| kind == SimCrowdMath::INC_COLLAPSE;
	}

	/// <summary>
	/// Does this death still wait for a police car? The one that no car could start for is kept for a while.
	/// </summary>
	inline bool Is_Death_Open(SimCrowdMath::SimIncident const & incident, uint32_t now)
	{
		return (incident.Kind == SimCrowdMath::INC_FATALITY || incident.Kind == SimCrowdMath::INC_COLLAPSE)
			&& (incident.Severity & SimCrowdMath::INCIDENT_ANSWERED_BIT) == 0u
			&& incident.Frame <= now && now - incident.Frame <= static_cast<uint32_t>(DEATH_KEPT_TICKS);
	}

	/// <summary>
	/// The ticks a crew needs on foot, over what the usual time on the scene allows for, there and back.
	/// </summary>
	constexpr int Crew_Way_There(int cells)
	{
		return cells <= CREW_POST_CELLS ? 0 : (cells - CREW_POST_CELLS) * LEPTONS_PER_CELL / SimCrowdMath::CREW_LEPTONS_PER_TICK;
	}

	constexpr int Crew_Way_Back(int cells)
	{
		return cells <= CREW_POST_CELLS ? 0 : cells * LEPTONS_PER_CELL / SimCrowdMath::FLEE_LEPTONS_PER_TICK + TICKS_PER_SEC;
	}

	/// <summary>
	/// Computes a safe standoff cell at roughly standoff_cells from (tgt_x, tgt_y) back toward (src_x, src_y)
	/// so emergency vehicles stop beside a burning building or combat edge instead of driving into it.
	/// </summary>
	inline void Compute_StandOff_Cell(int src_x, int src_y, int tgt_x, int tgt_y, int standoff_cells, int & out_x, int & out_y)
	{
		int const dx = src_x - tgt_x;
		int const dy = src_y - tgt_y;
		int const dist = SimCrowdMath::Dist2D_Leptons(dx * LEPTONS_PER_CELL, dy * LEPTONS_PER_CELL);
		if (dist <= 0 || standoff_cells <= 0) {
			out_x = tgt_x + standoff_cells;
			out_y = tgt_y;
			return;
		}
		int const want = standoff_cells * LEPTONS_PER_CELL;
		int const ox = static_cast<int>((static_cast<int64_t>(dx) * want) / dist);
		int const oy = static_cast<int>((static_cast<int64_t>(dy) * want) / dist);
		out_x = tgt_x + ((ox == 0 && oy == 0) ? standoff_cells : ox);
		out_y = tgt_y + oy;
	}

	/// <summary>
	/// Scores a road portal for spawning or exiting relative to a target cell.
	/// Rejects portals closer than min_dist_cells (prevents popping inside combat or view center).
	/// </summary>
	inline int32_t Score_Portal_Int(int portal_x, int portal_y, int target_x, int target_y, int min_dist_cells, bool prefer_near, bool is_edge)
	{
		int const dist = Manhattan_Cells(portal_x, portal_y, target_x, target_y);
		if (dist < min_dist_cells) {
			return -100000;
		}
		int32_t score = prefer_near ? (2000 - dist * 16) : (dist * 16);
		if (is_edge) {
			score += 120;
		}
		return score;
	}

	/// <summary>
	/// Evaluates whether an ambient civilian vehicle should yield right-of-way to a military unit.
	/// Returns true when the military unit is within 3 cells and either closing or directly ahead.
	/// </summary>
	inline bool Should_Yield_To_Military(int car_x, int car_y, int car_gx, int car_gy, int mil_x, int mil_y)
	{
		int const dist = Chebyshev_Cells(car_x, car_y, mil_x, mil_y);
		if (dist > 3) {
			return false;
		}
		if (dist <= 1) {
			return true;
		}
		int const vx = car_gx - car_x;
		int const vy = car_gy - car_y;
		int const mx = mil_x - car_x;
		int const my = mil_y - car_y;
		return (vx * mx + vy * my) > 0;
	}

	/// <summary>
	/// Self-preservation check for emergency responders: retreat if heavily damaged or surrounded.
	/// </summary>
	inline bool Should_Responder_Retreat(int hp, int max_hp, int close_hostiles)
	{
		if (max_hp <= 0 || hp <= 0) {
			return true;
		}
		if (hp * 100 < max_hp * 45) {
			return true;
		}
		return close_hostiles >= 3;
	}

	/// <summary>
	/// Classifies an urban structure into its municipal dispatch/portal role (pure string check).
	/// </summary>
	inline uint8_t Classify_Station_Flag(char const * ini_name, bool is_hospital)
	{
		if (is_hospital) {
			return PFLAG_HOSPITAL;
		}
		if (ini_name == nullptr || ini_name[0] == '\0') {
			return PFLAG_NONE;
		}
		if (CrowdMath::Starts_With_NoCase(ini_name, "TKHOSP")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKCLIN")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKPEN3")
			|| CrowdMath::Starts_With_NoCase(ini_name, "CAHOSP")) {
			return PFLAG_HOSPITAL;
		}
		if (CrowdMath::Starts_With_NoCase(ini_name, "TKFIRE")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKAARF")) {
			return PFLAG_FIRE_STATION;
		}
		if (CrowdMath::Starts_With_NoCase(ini_name, "TKKOBN")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKPOL")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKGDIC")) {
			return PFLAG_POLICE_STATION;
		}
		if (CrowdMath::Starts_With_NoCase(ini_name, "TKSTN")
			|| CrowdMath::Starts_With_NoCase(ini_name, "JPSTN")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKTERM")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKSUBW")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKATRM")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKPFRY")) {
			return PFLAG_TRANSIT_HUB;
		}
		if (CrowdMath::Starts_With_NoCase(ini_name, "TKPRK")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKAPRK")
			|| CrowdMath::Starts_With_NoCase(ini_name, "TKSUPR")
			|| CrowdMath::Starts_With_NoCase(ini_name, "CAGAR")
			|| CrowdMath::Starts_With_NoCase(ini_name, "CAPARKING")
			|| CrowdMath::Starts_With_NoCase(ini_name, "GARAGE")) {
			return PFLAG_GARAGE;
		}
		return PFLAG_NONE;
	}

	/// <summary>
	/// True for urban commuter transit vehicles (taxis, shuttles, buses) that pause briefly at hubs
	/// to drop off pedestrians into SimCrowd.
	/// </summary>
	inline bool Is_Transit_Vehicle_Name(char const * ini_name)
	{
		if (ini_name == nullptr || ini_name[0] == '\0') {
			return false;
		}
		return CrowdMath::Str_Eq_NoCase(ini_name, "TKTAXI")
			|| CrowdMath::Str_Eq_NoCase(ini_name, "TKSHTL")
			|| CrowdMath::Str_Eq_NoCase(ini_name, "BUS");
	}

	/// <summary>
	/// True when a damaged ambient civilian vehicle should pull over so its driver bails out on foot.
	/// </summary>
	inline bool Should_Car_Bailout(int hp, int max_hp, uint8_t slot_flags)
	{
		if ((slot_flags & VFLAG_BAILED_OUT) != 0u || max_hp <= 0 || hp <= 0) {
			return false;
		}
		return (hp * 100) <= (max_hp * 60);
	}

	inline uint8_t Station_Flag_For_Role(VehicleRole role)
	{
		switch (role) {
			case ROLE_POLICE: return PFLAG_POLICE_STATION;
			case ROLE_FIRE: return PFLAG_FIRE_STATION;
			case ROLE_AMBULANCE: return PFLAG_HOSPITAL;
			default: return PFLAG_NONE;
		}
	}

	/// <summary>
	/// Scores a road portal for a specific emergency role, strongly preferring intact matching
	/// municipal stations (Koban, Fire Station, Hospital) over generic map-edge mutual aid.
	/// </summary>
	inline int32_t Score_Portal_For_Role(
		int portal_x, int portal_y,
		uint8_t portal_flags,
		VehicleRole role,
		int target_x, int target_y,
		int min_dist_cells,
		bool prefer_near)
	{
		int32_t score = Score_Portal_Int(portal_x, portal_y, target_x, target_y, min_dist_cells, prefer_near, (portal_flags & PFLAG_EDGE) != 0u);
		if (score <= -50000) {
			return score;
		}
		uint8_t const want = Station_Flag_For_Role(role);
		if (want != PFLAG_NONE && (portal_flags & want) != 0u) {
			score += 900;
		}
		return score;
	}

	/// <summary>
	/// Computes citywide civic alert state from recent combat incidents, casualties, and ion danger.
	/// Drives smooth de-escalation of open-street ambient crowds as urban combat escalates.
	/// </summary>
	inline CivicAlertLevel Compute_Civic_Alert_Level(int recent_incidents, int recent_casualties, int active_responders, bool ion_danger)
	{
		if (ion_danger || recent_incidents >= 8 || recent_casualties >= 6) {
			return ALERT_LOCKDOWN;
		}
		if (recent_incidents >= 4 || recent_casualties >= 3 || active_responders >= 3) {
			return ALERT_EMERGENCY;
		}
		if (recent_incidents >= 1 || recent_casualties >= 1 || active_responders >= 1) {
			return ALERT_CAUTION;
		}
		return ALERT_CALM;
	}

	/// <summary>
	/// Percentage multiplier (0..100) applied to ambient pedestrian and road-car spawn caps per alert level.
	/// </summary>
	inline int Alert_Cap_Percent(CivicAlertLevel alert)
	{
		switch (alert) {
			case ALERT_CALM: return 100;
			case ALERT_CAUTION: return 75;
			case ALERT_EMERGENCY: return 40;
			case ALERT_LOCKDOWN:
			default: return 15;
		}
	}

	/// <summary>
	/// Percentage multiplier for pedestrians. The streets near a fight empty on their own as people run for shelter,
	/// so the citywide level only thins the rest of the city out.
	/// </summary>
	inline int Alert_Crowd_Percent(CivicAlertLevel alert)
	{
		switch (alert) {
			case ALERT_CALM: return 100;
			case ALERT_CAUTION: return 95;
			case ALERT_EMERGENCY: return 85;
			case ALERT_LOCKDOWN:
			default: return 70;
		}
	}

	/// <summary>
	/// Computes responder dispatch cooldown (ticks): intact city station dispatches swiftly;
	/// destroyed/absent station falls back to slower off-map mutual aid; emergency alert tightens readiness.
	/// </summary>
	inline uint16_t Compute_Responder_Cooldown(bool has_intact_station, CivicAlertLevel alert)
	{
		int ticks = has_intact_station ? RESPONDER_COOLDOWN_TICKS : (RESPONDER_COOLDOWN_TICKS * 2);
		if (alert == ALERT_EMERGENCY || alert == ALERT_LOCKDOWN) {
			ticks = (ticks * 65) / 100;
		}
		return static_cast<uint16_t>(std::clamp(ticks, 90, 600));
	}

	/// <summary>
	/// True when a cell falls inside an active Police perimeter cordon zone.
	/// </summary>
	inline bool Is_Inside_Cordon(int cell_x, int cell_y, int cordon_x, int cordon_y, int radius_cells = CORDON_AVOID_CELLS)
	{
		return Chebyshev_Cells(cell_x, cell_y, cordon_x, cordon_y) <= radius_cells;
	}

	/// <summary>
	/// Non-optional urban Riot Police mobilization gate: dispatches bounded Neutral Riot Police
	/// officers once a house crosses the civilian-casualty threshold, clear of ion danger and cooldown.
	/// </summary>
	inline bool Should_Deploy_Riot_Police(int house_killed, bool ion_danger, int active_riot_count, uint16_t cooldown)
	{
		if (ion_danger || cooldown > 0u || active_riot_count >= MAX_RIOT_SLOTS) {
			return false;
		}
		return house_killed >= RIOT_CASUALTY_THRESHOLD;
	}

	/// <summary>
	/// Returns true when an approaching vehicle should halt behind an active railway grade crossing.
	/// Vehicles already standing on the track cell itself keep driving to clear the rails immediately.
	/// Uses immediate travel heading (step_dx, step_dy) to eliminate parallel-road false stops (T-05).
	/// </summary>
	inline bool Should_Stop_For_Rail_Crossing_Step(
		int cur_x, int cur_y,
		int step_dx, int step_dy,
		bool cur_on_rail,
		int span_min_x, int span_min_y,
		int span_max_x, int span_max_y)
	{
		if (cur_on_rail) {
			return false;
		}
		int const adx = step_dx < 0 ? -step_dx : step_dx;
		int const ady = step_dy < 0 ? -step_dy : step_dy;
		if (adx == 0 && ady == 0) {
			return false;
		}
		int const ux = (adx >= ady) ? (step_dx > 0 ? 1 : -1) : 0;
		int const uy = (adx >= ady) ? 0 : (step_dy > 0 ? 1 : -1);
		for (int k = 1; k <= 2; ++k) {
			int const nx = cur_x + ux * k;
			int const ny = cur_y + uy * k;
			if (nx >= span_min_x && nx <= span_max_x && ny >= span_min_y && ny <= span_max_y) {
				return true;
			}
		}
		return false;
	}

	inline bool Should_Stop_For_Rail_Crossing(
		int cur_x, int cur_y,
		int goal_x, int goal_y,
		bool cur_on_rail,
		int cross_x, int cross_y)
	{
		if (cur_on_rail) {
			return false;
		}
		int const d = Chebyshev_Cells(cur_x, cur_y, cross_x, cross_y);
		if (d < 1 || d > 3) {
			return false;
		}
		int const gdx = goal_x - cur_x;
		int const gdy = goal_y - cur_y;
		int const cdx = cross_x - cur_x;
		int const cdy = cross_y - cur_y;
		if (gdx == 0 && gdy == 0) {
			return d <= 2 && (cdx == 0 || cdy == 0);
		}
		// Reject parallel roads: require the crossing to lie along the primary travel axis, not off to the side.
		int const agdx = gdx < 0 ? -gdx : gdx;
		int const agdy = gdy < 0 ? -gdy : gdy;
		if (agdx >= agdy) {
			if (cdy != 0) return false;
			return (gdx > 0) ? (cdx >= 1 && cdx <= 3) : (cdx <= -1 && cdx >= -3);
		}
		if (cdx != 0) return false;
		return (gdy > 0) ? (cdy >= 1 && cdy <= 3) : (cdy <= -1 && cdy >= -3);
	}

	/// <summary>
	/// Multi-track ground rail crossing detector (T-01): walks 1..3 consecutive ground rail cells
	/// along N-S or E-W and verifies drivable road/bridge endpoints on both sides.
	/// </summary>
	template<typename IsRailFn, typename IsRoadFn>
	inline bool Is_Multi_Track_Crossing_Cell(
		int x, int y,
		IsRailFn && is_rail,
		IsRoadFn && is_road,
		bool * out_ns = nullptr,
		int * out_span = nullptr)
	{
		if (out_ns != nullptr) *out_ns = false;
		if (out_span != nullptr) *out_span = 0;
		if (!is_rail(x, y)) {
			return false;
		}
		auto check_axis = [&](int dx, int dy, int & span_len) -> bool {
			int neg = 0;
			while (neg < 3 && is_rail(x - dx * (neg + 1), y - dy * (neg + 1))) {
				++neg;
			}
			int pos = 0;
			while (pos < 3 && is_rail(x + dx * (pos + 1), y + dy * (pos + 1))) {
				++pos;
			}
			int const total = neg + 1 + pos;
			if (total < 1 || total > 3) {
				return false;
			}
			if (is_road(x - dx * (neg + 1), y - dy * (neg + 1))
				&& is_road(x + dx * (pos + 1), y + dy * (pos + 1))) {
				span_len = total;
				return true;
			}
			return false;
		};
		int span = 0;
		if (check_axis(0, 1, span)) {
			if (out_ns != nullptr) *out_ns = true;
			if (out_span != nullptr) *out_span = span;
			return true;
		}
		if (check_axis(1, 0, span)) {
			if (out_ns != nullptr) *out_ns = false;
			if (out_span != nullptr) *out_span = span;
			return true;
		}
		return false;
	}

	/// <summary>
	/// 2-layer road/bridge elevation step guard (T-06): prevents ground <-> +4 bridge cliff hops.
	/// </summary>
	constexpr bool Is_Elevation_Step_Valid(int from_h, int to_h)
	{
		int const dh = to_h - from_h;
		return dh >= -1 && dh <= 1;
	}

	/// <summary>
	/// Pure obstacle validation for ground drivable road cells (G-03):
	/// rejects buildings, Flag.Occupy.Building, IsWall, solid terrain, PASSABLE_NO/BLOCKED,
	/// and steep craters (Ramp > RAMP_SOUTH = 4).
	/// </summary>
	constexpr bool Is_Ground_Road_Cell_Clear(
		bool has_building,
		bool occupy_building,
		bool is_wall,
		bool has_solid_terrain,
		bool passable_no_or_blocked,
		int ramp,
		int max_safe_ramp = 4)
	{
		return !has_building
			&& !occupy_building
			&& !is_wall
			&& !has_solid_terrain
			&& !passable_no_or_blocked
			&& ramp <= max_safe_ramp;
	}

	/// <summary>
	/// Normalizes FURTHER_SMALL_BRIDGES wide creek-bridge subtiles into LHT lane index (0 or 1):
	///   - piece 2 (3x2 EW): row 0 (subtiles 0,1,2) -> lane 0 (Eastbound +X); row 1 (3,4,5) -> lane 1 (Westbound -X)
	///   - piece 3 (2x3 NS): col 0 (subtiles 0,2,4) -> lane 0 (Northbound -Y); col 1 (1,3,5) -> lane 1 (Southbound +Y)
	/// Eliminates the +14 wrong-way penalty on multi-cell creek bridges.
	/// </summary>
	constexpr RoadTileKind Classify_Small_Bridge_LHT(int piece, uint8_t raw_subtile, uint8_t & out_lane_subtile)
	{
		if (piece == 2) {
			out_lane_subtile = static_cast<uint8_t>((raw_subtile / 3u) & 1u);
			return RoadTileKind::Nrd2EW;
		}
		if (piece == 3) {
			out_lane_subtile = static_cast<uint8_t>(raw_subtile & 1u);
			return RoadTileKind::Nrd2NS;
		}
		out_lane_subtile = raw_subtile;
		return RoadTileKind::Generic;
	}

	/// <summary>
	/// Dead-end Tokyo LHT turnaround permission (VFLAG_TURNAROUND_OK): only permits reversing
	/// on a drivable road cell once genuinely stalled (StuckTicks >= 20), preventing mid-avenue U-turns.
	/// </summary>
	constexpr bool Should_Allow_Leg_Turnaround(int dot, uint8_t stuck_ticks, bool on_drivable_road)
	{
		return dot < 0 && stuck_ticks >= 20u && on_drivable_road;
	}

	/// <summary>
	/// Intermodal rail/subway -> taxi/shuttle station pickup gate (ARRIVAL_CONSUMER_ROAD).
	/// Dispatches a nearby cruising transit vehicle (<= 16 cells, same RoadIsland, Calm/Caution ward).
	/// </summary>
	constexpr bool Can_Dispatch_Transit_Pickup(
		uint8_t arrival_kind,
		uint8_t district_alert_level,
		uint16_t combat_heat,
		uint8_t slot_role,
		uint8_t slot_phase,
		uint8_t slot_wait_state,
		uint8_t slot_flags,
		uint8_t transit_cooldown,
		int cheb_dist,
		bool same_island)
	{
		if (arrival_kind > 1u || district_alert_level > 1u || combat_heat >= 220u) {
			return false;
		}
		if (slot_role != ROLE_AMBIENT || slot_phase != VPHASE_CRUISING || slot_wait_state != WAIT_NONE) {
			return false;
		}
		if ((slot_flags & VFLAG_TRANSIT_CAPABLE) == 0u || (slot_flags & VFLAG_TRANSIT_PICKUP) != 0u) {
			return false;
		}
		if (transit_cooldown != 0u || !same_island) {
			return false;
		}
		return cheb_dist >= 1 && cheb_dist <= 16;
	}

	/// <summary>
	/// Pinned contract helper for RoadTraffic::Is_Moving_Ambient: true strictly for managed neutral
	/// uncommandeered ambient traffic vehicles actively moving/cruising (false for stopped/waiting/responders).
	/// </summary>
	constexpr bool Is_Slot_Moving_Ambient(
		uint8_t role,
		uint8_t phase,
		uint8_t wait_state,
		bool is_neutral_uncommandeered,
		bool loco_moving,
		bool in_tube)
	{
		if (!is_neutral_uncommandeered || role != ROLE_AMBIENT || wait_state != WAIT_NONE) {
			return false;
		}
		bool const moving_phase = (phase == VPHASE_CRUISING
			|| phase == VPHASE_YIELDING
			|| phase == VPHASE_FLEEING
			|| phase == VPHASE_RETURNING);
		return moving_phase && (loco_moving || in_tube);
	}

	/// <summary>
	/// Platoon brake-light cascade predicate: lights rear brake lamps on waiting/yielding/staged vehicles
	/// AND on cruising/returning/responding followers queued behind or approaching a stopping leader.
	/// </summary>
	constexpr bool Should_Show_Brake_Lights(
		uint8_t role,
		uint8_t phase,
		uint8_t wait_state,
		bool loco_moving,
		bool in_queue,
		bool leader_braking)
	{
		if (phase == VPHASE_INACTIVE || phase == VPHASE_ABANDONED || phase == VPHASE_TRANSIT_STOP) {
			return false;
		}
		if (wait_state != WAIT_NONE || phase == VPHASE_SIGNAL_WAIT || phase == VPHASE_YIELDING) {
			return true;
		}
		if (role != ROLE_AMBIENT && (phase == VPHASE_STAGING || phase == VPHASE_ON_SCENE)) {
			return true;
		}
		bool const driving_phase = (phase == VPHASE_CRUISING
			|| phase == VPHASE_RETURNING
			|| phase == VPHASE_RESPONDING
			|| phase == VPHASE_EVACUATING);
		return driving_phase && (in_queue || leader_braking || !loco_moving);
	}

	/// <summary>
	/// LHT junction turn-signal direction (-1 = Left, +1 = Right, 0 = Straight/None).
	/// Uses exact 2D cross product (fdx*dy - fdy*dx) matching DirType::Left_90 (-SideLeptons)
	/// and DirType::Right_90 (+SideLeptons).
	/// </summary>
	constexpr int Evaluate_Turn_Signal_Dir(
		int facing_dir8,
		int step_dx, int step_dy,
		int cur_x, int cur_y,
		int goal_x, int goal_y,
		bool near_junction)
	{
		if (!near_junction) {
			return 0;
		}
		constexpr int D8X[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		constexpr int D8Y[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		int const f = ((facing_dir8 % 8) + 8) % 8;
		int const fdx = D8X[f];
		int const fdy = D8Y[f];

		if (step_dx != 0 || step_dy != 0) {
			int const step_dot = fdx * step_dx + fdy * step_dy;
			int const step_cross = fdx * step_dy - fdy * step_dx;
			if (step_cross != 0 && step_dot >= 0) {
				return (step_cross > 0) ? 1 : -1;
			}
		}
		int const gdx = goal_x - cur_x;
		int const gdy = goal_y - cur_y;
		int const gcross = fdx * gdy - fdy * gdx;
		int const gabs = gcross < 0 ? -gcross : gcross;
		if (gabs >= 2) {
			return (gcross > 0) ? 1 : -1;
		}
		return 0;
	}

	/// <summary>
	/// Exact isometric Tokyo LHT driver's LEFT vector (det = +WH/2 > 0 -> left of (dx, dy) is (dy, -dx)).
	/// </summary>
	constexpr void LHT_Left_Vector(int dx, int dy, int & left_x, int & left_y)
	{
		left_x = dy;
		left_y = -dx;
	}

	/// <summary>
	/// Pure integer Tokyo LHT lane penalty for Road_Leg Dial-bucket Dijkstra (T-04):
	///   - NRD2 EW: SubTile 0 = East (+X), SubTile 1 = West (-X)
	///   - NRD2 NS: SubTile 0 = North (-Y), SubTile 1 = South (+Y)
	///   - NRD2 2x2 junction: pure clockwise circulation (0:NW E|N, 1:NE E|S, 2:SW W|N, 3:SE S|W)
	///   - PavedRoads 3x3: clockwise outer ring (row 0=E, row 2=W, col 0=N, col 2=S)
	///   - NRD1 1-cell street: soft alternating ippo-tsuko one-way bias (+0 preferred, +3 opposing)
	/// </summary>
	inline int Tokyo_LHT_Step_Penalty(RoadTileKind kind, uint8_t subtile, int cell_x, int cell_y, int step_dx, int step_dy)
	{
		auto eval_pair = [step_dx, step_dy](int gx, int gy) -> int {
			if (step_dx == gx && step_dy == gy) return 0;
			if (step_dx == -gx && step_dy == -gy) return 14;
			return 1;
		};
		switch (kind) {
			case RoadTileKind::Nrd2EW:
				return (subtile == 0u) ? eval_pair(1, 0) : eval_pair(-1, 0);
			case RoadTileKind::Nrd2NS:
				return (subtile == 0u) ? eval_pair(0, -1) : eval_pair(0, 1);
			case RoadTileKind::Nrd2Junction:
				switch (subtile) {
					case 0u: return ((step_dx == 1 && step_dy == 0) || (step_dx == 0 && step_dy == -1)) ? 0 : 14;
					case 1u: return ((step_dx == 1 && step_dy == 0) || (step_dx == 0 && step_dy == 1)) ? 0 : 14;
					case 2u: return ((step_dx == -1 && step_dy == 0) || (step_dx == 0 && step_dy == -1)) ? 0 : 14;
					case 3u: return ((step_dx == 0 && step_dy == 1) || (step_dx == -1 && step_dy == 0)) ? 0 : 14;
					default: return 1;
				}
			case RoadTileKind::Paved3x3:
				switch (subtile) {
					case 0u: return ((step_dx == 1 && step_dy == 0) || (step_dx == 0 && step_dy == -1)) ? 0 : 14;
					case 1u: return eval_pair(1, 0);
					case 2u: return ((step_dx == 1 && step_dy == 0) || (step_dx == 0 && step_dy == 1)) ? 0 : 14;
					case 3u: return eval_pair(0, -1);
					case 4u: return 1;
					case 5u: return eval_pair(0, 1);
					case 6u: return ((step_dx == -1 && step_dy == 0) || (step_dx == 0 && step_dy == -1)) ? 0 : 14;
					case 7u: return eval_pair(-1, 0);
					case 8u: return ((step_dx == 0 && step_dy == 1) || (step_dx == -1 && step_dy == 0)) ? 0 : 14;
					default: return 1;
				}
			case RoadTileKind::Nrd1EW: {
				int const pref_dx = ((cell_y & 1) == 0) ? 1 : -1;
				if (step_dx == pref_dx && step_dy == 0) return 0;
				if (step_dx == -pref_dx && step_dy == 0) return 3;
				return 1;
			}
			case RoadTileKind::Nrd1NS: {
				int const pref_dy = ((cell_x & 1) == 0) ? -1 : 1;
				if (step_dx == 0 && step_dy == pref_dy) return 0;
				if (step_dx == 0 && step_dy == -pref_dy) return 3;
				return 1;
			}
			case RoadTileKind::Generic:
			default:
				return 1;
		}
	}

	/// <summary>
	/// Evaluates whether an opposing NarrowSegment reservation forces this vehicle into a 15-tick backoff.
	/// Responders take priority over ambient vehicles; ties break deterministically by UnitID.
	/// </summary>
	inline bool Narrow_Segment_Should_Backoff(
		NarrowSegmentReservation const & res,
		int unit_id,
		bool is_responder,
		bool owner_is_responder,
		bool seg_is_ns,
		int axis_coord,
		int pos_along,
		int dir_sign)
	{
		if (res.Active == 0u || res.OwnerUnitID < 0 || res.OwnerUnitID == unit_id) {
			return false;
		}
		if ((res.IsNS != 0u) != seg_is_ns || res.AxisCoord != axis_coord) {
			return false;
		}
		if (pos_along < res.MinSpan - 1 || pos_along > res.MaxSpan + 1) {
			return false;
		}
		if (res.DirSign == 0 || dir_sign == 0 || res.DirSign == dir_sign) {
			return false;
		}
		if (is_responder && !owner_is_responder) {
			return false;
		}
		if (!is_responder && owner_is_responder) {
			return true;
		}
		return unit_id > res.OwnerUnitID;
	}

	/// <summary>
	/// Enforces O(1) RoadIsland pre-rejection and the hard <= 2 weighted Dijkstra searches/tick budget (G-02).
	/// Returns true and increments searches_this_tick only when the search is both connected and within budget.
	/// </summary>
	inline bool Try_Acquire_Dijkstra_Budget(
		int & searches_this_tick,
		uint16_t from_island,
		uint16_t goal_island,
		bool island_filter_active)
	{
		if (island_filter_active && (from_island == 0u || goal_island == 0u || from_island != goal_island)) {
			return false;
		}
		if (searches_this_tick >= MAX_DIJKSTRA_PER_TICK) {
			return false;
		}
		++searches_this_tick;
		return true;
	}

	/// <summary>
	/// Exponential ambient spawn backoff (45 -> 90 -> 180 -> 360 -> 720 -> 900 ticks) when portals are blocked.
	/// </summary>
	constexpr uint16_t Compute_Spawn_Backoff_Ticks(uint8_t fail_streak)
	{
		uint8_t const shift = fail_streak > 5u ? 5u : fail_streak;
		uint32_t const ticks = 45u << shift;
		return static_cast<uint16_t>(ticks > 900u ? 900u : ticks);
	}

	/// <summary>
	/// Anti-box-blocking check (T-05): when the next cell enters a 1..3-track rail crossing or 2x2/3x3 junction
	/// (while current cell is outside it), verifies the exit cell immediately beyond the span is clear.
	/// </summary>
	template<typename InBoxFn, typename ExitBlockedFn>
	inline bool Has_Downstream_Exit_Clearance(
		int cur_x, int cur_y,
		int step_dx, int step_dy,
		int max_span,
		InBoxFn && in_box,
		ExitBlockedFn && exit_blocked)
	{
		if ((step_dx == 0 && step_dy == 0) || in_box(cur_x, cur_y)) {
			return true;
		}
		int const nx = cur_x + step_dx;
		int const ny = cur_y + step_dy;
		if (!in_box(nx, ny)) {
			return true;
		}
		int span = 1;
		while (span <= max_span && in_box(cur_x + step_dx * span, cur_y + step_dy * span)) {
			++span;
		}
		if (span > max_span + 1) {
			return true;
		}
		return !exit_blocked(cur_x + step_dx * span, cur_y + step_dy * span);
	}

	/// <summary>
	/// Rule S1: absolute stealth blindness for synced civilian traffic, responders, and TKRIOT.
	/// </summary>
	constexpr bool Can_Civilian_Detect_Unit(bool is_uncloaked, bool is_using_stealth)
	{
		return is_uncloaked && !is_using_stealth;
	}

	/// <summary>
	/// Fast abandoned-car tow timeout: 60 ticks inside GF_BASE_CORE, near portals, or adjacent to military;
	/// 120 ticks elsewhere (cut from 600 ticks to eliminate RTS choke clutter).
	/// </summary>
	constexpr uint16_t Compute_Abandoned_Timeout(bool in_base_core, bool near_portal, bool adj_military)
	{
		return (in_base_core || near_portal || adj_military)
			? static_cast<uint16_t>(ABANDONED_TIMEOUT_PRIORITY)
			: static_cast<uint16_t>(ABANDONED_TIMEOUT_DEFAULT);
	}

	/// <summary>
	/// Orthogonal WaitState rule (T-07): pause the 450-tick responder abort timer while halted at an active rail crossing.
	/// </summary>
	constexpr bool Should_Advance_Responder_Abort_Timer(uint8_t wait_state)
	{
		return wait_state != WAIT_RAIL_CROSSING;
	}

	/// <summary>
	/// Threat-aware emergency staging decision: stage 6..9 cells upstream whenever CombatHeat >= 600,
	/// scene lies inside active IsBaseDefense turret range, or SceneThreatLevel != Clear (0).
	/// </summary>
	constexpr bool Should_Stage_Responder(uint16_t scene_combat_heat, bool in_turret_range, uint8_t scene_threat_level)
	{
		return scene_combat_heat >= HOT_COMBAT_HEAT || in_turret_range || scene_threat_level != 0u;
	}

	/// <summary>
	/// Validates a role curb slot ring (Fire/Ambu/Recovery: 2..3c inner ring; Police: 4..6c outer ring)
	/// and enforces Chebyshev >= 2 separation from all other active responder destinations.
	/// </summary>
	inline bool Curb_Slot_Fits_Role_And_Spacing(
		int cand_x, int cand_y,
		int scene_x, int scene_y,
		VehicleRole role,
		int const * other_xs,
		int const * other_ys,
		int other_count)
	{
		int const d = Chebyshev_Cells(cand_x, cand_y, scene_x, scene_y);
		int const min_r = (role == ROLE_POLICE) ? 4 : 2;
		int const max_r = (role == ROLE_POLICE) ? 6 : 3;
		if (d < min_r || d > max_r) {
			return false;
		}
		for (int i = 0; i < other_count; ++i) {
			if (Chebyshev_Cells(cand_x, cand_y, other_xs[i], other_ys[i]) < 2) {
				return false;
			}
		}
		return true;
	}

	/// <summary>
	/// Anti-suicide TKRIOT mobilization gate (AI-16): requires >= RIOT_CASUALTY_THRESHOLD (5),
	/// skips UINC_AI_ACCIDENTAL, and suppresses in CombatHeat >= 600, GF_BASE_CORE, or turret range.
	/// </summary>
	inline bool Should_Deploy_Riot_In_Scene(
		int house_killed,
		bool ion_danger,
		int active_riot_count,
		uint16_t cooldown,
		uint16_t scene_combat_heat,
		bool in_base_core,
		bool in_turret_range,
		bool is_ai_accidental)
	{
		if (is_ai_accidental || scene_combat_heat >= HOT_COMBAT_HEAT || in_base_core || in_turret_range) {
			return false;
		}
		return Should_Deploy_Riot_Police(house_killed, ion_danger, active_riot_count, cooldown);
	}

	/// <summary>
	/// Anti-suicide TKRIOT target safety check: respects S1 stealth blindness and refuses
	/// to charge into GF_BASE_CORE, active turrets, Heat >= 600, or heavy-armor blobs (>= 2 heavy units).
	/// </summary>
	constexpr bool Is_Safe_Riot_Target_Pure(
		bool is_uncloaked,
		bool is_using_stealth,
		bool in_base_core,
		bool in_turret_range,
		uint16_t target_combat_heat,
		int nearby_heavy_armor)
	{
		return Can_Civilian_Detect_Unit(is_uncloaked, is_using_stealth)
			&& !in_base_core
			&& !in_turret_range
			&& target_combat_heat < HOT_COMBAT_HEAT
			&& nearby_heavy_armor < 2;
	}

	/// <summary>
	/// Version-gated VehicleSlot serializer shared by RoadTraffic::Serialize and standalone round-trip tests.
	/// Preserves full backward-compatible loading for saves <= SaveStamps::Turns_Posts_Pads.
	/// </summary>
	template<typename Stream>
	inline void Serialize_Vehicle_Slot(Stream & stream, VehicleSlot & s, bool has_civic, bool has_wave_c, bool has_urban_director)
	{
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
		if (has_urban_director) {
			stream.Serialize(s.WaitState);
			stream.Serialize(s.WaitTicks);
			stream.Serialize(s.CachedStepDX);
			stream.Serialize(s.CachedStepDY);
			stream.Serialize(s.StopSignCooldown);
			stream.Serialize(s.CordonSectorActive);
			stream.Serialize(s.CordonFenceID);
			stream.Serialize(s.CordonCellX);
			stream.Serialize(s.CordonCellY);
		} else if (stream.Is_Loading()) {
			s.WaitState = WAIT_NONE;
			s.WaitTicks = 0u;
			s.CachedStepDX = 0;
			s.CachedStepDY = 0;
			s.StopSignCooldown = 0u;
			s.CordonSectorActive = 0u;
			s.CordonFenceID = 0u;
			s.CordonCellX = 0;
			s.CordonCellY = 0;
		}
	}

	/// <summary>
	/// Self-preservation & clean withdrawal rule for deployed Riot Police deterrent officers.
	/// </summary>
	inline bool Should_Riot_Retreat(int hp, int max_hp, uint16_t age_ticks, uint16_t life_ticks, uint16_t idle_ticks, bool ion_danger)
	{
		if (ion_danger || max_hp <= 0 || hp <= 0) {
			return true;
		}
		if (hp * 100 < max_hp * 40) {
			return true;
		}
		return age_ticks >= life_ticks || idle_ticks >= RIOT_IDLE_RETREAT_TICKS;
	}

	inline uint32_t Mix_CRC(uint32_t h, uint32_t v)
	{
		h ^= v;
		h *= 16777619u;
		h ^= h >> 13;
		return h;
	}

} // namespace RoadTrafficMath
