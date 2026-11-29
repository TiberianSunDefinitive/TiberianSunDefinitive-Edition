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
}
