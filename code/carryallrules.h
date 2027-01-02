/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure policy helpers for carryall cargo separation, pickup cancellation, dock membership, and
// low-loaded ground-target classification. Free of engine headers so CTests compile standalone.
namespace CarryallRules
{
	enum PickupContactAction {
		PICKUP_KEEP_FLYING = 0,
		PICKUP_REVALIDATE,
		PICKUP_CANCEL_TO_IDLE,
		PICKUP_CANCEL_TO_QUEUED,
	};


	template<typename HeadT, typename NodeT, typename GetNextFn, typename SetNextFn>
	inline bool Detach_Node(HeadT *& head, unsigned & quantity, NodeT * object, GetNextFn get_next, SetNextFn set_next)
	{
		if (object == nullptr || head == nullptr) {
			return(false);
		}
		if (head == object) {
			head = static_cast<HeadT *>(get_next(head));
			set_next(object, nullptr);
			if (quantity > 0) {
				quantity--;
			}
			return(true);
		}
		auto cur = static_cast<decltype(get_next(head))>(head);
		while (get_next(cur) != nullptr && object != get_next(cur)) {
			cur = get_next(cur);
		}
		if (get_next(cur) == object) {
			set_next(cur, get_next(object));
			set_next(object, nullptr);
			if (quantity > 0) {
				quantity--;
			}
			return(true);
		}
		return(false);
	}


	inline int Pickup_Landing_Altitude(int target_height_agl, int flight_level = 0)
	{
		if (target_height_agl <= 20) {
			return(100);
		}
		int const desired = (target_height_agl + 80 > 100) ? (target_height_agl + 80) : 100;
		if (flight_level > 100) {
			int const cap = flight_level - 1;
			return(desired < cap ? desired : cap);
		}
		if (flight_level > 0) {
			int const clamped = desired < flight_level ? desired : flight_level;
			return(clamped > 100 ? clamped : 100);
		}
		return(desired);
	}


	inline int Landing_Altitude(
		bool is_carryall,
		bool has_toted_vehicle,
		bool in_radio_contact,
		bool mission_enter,
		bool contact_is_building,
		bool building_accepts_pad,
		int target_height_agl = 0,
		int flight_level = 0)
	{
		if (is_carryall && !has_toted_vehicle && in_radio_contact && mission_enter && contact_is_building && building_accepts_pad) {
			return(0);
		}
		if (is_carryall && !has_toted_vehicle && in_radio_contact && !contact_is_building) {
			return(Pickup_Landing_Altitude(target_height_agl, flight_level));
		}
		if ((in_radio_contact && is_carryall) || has_toted_vehicle) {
			return(100);
		}
		return(0);
	}


	inline bool Refuses_Water_Landing(
		bool water_hover_enabled,
		bool is_over_open_water,
		bool is_carryall,
		bool has_toted_vehicle,
		bool is_picking_up_unit)
	{
		if (!water_hover_enabled || !is_over_open_water) {
			return(false);
		}
		if (is_carryall && (has_toted_vehicle || is_picking_up_unit)) {
			return(false);
		}
		return(true);
	}


	inline bool Can_Tote_Unit(
		bool is_unit,
		bool habitat_locked,
		bool is_sinking,
		bool is_falling,
		bool in_tunnel,
		bool on_weapons_factory,
		bool under_bridge_not_on_bridge,
		bool naval_allowed = true,
		bool is_naval_water_only = false)
	{
		if (!is_unit || habitat_locked || is_sinking || is_falling || in_tunnel || on_weapons_factory || under_bridge_not_on_bridge) {
			return(false);
		}
		if (is_naval_water_only && !naval_allowed) {
			return(false);
		}
		return(true);
	}


	inline bool Holds_Loaded_Water_Hover(
		bool is_carryall,
		bool has_toted_vehicle,
		bool over_open_water,
		bool in_air,
		bool in_team,
		bool is_loaner,
		bool docking,
		bool water_hover_enabled = true)
	{
		return(water_hover_enabled && is_carryall && has_toted_vehicle && over_open_water && in_air && !in_team && !is_loaner && !docking);
	}


	inline bool Rejects_Non_Repair_Dock(bool is_can_unit_repair, bool is_aircraft, bool has_toted_vehicle)
	{
		return(!is_can_unit_repair && is_aircraft && has_toted_vehicle);
	}


	inline PickupContactAction Evaluate_Pickup_Contact(
		bool has_navcom,
		bool navcom_is_cell,
		bool contact_matches_navcom,
		bool in_radio_contact,
		bool has_queued_mission)
	{
		if (!has_navcom || navcom_is_cell || contact_matches_navcom) {
			return(PICKUP_KEEP_FLYING);
		}
		if (in_radio_contact) {
			return(has_queued_mission ? PICKUP_CANCEL_TO_QUEUED : PICKUP_CANCEL_TO_IDLE);
		}
		return(PICKUP_REVALIDATE);
	}


	inline bool Can_Dock_Helipad(bool is_aircraft, bool is_htol, bool in_dock_list)
	{
		return(is_aircraft && !is_htol && in_dock_list);
	}


	inline bool Can_Dock_Airstrip(bool is_aircraft, bool is_htol, bool in_dock_list)
	{
		return(is_aircraft && is_htol && in_dock_list);
	}


	inline bool Can_Dock_Resource(
		bool is_unit,
		bool role_matches,
		bool in_dock_list,
		bool allied,
		bool scenario_init,
		bool has_cargo)
	{
		return(is_unit && role_matches && in_dock_list && allied && (scenario_init || !has_cargo));
	}


	inline bool Is_Low_Loaded_Carryall(bool is_down, int height_agl, bool has_toted_vehicle)
	{
		return(is_down && height_agl <= 100 && has_toted_vehicle);
	}


	inline bool On_Ground_State(bool is_down, int height_agl, bool has_toted_vehicle, bool base_on_ground)
	{
		if (has_toted_vehicle) {
			return(is_down && height_agl <= 100);
		}
		return(base_on_ground);
	}


	inline bool In_Air_State(bool is_down, int height_agl, bool has_toted_vehicle, bool base_in_air)
	{
		if (has_toted_vehicle) {
			return(is_down && height_agl > 100);
		}
		return(base_in_air);
	}


	inline bool Air_Scan_Accepts(bool is_aircraft, bool is_low_loaded_carryall)
	{
		return(!is_aircraft || !is_low_loaded_carryall);
	}


	inline bool SAM_Drops_Target(bool is_aircraft, int height, bool is_low_loaded_carryall)
	{
		return(!is_aircraft || height == 0 || is_low_loaded_carryall);
	}


	inline bool Allied_Healer_Altitude_OK(int height_agl, bool is_low_loaded_carryall)
	{
		return(height_agl <= 0 || is_low_loaded_carryall);
	}


	inline bool Cell_Ally_Enemy_OK(
		bool is_healer,
		bool is_tiberium_healer,
		bool target_tiberium_friendly,
		bool target_damaged,
		bool is_ally,
		bool is_berzerk)
	{
		if (is_healer) {
			return(target_damaged && is_ally);
		}
		if (is_tiberium_healer && target_tiberium_friendly) {
			return(target_damaged && is_ally);
		}
		return(!is_ally || is_berzerk);
	}
}
