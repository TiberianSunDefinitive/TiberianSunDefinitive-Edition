/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aitactics.h"

class Cell;
class FootClass;
class HouseClass;
class SuperClass;
class TeamClass;
class TechnoClass;

/*
 * Engine side of Stage 9 Part A (rules in aitactics.h): maintains each "new" computer house's
 * TACT record in AIMemory, folded into the frame digest. Drives EMP, Firestorm and Radar Scan,
 * superweapon-timed waves, retreat and fallback, subterranean APC drops, grouped strike aircraft,
 * and public-setup/sighting Nod detection for precaution home sensors. Classic seats and campaign
 * missions never run here.
 */
namespace AITacticsControl
{
	bool Runs_Powers(HouseClass const * house);
	bool Runs_Retreat(HouseClass const * house);
	bool Runs_Faction(HouseClass const * house);

	/// Per-frame tactical pass from HouseClass::AI for new computer houses.
	void House_AI(HouseClass * house);

	/// Active Radar Scan reveal disc for AIVision::Update (honest wall-ignoring looker).
	bool Active_Scan_Looker(HouseClass const * house, int & x, int & y, int & radius);

	/// Stage 1b match-start Tiberium field centres persisted in the house's TACT record.
	void Ensure_Fields(HouseClass const * house);
	int Field_Count(HouseClass const * house);
	bool Field_At(HouseClass const * house, int index, Cell & cell);

	/// Called when AIKnowControl::Note_Seen observes an enemy object: latches SeenNodMask if Nod tech is seen.
	void Note_Seen_Enemy(HouseClass const * house, TechnoClass const * object);

	/// True when any live non-allied house was seen as Nod, fixed as Nod in public setup, or started as Random.
	bool Enemy_May_Be_Nod(HouseClass const * house);

	/// True when HouseClass::AI_Super_Weapons must hold an offensive superweapon for an active wave.
	bool Super_Reserved(HouseClass const * house, SuperClass const * super);

	/// Coordinates holding a ready wave (home or staging) up to AISuperWaveHold frames and firing its superweapon.
	/// Returns true while the wave must keep waiting; false when the wave may proceed (having fired if ready).
	bool Wave_Hold(HouseClass * house, int army_id, int phase, int tx, int ty, bool under_fire);

	/// True when the unit is currently held on retreat/fallback cooldown or on a subterranean drop mission.
	bool Holds_Unit(HouseClass const * house, FootClass const * foot);

	/// Holds a 1-aircraft autocreate strike team briefly when another strike aircraft can group with it.
	bool Hold_Single_Air_Team(TeamClass * team);

	/// Formats the TACTSUM match-end summary body for a new computer house; "" otherwise.
	void Summary(HouseClass const * house, char * buffer, int size);
}
