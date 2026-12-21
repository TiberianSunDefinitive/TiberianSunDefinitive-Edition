/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "defenceresponse.h"

#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "loco.h"
#include "map.h"
#include "rules.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include "fear.hh"

#include <algorithm>
#include <cstdlib>

namespace
{
	// A responder chasing the attacker gives up this many cells beyond the response range.
	constexpr int LEASH_EXTRA_CELLS = 4;

	bool Is_Idle_Or_Returning(FootClass const * foot)
	{
		if (foot->TarCom != NULL || foot->Team != NULL || foot->IsHoldingHill) {
			return(false);
		}
		if (foot->DefencePost != Cell(0, 0)) {
			return(foot->Mission == MISSION_GUARD_AREA);
		}
		return(foot->Mission == MISSION_GUARD && foot->MissionQueue == MISSION_NONE && foot->NavCom == NULL && !foot->Locomotion->Is_Moving());
	}

	// Harvesters, engineers, spies, thieves and healers keep their jobs; deploying to fire is the owner's decision.
	bool Has_Other_Job(FootClass const * foot)
	{
		if (foot->RTTI == RTTI_UNIT) {
			UnitTypeClass const * type = static_cast<UnitClass const *>(foot)->Class;
			return(type->IsToHarvest || type->IsToVeinHarvest || type->IsDeployToFire);
		}
		InfantryTypeClass const * type = static_cast<InfantryClass const *>(foot)->Class;
		return(type->IsEngineer || type->IsAgent || type->IsThief || type->IsCapture);
	}

	bool Can_Hurt(FootClass const * foot, TechnoClass const * enemy)
	{
		int const which = foot->What_Weapon_Should_I_Use((AbstractClass *)enemy);
		WeaponTypeClass const * weapon = foot->Get_Class_Weapon_Data(which)->Weapon;
		if (weapon == NULL || weapon->WarheadPtr == NULL || weapon->Bullet == NULL || foot->Combat_Damage(which) <= 0) {
			return(false);
		}
		if (weapon->WarheadPtr->Armor_Modifier(enemy->TClass->Armor) <= 0.0) {
			return(false);
		}
		return(enemy->In_Air() ? weapon->Bullet->IsAntiAircraft : weapon->Bullet->IsAntiGround);
	}

	void Consider(FootClass * foot, BuildingClass const * building, TechnoClass * enemy, int reach)
	{
		if (foot == NULL || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || foot->House == NULL) {
			return;
		}
		if (!foot->House->Is_Human_Player() || !foot->House->Is_Ally(building->House) || foot->House->Is_Ally(enemy->House)) {
			return;
		}
		// An order from the owner during a response leaves the post behind.
		if (foot->DefencePost != Cell(0, 0) && foot->Mission != MISSION_GUARD_AREA && foot->MissionQueue != MISSION_GUARD_AREA) {
			foot->DefencePost = Cell(0, 0);
		}
		if (!Is_Idle_Or_Returning(foot) || Has_Other_Job(foot) || foot->IsTethered || !foot->Is_Weapon_Equipped()) {
			return;
		}
		if (foot->HealthRatio < Rule->DefenceResponseHealth) {
			return;
		}
		if (foot->Distance(building) > reach || foot->Distance(enemy) > reach) {
			return;
		}
		if (!Can_Hurt(foot, enemy)) {
			return;
		}
		if (!enemy->In_Air()) {
			Cell const from = foot->Destination_Coord().As_Cell();
			Cell const to = enemy->Center_Coord().As_Cell();
			if (!Map.In_Radar(to) || !Map.Is_Same_Cell_Zone(from, to, foot->TClass->MZone, foot->Is_Moving_Onto_Bridge(), Map[to].IsUnderBridge, false)) {
				return;
			}
		}

		if (foot->DefencePost == Cell(0, 0)) {
			foot->DefencePost = foot->PositionCoord.As_Cell();
		}
		if (foot->Mission != MISSION_GUARD_AREA) {
			foot->Assign_Mission(MISSION_GUARD_AREA);
		}
		foot->ArchiveTarget = &Map[foot->DefencePost];
		foot->Assign_Target(enemy);
	}
}


void DefenceResponse::Structure_Attacked(BuildingClass * building, TechnoClass * enemy)
{
	if (Rule->DefenceResponse <= 0 || building == NULL || enemy == NULL || !building->IsActive || !enemy->IsActive) {
		return;
	}
	if (!enemy->Is_Foot() || enemy->House == NULL || building->House == NULL || building->Class->IsInsignificant) {
		return;
	}

	bool any = false;
	for (int index = 0; index < Houses.Count() && !any; index++) {
		HouseClass const * house = Houses[index];
		any = house != NULL && house->Is_Human_Player() && house->Is_Ally(building->House) && !house->Is_Ally(enemy->House);
	}
	if (!any) {
		return;
	}

	int const reach = Rule->DefenceResponse * CELL_LEPTON;
	for (int index = 0; index < Units.Count(); index++) {
		Consider(Units[index], building, enemy, reach);
	}
	for (int index = 0; index < Infantry.Count(); index++) {
		Consider(Infantry[index], building, enemy, reach);
	}
}


int DefenceResponse::Responder_AI(FootClass * foot)
{
	if (!Map.In_Radar(foot->DefencePost)) {
		foot->DefencePost = Cell(0, 0);
		return(0);
	}
	CellClass * post = &Map[foot->DefencePost];

	// Another guard-area order from the owner moves the guard point and ends the response.
	if (Rule->DefenceResponse <= 0 || foot->ArchiveTarget != post || foot->Team != NULL) {
		foot->DefencePost = Cell(0, 0);
		return(0);
	}

	int const delay = std::max(1, foot->Current_Mission_Control().Normal_Delay());
	Cell const here = foot->PositionCoord.As_Cell();
	int const away = std::max(std::abs(here.X - foot->DefencePost.X), std::abs(here.Y - foot->DefencePost.Y));

	if (foot->TarCom != NULL) {
		if (away > Rule->DefenceResponse + LEASH_EXTRA_CELLS) {
			foot->Assign_Target(NULL);
			foot->Assign_Destination(post);
		} else {
			foot->Approach_Target();
		}
		return(delay);
	}

	if (foot->IsFiring) {
		return(1);
	}

	if (away > 1) {
		if (foot->NavCom == NULL && !foot->Locomotion->Is_Moving()) {
			foot->Assign_Destination(post);
		}
		return(delay);
	}

	if (foot->NavCom != NULL || foot->Locomotion->Is_Moving()) {
		return(delay);
	}

	foot->DefencePost = Cell(0, 0);
	foot->ArchiveTarget = NULL;
	foot->Assign_Mission(MISSION_GUARD);
	return(1);
}


void DefenceResponse::Shell_Landed(Coord const & coord, BulletTypeClass const * btype, TechnoClass const * firer)
{
	int const radius = Rule->ArtilleryDucking;
	if (radius <= 0 || btype == NULL || !btype->IsArcing || firer == NULL || firer->RTTI == RTTI_INFANTRY) {
		return;
	}

	Cell const center = coord.As_Cell();
	for (int y = -radius; y <= radius; y++) {
		for (int x = -radius; x <= radius; x++) {
			if (x * x + y * y > radius * radius) {
				continue;
			}
			Cell const cell(center.X + x, center.Y + y);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			for (int bridge = 0; bridge < 2; bridge++) {
				for (ObjectClass * object = Map[cell].Cell_Occupier(bridge != 0); object != NULL; object = object->Next) {
					if (object->RTTI != RTTI_INFANTRY || !object->IsActive || object->Strength <= 0) {
						continue;
					}
					InfantryClass * infantry = static_cast<InfantryClass *>(object);
					if (infantry->Class->IsFearless || infantry->Class->IsDoggie || infantry->Has_Ability(ABILITY_FEARLESS)) {
						continue;
					}
					if (infantry->Fear < FEAR_SCARED) {
						infantry->Fear = FEAR_SCARED;
					}
				}
			}
		}
	}
}
