/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "observerview.h"

#include "abstract.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "object.h"
#include "session.h"


static int _Inspected = -1;

int Observer_Inspected_ID()
{
	return _Inspected;
}

static HouseClass const * _Watched = nullptr;


bool Observer_View_Spectating(void)
{
	if (!ScenarioActive || Debug_Map || Session.Type == GAME_NORMAL || PlayerPtr == NULL) {
		return(false);
	}
	return(PlayerPtr->IsObserver || (PlayerPtr->IsDefeated && Session.ObiWan));
}


bool Observer_View_Is_Watchable(HouseClass const * house)
{
	if (house == NULL || house->Class == NULL || house == PlayerPtr || house->IsObserver) {
		return(false);
	}
	return(house->Class->IsMultiplay && !house->Class->IsMultiplayPassive);
}


HouseClass * Observer_View_House(void)
{
	if (_Watched == nullptr || !Observer_View_Spectating()) {
		return(NULL);
	}
	for (int index = 0; index < Houses.Count(); index++) {
		if (Houses[index] == _Watched) {
			return(Observer_View_Is_Watchable(Houses[index]) ? Houses[index] : NULL);
		}
	}
	_Watched = nullptr;
	return(NULL);
}


void Observer_View_Watch(HouseClass const * house)
{
	_Inspected = -1;
	if (!Observer_View_Spectating()) {
		_Watched = nullptr;
		return;
	}
	if (house == NULL || Observer_View_Is_Watchable(house)) {
		_Watched = house;
	}
}


void Observer_View_Left_Click(ObjectClass const * object)
{
	if (!Observer_View_Spectating()) {
		return;
	}
	_Inspected = -1;
	if (object == NULL) {
		_Watched = nullptr;
		return;
	}
	if (object->Is_Techno()) {
		HouseClass const * owner = object->Owner_HouseClass();
		if (Observer_View_Is_Watchable(owner)) {
			_Watched = owner;
			_Inspected = object->ID;
		}
	}
}


int Observer_View_Houses(HouseClass ** out, int max)
{
	int count = 0;
	for (int index = 0; index < Houses.Count() && count < max; index++) {
		if (Observer_View_Is_Watchable(Houses[index])) {
			out[count++] = Houses[index];
		}
	}
	return(count);
}


void Observer_View_Reset(void)
{
	_Inspected = -1;
	Observer_Hud_Reset();
	_Watched = nullptr;
}
