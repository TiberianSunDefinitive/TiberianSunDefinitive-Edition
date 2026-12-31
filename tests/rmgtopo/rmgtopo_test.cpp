/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests RMGTopo stretch-typed cliff topography and isotropic foothill heights:
// - Feature stretches preserve >= 10-cell straight runs (~55-65% perimeter)
// - Sheer stretches cap straight walls at <= 9 cells and break > 4-step sawtooths
// - Exact Rot180 and FourWay symmetry before and after Expand_High_Ground
// - >= 4-cell water margin strictly preserved
// - Isotropic foothills show talus modulation and exact symmetry

#include "rmgtopo.h"
#include "rmgregions.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RMGTopo;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

Grid Make_Plateau_Grid(int side, int p_min, int p_max, RMGSymmetry::Mode sym)
{
	Grid g;
	g.Resize(side, side);
	g.Symmetry = sym;
	g.CenterSum = side - 1;
	for (int y = 2; y < side - 2; y++) {
		for (int x = 2; x < side - 2; x++) {
			std::size_t const idx = static_cast<std::size_t>(g.Index(x, y));
			g.InRadar[idx] = 1;
			g.Elevation[idx] = (x >= p_min && x <= p_max && y >= p_min && y <= p_max) ? 8 : 4;
		}
	}
	return(g);
}

bool Is_Symmetric(Grid const & g)
{
	int const copies = RMGSymmetry::Copy_Count(g.Symmetry);
	for (int y = 0; y < g.Height; y++) {
		for (int x = 0; x < g.Width; x++) {
			if (!g.Is_Valid(x, y)) continue;
			int const h0 = g.Elevation[static_cast<std::size_t>(g.Index(x, y))];
			unsigned char const s0 = g.Stretch[static_cast<std::size_t>(g.Index(x, y))];
			for (int copy = 1; copy < copies; copy++) {
				RMGSymmetry::Point const q = RMGSymmetry::Transform_Cell({x, y}, g.CenterSum, g.Symmetry, copy);
				if (!g.Is_Valid(q.X, q.Y)) return(false);
				std::size_t const qidx = static_cast<std::size_t>(g.Index(q.X, q.Y));
				if (g.Elevation[qidx] != h0 || g.Stretch[qidx] != s0) {
					return(false);
				}
			}
		}
	}
	return(true);
}

}


int main(void)
{
	{
		Grid g = Make_Plateau_Grid(120, 38, 81, RMGSymmetry::Mode::None);
		Grid again = g;
		RMGRegions::Draw(g, 299);
		RMGRegions::Draw(again, 299);
		int x0 = g.Width, y0 = g.Height, x1 = 0, y1 = 0, area = 0;
		for (int y = 0; y < g.Height; y++) {
			for (int x = 0; x < g.Width; x++) {
				if (g.Elevation[g.Index(x, y)] != 8) continue;
				x0 = std::min(x0, x);
				y0 = std::min(y0, y);
				x1 = std::max(x1, x);
				y1 = std::max(y1, y);
				area++;
			}
		}
		Check(g.Elevation == again.Elevation && area * 5 < (x1 - x0 + 1) * (y1 - y0 + 1) * 4, "a dry region has repeatable shoulders before trimming its corners");
		Grid locked = Make_Plateau_Grid(120, 38, 81, RMGSymmetry::Mode::None);
		auto const before = locked.Elevation;
		for (size_t i = 0; i < before.size(); i++) locked.Locked[i] = before[i] == 4;
		RMGRegions::Draw(locked, 299);
		Check(locked.Elevation == before, "no change to a region surrounded by reserved ground");
		for (auto mode : {RMGSymmetry::Mode::Rot180, RMGSymmetry::Mode::FourWay}) {
			Grid copy = Make_Plateau_Grid(120, 38, 81, mode);
			RMGRegions::Draw(copy, 299);
			Check(Is_Symmetric(copy), "the whole ridge is mirrored");
		}
	}

	// 1. Large rectangular plateau: feature stretches preserve >= 10-cell runs, sheer stretches cap straights <= 9.
	{
		bool all_sheer_capped = true;
		bool all_feature_preserved = true;
		bool all_4level_valid = true;
		int total_feat = 0;
		int total_all = 0;

		for (std::uint32_t seed = 100; seed < 120; seed++) {
			Grid g = Make_Plateau_Grid(96, 22, 73, RMGSymmetry::Mode::None);
			Shape_Elevation(g, seed);
			TopoMetrics const m = Measure_Metrics(g, 8);
			total_feat += m.FeatureFaces;
			total_all += m.TotalFaces;
			if (m.MaxSheerStraightRun > SHEER_MAX_STRAIGHT) all_sheer_capped = false;
			if (m.MaxFeatureStraightRun < FEATURE_MIN_LEN || m.FeatureRunsAtLeast10 == 0) all_feature_preserved = false;

			// Verify every adjacent pair differs by at most 4 levels.
			for (int y = 2; y < g.Height - 2; y++) {
				for (int x = 2; x < g.Width - 2; x++) {
					int const h = g.Elevation[static_cast<std::size_t>(g.Index(x, y))];
					if (h != 4 && h != 8) all_4level_valid = false;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (g.Is_Valid(x + dx, y + dy)) {
								int const nh = g.Elevation[static_cast<std::size_t>(g.Index(x + dx, y + dy))];
								if (std::abs(nh - h) > TIER_STEP) all_4level_valid = false;
							}
						}
					}
				}
			}
		}
		int const feat_pct = total_all > 0 ? (total_feat * 100 / total_all) : 0;
		std::printf("  average feature share: %d%% (%d / %d faces)\n", feat_pct, total_feat, total_all);
		Check(all_feature_preserved, "feature stretches preserve >= 10-cell straight runs across 20 seeds");
		Check(all_sheer_capped, "sheer stretches cap straight walls at <= 9 cells across 20 seeds");
		Check(feat_pct >= 27 && feat_pct <= 33, "10-cell features alternate with 20-27 cells of sheer cliff");
		Check(all_4level_valid, "elevation remains strictly on 4-level tiers with no 8-level jumps");
	}

	// 2. 45-degree staircase plateau: sawtooths > 4 steps are broken on sheer stretches.
	{
		bool all_sawtooth_broken = true;
		for (std::uint32_t seed = 200; seed < 216; seed++) {
			Grid g;
			int const side = 96;
			g.Resize(side, side);
			for (int y = 2; y < side - 2; y++) {
				for (int x = 2; x < side - 2; x++) {
					std::size_t const idx = static_cast<std::size_t>(g.Index(x, y));
					g.InRadar[idx] = 1;
					// Diamond plateau produces long 45-degree staircases on all four sides.
					int const d = std::abs(x - side / 2) + std::abs(y - side / 2);
					g.Elevation[idx] = d <= 26 ? 8 : 4;
				}
			}
			Shape_Elevation(g, seed);
			TopoMetrics const m = Measure_Metrics(g, 8);
			if (m.MaxSheerSawtoothSteps > SHEER_MAX_SAWTOOTH) {
				std::printf("  seed %u left sheer sawtooth of %d steps\n", seed, m.MaxSheerSawtoothSteps);
				all_sawtooth_broken = false;
			}
		}
		Check(all_sawtooth_broken, "sheer stretches break > 4-step 45-degree staircase sawtooths");
	}

	// 3. Exact Rot180 and FourWay symmetry (before and after Expand_High_Ground_Sim).
	{
		bool rot180_ok = true;
		bool fourway_ok = true;
		for (std::uint32_t seed = 300; seed < 312; seed++) {
			Grid g180 = Make_Plateau_Grid(88, 20, 67, RMGSymmetry::Mode::Rot180);
			Shape_Elevation(g180, seed);
			if (!Is_Symmetric(g180)) rot180_ok = false;
			Detail::Expand_High_Ground_Sim(g180);
			if (!Is_Symmetric(g180)) rot180_ok = false;

			Grid g4 = Make_Plateau_Grid(88, 20, 67, RMGSymmetry::Mode::FourWay);
			Shape_Elevation(g4, seed);
			if (!Is_Symmetric(g4)) fourway_ok = false;
			Detail::Expand_High_Ground_Sim(g4);
			if (!Is_Symmetric(g4)) fourway_ok = false;
		}
		Check(rot180_ok, "Rot180 maps produce exact mirror-identical elevation and stretches");
		Check(fourway_ok, "FourWay maps produce exact 4-way symmetric elevation and stretches");
	}

	// 4. Water margin (>= 4 cells locked collar) is strictly preserved.
	{
		bool margin_ok = true;
		for (std::uint32_t seed = 400; seed < 410; seed++) {
			Grid g = Make_Plateau_Grid(88, 26, 65, RMGSymmetry::Mode::None);
			// Place water lake at (10..21, 30..55), lock 4-cell collar around water (reaches x=25, right next to plateau x=26).
			for (int y = 26; y <= 59; y++) {
				for (int x = 6; x <= 25; x++) {
					std::size_t const idx = static_cast<std::size_t>(g.Index(x, y));
					g.Locked[idx] = 1;
					g.Elevation[idx] = 4;
				}
			}
			Shape_Elevation(g, seed);
			for (int y = 26; y <= 59; y++) {
				for (int x = 6; x <= 25; x++) {
					if (g.Elevation[static_cast<std::size_t>(g.Index(x, y))] != 4) {
						margin_ok = false;
					}
				}
			}
		}
		Check(margin_ok, ">= 4-cell locked water margin is strictly preserved");
	}

	// 4b. Right angles are cut back, long walls broken beside the ramp approaches, and no plateau loses its way up.
	{
		int corners = 0;
		int long_walls = 0;
		bool approaches = true;
		for (std::uint32_t seed = 500; seed < 540; seed++) {
			Grid g = Make_Plateau_Grid(88, 22, 65, RMGSymmetry::Mode::None);
			Shape_Elevation(g, seed);
			for (int const y : {22, 65}) {
				for (int const x : {22, 65}) {
					if (g.Elevation[static_cast<std::size_t>(g.Index(x, y))] == 8) corners++;
				}
			}
			Detail::Contours const c = Detail::Extract_Contours(g, 8);
			int run = 0;
			for (std::size_t i = 0; i < c.Faces.size(); i++) {
				run = i > 0 && c.Faces[i].Side == c.Faces[i - 1].Side ? run + 1 : 1;
				if (run == WALL_MAX_STRAIGHT + 1) long_walls++;
			}
			if (Measure_Metrics(g, 8).FeatureRunsAtLeast10 < 2) approaches = false;
		}
		std::printf("  %d of 160 corners left, %d walls over %d cells on 40 plateaus\n", corners, long_walls, WALL_MAX_STRAIGHT);
		Check(corners < 16, "the right angles of a square plateau are cut back");
		Check(long_walls < 40, "a ramp approach and the wall beside it seldom make one long line");
		Check(approaches, "every plateau keeps two straight ramp approaches");
		Check(Detail::Corner_Reach(4) == 1 && Detail::Corner_Reach(10) == 0 && Detail::Corner_Reach(20) == 4 && Detail::Corner_Reach(60) == CORNER_MAX_CUT,
			"a corner cut leaves a wall its ramp approach");
	}

	// 5. Isotropic foothills: symmetric on Rot180/FourWay, bounded [-2, +2], talus rises near escarpment.
	{
		int const side = 80;
		std::vector<unsigned char> radar(static_cast<std::size_t>(side * side), 1);
		std::vector<unsigned char> cliff(static_cast<std::size_t>(side * side), 0);
		for (int i = 20; i <= 59; i++) {
			cliff[static_cast<std::size_t>(20 * side + i)] = 1;
			cliff[static_cast<std::size_t>(59 * side + i)] = 1;
			cliff[static_cast<std::size_t>(i * side + 20)] = 1;
			cliff[static_cast<std::size_t>(i * side + 59)] = 1;
		}
		std::vector<int> h180;
		std::vector<int> h4;
		Compute_Isotropic_Hill_Heights(side, side, radar, cliff, 75, RMGSymmetry::Mode::Rot180, side - 1, 0x5555u, h180);
		Compute_Isotropic_Hill_Heights(side, side, radar, cliff, 75, RMGSymmetry::Mode::FourWay, side - 1, 0x5555u, h4);

		bool hills_sym_ok = true;
		bool hills_bounds_ok = true;
		long long near_sum = 0, near_cnt = 0;
		long long far_sum = 0, far_cnt = 0;
		for (int y = 0; y < side; y++) {
			for (int x = 0; x < side; x++) {
				int const v180 = h180[static_cast<std::size_t>(y * side + x)];
				int const v4 = h4[static_cast<std::size_t>(y * side + x)];
				if (v180 < -2 || v180 > 2 || v4 < -2 || v4 > 2) hills_bounds_ok = false;
				RMGSymmetry::Point const r180 = RMGSymmetry::Transform_Cell({x, y}, side - 1, RMGSymmetry::Mode::Rot180, 1);
				if (h180[static_cast<std::size_t>(r180.Y * side + r180.X)] != v180) hills_sym_ok = false;
				for (int copy = 1; copy < 4; copy++) {
					RMGSymmetry::Point const r4 = RMGSymmetry::Transform_Cell({x, y}, side - 1, RMGSymmetry::Mode::FourWay, copy);
					if (h4[static_cast<std::size_t>(r4.Y * side + r4.X)] != v4) hills_sym_ok = false;
				}
				// Compare mean height near the cliff ring vs far basin.
				int const d_box = std::min({std::abs(x - 20), std::abs(x - 59), std::abs(y - 20), std::abs(y - 59)});
				bool const on_ring_band = (x >= 17 && x <= 62 && y >= 17 && y <= 62) && (d_box >= 2 && d_box <= 4);
				if (on_ring_band) { near_sum += v180; near_cnt++; }
				else if (x < 10 || x > 69 || y < 10 || y > 69) { far_sum += v180; far_cnt++; }
			}
		}
		Check(hills_bounds_ok, "isotropic hill heights remain within [-2, +2]");
		Check(hills_sym_ok, "isotropic hill heights are exact under Rot180 and FourWay");
		Check(near_cnt > 0 && far_cnt > 0 && near_sum * far_cnt > far_sum * near_cnt,
			"escarpment talus zone averages higher than distant basins");
	}

	return(Failures == 0 ? 0 : 1);
}
