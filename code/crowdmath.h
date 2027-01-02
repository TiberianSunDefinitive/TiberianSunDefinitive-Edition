/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>

/// <summary>
/// Presentation-only urban pedestrian crowd ecology, steering, shelter selection,
/// crosswalk signal checks, blast lethality, and crusher dodge/squish math.
/// Contains no engine dependencies or simulation state.
/// </summary>
namespace CrowdMath {

	constexpr int BLOCK_CELLS = 8;
	constexpr int MAX_PEDESTRIANS = 288;
	constexpr float TWO_PI = 6.283185307179586f;
	constexpr float PED_AVOID_RADIUS_CELLS = 0.70f;
	constexpr float MIN_PED_SEP_CELLS = 0.34f;
	constexpr float SIM_CROWD_SEP_CELLS = 0.36f;
	constexpr float SIDEWALK_LANE_SPREAD_CELLS = 0.28f;

	enum DensitySetting : uint8_t {
		DENSITY_OFF = 0,
		DENSITY_LOW = 1,
		DENSITY_STANDARD = 2,
		DENSITY_DENSE = 3
	};

	enum ModeOverride : uint8_t {
		MODE_AUTO = 0,
		MODE_NONE = 1,
		MODE_SPARSE = 2,
		MODE_RICH = 3
	};

	enum ActorState : uint8_t {
		STATE_CALM = 0,
		STATE_CROSSWALK_WAIT = 1,
		STATE_STARTLED = 2,
		STATE_FLEE = 3,
		STATE_SHELTERING = 4,
		STATE_DYING = 5,
		STATE_CORPSE = 6,
		STATE_IDLE = 7
	};

	enum class Gait : uint8_t { Ready, Walk, Run, Prone };

	constexpr Gait Pedestrian_Gait(ActorState state, bool civilian)
	{
		if (state == STATE_STARTLED) {
			return civilian ? Gait::Ready : Gait::Prone;
		}
		if (state == STATE_IDLE || state == STATE_CROSSWALK_WAIT) {
			return Gait::Ready;
		}
		return civilian && state == STATE_FLEE ? Gait::Run : Gait::Walk;
	}


	constexpr float Pedestrian_Speed(float base, bool fleeing, bool storm, bool rain)
	{
		if (fleeing) {
			return base * (storm ? 2.15f : 1.85f);
		}
		return base * (rain ? 0.96f : 0.80f);
	}

	constexpr float Pedestrian_Speed_Crosswalk(float base, bool fleeing, bool storm, bool rain, bool on_crosswalk)
	{
		float const spd = Pedestrian_Speed(base, fleeing, storm, rain);
		return (!fleeing && on_crosswalk) ? (spd * 1.15f) : spd;
	}

	/// <summary>
	/// Computes signed right-handed mesh-space head-glance angle (radians, clamped to [-0.65, +0.65])
	/// from world facing (facing_x, facing_y) toward target offset (target_dx, target_dy).
	/// World +Y points South while mesh yaw runs East (+X) toward North (-Y), so Y is negated
	/// to match Infantry3D::Draw_Passerby and SimCrowd::Submit_Sim_Sprite.
	/// </summary>
	inline float Compute_Glance_Rad(float facing_x, float facing_y, float target_dx, float target_dy)
	{
		float const face_a = std::atan2(-facing_y, facing_x);
		float const look_a = std::atan2(-target_dy, target_dx);
		float diff = look_a - face_a;
		while (diff > 3.14159265f) diff -= TWO_PI;
		while (diff < -3.14159265f) diff += TWO_PI;
		return std::clamp(diff, -0.65f, 0.65f);
	}

	/// <summary>
	/// Chamfered octagonal footprint distance test (L1 <= r + 1 && Linf <= r) matching UrbanGeofence,
	/// eliminating L-shaped AABB courtyard bleed in Tier-1 visual crowds.
	/// </summary>
	constexpr bool Point_In_Chamfer_Footprint(int cx, int cy, int min_x, int min_y, int max_x, int max_y, int radius)
	{
		int const dx = (cx < min_x) ? (min_x - cx) : ((cx > max_x) ? (cx - max_x) : 0);
		int const dy = (cy < min_y) ? (min_y - cy) : ((cy > max_y) ? (cy - max_y) : 0);
		return dx <= radius && dy <= radius && (dx + dy) <= (radius + 1);
	}


	struct WalkCycleState {
		double Cycles = 0.0;
		double LastRaw = 0.0;
		bool Active = false;
	};

	// Separates raw input phase tracking from accumulated walk cycles so resuming from stop starts
	// at 0.0 (no 1-frame foot teleport in SoldierFeet::Place), unwrapped GpuCrowds cycles never
	// modulo-wrap, and wrapped [0, 1) cycles advance smoothly across Δ in (0.5, 0.92) with a small
	// backward-jitter deadband (including when LastRaw == 0.0).
	inline double Walk_Cycles(WalkCycleState & state, double current, bool moving, bool anew, bool wrapped = true)
	{
		if (!std::isfinite(current)) {
			if (!moving) {
				state = WalkCycleState{};
				return 0.0;
			}
			return state.Cycles;
		}
		if (!moving) {
			state.Cycles = 0.0;
			state.LastRaw = current;
			state.Active = false;
			return 0.0;
		}
		if (anew || !state.Active) {
			state.Cycles = 0.0;
			state.LastRaw = current;
			state.Active = true;
			return 0.0;
		}
		constexpr double JITTER_DEADBAND = 0.08;
		double delta = current - state.LastRaw;
		if (wrapped) {
			delta -= std::floor(delta);
			if (delta > 1.0 - JITTER_DEADBAND) {
				// Tiny backward interpolation jitter: hold Cycles and LastRaw so bounce-back adds nothing.
				return state.Cycles;
			}
			state.Cycles += delta;
			state.LastRaw = current;
			return state.Cycles;
		}
		if (delta < 0.0) {
			if (delta >= -JITTER_DEADBAND) {
				return state.Cycles;
			}
			// Genuine counter reset on an unwrapped stream: re-baseline without reversing or stalling.
			state.LastRaw = current;
			return state.Cycles;
		}
		state.Cycles += delta;
		state.LastRaw = current;
		return state.Cycles;
	}


	enum DeathKind : uint8_t {
		DEATH_COLLAPSE = 0,
		DEATH_FLING = 1,
		DEATH_BURN = 2,
		DEATH_ZAP = 3,
		DEATH_MELT = 4,
		DEATH_SQUISH = 5
	};

	enum BlastOutcomeKind : uint8_t {
		BLAST_NONE = 0,
		BLAST_PANIC = 1,
		BLAST_KILL = 2
	};

	enum CrusherOutcomeKind : uint8_t {
		CRUSHER_NONE = 0,
		CRUSHER_DODGE = 1,
		CRUSHER_SQUISH = 2
	};

	/// <summary>
	/// Functional urban ward / building zone for matching Tokyo professions and civic roles
	/// to the surrounding architecture and municipal facilities.
	/// </summary>
	enum UrbanZone : uint8_t {
		UZONE_GENERAL = 0,		// Residential manshon, apato, townhouses, parks, shrines
		UZONE_CORPORATE = 1,	// Shinjuku/Marunouchi office towers, banks, ward offices, studios
		UZONE_TRANSIT = 2,		// Monorail/elevated rail stations, subway entrances, terminals
		UZONE_RETAIL = 3,		// 24h konbini, shotengai arcades, department stores, supermarkets
		UZONE_NIGHTLIFE = 4,	// Izakaya, ramen/yatai alleys, Kabukicho zakkyo towers, arcades
		UZONE_CAMPUS = 5,		// Schools, Akihabara electronics/hobby, Jimbocho bookshops
		UZONE_POSTAL = 6,		// Japan Post branches, urban parcel & logistics warehouses
		UZONE_INDUSTRIAL = 7,	// Tokyo Bay port freight, cranes, air-cargo, canal floodgates
		UZONE_UTILITY = 8,		// Power grid substations, sonic air-scrubbers, data relays, MRO hangars
		UZONE_POLICE = 9,		// Koban police boxes, GDI security checkpoints
		UZONE_FIRE = 10,		// Tokyo fire stations, airport ARFF crash-fire-rescue
		UZONE_MEDICAL = 11,		// Tokyo Metro hospitals, neighborhood & dental clinics
		UZONE_COUNT = 12
	};

	/// <summary>
	/// Canonical 13-role Tokyo civilian, civic-service, and emergency-responder persona table.
	/// </summary>
	enum TokyoPersona : uint8_t {
		TPERS_SALARYMAN = 0,		// TKCIV1 -- Sarariman (business suit & coat)
		TPERS_OFFICE_LADY = 1,		// TKCIV2 -- Ofisu Redi (tailored blazer & slacks)
		TPERS_RESIDENT = 2,			// TKCIV3 -- Everyday Tokyo casual resident
		TPERS_STUDENT = 3,			// TKCIV4 -- Gakusei (school blazer uniform)
		TPERS_SHOP_CLERK = 4,		// TKCIV5 -- Konbini & shotengai clerk
		TPERS_CHEF = 5,				// TKCIV6 -- Izakaya & ramen Taisho chef
		TPERS_STATION_STAFF = 6,	// TKCIV7 -- JR / Monorail / Metro Ekiin attendant
		TPERS_POSTAL = 7,			// TKPOST -- Japan Post Yubin carrier
		TPERS_CONSTRUCTION = 8,		// TKCSTR -- Koji Genba hard-hat construction crew
		TPERS_MAINTENANCE = 9,		// TKMANT -- Hozen rail, power & utility technician
		TPERS_FIREFIGHTER = 10,		// TKFIRE -- Tokyo Shobocho turnout firefighter
		TPERS_POLICE = 11,			// TKPOLC -- Keishicho Koban patrol officer
		TPERS_PARAMEDIC = 12,		// TKPARA -- Kyukyutai EMS paramedic
		TPERS_COUNT = 13
	};

	struct WardBlock {
		uint16_t Walkable = 0;
		uint16_t Sidewalk = 0;
		uint16_t Road = 0;
		uint16_t HubScore = 0;
		uint16_t CommercialScore = 0;
		uint16_t ShelterCount = 0;
		uint16_t Tiberium = 0;
		uint16_t Contamination = 0;
		uint16_t ActiveFires = 0;
		uint16_t ShelteredPeople = 0;
		uint8_t DominantZone = UZONE_GENERAL;
		float Heat = 0.0f;
		float AllClearTimer = 120.0f;
		uint32_t Stamp = 0;
	};

	struct EnvironmentState {
		int Env = 2;						// Atmosphere::Env (2 = Temperate).
		bool IsSnowTheater = false;
		bool IsUrbanTheater = false;		// True for Tokyo / dense city theater.
		bool IsMutated = false;
		float Hour = 12.0f;					// 0..24.
		float Moon = 0.0f;					// 0 day .. 1 night.
		float Rain = 0.0f;					// 0..1.
		float Snow = 0.0f;					// 0..1.
		float Dust = 0.0f;					// 0..1.
		float WindStorm = 0.0f;				// 0..1.
		float IonLevel = 0.0f;				// 0..1.
		bool IonActive = false;
		bool IonWarning = false;
		float Zoom = 1.0f;
		bool ReduceFlashes = false;
		DensitySetting Density = DENSITY_STANDARD;
		ModeOverride Mode = MODE_AUTO;
	};

	struct BlastOutcome {
		BlastOutcomeKind Kind = BLAST_NONE;
		float DirX = 0.0f;
		float DirY = 0.0f;
		float Impulse = 0.0f;
	};

	struct CrusherOutcome {
		CrusherOutcomeKind Kind = CRUSHER_NONE;
		float DodgeX = 0.0f;
		float DodgeY = 0.0f;
	};

	inline bool Str_Eq_NoCase(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return false;
		}
		while (*a != '\0' && *b != '\0') {
			unsigned char const ca = static_cast<unsigned char>(*a++);
			unsigned char const cb = static_cast<unsigned char>(*b++);
			if (std::tolower(ca) != std::tolower(cb)) {
				return false;
			}
		}
		return *a == *b;
	}

	inline bool Starts_With_NoCase(char const * text, char const * prefix)
	{
		if (text == nullptr || prefix == nullptr) {
			return false;
		}
		while (*prefix != '\0') {
			if (*text == '\0') {
				return false;
			}
			unsigned char const ca = static_cast<unsigned char>(*text++);
			unsigned char const cb = static_cast<unsigned char>(*prefix++);
			if (std::tolower(ca) != std::tolower(cb)) {
				return false;
			}
		}
		return true;
	}

	inline ModeOverride Mode_From_Name(char const * name)
	{
		if (Str_Eq_NoCase(name, "None") || Str_Eq_NoCase(name, "Off") || Str_Eq_NoCase(name, "No")) {
			return MODE_NONE;
		}
		if (Str_Eq_NoCase(name, "Sparse") || Str_Eq_NoCase(name, "Low")) {
			return MODE_SPARSE;
		}
		if (Str_Eq_NoCase(name, "Rich") || Str_Eq_NoCase(name, "High") || Str_Eq_NoCase(name, "Dense") || Str_Eq_NoCase(name, "Full")) {
			return MODE_RICH;
		}
		return MODE_AUTO;
	}

	inline DensitySetting Density_From_Name(char const * name)
	{
		if (Str_Eq_NoCase(name, "Off") || Str_Eq_NoCase(name, "None") || Str_Eq_NoCase(name, "0")) {
			return DENSITY_OFF;
		}
		if (Str_Eq_NoCase(name, "Low") || Str_Eq_NoCase(name, "Sparse") || Str_Eq_NoCase(name, "1")) {
			return DENSITY_LOW;
		}
		if (Str_Eq_NoCase(name, "Dense") || Str_Eq_NoCase(name, "High") || Str_Eq_NoCase(name, "3")) {
			return DENSITY_DENSE;
		}
		return DENSITY_STANDARD;
	}

	inline char const * Density_Name(int setting)
	{
		switch (std::clamp(setting, 0, 3)) {
			case DENSITY_OFF: return "Off";
			case DENSITY_LOW: return "Low";
			case DENSITY_DENSE: return "Dense";
			case DENSITY_STANDARD:
			default:
				return "Standard";
		}
	}

	inline uint32_t Hash_U32(uint32_t x)
	{
		x ^= x >> 16;
		x *= 0x7FEB352Du;
		x ^= x >> 15;
		x *= 0x846CA68Bu;
		x ^= x >> 16;
		return x;
	}

	inline float Hash_Float(uint32_t x)
	{
		return static_cast<float>(Hash_U32(x) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
	}

	inline float Smoothstep(float e0, float e1, float x)
	{
		if (e1 <= e0) {
			return x >= e1 ? 1.0f : 0.0f;
		}
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}


	inline float Stride_Radians_Per_Second(float speed, bool fleeing, uint32_t id = 0u)
	{
		float const stride = fleeing ? 0.58f * (0.991f + 0.018f * Hash_Float(id ^ 0x52554E31u)) : 0.54f;
		return TWO_PI * speed / stride;
	}


	enum class Idle { Ready, First, Second };

	inline Idle Idle_Clip(uint32_t id, double seconds, int first, int second, float & progress)
	{
		progress = -1.0f;
		if ((first <= 1 && second <= 1) || !std::isfinite(seconds) || seconds < 0.0) return Idle::Ready;
		double const period = 5.5 + 4.0 * Hash_Float(id ^ 0x49444C45u);
		double const time = seconds + period * Hash_Float(id ^ 0x46494447u);
		double const cycles = std::floor(time / period);
		uint32_t const cycle = static_cast<uint32_t>(std::fmod(cycles, 4294967296.0));
		bool const use_first = second <= 1 || (first > 1 && ((cycle ^ id) & 1u) == 0u);
		double const phase = (time - cycles * period) * 15.0 / (use_first ? first : second);
		if (phase < 0.0 || phase >= 1.0) return Idle::Ready;
		progress = float(phase);
		return use_first ? Idle::First : Idle::Second;
	}


	inline double Glance(uint32_t id, double seconds)
	{
		if (!std::isfinite(seconds) || seconds < 0.0) return 0.0;
		double const period = 3.5 + 3.5 * Hash_Float(id ^ 0x4C4F4F4Bu);
		double const time = seconds + period * Hash_Float(id ^ 0x474C414Eu);
		double const cycles = std::floor(time / period);
		uint32_t const cycle = static_cast<uint32_t>(std::fmod(cycles, 4294967296.0));
		float const at = float(time - cycles * period);
		float const turn = Smoothstep(0.0f, 0.25f, at) * (1.0f - Smoothstep(0.6f, 1.0f, at));
		return ((cycle ^ id) & 1u) ? -0.48 * turn : 0.48 * turn;
	}


	// The draw copy waits at the curb, then recovers its distance and stride phase together.
	struct CrosswalkStart {
		uint32_t ID = 0;
		double LastWait = -1.0;
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
		double Stride = 0.0;

		double Share(uint32_t id, double now, bool walking)
		{
			if (LastWait < 0.0) return 1.0;
			double const elapsed = now - LastWait;
			double const delay = (Hash_U32(id ^ 0x43555242u) % 221u) * 0.001;
			if (!walking || ID != id || elapsed < 0.0 || elapsed >= delay + 0.44) {
				LastWait = -1.0;
				return 1.0;
			}
			if (elapsed <= delay) return 0.0;
			return 1.0 - delay * (1.0 - Smoothstep(0.0f, 0.44f, float(elapsed - delay))) / elapsed;
		}

		// Stride_Cycles adds the interpolated part after this correction. A rain walk covers less than one turn in 660 game ms.
		uint16_t Drawn_Stride(uint16_t current, double step, double alpha, double share) const
		{
			uint16_t const advanced = uint16_t(current - uint16_t(Stride));
			double const covered = std::max(0.0, advanced - (1.0 - alpha) * step);
			return uint16_t(current - std::lround((1.0 - share) * covered));
		}
	};


	inline int Target_Cap(DensitySetting density, ModeOverride mode)
	{
		if (density == DENSITY_OFF || mode == MODE_NONE) {
			return 0;
		}
		int base = 160;
		switch (density) {
			case DENSITY_LOW: base = 72; break;
			case DENSITY_STANDARD: base = 160; break;
			case DENSITY_DENSE: base = 264; break;
			default: base = 0; break;
		}
		if (mode == MODE_SPARSE) {
			base = (base * 55) / 100;
		} else if (mode == MODE_RICH) {
			base = (base * 125) / 100;
		}
		return std::clamp(base, 0, MAX_PEDESTRIANS);
	}

	inline bool Is_Ion_Danger(EnvironmentState const & env)
	{
		return env.IonActive || env.IonWarning || env.IonLevel > 0.02f;
	}

	inline bool Should_Carry_Umbrella(EnvironmentState const & env, float seed)
	{
		if (Is_Ion_Danger(env)) {
			return false;
		}
		if (env.IsSnowTheater || env.Snow > 0.25f) {
			return env.Snow > 0.35f && seed < 0.25f;
		}
		// ~70% carry an umbrella with a staggered per-seed onset band [0.10 .. 0.28] (~100..279/1024).
		if (seed < 0.0f || seed >= 0.70f) {
			return false;
		}
		float const onset = 0.09765625f + (seed / 0.70f) * 0.17578125f;
		return env.Rain >= onset;
	}

	inline bool Should_Carry_Umbrella_Seeded(EnvironmentState const & env, uint32_t seed_u)
	{
		if (Is_Ion_Danger(env)) {
			return false;
		}
		int const rain_1024 = std::clamp(static_cast<int>(env.Rain * 1024.0f + 0.5f), 0, 1024);
		int const snow_1024 = std::clamp(static_cast<int>(env.Snow * 1024.0f + 0.5f), 0, 1024);
		int const owner_roll = static_cast<int>(Hash_U32(seed_u ^ 0xA1B2C3D4u) % 100u);
		if (env.IsSnowTheater || snow_1024 > 256) {
			return snow_1024 > 360 && owner_roll < 25;
		}
		if (owner_roll >= 70) {
			return false;
		}
		int const threshold = 100 + static_cast<int>(Hash_U32(seed_u ^ 0x554D4231u) % 180u);
		return rain_1024 >= threshold;
	}

	inline float Activity_Multiplier(EnvironmentState const & env, float commercial_share)
	{
		if (env.Density == DENSITY_OFF || env.Mode == MODE_NONE) {
			return 0.0f;
		}
		if (Is_Ion_Danger(env)) {
			return 0.0f;
		}
		if (env.Dust > 0.55f) {
			return 0.0f;
		}

		float base = env.IsUrbanTheater ? 1.20f : 0.90f;
		if (env.IsMutated || env.Env == 4) {
			base *= 0.20f;
		}

		// Morning and evening commuter peaks.
		float rush = 1.0f;
		if (env.Hour >= 6.8f && env.Hour <= 9.6f) {
			float const d = std::fabs(env.Hour - 8.2f) / 1.4f;
			rush += 0.20f * (1.0f - std::clamp(d, 0.0f, 1.0f));
		} else if (env.Hour >= 16.5f && env.Hour <= 20.5f) {
			float const d = std::fabs(env.Hour - 18.3f) / 2.0f;
			rush += 0.22f * (1.0f - std::clamp(d, 0.0f, 1.0f));
		}

		// Quiet residential nights vs. bright commercial/neon districts.
		float const comm = std::clamp(commercial_share, 0.0f, 1.0f);
		float const night_floor = env.IsUrbanTheater ? (0.32f + 0.52f * comm) : (0.18f + 0.38f * comm);
		float const night_scale = 1.0f - (1.0f - night_floor) * Smoothstep(0.25f, 0.85f, env.Moon);

		// Light rain brings out umbrellas; heavy typhoon squalls/blizzards send people indoors.
		float weather = 1.0f;
		if (env.Rain > 0.45f) {
			weather *= 1.0f - 0.52f * Smoothstep(0.45f, 0.90f, env.Rain);
		}
		if (env.WindStorm > 0.40f) {
			weather *= 1.0f - 0.55f * Smoothstep(0.40f, 0.90f, env.WindStorm);
		}
		if (env.Snow > 0.35f) {
			weather *= 1.0f - 0.48f * Smoothstep(0.35f, 0.85f, env.Snow);
		}
		if (env.Dust > 0.18f) {
			weather *= 1.0f - Smoothstep(0.18f, 0.55f, env.Dust);
		}

		return std::clamp(base * rush * night_scale * weather, 0.0f, 1.45f);
	}

	// Returns hub pedestrian attraction score (0..10) and commercial/nightlife flag for a building INI name.
	inline uint16_t Building_Hub_Score(char const * ini_name, bool can_be_occupied, bool is_tech, bool & is_commercial, bool & is_subway)
	{
		is_commercial = false;
		is_subway = false;
		if (is_tech || ini_name == nullptr || !*ini_name || Starts_With_NoCase(ini_name, "ABAN")
			|| Starts_With_NoCase(ini_name, "PT") || Starts_With_NoCase(ini_name, "RUIN")
			|| Starts_With_NoCase(ini_name, "TKPLZ1") || Str_Eq_NoCase(ini_name, "CITY19")) {
			return 0u;
		}
		if (Starts_With_NoCase(ini_name, "CA00")) {
			return ini_name[4] == '0' && ini_name[5] >= '1' && ini_name[5] <= '6' ? 3u : 0u;
		}

		// Tokyo transit & high-footfall Blue Zone landmarks.
		if (Starts_With_NoCase(ini_name, "TKSUBW")) {
			is_commercial = true;
			is_subway = true;
			return 10u;
		}
		if (Starts_With_NoCase(ini_name, "TKTERM")) {
			is_commercial = true;
			return 10u;
		}
		if (Starts_With_NoCase(ini_name, "TKSTN") || Starts_With_NoCase(ini_name, "JPSTNG")) {
			is_commercial = true;
			return 9u;
		}
		if (Starts_With_NoCase(ini_name, "TKCONC")) {
			is_commercial = true;
			return 8u;
		}
		if (Starts_With_NoCase(ini_name, "TKMIC1")
			|| Starts_With_NoCase(ini_name, "TKMIC2")
			|| Starts_With_NoCase(ini_name, "TKMIC3")) {
			is_commercial = true;
			return 5u;
		}
		if (Starts_With_NoCase(ini_name, "TKARC") || Starts_With_NoCase(ini_name, "TKPLZ")
			|| Starts_With_NoCase(ini_name, "TKDPT") || Starts_With_NoCase(ini_name, "TKZAK")
			|| Starts_With_NoCase(ini_name, "TKAKI") || Starts_With_NoCase(ini_name, "TKKNB")
			|| Starts_With_NoCase(ini_name, "TKIZK") || Starts_With_NoCase(ini_name, "TKSHP")
			|| Starts_With_NoCase(ini_name, "TKCINE") || Starts_With_NoCase(ini_name, "TKSUPR")
			|| Starts_With_NoCase(ini_name, "TKHTL")) {
			is_commercial = true;
			return 7u;
		}
		if (Starts_With_NoCase(ini_name, "TKCRP") || Starts_With_NoCase(ini_name, "TKOFC")
			|| Starts_With_NoCase(ini_name, "TKBANK") || Starts_With_NoCase(ini_name, "TKWARD")
			|| Starts_With_NoCase(ini_name, "TKSCHL") || Starts_With_NoCase(ini_name, "TKHOSP")
			|| Starts_With_NoCase(ini_name, "TKCLIN") || Starts_With_NoCase(ini_name, "TKKOBN")
			|| Starts_With_NoCase(ini_name, "TKFIRE") || Starts_With_NoCase(ini_name, "TKPOST")
			|| Starts_With_NoCase(ini_name, "TKPRK")) {
			is_commercial = Starts_With_NoCase(ini_name, "TKCRP") || Starts_With_NoCase(ini_name, "TKOFC");
			return 6u;
		}
		if (Starts_With_NoCase(ini_name, "TKMNS") || Starts_With_NoCase(ini_name, "TKDANC")
			|| Starts_With_NoCase(ini_name, "TKAPR") || Starts_With_NoCase(ini_name, "TKHOS")
			|| Starts_With_NoCase(ini_name, "TKSHT") || Starts_With_NoCase(ini_name, "TKPEN")
			|| Starts_With_NoCase(ini_name, "TKSENT") || Starts_With_NoCase(ini_name, "TKSHRN")
			|| Starts_With_NoCase(ini_name, "TKTMPL") || Starts_With_NoCase(ini_name, "TKMEDI")
			|| Starts_With_NoCase(ini_name, "TKATRM") || Starts_With_NoCase(ini_name, "TKPFRY")) {
			return 4u;
		}

		// Stock civilian buildings.
		if (Starts_With_NoCase(ini_name, "CITY")) {
			is_commercial = true;
			return 5u;
		}
		if (Starts_With_NoCase(ini_name, "CAHOSP")) {
			return 3u;
		}
		return can_be_occupied && Starts_With_NoCase(ini_name, "CIV") ? 2u : 0u;
	}

	inline bool Block_Is_Urban_Viable(WardBlock const & blk)
	{
		if (blk.Walkable < 2u) {
			return false;
		}
		if (blk.Contamination > 2u || blk.Tiberium > 4u) {
			return false;
		}
		return blk.HubScore > 0u && blk.ShelterCount > 0u;
	}

	inline float Block_Spawn_Weight(WardBlock const & blk, EnvironmentState const & env)
	{
		if (!Block_Is_Urban_Viable(blk)) {
			return 0.0f;
		}
		if (blk.Heat >= 0.30f || blk.ActiveFires > 0u) {
			return 0.0f;
		}
		float const recovery = Smoothstep(20.0f, 65.0f, blk.AllClearTimer);
		float const comm_share = blk.HubScore > 0u
			? std::clamp(static_cast<float>(blk.CommercialScore) / static_cast<float>(blk.HubScore), 0.0f, 1.0f)
			: 0.0f;
		float const activity = Activity_Multiplier(env, comm_share);
		if (activity <= 0.01f) {
			return 0.0f;
		}
		float const hub = 0.6f + 0.25f * static_cast<float>(std::min<uint16_t>(blk.HubScore, 24u));
		float const walk = std::min(1.8f, static_cast<float>(blk.Walkable) / 14.0f);
		float const shelter_bonus = blk.ShelteredPeople > 0u ? 1.35f : 1.0f;
		return hub * walk * activity * (0.25f + 0.75f * recovery) * shelter_bonus;
	}

	inline void Apply_Disturbance(
		WardBlock * grid,
		int gw,
		int gh,
		int x0,
		int y0,
		int block_cells,
		float cell_x,
		float cell_y,
		float radius_cells,
		float strength)
	{
		if (grid == nullptr || gw <= 0 || gh <= 0 || block_cells <= 0 || radius_cells <= 0.0f || strength <= 0.0f) {
			return;
		}
		int const min_bx = std::max(0, static_cast<int>(std::floor((cell_x - radius_cells - static_cast<float>(x0)) / static_cast<float>(block_cells))));
		int const max_bx = std::min(gw - 1, static_cast<int>(std::floor((cell_x + radius_cells - static_cast<float>(x0)) / static_cast<float>(block_cells))));
		int const min_by = std::max(0, static_cast<int>(std::floor((cell_y - radius_cells - static_cast<float>(y0)) / static_cast<float>(block_cells))));
		int const max_by = std::min(gh - 1, static_cast<int>(std::floor((cell_y + radius_cells - static_cast<float>(y0)) / static_cast<float>(block_cells))));
		float const inv_r = 1.0f / radius_cells;

		for (int by = min_by; by <= max_by; ++by) {
			for (int bx = min_bx; bx <= max_bx; ++bx) {
				float const bcx = static_cast<float>(x0 + bx * block_cells) + static_cast<float>(block_cells) * 0.5f;
				float const bcy = static_cast<float>(y0 + by * block_cells) + static_cast<float>(block_cells) * 0.5f;
				float const dist = std::hypot(bcx - cell_x, bcy - cell_y);
				if (dist > radius_cells + static_cast<float>(block_cells) * 0.5f) {
					continue;
				}
				float const falloff = 1.0f - std::clamp(dist * inv_r, 0.0f, 1.0f);
				WardBlock & blk = grid[by * gw + bx];
				float const added = strength * std::max(0.25f, falloff);
				blk.Heat = std::clamp(blk.Heat + added, 0.0f, 1.0f);
				if (added >= 0.15f) {
					blk.AllClearTimer = 0.0f;
				}
			}
		}
	}

	inline void Decay_Heat(WardBlock * grid, int count, float dt_s)
	{
		if (grid == nullptr || count <= 0 || dt_s <= 0.0f) {
			return;
		}
		float const heat_decay = dt_s / 38.0f;
		for (int i = 0; i < count; ++i) {
			WardBlock & blk = grid[i];
			if (blk.Heat > 0.0f) {
				blk.Heat = std::max(0.0f, blk.Heat - heat_decay);
			}
			if (blk.Heat <= 0.05f && blk.ActiveFires == 0u) {
				blk.AllClearTimer = std::min(blk.AllClearTimer + dt_s, 300.0f);
			}
		}
	}

	inline DeathKind Death_Kind_From_Warhead(
		int inf_death,
		int damage,
		bool is_flame,
		bool is_electric,
		bool is_tiberium_or_chem)
	{
		if (is_flame || inf_death == 4) {
			return DEATH_BURN;
		}
		if (is_electric || inf_death == 5) {
			return DEATH_ZAP;
		}
		if (is_tiberium_or_chem || inf_death >= 6) {
			return DEATH_MELT;
		}
		if (inf_death == 2 || inf_death == 3 || damage >= 65) {
			return DEATH_FLING;
		}
		return DEATH_COLLAPSE;
	}

	inline float Blast_Lethal_Radius(int damage, int spread_factor, float cell_spread, float armor_none_mod)
	{
		float const eff = static_cast<float>(std::max(0, damage)) * std::clamp(armor_none_mod, 0.0f, 4.0f);
		if (eff < 6.0f) {
			return 0.0f;
		}
		if (cell_spread > 0.05f) {
			return std::clamp(cell_spread * (0.65f + 0.35f * Smoothstep(15.0f, 90.0f, eff)), 0.55f, 4.2f);
		}
		float const sf = static_cast<float>(std::clamp(spread_factor, 1, 16));
		float const base = 0.42f + 0.16f * sf + 0.010f * std::min(eff, 160.0f);
		return std::clamp(base, 0.48f, 3.6f);
	}

	inline BlastOutcome Evaluate_Blast(
		float ped_x,
		float ped_y,
		float blast_x,
		float blast_y,
		float lethal_radius,
		float panic_radius,
		float seed)
	{
		BlastOutcome out;
		float const dx = ped_x - blast_x;
		float const dy = ped_y - blast_y;
		float const dist = std::hypot(dx, dy);
		if (dist > panic_radius) {
			return out;
		}
		if (dist > 1.0e-3f) {
			out.DirX = dx / dist;
			out.DirY = dy / dist;
		} else {
			float const ang = seed * TWO_PI;
			out.DirX = std::cos(ang);
			out.DirY = std::sin(ang);
		}
		if (lethal_radius > 0.0f && dist <= lethal_radius) {
			// Guaranteed kill in inner core, tapering probabilistically at outer fringe.
			float const edge = dist / lethal_radius;
			float const survive_prob = (edge > 0.70f) ? ((edge - 0.70f) / 0.30f) * 0.45f : 0.0f;
			if (seed >= survive_prob) {
				out.Kind = BLAST_KILL;
				out.Impulse = std::clamp(1.15f - 0.75f * edge, 0.25f, 1.0f);
				return out;
			}
		}
		out.Kind = BLAST_PANIC;
		out.Impulse = std::clamp(1.0f - dist / std::max(panic_radius, 0.1f), 0.1f, 1.0f);
		return out;
	}

	inline CrusherOutcome Evaluate_Crusher(
		float ped_x,
		float ped_y,
		float unit_x,
		float unit_y,
		float unit_vx,
		float unit_vy,
		float crush_radius,
		float dodge_radius)
	{
		CrusherOutcome out;
		float const dx = ped_x - unit_x;
		float const dy = ped_y - unit_y;
		float const dist = std::hypot(dx, dy);
		if (dist > dodge_radius) {
			return out;
		}
		if (dist <= crush_radius) {
			out.Kind = CRUSHER_SQUISH;
			return out;
		}
		float const vlen = std::hypot(unit_vx, unit_vy);
		if (vlen < 0.05f) {
			return out;
		}
		float const fx = unit_vx / vlen;
		float const fy = unit_vy / vlen;
		// Only dodge when the crusher is closing on the pedestrian (ahead or beside).
		float const ahead = dx * fx + dy * fy;
		if (ahead < -0.25f) {
			return out;
		}
		float const side = dx * (-fy) + dy * fx;
		float const sign = (side >= 0.0f) ? 1.0f : -1.0f;
		// Blend perpendicular curb dive with slight forward/outward push.
		float rx = -fy * sign * 0.85f + fx * 0.25f;
		float ry = fx * sign * 0.85f + fy * 0.25f;
		float const rlen = std::max(std::hypot(rx, ry), 1.0e-3f);
		out.Kind = CRUSHER_DODGE;
		out.DodgeX = rx / rlen;
		out.DodgeY = ry / rlen;
		return out;
	}

	// Higher score is a better hiding doorway: closer to pedestrian, moving away from threat, subway bonus.
	inline float Score_Shelter(
		float ped_x,
		float ped_y,
		float threat_x,
		float threat_y,
		float shelter_x,
		float shelter_y,
		float shelter_weight,
		bool is_subway)
	{
		float const d_ped = std::hypot(shelter_x - ped_x, shelter_y - ped_y);
		if (d_ped > 14.0f) {
			return -1000.0f;
		}
		float const d_threat_ped = std::hypot(ped_x - threat_x, ped_y - threat_y);
		float const d_threat_sh = std::hypot(shelter_x - threat_x, shelter_y - threat_y);
		// Penalize running directly toward an active threat.
		float const away_bonus = std::clamp(d_threat_sh - d_threat_ped, -6.0f, 6.0f) * 0.65f;
		float const subway_bonus = is_subway ? 2.6f : 0.0f;
		return 12.0f - d_ped * 1.05f + away_bonus + std::min(shelter_weight, 4.0f) * 0.45f + subway_bonus;
	}

	// Deterministic muted urban autumn wardrobe & rain umbrella palette (no neon clown colours).
	inline void Outfit_Colors(
		uint32_t seed_u,
		bool urban_tokyo,
		float & coat_r,
		float & coat_g,
		float & coat_b,
		float & umb_r,
		float & umb_g,
		float & umb_b)
	{
		struct Rgb { float r, g, b; };
		static constexpr Rgb TOKYO_COATS[8] = {
			{ 0.16f, 0.18f, 0.22f },	// Charcoal suit
			{ 0.14f, 0.19f, 0.28f },	// Navy commuter coat
			{ 0.48f, 0.39f, 0.29f },	// Camel trench coat
			{ 0.25f, 0.26f, 0.28f },	// Slate business jacket
			{ 0.44f, 0.21f, 0.20f },	// Muted autumn burgundy
			{ 0.24f, 0.29f, 0.23f },	// Dark olive parka
			{ 0.62f, 0.60f, 0.56f },	// Off-white office shirt/blouse
			{ 0.31f, 0.24f, 0.20f }		// Espresso wool coat
		};
		static constexpr Rgb TOWN_COATS[8] = {
			{ 0.22f, 0.26f, 0.32f },
			{ 0.36f, 0.32f, 0.26f },
			{ 0.26f, 0.31f, 0.24f },
			{ 0.45f, 0.26f, 0.22f },
			{ 0.28f, 0.28f, 0.30f },
			{ 0.52f, 0.46f, 0.36f },
			{ 0.20f, 0.22f, 0.24f },
			{ 0.38f, 0.30f, 0.24f }
		};
		static constexpr Rgb UMBRELLAS[6] = {
			{ 0.78f, 0.81f, 0.84f },	// Classic Tokyo clear-vinyl umbrella
			{ 0.74f, 0.77f, 0.81f },	// Frosted clear vinyl
			{ 0.16f, 0.21f, 0.31f },	// Deep navy
			{ 0.22f, 0.23f, 0.25f },	// Charcoal
			{ 0.50f, 0.19f, 0.19f },	// Muted crimson
			{ 0.23f, 0.31f, 0.25f }		// Forest green
		};

		uint32_t const h1 = Hash_U32(seed_u ^ 0x43525744u);
		uint32_t const h2 = Hash_U32(seed_u ^ 0x554D4252u);
		Rgb const & c = urban_tokyo ? TOKYO_COATS[h1 & 7u] : TOWN_COATS[h1 & 7u];
		float const var = 0.90f + 0.20f * Hash_Float(h1 >> 3);
		coat_r = std::clamp(c.r * var, 0.05f, 0.92f);
		coat_g = std::clamp(c.g * var, 0.05f, 0.92f);
		coat_b = std::clamp(c.b * var, 0.05f, 0.92f);

		Rgb const & u = UMBRELLAS[h2 % 6u];
		umb_r = u.r;
		umb_g = u.g;
		umb_b = u.b;
	}

	inline float Crowd_Alpha(float fade_in, float shroud_fade, float zoom)
	{
		if (shroud_fade <= 0.0f || fade_in <= 0.0f) {
			return 0.0f;
		}
		float const zoom_scale = 0.55f + 0.45f * Smoothstep(0.45f, 1.05f, zoom);
		return std::clamp(fade_in * shroud_fade * zoom_scale, 0.0f, 1.0f);
	}

	// Mode 3 accessory shader selector (fs_cfx.sc p3):
	//   3.0 = burning flame overlay, 0.0 = HD 3D ray-cast umbrella, 1.0 = classic 8-bit 1x pixel-art umbrella.
	inline float Accessory_Style_Param(bool want_burn, bool hd_sprite)
	{
		if (want_burn) {
			return 3.0f;
		}
		return hd_sprite ? 0.0f : 1.0f;
	}

	inline char const * Tokyo_Persona_Ini_Name(TokyoPersona p)
	{
		switch (p) {
			case TPERS_SALARYMAN: return "TKCIV1";
			case TPERS_OFFICE_LADY: return "TKCIV2";
			case TPERS_RESIDENT: return "TKCIV3";
			case TPERS_STUDENT: return "TKCIV4";
			case TPERS_SHOP_CLERK: return "TKCIV5";
			case TPERS_CHEF: return "TKCIV6";
			case TPERS_STATION_STAFF: return "TKCIV7";
			case TPERS_POSTAL: return "TKPOST";
			case TPERS_CONSTRUCTION: return "TKCSTR";
			case TPERS_MAINTENANCE: return "TKMANT";
			case TPERS_FIREFIGHTER: return "TKFIRE";
			case TPERS_POLICE: return "TKPOLC";
			case TPERS_PARAMEDIC: return "TKPARA";
			default: return "TKCIV1";
		}
	}

	inline char const * Tokyo_Persona_Label(TokyoPersona p)
	{
		switch (p) {
			case TPERS_SALARYMAN: return "Salaryman";
			case TPERS_OFFICE_LADY: return "Office Commuter";
			case TPERS_RESIDENT: return "Tokyo Resident";
			case TPERS_STUDENT: return "Student";
			case TPERS_SHOP_CLERK: return "Shop Clerk";
			case TPERS_CHEF: return "Izakaya Chef";
			case TPERS_STATION_STAFF: return "Station Attendant";
			case TPERS_POSTAL: return "Postal Worker";
			case TPERS_CONSTRUCTION: return "Construction Worker";
			case TPERS_MAINTENANCE: return "Maintenance Crew";
			case TPERS_FIREFIGHTER: return "Firefighter";
			case TPERS_POLICE: return "Police Officer";
			case TPERS_PARAMEDIC: return "Paramedic";
			default: return "Civilian";
		}
	}

	/// <summary>
	/// Hard-hat and helmeted emergency/utility duty roles work in waterproof gear rather than holding umbrellas.
	/// </summary>
	inline bool Persona_Uses_Umbrella(TokyoPersona p)
	{
		return p != TPERS_CONSTRUCTION
			&& p != TPERS_MAINTENANCE
			&& p != TPERS_FIREFIGHTER
			&& p != TPERS_POLICE
			&& p != TPERS_PARAMEDIC;
	}

	/// <summary>
	/// Selects a restrained CivilianPaint colour-scheme slot (0..10) for Tokyo remappable outer coats/vests,
	/// skipping neon LightPurple (3) and LightLime (7) so street crowds maintain natural urban tones.
	/// </summary>
	inline uint8_t Tokyo_Muted_Color_Slot(uint32_t seed_u)
	{
		// Indices into SimCrowd/GpuCrowds CIV_NAMES:
		// 8=Grey, 6=Blue, 9=Teal, 2=Gold(Camel), 10=Peach(Tan), 0=Red(Crimson), 4=Green(Olive), 1=Cyan(Slate), 5=LightOrange(Amber)
		static constexpr uint8_t TOKYO_SLOTS[12] = { 8u, 6u, 8u, 2u, 9u, 10u, 6u, 0u, 4u, 8u, 1u, 5u };
		return TOKYO_SLOTS[Hash_U32(seed_u ^ 0x544B434Cu) % 12u];
	}

	/// <summary>
	/// Pure string classification of a building INI name into its urban functional zone (zero floats, sim-safe).
	/// </summary>
	inline UrbanZone Classify_Building_Zone(char const * ini_name, bool is_hospital = false)
	{
		if (is_hospital) {
			return UZONE_MEDICAL;
		}
		if (ini_name == nullptr || ini_name[0] == '\0') {
			return UZONE_GENERAL;
		}
		// Guard against TKHOS1/TKHOS2 Tokyo Townhouses (only TKHOSP* is Tokyo Metro Hospital).
		if (Starts_With_NoCase(ini_name, "TKHOSP")
			|| Starts_With_NoCase(ini_name, "TKCLIN")
			|| Starts_With_NoCase(ini_name, "TKPEN3")
			|| Starts_With_NoCase(ini_name, "CAHOSP")) {
			return UZONE_MEDICAL;
		}
		if (Starts_With_NoCase(ini_name, "TKFIRE")
			|| Starts_With_NoCase(ini_name, "TKAARF")) {
			return UZONE_FIRE;
		}
		if (Starts_With_NoCase(ini_name, "TKKOBN")
			|| Starts_With_NoCase(ini_name, "TKPOL")
			|| Starts_With_NoCase(ini_name, "TKGDIC")
			|| Starts_With_NoCase(ini_name, "TKARMR")) {
			return UZONE_POLICE;
		}
		if (Starts_With_NoCase(ini_name, "TKPOST")
			|| Starts_With_NoCase(ini_name, "TKWRHS")) {
			return UZONE_POSTAL;
		}
		if (Starts_With_NoCase(ini_name, "TKGRID")
			|| Starts_With_NoCase(ini_name, "TKSCRB")
			|| Starts_With_NoCase(ini_name, "TKMIC4")
			|| Starts_With_NoCase(ini_name, "TKSPIR")
			|| Starts_With_NoCase(ini_name, "TKPEN13")
			|| Starts_With_NoCase(ini_name, "TKEVST")
			|| Starts_With_NoCase(ini_name, "TKAPWR")
			|| Starts_With_NoCase(ini_name, "TKPPWR")
			|| Starts_With_NoCase(ini_name, "TKAMNT")
			|| Starts_With_NoCase(ini_name, "TKAHNG")
			|| Starts_With_NoCase(ini_name, "TKPDRY")
			|| Starts_With_NoCase(ini_name, "TKQDCN")
			|| Starts_With_NoCase(ini_name, "TKQMON")
			|| Starts_With_NoCase(ini_name, "TKQPYL")) {
			return UZONE_UTILITY;
		}
		if (Starts_With_NoCase(ini_name, "TKSLUC")
			|| Starts_With_NoCase(ini_name, "TKACGO")
			|| Starts_With_NoCase(ini_name, "TKAFUL")
			|| Starts_With_NoCase(ini_name, "TKATNK")
			|| Starts_With_NoCase(ini_name, "TKPCNT")
			|| Starts_With_NoCase(ini_name, "TKPCOL")
			|| Starts_With_NoCase(ini_name, "TKPCRN")
			|| Starts_With_NoCase(ini_name, "TKPFUL")
			|| Starts_With_NoCase(ini_name, "TKPGAT")
			|| Starts_With_NoCase(ini_name, "TKPGNT")
			|| Starts_With_NoCase(ini_name, "TKPHRB")
			|| Starts_With_NoCase(ini_name, "TKPRTG")
			|| Starts_With_NoCase(ini_name, "TKPSHD")
			|| Starts_With_NoCase(ini_name, "TKPSLO")) {
			return UZONE_INDUSTRIAL;
		}
		if (Starts_With_NoCase(ini_name, "TKSTN")
			|| Starts_With_NoCase(ini_name, "JPSTNG")
			|| Starts_With_NoCase(ini_name, "TKTERM")
			|| Starts_With_NoCase(ini_name, "TKCONC")
			|| Starts_With_NoCase(ini_name, "TKSUBW")
			|| Starts_With_NoCase(ini_name, "TKATRM")
			|| Starts_With_NoCase(ini_name, "TKACNC")
			|| Starts_With_NoCase(ini_name, "TKAPRK")
			|| Starts_With_NoCase(ini_name, "TKATWR")
			|| Starts_With_NoCase(ini_name, "TKPFRY")
			|| Starts_With_NoCase(ini_name, "TKSKYB")) {
			return UZONE_TRANSIT;
		}
		if (Starts_With_NoCase(ini_name, "TKSCHL")
			|| Starts_With_NoCase(ini_name, "TKAKI")
			|| Starts_With_NoCase(ini_name, "TKPEN4")
			|| Starts_With_NoCase(ini_name, "TKPEN10")) {
			return UZONE_CAMPUS;
		}
		if (Starts_With_NoCase(ini_name, "TKIZK")
			|| Starts_With_NoCase(ini_name, "TKZAK")
			|| Starts_With_NoCase(ini_name, "TKMIC1")
			|| Starts_With_NoCase(ini_name, "TKARC")
			|| Starts_With_NoCase(ini_name, "TKCINE")
			|| Starts_With_NoCase(ini_name, "TKPEN2")
			|| Starts_With_NoCase(ini_name, "TKPEN6")
			|| Starts_With_NoCase(ini_name, "TKPEN7")
			|| Starts_With_NoCase(ini_name, "TKPEN11")
			|| Starts_With_NoCase(ini_name, "TKPEN15")) {
			return UZONE_NIGHTLIFE;
		}
		if (Starts_With_NoCase(ini_name, "TKKNB")
			|| Starts_With_NoCase(ini_name, "TKMIC2")
			|| Starts_With_NoCase(ini_name, "TKMIC3")
			|| Starts_With_NoCase(ini_name, "TKSHT")
			|| Starts_With_NoCase(ini_name, "TKDPT")
			|| Starts_With_NoCase(ini_name, "TKSUPR")
			|| Starts_With_NoCase(ini_name, "TKSHP")
			|| Starts_With_NoCase(ini_name, "TKSU")
			|| Starts_With_NoCase(ini_name, "TKPEN5")
			|| Starts_With_NoCase(ini_name, "TKPEN9")
			|| Starts_With_NoCase(ini_name, "TKPEN14")
			|| Starts_With_NoCase(ini_name, "TKPEN16")) {
			return UZONE_RETAIL;
		}
		if (Starts_With_NoCase(ini_name, "TKCRP")
			|| Starts_With_NoCase(ini_name, "TKOFC")
			|| Starts_With_NoCase(ini_name, "TKBANK")
			|| Starts_With_NoCase(ini_name, "TKWARD")
			|| Starts_With_NoCase(ini_name, "TKPLZ")
			|| Starts_With_NoCase(ini_name, "TKMEDI")
			|| Starts_With_NoCase(ini_name, "TKHTL")
			|| Starts_With_NoCase(ini_name, "TKPEN8")
			|| Starts_With_NoCase(ini_name, "TKPEN1S")
			|| Starts_With_NoCase(ini_name, "TKPEN1E")
			|| Starts_With_NoCase(ini_name, "TKPEN1N")
			|| Starts_With_NoCase(ini_name, "TKPEN1W")) {
			return UZONE_CORPORATE;
		}
		return UZONE_GENERAL;
	}

	/// <summary>
	/// Pure integer deterministic Tokyo profession/role selector weighted by district zone and darkness (0..1024).
	/// </summary>
	inline TokyoPersona Pick_Tokyo_Persona(UrbanZone zone, int darkness_1024, uint32_t seed_u)
	{
		// Columns correspond directly to TokyoPersona 0..12:
		//  0:Salaryman, 1:OfficeLady, 2:Resident, 3:Student, 4:ShopClerk, 5:Chef, 6:StationStaff,
		//  7:Postal, 8:Construction, 9:Maintenance, 10:Firefighter, 11:Police, 12:Paramedic
		static constexpr uint8_t WEIGHTS[UZONE_COUNT][TPERS_COUNT] = {
			/* GENERAL    */ { 16, 15, 22, 11,  9,  4,  3,  6,  4,  4,  1,  4,  1 },
			/* CORPORATE  */ { 34, 30,  6,  3,  6,  2,  3,  8,  2,  4,  0,  2,  0 },
			/* TRANSIT    */ { 24, 21, 10, 12,  4,  1, 19,  3,  1,  3,  0,  2,  0 },
			/* RETAIL     */ { 12, 17, 20, 12, 24,  5,  2,  5,  1,  1,  0,  1,  0 },
			/* NIGHTLIFE  */ { 25, 16, 18,  4,  7, 26,  1,  1,  0,  1,  0,  1,  0 },
			/* CAMPUS     */ {  9, 10, 20, 44,  7,  2,  3,  3,  0,  1,  0,  1,  0 },
			/* POSTAL     */ { 14, 12, 10,  4,  4,  1,  2, 42,  5,  4,  0,  2,  0 },
			/* INDUSTRIAL */ {  8,  5,  6,  1,  2,  1,  2,  9, 40, 23,  1,  2,  0 },
			/* UTILITY    */ { 10,  8,  6,  1,  2,  0,  3,  4, 18, 45,  1,  2,  0 },
			/* POLICE     */ { 13, 12, 14,  6,  5,  2,  2,  3,  2,  2,  1, 37,  1 },
			/* FIRE       */ { 10,  9, 13,  5,  4,  2,  1,  2,  3,  4, 36,  2,  9 },
			/* MEDICAL    */ { 12, 16, 16,  6,  5,  1,  2,  2,  1,  2,  2,  2, 33 }
		};

		uint8_t const z = (static_cast<uint8_t>(zone) < UZONE_COUNT) ? static_cast<uint8_t>(zone) : 0u;
		bool const late_night = (darkness_1024 >= 640);
		uint32_t w[TPERS_COUNT];
		uint32_t total = 0u;
		for (uint8_t i = 0u; i < TPERS_COUNT; ++i) {
			uint32_t wi = WEIGHTS[z][i];
			if (late_night) {
				// Late night trims school students and postal rounds, while lifting 24h konbini clerks, izakaya chefs, and night maintenance/patrols.
				if (i == TPERS_STUDENT) {
					wi = (wi + 3u) / 4u;
				} else if (i == TPERS_POSTAL) {
					wi = (wi + 1u) / 2u;
				} else if (i == TPERS_SHOP_CLERK || i == TPERS_CHEF || i == TPERS_MAINTENANCE || i == TPERS_POLICE) {
					wi = (wi * 3u + 1u) / 2u;
				}
			}
			w[i] = wi;
			total += wi;
		}
		if (total == 0u) {
			return TPERS_RESIDENT;
		}
		uint32_t const pick = Hash_U32(seed_u ^ 0x544B5052u) % total;
		uint32_t acc = 0u;
		for (uint8_t i = 0u; i < TPERS_COUNT; ++i) {
			acc += w[i];
			if (pick < acc) {
				return static_cast<TokyoPersona>(i);
			}
		}
		return TPERS_RESIDENT;
	}

	/// <summary>
	/// Lockstep diurnal Tokyo profession selector driven by IonStormClass::Sim_Hour_Minutes() (0..1439).
	/// </summary>
	inline TokyoPersona Pick_Tokyo_Persona_Diurnal(UrbanZone zone, int hour_minutes, uint32_t seed_u)
	{
		static constexpr uint8_t WEIGHTS[UZONE_COUNT][TPERS_COUNT] = {
			/* GENERAL    */ { 16, 15, 22, 11,  9,  4,  3,  6,  4,  4,  1,  4,  1 },
			/* CORPORATE  */ { 34, 30,  6,  3,  6,  2,  3,  8,  2,  4,  0,  2,  0 },
			/* TRANSIT    */ { 24, 21, 10, 12,  4,  1, 19,  3,  1,  3,  0,  2,  0 },
			/* RETAIL     */ { 12, 17, 20, 12, 24,  5,  2,  5,  1,  1,  0,  1,  0 },
			/* NIGHTLIFE  */ { 25, 16, 18,  4,  7, 26,  1,  1,  0,  1,  0,  1,  0 },
			/* CAMPUS     */ {  9, 10, 20, 44,  7,  2,  3,  3,  0,  1,  0,  1,  0 },
			/* POSTAL     */ { 14, 12, 10,  4,  4,  1,  2, 42,  5,  4,  0,  2,  0 },
			/* INDUSTRIAL */ {  8,  5,  6,  1,  2,  1,  2,  9, 40, 23,  1,  2,  0 },
			/* UTILITY    */ { 10,  8,  6,  1,  2,  0,  3,  4, 18, 45,  1,  2,  0 },
			/* POLICE     */ { 13, 12, 14,  6,  5,  2,  2,  3,  2,  2,  1, 37,  1 },
			/* FIRE       */ { 10,  9, 13,  5,  4,  2,  1,  2,  3,  4, 36,  2,  9 },
			/* MEDICAL    */ { 12, 16, 16,  6,  5,  1,  2,  2,  1,  2,  2,  2, 33 }
		};

		int const m = std::clamp(hour_minutes, 0, 1439);
		bool const morning_rush = (m >= 420 && m < 570);
		bool const evening_rush = (m >= 990 && m < 1200);
		bool const evening = (m >= 1140 && m < 1380);
		bool const late_night = (m >= 1320 || m < 330);
		bool const school_hours = (m >= 450 && m < 540) || (m >= 900 && m < 1050);

		uint8_t const z = (static_cast<uint8_t>(zone) < UZONE_COUNT) ? static_cast<uint8_t>(zone) : 0u;
		uint32_t w[TPERS_COUNT];
		uint32_t total = 0u;
		for (uint8_t i = 0u; i < TPERS_COUNT; ++i) {
			uint32_t mod = 100u;
			if (i == TPERS_SALARYMAN || i == TPERS_OFFICE_LADY) {
				mod = (morning_rush || evening_rush) ? 150u : (late_night ? 55u : 100u);
			} else if (i == TPERS_STUDENT) {
				mod = school_hours ? 155u : (late_night ? 20u : 95u);
			} else if (i == TPERS_SHOP_CLERK || i == TPERS_CHEF) {
				mod = evening ? 145u : (late_night ? 130u : 100u);
			} else if (i == TPERS_STATION_STAFF) {
				mod = (morning_rush || evening_rush) ? 140u : 100u;
			} else if (i == TPERS_POSTAL) {
				mod = late_night ? 40u : ((m >= 540 && m < 960) ? 130u : 90u);
			} else if (i == TPERS_MAINTENANCE || i == TPERS_POLICE) {
				mod = late_night ? 145u : 100u;
			}
			uint32_t const wi = (static_cast<uint32_t>(WEIGHTS[z][i]) * mod + 50u) / 100u;
			w[i] = wi;
			total += wi;
		}
		if (total == 0u) {
			return TPERS_RESIDENT;
		}
		uint32_t const pick = Hash_U32(seed_u ^ 0x544B5052u) % total;
		uint32_t acc = 0u;
		for (uint8_t i = 0u; i < TPERS_COUNT; ++i) {
			acc += w[i];
			if (pick < acc) {
				return static_cast<TokyoPersona>(i);
			}
		}
		return TPERS_RESIDENT;
	}

	/// <summary>
	/// Matches an ambient or municipal vehicle INI name to an authentic Tokyo driver persona on bailout.
	/// </summary>
	inline TokyoPersona Driver_Persona_For_Vehicle(char const * veh_ini_name, uint32_t seed_u)
	{
		if (veh_ini_name != nullptr && veh_ini_name[0] != '\0') {
			if (Str_Eq_NoCase(veh_ini_name, "TKDELV")) {
				return TPERS_POSTAL;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKKTR") || Str_Eq_NoCase(veh_ini_name, "TRUCKA") || Str_Eq_NoCase(veh_ini_name, "TRUCKB")) {
				return TPERS_CONSTRUCTION;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKMAIV") || Str_Eq_NoCase(veh_ini_name, "TKCLNR")) {
				return TPERS_MAINTENANCE;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKTAXI") || Str_Eq_NoCase(veh_ini_name, "TKSHTL") || Str_Eq_NoCase(veh_ini_name, "BUS")) {
				return TPERS_STATION_STAFF;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKKOBV")) {
				return TPERS_POLICE;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKSHOB")) {
				return TPERS_FIREFIGHTER;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKAMBU") || Str_Eq_NoCase(veh_ini_name, "AMBU")) {
				return TPERS_PARAMEDIC;
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKCVAN")) {
				static constexpr TokyoPersona VAN_DRIVERS[4] = { TPERS_POSTAL, TPERS_CONSTRUCTION, TPERS_MAINTENANCE, TPERS_SHOP_CLERK };
				return VAN_DRIVERS[Hash_U32(seed_u) & 3u];
			}
			if (Str_Eq_NoCase(veh_ini_name, "TKSEDN") || Str_Eq_NoCase(veh_ini_name, "TKMPV") || Str_Eq_NoCase(veh_ini_name, "TKCPEX")) {
				static constexpr TokyoPersona EXEC_DRIVERS[4] = { TPERS_SALARYMAN, TPERS_OFFICE_LADY, TPERS_SALARYMAN, TPERS_RESIDENT };
				return EXEC_DRIVERS[Hash_U32(seed_u) & 3u];
			}
		}
		static constexpr TokyoPersona GEN_DRIVERS[6] = {
			TPERS_RESIDENT, TPERS_SALARYMAN, TPERS_OFFICE_LADY, TPERS_SHOP_CLERK, TPERS_POSTAL, TPERS_CONSTRUCTION
		};
		return GEN_DRIVERS[Hash_U32(seed_u) % 6u];
	}

} // namespace CrowdMath
