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

	static_assert(CommandeerPick::Check(DriverFacts{true, true, true}, VehicleFacts{true, false, false, true, false, false, false, 0, true}) == COMMANDEER_OK);

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
