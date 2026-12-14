/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class FootClass;
class HouseClass;
class TeamClass;
class TechnoClass;
class TechnoTypeClass;

/*
 * The scout of a "new" computer house (stage 1a of modernization/docs/_triage/plan-ai-overhaul-v2.md, "The scout").
 * The house holds its scout in a one-unit team it makes itself (a team type made at run time, with the top recruiting
 * rank and members no other team, base defence or King of the Hill may take); the scout moves rather than fights,
 * turns away when hit and is replaced with a back-off. Where it looks is the search's (aisearchctl.h). Simulation:
 * every machine runs it alike, from the vision pass, the production code and the team code, for houses
 * AISearchControl::Runs holds for only.
 */
namespace AIScoutControl
{
	/// May the house order the type as its scout now: its side's, a factory of its own builds it, room on a pad? A seer
	/// may be a type that deploys into a building (a mobile sensor, artillery that sees over walls).
	bool Can_Order(HouseClass * house, TechnoTypeClass const * type, bool seer = false);

	/// Is the team one of the scout teams this code made?
	bool Is_Scout_Team(TeamClass const * team);

	/// The house's vision pass (every 6 frames): drives the scouts' legs, lets go of scouts that turned back, finds,
	/// orders or picks a new scout when one is wanted. period is the frames since the last pass.
	void Update(HouseClass * house, int period);

	/// TeamClass::AI of a scout team: deletes the team once it has no member. The team may be gone on return.
	void Team_AI(TeamClass * team);

	/// A member of a scout team took damage from source: the scout turns back home.
	void Took_Damage(TeamClass * team, FootClass * unit, TechnoClass const * source);

	/// The scout type the house wants from a factory (aircraft or not), for HouseClass::AI_Unit and AI_Aircraft;
	/// false when it wants none, the factory already builds it, or it cannot be built or paid for now.
	bool Build_Request(HouseClass * house, bool aircraft, int & type);

	/// HouseClass::Just_Built: a scout the house ordered is kept back from the teams until the next pass takes it.
	void Just_Built(HouseClass * house, TechnoClass * product);

	/// Stage 4: is the team the one-unit team that holds an army's mobile sensor (also a scout team)?
	bool Is_Sensor_Team(TeamClass const * team);

	/// The UnitTypes index of the cheapest ground unit that unfolds into a sensor array the house can order and pay for
	/// now, -1 none.
	int Sensor_Type(HouseClass * house);

	/// Holds a mobile sensor for an army in a one-unit team: the unit built (built >= 0), else an idle one. Its ID, -1
	/// none, -2 when the built one is still leaving its factory.
	int Take_Sensor(HouseClass * house, int built);

	/// The held sensor with this ID, NULL when no sensor team holds it.
	FootClass * Sensor_Unit(HouseClass const * house, int id);

	/// Lets a held sensor go home, free for the teams again.
	void Free_Sensor(HouseClass * house, int id, char const * why);

	/// A held sensor that stands within reach of (x,y) deploys there: 1 deployed (no longer held), 0 still on its way (or
	/// sent to a cell it can deploy on), -1 it cannot (let go).
	int Deploy_Sensor(HouseClass * house, int id, int x, int y, int reach);
}
