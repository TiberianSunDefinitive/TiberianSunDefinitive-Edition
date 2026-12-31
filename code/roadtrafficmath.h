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
	constexpr int MAX_RIOT_SLOTS = 3;
	constexpr int MAX_ROAD_PORTALS = 48;
	constexpr int MAX_STATION_PORTALS = 32;	// Emergency stations leave the rest to garages and the map edge.
	constexpr int MAX_ROAD_WAYPOINTS = 192;

	constexpr int TICKS_PER_SEC = 15;
	constexpr int RESPONDER_COOLDOWN_TICKS = 225;	// 15 s cooldown per emergency role.
	constexpr int RIOT_COOLDOWN_TICKS = 360;		// 24 s cooldown between Riot Police deterrent dispatches.
	constexpr int RIOT_CASUALTY_THRESHOLD = 1;		// Civilian murder/assault kills before Riot Police mobilize.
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

	enum VehicleRole : uint8_t {
		ROLE_AMBIENT = 0,
		ROLE_POLICE = 1,
		ROLE_FIRE = 2,
		ROLE_AMBULANCE = 3,
		ROLE_SWEEPER = 4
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
		VPHASE_ABANDONED = 10
	};

	enum SlotFlags : uint8_t {
		VFLAG_NONE = 0x00u,
		VFLAG_BAILED_OUT = 0x01u,
		VFLAG_CREW_DEPLOYED = 0x02u,
		VFLAG_TRANSIT_CAPABLE = 0x04u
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
	/// </summary>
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
			return d <= 2;
		}
		return (gdx * cdx + gdy * cdy) > 0;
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
