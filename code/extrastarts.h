/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <vector>

/*
 * Where Sole Survivor starts the players a map has no start position for: on open ground that
 * the numbered starts can walk to, each as far as it can be from every start already taken.
 * Integer arithmetic over a grid the caller fills from the map, no random numbers, and ties go
 * to the lowest row then column, so every machine picks the same cells.
 */

namespace ExtraStarts
{
	struct PointType
	{
		int X = 0;
		int Y = 0;

		bool operator==(PointType const &) const = default;
	};

	struct GridType
	{
		int Width = 0;
		int Height = 0;
		std::vector<int> Zone;				// The piece of ground a walkable cell belongs to; -1 where nobody walks.
		std::vector<unsigned char> Site;	// A start may be placed here: open all round and clear of the map edge.

		void Resize(int width, int height)
		{
			Width = width > 0 ? width : 0;
			Height = height > 0 ? height : 0;
			Zone.assign((size_t)Width * (size_t)Height, -1);
			Site.assign((size_t)Width * (size_t)Height, 0);
		}

		bool Inside(int x, int y) const
		{
			return(x >= 0 && y >= 0 && x < Width && y < Height);
		}

		int At(int x, int y) const
		{
			return(Inside(x, y) ? Zone[(size_t)y * Width + x] : -1);
		}
	};

	/*
	 * Numbers the pieces of walkable ground: cells next to each other along a side join when the
	 * ground steps by no more than `climb` between them. Every walkable cell (Zone >= 0 on entry)
	 * gets the number of its piece, counted in the order the pieces are first met row by row.
	 */
	inline void Join_Ground(GridType & grid, std::vector<int> const & heights, int climb = 1)
	{
		size_t const count = grid.Zone.size();
		if (heights.size() != count) {
			return;
		}
		std::vector<int> label(count, -1);
		std::vector<size_t> queue;
		int next = 0;
		for (size_t start = 0; start < count; start++) {
			if (grid.Zone[start] < 0 || label[start] >= 0) {
				continue;
			}
			label[start] = next;
			queue.clear();
			queue.push_back(start);
			for (size_t head = 0; head < queue.size(); head++) {
				size_t const at = queue[head];
				int const x = (int)(at % grid.Width);
				int const y = (int)(at / grid.Width);
				int const steps[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
				for (auto const & step : steps) {
					int const nx = x + step[0];
					int const ny = y + step[1];
					if (!grid.Inside(nx, ny)) continue;
					size_t const beside = (size_t)ny * grid.Width + nx;
					if (grid.Zone[beside] < 0 || label[beside] >= 0 || std::abs(heights[beside] - heights[at]) > climb) continue;
					label[beside] = next;
					queue.push_back(beside);
				}
			}
			next++;
		}
		for (size_t at = 0; at < count; at++) {
			if (grid.Zone[at] >= 0) {
				grid.Zone[at] = label[at];
			}
		}
	}

	/*
	 * The zone the extra players start in: the one most of the taken starts stand in (the lowest
	 * on a tie), or the zone with the most sites when no taken start is near walkable ground.
	 * -1 when the grid has no walkable cell.
	 */
	inline int Main_Zone(GridType const & grid, std::vector<PointType> const & taken)
	{
		std::vector<int> zones;
		std::vector<int> counts;
		auto tally = [&](int zone) {
			for (size_t index = 0; index < zones.size(); index++) {
				if (zones[index] == zone) {
					counts[index]++;
					return;
				}
			}
			zones.push_back(zone);
			counts.push_back(1);
		};
		auto best_of = [&](void) {
			int best = -1;
			int most = 0;
			for (size_t index = 0; index < zones.size(); index++) {
				if (counts[index] > most || (counts[index] == most && zones[index] < best)) {
					most = counts[index];
					best = zones[index];
				}
			}
			return(best);
		};

		// A start on a blocked cell counts for the nearest open cell around it.
		constexpr int REACH = 3;
		for (PointType const & start : taken) {
			int zone = -1;
			for (int radius = 0; radius <= REACH && zone < 0; radius++) {
				for (int y = start.Y - radius; y <= start.Y + radius && zone < 0; y++) {
					for (int x = start.X - radius; x <= start.X + radius && zone < 0; x++) {
						zone = grid.At(x, y);
					}
				}
			}
			if (zone >= 0) {
				tally(zone);
			}
		}
		if (!zones.empty()) {
			return(best_of());
		}

		for (size_t at = 0; at < grid.Zone.size(); at++) {
			if (grid.Zone[at] >= 0 && grid.Site[at] != 0) {
				tally(grid.Zone[at]);
			}
		}
		return(best_of());
	}

	/*
	 * Picks up to `wanted` sites in `zone` (any site when zone is -1), one after the other, each
	 * the site whose nearest taken or already picked start is farthest away. Fewer come back when
	 * the sites run out.
	 *
	 * When `taken` is empty (0 fixed waypoints), the first site is picked deterministically from
	 * `seed` along an inset interior ring around the zone's centroid (ordered by integer polar
	 * angle) instead of always grabbing the top-left corner cell, then farthest-point spread runs
	 * for the remaining sites. Pure integer arithmetic, deterministic across all machines.
	 */
	inline std::vector<PointType> Pick(GridType const & grid, std::vector<PointType> const & taken, int wanted, int zone, unsigned seed = 0)
	{
		std::vector<PointType> picked;
		if (wanted <= 0 || grid.Width <= 0 || grid.Height <= 0) {
			return(picked);
		}

		constexpr long long FAR_AWAY = 0x7FFFFFFFFFFFLL;
		std::vector<long long> nearest(grid.Zone.size(), FAR_AWAY);
		auto cover = [&](PointType const & start) {
			for (int y = 0; y < grid.Height; y++) {
				for (int x = 0; x < grid.Width; x++) {
					size_t const at = (size_t)y * grid.Width + x;
					long long const dx = x - start.X;
					long long const dy = y - start.Y;
					long long const distance = dx * dx + dy * dy;
					if (distance < nearest[at]) {
						nearest[at] = distance;
					}
				}
			}
		};
		for (PointType const & start : taken) {
			cover(start);
		}

		std::vector<bool> used(grid.Zone.size(), false);

		// Zero-waypoint / free-spread first pick: select from an inset interior ring using `seed`
		// so players don't always anchor at the top-left corner cell.
		if (taken.empty()) {
			std::vector<size_t> candidates;
			long long sum_x = 0;
			long long sum_y = 0;
			for (size_t at = 0; at < grid.Zone.size(); at++) {
				int const cell_zone = grid.Zone[at];
				if (cell_zone < 0 || grid.Site[at] == 0 || (zone >= 0 && cell_zone != zone)) {
					continue;
				}
				candidates.push_back(at);
				sum_x += (long long)(at % grid.Width);
				sum_y += (long long)(at / grid.Width);
			}
			if (candidates.empty()) {
				return(picked);
			}

			long long const n = (long long)candidates.size();
			// Work in coordinates scaled by n around the exact centroid (sum_x, sum_y) to keep integer exactness.
			long long max_d2 = 0;
			for (size_t at : candidates) {
				long long const dx = (long long)(at % grid.Width) * n - sum_x;
				long long const dy = (long long)(at / grid.Width) * n - sum_y;
				long long const d2 = dx * dx + dy * dy;
				if (d2 > max_d2) {
					max_d2 = d2;
				}
			}

			// Inset interior ring: radius roughly 50%..87% of max radius (d2 in [25%..75%] of max_d2).
			std::vector<size_t> ring;
			if (max_d2 > 0) {
				long long const lo_d2 = max_d2 / 4;
				long long const hi_d2 = (max_d2 * 3) / 4;
				for (size_t at : candidates) {
					long long const dx = (long long)(at % grid.Width) * n - sum_x;
					long long const dy = (long long)(at / grid.Width) * n - sum_y;
					long long const d2 = dx * dx + dy * dy;
					if (d2 >= lo_d2 && d2 <= hi_d2) {
						ring.push_back(at);
					}
				}
			}
			if (ring.empty()) {
				ring = candidates;
			}

			// Order ring candidates deterministically by polar angle around centroid (pure integer math).
			int const cx = (int)(sum_x / n);
			int const cy = (int)(sum_y / n);
			auto half = [](long long dx, long long dy) -> int {
				return((dy > 0 || (dy == 0 && dx >= 0)) ? 0 : 1);
			};
			std::sort(ring.begin(), ring.end(), [&](size_t a, size_t b) {
				long long const ax = (long long)(a % grid.Width) - cx;
				long long const ay = (long long)(a / grid.Width) - cy;
				long long const bx = (long long)(b % grid.Width) - cx;
				long long const by = (long long)(b / grid.Width) - cy;
				int const ha = half(ax, ay);
				int const hb = half(bx, by);
				if (ha != hb) return(ha < hb);
				long long const cross = ax * by - ay * bx;
				if (cross != 0) return(cross > 0);
				long long const da = ax * ax + ay * ay;
				long long const db = bx * bx + by * by;
				if (da != db) return(da < db);
				return(a < b);
			});

			size_t const first = ring[(size_t)(seed % (unsigned)ring.size())];
			PointType const point{(int)(first % grid.Width), (int)(first / grid.Width)};
			used[first] = true;
			picked.push_back(point);
			cover(point);
		}

		while ((int)picked.size() < wanted) {
			long long best_distance = -1;
			size_t best = 0;
			for (size_t at = 0; at < grid.Zone.size(); at++) {
				int const cell_zone = grid.Zone[at];
				if (cell_zone < 0 || grid.Site[at] == 0 || used[at] || (zone >= 0 && cell_zone != zone)) {
					continue;
				}
				if (nearest[at] > best_distance) {
					best_distance = nearest[at];
					best = at;
				}
			}
			if (best_distance < 0) {
				break;
			}

			PointType const point{(int)(best % grid.Width), (int)(best / grid.Width)};
			used[best] = true;
			picked.push_back(point);
			cover(point);
		}
		return(picked);
	}
}
