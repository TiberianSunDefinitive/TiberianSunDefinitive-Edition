/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which soldier may commandeer which civilian vehicle, and when it is refused.

#include "commandeerpick.h"

#include <cstdio>


namespace {

int Failures = 0;


void Expect(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


constexpr CommandeerPick::DriverFacts Driver()
{
	return(CommandeerPick::DriverFacts{true, true, true});
}


constexpr CommandeerPick::VehicleFacts Car()
{
	return(CommandeerPick::VehicleFacts{true, false, false, true, false, false, false, 0, true});
}

}	// namespace


int main()
{
	using namespace CommandeerPick;

	Expect(Check(Driver(), Car()) == COMMANDEER_OK, "light infantry takes an empty civilian car");

	DriverFacts driver = Driver();
	driver.Marked = false;
	Expect(Check(driver, Car()) == COMMANDEER_NOT_DRIVER, "an unmarked soldier (cyborg, jumpjet, hijacker) cannot");
	driver = Driver();
	driver.HumanHouse = false;
	Expect(Check(driver, Car()) == COMMANDEER_COMPUTER, "a computer player's soldier never does");
	driver = Driver();
	driver.OnMap = false;
	Expect(Check(driver, Car()) == COMMANDEER_NOT_DRIVER, "a soldier off the map cannot");

	VehicleFacts car = Car();
	car.Marked = false;
	Expect(Check(Driver(), car) == COMMANDEER_NOT_VEHICLE, "an unmarked vehicle is refused");
	car = Car();
	car.Train = true;
	Expect(Check(Driver(), car) == COMMANDEER_NOT_VEHICLE, "a train is refused");
	car = Car();
	car.Armed = true;
	Expect(Check(Driver(), car) == COMMANDEER_ARMED, "an armed variant is refused even when marked");
	car = Car();
	car.PassiveHouse = false;
	Expect(Check(Driver(), car) == COMMANDEER_NOT_CIVILIAN, "a vehicle of a playing house is refused");
	car = Car();
	car.InTeam = true;
	Expect(Check(Driver(), car) == COMMANDEER_TEAM, "a vehicle in a scripted team is refused");
	car = Car();
	car.Tagged = true;
	Expect(Check(Driver(), car) == COMMANDEER_TRIGGER, "a vehicle with a trigger is refused");
	car = Car();
	car.Driven = true;
	Expect(Check(Driver(), car) == COMMANDEER_OCCUPIED, "a vehicle that already has a driver is refused");
	car = Car();
	car.Occupants = 1;
	Expect(Check(Driver(), car) == COMMANDEER_OCCUPIED, "a vehicle with someone inside is refused");
	car = Car();
	car.OnMap = false;
	Expect(Check(Driver(), car) == COMMANDEER_NOT_VEHICLE, "a vehicle off the map is refused");
	car = Car();
	car.SelfDeploys = true;
	Expect(Check(Driver(), car) == COMMANDEER_NOT_VEHICLE, "a type that deploys by itself is refused");

	car = Car();
	car.Armed = true;
	car.PassiveHouse = false;
	Expect(Check(Driver(), car) == COMMANDEER_ARMED, "an armed vehicle reports the weapon first");

	// civ-3011: a parked car a team type lists is held only in the campaign; a team holds it everywhere.
	using CommandeerPick::Held_For_Team;
	Expect(!Held_For_Team(false, true, false), "skirmish: a parked car a traffic team type lists is free to take");
	Expect(Held_For_Team(false, true, true), "campaign: a car a team type lists stays held for the mission script");
	Expect(Held_For_Team(true, false, false) && Held_For_Team(true, true, false) && Held_For_Team(true, false, true), "a car in a team is held in every game");
	Expect(!Held_For_Team(false, false, true) && !Held_For_Team(false, false, false), "a car no team wants is free");
	car = Car();
	car.InTeam = Held_For_Team(false, true, false);
	Expect(Check(Driver(), car) == COMMANDEER_OK, "skirmish: the listed parked car can be commandeered");
	car.InTeam = Held_For_Team(false, true, true);
	Expect(Check(Driver(), car) == COMMANDEER_TEAM, "campaign: the listed parked car is refused as before");

	// civ-3011: mixed-squad cursor/order promotion when the lead unit returns a non-offensive fallback action.
	Expect(Can_Promote_Squad_Action(ACTION_NOMOVE, false, false, false), "armed lead (E2/Titan) returning ACTION_NOMOVE promotes enter/capture");
	Expect(Can_Promote_Squad_Action(ACTION_NONE, false, false, false), "immobile lead returning ACTION_NONE promotes enter/capture");
	Expect(Can_Promote_Squad_Action(ACTION_SELECT, false, false, false), "unarmed vehicle lead (APC/MCV) over non-owned target promotes capture");
	Expect(!Can_Promote_Squad_Action(ACTION_SELECT, true, false, false), "selecting the player's own unit keeps ACTION_SELECT");
	Expect(Can_Promote_Squad_Action(ACTION_ATTACK_SUPPORT, false, false, false), "medic or repair vehicle lead promotes engineer/hijacker capture");
	Expect(Can_Promote_Squad_Action(ACTION_MOVE, false, true, false), "aircraft lead returning cell ACTION_MOVE without force-move promotes");
	Expect(!Can_Promote_Squad_Action(ACTION_MOVE, false, true, true), "aircraft lead with force-move held keeps ACTION_MOVE");
	Expect(!Can_Promote_Squad_Action(ACTION_MOVE, false, false, false), "ground unit ACTION_MOVE is not replaced");
	Expect(!Can_Promote_Squad_Action(ACTION_ATTACK, false, false, false) && !Can_Promote_Squad_Action(ACTION_TOGGLE_SELECT, false, false, false), "offensive or shift-select lead actions are preserved");
	Expect(Is_Promoted_Squad_Action(ACTION_ENTER) && Is_Promoted_Squad_Action(ACTION_CAPTURE) && Is_Promoted_Squad_Action(ACTION_DAMAGE), "enter, capture and multi-engineer damage are promotable");
	Expect(!Is_Promoted_Squad_Action(ACTION_ATTACK) && !Is_Promoted_Squad_Action(ACTION_NOMOVE) && !Is_Promoted_Squad_Action(ACTION_SELECT), "attack, nomove and select are never promoted");

	static_assert(CommandeerPick::Check(DriverFacts{true, true, true}, VehicleFacts{true, false, false, true, false, false, false, 0, true}) == COMMANDEER_OK);

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
