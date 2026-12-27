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
#include "simopt2.h"
#include "sun.h"

#include "armor.hh"
#include "layer.hh"
#include "threat.hh"

#include <cstdint>
#include <vector>

class AircraftClass;
class InfantryClass;
class ObjectClass;
class TechnoClass;
class UnitClass;

/// <summary>
/// Derived, non-serialized simulation acceleration caches for Phase 2:
///   - Deterministic Layer[LAYER_TOP] & Layer[LAYER_AIR] Techno sub-lists (THREAT_AIR)
///   - Deterministic CarryallAircraft, JumpJetInfantry & FlyingUnits sub-lists (Explosion_Damage & low-carryall scans)
///   - 16x16 TechnoSectorGrid with exact Technos-index ordering & per-sector score upper bounds (MISSION_HUNT & Discover_Seen_Objects)
///   - Global rule/warhead/type score upper-bound summary for Greatest_Threat ring & sector pruning
/// Every cache is transient and cleanly invalidated on Clear_Scenario, Post_Load_Game,
/// layer load/clear, and object lifecycle/position transitions.
/// </summary>
namespace SimCache
{
	constexpr int SECTOR_SHIFT = 4;
	constexpr int SECTOR_CELLS = 1 << SECTOR_SHIFT;
	constexpr int SECTORS_W = MAP_CELL_W >> SECTOR_SHIFT;
	constexpr int SECTORS_H = MAP_CELL_H >> SECTOR_SHIFT;

	struct SectorTechnoEntry
	{
		TechnoClass * Object = nullptr;
		int TechnosIndex = 0;
	};

	struct TechnoSectorBucket
	{
		std::vector<SectorTechnoEntry> Entries;
		uint32_t RTTIMask = 0;
		double MaxSpecialThreat = 0.0;
		double MinSpecialThreat = 0.0;
		double MaxHealthRatio = 1.0;
		int MaxBuildingPower = 0;
		bool HasSpecialBounds = false;

		void Clear(void)
		{
			Entries.clear();
			RTTIMask = 0;
			MaxSpecialThreat = 0.0;
			MinSpecialThreat = 0.0;
			MaxHealthRatio = 1.0;
			MaxBuildingPower = 0;
			HasSpecialBounds = false;
		}
	};

	struct GlobalTypeBounds
	{
		std::vector<double> MaxAbsWarheadModifier;
		double MaxSpecialThreat = 0.0;
		double MinSpecialThreat = 0.0;
		double MaxHealthRatio = 1.0;
		int MaxBuildingPower = 0;
		int MaxBuildingDimCells = 1;
		bool Valid = false;
	};

	/// Full reset across scenario clear, map re-init, and save-game post-load.
	void Reset_All(void);

	/*-------------------------------------------------------------------------
	 * Display Layer[LAYER_TOP] / Layer[LAYER_AIR] Techno sub-lists
	 *-----------------------------------------------------------------------*/
	void On_Layers_Cleared(void);
	void On_Layers_Invalidated(void);
	void On_Layer_Submitted(LayerType layer, ObjectClass const * object);
	void On_Layer_Removed(LayerType layer, ObjectClass const * object);
	void On_Layer_Removed_All(ObjectClass const * object);

	std::vector<TechnoClass *> const & Layer_Top_Technos(void);
	std::vector<TechnoClass *> const & Layer_Air_Technos(void);

	/*-------------------------------------------------------------------------
	 * Airborne-capable sub-lists (CarryallAircraft, JumpJetInfantry, FlyingUnits)
	 *-----------------------------------------------------------------------*/
	void On_Aircraft_Added(AircraftClass * air);
	void On_Aircraft_Removed(AircraftClass * air);
	void On_Infantry_Added(InfantryClass * inf);
	void On_Infantry_Removed(InfantryClass * inf);
	void On_Infantry_Class_Changed(void);
	void On_Unit_Added(UnitClass * unit);
	void On_Unit_Removed(UnitClass * unit);
	void On_Unit_Class_Changed(void);

	bool Is_Flying_Capable_Infantry(InfantryClass const * inf);
	bool Is_Flying_Capable_Unit(UnitClass const * unit);

	std::vector<AircraftClass *> const & Carryall_Aircraft(void);
	std::vector<InfantryClass *> const & JumpJet_Infantry(void);
	std::vector<UnitClass *> const & Flying_Units(void);
	bool Has_Low_Loaded_Carryall(void);

	/*-------------------------------------------------------------------------
	 * 16x16 TechnoSectorGrid & Threat Upper-Bound Parameters
	 *-----------------------------------------------------------------------*/
	void On_Techno_Added(TechnoClass * techno);
	void On_Techno_Destroyed(TechnoClass * techno);
	void On_Techno_Unlimbo(TechnoClass * techno);
	void On_Techno_Limbo(TechnoClass * techno);
	void On_Object_Coord_Changing(ObjectClass * object, Coord const & old_pos, Coord const & new_pos);

	void Ensure_Techno_Sectors(void);
	int Sectors_Across(void);	// The sectors, on both axes, that cover the map; what lies past them is out of bounds.
	TechnoSectorBucket const & Sector_Bucket(int sx, int sy);
	TechnoSectorBucket const & Out_Of_Bounds_Bucket(void);
	GlobalTypeBounds const & Ensure_Global_Type_Bounds(void);

	SimOpt2::ThreatUpperBoundParams Build_Threat_Bound_Params(
		TechnoClass const * scanner,
		ThreatType method,
		int effective_mask,
		bool ranks_targets,
		bool has_firing_coord,
		bool dist_in_cells,
		TechnoSectorBucket const * sector_filter = nullptr);
}
