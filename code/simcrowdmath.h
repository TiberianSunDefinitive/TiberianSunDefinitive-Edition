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
#include "crowdschedule.h"
#include "crowdsteer.h"

#include <algorithm>
#include <cstdint>

/// <summary>
/// Pure integer deterministic math, damage falloff, ballistic fling, crusher check,
/// shelter scoring, incident ring-buffer helpers, and CRC mixing for Tier 2 synced
/// interactive urban crowds (SimCrowd). Contains zero floats, zero CRT trig, and
/// zero engine dependencies so all peers produce bit-identical state.
/// </summary>
namespace SimCrowdMath {

	constexpr int MAX_SIM_ACTORS = 96;
	constexpr int MAX_SIM_SHELTERS = 384;
	constexpr int LEGACY_MAX_SIM_SHELTERS = 128;
	constexpr int MAX_INCIDENTS = 24;
	constexpr uint8_t INCIDENT_ANSWERED_BIT = 0x40u;	// In SimIncident::Severity: a police car has set out for it.
	constexpr int MAX_HOUSES = 32;

	constexpr int LEPTONS_PER_CELL = 256;
	constexpr int BASE_HP = 50;						// Matches RULES.INI CIV1/CIV2/CIV3.
	constexpr int RESPONDER_CREW_HP = 85;			// Turnout gear / patrol vest for dismounted emergency crews.
	constexpr int TRIAGE_WINDOW_TICKS = 450;
	constexpr int WALK_LEPTONS_PER_TICK = 11;
	constexpr int RAIN_LEPTONS_PER_TICK = 17;		// Brisk walk in rain.
	constexpr int CREW_LEPTONS_PER_TICK = 22;		// Brisk deployment pace for dismounted crews.
	constexpr int FLEE_LEPTONS_PER_TICK = 28;		// ~1.64 cells/sec sprint.
	constexpr int ION_FLEE_LEPTONS_PER_TICK = 34;	// Urgent shelter sprint before/during ion storms.
	constexpr int BURN_LEPTONS_PER_TICK = 22;		// Erratic panic run while on fire.
	constexpr int GRAVITY_LEPTONS_PER_TICK2 = 42;	// Ballistic fling arc gravity.
	constexpr int VISCEROID_COOLDOWN_TICKS = 450;	// 30 s cooldown between crowd Visceroid mutations.
	constexpr int AVOID_RADIUS_LEPTONS = 160;		// Pairwise pedestrian avoidance & side-pass radius.
	constexpr int MIN_ACTOR_SEP_LEPTONS = 88;		// Minimum calm/walk pairwise separation (leptons).
	constexpr int MIN_FLEE_SEP_LEPTONS = 68;		// Minimum sprint/flee pairwise separation (leptons).
	constexpr int DOOR_SPREAD_LEPTONS = 72;			// Lateral doorway entry/exit spread along curb.
	constexpr int BEAT_COP_WITNESS_RADIUS_LEPTONS = 6 * LEPTONS_PER_CELL;

	enum SimRole : uint8_t {
		SROLE_CIVILIAN = 0,
		SROLE_POLICE = 1,
		SROLE_FIREFIGHTER = 2,
		SROLE_PARAMEDIC = 3,
		SROLE_MAINTENANCE = 4
	};

	enum SimState : uint8_t {
		SIM_INACTIVE = 0,
		SIM_CALM = 1,
		SIM_CROSSWALK_WAIT = 2,
		SIM_FLEE = 3,
		SIM_SHELTERING = 4,
		SIM_BURNING = 5,
		SIM_DYING = 6,
		SIM_CORPSE = 7,
		SIM_CREW_DEPLOY = 8,
		SIM_CREW_WORK = 9,
		SIM_CREW_REBOARD = 10,
		SIM_WOUNDED = 11,
		SIM_STARTLED = 12
	};

	constexpr bool Civilian_Run(uint8_t state, bool civilian)
	{
		return civilian && (state == SIM_FLEE || state == SIM_BURNING || state == SIM_CREW_DEPLOY
			|| state == SIM_CREW_REBOARD || state == SIM_CREW_WORK);
	}


	constexpr int Walk_Stride_Step(bool rain)
	{
		return rain ? 6100 : 4400;
	}


	enum SimDeath : uint8_t {
		SDEATH_GUN = 0,
		SDEATH_FLING = 1,
		SDEATH_BURN = 2,
		SDEATH_ZAP = 3,
		SDEATH_MELT = 4,
		SDEATH_SQUISH = 5,
		SDEATH_COLLAPSE = 6
	};

	enum ActorFlags : uint8_t {
		AFLAG_NONE = 0x00u,
		AFLAG_UMBRELLA = 0x01u,
		AFLAG_VISCEROID_PENDING = 0x02u,
		AFLAG_ASSAULT_COUNTED = 0x04u,
		AFLAG_CURIOUS = 0x08u,
		AFLAG_EGRESSING_BASE = 0x10u,
		AFLAG_POI_DWELL = 0x20u,
		AFLAG_SHISA_KANKO = 0x40u,
		AFLAG_RAIL_WAIT = 0x80u
	};

	enum ShelterFlags : uint8_t {
		SFLAG_NONE = 0x00u,
		SFLAG_VALID = 0x01u,
		SFLAG_SUBWAY = 0x02u,
		SFLAG_COMMERCIAL = 0x04u
	};

	enum IncidentKind : uint8_t {
		INC_NONE = 0,
		INC_COMBAT_PANIC = 1,
		INC_INJURY = 2,
		INC_FATALITY = 3,
		INC_BURN = 4,
		INC_TIB_MELT = 5,
		INC_COLLAPSE = 6
	};

	struct SimActor {
		uint8_t State = SIM_INACTIVE;
		uint8_t Death = SDEATH_GUN;
		uint8_t Role = SROLE_CIVILIAN;
		uint8_t ArchetypeIdx = 0;
		uint8_t ColorSlot = 0;
		uint8_t Flags = AFLAG_NONE;
		int16_t HP = BASE_HP;
		int16_t MaxHP = BASE_HP;
		int32_t X = 0;				// Current lepton world coordinates.
		int32_t Y = 0;
		int32_t Z = 0;
		int32_t PrevX = 0;			// Previous sim tick coords (render interpolation only).
		int32_t PrevY = 0;
		int32_t PrevZ = 0;
		int16_t Vx = 0;				// Leptons per tick.
		int16_t Vy = 0;
		int16_t Vz = 0;
		int32_t GoalX = 0;
		int32_t GoalY = 0;
		int32_t ThreatX = 0;
		int32_t ThreatY = 0;
		int16_t FacingX = 256;		// Direction scaled by 256.
		int16_t FacingY = 0;
		uint16_t StateTicks = 0;
		uint16_t StateDuration = 0;
		uint16_t AgeTicks = 0;
		uint16_t LifeTicks = 450;
		uint16_t StrideAccum = 0;	// 0..65535 cyclic walk phase.
		int16_t KillerHouse = -1;
		int32_t ShelterBuildingID = -1;
		int32_t OwnerVehicleID = -1;
		uint32_t SeedU = 1u;
		// UrbanDirector / Stage 2B fields (serialized under SaveStamps::Urban_Director):
		CrowdSteer::WaypointRing Waypoints{};	// 4-waypoint lookahead ring (16 B coords, zero heap alloc).
		uint8_t PoiKind = CrowdSchedule::POI_NONE;
		uint8_t BoxedTicks = 0u;				// Blocked ticks inside GF_BASE_CORE (smooth fade at 60 ticks).
		uint8_t CrewEmphasis = 0u;				// 1 = active fire/patient triage DO_IDLE1 emphasis.
		int16_t GlanceCellX = -1;				// Directional glance target cell X (-1 = none).
		int16_t GlanceCellY = -1;				// Directional glance target cell Y (-1 = none).
	};

	struct SimShelter {
		int32_t BuildingID = -1;
		int32_t DoorX = 0;			// Sidewalk/curb arrival leptons.
		int32_t DoorY = 0;			// Sidewalk/curb arrival leptons.
		int32_t DoorOutX = 0;		// Facing-aware doorway threshold flush with wall (leptons).
		int32_t DoorOutY = 0;		// Facing-aware doorway threshold flush with wall (leptons).
		uint16_t HubWeight = 0;
		uint16_t Sheltered = 0;
		uint8_t Flags = SFLAG_NONE;
		uint8_t Zone = CrowdMath::UZONE_GENERAL;	// Derived from BuildingID (not serialized separately).
		uint8_t WardID = 0u;						// Derived from UrbanDirector::Query_Geofence (not serialized).
	};

	struct SimIncident {
		uint8_t Kind = INC_NONE;
		uint8_t Severity = 0;
		uint8_t Flags = 0u;			// UrbanDirectorMath::UrbanIncidentFlags (incl. UINC_AI_ACCIDENTAL, UINC_FATAL).
		int16_t InstigatorHouse = -1;
		int16_t AttackerRTTI = 0;	// Real RTTIType (C-06; serialized under SaveStamps::Urban_Director).
		int32_t AttackerID = -1;	// Real Fetch_ID() (C-06; serialized under SaveStamps::Urban_Director).
		int32_t X = 0;				// Leptons.
		int32_t Y = 0;				// Leptons.
		uint32_t Frame = 0;
	};

	struct HouseCollateral {
		uint16_t Killed = 0;
		uint16_t Injured = 0;
		uint16_t Squished = 0;
		uint16_t Visceroids = 0;
		uint16_t CollapseCasualties = 0;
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

	inline uint32_t Int_Sqrt(uint64_t v)
	{
		if (v == 0ull) {
			return 0u;
		}
		uint64_t x = v;
		uint64_t y = (x + 1ull) >> 1;
		while (y < x) {
			x = y;
			y = (x + v / x) >> 1;
		}
		return static_cast<uint32_t>(x);
	}

	inline int32_t Dist2D_Leptons(int32_t dx, int32_t dy)
	{
		uint64_t const d2 = static_cast<uint64_t>(static_cast<int64_t>(dx) * static_cast<int64_t>(dx))
			+ static_cast<uint64_t>(static_cast<int64_t>(dy) * static_cast<int64_t>(dy));
		return static_cast<int32_t>(Int_Sqrt(d2));
	}

	inline void Normalize_Dir256(int32_t dx, int32_t dy, int16_t & out_fx, int16_t & out_fy)
	{
		int32_t const dist = Dist2D_Leptons(dx, dy);
		if (dist <= 0) {
			out_fx = 256;
			out_fy = 0;
			return;
		}
		out_fx = static_cast<int16_t>(std::clamp((static_cast<int64_t>(dx) * 256ll) / dist, -256ll, 256ll));
		out_fy = static_cast<int16_t>(std::clamp((static_cast<int64_t>(dy) * 256ll) / dist, -256ll, 256ll));
	}

	/// <summary>
	/// Computes exact integer splash radius (leptons) for synced crowd damage.
	/// </summary>
	inline int32_t Blast_Radius_Leptons(int raw_strength, int spread_factor, int cell_spread_leptons, int armor_pct)
	{
		if (raw_strength <= 0 || armor_pct <= 0) {
			return 0;
		}
		int32_t r = 176;
		if (cell_spread_leptons > 0) {
			r = std::max(r, cell_spread_leptons + 64);
		} else {
			int const sf = std::clamp(spread_factor, 1, 10);
			r = std::max(r, 128 + sf * 40);
		}
		int32_t const scaled = static_cast<int32_t>((static_cast<int64_t>(r) * std::clamp(armor_pct, 25, 160)) / 100ll);
		return std::clamp(scaled, 140, 960);
	}

	/// <summary>
	/// Integer distance-falloff damage against an unarmored civilian (ARMOR_NONE).
	/// Returns 0 outside radius; returns full armor-adjusted damage inside core.
	/// </summary>
	inline int Compute_Blast_Damage(int32_t dist_leptons, int32_t radius_leptons, int raw_strength, int armor_pct)
	{
		if (raw_strength <= 0 || armor_pct <= 0 || radius_leptons <= 0 || dist_leptons > radius_leptons) {
			return 0;
		}
		int const eff = static_cast<int>((static_cast<int64_t>(raw_strength) * armor_pct) / 100ll);
		if (eff <= 0) {
			return 0;
		}
		int32_t const core = radius_leptons / 3;
		if (dist_leptons <= core) {
			return eff;
		}
		int32_t const span = std::max(1, radius_leptons - core);
		int32_t const rem = radius_leptons - dist_leptons;
		int const falloff = static_cast<int>((static_cast<int64_t>(eff) * rem) / span);
		return std::max(1, falloff);
	}

	inline SimDeath Classify_Death(int inf_death, int raw_strength, bool is_flame, bool is_electric, bool is_tib)
	{
		if (is_tib || inf_death >= 6) {
			return SDEATH_MELT;
		}
		if (is_electric || inf_death == 5) {
			return SDEATH_ZAP;
		}
		if (is_flame || inf_death == 4) {
			return SDEATH_BURN;
		}
		if (inf_death == 2 || inf_death == 3 || raw_strength >= 48) {
			return SDEATH_FLING;
		}
		return SDEATH_GUN;
	}

	/// <summary>
	/// Exact 64-bit integer squared distance from point P to line segment [A, B] in leptons^2.
	/// Used for deterministic Railgun and Sonic beam crowd hit detection.
	/// </summary>
	inline uint64_t Dist_Point_To_Segment_Sq(int32_t px, int32_t py, int32_t ax, int32_t ay, int32_t bx, int32_t by)
	{
		int64_t const abx = static_cast<int64_t>(bx) - static_cast<int64_t>(ax);
		int64_t const aby = static_cast<int64_t>(by) - static_cast<int64_t>(ay);
		int64_t const apx = static_cast<int64_t>(px) - static_cast<int64_t>(ax);
		int64_t const apy = static_cast<int64_t>(py) - static_cast<int64_t>(ay);
		int64_t const ab2 = abx * abx + aby * aby;
		if (ab2 <= 0) {
			return static_cast<uint64_t>(apx * apx + apy * apy);
		}
		int64_t const dot = apx * abx + apy * aby;
		if (dot <= 0) {
			return static_cast<uint64_t>(apx * apx + apy * apy);
		}
		if (dot >= ab2) {
			int64_t const bpx = static_cast<int64_t>(px) - static_cast<int64_t>(bx);
			int64_t const bpy = static_cast<int64_t>(py) - static_cast<int64_t>(by);
			return static_cast<uint64_t>(bpx * bpx + bpy * bpy);
		}
		// Closest point Q = A + (dot / ab2) * AB -> exact integer approx scaled safely.
		int64_t const qx = static_cast<int64_t>(ax) + (abx * dot) / ab2;
		int64_t const qy = static_cast<int64_t>(ay) + (aby * dot) / ab2;
		int64_t const dx = static_cast<int64_t>(px) - qx;
		int64_t const dy = static_cast<int64_t>(py) - qy;
		return static_cast<uint64_t>(dx * dx + dy * dy);
	}

	enum CrusherHit : uint8_t {
		CHIT_NONE = 0,
		CHIT_DODGE = 1,
		CHIT_SQUISH = 2
	};

	/// <summary>
	/// Pure integer crusher proximity evaluation: squish inside hull radius, lateral dodge ahead of nose.
	/// </summary>
	inline CrusherHit Check_Crusher_Hit(
		int32_t px, int32_t py,
		int32_t ux, int32_t uy,
		int16_t dir_x256, int16_t dir_y256,
		int32_t crush_r_leptons, int32_t dodge_r_leptons,
		int16_t & out_dodge_x256, int16_t & out_dodge_y256)
	{
		out_dodge_x256 = 0;
		out_dodge_y256 = 0;
		int32_t const dx = px - ux;
		int32_t const dy = py - uy;
		int32_t const dist = Dist2D_Leptons(dx, dy);
		if (dist <= crush_r_leptons) {
			return CHIT_SQUISH;
		}
		if (dist > dodge_r_leptons) {
			return CHIT_NONE;
		}
		int64_t const ahead = (static_cast<int64_t>(dx) * dir_x256 + static_cast<int64_t>(dy) * dir_y256) / 256ll;
		if (ahead < -48ll) {
			return CHIT_NONE;
		}
		int64_t const side = (static_cast<int64_t>(dx) * (-dir_y256) + static_cast<int64_t>(dy) * dir_x256) / 256ll;
		int32_t const sign = (side >= 0) ? 1 : -1;
		int32_t const lx = (-static_cast<int32_t>(dir_y256) * sign * 3 + static_cast<int32_t>(dir_x256)) / 4;
		int32_t const ly = (static_cast<int32_t>(dir_x256) * sign * 3 + static_cast<int32_t>(dir_y256)) / 4;
		Normalize_Dir256(lx, ly, out_dodge_x256, out_dodge_y256);
		return CHIT_DODGE;
	}

	/// <summary>
	/// Pure integer shelter score (higher is better): prefers nearby shelters away from threat and subway entrances.
	/// </summary>
	inline int32_t Score_Shelter_Int(
		int32_t px, int32_t py,
		int32_t tx, int32_t ty,
		int32_t sx, int32_t sy,
		uint16_t hub_weight,
		bool is_subway)
	{
		int32_t const dist = Dist2D_Leptons(sx - px, sy - py);
		if (dist > 14 * LEPTONS_PER_CELL) {
			return -100000;
		}
		int32_t score = 4000 - dist + static_cast<int32_t>(hub_weight) * 80 + (is_subway ? 600 : 0);
		int32_t const tdist = Dist2D_Leptons(px - tx, py - ty);
		if (tdist > 32 && dist > 32) {
			int64_t const dot = (static_cast<int64_t>(px - tx) * (sx - px) + static_cast<int64_t>(py - ty) * (sy - py));
			int64_t const denom = static_cast<int64_t>(tdist) * static_cast<int64_t>(dist);
			score += static_cast<int32_t>((dot * 1000ll) / std::max<int64_t>(denom, 1ll));
		}
		return score;
	}

	/// <summary>
	/// Deterministic synced civilian target cap across the map's urban districts.
	/// Returns 0 before/during ion storms, in heavy dust storms, or when Crowds=None.
	/// </summary>
	inline int Compute_Sim_Target_Cap(
		int urban_hub_count,
		bool is_urban_theater,
		int darkness_1024,
		int rain_1024,
		int dust_1024,
		bool ion_danger,
		CrowdMath::ModeOverride mode)
	{
		if (mode == CrowdMath::MODE_NONE || ion_danger || urban_hub_count <= 0 || dust_1024 > 560) {
			return 0;
		}
		int base = std::min(MAX_SIM_ACTORS, 12 + urban_hub_count * 4);
		if (is_urban_theater) {
			base = (base * 120) / 100;
		}
		if (mode == CrowdMath::MODE_SPARSE) {
			base = (base * 55) / 100;
		} else if (mode == CrowdMath::MODE_RICH) {
			base = (base * 125) / 100;
		}
		// Quiet nights drop to ~50% (65% in bright urban/Tokyo theaters).
		int const night_floor_pct = is_urban_theater ? 65 : 48;
		int const dark_clamped = std::clamp(darkness_1024, 0, 1024);
		int const night_pct = 100 - ((100 - night_floor_pct) * dark_clamped) / 1024;
		base = (base * night_pct) / 100;

		// Heavy rain trims open-street count while moderate rain keeps umbrella walkers active.
		if (rain_1024 > 500) {
			int const rain_trim = ((rain_1024 - 500) * 40) / 524;
			base = (base * (100 - rain_trim)) / 100;
		}
		if (dust_1024 > 200) {
			int const dust_trim = ((dust_1024 - 200) * 90) / 360;
			base = (base * std::max(0, 100 - dust_trim)) / 100;
		}
		return std::clamp(base, 0, MAX_SIM_ACTORS);
	}

	/// <summary>
	/// Steps one tick of a ballistic fling arc in integer leptons. Returns true on ground landing.
	/// </summary>
	inline bool Step_Fling_Arc(int32_t & x, int32_t & y, int32_t & z, int16_t vx, int16_t vy, int16_t & vz, int32_t ground_z)
	{
		x += vx;
		y += vy;
		z += vz;
		vz = static_cast<int16_t>(std::max<int32_t>(static_cast<int32_t>(vz) - GRAVITY_LEPTONS_PER_TICK2, -600));
		if (z <= ground_z) {
			z = ground_z;
			vz = 0;
			return true;
		}
		return false;
	}

	/// <summary>
	/// Base hit points by synced urban pedestrian role.
	/// </summary>
	inline int16_t Role_Max_HP(SimRole role)
	{
		return (role == SROLE_CIVILIAN) ? static_cast<int16_t>(BASE_HP) : static_cast<int16_t>(RESPONDER_CREW_HP);
	}

	/// <summary>
	/// Computes a deterministic flanking working post between a parked emergency vehicle and the incident edge.
	/// crew_index 0 stands to the left of the approach line; crew_index 1 stands to the right.
	/// </summary>
	inline void Compute_Crew_Post_Leptons(
		int32_t veh_x, int32_t veh_y,
		int32_t scene_x, int32_t scene_y,
		int crew_index,
		int32_t & out_x, int32_t & out_y)
	{
		int16_t fx = 256;
		int16_t fy = 0;
		Normalize_Dir256(scene_x - veh_x, scene_y - veh_y, fx, fy);
		int32_t const dist = Dist2D_Leptons(scene_x - veh_x, scene_y - veh_y);
		int32_t const advance = std::clamp(dist / 2, 160, 448);
		int32_t const side_sign = ((crew_index & 1) == 0) ? -1 : 1;
		int32_t const side_off = 144 + ((crew_index / 2) * 96);
		out_x = veh_x + (static_cast<int32_t>(fx) * advance) / 256 + (static_cast<int32_t>(-fy) * side_sign * side_off) / 256;
		out_y = veh_y + (static_cast<int32_t>(fy) * advance) / 256 + (static_cast<int32_t>(fx) * side_sign * side_off) / 256;
	}

	/// <summary>
	/// Lockstep diurnal + ScenarioOverrides DensityPercent scaled target cap.
	/// Strictly bounded to MAX_SIM_ACTORS = 96.
	/// </summary>
	inline int Compute_Sim_Target_Cap_Urban(
		int urban_hub_count,
		bool is_urban_theater,
		int hour_minutes,
		int darkness_1024,
		int rain_1024,
		int dust_1024,
		bool ion_danger,
		CrowdMath::ModeOverride mode,
		int density_percent_override = -1)
	{
		int base = Compute_Sim_Target_Cap(urban_hub_count, is_urban_theater, darkness_1024, rain_1024, dust_1024, ion_danger, mode);
		if (base <= 0) {
			return 0;
		}
		int const diurnal_pct = CrowdSchedule::Diurnal_Density_Percent(hour_minutes, is_urban_theater, true);
		base = (base * std::clamp(diurnal_pct, 60, 125)) / 100;
		if (density_percent_override >= 0) {
			base = (base * std::clamp(density_percent_override, 0, 127)) / 100;
		}
		return std::clamp(base, 0, MAX_SIM_ACTORS);
	}

	/// <summary>
	/// Ward-fair door ranking with ZERO player-unit proximity bias (Rule S3, replaces Is_Near_Players).
	/// Prefers doors with sheltered residents returning outdoors, higher hub weights, calmer local districts,
	/// and uncrowded surrounding sidewalks.
	/// </summary>
	constexpr int Door_Rank_Urban(bool has_sheltered, int people_about, uint16_t hub_weight, uint8_t district_alert_level)
	{
		if (district_alert_level >= 3u) {
			return -1000;
		}
		int const shelter_bonus = has_sheltered ? 40 : 0;
		int const hub_bonus = static_cast<int>(hub_weight) * 4;
		int const crowd_penalty = people_about * 12;
		int const alert_penalty = static_cast<int>(district_alert_level) * 35;
		return 100 + shelter_bonus + hub_bonus - crowd_penalty - alert_penalty;
	}

	/// <summary>
	/// Legacy pure formula retained only for backward unit-test compatibility; SimCrowd never calls Is_Near_Players.
	/// </summary>
	constexpr int Door_Rank(bool is_near_players, int people_about, bool is_sheltering)
	{
		return (is_near_players && people_about < 6 ? 2 : 0) + (is_sheltering ? 1 : 0);
	}

	inline uint32_t Mix_CRC(uint32_t h, uint32_t v)
	{
		h ^= v;
		h *= 16777619u;
		h ^= h >> 13;
		return h;
	}

	/// <summary>
	/// Deterministic lateral offset perpendicular to heading (fx, fy) in [-max_spread, +max_spread] leptons.
	/// </summary>
	inline void Compute_Lateral_Offset_Int(
		int16_t fx, int16_t fy,
		uint32_t seed_u,
		int32_t max_spread,
		int32_t & out_dx, int32_t & out_dy)
	{
		if (max_spread <= 0) {
			out_dx = 0;
			out_dy = 0;
			return;
		}
		int32_t const span = max_spread * 2 + 1;
		int32_t const lateral = static_cast<int32_t>(CrowdMath::Hash_U32(seed_u ^ 0x4C415431u) % static_cast<uint32_t>(span)) - max_spread;
		out_dx = (static_cast<int32_t>(-fy) * lateral) / 256;
		out_dy = (static_cast<int32_t>(fx) * lateral) / 256;
	}

	/// <summary>
	/// Deterministic 2-abreast x depth-row crosswalk wait stagger behind the curb.
	/// </summary>
	inline void Compute_Crosswalk_Queue_Offset_Int(
		int16_t fx, int16_t fy,
		uint32_t seed_u,
		int queue_rank,
		int32_t & out_dx, int32_t & out_dy)
	{
		int const rank = std::clamp(queue_rank, 0, 7);
		int32_t const lane_sign = (((rank + static_cast<int>(seed_u & 1u)) & 1) == 0) ? -1 : 1;
		int32_t const lateral = lane_sign * 48;
		int32_t const depth = (rank / 2) * 84;
		out_dx = (static_cast<int32_t>(-fy) * lateral - static_cast<int32_t>(fx) * depth) / 256;
		out_dy = (static_cast<int32_t>(fx) * lateral - static_cast<int32_t>(fy) * depth) / 256;
	}

	/// <summary>
	/// Pure-integer pairwise separation and oncoming tangential side-pass steering accumulation.
	/// </summary>
	inline void Accumulate_Actor_Avoidance_Int(
		int32_t ax, int32_t ay, int16_t afx, int16_t afy,
		int32_t bx, int32_t by, int16_t bfx, int16_t bfy,
		int32_t pass_sign,
		int32_t & steer_x, int32_t & steer_y)
	{
		int32_t const dx = ax - bx;
		int32_t const dy = ay - by;
		if (dx > AVOID_RADIUS_LEPTONS || dx < -AVOID_RADIUS_LEPTONS || dy > AVOID_RADIUS_LEPTONS || dy < -AVOID_RADIUS_LEPTONS) {
			return;
		}
		int32_t const dist = Dist2D_Leptons(dx, dy);
		if (dist >= AVOID_RADIUS_LEPTONS) {
			return;
		}
		int32_t const weight = AVOID_RADIUS_LEPTONS - dist;
		int16_t rx = 256;
		int16_t ry = 0;
		if (dist > 0) {
			Normalize_Dir256(dx, dy, rx, ry);
		} else {
			rx = static_cast<int16_t>(-afy * pass_sign);
			ry = static_cast<int16_t>(afx * pass_sign);
		}
		steer_x += (static_cast<int32_t>(rx) * weight * 3) / (AVOID_RADIUS_LEPTONS * 2);
		steer_y += (static_cast<int32_t>(ry) * weight * 3) / (AVOID_RADIUS_LEPTONS * 2);

		// Oncoming actors steer tangentially to the same side (keep-left/right pass bias) to avoid head-on deadlock.
		int64_t const face_dot = static_cast<int64_t>(afx) * static_cast<int64_t>(bfx)
			+ static_cast<int64_t>(afy) * static_cast<int64_t>(bfy);
		if (face_dot < -16384ll) {
			int32_t const tx = -static_cast<int32_t>(afy) * pass_sign;
			int32_t const ty = static_cast<int32_t>(afx) * pass_sign;
			steer_x += (tx * weight) / AVOID_RADIUS_LEPTONS;
			steer_y += (ty * weight) / AVOID_RADIUS_LEPTONS;
		}
	}

} // namespace SimCrowdMath
