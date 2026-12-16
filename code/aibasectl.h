/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"

class BuildingClass;
class BuildingTypeClass;
class FootClass;
class HouseClass;
class TechnoClass;

/*
 * Engine hooks for Stage 9 Part B (pure logic in aibase.h): base resilience, economy, layout, paving, and expansion.
 * Runs strictly for "new" computer seats under the Definitive rules; classic seats and campaign missions are untouched.
 * All simulation state lives in AIMemory under tag BASE and folds into AIMemory::Digest().
 */
namespace AIBaseControl
{
	/// Does Stage 9B run for this house?
	bool Runs(HouseClass const * house);

	/// Is this computer house held to the storage rule of a human house (stored Tiberium up to Capacity)? True when Runs(),
	/// and for every computer house that defends in a Horde Defence match. Such a house also builds its own silos
	/// (House_AI). Classic seats in a skirmish keep the original direct pay.
	bool Bound_By_Storage(HouseClass const * house);

	/// Per-frame house tick (throttled internally: engineer watch every 5 frames, base management every 15 frames).
	void House_AI(HouseClass * house);

	/// High-priority MCV request for HouseClass::AI_Unit (yard rebuild or escorted second base).
	bool Unit_Request(HouseClass * house, int & unit_type);

	/// Distance-scaled harvester quota for HouseClass::AI_Unit; returns false when stock logic should run.
	bool Harvester_Quota(HouseClass * house, int active_refineries, int current_harvesters, int & wanted_harvesters);

	/// Claims a newly built rebuild/expansion MCV (and assigns escorts), or notes a placed creep/expansion structure.
	void Just_Built(HouseClass * house, TechnoClass * product);

	/// Direct roll-out destination for a tracked rebuild/expansion MCV leaving a War Factory (0 random draws).
	bool Where_To_Go(HouseClass const * house, FootClass const * object, Cell & dest);

	/// True when an expansion MCV deploys while the primary Construction Yard still stands, keeping PlacementCenter at home.
	bool Keep_Primary_Base_Center(HouseClass const * house, Cell const & deployed_center);

	/// True when an expansion or field-creep Refinery/defence (including GDI's WallTower) wants scored placement rather than a primary-base district or wall cell.
	bool Wants_Custom_Placement(HouseClass const * house, BuildingTypeClass const * type);

	/// Returns the active expansion yard center when placing an expansion Refinery/defence, else default_center.
	Cell Placement_Anchor(HouseClass const * house, BuildingTypeClass const * type, Cell const & default_center);

	/// True when `pos` matches the primary base height, or (for new seats) the local `base_cell` / any own Construction Yard's plateau height.
	bool Placement_Height_Allowed(HouseClass const * house, BuildingTypeClass const * type, Cell const & base_cell, Cell const & pos, int primary_base_height);

	/// Adjusts inner-cell placement weight for expansion / field-creep Refineries and defences.
	void Adjust_Cell_Score(HouseClass * house, BuildingTypeClass const * type, Cell const & cell, int tie_breaker, int & score);

	/// True when placing `type` at `pos` would block a friendly War Factory/Barracks 3-cell exit lane (or its own exit lane).
	bool Layout_Rejects_Placement(HouseClass const * house, BuildingTypeClass const * type, Cell const & pos);

	/// Records and logs that a candidate building spot was skipped to keep a factory exit lane clear.
	void Note_Layout_Skip(HouseClass * house, BuildingTypeClass const * type, Cell const & chosen);

	/// Spreads anti-air defence placement to the allowed base quadrant with the fewest anti-air structures.
	int Pick_AA_Quadrant(HouseClass * house, BuildingTypeClass const * choice, int const (&aa_values)[4], int allowed_mask, int current_quadrant);

	/// Notes structure damage from an enemy subterranean unit so anti-subterranean paving activates.
	void Note_Damaged(BuildingClass const * victim, TechnoClass const * source);

	/// Writes BASESUM to the match-end decision log for new computer seats.
	void Log_Match_End(HouseClass const * house);
}
