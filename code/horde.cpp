/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "horde.h"

#include "_map.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "buildgrid.h"
#include "builtype.h"
#include "bullettype.h"
#include "ccini.h"
#include "ccrand.h"
#include "cell.h"
#include "cheats.h"
#include "command.h"
#include "conquer.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "dropspikes.h"
#include "event.h"
#include "explored.h"
#include "gamemode.h"
#include "globals.h"
#include "hordewave.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "language/language.h"
#include "overtype.h"
#include "queue.h"
#include "revent.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "stimer.h"
#include "suprtype.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"
#include "vox.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
	/*
	 * Configuration: [HordeDefence] and [HordeBands] in the mode's rule overlay (HORDE.INI). The
	 * code defaults are the same values, so a missing file plays the same match. Read again for
	 * each match and after a load; the times and the cap are in the sync check, so machines whose
	 * files differ fail it instead of playing on apart.
	 */
	char const * const SECTION = "HordeDefence";
	char const * const BANDS_SECTION = "HordeBands";
	constexpr int MAX_BANDS = 12;
	constexpr int MAX_KINDS = 16;
	constexpr int MAX_ENTRIES = 12;		// Four players with three open segments each.
	constexpr int MAX_SEGMENTS = 64;	// Bits of HordeStateType::ActiveMask.
	constexpr int MAX_TRACKED = 2048;	// Above the largest scaled living cap the code defaults give (Brutal 1980).
	constexpr int ROUTES_TRACKED = 512;	// The soldier table of SaveStamps::Horde_Routes saves.
	constexpr int OLD_TRACKED = 256;	// The soldier table of saves before SaveStamps::Horde_Routes.
	constexpr int MAX_REROUTES = 4;		// Path searches for stuck units in one once-a-second pass.
	constexpr int MARCH_STOP_MIN = 4;	// Leashed engineers and medics halt this many cells from the structure they march on,
	constexpr int MARCH_STOP_MAX = 12;	// or at the first clear cell further out, and count as there within the larger one.
	constexpr int DESIGN_CAP = 30;		// The band table is written for this many levels.
	constexpr int SAVE_FORMAT = 0x000221;
	constexpr int SAVE_FORMAT_RECORD = 0x000222;	// Adds HordeStateType::OutLevel.
	constexpr int MAX_HOUSES = 32;		// Bits of HordeStateType::SendNow.
	constexpr int SAVE_FORMAT_DIRECTOR = 0x000223;	// Adds the access classes and the air shares.
	constexpr int SAVE_FORMAT_SETUP = 0x000227;		// Adds the lobby's setup, the vote, vehicles and air raids.
	constexpr int MAX_VKINDS = 8;		// Vehicle or aircraft types in one band.
	constexpr int MAX_VTRACKED = 256;	// Horde vehicles watched for being stuck.
	constexpr int OLD_VTRACKED = 64;	// The vehicle table of saves before SaveStamps::Horde_Scale.
	constexpr int MAX_LEVEL_CHOICES = 8;
	constexpr int MAX_MAPS = 24;

	// How the horde reaches a player's base (HordeStateType::Access), worked out at every warning.
	enum HordeAccessType {
		ACCESS_UNKNOWN,		// Not worked out yet: attacked on foot.
		ACCESS_LAND,		// On foot from a map edge without a bridge.
		ACCESS_BRIDGE,		// On foot only over a bridge that stands.
		ACCESS_AIR,			// No foot route: by dropship, part as flyers once the band has them.
		ACCESS_AIR_FLYERS,	// No foot route and no landing cell or no dropship type: flyers only.
		ACCESS_ALONE		// No foot route, nowhere to land and no flying type: not attacked.
	};

	struct HordeBandType
	{
		int Start;
		int Kinds;
		char Name[MAX_KINDS][24];
		int Share[MAX_KINDS];
	};

	struct HordeConfigType
	{
		bool Loaded;
		int Mode;
		long long BuildupMs;
		long long RestMs;
		bool Continuous;		// Levels start on a clock and overlap: no rests, no last level.
		long long LevelMs;		// Continuous: from one level's start to the next.
		long long ClearedMs;	// Continuous: the next level comes at most this long after the field is clear.
		long long GroupMs;
		int GroupMin;
		int GroupMax;
		int SegmentCells;
		int SegmentMinPath;
		int SegmentsLevel2;
		int SegmentsLevel3;
		long long WarningMs;
		int RevealCells;
		long long ShieldMs;
		int ShieldCells;
		int NoBuildCells;
		int LivingCap;
		int LivingCapPerPlayer;
		int LivingCapMax;
		int TargetSwitchCells;
		int LeashCells;			// Two or more defending houses: a horde unit leaves its march only for a target this close.
		long long NoTargetMs;
		long long StuckMs;
		int StuckCells;
		int HuntSeconds;
		int DestroyerStartLevel;
		int DestroyerPct;
		char Destroyer[32];		// Added to a level from DestroyerStartLevel whose band has no wall breaker.
		int Cap;
		HordeWave::CountRulesType Count;
		int DifficultyPct[HordeWave::DIFFICULTY_COUNT];
		HordeWave::DifficultyRulesType Difficulty;
		int LevelChoices[MAX_LEVEL_CHOICES];	// The lobby's Levels row; 0 is Endless.
		int LevelChoiceCount;
		bool Crushable;			// Vehicles may crush horde soldiers.
		int ComputerSharePct;
		HordeWave::VeterancyRulesType Veterancy;
		int WavePay;
		int WavePayPerLevel;
		int KillBountyPct;
		int StartCreditsCap;
		int SkipPay;			// Credits per second of a rest cut short by Send Now.
		int TechStart;
		int TechEvery;
		bool Vehicles;
		bool Aircraft;
		bool SuperWeapons;
		char VehiclesAllowed[MAX_KINDS][24];	// Vehicle types allowed when Vehicles is off.
		int VehiclesAllowedCount;
		char Barred[MAX_KINDS][24];
		int BarredCount;
		char HouseType[32];
		char Color[32];
		char Filler[32];		// The type that stands in for one the ruleset lacks.
		int DropMinCells;		// A dropship lands this many cells or more from the base...
		int DropMaxCells;		// ...and no more than this many.
		long long DropMs;		// Between a base's dropships or flyer groups.
		int DropGroup;			// Soldiers per dropship.
		char DropShip[32];		// The dropship's aircraft type.
		int AirFlyerPct;		// Of an air-only base's share, flyers once the band has a flying type.
		int BandCount;
		HordeBandType Bands[MAX_BANDS];
		// Horde vehicles: [HordeVehicleBands] of vehicle types, counted by HordeWave::Compound_Count
		// (HordeWave::Band_Count when VehicleGrowthPerMille is 0).
		int VehicleBase;
		int VehicleGrowthPerMille;
		int VehiclePerMille;
		int VehiclePlayerScalePct;
		long long VehicleMs;	// Between vehicles at each open segment.
		int VehicleLivingCap;
		int VehicleLivingCapPerPlayer;
		int VehicleLivingCapMax;
		int VBandCount;
		HordeBandType VBands[MAX_BANDS];
		// Air raids: [HordeAirBands] of aircraft types, each raid AirRaidGroup craft at one player structure.
		int AirBase;
		int AirPerMille;
		int AirPlayerScalePct;
		int AirGroup;
		long long AirMs;		// Between raids.
		long long AirDelayMs;	// From the level's start to its first raid.
		int AirLeaveTicks;		// A raider still on the map this long after it came is sent off.
		int LookTintPct;		// GPU world view: share of a horde unit's colour taken by Tiberium green.
		int LookGlowPct;		// GPU world view: brightness its pulse adds at the peak.
		int ABandCount;
		HordeBandType ABands[MAX_BANDS];
	};
	HordeConfigType Config{};

	// The default band table: shares within a band are relative weights.
	char const * const DefaultBands[][2] = {
		{"1", "E1:70,MUTANT:10,MWMN:10,MUTANT3:10"},
		{"5", "E1:45,MUTANT:7,MWMN:7,MUTANT3:6,E2:15,E3:15,MEDIC:5"},
		{"10", "E1:30,E3:20,E2:15,WEEDGUY:10,CYBORG:10,MEDIC:5,UMAGON:5,JUMPJET:5"},
		{"15", "E3:20,E1:20,CYBORG:20,E2:10,JUMPJET:10,DOGGIE:10,WEEDGUY:5,MEDIC:5"},
		{"20", "CYBORG:25,E3:20,JUMPJET:15,E1:15,DOGGIE:10,UMAGON:5,GHOST:5,MEDIC:5"},
		{"25", "CYBORG:300,E3:200,JUMPJET:150,GHOST:100,DOGGIE:100,UMAGON:50,MEDIC:50,E1:50,CYC2:25"},
	};
	char const * const DefaultVehicleBands[][2] = {
		{"8", "BGGY:60,BIKE:40"},
		{"14", "BIKE:35,BGGY:25,TTNK:40"},
		{"20", "TTNK:45,BIKE:25,HVR:15,SMECH:15"},
		{"26", "TTNK:35,MMCH:25,HVR:20,BIKE:20"},
	};
	char const * const DefaultAirBands[][2] = {
		{"15", "SCRIN:100"},
		{"22", "SCRIN:60,ORCAB:40"},
		{"27", "ORCAB:60,SCRIN:40"},
	};

	/*
	 * Match state: saved (Serialize) and in the sync check (CRC). Changed only in GameModes::AI on
	 * game frames, on every machine alike, from synchronised state and the synchronised random
	 * numbers. Later work adds its fields at the end of this struct and of Serialize and CRC.
	 */
	struct HordeStateType
	{
		int House = -1;					// HeapID of the horde's house.
		int Phase = HORDE_PHASE_NONE;
		int Level = 0;					// The level walking in, or the last one cleared.
		long long PhaseEndMs = 0;		// Game time (Now_Ms) when the build-up or rest ends; in continuous play also when the next level starts.
		int Difficulty = DIFF_NORMAL;	// 0 Easy, 1 Normal, 2 Hard.
		int PlayersTenths = 10;
		int KindCount = 0;
		int KindType[MAX_KINDS] = {};	// InfantryType of each kind the level brings.
		int Queue[MAX_KINDS] = {};		// Still to enter, per kind.
		int LevelTotal = 0;
		int VeteransLeft = 0;			// Of those still to enter.
		int ElitesLeft = 0;
		long long NextGroupMs = 0;
		int EntryCount = 0;
		int EntryX[MAX_ENTRIES] = {};
		int EntryY[MAX_ENTRIES] = {};
		int Living = 0;					// Living horde soldiers at the last count.
		int NoYardLooks = 0;			// Looks in a row that found no player holding a yard.
		int SegmentsBuilt = 0;
		int SegmentCount = 0;
		int SegStart[MAX_SEGMENTS] = {};	// First border position of each kept segment.
		int SegX[MAX_SEGMENTS] = {};		// Its entry cell.
		int SegY[MAX_SEGMENTS] = {};
		int SegOwner[MAX_SEGMENTS] = {};	// HeapID of the player it reaches first.
		unsigned long long ActiveMask = 0;	// Segments open for the level warned or walking in.
		int WarnedLevel = 0;
		// Living horde soldiers, by object ID, in the order they were first seen.
		int TrackedCount = 0;
		int TrackId[MAX_TRACKED] = {};
		int TrackKind[MAX_TRACKED] = {};
		int TrackRank[MAX_TRACKED] = {};	// 0 rookie, 1 veteran, 2 elite.
		int TrackOrder[MAX_TRACKED] = {};	// 0 hunting, 1 marching on the group's target, 2 breaking a wall, 3 off the march within the leash.
		int TrackShield[MAX_TRACKED] = {};
		long long TrackEnteredMs[MAX_TRACKED] = {};
		int TrackSampleX[MAX_TRACKED] = {};
		int TrackSampleY[MAX_TRACKED] = {};
		long long TrackSampleMs[MAX_TRACKED] = {};
		long long TrackIdleMs[MAX_TRACKED] = {};	// Since when it has had nothing to do; -1 busy.
		unsigned SendNow = 0;			// Bit per house HeapID that pressed Send Now during this rest.
		int TechCeiling = 0;			// The lobby's tech level, the most the steps reach.
		int TechLevel = 0;				// The players' tech level now.
		int Requeued = 0;				// Stuck soldiers put back in this level's queue.
		int OutLevel[MAX_HOUSES] = {};	// Per house HeapID: 1 + the level reached when the player went out; 0 still in.
		// The director, per house HeapID: how the horde reaches each base and its air share.
		int Access[MAX_HOUSES] = {};		// HordeAccessType.
		int AirShip[MAX_HOUSES] = {};		// Of the queue, still to come by dropship to this base.
		int AirFly[MAX_HOUSES] = {};		// Of the queue, still to come as flyers to this base.
		long long AirDueMs[MAX_HOUSES] = {};	// Its next dropship or flyer group.
		int DropX[MAX_HOUSES] = {};			// Where its air share was warned to arrive.
		int DropY[MAX_HOUSES] = {};
		int Airlifted = 0;					// Stranded soldiers given to an air share this level.
		// From SAVE_FORMAT_SETUP: the lobby's setup and the vote.
		int Cap = 100;						// The level that wins; 0 in Endless.
		int Versus = 0;						// The lobby's teams fight each other as well.
		int VersusTeams = 0;				// Teams at the start of a Versus match.
		unsigned NoYardTeams = 0;			// Versus: bit per team leader's HeapID, no yard at the last look.
		unsigned VoteYes = 0;				// Bit per house HeapID that voted to raise the difficulty this rest.
		// Horde vehicles: queued per kind, and those on the map by object ID.
		int VKindCount = 0;
		int VKindType[MAX_VKINDS] = {};		// UnitType of each kind.
		int VQueue[MAX_VKINDS] = {};
		int VehicleTotal = 0;
		int VLiving = 0;
		long long VNextMs = 0;
		int VTrackedCount = 0;
		int VTrackId[MAX_VTRACKED] = {};
		int VTrackSampleX[MAX_VTRACKED] = {};
		int VTrackSampleY[MAX_VTRACKED] = {};
		long long VTrackSampleMs[MAX_VTRACKED] = {};
		// Air raids still to come this level.
		int AirKindCount = 0;
		int AirKindType[MAX_VKINDS] = {};	// AircraftType of each kind.
		int AirShare[MAX_VKINDS] = {};
		int RaidsTotal = 0;
		int RaidsLeft = 0;
		long long RaidNextMs = 0;
		// From SaveStamps::Horde_Routes: stuck checks failed since the last progress, per tracked soldier and vehicle.
		int TrackStrikes[MAX_TRACKED] = {};
		int VTrackStrikes[MAX_VTRACKED] = {};
		int VRequeued = 0;					// Stuck vehicles sent again from the map edge this level.
		int VBusy = 0;						// Vehicles put back in the queue this level because every route cell was taken.
		/*
		 * Two or more defending houses (Leashed): the target each tracked soldier and vehicle had in
		 * range at its last stuck sample, by object ID, and that target's strength then. For an engineer
		 * or an unarmed soldier the ID is of the structure it goes for (Support_AI). Not saved: a load
		 * clears them, which restarts each unit's stuck clock and has such a soldier choose its
		 * structure again. In the sync check while leashed.
		 */
		int TrackHoldId[MAX_TRACKED] = {};
		int TrackHoldHp[MAX_TRACKED] = {};
		int VTrackHoldId[MAX_VTRACKED] = {};
		int VTrackHoldHp[MAX_VTRACKED] = {};
	};
	HordeStateType State;

	/*
	 * The mode's clock: game time, frames at 15 a second, so every timer of the mode follows the
	 * game speed and stops with the game. The other modes keep the modes' clock (GameModes::Clock_Ms).
	 */
	long long Now_Ms(void)
	{
		return(HordeWave::Game_Ms(Frame, TICKS_PER_SECOND));
	}

	// Moves every time of the match state by delta ms; an idle mark of -1 (busy) stays.
	void Shift_Times(long long delta)
	{
		State.PhaseEndMs += delta;
		State.NextGroupMs += delta;
		for (int t = 0; t < MAX_TRACKED; t++) {
			State.TrackEnteredMs[t] += delta;
			State.TrackSampleMs[t] += delta;
			State.TrackIdleMs[t] = HordeWave::Shift_Mark(State.TrackIdleMs[t], delta);
		}
		for (long long & due : State.AirDueMs) due += delta;
		State.VNextMs += delta;
		for (long long & sample : State.VTrackSampleMs) sample += delta;
		State.RaidNextMs += delta;
	}

	// The level that wins this match, 0 in Endless; a match saved before the setup existed plays LevelCap.
	int Match_Cap(void)
	{
		return(State.Cap < 0 ? Config.Cap : State.Cap);
	}

	void Read_Band(HordeBandType & band, int start, char const * list)
	{
		band.Start = start;
		band.Kinds = 0;
		char text[512];
		std::snprintf(text, sizeof(text), "%s", list);
		for (char * item = std::strtok(text, ", \t"); item != NULL && band.Kinds < MAX_KINDS; item = std::strtok(NULL, ", \t")) {
			char * colon = std::strchr(item, ':');
			int share = 1;
			if (colon != NULL) {
				*colon = '\0';
				share = std::atoi(colon + 1);
			}
			if (item[0] == '\0' || share <= 0) continue;
			std::snprintf(band.Name[band.Kinds], sizeof(band.Name[band.Kinds]), "%s", item);
			band.Share[band.Kinds] = share;
			band.Kinds++;
		}
	}

	int Read_Names(CCINIClass & ini, char const * key, char const * fallback, char (&names)[MAX_KINDS][24])
	{
		char text[512];
		ini.Get_String(SECTION, key, fallback, text, sizeof(text));
		int count = 0;
		for (char * item = std::strtok(text, ", \t"); item != NULL && count < MAX_KINDS; item = std::strtok(NULL, ", \t")) {
			std::snprintf(names[count++], sizeof(names[0]), "%s", item);
		}
		return(count);
	}

	bool Is_Named(ObjectTypeClass const * type, char const (&names)[MAX_KINDS][24], int count)
	{
		for (int at = 0; at < count; at++) {
			if (_stricmp(type->Name(), names[at]) == 0) return(true);
		}
		return(false);
	}

	// A section of the overlay replaces the whole default table.
	void Read_Band_Table(CCINIClass & ini, char const * section, char const * const (*defaults)[2], size_t count, HordeBandType (&bands)[MAX_BANDS], int & used)
	{
		used = 0;
		int const entries = ini.Entry_Count(section);
		if (entries > 0) {
			for (int index = 0; index < entries && used < MAX_BANDS; index++) {
				char const * key = ini.Get_Entry(section, index);
				if (key == NULL || std::atoi(key) <= 0) continue;
				char list[512];
				ini.Get_String(section, key, "", list, sizeof(list));
				Read_Band(bands[used], std::atoi(key), list);
				if (bands[used].Kinds > 0) used++;
			}
		} else {
			for (size_t at = 0; at < count && used < MAX_BANDS; at++) {
				Read_Band(bands[used++], std::atoi(defaults[at][0]), defaults[at][1]);
			}
		}
		std::stable_sort(bands, bands + used, [](HordeBandType const & a, HordeBandType const & b) { return(a.Start < b.Start); });
	}

	void Read_Level_Choices(CCINIClass & ini, int (&choices)[MAX_LEVEL_CHOICES], int & count)
	{
		char text[128];
		ini.Get_String(SECTION, "LevelChoices", "30,50,100,0", text, sizeof(text));
		count = 0;
		for (char * item = std::strtok(text, ", "); item != NULL && count < MAX_LEVEL_CHOICES; item = std::strtok(NULL, ", ")) {
			choices[count++] = std::clamp(std::atoi(item), 0, HordeWave::MAX_LEVELS);
		}
	}

	// A key of four values, Easy to Brutal; missing values keep the code default.
	void Read_Per_Difficulty(CCINIClass & ini, char const * key, int (&values)[4], int lowest, int highest)
	{
		char text[128];
		if (ini.Get_String(SECTION, key, "", text, sizeof(text)) <= 0) return;
		int at = 0;
		for (char * item = std::strtok(text, ", "); item != NULL && at < 4; item = std::strtok(NULL, ", ")) {
			values[at++] = std::clamp(std::atoi(item), lowest, highest);
		}
	}

	void Load_Config(void)
	{
		int const mode = Session.Options.GameMode;
		if (Config.Loaded && Config.Mode == mode) {
			return;
		}
		Config = HordeConfigType{};
		Config.Loaded = true;
		Config.Mode = mode;

		CCINIClass ini;
		GameModes::Rules_Overlay(ini);
		Config.BuildupMs = std::clamp(ini.Get_Int(SECTION, "BuildupSeconds", 120), 0, 1800) * 1000LL;
		Config.RestMs = std::clamp(ini.Get_Int(SECTION, "RestSeconds", 30), 0, 600) * 1000LL;
		Config.Continuous = ini.Get_Bool(SECTION, "Continuous", false);
		Config.LevelMs = std::clamp(ini.Get_Int(SECTION, "LevelSeconds", 75), 10, 3600) * 1000LL;
		Config.ClearedMs = std::clamp(ini.Get_Int(SECTION, "ClearedSeconds", 10), 0, 3600) * 1000LL;
		Config.GroupMs = std::clamp(ini.Get_Int(SECTION, "GroupSeconds", 3), 1, 60) * 1000LL;
		Config.GroupMin = std::clamp(ini.Get_Int(SECTION, "GroupMin", 6), 1, 40);
		Config.GroupMax = std::clamp(ini.Get_Int(SECTION, "GroupMax", 12), Config.GroupMin, 40);
		Config.SegmentCells = std::clamp(ini.Get_Int(SECTION, "SegmentCells", 12), 2, 200);
		Config.SegmentMinPath = std::clamp(ini.Get_Int(SECTION, "SegmentMinPath", 30), 0, 1000);
		Config.SegmentsLevel2 = std::clamp(ini.Get_Int(SECTION, "SegmentsLevel2", 10), 1, 200);
		Config.SegmentsLevel3 = std::clamp(ini.Get_Int(SECTION, "SegmentsLevel3", 20), 1, 200);
		Config.WarningMs = std::clamp(ini.Get_Int(SECTION, "WarningSeconds", 15), 0, 600) * 1000LL;
		Config.RevealCells = std::clamp(ini.Get_Int(SECTION, "RevealCells", 6), 0, 10);
		Config.ShieldMs = std::clamp(ini.Get_Int(SECTION, "ShieldSeconds", 6), 0, 120) * 1000LL;
		Config.ShieldCells = std::clamp(ini.Get_Int(SECTION, "ShieldCells", 4), 0, 50);
		Config.NoBuildCells = std::clamp(ini.Get_Int(SECTION, "NoBuildCells", 8), 0, 50);
		Config.LivingCap = std::clamp(ini.Get_Int(SECTION, "LivingCap", 200), 1, MAX_TRACKED);
		Config.LivingCapPerPlayer = std::clamp(ini.Get_Int(SECTION, "LivingCapPerPlayer", 80), 0, MAX_TRACKED);
		Config.LivingCapMax = std::clamp(ini.Get_Int(SECTION, "LivingCapMax", 1100), 1, MAX_TRACKED);
		Config.TargetSwitchCells = std::clamp(ini.Get_Int(SECTION, "TargetSwitchCells", 10), 0, 100);
		Config.LeashCells = std::clamp(ini.Get_Int(SECTION, "LeashCells", 10), 1, 100);
		Config.NoTargetMs = std::clamp(ini.Get_Int(SECTION, "NoTargetSeconds", 10), 1, 600) * 1000LL;
		Config.StuckMs = std::clamp(ini.Get_Int(SECTION, "StuckSeconds", 40), 5, 3600) * 1000LL;
		Config.StuckCells = std::clamp(ini.Get_Int(SECTION, "StuckCells", 3), 0, 100);
		Config.HuntSeconds = std::clamp(ini.Get_Int(SECTION, "HuntSeconds", 5), 1, 600);
		Config.DestroyerStartLevel = std::clamp(ini.Get_Int(SECTION, "DestroyerStartLevel", 10), 1, 200);
		Config.DestroyerPct = std::clamp(ini.Get_Int(SECTION, "DestroyerPercent", 20), 0, 100);
		ini.Get_String(SECTION, "Destroyer", "E2", Config.Destroyer, sizeof(Config.Destroyer));
		Config.Cap = std::clamp(ini.Get_Int(SECTION, "LevelCap", 100), 1, 200);
		Config.Count.Base = std::clamp(ini.Get_Int(SECTION, "CountBase", 16), 0, 1000);
		Config.Count.GrowthPerMille = std::clamp(ini.Get_Int(SECTION, "CountGrowthPerMille", 120), 0, HordeWave::GROWTH_LIMIT);
		Config.Count.PerLevel = std::clamp(ini.Get_Int(SECTION, "CountPerLevel", 5), 0, 1000);
		Config.Count.SquarePerMille = std::clamp(ini.Get_Int(SECTION, "CountSquarePerMille", 100), 0, 10000);
		Config.Count.PlayerScalePct = std::clamp(ini.Get_Int(SECTION, "PlayerScalePercent", 65), 0, 400);
		Config.DifficultyPct[0] = std::clamp(ini.Get_Int(SECTION, "EasyPercent", 75), 1, 1000);
		Config.DifficultyPct[1] = std::clamp(ini.Get_Int(SECTION, "NormalPercent", 100), 1, 1000);
		Config.DifficultyPct[2] = std::clamp(ini.Get_Int(SECTION, "HardPercent", 130), 1, 1000);
		Config.DifficultyPct[3] = std::clamp(ini.Get_Int(SECTION, "BrutalPercent", 170), 1, 1000);
		Read_Per_Difficulty(ini, "LivingCapPercent", Config.Difficulty.LivingCapPct, 10, 1000);
		Read_Per_Difficulty(ini, "GroupSizePercent", Config.Difficulty.GroupSizePct, 10, 1000);
		Read_Per_Difficulty(ini, "GroupSecondsPercent", Config.Difficulty.GroupTimePct, 10, 1000);
		Read_Per_Difficulty(ini, "EarlyBands", Config.Difficulty.EarlyBands, 0, 30);
		Read_Per_Difficulty(ini, "StrengthPercent", Config.Difficulty.StrengthPct, 10, 1000);
		Read_Per_Difficulty(ini, "DamagePercent", Config.Difficulty.DamagePct, 10, 1000);
		Config.Crushable = ini.Get_Bool(SECTION, "Crushable", false);
		Read_Level_Choices(ini, Config.LevelChoices, Config.LevelChoiceCount);
		Config.VehicleBase = std::clamp(ini.Get_Int(SECTION, "VehicleBase", 3), 0, 1000);
		Config.VehicleGrowthPerMille = std::clamp(ini.Get_Int(SECTION, "VehicleGrowthPerMille", 100), 0, HordeWave::GROWTH_LIMIT);
		Config.VehiclePerMille = std::clamp(ini.Get_Int(SECTION, "VehiclePerLevelPerMille", 1000), 0, 100000);
		Config.VehiclePlayerScalePct = std::clamp(ini.Get_Int(SECTION, "VehiclePlayerScalePercent", 65), 0, 400);
		Config.VehicleMs = std::clamp(ini.Get_Int(SECTION, "VehicleSeconds", 8), 1, 600) * 1000LL;
		Config.VehicleLivingCap = std::clamp(ini.Get_Int(SECTION, "VehicleLivingCap", 24), 1, MAX_VTRACKED);
		Config.VehicleLivingCapPerPlayer = std::clamp(ini.Get_Int(SECTION, "VehicleLivingCapPerPlayer", 10), 0, MAX_VTRACKED);
		Config.VehicleLivingCapMax = std::clamp(ini.Get_Int(SECTION, "VehicleLivingCapMax", 120), 1, MAX_VTRACKED);
		Config.AirBase = std::clamp(ini.Get_Int(SECTION, "AirRaidBase", 1), 0, 1000);
		Config.AirPerMille = std::clamp(ini.Get_Int(SECTION, "AirRaidPerLevelPerMille", 250), 0, 100000);
		Config.AirPlayerScalePct = std::clamp(ini.Get_Int(SECTION, "AirRaidPlayerScalePercent", 50), 0, 400);
		Config.AirGroup = std::clamp(ini.Get_Int(SECTION, "AirRaidGroup", 2), 1, 8);
		Config.AirMs = std::clamp(ini.Get_Int(SECTION, "AirRaidSeconds", 25), 1, 600) * 1000LL;
		Config.AirDelayMs = std::clamp(ini.Get_Int(SECTION, "AirRaidDelaySeconds", 20), 0, 600) * 1000LL;
		Config.AirLeaveTicks = std::clamp(ini.Get_Int(SECTION, "AirRaidLeaveSeconds", 90), 10, 600) * TICKS_PER_SECOND;
		Config.LookTintPct = std::clamp(ini.Get_Int(SECTION, "LookTintPercent", 42), 0, 100);
		Config.LookGlowPct = std::clamp(ini.Get_Int(SECTION, "LookGlowPercent", 16), 0, 100);
		Config.ComputerSharePct = std::clamp(ini.Get_Int(SECTION, "ComputerSharePercent", 60), 0, 100);
		Config.Veterancy.VeteranStart = std::clamp(ini.Get_Int(SECTION, "VeteranStartLevel", 8), 0, 200);
		Config.Veterancy.EliteStart = std::clamp(ini.Get_Int(SECTION, "EliteStartLevel", 18), 0, 200);
		Config.Veterancy.StepPct = std::clamp(ini.Get_Int(SECTION, "VeterancyStepPercent", 10), 0, 100);
		Config.Veterancy.DifficultyShift = std::clamp(ini.Get_Int(SECTION, "VeterancyDifficultyShift", 5), 0, 50);
		Config.WavePay = std::clamp(ini.Get_Int(SECTION, "WavePay", 300), 0, 100000);
		Config.WavePayPerLevel = std::clamp(ini.Get_Int(SECTION, "WavePayPerLevel", 30), 0, 10000);
		Config.KillBountyPct = std::clamp(ini.Get_Int(SECTION, "KillBountyPercent", 0), 0, 100);
		Config.StartCreditsCap = std::clamp(ini.Get_Int(SECTION, "StartCreditsCap", 0), 0, 1000000);
		Config.SkipPay = std::clamp(ini.Get_Int(SECTION, "SkipPay", 15), 0, 10000);
		Config.TechStart = std::clamp(ini.Get_Int(SECTION, "TechStart", 3), 1, 10);
		Config.TechEvery = std::clamp(ini.Get_Int(SECTION, "TechEvery", 5), 0, 200);
		Config.Vehicles = ini.Get_Bool(SECTION, "Vehicles", true);
		Config.Aircraft = ini.Get_Bool(SECTION, "Aircraft", true);
		Config.SuperWeapons = ini.Get_Bool(SECTION, "SuperWeapons", false);
		Config.VehiclesAllowedCount = Read_Names(ini, "VehiclesAllowed", "HARV", Config.VehiclesAllowed);
		Config.BarredCount = Read_Names(ini, "Barred", "MCV", Config.Barred);
		ini.Get_String(SECTION, "House", "Nod", Config.HouseType, sizeof(Config.HouseType));
		ini.Get_String(SECTION, "Color", "Burgandy", Config.Color, sizeof(Config.Color));
		ini.Get_String(SECTION, "Filler", "E1", Config.Filler, sizeof(Config.Filler));
		Config.DropMinCells = std::clamp(ini.Get_Int(SECTION, "DropMinCells", 6), 1, 50);
		Config.DropMaxCells = std::clamp(ini.Get_Int(SECTION, "DropMaxCells", 12), Config.DropMinCells, 60);
		Config.DropMs = std::clamp(ini.Get_Int(SECTION, "DropSeconds", 12), 1, 600) * 1000LL;
		Config.DropGroup = std::clamp(ini.Get_Int(SECTION, "DropGroup", 8), 1, 40);
		ini.Get_String(SECTION, "DropShip", "DSHP", Config.DropShip, sizeof(Config.DropShip));
		Config.AirFlyerPct = std::clamp(ini.Get_Int(SECTION, "AirFlyerPercent", 25), 0, 100);

		// A [HordeBands] section replaces the whole default table.
		int const entries = ini.Entry_Count(BANDS_SECTION);
		if (entries > 0) {
			for (int index = 0; index < entries && Config.BandCount < MAX_BANDS; index++) {
				char const * key = ini.Get_Entry(BANDS_SECTION, index);
				if (key == NULL || std::atoi(key) <= 0) continue;
				char list[512];
				ini.Get_String(BANDS_SECTION, key, "", list, sizeof(list));
				Read_Band(Config.Bands[Config.BandCount], std::atoi(key), list);
				if (Config.Bands[Config.BandCount].Kinds > 0) Config.BandCount++;
			}
		}
		if (Config.BandCount == 0) {
			for (auto const & band : DefaultBands) {
				Read_Band(Config.Bands[Config.BandCount++], std::atoi(band[0]), band[1]);
			}
		}
		std::stable_sort(Config.Bands, Config.Bands + Config.BandCount, [](HordeBandType const & a, HordeBandType const & b) { return(a.Start < b.Start); });
		Read_Band_Table(ini, "HordeVehicleBands", DefaultVehicleBands, std::size(DefaultVehicleBands), Config.VBands, Config.VBandCount);
		Read_Band_Table(ini, "HordeAirBands", DefaultAirBands, std::size(DefaultAirBands), Config.ABands, Config.ABandCount);
	}

	// Tells the local player something about the match. Display only.
	void Announce(char const * text)
	{
		char buffer[160];
		std::snprintf(buffer, sizeof(buffer), "%s", text);
		Session.Messages.Add_Message(NULL, 0, buffer, PlayerPtr != NULL ? PlayerPtr->Scheme : 0,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	HouseClass * Horde_House(void)
	{
		return((State.House >= 0 && State.House < Houses.Count()) ? Houses[State.House] : NULL);
	}

	// A player's house still in the match: every seat that plays, never the horde.
	bool Is_Player(HouseClass const * house)
	{
		return(house != NULL && !house->IsObserver && !house->IsDefeated && !house->Class->IsMultiplayPassive && house->HeapID != State.House);
	}

	/*
	 * Two or more defending houses still in: horde units keep to their march and leave it only for
	 * a target within LeashCells (Leash_AI), and engineers and medics go by Support_AI. With one,
	 * the mode plays as before (all hunt the map).
	 */
	bool Leashed(void)
	{
		int players = 0;
		for (int index = 0; index < Houses.Count() && players < 2; index++) {
			if (Is_Player(Houses[index])) players++;
		}
		return(players >= 2);
	}

	int Queued(void)
	{
		int count = 0;
		for (int kind = 0; kind < State.KindCount; kind++) {
			count += State.Queue[kind];
		}
		return(count);
	}

	void Count_Living(HouseClass const * horde)
	{
		int count = 0;
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass const * soldier = Infantry[index];
			if (soldier != NULL && soldier->House == horde && soldier->IsActive && soldier->Strength > 0) count++;
		}
		State.Living = count;
	}

	// A Construction Yard, or the base unit that deploys into one.
	bool Holds_Yard(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building != NULL && building->House == house && building->Class->IsConstructionYard && !building->IsInLimbo && building->Strength > 0) {
				return(true);
			}
		}
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * unit = Units[index];
			if (unit != NULL && unit->House == house && unit->Strength > 0 && Rule->Is_Base_Unit(unit->Class)) {
				return(true);
			}
		}
		return(false);
	}

	// Where a player's base is: its Construction Yard, else its base unit, else its start.
	Cell Base_Cell(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building != NULL && building->House == house && building->Class->IsConstructionYard && !building->IsInLimbo && building->Strength > 0) {
				return(building->Center_Coord().As_Cell());
			}
		}
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * unit = Units[index];
			if (unit != NULL && unit->House == house && !unit->IsInLimbo && unit->Strength > 0 && Rule->Is_Base_Unit(unit->Class)) {
				return(unit->Center_Coord().As_Cell());
			}
		}
		if (house->SpawnWaypoint >= 0) {
			return(Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint));
		}
		return(house->Center.As_Cell());
	}

	// A flying infantry type: its movement zone is Fly, on whatever ruleset.
	bool Flies(int type)
	{
		return(type >= 0 && type < InfantryTypes.Count() && InfantryTypes[type]->MZone == MZONE_FLYER);
	}

	// The ruleset's first flying infantry type, or -1.
	int Ruleset_Flyer(void)
	{
		for (int type = 0; type < InfantryTypes.Count(); type++) {
			if (Flies(type)) return(type);
		}
		return(-1);
	}

	int Access_Of(HouseClass const * house)
	{
		return((house != NULL && house->HeapID >= 0 && house->HeapID < MAX_HOUSES) ? State.Access[house->HeapID] : (int)ACCESS_UNKNOWN);
	}

	// No foot route reaches the base: it owns no open segment and no fallback entry.
	bool Is_Air(int access)
	{
		return(access == ACCESS_AIR || access == ACCESS_AIR_FLYERS || access == ACCESS_ALONE);
	}

	int Flyers_Queued(void)
	{
		int count = 0;
		for (int kind = 0; kind < State.KindCount; kind++) {
			if (Flies(State.KindType[kind])) count += State.Queue[kind];
		}
		return(count);
	}

	// Of the queue, the soldiers set aside to come by air.
	int Air_Reserved(bool flyers_only)
	{
		int count = 0;
		for (int h = 0; h < MAX_HOUSES; h++) {
			count += State.AirFly[h] + (flyers_only ? 0 : State.AirShip[h]);
		}
		return(count);
	}

	// Of the queue, the soldiers still to enter at the open segments.
	int Land_Left(void)
	{
		return(std::max(0, Queued() - Air_Reserved(false)));
	}

	/*
	 * Entry cells: for each player, the edge cell the campaign reinforcement test
	 * (DisplayClass::Calculated_Cell) finds nearest its base, in the base's infantry zone. A
	 * player whose base no edge reaches gets the test's fallback cell.
	 */
	void Find_Entries(void)
	{
		State.EntryCount = 0;
		for (int index = 0; index < Houses.Count() && State.EntryCount < MAX_ENTRIES; index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || Is_Air(Access_Of(house))) continue;
			Cell const entry = Map.Calculated_Cell(SOURCE_NORTH, Base_Cell(house), CELL_NONE, SPEED_FOOT, true, MZONE_INFANTRY);
			if (entry == CELL_NONE || !Map.In_Radar(entry)) continue;
			bool known = false;
			for (int at = 0; at < State.EntryCount; at++) {
				known = known || (State.EntryX[at] == entry.X && State.EntryY[at] == entry.Y);
			}
			if (known) continue;
			State.EntryX[State.EntryCount] = entry.X;
			State.EntryY[State.EntryCount] = entry.Y;
			State.EntryCount++;
		}
	}

	// Fills the level's queue: the count formula split over the band's kinds.
	void Fill_Queue(int level)
	{
		State.KindCount = 0;
		State.Requeued = 0;
		int shares[MAX_KINDS] = {};
		int const band_level = HordeWave::Band_Level(level, Match_Cap(), DESIGN_CAP);
		int starts[MAX_BANDS] = {};
		for (int b = 0; b < Config.BandCount; b++) {
			starts[b] = Config.Bands[b].Start;
		}
		int band_at = HordeWave::Band_Of(band_level, starts, Config.BandCount);
		if (band_at < 0) band_at = 0;
		InfantryType const filler = InfantryTypeClass::From_Name(Config.Filler);
		if (Config.BandCount > 0) {
			HordeBandType const & band = Config.Bands[band_at];
			for (int k = 0; k < band.Kinds; k++) {
				InfantryType type = InfantryTypeClass::From_Name(band.Name[k]);
				if (type == INFANTRY_NONE) type = filler;
				if (type == INFANTRY_NONE) continue;
				int at = 0;
				while (at < State.KindCount && State.KindType[at] != (int)type) at++;
				if (at == State.KindCount) {
					if (State.KindCount >= MAX_KINDS) continue;
					State.KindType[State.KindCount++] = (int)type;
				}
				shares[at] += band.Share[k];
			}
		}
		int const difficulty_pct = Config.DifficultyPct[std::clamp(State.Difficulty, 0, HordeWave::DIFFICULTY_COUNT - 1)];
		State.LevelTotal = State.KindCount > 0 ? HordeWave::Count(level, difficulty_pct, State.PlayersTenths, Config.Count) : 0;
		HordeWave::Mix(State.LevelTotal, shares, State.KindCount, State.Queue);

		// From DestroyerStartLevel at least DestroyerPercent are wall breakers (plan section 9).
		if (State.LevelTotal > 0 && band_level >= Config.DestroyerStartLevel && Config.DestroyerPct > 0) {
			bool destroyer[MAX_KINDS] = {};
			bool any = false;
			for (int k = 0; k < State.KindCount; k++) {
				destroyer[k] = InfantryTypes[State.KindType[k]]->MZone == MZONE_INFANTRY_DESTROYER;
				any = any || destroyer[k];
			}
			InfantryType const breaker = InfantryTypeClass::From_Name(Config.Destroyer);
			if (!any && State.KindCount < MAX_KINDS && breaker != INFANTRY_NONE && InfantryTypes[breaker]->MZone == MZONE_INFANTRY_DESTROYER) {
				State.KindType[State.KindCount] = (int)breaker;
				State.Queue[State.KindCount] = 0;
				destroyer[State.KindCount] = true;
				State.KindCount++;
			}
			HordeWave::Destroyer_Share(State.Queue, destroyer, State.KindCount, Config.DestroyerPct);
		}

		int veteran_pct = 0;
		int elite_pct = 0;
		HordeWave::Veterancy_Shares(band_level, State.Difficulty, Config.Veterancy, veteran_pct, elite_pct);
		HordeWave::Veterancy_Counts(State.LevelTotal, veteran_pct, elite_pct, State.VeteransLeft, State.ElitesLeft);
	}

	/*
	 * Spawn segments (plan section 4). The walk grid covers the whole map with a fixed origin; it
	 * is made from the map in the simulation only (at the first frame of the match, or at the
	 * first group after a load), never from a render or input path, so every machine has the
	 * same. Players' own walls and structures count as open ground: the horde breaks them.
	 */
	struct HordeWalkType
	{
		DropSpikes::GridType Grid;
		bool Ready = false;
		std::vector<unsigned char> Strip;	// No-build cells, from the saved segments and the map size alone.
		bool StripReady = false;
		// Vehicles: a grid per speed type (bridges included), and the border cells they enter at, found
		// once a level from the map as it is at the level's first vehicle of the type.
		DropSpikes::GridType Speed[SPEED_COUNT];
		bool SpeedReady[SPEED_COUNT] = {};
		int RouteLevel[SPEED_COUNT] = {};
		std::vector<int> Route[SPEED_COUNT];
	};
	HordeWalkType Walk;

	int Grid_Side(void)
	{
		return(Map.PlayRect.Width + Map.PlayRect.Height + 2);
	}

	int Grid_Index(Cell const & cell)
	{
		int const side = Grid_Side();
		if (cell.X < 0 || cell.Y < 0 || cell.X >= side || cell.Y >= side) return(-1);
		return(cell.Y * side + cell.X);
	}

	/*
	 * A cell is open to the speed type where the ground's cost for it is above zero (rules.ini [Clear],
	 * [Beach] and so on: the shore is closed to every ground unit, water open to hover). Walls count as
	 * clear ground because the horde breaks them. With bridges, the walkable cells of a standing bridge
	 * deck count, at the deck's height.
	 */
	void Fill_Grid(DropSpikes::GridType & grid, bool bridges, SpeedType speed = SPEED_FOOT)
	{
		int const side = Grid_Side();
		grid.Resize(side, side);
		for (int y = 0; y < side; y++) {
			for (int x = 0; x < side; x++) {
				Cell const cell(x, y);
				if (!Map.In_Radar(cell)) continue;
				CellClass const & cptr = Map[cell];
				bool const wall = cptr.Overlay != OVERLAY_NONE && OverlayTypes[cptr.Overlay]->IsWall;
				LandType const land = wall ? LAND_CLEAR : cptr.Land_Type();
				BuildingClass const * building = cptr.Cell_Building();
				bool const deck = bridges && cptr.IsUnderBridge && cptr.IsBridgeTraversable;
				bool walk = !cptr.IsUnderBridge && !cptr.Is_Bridge_Here()
					&& land != LAND_TUNNEL && land > LAND_NONE && land < LAND_COUNT && ::Ground[land].Cost[speed] > 0
					&& cptr.Cell_Solid_Terrain() == NULL && (building == NULL || Is_Player(building->House));
				walk = walk || (deck && cptr.Cell_Solid_Terrain() == NULL && building == NULL);
				int const at = grid.Index(x, y);
				grid.Walk[at] = walk ? 1 : 0;
				grid.Level[at] = (signed char)(deck ? cptr.Height + BRIDGE_CELL_HEIGHT : cptr.Height);
				grid.Ramp[at] = (!deck && cptr.Ramp != 0) ? 1 : 0;
			}
		}
	}

	void Build_Grid(void)
	{
		Fill_Grid(Walk.Grid, true);
		Walk.Ready = true;
	}

	SpeedType Ground_Speed(TechnoTypeClass const * type)
	{
		SpeedType const speed = type != NULL ? type->Speed : SPEED_TRACK;
		return((speed > SPEED_NONE && speed < SPEED_COUNT) ? speed : SPEED_TRACK);
	}

	// The grid of a speed type; infantry use the soldiers' grid. With fresh, made again from the live map.
	DropSpikes::GridType const & Speed_Grid(SpeedType speed, bool fresh)
	{
		if (speed == SPEED_FOOT) {
			if (fresh || !Walk.Ready) Build_Grid();
			return(Walk.Grid);
		}
		if (fresh || !Walk.SpeedReady[speed]) {
			Fill_Grid(Walk.Speed[speed], true, speed);
			Walk.SpeedReady[speed] = true;
		}
		return(Walk.Speed[speed]);
	}

	// Border positions run once round the visible rectangle: north, east, south, west.
	int Border_Length(void)
	{
		return(2 * Map.LocalRect.Width + 4 * Map.LocalRect.Height);
	}

	// SegmentCells, lengthened where needed so the whole border fits in MAX_SEGMENTS segments.
	int Segment_Length(void)
	{
		return(std::max(Config.SegmentCells, (Border_Length() + MAX_SEGMENTS - 1) / MAX_SEGMENTS));
	}

	/*
	 * The cell just outside the visible rectangle at a border position, and the one just inside.
	 * Local rows 1 to 2 x Height + 2 are the ones MapClass::In_Local_Radar counts as visible.
	 */
	void Border_Cells(int index, Cell & out, Cell & in)
	{
		int const w = Map.LocalRect.Width;
		int const h2 = 2 * Map.LocalRect.Height;
		int const top = 1;
		Point2D o;
		Point2D i;
		if (index < w) {
			o = Point2D(index, top - 1);
			i = Point2D(index, top);
		} else if ((index -= w) < h2) {
			o = Point2D(w, top + index);
			i = Point2D(w - 1, top + index);
		} else if ((index -= h2) < w) {
			o = Point2D(w - 1 - index, top + h2 + 2);
			i = Point2D(w - 1 - index, top + h2 + 1);
		} else {
			index -= w;
			o = Point2D(-1, top + h2 - 1 - index);
			i = Point2D(0, top + h2 - 1 - index);
		}
		Point2D const oc = Map.LocalRect_To_Cell_Point(o);
		Point2D const ic = Map.LocalRect_To_Cell_Point(i);
		out = Cell(oc.X, oc.Y);
		in = Cell(ic.X, ic.Y);
	}

	int Sign(int value)
	{
		return((value > 0) - (value < 0));
	}

	// A cell steps from an entry towards the middle of the visible rectangle.
	Cell Inward(Cell const & entry, int steps)
	{
		Point2D const middle = Map.LocalRect_To_Cell_Point(Point2D(Map.LocalRect.Width / 2, Map.LocalRect.Height));
		return(Cell(entry.X + Sign(middle.X - entry.X) * steps, entry.Y + Sign(middle.Y - entry.Y) * steps));
	}

	// The walkable grid cell at or nearest a player's base, within 4 cells; -1 when none is.
	int Base_Origin(HouseClass const * house, DropSpikes::GridType const & grid)
	{
		Cell const base = Base_Cell(house);
		for (int radius = 0; radius <= 4; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
					int const at = Grid_Index(Cell(base.X + dx, base.Y + dy));
					if (at >= 0 && at < (int)grid.Walk.size() && grid.Walk[at]) return(at);
				}
			}
		}
		return(-1);
	}

	/*
	 * Cuts the border into SegmentCells-long segments and keeps those whose best entry cell some
	 * player's base reaches on foot while every base it reaches is at least SegmentMinPath steps
	 * away. The owner is the player it reaches first. Players' bases are where they stand now
	 * (yard, base unit or start).
	 */
	void Build_Segments(void)
	{
		State.SegmentsBuilt = 1;
		State.SegmentCount = 0;
		State.ActiveMask = 0;
		Walk.StripReady = false;
		Build_Grid();

		std::vector<int> owners;
		std::vector<std::vector<int>> dist;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house)) continue;
			int const origin = Base_Origin(house, Walk.Grid);
			if (origin < 0) continue;
			owners.push_back(house->HeapID);
			dist.push_back(DropSpikes::Path_Distances(Walk.Grid, origin));
		}

		int const length = Border_Length();
		int const span = Segment_Length();
		for (int start = 0; start < length && State.SegmentCount < MAX_SEGMENTS; start += span) {
			int best_owner = -1;
			int best_dist = -1;
			Cell best(0, 0);
			for (int pos = start; pos < std::min(length, start + span); pos++) {
				Cell out(0, 0);
				Cell in(0, 0);
				Border_Cells(pos, out, in);
				Cell entry = out;
				int at = Map.In_Radar(out) ? Grid_Index(out) : -1;
				if (at < 0 || !Walk.Grid.Walk[at]) {
					entry = in;
					at = Map.In_Radar(in) ? Grid_Index(in) : -1;
				}
				if (at < 0 || !Walk.Grid.Walk[at]) continue;
				int owner = -1;
				int nearest = -1;
				bool fair = true;
				for (size_t p = 0; p < dist.size(); p++) {
					int const d = dist[p][at];
					if (d < 0) continue;
					fair = fair && d >= Config.SegmentMinPath;
					if (nearest < 0 || d < nearest) {
						nearest = d;
						owner = (int)p;
					}
				}
				if (!fair || owner < 0) continue;
				if (best_dist < 0 || nearest < best_dist) {
					best_dist = nearest;
					best_owner = owner;
					best = entry;
				}
			}
			if (best_owner < 0) continue;
			int const s = State.SegmentCount++;
			State.SegStart[s] = start;
			State.SegX[s] = best.X;
			State.SegY[s] = best.Y;
			State.SegOwner[s] = owners[best_owner];
		}
		DebugString("Horde Defence: %d of %d border segments kept for spawning\n", State.SegmentCount, (length + span - 1) / span);
	}

	void Build_Strip(void)
	{
		int const side = Grid_Side();
		Walk.Strip.assign((size_t)side * side, 0);
		int const reach = Config.NoBuildCells;
		int const length = Border_Length();
		int const span = Segment_Length();
		for (int s = 0; s < State.SegmentCount; s++) {
			for (int pos = State.SegStart[s]; pos < std::min(length, State.SegStart[s] + span); pos++) {
				Cell out(0, 0);
				Cell in(0, 0);
				Border_Cells(pos, out, in);
				for (Cell const & from : {out, in}) {
					for (int dy = -reach; dy <= reach; dy++) {
						for (int dx = -reach; dx <= reach; dx++) {
							int const at = Grid_Index(Cell(from.X + dx, from.Y + dy));
							if (at >= 0) Walk.Strip[at] = 1;
						}
					}
				}
			}
		}
		Walk.StripReady = true;
	}

	AircraftTypeClass const * Drop_Ship_Type(void)
	{
		for (int index = 0; index < AircraftTypes.Count(); index++) {
			if (_stricmp(AircraftTypes[index]->Name(), Config.DropShip) == 0) return(AircraftTypes[index]);
		}
		return(NULL);
	}

	/*
	 * Clear cells DropMinCells to DropMaxCells from a player's base (its Construction Yard first)
	 * from which a soldier can walk to the base, in cell order. Occupied cells and cells another
	 * aircraft is bound for are left out.
	 */
	std::vector<Cell> Landing_Cells(HouseClass const * house)
	{
		std::vector<Cell> cells;
		if (!Walk.Ready) Build_Grid();
		int const origin = Base_Origin(house, Walk.Grid);
		if (origin < 0) return(cells);
		std::vector<int> const dist = DropSpikes::Path_Distances(Walk.Grid, origin);
		Cell const base = Base_Cell(house);
		int const reach = Config.DropMaxCells;
		for (int dy = -reach; dy <= reach; dy++) {
			for (int dx = -reach; dx <= reach; dx++) {
				if (std::max(std::abs(dx), std::abs(dy)) < Config.DropMinCells) continue;
				Cell const cell(base.X + dx, base.Y + dy);
				int const at = Grid_Index(cell);
				if (at < 0 || at >= (int)dist.size() || dist[at] < 0 || !Map.In_Local_Radar(cell)) continue;
				CellClass & cptr = Map[cell];
				if (cptr.IsUnderBridge || cptr.Cell_Solid_Occupier() != NULL || !cptr.Is_Clear_To_Move(SPEED_TRACK, false, false)) continue;
				// A ship unloads only onto a neighbour a soldier can step on; walls and buildings do not count.
				bool exit = false;
				for (int ny = -1; ny <= 1 && !exit; ny++) {
					for (int nx = -1; nx <= 1 && !exit; nx++) {
						Cell const next(cell.X + nx, cell.Y + ny);
						if ((nx == 0 && ny == 0) || !Map.In_Local_Radar(next)) continue;
						CellClass const & nptr = Map[next];
						bool const wall = nptr.Overlay != OVERLAY_NONE && OverlayTypes[nptr.Overlay]->IsWall;
						exit = !wall && nptr.Cell_Building() == NULL && nptr.Is_Clear_To_Move(SPEED_FOOT, true, true);
					}
				}
				if (!exit) continue;
				bool bound = false;
				for (int index = 0; index < Aircraft.Count() && !bound; index++) {
					bound = Aircraft[index]->NavCom == &cptr;
				}
				if (!bound) cells.push_back(cell);
			}
		}
		return(cells);
	}

	// The map-edge cell nearest a player's base where a flyer can be put down, or CELL_NONE.
	Cell Fly_Entry(HouseClass const * house)
	{
		if (!Walk.Ready) Build_Grid();
		Cell const base = Base_Cell(house);
		Cell best = CELL_NONE;
		long long best_d = -1;
		int const length = Border_Length();
		for (int pos = 0; pos < length; pos++) {
			Cell out(0, 0);
			Cell in(0, 0);
			Border_Cells(pos, out, in);
			for (Cell const & cell : {out, in}) {
				int const at = Map.In_Radar(cell) ? Grid_Index(cell) : -1;
				if (at < 0 || !Walk.Grid.Walk[at]) continue;
				long long const d = (long long)(cell.X - base.X) * (cell.X - base.X) + (long long)(cell.Y - base.Y) * (cell.Y - base.Y);
				if (best_d < 0 || d < best_d) {
					best_d = d;
					best = cell;
				}
				break;
			}
		}
		return(best);
	}

	// The cell walked into from each border position (outside where it is walkable, else inside).
	std::vector<int> Edge_Cells(DropSpikes::GridType const & grid)
	{
		std::vector<int> cells;
		int const length = Border_Length();
		for (int pos = 0; pos < length; pos++) {
			Cell out(0, 0);
			Cell in(0, 0);
			Border_Cells(pos, out, in);
			int at = Map.In_Radar(out) ? Grid_Index(out) : -1;
			if (at < 0 || !grid.Walk[at]) at = Map.In_Radar(in) ? Grid_Index(in) : -1;
			if (at >= 0 && grid.Walk[at]) cells.push_back(at);
		}
		return(cells);
	}

	bool Edge_Reaches(DropSpikes::GridType const & grid, std::vector<int> const & edges, HouseClass const * house)
	{
		int const origin = Base_Origin(house, grid);
		if (origin < 0) return(false);
		std::vector<int> const dist = DropSpikes::Path_Distances(grid, origin);
		for (int at : edges) {
			if (dist[at] >= 0) return(true);
		}
		return(false);
	}

	/*
	 * Works out from the live map how the horde reaches each player's base: on foot from a map
	 * edge without a bridge, on foot only over a standing bridge, or by air. A blown bridge
	 * turns its bases to air here, a repaired one turns them back.
	 */
	void Classify_Bases(void)
	{
		Build_Grid();
		DropSpikes::GridType ground;
		Fill_Grid(ground, false);
		std::vector<int> const ground_edges = Edge_Cells(ground);
		std::vector<int> const bridge_edges = Edge_Cells(Walk.Grid);
		bool const ship = Drop_Ship_Type() != NULL;
		bool const flyer = Ruleset_Flyer() >= 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (house == NULL || house->HeapID < 0 || house->HeapID >= MAX_HOUSES) continue;
			int & access = State.Access[house->HeapID];
			if (!Is_Player(house)) {
				access = ACCESS_UNKNOWN;
				continue;
			}
			int const was = access;
			if (Edge_Reaches(ground, ground_edges, house)) {
				access = ACCESS_LAND;
			} else if (Edge_Reaches(Walk.Grid, bridge_edges, house)) {
				access = ACCESS_BRIDGE;
			} else if (ship && !Landing_Cells(house).empty()) {
				access = ACCESS_AIR;
			} else {
				access = flyer ? ACCESS_AIR_FLYERS : ACCESS_ALONE;
			}
			if (access != was) {
				static char const * const names[] = {"unknown", "land", "bridge", "air", "flyers only", "not attacked"};
				DebugString("Horde Defence: house %d is reached by %s\n", house->HeapID, names[access]);
			}
		}
	}

	// Where each air-only base's share was warned to arrive: a landing cell, or the flyers' edge cell.
	void Warn_Air(void)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || house->HeapID >= MAX_HOUSES) continue;
			int const h = house->HeapID;
			State.DropX[h] = -1;
			State.DropY[h] = -1;
			Cell arrive = CELL_NONE;
			if (State.Access[h] == ACCESS_AIR) {
				std::vector<Cell> const cells = Landing_Cells(house);
				if (!cells.empty()) arrive = cells[Random_Pick(0, (int)cells.size() - 1)];
			} else if (State.Access[h] == ACCESS_AIR_FLYERS) {
				arrive = Fly_Entry(house);
			}
			if (arrive == CELL_NONE) continue;
			State.DropX[h] = arrive.X;
			State.DropY[h] = arrive.Y;
			if (Config.RevealCells > 0) {
				for (int other = 0; other < Houses.Count(); other++) {
					if (Is_Player(Houses[other])) {
						Map.Sight_From(Map[arrive].Cell_Coord(), Config.RevealCells, Houses[other]);
						Explored::Note_Reveal(Houses[other], Map[arrive].Cell_Coord(), Config.RevealCells);
					}
				}
			}
		}
	}

	/*
	 * The level's open segments, revealed 15 s ahead (plan section 4): each player draws its share
	 * of its own segments, never the same set twice running. With no kept segment at all the
	 * entries fall back to the M1 edge cell per player.
	 */
	void Warn(int level)
	{
		State.WarnedLevel = level;
		if (!State.SegmentsBuilt) Build_Segments();
		Classify_Bases();
		int const band_level = HordeWave::Band_Level(level, Match_Cap(), DESIGN_CAP);
		int const want = HordeWave::Active_Segments(band_level, Config.SegmentsLevel2, Config.SegmentsLevel3);
		unsigned long long const previous = State.ActiveMask;
		unsigned long long mask = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || Is_Air(Access_Of(house))) continue;
			// Segments are found once; a bridge that has fallen since can cut some off from their owner.
			int const origin = Base_Origin(house, Walk.Grid);
			std::vector<int> const reach = origin >= 0 ? DropSpikes::Path_Distances(Walk.Grid, origin) : std::vector<int>();
			int owned[MAX_SEGMENTS];
			int n = 0;
			unsigned long long before = 0;
			for (int s = 0; s < State.SegmentCount; s++) {
				if (State.SegOwner[s] != house->HeapID) continue;
				int const at = Grid_Index(Cell(State.SegX[s], State.SegY[s]));
				if (at < 0 || at >= (int)reach.size() || reach[at] < 0) continue;
				if ((previous >> s) & 1) before |= 1ULL << n;
				owned[n++] = s;
			}
			if (n == 0) continue;
			unsigned long long const local = HordeWave::Choose_Segments(n, want, before, [](int limit) { return(Random_Pick(0, limit - 1)); });
			for (int i = 0; i < n; i++) {
				if ((local >> i) & 1) mask |= 1ULL << owned[i];
			}
		}
		State.ActiveMask = mask;
		State.EntryCount = 0;
		for (int s = 0; s < State.SegmentCount && State.EntryCount < MAX_ENTRIES; s++) {
			if (((mask >> s) & 1) == 0) continue;
			State.EntryX[State.EntryCount] = State.SegX[s];
			State.EntryY[State.EntryCount] = State.SegY[s];
			State.EntryCount++;
		}
		if (State.SegmentCount == 0) {
			Find_Entries();
		}

		for (int at = 0; at < State.EntryCount; at++) {
			Cell const entry(State.EntryX[at], State.EntryY[at]);
			Cell const look = Inward(entry, Config.RevealCells / 2 + 1);
			if (Config.RevealCells > 0 && Map.In_Radar(look)) {
				for (int index = 0; index < Houses.Count(); index++) {
					if (Is_Player(Houses[index])) {
						Map.Sight_From(Map[look].Cell_Coord(), Config.RevealCells, Houses[index]);
						Explored::Note_Reveal(Houses[index], Map[look].Cell_Coord(), Config.RevealCells);
					}
				}
			}
		}

		Warn_Air();

		// The local player hears and sees it; nothing below changes the match.
		Speak(Is_Original_Voice_Present(VOX_00_N156) ? VOX_00_N156 : VOX_HORDE_APPROACHING);
		for (int at = 0; at < State.EntryCount; at++) {
			Submit_Radar_Event(RADAREVENT_ENEMY_SENSED, Cell(State.EntryX[at], State.EntryY[at]));
		}
		for (int h = 0; h < MAX_HOUSES; h++) {
			if (State.DropX[h] >= 0 && Is_Air(State.Access[h])) Submit_Radar_Event(RADAREVENT_ENEMY_SENSED, Cell(State.DropX[h], State.DropY[h]));
		}
	}

	// The grid cell at or next to a cell that a unit there can move on; -1 when none is.
	int Open_Origin(DropSpikes::GridType const & grid, Cell const & cell)
	{
		for (int radius = 0; radius <= 1; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
					int const at = Grid_Index(Cell(cell.X + dx, cell.Y + dy));
					if (at >= 0 && at < (int)grid.Walk.size() && grid.Walk[at]) return(at);
				}
			}
		}
		return(-1);
	}

	// Whether a horde engineer that gets into a player structure takes it.
	bool Engineer_Takes(BuildingClass const * building)
	{
		return(building->Class->Is_Captureable_Here() && !Cheats::Spares(building));
	}

	/*
	 * The nearest player structure over the grid from a cell: the first met by the walk; NULL when
	 * none is reached. For an engineer only those it takes count, and the one with the ID but, which
	 * it could not get into, only when no other is reached.
	 */
	BuildingClass * Nearest_Structure(DropSpikes::GridType const & grid, Cell const & from, bool engineer = false, int but = 0)
	{
		BuildingClass * last = NULL;
		int const origin = Open_Origin(grid, from);
		if (origin < 0) return(NULL);
		static int const dx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
		static int const dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
		std::vector<unsigned char> seen(grid.Walk.size(), 0);
		std::vector<int> queue;
		queue.push_back(origin);
		seen[origin] = 1;
		for (size_t head = 0; head < queue.size(); head++) {
			int const at = queue[head];
			int const x = at % grid.Width;
			int const y = at / grid.Width;
			BuildingClass * building = Map[Cell(x, y)].Cell_Building();
			if (building != NULL && building->IsActive && !building->IsInLimbo && building->Strength > 0 && Is_Player(building->House)
				&& (!engineer || Engineer_Takes(building))) {
				if (!engineer || building->Fetch_ID() != but) return(building);
				last = building;
			}
			for (int dir = 0; dir < 8; dir++) {
				int const nx = x + dx[dir];
				int const ny = y + dy[dir];
				if (!grid.Inside(nx, ny)) continue;
				int const next = grid.Index(nx, ny);
				if (seen[next] || !DropSpikes::Can_Step(grid, at, next)) continue;
				if (dx[dir] != 0 && dy[dir] != 0) {
					if (!DropSpikes::Can_Step(grid, at, grid.Index(nx, y)) || !DropSpikes::Can_Step(grid, at, grid.Index(x, ny))) continue;
				}
				seen[next] = 1;
				queue.push_back(next);
			}
		}
		return(last);
	}

	// The nearest player structure a group walks to from its entry.
	BuildingClass * Group_Target(Cell const & entry)
	{
		if (!Walk.Ready) Build_Grid();
		int const origin = Grid_Index(entry);
		if (origin < 0 || !Walk.Grid.Walk[origin]) return(NULL);
		return(Nearest_Structure(Walk.Grid, entry));
	}

	/*
	 * The border cells a vehicle of the speed type enters at this level: the row just inside the visible
	 * rectangle (a unit there is on the map, so the engine's own movement zones and paths apply to it),
	 * on ground open to the speed type, from which some player's base is reached over the grid.
	 */
	std::vector<int> const & Vehicle_Route(SpeedType speed)
	{
		std::vector<int> & route = Walk.Route[speed];
		if (Walk.RouteLevel[speed] == State.Level) return(route);
		Walk.RouteLevel[speed] = State.Level;
		route.clear();
		DropSpikes::GridType const & grid = Speed_Grid(speed, true);
		std::vector<unsigned char> reach(grid.Walk.size(), 0);
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house)) continue;
			std::vector<int> const dist = DropSpikes::Path_Distances(grid, Base_Origin(house, grid));
			for (size_t at = 0; at < dist.size(); at++) {
				if (dist[at] >= 0) reach[at] = 1;
			}
		}
		int const length = Border_Length();
		for (int pos = 0; pos < length; pos++) {
			Cell out(0, 0);
			Cell in(0, 0);
			Border_Cells(pos, out, in);
			if (!Map.In_Local_Radar(in)) {
				for (int step = 1; step <= 4; step++) {
					Cell const moved = Inward(in, step);
					if (Map.In_Local_Radar(moved)) {
						in = moved;
						break;
					}
				}
			}
			int const at = Map.In_Local_Radar(in) ? Grid_Index(in) : -1;
			if (at < 0 || at >= (int)reach.size() || !reach[at]) continue;
			if (std::find(route.begin(), route.end(), at) == route.end()) route.push_back(at);
		}
		DebugString("Horde Defence: level %d, %d border cells let %s vehicles in\n", State.Level, (int)route.size(), Name_From_Speed(speed));
		return(route);
	}

	enum PlaceResultType {
		PLACE_DONE,
		PLACE_BUSY,		// Every route cell tried is taken: try again later.
		PLACE_NO_ROUTE	// No border cell lets the speed type in.
	};

	// Puts a horde vehicle on the free route cell nearest the entry, trying every route cell nearest first.
	PlaceResultType Place_Vehicle(UnitClass * vehicle, Cell const & entry)
	{
		SpeedType const speed = Ground_Speed(vehicle->Class);
		std::vector<int> const & route = Vehicle_Route(speed);
		if (route.empty()) return(PLACE_NO_ROUTE);
		int const width = Grid_Side();
		std::vector<int> const order = HordeWave::Nearest_First(route.data(), (int)route.size(), width, entry.X, entry.Y, (int)route.size());
		for (size_t idx = 0; idx < order.size(); idx++) {
			int const at = order[idx];
			Cell const cell(at % width, at / width);
			CellClass & cptr = Map[cell];
			if (cptr.Cell_Solid_Occupier() != NULL) continue;
			if (!cptr.Is_Clear_To_Move(speed, false, false)) continue;
			ScenarioInit++;
			bool const placed = vehicle->Unlimbo(cptr.Cell_Coord(), DIR_N);
			ScenarioInit--;
			if (placed) return(PLACE_DONE);
		}
		return(PLACE_BUSY);
	}

	/*
	 * For a stuck soldier that no player's base can be walked to from (over the live map, standing
	 * bridges included): the HeapID of the nearest base that can still be attacked; else -1. The
	 * reach is worked out at the first call of a pass.
	 */
	int Stranded_Base(Cell const & cell, std::vector<unsigned char> & reach, bool & made)
	{
		if (!made) {
			made = true;
			Build_Grid();
			reach.assign(Walk.Grid.Walk.size(), 0);
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass const * house = Houses[index];
				if (!Is_Player(house)) continue;
				std::vector<int> const dist = DropSpikes::Path_Distances(Walk.Grid, Base_Origin(house, Walk.Grid));
				for (size_t at = 0; at < dist.size(); at++) {
					if (dist[at] >= 0) reach[at] = 1;
				}
			}
		}
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				int const at = Grid_Index(Cell(cell.X + dx, cell.Y + dy));
				if (at >= 0 && at < (int)reach.size() && reach[at]) return(-1);
			}
		}
		int best = -1;
		long long best_d = -1;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || house->HeapID >= MAX_HOUSES || State.Access[house->HeapID] == ACCESS_ALONE) continue;
			Cell const base = Base_Cell(house);
			long long const d = (long long)(base.X - cell.X) * (base.X - cell.X) + (long long)(base.Y - cell.Y) * (base.Y - cell.Y);
			if (best_d < 0 || d < best_d) {
				best_d = d;
				best = house->HeapID;
			}
		}
		return(best);
	}

	int Track_Slot(int id)
	{
		for (int t = 0; t < State.TrackedCount; t++) {
			if (State.TrackId[t] == id) return(t);
		}
		return(-1);
	}

	void Move_Slot(int from, int to)
	{
		State.TrackId[to] = State.TrackId[from];
		State.TrackKind[to] = State.TrackKind[from];
		State.TrackRank[to] = State.TrackRank[from];
		State.TrackOrder[to] = State.TrackOrder[from];
		State.TrackShield[to] = State.TrackShield[from];
		State.TrackEnteredMs[to] = State.TrackEnteredMs[from];
		State.TrackSampleX[to] = State.TrackSampleX[from];
		State.TrackSampleY[to] = State.TrackSampleY[from];
		State.TrackSampleMs[to] = State.TrackSampleMs[from];
		State.TrackIdleMs[to] = State.TrackIdleMs[from];
		State.TrackStrikes[to] = State.TrackStrikes[from];
		State.TrackHoldId[to] = State.TrackHoldId[from];
		State.TrackHoldHp[to] = State.TrackHoldHp[from];
	}

	int Track(InfantryClass const * soldier, int kind, int rank, int order, bool shielded, long long now)
	{
		if (State.TrackedCount >= MAX_TRACKED) return(-1);
		int const t = State.TrackedCount++;
		Cell const cell = soldier->Center_Coord().As_Cell();
		State.TrackId[t] = soldier->Fetch_ID();
		State.TrackKind[t] = kind;
		State.TrackRank[t] = rank;
		State.TrackOrder[t] = order;
		State.TrackShield[t] = shielded ? 1 : 0;
		State.TrackEnteredMs[t] = now;
		State.TrackSampleX[t] = cell.X;
		State.TrackSampleY[t] = cell.Y;
		State.TrackSampleMs[t] = now;
		State.TrackIdleMs[t] = -1;
		State.TrackStrikes[t] = 0;
		State.TrackHoldId[t] = 0;
		State.TrackHoldHp[t] = 0;
		return(t);
	}

	BuildingClass * Nearest_Defender_Structure(Cell const & from);
	void Support_AI(InfantryClass * soldier, int & goal_id);

	// An engineer or a soldier without a weapon that does damage (a medic): it attacks no structure.
	bool Is_Support(InfantryClass const * soldier)
	{
		return(soldier->Class->IsEngineer || soldier->Combat_Damage() <= 0);
	}

	/*
	 * A soldier just placed: it marches on its group's target, or hunts when it cannot attack one.
	 * Leashed, an engineer or a medic does not hunt but goes by Support_AI.
	 */
	void Enter_Soldier(InfantryClass * soldier, int kind, int rank, BuildingClass * target, long long now)
	{
		bool const leashed = Leashed();
		if (target == NULL && leashed) target = Nearest_Defender_Structure(soldier->Center_Coord().As_Cell());
		bool const support = leashed && Is_Support(soldier);
		bool const march = target != NULL && !Is_Support(soldier);
		if (march) {
			soldier->Assign_Target(target);
			soldier->Assign_Mission(MISSION_ATTACK);
		} else {
			soldier->Assign_Mission(support ? MISSION_GUARD : MISSION_HUNT);
		}
		soldier->Commence();
		int const t = Track(soldier, kind, rank, march ? 1 : 0, true, now);
		if (support && t >= 0) {
			if (target != NULL && !soldier->Class->IsEngineer) State.TrackHoldId[t] = target->Fetch_ID();
			Support_AI(soldier, State.TrackHoldId[t]);
		}
		State.Living++;
	}

	// The wall, gate or structure of a player first met on the straight line to the nearest
	// player Construction Yard; the yard itself when nothing stands between. Walls count only
	// for a soldier whose weapon breaks them.
	AbstractClass * Breach_Target(InfantryClass const * soldier, Cell const & from)
	{
		bool const breaks_walls = soldier->Is_Weapon_Equipped() && soldier->PrimaryWeapon->Is_Wall_Destroyer();
		BuildingClass * yard = NULL;
		int best = -1;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength <= 0) continue;
			if (!building->Class->IsConstructionYard || !Is_Player(building->House)) continue;
			int const d = from.Distance_To(building->Center_Coord().As_Cell());
			if (best < 0 || d < best) {
				best = d;
				yard = building;
			}
		}
		if (yard == NULL) return(NULL);
		Cell const to = yard->Center_Coord().As_Cell();
		int x = from.X;
		int y = from.Y;
		for (int step = 0; step < Map.Table_Side() && (x != to.X || y != to.Y); step++) {
			int const ax = std::abs(to.X - x);
			int const ay = std::abs(to.Y - y);
			int const sx = Sign(to.X - x);
			int const sy = Sign(to.Y - y);
			if (2 * ax >= ay) x += sx;
			if (2 * ay >= ax) y += sy;
			CellClass & cell = Map[Cell(x, y)];
			BuildingClass * building = cell.Cell_Building();
			if (building != NULL && building->IsActive && !building->IsInLimbo && building->Strength > 0 && Is_Player(building->House)) {
				return(building);
			}
			if (breaks_walls && cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall) {
				return(&cell);
			}
		}
		return(yard);
	}

	bool Inside_By(Cell const & cell, int cells)
	{
		return(Map.In_Local_Radar(Cell(cell.X - cells, cell.Y)) && Map.In_Local_Radar(Cell(cell.X + cells, cell.Y))
			&& Map.In_Local_Radar(Cell(cell.X, cell.Y - cells)) && Map.In_Local_Radar(Cell(cell.X, cell.Y + cells)));
	}

	// The nearest standing player structure to a cell in a straight line, walls aside; NULL when none is.
	BuildingClass * Nearest_Defender_Structure(Cell const & from)
	{
		BuildingClass * best = NULL;
		long long best_d = -1;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength <= 0 || !Is_Player(building->House)) continue;
			if (building->Class->IsWall || building->Class->IsInvisibleInGame) continue;
			Cell const at = building->Center_Coord().As_Cell();
			long long const d = (long long)(at.X - from.X) * (at.X - from.X) + (long long)(at.Y - from.Y) * (at.Y - from.Y);
			if (best_d < 0 || d < best_d) {
				best_d = d;
				best = building;
			}
		}
		return(best);
	}

	// A player unit or structure and its cell, read once per pass.
	struct PlayerObjectType {
		TechnoClass * Object;
		Cell At;
	};

	// Every player unit and structure on the map, in Technos order.
	std::vector<PlayerObjectType> Player_Objects(void)
	{
		std::vector<PlayerObjectType> objects;
		for (int index = 0; index < Technos.Count(); index++) {
			TechnoClass * techno = Technos[index];
			if (techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->Strength > 0 && Is_Player(techno->House)) {
				objects.push_back(PlayerObjectType{techno, techno->Center_Coord().As_Cell()});
			}
		}
		return(objects);
	}

	/*
	 * The best player object within LeashCells of a horde unit, scored by the engine's own target
	 * choice (Evaluate_Object) among those its weapon can hurt; the nearer on a tie. NULL when none is.
	 */
	TechnoClass * Leash_Target(FootClass const * hunter, std::vector<PlayerObjectType> const & objects)
	{
		Cell const from = hunter->Center_Coord().As_Cell();
		int const mask = (1 << RTTI_INFANTRY) | (1 << RTTI_UNIT) | (1 << RTTI_BUILDING) | (1 << RTTI_AIRCRAFT);
		int const range = (Config.LeashCells + 1) * CELL_LEPTON * 3 / 2;
		TechnoClass * best = NULL;
		int best_value = 0;
		int best_cells = 0;
		for (PlayerObjectType const & object : objects) {
			int const cells = HordeWave::Cells_Apart(from.X, from.Y, object.At.X, object.At.Y);
			if (cells > Config.LeashCells) continue;
			TechnoClass * target = object.Object;
			WeaponTypeClass const * weapon = hunter->Get_Class_Weapon_Data(hunter->What_Weapon_Should_I_Use(target))->Weapon;
			if (weapon == NULL || weapon->WarheadPtr == NULL || weapon->Bullet == NULL) continue;
			if (weapon->WarheadPtr->Armor_Modifier(target->Class_Of()->Armor) <= 0) continue;
			if (target->In_Air() ? !weapon->Bullet->IsAntiAircraft : !weapon->Bullet->IsAntiGround) continue;
			int value = 0;
			if (!hunter->Evaluate_Object(THREAT_NORMAL, mask, range, target, value)) continue;
			if (best == NULL || value > best_value || (value == best_value && cells < best_cells)) {
				best = target;
				best_value = value;
				best_cells = cells;
			}
		}
		return(best);
	}

	/*
	 * Once a second, with two or more defending houses (Leashed), for an armed horde soldier or a
	 * vehicle. Off its march (diverted), it goes back to it (Restore_Mission) once its target is gone
	 * or beyond the leash, unless that target shoots at it. On its march with no structure to attack
	 * (none given, destroyed, or a unit beyond the leash in its place), it is sent at the nearest
	 * player structure. On its march, it leaves it for the best player object within the leash;
	 * Override_Mission keeps the march, which the engine restores when that target dies. Returns
	 * whether the unit is off its march.
	 */
	bool Leash_AI(FootClass * hunter, bool diverted, std::vector<PlayerObjectType> const & objects)
	{
		Cell const cell = hunter->Center_Coord().As_Cell();
		auto keeps = [&](TechnoClass const * target) {
			Cell const at = target->Center_Coord().As_Cell();
			return(HordeWave::Keeps_Target(true, HordeWave::Cells_Apart(cell.X, cell.Y, at.X, at.Y), Config.LeashCells,
				target->TarCom == (AbstractClass const *)hunter));
		};
		TechnoClass const * target = hunter->TarCom != NULL ? hunter->TarCom->As_TechnoClass() : NULL;
		if (diverted) {
			if (target != NULL && keeps(target)) return(true);
			hunter->Assign_Target(NULL);
			hunter->Restore_Mission();
			target = hunter->TarCom != NULL ? hunter->TarCom->As_TechnoClass() : NULL;
		}
		bool const stray = target != NULL && target->RTTI != RTTI_BUILDING && !keeps(target);
		if (hunter->TarCom == NULL || stray || hunter->Get_Mission() != MISSION_ATTACK) {
			BuildingClass * structure = Nearest_Defender_Structure(cell);
			if (structure == NULL) return(false);
			hunter->Assign_Destination(NULL);
			hunter->Assign_Target(structure);
			hunter->Assign_Mission(MISSION_ATTACK);
		}
		TechnoClass * pick = Leash_Target(hunter, objects);
		if (pick == NULL || (AbstractClass *)pick == hunter->TarCom) return(false);
		hunter->Override_Mission(MISSION_ATTACK, pick, NULL);
		return(true);
	}

	/*
	 * The structure a leashed engineer or unarmed soldier goes for; NULL when no player has one. An
	 * engineer wants the nearest to itself that it takes and can walk into (zone, the same test as
	 * the hunt's; can_take tells that it is one), then the nearest it takes, then any; everybody else
	 * the nearest. The one it went for before (goal_id) stays while no better kind is to be had.
	 */
	BuildingClass * Support_Goal(InfantryClass const * soldier, int goal_id, bool & can_take)
	{
		Cell const from = soldier->Center_Coord().As_Cell();
		bool const engineer = soldier->Class->IsEngineer;
		MZoneType const mzone = soldier->Class->MZone;
		int const zone = engineer ? Map.Get_Cell_Zone(from, mzone, true) : -1;
		BuildingClass * best = NULL;
		HordeWave::GoalType best_goal;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength <= 0 || !Is_Player(building->House)) continue;
			if (building->Class->IsWall || building->Class->IsInvisibleInGame) continue;
			Cell const at = building->Center_Coord().As_Cell();
			HordeWave::GoalType goal;
			if (engineer && Engineer_Takes(building)) {
				goal.Rank = Map.Get_Cell_Zone(at, mzone, building->IsOnBridge) == zone ? 2 : 1;
			}
			goal.Held = building->Fetch_ID() == goal_id;
			goal.Distance = (long long)(at.X - from.X) * (at.X - from.X) + (long long)(at.Y - from.Y) * (at.Y - from.Y);
			if (best == NULL || HordeWave::Better_Goal(goal, best_goal)) {
				best = building;
				best_goal = goal;
			}
		}
		can_take = best != NULL && best_goal.Rank == 2;
		return(best);
	}

	// The clear cell nearest to a soldier on the innermost ring round a structure that has one, in its
	// own zone when there is any (a soldier outside the visible map may stand in another); CELL_NONE when none is.
	Cell March_Stop(InfantryClass const * soldier, Cell const & goal)
	{
		Cell const from = soldier->Center_Coord().As_Cell();
		int const zone = Map.Get_Cell_Zone(from, soldier->Class->MZone, true);
		Cell any = CELL_NONE;
		for (int ring = MARCH_STOP_MIN; ring <= MARCH_STOP_MAX; ring++) {
			Cell best = CELL_NONE;
			Cell other = CELL_NONE;
			long long best_d = -1;
			long long other_d = -1;
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
					Cell const cell(goal.X + dx, goal.Y + dy);
					if (!Map.In_Local_Radar(cell) || Map[cell].Cell_Building() != NULL || !Map[cell].Is_Clear_To_Move(soldier->Class->Speed, true, true)) continue;
					long long const d = (long long)(cell.X - from.X) * (cell.X - from.X) + (long long)(cell.Y - from.Y) * (cell.Y - from.Y);
					bool const same = Map.Get_Cell_Zone(cell, soldier->Class->MZone, true) == zone;
					Cell & pick = same ? best : other;
					long long & pick_d = same ? best_d : other_d;
					if (pick_d < 0 || d < pick_d) {
						pick_d = d;
						pick = cell;
					}
				}
			}
			if (best_d >= 0) return(best);
			if (any == CELL_NONE) any = other;
		}
		return(any);
	}

	// Whether a horde medic may treat an object: a wounded soldier of the horde on the ground.
	bool Wounded(InfantryClass const * medic, InfantryClass const * patient)
	{
		return(patient != medic && patient->House == medic->House && patient->IsActive && !patient->IsInLimbo && patient->Strength > 0
			&& patient->HealthRatio < Rule->ConditionGreen && !patient->In_Air() && medic->Can_Heal_Target(patient));
	}

	// The nearest wounded horde soldier within LeashCells of a medic that the engine lets it treat; NULL when none is.
	InfantryClass * Leash_Patient(InfantryClass const * medic)
	{
		Cell const from = medic->Center_Coord().As_Cell();
		int const zone = Map.Get_Cell_Zone(from, medic->Class->MZone, true);
		InfantryClass * best = NULL;
		int best_cells = 0;
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * patient = Infantry[index];
			if (patient == NULL || !Wounded(medic, patient)) continue;
			Cell const at = patient->Center_Coord().As_Cell();
			int const cells = HordeWave::Cells_Apart(from.X, from.Y, at.X, at.Y);
			if (cells > Config.LeashCells || (best != NULL && cells >= best_cells)) continue;
			int value = 0;
			if (!medic->Evaluate_Object(ThreatType(THREAT_INFANTRY | THREAT_ALLIES), 1 << RTTI_INFANTRY, -1, patient, value, zone)) continue;
			best = patient;
			best_cells = cells;
		}
		return(best);
	}

	/*
	 * Once a second, with two or more defending houses (Leashed), for an engineer or an unarmed horde
	 * soldier, in place of the hunt over the whole map. A medic treats a wounded horde soldier within
	 * LeashCells. Otherwise an engineer sets out to take the nearest structure it can (Support_Goal);
	 * a medic, or an engineer that can get into none, marches on its group's structure, or the nearest
	 * one once that is gone, and halts short of it. goal_id holds the structure by object ID.
	 */
	void Support_AI(InfantryClass * soldier, int & goal_id)
	{
		Cell const cell = soldier->Center_Coord().As_Cell();
		if (soldier->Combat_Damage() < 0) {
			InfantryClass const * treated = soldier->TarCom != NULL ? ((AbstractClass *)soldier->TarCom)->As_InfantryClass() : NULL;
			if (treated != NULL && Wounded(soldier, treated) && soldier->Get_Mission() == MISSION_ATTACK) {
				Cell const at = treated->Center_Coord().As_Cell();
				if (HordeWave::Cells_Apart(cell.X, cell.Y, at.X, at.Y) <= Config.LeashCells) return;
			}
			InfantryClass * patient = Leash_Patient(soldier);
			if (patient != NULL) {
				soldier->Assign_Destination(NULL);
				soldier->Assign_Target(patient);
				soldier->Assign_Mission(MISSION_ATTACK);
				return;
			}
		}

		bool can_take = false;
		BuildingClass * goal = Support_Goal(soldier, goal_id, can_take);
		if (goal == NULL) return;
		bool const same = goal->Fetch_ID() == goal_id;
		goal_id = goal->Fetch_ID();
		MissionType const mission = soldier->Get_Mission();
		if (can_take) {
			if (mission == MISSION_CAPTURE && soldier->TarCom == (AbstractClass *)goal && soldier->NavCom == (AbstractClass *)goal) return;
			soldier->Assign_Target(goal);
			soldier->Assign_Destination(goal);
			soldier->Assign_Mission(MISSION_CAPTURE);
			return;
		}
		if (soldier->TarCom != NULL) soldier->Assign_Target(NULL);
		if (same && mission == MISSION_MOVE && soldier->NavCom != NULL) return;
		Cell const to = goal->Center_Coord().As_Cell();
		if (HordeWave::Cells_Apart(cell.X, cell.Y, to.X, to.Y) > MARCH_STOP_MAX) {
			Cell const stop = March_Stop(soldier, to);
			if (stop != CELL_NONE) {
				soldier->Assign_Mission(MISSION_MOVE);
				soldier->Assign_Destination(&Map[stop]);
				return;
			}
		}
		if (mission != MISSION_GUARD && mission != MISSION_GUARD_AREA) soldier->Assign_Mission(MISSION_GUARD);
	}

	/*
	 * Whether a leashed medic is at work, in range of a wounded soldier who fights: its stuck clock
	 * starts again. That soldier has a stuck clock of his own, so this too comes to an end; two medics
	 * treating each other do not count.
	 */
	bool Treats(InfantryClass const * soldier)
	{
		InfantryClass const * patient = soldier->TarCom != NULL ? ((AbstractClass *)soldier->TarCom)->As_InfantryClass() : NULL;
		return(soldier->Combat_Damage() < 0 && patient != NULL && Wounded(soldier, patient) && !Is_Support(patient));
	}

	// What keeps a leashed engineer or unarmed soldier whose group still has armed soldiers (HordeWave::Group_Keeps).
	HordeWave::GroupKeepType Group_Keeps(InfantryClass const * soldier, int goal_id)
	{
		bool can_take = false;
		BuildingClass const * goal = Support_Goal(soldier, goal_id, can_take);
		Cell const cell = soldier->Center_Coord().As_Cell();
		Cell const at = goal != NULL ? goal->Center_Coord().As_Cell() : cell;
		bool const there = goal != NULL && HordeWave::Cells_Apart(cell.X, cell.Y, at.X, at.Y) <= MARCH_STOP_MAX;
		return(HordeWave::Group_Keeps(true, can_take, there));
	}

	/*
	 * Leashed, a tracked unit in range of its target: whether its stuck clock starts again (another
	 * target, or the one held weaker than at the last sample), noting the target and its strength
	 * when it does. A unit keeps a target inside the leash for good, so one it does not weaken
	 * (repairs keep up) is no progress: the stuck rule sends it on and, stuck again, removes it, so
	 * a level always ends. Reaching a target does not clear the strikes here, or two repaired
	 * structures could trade a unit for ever.
	 */
	bool Hold(FootClass const * unit, int & held_id, int & held_hp)
	{
		TechnoClass const * target = unit->TarCom->As_TechnoClass();
		if (target == NULL) return(true);
		if (!HordeWave::Hold_Renews(held_id, held_hp, target->Fetch_ID(), target->Strength)) return(false);
		held_id = target->Fetch_ID();
		held_hp = target->Strength;
		return(true);
	}

	/*
	 * Once a second during a level (plan sections 9 and 10), in the order soldiers were first
	 * seen: drops the dead, ends spawn shields, turns marchers near a player object to hunting,
	 * sends soldiers idle for NoTargetSeconds at the wall or structure towards the nearest yard.
	 * A soldier that has moved fewer than StuckCells in StuckSeconds while out of reach of its
	 * target (leashed: or in reach of one it does not weaken, Hold) is sent again by another
	 * route: at the nearest player structure it can walk to, or, when it can walk to none, back to
	 * the queue to come by air or at an open segment within the level's allowances. Stuck again,
	 * or past the allowances, it is removed, so a level always ends. Leashed, an engineer's clock
	 * runs whenever it stands still and a second stall in its life removes it, so two structures it
	 * cannot get into do not trade it for ever; a medic's runs whenever it stands and treats nobody
	 * who fights (Treats). While an armed soldier of its group (Make_Soldier) lives, a medic, or an
	 * engineer with nothing to take, is not removed, and its clock runs only until it is sent on once
	 * when it stands short of the structure it marches on (Group_Keeps); the armed soldiers' own
	 * clocks bring that to an end.
	 */
	void Track_AI(HouseClass * horde, long long now)
	{
		std::vector<InfantryClass *> found(MAX_TRACKED, nullptr);
		// Slots by object ID, so finding each living soldier's slot does not walk the whole table.
		std::vector<std::pair<int, int>> slots;
		slots.reserve(State.TrackedCount);
		for (int t = 0; t < State.TrackedCount; t++) {
			slots.emplace_back(State.TrackId[t], t);
		}
		std::sort(slots.begin(), slots.end());
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * soldier = Infantry[index];
			if (soldier == NULL || soldier->House != horde || !soldier->IsActive || soldier->IsInLimbo || soldier->Strength <= 0) continue;
			auto const slot = std::lower_bound(slots.begin(), slots.end(), std::make_pair(soldier->Fetch_ID(), -1));
			int t = (slot != slots.end() && slot->first == soldier->Fetch_ID()) ? slot->second : -1;
			if (t < 0) {
				int kind = -1;
				for (int k = 0; k < State.KindCount; k++) {
					if (State.KindType[k] == soldier->Class->HeapID) kind = k;
				}
				int const rank = soldier->Veterancy.Is_Elite() ? 2 : (soldier->Veterancy.Is_Veteran() ? 1 : 0);
				t = Track(soldier, kind, rank, 0, true, now);
				if (t < 0) continue;
			}
			found[t] = soldier;
		}

		std::vector<Cell> spots;
		bool spots_made = false;
		bool const leashed = Leashed();
		std::vector<PlayerObjectType> objects;
		std::vector<int> fighting;	// The groups with an armed soldier left.
		if (leashed) {
			objects = Player_Objects();
			for (int t = 0; t < State.TrackedCount; t++) {
				if (found[t] != NULL && !Is_Support(found[t])) fighting.push_back(found[t]->Group);
			}
			std::sort(fighting.begin(), fighting.end());
		}
		std::vector<unsigned char> reach;
		bool reach_made = false;
		bool grid_fresh = false;
		int searches = 0;
		int rerouted = 0;
		int resent = 0;
		int removed = 0;
		for (int t = 0; t < State.TrackedCount; t++) {
			InfantryClass * soldier = found[t];
			if (soldier == NULL) continue;
			Cell const cell = soldier->Center_Coord().As_Cell();

			if (State.TrackShield[t] && (now - State.TrackEnteredMs[t] >= Config.ShieldMs || Inside_By(cell, Config.ShieldCells))) {
				State.TrackShield[t] = 0;
			}

			bool const in_range = soldier->TarCom != NULL && soldier->In_Range(soldier->TarCom);
			bool const support = leashed && Is_Support(soldier);
			HordeWave::GroupKeepType const keeps = support && std::binary_search(fighting.begin(), fighting.end(), soldier->Group)
				? Group_Keeps(soldier, State.TrackHoldId[t]) : HordeWave::GROUP_KEEPS_NOT;
			if (in_range && (!leashed || (support ? Treats(soldier) : Hold(soldier, State.TrackHoldId[t], State.TrackHoldHp[t])))) {
				State.TrackSampleX[t] = cell.X;
				State.TrackSampleY[t] = cell.Y;
				State.TrackSampleMs[t] = now;
				if (!leashed) State.TrackStrikes[t] = 0;
			} else if (HordeWave::Group_Restarts(keeps, State.TrackStrikes[t])) {
				State.TrackSampleX[t] = cell.X;
				State.TrackSampleY[t] = cell.Y;
				State.TrackSampleMs[t] = now;
				if (keeps == HordeWave::GROUP_KEEPS_THERE) State.TrackStrikes[t] = 0;
			} else if (now - State.TrackSampleMs[t] >= Config.StuckMs) {
				int const moved = std::max(std::abs(cell.X - State.TrackSampleX[t]), std::abs(cell.Y - State.TrackSampleY[t]));
				int const kind = State.TrackKind[t];
				bool deferred = false;
				if (moved >= Config.StuckCells) {
					if (!support || !soldier->Class->IsEngineer) State.TrackStrikes[t] = 0;
				} else if (State.TrackStrikes[t] == 0 && searches >= MAX_REROUTES) {
					deferred = true;	// Looked at in the next pass.
				} else {
					BuildingClass * target = NULL;
					if (State.TrackStrikes[t] == 0) {
						DropSpikes::GridType const & grid = Speed_Grid(SPEED_FOOT, !grid_fresh);
						grid_fresh = true;
						searches++;
						target = Nearest_Structure(grid, cell, support && soldier->Class->IsEngineer, support ? State.TrackHoldId[t] : 0);
					}
					bool const armed = soldier->Combat_Damage() > 0;
					bool const known = kind >= 0 && kind < State.KindCount;
					bool const resend = armed && known && (State.Airlifted < State.LevelTotal || State.Requeued < State.LevelTotal);
					HordeWave::StuckStepType const step = HordeWave::Stuck_Step(State.TrackStrikes[t], target != NULL, resend);
					if (step == HordeWave::STUCK_REROUTE) {
						State.TrackStrikes[t] = 1;
						soldier->Assign_Destination(NULL);
						if (armed && !soldier->Class->IsEngineer) {
							soldier->Override_Mission(MISSION_ATTACK, target, NULL);
							State.TrackOrder[t] = 1;
						} else if (support) {
							State.TrackHoldId[t] = target->Fetch_ID();	// Support_AI below sends it there.
							State.TrackOrder[t] = 0;
						} else {
							soldier->Assign_Mission(MISSION_HUNT);
							State.TrackOrder[t] = 0;
						}
						rerouted++;
					} else if (keeps != HordeWave::GROUP_KEEPS_NOT) {
						State.TrackStrikes[t] = 1;	// It can walk to no structure: it waits where it stands.
					} else {
						/*
						 * Sent again: one cut off from every base (a bridge fell) comes by air, within its
						 * own allowance, else from an open segment, within the level's allowance.
						 */
						int const air = (step == HordeWave::STUCK_RESEND && State.Airlifted < State.LevelTotal) ? Stranded_Base(cell, reach, reach_made) : -1;
						if (air >= 0) {
							State.Airlifted++;
							State.Queue[kind]++;
							if (State.TrackRank[t] == 2) State.ElitesLeft++;
							if (State.TrackRank[t] == 1) State.VeteransLeft++;
							if (Flies(State.KindType[kind])) {
								State.AirFly[air]++;
							} else {
								State.AirShip[air]++;
							}
							resent++;
						} else if (step == HordeWave::STUCK_RESEND && State.Requeued < State.LevelTotal) {
							State.Requeued++;
							State.Queue[kind]++;
							if (State.TrackRank[t] == 2) State.ElitesLeft++;
							if (State.TrackRank[t] == 1) State.VeteransLeft++;
							resent++;
						} else {
							removed++;
						}
						soldier->Delete_Me();
						found[t] = NULL;
						continue;
					}
				}
				if (!deferred) {
					State.TrackSampleX[t] = cell.X;
					State.TrackSampleY[t] = cell.Y;
					State.TrackSampleMs[t] = now;
				}
			}

			if (support) {
				State.TrackOrder[t] = 0;
				Support_AI(soldier, State.TrackHoldId[t]);
			} else if (leashed && State.TrackOrder[t] != 2) {
				bool const diverted = State.TrackOrder[t] == 3 && soldier->Has_Suspended_Mission();
				State.TrackOrder[t] = Leash_AI(soldier, diverted, objects) ? 3 : 1;
			} else if (State.TrackOrder[t] == 1) {
				bool close_by = false;
				if (soldier->TarCom != NULL) {
					if (!spots_made) {
						spots_made = true;
						for (int index = 0; index < Technos.Count(); index++) {
							TechnoClass const * techno = Technos[index];
							if (techno != NULL && techno->IsActive && !techno->IsInLimbo && Is_Player(techno->House)) {
								spots.push_back(techno->Center_Coord().As_Cell());
							}
						}
					}
					for (Cell const & spot : spots) {
						if (std::abs(spot.X - cell.X) <= Config.TargetSwitchCells && std::abs(spot.Y - cell.Y) <= Config.TargetSwitchCells) {
							close_by = true;
							break;
						}
					}
				}
				if (soldier->TarCom == NULL || close_by) {
					State.TrackOrder[t] = 0;
					soldier->Assign_Mission(MISSION_HUNT);
				}
			} else if (State.TrackOrder[t] == 2 && soldier->TarCom == NULL) {
				State.TrackOrder[t] = 0;
			}

			bool const idle = soldier->TarCom == NULL && soldier->NavCom == NULL && !soldier->Locomotion->Is_Moving();
			if (!idle) {
				State.TrackIdleMs[t] = -1;
			} else if (State.TrackIdleMs[t] < 0) {
				State.TrackIdleMs[t] = now;
			} else if (now - State.TrackIdleMs[t] >= Config.NoTargetMs) {
				State.TrackIdleMs[t] = -1;
				AbstractClass * breach = !support && soldier->Combat_Damage() > 0 ? Breach_Target(soldier, cell) : NULL;
				if (breach != NULL) {
					soldier->Override_Mission(MISSION_ATTACK, breach, NULL);
					State.TrackOrder[t] = 2;
				}
			}
		}

		int kept = 0;
		for (int t = 0; t < State.TrackedCount; t++) {
			if (found[t] == NULL) continue;
			if (kept != t) Move_Slot(t, kept);
			kept++;
		}
		State.TrackedCount = kept;
		State.Living = kept;
		if (rerouted + resent + removed > 0) {
			DebugString("Horde Defence: stuck soldiers: %d sent at a structure, %d sent again, %d removed\n", rerouted, resent, removed);
		}
	}

	// Puts a soldier on the map at or near the entry cell, outside the playable area where it can.
	bool Place_Soldier(ObjectClass * soldier, Cell const & entry)
	{
		for (int radius = 0; radius <= 2; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != radius) continue;
					Cell const cell(entry.X + dx, entry.Y + dy);
					if (!Map.In_Radar(cell)) continue;
					ScenarioInit++;
					bool const placed = soldier->Unlimbo(Map[cell].Cell_Coord(), DIR_N);
					ScenarioInit--;
					if (placed) return(true);
				}
			}
		}
		return(false);
	}

	// Which soldiers of the queue a draw may take.
	enum HordePoolType {
		POOL_LAND,		// The open segments: flyers only while more are queued than the air shares hold back.
		POOL_SHIP,		// A dropship: no flyers while others are left.
		POOL_FLY		// An air-only base's flyers.
	};

	// A kind drawn from the queue for the pool, weighted by what is left; -1 when it is empty.
	int Draw_Kind(int pool)
	{
		int weight[MAX_KINDS] = {};
		int total = 0;
		bool const spare_flyers = Flyers_Queued() > Air_Reserved(true);
		for (int k = 0; k < State.KindCount; k++) {
			bool const flies = Flies(State.KindType[k]);
			bool const take = pool == POOL_FLY ? flies : (pool == POOL_SHIP ? !flies : (!flies || spare_flyers));
			weight[k] = take ? State.Queue[k] : 0;
			total += weight[k];
		}
		if (total <= 0) {
			for (int k = 0; k < State.KindCount; k++) {
				weight[k] = State.Queue[k];
				total += weight[k];
			}
		}
		if (total <= 0) return(-1);
		int pick = Random_Pick(0, total - 1);
		int kind = 0;
		while (kind < State.KindCount && pick >= weight[kind]) {
			pick -= weight[kind];
			kind++;
		}
		return(kind < State.KindCount ? kind : -1);
	}

	/*
	 * One soldier of the queue, created and not placed: kind and veterancy drawn from what is
	 * left, so a level's order is a shuffle of its mix. It leaves the queue even when it cannot
	 * be created, so a level always ends. group is -1 for the first soldier of a group and names the
	 * group after that: leashed, each carries it as its team number, which the horde has no other use for.
	 */
	InfantryClass * Make_Soldier(HouseClass * horde, int pool, int & kind, int & rank, int & group)
	{
		int const left = Queued();
		if (left <= 0) return(NULL);
		kind = Draw_Kind(pool);
		if (kind < 0) return(NULL);
		State.Queue[kind]--;

		int const roll = Random_Pick(0, left - 1);
		bool const elite = roll < State.ElitesLeft;
		bool const veteran = !elite && roll < State.ElitesLeft + State.VeteransLeft;
		if (elite) State.ElitesLeft--;
		if (veteran) State.VeteransLeft--;
		rank = elite ? 2 : (veteran ? 1 : 0);

		InfantryType const type = (InfantryType)State.KindType[kind];
		if (type < 0 || type >= InfantryTypes.Count()) return(NULL);
		InfantryClass * soldier = (InfantryClass *)InfantryTypes[type]->Create_One_Of(horde);
		if (soldier == NULL) return(NULL);
		if (elite) soldier->Veterancy.Set_Elite(true);
		if (veteran) soldier->Veterancy.Set_Veteran(true);
		soldier->IsTeamRecruitable = false;
		soldier->IsAutocreateRecruitable = false;
		if (group < 0) group = soldier->Fetch_ID();
		if (Leashed()) soldier->Group = group;
		return(soldier);
	}

	// One soldier of the queue put on the map at the entry. One that cannot be placed is dropped.
	void Spawn_One(HouseClass * horde, Cell const & entry, BuildingClass * target, long long now, int pool, int & group)
	{
		int kind = -1;
		int rank = 0;
		InfantryClass * soldier = Make_Soldier(horde, pool, kind, rank, group);
		if (soldier == NULL) return;
		if (!Place_Soldier(soldier, entry)) {
			delete soldier;
			return;
		}
		Enter_Soldier(soldier, kind, rank, target, now);
	}

	int Difficulty_Index(void)
	{
		return(std::clamp(State.Difficulty, 0, HordeWave::DIFFICULTY_COUNT - 1));
	}

	int Soldier_Cap(void)
	{
		return(HordeWave::Scaled_Living_Cap(State.PlayersTenths, Config.LivingCap, Config.LivingCapPerPlayer, Config.LivingCapMax,
			Config.Difficulty.LivingCapPct[Difficulty_Index()], MAX_TRACKED));
	}

	// A group's size, GroupMin to GroupMax scaled by the difficulty; draws one synchronised number.
	int Draw_Group_Size(void)
	{
		int const pct = Config.Difficulty.GroupSizePct[Difficulty_Index()];
		int const lowest = std::clamp(HordeWave::Scale_Pct(Config.GroupMin, pct), 1, 64);
		int const highest = std::clamp(HordeWave::Scale_Pct(Config.GroupMax, pct), lowest, 64);
		return(HordeWave::Group_Size(lowest, highest, Random_Pick(0, highest - lowest)));
	}

	// Every GroupSeconds each open entry lets in a group of GroupMin to GroupMax, while fewer than
	// the living cap are on the map; the rest wait in the queue. The difficulty scales all three.
	void Spawn_AI(HouseClass * horde, long long now)
	{
		if (Land_Left() <= 0 || now < State.NextGroupMs) return;
		if (State.EntryCount <= 0) {
			Find_Entries();
		}
		if (State.EntryCount <= 0) {
			// No base on foot: what the segments would bring goes to an air share, else nobody enters.
			for (int h = 0; h < MAX_HOUSES; h++) {
				if (State.AirShip[h] + State.AirFly[h] <= 0) continue;
				int & share = State.Access[h] == ACCESS_AIR_FLYERS ? State.AirFly[h] : State.AirShip[h];
				share += Land_Left();
				return;
			}
			std::fill(std::begin(State.Queue), std::end(State.Queue), 0);
			return;
		}
		int const cap = Soldier_Cap();
		for (int at = 0; at < State.EntryCount; at++) {
			Cell const entry(State.EntryX[at], State.EntryY[at]);
			int const size = Draw_Group_Size();
			BuildingClass * target = NULL;
			int group = -1;
			for (int n = 0; n < size && Land_Left() > 0 && State.Living < cap; n++) {
				if (n == 0) target = Group_Target(entry);
				Spawn_One(horde, entry, target, now, POOL_LAND, group);
			}
		}
		State.NextGroupMs = now + HordeWave::Group_Ms(Config.GroupMs, Config.Difficulty.GroupTimePct[Difficulty_Index()]);
	}

	/*
	 * Makes the queue hold at least need flyers, adding the ruleset's first flying type when the
	 * level has none and moving soldiers over from the largest kinds other than wall breakers.
	 * Returns the flyers queued.
	 */
	int Ensure_Flyers(int need)
	{
		bool target[MAX_KINDS] = {};
		bool source[MAX_KINDS] = {};
		bool any = false;
		for (int k = 0; k < State.KindCount; k++) {
			target[k] = Flies(State.KindType[k]);
			any = any || target[k];
		}
		if (!any) {
			int const flyer = Ruleset_Flyer();
			if (need <= 0 || flyer < 0 || State.KindCount >= MAX_KINDS) return(0);
			State.KindType[State.KindCount] = flyer;
			State.Queue[State.KindCount] = 0;
			target[State.KindCount] = true;
			State.KindCount++;
		}
		for (int k = 0; k < State.KindCount; k++) {
			source[k] = !target[k] && InfantryTypes[State.KindType[k]]->MZone != MZONE_INFANTRY_DESTROYER;
		}
		return(HordeWave::Shift_To(State.Queue, target, source, State.KindCount, need));
	}

	// Takes soldiers out of the queue that cannot come at all.
	void Discard(int count, int pool)
	{
		for (int n = 0; n < count; n++) {
			int const kind = Draw_Kind(pool);
			if (kind < 0) break;
			State.Queue[kind]--;
		}
		int const left = Queued();
		State.ElitesLeft = std::min(State.ElitesLeft, left);
		State.VeteransLeft = std::min(State.VeteransLeft, left - State.ElitesLeft);
	}

	BuildingClass * Yard_Of(HouseClass const * house)
	{
		BuildingClass * any = NULL;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building == NULL || building->House != house || !building->IsActive || building->IsInLimbo || building->Strength <= 0) continue;
			if (building->Class->IsConstructionYard) return(building);
			if (any == NULL) any = building;
		}
		return(any);
	}

	/*
	 * At a level start, splits the level evenly over the attacked bases (largest remainder, house
	 * order) and sets each air-only base's part aside: by dropship, with AirFlyerPercent of it as
	 * flyers once the level carries a flying type, or all as flyers when no ship can land.
	 */
	void Plan_Air(long long now)
	{
		std::fill(std::begin(State.AirShip), std::end(State.AirShip), 0);
		std::fill(std::begin(State.AirFly), std::end(State.AirFly), 0);
		State.Airlifted = 0;
		int bases[MAX_HOUSES] = {};
		int ones[MAX_HOUSES] = {};
		int share[MAX_HOUSES] = {};
		int count = 0;
		bool any_air = false;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || house->HeapID >= MAX_HOUSES || State.Access[house->HeapID] == ACCESS_ALONE) continue;
			any_air = any_air || Is_Air(State.Access[house->HeapID]);
			bases[count] = house->HeapID;
			ones[count] = 1;
			count++;
		}
		if (!any_air || Queued() <= 0) return;
		HordeWave::Mix(Queued(), ones, count, share);
		bool band_flies = false;
		for (int k = 0; k < State.KindCount; k++) {
			band_flies = band_flies || (Flies(State.KindType[k]) && State.Queue[k] > 0);
		}
		int want = 0;
		for (int at = 0; at < count; at++) {
			int const h = bases[at];
			if (!Is_Air(State.Access[h])) continue;
			int const fly = HordeWave::Air_Flyers(share[at], Config.AirFlyerPct, band_flies, State.Access[h] == ACCESS_AIR);
			State.AirFly[h] = fly;
			State.AirShip[h] = share[at] - fly;
			State.AirDueMs[h] = now;
			want += fly;
		}
		// Too few flyers to be had: the rest come by ship where one can land, else on foot.
		int missing = want - Ensure_Flyers(want);
		for (int at = count - 1; at >= 0 && missing > 0; at--) {
			int const h = bases[at];
			int const take = std::min(missing, State.AirFly[h]);
			State.AirFly[h] -= take;
			if (State.Access[h] == ACCESS_AIR) State.AirShip[h] += take;
			missing -= take;
		}
		DebugString("Horde Defence: %d of %d soldiers set aside to come by air\n", Air_Reserved(false), Queued());
	}

	/*
	 * Every DropSeconds each base with an air share left gets a dropship of DropGroup soldiers onto
	 * a clear cell DropMinCells to DropMaxCells from it, and a group of flyers from the map edge
	 * nearest it, while fewer than the living cap are on the map. A share that cannot come by ship
	 * comes as flyers, and one that cannot come at all leaves the queue, so a level always ends.
	 */
	void Air_AI(HouseClass * horde, long long now)
	{
		int const cap = Soldier_Cap();
		AircraftTypeClass const * ship_type = Drop_Ship_Type();
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (house == NULL || house->HeapID < 0 || house->HeapID >= MAX_HOUSES) continue;
			int const h = house->HeapID;
			if (State.AirShip[h] + State.AirFly[h] <= 0 || now < State.AirDueMs[h]) continue;
			if (!Is_Player(house)) {
				// The share goes back to the open segments.
				State.AirShip[h] = 0;
				State.AirFly[h] = 0;
				continue;
			}
			if (State.Living >= cap) continue;
			State.AirDueMs[h] = now + Config.DropMs;

			int const short_fly = Air_Reserved(true) - Flyers_Queued();
			if (State.AirFly[h] > 0 && short_fly > 0 && Ensure_Flyers(Air_Reserved(true)) < Air_Reserved(true)) {
				int const take = std::min(State.AirFly[h], short_fly);
				State.AirFly[h] -= take;
				State.AirShip[h] += take;
			}

			if (State.AirShip[h] > 0) {
				std::vector<Cell> const cells = ship_type != NULL ? Landing_Cells(house) : std::vector<Cell>();
				if (cells.empty()) {
					int const need = Air_Reserved(true) + State.AirShip[h];
					if (Ensure_Flyers(need) >= need) {
						State.AirFly[h] += State.AirShip[h];
					} else {
						Discard(State.AirShip[h], POOL_SHIP);
					}
					State.AirShip[h] = 0;
				} else {
					Cell const landing = cells[Random_Pick(0, (int)cells.size() - 1)];
					int const size = std::min({State.AirShip[h], Config.DropGroup, cap - State.Living});
					FootClass * cargo[40] = {};
					int loaded = 0;
					int group = -1;
					for (int n = 0; n < size; n++) {
						int kind = -1;
						int rank = 0;
						State.AirShip[h]--;
						InfantryClass * soldier = Make_Soldier(horde, POOL_SHIP, kind, rank, group);
						if (soldier != NULL) cargo[loaded++] = soldier;
					}
					if (loaded > 0 && GameModes::Launch_Loaned_Dropship(horde, ship_type, cargo, loaded, landing)) {
						State.Living += loaded;
					} else {
						for (int n = 0; n < loaded; n++) {
							delete cargo[n];
						}
					}
				}
			}

			if (State.AirFly[h] > 0 && State.Living < cap) {
				Cell const entry = Fly_Entry(house);
				if (entry == CELL_NONE) {
					Discard(State.AirFly[h], POOL_FLY);
					State.AirFly[h] = 0;
					continue;
				}
				BuildingClass * target = Yard_Of(house);
				int const size = Draw_Group_Size();
				int group = -1;
				for (int n = 0; n < size && State.AirFly[h] > 0 && State.Living < cap; n++) {
					State.AirFly[h]--;
					Spawn_One(horde, entry, target, now, POOL_FLY, group);
				}
			}
		}
	}

	// Idle horde soldiers go back to hunting; leashed, nobody hunts and Track_AI sends each on.
	void Hunt_AI(HouseClass * horde)
	{
		if (Leashed()) return;
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * soldier = Infantry[index];
			if (soldier == NULL || soldier->House != horde || !soldier->IsActive || soldier->IsInLimbo || soldier->Strength <= 0) continue;
			MissionType const mission = soldier->Get_Mission();
			bool const standing = mission == MISSION_MOVE && soldier->NavCom == NULL && !soldier->Locomotion->Is_Moving();
			if (standing || (mission != MISSION_HUNT && mission != MISSION_ATTACK && mission != MISSION_MOVE && mission != MISSION_CAPTURE && mission != MISSION_SABOTAGE)) {
				soldier->Assign_Mission(MISSION_HUNT);
			}
		}
	}

	int Difficulty_Pct(void)
	{
		return(Config.DifficultyPct[std::clamp(State.Difficulty, 0, HordeWave::DIFFICULTY_COUNT - 1)]);
	}

	// The band of a vehicle or air table that a level plays, and how many band levels past the
	// table's first band the level is; NULL (steps -1) before the first band. A harder difficulty
	// reads the tables EarlyBands band levels ahead.
	HordeBandType const * Table_Band(HordeBandType const * bands, int count, int level, int & steps)
	{
		steps = -1;
		if (count <= 0) return(NULL);
		int const band_level = HordeWave::Early_Band_Level(HordeWave::Band_Level(level, Match_Cap(), DESIGN_CAP),
			Config.Difficulty.EarlyBands[Difficulty_Index()]);
		int starts[MAX_BANDS] = {};
		for (int b = 0; b < count; b++) {
			starts[b] = bands[b].Start;
		}
		int const at = HordeWave::Band_Of(band_level, starts, count);
		if (at < 0) return(NULL);
		steps = band_level - bands[0].Start;
		return(&bands[at]);
	}

	// Vehicles grow by VehicleGrowthPerMille for each level past the first level that has any.
	int Vehicle_Count(int level)
	{
		int steps = -1;
		if (Table_Band(Config.VBands, Config.VBandCount, level, steps) == NULL) return(0);
		if (Config.VehicleGrowthPerMille <= 0) {
			return(HordeWave::Band_Count(steps, Config.VehicleBase, Config.VehiclePerMille, Difficulty_Pct(), State.PlayersTenths, Config.VehiclePlayerScalePct));
		}
		int const first = HordeWave::First_Band_Level(Config.VBands[0].Start, Match_Cap(), DESIGN_CAP, Config.Difficulty.EarlyBands[Difficulty_Index()], level);
		return(HordeWave::Compound_Count(first < 1 ? 0 : level - first, Config.VehicleBase, Config.VehicleGrowthPerMille, Difficulty_Pct(),
			State.PlayersTenths, Config.VehiclePlayerScalePct));
	}

	int Raid_Count(int level)
	{
		int steps = -1;
		if (Table_Band(Config.ABands, Config.ABandCount, level, steps) == NULL) return(0);
		return(HordeWave::Band_Count(steps, Config.AirBase, Config.AirPerMille, Difficulty_Pct(), State.PlayersTenths, Config.AirPlayerScalePct));
	}

	int Vehicles_Queued(void)
	{
		int count = 0;
		for (int kind = 0; kind < State.VKindCount; kind++) {
			count += State.VQueue[kind];
		}
		return(count);
	}

	int Aircraft_Type(char const * name)
	{
		for (int index = 0; index < AircraftTypes.Count(); index++) {
			if (_stricmp(AircraftTypes[index]->Name(), name) == 0) return(index);
		}
		return(-1);
	}

	// Fills the level's vehicle queue and its air raids from their band tables; a type the
	// ruleset lacks is left out.
	void Fill_Vehicles(int level, long long now)
	{
		State.VKindCount = 0;
		State.VehicleTotal = 0;
		std::fill(std::begin(State.VQueue), std::end(State.VQueue), 0);
		int steps = -1;
		HordeBandType const * band = Table_Band(Config.VBands, Config.VBandCount, level, steps);
		if (band != NULL) {
			int shares[MAX_VKINDS] = {};
			for (int k = 0; k < band->Kinds; k++) {
				UnitType const type = UnitTypeClass::From_Name(band->Name[k]);
				if (type == UNIT_NONE) continue;
				int at = 0;
				while (at < State.VKindCount && State.VKindType[at] != (int)type) at++;
				if (at == State.VKindCount) {
					if (State.VKindCount >= MAX_VKINDS) continue;
					State.VKindType[State.VKindCount++] = (int)type;
				}
				shares[at] += band->Share[k];
			}
			State.VehicleTotal = State.VKindCount > 0 ? Vehicle_Count(level) : 0;
			HordeWave::Mix(State.VehicleTotal, shares, State.VKindCount, State.VQueue);
		}
		State.VNextMs = now;

		State.AirKindCount = 0;
		State.RaidsTotal = 0;
		band = Table_Band(Config.ABands, Config.ABandCount, level, steps);
		if (band != NULL) {
			for (int k = 0; k < band->Kinds && State.AirKindCount < MAX_VKINDS; k++) {
				int const type = Aircraft_Type(band->Name[k]);
				if (type < 0) continue;
				State.AirKindType[State.AirKindCount] = type;
				State.AirShare[State.AirKindCount] = band->Share[k];
				State.AirKindCount++;
			}
			State.RaidsTotal = State.AirKindCount > 0 ? Raid_Count(level) : 0;
		}
		State.RaidsLeft = State.RaidsTotal;
		State.RaidNextMs = now + Config.AirDelayMs;
	}

	int Vehicle_Cap(void)
	{
		return(HordeWave::Scaled_Living_Cap(State.PlayersTenths, Config.VehicleLivingCap, Config.VehicleLivingCapPerPlayer, Config.VehicleLivingCapMax,
			Config.Difficulty.LivingCapPct[Difficulty_Index()], MAX_VTRACKED));
	}

	void Track_Vehicle(UnitClass const * vehicle, long long now)
	{
		if (State.VTrackedCount >= MAX_VTRACKED) return;
		int const t = State.VTrackedCount++;
		Cell const cell = vehicle->Center_Coord().As_Cell();
		State.VTrackId[t] = vehicle->Fetch_ID();
		State.VTrackSampleX[t] = cell.X;
		State.VTrackSampleY[t] = cell.Y;
		State.VTrackSampleMs[t] = now;
		State.VTrackStrikes[t] = 0;
		State.VTrackHoldId[t] = 0;
		State.VTrackHoldHp[t] = 0;
	}

	/*
	 * Every VehicleSeconds each open segment lets in one horde vehicle of the level's queue, kind
	 * drawn from what is left, while fewer than the vehicle cap are on the map; it hunts. With no
	 * open segment (every base is reached only by air) the level brings no vehicles.
	 */
	void Vehicle_Spawn_AI(HouseClass * horde, long long now)
	{
		if (Vehicles_Queued() <= 0 || now < State.VNextMs) return;
		State.VNextMs = now + Config.VehicleMs;
		if (State.EntryCount <= 0) {
			std::fill(std::begin(State.VQueue), std::end(State.VQueue), 0);
			return;
		}
		int const cap = Vehicle_Cap();
		for (int at = 0; at < State.EntryCount && Vehicles_Queued() > 0 && State.VLiving < cap; at++) {
			int pick = Random_Pick(0, Vehicles_Queued() - 1);
			int kind = 0;
			while (kind < State.VKindCount && pick >= State.VQueue[kind]) {
				pick -= State.VQueue[kind];
				kind++;
			}
			if (kind >= State.VKindCount) break;
			State.VQueue[kind]--;
			int const type = State.VKindType[kind];
			if (type < 0 || type >= UnitTypes.Count()) continue;
			UnitClass * vehicle = (UnitClass *)UnitTypes[type]->Create_One_Of(horde);
			if (vehicle == NULL) continue;
			vehicle->IsTeamRecruitable = false;
			vehicle->IsAutocreateRecruitable = false;
			PlaceResultType const placed = Place_Vehicle(vehicle, Cell(State.EntryX[at], State.EntryY[at]));
			if (placed != PLACE_DONE) {
				delete vehicle;
				if (placed == PLACE_BUSY) {
					if (HordeWave::Busy_Requeue(State.VBusy, State.VehicleTotal)) {
						State.VBusy++;
						State.VQueue[kind]++;
					} else {
						DebugString("Horde Defence: every border cell for a %s is taken again (%d waits this level); it is dropped\n",
							UnitTypes[type]->Name(), State.VBusy);
					}
					continue;
				}
				DebugString("Horde Defence: no border cell lets a %s in; it is dropped\n", UnitTypes[type]->Name());
				continue;
			}
			BuildingClass * structure = Leashed() ? Nearest_Defender_Structure(vehicle->Center_Coord().As_Cell()) : NULL;
			if (structure != NULL) {
				vehicle->Assign_Target(structure);
				vehicle->Assign_Mission(MISSION_ATTACK);
			} else {
				vehicle->Assign_Mission(MISSION_HUNT);
			}
			vehicle->Commence();
			Track_Vehicle(vehicle, now);
			State.VLiving++;
		}
	}

	/*
	 * Once a second during a level, in the order vehicles were first seen: drops the dead and puts an
	 * idle vehicle back on the hunt. One that has moved fewer than StuckCells in StuckSeconds while
	 * out of reach of its target (leashed: or in reach of one it does not weaken, Hold) is sent
	 * again by another route: at the nearest player structure it can drive to, or, when it can
	 * drive to none, back to the queue to come in again at the map edge (at most the level's
	 * vehicle count of times). Stuck again, it is removed, so a level always ends.
	 */
	void Vehicle_Track_AI(HouseClass * horde, long long now)
	{
		UnitClass * found[MAX_VTRACKED] = {};
		int living = 0;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * vehicle = Units[index];
			if (vehicle == NULL || vehicle->House != horde || !vehicle->IsActive || vehicle->IsInLimbo || vehicle->Strength <= 0) continue;
			living++;
			int t = -1;
			for (int at = 0; at < State.VTrackedCount && t < 0; at++) {
				if (State.VTrackId[at] == vehicle->Fetch_ID()) t = at;
			}
			if (t < 0 && State.VTrackedCount < MAX_VTRACKED) {
				Track_Vehicle(vehicle, now);
				t = State.VTrackedCount - 1;
			}
			if (t >= 0) found[t] = vehicle;
		}
		bool fresh[SPEED_COUNT] = {};
		int searches = 0;
		bool const leashed = Leashed();
		std::vector<PlayerObjectType> objects;
		if (leashed) objects = Player_Objects();
		for (int t = 0; t < State.VTrackedCount; t++) {
			UnitClass * vehicle = found[t];
			if (vehicle == NULL) continue;
			Cell const cell = vehicle->Center_Coord().As_Cell();
			bool const in_range = vehicle->TarCom != NULL && vehicle->In_Range(vehicle->TarCom);
			if (in_range && (!leashed || Hold(vehicle, State.VTrackHoldId[t], State.VTrackHoldHp[t]))) {
				State.VTrackSampleX[t] = cell.X;
				State.VTrackSampleY[t] = cell.Y;
				State.VTrackSampleMs[t] = now;
				if (!leashed) State.VTrackStrikes[t] = 0;
			} else if (now - State.VTrackSampleMs[t] >= Config.StuckMs) {
				int const moved = std::max(std::abs(cell.X - State.VTrackSampleX[t]), std::abs(cell.Y - State.VTrackSampleY[t]));
				if (moved >= Config.StuckCells) {
					State.VTrackStrikes[t] = 0;
				} else if (State.VTrackStrikes[t] == 0 && searches >= MAX_REROUTES) {
					continue;		// Looked at in the next pass.
				} else {
					BuildingClass * target = NULL;
					if (State.VTrackStrikes[t] == 0) {
						SpeedType const speed = Ground_Speed(vehicle->Class);
						DropSpikes::GridType const & grid = Speed_Grid(speed, !fresh[speed]);
						fresh[speed] = true;
						searches++;
						target = Nearest_Structure(grid, cell);
					}
					int kind = -1;
					for (int k = 0; k < State.VKindCount; k++) {
						if (State.VKindType[k] == vehicle->Class->HeapID) kind = k;
					}
					HordeWave::StuckStepType const step = HordeWave::Stuck_Step(State.VTrackStrikes[t], target != NULL,
						kind >= 0 && State.VRequeued < State.VehicleTotal);
					if (step == HordeWave::STUCK_REROUTE) {
						DebugString("Horde Defence: vehicle %d (%s) stuck at %d,%d, sent at house %d's structure\n", vehicle->Fetch_ID(), vehicle->Class->Name(),
							cell.X, cell.Y, target->House->HeapID);
						State.VTrackStrikes[t] = 1;
						vehicle->Assign_Destination(NULL);
						if (leashed) {
							// Leash_AI reads a suspended mission as a vehicle off its march.
							vehicle->Assign_Target(target);
							vehicle->Assign_Mission(MISSION_ATTACK);
						} else {
							vehicle->Override_Mission(MISSION_ATTACK, target, NULL);
						}
					} else {
						if (step == HordeWave::STUCK_RESEND) {
							State.VRequeued++;
							State.VQueue[kind]++;
						}
						DebugString("Horde Defence: vehicle %d (%s) stuck at %d,%d (%s), %s\n", vehicle->Fetch_ID(), vehicle->Class->Name(), cell.X, cell.Y,
							Map.In_Local_Radar(cell) ? "on the map" : "beyond the visible edge", step == HordeWave::STUCK_RESEND ? "sent again from the map edge" : "removed");
						vehicle->Delete_Me();
						found[t] = NULL;
						living--;
						continue;
					}
				}
				State.VTrackSampleX[t] = cell.X;
				State.VTrackSampleY[t] = cell.Y;
				State.VTrackSampleMs[t] = now;
			}
			MissionType const mission = vehicle->Get_Mission();
			if (leashed) {
				Leash_AI(vehicle, vehicle->Has_Suspended_Mission(), objects);
			} else if (mission != MISSION_HUNT && mission != MISSION_ATTACK && mission != MISSION_MOVE) {
				vehicle->Assign_Mission(MISSION_HUNT);
			}
		}
		int kept = 0;
		for (int t = 0; t < State.VTrackedCount; t++) {
			if (found[t] == NULL) continue;
			if (kept != t) {
				State.VTrackId[kept] = State.VTrackId[t];
				State.VTrackSampleX[kept] = State.VTrackSampleX[t];
				State.VTrackSampleY[kept] = State.VTrackSampleY[t];
				State.VTrackSampleMs[kept] = State.VTrackSampleMs[t];
				State.VTrackStrikes[kept] = State.VTrackStrikes[t];
				State.VTrackHoldId[kept] = State.VTrackHoldId[t];
				State.VTrackHoldHp[kept] = State.VTrackHoldHp[t];
			}
			kept++;
		}
		State.VTrackedCount = kept;
		State.VLiving = std::max(0, living);
	}

	// The cell just past the visible border nearest a cell, where a raid comes in.
	Cell Raid_Entry(Cell const & target)
	{
		Cell best = CELL_NONE;
		long long best_d = -1;
		int const length = Border_Length();
		for (int pos = 0; pos < length; pos++) {
			Cell out(0, 0);
			Cell in(0, 0);
			Border_Cells(pos, out, in);
			Cell const cell = Map.In_Radar(out) ? out : in;
			if (!Map.In_Radar(cell)) continue;
			long long const d = (long long)(cell.X - target.X) * (cell.X - target.X) + (long long)(cell.Y - target.Y) * (cell.Y - target.Y);
			if (best_d < 0 || d < best_d) {
				best_d = d;
				best = cell;
			}
		}
		return(best);
	}

	/*
	 * From AirRaidDelaySeconds into a level, every AirRaidSeconds while raids are left: AirRaidGroup
	 * aircraft of a type drawn from the band come in from the border nearest a player structure
	 * drawn at random and attack it. They are loaners: out of ammunition they fly off the map and
	 * are removed. Raids do not count in the level; any still due when it ends are dropped.
	 */
	void Raid_AI(HouseClass * horde, long long now)
	{
		if (State.RaidsLeft <= 0 || State.AirKindCount <= 0 || now < State.RaidNextMs) return;
		State.RaidNextMs = now + Config.AirMs;
		State.RaidsLeft--;
		std::vector<BuildingClass *> targets;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (building != NULL && building->IsActive && !building->IsInLimbo && building->Strength > 0 && Is_Player(building->House)) {
				targets.push_back(building);
			}
		}
		if (targets.empty()) return;
		BuildingClass * target = targets[Random_Pick(0, (int)targets.size() - 1)];
		int total = 0;
		for (int k = 0; k < State.AirKindCount; k++) {
			total += State.AirShare[k];
		}
		if (total <= 0) return;
		int pick = Random_Pick(0, total - 1);
		int kind = 0;
		while (kind < State.AirKindCount - 1 && pick >= State.AirShare[kind]) {
			pick -= State.AirShare[kind];
			kind++;
		}
		int const type = State.AirKindType[kind];
		Cell const entry = Raid_Entry(target->Center_Coord().As_Cell());
		if (type < 0 || type >= AircraftTypes.Count() || entry == CELL_NONE) return;
		for (int n = 0; n < Config.AirGroup; n++) {
			ScenarioInit++;
			AircraftClass * craft = (AircraftClass *)AircraftTypes[type]->Create_One_Of(horde);
			ScenarioInit--;
			if (craft == NULL) break;
			craft->IsALoaner = true;
			craft->IsTeamRecruitable = false;
			craft->IsAutocreateRecruitable = false;
			craft->IdleTimer = Config.AirLeaveTicks;
			ScenarioInit++;
			bool const placed = craft->Unlimbo(Coord(Adjacent_Cell(entry, FacingType(n % FACING_COUNT))), DIR_N);
			ScenarioInit--;
			if (!placed) {
				delete craft;
				continue;
			}
			craft->Assign_Mission(MISSION_ATTACK);
			craft->Assign_Target(target);
			craft->Commence();
		}
		DebugString("Horde Defence: an air raid of %d at house %d, %d raids left\n", Config.AirGroup, target->House->HeapID, State.RaidsLeft);
	}

	/*
	 * Once a second: a raider whose AirRaidLeaveSeconds have run out (it still had ammunition and
	 * found nothing to spend it on) is sent off the map, and one that then hangs in place is removed.
	 */
	void Raid_Leave_AI(HouseClass const * horde)
	{
		AircraftTypeClass const * ship = Drop_Ship_Type();
		for (int index = Aircraft.Count() - 1; index >= 0; index--) {
			AircraftClass * craft = Aircraft[index];
			if (craft == NULL || craft->House != horde || craft->Class == ship || !craft->IsALoaner || !craft->IsActive || craft->IsInLimbo
				|| craft->Strength <= 0 || craft->IdleTimer != 0) continue;
			craft->IdleTimer = TICKS_PER_SECOND * 30;
			if (craft->Get_Mission() != MISSION_RETREAT) {
				craft->Ammo = 0;
				craft->Assign_Target(NULL);
				craft->Assign_Mission(MISSION_RETREAT);
				craft->Commence();
			} else if (craft->NavCom == NULL && !craft->Locomotion->Is_Moving_Now()) {
				craft->Stun();
				craft->Delete_Me();
			}
		}
	}

	// The vote to raise the difficulty: of the human players still in, how many voted this rest.
	void Vote_Counts(int & yes, int & needed)
	{
		yes = 0;
		needed = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || !house->IsHuman) continue;
			needed++;
			if (house->HeapID >= 0 && house->HeapID < 32 && (State.VoteYes & (1u << house->HeapID)) != 0) yes++;
		}
	}

	bool Is_Rest(void)
	{
		return(State.Phase == HORDE_PHASE_REST || State.Phase == HORDE_PHASE_BUILDUP);
	}

	// The local player may vote: a human player still in, between levels, below Brutal. Display and input only.
	bool Can_Local_Vote(void)
	{
		return(PlayerPtr != NULL && ScenarioActive && GameActive && !Debug_Map && !Session.Play && Horde::Is_Active()
			&& Is_Rest() && State.Difficulty < HordeWave::DIFFICULTY_COUNT - 1 && Is_Player(PlayerPtr) && PlayerPtr->IsHuman);
	}

	// Raises the difficulty one step once every human player still in has voted for it this rest.
	void Vote_AI(void)
	{
		if (State.VoteYes == 0 || !Is_Rest()) return;
		int yes = 0;
		int needed = 0;
		Vote_Counts(yes, needed);
		if (!HordeWave::Vote_Passes(yes, needed)) return;
		State.Difficulty = HordeWave::Raised(State.Difficulty);
		State.VoteYes = 0;
		DebugString("Horde Defence: the players voted the difficulty up to %d\n", State.Difficulty);
		char text[128];
		std::snprintf(text, sizeof(text), "Horde Defence: difficulty raised to %s from the next level.", Horde::Difficulty_Name(State.Difficulty));
		Announce(text);
	}

	// Versus: a player still in and not already put out (a house flagged to die stays a player for a while).
	bool Is_Contender(HouseClass const * house)
	{
		return(Is_Player(house) && !house->IsToDie);
	}

	// The first contender, in house order, on the house's team (the house itself or an ally).
	int Team_Leader(HouseClass const * house)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * other = Houses[index];
			if (Is_Contender(other) && (other == house || other->Is_Ally(house))) return(other->HeapID);
		}
		return(house->HeapID);
	}

	// Teams still in, as bits of their leaders' HeapIDs.
	unsigned Teams_In(unsigned * with_yard)
	{
		unsigned in = 0;
		unsigned yard = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Contender(house)) continue;
			int const lead = Team_Leader(house);
			if (lead < 0 || lead >= 32) continue;
			in |= 1u << lead;
			if (with_yard != NULL && Holds_Yard(house)) yard |= 1u << lead;
		}
		if (with_yard != NULL) *with_yard = yard;
		return(in);
	}

	void Players_AI(void);

	// The horde house's armour and firepower for the difficulty, on top of its handicap (as
	// HouseClass::Assign_Handicap sets them outside the campaign). Saved and in the sync check with the house.
	void Apply_Strength(void)
	{
		HouseClass * horde = Horde_House();
		if (horde == NULL || horde->Class == NULL) return;
		int const d = Difficulty_Index();
		horde->ArmorBias = horde->Class->ArmorBias * Rule->Diff[horde->Difficulty].ArmorBias * (Config.Difficulty.StrengthPct[d] / 100.0);
		horde->FirepowerBias = horde->Class->FirepowerBias * Rule->Diff[horde->Difficulty].FirepowerBias * (Config.Difficulty.DamagePct[d] / 100.0);
	}

	// Continuous play: what is left of the earlier levels, taken before the new level fills the queues.
	struct HordeCarryType
	{
		int Kinds = 0;
		int Type[MAX_KINDS] = {};
		int Queue[MAX_KINDS] = {};
		int From[MAX_KINDS] = {};		// The kind's index in the earlier table.
		int Veterans = 0;
		int Elites = 0;
		int VKinds = 0;
		int VType[MAX_VKINDS] = {};
		int VQueue[MAX_VKINDS] = {};
		int Raids = 0;
	};

	// Keeps the kinds still queued or worn by a living soldier, so the table does not fill with spent kinds.
	HordeCarryType Take_Carry(void)
	{
		HordeCarryType carry;
		for (int k = 0; k < State.KindCount; k++) {
			bool used = State.Queue[k] > 0;
			for (int t = 0; t < State.TrackedCount && !used; t++) {
				used = State.TrackKind[t] == k;
			}
			if (!used) continue;
			carry.Type[carry.Kinds] = State.KindType[k];
			carry.Queue[carry.Kinds] = State.Queue[k];
			carry.From[carry.Kinds] = k;
			carry.Kinds++;
		}
		carry.Veterans = State.VeteransLeft;
		carry.Elites = State.ElitesLeft;
		for (int k = 0; k < State.VKindCount; k++) {
			if (State.VQueue[k] <= 0) continue;
			carry.VType[carry.VKinds] = State.VKindType[k];
			carry.VQueue[carry.VKinds] = State.VQueue[k];
			carry.VKinds++;
		}
		carry.Raids = State.RaidsLeft;
		return(carry);
	}

	void Start_Level(int level, long long now)
	{
		bool const carrying = Config.Continuous && State.Phase == HORDE_PHASE_LEVEL;
		HordeCarryType const carry = carrying ? Take_Carry() : HordeCarryType{};
		State.Level = level;
		State.Phase = HORDE_PHASE_LEVEL;
		State.VoteYes = 0;
		State.VRequeued = 0;
		State.VBusy = 0;
		Apply_Strength();
		Players_AI();
		Fill_Queue(level);
		if (carrying) {
			int remap[MAX_KINDS] = {};
			int const carried = HordeWave::Carry_Queue(State.KindType, State.Queue, State.KindCount, MAX_KINDS, carry.Type, carry.Queue, carry.Kinds, remap);
			int index[MAX_KINDS];
			std::fill(std::begin(index), std::end(index), 0);
			for (int k = 0; k < carry.Kinds; k++) {
				index[carry.From[k]] = remap[k];
			}
			for (int t = 0; t < State.TrackedCount; t++) {
				int const k = State.TrackKind[t];
				if (k >= 0 && k < MAX_KINDS) State.TrackKind[t] = index[k];
			}
			State.LevelTotal += carried + State.Living;
			State.VeteransLeft += carry.Veterans;
			State.ElitesLeft += carry.Elites;
		}
		if (State.WarnedLevel != level) {
			Warn(level);
		}
		Plan_Air(now);
		Fill_Vehicles(level, now);
		if (carrying) {
			int remap[MAX_VKINDS] = {};
			int const carried = HordeWave::Carry_Queue(State.VKindType, State.VQueue, State.VKindCount, MAX_VKINDS, carry.VType, carry.VQueue, carry.VKinds, remap);
			State.VehicleTotal += carried + State.VLiving;
			State.RaidsLeft += carry.Raids;
			State.RaidsTotal += carry.Raids;
		}
		if (Config.Continuous) {
			State.PhaseEndMs = now + Config.LevelMs;
		}
		State.NextGroupMs = now;
		DebugString("Horde Defence: level %d of %d, %d soldiers in %d kinds from %d entries, %d vehicles, %d air raids\n", level, Match_Cap(),
			State.LevelTotal, State.KindCount, State.EntryCount, State.VehicleTotal, State.RaidsTotal);

		// The local player hears and sees it; nothing below changes the match.
		char text[128];
		if (Match_Cap() > 0) {
			std::snprintf(text, sizeof(text), "Horde Defence: level %d of %d. %d enemies inbound.", level, Match_Cap(), State.LevelTotal + State.VehicleTotal);
		} else {
			std::snprintf(text, sizeof(text), "Horde Defence: level %d. %d enemies inbound.", level, State.LevelTotal + State.VehicleTotal);
		}
		Announce(text);
	}

	// A Construction Yard in service: what a player needs to build and to be paid. A base unit
	// not yet deployed does not count.
	bool Holds_Yard_Building(HouseClass const * house)
	{
		for (int type = 0; type < BuildingTypes.Count(); type++) {
			if (BuildingTypes[type]->IsConstructionYard && house->ABQuantity.Value(type) > 0) {
				return(true);
			}
		}
		return(false);
	}

	// Credits to every player still holding a Construction Yard, in stored house order.
	void Pay_Players(int credits)
	{
		if (credits <= 0) return;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (Is_Player(house) && Holds_Yard_Building(house)) {
				house->Refund_Money(credits);
			}
		}
	}

	/*
	 * Sets every human player's tech level; a rise opens new sidebar options and is announced. A
	 * computer ally keeps the lobby's level, because its base plan is drawn once from the level it
	 * has when it deploys.
	 */
	void Set_Tech(int level)
	{
		bool const rose = State.TechLevel > 0 && level > State.TechLevel;
		if (level != State.TechLevel) {
			DebugString("Horde Defence: tech level %d (was %d) at level %d\n", level, State.TechLevel, State.Level);
		}
		State.TechLevel = level;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (Is_Player(house) && house->IsHuman && house->Control.TechLevel != level) {
				house->Control.TechLevel = level;
				house->IsRecalcNeeded = true;
			}
		}
		if (rose) {
			char text[96];
			std::snprintf(text, sizeof(text), "Horde Defence: tech level %d. New construction options.", level);
			Announce(text);
			Speak(Extended_Voice_Or(VOX_HORDE_TECH_UP, VOX_NEW_CONSTRUCT));
		}
	}

	// Send Now: of the human players still in, how many pressed it during this rest.
	void Ready_Counts(int & ready, int & needed)
	{
		ready = 0;
		needed = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house) || !house->IsHuman) continue;
			needed++;
			if (house->HeapID >= 0 && house->HeapID < 32 && (State.SendNow & (1u << house->HeapID)) != 0) ready++;
		}
	}

	// The local player may press Send Now: a human player still in, during a rest. Display and input only.
	bool Can_Local_Send(void)
	{
		return(PlayerPtr != NULL && ScenarioActive && GameActive && !Debug_Map && !Session.Play && Horde::Is_Active()
			&& State.Phase == HORDE_PHASE_REST && Is_Player(PlayerPtr) && PlayerPtr->IsHuman);
	}

	// Ends the rest once every human player still in has pressed Send Now, paying for the time cut.
	void Send_Now_AI(long long now)
	{
		if (State.Phase != HORDE_PHASE_REST || State.SendNow == 0 || now >= State.PhaseEndMs) return;
		int ready = 0;
		int needed = 0;
		Ready_Counts(ready, needed);
		if (needed <= 0 || ready < needed) return;
		int const pay = HordeWave::Skip_Pay(State.PhaseEndMs - now, Config.SkipPay);
		Pay_Players(pay);
		DebugString("Horde Defence: every player sent the next level, %d credits each for the rest cut short\n", pay);
		char text[96];
		std::snprintf(text, sizeof(text), "Horde Defence: every player is ready, %d credits for the time saved.", pay);
		Announce(text);
		State.PhaseEndMs = now;
	}

	void Level_Cleared(HouseClass * horde, long long now)
	{
		char text[128];
		State.SendNow = 0;
		State.VoteYes = 0;
		int const pay = HordeWave::Wave_Pay(State.Level, Config.WavePay, Config.WavePayPerLevel);
		bool const last = HordeWave::Is_Last_Level(State.Level, Match_Cap());
		int const tech_before = State.TechLevel;
		if (!last) {
			Pay_Players(pay);
			DebugString("Horde Defence: level %d cleared, %d credits to each player holding a yard\n", State.Level, pay);
			Set_Tech(HordeWave::Tech_Level(State.Level, Config.TechStart, Config.TechEvery, State.TechCeiling));
		}
		if (last) {
			State.Phase = HORDE_PHASE_WON;
			DebugString("Horde Defence: level %d cleared, the players win\n", State.Level);
			std::snprintf(text, sizeof(text), "Horde Defence: all %d levels cleared.", Match_Cap());
			Announce(text);
			// Versus: every team still in wins together, so the match can end with the horde.
			if (State.Versus) {
				ScenarioInit++;
				for (int a = 0; a < Houses.Count(); a++) {
					for (int b = 0; b < Houses.Count(); b++) {
						if (a != b && Is_Player(Houses[a]) && Is_Player(Houses[b]) && !Houses[a]->Is_Ally(Houses[b])) {
							Houses[a]->Make_Ally(Houses[b]);
						}
					}
				}
				ScenarioInit--;
			}
			horde->Flag_To_Die();
			return;
		}
		State.Phase = HORDE_PHASE_REST;
		State.PhaseEndMs = now + Config.RestMs;
		std::snprintf(text, sizeof(text), "Horde Defence: level %d cleared, %d credits. Level %d in %d seconds.", State.Level, pay, State.Level + 1, (int)(Config.RestMs / 1000));
		Announce(text);
		if (State.TechLevel == tech_before) {
			Speak(VOX_HORDE_LEVEL_CLEARED);
		}
	}

	// Continuous play: the level's clock ran out. Pays for the level held and starts the next on top of it.
	void Continue_Level(long long now)
	{
		int const pay = HordeWave::Wave_Pay(State.Level, Config.WavePay, Config.WavePayPerLevel);
		Pay_Players(pay);
		DebugString("Horde Defence: level %d held, %d credits to each player holding a yard\n", State.Level, pay);
		Set_Tech(HordeWave::Tech_Level(State.Level, Config.TechStart, Config.TechEvery, State.TechCeiling));
		Start_Level(State.Level + 1, now);
	}

	// The match is lost when no player holds a Construction Yard (or the base unit for one) at two
	// looks in a row, so the frame an MCV turns into a yard never counts.
	bool Loss_AI(void)
	{
		if (State.Versus) {
			/*
			 * Versus: a team whose players hold no yard at two looks in a row is out. The last
			 * team holding one wins, once the match started with two or more.
			 */
			unsigned yard = 0;
			unsigned const in = Teams_In(&yard);
			unsigned const out = in & ~yard & State.NoYardTeams;
			State.NoYardTeams = in & ~yard;
			if (out != 0) {
				std::vector<HouseClass *> gone;
				for (int index = 0; index < Houses.Count(); index++) {
					HouseClass * house = Houses[index];
					int const lead = Is_Contender(house) ? Team_Leader(house) : -1;
					if (lead >= 0 && lead < 32 && ((out >> lead) & 1) != 0) gone.push_back(house);
				}
				for (HouseClass * house : gone) {
					DebugString("Horde Defence: house %d is out with its team's last Construction Yard\n", house->HeapID);
					house->Flag_To_Die();
				}
				Announce("Horde Defence: a team has lost every Construction Yard.");
			}
			unsigned const left = in & ~out;
			if (left != 0 && State.VersusTeams >= 2 && (left & (left - 1)) == 0) {
				State.Phase = HORDE_PHASE_WON;
				DebugString("Horde Defence: one team holds the last Construction Yard at level %d and wins\n", State.Level);
				Announce("Horde Defence: the last team holding a Construction Yard wins.");
				HouseClass * horde = Horde_House();
				if (horde != NULL) horde->Flag_To_Die();
				return(true);
			}
			if (left != 0) return(false);
		}
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (Is_Player(house) && Holds_Yard(house)) {
				State.NoYardLooks = 0;
				return(false);
			}
		}
		if (++State.NoYardLooks < 2) {
			return(false);
		}
		State.Phase = HORDE_PHASE_LOST;
		DebugString("Horde Defence: no player holds a Construction Yard at level %d, the players lose\n", State.Level);
		Announce("Horde Defence: every Construction Yard is lost.");
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (Is_Player(house)) {
				house->Flag_To_Die();
			}
		}
		return(true);
	}

	void Players_AI(void)
	{
		int humans = 0;
		int computers = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (!Is_Player(house)) continue;
			if (house->IsHuman) {
				humans++;
			} else {
				computers++;
			}
		}
		State.PlayersTenths = HordeWave::Players_Tenths(humans, computers, Config.ComputerSharePct);
	}

	// A seat that plays or played the match: defeated players count, observers and the horde do not.
	bool Is_Seat(HouseClass const * house)
	{
		return(house != NULL && house->Class != NULL && house->Class->IsMultiplay && !house->IsObserver && !house->Class->IsMultiplayPassive
			&& house->HeapID != State.House);
	}

	// Notes the level each player reached when it went out, for the score rows.
	void Record_Out(void)
	{
		for (int index = 0; index < Houses.Count() && index < MAX_HOUSES; index++) {
			HouseClass const * house = Houses[index];
			if (Is_Seat(house) && house->IsDefeated && State.OutLevel[index] == 0) {
				State.OutLevel[index] = State.Level + 1;
			}
		}
	}

	bool Is_Flyer(int type)
	{
		return(type >= 0 && type < InfantryTypes.Count() && InfantryTypes[type]->IsJumpJet);
	}

	// What a level of the given size brings, by the same rules Fill_Queue applies. Display only.
	unsigned Level_Tags(int level, int total)
	{
		unsigned tags = 0;
		int const band_level = HordeWave::Band_Level(level, Match_Cap(), DESIGN_CAP);
		if (total > 0 && band_level >= Config.DestroyerStartLevel && Config.DestroyerPct > 0) {
			tags |= HORDE_TAG_WALL_BREAKERS;
		}
		if (State.Phase == HORDE_PHASE_LEVEL && level == State.Level) {
			for (int k = 0; k < State.KindCount; k++) {
				if (Is_Flyer(State.KindType[k])) tags |= HORDE_TAG_FLYERS;
			}
		} else if (Config.BandCount > 0) {
			int starts[MAX_BANDS] = {};
			for (int b = 0; b < Config.BandCount; b++) {
				starts[b] = Config.Bands[b].Start;
			}
			int const band_at = std::max(0, HordeWave::Band_Of(band_level, starts, Config.BandCount));
			HordeBandType const & band = Config.Bands[band_at];
			for (int k = 0; k < band.Kinds; k++) {
				InfantryType type = InfantryTypeClass::From_Name(band.Name[k]);
				if (type == INFANTRY_NONE) type = InfantryTypeClass::From_Name(Config.Filler);
				if (Is_Flyer((int)type)) tags |= HORDE_TAG_FLYERS;
			}
		}
		int veteran_pct = 0;
		int elite_pct = 0;
		int veterans = 0;
		int elites = 0;
		HordeWave::Veterancy_Shares(band_level, State.Difficulty, Config.Veterancy, veteran_pct, elite_pct);
		HordeWave::Veterancy_Counts(total, veteran_pct, elite_pct, veterans, elites);
		if (veterans > 0) tags |= HORDE_TAG_VETERANS;
		if (elites > 0) tags |= HORDE_TAG_ELITES;
		bool const running = State.Phase == HORDE_PHASE_LEVEL && level == State.Level;
		if (running ? State.VehicleTotal > 0 : (Config.VBandCount > 0 && Vehicle_Count(level) > 0)) tags |= HORDE_TAG_VEHICLES;
		if (running ? State.RaidsTotal > 0 : (Config.ABandCount > 0 && Raid_Count(level) > 0)) tags |= HORDE_TAG_AIR_RAIDS;
		return(tags);
	}

	// Soldier table entries a save holds: the ones in use from SaveStamps::Horde_Scale, else the old fixed table.
	int Saved_Tracked(unsigned version, int count)
	{
		if (version >= SaveStamps::Horde_Scale) return(std::clamp(count, 0, MAX_TRACKED));
		return(version >= SaveStamps::Horde_Routes ? ROUTES_TRACKED : OLD_TRACKED);
	}

	// Vehicle table entries a save holds: the ones in use from SaveStamps::Horde_Scale, else 64.
	int Saved_VTracked(unsigned version, int count)
	{
		return(version >= SaveStamps::Horde_Scale ? std::clamp(count, 0, MAX_VTRACKED) : OLD_VTRACKED);
	}

	// The first saved entries of a table column; on a load the rest of the column is cleared.
	template<typename T, int N>
	void Serialize_Column(SaveStreamClass & stream, T (&column)[N], int saved)
	{
		static_assert(std::is_arithmetic_v<T>);
		std::vector<T> held(saved > 0 ? saved : 0);
		if (!stream.Is_Loading()) std::copy(column, column + std::min(saved, N), held.begin());
		if (!held.empty()) stream.Serialize_Bytes(held.data(), (int)(held.size() * sizeof(T)));
		if (stream.Is_Loading()) {
			std::fill(std::begin(column), std::end(column), T{});
			std::copy(held.begin(), held.begin() + std::min(saved, N), column);
		}
	}
}


bool Horde::Is_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && GameModes::Active().Horde);
}


bool Horde::Is_Horde(HouseClass const * house)
{
	return(house != NULL && State.House >= 0 && house->HeapID == State.House && Is_Active());
}


bool Horde::Is_Versus(void)
{
	return(Is_Active() && State.Versus != 0);
}


bool Horde::Setup_Houses(void)
{
	State = HordeStateType{};
	Config.Loaded = false;
	if (Session.Type == GAME_NORMAL || !GameModes::Active().Horde) {
		return(false);
	}
	Load_Config();

	int const seats = Houses.Count();
	HousesType type = HouseTypeClass::From_Name(Config.HouseType);
	if (type == HOUSE_NONE || HouseTypes[type]->IsMultiplayPassive) {
		type = HOUSE_NONE;
		for (int h = 0; h < HouseTypes.Count(); h++) {
			if (HouseTypes[h]->IsMultiplay && !HouseTypes[h]->IsMultiplayPassive) {
				type = (HousesType)h;
				break;
			}
		}
	}
	if (type != HOUSE_NONE) {
		HouseClass * horde = new HouseClass(HouseTypes[type]);
		horde->IniName = "Horde";
		horde->IsHuman = false;
		horde->Credits = 0;
		horde->Control.InitialCredits = 0;
		horde->Control.TechLevel = BuildLevel;
		horde->IQ = Rule->MaxIQ;
		horde->Assign_Handicap(DIFF_NORMAL);
		horde->SpawnWaypoint = -1;
		int const scheme = Fetch_Scheme_Index_By_Name(Config.Color, NUM_INTENSITY_LEVELS);
		if (scheme >= 0) {
			horde->Scheme = scheme;
		}
		horde->Initialize_Radar_Color();
		State.House = horde->HeapID;
		DebugString("Horde Defence: the horde is house %d (%s)\n", State.House, (char const *)HouseTypes[type]->IniName);
	} else {
		DebugString("Horde Defence: the rules have no house type for the horde\n");
	}

	// Versus: the lobby's teams apply (Assign_Houses). Co-op: every seat that plays is allied with every other.
	if (HordeWave::Setup_Versus(Session.Options.HordeSetup)) {
		return(false);
	}
	for (int a = 0; a < seats; a++) {
		for (int b = 0; b < seats; b++) {
			if (a != b && !Houses[a]->IsObserver && !Houses[b]->IsObserver && !Houses[a]->Is_Ally(Houses[b])) {
				Houses[a]->Make_Ally(Houses[b]);
			}
		}
	}
	return(true);
}


void Horde::Start_Match(void)
{
	Reset();
	if (!Is_Active() || Horde_House() == NULL) {
		return;
	}
	Load_Config();
	int const setup = Session.Options.HordeSetup;
	State.Difficulty = std::clamp(HordeWave::Setup_Difficulty(setup, 1), 0, HordeWave::DIFFICULTY_COUNT - 1);
	State.Cap = std::clamp(HordeWave::Setup_Levels(setup, Config.Cap), 0, HordeWave::MAX_LEVELS);
	State.Versus = HordeWave::Setup_Versus(setup) ? 1 : 0;
	if (Config.Continuous) {
		State.Cap = 0;
	}
	Apply_Strength();
	Players_AI();
	if (State.Versus) {
		unsigned const teams = Teams_In(NULL);
		for (int bit = 0; bit < 32; bit++) {
			State.VersusTeams += (teams >> bit) & 1;
		}
	}
	State.Phase = HORDE_PHASE_BUILDUP;
	State.PhaseEndMs = Now_Ms() + Config.BuildupMs;

	// Whatever the lobby's credits, nobody starts richer than the cap (0 is no cap).
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (!Is_Player(house)) continue;
		if (Config.StartCreditsCap > 0 && house->Credits > Config.StartCreditsCap) {
			house->Credits = Config.StartCreditsCap;
			house->Control.InitialCredits = Config.StartCreditsCap;
		}
		State.TechCeiling = std::max(State.TechCeiling, house->Control.TechLevel);
	}
	Set_Tech(HordeWave::Tech_Level(0, Config.TechStart, Config.TechEvery, State.TechCeiling));
	DebugString("Horde Defence: tech level %d of %d\n", State.TechLevel, State.TechCeiling);
	DebugString("Horde Defence: %d levels (0 endless), %d s build-up, %d s rests, difficulty %d, players %d.%d, %s (%d teams)\n", Match_Cap(),
		(int)(Config.BuildupMs / 1000), (int)(Config.RestMs / 1000), State.Difficulty, State.PlayersTenths / 10, State.PlayersTenths % 10,
		State.Versus ? "versus" : "co-op", State.VersusTeams);
}


void Horde::Reset(void)
{
	int const house = State.House;
	State = HordeStateType{};
	State.House = house;
	Config.Loaded = false;
	Walk = HordeWalkType{};
}


void Horde::AI(void)
{
	if (!Is_Active() || State.Phase == HORDE_PHASE_NONE) {
		return;
	}
	HouseClass * horde = Horde_House();
	if (horde == NULL) {
		return;
	}
	Load_Config();
	if (Frame == 2) {
		char text[160];
		if (Config.Continuous) {
			std::snprintf(text, sizeof(text), "Horde Defence, continuous: keep a Construction Yard as long as you can. The horde comes in %d seconds and does not stop.",
				(int)(Config.BuildupMs / 1000));
		} else if (Match_Cap() > 0) {
			std::snprintf(text, sizeof(text), "Horde Defence: keep a Construction Yard through %d levels. The first comes in %d seconds.",
				Match_Cap(), (int)(Config.BuildupMs / 1000));
		} else {
			std::snprintf(text, sizeof(text), "Horde Defence, endless: keep a Construction Yard as long as you can. The first level comes in %d seconds.",
				(int)(Config.BuildupMs / 1000));
		}
		Announce(text);
	}
	if (State.Phase == HORDE_PHASE_WON || State.Phase == HORDE_PHASE_LOST) {
		return;
	}

	long long const now = Now_Ms();
	bool const look = Frame % TICKS_PER_SECOND == 0;
	if (look) {
		Record_Out();
		Raid_Leave_AI(horde);
	}
	if (Frame % 5 == 0) {
		GameModes::Loaned_Dropships_AI(Drop_Ship_Type());
	}
	if (look && Loss_AI()) {
		return;
	}
	if (!State.SegmentsBuilt) {
		Build_Segments();
		Classify_Bases();
	}
	if (State.Phase == HORDE_PHASE_BUILDUP || State.Phase == HORDE_PHASE_REST) {
		if (State.WarnedLevel <= State.Level && now >= State.PhaseEndMs - Config.WarningMs) {
			Warn(State.Level + 1);
		}
		Send_Now_AI(now);
		Vote_AI();
		if (now >= State.PhaseEndMs) {
			Start_Level(State.Level + 1, now);
		}
	}
	if (State.Phase == HORDE_PHASE_LEVEL) {
		Spawn_AI(horde, now);
		Air_AI(horde, now);
		Vehicle_Spawn_AI(horde, now);
		Raid_AI(horde, now);
		if (look) {
			Track_AI(horde, now);
			Vehicle_Track_AI(horde, now);
			Count_Living(horde);
			bool const clear = Queued() == 0 && State.Living == 0 && Vehicles_Queued() == 0 && State.VLiving == 0;
			if (Config.Continuous) {
				State.PhaseEndMs = HordeWave::Next_Level_Ms(State.PhaseEndMs, now, Config.ClearedMs, clear);
			} else if (clear) {
				Level_Cleared(horde, now);
			}
		}
		if (Config.Continuous && State.Phase == HORDE_PHASE_LEVEL) {
			if (State.WarnedLevel <= State.Level && now >= State.PhaseEndMs - Config.WarningMs) {
				Warn(State.Level + 1);
			}
			if (now >= State.PhaseEndMs) {
				Continue_Level(now);
			}
		}
	}
	if (Frame % (TICKS_PER_SECOND * Config.HuntSeconds) == 0) {
		Hunt_AI(horde);
	}
}


bool Horde::Keeps_Alive(HouseClass const * house)
{
	return(Is_Horde(house) && State.Phase != HORDE_PHASE_WON);
}


unsigned Horde::CRC(void)
{
	unsigned crc = (unsigned)State.House;
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	mix(State.Phase);
	mix(State.Level);
	mix(State.PhaseEndMs);
	mix(State.Difficulty);
	mix(State.PlayersTenths);
	for (int kind = 0; kind < MAX_KINDS; kind++) {
		mix(State.KindType[kind]);
		mix(State.Queue[kind]);
	}
	mix(State.KindCount);
	mix(State.LevelTotal);
	mix(State.VeteransLeft);
	mix(State.ElitesLeft);
	mix(State.NextGroupMs);
	mix(State.EntryCount);
	for (int at = 0; at < MAX_ENTRIES; at++) {
		mix(State.EntryX[at]);
		mix(State.EntryY[at]);
	}
	mix(State.Living);
	mix(State.NoYardLooks);
	Load_Config();
	mix(Config.BuildupMs);
	mix(Config.RestMs);
	mix(Config.GroupMs);
	mix(Config.GroupMin);
	mix(Config.GroupMax);
	mix(Config.Cap);
	mix(State.SegmentsBuilt);
	mix(State.SegmentCount);
	for (int s = 0; s < MAX_SEGMENTS; s++) {
		mix(State.SegStart[s]);
		mix(State.SegX[s]);
		mix(State.SegY[s]);
		mix(State.SegOwner[s]);
	}
	mix((long long)State.ActiveMask);
	mix(State.WarnedLevel);
	mix(State.TrackedCount);
	for (int t = 0; t < State.TrackedCount; t++) {
		mix(State.TrackId[t]);
		mix(State.TrackKind[t]);
		mix(State.TrackRank[t]);
		mix(State.TrackOrder[t]);
		mix(State.TrackShield[t]);
		mix(State.TrackEnteredMs[t]);
		mix(State.TrackSampleX[t]);
		mix(State.TrackSampleY[t]);
		mix(State.TrackSampleMs[t]);
		mix(State.TrackIdleMs[t]);
		mix(State.TrackStrikes[t]);
	}
	mix(Config.SegmentCells);
	mix(Config.SegmentMinPath);
	mix(Config.WarningMs);
	mix(Config.ShieldMs);
	mix(Config.NoBuildCells);
	mix(Config.LivingCap + Config.LivingCapPerPlayer * 1000 + Config.LivingCapMax * 1000000LL);
	mix(Config.NoTargetMs);
	mix(Config.StuckMs);
	mix(Config.DestroyerPct);
	mix(State.SendNow);
	mix(State.TechCeiling);
	mix(State.TechLevel);
	mix(Config.WavePay);
	mix(Config.WavePayPerLevel);
	mix(Config.KillBountyPct);
	mix(Config.SkipPay);
	mix(Config.TechStart);
	mix(Config.TechEvery);
	mix((Config.Vehicles ? 1 : 0) | (Config.Aircraft ? 2 : 0) | (Config.SuperWeapons ? 4 : 0));
	mix(Config.VehiclesAllowedCount);
	mix(Config.BarredCount);
	mix(State.Requeued);
	mix(Config.StartCreditsCap);
	mix(Config.HuntSeconds);
	mix(Config.ShieldCells);
	mix(Config.StuckCells);
	mix(Config.TargetSwitchCells);
	if (Leashed()) {
		mix(Config.LeashCells);
		for (int t = 0; t < State.TrackedCount; t++) {
			mix(State.TrackHoldId[t]);
			mix(State.TrackHoldHp[t]);
		}
		for (int t = 0; t < State.VTrackedCount; t++) {
			mix(State.VTrackHoldId[t]);
			mix(State.VTrackHoldHp[t]);
		}
	}
	auto mix_name = [&](char const * name) {
		for (char const * at = name; *at != '\0'; at++) {
			mix(std::toupper((unsigned char)*at));
		}
		mix(0);
	};
	for (int at = 0; at < Config.BarredCount; at++) {
		mix_name(Config.Barred[at]);
	}
	for (int at = 0; at < Config.VehiclesAllowedCount; at++) {
		mix_name(Config.VehiclesAllowed[at]);
	}
	mix_name(Config.HouseType);
	mix_name(Config.Filler);
	mix_name(Config.Destroyer);
	for (int at = 0; at < MAX_HOUSES; at++) {
		mix(State.OutLevel[at]);
	}
	for (int h = 0; h < MAX_HOUSES; h++) {
		mix(State.Access[h]);
		mix(State.AirShip[h]);
		mix(State.AirFly[h]);
		mix(State.AirDueMs[h]);
		mix(State.DropX[h]);
		mix(State.DropY[h]);
	}
	mix(State.Airlifted);
	mix(Config.DropMinCells);
	mix(Config.DropMaxCells);
	mix(Config.DropMs);
	mix(Config.DropGroup);
	mix(Config.AirFlyerPct);
	mix_name(Config.DropShip);
	mix(State.Cap);
	mix(State.Versus);
	mix(State.VersusTeams);
	mix(State.NoYardTeams);
	mix(State.VoteYes);
	mix(State.VKindCount);
	for (int kind = 0; kind < MAX_VKINDS; kind++) {
		mix(State.VKindType[kind]);
		mix(State.VQueue[kind]);
		mix(State.AirKindType[kind]);
		mix(State.AirShare[kind]);
	}
	mix(State.VehicleTotal);
	mix(State.VLiving);
	mix(State.VNextMs);
	mix(State.VTrackedCount);
	for (int t = 0; t < State.VTrackedCount; t++) {
		mix(State.VTrackId[t]);
		mix(State.VTrackSampleX[t]);
		mix(State.VTrackSampleY[t]);
		mix(State.VTrackSampleMs[t]);
		mix(State.VTrackStrikes[t]);
	}
	mix(State.VRequeued);
	mix(State.VBusy);
	mix(State.AirKindCount);
	mix(State.RaidsTotal);
	mix(State.RaidsLeft);
	mix(State.RaidNextMs);
	mix(Config.DifficultyPct[3]);
	mix(Config.Crushable ? 1 : 0);
	mix(Config.VehicleBase + Config.VehiclePerMille * 1000LL);
	mix(Config.Count.GrowthPerMille + Config.VehicleGrowthPerMille * 10000LL);
	mix(Config.VehicleMs);
	mix(Config.VehicleLivingCap + Config.VehicleLivingCapPerPlayer * 1000 + Config.VehicleLivingCapMax * 1000000LL);
	mix(Config.AirBase + Config.AirPerMille * 1000LL);
	mix(Config.AirGroup);
	mix(Config.AirMs);
	mix(Config.AirDelayMs);
	mix(Config.AirLeaveTicks);
	mix(Config.VBandCount * 100 + Config.ABandCount);
	for (int d = 0; d < HordeWave::DIFFICULTY_COUNT; d++) {
		mix(Config.Difficulty.LivingCapPct[d] + Config.Difficulty.GroupSizePct[d] * 10000LL + Config.Difficulty.GroupTimePct[d] * 100000000LL);
		mix(Config.Difficulty.EarlyBands[d] + Config.Difficulty.StrengthPct[d] * 10000LL + Config.Difficulty.DamagePct[d] * 100000000LL);
	}
	mix(Config.Continuous ? 1 : 0);
	mix(Config.LevelMs);
	mix(Config.ClearedMs);
	return(crc);
}


void Horde::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < (unsigned)SAVE_FORMAT) {
		if (stream.Is_Loading()) {
			State = HordeStateType{};
			Config.Loaded = false;
		}
		return;
	}

	/*
	 * A save holds the times on the modes' clock, as saves did before Horde ran on game time, so a
	 * match saved by an older build goes on with the time it had left. Game time and the modes'
	 * clock are both restored before this runs (Frame, GameModes::Serialize).
	 */
	long long const to_saved = GameModes::Clock_Ms() - Now_Ms();
	bool const saving = !stream.Is_Loading() && State.Phase != HORDE_PHASE_NONE;
	if (saving) Shift_Times(to_saved);

	stream.Serialize(State.House);
	stream.Serialize(State.Phase);
	stream.Serialize(State.Level);
	stream.Serialize(State.PhaseEndMs);
	stream.Serialize(State.Difficulty);
	stream.Serialize(State.PlayersTenths);
	stream.Serialize(State.KindCount);
	stream.Serialize(State.KindType);
	stream.Serialize(State.Queue);
	stream.Serialize(State.LevelTotal);
	stream.Serialize(State.VeteransLeft);
	stream.Serialize(State.ElitesLeft);
	stream.Serialize(State.NextGroupMs);
	stream.Serialize(State.EntryCount);
	stream.Serialize(State.EntryX);
	stream.Serialize(State.EntryY);
	stream.Serialize(State.Living);
	stream.Serialize(State.NoYardLooks);
	stream.Serialize(State.SegmentsBuilt);
	stream.Serialize(State.SegmentCount);
	stream.Serialize(State.SegStart);
	stream.Serialize(State.SegX);
	stream.Serialize(State.SegY);
	stream.Serialize(State.SegOwner);
	stream.Serialize(State.ActiveMask);
	stream.Serialize(State.WarnedLevel);
	stream.Serialize(State.TrackedCount);
	int const tracked = Saved_Tracked(stream.Version(), State.TrackedCount);
	if (stream.Is_Loading()) State.TrackedCount = std::clamp(State.TrackedCount, 0, std::min(tracked, MAX_TRACKED));
	Serialize_Column(stream, State.TrackId, tracked);
	Serialize_Column(stream, State.TrackKind, tracked);
	Serialize_Column(stream, State.TrackRank, tracked);
	Serialize_Column(stream, State.TrackOrder, tracked);
	Serialize_Column(stream, State.TrackShield, tracked);
	Serialize_Column(stream, State.TrackEnteredMs, tracked);
	Serialize_Column(stream, State.TrackSampleX, tracked);
	Serialize_Column(stream, State.TrackSampleY, tracked);
	Serialize_Column(stream, State.TrackSampleMs, tracked);
	Serialize_Column(stream, State.TrackIdleMs, tracked);
	stream.Serialize(State.SendNow);
	stream.Serialize(State.TechCeiling);
	stream.Serialize(State.TechLevel);
	stream.Serialize(State.Requeued);
	if (stream.Version() >= (unsigned)SAVE_FORMAT_RECORD) {
		stream.Serialize(State.OutLevel);
	} else if (stream.Is_Loading()) {
		std::fill(std::begin(State.OutLevel), std::end(State.OutLevel), 0);
	}
	if (stream.Version() >= (unsigned)SAVE_FORMAT_DIRECTOR) {
		stream.Serialize(State.Access);
		stream.Serialize(State.AirShip);
		stream.Serialize(State.AirFly);
		stream.Serialize(State.AirDueMs);
		stream.Serialize(State.DropX);
		stream.Serialize(State.DropY);
		stream.Serialize(State.Airlifted);
	} else if (stream.Is_Loading()) {
		std::fill(std::begin(State.Access), std::end(State.Access), (int)ACCESS_UNKNOWN);
		std::fill(std::begin(State.AirShip), std::end(State.AirShip), 0);
		std::fill(std::begin(State.AirFly), std::end(State.AirFly), 0);
		std::fill(std::begin(State.AirDueMs), std::end(State.AirDueMs), 0LL);
		std::fill(std::begin(State.DropX), std::end(State.DropX), -1);
		std::fill(std::begin(State.DropY), std::end(State.DropY), -1);
		State.Airlifted = 0;
	}
	if (stream.Version() >= (unsigned)SAVE_FORMAT_SETUP) {
		stream.Serialize(State.Cap);
		stream.Serialize(State.Versus);
		stream.Serialize(State.VersusTeams);
		stream.Serialize(State.NoYardTeams);
		stream.Serialize(State.VoteYes);
		stream.Serialize(State.VKindCount);
		stream.Serialize(State.VKindType);
		stream.Serialize(State.VQueue);
		stream.Serialize(State.VehicleTotal);
		stream.Serialize(State.VLiving);
		stream.Serialize(State.VNextMs);
		stream.Serialize(State.VTrackedCount);
		int const vtracked = Saved_VTracked(stream.Version(), State.VTrackedCount);
		if (stream.Is_Loading()) State.VTrackedCount = std::clamp(State.VTrackedCount, 0, vtracked);
		Serialize_Column(stream, State.VTrackId, vtracked);
		Serialize_Column(stream, State.VTrackSampleX, vtracked);
		Serialize_Column(stream, State.VTrackSampleY, vtracked);
		Serialize_Column(stream, State.VTrackSampleMs, vtracked);
		stream.Serialize(State.AirKindCount);
		stream.Serialize(State.AirKindType);
		stream.Serialize(State.AirShare);
		stream.Serialize(State.RaidsTotal);
		stream.Serialize(State.RaidsLeft);
		stream.Serialize(State.RaidNextMs);
	} else if (stream.Is_Loading()) {
		// An older match plays the cap HORDE.INI gives (Match_Cap), co-op, with no vehicles or raids.
		State.Cap = -1;
		State.Versus = 0;
		State.VersusTeams = 0;
		State.NoYardTeams = 0;
		State.VoteYes = 0;
		State.VKindCount = 0;
		std::fill(std::begin(State.VQueue), std::end(State.VQueue), 0);
		State.VehicleTotal = 0;
		State.VLiving = 0;
		State.VNextMs = 0;
		State.VTrackedCount = 0;
		State.AirKindCount = 0;
		State.RaidsTotal = 0;
		State.RaidsLeft = 0;
		State.RaidNextMs = 0;
	}
	if (stream.Version() >= SaveStamps::Horde_Routes) {
		Serialize_Column(stream, State.TrackStrikes, tracked);
		Serialize_Column(stream, State.VTrackStrikes, Saved_VTracked(stream.Version(), State.VTrackedCount));
		stream.Serialize(State.VRequeued);
		stream.Serialize(State.VBusy);
	} else if (stream.Is_Loading()) {
		std::fill(std::begin(State.TrackStrikes), std::end(State.TrackStrikes), 0);
		std::fill(std::begin(State.VTrackStrikes), std::end(State.VTrackStrikes), 0);
		State.VRequeued = 0;
		State.VBusy = 0;
	}
	if (stream.Is_Loading()) {
		State.KindCount = std::clamp(State.KindCount, 0, MAX_KINDS);
		State.VKindCount = std::clamp(State.VKindCount, 0, MAX_VKINDS);
		State.AirKindCount = std::clamp(State.AirKindCount, 0, MAX_VKINDS);
		State.VTrackedCount = std::clamp(State.VTrackedCount, 0, MAX_VTRACKED);
		State.EntryCount = std::clamp(State.EntryCount, 0, MAX_ENTRIES);
		State.SegmentCount = std::clamp(State.SegmentCount, 0, MAX_SEGMENTS);
		State.TrackedCount = std::clamp(State.TrackedCount, 0, std::min(tracked, MAX_TRACKED));
		Config.Loaded = false;
		Walk = HordeWalkType{};
		std::fill(std::begin(State.TrackHoldId), std::end(State.TrackHoldId), 0);
		std::fill(std::begin(State.TrackHoldHp), std::end(State.TrackHoldHp), 0);
		std::fill(std::begin(State.VTrackHoldId), std::end(State.VTrackHoldId), 0);
		std::fill(std::begin(State.VTrackHoldHp), std::end(State.VTrackHoldHp), 0);
		if (State.Phase != HORDE_PHASE_NONE) Shift_Times(-to_saved);
	} else if (saving) {
		Shift_Times(-to_saved);
	}
}


bool Horde::Status(HordeStatusType & status)
{
	status = HordeStatusType{};
	status.SecondsToNext = -1;
	if (!Is_Active() || State.Phase == HORDE_PHASE_NONE) {
		return(false);
	}
	Load_Config();
	long long const now = Now_Ms();
	status.Phase = State.Phase;
	status.Level = State.Level;
	status.Cap = Match_Cap();
	status.Difficulty = State.Difficulty;
	status.Versus = State.Versus != 0;
	status.Inbound = Queued() + Vehicles_Queued();
	status.EnemiesLeft = status.Inbound + State.Living + State.VLiving;
	status.Continuous = Config.Continuous;
	if (State.Phase == HORDE_PHASE_BUILDUP || State.Phase == HORDE_PHASE_REST || (Config.Continuous && State.Phase == HORDE_PHASE_LEVEL)) {
		status.SecondsToNext = now < State.PhaseEndMs ? (int)((State.PhaseEndMs - now + 999) / 1000) : 0;
	}
	if (State.Phase == HORDE_PHASE_REST) {
		Ready_Counts(status.Ready, status.ReadyOf);
		status.LocalReady = PlayerPtr != NULL && PlayerPtr->HeapID >= 0 && PlayerPtr->HeapID < 32 && (State.SendNow & (1u << PlayerPtr->HeapID)) != 0;
		status.CanSend = Can_Local_Send();
	}
	if (Is_Rest()) {
		Vote_Counts(status.VoteYes, status.VoteOf);
		status.LocalVoted = PlayerPtr != NULL && PlayerPtr->HeapID >= 0 && PlayerPtr->HeapID < 32 && (State.VoteYes & (1u << PlayerPtr->HeapID)) != 0;
		status.CanVote = Can_Local_Vote();
	}

	bool const warned = (State.Phase == HORDE_PHASE_BUILDUP || State.Phase == HORDE_PHASE_REST) && State.WarnedLevel > State.Level;
	if (State.Phase == HORDE_PHASE_LEVEL) {
		status.LevelTotal = State.LevelTotal + State.VehicleTotal;
		status.LevelDone = std::clamp(status.LevelTotal - status.EnemiesLeft, 0, status.LevelTotal);
		status.TagLevel = State.Level;
		status.Tags = Level_Tags(State.Level, State.LevelTotal);
	} else if (warned && !HordeWave::Is_Last_Level(State.Level, Match_Cap())) {
		status.TagLevel = State.Level + 1;
		status.Tags = Level_Tags(status.TagLevel, HordeWave::Count(status.TagLevel, Difficulty_Pct(), State.PlayersTenths, Config.Count));
	}
	if (status.TagLevel > 0) {
		bool air = State.Phase == HORDE_PHASE_LEVEL && Air_Reserved(false) > 0;
		for (int h = 0; h < MAX_HOUSES && !air; h++) {
			air = State.Access[h] == ACCESS_AIR || State.Access[h] == ACCESS_AIR_FLYERS;
		}
		if (air) status.Tags |= HORDE_TAG_AIRDROP;
	}
	status.Pay = State.Level > 0 && !HordeWave::Is_Last_Level(State.Level, Match_Cap()) ? HordeWave::Wave_Pay(State.Level, Config.WavePay, Config.WavePayPerLevel) : 0;
	status.TechLevel = State.TechLevel;
	status.LocalKills = -1;
	if (PlayerPtr != NULL && !PlayerPtr->IsObserver && State.House >= 0 && State.House < (int)ARRAY_SIZE(PlayerPtr->UnitsKilled)) {
		status.LocalKills = PlayerPtr->UnitsKilled[State.House];
	}
	status.ShowEntries = warned || (State.Phase == HORDE_PHASE_LEVEL && Land_Left() > 0);
	status.EntryCount = std::min(State.EntryCount, HORDE_STATUS_ENTRIES);
	for (int at = 0; at < status.EntryCount; at++) {
		status.EntryX[at] = State.EntryX[at];
		status.EntryY[at] = State.EntryY[at];
	}
	for (int index = 0; index < Houses.Count() && status.PlayerCount < HORDE_STATUS_PLAYERS; index++) {
		HouseClass const * house = Houses[index];
		if (!Is_Seat(house)) continue;
		status.PlayerHouse[status.PlayerCount] = index;
		status.PlayerYard[status.PlayerCount] = !house->IsDefeated && Holds_Yard(house);
		status.PlayerCount++;
	}
	return(true);
}


bool Horde::Player_Record(HouseClass const * house, int & level, int & kills)
{
	level = 0;
	kills = 0;
	if (!Is_Active() || State.Phase == HORDE_PHASE_NONE || !Is_Seat(house)) {
		return(false);
	}
	int const out = house->HeapID >= 0 && house->HeapID < MAX_HOUSES ? State.OutLevel[house->HeapID] : 0;
	level = out > 0 ? out - 1 : State.Level;
	if (State.House >= 0 && State.House < (int)ARRAY_SIZE(house->UnitsKilled)) {
		kills = house->UnitsKilled[State.House];
	}
	return(true);
}


bool Horde::Shields(ObjectClass const * object)
{
	if (object == NULL || State.TrackedCount <= 0 || !Is_Active()) {
		return(false);
	}
	int const t = Track_Slot(object->Fetch_ID());
	if (t < 0 || !State.TrackShield[t]) {
		return(false);
	}
	Load_Config();
	return(Now_Ms() - State.TrackEnteredMs[t] < Config.ShieldMs);
}


bool Horde::Blocks_Build(Cell const & cell)
{
	if (State.SegmentCount <= 0 || !Is_Active()) {
		return(false);
	}
	Load_Config();
	if (!Walk.StripReady) {
		Build_Strip();
	}
	int const at = Grid_Index(cell);
	return(at >= 0 && at < (int)Walk.Strip.size() && Walk.Strip[at] != 0);
}


void Horde::Draw_Warnings(Surface & composite)
{
	if (!Is_Active() || State.EntryCount <= 0) {
		return;
	}
	bool const warned = (State.Phase == HORDE_PHASE_BUILDUP || State.Phase == HORDE_PHASE_REST) && State.WarnedLevel > State.Level;
	bool const entering = State.Phase == HORDE_PHASE_LEVEL && Land_Left() > 0;
	HouseClass const * horde = Horde_House();
	if ((!warned && !entering) || horde == NULL) {
		return;
	}

	using namespace std::chrono;
	static steady_clock::time_point const epoch = steady_clock::now();
	float const seconds = duration<float>(steady_clock::now() - epoch).count();
	float const t = 0.5f + 0.5f * std::sin(seconds * 6.2831853f / 0.8f);
	BuildGridZoneStyle style;
	style.Red = horde->RemapColorRGB.Get_Red();
	style.Green = horde->RemapColorRGB.Get_Green();
	style.Blue = horde->RemapColorRGB.Get_Blue();
	style.FillAlpha = 0.25f + 0.20f * t;
	style.ProgressAlpha = style.FillAlpha;
	style.LineAlpha = 0.30f;
	style.EdgeAlpha = 0.75f + 0.25f * t;
	style.EdgeHalfWidth = 1.25f;
	style.Progress = 0.0f;

	// A shaft of cells from the entry inwards and a head of three cells at its end.
	for (int at = 0; at < State.EntryCount; at++) {
		Cell const entry(State.EntryX[at], State.EntryY[at]);
		Cell const tip = Inward(entry, 6);
		int const dx = Sign(tip.X - entry.X);
		int const dy = Sign(tip.Y - entry.Y);
		for (int k = 1; k <= 6; k++) {
			BuildGrid_Draw_Zone(composite, Inward(entry, k), 0, style);
		}
		Cell const back(tip.X - dx, tip.Y - dy);
		BuildGrid_Draw_Zone(composite, Cell(back.X - dy, back.Y + dx), 0, style);
		BuildGrid_Draw_Zone(composite, Cell(back.X + dy, back.Y - dx), 0, style);
	}
}


bool Horde::Is_Barred(ObjectTypeClass const * type)
{
	if (type == NULL || !Is_Active()) {
		return(false);
	}
	Load_Config();
	if (Is_Named(type, Config.Barred, Config.BarredCount)) {
		return(true);
	}
	switch (type->RTTI) {
		case RTTI_UNITTYPE: {
			if (Config.Vehicles) return(false);
			UnitTypeClass const * utype = (UnitTypeClass const *)type;
			if (utype->IsToHarvest || utype->IsToVeinHarvest || Is_Named(type, Config.VehiclesAllowed, Config.VehiclesAllowedCount)) {
				return(false);
			}
			for (int index = 0; index < Rule->HarvesterUnit.Count(); index++) {
				if (Rule->HarvesterUnit[index] == utype) return(false);
			}
			return(true);
		}

		case RTTI_AIRCRAFTTYPE:
			return(!Config.Aircraft);

		case RTTI_BUILDINGTYPE: {
			if (Config.SuperWeapons) return(false);
			BuildingTypeClass const * btype = (BuildingTypeClass const *)type;
			int const supers[3] = {btype->SuperWeapon, btype->SuperWeapon2, btype->SuperWeapon3};
			for (int super : supers) {
				if (super != SUPER_NONE && (super < 0 || super >= SuperWeaponTypes.Count() || !SuperWeaponTypes[super]->IsSupportPower)) {
					return(true);
				}
			}
			return(false);
		}

		default:
			return(false);
	}
}


bool Horde::Blocks_Building(HouseClass const * house)
{
	return(Is_Active() && Is_Player(house) && !Holds_Yard_Building(house));
}


bool Horde::Keeps_Yard(BuildingClass const * building)
{
	return(building != NULL && building->Class->IsConstructionYard && Is_Active() && !Is_Horde(building->House));
}


void Horde::Note_Kill(HouseClass const * victim, HouseClass * killer, int cost)
{
	if (!Is_Horde(victim) || !Is_Player(killer)) {
		return;
	}
	Load_Config();
	int const bounty = HordeWave::Bounty(cost, Config.KillBountyPct);
	if (bounty > 0) {
		killer->Refund_Money(bounty);
	}
}


void Horde::Send_Now(HouseClass const * house)
{
	if (!Is_Active() || State.Phase != HORDE_PHASE_REST || !Is_Player(house) || !house->IsHuman || house->HeapID < 0 || house->HeapID >= 32) {
		return;
	}
	State.SendNow |= 1u << house->HeapID;
}


bool Horde::Look(float & tint, float & glow)
{
	if (!Is_Active()) {
		return(false);
	}
	Load_Config();
	tint = Config.LookTintPct / 100.0f;
	glow = Config.LookGlowPct / 100.0f;
	return(true);
}


bool Horde::Is_Uncrushable(ObjectClass const * object)
{
	if (object == NULL || !object->Is_Techno() || !Is_Horde(((TechnoClass const *)object)->House)) {
		return(false);
	}
	Load_Config();
	return(!Config.Crushable);
}


void Horde::Vote_Harder(HouseClass const * house)
{
	if (!Is_Active() || !Is_Rest() || !Is_Player(house) || !house->IsHuman || house->HeapID < 0 || house->HeapID >= 32
		|| State.Difficulty >= HordeWave::DIFFICULTY_COUNT - 1) {
		return;
	}
	State.VoteYes |= 1u << house->HeapID;
}


bool Horde::Request_Vote(void)
{
	if (!Can_Local_Vote()) {
		return(false);
	}
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::HORDE_VOTE_HARDER));
	return(true);
}


namespace
{
	char const * const DEFAULT_MAPS = "g_knoll.map,g_canyon.map,terrace.map,seismic.map,access.map,tunnel.map";

	// What the lobbies show of a mode's HORDE.INI, read once per MODES.INI index.
	struct HordeLobbyType
	{
		bool Known = false;
		bool Continuous = false;
		int Cap = 100;
		int TechStart = 3;
		int Choices[MAX_LEVEL_CHOICES] = {};
		int ChoiceCount = 0;
		char Maps[MAX_MAPS][32] = {};
		int MapCount = 0;
	};
	constexpr int LOBBY_MODES = 64;
	HordeLobbyType LobbyConfig[LOBBY_MODES + 1];

	HordeLobbyType const & Lobby_Config(int mode)
	{
		HordeLobbyType & entry = LobbyConfig[(mode >= 0 && mode < LOBBY_MODES) ? mode : LOBBY_MODES];
		if (entry.Known) {
			return(entry);
		}
		entry.Known = true;
		CCINIClass ini;
		if (mode >= 0 && mode < GameModes::Count()) {
			GameModes::Rules_Overlay(mode, ini);
		}
		entry.Cap = std::clamp(ini.Get_Int(SECTION, "LevelCap", 100), 1, 200);
		entry.Continuous = ini.Get_Bool(SECTION, "Continuous", false);
		entry.TechStart = std::clamp(ini.Get_Int(SECTION, "TechStart", 3), 1, 10);
		Read_Level_Choices(ini, entry.Choices, entry.ChoiceCount);
		char text[512];
		ini.Get_String(SECTION, "Maps", DEFAULT_MAPS, text, sizeof(text));
		for (char * item = std::strtok(text, ", "); item != NULL && entry.MapCount < MAX_MAPS; item = std::strtok(NULL, ", ")) {
			std::snprintf(entry.Maps[entry.MapCount++], sizeof(entry.Maps[0]), "%s", item);
		}
		return(entry);
	}

	bool Is_Horde_Mode(int mode)
	{
		return(mode >= 0 && mode < GameModes::Count() && GameModes::At(mode).Horde);
	}
}


char const * Horde::Difficulty_Name(int difficulty)
{
	static char const * const names[HordeWave::DIFFICULTY_COUNT] = {"Easy", "Normal", "Hard", "Brutal"};
	return(names[std::clamp(difficulty, 0, HordeWave::DIFFICULTY_COUNT - 1)]);
}


int Horde::Next_Setup(int mode, int setup, int field, int step)
{
	HordeLobbyType const & lobby = Lobby_Config(mode);
	int difficulty = HordeWave::Setup_Difficulty(setup, 1);
	int levels = HordeWave::Setup_Levels(setup, lobby.Cap);
	bool versus = HordeWave::Setup_Versus(setup);
	switch (field) {
		case SETUP_DIFFICULTY:
			difficulty = (difficulty + (step < 0 ? -1 : 1) + HordeWave::DIFFICULTY_COUNT) % HordeWave::DIFFICULTY_COUNT;
			break;
		case SETUP_LEVELS:
			if (!lobby.Continuous) levels = HordeWave::Next_Choice(levels, lobby.Choices, lobby.ChoiceCount, step);
			break;
		case SETUP_TEAMS:
			versus = !versus;
			break;
	}
	return(HordeWave::Setup_Pack(difficulty, levels, versus));
}


char const * Horde::Setup_Text(int mode, int setup, int field)
{
	static char text[32];
	switch (field) {
		case SETUP_DIFFICULTY:
			return(Difficulty_Name(HordeWave::Setup_Difficulty(setup, 1)));
		case SETUP_LEVELS: {
			int const levels = HordeWave::Setup_Levels(setup, Lobby_Config(mode).Cap);
			if (levels <= 0 || Lobby_Config(mode).Continuous) return("Endless");
			std::snprintf(text, sizeof(text), "%d", levels);
			return(text);
		}
		default:
			return(HordeWave::Setup_Versus(setup) ? "Versus" : "Co-op");
	}
}


bool Horde::Setup_Versus(int mode, int setup)
{
	return(Is_Horde_Mode(mode) && HordeWave::Setup_Versus(setup));
}


int Horde::Start_Tech(int mode, int lobby_tech)
{
	if (!Is_Horde_Mode(mode)) {
		return(lobby_tech);
	}
	return(HordeWave::Tech_Level(0, Lobby_Config(mode).TechStart, 0, lobby_tech));
}


bool Horde::Offers_Map(int mode, char const * filename)
{
	if (!Is_Horde_Mode(mode) || filename == NULL) {
		return(true);
	}
	HordeLobbyType const & lobby = Lobby_Config(mode);
	if (lobby.MapCount <= 0) {
		return(true);
	}
	char const * base = filename;
	for (char const * at = filename; *at != '\0'; at++) {
		if (*at == '\\' || *at == '/' || *at == ':') base = at + 1;
	}
	for (int at = 0; at < lobby.MapCount; at++) {
		if (_stricmp(base, lobby.Maps[at]) == 0) return(true);
	}
	return(false);
}


namespace
{
	class HordeSendNowCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("HordeSendNow");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Send next level now");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_INTERFACE)));
			}
			virtual char const * Get_Description(void) const {
				return("Horde Defence: during a rest, marks you ready for the next level. It starts once every player has pressed it, and each player is paid for the seconds saved.");
			}

			virtual void Execute(void) const {
				if (!Can_Local_Send()) {
					Sound_Effect(Rule->ScoldSound);
					return;
				}
				OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::HORDE_SEND_NOW));
			}
	};
}


CommandClass const * Horde_Create_Send_Now_Command(void)
{
	return(new HordeSendNowCommandClass);
}


namespace
{
	class HordeVoteCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const {
				return("HordeVoteHarder");
			}
			virtual char const * Get_Display_Name(void) const {
				return("Vote to raise Horde difficulty");
			}
			virtual char const * Get_Category(void) const {
				return(Fetch_String((TXT_INTERFACE)));
			}
			virtual char const * Get_Description(void) const {
				return("Horde Defence: between levels, votes to raise the horde's difficulty one step. It goes up once every player still in has voted.");
			}

			virtual void Execute(void) const {
				if (!Horde::Request_Vote()) {
					Sound_Effect(Rule->ScoldSound);
				}
			}
	};
}


CommandClass const * Horde_Create_Vote_Command(void)
{
	return(new HordeVoteCommandClass);
}
