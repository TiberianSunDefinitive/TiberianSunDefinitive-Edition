/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "passengerroster.h"

#include <cstdio>

namespace
{

int Failures = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		Failures++;
	}
}


void Test_Host_Classification_And_Eject_Readiness(void)
{
	PassengerRoster::HostFacts apc;
	apc.Active = true;
	apc.Strength = 200;
	apc.PlayerControlled = true;
	apc.IsUnit = true;
	apc.MaxPassengers = 5;
	apc.CargoCount = 3;
	Check(PassengerRoster::Classify_Host(apc) == PassengerRoster::HOST_TRANSPORT, "loaded player APC qualifies for transport roster");
	Check(PassengerRoster::Host_Can_Eject_Now(apc), "surface stationary/rolling APC can eject now");

	PassengerRoster::HostFacts burrowed = apc;
	burrowed.NotUnderground = false;
	Check(PassengerRoster::Classify_Host(burrowed) == PassengerRoster::HOST_TRANSPORT, "burrowed Subterranean APC still displays passenger roster");
	Check(!PassengerRoster::Host_Can_Eject_Now(burrowed), "burrowed Subterranean APC cannot eject underground");

	PassengerRoster::HostFacts loaner = apc;
	loaner.Loaner = true;
	Check(PassengerRoster::Classify_Host(loaner) == PassengerRoster::HOST_NONE, "loaner reinforcement transport does not expose player eject roster");

	PassengerRoster::HostFacts garrison;
	garrison.Active = true;
	garrison.Strength = 600;
	garrison.PlayerControlled = true;
	garrison.IsBuilding = true;
	garrison.CanBeOccupied = true;
	garrison.CargoCount = 4;
	Check(PassengerRoster::Classify_Host(garrison) == PassengerRoster::HOST_GARRISON, "occupied civilian structure qualifies for garrison roster");
	Check(PassengerRoster::Host_Can_Eject_Now(garrison), "occupied civilian structure can eject occupants");

	PassengerRoster::HostFacts shooting_garrison = garrison;
	shooting_garrison.GarrisonShooting = true;
	Check(!PassengerRoster::Host_Can_Eject_Now(shooting_garrison), "garrison pauses eject during active GarrisonShooter shot");

	PassengerRoster::HostFacts orca_transport;
	orca_transport.Active = true;
	orca_transport.Strength = 250;
	orca_transport.PlayerControlled = true;
	orca_transport.IsAircraft = true;
	orca_transport.MaxPassengers = 5;
	orca_transport.CargoCount = 2;
	orca_transport.OnGround = false;
	orca_transport.InAir = true;
	orca_transport.HeightAGL = 120;
	Check(PassengerRoster::Classify_Host(orca_transport) == PassengerRoster::HOST_TRANSPORT, "airborne Orca Transport still displays passenger roster");
	Check(!PassengerRoster::Host_Can_Eject_Now(orca_transport), "airborne Orca Transport cannot eject until landed");

	orca_transport.OnGround = true;
	orca_transport.InAir = false;
	orca_transport.HeightAGL = 0;
	Check(PassengerRoster::Host_Can_Eject_Now(orca_transport), "landed Orca Transport on open ground can eject");

	PassengerRoster::HostFacts carryall = orca_transport;
	carryall.MaxPassengers = 1;
	carryall.CargoCount = 1;
	carryall.TotedVehicle = true;
	carryall.HeightAGL = 24;
	Check(PassengerRoster::Host_Can_Eject_Now(carryall), "settled Carryall with toted vehicle can drop off its vehicle");

	PassengerRoster::HostFacts hijacked;
	hijacked.Active = true;
	hijacked.Strength = 400;
	hijacked.PlayerControlled = true;
	hijacked.IsUnit = true;
	hijacked.Commandeered = true;
	hijacked.CargoCount = 1;
	Check(PassengerRoster::Classify_Host(hijacked) == PassengerRoster::HOST_COMMANDEERED, "commandeered vehicle exposes driver card");
	Check(PassengerRoster::Host_Can_Eject_Now(hijacked), "commandeered vehicle can disembark its hijacker");
}


void Test_Boarding_Order_Reverses_Lifo_Cargo(void)
{
	int order[PassengerRoster::MAX_CARDS] = {};
	int const shown = PassengerRoster::Boarding_Order(4, order);
	Check(shown == 4, "4 passengers all shown");
	Check(order[0] == 3 && order[1] == 2 && order[2] == 1 && order[3] == 0, "LIFO cargo hold is reversed to FIFO boarding order");

	int capped[PassengerRoster::MAX_CARDS] = {};
	int const capped_shown = PassengerRoster::Boarding_Order(15, capped);
	Check(capped_shown == PassengerRoster::MAX_CARDS, "large multi-transport cargo caps cleanly at MAX_CARDS");
	Check(capped[0] == 14 && capped[11] == 3, "first MAX_CARDS boarders stay in stable left-to-right order");
}


void Test_Layout_Fits_Between_Edges_And_Command_Panel(void)
{
	PassengerRoster::StripLayout const single = PassengerRoster::Compute_Layout(1, 320.0f, 1980.0f, 0.0f, 0.0f, 3200.0f, 2800.0f);
	Check(single.Shown == 1, "single passenger lays out 1 card");
	Check(single.W >= 188.0f, "single-card strip keeps minimum header width");
	Check(single.X == 320.0f, "strip anchors above BAR_SELECTION");
	Check(single.Y + single.H <= 1980.0f, "strip sits above the command bar");

	PassengerRoster::StripLayout const tight = PassengerRoster::Compute_Layout(10, 200.0f, 1000.0f, 0.0f, 0.0f, 1200.0f, 760.0f);
	Check(tight.Shown > 0 && tight.Shown <= 10, "tight horizontal span shrinks cards or caps count");
	Check(tight.X + tight.W <= 748.0f + 0.01f, "strip stays clear of selection command panel on the right");
}


void Test_Single_And_Shift_Same_Type_Eject(void)
{
	int const types[5] = {10, 22, 10, 35, 10};
	bool const ready[5] = {true, true, false, true, true};
	int picked[5] = {};

	int const one = PassengerRoster::Pick_Eject_Slots(types, ready, 5, 1, false, picked);
	Check(one == 1 && picked[0] == 1, "plain click disembarks only the clicked passenger");

	int const blocked = PassengerRoster::Pick_Eject_Slots(types, ready, 5, 2, false, picked);
	Check(blocked == 0, "passenger in an airborne/burrowed host is not picked");

	int const same_type = PassengerRoster::Pick_Eject_Slots(types, ready, 5, 0, true, picked);
	Check(same_type == 2 && picked[0] == 0 && picked[1] == 4, "Shift-click disembarks all ready passengers of the clicked unit type");
}

}


int main(void)
{
	Test_Host_Classification_And_Eject_Readiness();
	Test_Boarding_Order_Reverses_Lifo_Cargo();
	Test_Layout_Fits_Between_Edges_And_Command_Panel();
	Test_Single_And_Shift_Same_Type_Eject();
	if (Failures != 0) {
		std::fprintf(stderr, "%d passengerroster checks failed\n", Failures);
		return(1);
	}
	std::puts("passengerrostertest ok");
	return(0);
}
