/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "savestamps.h"
#include "zoneids.h"

#include "land.hh"
#include "mzone.hh"
#include "passblty.hh"
#include "speed.hh"


/*
 * Pure movement-zone, water-only cell passability, bridge underpass, and legacy save-layout
 * rules shared between the engine and standalone CTest unit tests.
 */
namespace ShipLocoRules {

inline bool Is_Water_Only_Move(SpeedType loco, MZoneType check)
{
	return(loco == SPEED_FLOAT || check == MZONE_WATER);
}


inline int Saved_Zone_Layer_Count(unsigned int save_version)
{
	return(save_version >= SaveStamps::HTOL_Airstrip ? MZONE_COUNT : MZONE_WATER);
}


/*
 * Evaluates elevation and bridge-deck vs surface-water selection for CellClass::Is_Clear_To_Move.
 * Returns false if height constraints forbid entry; otherwise sets out_use_bridge to true when
 * occupancy and passability must query the bridge deck rather than the ground/water surface.
 */
inline bool Evaluate_Cell_Surface(
	bool water_only,
	bool is_under_bridge,
	int ground_height,
	int bridge_cell_height,
	int requested_height,
	bool checkbridge,
	bool & out_use_bridge)
{
	if (requested_height != -1) {
		if (requested_height != ground_height) {
			if (water_only || !is_under_bridge || requested_height != ground_height + bridge_cell_height) {
				return(false);
			}
		} else if (is_under_bridge && !checkbridge && !water_only) {
			return(false);
		}
	}

	out_use_bridge = !water_only && (requested_height == -1 || requested_height == ground_height + bridge_cell_height) && is_under_bridge;
	return(true);
}


/*
 * Checks final land-type legality after wall/occupancy checks: water-only movers strictly
 * reject any land type other than LAND_WATER (even beaches, ice, clear land, or bridge decks).
 */
inline bool Is_Terrain_Passable_For_Move(bool water_only, LandType land, float speed_cost, bool bridge)
{
	if (water_only) {
		return(land == LAND_WATER && speed_cost > 0.0f && !bridge);
	}
	return(speed_cost > 0.0f || bridge);
}


inline bool Is_Unrestricted_Passable_Table(int const table[PASSABLE_COUNT])
{
	for (int p = 0; p < PASSABLE_OUTSIDE; p++) {
		if (table[p] != TRAVERSAL_PASSABLE) {
			return(false);
		}
	}
	return(true);
}


/*
 * Computes connected movement-zone IDs into out_layer[0..zone_count-1] by flooding adjacent
 * base terrain zones whose passability entry is TRAVERSAL_PASSABLE for the given mzone table.
 */
inline void Build_Movement_Zone_Layer(
	int * out_layer,
	int zone_count,
	int const table[PASSABLE_COUNT],
	unsigned char const * zone_passability,
	int const * const * zone_neighbors,
	int const * zone_degree,
	int * stack)
{
	int next_movement_zone = 2;

	if (Is_Unrestricted_Passable_Table(table)) {
		// Unrestricted movers (flyers) connect every playable terrain zone into a single zone even across cliffs or chasms.
		for (int j = 0; j < zone_count; j++) {
			out_layer[j] = (table[zone_passability[j]] == TRAVERSAL_PASSABLE) ? next_movement_zone : 1;
		}
		if (zone_count > 0) {
			out_layer[0] = ZoneIds::Void;
		}
		return;
	}

	for (int j = 0; j < zone_count; j++) {
		out_layer[j] = table[zone_passability[j]] != TRAVERSAL_PASSABLE;
	}

	for (int zone_index = 0; zone_index < zone_count; zone_index++) {
		if (out_layer[zone_index] == 0) {
			int stackcount = 1;
			stack[0] = zone_index;
			out_layer[zone_index] = next_movement_zone;
			int const passable = table[zone_passability[zone_index]];
			while (stackcount) {
				int const current = stack[--stackcount];
				int const * neighbors = zone_neighbors[current];
				int const degree = zone_degree[current];
				for (int k = degree - 1; k >= 0; k--) {
					int const neighbor = neighbors[k];
					if (table[zone_passability[neighbor]] == passable && out_layer[neighbor] == 0) {
						stack[stackcount++] = neighbor;
						out_layer[neighbor] = next_movement_zone;
					}
				}
			}
			next_movement_zone++;
		}
	}

	out_layer[0] = ZoneIds::Void;
}

} // namespace ShipLocoRules
