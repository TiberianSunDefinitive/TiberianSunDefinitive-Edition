/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "proneorder.h"

#include "_rules.h"
#include "command.h"
#include "conquer.h"
#include "data.h"
#include "event.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "language/language.h"
#include "pronepick.h"
#include "queue.h"
#include "rulegate.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "target.h"
#include "voc.h"

namespace
{
	InfantryClass * Selected_Infantry(int index)
	{
		return(dynamic_cast<InfantryClass *>(CurrentObject[index]));
	}


	class ProneCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("ProneOrder");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Prone");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_CONTROL)));
			}
			virtual char const * Get_Description(void) const {
				return("The selected infantry lie down and stay down: they crawl when moved, fire prone and take prone damage until released. Pressed again while all of them hold, it lets them stand. Civilians, cyborgs and jumpjet infantry are left out. Entering a transport or building ends it.");
			}

			virtual void Execute(void) const {
				int eligible = 0;
				int holding = 0;
				Prone_Count(eligible, holding);
				PronePick::ToggleType const toggle = Prone_Available() ? PronePick::Toggle(eligible, holding) : PronePick::TOGGLE_NONE;
				if (toggle == PronePick::TOGGLE_NONE) {
					Sound_Effect(Rule->ScoldSound);
					return;
				}
				bool const hold = (toggle == PronePick::TOGGLE_HOLD);
				bool voiced = false;
				for (int index = 0; index < CurrentObject.Count(); index++) {
					InfantryClass * infantry = Selected_Infantry(index);
					if (!Prone_Can(infantry) || infantry->IsHoldingProne == hold) {
						continue;
					}
					EventClass event(PlayerPtr->HeapID, EventClass::PRONE_HOLD, TargetClass(infantry));
					event.Data.Stance.IsOn = hold ? 1 : 0;
					OutList.push_back(event);
					if (!voiced) {
						infantry->Response_Move();
						voiced = true;
					}
				}
			}
	};
}


CommandClass const * Prone_Create_Command(void)
{
	return(new ProneCommandClass);
}


bool Prone_Available(void)
{
	return(RuleGate::Prone_Order() && PlayerPtr != NULL && Scen != NULL && ScenarioActive && GameActive && !Debug_Map && !Session.Play
		&& !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated);
}


bool Prone_Can(TechnoClass const * techno)
{
	InfantryClass const * infantry = dynamic_cast<InfantryClass const *>(techno);
	if (infantry == NULL || infantry->IsInLimbo || !infantry->IsActive || infantry->Strength <= 0 || infantry->House == NULL || infantry->House != PlayerPtr) {
		return(false);
	}
	if (!infantry->House->Is_Player_Control() || infantry->IsALoaner) {
		return(false);
	}
	return(infantry->Can_Hold_Prone());
}


void Prone_Count(int & eligible, int & holding)
{
	eligible = 0;
	holding = 0;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		InfantryClass const * infantry = Selected_Infantry(index);
		if (Prone_Can(infantry)) {
			eligible++;
			if (infantry->IsHoldingProne) {
				holding++;
			}
		}
	}
}
