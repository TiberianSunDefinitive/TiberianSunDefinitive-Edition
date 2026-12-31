/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "halfcliff.h"
#include "rmgroads.h"
#include "rmgsize.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <queue>
#include <vector>

// Pure-logic graph planner and vehicular dead-end stitch/prune rules for cohesive RMG road networks.
// Whole numbers only so every machine builds the same network.

namespace RMGRoadNet
{
	// Only further sets with actual road access can take an open lane.
	constexpr bool Is_Road_Terminal(int set, int tile)
	{
		if (set == HalfCliff::FURTHER_SMALL_BRIDGES) {
			int const road = HalfCliff::Road_Over_Bridge(tile - HalfCliff::FURTHER_SETS[set].FirstTile);
			return(road == HalfCliff::FURTHER_WIDE_ROADS || road == HalfCliff::FURTHER_NARROW_ROADS);
		}
		return(set == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || set == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
			|| set == HalfCliff::FURTHER_SEA_WALLS
			|| set == HalfCliff::FURTHER_QUAYS || set == HalfCliff::FURTHER_WHARVES
			|| set == HalfCliff::FURTHER_FARM_TRACKS || set == HalfCliff::FURTHER_SUSPENSION_BRIDGES
			|| HalfCliff::Is_Crosswalk_Set(set) || HalfCliff::Is_Airport_Ground(set));
	}

	// Exact integer floor square root.
	constexpr int Integer_Sqrt(long long n)
	{
		if (n <= 0) return(0);
		long long x = n;
		long long y = (x + 1) / 2;
		while (y < x) {
			x = y;
			y = (x + n / x) / 2;
		}
		return((int)x);
	}

	constexpr int Map_Diagonal(int width, int height)
	{
		return(Integer_Sqrt((long long)width * width + (long long)height * height));
	}

	constexpr int Euclidean_Distance(int x1, int y1, int x2, int y2)
	{
		long long const dx = (long long)x2 - x1;
		long long const dy = (long long)y2 - y1;
		return(Integer_Sqrt(dx * dx + dy * dy));
	}

	constexpr int Manhattan_Distance(int x1, int y1, int x2, int y2)
	{
		return((x2 > x1 ? x2 - x1 : x1 - x2) + (y2 > y1 ? y2 - y1 : y1 - y2));
	}

	// Maximum direct distance between two anchor nodes considered for linking, scaled by map diagonal.
	constexpr int Max_Link_Reach(int diagonal)
	{
		int const scaled = diagonal * 3 / 5;
		return(scaled < 45 ? 45 : scaled);
	}

	// Maximum pathfinding road length for a single link, scaled by map diagonal (never capped at 72).
	constexpr int Max_Road_Length(int diagonal)
	{
		int const scaled = diagonal * 4 / 5;
		return(scaled < 72 ? 72 : scaled);
	}

	// Total symmetric map-edge highway portals to place: always in [2, 4].
	constexpr int Edge_Portal_Count(int width, int height, RMGSymmetry::Mode mode)
	{
		int const diag = Map_Diagonal(width, height);
		if (mode == RMGSymmetry::Mode::FourWay) return(4);
		if (mode == RMGSymmetry::Mode::Rot180) return(diag >= 180 ? 4 : 2);
		return(diag >= 220 ? 4 : diag >= 140 ? 3 : 2);
	}

	// Maximum canonical chordal loop edges added after the MST backbone: 1 on smaller maps, 2 on large+ maps (1 orbit on FourWay).
	constexpr int Max_Chord_Edges(int diagonal, RMGSymmetry::Mode mode)
	{
		if (mode == RMGSymmetry::Mode::FourWay) return(1);
		if (mode == RMGSymmetry::Mode::Rot180) return(diagonal >= 220 ? 2 : 1);
		return(diagonal >= 180 ? 2 : 1);
	}

	// Detour ratio threshold >= 2.2 expressed in exact integer arithmetic (22 / 10 = 11 / 5).
	constexpr int DETOUR_NUM = 11;
	constexpr int DETOUR_DEN = 5;

	constexpr bool Meets_Detour_Ratio(int graph_dist, int direct_dist)
	{
		return(direct_dist > 0 && graph_dist < INT_MAX && (long long)graph_dist * DETOUR_DEN >= (long long)direct_dist * DETOUR_NUM);
	}

	// Anchor classes in the vehicular road graph.
	enum class AnchorKind : unsigned char
	{
		TOWN,		// major town -> WIDE trunk
		HAMLET,		// compact hamlet / village -> NARROW
		BRIDGE,		// bridge head -> WIDE trunk
		COAST,		// coast way end -> NARROW
		HOUSE,		// isolated house -> NARROW
		PORTAL		// map-edge highway portal -> WIDE trunk
	};

	constexpr bool Is_Trunk_Anchor(AnchorKind kind)
	{
		return(kind == AnchorKind::TOWN || kind == AnchorKind::BRIDGE || kind == AnchorKind::PORTAL);
	}

	constexpr RMGRoads::Kind Edge_Road_Kind(AnchorKind a, AnchorKind b)
	{
		return((Is_Trunk_Anchor(a) && Is_Trunk_Anchor(b)) ? RMGRoads::Kind::WIDE : RMGRoads::Kind::NARROW);
	}

	struct Anchor
	{
		int Id = 0;
		AnchorKind Kind = AnchorKind::HAMLET;
		int X = 0;
		int Y = 0;
		int Component = 0;			// reachable land/bridgeable component; < 0 means unreachable
		bool IsCanonical = true;	// lies on the canonical half/quadrant on symmetric maps
		std::array<int, 4> Twins = {-1, -1, -1, -1};	// optional explicit twin anchor index per symmetry copy
	};

	struct PlannedEdge
	{
		int From = -1;
		int To = -1;
		RMGRoads::Kind RoadKind = RMGRoads::Kind::NARROW;
		int DirectDistance = 0;
		bool IsChord = false;
	};

	// Resolves twin indices for symmetric anchors when callers did not pre-populate Twins.
	inline std::vector<std::array<int, 4>> Resolve_Twins(std::vector<Anchor> const & anchors, RMGSymmetry::Mode mode, int center_sum)
	{
		int const n = (int)anchors.size();
		int const copies = RMGSymmetry::Copy_Count(mode);
		std::vector<std::array<int, 4>> twins(n, {-1, -1, -1, -1});
		for (int i = 0; i < n; i++) {
			twins[i][0] = i;
			if (copies <= 1) continue;
			for (int copy = 1; copy < copies; copy++) {
				if (anchors[i].Twins[copy] >= 0 && anchors[i].Twins[copy] < n) {
					twins[i][copy] = anchors[i].Twins[copy];
					continue;
				}
				RMGSymmetry::Point const pt = RMGSymmetry::Transform_Cell({anchors[i].X, anchors[i].Y}, center_sum, mode, copy);
				int best = -1;
				int best_dist = 9;		// up to 8 cells tolerance for centroid shift
				for (int j = 0; j < n; j++) {
					if (anchors[j].Kind != anchors[i].Kind) continue;
					int const d = Manhattan_Distance(pt.X, pt.Y, anchors[j].X, anchors[j].Y);
					if (d < best_dist) {
						best_dist = d;
						best = j;
					}
				}
				twins[i][copy] = best >= 0 ? best : i;
			}
		}
		return(twins);
	}

	// Checks whether candidate chord (u, v) is non-parallel to every existing edge in the graph.
	inline bool Is_Non_Parallel_Chord(std::vector<Anchor> const & anchors, std::vector<std::pair<int, int>> const & existing, int u, int v, int diagonal)
	{
		long long const ux = anchors[u].X;
		long long const uy = anchors[u].Y;
		long long const vx = anchors[v].X;
		long long const vy = anchors[v].Y;
		long long const dx = vx - ux;
		long long const dy = vy - uy;
		long long const len2 = dx * dx + dy * dy;
		if (len2 == 0) return(false);

		int const clearance = std::max(8, diagonal / 20);
		long long const clear2 = (long long)clearance * clearance;
		long long const mx = (ux + vx) / 2;
		long long const my = (uy + vy) / 2;

		for (std::pair<int, int> const & e : existing) {
			int const a = e.first;
			int const b = e.second;
			if ((a == u && b == v) || (a == v && b == u)) return(false);

			// Shared endpoint: forbid nearly collinear departure (angle < ~26 deg -> |cross| * 2 < dot).
			if (a == u || b == u || a == v || b == v) {
				int const shared = (a == u || b == u) ? u : v;
				int const other_cand = (shared == u) ? v : u;
				int const other_exist = (a == shared) ? b : a;
				long long const cx1 = anchors[other_cand].X - anchors[shared].X;
				long long const cy1 = anchors[other_cand].Y - anchors[shared].Y;
				long long const cx2 = anchors[other_exist].X - anchors[shared].X;
				long long const cy2 = anchors[other_exist].Y - anchors[shared].Y;
				long long const dot = cx1 * cx2 + cy1 * cy2;
				long long const cross = std::abs(cx1 * cy2 - cy1 * cx2);
				if (dot > 0 && cross * 2 < dot) return(false);
				continue;
			}

			// Disjoint edge: forbid nearly parallel edge running close beside (u, v).
			long long const ax = anchors[a].X;
			long long const ay = anchors[a].Y;
			long long const bx = anchors[b].X;
			long long const by = anchors[b].Y;
			long long const edx = bx - ax;
			long long const edy = by - ay;
			long long const elen2 = edx * edx + edy * edy;
			if (elen2 == 0) continue;

			long long const dot = std::abs(dx * edx + dy * edy);
			long long const cross = std::abs(dx * edy - dy * edx);
			if (cross * 2 < dot) {
				// Nearly parallel: check squared distance from midpoint (mx, my) to segment (a, b).
				long long const t_num = (mx - ax) * edx + (my - ay) * edy;
				long long px = ax;
				long long py = ay;
				if (t_num >= elen2) {
					px = bx;
					py = by;
				} else if (t_num > 0) {
					px = ax + (t_num * edx) / elen2;
					py = ay + (t_num * edy) / elen2;
				}
				long long const dmx = mx - px;
				long long const dmy = my - py;
				if (dmx * dmx + dmy * dmy < clear2) return(false);
			}
		}
		return(true);
	}

	// Plans a cohesive vehicular road network: Minimum Spanning Tree across reachable anchor components
	// plus 1-2 non-parallel chordal loop edges where graph detour ratio >= 2.2, preserving symmetry on Rot180 / FourWay maps.
	inline std::vector<PlannedEdge> Plan_Network(
		std::vector<Anchor> const & anchors,
		int map_width,
		int map_height,
		RMGSymmetry::Mode mode = RMGSymmetry::Mode::None,
		int center_sum = 0)
	{
		std::vector<PlannedEdge> result;
		int const n = (int)anchors.size();
		if (n < 2) return(result);

		int const diagonal = Map_Diagonal(map_width, map_height);
		int const max_reach = Max_Link_Reach(diagonal);
		int const copies = RMGSymmetry::Copy_Count(mode);
		int const max_chords = Max_Chord_Edges(diagonal, mode);
		std::vector<std::array<int, 4>> const twins = Resolve_Twins(anchors, mode, center_sum);

		// Check whether there are any non-portal anchors in each component so portal-portal links stay low priority.
		std::vector<bool> has_inland(n, false);
		for (int i = 0; i < n; i++) {
			if (anchors[i].Kind == AnchorKind::PORTAL || anchors[i].Component < 0) continue;
			for (int j = 0; j < n; j++) {
				if (anchors[j].Component == anchors[i].Component) has_inland[j] = true;
			}
		}

		struct Candidate
		{
			int U;
			int V;
			int Dist;
			int Weight;
		};
		std::vector<Candidate> candidates;
		for (int u = 0; u < n; u++) {
			if (anchors[u].Component < 0) continue;
			for (int v = u + 1; v < n; v++) {
				if (anchors[v].Component != anchors[u].Component) continue;
				if (copies > 1 && !anchors[u].IsCanonical && !anchors[v].IsCanonical) continue;
				int const dist = Euclidean_Distance(anchors[u].X, anchors[u].Y, anchors[v].X, anchors[v].Y);
				if (dist < 4 || dist > max_reach) continue;
				bool const both_portals = (anchors[u].Kind == AnchorKind::PORTAL && anchors[v].Kind == AnchorKind::PORTAL);
				if (both_portals && has_inland[u]) continue;
				int const penalty = (both_portals ? max_reach : 0)
					+ ((anchors[u].Kind == AnchorKind::HOUSE || anchors[v].Kind == AnchorKind::HOUSE) ? 12 : 0);
				candidates.push_back({u, v, dist, dist + penalty});
			}
		}
		std::stable_sort(candidates.begin(), candidates.end(), [](Candidate const & a, Candidate const & b) {
			if (a.Weight != b.Weight) return(a.Weight < b.Weight);
			if (a.Dist != b.Dist) return(a.Dist < b.Dist);
			if (a.U != b.U) return(a.U < b.U);
			return(a.V < b.V);
		});

		// Union-Find for MST.
		std::vector<int> parent(n);
		for (int i = 0; i < n; i++) parent[i] = i;
		auto find_root = [&](int x) {
			while (parent[x] != x) {
				parent[x] = parent[parent[x]];
				x = parent[x];
			}
			return(x);
		};
		auto unite = [&](int a, int b) {
			a = find_root(a);
			b = find_root(b);
			if (a == b) return(false);
			parent[b] = a;
			return(true);
		};

		std::vector<std::vector<std::pair<int, int>>> adj(n);
		std::vector<std::pair<int, int>> all_edges;
		auto record_edge_orbit = [&](int u, int v, int dist) {
			for (int copy = 0; copy < copies; copy++) {
				int const tu = twins[u][copy];
				int const tv = twins[v][copy];
				if (tu < 0 || tv < 0 || tu == tv) continue;
				int const lo = std::min(tu, tv);
				int const hi = std::max(tu, tv);
				bool exists = false;
				for (std::pair<int, int> const & e : all_edges) {
					if (e.first == lo && e.second == hi) {
						exists = true;
						break;
					}
				}
				if (!exists) {
					all_edges.push_back({lo, hi});
					int const td = Euclidean_Distance(anchors[tu].X, anchors[tu].Y, anchors[tv].X, anchors[tv].Y);
					int const w = std::max(1, td > 0 ? td : dist);
					adj[tu].push_back({tv, w});
					adj[tv].push_back({tu, w});
				}
				unite(tu, tv);
			}
		};

		// Phase 1: Kruskal MST backbone (merging symmetric orbits together).
		for (Candidate const & cand : candidates) {
			if (find_root(cand.U) == find_root(cand.V)) continue;
			if (copies > 1) {
				// Ensure all symmetric twins of this edge remain distinct nodes (or the edge is self-symmetric).
				bool orbit_ok = true;
				for (int copy = 1; copy < copies && orbit_ok; copy++) {
					int const tu = twins[cand.U][copy];
					int const tv = twins[cand.V][copy];
					if (tu < 0 || tv < 0 || tu == tv || anchors[tu].Component != anchors[tv].Component) {
						orbit_ok = false;
					}
				}
				if (!orbit_ok) continue;
			}
			record_edge_orbit(cand.U, cand.V, cand.Dist);
			result.push_back({cand.U, cand.V, Edge_Road_Kind(anchors[cand.U].Kind, anchors[cand.V].Kind), cand.Dist, false});
		}

		// Shortest-path helper over the full graph (including all symmetry copies).
		auto shortest_from = [&](int src) {
			std::vector<int> dist(n, INT_MAX);
			std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> pq;
			dist[src] = 0;
			pq.push({0, src});
			while (!pq.empty()) {
				int const d = pq.top().first;
				int const u = pq.top().second;
				pq.pop();
				if (d > dist[u]) continue;
				for (std::pair<int, int> const & e : adj[u]) {
					if (d + e.second < dist[e.first]) {
						dist[e.first] = d + e.second;
						pq.push({dist[e.first], e.first});
					}
				}
			}
			return(dist);
		};

		// Phase 2: 1..max_chords non-parallel chordal loop edges where graph detour ratio >= 2.2.
		for (int added = 0; added < max_chords; added++) {
			std::vector<std::vector<int>> all_dist(n);
			for (int i = 0; i < n; i++) all_dist[i] = shortest_from(i);

			int best_u = -1;
			int best_v = -1;
			int best_dist = 0;
			long long best_ratio_num = 0;
			long long best_ratio_den = 1;

			for (Candidate const & cand : candidates) {
				if (anchors[cand.U].Kind == AnchorKind::HOUSE || anchors[cand.V].Kind == AnchorKind::HOUSE) continue;
				if (anchors[cand.U].Kind == AnchorKind::PORTAL && anchors[cand.V].Kind == AnchorKind::PORTAL) continue;
				int const gd = all_dist[cand.U][cand.V];
				if (!Meets_Detour_Ratio(gd, cand.Dist)) continue;
				if (!Is_Non_Parallel_Chord(anchors, all_edges, cand.U, cand.V, diagonal)) continue;

				bool orbit_ok = true;
				for (int copy = 1; copy < copies && orbit_ok; copy++) {
					int const tu = twins[cand.U][copy];
					int const tv = twins[cand.V][copy];
					if (tu < 0 || tv < 0 || tu == tv) {
						orbit_ok = false;
						break;
					}
					if (!Is_Non_Parallel_Chord(anchors, all_edges, tu, tv, diagonal)) orbit_ok = false;
				}
				if (!orbit_ok) continue;

				// Prefer highest detour ratio (gd / cand.Dist), breaking ties by shorter direct distance.
				bool const better = (best_u < 0)
					|| ((long long)gd * best_ratio_den > best_ratio_num * cand.Dist)
					|| ((long long)gd * best_ratio_den == best_ratio_num * cand.Dist && cand.Dist < best_dist);
				if (better) {
					best_u = cand.U;
					best_v = cand.V;
					best_dist = cand.Dist;
					best_ratio_num = gd;
					best_ratio_den = cand.Dist;
				}
			}

			if (best_u < 0) break;
			record_edge_orbit(best_u, best_v, best_dist);
			result.push_back({best_u, best_v, Edge_Road_Kind(anchors[best_u].Kind, anchors[best_v].Kind), best_dist, true});
		}

		return(result);
	}


	// ---- What to try when a planned road finds no way ----

	constexpr int RETRY_PLACES = 3;

	/*
	 * The places to try instead for a place whose planned road found no way: the nearest few that belong to the network already.
	 * Nets numbers what is joined so far, InNet tells whether a place's net is one that leads somewhere. The place that was tried
	 * is left out, and so is whatever the place is joined to.
	 */
	inline std::vector<int> Next_Places(std::vector<Anchor> const & anchors, std::vector<int> const & nets, std::vector<bool> const & in_net,
		int place, int tried, int reach, int count = RETRY_PLACES)
	{
		std::vector<std::pair<int, int>> near_places;
		for (int i = 0; i < (int)anchors.size(); i++) {
			if (i == place || i == tried || nets[i] == nets[place] || !in_net[i]) continue;
			if (anchors[i].Component < 0 || anchors[i].Component != anchors[place].Component) continue;
			int const away = Euclidean_Distance(anchors[place].X, anchors[place].Y, anchors[i].X, anchors[i].Y);
			if (away <= reach) near_places.push_back({away, i});
		}
		std::sort(near_places.begin(), near_places.end());
		std::vector<int> chosen;
		for (int i = 0; i < (int)near_places.size() && i < count; i++) {
			chosen.push_back(near_places[i].second);
		}
		return(chosen);
	}


	// ---- DRSLPE (Set 23) Dirt-Road Slope Helpers ----

	// Maps standard 1-level cardinal RampType (1=WEST, 2=NORTH, 3=EAST, 4=SOUTH) and variant (0..1)
	// to the 0..7 piece index inside DirtRoadSlopes (Set 23). Returns -1 for non-cardinal ramps.
	constexpr int Dirt_Slope_Index(int ramp_type, int variant = 0)
	{
		if (ramp_type < 1 || ramp_type > 4) return(-1);
		return((ramp_type - 1) * 2 + (variant & 1));
	}

	// Does a cardinal DirtRoadSlopes tile run along X (1x2: RAMP_WEST=1, RAMP_EAST=3) or along Y (2x1: RAMP_NORTH=2, RAMP_SOUTH=4)?
	constexpr bool Dirt_Slope_Is_Along_X(int ramp_type)
	{
		return(ramp_type == 1 || ramp_type == 3);
	}

	// Rotates a DirtRoadSlopes piece index (0..7) for a symmetric map copy (0..3).
	constexpr int Turned_Dirt_Slope_Index(int slope_idx, int copy)
	{
		if (slope_idx < 0 || slope_idx >= 8) return(-1);
		int const ramp = slope_idx / 2 + 1;			// 1=W, 2=N, 3=E, 4=S
		int const variant = slope_idx & 1;
		int const high_side = ramp & 3;				// 1->E(1), 2->S(2), 3->W(3), 4->N(0)
		int const turned_high = RMGRoads::Turned(high_side, copy);
		int const turned_ramp = (turned_high == 0) ? 4 : turned_high;
		return((turned_ramp - 1) * 2 + variant);
	}


	// ---- Pure-Logic Vehicular Dead-End Detection, Stitch Candidate & Stub Pruning ----

	// Vehicular road systems targeted by dead-end stitch & prune. Footpaths (105), walk paths (200-204),
	// farm tracks (168), and harbour quays (170) are NEVER represented here and are never pruned.
	enum class RoadSystem : unsigned char
	{
		NONE = 0,
		WIDE = 1,		// Set 103 NRD2
		NARROW = 2,		// Set 104 NRD1
		DIRT = 3		// Legacy DirtRoads (Sets 19-21, 23)
	};

	struct RoadNode
	{
		int X = 0;
		int Y = 0;
		RoadSystem System = RoadSystem::NONE;
		unsigned OpenSides = 0;
		bool IsTerminalAnchor = false;		// map edge, building/hamlet, bridge, tunnel mouth, coast way, cross-system junction
		bool CanPrune = true;				// false for non-vehicular or protected pieces
		std::vector<int> Neighbors;
	};

	constexpr int STITCH_MIN_DIST = 3;
	constexpr int STITCH_MAX_DIST = 16;
	constexpr int STITCH_EDGE_MAX_DIST = 20;
	constexpr int STITCH_SELF_HOPS = 6;

	// Returns indices of all unanchored degree <= 1 vehicular road dead ends.
	inline std::vector<int> Find_Dead_Ends(std::vector<RoadNode> const & nodes)
	{
		std::vector<int> ends;
		for (int i = 0; i < (int)nodes.size(); i++) {
			RoadNode const & node = nodes[i];
			if (node.System == RoadSystem::NONE || !node.CanPrune || node.IsTerminalAnchor) continue;
			if ((int)node.Neighbors.size() <= 1) ends.push_back(i);
		}
		return(ends);
	}

	struct StitchChoice
	{
		enum class Mode : unsigned char { NONE, TO_ROAD, TO_EDGE };
		Mode Kind = Mode::NONE;
		int TargetNode = -1;
		int Distance = 0;
	};

	// Finds the nearest valid stitch target for dead-end node `end_idx`:
	// prefers another same-system road node in [min_dist, max_dist] not within `self_hops` graph hops,
	// otherwise selects map edge if `edge_dist <= max_edge_dist`.
	inline StitchChoice Find_Stitch_Target(
		std::vector<RoadNode> const & nodes,
		int end_idx,
		int edge_dist,
		int min_dist = STITCH_MIN_DIST,
		int max_dist = STITCH_MAX_DIST,
		int max_edge_dist = STITCH_EDGE_MAX_DIST,
		int self_hops = STITCH_SELF_HOPS)
	{
		StitchChoice choice;
		if (end_idx < 0 || end_idx >= (int)nodes.size()) return(choice);
		RoadNode const & src = nodes[end_idx];
		if (src.System == RoadSystem::NONE || src.IsTerminalAnchor) return(choice);

		// Mark nodes within `self_hops` along the same road chain so a stub does not stitch into its own neck.
		std::vector<int> hops(nodes.size(), -1);
		std::queue<int> q;
		hops[end_idx] = 0;
		q.push(end_idx);
		while (!q.empty()) {
			int const cur = q.front();
			q.pop();
			if (hops[cur] >= self_hops) continue;
			for (int nb : nodes[cur].Neighbors) {
				if (nb >= 0 && nb < (int)nodes.size() && hops[nb] < 0) {
					hops[nb] = hops[cur] + 1;
					q.push(nb);
				}
			}
		}

		int best_node = -1;
		int best_dist = INT_MAX;
		for (int i = 0; i < (int)nodes.size(); i++) {
			if (i == end_idx || hops[i] >= 0) continue;
			if (nodes[i].System != src.System) continue;
			int const d = Manhattan_Distance(src.X, src.Y, nodes[i].X, nodes[i].Y);
			if (d < min_dist || d > max_dist) continue;
			if (d < best_dist) {
				best_dist = d;
				best_node = i;
			}
		}

		if (best_node >= 0) {
			choice.Kind = StitchChoice::Mode::TO_ROAD;
			choice.TargetNode = best_node;
			choice.Distance = best_dist;
			return(choice);
		}

		if (edge_dist >= 0 && edge_dist <= max_edge_dist) {
			choice.Kind = StitchChoice::Mode::TO_EDGE;
			choice.Distance = edge_dist;
		}
		return(choice);
	}

	// Iteratively peels unanchored degree <= 1 vehicular stubs back to their last degree >= 2 junction
	// (or terminal anchor). Returns a boolean mask of nodes to prune.
	inline std::vector<bool> Compute_Prune_Set(std::vector<RoadNode> const & nodes)
	{
		int const n = (int)nodes.size();
		std::vector<bool> pruned(n, false);
		std::vector<int> degree(n, 0);
		std::queue<int> q;

		for (int i = 0; i < n; i++) {
			degree[i] = (int)nodes[i].Neighbors.size();
			if (nodes[i].System != RoadSystem::NONE && nodes[i].CanPrune && !nodes[i].IsTerminalAnchor && degree[i] <= 1) {
				q.push(i);
			}
		}

		while (!q.empty()) {
			int const u = q.front();
			q.pop();
			if (pruned[u]) continue;
			RoadNode const & node = nodes[u];
			if (node.System == RoadSystem::NONE || !node.CanPrune || node.IsTerminalAnchor || degree[u] > 1) continue;

			pruned[u] = true;
			for (int nb : node.Neighbors) {
				if (nb < 0 || nb >= n || pruned[nb]) continue;
				degree[nb]--;
				if (degree[nb] <= 1 && nodes[nb].System != RoadSystem::NONE && nodes[nb].CanPrune && !nodes[nb].IsTerminalAnchor) {
					q.push(nb);
				}
			}
		}

		return(pruned);
	}
}
