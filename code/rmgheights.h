/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Height-grid conditioning run before cliff tiling: separates >= 2-cliff height
// jumps into buildable terraces and breaks long diagonal staircase cliffs into
// short cardinal faces. Pure integer grid arithmetic for cross-machine agreement.

#pragma once

#include "rmgsymmetry.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace RMGHeights
{
	constexpr int CLIFF_STEP = 4;
	constexpr int TERRACE_BUFFER = 4;		// Minimum cells of intermediate level between levels >= 2 cliffs apart.
	constexpr int VERTICAL_STAIR_MIN = 2;	// Screen-vertical (+1,+1) cliff runs of at least this length are broken up.
	constexpr int HORIZONTAL_STAIR_MIN = 4;	// Screen-horizontal (+1,-1) cliff runs of at least this length are broken up.

	struct Grid
	{
		int W = 0;
		int H = 0;
		std::vector<std::int16_t> Height;
		std::vector<unsigned char> Valid;
		std::vector<unsigned char> Fixed;	// Water or swamp cells whose height must stay unchanged.

		void Set_Size(int w, int h)
		{
			W = w;
			H = h;
			std::size_t const n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
			Height.assign(n, 0);
			Valid.assign(n, 0);
			Fixed.assign(n, 0);
		}

		bool In(int x, int y) const
		{
			return(x >= 0 && y >= 0 && x < W && y < H);
		}

		int Index(int x, int y) const
		{
			return(y * W + x);
		}

		bool Is_Valid(int x, int y) const
		{
			return(In(x, y) && Valid[Index(x, y)] != 0);
		}
	};


	inline int Collect_Orbit(Grid const & grid, int x, int y, RMGSymmetry::Mode mode, int center_sum, int out_indices[4])
	{
		int const copy_count = RMGSymmetry::Copy_Count(mode);
		int n = 0;
		for (int copy = 0; copy < copy_count; copy++) {
			RMGSymmetry::Point const pt = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{x, y}, center_sum, mode, copy);
			if (!grid.Is_Valid(pt.X, pt.Y)) continue;
			int const idx = grid.Index(pt.X, pt.Y);
			bool dup = false;
			for (int k = 0; k < n; k++) {
				if (out_indices[k] == idx) {
					dup = true;
					break;
				}
			}
			if (!dup) {
				out_indices[n++] = idx;
			}
		}
		return(n);
	}


	inline bool Has_Steep_Jump(Grid const & grid)
	{
		static constexpr int FORWARD[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
		for (int y = 0; y < grid.H; y++) {
			for (int x = 0; x < grid.W; x++) {
				int const idx = grid.Index(x, y);
				if (!grid.Valid[idx]) continue;
				int const h0 = grid.Height[idx];
				for (auto const & step : FORWARD) {
					int const nx = x + step[0];
					int const ny = y + step[1];
					if (!grid.Is_Valid(nx, ny)) continue;
					if (std::abs(h0 - static_cast<int>(grid.Height[grid.Index(nx, ny)])) > CLIFF_STEP) {
						return(true);
					}
				}
			}
		}
		return(false);
	}


	// Steps down high non-fixed cells (and their symmetry twins) around any steep height jump so
	// every transition of >= 2 cliffs is separated by at least `buffer` cells of intermediate height.
	// Expects cliff heights in multiples of CLIFF_STEP; leaves grids without steep jumps untouched.
	inline bool Separate_Steep(Grid & grid, RMGSymmetry::Mode mode, int center_sum, int buffer = TERRACE_BUFFER)
	{
		if (!Has_Steep_Jump(grid)) {
			return(false);
		}

		int const safe_buffer = std::max(1, buffer);
		std::size_t const total = static_cast<std::size_t>(grid.W) * static_cast<std::size_t>(grid.H);
		std::vector<int> dist(total, -1);
		std::vector<unsigned char> touched(total, 0);
		std::vector<int> queue;
		std::vector<int> targets;
		queue.reserve(total / 8 + 64);

		auto apply_orbit = [&](int x, int y, int min_h, int max_h, int delta, std::vector<int> const * max_cap) -> bool {
			int orbit[4];
			int const n = Collect_Orbit(grid, x, y, mode, center_sum, orbit);
			if (n == 0) return(false);
			if (delta > 0 && max_cap != nullptr) {
				for (int k = 0; k < n; k++) {
					int const idx = orbit[k];
					if (grid.Fixed[idx] || touched[idx]) continue;
					int const h = grid.Height[idx];
					if (h >= min_h && h <= max_h && h + delta > (*max_cap)[idx]) {
						return(false);
					}
				}
			}
			bool moved = false;
			for (int k = 0; k < n; k++) {
				int const idx = orbit[k];
				if (grid.Fixed[idx] || touched[idx]) continue;
				int const h = grid.Height[idx];
				if (h >= min_h && h <= max_h) {
					grid.Height[idx] = static_cast<std::int16_t>(h + delta);
					touched[idx] = 1;
					moved = true;
				}
			}
			return(moved);
		};

		// Upper height bound for Step B from every fixed (water/swamp) cell so raising land near a high
		// lake never creates a steep cliff against a nearby lower lake.
		std::vector<int> max_raise(total, 32767);
		{
			std::vector<int> flevels;
			for (std::size_t i = 0; i < total; i++) {
				if (grid.Valid[i] && grid.Fixed[i]) {
					int const fh = grid.Height[i];
					if (std::find(flevels.begin(), flevels.end(), fh) == flevels.end()) {
						flevels.push_back(fh);
					}
				}
			}
			int const max_cap_dist = 8;
			for (int fl : flevels) {
				queue.clear();
				for (std::size_t i = 0; i < total; i++) {
					if (grid.Valid[i] && grid.Fixed[i] && grid.Height[i] == fl) {
						dist[i] = 0;
						queue.push_back(static_cast<int>(i));
					}
				}
				for (std::size_t head = 0; head < queue.size(); head++) {
					int const cur = queue[head];
					int const d = dist[cur];
					if (d > 0) {
						int const cap = fl + CLIFF_STEP * ((d + 1) / 2);
						if (cap < max_raise[cur]) {
							max_raise[cur] = cap;
						}
					}
					if (d >= max_cap_dist) continue;
					int const cx = cur % grid.W;
					int const cy = cur / grid.W;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (dx == 0 && dy == 0) continue;
							int const nx = cx + dx;
							int const ny = cy + dy;
							if (!grid.Is_Valid(nx, ny)) continue;
							int const nidx = grid.Index(nx, ny);
							if (dist[nidx] != -1) continue;
							dist[nidx] = d + 1;
							queue.push_back(nidx);
						}
					}
				}
				for (int idx : queue) {
					dist[idx] = -1;
				}
			}
		}

		bool any_changed = false;
		for (int outer = 0; outer < 4; outer++) {
			int max_h = 0;
			for (std::size_t i = 0; i < total; i++) {
				if (grid.Valid[i] && grid.Height[i] > max_h) {
					max_h = grid.Height[i];
				}
			}

			bool pass_changed = false;
			for (int level = max_h; level >= 2 * CLIFF_STEP; level--) {
				int const low_cap = level - 2 * CLIFF_STEP;
				queue.clear();
				bool has_level = false;
				for (std::size_t i = 0; i < total; i++) {
					if (grid.Valid[i] && grid.Height[i] == level) {
						has_level = true;
						break;
					}
				}
				if (!has_level) continue;

				for (int y = 0; y < grid.H; y++) {
					for (int x = 0; x < grid.W; x++) {
						int const idx = grid.Index(x, y);
						if (!grid.Valid[idx] || grid.Height[idx] > low_cap) continue;
						bool near_high = false;
						for (int dy = -1; dy <= 1 && !near_high; dy++) {
							for (int dx = -1; dx <= 1; dx++) {
								if (!grid.Is_Valid(x + dx, y + dy)) continue;
								if (grid.Height[grid.Index(x + dx, y + dy)] >= level) {
									near_high = true;
									break;
								}
							}
						}
						if (near_high) {
							dist[idx] = 0;
							queue.push_back(idx);
						}
					}
				}
				if (queue.empty()) continue;

				targets.clear();
				for (std::size_t head = 0; head < queue.size(); head++) {
					int const cur = queue[head];
					int const d = dist[cur];
					if (d > 0 && !grid.Fixed[cur] && grid.Height[cur] >= level) {
						targets.push_back(cur);
					}
					if (d >= safe_buffer) continue;
					int const cx = cur % grid.W;
					int const cy = cur / grid.W;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (dx == 0 && dy == 0) continue;
							int const nx = cx + dx;
							int const ny = cy + dy;
							if (!grid.Is_Valid(nx, ny)) continue;
							int const nidx = grid.Index(nx, ny);
							if (dist[nidx] != -1) continue;
							dist[nidx] = d + 1;
							queue.push_back(nidx);
						}
					}
				}
				for (int idx : queue) {
					dist[idx] = -1;
				}
				if (!targets.empty()) {
					std::fill(touched.begin(), touched.end(), 0);
					for (int idx : targets) {
						if (touched[idx]) continue;
						if (apply_orbit(idx % grid.W, idx / grid.W, level, 32767, -CLIFF_STEP, nullptr)) {
							pass_changed = true;
						}
					}
				}
			}

			// Fallback when a fixed (water/swamp) cell stands >= 2 cliffs above non-fixed ground: raise the low ground.
			std::vector<int> fixed_h(total, -1);
			queue.clear();
			for (int y = 0; y < grid.H; y++) {
				for (int x = 0; x < grid.W; x++) {
					int const idx = grid.Index(x, y);
					if (!grid.Valid[idx] || !grid.Fixed[idx] || grid.Height[idx] < 2 * CLIFF_STEP) continue;
					int const fh = grid.Height[idx];
					bool near_low = false;
					for (int dy = -1; dy <= 1 && !near_low; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (!grid.Is_Valid(x + dx, y + dy)) continue;
							int const nidx = grid.Index(x + dx, y + dy);
							if (!grid.Fixed[nidx] && grid.Height[nidx] <= fh - 2 * CLIFF_STEP) {
								near_low = true;
								break;
							}
						}
					}
					if (near_low) {
						dist[idx] = 0;
						fixed_h[idx] = fh;
						queue.push_back(idx);
					}
				}
			}
			if (!queue.empty()) {
				std::vector<std::pair<int, int>> raise_targets;
				for (std::size_t head = 0; head < queue.size(); head++) {
					int const cur = queue[head];
					int const d = dist[cur];
					int const fh = fixed_h[cur];
					if (d > 0 && !grid.Fixed[cur] && grid.Height[cur] <= fh - 2 * CLIFF_STEP) {
						raise_targets.push_back({cur, fh - 2 * CLIFF_STEP});
					}
					if (d >= safe_buffer) continue;
					int const cx = cur % grid.W;
					int const cy = cur / grid.W;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (dx == 0 && dy == 0) continue;
							int const nx = cx + dx;
							int const ny = cy + dy;
							if (!grid.Is_Valid(nx, ny)) continue;
							int const nidx = grid.Index(nx, ny);
							if (dist[nidx] == -1) {
								dist[nidx] = d + 1;
								fixed_h[nidx] = fh;
								queue.push_back(nidx);
							} else if (dist[nidx] == d + 1 && fh > fixed_h[nidx]) {
								fixed_h[nidx] = fh;
							}
						}
					}
				}
				for (int idx : queue) {
					dist[idx] = -1;
				}
				if (!raise_targets.empty()) {
					std::fill(touched.begin(), touched.end(), 0);
					for (auto const & entry : raise_targets) {
						int const idx = entry.first;
						int const cap = fixed_h[idx] - 2 * CLIFF_STEP;
						if (touched[idx] || grid.Height[idx] > cap) continue;
						if (apply_orbit(idx % grid.W, idx / grid.W, -32768, cap, CLIFF_STEP, &max_raise)) {
							pass_changed = true;
						}
					}
				}
			}

			if (pass_changed) {
				any_changed = true;
			}
			if (!pass_changed || !Has_Steep_Jump(grid)) {
				break;
			}
		}
		return(any_changed);
	}


	inline std::uint32_t Hash_Cell(int x, int y)
	{
		std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return(h ^ (h >> 16));
	}


	// Breaks long screen-vertical (+1,+1) and screen-horizontal (+1,-1) cliff staircases into
	// short cardinal faces so single-variant corner cliff tiles do not repeat in long spines.
	// Every change applies a 3- or 6-cell cardinal triangle symmetrically across its orbit only
	// when a 2-cell flat margin exists on the target side, preserving passes, water, and symmetry.
	inline bool Break_Staircase_Cliffs(Grid & grid, RMGSymmetry::Mode mode, int center_sum)
	{
		int const copy_count = RMGSymmetry::Copy_Count(mode);
		bool changed = false;

		auto try_triangle = [&](int ax, int ay, int const offsets[][2], int count,
			int out_dx, int out_dy, int from_h, int to_h) -> bool {
			int mod_cells[24];
			int mod_n = 0;

			for (int i = 0; i < count; i++) {
				int const px = ax + offsets[i][0];
				int const py = ay + offsets[i][1];
				for (int copy = 0; copy < copy_count; copy++) {
					RMGSymmetry::Point const pt = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{px, py}, center_sum, mode, copy);
					if (!grid.Is_Valid(pt.X, pt.Y)) return(false);
					int const idx = grid.Index(pt.X, pt.Y);
					if (grid.Fixed[idx] || grid.Height[idx] != from_h) return(false);
					bool dup = false;
					for (int m = 0; m < mod_n; m++) {
						if (mod_cells[m] == idx) {
							dup = true;
							break;
						}
					}
					if (!dup) {
						if (mod_n >= 24) return(false);
						mod_cells[mod_n++] = idx;
					}
				}
			}
			// Keep every modified cell well inside the map rim and within one cliff of all outside neighbors.
			for (int m = 0; m < mod_n; m++) {
				int const mx = mod_cells[m] % grid.W;
				int const my = mod_cells[m] / grid.W;
				for (int dy = -2; dy <= 2; dy++) {
					for (int dx = -2; dx <= 2; dx++) {
						if (!grid.Is_Valid(mx + dx, my + dy)) return(false);
					}
				}
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if (dx == 0 && dy == 0) continue;
						int const nidx = grid.Index(mx + dx, my + dy);
						bool in_mod = false;
						for (int j = 0; j < mod_n; j++) {
							if (mod_cells[j] == nidx) {
								in_mod = true;
								break;
							}
						}
						if (!in_mod && std::abs(static_cast<int>(grid.Height[nidx]) - to_h) > CLIFF_STEP) {
							return(false);
						}
					}
				}
			}
			// Require a 2-cell flat non-fixed outward apron along every modified cell in every symmetry copy
			// so the jog cannot pinch a narrow pass or fuse into another plateau.
			for (int i = 0; i < count; i++) {
				int const px = ax + offsets[i][0];
				int const py = ay + offsets[i][1];
				for (int sy = 0; sy <= 2; sy++) {
					for (int sx = 0; sx <= 2; sx++) {
						if (sx == 0 && sy == 0) continue;
						int const qx = px + sx * out_dx;
						int const qy = py + sy * out_dy;
						for (int copy = 0; copy < copy_count; copy++) {
							RMGSymmetry::Point const pt = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{qx, qy}, center_sum, mode, copy);
							if (!grid.Is_Valid(pt.X, pt.Y)) return(false);
							int const qidx = grid.Index(pt.X, pt.Y);
							bool in_mod = false;
							for (int j = 0; j < mod_n; j++) {
								if (mod_cells[j] == qidx) {
									in_mod = true;
									break;
								}
							}
							if (!in_mod && (grid.Fixed[qidx] || grid.Height[qidx] != from_h)) {
								return(false);
							}
						}
					}
				}
			}

			for (int m = 0; m < mod_n; m++) {
				grid.Height[mod_cells[m]] = static_cast<std::int16_t>(to_h);
			}
			return(true);
		};

		// 1. Screen-vertical (+1,+1) staircases along constant X - Y.
		static constexpr int TRI_LOW_LEFT[3][2] = {{1, 1}, {1, 2}, {2, 2}};
		static constexpr int TRI_HIGH_RIGHT[3][2] = {{1, 0}, {2, 0}, {2, 1}};

		for (int d = -(grid.H - 1); d <= grid.W - 1; d++) {
			int const start_x = std::max(1, d + 1);
			int const start_y = start_x - d;
			int const max_k = std::min(grid.W - 2 - start_x, grid.H - 2 - start_y);
			if (max_k < VERTICAL_STAIR_MIN) continue;

			int k = 0;
			while (k <= max_k) {
				int const x = start_x + k;
				int const y = start_y + k;
				if (!grid.Is_Valid(x, y) || !grid.Is_Valid(x + 1, y) || !grid.Is_Valid(x, y - 1)
					|| !grid.Is_Valid(x - 1, y) || !grid.Is_Valid(x, y + 1)) {
					k++;
					continue;
				}
				int const h0 = grid.Height[grid.Index(x, y)];
				int const he = grid.Height[grid.Index(x + 1, y)];
				int const diff = he - h0;
				if (diff != CLIFF_STEP && diff != -CLIFF_STEP) {
					k++;
					continue;
				}
				auto matches_vert = [&](int px, int py) -> bool {
					if (!grid.Is_Valid(px, py) || !grid.Is_Valid(px + 1, py) || !grid.Is_Valid(px, py - 1)
						|| !grid.Is_Valid(px - 1, py) || !grid.Is_Valid(px, py + 1)) {
						return(false);
					}
					if (grid.Height[grid.Index(px, py)] != h0 || grid.Height[grid.Index(px + 1, py)] != he) {
						return(false);
					}
					return(grid.Height[grid.Index(px, py - 1)] == he
						&& grid.Height[grid.Index(px - 1, py)] == h0
						&& grid.Height[grid.Index(px, py + 1)] == h0);
				};
				if (!matches_vert(x, y)) {
					k++;
					continue;
				}
				int run = 1;
				while (k + run <= max_k && matches_vert(start_x + k + run, start_y + k + run)) {
					run++;
				}
				if (run >= VERTICAL_STAIR_MIN) {
					int pos = 0;
					int last_pol = -1;
					while (pos + 1 < run) {
						int const ax = start_x + k + pos;
						int const ay = start_y + k + pos;
						RMGSymmetry::Point const can = RMGSymmetry::Canonical_Cell(RMGSymmetry::Point{ax, ay}, center_sum, mode);
						std::uint32_t const hv = Hash_Cell(can.X, can.Y);
						int pol = static_cast<int>(hv & 1u);
						if (last_pol >= 0) pol = 1 - last_pol;

						bool applied = false;
						for (int attempt = 0; attempt < 2 && !applied; attempt++) {
							int const p = (attempt == 0) ? pol : (1 - pol);
							if (diff == CLIFF_STEP) {
								// Type A: h0=L on left, he=H on right. p==0 convex raise; p==1 concave lower.
								if (p == 0) {
									applied = try_triangle(ax, ay, TRI_LOW_LEFT, 3, -1, 1, h0, he);
								} else {
									applied = try_triangle(ax, ay, TRI_HIGH_RIGHT, 3, 1, -1, he, h0);
								}
							} else {
								// Type B: h0=H on left, he=L on right. p==0 convex raise; p==1 concave lower.
								if (p == 0) {
									applied = try_triangle(ax, ay, TRI_HIGH_RIGHT, 3, 1, -1, he, h0);
								} else {
									applied = try_triangle(ax, ay, TRI_LOW_LEFT, 3, -1, 1, h0, he);
								}
							}
							if (applied) {
								last_pol = p;
								changed = true;
							}
						}
						pos += applied ? 3 : 1;
					}
				}
				k += run;
			}
		}

		// 2. Screen-horizontal (+1,-1) staircases along constant X + Y.
		static constexpr int TRI_HTOP_3[3][2] = {{0, 0}, {0, -1}, {1, -1}};
		static constexpr int TRI_HTOP_6[6][2] = {{0, 0}, {0, -1}, {1, -1}, {0, -2}, {1, -2}, {2, -2}};
		static constexpr int TRI_HBOT_3[3][2] = {{0, 0}, {1, 0}, {1, -1}};
		static constexpr int TRI_HBOT_6[6][2] = {{0, 0}, {1, 0}, {1, -1}, {2, 0}, {2, -1}, {2, -2}};

		for (int s = 3; s <= grid.W + grid.H - 4; s++) {
			int const start_x = std::max(1, s - (grid.H - 2));
			int const start_y = s - start_x;
			int const max_k = std::min(grid.W - 2 - start_x, start_y - 1);
			if (max_k < HORIZONTAL_STAIR_MIN) continue;

			int k = 0;
			while (k <= max_k) {
				int const x = start_x + k;
				int const y = start_y - k;
				if (!grid.Is_Valid(x, y) || !grid.Is_Valid(x + 1, y) || !grid.Is_Valid(x - 1, y)
					|| !grid.Is_Valid(x, y + 1) || !grid.Is_Valid(x, y - 1)) {
					k++;
					continue;
				}
				int const h0 = grid.Height[grid.Index(x, y)];
				int const h_e = grid.Height[grid.Index(x + 1, y)];
				int const h_s = grid.Height[grid.Index(x, y + 1)];
				int const h_w = grid.Height[grid.Index(x - 1, y)];
				int const h_n = grid.Height[grid.Index(x, y - 1)];

				int kind = 0;
				int hi = h0 + CLIFF_STEP;
				if (h_e == hi && h_s == hi && h_w == h0 && h_n == h0) {
					kind = 1;	// Type C: low on top (X+Y=s), high on bottom (X+Y=s+1).
				} else if (h_w == hi && h_n == hi && h_e == h0 && h_s == h0) {
					kind = 2;	// Type D: high on top (X+Y=s-1), low on bottom (X+Y=s).
				} else {
					k++;
					continue;
				}
				auto matches_horiz = [&](int px, int py) -> bool {
					if (!grid.Is_Valid(px, py) || !grid.Is_Valid(px + 1, py) || !grid.Is_Valid(px - 1, py)
						|| !grid.Is_Valid(px, py + 1) || !grid.Is_Valid(px, py - 1)) {
						return(false);
					}
					if (grid.Height[grid.Index(px, py)] != h0) return(false);
					if (kind == 1) {
						return(grid.Height[grid.Index(px + 1, py)] == hi && grid.Height[grid.Index(px, py + 1)] == hi
							&& grid.Height[grid.Index(px - 1, py)] == h0 && grid.Height[grid.Index(px, py - 1)] == h0);
					}
					return(grid.Height[grid.Index(px - 1, py)] == hi && grid.Height[grid.Index(px, py - 1)] == hi
						&& grid.Height[grid.Index(px + 1, py)] == h0 && grid.Height[grid.Index(px, py + 1)] == h0);
				};
				int run = 1;
				while (k + run <= max_k && matches_horiz(start_x + k + run, start_y - k - run)) {
					run++;
				}
				if (run >= HORIZONTAL_STAIR_MIN) {
					int pos = 0;
					while (pos + 2 <= run) {
						int const ax = start_x + k + pos;
						int const ay = start_y - k - pos;
						RMGSymmetry::Point const can = RMGSymmetry::Canonical_Cell(RMGSymmetry::Point{ax, ay}, center_sum, mode);
						std::uint32_t const hv = Hash_Cell(can.X, can.Y);
						bool const want_big = (pos + 3 <= run) && ((hv & 1u) != 0);

						bool applied = false;
						int used_big = 0;
						if (kind == 1) {
							if (want_big && try_triangle(ax, ay, TRI_HTOP_6, 6, -1, -1, h0, hi)) {
								applied = true;
								used_big = 1;
							} else if (try_triangle(ax, ay, TRI_HTOP_3, 3, -1, -1, h0, hi)) {
								applied = true;
							}
						} else {
							if (want_big && try_triangle(ax, ay, TRI_HBOT_6, 6, 1, 1, h0, hi)) {
								applied = true;
								used_big = 1;
							} else if (try_triangle(ax, ay, TRI_HBOT_3, 3, 1, 1, h0, hi)) {
								applied = true;
							}
						}
						if (applied) {
							changed = true;
							pos += used_big ? 4 : 3;
						} else {
							pos += 1;
						}
					}
				}
				k += run;
			}
		}

		return(changed);
	}
}
