/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/SUPER.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SUPER.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 07/28/95                                                     *
 *                                                                                             *
 *                  Last Update : October 11, 1996 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   SuperClass::AI -- Process the super weapon AI.                                            *
 *   SuperClass::Anim_Stage -- Fetches the animation stage for this super weapon.              *
 *   SuperClass::Discharged -- Handles discharged action for special super weapon.             *
 *   SuperClass::Enable -- Enable this super special weapon.                                   *
 *   SuperClass::Forced_Charge -- Force the super weapon to full charge state.                 *
 *   SuperClass::Impatient_Click -- Called when player clicks on unfinished super weapon.      *
 *   SuperClass::Recharge -- Starts the special super weapon recharging.                       *
 *   SuperClass::Remove -- Removes super weapon availability.                                  *
 *   SuperClass::SuperClass -- Constructor for special super weapon objects.                   *
 *   SuperClass::Suspend -- Suspend the charging of the super weapon.                          *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"

#include "super.h"
#include "flare.h"

#include "_map.h"
#include "_rules.h"
#include "_weapon.h"
#include "aifix.h"	// tactics-2441
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "cheats.h"
#include "crc.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "incdec.h"
#include "infantry.h"
#include "infatype.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "explored.h"
#include "foot.h"
#include "gamemode.h"
#include "goptions.h"
#include "techcapture.h"
#include "techtype.h"
#include "inline.h"
#include "ion.h"
#include "ionblast.h"
#include "language/language.h"
#include "mouse.h"
#include "rangering.h"
#include "rulegate.h"
#include "supercost.h"
#include "superdeploy.h"
#include "supportcheck.h"
#include "vehdroppod.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scanwave.h"
#include "scenario.h"
#include "session.h"
#include "spatialaudio.h"
#include "sun.h"
#include "suprtype.h"
#include "swizzle.h"
#include "tracker.h"
#include "unit.h"
#include "unitchatter.h"
#include "vector.h"
#include "voc.h"
#include "vox.h"
#include "weapon.h"

#include <algorithm>
#include <climits>
#include <cstdio>


/// <summary>
/// The line spoken when a weapon turns ready: its RechargeVoice=, or the Definitive Edition line
/// for a Hunter-Seeker, which the original rules leave silent.
/// </summary>
static VoxType Ready_Voice(SuperWeaponTypeClass const * type)
{
	if (type->VoxRecharge == VOX_NONE && type->Type == SUPER_HUNTER_SEEKER) {
		return(VOX_HUNTER_SEEKER_READY);
	}
	return(type->VoxRecharge);
}


/// <summary>
/// Speaks a warning about a house's super weapon to the local player when that house is a rival
/// (or to an observer), as the original missile launch warning is spoken. Presentation only.
/// </summary>
static void Speak_To_Rivals(SuperWeaponTypeClass const * type, HouseClass const * house, VoxType voice)
{
	if (type != NULL && !type->Shows_In_Alert_List()) {
		return;
	}
	if (PlayerPtr == NULL || house == NULL || house == PlayerPtr) {
		return;
	}
	if (!PlayerPtr->IsObserver && PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr)) {
		return;
	}
	Speak(voice);
}


/// <summary>
/// Posts "<power>: <text>" to the local player's message list. Presentation only.
/// </summary>
void SuperClass::Support_Notice(SuperWeaponTypeClass const * type, char const * text)
{
	if (PlayerPtr == NULL || type == NULL || text == NULL || text[0] == '\0') {
		return;
	}
	char line[128];
	std::snprintf(line, sizeof(line), "%s: %s", type->Full_Name(), text);
	Session.Messages.Add_Message(NULL, 0, line, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
		int(Rule->MessageDelay * TICKS_PER_MINUTE));
}


// The call Discharged is placing: a share of it that fails at once is gathered here and given back after the
// charge was spent, since Place runs before the power starts recharging. Only ever set inside Discharged.
static SuperClass * _Placing = NULL;
static int _PlacingParts = 0;
static int _PlacingOf = 0;


// The house's own copy of a power, or NULL.
static SuperClass * Support_Power_Of_House(SuperWeaponTypeClass const * type, HouseClass * house)
{
	if (type == NULL || house == NULL || (int)type->HeapID < 0 || (int)type->HeapID >= house->SuperWeapon.Count()) {
		return(NULL);
	}
	SuperClass * super = house->SuperWeapon[type->HeapID];
	return(super != NULL && super->Class == type ? super : NULL);
}


// Gives a house back the money and the charge of the share `parts` of `of` of a support power call that did not
// deliver, and tells its player. Everything follows synced state only, so every machine refunds alike.
static void Support_Refund(SuperWeaponTypeClass const * type, HouseClass * house, int amount, int parts, int of, char const * why)
{
	if (type == NULL || house == NULL || (amount <= 0 && parts <= 0)) {
		return;
	}
	if (amount > 0) {
		house->Refund_Money(amount);
	}
	bool charge = false;
	if (parts > 0 && of > 0) {
		SuperClass * super = Support_Power_Of_House(type, house);
		if (super != NULL && super == _Placing) {
			_PlacingParts += parts;
			_PlacingOf = of;
			charge = true;
		} else if (super != NULL) {
			super->Restore_Charge(parts, of);
			charge = true;
		}
	}
	DebugString("Support power %s of %s refunded %d credits and %d/%d of its charge: %s\n", type->Name(), (char const *)house->IniName,
		std::max(amount, 0), charge ? parts : 0, of, why);
	if (house == PlayerPtr) {
		char text[64];
		if (amount > 0) {
			std::snprintf(text, sizeof(text), charge ? "%d credits and charge refunded" : "%d credits refunded", amount);
		} else {
			std::snprintf(text, sizeof(text), "charge refunded");
		}
		SuperClass::Support_Notice(type, text);
	}
}


/// <summary>
/// Default constructor for the super weapon objects.
/// This routine creates a blank super weapon with no type and no owning house, and adds
/// it to the global super weapon list.
/// </summary>
SuperClass::SuperClass(void) :
	Class(NULL),
	House(NULL),
	Control(0),
	NeedsBuilding(true),
	IsPresent(false),
	IsOneTime(false),
	IsReady(false),
	IsSuspended(false),
	ChargeDrainState(SUSPENDED),
	ScanCoord(0, 0, 0),
	ScanRadius(0),
	ScanFrame(-1),
	ScanFrames(0),
	ScanUnmapped(-1)
{
	SuperWeapons.Add(this);
}


/***********************************************************************************************
 * SuperClass::SuperClass -- Constructor for special super weapon objects.                     *
 *                                                                                             *
 *    This is the constructor for the super weapons.                                           *
 *                                                                                             *
 * INPUT:   recharge    -- The recharge delay time (in game frames).                           *
 *                                                                                             *
 *          charging    -- Voice to announce that the weapon is charging.                      *
 *                                                                                             *
 *          ready       -- Voice to announce that the weapon is fully charged.                 *
 *                                                                                             *
 *          impatient   -- Voice to announce current charging state.                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
SuperClass::SuperClass(SuperWeaponTypeClass * type, HouseClass * owner) :
	Class(type),
	House(owner),
	Control(0),
	OldStage(-1),
	NeedsBuilding(true),
	IsPresent(false),
	IsOneTime(false),
	IsReady(false),
	IsSuspended(false),
	ChargeDrainState(SUSPENDED),
	ScanCoord(0, 0, 0),
	ScanRadius(0),
	ScanFrame(-1),
	ScanFrames(0),
	ScanUnmapped(-1)
{
	Create_ID();
	SuperWeapons.Add(this);
	AbstractTypePtrTracker.Add(this);
	HousePtrTracker.Add(this);
}


/// <summary>
/// Destructor for the super weapon objects.
/// This routine unhooks the super weapon from the global super weapon list and from the
/// trackers that watch its weapon type and its owning house.
/// </summary>
SuperClass::~SuperClass(void)
{
	SuperWeapons.Delete(this);
	AbstractTypePtrTracker.Delete(this);
	HousePtrTracker.Delete(this);
}


/***********************************************************************************************
 * SuperClass::Suspend -- Suspend the charging of the super weapon.                            *
 *                                                                                             *
 *    This will temporarily put on hold the charging of the special weapon. This might be the  *
 *    result of insufficient power.                                                            *
 *                                                                                             *
 * INPUT:   on -- Should the weapon charging be suspended? Else, it will unsuspend.            *
 *                                                                                             *
 * OUTPUT:  Was the weapon suspend state changed?                                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SuperClass::Suspend(bool on)
{
	if (IsPresent && !IsOneTime && on != IsSuspended && NeedsBuilding) {
		if (!on && !Class->IsManualControl) {
			Control.Start();
		} else {
			Control.Stop();
		}
		IsSuspended = on;
		if (Class->UseChargeDrain) {
			if (on) {
				ChargeDrainState = SUSPENDED;
				House->Deactivate_Firestorm();
			} else {
				ChargeDrainState = CHARGING;
				IsReady = false;
				Control = Class->RechargeTime;
			}
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * SuperClass::Enable -- Enable this super special weapon.                                     *
 *                                                                                             *
 *    This routine is called when the special weapon needs to be activated. This is used for   *
 *    both the normal super weapons and the special one-time super weapons (from crates).      *
 *                                                                                             *
 * INPUT:   onetime  -- Is this a special one time super weapon?                               *
 *                                                                                             *
 *          player   -- Is this weapon for the player? If true, then there might be a voice    *
 *                      announcement of this weapon's availability.                            *
 *                                                                                             *
 *          quiet    -- Request that the weapon start in suspended state (quiet mode).         *
 *                                                                                             *
 * OUTPUT:  Was the special super weapon enabled? Failure might indicate that the weapon was   *
 *          already available.                                                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SuperClass::Enable(bool onetime, bool player, bool quiet)
{
	if (!IsPresent) {
		IsPresent = true;
		IsOneTime = onetime;
		bool retval = false;
		if (Class->IsManualControl) {
			OldStage = -1;
			Control = Class->RechargeTime;
			Control.Stop();
		} else {
			retval = Recharge(player && !quiet);
		}
		if (IsOneTime) Forced_Charge(player);
		if (quiet) Suspend(true);
		if (!onetime && Frame > 2) {
			VoxType charging = VOX_NONE;
			switch (Class->Type) {
				case SUPER_ION_CANNON: charging = VOX_ENEMY_ION_CHARGING; break;
				case SUPER_MULTI_MISSILE: charging = VOX_ENEMY_CLUSTER_CHARGING; break;
				case SUPER_CHEM_MISSILE: charging = VOX_ENEMY_CHEM_CHARGING; break;
				case SUPER_EM_PULSE: charging = VOX_ENEMY_EMP_CHARGING; break;
				default: break;
			}
			if (charging != VOX_NONE) {
				Speak_To_Rivals(Class, House, charging);
			}
		}
		return(retval);
	}
	return(false);
}


/***********************************************************************************************
 * SuperClass::Remove -- Removes super weapon availability.                                    *
 *                                                                                             *
 *    Call this routine when the super weapon should be removed because of some outside        *
 *    force. For one time special super weapons, they can never be removed except as the       *
 *    result of discharging them.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Was the special weapon removed and disabled?                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SuperClass::Remove(void)
{
	if (IsPresent) {
		IsReady = false;
		IsPresent = false;
		if (Class->UseChargeDrain) {
			House->Deactivate_Firestorm();
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * SuperClass::Recharge -- Starts the special super weapon recharging.                         *
 *                                                                                             *
 *    This routine is called when the special weapon is allowed to recharge. Suspension will   *
 *    be disabled and the animation process will begin.                                        *
 *                                                                                             *
 * INPUT:   player   -- Is this for a player owned super weapon? If so, then a voice           *
 *                      announcement might be in order.                                        *
 *                                                                                             *
 * OUTPUT:  Was the super weapon begun charging up?                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SuperClass::Recharge(bool player)
{
	if (IsPresent && !IsReady && !IsSuspended) {
		OldStage = -1;
		Control.Start();
		Control = Class->RechargeTime;

		if (Class->UseChargeDrain) {
			ChargeDrainState = CHARGING;
		}

#ifdef _DEBUG
		if (Special.IsSpeedBuild) {
			Control = 1;
		}
#endif

		if (player) {
			Speak(Class->VoxCharging);
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * Superclass::Discharged -- Handles discharged action for special super weapon.               *
 *                                                                                             *
 *    This routine should be called when the special super weapon has been discharged. The     *
 *    weapon will either begin charging anew or will be removed entirely -- depends on the     *
 *    one time flag for the weapon.                                                            *
 *                                                                                             *
 * INPUT:   player   -- Is this special weapon for the player? If so, then there might be a    *
 *                      voice announcement.                                                    *
 *                                                                                             *
 * OUTPUT:  Should the sidebar be reprocessed because the special weapon has been eliminated?  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SuperClass::Discharged(bool player, Cell const & cell)
{
	if (Class->UseChargeDrain) {
		if (House->Is_Human_Player() || AIFix::New_Powers(House)) {	// tactics-2441: new seats drain and conserve charge
			// Without its building, or with it switched off, the defence can only be lowered.
			if (!IsPresent || IsSuspended) {
				Deactivate_Firestorm(0, false);
				return(false);
			}
			if (ChargeDrainState == FIRESTORM_ON) {
				ChargeDrainState = READY;
				Control = Class->RechargeTime - Control.Value() / Rule->ChargeToDrainRatio;
				Deactivate_Firestorm(0, player);
				return(false);
			}
			if (ChargeDrainState == READY) {
				ChargeDrainState = FIRESTORM_ON;
				Control = (Class->RechargeTime - Control.Value()) * Rule->ChargeToDrainRatio;
				Place(cell, player);
				return(false);
			}
		} else {
			if (House->FirestormDefenseActivated) {
				Deactivate_Firestorm(0, player);
			} else {
				Place(cell, player);
			}
		}
		return(false);
	}

	if (Control.Is_Active() && IsPresent && IsReady) {
		// An order sent just before a storm broke: nothing is spent and the charge stays.
		if (Is_Storm_Bound()) {
			if (player) {
				DebugString("Support power %s of %s at %d,%d refused: ion storm\n", Class->Name(), (char const *)House->IniName, (int)cell.X, (int)cell.Y);
				Map.IsTargettingMode = SUPER_NONE;
				if (Class->Type != SUPER_RADAR_SCAN && Is_Original_Voice_Present(VOX_00_N072)) {
					Speak(VOX_00_N072);
				}
			}
			return(false);
		}
		// The refusal for a lack of credits is the simulation's own, so a modified client cannot fire for free.
		// Every check that could stop the call once paid is made here, before the money is taken.
		int const refusal = (Class->IsSupportPower || Class->Has_Drop_Pod_Payload()) ? Class->Support_Refusal(cell, House) : SupportCheck::REFUSE_NONE;
		if (refusal != SupportCheck::REFUSE_NONE || Is_Unaffordable()) {
			if (player) {
				DebugString("Support power %s of %s at %d,%d refused: %s\n", Class->Name(), (char const *)House->IniName,
					(int)cell.X, (int)cell.Y, Is_Unaffordable() ? "not enough money" : SupportCheck::Reason(refusal));
				Map.IsTargettingMode = SUPER_NONE;
				if (Is_Unaffordable()) {
					Speak(VOX_NO_CASH);
				} else {
					Support_Notice(Class, SupportCheck::Reason(refusal));
				}
			}
			return(false);
		}
		if (Class->Cost > 0) {
			House->Spend_Money(Class->Cost);
		}
		_Placing = this;
		_PlacingParts = 0;
		_PlacingOf = 0;
		Place(cell, player);
		_Placing = NULL;
		int const failed_parts = _PlacingParts;
		int const failed_of = _PlacingOf;
		if (failed_of > 0 && failed_parts >= failed_of) {
			// Nothing of the call left: the money is back and the charge was never spent, a one-time power is kept.
			DebugString("Support power %s of %s at %d,%d: nothing was sent, the power stays ready\n", Class->Name(),
				(char const *)House->IniName, (int)cell.X, (int)cell.Y);
			return(false);
		}
		IsReady = false;
		if (IsOneTime) {
			IsOneTime = false;
			return(Remove());
		} else {
			if (Class->IsManualControl) {
				Control = Class->RechargeTime;
				OldStage = -1;
				Control.Stop();
			} else {
				Recharge(player);
			}
		}
		if (failed_parts > 0) {
			Restore_Charge(failed_parts, failed_of);
		}
	} else if (player && Class->IsSupportPower) {	// A computer house asks again every pass while its power is on hold.
		DebugString("Support power %s of %s at %d,%d refused: not ready (present %d, ready %d, timer running %d)\n", Class->Name(),
			(char const *)House->IniName, (int)cell.X, (int)cell.Y, (int)IsPresent, (int)IsReady, (int)Control.Is_Active());
	}
	return(false);
}


/***********************************************************************************************
 * SuperClass::AI -- Process the super weapon AI.                                              *
 *                                                                                             *
 *    This routine will process the charge up AI for this super weapon object. If the weapon   *
 *    has advanced far enough to change any sidebar graphic that might represent it, then      *
 *    "true" will be returned. Use this return value to intelligently update the sidebar.      *
 *                                                                                             *
 * INPUT:   player   -- Is this for the player? If it is and the weapon is now fully charged,  *
 *                      then this fully charged state will be announced to the player.         *
 *                                                                                             *
 * OUTPUT:  Was the weapon's state changed such that a sidebar graphic update will be          *
 *          necessary?                                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SuperClass::AI(bool player)
{
	/*
	 * Manifest Destiny (cheats.h): a running charge finishes at once and a running Firestorm
	 * never drains. The structure and its power are still needed.
	 */
	if (IsPresent && !IsSuspended && Control.Is_Active() && Cheats::Is_On(House, CHEAT_MANIFEST_DESTINY)) {
		if (!Class->UseChargeDrain) {
			if (!IsReady) {
				Control = 0;
			}
		} else if (ChargeDrainState == CHARGING) {
			Control = 0;
		} else if (ChargeDrainState == FIRESTORM_ON) {
			Control = Class->RechargeTime * Rule->ChargeToDrainRatio;
		}
	}

	if (IsPresent && (!IsReady || Class->UseChargeDrain) && !IsSuspended) {
		if (!Control.Is_Active()) {
			if (OldStage != -1) {
				OldStage = -1;
				return(true);
			}
		} else {
			if (Control == 0) {
				if (Class->UseChargeDrain) {
					if (ChargeDrainState == FIRESTORM_ON) {
						ChargeDrainState = CHARGING;
						IsReady = false;
						Deactivate_Firestorm(0, player);
						Control = Class->RechargeTime;
					} else {
						bool was_ready = (ChargeDrainState == READY);
						ChargeDrainState = READY;
						IsReady = true;
						if (player && !was_ready) {
							Speak(Class->VoxRecharge);
						}
					}
					return(true);
				} else {
					IsReady = true;
					if (player) {
						Speak(Ready_Voice(Class));
					}
					return(true);
				}
			} else {
				if (Anim_Stage() != OldStage) {
					OldStage = Anim_Stage();
					return(true);
				}
			}
		}
	}
	return(false);
}


/***********************************************************************************************
 * SuperClass::Anim_Stage -- Fetches the animation stage for this super weapon.                *
 *                                                                                             *
 *    This will return the current animation stage for this super weapon. The value will be    *
 *    between zero (uncharged) to ANIMATION_STAGES (fully charged). Use this value to render   *
 *    the appropriate graphic on the sidebar.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the current animation stage for this special super weapon powerup.    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *   10/11/1996 JLB : Doesn't show complete until really complete.                             *
 *=============================================================================================*/
int SuperClass::Anim_Stage(void) const
{
	if (IsPresent) {
		int stage;
		if (Class->UseChargeDrain) {
			if (ChargeDrainState == FIRESTORM_ON) {
				stage = ANIMATION_STAGES * (1-double(Class->RechargeTime*Rule->ChargeToDrainRatio-Control.Value()) / (Class->RechargeTime*Rule->ChargeToDrainRatio));
			} else {
				stage = ANIMATION_STAGES * (double(Class->RechargeTime-Control.Value()) / Class->RechargeTime);
			}
		} else {
			if (IsReady) {
				return(ANIMATION_STAGES);
			}
			stage = ANIMATION_STAGES * (double(Class->RechargeTime-Control.Value()) / Class->RechargeTime);
		}
		stage = std::min(stage, ANIMATION_STAGES-1);
		return(stage);
	}
	return(0);
}


/***********************************************************************************************
 * SuperClass::Impatient_Click -- Called when player clicks on unfinished super weapon.        *
 *                                                                                             *
 *    This routine is called when the player clicks on the super weapon icon on the sidebar    *
 *    when the super weapon is not ready yet. This results in a voice message feedback to the  *
 *    player.                                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void SuperClass::Impatient_Click(void) const
{
	if (IsReady && Is_Storm_Bound()) {
		// EVA: "Air power will be ineffective during ion storms". CABAL has no such line, and a line
		// missing from the archive would still hold the speech queue for a moment.
		if (Class->Type != SUPER_RADAR_SCAN && Is_Original_Voice_Present(VOX_00_N072)) {
			Speak(VOX_00_N072);
		}
		return;
	}
	if (!Control.Is_Active()) {
		Speak(Class->VoxSuspend);
	} else {
		Speak(Class->VoxImpatient);
	}
}


/***********************************************************************************************
 * SuperClass::Forced_Charge -- Force the super weapon to full charge state.                   *
 *                                                                                             *
 *    This routine will force the special weapon to full charge state. Call it when the weapon *
 *    needs to be instantly charged. The airstrike (when it first becomes available) is a      *
 *    good example.                                                                            *
 *                                                                                             *
 * INPUT:   player   -- Is this for the player? If true, then the full charge state will be    *
 *                      announced.                                                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
/// <summary>
/// Gives back the share `parts` of `of` of the charge a support power call spent, after part or all of the call
/// failed: that share of the recharge time comes off the wait, and a whole share makes the power ready on its
/// next AI pass (which announces it as usual). A power already ready keeps its charge; a manual-control power gets
/// a whole share back only. A paused timer (no power) stays paused. Synced state only.
/// </summary>
void SuperClass::Restore_Charge(int parts, int of)
{
	if (Class == NULL || !IsPresent || IsReady || Class->UseChargeDrain || parts <= 0 || of <= 0) {
		return;
	}
	int const left = SupportCheck::Charge_Left(Control.Value(), Class->RechargeTime, parts, of);
	if (Class->IsManualControl && left > 0) {
		return;
	}
	bool const running = Control.Is_Active();
	OldStage = -1;
	Control = left;		// Assigning starts the timer.
	if (!running && IsSuspended) {
		Control.Stop();
	}
}


void SuperClass::Forced_Charge(bool player)
{
	if (IsPresent) {
		IsReady = true;
		Control.Start();
		Control = 0;
//		IsSuspended = false;
		if (player) {
			Speak(Ready_Voice(Class));
		}
		if (Class->UseChargeDrain) {
			ChargeDrainState = READY;
		}
	}
}


/// <summary>
/// Does the super weapon need power in order to charge?
/// </summary>
/// <returns>bool; Is this super weapon dependent upon the owner's power supply?</returns>
bool SuperClass::Is_Powered(void) const
{
	return(Class->IsPowered);
}


/// <summary>
/// Fetches the status text for the super weapon.
/// This routine is used by the sidebar to caption the super weapon's cameo with a
/// description of what it is currently up to.
/// </summary>
/// <returns>Returns with a pointer to the text to display, or NULL if the weapon has
/// nothing worth saying.</returns>
char const * SuperClass::State_String(void) const
{
	if (!IsSuspended) {
		if (Class->UseChargeDrain) {
			switch (ChargeDrainState) {
				case CHARGING:
					return(Fetch_String(TXT_CHARGING));
				case READY:
					return(Fetch_String(TXT_READY));
				case FIRESTORM_ON:
					return(Fetch_String(TXT_FIRESTORM_ON));
				default:
					return(NULL);
			}
		}
		if (IsReady && !Is_Storm_Bound() && Is_Unaffordable()) {
			return("Insufficient funds");
		}
		if (Class->Type == SUPER_HUNTER_SEEKER) {
			if (IsReady) {
				return(Fetch_String(TXT_RELEASE_THE_HOUNDS));
			} else {
				return(NULL);
			}
		}
		if (IsReady && Is_Storm_Bound()) {
			return("Ion storm");
		}
		if (IsReady) {
			return(Fetch_String(TXT_READY));
		} else {
			return(NULL);
		}
	} else {
		return(Fetch_String(TXT_HOLD));
	}
}


/// <summary>
/// Can the super weapon be fired right now?
/// This routine is used to decide whether clicking the cameo should arm the targeting
/// cursor. A suspended weapon can never be fired, no matter how charged it is.
/// </summary>
/// <returns>bool; Is the super weapon ready to be used?</returns>
bool SuperClass::Can_Place(void) const
{
	if (!IsSuspended) {
		if (Class->UseChargeDrain) {
			return(ChargeDrainState != CHARGING ? true : false);
		}
		return(IsReady && !Is_Storm_Bound());
	}
	return(false);
}


/// <summary>
/// Does firing this power cost more credits than its owner has? Reads the owner's money, so an
/// observer sees the owner's state. Discharged refuses an unaffordable order on every peer.
/// </summary>
bool SuperClass::Is_Unaffordable(void) const
{
	return(Class != NULL && House != NULL && Super_Unaffordable(Class->Cost, House->Available_Money()));
}


/// <summary>
/// Is this support power held by an ion storm? Outside the campaign the Definitive rules hold an air
/// raid or a seeding run (its aircraft would fall) and the radar scan (the radar is down) while a
/// storm rages. A drop by dropship or by tunnelling transport still comes (fly.cpp). Reads the saved
/// storm flag and the session only, so every peer agrees.
/// </summary>
bool SuperClass::Is_Storm_Bound(void) const
{
	if (Class == NULL || !Class->IsSupportPower || !Rulesets::Is_Definitive() || !IonStormClass::Is_Ion_Storm_Active()) {
		return(false);
	}
	if (Class->Type == SUPER_RADAR_SCAN) {
		return(true);
	}
	if (!Support_Arrives_From_Edge(Class)) {
		return(false);
	}
	TechnoTypeClass const * craft = (Class->Type == SUPER_SUPPORT_DROP) ? Class->Transport : Class->Aircraft;
	if (craft == NULL) {
		return(false);
	}
	return(TechCapture::Support_Craft_Storm_Bound(craft->IsHunterSeeker, craft->IsDropship, RuleGate::Ion_Storm_Rules()));
}


// A cell just past the map's edge on the side nearest the given one, along the line out from the middle.
static Cell Support_Entry_Cell(Cell const & from)
{
	Cell middle(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
	int dx = from.X - middle.X;
	int dy = from.Y - middle.Y;
	if (dx == 0 && dy == 0) {
		dy = -1;
	}
	int const length = std::max(abs(dx), abs(dy));
	Cell last = from;
	int beyond = 0;
	for (int step = 1; step < 1024; step++) {
		Cell cell(from.X + dx * step / length, from.Y + dy * step / length);
		if (!Map.In_Radar(cell)) {
			break;
		}
		last = cell;
		if (!Map.In_Local_Radar(cell) && ++beyond >= 3) {
			break;
		}
	}
	return(last);
}


// Can every passenger kind of the power step from the cell onto a neighbour that it can drive or walk on and
// that connects to the cell on the ground? Units standing there do not count: they move aside.
static bool Support_Passengers_Can_Leave(SuperWeaponTypeClass const * type, Cell const & cell)
{
	for (int index = 0; index < type->Payload.Count(); index++) {
		TechnoTypeClass const * rider = type->Payload[index];
		if (rider == NULL) {
			continue;
		}
		bool out = false;
		for (int face = FACING_N; face < FACING_COUNT && !out; face++) {
			Cell const next = Adjacent_Cell(cell, FacingType(face));
			out = Map.In_Local_Radar(next) && Map[next].Cell_Building() == NULL
				&& Map[next].Is_Clear_To_Move(rider->Speed, true, true)
				&& Map.Is_Same_Cell_Zone(cell, next, rider->MZone);
		}
		if (!out) {
			return(false);
		}
	}
	return(true);
}


// Is there room around the cell for the whole payload to get out: a cell for each vehicle and one for every five
// infantry, joined to the landing cell on the ground (a narrow canyon is fine, a cliff pocket too small is not)?
// Each kind is counted with the first passenger of that kind, its movement type and ground zone.
static bool Support_Room_To_Unload(SuperWeaponTypeClass const * type, Cell const & cell)
{
	TechnoTypeClass const * vehicle = NULL;
	TechnoTypeClass const * infantry = NULL;
	int vehicles = 0;
	int soldiers = 0;
	for (int index = 0; index < type->Payload.Count(); index++) {
		TechnoTypeClass const * rider = type->Payload[index];
		if (rider == NULL) {
			continue;
		}
		if (rider->RTTI == RTTI_INFANTRYTYPE) {
			soldiers++;
			if (infantry == NULL) infantry = rider;
		} else {
			vehicles++;
			if (vehicle == NULL) vehicle = rider;
		}
	}
	auto room = [&](TechnoTypeClass const * rider, int need) {
		auto open = [&](int x, int y) {
			Cell const next(x, y);
			return(Map.In_Local_Radar(next) && Map[next].Cell_Building() == NULL && Map[next].Is_Clear_To_Move(rider->Speed, true, true)
				&& Map.Is_Same_Cell_Zone(cell, next, rider->MZone));
		};
		return(SupportCheck::Room_Around(cell.X, cell.Y, need, open) >= need);
	};
	return((vehicle == NULL || room(vehicle, SupportCheck::Room_Needed(vehicles, 0)))
		&& (infantry == NULL || room(infantry, SupportCheck::Room_Needed(0, soldiers))));
}


/// <summary>
/// Fetches the empty cell nearest the aim (out to 8 cells) where this power's transport can set down and every
/// kind of passenger it carries can get out, or CELL_NONE. No water, cliff, bridge or hidden border; a tunnelling
/// transport also needs flat ground it can surface through (CellClass::Can_Burrow_Here), and the payload needs room
/// to unload. Reads synced state only, and the order of the search is fixed (SupportCheck::Find_Landing).
/// </summary>
Cell SuperClass::Support_Landing_Cell(SuperWeaponTypeClass const * type, Cell const & want)
{
	if (type == NULL || type->Transport == NULL) {
		return(CELL_NONE);
	}
	bool const tunnelling = type->Transport->RTTI != RTTI_AIRCRAFTTYPE;
	auto accept = [&](int x, int y) {
		Cell const cell(x, y);
		SupportCheck::LandingFacts facts;
		facts.Inside = Map.In_Local_Radar(cell);
		if (!facts.Inside) {
			return(false);
		}
		CellClass const & here = Map[cell];
		facts.Occupied = here.Cell_Solid_Occupier() != NULL;
		facts.Clear = here.Is_Clear_To_Move(SPEED_TRACK, false, false);
		facts.Bridge = here.IsUnderBridge || here.WasUnderBridge;
		facts.Burrow = !tunnelling || here.Can_Burrow_Here();
		return(SupportCheck::Landing_Ok(facts, tunnelling) && Support_Passengers_Can_Leave(type, cell) && Support_Room_To_Unload(type, cell));
	};
	int x = 0;
	int y = 0;
	if (!SupportCheck::Find_Landing(want.X, want.Y, 8, accept, x, y)) {
		return(CELL_NONE);
	}
	return(Cell(x, y));
}


Cell SuperClass::Drop_Pod_Landing_Cell(SuperWeaponTypeClass const * type, Cell const & want)
{
	if (type == NULL || !type->Has_Drop_Pod_Payload()) {
		return(CELL_NONE);
	}
	int const radius = std::max(type->Area_Radius(), 3);
	auto accept = [&](int x, int y) {
		Cell const cell(x, y);
		if (!Map.In_Local_Radar(cell)) {
			return(false);
		}
		CellClass const & here = Map[cell];
		if (here.Cell_Solid_Occupier() != NULL || here.Cell_Building() != NULL || here.IsUnderBridge || here.WasUnderBridge) {
			return(false);
		}
		for (int i = 0; i < type->Payload.Count(); i++) {
			TechnoTypeClass const * entry = type->Payload[i];
			if (entry == NULL || entry->RTTI == RTTI_AIRCRAFTTYPE) {
				continue;
			}
			if (here.Is_Clear_To_Move(entry->Speed, false, false)) {
				return(true);
			}
		}
		return(false);
	};
	int x = 0;
	int y = 0;
	if (!SupportCheck::Find_Landing(want.X, want.Y, radius, accept, x, y)) {
		return(CELL_NONE);
	}
	return(Cell(x, y));
}


// Frames a borrowed support unit may spend at rest with no destination before it is removed.
static int const SUPPORT_IDLE_LIMIT = TICKS_PER_SECOND * 60;


/// <summary>
/// Is this a unit a support power lent its owner (a raid or seeding aircraft, a drop transport)?
/// </summary>
bool SuperClass::Is_Support_Loaner(FootClass const * foot)
{
	return(foot != NULL && foot->IsALoaner && foot->Team == NULL && SuperWeaponTypeClass::Is_Support_Aircraft(foot->TClass));
}


/// <summary>
/// Fetches a cell past the map's edge on the side nearest the given cell, where a support
/// unit enters and leaves. On a map with no margin on that side the cell is inside the map.
/// </summary>
Cell SuperClass::Support_Exit_Cell(Cell const & from)
{
	return(Support_Entry_Cell(from));
}


/// <summary>
/// Fetches the cell that stands for a house's side of the map: its start waypoint, else its
/// first Construction Yard (in the order of the structure list), else the fallback cell.
/// </summary>
Cell SuperClass::Start_Side_Cell(HouseClass const * house, Cell const & fallback)
{
	if (house == NULL) {
		return(fallback);
	}
	if (house->SpawnWaypoint >= 0) {
		Cell const start = Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint);
		if (start != CELL_NONE) {
			return(start);
		}
	}
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building != NULL && building->House == house && building->Class->IsConstructionYard && !building->IsInLimbo && building->Strength > 0) {
			return(building->Center_Coord().As_Cell());
		}
	}
	return(fallback);
}


/// <summary>
/// Fetches the cell where a support power's craft enter the map when the house aims the power at
/// the target: past the edge on the house's start side (Start_Side_Arrivals), else past the edge
/// nearest the target. Reads synced state only, so the display may call it every frame.
/// </summary>
Cell SuperClass::Support_Arrival_Cell(HouseClass const * house, Cell const & target)
{
	if (!RuleGate::Start_Side_Arrivals()) {
		return(Support_Entry_Cell(target));
	}
	return(Support_Entry_Cell(Start_Side_Cell(house, target)));
}


/// <summary>
/// Do this power's units fly in from the map edge (an air raid, a seeding run, a drop by aircraft)?
/// A drop by a tunnelling transport surfaces at the target and has no entry cell.
/// </summary>
bool SuperClass::Support_Arrives_From_Edge(SuperWeaponTypeClass const * type)
{
	if (type == NULL) {
		return(false);
	}
	switch (type->Type) {
		case SUPER_AIR_RAID:
		case SUPER_SEED_TIBERIUM:
			return(type->Aircraft != NULL && type->Aircraft->RTTI == RTTI_AIRCRAFTTYPE);
		case SUPER_SUPPORT_DROP:
			return(type->Transport != NULL && type->Transport->RTTI == RTTI_AIRCRAFTTYPE);
		default:
			return(false);
	}
}


// The power sends its transport not recruitable, which tells it from the Drop-mode and Horde ships.
static bool Is_Support_Dropship(ObjectClass const * object)
{
	if (!RuleGate::Support_Dropship_Targetable() || object == NULL || !object->Is_Foot()) {
		return(false);
	}
	FootClass const * foot = (FootClass const *)object;
	return(foot->TClass->IsDropship && !foot->IsTeamRecruitable && !foot->IsAutocreateRecruitable && SuperClass::Is_Support_Loaner(foot));
}


/// <summary>
/// Is this a flying dropship a support power sent (Support_Dropship_Targetable makes it a legal
/// target)? On the ground it is not: there it is shielded (Is_Shielded_Dropship).
/// </summary>
bool SuperClass::Is_Borrowed_Dropship(ObjectClass const * object)
{
	return(Is_Support_Dropship(object) && object->In_Air());
}


/// <summary>
/// Is this a support power's dropship standing on the ground (landed and unloading, or not yet
/// lifted off)? It then takes no damage and is no legal target.
/// </summary>
bool SuperClass::Is_Shielded_Dropship(ObjectClass const * object)
{
	return(Is_Support_Dropship(object) && !object->In_Air());
}


/// <summary>
/// Removes a borrowed support unit that has had nothing to do for SUPPORT_IDLE_LIMIT frames, so
/// that none can stay on the map for good. A transport that still holds cargo is put back to
/// unloading, unless no passenger can get out where it stands: then it is removed and refunded
/// (Support_Leaves). Call once per frame from the unit's AI.
/// </summary>
/// <returns>bool; Was the unit removed? If so, the caller must stop processing it.</returns>
// Clamps a candidate seed-bomb drop coordinate back toward `center` so it stays inside playable bounds.
static Coord Clamp_Seed_Drop_Coord(Coord const & center, Coord const & candidate)
{
	if (Map.In_Local_Radar(candidate.As_Cell())) {
		Coord clamped = candidate;
		clamped.Z = Map.Get_Height_GL(clamped);
		return(clamped);
	}
	for (int step = 7; step >= 1; step--) {
		Coord probe(
			center.X + ((candidate.X - center.X) * step) / 8,
			center.Y + ((candidate.Y - center.Y) * step) / 8,
			0);
		if (Map.In_Local_Radar(probe.As_Cell())) {
			probe.Z = Map.Get_Height_GL(probe);
			return(probe);
		}
	}
	Coord fallback = center;
	fallback.Z = Map.Get_Height_GL(fallback);
	return(fallback);
}


// Computes the deterministic approach direction of a seeding pass from its map entry cell to
// `center`, so the 3 drops (-2.5, 0, +2.5 cells) remain strictly collinear and save/load invariant.
static DirType Seed_Drop_Approach(AircraftClass const * craft, Coord const & center)
{
	Cell const entry = SuperClass::Support_Arrival_Cell(craft->House, center.As_Cell());
	Coord const entry_coord(entry);
	if (Point2D(entry_coord).Distance_To(Point2D(center)) > CELL_LEPTON / 2) {
		return(Direction(entry_coord, center));
	}
	return(craft->PrimaryFacing.Current());
}


// Computes the active drop point of a 3-drop Tiberium seeding pass (-2.5 cells, 0, +2.5 cells
// along the aircraft's deterministic entry-to-target approach line centered on ArchiveTarget).
static Coord Seed_Drop_Target(AircraftClass const * craft)
{
	static int constexpr SEED_DROP_SPACING = (CELL_LEPTON * 5) / 2;
	Coord const center = craft->ArchiveTarget->Center_Coord();
	DirType const approach = Seed_Drop_Approach(craft, center);
	if (craft->Ammo >= 3) {
		DirType const back_dir((approach.As_Int() + 0x8000) & 0xFFFF);
		return(Clamp_Seed_Drop_Coord(center, Move_Coord(center, back_dir, SEED_DROP_SPACING)));
	}
	if (craft->Ammo == 1) {
		return(Clamp_Seed_Drop_Coord(center, Move_Coord(center, approach, SEED_DROP_SPACING)));
	}
	return(Clamp_Seed_Drop_Coord(center, center));
}


// Drops one seeding warhead straight down onto `drop_coord` so strafe flight physics
// cannot release it several cells short of the player's aim point, then advances to the
// next drop point (or retreats once all 3 drops have been delivered).
static void Deliver_Seed_Bomb(AircraftClass * craft, Coord const & drop_coord)
{
	if (craft == NULL) {
		return;
	}
	WeaponDataStruct const * wdata = craft->Get_Class_Weapon_Data(0);
	WeaponTypeClass const * weapon = (wdata != NULL) ? wdata->Weapon : NULL;
	int firepower = (weapon != NULL) ? weapon->Attack : 0;
	if (firepower > 0 && craft->House != NULL) {
		firepower = (int)(craft->House->FirepowerBias * craft->FirepowerBias * firepower);
	}
	if (weapon != NULL && weapon->Sound.Count() > 0) {
		Sound_Effect((VocType)weapon->Sound.Pick(craft->SoundRandomSeed), craft->PositionCoord);
	}

	AbstractClass * drop_target = Map.In_Radar(drop_coord.As_Cell())
		? (AbstractClass *)&Map[drop_coord.As_Cell()]
		: craft->ArchiveTarget;

	bool detonated = false;
	if (weapon != NULL && weapon->Bullet != NULL) {
		BulletClass * bullet = Create_Bullet(weapon->Bullet, drop_target, craft, firepower,
			weapon->WarheadPtr, weapon->MaxSpeed, weapon->Range, weapon->IsBright);
		if (bullet != NULL) {
			Coord start = drop_coord;
			int const ground = Map.Get_Height_GL(drop_coord);
			start.Z = std::max(ground + LEVEL_LEPTON_H / 2, std::min(craft->PositionCoord.Z, ground + LEVEL_LEPTON_H));
			TVelocity3D<double> const drop_vel(0.0, 0.0, -(double)std::max(80, (int)weapon->MaxSpeed));
			if (bullet->Unlimbo(start, drop_vel)) {
				detonated = true;
			} else {
				delete bullet;
			}
		}
	}
	if (!detonated && weapon != NULL && weapon->WarheadPtr != NULL) {
		Explosion_Damage(drop_coord, firepower, craft, weapon->WarheadPtr, true);
	}

	craft->Ammo = std::max(0, craft->Ammo - 1);
	craft->IdleTimer = SUPPORT_IDLE_LIMIT;

	if (craft->Ammo <= 0) {
		craft->IsToSpendAmmo = false;
		craft->ArchiveTarget = NULL;
		craft->Assign_Target(NULL);
		craft->Assign_Destination(NULL);
		craft->Assign_Mission(MISSION_RETREAT);
		craft->Commence();
	} else if (craft->ArchiveTarget != NULL) {
		Coord const next_drop = Seed_Drop_Target(craft);
		Coord air_dest = next_drop;
		if (craft->Ammo == 1) {
			DirType const fwd = Seed_Drop_Approach(craft, craft->ArchiveTarget->Center_Coord());
			air_dest = Clamp_Seed_Drop_Coord(next_drop, Move_Coord(next_drop, fwd, CELL_LEPTON * 2));
		}
		air_dest.Z = Map.Get_Height_GL(air_dest) + craft->Class->Flight_Level();
		craft->Locomotion->Move_To(air_dest);
	}
}


static bool Update_Seed_Sortie(AircraftClass * craft)
{
	if (craft == NULL) {
		return(false);
	}
	if (craft->Ammo > 0 && craft->ArchiveTarget != NULL) {
		Coord const drop_coord = Seed_Drop_Target(craft);
		int const drop_range = std::max(CELL_LEPTON / 2, craft->Locomotion->Apparent_Speed() + 16);
		int const dist2d = Point2D(craft->PositionCoord).Distance_To(Point2D(drop_coord));
		if (dist2d <= drop_range) {
			Deliver_Seed_Bomb(craft, drop_coord);
			return(craft->Ammo > 0);
		}
		if (craft->CurrentMission != MISSION_HARMLESS) {
			craft->Assign_Mission(MISSION_HARMLESS);
			craft->Assign_Target(NULL);
			craft->Assign_Destination(NULL);
			craft->Commence();
		}
		if (!craft->Locomotion->Is_Moving()) {
			Coord air_dest = drop_coord;
			air_dest.Z = Map.Get_Height_GL(drop_coord) + craft->Class->Flight_Level();
			craft->Locomotion->Move_To(air_dest);
		}
		return(true);
	}
	if (craft->Ammo == 0 && craft->CurrentMission == MISSION_HARMLESS) {
		craft->Assign_Target(NULL);
		craft->Assign_Destination(NULL);
		craft->Assign_Mission(MISSION_RETREAT);
		craft->Commence();
	}
	return(false);
}


bool SuperClass::Support_Loaner_AI(FootClass * foot)
{
	if (!Is_Support_Loaner(foot) || foot->IsInLimbo || !foot->IsActive || foot->Strength <= 0) {
		return(false);
	}

	SuperWeaponTypeClass const * power = SuperWeaponTypeClass::Support_Power_Of(foot->TClass);
	if (power != NULL && power->Type == SUPER_SEED_TIBERIUM && power->Aircraft == foot->TClass && foot->RTTI == RTTI_AIRCRAFT) {
		Update_Seed_Sortie((AircraftClass *)foot);
	}

	// Is_Moving is an aircraft's intent and stays set while it hovers, so only real motion counts.
	if (foot->NavCom != NULL || foot->Locomotion->Is_Moving_Now()) {
		foot->IdleTimer = SUPPORT_IDLE_LIMIT;
		return(false);
	}
	if (foot->IdleTimer != 0) {
		return(false);
	}

	// The idle handling of a loaner with cargo and no team is to unload, unless nobody aboard can get out here.
	if (foot->Cargo.Is_Something_Attached()) {
		if (power == NULL || power->Transport != foot->TClass || Support_Passengers_Can_Leave(power, foot->Get_Coord().As_Cell())) {
			foot->IdleTimer = SUPPORT_IDLE_LIMIT;
			foot->Enter_Idle_Mode();
			return(false);
		}
		DebugString("Support power %s: transport #%d of %s cannot unload at %d,%d and is withdrawn\n", power->Name(), foot->Fetch_ID(),
			(char const *)foot->House->IniName, (int)foot->Get_Coord().As_Cell().X, (int)foot->Get_Coord().As_Cell().Y);
	}
	Support_Leaves(foot);
	foot->Stun();
	foot->Delete_Me();
	return(true);
}


/// <summary>
/// Gives back what a support unit did not deliver, as it leaves the map or is removed: the whole price for a
/// transport of a support power that still carries its passengers, an equal share of the price for a strike or
/// seeding craft that never fired. A unit that is shot down gives nothing back. Call just before the unit is
/// deleted. Reads synced state only.
/// </summary>
void SuperClass::Support_Leaves(FootClass const * foot)
{
	if (!Is_Support_Loaner(foot) || foot->House == NULL) {
		return;
	}
	SuperWeaponTypeClass const * power = SuperWeaponTypeClass::Support_Power_Of(foot->TClass);
	if (power == NULL) {
		return;
	}
	if (power->Transport == foot->TClass) {
		// The Drop-mode and Horde ships are of the same type but recruitable; only a power's own transport was paid for.
		int const carried = power->Payload.Count();
		if (foot->Cargo.Is_Something_Attached() && !foot->IsTeamRecruitable && !foot->IsAutocreateRecruitable && carried > 0) {
			int const aboard = std::min(foot->Cargo.How_Many(), carried);
			Support_Refund(power, foot->House, SupportCheck::Cargo_Refund(power->Cost, aboard, carried), aboard, carried,
				"the transport left with passengers aboard");
		}
		return;
	}
	if (power->Aircraft == foot->TClass && foot->RTTI == RTTI_AIRCRAFT) {
		AircraftClass const * craft = (AircraftClass const *)foot;
		int const launch_ammo = (power->Type == SUPER_SEED_TIBERIUM)
			? std::max(foot->TClass->MaxAmmo, 3)
			: foot->TClass->MaxAmmo;
		if (!SupportCheck::Craft_Delivered(craft->Ammo, launch_ammo, craft->IsToSpendAmmo)) {
			Support_Refund(power, foot->House, SupportCheck::Craft_Refund(power->Cost, power->AircraftCount), 1, std::max(power->AircraftCount, 1),
				"a craft left without firing");
		}
	}
}


// The enemy object a raid strikes inside the area: when buildings_only is set only structures
// qualify; otherwise any valid enemy target qualifies, preferring the nearest target (and
// buildings on ties). Cells are scanned in a fixed order, so every machine picks the same object.
static TechnoClass * Support_Area_Target(Cell const & centre, int radius, HouseClass const * house, bool buildings_only)
{
	TechnoClass * best = NULL;
	int bestscore = INT_MAX;
	for (int dy = -radius; dy <= radius; dy++) {
		for (int dx = -radius; dx <= radius; dx++) {
			int const distance = dx * dx + dy * dy;
			Cell const cell(centre.X + dx, centre.Y + dy);
			if (distance > radius * radius || !Map.In_Local_Radar(cell)) continue;
			for (int layer = 0; layer < 2; layer++) {
				for (ObjectClass * object = Map[cell].Cell_Occupier(layer != 0); object != NULL; object = object->Next) {
					if (!object->Is_Techno()) continue;
					TechnoClass * techno = (TechnoClass *)object;
					if (!SuperWeaponTypeClass::Is_Raid_Target(techno, house, distance == 0)) continue;
					if (buildings_only && techno->RTTI != RTTI_BUILDING) continue;
					int const score = buildings_only
						? (distance + (techno->RTTI == RTTI_BUILDING ? 0 : 1000))
						: (distance * 2 + (techno->RTTI == RTTI_BUILDING ? 0 : 1));
					if (score < bestscore) {
						bestscore = score;
						best = techno;
					}
				}
			}
		}
	}
	return(best);
}


/// <summary>
/// Fetches what a support power's aircraft strikes next when its target is gone and it still
/// has ammunition: for a raid the enemy nearest the centre of the area it was sent to, else the
/// centre cell itself; NULL when the craft is not a support aircraft sent at an area.
/// </summary>
AbstractClass * SuperClass::Support_Next_Target(FootClass const * foot)
{
	if (!Is_Support_Loaner(foot) || foot->ArchiveTarget == NULL || foot->ArchiveTarget->RTTI != RTTI_CELL) {
		return(NULL);
	}
	SuperWeaponTypeClass const * power = SuperWeaponTypeClass::Support_Power_Of(foot->TClass);
	if (power == NULL || power->Aircraft != foot->TClass) {
		return(NULL);
	}
	CellClass * centre = (CellClass *)foot->ArchiveTarget;
	if (power->Type == SUPER_SEED_TIBERIUM) {
		return(NULL);
	}
	if (power->Type == SUPER_AIR_RAID) {
		TechnoClass * enemy = Support_Area_Target(centre->Fetch_CellID(), power->Area_Radius(foot->House), foot->House, power->IsBuildingTarget);
		if (enemy != NULL) {
			return(enemy);
		}
	}
	return(centre);
}


/// <summary>
/// Sends this support power's aircraft in from the map edge nearest the target.
/// They are loaners: once out of ammunition they fly back off the map and are deleted.
/// </summary>
/// <param name="target">The structure or cell the aircraft are to attack.</param>
/// <returns>int; How many craft were sent?</returns>
int SuperClass::Launch_Support_Aircraft(Cell const & cell, AbstractClass * target) const
{
	int sent = 0;
	if (Class->Aircraft == NULL || Class->Aircraft->RTTI != RTTI_AIRCRAFTTYPE || target == NULL) {
		return(sent);
	}
	Cell const entry = Support_Arrival_Cell(House, cell);
	double const strength = Class->Strength_Percent(House) / 100.0;
	for (int index = 0; index < Class->AircraftCount; index++) {
		ScenarioInit++;
		AircraftClass * craft = (AircraftClass *)Class->Aircraft->Create_One_Of(House);
		ScenarioInit--;
		if (craft == NULL) {
			return(sent);
		}
		craft->IsALoaner = true;
		craft->IsTeamRecruitable = false;
		craft->IsAutocreateRecruitable = false;
		craft->IdleTimer = SUPPORT_IDLE_LIMIT;
		craft->ArchiveTarget = (Class->Type == SUPER_SEED_TIBERIUM) ? NULL : &Map[cell];
		craft->FirepowerBias *= strength;

		// Off the radar map an aircraft never moves (FlyLocomotionClass::Movement_AI), so it would hang there with its load.
		Cell spawn = Adjacent_Cell(entry, FacingType(index % FACING_COUNT));
		if (!Map.In_Radar(spawn)) {
			spawn = entry;
		}
		Dir256 const spawn_dir = (Class->Type == SUPER_SEED_TIBERIUM)
			? Direction(Coord(spawn), target->Center_Coord()).As_Dir256()
			: DIR_N;
		ScenarioInit++;
		bool const placed = craft->Unlimbo(Coord(spawn), spawn_dir);
		ScenarioInit--;
		if (!placed) {
			delete craft;
			continue;
		}
		if (Class->Type == SUPER_SEED_TIBERIUM) {
			if (craft->Ammo < 3) {
				craft->Ammo = 3;
			}
			Coord dest = target->Center_Coord();
			dest.Z = Map.Get_Height_GL(dest) + craft->Class->Flight_Level();
			craft->Assign_Mission(MISSION_HARMLESS);
			craft->Assign_Target(NULL);
			craft->Assign_Destination(NULL);
			craft->Commence();
			craft->ArchiveTarget = &Map[cell];
			craft->Locomotion->Move_To(dest);
		} else {
			craft->Assign_Mission(MISSION_ATTACK);
			craft->Assign_Target(target);
			craft->Commence();
		}
		sent++;
	}
	return(sent);
}


/// <summary>
/// Delivers this support power's transport and its payload to the target.
/// An aircraft transport flies in from the map edge, lands near the target and unloads,
/// then flies off. A tunnelling transport rises out of the ground at the target, unloads,
/// and drives off the map underground. Both are loaners, so they leave once empty.
/// </summary>
/// <returns>bool; Was the transport sent?</returns>
bool SuperClass::Launch_Support_Transport(Cell const & cell) const
{
	TechnoTypeClass const * type = Class->Transport;
	if (type == NULL) {
		return(false);
	}
	Cell const landing = Support_Landing_Cell(Class, cell);
	if (landing == CELL_NONE) {
		return(false);
	}

	ScenarioInit++;
	FootClass * transport = (FootClass *)type->Create_One_Of(House);
	ScenarioInit--;
	if (transport == NULL) {
		return(false);
	}
	transport->IsALoaner = true;
	transport->IdleTimer = SUPPORT_IDLE_LIMIT;

	// A computer's team that recruited it while it arrives would keep it: in a team it neither leaves nor is removed.
	transport->IsTeamRecruitable = false;
	transport->IsAutocreateRecruitable = false;

	// The hold is a stack: loaded last to first so they leave in the listed order.
	double const strength = Class->Strength_Percent(House) / 100.0;
	for (int index = Class->Payload.Count() - 1; index >= 0; index--) {
		ScenarioInit++;
		FootClass * passenger = (FootClass *)Class->Payload[index]->Create_One_Of(House);
		ScenarioInit--;
		if (passenger == NULL) {
			continue;
		}
		passenger->FirepowerBias *= strength;
		passenger->ArmorBias *= strength;
		transport->Cargo.Attach(passenger);
		passenger->IsInTransport = true;
	}

	bool placed = false;
	if (type->RTTI == RTTI_AIRCRAFTTYPE) {
		Cell const entry = Support_Arrival_Cell(House, landing);
		ScenarioInit++;
		placed = transport->Unlimbo(Coord(entry), DIR_N);
		ScenarioInit--;
		if (placed) {
			transport->Assign_Mission(MISSION_MOVE);
			transport->Assign_Destination(&Map[landing]);
			transport->Commence();
		}
	} else {
		Coord coord = Map[landing].Cell_Coord() - Coord(0, 0, 400);
		ScenarioInit++;
		placed = transport->Unlimbo(coord, DIR_S);
		ScenarioInit--;
		if (placed) {
			transport->PositionCoord += Coord(0, 0, -CELL_LEPTON - transport->Height);
			transport->Assign_Destination(&Map[landing]);
			transport->Set_Speed(1);
			transport->Locomotion->Move_To(landing.As_Coord());
			transport->Assign_Mission(MISSION_MOVE);
			transport->Commence();
			new AnimClass(Rule->Dig, Map[landing].Cell_Coord());
		}
	}
	if (!placed) {
		delete transport;
	}
	return(placed);
}


/*
 * Where the house's Ion Cannon really strikes: the first of its Upgrade Centers whose Ion Cannon a
 * spy has hijacked (BuildingClass::IsIonHijacked), in building list order, which the strike uses
 * up; otherwise the aimed cell.
 */
static Cell Ion_Hijack_Strike(HouseClass const * house, Cell const & aimed)
{
	if (!RuleGate::Spy_Ion_Hijack()) {
		return(aimed);
	}
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building != NULL && building->IsIonHijacked && building->House == house && building->IsActive
			&& !building->IsInLimbo && building->Strength > 0) {
			building->IsIonHijacked = false;
			return(building->Center_Coord().As_Cell());
		}
	}
	return(aimed);
}


// The local player's unmapped cells around a scan target, for the debug log only (the box covers the height shift).
static int Radar_Scan_Unmapped(Cell const & cell, int radius)
{
	int count = 0;
	int const reach = radius + 3;
	for (int dy = -reach; dy <= reach; dy++) {
		for (int dx = -reach; dx <= reach; dx++) {
			Cell const spot(cell.X + dx, cell.Y + dy);
			if (Map.In_Local_Radar(spot, true) && !Map[spot].IsMapped) {
				count++;
			}
		}
	}
	return(count);
}


// Opens the shroud of a radar scan out to the radius given, the way the instant scan opened it.
void SuperClass::Scan_Reveal(int radius)
{
	if (House == NULL || radius <= 0) {
		return;
	}
	if (RuleGate::Radar_Scan_Maps_Shroud()) {
		Map.Sight_From(ScanCoord, radius, House, false, false, false, false);
		Explored::Note_Reveal(House, ScanCoord, radius, false);
	} else {
		Map.Sight_From(ScanCoord, radius, House, false, false, true);
	}
}


// Ends a wave in flight at once with the full reveal, as the wave itself ends.
void SuperClass::Scan_Wave_Finish(void)
{
	if (ScanFrame < 0) {
		return;
	}
	Scan_Reveal(ScanRadius);
	Cell const cell = ScanCoord.As_Cell();
	if (ScanUnmapped >= 0) {
		DebugString("Radar scan wave done at %d,%d radius %d on frame %d, local player's cells newly mapped %d\n",
			(int)cell.X, (int)cell.Y, ScanRadius, (int)Frame, ScanUnmapped - Radar_Scan_Unmapped(cell, ScanRadius));
	} else {
		DebugString("Radar scan wave done at %d,%d radius %d on frame %d\n", (int)cell.X, (int)cell.Y, ScanRadius, (int)Frame);
	}
	ScanFrame = -1;
	ScanFrames = 0;
	ScanUnmapped = -1;
}


/// <summary>
/// Steps a radar scan's reveal wave by one game frame.
/// The radius revealed is a whole-number function of the frames since the scan landed
/// (ScanWave::Revealed_Radius), so every machine opens the same cells on the same frame.
/// The last step is the full reveal the instant scan made.
/// </summary>
void SuperClass::Scan_Wave_AI(void)
{
	if (ScanFrame < 0) {
		return;
	}
	int const elapsed = (int)Frame - ScanFrame;
	if (House == NULL || elapsed < 0 || ScanWave::Is_Done(elapsed, ScanFrames)) {
		Scan_Wave_Finish();
		return;
	}
	int const radius = ScanWave::Revealed_Radius(elapsed, ScanRadius, ScanFrames);
	if (radius > ScanWave::Revealed_Radius(elapsed - 1, ScanRadius, ScanFrames)) {
		Scan_Reveal(radius);
	}
}


/// <summary>
/// Reports the radar scan wave in flight, for its front to be drawn.
/// </summary>
/// <returns>False when no wave is in flight.</returns>
bool SuperClass::Scan_Wave(Coord & coord, int & radius, int & elapsed, int & frames) const
{
	if (ScanFrame < 0 || House == NULL) {
		return(false);
	}
	coord = ScanCoord;
	radius = ScanRadius;
	elapsed = (int)Frame - ScanFrame;
	frames = ScanFrames;
	return(true);
}


// Plays a support power's sounds as it fires; presentation only, so it reads the local player.
static void Support_Sounds(SuperWeaponTypeClass const * type, HouseClass const * house, Cell const & cell)
{
	Coord coord = cell.As_Coord();
	coord.Z = Map.Get_Height_GL(coord);
	bool const own = house == PlayerPtr;
	if (own && type->LaunchSound != VOC_NONE) {
		Sound_Effect(type->LaunchSound);
	}
	if (type->ArriveSound != VOC_NONE) {
		Sound_Effect(type->ArriveSound, coord);
	}
	if (own && type->EffectSound != VOC_NONE && type->Type == SUPER_RADAR_SCAN) {
		Sound_Effect(type->EffectSound, coord);
	}
}


/// <summary>
/// Unleashes the super weapon upon the cell specified.
/// This routine is called once the target has been chosen, either by the player
/// clicking on the map or by the computer deciding where to strike. Each kind of super
/// weapon does its own thing here -- some order a launch site to fire, others create
/// their effect outright, and the hunter seeker simply walks out of the nearest
/// suitable building.
/// </summary>
/// <param name="cell">The cell that was designated as the target.</param>
/// <param name="player">Is this for a player owned super weapon? If so, then the
/// targeting cursor gets cleared.</param>
void SuperClass::Place(Cell const & cell, bool player)
{
	switch (Class->Type) {
		case SUPER_SUPPORT_DROP:
			if (Launch_Support_Transport(cell)) {
				Support_Sounds(Class, House, cell);
				if (player) {
					Speak(VOX_REINFORCEMENTS);
				}
			} else {
				Support_Refund(Class, House, Class->Cost, 1, 1, "the transport could not be sent");
			}
			if (player) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			House->IsRecalcNeeded = true;
			break;

		case SUPER_AIR_RAID: {
			AbstractClass * target = Support_Area_Target(cell, Class->Area_Radius(House), House, Class->IsBuildingTarget);
			int const sent = Launch_Support_Aircraft(cell, target != NULL ? target : (AbstractClass *)&Map[cell]);
			int const missing = std::max(Class->AircraftCount, 1) - sent;
			Support_Refund(Class, House, missing * SupportCheck::Craft_Refund(Class->Cost, Class->AircraftCount), missing, std::max(Class->AircraftCount, 1),
				"craft could not be sent");
			Support_Sounds(Class, House, cell);
			UnitChatter::Bombing_Run(House);
			if (player) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			House->IsRecalcNeeded = true;
			break;
		}

		case SUPER_SEED_TIBERIUM: {
			int const sent = Launch_Support_Aircraft(cell, &Map[cell]);
			int const missing = std::max(Class->AircraftCount, 1) - sent;
			Support_Refund(Class, House, missing * SupportCheck::Craft_Refund(Class->Cost, Class->AircraftCount), missing, std::max(Class->AircraftCount, 1),
				"craft could not be sent");
			Support_Sounds(Class, House, cell);
			if (player) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			House->IsRecalcNeeded = true;
			break;
		}

		case SUPER_RADAR_SCAN: {
			Coord coord = cell.As_Coord();
			coord.Z = Map.Get_Height_GL(coord);
			int const reveal = Class->Area_Radius(House);
			bool const maps = RuleGate::Radar_Scan_Maps_Shroud();
			int const unmapped = Radar_Scan_Unmapped(cell, reveal);
			Scan_Wave_Finish();
			ScanCoord = coord;
			ScanRadius = reveal;
			/*
			 * The wave's frames are worked out once, here, from the game speed in force on this frame (shared by every
			 * peer: the host's speed and the lockstep GAMESPEED event), and kept with the scan.
			 */
			bool const network = (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH);
			int const frames = ScanWave::Wave_Frames(Class->RevealWaveFrames, Class->RevealWaveMs, Options.GameSpeed, network);
			if (frames > 0) {
				ScanFrame = (int)Frame;
				ScanFrames = frames;
				ScanUnmapped = unmapped;
				DebugString("Radar scan: %s (%s) at %d,%d radius %d, maps shroud %s, reveal wave over %d frames (%s, %d ms, speed %d, %s) from frame %d, local player's cells unmapped %d\n",
					(char const *)House->IniName, Class->Name(), (int)cell.X, (int)cell.Y, reveal, maps ? "yes" : "no", ScanFrames,
					Class->RevealWaveFrames >= 0 ? "RevealWaveFrames" : "RevealWaveSeconds", Class->RevealWaveMs, Options.GameSpeed,
					network ? "network" : "single", ScanFrame, unmapped);
			} else {
				Scan_Reveal(reveal);
				DebugString("Radar scan: %s (%s) at %d,%d radius %d, maps shroud %s, local player's cells newly mapped %d\n",
					(char const *)House->IniName, Class->Name(), (int)cell.X, (int)cell.Y, reveal, maps ? "yes" : "no",
					unmapped - Radar_Scan_Unmapped(cell, reveal));
			}
			Support_Sounds(Class, House, cell);
			RangeRing_Note_Scan(cell, reveal, House);
			if (player) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			House->IsRecalcNeeded = true;
			break;
		}

		case SUPER_DROP_PODS:
			if (Class->Has_Drop_Pod_Payload()) {
				int const landed = Drop_Pod_Payload(cell);
				if (landed > 0) {
					Support_Sounds(Class, House, cell);
					if (player) {
						Speak(VOX_REINFORCEMENTS);
					}
					Speak_To_Rivals(Class, House, VOX_ENEMY_DROPPODS_INCOMING);
				} else if (VehDropPod::Needs_Support_Refund(Class->IsSupportPower, landed)) {
					Support_Refund(Class, House, Class->Cost, 1, 1, "no drop pod could land");
				} else {
					_PlacingParts = 1;
					_PlacingOf = 1;
				}
			} else {
				Drop_Pods(cell);
				Speak_To_Rivals(Class, House, VOX_ENEMY_DROPPODS_INCOMING);
			}
			if (player) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			House->IsRecalcNeeded = true;
			break;

		case SUPER_ILLUM_FLARE:
			Flare::Spawn(House->HeapID, FlareLogic::FlareKind::ILLUMINATION, cell);
			Support_Sounds(Class, House, cell);
			if (player) {
				Map.IsTargettingMode = SUPER_NONE;
			}
			House->IsRecalcNeeded = true;
			break;

		case SUPER_ION_CANNON:
			if (IsReady) {
				Cell const strike = Ion_Hijack_Strike(House, cell);
				Coord coord = strike.As_Coord(LEVEL_LEPTON_H * Map[strike].Height);
				if (coord != COORD_NONE) {
					if (player) {
						Map.IsTargettingMode = SUPER_NONE;
					}
					House->IsRecalcNeeded = true;
					new IonBlastClass(coord, House->HeapID);
					Speak_To_Rivals(Class, House, VOX_ENEMY_ION_LAUNCHED);
				}
			}
			break;

		case SUPER_EM_PULSE:
			if (IsReady && (!IsOneTime || !IsPresent)) {
				int mindist = INT_MAX;
				BuildingClass * launchsite = NULL;
				CellClass * target = &Map[cell];

				/*
				 * Search for a suitable launch site for the EMP.
				 */
				for (int index = 0; index < Buildings.Count(); index++) {
					BuildingClass * b = Buildings[index];
					if (!b->IsInLimbo && b->Class->IsEMPulseCannon && b->House == House && b->Is_Powered_On()) {
						if (b->Distance(target) < mindist) {
							mindist = b->Distance(target);
							launchsite = b;
						}
					}
				}

				/*
				 * If a launch site was found, then proceed with the normal launch
				 * sequence.
				 */
				if (launchsite != NULL) {
					launchsite->Assign_Mission(MISSION_MISSILE);
					launchsite->Commence();
					House->EMPDest = cell;
					Speak_To_Rivals(Class, House, VOX_ENEMY_EMP_LAUNCHED);
				}
				if (player) {
					Map.IsTargettingMode = SUPER_NONE;
				}
				House->IsRecalcNeeded = true;
			}
			break;

		case SUPER_FIRESTORM:
			House->Activate_Firestorm();
			Speak_To_Rivals(Class, House, VOX_ENEMY_FIRESTORM_ACTIVE);
			if (player) {
				House->IsRecalcNeeded = true;
				Map.Column[1].IsToRedraw = true;
			}
			break;

		case SUPER_MULTI_MISSILE:
		case SUPER_CHEM_MISSILE:
			if (IsReady) {
				if (IsOneTime && IsPresent) {
					Cell target = cell;
					Coord start = target.As_Coord();
					start.Z = Map.Get_Height_GL(start);
					if (Map[target].IsUnderBridge) {
						start.Z += BRIDGE_LEPTON_HEIGHT;
					}

					Cell closest = Map.Closest_Edge_Cell(start);

					WeaponTypeClass const * wtype;
					if (Class->Type == SUPER_CHEM_MISSILE) {
						wtype = Weapons[WeaponTypeClass::From_Name("ChemLauncher")];
					} else {
						wtype = Weapons[WeaponTypeClass::From_Name("MultiLauncher")];
					}

					BulletTypeClass const * btype = wtype->Bullet;
					BulletClass * bullet = Create_Bullet(btype, &Map[start], NULL, wtype->Attack, wtype->WarheadPtr, wtype->MaxSpeed, 100000, false);

					if (bullet) {
						bullet->Set_Payback_House(House->HeapID);
						TVelocity3D<double> velocity = TVelocity3D<double>(DIR_E, DIR_N, 100);
						bullet->Unlimbo(closest, velocity);
						// A one-time missile flies in from the map edge, with no silo to announce it: warn as a silo launch does.
						VoxType const voice = SuperDeploy::Missile_Line(Class->MissileLaunchedVoice, House->Is_Player_Control());
						if (voice != VOX_NONE) {
							Speak(voice);
						}
					}
					if (player) {
						Map.IsTargettingMode = SUPER_NONE;
					}
					House->IsRecalcNeeded = true;
				} else {
					for (int index = 0; index < BuildingTypes.Count(); index++) {
						BuildingTypeClass const * btype = BuildingTypes[index];
						if (btype->IsNukeSilo && (btype->SuperWeapon == Class->HeapID || btype->SuperWeapon2 == Class->HeapID || btype->SuperWeapon3 == Class->HeapID)) {

							/*
							**	Search for a suitable launch site for this missile.
							*/
							BuildingClass * launchsite = House->Find_Building(StructType(index));

							/*
							**	If a launch site was found, then proceed with the normal launch
							**	sequence.
							*/
							if (launchsite) {
								launchsite->Assign_Mission(MISSION_MISSILE);
								launchsite->Commence();
								House->NukeDest = cell;
								launchsite->LastSuperWeaponIndex = Class->HeapID;
							}

							break;
						}
					}
					if (player) {
						Map.IsTargettingMode = SUPER_NONE;
					}
					House->IsRecalcNeeded = true;
				}
			}
			break;

		case SUPER_HUNTER_SEEKER: {
			BuildingClass * hsbuilding = NULL;
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass * b = Buildings[index];
				if (b->House == House) {
					for (int j = 0; j < Rule->HSBuilding.Count(); j++) {
						if (b->Class == Rule->HSBuilding[j]) {
							hsbuilding = b;
						}
					}
				}
			}

			UnitTypeClass const * const seeker = (House->ActLike == HOUSE_GOOD) ? Rule->GDIHunterSeeker : Rule->NodHunterSeeker;
			if (hsbuilding != NULL && seeker != NULL) {
				Cell nearby = Map.Nearby_Location(hsbuilding->PositionCoord.As_Cell(), SPEED_FOOT);
				if (Map.In_Local_Radar(nearby)) {
					UnitClass * hs = new UnitClass(seeker, House);
					if (!hs->Unlimbo(nearby, DIR_E)) {
						delete hs;
					} else {
						hs->Locomotion->Acquire_Hunter_Seeker_Target();
						hs->Assign_Mission(MISSION_ATTACK);
						hs->Commence();
						Speak_To_Rivals(Class, House, VOX_ENEMY_HUNTER_LAUNCHED);
					}
				}
			}
		}
		break;
	}
}


/// <summary>
/// Shuts the firestorm defense back down.
/// This routine is called when the firestorm wall is toggled off or its charge runs
/// out. Any other kind of super weapon ignores the request.
/// </summary>
/// <param name="player">Is this for a player owned super weapon? If so, then the sidebar
/// will want redrawing.</param>
void SuperClass::Deactivate_Firestorm(int, bool player) const
{
	if (Class->Type == SUPER_FIRESTORM) {
		House->Deactivate_Firestorm();
		if (player) {
			House->IsRecalcNeeded = true;
			Map.Column[1].IsToRedraw = true;
		}
	}
}


/// <summary>
/// Is the super weapon building up toward its next use?
/// This routine is used by the sidebar to decide whether the charge-up clock should be
/// drawn over the cameo. A charge-drain weapon is always considered to be charging,
/// since it never simply sits at the ready.
/// </summary>
/// <returns>bool; Is the super weapon charging?</returns>
bool SuperClass::Is_Charging(void) const
{
	if (Class->UseChargeDrain) {
		return(true);
	}
	return(IsReady == false);
}


bool SuperClass::Is_Charge_Draining(void) const
{
	return(Class != NULL && Class->UseChargeDrain && ChargeDrainState == FIRESTORM_ON);
}


/// <summary>
/// Fetches the persistent class identifier for the super weapon.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE SuperClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_SuperWeaponClass;
	return(S_OK);
}


/// <summary>
/// Lists the members this super weapon carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void SuperClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(House);
	stream.Serialize(Control);
	stream.Serialize(NeedsBuilding);
	stream.Serialize(IsPresent);
	stream.Serialize(IsOneTime);
	stream.Serialize(IsReady);
	stream.Serialize(IsSuspended);
	stream.Serialize(OldStage);
	stream.Serialize(ChargeDrainState);
	if (stream.Version() >= SaveStamps::Scan_Wave) {
		stream.Serialize(ScanCoord);
		stream.Serialize(ScanRadius);
		stream.Serialize(ScanFrame);
		stream.Serialize(ScanFrames);
	}
}


/// <summary>
/// Removes any reference to the object specified.
/// This routine is called when an object is about to be destroyed, so that the super
/// weapon does not keep pointing at the type or the house that is going away.
/// </summary>
/// <param name="target">The object that is about to disappear.</param>
void SuperClass::Detach(AbstractClass const * target, bool all)
{
	if (target == House) {
		House = NULL;
	}
	if (target == Class) {
		Class = NULL;
	}
}


/// <summary>
/// Submits the super weapon's state to the game CRC.
/// This routine is used by the multiplayer synchronization check to prove that every
/// machine agrees about the charge state of this super weapon.
/// </summary>
void SuperClass::Compute_CRC(CRCEngine &crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(IsPresent);
	crc(IsOneTime);
	crc(IsReady);
	crc(OldStage);
	crc(ChargeDrainState);
	crc(NeedsBuilding);
	crc(ScanFrame);
	crc(ScanRadius);
}


/// <summary>
/// Delivers a squad of elite infantry by drop pod.
/// This routine is used by the drop pod super weapon to land a handful of veteran
/// soldiers on the map. Each pod aims for a cell adjacent to the one before it, so the
/// squad arrives as a cluster rather than stacked on one spot, and any soldier that
/// cannot find room to land is quietly thrown away.
/// </summary>
/// <param name="cell">The cell to begin dropping the squad around.</param>
void SuperClass::Drop_Pods(Cell const & cell) const
{
	Cell working_cell = cell;
	int count = Random_Pick(Rule->DropPodInfantryMinimum, Rule->DropPodInfantryMaximum);
	InfantryType i1 = InfantryTypeClass::From_Name("E1");
	InfantryTypeClass const * inftype = InfantryTypes[i1];
	InfantryType i2 = InfantryTypeClass::From_Name("E2");
	InfantryTypeClass const * altinftype = InfantryTypes[i2];

	int toplace = count;
	int attempts = 3 * count;

	while (toplace > 0 && attempts--) {
		InfantryClass * inf = (InfantryClass *)(((Random_Double(0.0, 1.0) < 0.5) ? inftype : altinftype)->Create_One_Of(House));

		Cell nearby = Map.Nearby_Location(working_cell, SPEED_FOOT, -1, MZONE_INFANTRY, false, Point2D(1,1), false, false, false, false);
		if (inf->Can_Enter_Cell(&Map[nearby]) == MOVE_OK) {
			inf->Veterancy.Set_Elite(true);
			inf->Link_DropPod();
			inf->PositionCoord = nearby;
			inf->Assign_Destination(&Map[nearby]);
			inf->Locomotion->Move_To(Coord(nearby));
			if (!inf->IsInLimbo) {
				inf->Look();
				inf->Assign_Mission(MISSION_GUARD_AREA);
				inf->Commence();
				toplace--;
			}

			FacingType start_dir = Random_Pick(FACING_N, FACING_NW);

			for (int offset = 0; offset < FACING_COUNT; offset++) {
				FacingType dir = (FacingType)((start_dir + offset) % FACING_COUNT);
				if (inf->Can_Enter_Cell(&Map[Adjacent_Cell(nearby, dir)]) == MOVE_OK) {
					working_cell = Adjacent_Cell(nearby, dir);
					break;
				}
			}

			if (inf->IsInLimbo) {
				inf->Delete_Me();
			}
		} else {
			inf->Delete_Me();
		}
	}
}


int SuperClass::Drop_Pod_Payload(Cell const & cell) const
{
	TechnoTypeClass const * pool[VehDropPod::MAX_PICK_COUNT];
	int pool_count = 0;
	for (int i = 0; i < Class->Payload.Count() && pool_count < VehDropPod::MAX_PICK_COUNT; i++) {
		TechnoTypeClass const * entry = Class->Payload[i];
		if (entry == NULL || entry->RTTI == RTTI_AIRCRAFTTYPE || entry->RTTI == RTTI_BUILDINGTYPE) {
			continue;
		}
		pool[pool_count++] = entry;
	}
	if (pool_count <= 0) {
		return(0);
	}

	int selected[VehDropPod::MAX_PICK_COUNT];
	int const to_drop = VehDropPod::Select_Payload_Indices(pool_count, Class->DropPodPickCount, selected, VehDropPod::MAX_PICK_COUNT, [](int n) {
		return(Random_Pick(0, n - 1));
	});

	int const strength_pct = Class->Strength_Percent(House);
	bool const apply_strength = VehDropPod::Should_Apply_Strength(Class->IsSupportPower, strength_pct);
	double const strength = strength_pct / 100.0;
	int const search_radius = std::max(Class->Area_Radius(House), 4);

	VehDropPod::DropCell used[VehDropPod::MAX_PICK_COUNT];
	int used_count = 0;
	int landed = 0;
	Cell working_cell = cell;

	for (int i = 0; i < to_drop; i++) {
		TechnoTypeClass const * entry = pool[selected[i]];
		ScenarioInit++;
		FootClass * foot = (FootClass *)entry->Create_One_Of(House);
		ScenarioInit--;
		if (foot == NULL) {
			continue;
		}

		auto accept = [&](int x, int y) {
			if (VehDropPod::Is_Cell_Used(x, y, used, used_count)) {
				return(false);
			}
			Cell const candidate(x, y);
			if (!Map.In_Local_Radar(candidate)) {
				return(false);
			}
			CellClass const & here = Map[candidate];
			if (here.Cell_Building() != NULL || here.IsUnderBridge || here.WasUnderBridge) {
				return(false);
			}
			return(foot->Can_Enter_Cell(&here) == MOVE_OK);
		};

		int lx = 0;
		int ly = 0;
		if (!SupportCheck::Find_Landing(working_cell.X, working_cell.Y, search_radius, accept, lx, ly)) {
			foot->Delete_Me();
			continue;
		}

		Cell const nearby(lx, ly);
		if (Class->DropPodElite) {
			foot->Veterancy.Set_Elite(true);
		}
		if (apply_strength) {
			foot->FirepowerBias *= strength;
			foot->ArmorBias *= strength;
		}
		foot->Link_DropPod();
		foot->PositionCoord = nearby;
		foot->Assign_Destination(&Map[nearby]);
		foot->Locomotion->Move_To(Coord(nearby));
		if (!foot->IsInLimbo) {
			foot->Look();
			foot->Assign_Mission(MISSION_GUARD_AREA);
			foot->Commence();
			used[used_count++] = VehDropPod::DropCell{ nearby.X, nearby.Y };
			landed++;
			FacingType const start_dir = Random_Pick(FACING_N, FACING_NW);
			for (int offset = 0; offset < FACING_COUNT; offset++) {
				FacingType const dir = (FacingType)((start_dir + offset) % FACING_COUNT);
				Cell const next = Adjacent_Cell(nearby, dir);
				if (Map.In_Local_Radar(next) && !VehDropPod::Is_Cell_Used(next.X, next.Y, used, used_count) && foot->Can_Enter_Cell(&Map[next]) == MOVE_OK) {
					working_cell = next;
					break;
				}
			}
		} else {
			foot->Delete_Me();
		}
	}
	return(landed);
}
