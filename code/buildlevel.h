/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "pavelevel.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

/*
 * Building foundation terrain levelling (buildlevelplan.h): extends the pavement levelling rule
 * (pavelevel.h) to ordinary structures, all-or-nothing onto one flat height, for a percentage
 * surcharge on the structure's cost. Integer only, rows walked top to bottom and left to right,
 * no engine includes, so every machine gets the same answer and tests can run it without the game.
 */
namespace BuildingLevel
{
	int const DEFAULT_COST_PERCENT = 25;
	int const DEFAULT_REACH = 2;
	int const DEFAULT_SLOPE_SPAN = 4;
	int const MAX_COST_PERCENT = 500;
	int const MAX_REACH = 12;
	int const MAX_SLOPE_SPAN = 11;

	inline int Sanitize_Cost_Percent(int value)
	{
		return(std::clamp(value, 0, MAX_COST_PERCENT));
	}

	inline int Sanitize_Reach(int value)
	{
		return(std::clamp(value, 0, MAX_REACH));
	}

	inline int Sanitize_Slope_Span(int value)
	{
		return(std::clamp(value, 0, MAX_SLOPE_SPAN));
	}

	// Ordinary land structures placed from the sidebar: excludes pavement, walls, upgrades, gates, fences, naval and PlaceAnywhere types.
	inline bool Type_Eligible(bool to_tile, bool is_wall_type, bool is_wall, bool has_upgrade_host,
		bool is_gate, bool is_laser_fence, bool land_speed_none, bool place_anywhere)
	{
		return(!to_tile && !is_wall_type && !is_wall && !has_upgrade_host
			&& !is_gate && !is_laser_fence && land_speed_none && !place_anywhere);
	}

	// Percentage surcharge on the structure's cost when one or more foundation cells are levelled; rounded to nearest credit, at least 1 when positive.
	inline int Surcharge(int building_cost, int cost_percent, int levelled_cells)
	{
		if (levelled_cells <= 0 || building_cost <= 0 || cost_percent <= 0) {
			return(0);
		}
		int64_t const num = (int64_t)building_cost * (int64_t)cost_percent + 50;
		return(std::max(1, (int)(num / 100)));
	}

	enum CellVerdict : unsigned char {
		OUTSIDE,		// Hole in the bounding box not in Occupy_List (e.g. refinery dock cell).
		BLOCKED_GROUND,	// Off the map or blocked by terrain, overlay, structure or enemy unit.
		BLOCKED_SLOPE,	// Sloped or wrong height and cannot be levelled to the foundation's target height.
		FLAT,			// Already flat at the target height.
		LEVEL			// Brought flat to the target height.
	};

	struct CellIn {
		bool Occupied = false;		// Present in the structure's Occupy_List.
		bool OnMap = false;
		bool GroundOk = false;		// Clear to build with ramp ignored (or movable-units-only when UnitsBlock is set).
		bool UnitsBlock = false;	// Held only by own or allied mobile units that will be ordered off.
		bool Levelable = false;		// Can_Level_Cell and neither road nor pavement.
		bool OwnFlat = false;		// Ramp == RAMP_NONE.
	};

	struct Plan {
		std::vector<unsigned char> Verdicts;	// Per bounding-box cell, row by row.
		std::vector<int> NewLevel;				// Per grid point.
		std::vector<unsigned char> Changed;		// Per grid point.
		std::vector<unsigned char> Write;		// Per grid point: the cell whose top corner it is gets written.
		int Target = 0;
		int Occupied = 0;
		int Levelled = 0;
		int Blocked = 0;
		int Outside = 0;
		int Rounds = 0;
		bool NeedsLevel = false;				// False when every occupied cell is already flat and clear (stock placement).
		bool Legal = false;						// True when every occupied cell ends flat at Target with all checks passing.
		bool HasUnits = false;
	};

	namespace Detail
	{
		inline Plan Solve_For_Target(PaveLevel::Grid const & grid, int x0, int y0, int x1, int y1,
			std::vector<CellIn> const & cells, int target, int reach, int span, bool cliff_back, bool has_units)
		{
			using PaveLevel::Detail::Corners;
			using PaveLevel::Detail::Distance;
			using PaveLevel::Detail::FAR_AWAY;

			Plan plan;
			int const rw = x1 - x0 + 1;
			int const rh = y1 - y0 + 1;
			int const points = grid.Width * grid.Height;
			plan.Target = target;
			plan.NeedsLevel = true;
			plan.HasUnits = has_units;
			plan.Verdicts.assign((size_t)rw * rh, OUTSIDE);
			plan.NewLevel = grid.Level;
			plan.Changed.assign((size_t)points, 0);
			plan.Write.assign((size_t)points, 0);

			// Step 1: classify each bounding-box cell relative to target.
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					size_t const at = (size_t)(y - y0) * rw + (x - x0);
					CellIn const & in = cells[at];
					if (!in.Occupied) {
						continue;
					}
					plan.Occupied++;
					if (!in.OnMap || !in.GroundOk) {
						plan.Verdicts[at] = BLOCKED_GROUND;
						continue;
					}
					int corner[4];
					Corners(grid, x, y, corner);
					if (in.OwnFlat && grid.CellHeight[corner[0]] == target) {
						plan.Verdicts[at] = FLAT;
						continue;
					}
					if (in.Levelable) {
						// A fixed corner already at target never moves, allowing levelling flush against existing bases or pavement at the same height.
						bool ok = true;
						for (int k = 0; k < 4 && ok; k++) {
							unsigned char const st = grid.State[corner[k]];
							int const lvl = grid.Level[corner[k]];
							ok = (st == PaveLevel::FREE && std::abs(lvl - target) <= reach)
								|| (st == PaveLevel::FIXED && lvl == target);
						}
						if (ok) {
							plan.Verdicts[at] = LEVEL;
							continue;
						}
					}
					plan.Verdicts[at] = BLOCKED_SLOPE;
				}
			}

			std::vector<unsigned char> marked;
			std::vector<int> distance;
			std::vector<unsigned char> bad;
			std::vector<int> bad_points;
			std::vector<size_t> stuck;
			static int const step_x[8] = { -1, 0, 1, -1, 1, -1, 0, 1 };
			static int const step_y[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
			static int const neighbour_x[6] = { 0, -1, 2, 1, -1, 1 };
			static int const neighbour_y[6] = { -1, 0, 2, 1, 1, -1 };

			for (int round = 0; ; round++) {
				plan.Rounds = round + 1;

				// Step 2: seed only FREE corners of LEVEL cells so distance never leaks through FIXED points.
				marked.assign((size_t)points, 0);
				bool any_level = false;
				bool any_marked = false;
				for (int y = y0; y <= y1; y++) {
					for (int x = x0; x <= x1; x++) {
						if (plan.Verdicts[(size_t)(y - y0) * rw + (x - x0)] == LEVEL) {
							any_level = true;
							int corner[4];
							Corners(grid, x, y, corner);
							for (int k = 0; k < 4; k++) {
								if (grid.State[corner[k]] == PaveLevel::FREE) {
									marked[corner[k]] = 1;
									any_marked = true;
								}
							}
						}
					}
				}
				plan.NewLevel = grid.Level;
				std::fill(plan.Changed.begin(), plan.Changed.end(), (unsigned char)0);
				if (!any_level) {
					break;
				}
				if (any_marked) {
					Distance(grid, grid.State, marked, distance);
					for (int i = 0; i < points; i++) {
						if (grid.State[i] != PaveLevel::FREE || distance[i] >= FAR_AWAY) {
							continue;
						}
						int const d = distance[i];
						plan.NewLevel[i] = std::clamp(grid.Level[i], target - d, target + d);
						plan.Changed[i] = plan.NewLevel[i] != grid.Level[i] ? 1 : 0;
					}
				} else {
					distance.assign((size_t)points, FAR_AWAY);
				}

				// Step 3: enforce span, 8-neighbour continuity, plain-ramp corners and cliff-back rules.
				bad.assign((size_t)points, 0);
				bad_points.clear();
				auto flag = [&](int index) {
					if (!bad[index]) {
						bad[index] = 1;
						bad_points.push_back(index);
					}
				};
				for (int py = 0; py < grid.Height; py++) {
					for (int px = 0; px < grid.Width; px++) {
						int const i = py * grid.Width + px;
						if (!plan.Changed[i]) {
							continue;
						}
						if (distance[i] > span) {
							flag(i);
							continue;
						}
						for (int k = 0; k < 8; k++) {
							int const nx = px + step_x[k];
							int const ny = py + step_y[k];
							if (nx < 0 || ny < 0 || nx >= grid.Width || ny >= grid.Height) {
								continue;
							}
							int const j = ny * grid.Width + nx;
							if (grid.State[j] == PaveLevel::VOIDPT) {
								continue;
							}
							if (std::abs(plan.NewLevel[i] - plan.NewLevel[j]) > 1) {
								flag(i);
								break;
							}
						}
					}
				}

				auto touched = [&](int cx, int cy) -> bool {
					if (cx < grid.X0 || cy < grid.Y0 || cx + 1 >= grid.X0 + grid.Width || cy + 1 >= grid.Y0 + grid.Height) {
						return(false);
					}
					int corner[4];
					Corners(grid, cx, cy, corner);
					return(plan.Changed[corner[0]] || plan.Changed[corner[1]] || plan.Changed[corner[2]] || plan.Changed[corner[3]]);
				};
				auto new_height = [&](int cx, int cy) -> int {
					int corner[4];
					Corners(grid, cx, cy, corner);
					return(std::min(std::min(plan.NewLevel[corner[0]], plan.NewLevel[corner[1]]),
						std::min(plan.NewLevel[corner[2]], plan.NewLevel[corner[3]])));
				};
				auto level_cell = [&](int cx, int cy) -> bool {
					return(cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1
						&& plan.Verdicts[(size_t)(cy - y0) * rw + (cx - x0)] == LEVEL);
				};

				stuck.clear();
				for (int cy = grid.Y0; cy + 1 < grid.Y0 + grid.Height; cy++) {
					for (int cx = grid.X0; cx + 1 < grid.X0 + grid.Width; cx++) {
						bool const levels = level_cell(cx, cy);
						if (!touched(cx, cy) && !levels) {
							continue;
						}
						int corner[4];
						Corners(grid, cx, cy, corner);
						int low = plan.NewLevel[corner[0]];
						int high = low;
						for (int k = 1; k < 4; k++) {
							low = std::min(low, plan.NewLevel[corner[k]]);
							high = std::max(high, plan.NewLevel[corner[k]]);
						}
						bool fails = high - low > 1;
						if (!fails && cliff_back) {
							for (int k = 0; k < 6 && !fails; k++) {
								int const nx = cx + neighbour_x[k];
								int const ny = cy + neighbour_y[k];
								if (!grid.Inside(nx, ny) || grid.State[grid.Index(nx, ny)] == PaveLevel::VOIDPT) {
									continue;
								}
								int const there = (touched(nx, ny) || level_cell(nx, ny)) ? new_height(nx, ny) : grid.CellHeight[grid.Index(nx, ny)];
								fails = there >= low + PaveLevel::CLIFF_RISE;
								if (!fails && high == low && k != PaveLevel::HALF_CLIFF_SKIP && grid.HalfCliff[grid.Index(nx, ny)] != 0) {
									fails = there >= low + PaveLevel::HALF_CLIFF_RISE;
								}
							}
							int const old = grid.CellHeight[corner[0]];
							for (int k = 0; k < 6 && !fails && low > old; k++) {
								int const nx = cx - neighbour_x[k];
								int const ny = cy - neighbour_y[k];
								if (!grid.Inside(nx, ny) || grid.State[grid.Index(nx, ny)] == PaveLevel::VOIDPT || touched(nx, ny) || level_cell(nx, ny)) {
									continue;
								}
								int const there = grid.CellHeight[grid.Index(nx, ny)];
								fails = low >= there + PaveLevel::CLIFF_RISE && old < there + PaveLevel::CLIFF_RISE;
							}
						}
						if (fails) {
							bool flagged = false;
							for (int k = 0; k < 4; k++) {
								if (plan.Changed[corner[k]]) {
									flag(corner[k]);
									flagged = true;
								}
							}
							if (!flagged && levels) {
								stuck.push_back((size_t)(cy - y0) * rw + (cx - x0));
							}
						}
					}
				}

				if (bad_points.empty() && stuck.empty()) {
					break;
				}

				// Step 4: demote the LEVEL cells that forced a failure.
				bool removed = false;
				bool const last = round + 1 >= PaveLevel::MAX_ROUNDS;
				for (size_t at : stuck) {
					plan.Verdicts[at] = BLOCKED_SLOPE;
					removed = true;
				}
				for (int y = y0; y <= y1; y++) {
					for (int x = x0; x <= x1; x++) {
						size_t const at = (size_t)(y - y0) * rw + (x - x0);
						if (plan.Verdicts[at] != LEVEL) {
							continue;
						}
						bool strip = last;
						int corner[4];
						Corners(grid, x, y, corner);
						for (size_t b = 0; b < bad_points.size() && !strip; b++) {
							int const q = bad_points[b];
							int const qx = grid.X0 + q % grid.Width;
							int const qy = grid.Y0 + q / grid.Width;
							int const radius = std::abs(grid.Level[q] - target);
							static int const corner_x[4] = { 0, 1, 1, 0 };
							static int const corner_y[4] = { 0, 0, 1, 1 };
							for (int k = 0; k < 4 && !strip; k++) {
								if (grid.State[corner[k]] == PaveLevel::FREE) {
									strip = PaveLevel::Chebyshev(x + corner_x[k], y + corner_y[k], qx, qy) < radius;
								}
							}
						}
						if (strip) {
							plan.Verdicts[at] = BLOCKED_SLOPE;
							removed = true;
						}
					}
				}
				if (!removed) {
					for (size_t at = 0; at < plan.Verdicts.size(); at++) {
						if (plan.Verdicts[at] == LEVEL) {
							plan.Verdicts[at] = BLOCKED_SLOPE;
						}
					}
				}
			}

			// Step 5: verify every FLAT cell stayed flat at target, tally counts and mark writes.
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					size_t const at = (size_t)(y - y0) * rw + (x - x0);
					if (!cells[at].Occupied) {
						continue;
					}
					int corner[4];
					Corners(grid, x, y, corner);
					bool const moved = plan.Changed[corner[0]] || plan.Changed[corner[1]] || plan.Changed[corner[2]] || plan.Changed[corner[3]];
					if (plan.Verdicts[at] == FLAT && moved) {
						if (plan.NewLevel[corner[0]] != target || plan.NewLevel[corner[1]] != target
							|| plan.NewLevel[corner[2]] != target || plan.NewLevel[corner[3]] != target) {
							plan.Verdicts[at] = BLOCKED_SLOPE;
						}
					}
					if (plan.Verdicts[at] == LEVEL) {
						if (plan.NewLevel[corner[0]] != target || plan.NewLevel[corner[1]] != target
							|| plan.NewLevel[corner[2]] != target || plan.NewLevel[corner[3]] != target) {
							plan.Verdicts[at] = BLOCKED_SLOPE;
						} else {
							plan.Levelled++;
							plan.Write[corner[0]] = 1;
						}
					}
					if (plan.Verdicts[at] == BLOCKED_GROUND || plan.Verdicts[at] == BLOCKED_SLOPE) {
						plan.Blocked++;
					}
				}
			}

			auto is_occupied = [&](int cx, int cy) -> bool {
				return(cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1
					&& cells[(size_t)(cy - y0) * rw + (cx - x0)].Occupied);
			};
			for (int cy = grid.Y0; cy + 1 < grid.Y0 + grid.Height; cy++) {
				for (int cx = grid.X0; cx + 1 < grid.X0 + grid.Width; cx++) {
					int corner[4];
					Corners(grid, cx, cy, corner);
					if (plan.Changed[corner[0]] || plan.Changed[corner[1]] || plan.Changed[corner[2]] || plan.Changed[corner[3]]) {
						if (!plan.Write[corner[0]] && !is_occupied(cx, cy)) {
							plan.Outside++;
						}
						plan.Write[corner[0]] = 1;
					}
				}
			}

			plan.Legal = (plan.Occupied > 0 && plan.Blocked == 0);
			return(plan);
		}
	}

	/*
	 * Solves the terrain levelling plan for one structure footprint inside [x0..x1] x [y0..y1].
	 * Already-flat footprints pass immediately with NeedsLevel=false and zero writes. Otherwise
	 * tries primary_target first and then other heights present on the footprint (nearest first,
	 * lower tie-break), accepting the first target that levels the whole foundation onto one plane.
	 */
	inline Plan Solve_Footprint(PaveLevel::Grid const & grid, int x0, int y0, int x1, int y1,
		std::vector<CellIn> const & cells, int primary_target, int reach, int span, bool cliff_back)
	{
		int const rw = x1 - x0 + 1;
		int const rh = y1 - y0 + 1;
		int const points = grid.Width * grid.Height;

		int occupied = 0;
		bool all_stock_flat = true;
		bool any_ramp = false;
		bool has_units = false;
		for (CellIn const & in : cells) {
			if (!in.Occupied) {
				continue;
			}
			occupied++;
			has_units = has_units || in.UnitsBlock;
			if (!in.OnMap || !in.GroundOk) {
				all_stock_flat = false;
			} else if (!in.OwnFlat) {
				all_stock_flat = false;
				any_ramp = true;
			}
		}

		// Stock-flat or non-ramp footprints need no levelling.
		if (occupied == 0 || all_stock_flat || !any_ramp) {
			Plan plan;
			plan.Target = primary_target;
			plan.Occupied = occupied;
			plan.NeedsLevel = false;
			plan.HasUnits = has_units;
			plan.Verdicts.assign((size_t)rw * rh, OUTSIDE);
			plan.NewLevel = grid.Level;
			plan.Changed.assign((size_t)points, 0);
			plan.Write.assign((size_t)points, 0);
			for (size_t at = 0; at < cells.size(); at++) {
				if (!cells[at].Occupied) {
					continue;
				}
				if (!cells[at].OnMap || !cells[at].GroundOk) {
					plan.Verdicts[at] = BLOCKED_GROUND;
					plan.Blocked++;
				} else {
					plan.Verdicts[at] = FLAT;
				}
			}
			plan.Legal = (occupied > 0 && plan.Blocked == 0);
			return(plan);
		}

		std::vector<int> candidates;
		auto add_candidate = [&](int h) {
			if (h < 0 || h > 12) {
				return;
			}
			if (std::find(candidates.begin(), candidates.end(), h) == candidates.end()) {
				candidates.push_back(h);
			}
		};
		add_candidate(primary_target);
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				CellIn const & in = cells[(size_t)(y - y0) * rw + (x - x0)];
				if (!in.Occupied || !in.OnMap || !in.GroundOk) {
					continue;
				}
				int corner[4];
				PaveLevel::Detail::Corners(grid, x, y, corner);
				add_candidate(grid.CellHeight[corner[0]]);
				for (int k = 0; k < 4; k++) {
					if (grid.State[corner[k]] != PaveLevel::VOIDPT) {
						add_candidate(grid.Level[corner[k]]);
					}
				}
			}
		}
		if (candidates.size() > 1) {
			std::sort(candidates.begin() + 1, candidates.end(), [primary_target](int a, int b) {
				int const da = std::abs(a - primary_target);
				int const db = std::abs(b - primary_target);
				return(da != db ? da < db : a < b);
			});
		}

		Plan best;
		bool have_best = false;
		for (int target : candidates) {
			Plan trial = Detail::Solve_For_Target(grid, x0, y0, x1, y1, cells, target, reach, span, cliff_back, has_units);
			if (trial.Legal) {
				return(trial);
			}
			if (!have_best || trial.Blocked < best.Blocked) {
				best = std::move(trial);
				have_best = true;
			}
		}
		return(best);
	}
}
