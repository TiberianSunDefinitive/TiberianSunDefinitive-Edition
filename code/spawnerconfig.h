/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once

#include "house.hh"
#include "scenvarstore.h"

#include <array>
#include <string>

class INIClass;


/*
 * What a client asked the game to launch. The file's spelling, defaults and shape belong to
 * the CnCNet client; reading cannot fail, and the result is judged at the launch.
 */
class SpawnerConfigClass
{
	public:

		// Counts changes to what the game makes of a launch file, never the file's own vocabulary.
		static constexpr int SCHEMA_VERSION = 3;

		// One seat per house a match may hold (Sole Survivor seats sixteen), the numbered start
		// positions a seat may name, and the fifty scenario flags the engine keeps.
		static constexpr int SLOT_COUNT = 16;
		static constexpr int START_POSITIONS = 8;
		static constexpr int GLOBAL_FLAG_COUNT = ScenVarStore::LEGACY_FLAG_COUNT;
		static constexpr int GLOBAL_VALUE_COUNT = ScenVarStore::EXTENDED_FLAG_COUNT;

		// Resume overrides the rest: a saved game carries its own type, options and houses.
		enum class LaunchType {
			Skirmish,
			Campaign,
			Multiplayer,
			Resume,
		};

		// A file marks a seat human by writing a section for it; an unwritten one is a computer.
		enum class OccupancyType {
			Empty,
			Human,
			Computer,
		};

		/*
		 * A seat is held in the order the houses are created in, so its index is the house it
		 * becomes, which is what alliances and start positions name.
		 */
		struct SlotType {
			OccupancyType Occupancy = OccupancyType::Empty;
			std::string Name;
			int Color = -1;
			int Country = -1;
			int Handicap = -1;
			int Personality = -1;		// AIPersonalityIndex, or -1 for the session setting.
			bool IsSpectator = false;
			int StartingPosition = -1;
			std::array<int, SLOT_COUNT> Alliances = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
			std::string Address = "0.0.0.0";
			int Port = 0;
			unsigned TunnelId3 = 0;		// The seat's ID through a version 3 tunnel.
		};

		void Read_INI(INIClass const & ini);
		LaunchType Launch_Type(void) const;
		int Seed_Or(int fallback) const;
		int Session_Identity_CRC(void) const;

		// The rules' tables are handed in, so a reading can be judged without the game running.
		bool Is_Playable(int countries, int colors, std::string & fault) const;

		static int Playable_Handicap(int asked);

		// What kind of game to start.
		bool IsCampaign = false;
		bool IsHost = false;
		int CampaignID = -1;
		int Tournament = 0;
		int GameID = 0;

		// The scenario and the saved game.
		std::string ScenarioName = "spawnmap.ini";
		std::string MapName;
		bool LoadSaveGame = false;
		std::string SaveGameName;
		int AutoSaveInterval = 0;
		int NextCampaignAutoSave = 0;
		int NextSkirmishAutoSave = 0;

		// The options every house plays under.
		bool Bases = true;
		int Credits = 10000;
		bool BridgeDestroy = true;
		bool Crates = false;
		bool ShortGame = false;
		bool BuildOffAlly = false;
		int GameSpeed = 0;
		bool MultiEngineer = false;
		int UnitCount = 0;
		int AIPlayers = 0;
		int AIDifficulty = 1;
		int AIStyle = 0;			// AIPersonalityIndex for computers that name none of their own.
		std::string Ruleset = "Definitive";		// Rulesets::ID of the balance to play on.
		std::string GameMode = "Battle";	// MODES.INI section or display name of the mode.
		int TimeLimit = -1;			// Match time limit in minutes, 0 for none, -1 for the mode's own.
		int HordeSetup = -1;		// Horde Defence: difficulty, levels and co-op or Versus (HordeWave::Setup_Pack), -1 for the mode's own.
		bool AlliesAllowed = false;
		bool HarvesterTruce = false;
		bool FogOfWar = false;
		bool Shroud = true;
		bool Weather = true;
		int IonStorms = -1;			// IonStorms= Yes or No; without the key the map's [SpecialFlags] IonStorms.
		bool SupportPowers = true;
		bool MultipleQueues = true;
		bool FriendlyFire = true;	// FriendlyFire=no turns away damage between a house and its allies and itself.
		bool SharedCredits = false;	// SharedCredits=yes lets allies spend from one pool of credits.
		bool MCVRedeploy = true;
		int Seed = 0;
		int TechLevel = 10;
		bool Firestorm = true;
		int CampaignDifficulty = 1;
		int CampaignCDifficulty = 1;
		std::array<bool, GLOBAL_FLAG_COUNT> GlobalFlags = {};
		std::array<int, GLOBAL_VALUE_COUNT> GlobalFlagValues = {};

		// Where the machines reach one another, settled by whatever service arranged the match.
		int TunnelId = 0;
		int ListenPort = 1234;
		std::string TunnelAddress = "0.0.0.0";
		int TunnelPort = 0;
		int TunnelVersion = 2;		// 2 or 3: which CnCNet tunnel protocol carries the match.
		unsigned TunnelId3 = 0;		// This machine's ID through a version 3 tunnel.

		// How long this machine waits on another, in game ticks. A value outside the bounds is
		// brought within them.
		static constexpr int TIMEOUT_MIN = 60;
		static constexpr int TIMEOUT_MAX = 36000;
		int ConnTimeout = 3600;
		int ReconnectTimeout = 2400;

		// What a player is shown.
		bool QuickMatch = false;
		bool SkipScoreScreen = false;
		bool WriteStatistics = false;
		bool AINamesByDifficulty = false;
		bool CoachMode = false;
		bool AutoSurrender = true;
		bool AttackNeutralUnits = false;
		bool ScrapMetal = false;
		bool PlayMoviesInMultiplayer = false;
		std::string CustomLoadScreen;
		int CustomLoadScreenX = 0;
		int CustomLoadScreenY = 0;
		std::string DifficultyName;

		// The match's seats, and where in them the machine reading the file sits.
		std::array<SlotType, SLOT_COUNT> Slots;
		std::array<int, SLOT_COUNT> SeatAIForce = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
		int HumanCount = 0;
		int LocalSlot = 0;

	private:

		void Read_Slots(INIClass const & ini);
};
