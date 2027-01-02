/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "elevrail.h"
#include "halfcliff.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * Pure-integer, SimLint-clean 3D (Cell, Layer) railway track graph and gauge
 * classifier shared by GroundRail (visual twin-rail vs monorail trough) and
 * RailTraffic (autonomous corridor discovery, X-crossings, switches, tunnels).
 *
 * Zero engine globals, zero floats, zero wallclock, zero CRT rand, zero
 * pointer-keyed containers.
 */
namespace RailNetwork {

constexpr int HEADING_COUNT = 8;
constexpr int DX[HEADING_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 };
constexpr int DY[HEADING_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };

enum class Layer : std::uint8_t {
	Ground = 0,		// +0 levels above cell ground (TRACKS01..16, MonorailSlopes, ground tunnels)
	Half = 1,		// +2 levels (ERAILH, ERAILR ground->half steps 0..3, half-cliff tunnels)
	Max = 2			// +4 levels (ERAILM, ERAILR half->max steps 4..7, NarrowHigh/TrainBridgeSet, max tunnels)
};

constexpr int LAYER_COUNT = 3;

enum class Gauge : std::uint8_t {
	None = 0,
	TwinRail = 1,	// Conventional JR twin-rail (JPRAIL look, JP* consists)
	Monorail = 2	// Tokyo elevated monorail / Shinkansen (trough/ERAIL* look, TK* consists)
};

// Primary track node flags (low 5 bits match legacy RailTraffic::CELL_* flags).
constexpr std::uint8_t NODE_RAIL        = 1u << 0;
constexpr std::uint8_t NODE_BRIDGE_DECK = 1u << 1;
constexpr std::uint8_t NODE_PLAYABLE    = 1u << 2;
constexpr std::uint8_t NODE_ROAD_ADJ    = 1u << 3;
constexpr std::uint8_t NODE_STRAIGHT    = 1u << 4;
constexpr std::uint8_t NODE_X_CROSSING  = 1u << 5;
constexpr std::uint8_t NODE_Y_SWITCH    = 1u << 6;
constexpr std::uint8_t NODE_BUFFER_STOP = 1u << 7;

// Auxiliary classification / 3D elevation metadata flags.
constexpr std::uint8_t AUX_NONE          = 0u;
constexpr std::uint8_t AUX_MONORAIL_SEED = 1u << 0;	// ERAIL* or monorail-only tunnel (Sets 215..220; NEVER Style D 221..222)
constexpr std::uint8_t AUX_HAS_HEIGHT    = 1u << 1;	// WorldHeight is populated from terrain + deck levels
constexpr std::uint8_t AUX_RAMP          = 1u << 2;	// ERAILR or MonorailSlopes transition cell
constexpr std::uint8_t AUX_TUNNEL_MOUTH  = 1u << 3;	// Confirmed rail tunnel mouth

constexpr int Wrap_Heading(int h)
{
	return(((h % HEADING_COUNT) + HEADING_COUNT) % HEADING_COUNT);
}

constexpr int Opposite_Heading(int h)
{
	return(Wrap_Heading(h + 4));
}

constexpr int Turn_Delta(int from_h, int to_h)
{
	int d = Wrap_Heading(to_h) - Wrap_Heading(from_h);
	if (d > 4) d -= 8;
	if (d < -4) d += 8;
	return(d);
}

constexpr int Heading_Between_Coords(int fx, int fy, int tx, int ty)
{
	int const dx = tx > fx ? 1 : (tx < fx ? -1 : 0);
	int const dy = ty > fy ? 1 : (ty < fy ? -1 : 0);
	for (int h = 0; h < HEADING_COUNT; ++h) {
		if (DX[h] == dx && DY[h] == dy) {
			return(h);
		}
	}
	return(0);
}

/// Exact 2-bit allowed-direction mask for MonorailSlopes (Tslope01..04, N-05):
///   ramp 0 (RAMP_WEST)  / ramp 2 (RAMP_EAST)  -> EW (E=2, W=6)
///   ramp 1 (RAMP_NORTH) / ramp 3 (RAMP_SOUTH) -> NS (N=0, S=4)
constexpr std::uint8_t Monorail_Slope_Allowed_Dirs(int ramp_offset)
{
	switch (ramp_offset) {
		case 0:
		case 2:
			return(static_cast<std::uint8_t>((1u << 2) | (1u << 6)));	// E <-> W
		case 1:
		case 3:
			return(static_cast<std::uint8_t>((1u << 0) | (1u << 4)));	// N <-> S
		default:
			return(0u);
	}
}

/// Exact 8-heading edge mask for ground TRACKS01..16 overlays (1-based piece index).
constexpr std::uint8_t Ground_Track_Allowed_Dirs(int piece)
{
	auto bit = [](int h) -> std::uint8_t { return(static_cast<std::uint8_t>(1u << (h & 7))); };
	switch (piece) {
		case 1:  return(static_cast<std::uint8_t>(bit(3) | bit(7)));	// NW <-> SE
		case 2:  return(static_cast<std::uint8_t>(bit(1) | bit(5)));	// NE <-> SW
		case 3:  return(static_cast<std::uint8_t>(bit(0) | bit(4)));	// N  <-> S
		case 4:  return(static_cast<std::uint8_t>(bit(2) | bit(6)));	// E  <-> W
		case 5:  return(static_cast<std::uint8_t>(bit(0) | bit(3)));	// N  <-> SE
		case 6:  return(static_cast<std::uint8_t>(bit(3) | bit(6)));	// SE <-> W
		case 7:  return(static_cast<std::uint8_t>(bit(2) | bit(7)));	// E  <-> NW
		case 8:  return(static_cast<std::uint8_t>(bit(4) | bit(7)));	// S  <-> NW
		case 9:  return(static_cast<std::uint8_t>(bit(0) | bit(5)));	// N  <-> SW
		case 10: return(static_cast<std::uint8_t>(bit(2) | bit(5)));	// E  <-> SW
		case 11: return(static_cast<std::uint8_t>(bit(1) | bit(6)));	// NE <-> W
		case 12: return(static_cast<std::uint8_t>(bit(1) | bit(4)));	// NE <-> S
		case 13: return(static_cast<std::uint8_t>(bit(0) | bit(2) | bit(4) | bit(6)));	// '+' EW x NS
		case 14: return(static_cast<std::uint8_t>(bit(1) | bit(3) | bit(5) | bit(7)));	// 'x' diag x diag
		case 15:
		case 16: return(0xFFu);											// Mixed X-crossing
		default: return(0u);
	}
}

/// True ONLY for monorail-only tunnel sets RTUNA..C / HRTUNA..C (Sets 215..220).
/// Explicitly FALSE for Style D TKTUND / HKTUND (Sets 221..222, N-04), which carry
/// JR twin-rail unless actually linked to an ERAIL* line via edge-masked adjacency.
constexpr bool Is_Monorail_Only_Tunnel_Further(int further)
{
	return(further >= HalfCliff::FURTHER_ERAIL_TUNA_MAX
		&& further <= HalfCliff::FURTHER_ERAIL_TUNC_HALF);
}

/// Discrete 3D track layer for an elevated rail overlay.
constexpr Layer Layer_For_ElevRail(OverlayType ov, unsigned char data)
{
	if (ov == OVERLAY_ELEVRAIL_HALF) {
		return(Layer::Half);
	}
	if (ov == OVERLAY_ELEVRAIL_MAX) {
		return(Layer::Max);
	}
	if (ov == OVERLAY_ELEVRAIL_RAMP) {
		return(ElevRail::Ramp_Step(data) < 4 ? Layer::Half : Layer::Max);
	}
	return(Layer::Ground);
}

struct NodeCoord {
	int X = 0;
	int Y = 0;
	Layer ZLayer = Layer::Ground;

	constexpr bool operator==(NodeCoord const & other) const = default;
	constexpr bool operator!=(NodeCoord const & other) const = default;
};

struct TunnelLink {
	NodeCoord Enter;
	NodeCoord Exit;
};

struct Graph3D {
	int Width = 0;
	int Height = 0;
	std::vector<std::uint8_t> Flags;
	std::vector<std::uint8_t> AuxFlags;
	std::vector<std::uint8_t> AllowedDirs;
	std::vector<std::int16_t> WorldHeight;
	std::vector<TunnelLink> Tunnels;

	void Resize(int width, int height)
	{
		Width = width > 0 ? width : 0;
		Height = height > 0 ? height : 0;
		std::size_t const plane = static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height);
		std::size_t const total = plane * static_cast<std::size_t>(LAYER_COUNT);
		Flags.assign(total, 0u);
		AuxFlags.assign(total, AUX_NONE);
		AllowedDirs.assign(total, 0xFFu);
		WorldHeight.assign(total, 0);
		Tunnels.clear();
	}

	std::size_t Plane_Size(void) const
	{
		return(static_cast<std::size_t>(Width) * static_cast<std::size_t>(Height));
	}

	std::size_t Total_Nodes(void) const
	{
		return(Plane_Size() * static_cast<std::size_t>(LAYER_COUNT));
	}

	bool In_Bounds(int x, int y) const
	{
		return(x >= 0 && y >= 0 && x < Width && y < Height);
	}

	std::size_t Index(int x, int y, Layer layer = Layer::Ground) const
	{
		std::size_t const l = static_cast<std::size_t>(layer);
		return((l * static_cast<std::size_t>(Height) + static_cast<std::size_t>(y)) * static_cast<std::size_t>(Width)
			+ static_cast<std::size_t>(x));
	}

	NodeCoord Unpack(int node_id) const
	{
		if (Width <= 0 || Height <= 0 || node_id < 0) {
			return {};
		}
		std::size_t const plane = Plane_Size();
		std::size_t const uid = static_cast<std::size_t>(node_id);
		std::size_t const layer_i = uid / plane;
		std::size_t const rem = uid % plane;
		return {
			static_cast<int>(rem % static_cast<std::size_t>(Width)),
			static_cast<int>(rem / static_cast<std::size_t>(Width)),
			static_cast<Layer>(layer_i < static_cast<std::size_t>(LAYER_COUNT) ? layer_i : 0u)
		};
	}

	bool Is_Rail(int x, int y, Layer layer = Layer::Ground) const
	{
		if (!In_Bounds(x, y)) return(false);
		std::uint8_t const f = Flags[Index(x, y, layer)];
		return((f & (NODE_RAIL | NODE_BRIDGE_DECK)) != 0u);
	}

	bool Has_Any_Rail_At(int x, int y) const
	{
		if (!In_Bounds(x, y)) return(false);
		return(Is_Rail(x, y, Layer::Ground) || Is_Rail(x, y, Layer::Half) || Is_Rail(x, y, Layer::Max));
	}

	void Set_Playable(int x, int y)
	{
		if (!In_Bounds(x, y)) return;
		for (int l = 0; l < LAYER_COUNT; ++l) {
			Flags[Index(x, y, static_cast<Layer>(l))] |= NODE_PLAYABLE;
		}
	}

	void Set_Node(
		int x,
		int y,
		Layer layer,
		std::uint8_t flags,
		std::uint8_t allowed_dirs = 0xFFu,
		std::int16_t world_height = 0,
		bool has_height = false,
		std::uint8_t aux_flags = AUX_NONE)
	{
		if (!In_Bounds(x, y)) return;
		std::size_t const idx = Index(x, y, layer);
		Flags[idx] |= flags;
		AuxFlags[idx] |= aux_flags;
		if (has_height) {
			AuxFlags[idx] |= AUX_HAS_HEIGHT;
			WorldHeight[idx] = world_height;
		}
		if (allowed_dirs != 0xFFu) {
			if (AllowedDirs[idx] == 0xFFu) {
				AllowedDirs[idx] = allowed_dirs;
			} else {
				AllowedDirs[idx] |= allowed_dirs;
			}
		}
	}

	/// True when two neighboring nodes (u -> v along heading h) form a legal 3D rail connection.
	bool Can_Connect(int x, int y, Layer lu, int nx, int ny, Layer lv, int heading) const
	{
		if (!Is_Rail(x, y, lu) || !Is_Rail(nx, ny, lv)) {
			return(false);
		}
		std::size_t const u = Index(x, y, lu);
		std::size_t const v = Index(nx, ny, lv);
		std::uint8_t const mask_u = AllowedDirs[u];
		std::uint8_t const mask_v = AllowedDirs[v];
		int const opp = Opposite_Heading(heading);
		if ((mask_u & static_cast<std::uint8_t>(1u << heading)) == 0u) return(false);
		if ((mask_v & static_cast<std::uint8_t>(1u << opp)) == 0u) return(false);

		bool const u_has_h = (AuxFlags[u] & AUX_HAS_HEIGHT) != 0u;
		bool const v_has_h = (AuxFlags[v] & AUX_HAS_HEIGHT) != 0u;
		if (u_has_h && v_has_h) {
			if (!ElevRail::Can_Train_Step_Height(static_cast<int>(WorldHeight[u]), static_cast<int>(WorldHeight[v]))) {
				return(false);
			}
		} else if (lu != lv) {
			// Without explicit terrain heights, cross-layer transitions only happen via explicit ramp nodes.
			bool const either_ramp = ((AuxFlags[u] | AuxFlags[v]) & AUX_RAMP) != 0u;
			int const ldiff = static_cast<int>(lu) - static_cast<int>(lv);
			if (!either_ramp || ldiff < -1 || ldiff > 1) {
				return(false);
			}
		}

		// Prevent spurious diagonal shortcuts across 90-degree cardinal bends on unconstrained cells.
		if ((heading & 1) != 0 && mask_u == 0xFFu && mask_v == 0xFFu && lu == lv) {
			if (Is_Rail(x + DX[heading], y, lu) || Is_Rail(x, y + DY[heading], lu)) {
				return(false);
			}
		}
		return(true);
	}
};

/// Builds deterministic sorted 3D adjacency lists across all (Cell, Layer) nodes + confirmed rail tunnels.
inline void Build_Adjacency(Graph3D const & graph, std::vector<std::vector<int>> & out_adj)
{
	std::size_t const total = graph.Total_Nodes();
	out_adj.assign(total, {});
	if (total == 0u) {
		return;
	}

	auto add_edge = [&](int u, int v) {
		if (u == v) return;
		auto & au = out_adj[static_cast<std::size_t>(u)];
		if (std::find(au.begin(), au.end(), v) == au.end()) {
			au.push_back(v);
		}
		auto & av = out_adj[static_cast<std::size_t>(v)];
		if (std::find(av.begin(), av.end(), u) == av.end()) {
			av.push_back(u);
		}
	};

	for (int l = 0; l < LAYER_COUNT; ++l) {
		Layer const lu = static_cast<Layer>(l);
		for (int y = 0; y < graph.Height; ++y) {
			for (int x = 0; x < graph.Width; ++x) {
				if (!graph.Is_Rail(x, y, lu)) continue;
				std::size_t const u = graph.Index(x, y, lu);
				std::uint8_t const mask_u = graph.AllowedDirs[u];
				for (int h = 0; h < HEADING_COUNT; ++h) {
					if ((mask_u & static_cast<std::uint8_t>(1u << h)) == 0u) continue;
					int const nx = x + DX[h];
					int const ny = y + DY[h];
					if (!graph.In_Bounds(nx, ny)) continue;
					for (int nl = 0; nl < LAYER_COUNT; ++nl) {
						Layer const lv = static_cast<Layer>(nl);
						if (!graph.Can_Connect(x, y, lu, nx, ny, lv, h)) continue;
						std::size_t const v = graph.Index(nx, ny, lv);
						add_edge(static_cast<int>(u), static_cast<int>(v));
					}
				}
			}
		}
	}

	for (TunnelLink const & tl : graph.Tunnels) {
		if (graph.Is_Rail(tl.Enter.X, tl.Enter.Y, tl.Enter.ZLayer)
			&& graph.Is_Rail(tl.Exit.X, tl.Exit.Y, tl.Exit.ZLayer)) {
			add_edge(
				static_cast<int>(graph.Index(tl.Enter.X, tl.Enter.Y, tl.Enter.ZLayer)),
				static_cast<int>(graph.Index(tl.Exit.X, tl.Exit.Y, tl.Exit.ZLayer)));
		}
	}

	for (auto & list : out_adj) {
		std::sort(list.begin(), list.end());
	}
}

/// Edge-masked 3D gauge classification (N-04, R-09):
/// Seeds Gauge::Monorail ONLY from AUX_MONORAIL_SEED nodes (ERAIL* and monorail-only
/// tunnels RTUNA..C / HRTUNA..C, Sets 215..220) and propagates strictly along valid
/// edge-masked 3D adjacency + rail tunnel links. Every other rail node stays TwinRail.
inline void Classify_Gauges(
	Graph3D const & graph,
	std::vector<std::vector<int>> const & adj,
	std::vector<Gauge> & out_gauges)
{
	std::size_t const total = graph.Total_Nodes();
	out_gauges.assign(total, Gauge::None);
	if (total == 0u || adj.size() != total) {
		return;
	}

	std::vector<int> open;
	for (std::size_t u = 0; u < total; ++u) {
		if ((graph.Flags[u] & (NODE_RAIL | NODE_BRIDGE_DECK)) == 0u) {
			continue;
		}
		if ((graph.AuxFlags[u] & AUX_MONORAIL_SEED) != 0u) {
			out_gauges[u] = Gauge::Monorail;
			open.push_back(static_cast<int>(u));
		} else {
			out_gauges[u] = Gauge::TwinRail;
		}
	}

	// Deterministic BFS/DFS propagation strictly across valid edge-masked 3D connections.
	std::size_t head = 0u;
	while (head < open.size()) {
		int const u = open[head++];
		for (int v : adj[static_cast<std::size_t>(u)]) {
			if (out_gauges[static_cast<std::size_t>(v)] == Gauge::TwinRail) {
				out_gauges[static_cast<std::size_t>(v)] = Gauge::Monorail;
				open.push_back(v);
			}
		}
	}
}

/// Convenience wrapper that builds 3D adjacency and classifies every node's gauge in one call.
inline void Build_And_Classify(
	Graph3D const & graph,
	std::vector<std::vector<int>> & out_adj,
	std::vector<Gauge> & out_gauges)
{
	Build_Adjacency(graph, out_adj);
	Classify_Gauges(graph, out_adj, out_gauges);
}

} // namespace RailNetwork
