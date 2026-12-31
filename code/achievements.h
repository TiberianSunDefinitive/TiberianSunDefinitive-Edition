/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Achievements: the catalog in ACHIEVEMENTS.INI, and what the active profile has earned, kept
// in Profiles\<name>\ACHIEVE.INI. Nothing here touches the simulation: it only reads files and
// is called from the shell and, later, from hooks that observe a match without changing it.
// docs/achievements.md owns the file formats.

#pragma once

#include <string>
#include <utility>
#include <vector>


enum AchievementTierType {
	ACH_TIER_BRONZE,
	ACH_TIER_SILVER,
	ACH_TIER_GOLD,
	ACH_TIER_SINGLE,

	ACH_TIER_COUNT
};

enum AchievementCategoryType {
	ACH_CAT_GDI,
	ACH_CAT_NOD,
	ACH_CAT_FIRESTORM,
	ACH_CAT_SKIRMISH,
	ACH_CAT_MODES,
	ACH_CAT_WDT,
	ACH_CAT_MULTIPLAYER,
	ACH_CAT_COMBAT,
	ACH_CAT_EXPLORATION,
	ACH_CAT_MASTERY,

	ACH_CAT_COUNT
};

struct AchievementDefType
{
	std::string Id;
	std::string Name;
	std::string Description;
	std::string Group;
	std::string Event;
	std::string Glyph;
	int Category = ACH_CAT_MASTERY;
	int Tier = ACH_TIER_BRONZE;
	int Order = 0;
	int Goal = 1;
	bool Hidden = false;
	bool Counter = false;
	bool Retroactive = false;

	// Every Condition.<Key>=<Value> of the entry, with the Condition. prefix removed.
	std::vector<std::pair<std::string, std::string>> Conditions;

	std::string Condition(char const * key) const;
};

struct AchievementProgressType
{
	bool Unlocked = false;
	int Progress = 0;
	std::string Date;				// YYYY-MM-DDTHH:MM:SS, or empty.
	bool Retroactive = false;		// Unlocked from existing profile data, not earned live.
};


// Loads the catalog once, and the active profile's progress whenever the profile changes or the
// files the retroactive scan reads have changed. Safe to call every frame. force reloads a
// catalog that failed to load.
void Achievements_Refresh(bool force = false);

// Imported unlocks never enter a live match or its toast queue.
bool Achievements_Can_Sync(void);
bool Achievements_Restore(std::vector<std::string> const & ids);

// The catalog in display order: category, then each entry's Order. Empty when ACHIEVEMENTS.INI
// is missing or unusable.
int Achievements_Count(void);
AchievementDefType const * Achievements_Def(int index);
AchievementProgressType Achievements_Progress(int index);

int Achievements_Unlocked_Count(void);
int Achievements_Category_Count(int category, int * unlocked);
int Achievements_Tier_Count(int tier, int * unlocked);

char const * Achievements_Category_Name(int category);
char const * Achievements_Category_Short(int category);
char const * Achievements_Tier_Name(int tier);

// The one entry point for later hooks: something the local player did, named by the Event key of
// the catalog. amount is how many times. Entries whose catalog conditions the engine cannot yet
// check are left alone, so an event with conditions has no effect until its milestone lands.
void Achievements_Report(char const * event, int amount = 1);

// Ids unlocked live since the last call, for toasts and the post-match strip.
std::vector<std::string> Achievements_Take_Unlocked(void);

// The summary line for unlocks the retroactive scan recorded, once; false when there is none.
bool Achievements_Take_Notice(std::string & text);


// Match tracking. The local player's achievements are judged from what this machine sees of the
// synchronised game; nothing here writes game state, draws random numbers or sends anything. A
// replay, an observer, a benchmark, the map editor and a match that used cheats at any time earn
// nothing: cheats switched on part way through take back what the match had already awarded.
class AircraftClass;
class BuildingClass;
class Cell;
class Coord;
class HouseClass;
class InfantryClass;
class ObjectClass;
class TechnoClass;
class UnitClass;

// Once per game frame, after the frame's logic. Starts the record of a new match by itself.
void Achievements_Match_Sample(void);

// The match is over for the local player; result is a PlayStatsResultType. Call after the
// profile's campaign record and service record have been written and before the score or
// debrief screen. Only the first call of a match counts.
void Achievements_Match_End(int result);

// The World Domination Tour has recorded a battle's outcome on its board.
void Achievements_Tour_Recorded(void);

// What the local player earned in the match that ended last, in the order earned.
std::vector<std::string> Achievements_Match_Earned(void);

// A saved game has replaced the match: the next sample starts a new record, so cheats the save
// carries roll back only to what the profile held when it was loaded.
void Achievements_Match_Loaded(void);

// Observation points in the game's own code. Each only looks.
void Achievements_Note_Kill(TechnoClass const * victim, TechnoClass const * source);
void Achievements_Note_Veinhole(TechnoClass const * source);
void Achievements_Note_Capture(TechnoClass const * target, HouseClass const * from, HouseClass const * to, TechnoClass const * by);
void Achievements_Note_Emp(Cell const & center, int spread, TechnoClass const * source);
void Achievements_Note_Limpet(HouseClass const * owner, TechnoClass const * victim);
void Achievements_Note_Crate(HouseClass const * house, bool new_unit);
void Achievements_Note_Super(HouseClass const * house, int super, Cell const & cell);
void Achievements_Note_Visceroid(Coord const & where);
void Achievements_Note_Firestorm(HouseClass const * wall_owner, ObjectClass const * object);
void Achievements_Note_Garrison_Breach(TechnoClass const * by, HouseClass const * victim_house);
void Achievements_Note_Spy(BuildingClass const * target, HouseClass const * spy_owner, bool ion_hijacked);
void Achievements_Note_Carryall(AircraftClass const * carrier, UnitClass const * cargo);
void Achievements_Note_Commandeer(UnitClass const * vehicle, InfantryClass const * driver);

// Ground a weapon has just broken: what dies of it soon after, nearby, is put down to the firer.
enum AchievementHazardType {
	ACH_HAZARD_ICE,				// Ice cracked.
	ACH_HAZARD_BRIDGE,			// A bridge section damaged.
	ACH_HAZARD_CHAIN			// A Tiberium chain reaction set off.
};
void Achievements_Note_Hazard(Coord const & where, TechnoClass const * source, AchievementHazardType kind);
