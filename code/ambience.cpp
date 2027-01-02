/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "ambience.h"
#include "announceduckgame.h"
#include "birdmath.h"
#include "gpubirds.h"
#include "gpucrowds.h"

#include "_infantr.h"
#include "aircraft.h"
#include "atmosphere.h"
#include "audioengine.h"
#include "building.h"
#include "builtype.h"
#include "collapsefx.h"
#include "factory.h"
#include "fxaudio.h"
#include "airctype.h"
#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "audio.h"
#include "ccfile.h"
#include "ccini.h"
#include "clockface.h"
#include "creekset.h"
#include "dsaudio.h"
#include "cell.h"
#include "dbgprint.h"
#include "envsound.h"
#include "globals.h"
#include "goptions.h"
#include "hud.h"
#include "house.h"
#include "houstype.h"
#include "hudaudiologic.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "latgensets.h"
#include "lifesound.h"
#include "mapgen.h"
#include "mechprint.h"
#include "movie.h"
#include "narrowhigh.h"
#include "observerzoom.h"
#include "overlay.h"
#include "overtype.h"
#include "railfx.h"
#include "railtraffic.h"
#include "roadtraffic.h"
#include "simcrowd.h"
#include "reversemove.h"
#include "scenario.h"
#include "shellscreen.h"
#include "spatialaudio.h"
#include "tactical.h"
#include "terrain.h"
#include "terrtype.h"
#include "theme.h"
#include "tibflora.h"
#include "tiberium.h"
#include "trafficsignal.h"
#include "tube.hh"
#include "unit.h"
#include "unitactivity.h"
#include "unitchatter.h"
#include "unittype.h"
#include "urbandirector.h"
#include "vein.h"
#include "vox.h"
#include "voc.h"
#include "amphibfxmath.h"
#include "watersplash.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>


namespace {

/*
**	The kinds of ground the layer tells apart. Footsteps, crawling, troop loops and the
**	surface sound under a vehicle each have a profile per surface, named <Kind>_<Surface>
**	in SPATIAL.INI (Step_Grass, Tread_Concrete, ...).
*/
enum SurfaceType {
	SURF_GRASS,
	SURF_DIRT,
	SURF_MUD,
	SURF_CONCRETE,
	SURF_STONE,
	SURF_METAL,
	SURF_WOOD,
	SURF_SNOW,
	SURF_ICE,
	SURF_WATER,
	SURF_TIBERIUM,
	SURF_SAND,
	SURF_VEIN,						// Organic vein growth, heard over the ground beneath it.
	SURF_COUNT
};
char const * const _SurfaceName[SURF_COUNT] = {
	"Grass", "Dirt", "Mud", "Concrete", "Stone", "Metal", "Wood", "Snow", "Ice", "Water", "Tiberium", "Sand", "Vein"
};

/*
**	What a vehicle type sounds like: an engine loop, optional one-shots for pulling away and
**	for shutting down, a pitch multiplier so one sample can serve several sizes, and whether
**	it runs on tracks or wheels (which picks the surface sound under it).
*/
struct UnitSound {
	std::string Loop;
	std::string Start;
	std::string Stop;
	float Pitch = 1.0f;
	char Ground = 0;				// 'T' tracked, 'W' wheeled, 'H' rotorcraft, 'J' jet, 0 none.
	std::string Under;				// Loop heard instead of the engine while it is burrowed.
};

/*
**	A walker (mech) has no engine loop: it is heard by its footfalls, timed from its walk
**	animation, with an optional quiet accent (air brake, hydraulics) on every other step.
*/
struct WalkerSound {
	std::string Step;
	float Pitch = 1.0f;
	float Gain = 1.0f;
	std::string Accent;
};

/*
**	What an infantry type's steps sound like when they differ from the ordinary ones:
**	a fixed profile (cyborgs step the same on any ground), a pitch and a level.
*/
struct InfantrySound {
	std::string Fixed;				// Empty: use the surface's own step profile.
	float Pitch = 1.0f;
	float Gain = 1.0f;
	std::string Accent;				// Quiet servo played on every other step.
	std::string Idle;				// Heard now and then while the unit stands still.
	bool Silent = false;
};

struct Track {
	long Active = -1000000;			// Game frame it was last active.
	long Seen = 0;
	bool Parked = true;				// Fully idle; the next move plays the start sound.
	bool StopPlayed = true;
	bool Under = false;				// Was burrowed when last seen.
	bool Unloading = false;			// A harvester that has already been heard docking.
};

struct StepTrack {
	int Counter = 0;
	int LeaderId = -1;
	long JoinedAt = 0;
	int Phase = -1;					// Which half of the walk cycle it was in.
	int Landed = -1;				// A walker drawn as a model: the last footfall heard of (MechPrint::Last_Footfall),
	bool Owed = false;				// a step is due with the next one,
	bool Accent = false;			// and it has the accent.
	unsigned long LastCrawl = 0;
	long Seen = 0;
	bool Air = false;				// Jumpjet infantry: was airborne when last seen.
	bool AirKnown = false;
	unsigned long IdleSince = 0;	// When it came to a stand (0 = moving or busy).
	unsigned long IdleNext = 0;		// Earliest time its next idle sound may play.
};

struct IdleSpot {
	InfantryClass * Unit;
	InfantrySound const * Def;
	Coord Pos;
	float Score;
	float Side;
};

struct Voice {
	int Handle = SpatialAudio::INVALID_EMITTER;
	int Id = -1;					// What it is playing; a change restarts it.
	bool Kept = false;
};
typedef std::unordered_map<void const *, Voice> VoiceMap;

struct Cluster {
	FootClass * Leader;
	int Sound;
	Coord Pos;
	float Intensity;
	float Level;
	float GainMul = 1.0f;
	float PitchMul = 1.0f;
	int Count;
	float Score;
	int Surface;
	bool Under;						// Burrowed: the rumble is heard, not the engine.
	int Work;						// A harvester on the spot: 1 harvesting, 2 unloading at the refinery, 0 neither.
};

struct PendingStep {
	unsigned long Start;
	unsigned Delay;
	int Sound;
	Coord Pos;
	float Gain, Pitch;
	bool Accent;
};
std::vector<PendingStep> _PendingSteps;

struct Stride {
	int Cycle;
	FootClass * Leader;
	int Sound;						// Index into _Walkers.
	Coord Pos;
	int Count;
	float Score;
	float Side;
	int Phase;
};

struct Squad {
	InfantryClass * Leader;
	int Sound;						// Index into _InfSounds, or -1 for ordinary steps.
	bool Crawl;
	Coord Pos;
	int Count;
	float Score;
	float Side;
	int Surface;
	int Under;						// Ground beneath the vein growth when Surface is SURF_VEIN, else Surface.
};

bool _Loaded = false;
std::vector<UnitSound> _Sounds;
std::unordered_map<std::string, int> _ByType;			// Vehicle type name -> index into _Sounds.
std::vector<InfantrySound> _InfSounds;
std::unordered_map<std::string, int> _InfByType;		// Infantry type name -> index into _InfSounds.
std::unordered_map<void const *, int> _TypeCache;		// Type object -> index, or -1.
std::unordered_map<void const *, Track> _Tracks;
std::unordered_map<void const *, StepTrack> _Steps;
struct WaterEntry {
	bool InWater = false;
	long Seen = 0;
	unsigned long LastSplashMs = 0;
	Coord LastPos = COORD_NONE;
};
// Keyed by packed (RTTI << 32 | ID) rather than pointer to stay deterministic / SimLint-clean.
std::unordered_map<uint64_t, WaterEntry> _WaterEntries;
long _WaterPruneFrame = -1;
VoiceMap _Engines;					// Engine loops, by group leader.
VoiceMap _Grounds;					// Tread and roll loops under them.
VoiceMap _Troops;					// Troop loops for large infantry groups.
VoiceMap _AirEngines;				// Aircraft engine loops.
VoiceMap _Columns;					// The extra mass of a tank column or a flight of helicopters.
VoiceMap _Jets;						// Jumpjet infantry in flight.
VoiceMap _Weather;					// Rain, wind and ion storm beds.
VoiceMap _Base;						// Buildings that are doing something.
VoiceMap _Monsters;					// The low idle of veinhole monsters near the view.
int _BaseVoices = 3;				// Most buildings heard at once.
int _LowPower = -1;					// Whether the player was short of power when last looked at (-1 = not yet).
int _LowPowerLoop = SpatialAudio::INVALID_EMITTER;
int _BattleBedHandle = SpatialAudio::INVALID_EMITTER;
FxAudio::ImpactLimiter _ImpactLimiter;
FxAudio::BattleBedState _BattleBed;
std::unordered_map<unsigned, int> _CrashLoops;
std::unordered_map<unsigned, int> _FireVoices;
std::unordered_map<unsigned, int> _EnvTreeExtra;
Coord _ThunderCoord;
bool _HasThunderCoord = false;
unsigned long _LastIdleMoveMs = 0;
unsigned long _LastRuinsCreakMs = 0;
unsigned long _LastTurretServoMs = 0;
unsigned long _LastBattleMs = 0;
float _CaveShare = 0.0f;

unsigned long Wall_Ms(void)
{
	return(GetTickCount());
}

struct TrainTrack {
	bool Known = false;
	bool InLocalRadar = false;
	int Tube = TUBE_NONE;
	float LastSpeed = 0.0f;
	bool HasHorn = false;
	unsigned long LastHornMs = 0;
	bool HasBrake = false;
	unsigned long LastBrakeMs = 0;
	long Seen = 0;
};
std::unordered_map<uint32_t, TrainTrack> _TrainTracks;
RailFX::EventLimiter _RailLimiter;

struct CrossingBellVoice {
	int Handle = SpatialAudio::INVALID_EMITTER;
	Coord At = COORD_NONE;
	unsigned long LastTriggerMs = 0ul;
	unsigned long FadeStartMs = 0ul;
	bool FadingOut = false;
	bool Kept = false;
};
// Keyed by packed cell coordinates (never pointers, SimLint-clean).
std::unordered_map<uint64_t, CrossingBellVoice> _CrossingBells;
std::unordered_map<uint64_t, long> _LastCrosswalkChimeFrame;
unsigned long _LastRoadMs[9] = { 0, 0, 0, 0, 0, 0, 0, 0, 0 };

struct Happening {
	int Kind;
	Coord At;
};
constexpr int EVENT_TRAIN_STATION_CHIME = 100;	// Internal station departure/arrival melody event (no ambience.h change).
std::vector<Happening> _Events;		// Queued by Ambience::Event, played on the next update.
unsigned long _LastCollapse = 0;
LifeSound::Limiter _LifeLimiter;
int _FlashSeen = -1;				// Last lightning flash that was answered.
unsigned long _ThunderAt = 0;		// When the roll after a flash is due (0 = none).
unsigned _WeatherSeed = 0x9E3779B9u;
float _WeatherLevel = 1.0f;			// Trim for the weather beds.
float _MuffleMax = 0.8f;			// How dull the thick of a dust storm or blizzard makes everything.
int _CollapseGap = 1500;			// Milliseconds between collapse sounds.
std::vector<WalkerSound> _Walkers;
std::unordered_map<std::string, int> _WalkByType;		// Walker type name -> index into _Walkers.
std::unordered_map<void const *, int> _WalkCache;

int _VehicleVoices = 6;				// Most engine loops heard at once.
int _MergeRadius = 5 * 256;			// Same-sounding vehicles this close (leptons) share one voice.
int _ScreenMargin = 500;			// Pixels past the view edge beyond which nothing is started.
float _GroupStep = 0.2f;			// Level gained per doubling of a group's size.
float _GroupMax = 1.6f;				// ... up to this ceiling.
float _EnemyLevel = 0.8f;			// Level of visible units that are not the player's or an ally's.
int _OneShotGap = 400;				// Milliseconds between start/stop one-shots.
int _StepVoices = 4;				// Most infantry groups heard stepping at once.
int _StepMergeRadius = 3 * 256;		// Infantry this close share their steps.
int _StepMargin = 150;				// Steps are only played this close to the view.
int _CrowdSize = 6;					// A group this large switches to a troop loop.
int _CrawlGap = 1100;				// Milliseconds between crawl sounds of one group.
float _GroundLevel = 1.0f;			// Trim for the tread/roll layer.
int _AirVoices = 3;					// Most aircraft engine loops heard at once.
int _WalkerVoices = 3;				// Most walker groups heard stepping at once.
int _JetVoices = 2;					// Most jumpjet groups heard at once.
int _ColumnSize = 5;				// Tracked vehicles together that add the column loop.
int _FlightSize = 4;				// Rotorcraft together that add the flight loop.
float _ColumnLevel = 0.8f;			// Trim for the column and flight loops.
float _AccentLevel = 0.4f;			// Level of a walker's accent against its step.
int _IdleVoices = 2;				// Most infantry idle sounds started in one scan.
int _IdleMergeRadius = 4 * 256;		// Standing infantry this close take turns at their idle sound.
int _IdleMargin = 100;				// Idle sounds are only played this close to the view.
int _IdleAfterMs = 8000;			// Standing still this long before the first idle sound.
int _IdleMinGapMs = 12000;			// Shortest and longest wait between one unit's idle sounds.
int _IdleMaxGapMs = 40000;
int _IdleGlobalGapMs = 2500;		// Shortest wait between any two infantry idle sounds.
float _IdleLevel = 0.35f;			// Trim for infantry idle sounds.
unsigned long _LastIdleAt = 0;
unsigned _IdleSeed = 0x517CC1B7u;	// Presentation only; the simulation's random numbers are never used.

/*
	Environment: the terrain's own sounds. A coarse grid of blocks over the map holds how much
	water, Tiberium, contaminated ground and biome terrain each block shows the player; the few
	strongest groups of blocks near the view are heard, with zoomed-in detail layers layered on top.
*/
char const * const _EnvProfile[EnvSound::KIND_COUNT] = {
	"Env_Shore", "Env_River", "Env_Sea", "Env_Fall", "Env_Tiberium", "Env_TiberiumBlue",
	"Env_Vein", "Env_Veinhole", "Env_Flora", "Env_Mold",
	"Env_Swamp", "Env_Cave", "Env_TreesDay", "Env_Ice", "Env_Sand", "Env_UrbanDay", "Env_Shrine"
};
char const * const _EnvFamilyName[EnvSound::FAMILY_COUNT] = { "Water", "Fall", "Tiberium", "Contaminated", "Biome" };
uint16_t const ENV_VOID = 0xFFFF;		// Static code of a place with no cell.
uint16_t const ENV_POISONED = 0x0100;	// Static flag: a poisoned ground tile (crystal, blue mold).
uint16_t const ENV_SWAMP = 0x0200;		// Static flag: a swamp / green-goop tile.
uint16_t const ENV_CAVE = 0x0400;		// Static flag: a water cave mouth tile.
uint16_t const ENV_ICE = 0x0800;		// Static flag: a snow-theater ice sheet tile.
uint16_t const ENV_SAND = 0x1000;		// Static flag: a desert sand tile.
uint16_t const ENV_CREEK = 0x2000;		// Static flag: a piece of a creek, small water.
uint16_t const ENV_MOUNTAIN = 0x4000;	// Static flag: a cell of a mountain a fall or a spring runs down.

struct EnvMap {
	bool Built = false;
	std::string Name;				// What it was built for; a different map rebuilds it.
	Rect Area;
	int Theater = -1;
	int X0 = 0;						// The box of the map's cells.
	int Y0 = 0;
	int W = 0;
	int H = 0;
	int BW = 0;						// Size of the block grid.
	int BH = 0;
	std::vector<uint16_t> Static;	// Per cell of the box: water kind (low byte), static terrain flags, or ENV_VOID.
	std::vector<EnvSound::Block> Blocks;
	uint32_t Update = 0;
};
EnvMap _EnvMap;
std::array<std::vector<EnvSound::Voice>, EnvSound::FAMILY_COUNT> _EnvVoice;
VoiceMap _EnvSounds;				// Environment beds, by voice.
VoiceMap _EnvLayers;				// Surf and flies added on top of a bed.
VoiceMap _EnvDetails;				// Zoomed-in radiation scintillation and coastal gull layers.
std::unordered_map<void const *, EnvSound::Plant> _PlantCache;
std::vector<std::string> _EnvFlora = { "FONA" };	// Terrain type name prefixes heard as Tiberium flora.
std::vector<std::string> _TheaterFlora;	// More of them, named by the loaded theater.
int _EnvCap[EnvSound::FAMILY_COUNT] = { 2, 1, 2, 1, 2 };
float _EnvLevel[EnvSound::FAMILY_COUNT] = { 1.0f, 1.0f, 1.0f, 1.0f, 0.7f };
float _EnvHalf[EnvSound::FAMILY_COUNT] = { 40.0f, 4.0f, 24.0f, 12.0f, 24.0f };
EnvSound::Tuning _EnvTuning;
int _EnvBlockCells = 8;
int _EnvMergeBlocks = 2;
int _EnvRefreshBlocks = 32;
int _EnvChannelCells = 6;
int _EnvSurfCells = 40;
float _EnvSurfLevel = 0.5f;
int _EnvFliesCells = 30;
float _EnvFliesLevel = 0.35f;
float _EnvIonBoost = 1.25f;
float _EnvTibRadLevel = 0.85f;
float _EnvChemRadLevel = 0.75f;
float _EnvGullsLevel = 0.50f;
unsigned long _EnvLastMs = 0;

unsigned long _LastScan = 0;
unsigned long _LastOneShot = 0;
long _LastFrame = -1;
unsigned long _FrameMovedAt = 0;
long _PruneFrame = 0;


std::string Upper(std::string s)
{
	for (char & c : s) c = (char)toupper((unsigned char)c);
	return(s);
}


std::vector<std::string> Split(std::string const & value)
{
	std::vector<std::string> parts;
	size_t at = 0;
	for (;;) {
		size_t comma = value.find(',', at);
		std::string one = value.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
		size_t a = one.find_first_not_of(" \t");
		size_t b = one.find_last_not_of(" \t");
		parts.push_back(a == std::string::npos ? std::string() : one.substr(a, b - a + 1));
		if (comma == std::string::npos) break;
		at = comma + 1;
	}
	return(parts);
}


/// <summary>
/// Reads the [Ambience] settings and the [Units] and [Infantry] tables from SPATIAL.INI.
/// [Units]: "TYPE=LoopProfile,StartProfile,StopProfile,Pitch,T|W".
/// [Infantry]: "TYPE=FixedStepProfile,Pitch,Level"; a profile of "none" silences the type.
/// </summary>
void On_Rail_Traffic_Event(RailTraffic::EventKind kind, Coord const & at)
{
	switch (kind) {
		case RailTraffic::EventKind::Horn:
			Ambience::Event(Ambience::EVENT_TRAIN_HORN, at);
			break;
		case RailTraffic::EventKind::CrossingBell:
			Ambience::Event(Ambience::EVENT_TRAIN_CROSSING_BELL, at);
			break;
		case RailTraffic::EventKind::Brake:
			Ambience::Event(Ambience::EVENT_TRAIN_BRAKE, at);
			break;
		case RailTraffic::EventKind::StationChime:
			if (Options.IsAmbient && _Events.size() < 32) {
				Happening h;
				h.Kind = EVENT_TRAIN_STATION_CHIME;
				h.At = at;
				_Events.push_back(h);
			}
			break;
	}
}

void On_Urban_Crossing_Event(Coord const & at)
{
	Ambience::Event(Ambience::EVENT_TRAIN_CROSSING_BELL, at);
}

void On_Road_Traffic_Event(RoadTraffic::EventKind kind, Coord const & at)
{
	switch (kind) {
		case RoadTraffic::EventKind::PoliceSiren:
			Ambience::Event(Ambience::EVENT_ROAD_SIREN_POLICE, at);
			break;
		case RoadTraffic::EventKind::FireSiren:
			Ambience::Event(Ambience::EVENT_ROAD_SIREN_FIRE, at);
			break;
		case RoadTraffic::EventKind::AmbulanceSiren:
			Ambience::Event(Ambience::EVENT_ROAD_SIREN_AMBULANCE, at);
			break;
		case RoadTraffic::EventKind::Horn:
			Ambience::Event(Ambience::EVENT_ROAD_HORN, at);
			break;
		case RoadTraffic::EventKind::WaterSpray:
			Ambience::Event(Ambience::EVENT_ROAD_WATER_SPRAY, at);
			break;
		case RoadTraffic::EventKind::TriageChime:
			Ambience::Event(Ambience::EVENT_ROAD_TRIAGE_CHIME, at);
			break;
		case RoadTraffic::EventKind::CivicLockdown:
			Ambience::Event(Ambience::EVENT_ROAD_CIVIC_LOCKDOWN, at);
			break;
	}
}

void On_Sim_Crowd_Event(SimCrowd::EventKind kind, Coord const & at)
{
	switch (kind) {
		case SimCrowd::EventKind::CrowdPanic:
			Ambience::Event(Ambience::EVENT_ROAD_CROWD_PANIC, at);
			break;
		case SimCrowd::EventKind::CrosswalkChime:
			Ambience::Event(Ambience::EVENT_ROAD_CROSSWALK_CHIME, at);
			break;
	}
}

void Bind_Rail_Event_Sink(void)
{
	static bool _Bound = false;
	if (!_Bound) {
		UrbanDirector::Set_Crossing_Event_Sink(On_Urban_Crossing_Event);
		RailTraffic::Set_Event_Sink(On_Rail_Traffic_Event);
		RoadTraffic::Set_Event_Sink(On_Road_Traffic_Event);
		SimCrowd::Set_Event_Sink(On_Sim_Crowd_Event);
		_Bound = true;
	}
}

void Load(void)
{
	Bind_Rail_Event_Sink();
	_Loaded = true;
	_Sounds.clear();
	_ByType.clear();
	_InfSounds.clear();
	_InfByType.clear();
	_TypeCache.clear();

	CCFileClass file("SPATIAL.INI");
	if (!file.Is_Available()) return;
	CCINIClass ini;
	if (!ini.Load(file, false)) return;

	char const * const S = "Ambience";
	_VehicleVoices = std::clamp(ini.Get_Int(S, "VehicleVoices", _VehicleVoices), 1, 24);
	_MergeRadius = std::clamp(ini.Get_Int(S, "MergeCells", _MergeRadius / 256), 0, 32) * 256;
	_ScreenMargin = std::clamp(ini.Get_Int(S, "ScreenMargin", _ScreenMargin), 0, 4000);
	_GroupStep = (float)ini.Get_Float(S, "GroupStep", _GroupStep);
	_GroupMax = (float)ini.Get_Float(S, "GroupMax", _GroupMax);
	_EnemyLevel = (float)ini.Get_Float(S, "EnemyLevel", _EnemyLevel);
	_OneShotGap = ini.Get_Int(S, "OneShotGap", _OneShotGap);
	_StepVoices = std::clamp(ini.Get_Int(S, "StepVoices", _StepVoices), 0, 16);
	_StepMergeRadius = std::clamp(ini.Get_Int(S, "StepMergeCells", _StepMergeRadius / 256), 0, 32) * 256;
	_StepMargin = std::clamp(ini.Get_Int(S, "StepMargin", _StepMargin), 0, 4000);
	_CrowdSize = std::max(2, ini.Get_Int(S, "CrowdSize", _CrowdSize));
	_CrawlGap = std::max(200, ini.Get_Int(S, "CrawlGap", _CrawlGap));
	_GroundLevel = (float)ini.Get_Float(S, "GroundLevel", _GroundLevel);

	char buffer[256];
	int count = ini.Entry_Count("Units");
	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry("Units", i);
		if (entry == NULL || ini.Get_String("Units", entry, "", buffer, sizeof(buffer)) <= 0) continue;
		std::vector<std::string> parts = Split(buffer);
		UnitSound sound;
		sound.Loop = parts[0];
		if (parts.size() > 1) sound.Start = parts[1];
		if (parts.size() > 2) sound.Stop = parts[2];
		if (parts.size() > 3 && !parts[3].empty()) sound.Pitch = std::clamp((float)atof(parts[3].c_str()), 0.25f, 4.0f);
		if (parts.size() > 4 && !parts[4].empty()) sound.Ground = (char)toupper((unsigned char)parts[4][0]);
		if (parts.size() > 5) sound.Under = parts[5];
		if (sound.Loop.empty()) continue;
		_ByType[Upper(entry)] = (int)_Sounds.size();
		_Sounds.push_back(sound);
	}

	count = ini.Entry_Count("Infantry");
	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry("Infantry", i);
		if (entry == NULL || ini.Get_String("Infantry", entry, "", buffer, sizeof(buffer)) <= 0) continue;
		std::vector<std::string> parts = Split(buffer);
		InfantrySound sound;
		sound.Fixed = parts[0];
		if (Upper(sound.Fixed) == "NONE") {
			sound.Fixed.clear();
			sound.Silent = true;
		}
		if (parts.size() > 1 && !parts[1].empty()) sound.Pitch = std::clamp((float)atof(parts[1].c_str()), 0.25f, 4.0f);
		if (parts.size() > 2 && !parts[2].empty()) sound.Gain = std::clamp((float)atof(parts[2].c_str()), 0.0f, 4.0f);
		if (parts.size() > 3) sound.Accent = parts[3];
		if (parts.size() > 4) sound.Idle = parts[4];
		_InfByType[Upper(entry)] = (int)_InfSounds.size();
		_InfSounds.push_back(sound);
	}
	_AirVoices = std::clamp(ini.Get_Int(S, "AirVoices", _AirVoices), 0, 16);
	_WalkerVoices = std::clamp(ini.Get_Int(S, "WalkerVoices", _WalkerVoices), 0, 16);
	_JetVoices = std::clamp(ini.Get_Int(S, "JetVoices", _JetVoices), 0, 16);
	_ColumnSize = std::max(2, ini.Get_Int(S, "ColumnSize", _ColumnSize));
	_FlightSize = std::max(2, ini.Get_Int(S, "FlightSize", _FlightSize));
	_ColumnLevel = (float)ini.Get_Float(S, "ColumnLevel", _ColumnLevel);
	_AccentLevel = (float)ini.Get_Float(S, "AccentLevel", _AccentLevel);
	_IdleVoices = std::clamp(ini.Get_Int(S, "IdleVoices", _IdleVoices), 0, 8);
	_IdleMergeRadius = std::clamp(ini.Get_Int(S, "IdleMergeCells", _IdleMergeRadius / 256), 0, 32) * 256;
	_IdleMargin = std::clamp(ini.Get_Int(S, "IdleMargin", _IdleMargin), 0, 4000);
	_IdleAfterMs = std::max(0, ini.Get_Int(S, "IdleAfterMs", _IdleAfterMs));
	_IdleMinGapMs = std::max(1000, ini.Get_Int(S, "IdleMinGapMs", _IdleMinGapMs));
	_IdleMaxGapMs = std::max(_IdleMinGapMs, ini.Get_Int(S, "IdleMaxGapMs", _IdleMaxGapMs));
	_IdleGlobalGapMs = std::max(0, ini.Get_Int(S, "IdleGlobalGapMs", _IdleGlobalGapMs));
	_IdleLevel = std::clamp((float)ini.Get_Float(S, "IdleLevel", _IdleLevel), 0.0f, 2.0f);
	_WeatherLevel = (float)ini.Get_Float(S, "WeatherLevel", _WeatherLevel);
	_MuffleMax = std::clamp((float)ini.Get_Float(S, "MuffleMax", _MuffleMax), 0.0f, 1.0f);
	_CollapseGap = std::max(100, ini.Get_Int(S, "CollapseGap", _CollapseGap));
	_BaseVoices = std::clamp(ini.Get_Int(S, "BaseVoices", _BaseVoices), 0, 16);

	for (int f = 0; f < EnvSound::FAMILY_COUNT; f++) {
		std::string const family = _EnvFamilyName[f];
		_EnvCap[f] = std::clamp(ini.Get_Int(S, ("Env" + family + "Voices").c_str(), _EnvCap[f]), 0, 8);
		_EnvLevel[f] = std::clamp((float)ini.Get_Float(S, ("Env" + family + "Level").c_str(), _EnvLevel[f]), 0.0f, 4.0f);
		_EnvHalf[f] = std::clamp((float)ini.Get_Float(S, ("Env" + family + "Half").c_str(), _EnvHalf[f]), 0.5f, 4096.0f);
	}
	_EnvBlockCells = std::clamp(ini.Get_Int(S, "EnvBlockCells", _EnvBlockCells), 2, 32);
	_EnvMergeBlocks = std::clamp(ini.Get_Int(S, "EnvMergeBlocks", _EnvMergeBlocks), 0, 8);
	_EnvRefreshBlocks = std::clamp(ini.Get_Int(S, "EnvRefreshBlocks", _EnvRefreshBlocks), 1, 1024);
	_EnvChannelCells = std::clamp(ini.Get_Int(S, "EnvChannelCells", _EnvChannelCells), 1, 16);
	_EnvTuning.Enter = std::clamp((float)ini.Get_Float(S, "EnvEnter", _EnvTuning.Enter), 0.0f, 1.0f);
	_EnvTuning.Exit = std::clamp((float)ini.Get_Float(S, "EnvExit", _EnvTuning.Exit), 0.0f, _EnvTuning.Enter);
	_EnvTuning.Hold = std::clamp((float)ini.Get_Float(S, "EnvHold", _EnvTuning.Hold), 1.0f, 4.0f);
	_EnvTuning.FadeSeconds = std::clamp(ini.Get_Int(S, "EnvFadeMs", 1000), 100, 10000) / 1000.0f;
	_EnvTuning.GlideSeconds = std::clamp(ini.Get_Int(S, "EnvGlideMs", 1000), 100, 10000) / 1000.0f;
	_EnvSurfCells = std::max(1, ini.Get_Int(S, "EnvSurfCells", _EnvSurfCells));
	_EnvSurfLevel = std::clamp((float)ini.Get_Float(S, "EnvSurfLevel", _EnvSurfLevel), 0.0f, 4.0f);
	_EnvFliesCells = std::max(1, ini.Get_Int(S, "EnvFliesCells", _EnvFliesCells));
	_EnvFliesLevel = std::clamp((float)ini.Get_Float(S, "EnvFliesLevel", _EnvFliesLevel), 0.0f, 4.0f);
	_EnvIonBoost = std::clamp((float)ini.Get_Float(S, "EnvIonBoost", _EnvIonBoost), 0.0f, 4.0f);
	_EnvTibRadLevel = std::clamp((float)ini.Get_Float(S, "EnvTibRadLevel", _EnvTibRadLevel), 0.0f, 4.0f);
	_EnvChemRadLevel = std::clamp((float)ini.Get_Float(S, "EnvChemRadLevel", _EnvChemRadLevel), 0.0f, 4.0f);
	_EnvGullsLevel = std::clamp((float)ini.Get_Float(S, "EnvGullsLevel", _EnvGullsLevel), 0.0f, 4.0f);
	if (ini.Get_String(S, "EnvFlora", "FONA", buffer, sizeof(buffer)) >= 0) {
		_EnvFlora.clear();
		for (std::string const & prefix : Split(buffer)) {
			if (!prefix.empty()) _EnvFlora.push_back(Upper(prefix));
		}
	}
	for (int f = 0; f < EnvSound::FAMILY_COUNT; f++) {
		_EnvVoice[f].assign(size_t(_EnvCap[f]) * 2, EnvSound::Voice());
	}
	_PlantCache.clear();
	_EnvMap = EnvMap();

	/*
	**	[Walkers]: "TYPE=StepProfile,Pitch,Level,AccentProfile".
	*/
	_PendingSteps.clear();
	_Walkers.clear();
	_WalkByType.clear();
	_WalkCache.clear();
	count = ini.Entry_Count("Walkers");
	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry("Walkers", i);
		if (entry == NULL || ini.Get_String("Walkers", entry, "", buffer, sizeof(buffer)) <= 0) continue;
		std::vector<std::string> parts = Split(buffer);
		WalkerSound sound;
		sound.Step = parts[0];
		if (parts.size() > 1 && !parts[1].empty()) sound.Pitch = std::clamp((float)atof(parts[1].c_str()), 0.25f, 4.0f);
		if (parts.size() > 2 && !parts[2].empty()) sound.Gain = std::clamp((float)atof(parts[2].c_str()), 0.0f, 4.0f);
		if (parts.size() > 3) sound.Accent = parts[3];
		if (sound.Step.empty()) continue;
		_WalkByType[Upper(entry)] = (int)_Walkers.size();
		_Walkers.push_back(sound);
	}
	DebugString("AMBIENCE: %d vehicle and aircraft sounds, %d walkers, %d infantry overrides\n", (int)_Sounds.size(), (int)_Walkers.size(), (int)_InfSounds.size());
}


int Sound_For(UnitTypeClass const * type)
{
	auto cached = _TypeCache.find(type);
	if (cached != _TypeCache.end()) return(cached->second);
	int index = -1;
	auto found = _ByType.find(Upper(type->Name()));
	if (found != _ByType.end() && Spatial.Has_Profile(_Sounds[found->second].Loop.c_str())) index = found->second;
	_TypeCache[type] = index;
	return(index);
}


int Sound_For(InfantryTypeClass const * type)
{
	auto cached = _TypeCache.find(type);
	if (cached != _TypeCache.end()) return(cached->second);
	int index = -1;
	auto found = _InfByType.find(Upper(type->Name()));
	if (found != _InfByType.end()) index = found->second;
	_TypeCache[type] = index;
	return(index);
}


/// <summary>
/// What kind of ground is at this spot. Bridges are either concrete (the high spans, road or
/// rail) or wood (the low plank bridges), whatever lies under them.
/// </summary>
int Land_Surface(LandType land)
{
	switch (land) {
		case LAND_ROAD:		return(SURF_CONCRETE);
		case LAND_TUNNEL:	return(SURF_CONCRETE);
		case LAND_WALL:		return(SURF_CONCRETE);
		case LAND_WATER:	return(SURF_WATER);
		case LAND_ROCK:		return(SURF_STONE);
		case LAND_TIBERIUM:	return(SURF_TIBERIUM);
		case LAND_WEEDS:	return(SURF_VEIN);
		case LAND_BEACH:	return(SURF_SAND);
		case LAND_ROUGH:	return(SURF_DIRT);
		case LAND_ICE:		return(SURF_ICE);
		case LAND_RAILROAD:	return(SURF_METAL);
		default:			break;
	}
	return(LastTheater == THEATER_SNOW ? SURF_SNOW : SURF_GRASS);
}


int Surface_At(Coord const & at, bool on_bridge)
{
	if (on_bridge) return(SURF_CONCRETE);
	CellClass const & cell = Map[at];
	if (Overlay_Is_Any_Low_Bridge(cell.Overlay)) return(SURF_WOOD);
	if (cell.Overlay == OVERLAY_VEINS || cell.Land_Type() == LAND_WEEDS) return(SURF_VEIN);
	int const surf = Land_Surface(cell.Land_Type());
	if (LastTheater == THEATER_TOKYO && surf == SURF_GRASS && cell.ITType >= ISOTILE_FIRST && cell.ITType < IsometricTileTypes.Count()
		&& !IsometricTileTypes[cell.ITType]->IsAllowBuilding) {
		return(SURF_CONCRETE);
	}
	if ((surf == SURF_GRASS || surf == SURF_DIRT) && Spatial.Has_Profile("Step_Mud")) {
		float wet = 0.0f, rain = 0.0f, snow = 0.0f, dust = 0.0f;
		IonStormClass::Render_Surface_State(wet, rain, snow, dust);
		if (wet > 0.55f) return(SURF_MUD);
	}
	return(surf);
}


/// <summary>
/// The ground under a cell's overlay, from its terrain tile; used beneath vein growth, whose
/// overlay sets the cell's land type.
/// </summary>
int Ground_Under(Coord const & at)
{
	CellClass const & cell = Map[at];
	if (cell.ITType != ISOTILE_NONE && cell.ITType < IsometricTileTypes.Count()) {
		int const surface = Land_Surface(IsometricTileTypes[cell.ITType]->Land_Type(cell.SubTile));
		if (LastTheater == THEATER_TOKYO && surface == SURF_GRASS && !IsometricTileTypes[cell.ITType]->IsAllowBuilding) {
			return(SURF_CONCRETE);
		}
		if (surface != SURF_TIBERIUM && surface != SURF_VEIN) return(surface);
	}
	return(LastTheater == THEATER_SNOW ? SURF_SNOW : SURF_GRASS);
}


std::string Surface_Profile(char const * kind, int surface)
{
	return(std::string(kind) + "_" + _SurfaceName[surface]);
}


void Silence(VoiceMap & voices)
{
	for (auto & v : voices) {
		if (v.second.Handle != SpatialAudio::INVALID_EMITTER) Spatial.Stop(v.second.Handle);
	}
	voices.clear();
}


void Stop_Handle_Map(std::unordered_map<unsigned, int> & voices)
{
	for (auto & v : voices) {
		if (v.second != SpatialAudio::INVALID_EMITTER) Spatial.Stop(v.second);
	}
	voices.clear();
}


void Stop_Crossing_Bells(void)
{
	for (auto & kv : _CrossingBells) {
		if (kv.second.Handle != SpatialAudio::INVALID_EMITTER) {
			Spatial.Stop(kv.second.Handle);
		}
	}
	_CrossingBells.clear();
}


void Stop_Extra_Voices(void)
{
	Stop_Crossing_Bells();
	Stop_Handle_Map(_CrashLoops);
	Stop_Handle_Map(_FireVoices);
	Stop_Handle_Map(_EnvTreeExtra);
	if (_BattleBedHandle != SpatialAudio::INVALID_EMITTER) {
		Spatial.Stop(_BattleBedHandle);
		_BattleBedHandle = SpatialAudio::INVALID_EMITTER;
	}
	_HasThunderCoord = false;
	_CaveShare = 0.0f;
}


void Silence_All(void)
{
	_PendingSteps.clear();
	Silence(_Engines);
	Silence(_Grounds);
	Silence(_Troops);
	Silence(_AirEngines);
	Silence(_Columns);
	Silence(_Jets);
	Silence(_Weather);
	Silence(_Base);
	Silence(_Monsters);
	Silence(_EnvSounds);
	Silence(_EnvLayers);
	Silence(_EnvDetails);
	Stop_Extra_Voices();
	for (auto & family : _EnvVoice) {
		for (EnvSound::Voice & voice : family) voice = EnvSound::Voice();
	}
	Spatial.Set_Muffle(0.0f);
}


bool Any_Voices(void)
{
	return(!_PendingSteps.empty() || !_Engines.empty() || !_Grounds.empty() || !_Troops.empty() || !_AirEngines.empty() || !_Columns.empty() || !_Jets.empty() || !_Weather.empty() || !_Base.empty()
		|| !_Monsters.empty() || !_EnvSounds.empty() || !_EnvLayers.empty() || !_EnvDetails.empty()
		|| !_CrossingBells.empty() || !_CrashLoops.empty() || !_FireVoices.empty() || !_EnvTreeExtra.empty() || _BattleBedHandle != SpatialAudio::INVALID_EMITTER);
}


/// <summary>
/// Keeps one looping voice going for an owner: starts it if it is not playing (or if what
/// it should play has changed), then brings its place, intensity, level and pitch up to date.
/// </summary>
void Sustain(VoiceMap & voices, void const * owner, int id, std::string const & profile, Coord const & at, float intensity, float gain, float pitch)
{
	Voice & voice = voices[owner];
	if (voice.Id != id || !Spatial.Is_Active(voice.Handle)) {
		if (voice.Handle != SpatialAudio::INVALID_EMITTER) Spatial.Stop(voice.Handle);
		voice.Handle = Spatial.Start(profile.c_str(), at);
		voice.Id = id;
	}
	if (voice.Handle == SpatialAudio::INVALID_EMITTER) return;
	voice.Kept = true;
	Spatial.Move(voice.Handle, at, intensity);
	Spatial.Set_Mix(voice.Handle, gain, pitch);
}


void Begin(VoiceMap & voices)
{
	for (auto & v : voices) v.second.Kept = false;
}


/// Fades out and forgets every voice that was not sustained since Begin.
void Sweep(VoiceMap & voices)
{
	for (auto it = voices.begin(); it != voices.end(); ) {
		if (!it->second.Kept) {
			if (it->second.Handle != SpatialAudio::INVALID_EMITTER) Spatial.Stop(it->second.Handle);
			it = voices.erase(it);
		} else {
			++it;
		}
	}
}


float Idle_Rand()
{
	_IdleSeed = _IdleSeed * 1664525u + 1013904223u;
	return((float)((_IdleSeed >> 8) & 0xFFFFu) / 65535.0f);
}


void Play(std::string const & profile, Coord const & at, float gain, float pitch)
{
	if (profile.empty() || !Spatial.Has_Profile(profile.c_str())) return;
	int handle = Spatial.Play_Once(profile.c_str(), at);
	if (handle != SpatialAudio::INVALID_EMITTER) Spatial.Set_Mix(handle, gain, pitch);
}


/// <summary>
/// Plays a pulling-away or shutting-down sound for a vehicle, no more often than the gap
/// allows so that a group setting off together does not rattle.
/// </summary>
void One_Shot(std::string const & profile, Coord const & at, float gain, float pitch, unsigned long now_ms)
{
	if (profile.empty() || now_ms - _LastOneShot < (unsigned long)_OneShotGap) return;
	if (!Spatial.Has_Profile(profile.c_str())) return;
	Play(profile, at, gain, pitch);
	_LastOneShot = now_ms;
}


float Group_Gain(int count)
{
	return(std::min(_GroupMax, 1.0f + _GroupStep * std::log2((float)std::max(count, 1))));
}


/// How far outside the tactical view a spot is, in pixels on each axis (0 = on screen).
void Outside_View(Coord const & at, float & dx, float & dy)
{
	Point2D pixel;
	TacticalMap->Coord_To_Pixel(at, pixel);
	Rect const shown = Camera_Zoom_Shown_Rect();	// The part of the view on screen (observerzoom.h).
	float const w = (float)shown.Width;
	float const h = (float)shown.Height;
	float const px = (float)(pixel.X - (shown.X - TacticalRect.X));
	float const py = (float)(pixel.Y - (shown.Y - TacticalRect.Y));
	dx = (px < 0.0f) ? -px : ((px > w) ? px - w : 0.0f);
	dy = (py < 0.0f) ? -py : ((py > h) ? py - h : 0.0f);
}


int Sound_For(AircraftTypeClass const * type)
{
	auto cached = _TypeCache.find(type);
	if (cached != _TypeCache.end()) return(cached->second);
	int index = -1;
	auto found = _ByType.find(Upper(type->Name()));
	if (found != _ByType.end() && Spatial.Has_Profile(_Sounds[found->second].Loop.c_str())) index = found->second;
	_TypeCache[type] = index;
	return(index);
}


/*
**	The few things that differ between a ground vehicle and an aircraft, so that one scan
**	can serve both lists.
*/
bool Is_Harvester(UnitClass const * u) { return(u->Class->IsToHarvest || u->Class->IsToVeinHarvest); }
bool Is_Harvester(AircraftClass const *) { return(false); }

bool Is_Actively_Harvesting(UnitClass const * u) { return(u->Is_Actively_Harvesting()); }
bool Is_Actively_Harvesting(AircraftClass const *) { return(false); }

bool Is_Actively_Unloading(UnitClass const * u) { return(u->Is_Actively_Unloading()); }
bool Is_Actively_Unloading(AircraftClass const *) { return(false); }

int Walker_For(UnitClass const * u)
{
	auto cached = _WalkCache.find(u->Class);
	if (cached != _WalkCache.end()) return(cached->second);
	int index = -1;
	auto found = _WalkByType.find(Upper(u->Class->Name()));
	if (found != _WalkByType.end() && Spatial.Has_Profile(_Walkers[found->second].Step.c_str())) index = found->second;
	_WalkCache[u->Class] = index;
	return(index);
}
int Walker_For(AircraftClass const *) { return(-1); }

/// How many walked frames make one full stride (two footfalls).
int Walk_Cycle(UnitClass const * u) { int frames = u->Class->WalkFrames; return(frames > 1 ? frames : 16); }
int Walk_Cycle(AircraftClass const *) { return(16); }

bool Turret_Rotating(UnitClass const * u) { return(u->Class->IsTurretEquipped && u->SecondaryFacing.Is_Rotating()); }
bool Turret_Rotating(AircraftClass const *) { return(false); }

bool Is_Heavy_Turret(UnitClass const * u) { return(u->Class->MaxStrength >= 450); }
bool Is_Heavy_Turret(AircraftClass const *) { return(false); }

bool Is_Train_Unit(UnitClass const * u) { return(u->Class->IsTrain); }
bool Is_Train_Unit(AircraftClass const *) { return(false); }

bool Is_Locomotive_Unit(UnitClass const * u)
{
	if (!u->Class->IsTrain) return(false);
	if (u->Class->HeapID == UNIT_LOCOMOTIVE) return(true);
	char const * name = u->Class->Name();
	if (name != NULL && (_stricmp(name, "LOCOMOTIVE") == 0
		|| _stricmp(name, "JPEMU1") == 0
		|| _stricmp(name, "JPEXP1") == 0
		|| _stricmp(name, "JPLOC1") == 0
		|| _stricmp(name, "JPFRTL") == 0
		|| _stricmp(name, "TKSHNK") == 0
		|| _stricmp(name, "TKCOMM") == 0
		|| _stricmp(name, "TKMAINT") == 0)) {
		return(true);
	}
	bool const is_towed_car = (name != NULL && (_stricmp(name, "TRAINCAR") == 0
		|| _stricmp(name, "CARGOCAR") == 0
		|| _stricmp(name, "JPEMU2") == 0
		|| _stricmp(name, "JPEXP2") == 0
		|| _stricmp(name, "JPFRTC") == 0
		|| _stricmp(name, "JPFRTT") == 0
		|| _stricmp(name, "TKPASS") == 0
		|| _stricmp(name, "TKDOUB") == 0
		|| _stricmp(name, "TKCONT") == 0
		|| _stricmp(name, "TKTANK") == 0
		|| _stricmp(name, "TKARMD") == 0));
	return(!u->IsFollowing && !is_towed_car);
}

bool Is_Grade_Crossing_Cell(Cell const & cell_id)
{
	if (!Map.In_Radar(cell_id)) return(false);
	CellClass const & cell = Map[cell_id];
	if (Overlay_Is_Elevated_Rail(cell.Overlay)) return(false);
	bool const is_rail = (cell.Land_Type() == LAND_RAILROAD)
		|| (cell.Overlay >= OVERLAY_TRAIN_FIRST && cell.Overlay <= OVERLAY_TRAIN_LAST);
	if (!is_rail) return(false);
	static int const ox[4] = { 1, -1, 0, 0 };
	static int const oy[4] = { 0, 0, 1, -1 };
	for (int d = 0; d < 4; ++d) {
		Cell const nb(static_cast<short>(cell_id.X + ox[d]), static_cast<short>(cell_id.Y + oy[d]));
		if (!Map.In_Radar(nb)) continue;
		CellClass const & nc = Map[nb];
		if (nc.Is_Tile_Paved_Road() || nc.Is_Tile_Paved_Road_End() || nc.Is_Tile_Paved_Road_Slope()
			|| nc.Is_Tile_Dirt_Road() || nc.Is_Tile_Narrow_Road()) {
			return(true);
		}
	}
	return(false);
}

/// Checks crossing guard prop strictly via UrbanDirector's PresentationSnapshot (breaking ambience -> shaderfx coupling, U-04),
/// falling back to a local prop check only when UrbanDirector is Disabled (e.g. Classic/Campaign).
bool Rail_Crossing_Has_Guard_For_Audio(Cell const & cell)
{
	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
		for (uint8_t ci = 0u; ci < snap.CrossingCount; ++ci) {
			UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[ci];
			if ((def.Flags & UrbanDirectorMath::XFLAG_HAS_GUARD_PROP) == 0u) continue;
			if (cell.X >= def.SpanMinX - 2 && cell.X <= def.SpanMaxX + 2
				&& cell.Y >= def.SpanMinY - 2 && cell.Y <= def.SpanMaxY + 2) {
				return(true);
			}
		}
		return(false);
	}
	if (!Map.In_Radar(cell)) return(false);
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			if (dx * dx + dy * dy > 5) continue;
			Cell const nb(static_cast<short>(cell.X + dx), static_cast<short>(cell.Y + dy));
			if (!Map.In_Radar(nb)) continue;
			CellClass const & nc = Map[nb];
			for (ObjectClass const * obj = nc.Cell_Occupier(); obj != nullptr; obj = obj->Next) {
				if (obj->RTTI != RTTI_TERRAIN) continue;
				TerrainClass const * t = static_cast<TerrainClass const *>(obj);
				if (t->IsActive && !t->IsInLimbo && t->Class != nullptr) {
					TrafficSignal::Mode const mode = t->Class->TrafficSignalMode;
					if (mode == TrafficSignal::Mode::RAIL_GATE || mode == TrafficSignal::Mode::RAIL_STUCK
						|| TrafficSignal::Is_Rail_Crossing_Prop(t->Class->Name())
						|| TrafficSignal::Is_Rail_Crossing_Prop(t->Class->Graphic_Name())) {
						return(true);
					}
				}
			}
			BuildingClass const * b = nc.Cell_Building();
			if (b != nullptr && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->Class != nullptr
				&& (TrafficSignal::Is_Rail_Crossing_Prop(b->Class->Name())
					|| TrafficSignal::Is_Rail_Crossing_Prop(b->Class->Graphic_Name()))) {
				return(true);
			}
		}
	}
	return(false);
}

void Observe_Train_Unit(UnitClass const * u, Coord const & at, bool visible, bool in_reach, bool under_way, long frame, unsigned long now_ms, float & gain_mul, float & pitch_mul)
{
	gain_mul = 1.0f;
	pitch_mul = 1.0f;
	if (!u->Class->IsTrain) return;

	bool const is_loco = Is_Locomotive_Unit(u);
	Cell const cell_id = at.As_Cell();
	bool const valid_cell = Map.In_Radar(cell_id);
	bool const in_local = valid_cell && Map.In_Local_Radar(cell_id, true);
	bool const in_tunnel = (u->CurrentTube >= TUBE_FIRST);
	bool near_tunnel = false;
	bool on_rail_bridge = u->IsOnBridge;
	if (valid_cell) {
		CellClass const & cell = Map[cell_id];
		if (!on_rail_bridge) {
			on_rail_bridge = NarrowHigh::Is_Rail_Deck(cell) || cell.Is_Overlay_Rail_Bridge();
		}
		if (!in_tunnel) {
			if (cell.Land_Type() == LAND_TUNNEL) {
				near_tunnel = true;
			} else {
				static int const ox[4] = { 1, -1, 0, 0 };
				static int const oy[4] = { 0, 0, 1, -1 };
				for (int d = 0; d < 4; ++d) {
					Cell const nb(static_cast<short>(cell_id.X + ox[d]), static_cast<short>(cell_id.Y + oy[d]));
					if (Map.In_Radar(nb) && Map[nb].Land_Type() == LAND_TUNNEL) {
						near_tunnel = true;
						break;
					}
				}
			}
		}
	}

	float const speed01 = under_way ? std::clamp(static_cast<float>(u->Speed), 0.0f, 1.0f) : 0.0f;
	RailFX::AcousticMix const mix = RailFX::Combine_Train_Mix(is_loco, speed01, on_rail_bridge, in_tunnel, near_tunnel);
	gain_mul = mix.Gain;
	pitch_mul = mix.Pitch;

	TrainTrack & tt = _TrainTracks[static_cast<uint32_t>(u->ID)];
	if (is_loco && tt.Known && visible && in_reach) {
		bool const horn_ready = !tt.HasHorn || (now_ms >= tt.LastHornMs && (now_ms - tt.LastHornMs) >= RailFX::HORN_UNIT_COOLDOWN_MS);
		bool const entered_map = !tt.InLocalRadar && in_local;
		bool const exited_tunnel = (tt.Tube >= TUBE_FIRST) && !in_tunnel;
		if ((entered_map || exited_tunnel) && horn_ready) {
			Ambience::Event(Ambience::EVENT_TRAIN_HORN, at);
			tt.HasHorn = true;
			tt.LastHornMs = now_ms;
		}

		bool const brake_ready = !tt.HasBrake || (now_ms >= tt.LastBrakeMs && (now_ms - tt.LastBrakeMs) >= RailFX::BRAKE_UNIT_COOLDOWN_MS);
		if (tt.LastSpeed >= 0.30f && speed01 <= 0.05f && !in_tunnel && brake_ready) {
			Ambience::Event(Ambience::EVENT_TRAIN_BRAKE, at);
			tt.HasBrake = true;
			tt.LastBrakeMs = now_ms;
		}

		// When UrbanDirector is active, Finalize_Crossings already drives unified crossing bells via Set_Crossing_Event_Sink.
		if (!UrbanDirector::Is_Active() && under_way && speed01 > 0.02f && !in_tunnel && valid_cell) {
			Coord const ahead = Move_Coord(at, u->PrimaryFacing.Current(), CELL_LEPTON);
			float const dir_x = static_cast<float>(ahead.X - at.X);
			float const dir_y = static_cast<float>(ahead.Y - at.Y);
			bool found_crossing = false;
			int const r = RailFX::CROSSING_APPROACH_CELLS;
			for (int dy = -r; dy <= r && !found_crossing; ++dy) {
				for (int dx = -r; dx <= r; ++dx) {
					int const cx = static_cast<int>(cell_id.X) + dx;
					int const cy = static_cast<int>(cell_id.Y) + dy;
					if (!RailFX::Is_Approaching_Crossing(cell_id.X, cell_id.Y, dir_x, dir_y, speed01, cx, cy, r)) {
						continue;
					}
					Cell const cross_cell(static_cast<short>(cx), static_cast<short>(cy));
					if (!Is_Grade_Crossing_Cell(cross_cell)) {
						continue;
					}
					Coord const cross_coord = Map[cross_cell].Cell_Coord();
					if (Map.Is_Shrouded_Apparent(cross_coord) || Map.Is_Fogged_Apparent(cross_coord)) {
						continue;
					}
					Ambience::Event(Ambience::EVENT_TRAIN_CROSSING_BELL, cross_coord);
					bool const approach_horn_ready = !tt.HasHorn || (now_ms >= tt.LastHornMs && (now_ms - tt.LastHornMs) >= RailFX::HORN_UNIT_COOLDOWN_MS);
					if (approach_horn_ready) {
						Ambience::Event(Ambience::EVENT_TRAIN_HORN, at);
						tt.HasHorn = true;
						tt.LastHornMs = now_ms;
					}
					found_crossing = true;
					break;
				}
			}
		}
	}

	tt.Known = true;
	tt.InLocalRadar = in_local;
	tt.Tube = u->CurrentTube;
	tt.LastSpeed = speed01;
	tt.Seen = frame;
}

void Observe_Train_Unit(AircraftClass const *, Coord const &, bool, bool, bool, long, unsigned long, float & gain_mul, float & pitch_mul)
{
	gain_mul = 1.0f;
	pitch_mul = 1.0f;
}


/// <summary>
/// Vehicles and aircraft: an engine loop per group that follows speed and settles on the
/// lights' timing, with one-shots for pulling away (or taking off) and shutting down. Ground
/// vehicles add the sound of their tracks or tyres on the ground beneath while they travel;
/// a harvester is heard working and docking; a burrowed unit is heard as a rumble by its own
/// side only; a long column or a flight adds a loop for its mass. Walkers are not given an
/// engine at all: they are heard by their footfalls, timed from the walk animation.
/// </summary>
template <class LIST>
void Scan_Movers(LIST & list, VoiceMap & engines, int cap, bool air, long frame, unsigned long now_ms, float master)
{
	std::vector<Cluster> clusters;
	std::vector<Stride> strides;
	clusters.reserve(32);

	for (int i = 0; i < list.Count(); i++) {
		auto * u = list[i];
		if (u == NULL || u->IsInLimbo || !u->IsActive || u->Class == NULL) continue;

		Coord const at = u->Center_Coord();
		bool const own = (u->House == PlayerPtr);
		bool const ally = own || (u->House != NULL && PlayerPtr->Is_Ally(u->House));
		float const side = ally ? 1.0f : _EnemyLevel;

		/*
		**	A burrowed unit is heard only by its own side. Otherwise: stealth in any state is
		**	silent for everybody, the owner included, and so is anything the player cannot see.
		*/
		bool const under = !air && !u->Not_Underground();
		bool const visible = under
			? ally
			: (u->Cloak == UNCLOAKED && u->Visual_Character() == VISUAL_NORMAL && !Map.Is_Shrouded_Apparent(at) && !Map.Is_Fogged_Apparent(at));

		float dx, dy;
		Outside_View(at, dx, dy);
		bool const on_screen = (dx <= 0.0f && dy <= 0.0f);
		bool const in_reach = (dx <= (float)_ScreenMargin && dy <= (float)_ScreenMargin);
		bool const under_way = UnitActivity::Under_Way(u);

		float train_gain_mul = 1.0f;
		float train_pitch_mul = 1.0f;
		if (!air && Is_Train_Unit(u)) {
			Observe_Train_Unit(u, at, visible, in_reach, under_way, frame, now_ms, train_gain_mul, train_pitch_mul);
		}
		if (!visible) continue;

		if (on_screen && !under && Options.IsFoleyDestruction && Turret_Rotating(u) && now_ms - _LastTurretServoMs >= 650ul) {
			Play(Is_Heavy_Turret(u) ? "Turret_ServoHeavy" : "Turret_ServoLight", at, master * side * 0.45f, 1.0f);
			_LastTurretServoMs = now_ms;
		}

		/*
		**	Walkers: gathered here, stepped below.
		*/
		int const walker = Walker_For(u);
		if (walker >= 0) {
			if (under || (!under_way && !u->PrimaryFacing.Is_Rotating()) || dx > (float)_StepMargin * 2.0f || dy > (float)_StepMargin * 2.0f) continue;
			StepTrack & member = _Steps[u];
			if (frame - member.JoinedAt > 3) {
				member.LeaderId = -1;
				member.Owed = member.Accent = true;		// It sets off: its first step is heard.
				MechPrint::Footfall const * const fall = MechPrint::Last_Footfall(u->ID);
				member.Landed = (fall != nullptr) ? fall->Count : -1;
			}
			member.JoinedAt = frame;
			bool joined = false;
			for (Stride & s : strides) {
				int const radius = _MergeRadius + (member.LeaderId == s.Leader->ID ? _MergeRadius / 6 : 0);
				if (s.Sound == walker && s.Pos.Distance_To(at) <= radius) {
					member.LeaderId = s.Leader->ID;
					member.Phase = -1;
					s.Count++;
					if (u->IsSelected) s.Score += 0.5f;
					joined = true;
					break;
				}
			}
			if (!joined) {
				int const cycle = Walk_Cycle(u);
				Stride s;
				s.Leader = u;
				s.Sound = walker;
				s.Pos = at;
				s.Count = 1;
				s.Side = side;
				s.Score = (on_screen ? 1.0f : 0.0f) + (u->IsSelected ? 2.0f : 0.0f) + (own ? 1.0f : (ally ? 0.5f : 0.0f));
				s.Cycle = cycle;
				s.Phase = ReverseMove::Walk_Frame(u->TotalFramesWalked, cycle);
				member.LeaderId = u->ID;
				strides.push_back(s);
			}
			continue;
		}

		int const sound = Sound_For(u->Class);
		if (sound < 0) continue;
		UnitSound const & def = _Sounds[sound];

		bool const harvester = Is_Harvester(u);
		bool const harvesting = harvester && Is_Actively_Harvesting(u);
		bool const unloading = harvester && Is_Actively_Unloading(u);
		bool const flying = air && u->In_Air();
		bool const active = flying || under_way || UnitActivity::Held_Up(u) || UnitActivity::Working(u, harvester);

		Track & track = _Tracks[u];
		track.Seen = frame;

		/*
		**	Breaking the surface, and a harvester locking on to the refinery, are heard once.
		*/
		if (track.Under && !under && on_screen) One_Shot("Surface_Break", at, master * side, 1.0f, now_ms);
		track.Under = under;
		if (harvester) {
			if (unloading && !track.Unloading && on_screen) One_Shot("Harvester_Dock", at, master * side, 1.0f, now_ms);
			track.Unloading = unloading;
		}

		float level;
		if (active) {
			if (track.Parked && on_screen && !under) {
				One_Shot(def.Start, at, master * side, def.Pitch, now_ms);
			}
			track.Active = frame;
			track.Parked = false;
			track.StopPlayed = false;
			level = 1.0f;
		} else {
			/*
			**	An aircraft that has set down is only given a moment before it fades; the pad is silent.
			*/
			long const grace = air ? TICKS_PER_SECOND / 2 : UnitActivity::GRACE;
			long const idle = frame - track.Active - (grace - UnitActivity::GRACE);
			level = UnitActivity::Level(idle);
			if (idle >= UnitActivity::GRACE && !track.StopPlayed) {
				track.StopPlayed = true;
				if (on_screen && !under) One_Shot(def.Stop, at, master * side, def.Pitch, now_ms);
			}
			if (level <= 0.0f) track.Parked = true;
		}
		if (level <= 0.0f || !in_reach) continue;

		float intensity = under_way ? std::clamp((float)u->Speed, 0.0f, 1.0f) : 0.0f;
		if (flying) {
			bool const hover = !under_way;
			intensity = std::max(intensity, hover ? 0.2f : 0.35f);
			if (hover) level *= 0.7f;
		}

		int const work = harvesting ? 1 : (unloading ? 2 : 0);

		/*
		**	Units that sound the same and travel together share one voice, carried by the first
		**	of them. The group reads a little louder as it grows, never many times louder.
		*/
		bool joined = false;
		for (Cluster & c : clusters) {
			if (c.Sound == sound && c.Under == under && c.Pos.Distance_To(at) <= _MergeRadius) {
				c.Count++;
				c.Intensity = std::max(c.Intensity, intensity);
				c.Level = std::max(c.Level, level * side);
				c.GainMul = std::max(c.GainMul, train_gain_mul);
				if (train_pitch_mul != 1.0f) c.PitchMul = train_pitch_mul;
				if (c.Work == 0 && work != 0) c.Work = work;
				if (u->IsSelected) c.Score += 0.5f;
				joined = true;
				break;
			}
		}
		if (joined) continue;

		Cluster c;
		c.Leader = u;
		c.Sound = sound;
		c.Pos = at;
		c.Intensity = intensity;
		c.Level = level * side;
		c.GainMul = train_gain_mul;
		c.PitchMul = train_pitch_mul;
		c.Count = 1;
		c.Score = level + (on_screen ? 1.0f : 0.0f) + (u->IsSelected ? 2.0f : 0.0f) + (own ? 1.0f : (ally ? 0.5f : 0.0f)) + intensity * 0.5f;
		c.Surface = air ? SURF_GRASS : Surface_At(at, u->IsOnBridge);
		c.Under = under;
		c.Work = work;
		clusters.push_back(c);
	}

	/*
	**	Only the most relevant groups get a voice. One that already has a voice is favoured a
	**	little, so two groups of similar standing do not keep swapping.
	*/
	for (Cluster & c : clusters) {
		c.Score += std::min(c.Count, 8) * 0.05f;
		if (engines.find(c.Leader) != engines.end()) c.Score += 0.3f;
	}
	std::sort(clusters.begin(), clusters.end(), [](Cluster const & a, Cluster const & b) { return(a.Score > b.Score); });
	if ((int)clusters.size() > cap) clusters.resize(cap);

	Begin(engines);
	if (!air) Begin(_Grounds);
	for (Cluster const & c : clusters) {
		UnitSound const & def = _Sounds[c.Sound];
		float const gain = master * c.Level * Group_Gain(c.Count);

		if (c.Under) {
			if (!def.Under.empty()) Sustain(engines, c.Leader, 1000 + c.Sound, def.Under, c.Pos, c.Intensity, gain, 1.0f);
			continue;
		}
		float const engine_gain = gain * c.GainMul;
		if (engine_gain > 0.005f) {
			Sustain(engines, c.Leader, c.Sound, def.Loop, c.Pos, c.Intensity, engine_gain, def.Pitch * c.PitchMul);
		}

		if (!air) {
			if (c.Work != 0) {
				Sustain(_Grounds, c.Leader, 899 + c.Work, c.Work == 1 ? "Work_Harvest" : "Base_Refinery", c.Pos, 1.0f, gain * _GroundLevel, 1.0f);
			} else if ((def.Ground == 'T' || def.Ground == 'W') && c.Intensity > 0.02f) {
				/*
				**	The ground under it is only heard while it is actually travelling; the
				**	profile's level follows the speed down to nothing.
				*/
				std::string const profile = Surface_Profile(def.Ground == 'W' ? "Roll" : "Tread", c.Surface);
				Sustain(_Grounds, c.Leader, (def.Ground == 'W' ? 100 : 0) + c.Surface, profile, c.Pos, c.Intensity, gain * _GroundLevel, 1.0f);
			}
		}

		/*
		**	A long column of tracked vehicles, or a flight of rotorcraft, adds a loop for its
		**	mass under the one engine that carries its character.
		*/
		if (def.Ground == 'T' && c.Count >= _ColumnSize) {
			Sustain(_Columns, c.Leader, 1, "Column_Tank", c.Pos, c.Intensity, gain * _ColumnLevel, 1.0f);
		} else if (def.Ground == 'H' && c.Count >= _FlightSize) {
			Sustain(_Columns, c.Leader, 2, "Column_Heli", c.Pos, c.Intensity, gain * _ColumnLevel, 1.0f);
		}
	}
	Sweep(engines);
	if (!air) Sweep(_Grounds);

	/*
	**	Walkers put a foot down twice per stride. A step is played each time a group's leader
	**	passes from one half of its stride into the other, with the accent on every other step.
	*/
	for (Stride & s : strides) s.Score += std::min(s.Count, 8) * 0.05f;
	std::sort(strides.begin(), strides.end(), [](Stride const & a, Stride const & b) { return(a.Score > b.Score); });
	if ((int)strides.size() > _WalkerVoices) strides.resize(std::max(_WalkerVoices, 0));
	for (Stride const & s : strides) {
		WalkerSound const & def = _Walkers[s.Sound];
		float const gain = master * s.Side * Group_Gain(s.Count) * def.Gain;
		StepTrack & step = _Steps[s.Leader];
		int const counter = s.Leader->TotalFramesWalked;
		int const delta = counter - step.Counter;
		auto const put_down = [&](bool accent) {
			unsigned const hash = unsigned(s.Leader->ID) * 2654435761u;
			bool const group = s.Count > 1 || strides.size() > 1;
			float const pitch = group ? 0.96f + 0.08f * float(hash >> 16) / 65535.0f : 1.0f;
			unsigned const delay = group ? (hash ^ (hash >> 16)) % 66u : 0u;
			_PendingSteps.push_back({now_ms, delay, s.Sound, s.Pos, gain, pitch, accent});
		};
		// The walk counter says how many steps are heard. Of a walker drawn as a model each waits for a foot to come down on the screen.
		MechPrint::Footfall const * const fall = MechPrint::Last_Footfall(s.Leader->ID);
		if (step.Phase >= 0 && frame - step.Seen <= 3 && delta != 0 && std::abs(delta) <= s.Cycle / 2) {
			// Walk every crossed frame once, including reverse and wraps. Frame 14 of 15 is not a third strike.
			for (int i = 1; i <= std::abs(delta); ++i) {
				int const phase = ReverseMove::Walk_Frame(step.Counter + (delta > 0 ? i : -i), s.Cycle);
				if (phase != 0 && phase != s.Cycle / 2) continue;
				if (fall != nullptr) {
					step.Owed = true;
				} else {
					put_down(phase == 0);
				}
			}
		}
		if (fall != nullptr && step.Owed && step.Landed >= 0 && fall->Count > step.Landed) {
			put_down(step.Accent);
			step.Owed = false;
			step.Accent = !step.Accent;
		}
		step.Landed = (fall != nullptr) ? fall->Count : -1;
		step.Seen = frame;
		step.Counter = counter;
		step.Phase = s.Phase;
	}
}


/// <summary>
/// Infantry: a step on each footfall of the walk animation, on the ground they are actually
/// crossing; a slower drag while crawling. Soldiers walking together share their steps, and a
/// large group is heard as a troop loop instead of single steps. Jumpjet infantry are heard
/// by their burners while they fly, with a burst on taking off and landing.
/// </summary>
void Scan_Infantry(long frame, unsigned long now_ms, float master)
{
	std::vector<Squad> squads;
	std::vector<Squad> jets;
	std::vector<IdleSpot> idles;
	squads.reserve(32);

	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass * inf = Infantry[i];
		if (inf == NULL || inf->IsInLimbo || !inf->IsActive || inf->Class == NULL) continue;

		if (inf->Cloak != UNCLOAKED || inf->Visual_Character() != VISUAL_NORMAL) continue;
		Coord const at = inf->Center_Coord();
		if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at)) continue;

		float dx, dy;
		Outside_View(at, dx, dy);
		bool const on_screen = (dx <= 0.0f && dy <= 0.0f);
		bool const own = (inf->House == PlayerPtr);
		bool const ally = own || (inf->House != NULL && PlayerPtr->Is_Ally(inf->House));
		float const side = ally ? 1.0f : _EnemyLevel;
		bool const airborne = inf->In_Air();

		if (inf->Class->IsJumpJet) {
			StepTrack & flight = _Steps[inf];
			flight.Seen = frame;
			if (flight.AirKnown && flight.Air != airborne && on_screen) {
				One_Shot("Jet_Burst", at, master * side, 1.0f, now_ms);
			}
			flight.Air = airborne;
			flight.AirKnown = true;

			if (airborne) {
				if (dx > (float)_StepMargin * 2.0f || dy > (float)_StepMargin * 2.0f) continue;
				bool joined = false;
				for (Squad & j : jets) {
					if (j.Pos.Distance_To(at) <= _StepMergeRadius) {
						j.Count++;
						joined = true;
						break;
					}
				}
				if (!joined) {
					Squad j;
					j.Leader = inf;
					j.Sound = -1;
					j.Crawl = false;
					j.Pos = at;
					j.Count = 1;
					j.Side = side;
					j.Score = (on_screen ? 1.0f : 0.0f) + (inf->IsSelected ? 2.0f : 0.0f) + (own ? 1.0f : (ally ? 0.5f : 0.0f));
					j.Surface = SURF_GRASS;
					jets.push_back(j);
				}
				continue;
			}
		}
		if (airborne) continue;

		bool const crawl = (inf->Doing == DO_CRAWL);
		int const sound = Sound_For(inf->Class);
		if (sound >= 0 && !_InfSounds[sound].Idle.empty() && !_InfSounds[sound].Silent) {
			bool const standing = (inf->Doing == DO_STAND_READY || inf->Doing == DO_STAND_GUARD || inf->Doing == DO_IDLE1 || inf->Doing == DO_IDLE2);
			auto known = _Steps.find(inf);
			if (!standing) {
				if (known != _Steps.end()) known->second.IdleSince = 0;
			} else if (dx <= (float)_IdleMargin && dy <= (float)_IdleMargin) {
				StepTrack & idle = _Steps[inf];
				idle.Seen = frame;
				if (idle.IdleSince == 0) {
					idle.IdleSince = now_ms;
					idle.IdleNext = now_ms + (unsigned long)_IdleAfterMs + (unsigned long)(Idle_Rand() * (float)(_IdleMaxGapMs - _IdleMinGapMs));
				}
				if (now_ms >= idle.IdleNext) {
					IdleSpot spot;
					spot.Unit = inf;
					spot.Def = &_InfSounds[sound];
					spot.Pos = at;
					spot.Score = (on_screen ? 1.0f : 0.0f) + (inf->IsSelected ? 2.0f : 0.0f) + (own ? 1.0f : (ally ? 0.5f : 0.0f));
					spot.Side = side;
					idles.push_back(spot);
				}
			}
		}

		if (inf->Doing != DO_WALK && !crawl) continue;
		if (!UnitActivity::Under_Way(inf)) continue;

		if (sound >= 0 && _InfSounds[sound].Silent) continue;
		if (dx > (float)_StepMargin || dy > (float)_StepMargin) continue;

		bool joined = false;
		for (Squad & s : squads) {
			if (s.Sound == sound && s.Crawl == crawl && s.Pos.Distance_To(at) <= _StepMergeRadius) {
				s.Count++;
				if (inf->IsSelected) s.Score += 0.5f;
				joined = true;
				break;
			}
		}
		if (joined) continue;

		Squad s;
		s.Leader = inf;
		s.Sound = sound;
		s.Crawl = crawl;
		s.Pos = at;
		s.Count = 1;
		s.Side = side;
		s.Score = (on_screen ? 1.0f : 0.0f) + (inf->IsSelected ? 2.0f : 0.0f) + (own ? 1.0f : (ally ? 0.5f : 0.0f));
		s.Surface = Surface_At(at, inf->IsOnBridge);
		s.Under = (s.Surface == SURF_VEIN) ? Ground_Under(at) : s.Surface;
		squads.push_back(s);
	}

	for (Squad & s : squads) {
		s.Score += std::min(s.Count, 8) * 0.05f;
		if (_Troops.find(s.Leader) != _Troops.end()) s.Score += 0.3f;
	}
	std::sort(squads.begin(), squads.end(), [](Squad const & a, Squad const & b) { return(a.Score > b.Score); });
	if ((int)squads.size() > _StepVoices) squads.resize(std::max(_StepVoices, 0));

	Begin(_Troops);
	for (Squad const & s : squads) {
		InfantrySound const * def = (s.Sound >= 0) ? &_InfSounds[s.Sound] : NULL;
		float const pitch = def ? def->Pitch : 1.0f;
		float const gain = master * s.Side * Group_Gain(s.Count) * (def ? def->Gain : 1.0f);

		StepTrack & step = _Steps[s.Leader];
		step.Seen = frame;

		/*
		**	A crowd on the march is one loop, not a rattle of single steps.
		*/
		if (!s.Crawl && s.Count >= _CrowdSize && (def == NULL || def->Fixed.empty())) {
			std::string const profile = Surface_Profile("Troop", s.Under);
			if (Spatial.Has_Profile(profile.c_str())) {
				Sustain(_Troops, s.Leader, s.Under, profile, s.Pos, 1.0f, gain, pitch);
				step.Phase = -1;
				continue;
			}
		}

		if (s.Crawl) {
			if (now_ms - step.LastCrawl >= (unsigned long)_CrawlGap) {
				step.LastCrawl = now_ms;
				Play(Surface_Profile("Crawl", s.Under), s.Pos, gain, pitch);
				if (s.Surface == SURF_VEIN) Play(Surface_Profile("Crawl", SURF_VEIN), s.Pos, gain, pitch);
			}
			continue;
		}

		/*
		**	The walk animation puts a foot down twice per cycle. A step is played each time
		**	the leader passes from one half of the cycle into the other.
		*/
		int const frames = std::max((int)s.Leader->Class->DoControls[DO_WALK].Count, 2);
		int const phase = (s.Leader->Fetch_Stage() % frames) / std::max(frames / 2, 1);
		if (step.Phase >= 0 && phase != step.Phase) {
			Play((def != NULL && !def->Fixed.empty()) ? def->Fixed : Surface_Profile("Step", s.Under), s.Pos, gain, pitch);
			if (s.Surface == SURF_VEIN) Play(Surface_Profile("Step", SURF_VEIN), s.Pos, gain, 1.0f);
			if (phase == 0 && def != NULL && !def->Accent.empty()) Play(def->Accent, s.Pos, gain * _AccentLevel, 1.0f);
		}
		step.Phase = phase;
	}
	Sweep(_Troops);

	if (_IdleVoices > 0 && !idles.empty() && now_ms - _LastIdleAt >= (unsigned long)_IdleGlobalGapMs) {
		std::sort(idles.begin(), idles.end(), [](IdleSpot const & a, IdleSpot const & b) { return(a.Score > b.Score); });
		std::vector<Coord> chosen;
		for (IdleSpot const & spot : idles) {
			bool crowded = false;
			for (Coord const & c : chosen) {
				if (c.Distance_To(spot.Pos) <= _IdleMergeRadius) crowded = true;
			}
			// A unit beside one just heard counts as heard, so a standing group hums like one unit.
			if (!crowded) {
				if ((int)chosen.size() >= _IdleVoices) continue;
				chosen.push_back(spot.Pos);
				float idle_gain = master * spot.Side * spot.Def->Gain * _IdleLevel;
				if (spot.Def->Idle.compare(0, 9, "Idle_Inf_") == 0) {
					idle_gain *= (0.35f + 0.65f * EnvSound::Zoom_Detail_Gain(Camera_Zoom()));
				}
				Play(spot.Def->Idle, spot.Pos, idle_gain, 1.0f);
				_LastIdleAt = now_ms;
			}
			_Steps[spot.Unit].IdleNext = now_ms + (unsigned long)_IdleMinGapMs + (unsigned long)(Idle_Rand() * (float)(_IdleMaxGapMs - _IdleMinGapMs));
		}
	}

	std::sort(jets.begin(), jets.end(), [](Squad const & a, Squad const & b) { return(a.Score > b.Score); });
	if ((int)jets.size() > _JetVoices) jets.resize(std::max(_JetVoices, 0));
	Begin(_Jets);
	for (Squad const & j : jets) {
		Sustain(_Jets, j.Leader, 0, "Jet_Pack", j.Pos, 1.0f, master * j.Side * Group_Gain(j.Count), 1.0f);
	}
	Sweep(_Jets);
}


// Sparking Base_Damage only belongs on damaged powered faction structures, never neutral/ABAN* ruins.
bool Is_Powered_Damage_Source(BuildingClass const * b)
{
	HouseClass const * h = b->House;
	bool const passive_or_neutral = h != NULL && h->Class != NULL && HudAudioLogic::Is_Passive_Or_Neutral_House(
		h->Class->IsMultiplayPassive, h->Class->House == HOUSE_NEUTRAL, h->Class->Side == SIDE_CIVILIAN, h->Class->IniName);
	return(HudAudioLogic::Is_Powered_Damage_Source(
		b->HealthRatio, b->Class->Power, b->Class->Drain, b->Class->IsPowered,
		b->Class->IniName, h != NULL && h->Class != NULL, passive_or_neutral));
}


/// <summary>
/// Base: buildings are heard only for what they are doing, never as a constant hum. A defence
/// swinging its turret, a factory that is building something, a building damaged past half
/// (sparking), and a power plant that is running, in that order of interest; one sound per
/// building and only a few buildings at once. Losing power is heard once when it happens.
/// </summary>
void Scan_Base(unsigned long now_ms, float master)
{
	struct Site {
		BuildingClass * Owner;
		int Id;
		char const * Profile;
		Coord Pos;
		float Score;
		float Side;
	};
	std::vector<Site> sites;

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL) continue;
		if (b->Class->IsInvisibleInGame || b->Class->IsWall || b->Class->IsLaserFence || b->Class->IsFirestormWall) continue;
		if (b->Cloak != UNCLOAKED || b->Visual_Character() != VISUAL_NORMAL) continue;
		Coord const at = b->Center_Coord();
		if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at)) continue;

		float dx, dy;
		Outside_View(at, dx, dy);
		if (dx > (float)_StepMargin || dy > (float)_StepMargin) continue;

		bool const own = (b->House == PlayerPtr);
		bool const ally = own || (b->House != NULL && PlayerPtr->Is_Ally(b->House));
		int id = 0;
		char const * profile = NULL;
		float interest = 0.0f;
		if (b->Class->IsTurretEquipped && b->PrimaryFacing.Is_Rotating()) {
			id = 1; profile = "Base_Turret"; interest = 3.0f;
		} else if (b->Class->Is_Factory() && b->Factory != NULL && b->Factory->Is_Building()) {
			id = 2; profile = "Base_Factory"; interest = 2.5f;
		} else if (Is_Powered_Damage_Source(b)) {
			id = 3; profile = "Base_Damage"; interest = 2.0f;
		} else if (b->Class->IsCloakGenerator && b->Is_Powered_On() && ally) {
			id = 5; profile = "Base_StealthHum"; interest = 1.6f;
		} else if (b->Class->Power > 0 && b->Is_Powered_On()) {
			id = 4; profile = "Base_Power"; interest = 1.0f;
		} else if (Options.IsFoleyDestruction && b->HealthRatio < 0.75f && Camera_Zoom() >= 1.15f
				&& b->House != NULL && b->House->Class != NULL && b->House->Class->IsMultiplayPassive
				&& now_ms - _LastRuinsCreakMs >= 7000ul) {
			Play("Env_RuinsCreak", at, master * 0.40f, 1.0f);
			_LastRuinsCreakMs = now_ms;
		}
		if (profile == NULL) continue;

		Site s;
		s.Owner = b;
		s.Id = id;
		s.Profile = profile;
		s.Pos = at;
		s.Side = ally ? 1.0f : _EnemyLevel;
		s.Score = interest + ((dx <= 0.0f && dy <= 0.0f) ? 1.0f : 0.0f) + (b->IsSelected ? 2.0f : 0.0f) + (own ? 1.0f : (ally ? 0.5f : 0.0f))
				+ (_Base.find(b) != _Base.end() ? 0.3f : 0.0f);
		sites.push_back(s);
	}

	std::sort(sites.begin(), sites.end(), [](Site const & a, Site const & b) { return(a.Score > b.Score); });
	if ((int)sites.size() > _BaseVoices) sites.resize(std::max(_BaseVoices, 0));

	Begin(_Base);
	for (Site const & s : sites) {
		Sustain(_Base, s.Owner, s.Id, s.Profile, s.Pos, 1.0f, master * s.Side, 1.0f);
	}
	Sweep(_Base);

	/*
	**	The player's own power failing: once, as it drops below what the base draws.
	*/
	int const low = (PlayerPtr->Drain > 0 && PlayerPtr->Power < PlayerPtr->Drain) ? 1 : 0;
	if (_LowPower == 0 && low == 1) {
		Rect const shown = Camera_Zoom_Shown_Rect();
		Play("Base_PowerDown", TacticalMap->Pixel_To_Coord(Point2D(shown.X - TacticalRect.X + shown.Width / 2, shown.Y - TacticalRect.Y + shown.Height / 2)), master, 1.0f);
	}
	_LowPower = low;
	(void)now_ms;
}


/// <summary>
/// A low idle loop at each living veinhole monster near the view that the player can see.
/// </summary>
void Scan_Monsters(float master)
{
	Begin(_Monsters);
	if (Spatial.Has_Profile("Veinhole_Idle")) {
		for (int i = 0; i < VeinholeMonsterClass::VeinholeMonsters.Count(); i++) {
			VeinholeMonsterClass const * monster = VeinholeMonsterClass::VeinholeMonsters[i];
			if (monster == NULL || monster->IsDead || monster->DesiredState == VeinholeMonsterClass::DYING) continue;
			Coord const at = monster->CellID.As_Coord();
			if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at)) continue;
			float dx, dy;
			Outside_View(at, dx, dy);
			if (dx > (float)_ScreenMargin || dy > (float)_ScreenMargin) continue;
			Sustain(_Monsters, monster, 0, "Veinhole_Idle", at, 1.0f, master, 1.0f);
		}
	}
	Sweep(_Monsters);
}


/// <summary>
/// Weather: a rain bed while it rains, wind for a dust storm or a blizzard, a low bed for an
/// ion storm, and a roll of thunder a moment after each lightning flash (a crackle too, during
/// an ion storm). The beds are not placed anywhere: they sit at the middle of the view. A dust
/// storm or blizzard also dulls every other world sound, in step with how thick it is.
/// </summary>
void Scan_Weather(unsigned long now_ms, float master)
{
	Rect const shown = Camera_Zoom_Shown_Rect();
	Coord const centre = TacticalMap->Pixel_To_Coord(Point2D(shown.X - TacticalRect.X + shown.Width / 2, shown.Y - TacticalRect.Y + shown.Height / 2));
	float const gain = master * _WeatherLevel;

	/*
	**	The map owners of the bed voices; any distinct addresses will do.
	*/
	static char _owners[7];

	int const env_id = IonStormClass::Render_Env();
	AudioDsp::AcousticSpace space = AudioDsp::SPACE_TEMPERATE;
	if (env_id == Atmosphere::ENV_TUNDRA || env_id == Atmosphere::ENV_TAIGA) {
		space = AudioDsp::SPACE_SNOW;
	} else if (env_id == Atmosphere::ENV_DESERT) {
		space = AudioDsp::SPACE_DESERT;
	}
	Spatial.Set_Acoustic_Space(space, _CaveShare);

	int atmo_kind = Atmosphere::KIND_NONE;
	float atmo_level = 0.0f;
	IonStormClass::Render_Atmo_Event(atmo_kind, atmo_level);

	float atmo_rain = 0.0f, atmo_snow = 0.0f, atmo_dust = 0.0f, atmo_wind = 0.0f;
	bool atmo_blizzard = false;
	IonStormClass::Render_Atmo_Weather(atmo_rain, atmo_snow, atmo_dust, atmo_wind, atmo_blizzard);
	Begin(_Weather);
	float const precip = std::clamp(IonStormClass::Weather_Precip_Level() / 1024.0f, 0.0f, 1.0f);
	float const dir_rain = (!IonStormClass::Render_Is_Blizzard() && (IonStormClass::Get_Weather() == WEATHER_RAIN || IonStormClass::Get_Weather() == WEATHER_ION_STORM)) ? precip : 0.0f;
	float const rain_bed = std::max(dir_rain, atmo_rain);
	if (rain_bed > 0.05f) {
		Sustain(_Weather, &_owners[0], 1, "Rain_Bed", centre, rain_bed, gain, 1.0f);
	}
	float const dust = std::clamp(IonStormClass::Render_Dust_Level(), 0.0f, 1.0f);
	// The light wind storm shares the wind bed, swelling and dying with the gusts (no muffling); the louder of the two
	// drives it, so the bed never drops when a dust storm takes over.
	float const wind = std::clamp(IonStormClass::Render_Wind_Storm(), 0.0f, 1.0f);
	float const bed = std::max({ dust, atmo_dust, wind * 0.8f, atmo_wind * 0.75f });
	if (bed > 0.05f) {
		bool const blizzard = (dust > 0.05f && IonStormClass::Render_Is_Blizzard()) || atmo_blizzard;
		Sustain(_Weather, &_owners[1], blizzard ? 3 : 2, blizzard ? "Blizzard_Bed" : "Wind_Bed", centre, bed, gain, 1.0f);
	}
	bool const ion = IonStormClass::Is_Ion_Storm_Active();
	if (ion) {
		Sustain(_Weather, &_owners[2], 4, "Ion_Bed", centre, 1.0f, gain, 1.0f);
	}
	if (atmo_kind == Atmosphere::KIND_DUST_DEVIL && atmo_level > 0.05f) {
		Coord devil_pos = centre;
		IonStormClass::Render_Dust_Devil_Coord(devil_pos);
		Sustain(_Weather, &_owners[3], 10, "Weather_DustDevil", devil_pos, atmo_level, gain, 1.0f);
	}
	if ((atmo_kind == Atmosphere::KIND_ACID_DRIZZLE || atmo_kind == Atmosphere::KIND_ACID_SHOWER) && atmo_level > 0.05f) {
		Sustain(_Weather, &_owners[4], 11, "Weather_AcidSizzle", centre, atmo_level, gain * 0.85f, 1.0f);
	}
	if (atmo_kind == Atmosphere::KIND_SLEET && atmo_level > 0.05f) {
		Sustain(_Weather, &_owners[5], 12, "Weather_Sleet", centre, atmo_level, gain * 0.85f, 1.0f);
	}
	if ((atmo_kind == Atmosphere::KIND_ION_CHARGE || atmo_kind == Atmosphere::KIND_OLIVE_CHARGE) && atmo_level > 0.05f) {
		Sustain(_Weather, &_owners[6], 13, "Weather_IonCharge", centre, atmo_level, gain * 0.80f, 1.0f);
	}
	Sweep(_Weather);
	Spatial.Set_Muffle(dust * _MuffleMax);

	/*
	**	Lightning. The game already cracks its own thunder on the flash; this adds the roll
	**	that follows from farther off, half a second to two seconds later.
	*/
	int const serial = IonStormClass::Weather_Flash_Serial();
	if (_FlashSeen < 0 || serial < _FlashSeen) _FlashSeen = serial;
	if (serial != _FlashSeen) {
		_FlashSeen = serial;
		if (ion) {
			Play("Ion_Crackle", centre, gain, 1.0f);
		} else if (atmo_kind == Atmosphere::KIND_DRY_LIGHTNING) {
			Play("Weather_DryThunder", _HasThunderCoord ? _ThunderCoord : centre, gain, 1.0f);
		}
		_WeatherSeed = _WeatherSeed * 1664525u + 1013904223u;
		unsigned long delay_ms = 1200ul + (_WeatherSeed >> 16) % 1300ul;
		if (_HasThunderCoord) {
			long const dx = _ThunderCoord.X - centre.X;
			long const dy = _ThunderCoord.Y - centre.Y;
			float const cells = std::sqrt(static_cast<float>(dx * dx + dy * dy)) / static_cast<float>(CELL_LEPTON);
			delay_ms = static_cast<unsigned long>(std::clamp(350.0f + cells * 55.0f, 350.0f, 2800.0f));
		}
		_ThunderAt = now_ms + delay_ms;
	}
	if (_ThunderAt != 0 && now_ms >= _ThunderAt) {
		_ThunderAt = 0;
		Play("Thunder_Roll", _HasThunderCoord ? _ThunderCoord : centre, gain, 1.0f);
		_HasThunderCoord = false;
	}
}


bool In_Tile_Set(IsometricTileType type, IsometricTileType first, int count)
{
	return(first != ISOTILE_INVALID && type >= first && type < first + count);
}


/// Is this cell part of a mountain a waterfall or a spring runs down?
bool Env_Mountain_Fall(CellClass const & cell, std::vector<bool> const & flowing)
{
	int const place = (int)cell.ITType - (int)IsometricTileTypeClass::MountainSet;
	return(place >= 0 && place < (int)flowing.size() && flowing[(size_t)place]);
}


/// The sound of a creek's cell, KIND_NONE for any other: it runs like a river, two of its pieces fall.
uint8_t Env_Creek(CellClass const & cell)
{
	int const tile = (int)cell.ITType;
	if (!RMG_Has_Undergrowth() || !CreekSet::Is_Running(tile, cell.SubTile)) return((uint8_t)EnvSound::KIND_NONE);
	return((uint8_t)(CreekSet::Is_Fall(tile) ? EnvSound::KIND_FALL : EnvSound::KIND_RIVER));
}


uint8_t Env_Ground(CellClass const & cell)
{
	IsometricTileType const t = cell.ITType;
	if (In_Tile_Set(t, IsometricTileTypeClass::WaterfallEast, WATERFALL_EAST_COUNT)
			|| In_Tile_Set(t, IsometricTileTypeClass::WaterfallWest, WATERFALL_WEST_COUNT)
			|| In_Tile_Set(t, IsometricTileTypeClass::WaterfallNorth, WATERFALL_NORTH_COUNT)
			|| In_Tile_Set(t, IsometricTileTypeClass::WaterfallSouth, WATERFALL_SOUTH_COUNT)) {
		return(EnvSound::GROUND_FALL);
	}
	if (cell.Land_Type() == LAND_ICE || (LastTheater == THEATER_SNOW && cell.Is_Tile_Ice())) return(EnvSound::GROUND_ICE);
	if (cell.Land_Type() == LAND_WATER || cell.Is_Tile_Water()) return(EnvSound::GROUND_WATER);
	return(EnvSound::GROUND_LAND);
}


/// Is this one of the theatre's Tiberium-poisoned ground tiles (crystal, blue mold)?
bool Env_Poisoned(CellClass const & cell)
{
	IsometricTileType const t = cell.ITType;
	if (t == ISOTILE_INVALID) return(false);
	return(t == IsometricTileTypeClass::CrystalTile || t == IsometricTileTypeClass::BlueMoldTile
		|| In_Tile_Set(t, IsometricTileTypeClass::ClearToCrystalLat, 16)
		|| In_Tile_Set(t, IsometricTileTypeClass::ClearToBlueMoldLat, 16)
		|| In_Tile_Set(t, IsometricTileTypeClass::CrystalCliff, 6));
}


bool Env_Cave(CellClass const & cell)
{
	return(In_Tile_Set(cell.ITType, IsometricTileTypeClass::WaterCaves, WATER_CAVES_COUNT));
}


bool Env_Ice(CellClass const & cell)
{
	if (LastTheater != THEATER_SNOW) return(false);
	IsometricTileType const t = cell.ITType;
	return(cell.Land_Type() == LAND_ICE
		|| In_Tile_Set(t, IsometricTileTypeClass::Ice1Set, ICE1_COUNT)
		|| In_Tile_Set(t, IsometricTileTypeClass::Ice2Set, ICE2_COUNT)
		|| In_Tile_Set(t, IsometricTileTypeClass::Ice3Set, ICE3_COUNT)
		|| In_Tile_Set(t, IsometricTileTypeClass::IceShoreSet, ICE_SHORE_COUNT));
}


bool Env_Sand(CellClass const & cell)
{
	if (LastTheater == THEATER_SNOW) return(false);
	IsometricTileType const t = cell.ITType;
	if (t == ISOTILE_INVALID) return(false);
	if (t == IsometricTileTypeClass::SandTile || In_Tile_Set(t, IsometricTileTypeClass::ClearToSandLat, 16)) return(true);
	int const lat = LatGen_Family_Of_Tile((int)t);
	return(lat >= 0 && LatGen_Family(lat).PlainTile == (int)IsometricTileTypeClass::SandTile);
}


bool Env_Is_Daytime(void)
{
	int phase = 0;
	bool running = false;
	if (IonStormClass::Clock_Phase(phase, running)) {
		return(ClockFace::Is_Daytime(ClockFace::Minutes_From_Phase(phase)));
	}
	return(Scen == NULL || Scen->CurrentAmbientLight >= 65);
}


EnvSound::Plant Env_Plant(TerrainTypeClass const * type)
{
	auto cached = _PlantCache.find(type);
	if (cached != _PlantCache.end()) return(cached->second);
	std::string const name = Upper(type->Name());
	auto const is_named = [&name](std::string const & prefix) { return(name.compare(0, prefix.size(), prefix) == 0); };
	bool const covered = RMG_Has_Undergrowth();
	EnvSound::Plant const plant = EnvSound::Plant_Of(type->IsTiberiumSpawn
			|| std::any_of(_EnvFlora.begin(), _EnvFlora.end(), is_named) || std::any_of(_TheaterFlora.begin(), _TheaterFlora.end(), is_named),
		type->IsFlammable && !type->IsWaterBased, covered, covered ? TiberiumFlora::Stage(type) : 0, covered && type->Occupation_Bits(LastTheater) == 0);
	_PlantCache[type] = plant;
	return(plant);
}


/// <summary>
/// Reads the map's ground once: the box of its cells, each cell's water kind (shore, river,
/// open water, waterfall) and static terrain biome/contamination flags, and an empty block grid.
/// </summary>
void Env_Build(void)
{
	EnvMap & m = _EnvMap;
	m = EnvMap();
	m.Built = true;
	_PlantCache.clear();
	m.Name = Scen != NULL ? Scen->ScenarioName : "";
	m.Area = Map.MapRect;
	m.Theater = (int)LastTheater;

	int x0 = MAP_CELL_W, y0 = MAP_CELL_H, x1 = -1, y1 = -1;
	for (int y = 0; y < MAP_CELL_H; y++) {
		for (int x = 0; x < MAP_CELL_W; x++) {
			if (!Map.Is_Valid(Cell(x, y))) continue;
			x0 = std::min(x0, x);
			y0 = std::min(y0, y);
			x1 = std::max(x1, x);
			y1 = std::max(y1, y);
		}
	}
	if (x1 < 0) return;
	m.X0 = x0;
	m.Y0 = y0;
	m.W = x1 - x0 + 1;
	m.H = y1 - y0 + 1;

	std::vector<uint8_t> ground(size_t(m.W) * size_t(m.H), EnvSound::GROUND_VOID);
	std::vector<uint8_t> kinds;
	std::vector<bool> const flowing = RMG_Flowing_Mountains();
	m.Static.assign(ground.size(), ENV_VOID);
	for (int y = 0; y < m.H; y++) {
		for (int x = 0; x < m.W; x++) {
			Cell const where(m.X0 + x, m.Y0 + y);
			if (!Map.Is_Valid(where)) continue;
			CellClass const & cell = Map[where];
			bool const is_mountain_fall = Env_Mountain_Fall(cell, flowing);
			ground[size_t(y) * size_t(m.W) + size_t(x)] = is_mountain_fall ? (uint8_t)EnvSound::GROUND_FALL : Env_Ground(cell);
			uint16_t flags = 0;
			if (is_mountain_fall) flags |= ENV_MOUNTAIN;
			if (Env_Creek(cell) != EnvSound::KIND_NONE) flags |= ENV_CREEK;
			if (Env_Poisoned(cell)) flags |= ENV_POISONED;
			if (cell.Is_Tile_Swamp() || In_Tile_Set(cell.ITType, IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount)) flags |= ENV_SWAMP;
			if (Env_Cave(cell)) flags |= ENV_CAVE;
			if (Env_Ice(cell)) flags |= ENV_ICE;
			if (Env_Sand(cell)) flags |= ENV_SAND;
			m.Static[size_t(y) * size_t(m.W) + size_t(x)] = flags;
		}
	}
	EnvSound::Classify_Water(ground, m.W, m.H, _EnvChannelCells, kinds);
	for (size_t i = 0; i < kinds.size(); i++) {
		if (m.Static[i] == ENV_VOID) continue;
		if ((m.Static[i] & ENV_CREEK) != 0) {
			kinds[i] = Env_Creek(Map[Cell(m.X0 + (int)(i % size_t(m.W)), m.Y0 + (int)(i / size_t(m.W)))]);
		}
		m.Static[i] |= (uint16_t)kinds[i];
	}
	m.BW = (m.W + _EnvBlockCells - 1) / _EnvBlockCells;
	m.BH = (m.H + _EnvBlockCells - 1) / _EnvBlockCells;
	m.Blocks.assign(size_t(m.BW) * size_t(m.BH), EnvSound::Block());
}


/// What a cell of the box holds now: water, cave, swamp, ice, sand and poisoned ground from the static map, Tiberium,
/// veins, the veinhole, flora and trees from the cell itself.
EnvSound::CellFacts Env_Facts(uint16_t code, CellClass const & cell)
{
	EnvSound::CellFacts facts;
	facts.Water = (uint8_t)(code & 0x00FF);
	facts.WaterShare = (code & ENV_CREEK) != 0 ? EnvSound::CREEK_SHARE : (code & ENV_MOUNTAIN) != 0 ? EnvSound::MOUNTAIN_FALL_SHARE : 1.0f;
	facts.Mold = (code & ENV_POISONED) != 0;
	facts.Swamp = (code & ENV_SWAMP) != 0;
	facts.Cave = (code & ENV_CAVE) != 0;
	facts.Ice = (code & ENV_ICE) != 0;
	facts.Sand = (code & ENV_SAND) != 0;
	if (cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
		facts.VeinHole = true;
	} else if (cell.Overlay == OVERLAY_VEINS) {
		facts.Vein = true;
	} else if (cell.Overlay != OVERLAY_NONE) {
		TiberiumType const tib = Which_Tiberium_Type(cell.Overlay);
		if (tib != TIBERIUM_NONE && (int)tib < Tiberiums.Count()) {
			// The first Tiberium (Riparius) is the green one; the others are drawn blue.
			facts.Tiberium = ((int)tib != 0 && Tiberiums[(int)tib]->Color != Tiberiums[0]->Color) ? 2 : 1;
			facts.Ripe = (float)(std::min((int)cell.OverlayData, OVERLAYDATA_TIBERIUM_MAX) + 1) / (float)(OVERLAYDATA_TIBERIUM_MAX + 1);
		}
	}
	TerrainClass const * terrain = cell.Cell_Terrain();
	if (terrain != NULL && terrain->Class != NULL) {
		if (terrain->Class->IsVeinhole) {
			facts.VeinHole = true;
		} else {
			EnvSound::Plant const plant = Env_Plant(terrain->Class);
			facts.Flora = plant == EnvSound::PLANT_FLORA;
			facts.Tree = plant == EnvSound::PLANT_TREE;
			facts.LowPlant = plant == EnvSound::PLANT_LOW;
		}
	}
	if (LastTheater == THEATER_TOKYO) {
		BuildingClass const * b = cell.Cell_Building();
		if (b != NULL && b->Strength > 0 && b->Class != NULL) {
			char const * bname = b->Class->Name();
			if (bname != NULL && (std::strncmp(bname, "TKSHRN", 6) == 0 || std::strncmp(bname, "TKTMPL", 6) == 0
				|| std::strncmp(bname, "TKPAGD", 6) == 0 || std::strncmp(bname, "TKTORI", 6) == 0)) {
				facts.Shrine = true;
			} else if (b->Class->IsInsignificant || b->Class->CanBeOccupied) {
				facts.Urban = true;
			}
		}
	}
	return(facts);
}


/// Counts what one block shows the player now, nothing under the shroud.
void Env_Count(int index)
{
	EnvMap & m = _EnvMap;
	EnvSound::Block & block = m.Blocks[index];
	EnvSound::Clear(block);
	block.Stamp = m.Update;
	int const bx = (index % m.BW) * _EnvBlockCells;
	int const by = (index / m.BW) * _EnvBlockCells;
	for (int y = by; y < std::min(by + _EnvBlockCells, m.H); y++) {
		for (int x = bx; x < std::min(bx + _EnvBlockCells, m.W); x++) {
			uint16_t const code = m.Static[size_t(y) * size_t(m.W) + size_t(x)];
			if (code == ENV_VOID) continue;
			CellClass const & cell = Map[Cell(m.X0 + x, m.Y0 + y)];
			if (Map.Is_Shrouded_Apparent(cell.Cell_Coord())) continue;
			EnvSound::Add_Cell(block, x, y, Env_Facts(code, cell));
		}
	}
}


Coord Env_Coord(float x, float y)
{
	int const cx = std::clamp(_EnvMap.X0 + (int)x, 0, MAP_CELL_W - 1);
	int const cy = std::clamp(_EnvMap.Y0 + (int)y, 0, MAP_CELL_H - 1);
	return(Coord((int)((_EnvMap.X0 + x) * CELL_LEPTON_W), (int)((_EnvMap.Y0 + y) * CELL_LEPTON_H), Map[Cell(cx, cy)].Cell_Coord().Z));
}


/// <summary>
/// Environment: water lapping at the shore, rivers, open water, water caves, waterfalls, Tiberium
/// fields (green and blue, fuller as they ripen, stronger in an ion storm, with zoomed-in Geiger
/// scintillation), contaminated ground (veins, veinhole, Tiberium flora, mold, swamp goop with
/// zoomed-in chemical radiation), and biome terrain (day/night tree groves, snow ice sheets, desert
/// sand dunes, zoomed-in coastal gulls), heard only from what the player has uncovered.
/// </summary>
void Scan_Environment(unsigned long now_ms, float master)
{
	EnvMap & m = _EnvMap;
	if (master <= 0.0f) {
		Silence(_EnvSounds);
		Silence(_EnvLayers);
		Silence(_EnvDetails);
		for (auto & family : _EnvVoice) {
			for (EnvSound::Voice & voice : family) voice = EnvSound::Voice();
		}
		return;
	}
	Rect const & area = Map.MapRect;
	if (!m.Built || m.Theater != (int)LastTheater || m.Area.X != area.X || m.Area.Y != area.Y || m.Area.Width != area.Width
			|| m.Area.Height != area.Height || m.Name != (Scen != NULL ? Scen->ScenarioName : "")) {
		Silence(_EnvSounds);
		Silence(_EnvLayers);
		Silence(_EnvDetails);
		for (auto & family : _EnvVoice) {
			for (EnvSound::Voice & voice : family) voice = EnvSound::Voice();
		}
		Env_Build();
	}
	if (m.Blocks.empty()) return;
	m.Update++;
	float const dt = std::clamp((now_ms - _EnvLastMs) / 1000.0f, 0.0f, 0.5f);
	_EnvLastMs = now_ms;

	/*
		The blocks that can be heard: those whose middle is within the screen margin of the
		view. Only the block rows and columns under the view (and a block around it, for
		raised ground) are looked at.
	*/
	int const B = _EnvBlockCells;
	int cx0 = MAP_CELL_W, cy0 = MAP_CELL_H, cx1 = -MAP_CELL_W, cy1 = -MAP_CELL_H;
	int const margin = _ScreenMargin;
	Rect const shown = Camera_Zoom_Shown_Rect();
	int const sx0 = shown.X - TacticalRect.X - margin;
	int const sy0 = shown.Y - TacticalRect.Y - margin;
	int const sx1 = shown.X - TacticalRect.X + shown.Width + margin;
	int const sy1 = shown.Y - TacticalRect.Y + shown.Height + margin;
	Point2D const corners[4] = {
		Point2D(sx0, sy0), Point2D(sx1, sy0),
		Point2D(sx0, sy1), Point2D(sx1, sy1)
	};
	for (Point2D const & corner : corners) {
		Cell const c = TacticalMap->Pixel_To_Coord(corner).As_Cell();
		cx0 = std::min(cx0, (int)c.X);
		cy0 = std::min(cy0, (int)c.Y);
		cx1 = std::max(cx1, (int)c.X);
		cy1 = std::max(cy1, (int)c.Y);
	}
	int const bx0 = std::max(0, (cx0 - m.X0) / B - 1);
	int const by0 = std::max(0, (cy0 - m.Y0) / B - 1);
	int const bx1 = std::min(m.BW - 1, (cx1 - m.X0) / B + 1);
	int const by1 = std::min(m.BH - 1, (cy1 - m.Y0) / B + 1);

	static std::vector<EnvSound::Spot> spots;
	spots.clear();
	for (int by = by0; by <= by1; by++) {
		for (int bx = bx0; bx <= bx1; bx++) {
			Coord const at = Env_Coord(bx * B + B * 0.5f, by * B + B * 0.5f);
			float dx, dy;
			Outside_View(at, dx, dy);
			if (dx > (float)margin || dy > (float)margin) continue;
			float gain = 0.0f, pan = 0.0f;
			if (!Spatial.Place(at, gain, pan)) gain = 0.0f;
			spots.push_back(EnvSound::Spot{by * m.BW + bx, gain});
		}
	}

	/*
		Tiberium grows and is harvested, and the shroud lifts, so the blocks in reach are
		counted again in rotation, the longest uncounted first.
	*/
	static std::vector<int> due;
	due.clear();
	for (EnvSound::Spot const & s : spots) due.push_back(s.Block);
	size_t const count = std::min(due.size(), (size_t)_EnvRefreshBlocks);
	std::partial_sort(due.begin(), due.begin() + count, due.end(), [&m](int a, int b) {
		return(m.Blocks[a].Stamp != m.Blocks[b].Stamp ? m.Blocks[a].Stamp < m.Blocks[b].Stamp : a < b);
	});
	for (size_t i = 0; i < count; i++) Env_Count(due[i]);

	bool const ion = IonStormClass::Is_Ion_Storm_Active();
	float const zoom_detail = EnvSound::Zoom_Detail_Gain(Camera_Zoom());
	bool const daytime = Env_Is_Daytime();
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	FxAudio::DaylightWeights const dw = FxAudio::Daylight_Weights(look.Hour, look.LowSun, look.Moon);
	float const wind_mod = 0.85f + 0.35f * std::clamp(IonStormClass::Render_Wind_Storm(), 0.0f, 1.0f);
	float env_atmo_rain = 0.0f, env_atmo_snow = 0.0f, env_atmo_dust = 0.0f, env_atmo_wind = 0.0f;
	bool env_atmo_bliz = false;
	IonStormClass::Render_Atmo_Weather(env_atmo_rain, env_atmo_snow, env_atmo_dust, env_atmo_wind, env_atmo_bliz);
	float const env_rain = std::max(IonStormClass::Render_Is_Blizzard() ? 0.0f : (IonStormClass::Weather_Precip_Level() / 1024.0f), env_atmo_rain);
	float const env_dust = std::max(IonStormClass::Render_Dust_Level(), env_atmo_dust);
	float const storm_quiet = 1.0f - std::clamp(std::max({ env_rain, env_dust, ion ? 1.0f : 0.0f, IonStormClass::Render_Wind_Storm() * 0.7f }), 0.0f, 0.90f);
	float const step = dt / std::max(_EnvTuning.FadeSeconds, 0.01f);
	float cave_total = 0.0f;
	uint32_t kept_tree_extra = 0u;
	unsigned tree_slot = 0u;
	bool const birds = Scen != NULL && Scen->Theater == THEATER_PACIFICNW;
	auto sustain_tree_extra = [&](unsigned key, char const * prof, Coord const & pos, float g) {
		if (g <= 0.01f || !Spatial.Has_Profile(prof)) return;
		if (key < 32u) kept_tree_extra |= (1u << key);
		int & h = _EnvTreeExtra[key];
		if (!Spatial.Is_Active(h)) {
			h = Spatial.Start(prof, pos);
		}
		if (h != SpatialAudio::INVALID_EMITTER) {
			Spatial.Move(h, pos, 1.0f);
			Spatial.Set_Mix(h, g, 1.0f);
		}
	};
	static std::vector<EnvSound::Source> sources;
	Begin(_EnvSounds);
	Begin(_EnvLayers);
	Begin(_EnvDetails);
	for (int f = 0; f < EnvSound::FAMILY_COUNT; f++) {
		sources.clear();
		for (int kind = 0; kind < EnvSound::KIND_COUNT; kind++) {
			if (EnvSound::Family_Of(kind) == f) EnvSound::Gather(m.Blocks, m.BW, spots, kind, _EnvMergeBlocks, _EnvHalf[f], sources);
		}
		EnvSound::Update_Family(_EnvVoice[f], sources, _EnvCap[f], _EnvTuning, dt);

		float const family = master * _EnvLevel[f] * ((ion && f == EnvSound::FAMILY_TIBERIUM) ? _EnvIonBoost : 1.0f);
		for (EnvSound::Voice & voice : _EnvVoice[f]) {
			if (voice.Kind == EnvSound::KIND_NONE || voice.Level <= 0.0f) continue;
			Coord const at = Env_Coord(voice.X, voice.Y);
			float const intensity = (f == EnvSound::FAMILY_TIBERIUM) ? voice.Ripe : 1.0f;
			if (voice.Kind == EnvSound::KIND_CAVE) {
				cave_total += voice.Weight;
			}

			char const * profile = _EnvProfile[voice.Kind];
			int sustain_id = voice.Kind;
			float bed_gain = family * voice.Level;
			if (voice.Kind == EnvSound::KIND_TREES) {
				float const tree_base = family * voice.Level * (0.55f + 0.45f * zoom_detail) * wind_mod;
				if (dw.DayTrees > 0.02f) {
					Sustain(_EnvSounds, &voice, voice.Kind * 2, "Env_TreesDay", at, intensity, tree_base * dw.DayTrees * storm_quiet, 1.0f);
				}
				if (tree_slot < 16u) {
					if (dw.NightTrees > 0.02f) {
						sustain_tree_extra(tree_slot * 2u, "Env_TreesNight", at, tree_base * dw.NightTrees);
					}
					if (birds && dw.DawnBirds > 0.05f) {
						sustain_tree_extra(tree_slot * 2u + 1u, "Env_DawnBirds", at, tree_base * dw.DawnBirds * 0.75f * storm_quiet);
					}
					++tree_slot;
				}
				continue;
			} else if (voice.Kind == EnvSound::KIND_URBAN) {
				float const urban_base = family * voice.Level;
				float day_crowd_mod = 1.0f;
				float night_crowd_mod = 1.0f;
				if (UrbanDirector::Is_Active()) {
					float const crowd01 = static_cast<float>(std::clamp(UrbanDirector::Active_Crowd_Density_Percent(), 0, 100)) / 100.0f;
					day_crowd_mod = 0.55f + 0.65f * crowd01;
					night_crowd_mod = 0.65f + 0.45f * crowd01;
				}
				if (dw.DayTrees > 0.02f) {
					Sustain(_EnvSounds, &voice, voice.Kind * 2, "Env_UrbanDay", at, intensity, urban_base * dw.DayTrees * storm_quiet * day_crowd_mod, 1.0f);
				}
				if (dw.NightTrees > 0.02f) {
					Sustain(_EnvLayers, &voice, voice.Kind * 2 + 1, "Env_UrbanNight", at, intensity, urban_base * dw.NightTrees * night_crowd_mod, 1.0f);
				}
				Sustain(_EnvDetails, &voice, voice.Kind * 2 + 1, "Env_NeonHum", at, intensity, urban_base * (0.35f + 0.65f * dw.NightTrees) * (0.35f + 0.65f * zoom_detail), 1.0f);
				continue;
			} else if (voice.Kind == EnvSound::KIND_SHRINE) {
				bed_gain *= storm_quiet;
			} else if (voice.Kind == EnvSound::KIND_ICE || voice.Kind == EnvSound::KIND_SAND) {
				bed_gain *= (0.25f + 0.75f * zoom_detail);
			}
			bed_gain *= dw.NightHush;
			Sustain(_EnvSounds, &voice, sustain_id, profile, at, intensity, bed_gain, 1.0f);

			// A long coast adds the surf; a large vein field, a few flies.
			char const * layer = NULL;
			float layer_target = 0.0f;
			float layer_level = 0.0f;
			// Once on, a layer holds down to three quarters of the amount that started it.
			float const keep = (voice.Layer > 0.0f) ? 0.75f : 1.0f;
			if (voice.Kind == EnvSound::KIND_SHORE) {
				layer = "Env_Surf";
				layer_level = _EnvSurfLevel;
				layer_target = (voice.Weight >= (float)_EnvSurfCells * keep) ? voice.Level : 0.0f;
			} else if (voice.Kind == EnvSound::KIND_VEIN) {
				layer = "Env_Flies";
				layer_level = _EnvFliesLevel;
				layer_target = (voice.Weight >= (float)_EnvFliesCells * keep) ? voice.Level : 0.0f;
			}
			EnvSound::Approach(voice.Layer, layer_target, step);
			if (layer != NULL && voice.Layer > 0.0f) {
				float const layer_quiet = (voice.Kind == EnvSound::KIND_VEIN) ? storm_quiet : 1.0f;
				Sustain(_EnvLayers, &voice, voice.Kind, layer, at, 1.0f, family * voice.Layer * layer_level * layer_quiet, 1.0f);
			}

			// Zoomed-in detail layers: Geiger scintillation on Tiberium, toxic radiation on swamp/mold, coastal gulls by day.
			if (zoom_detail > 0.01f) {
				if (voice.Kind == EnvSound::KIND_TIB_GREEN || voice.Kind == EnvSound::KIND_TIB_BLUE) {
					Sustain(_EnvDetails, &voice, voice.Kind, "Env_TibRad", at, voice.Ripe, family * voice.Level * zoom_detail * _EnvTibRadLevel, 1.0f);
				} else if (voice.Kind == EnvSound::KIND_SWAMP || voice.Kind == EnvSound::KIND_MOLD) {
					Sustain(_EnvDetails, &voice, voice.Kind, "Env_ChemRad", at, 1.0f, family * voice.Level * zoom_detail * _EnvChemRadLevel, 1.0f);
				} else if (voice.Kind == EnvSound::KIND_SHORE && birds && daytime && voice.Weight >= (float)_EnvSurfCells * 0.75f) {
					Sustain(_EnvDetails, &voice, voice.Kind, "Env_Gulls", at, 1.0f, family * voice.Level * zoom_detail * _EnvGullsLevel * storm_quiet, 1.0f);
				}
			}
		}
	}
	Sweep(_EnvSounds);
	Sweep(_EnvLayers);
	Sweep(_EnvDetails);
	_CaveShare = std::clamp(cave_total / 12.0f, 0.0f, 1.0f);
	for (auto it = _EnvTreeExtra.begin(); it != _EnvTreeExtra.end(); ) {
		if (it->first >= 32u || (kept_tree_extra & (1u << it->first)) == 0u) {
			if (it->second != SpatialAudio::INVALID_EMITTER) Spatial.Stop(it->second);
			it = _EnvTreeExtra.erase(it);
		} else {
			++it;
		}
	}
}


void Scan_Fires(float master)
{
	if (!Options.IsFoleyDestruction || master <= 0.0f) {
		Stop_Handle_Map(_FireVoices);
		return;
	}
	Coord coords[4];
	bool large[4];
	int const n = CollapseFX::Collect_Smoldering_Fires(coords, large, 4);
	for (int i = 0; i < n; i++) {
		char const * prof = large[i] ? "Fire_Wreck" : "Fire_Small";
		if (!Spatial.Has_Profile(prof)) continue;
		unsigned const key = static_cast<unsigned>(i);
		int & h = _FireVoices[key];
		if (!Spatial.Is_Active(h)) {
			h = Spatial.Start(prof, coords[i]);
		}
		if (h != SpatialAudio::INVALID_EMITTER) {
			Spatial.Move(h, coords[i], 1.0f);
			Spatial.Set_Mix(h, master * (large[i] ? 0.75f : 0.55f), 1.0f);
		}
	}
	for (auto it = _FireVoices.begin(); it != _FireVoices.end(); ) {
		if (static_cast<int>(it->first) >= n) {
			if (it->second != SpatialAudio::INVALID_EMITTER) Spatial.Stop(it->second);
			it = _FireVoices.erase(it);
		} else {
			++it;
		}
	}
}


void Scan_Battle_Bed(unsigned long now_ms, float master)
{
	float const dt = (_LastBattleMs == 0ul) ? 0.1f : std::clamp((now_ms - _LastBattleMs) / 1000.0f, 0.0f, 0.5f);
	_LastBattleMs = now_ms;
	_BattleBed.Step(dt);
	if (!Options.IsFoleyDestruction || master <= 0.0f || _BattleBed.Intensity <= 0.08f || !Spatial.Has_Profile("Battle_Distant")) {
		if (_BattleBedHandle != SpatialAudio::INVALID_EMITTER) {
			Spatial.Stop(_BattleBedHandle);
			_BattleBedHandle = SpatialAudio::INVALID_EMITTER;
		}
		return;
	}
	Rect const shown = Camera_Zoom_Shown_Rect();
	Coord const centre = TacticalMap->Pixel_To_Coord(Point2D(shown.X - TacticalRect.X + shown.Width / 2, shown.Y - TacticalRect.Y + shown.Height / 2));
	Coord pos = centre;
	pos.X += static_cast<int>(std::lround(_BattleBed.DirX * 900.0f));
	pos.Y += static_cast<int>(std::lround(_BattleBed.DirY * 900.0f));
	if (!Spatial.Is_Active(_BattleBedHandle)) {
		_BattleBedHandle = Spatial.Start("Battle_Distant", pos);
	}
	if (_BattleBedHandle != SpatialAudio::INVALID_EMITTER) {
		Spatial.Move(_BattleBedHandle, pos, _BattleBed.Intensity);
		Spatial.Set_Mix(_BattleBedHandle, master * _BattleBed.Intensity * 0.65f, 1.0f);
	}
}


/// <summary>
/// Continuous 1.15 Hz fumikiri bell sustain driven directly from UrbanDirector's PresentationSnapshot
/// while XFLAG_ACTIVE & XFLAG_HAS_GUARD_PROP hold, with a smooth 250 ms fade-out as gates rise.
/// </summary>
void Scan_Crossing_Bells(unsigned long now_ms, float master)
{
	if (master <= 0.0f) {
		Stop_Crossing_Bells();
		return;
	}
	UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
	if (snap.Cap == UrbanDirectorMath::Capability::Disabled) {
		if (!_CrossingBells.empty()) {
			Stop_Crossing_Bells();
		}
		return;
	}

	bool const is_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
	char const * const profile = is_tokyo ? "Tky_FumikiriBell" : "Train_CrossingBell";
	if (!Spatial.Has_Profile(profile)) {
		Stop_Crossing_Bells();
		return;
	}

	// 2.5 full cycles at 1.15 Hz (~2174 ms) seamlessly aligns the 4-strike tky_fumikiri_bell.wav clip.
	constexpr unsigned long BELL_SUSTAIN_PERIOD_MS = 2174ul;
	constexpr unsigned long GATE_RISE_FADEOUT_MS = 250ul;
	float const bell_gain = master * 0.90f;

	for (auto & kv : _CrossingBells) {
		kv.second.Kept = false;
	}

	for (uint8_t ci = 0u; ci < snap.CrossingCount; ++ci) {
		UrbanDirectorMath::CrossingRuntime const & rt = snap.CrossingStates[ci];
		if ((rt.Flags & UrbanDirectorMath::XFLAG_ACTIVE) == 0u
			|| (rt.Flags & UrbanDirectorMath::XFLAG_HAS_GUARD_PROP) == 0u) {
			continue;
		}
		UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[ci];
		Coord pos(static_cast<int>(def.CellX) * CELL_LEPTON_W + (CELL_LEPTON_W / 2),
			static_cast<int>(def.CellY) * CELL_LEPTON_H + (CELL_LEPTON_H / 2), 0);
		pos.Z = Map.Get_Height_GL(pos);
		if (Map.Is_Shrouded_Apparent(pos) || Map.Is_Fogged_Apparent(pos)) {
			continue;
		}
		float dx = 0.0f, dy = 0.0f;
		Outside_View(pos, dx, dy);
		if (dx > (float)_ScreenMargin || dy > (float)_ScreenMargin) {
			continue;
		}

		uint64_t const key = RailFX::Pack_Cell_Key(def.CellX, def.CellY);
		CrossingBellVoice & voice = _CrossingBells[key];
		voice.Kept = true;
		voice.FadingOut = false;
		voice.At = pos;

		bool const need_trigger = !Spatial.Is_Active(voice.Handle)
			|| (now_ms >= voice.LastTriggerMs && (now_ms - voice.LastTriggerMs) >= BELL_SUSTAIN_PERIOD_MS);
		if (need_trigger) {
			if (voice.Handle != SpatialAudio::INVALID_EMITTER && Spatial.Is_Active(voice.Handle)) {
				Spatial.Stop(voice.Handle);
			}
			voice.Handle = Spatial.Start(profile, pos);
			voice.LastTriggerMs = now_ms;
		}
		if (voice.Handle != SpatialAudio::INVALID_EMITTER) {
			Spatial.Move(voice.Handle, pos, 1.0f);
			Spatial.Set_Mix(voice.Handle, bell_gain, 1.0f);
		}
	}

	for (auto it = _CrossingBells.begin(); it != _CrossingBells.end(); ) {
		CrossingBellVoice & voice = it->second;
		if (voice.Kept) {
			++it;
			continue;
		}
		if (!Spatial.Is_Active(voice.Handle)) {
			it = _CrossingBells.erase(it);
			continue;
		}
		if (!voice.FadingOut) {
			voice.FadingOut = true;
			voice.FadeStartMs = now_ms;
		}
		unsigned long const elapsed = (now_ms >= voice.FadeStartMs) ? (now_ms - voice.FadeStartMs) : GATE_RISE_FADEOUT_MS;
		if (elapsed >= GATE_RISE_FADEOUT_MS) {
			Spatial.Stop(voice.Handle);
			it = _CrossingBells.erase(it);
		} else {
			float const remain = 1.0f - static_cast<float>(elapsed) / static_cast<float>(GATE_RISE_FADEOUT_MS);
			Spatial.Move(voice.Handle, voice.At, 1.0f);
			Spatial.Set_Mix(voice.Handle, bell_gain * std::clamp(remain, 0.0f, 1.0f), 1.0f);
			++it;
		}
	}
}


/// <summary>
/// Plays what Ambience::Event queued: collapses and train spatial audio cues are heard if
/// the player can see the place and the per-event cooldown allows.
/// </summary>
void Play_Events(long frame, unsigned long now_ms, float weather_master, float vehicle_master)
{
	bool const sustained_bells = (UrbanDirector::Get_Presentation_Snapshot().Cap != UrbanDirectorMath::Capability::Disabled);
	for (Happening const & h : _Events) {
		if (Map.Is_Shrouded_Apparent(h.At)) continue;
		float dx, dy;
		Outside_View(h.At, dx, dy);
		if (dx > (float)_ScreenMargin || dy > (float)_ScreenMargin) continue;

		if (h.Kind == Ambience::EVENT_COLLAPSE) {
			if (now_ms - _LastCollapse < (unsigned long)_CollapseGap) continue;
			Play("Collapse", h.At, weather_master, 1.0f);
			_LastCollapse = now_ms;
			continue;
		}

		if (Map.Is_Fogged_Apparent(h.At)) continue;
		Cell const cell = h.At.As_Cell();
		bool const is_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
		if (h.Kind == Ambience::EVENT_TRAIN_HORN) {
			uint64_t const key = RailFX::Pack_Cell_Key(cell.X / 8, cell.Y / 8);
			if (_RailLimiter.Allow(RailFX::RailEventKind::Horn, key, static_cast<uint64_t>(now_ms))) {
				Play(is_tokyo ? "Tky_TrainHornElec" : "Train_Horn", h.At, vehicle_master, 1.0f);
			}
		} else if (h.Kind == Ambience::EVENT_TRAIN_CROSSING_BELL) {
			// When UrbanDirector is active, Scan_Crossing_Bells sustains the 1.15 Hz bell + 250 ms gate-rise fade-out.
			if (sustained_bells) continue;
			if (!Rail_Crossing_Has_Guard_For_Audio(cell)) continue;
			uint64_t const key = RailFX::Pack_Cell_Key(cell.X, cell.Y);
			if (_RailLimiter.Allow(RailFX::RailEventKind::CrossingBell, key, static_cast<uint64_t>(now_ms))) {
				Play(is_tokyo ? "Tky_FumikiriBell" : "Train_CrossingBell", h.At, vehicle_master * 0.90f, 1.0f);
			}
		} else if (h.Kind == Ambience::EVENT_TRAIN_BRAKE) {
			uint64_t const key = RailFX::Pack_Cell_Key(cell.X / 8, cell.Y / 8);
			if (_RailLimiter.Allow(RailFX::RailEventKind::Brake, key, static_cast<uint64_t>(now_ms))) {
				Play(is_tokyo ? "Tky_MaglevStop" : "Train_Brake", h.At, vehicle_master * 0.85f, 1.0f);
			}
		} else if (h.Kind == EVENT_TRAIN_STATION_CHIME) {
			uint64_t const key = RailFX::Pack_Cell_Key(cell.X / 4, cell.Y / 4);
			if (is_tokyo && _RailLimiter.Allow(RailFX::RailEventKind::StationChime, key, static_cast<uint64_t>(now_ms))) {
				Play("Tky_StationChime", h.At, vehicle_master * 0.85f, 1.0f);
			}
		} else if (h.Kind >= Ambience::EVENT_ROAD_SIREN_POLICE && h.Kind <= Ambience::EVENT_ROAD_CROSSWALK_CHIME) {
			static unsigned long const ROAD_GAP_MS[9] = { 4200, 4200, 4200, 3200, 1800, 2200, 18000, 3800, 1200 };
			static char const * const ROAD_PROFILES[9] = {
				"Road_Siren_Police", "Road_Siren_Fire", "Road_Siren_Ambulance",
				"Road_Horn", "Road_WaterSpray", "Road_Triage",
				"Road_Civic_Lockdown", "Road_Crowd_Panic", "Road_Crosswalk_Chime"
			};
			constexpr long CROSSWALK_CHIME_INTERSECTION_TICKS = 60;
			int const idx = static_cast<int>(h.Kind) - static_cast<int>(Ambience::EVENT_ROAD_SIREN_POLICE);
			if (idx >= 0 && idx < 9 && (now_ms - _LastRoadMs[idx] >= ROAD_GAP_MS[idx])) {
				if (h.Kind == Ambience::EVENT_ROAD_CROSSWALK_CHIME) {
					if (Camera_Zoom() < 1.0f) {
						continue;
					}
					uint64_t const xwalk_key = RailFX::Pack_Cell_Key(cell.X / 4, cell.Y / 4);
					auto xit = _LastCrosswalkChimeFrame.find(xwalk_key);
					if (xit != _LastCrosswalkChimeFrame.end()
						&& frame >= xit->second
						&& (frame - xit->second) < CROSSWALK_CHIME_INTERSECTION_TICKS) {
						continue;
					}
					_LastCrosswalkChimeFrame[xwalk_key] = frame;
				}
				_LastRoadMs[idx] = now_ms;
				float const scale = (h.Kind == Ambience::EVENT_ROAD_CROSSWALK_CHIME) ? 0.65f
					: ((h.Kind == Ambience::EVENT_ROAD_CIVIC_LOCKDOWN) ? 0.90f : 0.80f);
				Play(ROAD_PROFILES[idx], h.At, vehicle_master * scale, 1.0f);
			}
		}
	}
	_Events.clear();
}

}


void Ambience::Event(EventType kind, Coord const & at)
{
	if (!Options.IsAmbient || _Events.size() >= 32) return;
	Happening h;
	h.Kind = kind;
	h.At = at;
	_Events.push_back(h);
}


void Stop_Low_Power_Hum(void)
{
	if (_LowPowerLoop != SpatialAudio::INVALID_EMITTER) {
		if (Spatial.Available()) Spatial.Stop(_LowPowerLoop);
		_LowPowerLoop = SpatialAudio::INVALID_EMITTER;
	}
	AudioEngine::Set_Brownout(0.0f);
}


void Update_Water_Entries(long frame, unsigned long now_ms)
{
	if (frame - _WaterPruneFrame > TICKS_PER_SECOND * 30 || _WaterEntries.size() > 4096) {
		for (auto it = _WaterEntries.begin(); it != _WaterEntries.end(); ) {
			it = (frame - it->second.Seen > TICKS_PER_SECOND * 10) ? _WaterEntries.erase(it) : std::next(it);
		}
		_WaterPruneFrame = frame;
	}

	static VocType const splash_vocs[3] = { VOC_SSPLASH1, VOC_SSPLASH2, VOC_SSPLASH3 };
	auto check_object = [&](TechnoClass const * obj, bool is_unit) {
		if (obj == NULL || !obj->IsActive || obj->IsInLimbo || obj->Strength <= 0 || obj->IsSinking) {
			return;
		}
		Coord const pos = obj->PositionCoord;
		if (!Map.In_Radar(pos)) {
			return;
		}
		int const max_agl = is_unit ? BRIDGE_LEPTON_HEIGHT : LEVEL_LEPTON_H;
		bool const low_surface = !obj->IsOnBridge && !obj->IsFalling && (obj->HeightAGL < max_agl);
		bool const is_amphib = is_unit && obj->RTTI == RTTI_UNIT
			&& static_cast<UnitClass const *>(obj)->Class != NULL
			&& static_cast<UnitClass const *>(obj)->Class->Speed == SPEED_AMPHIBIOUS;
		Coord splash_pos = pos;
		bool in_water = low_surface && (Surface_At(pos, obj->IsOnBridge) == SURF_WATER);
		if (low_surface && is_amphib) {
			UnitClass const * u = static_cast<UnitClass const *>(obj);
			AmphibFXMath::HullAxes const axes = AmphibFXMath::Axes_From_Heading(static_cast<float>(u->PrimaryFacing.Current().As_Radian()));
			float const sign = u->IsReverseDriving ? -1.0f : 1.0f;
			Coord lead = pos;
			lead.X += static_cast<int>(std::lround(axes.Forward.X * sign * AmphibFXMath::HALF_LEN_LEPTONS));
			lead.Y += static_cast<int>(std::lround(axes.Forward.Y * sign * AmphibFXMath::HALF_LEN_LEPTONS));
			if (Map.In_Radar(lead) && Surface_At(lead, obj->IsOnBridge) == SURF_WATER) {
				if (!in_water) {
					splash_pos = lead;
				}
				in_water = true;
			}
		}
		uint64_t const key = (static_cast<uint64_t>(obj->RTTI) << 32) | static_cast<uint64_t>(static_cast<uint32_t>(obj->ID));
		auto it = _WaterEntries.find(key);
		if (it == _WaterEntries.end()) {
			_WaterEntries.emplace(key, WaterEntry{ in_water, frame, 0ul, pos });
			return;
		}
		bool const entered = !it->second.InWater && in_water;
		bool const exited_amphib = is_amphib && it->second.InWater && !in_water;
		if (entered || exited_amphib) {
			if (now_ms - it->second.LastSplashMs >= 1200ul
				&& !Map.Is_Shrouded_Apparent(splash_pos) && !Map.Is_Fogged_Apparent(splash_pos)
				&& obj->Visual_Character() == VISUAL_NORMAL) {
				unsigned const sidx = (static_cast<unsigned>(obj->ID) * 29u + static_cast<unsigned>(frame) * 7u + static_cast<unsigned>(splash_pos.X) + static_cast<unsigned>(splash_pos.Y) * 3u) % 3u;
				VocType const voc = splash_vocs[sidx];
				VocClass * v = (is_amphib && voc != VOC_NONE) ? VocClass_From_Name(Voc_Name(voc)) : NULL;
				if (v != NULL && Options.EffectsOther > 0.0f) {
					long const df = std::max(1L, frame - it->second.Seen);
					Coord d = pos - it->second.LastPos;
					d.Z = 0;
					float const speed_lpt = static_cast<float>(d.Length()) / static_cast<float>(df);
					float const speed_k = std::clamp(speed_lpt / AmphibFXMath::REF_SPEED_LPT, 0.0f, 1.25f);
					float const gain = entered ? (0.70f + 0.35f * speed_k) : (0.42f + 0.30f * speed_k);
					float const trim = Options.EffectsOther * gain;
					if (!v->Play_World(splash_pos, trim)) {
						v->Play_World_Fallback(splash_pos, trim);
					}
				} else {
					Sound_Effect(voc, splash_pos);
				}
				it->second.LastSplashMs = now_ms;
			}
		}
		it->second.InWater = in_water;
		it->second.Seen = frame;
		it->second.LastPos = pos;
	};

	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * u = Units[i];
		if (u != NULL && !u->IsInTransport
				&& (u->Class == NULL || !WaterSplash::Should_Skip_Unit_Water_Entry(u->Class->Speed, (u->Class->Locomotor == CLSID_HoverLocomotion) != 0))) {
			check_object(u, true);
		}
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * inf = Infantry[i];
		if (inf != NULL && !inf->IsInTransport) {
			check_object(inf, false);
		}
	}
}


void Update_Low_Power_Audio(bool active, bool paused)
{
	Theme.Set_Low_Power_Hold(active);
	bool const want = active && !paused && Options.LowPowerInterference && Spatial.Available() && !Debug_Quiet && Options.SoundVolume > 0.0f;
	AudioEngine::Set_Brownout(want ? 1.0f : 0.0f);
	if (!want || !Spatial.Has_Profile("Base_LowPower")) {
		if (_LowPowerLoop != SpatialAudio::INVALID_EMITTER && Spatial.Available()) {
			Spatial.Stop(_LowPowerLoop);
			_LowPowerLoop = SpatialAudio::INVALID_EMITTER;
		}
		return;
	}
	Rect const shown = Camera_Zoom_Shown_Rect();
	Coord const centre = TacticalMap->Pixel_To_Coord(Point2D(shown.X - TacticalRect.X + shown.Width / 2, shown.Y - TacticalRect.Y + shown.Height / 2));
	if (!Spatial.Is_Active(_LowPowerLoop)) {
		_LowPowerLoop = Spatial.Start("Base_LowPower", centre);
	}
	if (_LowPowerLoop != SpatialAudio::INVALID_EMITTER) {
		Spatial.Move(_LowPowerLoop, centre, 1.0f);
		Spatial.Set_Mix(_LowPowerLoop, 0.21f, 1.0f);	// The ambient bus carries the effects slider.
	}
}


/// Reads the terrain type names a theater's control file adds to the Tiberium flora of SPATIAL.INI.
void Ambience::Read_Theater(CCINIClass const & ini, char const * theater)
{
	_TheaterFlora.clear();
	_PlantCache.clear();
	for (std::string const & prefix : Split(ini.Get_String("Ambience", "EnvFlora"))) {
		if (!prefix.empty()) _TheaterFlora.push_back(Upper(prefix));
	}
	if (!_TheaterFlora.empty()) {
		DebugString("[AMBIENCE] %s: %d more beginnings of names are heard as Tiberium flora\n", theater, (int)_TheaterFlora.size());
	}
}


void Ambience::Log_Environment(Cell const & cell)
{
	Env_Build();
	EnvMap const & m = _EnvMap;
	if (m.Blocks.empty()) return;
	int const column = ((int)cell.X - m.X0) / _EnvBlockCells;
	int const row = ((int)cell.Y - m.Y0) / _EnvBlockCells;
	EnvSound::Block here;
	EnvSound::Block all;
	for (int y = 0; y < m.H; y++) {
		for (int x = 0; x < m.W; x++) {
			uint16_t const code = m.Static[size_t(y) * size_t(m.W) + size_t(x)];
			if (code == ENV_VOID) continue;
			EnvSound::CellFacts const facts = Env_Facts(code, Map[Cell(m.X0 + x, m.Y0 + y)]);
			EnvSound::Add_Cell(all, x, y, facts);
			if (x / _EnvBlockCells == column && y / _EnvBlockCells == row) EnvSound::Add_Cell(here, x, y, facts);
		}
	}
	std::string text;
	for (int k = 0; k < EnvSound::KIND_COUNT; k++) {
		if (all.K[k].Weight <= 0.0f) continue;
		char part[64];
		std::snprintf(part, sizeof(part), " %s %.2f of %.2f,", _EnvProfile[k] + 4, here.K[k].Weight, all.K[k].Weight);
		text += part;
	}
	DebugString("[AMBIENCE] weights of the block of cell %d,%d and of the whole map:%s %d by %d blocks\n", (int)cell.X, (int)cell.Y, text.c_str(), m.BW, m.BH);
}


void Ambience::Reset(void)
{
	Bind_Rail_Event_Sink();
	_Events.clear();
	_LowPower = -1;
	_FlashSeen = -1;
	_ThunderAt = 0;
	_ImpactLimiter.Reset();
	_BattleBed.Reset();
	_LastIdleMoveMs = 0;
	_LastRuinsCreakMs = 0;
	_LastTurretServoMs = 0;
	_LastBattleMs = 0;
	Stop_Low_Power_Hum();
	Theme.Clear_Low_Power_Hold();
	if (Spatial.Available()) Silence_All();
	_Engines.clear();
	_Grounds.clear();
	_Troops.clear();
	_AirEngines.clear();
	_Columns.clear();
	_Jets.clear();
	_Tracks.clear();
	_Steps.clear();
	_PendingSteps.clear();
	_TrainTracks.clear();
	_CrossingBells.clear();
	_LastCrosswalkChimeFrame.clear();
	std::fill(std::begin(_LastRoadMs), std::end(_LastRoadMs), 0ul);
	_RailLimiter.Reset();
	_WaterEntries.clear();
	_WaterPruneFrame = -1;
	_LastIdleAt = 0;
	_TypeCache.clear();
	_WalkCache.clear();
	_EnvMap.Built = false;
	_LastFrame = -1;
	LifeSound::Reset(_LifeLimiter);
}


void Ambience::End_Match(bool cut_voice)
{
	if (cut_voice) Stop_Speaking();
	Reset();
	Stop_Low_Power_Hum();
	AudioEngine::Set_Brownout(0.0f);
	Shell_Update_Holo_Hum(false);
	Theme.Clear_Low_Power_Hold();
	UnitChatter::Reset();
	Radar_Movie_Volume_Reset();
	Hud_Transmission_Reset();
	Audio.Release_Volume_Duck();
	Announce_Duck_Reset();
	if (Spatial.Available()) Spatial.Stop_All();
	Audio.Stop_Effects();
}


bool Ambience::Is_Lifeform(TechnoClass const * techno)
{
	if (techno == NULL) return(false);
	if (techno->TClass != NULL && techno->TClass->HabitatTerms.IsLocked) return(true);
	if (techno->What_Am_I() == RTTI_INFANTRY) return(static_cast<InfantryClass const *>(techno)->Class->IsDoggie);
	if (techno->What_Am_I() == RTTI_UNIT) {
		UnitTypeClass const * type = static_cast<UnitClass const *>(techno)->Class;
		return(type->IsJellyfish || type->IsSmallVisceroid || type->IsLargeVisceroid);
	}
	return(false);
}


static bool Allow_Lifeform_Sound(int sound, Coord const & at, float trim)
{
	if (!ScenarioActive || TacticalMap == NULL || Debug_Map
			|| TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		return(false);
	}
	if (trim <= 0.0f || Options.SoundVolume <= 0.0f) return(false);
	if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at)) return(false);
	float dx, dy;
	Outside_View(at, dx, dy);
	if (!LifeSound::Within_Earshot(dx, dy)) return(false);
	return(LifeSound::Allow(_LifeLimiter, sound, (int)at.X, (int)at.Y, static_cast<uint32_t>(Wall_Ms())));
}


bool Ambience::Lifeform_Death(char const * type, Coord const & at)
{
	std::string const key = std::string("LifeformDeath@") + type;
	std::string file;
	float level;
	Spatial.World_Sound(key.c_str(), file, level);
	if (file.empty()) return(false);

	float const trim = LifeSound::Lifeform_Trim(Options.EffectsOther);
	LifeSound::Limiter const previous = _LifeLimiter;
	// Keep each type separate from the low-numbered stock sounds in the herd limiter.
	int const sound = 0x40000000 | int(std::hash<std::string>{}(key) & 0x3fffffff);
	if (!Allow_Lifeform_Sound(sound, at, trim)) return(true);
	if (Spatial.Play_World(key.c_str(), nullptr, at, trim, 50)) return(true);
	_LifeLimiter = previous;
	return(false);
}


void Ambience::Lifeform_Sound(VocClass & voc, Coord const & at, char const * context)
{
	float const trim = LifeSound::Lifeform_Trim(Options.EffectsOther);
	if (!Allow_Lifeform_Sound((int)voc.Voc_Type(), at, trim)) return;
	if (!voc.Play_World(at, trim, context, LifeSound::LIFEFORM_BUS_AMBIENT)) {
		voc.Play_World_Fallback(at, trim);
	}
}


void Ambience::Update(void)
{
	Bind_Rail_Event_Sink();
	unsigned long now_ms = Wall_Ms();
	// Pump at render cadence so delays shorter than a scan remain distinct.
	auto play_due = [now_ms]() {
		for (auto it = _PendingSteps.begin(); it != _PendingSteps.end(); ) {
			unsigned long const age = now_ms - it->Start;
			if (age < it->Delay) { ++it; continue; }
			if (age < 200 && it->Sound >= 0 && it->Sound < (int)_Walkers.size()
					&& Options.IsAmbient && ScenarioActive && PlayerPtr && TacticalMap && !Debug_Map && Spatial.Available()) {
				WalkerSound const & def = _Walkers[it->Sound];
				Play(def.Step, it->Pos, it->Gain, def.Pitch * it->Pitch);
				if (it->Accent && !def.Accent.empty()) Play(def.Accent, it->Pos, it->Gain * _AccentLevel, it->Pitch);
			}
			it = _PendingSteps.erase(it);
		}
	};
	if (now_ms - _LastScan < 33) {
		if (now_ms - _FrameMovedAt <= 400) play_due();
		return;
	}
	_LastScan = now_ms;

	/*
	**	A game that is not advancing (paused, a menu up) falls silent, and a frame counter
	**	that has gone backwards means a new game: nothing remembered still applies.
	*/
	long const frame = static_cast<long>(Frame);
	if (frame < _LastFrame) Ambience::Reset();
	bool paused = false;
	if (frame != _LastFrame) {
		_LastFrame = frame;
		_FrameMovedAt = now_ms;
	} else if (now_ms - _FrameMovedAt > 400) {
		paused = true;
	}

	bool const in_match = ScenarioActive && GameActive && !Debug_Map && PlayerPtr != NULL && !PlayerPtr->IsObserver && TacticalMap != NULL
			&& TacticalRect.Width > 0 && TacticalRect.Height > 0;
	bool const low_power = in_match && PlayerPtr->Drain > 0 && PlayerPtr->Power < PlayerPtr->Drain;
	Update_Low_Power_Audio(low_power, paused);
	if (in_match && !paused) {
		Shell_Update_Holo_Hum(false);
		Update_Water_Entries(frame, now_ms);
	}

	if (!Options.IsAmbient || !Spatial.Available() || !ScenarioActive || PlayerPtr == NULL || TacticalMap == NULL || Debug_Map
			|| TacticalRect.Width <= 0 || TacticalRect.Height <= 0) {
		if (Any_Voices()) Silence_All();
		return;
	}
	if (!_Loaded) Load();

	if (paused) {
		if (Any_Voices()) Silence_All();
		return;
	}

	if (frame - _PruneFrame > TICKS_PER_SECOND * 30 || _Tracks.size() > 4096 || _Steps.size() > 4096 || _TrainTracks.size() > 512) {
		for (auto it = _Tracks.begin(); it != _Tracks.end(); ) {
			it = (frame - it->second.Seen > TICKS_PER_SECOND * 10) ? _Tracks.erase(it) : std::next(it);
		}
		for (auto it = _Steps.begin(); it != _Steps.end(); ) {
			it = (frame - std::max(it->second.Seen, it->second.JoinedAt) > TICKS_PER_SECOND * 10) ? _Steps.erase(it) : std::next(it);
		}
		for (auto it = _TrainTracks.begin(); it != _TrainTracks.end(); ) {
			it = (frame - it->second.Seen > TICKS_PER_SECOND * 10) ? _TrainTracks.erase(it) : std::next(it);
		}
		for (auto it = _LastCrosswalkChimeFrame.begin(); it != _LastCrosswalkChimeFrame.end(); ) {
			it = (frame < it->second || frame - it->second > TICKS_PER_SECOND * 30) ? _LastCrosswalkChimeFrame.erase(it) : std::next(it);
		}
		_RailLimiter.Prune(static_cast<uint64_t>(now_ms));
		_PruneFrame = frame;
	}

	/*
	**	The overall level goes to the audio system as a master, applied after it has held the
	**	whole stack to its budget, so it is a true ceiling on how loud the layer can get. The
	**	slider is shaped (to the power 1.5) so that its lower half gives fine control of quiet
	**	levels. Each kind of sound then has its own trim.
	*/
	float const level = std::clamp(Options.AmbientVolume, 0.0f, 1.0f);
	Spatial.Set_Master(std::pow(level, 1.5f));

	Begin(_Columns);
	Scan_Movers(Units, _Engines, _VehicleVoices, false, frame, now_ms, std::clamp(Options.AmbientVehicles, 0.0f, 1.0f));
	play_due();
	if (_AirVoices > 0) Scan_Movers(Aircraft, _AirEngines, _AirVoices, true, frame, now_ms, std::clamp(Options.AmbientAircraft, 0.0f, 1.0f));
	Sweep(_Columns);
	if (_StepVoices > 0 || _JetVoices > 0) Scan_Infantry(frame, now_ms, std::clamp(Options.AmbientInfantry, 0.0f, 1.0f));
	Scan_Weather(now_ms, std::clamp(Options.AmbientWeather, 0.0f, 1.0f));
	Scan_Crossing_Bells(now_ms, std::clamp(Options.AmbientVehicles, 0.0f, 1.0f));
	Play_Events(frame, now_ms, std::clamp(Options.AmbientWeather, 0.0f, 1.0f), std::clamp(Options.AmbientVehicles, 0.0f, 1.0f));
	if (_BaseVoices > 0) Scan_Base(now_ms, std::clamp(Options.AmbientBase, 0.0f, 1.0f));
	Scan_Environment(now_ms, std::clamp(Options.AmbientEnvironment, 0.0f, 1.0f));
	Scan_Monsters(std::clamp(Options.AmbientEnvironment, 0.0f, 1.0f));
	Scan_Fires(std::clamp(Options.AmbientWeather, 0.0f, 1.0f));
	Scan_Battle_Bed(now_ms, std::clamp(Options.AmbientWeather, 0.0f, 1.0f));
}


namespace {
void Play_Cue_List(FxAudio::CueList const & list, Coord const & at, float gain_scale)
{
	for (int i = 0; i < list.Count; i++) {
		FxAudio::Cue const & cue = list.Items[static_cast<std::size_t>(i)];
		if (cue.Profile == nullptr || !Spatial.Has_Profile(cue.Profile)) continue;
		int const h = Spatial.Play_Once_Delayed(cue.Profile, at, cue.DelayMs, 1.0f);
		if (h != SpatialAudio::INVALID_EMITTER) {
			Spatial.Set_Mix(h, cue.Gain * gain_scale, cue.Pitch);
		}
		if (cue.Concussion > 0.0f) {
			Spatial.Trigger_Concussion(at, cue.Concussion);
		}
	}
}
}


void Ambience::On_Building_Collapse(Coord const & at, int mode, int effect, int material, int size_kind, bool c4_kill)
{
	Theme.Note_Combat_Event(0.35f);
	if (!Options.IsFoleyDestruction || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f) return;
	FxAudio::CueList const cues = FxAudio::Plan_Building_Collapse(mode, effect, material, size_kind, c4_kill);
	Play_Cue_List(cues, at, std::clamp(Options.EffectsExplosions, 0.0f, 1.0f));
}


void Ambience::On_Vehicle_Death(Coord const & at, int archetype, int env, int warhead, bool turret_blowoff)
{
	Theme.Note_Combat_Event(0.20f);
	if (!Options.IsFoleyDestruction || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f) return;
	FxAudio::CueList const cues = FxAudio::Plan_Vehicle_Death(archetype, env, warhead, turret_blowoff);
	Play_Cue_List(cues, at, std::clamp(Options.EffectsExplosions, 0.0f, 1.0f));
}


void Ambience::On_Aircraft_Crash_Start(unsigned unit_id, Coord const & at)
{
	if (!Options.IsFoleyDestruction || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f) return;
	if (!Spatial.Has_Profile("Air_SpiralWhine")) return;
	auto it = _CrashLoops.find(unit_id);
	if (it != _CrashLoops.end() && it->second != SpatialAudio::INVALID_EMITTER) {
		Spatial.Stop(it->second);
	}
	int const h = Spatial.Start("Air_SpiralWhine", at);
	if (h != SpatialAudio::INVALID_EMITTER) {
		Spatial.Set_Mix(h, 0.85f * std::clamp(Options.EffectsOther, 0.0f, 1.0f), 1.0f);
		_CrashLoops[unit_id] = h;
	}
}


void Ambience::On_Aircraft_Crash_Move(unsigned unit_id, Coord const & at)
{
	auto it = _CrashLoops.find(unit_id);
	if (it == _CrashLoops.end()) return;
	if (Spatial.Is_Active(it->second)) {
		Spatial.Move(it->second, at, 1.0f);
	}
}


void Ambience::On_Aircraft_Crash_Impact(unsigned unit_id, Coord const & at, int env)
{
	auto it = _CrashLoops.find(unit_id);
	if (it != _CrashLoops.end()) {
		if (it->second != SpatialAudio::INVALID_EMITTER && Spatial.Available()) {
			Spatial.Stop(it->second);
		}
		_CrashLoops.erase(it);
	}
	Theme.Note_Combat_Event(0.25f);
	if (!Options.IsFoleyDestruction || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f) return;
	FxAudio::CueList const cues = FxAudio::Plan_Aircraft_Impact(env);
	Play_Cue_List(cues, at, std::clamp(Options.EffectsExplosions, 0.0f, 1.0f));
}


void Ambience::On_Hit_Impact(Coord const & at, int impact_kind, float gain)
{
	if (!Options.IsFoleyDestruction || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f) return;
	if (impact_kind < 0 || impact_kind >= FxAudio::IMP_COUNT) return;
	FxAudio::ImpactKind const kind = static_cast<FxAudio::ImpactKind>(impact_kind);
	if (!_ImpactLimiter.Allow(kind, at.X, at.Y, static_cast<uint32_t>(Wall_Ms()))) return;
	char const * prof = FxAudio::Impact_Profile(kind);
	if (prof == nullptr || !Spatial.Has_Profile(prof)) return;
	int const h = Spatial.Play_Once(prof, at, 1.0f);
	if (h != SpatialAudio::INVALID_EMITTER) {
		Spatial.Set_Mix(h, gain * std::clamp(Options.EffectsExplosions, 0.0f, 1.0f) * 0.72f, 1.0f);
	}
}


void Ambience::On_Vehicle_Idle_Move(Coord const & at, bool heavy)
{
	if (!Options.IsFoleyDestruction || !Options.IsAmbient || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f) return;
	unsigned long const now_ms = Wall_Ms();
	if (now_ms - _LastIdleMoveMs < 450ul) return;
	char const * prof = heavy ? "Idle_TW_Mammoth" : "Turret_ServoLight";
	if (!Spatial.Has_Profile(prof)) return;
	Play(prof, at, std::clamp(Options.AmbientVehicles, 0.0f, 1.0f) * 0.35f, 1.0f);
	_LastIdleMoveMs = now_ms;
}


void Ambience::Note_Visible_Combat(Coord const & at, float weight)
{
	Theme.Note_Combat_Event(weight * 0.5f);
	static long last_disturb = -8;
	long const frame = static_cast<long>(Frame);
	if (weight >= 0.25f && (frame < last_disturb || frame - last_disturb >= 8)) {
		last_disturb = frame;
		if (weight >= 0.35f) {
			GpuBirds::Disturb(at, std::clamp(weight, 0.35f, 1.0f), 6.0f);
		}
		GpuCrowds::Disturb(at, std::clamp(weight, 0.25f, 1.0f), 8.0f);
	}
	if (TacticalMap == NULL || !Spatial.Available() || TacticalRect.Width <= 0 || TacticalRect.Height <= 0) return;
	float dx = 0.0f, dy = 0.0f;
	Outside_View(at, dx, dy);
	if (dx > 0.0f || dy > 0.0f) {
		Rect const shown = Camera_Zoom_Shown_Rect();
		Coord const centre = TacticalMap->Pixel_To_Coord(Point2D(shown.X - TacticalRect.X + shown.Width / 2, shown.Y - TacticalRect.Y + shown.Height / 2));
		_BattleBed.Add(static_cast<float>(at.X - centre.X), static_cast<float>(at.Y - centre.Y), weight);
	} else if (Options.IsFoleyDestruction && weight <= 0.15f && Camera_Zoom() >= 1.25f && !Debug_Quiet && Options.SoundVolume > 0.0f
			&& _ImpactLimiter.Allow(FxAudio::IMP_BRASS, at.X, at.Y, static_cast<uint32_t>(Wall_Ms()), 90u, 180u, 512)) {
		if (Spatial.Has_Profile("Shell_Brass")) {
			Play("Shell_Brass", at, std::clamp(Options.EffectsOther, 0.0f, 1.0f) * 0.40f, 1.0f);
		}
	}
}


void Ambience::Lightning_At(Coord const & at)
{
	_ThunderCoord = at;
	_HasThunderCoord = true;
}


void Ambience::Bird_Call(int species, Coord const & at)
{
	if (!Options.IsAmbient || !Spatial.Available() || Debug_Quiet || Options.SoundVolume <= 0.0f || Options.AmbientEnvironment <= 0.0f) {
		return;
	}
	char const * prof = nullptr;
	float level = 0.38f;
	switch (static_cast<BirdMath::Species>(species)) {
		case BirdMath::SPECIES_RAVEN:
			prof = "Env_BirdCrow";
			level = 0.42f;
			break;
		case BirdMath::SPECIES_EAGLE:
			prof = "Env_BirdHawk";
			level = 0.34f;
			break;
		case BirdMath::SPECIES_GULL:
			prof = "Env_BirdGull";
			level = 0.36f;
			break;
		default:
			return;
	}
	if (!Spatial.Has_Profile(prof)) {
		return;
	}
	float const gain = std::clamp(Options.AmbientEnvironment, 0.0f, 1.0f) * 0.7f * level;	// The ambient bus carries AmbientVolume.
	float const pitch = 0.94f + 0.12f * Idle_Rand();
	Play(prof, at, gain, pitch);
}
