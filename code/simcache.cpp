/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "simcache.h"
#include "airtrack.h"

#include "_map.h"
#include "_rules.h"
#include "_warhead.h"
#include "aircraft.h"
#include "airctype.h"
#include "astar.h"
#include "building.h"
#include "builtype.h"
#include "display.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "rules.h"
#include "scenario.h"
#include "stance.h"
#include "techno.h"
#include "techtype.h"
#include "tertiary.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>

namespace
{
	SimOpt2::OrderedSubList<TechnoClass *> LayerTopTechnos;
	SimOpt2::OrderedSubList<TechnoClass *> LayerAirTechnos;

	SimOpt2::OrderedSubList<AircraftClass *> CarryallList;
	SimOpt2::OrderedSubList<InfantryClass *> JumpJetInfantryList;
	SimOpt2::OrderedSubList<UnitClass *> FlyingUnitsList;

	SimCache::TechnoSectorBucket Sectors[SimCache::SECTORS_H][SimCache::SECTORS_W];
	SimCache::TechnoSectorBucket OutOfBoundsSector;
	bool SectorsValid = false;
	int SectorsInUse = 0;

	SimCache::GlobalTypeBounds TypeBounds;

	Cell Compute_Techno_Center_Cell_For_Pos(ObjectClass const * obj, Coord const & pos)
	{
		if (obj->RTTI == RTTI_BUILDING) {
			BuildingClass const * bldg = static_cast<BuildingClass const *>(obj);
			if (bldg->Class != NULL) {
				int const h = (bldg->Class->Height(0) * (CELL_LEPTON / 2)) - (CELL_LEPTON / 2);
				int const w = (bldg->Class->Width() * (CELL_LEPTON / 2)) - (CELL_LEPTON / 2);
				return(Coord(pos.X + w, pos.Y + h, pos.Z).As_Cell());
			}
		}
		return(pos.As_Cell());
	}

	bool In_Sectors(Cell const & c)
	{
		unsigned const side = (unsigned)SectorsInUse << SimCache::SECTOR_SHIFT;
		return((unsigned)c.X < side && (unsigned)c.Y < side);
	}

	SimCache::TechnoSectorBucket & Bucket_For_Cell(Cell const & c)
	{
		if (In_Sectors(c)) {
			return(Sectors[c.Y >> SimCache::SECTOR_SHIFT][c.X >> SimCache::SECTOR_SHIFT]);
		}
		return(OutOfBoundsSector);
	}

	void Accumulate_Bucket_Stats(SimCache::TechnoSectorBucket & bucket, TechnoClass const * techno)
	{
		RTTIType const rtti = techno->RTTI;
		if ((unsigned)rtti < 32u) {
			bucket.RTTIMask |= (1u << (unsigned)rtti);
		}
		TechnoTypeClass const * tclass = techno->TClass;
		if (tclass != NULL) {
			double const st = tclass->SpecialThreatValue;
			if (!bucket.HasSpecialBounds) {
				bucket.MaxSpecialThreat = st;
				bucket.MinSpecialThreat = st;
				bucket.HasSpecialBounds = true;
			} else {
				if (st > bucket.MaxSpecialThreat) bucket.MaxSpecialThreat = st;
				if (st < bucket.MinSpecialThreat) bucket.MinSpecialThreat = st;
			}
			if (tclass->MaxStrength > 0) {
				double const hr = (double)techno->Strength / (double)tclass->MaxStrength;
				if (hr > bucket.MaxHealthRatio) {
					bucket.MaxHealthRatio = hr;
				}
				if (hr > TypeBounds.MaxHealthRatio) {
					TypeBounds.MaxHealthRatio = hr;
				}
			}
			if (rtti == RTTI_BUILDING) {
				BuildingTypeClass const * btype = static_cast<BuildingTypeClass const *>(tclass);
				if (btype->Power > bucket.MaxBuildingPower) {
					bucket.MaxBuildingPower = btype->Power;
				}
			}
		}
	}
}


void SimCache::Reset_All(void)
{
	LayerTopTechnos.Invalidate();
	LayerAirTechnos.Invalidate();
	CarryallList.Invalidate();
	JumpJetInfantryList.Invalidate();
	FlyingUnitsList.Invalidate();
	SectorsValid = false;
	TypeBounds.Valid = false;
}


void SimCache::On_Layers_Cleared(void)
{
	LayerTopTechnos.Clear_Valid();
	LayerAirTechnos.Clear_Valid();
}


void SimCache::On_Layers_Invalidated(void)
{
	LayerTopTechnos.Invalidate();
	LayerAirTechnos.Invalidate();
}


void SimCache::On_Layer_Submitted(LayerType layer, ObjectClass const * object)
{
	if (object == NULL) {
		return;
	}
	if (layer != LAYER_TOP && layer != LAYER_AIR) {
		return;
	}
	if (!object->Is_Techno()) {
		return;
	}
	TechnoClass * techno = static_cast<TechnoClass *>(const_cast<ObjectClass *>(object));
	if (layer == LAYER_TOP) {
		LayerTopTechnos.Append_If_Valid(techno);
	} else {
		LayerAirTechnos.Append_If_Valid(techno);
	}
}


void SimCache::On_Layer_Removed(LayerType layer, ObjectClass const * object)
{
	if (object == NULL || !object->Is_Techno()) {
		return;
	}
	TechnoClass * as_tech = static_cast<TechnoClass *>(const_cast<ObjectClass *>(object));
	if (layer == LAYER_TOP) {
		LayerTopTechnos.Remove_First_If_Valid(as_tech);
	} else if (layer == LAYER_AIR) {
		LayerAirTechnos.Remove_First_If_Valid(as_tech);
	}
}


void SimCache::On_Layer_Removed_All(ObjectClass const * object)
{
	if (object == NULL || !object->Is_Techno()) {
		return;
	}
	TechnoClass * as_tech = static_cast<TechnoClass *>(const_cast<ObjectClass *>(object));
	LayerTopTechnos.Remove_All_If_Valid(as_tech);
	LayerAirTechnos.Remove_All_If_Valid(as_tech);
}


std::vector<TechnoClass *> const & SimCache::Layer_Top_Technos(void)
{
	LayerTopTechnos.Ensure(
		[]() { return(DisplayClass::Layer[LAYER_TOP].Count()); },
		[](int i) -> TechnoClass * {
			ObjectClass * obj = DisplayClass::Layer[LAYER_TOP][i];
			return((obj != NULL && obj->Is_Techno()) ? static_cast<TechnoClass *>(obj) : nullptr);
		},
		[](TechnoClass * t) { return(t != nullptr); });
	return(LayerTopTechnos.Data());
}


std::vector<TechnoClass *> const & SimCache::Layer_Air_Technos(void)
{
	LayerAirTechnos.Ensure(
		[]() { return(DisplayClass::Layer[LAYER_AIR].Count()); },
		[](int i) -> TechnoClass * {
			ObjectClass * obj = DisplayClass::Layer[LAYER_AIR][i];
			return((obj != NULL && obj->Is_Techno()) ? static_cast<TechnoClass *>(obj) : nullptr);
		},
		[](TechnoClass * t) { return(t != nullptr); });
	return(LayerAirTechnos.Data());
}


bool SimCache::Is_Flying_Capable_Infantry(InfantryClass const * inf)
{
	if (inf == NULL || inf->Class == NULL) {
		return(false);
	}
	return(AirTrack::Is_Flying_Locomotor(
		inf->Class->IsJumpJet,
		inf->Class->Locomotor == CLSID_JumpjetLocomotion,
		inf->Class->Locomotor == CLSID_FlyerLocomotion,
		inf->Class->Locomotor == CLSID_LevitateLocomotion));
}


bool SimCache::Is_Flying_Capable_Unit(UnitClass const * unit)
{
	if (unit == NULL || unit->Class == NULL) {
		return(false);
	}
	return(AirTrack::Is_Flying_Locomotor(
		unit->Class->IsJellyfish,
		unit->Class->Locomotor == CLSID_JumpjetLocomotion,
		unit->Class->Locomotor == CLSID_FlyerLocomotion,
		unit->Class->Locomotor == CLSID_LevitateLocomotion));
}


void SimCache::On_Aircraft_Added(AircraftClass * air)
{
	if (air == NULL || air->Class == NULL) {
		CarryallList.Invalidate();
		return;
	}
	if (air->Class->IsCarryall) {
		CarryallList.Append_Unique_If_Valid(air);
	}
}


void SimCache::On_Aircraft_Removed(AircraftClass * air)
{
	if (air != NULL) {
		CarryallList.Remove_First_If_Valid(air);
	}
}


void SimCache::On_Infantry_Added(InfantryClass * inf)
{
	if (inf == NULL || inf->Class == NULL) {
		JumpJetInfantryList.Invalidate();
		return;
	}
	if (Is_Flying_Capable_Infantry(inf)) {
		JumpJetInfantryList.Append_Unique_If_Valid(inf);
	}
}


void SimCache::On_Infantry_Removed(InfantryClass * inf)
{
	if (inf != NULL) {
		JumpJetInfantryList.Remove_First_If_Valid(inf);
	}
}


void SimCache::On_Infantry_Class_Changed(void)
{
	JumpJetInfantryList.Invalidate();
	SectorsValid = false;
}


void SimCache::On_Unit_Added(UnitClass * unit)
{
	if (unit == NULL || unit->Class == NULL) {
		FlyingUnitsList.Invalidate();
		return;
	}
	if (Is_Flying_Capable_Unit(unit)) {
		FlyingUnitsList.Append_Unique_If_Valid(unit);
	}
}


void SimCache::On_Unit_Removed(UnitClass * unit)
{
	if (unit != NULL) {
		FlyingUnitsList.Remove_First_If_Valid(unit);
	}
}


void SimCache::On_Unit_Class_Changed(void)
{
	FlyingUnitsList.Invalidate();
	SectorsValid = false;
}


std::vector<AircraftClass *> const & SimCache::Carryall_Aircraft(void)
{
	CarryallList.Ensure(
		[]() { return(Aircraft.Count()); },
		[](int i) { return(Aircraft[i]); },
		[](AircraftClass * a) { return(a->Class != NULL && a->Class->IsCarryall); });
	return(CarryallList.Data());
}


std::vector<InfantryClass *> const & SimCache::JumpJet_Infantry(void)
{
	JumpJetInfantryList.Ensure(
		[]() { return(Infantry.Count()); },
		[](int i) { return(Infantry[i]); },
		[](InfantryClass * inf) { return(Is_Flying_Capable_Infantry(inf)); });
	return(JumpJetInfantryList.Data());
}


std::vector<UnitClass *> const & SimCache::Flying_Units(void)
{
	FlyingUnitsList.Ensure(
		[]() { return(Units.Count()); },
		[](int i) { return(Units[i]); },
		[](UnitClass * u) { return(Is_Flying_Capable_Unit(u)); });
	return(FlyingUnitsList.Data());
}


bool SimCache::Has_Low_Loaded_Carryall(void)
{
	std::vector<AircraftClass *> const & carryalls = Carryall_Aircraft();
	for (size_t i = 0; i < carryalls.size(); i++) {
		AircraftClass const * air = carryalls[i];
		if (air != NULL && air->Is_Low_Loaded_Carryall()) {
			return(true);
		}
	}
	return(false);
}


void SimCache::On_Techno_Added(TechnoClass *)
{
	SectorsValid = false;
}


void SimCache::On_Techno_Destroyed(TechnoClass * techno)
{
	if (techno != NULL) {
		LayerTopTechnos.Remove_All_If_Valid(techno);
		LayerAirTechnos.Remove_All_If_Valid(techno);
	}
	SectorsValid = false;
}


void SimCache::On_Techno_Unlimbo(TechnoClass * techno)
{
	SectorsValid = false;
	if (techno != NULL && TypeBounds.Valid && techno->TClass != NULL && techno->TClass->MaxStrength > 0) {
		double const hr = (double)techno->Strength / (double)techno->TClass->MaxStrength;
		if (hr > TypeBounds.MaxHealthRatio) {
			TypeBounds.MaxHealthRatio = hr;
		}
	}
}


void SimCache::On_Techno_Limbo(TechnoClass *)
{
}


void SimCache::On_Object_Coord_Changing(ObjectClass * object, Coord const & old_pos, Coord const & new_pos)
{
	if (old_pos.X == new_pos.X && old_pos.Y == new_pos.Y) {
		return;
	}
	if (!SectorsValid || object == NULL || !object->Is_Techno()) {
		return;
	}
	Cell const old_cell = Compute_Techno_Center_Cell_For_Pos(object, old_pos);
	Cell const new_cell = Compute_Techno_Center_Cell_For_Pos(object, new_pos);

	bool const old_in = In_Sectors(old_cell);
	bool const new_in = In_Sectors(new_cell);
	if (old_in && new_in
		&& (old_cell.X >> SECTOR_SHIFT) == (new_cell.X >> SECTOR_SHIFT)
		&& (old_cell.Y >> SECTOR_SHIFT) == (new_cell.Y >> SECTOR_SHIFT)) {
		return;
	}
	if (!old_in && !new_in) {
		return;
	}

	TechnoClass * techno = static_cast<TechnoClass *>(object);
	TechnoSectorBucket & old_bucket = Bucket_For_Cell(old_cell);
	int found_idx = -1;
	for (size_t i = 0; i < old_bucket.Entries.size(); i++) {
		if (old_bucket.Entries[i].Object == techno) {
			found_idx = old_bucket.Entries[i].TechnosIndex;
			old_bucket.Entries.erase(old_bucket.Entries.begin() + static_cast<std::ptrdiff_t>(i));
			break;
		}
	}
	if (found_idx < 0) {
		SectorsValid = false;
		return;
	}

	TechnoSectorBucket & new_bucket = Bucket_For_Cell(new_cell);
	auto pos_it = std::lower_bound(
		new_bucket.Entries.begin(),
		new_bucket.Entries.end(),
		found_idx,
		[](SectorTechnoEntry const & entry, int idx) {
			return(entry.TechnosIndex < idx);
		});
	new_bucket.Entries.insert(pos_it, SectorTechnoEntry{ techno, found_idx });
	Accumulate_Bucket_Stats(new_bucket, techno);
}


void SimCache::Ensure_Techno_Sectors(void)
{
	if (SectorsValid) {
		return;
	}
	for (int sy = 0; sy < SectorsInUse; sy++) {
		for (int sx = 0; sx < SectorsInUse; sx++) {
			Sectors[sy][sx].Clear();
		}
	}
	OutOfBoundsSector.Clear();
	SectorsInUse = std::clamp((Map.Cell_Extent() + SECTOR_CELLS - 1) >> SECTOR_SHIFT, 1, std::min(SECTORS_W, SECTORS_H));

	int const count = Technos.Count();
	for (int idx = 0; idx < count; idx++) {
		TechnoClass * techno = Technos[idx];
		if (techno == NULL) {
			continue;
		}
		Cell const c = techno->Center_Coord().As_Cell();
		TechnoSectorBucket & bucket = Bucket_For_Cell(c);
		bucket.Entries.push_back(SectorTechnoEntry{ techno, idx });
		Accumulate_Bucket_Stats(bucket, techno);
	}
	SectorsValid = true;
}


int SimCache::Sectors_Across(void)
{
	return(SectorsInUse);
}


SimCache::TechnoSectorBucket const & SimCache::Sector_Bucket(int sx, int sy)
{
	return(Sectors[sy][sx]);
}


SimCache::TechnoSectorBucket const & SimCache::Out_Of_Bounds_Bucket(void)
{
	return(OutOfBoundsSector);
}


SimCache::GlobalTypeBounds const & SimCache::Ensure_Global_Type_Bounds(void)
{
	if (TypeBounds.Valid) {
		return(TypeBounds);
	}

	int const armor_count = (Rule != NULL) ? Rule->ArmorTypes.Count() : ARMOR_COUNT;
	TypeBounds.MaxAbsWarheadModifier.assign(static_cast<size_t>(armor_count), 0.0);
	for (int i = 0; i < Warheads.Count(); i++) {
		WarheadTypeClass const * wh = Warheads[i];
		if (wh == NULL) {
			continue;
		}
		for (int a = 0; a < armor_count; a++) {
			double const m = std::abs(wh->Armor_Modifier(static_cast<ArmorType>(a)));
			if (m > TypeBounds.MaxAbsWarheadModifier[static_cast<size_t>(a)]) {
				TypeBounds.MaxAbsWarheadModifier[static_cast<size_t>(a)] = m;
			}
		}
	}

	bool has_st = false;
	double max_st = 0.0;
	double min_st = 0.0;
	for (int i = 0; i < TechnoTypes.Count(); i++) {
		TechnoTypeClass const * tt = TechnoTypes[i];
		if (tt == NULL) {
			continue;
		}
		if (!has_st) {
			max_st = tt->SpecialThreatValue;
			min_st = tt->SpecialThreatValue;
			has_st = true;
		} else {
			if (tt->SpecialThreatValue > max_st) max_st = tt->SpecialThreatValue;
			if (tt->SpecialThreatValue < min_st) min_st = tt->SpecialThreatValue;
		}
	}
	TypeBounds.MaxSpecialThreat = max_st;
	TypeBounds.MinSpecialThreat = min_st;

	int max_power = 0;
	int max_dim = 1;
	for (int i = 0; i < BuildingTypes.Count(); i++) {
		BuildingTypeClass const * bt = BuildingTypes[i];
		if (bt == NULL) {
			continue;
		}
		if (bt->Power > max_power) {
			max_power = bt->Power;
		}
		int const dim = std::max((int)bt->Width(), (int)bt->Height(true));
		if (dim > max_dim) {
			max_dim = dim;
		}
	}
	TypeBounds.MaxBuildingPower = max_power;
	TypeBounds.MaxBuildingDimCells = max_dim;

	double max_hr = 1.0;
	for (int i = 0; i < Technos.Count(); i++) {
		TechnoClass const * t = Technos[i];
		if (t != NULL && t->TClass != NULL && t->TClass->MaxStrength > 0) {
			double const hr = (double)t->Strength / (double)t->TClass->MaxStrength;
			if (hr > max_hr) {
				max_hr = hr;
			}
		}
	}
	TypeBounds.MaxHealthRatio = max_hr;
	TypeBounds.Valid = (ScenarioInit == 0);
	return(TypeBounds);
}


SimOpt2::ThreatUpperBoundParams SimCache::Build_Threat_Bound_Params(
	TechnoClass const * scanner,
	ThreatType method,
	int effective_mask,
	bool ranks_targets,
	bool has_firing_coord,
	bool dist_in_cells,
	TechnoSectorBucket const * sector_filter)
{
	SimOpt2::ThreatUpperBoundParams params;
	if (scanner == NULL || scanner->TClass == NULL || scanner->House == NULL || Rule == NULL) {
		params.TargetDistanceCoeff = 1.0; // Disables finite pruning safely
		return(params);
	}

	GlobalTypeBounds const & gb = Ensure_Global_Type_Bounds();
	TechnoTypeClass const * ttype = scanner->TClass;
	HouseClass const * house = scanner->House;

	double my_eff = 0.0;
	double targ_eff = 0.0;
	double targ_spec = 0.0;
	double targ_str = 0.0;
	double targ_dist = 0.0;

	if (house->IsThreatRatingNodeActive) {
		my_eff = ttype->MyEffectivenessCoefficient;
		targ_eff = ttype->TargetEffectivenessCoefficient;
		targ_spec = ttype->TargetSpecialThreatCoefficient;
		targ_str = ttype->TargetStrengthCoefficient;
		targ_dist = ttype->TargetDistanceCoefficient;
	} else {
		my_eff = Rule->DumbMyEffectivenessCoefficient;
		targ_eff = Rule->DumbTargetEffectivenessCoefficient;
		targ_spec = Rule->DumbTargetSpecialThreatCoefficient;
		targ_str = Rule->DumbTargetStrengthCoefficient;
		targ_dist = Rule->DumbTargetDistanceCoefficient;
	}

	int const my_armor = (!gb.MaxAbsWarheadModifier.empty())
		? std::clamp(static_cast<int>(ttype->Armor), 0, static_cast<int>(gb.MaxAbsWarheadModifier.size()) - 1)
		: 0;
	params.MaxTargetWeaponTerm = gb.MaxAbsWarheadModifier.empty() ? 0.0 : (std::abs(targ_eff) * gb.MaxAbsWarheadModifier[static_cast<size_t>(my_armor)]);

	double const max_st = (sector_filter != NULL && sector_filter->HasSpecialBounds) ? sector_filter->MaxSpecialThreat : gb.MaxSpecialThreat;
	double const min_st = (sector_filter != NULL && sector_filter->HasSpecialBounds) ? sector_filter->MinSpecialThreat : gb.MinSpecialThreat;
	params.MaxSpecialThreatTerm = (targ_spec >= 0.0) ? (targ_spec * max_st) : (targ_spec * min_st);

	if (house->Enemy != HOUSE_NONE && Rule->EnemyHouseThreatBonus > 0.0) {
		params.MaxEnemyHouseBonus = Rule->EnemyHouseThreatBonus;
	} else {
		params.MaxEnemyHouseBonus = 0.0;
	}

	// My weapon effectiveness & range across all slots What_Weapon_Should_I_Use can ever pick (0, 1, TertiaryWeapon::Slot).
	double max_my_weapon_term = -1e300;
	bool any_weapon_considered = false;
	bool any_weapon_can_damage = false;
	int max_range_cells = ttype->ThreatRange / CELL_LEPTON;

	int const slots[3] = { 0, 1, TertiaryWeapon::Slot };
	for (int s = 0; s < 3; s++) {
		int const slot = slots[s];
		if (slot == TertiaryWeapon::Slot && (scanner->RTTI != RTTI_UNIT || ttype->IsTertiaryIndependent)) {
			continue;
		}
		WeaponTypeClass const * w = scanner->Get_Class_Weapon_Data(slot)->Weapon;
		if (w == NULL) {
			if (!any_weapon_considered || 0.0 > max_my_weapon_term) {
				max_my_weapon_term = 0.0;
				any_weapon_considered = true;
			}
			int const r = ttype->ThreatRange / CELL_LEPTON;
			if (r > max_range_cells) max_range_cells = r;
			continue;
		}
		int const r = w->Range / CELL_LEPTON;
		if (r > max_range_cells) {
			max_range_cells = r;
		}
		if (w->WarheadPtr == NULL) {
			if (!any_weapon_considered || 0.0 > max_my_weapon_term) {
				max_my_weapon_term = 0.0;
				any_weapon_considered = true;
			}
		} else {
			int const armor_count = (Rule != NULL) ? Rule->ArmorTypes.Count() : ARMOR_COUNT;
			for (int a = 0; a < armor_count; a++) {
				double const mod = w->WarheadPtr->Armor_Modifier(static_cast<ArmorType>(a));
				if (mod != 0.0) {
					any_weapon_can_damage = true;
				}
				double const term = my_eff * mod;
				if (!any_weapon_considered || term > max_my_weapon_term) {
					max_my_weapon_term = term;
					any_weapon_considered = true;
				}
			}
		}
	}
	params.MaxMyWeaponTerm = any_weapon_considered ? max_my_weapon_term : 0.0;
	params.MaxMyRangeCells = std::max(0, max_range_cells);

	double const max_hr = (sector_filter != NULL) ? std::max(1.0, sector_filter->MaxHealthRatio) : std::max(1.0, gb.MaxHealthRatio);
	params.MaxStrengthTerm = (targ_str >= 0.0) ? (max_hr * targ_str) : 0.0;
	params.TargetDistanceCoeff = targ_dist;

	if ((method & THREAT_POWER) && (effective_mask & (1 << RTTI_BUILDING))) {
		int const max_p = (sector_filter != NULL) ? sector_filter->MaxBuildingPower : gb.MaxBuildingPower;
		params.MaxPowerBonus = (max_p > 0) ? (max_p * 1000) : 0;
	} else {
		params.MaxPowerBonus = 0;
	}

	if (ranks_targets && any_weapon_can_damage) {
		uint32_t const active_rtti = (sector_filter != NULL) ? (sector_filter->RTTIMask & (uint32_t)effective_mask) : (uint32_t)effective_mask;
		Stance::TargetTier max_tier = Stance::TIER_UNHURTABLE;
		if (active_rtti & ((1u << RTTI_UNIT) | (1u << RTTI_AIRCRAFT) | (1u << RTTI_BUILDING))) {
			max_tier = Stance::TIER_UNIT_OR_DEFENSE;
		} else if (active_rtti & (1u << RTTI_INFANTRY)) {
			max_tier = Stance::TIER_INFANTRY;
		} else {
			max_tier = Stance::TIER_STRUCTURE;
		}
		params.MaxTierBonus = Stance::Target_Tier_Bonus(max_tier);
	} else {
		params.MaxTierBonus = 0;
	}

	params.DistanceInCells = !has_firing_coord || dist_in_cells;
	return(params);
}
