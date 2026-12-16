/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "survivorcrates.h"

#include "_map.h"
#include "_rules.h"
#include "aifix.h"
#include "aivision.h"
#include "building.h"
#include "conquer.h"
#include "coord.h"
#include "globals.h"
#include "gamemode.h"
#include "house.h"
#include "houstype.h"
#include "msglist.h"
#include "rules.h"
#include "session.h"
#include "startdelivery.h"
#include "super.h"
#include "suprtype.h"
#include "techno.h"
#include "weapon.h"

#include <cstdio>


namespace {

SuperWeaponType Kind_Of(CrateType crate)
{
	switch (crate) {
		case CRATE_ION_CANNON:		return(SUPER_ION_CANNON);
		case CRATE_MULTI_MISSILE:	return(SUPER_MULTI_MISSILE);
		case CRATE_CHEM_MISSILE:	return(SUPER_CHEM_MISSILE);
		default:					return(SUPER_NONE);
	}
}


// SuperClass::Place launches a one-time missile as this weapon's projectile from the map edge.
bool Has_Launcher(SuperWeaponType kind)
{
	if (kind != SUPER_MULTI_MISSILE && kind != SUPER_CHEM_MISSILE) return(true);
	WeaponType const launcher = WeaponTypeClass::From_Name(kind == SUPER_CHEM_MISSILE ? "ChemLauncher" : "MultiLauncher");
	return(launcher != WEAPON_NONE && Weapons[launcher]->Bullet != NULL && Weapons[launcher]->WarheadPtr != NULL);
}


// The first super weapon type of that kind in the active rules that can be aimed and launched
// without a building, in type order.
SuperWeaponTypeClass * Type_Of(CrateType crate)
{
	SuperWeaponType const kind = Kind_Of(crate);
	if (kind == SUPER_NONE || !Has_Launcher(kind)) return(NULL);
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		SuperWeaponTypeClass * type = SuperWeaponTypes[index];
		if (type != NULL && type->Type == kind && !type->IsSupportPower && type->Action != ACTION_NONE) {
			return(type);
		}
	}
	return(NULL);
}


SuperClass * Weapon_Of(CrateType crate, HouseClass const * house)
{
	SuperWeaponTypeClass * type = Type_Of(crate);
	if (type == NULL || house == NULL || type->HeapID < 0 || type->HeapID >= house->SuperWeapon.Count()) {
		return(NULL);
	}
	return(house->SuperWeapon[type->HeapID]);
}


bool Is_Target(TechnoClass const * techno, HouseClass const * house)
{
	if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->House == NULL) return(false);
	if (techno->House->IsDefeated || techno->House->Class->IsMultiplayPassive) return(false);
	if (house->Is_Ally(techno->House) || techno->Cloak == CLOAKED || StartDelivery::Is_Carrier(techno)) return(false);
	if (techno->RTTI == RTTI_BUILDING && ((BuildingClass const *)techno)->Class->IsIndestructible) return(false);
	if (AIFix::Super_Weapons_Need_Vision() && !AIVision::Is_Known(techno, house)) return(false);
	return(true);
}

}	// namespace


bool SurvivorCrates::Active(void)
{
	return(Session.Type != GAME_NORMAL && GameModes::Active().SoleSurvivor);
}


bool SurvivorCrates::Is_Super_Crate(CrateType crate)
{
	return(Kind_Of(crate) != SUPER_NONE);
}


int SurvivorCrates::Share(CrateType crate, HouseClass const * house)
{
	if (!Active() || CrateShares[crate] <= 0) return(0);
	SuperClass const * super = Weapon_Of(crate, house);
	if (super == NULL || super->Is_Present()) return(0);
	return(CrateShares[crate]);
}


bool SurvivorCrates::Grant(CrateType crate, HouseClass * house)
{
	SuperClass * super = Weapon_Of(crate, house);
	if (super == NULL || super->Is_Present()) return(false);

	bool const player = house == PlayerPtr;
	super->Enable(true, false, false);
	if (!super->Is_Ready()) return(false);

	// Announces the ready voice once; Enable with the player flag would also say "charging".
	super->Forced_Charge(player);

	if (player) {
		Map.Add(RTTI_SPECIAL, super->Class->HeapID);
		Map.Column[1].Flag_To_Redraw();

		char const * name = super->Class->Full_Name();
		if (name == NULL || name[0] == '\0') name = super->Class->Name();
		char buffer[64];
		std::snprintf(buffer, sizeof(buffer), "Crate: %s", name);
		Session.Messages.Add_Message(NULL, 0, buffer, house->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
	return(true);
}


bool SurvivorCrates::AI_Fire(HouseClass * house, SuperClass * super)
{
	if (!Active()) return(false);
	if (house == NULL || house->IsDefeated || super == NULL || !super->Is_Ready()) return(true);

	int const cluster = 2 * CELL_LEPTON_W;
	int const safety = 3 * CELL_LEPTON_W;

	TechnoClass const * best = NULL;
	int best_count = 0;
	for (int i = 0; i < Technos.Count(); i++) {
		TechnoClass const * techno = Technos[i];
		if (!Is_Target(techno, house)) continue;
		Coord const center = techno->Center_Coord();

		int count = 0;
		bool friendly = false;
		for (int j = 0; j < Technos.Count() && !friendly; j++) {
			TechnoClass const * other = Technos[j];
			if (other == NULL || !other->IsActive || other->IsInLimbo || other->House == NULL) continue;
			int const distance = Distance(center, other->Center_Coord());
			if (house->Is_Ally(other->House)) {
				if (distance <= safety) friendly = true;
			} else if (distance <= cluster && Is_Target(other, house)) {
				count++;
			}
		}
		if (!friendly && count > best_count) {
			best = techno;
			best_count = count;
		}
	}

	if (best != NULL) {
		Cell const cell = best->Center_Coord().As_Cell();
		if (cell != CELL_NONE) {
			house->Place_Special_Blast((SuperWeaponType)house->SuperWeapon.ID(super), cell);
		}
	}
	return(true);
}
