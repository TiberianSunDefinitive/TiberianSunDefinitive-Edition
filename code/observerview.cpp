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

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "abstract.h"
#include "building.h"
#include "globals.h"
#include "gscreen.h"
#include "house.h"
#include "houstype.h"
#include "liveplay.h"
#include "object.h"
#include "observercamera.h"
#include "observerzoom.h"
#include "fpscamera.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "tactical.h"
#include "unit.h"


static int _Inspected = -1;

namespace
{
	struct ObserverCamera
	{
		Point2D Back;
		bool HasBack = false;
		bool Following = false;
		Point2D FollowAt;
		float Zoom = 1.0f;
		int Index = -1;
	};

	ObserverCamera Camera;
}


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
	if (LivePlay::Active()) {
		return(false);		// Whoever edits the map goes on with it when their own side is beaten.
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
	Observer_Camera_Stop();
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
	Observer_Camera_Stop();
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
	Camera = {};
	_Inspected = -1;
	Observer_Hud_Reset();
	FpsCamera::Reset();
	_Watched = nullptr;
}


namespace
{
	bool Camera_Allowed()
	{
		return(Observer_View_Spectating() && TacticalMap && Scen && !Scen->IsInputLocked && !Session.Play);
	}


	bool On_Field(TechnoClass const * object, HouseClass const * house)
	{
		return(object && object->House == house && object->IsActive && !object->IsInLimbo && object->Strength > 0
			&& object->TClass && object->Visual_Character() != VISUAL_HIDDEN);
	}


	TechnoClass const * Inspected_Object()
	{
		if (_Inspected < 0) return nullptr;
		HouseClass const * house = Observer_View_House();
		if (!house || house->IsDefeated) return nullptr;

		// Removal can shift the vector, so only reuse a slot if its unique object ID still matches.
		int & slot = Camera.Index;
		if (slot < 0 || slot >= Technos.Count() || !Technos[slot] || Technos[slot]->ID != _Inspected) {
			for (slot = 0; slot < Technos.Count(); ++slot) {
				if (Technos[slot] && Technos[slot]->ID == _Inspected) break;
			}
		}
		return(slot < Technos.Count() && On_Field(Technos[slot], house) ? Technos[slot] : nullptr);
	}


	void Place_Camera(Point2D const & position)
	{
		TacticalMap->Set_Tactical_Position(position);
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	}
}


bool Observer_Camera_Center(Coord const & where)
{
	if (!Camera_Allowed()) return false;
	Observer_Camera_Stop();
	Point2D const from = TacticalMap->Get_Tactical_Position();
	Place_Camera(TacticalMap->Coord_To_Pixel_Absolute(where));
	if (TacticalMap->Get_Tactical_Position() != from) {
		Camera.Back = from;
		Camera.HasBack = true;
	}
	return true;
}


bool Observer_Camera_Base(HouseClass const * house)
{
	if (!Camera_Allowed() || !Observer_View_Is_Watchable(house) || house->IsDefeated || !Rule) return false;
	BuildingClass const * yard = nullptr;
	BuildingClass const * other = nullptr;
	for (int i = 0; i < Buildings.Count(); ++i) {
		auto const * building = Buildings[i];
		if (!On_Field(building, house) || !building->Class) continue;
		if (building->Class->IsConstructionYard || Rule->BuildConst.Is_In_List(building->Class)) {
			yard = building;
			if (building->IsLeader) break;
		} else if (!other && !building->Class->IsInsignificant) {
			other = building;
		}
	}
	if (yard) return Observer_Camera_Center(yard->Center_Coord());
	for (int i = 0; i < Units.Count(); ++i) {
		auto const * unit = Units[i];
		if (On_Field(unit, house) && Rule->Is_Base_Unit(unit->TClass)) {
			return Observer_Camera_Center(unit->Center_Coord());
		}
	}
	return other && Observer_Camera_Center(other->Center_Coord());
}


bool Observer_Camera_Has_Back()
{
	return Camera.HasBack && Camera_Allowed();
}


bool Observer_Camera_Back()
{
	if (!Observer_Camera_Has_Back()) return false;
	Observer_Camera_Stop();
	Place_Camera(Camera.Back);
	Camera.HasBack = false;
	return true;
}


bool Observer_Camera_Can_Follow()
{
	auto const * object = Camera_Allowed() ? Inspected_Object() : nullptr;
	return object && object->Is_Foot();
}


bool Observer_Camera_Follow()
{
	if (!Camera_Allowed()) return false;
	auto const * object = Inspected_Object();
	if (!object || !object->Is_Foot()) return false;
	if (Camera.Following) return true;
	Camera.Back = TacticalMap->Get_Tactical_Position();
	Camera.HasBack = true;
	Place_Camera(TacticalMap->Coord_To_Pixel_Absolute(object->Center_Coord()));
	Camera.FollowAt = TacticalMap->Get_Tactical_Position();
	Camera.Zoom = Camera_Zoom_Target();
	Camera.Following = true;
	return true;
}


bool Observer_Camera_Following()
{
	return Camera.Following && Camera_Allowed();
}


void Observer_Camera_Stop()
{
	Camera.Following = false;
}


void Observer_Camera_Update()
{
	if (_Inspected < 0) return;
	auto const * object = Inspected_Object();
	if (!object) {
		_Inspected = -1;
		Observer_Camera_Stop();
		return;
	}
	if (!Camera.Following) return;

	// A scroll may still be queued for the next tactical AI tick.
	if (!Camera_Allowed() || Camera_Zoom_Target() != Camera.Zoom
		|| TacticalMap->Get_Tactical_Position() != Camera.FollowAt || TacticalMap->DesiredTacticalCoord != Camera.FollowAt) {
		Observer_Camera_Stop();
		return;
	}
	Point2D const target = TacticalMap->Clamp_Pixel_To_Tactical(TacticalMap->Coord_To_Pixel_Absolute(object->Center_Coord()));
	if (target != Camera.FollowAt) {
		Place_Camera(target);
		Camera.FollowAt = TacticalMap->Get_Tactical_Position();
	}
}
