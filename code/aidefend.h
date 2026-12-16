/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class BuildingClass;
class FootClass;
class HouseClass;
class TechnoClass;
class UnitClass;

/*
 * The base defence of a "new" computer house in the game (rules in basedefence.h). Runs only where
 * AIFix::New_Defence holds; a classic house never gets here. The incident record is the DFNC record of the
 * computer memory block (aimemory.h) and goes into the frame check.
 */
namespace AIDefend
{
	/// A building of the house was hit by a ground unit or infantry. False if the house has no record slot (the
	/// caller then answers the old way).
	bool Base_Attacked(BuildingClass * building, TechnoClass const * enemy);

	/// One of the house's own units was hit by an enemy (a fleeing harvester aside, see Harvester_Answers). Within the
	/// leash of the base centre a ground attack goes into the incident; further out it gets no answer while an
	/// incident is open. False: the caller answers the old way (an aircraft, or a unit far out with no incident).
	bool Unit_Attacked(FootClass * victim, TechnoClass const * enemy);

	/// A shot by source is about to hurt an object of victim and mark source in victim's sight
	/// (AIVision::Note_Attacker): notes whether victim saw source before it, for the answer to this hit.
	void Note_Shot(TechnoClass const * source, HouseClass const * victim);

	/// Was the shooter in the house's sight before the hit being handled now marked it (Note_Shot's reading; else
	/// whether it is seen now)? For stage 4's army (aiarmyctl.cpp): fire from out of sight.
	bool Shooter_Seen(TechnoClass const * shooter, HouseClass const * house);

	/// The leash, the return to posts and the end of an incident. Call from HouseClass::AI every frame.
	void House_AI(HouseClass * house);

	/// The unit type to build while the house holds at its defences, or -1. Called from HouseClass::AI_Unit.
	int Counter_Unit(HouseClass * house);

	/// An object is being deleted: a defender drops out of its group (and counts as lost when it died).
	void Forget(TechnoClass const * object);

	/// Empties every house's record (new scenario).
	void Reset(void);

	/// The match-end summary line of a computer house.
	void Log_Summary(HouseClass const * house);

	/// Does a hit on this unit go to Harvester_Hit (a harvester of a "new" house, not docked, not in a team)? The
	/// old base-defence routine then leaves it alone.
	bool Harvester_Answers(TechnoClass const * victim);

	/// A harvester of a "new" house was hit by an enemy: it flees home when flee is set (not when it crushes the
	/// shooter) and the raid calls its escort once. False if no raid could be recorded (the caller acts as before).
	bool Harvester_Hit(UnitClass * harvester, TechnoClass * source, bool flee);

	/// Is the harvester held at home by a raid? Called from its harvest mission, which then waits; a held harvester
	/// away from home is sent there again.
	bool Harvester_Held(UnitClass * harvester);

	/// A base-defence team of the house was made (TeamClass's constructor).
	void Defence_Team_Made(HouseClass * house);

	/// The attack lock of the trigger pick: fewer defence teams than the minimum, unless a "new" house has reached
	/// the minimum once in this match.
	bool Attacks_Locked(HouseClass const * house);

	/// Is an incident of the house open (its base under attack)? aifair-3602: no force leaves for a veinhole then.
	bool Incident_Open(HouseClass const * house);

	/// Is the unit out in a base-defence group or a harvester escort (King of the Hill keeps such units apart)?
	bool Is_Defending(FootClass const * foot);
}
