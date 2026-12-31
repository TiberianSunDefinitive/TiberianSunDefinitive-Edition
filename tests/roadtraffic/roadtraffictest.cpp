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
		Check(SaveStamps::Newest >= SaveStamps::Urban_Civilians_WaveE, "SaveStamps::Newest is at least Urban_Civilians_WaveE");
		Check(SaveStamps::Is_Known(SaveStamps::Road_Traffic) && SaveStamps::Is_Known(SaveStamps::Road_Traffic_Civic)
			&& SaveStamps::Is_Known(SaveStamps::Urban_Civilians_WaveC) && SaveStamps::Is_Known(SaveStamps::Urban_Civilians_WaveE),
			"RoadTraffic stamps are known");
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

		Check(RIOT_CASUALTY_THRESHOLD == 1, "Single civilian murder/assault crosses Riot Police mobilization threshold");
		Check(!Should_Deploy_Riot_Police(0, false, 0, 0u), "Peaceful house does not trigger Riot Police");
		Check(!Should_Deploy_Riot_Police(RIOT_CASUALTY_THRESHOLD - 1, false, 0, 0u), "Below casualty threshold does not deploy Riot Police");
		Check(Should_Deploy_Riot_Police(RIOT_CASUALTY_THRESHOLD, false, 0, 0u), "Crossing civilian casualty threshold mobilizes Riot Police");
		Check(!Should_Deploy_Riot_Police(10, true, 0, 0u), "Ion danger blocks Riot Police deployment");
		Check(!Should_Deploy_Riot_Police(10, false, MAX_RIOT_SLOTS, 0u), "Strict Riot Police cap blocks excess spawns");
		Check(!Should_Deploy_Riot_Police(10, false, 0, 120u), "Active Riot Police cooldown gates repeat deployment");

		Check(!Should_Riot_Retreat(120, 140, 100u, 900u, 30u, false), "Healthy active Riot Police officer holds post");
		Check(Should_Riot_Retreat(50, 140, 100u, 900u, 0u, false), "Heavily wounded Riot Police (<40% HP) withdraws");
		Check(Should_Riot_Retreat(140, 140, 900u, 900u, 0u, false), "Expired Riot Police officer withdraws cleanly");
		Check(Should_Riot_Retreat(140, 140, 100u, 900u, RIOT_IDLE_RETREAT_TICKS, false), "Idle Riot Police officer withdraws when threat leaves");
		Check(Should_Riot_Retreat(140, 140, 100u, 900u, 0u, true), "Ion danger immediately recalls Riot Police");

		Check(Should_Stop_For_Rail_Crossing(10, 10, 16, 10, false, 12, 10), "Approaching vehicle halts ahead of active rail grade crossing");
		Check(!Should_Stop_For_Rail_Crossing(10, 10, 4, 10, false, 12, 10), "Vehicle moving away from rail crossing does not halt");
		Check(!Should_Stop_For_Rail_Crossing(12, 10, 16, 10, true, 12, 10), "Vehicle already on rail cell keeps driving off the tracks");
		Check(!Should_Stop_For_Rail_Crossing(10, 10, 20, 10, false, 16, 10), "Distant rail crossing beyond 3 cells does not prematurely stop traffic");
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

	if (g_failures > 0) {
		std::fprintf(stderr, "RoadTrafficTest FAILED with %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("RoadTrafficTest PASSED\n");
	return 0;
}
