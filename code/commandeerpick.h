/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Which soldier may commandeer which civilian vehicle (UnitClass::Can_Be_Commandeered_By), kept free of game
// state so it can be tested.
namespace CommandeerPick
{
	struct DriverFacts {
		bool Marked;			// The infantry type has Commandeer=yes.
		bool HumanHouse;		// Computer players never commandeer.
		bool OnMap;
	};

	struct VehicleFacts {
		bool Marked;			// The vehicle type has Commandeerable=yes.
		bool Armed;				// The type or the vehicle has any weapon.
		bool Train;				// A train, or a vehicle linked to one that follows it.
		bool PassiveHouse;		// Owned by a passive (civilian) house.
		bool InTeam;			// In a scripted team, or a team type of its house may still recruit it.
		bool Tagged;			// A trigger is attached.
		bool Driven;			// Already commandeered.
		int Occupants;
		bool OnMap;
		bool SelfDeploys;		// The type uses the deploy order itself (deploys, harvests, levels, pulses).
	};

	enum ResultType {
		COMMANDEER_OK,
		COMMANDEER_NOT_DRIVER,
		COMMANDEER_COMPUTER,
		COMMANDEER_NOT_VEHICLE,
		COMMANDEER_ARMED,
		COMMANDEER_NOT_CIVILIAN,
		COMMANDEER_TEAM,
		COMMANDEER_TRIGGER,
		COMMANDEER_OCCUPIED,
	};

	constexpr ResultType Check(DriverFacts const & driver, VehicleFacts const & vehicle)
	{
		if (!driver.Marked || !driver.OnMap) {
			return(COMMANDEER_NOT_DRIVER);
		}
		if (!driver.HumanHouse) {
			return(COMMANDEER_COMPUTER);
		}
		if (!vehicle.Marked || vehicle.Train || vehicle.SelfDeploys || !vehicle.OnMap) {
			return(COMMANDEER_NOT_VEHICLE);
		}
		if (vehicle.Armed) {
			return(COMMANDEER_ARMED);
		}
		if (vehicle.Driven || vehicle.Occupants > 0) {
			return(COMMANDEER_OCCUPIED);
		}
		if (!vehicle.PassiveHouse) {
			return(COMMANDEER_NOT_CIVILIAN);
		}
		if (vehicle.InTeam) {
			return(COMMANDEER_TEAM);
		}
		if (vehicle.Tagged) {
			return(COMMANDEER_TRIGGER);
		}
		return(COMMANDEER_OK);
	}
}
