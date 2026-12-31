#include "airclear.h"
#include "birdmath.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

	int _Failed = 0;

	void Check(bool cond, char const * msg)
	{
		if (!cond) {
			std::printf("FAIL: %s\n", msg);
			++_Failed;
		}
	}

	void Test_Mode_Parsing(void)
	{
		Check(BirdMath::Mode_From_Name("Auto") == BirdMath::MODE_AUTO, "auto");
		Check(BirdMath::Mode_From_Name("NONE") == BirdMath::MODE_NONE, "NONE");
		Check(BirdMath::Mode_From_Name("off") == BirdMath::MODE_NONE, "off");
		Check(BirdMath::Mode_From_Name("Sparse") == BirdMath::MODE_SPARSE, "Sparse");
		Check(BirdMath::Mode_From_Name("low") == BirdMath::MODE_SPARSE, "low");
		Check(BirdMath::Mode_From_Name("rich") == BirdMath::MODE_RICH, "rich");
		Check(BirdMath::Mode_From_Name("Full") == BirdMath::MODE_RICH, "Full");
		Check(BirdMath::Mode_From_Name("unknown") == BirdMath::MODE_AUTO, "unknown defaults to auto");
		Check(BirdMath::Mode_From_Name(nullptr) == BirdMath::MODE_AUTO, "null defaults to auto");
	}

	void Test_Ecology_Multiplier(void)
	{
		BirdMath::EnvironmentState env;
		for (int biome = 0; biome < Atmosphere::ENV_COUNT; ++biome) {
			if (biome != Atmosphere::ENV_PACIFICNW) {
				env.Env = biome;
				env.ModeOverride = BirdMath::MODE_RICH;
				Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "non-PNW skies stay empty even in rich mode");
			}
		}
		env.Env = Atmosphere::ENV_PACIFICNW;
		env.ModeOverride = BirdMath::MODE_AUTO;
		for (int i = 0; i < BirdMath::SPECIES_COUNT; ++i) {
			auto const species = static_cast<BirdMath::Species>(i);
			float const slow = BirdMath::Cruise_Speed(species, 0.0f);
			float const fast = BirdMath::Cruise_Speed(species, 1.0f);
			Check(slow >= 0.9f && slow < fast && fast <= 1.9f, "PNW birds glide at calm speeds");
		}
		env.Hour = 12.0f;
		float const clear_day = BirdMath::Ecology_Multiplier(env);
		Check(std::fabs(clear_day - 1.0f) < 1.0e-3f, "PNW clear noon is 1.0");

		env.Hour = 7.0f;
		float const dawn = BirdMath::Ecology_Multiplier(env);
		Check(dawn > clear_day && dawn <= 1.4f, "dawn boosts activity");

		env.Hour = 12.0f;
		env.Rain = 0.25f;
		float const drizzle = BirdMath::Ecology_Multiplier(env);
		Check(drizzle > 0.7f && drizzle < clear_day, "light PNW drizzle retains sparse birds");

		env.Rain = 0.80f;
		Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "heavy rain clears sky");
		env.Rain = 0.0f;

		env.Snow = 0.60f;
		Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "heavy snow clears sky");
		env.Snow = 0.0f;

		env.Dust = 0.50f;
		Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "dust storm clears sky");
		env.Dust = 0.0f;

		env.Moon = 0.90f;
		Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "full night goes quiet");
		env.Moon = 0.0f;

		env.IonActive = true;
		Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "active ion storm clears sky");
		env.IonActive = false;

		env.IsMutated = true;
		Check(BirdMath::Ecology_Multiplier(env) < clear_day, "mutation reduces PNW activity");
		env.IsMutated = false;

		env.ModeOverride = BirdMath::MODE_NONE;
		Check(BirdMath::Ecology_Multiplier(env) == 0.0f, "MODE_NONE zeroes multiplier");
		env.ModeOverride = BirdMath::MODE_SPARSE;
		Check(std::fabs(BirdMath::Ecology_Multiplier(env) - 0.5f) < 1.0e-3f, "MODE_SPARSE halves multiplier");
		env.ModeOverride = BirdMath::MODE_RICH;
		Check(BirdMath::Ecology_Multiplier(env) > 1.2f && BirdMath::Ecology_Multiplier(env) <= 1.4f, "MODE_RICH boosts and clamps");
	}

	void Test_Block_Filtering(void)
	{
		BirdMath::EcologyBlock woods;
		woods.Trees = 4;
		Check(BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_JAY, woods), "jay accepts clean woods");
		Check(BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_RAVEN, woods), "raven accepts clean woods");
		Check(BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_EAGLE, woods), "eagle accepts clean woods");
		Check(!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_GULL, woods), "gull rejects dry woods");

		woods.Tiberium = 1;
		Check(!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_JAY, woods), "jay rejects any Tiberium");
		Check(BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_RAVEN, woods), "raven tolerates 1 Tiberium");
		Check(!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_EAGLE, woods), "eagle rejects Tiberium");

		woods.Tiberium = 0;
		woods.Heat = 0.22f;
		Check(!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_JAY, woods), "jay clears hot block");
		Check(!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_RAVEN, woods), "raven clears hot block");

		BirdMath::EcologyBlock shore;
		shore.Shore = 3;
		Check(BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_GULL, shore), "gull accepts clean shore");
		shore.Contamination = 1;
		Check(!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_GULL, shore), "gull rejects contaminated shore");
	}

	void Test_Avoidance_And_Heat(void)
	{
		int const gw = 5;
		int const gh = 5;
		int const block_cells = 8;
		std::vector<BirdMath::EcologyBlock> grid(static_cast<size_t>(gw * gh));

		float sx = 0.0f;
		float sy = 0.0f;
		BirdMath::Compute_Avoidance(20.0f, 20.0f, grid.data(), gw, gh, 0, 0, block_cells, sx, sy);
		Check(sx == 0.0f && sy == 0.0f, "uniform clean blocks yield zero avoidance");

		// Place Tiberium hazard east of center (block 3, 2).
		grid[2 * gw + 3].Tiberium = 5;
		BirdMath::Compute_Avoidance(20.0f, 20.0f, grid.data(), gw, gh, 0, 0, block_cells, sx, sy);
		Check(sx < -0.1f, "steers west away from Tiberium east");

		grid[2 * gw + 3] = BirdMath::EcologyBlock();
		grid[2 * gw + 3].Contamination = 3;
		BirdMath::Compute_Avoidance(20.0f, 20.0f, grid.data(), gw, gh, 0, 0, block_cells, sx, sy);
		Check(sx < -0.1f, "steers west away from contamination");

		BirdMath::Apply_Disturbance(grid.data(), gw, gh, 0, 0, block_cells, 20.0f, 20.0f, 8.0f, 1.0f);
		float const center_heat = grid[2 * gw + 2].Heat;
		float const edge_heat = grid[0].Heat;
		Check(center_heat > 0.7f && center_heat <= 1.0f, "disturbance heats center block");
		Check(edge_heat == 0.0f, "distant block stays unheated");

		BirdMath::Apply_Disturbance(grid.data(), gw, gh, 0, 0, block_cells, 20.0f, 20.0f, 8.0f, 5.0f);
		Check(grid[2 * gw + 2].Heat <= 1.0f, "heat clamps to 1.0");

		BirdMath::Decay_Heat(grid.data(), gw * gh, 22.5f);
		Check(grid[2 * gw + 2].Heat > 0.4f && grid[2 * gw + 2].Heat < 0.6f, "heat decays over ~45 s");
		BirdMath::Decay_Heat(grid.data(), gw * gh, 30.0f);
		Check(grid[2 * gw + 2].Heat == 0.0f, "heat clears after full cooldown");
		Check(grid[2 * gw + 2].CooledRuinTimer > 0.0f, "cooled ruin timer advances after heat drops");
	}

	void Test_Flap_Cadence(void)
	{
		float eagle_energy = 0.0f;
		float raven_energy = 0.0f;
		float jay_energy = 0.0f;
		float max_normal = 0.0f;
		float max_calm = 0.0f;

		for (int i = 0; i < 600; ++i) {
			float const t = static_cast<float>(i) * 0.05f;
			float const fe = BirdMath::Flap_Value(BirdMath::SPECIES_EAGLE, t, 0.2f, false, false);
			float const fr = BirdMath::Flap_Value(BirdMath::SPECIES_RAVEN, t, 0.2f, false, false);
			float const fj = BirdMath::Flap_Value(BirdMath::SPECIES_JAY, t, 0.2f, false, false);
			float const fc = BirdMath::Flap_Value(BirdMath::SPECIES_RAVEN, t, 0.2f, true, true);
			float const fn = BirdMath::Flap_Value(BirdMath::SPECIES_RAVEN, t, 0.2f, true, false);
			Check(fe >= -1.0f && fe <= 1.0f && fr >= -1.0f && fr <= 1.0f && fj >= -1.0f && fj <= 1.0f, "flap stays in [-1, 1]");
			eagle_energy += std::fabs(fe);
			raven_energy += std::fabs(fr);
			jay_energy += std::fabs(fj);
			max_normal = std::max(max_normal, std::fabs(fn));
			max_calm = std::max(max_calm, std::fabs(fc));
		}
		Check(eagle_energy < raven_energy, "eagle glides more than raven");
		Check(eagle_energy < jay_energy, "eagle glides more than jay");
		Check(max_calm < max_normal * 0.7f, "reduce flashes softens flap amplitude");
	}

	void Test_Altitude_Alpha(void)
	{
		Check(BirdMath::Altitude_Alpha(BirdMath::SPECIES_RAVEN, 0.5f, 300.0f, 0.0f, 1.0f) == 0.0f, "zero alpha under shroud");
		float const start = BirdMath::Altitude_Alpha(BirdMath::SPECIES_RAVEN, 0.01f, 300.0f, 1.0f, 1.0f);
		float const mid = BirdMath::Altitude_Alpha(BirdMath::SPECIES_RAVEN, 0.5f, 300.0f, 1.0f, 1.0f);
		float const end = BirdMath::Altitude_Alpha(BirdMath::SPECIES_RAVEN, 0.99f, 300.0f, 1.0f, 1.0f);
		Check(mid > start && mid > end, "fades in and out smoothly");

		float const high = BirdMath::Altitude_Alpha(BirdMath::SPECIES_RAVEN, 0.5f, 1600.0f, 1.0f, 1.0f);
		Check(high < mid, "high altitude fades into haze");

		float const zoomed_out = BirdMath::Altitude_Alpha(BirdMath::SPECIES_RAVEN, 0.5f, 300.0f, 1.0f, 0.4f);
		Check(zoomed_out < mid, "far tactical zoom gently attenuates birds");
	}

	void Test_Plant_Height(void)
	{
		Check(BirdMath::Plant_Rise(240, 6, 4) == 110, "a tall tree rises from its trunk to its top row");
		Check(BirdMath::Plant_Rise(48, 30, 0) == 0, "what lies below its point does not rise");
		Check(BirdMath::Is_Under_Crown(0, 0, 0), "the trunk is under its own crown");
		Check(BirdMath::Is_Under_Crown(256, 0, 80), "a broad crown reaches the next cell");
		Check(!BirdMath::Is_Under_Crown(256, 0, 40), "a narrow one does not");
		Check(!BirdMath::Is_Under_Crown(256, 256, 80), "nor does the broad one reach the cell across the corner");
	}

	// Birds ask for the lift at their lowest height over open ground, 28 pixels, as an aircraft at its cruising height.
	void Test_Over_The_Bridge(void)
	{
		int const lowest = 28;
		int const tower = 178;		// The highest top of the clearance table (tests/suspension).
		bool is_clear = true;
		for (int top = 40; top <= tower; ++top) {
			is_clear = is_clear && lowest + AirClear::Lift_For(lowest, 1, 1, top, 0) > top;
		}
		Check(is_clear, "a bird passes over every part of the bridge");
		int before = 0;
		bool is_smooth = true;
		for (int distance = 1000; distance >= 0; distance -= 32) {
			int const lift = AirClear::Lift_For(lowest, 1, 1, tower, distance);
			is_smooth = is_smooth && lift >= before && lift - before <= 12;
			before = lift;
		}
		Check(is_smooth, "it climbs without a jump");
	}

} // namespace


int main(void)
{
	Test_Mode_Parsing();
	Test_Ecology_Multiplier();
	Test_Block_Filtering();
	Test_Avoidance_And_Heat();
	Test_Flap_Cadence();
	Test_Altitude_Alpha();
	Test_Plant_Height();
	Test_Over_The_Bridge();
	if (_Failed != 0) {
		std::printf("%d bird tests failed\n", _Failed);
		return 1;
	}
	std::printf("All bird tests passed\n");
	return 0;
}
