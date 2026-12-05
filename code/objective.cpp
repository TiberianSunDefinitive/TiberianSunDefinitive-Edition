/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "objective.h"

#include "globals.h"
#include "house.h"
#include "tag.h"
#include "taction.h"
#include "techno.h"
#include "tevent.h"
#include "trigger.h"
#include "trigtype.h"

#include <vector>


namespace {

// Houses whose losses an enabled trigger turns into a lost mission for the viewing house, rebuilt at most
// once a frame and for one viewer at a time.
std::vector<unsigned char> _Protected;
long _ProtectedFrame = -1;
HousesType _ProtectedFor = HOUSE_NONE;


// TAction_WIN and TAction_LOSE: a lose that names the house, or a win that names another, loses its mission.
bool Loses_Mission(TriggerTypeClass const * type, HouseClass const * viewer)
{
	for (TActionClass const * action = type->FirstAction; action != NULL; action = action->Next) {
		if ((action->Action == TACTION_LOSE && House_Matches(viewer, action->Data.House)) ||
				(action->Action == TACTION_WIN && !House_Matches(viewer, action->Data.House))) {
			return(true);
		}
	}
	return(false);
}


void Mark(HousesType house)
{
	if (house >= 0 && house < (int)_Protected.size()) {
		_Protected[house] = 1;
	}
}


void Rebuild_Protected(HouseClass const * viewer)
{
	_Protected.assign(Houses.Count(), 0);
	for (int index = 0; index < Triggers.Count(); index++) {
		TriggerClass const * trigger = Triggers[index];
		if (trigger == NULL || trigger->Class == NULL || !trigger->IsEnabled || !Loses_Mission(trigger->Class, viewer)) continue;
		for (TEventClass const * event = trigger->Class->FirstEvent; event != NULL; event = event->Next) {
			if (!Objective::Event_Counts_Losses(event->Event)) continue;
			if (Objective::Event_Names_House(event->Event)) {
				// The event names a house type or a spawn selector, as tevent.cpp resolves it; in skirmish and
				// network games houses are made per seat, so the type id is not a heap index.
				HouseClass const * named = House_From_HousesType(event->Data.House);
				if (named != NULL) {
					Mark(named->HeapID);
				}
			} else if (trigger->Class->House != NULL) {
				Mark(trigger->Class->House->HeapID);
			}
		}
	}
	_ProtectedFrame = Frame;
	_ProtectedFor = viewer->HeapID;
}


bool Tag_Watches(TechnoClass const * object)
{
	if (object->Tag == NULL) {
		return(false);
	}
	bool const structure = object->RTTI == RTTI_BUILDING;
	for (TriggerClass const * trigger = object->Tag->Trigger; trigger != NULL; trigger = trigger->LinkedTo) {
		if (trigger->Class == NULL) continue;
		for (TEventClass const * event = trigger->Class->FirstEvent; event != NULL; event = event->Next) {
			if (Objective::Event_Watches_Object(event->Event, structure)) {
				return(true);
			}
		}
	}
	return(false);
}

}


bool Objective::Is_Objective(TechnoClass const * object, HouseClass const * viewer)
{
	if (object == NULL || object->House == NULL || viewer == NULL) {
		return(false);
	}
	if (Tag_Watches(object)) {
		return(true);
	}
	if (_ProtectedFrame != Frame || _ProtectedFor != viewer->HeapID || _Protected.size() != (size_t)Houses.Count()) {
		Rebuild_Protected(viewer);
	}
	HousesType const house = object->House->HeapID;
	return(house >= 0 && house < (int)_Protected.size() && _Protected[house] != 0);
}


void Objective::Clear(void)
{
	_Protected.clear();
	_ProtectedFrame = -1;
	_ProtectedFor = HOUSE_NONE;
}
