/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The player's service record: what every finished game added up to, kept per profile in
// RECORD.INI in the profile's folder. A game is written once, as it ends, and never while it
// is played; nothing here is read by the simulation, so it cannot touch network sync.

#pragma once

#include <string>
#include <vector>


enum PlayStatsCategoryType {
	STATS_ALL,
	STATS_CAMPAIGN,
	STATS_SKIRMISH,
	STATS_LAN,
	STATS_ONLINE,

	STATS_CATEGORY_COUNT
};

enum PlayStatsResultType {
	STATS_WIN,
	STATS_LOSS,
	STATS_ABORT,			// The player left the game.
	STATS_DISCONNECT,		// The connection to the other machines was lost.

	STATS_RESULT_COUNT
};

// The campaigns kept apart in the record: each side of Tiberian Sun and of Firestorm.
enum PlayStatsCampaignType {
	STATS_CAMPAIGN_GDI,
	STATS_CAMPAIGN_NOD,
	STATS_CAMPAIGN_FS_GDI,
	STATS_CAMPAIGN_FS_NOD,

	STATS_CAMPAIGN_COUNT
};

struct PlayStatsTotalsType
{
	int Played = 0;
	int Wins = 0;
	int Losses = 0;
	int Aborts = 0;
	int Disconnects = 0;
	int Seconds = 0;
	int Longest = 0;

	// Games whose units and structures built were counted; the first games of a profile, and
	// campaign missions, may not have been.
	int Tracked = 0;
	int UnitsBuilt = 0;
	int UnitsKilled = 0;
	int UnitsLost = 0;
	int StructuresBuilt = 0;
	int StructuresDestroyed = 0;
	int StructuresLost = 0;
	int Harvested = 0;
	int Spent = 0;

	int AsGDI = 0;
	int AsNod = 0;
	int WinsGDI = 0;
	int WinsNod = 0;
	int HumanWins = 0;
	int HumanDecided = 0;

	// Positive for a run of wins, negative for a run of losses.
	int Streak = 0;
	int BestStreak = 0;
	int WorstStreak = 0;

	std::string LastPlayed;

	// Wins against the games that were decided, 0 to 100, or -1 when none were.
	int Win_Rate(void) const {return(Wins + Losses > 0 ? (Wins * 100 + (Wins + Losses) / 2) / (Wins + Losses) : -1);}
};

struct PlayStatsMapType
{
	std::string Name;
	int Played = 0;
	int Wins = 0;
	int Losses = 0;
	int Seconds = 0;
};

struct PlayStatsMatchType
{
	std::string When;			// Local time, YYYY-MM-DD HH:MM.
	int Category = STATS_SKIRMISH;
	std::string Map;
	bool Nod = false;
	int Result = STATS_LOSS;
	int Seconds = 0;
	int Opponents = 0;
	int Difficulty = -1;		// DiffType of the computer players or the mission, or -1.

	// Match statistics; -1 (and no curve) for games recorded before they were kept.
	int Apm = -1;				// Commands per game minute over the match.
	std::vector<int> ApmCurve;	// Commands per minute through the match, at most PLAY_STATS_CURVE_MAX points.
	int UnitsBuilt = -1;
	int UnitsLost = -1;
	int UnitsKilled = -1;
	int StructuresBuilt = -1;
	int StructuresLost = -1;
	int StructuresKilled = -1;
	int Earned = -1;			// Credits harvested.
	int Spent = -1;
	int PeakArmy = -1;			// Highest army value the score screen's watcher saw.
};

struct PlayStatsCampaignRecordType
{
	int Won = 0;
	int Lost = 0;
	int Seconds = 0;
	int BestSeconds = 0;		// The quickest mission won, or 0.
	std::string BestMission;
	int LastDifficulty = -1;
};

struct PlayStatsType
{
	PlayStatsTotalsType Totals[STATS_CATEGORY_COUNT];
	std::vector<PlayStatsMapType> Maps[STATS_CATEGORY_COUNT];	// Most played first.
	std::vector<PlayStatsMatchType> History;						// Newest first.
	PlayStatsCampaignRecordType Campaigns[STATS_CAMPAIGN_COUNT];
	int CampaignWinsByDifficulty[3] = {0, 0, 0};					// Easy, normal, hard.
};

int const PLAY_STATS_HISTORY_MAX = 60;
int const PLAY_STATS_CURVE_MAX = 40;

char const * Play_Stats_Category_Name(int category);
char const * Play_Stats_Campaign_Name(int campaign);
char const * Play_Stats_Difficulty_Name(int difficulty);

/*
 * Reads the active profile's record. A missing or damaged file reads as an empty record;
 * returns false when no game has been recorded yet.
 */
bool Play_Stats_Load(PlayStatsType & stats);

/*
 * Called once a game frame while a game runs: marks that a game is under way, so the one
 * that ends next is recorded once and only once.
 */
void Play_Stats_Arm(void);

/*
 * Records the game that is ending, from wherever its outcome is decided. Only the first call
 * after a game starts is kept; recorded playbacks and observers are left out.
 */
void Play_Stats_Record(PlayStatsResultType result);

class HouseClass;

/*
 * A house's commands per minute through the game so far (CommandStats), one value a game minute,
 * averaged down to at most `points` values. The minute still running is scaled up to a full
 * minute once it is a quarter gone, and left out before. Reads only.
 */
std::vector<int> Play_Stats_Apm_Curve(HouseClass const * house, int points);
