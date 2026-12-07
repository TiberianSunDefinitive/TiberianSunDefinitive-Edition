/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Pure sellability and buildup-less deconstruction rules for structures (building.cpp).
 * Compiled standalone by tests/selllogic without engine headers.
 */
namespace SellLogic {

	struct BuildingFlags {
		int Level = -1;
		bool IsUnsellable = false;
		bool IsTechBuilding = false;
		bool KeepsYard = false;
		bool IsWall = false;
		bool IsGate = false;
		bool IsInsignificant = false;
		bool IsInvisibleInGame = false;
		bool IsLaserFence = false;
		bool IsFirestormWall = false;
		bool IsSelectable = true;
		bool IsPlugUpgrade = false;
	};


	// Player-buildable structures lacking buildup art (e.g. GALITE) can still be sold when non-wall/non-gate/significant.
	inline bool Can_Sell_Without_Buildup(BuildingFlags const & flags)
	{
		if (flags.IsUnsellable || flags.IsTechBuilding || flags.KeepsYard) {
			return(false);
		}
		if (flags.Level == -1 || flags.IsWall || flags.IsGate || flags.IsInsignificant || flags.IsInvisibleInGame) {
			return(false);
		}
		if (flags.IsLaserFence || flags.IsFirestormWall || !flags.IsSelectable || flags.IsPlugUpgrade) {
			return(false);
		}
		return(true);
	}


	inline bool Can_Demolish(bool has_buildup_data, BuildingFlags const & flags, bool firestorm_active, bool busy_state)
	{
		if (flags.IsUnsellable || flags.IsTechBuilding || flags.KeepsYard) {
			return(false);
		}
		if ((has_buildup_data || Can_Sell_Without_Buildup(flags)) && !busy_state) {
			return(true);
		}
		if (flags.IsFirestormWall && !firestorm_active) {
			return(true);
		}
		return(false);
	}


	// Structures sold without buildup frames or Firestorm wall animations skip BSTATE_CONSTRUCTION.
	inline bool Uses_Instant_Deconstruction(bool has_buildup_data, bool is_firestorm_wall)
	{
		return(!has_buildup_data && !is_firestorm_wall);
	}

}
