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
#include <cstdint>

/// <summary>
/// Pure-integer deterministic shared pedestrian schedule, diurnal persona weighting
/// (driven by IonStormClass::Sim_Hour_Minutes 0..1439), shipped Tokyo POI micro-state
/// registry (TKYVND*, TKYBUS*, JPRP01..08, TKYCVC*, TKYPRK*, TKYARC*, TKYSGN*),
/// 3-band curiosity/panic hysteresis, district-local alert scaling, transit arrival
/// wave sizing, and bespoke TK*.TSA animation clip selection (C-02).
///
/// Strictly SimLint-clean: zero floats, zero CRT rand/trig, zero wallclock,
/// zero per-tick heap allocations, zero engine includes.
/// </summary>
namespace CrowdSchedule {

	constexpr int MAX_POIS = 512;

	// Action codes matching DoType / InfantryAnim3D indices without pulling engine headers.
	constexpr int ACT_STAND_READY = 0;		// DO_STAND_READY
	constexpr int ACT_STAND_GUARD = 1;		// DO_STAND_GUARD
	constexpr int ACT_PRONE       = 2;		// DO_PRONE
	constexpr int ACT_WALK        = 3;		// DO_WALK
	constexpr int ACT_IDLE1       = 9;		// DO_IDLE1
	constexpr int ACT_IDLE2       = 10;		// DO_IDLE2
	constexpr int ACT_GUN_DEATH   = 11;		// DO_GUN_DEATH

	// Emergency/duty roles matching SimCrowdMath::SimRole.
	constexpr uint8_t ROLE_CIVILIAN    = 0u;
	constexpr uint8_t ROLE_POLICE      = 1u;
	constexpr uint8_t ROLE_FIREFIGHTER = 2u;
	constexpr uint8_t ROLE_PARAMEDIC   = 3u;
	constexpr uint8_t ROLE_MAINTENANCE = 4u;

	// Tokyo personas matching CrowdMath::TokyoPersona (0..12).
	constexpr uint8_t PERS_SALARYMAN     = 0u;
	constexpr uint8_t PERS_OFFICE_LADY   = 1u;
	constexpr uint8_t PERS_RESIDENT      = 2u;
	constexpr uint8_t PERS_STUDENT       = 3u;
	constexpr uint8_t PERS_SHOP_CLERK    = 4u;
	constexpr uint8_t PERS_CHEF          = 5u;
	constexpr uint8_t PERS_STATION_STAFF = 6u;
	constexpr uint8_t PERS_POSTAL        = 7u;
	constexpr uint8_t PERS_CONSTRUCTION  = 8u;
	constexpr uint8_t PERS_MAINTENANCE   = 9u;
	constexpr uint8_t PERS_FIREFIGHTER   = 10u;
	constexpr uint8_t PERS_POLICE        = 11u;
	constexpr uint8_t PERS_PARAMEDIC     = 12u;

	enum PoiKind : uint8_t {
		POI_NONE           = 0u,
		POI_VENDING        = 1u,	// TKYVND* (TKYVND05..08 sheltered)
		POI_BUS_STOP       = 2u,	// TKYBUS* (TKYBUS01..06 sheltered)
		POI_PLATFORM_BOARD = 3u,	// JPRP01..08 (JPRP01..03 sheltered canopy/board; TKCIV7 shisa kanko)
		POI_SHOPFRONT      = 4u,	// TKYARC*, TKYSGN*, storefront props
		POI_SHRINE_PARK    = 5u,	// TKYPRK*
		POI_POSTBOX        = 6u,	// TKYCVC* (postboxes, phone booths, civic kiosks)
		POI_UTILITY_WORK   = 7u		// JPRC*, utility boxes / rail cabinets
	};

	enum PoiFlags : uint8_t {
		POIF_NONE         = 0x00u,
		POIF_ACTIVE       = 0x01u,
		POIF_RAIN_SHELTER = 0x02u,
		POIF_STATION_PROP = 0x04u
	};

	struct PoiEntry {
		int32_t X = 0;				// Stand position (leptons).
		int32_t Y = 0;
		int16_t FaceX = 256;		// Facing toward prop (Q8).
		int16_t FaceY = 0;
		uint8_t Kind = POI_NONE;
		uint8_t Flags = POIF_NONE;
		uint8_t WardID = 0u;
		uint8_t Occupants = 0u;
	};

	enum ThreatBand : uint8_t {
		TBAND_CALM     = 0u,
		TBAND_CURIOUS  = 1u,		// ALERT_GLANCE / AFLAG_CURIOUS: Heat 80..220 or armor 5..9c
		TBAND_STARTLED = 2u,		// Acute shock (0.35 s recoil) before sprint
		TBAND_FLEE     = 3u			// DIRECTED_FLEE -> SHELTER_INGRESS
	};

	struct ClipPick {
		int ActionDo = ACT_STAND_READY;
		int ProgressPermille = -1;	// 0..999 timed clip progress (or -1 for default loop/static).
	};

	inline bool Starts_With_CI(char const * text, char const * prefix)
	{
		if (text == nullptr || prefix == nullptr) {
			return false;
		}
		while (*prefix != '\0') {
			if (*text == '\0') {
				return false;
			}
			if (std::tolower(static_cast<unsigned char>(*text++)) != std::tolower(static_cast<unsigned char>(*prefix++))) {
				return false;
			}
		}
		return true;
	}

	inline int Parse_Trailing_2Digit(char const * s, int offset)
	{
		if (s == nullptr) return -1;
		for (int i = 0; i < offset; ++i) {
			if (s[i] == '\0') return -1;
		}
		if (s[offset] >= '0' && s[offset] <= '9' && s[offset + 1] >= '0' && s[offset + 1] <= '9') {
			return (s[offset] - '0') * 10 + (s[offset + 1] - '0');
		}
		return -1;
	}

	/// <summary>
	/// Classifies shipped Tokyo street furniture props into POI micro-state kinds
	/// and detects rain-sheltered overhangs (TKYBUS*, TKYVND05..08, TKYARC*, JPRP01..03).
	/// </summary>
	inline PoiKind Classify_Prop_Poi(char const * ini_name, bool & out_rain_shelter)
	{
		out_rain_shelter = false;
		if (ini_name == nullptr || ini_name[0] == '\0') {
			return POI_NONE;
		}
		if (Starts_With_CI(ini_name, "TKYVND")) {
			int const num = Parse_Trailing_2Digit(ini_name, 6);
			out_rain_shelter = (num >= 5 && num <= 8);
			return POI_VENDING;
		}
		if (Starts_With_CI(ini_name, "TKYBUS")) {
			out_rain_shelter = true;
			return POI_BUS_STOP;
		}
		if (Starts_With_CI(ini_name, "JPRP")) {
			int const num = Parse_Trailing_2Digit(ini_name, 4);
			if (num >= 1 && num <= 8) {
				out_rain_shelter = (num <= 3);
				return POI_PLATFORM_BOARD;
			}
			return POI_NONE;
		}
		if (Starts_With_CI(ini_name, "TKYARC")) {
			out_rain_shelter = true;
			return POI_SHOPFRONT;
		}
		if (Starts_With_CI(ini_name, "TKYSGN")) {
			return POI_SHOPFRONT;
		}
		if (Starts_With_CI(ini_name, "TKYPRK")) {
			return POI_SHRINE_PARK;
		}
		if (Starts_With_CI(ini_name, "TKYCVC")) {
			return POI_POSTBOX;
		}
		if (Starts_With_CI(ini_name, "JPRC06") || Starts_With_CI(ini_name, "JPRC07")
			|| Starts_With_CI(ini_name, "JPRC08") || Starts_With_CI(ini_name, "JPRC09")) {
			return POI_UTILITY_WORK;
		}
		return POI_NONE;
	}

	/// <summary>
	/// Lockstep diurnal crowd density multiplier (percent, 35..125) driven strictly by
	/// IonStormClass::Sim_Hour_Minutes() (0..1439).
	/// </summary>
	inline int Diurnal_Density_Percent(int hour_minutes, bool is_urban_tokyo, bool is_commercial)
	{
		int const m = std::clamp(hour_minutes, 0, 1439);
		// Morning rush (07:00 - 09:30): commuter surge.
		if (m >= 420 && m < 570) {
			return is_urban_tokyo ? 120 : 110;
		}
		// Midday (09:30 - 16:30): steady daytime activity.
		if (m >= 570 && m < 990) {
			return 100;
		}
		// Evening rush (16:30 - 20:00): peak urban footfall.
		if (m >= 990 && m < 1200) {
			return is_urban_tokyo ? 122 : 112;
		}
		// Evening dining/neon (20:00 - 22:30).
		if (m >= 1200 && m < 1350) {
			return is_commercial ? 95 : 70;
		}
		// Dawn (05:00 - 07:00).
		if (m >= 300 && m < 420) {
			return is_urban_tokyo ? 72 : 55;
		}
		// Late night (22:30 - 05:00): quiet residential vs. bright commercial Tokyo wards.
		if (is_urban_tokyo) {
			return is_commercial ? 78 : 52;
		}
		return is_commercial ? 58 : 38;
	}

	/// <summary>
	/// Lockstep diurnal persona weighting multiplier (percent) by Sim_Hour_Minutes (0..1439).
	/// </summary>
	inline int Diurnal_Persona_Weight_Mod(uint8_t persona, int hour_minutes)
	{
		int const m = std::clamp(hour_minutes, 0, 1439);
		bool const morning_rush = (m >= 420 && m < 570);
		bool const evening_rush = (m >= 990 && m < 1200);
		bool const late_night = (m >= 1320 || m < 330);
		bool const evening = (m >= 1140 && m < 1380);
		bool const school_hours = (m >= 450 && m < 540) || (m >= 900 && m < 1050);

		switch (persona) {
			case PERS_SALARYMAN:
			case PERS_OFFICE_LADY:
				if (morning_rush || evening_rush) return 150;
				if (late_night) return 55;
				return 100;
			case PERS_STUDENT:
				if (school_hours) return 155;
				if (late_night) return 20;
				return 95;
			case PERS_SHOP_CLERK:
			case PERS_CHEF:
				if (evening) return 145;
				if (late_night) return 130;
				return 100;
			case PERS_STATION_STAFF:
				if (morning_rush || evening_rush) return 140;
				return 100;
			case PERS_POSTAL:
				if (late_night) return 40;
				if (m >= 540 && m < 960) return 130;
				return 90;
			case PERS_MAINTENANCE:
			case PERS_POLICE:
				if (late_night) return 145;
				return 100;
			default:
				return 100;
		}
	}

	/// <summary>
	/// Rain shelter bias for POI selection: during rain (>= 120/1024), pedestrians strongly prefer
	/// sheltered POIs (TKYBUS*, TKYVND05..08, TKYARC*, JPRP01..03) and avoid open-air park stops.
	/// In heavy rain (>= 450/1024), pedestrians without an umbrella huddle strongly under awnings.
	/// </summary>
	inline int Rain_Poi_Weight_Bonus(bool is_rain_shelter, int rain_1024, bool has_umbrella = true)
	{
		if (rain_1024 < 120) {
			return 0;
		}
		int const intensity = std::clamp((rain_1024 - 120) / 8, 10, 110);
		if (!has_umbrella && rain_1024 >= 450) {
			return is_rain_shelter ? (intensity * 7) : -(intensity * 4);
		}
		return is_rain_shelter ? (intensity * 4) : -(intensity * 2);
	}

	/// <summary>
	/// Deterministic per-actor rain umbrella threshold in [100..279] / 1024 so umbrellas open
	/// organically over 10-15 seconds as showers build rather than popping open in lockstep.
	/// </summary>
	inline int Actor_Umbrella_Rain_Threshold(uint32_t seed_u)
	{
		uint32_t h = seed_u ^ 0x554D4231u;
		h ^= h >> 16;
		h *= 0x7FEB352Du;
		h ^= h >> 15;
		h *= 0x846CA68Bu;
		h ^= h >> 16;
		return 100 + static_cast<int>(h % 180u);
	}

	/// <summary>
	/// Deterministic staggered rain/snow umbrella check shared by SimCrowd and GpuCrowds.
	/// ~70% of pedestrians bring an umbrella (opening at their own [100..279]/1024 onset);
	/// ~30% do not bring one and bias toward POIF_RAIN_SHELTER awnings during heavy rain.
	/// </summary>
	inline bool Should_Open_Umbrella_Staggered(
		int rain_1024,
		int snow_1024,
		bool is_snow_theater,
		bool ion_danger,
		uint32_t seed_u)
	{
		if (ion_danger) {
			return false;
		}
		uint32_t h = seed_u ^ 0xA1B2C3D4u;
		h ^= h >> 16;
		h *= 0x7FEB352Du;
		h ^= h >> 15;
		h *= 0x846CA68Bu;
		h ^= h >> 16;
		int const owner_roll = static_cast<int>(h % 100u);
		if (is_snow_theater || snow_1024 > 256) {
			return snow_1024 > 360 && owner_roll < 25;
		}
		if (owner_roll >= 70) {
			return false;
		}
		return rain_1024 >= Actor_Umbrella_Rain_Threshold(seed_u);
	}

	constexpr int RUBBERNECK_MIN_CELLS = 4;
	constexpr int RUBBERNECK_MAX_CELLS = 7;

	/// <summary>
	/// Safe-distance emergency spectator / rubbernecking gate behind TKPOLC cordons:
	/// ~25% of calm civilians at 4..7 cells outside an active cordon pause to watch when
	/// scene threat is Clear/Cautious (never Hot), district alert is Calm/Caution, and fire/heat are low.
	/// </summary>
	inline bool Should_Rubberneck_Cordon(
		int dist_cells,
		uint8_t scene_threat_level,
		uint8_t district_alert_level,
		uint16_t combat_heat,
		uint16_t fire_heat,
		uint32_t seed_u)
	{
		if (dist_cells < RUBBERNECK_MIN_CELLS || dist_cells > RUBBERNECK_MAX_CELLS) {
			return false;
		}
		if (scene_threat_level >= 2u || district_alert_level >= 2u) {
			return false;
		}
		if (combat_heat >= 220u || fire_heat >= 120u) {
			return false;
		}
		uint32_t h = seed_u ^ 0x52554242u;
		h ^= h >> 16;
		h *= 0x7FEB352Du;
		h ^= h >> 15;
		h *= 0x846CA68Bu;
		h ^= h >> 16;
		return (h & 3u) == 0u;
	}

	/// <summary>
	/// Monotonic forward elapsed dwell ticks from a countdown StateTicks and its recorded StateDuration.
	/// </summary>
	constexpr uint16_t Compute_Elapsed_Dwell_Ticks(uint16_t state_duration, uint16_t state_ticks)
	{
		return (state_duration >= state_ticks) ? static_cast<uint16_t>(state_duration - state_ticks) : 0u;
	}

	/// <summary>
	/// District-local alert crowd spawn percentage (Rule S3 — replaces global CivicAlert).
	/// Matches UrbanDirectorMath::DistrictAlertLevel: 0=Calm, 1=Caution, 2=Emergency, 3=Lockdown.
	/// </summary>
	constexpr int District_Alert_Crowd_Percent(uint8_t district_alert_level)
	{
		switch (district_alert_level) {
			case 0u: return 100;	// Calm
			case 1u: return 80;		// Caution
			case 2u: return 25;		// Emergency
			default: return 0;		// Lockdown
		}
	}

	/// <summary>
	/// 3-band curiosity / panic hysteresis evaluator:
	///   - Calm -> Curious: Heat >= 80 (or Fire >= 60) or uncloaked armor 5..9 cells away.
	///   - Curious/Calm -> Startled/Flee: Heat >= 280 or Fire >= 160 or acute threat <= 7 cells.
	///   - Curious -> Calm hysteresis: Heat < 60 && Fire == 0 && armed > 10 cells.
	/// </summary>
	inline ThreatBand Evaluate_Threat_Band(
		uint16_t combat_heat,
		uint16_t fire_heat,
		int nearest_armed_cells,
		ThreatBand current_band)
	{
		if (combat_heat >= 280u || fire_heat >= 160u || (nearest_armed_cells >= 0 && nearest_armed_cells <= 4 && combat_heat >= 120u)) {
			return (current_band == TBAND_FLEE || current_band == TBAND_STARTLED) ? TBAND_FLEE : TBAND_STARTLED;
		}
		if (current_band == TBAND_FLEE) {
			return (combat_heat < 100u && fire_heat < 40u) ? TBAND_CALM : TBAND_FLEE;
		}
		if (current_band == TBAND_STARTLED) {
			return TBAND_FLEE;
		}
		if (combat_heat >= 80u || fire_heat >= 60u || (nearest_armed_cells >= 5 && nearest_armed_cells <= 9)) {
			return TBAND_CURIOUS;
		}
		if (current_band == TBAND_CURIOUS && (combat_heat >= 60u || fire_heat >= 40u || (nearest_armed_cells >= 0 && nearest_armed_cells <= 10))) {
			return TBAND_CURIOUS;
		}
		return TBAND_CALM;
	}

	/// <summary>
	/// Sector repopulation gate: doors reopen for calm repopulation once AllClearTicks >= 600 (40 s).
	/// </summary>
	constexpr bool Can_Repopulate_Sector(uint16_t combat_heat, uint16_t fire_heat, uint16_t all_clear_ticks)
	{
		return combat_heat < 80u && fire_heat == 0u && all_clear_ticks >= 600u;
	}

	/// <summary>
	/// Synchronized transit arrival wave counts: 2..4 synced + 4..8 visual commuters strictly
	/// bounded inside existing Target_Cap (MAX_SIM_ACTORS=96, MAX_PEDESTRIANS=288).
	/// </summary>
	inline void Compute_Transit_Wave_Counts(int passenger_count, int & out_sim_count, int & out_gpu_count)
	{
		int const p = std::clamp(passenger_count, 1, 16);
		out_sim_count = std::clamp(2 + (p / 5), 2, 4);
		out_gpu_count = std::clamp(4 + (p / 3), 4, 8);
	}

	/// <summary>
	/// Fixes upright SIM_WOUNDED (C-02): samples DO_GUN_DEATH held collapsed at 0.85..0.98 (pelZ=2.1)
	/// instead of upright hands-up DO_PRONE (pelZ=11.7).
	/// </summary>
	inline ClipPick Select_Wounded_Clip(uint16_t state_ticks, int gun_death_frames, int prone_frames)
	{
		ClipPick out;
		if (gun_death_frames > 0) {
			out.ActionDo = ACT_GUN_DEATH;
			// Smoothly settle from 0.85 to 0.98 over the first ~8 ticks, then hold collapsed on the ground.
			int const settle = std::min<int>(static_cast<int>(state_ticks), 8) * 16;	// 0..128
			out.ProgressPermille = std::clamp(850 + settle, 850, 980);
		} else if (prone_frames > 0) {
			out.ActionDo = ACT_PRONE;
			out.ProgressPermille = 950;
		} else {
			out.ActionDo = ACT_STAND_READY;
			out.ProgressPermille = -1;
		}
		return out;
	}

	/// <summary>
	/// Unfreezes all bespoke TK*.TSA emergency crew animations during SIM_CREW_WORK (C-02):
	/// returns DO_IDLE1 / DO_IDLE2 with non-negative timed progress (0..999) so SoldierAct::Show
	/// drives live baked clips:
	///   - TKPOLC: PI1 (STOP-hand) / PI2 (radio check)
	///   - TKFIRE: FI1 (hose-brace, favored when fire active) / FI2 (fire-scan)
	///   - TKPARA: MI1 (kneeling triage when tending) / MI2 (ambulance wave-over on handoff)
	///   - TKMANT/TKCSTR: WI1 (crouch inspect) / WI2 (survey)
	/// </summary>
	inline ClipPick Select_Crew_Work_Clip(
		uint8_t role,
		uint32_t seed_u,
		uint16_t state_ticks,
		int sub_tick_permille,
		int idle1_frames,
		int idle2_frames,
		bool primary_emphasis = false)
	{
		ClipPick out;
		bool const has1 = (idle1_frames > 1);
		bool const has2 = (idle2_frames > 1);
		if (!has1 && !has2) {
			out.ActionDo = (idle1_frames > 0) ? ACT_IDLE1 : ACT_STAND_READY;
			out.ProgressPermille = (idle1_frames > 0) ? 500 : -1;
			return out;
		}

		// Deterministic staggered timing per crew member so pairs do not animate in lockstep robots.
		uint32_t const phase_ticks = static_cast<uint32_t>(state_ticks) + (seed_u % 19u);
		int const c1 = std::max(12, idle1_frames);
		int const c2 = std::max(12, idle2_frames);
		uint32_t const cycle_ticks = static_cast<uint32_t>(std::max(c1, c2) + 6);
		uint32_t const cycle_idx = phase_ticks / cycle_ticks;
		uint32_t const in_cycle = phase_ticks % cycle_ticks;

		bool use_first = true;
		if (has1 && has2) {
			if (role == ROLE_PARAMEDIC) {
				// Tending patient -> kneeling MI1 (DO_IDLE1); stabilized handoff -> wave-over MI2 (DO_IDLE2).
				use_first = primary_emphasis ? ((cycle_idx % 3u) != 2u) : ((cycle_idx & 1u) == 0u);
			} else if (role == ROLE_FIREFIGHTER) {
				// Active hose spray -> two-handed brace FI1 (DO_IDLE1) 2:1 over visor scan FI2 (DO_IDLE2).
				use_first = primary_emphasis ? ((cycle_idx % 3u) != 2u) : ((cycle_idx & 1u) == 0u);
			} else if (role == ROLE_POLICE) {
				// Alternating STOP-hand traffic gesture PI1 and shoulder radio check PI2.
				use_first = ((cycle_idx + (seed_u & 1u)) & 1u) == 0u;
			} else {
				// Maintenance/Construction: crouch conduit/rail inspect WI1 and survey WI2.
				use_first = ((cycle_idx + (seed_u & 1u)) & 1u) == 0u;
			}
		} else {
			use_first = has1;
		}

		int const clip_frames = use_first ? c1 : c2;
		out.ActionDo = use_first ? ACT_IDLE1 : ACT_IDLE2;
		int const ticks_milli = static_cast<int>(in_cycle) * 1000 + std::clamp(sub_tick_permille, 0, 999);
		int const span_milli = clip_frames * 1000;
		// Hold gracefully at end of clip during the brief 6-tick beat between cycles.
		out.ProgressPermille = std::clamp((ticks_milli * 1000) / std::max(1, span_milli), 0, 999);
		return out;
	}

	/// <summary>
	/// Selects timed DO_IDLE1 / DO_IDLE2 micro-state clip for Tokyo civilians at POIs or
	/// TKCIV7 station attendants performing shisa kanko (EI1) on train arrivals.
	/// Expects strictly monotonic forward `elapsed_dwell_ticks` (never a countdown!) and switches
	/// between DO_IDLE1 and DO_IDLE2 ONLY at full cycle boundaries so seamless TK*.TSA clips never pop mid-gesture.
	/// </summary>
	inline ClipPick Select_Poi_Clip(
		uint8_t poi_kind,
		uint8_t persona,
		uint32_t seed_u,
		uint16_t elapsed_dwell_ticks,
		int sub_tick_permille,
		int idle1_frames,
		int idle2_frames,
		bool force_shisa_kanko = false)
	{
		ClipPick out;
		bool const has1 = (idle1_frames > 1);
		bool const has2 = (idle2_frames > 1);
		if (!has1 && !has2) {
			out.ActionDo = ACT_STAND_READY;
			out.ProgressPermille = -1;
			return out;
		}

		int const c1 = std::max(10, idle1_frames);
		int const c2 = std::max(10, idle2_frames);
		uint32_t const period = static_cast<uint32_t>(std::max(c1, c2) + 8);
		uint32_t const phase_ticks = static_cast<uint32_t>(elapsed_dwell_ticks);
		uint32_t const cycle_idx = phase_ticks / period;
		uint32_t const in_cycle = phase_ticks % period;

		bool prefer_first = true;
		if (force_shisa_kanko || (persona == PERS_STATION_STAFF && poi_kind == POI_PLATFORM_BOARD)) {
			// TKCIV7 shisa kanko pointing-and-calling is baked in DO_IDLE1 (EI1)!
			prefer_first = has1;
		} else if (has1 && has2) {
			if (poi_kind == POI_POSTBOX && persona == PERS_POSTAL) {
				// TKPOST scanner/parcel check (POI1) / mailbag strap (POI2).
				prefer_first = (cycle_idx & 1u) == 0u;
			} else if (poi_kind == POI_UTILITY_WORK && (persona == PERS_MAINTENANCE || persona == PERS_CONSTRUCTION)) {
				// TKMANT/TKCSTR crouch inspect (WI1) / survey (WI2).
				prefer_first = (cycle_idx & 1u) == 0u;
			} else {
				// TKCIV1..6 shopfront/vending/bus-stop/shrine-park: alternate cleanly ONLY at cycle boundaries.
				prefer_first = ((cycle_idx + (seed_u & 1u)) & 1u) == 0u;
			}
		} else {
			prefer_first = has1;
		}

		bool const use_first = prefer_first ? has1 : !has2;
		int const clip_frames = use_first ? c1 : c2;
		int64_t const ticks_milli = static_cast<int64_t>(in_cycle) * 1000ll + static_cast<int64_t>(std::clamp(sub_tick_permille, 0, 999));
		int64_t const span_milli = static_cast<int64_t>(clip_frames) * 1000ll;
		out.ActionDo = use_first ? ACT_IDLE1 : ACT_IDLE2;
		out.ProgressPermille = static_cast<int>(std::clamp((ticks_milli * 1000ll) / std::max<int64_t>(1ll, span_milli), 0ll, 999ll));
		return out;
	}

} // namespace CrowdSchedule
