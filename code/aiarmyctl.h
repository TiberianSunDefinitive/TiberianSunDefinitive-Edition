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
class UnitTypeClass;

/*
 * The engine side of stage 4, waves that gather and fight (rules in aiarmy.h): keeps each "new" computer house's army,
 * the ARMY record of the memory block, which goes into the frame check. An attack team that is ready to leave joins the
 * army instead; the army moves its ground units itself and lets its teams go at the target, where their scripts run as
 * before. Simulation code: whole numbers, the shared random numbers only, game state only. A classic house never gets
 * here: every query answers as if no army existed.
 */
namespace AIArmyControl
{
	/// Does stage 4 run for the house: AIFix::New_Army and a memory slot?
	bool Runs(HouseClass const * house);

	/// An attack team is ready to leave (TeamClass::AI, before Flag_Into_Action). True when it joined the army, or waits
	/// at home for the army that is on its way (it makes the next army): it must not leave now. False for every team that leaves as before
	/// (classic houses, aircraft teams, base defence, teams no pick made, no target known).
	bool Join(TeamClass * team);

	/// Does an army of the team's house hold the team now, or lead it as the raid? Its script does not run; the army moves
	/// its units.
	bool Holds(TeamClass const * team);

	/// Does the army of the team's house hold the team now (the raid not counted)? Those teams count as one under the cap.
	bool Gathers(TeamClass const * team);

	/// Is the team in the army of its house that still gathers at home, before it ever left? Never a raid, a defence team or
	/// a team not yet full (those wait for every member, so none may be taken from them).
	bool Gathers_Home(TeamClass const * team);

	/// Takes a unit out of a team for which Gathers_Home holds, for another job of the house: out of the team and the army's
	/// list at once. False, and nothing done, for any other unit and for the last ground unit of its team.
	bool Release_Unit(FootClass * foot);

	/// The house's factory may build the army's sensor now: true with its UnitTypes index (AIScoutControl::Build_Request).
	bool Sensor_Request(HouseClass * house, int & type);

	/// A unit was built (AIScoutControl::Just_Built): true when it is the army's sensor, held back from the teams.
	bool Sensor_Built(HouseClass * house, TechnoClass * product);

	/// A unit of a team was hurt by source (TeamClass::Took_Damage). True when an army holds the team: the army answers
	/// the shooter, leaves early or goes home, and the team's own reaction does not run.
	bool Took_Damage(TeamClass * team, FootClass * unit, TechnoClass * source);

	/// Every frame for every house, after AIAttackControl::House_AI: the army's next step.
	void House_AI(HouseClass * house);

	/// The first-wave deadline came (AIAttackControl): the army at home, or the one its forced teams make now, leaves at once.
	void Deadline(HouseClass * house);

	/// May a soldier of the team step off Tiberium like a soldier in no team? True for one an army holds.
	bool Soldier_Steps_Off(TeamClass const * team);

	/// tactics-2441: true when an army is at home near departure or marching to staging with a known target.
	bool Wave_Near_Commit(HouseClass const * house, int max_frames, int & army_id, int & tx, int & ty);

	/// The ARMYSUM part of a new house's match summary; "" for any other house.
	void Summary(HouseClass const * house, char * buffer, int size);
}
