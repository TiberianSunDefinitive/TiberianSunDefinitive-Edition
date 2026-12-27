#include "always.h"

#include "announcewatch.h"

#include "_map.h"
#include "_rules.h"
#include "aircraft.h"
#include "building.h"
#include "builtype.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "msglist.h"
#include "goptions.h"
#include "rules.h"
#include "session.h"
#include "stimer.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "vox.h"

#include "cloak.hh"

#include <unordered_set>

namespace
{
	int const SENSOR_SCAN_FRAMES = 15;
	int const SENSOR_DELAY = TIMER_SECOND * 45;
	int const LIGHT_DELAY = TIMER_SECOND * 30;
	int const LIFEFORM_DELAY = TIMER_SECOND * 180;
	int const ICE_CRACK_MSG_DELAY = TIMER_SECOND * 45;
	int const ICE_CRACK_VOX_DELAY = TIMER_SECOND * 180;
	int const ICE_BREAK_MSG_DELAY = TIMER_SECOND * 20;

	CDTimerClass<SystemTimerClass> SensorDelay;
	CDTimerClass<SystemTimerClass> LightDelay;
	CDTimerClass<SystemTimerClass> LifeformDelay;
	CDTimerClass<SystemTimerClass> IceCrackMsgDelay;
	CDTimerClass<SystemTimerClass> IceCrackVoxDelay;
	CDTimerClass<SystemTimerClass> IceBreakMsgDelay;

	std::unordered_set<int> InRange;
	std::unordered_set<int> LifeformsInView;
	int LastScanFrame = -1;
	int LastIceFrame = -1;

	bool Watching(void)
	{
		return(Options.IsExtendedAnnouncer && PlayerPtr != NULL && !PlayerPtr->IsObserver);
	}

	bool Is_Enemy_House(HouseClass const * house)
	{
		if (house == NULL || house->Class == NULL || PlayerPtr->Is_Ally(house)) {
			return(false);
		}
		return(!house->Class->IsMultiplayPassive && house->Class->House != HOUSE_NEUTRAL && house->Class->Side != SIDE_CIVILIAN);
	}

	void Message(char const * text, HouseClass const * house)
	{
		Session.Messages.Add_Message(NULL, 0, text, house->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	bool In_Sensor_Range(FootClass const * foot, DynamicVectorClass<BuildingClass const *> const & sensors)
	{
		if (foot == NULL || foot->IsInLimbo || !foot->IsActive || foot->Strength <= 0 || !Is_Enemy_House(foot->House)) {
			return(false);
		}
		Cell const where = foot->Center_Coord().As_Cell();
		for (int index = 0; index < sensors.Count(); index++) {
			BuildingClass const * sensor = sensors[index];
			Cell const centre = sensor->Center_Coord().As_Cell();
			int const radius = sensor->Class->CloakRadiusInCells;
			int const dx = where.X - centre.X;
			int const dy = where.Y - centre.Y;
			if (dx * dx + dy * dy <= radius * radius) {
				return(true);
			}
		}
		return(false);
	}

	bool Is_Tiberium_Lifeform(UnitClass const * unit)
	{
		return(unit != NULL && unit->Class != NULL && (unit->Class->IsSmallVisceroid || unit->Class->IsLargeVisceroid));
	}

	/*
	**	Speaks "Tiberium lifeform detected" when a visceroid the player does not own comes into clear view.
	**	Campaign maps speak their own lifeform lines from triggers, so only the other game types hear it here.
	*/
	void Lifeform_Scan(void)
	{
		if (Session.Type == GAME_NORMAL) {
			LifeformsInView.clear();
			return;
		}
		std::unordered_set<int> now;
		bool appeared = false;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * unit = Units[index];
			if (!Is_Tiberium_Lifeform(unit) || !unit->IsActive || unit->IsInLimbo || unit->Strength <= 0) continue;
			if (unit->House != NULL && PlayerPtr->Is_Ally(unit->House)) continue;
			Coord const where = unit->Center_Coord();
			if (Map.Is_Shrouded(where) || Map.Is_Fogged(where)) continue;
			int const id = unit->Fetch_ID();
			now.insert(id);
			appeared = appeared || LifeformsInView.find(id) == LifeformsInView.end();
		}
		LifeformsInView.swap(now);
		if (!appeared || LifeformDelay > 0) {
			return;
		}
		VoxType const voice = Restored_Voice_Or(VOX_00_N243, Restored_Voice_Or(VOX_01_N068, VOX_NONE));
		if (voice != VOX_NONE) {
			LifeformDelay = LIFEFORM_DELAY;
			Speak(voice);
		}
	}
}


void AnnounceWatch::Sensor_AI(void)
{
	if (!Watching()) {
		InRange.clear();
		LifeformsInView.clear();
		return;
	}
	if (Frame < LastScanFrame) {
		InRange.clear();
		LifeformsInView.clear();
		LastScanFrame = -1;
	}
	if (LastScanFrame >= 0 && Frame - LastScanFrame < SENSOR_SCAN_FRAMES) {
		return;
	}
	LastScanFrame = Frame;
	Lifeform_Scan();

	DynamicVectorClass<BuildingClass const *> sensors;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building != NULL && building->House == PlayerPtr && building->IsActive && !building->IsInLimbo
			&& building->Class->IsSensorArray && building->Class->CloakRadiusInCells > 0 && building->Is_Powered_On()) {
			sensors.Add(building);
		}
	}
	if (sensors.Count() == 0) {
		InRange.clear();
		return;
	}

	std::unordered_set<int> now;
	bool entered = false;
	bool cloaked = false;
	bool burrowed = false;
	auto consider = [&](FootClass const * foot) {
		if (!In_Sensor_Range(foot, sensors)) {
			return;
		}
		int const id = foot->Fetch_ID();
		now.insert(id);
		if (InRange.find(id) == InRange.end()) {
			entered = true;
			cloaked = cloaked || foot->Cloak != UNCLOAKED;
			burrowed = burrowed || !foot->Not_Underground();
		}
	};
	for (int index = 0; index < Units.Count(); index++) consider(Units[index]);
	for (int index = 0; index < Infantry.Count(); index++) consider(Infantry[index]);
	for (int index = 0; index < Aircraft.Count(); index++) consider(Aircraft[index]);
	InRange.swap(now);

	if (!entered || SensorDelay > 0) {
		return;
	}
	SensorDelay = SENSOR_DELAY;
	Message("Enemy units in sensor range.", PlayerPtr);
	if (cloaked) {
		Speak(VOX_CLOAKED_DETECTED);
	} else if (burrowed) {
		Speak(VOX_SUBTERRANEAN_DETECTED);
	} else {
		Speak(VOX_ENEMY_UNITS_DETECTED);
	}
}


void AnnounceWatch::Light_Caught(TechnoClass const * tower, TechnoClass const * target)
{
	if (!Watching() || tower == NULL || target == NULL || tower->House != PlayerPtr || !Is_Enemy_House(target->House)) {
		return;
	}
	if (LightDelay > 0) {
		return;
	}
	LightDelay = LIGHT_DELAY;
	Message("Light tower has caught an enemy.", PlayerPtr);
	Speak(VOX_ENEMY_SPOTTED);
}


void AnnounceWatch::Ice_Cracked(FootClass const * mover)
{
	if (mover == NULL || PlayerPtr == NULL || PlayerPtr->IsObserver || mover->House != PlayerPtr) {
		return;
	}
	if (Frame < LastIceFrame) {
		IceCrackMsgDelay = 0;
		IceCrackVoxDelay = 0;
		IceBreakMsgDelay = 0;
	}
	LastIceFrame = Frame;

	if (IceCrackMsgDelay == 0) {
		IceCrackMsgDelay = ICE_CRACK_MSG_DELAY;
		Message("Warning: Thin ice cracking under heavy vehicle.", PlayerPtr);
	}
	if (Session.Type != GAME_NORMAL && Options.IsExtendedAnnouncer && IceCrackVoxDelay == 0) {
		VoxType const voice = Restored_Voice_Or(VOX_38_N028, VOX_NONE);
		if (voice != VOX_NONE) {
			IceCrackVoxDelay = ICE_CRACK_VOX_DELAY;
			Speak(voice);
		}
	}
}


void AnnounceWatch::Ice_Broken(FootClass const * mover)
{
	if (mover == NULL || PlayerPtr == NULL || PlayerPtr->IsObserver || mover->House != PlayerPtr) {
		return;
	}
	if (Frame < LastIceFrame) {
		IceCrackMsgDelay = 0;
		IceCrackVoxDelay = 0;
		IceBreakMsgDelay = 0;
	}
	LastIceFrame = Frame;

	if (IceBreakMsgDelay == 0) {
		IceBreakMsgDelay = ICE_BREAK_MSG_DELAY;
		Message("Warning: Ice broke under your vehicle!", PlayerPtr);
	}
}
