/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 8 (profile-2440): COMMANDERS.INI storage, skirmish-only read/write guards,
// AIMemory PROF handover, seen-only in-match habit observation, and gentle early use.

#pragma once

#include "aiprofile.h"
#include "replaymeta.h"

#include <string>
#include <vector>

class AITriggerTypeClass;
class HouseClass;
class TechnoClass;


namespace AIProfileControl
{
	// Profile storage (never called during simulation).
	void Init_Roster_Only(AIProfile::Dossier & out);
	void Load_Dossier(AIProfile::Dossier & out);
	bool Save_Dossier(AIProfile::Dossier const & dossier);
	bool Reset_Dossier(void);

	// Maps a HouseTypes index (or -1 for Random) to AIProfile::SIDE_GDI_IDX / SIDE_NOD_IDX / SIDE_UNKNOWN_IDX.
	int Side_Index_From_House_Type(int house_type_index);

	// Armed when a real skirmish is seated from setup (SkirmishScreenClass) or a tour battle (WDT_Seat_Bots); a choice
	// per Session.Computers seat: a roster index, CMD_CHOICE_AUTO or CMD_CHOICE_GENERIC.
	void Arm_Skirmish_Setup(int player_side_choice, std::vector<int> const & computer_choices);
	void Disarm_Skirmish_Setup(void);

	// Skirmish replay (Decision 14b): export pre-match expectations into a recording, or arm them for playback
	// without ever reading or writing COMMANDERS.INI.
	void Export_Recording_Expectations(std::vector<ReplayMeta::ProfileSeatData> & out);
	void Arm_Playback_Expectations(std::vector<ReplayMeta::ProfileSeatData> const & seats);
	void Disarm_Playback_Expectations(void);

	// True when the active session satisfies all single-player standard skirmish guards (pre/post match only).
	bool Session_Allows_Memory(void);

	// Simulation lifecycle & hooks (simulation reads PROF only; never disk, wall clock, or Options).
	bool Runs(HouseClass const * house);
	bool Has_Active_Memory(void);
	bool Peek_Expectations(HouseClass const * house, AIProfile::Expectations & out);
	void Match_Start(char const * scenario_name);
	void House_AI(HouseClass * house);
	void Note_Kill(TechnoClass const * victim, TechnoClass const * source);
	int Pick_Weight(HouseClass const * house, AITriggerTypeClass const * trigger, int weight);
	void Log_Match_End(HouseClass const * house);

	// Post-match recording hook (called from Play_Stats_Record on skirmish win/loss).
	void Match_End(bool player_won, char const * when_text);
	std::string const & Last_Score_Note(void);
}
