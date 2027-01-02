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
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>

/// <summary>
/// Pure-integer deterministic data types, sector threat decay, district-local alert
/// hysteresis, crossing release hysteresis, INI override parsing, and presentation
/// snapshot / client-local fog-filtering helpers for UrbanDirector.
///
/// Strictly SimLint-clean: zero floats, zero wallclock, zero CRT rand, zero
/// pointer-keyed containers, zero threads, zero engine includes.
/// </summary>
namespace UrbanDirectorMath {

	constexpr int TICKS_PER_SEC = 15;
	constexpr int LEPTONS_PER_CELL = 256;
	constexpr int SECTOR_CELLS = 8;					// 8x8 ThreatSectorGrid (1:1 with GeoSector).
	constexpr int DISTRICT_CELLS = 16;				// 16x16 ward grid for DistrictAlert (Rule S3).
	constexpr int MAX_GRADE_CROSSINGS = 64;
	constexpr int MAX_TRANSIT_HUBS = 32;
	constexpr int MAX_TRANSIT_ARRIVALS = 16;
	constexpr int MAX_URBAN_INCIDENTS = 32;
	constexpr int CROSSING_CLEAR_HOLD = 15;			// 1.0 s release hysteresis after last train clears.
	constexpr int MAX_HOUSES = 32;
	constexpr int MAX_EXCLUDED_WAYPOINTS = 16;
	constexpr int MAX_LOCAL_GEO_SECTORS = 64;		// Camera-bounded client-local view (covers wide/observer zoom).
	constexpr int MAX_LOCAL_BASE_BOXES = 24;
	constexpr int SLICE_PERIOD_TICKS = 15;			// 1/15-per-tick shared spatial sweep.
	constexpr int SLICE_MAX_OBJS_PER_TICK = 64;		// Hard per-tick object inspection cap.
	constexpr int TIB_SWEEP_PERIOD_TICKS = 45;
	constexpr int TIB_DIRTY_RING_CAP = 64;
	constexpr int MAX_HEAT = 1000;
	constexpr int MAX_ALL_CLEAR_TICKS = 6000;

	// Heading deltas matching FacingType: 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW.
	constexpr int DIR8_DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
	constexpr int DIR8_DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

	enum class Capability : uint8_t {
		Disabled = 0,
		RailAndSignals = 1,
		FullUrban = 2
	};

	enum class DiurnalRegime : uint8_t {
		Night = 0,
		Dawn = 1,
		MorningRush = 2,
		Midday = 3,
		EveningRush = 4,
		Evening = 5
	};

	enum class WeatherRegime : uint8_t {
		Clear = 0,
		Overcast = 1,
		MorningFog = 2,
		LightRain = 3,
		HeavyRain = 4,
		DustStorm = 5,
		Blizzard = 6,
		IonApproaching = 7,
		IonStorm = 8
	};

	enum class EnabledOverride : int8_t {
		Auto = -1,
		No = 0,
		Yes = 1
	};

	enum class BaseFenceSyncMode : uint8_t {
		Tight = 0,
		StrictFog = 1
	};

	enum class DistrictAlertLevel : uint8_t {
		Calm = 0,
		Caution = 1,
		Emergency = 2,
		Lockdown = 3
	};

	enum class SceneThreatLevel : uint8_t {
		Clear = 0,
		Cautious = 1,
		Hot = 2
	};

	enum SectorFlags : uint16_t {
		SFLAG_NONE = 0x0000u,
		SFLAG_ACTIVE_COMBAT = 1u << 0,
		SFLAG_ACTIVE_FIRE = 1u << 1,
		SFLAG_TIB_CONTAM = 1u << 2,
		SFLAG_CORDON = 1u << 3,
		SFLAG_ALL_CLEAR = 1u << 4,
		SFLAG_MILITARY_PRESENCE = 1u << 5
	};

	enum CrossingFlags : uint8_t {
		XFLAG_NONE = 0x00u,
		XFLAG_WARN_MANAGED = 1u << 0,
		XFLAG_WARN_PREPLACED = 1u << 1,
		XFLAG_ACTIVE = 1u << 2,
		XFLAG_HAS_GUARD_PROP = 1u << 3,
		XFLAG_RISING_EDGE = 1u << 4,
		XFLAG_AXIS_NS = 1u << 5,
		XFLAG_MULTI_TRACK = 1u << 6
	};

	enum TransitHubFlags : uint8_t {
		THUB_NONE = 0x00u,
		THUB_RAIL_STATION = 1u << 0,
		THUB_SUBWAY = 1u << 1,
		THUB_TERMINAL = 1u << 2,
		THUB_BUS_STOP = 1u << 3,
		THUB_ELEVATED = 1u << 4,
		THUB_INTACT = 1u << 5
	};

	enum ArrivalConsumerBit : uint8_t {
		ARRIVAL_CONSUMER_ROAD = 1u << 0,
		ARRIVAL_CONSUMER_SIMCROWD = 1u << 1,
		ARRIVAL_CONSUMER_GPUCROWD = 1u << 2
	};

	enum UrbanIncidentFlags : uint8_t {
		UINC_NONE = 0x00u,
		UINC_ANSWERED = 1u << 0,
		UINC_ESCALATION_CONSUMED = 1u << 1,
		UINC_FATAL = 1u << 2,
		UINC_FIRE = 1u << 3,
		UINC_AI_ACCIDENTAL = 1u << 4
	};

	// Matches IonStormClass WeatherSystemType in ion.cpp.
	constexpr int WSYS_CLEAR = 0;
	constexpr int WSYS_OVERCAST = 1;
	constexpr int WSYS_LIGHT = 2;
	constexpr int WSYS_HEAVY = 3;
	constexpr int WSYS_ION = 4;
	constexpr int WSYS_DUST = 5;
	constexpr int WSYS_STORM = 6;

	struct SectorCell {
		uint16_t CombatHeat = 0u;
		uint16_t FireHeat = 0u;
		uint16_t TibContam = 0u;
		uint16_t AllClearTicks = 600u;
		int16_t ThreatVecX = 0;				// Q8 (-256..256) pointing toward threat origin.
		int16_t ThreatVecY = 0;
		int16_t ThreatOriginX = -1;			// Cell X of strongest recent threat.
		int16_t ThreatOriginY = -1;
		uint8_t CordonCount = 0u;
		uint8_t ArmedUnitCount = 0u;		// Uncloaked armed units seen in sliced sweep.
		uint16_t Flags = SFLAG_ALL_CLEAR;
	};

	struct GradeCrossingDef {
		int16_t CellX = 0;
		int16_t CellY = 0;
		int16_t SpanMinX = 0;
		int16_t SpanMinY = 0;
		int16_t SpanMaxX = 0;
		int16_t SpanMaxY = 0;
		uint8_t Flags = XFLAG_NONE;
		uint8_t TrackCount = 1u;
	};

	struct CrossingRuntime {
		uint32_t WarnStartFrame = 0u;
		uint16_t ClearHoldTicks = 0u;
		uint8_t MinDistCells = 255u;
		uint8_t TrainDir8 = 0u;
		uint8_t Flags = XFLAG_NONE;
		uint8_t PendingFlags = XFLAG_NONE;
		uint8_t PendingMinDist = 255u;
		uint8_t PendingDir8 = 0u;
	};

	struct TransitHubDef {
		int32_t BuildingID = -1;
		int16_t CellX = 0;
		int16_t CellY = 0;
		int16_t DoorCellX = 0;
		int16_t DoorCellY = 0;
		uint16_t Demand = 0u;
		uint8_t HubType = THUB_NONE;
		uint8_t WardID = 0u;
	};

	struct TransitArrivalEvent {
		int16_t HubIndex = -1;
		int16_t CellX = 0;
		int16_t CellY = 0;
		uint32_t Frame = 0u;
		uint8_t PassengerCount = 0u;
		uint8_t Kind = 0u;					// 0=Rail, 1=Subway, 2=Bus/Shuttle
		uint8_t ConsumedMask = 0u;
		uint8_t Active = 0u;
	};

	struct UrbanIncident {
		uint8_t Kind = 0u;
		uint8_t Severity = 0u;
		uint8_t Flags = UINC_NONE;
		uint8_t Reserved = 0u;
		int16_t InstigatorHouse = -1;
		int16_t AttackerRTTI = 0;			// Real RTTIType (fixes C-06).
		int32_t AttackerID = -1;			// Real Fetch_ID() (fixes C-06).
		int32_t X = 0;						// Leptons.
		int32_t Y = 0;
		uint32_t Frame = 0u;
	};

	struct DistrictAlert {
		uint16_t HeatPeak = 0u;
		uint16_t AllClearTicks = 600u;
		uint16_t RecentIncidents = 0u;
		uint8_t Level = static_cast<uint8_t>(DistrictAlertLevel::Calm);
		uint8_t ActiveCordons = 0u;
	};

	struct ScenarioOverrides {
		EnabledOverride Enabled = EnabledOverride::Auto;
		BaseFenceSyncMode FenceSyncMode = BaseFenceSyncMode::Tight;
		int8_t DensityPercent = -1;			// -1 = auto, 0..127 (or clamped 0..100+ via scaled percent)
		int8_t CrowdModeOverride = -1;		// -1 = auto, else CrowdMath::ModeOverride (0..3)
		EnabledOverride RailEnabled = EnabledOverride::Auto;
		int8_t BrakeForHeavy = -1;			// -1 = auto, 0 = crush, 1 = brake
		int8_t RailDensity = -1;
		uint8_t ExcludeWaypointCount = 0u;
		std::array<int16_t, MAX_EXCLUDED_WAYPOINTS> ExcludeCorridorWaypoints{};
		EnabledOverride RoadEnabled = EnabledOverride::Auto;
		int8_t RoadDensity = -1;
		int8_t RespondersEnabled = -1;		// -1 = auto, 0 = off, 1 = on
	};

	struct LocalGeoSectorSummary {
		int16_t SectorX = 0;
		int16_t SectorY = 0;
		uint16_t VisibleLayerBits = 0u;
		uint16_t VisibleCombatHeat = 0u;
		uint16_t VisibleFireHeat = 0u;
		uint8_t VisibleDistrictAlert = 0u;
		uint8_t Valid = 0u;
	};

	struct LocalBaseBox {
		int16_t MinX = 0;
		int16_t MinY = 0;
		int16_t MaxX = 0;
		int16_t MaxY = 0;
		int8_t HouseIndex = -1;
		uint8_t Pad = 0u;
	};

	struct LocalGeoView {
		uint32_t Frame = 0u;
		int16_t CamMinCellX = 0;
		int16_t CamMinCellY = 0;
		int16_t CamMaxCellX = 0;
		int16_t CamMaxCellY = 0;
		uint8_t SectorCount = 0u;
		uint8_t BaseBoxCount = 0u;
		std::array<LocalGeoSectorSummary, MAX_LOCAL_GEO_SECTORS> Sectors{};
		std::array<LocalBaseBox, MAX_LOCAL_BASE_BOXES> VisibleBases{};
	};

	struct PresentationSnapshot {
		uint32_t TickFrame = 0u;
		Capability Cap = Capability::Disabled;
		DiurnalRegime Diurnal = DiurnalRegime::Midday;
		WeatherRegime Weather = WeatherRegime::Clear;
		int16_t HourMinutes = 720;			// 0..1439
		int16_t CloudLevel = 0;				// 0..1024
		int16_t RainLevel = 0;				// 0..1024
		int16_t DustLevel = 0;				// 0..1024
		int16_t MorningFogLevel = 0;		// 0..1024
		int8_t WeatherSystemType = 0;
		uint8_t IonApproaching = 0u;
		uint8_t IonActive = 0u;
		uint8_t PostStormInspectPending = 0u;
		uint8_t CrossingCount = 0u;
		uint8_t ActiveCrossingCount = 0u;
		std::array<GradeCrossingDef, MAX_GRADE_CROSSINGS> Crossings{};
		std::array<CrossingRuntime, MAX_GRADE_CROSSINGS> CrossingStates{};
		LocalGeoView LocalGeo{};
	};

	inline uint32_t Mix_U32(uint32_t h, uint32_t v)
	{
		h ^= v + 0x9E3779B9u + (h << 6) + (h >> 2);
		return h;
	}

	inline uint32_t Int_Sqrt_U64(uint64_t v)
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

	inline bool Str_Eq_NoCase(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return false;
		}
		while (*a != '\0' && *b != '\0') {
			if (std::tolower(static_cast<unsigned char>(*a++)) != std::tolower(static_cast<unsigned char>(*b++))) {
				return false;
			}
		}
		return *a == *b;
	}

	inline bool Str_Eq_NoCase_Len(char const * a, int len, char const * b)
	{
		if (a == nullptr || b == nullptr || len < 0) {
			return false;
		}
		int i = 0;
		while (i < len && b[i] != '\0') {
			if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
				return false;
			}
			++i;
		}
		return i == len && b[i] == '\0';
	}

	inline EnabledOverride Parse_Enabled_Override(char const * value)
	{
		if (value == nullptr || *value == '\0') {
			return EnabledOverride::Auto;
		}
		while (*value == ' ' || *value == '\t') {
			++value;
		}
		if (Str_Eq_NoCase(value, "yes") || Str_Eq_NoCase(value, "true") || Str_Eq_NoCase(value, "on") || Str_Eq_NoCase(value, "1")) {
			return EnabledOverride::Yes;
		}
		if (Str_Eq_NoCase(value, "no") || Str_Eq_NoCase(value, "false") || Str_Eq_NoCase(value, "off") || Str_Eq_NoCase(value, "0")) {
			return EnabledOverride::No;
		}
		return EnabledOverride::Auto;
	}

	inline bool Is_Known_Enabled_Override(char const * value)
	{
		if (value == nullptr || *value == '\0') {
			return false;
		}
		while (*value == ' ' || *value == '\t') {
			++value;
		}
		return Str_Eq_NoCase(value, "auto")
			|| Str_Eq_NoCase(value, "yes") || Str_Eq_NoCase(value, "true") || Str_Eq_NoCase(value, "on") || Str_Eq_NoCase(value, "1")
			|| Str_Eq_NoCase(value, "no") || Str_Eq_NoCase(value, "false") || Str_Eq_NoCase(value, "off") || Str_Eq_NoCase(value, "0");
	}

	inline BaseFenceSyncMode Parse_Base_Fence_Sync_Mode(char const * value)
	{
		if (value == nullptr) {
			return BaseFenceSyncMode::Tight;
		}
		while (*value == ' ' || *value == '\t') {
			++value;
		}
		if (Str_Eq_NoCase(value, "strict_fog") || Str_Eq_NoCase(value, "strict") || Str_Eq_NoCase(value, "fog")) {
			return BaseFenceSyncMode::StrictFog;
		}
		return BaseFenceSyncMode::Tight;
	}

	inline bool Is_Known_Base_Fence_Sync_Mode(char const * value)
	{
		if (value == nullptr || *value == '\0') {
			return false;
		}
		while (*value == ' ' || *value == '\t') {
			++value;
		}
		return Str_Eq_NoCase(value, "tight")
			|| Str_Eq_NoCase(value, "strict_fog") || Str_Eq_NoCase(value, "strict") || Str_Eq_NoCase(value, "fog");
	}

	inline bool Is_Known_Crowd_Mode_Name(char const * value)
	{
		if (value == nullptr || *value == '\0') {
			return false;
		}
		while (*value == ' ' || *value == '\t') {
			++value;
		}
		return Str_Eq_NoCase(value, "auto")
			|| Str_Eq_NoCase(value, "none") || Str_Eq_NoCase(value, "off") || Str_Eq_NoCase(value, "no")
			|| Str_Eq_NoCase(value, "sparse") || Str_Eq_NoCase(value, "low")
			|| Str_Eq_NoCase(value, "rich") || Str_Eq_NoCase(value, "high")
			|| Str_Eq_NoCase(value, "dense") || Str_Eq_NoCase(value, "full");
	}

	inline uint8_t Parse_Waypoint_List(char const * csv, int16_t * out_ids, int max_count)
	{
		if (csv == nullptr || out_ids == nullptr || max_count <= 0) {
			return 0u;
		}
		uint8_t count = 0u;
		char const * p = csv;
		while (*p != '\0' && static_cast<int>(count) < max_count) {
			while (*p == ' ' || *p == '\t' || *p == ',' || *p == ';') {
				++p;
			}
			if (*p == '\0') {
				break;
			}
			bool neg = false;
			if (*p == '-') {
				neg = true;
				++p;
			} else if (*p == '+') {
				++p;
			}
			if (*p < '0' || *p > '9') {
				while (*p != '\0' && *p != ',' && *p != ';') {
					++p;
				}
				continue;
			}
			int val = 0;
			while (*p >= '0' && *p <= '9') {
				val = val * 10 + (*p - '0');
				if (val > 30000) {
					val = 30000;
				}
				++p;
			}
			if (!neg && val >= 0) {
				out_ids[count++] = static_cast<int16_t>(val);
			}
			while (*p != '\0' && *p != ',' && *p != ';') {
				++p;
			}
		}
		return count;
	}

	inline DiurnalRegime Classify_Diurnal_Regime(int hour_minutes)
	{
		int const m = std::clamp(hour_minutes, 0, 1439);
		if (m < 5 * 60) {
			return DiurnalRegime::Night;
		}
		if (m < 7 * 60) {
			return DiurnalRegime::Dawn;
		}
		if (m < 10 * 60) {
			return DiurnalRegime::MorningRush;
		}
		if (m < 16 * 60 + 30) {
			return DiurnalRegime::Midday;
		}
		if (m < 20 * 60) {
			return DiurnalRegime::EveningRush;
		}
		if (m < 22 * 60) {
			return DiurnalRegime::Evening;
		}
		return DiurnalRegime::Night;
	}

	inline WeatherRegime Classify_Weather_Regime(
		int sys_type,
		int rain_1024,
		int dust_1024,
		int cloud_1024,
		int morning_fog_1024,
		bool ion_approaching,
		bool ion_active,
		bool is_snow)
	{
		if (ion_active) {
			return WeatherRegime::IonStorm;
		}
		if (ion_approaching) {
			return WeatherRegime::IonApproaching;
		}
		if (dust_1024 >= 260) {
			return is_snow ? WeatherRegime::Blizzard : WeatherRegime::DustStorm;
		}
		if (rain_1024 >= 600 || sys_type == WSYS_HEAVY || sys_type == WSYS_STORM) {
			return WeatherRegime::HeavyRain;
		}
		if (rain_1024 >= 80 || sys_type == WSYS_LIGHT) {
			return WeatherRegime::LightRain;
		}
		if (morning_fog_1024 >= 240) {
			return WeatherRegime::MorningFog;
		}
		if (cloud_1024 >= 450 || sys_type == WSYS_OVERCAST) {
			return WeatherRegime::Overcast;
		}
		return WeatherRegime::Clear;
	}

	inline bool Is_Severe_Weather(WeatherRegime w)
	{
		return w == WeatherRegime::IonStorm
			|| w == WeatherRegime::HeavyRain
			|| w == WeatherRegime::Blizzard
			|| w == WeatherRegime::DustStorm;
	}

	inline void Decay_Sector(SectorCell & sc)
	{
		if (sc.CombatHeat > 0u) {
			uint16_t const drop = static_cast<uint16_t>(std::max(3, static_cast<int>(sc.CombatHeat) / 80));
			sc.CombatHeat = (sc.CombatHeat > drop) ? static_cast<uint16_t>(sc.CombatHeat - drop) : 0u;
		}
		if (sc.FireHeat > 0u) {
			uint16_t const drop = static_cast<uint16_t>(std::max(5, static_cast<int>(sc.FireHeat) / 60));
			sc.FireHeat = (sc.FireHeat > drop) ? static_cast<uint16_t>(sc.FireHeat - drop) : 0u;
		}
		if (sc.CombatHeat == 0u) {
			sc.ThreatVecX = static_cast<int16_t>((sc.ThreatVecX * 3) / 4);
			sc.ThreatVecY = static_cast<int16_t>((sc.ThreatVecY * 3) / 4);
			if (sc.ThreatVecX > -4 && sc.ThreatVecX < 4) sc.ThreatVecX = 0;
			if (sc.ThreatVecY > -4 && sc.ThreatVecY < 4) sc.ThreatVecY = 0;
			if (sc.ThreatVecX == 0 && sc.ThreatVecY == 0) {
				sc.ThreatOriginX = -1;
				sc.ThreatOriginY = -1;
			}
		}

		// Hysteresis band [120..219]: pause AllClearTicks without thrashing to 0 or climbing prematurely.
		if (sc.CombatHeat >= 220u || sc.FireHeat >= 100u) {
			sc.AllClearTicks = 0u;
		} else if (sc.CombatHeat < 120u && sc.FireHeat == 0u) {
			if (sc.AllClearTicks < static_cast<uint16_t>(MAX_ALL_CLEAR_TICKS)) {
				++sc.AllClearTicks;
			}
		}

		uint16_t flags = SFLAG_NONE;
		if (sc.CombatHeat >= 120u) {
			flags |= SFLAG_ACTIVE_COMBAT;
		}
		if (sc.FireHeat >= 60u) {
			flags |= SFLAG_ACTIVE_FIRE;
		}
		if (sc.TibContam >= 64u) {
			flags |= SFLAG_TIB_CONTAM;
		}
		if (sc.CordonCount > 0u) {
			flags |= SFLAG_CORDON;
		}
		if (sc.ArmedUnitCount > 0u) {
			flags |= SFLAG_MILITARY_PRESENCE;
		}
		if (sc.CombatHeat < 220u && sc.FireHeat == 0u && sc.AllClearTicks >= 90u) {
			flags |= SFLAG_ALL_CLEAR;
		}
		sc.Flags = flags;
	}

	inline void Add_Sector_Heat(
		SectorCell * grid,
		int sw,
		int sh,
		int origin_cell_x,
		int origin_cell_y,
		int cell_x,
		int cell_y,
		int radius_cells,
		int combat_add,
		int fire_add)
	{
		if (grid == nullptr || sw <= 0 || sh <= 0 || radius_cells <= 0) {
			return;
		}
		if (combat_add <= 0 && fire_add <= 0) {
			return;
		}
		int const min_sx = std::max(0, (cell_x - radius_cells - origin_cell_x) / SECTOR_CELLS);
		int const max_sx = std::min(sw - 1, (cell_x + radius_cells - origin_cell_x) / SECTOR_CELLS);
		int const min_sy = std::max(0, (cell_y - radius_cells - origin_cell_y) / SECTOR_CELLS);
		int const max_sy = std::min(sh - 1, (cell_y + radius_cells - origin_cell_y) / SECTOR_CELLS);
		int const eff_r = radius_cells + (SECTOR_CELLS / 2);

		for (int sy = min_sy; sy <= max_sy; ++sy) {
			int const sc_cy = origin_cell_y + sy * SECTOR_CELLS + (SECTOR_CELLS / 2);
			for (int sx = min_sx; sx <= max_sx; ++sx) {
				int const sc_cx = origin_cell_x + sx * SECTOR_CELLS + (SECTOR_CELLS / 2);
				int const dx = cell_x - sc_cx;
				int const dy = cell_y - sc_cy;
				int const dist = static_cast<int>(Int_Sqrt_U64(
					static_cast<uint64_t>(static_cast<int64_t>(dx) * static_cast<int64_t>(dx))
					+ static_cast<uint64_t>(static_cast<int64_t>(dy) * static_cast<int64_t>(dy))));
				if (dist > eff_r) {
					continue;
				}
				int const weight_256 = std::clamp(((eff_r - dist) * 256) / std::max(1, eff_r), 32, 256);
				SectorCell & sc = grid[sy * sw + sx];
				if (combat_add > 0) {
					int const delta = (combat_add * weight_256) / 256;
					int const next = std::min(MAX_HEAT, static_cast<int>(sc.CombatHeat) + delta);
					if (delta >= 20 || sc.CombatHeat == 0u) {
						if (dist > 0) {
							int const vx = std::clamp((dx * 256) / dist, -256, 256);
							int const vy = std::clamp((dy * 256) / dist, -256, 256);
							sc.ThreatVecX = static_cast<int16_t>((static_cast<int>(sc.ThreatVecX) + vx) / 2);
							sc.ThreatVecY = static_cast<int16_t>((static_cast<int>(sc.ThreatVecY) + vy) / 2);
						}
						sc.ThreatOriginX = static_cast<int16_t>(cell_x);
						sc.ThreatOriginY = static_cast<int16_t>(cell_y);
					}
					sc.CombatHeat = static_cast<uint16_t>(next);
					if (sc.CombatHeat >= 220u) {
						sc.AllClearTicks = 0u;
						sc.Flags |= SFLAG_ACTIVE_COMBAT;
						sc.Flags &= static_cast<uint16_t>(~SFLAG_ALL_CLEAR);
					}
				}
				if (fire_add > 0) {
					int const delta = (fire_add * weight_256) / 256;
					sc.FireHeat = static_cast<uint16_t>(std::min(MAX_HEAT, static_cast<int>(sc.FireHeat) + delta));
					if (sc.FireHeat >= 100u) {
						sc.AllClearTicks = 0u;
						sc.Flags |= SFLAG_ACTIVE_FIRE;
						sc.Flags &= static_cast<uint16_t>(~SFLAG_ALL_CLEAR);
					}
				}
			}
		}
	}

	inline SceneThreatLevel Evaluate_Scene_Threat(SectorCell const & sc)
	{
		if (sc.CombatHeat >= 600u) {
			return SceneThreatLevel::Hot;
		}
		if (sc.CombatHeat < 220u && sc.AllClearTicks >= 90u) {
			return SceneThreatLevel::Clear;
		}
		return SceneThreatLevel::Cautious;
	}

	inline void Update_District_Alert(
		DistrictAlert & da,
		uint16_t max_combat_heat,
		uint16_t max_fire_heat,
		uint16_t min_all_clear,
		uint8_t cordon_count,
		uint16_t recent_incidents)
	{
		da.HeatPeak = max_combat_heat;
		da.AllClearTicks = min_all_clear;
		da.ActiveCordons = cordon_count;
		da.RecentIncidents = recent_incidents;

		// Compute immediate upgrade floor from local ward heat/incidents ONLY (Rule S3).
		uint8_t desired = static_cast<uint8_t>(DistrictAlertLevel::Calm);
		if (max_combat_heat >= 650u || recent_incidents >= 6u) {
			desired = static_cast<uint8_t>(DistrictAlertLevel::Lockdown);
		} else if (max_combat_heat >= 350u || max_fire_heat >= 300u || recent_incidents >= 2u || cordon_count > 0u) {
			desired = static_cast<uint8_t>(DistrictAlertLevel::Emergency);
		} else if (max_combat_heat >= 140u || max_fire_heat >= 120u || recent_incidents >= 1u) {
			desired = static_cast<uint8_t>(DistrictAlertLevel::Caution);
		}

		if (desired >= da.Level) {
			da.Level = desired;
			return;
		}

		// Step down with hysteresis once this local district cools down.
		if (da.Level == static_cast<uint8_t>(DistrictAlertLevel::Lockdown)) {
			if (max_combat_heat < 450u && min_all_clear >= 150u) {
				da.Level = static_cast<uint8_t>(DistrictAlertLevel::Emergency);
			}
		} else if (da.Level == static_cast<uint8_t>(DistrictAlertLevel::Emergency)) {
			if (max_combat_heat < 200u && max_fire_heat < 80u && cordon_count == 0u && min_all_clear >= 300u) {
				da.Level = static_cast<uint8_t>(DistrictAlertLevel::Caution);
			}
		} else if (da.Level == static_cast<uint8_t>(DistrictAlertLevel::Caution)) {
			if (max_combat_heat < 80u && max_fire_heat == 0u && recent_incidents == 0u && min_all_clear >= 450u) {
				da.Level = static_cast<uint8_t>(DistrictAlertLevel::Calm);
			}
		}
	}

	inline void Finalize_Crossing_Slot(GradeCrossingDef const & def, CrossingRuntime & rt, uint32_t frame)
	{
		bool const was_active = (rt.Flags & XFLAG_ACTIVE) != 0u;
		uint8_t const warn_bits = static_cast<uint8_t>(rt.PendingFlags & (XFLAG_WARN_MANAGED | XFLAG_WARN_PREPLACED));
		uint8_t const guard_bit = static_cast<uint8_t>(def.Flags & XFLAG_HAS_GUARD_PROP);

		if (warn_bits != 0u) {
			rt.ClearHoldTicks = static_cast<uint16_t>(CROSSING_CLEAR_HOLD);
			rt.MinDistCells = rt.PendingMinDist;
			rt.TrainDir8 = rt.PendingDir8;
			rt.Flags = static_cast<uint8_t>(warn_bits | XFLAG_ACTIVE | guard_bit);
			if (!was_active) {
				rt.WarnStartFrame = frame;
				rt.Flags |= XFLAG_RISING_EDGE;
			}
		} else if (rt.ClearHoldTicks > 0u) {
			--rt.ClearHoldTicks;
			rt.MinDistCells = 255u;
			rt.Flags = static_cast<uint8_t>(XFLAG_ACTIVE | guard_bit);
		} else {
			rt.MinDistCells = 255u;
			rt.Flags = guard_bit;
		}

		rt.PendingFlags = XFLAG_NONE;
		rt.PendingMinDist = 255u;
		rt.PendingDir8 = 0u;
	}

	/// <summary>
	/// Computes building-facing-oriented doorway cell (supports _N/_E/_S/_W and trailing N/E/S/W
	/// suffixes on Tokyo stations; unsuffixed stations default to South +Y).
	/// </summary>
	inline void Compute_Oriented_Door_Cell(
		int origin_x,
		int origin_y,
		int width,
		int height,
		char const * ini_name,
		int16_t & out_door_x,
		int16_t & out_door_y)
	{
		int const bw = std::max(1, width);
		int const bh = std::max(1, height);
		char dir = 'S';

		if (ini_name != nullptr && ini_name[0] != '\0') {
			size_t const len = std::strlen(ini_name);
			if (len >= 3u) {
				char const last = static_cast<char>(std::toupper(static_cast<unsigned char>(ini_name[len - 1u])));
				char const prev = static_cast<char>(std::toupper(static_cast<unsigned char>(ini_name[len - 2u])));
				if (prev == '_' && (last == 'N' || last == 'E' || last == 'S' || last == 'W')) {
					dir = last;
				} else {
					bool const digit_before = (prev >= '0' && prev <= '9');
					bool const is_tokyo_pref =
						(std::toupper(static_cast<unsigned char>(ini_name[0])) == 'T'
							&& std::toupper(static_cast<unsigned char>(ini_name[1])) == 'K')
						|| (std::toupper(static_cast<unsigned char>(ini_name[0])) == 'J'
							&& std::toupper(static_cast<unsigned char>(ini_name[1])) == 'P');
					if ((digit_before || (is_tokyo_pref && len >= 7u))
						&& (last == 'N' || last == 'E' || last == 'S' || last == 'W')) {
						dir = last;
					}
				}
			}
		}

		switch (dir) {
			case 'N':
				out_door_x = static_cast<int16_t>(origin_x + bw / 2);
				out_door_y = static_cast<int16_t>(origin_y - 1);
				break;
			case 'E':
				out_door_x = static_cast<int16_t>(origin_x + bw);
				out_door_y = static_cast<int16_t>(origin_y + bh / 2);
				break;
			case 'W':
				out_door_x = static_cast<int16_t>(origin_x - 1);
				out_door_y = static_cast<int16_t>(origin_y + bh / 2);
				break;
			case 'S':
			default:
				out_door_x = static_cast<int16_t>(origin_x + bw / 2);
				out_door_y = static_cast<int16_t>(origin_y + bh);
				break;
		}
	}

	/// <summary>
	/// Remaps serialized CrossingRuntime states onto rebuilt GradeCrossingDefs by cell key
	/// (exact center cell first, then overlapping crossing span) so cratered crossings or index
	/// shifts during save/load never scramble crossing states or active GF_CROSSING_LOCK masks.
	/// </summary>
	inline void Remap_Crossings_By_Cell_Key(
		GradeCrossingDef const * saved_defs,
		CrossingRuntime const * saved_states,
		uint8_t saved_count,
		GradeCrossingDef const * rebuilt_defs,
		CrossingRuntime * out_states,
		uint8_t rebuilt_count)
	{
		if (rebuilt_defs == nullptr || out_states == nullptr) {
			return;
		}
		bool consumed[MAX_GRADE_CROSSINGS] = {};
		uint8_t const s_lim = std::min<uint8_t>(saved_count, static_cast<uint8_t>(MAX_GRADE_CROSSINGS));
		uint8_t const r_lim = std::min<uint8_t>(rebuilt_count, static_cast<uint8_t>(MAX_GRADE_CROSSINGS));

		for (uint8_t ri = 0u; ri < r_lim; ++ri) {
			GradeCrossingDef const & rd = rebuilt_defs[ri];
			CrossingRuntime & dst = out_states[ri];
			dst = CrossingRuntime{};
			uint8_t const guard_bit = static_cast<uint8_t>(rd.Flags & XFLAG_HAS_GUARD_PROP);
			dst.Flags = guard_bit;

			if (saved_defs == nullptr || saved_states == nullptr || s_lim == 0u) {
				continue;
			}

			int best_si = -1;
			int best_dist = 0x7FFF;
			for (uint8_t si = 0u; si < s_lim; ++si) {
				if (consumed[si]) continue;
				GradeCrossingDef const & sd = saved_defs[si];
				if (sd.CellX == rd.CellX && sd.CellY == rd.CellY) {
					best_si = static_cast<int>(si);
					best_dist = 0;
					break;
				}
				bool const spans_overlap = (sd.SpanMaxX >= rd.SpanMinX && sd.SpanMinX <= rd.SpanMaxX
					&& sd.SpanMaxY >= rd.SpanMinY && sd.SpanMinY <= rd.SpanMaxY);
				bool const center_inside = (sd.CellX >= rd.SpanMinX && sd.CellX <= rd.SpanMaxX
					&& sd.CellY >= rd.SpanMinY && sd.CellY <= rd.SpanMaxY)
					|| (rd.CellX >= sd.SpanMinX && rd.CellX <= sd.SpanMaxX
						&& rd.CellY >= sd.SpanMinY && rd.CellY <= sd.SpanMaxY);
				if (spans_overlap || center_inside) {
					int const dx = sd.CellX >= rd.CellX ? (sd.CellX - rd.CellX) : (rd.CellX - sd.CellX);
					int const dy = sd.CellY >= rd.CellY ? (sd.CellY - rd.CellY) : (rd.CellY - sd.CellY);
					int const d = dx > dy ? dx : dy;
					if (d < best_dist) {
						best_dist = d;
						best_si = static_cast<int>(si);
					}
				}
			}

			if (best_si >= 0) {
				consumed[best_si] = true;
				dst = saved_states[best_si];
				dst.PendingFlags = XFLAG_NONE;
				dst.PendingMinDist = 255u;
				dst.PendingDir8 = 0u;
				dst.Flags = static_cast<uint8_t>((dst.Flags & ~XFLAG_HAS_GUARD_PROP) | guard_bit);
			}
		}
	}

	/// <summary>
	/// Restores serialized TransitHubDef::Demand values onto rebuilt hubs by BuildingID first,
	/// falling back to exact (CellX, CellY) match, preserving save/load SIMCRC parity.
	/// </summary>
	inline void Restore_Transit_Hub_Demands(
		TransitHubDef const * saved_hubs,
		uint8_t saved_count,
		TransitHubDef * rebuilt_hubs,
		uint8_t rebuilt_count)
	{
		if (saved_hubs == nullptr || rebuilt_hubs == nullptr || saved_count == 0u || rebuilt_count == 0u) {
			return;
		}
		bool consumed[MAX_TRANSIT_HUBS] = {};
		uint8_t const s_lim = std::min<uint8_t>(saved_count, static_cast<uint8_t>(MAX_TRANSIT_HUBS));
		uint8_t const r_lim = std::min<uint8_t>(rebuilt_count, static_cast<uint8_t>(MAX_TRANSIT_HUBS));

		for (uint8_t ri = 0u; ri < r_lim; ++ri) {
			TransitHubDef & rh = rebuilt_hubs[ri];
			int match = -1;
			if (rh.BuildingID >= 0) {
				for (uint8_t si = 0u; si < s_lim; ++si) {
					if (!consumed[si] && saved_hubs[si].BuildingID >= 0 && saved_hubs[si].BuildingID == rh.BuildingID) {
						match = static_cast<int>(si);
						break;
					}
				}
			}
			if (match < 0) {
				for (uint8_t si = 0u; si < s_lim; ++si) {
					if (!consumed[si] && saved_hubs[si].CellX == rh.CellX && saved_hubs[si].CellY == rh.CellY) {
						match = static_cast<int>(si);
						break;
					}
				}
			}
			if (match >= 0) {
				consumed[match] = true;
				rh.Demand = saved_hubs[match].Demand;
			}
		}
	}

	/// <summary>
	/// Pure-integer deterministic crowd density percentage (0..100) for presentation-safe audio
	/// modulation (Env_UrbanDay / Env_UrbanNight) based on capability, diurnal band, weather,
	/// INI overrides, suppression ratio, and synced civilian activity.
	/// </summary>
	inline int Compute_Crowd_Density_Percent(
		Capability cap,
		DiurnalRegime diurnal,
		WeatherRegime weather,
		int effective_crowd_mode,
		int density_override_pct,
		int suppressed_pct,
		bool sim_crowd_active,
		int active_civilians)
	{
		if (cap != Capability::FullUrban) {
			return 0;
		}
		// CrowdMath::MODE_NONE == 1, MODE_SPARSE == 2, MODE_RICH == 3, MODE_AUTO == 0.
		if (effective_crowd_mode == 1) {
			return 0;
		}

		int pct = 85;
		switch (diurnal) {
			case DiurnalRegime::MorningRush:
			case DiurnalRegime::EveningRush: pct = 100; break;
			case DiurnalRegime::Midday:      pct = 85;  break;
			case DiurnalRegime::Evening:     pct = 65;  break;
			case DiurnalRegime::Dawn:        pct = 45;  break;
			case DiurnalRegime::Night:       pct = 25;  break;
			default:                         pct = 75;  break;
		}

		int wx_scale = 100;
		switch (weather) {
			case WeatherRegime::IonStorm:
			case WeatherRegime::Blizzard:
			case WeatherRegime::DustStorm:      wx_scale = 10;  break;
			case WeatherRegime::IonApproaching:
			case WeatherRegime::HeavyRain:      wx_scale = 35;  break;
			case WeatherRegime::LightRain:
			case WeatherRegime::MorningFog:     wx_scale = 75;  break;
			case WeatherRegime::Overcast:
			case WeatherRegime::Clear:
			default:                            wx_scale = 100; break;
		}
		pct = (pct * wx_scale) / 100;

		if (effective_crowd_mode == 2) {
			pct = (pct * 50) / 100;
		}
		if (density_override_pct >= 0) {
			pct = (pct * std::clamp(density_override_pct, 0, 127)) / 100;
		}

		int const unsup_scale = std::clamp(100 - std::clamp(suppressed_pct, 0, 100), 15, 100);
		pct = (pct * unsup_scale) / 100;

		if (sim_crowd_active) {
			int const live_pct = std::clamp((std::max(0, active_civilians) * 100) / 48, 0, 100);
			pct = (pct * 60 + live_pct * 40) / 100;
		}
		return std::clamp(pct, 0, 100);
	}

	/// <summary>
	/// Client-local shroud/fog visibility filter for PresentationSnapshot::LocalGeo (Rule S5).
	/// Pure-integer template usable in both engine presentation export and standalone unit tests.
	///
	/// `is_cell_visible(cx, cy)`       : true when cell is currently unshrouded and unfogged to local player.
	/// `is_base_known(min_x, min_y, max_x, max_y, house_idx)`:
	///     true when local player owns/allies the house OR has seen/fog-recorded a structure of that base.
	/// </summary>
	template<typename CellVisFn, typename BaseKnownFn>
	inline void Build_Local_Geo_View(
		LocalGeoView & out,
		uint32_t frame,
		int origin_cell_x,
		int origin_cell_y,
		int sector_w,
		int sector_h,
		int cam_min_cx,
		int cam_min_cy,
		int cam_max_cx,
		int cam_max_cy,
		SectorCell const * sectors,
		uint16_t const * sector_geo_bits,
		uint16_t base_layer_mask,
		DistrictAlert const * districts,
		int district_w,
		int district_h,
		LocalBaseBox const * raw_bases,
		int raw_base_count,
		CellVisFn && is_cell_visible,
		BaseKnownFn && is_base_known)
	{
		out = LocalGeoView{};
		out.Frame = frame;
		out.CamMinCellX = static_cast<int16_t>(cam_min_cx);
		out.CamMinCellY = static_cast<int16_t>(cam_min_cy);
		out.CamMaxCellX = static_cast<int16_t>(cam_max_cx);
		out.CamMaxCellY = static_cast<int16_t>(cam_max_cy);

		if (sector_w <= 0 || sector_h <= 0 || sectors == nullptr) {
			return;
		}

		// Filter base clusters strictly through local player knowledge (zero shroud/fog leak).
		if (raw_bases != nullptr && raw_base_count > 0) {
			for (int i = 0; i < raw_base_count && static_cast<int>(out.BaseBoxCount) < MAX_LOCAL_BASE_BOXES; ++i) {
				LocalBaseBox const & b = raw_bases[i];
				if (b.MaxX < cam_min_cx - 4 || b.MinX > cam_max_cx + 4
					|| b.MaxY < cam_min_cy - 4 || b.MinY > cam_max_cy + 4) {
					continue;
				}
				if (is_base_known(b.MinX, b.MinY, b.MaxX, b.MaxY, b.HouseIndex)) {
					out.VisibleBases[out.BaseBoxCount++] = b;
				}
			}
		}

		int const sx0 = std::clamp((cam_min_cx - origin_cell_x) / SECTOR_CELLS, 0, sector_w - 1);
		int const sy0 = std::clamp((cam_min_cy - origin_cell_y) / SECTOR_CELLS, 0, sector_h - 1);
		int const sx1 = std::clamp((cam_max_cx - origin_cell_x) / SECTOR_CELLS, 0, sector_w - 1);
		int const sy1 = std::clamp((cam_max_cy - origin_cell_y) / SECTOR_CELLS, 0, sector_h - 1);

		for (int sy = sy0; sy <= sy1 && static_cast<int>(out.SectorCount) < MAX_LOCAL_GEO_SECTORS; ++sy) {
			int const sc_min_y = origin_cell_y + sy * SECTOR_CELLS;
			int const sc_max_y = sc_min_y + SECTOR_CELLS - 1;
			for (int sx = sx0; sx <= sx1 && static_cast<int>(out.SectorCount) < MAX_LOCAL_GEO_SECTORS; ++sx) {
				int const sc_min_x = origin_cell_x + sx * SECTOR_CELLS;
				int const sc_max_x = sc_min_x + SECTOR_CELLS - 1;
				int const sc_cx = sc_min_x + (SECTOR_CELLS / 2);
				int const sc_cy = sc_min_y + (SECTOR_CELLS / 2);

				SectorCell const & sc = sectors[sy * sector_w + sx];
				LocalGeoSectorSummary & dst = out.Sectors[out.SectorCount++];
				dst.SectorX = static_cast<int16_t>(sx);
				dst.SectorY = static_cast<int16_t>(sy);
				dst.Valid = 1u;

				// Only expose combat/fire heat when the threat origin (or sector center if no origin) is locally visible.
				bool const center_vis = is_cell_visible(sc_cx, sc_cy);
				bool const origin_vis = (sc.ThreatOriginX >= 0 && sc.ThreatOriginY >= 0)
					? is_cell_visible(sc.ThreatOriginX, sc.ThreatOriginY)
					: center_vis;

				if (origin_vis) {
					dst.VisibleCombatHeat = sc.CombatHeat;
				}
				if (center_vis) {
					dst.VisibleFireHeat = sc.FireHeat;
				}

				uint16_t bits = (sector_geo_bits != nullptr) ? sector_geo_bits[sy * sector_w + sx] : 0u;
				// Strip enemy base fence bits unless a locally-known base overlaps this sector.
				if ((bits & base_layer_mask) != 0u) {
					bool known_overlap = false;
					for (uint8_t bi = 0u; bi < out.BaseBoxCount; ++bi) {
						LocalBaseBox const & b = out.VisibleBases[bi];
						if (b.MaxX + 4 >= sc_min_x && b.MinX - 4 <= sc_max_x
							&& b.MaxY + 4 >= sc_min_y && b.MinY - 4 <= sc_max_y) {
							known_overlap = true;
							break;
						}
					}
					if (!known_overlap) {
						bits &= static_cast<uint16_t>(~base_layer_mask);
					}
				}
				// Strip dynamic non-static combat/cordon bits if sector center isn't visible.
				if (!center_vis) {
					dst.VisibleLayerBits = static_cast<uint16_t>(bits & base_layer_mask);
				} else {
					dst.VisibleLayerBits = bits;
				}

				if (districts != nullptr && district_w > 0 && district_h > 0 && origin_vis) {
					int const dx = std::clamp((sc_cx - origin_cell_x) / DISTRICT_CELLS, 0, district_w - 1);
					int const dy = std::clamp((sc_cy - origin_cell_y) / DISTRICT_CELLS, 0, district_h - 1);
					dst.VisibleDistrictAlert = districts[dy * district_w + dx].Level;
				} else {
					dst.VisibleDistrictAlert = static_cast<uint8_t>(DistrictAlertLevel::Calm);
				}
			}
		}
	}

} // namespace UrbanDirectorMath
