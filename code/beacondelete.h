/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace BeaconDelete {

struct DeleteDecision {
	bool CancelLabel = false;
	bool ClearStaleSelection = false;
	int RemoveBeaconSlot = -1;
	bool DeleteWaypoint = false;
};

inline DeleteDecision Resolve_Delete_Command(
	bool local_player_may_place,
	int selected_slot,
	bool selected_owned_alive,
	bool label_open,
	int label_slot,
	bool has_dragged_waypoint,
	bool has_selected_path_waypoint)
{
	DeleteDecision out;
	bool const has_waypoint = has_dragged_waypoint || has_selected_path_waypoint;

	if (!local_player_may_place) {
		out.CancelLabel = label_open;
		out.ClearStaleSelection = (selected_slot >= 0);
		out.DeleteWaypoint = has_waypoint;
		return(out);
	}

	if (selected_slot >= 0) {
		if (selected_owned_alive) {
			out.CancelLabel = (label_open && label_slot == selected_slot);
			out.RemoveBeaconSlot = selected_slot;
			out.DeleteWaypoint = false;
			return(out);
		}
		out.CancelLabel = (label_open && label_slot == selected_slot);
		out.ClearStaleSelection = true;
		out.RemoveBeaconSlot = -1;
		out.DeleteWaypoint = has_waypoint;
		return(out);
	}

	out.DeleteWaypoint = has_waypoint;
	return(out);
}

}
