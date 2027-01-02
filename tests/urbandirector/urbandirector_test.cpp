/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic unit tests for code/urbandirectormath.h:
//   - 16x16 DistrictAlert isolation (Rule S3) & alert hysteresis
//   - 8x8 ThreatSectorGrid heat accumulation, vector, and hysteresis decay
//   - CrossingRuntime CROSSING_CLEAR_HOLD (15 ticks) release hysteresis & WarnStartFrame
//   - LocalGeoView zero-shroud-leak client-local visibility filtering (Rule S5)
//   - DiurnalRegime, WeatherRegime, ScenarioOverrides INI parsing, SaveStamps::Urban_Director

#include "savestamps.h"
#include "urbandirectormath.h"
#include "urbangeofence.h"

#include <array>
#include <cstdio>
#include <vector>

namespace {

using namespace UrbanDirectorMath;
using namespace UrbanGeofence;

int Failures = 0;

void Check(bool cond, char const * desc)
{
	std::printf("%-74s %s\n", desc, cond ? "ok" : "FAILED");
	if (!cond) {
		++Failures;
	}
}

void Test_District_Alert_Isolation_And_Hysteresis(void)
{
	// 4x4 grid of 16x16 districts (covering 64x64 map).
	constexpr int DW = 4;
	constexpr int DH = 4;
	std::array<DistrictAlert, DW * DH> districts{};

	// Heavy firefight in district (0, 0) ONLY; district (3, 3) stays calm.
	Update_District_Alert(districts[0], 780u, 200u, 0u, 1u, 3u);
	Update_District_Alert(districts[3 * DW + 3], 0u, 0u, 600u, 0u, 0u);

	Check(districts[0].Level == static_cast<uint8_t>(DistrictAlertLevel::Lockdown),
		"heavy local combat escalates ward (0,0) to Lockdown");
	Check(districts[3 * DW + 3].Level == static_cast<uint8_t>(DistrictAlertLevel::Calm),
		"distant ward (3,3) stays strictly Calm (Rule S3 isolation)");

	// Hysteresis: brief drop in heat with low AllClearTicks does NOT prematurely clear Lockdown.
	Update_District_Alert(districts[0], 100u, 0u, 60u, 0u, 0u);
	Check(districts[0].Level == static_cast<uint8_t>(DistrictAlertLevel::Lockdown),
		"Lockdown holds during brief AllClearTicks < 150 hysteresis");

	// Sustained calm steps down cleanly Lockdown -> Emergency -> Caution -> Calm.
	Update_District_Alert(districts[0], 100u, 0u, 150u, 0u, 0u);
	Check(districts[0].Level == static_cast<uint8_t>(DistrictAlertLevel::Emergency),
		"Lockdown steps down to Emergency once AllClearTicks >= 150");
	Update_District_Alert(districts[0], 50u, 0u, 300u, 0u, 0u);
	Check(districts[0].Level == static_cast<uint8_t>(DistrictAlertLevel::Caution),
		"Emergency steps down to Caution once AllClearTicks >= 300");
	Update_District_Alert(districts[0], 0u, 0u, 450u, 0u, 0u);
	Check(districts[0].Level == static_cast<uint8_t>(DistrictAlertLevel::Calm),
		"Caution returns to Calm once AllClearTicks >= 450");
}

void Test_Threat_Sector_Grid_Hysteresis(void)
{
	constexpr int SW = 8;
	constexpr int SH = 8;
	std::vector<SectorCell> grid(SW * SH);

	Add_Sector_Heat(grid.data(), SW, SH, 0, 0, 20, 20, 8, 750, 0);
	SectorCell & hot = grid[2 * SW + 2]; // Sector covering cells 16..23.
	SectorCell const & distant = grid[7 * SW + 7];

	Check(hot.CombatHeat >= 600u && Evaluate_Scene_Threat(hot) == SceneThreatLevel::Hot,
		"Add_Sector_Heat pushes local sector into SceneThreatLevel::Hot");
	Check(hot.AllClearTicks == 0u && hot.ThreatOriginX == 20 && hot.ThreatOriginY == 20,
		"Add_Sector_Heat zeroes AllClearTicks and records ThreatOrigin");
	Check(distant.CombatHeat == 0u && Evaluate_Scene_Threat(distant) == SceneThreatLevel::Clear,
		"distant sector stays Clear with zero CombatHeat");

	// Decay until entering hysteresis band [120..219]: AllClearTicks stays 0!
	int ticks = 0;
	while (hot.CombatHeat >= 220u && ticks < 500) {
		Decay_Sector(hot);
		++ticks;
	}
	Check(hot.CombatHeat >= 120u && hot.CombatHeat < 220u && hot.AllClearTicks == 0u,
		"sector pauses AllClearTicks inside [120..219] hysteresis band");
	Check(Evaluate_Scene_Threat(hot) == SceneThreatLevel::Cautious,
		"cooling sector reports SceneThreatLevel::Cautious until AllClearTicks >= 90");

	// Continue decaying below 120 and hold for 90+ ticks -> transitions cleanly to Clear.
	while (Evaluate_Scene_Threat(hot) != SceneThreatLevel::Clear && ticks < 800) {
		Decay_Sector(hot);
		++ticks;
	}
	Check(Evaluate_Scene_Threat(hot) == SceneThreatLevel::Clear && hot.AllClearTicks >= 90u,
		"sector recovers cleanly to SceneThreatLevel::Clear after AllClearTicks >= 90");
}

void Test_Crossing_Release_Hysteresis(void)
{
	GradeCrossingDef def{};
	def.CellX = 24;
	def.CellY = 24;
	def.Flags = XFLAG_HAS_GUARD_PROP | XFLAG_AXIS_NS;
	CrossingRuntime rt{};

	// Tick 100: train posts managed crossing warning -> rising edge latches WarnStartFrame = 100.
	rt.PendingFlags = XFLAG_WARN_MANAGED;
	rt.PendingMinDist = 8u;
	rt.PendingDir8 = 2u;
	Finalize_Crossing_Slot(def, rt, 100u);
	Check((rt.Flags & XFLAG_ACTIVE) != 0u && (rt.Flags & XFLAG_RISING_EDGE) != 0u
		&& (rt.Flags & XFLAG_HAS_GUARD_PROP) != 0u && rt.WarnStartFrame == 100u,
		"rising edge activates crossing, latches WarnStartFrame, preserves guard prop flag");

	// Tick 101: train still approaching -> stays active, no longer rising edge, WarnStartFrame unchanged.
	rt.PendingFlags = XFLAG_WARN_MANAGED;
	rt.PendingMinDist = 6u;
	rt.PendingDir8 = 2u;
	Finalize_Crossing_Slot(def, rt, 101u);
	Check((rt.Flags & XFLAG_ACTIVE) != 0u && (rt.Flags & XFLAG_RISING_EDGE) == 0u && rt.WarnStartFrame == 100u,
		"sustained warning keeps WarnStartFrame without re-firing rising edge");

	// Train leaves: CROSSING_CLEAR_HOLD (15 ticks) keeps gates down for 15 ticks, releases on tick 16!
	for (int t = 0; t < CROSSING_CLEAR_HOLD; ++t) {
		Finalize_Crossing_Slot(def, rt, 102u + static_cast<uint32_t>(t));
		if ((rt.Flags & XFLAG_ACTIVE) == 0u) {
			Check(false, "crossing released before CROSSING_CLEAR_HOLD elapsed");
			return;
		}
	}
	Check((rt.Flags & XFLAG_ACTIVE) != 0u && rt.ClearHoldTicks == 0u,
		"crossing stays locked for full CROSSING_CLEAR_HOLD = 15 ticks");
	Finalize_Crossing_Slot(def, rt, 102u + CROSSING_CLEAR_HOLD);
	Check((rt.Flags & XFLAG_ACTIVE) == 0u && (rt.Flags & XFLAG_HAS_GUARD_PROP) != 0u,
		"crossing releases cleanly after CROSSING_CLEAR_HOLD expires");
}

void Test_Local_Geo_View_Zero_Shroud_Leak(void)
{
	constexpr int SW = 4;
	constexpr int SH = 4;
	constexpr int DW = 2;
	constexpr int DH = 2;

	std::vector<SectorCell> sectors(SW * SH);
	std::vector<uint16_t> geo_bits(SW * SH, GF_NONE);
	std::vector<DistrictAlert> districts(DW * DH);

	// Sector (0, 0) [cells 0..7] is VISIBLE friendly/known combat + visible base.
	sectors[0].CombatHeat = 680u;
	sectors[0].FireHeat = 240u;
	sectors[0].ThreatOriginX = 4;
	sectors[0].ThreatOriginY = 4;
	geo_bits[0] = GF_BASE_CORE | GF_BASE_BUFFER | GF_POLICE_CORDON;
	districts[0].Level = static_cast<uint8_t>(DistrictAlertLevel::Lockdown);

	// Sector (2, 2) [cells 16..23] is SHROUDED enemy expansion + shrouded firefight!
	sectors[2 * SW + 2].CombatHeat = 920u;
	sectors[2 * SW + 2].FireHeat = 400u;
	sectors[2 * SW + 2].ThreatOriginX = 20;
	sectors[2 * SW + 2].ThreatOriginY = 20;
	geo_bits[2 * SW + 2] = GF_BASE_CORE | GF_BASE_BUFFER | GF_POLICE_CORDON;
	districts[1 * DW + 1].Level = static_cast<uint8_t>(DistrictAlertLevel::Lockdown);

	LocalBaseBox raw_bases[2] = {
		{ 2, 2, 6, 6, 0, 0 },		// Friendly/known base (house 0)
		{ 18, 18, 22, 22, 1, 0 }	// Shrouded enemy base (house 1)
	};

	// Visibility oracle: cells with x < 12 && y < 12 are visible; everything >= 12 is shrouded!
	auto is_vis = [](int cx, int cy) { return cx < 12 && cy < 12; };
	auto is_known = [](int, int, int, int, int house) { return house == 0; };

	LocalGeoView view{};
	Build_Local_Geo_View(
		view, 500u, 0, 0, SW, SH, 0, 0, 31, 31,
		sectors.data(), geo_bits.data(), GF_BASE_MASK,
		districts.data(), DW, DH,
		raw_bases, 2, is_vis, is_known);

	Check(view.BaseBoxCount == 1u && view.VisibleBases[0].HouseIndex == 0,
		"LocalGeoView excludes shrouded enemy base from VisibleBases (Rule S5)");

	LocalGeoSectorSummary const * vis_sec = nullptr;
	LocalGeoSectorSummary const * shroud_sec = nullptr;
	for (uint8_t i = 0u; i < view.SectorCount; ++i) {
		if (view.Sectors[i].SectorX == 0 && view.Sectors[i].SectorY == 0) vis_sec = &view.Sectors[i];
		if (view.Sectors[i].SectorX == 2 && view.Sectors[i].SectorY == 2) shroud_sec = &view.Sectors[i];
	}
	Check(vis_sec != nullptr && vis_sec->VisibleCombatHeat == 680u && vis_sec->VisibleFireHeat == 240u
		&& (vis_sec->VisibleLayerBits & GF_BASE_CORE) != 0u
		&& vis_sec->VisibleDistrictAlert == static_cast<uint8_t>(DistrictAlertLevel::Lockdown),
		"LocalGeoView preserves locally visible base, heat, and district alert");

	Check(shroud_sec != nullptr && shroud_sec->VisibleCombatHeat == 0u && shroud_sec->VisibleFireHeat == 0u
		&& (shroud_sec->VisibleLayerBits & (GF_BASE_CORE | GF_BASE_BUFFER | GF_POLICE_CORDON)) == 0u
		&& shroud_sec->VisibleDistrictAlert == static_cast<uint8_t>(DistrictAlertLevel::Calm),
		"LocalGeoView strips shrouded enemy base, heat, cordon, and alert (zero shroud leak)");
}

void Test_Regimes_And_Overrides(void)
{
	Check(Classify_Diurnal_Regime(2 * 60) == DiurnalRegime::Night
		&& Classify_Diurnal_Regime(6 * 60) == DiurnalRegime::Dawn
		&& Classify_Diurnal_Regime(8 * 60) == DiurnalRegime::MorningRush
		&& Classify_Diurnal_Regime(13 * 60) == DiurnalRegime::Midday
		&& Classify_Diurnal_Regime(18 * 60) == DiurnalRegime::EveningRush
		&& Classify_Diurnal_Regime(21 * 60) == DiurnalRegime::Evening,
		"Classify_Diurnal_Regime maps all 6 diurnal bands accurately");

	Check(Classify_Weather_Regime(WSYS_CLEAR, 0, 0, 0, 0, false, false, false) == WeatherRegime::Clear
		&& Classify_Weather_Regime(WSYS_CLEAR, 0, 0, 0, 400, false, false, false) == WeatherRegime::MorningFog
		&& Classify_Weather_Regime(WSYS_LIGHT, 200, 0, 800, 0, false, false, false) == WeatherRegime::LightRain
		&& Classify_Weather_Regime(WSYS_HEAVY, 900, 0, 1024, 0, false, false, false) == WeatherRegime::HeavyRain
		&& Classify_Weather_Regime(WSYS_DUST, 0, 800, 250, 0, false, false, false) == WeatherRegime::DustStorm
		&& Classify_Weather_Regime(WSYS_DUST, 0, 800, 1024, 0, false, false, true) == WeatherRegime::Blizzard
		&& Classify_Weather_Regime(WSYS_CLEAR, 0, 0, 0, 0, true, false, false) == WeatherRegime::IonApproaching
		&& Classify_Weather_Regime(WSYS_ION, 500, 0, 1024, 0, true, true, false) == WeatherRegime::IonStorm,
		"Classify_Weather_Regime maps all weather states deterministically");

	Check(Parse_Enabled_Override("yes") == EnabledOverride::Yes
		&& Parse_Enabled_Override("no") == EnabledOverride::No
		&& Parse_Enabled_Override("auto") == EnabledOverride::Auto,
		"Parse_Enabled_Override handles yes/no/auto");
	Check(Parse_Base_Fence_Sync_Mode("tight") == BaseFenceSyncMode::Tight
		&& Parse_Base_Fence_Sync_Mode("strict_fog") == BaseFenceSyncMode::StrictFog,
		"Parse_Base_Fence_Sync_Mode handles tight/strict_fog");

	int16_t wps[8] = {};
	uint8_t const n = Parse_Waypoint_List("4, 12, 27, 99", wps, 8);
	Check(n == 4u && wps[0] == 4 && wps[1] == 12 && wps[2] == 27 && wps[3] == 99,
		"Parse_Waypoint_List parses CSV excluded corridor waypoints");

	Check(SaveStamps::Urban_Director == 0x00027Au && SaveStamps::Newest >= SaveStamps::Urban_Director,
		"SaveStamps::Urban_Director takes stamp 0x00027A");

	Check(Is_Known_Enabled_Override("auto") && Is_Known_Enabled_Override("yes") && Is_Known_Enabled_Override("no")
		&& !Is_Known_Enabled_Override("maybe"),
		"Is_Known_Enabled_Override validates auto/yes/no and rejects typos");
	Check(Is_Known_Base_Fence_Sync_Mode("tight") && Is_Known_Base_Fence_Sync_Mode("strict_fog")
		&& !Is_Known_Base_Fence_Sync_Mode("loose"),
		"Is_Known_Base_Fence_Sync_Mode validates tight/strict_fog and rejects typos");
	Check(Is_Known_Crowd_Mode_Name("auto") && Is_Known_Crowd_Mode_Name("Sparse") && Is_Known_Crowd_Mode_Name("Rich")
		&& !Is_Known_Crowd_Mode_Name("Mega"),
		"Is_Known_Crowd_Mode_Name validates known modes and rejects typos");
}

void Test_Cell_Keyed_Crossing_Reload_And_Demand_Parity(void)
{
	// 3 crossings before save: C0@(10,10), C1@(20,20) active with train warning, C2@(30,30) idle.
	GradeCrossingDef saved_defs[3] = {};
	saved_defs[0] = { 10, 10, 10, 10, 10, 10, XFLAG_AXIS_NS, 1u };
	saved_defs[1] = { 20, 20, 20, 19, 20, 21, static_cast<uint8_t>(XFLAG_AXIS_NS | XFLAG_MULTI_TRACK | XFLAG_HAS_GUARD_PROP), 3u };
	saved_defs[2] = { 30, 30, 30, 30, 30, 30, XFLAG_NONE, 1u };

	CrossingRuntime saved_rt[3] = {};
	saved_rt[1].WarnStartFrame = 420u;
	saved_rt[1].ClearHoldTicks = 12u;
	saved_rt[1].MinDistCells = 4u;
	saved_rt[1].TrainDir8 = 2u;
	saved_rt[1].Flags = static_cast<uint8_t>(XFLAG_ACTIVE | XFLAG_WARN_MANAGED | XFLAG_HAS_GUARD_PROP);

	// On reload, C0 was cratered away so C1 shifts from index 1 -> index 0 (and span trimmed 19..20), C2 shifts 2 -> 1!
	GradeCrossingDef rebuilt_defs[2] = {};
	rebuilt_defs[0] = { 20, 19, 20, 19, 20, 20, static_cast<uint8_t>(XFLAG_AXIS_NS | XFLAG_MULTI_TRACK | XFLAG_HAS_GUARD_PROP), 2u };
	rebuilt_defs[1] = { 30, 30, 30, 30, 30, 30, XFLAG_NONE, 1u };

	CrossingRuntime remapped[2] = {};
	Remap_Crossings_By_Cell_Key(saved_defs, saved_rt, 3u, rebuilt_defs, remapped, 2u);

	Check((remapped[0].Flags & XFLAG_ACTIVE) != 0u
		&& (remapped[0].Flags & XFLAG_WARN_MANAGED) != 0u
		&& (remapped[0].Flags & XFLAG_HAS_GUARD_PROP) != 0u
		&& remapped[0].WarnStartFrame == 420u
		&& remapped[0].ClearHoldTicks == 12u
		&& remapped[0].TrainDir8 == 2u
		&& (remapped[1].Flags & XFLAG_ACTIVE) == 0u,
		"Remap_Crossings_By_Cell_Key preserves active state across cratered index shift");

	// TransitHubDef::Demand save/load round-trip parity (BuildingID primary, CellX/Y fallback).
	TransitHubDef saved_hubs[3] = {};
	saved_hubs[0] = { 101, 12, 14, 12, 16, 250u, THUB_RAIL_STATION, 1u };
	saved_hubs[1] = { 202, 24, 28, 26, 28, 415u, THUB_TERMINAL, 2u };
	saved_hubs[2] = { -1,  40, 44, 40, 46, 175u, THUB_SUBWAY, 3u };

	// Rebuilt hubs start at default Demand=100, shifted order, hub 101 destroyed.
	TransitHubDef rebuilt_hubs[2] = {};
	rebuilt_hubs[0] = { -1,  40, 44, 40, 46, 100u, THUB_SUBWAY, 3u };
	rebuilt_hubs[1] = { 202, 24, 28, 26, 28, 100u, THUB_TERMINAL, 2u };

	Restore_Transit_Hub_Demands(saved_hubs, 3u, rebuilt_hubs, 2u);
	Check(rebuilt_hubs[0].Demand == 175u && rebuilt_hubs[1].Demand == 415u,
		"Restore_Transit_Hub_Demands restores exact Demand by BuildingID and cell key");

	// Exact Demand CRC parity when hub set is unchanged across save/load.
	TransitHubDef rebuilt_same[3] = {};
	for (int i = 0; i < 3; ++i) {
		rebuilt_same[i] = saved_hubs[i];
		rebuilt_same[i].Demand = 100u;
	}
	Restore_Transit_Hub_Demands(saved_hubs, 3u, rebuilt_same, 3u);
	uint32_t h_before = 0x1234u, h_after = 0x1234u;
	for (int i = 0; i < 3; ++i) {
		h_before = Mix_U32(h_before, saved_hubs[i].Demand);
		h_after = Mix_U32(h_after, rebuilt_same[i].Demand);
	}
	Check(h_before == h_after, "TransitHubs[].Demand save/load round-trip preserves exact CRC");
}

void Test_Oriented_Door_Cell_Wide_LocalGeo_And_Crowd_Density(void)
{
	int16_t dx = 0, dy = 0;
	Compute_Oriented_Door_Cell(20, 20, 3, 2, "JPSTNG", dx, dy);
	Check(dx == 21 && dy == 22, "unsuffixed JPSTNG faces South (+Y)");
	Compute_Oriented_Door_Cell(20, 20, 2, 3, "JPSTNG_E", dx, dy);
	Check(dx == 22 && dy == 21, "JPSTNG_E faces East (+X)");
	Compute_Oriented_Door_Cell(20, 20, 4, 2, "TKSTNH_N", dx, dy);
	Check(dx == 22 && dy == 19, "TKSTNH_N faces North (-Y)");
	Compute_Oriented_Door_Cell(20, 20, 3, 4, "TKTERM_W", dx, dy);
	Check(dx == 19 && dy == 22, "TKTERM_W faces West (-X)");
	Compute_Oriented_Door_Cell(20, 20, 2, 2, "TKSTN1E", dx, dy);
	Check(dx == 22 && dy == 21, "TKSTN1E trailing E after digit faces East (+X)");

	// Wide-zoom LocalGeoView supports up to 64 sectors without truncating bottom-right sector (7,7).
	Check(MAX_LOCAL_GEO_SECTORS == 64, "MAX_LOCAL_GEO_SECTORS raised to 64 for wide/observer zoom");
	constexpr int SW = 8, SH = 8;
	std::vector<SectorCell> sectors(SW * SH);
	sectors[7 * SW + 7].CombatHeat = 500u;
	sectors[7 * SW + 7].ThreatOriginX = 60;
	sectors[7 * SW + 7].ThreatOriginY = 60;
	LocalGeoView wide{};
	Build_Local_Geo_View(
		wide, 900u, 0, 0, SW, SH, 0, 0, 63, 63,
		sectors.data(), nullptr, GF_BASE_MASK,
		nullptr, 0, 0, nullptr, 0,
		[](int, int) { return true; },
		[](int, int, int, int, int) { return true; });
	bool found_br = false;
	for (uint8_t i = 0u; i < wide.SectorCount; ++i) {
		if (wide.Sectors[i].SectorX == 7 && wide.Sectors[i].SectorY == 7 && wide.Sectors[i].VisibleCombatHeat == 500u) {
			found_br = true;
		}
	}
	Check(wide.SectorCount == 64u && found_br,
		"Build_Local_Geo_View covers 8x8=64 sectors without truncating bottom-right");

	// Deterministic crowd density percent (0..100).
	int const off_pct = Compute_Crowd_Density_Percent(Capability::Disabled, DiurnalRegime::Midday, WeatherRegime::Clear, 0, -1, 0, true, 30);
	int const none_pct = Compute_Crowd_Density_Percent(Capability::FullUrban, DiurnalRegime::MorningRush, WeatherRegime::Clear, 1, -1, 0, true, 30);
	int const rush_pct = Compute_Crowd_Density_Percent(Capability::FullUrban, DiurnalRegime::MorningRush, WeatherRegime::Clear, 0, -1, 0, true, 48);
	int const ion_pct = Compute_Crowd_Density_Percent(Capability::FullUrban, DiurnalRegime::MorningRush, WeatherRegime::IonStorm, 0, -1, 0, true, 0);
	int const night_pct = Compute_Crowd_Density_Percent(Capability::FullUrban, DiurnalRegime::Night, WeatherRegime::Clear, 0, -1, 0, false, 0);
	Check(off_pct == 0 && none_pct == 0 && rush_pct == 100 && ion_pct < 15 && night_pct == 25,
		"Compute_Crowd_Density_Percent responds to capability, diurnal, weather, and crowds");
}

} // namespace

int main(void)
{
	Test_District_Alert_Isolation_And_Hysteresis();
	Test_Threat_Sector_Grid_Hysteresis();
	Test_Crossing_Release_Hysteresis();
	Test_Local_Geo_View_Zero_Shroud_Leak();
	Test_Regimes_And_Overrides();
	Test_Cell_Keyed_Crossing_Reload_And_Demand_Parity();
	Test_Oriented_Door_Cell_Wide_LocalGeo_And_Crowd_Density();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return Failures == 0 ? 0 : 1;
}
