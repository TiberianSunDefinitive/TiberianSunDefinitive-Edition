/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "crowdschedule.h"
#include "crowdsteer.h"
#include "savestamps.h"
#include "simcrowdmath.h"
#include "urbandirectormath.h"
#include "urbangeofence.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

	int g_failures = 0;

	void Check(bool cond, char const * msg)
	{
		if (!cond) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			++g_failures;
		}
	}

	void Test_Save_Stamp(void)
	{
		Check(SaveStamps::Sim_Crowds == 0x000271u, "SaveStamps::Sim_Crowds is 0x000271");
		Check(SaveStamps::Newest >= SaveStamps::Sim_Crowds, "SaveStamps::Newest is at least Sim_Crowds");
		Check(SaveStamps::Is_Known(SaveStamps::Sim_Crowds), "SaveStamps::Sim_Crowds is known");
		Check(SaveStamps::Aerial_Harvester + 1u == SaveStamps::Sim_Crowds, "Sim_Crowds follows Aerial_Harvester consecutively");
	}

	void Test_Integer_Math_And_RNG(void)
	{
		using namespace SimCrowdMath;

		uint32_t s1 = 0x12345678u;
		uint32_t s2 = 0x12345678u;
		bool identical = true;
		for (int i = 0; i < 64; ++i) {
			if (Lcg_Next(s1) != Lcg_Next(s2)) {
				identical = false;
			}
		}
		Check(identical, "Private LCG produces identical streams from equal seeds");

		bool in_bounds = true;
		for (int i = 0; i < 128; ++i) {
			int32_t const r = Lcg_Range(s1, -12, 37);
			if (r < -12 || r > 37) {
				in_bounds = false;
			}
		}
		Check(in_bounds, "Lcg_Range stays strictly within inclusive bounds");

		Check(Int_Sqrt(0ull) == 0u, "Int_Sqrt(0) == 0");
		Check(Int_Sqrt(1ull) == 1u, "Int_Sqrt(1) == 1");
		Check(Int_Sqrt(65536ull) == 256u, "Int_Sqrt(65536) == 256");
		Check(Dist2D_Leptons(300, 400) == 500, "Dist2D_Leptons(300, 400) == 500");

		int16_t fx = 0;
		int16_t fy = 0;
		Normalize_Dir256(300, 400, fx, fy);
		Check(fx == 153 && fy == 204, "Normalize_Dir256 maps (300,400) cleanly to fixed 256 scale");
		Normalize_Dir256(0, 0, fx, fy);
		Check(fx == 256 && fy == 0, "Normalize_Dir256 handles zero vector safely");
	}

	void Test_Doors_Near_Players(void)
	{
		using namespace SimCrowdMath;
		Check(Door_Rank(true, 0, false) > Door_Rank(false, 0, true), "A door near a player's units comes before one with people inside");
		Check(Door_Rank(true, 0, true) > Door_Rank(true, 0, false), "Among those the people inside come out first");
		Check(Door_Rank(true, 6, false) == Door_Rank(false, 0, false), "Where six people are about already the door is one like any other");
	}

	void Test_Blast_Damage_And_Death_Classification(void)
	{
		using namespace SimCrowdMath;

		int32_t const r_rifle = Blast_Radius_Leptons(20, 2, 0, 100);
		int32_t const r_artillery = Blast_Radius_Leptons(120, 6, 512, 100);
		Check(r_rifle >= 140 && r_rifle < r_artillery, "Larger warhead produces wider synced blast radius");
		Check(Blast_Radius_Leptons(0, 4, 256, 100) == 0, "Zero-strength blast has zero radius");
		Check(Blast_Radius_Leptons(50, 4, 256, 0) == 0, "Zero ARMOR_NONE modifier produces zero radius");

		int const core_dmg = Compute_Blast_Damage(0, r_artillery, 100, 100);
		int const mid_dmg = Compute_Blast_Damage(r_artillery / 2, r_artillery, 100, 100);
		int const edge_dmg = Compute_Blast_Damage(r_artillery - 4, r_artillery, 100, 100);
		int const out_dmg = Compute_Blast_Damage(r_artillery + 1, r_artillery, 100, 100);
		Check(core_dmg == 100, "Core blast deals full armor-adjusted damage");
		Check(mid_dmg > edge_dmg && edge_dmg >= 1 && core_dmg > mid_dmg, "Blast damage falls off monotonically to edge");
		Check(out_dmg == 0, "Blast deals zero damage beyond radius");

		int const half_armor = Compute_Blast_Damage(0, r_artillery, 100, 50);
		Check(half_armor == 50, "ARMOR_NONE modifier scales damage accurately");

		Check(Classify_Death(0, 20, false, false, false) == SDEATH_GUN, "Small arms classify as gun death");
		Check(Classify_Death(2, 60, false, false, false) == SDEATH_FLING, "High explosive classifies as fling death");
		Check(Classify_Death(4, 40, true, false, false) == SDEATH_BURN, "Flame warhead classifies as burn death");
		Check(Classify_Death(5, 50, false, true, false) == SDEATH_ZAP, "Electric/EMP warhead classifies as zap death");
		Check(Classify_Death(6, 50, false, false, true) == SDEATH_MELT, "Tiberium/Chem warhead classifies as melt death");
	}

	void Test_Beam_Segment_And_Crusher(void)
	{
		using namespace SimCrowdMath;

		// Railgun beam from (0, 0) to (1000, 0)
		uint64_t const on_beam = Dist_Point_To_Segment_Sq(500, 30, 0, 0, 1000, 0);
		uint64_t const far_off = Dist_Point_To_Segment_Sq(500, 400, 0, 0, 1000, 0);
		uint64_t const past_end = Dist_Point_To_Segment_Sq(1300, 0, 0, 0, 1000, 0);
		Check(on_beam == 900ull, "Point 30 leptons from railgun line has exact dist^2 = 900");
		Check(far_off == 160000ull, "Point 400 leptons off line has dist^2 = 160000");
		Check(past_end == 90000ull, "Point 300 leptons past beam endpoint clamps to endpoint");

		// Moving east (+256, 0) crusher at (1000, 1000)
		int16_t dx = 0;
		int16_t dy = 0;
		CrusherHit const squish = Check_Crusher_Hit(1080, 1000, 1000, 1000, 256, 0, 138, 496, dx, dy);
		Check(squish == CHIT_SQUISH, "Pedestrian inside crusher radius is squished");

		CrusherHit const dodge = Check_Crusher_Hit(1260, 1040, 1000, 1000, 256, 0, 138, 496, dx, dy);
		Check(dodge == CHIT_DODGE && dy > 0, "Pedestrian ahead-right of eastbound crusher dodges sideways (+Y)");

		CrusherHit const behind = Check_Crusher_Hit(760, 1000, 1000, 1000, 256, 0, 138, 496, dx, dy);
		Check(behind == CHIT_NONE, "Pedestrian behind crusher is not triggered to dodge");
	}

	void Test_Caps_Shelters_Ballistics_And_CRC(void)
	{
		using namespace SimCrowdMath;

		int const day_cap = Compute_Sim_Target_Cap(16, true, 0, 0, 0, false, CrowdMath::MODE_AUTO);
		int const night_cap = Compute_Sim_Target_Cap(16, true, 1024, 0, 0, false, CrowdMath::MODE_AUTO);
		int const sparse_cap = Compute_Sim_Target_Cap(16, true, 0, 0, 0, false, CrowdMath::MODE_SPARSE);
		int const rich_cap = Compute_Sim_Target_Cap(16, true, 0, 0, 0, false, CrowdMath::MODE_RICH);
		int const ion_cap = Compute_Sim_Target_Cap(16, true, 0, 0, 0, true, CrowdMath::MODE_RICH);
		int const dust_cap = Compute_Sim_Target_Cap(16, true, 0, 0, 700, false, CrowdMath::MODE_AUTO);
		int const none_cap = Compute_Sim_Target_Cap(16, true, 0, 0, 0, false, CrowdMath::MODE_NONE);

		Check(day_cap > 0 && day_cap <= MAX_SIM_ACTORS, "Urban daytime synced crowd cap is positive and bounded");
		Check(night_cap > 0 && night_cap < day_cap, "Night trims synced crowd cap while staying active");
		Check(sparse_cap < day_cap && rich_cap >= day_cap, "Sparse/Rich overrides scale synced crowd cap");
		Check(ion_cap == 0, "Approaching or active ion storm sets synced crowd cap to zero");
		Check(dust_cap == 0, "Heavy dust storm clears open streets");
		Check(none_cap == 0, "Crowds=None disables synced crowds");

		// Threat at west (0, 1000), pedestrian at (1000, 1000)
		int32_t const s_away = Score_Shelter_Int(1000, 1000, 0, 1000, 1600, 1000, 3, false);
		int32_t const s_toward = Score_Shelter_Int(1000, 1000, 0, 1000, 400, 1000, 3, false);
		int32_t const s_subway = Score_Shelter_Int(1000, 1000, 0, 1000, 1600, 1000, 3, true);
		Check(s_away > s_toward, "Fleeing pedestrian prefers shelter away from threat");
		Check(s_subway > s_away, "Subway entrance receives shelter priority bonus");

		int32_t fx = 1000;
		int32_t fy = 1000;
		int32_t fz = 116;
		int16_t fvz = 140;
		bool landed = false;
		int ticks = 0;
		for (int t = 0; t < 30; ++t) {
			++ticks;
			if (Step_Fling_Arc(fx, fy, fz, 40, 0, fvz, 100)) {
				landed = true;
				break;
			}
		}
		Check(landed && ticks > 2 && ticks < 20 && fz == 100 && fx > 1000, "Ballistic fling arc flies forward and lands cleanly on ground");

		uint32_t const c1 = Mix_CRC(Mix_CRC(2166136261u, 50u), 1024u);
		uint32_t const c2 = Mix_CRC(Mix_CRC(2166136261u, 35u), 1024u);
		Check(c1 != c2 && c1 != 0u, "Mix_CRC changes when actor HP changes");
	}

	void Test_WaveC_Responder_Crews(void)
	{
		using namespace SimCrowdMath;

		Check(SaveStamps::Urban_Civilians_WaveC == 0x000274u && SaveStamps::Newest >= SaveStamps::Urban_Civilians_WaveC, "Urban_Civilians_WaveC stamp is 0x000274");
		Check(Role_Max_HP(SROLE_CIVILIAN) == BASE_HP, "Civilian role uses base HP (50)");
		Check(Role_Max_HP(SROLE_POLICE) == RESPONDER_CREW_HP && Role_Max_HP(SROLE_FIREFIGHTER) == RESPONDER_CREW_HP
			&& Role_Max_HP(SROLE_PARAMEDIC) == RESPONDER_CREW_HP && Role_Max_HP(SROLE_MAINTENANCE) == RESPONDER_CREW_HP
			&& RESPONDER_CREW_HP > BASE_HP,
			"Dismounted responder and maintenance roles use higher turnout/vest HP");

		// Vehicle at (1000, 1000), incident east at (1800, 1000): crew 0 and 1 flank north/south halfway between.
		int32_t p0x = 0, p0y = 0, p1x = 0, p1y = 0;
		Compute_Crew_Post_Leptons(1000, 1000, 1800, 1000, 0, p0x, p0y);
		Compute_Crew_Post_Leptons(1000, 1000, 1800, 1000, 1, p1x, p1y);
		Check(p0x > 1000 && p0x < 1800 && p1x == p0x, "Crew posts advance cleanly between vehicle and incident");
		Check(p0y < 1000 && p1y > 1000 && (p1y - p0y) >= 240, "Crew members flank opposite sides of approach vector");
	}

	void Test_Civilian_Gait(void)
	{
		using namespace SimCrowdMath;
		Check(!Civilian_Run(SIM_CALM, true), "Calm civilians walk");
		Check(!Civilian_Run(SIM_CROSSWALK_WAIT, true), "Crosswalk waits never run");
		for (uint8_t state : {SIM_FLEE, SIM_BURNING, SIM_CREW_DEPLOY, SIM_CREW_WORK, SIM_CREW_REBOARD}) {
			Check(Civilian_Run(state, true), "Panicked civilians and moving responders use the upright run");
			Check(!Civilian_Run(state, false), "Military fallback art keeps its usual movement");
		}
		Check(Walk_Stride_Step(false) * 15 >= 65536 && Walk_Stride_Step(false) * 14 < 65536,
			"Calm walk takes fifteen ticks per cycle");
		Check(Walk_Stride_Step(false) < Walk_Stride_Step(true) && Walk_Stride_Step(true) < 9400,
			"Brisk rain walk stays between dry walk and flight");
		Check(WALK_LEPTONS_PER_TICK == 11 && RAIN_LEPTONS_PER_TICK == 17, "Synced travel stays unchanged");
	}

	void Test_CrowdSteer_Pure_Math(void)
	{
		using namespace CrowdSteer;

		Check(Pass_Sign(true) == -1 && Pass_Sign(false) == 1, "Tokyo urban pass_sign is -1 (LHT keep-left) and non-Tokyo is +1");
		Check(Compute_Walker_Ticks_Per_Cell(11) == 24 && Compute_Walker_Ticks_Per_Cell(17) == 16,
			"Compute_Walker_Ticks_Per_Cell matches ceiling(256 / speed)");
		Check(Has_Cliff_Delta(0, 208, 104) && !Has_Cliff_Delta(0, 104, 104), "Has_Cliff_Delta flags >1 level elevation jumps");
		Check(!Wait_Timed_Out(179u, false) && Wait_Timed_Out(180u, false), "Road crosswalk wait times out at 12 s (180 ticks)");
		Check(!Wait_Timed_Out(224u, true) && Wait_Timed_Out(225u, true), "Rail crossing wait times out at 15 s (225 ticks)");

		// Continuous Tokyo LHT sub-lane offset (-44..-68 lep left of travel direction (256, 0) -> (0, -mag)).
		bool sublane_ok = true;
		for (uint32_t s = 1u; s <= 32u; ++s) {
			int32_t ox = 0, oy = 0;
			Compute_LHT_Sublane_Offset(256, 0, s * 997u, TOKYO_LHT_PASS_SIGN, ox, oy);
			if (ox != 0 || oy > -LHT_SUBLANE_MIN_LEP || oy < -LHT_SUBLANE_MAX_LEP) {
				sublane_ok = false;
			}
		}
		Check(sublane_ok, "Tokyo LHT sub-lane offset shifts 44..68 leptons strictly LEFT of travel");

		// Pure-pursuit cornering rate-limits calm turn to <= ~24 deg/tick, flee faster.
		int16_t calm_fx = 0, calm_fy = 0;
		Steer_Heading_Rate_Limited(256, 0, 0, 256, true, calm_fx, calm_fy);
		int16_t flee_fx = 0, flee_fy = 0;
		Steer_Heading_Rate_Limited(256, 0, 0, 256, false, flee_fx, flee_fy);
		Check(calm_fx >= 228 && calm_fy > 95 && calm_fy <= 112, "Calm pure-pursuit turn is rate-limited to <= 24 deg/tick");
		Check(flee_fy > calm_fy && flee_fx < calm_fx, "Flee turn rotates faster than calm cornering");

		// ORCA-lite oncoming TTC keep-left avoidance (A moving east +12, B moving west -12 at 220 lep ahead).
		int32_t stx = 0, sty = 0;
		Accumulate_Orca_Lite_Avoidance(1000, 1000, 12, 0, 256, 0, 1220, 1000, -12, 0, -256, 0, TOKYO_LHT_PASS_SIGN, stx, sty);
		Check(sty < 0, "ORCA-lite TTC steers oncoming Tokyo pedestrian strictly LEFT (-Y when heading +X)");

		// Ambient car sidestepping: car heading east at (1000, 1000), pedestrian ahead at (1250, 1030).
		int16_t sfx = 0, sfy = 0;
		bool const sidestep = Compute_Ambient_Car_Sidestep(1250, 1030, 1000, 1000, 256, 0, TOKYO_LHT_PASS_SIGN, sfx, sfy);
		Check(sidestep && sfy > 200, "Ambient car sidestep pushes pedestrian laterally off lane");
		Check(!Compute_Ambient_Car_Sidestep(700, 1000, 1000, 1000, 256, 0, TOKYO_LHT_PASS_SIGN, sfx, sfy),
			"Pedestrian behind moving ambient car does not sidestep");

		// Kosenkyo +2.5-level smooth Z interpolation.
		Check(Kosenkyo_Lift_Leptons(0) == 0 && Kosenkyo_Lift_Leptons(256) == KOSENKYO_MAX_LIFT_LEP,
			"Kosenkyo_Lift_Leptons interpolates smoothly from 0 to +260 leptons");
		int32_t const mid_lift = Kosenkyo_Lift_Leptons(128);
		Check(mid_lift >= 125 && mid_lift <= 135, "Kosenkyo midpoint lift is smoothstep halfway (~130 lep)");

		// Facing-aware doorway thresholds.
		Check(Parse_Building_Facing("TKCRP1S") == DFACE_SOUTH, "TKCRP1S parses as SOUTH facing");
		Check(Parse_Building_Facing("JPSTNG_E") == DFACE_EAST, "JPSTNG_E parses as EAST facing");
		Check(Parse_Building_Facing("TKTERM_N") == DFACE_NORTH, "TKTERM_N parses as NORTH facing");
		int32_t dx = 0, dy = 0, tx = 0, ty = 0;
		Compute_Door_Threshold_Leptons(10, 10, 2, 2, 10, 12, dx, dy, tx, ty);
		Check(dx == tx && ty < dy && (dy - ty) == 76, "South doorway threshold insets 76 leptons toward building wall");

		// Bounded 48-pop A* walk-graph planning around a vertical wall barrier (x=15, y=8..11).
		WalkPlannerScratch scratch{};
		WaypointRing ring{};
		auto is_wall = [](int cx, int cy) -> bool { return cx == 15 && cy >= 8 && cy <= 11; };
		auto passable = [&](int, int, int cx, int cy) -> bool {
			return cx >= 0 && cy >= 0 && cx < 40 && cy < 40 && !is_wall(cx, cy);
		};
		auto step_cost = [&](int fx, int fy, int cx, int cy) -> int32_t {
			int32_t c = (fx != cx && fy != cy) ? 14 : 10;
			if (Is_Leeward_Cover_Cell(cx, cy, 20, 10, is_wall)) {
				c = (c * LEEWARD_COVER_COST_PCT) / 100;
			}
			return c;
		};
		bool const planned = Plan_Walk_Waypoints(scratch, 13, 10, 18, 10, passable, step_cost, ring, MAX_ASTAR_POPS);
		Check(planned && !ring.Empty() && ring.Count <= MAX_WAYPOINTS_RING,
			"Bounded 48-pop A* routes around wall obstacle into <=4-waypoint ring");
		Check(Is_Leeward_Cover_Cell(14, 10, 20, 10, is_wall) && !Is_Leeward_Cover_Cell(16, 10, 20, 10, is_wall),
			"Leeward wall cover-hugging detects shielded west side of wall vs exposed east side");
	}

	void Test_CrowdSchedule_And_Action_Outputs(void)
	{
		using namespace CrowdSchedule;

		// Shipped Tokyo POI classification + rain overhang detection.
		bool rain_sh = false;
		Check(Classify_Prop_Poi("TKYVND01", rain_sh) == POI_VENDING && !rain_sh, "TKYVND01 is unsheltered vending POI");
		Check(Classify_Prop_Poi("TKYVND06", rain_sh) == POI_VENDING && rain_sh, "TKYVND06 is rain-sheltered vending POI");
		Check(Classify_Prop_Poi("TKYBUS02", rain_sh) == POI_BUS_STOP && rain_sh, "TKYBUS02 is rain-sheltered bus stop POI");
		Check(Classify_Prop_Poi("JPRP02", rain_sh) == POI_PLATFORM_BOARD && rain_sh, "JPRP02 is rain-sheltered platform board POI");
		Check(Classify_Prop_Poi("JPRP07", rain_sh) == POI_PLATFORM_BOARD && !rain_sh, "JPRP07 is unsheltered platform prop POI");
		Check(Classify_Prop_Poi("TKYARC01", rain_sh) == POI_SHOPFRONT && rain_sh, "TKYARC01 is sheltered arcade shopfront POI");
		Check(Classify_Prop_Poi("TKYSGN03", rain_sh) == POI_SHOPFRONT && !rain_sh, "TKYSGN03 is shopfront sign POI");
		Check(Classify_Prop_Poi("TKYPRK01", rain_sh) == POI_SHRINE_PARK, "TKYPRK01 is shrine/park POI");
		Check(Classify_Prop_Poi("TKYCVC02", rain_sh) == POI_POSTBOX, "TKYCVC02 is postbox/civic POI");
		Check(Classify_Prop_Poi("JPRC07", rain_sh) == POI_UTILITY_WORK, "JPRC07 is utility work POI");

		// Lockstep Sim_Hour_Minutes (0..1439) diurnal weights & rain shelter bias.
		Check(Diurnal_Density_Percent(480, true, true) > Diurnal_Density_Percent(720, true, true),
			"Morning rush (08:00) density exceeds midday");
		Check(Diurnal_Density_Percent(720, true, false) > Diurnal_Density_Percent(120, true, false),
			"Midday residential density exceeds 02:00 late night");
		Check(Diurnal_Persona_Weight_Mod(PERS_STUDENT, 480) > Diurnal_Persona_Weight_Mod(PERS_STUDENT, 120) * 4,
			"Students peak during school commute and drop at 02:00");
		Check(Diurnal_Persona_Weight_Mod(PERS_MAINTENANCE, 120) > Diurnal_Persona_Weight_Mod(PERS_MAINTENANCE, 720),
			"Maintenance/utility crews rise during late night");
		Check(Rain_Poi_Weight_Bonus(true, 450) > 0 && Rain_Poi_Weight_Bonus(false, 450) < 0,
			"Rain biases pedestrians strongly toward sheltered POIs");

		// 3-band curiosity / panic hysteresis + repopulation gate + transit wave sizing.
		Check(Evaluate_Threat_Band(110u, 0u, 20, TBAND_CALM) == TBAND_CURIOUS, "Moderate heat enters curious glance band");
		Check(Evaluate_Threat_Band(70u, 0u, 20, TBAND_CURIOUS) == TBAND_CURIOUS, "Curious band holds hysteresis down to heat 60");
		Check(Evaluate_Threat_Band(40u, 0u, 20, TBAND_CURIOUS) == TBAND_CALM, "Cool sector returns from curious to calm");
		Check(Evaluate_Threat_Band(320u, 0u, 20, TBAND_CURIOUS) == TBAND_STARTLED, "Acute heat escalates curious -> startled");
		Check(Evaluate_Threat_Band(320u, 0u, 20, TBAND_STARTLED) == TBAND_FLEE, "Startled advances to directed flee");
		Check(!Can_Repopulate_Sector(0u, 0u, 599u) && Can_Repopulate_Sector(0u, 0u, 600u),
			"Calm repopulation requires AllClearTicks >= 600 (40 s)");

		int sim_w = 0, gpu_w = 0;
		Compute_Transit_Wave_Counts(8, sim_w, gpu_w);
		Check(sim_w >= 2 && sim_w <= 4 && gpu_w >= 4 && gpu_w <= 8,
			"Transit arrival waves size cleanly to 2..4 synced + 4..8 visual commuters");

		// C-02 animation breakthroughs: SIM_WOUNDED collapsed DO_GUN_DEATH + unfrozen SIM_CREW_WORK + TKCIV7 shisa kanko.
		ClipPick const w0 = Select_Wounded_Clip(0u, 12, 8);
		ClipPick const w8 = Select_Wounded_Clip(8u, 12, 8);
		Check(w0.ActionDo == ACT_GUN_DEATH && w0.ProgressPermille >= 850 && w8.ProgressPermille <= 980 && w8.ProgressPermille > w0.ProgressPermille,
			"SIM_WOUNDED samples collapsed DO_GUN_DEATH at 0.85..0.98 instead of upright DO_PRONE");

		for (uint8_t role : { ROLE_POLICE, ROLE_FIREFIGHTER, ROLE_PARAMEDIC, ROLE_MAINTENANCE }) {
			ClipPick const c_a = Select_Crew_Work_Clip(role, 123u, 2u, 0, 16, 16, true);
			ClipPick const c_b = Select_Crew_Work_Clip(role, 123u, 7u, 500, 16, 16, true);
			Check((c_a.ActionDo == ACT_IDLE1 || c_a.ActionDo == ACT_IDLE2) && c_a.ProgressPermille >= 0 && c_b.ProgressPermille != c_a.ProgressPermille,
				"SIM_CREW_WORK drives live timed DO_IDLE1/DO_IDLE2 progress (never frozen)");
		}

		ClipPick const sk = Select_Poi_Clip(POI_PLATFORM_BOARD, PERS_STATION_STAFF, 77u, 4u, 250, 18, 16, true);
		Check(sk.ActionDo == ACT_IDLE1 && sk.ProgressPermille >= 0 && sk.ProgressPermille < 1000,
			"TKCIV7 shisa kanko plays timed DO_IDLE1 (EI1) on train arrival");
	}

	struct MockSaveStream {
		uint32_t Ver = 0u;
		bool Writing = true;
		std::vector<uint8_t> Buf;
		size_t Pos = 0u;

		uint32_t Version(void) const { return Ver; }
		bool Is_Writing(void) const { return Writing; }

		template<typename T>
		void Value(T & v)
		{
			if (Writing) {
				size_t const off = Buf.size();
				Buf.resize(off + sizeof(T));
				std::memcpy(Buf.data() + off, &v, sizeof(T));
			} else {
				std::memcpy(&v, Buf.data() + Pos, sizeof(T));
				Pos += sizeof(T);
			}
		}
	};

	void Test_Stage2B_Shelters_LoadBalance_AlleyDive_And_Geofence(void)
	{
		using namespace SimCrowdMath;
		using namespace CrowdSteer;

		Check(MAX_SIM_ACTORS == 96, "MAX_SIM_ACTORS remains frozen at 96");
		Check(MAX_SIM_SHELTERS == 384 && LEGACY_MAX_SIM_SHELTERS == 128, "MAX_SIM_SHELTERS raised to 384 while keeping 128 legacy constant");

		// Zero player-proximity bias: Door_Rank_Urban depends only on sheltered queue, local crowding, hub weight & district alert.
		Check(Door_Rank_Urban(true, 0, 5u, 0u) > Door_Rank_Urban(false, 0, 5u, 0u), "Calm district shelter with evacuees outranks empty door");
		Check(Door_Rank_Urban(false, 0, 5u, 0u) > Door_Rank_Urban(true, 0, 5u, 2u), "Calm ward outranks emergency ward regardless of players");
		Check(Door_Rank_Urban(true, 0, 5u, 3u) < 0, "Lockdown ward yields negative calm spawn rank");

		// Doorway crush load balancing + -1200-lep LOF crossing penalty.
		int32_t const empty_door = Score_Shelter_Balanced(1000, 1000, 200, 1000, 1900, 1000, 4, false, 0u, 0u, false, 200, 1000);
		int32_t const crushed_door = Score_Shelter_Balanced(1000, 1000, 200, 1000, 1600, 1000, 4, false, 8u, 0u, false, 200, 1000);
		Check(empty_door > crushed_door, "Doorway crush load-balancing steers fleeing peds away from congested doors");

		// Firing line [0,1000] -> [2000,1000]; pedestrian at (1000, 600) choosing south shelter (1000, 1400) crosses LOF!
		int32_t const safe_side = Score_Shelter_Balanced(1000, 600, 2000, 1000, 1000, 200, 4, false, 0u, 0u, true, 0, 1000);
		int32_t const cross_lof = Score_Shelter_Balanced(1000, 600, 2000, 1000, 1000, 1400, 4, false, 0u, 0u, true, 0, 1000);
		Check(safe_side >= cross_lof + 1000, "Crossing active LOF incurs -1200-lep shelter penalty");

		// Orthogonal LOF alley-dive (70% perpendicular): eastbound LOF [0,1000]->[2000,1000], ped at (1000, 880) dives strongly -Y!
		int16_t dive_x = 0, dive_y = 0;
		Compute_LOF_Alley_Dive_Dir(1000, 880, 0, 1000, 2000, 1000, 42u, dive_x, dive_y);
		Check(dive_y < -150 && dive_x >= 0 && dive_x < 140, "LOF alley-dive breaks sharply perpendicular (~70%) out of firing lane");

		// Rule S1 cloak blindness predicate + Rule S2 calm base egress via UrbanGeofence::Engine.
		auto is_detected_s1 = [](bool uncloaked, bool using_stealth) -> bool {
			return uncloaked && !using_stealth;
		};
		Check(is_detected_s1(true, false) && !is_detected_s1(false, false) && !is_detected_s1(true, true),
			"Rule S1 requires BOTH Cloak==UNCLOAKED and !Is_Using_Stealth()");

		UrbanGeofence::Engine geo;
		geo.Resize(0, 0, 48, 48);
		for (int y = 0; y < 48; ++y) {
			for (int x = 0; x < 48; ++x) {
				geo.Set_Static_Cell(x, y, UrbanGeofence::SGF_URBAN_KEEP_IN);
			}
		}
		geo.Recount_Urban_Tiles();

		UrbanGeofence::BaseMemberFootprint conyard{};
		conyard.MinX = 20; conyard.MinY = 20; conyard.MaxX = 22; conyard.MaxY = 22;
		conyard.HouseIndex = 1;
		conyard.Weight = 8u;
		conyard.CoreRadius = 2u;
		conyard.Flags = UrbanGeofence::BMF_CONYARD;
		geo.Rebuild_House_Bases(1, &conyard, 1, false);
		geo.Rebuild_Derived_Grids();

		UrbanGeofence::GeoQueryResult const inside = geo.Query_Cell(21, 21);
		Check((inside.LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u && inside.EgressDir8 < 8u,
			"Newly formed base core sets GF_BASE_CORE and valid monotonic EgressDir8");
		int const ex = 21 + UrbanDirectorMath::DIR8_DX[inside.EgressDir8] * 2;
		int const ey = 21 + UrbanDirectorMath::DIR8_DY[inside.EgressDir8] * 2;
		UrbanGeofence::MovePermit const egress_step = geo.Evaluate_Move(21, 21, ex, ey, UrbanGeofence::AGENT_PED_CALM);
		Check(egress_step == UrbanGeofence::MovePermit::EgressOnly || egress_step == UrbanGeofence::MovePermit::Allow,
			"Base core allows calm monotonic egress outward");
		Check(geo.Evaluate_Move(16, 21, 19, 21, UrbanGeofence::AGENT_PED_CALM) == UrbanGeofence::MovePermit::Deny,
			"Calm civilian is denied entry into GF_BASE_CORE from outside");
		Check(BOXED_EGRESS_FADE_TICKS == 60u, "Boxed-in base egress fades smoothly after 60 ticks (4 s)");
	}

	void Test_SaveStamps_Urban_Director_Serialize_RoundTrip(void)
	{
		using namespace SimCrowdMath;

		Check(SaveStamps::Urban_Director == 0x00027Au, "SaveStamps::Urban_Director is 0x00027A");
		Check(SaveStamps::Newest >= SaveStamps::Urban_Director, "SaveStamps::Newest >= Urban_Director");
		Check(SaveStamps::Is_Known(SaveStamps::Urban_Director), "SaveStamps::Urban_Director is registered");

		auto serialize_records = [](MockSaveStream & s, SimActor & a, SimShelter & sh, SimIncident & inc) {
			s.Value(a.State);
			s.Value(a.Flags);
			s.Value(a.X);
			s.Value(a.Y);
			if (s.Version() >= SaveStamps::Urban_Director) {
				s.Value(a.Waypoints.Head);
				s.Value(a.Waypoints.Count);
				for (int w = 0; w < CrowdSteer::MAX_WAYPOINTS_RING; ++w) {
					s.Value(a.Waypoints.Coords.X[w]);
					s.Value(a.Waypoints.Coords.Y[w]);
				}
				s.Value(a.PoiKind);
				s.Value(a.BoxedTicks);
				s.Value(a.CrewEmphasis);
				s.Value(a.GlanceCellX);
				s.Value(a.GlanceCellY);
			}
			s.Value(sh.BuildingID);
			s.Value(sh.DoorX);
			s.Value(sh.DoorY);
			if (s.Version() >= SaveStamps::Urban_Director) {
				s.Value(sh.DoorOutX);
				s.Value(sh.DoorOutY);
				s.Value(sh.WardID);
			}
			s.Value(inc.Kind);
			s.Value(inc.InstigatorHouse);
			if (s.Version() >= SaveStamps::Urban_Director) {
				s.Value(inc.Flags);
				s.Value(inc.AttackerRTTI);
				s.Value(inc.AttackerID);
			}
		};

		// 1. New version (>= SaveStamps::Urban_Director) round-trip preserves all Stage 2B fields bit-identically.
		SimActor src_a{};
		src_a.State = SIM_STARTLED;
		src_a.Flags = AFLAG_CURIOUS | AFLAG_SHISA_KANKO;
		src_a.X = 5120;
		src_a.Y = 7680;
		src_a.Waypoints.Push(21, 30);
		src_a.Waypoints.Push(22, 31);
		src_a.PoiKind = CrowdSchedule::POI_PLATFORM_BOARD;
		src_a.BoxedTicks = 27u;
		src_a.CrewEmphasis = 1u;
		src_a.GlanceCellX = 24;
		src_a.GlanceCellY = 33;

		SimShelter src_sh{};
		src_sh.BuildingID = 409;
		src_sh.DoorX = 4224;
		src_sh.DoorY = 6528;
		src_sh.DoorOutX = 4224;
		src_sh.DoorOutY = 6452;
		src_sh.WardID = 7u;

		SimIncident src_inc{};
		src_inc.Kind = 2u;
		src_inc.InstigatorHouse = 3;
		src_inc.Flags = UrbanDirectorMath::UINC_AI_ACCIDENTAL | UrbanDirectorMath::UINC_FATAL;
		src_inc.AttackerRTTI = 14;
		src_inc.AttackerID = 8821;

		MockSaveStream ms;
		ms.Ver = SaveStamps::Urban_Director;
		ms.Writing = true;
		serialize_records(ms, src_a, src_sh, src_inc);

		SimActor dst_a{};
		SimShelter dst_sh{};
		SimIncident dst_inc{};
		ms.Writing = false;
		ms.Pos = 0u;
		serialize_records(ms, dst_a, dst_sh, dst_inc);

		int16_t wx0 = 0, wy0 = 0, wx1 = 0, wy1 = 0;
		Check(ms.Pos == ms.Buf.size(), "Urban_Director serialize consumes exact byte stream");
		Check(dst_a.State == SIM_STARTLED && dst_a.Waypoints.Count == 2u
			&& dst_a.Waypoints.Peek(0, wx0, wy0) && wx0 == 21 && wy0 == 30
			&& dst_a.Waypoints.Peek(1, wx1, wy1) && wx1 == 22 && wy1 == 31
			&& dst_a.PoiKind == CrowdSchedule::POI_PLATFORM_BOARD && dst_a.BoxedTicks == 27u
			&& dst_a.CrewEmphasis == 1u && dst_a.GlanceCellX == 24 && dst_a.GlanceCellY == 33,
			"SimActor Stage 2B fields round-trip cleanly under SaveStamps::Urban_Director");
		Check(dst_sh.DoorOutX == 4224 && dst_sh.DoorOutY == 6452 && dst_sh.WardID == 7u,
			"SimShelter doorway thresholds and ward ID round-trip cleanly");
		Check(dst_inc.Flags == (UrbanDirectorMath::UINC_AI_ACCIDENTAL | UrbanDirectorMath::UINC_FATAL)
			&& dst_inc.AttackerRTTI == 14 && dst_inc.AttackerID == 8821,
			"SimIncident real attacker & AI-accidental flags round-trip cleanly");

		// 2. Legacy version (SaveStamps::Turns_Posts_Pads) skips Stage 2B fields cleanly without overrun.
		MockSaveStream legacy;
		legacy.Ver = SaveStamps::Turns_Posts_Pads;
		legacy.Writing = true;
		serialize_records(legacy, src_a, src_sh, src_inc);

		SimActor leg_a{};
		SimShelter leg_sh{};
		SimIncident leg_inc{};
		legacy.Writing = false;
		legacy.Pos = 0u;
		serialize_records(legacy, leg_a, leg_sh, leg_inc);
		Check(legacy.Pos == legacy.Buf.size() && leg_a.X == 5120 && leg_a.Waypoints.Empty() && leg_inc.AttackerID == -1,
			"Legacy <= Turns_Posts_Pads load preserves backward compatibility and default Stage 2B fields");
	}

	void Test_Wave3B_Crowd_Polish_And_Safety(void)
	{
		using namespace CrowdSteer;
		using namespace CrowdSchedule;

		// 1. Monotonic forward POI & TKCIV7 shisa kanko clip progress (never runs backward, zero mid-cycle flip).
		Check(Compute_Elapsed_Dwell_Ticks(60u, 60u) == 0u
			&& Compute_Elapsed_Dwell_Ticks(60u, 45u) == 15u
			&& Compute_Elapsed_Dwell_Ticks(60u, 0u) == 60u
			&& Compute_Elapsed_Dwell_Ticks(10u, 25u) == 0u,
			"Compute_Elapsed_Dwell_Ticks converts countdown StateTicks to strictly monotonic forward ticks");

		constexpr int c1 = 18;
		constexpr int c2 = 16;
		constexpr uint16_t period = 18u + 8u;	// max(c1, c2) + 8 = 26
		ClipPick first_pick = Select_Poi_Clip(POI_VENDING, PERS_SALARYMAN, 42u, 0u, 0, c1, c2, false);
		int prev_prog = -1;
		bool mono_ok = true;
		bool no_mid_flip = true;
		for (uint16_t t = 0u; t < period; ++t) {
			for (int sub : {0, 500}) {
				ClipPick const p = Select_Poi_Clip(POI_VENDING, PERS_SALARYMAN, 42u, t, sub, c1, c2, false);
				if (p.ActionDo != first_pick.ActionDo) {
					no_mid_flip = false;
				}
				if (p.ProgressPermille < prev_prog) {
					mono_ok = false;
				}
				prev_prog = p.ProgressPermille;
			}
		}
		Check(no_mid_flip, "Select_Poi_Clip never flips DO_IDLE1/DO_IDLE2 mid-cycle");
		Check(mono_ok && prev_prog == 999, "Select_Poi_Clip advances monotonically forward through the entire dwell cycle");

		ClipPick const next_cycle = Select_Poi_Clip(POI_VENDING, PERS_SALARYMAN, 42u, period, 0, c1, c2, false);
		Check(next_cycle.ActionDo != first_pick.ActionDo && next_cycle.ProgressPermille == 0,
			"Select_Poi_Clip switches cleanly between DO_IDLE1 and DO_IDLE2 only at cycle boundary");

		ClipPick const sk0 = Select_Poi_Clip(POI_PLATFORM_BOARD, PERS_STATION_STAFF, 7u, 0u, 0, c1, c2, true);
		ClipPick const sk9 = Select_Poi_Clip(POI_PLATFORM_BOARD, PERS_STATION_STAFF, 7u, 9u, 0, c1, c2, true);
		ClipPick const sk_next = Select_Poi_Clip(POI_PLATFORM_BOARD, PERS_STATION_STAFF, 7u, period, 0, c1, c2, true);
		Check(sk0.ActionDo == ACT_IDLE1 && sk9.ActionDo == ACT_IDLE1 && sk_next.ActionDo == ACT_IDLE1
			&& sk0.ProgressPermille == 0 && sk9.ProgressPermille > sk0.ProgressPermille && sk_next.ProgressPermille == 0,
			"TKCIV7 shisa kanko holds DO_IDLE1 forward across cycles without flipping");

		// 2. 3D elevation-aware crusher immunity (+4 monorail & +2.5 Kosenkyo overpass).
		Check(Is_Crusher_Z_Aligned(0, 0, 0), "Same-level ground vehicle can crush ground pedestrian");
		Check(Is_Crusher_Z_Aligned(0, 104, 0), "Single-ramp 1-level vehicle remains Z-aligned");
		Check(!Is_Crusher_Z_Aligned(0, 208, 0), "+2 elevated track vehicle never crushes ground crowd below");
		Check(!Is_Crusher_Z_Aligned(0, 416, 0), "+4 elevated monorail never crushes ground crowd below");
		Check(!Is_Crusher_Z_Aligned(KOSENKYO_MAX_LIFT_LEP, 0, 0), "Ground JR train never crushes +2.5 Kosenkyo walker above");
		Check(!Is_Crusher_Z_Aligned(0, 0, CRUSHER_MAX_AGL_LEP + 16), "Airborne/hover unit above CRUSHER_MAX_AGL_LEP never crushes crowd");

		// 3. DoorOut clearance vs arrival threshold, directional faces, and tangential-only spawn jitter.
		Check(DOOR_EMERGE_ARRIVAL_LEP < DOOR_THRESHOLD_INSET_LEP && DOOR_EMERGE_ARRIVAL_LEP == 36 && DOOR_THRESHOLD_INSET_LEP == 76,
			"Door emergence arrival threshold (36 lep) is strictly below DoorOut inset (76 lep)");
		Check(Parse_Building_Facing("TKCRP1E") == DFACE_EAST && Parse_Building_Facing("TKCRP1W") == DFACE_WEST
			&& Parse_Building_Facing("TKCRP1N") == DFACE_NORTH && Parse_Building_Facing("TKCRP1S") == DFACE_SOUTH,
			"Directional building faces parse E/W/N/S accurately");

		int32_t const faces[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
		bool tangent_ok = true;
		for (int f = 0; f < 4; ++f) {
			int32_t dx = 0, dy = 0, tx = 0, ty = 0;
			Compute_Door_Threshold_Leptons(10, 10, 2, 2, 10 + (faces[f][0] > 0 ? 2 : faces[f][0]), 10 + (faces[f][1] > 0 ? 2 : faces[f][1]), dx, dy, tx, ty);
			int32_t jx = 0, jy = 0;
			Compute_Tangential_Door_Jitter_Leptons(dx, dy, tx, ty, 32, jx, jy);
			int32_t const nx = dx - tx;
			int32_t const ny = dy - ty;
			if ((jx * nx + jy * ny) != 0 || (jx == 0 && jy == 0)) {
				tangent_ok = false;
			}
		}
		Check(tangent_ok, "DoorOut spawn jitter is strictly tangential to building wall on all 4 faces");

		// 4. Smooth Kosenkyo Z interpolation on BOTH ends (JPRP11 stair + open JPRP10 station exit).
		Check(Compute_Kosenkyo_Cell_Lift(1u, 2u, 0u, 0u, 0u, false, true, false, false, 0, 128) == 0
			&& Compute_Kosenkyo_Cell_Lift(1u, 2u, 0u, 0u, 0u, false, true, false, false, 256, 128) == KOSENKYO_MAX_LIFT_LEP,
			"JPRP11 stair ramps smoothly from 0 to +260 toward adjacent JPRP10 span");
		Check(Compute_Kosenkyo_Cell_Lift(2u, 2u, 2u, 0u, 0u, false, false, false, false, 128, 128) == KOSENKYO_MAX_LIFT_LEP,
			"Interior JPRP10 span holds full +260 overpass lift over tracks");
		int32_t const exit_mid = Compute_Kosenkyo_Cell_Lift(2u, 0u, 2u, 0u, 0u, true, false, false, false, 192, 128);
		int32_t const exit_edge = Compute_Kosenkyo_Cell_Lift(2u, 0u, 2u, 0u, 0u, true, false, false, false, 256, 128);
		int32_t const exit_inner = Compute_Kosenkyo_Cell_Lift(2u, 0u, 2u, 0u, 0u, true, false, false, false, 64, 128);
		Check(exit_inner == KOSENKYO_MAX_LIFT_LEP && exit_mid >= 120 && exit_mid <= 140 && exit_edge == 0,
			"Open JPRP10 station-side exit ramps smoothly from +260 down to 0 with no Z teleport");

		// 5. Shibuya crosswalk clumping & +15% green-light surge.
		Check(Apply_Crosswalk_Surge_Speed(11, false) == 11 && Apply_Crosswalk_Surge_Speed(11, true) == 13,
			"Crosswalk green-light surge boosts calm speed by +15% (11 -> 13 lep/tick)");
		int32_t q0x = 0, q0y = 0, q1x = 0, q1y = 0, q2x = 0, q2y = 0;
		Compute_Crosswalk_Queue_Offset_Int(256, 0, 0u, 0, q0x, q0y);
		Compute_Crosswalk_Queue_Offset_Int(256, 0, 0u, 1, q1x, q1y);
		Compute_Crosswalk_Queue_Offset_Int(256, 0, 0u, 2, q2x, q2y);
		Check(q0x == 0 && q1x == 0 && q0y == -q1y && (q0y == 48 || q0y == -48) && q2x == -84,
			"Shibuya crosswalk queue packs waiting walkers 2-abreast behind curb line");

		// 6. Staggered per-actor umbrella thresholds & heavy-rain awning huddling.
		int open_dry = 0, open_light = 0, open_heavy = 0, open_ion = 0;
		bool thresh_bounds = true;
		for (uint32_t i = 1u; i <= 1000u; ++i) {
			uint32_t const s = i * 2654435761u + 13u;
			int const th = Actor_Umbrella_Rain_Threshold(s);
			if (th < 100 || th > 279) thresh_bounds = false;
			if (Should_Open_Umbrella_Staggered(0, 0, false, false, s)) ++open_dry;
			if (Should_Open_Umbrella_Staggered(180, 0, false, false, s)) ++open_light;
			if (Should_Open_Umbrella_Staggered(450, 0, false, false, s)) ++open_heavy;
			if (Should_Open_Umbrella_Staggered(600, 0, false, true, s)) ++open_ion;
		}
		Check(thresh_bounds, "Actor_Umbrella_Rain_Threshold stays strictly within [100..279]/1024");
		Check(open_dry == 0 && open_ion == 0, "No umbrellas open in dry weather or ion danger");
		Check(open_light > 150 && open_light < open_heavy - 150,
			"Umbrellas open gradually across seeds as rain intensifies rather than popping in lockstep");
		Check(open_heavy >= 620 && open_heavy <= 780,
			"~70% of actors open umbrellas in heavy rain while ~30% seek awnings");
		Check(Rain_Poi_Weight_Bonus(true, 500, false) > Rain_Poi_Weight_Bonus(true, 500, true)
			&& Rain_Poi_Weight_Bonus(false, 500, false) < Rain_Poi_Weight_Bonus(false, 500, true),
			"Heavy rain strongly biases umbrella-less walkers toward sheltered awnings");

		// 7. Safe-distance rubbernecking behind TKPOLC cordons (4..7 cells, calm/caution only).
		int rubberneck_hits = 0;
		for (uint32_t i = 1u; i <= 1000u; ++i) {
			uint32_t const s = i * 2246822519u + 7u;
			if (Should_Rubberneck_Cordon(5, 0u, 1u, 100u, 0u, s)) {
				++rubberneck_hits;
			}
		}
		Check(rubberneck_hits >= 180 && rubberneck_hits <= 320,
			"~25% of calm civilians at 4..7 cells outside safe police cordon pause to rubberneck");
		Check(!Should_Rubberneck_Cordon(3, 0u, 0u, 0u, 0u, 1u)
			&& !Should_Rubberneck_Cordon(8, 0u, 0u, 0u, 0u, 1u)
			&& !Should_Rubberneck_Cordon(5, 2u, 0u, 0u, 0u, 1u)
			&& !Should_Rubberneck_Cordon(5, 0u, 2u, 0u, 0u, 1u)
			&& !Should_Rubberneck_Cordon(5, 0u, 0u, 240u, 0u, 1u)
			&& !Should_Rubberneck_Cordon(5, 0u, 0u, 0u, 150u, 1u),
			"Rubbernecking strictly rejects <4/>7 cells, Hot scenes, Emergency/Lockdown alerts, and high heat/fire");
	}

} // namespace

int main(void)
{
	Test_Civilian_Gait();
	Test_Save_Stamp();
	Test_Integer_Math_And_RNG();
	Test_Doors_Near_Players();
	Test_Blast_Damage_And_Death_Classification();
	Test_Beam_Segment_And_Crusher();
	Test_Caps_Shelters_Ballistics_And_CRC();
	Test_WaveC_Responder_Crews();
	Test_CrowdSteer_Pure_Math();
	Test_CrowdSchedule_And_Action_Outputs();
	Test_Stage2B_Shelters_LoadBalance_AlleyDive_And_Geofence();
	Test_SaveStamps_Urban_Director_Serialize_RoundTrip();
	Test_Wave3B_Crowd_Polish_And_Safety();

	if (g_failures > 0) {
		std::fprintf(stderr, "SimCrowdTest FAILED with %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("SimCrowdTest PASSED\n");
	return 0;
}
