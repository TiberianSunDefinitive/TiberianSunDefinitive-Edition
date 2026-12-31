/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "crowdmath.h"

#include <cmath>
#include <cstdio>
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

	void Test_Modes_And_Caps(void)
	{
		Check(CrowdMath::Mode_From_Name("Auto") == CrowdMath::MODE_AUTO, "Auto mode parses");
		Check(CrowdMath::Mode_From_Name("None") == CrowdMath::MODE_NONE, "None mode parses");
		Check(CrowdMath::Mode_From_Name("Off") == CrowdMath::MODE_NONE, "Off maps to None");
		Check(CrowdMath::Mode_From_Name("Sparse") == CrowdMath::MODE_SPARSE, "Sparse mode parses");
		Check(CrowdMath::Mode_From_Name("Rich") == CrowdMath::MODE_RICH, "Rich mode parses");

		Check(CrowdMath::Density_From_Name("Off") == CrowdMath::DENSITY_OFF, "Density Off parses");
		Check(CrowdMath::Density_From_Name("Low") == CrowdMath::DENSITY_LOW, "Density Low parses");
		Check(CrowdMath::Density_From_Name("Standard") == CrowdMath::DENSITY_STANDARD, "Density Standard parses");
		Check(CrowdMath::Density_From_Name("Dense") == CrowdMath::DENSITY_DENSE, "Density Dense parses");

		Check(CrowdMath::Target_Cap(CrowdMath::DENSITY_OFF, CrowdMath::MODE_AUTO) == 0, "Off cap is zero");
		Check(CrowdMath::Target_Cap(CrowdMath::DENSITY_STANDARD, CrowdMath::MODE_NONE) == 0, "Mode None overrides cap to zero");
		int const cap_low = CrowdMath::Target_Cap(CrowdMath::DENSITY_LOW, CrowdMath::MODE_AUTO);
		int const cap_std = CrowdMath::Target_Cap(CrowdMath::DENSITY_STANDARD, CrowdMath::MODE_AUTO);
		int const cap_dense = CrowdMath::Target_Cap(CrowdMath::DENSITY_DENSE, CrowdMath::MODE_AUTO);
		Check(cap_low > 0 && cap_low < cap_std && cap_std < cap_dense, "Density caps rise strictly");
		Check(cap_dense <= CrowdMath::MAX_PEDESTRIANS, "Dense cap fits MAX_PEDESTRIANS");
		Check(CrowdMath::Target_Cap(CrowdMath::DENSITY_STANDARD, CrowdMath::MODE_SPARSE) < cap_std, "Sparse mode reduces cap");
		Check(CrowdMath::Target_Cap(CrowdMath::DENSITY_STANDARD, CrowdMath::MODE_RICH) > cap_std, "Rich mode boosts cap");
	}

	void Test_Activity_Weather_And_Umbrellas(void)
	{
		CrowdMath::EnvironmentState env;
		env.IsUrbanTheater = true;
		env.Hour = 12.0f;
		env.Moon = 0.0f;
		float const noon = CrowdMath::Activity_Multiplier(env, 0.5f);

		env.Hour = 8.2f;
		float const morning_rush = CrowdMath::Activity_Multiplier(env, 0.5f);
		Check(morning_rush > noon, "Morning commuter rush boosts activity above midday");

		env.Hour = 23.0f;
		env.Moon = 0.95f;
		float const quiet_night = CrowdMath::Activity_Multiplier(env, 0.0f);
		float const neon_night = CrowdMath::Activity_Multiplier(env, 1.0f);
		Check(neon_night > quiet_night * 1.8f, "Commercial/neon wards stay much livelier at night than residential blocks");

		env.Hour = 14.0f;
		env.Moon = 0.0f;
		env.Rain = 0.0f;
		Check(!CrowdMath::Should_Carry_Umbrella(env, 0.1f), "Dry weather carries no umbrellas");

		env.Rain = 0.35f;
		Check(CrowdMath::Should_Carry_Umbrella(env, 0.2f), "Autumn rain opens umbrellas");

		env.Rain = 0.88f;
		env.WindStorm = 0.82f;
		float const typhoon = CrowdMath::Activity_Multiplier(env, 0.5f);
		Check(typhoon < noon * 0.45f, "Heavy typhoon squall sends most crowds indoors");

		env.IonWarning = true;
		Check(CrowdMath::Is_Ion_Danger(env), "Pre-ion warning registers as ion danger");
		Check(CrowdMath::Activity_Multiplier(env, 1.0f) == 0.0f, "Approaching ion storm suppresses open-street spawns");
		Check(!CrowdMath::Should_Carry_Umbrella(env, 0.1f), "Approaching ion storm drops umbrellas even in rain");

		env.IonWarning = false;
		env.IonLevel = 0.08f;
		Check(CrowdMath::Is_Ion_Danger(env), "Early ion buildup registers as ion danger");
		Check(CrowdMath::Activity_Multiplier(env, 1.0f) == 0.0f, "Ion buildup suppresses spawns");

		env.IonLevel = 1.0f;
		env.IonActive = true;
		Check(CrowdMath::Activity_Multiplier(env, 1.0f) == 0.0f, "Active ion storm suppresses open-street spawns");
		Check(!CrowdMath::Should_Carry_Umbrella(env, 0.1f), "Active ion storm suppresses umbrellas");

		env.IonActive = false;
		env.IonLevel = 0.0f;
		env.Rain = 0.0f;
		env.WindStorm = 0.0f;
		Check(!CrowdMath::Is_Ion_Danger(env) && CrowdMath::Activity_Multiplier(env, 1.0f) > 0.5f, "Streets recover once ion storm clears");
	}

	void Test_Hub_Classification_And_Ward_Heat(void)
	{
		bool comm = false;
		bool subway = false;
		uint16_t const subw = CrowdMath::Building_Hub_Score("TKSUBW01", false, false, comm, subway);
		Check(subw == 10u && comm && subway, "Tokyo subway entrance gets top hub score and subway flag");

		uint16_t const stn = CrowdMath::Building_Hub_Score("TKSTN1_S", true, false, comm, subway);
		Check(stn >= 9u && comm && !subway, "Tokyo monorail station gets high hub score");

		uint16_t const city = CrowdMath::Building_Hub_Score("CITY01", true, false, comm, subway);
		Check(city >= 5u && comm, "Stock CITY building is recognized as urban hub");

		CrowdMath::WardBlock blk;
		blk.Walkable = 12;
		blk.Sidewalk = 8;
		blk.HubScore = 10;
		blk.CommercialScore = 10;
		blk.ShelterCount = 2;
		CrowdMath::EnvironmentState env;
		env.IsUrbanTheater = true;
		Check(CrowdMath::Block_Is_Urban_Viable(blk), "Urban block with sidewalks and hubs is viable");
		float const calm_w = CrowdMath::Block_Spawn_Weight(blk, env);
		Check(calm_w > 0.5f, "Calm urban block has positive spawn weight");

		std::vector<CrowdMath::WardBlock> grid(4);
		grid[0] = blk;
		CrowdMath::Apply_Disturbance(grid.data(), 2, 2, 0, 0, CrowdMath::BLOCK_CELLS, 4.0f, 4.0f, 8.0f, 0.85f);
		Check(grid[0].Heat >= 0.70f, "Disturbance heats target urban block");
		Check(grid[0].AllClearTimer == 0.0f, "Strong disturbance resets AllClearTimer");
		Check(CrowdMath::Block_Spawn_Weight(grid[0], env) == 0.0f, "Hot combat block suppresses spawns");

		for (int i = 0; i < 60; ++i) {
			CrowdMath::Decay_Heat(grid.data(), 4, 2.0f);
		}
		Check(grid[0].Heat == 0.0f, "Block heat decays cleanly back to zero");
		Check(grid[0].AllClearTimer >= 45.0f, "AllClearTimer advances once combat clears");
		Check(CrowdMath::Block_Spawn_Weight(grid[0], env) > 0.5f, "Cleared block resumes spawning");
	}

	void Test_Shelter_Scoring_And_Crosswalks(void)
	{
		// Pedestrian at (10, 10), threat at (6, 10) -> east shelter (14, 10) must beat west shelter (7, 10).
		float const safe_score = CrowdMath::Score_Shelter(10.0f, 10.0f, 6.0f, 10.0f, 14.0f, 10.0f, 2.0f, false);
		float const risky_score = CrowdMath::Score_Shelter(10.0f, 10.0f, 6.0f, 10.0f, 7.0f, 10.0f, 2.0f, false);
		Check(safe_score > risky_score, "Shelter away from threat outscores shelter toward threat");

		float const subway_score = CrowdMath::Score_Shelter(10.0f, 10.0f, 6.0f, 10.0f, 14.0f, 10.0f, 2.0f, true);
		Check(subway_score > safe_score, "Subway entrance gets shelter priority bonus");
	}

	void Test_Blast_And_Crusher_Interactivity(void)
	{
		Check(CrowdMath::Death_Kind_From_Warhead(4, 25, false, false, false) == CrowdMath::DEATH_BURN, "InfDeath 4 selects burn");
		Check(CrowdMath::Death_Kind_From_Warhead(5, 30, false, false, false) == CrowdMath::DEATH_ZAP, "InfDeath 5 selects zap");
		Check(CrowdMath::Death_Kind_From_Warhead(6, 20, false, false, false) == CrowdMath::DEATH_MELT, "InfDeath 6 selects melt");
		Check(CrowdMath::Death_Kind_From_Warhead(2, 80, false, false, false) == CrowdMath::DEATH_FLING, "Explosive warhead selects fling");
		Check(CrowdMath::Death_Kind_From_Warhead(0, 15, false, false, false) == CrowdMath::DEATH_COLLAPSE, "Small arms selects collapse");

		float const lr = CrowdMath::Blast_Lethal_Radius(75, 4, 1.5f, 1.0f);
		Check(lr >= 1.2f && lr <= 2.5f, "Artillery lethal radius stays reasonable");

		CrowdMath::BlastOutcome const direct = CrowdMath::Evaluate_Blast(10.3f, 10.2f, 10.0f, 10.0f, lr, 8.0f, 0.5f);
		Check(direct.Kind == CrowdMath::BLAST_KILL && direct.Impulse > 0.5f, "Pedestrian inside blast core is killed with knockback");

		CrowdMath::BlastOutcome const outer = CrowdMath::Evaluate_Blast(14.5f, 10.0f, 10.0f, 10.0f, lr, 8.0f, 0.5f);
		Check(outer.Kind == CrowdMath::BLAST_PANIC && outer.DirX > 0.9f, "Pedestrian in outer blast ring panics away");

		CrowdMath::BlastOutcome const far_away = CrowdMath::Evaluate_Blast(25.0f, 10.0f, 10.0f, 10.0f, lr, 8.0f, 0.5f);
		Check(far_away.Kind == CrowdMath::BLAST_NONE, "Distant pedestrian unaffected by blast");

		// Tank moving east (+1, 0) at (10, 10): pedestrian directly ahead at (11.2, 10.3) dodges south (+Y).
		CrowdMath::CrusherOutcome const dodge = CrowdMath::Evaluate_Crusher(11.2f, 10.3f, 10.0f, 10.0f, 1.0f, 0.0f, 0.54f, 1.95f);
		Check(dodge.Kind == CrowdMath::CRUSHER_DODGE && dodge.DodgeY > 0.6f, "Approaching crusher triggers perpendicular curb dodge");

		// Pedestrian right under treads gets squished.
		CrowdMath::CrusherOutcome const squish = CrowdMath::Evaluate_Crusher(10.2f, 10.1f, 10.0f, 10.0f, 1.0f, 0.0f, 0.54f, 1.95f);
		Check(squish.Kind == CrowdMath::CRUSHER_SQUISH, "Pedestrian inside crush radius gets squished");

		// Pedestrian behind retreating tank does not dodge.
		CrowdMath::CrusherOutcome const behind = CrowdMath::Evaluate_Crusher(8.8f, 10.0f, 10.0f, 10.0f, 1.0f, 0.0f, 0.54f, 1.95f);
		Check(behind.Kind == CrowdMath::CRUSHER_NONE, "Pedestrian behind moving tank does not spuriously dodge");
	}

	void Test_Outfit_Palette_Bounds(void)
	{
		for (uint32_t i = 0; i < 64; ++i) {
			float cr = 0.0f, cg = 0.0f, cb = 0.0f, ur = 0.0f, ug = 0.0f, ub = 0.0f;
			CrowdMath::Outfit_Colors(i * 97u + 13u, (i & 1u) != 0u, cr, cg, cb, ur, ug, ub);
			Check(cr >= 0.05f && cr <= 0.95f && cg >= 0.05f && cg <= 0.95f && cb >= 0.05f && cb <= 0.95f, "Coat colour stays in bounds");
			Check(ur >= 0.05f && ur <= 0.95f && ug >= 0.05f && ug <= 0.95f && ub >= 0.05f && ub <= 0.95f, "Umbrella colour stays in bounds");
		}
		Check(CrowdMath::Accessory_Style_Param(false, true) < 0.5f, "4x HD civilian sprites select 3D ray-cast umbrella (0.0)");
		Check(CrowdMath::Accessory_Style_Param(false, false) >= 0.5f && CrowdMath::Accessory_Style_Param(false, false) < 2.5f,
			"Original 8-bit 1x civilian sprites select pixel-art umbrella (1.0)");
		Check(CrowdMath::Accessory_Style_Param(true, true) >= 2.5f && CrowdMath::Accessory_Style_Param(true, false) >= 2.5f,
			"Burning overlay selects flame style (3.0) regardless of HD setting");
	}

	void Test_Tokyo_Personas_And_District_Zones(void)
	{
		using namespace CrowdMath;

		Check(Classify_Building_Zone("TKPOSTS") == UZONE_POSTAL, "Japan Post branch maps to UZONE_POSTAL");
		Check(Classify_Building_Zone("TKWRHSS") == UZONE_POSTAL, "Parcel warehouse maps to UZONE_POSTAL");
		Check(Classify_Building_Zone("TKKOBNS") == UZONE_POLICE, "Koban police box maps to UZONE_POLICE");
		Check(Classify_Building_Zone("TKFIRES") == UZONE_FIRE, "Tokyo fire station maps to UZONE_FIRE");
		Check(Classify_Building_Zone("TKAARFS") == UZONE_FIRE, "Airport ARFF station maps to UZONE_FIRE");
		Check(Classify_Building_Zone("TKHOSPS") == UZONE_MEDICAL, "Tokyo Metro Hospital maps to UZONE_MEDICAL");
		Check(Classify_Building_Zone("TKHOS1S") == UZONE_GENERAL, "Tokyo Townhouse TKHOS1S is NOT misclassified as medical");
		Check(Classify_Building_Zone("TKCLINS") == UZONE_MEDICAL, "Neighborhood medical clinic maps to UZONE_MEDICAL");
		Check(Classify_Building_Zone("TKGRIDS") == UZONE_UTILITY, "Power grid substation maps to UZONE_UTILITY");
		Check(Classify_Building_Zone("TKPCNTS") == UZONE_INDUSTRIAL, "Port container station maps to UZONE_INDUSTRIAL");
		Check(Classify_Building_Zone("TKSTN1S") == UZONE_TRANSIT, "Monorail station maps to UZONE_TRANSIT");
		Check(Classify_Building_Zone("TKSCHLS") == UZONE_CAMPUS, "Japanese school maps to UZONE_CAMPUS");
		Check(Classify_Building_Zone("TKKNB1S") == UZONE_RETAIL, "24h konbini maps to UZONE_RETAIL");
		Check(Classify_Building_Zone("TKIZK1S") == UZONE_NIGHTLIFE, "Izakaya maps to UZONE_NIGHTLIFE");
		Check(Classify_Building_Zone("TKCRP1S") == UZONE_CORPORATE, "Shinjuku corporate tower maps to UZONE_CORPORATE");

		// Verify all 13 personas appear across urban zones and district affinity holds.
		uint32_t seen_mask = 0u;
		int post_hits = 0, cstr_hits = 0, mant_hits = 0, stud_day = 0, stud_night = 0;
		for (uint32_t i = 0u; i < 200u; ++i) {
			uint32_t const s = i * 2654435761u + 17u;
			for (uint8_t z = 0u; z < UZONE_COUNT; ++z) {
				TokyoPersona const p = Pick_Tokyo_Persona(static_cast<UrbanZone>(z), 0, s ^ z);
				seen_mask |= (1u << static_cast<uint32_t>(p));
			}
			if (Pick_Tokyo_Persona(UZONE_POSTAL, 0, s) == TPERS_POSTAL) ++post_hits;
			if (Pick_Tokyo_Persona(UZONE_INDUSTRIAL, 0, s) == TPERS_CONSTRUCTION) ++cstr_hits;
			if (Pick_Tokyo_Persona(UZONE_UTILITY, 0, s) == TPERS_MAINTENANCE) ++mant_hits;
			if (Pick_Tokyo_Persona(UZONE_CAMPUS, 0, s) == TPERS_STUDENT) ++stud_day;
			if (Pick_Tokyo_Persona(UZONE_CAMPUS, 900, s) == TPERS_STUDENT) ++stud_night;
		}
		Check(seen_mask == ((1u << TPERS_COUNT) - 1u), "All 13 Tokyo personas are reachable across urban districts");
		Check(post_hits >= 55, "Postal zone strongly favors Postal Worker persona");
		Check(cstr_hits >= 55, "Industrial/port zone strongly favors Construction Worker persona");
		Check(mant_hits >= 60, "Utility zone strongly favors Maintenance Crew persona");
		Check(stud_day >= 65 && stud_night < stud_day / 2, "Campus zone favors Students by day and trims them late at night");

		// Vehicle-matched driver bailout personas
		Check(Driver_Persona_For_Vehicle("TKDELV", 1u) == TPERS_POSTAL, "Courier vehicle bails out Postal Worker");
		Check(Driver_Persona_For_Vehicle("TKKTR", 1u) == TPERS_CONSTRUCTION, "Keitora pickup bails out Construction Worker");
		Check(Driver_Persona_For_Vehicle("TKMAIV", 1u) == TPERS_MAINTENANCE, "Spider-rig bails out Maintenance Crew");
		Check(Driver_Persona_For_Vehicle("TKTAXI", 1u) == TPERS_STATION_STAFF, "Taxi bails out Transit Driver/Attendant");

		// Umbrella & muted coat color invariants
		Check(Persona_Uses_Umbrella(TPERS_SALARYMAN) && Persona_Uses_Umbrella(TPERS_OFFICE_LADY) && Persona_Uses_Umbrella(TPERS_POSTAL),
			"Commuters and postal carriers use rain umbrellas");
		Check(!Persona_Uses_Umbrella(TPERS_FIREFIGHTER) && !Persona_Uses_Umbrella(TPERS_POLICE)
			&& !Persona_Uses_Umbrella(TPERS_PARAMEDIC) && !Persona_Uses_Umbrella(TPERS_CONSTRUCTION)
			&& !Persona_Uses_Umbrella(TPERS_MAINTENANCE),
			"Helmeted responders and site crews do not carry umbrellas on duty");

		for (uint32_t i = 0u; i < 64u; ++i) {
			uint8_t const slot = Tokyo_Muted_Color_Slot(i * 131u + 7u);
			Check(slot < 11u && slot != 3u && slot != 7u, "Tokyo muted coat slot avoids neon LightPurple/LightLime");
		}
	}

	void Test_Civilian_Gait(void)
	{
		using namespace CrowdMath;
		Check(Pedestrian_Gait(STATE_CALM, true) == Gait::Walk, "Calm civilians walk");
		Check(Pedestrian_Gait(STATE_STARTLED, true) == Gait::Ready, "Startled civilians stay upright");
		Check(Pedestrian_Gait(STATE_FLEE, true) == Gait::Run, "Fleeing civilians run");
		Check(Pedestrian_Gait(STATE_CROSSWALK_WAIT, true) == Gait::Ready, "Waiting civilians stand");
		Check(Pedestrian_Gait(STATE_STARTLED, false) == Gait::Prone, "Military startled pose is unchanged");
		Check(Pedestrian_Gait(STATE_FLEE, false) == Gait::Walk, "Military movement never selects civilian run");

		float const walk = Pedestrian_Speed(0.67f, false, false, false);
		float const brisk = Pedestrian_Speed(0.67f, false, false, true);
		float const run = Pedestrian_Speed(0.67f, true, false, false);
		float const rate = Stride_Radians_Per_Second(walk, false);
		Check(walk < brisk && brisk < run && run < Pedestrian_Speed(0.67f, true, true, false), "Speed tiers increase");
		Check(rate > 0.9f * TWO_PI && rate < 1.1f * TWO_PI, "Typical walk is about one cycle per second");
		Check(rate < Stride_Radians_Per_Second(brisk, false)
			&& Stride_Radians_Per_Second(brisk, false) < Stride_Radians_Per_Second(run, true), "Cadence follows pace");
	}

} // namespace

int main(void)
{
	Test_Civilian_Gait();
	Test_Modes_And_Caps();
	Test_Activity_Weather_And_Umbrellas();
	Test_Hub_Classification_And_Ward_Heat();
	Test_Shelter_Scoring_And_Crosswalks();
	Test_Blast_And_Crusher_Interactivity();
	Test_Outfit_Palette_Bounds();
	Test_Tokyo_Personas_And_District_Zones();

	if (g_failures > 0) {
		std::fprintf(stderr, "GpuCrowdsTest: %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("GpuCrowdsTest: all checks passed\n");
	return 0;
}
