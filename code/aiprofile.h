/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 8 (profile-2440): pure-logic commander profile records, integer 25% EMA updates,
// pre-match expectation derivation, plain-English summaries, and AIMemory PROF serialization.

#pragma once

#include "aiblock.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace AIProfile {

	inline constexpr int RECORD_VERSION = 1;
	inline constexpr int FRAMES_PER_MINUTE = 900;
	inline constexpr int FRAMES_PER_10_MIN = 9000;
	inline constexpr int MATCH_RING_MAX = 16;
	inline constexpr int SIDES = 2;
	inline constexpr int SIDE_UNKNOWN_IDX = -1;
	inline constexpr int SIDE_GDI_IDX = 0;
	inline constexpr int SIDE_NOD_IDX = 1;
	inline constexpr int MAX_COMMANDERS_PER_SIDE = 8;
	inline constexpr int DEFAULT_COMMANDERS_PER_SIDE = 6;
	inline constexpr int COMPASS_COUNT = 8;
	inline constexpr int MAX_SEEN_IDS = 1024;
	inline constexpr int MAX_OWN_HARVESTERS = 128;
	inline constexpr int INFLUENCE_CAP = 30;

	// Skirmish setup seat choices for commander memory.
	inline constexpr int CMD_CHOICE_AUTO = -1;
	inline constexpr int CMD_CHOICE_GENERIC = -2;

	enum Approach {
		APPROACH_NONE = -1,
		APPROACH_FRONT = 0,
		APPROACH_LEFT = 1,
		APPROACH_RIGHT = 2,
		APPROACH_BEHIND = 3,
		APPROACH_AIR = 4,
		APPROACH_COUNT = 5
	};

	enum UnitBias {
		BIAS_NONE = 0,
		BIAS_INFANTRY = 1,
		BIAS_VEHICLE = 2,
		BIAS_AIRCRAFT = 3
	};

	struct Values
	{
		bool Enabled = true;				// [AI] AINewProfile
		bool CommanderNames = true;			// [AI] AICommanderNames
		bool ShowExpects = true;			// [AI] AIProfileShowExpects
		int MinFrames = 9000;				// [AI] AIProfileMinFrames (10 game minutes)
		int EarlyRaidFrames = 9000;			// [AI] AIProfileEarlyRaidFrames
		int BaseAttackCells = 22;			// [AI] AIProfileBaseAttackCells
		int AttackGapFrames = 900;			// [AI] AIProfileAttackGapFrames
		int LargeAttackUnits = 6;			// [AI] AIProfileLargeAttackUnits
		int LargeAttackWorth = 3500;		// [AI] AIProfileLargeAttackWorth
		int Influence1 = 10;				// [AI] AIProfileInfluence (1, 2, 3+ matches)
		int Influence2 = 20;
		int Influence3 = 30;
		int LevelScale[3] = { 0, 50, 100 };	// [AI] AIProfileLevelScale (Easy, Medium, Hard)
		int EarlyRushMin = 6;				// [AI] AIProfileEarlyRushMin
		int BiasPct = 45;					// [AI] AIProfileBiasPct
		int SpecialPct = 20;				// [AI] AIProfileSpecialPct
		int ApproachPct = 35;				// [AI] AIProfileApproachPct
		int WatchCells = 6;					// [AI] AIProfileWatchCells
		int FadeSightings = 4;				// [AI] AIProfileFadeSightings
		std::string CommandersGDI;			// [AI] AICommandersGDI
		std::string CommandersNod;			// [AI] AICommandersNod
	};

	// Whole-number player habits built exclusively from what computer units saw in skirmish matches.
	// Never records which start spot the player occupied.
	struct HabitRecord
	{
		int Matches = 0;
		int FirstAttackMin = -1;
		int FirstLargeAttackMin = -1;
		int AttacksPer10MinX10 = 0;
		int InfantryPct = 0;
		int VehiclePct = 0;
		int AircraftPct = 0;
		int ArtilleryPct = 0;
		int StealthPct = 0;
		int EngineerPct = 0;
		int ApproachPct[APPROACH_COUNT] = {};
		int SecondRefineryMin = -1;
		int ExtraYardsX10 = 0;
		int EarlyHarvRaidsX10 = 0;
		int DefencesPer10MinX10 = 0;
		int SuperweaponPct = 0;
		int SuperweaponMin = -1;
	};

	struct CommanderRecord
	{
		std::string Name;
		int Side = SIDE_GDI_IDX;
		int Wins = 0;			// Matches this commander won against the player
		int Losses = 0;			// Matches this commander lost to the player
		std::string LastPlayed;
		HabitRecord Habits;
	};

	struct Dossier
	{
		int Version = RECORD_VERSION;
		HabitRecord Overall;
		HabitRecord BySide[SIDES];
		CommanderRecord Commanders[SIDES][MAX_COMMANDERS_PER_SIDE];
		int CommanderCount[SIDES] = {};
		std::vector<uint64_t> MatchIds;
	};

	// One match's pooled seen-only observation ready to fold into HabitRecord(s).
	struct MatchObservation
	{
		int MatchFrames = 0;
		int PlayerSide = SIDE_UNKNOWN_IDX;
		int FirstAttackMin = -1;
		int FirstAttackCompass = -1;
		int FirstLargeAttackMin = -1;
		int AttacksPer10MinX10 = 0;
		bool HasSeenUnits = false;
		int InfantryPct = 0;
		int VehiclePct = 0;
		int AircraftPct = 0;
		int ArtilleryPct = 0;
		int StealthPct = 0;
		int EngineerPct = 0;
		bool HasApproach = false;
		int ApproachPct[APPROACH_COUNT] = {};
		int DominantCompass = -1;
		int SecondRefineryMin = -1;
		int ExtraYardsX10 = 0;
		int EarlyHarvRaidsX10 = 0;
		int DefencesPer10MinX10 = 0;
		bool SawSuperweapon = false;
		int SuperweaponMin = -1;
	};

	// Pre-match expectations handed once into PROF before frame 0.
	struct Expectations
	{
		int RemembersMatches = 0;
		int InfluencePct = 0;			// 0 .. 30
		int ExpectedApproach = APPROACH_NONE;
		int EarlyAttackMin = -1;
		int UnitBias = BIAS_NONE;
		bool ExpectsRaid = false;
		bool ExpectsAir = false;
		bool ExpectsStealth = false;
		bool ExpectsArtillery = false;
		bool ExpectsEngineers = false;
		bool ExpectsSuperweapon = false;
	};

	// Per-house AIMemory PROF state: pre-match handover + in-match seen-only observation accumulators.
	struct HouseMemory
	{
		int Active = 0;
		uint32_t MatchIdLo = 0;
		uint32_t MatchIdHi = 0;
		int CommanderSide = SIDE_GDI_IDX;
		int CommanderIndex = -1;		// -1 = pooled generic, 0..N-1 = named commander index
		int PlayerHouse = -1;			// HeapID of human opponent house, -1 if disabled
		int PlayerSide = SIDE_UNKNOWN_IDX;
		int HomeX = -1;
		int HomeY = -1;
		Expectations Expect;

		// Gentle early handover tracking (fades as InMatchEvidence reaches FadeSightings).
		int InMatchEvidence = 0;
		int LastSightFrame = -1;
		int WatchSide = -1;
		int WatchMoves = 0;
		int WeightNudges = 0;

		// Seen-only observation accumulators for this computer seat.
		int FirstAttackFrame = -1;
		int FirstAttackCompass = -1;
		int FirstLargeAttackFrame = -1;
		int LastAttackFrame = -1;
		int AttacksCount = 0;
		int IncidentUnits = 0;
		int IncidentWorth = 0;
		int AttackAirWorth = 0;
		int AttackOctantWorth[COMPASS_COUNT] = {};
		int FoundEnemyBase = 0;
		int EnemyBaseX = -1;
		int EnemyBaseY = -1;

		int SeenInfantry = 0;
		int SeenVehicles = 0;
		int SeenAircraft = 0;
		int SeenArtillery = 0;
		int SeenStealth = 0;
		int SeenEngineers = 0;
		int SeenRefineries = 0;
		int SecondRefineryFrame = -1;
		int SeenConYards = 0;
		int SeenDefencesAndWalls = 0;
		int SeenWallOverlayPeak = 0;
		int FirstSuperweaponFrame = -1;
		int EarlyHarvestersLost = 0;

		std::vector<int> SeenIds;			// Sorted unique object IDs of player units/buildings already tallied
		std::vector<int> IncidentIds;		// Sorted unique attacker IDs in the current base-attack incident
	};

	inline char const * Default_Commander_Name(int side, int index)
	{
		static char const * const gdi[DEFAULT_COMMANDERS_PER_SIDE] = {
			"Col. Traynor",
			"Cdr. Mercer",
			"Maj. Novak",
			"Col. Sundiata",
			"Lt. Col. Reyes",
			"Cdr. Halvorsen"
		};
		static char const * const nod[DEFAULT_COMMANDERS_PER_SIDE] = {
			"Brother Malachi",
			"Sister Vesper",
			"Brother Drakov",
			"Cdr. Gideon",
			"Sub-Cdr. Kael",
			"Gen. Moros"
		};
		if (index < 0 || index >= DEFAULT_COMMANDERS_PER_SIDE) {
			return("");
		}
		return(side == SIDE_NOD_IDX ? nod[index] : gdi[index]);
	}

	/// Gives the current name for one a dossier saved before two Nod commanders were retitled; other names pass unchanged.
	inline std::string Retitled_Commander_Name(std::string const & saved)
	{
		if (saved == "Confessor Drakov") {
			return("Brother Drakov");
		}
		if (saved == "Legate Moros") {
			return("Gen. Moros");
		}
		return(saved);
	}

	inline std::string Trim_Text(std::string const & text)
	{
		size_t first = 0;
		while (first < text.size() && (unsigned char)text[first] <= ' ') {
			first++;
		}
		size_t last = text.size();
		while (last > first && (unsigned char)text[last - 1] <= ' ') {
			last--;
		}
		return(text.substr(first, last - first));
	}

	inline void Parse_Ints(char const * csv, int * out, int count)
	{
		if (csv == nullptr || csv[0] == '\0' || out == nullptr || count <= 0) {
			return;
		}
		std::string const raw(csv);
		size_t pos = 0;
		int idx = 0;
		while (pos <= raw.size() && idx < count) {
			size_t const comma = raw.find(',', pos);
			std::string const part = Trim_Text(comma == std::string::npos ? raw.substr(pos) : raw.substr(pos, comma - pos));
			if (!part.empty()) {
				out[idx] = std::atoi(part.c_str());
			}
			idx++;
			if (comma == std::string::npos) {
				break;
			}
			pos = comma + 1;
		}
	}

	inline void Parse_Commander_Names(char const * csv, int side, std::vector<std::string> & out)
	{
		out.clear();
		if (csv != nullptr && csv[0] != '\0') {
			std::string raw(csv);
			size_t pos = 0;
			while (pos <= raw.size() && (int)out.size() < MAX_COMMANDERS_PER_SIDE) {
				size_t comma = raw.find(',', pos);
				std::string part = comma == std::string::npos ? raw.substr(pos) : raw.substr(pos, comma - pos);
				part = Trim_Text(part);
				if (!part.empty()) {
					out.push_back(part);
				}
				if (comma == std::string::npos) {
					break;
				}
				pos = comma + 1;
			}
		}
		if (out.empty()) {
			for (int i = 0; i < DEFAULT_COMMANDERS_PER_SIDE; i++) {
				out.push_back(Default_Commander_Name(side, i));
			}
		}
	}

	inline void Ensure_Roster(Dossier & dossier, char const * gdi_csv = nullptr, char const * nod_csv = nullptr)
	{
		char const * csvs[SIDES] = { gdi_csv, nod_csv };
		for (int side = 0; side < SIDES; side++) {
			std::vector<std::string> names;
			Parse_Commander_Names(csvs[side], side, names);
			dossier.CommanderCount[side] = std::min((int)names.size(), MAX_COMMANDERS_PER_SIDE);
			for (int i = 0; i < dossier.CommanderCount[side]; i++) {
				dossier.Commanders[side][i].Side = side;
				if (dossier.Commanders[side][i].Name.empty() || csvs[side] != nullptr) {
					dossier.Commanders[side][i].Name = names[i];
				}
			}
		}
	}

	inline char const * Approach_Name(int approach)
	{
		static char const * const names[APPROACH_COUNT] = {
			"front", "left", "right", "behind", "air"
		};
		return(approach >= 0 && approach < APPROACH_COUNT ? names[approach] : "none");
	}

	inline char const * Approach_Phrase(int approach)
	{
		switch (approach) {
			case APPROACH_FRONT: return("direct front pushes");
			case APPROACH_LEFT: return("left-flank attacks");
			case APPROACH_RIGHT: return("right-flank attacks");
			case APPROACH_BEHIND: return("rear attacks");
			case APPROACH_AIR: return("air attacks");
			default: return("varied approaches");
		}
	}

	inline char const * Compass_Name(int side)
	{
		static char const * const names[COMPASS_COUNT] = {
			"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"
		};
		return(side >= 0 && side < COMPASS_COUNT ? names[side] : "unknown");
	}

	inline char const * Bias_Name(int bias)
	{
		switch (bias) {
			case BIAS_INFANTRY: return("infantry");
			case BIAS_VEHICLE: return("armour");
			case BIAS_AIRCRAFT: return("aircraft");
			default: return("mixed");
		}
	}

	/// Screen-compass octant (0 north .. 7 north-west) of cell offset (dx, dy) from home; -1 if zero.
	inline int Compass_Of(int dx, int dy)
	{
		int64_t const sx = (int64_t)dx - dy;
		int64_t const sy = (int64_t)dx + dy;
		if (sx == 0 && sy == 0) {
			return(-1);
		}
		int64_t const ax = sx < 0 ? -sx : sx;
		int64_t const ay = sy < 0 ? -sy : sy;
		if (ax * 1000 <= ay * 414) {
			return(sy < 0 ? 0 : 4);
		}
		if (ay * 1000 <= ax * 414) {
			return(sx > 0 ? 2 : 6);
		}
		if (sx > 0) {
			return(sy < 0 ? 1 : 3);
		}
		return(sy > 0 ? 5 : 7);
	}

	inline void Compass_Vector(int side, int & dx, int & dy)
	{
		static int const xs[COMPASS_COUNT] = { -71, 0, 71, 100, 71, 0, -71, -100 };
		static int const ys[COMPASS_COUNT] = { -71, -100, -71, 0, 71, 100, 71, 0 };
		side = std::clamp(side, 0, COMPASS_COUNT - 1);
		dx = xs[side];
		dy = ys[side];
	}

	/// Relative ground/air approach direction of an attack at (attack_dx, attack_dy) from home,
	/// measured against the base-to-base vector (base_dx, base_dy) = (seen_enemy_base - home).
	inline int Classify_Approach(int base_dx, int base_dy, int attack_dx, int attack_dy, bool is_air)
	{
		if (is_air) {
			return(APPROACH_AIR);
		}
		if ((base_dx == 0 && base_dy == 0) || (attack_dx == 0 && attack_dy == 0)) {
			return(APPROACH_NONE);
		}
		int64_t const dot = (int64_t)base_dx * attack_dx + (int64_t)base_dy * attack_dy;
		int64_t const cross = (int64_t)base_dx * attack_dy - (int64_t)base_dy * attack_dx;
		int64_t const abs_cross = cross < 0 ? -cross : cross;
		if (dot >= 0 && abs_cross <= dot) {
			return(APPROACH_FRONT);
		}
		if (dot < 0 && abs_cross <= -dot) {
			return(APPROACH_BEHIND);
		}
		return(cross < 0 ? APPROACH_LEFT : APPROACH_RIGHT);
	}

	/// Converts a relative ground approach (FRONT/LEFT/RIGHT/BEHIND) back to a screen-compass octant
	/// given a reference forward vector (ref_dx, ref_dy) from home toward the expected opponent/center.
	inline int Approach_To_Compass(int approach, int ref_dx, int ref_dy)
	{
		if (ref_dx == 0 && ref_dy == 0) {
			return(-1);
		}
		switch (approach) {
			case APPROACH_FRONT:
				return(Compass_Of(ref_dx, ref_dy));
			case APPROACH_BEHIND:
				return(Compass_Of(-ref_dx, -ref_dy));
			case APPROACH_LEFT:
				return(Compass_Of(ref_dy, -ref_dx));
			case APPROACH_RIGHT:
				return(Compass_Of(-ref_dy, ref_dx));
			default:
				return(-1);
		}
	}

	/// Integer 25% exponential moving average: exact observation on match 1, (old * 3 + obs + 2) / 4 thereafter.
	inline int Ema_Update(int old_val, int obs, int prior_matches)
	{
		if (prior_matches <= 0) {
			return(obs);
		}
		return((old_val * 3 + obs + 2) / 4);
	}

	inline int Approach_Sum(HabitRecord const & habits)
	{
		int sum = 0;
		for (int i = 0; i < APPROACH_COUNT; i++) {
			sum += std::max(0, habits.ApproachPct[i]);
		}
		return(sum);
	}

	inline int Unit_Mix_Sum(HabitRecord const & habits)
	{
		return(std::max(0, habits.InfantryPct) + std::max(0, habits.VehiclePct) + std::max(0, habits.AircraftPct));
	}

	/// Folds one match's pooled seen-only observation into a HabitRecord using integer 25% EMA.
	inline void Fold_Observation(HabitRecord & habits, MatchObservation const & obs)
	{
		int const prior = habits.Matches;
		int const match_min = std::max(1, obs.MatchFrames / FRAMES_PER_MINUTE);

		if (obs.FirstAttackMin >= 0) {
			habits.FirstAttackMin = habits.FirstAttackMin < 0
				? obs.FirstAttackMin
				: Ema_Update(habits.FirstAttackMin, obs.FirstAttackMin, prior);
		} else if (habits.FirstAttackMin >= 0) {
			int const quiet_min = std::max(habits.FirstAttackMin + 4, match_min);
			habits.FirstAttackMin = Ema_Update(habits.FirstAttackMin, quiet_min, prior);
		}

		if (obs.FirstLargeAttackMin >= 0) {
			habits.FirstLargeAttackMin = habits.FirstLargeAttackMin < 0
				? obs.FirstLargeAttackMin
				: Ema_Update(habits.FirstLargeAttackMin, obs.FirstLargeAttackMin, prior);
		} else if (habits.FirstLargeAttackMin >= 0) {
			int const quiet_min = std::max(habits.FirstLargeAttackMin + 4, match_min);
			habits.FirstLargeAttackMin = Ema_Update(habits.FirstLargeAttackMin, quiet_min, prior);
		}

		habits.AttacksPer10MinX10 = Ema_Update(habits.AttacksPer10MinX10, std::max(0, obs.AttacksPer10MinX10), prior);

		if (obs.HasSeenUnits) {
			int const unit_prior = Unit_Mix_Sum(habits) > 0 ? prior : 0;
			habits.InfantryPct = std::clamp(Ema_Update(habits.InfantryPct, obs.InfantryPct, unit_prior), 0, 100);
			habits.VehiclePct = std::clamp(Ema_Update(habits.VehiclePct, obs.VehiclePct, unit_prior), 0, 100);
			habits.AircraftPct = std::clamp(Ema_Update(habits.AircraftPct, obs.AircraftPct, unit_prior), 0, 100);
			habits.ArtilleryPct = std::clamp(Ema_Update(habits.ArtilleryPct, obs.ArtilleryPct, unit_prior), 0, 100);
			habits.StealthPct = std::clamp(Ema_Update(habits.StealthPct, obs.StealthPct, unit_prior), 0, 100);
			habits.EngineerPct = std::clamp(Ema_Update(habits.EngineerPct, obs.EngineerPct, unit_prior), 0, 100);
		}

		if (obs.HasApproach) {
			int const app_prior = Approach_Sum(habits) > 0 ? prior : 0;
			for (int i = 0; i < APPROACH_COUNT; i++) {
				habits.ApproachPct[i] = std::clamp(Ema_Update(habits.ApproachPct[i], obs.ApproachPct[i], app_prior), 0, 100);
			}
		}

		if (obs.SecondRefineryMin >= 0) {
			habits.SecondRefineryMin = habits.SecondRefineryMin < 0
				? obs.SecondRefineryMin
				: Ema_Update(habits.SecondRefineryMin, obs.SecondRefineryMin, prior);
		}

		habits.ExtraYardsX10 = Ema_Update(habits.ExtraYardsX10, std::max(0, obs.ExtraYardsX10), prior);
		habits.EarlyHarvRaidsX10 = Ema_Update(habits.EarlyHarvRaidsX10, std::max(0, obs.EarlyHarvRaidsX10), prior);
		habits.DefencesPer10MinX10 = Ema_Update(habits.DefencesPer10MinX10, std::max(0, obs.DefencesPer10MinX10), prior);

		habits.SuperweaponPct = std::clamp(Ema_Update(habits.SuperweaponPct, obs.SawSuperweapon ? 100 : 0, prior), 0, 100);
		if (obs.SawSuperweapon && obs.SuperweaponMin >= 0) {
			habits.SuperweaponMin = habits.SuperweaponMin < 0
				? obs.SuperweaponMin
				: Ema_Update(habits.SuperweaponMin, obs.SuperweaponMin, prior);
		}

		habits.Matches = prior + 1;
	}

	/// Pools seen-only HouseMemory records across participating computer seats (or one named commander's seats).
	inline MatchObservation Pool_Observations(std::vector<HouseMemory const *> const & seats, int match_frames, int player_side)
	{
		MatchObservation obs;
		obs.MatchFrames = std::max(0, match_frames);
		obs.PlayerSide = player_side;
		if (seats.empty()) {
			return(obs);
		}

		int first_attack_frame = -1;
		int first_attack_compass = -1;
		int first_large_frame = -1;
		int total_attacks = 0;
		int max_infantry = 0;
		int max_vehicles = 0;
		int max_aircraft = 0;
		int max_artillery = 0;
		int max_stealth = 0;
		int max_engineers = 0;
		int max_refineries = 0;
		int second_ref_frame = -1;
		int max_conyards = 0;
		int max_defences = 0;
		int first_super_frame = -1;
		int total_early_raids = 0;

		int64_t app_worth[APPROACH_COUNT] = {};
		int64_t compass_worth[COMPASS_COUNT] = {};

		for (HouseMemory const * mem : seats) {
			if (mem == nullptr || !mem->Active) {
				continue;
			}
			if (mem->FirstAttackFrame >= 0 && (first_attack_frame < 0 || mem->FirstAttackFrame < first_attack_frame)) {
				first_attack_frame = mem->FirstAttackFrame;
				first_attack_compass = mem->FirstAttackCompass;
			}
			if (mem->FirstLargeAttackFrame >= 0 && (first_large_frame < 0 || mem->FirstLargeAttackFrame < first_large_frame)) {
				first_large_frame = mem->FirstLargeAttackFrame;
			}
			total_attacks += std::max(0, mem->AttacksCount);

			// Multiple computers may see the same player army or base; take the max seen across seats when pooling
			// unique counts per seat, while attacks and lost own-harvesters sum across targeted seats.
			max_infantry = std::max(max_infantry, mem->SeenInfantry);
			max_vehicles = std::max(max_vehicles, mem->SeenVehicles);
			max_aircraft = std::max(max_aircraft, mem->SeenAircraft);
			max_artillery = std::max(max_artillery, mem->SeenArtillery);
			max_stealth = std::max(max_stealth, mem->SeenStealth);
			max_engineers = std::max(max_engineers, mem->SeenEngineers);
			max_refineries = std::max(max_refineries, mem->SeenRefineries);
			if (mem->SecondRefineryFrame >= 0 && (second_ref_frame < 0 || mem->SecondRefineryFrame < second_ref_frame)) {
				second_ref_frame = mem->SecondRefineryFrame;
			}
			max_conyards = std::max(max_conyards, mem->SeenConYards);
			max_defences = std::max(max_defences, mem->SeenDefencesAndWalls);
			if (mem->FirstSuperweaponFrame >= 0 && (first_super_frame < 0 || mem->FirstSuperweaponFrame < first_super_frame)) {
				first_super_frame = mem->FirstSuperweaponFrame;
			}
			total_early_raids += std::max(0, mem->EarlyHarvestersLost);

			app_worth[APPROACH_AIR] += std::max(0, mem->AttackAirWorth);
			for (int oct = 0; oct < COMPASS_COUNT; oct++) {
				int const w = std::max(0, mem->AttackOctantWorth[oct]);
				compass_worth[oct] += w;
				if (w > 0 && mem->FoundEnemyBase && mem->HomeX >= 0 && mem->HomeY >= 0) {
					int adx = 0;
					int ady = 0;
					Compass_Vector(oct, adx, ady);
					int const rel = Classify_Approach(mem->EnemyBaseX - mem->HomeX, mem->EnemyBaseY - mem->HomeY, adx, ady, false);
					if (rel >= 0 && rel < APPROACH_COUNT) {
						app_worth[rel] += w;
					}
				}
			}
		}

		int const seat_count = std::max(1, (int)seats.size());
		int const frames = std::max(FRAMES_PER_MINUTE, obs.MatchFrames);

		obs.FirstAttackMin = first_attack_frame >= 0 ? first_attack_frame / FRAMES_PER_MINUTE : -1;
		obs.FirstAttackCompass = first_attack_compass;
		obs.FirstLargeAttackMin = first_large_frame >= 0 ? first_large_frame / FRAMES_PER_MINUTE : -1;
		// Attacks per seat per 10 game minutes, in whole tenths.
		obs.AttacksPer10MinX10 = (int)(((int64_t)total_attacks * FRAMES_PER_10_MIN * 10 + (int64_t)frames * seat_count / 2) / ((int64_t)frames * seat_count));

		int const total_units = max_infantry + max_vehicles + max_aircraft;
		if (total_units > 0) {
			obs.HasSeenUnits = true;
			obs.InfantryPct = (max_infantry * 100 + total_units / 2) / total_units;
			obs.VehiclePct = (max_vehicles * 100 + total_units / 2) / total_units;
			obs.AircraftPct = (max_aircraft * 100 + total_units / 2) / total_units;
			obs.ArtilleryPct = std::min(100, (max_artillery * 100 + total_units / 2) / total_units);
			obs.StealthPct = std::min(100, (max_stealth * 100 + total_units / 2) / total_units);
			obs.EngineerPct = std::min(100, (max_engineers * 100 + total_units / 2) / total_units);
		}

		int64_t total_app = 0;
		for (int i = 0; i < APPROACH_COUNT; i++) {
			total_app += app_worth[i];
		}
		if (total_app > 0) {
			obs.HasApproach = true;
			for (int i = 0; i < APPROACH_COUNT; i++) {
				obs.ApproachPct[i] = (int)((app_worth[i] * 100 + total_app / 2) / total_app);
			}
		}

		int best_compass = -1;
		for (int oct = 0; oct < COMPASS_COUNT; oct++) {
			if (compass_worth[oct] > 0 && (best_compass < 0 || compass_worth[oct] > compass_worth[best_compass])) {
				best_compass = oct;
			}
		}
		obs.DominantCompass = best_compass >= 0 ? best_compass : first_attack_compass;

		obs.SecondRefineryMin = second_ref_frame >= 0 ? second_ref_frame / FRAMES_PER_MINUTE : -1;
		obs.ExtraYardsX10 = std::max(0, max_conyards - 1) * 10;
		obs.EarlyHarvRaidsX10 = total_early_raids * 10;
		obs.DefencesPer10MinX10 = (int)(((int64_t)max_defences * FRAMES_PER_10_MIN * 10 + frames / 2) / frames);
		obs.SawSuperweapon = first_super_frame >= 0;
		obs.SuperweaponMin = first_super_frame >= 0 ? first_super_frame / FRAMES_PER_MINUTE : -1;
		return(obs);
	}

	inline bool Has_Match_Id(Dossier const & dossier, uint64_t id)
	{
		if (id == 0) {
			return(false);
		}
		for (uint64_t entry : dossier.MatchIds) {
			if (entry == id) {
				return(true);
			}
		}
		return(false);
	}

	inline void Push_Match_Id(Dossier & dossier, uint64_t id)
	{
		if (id == 0 || Has_Match_Id(dossier, id)) {
			return;
		}
		while ((int)dossier.MatchIds.size() >= MATCH_RING_MAX) {
			dossier.MatchIds.erase(dossier.MatchIds.begin());
		}
		dossier.MatchIds.push_back(id);
	}

	inline uint64_t Make_Match_Id(uint32_t lo, uint32_t hi)
	{
		return(((uint64_t)hi << 32) | (uint64_t)lo);
	}

	inline void Split_Match_Id(uint64_t id, uint32_t & lo, uint32_t & hi)
	{
		lo = (uint32_t)(id & 0xFFFFFFFFu);
		hi = (uint32_t)((id >> 32) & 0xFFFFFFFFu);
	}

	/// Deterministic non-zero 64-bit match identity constructed once at skirmish start.
	inline uint64_t Generate_Match_Id(Dossier const & dossier, char const * map_name, uint32_t scen_seed, int player_side, int seat_count, uint32_t seat_signature)
	{
		uint64_t hash = 14695981039346656037ull;
		auto mix_byte = [&](uint8_t b) {
			hash ^= (uint64_t)b;
			hash *= 1099511628211ull;
		};
		auto mix_u32 = [&](uint32_t v) {
			mix_byte((uint8_t)(v & 0xFFu));
			mix_byte((uint8_t)((v >> 8) & 0xFFu));
			mix_byte((uint8_t)((v >> 16) & 0xFFu));
			mix_byte((uint8_t)((v >> 24) & 0xFFu));
		};
		if (map_name != nullptr) {
			for (char const * p = map_name; *p != '\0'; ++p) {
				mix_byte((uint8_t)*p);
			}
		}
		mix_u32(scen_seed);
		mix_u32((uint32_t)(player_side + 8));
		mix_u32((uint32_t)seat_count);
		mix_u32(seat_signature);
		mix_u32((uint32_t)dossier.Overall.Matches);
		mix_u32((uint32_t)dossier.MatchIds.size());
		if (!dossier.MatchIds.empty()) {
			uint64_t const last = dossier.MatchIds.back();
			mix_u32((uint32_t)(last & 0xFFFFFFFFu));
			mix_u32((uint32_t)(last >> 32));
		}
		if (hash == 0) {
			hash = 1;
		}
		while (Has_Match_Id(dossier, hash)) {
			hash += 0x9E3779B97F4A7C15ull;
			if (hash == 0) {
				hash = 1;
			}
		}
		return(hash);
	}

	/// Picks the HabitRecord that informs a computer seat before match start:
	/// - Named commander (`commander_index >= 0` when `values.CommanderNames` is on): uses that commander's own Habits.
	/// - Pooled generic (`commander_index < 0` or `!values.CommanderNames`): uses player's fixed-side record when present, else Overall.
	inline HabitRecord const & Select_Habits_For_Seat(Dossier const & dossier, int commander_side, int commander_index, int player_side, Values const & values)
	{
		if (values.CommanderNames && commander_side >= 0 && commander_side < SIDES
			&& commander_index >= 0 && commander_index < dossier.CommanderCount[commander_side]) {
			return(dossier.Commanders[commander_side][commander_index].Habits);
		}
		if (player_side >= 0 && player_side < SIDES && dossier.BySide[player_side].Matches > 0) {
			return(dossier.BySide[player_side]);
		}
		return(dossier.Overall);
	}

	inline uint64_t Mix_Commander_Seed(uint64_t seed, uint64_t a, uint64_t b)
	{
		uint64_t z = seed ^ (a * 0x9E3779B97F4A7C15ull) ^ (b * 0xBF58476D1CE4E5B9ull);
		z += 0x9E3779B97F4A7C15ull;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return(z ^ (z >> 31));
	}

	/// Chooses which commander index (`0..count-1`, or `-1` for generic) fills a seat when `choice == CMD_CHOICE_AUTO`.
	/// Picks pseudo-randomly from `seed_hash` while avoiding duplicates across seats on the same side until all callsigns are taken.
	inline int Resolve_Commander_Choice(Dossier const & dossier, int commander_side, int choice, unsigned used_mask, int seat_ordinal, Values const & values, uint64_t seed_hash = 0)
	{
		if (!values.CommanderNames || choice == CMD_CHOICE_GENERIC || commander_side < 0 || commander_side >= SIDES) {
			return(-1);
		}
		int const count = std::clamp(dossier.CommanderCount[commander_side], 0, MAX_COMMANDERS_PER_SIDE);
		if (count <= 0) {
			return(-1);
		}
		if (choice >= 0 && choice < count) {
			return(choice);
		}
		int avail[MAX_COMMANDERS_PER_SIDE];
		int avail_count = 0;
		for (int idx = 0; idx < count; idx++) {
			if ((used_mask & (1u << idx)) == 0) {
				avail[avail_count++] = idx;
			}
		}
		uint64_t const h = Mix_Commander_Seed(seed_hash, (uint64_t)std::max(0, seat_ordinal), (uint64_t)(commander_side + 1));
		if (avail_count > 0) {
			return(avail[(int)(h % (uint64_t)avail_count)]);
		}
		return((int)(h % (uint64_t)count));
	}

	/// Converts a HabitRecord into compact whole-number pre-match expectations for a computer at `level` (0=Easy, 1=Medium, 2=Hard).
	inline Expectations Derive_Expectations(HabitRecord const & habits, int level, Values const & values)
	{
		Expectations exp;
		exp.RemembersMatches = std::max(0, habits.Matches);
		if (!values.Enabled || habits.Matches <= 0) {
			return(exp);
		}

		int base_inf = 0;
		if (habits.Matches == 1) {
			base_inf = values.Influence1;
		} else if (habits.Matches == 2) {
			base_inf = values.Influence2;
		} else {
			base_inf = values.Influence3;
		}
		base_inf = std::clamp(base_inf, 0, INFLUENCE_CAP);
		int const lvl = std::clamp(level, 0, 2);
		int const scale = std::clamp(values.LevelScale[lvl], 0, 100);
		exp.InfluencePct = std::clamp((base_inf * scale + 50) / 100, 0, INFLUENCE_CAP);

		int best_app = APPROACH_NONE;
		for (int i = 0; i < APPROACH_COUNT; i++) {
			if (habits.ApproachPct[i] >= std::max(1, values.ApproachPct)
				&& (best_app < 0 || habits.ApproachPct[i] > habits.ApproachPct[best_app])) {
				best_app = i;
			}
		}
		exp.ExpectedApproach = best_app;

		if (habits.FirstAttackMin >= 0 && habits.FirstAttackMin <= std::max(1, values.EarlyRushMin)) {
			exp.EarlyAttackMin = habits.FirstAttackMin;
		}

		int const bias_min = std::max(1, values.BiasPct);
		if (habits.AircraftPct >= bias_min && habits.AircraftPct >= habits.VehiclePct && habits.AircraftPct >= habits.InfantryPct) {
			exp.UnitBias = BIAS_AIRCRAFT;
		} else if (habits.VehiclePct >= bias_min && habits.VehiclePct >= habits.InfantryPct) {
			exp.UnitBias = BIAS_VEHICLE;
		} else if (habits.InfantryPct >= bias_min) {
			exp.UnitBias = BIAS_INFANTRY;
		}

		int const special_min = std::max(1, values.SpecialPct);
		exp.ExpectsRaid = habits.EarlyHarvRaidsX10 >= 7;
		exp.ExpectsAir = habits.AircraftPct >= special_min || exp.ExpectedApproach == APPROACH_AIR;
		exp.ExpectsStealth = habits.StealthPct >= special_min;
		exp.ExpectsArtillery = habits.ArtilleryPct >= special_min;
		exp.ExpectsEngineers = habits.EngineerPct >= 10;
		exp.ExpectsSuperweapon = habits.SuperweaponPct >= 40;
		return(exp);
	}

	/// Current profile influence (0..30%), fading linearly to 0 as Stage 5/6 in-match sightings accumulate.
	inline int Effective_Influence(Expectations const & exp, int in_match_evidence, Values const & values)
	{
		if (!values.Enabled || exp.InfluencePct <= 0) {
			return(0);
		}
		int const fade = std::max(1, values.FadeSightings);
		int const ev = std::max(0, in_match_evidence);
		if (ev >= fade) {
			return(0);
		}
		return(std::clamp((exp.InfluencePct * (fade - ev)) / fade, 0, INFLUENCE_CAP));
	}

	/// Gentle bounded dual-use early team-weight nudge. Single-purpose pure-AA teams wait for actual air sightings.
	inline int Dual_Use_Weight(int base_weight, Expectations const & exp, int in_match_evidence, Values const & values,
		bool is_defence_pick, bool hits_air, bool hits_ground, bool anti_armour, bool anti_infantry)
	{
		if (base_weight <= 0) {
			return(base_weight);
		}
		int const inf = Effective_Influence(exp, in_match_evidence, values);
		if (inf <= 0) {
			return(base_weight);
		}
		// Pure single-purpose anti-air counters never build early from profile memory alone.
		if (hits_air && !hits_ground) {
			return(base_weight);
		}

		int delta_pct = 0;
		if (exp.ExpectsAir && hits_air && hits_ground) {
			delta_pct += inf;
		}
		if ((exp.EarlyAttackMin >= 0 || exp.ExpectsRaid) && is_defence_pick && hits_ground) {
			delta_pct = std::max(delta_pct, inf);
		}
		if (exp.UnitBias == BIAS_VEHICLE && anti_armour && hits_ground) {
			delta_pct = std::max(delta_pct, (inf * 2 + 1) / 3);
		} else if (exp.UnitBias == BIAS_INFANTRY && anti_infantry && hits_ground) {
			delta_pct = std::max(delta_pct, (inf * 2 + 1) / 3);
		}
		if ((exp.ExpectsStealth || exp.ExpectsEngineers) && is_defence_pick && anti_infantry && hits_ground) {
			delta_pct = std::max(delta_pct, (inf + 1) / 2);
		}

		delta_pct = std::clamp(delta_pct, 0, INFLUENCE_CAP);
		if (delta_pct == 0) {
			return(base_weight);
		}
		int const adjusted = (int)(((int64_t)base_weight * (100 + delta_pct) + 50) / 100);
		return(std::max(1, adjusted));
	}

	/// Folds a completed skirmish match into Overall, BySide (if valid), and each participating named commander,
	/// guarded by the 16-entry MatchId ring buffer and MinFrames threshold. Returns true when memory was updated.
	inline bool Record_Match(Dossier & dossier, uint64_t match_id, int match_frames, int player_side, bool player_won,
		char const * when_str, MatchObservation const & pooled_obs,
		std::vector<int> const & cmd_sides, std::vector<int> const & cmd_indices,
		std::vector<MatchObservation> const & cmd_obs, Values const & values)
	{
		if (!values.Enabled || match_id == 0 || match_frames < std::max(1, values.MinFrames)) {
			return(false);
		}
		if (Has_Match_Id(dossier, match_id)) {
			return(false);
		}

		Fold_Observation(dossier.Overall, pooled_obs);
		if (player_side >= 0 && player_side < SIDES) {
			Fold_Observation(dossier.BySide[player_side], pooled_obs);
		}

		bool updated_cmd[SIDES][MAX_COMMANDERS_PER_SIDE] = {};
		for (size_t i = 0; i < cmd_sides.size() && i < cmd_indices.size(); i++) {
			int const side = cmd_sides[i];
			int const idx = cmd_indices[i];
			if (side < 0 || side >= SIDES || idx < 0 || idx >= dossier.CommanderCount[side] || updated_cmd[side][idx]) {
				continue;
			}
			updated_cmd[side][idx] = true;
			CommanderRecord & cmd = dossier.Commanders[side][idx];
			if (player_won) {
				cmd.Losses++;
			} else {
				cmd.Wins++;
			}
			if (when_str != nullptr && when_str[0] != '\0') {
				cmd.LastPlayed = when_str;
			}
			MatchObservation const & obs = i < cmd_obs.size() ? cmd_obs[i] : pooled_obs;
			Fold_Observation(cmd.Habits, obs);
		}

		Push_Match_Id(dossier, match_id);
		return(true);
	}

	inline std::string Primary_Expectation_Clause(Expectations const & exp)
	{
		if (exp.RemembersMatches <= 0) {
			return(std::string());
		}
		if (exp.InfluencePct <= 0) {
			return("Easy AI does not act on prior habits.");
		}
		if (exp.ExpectsAir) {
			return("Expects air attacks.");
		}
		if (exp.ExpectsRaid) {
			return("Expects early harvester raids.");
		}
		if (exp.EarlyAttackMin >= 0) {
			char buf[64];
			std::snprintf(buf, sizeof(buf), "Expects early pressure around minute %d.", exp.EarlyAttackMin);
			return(buf);
		}
		if (exp.ExpectedApproach >= 0 && exp.ExpectedApproach < APPROACH_COUNT) {
			char buf[64];
			std::snprintf(buf, sizeof(buf), "Expects %s.", Approach_Phrase(exp.ExpectedApproach));
			return(buf);
		}
		if (exp.ExpectsStealth) {
			return("Expects stealth units.");
		}
		if (exp.ExpectsArtillery) {
			return("Expects long-range artillery.");
		}
		if (exp.UnitBias == BIAS_VEHICLE) {
			return("Expects heavy armour.");
		}
		if (exp.UnitBias == BIAS_INFANTRY) {
			return("Expects infantry waves.");
		}
		if (exp.ExpectsSuperweapon) {
			return("Expects late superweapons.");
		}
		return("Expects a balanced build.");
	}

	/// Plain-English line for the skirmish setup screen under each computer seat.
	inline std::string Format_Setup_Line(Expectations const & exp, bool remember_on, bool show_expects, bool named_commander)
	{
		if (!remember_on) {
			return("Habit memory is turned off in Options.");
		}
		if (exp.RemembersMatches <= 0) {
			return(named_commander ? "Fresh commander: no prior matches." : "No prior matches recorded.");
		}
		char head[64];
		std::snprintf(head, sizeof(head), "Remembers you: %d %s.",
			exp.RemembersMatches, exp.RemembersMatches == 1 ? "match" : "matches");
		if (!show_expects) {
			return(head);
		}
		std::string const clause = Primary_Expectation_Clause(exp);
		if (clause.empty()) {
			return(head);
		}
		return(std::string(head) + " " + clause);
	}

	/// Plain-English score-screen moment line ("Noted: ...") naming what the computers observed this match.
	inline std::string Format_Score_Line(MatchObservation const & obs)
	{
		char buf[160];
		if (obs.EarlyHarvRaidsX10 >= 10) {
			int const raids = obs.EarlyHarvRaidsX10 / 10;
			std::snprintf(buf, sizeof(buf), "Noted: you raided %d %s before game minute 10",
				raids, raids == 1 ? "harvester" : "harvesters");
			return(buf);
		}
		if (obs.HasApproach && obs.ApproachPct[APPROACH_AIR] >= 40) {
			if (obs.FirstAttackMin >= 0) {
				std::snprintf(buf, sizeof(buf), "Noted: you struck by air around game minute %d", obs.FirstAttackMin);
			} else {
				std::snprintf(buf, sizeof(buf), "Noted: you leaned heavily on air strikes");
			}
			return(buf);
		}
		if (obs.FirstAttackMin >= 0 && obs.DominantCompass >= 0) {
			std::snprintf(buf, sizeof(buf), "Noted: you attacked from the %s around game minute %d",
				Compass_Name(obs.DominantCompass), obs.FirstAttackMin);
			return(buf);
		}
		if (obs.FirstAttackMin >= 0) {
			std::snprintf(buf, sizeof(buf), "Noted: you attacked around game minute %d", obs.FirstAttackMin);
			return(buf);
		}
		if (obs.SawSuperweapon && obs.SuperweaponMin >= 0) {
			std::snprintf(buf, sizeof(buf), "Noted: you fielded a superweapon around game minute %d", obs.SuperweaponMin);
			return(buf);
		}
		if (obs.HasSeenUnits) {
			if (obs.AircraftPct >= 35) {
				return("Noted: you fielded a strong air wing");
			}
			if (obs.StealthPct >= 25) {
				return("Noted: you fielded stealth forces");
			}
			if (obs.ArtilleryPct >= 25) {
				return("Noted: you shelled from long range with artillery");
			}
			if (obs.VehiclePct >= 55) {
				return("Noted: you favoured heavy vehicle columns");
			}
			if (obs.InfantryPct >= 55) {
				return("Noted: you favoured large infantry forces");
			}
		}
		if (obs.SecondRefineryMin >= 0) {
			std::snprintf(buf, sizeof(buf), "Noted: you expanded to a second refinery around game minute %d", obs.SecondRefineryMin);
			return(buf);
		}
		return("Noted: you played a measured defensive game");
	}

	/// Plain-English habit lines for the Commander Dossier screen.
	inline void Format_Dossier_Lines(HabitRecord const & habits, std::vector<std::string> & out)
	{
		out.clear();
		if (habits.Matches <= 0) {
			out.push_back("No eligible single-player skirmish matches recorded yet.");
			return;
		}
		char buf[160];
		if (habits.FirstAttackMin >= 0) {
			if (habits.FirstLargeAttackMin >= 0) {
				std::snprintf(buf, sizeof(buf), "First attack typically arrives around minute %d (major push around minute %d).",
					habits.FirstAttackMin, habits.FirstLargeAttackMin);
			} else {
				std::snprintf(buf, sizeof(buf), "First attack typically arrives around minute %d (%d.%d attacks per 10 min).",
					habits.FirstAttackMin, habits.AttacksPer10MinX10 / 10, habits.AttacksPer10MinX10 % 10);
			}
			out.push_back(buf);
		} else {
			out.push_back("Rarely attacks enemy bases directly.");
		}

		if (Unit_Mix_Sum(habits) > 0) {
			std::snprintf(buf, sizeof(buf), "Seen forces: %d%% infantry, %d%% vehicles, %d%% aircraft.",
				habits.InfantryPct, habits.VehiclePct, habits.AircraftPct);
			out.push_back(buf);

			std::string specials;
			if (habits.ArtilleryPct >= 15) {
				char part[48];
				std::snprintf(part, sizeof(part), "artillery (%d%%)", habits.ArtilleryPct);
				specials += part;
			}
			if (habits.StealthPct >= 15) {
				char part[48];
				std::snprintf(part, sizeof(part), "%sstealth (%d%%)", specials.empty() ? "" : ", ", habits.StealthPct);
				specials += part;
			}
			if (habits.EngineerPct >= 8) {
				char part[48];
				std::snprintf(part, sizeof(part), "%sengineers (%d%%)", specials.empty() ? "" : ", ", habits.EngineerPct);
				specials += part;
			}
			if (!specials.empty()) {
				out.push_back("Specialists spotted: " + specials + ".");
			}
		}

		if (Approach_Sum(habits) > 0) {
			int best = 0;
			for (int i = 1; i < APPROACH_COUNT; i++) {
				if (habits.ApproachPct[i] > habits.ApproachPct[best]) {
					best = i;
				}
			}
			std::snprintf(buf, sizeof(buf), "Favoured approach: %s (%d%%).",
				Approach_Phrase(best), habits.ApproachPct[best]);
			out.push_back(buf);
		}

		if (habits.SecondRefineryMin >= 0 || habits.ExtraYardsX10 >= 5) {
			if (habits.SecondRefineryMin >= 0 && habits.ExtraYardsX10 >= 5) {
				std::snprintf(buf, sizeof(buf), "Economy: second refinery seen around minute %d; averages %d.%d extra construction yards.",
					habits.SecondRefineryMin, habits.ExtraYardsX10 / 10, habits.ExtraYardsX10 % 10);
			} else if (habits.SecondRefineryMin >= 0) {
				std::snprintf(buf, sizeof(buf), "Economy: second refinery typically seen around minute %d.", habits.SecondRefineryMin);
			} else {
				std::snprintf(buf, sizeof(buf), "Economy: averages %d.%d extra construction yards.",
					habits.ExtraYardsX10 / 10, habits.ExtraYardsX10 % 10);
			}
			out.push_back(buf);
		}

		if (habits.EarlyHarvRaidsX10 >= 5) {
			std::snprintf(buf, sizeof(buf), "Harvester pressure: averages %d.%d early harvester kills before minute 10.",
				habits.EarlyHarvRaidsX10 / 10, habits.EarlyHarvRaidsX10 % 10);
			out.push_back(buf);
		}

		if (habits.DefencesPer10MinX10 >= 10) {
			std::snprintf(buf, sizeof(buf), "Fortifications: %d.%d defences and wall segments spotted per 10 minutes.",
				habits.DefencesPer10MinX10 / 10, habits.DefencesPer10MinX10 % 10);
			out.push_back(buf);
		}

		if (habits.SuperweaponPct >= 25) {
			if (habits.SuperweaponMin >= 0) {
				std::snprintf(buf, sizeof(buf), "Superweapons seen in %d%% of matches (typically around minute %d).",
					habits.SuperweaponPct, habits.SuperweaponMin);
			} else {
				std::snprintf(buf, sizeof(buf), "Superweapons seen in %d%% of matches.", habits.SuperweaponPct);
			}
			out.push_back(buf);
		}
	}

	inline bool Has_Sorted_Id(std::vector<int> const & ids, int id)
	{
		auto it = std::lower_bound(ids.begin(), ids.end(), id);
		return(it != ids.end() && *it == id);
	}

	inline bool Insert_Sorted_Id(std::vector<int> & ids, int id, int cap)
	{
		if (id < 0) {
			return(false);
		}
		auto it = std::lower_bound(ids.begin(), ids.end(), id);
		if (it != ids.end() && *it == id) {
			return(false);
		}
		if ((int)ids.size() >= cap) {
			return(false);
		}
		ids.insert(it, id);
		return(true);
	}

	/// Records a seen enemy attacker near this computer's base into HouseMemory.
	inline void Note_Base_Attack_Unit(HouseMemory & mem, int frame, int attacker_id, int worth, int dx, int dy, bool is_air, Values const & values)
	{
		if (!mem.Active || frame < 0 || worth <= 0) {
			return;
		}
		int const compass = Compass_Of(dx, dy);
		bool const new_incident = mem.LastAttackFrame < 0 || frame - mem.LastAttackFrame > std::max(1, values.AttackGapFrames);
		if (new_incident) {
			mem.AttacksCount++;
			mem.IncidentUnits = 0;
			mem.IncidentWorth = 0;
			mem.IncidentIds.clear();
			if (mem.FirstAttackFrame < 0) {
				mem.FirstAttackFrame = frame;
				mem.FirstAttackCompass = is_air ? -1 : compass;
			}
			mem.InMatchEvidence++;
		}
		mem.LastAttackFrame = frame;

		if (Insert_Sorted_Id(mem.IncidentIds, attacker_id, MAX_SEEN_IDS)) {
			mem.IncidentUnits++;
			mem.IncidentWorth += worth;
			if (is_air) {
				mem.AttackAirWorth += worth;
			} else if (compass >= 0 && compass < COMPASS_COUNT) {
				mem.AttackOctantWorth[compass] += worth;
			}
			if (mem.FirstLargeAttackFrame < 0
				&& (mem.IncidentUnits >= std::max(1, values.LargeAttackUnits)
					|| mem.IncidentWorth >= std::max(1, values.LargeAttackWorth))) {
				mem.FirstLargeAttackFrame = frame;
			}
		}
	}

	inline void Write_Expectations(AIBlock::Writer & out, Expectations const & exp)
	{
		out.Put_Int(exp.RemembersMatches);
		out.Put_Int(exp.InfluencePct);
		out.Put_Int(exp.ExpectedApproach);
		out.Put_Int(exp.EarlyAttackMin);
		out.Put_Int(exp.UnitBias);
		out.Put_Int(exp.ExpectsRaid ? 1 : 0);
		out.Put_Int(exp.ExpectsAir ? 1 : 0);
		out.Put_Int(exp.ExpectsStealth ? 1 : 0);
		out.Put_Int(exp.ExpectsArtillery ? 1 : 0);
		out.Put_Int(exp.ExpectsEngineers ? 1 : 0);
		out.Put_Int(exp.ExpectsSuperweapon ? 1 : 0);
	}

	inline bool Read_Expectations(AIBlock::Reader & in, Expectations & exp)
	{
		int raid = 0;
		int air = 0;
		int stealth = 0;
		int artillery = 0;
		int engineers = 0;
		int superw = 0;
		if (!in.Get_Int(exp.RemembersMatches) || !in.Get_Int(exp.InfluencePct) || !in.Get_Int(exp.ExpectedApproach)
			|| !in.Get_Int(exp.EarlyAttackMin) || !in.Get_Int(exp.UnitBias)
			|| !in.Get_Int(raid) || !in.Get_Int(air) || !in.Get_Int(stealth)
			|| !in.Get_Int(artillery) || !in.Get_Int(engineers) || !in.Get_Int(superw)) {
			return(false);
		}
		exp.ExpectsRaid = raid != 0;
		exp.ExpectsAir = air != 0;
		exp.ExpectsStealth = stealth != 0;
		exp.ExpectsArtillery = artillery != 0;
		exp.ExpectsEngineers = engineers != 0;
		exp.ExpectsSuperweapon = superw != 0;
		return(true);
	}

	inline void Write(AIBlock::Writer & out, HouseMemory const & mem)
	{
		out.Put_Int(RECORD_VERSION);
		out.Put_Int(mem.Active);
		out.Put(mem.MatchIdLo);
		out.Put(mem.MatchIdHi);
		out.Put_Int(mem.CommanderSide);
		out.Put_Int(mem.CommanderIndex);
		out.Put_Int(mem.PlayerHouse);
		out.Put_Int(mem.PlayerSide);
		out.Put_Int(mem.HomeX);
		out.Put_Int(mem.HomeY);
		Write_Expectations(out, mem.Expect);

		out.Put_Int(mem.InMatchEvidence);
		out.Put_Int(mem.LastSightFrame);
		out.Put_Int(mem.WatchSide);
		out.Put_Int(mem.WatchMoves);
		out.Put_Int(mem.WeightNudges);

		out.Put_Int(mem.FirstAttackFrame);
		out.Put_Int(mem.FirstAttackCompass);
		out.Put_Int(mem.FirstLargeAttackFrame);
		out.Put_Int(mem.LastAttackFrame);
		out.Put_Int(mem.AttacksCount);
		out.Put_Int(mem.IncidentUnits);
		out.Put_Int(mem.IncidentWorth);
		out.Put_Int(mem.AttackAirWorth);
		for (int oct = 0; oct < COMPASS_COUNT; oct++) {
			out.Put_Int(mem.AttackOctantWorth[oct]);
		}
		out.Put_Int(mem.FoundEnemyBase);
		out.Put_Int(mem.EnemyBaseX);
		out.Put_Int(mem.EnemyBaseY);

		out.Put_Int(mem.SeenInfantry);
		out.Put_Int(mem.SeenVehicles);
		out.Put_Int(mem.SeenAircraft);
		out.Put_Int(mem.SeenArtillery);
		out.Put_Int(mem.SeenStealth);
		out.Put_Int(mem.SeenEngineers);
		out.Put_Int(mem.SeenRefineries);
		out.Put_Int(mem.SecondRefineryFrame);
		out.Put_Int(mem.SeenConYards);
		out.Put_Int(mem.SeenDefencesAndWalls);
		out.Put_Int(mem.SeenWallOverlayPeak);
		out.Put_Int(mem.FirstSuperweaponFrame);
		out.Put_Int(mem.EarlyHarvestersLost);

		int const seen_count = std::min((int)mem.SeenIds.size(), MAX_SEEN_IDS);
		out.Put_Int(seen_count);
		for (int i = 0; i < seen_count; i++) {
			out.Put_Int(mem.SeenIds[i]);
		}
		int const inc_count = std::min((int)mem.IncidentIds.size(), MAX_SEEN_IDS);
		out.Put_Int(inc_count);
		for (int i = 0; i < inc_count; i++) {
			out.Put_Int(mem.IncidentIds[i]);
		}
	}

	inline bool Read(AIBlock::Reader & in, HouseMemory & mem)
	{
		mem = HouseMemory{};
		int version = 0;
		if (!in.Get_Int(version) || version != RECORD_VERSION) {
			return(false);
		}
		if (!in.Get_Int(mem.Active) || !in.Get(mem.MatchIdLo) || !in.Get(mem.MatchIdHi)
			|| !in.Get_Int(mem.CommanderSide) || !in.Get_Int(mem.CommanderIndex)
			|| !in.Get_Int(mem.PlayerHouse) || !in.Get_Int(mem.PlayerSide)
			|| !in.Get_Int(mem.HomeX) || !in.Get_Int(mem.HomeY)
			|| !Read_Expectations(in, mem.Expect)) {
			return(false);
		}

		if (!in.Get_Int(mem.InMatchEvidence) || !in.Get_Int(mem.LastSightFrame)
			|| !in.Get_Int(mem.WatchSide) || !in.Get_Int(mem.WatchMoves) || !in.Get_Int(mem.WeightNudges)
			|| !in.Get_Int(mem.FirstAttackFrame) || !in.Get_Int(mem.FirstAttackCompass)
			|| !in.Get_Int(mem.FirstLargeAttackFrame) || !in.Get_Int(mem.LastAttackFrame)
			|| !in.Get_Int(mem.AttacksCount) || !in.Get_Int(mem.IncidentUnits)
			|| !in.Get_Int(mem.IncidentWorth) || !in.Get_Int(mem.AttackAirWorth)) {
			return(false);
		}
		for (int oct = 0; oct < COMPASS_COUNT; oct++) {
			if (!in.Get_Int(mem.AttackOctantWorth[oct])) {
				return(false);
			}
		}
		if (!in.Get_Int(mem.FoundEnemyBase) || !in.Get_Int(mem.EnemyBaseX) || !in.Get_Int(mem.EnemyBaseY)
			|| !in.Get_Int(mem.SeenInfantry) || !in.Get_Int(mem.SeenVehicles) || !in.Get_Int(mem.SeenAircraft)
			|| !in.Get_Int(mem.SeenArtillery) || !in.Get_Int(mem.SeenStealth) || !in.Get_Int(mem.SeenEngineers)
			|| !in.Get_Int(mem.SeenRefineries) || !in.Get_Int(mem.SecondRefineryFrame)
			|| !in.Get_Int(mem.SeenConYards) || !in.Get_Int(mem.SeenDefencesAndWalls)
			|| !in.Get_Int(mem.SeenWallOverlayPeak)
			|| !in.Get_Int(mem.FirstSuperweaponFrame) || !in.Get_Int(mem.EarlyHarvestersLost)) {
			return(false);
		}

		int seen_count = 0;
		if (!in.Get_Int(seen_count) || seen_count < 0 || seen_count > MAX_SEEN_IDS) {
			return(false);
		}
		mem.SeenIds.resize((size_t)seen_count);
		for (int i = 0; i < seen_count; i++) {
			if (!in.Get_Int(mem.SeenIds[i])) {
				return(false);
			}
		}

		int inc_count = 0;
		if (!in.Get_Int(inc_count) || inc_count < 0 || inc_count > MAX_SEEN_IDS) {
			return(false);
		}
		mem.IncidentIds.resize((size_t)inc_count);
		for (int i = 0; i < inc_count; i++) {
			if (!in.Get_Int(mem.IncidentIds[i])) {
				return(false);
			}
		}
		return(true);
	}

	inline uint32_t Digest(HouseMemory const & mem)
	{
		AIBlock::Writer out;
		Write(out, mem);
		uint32_t hash = 2166136261u;
		for (unsigned char byte : out.Bytes) {
			hash ^= byte;
			hash *= 16777619u;
		}
		return(hash);
	}

}
