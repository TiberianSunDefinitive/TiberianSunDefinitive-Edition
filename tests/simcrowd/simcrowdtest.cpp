/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "savestamps.h"
#include "simcrowdmath.h"

#include <cstdio>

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

	if (g_failures > 0) {
		std::fprintf(stderr, "SimCrowdTest FAILED with %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("SimCrowdTest PASSED\n");
	return 0;
}
