/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"

#include "enviro.h"

#include "globals.h"
#include "house.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"

#include <algorithm>

EnvironmentClass Environment;


/// <summary>
/// Creates the carry over environment in its empty state.
/// This routine ensures that a scenario played without a predecessor inherits nothing
/// from a previous mission.
/// </summary>
EnvironmentClass::EnvironmentClass(void):
	CarryOverMoney(0),
	MissionTimer(0),
	Difficulty(DIFF_NORMAL),
	Stage(0)
{
	for (int i = 0; i < ARRAY_SIZE(Globals); i++) {
		Globals[i] = 0;
	}
}


/// <summary>
/// Destroys the carry over environment object.
/// </summary>
EnvironmentClass::~EnvironmentClass(void)
{

}


/// <summary>
/// Captures the state that carries over into the next mission.
/// This routine is called as a campaign mission is won, before the next scenario is
/// started. The global flags, spare money, mission timer, difficulty and stage are
/// remembered here. The next scenario assigns house handicaps while reading its houses;
/// Restore hands the remaining campaign state to the new mission afterward.
/// </summary>
void EnvironmentClass::Store(void)
{
	for (int i = 0; i < ARRAY_SIZE(Globals); i++) {
		Globals[i] = Scen->GlobalFlags[i].Number;
	}

	CarryOverMoney = PlayerPtr->Available_Money();
	MissionTimer = Scen->MissionTimer;
	Difficulty = PlayerPtr->Difficulty;
	Stage = Scen->Stage;
}


/// <summary>
/// Applies the remembered carry over state to the new mission.
/// This routine is called once the next scenario in the campaign has been started. It
/// restores the global flags, grants the player whatever share of the previous mission's
/// money the scenario allows and resumes an inherited mission timer.
/// </summary>
void EnvironmentClass::Restore(void)
{
	for (int i = 0; i < ARRAY_SIZE(Globals); i++) {
		Scen->Set_Global_Number(i, Globals[i]);
	}

	int cap = Scen->CarryOverCap;
	double money = (double)CarryOverMoney * Scen->CarryOverPercent;

	if (cap != -1) {
		money = std::min<double>(money, cap);
	}

	PlayerPtr->Refund_Money((int)money);
	PlayerPtr->Control.InitialCredits += (int)money;

	if (Scen->IsInheritTimer) {
		if (MissionTimer > 0) {
			Scen->MissionTimer = MissionTimer;
			Scen->MissionTimer.Start();
		}
	}

	Scen->Stage = Stage;
}


/// <summary>
/// Reads the carry over environment back in from a save game.
/// This routine is the counterpart to Save and is called while the save game is being
/// restored, before the scenario itself is brought back.
/// </summary>
/// <returns>Returns with the result reported by the stream read.</returns>
HRESULT EnvironmentClass::Load(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);
	savestream.Set_Context("EnvironmentClass");
	Serialize(savestream);
	return(savestream.Result());
}


/// <summary>
/// Writes the carry over environment out to a save game.
/// </summary>
/// <returns>Returns with the result reported by the stream write.</returns>
HRESULT EnvironmentClass::Save(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);
	Serialize(savestream);
	return(savestream.Result());
}


/// <summary>
/// Lists the members the carry over environment holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void EnvironmentClass::Serialize(SaveStreamClass & stream)
{
	// The first 50 flags keep their legacy layout; slots 50..499 follow under Extended_Vars_Prereqs_And_Bridges.
	bool flags[ScenVarStore::LEGACY_FLAG_COUNT];
	int legacy_globals[ScenVarStore::LEGACY_FLAG_COUNT];
	for (int i = 0; i < ScenVarStore::LEGACY_FLAG_COUNT; i++) {
		flags[i] = (Globals[i] != 0);
		legacy_globals[i] = Globals[i];
	}
	stream.Serialize(flags);
	stream.Serialize(CarryOverMoney);
	stream.Serialize(MissionTimer);
	stream.Serialize(Difficulty);
	stream.Serialize(Stage);
	if (stream.Version() >= SaveStamps::Parity3_Keys) {
		stream.Serialize(legacy_globals);
		if (stream.Is_Loading()) {
			for (int i = 0; i < ScenVarStore::LEGACY_FLAG_COUNT; i++) {
				Globals[i] = legacy_globals[i];
			}
		}
	} else {
		for (int i = 0; i < ScenVarStore::LEGACY_FLAG_COUNT; i++) {
			Globals[i] = flags[i] ? 1 : 0;
		}
	}
	if (stream.Version() >= SaveStamps::Extended_Vars_Prereqs_And_Bridges) {
		for (int i = ScenVarStore::LEGACY_FLAG_COUNT; i < ARRAY_SIZE(Globals); i++) {
			stream.Serialize(Globals[i]);
		}
	} else if (stream.Is_Loading()) {
		for (int i = ScenVarStore::LEGACY_FLAG_COUNT; i < ARRAY_SIZE(Globals); i++) {
			Globals[i] = 0;
		}
	}
}
