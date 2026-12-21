/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "sidebarorder.h"

#include "_rules.h"
#include "airctype.h"
#include "builtype.h"
#include "category.hh"
#include "ccini.h"
#include "gamemode.h"
#include "house.h"
#include "houstype.h"
#include "infatype.h"
#include "rules.h"
#include "side.hh"
#include "sidebar.h"
#include "speed.hh"
#include "suprtype.h"
#include "techtype.h"
#include "unittype.h"

#include <string>
#include <unordered_map>
#include <vector>


namespace {

std::vector<BuildOrder::Pair> Counterparts;
std::unordered_map<std::string, BuildOrder::GroupType> GroupOverrides;


std::string Upper(char const * name)
{
	std::string text = (name != nullptr) ? name : "";
	for (char & c : text) {
		c = (char)toupper((unsigned char)c);
	}
	return(text);
}


BuildOrder::CategoryKind Category_Kind(CategoryType category)
{
	switch (category) {
		case CATEGORY_SOLDIER: return(BuildOrder::CAT_SOLDIER);
		case CATEGORY_VIP: return(BuildOrder::CAT_VIP);
		case CATEGORY_RECON: return(BuildOrder::CAT_RECON);
		case CATEGORY_AFV:
		case CATEGORY_IFV: return(BuildOrder::CAT_COMBAT);
		case CATEGORY_ARTY: return(BuildOrder::CAT_ARTILLERY);
		case CATEGORY_SUPPORT: return(BuildOrder::CAT_SUPPORT);
		case CATEGORY_TRANSPORT: return(BuildOrder::CAT_TRANSPORT);
		case CATEGORY_AIRSUPPORT:
		case CATEGORY_AIRTRANSPORT: return(BuildOrder::CAT_AIR);
		case CATEGORY_CIVILIAN: return(BuildOrder::CAT_CIVILIAN);
		default: return(BuildOrder::CAT_NONE);
	}
}


bool Is_Armed(TechnoTypeClass const * type)
{
	WeaponDataStruct const * weapon = type->Get_Weapon(0);
	return(weapon != NULL && weapon->Weapon != NULL);
}


bool Grants_Superweapon(SuperWeaponType super)
{
	if (super == SUPER_NONE) return(false);
	if ((unsigned)super >= (unsigned)SuperWeaponTypes.Count()) return(true);
	return(!SuperWeaponTypes[super]->IsSupportPower);
}


bool In_List(TypeList<int> const & list, int id)
{
	for (int i = 0; i < list.Count(); i++) {
		if (list[i] == id) return(true);
	}
	return(false);
}


BuildOrder::GroupType Derived_Group(TechnoTypeClass const * type)
{
	RTTIType const rtti = type->Fetch_RTTI();

	if (rtti == RTTI_BUILDINGTYPE) {
		BuildingTypeClass const * b = (BuildingTypeClass const *)type;
		int const id = type->Fetch_Heap_ID();
		BuildOrder::BuildingTraits t;
		t.IsDefenceTab = ::Is_Defense_Building(id);
		t.IsWall = b->IsWall || b->IsGate || b->IsLaserFence || b->IsLaserFencePost || b->IsFirestormWall || b->ToTile != NULL;
		t.IsSuperweapon = Grants_Superweapon(b->SuperWeapon) || Grants_Superweapon(b->SuperWeapon2) || b->IsNukeSilo || b->IsICBMLauncher || b->IsEMPulseCannon;
		t.IsDefenceSupport = b->IsSensorArray || b->IsCloakGenerator || _stricmp(b->IniName, "GALITE") == 0;
		t.IsProduction = b->ToBuild != RTTI_NONE || b->IsConstructionYard || b->IsHelipad || b->IsAirstrip;
		t.IsPowerPlant = b->Power > 0;
		t.IsEconomy = b->IsRefinery || b->IsWeeder || b->Capacity > 0;
		t.IsTech = b->IsRadar || In_List(Rule->PrerequisiteRadar, id) || In_List(Rule->PrerequisiteTech, id);
		return(BuildOrder::Building_Group(t));
	}

	BuildOrder::UnitTraits t;
	t.IsInfantry = (rtti == RTTI_INFANTRYTYPE);
	t.IsAircraft = (rtti == RTTI_AIRCRAFTTYPE);
	t.IsNaval = (type->Speed == SPEED_FLOAT);
	t.IsArmed = Is_Armed(type);
	t.Category = Category_Kind(type->Category);
	t.IsBaseUnit = type->DeploysInto != NULL && type->DeploysInto->IsConstructionYard;
	if (rtti == RTTI_UNITTYPE) {
		UnitTypeClass const * u = (UnitTypeClass const *)type;
		t.IsHarvester = u->IsToHarvest || u->IsToVeinHarvest;
	}
	return(BuildOrder::Unit_Group(t));
}

}


void Sidebar_Order_Reset(void)
{
	Counterparts.clear();
	GroupOverrides.clear();
}


/// <summary>
/// Adds the counterpart pairs and group overrides an overlay names. Later overlays add to, and for
/// a repeated name replace, what earlier ones set.
/// </summary>
void Sidebar_Order_Read(CCINIClass const & ini)
{
	static char const COUNTERPARTS[] = "SidebarCounterparts";
	static char const GROUPS[] = "SidebarGroups";
	char value[64];

	int const pairs = ini.Entry_Count(COUNTERPARTS);
	for (int i = 0; i < pairs; i++) {
		char const * gdi = ini.Get_Entry(COUNTERPARTS, i);
		if (gdi == NULL || ini.Get_String(COUNTERPARTS, gdi, "", value, sizeof(value)) <= 0) continue;
		std::string const gdi_name = Upper(gdi);
		std::string const nod_name = Upper(value);
		bool replaced = false;
		for (BuildOrder::Pair & pair : Counterparts) {
			if (pair.Gdi == gdi_name) {
				pair.Nod = nod_name;
				replaced = true;
			}
		}
		if (!replaced) {
			Counterparts.push_back({gdi_name, nod_name});
		}
	}

	int const groups = ini.Entry_Count(GROUPS);
	for (int i = 0; i < groups; i++) {
		char const * name = ini.Get_Entry(GROUPS, i);
		if (name == NULL || ini.Get_String(GROUPS, name, "", value, sizeof(value)) <= 0) continue;
		BuildOrder::GroupType const group = BuildOrder::Group_From_Name(value);
		if (group != BuildOrder::GROUP_COUNT) {
			GroupOverrides[Upper(name)] = group;
		}
	}
}


BuildOrder::Key Sidebar_Order_Key(TechnoTypeClass const * type)
{
	BuildOrder::Key key;
	if (type == NULL) {
		key.Group = BuildOrder::GROUP_COUNT;
		return(key);
	}
	auto found = GroupOverrides.find(Upper(type->Name()));
	key.Group = (found != GroupOverrides.end()) ? found->second : Derived_Group(type);
	key.TechLevel = type->Level;
	key.Cost = type->Cost;
	key.Kind = type->Fetch_RTTI();
	key.Index = type->Fetch_Heap_ID();
	key.HasExplicitSortOrder = type->HasCameoSortOrder;
	key.ExplicitSortOrder = type->CameoSortOrder;
	return(key);
}


char const * Sidebar_Own_Counterpart(TechnoTypeClass const * type, HouseClass const * house)
{
	if (type == NULL || house == NULL || house->Class == NULL || Counterparts.empty()) {
		return(nullptr);
	}
	bool const is_nod = house->ActLike == HOUSE_BAD || house->Class->Side == SIDE_NOD || house->Class->House == HOUSE_BAD;
	bool const is_gdi = !is_nod && (house->Class->Side == SIDE_GDI || house->ActLike == HOUSE_GOOD || house->Class->House == HOUSE_GOOD);
	if (!is_nod && !is_gdi) {
		return(nullptr);
	}
	return(BuildOrder::Own_Counterpart(Counterparts, type->Name(), is_nod));
}


static bool Is_Structure_Prerequisite(TechnoTypeClass const * type)
{
	if (type->Fetch_RTTI() != RTTI_BUILDINGTYPE) {
		return(false);
	}
	int const id = type->Fetch_Heap_ID();
	auto names = [id](TechnoTypeClass const * other) {
		return(other != NULL && other->Level != -1 && !other->IsUnbuildable && In_List(other->Prerequisite, id));
	};
	for (int i = 0; i < BuildingTypes.Count(); i++) {
		if (names(BuildingTypes[i])) return(true);
	}
	for (int i = 0; i < UnitTypes.Count(); i++) {
		if (names(UnitTypes[i])) return(true);
	}
	for (int i = 0; i < InfantryTypes.Count(); i++) {
		if (names(InfantryTypes[i])) return(true);
	}
	for (int i = 0; i < AircraftTypes.Count(); i++) {
		if (names(AircraftTypes[i])) return(true);
	}
	return(false);
}


bool Sidebar_Counterpart_May_Hide(TechnoTypeClass const * type)
{
	if (type == NULL) {
		return(false);
	}
	bool const is_factory = type->Fetch_RTTI() == RTTI_BUILDINGTYPE && ((BuildingTypeClass const *)type)->ToBuild != RTTI_NONE;
	return(BuildOrder::May_Hide(GameModes::Active().DualFaction, is_factory, Is_Structure_Prerequisite(type)));
}


std::vector<BuildOrder::Pair> const & Sidebar_Counterparts(void)
{
	return(Counterparts);
}
