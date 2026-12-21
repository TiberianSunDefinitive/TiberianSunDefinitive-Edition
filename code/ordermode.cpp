/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ordermode.h"

#include "_map.h"
#include "_rules.h"
#include "beacon.h"
#include "cell.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "dropmode.h"
#include "event.h"
#include "font.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "hud.h"
#include "language/language.h"
#include "msglist.h"
#include "rules.h"
#include "session.h"
#include "techno.h"
#include "unit.h"
#include "unitchatter.h"
#include "unittype.h"
#include "voc.h"

namespace
{
	OrderModeType _Mode = ORDER_MODE_NONE;

	TextPrintType const ORDER_TEXT_STYLE = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);

	bool Local_Player_May_Order(void)
	{
		return(PlayerPtr != NULL && ScenarioActive && GameActive && !Debug_Map && !Session.Play && !PlayerPtr->IsObserver && Order_Modes_Available());
	}

	TechnoClass * Selected_Techno(int index)
	{
		return(dynamic_cast<TechnoClass *>(CurrentObject[index]));
	}

	bool Any_Selected_Can_Attack_Move(void)
	{
		for (int index = 0; index < CurrentObject.Count(); index++) {
			if (Order_Can_Attack_Move(Selected_Techno(index))) {
				return(true);
			}
		}
		return(false);
	}

	// Without the v2 HUD there is no lit button, so the mode says so in the message list.
	void Notice(char const * text)
	{
		if (!Hud_Active() && PlayerPtr != NULL) {
			Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme, ORDER_TEXT_STYLE, int(Rule->MessageDelay * TICKS_PER_MINUTE / 4));
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		}
	}

	class AttackMoveCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("AttackMove");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Attack-move");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_CONTROL)));
			}
			virtual char const * Get_Description(void) const {
				return("Then click the map: the selected armed units move there and fight the enemy units and structures they meet on the way, then carry on and stand guard when they arrive. Engineers, medics, unarmed vehicles and aircraft in the selection move there normally. Clicking an enemy attacks it as usual. Right-click or Escape cancels.");
			}

			virtual void Execute(void) const {
				if (_Mode == ORDER_MODE_ATTACK_MOVE) {
					Order_Mode_Clear();
					return;
				}
				if (!Local_Player_May_Order() || Session.Messages.Is_Edit() || Map.PendingObject != NULL || !Any_Selected_Can_Attack_Move()) {
					Sound_Effect(Rule->ScoldSound);
					return;
				}
				Map.Repair_Mode_Control(0);
				Map.Sell_Mode_Control(0);
				Map.Power_Mode_Control(0);
				Map.Waypoint_Mode_Control(0);
				Map.IsTargettingMode = SUPER_NONE;
				Beacon_Cancel_Placement();
				Drop_LZ_Cancel();
				_Mode = ORDER_MODE_ATTACK_MOVE;
				Notice("Attack-move: click the map. Right-click or Escape cancels.");
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
	};

	bool Any_Selected_Can_Reverse(void)
	{
		for (int index = 0; index < CurrentObject.Count(); index++) {
			if (Order_Can_Reverse(Selected_Techno(index))) {
				return(true);
			}
		}
		return(false);
	}

	class ReverseMoveCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("ReverseMove");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Reverse");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_CONTROL)));
			}
			virtual char const * Get_Description(void) const {
				return("Then click the map: the selected armed vehicles and mechs back up to the point at reduced speed, hull toward what they leave behind. A unit facing the point turns round first. Fixed guns keep firing at targets close to the line of the hull, a little wider than usual. Other units in the selection move there normally. Any new order ends it. Right-click or Escape cancels.");
			}

			virtual void Execute(void) const {
				if (_Mode == ORDER_MODE_REVERSE_MOVE) {
					Order_Mode_Clear();
					return;
				}
				if (!Local_Player_May_Order() || Session.Messages.Is_Edit() || Map.PendingObject != NULL || !Any_Selected_Can_Reverse()) {
					Sound_Effect(Rule->ScoldSound);
					return;
				}
				Map.Repair_Mode_Control(0);
				Map.Sell_Mode_Control(0);
				Map.Power_Mode_Control(0);
				Map.Waypoint_Mode_Control(0);
				Map.IsTargettingMode = SUPER_NONE;
				Beacon_Cancel_Placement();
				Drop_LZ_Cancel();
				_Mode = ORDER_MODE_REVERSE_MOVE;
				Notice("Reverse: click the map. Right-click or Escape cancels.");
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
	};

	// The stance commands: each gives the selected armed ground units its stance, or Guard when pressed again while
	// all of them already have it.
	class StanceCommandClass : public CommandClass
	{
		public:
			StanceCommandClass(StanceType stance, char const * name, char const * display, char const * description, char const * notice) :
				Wanted(stance), Name(name), Display(display), Description(description), Notice_Text(notice) {}

			virtual char const * Get_Unique_Name(void) const {
				return(Name);
			}
			virtual char const * Get_Display_Name(void) const {
				return(Display);
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_CONTROL)));
			}
			virtual char const * Get_Description(void) const {
				return(Description);
			}

			virtual void Execute(void) const {
				int eligible = 0;
				int having = 0;
				Order_Stance_Count(Wanted, eligible, having);
				if (!Order_Modes_Available() || !Local_Player_May_Order() || eligible == 0) {
					Sound_Effect(Rule->ScoldSound);
					return;
				}

				StanceType const stance = Stance::Pressed(Wanted, eligible, having);
				AllowVoice = true;
				for (int index = 0; index < CurrentObject.Count(); index++) {
					TechnoClass * techno = Selected_Techno(index);
					if (!Order_Can_Hold_Ground(techno)) {
						continue;
					}

					// Hold ground also stops the unit where it stands, as the old order did.
					if (stance == STANCE_HOLD_GROUND) {
						techno->Player_Assign_Mission(MISSION_GUARD);
						AllowVoice = false;
					}
					Order_Send_Stance(static_cast<FootClass *>(techno), stance);
				}
				AllowVoice = true;
				Sound_Effect(Rule->GuardSound);
				Notice(stance == STANCE_GUARD ? "Guard." : Notice_Text);
			}

		private:
			StanceType Wanted;
			char const * Name;
			char const * Display;
			char const * Description;
			char const * Notice_Text;
	};
}


CommandClass const * Order_Create_Attack_Move_Command(void)
{
	return(new AttackMoveCommandClass);
}


CommandClass const * Order_Create_Hold_Ground_Command(void)
{
	return(new StanceCommandClass(STANCE_HOLD_GROUND, "HoldGround", "Hold ground",
		"The selected armed units stop and hold where they stand: they fire at anything that comes into weapon range, answer only fire from within that range, and never move to chase. The stance lasts through move and attack orders until Stop, Guard or another stance replaces it. Pressed again while all of them hold, it puts them back on guard.",
		"Hold ground."));
}


CommandClass const * Order_Create_Aggressive_Command(void)
{
	return(new StanceCommandClass(STANCE_AGGRESSIVE, "AggressiveStance", "Aggressive",
		"The selected armed units attack any enemy unit or structure they can see, walking out to engage it, and return to where they stood once nothing is left in sight. The stance lasts through move and attack orders until Stop, Guard or another stance replaces it. Pressed again while all of them are aggressive, it puts them back on guard.",
		"Aggressive."));
}


CommandClass const * Order_Create_Hold_Fire_Command(void)
{
	return(new StanceCommandClass(STANCE_HOLD_FIRE, "HoldFire", "Hold fire",
		"The selected armed units never open fire on their own and do not return fire; they move and obey orders as usual, and an ordered attack still works, after which they hold fire again. The stance lasts until Stop, Guard or another stance replaces it. Pressed again while all of them hold fire, it puts them back on guard.",
		"Hold fire."));
}


CommandClass const * Order_Create_Reverse_Move_Command(void)
{
	return(new ReverseMoveCommandClass);
}


bool Order_Modes_Available(void)
{
	return(Rulesets::Is_Definitive());
}


OrderModeType Order_Mode(void)
{
	if (_Mode != ORDER_MODE_NONE && (CurrentObject.Count() == 0 || !Local_Player_May_Order())) {
		_Mode = ORDER_MODE_NONE;
	}

	// A selection changed by key to units that cannot reverse ends the reverse latch, rather than leaving it lit on a greyed button.
	if (_Mode == ORDER_MODE_REVERSE_MOVE && !Any_Selected_Can_Reverse()) {
		_Mode = ORDER_MODE_NONE;
	}
	return(_Mode);
}


bool Order_Attack_Move(void)
{
	return(Order_Mode() == ORDER_MODE_ATTACK_MOVE);
}


bool Order_Reverse_Move(void)
{
	return(Order_Mode() == ORDER_MODE_REVERSE_MOVE);
}


bool Order_Mode_Cancel(void)
{
	if (Order_Mode() == ORDER_MODE_NONE) {
		return(false);
	}
	Order_Mode_Clear();
	return(true);
}


bool Order_Mode_Keyboard(KeyNumType & input)
{
	if (input == KN_NONE || (int(input) & KN_RLSE_BIT) || Order_Mode() == ORDER_MODE_NONE) {
		return(false);
	}
	int const plain = int(input) & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT);
	if (plain != KN_ESC) {
		return(false);
	}
	return(Order_Mode_Cancel());
}


void Order_Mode_Clear(void)
{
	if (_Mode != ORDER_MODE_NONE) {
		_Mode = ORDER_MODE_NONE;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
}


bool Order_Can_Hold_Ground(TechnoClass const * techno)
{
	if (techno == NULL || techno->House == NULL || !techno->Is_Foot() || techno->RTTI == RTTI_AIRCRAFT || techno->IsInLimbo) {
		return(false);
	}
	if (!techno->House->Is_Player_Control() || techno->IsALoaner) {
		return(false);
	}
	return(techno->Can_Player_Move() && techno->Can_Player_Fire() && !techno->Is_Renovator());
}


bool Order_Can_Attack_Move(TechnoClass const * techno)
{
	// Cluster and web weapons (the Cyborg Reaper's) list no direct damage; only a healing weapon rules a unit out.
	if (!Order_Can_Hold_Ground(techno) || (techno->PrimaryWeapon == NULL && techno->SecondaryWeapon == NULL) || techno->Combat_Damage() < 0) {
		return(false);
	}
	UnitClass const * unit = dynamic_cast<UnitClass const *>(techno);
	return(unit == NULL || !(unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest));
}


bool Order_Can_Reverse(TechnoClass const * techno)
{
	if (!Order_Can_Hold_Ground(techno)) {
		return(false);
	}
	FootClass const * foot = dynamic_cast<FootClass const *>(techno);
	return(foot != NULL && foot->Can_Reverse());
}


void Order_Send_Reverse(FootClass * foot, CellClass * cell)
{
	if (foot == NULL || cell == NULL || PlayerPtr == NULL) {
		return;
	}
	UnitChatter::Note_Order(foot, MISSION_MOVE, NULL, cell);
	if (AllowVoice) {
		foot->Response_Move();
	}
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::REVERSE_MOVE, TargetClass(foot), TargetClass(cell)));
}


void Order_Stance_Count(StanceType stance, int & eligible, int & having)
{
	eligible = 0;
	having = 0;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		TechnoClass const * techno = Selected_Techno(index);
		if (Order_Can_Hold_Ground(techno)) {
			eligible++;
			if (static_cast<FootClass const *>(techno)->Stance == stance) {
				having++;
			}
		}
	}
}


void Order_Send_Stance(FootClass * foot, StanceType stance)
{
	if (foot == NULL || PlayerPtr == NULL || foot->Stance == stance) {
		return;
	}
	EventClass event(PlayerPtr->HeapID, EventClass::STANCE_SET, TargetClass(foot));
	event.Data.Stance.IsOn = stance;
	OutList.push_back(event);
}
