/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "overlay.hh"

#include <algorithm>
#include <cstdlib>

/*
 * Shared pure-logic helpers for 3-lane (LOBRDG01..28, E1..4), 2-lane wood (NLOBRDG01..28,
 * NLOBRDGE1..4) and 1-lane wood (OLOBRDG01..28, OLOBRDGE1..4) low bridge indexing,
 * damage/repair transitions, and crossing geometry. Consumed directly by map.cpp, mapgen.cpp, and tests/narrowbridge.
 */
namespace LowBridge {

struct Coord {
	int X;
	int Y;
};

struct Box {
	int X;
	int Y;
	int Width;
	int Height;
};

/// Returns the transverse lane offsets (from anchor cell) for a span of the family.
inline void Lane_Offsets(LowBridgeFamily family, bool ew, int & out_count, int out_dx[3], int out_dy[3])
{
	int const cx = ew ? 0 : 1;
	int const cy = ew ? 1 : 0;
	if (family == LowBridgeFamily::Single) {
		out_count = 1;
		out_dx[0] = out_dx[1] = out_dx[2] = 0;
		out_dy[0] = out_dy[1] = out_dy[2] = 0;
	} else if (family == LowBridgeFamily::Narrow) {
		out_count = 2;
		out_dx[0] = 0;  out_dy[0] = 0;
		out_dx[1] = cx; out_dy[1] = cy;
		out_dx[2] = 0;  out_dy[2] = 0;
	} else {
		out_count = 3;
		out_dx[0] = 0;   out_dy[0] = 0;
		out_dx[1] = -cx; out_dy[1] = -cy;
		out_dx[2] = cx;  out_dy[2] = cy;
	}
}

/// Checks whether a cell's overlay belongs to the same bridge family and orientation (EW vs NS).
inline bool Same_Span_Overlay(OverlayType otype, LowBridgeFamily family, bool ew)
{
	return(Overlay_Is_Any_Low_Bridge(otype) &&
		Low_Bridge_Family(otype) == family &&
		(ew ? Low_Bridge_Is_EW(otype) : Low_Bridge_Is_NS(otype)));
}

/// Resolves the canonical span anchor (center lane for 3-lane wide, lane 0 for the 2-lane and 1-lane families).
template <typename ProbeFn>
inline Coord Anchor_Cell(int x, int y, LowBridgeFamily family, bool ew, ProbeFn && get_ov_data)
{
	int const cx = ew ? 0 : 1;
	int const cy = ew ? 1 : 0;
	auto same_at = [&](int px, int py) -> bool {
		unsigned char dummy = 0;
		OverlayType const ov = get_ov_data(px, py, dummy);
		return(Same_Span_Overlay(ov, family, ew));
	};

	// A 1-lane piece is its own anchor: whatever stands beside it is another bridge.
	if (family == LowBridgeFamily::Single) {
		return(Coord{x, y});
	}
	if (family == LowBridgeFamily::Narrow) {
		unsigned char data = 0;
		(void)get_ov_data(x, y, data);
		if (data == 0 && same_at(x + cx, y + cy)) {
			return(Coord{x, y});
		}
		if (data == 1 && same_at(x - cx, y - cy)) {
			return(Coord{x - cx, y - cy});
		}
		if (!same_at(x - cx, y - cy)) {
			return(Coord{x, y});
		}
		return(Coord{x - cx, y - cy});
	}

	if (!same_at(x - cx, y - cy)) {
		return(Coord{x + cx, y + cy});
	}
	if (!same_at(x - 2 * cx, y - 2 * cy)) {
		return(Coord{x, y});
	}
	return(Coord{x - cx, y - cy});
}

/// Computes the 4-bit longitudinal neighbor mask from adjacent same-family piece indices (0 if none).
inline int Neighbor_Mask(int pid_neg, int pid_pos, bool ew)
{
	int index = 0;
	if (ew) {
		// East (+X) neighbor -> bits 0..1; West (-X) neighbor -> bits 2..3
		switch (pid_pos) {
			case 5: case 7: case 9: case 20:
				index |= 1;
				break;
			case 8: case 27:
				index |= 2;
				break;
			default:
				break;
		}
		switch (pid_neg) {
			case 6: case 7: case 8: case 22:
				index |= 4;
				break;
			case 9: case 27:
				index |= 8;
				break;
			default:
				break;
		}
	} else {
		// North (-Y) neighbor -> bits 0..1; South (+Y) neighbor -> bits 2..3
		switch (pid_neg) {
			case 14: case 16: case 18: case 24:
				index |= 1;
				break;
			case 17: case 28:
				index |= 2;
				break;
			default:
				break;
		}
		switch (pid_pos) {
			case 15: case 16: case 17: case 26:
				index |= 4;
				break;
			case 18: case 28:
				index |= 8;
				break;
			default:
				break;
		}
	}
	return(index);
}

/// Maps current piece index (1..28) and 4-bit neighbor mask to the resulting adjacent piece index (or 0 if unchanged).
inline int Damage_Piece_Next(int cur_pid, int mask, bool ew)
{
	if (mask <= 0 || cur_pid <= 0) {
		return(0);
	}
	int const first_abut = ew ? 19 : 23;
	if (cur_pid >= first_abut) {
		if (cur_pid == (ew ? 19 : 23)) {
			return(ew ? 20 : 24);
		}
		if (cur_pid == (ew ? 21 : 25)) {
			return(ew ? 22 : 26);
		}
		return(0);
	}
	static int const _ew_lookup[16] = {0, 6, 9, 0, 5, 7, 9, 0, 8, 8, 27, 0, 0, 0, 0, 0};
	static int const _ns_lookup[16] = {0, 15, 18, 0, 14, 16, 18, 0, 17, 17, 28, 0, 0, 0, 0, 0};
	int const next_pid = ew ? _ew_lookup[mask] : _ns_lookup[mask];
	return((next_pid == cur_pid) ? 0 : next_pid);
}

/// Computes span damage state transition for a hit piece (returns false if hit piece does not degrade further).
/// out_neighbor_mode bitmask: 1 = update negative step neighbor (-X or -Y), 2 = update positive step neighbor (+X or +Y).
inline bool Span_Damage_Next(int cur_pid, bool ew, int & out_new_pid, int & out_neighbor_mode, bool & out_destroyed)
{
	int const abut_a_in = ew ? 19 : 23;
	int const abut_a_dm = ew ? 20 : 24;
	int const abut_b_in = ew ? 21 : 25;
	int const abut_b_dm = ew ? 22 : 26;
	int const mid_dm = ew ? 7 : 16;
	int const mid_end = ew ? 10 : 19;
	int const gap_idx = ew ? 27 : 28;

	out_destroyed = false;
	if (cur_pid == abut_a_in) {
		out_new_pid = abut_a_dm;
		out_neighbor_mode = ew ? 1 : 2;
		return(true);
	}
	if (cur_pid == abut_b_in) {
		out_new_pid = abut_b_dm;
		out_neighbor_mode = ew ? 2 : 1;
		return(true);
	}
	if (cur_pid >= (ew ? 1 : 10) && cur_pid < mid_dm) {
		out_new_pid = mid_dm;
		out_neighbor_mode = 3;
		return(true);
	}
	if (cur_pid >= mid_dm && cur_pid < mid_end) {
		out_new_pid = gap_idx;
		out_neighbor_mode = 3;
		out_destroyed = true;
		return(true);
	}
	return(false);
}

/// Computes repaired piece index (1..28) given current piece index and random variant [0..3].
inline int Repair_Piece_Next(int cur_pid, bool ew, int variant_0_to_3)
{
	int const v = variant_0_to_3 & 0x03;
	if (ew) {
		switch (cur_pid) {
			case 19: case 20: return(19);
			case 21: case 22: return(21);
			case 5: case 6: case 7: case 8: case 9: case 27:
				return(1 + v);
			default:
				return(cur_pid);
		}
	} else {
		switch (cur_pid) {
			case 23: case 24: return(23);
			case 25: case 26: return(25);
			case 14: case 15: case 16: case 17: case 18: case 28:
				return(10 + v);
			default:
				return(cur_pid);
		}
	}
}

/// Checks if a CABHUT repair cell's 5x5 neighborhood sees a damaged/destroyed low bridge span (piece 27 or 28).
template <typename InBoundsFn, typename GetOverlayFn>
inline bool Can_Repair_Low_From_Hut(int hut_x, int hut_y, InBoundsFn && in_bounds, GetOverlayFn && get_overlay)
{
	int found_x = 0;
	int found_y = 0;
	OverlayType found_ov = OVERLAY_NONE;
	bool found = false;

	for (int dy = -2; dy <= 2; dy++) {
		for (int dx = -2; dx <= 2; dx++) {
			int const px = hut_x + dx;
			int const py = hut_y + dy;
			if (!in_bounds(px, py)) {
				continue;
			}
			OverlayType const ov = get_overlay(px, py);
			if (Overlay_Is_Any_Low_Bridge(ov)) {
				found = true;
				found_x = px;
				found_y = py;
				found_ov = ov;
			}
		}
	}
	if (!found) {
		return(false);
	}

	LowBridgeFamily const family = Low_Bridge_Family(found_ov);
	bool const ew = Low_Bridge_Is_EW(found_ov);
	if (!ew && !Low_Bridge_Is_NS(found_ov)) {
		return(false);
	}

	int const sx = ew ? 1 : 0;
	int const sy = ew ? 0 : 1;
	for (int dir = -1; dir <= 1; dir += 2) {
		int wx = found_x;
		int wy = found_y;
		while (in_bounds(wx, wy)) {
			OverlayType const ov = get_overlay(wx, wy);
			if (!Same_Span_Overlay(ov, family, ew)) {
				break;
			}
			int const pid = Low_Bridge_Piece_Index(ov);
			if (pid == 27 || pid == 28) {
				return(true);
			}
			wx += dir * sx;
			wy += dir * sy;
		}
	}
	return(false);
}

/// Evaluates whether a crossing of `lanes` cells across (2 for NLOBRDG, 1 for OLOBRDG) fits starting
/// at (start_x, start_y) in cardinal direction (dir_x, dir_y),
/// returning lead shore cells before water, water gap count, bridge box, horizontal flag, and CABHUT search boxes.
template <typename InBoundsFn, typename CellInfoFn>
inline bool Plan_Narrow_Crossing(
	int start_x,
	int start_y,
	int dir_x,
	int dir_y,
	int lanes,
	InBoundsFn && in_bounds,
	CellInfoFn && cell_info,
	int & out_lead_clear,
	int & out_water_len,
	Box & out_bridge,
	bool & out_horizontal,
	Box & out_hut_near,
	Box & out_hut_far)
{
	// Must be strictly orthogonal cardinal unit step.
	if (lanes < 1 || lanes > 2 || (std::abs(dir_x) + std::abs(dir_y)) != 1 || !in_bounds(start_x, start_y)) {
		return(false);
	}
	bool const horizontal = (dir_x != 0);
	// Step to the far lane: none for a 1-lane crossing, which probes its only lane twice.
	int const cx = horizontal ? 0 : lanes - 1;
	int const cy = horizontal ? lanes - 1 : 0;

	auto probe_clear_flat = [&](int px, int py, int req_h, bool & is_clear, bool & is_water, bool & blocked) {
		is_clear = false;
		is_water = false;
		blocked = true;
		if (!in_bounds(px, py)) {
			return;
		}
		int h = 0;
		OverlayType ov = OVERLAY_NONE;
		bool occ = false;
		bool cliff = false;
		bool br = false;
		bool inv = false;
		cell_info(px, py, h, ov, is_clear, is_water, occ, cliff, br, inv);
		if (h != req_h || ov != OVERLAY_NONE || occ || cliff || br || inv) {
			return;
		}
		blocked = false;
	};

	// Reference bank height.
	int bank_h = 0;
	{
		OverlayType ov = OVERLAY_NONE;
		bool ic = false, iw = false, occ = false, cl = false, br = false, inv = false;
		cell_info(start_x, start_y, bank_h, ov, ic, iw, occ, cl, br, inv);
	}

	int lead = 0;
	int cur_x = start_x;
	int cur_y = start_y;
	while (lead <= 5) {
		bool c0 = false, w0 = false, b0 = false;
		bool c1 = false, w1 = false, b1 = false;
		probe_clear_flat(cur_x, cur_y, bank_h, c0, w0, b0);
		probe_clear_flat(cur_x + cx, cur_y + cy, bank_h, c1, w1, b1);
		if (b0 || b1) {
			return(false);
		}
		if (w0 && w1) {
			break;
		}
		if (!c0 || !c1) {
			return(false);
		}
		cur_x += dir_x;
		cur_y += dir_y;
		lead++;
	}
	if (lead == 0 || lead > 5) {
		return(false);
	}

	int const near_x = cur_x - dir_x;
	int const near_y = cur_y - dir_y;
	int water_len = 0;
	int wx = cur_x;
	int wy = cur_y;
	while (water_len < 12) {
		bool c0 = false, w0 = false, b0 = false;
		bool c1 = false, w1 = false, b1 = false;
		probe_clear_flat(wx, wy, bank_h, c0, w0, b0);
		probe_clear_flat(wx + cx, wy + cy, bank_h, c1, w1, b1);
		if (b0 || b1) {
			return(false);
		}
		if (w0 && w1) {
			water_len++;
			wx += dir_x;
			wy += dir_y;
			continue;
		}
		break;
	}
	if (water_len < 1 || water_len > 12) {
		return(false);
	}

	int const far_x = wx;
	int const far_y = wy;
	{
		bool c0 = false, w0 = false, b0 = false;
		bool c1 = false, w1 = false, b1 = false;
		probe_clear_flat(far_x, far_y, bank_h, c0, w0, b0);
		probe_clear_flat(far_x + cx, far_y + cy, bank_h, c1, w1, b1);
		if (b0 || b1 || !c0 || !c1) {
			return(false);
		}
	}

	int const x0 = std::min(near_x, far_x);
	int const x1 = std::max(near_x, far_x);
	int const y0 = std::min(near_y, far_y);
	int const y1 = std::max(near_y, far_y);
	Box const bridge = horizontal
		? Box{x0, y0, x1 - x0 + 1, lanes}
		: Box{x0, y0, lanes, y1 - y0 + 1};

	// Lateral 1-cell isolation check so parallel bridges never collide.
	int const span_len = horizontal ? bridge.Width : bridge.Height;
	for (int s = 0; s < span_len; s++) {
		for (int lat = -1; lat <= lanes; lat += lanes + 1) {
			int const lx = horizontal ? (bridge.X + s) : (bridge.X + lat);
			int const ly = horizontal ? (bridge.Y + lat) : (bridge.Y + s);
			if (!in_bounds(lx, ly)) {
				continue;
			}
			int h = 0;
			OverlayType ov = OVERLAY_NONE;
			bool ic = false, iw = false, occ = false, cl = false, br = false, inv = false;
			cell_info(lx, ly, h, ov, ic, iw, occ, cl, br, inv);
			if (Overlay_Is_Any_Low_Bridge(ov) || br) {
				return(false);
			}
		}
	}

	out_lead_clear = lead;
	out_water_len = water_len;
	out_bridge = bridge;
	out_horizontal = horizontal;
	if (horizontal) {
		out_hut_near = Box{bridge.X - 2, bridge.Y - 2, 4, lanes + 3};
		out_hut_far = Box{bridge.X + bridge.Width - 3, bridge.Y - 2, 4, lanes + 3};
	} else {
		out_hut_near = Box{bridge.X - 2, bridge.Y - 2, lanes + 3, 4};
		out_hut_far = Box{bridge.X - 2, bridge.Y + bridge.Height - 3, lanes + 3, 4};
	}
	return(true);
}

/// Pure render-only visual elevation lift (leptons) across low-bridge shore ramps and spans.
/// Shore approach cells ramp 0 -> 14 leptons toward the water; interior span cells stand at 28 leptons.
inline int Visual_Lift_Leptons(OverlayType ov, int sub_x, int sub_y)
{
	int const end_idx = Low_Bridge_End_Index(ov);
	if (end_idx > 0) {
		float t = 0.0f;
		// End indices: 1=N/NW-side approach, 2=S/SE-side approach, 3=E/NE, 4=W/SW.
		int const sx = std::clamp(sub_x, 0, 255);
		int const sy = std::clamp(sub_y, 0, 255);
		switch (end_idx) {
			case 1: t = static_cast<float>(sx) / 255.0f; break;
			case 2: t = static_cast<float>(255 - sx) / 255.0f; break;
			case 3: t = static_cast<float>(sy) / 255.0f; break;
			case 4: t = static_cast<float>(255 - sy) / 255.0f; break;
			default: break;
		}
		return static_cast<int>(t * 14.0f + 0.5f);
	}
	int const pid = Low_Bridge_Piece_Index(ov);
	if (pid <= 0 || pid >= 27) {
		return 0;
	}
	int const sx = std::clamp(sub_x, 0, 255);
	int const sy = std::clamp(sub_y, 0, 255);
	// Only actual shore abutment pieces (19..26) ramp 14 -> 28 leptons; interior deck pieces (1..18) stay flat at 28.
	switch (pid) {
		case 21: case 22:
			return 14 + static_cast<int>((static_cast<float>(sx) / 255.0f) * 14.0f + 0.5f);
		case 19: case 20:
			return 14 + static_cast<int>((static_cast<float>(255 - sx) / 255.0f) * 14.0f + 0.5f);
		case 23: case 24:
			return 14 + static_cast<int>((static_cast<float>(sy) / 255.0f) * 14.0f + 0.5f);
		case 25: case 26:
			return 14 + static_cast<int>((static_cast<float>(255 - sy) / 255.0f) * 14.0f + 0.5f);
		default:
			return 28;
	}
}

} // namespace LowBridge
