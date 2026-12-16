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
#include "lowbridge.h"

#include <cstdlib>

// Rules for bridge repair hut (CABHUT) placement in the random map generator:
// a hut is never placed as civilian town or compound dressing, and every hut
// placed by a bridge pass must sit on the bridge's bank within the 5x5 repair
// reach of a single intact, destroyable low-bridge span.
namespace RMGHut
{
	// Matches the [-2, +2] 5x5 low-bridge scan in MapClass::Repair_Bridge and MapClass::Can_Repair_Bridge.
	constexpr int REPAIR_REACH = 2;

	inline bool Allowed_In_Town_Dressing(bool is_bridge_repair_hut, bool is_tech_structure)
	{
		return(!is_bridge_repair_hut && !is_tech_structure);
	}

	// Non-abutment deck pieces (1..9 or gap 27 for EW; 10..18 or gap 28 for NS) can collapse;
	// shore abutments (19..26) never collapse to a gap.
	inline bool Piece_Is_Destroyable_Deck(OverlayType overlay)
	{
		int const pid = Low_Bridge_Piece_Index(overlay);
		return((pid >= 1 && pid <= 18) || pid == 27 || pid == 28);
	}

	inline bool In_Box(int x, int y, LowBridge::Box const & box)
	{
		return(x >= box.X && x < box.X + box.Width && y >= box.Y && y < box.Y + box.Height);
	}

	inline bool Same_Box(LowBridge::Box const & a, LowBridge::Box const & b)
	{
		return(a.X == b.X && a.Y == b.Y && a.Width == b.Width && a.Height == b.Height);
	}

	// Traces the connected low-bridge span containing (bx, by), verifies every slice keeps all
	// transverse lanes intact (3 for LOBRDG, 2 for NLOBRDG, 1 for OLOBRDG) and includes at least
	// one destroyable middle deck slice, and returns the span's bounding box.
	template <typename InBoundsFn, typename GetOverlayFn>
	inline bool Span_Box_And_Destroyable(
		int bx,
		int by,
		InBoundsFn && in_bounds,
		GetOverlayFn && get_overlay,
		LowBridge::Box & out_box)
	{
		if (!in_bounds(bx, by)) {
			return(false);
		}
		OverlayType const ref = get_overlay(bx, by);
		if (!Overlay_Is_Any_Low_Bridge(ref)) {
			return(false);
		}
		LowBridgeFamily const family = Low_Bridge_Family(ref);
		bool const ew = Low_Bridge_Is_EW(ref);
		if (!ew && !Low_Bridge_Is_NS(ref)) {
			return(false);
		}

		int const sx = ew ? 1 : 0;
		int const sy = ew ? 0 : 1;
		int const cx = ew ? 0 : 1;
		int const cy = ew ? 1 : 0;
		int const need_lanes = Low_Bridge_Family_Width(family);

		int lane0_x = bx;
		int lane0_y = by;
		while (need_lanes > 1 && in_bounds(lane0_x - cx, lane0_y - cy)
			&& LowBridge::Same_Span_Overlay(get_overlay(lane0_x - cx, lane0_y - cy), family, ew)) {
			lane0_x -= cx;
			lane0_y -= cy;
		}

		int start_x = lane0_x;
		int start_y = lane0_y;
		while (in_bounds(start_x - sx, start_y - sy)
			&& LowBridge::Same_Span_Overlay(get_overlay(start_x - sx, start_y - sy), family, ew)) {
			start_x -= sx;
			start_y -= sy;
		}

		int span_len = 0;
		bool has_destroyable = false;
		int wx = start_x;
		int wy = start_y;
		while (in_bounds(wx, wy) && LowBridge::Same_Span_Overlay(get_overlay(wx, wy), family, ew)) {
			int lanes = 0;
			while (lanes < need_lanes && in_bounds(wx + lanes * cx, wy + lanes * cy)
				&& LowBridge::Same_Span_Overlay(get_overlay(wx + lanes * cx, wy + lanes * cy), family, ew)) {
				if (Piece_Is_Destroyable_Deck(get_overlay(wx + lanes * cx, wy + lanes * cy))) {
					has_destroyable = true;
				}
				lanes++;
			}
			if (lanes < need_lanes) {
				return(false);
			}
			span_len++;
			wx += sx;
			wy += sy;
		}

		if (span_len < 3 || !has_destroyable) {
			return(false);
		}

		out_box = ew
			? LowBridge::Box{start_x, start_y, span_len, need_lanes}
			: LowBridge::Box{start_x, start_y, need_lanes, span_len};
		return(true);
	}

	// True when (hut_x, hut_y) is not itself a bridge cell and its 5x5 repair neighborhood
	// sees one (and only one) intact, destroyable low-bridge span within max_height_diff of
	// hut_height (and inside *target_bridge when supplied).
	template <typename InBoundsFn, typename GetOverlayFn, typename GetHeightFn>
	inline bool Linked_To_Destroyable_Low_Bridge(
		int hut_x,
		int hut_y,
		int hut_height,
		InBoundsFn && in_bounds,
		GetOverlayFn && get_overlay,
		GetHeightFn && get_height,
		LowBridge::Box const * target_bridge = nullptr,
		int max_height_diff = 0)
	{
		if (!in_bounds(hut_x, hut_y) || Overlay_Is_Any_Low_Bridge(get_overlay(hut_x, hut_y))) {
			return(false);
		}

		bool found = false;
		LowBridge::Box linked_box{};
		for (int dy = -REPAIR_REACH; dy <= REPAIR_REACH; dy++) {
			for (int dx = -REPAIR_REACH; dx <= REPAIR_REACH; dx++) {
				if (dx == 0 && dy == 0) {
					continue;
				}
				int const px = hut_x + dx;
				int const py = hut_y + dy;
				if (!in_bounds(px, py)) {
					continue;
				}
				OverlayType const ov = get_overlay(px, py);
				if (!Overlay_Is_Any_Low_Bridge(ov)) {
					continue;
				}
				if (std::abs(get_height(px, py) - hut_height) > max_height_diff) {
					return(false);
				}
				if (target_bridge != nullptr && !In_Box(px, py, *target_bridge)) {
					return(false);
				}
				LowBridge::Box span_box{};
				if (!Span_Box_And_Destroyable(px, py, in_bounds, get_overlay, span_box)) {
					return(false);
				}
				if (!found) {
					found = true;
					linked_box = span_box;
				} else if (!Same_Box(linked_box, span_box)) {
					return(false);
				}
			}
		}
		return(found);
	}
}
