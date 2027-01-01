/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "unitchatter.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "addon.h"
#include "aircraft.h"
#include "building.h"
#include "builtype.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "deployedvehicle.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "observerzoom.h"
#include "rules.h"
#include "scenario.h"
#include "spatialaudio.h"
#include "audiolog.h"
#include "stimer.h"
#include "tactical.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "veteran.h"
#include "vox.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>


namespace {

/*
**	The events of CHATTER.INI, in the order of the plan (modernization/docs/_triage/plan-unit-chatter.md).
*/
enum EventType {
	EV_NONE = -1,
	EV_SELECT,
	EV_SELECT_ALERT,
	EV_SELECT_COMBAT,
	EV_PRODUCED,
	EV_MOVE,
	EV_GROUP_MOVE,
	EV_ATTACK,
	EV_GROUP_ATTACK,
	EV_ESCORT,
	EV_GARRISON,
	EV_CAPTURE,
	EV_ENEMY_SPOTTED,
	EV_FIGHTING,
	EV_UNDER_FIRE,
	EV_NEED_BACKUP,
	EV_FRIENDLY_FIRE,
	EV_ALLY_DOWN,
	EV_KILL,
	EV_KILL_VEHICLE,
	EV_KILL_STRUCTURE,
	EV_KILL_STREAK,
	EV_KILL_STEALTH,
	EV_KILL_BURN,
	EV_KILL_CHEM,
	EV_CRUSH,
	EV_PROMOTED,
	EV_IDLE,
	EV_IDLE_ALERT,
	EV_ALERT_OVER,
	EV_COMBAT_OVER,
	EV_IDLE_DAMAGED,
	EV_PANIC,
	EV_BOMBING_RUN,
	EV_DEPLOY,
	EV_COUNT
};

char const * const EventNames[EV_COUNT] = {
	"Select", "SelectAlert", "SelectCombat", "Produced", "Move", "GroupMove", "Attack", "GroupAttack",
	"Escort", "Garrison", "Capture", "EnemySpotted", "Fighting", "UnderFire", "NeedBackup", "FriendlyFire",
	"AllyDown", "Kill", "KillVehicle", "KillStructure", "KillStreak", "KillStealth", "KillBurn", "KillChem",
	"Crush", "Promoted", "Idle", "IdleAlert", "AlertOver", "CombatOver", "IdleDamaged", "Panic", "BombingRun", "Deploy"
};

// Where an event's line comes from when the voice set has none of its own.
EventType Fallback(EventType ev)
{
	switch (ev) {
		case EV_SELECT_ALERT:
		case EV_SELECT_COMBAT:	return(EV_SELECT);
		case EV_GROUP_MOVE:
		case EV_ESCORT:
		case EV_GARRISON:
		case EV_CAPTURE:		return(EV_MOVE);
		case EV_GROUP_ATTACK:	return(EV_ATTACK);
		case EV_NEED_BACKUP:	return(EV_UNDER_FIRE);
		case EV_KILL_VEHICLE:
		case EV_KILL_STRUCTURE:
		case EV_KILL_STREAK:
		case EV_KILL_STEALTH:	return(EV_KILL);
		case EV_DEPLOY:			return(EV_PRODUCED);
		default:				break;
	}
	return(EV_NONE);
}


// Orders and the answers to them; a profile's Events list never silences these.
bool Is_Command(EventType ev)
{
	switch (ev) {
		case EV_SELECT:
		case EV_SELECT_ALERT:
		case EV_SELECT_COMBAT:
		case EV_MOVE:
		case EV_GROUP_MOVE:
		case EV_ATTACK:
		case EV_GROUP_ATTACK:
		case EV_ESCORT:
		case EV_GARRISON:
		case EV_CAPTURE:
		case EV_DEPLOY:		return(true);
		default:			break;
	}
	return(false);
}


/*
**	The events whose lines may stand in for an event, nearest first. A command answered by a
**	voice that has no line of that exact kind falls to the sibling lines of the same speaker
**	(a Select with only SelectAlert lines, a Move with only GroupMove lines), never to another voice.
*/
int Event_Chain(EventType ev, EventType (&chain)[10])
{
	int count = 0;
	for (EventType e = ev; e != EV_NONE && count < 4; e = Fallback(e)) chain[count++] = e;
	if (count == 0) return(0);
	EventType const base = chain[count - 1];
	EventType extra[4];
	int extras = 0;
	switch (base) {
		case EV_SELECT:
			extra[extras++] = EV_SELECT_ALERT;
			extra[extras++] = EV_SELECT_COMBAT;
			break;
		case EV_MOVE:
			extra[extras++] = EV_GROUP_MOVE;
			extra[extras++] = EV_ESCORT;
			extra[extras++] = EV_GARRISON;
			extra[extras++] = EV_CAPTURE;
			break;
		case EV_ATTACK:
			extra[extras++] = EV_GROUP_ATTACK;
			break;
		default:
			break;
	}
	for (int i = 0; i < extras; i++) {
		bool known = false;
		for (int c = 0; c < count; c++) known = known || chain[c] == extra[i];
		if (!known) chain[count++] = extra[i];
	}
	return(count);
}

enum ContextType {
	CTX_IDLE,
	CTX_ALERT,
	CTX_SPOTTED,
	CTX_AFTER_KILL,
	CTX_COMBAT_OVER,
	CTX_COUNT
};

char const * const ContextNames[CTX_COUNT] = {"Idle", "Alert", "Spotted", "AfterKill", "CombatOver"};

enum {
	COND_VS_GDI = 1,
	COND_VS_NOD = 2,
	COND_NIGHT = 4
};

struct Line {
	std::string File;
	int Weight = 1;
	int Cond = 0;
};

struct VoiceSet {
	std::string Name;
	float Level = 1.0f;
	SideType Side = SIDE_NONE;
	std::vector<Line> Lines[EV_COUNT];
	std::deque<Line const *> Recent[EV_COUNT];
};

struct UnitEntry {
	std::string Type;
	SideType Side = SIDE_NONE;
};

struct ProfileType {
	std::string Name;
	std::vector<UnitEntry> Units;
	std::vector<std::pair<int, int>> Sets;	// Voice set, weight.
	unsigned long long Events = ~0ull;		// Allowed events, one bit each.
	int OriginalShare = -1;					// -1: the [General] value.
	bool Idle = false;
	bool Reactions = true;
};

struct Turn {
	int Set = -1;
	std::string File;
};

struct Conversation {
	int Context = CTX_IDLE;
	std::vector<Turn> Turns;
	int Weight = 1;
};

/*
**	Settings, with the plan's values as defaults. Times are milliseconds here.
*/
struct SettingsType {
	std::string Folder = "Chatter";
	float ResponseLevel = 1.0f;
	int OriginalShare = 50;
	int NoRepeat = 2;
	int ResponseHoldMs = 400;
	int GroupSize = 3;
	int AlertRange = 10;
	int CalmRadius = 10;
	int CalmTime = 15000;
	int Margin = 1;
	int AnnouncerGuardMs = 1500;
	float EnemyLevel = 0.7f;
	int NightLight = 65;

	float ReactLevel = 0.85f;
	int UnitGap = 20000;
	int GlobalGap = 4000;
	int ReactPerMinute = 8;
	int EventGap[EV_COUNT] = {};
	int Chance[EV_COUNT] = {};
	int SpottedCalmTime = 15000;
	int CombatOverDelay = 5000;
	int StreakWindow = 4000;
	int PanicRadius = 6;

	float IdleLevel = 0.6f;
	int IdleAfter = 20000;
	int UnitGapMin = 120000;
	int UnitGapMax = 300000;
	int IdleGlobalGap = 30000;
	int IdlePerMinute = 2;
	int MaxVoices = 1;
	int ConversationShare = 40;
	int ConversationGap = 90000;
	int PairRadius = 3;
	int TurnGapMin = 350;
	int TurnGapMax = 800;
	bool Enemies = true;
};

long long const NEVER = -1000000000LL;
int const ORIGINAL_VOICE = -2;	// A unit answering with its Tiberian Sun responses.

/*
**	What the module remembers about a unit, keyed by its object ID. Never saved.
*/
struct UnitState {
	long long Seen = 0;
	long long IdleSince = NEVER;
	long long NextIdle = 0;
	long long LastFire = NEVER;
	long long PrevFire = NEVER;
	long long LastDamage = NEVER;
	long long LastOrder = NEVER;
	long long LastReaction = NEVER;
	long long LastKill = NEVER;
	long long CrushAt = NEVER;
	long long TargetLostAt = NEVER;
	long long StillSince = NEVER;
	long long AlertStart = NEVER;
	long long AlertEnd = NEVER;
	long long EventAt[EV_COUNT];
	Coord LastPos;
	bool HadTarget = false;
	bool Alert = false;
	bool SaidAlert = false;
	bool AlertOverDue = false;
	bool CombatOverDone = true;
	int Rank = -1;

	UnitState(void) { for (long long & at : EventAt) at = NEVER; }
};

// A mobile object the player could see at the last scan. Pointers are only followed after Resolve.
struct Seen {
	TechnoClass * Ptr = NULL;
	int ID = 0;
	Coord At;
	HouseClass * House = NULL;
	SideType Side = SIDE_NONE;
	int Profile = -1;
	int Set = -1;
	bool Earshot = false;
	bool Friendly = false;
	bool Standing = false;
	bool Engaged = false;
	bool Infantry = false;
};

struct Shot {
	Coord At;
	long long Time;
};

struct Pending {
	int ID;
	EventType Event;
	int VsSide;				// Side named by the line's condition, if known.
	int VsID;				// Object whose side it is; it must still be visible when the line plays (0: none).
	long long Expires;
};

struct TurnPlay {
	TechnoClass * Ptr = NULL;
	int ID = 0;
	std::string File;
	float Level = 1.0f;
};

// An idle line or an exchange in progress, one turn at a time.
struct Talk {
	std::vector<TurnPlay> Turns;
	size_t Next = 0;
	long long NextAt = 0;
	long long Started = 0;
	bool Combat = false;		// A sighting or after-kill exchange: firing and being hit do not end it.
	int Handle = SpatialAudio::INVALID_EMITTER;
	TechnoClass * Ptr = NULL;
	int ID = 0;
};

// A reaction line playing at its speaker.
struct Speaking {
	int Handle = SpatialAudio::INVALID_EMITTER;
	TechnoClass * Ptr = NULL;
	int ID = 0;
};

struct OrderNote {
	int ID = 0;
	MissionType Mission = MISSION_NONE;
	bool Escort = false;
	bool Garrison = false;
	bool Capture = false;
	int TargetSide = SIDE_NONE;
	unsigned long At = 0;
};

bool _Loaded = false;
bool _LoadedFirestorm = false;
bool _SessionDirty = false;
bool _Available = false;
bool _SamplesChecked = false;
bool _HasSamples = false;
SettingsType _Set;
std::vector<VoiceSet> _Sets;
std::vector<ProfileType> _Profiles;
std::vector<Conversation> _Conversations;
std::unordered_map<unsigned long long, int> _ProfileCache;	// Type and side -> profile (-1: none).
std::unordered_map<unsigned long long, std::vector<std::pair<int, int>>> _Eligible;	// Type and profile -> voice sets that can answer every command the type has.

std::unordered_map<int, UnitState> _State;
std::vector<Seen> _Seen;
std::deque<Shot> _Shots;
std::vector<Pending> _Pending;
std::vector<Coord> _Fallen;			// Where own infantry died since the last scan.
std::deque<long long> _ReactionTimes;
std::deque<long long> _IdleTimes;
std::vector<Talk> _Talks;
Speaking _Reaction;
int _ResponseHandle = SpatialAudio::INVALID_EMITTER;
unsigned long _ResponseAt = 0;
OrderNote _Order;

long long _Clock = 0;				// Milliseconds of game time; stands still while the game does.
long long _LastScan = NEVER;
long long _LastReactionAt = NEVER;
long long _LastIdleAt = NEVER;
long long _LastConversationAt = NEVER;
long _LastFrame = -1;
unsigned long _LastTick = 0;
unsigned long _LastWall = 0;
unsigned long _SpokeAt = 0;
long long _PruneAt = 0;

unsigned _Seed = 0x9E3779B9u;

unsigned Rand32(void)
{
	_Seed ^= _Seed << 13;
	_Seed ^= _Seed >> 17;
	_Seed ^= _Seed << 5;
	return(_Seed);
}


int Rand_Range(int low, int high)
{
	if (high <= low) return(low);
	return(low + (int)(Rand32() % (unsigned)(high - low + 1)));
}


// A 32-bit integer finaliser: consecutive IDs give unrelated results.
unsigned Mix(unsigned x)
{
	x ^= x >> 16;
	x *= 0x85EBCA6Bu;
	x ^= x >> 13;
	x *= 0xC2B2AE35u;
	x ^= x >> 16;
	return(x);
}


unsigned Hash_Name(char const * name)
{
	unsigned h = 2166136261u;
	for (char const * c = name; c != NULL && *c != '\0'; c++) {
		h ^= (unsigned)toupper((unsigned char)*c);
		h *= 16777619u;
	}
	return(h);
}


std::string Trim(std::string const & s)
{
	size_t const a = s.find_first_not_of(" \t");
	if (a == std::string::npos) return(std::string());
	size_t const b = s.find_last_not_of(" \t");
	return(s.substr(a, b - a + 1));
}


std::vector<std::string> Split(std::string const & value, char separator)
{
	std::vector<std::string> parts;
	size_t at = 0;
	for (;;) {
		size_t const next = value.find(separator, at);
		std::string one = Trim(value.substr(at, next == std::string::npos ? std::string::npos : next - at));
		if (!one.empty()) parts.push_back(one);
		if (next == std::string::npos) break;
		at = next + 1;
	}
	return(parts);
}


int Event_From_Name(std::string const & name)
{
	for (int i = 0; i < EV_COUNT; i++) {
		if (_stricmp(EventNames[i], name.c_str()) == 0) return(i);
	}
	return(EV_NONE);
}


int Set_From_Name(std::string const & name)
{
	for (size_t i = 0; i < _Sets.size(); i++) {
		if (_stricmp(_Sets[i].Name.c_str(), name.c_str()) == 0) return((int)i);
	}
	return(-1);
}


SideType Side_From_Name(std::string const & name)
{
	if (_stricmp(name.c_str(), "GDI") == 0) return(SIDE_GDI);
	if (_stricmp(name.c_str(), "Nod") == 0) return(SIDE_NOD);
	if (_stricmp(name.c_str(), "Civ") == 0 || _stricmp(name.c_str(), "Civilian") == 0) return(SIDE_CIVILIAN);
	if (_stricmp(name.c_str(), "Mutant") == 0) return(SIDE_MUTANT);
	return(SIDE_NONE);
}


SideType Side_Of(HouseClass const * house)
{
	if (house == NULL || house->Class == NULL) return(SIDE_NONE);
	SideType const side = house->Class->Side;
	// Stock rules.ini gives the Nod house Side=GDI, so the house itself decides, as in taunt.cpp.
	if ((side == SIDE_GDI || side == SIDE_NONE) && (house->Class->House == HOUSE_BAD || house->ActLike == HOUSE_BAD)) return(SIDE_NOD);
	return(side);
}


int Seconds_To_Ms(CCINIClass & ini, char const * section, char const * entry, int value)
{
	return(std::max(0, (int)std::lround(ini.Get_Float(section, entry, value / 1000.0) * 1000.0)));
}


/// <summary>
/// Reads CHATTER.INI. A missing file leaves the feature off; a sample that cannot be found is
/// only discovered when it is first played, and is then skipped.
/// </summary>
void Load(void)
{
	_Loaded = true;
	_LoadedFirestorm = Addon_Enabled(ADDON_FIRESTORM);
	_Available = false;
	_Set = SettingsType();
	for (int i = 0; i < EV_COUNT; i++) _Set.Chance[i] = 100;
	_Sets.clear();
	_Profiles.clear();
	_Conversations.clear();
	_ProfileCache.clear();
	_Eligible.clear();
	_Seed ^= (unsigned)GetTickCount() * 2654435761u;
	if (_Seed == 0) _Seed = 0x9E3779B9u;

	CCFileClass file("CHATTER.INI");
	if (!file.Is_Available()) return;
	CCINIClass ini;
	if (!ini.Load(file, false)) return;

	char buffer[512];
	char const * const G = "General";
	if (ini.Get_String(G, "SampleFolder", _Set.Folder.c_str(), buffer, sizeof(buffer)) > 0) _Set.Folder = Trim(buffer);
	_Set.ResponseLevel = std::clamp((float)ini.Get_Float(G, "ResponseLevel", _Set.ResponseLevel), 0.0f, 4.0f);
	_Set.OriginalShare = std::clamp(ini.Get_Int(G, "OriginalShare", _Set.OriginalShare), 0, 100);
	_Set.NoRepeat = std::clamp(ini.Get_Int(G, "NoRepeat", _Set.NoRepeat), 0, 8);
	_Set.ResponseHoldMs = std::clamp(ini.Get_Int(G, "ResponseHoldMs", _Set.ResponseHoldMs), 0, 10000);
	_Set.GroupSize = std::max(2, ini.Get_Int(G, "GroupSize", _Set.GroupSize));
	_Set.AlertRange = std::clamp(ini.Get_Int(G, "AlertRange", _Set.AlertRange), 0, 64);
	_Set.CalmRadius = std::clamp(ini.Get_Int(G, "CalmRadius", _Set.CalmRadius), 0, 64);
	_Set.CalmTime = Seconds_To_Ms(ini, G, "CalmTime", _Set.CalmTime);
	_Set.Margin = std::clamp(ini.Get_Int(G, "Margin", _Set.Margin), 0, 20);
	_Set.AnnouncerGuardMs = std::clamp(ini.Get_Int(G, "AnnouncerGuardMs", _Set.AnnouncerGuardMs), 0, 20000);
	_Set.EnemyLevel = std::clamp((float)ini.Get_Float(G, "EnemyLevel", _Set.EnemyLevel), 0.0f, 4.0f);
	_Set.NightLight = std::clamp(ini.Get_Int(G, "NightLight", _Set.NightLight), 0, 200);

	char const * const R = "Reactions";
	_Set.ReactLevel = std::clamp((float)ini.Get_Float(R, "Level", _Set.ReactLevel), 0.0f, 4.0f);
	_Set.UnitGap = Seconds_To_Ms(ini, R, "UnitGap", _Set.UnitGap);
	_Set.GlobalGap = Seconds_To_Ms(ini, R, "GlobalGap", _Set.GlobalGap);
	_Set.ReactPerMinute = std::max(0, ini.Get_Int(R, "MaxPerMinute", _Set.ReactPerMinute));
	_Set.SpottedCalmTime = Seconds_To_Ms(ini, R, "SpottedCalmTime", _Set.SpottedCalmTime);
	_Set.CombatOverDelay = Seconds_To_Ms(ini, R, "CombatOverDelay", _Set.CombatOverDelay);
	_Set.StreakWindow = Seconds_To_Ms(ini, R, "StreakWindow", _Set.StreakWindow);
	_Set.PanicRadius = std::clamp(ini.Get_Int(R, "PanicRadius", _Set.PanicRadius), 0, 64);
	for (int i = 0; i < EV_COUNT; i++) {
		std::string key = std::string("EventGap.") + EventNames[i];
		_Set.EventGap[i] = Seconds_To_Ms(ini, R, key.c_str(), 0);
		key = std::string("Chance.") + EventNames[i];
		_Set.Chance[i] = std::clamp(ini.Get_Int(R, key.c_str(), 100), 0, 100);
	}

	char const * const I = "Idle";
	_Set.IdleLevel = std::clamp((float)ini.Get_Float(I, "Level", _Set.IdleLevel), 0.0f, 4.0f);
	_Set.IdleAfter = Seconds_To_Ms(ini, I, "IdleAfter", _Set.IdleAfter);
	_Set.UnitGapMin = Seconds_To_Ms(ini, I, "UnitGapMin", _Set.UnitGapMin);
	_Set.UnitGapMax = std::max(_Set.UnitGapMin, Seconds_To_Ms(ini, I, "UnitGapMax", _Set.UnitGapMax));
	_Set.IdleGlobalGap = Seconds_To_Ms(ini, I, "GlobalGap", _Set.IdleGlobalGap);
	_Set.IdlePerMinute = std::max(0, ini.Get_Int(I, "MaxPerMinute", _Set.IdlePerMinute));
	_Set.MaxVoices = std::clamp(ini.Get_Int(I, "MaxVoices", _Set.MaxVoices), 0, 4);
	_Set.ConversationShare = std::clamp(ini.Get_Int(I, "ConversationShare", _Set.ConversationShare), 0, 100);
	_Set.ConversationGap = Seconds_To_Ms(ini, I, "ConversationGap", _Set.ConversationGap);
	_Set.PairRadius = std::clamp(ini.Get_Int(I, "PairRadius", _Set.PairRadius), 0, 32);
	_Set.TurnGapMin = std::clamp(ini.Get_Int(I, "TurnGapMin", _Set.TurnGapMin), 0, 10000);
	_Set.TurnGapMax = std::clamp(ini.Get_Int(I, "TurnGapMax", _Set.TurnGapMax), _Set.TurnGapMin, 10000);
	if (ini.Get_String(I, "Enemies", "visible", buffer, sizeof(buffer)) > 0) _Set.Enemies = _stricmp(Trim(buffer).c_str(), "none") != 0;

	/*
	**	Voice sets: <Event>[.<Condition>...]=sample[:weight],...
	*/
	int const set_count = ini.Entry_Count("VoiceSets");
	for (int i = 0; i < set_count; i++) {
		char const * entry = ini.Get_Entry("VoiceSets", i);
		if (entry == NULL || ini.Get_String("VoiceSets", entry, "", buffer, sizeof(buffer)) <= 0) continue;
		VoiceSet set;
		set.Name = Trim(buffer);
		if (set.Name.empty() || Set_From_Name(set.Name) >= 0) continue;
		char const * s = set.Name.c_str();
		set.Level = std::clamp((float)ini.Get_Float(s, "Level", 1.0), 0.0f, 4.0f);
		if (ini.Get_String(s, "Side", "", buffer, sizeof(buffer)) > 0) set.Side = Side_From_Name(Trim(buffer));
		int const keys = ini.Entry_Count(s);
		for (int k = 0; k < keys; k++) {
			char const * key = ini.Get_Entry(s, k);
			if (key == NULL) continue;
			std::vector<std::string> parts = Split(key, '.');
			if (parts.empty()) continue;
			int const ev = Event_From_Name(parts[0]);
			if (ev == EV_NONE) continue;
			int cond = 0;
			bool known = true;
			for (size_t p = 1; p < parts.size(); p++) {
				if (_stricmp(parts[p].c_str(), "VsGDI") == 0) {
					cond |= COND_VS_GDI;
				} else if (_stricmp(parts[p].c_str(), "VsNod") == 0) {
					cond |= COND_VS_NOD;
				} else if (_stricmp(parts[p].c_str(), "Night") == 0) {
					cond |= COND_NIGHT;
				} else {
					known = false;
				}
			}
			if (!known || ini.Get_String(s, key, "", buffer, sizeof(buffer)) <= 0) continue;
			for (std::string const & one : Split(buffer, ',')) {
				Line line;
				std::string name = one;
				size_t const colon = one.find(':');
				if (colon != std::string::npos) {
					name = Trim(one.substr(0, colon));
					line.Weight = atoi(one.c_str() + colon + 1);
				}
				if (name.empty() || line.Weight <= 0) continue;
				line.File = _Set.Folder + "\\" + set.Name + "\\" + name + ".wav";
				line.Cond = cond;
				set.Lines[ev].push_back(line);
			}
		}
		_Sets.push_back(set);
	}

	/*
	**	Profiles: which unit types speak with which voice sets.
	*/
	int const prof_count = ini.Entry_Count("Profiles");
	for (int i = 0; i < prof_count; i++) {
		char const * entry = ini.Get_Entry("Profiles", i);
		if (entry == NULL || ini.Get_String("Profiles", entry, "", buffer, sizeof(buffer)) <= 0) continue;
		ProfileType prof;
		prof.Name = Trim(buffer);
		char const * s = prof.Name.c_str();
		if (ini.Get_String(s, "Units", "", buffer, sizeof(buffer)) > 0) {
			for (std::string const & one : Split(buffer, ',')) {
				UnitEntry unit;
				size_t const at = one.find('@');
				unit.Type = Trim(one.substr(0, at));
				if (at != std::string::npos) unit.Side = Side_From_Name(Trim(one.substr(at + 1)));
				if (!unit.Type.empty()) prof.Units.push_back(unit);
			}
		}
		int const listed = ini.Get_String(s, "VoiceSets", "", buffer, sizeof(buffer));
		if (listed > 0) {
			for (std::string const & one : Split(buffer, ',')) {
				size_t const colon = one.find(':');
				int const set = Set_From_Name(Trim(one.substr(0, colon)));
				int const weight = (colon == std::string::npos) ? 1 : atoi(one.c_str() + colon + 1);
				if (set >= 0 && weight > 0) prof.Sets.push_back(std::make_pair(set, weight));
			}
		}
		if (ini.Get_String(s, "Events", "", buffer, sizeof(buffer)) > 0) {
			prof.Events = 0;
			for (std::string const & one : Split(buffer, ',')) {
				int const ev = Event_From_Name(one);
				if (ev != EV_NONE) prof.Events |= 1ull << ev;
			}
		}
		prof.OriginalShare = std::clamp(ini.Get_Int(s, "OriginalShare", -1), -1, 100);
		prof.Idle = ini.Get_Bool(s, "Idle", prof.Idle);
		prof.Reactions = ini.Get_Bool(s, "Reactions", prof.Reactions);
// An empty VoiceSets= override (e.g. [User_REAPER], [User_CYBORG], [User_UMAGON], [User_SUBTANK]) is kept
		// when VoiceSets is explicitly blank so the unit keeps its stock voice rather than falling through.
		if (!prof.Units.empty() && (!prof.Sets.empty() || listed <= 0)) _Profiles.push_back(prof);
	}

	/*
	**	Conversations: Renegade's own exchanges, turn by turn.
	*/
	int const conv_count = ini.Entry_Count("Conversations");
	for (int i = 0; i < conv_count; i++) {
		char const * entry = ini.Get_Entry("Conversations", i);
		if (entry == NULL || ini.Get_String("Conversations", entry, "", buffer, sizeof(buffer)) <= 0) continue;
		std::string const name = Trim(buffer);
		char const * s = name.c_str();
		Conversation conv;
		conv.Context = -1;
		if (ini.Get_String(s, "Context", "Idle", buffer, sizeof(buffer)) > 0) {
			for (int c = 0; c < CTX_COUNT; c++) {
				if (_stricmp(Trim(buffer).c_str(), ContextNames[c]) == 0) conv.Context = c;
			}
		}
		conv.Weight = ini.Get_Int(s, "Weight", 1);
		bool good = conv.Context >= 0 && conv.Weight > 0;
		for (int t = 1; good && t <= 8; t++) {
			char key[16];
			snprintf(key, sizeof(key), "Turn%d", t);
			if (ini.Get_String(s, key, "", buffer, sizeof(buffer)) <= 0) break;
			std::vector<std::string> parts = Split(buffer, ',');
			Turn turn;
			if (parts.size() >= 2) turn.Set = Set_From_Name(parts[0]);
			if (turn.Set < 0) {
				good = false;
				break;
			}
			turn.File = _Set.Folder + "\\" + _Sets[turn.Set].Name + "\\" + parts[1] + ".wav";
			conv.Turns.push_back(turn);
		}
		if (good && conv.Turns.size() >= 2) _Conversations.push_back(conv);
	}

	_Available = !_Profiles.empty();
	DebugString("CHATTER: %d voice sets, %d profiles, %d conversations\n", (int)_Sets.size(), (int)_Profiles.size(), (int)_Conversations.size());
}


bool Ensure_Loaded(void)
{
	bool const firestorm = Addon_Enabled(ADDON_FIRESTORM);
	if (!_Loaded || _LoadedFirestorm != firestorm) {
		_SamplesChecked = false;
		_HasSamples = false;
		Load();
	}
	return(_Available);
}


bool Is_Deployed_Vehicle(TechnoClass const * techno)
{
	if (techno == NULL || techno->RTTI != RTTI_BUILDING) return(false);
	BuildingTypeClass const * btype = static_cast<BuildingClass const *>(techno)->Class;
	return(btype != NULL && DeployedVehicle::Is_Deployed_Vehicle_Flags(true, btype->UndeploysInto != NULL, btype->IsConstructionYard));
}


bool Has_Explicit_Profile(char const * type_name, SideType side)
{
	if (type_name == NULL || type_name[0] == '\0') return(false);
	for (ProfileType const & prof : _Profiles) {
		if (prof.Sets.empty()) continue;
		for (UnitEntry const & unit : prof.Units) {
			if (_stricmp(unit.Type.c_str(), type_name) != 0) continue;
			if (unit.Side != SIDE_NONE && unit.Side != side) continue;
			return(true);
		}
	}
	return(false);
}


SideType Voice_Side(TechnoClass const & techno)
{
	if (techno.ActLike == HOUSE_GOOD) return SIDE_GDI;
	if (techno.ActLike == HOUSE_BAD) return SIDE_NOD;
	return Side_Of(techno.House);
}


TechnoTypeClass const * Voice_Type_Of(TechnoClass const * techno)
{
	if (techno == NULL) return(NULL);
	if (Is_Deployed_Vehicle(techno)) {
		BuildingTypeClass const * btype = static_cast<BuildingClass const *>(techno)->Class;
		if (btype != NULL && techno->House != NULL && Has_Explicit_Profile(btype->Name(), Voice_Side(*techno))) {
			return(btype);
		}
		return(btype->UndeploysInto);
	}
	return(techno->TClass);
}


/// <summary>
/// The profile a unit speaks with, or -1. A side qualifier such as E1@GDI follows the unit through capture.
/// </summary>
int Profile_For(TechnoClass const * techno)
{
	if (techno == NULL || techno->House == NULL) return(-1);
	TechnoTypeClass const * type = Voice_Type_Of(techno);
	if (type == NULL) return(-1);
	SideType const side = Voice_Side(*techno);
	unsigned long long const key = ((unsigned long long)(uintptr_t)type << 8) | (unsigned long long)(side + 1);
	auto found = _ProfileCache.find(key);
	if (found != _ProfileCache.end()) return(found->second);

	int result = -1;
	for (size_t p = 0; p < _Profiles.size() && result < 0; p++) {
		for (UnitEntry const & unit : _Profiles[p].Units) {
			if (_stricmp(unit.Type.c_str(), type->Name()) != 0) continue;
			if (unit.Side != SIDE_NONE && unit.Side != side) continue;
			result = (int)p;
			break;
		}
	}
	_ProfileCache[key] = result;
	return(result);
}


// Does the voice have a line, of the exact kind or a sibling of the same speaker, for the command?
bool Answers_Command(VoiceSet const & set, EventType ev)
{
	EventType chain[10];
	int const count = Event_Chain(ev, chain);
	for (int i = 0; i < count; i++) {
		if (!set.Lines[chain[i]].empty()) return(true);
	}
	return(false);
}


/// <summary>
/// The voice sets of the profile that can answer every command the unit's type answers in the
/// original game (select, move, attack), with their weights. A voice that cannot is never assigned.
/// </summary>
std::vector<std::pair<int, int>> const & Eligible_Sets(TechnoTypeClass const * type, int profile)
{
	unsigned long long const key = ((unsigned long long)(uintptr_t)type << 8) | (unsigned long long)(profile & 0xFF);
	auto found = _Eligible.find(key);
	if (found != _Eligible.end()) return(found->second);

	std::vector<std::pair<int, int>> list;
	for (auto const & entry : _Profiles[profile].Sets) {
		VoiceSet const & set = _Sets[entry.first];
		if (type->VoiceSelect.Count() > 0 && !Answers_Command(set, EV_SELECT)) continue;
		if (type->VoiceMove.Count() > 0 && !Answers_Command(set, EV_MOVE)) continue;
		if (type->VoiceAttack.Count() > 0 && !Answers_Command(set, EV_ATTACK)) continue;
		list.push_back(entry);
	}
	return(_Eligible.emplace(key, list).first->second);
}


/// <summary>
/// The voice a unit speaks with for its whole life: a voice set index, or ORIGINAL_VOICE for the
/// Tiberian Sun responses (which have no reactions or chatter), or -1 for a unit without a profile.
/// It is worked out from the object's ID and type alone, so it is the same every time it is asked,
/// and after loading a save.
/// </summary>
int Voice_Set_For(TechnoClass const * techno, int profile)
{
	if (profile < 0) return(-1);
	ProfileType const & prof = _Profiles[profile];
	TechnoTypeClass const * type = Voice_Type_Of(techno);
	if (type == NULL) return(-1);
	std::vector<std::pair<int, int>> const & sets = Eligible_Sets(type, profile);
	int total = 0;
	for (auto const & set : sets) total += set.second;

	bool const has_original = type->VoiceSelect.Count() > 0 || type->VoiceMove.Count() > 0 || type->VoiceAttack.Count() > 0;
	int const share = prof.OriginalShare >= 0 ? prof.OriginalShare : _Set.OriginalShare;
	unsigned const seed = DeployedVehicle::Effective_Voice_Seed(techno->VoiceSeed, techno->ID);
	unsigned const h = Mix(seed ^ Hash_Name(type->Name()));
	if (total <= 0 || (has_original && (int)(h % 100) < share)) return(has_original ? ORIGINAL_VOICE : -1);
	int pick = (int)(Mix(h) % (unsigned)total);
	for (auto const & set : sets) {
		if (pick < set.second) return(set.first);
		pick -= set.second;
	}
	return(sets.back().first);
}


bool Is_Night(void)
{
	return(Scen != NULL && Scen->CurrentAmbientLight < _Set.NightLight);
}


/// <summary>
/// Picks a line for an event from a voice set, falling back along the event chain when the
/// set has none or the profile does not allow it. Lines naming a side play only against that
/// side, night lines only on a dark map. The set's last NoRepeat lines for the event are
/// skipped while there is anything else to say. A profile of -1 allows every event. A speaker
/// that is not infantry never draws on Capture or Garrison lines (an engineer's and a
/// soldier's). Returns NULL if there is nothing to say.
/// </summary>
Line const * Pick_Line(int set_index, int profile, EventType & ev, int vs, bool infantry = true)
{
	if (set_index < 0) return(NULL);
	VoiceSet & set = _Sets[set_index];
	unsigned long long const allowed = profile >= 0 ? _Profiles[profile].Events : ~0ull;
	bool const night = Is_Night();

	EventType chain[10];
	int const count = Event_Chain(ev, chain);
	for (int link = 0; link < count; link++) {
		EventType const e = chain[link];
		if ((allowed & (1ull << e)) == 0 && !Is_Command(e)) continue;
		if (!infantry && (e == EV_CAPTURE || e == EV_GARRISON)) continue;
		std::vector<Line const *> lines;
		auto gather = [&](int from) {
			for (Line const & line : set.Lines[from]) {
				if ((line.Cond & COND_VS_GDI) && vs != SIDE_GDI) continue;
				if ((line.Cond & COND_VS_NOD) && vs != SIDE_NOD) continue;
				if ((line.Cond & COND_NIGHT) && !night) continue;
				lines.push_back(&line);
			}
		};
		gather(e);
		// Flame and chemical kill lines only exist on the flame and chem units, whose kills are all of that kind.
		if (e == EV_KILL) {
			if (allowed & (1ull << EV_KILL_BURN)) gather(EV_KILL_BURN);
			if (allowed & (1ull << EV_KILL_CHEM)) gather(EV_KILL_CHEM);
		}
		if (lines.empty()) continue;

		std::deque<Line const *> & recent = set.Recent[e];
		std::vector<Line const *> fresh;
		for (Line const * line : lines) {
			if (std::find(recent.begin(), recent.end(), line) == recent.end()) fresh.push_back(line);
		}
		std::vector<Line const *> const & from = fresh.empty() ? lines : fresh;
		int total = 0;
		for (Line const * line : from) total += line->Weight;
		int pick = Rand_Range(0, std::max(total - 1, 0));
		Line const * chosen = from.back();
		for (Line const * line : from) {
			if (pick < line->Weight) {
				chosen = line;
				break;
			}
			pick -= line->Weight;
		}
		recent.push_back(chosen);
		while ((int)recent.size() > _Set.NoRepeat) recent.pop_front();
		ev = e;
		return(chosen);
	}
	return(NULL);
}


/// <summary>
/// The level of the voice bus: the effects volume on the same curve the stock responses get
/// from the old sound path, so added lines and original lines match at every setting.
/// </summary>
float Bus_Level(void)
{
	return(std::pow(std::clamp(Options.SoundVolume, 0.0f, 1.0f), 5.0f / 3.0f));
}


float Chatter_Volume(void)
{
	return(std::clamp(Options.ChatterVolume, 0.0f, 1.0f));
}


// Buildings (other than deployed vehicles) and civilians do not speak over the radio, so an ion storm leaves their lines clean.
bool Radio_User(TechnoClass const * techno)
{
	if (techno == NULL) return(false);
	if (techno->RTTI == RTTI_BUILDING && !Is_Deployed_Vehicle(techno)) return(false);
	return(!(techno->RTTI == RTTI_INFANTRY && ((InfantryClass const *)techno)->Class->IsCivilian));
}


/// <summary>
/// Is the object out of the local player's sight: gone, inside something, cloaked, disguised,
/// or under shroud or fog as drawn? Hidden objects are never voiced.
/// </summary>
bool Is_Hidden(TechnoClass const * techno)
{
	if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0) return(true);
	if (techno->Cloak != UNCLOAKED || techno->Visual_Character() != VISUAL_NORMAL) return(true);
	if (techno->In_Which_Layer() == LAYER_UNDERGROUND) return(true);
	Coord const at = techno->Center_Coord();
	return(Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at));
}


// On screen, or within Margin cells of its edge.
bool In_Earshot(Coord const & at)
{
	if (TacticalMap == NULL || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) return(false);
	Point2D pixel;
	TacticalMap->Coord_To_Pixel(at, pixel);
	int const margin = _Set.Margin * CELL_PIXEL_W * 2;
	Rect const shown = Camera_Zoom_Shown_Rect();	// The part of the view on screen (observerzoom.h).
	pixel -= Point2D(shown.X - TacticalRect.X, shown.Y - TacticalRect.Y);
	return(pixel.X >= -margin && pixel.Y >= -margin && pixel.X <= shown.Width + margin && pixel.Y <= shown.Height + margin);
}


// Ground distance in cells.
float Cells_Apart(Coord const & a, Coord const & b)
{
	float const dx = (float)(a.X - b.X);
	float const dy = (float)(a.Y - b.Y);
	return(std::sqrt(dx * dx + dy * dy) / (float)CELL_LEPTON_W);
}


/// <summary>
/// The object with this ID if it still exists, found without following any pointer that may
/// be stale. A pointer is only trusted when it is still in the game's list of objects.
/// </summary>
TechnoClass * Resolve(TechnoClass * ptr, int id)
{
	for (int i = 0; i < Technos.Count(); i++) {
		if (Technos[i] == ptr) return((ptr->ID == id && ptr->IsActive) ? ptr : NULL);
	}
	return(NULL);
}


TechnoClass * Find(int id)
{
	for (int i = 0; i < Technos.Count(); i++) {
		TechnoClass * techno = Technos[i];
		if (techno != NULL && techno->ID == id) return(techno->IsActive ? techno : NULL);
	}
	return(NULL);
}


bool Is_Enemy(HouseClass const * of, HouseClass const * other)
{
	if (of == NULL || other == NULL || of == other || of->Is_Ally(other)) return(false);
	if (Side_Of(other) == SIDE_CIVILIAN) return(false);
	// Civilians are wary of whoever the player is fighting, not of the player's own troops.
	if (Side_Of(of) == SIDE_CIVILIAN) return(PlayerPtr != NULL && other != PlayerPtr && !PlayerPtr->Is_Ally(other));
	return(true);
}


/// <summary>
/// The nearest object seen at the last scan that is an enemy of the house, within AlertRange
/// cells of the place. Gives its side through vs; returns false if there is none.
/// </summary>
bool Enemy_Near(HouseClass const * house, Coord const & at, int & vs)
{
	float best = (float)_Set.AlertRange;
	bool found = false;
	for (Seen const & s : _Seen) {
		if (!Is_Enemy(house, s.House)) continue;
		float const d = Cells_Apart(at, s.At);
		if (d <= best) {
			best = d;
			vs = s.Side;
			found = true;
		}
	}
	return(found);
}


// No shot the player could see within the radius for the given time.
bool Calm_At(Coord const & at, int radius, long long time)
{
	for (Shot const & shot : _Shots) {
		if (_Clock - shot.Time > time) continue;
		if (Cells_Apart(at, shot.At) > (float)radius) continue;
		if (Map.Is_Shrouded_Apparent(shot.At) || Map.Is_Fogged_Apparent(shot.At)) continue;
		return(false);
	}
	return(true);
}


void Queue(TechnoClass const * techno, EventType ev, int vs_side, int vs_id, long long life = 1500)
{
	if (_Pending.size() >= 24) _Pending.erase(_Pending.begin());
	_Pending.push_back(Pending{techno->ID, ev, vs_side, vs_id, _Clock + life});
}


void Prune_Times(std::deque<long long> & times)
{
	while (!times.empty() && _Clock - times.front() > 60000) times.pop_front();
}


void Stop_Talk(Talk & talk)
{
	Spatial.Stop(talk.Handle);
	talk.Handle = SpatialAudio::INVALID_EMITTER;
	talk.Turns.clear();
}


void Stop_Idle(void)
{
	for (Talk & talk : _Talks) Stop_Talk(talk);
	_Talks.clear();
}


void Stop_Reaction(void)
{
	Spatial.Stop(_Reaction.Handle);
	_Reaction = Speaking();
}


// Was any of the speakers given an order, hurt, or did any of them fire since the talk began?
bool Interrupted(Talk const & talk)
{
	for (TurnPlay const & turn : talk.Turns) {
		auto found = _State.find(turn.ID);
		if (found == _State.end()) continue;
		UnitState const & s = found->second;
		if (s.LastOrder >= talk.Started) return(true);
		if (!talk.Combat && (s.LastDamage >= talk.Started || s.LastFire >= talk.Started)) return(true);
	}
	return(false);
}


float Idle_Gain(int set, bool friendly)
{
	return(_Set.IdleLevel * _Set.ResponseLevel * _Sets[set].Level * Chatter_Volume() * (friendly ? 1.0f : _Set.EnemyLevel));
}


/// <summary>
/// Starts one of Renegade's exchanges of the given context with this unit as its first speaker,
/// when every other speaker in it is voiced by a different unit near it. Calm contexts want the
/// partners standing idle too. Returns false if no exchange can be cast here.
/// </summary>
bool Try_Conversation(int context, Seen const & first, bool friendly)
{
	if (first.Set < 0) return(false);
	bool const calm = context == CTX_IDLE || context == CTX_ALERT || context == CTX_COMBAT_OVER;

	std::vector<std::pair<int, std::vector<int>>> options;	// Conversation, cast (index into _Seen per turn, -1 the first speaker).
	int total = 0;
	for (size_t c = 0; c < _Conversations.size(); c++) {
		Conversation const & conv = _Conversations[c];
		if (conv.Context != context || conv.Turns.empty() || conv.Turns[0].Set != first.Set) continue;
		std::vector<int> cast(conv.Turns.size(), -2);
		bool ok = true;
		for (size_t t = 0; t < conv.Turns.size() && ok; t++) {
			int const want = conv.Turns[t].Set;
			if (want == first.Set) {
				cast[t] = -1;
				continue;
			}
			// The same speaker later in the exchange is the same unit.
			for (size_t earlier = 0; earlier < t; earlier++) {
				if (conv.Turns[earlier].Set == want) cast[t] = cast[earlier];
			}
			if (cast[t] != -2) continue;
			for (size_t i = 0; i < _Seen.size(); i++) {
				Seen const & s = _Seen[i];
				if (s.ID == first.ID || s.Set != want || !s.Earshot) continue;
				if (std::find(cast.begin(), cast.end(), (int)i) != cast.end()) continue;
				if (s.House != first.House && (first.House == NULL || !first.House->Is_Ally(s.House))) continue;
				if (Cells_Apart(s.At, first.At) > (float)_Set.PairRadius) continue;
				if (calm && (!s.Standing || s.Engaged)) continue;
				cast[t] = (int)i;
				break;
			}
			if (cast[t] == -2) ok = false;
		}
		if (!ok) continue;
		options.push_back(std::make_pair((int)c, cast));
		total += conv.Weight;
	}
	if (options.empty() || total <= 0) return(false);

	int pick = Rand_Range(0, total - 1);
	size_t chosen = options.size() - 1;
	for (size_t o = 0; o < options.size(); o++) {
		int const weight = _Conversations[options[o].first].Weight;
		if (pick < weight) {
			chosen = o;
			break;
		}
		pick -= weight;
	}
	Conversation const & conv = _Conversations[options[chosen].first];
	std::vector<int> const & cast = options[chosen].second;

	Talk talk;
	talk.Started = _Clock;
	talk.Combat = context == CTX_SPOTTED || context == CTX_AFTER_KILL;
	for (size_t t = 0; t < conv.Turns.size(); t++) {
		Seen const & who = (cast[t] < 0) ? first : _Seen[cast[t]];
		TurnPlay turn;
		turn.Ptr = who.Ptr;
		turn.ID = who.ID;
		turn.File = conv.Turns[t].File;
		turn.Level = Idle_Gain(conv.Turns[t].Set, friendly);
		talk.Turns.push_back(turn);
		auto found = _State.find(who.ID);
		if (found != _State.end()) found->second.NextIdle = _Clock + Rand_Range(_Set.UnitGapMin, _Set.UnitGapMax);
	}
	_Talks.push_back(talk);
	_LastConversationAt = _Clock;
	_LastIdleAt = _Clock;
	_IdleTimes.push_back(_Clock);
	return(true);
}


bool Idle_Room(void)
{
	if (_Set.MaxVoices <= 0 || (int)_Talks.size() >= _Set.MaxVoices) return(false);
	if (Is_Speaking() || GetTickCount() - _SpokeAt < (unsigned long)_Set.AnnouncerGuardMs) return(false);
	return(true);
}


/// <summary>
/// Plays the oldest reaction that is still due and allowed. Only the player's own units react,
/// one line at a time, within the per unit, per event, global and per minute limits.
/// </summary>
void Play_Pending(void)
{
	if (Spatial.Is_Active(_Reaction.Handle) || Spatial.Is_Active(_ResponseHandle)) return;
	Prune_Times(_ReactionTimes);

	for (size_t i = 0; i < _Pending.size(); ) {
		Pending const p = _Pending[i];
		if (_Clock > p.Expires) {
			_Pending.erase(_Pending.begin() + i);
			continue;
		}
		TechnoClass * techno = Find(p.ID);
		if (techno == NULL || techno->House != PlayerPtr) {
			_Pending.erase(_Pending.begin() + i);
			continue;
		}
		Coord const at = techno->Center_Coord();
		if (Is_Hidden(techno) || !In_Earshot(at)) {
			i++;
			continue;
		}
		// A new unit waits for the announcer's "unit ready" to finish.
		if (p.Event == EV_PRODUCED && (Is_Speaking() || GetTickCount() - _SpokeAt < 300)) {
			i++;
			continue;
		}
		_Pending.erase(_Pending.begin() + i);

		int const prof = Profile_For(techno);
		if (prof < 0 || !_Profiles[prof].Reactions) continue;
		UnitState & s = _State[p.ID];
		if (_Clock - s.LastReaction < _Set.UnitGap) continue;
		if (_Clock - s.EventAt[p.Event] < _Set.EventGap[p.Event]) continue;
		if (_Clock - _LastReactionAt < _Set.GlobalGap) continue;
		if ((int)_ReactionTimes.size() >= _Set.ReactPerMinute) continue;
		s.EventAt[p.Event] = _Clock;
		if (Rand_Range(0, 99) >= _Set.Chance[p.Event]) continue;

		int vs = p.VsSide;
		if (p.VsID != 0) {
			TechnoClass const * other = Find(p.VsID);
			if (other == NULL || Is_Hidden(other)) vs = SIDE_NONE;
		}
		int const set = Voice_Set_For(techno, prof);

		/*
		**	A sighting or a kill can open one of Renegade's exchanges instead, when the cast is
		**	standing together and idle chatter is on.
		*/
		bool const kill = p.Event >= EV_KILL && p.Event <= EV_KILL_CHEM;
		if (Options.IsIdleChatter && (p.Event == EV_ENEMY_SPOTTED || kill) && Idle_Room()
				&& _Clock - _LastConversationAt >= _Set.ConversationGap && Rand_Range(0, 99) < _Set.ConversationShare) {
			for (Seen const & seen : _Seen) {
				if (seen.ID != p.ID) continue;
				if (Try_Conversation(p.Event == EV_ENEMY_SPOTTED ? CTX_SPOTTED : CTX_AFTER_KILL, seen, true)) {
					s.LastReaction = _Clock;
					_LastReactionAt = _Clock;
					_ReactionTimes.push_back(_Clock);
					return;
				}
				break;
			}
		}

		EventType ev = p.Event;
		Line const * line = Pick_Line(set, prof, ev, vs, techno->RTTI == RTTI_INFANTRY);
		if (line == NULL) continue;
		float const gain = _Set.ReactLevel * _Set.ResponseLevel * _Sets[set].Level * Chatter_Volume();
		int const handle = Spatial.Play_Voice(line->File.c_str(), &at, gain, Radio_User(techno));
		if (handle == SpatialAudio::INVALID_EMITTER) continue;
		_Reaction.Handle = handle;
		_Reaction.Ptr = techno;
		_Reaction.ID = p.ID;
		s.LastReaction = _Clock;
		_LastReactionAt = _Clock;
		_ReactionTimes.push_back(_Clock);
		return;
	}
}


/// <summary>
/// Keeps the lines that are playing at their speakers, and stops a line (and the rest of its
/// exchange) when its speaker dies, is hidden, is given an order, is hurt or fires, or when
/// the announcer speaks. Starts the next turn of an exchange once the gap after the last is up.
/// </summary>
void Watch_Talk(void)
{
	if (Spatial.Is_Active(_Reaction.Handle)) {
		TechnoClass * techno = Resolve(_Reaction.Ptr, _Reaction.ID);
		if (techno == NULL || Is_Hidden(techno)) {
			Stop_Reaction();
		} else {
			Spatial.Move(_Reaction.Handle, techno->Center_Coord(), 1.0f);
		}
	}

	bool const announcer = Is_Speaking();
	for (size_t i = 0; i < _Talks.size(); ) {
		Talk & talk = _Talks[i];
		bool stop = announcer || Interrupted(talk);
		if (!stop && Spatial.Is_Active(talk.Handle)) {
			TechnoClass * techno = Resolve(talk.Ptr, talk.ID);
			if (techno == NULL || Is_Hidden(techno)) {
				stop = true;
			} else {
				Spatial.Move(talk.Handle, techno->Center_Coord(), 1.0f);
			}
		} else if (!stop) {
			if (talk.Next >= talk.Turns.size()) {
				_Talks.erase(_Talks.begin() + i);
				continue;
			}
			if (talk.Next > 0 && talk.NextAt == 0) talk.NextAt = _Clock + Rand_Range(_Set.TurnGapMin, _Set.TurnGapMax);
			if (_Clock >= talk.NextAt) {
				TurnPlay const & turn = talk.Turns[talk.Next];
				TechnoClass * techno = Resolve(turn.Ptr, turn.ID);
				if (techno == NULL || Is_Hidden(techno) || !In_Earshot(techno->Center_Coord())) {
					stop = true;
				} else {
					Coord const at = techno->Center_Coord();
					talk.Handle = Spatial.Play_Voice(turn.File.c_str(), &at, turn.Level, Radio_User(techno));
					if (talk.Handle == SpatialAudio::INVALID_EMITTER) {
						stop = true;
					} else {
						talk.Ptr = techno;
						talk.ID = turn.ID;
						talk.Next++;
						talk.NextAt = 0;
					}
				}
			}
		}
		if (stop) {
			Stop_Talk(talk);
			_Talks.erase(_Talks.begin() + i);
			continue;
		}
		i++;
	}
}


struct Candidate {
	int Seen;
	EventType Event;
	int Vs;
	float Score;
};


/// <summary>
/// Looks over every mobile object the player can see: notes what the player's own units are
/// doing for their reactions, and offers idle infantry and civilians on screen a slot to talk.
/// </summary>
void Scan(bool voices, bool idle)
{
	_Seen.clear();
	while (!_Shots.empty() && _Clock - _Shots.front().Time > 30000) _Shots.pop_front();

	auto look = [](TechnoClass * techno) {
		if (techno == NULL || Is_Hidden(techno)) return;
		Seen s;
		s.Ptr = techno;
		s.ID = techno->ID;
		s.At = techno->Center_Coord();
		s.House = techno->House;
		s.Side = Side_Of(techno->House);
		s.Profile = Profile_For(techno);
		s.Set = Voice_Set_For(techno, s.Profile);
		s.Earshot = In_Earshot(s.At);
		s.Friendly = techno->House == PlayerPtr || (PlayerPtr != NULL && PlayerPtr->Is_Ally(techno->House)) || s.Side == SIDE_CIVILIAN;
		s.Engaged = techno->TarCom != NULL;
		s.Infantry = techno->RTTI == RTTI_INFANTRY;
		if (s.Infantry) {
			InfantryClass const * inf = (InfantryClass const *)techno;
			bool const standing = inf->Doing == DO_STAND_READY || inf->Doing == DO_STAND_GUARD || inf->Doing == DO_PRONE || inf->Doing == DO_IDLE1 || inf->Doing == DO_IDLE2;
			s.Standing = standing && !s.Engaged && inf->NavCom == NULL;
		}
		_Seen.push_back(s);
	};
	for (int i = 0; i < Infantry.Count(); i++) look(Infantry[i]);
	for (int i = 0; i < Units.Count(); i++) look(Units[i]);
	for (int i = 0; i < Aircraft.Count(); i++) look(Aircraft[i]);
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b != NULL && b->Considered_Vehicle()) look(b);
	}

	/*
	**	A soldier near where one of the player's own fell calls it out.
	*/
	if (voices) {
		for (Coord const & fell : _Fallen) {
			Seen const * best = NULL;
			float nearest = 4.0f;
			for (Seen const & s : _Seen) {
				if (s.Profile < 0 || !s.Infantry || s.House != PlayerPtr) continue;
				float const d = Cells_Apart(fell, s.At);
				if (d <= nearest) {
					nearest = d;
					best = &s;
				}
			}
			if (best != NULL) Queue(best->Ptr, EV_ALLY_DOWN, SIDE_NONE, 0);
		}
	}
	_Fallen.clear();

	std::vector<Candidate> candidates;
	for (size_t i = 0; i < _Seen.size(); i++) {
		Seen const & seen = _Seen[i];
		if (seen.Profile < 0 || seen.Set < 0) continue;
		ProfileType const & prof = _Profiles[seen.Profile];
		UnitState & s = _State[seen.ID];
		s.Seen = _Clock;
		TechnoClass * techno = seen.Ptr;

		if (seen.Standing) {
			if (s.IdleSince == NEVER) s.IdleSince = _Clock;
		} else {
			s.IdleSince = NEVER;
		}

		/*
		**	The player's own units: a new target, a promotion, a damaged vehicle left standing.
		*/
		if (voices && seen.House == PlayerPtr && prof.Reactions) {
			TechnoClass const * target = (techno->TarCom != NULL) ? techno->TarCom->As_TechnoClass() : NULL;
			bool const has = target != NULL && !Is_Hidden(target) && Is_Enemy(techno->House, target->House);
			if (has && !s.HadTarget && _Clock - s.LastOrder > 5000 && _Clock - s.TargetLostAt >= _Set.SpottedCalmTime && _Clock - s.LastFire >= _Set.SpottedCalmTime) {
				Queue(techno, EV_ENEMY_SPOTTED, Side_Of(target->House), target->ID);
			}
			if (!has && s.HadTarget) s.TargetLostAt = _Clock;
			s.HadTarget = has;

			int const rank = techno->Veterancy.Is_Elite() ? 2 : (techno->Veterancy.Is_Veteran() ? 1 : 0);
			if (s.Rank >= 0 && rank > s.Rank) Queue(techno, EV_PROMOTED, SIDE_NONE, 0);
			s.Rank = rank;

			if (techno->RTTI == RTTI_UNIT || Is_Deployed_Vehicle(techno)) {
				bool const has_nav = (techno->RTTI == RTTI_UNIT) && (((FootClass const *)techno)->NavCom != NULL);
				bool const still = techno->TarCom == NULL && !has_nav && s.LastPos == seen.At;
				if (!still || techno->Get_Health_Ratio() > Rule->ConditionYellow) {
					s.StillSince = NEVER;
				} else if (s.StillSince == NEVER) {
					s.StillSince = _Clock;
				} else if (_Clock - s.StillSince >= 30000) {
					Queue(techno, EV_IDLE_DAMAGED, SIDE_NONE, 0);
					s.StillSince = _Clock;
				}
			}
		}
		s.LastPos = seen.At;

		/*
		**	Idle chatter: infantry and civilians on screen, own and allied always, enemies too
		**	unless the INI says not.
		*/
		if (!idle || !prof.Idle || !seen.Infantry || !seen.Earshot) continue;
		if (!seen.Friendly && !_Set.Enemies) continue;

		int vs = SIDE_NONE;
		bool const alert = Enemy_Near(seen.House, seen.At, vs);
		if (alert && !s.Alert) {
			s.Alert = true;
			s.AlertStart = _Clock;
			s.SaidAlert = false;
		} else if (!alert && s.Alert) {
			s.Alert = false;
			s.AlertEnd = _Clock;
			if (s.SaidAlert && s.LastFire < s.AlertStart) s.AlertOverDue = true;
		}
		if (s.AlertOverDue && (alert || _Clock - s.AlertEnd > 20000)) s.AlertOverDue = false;

		float score = (seen.House == PlayerPtr ? 1.0f : 0.0f) + (techno->IsSelected ? 2.0f : 0.0f) + (float)(Rand32() & 0xFF) / 512.0f;
		bool const civilian = seen.Side == SIDE_CIVILIAN || ((InfantryClass const *)techno)->Class->IsCivilian;

		if (civilian && !Calm_At(seen.At, _Set.PanicRadius, 3000)) {
			if (_Clock - s.EventAt[EV_PANIC] >= _Set.EventGap[EV_PANIC]) candidates.push_back(Candidate{(int)i, EV_PANIC, SIDE_NONE, score + 8.0f});
			continue;
		}
		if (!s.CombatOverDone && s.LastFire != NEVER) {
			long long const since = _Clock - s.LastFire;
			if (since > _Set.CombatOverDelay + 20000) {
				s.CombatOverDone = true;
			} else if (since >= _Set.CombatOverDelay && !alert && !seen.Engaged && Calm_At(seen.At, _Set.CalmRadius, _Set.CombatOverDelay)) {
				candidates.push_back(Candidate{(int)i, EV_COMBAT_OVER, SIDE_NONE, score + 6.0f});
				continue;
			}
		}
		// The false alarm follows its alert line, so it does not wait out the unit's gap.
		if (s.AlertOverDue && seen.Standing) {
			candidates.push_back(Candidate{(int)i, EV_ALERT_OVER, SIDE_NONE, score + 4.0f});
			continue;
		}
		if (!seen.Standing || s.IdleSince == NEVER || _Clock - s.IdleSince < _Set.IdleAfter || _Clock < s.NextIdle) continue;
		if (Calm_At(seen.At, _Set.CalmRadius, _Set.CalmTime)) {
			if (alert) {
				candidates.push_back(Candidate{(int)i, EV_IDLE_ALERT, vs, score + 2.0f});
			} else {
				candidates.push_back(Candidate{(int)i, EV_IDLE, SIDE_NONE, score});
			}
		}
	}

	/*
	**	One idle slot: the best candidate speaks, or opens an exchange with the units around it.
	*/
	if (!idle || candidates.empty() || !Idle_Room()) return;
	Prune_Times(_IdleTimes);
	if (_Clock - _LastIdleAt < _Set.IdleGlobalGap || (int)_IdleTimes.size() >= _Set.IdlePerMinute) return;
	std::sort(candidates.begin(), candidates.end(), [](Candidate const & a, Candidate const & b) { return(a.Score > b.Score); });

	for (Candidate const & c : candidates) {
		Seen const & seen = _Seen[c.Seen];
		UnitState & s = _State[seen.ID];
		int context = -1;
		if (c.Event == EV_IDLE) context = CTX_IDLE;
		if (c.Event == EV_IDLE_ALERT) context = CTX_ALERT;
		if (c.Event == EV_COMBAT_OVER) context = CTX_COMBAT_OVER;
		if (context >= 0 && _Clock - _LastConversationAt >= _Set.ConversationGap && Rand_Range(0, 99) < _Set.ConversationShare) {
			if (Try_Conversation(context, seen, seen.Friendly)) {
				if (c.Event == EV_IDLE_ALERT) s.SaidAlert = true;
				if (c.Event == EV_COMBAT_OVER) s.CombatOverDone = true;
				return;
			}
		}

		EventType ev = c.Event;
		Line const * line = Pick_Line(seen.Set, seen.Profile, ev, c.Vs);
		if (c.Event == EV_ALERT_OVER) s.AlertOverDue = false;
		if (c.Event == EV_COMBAT_OVER) s.CombatOverDone = true;
		if (line == NULL) continue;

		Talk talk;
		talk.Started = _Clock;
		TurnPlay turn;
		turn.Ptr = seen.Ptr;
		turn.ID = seen.ID;
		turn.File = line->File;
		turn.Level = Idle_Gain(seen.Set, seen.Friendly);
		talk.Turns.push_back(turn);
		_Talks.push_back(talk);

		if (c.Event == EV_IDLE_ALERT) s.SaidAlert = true;
		s.EventAt[c.Event] = _Clock;
		s.NextIdle = _Clock + Rand_Range(_Set.UnitGapMin, _Set.UnitGapMax);
		_LastIdleAt = _Clock;
		_IdleTimes.push_back(_Clock);
		return;
	}
}


// A vehicle whose unload order is a deploy: it becomes a building, sets up to fire or pulses.
bool Is_Deployer(TechnoClass const * techno)
{
	if (techno->RTTI != RTTI_UNIT) return(false);
	UnitTypeClass const * type = ((UnitClass const *)techno)->Class;
	return(type != NULL && (type->DeploysInto != NULL || type->IsDeployToFire || type->IsMobileEMP));
}


// Does the deployer set up to fight (artillery, Tick Tank, Juggernaut), rather than to work (MCV, sensor array)?
bool Deploys_To_Fight(TechnoClass const * techno)
{
	UnitTypeClass const * type = ((UnitClass const *)techno)->Class;
	if (type->IsDeployToFire) return(true);
	WeaponDataStruct const * weapon = type->Get_Weapon(0);
	return(weapon != NULL && weapon->Weapon != NULL);
}


void Silence(void)
{
	Stop_Idle();
	Stop_Reaction();
	_Pending.clear();
	_Fallen.clear();
}


bool Active(void)
{
	return(_Available && PlayerPtr != NULL && (Options.IsExtendedUnitVoices || Options.IsIdleChatter));
}

bool Comms_Filtered_Unit(TechnoClass const * techno)
{
	if (techno == NULL) return(false);
	if (techno->RTTI == RTTI_UNIT || techno->RTTI == RTTI_AIRCRAFT) return(true);
	if (techno->RTTI == RTTI_INFANTRY) {
		InfantryClass const * inf = static_cast<InfantryClass const *>(techno);
		if (inf->Class == NULL) return(false);
		if (inf->Class->IsCyborg || inf->Class->IsJumpJet) return(true);
		char const * name = inf->Class->Name();
		if (name != NULL) {
			static char const * const armored[] = {
				"E1", "E2", "E3", "GHOST", "RMBO", "SHOK", "TIBTROOP", "FLAMER", "JUMPJET", "CYBORG", "CYC2"
			};
			for (char const * n : armored) {
				if (_stricmp(name, n) == 0) return(true);
			}
		}
	}
	return(false);
}

}


void UnitChatter::Reset(void)
{
	if (Spatial.Available()) {
		Silence();
		Spatial.Stop(_ResponseHandle);
	}
	_ResponseHandle = SpatialAudio::INVALID_EMITTER;
	_State.clear();
	_Seen.clear();
	_Shots.clear();
	_Pending.clear();
	_Fallen.clear();
	_ReactionTimes.clear();
	_IdleTimes.clear();
	_Talks.clear();
	_Reaction = Speaking();
	_Order = OrderNote();
	_Clock = 0;
	_LastScan = NEVER;
	_LastReactionAt = NEVER;
	_LastIdleAt = NEVER;
	_LastConversationAt = NEVER;
	_LastFrame = -1;
	_SessionDirty = false;
	_ProfileCache.clear();
	_Eligible.clear();
	if (!_Loaded || _LoadedFirestorm != Addon_Enabled(ADDON_FIRESTORM)) {
		_Loaded = false;
		_SamplesChecked = false;
		_HasSamples = false;
	}
}


void UnitChatter::Update(void)
{
	unsigned long const wall = GetTickCount();
	if (wall - _LastTick < 100) return;
	_LastTick = wall;

	bool const voices = Options.IsExtendedUnitVoices;
	bool const idle = Options.IsIdleChatter;
	if ((!voices && !idle) || !Spatial.Available() || !ScenarioActive || PlayerPtr == NULL || TacticalMap == NULL || Debug_Map
			|| TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		if (_SessionDirty) UnitChatter::Reset();
		return;
	}

	/*
	**	A frame counter that has gone backwards, or jumped, means another game: nothing
	**	remembered still applies, and CHATTER.INI is read again.
	*/
	long const frame = (long)Frame;
	if (_LastFrame >= 0 && (frame < _LastFrame || frame - _LastFrame > TICKS_PER_SECOND * 60)) UnitChatter::Reset();
	if (!Ensure_Loaded()) return;
	_SessionDirty = true;
	Spatial.Set_Voice_Level(Bus_Level());

	// Back from a gap in updates (the window lost focus while the match ran on): queued reactions are stale.
	if (_LastFrame >= 0 && wall - _LastWall > 2000) _Pending.clear();
	bool const moving = _LastFrame >= 0 && frame != _LastFrame;
	if (moving) _Clock += std::min<unsigned long>(wall - _LastWall, 250);
	_LastWall = wall;
	_LastFrame = frame;
	if (Is_Speaking()) _SpokeAt = wall;

	if (!idle) Stop_Idle();
	if (!voices) {
		Stop_Reaction();
		_Pending.clear();
	}
	Watch_Talk();
	if (!moving) return;

	if (_Clock - _PruneAt > 30000 || _State.size() > 4096) {
		for (auto it = _State.begin(); it != _State.end(); ) {
			it = (_Clock - it->second.Seen > 60000 && _Clock - it->second.LastOrder > 60000) ? _State.erase(it) : std::next(it);
		}
		_PruneAt = _Clock;
	}

	if (_Clock - _LastScan >= 500) {
		_LastScan = _Clock;
		Scan(voices, idle);
	}
	if (voices) Play_Pending();
}


bool UnitChatter::Response(TechnoClass * techno, ResponseType kind)
{
	if (!Options.IsExtendedUnitVoices || techno == NULL || PlayerPtr == NULL || techno->House != PlayerPtr || !Spatial.Available()) return(false);
	if (!Ensure_Loaded()) return(false);
	int const prof = Profile_For(techno);
	int const set = Voice_Set_For(techno, prof);
	if (set < 0 || set == ORIGINAL_VOICE) return(false);

	unsigned long const wall = GetTickCount();
	bool const group = CurrentObject.Count() >= _Set.GroupSize;
	bool const ordered = _Order.ID == techno->ID && wall - _Order.At < 1000;
	UnitState const * state = NULL;
	auto found = _State.find(techno->ID);
	if (found != _State.end()) state = &found->second;

	EventType ev = EV_NONE;
	EventType backup = EV_NONE;
	int vs = SIDE_NONE;
	switch (kind) {
		case RESPONSE_SELECT:
			if (state != NULL && _Clock - state->LastFire < 3000) {
				ev = EV_SELECT_COMBAT;
			} else if (Enemy_Near(techno->House, techno->Center_Coord(), vs)) {
				ev = EV_SELECT_ALERT;
			} else {
				ev = EV_SELECT;
			}
			break;

		case RESPONSE_MOVE:
			ev = group ? EV_GROUP_MOVE : EV_MOVE;
			if (ordered) {
				switch (_Order.Mission) {
					case MISSION_MOVE:
					case MISSION_QMOVE:
					case MISSION_PATROL:
						break;
					case MISSION_GUARD_AREA:
						if (_Order.Escort) ev = EV_ESCORT;
						break;
					case MISSION_ENTER:
						ev = _Order.Garrison ? EV_GARRISON : (_Order.Capture ? EV_CAPTURE : EV_NONE);
						break;
					case MISSION_CAPTURE:
						ev = EV_CAPTURE;
						break;
					case MISSION_UNLOAD:
						// A deploy answers with Deploy, then Produced lines, then the order the deploy serves.
						if (Is_Deployer(techno)) {
							ev = EV_DEPLOY;
							if (Deploys_To_Fight(techno)) {
								backup = group ? EV_GROUP_ATTACK : EV_ATTACK;
							} else {
								backup = group ? EV_GROUP_MOVE : EV_MOVE;
							}
						} else if (Is_Deployed_Vehicle(techno)) {
							ev = group ? EV_GROUP_MOVE : EV_MOVE;
						} else {
							ev = EV_NONE;
						}
						break;
					default:
						// Unloading cargo, harvest, sabotage and the rest have no fitting lines.
						ev = EV_NONE;
						break;
				}
			}
			break;

		case RESPONSE_ATTACK:
			ev = group ? EV_GROUP_ATTACK : EV_ATTACK;
			if (ordered) vs = _Order.TargetSide;
			break;
	}
	// A unit with a Renegade voice stays silent rather than answer in the original voice.
	if (ev == EV_NONE) return(true);

	bool const infantry = techno->RTTI == RTTI_INFANTRY;
	Line const * line = Pick_Line(set, prof, ev, vs, infantry);
	if (line == NULL && backup != EV_NONE) {
		ev = backup;
		line = Pick_Line(set, prof, ev, vs, infantry);
	}
	if (line == NULL) return(true);

	if (Spatial.Is_Active(_ResponseHandle)) {
		if (wall - _ResponseAt < (unsigned long)_Set.ResponseHoldMs) return(true);
		Spatial.Stop(_ResponseHandle);
	}
	Spatial.Set_Voice_Level(Bus_Level());
	float flat_pan = 0.0f;
	if (Options.IsSpatialCommandVoices && TacticalMap != NULL) {
		float g = 0.0f, p = 0.0f;
		if (Spatial.Place(techno->Center_Coord(), g, p)) {
			flat_pan = std::clamp(p * 0.30f, -0.30f, 0.30f);
		}
	}
	bool const comms = Comms_Filtered_Unit(techno);
	int const handle = Spatial.Play_Voice(line->File.c_str(), NULL, _Set.ResponseLevel * _Sets[set].Level, Radio_User(techno), comms, flat_pan);
	if (handle == SpatialAudio::INVALID_EMITTER) return(false);
	_SessionDirty = true;
	_ResponseHandle = handle;
	_ResponseAt = wall;

	// The unit stops whatever it was chatting about to answer.
	for (size_t i = 0; i < _Talks.size(); i++) {
		if (_Talks[i].ID == techno->ID && Spatial.Is_Active(_Talks[i].Handle)) {
			Stop_Talk(_Talks[i]);
			_Talks.erase(_Talks.begin() + i);
			break;
		}
	}
	if (_Reaction.ID == techno->ID) Stop_Reaction();
	return(true);
}


void UnitChatter::Bombing_Run(HouseClass const * owner)
{
	if (!Options.IsExtendedUnitVoices || owner == NULL || owner != PlayerPtr || !Spatial.Available()) return;
	if (!Ensure_Loaded()) return;
	SideType const side = Side_Of(owner);

	std::vector<int> pilots;
	for (size_t i = 0; i < _Sets.size(); i++) {
		if (_Sets[i].Lines[EV_BOMBING_RUN].empty()) continue;
		if (_Sets[i].Side != SIDE_NONE && _Sets[i].Side != side) continue;
		pilots.push_back((int)i);
	}
	if (pilots.empty()) return;

	int const set = pilots[Rand_Range(0, (int)pilots.size() - 1)];
	EventType ev = EV_BOMBING_RUN;
	Line const * line = Pick_Line(set, -1, ev, SIDE_NONE);
	if (line == NULL) return;

	Spatial.Set_Voice_Level(Bus_Level());
	Spatial.Play_Voice(line->File.c_str(), NULL, _Set.ResponseLevel * _Sets[set].Level, true, true, 0.0f);
}


void UnitChatter::Note_Order(TechnoClass const * techno, MissionType mission, AbstractClass const * target, AbstractClass const * destination)
{
	if (techno == NULL || !(Options.IsExtendedUnitVoices || Options.IsIdleChatter)) return;
	if (!Ensure_Loaded()) return;
	_SessionDirty = true;
	_State[techno->ID].LastOrder = _Clock;

	_Order = OrderNote();
	_Order.ID = techno->ID;
	_Order.Mission = mission;
	_Order.At = GetTickCount();
	TechnoClass const * aim = (target != NULL) ? target->As_TechnoClass() : NULL;
	if (aim != NULL && aim != techno) {
		if (aim->House == techno->House || (techno->House != NULL && techno->House->Is_Ally(aim->House))) {
			_Order.Escort = mission == MISSION_GUARD_AREA;
		} else if (!Is_Hidden(aim)) {
			_Order.TargetSide = Side_Of(aim->House);
		}
	}
	TechnoClass const * into = (destination != NULL) ? destination->As_TechnoClass() : NULL;
	if (into != NULL && into->RTTI == RTTI_BUILDING) {
		BuildingClass const * building = (BuildingClass const *)into;
		_Order.Garrison = building->Class->CanBeOccupied;
		_Order.Capture = mission == MISSION_CAPTURE || (techno->RTTI == RTTI_INFANTRY && ((InfantryClass const *)techno)->Class->IsEngineer);
	}
}


void UnitChatter::Note_Fire(TechnoClass const * techno, AbstractClass const *)
{
	if (!Active() || techno == NULL) return;
	_SessionDirty = true;
	if (_Shots.size() >= 256) _Shots.pop_front();
	_Shots.push_back(Shot{techno->Center_Coord(), _Clock});

	int const prof = Profile_For(techno);
	if (prof < 0) return;
	UnitState & s = _State[techno->ID];
	s.PrevFire = s.LastFire;
	s.LastFire = _Clock;
	s.CombatOverDone = false;

	// A unit that keeps firing may shout; the chance and gap are applied when it plays.
	if (Options.IsExtendedUnitVoices && techno->House == PlayerPtr && _Clock - s.PrevFire < 3000
			&& _Clock - s.EventAt[EV_FIGHTING] >= _Set.EventGap[EV_FIGHTING] && _Clock - s.LastReaction >= _Set.UnitGap) {
		bool queued = false;
		for (Pending const & p : _Pending) queued = queued || (p.ID == techno->ID && p.Event == EV_FIGHTING);
		if (!queued) Queue(techno, EV_FIGHTING, SIDE_NONE, 0);
	}
}


void UnitChatter::Note_Damage(TechnoClass const * victim, TechnoClass const * source)
{
	if (!Active() || victim == NULL) return;
	_SessionDirty = true;
	auto found = _State.find(victim->ID);
	long long previous = NEVER;
	if (found != _State.end()) {
		previous = found->second.LastDamage;
		found->second.LastDamage = _Clock;
	}
	if (!Options.IsExtendedUnitVoices || source == NULL || source == victim || victim->House != PlayerPtr || victim->Strength <= 0) return;
	if (Profile_For(victim) < 0) return;
	UnitState & s = _State[victim->ID];
	s.LastDamage = _Clock;

	if (source->House == victim->House || victim->House->Is_Ally(source->House)) {
		Queue(victim, EV_FRIENDLY_FIRE, SIDE_NONE, 0);
		return;
	}
	if (victim->Get_Health_Ratio() <= Rule->ConditionYellow) {
		Queue(victim, EV_NEED_BACKUP, Side_Of(source->House), source->ID);
	} else if (_Clock - previous >= 15000) {
		Queue(victim, EV_UNDER_FIRE, Side_Of(source->House), source->ID);
	}
}


void UnitChatter::Note_Kill(TechnoClass const * victim, TechnoClass const * source)
{
	if (!Active() || victim == NULL || !Options.IsExtendedUnitVoices) return;
	_SessionDirty = true;
	if (victim->TClass != NULL && victim->TClass->IsInsignificant) return;

	if (victim->House == PlayerPtr && victim->RTTI == RTTI_INFANTRY && _Fallen.size() < 16) {
		_Fallen.push_back(victim->Center_Coord());
	}
	if (source == NULL || source == victim || source->House != PlayerPtr || PlayerPtr->Is_Ally(victim->House)) return;
	if (Profile_For(source) < 0) return;
	// A kill the player could not see is not called out: the line would tell what died there.
	Coord const at = victim->Center_Coord();
	if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at) || victim->Visual_Character() == VISUAL_HIDDEN) return;

	UnitState & s = _State[source->ID];
	EventType ev = EV_KILL;
	if (s.CrushAt == _Clock && victim->RTTI == RTTI_INFANTRY) {
		ev = EV_CRUSH;
	} else if (victim->RTTI == RTTI_BUILDING) {
		ev = EV_KILL_STRUCTURE;
	} else if (victim->RTTI == RTTI_UNIT || victim->RTTI == RTTI_AIRCRAFT) {
		ev = EV_KILL_VEHICLE;
	} else if (_Clock - s.LastKill <= _Set.StreakWindow) {
		ev = EV_KILL_STREAK;
	} else if (source->TClass != NULL && source->TClass->IsCloakable) {
		ev = EV_KILL_STEALTH;
	}
	s.LastKill = _Clock;
	Queue(source, ev, Side_Of(victim->House), 0);
}


void UnitChatter::Note_Crush(TechnoClass const * crusher)
{
	if (!Active() || crusher == NULL || crusher->House != PlayerPtr) return;
	_SessionDirty = true;
	_State[crusher->ID].CrushAt = _Clock;
}


void UnitChatter::Note_Produced(TechnoClass const * techno)
{
	if (!Active() || !Options.IsExtendedUnitVoices || techno == NULL || techno->House != PlayerPtr) return;
	if (Profile_For(techno) < 0) return;
	_SessionDirty = true;
	Queue(techno, EV_PRODUCED, SIDE_NONE, 0, 8000);
}


namespace {

struct BuildingSound {
	std::string File;
	float Level = 1.0f;
};

bool _BuildLoaded = false;
std::string _BuildFolder = "BuildingSounds";
float _BuildLevel = 1.0f;
unsigned long _BuildRepeat = 300;
unsigned long _BuildAt = 0;
bool _BuildPlayed = false;
std::unordered_map<std::string, BuildingSound> _BuildTypes;
std::unordered_map<std::string, BuildingSound> _BuildClasses;

std::string Upper_Name(char const * text)
{
	std::string out(text);
	for (char & c : out) c = (char)toupper((unsigned char)c);
	return(out);
}

void Load_Building_Table(CCINIClass & ini, char const * section, std::unordered_map<std::string, BuildingSound> & table)
{
	char buffer[256];
	int const count = ini.Entry_Count(section);
	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry(section, i);
		if (entry == NULL || ini.Get_String(section, entry, "", buffer, sizeof(buffer)) <= 0) continue;
		std::string value = Trim(buffer);
		BuildingSound sound;
		size_t const colon = value.find(':');
		if (colon != std::string::npos) {
			sound.Level = std::clamp((float)atof(value.c_str() + colon + 1), 0.0f, 4.0f);
			value = Trim(value.substr(0, colon));
		}
		if (_stricmp(value.c_str(), "none") != 0) sound.File = value;
		table[Upper_Name(entry)] = sound;
	}
}

void Load_Building_Select(void)
{
	_BuildLoaded = true;
	_BuildTypes.clear();
	_BuildClasses.clear();
	CCFileClass file("BUILDSEL.INI");
	if (!file.Is_Available()) return;
	CCINIClass ini;
	if (!ini.Load(file, false)) return;
	char buffer[256];
	if (ini.Get_String("General", "SampleFolder", _BuildFolder.c_str(), buffer, sizeof(buffer)) > 0) _BuildFolder = Trim(buffer);
	_BuildLevel = std::clamp((float)ini.Get_Float("General", "Level", _BuildLevel), 0.0f, 4.0f);
	_BuildRepeat = (unsigned long)std::clamp(ini.Get_Int("General", "RepeatMs", (int)_BuildRepeat), 0, 5000);
	Load_Building_Table(ini, "Types", _BuildTypes);
	Load_Building_Table(ini, "Classes", _BuildClasses);
}

char const * Building_Class_Name(BuildingTypeClass const * type)
{
	if (type->IsConstructionYard) return("yard");
	if (type->IsRefinery) return("refinery");
	if (type->IsWall) return("wall");
	if (type->IsGate) return("gate");
	if (type->SuperWeapon != SUPER_NONE) return("superweapon");
	if (type->IsHelipad || type->ToBuild == RTTI_AIRCRAFT) return("helipad");
	if (type->IsWeaponsFactory || type->ToBuild == RTTI_UNIT) return("factory");
	if (type->ToBuild == RTTI_INFANTRY) return("barracks");
	if (type->Power > 0) return("power");
	if (type->IsRadar) return("radar");
	if (type->IsPlug || type->IsThreatNode || type->IsSensorArray || type->IsCloakGenerator || type->IsArmory || type->IsHospital) return("tech");
	if (type->Get_Weapon(0)->Weapon != NULL) return("defence");
	return("other");
}

}


void UnitChatter::Building_Select(TechnoClass * techno)
{
	if (!Options.IsBuildingSelectSounds || techno == NULL || PlayerPtr == NULL || techno->House != PlayerPtr
			|| techno->What_Am_I() != RTTI_BUILDING || !Spatial.Available()) return;

	unsigned long const wall = GetTickCount();
	if (!_BuildLoaded) Load_Building_Select();
	if (_BuildPlayed && wall - _BuildAt < _BuildRepeat) return;

	BuildingClass * b = static_cast<BuildingClass *>(techno);
	BuildingTypeClass const * type = b->Class;
	if (type == NULL) return;
	auto found = _BuildTypes.find(Upper_Name(type->Name()));
	if (b->Considered_Vehicle() && found == _BuildTypes.end()) return;
	BuildingSound const * pick = NULL;
	if (found != _BuildTypes.end()) {
		pick = &found->second;
	} else {
		auto fallback = _BuildClasses.find(Upper_Name(Building_Class_Name(type)));
		if (fallback != _BuildClasses.end()) pick = &fallback->second;
	}
	if (pick == NULL || pick->File.empty()) return;

	_BuildPlayed = true;
	_BuildAt = wall;
	Spatial.Set_Voice_Level(Bus_Level());
	std::string const path = _BuildFolder + "\\" + pick->File + ".wav";
	Spatial.Play_Voice(path.c_str(), NULL, _BuildLevel * pick->Level, false);
}


bool UnitChatter::Preview_Line(PreviewType type, bool nod, std::string & file, float & gain, bool & radio)
{
	if (!Ensure_Loaded()) return(false);
	int const ev = type == PREVIEW_ORDER ? EV_MOVE : (type == PREVIEW_REACTION ? EV_ENEMY_SPOTTED : EV_IDLE);
	SideType const side = nod ? SIDE_NOD : SIDE_GDI;
	static unsigned _turn = 0;

	// The side's own voices first, then those of neither side, then the other's.
	for (int pass = 0; pass < 3; pass++) {
		for (VoiceSet const & set : _Sets) {
			int const rank = set.Side == side ? 0 : (set.Side == SIDE_NONE ? 1 : 2);
			if (rank != pass) continue;
			std::vector<Line> const & lines = set.Lines[ev];
			for (size_t i = 0; i < lines.size(); i++) {
				Line const & line = lines[(_turn + i) % lines.size()];
				if (line.Cond != 0 || !CCFileClass(line.File.c_str()).Is_Available()) continue;
				_turn++;
				file = line.File;
				gain = _Set.ResponseLevel * set.Level;
				if (type == PREVIEW_REACTION) gain *= _Set.ReactLevel * Chatter_Volume();
				if (type == PREVIEW_IDLE) gain *= _Set.IdleLevel * Chatter_Volume();
				radio = type != PREVIEW_IDLE;
				return(true);
			}
		}
	}
	return(false);
}


bool UnitChatter::Preview_Building(std::string & file, float & gain)
{
	if (!_BuildLoaded) Load_Building_Select();
	BuildingSound const * pick = NULL;
	auto found = _BuildClasses.find("POWER");
	if (found != _BuildClasses.end() && !found->second.File.empty()) pick = &found->second;
	for (auto const & one : _BuildTypes) {
		if (pick == NULL && !one.second.File.empty()) pick = &one.second;
	}
	if (pick == NULL) return(false);
	file = _BuildFolder + "\\" + pick->File + ".wav";
	gain = _BuildLevel * pick->Level;
	return(true);
}


bool UnitChatter::Has_Audio_Samples(void)
{
	if (!Ensure_Loaded()) return(false);
	if (!_Available) return(false);
	if (_SamplesChecked) return(_HasSamples);
	_SamplesChecked = true;
	_HasSamples = false;
	for (VoiceSet const & set : _Sets) {
		for (int ev = 0; ev < EV_COUNT; ev++) {
			if (set.Lines[ev].empty()) continue;
			CCFileClass probe(set.Lines[ev][0].File.c_str());
			if (probe.Is_Available()) {
				_HasSamples = true;
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Records every voice line, conversation turn and building sound the tables name (audiolog.h).
/// </summary>
void UnitChatter::Log_Requests(void)
{
	Ensure_Loaded();
	DebugString("AUDIOREQ count chatter-sets %d\n", (int)_Sets.size());
	for (VoiceSet const & set : _Sets) {
		for (int event = 0; event < EV_COUNT; event++) {
			for (Line const & line : set.Lines[event]) Audio_Log_Request("chatter", line.File.c_str());
		}
	}
	for (Conversation const & talk : _Conversations) {
		for (Turn const & turn : talk.Turns) Audio_Log_Request("chatter", turn.File.c_str());
	}
	if (!_BuildLoaded) Load_Building_Select();
	for (auto const & one : _BuildTypes) {
		if (!one.second.File.empty()) Audio_Log_Request("building", (_BuildFolder + "\\" + one.second.File + ".wav").c_str());
	}
	for (auto const & one : _BuildClasses) {
		if (!one.second.File.empty()) Audio_Log_Request("building", (_BuildFolder + "\\" + one.second.File + ".wav").c_str());
	}
}
