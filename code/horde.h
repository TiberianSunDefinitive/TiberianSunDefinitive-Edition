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
class Cell;
class HouseClass;
class ObjectClass;
class ObjectTypeClass;
class SaveStreamClass;
class Surface;

// Where a Horde Defence match stands.
enum HordePhaseType {
	HORDE_PHASE_NONE,		// No match of the mode, or not started.
	HORDE_PHASE_BUILDUP,	// Before level 1.
	HORDE_PHASE_LEVEL,		// A level is walking in or still alive.
	HORDE_PHASE_REST,		// Between levels.
	HORDE_PHASE_WON,		// The last level is cleared.
	HORDE_PHASE_LOST		// No player holds a Construction Yard.
};

// What a level brings, as the HUD's tag row names it (HordeStatusType::Tags).
enum HordeTagType : unsigned {
	HORDE_TAG_WALL_BREAKERS = 1u << 0,
	HORDE_TAG_FLYERS = 1u << 1,
	HORDE_TAG_VETERANS = 1u << 2,
	HORDE_TAG_ELITES = 1u << 3,
	HORDE_TAG_AIRDROP = 1u << 4,
	HORDE_TAG_VEHICLES = 1u << 5,
	HORDE_TAG_AIR_RAIDS = 1u << 6
};

constexpr int HORDE_STATUS_ENTRIES = 12;
constexpr int HORDE_STATUS_PLAYERS = 8;

// What the HUD shows of a Horde Defence match. Display only.
struct HordeStatusType
{
	int Phase;				// HordePhaseType
	int Level;				// The level walking in or last cleared; 0 before the first.
	int Cap;				// The last level; 0 in Endless.
	int EnemiesLeft;		// Living horde soldiers plus those still to enter.
	int Inbound;			// Of those, still to enter.
	int SecondsToNext;		// Until the next level starts; -1 while a level runs (except in continuous play) or after the end.
	bool Continuous;		// Levels start on a clock and overlap (HORDE.INI Continuous=yes).
	int Ready;				// In a rest: human players who pressed Send Now.
	int ReadyOf;			// In a rest: human players still in.
	bool LocalReady;		// In a rest: the local player pressed Send Now.
	bool CanSend;			// In a rest: the local player may press Send Now.
	int LevelTotal;			// Soldiers the level brings; 0 outside a level.
	int LevelDone;			// Of those, killed or dropped.
	unsigned Tags;			// HordeTagType bits for TagLevel.
	int TagLevel;			// The level the tags describe: the one running, or the one warned; 0 for none.
	int Pay;				// Credits each player holding a yard got for the last level cleared.
	int TechLevel;			// The players' tech level now.
	int LocalKills;			// Horde soldiers the local player killed; -1 for an observer.
	bool ShowEntries;		// The open segments are warned or still letting soldiers in.
	int EntryCount;
	int EntryX[HORDE_STATUS_ENTRIES];
	int EntryY[HORDE_STATUS_ENTRIES];
	int PlayerCount;
	int PlayerHouse[HORDE_STATUS_PLAYERS];	// HeapID of each playing seat, in house order.
	bool PlayerYard[HORDE_STATUS_PLAYERS];	// It holds a Construction Yard or the base unit for one.
	int Difficulty;			// 0 Easy to 3 Brutal.
	bool Versus;			// The lobby's teams fight each other as well.
	int VoteYes;			// In a rest: human players who voted to raise the difficulty.
	int VoteOf;				// In a rest: human players still in.
	bool LocalVoted;		// In a rest: the local player voted.
	bool CanVote;			// In a rest: the local player may vote (below Brutal).
};

/*
 * Horde Defence: one to four players hold their bases against levels of infantry, vehicles and
 * air raids from a house nobody plays, coming in from the map edge. Co-op allies every seat;
 * Versus keeps the lobby's teams. Every function tests the mode, so a match of any other mode,
 * and the campaign, runs as before.
 */
namespace Horde
{
	/// A skirmish or network match of the mode.
	bool Is_Active(void);

	/// Is this the horde's house in a match of the mode?
	bool Is_Horde(HouseClass const * house);

	/// A match of the mode played Versus (the lobby's teams fight each other as well); kept in saves.
	bool Is_Versus(void);

	/// Makes the horde's house and, in co-op, allies every seat with every other seat. Call from
	/// Assign_Houses once the seats' houses exist and before Neutral and Special. Returns true in
	/// a co-op match of the mode, where the lobby's teams are not applied; false in Versus (the
	/// lobby's teams apply) and outside the mode, where it forgets any earlier horde house.
	bool Setup_Houses(void);

	/// Starts the build-up clock. Call once a match's houses are placed, after GameModes::Reset.
	void Start_Match(void);

	/// Clears the match state, keeping the horde's house. GameModes::Reset calls it.
	void Reset(void);

	/// Runs the mode for one game frame. GameModes::AI calls it, after the modes' clock moved.
	void AI(void);

	/// The horde's house is kept in the match with nothing left until the last level is cleared.
	bool Keeps_Alive(HouseClass const * house);

	/// A value of the match state for the game's sync check.
	unsigned CRC(void);

	/// Saves and loads the match state (save format 0x000221, players' levels out from 0x000222,
	/// the lobby's setup, vehicles and air raids from 0x000227, the 512-entry soldier table and the
	/// stuck counts from 0x00023E, the tables saved by use (2048 soldiers, 256 vehicles) from
	/// 0x000240; an older save loads without them).
	void Serialize(SaveStreamClass & stream);

	/// What the tracker shows; false outside a started match of the mode.
	bool Status(HordeStatusType & status);

	/// A player's level reached (the level running or last cleared when it went out) and horde
	/// soldiers killed, for the score card and score screen. False outside a match of the mode.
	bool Player_Record(HouseClass const * house, int & level, int & kills);

	/// A type no house may build in a match of the mode: the Barred= list, and vehicles,
	/// aircraft or super weapon buildings when their keys bar them. False outside it.
	bool Is_Barred(ObjectTypeClass const * type);

	/// A player of the mode without a Construction Yard in service builds nothing.
	bool Blocks_Building(HouseClass const * house);

	/// A player's Construction Yard cannot be sold in a match of the mode.
	bool Keeps_Yard(BuildingClass const * building);

	/// Pays the kill bounty (KillBountyPercent of cost) when a player's object kills a horde soldier.
	void Note_Kill(HouseClass const * victim, HouseClass * killer, int cost);

	/// The HORDE_SEND_NOW event: a human player still in is ready for the next level. Ignored
	/// outside a rest.
	void Send_Now(HouseClass const * house);

	/// A horde soldier takes no damage until it is ShieldCells inside the visible rectangle or
	/// ShieldSeconds after it entered.
	bool Shields(ObjectClass const * object);

	/// Nothing may be built within NoBuildCells of a kept spawn segment.
	bool Blocks_Build(Cell const & cell);

	/// Draws the arrows on the spawn segments of the coming or entering level. Render only.
	void Draw_Warnings(Surface & composite);

	/// The contaminated look's strengths, 0 to 1 (LookTintPercent, LookGlowPercent); false outside the mode. Render only.
	bool Look(float & tint, float & glow);

	/// A horde unit no vehicle may crush (Crushable=no). False outside the mode.
	bool Is_Uncrushable(ObjectClass const * object);

	/// The HORDE_VOTE_HARDER event: a human player still in votes, during a rest, to raise the
	/// difficulty one step. Once every human player still in has voted it goes up.
	void Vote_Harder(HouseClass const * house);

	/// Sends HORDE_VOTE_HARDER for the local player when it may vote; false otherwise. Input only.
	bool Request_Vote(void);

	// The lobbies' Horde rows, for the mode at a MODES.INI index and a GameOptionsType::HordeSetup
	// value (below 0 for the mode's own). None of them changes a match.
	enum SetupFieldType {
		SETUP_DIFFICULTY,
		SETUP_LEVELS,
		SETUP_TEAMS
	};
	int Next_Setup(int mode, int setup, int field, int step);		// The setup with the field moved one step.
	char const * Setup_Text(int mode, int setup, int field);		// "Normal", "100", "Endless", "Co-op", "Versus".
	bool Setup_Versus(int mode, int setup);						// The mode is Horde Defence and plays Versus.
	char const * Difficulty_Name(int difficulty);

	/// The players' tech level at the start of a match of the mode at a MODES.INI index when the lobby
	/// asks for lobby_tech: Horde Defence starts at TechStart= and climbs to the lobby's level. Any
	/// other mode returns lobby_tech.
	int Start_Tech(int mode, int lobby_tech);

	/// Is the map (file name, with or without a folder) offered for the mode at a MODES.INI index?
	/// Always outside Horde Defence and when its Maps= list is empty.
	bool Offers_Map(int mode, char const * filename);
}

class CommandClass;

/// The "HordeSendNow" key command: sends HORDE_SEND_NOW for the local player during a rest.
CommandClass const * Horde_Create_Send_Now_Command(void);

/// The "HordeVoteHarder" key command: sends HORDE_VOTE_HARDER for the local player during a rest.
CommandClass const * Horde_Create_Vote_Command(void);
