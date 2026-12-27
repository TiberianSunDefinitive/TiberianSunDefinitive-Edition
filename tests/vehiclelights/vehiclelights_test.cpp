/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies regenerated vehicle/infantry/aircraft light tables, structure placed lamps, and game-clock easing.

#include "gameclock.h"
#include "headlightlook.h"
#include "structlamps_data.h"
#include "vehiclelamps_data.h"
#include "vehiclelights_data.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

template <typename T, size_t N>
T const * Find_Named(T const (&table)[N], char const * name)
{
	for (size_t i = 0; i < N; i++) {
		if (std::strcmp(table[i].Name, name) == 0) {
			return &table[i];
		}
	}
	return nullptr;
}

template <typename T, size_t N>
bool Has_No_Duplicates(T const (&table)[N])
{
	std::unordered_set<std::string> seen;
	for (size_t i = 0; i < N; i++) {
		if (!seen.insert(table[i].Name).second) {
			return false;
		}
	}
	return true;
}

int Count_Structure_Lamps(char const * image)
{
	int count = 0;
	for (StructurePlacedLamp const & lamp : StructurePlacedLamps) {
		if (std::strcmp(lamp.Image, image) == 0) {
			count++;
		}
	}
	return count;
}

}


int main()
{
	Check(Has_No_Duplicates(VehicleLightDefs), "VehicleLightDefs has no duplicate unit names");
	Check(Has_No_Duplicates(VehicleLampDefs), "VehicleLampDefs has no duplicate unit names");

	char const * const td_vehicles[] = {
		"TD1TNK", "TD2TNK", "TD4TNK", "TDJEEP", "TDM113", "TDMLRS", "TDARTY", "TDFTNK"
	};
	for (char const * name : td_vehicles) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "TD vehicle %s has real VehicleLightDefs & VehicleLampDefs bounds", name);
		bool const not_generic = (ld != nullptr) && !(ld->HeadFwd == 100 && ld->HeadHalf == 50 && ld->TailBack == 100 && ld->TailHalf == 55);
		bool const real_lamp = (pd != nullptr) && !(pd->Fwd == 100 && pd->Side == 50 && pd->Height == 90);
		Check(not_generic && real_lamp, msg);
	}

	char const * const replaced[] = { "NLPST", "NMCV", "REPAIR" };
	for (char const * name : replaced) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "%s replaced generic (100, 50, 90) placeholder", name);
		bool const real_light = (ld != nullptr) && !(ld->HeadFwd == 100 && ld->HeadHalf == 50 && ld->TailBack == 100 && ld->TailHalf == 55);
		bool const real_lamp = (pd != nullptr) && !(pd->Fwd == 100 && pd->Side == 50 && pd->Height == 90);
		Check(real_light && real_lamp, msg);
	}
	VehicleLampDef const * nlpst_lamp = Find_Named(VehicleLampDefs, "NLPST");
	Check(nlpst_lamp != nullptr && (nlpst_lamp->Flags & VLAMP_FOUND) != 0, "NLPST lamp position resolved from PCACHE voxels");

	char const * const new_infantry[] = {
		"E1", "E2", "E3", "MEDIC", "JUMPJET", "GHOST", "ENGINEER", "CYBORG",
		"WEEDGUY", "CYC2", "ELCAD", "CHAMSPY", "MWMN", "UMAGON", "MUTANT",
		"MUTANT3", "MHIJACK", "SLAV", "OXANNA", "TRATOS", "HUEY"
	};
	for (char const * name : new_infantry) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "infantry %s carries single helmet/suit lamp", name);
		Check(ld != nullptr && (ld->Flags & (VLF_ONE_HEAD | VLF_NO_TAIL)) == (VLF_ONE_HEAD | VLF_NO_TAIL)
			&& pd != nullptr && pd->Height > 100, msg);
	}

	char const * const aircraft[] = {
		"FIREHAWK", "ORCA", "ORCAB", "ORCATRAN", "TRNSPORT", "APACHE", "SCRIN", "DSHP"
	};
	for (char const * name : aircraft) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "aircraft %s has airframe bounds and VLF_AIRCRAFT", name);
		Check(ld != nullptr && (ld->Flags & VLF_AIRCRAFT) != 0 && ld->HeadFwd > 0 && ld->HeadHalf > 0 && ld->TailBack > 0, msg);
	}

	char const * const structures[] = { "GAAIRS", "GADROP", "NATUNL", "GARADR", "NALASR", "NAGATE_A", "NAGATE_B" };
	for (char const * image : structures) {
		char msg[128];
		std::snprintf(msg, sizeof(msg), "StructurePlacedLamps defines lights for %s", image);
		Check(Count_Structure_Lamps(image) > 0, msg);
	}
	bool all_valid_placed = true;
	for (StructurePlacedLamp const & lamp : StructurePlacedLamps) {
		if (lamp.Image == nullptr || lamp.Frame0 > lamp.Frame1 || lamp.Weight <= 0.0f
			|| lamp.Red < 0.0f || lamp.Red > 1.0f || lamp.Green < 0.0f || lamp.Green > 1.0f || lamp.Blue < 0.0f || lamp.Blue > 1.0f) {
			all_valid_placed = false;
		}
	}
	Check(all_valid_placed, "all StructurePlacedLamps entries have valid colors and frames");

	double last_s = 0.0;
	bool clock_init = false;
	Check(GameClock::Step_Dt(10.0, last_s, clock_init, 0.1f) == 0.0f && clock_init, "GameClock::Step_Dt initializes cleanly to zero dt");
	Check(GameClock::Step_Dt(10.0, last_s, clock_init, 0.1f) == 0.0f, "GameClock::Step_Dt returns zero when game clock is paused");
	float const step_dt = GameClock::Step_Dt(10.05, last_s, clock_init, 0.1f);
	Check(std::fabs(step_dt - 0.05f) < 1.0e-5f, "GameClock::Step_Dt measures positive game dt");
	Check(std::fabs(GameClock::Step_Dt(15.0, last_s, clock_init, 0.1f) - 0.1f) < 1.0e-6f, "GameClock::Step_Dt clamps stalls to max_dt");
	Check(GameClock::Step_Dt(1.0, last_s, clock_init, 0.1f) == 0.0f && last_s == 1.0, "GameClock::Step_Dt resets safely on scenario rewind");

	Check(GameClock::Ease_Factor(11.0f, 0.0f) == 0.0f, "GameClock::Ease_Factor freezes (0) when paused");
	float const k_coarse = GameClock::Ease_Factor(11.0f, 1.0f / 15.0f);
	float const k_fine = GameClock::Ease_Factor(11.0f, 1.0f / 60.0f);
	float const rem_coarse = 1.0f - k_coarse;
	float const rem_fine4 = std::pow(1.0f - k_fine, 4.0f);
	Check(std::fabs(rem_coarse - rem_fine4) < 1.0e-5f, "GameClock::Ease_Factor is frame-rate independent");

	// HeadlightLook optics, posture, color, fault, and weather-shaft checks.
	HeadlightLook::HeadlightProfile const p_civ = HeadlightLook::Classify_Unit("CAR", false, false, false, false, true, false);
	HeadlightLook::HeadlightProfile const p_gdi = HeadlightLook::Classify_Unit("4TNK", false, false, false, true, true, false);
	HeadlightLook::HeadlightProfile const p_inf = HeadlightLook::Classify_Unit("E1", true, false, false, false, false, false);
	HeadlightLook::HeadlightProfile const p_cyb = HeadlightLook::Classify_Unit("CYBORG", true, false, false, false, false, true);
	HeadlightLook::HeadlightProfile const p_spy = HeadlightLook::Classify_Unit("GHOST", true, false, false, false, false, false);
	Check(p_civ.Archetype == HeadlightLook::BeamArchetype::Civilian && !p_civ.Tight && p_civ.B < p_gdi.B, "Classify_Unit gives civilian tungsten wider & warmer than armor");
	Check(p_gdi.Archetype == HeadlightLook::BeamArchetype::HeavyArmor && p_gdi.Tight, "Classify_Unit marks heavy armor as tight halogen beam");
	Check(p_inf.Archetype == HeadlightLook::BeamArchetype::Infantry && p_inf.B > p_inf.R && p_inf.StandingHeight > 120.0f && p_inf.ProneHeight < 55.0f, "Classify_Unit gives infantry cool short head-mounted tactical lamp with prone drop");
	Check(p_cyb.Archetype == HeadlightLook::BeamArchetype::Cyborg && p_cyb.R > 0.9f && p_cyb.G < 0.35f && p_cyb.B < 0.30f, "Classify_Unit gives cyborgs crimson optic beam");
	Check(p_spy.OffWhenProne && p_spy.StrengthScale < 0.6f, "Classify_Unit dims infiltrators and suppresses lamp when prone");

	float const sl_a = HeadlightLook::Staggered_Level(0.20f, 0.20f, 0.35f, 1u);
	float const sl_b = HeadlightLook::Staggered_Level(0.20f, 0.20f, 0.35f, 250u);
	Check(sl_a == HeadlightLook::Staggered_Level(0.20f, 0.20f, 0.35f, 1u) && sl_a >= 0.0f && sl_b <= 1.0f && sl_b > sl_a, "Staggered_Level is deterministic and staggers convoy turn-on");

	float fr = 0.0f, fg = 0.0f, fb = 0.0f;
	HeadlightLook::Filament_Color(1.0f, 0.94f, 0.78f, 0.22f, true, fr, fg, fb);
	Check(fr == 1.0f && fg < 0.94f && fb < 0.78f && (fb / 0.78f) < (fg / 0.94f), "Filament_Color warms green/blue more when dimmed");

	Check(HeadlightLook::Emp_Factor(true, 0.50f, 0.0f, 7u, false) == 0.0f, "Emp_Factor blacks out lamps while stunned past sputter");
	float const emp_calm_mid = HeadlightLook::Emp_Factor(true, 0.125f, 0.0f, 7u, true);
	float const emp_rec_mid = HeadlightLook::Emp_Factor(false, 0.0f, 0.25f, 7u, false);
	Check(emp_calm_mid > 0.45f && emp_calm_mid < 0.55f && emp_rec_mid > 0.1f && emp_rec_mid < 0.6f && HeadlightLook::Emp_Factor(false, 0.0f, 1.0f, 7u, false) == 1.0f, "Emp_Factor smoothly fades under calm mode and warms up after recovery");

	HeadlightLook::DamageLightState const d_ok = HeadlightLook::Damage_State(0.9, 0.5, 0.25, true, 10u, 1.0, 0.0f, false);
	HeadlightLook::DamageLightState const d_red_even = HeadlightLook::Damage_State(0.1, 0.5, 0.25, true, 10u, 1.0, 0.0f, false);
	HeadlightLook::DamageLightState const d_red_odd = HeadlightLook::Damage_State(0.1, 0.5, 0.25, true, 11u, 1.0, 0.0f, false);
	HeadlightLook::DamageLightState const d_red_single = HeadlightLook::Damage_State(0.1, 0.5, 0.25, false, 11u, 1.0, 0.0f, false);
	HeadlightLook::DamageLightState const d_red_calm = HeadlightLook::Damage_State(0.1, 0.5, 0.25, true, 11u, 1.0, 0.0f, true);
	Check(d_ok.BlownSide == 0 && d_ok.FlickerMul == 1.0f, "Damage_State leaves healthy lamps intact");
	Check(d_red_even.BlownSide == -1 && d_red_odd.BlownSide == 1 && d_red_single.BlownSide == 0, "Damage_State blows one side on red paired vehicles only");
	Check(d_red_even.ReachMul < 0.8f && d_red_calm.FlickerMul >= 0.65f, "Damage_State shortens reach on blown lamp and eases flicker when calm");

	HeadlightLook::PitchResult const pitch_up = HeadlightLook::Slope_And_Rock_Pitch(0.18f, 40.0f, 0.0f, 20.0f, 0.0f);
	HeadlightLook::PitchResult const pitch_dn = HeadlightLook::Slope_And_Rock_Pitch(0.18f, 0.0f, 40.0f, 20.0f, 0.0f);
	Check(pitch_up.Slope < pitch_dn.Slope && pitch_up.ReachScale > pitch_dn.ReachScale, "Slope_And_Rock_Pitch tilts uphill longer and downhill shorter");

	float const fg_toward = HeadlightLook::Facing_Flare_Gain(0.7071f, 0.7071f, false);
	float const fg_away = HeadlightLook::Facing_Flare_Gain(-0.7071f, -0.7071f, false);
	float const fg_tail_away = HeadlightLook::Facing_Flare_Gain(0.7071f, 0.7071f, true);
	Check(fg_toward > 0.99f && fg_away < 0.01f && fg_tail_away < 0.01f, "Facing_Flare_Gain shows flares toward camera and hides rear-facing");

	Check(HeadlightLook::Storm_Shaft_Alpha(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f) == 0.0f, "Storm_Shaft_Alpha is zero in clear weather");
	Check(HeadlightLook::Storm_Shaft_Alpha(0.9f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f) > HeadlightLook::Storm_Shaft_Alpha(0.9f, 0.0f, 0.0f, 0.0f, -1.0f, 1.0f), "Storm_Shaft_Alpha illuminates rain with forward scattering boost");

	float const near_center = HeadlightLook::Dual_Lobe_Weight(0.0f, 36.0f, 40.0f, 0.28f, 20.0f, true);
	float const near_peak = HeadlightLook::Dual_Lobe_Weight(40.0f, 36.0f, 40.0f, 0.28f, 20.0f, true);
	float const far_center = HeadlightLook::Dual_Lobe_Weight(0.0f, 36.0f, 40.0f, 0.28f, 400.0f, true);
	float const far_edge = HeadlightLook::Dual_Lobe_Weight(40.0f, 36.0f, 40.0f, 0.28f, 400.0f, true);
	Check(near_peak > near_center * 1.4f && far_center >= far_edge, "Dual_Lobe_Weight shows twin bumper peaks merging downrange");

	// Tokyo Blue-Zone 17-vehicle mixed-era fleet lighting bounds & LED/halogen profiles.
	char const * const tokyo_all[] = {
		"TKKBOX", "TKKOBV", "TKKTR", "TKSHOB", "TKAMBU", "TKKEI", "TKTAXI", "TKDELV", "TKCLNR",
		"TKMAIV", "TKSHTL", "TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS"
	};
	for (char const * name : tokyo_all) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		bool const ok_light = (ld != nullptr) && ld->HeadFwd >= 60 && ld->HeadHalf >= 20 && ld->Pool1Reach >= 240;
		bool const ok_lamp = (pd != nullptr) && pd->Fwd >= 40 && pd->Side >= 20 && pd->Height >= 15 && ((pd->Flags & VLAMP_PAIR) != 0);
		bool const ok_found = (std::strcmp(name, "TKMAIV") == 0) || ((pd != nullptr) && ((pd->Flags & VLAMP_FOUND) != 0));
		char msg[128];
		std::snprintf(msg, sizeof(msg), "Tokyo vehicle %s has valid VehicleLightDefs & VehicleLampDefs", name);
		Check(ok_light && ok_lamp && ok_found, msg);
	}
	HeadlightLook::HeadlightProfile const p_tk_classic = HeadlightLook::Classify_Unit("TKKBOX", false, false, false, false, true, false);
	HeadlightLook::HeadlightProfile const p_tk_ev = HeadlightLook::Classify_Unit("TKSEDN", false, false, false, false, true, false);
	HeadlightLook::HeadlightProfile const p_tk_util = HeadlightLook::Classify_Unit("TKCLNR", false, false, false, false, true, false);
	Check(p_tk_classic.Archetype == HeadlightLook::BeamArchetype::Civilian && p_tk_classic.WarmFilament && p_tk_classic.B < 0.65f,
		"Classify_Unit gives classic Tokyo Kei warm halogen civilian beam");
	Check(p_tk_ev.Archetype == HeadlightLook::BeamArchetype::Civilian && !p_tk_ev.WarmFilament && p_tk_ev.B > 0.95f,
		"Classify_Unit gives 2030 Tokyo EV cool-white LED civilian beam");
	Check(p_tk_util.Archetype == HeadlightLook::BeamArchetype::HeavyArmor && p_tk_util.Tight && !p_tk_util.WarmFilament,
		"Classify_Unit gives Tokyo municipal utility rigs tight LED work beam");

	// Japanese conventional twin-rail rolling stock: lead cabs have forward rail beams (VLF_NO_TAIL), coupled cars VLF_NONE.
	for (char const * cab : { "JPEMU1", "JPEXP1", "JPLOC1", "JPFRTL" }) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, cab);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, cab);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "Japanese rail cab %s has forward rail beams without rear spill", cab);
		Check(ld != nullptr && (ld->Flags & VLF_NO_TAIL) != 0 && (ld->Flags & VLF_NONE) == 0 && ld->HeadFwd >= 160
			&& pd != nullptr && pd->Height >= 30 && pd->Height <= 48 && ((pd->Flags & VLAMP_PAIR) != 0), msg);
	}
	for (char const * car : { "JPEMU2", "JPEXP2", "JPFRTC", "JPFRTT" }) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, car);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "Japanese coupled railcar %s suppresses vehicle head/tail glows (VLF_NONE)", car);
		Check(ld != nullptr && (ld->Flags & VLF_NONE) != 0, msg);
	}
	HeadlightLook::HeadlightProfile const p_jp_emu = HeadlightLook::Classify_Unit("JPEMU1", false, false, false, false, true, false);
	HeadlightLook::HeadlightProfile const p_jp_loc = HeadlightLook::Classify_Unit("JPLOC1", false, false, false, false, true, false);
	Check(p_jp_emu.Tight && !p_jp_emu.WarmFilament && p_jp_loc.Tight && p_jp_loc.WarmFilament,
		"Classify_Unit gives JPEMU1 tight LED rail beam and JPLOC1 tight warm halogen rail beam");

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return(Failures == 0 ? 0 : 1);
}
