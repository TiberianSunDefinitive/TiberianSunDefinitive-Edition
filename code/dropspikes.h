/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgtech.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

// Where Orbital Drop puts its Tiberium Spikes: the same number close to each house's bay, on
// ground its soldiers walk to from the bay apron, at about the same path distance for every
// house; and contested ones that the two houses nearest them reach about equally. Integer
// arithmetic on a plain grid, so every machine places them the same way; the map scan that
// fills the grid lives in GameModes::Place_Drop_Spikes.
namespace DropSpikes
{
	struct GridType
	{
		int Width = 0;
		int Height = 0;
		std::vector<unsigned char> Walk;	// A soldier may stand here: no rock, water, wall, building, tree, bridge or tunnel.
		std::vector<signed char> Level;		// Ground height.
		std::vector<unsigned char> Ramp;	// Sloped ground, the only way one level up or down.
		std::vector<unsigned char> Site;	// A spike may be anchored here (its top corner): its footprint is level, buildable and free of Tiberium.

		void Resize(int width, int height)
		{
			Width = std::max(0, width);
			Height = std::max(0, height);
			size_t const count = (size_t)Width * (size_t)Height;
			Walk.assign(count, 0);
			Level.assign(count, 0);
			Ramp.assign(count, 0);
			Site.assign(count, 0);
		}

		bool Inside(int x, int y) const
		{
			return(x >= 0 && y >= 0 && x < Width && y < Height);
		}

		int Index(int x, int y) const
		{
			return(y * Width + x);
		}
	};

	struct RulesType
	{
		int PerHouse = 2;
		int MinPath = 6;			// Path steps from the apron, nearest and farthest.
		int MaxPath = 14;
		int Spacing = 4;			// Cells between the anchors of any two spikes, along either axis.
		int FootWidth = 2;
		int FootHeight = 2;
	};

	struct PickType
	{
		int House;
		int Site;
		int Path;
	};

	struct HomeResultType
	{
		std::vector<PickType> Picks;
		int PerHouse = 0;			// What every house got.
		int Target = 0;				// The path distance the picks were aimed at.
		int Relax = 0;				// 0 for the rules as given; higher where cramped ground needed looser ones.
	};

	constexpr int RELAX_LEVELS = 4;

	// The engine's step rule on the ground (FootClass::Can_Reach): level, or one height step whose
	// lower cell is a slope. A cliff is any bigger step, or a step with no slope.
	inline bool Can_Step(GridType const & grid, int from, int to)
	{
		if (!grid.Walk[to]) return(false);
		int const rise = grid.Level[to] - grid.Level[from];
		if (rise == 0) return(true);
		if (rise == 1) return(grid.Ramp[from] != 0);
		if (rise == -1) return(grid.Ramp[to] != 0);
		return(false);
	}

	// Path steps from the origin in eight directions, never cutting a blocked corner; -1 where
	// the origin's soldiers cannot walk.
	inline std::vector<int> Path_Distances(GridType const & grid, int origin)
	{
		std::vector<int> dist(grid.Walk.size(), -1);
		if (origin < 0 || origin >= (int)dist.size() || !grid.Walk[origin]) return(dist);

		static int const dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
		static int const dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
		std::vector<int> queue;
		queue.push_back(origin);
		dist[origin] = 0;
		for (size_t head = 0; head < queue.size(); head++) {
			int const at = queue[head];
			int const x = at % grid.Width;
			int const y = at / grid.Width;
			for (int dir = 0; dir < 8; dir++) {
				int const nx = x + dx[dir];
				int const ny = y + dy[dir];
				if (!grid.Inside(nx, ny)) continue;
				int const next = grid.Index(nx, ny);
				if (dist[next] >= 0 || !Can_Step(grid, at, next)) continue;
				if (dx[dir] != 0 && dy[dir] != 0) {
					if (!Can_Step(grid, at, grid.Index(nx, y)) || !Can_Step(grid, at, grid.Index(x, ny))) continue;
				}
				dist[next] = dist[at] + 1;
				queue.push_back(next);
			}
		}
		return(dist);
	}

	// A house's path distance to a spike anchored at the site: its nearest footprint cell, or -1
	// unless every footprint cell is reached. With margin, the ring around the footprint must be
	// reached too, so the spike stands on open ground rather than against a cliff or in a gap.
	inline int Site_Path(GridType const & grid, std::vector<int> const & dist, RulesType const & rules, int site, bool margin)
	{
		int const x0 = site % grid.Width;
		int const y0 = site / grid.Width;
		int const edge = margin ? 1 : 0;
		int best = -1;
		for (int y = y0 - edge; y < y0 + rules.FootHeight + edge; y++) {
			for (int x = x0 - edge; x < x0 + rules.FootWidth + edge; x++) {
				if (!grid.Inside(x, y)) return(-1);
				int const d = dist[grid.Index(x, y)];
				if (d < 0) return(-1);
				bool const foot = x >= x0 && y >= y0 && x < x0 + rules.FootWidth && y < y0 + rules.FootHeight;
				if (foot && (best < 0 || d < best)) best = d;
			}
		}
		return(best);
	}

	inline bool Spaced_From(GridType const & grid, int site, std::vector<PickType> const & others, int spacing)
	{
		int const x = site % grid.Width;
		int const y = site / grid.Width;
		for (PickType const & other : others) {
			int const ox = other.Site % grid.Width;
			int const oy = other.Site / grid.Width;
			if (std::max(std::abs(x - ox), std::abs(y - oy)) < spacing) return(false);
		}
		return(true);
	}

	struct BandType
	{
		int Min;
		int Max;
		bool Margin;
	};

	// Each relaxation widens the band or drops the open margin, for maps with little room.
	inline BandType Relax_Band(RulesType const & rules, int relax)
	{
		switch (relax) {
			case 0: return(BandType{rules.MinPath, rules.MaxPath, true});
			case 1: return(BandType{rules.MinPath, rules.MaxPath * 2, true});
			case 2: return(BandType{rules.MinPath, rules.MaxPath * 2, false});
			default: return(BandType{std::max(2, rules.MinPath / 2), rules.MaxPath * 3, false});
		}
	}

	// The house's sites within the band that it reaches before every other house, nearest first.
	inline std::vector<PickType> Home_Candidates(GridType const & grid, std::vector<std::vector<int>> const & dist, RulesType const & rules, int house, BandType const & band)
	{
		std::vector<PickType> out;
		int const houses = (int)dist.size();
		for (int site = 0; site < (int)grid.Site.size(); site++) {
			if (!grid.Site[site]) continue;
			int const path = Site_Path(grid, dist[house], rules, site, band.Margin);
			if (path < band.Min || path > band.Max) continue;
			bool own = true;
			for (int other = 0; other < houses && own; other++) {
				if (other == house) continue;
				int const theirs = Site_Path(grid, dist[other], rules, site, false);
				own = theirs < 0 || path < theirs;
			}
			if (own) out.push_back(PickType{house, site, path});
		}
		std::stable_sort(out.begin(), out.end(), [](PickType const & a, PickType const & b) {
			return(a.Path < b.Path);
		});
		return(out);
	}

	// Takes candidates in order while they keep their spacing from the placed spikes and each other.
	inline std::vector<PickType> Take_Spaced(GridType const & grid, std::vector<PickType> const & ordered, int want, int spacing, std::vector<PickType> const & placed)
	{
		std::vector<PickType> taken;
		std::vector<PickType> all = placed;
		for (PickType const & pick : ordered) {
			if ((int)taken.size() >= want) break;
			if (!Spaced_From(grid, pick.Site, all, spacing)) continue;
			taken.push_back(pick);
			all.push_back(pick);
		}
		return(taken);
	}

	/*
	 * Every house's starting spikes, houses in the order of dist. The number is PerHouse, or what
	 * the most cramped house has room for. Each house aims at one shared path distance: the
	 * farthest of every house's own nearest PerHouse sites, so the house with the least room
	 * near its bay sets it and nobody gets closer spikes than it can.
	 */
	inline HomeResultType Pick_Home_Sites(GridType const & grid, std::vector<std::vector<int>> const & dist, RulesType const & rules)
	{
		HomeResultType result;
		int const houses = (int)dist.size();
		if (houses == 0 || rules.PerHouse <= 0) return(result);

		std::vector<std::vector<PickType>> candidates(houses);
		int count = 0;
		int relax = 0;
		for (relax = 0; relax < RELAX_LEVELS; relax++) {
			BandType const band = Relax_Band(rules, relax);
			count = rules.PerHouse;
			for (int house = 0; house < houses; house++) {
				candidates[house] = Home_Candidates(grid, dist, rules, house, band);
				int const room = (int)Take_Spaced(grid, candidates[house], rules.PerHouse, rules.Spacing, {}).size();
				count = std::min(count, room);
			}
			if (count >= rules.PerHouse) break;
		}
		result.Relax = std::min(relax, RELAX_LEVELS - 1);
		if (count <= 0) return(result);

		int target = 0;
		for (int house = 0; house < houses; house++) {
			std::vector<PickType> const nearest = Take_Spaced(grid, candidates[house], count, rules.Spacing, {});
			target = std::max(target, nearest.back().Path);
		}
		result.Target = target;

		std::vector<PickType> placed;
		std::vector<std::vector<PickType>> chosen(houses);
		int got = count;
		for (int house = 0; house < houses; house++) {
			std::vector<PickType> aimed = candidates[house];
			std::stable_sort(aimed.begin(), aimed.end(), [target](PickType const & a, PickType const & b) {
				int const da = std::abs(a.Path - target);
				int const db = std::abs(b.Path - target);
				return(da != db ? da < db : a.Path < b.Path);
			});
			chosen[house] = Take_Spaced(grid, aimed, count, rules.Spacing, placed);
			placed.insert(placed.end(), chosen[house].begin(), chosen[house].end());
			got = std::min(got, (int)chosen[house].size());
		}

		// A house squeezed out by a neighbour's spikes cuts every house back to its number.
		for (int house = 0; house < houses; house++) {
			chosen[house].resize(got);
			result.Picks.insert(result.Picks.end(), chosen[house].begin(), chosen[house].end());
		}
		result.PerHouse = got;
		return(result);
	}

	/*
	 * Sites for contested spikes away from the bays. Each is reached about equally by the two
	 * houses nearest it and kept RMGTech::START_CLEAR_PATH from every house that reaches it
	 * (RMGTech::Shared_Score), and the pairs of houses take turns. With one house, the nearest
	 * site that far out. When no site is that fair, strict comes back false and the fairest site
	 * at least clear_path from every house is taken. Fewer come back when the map has no room.
	 */
	inline std::vector<PickType> Pick_Contested_Sites(GridType const & grid, std::vector<std::vector<int>> const & dist, RulesType const & rules,
		int count, int spacing, int clear_path, std::vector<PickType> const & placed, bool & strict)
	{
		std::vector<PickType> chosen;
		strict = true;
		int const houses = (int)dist.size();
		if (houses == 0 || count <= 0) return(chosen);

		std::vector<int> served(houses, 0);
		std::vector<int> reach(houses);
		std::vector<int> owner(houses);
		std::vector<PickType> all = placed;
		for (int pass = 0; pass < 2 && (int)chosen.size() < count; pass++) {
			bool const fair = pass == 0;
			while ((int)chosen.size() < count) {
				int best_site = -1;
				int best_rank = 0;
				int best_path = 0;
				int best_a = -1;
				int best_b = -1;
				for (int site = 0; site < (int)grid.Site.size(); site++) {
					if (!grid.Site[site] || !Spaced_From(grid, site, all, spacing)) continue;
					int reached = 0;
					for (int house = 0; house < houses; house++) {
						int const path = Site_Path(grid, dist[house], rules, site, false);
						if (path < 0) continue;
						reach[reached] = path;
						owner[reached] = house;
						reached++;
					}
					if (reached == 0 || (houses >= 2 && reached < 2)) continue;

					int rank = 0;
					int first = 0;
					int second = 0;
					if (reached == 1) {
						if (reach[0] < (fair ? RMGTech::START_CLEAR_PATH : clear_path)) continue;
						rank = reach[0];
					} else if (fair) {
						int score = 0;
						if (!RMGTech::Shared_Score(reach.data(), reached, first, second, score)) continue;
						rank = RMGTech::Shared_Rank(served[owner[first]] + served[owner[second]], score);
					} else {
						for (int i = 0; i < reached; i++) {
							if (reach[i] < clear_path) {
								first = -1;
								break;
							}
							if (reach[i] < reach[first]) first = i;
						}
						if (first < 0) continue;
						second = first == 0 ? 1 : 0;
						for (int i = 0; i < reached; i++) {
							if (i != first && reach[i] < reach[second]) second = i;
						}
						rank = (reach[second] - reach[first]) * 8 + reach[second];
					}
					if (best_site < 0 || rank < best_rank) {
						best_site = site;
						best_rank = rank;
						best_path = reach[first];
						best_a = owner[first];
						best_b = reached > 1 ? owner[second] : -1;
					}
				}
				if (best_site < 0) break;
				if (!fair) strict = false;
				PickType const pick{best_a, best_site, best_path};
				chosen.push_back(pick);
				all.push_back(pick);
				served[best_a]++;
				if (best_b >= 0) served[best_b]++;
			}
		}
		return(chosen);
	}
}
