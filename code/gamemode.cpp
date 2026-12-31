/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gamemode.h"

#include "_map.h"
#include "_rules.h"
#include "aidefend.h"
#include "aircraft.h"
#include "anim.h"
#include "airctype.h"
#include "benchplay.h"
#include "ccfile.h"
#include "addon.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "droplz.h"
#include "dropspikes.h"
#include "discarena.h"
#include "engineermulti.h"
#include "globals.h"
#include "liveplay.h"
#include "horde.h"
#include "base.h"
#include "buildgrid.h"
#include "building.h"
#include "builtype.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "mixfile.h"
#include "opents_build.h"
#include "rulesmatch.h"
#include "isotype.h"
#include "shroudart.h"
#include "modeavailability.h"
#include "musicalchairs.h"
#include "savestream.h"
#include "savestamps.h"
#include "startdelivery.h"
#include "tacitus.h"
#include "terrain.h"
#include "trucestatuslogic.h"
#include "unit.h"
#include "unittype.h"
#include "vox.h"
#include "zonemode.h"
#include "worlddom.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "special.h"
#include "stimer.h"
#include "timelimit.h"
#include "xstraw.h"

#include "ccrand.h"
#include "overlay.h"
#include "overtype.h"
#include "revent.h"
#include "scenario.h"
#include "viewdiag.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace
{
	char const * const RuleKeys[MODERULE_COUNT] = {
		"Force.Bases", "Force.Crates", "Force.Fog", "Force.Shroud", "Force.Bridges", "Force.MCVRedeploy",
		"Force.ShortGame", "Force.MultiEngineer", "Force.HarvesterTruce", "Force.Allies", "Force.Weather", "Force.SupportPowers",
		"Force.MultipleQueues", "Force.FriendlyFire", "Force.SharedCredits", "Force.AmbientTrains", "Force.UrbanCivilians"
	};

	// Tacitus Fragments is disabled: set to true to offer it again (MODES.INI still holds the mode).
	constexpr bool TACITUS_FRAGMENTS_ENABLED = false;

	std::vector<GameModeType> Modes;

	GameModeType Standard_Mode(void)
	{
		GameModeType mode{};
		std::snprintf(mode.ID, sizeof(mode.ID), "%s", "Battle");
		std::snprintf(mode.Name, sizeof(mode.Name), "%s", "Battle");
		std::snprintf(mode.Summary, sizeof(mode.Summary), "%s", "The standard game. Destroy every enemy.");
		mode.MinPlayers = 2;
		mode.MaxPlayers = DEFAULT_MAX_PLAYERS;
		mode.MapMaxPlayers = 0;
		mode.Teams = MODETEAMS_FREE;
		std::fill(std::begin(mode.Forced), std::end(mode.Forced), (signed char)-1);
		mode.AlliesAssist = false;
		mode.DerricksPerPlayer = 2;
		mode.Start = MODESTART_NORMAL;
		mode.HoldMinutes = 0;
		mode.HillRadius = 4;
		mode.SoleSurvivor = false;
		mode.RespawnSeconds = 0;
		mode.KillLimit = 0;
		mode.DropshipMode = false;
		mode.WaveSeconds = 60;
		mode.DropZones = 3;
		mode.RankBonuses = true;
		return(mode);
	}

	void Read_Mode(CCINIClass const & ini, char const * section, GameModeType & mode)
	{
		ini.Get_String(section, "Name", mode.Name, mode.Name, sizeof(mode.Name));
		ini.Get_String(section, "Summary", mode.Summary, mode.Summary, sizeof(mode.Summary));
		mode.SoleSurvivor = ini.Get_Bool(section, "SoleSurvivor", mode.SoleSurvivor);

		// Sole Survivor seats up to sixteen, the extra players starting on open ground (scenario.cpp).
		int const seats = mode.SoleSurvivor ? MAX_PLAYERS : mode.MaxPlayers;
		mode.MinPlayers = std::clamp(ini.Get_Int(section, "MinPlayers", mode.MinPlayers), 1, (int)MAX_PLAYERS);
		mode.MaxPlayers = std::clamp(ini.Get_Int(section, "MaxPlayers", seats), mode.MinPlayers, (int)MAX_PLAYERS);
		mode.MapMaxPlayers = std::clamp(ini.Get_Int(section, "MapMaxPlayers", mode.MapMaxPlayers), 0, (int)MAX_START_POSITIONS);
		mode.AlliesAssist = ini.Get_Bool(section, "AlliesAssist", mode.AlliesAssist);

		char teams[16];
		ini.Get_String(section, "Teams", "", teams, sizeof(teams));
		if (stricmp(teams, "Fixed") == 0) mode.Teams = MODETEAMS_FIXED;
		if (stricmp(teams, "None") == 0) mode.Teams = MODETEAMS_NONE;
		if (stricmp(teams, "Free") == 0) mode.Teams = MODETEAMS_FREE;

		for (int rule = 0; rule < MODERULE_COUNT; rule++) {
			if (ini.Is_Present(section, RuleKeys[rule])) {
				mode.Forced[rule] = ini.Get_Bool(section, RuleKeys[rule], false) ? 1 : 0;
			}
		}
		mode.VeteranStart = ini.Get_Bool(section, "VeteranStart", mode.VeteranStart);
		mode.RankBonuses = ini.Get_Bool(section, "RankBonuses", mode.RankBonuses);
		ini.Get_String(section, "Rules", "", mode.RulesOverlay, sizeof(mode.RulesOverlay));
		mode.TruceMinutes = std::clamp(ini.Get_Int(section, "TruceMinutes", mode.TruceMinutes), 0, 60);
		mode.DualFaction = ini.Get_Bool(section, "DualFaction", mode.DualFaction);
		mode.Forgotten = ini.Get_Bool(section, "Forgotten", mode.Forgotten);
		mode.DerricksPerPlayer = std::clamp(ini.Get_Int(section, "DerricksPerPlayer", mode.DerricksPerPlayer), 0, 6);
		mode.SpikesPerPlayer = std::clamp(ini.Get_Int(section, "SpikesPerPlayer", mode.SpikesPerPlayer), 0, 32);
		mode.SpikeIncome = std::clamp(ini.Get_Int(section, "SpikeIncome", mode.SpikeIncome), 0, 100000);

		char text[16];
		ini.Get_String(section, "Economy", "", text, sizeof(text));
		mode.DerrickEconomy = stricmp(text, "Derricks") == 0;
		ini.Get_String(section, "Start", "", text, sizeof(text));
		mode.Start = stricmp(text, "Cluster") == 0 ? MODESTART_CLUSTER : MODESTART_NORMAL;

		mode.HoldMinutes = std::clamp(ini.Get_Int(section, "HoldMinutes", mode.HoldMinutes), 0, 60);
		mode.HillRadius = std::clamp(ini.Get_Int(section, "HillRadius", mode.HillRadius), 2, 10);

		mode.RespawnSeconds = std::clamp(ini.Get_Int(section, "RespawnSeconds", mode.RespawnSeconds), 0, 120);
		mode.KillLimit = std::clamp(ini.Get_Int(section, "KillLimit", mode.KillLimit), 0, 100);

		ini.Get_String(section, "ForceSide", "", mode.ForceSide, sizeof(mode.ForceSide));
		mode.DropshipMode = ini.Get_Bool(section, "DropshipMode", mode.DropshipMode);
		mode.WaveSeconds = std::clamp(ini.Get_Int(section, "WaveSeconds", mode.WaveSeconds), 15, 600);
		mode.DropZones = std::clamp(ini.Get_Int(section, "DropZones", mode.DropZones), 0, 3);
		mode.DiscArena = ini.Get_Bool(section, "DiscArena", mode.DiscArena);
		mode.TimeLimit = std::clamp(ini.Get_Int(section, "TimeLimit", mode.TimeLimit), 0, TimeLimit::MAX_MINUTES);
		mode.Horde = ini.Get_Bool(section, "Horde", mode.Horde);
		mode.TacitusFragments = ini.Get_Bool(section, "TacitusFragments", mode.TacitusFragments);
	}

	/*
	 * The Sole Survivor roster, by side: every GDI player gets a unit from the GDI list and every
	 * Nod player one from the Nod list (the Ghost Stalker against the Cyborg Commando). Read with
	 * the modes; the names are looked up in the rules of the match when a unit is drawn, so a
	 * name the ruleset lacks is skipped.
	 */
	enum { SURVIVOR_GDI, SURVIVOR_NOD, SURVIVOR_SIDES };
	char const * const SurvivorSideKeys[SURVIVOR_SIDES] = {"GDI", "Nod"};
	char const * const SurvivorSideDefaults[SURVIVOR_SIDES] = {"GHOST", "CYC2"};
	std::vector<std::string> SurvivorRoster[SURVIVOR_SIDES];

	void Read_Survivor_Roster(CCINIClass const & ini)
	{
		for (int side = 0; side < SURVIVOR_SIDES; side++) {
			SurvivorRoster[side].clear();
			char list[512];
			ini.Get_String("SoleSurvivorRoster", SurvivorSideKeys[side], SurvivorSideDefaults[side], list, sizeof(list));
			for (char * name = std::strtok(list, ", \t"); name != NULL; name = std::strtok(NULL, ", \t")) {
				SurvivorRoster[side].push_back(name);
			}
		}
	}

	// Tells the local player something about the match. Display only.
	void Announce(char const * text)
	{
		char buffer[128];
		std::snprintf(buffer, sizeof(buffer), "%s", text);
		Session.Messages.Add_Message(NULL, 0, buffer, PlayerPtr != NULL ? PlayerPtr->Scheme : 0,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	/*
	 * The modes' clock: milliseconds of real play, not game frames, so a truce or a hold lasts
	 * the same on every game speed. Paused time does not count. Saved.
	 *
	 * Skirmish has nobody to stay in step with, so it reads the wall clock (a step is capped,
	 * so a pause, a load or a hitch adds at most a frame's worth). A network game must give every
	 * machine the same answer, so it adds the length of a frame at the shared frame rate
	 * (Session.DesiredFrameRate, which changes only through the lockstep timing event), kept in
	 * whole milliseconds with the remainder carried, so no machine rounds differently.
	 */
	constexpr int CLOCK_STEP_CAP_MS = 200;
	long long ClockMs = 0;
	int ClockRemainder = 0;		// Network: the part of a millisecond carried over, in 1/rate steps.
	std::chrono::steady_clock::time_point ClockWall;
	bool ClockWallSet = false;

	void Advance_Clock(void)
	{
		// The sandbox steps in game frames. Time spent staging or reloading cannot enter its clock.
		bool const live = LivePlay::Active();
		if (Session.Type == GAME_SKIRMISH && !live) {
			auto const now = std::chrono::steady_clock::now();
			if (ClockWallSet) {
				long long step = std::chrono::duration_cast<std::chrono::milliseconds>(now - ClockWall).count();
				ClockMs += std::clamp(step, 0LL, (long long)CLOCK_STEP_CAP_MS);
			}
			ClockWall = now;
			ClockWallSet = true;
			return;
		}
		int const rate = live ? int(TICKS_PER_SECOND) : std::clamp(Session.DesiredFrameRate, 1, 120);
		ClockRemainder += 1000;
		ClockMs += ClockRemainder / rate;
		ClockRemainder %= rate;
	}

	long long Minutes_Ms(int minutes)
	{
		return((long long)minutes * 60000LL);
	}

	bool * Rule_Field(GameOptionsType & options, int rule)
	{
		switch (rule) {
			case MODERULE_BASES: return(&options.Bases);
			case MODERULE_CRATES: return(&options.Goodies);
			case MODERULE_FOG: return(&options.FogOfWar);
			case MODERULE_SHROUD: return(&options.Shroud);
			case MODERULE_WEATHER: return(&options.Weather);
			case MODERULE_SUPPORTPOWERS: return(&options.SupportPowers);
			case MODERULE_BUILDQUEUES: return(&options.MultipleQueues);
			case MODERULE_FRIENDLYFIRE: return(&options.FriendlyFire);
			case MODERULE_SHAREDCREDITS: return(&options.SharedCredits);
			case MODERULE_AMBIENTTRAINS: return(&options.AmbientTrains);
			case MODERULE_URBANCIVILIANS: return(&options.UrbanCivilians);
			case MODERULE_BRIDGES: return(&options.BridgeDestruction);
			case MODERULE_REDEPLOY: return(&options.MCVRedeploy);
			case MODERULE_SHORT: return(&options.ShortGame);
			case MODERULE_ENGINEER: return(&options.CrapEngineers);
			case MODERULE_TRUCE: return(&options.HarvTruce);
			case MODERULE_ALLIES: return(&options.AlliesAllowed);
		}
		return(NULL);
	}

	struct RulesetInfoType
	{
		char const * ID;
		char const * Name;
		char const * Summary;
	};

	RulesetInfoType const RulesetInfo[RULESET_COUNT] = {
		{"Definitive", "Definitive", "The modernized rules."},
		{"Classic", "Classic", "Original Firestorm balance and units."},
		{"CnCNet", "CnCNet", "Classic with the CnCNet balance patch."},
	};

	char const * const CNCNET_OVERLAY = "CNCNET.INI";

	CCINIClass * DefinitiveINI = NULL;
	CCINIClass * ClassicINI = NULL;
	CCINIClass * CnCNetINI = NULL;
	CCINIClass * ClassicFirestormINI = NULL;
	CCINIClass * ClassicAIINI = NULL;
	CCINIClass * ClassicFirestormAIINI = NULL;
	bool ClassicTried = false;
	bool CnCNetTried = false;

	// Reads a rule file out of the game's archives even when a loose file of that name sits
	// beside the game, which is what the ordinary file lookup would return.
	bool Load_Archived(char const * name, CCINIClass & ini, char const * required_section)
	{
		MixFileClass * mix = NULL;
		void * pointer = NULL;
		int start = 0;
		int length = 0;
		if (!MixFileClass::Offset(name, &pointer, &mix, &start, &length) || length <= 0) {
			return(false);
		}

		std::vector<char> data(length);
		if (pointer != NULL) {
			std::memcpy(data.data(), pointer, length);
		} else {
			if (mix == NULL) {
				return(false);
			}
			CCFileClass file(mix->Filename);
			if (!file.Open(FileClass::READ)) {
				return(false);
			}
			file.Seek(start, SEEK_SET);
			int got = file.Read(data.data(), length);
			file.Close();
			if (got != length) {
				return(false);
			}
		}

		BufferStraw straw(data.data(), length);
		return(ini.Load(straw, false) != 0 && ini.Is_Present(required_section));
	}

	void Build_Classic(void)
	{
		if (ClassicTried) {
			return;
		}
		ClassicTried = true;

		CCINIClass * rules = new CCINIClass;
		if (!Load_Archived("RULES.INI", *rules, "General")) {
			DebugString("Rulesets: RULES.INI was not found in the game archives; Classic is unavailable\n");
			delete rules;
			return;
		}
		ClassicINI = rules;

		// The companion files are optional: a missing one leaves the loose file in use.
		struct {
			char const * Name;
			char const * Section;
			CCINIClass ** Slot;
		} const companions[] = {
			{"FIRESTRM.INI", "General", &ClassicFirestormINI},
			{"AI.INI", "TeamTypes", &ClassicAIINI},
			{"AIFS.INI", "TeamTypes", &ClassicFirestormAIINI},
		};
		for (auto const & companion : companions) {
			CCINIClass * ini = new CCINIClass;
			if (Load_Archived(companion.Name, *ini, companion.Section)) {
				*companion.Slot = ini;
			} else {
				DebugString("Rulesets: %s was not found in the game archives; the loose file is used\n", companion.Name);
				delete ini;
			}
		}
	}

	void Build_CnCNet(void)
	{
		if (CnCNetTried) {
			return;
		}
		CnCNetTried = true;

		CCFileClass overlay(CNCNET_OVERLAY);
		if (!overlay.Is_Available()) {
			return;
		}

		CCINIClass * rules = new CCINIClass;
		if (!Load_Archived("RULES.INI", *rules, "General") || !rules->Load(overlay, false)) {
			delete rules;
			return;
		}
		CnCNetINI = rules;
	}
}


void GameModes::Load(void)
{
	Modes.clear();
	Modes.push_back(Standard_Mode());

	CCFileClass file("MODES.INI");
	if (!file.Is_Available()) {
		return;
	}
	CCINIClass ini;
	if (!ini.Load(file, false)) {
		return;
	}
	Read_Survivor_Roster(ini);

	int count = ini.Entry_Count("Modes");
	for (int index = 0; index < count; index++) {
		char id[32];
		if (ini.Get_String("Modes", ini.Get_Entry("Modes", index), "", id, sizeof(id)) == 0 || !ini.Is_Present(id)) {
			continue;
		}

		if (stricmp(id, Modes[0].ID) == 0) {
			ini.Get_String(id, "Name", Modes[0].Name, Modes[0].Name, sizeof(Modes[0].Name));
			ini.Get_String(id, "Summary", Modes[0].Summary, Modes[0].Summary, sizeof(Modes[0].Summary));
			continue;
		}
		if (Find(id) >= 0) {
			continue;
		}
		if (stricmp(id, "TimedBattle") == 0) {
			continue;
		}
		if (!ModeAvailability::Is_Offered(ini.Get_Bool(id, "TacitusFragments", false), TACITUS_FRAGMENTS_ENABLED)) {
			continue;
		}

		GameModeType mode = Standard_Mode();
		std::snprintf(mode.ID, sizeof(mode.ID), "%s", id);
		std::snprintf(mode.Name, sizeof(mode.Name), "%s", id);
		mode.Summary[0] = '\0';
		Read_Mode(ini, id, mode);
		Modes.push_back(mode);
	}
}


int GameModes::Count(void)
{
	if (Modes.empty()) {
		Load();
	}
	return((int)Modes.size());
}


GameModeType const & GameModes::At(int index)
{
	int count = Count();
	return(Modes[index >= 0 && index < count ? index : 0]);
}


int GameModes::Find(char const * id)
{
	if (id == NULL) {
		return(-1);
	}
	int count = Count();
	for (int index = 0; index < count; index++) {
		if (stricmp(Modes[index].ID, id) == 0 || stricmp(Modes[index].Name, id) == 0) {
			return(index);
		}
	}
	return(-1);
}


GameModeType const & GameModes::Active(void)
{
	return(At(Session.Type == GAME_NORMAL ? 0 : Session.Options.GameMode));
}


bool GameModes::Is_Forced(int mode, int rule, bool & value)
{
	if (rule < 0 || rule >= MODERULE_COUNT) {
		return(false);
	}
	signed char forced = At(mode).Forced[rule];
	if (forced < 0) {
		return(false);
	}
	value = forced != 0;
	return(true);
}


void GameModes::Apply_Forced(GameOptionsType & options)
{
	for (int rule = 0; rule < MODERULE_COUNT; rule++) {
		bool value = false;
		bool * field = Rule_Field(options, rule);
		if (field != NULL && Is_Forced(options.GameMode, rule, value)) {
			*field = value;
		}
	}
}


void GameModes::Share_Anger(HouseClass * victim, int level, HouseClass const * attacker)
{
	if (victim == NULL || attacker == NULL || level <= 0 || !Active().AlliesAssist) {
		return;
	}

	int share = std::max(1, level / 2);
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == NULL || house == victim || house == attacker || house->IsDefeated || house->Is_Human_Player()) {
			continue;
		}
		if (house->Is_Ally(victim) && victim->Is_Ally(house) && !house->Is_Ally(attacker)) {
			house->Add_Anger(share, attacker);
		}
	}
}


char const * Rulesets::ID(int ruleset)
{
	return(RulesetInfo[ruleset >= 0 && ruleset < RULESET_COUNT ? ruleset : RULESET_DEFINITIVE].ID);
}


char const * Rulesets::Name(int ruleset)
{
	return(RulesetInfo[ruleset >= 0 && ruleset < RULESET_COUNT ? ruleset : RULESET_DEFINITIVE].Name);
}


char const * Rulesets::Summary(int ruleset)
{
	return(RulesetInfo[ruleset >= 0 && ruleset < RULESET_COUNT ? ruleset : RULESET_DEFINITIVE].Summary);
}


int Rulesets::Find(char const * id)
{
	for (int ruleset = 0; id != NULL && ruleset < RULESET_COUNT; ruleset++) {
		if (stricmp(RulesetInfo[ruleset].ID, id) == 0) {
			return(ruleset);
		}
	}
	return(-1);
}


void Rulesets::Capture_Base(void)
{
	DefinitiveINI = RuleINI;
}


bool Rulesets::Available(int ruleset)
{
	switch (ruleset) {
		case RULESET_DEFINITIVE:
			return(true);

		case RULESET_CLASSIC:
			Build_Classic();
			return(ClassicINI != NULL);

		case RULESET_CNCNET:
			Build_Classic();
			Build_CnCNet();
			return(ClassicINI != NULL && CnCNetINI != NULL);
	}
	return(false);
}


bool Rulesets::Offered(int ruleset)
{
	return(ruleset == RULESET_DEFINITIVE);
}


int Rulesets::Active(void)
{
	if (Session.Type == GAME_NORMAL) {
		return(RULESET_DEFINITIVE);
	}
	int ruleset = Session.Options.Ruleset;
	return(ruleset >= 0 && ruleset < RULESET_COUNT && Available(ruleset) ? ruleset : (int)RULESET_DEFINITIVE);
}


bool Rulesets::Is_Definitive(void)
{
	return(Active() == RULESET_DEFINITIVE);
}


void Rulesets::Activate(void)
{
	if (DefinitiveINI == NULL) {
		return;
	}

	switch (Active()) {
		case RULESET_CLASSIC:
			RuleINI = ClassicINI;
			break;

		case RULESET_CNCNET:
			RuleINI = CnCNetINI;
			break;

		default:
			RuleINI = DefinitiveINI;
			break;
	}
}


CCINIClass const * Rulesets::Base_Rules(void)
{
	return(DefinitiveINI != NULL ? DefinitiveINI : RuleINI);
}


CCINIClass const & Rulesets::Firestorm_Rules(void)
{
	if (!Is_Definitive() && ClassicFirestormINI != NULL) {
		return(*ClassicFirestormINI);
	}
	return(FSRuleINI);
}


CCINIClass & Rulesets::AI_Rules(void)
{
	if (!Is_Definitive() && ClassicAIINI != NULL) {
		return(*ClassicAIINI);
	}
	return(AIINI);
}


CCINIClass & Rulesets::Firestorm_AI_Rules(void)
{
	if (!Is_Definitive() && ClassicFirestormAIINI != NULL) {
		return(*ClassicFirestormAIINI);
	}
	return(FSAIINI);
}


unsigned int Rulesets::Match_Hash(unsigned int map_digest)
{
	unsigned int hash = RulesMatch::Seed;
	hash = RulesMatch::Fold_Text(hash, ID(Active()));
	hash = RulesMatch::Fold(hash, (unsigned int)RuleINI->Get_Fresh_Unique_ID());
	hash = RulesMatch::Fold(hash, (unsigned int)ArtINI.Get_Fresh_Unique_ID());
	hash = RulesMatch::Fold(hash, (unsigned int)AI_Rules().Get_Fresh_Unique_ID());
	if (Addon_Enabled(ADDON_FIRESTORM)) {
		hash = RulesMatch::Fold(hash, (unsigned int)Firestorm_Rules().Get_Fresh_Unique_ID());
		hash = RulesMatch::Fold(hash, (unsigned int)Firestorm_AI_Rules().Get_Fresh_Unique_ID());
	}

	// The mode definitions are read from MODES.INI, which the other files do not carry.
	CCFileClass modes("MODES.INI");
	CCINIClass modes_ini;
	if (modes.Is_Available() && modes_ini.Load(modes, false)) {
		hash = RulesMatch::Fold(hash, (unsigned int)modes_ini.Get_Unique_ID());
	}
	hash = RulesMatch::Fold_Text(hash, GameModes::Active().ID);
	// LATGEN.INI appends tile sets and decides which tile a cell of them holds.
	CCFileClass latgen("LATGEN.INI");
	CCINIClass latgen_ini;
	if (latgen.Is_Available() && latgen_ini.Load(latgen, false)) {
		hash = RulesMatch::Fold(hash, (unsigned int)latgen_ini.Get_Unique_ID());
	}
	if (Is_Definitive() && Session.Type == GAME_SKIRMISH && (Dev_Htol_Demo_Enabled() || Benchplay_Is_Htol_Test())) {
		if (CCINIClass const * htol_ini = RulesClass::Cached_Overlay_INI("HTOL.INI")) {
			hash = RulesMatch::Fold(hash, (unsigned int)htol_ini->Get_Unique_ID());
		}
	}
	// The spike's rules go over the base ones in every Definitive match, and the mode's own rules files go over those.
	if (Is_Definitive()) {
		if (CCINIClass const * spike_ini = RulesClass::Cached_Overlay_INI("TSPIKE.INI")) {
			hash = RulesMatch::Fold(hash, (unsigned int)spike_ini->Get_Unique_ID());
		}
	}
	CCINIClass overlay_ini;
	if (GameModes::Rules_Overlay(overlay_ini)) {
		hash = RulesMatch::Fold(hash, (unsigned int)overlay_ini.Get_Unique_ID());
	}
	// The shrinking zone's settings live in the mode's overlay and its lobby row is not a rule: both must agree.
	if (unsigned const zone = ZoneMode::Config_Digest()) {
		hash = RulesMatch::Fold(hash, zone);
	}
	// Friendly fire changes what damage does, so a machine that has it off cannot play with one that has it on. On leaves the hash as it was.
	if (Session.Type != GAME_NORMAL && !Session.Options.FriendlyFire) {
		hash = RulesMatch::Fold_Text(hash, "FriendlyFire=no");
	}
	if (Session.Type != GAME_NORMAL && Session.Options.SharedCredits) {
		hash = RulesMatch::Fold_Text(hash, "SharedCredits=yes");
	}
	if (Session.Type != GAME_NORMAL && !Session.Options.AmbientTrains) {
		hash = RulesMatch::Fold_Text(hash, "AmbientTrains=no");
	}
	if (Session.Type != GAME_NORMAL && !Session.Options.UrbanCivilians) {
		hash = RulesMatch::Fold_Text(hash, "UrbanCivilians=no");
	}
	// These options decide what an order does, so every machine must hold the same values.
	if (Session.Type != GAME_NORMAL && Session.Options.AlliesAllowed) {
		hash = RulesMatch::Fold_Text(hash, "AlliesAllowed=yes");
	}
	if (Session.Type != GAME_NORMAL && Session.Options.BuildOffAlly) {
		hash = RulesMatch::Fold_Text(hash, "BuildOffAlly=yes");
	}
	if (Session.Type != GAME_NORMAL && !Session.Options.AITakeover) {
		hash = RulesMatch::Fold_Text(hash, "AITakeover=no");
	}
	hash = RulesMatch::Fold(hash, map_digest);
	hash = RulesMatch::Fold(hash, ShroudArt::Digest());
	// The theatre's control file numbers the tiles a map stores, and the half cliff sets' tile files carry the
	// land type that makes them a wall: two machines that differ in either would play on different ground.
	hash = RulesMatch::Fold(hash, IsometricTileTypeClass::Theater_Digest());

	// A development build shares its release number with the commits around it; its commit name
	// keeps two of them apart, and the digest of its uncommitted changes separates a modified
	// build from a clean one of the same commit. An official build names only the release.
	hash = RulesMatch::Fold_Text(hash, OPENTS_VERSION_DISPLAY);
	hash = RulesMatch::Fold_Text(hash, OPENTS_TREE_DIGEST);
	return(hash);
}


unsigned int Rulesets::Lobby_Hash(void)
{
	unsigned int hash = RulesMatch::Seed;
	hash = RulesMatch::Fold_Text(hash, ID(Active()));
	hash = RulesMatch::Fold(hash, (unsigned int)RuleINI->Get_Fresh_Unique_ID());
	hash = RulesMatch::Fold(hash, (unsigned int)ArtINI.Get_Fresh_Unique_ID());
	hash = RulesMatch::Fold(hash, (unsigned int)AI_Rules().Get_Fresh_Unique_ID());
	CCFileClass modes("MODES.INI");
	CCINIClass modes_ini;
	if (modes.Is_Available() && modes_ini.Load(modes, false)) {
		hash = RulesMatch::Fold(hash, (unsigned int)modes_ini.Get_Unique_ID());
	}
	CCFileClass latgen("LATGEN.INI");
	CCINIClass latgen_ini;
	if (latgen.Is_Available() && latgen_ini.Load(latgen, false)) {
		hash = RulesMatch::Fold(hash, (unsigned int)latgen_ini.Get_Unique_ID());
	}
	hash = RulesMatch::Fold(hash, ShroudArt::Digest());
	hash = RulesMatch::Fold_Text(hash, OPENTS_VERSION_DISPLAY);
	hash = RulesMatch::Fold_Text(hash, OPENTS_TREE_DIGEST);
	return(hash);
}


bool GameModes::Acts_Like(HouseClass const * house, int side)
{
	if (house == NULL) {
		return(false);
	}
	if (house->ActLike == side) {
		return(true);
	}
	if (!Active().DualFaction) {
		return(false);
	}
	for (int index = 0; index < house->ConYards.Count(); index++) {
		BuildingClass const * yard = house->ConYards[index];
		if (yard != NULL && !yard->IsInLimbo && yard->ActLike == side) {
			return(true);
		}
	}
	return(false);
}


bool GameModes::Is_Barred(ObjectTypeClass const * type)
{
	if (Horde::Is_Barred(type)) {
		return(true);
	}
	if (type == NULL || !Active().DerrickEconomy) {
		return(false);
	}
	for (int index = 0; index < Rule->BuildRefinery.Count(); index++) {
		if (Rule->BuildRefinery[index] == type) return(true);
	}
	for (int index = 0; index < Rule->HarvesterUnit.Count(); index++) {
		if (Rule->HarvesterUnit[index] == type) return(true);
	}
	if (type->RTTI == RTTI_UNITTYPE) {
		UnitTypeClass const * utype = (UnitTypeClass const *)type;
		if (utype->IsToHarvest) return(true);
	}
	return(false);
}


bool GameModes::Is_Tiberium_Free(void)
{
	return(Session.Type != GAME_NORMAL && Active().DerrickEconomy);
}


int GameModes::Income_Cash(BuildingTypeClass const * type, int amount, int delay)
{
	int const cap = Active().SpikeIncome;
	if (!Is_Tiberium_Free() || cap <= 0 || type == NULL || !type->IsCaptureable || delay <= 0
		|| (long long)amount * TICKS_PER_MINUTE <= (long long)cap * delay) {
		return(amount);
	}
	// The pay frames share the cap out so that their running total is the cap per game minute.
	long long const pay = std::max(Frame, 0) / delay;
	long long const due = (pay + 1) * cap * delay / TICKS_PER_MINUTE;
	long long const paid = pay * cap * delay / TICKS_PER_MINUTE;
	return((int)(due - paid));
}


namespace
{
	// Loads each file of a mode's comma separated overlay list into the database, in order.
	bool Load_Overlay_List(GameModeType const & mode, CCINIClass & ini)
	{
		char list[sizeof(mode.RulesOverlay)];
		std::snprintf(list, sizeof(list), "%s", mode.RulesOverlay);
		bool loaded = false;
		char * context = NULL;
		for (char * name = strtok_s(list, ", \t", &context); name != NULL; name = strtok_s(NULL, ", \t", &context)) {
			CCFileClass file(name);
			if (!file.Is_Available()) {
				DebugString("GameModes: rule overlay %s for mode %s is missing\n", name, mode.ID);
				continue;
			}
			loaded |= ini.Load(file, false) != 0;
		}
		return(loaded);
	}
}


bool GameModes::Rules_Overlay(CCINIClass & ini)
{
	GameModeType const & mode = Active();
	if (mode.RulesOverlay[0] == '\0') {
		return(false);
	}
	return(Load_Overlay_List(mode, ini));
}


bool GameModes::Rules_Overlay(int mode, CCINIClass & ini)
{
	if (mode < 0 || mode >= Count() || At(mode).RulesOverlay[0] == '\0') {
		return(false);
	}
	return(Load_Overlay_List(At(mode), ini));
}


bool GameModes::Truce_Active(void)
{
	// Real minutes of play on the modes' clock (see Advance_Clock).
	if (Session.Type == GAME_NORMAL) {
		return(false);
	}
	if (StartDelivery::Is_Active()) {
		return(true);
	}
	int minutes = Active().TruceMinutes;
	return(minutes > 0 && ClockMs < Minutes_Ms(minutes));
}


bool GameModes::Truce_Status(TruceStatusType & status)
{
	status = TruceStatusType{};
	return(TruceStatusLogic::Evaluate(
		Active().TruceMinutes,
		Session.Type == GAME_NORMAL,
		ClockMs,
		status.SecondsLeft,
		status.TotalSeconds,
		status.Active,
		status.OverSeconds));
}


/*
 * A truce is a ceasefire between the players, not a shield: while it lasts no player's units
 * or defences may pick, attack or hurt another player's, and nobody may capture, infiltrate or
 * board them. Allies are allies anyway; neutral and civilian houses are not part of it.
 */
bool GameModes::Truce_Between(HouseClass const * a, HouseClass const * b)
{
	if (a == NULL || b == NULL || a == b || !Truce_Active()) {
		return(false);
	}
	if (a->Class->IsMultiplayPassive || b->Class->IsMultiplayPassive || a->IsObserver || b->IsObserver) {
		return(false);
	}
	return(!a->Is_Ally(b) || !b->Is_Ally(a));
}


bool GameModes::Truce_Between(HouseClass const * a, AbstractClass const * target)
{
	ObjectClass const * object = dynamic_cast<ObjectClass const *>(target);
	if (object == NULL || !object->Is_Techno()) {
		return(false);
	}
	return(Truce_Between(a, object->Owner_HouseClass()));
}


namespace
{
	// Announces the truce's start, its last minute and its end as the clock passes each.
	void Truce_AI(int minutes, long long before, long long after)
	{
		long long const ends = Minutes_Ms(minutes);
		if (before >= ends) {
			return;
		}

		char text[96];
		if (Frame == 2) {
			std::snprintf(text, sizeof(text), "Truce: no player may attack another for %d minute%s.", minutes, minutes == 1 ? "" : "s");
			Announce(text);
			Speak(VOX_SIEGE_TRUCE_START);
		}
		if (minutes > 1 && before < ends - 60000 && after >= ends - 60000) {
			Announce("The truce ends in one minute.");
			Speak(VOX_SIEGE_TRUCE_1MIN);
		}
		if (after >= ends) {
			Announce("The truce is over.");
			Speak(VOX_SIEGE_TRUCE_OVER);
		}
	}

	bool Has_Node(HouseClass const * house, BuildingTypeClass const * type)
	{
		for (int index = 0; index < house->Base.Nodes.Count(); index++) {
			if (house->Base.Nodes[index].Type == type->HeapID) return(true);
		}
		return(false);
	}

	/*
	 * The first structure of a rule list that only the other side owns, so the plan gains the
	 * other side's barracks, factory and so on rather than another copy of its own.
	 */
	BuildingTypeClass const * Other_Side_Type(TypeList<BuildingTypeClass const *> const & list, int own, int other)
	{
		for (int index = 0; index < list.Count(); index++) {
			BuildingTypeClass const * type = list[index];
			if (type != NULL && (type->Ownable & (1 << other)) != 0 && (type->Ownable & (1 << own)) == 0) {
				return(type);
			}
		}
		return(NULL);
	}

	/*
	 * A computer in a dual faction match plans its base for its own side. Once it stands a
	 * construction yard of the other side, that side's core structures join the plan; and a
	 * structure no standing yard can build any more is dropped so production does not stall.
	 */
	void Dual_Faction_AI(HouseClass * house)
	{
		int own = house->ActLike == HOUSE_BAD ? HOUSE_BAD : HOUSE_GOOD;
		int other = own == HOUSE_GOOD ? HOUSE_BAD : HOUSE_GOOD;

		unsigned yards = 0;
		for (int index = 0; index < house->ConYards.Count(); index++) {
			BuildingClass const * yard = house->ConYards[index];
			if (yard != NULL && !yard->IsInLimbo && yard->ActLike >= 0 && yard->ActLike < 32) {
				yards |= 1u << yard->ActLike;
			}
		}

		if (house->BuildStructure != STRUCT_NONE && yards != 0) {
			BuildingTypeClass const * type = BuildingTypes[house->BuildStructure];
			if (type != Rule->BuildConst[0] && (type->Ownable & yards) == 0) {
				for (int index = house->Base.Nodes.Count() - 1; index >= 0; index--) {
					if (house->Base.Nodes[index].Type == type->HeapID) {
						house->Base.Nodes.Delete_Index(index);
						break;
					}
				}
				house->BuildStructure = STRUCT_NONE;
			}
		}

		if ((yards & (1u << other)) == 0) {
			return;
		}

		TypeList<BuildingTypeClass const *> const * lists[] = {
			&Rule->BuildPower, &Rule->BuildBarracks, &Rule->BuildWeapons, &Rule->BuildRadar, &Rule->BuildTech
		};
		for (auto list : lists) {
			BuildingTypeClass const * type = Other_Side_Type(*list, own, other);
			if (type != NULL && house->BQuantity.Value(type->HeapID) == 0 && !Has_Node(house, type)) {
				house->Base.Nodes.Add(BaseNodeClass((StructType)type->HeapID, Cell(0, 0)));
			}
		}
	}

	/*
	 * An income structure for the derrick economy: the Megawealth Tiberium Spike (MEGAWLTH.INI),
	 * or any capturable structure that pays its owner over time, the oil derrick included.
	 */
	bool Is_Derrick(BuildingClass const * building)
	{
		if (building == NULL || building->IsInLimbo || building->Strength <= 0) {
			return(false);
		}
		BuildingTypeClass const * type = building->Class;
		return((type->ProduceCashAmount > 0 && type->IsCaptureable)
			|| (type->Tech_Name_Flags() & BuildingTypeClass::TECHNAME_OIL_DERRICK) != 0);
	}

	/*
	 * A computer in a spike economy keeps a couple of engineers on hand and sends each idle one
	 * to the nearest Tiberium Spike that it and its allies do not hold. Spikes are public map
	 * features, so knowing where they are does not break the rule that the computer scouts.
	 */
	void Derrick_AI(HouseClass * house)
	{
		InfantryTypeClass const * engineer = Rule->Engineer;
		if (engineer == NULL) {
			return;
		}

		DynamicVectorClass<BuildingClass *> wanted;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (Is_Derrick(building) && !house->Is_Ally(building->House)) {
				// No taking another player's spike during a truce.
				if (GameModes::Truce_Between(house, building->House)) {
					continue;
				}
				// An enemy spike can be taken only once it is badly damaged under Multi-Engineer.
				if (!building->House->Class->IsMultiplayPassive
					&& EngineerMulti::Should_Damage(Session.Type != GAME_NORMAL && Session.Options.CrapEngineers, building->Class->IsIndestructible, building->Get_Health_Ratio(), Rule->EngineerCaptureLevel)) {
					continue;
				}
				wanted.Add(building);
			}
		}
		if (wanted.Count() == 0) {
			return;
		}

		DynamicVectorClass<AbstractClass *> claimed;
		DynamicVectorClass<InfantryClass *> idle;
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * soldier = Infantry[index];
			if (soldier == NULL || soldier->House != house || soldier->IsInLimbo || !soldier->Class->IsEngineer || soldier->Team != NULL) {
				continue;
			}
			MissionType mission = soldier->Get_Mission();
			if (mission == MISSION_CAPTURE && soldier->TarCom != NULL) {
				claimed.Add(soldier->TarCom);
			} else if (mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || mission == MISSION_HUNT) {
				idle.Add(soldier);
			}
		}

		for (int index = 0; index < idle.Count(); index++) {
			InfantryClass * soldier = idle[index];
			BuildingClass * best = NULL;
			int bestdist = 0;
			for (int target = 0; target < wanted.Count(); target++) {
				if (claimed.ID(wanted[target]) != -1) continue;
				int dist = Distance(soldier->Center_Coord().As_Cell(), wanted[target]->Center_Coord().As_Cell());
				if (best == NULL || dist < bestdist) {
					best = wanted[target];
					bestdist = dist;
				}
			}
			if (best == NULL) {
				break;
			}
			claimed.Add(best);
			soldier->Assign_Target(best);
			soldier->Assign_Destination(best);
			soldier->Assign_Mission(MISSION_CAPTURE);
		}

		int on_hand = claimed.Count() + idle.Count();
		int target_count = std::min(2, wanted.Count());
		if (on_hand < target_count && house->BuildInfantry == INFANTRY_NONE && house->Can_Build(engineer, false, false) > 0
			&& engineer->Cost_Of(house) <= house->Available_Money()) {
			house->BuildInfantry = (InfantryType)engineer->HeapID;
		}
	}
}


namespace
{
	/*
	 * King of the Hill. A team (a house and its allies) holds the hill while it alone has units on
	 * it; the time is real time on the modes' clock (Advance_Clock), shared by the team and adding
	 * up over the match. Kept by house in milliseconds, saved.
	 */
	constexpr int HOLD_SLOTS = 32;
	constexpr int HILL_TICK = 15;
	int HoldMs[HOLD_SLOTS] = {};
	int HillHolder = -1;		// House that last held the hill alone, or -1.
	bool HillDecided = false;
	bool HillContested = false;	// Two teams on the hill at the last look. Display only.
	bool HillOccupied = false;	// Anyone on the hill at the last look. Display only.
	long long HillClock = -1;	// The modes' clock at the last look, or -1 before the first.

	bool Takes_Part(HouseClass const * house)
	{
		return(house != NULL && !house->IsObserver && !house->IsDefeated && !house->Class->IsMultiplayPassive);
	}

	bool Same_Team(HouseClass const * a, HouseClass const * b)
	{
		return(a == b || (a->Is_Ally(b) && b->Is_Ally(a)));
	}

	int Hold_Of(HouseClass const * house)
	{
		return(house->HeapID >= 0 && house->HeapID < HOLD_SLOTS ? HoldMs[house->HeapID] : 0);
	}

	// A unit or soldier able to fight for the hill.
	bool Can_Hold(FootClass const * foot)
	{
		if (foot == NULL || foot->IsInLimbo || foot->Strength <= 0 || !foot->Is_Weapon_Equipped()) {
			return(false);
		}
		if (foot->RTTI == RTTI_UNIT) {
			UnitClass const * unit = (UnitClass const *)foot;
			if (unit->Class->IsToHarvest || unit->Class->DeploysInto != NULL) return(false);
		}
		return(true);
	}

	template<typename T>
	void Find_On_Hill(DynamicVectorClass<T *> const & list, Cell const & hill, int radius, HouseClass *& first, bool & contested)
	{
		for (int index = 0; index < list.Count(); index++) {
			T * foot = list[index];
			if (!Can_Hold(foot) || !Takes_Part(foot->House)) continue;
			if (Distance(foot->Center_Coord().As_Cell(), hill) > radius) continue;
			if (first == NULL) {
				first = foot->House;
			} else if (!Same_Team(first, foot->House)) {
				contested = true;
			}
		}
	}

	// A computer's unit given a hill post is kept out of its house's teams until the hill is decided.
	void Take_Hill_Post(FootClass * foot, Cell const & post)
	{
		foot->IsHoldingHill = true;
		foot->HillPost = post;
		foot->IsTeamRecruitable = false;
		foot->IsAutocreateRecruitable = false;
	}

	void Release_Hill_Posts(void)
	{
		auto release = [](FootClass * foot) {
			if (!foot->IsHoldingHill) return;
			foot->IsHoldingHill = false;
			if (!foot->House->Is_Human_Player()) {
				foot->IsTeamRecruitable = true;
				foot->IsAutocreateRecruitable = true;
			}
		};
		for (int index = 0; index < Units.Count(); index++) release(Units[index]);
		for (int index = 0; index < Infantry.Count(); index++) release(Infantry[index]);
	}

	void Hill_AI(GameModeType const & mode)
	{
		if (HillDecided || Frame % HILL_TICK != 0) {
			return;
		}

		// The real time since the last look is what the holder (if any) is credited with.
		int elapsed = (HillClock < 0) ? 0 : (int)std::clamp(ClockMs - HillClock, 0LL, 60000LL);
		HillClock = ClockMs;

		Cell hill = GameModes::Hill_Cell();
		HouseClass * first = NULL;
		bool contested = false;
		Find_On_Hill(Units, hill, mode.HillRadius, first, contested);
		Find_On_Hill(Infantry, hill, mode.HillRadius, first, contested);
		HillOccupied = first != NULL;
		HillContested = contested;

		int holder = (first != NULL && !contested) ? (int)first->HeapID : -1;
		char text[128];
		if (holder != HillHolder) {
			if (holder >= 0) {
				std::snprintf(text, sizeof(text), "%s has taken the hill.", (char const *)first->IniName);
				Announce(text);
			} else if (HillHolder >= 0) {
				Announce(contested ? "The hill is contested." : "The hill has been abandoned.");
			}
			HillHolder = holder;
		}
		if (holder < 0) {
			return;
		}

		int const limit = (int)Minutes_Ms(mode.HoldMinutes);
		int const before = Hold_Of(first);
		bool won = false;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Takes_Part(house) || !Same_Team(first, house) || house->HeapID < 0 || house->HeapID >= HOLD_SLOTS) continue;
			HoldMs[house->HeapID] = std::min(HoldMs[house->HeapID] + elapsed, limit);
			won = won || HoldMs[house->HeapID] >= limit;
		}

		// A line each time the holder's total passes a whole minute.
		int const held = Hold_Of(first);
		if (!won && held / 60000 > before / 60000) {
			int const seconds = held / 1000;
			std::snprintf(text, sizeof(text), "%s holds the hill: %d:%02d of %d:00.", (char const *)first->IniName, seconds / 60, seconds % 60, mode.HoldMinutes);
			Announce(text);
		}

		if (won) {
			HillDecided = true;
			Release_Hill_Posts();
			std::snprintf(text, sizeof(text), "%s is king of the hill.", (char const *)first->IniName);
			Announce(text);
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass * house = Houses[index];
				if (Takes_Part(house) && !Same_Team(first, house)) {
					house->Flag_To_Die();
				}
			}
		}
	}

	/*
	 * A computer keeps a force on the hill, larger the closer an enemy team is to winning, made
	 * of units that have nothing else to do. The hill is a public map feature.
	 */
	void Hill_House_AI(HouseClass * house, GameModeType const & mode)
	{
		if (HillDecided) {
			return;
		}

		Cell hill = GameModes::Hill_Cell();
		int const limit = std::max(1, (int)Minutes_Ms(mode.HoldMinutes));

		int enemy_best = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * other = Houses[index];
			if (Takes_Part(other) && !Same_Team(house, other)) {
				enemy_best = std::max(enemy_best, Hold_Of(other));
			}
		}
		int wanted = 4;
		if (enemy_best * 10 >= limit * 6) {
			wanted = 10;
		} else if (enemy_best * 10 >= limit * 3) {
			wanted = 7;
		}

		int committed = 0;
		DynamicVectorClass<FootClass *> idle;
		// Cells already taken by a unit standing on the hill or heading for it, so new arrivals
		// are given free ground instead of being sent onto an occupied cell and shuffling.
		DynamicVectorClass<Cell> taken;
		auto look_at = [&](FootClass * foot) {
			if (foot->House != house || !Can_Hold(foot)) return;
			Cell at = foot->Center_Coord().As_Cell();
			bool const on_hill = Distance(at, hill) <= mode.HillRadius;
			MissionType mission = foot->Get_Mission();

			if (foot->IsHoldingHill && foot->Team != NULL) {
				foot->IsHoldingHill = false;
			}
			if (foot->IsHoldingHill) {
				Take_Hill_Post(foot, foot->HillPost);
				committed++;
				taken.Add(foot->HillPost);
				if (on_hill) {
					// A move order leaves the unit in the move mission, which holds no ground, and
					// guard area wanders. A guard fights what comes to it and walks back to its post.
					if (foot->NavCom == NULL && foot->TarCom == NULL && mission != MISSION_GUARD && mission != MISSION_ATTACK) {
						foot->Assign_Mission(MISSION_GUARD);
					}
				} else if (foot->TarCom == NULL ? foot->NavCom == NULL : Distance(at, hill) > mode.HillRadius + FootClass::GUARD_LEASH_CELLS) {
					foot->Assign_Target(NULL);
					foot->Assign_Destination(&Map[foot->HillPost]);
					foot->Assign_Mission(MISSION_MOVE);
				}
				return;
			}

			// A defender out with its group or a harvester's escort is not the hill force's (aidefend.h).
			if (AIDefend::Is_Defending(foot)) return;

			bool bound = foot->NavCom != NULL && Distance(foot->NavCom->Center_Coord().As_Cell(), hill) <= mode.HillRadius;
			if (bound) {
				committed++;
				taken.Add(foot->NavCom->Center_Coord().As_Cell());
				return;
			}
			bool standing = mission == MISSION_MOVE && foot->NavCom == NULL && !foot->Locomotion->Is_Moving();
			if (foot->Team == NULL && (mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || standing)) {
				if (on_hill) {
					Take_Hill_Post(foot, at);
					committed++;
					taken.Add(at);
					if (mission != MISSION_GUARD && foot->TarCom == NULL) {
						foot->Assign_Mission(MISSION_GUARD);
					}
				} else {
					idle.Add(foot);
				}
			}
		};
		for (int index = 0; index < Units.Count(); index++) look_at(Units[index]);
		for (int index = 0; index < Infantry.Count(); index++) look_at(Infantry[index]);

		// Nearest first, spread over the hill so they do not all stack on one cell.
		int const spots[][2] = {{0, 0}, {2, 0}, {-2, 0}, {0, 2}, {0, -2}, {2, 2}, {-2, -2}, {2, -2}, {-2, 2}, {1, 1}};
		for (int sent = 0; committed < wanted && idle.Count() > 0; sent++) {
			int best = 0;
			int bestdist = Distance(idle[0]->Center_Coord().As_Cell(), hill);
			for (int index = 1; index < idle.Count(); index++) {
				int dist = Distance(idle[index]->Center_Coord().As_Cell(), hill);
				if (dist < bestdist) {
					best = index;
					bestdist = dist;
				}
			}
			FootClass * foot = idle[best];
			idle.Delete_Index(best);
			Cell goal(hill.X, hill.Y);
			bool found = false;
			for (int pick = 0; pick < (int)ARRAY_SIZE(spots) && !found; pick++) {
				int const * spot = spots[(committed + sent + pick) % ARRAY_SIZE(spots)];
				Cell candidate(hill.X + spot[0], hill.Y + spot[1]);
				bool free = true;
				for (int t = 0; t < taken.Count(); t++) {
					if (Distance(candidate, taken[t]) < 2) {
						free = false;
						break;
					}
				}
				if (free) {
					goal = candidate;
					found = true;
				}
			}
			if (!found) {
				int const * spot = spots[(committed + sent) % ARRAY_SIZE(spots)];
				goal = Cell(hill.X + spot[0], hill.Y + spot[1]);
			}
			taken.Add(goal);
			foot->Assign_Destination(&Map[goal]);
			foot->Assign_Mission(MISSION_MOVE);
			Take_Hill_Post(foot, goal);
			committed++;
		}
	}

	/*
	 * Sole Survivor. RespawnAt holds the frame a destroyed house returns on (0 while it has a
	 * unit), and is saved. LastKills only decides when to announce a new kill.
	 */
	unsigned RespawnAt[HOLD_SLOTS] = {};
	int LastKills[HOLD_SLOTS] = {};

	int Kills_Of(HouseClass const * house)
	{
		int kills = 0;
		for (int index = 0; index < ARRAY_SIZE(house->UnitsKilled); index++) {
			kills += house->UnitsKilled[index] + house->BuildingsKilled[index];
		}
		return(kills);
	}

	int Alive_Of(HouseClass const * house)
	{
		// The transport that brings a survivor is not one.
		return(house->CurUnits + house->CurInfantry + house->CurAircraft - StartDelivery::Carriers_Of(house));
	}

	/*
	 * Where a destroyed house comes back: the safest passable cell inside the active safe zone
	 * furthest from every living enemy unit, so nobody returns into a fight or onto Hill_Cell().
	 */
	Cell Respawn_Cell(HouseClass const * house)
	{
		std::vector<Cell> enemies = StartDelivery::Carried_Enemies(house);
		auto collect_enemy = [&](FootClass const * foot) {
			if (foot == NULL || foot->IsInLimbo || foot->Strength <= 0 || Same_Team(house, foot->House) || !Takes_Part(foot->House) || StartDelivery::Is_Carrier(foot)) return;
			enemies.push_back(foot->Center_Coord().As_Cell());
		};
		for (int u = 0; u < Units.Count(); u++) collect_enemy(Units[u]);
		for (int i = 0; i < Infantry.Count(); i++) collect_enemy(Infantry[i]);
		for (int a = 0; a < Aircraft.Count(); a++) collect_enemy(Aircraft[a]);

		auto nearest_enemy_dist2 = [&](Cell const & candidate) -> long long {
			if (enemies.empty()) {
				return(0x3FFFFFFFLL);
			}
			long long nearest = 0x7FFFFFFFFFFFLL;
			for (Cell const & enemy : enemies) {
				long long const dx = (long long)candidate.X - enemy.X;
				long long const dy = (long long)candidate.Y - enemy.Y;
				long long const d2 = dx * dx + dy * dy;
				if (d2 < nearest) {
					nearest = d2;
				}
			}
			return(nearest);
		};

		Cell best = CELL_NONE;
		long long bestvalue = -1;

		// First consider any safe numbered spawn waypoints when present.
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * owner = Houses[index];
			if (owner == NULL || owner->IsObserver || owner->Class->IsMultiplayPassive || owner->SpawnWaypoint < 0) continue;
			Cell const start = Scen->Get_Waypoint_Cell((WAYPOINT)owner->SpawnWaypoint);
			if (!Map.In_Playable_Radar(start) || !ZoneMode::Cell_Is_Safe(start)) continue;
			if (!Map.Is_Clear_To_Move(start, 1, 1, SPEED_FOOT, -1, MZONE_NORMAL, -1, false, false)) continue;

			long long const d2 = nearest_enemy_dist2(start);
			if (d2 > bestvalue) {
				bestvalue = d2;
				best = start;
			}
		}
		if (best != CELL_NONE) {
			return(best);
		}

		// Waypoint-free / free-spread Sole Survivor: scan safe passable playable cells on a deterministic
		// grid (preferring open 3x3 patches, falling back to 1x1 passable cells) furthest from enemies.
		int const size = std::min(Map.PlayRect.Width + Map.PlayRect.Height + 1, (int)MAP_CELL_W);
		Cell best_open = CELL_NONE;
		long long best_open_d2 = -1;
		Cell best_any = CELL_NONE;
		long long best_any_d2 = -1;

		for (int y = 0; y < size; y += 2) {
			for (int x = 0; x < size; x += 2) {
				Cell const cell((short)x, (short)y);
				if (!Map.In_Playable_Radar(cell) || !ZoneMode::Cell_Is_Safe(cell)) continue;
				if (!Map.Is_Clear_To_Move(cell, 1, 1, SPEED_FOOT, -1, MZONE_NORMAL, -1, false, false)) continue;
				if (Map[cell].Cell_Techno() != NULL) continue;

				long long const d2 = nearest_enemy_dist2(cell);
				if (d2 > best_any_d2) {
					best_any_d2 = d2;
					best_any = cell;
				}
				if (x > 0 && y > 0 && d2 > best_open_d2
					&& Map.Is_Clear_To_Move(Cell((short)(x - 1), (short)(y - 1)), 3, 3, SPEED_FOOT, -1, MZONE_NORMAL, -1, false, false)) {
					best_open_d2 = d2;
					best_open = cell;
				}
			}
		}

		if (best_open != CELL_NONE) {
			return(best_open);
		}
		if (best_any != CELL_NONE) {
			return(best_any);
		}
		return(GameModes::Hill_Cell());
	}

	void Survivor_AI(GameModeType const & mode)
	{
		if (HillDecided) {
			return;
		}

		char text[128];
		if (mode.RespawnSeconds > 0) {
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass * house = Houses[index];
				if (!Takes_Part(house) || house->HeapID < 0 || house->HeapID >= HOLD_SLOTS) continue;
				unsigned & due = RespawnAt[house->HeapID];
				if (Alive_Of(house) > 0) {
					due = 0;
					continue;
				}
				if (due == 0) {
					int const wait = mode.RespawnSeconds * TICKS_PER_SECOND;
					bool const carried = StartDelivery::Brings_Back();
					due = Frame + (unsigned)(carried ? std::max(wait, StartDelivery::Carry_Frames()) : wait);
					if (!carried) continue;
				}
				// The transport is called as late as it can be, so that the place is chosen from where the enemies are now.
				if (Frame < due && Frame + StartDelivery::Carry_Frames() >= due && StartDelivery::Brings_Back() && !StartDelivery::Is_Carrying(house)) {
					StartDelivery::Carry_Back(house, Respawn_Cell(house), (int)due);
				}
				if (Frame >= due && (StartDelivery::Is_Carrying(house) ? GameModes::Land_Survivor(house) : GameModes::Spawn_Survivor(house, Respawn_Cell(house))) != NULL) {
					due = 0;
					std::snprintf(text, sizeof(text), "%s is back in the fight.", (char const *)house->IniName);
					Announce(text);
					if (house == PlayerPtr) {
						Speak(VOX_SURV_RESPAWN);
					} else if (PlayerPtr != NULL && !PlayerPtr->IsObserver && !PlayerPtr->Is_Ally(house)) {
						Speak(VOX_SURV_ENEMY_RESPAWN);
					}
				}
			}
		}

		if (mode.KillLimit <= 0 || Frame % HILL_TICK != 0) {
			return;
		}
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Takes_Part(house) || house->HeapID < 0 || house->HeapID >= HOLD_SLOTS) continue;
			int kills = Kills_Of(house);
			if (kills > LastKills[house->HeapID]) {
				std::snprintf(text, sizeof(text), "%s: %d of %d kills.", (char const *)house->IniName, std::min(kills, mode.KillLimit), mode.KillLimit);
				Announce(text);
				if (mode.KillLimit > 1 && LastKills[house->HeapID] < mode.KillLimit - 1 && kills == mode.KillLimit - 1) {
					Speak(VOX_SURV_FINAL_KILL);
				}
			}
			LastKills[house->HeapID] = kills;
			if (kills >= mode.KillLimit) {
				HillHolder = house->HeapID;
				HillDecided = true;
				std::snprintf(text, sizeof(text), "%s is the sole survivor.", (char const *)house->IniName);
				Announce(text);
				Speak(VOX_SURV_CHAMPION);
				for (int other = 0; other < Houses.Count(); other++) {
					HouseClass * loser = Houses[other];
					if (Takes_Part(loser) && !Same_Team(house, loser)) {
						loser->Flag_To_Die();
					}
				}
				return;
			}
		}
	}

	// The nearest crate within reach of a cell, or CELL_NONE.
	Cell Nearest_Crate(Cell const & from, int reach)
	{
		Cell best = CELL_NONE;
		int bestdist = reach + 1;
		for (int dy = -reach; dy <= reach; dy++) {
			for (int dx = -reach; dx <= reach; dx++) {
				Cell cell(from.X + dx, from.Y + dy);
				if (!Map.In_Playable_Radar(cell)) continue;
				if (!ZoneMode::Cell_Is_Safe(cell)) continue;
				OverlayType overlay = Map[cell].Overlay;
				if (overlay == OVERLAY_NONE || !OverlayTypes[overlay]->IsCrate) continue;
				int dist = Distance(from, cell);
				if (dist < bestdist) {
					bestdist = dist;
					best = cell;
				}
			}
		}
		return(best);
	}

	/*
	 * A computer's lone unit picks up crates it passes close to, goes out of its way for one
	 * when hurt, and otherwise hunts.
	 */
	void Survivor_House_AI(HouseClass * house)
	{
		auto drive = [&](FootClass * foot) {
			if (foot->House != house || foot->IsInLimbo || foot->Strength <= 0 || foot->Team != NULL || StartDelivery::Is_Carrier(foot)) return;
			if (ZoneMode::Steer(foot)) return;
			Cell at = foot->Center_Coord().As_Cell();
			bool hurt = foot->Get_Health_Ratio() < 0.5;
			Cell crate = Nearest_Crate(at, hurt ? 14 : 7);
			MissionType mission = foot->Get_Mission();
			if (crate != CELL_NONE && (hurt || mission != MISSION_ATTACK)) {
				foot->Assign_Target(NULL);
				foot->Assign_Destination(&Map[crate]);
				foot->Assign_Mission(MISSION_MOVE);
				return;
			}
			if (mission != MISSION_HUNT && mission != MISSION_ATTACK && mission != MISSION_MOVE) {
				foot->Assign_Mission(MISSION_HUNT);
			}
		};
		for (int index = 0; index < Units.Count(); index++) drive(Units[index]);
		for (int index = 0; index < Infantry.Count(); index++) drive(Infantry[index]);
	}
}


namespace
{
	/*
	 * Orbital Drop. Each player has a dropship bay instead of a base and is reinforced by
	 * dropship waves on its own clock (the modes' clock, so a wave is as long on every game
	 * speed); neutral drop zones pay their holders and speed their waves up. Everything below
	 * DropConfig is match state: saved (GameModes::Serialize) and in the sync check (Drop_CRC).
	 * DropConfig is read from the mode's rule overlay ([OrbitalDrop] and [DropshipWeights]),
	 * which every machine in a match has the same copy of.
	 */
	constexpr int DROP_ZONE_MAX = 3;
	constexpr int DROP_SHIP_SLOTS = 8;
	constexpr int DROP_TIERS = 3;
	constexpr int DROP_SHIPS = 2;
	constexpr int DROP_PRESET_MAX = 8;
	constexpr int DROP_SIDES = 2;			// 0 GDI, 1 Nod.
	char const * const DROP_SECTION = "OrbitalDrop";
	char const * const DROP_SIDE_SECTION[DROP_SIDES] = {DROP_SECTION, "OrbitalDropNod"};

	typedef std::vector<TechnoTypeClass const *> DropManifestType;

	// A unit the bays know: its weight, and for one a side's bay screen offers, when and how many.
	struct DropCargoType
	{
		TechnoTypeClass const * Type;
		int Tons;
		int Tier;
		int MaxAlive;
		bool Listed[DROP_SIDES];
	};

	// What one side plays the mode with: the building its waves come to, what carries them and what they bring.
	struct DropSideType
	{
		char Bay[32];
		char Ship[32];
		BuildingTypeClass const * BayType;		// GDI's where the ruleset lacks this side's.
		DropManifestType Manifest[DROP_TIERS][2];
		DropManifestType Light;
		std::vector<TechnoTypeClass const *> Catalog;	// In the bay screen's order.
		int Presets;
		char PresetName[DROP_PRESET_MAX][24];
		DropManifestType Preset[DROP_PRESET_MAX];
	};

	struct DropConfigType
	{
		bool Loaded;
		int Mode;
		DropSideType Side[DROP_SIDES];
		int Capacity;				// Tons one dropship carries.
		int Stipend;				// Paid per intact bay every StipendMs.
		int StipendMs;
		int ZonePay;				// Paid per held zone every ZonePayMs, shared by the holders on it.
		int ZonePayMs;
		int ZoneRadius;
		int ZoneBoostMs;			// Taken off the holding team's wave clocks per zone each ZonePayMs.
		int ZoneBoostCapMs;
		int ForwardFee;				// Per wave sent to a forward landing zone.
		int ForwardFreeZones;		// Zones held that waive the fee.
		int ForwardBayDistance;		// A forward zone keeps this many cells from every enemy bay.
		int FirstWaveMs;
		int LockMs;					// Before a wave launches its manifest is fixed for this long.
		int PrematchMs;				// Network games: the first wave goes after this whoever is ready.
		int CreditsCap;				// Most credits a house starts with; 0 for the lobby's figure.
		bool StipendNeedsSpike;		// The stipend goes only to a house holding a Tiberium Spike.
		int SpikeMinPath;			// Starting spikes: path steps from the bay apron, nearest and farthest.
		int SpikeMaxPath;
		int SpikeSpacing;			// Cells between any two spikes along either axis.
		int ContestedSpacing;		// Cells a contested spike keeps from every other spike.
		std::vector<DropCargoType> Cargo;
		// A tunnelling transport has no flight, so it keeps a dropship's times: frames from the launch until the first
		// unit is out, for each ten cells flown on top, and between one unit and the next.
		int FlightBase;
		int FlightPerTen;
		int UnloadFrames;
		int SurfaceFrames;			// What it takes itself from starting up until its first unit is out.
	};
	DropConfigType DropConfig{};

	/*
	 * A ship's bought cargo is stored as type codes (Cargo_Code) with the price paid for each,
	 * so that unloading refunds exactly what was spent.
	 */
	struct DropHouseType
	{
		int Wave;					// Waves sent so far.
		long long DueMs;			// The modes' clock when the next one is due.
		Cell LZ;					// Forward landing zone, or CELL_NONE for the bay apron.
		bool Waiting;				// Due but held back at the last look.
		short Load[DROP_SHIPS][DROP_SHIP_SLOTS];	// Bought cargo, 0 for an empty seat; packed to the front.
		int Price[DROP_SHIPS][DROP_SHIP_SLOTS];
		short Last[DROP_SHIPS][DROP_SHIP_SLOTS];	// What each ship flew last.
		bool Hold;
		bool Auto;
		bool Ready;					// Launched its first wave (the pre-match bay).
	};
	DropHouseType DropHouse[HOLD_SLOTS] = {};
	bool DropPrematch = false;		// The first wave waits for every player to launch it.
	long long DropPrematchEndMs = -1;	// When it goes anyway; -1 for never (skirmish).
	Cell DropZoneCell[DROP_ZONE_MAX] = {};
	int DropZoneTotal = 0;
	int DropZoneHolderId[DROP_ZONE_MAX] = {-1, -1, -1};
	bool DropZoneContest[DROP_ZONE_MAX] = {};
	long long DropZoneClock = 0;
	long long DropStipendClock = 0;

	// A tunnelling transport on its way: it stays off the map, with its cargo aboard, until it is time to come up.
	struct DropDiggerType
	{
		int Id;
		Cell Landing;
		int SurfaceAt;				// Frame it starts to come up.
	};
	std::vector<DropDiggerType> DropDiggers;

	int Side_Of(HouseClass const * house)
	{
		return(house != NULL && house->ActLike == HOUSE_BAD ? 1 : 0);
	}

	DropSideType const & Side_Config(HouseClass const * house)
	{
		return(DropConfig.Side[Side_Of(house)]);
	}

	TechnoTypeClass const * Cargo_Type(char const * name)
	{
		InfantryType infantry = InfantryTypeClass::From_Name(name);
		if (infantry != INFANTRY_NONE) {
			return(InfantryTypes[infantry]);
		}
		UnitType unit = UnitTypeClass::From_Name(name);
		if (unit != UNIT_NONE) {
			return(UnitTypes[unit]);
		}
		return(NULL);
	}

	// The weight classes of the design (docs/dropship_mode.md); a type not listed weighs by cost.
	int Default_Weight(char const * name, TechnoTypeClass const * type)
	{
		static struct {
			char const * Name;
			int Tons;
		} const table[] = {
			{"E1", 1}, {"E2", 1}, {"ENGINEER", 1}, {"MEDIC", 1}, {"JUMPJET", 1}, {"GHOST", 1},
			{"SMECH", 2}, {"LIMPET", 2}, {"APC", 2}, {"LPST", 2},
			{"MMCH", 3}, {"HVR", 3}, {"JUGG", 3}, {"MOBILEMP", 3},
			{"SONIC", 4}, {"HMEC", 6},
			{"E3", 1}, {"CYC2", 1}, {"CYBORG", 2}, {"BGGY", 2}, {"BIKE", 2}, {"SAPC", 2},
			{"TTNK", 3}, {"SUBTANK", 3}, {"ART2", 3}, {"REPAIR", 3}, {"REAPER", 3}, {"STNK", 3},
		};
		for (auto const & entry : table) {
			if (stricmp(entry.Name, name) == 0) return(entry.Tons);
		}
		if (type->RTTI == RTTI_INFANTRYTYPE) return(1);
		return(std::clamp((type->Raw_Cost() + 399) / 400, 2, 6));
	}

	// The bays' entry for a type, added (unlisted) the first time a manifest names it.
	DropCargoType & Know_Cargo(CCINIClass const & ini, char const * name, TechnoTypeClass const * type)
	{
		for (DropCargoType & entry : DropConfig.Cargo) {
			if (entry.Type == type) return(entry);
		}
		DropCargoType entry{};
		entry.Type = type;
		entry.Tons = std::clamp(ini.Get_Int("DropshipWeights", name, Default_Weight(name, type)), 1, 32);
		entry.Tier = 1;
		DropConfig.Cargo.push_back(entry);
		return(DropConfig.Cargo.back());
	}

	DropCargoType const * Cargo_Entry(TechnoTypeClass const * type)
	{
		for (DropCargoType const & entry : DropConfig.Cargo) {
			if (entry.Type == type) return(&entry);
		}
		return(NULL);
	}

	int Tons_Of(TechnoTypeClass const * type)
	{
		DropCargoType const * entry = Cargo_Entry(type);
		return(entry != NULL ? entry->Tons : DropConfig.Capacity);
	}

	// A manifest keeps the listed types the ruleset has, in order, while they fit one dropship.
	void Read_Manifest(CCINIClass const & ini, char const * section, char const * key, char const * fallback, DropManifestType & out)
	{
		out.clear();
		char list[256];
		ini.Get_String(section, key, fallback, list, sizeof(list));
		int tons = 0;
		for (char * name = std::strtok(list, ", \t"); name != NULL; name = std::strtok(NULL, ", \t")) {
			TechnoTypeClass const * type = Cargo_Type(name);
			if (type == NULL) {
				continue;
			}
			int weight = Know_Cargo(ini, name, type).Tons;
			if (tons + weight > DropConfig.Capacity || (int)out.size() >= DROP_SHIP_SLOTS) {
				continue;
			}
			tons += weight;
			out.push_back(type);
		}
	}

	/*
	 * The units a side's bay screen offers, in order, with the first wave tier that may carry each
	 * and how many a house may have at once (the design's weight classes and tiers). Types the
	 * ruleset lacks are left out, so Firestorm units vanish from a Tiberian Sun match.
	 */
	void Read_Catalog(CCINIClass const & ini, int side)
	{
		static struct {
			char const * Name;
			int Tier;
			int MaxAlive;
		} const defaults[] = {
			{"JUMPJET", 2, 0}, {"APC", 2, 0}, {"LPST", 2, 0}, {"HVR", 2, 0}, {"JUGG", 2, 0}, {"MOBILEMP", 2, 0},
			{"GHOST", 3, 1}, {"SONIC", 3, 0}, {"HMEC", 3, 1},
			{"BIKE", 2, 0}, {"SAPC", 2, 0}, {"SUBTANK", 2, 0}, {"ART2", 2, 0}, {"REPAIR", 2, 0}, {"REAPER", 2, 0},
			{"STNK", 3, 0}, {"CYC2", 3, 1},
		};
		static char const * const catalogs[DROP_SIDES] = {
			"E1,E2,MEDIC,ENGINEER,JUMPJET,GHOST,SMECH,LIMPET,APC,LPST,MMCH,HVR,JUGG,MOBILEMP,SONIC,HMEC",
			"E1,E3,ENGINEER,CYBORG,CYC2,BGGY,BIKE,LIMPET,SAPC,TTNK,SUBTANK,ART2,REPAIR,REAPER,STNK",
		};
		DropSideType & roster = DropConfig.Side[side];
		char const * const section = DROP_SIDE_SECTION[side];
		char list[512];
		ini.Get_String(section, "Catalog", catalogs[side], list, sizeof(list));
		for (char * name = std::strtok(list, ", \t"); name != NULL; name = std::strtok(NULL, ", \t")) {
			TechnoTypeClass const * type = Cargo_Type(name);
			if (type == NULL || std::find(roster.Catalog.begin(), roster.Catalog.end(), type) != roster.Catalog.end()) {
				continue;
			}
			int tier = 1;
			int alive = 0;
			for (auto const & entry : defaults) {
				if (stricmp(entry.Name, name) == 0) {
					tier = entry.Tier;
					alive = entry.MaxAlive;
				}
			}
			DropCargoType & entry = Know_Cargo(ini, name, type);
			entry.Tier = std::clamp(ini.Get_Int("DropshipTiers", name, tier), 1, DROP_TIERS);
			entry.MaxAlive = std::clamp(ini.Get_Int("DropshipLimits", name, alive), 0, 99);
			entry.Listed[side] = true;
			roster.Catalog.push_back(type);
		}

		static char const * const preset_names[DROP_SIDES][6] = {
			{"RIFLE SQUAD", "WOLVERINE PACK", "TITAN LANCE", "HOVER STRIKE", "SIEGE", "MAMMOTH"},
			{"ROCKET SQUAD", "BUGGY PACK", "TICK TANK LANCE", "CYCLE RAID", "SIEGE", "STEALTH STRIKE"},
		};
		static char const * const preset_lists[DROP_SIDES][6] = {
			{"E1,E1,E1,E1,E2,E2,MEDIC,ENGINEER", "SMECH,SMECH,SMECH,E2,E2", "MMCH,MMCH,SMECH", "HVR,HVR,SMECH", "SONIC,MMCH,E1", "HMEC,SMECH"},
			{"E1,E1,E1,E1,E3,E3,E3,ENGINEER", "BGGY,BGGY,BGGY,E3,E3", "TTNK,TTNK,BGGY", "BIKE,BIKE,BIKE,BIKE", "ART2,TTNK,E3,E1", "STNK,STNK,BIKE"},
		};
		roster.Presets = 1;
		std::strcpy(roster.PresetName[0], "STANDARD");
		for (int index = 0; index + 1 < DROP_PRESET_MAX; index++) {
			char key[24];
			char name[24];
			std::snprintf(key, sizeof(key), "PresetName%d", index + 1);
			ini.Get_String(section, key, index < (int)ARRAY_SIZE(preset_names[side]) ? preset_names[side][index] : "", name, sizeof(name));
			std::snprintf(key, sizeof(key), "Preset%d", index + 1);
			DropManifestType & preset = roster.Preset[roster.Presets];
			Read_Manifest(ini, section, key, index < (int)ARRAY_SIZE(preset_lists[side]) ? preset_lists[side][index] : "", preset);
			if (name[0] == '\0' || preset.empty()) {
				continue;
			}
			std::snprintf(roster.PresetName[roster.Presets], sizeof(roster.PresetName[0]), "%s", name);
			roster.Presets++;
		}
	}

	// Cargo travels in events and saves as its kind and type number.
	short Cargo_Code(TechnoTypeClass const * type)
	{
		if (type == NULL) return(0);
		int const id = type->Fetch_Heap_ID();
		if (id < 0 || id >= 0x1000) return(0);
		if (type->RTTI == RTTI_INFANTRYTYPE) return((short)(0x1000 | id));
		if (type->RTTI == RTTI_UNITTYPE) return((short)(0x2000 | id));
		return(0);
	}

	TechnoTypeClass const * Code_Type(int code)
	{
		int const id = code & 0x0FFF;
		switch ((code >> 12) & 0xF) {
			case 1:
				return(id < InfantryTypes.Count() ? InfantryTypes[id] : NULL);
			case 2:
				return(id < UnitTypes.Count() ? UnitTypes[id] : NULL);
			default:
				return(NULL);
		}
	}

	void Load_Drop_Config(void)
	{
		int const mode = Session.Options.GameMode;
		if (DropConfig.Loaded && DropConfig.Mode == mode) {
			return;
		}
		DropConfig.Loaded = true;
		DropConfig.Mode = mode;

		// A missing overlay leaves every value at its default.
		CCINIClass ini;
		GameModes::Rules_Overlay(ini);
		DropConfig.Capacity = std::clamp(ini.Get_Int(DROP_SECTION, "Capacity", 8), 1, 32);
		DropConfig.Stipend = std::clamp(ini.Get_Int(DROP_SECTION, "Stipend", 200), 0, 10000);
		DropConfig.StipendMs = std::clamp(ini.Get_Int(DROP_SECTION, "StipendSeconds", 10), 1, 600) * 1000;
		DropConfig.ZonePay = std::clamp(ini.Get_Int(DROP_SECTION, "ZonePay", 150), 0, 10000);
		DropConfig.ZonePayMs = std::clamp(ini.Get_Int(DROP_SECTION, "ZonePaySeconds", 5), 1, 600) * 1000;
		DropConfig.ZoneRadius = std::clamp(ini.Get_Int(DROP_SECTION, "ZoneRadius", 4), 2, 8);
		DropConfig.ZoneBoostMs = std::clamp(ini.Get_Int(DROP_SECTION, "ZoneBoostMs", 2500), 0, 60000);
		DropConfig.ZoneBoostCapMs = std::clamp(ini.Get_Int(DROP_SECTION, "ZoneBoostCapMs", 5000), 0, 60000);
		DropConfig.ForwardFee = std::clamp(ini.Get_Int(DROP_SECTION, "ForwardFee", 200), 0, 10000);
		DropConfig.ForwardFreeZones = std::clamp(ini.Get_Int(DROP_SECTION, "ForwardFreeZones", 2), 0, DROP_ZONE_MAX + 1);
		DropConfig.ForwardBayDistance = std::clamp(ini.Get_Int(DROP_SECTION, "ForwardBayDistance", 6), 0, 32);
		DropConfig.FirstWaveMs = std::clamp(ini.Get_Int(DROP_SECTION, "FirstWaveSeconds", 1), 0, 600) * 1000;
		DropConfig.LockMs = std::clamp(ini.Get_Int(DROP_SECTION, "LockSeconds", 10), 0, 60) * 1000;
		DropConfig.PrematchMs = std::clamp(ini.Get_Int(DROP_SECTION, "PrematchSeconds", 45), 5, 600) * 1000;
		DropConfig.CreditsCap = std::clamp(ini.Get_Int(DROP_SECTION, "StartCreditsCap", 2500), 0, 1000000);
		DropConfig.StipendNeedsSpike = ini.Get_Bool(DROP_SECTION, "StipendNeedsSpike", true);
		DropConfig.SpikeMinPath = std::clamp(ini.Get_Int(DROP_SECTION, "SpikeMinPath", 6), 2, 40);
		DropConfig.SpikeMaxPath = std::clamp(ini.Get_Int(DROP_SECTION, "SpikeMaxPath", 14), DropConfig.SpikeMinPath, 60);
		DropConfig.SpikeSpacing = std::clamp(ini.Get_Int(DROP_SECTION, "SpikeSpacing", 4), 2, 20);
		DropConfig.ContestedSpacing = std::clamp(ini.Get_Int(DROP_SECTION, "ContestedSpikeSpacing", 8), 2, 40);
		DropConfig.FlightBase = std::clamp(ini.Get_Int(DROP_SECTION, "FlightBase", 135), 0, 1000);
		DropConfig.FlightPerTen = std::clamp(ini.Get_Int(DROP_SECTION, "FlightPerTenCells", 46), 0, 1000);
		DropConfig.SurfaceFrames = std::clamp(ini.Get_Int(DROP_SECTION, "SurfaceFrames", 130), 0, 1000);
		DropConfig.UnloadFrames = std::clamp(ini.Get_Int(DROP_SECTION, "UnloadFrames", 33), 1, 300);
		DropConfig.Cargo.clear();

		static char const * const bays[DROP_SIDES] = {"GADROP", "NATUNL"};
		static char const * const ships[DROP_SIDES] = {"DSHP", "MNTK"};
		static char const * const keys[DROP_TIERS][2] = {{"Tier1A", "Tier1B"}, {"Tier2A", "Tier2B"}, {"Tier3A", "Tier3B"}};
		static char const * const fallbacks[DROP_SIDES][DROP_TIERS][2] = {
			{
				{"E1,E1,E1,E2,E2,ENGINEER,SMECH", "MMCH,SMECH,E1,E1,MEDIC"},
				{"MMCH,HVR,SMECH", "MMCH,SMECH,E2,E2,E1"},
				{"SONIC,MMCH,E1", "HVR,MMCH,SMECH"},
			},
			{
				{"E1,E1,E1,E1,E3,ENGINEER,BGGY", "TTNK,BGGY,CYBORG,E1"},
				{"TTNK,SUBTANK,BIKE", "TTNK,BGGY,E3,E1,E1"},
				{"STNK,TTNK,E3,E1", "ART2,TTNK,E3,E1"},
			},
		};
		static char const * const lights[DROP_SIDES] = {"E1,E1,E1,E1,E2,E2,SMECH", "E1,E1,E1,E1,E1,E3,BGGY"};
		for (int side = 0; side < DROP_SIDES; side++) {
			DropSideType & roster = DropConfig.Side[side];
			char const * const section = DROP_SIDE_SECTION[side];
			roster = DropSideType{};
			ini.Get_String(section, "Bay", bays[side], roster.Bay, sizeof(roster.Bay));
			ini.Get_String(section, "Dropship", ships[side], roster.Ship, sizeof(roster.Ship));
			StructType const bay = BuildingTypeClass::From_Name(roster.Bay);
			roster.BayType = bay != STRUCT_NONE ? BuildingTypes[bay] : DropConfig.Side[0].BayType;
			Read_Catalog(ini, side);
			for (int tier = 0; tier < DROP_TIERS; tier++) {
				for (int ship = 0; ship < 2; ship++) {
					Read_Manifest(ini, section, keys[tier][ship], fallbacks[side][tier][ship], roster.Manifest[tier][ship]);
				}
			}
			Read_Manifest(ini, section, "Light", lights[side], roster.Light);
		}
	}

	BuildingTypeClass const * Bay_Type(int side)
	{
		Load_Drop_Config();
		return(DropConfig.Side[side].BayType);
	}

	// What flies GDI's waves in, and every other mode's deliveries.
	AircraftTypeClass const * Ship_Type(void)
	{
		Load_Drop_Config();
		AircraftType id = AircraftTypeClass::From_Name(DropConfig.Side[0].Ship);
		return(id == AIRCRAFT_NONE ? NULL : AircraftTypes[id]);
	}

	TechnoTypeClass const * Transport_Type(HouseClass const * house)
	{
		char const * const name = Side_Config(house).Ship;
		UnitType const unit = UnitTypeClass::From_Name(name);
		if (unit != UNIT_NONE) {
			return(UnitTypes[unit]);
		}
		AircraftType const craft = AircraftTypeClass::From_Name(name);
		return(craft != AIRCRAFT_NONE ? (TechnoTypeClass const *)AircraftTypes[craft] : (TechnoTypeClass const *)Ship_Type());
	}

	bool Is_Bay_Type(BuildingTypeClass const * type)
	{
		return(type != NULL && (type == Bay_Type(0) || type == Bay_Type(1)));
	}

	// An intact bay of either side: a captured one serves its new owner.
	bool Is_Bay(BuildingClass const * building)
	{
		return(building != NULL && Is_Bay_Type(building->Class) && !building->IsInLimbo && building->Strength > 0);
	}

	int Bays_Of(HouseClass const * house)
	{
		int count = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			if (Is_Bay(Buildings[index]) && Buildings[index]->House == house) count++;
		}
		return(count);
	}

	BuildingClass * First_Bay(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			if (Is_Bay(Buildings[index]) && Buildings[index]->House == house) return(Buildings[index]);
		}
		return(NULL);
	}

	// The open ground in front of a bay that its waves land on, clear of the footprint.
	Cell Bay_Apron(BuildingClass const * bay)
	{
		Cell corner = bay->PositionCoord.As_Cell();
		return(Cell(corner.X + bay->Class->Width() / 2, corner.Y + bay->Class->Height() + 2));
	}

	DropHouseType * Drop_State(HouseClass const * house)
	{
		return(house != NULL && house->HeapID >= 0 && house->HeapID < HOLD_SLOTS ? &DropHouse[house->HeapID] : NULL);
	}

	bool Team_Holds(HouseClass const * house, int zone)
	{
		int holder = DropZoneHolderId[zone];
		return(holder >= 0 && holder < Houses.Count() && Houses[holder] != NULL && Same_Team(house, Houses[holder]));
	}

	int Zones_Held(HouseClass const * house)
	{
		int held = 0;
		for (int zone = 0; zone < DropZoneTotal; zone++) {
			if (Team_Holds(house, zone)) held++;
		}
		return(held);
	}

	bool In_Held_Zone(HouseClass const * house, Cell const & cell)
	{
		for (int zone = 0; zone < DropZoneTotal; zone++) {
			if (Team_Holds(house, zone) && Distance(cell, DropZoneCell[zone]) <= DropConfig.ZoneRadius) return(true);
		}
		return(false);
	}

	bool Ground_Is_Open(Cell const & cell)
	{
		return(Map.In_Playable_Radar(cell) && Map[cell].Is_Clear_To_Move(SPEED_TRACK, true, true) && Map[cell].Cell_Building() == NULL);
	}

	// The nearest cell to the wanted one with open ground on it and around it, or CELL_NONE.
	Cell Open_Plateau(Cell const & want, int reach)
	{
		for (int radius = 0; radius <= reach; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					if (std::max(abs(dx), abs(dy)) != radius) continue;
					Cell cell(want.X + dx, want.Y + dy);
					bool open = true;
					for (int ny = -1; ny <= 1 && open; ny++) {
						for (int nx = -1; nx <= 1 && open; nx++) {
							open = Ground_Is_Open(Cell(cell.X + nx, cell.Y + ny));
						}
					}
					if (open) return(cell);
				}
			}
		}
		return(CELL_NONE);
	}

	/*
	 * Where one dropship of a wave sets down: the nearest playable, passable cell to the
	 * landing zone with an exit neighbour that no other dropship is bound for or occupying,
	 * kept well apart from sibling ships so disembarking cargo does not block the next ship.
	 */
	Cell Landing_Cell(Cell const & want, DynamicVectorClass<Cell> const & taken, HouseClass const * house = NULL, FootClass const * ignore = NULL)
	{
		std::vector<DropLZ::CellCoord> reserved;
		reserved.reserve((size_t)taken.Count() + (size_t)Aircraft.Count());
		for (int index = 0; index < taken.Count(); index++) {
			reserved.push_back(DropLZ::CellCoord{ taken[index].X, taken[index].Y });
		}
		for (int index = 0; index < Aircraft.Count(); index++) {
			AircraftClass const * other = Aircraft[index];
			if (other == NULL || other == ignore || !other->IsActive || other->IsInLimbo || other->Strength <= 0) {
				continue;
			}
			if (other->NavCom != NULL && other->NavCom->RTTI == RTTI_CELL) {
				Cell const nav = other->NavCom->Center_Coord().As_Cell();
				reserved.push_back(DropLZ::CellCoord{ nav.X, nav.Y });
			} else if (other->Class->IsDropship && (other->HeightAGL == 0 || !other->Locomotion->Is_Moving())) {
				Cell const pos = other->PositionCoord.As_Cell();
				reserved.push_back(DropLZ::CellCoord{ pos.X, pos.Y });
			}
		}
		for (DropDiggerType const & digger : DropDiggers) {
			reserved.push_back(DropLZ::CellCoord{ digger.Landing.X, digger.Landing.Y });
		}
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * other = Units[index];
			if (other != NULL && other != ignore && other->IsALoaner && other->Class->IsDropship && !other->IsInLimbo && other->Strength > 0) {
				Cell const pos = other->PositionCoord.As_Cell();
				reserved.push_back(DropLZ::CellCoord{ pos.X, pos.Y });
			}
		}

		// Both sides land by one rule, so neither has ground the other cannot use: where a Montauk can come up if
		// there is any such cell within reach, else any open cell.
		bool dirt = GameModes::Is_Drop_Active();
		auto probe = [&](int x, int y) -> DropLZ::CellStatus {
			Cell const cell(x, y);
			if (!Map.In_Playable_Radar(cell)) {
				return(DropLZ::CELL_IMPASSABLE);
			}
			CellClass const & cptr = Map[cell];
			if (cptr.Cell_Building() != NULL ||
				(dirt && !cptr.Can_Burrow_Here()) ||
				!cptr.Is_Clear_To_Move(SPEED_TRACK, true, true) ||
				!cptr.Is_Clear_To_Move(SPEED_WINGED, true, true)) {
				return(DropLZ::CELL_IMPASSABLE);
			}
			if (cptr.Cell_Object() != NULL) {
				if (house == NULL) {
					return(DropLZ::CELL_IMPASSABLE);
				}
				bool has_ally = false;
				for (ObjectClass const * occ = cptr.Cell_Occupier(); occ != NULL; occ = occ->Next) {
					if (occ == ignore || Is_Ground_Cover(occ)) continue;
					if (occ->Is_Foot() && occ->RTTI != RTTI_AIRCRAFT && house->Is_Ally(occ)) {
						has_ally = true;
					} else {
						return(DropLZ::CELL_IMPASSABLE);
					}
				}
				return(has_ally ? DropLZ::CELL_FRIENDLY_FOOT_ONLY : DropLZ::CELL_IMPASSABLE);
			}
			if (!cptr.Is_Clear_To_Move(SPEED_TRACK, false, false) || !cptr.Is_Clear_To_Move(SPEED_WINGED, false, false)) {
				return(DropLZ::CELL_IMPASSABLE);
			}
			for (int ny = -1; ny <= 1; ny++) {
				for (int nx = -1; nx <= 1; nx++) {
					if (nx == 0 && ny == 0) continue;
					Cell const adj(cell.X + nx, cell.Y + ny);
					if (Map.In_Playable_Radar(adj) &&
						(Map[adj].Is_Clear_To_Move(SPEED_TRACK, false, false) || Map[adj].Is_Clear_To_Move(SPEED_FOOT, false, false))) {
						return(DropLZ::CELL_OPEN_WITH_EXIT);
					}
				}
			}
			return(DropLZ::CELL_OPEN_NO_EXIT);
		};

		DropLZ::CellCoord picked{};
		if (DropLZ::Find_Best_LZ(DropLZ::CellCoord{ want.X, want.Y }, reserved, DropLZ::MAX_SEARCH_RADIUS, house != NULL, probe, picked)) {
			return(Cell(picked.X, picked.Y));
		}
		if (dirt) {
			dirt = false;
			if (DropLZ::Find_Best_LZ(DropLZ::CellCoord{ want.X, want.Y }, reserved, DropLZ::MAX_SEARCH_RADIUS, house != NULL, probe, picked)) {
				return(Cell(picked.X, picked.Y));
			}
		}
		return(want);
	}

	// A cell just past the map's edge on the side nearest the given one, along the line out from the middle.
	Cell Off_Map_Cell(Cell const & from)
	{
		Cell middle(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
		int dx = from.X - middle.X;
		int dy = from.Y - middle.Y;
		if (dx == 0 && dy == 0) {
			dy = -1;
		}
		int const length = std::max(abs(dx), abs(dy));
		Cell last = from;
		int beyond = 0;
		for (int step = 1; step < 1024; step++) {
			Cell cell(from.X + dx * step / length, from.Y + dy * step / length);
			if (!Map.In_Radar(cell)) {
				break;
			}
			last = cell;
			if (!Map.In_Local_Radar(cell) && ++beyond >= 3) {
				break;
			}
		}
		return(last);
	}

	// The hold is a stack: loaded last to first so they leave in the manifest's order.
	void Load_Hold(FootClass * ship, DropManifestType const & cargo)
	{
		for (int index = (int)cargo.size() - 1; index >= 0; index--) {
			ScenarioInit++;
			FootClass * passenger = (FootClass *)cargo[index]->Create_One_Of(ship->House);
			ScenarioInit--;
			if (passenger == NULL) {
				continue;
			}
			ship->House->Apply_Granted_Veterancy(passenger);
			ship->Cargo.Attach(passenger);
			passenger->IsInTransport = true;
		}
	}

	// Sends one loaned dropship with the listed cargo from beyond the map edge to the landing cell.
	bool Launch_Dropship(HouseClass * house, AircraftTypeClass const * type, DropManifestType const & cargo, Cell const & landing)
	{
		ScenarioInit++;
		AircraftClass * ship = (AircraftClass *)type->Create_One_Of(house);
		ScenarioInit--;
		if (ship == NULL) {
			return(false);
		}
		ship->IsALoaner = true;
		Load_Hold(ship, cargo);

		Cell const entry = Off_Map_Cell(landing);
		ScenarioInit++;
		bool const placed = ship->Unlimbo(Coord(entry), DIR_N);
		ScenarioInit--;
		if (!placed) {
			delete ship;
			return(false);
		}
		ship->ArchiveTarget = &Map[landing];
		ship->Assign_Mission(MISSION_MOVE);
		ship->Assign_Destination(&Map[landing]);
		ship->Commence();
		return(true);
	}

	// Frames from the launch of a dropship to the cell until its first unit is out. A tunnelling transport takes as long.
	int Flight_Frames(Cell const & landing)
	{
		Coord const from(Off_Map_Cell(landing));
		Coord const to(landing);
		int const cells = Point2D(from).Distance_To(Point2D(to)) / CELL_LEPTON;
		return(DropConfig.FlightBase + cells * DropConfig.FlightPerTen / 10);
	}

	// Sends one loaned tunnelling transport with the listed cargo. It is made and loaded now, and stays off the map
	// until it comes up (Drop_Diggers_AI) in time to stand there when a dropship sent now would.
	bool Launch_Digger(HouseClass * house, UnitTypeClass const * type, DropManifestType const & cargo, Cell const & landing)
	{
		ScenarioInit++;
		UnitClass * digger = (UnitClass *)type->Create_One_Of(house);
		ScenarioInit--;
		if (digger == NULL) {
			return(false);
		}
		digger->IsALoaner = true;
		digger->IsTeamRecruitable = false;
		Load_Hold(digger, cargo);
		DropDiggers.push_back({(int)digger->Fetch_ID(), landing, (int)Frame + std::max(0, Flight_Frames(landing) - DropConfig.SurfaceFrames)});
		return(true);
	}

	bool Launch_Transport(HouseClass * house, TechnoTypeClass const * type, DropManifestType const & cargo, Cell const & landing)
	{
		return(type->RTTI == RTTI_UNITTYPE ? Launch_Digger(house, (UnitTypeClass const *)type, cargo, landing)
			: Launch_Dropship(house, (AircraftTypeClass const *)type, cargo, landing));
	}

	int Manifest_Cost(DropManifestType const & cargo, HouseClass * house)
	{
		int cost = 0;
		for (TechnoTypeClass const * type : cargo) {
			cost += type->Cost_Of(house);
		}
		return(cost);
	}

	/*
	 * What the house's next wave would be. With a bay: two ships for the first wave, from the
	 * fourth on, or while it holds two bays; otherwise one. The first wave is tier 1, the
	 * second tier 2, the rest tier 3. With no bay: one light ship, onto a zone its team holds.
	 */
	struct DropPlanType
	{
		int Ships;
		DropManifestType Cargo[2];
		Cell LZ;
		int Fee;
		bool Possible;
		bool Loaded;				// The cargo is the house's bought load, already paid for.
		int From[2];				// The bay ship each loaded ship's cargo comes from.
	};

	int Tier_Of(int wave)
	{
		return(wave <= 1 ? 1 : (wave == 2 ? 2 : 3));
	}

	int Load_Count(DropHouseType const & state, int ship)
	{
		int count = 0;
		while (count < DROP_SHIP_SLOTS && state.Load[ship][count] != 0) count++;
		return(count);
	}

	bool Has_Load(DropHouseType const & state)
	{
		return(state.Load[0][0] != 0 || state.Load[1][0] != 0);
	}

	DropManifestType Load_Manifest(short const (& load)[DROP_SHIP_SLOTS])
	{
		DropManifestType out;
		for (int slot = 0; slot < DROP_SHIP_SLOTS && load[slot] != 0; slot++) {
			TechnoTypeClass const * type = Code_Type(load[slot]);
			if (type != NULL) out.push_back(type);
		}
		return(out);
	}

	int Ships_For(HouseClass const * house, int wave)
	{
		return((wave == 1 || wave >= 4 || Bays_Of(house) >= 2) ? 2 : 1);
	}

	/*
	 * A computer never buys cargo, so while the stipend hangs on a spike its standard wave is
	 * its only way to an engineer: true while it holds no spike, has no engineer left and some
	 * spike is not held by its team.
	 */
	bool Computer_Wants_Engineer(HouseClass const * house)
	{
		if (house->IsHuman || !DropConfig.StipendNeedsSpike || Rule->Engineer == NULL) {
			return(false);
		}
		bool open = false;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (!Is_Derrick(building)) continue;
			if (building->House == house) return(false);
			if (!house->Is_Ally(building->House)) open = true;
		}
		for (int index = 0; open && index < Infantry.Count(); index++) {
			InfantryClass const * soldier = Infantry[index];
			if (soldier->House == house && soldier->Class->IsEngineer && soldier->Strength > 0) return(false);
		}
		return(open);
	}

	// Puts the type first in a manifest that lacks it, leaving units off the end until the ship holds the rest.
	void Lead_With(DropManifestType & cargo, TechnoTypeClass const * type)
	{
		if (std::find(cargo.begin(), cargo.end(), type) != cargo.end()) {
			return;
		}
		cargo.insert(cargo.begin(), type);
		int tons = 0;
		for (TechnoTypeClass const * each : cargo) {
			tons += Tons_Of(each);
		}
		while (cargo.size() > 1 && (tons > DropConfig.Capacity || (int)cargo.size() > DROP_SHIP_SLOTS)) {
			tons -= Tons_Of(cargo.back());
			cargo.pop_back();
		}
	}

	/*
	 * A bay with bought cargo sends it (ships past the wave's count keep theirs for a later
	 * wave); an empty bay sends the tier's standard manifests, paid on launch, unless the player
	 * switched that off, in which case it waits for cargo.
	 */
	DropPlanType Plan_Wave(HouseClass const * house, DropHouseType const & state)
	{
		DropPlanType plan{};
		BuildingClass const * bay = First_Bay(house);
		int const wave = state.Wave + 1;
		if (bay == NULL) {
			plan.Ships = 1;
			plan.Cargo[0] = Side_Config(house).Light;
			plan.LZ = CELL_NONE;
			for (int zone = 0; zone < DropZoneTotal; zone++) {
				if (Team_Holds(house, zone)) {
					plan.LZ = DropZoneCell[zone];
					break;
				}
			}
			plan.Possible = plan.LZ != CELL_NONE;
			return(plan);
		}

		int const tier = Tier_Of(wave) - 1;
		plan.Ships = Ships_For(house, wave);
		if (Has_Load(state)) {
			plan.Loaded = true;
			// A single ship takes whichever bay ship is loaded first.
			int const first = (plan.Ships == 1 && state.Load[0][0] == 0) ? 1 : 0;
			for (int ship = 0; ship < plan.Ships; ship++) {
				plan.From[ship] = first + ship;
				plan.Cargo[ship] = Load_Manifest(state.Load[first + ship]);
			}
		} else if (state.Auto) {
			plan.Cargo[0] = Side_Config(house).Manifest[tier][0];
			plan.Cargo[1] = Side_Config(house).Manifest[tier][1];
			if (Computer_Wants_Engineer(house)) {
				Lead_With(plan.Cargo[0], Rule->Engineer);
			}
		}
		plan.LZ = Bay_Apron(bay);
		if (state.LZ != CELL_NONE && GameModes::Drop_LZ_Is_Legal(house, state.LZ)) {
			plan.LZ = state.LZ;
			if (Zones_Held(house) < DropConfig.ForwardFreeZones && !In_Held_Zone(house, state.LZ)) {
				plan.Fee = DropConfig.ForwardFee;
			}
		}
		plan.Possible = true;
		return(plan);
	}

	/*
	 * Sends the house's next wave if it can pay for any of it. A short purse first gives up
	 * the forward landing fee (the wave goes to the bay apron), then leaves units off the end
	 * of the last ship's manifest until the rest is affordable.
	 */
	bool Dispatch_Wave(HouseClass * house, DropHouseType & state, GameModeType const & mode)
	{
		TechnoTypeClass const * ship_type = Transport_Type(house);
		if (ship_type == NULL) {
			return(false);
		}
		DropPlanType plan = Plan_Wave(house, state);
		if (!plan.Possible || state.Hold) {
			return(false);
		}

		DropManifestType cargo[2];
		int cost = 0;
		for (int ship = 0; ship < plan.Ships; ship++) {
			cargo[ship] = plan.Cargo[ship];
			if (!plan.Loaded) cost += Manifest_Cost(cargo[ship], house);
		}
		int const money = house->Available_Money();
		if (plan.Fee > 0 && cost + plan.Fee > money) {
			plan.Fee = 0;
			plan.LZ = Bay_Apron(First_Bay(house));
		}
		cost += plan.Fee;
		for (int ship = plan.Ships - 1; ship >= 0 && cost > money; ship--) {
			while (!cargo[ship].empty() && cost > money) {
				cost -= cargo[ship].back()->Cost_Of(house);
				cargo[ship].pop_back();
			}
		}
		if (cost > money || (cargo[0].empty() && cargo[1].empty())) {
			return(false);
		}

		house->Spend_Money(cost);
		state.Wave++;
		state.DueMs = ClockMs + (long long)mode.WaveSeconds * 1000LL;

		DynamicVectorClass<Cell> taken;
		for (int ship = 0; ship < plan.Ships; ship++) {
			int paid = 0;
			if (plan.Loaded) {
				int const from = plan.From[ship];
				for (int slot = 0; slot < DROP_SHIP_SLOTS; slot++) {
					paid += state.Price[from][slot];
					state.Last[from][slot] = state.Load[from][slot];
					state.Load[from][slot] = 0;
					state.Price[from][slot] = 0;
				}
			} else {
				paid = Manifest_Cost(cargo[ship], house);
			}
			if (cargo[ship].empty()) continue;
			Cell landing = Landing_Cell(plan.LZ, taken, house);
			taken.Add(landing);
			if (!Launch_Transport(house, ship_type, cargo[ship], landing)) {
				house->Refund_Money(paid);
			}
		}

		if (house == PlayerPtr) {
			char text[96];
			std::snprintf(text, sizeof(text), ship_type->RTTI == RTTI_UNITTYPE ? "Montauk wave %d inbound." : "Dropship wave %d inbound.", state.Wave);
			Announce(text);
			Speak(ship_type->RTTI == RTTI_UNITTYPE ? VOX_REINFORCEMENTS : Extended_Voice_Or(VOX_DROP_WAVE_INBOUND, VOX_REINFORCEMENTS));
		}
		return(true);
	}

	bool Has_Unit_In(HouseClass const * house, Cell const & center, int radius)
	{
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * unit = Units[index];
			if (unit->House == house && Can_Hold(unit) && Distance(unit->Center_Coord().As_Cell(), center) <= radius) return(true);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass const * soldier = Infantry[index];
			if (soldier->House == house && Can_Hold(soldier) && Distance(soldier->Center_Coord().As_Cell(), center) <= radius) return(true);
		}
		return(false);
	}

	// Holds the zones, pays their holders and speeds the holding teams' waves up.
	void Drop_Zones_AI(void)
	{
		if (ClockMs - DropZoneClock < DropConfig.ZonePayMs) {
			return;
		}
		DropZoneClock = ClockMs;

		int held[HOLD_SLOTS] = {};
		char text[128];
		for (int zone = 0; zone < DropZoneTotal; zone++) {
			Cell const center = DropZoneCell[zone];
			HouseClass * first = NULL;
			bool contested = false;
			Find_On_Hill(Units, center, DropConfig.ZoneRadius, first, contested);
			Find_On_Hill(Infantry, center, DropConfig.ZoneRadius, first, contested);
			int const holder = (first != NULL && !contested) ? (int)first->HeapID : -1;
			if (holder != DropZoneHolderId[zone] || contested != DropZoneContest[zone]) {
				if (holder >= 0) {
					std::snprintf(text, sizeof(text), "%s holds drop zone %c.", (char const *)first->IniName, 'A' + zone);
					Announce(text);
					if (PlayerPtr != NULL && !PlayerPtr->IsObserver) {
						Speak(Same_Team(first, PlayerPtr) ? VOX_DROP_ZONE_CAPTURED : VOX_DROP_ZONE_ENEMY);
					}
				} else if (contested && !DropZoneContest[zone]) {
					std::snprintf(text, sizeof(text), "Drop zone %c is contested.", 'A' + zone);
					Announce(text);
					Speak(VOX_DROP_ZONE_CONTESTED);
				}
			}
			DropZoneHolderId[zone] = holder;
			DropZoneContest[zone] = contested;
			if (holder < 0) {
				continue;
			}

			DynamicVectorClass<HouseClass *> payees;
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass * house = Houses[index];
				if (!Takes_Part(house) || !Same_Team(first, house) || house->HeapID < 0 || house->HeapID >= HOLD_SLOTS) continue;
				held[house->HeapID]++;
				if (Has_Unit_In(house, center, DropConfig.ZoneRadius)) payees.Add(house);
			}
			for (int index = 0; index < payees.Count(); index++) {
				int share = DropConfig.ZonePay / payees.Count();
				if (index == 0) share += DropConfig.ZonePay % payees.Count();
				payees[index]->Refund_Money(share);
			}
		}

		for (int slot = 0; slot < HOLD_SLOTS; slot++) {
			if (held[slot] > 0) {
				DropHouse[slot].DueMs -= std::min(held[slot] * DropConfig.ZoneBoostMs, DropConfig.ZoneBoostCapMs);
			}
		}
	}

	bool Holds_Spike(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			if (Buildings[index]->House == house && Is_Derrick(Buildings[index])) return(true);
		}
		return(false);
	}

	void Drop_Stipend_AI(void)
	{
		if (ClockMs - DropStipendClock < DropConfig.StipendMs) {
			return;
		}
		DropStipendClock = ClockMs;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Takes_Part(house)) continue;
			int const bays = Bays_Of(house);
			if (bays > 0 && (!DropConfig.StipendNeedsSpike || Holds_Spike(house))) house->Refund_Money(bays * DropConfig.Stipend);
		}
	}

	void Drop_Waves_AI(GameModeType const & mode)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			DropHouseType * state = Drop_State(house);
			if (!Takes_Part(house) || state == NULL) continue;
			if (ClockMs < state->DueMs) {
				state->Waiting = false;
				continue;
			}
			state->Waiting = !Dispatch_Wave(house, *state, mode);
		}
	}

	/*
	 * A wave's dropship lands, unloads and leaves the map. The ship's own missions do the
	 * flying and the unloading; this makes sure a landed ship with cargo unloads where it is,
	 * and sends an empty one off the map (it is deleted as it crosses the edge).
	 */
	void Drop_Ships_AI(AircraftTypeClass const * type)
	{
		for (int index = 0; index < Aircraft.Count(); index++) {
			AircraftClass * ship = Aircraft[index];
			if (ship == NULL || ship->Class != type || !ship->IsALoaner || ship->Team != NULL || ship->IsInLimbo || ship->Strength <= 0) {
				continue;
			}
			bool const landed = ship->HeightAGL == 0 && !ship->Locomotion->Is_Moving();
			if (ship->Cargo.Is_Something_Attached()) {
				if (landed && (ship->Get_Mission() != MISSION_UNLOAD || ship->NavCom != NULL)) {
					ship->Assign_Destination(NULL);
					if (ship->Get_Mission() != MISSION_UNLOAD) {
						ship->Assign_Mission(MISSION_UNLOAD);
						if (ship->Ready_To_Commence()) ship->Commence();
					}
				} else if (!landed && !ship->Locomotion->Is_Moving() && ship->Get_Mission() != MISSION_MOVE) {
					// Hovering with cargo after a failed landing: steer back toward the intended drop zone
					// while respecting sibling dropships' active landing cells.
					Cell const anchor = (ship->ArchiveTarget != NULL)
						? ship->ArchiveTarget->Center_Coord().As_Cell()
						: ship->PositionCoord.As_Cell();
					DynamicVectorClass<Cell> none;
					Cell const landing = Landing_Cell(anchor, none, ship->House, ship);
					ship->Assign_Mission(MISSION_MOVE);
					ship->Assign_Destination(&Map[landing]);
					if (ship->Ready_To_Commence()) ship->Commence();
				}
				continue;
			}
			if (ship->Get_Mission() != MISSION_RETREAT) {
				if (!landed) continue;
				ship->ArchiveTarget = NULL;
				ship->Assign_Destination(NULL);
				ship->Assign_Mission(MISSION_RETREAT);
				if (ship->Ready_To_Commence()) ship->Commence();
			}
			if (!ship->Locomotion->Is_Moving()) {
				Cell const out = Off_Map_Cell(ship->PositionCoord.As_Cell());
				// The edge-of-world check only removes a ship outside the playable area; a map
				// with no margin on that side has no such cell, and the ship would stay for good.
				if (Viewdiag_Air_Trace()) DebugString("[AIRTRACE] f=%d id=%d drop-ai exit out=%d,%d out_lr=%d\n", (int)Frame, (int)ship->Fetch_ID(), (int)out.X, (int)out.Y, Map.In_Local_Radar(out) ? 1 : 0);
				if (Map.In_Local_Radar(out)) {
					ship->Stun();
					ship->Delete_Me();
					continue;
				}
				Coord exit(out);
				exit.Z = Map.Get_Height_GL(exit) + ship->Class->Flight_Level();
				ship->Locomotion->Move_To(exit);
			}
		}
	}

	// Brings the tunnelling transports up when they are due. Once up, a loaner with cargo unloads and an empty one
	// digs itself in and leaves, by the same idle handling as a support power's (UnitClass::Enter_Idle_Mode).
	void Drop_Diggers_AI(void)
	{
		for (size_t index = 0; index < DropDiggers.size(); ) {
			if ((int)Frame < DropDiggers[index].SurfaceAt) {
				index++;
				continue;
			}
			DropDiggerType const due = DropDiggers[index];
			DropDiggers.erase(DropDiggers.begin() + index);
			UnitClass * digger = NULL;
			for (int at = 0; at < Units.Count() && digger == NULL; at++) {
				if (Units[at] != NULL && Units[at]->Fetch_ID() == due.Id) digger = Units[at];
			}
			if (digger == NULL || !digger->IsInLimbo) {
				continue;		// Its house was defeated meanwhile.
			}
			// Whatever moved onto the cell since the launch, it comes up beside it.
			DynamicVectorClass<Cell> none;
			Cell const landing = Landing_Cell(due.Landing, none, digger->House, digger);
			bool placed = false;
			if (Map[landing].Can_Burrow_Here()) {
				Coord const ground = Map[landing].Cell_Coord();
				ScenarioInit++;
				placed = digger->Unlimbo(ground - Coord(0, 0, 400), DIR_S);
				ScenarioInit--;
				if (placed) {
					digger->PositionCoord += Coord(0, 0, -CELL_LEPTON - digger->Height);
					digger->Assign_Destination(&Map[landing]);
					digger->Set_Speed(1);
					digger->Locomotion->Move_To(landing.As_Coord());
					digger->Assign_Mission(MISSION_MOVE);
					digger->Commence();
					new AnimClass(Rule->Dig, ground);
				}
			}
			if (!placed) {
				// No ground here it can break through: the units come out of the tunnel without it.
				DebugString("Orbital Drop: no ground for %s's transport at %d,%d, its cargo comes out on foot\n", (char const *)digger->House->IniName, (int)landing.X, (int)landing.Y);
				while (digger->Cargo.Is_Something_Attached()) {
					FootClass * passenger = digger->Cargo.Detach_Object();
					if (passenger == NULL) break;
					passenger->IsInTransport = false;
					if (!Scan_Place_Object(passenger, landing)) {
						digger->House->Refund_Money(passenger->TClass->Cost_Of(digger->House));
						delete passenger;
					}
				}
				delete digger;
			}
		}
	}

	/*
	 * A computer garrisons each zone its team does not hold yet with a few units that have
	 * nothing else to do, sends the rest hunting, and keeps engineers on the spikes. Zones are
	 * public map features, like the hill.
	 */
	void Drop_House_AI(HouseClass * house)
	{
		Derrick_AI(house);

		int constexpr GARRISON = 4;
		int committed[DROP_ZONE_MAX] = {};
		DynamicVectorClass<FootClass *> idle;
		auto look_at = [&](FootClass * foot) {
			if (foot->House != house || !Can_Hold(foot) || foot->Team != NULL) return;
			if (foot->RTTI == RTTI_INFANTRY && ((InfantryClass *)foot)->Class->IsEngineer) return;
			Cell const at = foot->Center_Coord().As_Cell();
			for (int zone = 0; zone < DropZoneTotal; zone++) {
				bool inside = Distance(at, DropZoneCell[zone]) <= DropConfig.ZoneRadius;
				bool bound = foot->NavCom != NULL && Distance(foot->NavCom->Center_Coord().As_Cell(), DropZoneCell[zone]) <= DropConfig.ZoneRadius;
				if (inside || bound) {
					committed[zone]++;
					return;
				}
			}
			MissionType const mission = foot->Get_Mission();
			bool const standing = mission == MISSION_MOVE && foot->NavCom == NULL && !foot->Locomotion->Is_Moving();
			if (mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || standing) {
				idle.Add(foot);
			}
		};
		for (int index = 0; index < Units.Count(); index++) look_at(Units[index]);
		for (int index = 0; index < Infantry.Count(); index++) look_at(Infantry[index]);

		int const spots[][2] = {{0, 0}, {2, 0}, {-2, 0}, {0, 2}, {0, -2}, {2, 2}, {-2, -2}, {2, -2}, {-2, 2}};
		for (int index = 0; index < idle.Count(); index++) {
			FootClass * foot = idle[index];
			Cell const at = foot->Center_Coord().As_Cell();
			int best = -1;
			int bestdist = 0;
			for (int zone = 0; zone < DropZoneTotal; zone++) {
				int const wanted = Team_Holds(house, zone) ? GARRISON / 2 : GARRISON;
				if (committed[zone] >= wanted) continue;
				int const dist = Distance(at, DropZoneCell[zone]);
				if (best < 0 || dist < bestdist) {
					best = zone;
					bestdist = dist;
				}
			}
			if (best < 0) {
				foot->Assign_Mission(MISSION_HUNT);
				continue;
			}
			int const * spot = spots[committed[best] % ARRAY_SIZE(spots)];
			committed[best]++;
			foot->IsTeamRecruitable = false;
			foot->IsAutocreateRecruitable = false;
			foot->Assign_Target(NULL);
			foot->Assign_Destination(&Map[Cell(DropZoneCell[best].X + spot[0], DropZoneCell[best].Y + spot[1])]);
			foot->Assign_Mission(MISSION_MOVE);
		}
	}

	// Points the local player at their bay as the match opens. Display only.
	void Announce_Bay(void)
	{
		if (PlayerPtr == NULL || PlayerPtr->IsObserver) {
			return;
		}
		BuildingClass const * bay = First_Bay(PlayerPtr);
		if (bay == NULL) {
			return;
		}
		char text[192];
		std::snprintf(text, sizeof(text), "%s: defend your %s. Your waves land at it and it pays %d credits every %d seconds%s.",
			GameModes::Active().Name, bay->Class->Full_Name(), DropConfig.Stipend, DropConfig.StipendMs / 1000,
			DropConfig.StipendNeedsSpike ? " while you hold a Tiberium Spike" : "");
		Announce(text);
		Submit_Radar_Event(RADAREVENT_DROPZONE, bay->Center_Coord().As_Cell());
	}

	/*
	 * Before the first wave every player buys it at the bay. The match waits until every
	 * player still in it has launched (DROP_OP_READY) or, in a network game, the countdown
	 * runs out; computers never hold it up. Nothing is paid and no clock runs meanwhile.
	 */
	bool Prematch_AI(void)
	{
		if (!DropPrematch) {
			return(false);
		}
		bool waiting = DropPrematchEndMs < 0 || ClockMs < DropPrematchEndMs;
		if (waiting) {
			bool all_ready = true;
			for (int index = 0; index < Houses.Count() && all_ready; index++) {
				HouseClass const * house = Houses[index];
				DropHouseType const * state = Drop_State(house);
				if (Takes_Part(house) && house->IsHuman && state != NULL && !state->Ready) {
					all_ready = false;
				}
			}
			waiting = !all_ready;
		}
		if (waiting) {
			DropZoneClock = ClockMs;
			DropStipendClock = ClockMs;
			for (DropHouseType & state : DropHouse) {
				state.DueMs = ClockMs + DropConfig.FirstWaveMs;
			}
			return(true);
		}
		DropPrematch = false;
		DropPrematchEndMs = -1;
		return(false);
	}

	void Drop_AI(GameModeType const & mode)
	{
		Load_Drop_Config();
		if (Frame == 2) {
			Announce_Bay();
		}
		Drop_Diggers_AI();
		if (Prematch_AI()) {
			if (Frame % 5 == 0) {
				Drop_Ships_AI(Ship_Type());
			}
			return;
		}
		Drop_Zones_AI();
		Drop_Stipend_AI();
		if (Frame % 15 == 0) {
			Drop_Waves_AI(mode);
		}
		if (Frame % 5 == 0) {
			Drop_Ships_AI(Ship_Type());
		}
	}

	void Reset_Drop(void)
	{
		for (DropHouseType & state : DropHouse) {
			state = DropHouseType{};
			state.LZ = CELL_NONE;
			state.Auto = true;
		}
		DropPrematch = false;
		DropPrematchEndMs = -1;
		for (int zone = 0; zone < DROP_ZONE_MAX; zone++) {
			DropZoneCell[zone] = Cell(0, 0);
			DropZoneHolderId[zone] = -1;
			DropZoneContest[zone] = false;
		}
		DropDiggers.clear();
		DropZoneTotal = 0;
		DropZoneClock = 0;
		DropStipendClock = 0;
		DropConfig.Loaded = false;
	}
}


namespace
{
	/*
	 * Disc Arena. Every house is GDI with no base; its only units are disc throwers, brought by
	 * dropship to its start position at fixed times, topped up to a cap. A kill of another team's
	 * disc thrower scores for the killer's house; when time is up the highest team score wins,
	 * and a shared top score goes to sudden death. Times count game frames (15 to a game second),
	 * so the match depends only on synchronised state. Everything below ArenaConfig is match
	 * state: saved (GameModes::Serialize) and in the sync check (Arena_CRC). ArenaConfig is read
	 * from [DiscArena] in the mode's rule overlay (DISCARENA.INI); the code defaults are the same.
	 */
	char const * const ARENA_SECTION = "DiscArena";
	constexpr int ARENA_SHIP_SEATS = 8;

	struct ArenaConfigType
	{
		bool Loaded;
		int Mode;
		char Unit[32];
		long long MatchMs;
		long long WaveMs;
		int FirstDrop;
		int WaveDrop;
		int Cap;
		int Points;
		char Title[32];		// The match's name in announcements and the tracker; a mode built on the arena names itself.
	};
	ArenaConfigType ArenaConfig{};

	int ArenaScore[HOLD_SLOTS] = {};
	int ArenaWave[HOLD_SLOTS] = {};		// Drops sent so far.
	long long ArenaDue[HOLD_SLOTS] = {};	// Time on the modes' clock of the next drop.
	bool ArenaOut[HOLD_SLOTS] = {};		// Flagged to die: left, surrendered or lost.
	long long ArenaEnd = 0;				// Time on the modes' clock the match is up.
	bool ArenaStarted = false;
	bool ArenaSudden = false;
	bool ArenaDecided = false;
	int ArenaWinner = -1;				// HeapID of the first house of the winning team.
	int ArenaCredit = -1;				// House a detonating projectile's kills score for; set only for the length of that call.

	void Load_Arena_Config(void)
	{
		int const mode = Session.Options.GameMode;
		if (ArenaConfig.Loaded && ArenaConfig.Mode == mode) {
			return;
		}
		ArenaConfig.Loaded = true;
		ArenaConfig.Mode = mode;

		CCINIClass ini;
		GameModes::Rules_Overlay(ini);
		ini.Get_String(ARENA_SECTION, "Unit", "E2", ArenaConfig.Unit, sizeof(ArenaConfig.Unit));
		ArenaConfig.MatchMs = std::clamp(ini.Get_Int(ARENA_SECTION, "MatchMinutes", 10), 1, 120) * 60000LL;
		ArenaConfig.WaveMs = std::clamp(ini.Get_Int(ARENA_SECTION, "WaveSeconds", 45), 5, 600) * 1000LL;
		ArenaConfig.Cap = std::clamp(ini.Get_Int(ARENA_SECTION, "Cap", 12), 1, 64);
		ArenaConfig.FirstDrop = std::clamp(ini.Get_Int(ARENA_SECTION, "FirstDrop", 8), 1, ArenaConfig.Cap);
		ArenaConfig.WaveDrop = std::clamp(ini.Get_Int(ARENA_SECTION, "WaveDrop", 4), 1, ArenaConfig.Cap);
		ArenaConfig.Points = std::clamp(ini.Get_Int(ARENA_SECTION, "Points", 1), 1, 100);
		ini.Get_String(ARENA_SECTION, "Title", "Disc Arena", ArenaConfig.Title, sizeof(ArenaConfig.Title));
	}

	InfantryTypeClass const * Arena_Unit(void)
	{
		Load_Arena_Config();
		InfantryType id = InfantryTypeClass::From_Name(ArenaConfig.Unit);
		return(id == INFANTRY_NONE ? NULL : InfantryTypes[id]);
	}

	bool Arena_Slot(HouseClass const * house)
	{
		return(house != NULL && house->HeapID >= 0 && house->HeapID < HOLD_SLOTS);
	}

	bool Arena_Plays(HouseClass const * house)
	{
		return(Takes_Part(house) && Arena_Slot(house) && !ArenaOut[house->HeapID]);
	}

	// Living disc throwers of the house, those aboard a dropship included.
	int Arena_Alive(HouseClass const * house, InfantryTypeClass const * type)
	{
		int count = 0;
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass const * soldier = Infantry[index];
			if (soldier != NULL && soldier->House == house && soldier->Class == type && soldier->Strength > 0) count++;
		}
		return(count);
	}

	// A house with a row in the score table, in the match or out of it.
	bool Arena_Counted(HouseClass const * house)
	{
		return(house != NULL && !house->IsObserver && !house->Class->IsMultiplayPassive && house->Class->IsMultiplay && Arena_Slot(house));
	}

	// The team key of a house: the first house in house order it shares a team with, out or not.
	int Arena_Team_Of(HouseClass const * house)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * other = Houses[index];
			if (Arena_Counted(other) && Same_Team(house, other)) return(other->HeapID);
		}
		return(house->HeapID);
	}

	// The team's first house still in the match, or NULL when every house of it is out.
	HouseClass * Arena_Team_Player(int team)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (Arena_Plays(house) && Arena_Team_Of(house) == team) return(house);
		}
		return(NULL);
	}

	// Team scores, leader first. A house that is out keeps its points for its team; with
	// playing_only a team with no house left in the match is dropped.
	std::vector<DiscArena::TeamScoreType> Arena_Teams(bool playing_only)
	{
		std::vector<int> team_of;
		std::vector<int> score;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			bool const counted = Arena_Counted(house);
			team_of.push_back(counted ? Arena_Team_Of(house) : -1);
			score.push_back(counted ? ArenaScore[house->HeapID] : 0);
		}
		std::vector<DiscArena::TeamScoreType> table = DiscArena::Team_Table(team_of, score);
		if (playing_only) {
			std::erase_if(table, [](DiscArena::TeamScoreType const & row) { return(Arena_Team_Player(row.Team) == NULL); });
		}
		return(table);
	}

	// Sends the house's next squad: one dropship per eight soldiers onto its start position, or,
	// with no dropship type in the rules, the soldiers placed there directly.
	void Arena_Drop(HouseClass * house, int count, InfantryTypeClass const * type)
	{
		if (house->SpawnWaypoint < 0) {
			return;
		}
		Cell const start = Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint);
		AircraftTypeClass const * ship = Ship_Type();
		DynamicVectorClass<Cell> taken;
		while (count > 0) {
			int const seats = std::min(count, ARENA_SHIP_SEATS);
			count -= seats;
			if (ship != NULL) {
				DropManifestType cargo(seats, type);
				Cell const landing = Landing_Cell(start, taken, house);
				if (Launch_Dropship(house, ship, cargo, landing)) {
					taken.Add(landing);
					continue;
				}
			}
			for (int index = 0; index < seats; index++) {
				ObjectClass * soldier = type->Create_One_Of(house);
				if (soldier == NULL) break;
				if (!Scan_Place_Object(soldier, start, 1, 16)) {
					delete soldier;
					break;
				}
				((TechnoClass *)soldier)->Set_Mission(house->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT);
			}
		}
	}

	void Arena_Waves_AI(InfantryTypeClass const * type)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Arena_Plays(house) || ClockMs < ArenaDue[house->HeapID]) continue;
			int & wave = ArenaWave[house->HeapID];
			int const count = DiscArena::Topup(Arena_Alive(house, type), ArenaConfig.Cap, wave == 0 ? ArenaConfig.FirstDrop : ArenaConfig.WaveDrop);
			Arena_Drop(house, count, type);
			wave++;
			ArenaDue[house->HeapID] = ClockMs + ArenaConfig.WaveMs;
		}
	}

	void Arena_Decide(DiscArena::VerdictType verdict, int winner, int score)
	{
		char text[128];
		if (verdict == DiscArena::VERDICT_SUDDEN_DEATH) {
			if (!ArenaSudden) {
				ArenaSudden = true;
				std::snprintf(text, sizeof(text), "%s: time is up with the top score shared. Sudden death: the next point wins.", ArenaConfig.Title);
				Announce(text);
				Speak(VOX_SUDDEN_DEATH);
			}
			return;
		}
		HouseClass const * champion = verdict == DiscArena::VERDICT_WIN ? Arena_Team_Player(winner) : NULL;
		if (champion == NULL) {
			return;
		}
		ArenaDecided = true;
		ArenaWinner = winner;
		std::snprintf(text, sizeof(text), "%s: %s wins with %d points.", ArenaConfig.Title, (char const *)champion->IniName, score);
		Announce(text);
		if (!ArenaSudden) {
			Speak(VOX_TIME_EXPIRED);
		}
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * loser = Houses[index];
			if (Takes_Part(loser) && !Same_Team(champion, loser)) {
				loser->Flag_To_Die();
			}
		}
	}

	// A computer's soldiers that stand idle hunt the nearest enemy.
	void Arena_House_AI(HouseClass * house)
	{
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * soldier = Infantry[index];
			if (soldier == NULL || soldier->House != house || soldier->IsInLimbo || soldier->Strength <= 0 || soldier->Team != NULL) continue;
			soldier->IsTeamRecruitable = false;
			soldier->IsAutocreateRecruitable = false;
			MissionType const mission = soldier->Get_Mission();
			bool const standing = mission == MISSION_MOVE && soldier->NavCom == NULL && !soldier->Locomotion->Is_Moving();
			if (standing || (mission != MISSION_HUNT && mission != MISSION_ATTACK && mission != MISSION_MOVE)) {
				soldier->Assign_Mission(MISSION_HUNT);
			}
		}
	}

	void Arena_AI(void)
	{
		Load_Arena_Config();
		InfantryTypeClass const * type = Arena_Unit();
		if (!ArenaStarted || type == NULL) {
			return;
		}
		if (Frame == 2 && PlayerPtr != NULL && !PlayerPtr->IsObserver) {
			char text[160];
			std::snprintf(text, sizeof(text), "%s: %d point for each enemy %s killed. Most points after %d minutes wins.",
				ArenaConfig.Title, ArenaConfig.Points, type->Full_Name(), (int)(ArenaConfig.MatchMs / 60000LL));
			Announce(text);
		}
		if (ArenaDecided) {
			if (Frame % 5 == 0) {
				Drop_Ships_AI(Ship_Type());
			}
			return;
		}
		if (Frame % 15 == 0) {
			Arena_Waves_AI(type);
		}
		if (Frame % 5 == 0) {
			Drop_Ships_AI(Ship_Type());
		}
		if (ClockMs >= ArenaEnd) {
			int winner = -1;
			std::vector<DiscArena::TeamScoreType> const table = Arena_Teams(true);
			DiscArena::VerdictType const verdict = DiscArena::Decide(true, table, winner);
			Arena_Decide(verdict, winner, table.empty() ? 0 : table[0].Score);
		}
	}

	void Reset_Arena(void)
	{
		std::fill(std::begin(ArenaScore), std::end(ArenaScore), 0);
		std::fill(std::begin(ArenaWave), std::end(ArenaWave), 0);
		std::fill(std::begin(ArenaDue), std::end(ArenaDue), 0LL);
		std::fill(std::begin(ArenaOut), std::end(ArenaOut), false);
		ArenaEnd = 0;
		ArenaStarted = false;
		ArenaSudden = false;
		ArenaDecided = false;
		ArenaWinner = -1;
		ArenaCredit = -1;
		ArenaConfig.Loaded = false;
	}
}


namespace
{
	/*
	 * Match time limit. When the lobby sets one, the match ends once the modes' clock reaches
	 * TimedEnd: the team with the highest score wins and every other house loses; a shared top
	 * score goes to sudden death, won by the first team strictly ahead. Until then the mode's own
	 * rules decide as always. A house scores its PointTotal (the score the end-of-match screen
	 * tallies: the cost of enemy units and structures it destroyed or captured, and Tiberium
	 * harvested), or its kills in Sole Survivor. Everything here is match state: saved
	 * (GameModes::Serialize) and in the sync check (Timed_CRC) while a limit is set.
	 */
	long long TimedLimitMs = 0;		// 0 for no limit.
	long long TimedEnd = 0;			// Time on the modes' clock the match is up.
	bool TimedSudden = false;
	bool TimedDecided = false;
	int TimedWinner = -1;			// HeapID of the first house of the winning team.

	int Timed_Score_Of(HouseClass const * house)
	{
		if (GameModes::Active().SoleSurvivor) {
			// The kill counts are kept by victim house; kills of the house's own team earn nothing.
			int kills = 0;
			for (int index = 0; index < ARRAY_SIZE(house->UnitsKilled); index++) {
				if (index < Houses.Count() && Houses[index] != NULL && Same_Team(house, Houses[index])) continue;
				kills += house->UnitsKilled[index] + house->BuildingsKilled[index];
			}
			return(std::max(kills, 0));
		}
		return(std::max(house->PointTotal, 0));
	}

	// The team's first house still in the match, or NULL when every house of it is out.
	HouseClass * Timed_Team_Player(int team)
	{
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (Takes_Part(house) && Arena_Counted(house) && Arena_Team_Of(house) == team) return(house);
		}
		return(NULL);
	}

	// Team scores, leader first. With playing_only a team with no house left in the match is dropped.
	std::vector<DiscArena::TeamScoreType> Timed_Teams(bool playing_only)
	{
		std::vector<int> team_of;
		std::vector<int> score;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			bool const counted = Arena_Counted(house);
			team_of.push_back(counted ? Arena_Team_Of(house) : -1);
			score.push_back(counted ? Timed_Score_Of(house) : 0);
		}
		std::vector<DiscArena::TeamScoreType> table = DiscArena::Team_Table(team_of, score);
		if (playing_only) {
			std::erase_if(table, [](DiscArena::TeamScoreType const & row) { return(Timed_Team_Player(row.Team) == NULL); });
		}
		return(table);
	}

	void Timed_AI(long long before)
	{
		char text[128];
		if (Frame == 2) {
			std::snprintf(text, sizeof(text), "Time limit: %d minutes. The highest score when time runs out wins.", (int)(TimedLimitMs / 60000LL));
			Announce(text);
		}
		// Another rule of the mode has already ended the match.
		if (TimedDecided || HillDecided || ArenaDecided) {
			return;
		}
		if (TimeLimit::Crossed(before, ClockMs, TimedEnd, TimedLimitMs, 60000LL)) {
			Announce("One minute left.");
		}
		if (TimeLimit::Crossed(before, ClockMs, TimedEnd, TimedLimitMs, 10000LL)) {
			Announce("Ten seconds left.");
		}
		if (ClockMs < TimedEnd) {
			return;
		}

		std::vector<DiscArena::TeamScoreType> const table = Timed_Teams(true);
		if (table.empty()) {
			return;
		}
		int winner = -1;
		if (DiscArena::Decide(true, table, winner) == DiscArena::VERDICT_SUDDEN_DEATH) {
			if (!TimedSudden) {
				TimedSudden = true;
				Announce("Time is up with the top score shared. Sudden death: the first team ahead wins.");
				Speak(VOX_SUDDEN_DEATH);
			}
			return;
		}
		HouseClass const * champion = Timed_Team_Player(winner);
		if (champion == NULL) {
			return;
		}
		TimedDecided = true;
		TimedWinner = winner;
		std::snprintf(text, sizeof(text), "Time is up: %s wins with %d points.", (char const *)champion->IniName, table[0].Score);
		Announce(text);
		if (!TimedSudden) {
			Speak(VOX_TIME_EXPIRED);
		}
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * loser = Houses[index];
			if (Takes_Part(loser) && !Same_Team(champion, loser)) {
				loser->Flag_To_Die();
			}
		}
	}

	void Reset_Timed(void)
	{
		TimedLimitMs = 0;
		TimedEnd = 0;
		TimedSudden = false;
		TimedDecided = false;
		TimedWinner = -1;
	}
}


// Makes a house's survivor, not yet on the map.
static TechnoClass * Make_Survivor(HouseClass * house)
{
	// The house's own side first (Ghost Stalker for GDI, Cyborg Commando for Nod); the other list
	// only if the ruleset has nothing for its own.
	int const own = (house->ActLike == HOUSE_BAD) ? SURVIVOR_NOD : SURVIVOR_GDI;
	for (int tries = 0; tries < SURVIVOR_SIDES; tries++) {
		int side = (own + tries) % SURVIVOR_SIDES;

		DynamicVectorClass<TechnoTypeClass const *> choices;
		for (std::string const & name : SurvivorRoster[side]) {
			InfantryType infantry = InfantryTypeClass::From_Name(name.c_str());
			if (infantry != INFANTRY_NONE) {
				choices.Add(InfantryTypes[infantry]);
				continue;
			}
			UnitType unit = UnitTypeClass::From_Name(name.c_str());
			if (unit != UNIT_NONE) {
				choices.Add(UnitTypes[unit]);
			}
		}
		if (choices.Count() == 0) {
			continue;
		}

		TechnoTypeClass const * type = choices.Count() == 1 ? choices[0] : choices[Random_Pick(0, choices.Count() - 1)];
		return((TechnoClass *)type->Create_One_Of(house));
	}
	DebugString("Sole Survivor: no roster type could be placed for %s\n", (char const *)house->IniName);
	return(NULL);
}


TechnoClass * GameModes::Spawn_Survivor(HouseClass * house, Cell const & where)
{
	TechnoClass * techno = Make_Survivor(house);
	if (techno == NULL) {
		return(NULL);
	}
	if (!Scan_Place_Object(techno, where, 1, 32)) {
		delete techno;
		return(NULL);
	}
	techno->Set_Mission(house->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT);
	return(techno);
}


TechnoClass * GameModes::Land_Survivor(HouseClass * house)
{
	TechnoClass * techno = Make_Survivor(house);
	if (techno == NULL) {
		return(NULL);
	}
	if (!StartDelivery::Let_Out_Carried((FootClass *)techno)) {
		delete techno;
		return(NULL);
	}
	techno->Set_Mission(house->Is_Human_Player() ? MISSION_GUARD : MISSION_HUNT);
	return(techno);
}


bool GameModes::Keeps_Alive(void)
{
	GameModeType const & mode = Active();
	return(Session.Type != GAME_NORMAL && mode.SoleSurvivor && mode.RespawnSeconds > 0 && !HillDecided);
}


bool GameModes::Keeps_Alive(HouseClass const * house)
{
	if (Horde::Keeps_Alive(house)) {
		return(true);
	}
	GameModeType const & mode = Active();
	if (Session.Type != GAME_NORMAL && mode.SoleSurvivor && mode.RespawnSeconds > 0) {
		if (HillDecided) {
			return(HillHolder >= 0 && HillHolder < Houses.Count() && Houses[HillHolder] != NULL && Same_Team(house, Houses[HillHolder]));
		}
		// After a win on time nobody respawns, so only the winning team waits on with nothing left.
		return(!TimedDecided || (TimedWinner >= 0 && TimedWinner < Houses.Count() && Houses[TimedWinner] != NULL && Same_Team(house, Houses[TimedWinner])));
	}
	if (!Is_Arena_Active() || !ArenaStarted || !Arena_Slot(house) || ArenaOut[house->HeapID]) {
		return(false);
	}
	// After the decision only the winning team waits on with nothing left.
	if (ArenaDecided) {
		return(ArenaWinner >= 0 && ArenaWinner < Houses.Count() && Houses[ArenaWinner] != NULL && Same_Team(house, Houses[ArenaWinner]));
	}
	return(true);
}


bool GameModes::Is_Arena_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && Active().DiscArena);
}


void GameModes::Start_Arena_Match(void)
{
	Reset_Arena();
	if (!Is_Arena_Active()) {
		return;
	}
	Load_Arena_Config();
	if (Arena_Unit() == NULL) {
		DebugString("Disc Arena: the rules have no %s; the mode does nothing\n", ArenaConfig.Unit);
		return;
	}
	ArenaStarted = true;
	ArenaEnd = ClockMs + ArenaConfig.MatchMs;
	for (long long & due : ArenaDue) {
		due = ClockMs;
	}
	DebugString("Disc Arena: %d minutes, a drop every %d s (first %d, then %d, cap %d)\n", (int)(ArenaConfig.MatchMs / 60000LL),
		(int)(ArenaConfig.WaveMs / 1000LL), ArenaConfig.FirstDrop, ArenaConfig.WaveDrop, ArenaConfig.Cap);
}


void GameModes::Arena_Note_Kill(TechnoClass const * victim, TechnoClass const * source)
{
	if (victim == NULL || !Is_Arena_Active() || !ArenaStarted || ArenaDecided) {
		return;
	}
	if (victim->RTTI != RTTI_INFANTRY || ((InfantryClass const *)victim)->Class != Arena_Unit() || victim->IsInTransport) {
		return;
	}
	// A disc that lands after its thrower died has no source; it scores for the thrower's house.
	HouseClass const * killer = source != NULL ? source->House : ((ArenaCredit >= 0 && ArenaCredit < Houses.Count()) ? Houses[ArenaCredit] : NULL);
	if (!Arena_Plays(killer) || victim->House == NULL || Same_Team(killer, victim->House)) {
		return;
	}
	ArenaScore[killer->HeapID] += ArenaConfig.Points;
}


int GameModes::Arena_Credit(int house)
{
	int const before = ArenaCredit;
	ArenaCredit = house;
	return(before);
}


int GameModes::Kill_Credit(void)
{
	return((ArenaCredit >= 0 && ArenaCredit < Houses.Count()) ? ArenaCredit : -1);
}


HouseClass * GameModes::Kill_Credit_House(void)
{
	int const house = Kill_Credit();
	return(house >= 0 ? Houses[house] : NULL);
}


bool GameModes::Scores_Kills(void)
{
	return(Is_Timed_Active() || (Session.Type != GAME_NORMAL && Active().SoleSurvivor));
}


void GameModes::Arena_Note_Out(HouseClass const * house)
{
	if (Is_Arena_Active() && Arena_Slot(house)) {
		ArenaOut[house->HeapID] = true;
	}
}


unsigned GameModes::Core_CRC(void)
{
	unsigned crc = 0x4D4F4445u;
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	mix(ClockMs);
	mix(ClockRemainder);
	for (int slot = 0; slot < HOLD_SLOTS; slot++) {
		mix(HoldMs[slot]);
		mix(RespawnAt[slot]);
	}
	mix(HillHolder);
	mix(HillDecided ? 1 : 0);
	mix(HillClock);
	if (DropConfig.Loaded) {
		mix(DropConfig.Mode);
		mix(DropConfig.Capacity);
		mix(DropConfig.Stipend);
		mix(DropConfig.StipendMs);
		mix(DropConfig.ZonePay);
		mix(DropConfig.ZonePayMs);
		mix(DropConfig.ZoneRadius);
		mix(DropConfig.ZoneBoostMs);
		mix(DropConfig.ZoneBoostCapMs);
		mix(DropConfig.ForwardFee);
		mix(DropConfig.ForwardFreeZones);
		mix(DropConfig.ForwardBayDistance);
		mix(DropConfig.FirstWaveMs);
		mix(DropConfig.LockMs);
		mix(DropConfig.PrematchMs);
		mix(DropConfig.CreditsCap);
		mix(DropConfig.StipendNeedsSpike ? 1 : 0);
		mix(DropConfig.SpikeMinPath);
		mix(DropConfig.SpikeMaxPath);
		mix(DropConfig.SpikeSpacing);
		mix(DropConfig.ContestedSpacing);
		mix(DropConfig.FlightBase);
		mix(DropConfig.FlightPerTen);
		mix(DropConfig.UnloadFrames);
		mix(DropConfig.SurfaceFrames);
		mix((long long)DropConfig.Cargo.size());
	}
	if (ArenaConfig.Loaded) {
		mix(ArenaConfig.Mode);
		mix(ArenaConfig.MatchMs);
		mix(ArenaConfig.WaveMs);
		mix(ArenaConfig.FirstDrop);
		mix(ArenaConfig.WaveDrop);
		mix(ArenaConfig.Cap);
		mix(ArenaConfig.Points);
	}
	return(crc);
}


unsigned GameModes::Arena_CRC(void)
{
	unsigned crc = (unsigned)ArenaEnd ^ (unsigned)(ArenaEnd >> 32);
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	for (int slot = 0; slot < HOLD_SLOTS; slot++) {
		mix(ArenaScore[slot]);
		mix(ArenaWave[slot]);
		mix(ArenaDue[slot]);
		mix(ArenaOut[slot] ? 1 : 0);
	}
	mix((ArenaStarted ? 1 : 0) | (ArenaSudden ? 2 : 0) | (ArenaDecided ? 4 : 0));
	mix(ArenaWinner);
	return(crc);
}


bool GameModes::Arena_Status(HouseClass const * house, ArenaStatusType & status)
{
	status = ArenaStatusType{};
	status.Winner = -1;
	status.NextDropSeconds = -1;
	if (!Is_Arena_Active() || !ArenaStarted) {
		return(false);
	}
	Load_Arena_Config();
	status.SecondsLeft = ClockMs < ArenaEnd ? (int)((ArenaEnd - ClockMs + 999) / 1000) : 0;
	status.SuddenDeath = ArenaSudden && !ArenaDecided;
	status.Decided = ArenaDecided;
	status.Winner = ArenaWinner;
	status.Cap = ArenaConfig.Cap;
	if (house != NULL && !house->IsObserver && Arena_Plays(house)) {
		status.Alive = Arena_Alive(house, Arena_Unit());
		if (!ArenaDecided) {
			long long const due = ArenaDue[house->HeapID];
			status.NextDropSeconds = ClockMs < due ? (int)((due - ClockMs + 999) / 1000) : 0;
		}
	}
	return(true);
}


int GameModes::Arena_Table(ArenaRowType * rows, int max)
{
	if (rows == NULL || max <= 0 || !Is_Arena_Active() || !ArenaStarted) {
		return(0);
	}
	std::vector<DiscArena::TeamScoreType> const table = Arena_Teams(false);
	int count = 0;
	for (DiscArena::TeamScoreType const & team : table) {
		if (count >= max) break;
		ArenaRowType & row = rows[count++];
		row.House = team.Team;
		row.Score = team.Score;
		row.Members = 0;
		row.Out = true;
		HouseClass const * first = (team.Team >= 0 && team.Team < Houses.Count()) ? Houses[team.Team] : NULL;
		for (int index = 0; index < Houses.Count() && first != NULL; index++) {
			HouseClass const * house = Houses[index];
			if (!Arena_Counted(house) || Arena_Team_Of(house) != team.Team) continue;
			row.Members++;
			if (Arena_Plays(house)) row.Out = false;
		}
	}
	return(count);
}


char const * GameModes::Arena_Title(void)
{
	Load_Arena_Config();
	return(ArenaConfig.Title);
}


bool GameModes::Takes_Time_Limit(int mode)
{
	return(!At(mode).DiscArena && !At(mode).Horde && !At(mode).MusicalChairs && !At(mode).TacitusFragments);
}


int GameModes::Time_Limit(int mode, int setting)
{
	if (!Takes_Time_Limit(mode)) {
		return(0);
	}
	return(std::clamp(setting < 0 ? At(mode).TimeLimit : setting, 0, TimeLimit::MAX_MINUTES));
}


void GameModes::Start_Timed_Match(void)
{
	Reset_Timed();
	if (Scen == NULL || Session.Type == GAME_NORMAL || Session.IsWDT) {
		return;
	}
	int const minutes = Time_Limit(Session.Options.GameMode, Session.Options.TimeLimit);
	if (minutes <= 0) {
		return;
	}
	TimedLimitMs = Minutes_Ms(minutes);
	TimedEnd = ClockMs + TimedLimitMs;
	DebugString("Time limit: %d minutes\n", minutes);
}


bool GameModes::Is_Timed_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && TimedLimitMs > 0);
}


unsigned GameModes::Timed_CRC(void)
{
	unsigned crc = (unsigned)TimedLimitMs ^ (unsigned)(TimedLimitMs >> 32);
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	mix(TimedEnd);
	mix((TimedSudden ? 1 : 0) | (TimedDecided ? 2 : 0));
	mix(TimedWinner);
	return(crc);
}


bool GameModes::Timed_Status(TimedStatusType & status)
{
	status = TimedStatusType{};
	status.Winner = -1;
	if (!Is_Timed_Active()) {
		return(false);
	}
	status.SecondsLeft = ClockMs < TimedEnd ? (int)((TimedEnd - ClockMs + 999) / 1000) : 0;
	status.LimitMinutes = (int)(TimedLimitMs / 60000LL);
	status.SuddenDeath = TimedSudden && !TimedDecided;
	status.Decided = TimedDecided;
	status.Winner = TimedWinner;
	return(true);
}


int GameModes::Timed_Table(ArenaRowType * rows, int max)
{
	if (rows == NULL || max <= 0 || !Is_Timed_Active()) {
		return(0);
	}
	std::vector<DiscArena::TeamScoreType> const table = Timed_Teams(false);
	int count = 0;
	for (DiscArena::TeamScoreType const & team : table) {
		if (count >= max) break;
		ArenaRowType & row = rows[count++];
		row.House = team.Team;
		row.Score = team.Score;
		row.Members = 0;
		row.Out = Timed_Team_Player(team.Team) == NULL;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (Arena_Counted(house) && Arena_Team_Of(house) == team.Team) row.Members++;
		}
	}
	return(count);
}


bool GameModes::Sudden_Death_Reached(void)
{
	return(TimedSudden || ArenaSudden);
}


Cell GameModes::Hill_Cell(void)
{
	int sum_x = 0;
	int sum_y = 0;
	int count = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (house == NULL || house->IsObserver || house->Class->IsMultiplayPassive || house->SpawnWaypoint < 0) continue;
		Cell start = Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint);
		sum_x += start.X;
		sum_y += start.Y;
		count++;
	}
	if (count == 0) {
		return(Cell(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2));
	}
	return(Cell(sum_x / count, sum_y / count));
}


bool GameModes::Is_On_Open_Hill(Cell const & cell)
{
	if (Scen == NULL || Session.Type == GAME_NORMAL || HillDecided) {
		return(false);
	}
	GameModeType const & mode = Active();
	return(mode.HoldMinutes > 0 && Distance(cell, Hill_Cell()) <= mode.HillRadius);
}


bool GameModes::Is_Hill_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && Active().HoldMinutes > 0);
}


int GameModes::Hill_Target_Ms(void)
{
	return(Is_Hill_Active() ? (int)Minutes_Ms(Active().HoldMinutes) : 0);
}


int GameModes::Hill_Hold_Ms(HouseClass const * house)
{
	return(house != NULL ? Hold_Of(house) : 0);
}


int GameModes::Hill_Holder(void)
{
	return(HillHolder);
}


bool GameModes::Hill_Contested(void)
{
	return(HillContested);
}


bool GameModes::Hill_Occupied(void)
{
	return(HillOccupied);
}


bool GameModes::Hill_Decided(void)
{
	return(HillDecided);
}


bool GameModes::Hill_Won_By_Hold(void)
{
	if (!HillDecided || !Is_Hill_Active()) {
		return(false);
	}
	int const limit = Hill_Target_Ms();
	for (int index = 0; index < HOLD_SLOTS; index++) {
		if (HoldMs[index] >= limit) {
			return(true);
		}
	}
	return(false);
}


int GameModes::Forced_House_Type(void)
{
	if (Session.Type == GAME_NORMAL || Active().ForceSide[0] == '\0') {
		return(-1);
	}
	HousesType type = HouseTypeClass::From_Name(Active().ForceSide);
	return(type == HOUSE_NONE ? -1 : (int)type);
}


int GameModes::Forced_House_Type(int mode)
{
	if (mode < 0 || mode >= Count() || At(mode).ForceSide[0] == '\0') {
		return(-1);
	}
	HousesType type = HouseTypeClass::From_Name(At(mode).ForceSide);
	return(type == HOUSE_NONE ? -1 : (int)type);
}


bool GameModes::Art_Overlay(CCINIClass & art)
{
	GameModeType const & mode = Active();
	if (Session.Type == GAME_NORMAL || !mode.DropshipMode || mode.RulesOverlay[0] == '\0') {
		return(false);
	}
	Load_Overlay_List(mode, art);
	return(true);
}


bool GameModes::Is_Drop_Active(void)
{
	return(Scen != NULL && Session.Type != GAME_NORMAL && Active().DropshipMode);
}


bool GameModes::Place_Drop_Bay(HouseClass * house, Cell const & start)
{
	BuildingTypeClass * type = (BuildingTypeClass *)Bay_Type(Side_Of(house));
	if (type == NULL || house == NULL) {
		DebugString("Orbital Drop: no dropship bay type (%s) in the rules\n", DropConfig.Side[Side_Of(house)].Bay);
		return(false);
	}

	// The bay wants open ground for its apron, but any legal spot beats none: Landing_Cell moves waves off a blocked apron.
	Cell const corner(start.X - type->Width() / 2, start.Y - type->Height() / 2);
	for (int pass = 0; pass < 2; pass++) {
		bool const need_apron = pass == 0;
		int const reach = need_apron ? 12 : 24;
		for (int radius = 0; radius <= reach; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					if (std::max(abs(dx), abs(dy)) != radius) continue;
					Cell cell(corner.X + dx, corner.Y + dy);
					if (!Map.In_Local_Radar(cell) || !type->Legal_Placement(cell, NULL)) continue;
					Cell apron(cell.X + type->Width() / 2, cell.Y + type->Height() + 2);
					if (need_apron && !Ground_Is_Open(apron)) continue;

					BuildingClass * bay = new BuildingClass(type, house);
					if (bay->Unlimbo(Coord(cell, Map.Get_Height_GL(Coord(cell))))) {
						return(true);
					}
					delete bay;
				}
			}
		}
	}
	DebugString("Orbital Drop: no ground for %s's dropship bay\n", (char const *)house->IniName);
	return(false);
}


/*
 * The engine's map turned into DropSpikes' grid: who may walk where (no rock, water, wall,
 * building, tree, bridge or tunnel), heights and slopes, and where a spike may stand (level,
 * buildable ground, no Tiberium, two cells clear of every building and four of every bay apron).
 * The spikes' sites and order come from DropSpikes alone, so every machine places the same.
 */
void GameModes::Place_Drop_Spikes(int per_player)
{
	if (!Is_Drop_Active()) {
		return;
	}
	Load_Drop_Config();
	StructType const id = BuildingTypeClass::From_Name("TSPIKE");
	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (id == STRUCT_NONE || neutral == NULL) {
		DebugString("Orbital Drop: no Tiberium Spike type (TSPIKE) or no neutral house, so no spikes\n");
		return;
	}
	BuildingTypeClass * type = BuildingTypes[id];

	std::vector<Cell> cells;
	int x0 = 0;
	int y0 = 0;
	int x1 = -1;
	int y1 = -1;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!Map.In_Local_Radar(cell)) continue;
		if (cells.empty()) {
			x0 = x1 = cell.X;
			y0 = y1 = cell.Y;
		}
		x0 = std::min<int>(x0, cell.X);
		y0 = std::min<int>(y0, cell.Y);
		x1 = std::max<int>(x1, cell.X);
		y1 = std::max<int>(y1, cell.Y);
		cells.push_back(cell);
	}
	if (cells.empty()) {
		return;
	}

	DropSpikes::GridType grid;
	grid.Resize(x1 - x0 + 1, y1 - y0 + 1);
	auto local = [&](Cell const & cell) -> int {
		int const x = cell.X - x0;
		int const y = cell.Y - y0;
		return(grid.Inside(x, y) && Map.In_Local_Radar(cell) ? grid.Index(x, y) : -1);
	};
	for (Cell const & cell : cells) {
		CellClass const & cptr = Map[cell];
		int const index = local(cell);
		LandType const land = cptr.Land_Type();
		bool const walk = !cptr.IsUnderBridge && !cptr.Is_Bridge_Here()
			&& land != LAND_ROCK && land != LAND_WATER && land != LAND_WALL && land != LAND_TUNNEL
			&& cptr.Is_Clear_To_Move(SPEED_FOOT, true, true, -1, MZONE_NORMAL, -1, false)
			&& cptr.Cell_Building() == NULL && cptr.Cell_Solid_Terrain() == NULL;
		grid.Walk[index] = walk ? 1 : 0;
		grid.Level[index] = (signed char)cptr.Height;
		grid.Ramp[index] = cptr.Ramp != 0 ? 1 : 0;
	}

	// Each house walks from its bay apron, or from its start without a bay; houses in order.
	std::vector<HouseClass *> houses;
	std::vector<int> origins;
	std::vector<Cell> aprons;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (!Takes_Part(house)) continue;
		BuildingClass const * bay = First_Bay(house);
		Cell const from = bay != NULL ? Bay_Apron(bay) : house->Center.As_Cell();
		for (int b = 0; b < Buildings.Count(); b++) {
			if (Is_Bay(Buildings[b]) && Buildings[b]->House == house) aprons.push_back(Bay_Apron(Buildings[b]));
		}
		int origin = -1;
		for (int radius = 0; radius <= 4 && origin < 0; radius++) {
			for (int dy = -radius; dy <= radius && origin < 0; dy++) {
				for (int dx = -radius; dx <= radius && origin < 0; dx++) {
					if (std::max(abs(dx), abs(dy)) != radius) continue;
					int const at = local(Cell(from.X + dx, from.Y + dy));
					if (at >= 0 && grid.Walk[at]) origin = at;
				}
			}
		}
		if (origin < 0) {
			DebugString("Orbital Drop: %s has no open ground at its bay, so no starting spikes\n", (char const *)house->IniName);
			continue;
		}
		houses.push_back(house);
		origins.push_back(origin);
	}
	if (houses.empty()) {
		return;
	}

	int const width = type->Width();
	int const height = type->Height();
	for (Cell const & anchor : cells) {
		bool ok = type->Legal_Placement(anchor, NULL);
		int const level = Map[anchor].Height;
		for (int dy = 0; dy < height && ok; dy++) {
			for (int dx = 0; dx < width && ok; dx++) {
				Cell const cell(anchor.X + dx, anchor.Y + dy);
				int const at = local(cell);
				CellClass const & cptr = Map[cell];
				ok = at >= 0 && grid.Walk[at] && cptr.Ramp == 0 && cptr.Height == level
					&& cptr.Land_Type() != LAND_TIBERIUM && Which_Tiberium_Type(cptr.Overlay) == TIBERIUM_NONE;
			}
		}
		for (int dy = -2; dy < height + 2 && ok; dy++) {
			for (int dx = -2; dx < width + 2 && ok; dx++) {
				Cell const cell(anchor.X + dx, anchor.Y + dy);
				ok = !Map.In_Local_Radar(cell) || Map[cell].Cell_Building() == NULL;
			}
		}
		for (Cell const & apron : aprons) {
			if (apron.X >= anchor.X - 4 && apron.X < anchor.X + width + 4 && apron.Y >= anchor.Y - 4 && apron.Y < anchor.Y + height + 4) ok = false;
		}
		if (ok) {
			grid.Site[local(anchor)] = 1;
		}
	}

	std::vector<std::vector<int>> dist;
	for (int origin : origins) {
		dist.push_back(DropSpikes::Path_Distances(grid, origin));
	}

	DropSpikes::RulesType rules;
	rules.PerHouse = std::max(0, per_player);
	rules.MinPath = DropConfig.SpikeMinPath;
	rules.MaxPath = DropConfig.SpikeMaxPath;
	rules.Spacing = DropConfig.SpikeSpacing;
	rules.FootWidth = width;
	rules.FootHeight = height;

	DropSpikes::HomeResultType const home = DropSpikes::Pick_Home_Sites(grid, dist, rules);
	int const contested_count = std::max(1, (int)houses.size() / 2);
	bool strict = true;
	std::vector<DropSpikes::PickType> const contested = DropSpikes::Pick_Contested_Sites(grid, dist, rules, contested_count,
		DropConfig.ContestedSpacing, rules.MaxPath + 2, home.Picks, strict);

	DebugString("Orbital Drop: %d starting spike%s per house of %d wanted, aimed at %d steps from each bay apron%s\n",
		home.PerHouse, home.PerHouse == 1 ? "" : "s", rules.PerHouse, home.Target,
		home.Relax > 0 ? " (cramped ground: rules relaxed)" : "");
	auto place = [&](DropSpikes::PickType const & pick, char const * what) {
		Cell const cell(x0 + pick.Site % grid.Width, y0 + pick.Site / grid.Width);
		BuildingClass * spike = new BuildingClass(type, neutral);
		if (!spike->Unlimbo(Coord(cell, Map.Get_Height_GL(Coord(cell))))) {
			delete spike;
			DebugString("Orbital Drop: could not place the %s spike at %d,%d\n", what, (int)cell.X, (int)cell.Y);
			return;
		}
		DebugString("Orbital Drop: %s spike at %d,%d, %d steps from %s's bay\n", what, (int)cell.X, (int)cell.Y, pick.Path,
			pick.House >= 0 ? (char const *)houses[pick.House]->IniName : "?");
	};
	for (DropSpikes::PickType const & pick : home.Picks) {
		place(pick, "starting");
	}
	for (DropSpikes::PickType const & pick : contested) {
		place(pick, strict ? "contested" : "contested (no fair site, fairest taken)");
	}
	if ((int)contested.size() < contested_count) {
		DebugString("Orbital Drop: room for %d of %d contested spikes\n", (int)contested.size(), contested_count);
	}
}


bool GameModes::Is_Sole_Survivor_Map_Name(char const * filename)
{
	if (filename == NULL || filename[0] == '\0') {
		return(false);
	}
	char const * base = filename;
	for (char const * at = filename; *at != '\0'; at++) {
		if (*at == '\\' || *at == '/' || *at == ':') base = at + 1;
	}
	return(_strnicmp(base, "SS_", 3) == 0);
}


bool GameModes::Offers_Map(int mode, char const * filename)
{
	if (At(mode).Horde) {
		return(Horde::Offers_Map(mode, filename));
	}
	if (Is_Sole_Survivor_Map_Name(filename)) {
		return(At(mode).SoleSurvivor);
	}
	return(true);
}


bool GameModes::Offers_Map(int mode, MultiMission const * scenario)
{
	char const * filename = scenario != NULL ? scenario->Get_Filename() : "";
	if (At(mode).Horde) {
		return(Horde::Offers_Map(mode, filename));
	}
	bool const sole_only = (scenario != NULL && (scenario->Is_Sole_Survivor_Only() || scenario->Is_Waypoint_Free()))
		|| Is_Sole_Survivor_Map_Name(filename);
	if (sole_only) {
		return(At(mode).SoleSurvivor);
	}
	return(true);
}


int GameModes::Start_Credits_Cap(int mode)
{
	constexpr int CACHED = 64;
	static int _cap[CACHED];
	static bool _known[CACHED] = {};
	if (mode < 0 || mode >= Count() || (!At(mode).DropshipMode && !At(mode).Horde)) {
		return(0);
	}
	if (mode < CACHED && _known[mode]) {
		return(_cap[mode]);
	}
	CCINIClass ini;
	if (At(mode).RulesOverlay[0] != '\0') {
		Load_Overlay_List(At(mode), ini);
	}
	// Horde Defence keeps its cap with its other values; off unless HORDE.INI sets one.
	int const cap = At(mode).DropshipMode
		? std::clamp(ini.Get_Int(DROP_SECTION, "StartCreditsCap", 2500), 0, 1000000)
		: std::clamp(ini.Get_Int("HordeDefence", "StartCreditsCap", 0), 0, 1000000);
	if (mode < CACHED) {
		_cap[mode] = cap;
		_known[mode] = true;
	}
	return(cap);
}


void GameModes::Start_Drop_Match(void)
{
	Reset_Drop();
	if (!Is_Drop_Active()) {
		return;
	}
	Load_Drop_Config();

	/*
	 * Zone A is the middle of the start positions (the King of the Hill hill); B and C sit to
	 * either side of it, square to the line from the middle to the first player's start, at
	 * seven tenths of that distance. Each moves to the nearest open ground.
	 */
	Cell const middle = Hill_Cell();
	Cell home = middle;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (Takes_Part(house) && house->SpawnWaypoint >= 0) {
			home = Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint);
			break;
		}
	}
	int vx = home.X - middle.X;
	int vy = home.Y - middle.Y;
	int length = Distance(home, middle);
	if (length <= 0) {
		vx = 1;
		vy = 0;
		length = 1;
	}
	int const reach = std::max(6, length * 7 / 10);
	Cell const raw[DROP_ZONE_MAX] = {
		middle,
		Cell(middle.X - vy * reach / length, middle.Y + vx * reach / length),
		Cell(middle.X + vy * reach / length, middle.Y - vx * reach / length),
	};
	for (int zone = 0; zone < Active().DropZones && zone < DROP_ZONE_MAX; zone++) {
		Cell cell = Open_Plateau(raw[zone], 12);
		if (cell == CELL_NONE) {
			continue;
		}
		DropZoneCell[DropZoneTotal++] = cell;
	}

	for (DropHouseType & state : DropHouse) {
		state.DueMs = ClockMs + DropConfig.FirstWaveMs;
	}
	DropZoneClock = ClockMs;
	DropStipendClock = ClockMs;

	// Whatever the lobby's credits, nobody starts richer than the cap, computers included.
	if (DropConfig.CreditsCap > 0) {
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (!Takes_Part(house) || house->Credits <= DropConfig.CreditsCap) continue;
			DebugString("Orbital Drop: %s starts with %d credits, capped from %d\n", (char const *)house->IniName, DropConfig.CreditsCap, (int)house->Credits);
			house->Credits = DropConfig.CreditsCap;
			house->Control.InitialCredits = DropConfig.CreditsCap;
		}
	}

	// The pre-match bay; a network game has a countdown so that nobody can stall it.
	DropPrematch = true;
	bool const network = Session.Type == GAME_IPX || Session.Type == GAME_INTERNET;
	DropPrematchEndMs = network ? ClockMs + DropConfig.PrematchMs : -1;
}


bool GameModes::Is_Drop_Bay_Type(BuildingTypeClass const * type)
{
	return(type != NULL && Is_Drop_Active() && Is_Bay_Type(type));
}


int GameModes::Drop_Unload_Frames(void)
{
	if (!Is_Drop_Active()) {
		return(0);
	}
	Load_Drop_Config();
	return(DropConfig.UnloadFrames);
}


bool GameModes::Is_Near_Own_Bay(HouseClass const * house, Cell const & cell)
{
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * bay = Buildings[index];
		if (!Is_Bay(bay) || bay->House != house) continue;
		BuildingTypeClass const * const type = bay->Class;
		Cell const corner = bay->PositionCoord.As_Cell();
		if (cell.X >= corner.X - 1 && cell.X <= corner.X + type->Width() && cell.Y >= corner.Y - 1 && cell.Y <= corner.Y + type->Height()) {
			return(true);
		}
	}
	return(false);
}


bool GameModes::Launch_Loaned_Dropship(HouseClass * house, AircraftTypeClass const * type, FootClass * const * passengers, int count, Cell const & landing)
{
	if (house == NULL || type == NULL || count <= 0) {
		return(false);
	}
	ScenarioInit++;
	AircraftClass * ship = (AircraftClass *)type->Create_One_Of(house);
	ScenarioInit--;
	if (ship == NULL) {
		return(false);
	}
	ship->IsALoaner = true;
	Cell const entry = Off_Map_Cell(landing);
	ScenarioInit++;
	bool const placed = ship->Unlimbo(Coord(entry), DIR_N);
	ScenarioInit--;
	if (!placed) {
		delete ship;
		return(false);
	}
	// The hold is a stack: loaded last to first so they leave in the given order.
	for (int index = count - 1; index >= 0; index--) {
		if (passengers[index] == NULL) continue;
		ship->Cargo.Attach(passengers[index]);
		passengers[index]->IsInTransport = true;
	}
	ship->Assign_Mission(MISSION_MOVE);
	ship->Assign_Destination(&Map[landing]);
	ship->Commence();
	return(true);
}


void GameModes::Loaned_Dropships_AI(AircraftTypeClass const * type)
{
	if (type != NULL) {
		Drop_Ships_AI(type);
	}
}


bool GameModes::Drop_LZ_Is_Legal(HouseClass const * house, Cell const & cell)
{
	if (!Is_Drop_Active() || house == NULL || !Ground_Is_Open(cell)) {
		return(false);
	}
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * bay = Buildings[index];
		if (Is_Bay(bay) && !house->Is_Ally(bay->House) && Distance(cell, bay->Center_Coord().As_Cell()) < DropConfig.ForwardBayDistance) {
			return(false);
		}
	}
	return(true);
}


void GameModes::Drop_Set_LZ(HouseClass * house, Cell const & cell)
{
	DropHouseType * state = Drop_State(house);
	if (!Is_Drop_Active() || state == NULL || !Takes_Part(house)) {
		return;
	}
	if (!Map.In_Local_Radar(cell) || Is_Near_Own_Bay(house, cell)) {
		state->LZ = CELL_NONE;
	} else if (Drop_LZ_Is_Legal(house, cell)) {
		state->LZ = cell;
		if (house == PlayerPtr) {
			Speak(VOX_DROP_LZ_SET);
		}
	}
}


bool GameModes::Drop_Status(HouseClass const * house, DropStatusType & status)
{
	DropHouseType const * state = Drop_State(house);
	if (!Is_Drop_Active() || state == NULL) {
		return(false);
	}
	Load_Drop_Config();
	DropPlanType const plan = Plan_Wave(house, *state);
	status.NextWave = state->Wave + 1;
	status.SecondsLeft = (int)std::max(0LL, (state->DueMs - ClockMs + 999) / 1000);
	status.Cost = plan.Fee;
	for (int ship = 0; ship < plan.Ships && !plan.Loaded; ship++) {
		status.Cost += Manifest_Cost(plan.Cargo[ship], (HouseClass *)house);
	}
	status.Bays = Bays_Of(house);
	status.ZonesHeld = Zones_Held(house);
	status.Forward = plan.LZ == state->LZ && state->LZ != CELL_NONE;
	status.Waiting = state->Waiting;
	status.NoBay = status.Bays == 0;
	status.Ships = Ships_For(house, status.NextWave);
	status.Capacity = DropConfig.Capacity;
	status.Tier = Tier_Of(status.NextWave);
	status.Hold = state->Hold;
	status.Auto = state->Auto;
	status.Loaded = plan.Loaded;
	status.Locked = Drop_Can_Load(house, 0, NULL) == DROP_REFUSE_LOCKED;
	status.Prematch = DropPrematch;
	status.Ready = state->Ready;
	status.PrematchSecondsLeft = (DropPrematch && DropPrematchEndMs >= 0) ? (int)std::max(0LL, (DropPrematchEndMs - ClockMs + 999) / 1000) : -1;
	return(true);
}


Cell GameModes::Drop_Forward_LZ(HouseClass const * house)
{
	DropHouseType const * state = Drop_State(house);
	return(state != NULL && Is_Drop_Active() ? state->LZ : CELL_NONE);
}


int GameModes::Drop_Zone_Count(void)
{
	return(Is_Drop_Active() ? DropZoneTotal : 0);
}


Cell GameModes::Drop_Zone(int zone)
{
	return(zone >= 0 && zone < DropZoneTotal ? DropZoneCell[zone] : CELL_NONE);
}


int GameModes::Drop_Zone_Holder(int zone)
{
	return(zone >= 0 && zone < DropZoneTotal ? DropZoneHolderId[zone] : -1);
}


bool GameModes::Drop_Zone_Contested(int zone)
{
	return(zone >= 0 && zone < DropZoneTotal && DropZoneContest[zone]);
}


int GameModes::Drop_Zone_Radius(void)
{
	Load_Drop_Config();
	return(DropConfig.ZoneRadius);
}


unsigned GameModes::Drop_CRC(void)
{
	unsigned crc = (unsigned)DropZoneTotal;
	auto mix = [&](long long value) {
		crc = (crc << 5 | crc >> 27) ^ (unsigned)value ^ (unsigned)(value >> 32);
	};
	for (int zone = 0; zone < DropZoneTotal; zone++) {
		mix(DropZoneCell[zone].X);
		mix(DropZoneCell[zone].Y);
		mix(DropZoneHolderId[zone]);
		mix(DropZoneContest[zone] ? 1 : 0);
	}
	for (DropHouseType const & state : DropHouse) {
		mix(state.Wave);
		mix(state.DueMs);
		mix(state.LZ.X);
		mix(state.LZ.Y);
		for (int ship = 0; ship < DROP_SHIPS; ship++) {
			for (int slot = 0; slot < DROP_SHIP_SLOTS; slot++) {
				mix(state.Load[ship][slot]);
				mix(state.Price[ship][slot]);
				mix(state.Last[ship][slot]);
			}
		}
		mix((state.Hold ? 1 : 0) | (state.Auto ? 2 : 0) | (state.Ready ? 4 : 0));
	}
	mix(DropZoneClock);
	mix(DropStipendClock);
	mix(DropPrematch ? 1 : 0);
	mix(DropPrematchEndMs);
	for (DropDiggerType const & digger : DropDiggers) {
		mix(digger.Id);
		mix(digger.Landing.X);
		mix(digger.Landing.Y);
		mix(digger.SurfaceAt);
	}
	return(crc);
}


int GameModes::Drop_Event_Value(int op, int ship, int arg, TechnoTypeClass const * type)
{
	return((op & 0xFF) | ((ship & 0xF) << 8) | ((arg & 0xF) << 12) | ((int)(unsigned short)Cargo_Code(type) << 16));
}


int GameModes::Drop_Can_Load(HouseClass const * house, int ship, TechnoTypeClass const * type)
{
	DropHouseType const * state = Drop_State(house);
	if (!Is_Drop_Active() || state == NULL || !Takes_Part(house) || ship < 0 || ship >= DROP_SHIPS) {
		return(DROP_REFUSE_INACTIVE);
	}
	Load_Drop_Config();
	if (!DropPrematch && !state->Hold && ClockMs < state->DueMs && state->DueMs - ClockMs <= DropConfig.LockMs) {
		return(DROP_REFUSE_LOCKED);
	}
	DropCargoType const * entry = Cargo_Entry(type);
	if (type == NULL || entry == NULL || !entry->Listed[Side_Of(house)]) {
		return(DROP_REFUSE_UNKNOWN);
	}
	if (entry->Tier > Tier_Of(state->Wave + 1)) {
		return(DROP_REFUSE_TIER);
	}
	if (type->Level > house->Control.TechLevel) {
		return(DROP_REFUSE_TECH);
	}
	int const count = Load_Count(*state, ship);
	if (count >= DROP_SHIP_SLOTS) {
		return(DROP_REFUSE_SEATS);
	}
	int tons = 0;
	for (int slot = 0; slot < count; slot++) {
		tons += Tons_Of(Code_Type(state->Load[ship][slot]));
	}
	if (tons + entry->Tons > DropConfig.Capacity) {
		return(DROP_REFUSE_WEIGHT);
	}
	if (entry->MaxAlive > 0) {
		// Units aboard dropships still in the air are in the lists too.
		short const code = Cargo_Code(type);
		int have = 0;
		for (int other = 0; other < DROP_SHIPS; other++) {
			for (int slot = 0; slot < DROP_SHIP_SLOTS; slot++) {
				if (state->Load[other][slot] == code) have++;
			}
		}
		for (int index = 0; index < Units.Count(); index++) {
			if (Units[index]->Class == type && Units[index]->House == house && Units[index]->Strength > 0) have++;
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			if (Infantry[index]->Class == type && Infantry[index]->House == house && Infantry[index]->Strength > 0) have++;
		}
		if (have >= entry->MaxAlive) {
			return(DROP_REFUSE_LIMIT);
		}
	}
	if (((HouseClass *)house)->Available_Money() < type->Cost_Of((HouseClass *)house)) {
		return(DROP_REFUSE_MONEY);
	}
	return(DROP_REFUSE_NONE);
}


namespace
{
	void Unload_Slot(HouseClass * house, DropHouseType & state, int ship, int slot)
	{
		house->Refund_Money(state.Price[ship][slot]);
		for (int at = slot; at + 1 < DROP_SHIP_SLOTS; at++) {
			state.Load[ship][at] = state.Load[ship][at + 1];
			state.Price[ship][at] = state.Price[ship][at + 1];
		}
		state.Load[ship][DROP_SHIP_SLOTS - 1] = 0;
		state.Price[ship][DROP_SHIP_SLOTS - 1] = 0;
	}

	void Unload_Ship(HouseClass * house, DropHouseType & state, int ship)
	{
		for (int slot = Load_Count(state, ship) - 1; slot >= 0; slot--) {
			Unload_Slot(house, state, ship, slot);
		}
	}

	bool Buy_Into(HouseClass * house, DropHouseType & state, int ship, TechnoTypeClass const * type)
	{
		if (GameModes::Drop_Can_Load(house, ship, type) != DROP_REFUSE_NONE) {
			return(false);
		}
		int const price = type->Cost_Of(house);
		int const slot = Load_Count(state, ship);
		house->Spend_Money(price);
		state.Load[ship][slot] = Cargo_Code(type);
		state.Price[ship][slot] = price;
		return(true);
	}

	void Buy_List(HouseClass * house, DropHouseType & state, int ship, DropManifestType const & list)
	{
		for (TechnoTypeClass const * type : list) {
			Buy_Into(house, state, ship, type);
		}
	}
}


void GameModes::Drop_Manifest_Event(HouseClass * house, int value)
{
	DropHouseType * state = Drop_State(house);
	if (!Is_Drop_Active() || state == NULL || !Takes_Part(house)) {
		return;
	}
	Load_Drop_Config();
	int const op = value & 0xFF;
	int const ship = (value >> 8) & 0xF;
	int const arg = (value >> 12) & 0xF;
	TechnoTypeClass const * type = Code_Type((value >> 16) & 0xFFFF);
	bool const any_ship = ship < DROP_SHIPS;
	bool const editable = Drop_Can_Load(house, any_ship ? ship : 0, NULL) != DROP_REFUSE_LOCKED;

	switch (op) {
		case DROP_OP_ADD:
			if (any_ship) Buy_Into(house, *state, ship, type);
			break;

		case DROP_OP_REMOVE:
			if (any_ship && editable && arg < Load_Count(*state, ship)) Unload_Slot(house, *state, ship, arg);
			break;

		case DROP_OP_CLEAR:
			if (!editable) break;
			for (int one = 0; one < DROP_SHIPS; one++) {
				if (ship == one || ship == 3) Unload_Ship(house, *state, one);
			}
			break;

		case DROP_OP_PRESET:
			if (!any_ship || !editable || arg >= Side_Config(house).Presets) break;
			Unload_Ship(house, *state, ship);
			if (arg == 0) {
				Buy_List(house, *state, ship, Side_Config(house).Manifest[Tier_Of(state->Wave + 1) - 1][ship]);
			} else {
				Buy_List(house, *state, ship, Side_Config(house).Preset[arg]);
			}
			break;

		case DROP_OP_REPEAT:
			if (!editable) break;
			for (int one = 0; one < DROP_SHIPS; one++) {
				if (ship != one && ship != 3) continue;
				short last[DROP_SHIP_SLOTS];
				std::memcpy(last, state->Last[one], sizeof(last));
				Unload_Ship(house, *state, one);
				Buy_List(house, *state, one, Load_Manifest(last));
			}
			break;

		case DROP_OP_HOLD:
			state->Hold = !state->Hold;
			break;

		case DROP_OP_AUTO:
			state->Auto = !state->Auto;
			break;

		case DROP_OP_READY:
			state->Ready = true;
			break;

		default:
			break;
	}
}


int GameModes::Drop_Catalog_Count(HouseClass const * house)
{
	Load_Drop_Config();
	return((int)Side_Config(house).Catalog.size());
}


bool GameModes::Drop_Catalog_Entry(HouseClass const * house, int index, DropCargoInfoType & entry)
{
	Load_Drop_Config();
	std::vector<TechnoTypeClass const *> const & catalog = Side_Config(house).Catalog;
	DropCargoType const * cargo = (index >= 0 && index < (int)catalog.size()) ? Cargo_Entry(catalog[index]) : NULL;
	if (cargo == NULL) {
		return(false);
	}
	entry.Type = cargo->Type;
	entry.Tons = cargo->Tons;
	entry.Tier = cargo->Tier;
	entry.MaxAlive = cargo->MaxAlive;
	return(true);
}


namespace
{
	bool Fill_Bay_Ship(HouseClass const * house, short const (& load)[DROP_SHIP_SLOTS], int const * price, DropBayShipType & cargo)
	{
		cargo = DropBayShipType{};
		for (int slot = 0; slot < DROP_SHIP_SLOTS && load[slot] != 0; slot++) {
			TechnoTypeClass const * type = Code_Type(load[slot]);
			if (type == NULL) continue;
			cargo.Types[cargo.Count++] = type;
			cargo.Tons += Tons_Of(type);
			cargo.Cost += price != NULL ? price[slot] : type->Cost_Of((HouseClass *)house);
		}
		return(true);
	}
}


bool GameModes::Drop_Bay_Ship(HouseClass const * house, int ship, DropBayShipType & cargo)
{
	DropHouseType const * state = Drop_State(house);
	if (!Is_Drop_Active() || state == NULL || ship < 0 || ship >= DROP_SHIPS) {
		return(false);
	}
	Load_Drop_Config();
	return(Fill_Bay_Ship(house, state->Load[ship], state->Price[ship], cargo));
}


bool GameModes::Drop_Last_Ship(HouseClass const * house, int ship, DropBayShipType & cargo)
{
	DropHouseType const * state = Drop_State(house);
	if (!Is_Drop_Active() || state == NULL || ship < 0 || ship >= DROP_SHIPS) {
		return(false);
	}
	Load_Drop_Config();
	return(Fill_Bay_Ship(house, state->Last[ship], NULL, cargo));
}


int GameModes::Drop_Preset_Count(HouseClass const * house)
{
	Load_Drop_Config();
	return(Side_Config(house).Presets);
}


char const * GameModes::Drop_Preset_Name(HouseClass const * house, int preset)
{
	Load_Drop_Config();
	DropSideType const & roster = Side_Config(house);
	return(preset >= 0 && preset < roster.Presets ? roster.PresetName[preset] : "");
}


/*
 * The hill as a marked zone in the build grid's look (buildgrid.h), its colour saying what is
 * happening on it:
 *
 *   nobody on it      pale steel, faint;
 *   held              the holder's colour, a calm slow pulse, and the holder's time filling
 *                     the zone from the middle out;
 *   contested         amber and red in turn, pulsing fast;
 *   won               the winner's colour, filled, steady.
 *
 * The pulse runs on the wall clock: render only, nothing the simulation sees.
 */
void GameModes::Draw_Hill(Surface & composite)
{
	if (Scen == NULL || Session.Type == GAME_NORMAL) {
		return;
	}
	GameModeType const & mode = Active();
	if (mode.DropshipMode) {
		Draw_Drop_Zones(composite);
		return;
	}
	if (mode.Horde) {
		Horde::Draw_Warnings(composite);
		return;
	}
	if (mode.TacitusFragments) {
		Tacitus::Draw(composite);
		return;
	}
	if (mode.HoldMinutes <= 0) {
		return;
	}

	HouseClass const * holder = NULL;
	for (int index = 0; index < Houses.Count(); index++) {
		if (Houses[index] != NULL && (int)Houses[index]->HeapID == HillHolder) {
			holder = Houses[index];
			break;
		}
	}

	using namespace std::chrono;
	static steady_clock::time_point const epoch = steady_clock::now();
	float const seconds = duration<float>(steady_clock::now() - epoch).count();
	auto wave = [&](float period) {
		return(0.5f + 0.5f * std::sin(seconds * 6.2831853f / period));
	};

	BuildGridZoneStyle style;
	style.EdgeHalfWidth = 1.0f;
	if (HillDecided && holder != NULL) {
		style.Red = holder->RemapColorRGB.Get_Red();
		style.Green = holder->RemapColorRGB.Get_Green();
		style.Blue = holder->RemapColorRGB.Get_Blue();
		style.FillAlpha = 0.22f;
		style.ProgressAlpha = 0.22f;
		style.LineAlpha = 0.34f;
		style.EdgeAlpha = 0.95f;
		style.Progress = 1.0f;
	} else if (HillContested) {
		float const t = wave(0.5f);
		style.Red = 255;
		style.Green = (int)(56.0f + (160.0f - 56.0f) * t);
		style.Blue = (int)(40.0f + 8.0f * t);
		style.FillAlpha = 0.10f + 0.10f * t;
		style.ProgressAlpha = style.FillAlpha;
		style.LineAlpha = 0.30f;
		style.EdgeAlpha = 0.70f + 0.25f * t;
		style.EdgeHalfWidth = 1.25f;
		style.Progress = 0.0f;
	} else if (holder != NULL && HillOccupied) {
		float const t = wave(1.6f);
		style.Red = holder->RemapColorRGB.Get_Red();
		style.Green = holder->RemapColorRGB.Get_Green();
		style.Blue = holder->RemapColorRGB.Get_Blue();
		style.FillAlpha = 0.08f;
		style.ProgressAlpha = 0.20f + 0.06f * t;
		style.LineAlpha = 0.30f;
		style.EdgeAlpha = 0.70f + 0.20f * t;
		int const limit = std::max(1, (int)Minutes_Ms(mode.HoldMinutes));
		style.Progress = (float)Hold_Of(holder) / (float)limit;
	} else {
		style.Red = 214;
		style.Green = 226;
		style.Blue = 240;
		style.FillAlpha = 0.05f;
		style.ProgressAlpha = 0.05f;
		style.LineAlpha = 0.18f;
		style.EdgeAlpha = 0.55f;
		style.EdgeHalfWidth = 0.75f;
		style.Progress = 0.0f;
	}

	BuildGrid_Draw_Zone(composite, Hill_Cell(), mode.HillRadius, style);
}


/*
 * The drop zones in the hill's look: pale steel while open, the holder's colour while held,
 * amber and red in turn while contested. The local player's forward landing zone is a small
 * zone in its own colour. The pulse runs on the wall clock: render only.
 */
void GameModes::Draw_Drop_Zones(Surface & composite)
{
	using namespace std::chrono;
	static steady_clock::time_point const epoch = steady_clock::now();
	float const seconds = duration<float>(steady_clock::now() - epoch).count();
	auto wave = [&](float period) {
		return(0.5f + 0.5f * std::sin(seconds * 6.2831853f / period));
	};

	int const radius = Drop_Zone_Radius();
	for (int zone = 0; zone < Drop_Zone_Count(); zone++) {
		int const id = Drop_Zone_Holder(zone);
		HouseClass const * holder = (id >= 0 && id < Houses.Count()) ? Houses[id] : NULL;
		BuildGridZoneStyle style;
		style.EdgeHalfWidth = 1.0f;
		style.Progress = 0.0f;
		if (Drop_Zone_Contested(zone)) {
			float const t = wave(0.5f);
			style.Red = 255;
			style.Green = (int)(56.0f + (160.0f - 56.0f) * t);
			style.Blue = (int)(40.0f + 8.0f * t);
			style.FillAlpha = 0.10f + 0.10f * t;
			style.ProgressAlpha = style.FillAlpha;
			style.LineAlpha = 0.30f;
			style.EdgeAlpha = 0.70f + 0.25f * t;
			style.EdgeHalfWidth = 1.25f;
		} else if (holder != NULL) {
			float const t = wave(1.6f);
			style.Red = holder->RemapColorRGB.Get_Red();
			style.Green = holder->RemapColorRGB.Get_Green();
			style.Blue = holder->RemapColorRGB.Get_Blue();
			style.FillAlpha = 0.14f;
			style.ProgressAlpha = style.FillAlpha;
			style.LineAlpha = 0.30f;
			style.EdgeAlpha = 0.70f + 0.20f * t;
		} else {
			style.Red = 214;
			style.Green = 226;
			style.Blue = 240;
			style.FillAlpha = 0.05f;
			style.ProgressAlpha = 0.05f;
			style.LineAlpha = 0.18f;
			style.EdgeAlpha = 0.55f;
			style.EdgeHalfWidth = 0.75f;
		}
		BuildGrid_Draw_Zone(composite, Drop_Zone(zone), radius, style);
	}

	if (PlayerPtr != NULL) {
		Cell const lz = Drop_Forward_LZ(PlayerPtr);
		if (lz != CELL_NONE) {
			float const t = wave(1.0f);
			BuildGridZoneStyle style;
			style.Red = PlayerPtr->RemapColorRGB.Get_Red();
			style.Green = PlayerPtr->RemapColorRGB.Get_Green();
			style.Blue = PlayerPtr->RemapColorRGB.Get_Blue();
			style.FillAlpha = 0.10f + 0.08f * t;
			style.ProgressAlpha = style.FillAlpha;
			style.LineAlpha = 0.25f;
			style.EdgeAlpha = 0.85f;
			style.EdgeHalfWidth = 1.0f;
			style.Progress = 0.0f;
			BuildGrid_Draw_Zone(composite, lz, 1, style);
		}
	}
}


void GameModes::Reset(void)
{
	std::fill(std::begin(HoldMs), std::end(HoldMs), 0);
	std::fill(std::begin(RespawnAt), std::end(RespawnAt), 0u);
	std::fill(std::begin(LastKills), std::end(LastKills), 0);
	ZoneMode::Reset();
	HillHolder = -1;
	HillDecided = false;
	HillContested = false;
	HillOccupied = false;
	HillClock = -1;
	ClockMs = 0;
	ClockRemainder = 0;
	ClockWallSet = false;
	Reset_Drop();
	Reset_Arena();
	Reset_Timed();
	Horde::Reset();
	MusicalChairs::Reset();
	Tacitus::Reset();
	StartDelivery::Reset();
}


long long GameModes::Clock_Ms(void)
{
	return(ClockMs);
}


void GameModes::Serialize(SaveStreamClass & stream)
{
	// A step of the wall clock never spans a save or a load (Advance_Clock).
	ClockWallSet = false;

	// Saves from before the modes' clock counted game frames at 15 a second; their totals are
	// turned into milliseconds on that basis.
	bool const frame_counts = stream.Version() < 0x000204;

	if (stream.Version() < 0x000202) {
		if (stream.Is_Loading()) {
			Reset();
			ClockMs = (long long)Frame * 1000 / TICKS_PER_SECOND;
		}
		Horde::Serialize(stream);
		MusicalChairs::Serialize(stream);
		Tacitus::Serialize(stream);
		return;
	}
	for (int & held : HoldMs) {
		stream.Serialize(held);
		if (stream.Is_Loading() && frame_counts) {
			held = (int)((long long)held * 1000 / TICKS_PER_SECOND);
		}
	}
	stream.Serialize(HillHolder);
	stream.Serialize(HillDecided);

	if (!frame_counts) {
		stream.Serialize(ClockMs);
		stream.Serialize(ClockRemainder);
		stream.Serialize(HillClock);
	} else if (stream.Is_Loading()) {
		ClockMs = (long long)Frame * 1000 / TICKS_PER_SECOND;
		ClockRemainder = 0;
		HillClock = -1;
	}

	if (stream.Version() >= 0x000203) {
		for (unsigned & due : RespawnAt) {
			stream.Serialize(due);
		}
	} else if (stream.Is_Loading()) {
		std::fill(std::begin(RespawnAt), std::end(RespawnAt), 0u);
	}

	// Orbital Drop (save format 0x00020C). An older save has none and loads with it cleared.
	if (stream.Version() >= 0x00020C) {
		for (DropHouseType & state : DropHouse) {
			stream.Serialize(state.Wave);
			stream.Serialize(state.DueMs);
			stream.Serialize(state.LZ.X);
			stream.Serialize(state.LZ.Y);
			stream.Serialize(state.Waiting);
		}
		stream.Serialize(DropZoneTotal);
		for (int zone = 0; zone < DROP_ZONE_MAX; zone++) {
			stream.Serialize(DropZoneCell[zone].X);
			stream.Serialize(DropZoneCell[zone].Y);
			stream.Serialize(DropZoneHolderId[zone]);
			stream.Serialize(DropZoneContest[zone]);
		}
		stream.Serialize(DropZoneClock);
		stream.Serialize(DropStipendClock);
		if (stream.Is_Loading()) {
			DropZoneTotal = std::clamp(DropZoneTotal, 0, DROP_ZONE_MAX);
		}
	} else if (stream.Is_Loading()) {
		Reset_Drop();
	}
	// The bays' cargo (save format 0x000215). An older save loads with empty bays.
	if (stream.Version() >= 0x000215) {
		for (DropHouseType & state : DropHouse) {
			for (int ship = 0; ship < DROP_SHIPS; ship++) {
				for (int slot = 0; slot < DROP_SHIP_SLOTS; slot++) {
					stream.Serialize(state.Load[ship][slot]);
					stream.Serialize(state.Price[ship][slot]);
					stream.Serialize(state.Last[ship][slot]);
				}
			}
			stream.Serialize(state.Hold);
			stream.Serialize(state.Auto);
			stream.Serialize(state.Ready);
		}
		stream.Serialize(DropPrematch);
		stream.Serialize(DropPrematchEndMs);
	} else if (stream.Is_Loading()) {
		for (DropHouseType & state : DropHouse) {
			std::memset(state.Load, 0, sizeof(state.Load));
			std::memset(state.Price, 0, sizeof(state.Price));
			std::memset(state.Last, 0, sizeof(state.Last));
			state.Hold = false;
			state.Auto = true;
			state.Ready = true;
		}
		DropPrematch = false;
		DropPrematchEndMs = -1;
	}
	// The manifests name type objects, which a load replaces.
	if (stream.Is_Loading()) {
		DropConfig.Loaded = false;
	}

	// Disc Arena (save format 0x00021D). An older save loads with it cleared.
	if (stream.Version() >= 0x00021D) {
		for (int slot = 0; slot < HOLD_SLOTS; slot++) {
			stream.Serialize(ArenaScore[slot]);
			stream.Serialize(ArenaWave[slot]);
			stream.Serialize(ArenaDue[slot]);
			stream.Serialize(ArenaOut[slot]);
		}
		stream.Serialize(ArenaEnd);
		stream.Serialize(ArenaStarted);
		stream.Serialize(ArenaSudden);
		stream.Serialize(ArenaDecided);
		stream.Serialize(ArenaWinner);
	} else if (stream.Is_Loading()) {
		Reset_Arena();
	}
	if (stream.Is_Loading()) {
		ArenaConfig.Loaded = false;
	}

	// Time limit (save format 0x00021E). An older save loads with no limit.
	if (stream.Version() >= 0x00021E) {
		stream.Serialize(TimedLimitMs);
		stream.Serialize(TimedEnd);
		stream.Serialize(TimedSudden);
		stream.Serialize(TimedDecided);
		stream.Serialize(TimedWinner);
	} else if (stream.Is_Loading()) {
		Reset_Timed();
	}
	// The lobby setting follows the loaded match, so a restart of it plays the same limit.
	if (stream.Is_Loading()) {
		Session.Options.TimeLimit = (int)(TimedLimitMs / 60000LL);
	}

	// Kills already scored are not announced again after a load. The houses load later, so the next pass counts them.
	if (stream.Is_Loading()) {
		std::fill(std::begin(LastKills), std::end(LastKills), INT_MAX);
	}

	// Horde Defence (save format 0x000221). An older save loads with none.
	Horde::Serialize(stream);
	MusicalChairs::Serialize(stream);
	Tacitus::Serialize(stream);

	// The shrinking zone (save format 0x00023B). An older save loads with the zone off.
	ZoneMode::Serialize(stream);

	// The delivered start (SaveStamps::Start_Delivery). An older save loads with none.
	StartDelivery::Serialize(stream);

	// Orbital Drop's transports underground (SaveStamps::Drop_Diggers). An older save has none.
	if (stream.Version() >= SaveStamps::Drop_Diggers) {
		int count = (int)DropDiggers.size();
		stream.Serialize(count);
		DropDiggers.resize((size_t)std::clamp(count, 0, 1024));
		for (DropDiggerType & digger : DropDiggers) {
			stream.Serialize(digger.Id);
			stream.Serialize(digger.Landing.X);
			stream.Serialize(digger.Landing.Y);
			stream.Serialize(digger.SurfaceAt);
		}
	} else if (stream.Is_Loading()) {
		DropDiggers.clear();
	}
}


void GameModes::AI(void)
{
	if (Scen == NULL || Session.Type == GAME_NORMAL) {
		return;
	}

	// While the starting armies are being delivered the modes' clock stands still and no rule of a mode runs.
	StartDelivery::AI();
	bool const opening = StartDelivery::Is_Active();

	long long const before = ClockMs;
	if (opening) {
		ClockWallSet = false;
	} else {
		Advance_Clock();
	}

	GameModeType const & mode = Active();
	if (mode.TruceMinutes > 0) {
		Truce_AI(mode.TruceMinutes, before, ClockMs);
	}
	// A match decided on time keeps no other rule deciding after it.
	if (mode.HoldMinutes > 0 && !TimedDecided && !opening) {
		Hill_AI(mode);
	}
	if (mode.SoleSurvivor && !TimedDecided && !opening) {
		Survivor_AI(mode);
		ZoneMode::AI();
	}
	if (mode.DropshipMode) {
		Drop_AI(mode);
	}
	if (mode.DiscArena) {
		Arena_AI();
	}
	if (mode.Horde) {
		Horde::AI();
	}
	if (mode.MusicalChairs && !opening) {
		MusicalChairs::AI();
	}
	if (mode.TacitusFragments && !opening) {
		Tacitus::AI();
	}
	if (TimedLimitMs > 0 && !opening) {
		Timed_AI(before);
	}

	// The match's opening line for the local player; speech only.
	if (Frame == 2 && PlayerPtr != NULL) {
		WDTTerritoryRulesView const wdt = Session.IsWDT ? WDT_Territory_Rules(Session.WDTTerritory) : WDTTerritoryRulesView{};
		if (PlayerPtr->IsObserver) {
			Speak(VOX_OBSERVER_JOIN);
		} else if (Session.IsWDT && wdt.FromRuleFile && wdt.Capital) {
			Speak(VOX_WDT_CAPITAL_SIEGE);
		} else if (Session.IsWDT && wdt.FromRuleFile && !wdt.AllowMCV) {
			Speak(VOX_WDT_STRIKE_FORCE);
		} else if (mode.HoldMinutes > 0 && Is_Extended_Voice_Ready(VOX_KOTH_KING_OF_THE_HILL)) {
			Speak(VOX_KOTH_KING_OF_THE_HILL);
		} else if (mode.DualFaction) {
			Speak(VOX_MODE_UNHOLY);
		} else if (mode.SoleSurvivor) {
			Speak(VOX_SURV_START);
		} else if (mode.DerrickEconomy) {
			Speak(VOX_MEGA_START);
		} else if (mode.Start == MODESTART_CLUSTER) {
			Speak(VOX_MODE_LANDRUSH);
		} else if (stricmp(mode.ID, "MeatGrinder") == 0) {
			Speak(VOX_MODE_MEATGRINDER);
		} else if (stricmp(mode.ID, "Duel") == 0) {
			Speak(VOX_MODE_DUEL);
		} else if (stricmp(mode.ID, "TeamAlliance") == 0) {
			Speak(VOX_MODE_TEAM_ALLIANCE);
		} else if (stricmp(mode.ID, "FreeForAll") == 0) {
			Speak(VOX_MODE_FFA);
		}
	}

	if (opening) {
		return;
	}
	if (!mode.DualFaction && !mode.DerrickEconomy && mode.HoldMinutes <= 0 && !mode.SoleSurvivor && !mode.DropshipMode && !mode.DiscArena) {
		return;
	}

	// Each computer is looked at every few seconds, on frames of its own so the work is spread.
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == NULL || house->IsDefeated || house->IsObserver || house->Is_Human_Player() || house->Class->IsMultiplayPassive) {
			continue;
		}
		// The hill force is checked more often, so a defender that drifted off is soon sent back.
		if (mode.HoldMinutes > 0 && (Frame + (unsigned)index * 7) % 30 == 0) {
			Hill_House_AI(house, mode);
		}
		if ((Frame + (unsigned)index * 7) % 75 != 0) {
			continue;
		}
		if (mode.DualFaction) {
			Dual_Faction_AI(house);
		}
		if (mode.DerrickEconomy) {
			Derrick_AI(house);
		}
		if (mode.SoleSurvivor) {
			Survivor_House_AI(house);
		}
		if (mode.DropshipMode) {
			Drop_House_AI(house);
		}
		if (mode.DiscArena && ArenaStarted) {
			Arena_House_AI(house);
		}
	}
}
