/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "always.h"

class HouseClass;
class AITriggerTypeClass;

/// <summary>
/// Playing styles for computer controlled houses in skirmish and multiplayer, after the
/// opponent personalities of the later Command & Conquer games. A style does not change how
/// strong the computer is (that stays with the difficulty level); it changes what the
/// computer spends its effort on: how soon and how often it attacks, how large its forces
/// get, how heavily it fortifies, how much it invests in income and what it goes after.
/// </summary>
enum AIPersonalityIndex {
	AIP_BALANCED,		// The game's own behaviour, unchanged.
	AIP_RUSHER,			// Early, frequent, cheap attacks; thin defenses and economy.
	AIP_TURTLE,			// Heavy base defense and defensive teams; attacks late.
	AIP_GUERRILLA,		// Many small raiding teams that go for harvesters and power.
	AIP_STEAMROLLER,	// Builds income and masses large, expensive forces before attacking.
	AIP_URBANIST,		// Lays out a tidy, paved, well kept base; rarely goes on the offensive.
	AIP_COUNT,

	AIP_RANDOM = AIP_COUNT,	// Picked per house when the match starts.
	AIP_DEFAULT = -1		// A seat that leaves the choice to the session setting.
};

struct AIPersonalityType
{
	char const * Name;
	char const * Summary;
	int TeamDelayPercent;	// Time between new teams, as a share of the difficulty's delay.
	int TeamCapPercent;		// Teams kept at once, as a share of the difficulty's cap.
	int DefenseTeamBonus;	// Added to the number of defensive teams allowed.
	double DefenseScale;	// Scales the base defenses the construction plan asks for.
	int ExtraRefineries;	// Added to the extra refineries the construction plan asks for.
	int HateDelayPercent;	// Time before the first enemy is picked, as a share of normal.
	int CostBias;			// -1 favours cheap teams, +1 expensive ones, 0 neither.
	bool RaidsEconomy;		// Attack teams go for harvesters and power before anything else.
	bool GridBase;			// Structures are placed on a street grid measured from the base center.
	bool PavesBase;			// Open ground bordering each structure is paved as it goes up.
	bool WallsPerimeter;	// Always rings the finished base, with Firestorm wall or laser fence once it can.
};

namespace AIPersonality
{
	/// The style a house plays. Human houses and campaign houses play Balanced.
	AIPersonalityType const & Of(HouseClass const * house);

	/// The style at an index, Balanced for anything out of range.
	AIPersonalityType const & At(int index);

	/// Display name for a choice, including Random.
	char const * Name(int choice);

	/// One line saying what a choice does, for the setup screens.
	char const * Summary(int choice);

	/// Turns a seat's choice and the session setting into the style a new house plays.
	/// Uses the game's synchronised random numbers, so call it only while houses are created.
	int Resolve(int seat_choice, int session_choice);

	int Team_Delay(HouseClass const * house, int delay);
	int Team_Cap(HouseClass const * house, int cap);
	int Max_Defense_Teams(HouseClass const * house, int teams);
	int Hate_Delay(HouseClass const * house, int delay);
	double Trigger_Weight(HouseClass const * house, AITriggerTypeClass * trigger, double weight);

	// Stage 7 (aistyles.h): a new computer plays the style and level tables of the rules; a classic one, or any house
	// with AINewStyles=no, plays the compiled table and none of the level values below (each returns what it was given).
	bool From_Rules(HouseClass const * house);
	int Level_Of(HouseClass const * house);					// 0 Easy, 1 Medium, 2 Hard
	int Wave_Wait(HouseClass const * house, int frames);	// the army's home waits
	int Wave_Cap(HouseClass const * house);					// ground units at most in one wave, 0 none
	int Raid_Share(HouseClass const * house);				// armies whose raid goes, percent
	bool Raid_Turn(HouseClass const * house, int army);		// does army number army get its raid?
	bool Raid_With_Wave(HouseClass const * house);			// a raid leaves with the wave (Hard)
	int Defence_Cap(HouseClass const * house, int cap);		// percent of the free army one base incident may commit
	int First_Call(HouseClass const * house);				// frames a base incident waits before its first answer
	int Call_Delay(HouseClass const * house, int delay);	// frames between two answers of one incident
	int Recheck(HouseClass const * house, int frames);		// a wait between looks at a found base
	int Home_Sensor(HouseClass const * house);				// AIStyles::SENSOR_ value; SENSOR_NEVER for a classic house
	bool Enemy_May_Be_Nod(HouseClass const * house);		// tactics-2441: any live enemy seen as Nod, fixed Nod, or Random in setup

	/// The setup's hover text for a computer level (0 Easy .. 2 Hard): its starting gift and lasting edges, from the rules.
	char const * Level_Tip(int level);

	// The decision log of stage 7: counts for the match-end line (log output only, never read by the simulation).
	enum { NOTE_RAID_SKIP, NOTE_WAVE_FULL, NOTE_FIRST_CALL_WAIT, NOTE_RAID_WITH_WAVE, NOTE_COUNT };
	void Note(HouseClass const * house, int what);
	void Log_Match_Start(void);
	void Log_Table(HouseClass const * house);	// the values a new computer plays, once at the match start
	void Log_Summary(HouseClass const * house);
}
