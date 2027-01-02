/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "roadtrafficmath.h"
#include "savestamps.h"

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
		Check(SaveStamps::Road_Traffic == 0x000272u, "SaveStamps::Road_Traffic is 0x000272");
		Check(SaveStamps::Road_Traffic_Civic == 0x000273u, "SaveStamps::Road_Traffic_Civic is 0x000273");
		Check(SaveStamps::Urban_Civilians_WaveC == 0x000274u, "SaveStamps::Urban_Civilians_WaveC is 0x000274");
		Check(SaveStamps::Urban_Civilians_WaveE == 0x000275u, "SaveStamps::Urban_Civilians_WaveE is 0x000275");
		Check(SaveStamps::Urban_Director == 0x00027Au, "SaveStamps::Urban_Director is 0x00027A");
		Check(SaveStamps::Newest >= SaveStamps::Urban_Director, "SaveStamps::Newest is at least Urban_Director");
		Check(SaveStamps::Is_Known(SaveStamps::Road_Traffic) && SaveStamps::Is_Known(SaveStamps::Road_Traffic_Civic)
			&& SaveStamps::Is_Known(SaveStamps::Urban_Civilians_WaveC) && SaveStamps::Is_Known(SaveStamps::Urban_Civilians_WaveE)
			&& SaveStamps::Is_Known(SaveStamps::Urban_Director),
			"RoadTraffic and Urban_Director stamps are known");
		Check(SaveStamps::Sim_Crowds + 1u == SaveStamps::Road_Traffic && SaveStamps::Road_Traffic + 1u == SaveStamps::Road_Traffic_Civic
			&& SaveStamps::Road_Traffic_Civic + 1u == SaveStamps::Urban_Civilians_WaveC
			&& SaveStamps::Urban_Civilians_WaveC + 1u == SaveStamps::Urban_Civilians_WaveE,
			"Stamps 0x000271..0x000275 are consecutive");
	}

	void Test_Ambient_Caps_And_Ion_Evacuation(void)
	{
		using namespace RoadTrafficMath;

		int const day_cap = Compute_Ambient_Cap(420, 24, true, 0, 0, 0, false, CrowdMath::MODE_AUTO);
		int const night_cap = Compute_Ambient_Cap(420, 24, true, 1024, 0, 0, false, CrowdMath::MODE_AUTO);
		int const sparse_cap = Compute_Ambient_Cap(420, 24, true, 0, 0, 0, false, CrowdMath::MODE_SPARSE);
		int const rich_cap = Compute_Ambient_Cap(420, 24, true, 0, 0, 0, false, CrowdMath::MODE_RICH);
		int const ion_cap = Compute_Ambient_Cap(420, 24, true, 0, 0, 0, true, CrowdMath::MODE_RICH);
		int const dust_cap = Compute_Ambient_Cap(420, 24, true, 0, 0, 700, false, CrowdMath::MODE_AUTO);
		int const none_cap = Compute_Ambient_Cap(420, 24, true, 0, 0, 0, false, CrowdMath::MODE_NONE);
		int const rural_cap = Compute_Ambient_Cap(12, 1, false, 0, 0, 0, false, CrowdMath::MODE_AUTO);

		Check(day_cap >= 4 && day_cap <= MAX_AMBIENT_SLOTS, "Urban daytime ambient car cap is positive and strictly bounded");
		Check(night_cap > 0 && night_cap < day_cap, "Night softens traffic volume without emptying arteries");
		Check(sparse_cap < day_cap && rich_cap >= day_cap, "Sparse/Rich overrides scale road traffic cap");
		Check(ion_cap == 0, "Approaching or active ion storm halts road traffic spawns");
		Check(dust_cap == 0, "Heavy dust storm suppresses road traffic");
		Check(none_cap == 0, "Crowds=None disables road traffic");
		Check(rural_cap == 0, "Maps with <24 road cells do not spawn road traffic");
	}

	void Test_Incident_Mapping_Standoff_Portals_And_Yield(void)
	{
		using namespace RoadTrafficMath;

		Check(Primary_Role_For_Incident(SimCrowdMath::INC_BURN) == ROLE_FIRE, "Burn incident dispatches Firefighter");
		Check(Primary_Role_For_Incident(SimCrowdMath::INC_INJURY) == ROLE_AMBULANCE, "Injury incident dispatches Ambulance");
		Check(Primary_Role_For_Incident(SimCrowdMath::INC_FATALITY) == ROLE_AMBULANCE, "Fatality dispatches Ambulance");
		Check(Primary_Role_For_Incident(SimCrowdMath::INC_COLLAPSE) == ROLE_AMBULANCE, "Collapse dispatches Ambulance");
		Check(Primary_Role_For_Incident(SimCrowdMath::INC_TIB_MELT) == ROLE_SWEEPER, "Tiberium melt dispatches Sweeper");
		Check(Primary_Role_For_Incident(SimCrowdMath::INC_COMBAT_PANIC) == ROLE_POLICE, "Combat panic dispatches Police");
		Check(Incident_Warrants_Police(SimCrowdMath::INC_FATALITY) && Incident_Warrants_Police(SimCrowdMath::INC_COLLAPSE), "Fatalities and collapses also warrant Police cordon");
		Check(Incident_Warrants_Police(SimCrowdMath::INC_INJURY) && Incident_Warrants_Police(SimCrowdMath::INC_COMBAT_PANIC), "Armed injury and combat panic warrant Police dispatch");

		int sx = 0;
		int sy = 0;
		Compute_StandOff_Cell(10, 50, 30, 50, 3, sx, sy);
		Check(sx == 27 && sy == 50, "Standoff cell stops 3 cells west of target along approach vector");

		int32_t const too_close = Score_Portal_Int(22, 50, 25, 50, 6, true, true);
		int32_t const near_edge = Score_Portal_Int(10, 50, 25, 50, 6, true, true);
		int32_t const far_edge = Score_Portal_Int(2, 50, 25, 50, 6, true, true);
		int32_t const flee_far = Score_Portal_Int(2, 50, 25, 50, 6, false, true);
		int32_t const flee_near = Score_Portal_Int(10, 50, 25, 50, 6, false, true);
		Check(too_close < -50000, "Portal closer than min_dist is rejected");
		Check(near_edge > far_edge, "Dispatch prefers closer valid portal");
		Check(flee_far > flee_near, "Fleeing prefers farther valid exit portal");

		Check(Should_Yield_To_Military(20, 20, 30, 20, 22, 20), "Eastbound car yields to military unit 2 cells ahead");
		Check(!Should_Yield_To_Military(20, 20, 30, 20, 17, 20), "Eastbound car does not yield to military unit 3 cells behind");
		Check(Should_Yield_To_Military(20, 20, 30, 20, 19, 20), "Adjacent military unit always triggers yield");

		Check(!Should_Responder_Retreat(80, 100, 1), "Healthy responder stays on scene");
		Check(Should_Responder_Retreat(40, 100, 0), "Heavily damaged responder (<45% HP) retreats");
		Check(Should_Responder_Retreat(95, 100, 3), "Responder surrounded by 3+ active hostiles retreats");

		uint32_t s1 = 0x524F4144u;
		uint32_t s2 = 0x524F4144u;
		bool same = true;
		for (int i = 0; i < 32; ++i) {
			if (Lcg_Next(s1) != Lcg_Next(s2)) {
				same = false;
			}
		}
		Check(same, "RoadTraffic private LCG is deterministic");
		Check(Mix_CRC(2166136261u, 10u) != Mix_CRC(2166136261u, 11u), "Mix_CRC reacts to state changes");
	}

	void Test_Death_Kept_For_Police(void)
	{
		using namespace RoadTrafficMath;

		SimCrowdMath::SimIncident death;
		death.Kind = SimCrowdMath::INC_FATALITY;
		death.Severity = 10;	// The highest any incident is recorded with.
		death.Frame = 1000u;
		Check(Is_Death_Open(death, 1000u) && Is_Death_Open(death, 1000u + DEATH_KEPT_TICKS), "A death waits 20 seconds for a police car");
		Check(!Is_Death_Open(death, 1001u + DEATH_KEPT_TICKS), "... and no longer");
		Check(!Is_Death_Open(death, 999u), "A death from after the present tick does not count");
		death.Severity |= SimCrowdMath::INCIDENT_ANSWERED_BIT;
		Check(!Is_Death_Open(death, 1010u), "A death a car has set out for is not answered twice");
		death.Severity = 0x80u | 6u;
		Check(Is_Death_Open(death, 1010u), "The mark of the riot police is another one");
		death.Kind = SimCrowdMath::INC_INJURY;
		Check(!Is_Death_Open(death, 1010u), "Only deaths are kept");

		Check(Crew_Way_There(4) == 0 && Crew_Way_Back(4) == 0, "By the road the time on the scene stays as it was");
		bool there = true, back = true;
		for (int cells = 5; cells <= POLICE_WALK_CELLS + 3; ++cells) {
			there &= Crew_Way_There(cells) + ON_SCENE_DURATION_TICKS / 2 >= cells * LEPTONS_PER_CELL / SimCrowdMath::CREW_LEPTONS_PER_TICK;
			back &= Crew_Way_Back(cells) * SimCrowdMath::FLEE_LEPTONS_PER_TICK >= cells * LEPTONS_PER_CELL;
		}
		Check(there && back, "Officers have half their time left at a distant scene and reach the car again before it leaves");
	}

	void Test_WaveB_Stations_Alert_And_Cordons(void)
	{
		using namespace RoadTrafficMath;

		Check(Classify_Station_Flag("TKKOBNS", false) == PFLAG_POLICE_STATION, "Tokyo Koban classifies as Police Station");
		Check(Classify_Station_Flag("TKFIRES", false) == PFLAG_FIRE_STATION, "Tokyo Firehouse classifies as Fire Station");
		Check(Classify_Station_Flag("TKAARFS", false) == PFLAG_FIRE_STATION, "Airport ARFF classifies as Fire Station");
		Check(Classify_Station_Flag("TKHOSPS", false) == PFLAG_HOSPITAL, "Tokyo Hospital classifies as Hospital");
		Check(Classify_Station_Flag("TKPEN3S", false) == PFLAG_HOSPITAL, "Tokyo Tiled Clinic classifies as Hospital");
		Check(Classify_Station_Flag("TKHOS1S", false) == PFLAG_NONE, "Tokyo Townhouse (TKHOS1S) is NOT misclassified as Hospital");
		Check(Classify_Station_Flag("TKHOS2E", false) == PFLAG_NONE, "Tokyo Townhouse (TKHOS2E) is NOT misclassified as Hospital");
		Check(Classify_Station_Flag("TKCLINS", false) == PFLAG_HOSPITAL, "Tokyo Clinic classifies as Hospital");
		Check(Classify_Station_Flag("CAHOSP", true) == PFLAG_HOSPITAL, "Stock Tech Hospital classifies as Hospital");
		Check(Classify_Station_Flag("TKPRK1S", false) == PFLAG_GARAGE, "Tokyo Parking deck classifies as Garage");
		Check(Classify_Station_Flag("TKAPRK1S", false) == PFLAG_GARAGE, "Tokyo Airport parking structure classifies as Garage");
		Check(Classify_Station_Flag("TKSUPR1S", false) == PFLAG_GARAGE, "Tokyo Supermarket parking lot classifies as Garage");
		Check(Classify_Station_Flag("CAGAR1", false) == PFLAG_GARAGE, "Stock urban parking garage classifies as Garage");
		Check(Classify_Station_Flag("TKWRHSS", false) == PFLAG_NONE, "Tokyo Parcel Warehouse is not a Garage");
		Check(Classify_Station_Flag("TKGRIDS", false) == PFLAG_NONE, "Tokyo Power Grid Substation is not a Garage");
		Check(Classify_Station_Flag("TKCRP1S", false) == PFLAG_NONE, "Generic office tower is not a dedicated station");

		int32_t const s_koban = Score_Portal_For_Role(10, 50, PFLAG_POLICE_STATION | PFLAG_VALID, ROLE_POLICE, 35, 50, 5, true);
		int32_t const s_edge = Score_Portal_For_Role(18, 50, PFLAG_EDGE | PFLAG_VALID, ROLE_POLICE, 35, 50, 5, true);
		Check(s_koban > s_edge, "Intact Koban station outscores nearer generic edge portal for Police dispatch");

		int32_t const s_hosp = Score_Portal_For_Role(8, 50, PFLAG_HOSPITAL | PFLAG_VALID, ROLE_AMBULANCE, 35, 50, 2, true);
		int32_t const s_gar = Score_Portal_For_Role(18, 50, PFLAG_GARAGE | PFLAG_VALID, ROLE_AMBULANCE, 35, 50, 2, true);
		Check(s_hosp > s_gar, "Intact Hospital outscores closer garage for Ambulance dispatch/evacuation");

		uint16_t const cd_station = Compute_Responder_Cooldown(true, ALERT_CALM);
		uint16_t const cd_mutual = Compute_Responder_Cooldown(false, ALERT_CALM);
		uint16_t const cd_emerg = Compute_Responder_Cooldown(true, ALERT_EMERGENCY);
		Check(cd_mutual > cd_station, "Destroying city station slows dispatch to mutual-aid cooldown");
		Check(cd_emerg < cd_station, "Emergency alert accelerates responder dispatch readiness");

		Check(Compute_Civic_Alert_Level(0, 0, 0, false) == ALERT_CALM, "Quiet city stays CALM");
		Check(Compute_Civic_Alert_Level(1, 0, 0, false) == ALERT_CAUTION, "First incident raises CAUTION");
		Check(Compute_Civic_Alert_Level(4, 2, 1, false) == ALERT_EMERGENCY, "Sustained urban combat raises EMERGENCY");
		Check(Compute_Civic_Alert_Level(0, 20, 1, false) == ALERT_LOCKDOWN, "High civilian casualties trigger LOCKDOWN");
		Check(Compute_Civic_Alert_Level(0, 0, 0, true) == ALERT_LOCKDOWN, "Ion danger forces immediate LOCKDOWN");
		Check(Alert_Cap_Percent(ALERT_CALM) == 100 && Alert_Cap_Percent(ALERT_CAUTION) == 75
			&& Alert_Cap_Percent(ALERT_EMERGENCY) == 40 && Alert_Cap_Percent(ALERT_LOCKDOWN) == 15,
			"Civic alert cap percentages step down cleanly 100/75/40/15");

		Check(Is_Inside_Cordon(35, 35, 30, 30), "Cell within 7 cells of police cordon is blocked for ambient traffic");
		Check(!Is_Inside_Cordon(42, 35, 30, 30), "Cell 12 cells away from police cordon stays open");
	}

	void Test_WaveC_Transit_And_Bailout(void)
	{
		using namespace RoadTrafficMath;

		uint8_t const stn = Classify_Station_Flag("TKSTN1S", false);
		uint8_t const sub = Classify_Station_Flag("TKSUBWS", false);
		Check((stn & PFLAG_TRANSIT_HUB) != 0u && (stn & PFLAG_GARAGE) == 0u, "Tokyo station classifies as transit hub only");
		Check((sub & PFLAG_TRANSIT_HUB) != 0u, "Tokyo subway entrance classifies as transit hub");

		Check(Is_Transit_Vehicle_Name("TKTAXI") && Is_Transit_Vehicle_Name("TKSHTL") && Is_Transit_Vehicle_Name("BUS"),
			"Taxis, shuttles, and buses qualify for transit curb drop-offs");
		Check(!Is_Transit_Vehicle_Name("TKSEDN") && !Is_Transit_Vehicle_Name("TKKOBV"),
			"Private sedans and police cars do not make commuter curb stops");

		Check(!Should_Car_Bailout(80, 100, VFLAG_NONE), "Lightly scratched car (>60% HP) keeps driving");
		Check(Should_Car_Bailout(55, 100, VFLAG_NONE), "Damaged civilian car (<=60% HP) triggers driver bailout");
		Check(!Should_Car_Bailout(55, 100, VFLAG_BAILED_OUT), "Driver bailout triggers at most once per vehicle");
		Check(!Should_Car_Bailout(0, 100, VFLAG_NONE), "Already destroyed vehicle does not bail out");
	}

	void Test_WaveE_Riot_Escalation(void)
	{
		using namespace RoadTrafficMath;

		Check(RIOT_CASUALTY_THRESHOLD == 5, "Anti-suicide Riot Police threshold requires 5 intentional civilian kills");
		Check(!Should_Deploy_Riot_Police(0, false, 0, 0u), "Peaceful house does not trigger Riot Police");
		Check(!Should_Deploy_Riot_Police(RIOT_CASUALTY_THRESHOLD - 1, false, 0, 0u), "Below casualty threshold does not deploy Riot Police");
		Check(Should_Deploy_Riot_Police(RIOT_CASUALTY_THRESHOLD, false, 0, 0u), "Crossing civilian casualty threshold mobilizes Riot Police");
		Check(!Should_Deploy_Riot_Police(10, true, 0, 0u), "Ion danger blocks Riot Police deployment");
		Check(!Should_Deploy_Riot_Police(10, false, MAX_RIOT_SLOTS, 0u), "Strict Riot Police cap blocks excess spawns");
		Check(!Should_Deploy_Riot_Police(10, false, 0, 120u), "Active Riot Police cooldown gates repeat deployment");

		// Anti-suicide scene gates (AI-16): skip AI accidental kills, hot combat >= 600, GF_BASE_CORE, and turrets.
		Check(Should_Deploy_Riot_In_Scene(5, false, 0, 0u, 100u, false, false, false), "Clean intentional massacre deploys Riot Police");
		Check(!Should_Deploy_Riot_In_Scene(8, false, 0, 0u, 100u, false, false, true), "UINC_AI_ACCIDENTAL kills do not trigger Riot Police");
		Check(!Should_Deploy_Riot_In_Scene(8, false, 0, 0u, HOT_COMBAT_HEAT, false, false, false), "CombatHeat >= 600 suppresses Riot Police");
		Check(!Should_Deploy_Riot_In_Scene(8, false, 0, 0u, 50u, true, false, false), "GF_BASE_CORE suppresses Riot Police");
		Check(!Should_Deploy_Riot_In_Scene(8, false, 0, 0u, 50u, false, true, false), "Active turret coverage suppresses Riot Police");

		Check(Is_Safe_Riot_Target_Pure(true, false, false, false, 200u, 1), "Uncloaked exposed aggressor outside base/turrets is valid Riot target");
		Check(!Is_Safe_Riot_Target_Pure(false, false, false, false, 0u, 0), "Cloaked aggressor is invisible to Riot Police (Rule S1)");
		Check(!Is_Safe_Riot_Target_Pure(true, true, false, false, 0u, 0), "Stealth-active aggressor is invisible to Riot Police (Rule S1)");
		Check(!Is_Safe_Riot_Target_Pure(true, false, true, false, 0u, 0), "Aggressor in GF_BASE_CORE is refused by Riot Police");
		Check(!Is_Safe_Riot_Target_Pure(true, false, false, true, 0u, 0), "Aggressor under base turret is refused by Riot Police");
		Check(!Is_Safe_Riot_Target_Pure(true, false, false, false, HOT_COMBAT_HEAT, 0), "Aggressor in hot combat zone is refused by Riot Police");
		Check(!Is_Safe_Riot_Target_Pure(true, false, false, false, 0u, 2), "Aggressor escorted by >= 2 heavy armor units is refused");

		Check(!Should_Riot_Retreat(120, 140, 100u, 900u, 30u, false), "Healthy active Riot Police officer holds post");
		Check(Should_Riot_Retreat(50, 140, 100u, 900u, 0u, false), "Heavily wounded Riot Police (<40% HP) withdraws");
		Check(Should_Riot_Retreat(140, 140, 900u, 900u, 0u, false), "Expired Riot Police officer withdraws cleanly");
		Check(Should_Riot_Retreat(140, 140, 100u, 900u, RIOT_IDLE_RETREAT_TICKS, false), "Idle Riot Police officer withdraws when threat leaves");
		Check(Should_Riot_Retreat(140, 140, 100u, 900u, 0u, true), "Ion danger immediately recalls Riot Police");

		Check(Should_Stop_For_Rail_Crossing(10, 10, 16, 10, false, 12, 10), "Approaching vehicle halts ahead of active rail grade crossing");
		Check(!Should_Stop_For_Rail_Crossing(10, 10, 4, 10, false, 12, 10), "Vehicle moving away from rail crossing does not halt");
		Check(!Should_Stop_For_Rail_Crossing(12, 10, 16, 10, true, 12, 10), "Vehicle already on rail cell keeps driving off the tracks");
		Check(!Should_Stop_For_Rail_Crossing(10, 10, 20, 10, false, 16, 10), "Distant rail crossing beyond 3 cells does not prematurely stop traffic");
		Check(!Should_Stop_For_Rail_Crossing(10, 10, 16, 10, false, 11, 11), "Parallel road beside rail crossing does not trigger false stop (T-05)");

		// Immediate step-based crossing stop & anti-box-blocking clearance across 1..3-track crossings.
		Check(Should_Stop_For_Rail_Crossing_Step(10, 10, 1, 0, false, 11, 10, 13, 10), "Step heading into 3-track crossing span stops before first track");
		Check(!Should_Stop_For_Rail_Crossing_Step(10, 9, 1, 0, false, 11, 10, 13, 10), "Parallel street 1 cell north of 3-track crossing does not false-stop");
		Check(!Should_Stop_For_Rail_Crossing_Step(12, 10, 1, 0, true, 11, 10, 13, 10), "Crossing-Clearance Supremacy: car on tracks never halts");

		auto in_3track = [](int x, int y) { return y == 10 && x >= 11 && x <= 13; };
		Check(Has_Downstream_Exit_Clearance(10, 10, 1, 0, 3, in_3track, [](int x, int y) { return x == 99 && y == 99; }),
			"Clear exit cell past 3-track crossing permits entry");
		Check(!Has_Downstream_Exit_Clearance(10, 10, 1, 0, 3, in_3track, [](int x, int y) { return x == 14 && y == 10; }),
			"Blocked exit cell past 3-track crossing holds car outside tracks (anti-box-blocking)");
		Check(Has_Downstream_Exit_Clearance(12, 10, 1, 0, 3, in_3track, [](int x, int y) { return x == 14 && y == 10; }),
			"Vehicle already inside crossing box is never held inside it");
	}

	void Test_Stage2B_Graph_LHT_And_Budget(void)
	{
		using namespace RoadTrafficMath;

		// Multi-track crossings (T-01): 1, 2, 3 tracks pass; 4 tracks or missing road endpoint fail.
		for (int tracks = 1; tracks <= 4; ++tracks) {
			auto is_rail_ns = [tracks](int x, int y) { return x == 20 && y >= 10 && y < 10 + tracks; };
			auto is_road_ns = [tracks](int x, int y) { return x == 20 && (y == 9 || y == 10 + tracks); };
			bool ns = false;
			int span = 0;
			bool const ok = Is_Multi_Track_Crossing_Cell(20, 10, is_rail_ns, is_road_ns, &ns, &span);
			if (tracks <= 3) {
				Check(ok && ns && span == tracks, "1..3-track N-S crossing with road endpoints on both sides is detected");
			} else {
				Check(!ok, "4-track rail yard is rejected as a ground road crossing");
			}
		}
		{
			auto is_rail_ew = [](int x, int y) { return y == 30 && x >= 15 && x <= 17; };
			auto is_road_ew = [](int x, int y) { return y == 30 && (x == 14 || x == 18); };
			bool ns = true;
			int span = 0;
			Check(Is_Multi_Track_Crossing_Cell(16, 30, is_rail_ew, is_road_ew, &ns, &span) && !ns && span == 3,
				"Middle cell of 3-track E-W crossing resolves span=3, ns=false");
			auto is_road_one_side = [](int x, int y) { return y == 30 && x == 14; };
			Check(!Is_Multi_Track_Crossing_Cell(16, 30, is_rail_ew, is_road_one_side),
				"Crossing missing a drivable road endpoint on one side is rejected");
		}

		// 2-layer road/bridge elevation step guard (T-06).
		Check(Is_Elevation_Step_Valid(4, 4) && Is_Elevation_Step_Valid(4, 5) && Is_Elevation_Step_Valid(4, 3),
			"Elevation delta <= 1 is drivable");
		Check(!Is_Elevation_Step_Valid(0, 4) && !Is_Elevation_Step_Valid(4, 0) && !Is_Elevation_Step_Valid(2, 4),
			"Bridge cliff hop (abs(dh) >= 2) is rejected");

		// Ground road obstacle rejection (G-03).
		Check(Is_Ground_Road_Cell_Clear(false, false, false, false, false, 0), "Clean flat road cell is drivable");
		Check(Is_Ground_Road_Cell_Clear(false, false, false, false, false, 4), "Gentle ramp (<= RAMP_SOUTH=4) is drivable");
		Check(!Is_Ground_Road_Cell_Clear(true, false, false, false, false, 0), "Building cell rejected");
		Check(!Is_Ground_Road_Cell_Clear(false, true, false, false, false, 0), "Flag.Occupy.Building cell rejected");
		Check(!Is_Ground_Road_Cell_Clear(false, false, true, false, false, 0), "IsWall roadblock cell rejected");
		Check(!Is_Ground_Road_Cell_Clear(false, false, false, true, false, 0), "Solid terrain obstacle cell rejected");
		Check(!Is_Ground_Road_Cell_Clear(false, false, false, false, true, 0), "PASSABLE_NO/BLOCKED cell rejected");
		Check(!Is_Ground_Road_Cell_Clear(false, false, false, false, false, 5), "Steep crater (Ramp > RAMP_SOUTH) rejected");

		// Exact isometric Tokyo LHT vectors & lane weights (T-04).
		int lx = 0, ly = 0;
		LHT_Left_Vector(0, -1, lx, ly); Check(lx == -1 && ly == 0, "LHT left of North (-Y) is West (-X)");
		LHT_Left_Vector(1, 0, lx, ly);  Check(lx == 0 && ly == -1, "LHT left of East (+X) is North (-Y)");
		LHT_Left_Vector(0, 1, lx, ly);  Check(lx == 1 && ly == 0,  "LHT left of South (+Y) is East (+X)");
		LHT_Left_Vector(-1, 0, lx, ly); Check(lx == 0 && ly == 1,  "LHT left of West (-X) is South (+Y)");

		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2EW, 0u, 10, 10, 1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2EW, 0u, 10, 10, -1, 0) == 14,
			"NRD2 EW SubTile 0 prefers East (+X) and penalizes West");
		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2EW, 1u, 10, 10, -1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2EW, 1u, 10, 10, 1, 0) == 14,
			"NRD2 EW SubTile 1 prefers West (-X) and penalizes East");
		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2NS, 0u, 10, 10, 0, -1) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2NS, 0u, 10, 10, 0, 1) == 14,
			"NRD2 NS SubTile 0 prefers North (-Y) and penalizes South");
		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2NS, 1u, 10, 10, 0, 1) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2NS, 1u, 10, 10, 0, -1) == 14,
			"NRD2 NS SubTile 1 prefers South (+Y) and penalizes North");
		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2Junction, 0u, 10, 10, 1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2Junction, 0u, 10, 10, 0, 1) == 14
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2Junction, 1u, 11, 10, 0, 1) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2Junction, 3u, 11, 11, -1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd2Junction, 2u, 10, 11, 0, -1) == 0,
			"NRD2 2x2 junction enforces clockwise LHT circulation across all 4 quadrants");
		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Paved3x3, 1u, 11, 10, 1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Paved3x3, 5u, 12, 11, 0, 1) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Paved3x3, 7u, 11, 12, -1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Paved3x3, 3u, 10, 11, 0, -1) == 0,
			"PavedRoads 3x3 enforces clockwise outer ring circulation");
		Check(Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd1EW, 0u, 10, 10, 1, 0) == 0
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd1EW, 0u, 10, 10, -1, 0) == 3
			&& Tokyo_LHT_Step_Penalty(RoadTileKind::Nrd1EW, 0u, 10, 11, -1, 0) == 0,
			"NRD1 soft alternating one-way bias alternates by parity with +3 opposing penalty");

		// NRD1 NarrowSegment directional reservation & 15-tick backoff.
		NarrowSegmentReservation res;
		res.OwnerUnitID = 100;
		res.AxisCoord = 25;
		res.MinSpan = 10;
		res.MaxSpan = 16;
		res.IsNS = 0u;
		res.DirSign = 1;
		res.HoldTicks = NARROW_BACKOFF_TICKS;
		res.Active = 1u;
		Check(!Narrow_Segment_Should_Backoff(res, 200, false, false, false, 25, 13, 1),
			"Same-direction car in NRD1 alley follows without backoff");
		Check(Narrow_Segment_Should_Backoff(res, 200, false, false, false, 25, 13, -1),
			"Higher-UnitID opposing ambient car backs off in reserved NRD1 alley");
		Check(!Narrow_Segment_Should_Backoff(res, 50, false, false, false, 25, 13, -1),
			"Lower-UnitID opposing ambient car wins tie-break");
		Check(!Narrow_Segment_Should_Backoff(res, 200, true, false, false, 25, 13, -1),
			"Emergency responder overrides ambient NRD1 reservation");
		Check(Narrow_Segment_Should_Backoff(res, 50, false, true, false, 25, 13, -1),
			"Ambient vehicle always backs off for responder NRD1 reservation");

		// O(1) RoadIsland disconnect pre-reject + hard <= 2 weighted Dijkstra/tick budget (G-02).
		int budget_used = 0;
		Check(!Try_Acquire_Dijkstra_Budget(budget_used, 1u, 2u, true) && budget_used == 0,
			"Disconnected RoadIsland pair is rejected in O(1) without spending Dijkstra budget");
		Check(!Try_Acquire_Dijkstra_Budget(budget_used, 0u, 1u, true) && budget_used == 0,
			"Unassigned RoadIsland=0 endpoint is rejected in O(1)");
		Check(Try_Acquire_Dijkstra_Budget(budget_used, 3u, 3u, true) && budget_used == 1,
			"First connected Dijkstra search succeeds (1/2)");
		Check(Try_Acquire_Dijkstra_Budget(budget_used, 3u, 3u, true) && budget_used == 2,
			"Second connected Dijkstra search succeeds (2/2)");
		Check(!Try_Acquire_Dijkstra_Budget(budget_used, 3u, 3u, true) && budget_used == 2,
			"Third Dijkstra search in same tick is hard-capped by MAX_DIJKSTRA_PER_TICK=2");

		// Exponential spawn backoff when portals fail.
		Check(Compute_Spawn_Backoff_Ticks(0u) == 45u && Compute_Spawn_Backoff_Ticks(1u) == 90u
			&& Compute_Spawn_Backoff_Ticks(2u) == 180u && Compute_Spawn_Backoff_Ticks(3u) == 360u
			&& Compute_Spawn_Backoff_Ticks(4u) == 720u && Compute_Spawn_Backoff_Ticks(5u) == 900u
			&& Compute_Spawn_Backoff_Ticks(9u) == 900u,
			"Spawn backoff scales exponentially 45->90->180->360->720->900 ticks");
	}

	struct MemStream {
		std::vector<uint8_t> Buf;
		size_t Pos = 0;
		bool Loading = false;

		bool Is_Loading(void) const { return Loading; }

		template<typename T>
		void Serialize(T & v)
		{
			if (!Loading) {
				size_t const off = Buf.size();
				Buf.resize(off + sizeof(T));
				std::memcpy(Buf.data() + off, &v, sizeof(T));
			} else if (Pos + sizeof(T) <= Buf.size()) {
				std::memcpy(&v, Buf.data() + Pos, sizeof(T));
				Pos += sizeof(T);
			}
		}
	};

	void Test_Stage2B_Staging_Stealth_WaitState_And_Serialize(void)
	{
		using namespace RoadTrafficMath;

		// Rule S1 absolute stealth blindness.
		Check(Can_Civilian_Detect_Unit(true, false), "Uncloaked non-stealth unit is detectable");
		Check(!Can_Civilian_Detect_Unit(false, false), "Cloaked unit is invisible (Rule S1)");
		Check(!Can_Civilian_Detect_Unit(true, true), "Stealth-active unit is invisible (Rule S1)");
		Check(!Can_Civilian_Detect_Unit(false, true), "Cloaked stealth unit is invisible (Rule S1)");

		// Orthogonal WaitState & fast abandoned tow timeouts.
		Check(!Should_Advance_Responder_Abort_Timer(WAIT_RAIL_CROSSING),
			"450-tick responder abort timer pauses at active rail crossings (T-07)");
		Check(Should_Advance_Responder_Abort_Timer(WAIT_NONE)
			&& Should_Advance_Responder_Abort_Timer(WAIT_TRAFFIC_LIGHT)
			&& Should_Advance_Responder_Abort_Timer(WAIT_WALKER),
			"Responder abort timer continues normally outside rail crossings");
		Check(Compute_Abandoned_Timeout(false, false, false) == 120u,
			"Abandoned civilian vehicle tows in 120 ticks on open road");
		Check(Compute_Abandoned_Timeout(true, false, false) == 60u
			&& Compute_Abandoned_Timeout(false, true, false) == 60u
			&& Compute_Abandoned_Timeout(false, false, true) == 60u,
			"Abandoned vehicle tows in 60 ticks inside GF_BASE_CORE, near portals, or adjacent to military");

		// Threat-aware responder staging (VPHASE_STAGING) & role curb slot spacing.
		Check(!Should_Stage_Responder(200u, false, 0u), "Calm clear scene allows direct responder approach");
		Check(Should_Stage_Responder(HOT_COMBAT_HEAT, false, 0u), "CombatHeat >= 600 forces VPHASE_STAGING");
		Check(Should_Stage_Responder(0u, true, 0u), "Active base turret coverage forces VPHASE_STAGING");
		Check(Should_Stage_Responder(0u, false, 1u), "Non-clear Scene_Threat_State forces VPHASE_STAGING");

		int const other_x[1] = { 52 };
		int const other_y[1] = { 50 };
		Check(Curb_Slot_Fits_Role_And_Spacing(50, 52, 50, 50, ROLE_FIRE, other_x, other_y, 1),
			"Fire curb slot at inner ring (2c) with Chebyshev >= 2 separation succeeds");
		Check(!Curb_Slot_Fits_Role_And_Spacing(52, 51, 50, 50, ROLE_AMBULANCE, other_x, other_y, 1),
			"Curb slot within Chebyshev < 2 of another responder is rejected");
		Check(!Curb_Slot_Fits_Role_And_Spacing(52, 50, 50, 50, ROLE_POLICE, nullptr, nullptr, 0),
			"Police outer-ring slot rejects inner-ring (2c) cell");
		Check(Curb_Slot_Fits_Role_And_Spacing(55, 50, 50, 50, ROLE_POLICE, other_x, other_y, 1),
			"Police outer-ring slot (5c) with Chebyshev >= 2 separation succeeds");

		// SaveStamps::Urban_Director (0x00027A) VehicleSlot serialize round-trip + legacy backward compat.
		VehicleSlot orig;
		orig.UnitID = 777;
		orig.Role = ROLE_POLICE;
		orig.Phase = VPHASE_STAGING;
		orig.StuckTicks = 9;
		orig.YieldCooldown = 14;
		orig.PatientsOnboard = 2;
		orig.Flags = VFLAG_CREW_DEPLOYED | VFLAG_TURNAROUND_OK;
		orig.TransitCooldown = 33;
		orig.GoalCellX = 41;
		orig.GoalCellY = 52;
		orig.SceneCellX = 48;
		orig.SceneCellY = 55;
		orig.LastCellX = 40;
		orig.LastCellY = 52;
		orig.TargetBuildingID = 9001;
		orig.StateTicks = 123;
		orig.AgeTicks = 456;
		orig.LifeTicks = 1800;
		orig.SeedU = 0xDEADBEEFu;
		orig.WaitState = WAIT_RAIL_CROSSING;
		orig.WaitTicks = 27;
		orig.CachedStepDX = 1;
		orig.CachedStepDY = 0;
		orig.StopSignCooldown = 19;
		orig.CordonSectorActive = 1u;
		orig.CordonFenceID = 42u;
		orig.CordonCellX = 44;
		orig.CordonCellY = 53;

		MemStream ms_new;
		Serialize_Vehicle_Slot(ms_new, orig, true, true, true);
		ms_new.Loading = true;
		VehicleSlot loaded_new;
		Serialize_Vehicle_Slot(ms_new, loaded_new, true, true, true);
		Check(ms_new.Pos == ms_new.Buf.size()
			&& loaded_new.UnitID == orig.UnitID
			&& loaded_new.Role == orig.Role
			&& loaded_new.Phase == orig.Phase
			&& loaded_new.Flags == orig.Flags
			&& loaded_new.WaitState == WAIT_RAIL_CROSSING
			&& loaded_new.WaitTicks == 27u
			&& loaded_new.CachedStepDX == 1
			&& loaded_new.CachedStepDY == 0
			&& loaded_new.StopSignCooldown == 19u
			&& loaded_new.CordonSectorActive == 1u
			&& loaded_new.CordonFenceID == 42u
			&& loaded_new.CordonCellX == 44
			&& loaded_new.CordonCellY == 53,
			"SaveStamps::Urban_Director VehicleSlot round-trips all Stage 2B fields exactly");

		// Legacy save (<= SaveStamps::Turns_Posts_Pads, has_urban_director = false) loads cleanly with zeroed Stage 2B fields.
		MemStream ms_old;
		VehicleSlot legacy_src = orig;
		Serialize_Vehicle_Slot(ms_old, legacy_src, true, true, false);
		ms_old.Loading = true;
		VehicleSlot loaded_old;
		loaded_old.WaitState = WAIT_STOP_SIGN;
		loaded_old.WaitTicks = 88u;
		loaded_old.CordonFenceID = 99u;
		loaded_old.CordonSectorActive = 1u;
		Serialize_Vehicle_Slot(ms_old, loaded_old, true, true, false);
		Check(ms_old.Pos == ms_old.Buf.size()
			&& loaded_old.UnitID == orig.UnitID
			&& loaded_old.GoalCellX == orig.GoalCellX
			&& loaded_old.WaitState == WAIT_NONE
			&& loaded_old.WaitTicks == 0u
			&& loaded_old.CachedStepDX == 0
			&& loaded_old.CachedStepDY == 0
			&& loaded_old.StopSignCooldown == 0u
			&& loaded_old.CordonSectorActive == 0u
			&& loaded_old.CordonFenceID == 0u,
			"Legacy VehicleSlot load (< Urban_Director) preserves fields and resets new Stage 2B fields to zero");
	}

	void Test_Wave3B_Turnaround_SmallBridges_Intermodal_And_Lighting(void)
	{
		using namespace RoadTrafficMath;

		// 1. VFLAG_TURNAROUND_OK fix (|| -> &&): never allows open-road mid-avenue U-turns!
		Check(!Should_Allow_Leg_Turnaround(-1, 0u, true),
			"Unstalled vehicle on open drivable road is denied VFLAG_TURNAROUND_OK");
		Check(!Should_Allow_Leg_Turnaround(-1, 19u, true),
			"Vehicle with StuckTicks < 20 on open road is denied VFLAG_TURNAROUND_OK");
		Check(!Should_Allow_Leg_Turnaround(-1, 25u, false),
			"Stalled vehicle off drivable road is denied VFLAG_TURNAROUND_OK");
		Check(!Should_Allow_Leg_Turnaround(0, 25u, true) && !Should_Allow_Leg_Turnaround(1, 25u, true),
			"Non-reversing step (dot >= 0) never arms VFLAG_TURNAROUND_OK");
		Check(Should_Allow_Leg_Turnaround(-1, 20u, true) && Should_Allow_Leg_Turnaround(-1, 45u, true),
			"Dead-end stalled vehicle (dot < 0 && StuckTicks >= 20 && on road) allows turnaround");

		// 2. FURTHER_SMALL_BRIDGES 3x2 (piece 2 EW) & 2x3 (piece 3 NS) LHT subtile normalization.
		for (uint8_t st = 0u; st < 6u; ++st) {
			uint8_t lane = 99u;
			RoadTileKind const k_ew = Classify_Small_Bridge_LHT(2, st, lane);
			uint8_t const expected_ew_lane = (st < 3u) ? 0u : 1u;
			int const expected_dx = (expected_ew_lane == 0u) ? 1 : -1;
			Check(k_ew == RoadTileKind::Nrd2EW && lane == expected_ew_lane
				&& Tokyo_LHT_Step_Penalty(k_ew, lane, 20, 20, expected_dx, 0) == 0
				&& Tokyo_LHT_Step_Penalty(k_ew, lane, 20, 20, -expected_dx, 0) == 14,
				"FURTHER_SMALL_BRIDGES piece 2 (3x2 EW) maps subtiles 0..2 Eastbound, 3..5 Westbound");

			uint8_t lane_ns = 99u;
			RoadTileKind const k_ns = Classify_Small_Bridge_LHT(3, st, lane_ns);
			uint8_t const expected_ns_lane = (st & 1u);
			int const expected_dy = (expected_ns_lane == 0u) ? -1 : 1;
			Check(k_ns == RoadTileKind::Nrd2NS && lane_ns == expected_ns_lane
				&& Tokyo_LHT_Step_Penalty(k_ns, lane_ns, 20, 20, 0, expected_dy) == 0
				&& Tokyo_LHT_Step_Penalty(k_ns, lane_ns, 20, 20, 0, -expected_dy) == 14,
				"FURTHER_SMALL_BRIDGES piece 3 (2x3 NS) maps subtiles 0,2,4 Northbound, 1,3,5 Southbound");
		}
		{
			uint8_t sub = 99u;
			Check(Classify_Small_Bridge_LHT(0, 1u, sub) == RoadTileKind::Generic && sub == 1u,
				"Narrow small bridge piece 0 stays Generic");
		}

		// 3. Intermodal ARRIVAL_CONSUMER_ROAD rail -> taxi/shuttle station pickup gate & JR station hubs.
		Check((Classify_Station_Flag("JPSTN1", false) & PFLAG_TRANSIT_HUB) != 0u
			&& (Classify_Station_Flag("TKTERM1", false) & PFLAG_TRANSIT_HUB) != 0u,
			"JPSTN and TKTERM classify as PFLAG_TRANSIT_HUB");
		Check(Can_Dispatch_Transit_Pickup(0u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 10, true),
			"Rail arrival (kind=0) dispatches nearby cruising transit vehicle on same RoadIsland");
		Check(Can_Dispatch_Transit_Pickup(1u, 1u, 150u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 16, true),
			"Subway arrival (kind=1) in Caution ward within 16c dispatches transit pickup");
		Check(!Can_Dispatch_Transit_Pickup(2u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 8, true),
			"Bus/taxi arrival (kind=2) does not dispatch another taxi");
		Check(!Can_Dispatch_Transit_Pickup(0u, 2u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 8, true),
			"Emergency/Lockdown ward suppresses intermodal taxi pickup");
		Check(!Can_Dispatch_Transit_Pickup(0u, 0u, 220u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 8, true),
			"Hot sector (CombatHeat >= 220) suppresses intermodal taxi pickup");
		Check(!Can_Dispatch_Transit_Pickup(0u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_NONE, 0u, 8, true),
			"Non-transit private sedan is not dispatched for station pickup");
		Check(!Can_Dispatch_Transit_Pickup(0u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE | VFLAG_TRANSIT_PICKUP, 0u, 8, true),
			"Taxi already assigned to a station pickup is not hijacked");
		Check(!Can_Dispatch_Transit_Pickup(0u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 15u, 8, true),
			"Taxi on TransitCooldown is skipped for station pickup");
		Check(!Can_Dispatch_Transit_Pickup(0u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 17, true),
			"Taxi beyond 16-cell cap is skipped for station pickup");
		Check(!Can_Dispatch_Transit_Pickup(0u, 0u, 0u, ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, VFLAG_TRANSIT_CAPABLE, 0u, 8, false),
			"Taxi on disconnected RoadIsland is skipped for station pickup");

		// 4. Pinned contract helper for RoadTraffic::Is_Moving_Ambient.
		Check(Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, true, true, false),
			"Cruising moving neutral ambient car reports Is_Moving_Ambient=true");
		Check(Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_RETURNING, WAIT_NONE, true, false, true),
			"Ambient car traversing road tube reports Is_Moving_Ambient=true");
		Check(Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_YIELDING, WAIT_NONE, true, true, false)
			&& Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_FLEEING, WAIT_NONE, true, true, false),
			"Yielding/fleeing moving neutral ambient cars report Is_Moving_Ambient=true");
		Check(!Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, true, false, false),
			"Stopped ambient car reports Is_Moving_Ambient=false");
		Check(!Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_TRAFFIC_LIGHT, true, true, false),
			"Ambient car in WAIT_TRAFFIC_LIGHT reports Is_Moving_Ambient=false");
		Check(!Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_TRANSIT_STOP, WAIT_NONE, true, true, false)
			&& !Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_ABANDONED, WAIT_NONE, true, true, false),
			"Transit-stop and abandoned cars report Is_Moving_Ambient=false");
		Check(!Is_Slot_Moving_Ambient(ROLE_POLICE, VPHASE_RESPONDING, WAIT_NONE, true, true, false),
			"Emergency responder reports Is_Moving_Ambient=false");
		Check(!Is_Slot_Moving_Ambient(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, false, true, false),
			"Player/AI/commandeered vehicle reports Is_Moving_Ambient=false");

		// 5. Platoon brake-light cascade.
		Check(!Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, true, false, false),
			"Free-flowing cruising car keeps brake lights off");
		Check(Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_TRAFFIC_LIGHT, false, false, false),
			"Lead car stopped at traffic light lights brake lamps");
		Check(Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, true, true, false),
			"Platoon follower queued behind waiting lead illuminates brake lights");
		Check(Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_CRUISING, WAIT_NONE, true, false, true),
			"Follower approaching a stopping leader activates platoon brake cascade");
		Check(Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_RETURNING, WAIT_NONE, false, false, false),
			"Stopped returning car illuminates brake lights");
		Check(Should_Show_Brake_Lights(ROLE_FIRE, VPHASE_STAGING, WAIT_NONE, false, false, false)
			&& Should_Show_Brake_Lights(ROLE_AMBULANCE, VPHASE_ON_SCENE, WAIT_NONE, false, false, false),
			"Staged and on-scene responders illuminate rear brake lights");
		Check(!Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_ABANDONED, WAIT_NONE, false, false, false)
			&& !Should_Show_Brake_Lights(ROLE_AMBIENT, VPHASE_TRANSIT_STOP, WAIT_NONE, false, false, false),
			"Abandoned and transit-stop cars use amber hazards rather than brake lamps");

		// 6. LHT junction turn-signal blinkers (Dir8: 0=N, 2=E, 4=S, 6=W; -1=Left, +1=Right).
		Check(Evaluate_Turn_Signal_Dir(0, -1, 0, 10, 10, 5, 10, true) == -1
			&& Evaluate_Turn_Signal_Dir(0, 1, 0, 10, 10, 15, 10, true) == 1,
			"Northbound car turning West blinks Left (-1), turning East blinks Right (+1)");
		Check(Evaluate_Turn_Signal_Dir(2, 0, -1, 10, 10, 10, 5, true) == -1
			&& Evaluate_Turn_Signal_Dir(2, 0, 1, 10, 10, 10, 15, true) == 1,
			"Eastbound car turning North blinks Left (-1), turning South blinks Right (+1)");
		Check(Evaluate_Turn_Signal_Dir(4, 1, 0, 10, 10, 15, 10, true) == -1
			&& Evaluate_Turn_Signal_Dir(4, -1, 0, 10, 10, 5, 10, true) == 1,
			"Southbound car turning East blinks Left (-1), turning West blinks Right (+1)");
		Check(Evaluate_Turn_Signal_Dir(6, 0, 1, 10, 10, 10, 15, true) == -1
			&& Evaluate_Turn_Signal_Dir(6, 0, -1, 10, 10, 10, 5, true) == 1,
			"Westbound car turning South blinks Left (-1), turning North blinks Right (+1)");
		Check(Evaluate_Turn_Signal_Dir(2, 1, 0, 10, 10, 12, 16, true) == 1
			&& Evaluate_Turn_Signal_Dir(2, 1, 0, 10, 10, 12, 4, true) == -1,
			"Pre-turn anticipation blinks toward lateral GoalCell while approaching junction");
		Check(Evaluate_Turn_Signal_Dir(2, 1, 0, 10, 10, 20, 11, true) == 0,
			"Minor 1-cell lane offset along straight avenue does not false-blink");
		Check(Evaluate_Turn_Signal_Dir(0, -1, 0, 10, 10, 5, 10, false) == 0,
			"No turn signal outside junction proximity");
	}

} // namespace

int main(void)
{
	Test_Save_Stamp();
	Test_Ambient_Caps_And_Ion_Evacuation();
	Test_Incident_Mapping_Standoff_Portals_And_Yield();
	Test_WaveB_Stations_Alert_And_Cordons();
	Test_WaveC_Transit_And_Bailout();
	Test_WaveE_Riot_Escalation();
	Test_Death_Kept_For_Police();
	Test_Stage2B_Graph_LHT_And_Budget();
	Test_Stage2B_Staging_Stealth_WaitState_And_Serialize();
	Test_Wave3B_Turnaround_SmallBridges_Intermodal_And_Lighting();

	if (g_failures > 0) {
		std::fprintf(stderr, "RoadTrafficTest FAILED with %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("RoadTrafficTest PASSED\n");
	return 0;
}
