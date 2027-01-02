/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "badlandsfloodruntime.h"

#include "ion.h"
#include "skyclouds.h"
#include "weatherwind.h"
#include "weathercycle.h"
#include "weathersurface.h"

#include "accessoptions.h"
#include "atmosphere.h"
#include "atmosfeatures.h"
#include "birdmath.h"
#include "colorlut.h"
#include "crowdmath.h"
#include "_convert.h"
#include "_map.h"
#include "_mixfile.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "aircraft.h"
#include "ambience.h"
#include "anim.h"
#include "building.h"
#include "builtype.h"
#include "ccrand.h"
#include "cell.h"
#include "combat.h"
#include "compositedirty.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "draw.h"
#include "edgescenery.h"
#include "foot.h"
#include "frameprof.h"
#include "gamemode.h"
#include "gasground.h"
#include "globals.h"
#include "dayglide.h"
#include "maplight.h"
#include "lunar.h"
#include "mutatedlook.h"
#include "mutatedmap.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "gpulight.h"
#include "rainlook.h"
#include "vfxdemo.h"
#include "gscreen.h"
#include "house.h"
#include "ionaurora.h"
#include "isotype.h"
#include "language/language.h"
#include "laser.h"
#include "light.h"
#include "livespan.h"
#include "lightcon.h"
#include "mixfile.h"
#include "mouse.h"
#include "goptions.h"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shaderfx.h"
#include "stormlight.h"
#include "sun.h"
#include "tactical.h"
#include "terrain.h"
#include "terrainlight.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tibflora.h"
#include "theme.h"
#include "themeplan.h"
#include "unit.h"
#include "unittype.h"
#include "renderinterp.h"
#include "gameclock.h"
#include "video.h"
#include "weatherword.h"
#include "viewdiag.h"
#include "vox.h"
#include "zbuffer.h"

#include "ccfile.h"
#include "ccini.h"
#include "special.h"
#include "bgfxbackend.h"
#include "colorlut.h"
#include "gamedirs.h"

#include <filesystem>
#include <fstream>
#include "spawner.h"

#include "color.hh"
#include "wildlife.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_map>
#include <vector>
#include <emmintrin.h>
#include <mmsystem.h>

#define STATIC_SHAPE_NAME		"STATIC.SHP"
#define STATIC_SHAPE_WIDTH		56
#define STATIC_SHAPE_HEIGHT		48
#define STATIC_DELAY			7


bool IonStormClass::IsActive = false;
int IonStormClass::StartFrame = -1;
int IonStormClass::Duration = -1;
int IonStormClass::Deferment = 0;
ShapeSet const * IonStormClass::StaticShape = NULL;
ThemeType IonStormClass::PreviousTheme = THEME_PICK_ANOTHER;

WeatherType IonStormClass::CurrentWeather = WEATHER_NONE;
int IonStormClass::WeatherIntensity = 0;
int IonStormClass::CloudLevel = 0;
int IonStormClass::DustLevel = 0;
int IonStormClass::PrecipLevel = 0;
int IonStormClass::IonLevel = 0;
int IonStormClass::DaylightLevel = 1024;
int IonStormClass::FlashSerial = 0;
int IonStormClass::FlashPeak = 0;


/*
 * ============================================================================================
 *  GLOBAL WEATHER DIRECTOR AND DAY-NIGHT CYCLE
 * ============================================================================================
 *
 *  Simulation side (Weather_AI, run from IonStormClass::AI inside the logic tick):
 *
 *  - Weather is a chain of "weather systems" (clear, overcast, light precipitation, heavy
 *    precipitation/thunderstorm, ion storm), each lasting a few minutes. System k's type and
 *    length are a hash of (weather seed, k, previous type), so the whole chain - and therefore
 *    the weather at any frame - is a pure function of Frame and the seed. The chain is only
 *    memoised for speed; it can be rebuilt from scratch at any time with identical results.
 *  - The seed mixes a hash of the scenario file name with the session seed (the value the game
 *    RNG was seeded with, identical on every peer). The game RNG itself is never touched.
 *  - The day-night clock is a pure function of Frame, the configured day length and a start
 *    hour hashed from the scenario name only.
 *  - All of it is integer arithmetic: no sin/cos from the CRT (whose results can differ between
 *    CPUs), no floats feeding Scen.
 *  - The director owns Scen->CurrentAmbientLight / DesiredAmbientLight (saved and CRC'd, read
 *    by the ambient-light trigger events). Scen->AmbientLight / IonAmbientLight stay the
 *    authored base that trigger actions may change. The day-night colour tint is applied as a
 *    quantised additive delta on Scen->Red/Green/BlueTint; the delta is a pure function of the
 *    current relight step, so after a save load the authored base is recovered exactly.
 *  - Relighting happens only on relight steps (every WEATHER_STEP_FRAMES) and only when the
 *    target actually moved: an ambient-only change is Map.Update_Cell_Colors, a tint change is
 *    one Relight_Map. Either flags exactly one tactical redraw.
 *
 *  Render side (Weather_Render): rain/snow streaks and the lightning flash brighten are drawn
 *  over the composite after the tile cache restore, with their own RNG and the wall clock (or
 *  Frame under Spawner_Frame_Checksum). Nothing on the render side feeds back into the sim.
 */

/*
 * Perf (2026-11-11): a per-tick float lerp of ambient/tint (the "smooth lighting" change of
 * 11-09) moved the rounded ambient by one unit almost every tick during dawn, dusk and weather
 * ramps, and each move ran Update_Cell_Colors + a full GS_REDRAW_TACTICAL rebuild of the 4K
 * tile cache (and a Relight_Map whenever a rounded tint channel moved). It also fed floats into
 * Scen state. Back to integer steps: one relight step every 3 s with small ambient deltas
 * (<= 4 units) and 3-point tint quanta, so a transition costs one rebuild per 3 s at most.
 */
#define WEATHER_STEP_FRAMES		(TICKS_PER_SECOND * 3)		// At most one relight every 3 s of game time.

int Weather_Perf_Relights = 0;			// Relight_Map / Update_Cell_Colors calls by the director (BENCH line).
int Weather_Perf_RelightMaxUs = 0;		// Slowest of those map-wide passes in the window, microseconds (BENCH relightms).
#define WEATHER_RAMP_FRAMES		(TICKS_PER_SECOND * 60)		// Weather systems cross-fade over a minute.
#define WEATHER_FLASH_WINDOW	(TICKS_PER_SECOND * 7)

enum WeatherSystemType {
	WSYS_CLEAR = 0,
	WSYS_OVERCAST,
	WSYS_LIGHT,
	WSYS_HEAVY,
	WSYS_ION,
	WSYS_DUST,
	WSYS_STORM,			// Never in the chain: the regular storm an ion system is drawn as (Weather_Drawn_Type).
	WSYS_COUNT
};

enum WeatherOverrideType {
	WOVR_AUTO = 0,
	WOVR_NONE,
	WOVR_RAIN,
	WOVR_SNOW,
	WOVR_ION,
	WOVR_SPORES,
	WOVR_DUST,
	WOVR_BLIZZARD,
	WOVR_FOG				// Clear for the simulation; drawn as fog.
};

struct WeatherSystemRec {
	int Start;
	int Length;
	int Type;
	int Intensity;		// 0..1024 scale on precipitation/dust; derived from the seed, never saved.
};

/*
 * Configuration from the scenario's optional [Weather] section (saved by Weather_Config_Write).
 */
static WeatherOverrideType _WeatherOverride = WOVR_AUTO;
static int _WeatherOverrideIntensity = 60;
static int const WEATHER_CYCLE_MODEL_NEW = 1;
static int _WeatherCycleModel = WEATHER_CYCLE_MODEL_NEW;
static int _StartWeatherOverride = WeatherCycle::START_AUTO;
static bool _DayNightEnabled = true;
static int _BenchDayU = -1;					// Bench only: the day fraction the clock is held at, -1 while it runs.
static int _DayLengthFrames = 45 * TICKS_PER_MINUTE;
static int _StartHour = -1;
static Coord _PendingTreeStrikeCoord = COORD_NONE;
static int _PendingTreeStrikeFrame = -1;
static bool _FlashIsClose = false;

/*
 * The hour table (DAYLIGHT_ROWS) lights a game started by this build; a save made before it keeps
 * the older curve stacked on the map's own lighting (model 0). Model 1 replaced a map's own
 * lighting with the hour's; model 2 keeps a coloured map's lighting as the light of its anchor hour
 * and moves it by the hour (maplight.h). Model 3, every new game since, is model 2 with tonight's
 * moon (lunar.h) scaling the night accuracy penalty (Sim_Night_Penalty). Saved with the [Weather]
 * options, so a model 1 or 2 save keeps its own curve and penalty.
 */
static int const DAYLIGHT_MODEL_MAPLIGHT = 2;
static int const DAYLIGHT_MODEL_LUNAR = Lunar::LIGHT_MODEL;
static int const DAYLIGHT_MODEL_NEW = DAYLIGHT_MODEL_LUNAR;
static int _DaylightModel = DAYLIGHT_MODEL_NEW;
static int _MoodStartU = -1;		// Clock start (day fraction 0..65535) the map's own lighting chose; -1 not chosen yet.

/*
 * A mission trigger that set the ambient light under the hour table (Weather_Script_Lighting): the
 * clock runs on from _ScriptU at _ScriptFrame, and the daylight reference is the one that gives
 * the trigger's ambient at that hour. Saved with the [Weather] options; -1 while no trigger has.
 */
static int _ScriptFrame = -1;
static int _ScriptU = -1;
static int _ScriptRef = -1;
static int _AuthoredTint[3] = {100, 100, 100};	// The scenario file's [Lighting] tint, which the hour table overwrites in Scen.
static int _AuthoredAmbient = 100;				// The scenario file's [Lighting] Ambient: with the tint, it picks the clock's start.

/*
 * Model 2: the hour the ambient in Scen->AmbientLight belongs to once a mission trigger has set it
 * (Weather_Script_Lighting); -1 before, when it is the clock's start. The clock itself never moves.
 */
static int _AnchorU = -1;

// Rain under an ion storm (0..1024): the thinner rain wherever the older ambient path still reads it
// (Definitive with an older save or DayNight=no), so that lighting stays as it was.
#define WEATHER_ION_RAIN		((Day_Night_Clock_Runs() && (_DaylightModel < 1 || !_DayNightEnabled || _DayLengthFrames <= 0)) ? 480 : 750)

/*
 * [Weather] WindStorms: whether the render-only light wind storm may blow. Not saved (a look,
 * re-read from the scenario file after a load).
 */
enum WindStormMode {
	WINDSTORM_AUTO = 0,		// Spells on the director's schedule, only while the weather is unpinned (Type=Auto).
	WINDSTORM_YES,			// More frequent spells, also under a pinned weather type.
	WINDSTORM_ALWAYS,		// Blows without a break (for looking at it).
	WINDSTORM_NO			// Never.
};
static WindStormMode _WindStormMode = WINDSTORM_AUTO;
static int _BirdsOverride = static_cast<int>(BirdMath::MODE_AUTO);
static float _WindStormPeak = 0.0f;		// Render_Wind_Storm_Peak, set by each Render_Wind_Storm.

/*
 * The environment atmosphere (atmosphere.h): what a scenario asks for. Not saved; re-read from the
 * scenario file after a load, like WindStorms.
 */
static int _AtmoEnvRequest = -1;							// [Weather] Environment=, or -1.
static int _AtmoBiome = -1;									// [RandomMap] Biome= of a generated map, or -1.
static Atmosphere::Kind _AtmoPinKind = Atmosphere::KIND_NONE;	// [Weather] Atmosphere=
// How much of the environment's own atmosphere is drawn; only a bench run changes it (Bench_Set_Atmosphere).
static int _AtmoMode = Atmosphere::MODE_VARIED;
static float _AtmoPinLevel = 0.6f;							// [Weather] AtmosphereLevel= 0..100.
static int _CrowdsOverride = static_cast<int>(CrowdMath::MODE_AUTO);
static int _MoonBench = -1;									// Bench only: the moon phase a viewdiag shot forces, or -1.
static int _LunarLogged = -1;								// Debug log only: the moon phase last logged for the night accuracy penalty.
static unsigned _AtmoEpoch = 0;								// Bumped whenever the above change, to drop the cached state.
static bool _AtmoBench = false;								// Set by the bench keys only: the particle layer then logs what it does.
static void Atmo_Reset(void);
static Atmosphere::Env Atmo_Env(void);
static Atmosphere::Env Atmo_Sim_Env(void);
static Atmosphere::State const & Atmo_State(void);
static int Sim_Day_U_At(int frame);
static int Weather_Day_U(int frame);
static float _SurfState[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// Wet, rain now, snow, dust (0..1).

/*
 * Director bookkeeping. All derived; nothing here needs saving.
 */
static std::vector<WeatherSystemRec> _Systems;
static unsigned _SystemsSeed = 0;
static int _SystemsTheater = -2;
static bool _DirectorPrimed = false;
static int _TintBaseR = 100;
static int _TintBaseG = 100;
static int _TintBaseB = 100;
static int _TintAppliedR = 0;
static int _TintAppliedG = 0;
static int _TintAppliedB = 0;


using WeatherWind::Weather_Hash;
using WeatherWind::Weather_Smooth;


/// Round to the nearest multiple of three (keeps tint relights coarse).
static inline int Weather_Quantize3(int v)
{
	return (v >= 0) ? ((v + 1) / 3) * 3 : -(((-v + 1) / 3) * 3);
}


static unsigned Weather_Name_Hash(void)
{
	unsigned h = 2166136261u;
	if (Scen != NULL) {
		for (char const * p = Scen->ScenarioName; *p != '\0'; p++) {
			h ^= static_cast<unsigned>(toupper(static_cast<unsigned char>(*p)));
			h *= 16777619u;
		}
	}
	return h;
}


static unsigned Weather_Seed(void)
{
	return Weather_Hash(Weather_Name_Hash(), static_cast<unsigned>(Seed), 0x57EA7u);
}


static bool Weather_Is_Snow_Theater(void)
{
	if (_WeatherOverride == WOVR_SNOW || _WeatherOverride == WOVR_BLIZZARD) return true;
	if (_WeatherOverride == WOVR_RAIN) return false;
	return Scen != NULL && Scen->Theater == THEATER_SNOW;
}


// Under the Classic and CnCNet rules the day-night clock does not light the map (the stock ambient
// stepper keeps it) and darkness does not touch accuracy; weather there is only drawn.
static inline bool Day_Night_Clock_Runs(void) { return(Rulesets::Is_Definitive()); }
static inline bool Storms_Cut_Sight(void) { return(Rulesets::Is_Definitive()); }


bool RuleGate::Ion_Storm_Rules(void)
{
	return(Rulesets::Is_Definitive() && Session.Type != GAME_NORMAL);
}


bool RuleGate::Weather_Ion_Storms(void)
{
	return(Ion_Storm_Rules() && Session.Type != GAME_WDT && !Session.IsWDT);
}


/// Is weather in play? Always in the campaign; the skirmish/multiplayer "Active weather" rule
/// otherwise (a lobby option every peer shares, so the result is the same everywhere).
static bool Weather_Active(void)
{
	return Session.Type == GAME_NORMAL || Session.Options.Weather;
}


/// True when the lobby/skirmish host explicitly turned Ion Storms OFF. Campaign missions
/// (GAME_NORMAL) are never suppressed by the lobby toggle.
static bool Weather_Ion_Suppressed(void)
{
	return(Session.Type != GAME_NORMAL && Session.Options.IonStorms == 0);
}


/// Does an ion system of the cycle raise a gameplay ion storm in this match?
/// Under the Definitive rules outside the campaign and the tour:
///   - IonStorms == 0 (Off): never.
///   - IonStorms > 0  (On):  always.
///   - IonStorms < 0  (Auto): in the environments with storms of their own (WeatherCycle::Has_Own_Ion_Storms), and on maps with [SpecialFlags] IonStorms=yes.
/// Otherwise only on a map with IonStorms=yes that is not a snow map (and never when toggled off in skirmish/MP).
static bool Weather_Cycle_Ion_Is_Real(bool snow)
{
	if (Weather_Ion_Suppressed()) {
		return(false);
	}
	if (RuleGate::Weather_Ion_Storms()) {
		if (Session.Options.IonStorms > 0) {
			return(true);
		}
		return(Scen != NULL && (Scen->Special.IsIonStorms || WeatherCycle::Has_Own_Ion_Storms(Atmo_Sim_Env())));
	}
	return(!snow && Scen != NULL && (Special.IsIonStorms || Scen->Special.IsIonStorms));
}


/// Regular-storm violet ion look is disabled: when ion storms are not allowed on a map or toggled off,
/// storm systems downgrade to normal heavy rain/snow (ion = 0) instead of simulating ion storms.
static bool Weather_Regular_Storms(void)
{
	return(false);
}


/// The type a weather system is drawn and lit as. Whenever ion storms are suppressed or not active
/// for this map, any WSYS_ION system downgrades cleanly to WSYS_HEAVY (normal rain/snow, ion = 0).
static int Weather_Drawn_Type(int type, bool snow)
{
	if (type == WSYS_ION && (!Weather_Cycle_Ion_Is_Real(snow) || Weather_Ion_Suppressed())) {
		return(WSYS_HEAVY);
	}
	return(type);
}


/// Picks the next weather system type from the previous one (a small Markov chain).
static int Weather_Next_Type(int prev, unsigned roll, bool snow, bool allow_ion)
{
	int r = static_cast<int>(roll % 100);
	switch (prev) {
		case WSYS_CLEAR:
			/*
			 * Dust storms blow up out of dry, clear weather only, and never on snow maps.
			 */
			if (snow) {
				if (r < 55) return WSYS_OVERCAST;
				if (r < 75) return WSYS_CLEAR;
				return WSYS_LIGHT;
			}
			if (r < 46) return WSYS_OVERCAST;
			if (r < 58) return WSYS_CLEAR;
			if (r < 82) return WSYS_DUST;
			return WSYS_LIGHT;
		case WSYS_OVERCAST:
			if (snow) {
				if (r < 45) return WSYS_LIGHT;
				if (r < 65) return WSYS_HEAVY;
				if (r < 75) return WSYS_DUST;		// Blizzard (the storm channel on snow maps).
				if (allow_ion && r < 87) return WSYS_ION;	// Definitive: ion storms form over snow when enabled.
				return WSYS_CLEAR;
			}
			if (r < 34) return WSYS_LIGHT;
			if (r < 56) return WSYS_HEAVY;
			if (r < 70) return allow_ion ? WSYS_ION : WSYS_HEAVY;
			return WSYS_CLEAR;
		case WSYS_LIGHT:
			if (r < 25) return WSYS_HEAVY;
			if (r < 70) return WSYS_OVERCAST;
			return WSYS_CLEAR;
		case WSYS_HEAVY:
			if (snow) {
				if (r < 35) return WSYS_DUST;		// Heavy snow whips up into a blizzard.
				if (allow_ion) {
					if (r < 50) return WSYS_ION;
					return (r < 78) ? WSYS_LIGHT : WSYS_OVERCAST;
				}
				return (r < 70) ? WSYS_LIGHT : WSYS_OVERCAST;
			}
			if (r < 40) return WSYS_LIGHT;
			if (r < 85) return WSYS_OVERCAST;
			return allow_ion ? WSYS_ION : WSYS_OVERCAST;
		case WSYS_DUST:
			if (snow) return (r < 60) ? WSYS_HEAVY : WSYS_OVERCAST;	// A blizzard blows out into snow.
			return (r < 60) ? WSYS_CLEAR : WSYS_OVERCAST;
		case WSYS_ION:
		default:
			return (r < 60) ? WSYS_OVERCAST : WSYS_CLEAR;
	}
}


static int Weather_Length(int type, unsigned roll)
{
	int lo = 4, hi = 8;
	switch (type) {
		case WSYS_CLEAR:    lo = 4; hi = 8; break;
		case WSYS_OVERCAST: lo = 2; hi = 4; break;
		case WSYS_LIGHT:    lo = 3; hi = 6; break;
		case WSYS_HEAVY:    lo = 2; hi = 4; break;
		case WSYS_ION:      lo = 2; hi = 3; break;
		case WSYS_DUST:     lo = 2; hi = 5; break;
	}
	int const span = (hi - lo) * TICKS_PER_MINUTE;
	return lo * TICKS_PER_MINUTE + static_cast<int>(roll % static_cast<unsigned>(span + 1));
}


/// Returns the weather system covering this frame, extending the memoised chain as needed.
static int Weather_System_Index(int frame, unsigned seed)
{
	bool const snow = Weather_Is_Snow_Theater();
	bool const allow_ion = Weather_Cycle_Ion_Is_Real(snow);
	bool const new_cycle = (_WeatherCycleModel >= 1);
	int const biome = new_cycle ? static_cast<int>(Atmo_Sim_Env()) : (snow ? 0 : 2);
	bool const allow_random_start = new_cycle && (Session.Type != GAME_NORMAL && _WeatherOverride == WOVR_AUTO);
	int const theater_key = (snow ? 1 : 0)
		| (allow_ion ? 2 : 0)
		| (new_cycle ? (1 << 2) : 0)
		| (allow_random_start ? (1 << 3) : 0)
		| ((biome & 0x7) << 4)
		| ((_StartWeatherOverride & 0xF) << 8);
	if (_Systems.empty() || _SystemsSeed != seed || _SystemsTheater != theater_key) {
		_Systems.clear();
		_SystemsSeed = seed;
		_SystemsTheater = theater_key;
		WeatherSystemRec first;
		first.Start = 0;
		if (new_cycle) {
			WeatherCycle::Initial_System(biome, allow_ion, allow_random_start, _StartWeatherOverride, seed,
				first.Type, first.Length, first.Intensity, TICKS_PER_MINUTE);
		} else {
			first.Type = WSYS_CLEAR;
			first.Length = 3 * TICKS_PER_MINUTE + static_cast<int>(Weather_Hash(seed, 0, 0x1E57u) % (2 * TICKS_PER_MINUTE));
			first.Intensity = 1024;
		}
		_Systems.push_back(first);
	}

	frame = std::max(frame, 0);
	while (_Systems.back().Start + _Systems.back().Length <= frame) {
		WeatherSystemRec const & prev = _Systems.back();
		unsigned const k = static_cast<unsigned>(_Systems.size());
		WeatherSystemRec next;
		next.Start = prev.Start + prev.Length;
		if (new_cycle) {
			int const band = WeatherCycle::Day_Band(Sim_Day_U_At(next.Start));
			next.Type = WeatherCycle::Next_System(prev.Type, biome, band, allow_ion, Weather_Hash(seed, k, 0xA11u));
			next.Length = WeatherCycle::System_Length_Ticks(next.Type, biome, Weather_Hash(seed, k, 0xB22u), TICKS_PER_MINUTE);
		} else {
			next.Type = Weather_Next_Type(prev.Type, Weather_Hash(seed, k, 0xA11u), snow, allow_ion);
			next.Length = Weather_Length(next.Type, Weather_Hash(seed, k, 0xB22u));
		}
		next.Intensity = 640 + static_cast<int>(Weather_Hash(seed, k, 0xC33u) % 385u);	// 62% .. 100%.
		_Systems.push_back(next);
	}

	int lo = 0;
	int hi = static_cast<int>(_Systems.size()) - 1;
	while (lo < hi) {
		int const mid = (lo + hi + 1) / 2;
		if (_Systems[mid].Start <= frame) lo = mid; else hi = mid - 1;
	}
	return lo;
}


/// Target levels of a weather system. Precipitation and dust are scaled by the system's own
/// intensity (0..1024), so no two rain, snow or dust storms are quite alike.
static void Weather_Type_Targets(int type, int intensity, int & cloud, int & precip, int & ion, int & dust)
{
	dust = 0;
	switch (type) {
		case WSYS_OVERCAST: cloud = 700;  precip = 0;    ion = 0;    break;
		case WSYS_LIGHT:    cloud = 850;  precip = 420;  ion = 0;    break;
		case WSYS_HEAVY:    cloud = 1024; precip = 1024; ion = 0;    break;
		case WSYS_ION:      cloud = 1024; precip = WEATHER_ION_RAIN; ion = 1024; break;
		case WSYS_STORM:    cloud = 1024; precip = 1024; ion = 0;    break;	// Heavy storm without ion effects.
		case WSYS_DUST:
			if (Weather_Is_Snow_Theater()) {
				// Blizzard: full cover, heavy snowfall and the storm wind.
				cloud = 1024; precip = 880;  ion = 0;    dust = 1024;
			} else {
				cloud = 250;  precip = 0;    ion = 0;    dust = 1024;
			}
			break;
		case WSYS_CLEAR:
		default:            cloud = 0;    precip = 0;    ion = 0;    break;
	}
	intensity = std::clamp(intensity, 0, 1024);
	if (type == WSYS_LIGHT || type == WSYS_HEAVY || type == WSYS_DUST || type == WSYS_STORM) {
		precip = (precip * intensity) / 1024;
	}
	dust = (dust * intensity) / 1024;
}


/// Pure function of (frame, seed, [Weather] override, theater): cloud, precipitation, ion and
/// dust levels, each 0..1024, cross-faded between consecutive weather systems.
static void Weather_Evaluate(int frame, unsigned seed, int & cloud, int & precip, int & ion, int & dust, int & sys_index)
{
	sys_index = -1;
	dust = 0;
	/*
	 * Skirmish and multiplayer "Active weather" off: clear skies the whole match (no rain, snow,
	 * storms or blizzards, so no storm sight loss either). The day-night cycle is not weather and
	 * carries on. Scripted ion storms (Is_Ion_Storm_Active) are triggers, not weather, and still run.
	 */
	if (!Weather_Active()) {
		cloud = 0; precip = 0; ion = 0;
		return;
	}
	switch (_WeatherOverride) {
		case WOVR_NONE:
		case WOVR_SPORES:
		case WOVR_FOG:
			cloud = 0; precip = 0; ion = 0;
			return;
		case WOVR_RAIN:
		case WOVR_SNOW:
			cloud = 850; precip = (_WeatherOverrideIntensity * 1024) / 100; ion = 0;
			return;
		case WOVR_ION:
			if (Weather_Ion_Suppressed() || (Session.Type != GAME_NORMAL && !Weather_Cycle_Ion_Is_Real(Weather_Is_Snow_Theater()))) {
				Weather_Type_Targets(WSYS_HEAVY, 1024, cloud, precip, ion, dust);
			} else {
				Weather_Type_Targets(WSYS_ION, 1024, cloud, precip, ion, dust);
			}
			return;
		case WOVR_DUST:
		case WOVR_BLIZZARD:
			Weather_Type_Targets(WSYS_DUST, (_WeatherOverrideIntensity * 1024) / 100, cloud, precip, ion, dust);
			return;
		default:
			break;
	}

	int const k = Weather_System_Index(frame, seed);
	sys_index = k;
	WeatherSystemRec const & sys = _Systems[k];
	bool const snow = Weather_Is_Snow_Theater();
	int tc, tp, ti, td;
	Weather_Type_Targets(Weather_Drawn_Type(sys.Type, snow), sys.Intensity, tc, tp, ti, td);
	int pc = tc, pp = tp, pi = ti, pd = td;
	if (k > 0) {
		Weather_Type_Targets(Weather_Drawn_Type(_Systems[k - 1].Type, snow), _Systems[k - 1].Intensity, pc, pp, pi, pd);
	}
	int const t = Weather_Smooth(((frame - sys.Start) * 1024) / WEATHER_RAMP_FRAMES);
	cloud = pc + ((tc - pc) * t) / 1024;
	precip = pp + ((tp - pp) * t) / 1024;
	ion = pi + ((ti - pi) * t) / 1024;
	dust = pd + ((td - pd) * t) / 1024;
}


/// Approximates -cos(2*pi*u/65536) in -1024..1024 with two parabolas (integer only).
static int Weather_Sun_Elevation(int u)
{
	int const s = (u - 16384) & 0xFFFF;
	long long const w = s & 0x7FFF;
	int const v = static_cast<int>((4LL * w * (32768 - w) * 1024) / (32768LL * 32768LL));
	return (s < 32768) ? v : -v;
}


#define DAY_U(h, m)		((((h) * 60 + (m)) * 65536) / 1440)

/*
 * The day by the hour (concept-daylight-weather.md section 3): 12 hours of light from 06:00 to
 * 18:00 with an hour of twilight each side. Light and tint feed the saved, CRC'd ambient and tints;
 * the other columns are the render look only. Rows are linear between; the last repeats the first.
 */
struct DaylightRow {
	int U;					// Day fraction, 0 .. 65536.
	int Light;				// Permille of the reference ambient.
	int Tint[3];			// Tint delta, percent points.
	float Sun[3];			// Sun or moon colour.
	float SunStrength;		// Sun shading strength.
	float ShadowDark;		// Share of the light a painted shadow removes.
	float Sky[3];			// Shadow-side (sky fill) colour.
	float Stretch;			// Painted shadow length along its direction.
};

static DaylightRow const DAYLIGHT_ROWS[] = {
	{ DAY_U(0, 0),   400, { -18, -8, 18 }, { 0.88f, 0.96f, 1.16f }, 0.50f, 0.25f, { 0.70f, 0.80f, 1.00f }, 1.00f },
	{ DAY_U(4, 30),  400, { -18, -8, 18 }, { 0.88f, 0.96f, 1.16f }, 0.50f, 0.25f, { 0.70f, 0.80f, 1.00f }, 1.00f },
	{ DAY_U(5, 0),   500, { -10, -4, 10 }, { 0.95f, 0.95f, 1.08f }, 0.55f, 0.28f, { 0.75f, 0.82f, 1.00f }, 1.00f },
	{ DAY_U(6, 0),   700, { 14, 4, -10 },  { 1.15f, 0.98f, 0.78f }, 0.80f, 0.35f, { 0.80f, 0.85f, 1.00f }, 1.30f },
	{ DAY_U(7, 30),  880, { 8, 2, -6 },    { 1.08f, 1.00f, 0.88f }, 0.95f, 0.45f, { 0.85f, 0.90f, 1.00f }, 1.15f },
	{ DAY_U(9, 0),  1000, { 0, 0, 0 },     { 1.03f, 1.00f, 0.96f }, 1.00f, 0.50f, { 0.90f, 0.95f, 1.00f }, 1.00f },
	{ DAY_U(15, 0), 1000, { 0, 0, 0 },     { 1.03f, 1.00f, 0.96f }, 1.00f, 0.50f, { 0.90f, 0.95f, 1.00f }, 1.00f },
	{ DAY_U(16, 30), 950, { 6, 2, -4 },    { 1.06f, 1.00f, 0.92f }, 1.00f, 0.48f, { 0.88f, 0.92f, 1.00f }, 1.12f },
	{ DAY_U(18, 0),  750, { 16, 4, -14 },  { 1.16f, 0.97f, 0.76f }, 0.85f, 0.38f, { 0.82f, 0.84f, 1.00f }, 1.30f },
	{ DAY_U(19, 0),  550, { 4, -3, 8 },    { 1.00f, 0.90f, 1.06f }, 0.60f, 0.30f, { 0.75f, 0.78f, 1.00f }, 1.00f },
	{ DAY_U(20, 0),  400, { -18, -8, 18 }, { 0.88f, 0.96f, 1.16f }, 0.50f, 0.25f, { 0.70f, 0.80f, 1.00f }, 1.00f },
	{ DAY_U(24, 0),  400, { -18, -8, 18 }, { 0.88f, 0.96f, 1.16f }, 0.50f, 0.25f, { 0.70f, 0.80f, 1.00f }, 1.00f },
};
static int const DAYLIGHT_ROW_COUNT = static_cast<int>(sizeof(DAYLIGHT_ROWS) / sizeof(DAYLIGHT_ROWS[0]));
static int const DAYLIGHT_NIGHT_LIGHT = 400;		// Permille at full night: daylight 0.
static int const DAYLIGHT_REFERENCE_MIN = 85;		// The map's ambient is raised to at least this for its daylight.


/// The row at or before day fraction u and how far toward the next (0..1024). Pure integer.
static int Daylight_Row(int u, int & t)
{
	u = std::clamp(u, 0, 65535);
	int i = 0;
	while (i + 2 < DAYLIGHT_ROW_COUNT && DAYLIGHT_ROWS[i + 1].U <= u) {
		i++;
	}
	int const span = std::max(DAYLIGHT_ROWS[i + 1].U - DAYLIGHT_ROWS[i].U, 1);
	t = std::clamp(((u - DAYLIGHT_ROWS[i].U) * 1024) / span, 0, 1024);
	return i;
}


static int Daylight_Lerp(int a, int b, int t)
{
	return a + ((b - a) * t) / 1024;
}


// The hour table's light at day fraction u, permille. Pure.
static int Daylight_Light(int u)
{
	int t = 0;
	int const i = Daylight_Row(u, t);
	return Daylight_Lerp(DAYLIGHT_ROWS[i].Light, DAYLIGHT_ROWS[i + 1].Light, t);
}


// The hour table's colour at day fraction u, percent with neutral 100 (not quantised). Pure.
static void Daylight_Colour(int u, int rgb[3])
{
	int t = 0;
	int const i = Daylight_Row(u, t);
	for (int k = 0; k < 3; k++) {
		rgb[k] = 100 + Daylight_Lerp(DAYLIGHT_ROWS[i].Tint[k], DAYLIGHT_ROWS[i + 1].Tint[k], t);
	}
}


// A day map's clock start: 07:00 to 10:00, picked from the scenario name.
static int Weather_Day_Start_U(void)
{
	return (7 * 65536) / 24 + static_cast<int>(Weather_Hash(Weather_Name_Hash(), 0xDA7u, 0) % static_cast<unsigned>((3 * 65536) / 24));
}


/// The clock start a map's own lighting asks for: a night map starts at 21:00, a dusk map at 16:30,
/// any other at 07:00 to 10:00 picked from the scenario name. Pure. Model 1; model 2 uses
/// MapLight::Anchor_U, which puts a warm dark map at an evening hour instead of at night.
static int Weather_Classify_Mood(int ambient, int red, int green, int blue)
{
	(void)green;
	// A bright map with a cool tint (snow) is a day map: brightness decides before the tint does.
	if (ambient <= 45 || (blue >= red + 8 && ambient < 75)) {
		return DAY_U(21, 0);
	}
	if (red >= blue + 8) {
		return DAY_U(16, 30);
	}
	return Weather_Day_Start_U();
}


static int Weather_Mood_Start_U(void)
{
	if (_MoodStartU >= 0) {
		return _MoodStartU;
	}
	// Before the director first runs, the scenario still holds the map's own lighting.
	if (Scen == NULL) {
		return DAY_U(9, 0);
	}
	if (_DaylightModel >= DAYLIGHT_MODEL_MAPLIGHT) {
		return MapLight::Anchor_U(_AuthoredAmbient, _AuthoredTint[0], _AuthoredTint[2], Weather_Day_Start_U());
	}
	return Weather_Classify_Mood(Scen->AmbientLight, Scen->RedTint, Scen->GreenTint, Scen->BlueTint);
}


// Model 2 on a map with a coloured [Lighting]: the map's own tint and ambient are kept (maplight.h).
static inline bool Weather_Keeps_Map_Light(void)
{
	return _DaylightModel >= DAYLIGHT_MODEL_MAPLIGHT && !MapLight::Is_Neutral(_AuthoredTint);
}


// Model 2: is the ambient the map's (or a trigger's) moved by the hour, rather than the raised daylight reference?
static inline bool Weather_Kept_Ambient(void)
{
	return Weather_Keeps_Map_Light() || (_DaylightModel >= DAYLIGHT_MODEL_MAPLIGHT && _AnchorU >= 0);
}


// The hour Scen->AmbientLight and the map's tint belong to: a trigger's, a pinned start hour, or the clock's start.
static int Weather_Anchor_U(void)
{
	if (_AnchorU >= 0) {
		return _AnchorU;
	}
	if (_StartHour >= 0) {
		return (std::clamp(_StartHour, 0, 23) * 65536) / 24;
	}
	return Weather_Mood_Start_U();
}


// The ambient at full day: the map's (or trigger's) moved to noon under model 2, else the one a
// mission trigger set, or the map's raised to the minimum.
static int Weather_Reference(int authored)
{
	if (Weather_Kept_Ambient()) {
		return MapLight::Ambient(authored, 1000, Daylight_Light(Weather_Anchor_U()));
	}
	return _ScriptRef >= 0 ? _ScriptRef : std::max(authored, DAYLIGHT_REFERENCE_MIN);
}


// Which of the moods Weather_Classify_Mood picks an hour belongs to: 0 day, 1 dusk, 2 night. Pure.
static int Weather_Mood_Class(int u)
{
	int t = 0;
	int const i = Daylight_Row(u, t);
	if (Daylight_Lerp(DAYLIGHT_ROWS[i].Light, DAYLIGHT_ROWS[i + 1].Light, t) <= 600) {
		return 2;
	}
	return u >= DAY_U(16, 0) ? 1 : 0;
}


/// Lockstep-safe day fraction (0..65535) at this frame, ignoring bench-only _BenchDayU.
static int Sim_Day_U_At(int frame)
{
	if (_DaylightModel >= 1 && _ScriptFrame >= 0 && frame >= _ScriptFrame) {
		int const length = std::max(_DayLengthFrames, 1);
		long long const along = (static_cast<long long>(frame - _ScriptFrame) % length) * 65536LL / length;
		return (_ScriptU + static_cast<int>(along)) & 0xFFFF;
	}
	int u0;
	if (_StartHour >= 0) {
		u0 = (std::clamp(_StartHour, 0, 23) * 65536) / 24;
	} else if (_DaylightModel >= 1) {
		u0 = Weather_Mood_Start_U();
	} else {
		/*
		 * Matches start between 07:00 and 10:00, picked from the scenario name only so the
		 * clock never depends on anything a save game might not restore.
		 */
		u0 = (7 * 65536) / 24 + static_cast<int>(Weather_Hash(Weather_Name_Hash(), 0xDA7u, 0) % static_cast<unsigned>((3 * 65536) / 24));
	}
	int const length = std::max(_DayLengthFrames, 1);
	long long const along = (static_cast<long long>(std::max(frame, 0)) % length) * 65536LL / length;
	return (u0 + static_cast<int>(along)) & 0xFFFF;
}


/// Day fraction (0..65535) at this frame. Pure function of Frame, the [Weather] options and the map.
static int Weather_Day_U(int frame)
{
	if (_BenchDayU >= 0) {
		return _BenchDayU;
	}
	return Sim_Day_U_At(frame);
}


static inline bool Weather_Hourly(void)
{
	return Day_Night_Clock_Runs() && _DaylightModel >= 1 && _DayNightEnabled && _DayLengthFrames > 0;
}


/// Tonight's moon phase (lunar.h) at this frame: one phase a night, changing at noon, starting each match at a
/// phase picked from the weather seed. Simulation: integer only, a pure function of Frame, the weather seed
/// (the saved session seed and the scenario name) and the saved [Weather] options; the bench's forced phase
/// does not reach it. Meaningful only under the hourly clock.
static int Weather_Lunar_Phase(int frame)
{
	int const length = std::max(_DayLengthFrames, 1);
	frame = std::max(frame, 0);
	long long const since_noon = (static_cast<long long>((Sim_Day_U_At(frame) - DAY_U(12, 0)) & 0xFFFF) * length) / 65536;
	int const night = Lunar::Night_Number(static_cast<long long>(frame) - since_noon, length);
	return(Lunar::Phase_Of_Night(night, Weather_Hash(Weather_Seed(), 0x300Bu, 0)));
}


/// Does tonight's moon scale the night accuracy penalty? Light model 3 (new games) under the hourly clock.
static inline bool Weather_Lunar_Accuracy(void)
{
	return Lunar::Scales_Accuracy(_DaylightModel) && Weather_Hourly();
}


/// Daylight 0 (full night) .. 1024 (full day) from day fraction u (0..65535). Pure integer.
static int Daylight_From_U(int u)
{
	if (_DaylightModel >= 1) {
		int t = 0;
		int const i = Daylight_Row(u, t);
		int const light = Daylight_Lerp(DAYLIGHT_ROWS[i].Light, DAYLIGHT_ROWS[i + 1].Light, t);
		return std::clamp(((light - DAYLIGHT_NIGHT_LIGHT) * 1024) / (1000 - DAYLIGHT_NIGHT_LIGHT), 0, 1024);
	}
	int const e = Weather_Sun_Elevation(u);

	/*
	 * Full night while the sun is well below the horizon, full day once it is a little above:
	 * roughly 30% night, 45% day and two 2.5 minute dawn/dusk transitions per 20 minute day.
	 */
	int const e0 = -700;
	int const e1 = 300;
	return Weather_Smooth(((e - e0) * 1024) / (e1 - e0));
}


/// Lockstep-safe daylight 0 (full night) .. 1024 (full day) at this frame, ignoring _BenchDayU.
static int Sim_Daylight_At(int frame)
{
	if (!_DayNightEnabled || _DayLengthFrames <= 0) {
		return 1024;
	}
	return Daylight_From_U(Sim_Day_U_At(frame));
}


/// Daylight 0 (full night) .. 1024 (full day) at this frame. Pure function of Frame.
static int Weather_Daylight_At(int frame)
{
	if (!_DayNightEnabled || _DayLengthFrames <= 0) {
		return 1024;
	}
	return Daylight_From_U(Weather_Day_U(frame));
}


/// How deep the night goes, in percent of the authored ambient. Dark maps get a shallower night.
/// A map authored at 90% ambient or brighter falls to 37% of it at full night; one authored at
/// 60% to 68.5%; one at 30% or darker gets no night darkening at all.
#define WEATHER_NIGHT_DEPTH_MAX		63
static int Weather_Night_Depth(int base_ambient)
{
	return (WEATHER_NIGHT_DEPTH_MAX * std::clamp(base_ambient - 30, 0, 60)) / 60;
}


/// Quantised day-night tint delta (percent points on Scen->Red/Green/BlueTint). Pure.
static void Weather_Tint_Delta(int daylight, int base_ambient, int & dr, int & dg, int & db)
{
	if (!_DayNightEnabled) {
		dr = dg = db = 0;
		return;
	}
	int const night = 1024 - daylight;
	int const warm = (4 * daylight * (1024 - daylight)) / 1024;
	int const depth = Weather_Night_Depth(base_ambient);
	/*
	 * Full night: red -20, green -10, blue +20 percent points (moonlight blue). Dawn and dusk
	 * peak at red +18, green +4, blue -16 (warm). Shallower nights scale the tint down.
	 */
	dr = Weather_Quantize3((((-20 * night + 18 * warm) / 1024) * depth) / WEATHER_NIGHT_DEPTH_MAX);
	dg = Weather_Quantize3((((-10 * night + 4 * warm) / 1024) * depth) / WEATHER_NIGHT_DEPTH_MAX);
	db = Weather_Quantize3((((20 * night - 16 * warm) / 1024) * depth) / WEATHER_NIGHT_DEPTH_MAX);
}


/// Target scenario ambient for the given conditions. Pure integer function.
static int Weather_Target_Ambient(int base, int daylight, int cloud, int precip, int ion, int dust, bool snow)
{
	int const depth = Weather_Night_Depth(base);
	int const dayf = 1024 - (depth * (1024 - daylight)) / 100;
	int wf;
	if (snow) {
		wf = 1024 - (cloud * 10 + precip * 6 + dust * 8) / 100;
	} else {
		wf = 1024 - (cloud * 14 + precip * 10 + ion * 12 + dust * 9) / 100;
	}
	long long const v = static_cast<long long>(base) * dayf / 1024 * wf / 1024;
	int target = static_cast<int>(v);
	target = std::max(target, (base * 30) / 100);	// Night plus storm never below 30% of authored.
	return std::clamp(target, 0, 200);
}


/// Overcast share 0..1024: the overcast system's 700 counts as full cover.
static inline int Weather_Cover(int cloud)
{
	return std::clamp((cloud * 1024) / 700, 0, 1024);
}


/// Weather's share of the hour's light, permille: it only ever darkens. Pure integer.
static int Weather_Light_Permille(int cloud, int precip, int ion, int dust, bool snow)
{
	int const c = Weather_Cover(cloud);
	int loss;
	if (snow) {
		loss = (120 * c + 80 * precip + 80 * dust) / 1024;
	} else {
		loss = (120 * c + 160 * precip + 60 * ion + 110 * dust) / 1024;
	}
	return std::clamp(1000 - loss, 600, 1000);
}


/// Hour-table ambient for the given conditions: the map's reference daylight times the hour's light
/// times the weather's. Pure integer function.
static int Weather_Hour_Ambient(int authored, int u, int cloud, int precip, int ion, int dust, bool snow)
{
	if (Weather_Kept_Ambient()) {
		int const kept = MapLight::Ambient(authored, Daylight_Light(u), Daylight_Light(Weather_Anchor_U()));
		long long const v = static_cast<long long>(kept) * Weather_Light_Permille(cloud, precip, ion, dust, snow) / 1000;
		return std::clamp(static_cast<int>(v), 0, 200);
	}
	int const ref = Weather_Reference(authored);
	int t = 0;
	int const i = Daylight_Row(u, t);
	int const light = Daylight_Lerp(DAYLIGHT_ROWS[i].Light, DAYLIGHT_ROWS[i + 1].Light, t);
	long long const v = static_cast<long long>(ref) * light / 1000 * Weather_Light_Permille(cloud, precip, ion, dust, snow) / 1000;
	return std::clamp(std::max(static_cast<int>(v), (ref * 30) / 100), 0, 200);
}


/// Hour-table tints (absolute percent, neutral 100): the hour's delta plus the weather's cool nudge,
/// quantised to 3 points. Pure integer function.
static void Weather_Hour_Tint(int u, int cloud, int precip, int ion, int dust, bool snow, int & r, int & g, int & b)
{
	int t = 0;
	int const i = Daylight_Row(u, t);
	int d[3];
	for (int k = 0; k < 3; k++) {
		d[k] = Daylight_Lerp(DAYLIGHT_ROWS[i].Tint[k], DAYLIGHT_ROWS[i + 1].Tint[k], t);
	}
	int const c = Weather_Cover(cloud);
	int w[3] = {0, 0, 0};
	if (snow) {
		w[0] = (-3 * c - 2 * dust) / 1024;
		w[2] = (5 * c + 3 * dust) / 1024;
	} else {
		w[0] = (-2 * c - 2 * precip - 4 * ion + 6 * dust) / 1024;
		w[1] = (-1 * precip - 10 * ion) / 1024;
		w[2] = (3 * c + 3 * precip + 13 * ion - 12 * dust) / 1024;
	}
	if (Weather_Keeps_Map_Light()) {
		// Quantised around the map's own tint, so its own hour in clear weather shows that tint exactly.
		int now[3];
		int anchor[3];
		int kept[3];
		Daylight_Colour(u, now);
		Daylight_Colour(Weather_Anchor_U(), anchor);
		MapLight::Tint(_AuthoredTint, now, anchor, kept);
		r = std::max(1, _AuthoredTint[0] + Weather_Quantize3(kept[0] - _AuthoredTint[0] + w[0]));
		g = std::max(1, _AuthoredTint[1] + Weather_Quantize3(kept[1] - _AuthoredTint[1] + w[1]));
		b = std::max(1, _AuthoredTint[2] + Weather_Quantize3(kept[2] - _AuthoredTint[2] + w[2]));
		return;
	}
	for (int k = 0; k < 3; k++) {
		d[k] += w[k];
	}
	r = std::max(1, 100 + Weather_Quantize3(d[0]));
	g = std::max(1, 100 + Weather_Quantize3(d[1]));
	b = std::max(1, 100 + Weather_Quantize3(d[2]));
}


/*
 * Render-only precipitation particles. Each drop or flake lives in world space: X/Y is the
 * lepton position it will land on, Surface the height (leptons) of whatever it lands on there
 * (terrain level, or the roof of a building occupying the cell), Z its current height. It is
 * projected every frame like any world object, so it scrolls with the map, and it ends where
 * it meets that surface. They use their own generator and the wall clock (Frame in checksum
 * mode) and never feed back into the simulation.
 */
struct WeatherParticle {
	float X;			// Landing point, world leptons.
	float Y;
	float Z;			// Current height, leptons.
	float Surface;		// Height the particle terminates at, leptons.
	float Speed;		// Fall speed, leptons per second.
	float Phase;
	float Settle;		// Snow only: seconds left lying on the surface (> 0 = settled).
	float SettleLife;
	float Depth;		// 0 (far) .. 1 (near) parallax depth layer.
	int   Length;
	bool  Roof;			// Lands on a building roof (no depth test; the roof is its own top).
	bool  Live;
};

/*
 * Short-lived splashes where rain lands, anchored in world space (ground or roof).
 */
struct WeatherSplash {
	float X;
	float Y;
	float Z;
	float Age;
	uint8_t SurfaceKind;	// 0 = soft soil/grass, 1 = hard/roof/paved/rock, 2 = water.
	bool  Roof;
	bool  Active;
};

static const int MAX_WEATHER_SPLASHES = 6144;
static const float WEATHER_SPLASH_LIFE = 0.16f;
static WeatherSplash _WeatherSplashes[MAX_WEATHER_SPLASHES];
static LiveSpan::Ring _SplashRing;		// The splashes written last: every active one is in its window.

static const int MAX_WEATHER_PARTICLES = 16384;	// GPU layer at 4x 4K density (V3/V4).
static const int WEATHER_CPU_PARTICLES = 1800;	// The CPU fallback keeps its old count.
static WeatherParticle _WeatherParticles[MAX_WEATHER_PARTICLES];
static int _WeatherParticleEnd = 0;		// GPU layer: no particle at or past it is live.
static unsigned int _WeatherRenderRng = 0x5EED1999u;
static unsigned int _WeatherRenderLastTime = 0;
static int _WeatherRenderSeenFlash = 0;
static unsigned int _WeatherRenderFlashStart = 0;
/*
 * V6: while a gameplay ion storm rages and the GPU weather layer is available, the storm's colour
 * is a GPU grade instead of a re-tint of every drawer and colour scheme (which stalled the game
 * behind screen static at the start and the end). Decided when the storm starts (or is restored
 * after a load) and kept until it ends. Render-only: drawers are not saved, checksummed or read
 * by the simulation; IsActive, the ambient and every Scen value move exactly as before.
 */
static bool _IonTintOnGpu = false;

/// Can the storm colour be a GPU grade? Same conditions as the GPU weather layer.
static bool Ion_Grade_Possible(void)
{
	return Video_Gpu_Weather_Available();
}

/*
 * V7/V9/V6 world grade, render-side. The CPU still bakes the director's ambient and tint into the
 * cells (cell lighting is saved state, so it must stay exactly as before), one step every 3 s.
 * The grade only smooths what reaches the screen: the screen shows the ambient and tint through a
 * DayGlide (dayglide.h), which crosses each step at an even rate over the 3 s up to the next one, so
 * the steps join into one ramp; the grade is that shown value over the baked one.
 */
static int _BakedAmbient = -1;			// Ambient the tactical tile cache was last fully drawn with.
static int _BakedTint[3] = { 100, 100, 100 };
static float _GradeAmbient = -1.0f;		// Ambient and tint the screen shows (the glides' values this frame).
static float _GradeTint[3] = { 100.0f, 100.0f, 100.0f };
static DayGlide::Glide _GlideAmbient;
static DayGlide::Glide _GlideTint[3];
static float _GradeIon = 0.0f;			// Eased ion storm grade strength 0..1.
static float _GradeWet = 0.0f;			// Eased wet-ground strength 0..1 (V9).
static double _GradeLastGameTime = -1.0;
static int _SurfFrame = -1;				// Weather on surfaces (Render_Surface_State): frame its state is for; -1 = rebuild.

// Render-only: the ambient the screen shows this frame (the world grade's glide), or the scenario's own
// when the GPU world view has not graded a recent frame.
static float Weather_Shown_Ambient(void)
{
	if (Scen == NULL) {
		return 100.0f;
	}
	if (_GradeAmbient >= 0.0f && _GradeLastGameTime >= 0.0 && std::fabs(_GradeLastGameTime - static_cast<double>(Frame)) <= 2.0) {
		return _GradeAmbient;
	}
	return static_cast<float>(Scen->CurrentAmbientLight);
}

/// <summary>
/// Render-only: the mean, over a grid of cells in view, of the part of a cell's light that does not follow the
/// scenario ambient (CellClass::Init_Light): the level light of its height less the ground light, plus the light
/// of the local lights on it, in NORMAL_LIGHT units.
/// </summary>
static float Weather_View_Light_Offset(int w, int h);

static Coord _FlashStrike(0, 0, 0);		// Render-only: where the latest bolt struck (GPU flash centre).
static bool _FlashHasStrike = false;	// False for atmospheric flashes (no strike point).

static unsigned int Weather_Render_Random(unsigned int max_val)
{
	_WeatherRenderRng = _WeatherRenderRng * 1664525u + 1013904223u;
	return (max_val > 0) ? ((_WeatherRenderRng >> 16) % max_val) : 0;
}

static inline void Weather_Unpack_565(uint16_t pixel, uint8_t & r, uint8_t & g, uint8_t & b)
{
	r = static_cast<uint8_t>(((pixel >> 11) & 0x1F) * 255 / 31);
	g = static_cast<uint8_t>(((pixel >> 5) & 0x3F) * 255 / 63);
	b = static_cast<uint8_t>((pixel & 0x1F) * 255 / 31);
}

static inline uint16_t Weather_Pack_565(uint8_t r, uint8_t g, uint8_t b)
{
	return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}


/*
 * Weather only touches visible terrain. The tactical view is divided into 16x16 pixel tiles;
 * a tile is visible when the cell under its centre is inside the local (playable) map area and
 * is not shrouded. The mask is rebuilt when the view scrolls or every 250ms (shroud reveals).
 */
static const int WEATHER_MASK_TILE = 16;
static std::vector<uint8_t> _WeatherMask;
static int _WeatherMaskW = 0;
static int _WeatherMaskH = 0;
static int _WeatherMaskTW = 0;
static int _WeatherMaskPixX = 0;
static int _WeatherMaskPixY = 0;
static unsigned int _WeatherMaskBucket = 0xFFFFFFFFu;

/// Is the terrain under the centre of mask tile (tx, ty) of a view at world pixel (px, py) shown: inside the local map area and not shrouded?
static bool Weather_Tile_Visible(int px, int py, int tx, int ty)
{
	if (TacticalMap == NULL) return false;
	Point2D const lep = TacticalMap->Pixel_To_Lepton(Point2D(px + tx * WEATHER_MASK_TILE + WEATHER_MASK_TILE / 2, py + ty * WEATHER_MASK_TILE + WEATHER_MASK_TILE / 2));
	if (lep.X < 0 || lep.Y < 0) return false;
	int const cx = lep.X / CELL_LEPTON;
	int const cy = lep.Y / CELL_LEPTON;
	if (cx >= MAP_CELL_W || cy >= MAP_CELL_H) return false;
	Cell const c(cx, cy);
	if (!Map.In_Local_Radar(c, false) && !EdgeScenery::Shows(c)) return false;
	return !Map.Is_Shrouded_Apparent(Map[c].Cell_Coord());
}

/// The mask's answer for one view pixel, worked out for that pixel alone: what a caller with a few points asks instead of building the mask.
static bool Weather_Point_Visible(int x, int y, int w, int h)
{
	if (x < 0 || y < 0 || x >= w || y >= h || TacticalMap == NULL) return false;
	return Weather_Tile_Visible(TacticalMap->TacPixelX, TacticalMap->TacPixelY, x / WEATHER_MASK_TILE, y / WEATHER_MASK_TILE);
}

static void Weather_Update_Mask(int w, int h, unsigned int now)
{
	unsigned int const bucket = now / 250u;
	int const px = (TacticalMap != NULL) ? TacticalMap->TacPixelX : 0;
	int const py = (TacticalMap != NULL) ? TacticalMap->TacPixelY : 0;
	if (!_WeatherMask.empty() && w == _WeatherMaskW && h == _WeatherMaskH && px == _WeatherMaskPixX && py == _WeatherMaskPixY && bucket == _WeatherMaskBucket) {
		return;
	}
	_WeatherMaskW = w;
	_WeatherMaskH = h;
	_WeatherMaskPixX = px;
	_WeatherMaskPixY = py;
	_WeatherMaskBucket = bucket;

	int const tw = (w + WEATHER_MASK_TILE - 1) / WEATHER_MASK_TILE;
	int const th = (h + WEATHER_MASK_TILE - 1) / WEATHER_MASK_TILE;
	_WeatherMaskTW = tw;
	_WeatherMask.assign(static_cast<size_t>(tw) * static_cast<size_t>(th), 0);
	if (TacticalMap == NULL) {
		return;
	}

	for (int ty = 0; ty < th; ty++) {
		for (int tx = 0; tx < tw; tx++) {
			if (Weather_Tile_Visible(px, py, tx, ty)) {
				_WeatherMask[static_cast<size_t>(ty) * tw + tx] = 1;
			}
		}
	}
}

static inline bool Weather_Visible(int x, int y)
{
	if (x < 0 || y < 0 || x >= _WeatherMaskW || y >= _WeatherMaskH) return false;
	return _WeatherMask[static_cast<size_t>(y / WEATHER_MASK_TILE) * _WeatherMaskTW + (x / WEATHER_MASK_TILE)] != 0;
}

static inline void Weather_Blend_Pixel(char * base, int stride, int x, int y, int cr, int cg, int cb, int alpha)
{
	/*
	 * Alpha is in percent. Snow passes 120 for its single-pixel flakes; above 100 the background
	 * weight went negative and the result overflowed uint8_t, so on ground darker than about
	 * 70% grey a "white" flake wrapped round to a dark blue-grey speck. Full cover is the most
	 * a blend can give.
	 */
	alpha = std::clamp(alpha, 0, 100);
	uint16_t * line = reinterpret_cast<uint16_t *>(base + y * stride);
	uint8_t r, g, b;
	Weather_Unpack_565(line[x], r, g, b);
	r = static_cast<uint8_t>((r * (100 - alpha) + cr * alpha) / 100);
	g = static_cast<uint8_t>((g * (100 - alpha) + cg * alpha) / 100);
	b = static_cast<uint8_t>((b * (100 - alpha) + cb * alpha) / 100);
	line[x] = Weather_Pack_565(r, g, b);
}


/*
 * ---------------------------------------------------------------------------------------------
 *  World-space precipitation helpers.
 *
 *  Projection matches Tactical::Coord_To_Pixel (Rectangular_To_Isometric, lepton -> pixel,
 *  Z lift, minus TacPixel), in view-relative pixels. "Ground row" is the view row of the
 *  point's (X, Y, 0) projection: the engine's sprite depth is a function of that row alone
 *  (see ParticleClass::Draw_It: (BoundsY + Scroll - pixel.Y) - Z_Lepton_To_Pixel(Z)), which
 *  is what lets a drop be depth tested against terrain and buildings in the depth buffer.
 * ---------------------------------------------------------------------------------------------
 */
static float _WeatherZPixPerLepton = 0.0f;
static bool _WeatherDepthValid = false;
static int _WeatherDepthBias = 0;
static int _WeatherDepthPixX = 0x7FFFFFFF;
static int _WeatherDepthPixY = 0x7FFFFFFF;
static unsigned int _WeatherDepthBucket = 0xFFFFFFFFu;
/*
 * GPU world view (dx12_gpu_plan.md section 12, weather depth): the CPU depth buffer holds no
 * terrain or sprites there, so the depth is calibrated against the terrain pass's own depth
 * (GpuTerrain_Ground_Depth) and each particle is tested per pixel against the world depth target
 * by the GPU weather layer (fs_weather.sc). _WxDepthCode is the shape code of the particle being
 * emitted (0 = untested).
 */
static bool _WeatherGpuDepth = false;
static bool _WeatherDepthCalibratedGpu = false;
static float _WxDepthCode = 0.0f;

static const float WEATHER_RAIN_FALL_PX = 300.0f;	// Rain falls from up to ~1.6x this many px above its surface.
static const float WEATHER_SNOW_FALL_PX = 220.0f;
static const int WEATHER_DEPTH_SLACK = 6;			// Drop z pulled this many rows nearer: no self-occlusion on bumpy tiles.

static inline float Weather_ZPix(void)
{
	if (_WeatherZPixPerLepton <= 0.0f) {
		int const ref = LEVEL_LEPTON_H * 10;
		_WeatherZPixPerLepton = static_cast<float>(Tactical::Z_Lepton_To_Pixel(ref)) / static_cast<float>(ref);
	}
	return _WeatherZPixPerLepton;
}

/// World lepton point -> view-relative screen x and ground row (Z = 0).
static inline void Weather_Project_Ground(float x, float y, float & sx, float & ground_row)
{
	int const tpx = (TacticalMap != NULL) ? TacticalMap->TacPixelX : 0;
	int const tpy = (TacticalMap != NULL) ? TacticalMap->TacPixelY : 0;
	sx = (x - y) * static_cast<float>(ISO_TILE_PIXEL_W / 2) / static_cast<float>(CELL_LEPTON) - static_cast<float>(tpx);
	ground_row = (x + y) * static_cast<float>(ISO_TILE_PIXEL_H / 2) / static_cast<float>(CELL_LEPTON) - static_cast<float>(tpy);
}

/// View-relative pixel + ground row -> world lepton point (inverse of the above).
static inline void Weather_Unproject_Ground(float sx, float ground_row, float & x, float & y)
{
	int const tpx = (TacticalMap != NULL) ? TacticalMap->TacPixelX : 0;
	int const tpy = (TacticalMap != NULL) ? TacticalMap->TacPixelY : 0;
	float const a = (ground_row + static_cast<float>(tpy)) * static_cast<float>(CELL_LEPTON) / static_cast<float>(ISO_TILE_PIXEL_H / 2);	// X + Y
	float const b = (sx + static_cast<float>(tpx)) * static_cast<float>(CELL_LEPTON) / static_cast<float>(ISO_TILE_PIXEL_W / 2);			// X - Y
	x = (a + b) * 0.5f;
	y = (a - b) * 0.5f;
}

/// The surface a particle landing at (x, y) meets: the cell's terrain level, or the roof of a
/// building occupying the cell. Read-only map queries; nothing is written.
static void Weather_Surface_At(float x, float y, float & surface, bool & roof)
{
	surface = 0.0f;
	roof = false;
	if (x < 0.0f || y < 0.0f) return;
	int const cx = static_cast<int>(x) / CELL_LEPTON;
	int const cy = static_cast<int>(y) / CELL_LEPTON;
	if (cx >= MAP_CELL_W || cy >= MAP_CELL_H) return;
	Cell const c(cx, cy);
	if (!Map.Is_Valid(c)) return;
	CellClass const & cell = Map[c];
	surface = static_cast<float>(cell.Height * LEVEL_LEPTON_H);
	BuildingClass const * building = cell.Cell_Building();
	if (building != NULL && building->Class != NULL) {
		int const roof_h = std::clamp(building->Class->Lepton_Dimensions().Z, LEVEL_LEPTON_H, LEVEL_LEPTON_H * 10);
		surface += static_cast<float>(roof_h);
		roof = true;
	}
}

/// Read-only surface classification for ballistic rain (terrain, water, hard paving, bridge deck, roof).
static void Rain_Sample_Cell(float x, float y, float z, float prev_z, float & surface, uint8_t & surface_kind, bool & roof, bool & under_bridge, float & deck_z)
{
	surface = 0.0f;
	surface_kind = 0;
	roof = false;
	under_bridge = false;
	deck_z = 0.0f;
	if (x < 0.0f || y < 0.0f) return;
	int const cx = static_cast<int>(x) / CELL_LEPTON;
	int const cy = static_cast<int>(y) / CELL_LEPTON;
	if (cx >= MAP_CELL_W || cy >= MAP_CELL_H) return;
	Cell const c(cx, cy);
	if (!Map.Is_Valid(c)) return;
	CellClass const & cell = Map[c];
	float const base_z = static_cast<float>(cell.Height * LEVEL_LEPTON_H);
	surface = base_z;
	LandType const lt = cell.Land_Type();
	if (lt == LAND_WATER) {
		surface_kind = 2;
	} else if (lt == LAND_ROAD || lt == LAND_ROCK || lt == LAND_WALL || lt == LAND_TUNNEL) {
		surface_kind = 1;
	} else if (Scen != NULL && Scen->Theater == THEATER_TOKYO && lt != LAND_ICE
		&& cell.ITType >= ISOTILE_FIRST && cell.ITType < IsometricTileTypes.Count()
		&& IsometricTileTypes[cell.ITType] != NULL && !IsometricTileTypes[cell.ITType]->IsAllowBuilding) {
		surface_kind = 1;
	}
	if (cell.IsUnderBridge) {
		under_bridge = true;
		deck_z = base_z + static_cast<float>(cell.Bridge_Height_Leptons(Coord(static_cast<int>(x), static_cast<int>(y), static_cast<int>(std::max(0.0f, z)))));
		if (prev_z >= deck_z - 36.0f && z <= deck_z + 2.0f) {
			surface = deck_z;
			surface_kind = 1;
			roof = true;
		}
	}
	BuildingClass const * building = cell.Cell_Building();
	if (building != NULL && building->Class != NULL) {
		int const roof_h = std::clamp(building->Class->Lepton_Dimensions().Z, LEVEL_LEPTON_H, LEVEL_LEPTON_H * 10);
		float const roof_z = base_z + static_cast<float>(roof_h);
		if (roof_z >= surface) {
			surface = roof_z;
			surface_kind = 1;
			roof = true;
		}
	}
}

static void Weather_Surface_At_Rain(float x, float y, float z, float prev_z, float & surface, uint8_t & surface_kind, bool & roof)
{
	bool under_bridge = false;
	float deck_z = 0.0f;
	Rain_Sample_Cell(x, y, z, prev_z, surface, surface_kind, roof, under_bridge, deck_z);
}

static float Weather_View_Light_Offset(int w, int h)
{
	if (Scen == NULL) {
		return 0.0f;
	}
	bool const ion = IonStormClass::Is_Ion_Storm_Active();
	int const level = ion ? Scen->IonLevelLight : Scen->LevelLight;
	int const ground = ion ? Scen->IonGroundLight : Scen->GroundLight;
	float sum = 0.0f;
	int count = 0;
	for (int gy = 0; gy < 6; gy++) {
		for (int gx = 0; gx < 8; gx++) {
			float x, y;
			Weather_Unproject_Ground((static_cast<float>(gx) + 0.5f) * static_cast<float>(w) / 8.0f, (static_cast<float>(gy) + 0.5f) * static_cast<float>(h) / 6.0f, x, y);
			if (x < 0.0f || y < 0.0f || static_cast<int>(x) / CELL_LEPTON >= MAP_CELL_W || static_cast<int>(y) / CELL_LEPTON >= MAP_CELL_H) {
				continue;
			}
			Cell const c(static_cast<int>(x) / CELL_LEPTON, static_cast<int>(y) / CELL_LEPTON);
			if (!Map.Is_Valid(c)) {
				continue;
			}
			CellClass const & cell = Map[c];
			sum += static_cast<float>(cell.Height * level - ground + cell.Ambient);
			count++;
		}
	}
	return (count > 0) ? sum / static_cast<float>(count) : 0.0f;
}

/// Raw depth-buffer value under a view-relative pixel, or 0xFFFF (nothing drawn) off-buffer.
static inline int Weather_Depth_At(int vx, int vy, Rect const & rect)
{
	if (DepthBuffer == NULL) return 0xFFFF;
	Rect const & b = DepthBuffer->Get_Bounds();
	int const px = vx + rect.X - b.X;
	int const py = vy + rect.Y - b.Y;
	if (px < 0 || py < 0 || px >= b.Width || py >= b.Height) return 0xFFFF;
	return *reinterpret_cast<unsigned short const *>(DepthBuffer->Get_Buffer_Offset(Point2D(px, py)));
}

/// The engine's sprite depth for a ground row, before any per-art offset.
static inline int Weather_Depth_Key(float ground_row, Rect const & rect)
{
	Rect const & b = DepthBuffer->Get_Bounds();
	return static_cast<int>(static_cast<unsigned short>(b.Y + DepthBuffer->Get_Scroll() - (static_cast<int>(ground_row) + rect.Y)));
}

/// The world pass's depth key for a ground row (gpusprite.cpp Compute_Depth's domain: the CPU key
/// moved from the depth buffer's scroll to 0x8000 - tactical row).
static inline int Weather_Gpu_Depth_Key(float ground_row, Rect const & rect)
{
	return 0x8000 - (static_cast<int>(ground_row) + rect.Y) + TacticalRect.Y;
}

/// <summary>
/// Measures how the terrain's stored depth relates to the ground-row key (tile depth bytes
/// add an offset the sprite formula does not know about) by sampling bare terrain cells in
/// view and taking the median. Rerun when the view moves or every 250 ms. It tests its 48 points
/// themselves and does not need the visibility mask.
/// </summary>
static void Weather_Calibrate_Depth(int w, int h, Rect const & rect, unsigned int now)
{
	int const px = (TacticalMap != NULL) ? TacticalMap->TacPixelX : 0;
	int const py = (TacticalMap != NULL) ? TacticalMap->TacPixelY : 0;
	unsigned int const bucket = now / 250u;
	if (px == _WeatherDepthPixX && py == _WeatherDepthPixY && bucket == _WeatherDepthBucket && _WeatherDepthCalibratedGpu == _WeatherGpuDepth) {
		return;
	}
	_WeatherDepthPixX = px;
	_WeatherDepthPixY = py;
	_WeatherDepthBucket = bucket;
	_WeatherDepthValid = false;
	_WeatherDepthCalibratedGpu = _WeatherGpuDepth;
	if (DepthBuffer == NULL || TacticalMap == NULL) {
		return;
	}

	int samples[48];
	int count = 0;
	float const zpx = Weather_ZPix();
	for (int gy = 0; gy < 6; gy++) {
		for (int gx = 0; gx < 8; gx++) {
			float const vx = (static_cast<float>(gx) + 0.5f) * static_cast<float>(w) / 8.0f;
			float const vg = (static_cast<float>(gy) + 0.5f) * static_cast<float>(h) / 6.0f;
			float wx, wy;
			Weather_Unproject_Ground(vx, vg, wx, wy);
			float surface;
			bool roof;
			Weather_Surface_At(wx, wy, surface, roof);
			if (roof || wx < 0.0f || wy < 0.0f) continue;
			int const sy = static_cast<int>(vg - surface * zpx);
			int const sx = static_cast<int>(vx);
			if (sy < 0 || sy >= h || !Weather_Point_Visible(sx, sy, w, h)) continue;
			if (_WeatherGpuDepth) {
				int stored = 0;
				if (!GpuTerrain_Ground_Depth(static_cast<int>(wx) / CELL_LEPTON, static_cast<int>(wy) / CELL_LEPTON, sx, sy, &stored)) continue;
				samples[count++] = stored - Weather_Gpu_Depth_Key(vg, rect);
				continue;
			}
			int const stored = Weather_Depth_At(sx, sy, rect);
			if (stored == 0xFFFF) continue;
			samples[count++] = stored - Weather_Depth_Key(vg, rect);
		}
	}
	if (count >= 5) {
		std::nth_element(samples, samples + count / 2, samples + count);
		_WeatherDepthBias = samples[count / 2];
		_WeatherDepthValid = std::abs(_WeatherDepthBias) < 4096;
	}
}

/// Is a particle pixel in front of whatever the depth buffer holds there? zdrop < 0 = untested.
static inline bool Weather_Depth_Pass(int vx, int vy, int zdrop, Rect const & rect)
{
	if (zdrop < 0) return true;
	return zdrop < Weather_Depth_At(vx, vy, rect);
}

/// Depth value a particle landing on ground row 'ground_row' should test with, or -1 to skip.
/// GPU world view (_WeatherGpuDepth): the CPU test is skipped (-1) and the depth goes to the
/// GPU weather layer instead, as the shape code the next emitted quads carry (_WxDepthCode).
static inline int Weather_Particle_Depth(float ground_row, bool roof, Rect const & rect)
{
	if (_WeatherGpuDepth) {
		_WxDepthCode = 0.0f;
		if (!roof && _WeatherDepthValid) {
			int const z = std::clamp(Weather_Gpu_Depth_Key(ground_row, rect) + _WeatherDepthBias - WEATHER_DEPTH_SLACK, 0, 0xFFFF);
			_WxDepthCode = static_cast<float>(z + 1) * GPU_WEATHER_DEPTH_STEP;
		}
		return -1;
	}
	if (roof || !_WeatherDepthValid || DepthBuffer == NULL) return -1;
	return std::max(0, Weather_Depth_Key(ground_row, rect) + _WeatherDepthBias - WEATHER_DEPTH_SLACK);
}

static inline bool Is_Tiberium_Atmo_Kind(Atmosphere::Kind kind)
{
	return kind == Atmosphere::KIND_TIB_DUST
		|| kind == Atmosphere::KIND_SPORE_BLOOM
		|| kind == Atmosphere::KIND_TIB_SPORES
		|| kind == Atmosphere::KIND_VINIFERA_SPORES
		|| kind == Atmosphere::KIND_TEAL_SPORES
		|| kind == Atmosphere::KIND_PNW_SPORES
		|| kind == Atmosphere::KIND_TIB_GAS
		|| kind == Atmosphere::KIND_MIRE_GAS
		|| kind == Atmosphere::KIND_CRYSTAL_DUST
		|| kind == Atmosphere::KIND_TIB_HAZE;
}

/// Depth key for Tiberium spores/particles so fields behind or beneath bridges are occluded by the bridge deck.
static inline int Weather_Tiberium_Depth(float wx, float wy, float wz, float ground_row, Rect const & rect)
{
	bool under_bridge = false;
	if (wx >= 0.0f && wy >= 0.0f) {
		int const cx = static_cast<int>(wx) / CELL_LEPTON;
		int const cy = static_cast<int>(wy) / CELL_LEPTON;
		if (cx >= 0 && cy >= 0 && cx < MAP_CELL_W && cy < MAP_CELL_H) {
			Cell const c(cx, cy);
			if (Map.Is_Valid(c)) {
				CellClass const & cell = Map[c];
				if (cell.IsUnderBridge && wz < static_cast<float>((cell.Height + BRIDGE_CELL_HEIGHT) * LEVEL_LEPTON_H)) {
					under_bridge = true;
				}
			}
		}
	}
	if (_WeatherGpuDepth) {
		_WxDepthCode = 0.0f;
		if (_WeatherDepthValid) {
			int const key = Weather_Gpu_Depth_Key(ground_row, rect);
			int const z = std::clamp(key + _WeatherDepthBias - (under_bridge ? 1 : 3), 0, 0xFFFF);
			_WxDepthCode = static_cast<float>(z + 1) * GPU_WEATHER_DEPTH_STEP;
		}
		return -1;
	}
	if (!_WeatherDepthValid || DepthBuffer == NULL) return -1;
	int const key = Weather_Depth_Key(ground_row, rect);
	return std::max(0, key + _WeatherDepthBias - (under_bridge ? 1 : 3));
}

/// Sets the depth code of a bank lying height_px above surface elevation surface_px on ground row
/// ground_row (fs_weather.sc kind 9): terrain drawn at screen row sy = ground_row - surface_px - height_px
/// holds the ground-plane key of sy + surface_px = ground_row - height_px, so clamping height_px >= 0 keeps
/// fog behind terrain it still lies below. 0 (untested) without a calibrated depth.
static void Weather_Bank_Depth(float ground_row, float surface_px, float height_px, Rect const & rect)
{
	_WxDepthCode = 0.0f;
	if (_WeatherGpuDepth && _WeatherDepthValid) {
		int const z = std::clamp(Weather_Gpu_Depth_Key(Atmosphere::Bank_Depth_Ground_Row(ground_row, surface_px, height_px), rect) + _WeatherDepthBias, 0, 0xFFFF);
		_WxDepthCode = static_cast<float>(z + 1) * GPU_WEATHER_DEPTH_STEP;
	}
}

static bool _WeatherParticlesSnow = false;
static float _WeatherSpawnMarginExtra = 0.0f;	// Extra upwind/downwind spawn band (px) for heavy drift.
static float _WeatherSnowFallScale = 1.0f;		// Flake fall speed scale (blizzard wind).
static bool _WeatherParticlesGpu = false;	// Particles were spawned with the GPU look (V3/V4).

/// <summary>
/// (Re)spawns a drop or flake over a random world point whose ground projects into (or just
/// below) the view, so the column above it can cross the view. 'initial' scatters it along
/// its fall so a fresh field of precipitation does not arrive as one sheet.
/// </summary>
static void Weather_Spawn_Particle(WeatherParticle & p, int w, int h, bool snow, bool initial)
{
	float const zpx = Weather_ZPix();
	float const fall_px = snow ? WEATHER_SNOW_FALL_PX : WEATHER_RAIN_FALL_PX;
	// The GPU look slants rain and drifts snow downwind, so it lands up to ~200 px from where it
	// entered the view: spawn over a wider band so the upwind edge is not left bare.
	int const margin = _WeatherParticlesGpu ? 240 + static_cast<int>(_WeatherSpawnMarginExtra) : 40;
	float const vx = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(w + 2 * margin))) - static_cast<float>(margin);
	float const vg = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(h + static_cast<int>(fall_px * 1.6f) + 40)));
	Weather_Unproject_Ground(vx, vg, p.X, p.Y);
	Weather_Surface_At(p.X, p.Y, p.Surface, p.Roof);

	float const drop_px = fall_px * (0.6f + static_cast<float>(Weather_Render_Random(1001)) / 1000.0f);
	float const above = drop_px / zpx;
	p.Z = p.Surface + (initial ? above * static_cast<float>(Weather_Render_Random(1001)) / 1000.0f : above);
	p.Phase = static_cast<float>(Weather_Render_Random(6283)) / 1000.0f;
	p.Settle = 0.0f;
	p.SettleLife = 1.0f;
	p.Depth = static_cast<float>(Weather_Render_Random(1001)) / 1000.0f;
	if (_WeatherParticlesGpu) {
		/*
		 * GPU look at 4K (V3/V4): Length is the base streak length in pixels (scaled with the
		 * precipitation when drawn) or the flake size class 1..3.
		 */
		if (snow) {
			p.Speed = (40.0f + static_cast<float>(Weather_Render_Random(50))) * _WeatherSnowFallScale / zpx;
			unsigned const roll = Weather_Render_Random(10);
			p.Length = (roll < 6) ? 1 : ((roll < 9) ? 2 : 3);
		} else {
			p.Speed = (560.0f + static_cast<float>(Weather_Render_Random(200))) / zpx;
			p.Length = 16 + static_cast<int>(Weather_Render_Random(9));	// 16..24 px base.
		}
	} else if (snow) {
		p.Speed = (35.0f + static_cast<float>(Weather_Render_Random(40))) / zpx;
		p.Length = (Weather_Render_Random(4) == 0) ? 2 : 1;		// Flake size in pixels.
	} else {
		p.Speed = (520.0f + static_cast<float>(Weather_Render_Random(180))) / zpx;
		p.Length = 6 + static_cast<int>(Weather_Render_Random(5));	// 6..10 px.
	}
	p.Live = true;
}


/*
 * Tiberium spores live in world space, rising from the visible Tiberium cells the tactical
 * view hands over each frame. They are purely visual and are advanced from the render path,
 * so they draw on a generator of their own: pulling from WeatherRngSeed here would shift the
 * lightning timer that Weather_AI runs inside the logic tick.
 */
struct SporeParticle {
	float X;
	float Y;
	float Z;
	float DriftX;
	float DriftY;
	float Rise;
	float Age;
	float Life;
	float Phase;
	uint8_t Species;
	bool Active;
};

static const int MAX_SPORES = 6400;
static const int MAX_SPORES_CPU = 450;						// The classic view's cap, unchanged.
// GPU view: a finer, slower shimmer. Rates against the classic view's (SPORES_PER_CELL_SECOND, rise 55 to 110, life 2 to 4 s, drift 18, wobble 10).
static const float GPU_SPORE_RATE_K = 1.25f;				// Spawn rate share; with twice the life, 2.5 times the spores in the air.
static const float GPU_SPORE_SLOW = 0.5f;					// Rise, drift and wobble speed share.
static const float GPU_SPORE_LIFE_K = 2.0f;					// Life share (the height reached stays the same).
static const float GPU_SPORE_SPAWN_CAP = 16.0f;				// Spawns banked at most (the classic view's is 8).
static const int MAX_SPORE_SOURCE_CELLS = 256;
static const float SPORES_PER_CELL_SECOND = 0.28f;	// V10: was 0.35; the 4K motes are larger.

static SporeParticle _Spores[MAX_SPORES];
static LiveSpan::Span _SporeSpan;		// Every active spore lies below its End: the walks stop there.
static Coord _SporeSourceCells[MAX_SPORE_SOURCE_CELLS];
static uint8_t _SporeSourceSpecies[MAX_SPORE_SOURCE_CELLS];
static int _SporeSourceCount = 0;
static int _SporeTiberiumCells = 0;
static int _SporeViewCells = 0;
static float _SporeSpawnBudget = 0.0f;
static unsigned int _SporeTime = 0;
static unsigned int _SporeLastTime = 0;
static unsigned int _SporeRngSeed = 0x5EED5A0Fu;


static unsigned int Spore_Random(unsigned int max_val)
{
	_SporeRngSeed = _SporeRngSeed * 1664525u + 1013904223u;
	return (max_val > 0) ? ((_SporeRngSeed >> 16) % max_val) : 0;
}


static float Spore_Random_Range(float low, float high)
{
	return low + (high - low) * (static_cast<float>(Spore_Random(10001)) / 10000.0f);
}


static void Spore_Reset(void)
{
	for (int i = 0; i < MAX_SPORES; i++) {
		_Spores[i].Active = false;
	}
	_SporeSpan.Reset();
	_SporeSourceCount = 0;
	_SporeTiberiumCells = 0;
	_SporeViewCells = 0;
	_SporeSpawnBudget = 0.0f;
	_SporeLastTime = 0;
}


/// <summary>
/// Ages, moves and spawns spores. Spawning scales with the number of visible Tiberium cells
/// and stops entirely when none are in view, so spores only ever rise from the fields.
/// </summary>
static void Spore_Update(float dt, bool gpu)
{
	/*
	 * The clock is Weather_Render's game time: it stands still while the game is paused, so the spores
	 * freeze with the rain and the clouds instead of drifting on over a paused battlefield.
	 */
	_SporeLastTime = _SporeTime;
	dt = std::clamp(dt, 0.0f, 0.5f);
	if (dt <= 0.0f) {
		return;
	}

	int alive = 0;
	int const cap = gpu ? MAX_SPORES : MAX_SPORES_CPU;
	float const slow = gpu ? GPU_SPORE_SLOW : 1.0f;
	for (int i = 0; i < _SporeSpan.End; i++) {
		SporeParticle & s = _Spores[i];
		if (!s.Active) {
			continue;
		}
		s.Age += dt;
		if (s.Age >= s.Life) {
			s.Active = false;
			continue;
		}
		s.Phase += dt * 1.7f * slow;
		s.X += (s.DriftX + std::sin(s.Phase) * 10.0f * slow) * dt;
		s.Y += (s.DriftY + std::cos(s.Phase * 0.8f) * 10.0f * slow) * dt;
		s.Z += s.Rise * dt;
		alive++;
	}
	_SporeSpan.Trim([](int i) { return _Spores[i].Active; });

	if (_SporeSourceCount <= 0) {
		_SporeSpawnBudget = 0.0f;
		return;
	}

	_SporeSpawnBudget += static_cast<float>(_SporeTiberiumCells) * SPORES_PER_CELL_SECOND * (gpu ? GPU_SPORE_RATE_K : 1.0f) * dt;
	_SporeSpawnBudget = std::min(_SporeSpawnBudget, gpu ? GPU_SPORE_SPAWN_CAP : 8.0f);

	for (int i = 0; i < MAX_SPORES && _SporeSpawnBudget >= 1.0f && alive < cap; i++) {
		SporeParticle & s = _Spores[i];
		if (s.Active) {
			continue;
		}
		int const sp_idx = Spore_Random(static_cast<unsigned int>(_SporeSourceCount));
		Coord const & cell = _SporeSourceCells[sp_idx];
		s.Species = _SporeSourceSpecies[sp_idx];
		s.X = static_cast<float>(cell.X) + Spore_Random_Range(-110.0f, 110.0f);
		s.Y = static_cast<float>(cell.Y) + Spore_Random_Range(-110.0f, 110.0f);
		s.Z = static_cast<float>(cell.Z) + Spore_Random_Range(0.0f, 24.0f);
		s.DriftX = Spore_Random_Range(-18.0f, 18.0f) * slow;
		s.DriftY = Spore_Random_Range(-18.0f, 18.0f) * slow;
		s.Rise = Spore_Random_Range(55.0f, 110.0f) * slow;
		s.Age = 0.0f;
		s.Life = Spore_Random_Range(2.0f, 4.0f) * (gpu ? GPU_SPORE_LIFE_K : 1.0f);
		s.Phase = Spore_Random_Range(0.0f, 6.2831853f);
		s.Active = true;
		_SporeSpan.Use(i);
		_SporeSpawnBudget -= 1.0f;
		alive++;
	}
}


/// <summary>
/// Draws the live spores as soft 3x3 green-white points at their projected world position.
/// </summary>
static void Spore_Draw(Surface & surface, char * base, int stride, Rect const & tactical_rect)
{
	for (int i = 0; i < _SporeSpan.End; i++) {
		SporeParticle const & s = _Spores[i];
		if (!s.Active) {
			continue;
		}

		Point2D pt;
		Coord const coord(static_cast<int>(s.X), static_cast<int>(s.Y), static_cast<int>(s.Z));
		if (!Debug_Map) {
			Cell const scell = coord.As_Cell();
			if (!EdgeScenery::Is_Uncovered(scell) || Map.Is_Shrouded_Apparent(coord)) {
				continue;
			}
		}
		if (TacticalMap == NULL || !TacticalMap->Coord_To_Pixel(coord, pt)) {
			continue;
		}

		/*
		 * Fade in over half a second, out over the last second, with a slow twinkle.
		 */
		float alpha = std::min(1.0f, s.Age / 0.5f);
		alpha = std::min(alpha, (s.Life - s.Age) / 1.0f);
		alpha *= 0.75f + 0.25f * std::sin(s.Phase * 3.0f);
		alpha = std::clamp(alpha, 0.0f, 1.0f);
		int const a = static_cast<int>(alpha * 256.0f);
		if (a <= 8) {
			continue;
		}
		CompositeDirty_Mark_Surface(&surface, Intersect(tactical_rect, Rect(tactical_rect.X + pt.X - 1, tactical_rect.Y + pt.Y - 1, 3, 3)));
		float gsx = 0.0f, grow = 0.0f;
		Weather_Project_Ground(s.X, s.Y, gsx, grow);
		int const zspore = Weather_Tiberium_Depth(s.X, s.Y, s.Z, grow, tactical_rect);

		for (int dy = -1; dy <= 1; dy++) {
			int const ty = pt.Y + dy;
			if (ty < 0 || ty >= tactical_rect.Height) {
				continue;
			}
			uint16_t * line = reinterpret_cast<uint16_t *>(base + ty * stride);
			for (int dx = -1; dx <= 1; dx++) {
				int const tx = pt.X + dx;
				if (tx < 0 || tx >= tactical_rect.Width || !Weather_Depth_Pass(tx, ty, zspore, tactical_rect)) {
					continue;
				}

				int add_r = 130, add_g = 240, add_b = 130;
				int weight = a;
				if (s.Species == 1) {
					// Vibrant cyan-blue for Blue Tiberium
					add_r = 15; add_g = 180; add_b = 255;
					if (dx != 0 && dy != 0) {
						add_r = 5; add_g = 80; add_b = 200;
						weight = a / 4;
					} else if (dx != 0 || dy != 0) {
						add_r = 10; add_g = 140; add_b = 240;
						weight = a / 2;
					}
				} else if (s.Species == 2) {
					// Radiant red for Cruentus
					add_r = 255; add_g = 60; add_b = 50;
					if (dx != 0 && dy != 0) {
						add_r = 160; add_g = 20; add_b = 20;
						weight = a / 4;
					} else if (dx != 0 || dy != 0) {
						add_r = 220; add_g = 40; add_b = 30;
						weight = a / 2;
					}
				} else {
					// Luminous green for Riparius
					if (dx != 0 && dy != 0) {
						add_r = 25; add_g = 150; add_b = 35;
						weight = a / 4;
					} else if (dx != 0 || dy != 0) {
						add_r = 45; add_g = 195; add_b = 55;
						weight = a / 2;
					}
				}

				uint8_t r, g, b;
				Weather_Unpack_565(line[tx], r, g, b);
				int const nr = r + (((add_r * weight) >> 8) * (255 - r) >> 8);
				int const ng = g + (((add_g * weight) >> 8) * (255 - g) >> 8);
				int const nb = b + (((add_b * weight) >> 8) * (255 - b) >> 8);
				line[tx] = Weather_Pack_565(static_cast<uint8_t>(nr), static_cast<uint8_t>(ng), static_cast<uint8_t>(nb));
			}
		}
	}
}


static bool Spore_Has_Active(void)
{
	for (int i = 0; i < _SporeSpan.End; i++) {
		if (_Spores[i].Active) {
			return true;
		}
	}
	return false;
}


/// <summary>
/// Clears the ion storm state back to its dormant condition.
/// This routine is called as a scenario is being set up, so that no storm or pending
/// storm is carried over from the previous mission.
/// </summary>
void IonStormClass::Init(void)
{
	IsActive = false;
	StartFrame = -1;
	Duration = -1;
	Deferment = 0;
	PreviousTheme = THEME_PICK_ANOTHER;
	Theme.Clear_Ion_Storm_Resume();
	_IonTintOnGpu = false;
	Weather_Init();
}


/// <summary>
/// Saves the ion storm state to the save game stream.
/// </summary>
/// <returns>Returns with the result reported by the stream write.</returns>
HRESULT IonStormClass::Save(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);
	Serialize(savestream);
	return(savestream.Result());
}


/// <summary>
/// Loads the ion storm state from the save game stream.
/// </summary>
/// <returns>Returns with the result reported by the stream read.</returns>
/// <remarks>Only the bookkeeping is restored here. Post_Load_Game must still call
/// Apply_Secondary_Effect to put the world back into its storm bound state.</remarks>
HRESULT IonStormClass::Load(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);
	savestream.Set_Context("IonStormClass");
	Serialize(savestream);
	return(savestream.Result());
}


/// <summary>
/// Lists the ion storm bookkeeping the save game carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void IonStormClass::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(IsActive);
	stream.Serialize(StartFrame);
	stream.Serialize(Duration);
	stream.Serialize(Deferment);
	// StaticShape -- artwork fetched by name when it is first needed.
	// PreviousTheme -- the score resumed after a storm is picked afresh.
}


/// <summary>
/// Fills the tactical view with a frame of screen static.
/// This routine is used while the storm is tinting or untinting the palettes, which
/// takes long enough to be noticeable. Rather than let the display sit frozen, the
/// static is tiled over the tactical view and flushed straight to the screen. Nothing
/// is drawn during scenario initialization.
/// </summary>
/// <param name="shapenum">The static shape frame to tile over the tactical view.</param>
void IonStormClass::Do_Screen_Static(int shapenum)
{
	if (!ScenarioInit) {
		if (StaticShape == NULL) {
			StaticShape = (ShapeSet const *)MFCD::Retrieve(STATIC_SHAPE_NAME);
		}
		for (int x = 0; x < TacticalRect.Width; x += STATIC_SHAPE_WIDTH) {
			for (int y = TacticalRect.Y; y < TacticalRect.Y + TacticalRect.Height; y += STATIC_SHAPE_HEIGHT) {
				Draw_Shape(*CompositeSurface, *NormalDrawer, StaticShape, shapenum, Point2D(x, y), Rect(0, 0, TacticalRect.Width, TacticalRect.Y + TacticalRect.Height));
			}
		}
		Update_Visible_Surface(CompositeSurface);
	}
}


/// <summary>
/// Records whether an ion storm is in progress.
/// This routine is used by the storm start and end handlers. The rest of the game asks
/// Is_Ion_Storm_Active rather than reaching for the flag itself.
/// </summary>
/// <remarks>This merely records the state. Use Ion_Storm_Begin and Ion_Storm_End to
/// actually raise or lift a storm.</remarks>
void IonStormClass::Set_Ion_Storm_Active(bool active)
{
	IsActive = active;
}


/// <summary>
/// Starts an ion storm, or schedules one to arrive later.
/// When a warning period is asked for, this routine merely arms the countdown and
/// returns; the storm itself begins when the AI process works the countdown down to
/// zero. Otherwise the storm breaks immediately -- ion sensitive locomotors lose power
/// (aircraft rather dramatically), the world takes on the ion tint, and the storm theme
/// replaces whatever was playing. A storm already in progress is left undisturbed.
/// </summary>
/// <param name="duration">The number of game frames the storm should last.</param>
/// <param name="warning">The number of game frames to wait before the storm breaks. Use
/// zero to start it right now.</param>
void IonStormClass::Ion_Storm_Begin(int duration, int warning)
{
	if (Weather_Ion_Suppressed()) {
		return;
	}
	int i;
	static int static_frame = 0;

	if (!Is_Ion_Storm_Active()) {
		if (warning != 0) {
			if (Deferment == 0 || Deferment >= warning) {
				Deferment = warning;
			}
			Duration = duration;

		} else {

			Duration = duration;
			StartFrame = Frame;

			for (i = Feet.Count() - 1; i >= 0; i--) {
				FootClass * foot = Feet[i];
				if (!foot->IsInLimbo && foot->Locomotion != NULL && foot->Locomotion->Is_Ion_Sensitive()) {
					foot->Locomotion->Power_Off();
					if (foot->RTTI == RTTI_AIRCRAFT) {
						((AircraftClass *)foot)->Crash(NULL);
					}
				}
				/// Crashing an aircraft can shorten the list part way through the walk, so
				/// the index is pulled back; the loop's own decrement then brings it into
				/// range.
				if (i > Feet.Count()) {
					i = Feet.Count();
				}
			}

			Scen->DesiredAmbientLight = Scen->IonAmbientLight;
			_IonTintOnGpu = Ion_Grade_Possible();	// Render-only choice, before any drawer is made.
			Set_Ion_Storm_Active(true);
			PlayerPtr->RecalcRadar = true;
			PreviousTheme = Theme.What_Is_Playing();
			Theme.Suspend_For_Ion_Storm();

			CDTimerClass<SystemTimerClass> static_timer;

			int red = NORMAL_LIGHT * Scen->IonRedTint / 100;
			int green = NORMAL_LIGHT * Scen->IonGreenTint / 100;
			int blue = NORMAL_LIGHT * Scen->IonBlueTint / 100;

			/*
			 * GPU grade (V6): the drawers keep their normal tint and the storm colour is graded in
			 * on the GPU, so there is no re-tint stall and no screen static.
			 */
			for (i = 0; i < TileDrawers.Count() && !_IonTintOnGpu; i++) {
				TileDrawers[i]->Apply_Tint(red, green, blue, true);
				if (static_timer == 0) {
					Do_Screen_Static(static_frame++);
					if (static_frame >= 30) {
						static_frame = 0;
					}
					static_timer = STATIC_DELAY;
				}
			}

			for (i = 0; i < ColorSchemes.Count() && !_IonTintOnGpu; i++) {
				ColorScheme * scheme = ColorSchemes[i];
				if (scheme->IntensityLevels > 1) {
					scheme->Converter->Apply_Tint(red, green, blue, true);
					if (static_timer == 0) {
						Do_Screen_Static(static_frame++);
						if (static_frame >= 30) {
							static_frame = 0;
						}
						static_timer = STATIC_DELAY;
					}
				}
			}

			/*
			 * The per-cell object converters (house colour through a cell's tint) live in a
			 * cache of their own; tint them too, or units and buildings skip the storm tint.
			 */
			if (!_IonTintOnGpu) {
				ColorScheme::Retint_Object_Converters(red, green, blue, true);
			}

			Map.Update_Cell_Colors();
			_BakedAmbient = -1;		// The cells were relit: the grade re-reads the baked values.
			if (Theme.Playlist_Theme("IONSTORM") != THEME_NONE) {
				Theme.Play_Song(Theme.Playlist_Theme("IONSTORM"));
			}
			Session.Messages.Add_Message(NULL, 0, Fetch_String(TXT_ION_STORM), GREEN, TextPrintType(TPF_USE_GRAD_PAL|TPF_FULLSHADOW|TPF_LED|TPF_8POINT), TICKS_PER_SECOND * 10);
			// Neither announcer has an original line for the storm breaking; the new one is Definitive only (vox.hh).
			if (!ScenarioInit && RuleGate::Ion_Storm_Rules()) {
				Speak(VOX_ION_STORM_ACTIVE);
			}
			Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		}
	}
}


/// <summary>
/// Brings the ion storm to an end.
/// This routine restores everything the storm took away -- power comes back to the ion
/// sensitive locomotors, the ambient light and the color tinting return to normal, and
/// the music that was playing when the storm rolled in is resumed. The screen static is
/// shown while the palettes are rebuilt, since that is a lengthy business.
/// </summary>
void IonStormClass::Ion_Storm_End(void)
{
	int i;
	static int static_frame = 0;

	if (Is_Ion_Storm_Active()) {
		for (i = 0; i < Feet.Count(); i++) {
			FootClass * foot = Feet[i];
			if (foot->Locomotion != NULL && foot->Locomotion->Is_Ion_Sensitive()) {
				foot->Locomotion->Power_On();
			}
		}

		Scen->DesiredAmbientLight = Scen->AmbientLight;
		Set_Ion_Storm_Active(false);
		if (PlayerPtr) PlayerPtr->RecalcRadar = true;
		ThemeType const storm = Theme.From_Name("IONSTORM");
		ThemePlan::IonStormEndMusic const storm_music = ThemePlan::Classify_Ion_Storm_End_Music(
			storm, Theme.What_Is_Playing(), Theme.Queued_Song());
		if (storm_music == ThemePlan::ION_END_STOP_AND_RESUME) {
			Theme.Stop_Ion_Storm(PlayerPtr != NULL);
		} else if (storm_music == ThemePlan::ION_END_CANCEL_QUEUED) {
			Theme.Stop();
		}

		CDTimerClass<SystemTimerClass> static_timer;

		/*
		 * A storm graded on the GPU (V6) never tinted the drawers, so there is nothing to undo:
		 * the grade eases out on its own, without a stall or screen static.
		 */
		bool const untint = !_IonTintOnGpu;
		_IonTintOnGpu = false;

		for (i = 0; i < TileDrawers.Count() && untint; i++) {
			TileDrawers[i]->Apply_Tint(-1, -1, -1, false);
			if (static_timer == 0) {
				Do_Screen_Static(static_frame++);
				if (static_frame >= 30) {
					static_frame = 0;
				}
				static_timer = STATIC_DELAY;
			}
		}

		for (i = 0; i < ColorSchemes.Count() && untint; i++) {
			ColorSchemes[i]->Converter->Apply_Tint(-1, -1, -1, false);
			if (static_timer == 0) {
				Do_Screen_Static(static_frame++);
				if (static_frame >= 30) {
					static_frame = 0;
				}
				static_timer = STATIC_DELAY;
			}
		}

		/*
		 * Object converters minted during the storm were constructed with the ion tint
		 * (LightConvertClass checks Is_Ion_Storm_Active in its constructor) and are cached per
		 * cell tint. Buildings never leave their cell's tint key, so without this they kept
		 * the storm lighting forever. Return every cached converter to its normal tint.
		 */
		if (untint) {
			ColorScheme::Retint_Object_Converters(-1, -1, -1, false);
		}

		Map.Update_Cell_Colors();
		_BakedAmbient = -1;		// The cells were relit: the grade re-reads the baked values.
		if (storm_music == ThemePlan::ION_END_STOP_AND_RESUME && PlayerPtr != NULL) {
			Theme.Resume_From_Ion_Storm(PreviousTheme);
		} else {
			Theme.Clear_Ion_Storm_Resume();
		}
		PreviousTheme = THEME_PICK_ANOTHER;

		/*
		 * Outside the campaign the Definitive rules announce the all-clear, which the original never
		 * did. Clear_Scenario ends a storm after PlayerPtr is cleared, so a match torn down mid-storm
		 * says nothing.
		 */
		if (PlayerPtr != NULL && !ScenarioInit && RuleGate::Ion_Storm_Rules()) {
			Speak(VOX_ION_STORM_CLEAR);
			Session.Messages.Add_Message(NULL, 0, "Ion Storm abating: aircraft and radar restored.", GREEN, TextPrintType(TPF_FULLSHADOW|TPF_LED|TPF_8POINT), TICKS_PER_SECOND * 10);
		}
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	}
}


/// <summary>
/// Determines if an ion storm is currently raging.
/// </summary>
/// <returns>bool; Is an ion storm in progress?</returns>
bool IonStormClass::Is_Ion_Storm_Active(void)
{
	return(IsActive);
}


static unsigned char const STORM_CPU_BOLT_INNER[3] = {240, 240, 255};			// Classic view bolt colours, ordinary storm ...
static unsigned char const STORM_CPU_BOLT_OUTER[3] = {230, 230, 240};
static unsigned char const STORM_CPU_BOLT_TIBERIUM_INNER[3] = {225, 255, 232};	// ... and a gameplay ion storm.
static unsigned char const STORM_CPU_BOLT_TIBERIUM_OUTER[3] = {120, 225, 150};


/// <summary>
/// Strikes the specified cell with a bolt of lightning.
/// This routine handles the whole spectacle -- the thunderclap, the explosion animation,
/// the combat lighting flash, and the damage inflicted on whatever was unlucky enough to
/// be standing there. Debris is thrown up if something was destroyed or the terrain was
/// altered, and a jagged laser trail is drawn from the strike point up into the sky.
/// </summary>
void IonStormClass::Lightning_Bolt(Cell cell)
{
	int i;

	CellClass * cellptr = &Map[cell];
	int cell_height = cellptr->Height;
	int bheight = (cellptr->IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
	Coord coord(cell, bheight);
	coord.Z += LEVEL_LEPTON_H * cell_height;
	if (coord != COORD_NONE) {
		Sound_Effect(Rule->LightningSound, coord, WORLD_EXPLOSION);
		Ambience::Lightning_At(coord);
		int damage = Rule->LightningDamage;
		if (AnimTypeClass const * anim = Combat_Anim(damage, Rule->IonStormWarhead, cellptr->Land_Type(), coord)) {
			new AnimClass(anim, coord, 0, 1, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER|SHAPE_ZGRAD), Get_Explosion_Z(coord));
		}

		bool debris = false;
		BuildingClass * building = cellptr->Cell_Building();
		TechnoClass * techno = cellptr->Cell_Techno();

		if (building == NULL && techno == NULL) {
			switch (cellptr->Land_Type()) {
				case LAND_ROAD:
				case LAND_ROCK:
				case LAND_WALL:
				case LAND_WEEDS:
					debris = true;
					break;
			}
		}

		Combat_Lighting(coord, damage, Rule->IonStormWarhead);
		Explosion_Damage(coord, damage, NULL, Rule->IonStormWarhead);
		Weather_Flash(820);
		_FlashStrike = coord;		// Render-only: centres the GPU flash on the strike.
		_FlashHasStrike = true;
		_FlashIsClose = true;

		if (building != cellptr->Cell_Building() || techno != cellptr->Cell_Techno() || cellptr->Height != cell_height || debris == true) {
			int count = Random_Pick(2, 6);
			for (i = 0; i < count && Rule->MetallicDebris.Count() > 0; i++) {
				//new AnimClass(Rule->MetallicDebris.Random_Pick(Scen->RandomNumber), coord);
				new AnimClass(Rule->MetallicDebris[Random_Pick(0, Rule->MetallicDebris.Count()-1)], coord);
			}
		}

		Coord crd = coord;
		Coord const strike = coord;
		bool const gpu_bolt = ShaderFX::Replaces_Laser_Waves();		// Render state: only picks the look and the CPU glows.
		// The classic view draws a gameplay ion storm's bolts Tiberium green (ion.h StormKindType); the GPU bolt takes its colour from the storm palette as it draws.
		bool const charged = IsActive && !gpu_bolt;
		unsigned char const * const in = charged ? STORM_CPU_BOLT_TIBERIUM_INNER : STORM_CPU_BOLT_INNER;
		unsigned char const * const out = charged ? STORM_CPU_BOLT_TIBERIUM_OUTER : STORM_CPU_BOLT_OUTER;
		RGBClass const inner(in[0], in[1], in[2]);
		RGBClass const outer(out[0], out[1], out[2]);
		while (crd.Z < 200 * LEVEL_LEPTON_H) {
			crd.X += Random_Pick(-128, 128);
			crd.Y += Random_Pick(-128, 128);
			crd.Z += Random_Pick(0, 3 * LEVEL_LEPTON_H);
			LaserDrawClass * segment = new LaserDrawClass(coord, crd, 0, true, inner, outer, RGBClass(0, 0, 0), 10, true, false, 1, 0, !gpu_bolt);
			if (gpu_bolt) {
				segment->FxStyle = LaserDrawClass::FX_ION_LIGHTNING;	// Render-only (shaderfx.h).
				segment->FxAnchor = strike;
			}
			coord = crd;
		}
	}
}


static void Sim_Surface_Update(void);


/// <summary>
/// Handles the per frame logic of the ion storm.
/// While a storm rages this routine expires it when its duration runs out and
/// occasionally calls down a lightning bolt, favoring objects that carry a lightning
/// rod. While no storm rages it counts down any pending deferment, warning the player
/// as the storm approaches and starting it when the wait is over.
/// </summary>
void IonStormClass::AI(void)
{
	Weather_AI();
	Sim_Surface_Update();
	BadlandsFlood::Advance_Tick();

	if (Is_Ion_Storm_Active()) {
		if (Duration != -1 && StartFrame + Duration < Frame) {
			Ion_Storm_End();
			return;
		}

		if (Random_Pick(0, 1000) < Rule->LightningFrequency) {
			Cell cell(-1, -1);
			if (!Percent_Chance(Rule->LightningRandomness)) {
				int chance = -1;
				DynamicVectorClass<TechnoClass *> targets;
				for (int i = 0; i < Technos.Count(); i++) {
					TechnoClass * techno = Technos[i];

					if (!techno->IsActive) continue;
					if (techno->RTTI == RTTI_AIRCRAFT) continue;

					chance = 2;

					if (((TechnoTypeClass const *)techno->Class_Of())->IsLightningRod) {
						switch ((RTTIType)techno->RTTI) {
							case RTTI_BUILDING:
								if (((BuildingClass *)techno)->IsOn) {
									chance = 42;
								}
								break;

							case RTTI_UNIT:
							case RTTI_INFANTRY:
								if (((FootClass *)techno)->Locomotion->Is_Powered()) {
									chance = 12;
								}
								break;
						}
					}

					if ((!techno->Is_Foot() || ((FootClass *)techno)->Team == NULL || !((FootClass *)techno)->Team->Class->IsIonImmune || ((TechnoTypeClass const *)techno->Class_Of())->IsLightningRod) &&
						chance != -1 && Percent_Chance(chance)) {
						targets.Add(techno);
					}
				}

				if (targets.Count()) {
					cell = targets[Random_Pick(0, targets.Count() - 1)]->Center_Coord().As_Cell();
				}
			} else {
				while (!Map.In_Radar(cell)) {
					cell = Cell(Random_Pick(0, Map.MapRect.Width), Random_Pick(0, Map.MapRect.Height));
				}
			}

			if (cell != Cell(-1, -1)) {
				Lightning_Bolt(Wildlife::Rod_Cell(cell));
			}
		}
	} else {
		if (Deferment != 0) {
			Deferment--;
			if (Deferment == 0) {
				Ion_Storm_Begin(Duration, 0);
			} else {
				if (Deferment % (TICKS_PER_SECOND * 15) == 0) {
					Speak(VOX_ION_STORM_APPROACHING);
					Session.Messages.Add_Message(NULL, 0, Fetch_String(TXT_ION_STORM_APPROACHING), GREEN, TextPrintType(TPF_FULLSHADOW|TPF_LED|TPF_8POINT), TICKS_PER_SECOND * 10);
				}
			}
		}
	}
}


/// <summary>
/// Re-applies the visible effects of an ion storm.
/// This routine is used to put the world back into the state a raging storm leaves it
/// in -- the ambient light dimmed, and every tile drawer and color scheme tinted. The save
/// game loader calls this after restoring a scenario that was saved while a storm was in
/// progress. Each locomotor was saved with its power on or off, and shutting one down again
/// would shove it and take its destination.
/// </summary>
/// <param name="do_static">Should the screen static be shown while the tinting proceeds?</param>
void IonStormClass::Apply_Secondary_Effect(bool do_static)
{
	int i;
	static int static_frame = 0;

	if (Is_Ion_Storm_Active()) {
		Scen->DesiredAmbientLight = Scen->IonAmbientLight;
		PlayerPtr->RecalcRadar = true;

		CDTimerClass<SystemTimerClass> static_timer;

		int red = NORMAL_LIGHT * Scen->IonRedTint / 100;
		int green = NORMAL_LIGHT * Scen->IonGreenTint / 100;
		int blue = NORMAL_LIGHT * Scen->IonBlueTint / 100;

		_IonTintOnGpu = Ion_Grade_Possible();	// V6: graded on the GPU, the drawers stay untinted.

		for (i = 0; i < TileDrawers.Count() && !_IonTintOnGpu; i++) {
			TileDrawers[i]->Apply_Tint(red, green, blue, true);
			if (do_static) {
				if (static_timer == 0) {
					Do_Screen_Static(static_frame++);
					if (static_frame >= 30) {
						static_frame = 0;
					}
					static_timer = STATIC_DELAY;
				}
			}
		}

		for (i = 0; i < ColorSchemes.Count() && !_IonTintOnGpu; i++) {
			ColorScheme * scheme = ColorSchemes[i];
			if (scheme->IntensityLevels > 1) {
				scheme->Converter->Apply_Tint(red, green, blue, true);
				if (do_static) {
					if (static_timer == 0) {
						Do_Screen_Static(static_frame++);
						if (static_frame >= 30) {
							static_frame = 0;
						}
						static_timer = STATIC_DELAY;
					}
				}
			}
		}

		if (!_IonTintOnGpu) {
			ColorScheme::Retint_Object_Converters(red, green, blue, true);
		}

		Map.Update_Cell_Colors();
		_BakedAmbient = -1;
	}
}


/// <summary>
/// Render-only: is the storm tint applied through the drawers (CPU path) rather than as a GPU
/// grade? LightConvertClass asks this when a converter is made during a storm.
/// </summary>
bool IonStormClass::Ion_Tint_In_Drawers(void)
{
	return IsActive && !_IonTintOnGpu;
}

static void Dust_Reset(void);	// Section 9 dust interaction pools (defined with them below).

static int _SimSurfFrame = -1;
static unsigned _SimSurfSeed = 0;
static int _SimSurfKey = -1;
static int _SimSurfWet = 0;
static int _SimSurfSnow = 0;


/// <summary>
/// Resets the weather director for a new scenario. The [Weather] section, read afterwards,
/// may override the defaults. Of what is set here only the [Weather] options are saved
/// (Weather_Config_Write); the rest is derived.
/// </summary>
void IonStormClass::Weather_Init(void)
{
	_SimSurfFrame = -1;
	_SimSurfWet = 0;
	_SimSurfSnow = 0;
	_WeatherOverride = WOVR_AUTO;
	_WeatherOverrideIntensity = 60;
	_WeatherCycleModel = WEATHER_CYCLE_MODEL_NEW;
	_StartWeatherOverride = WeatherCycle::START_AUTO;
	_PendingTreeStrikeCoord = COORD_NONE;
	_PendingTreeStrikeFrame = -1;
	_FlashIsClose = false;
	_DayNightEnabled = true;
	_DayLengthFrames = 45 * TICKS_PER_MINUTE;
	_StartHour = -1;
	_DaylightModel = DAYLIGHT_MODEL_NEW;
	_MoodStartU = -1;
	_ScriptFrame = _ScriptU = _ScriptRef = -1;
	_AnchorU = -1;
	_LunarLogged = -1;
	_AuthoredTint[0] = _AuthoredTint[1] = _AuthoredTint[2] = 100;
	_AuthoredAmbient = 100;
	_WindStormMode = WINDSTORM_AUTO;
	_BirdsOverride = static_cast<int>(BirdMath::MODE_AUTO);
	_AtmoEnvRequest = -1;
	_AtmoBiome = -1;
	_AtmoPinKind = Atmosphere::KIND_NONE;
	_AtmoPinLevel = 0.6f;
	_CrowdsOverride = static_cast<int>(CrowdMath::MODE_AUTO);
	_AtmoEpoch++;

	_Systems.clear();
	_SystemsSeed = 0;
	_SystemsTheater = -2;
	_DirectorPrimed = false;
	_TintAppliedR = _TintAppliedG = _TintAppliedB = 0;

	CurrentWeather = WEATHER_NONE;
	WeatherIntensity = 0;
	CloudLevel = 0;
	PrecipLevel = 0;
	IonLevel = 0;
	DustLevel = 0;
	DaylightLevel = 1024;
	FlashPeak = 0;

	for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) {
		_WeatherParticles[i].Live = false;
	}
	for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) {
		_WeatherSplashes[i].Active = false;
	}
	_WeatherDepthValid = false;
	_WeatherDepthBucket = 0xFFFFFFFFu;
	_WeatherRenderLastTime = 0;
	Spore_Reset();
	Dust_Reset();
	Atmo_Reset();

	// Render-only grade state (V7/V9). _IonTintOnGpu is left alone: Weather_Post_Load runs this
	// after a load, possibly after Apply_Secondary_Effect chose the storm's mode (reset in Init).
	_BakedAmbient = -1;
	_GradeAmbient = -1.0f;
	_GlideAmbient = DayGlide::Glide();
	for (DayGlide::Glide & glide : _GlideTint) {
		glide = DayGlide::Glide();
	}
	_GradeIon = 0.0f;
	_GradeWet = 0.0f;
	_GradeLastGameTime = -1.0;
	_SurfFrame = -1;	// Weather on surfaces: rebuilt from the schedule on the next frame drawn.

	LightSourceClass::Set_Weather_State(WEATHER_ILLUM_CLEAR);
	LightSourceClass::Set_Dynamic_Weather_Active(false);
}


/// <summary>
/// Reads the optional [Weather] section of a scenario. Weather is a global, theater-driven
/// factor by default; a map may pin it:
///   Type=Auto (default) | None | Clear | Rain | Snow | IonStorm | Spores | DustStorm | Blizzard | Fog
///   Intensity=0..100   precipitation / storm strength for Type=Rain/Snow/DustStorm/Blizzard (default 60)
///   DayNight=yes|no    day-night cycle (default yes)
///   DayLength=minutes  game minutes per full day (default 45)
///   StartHour=0..23    time of day at frame 0 (default: from the map's own lighting, see Weather_Classify_Mood)
///   WindStorms=Auto | Yes | Always | No   light wind storm look (default Auto; see Render_Wind_Storm)
///   Environment=Auto | Tundra | Taiga | Temperate | Desert | Mutated | PacificNW   which environment's atmosphere (default: the map's [RandomMap] Biome, else Mutated when its terrain is mutated (mutatedmap.h), else its theatre)
///   Atmosphere=Auto | a kind name from atmosphere.h (Ground mist, Dust devil, ...)   pins one atmosphere event for the whole mission
///   AtmosphereLevel=0..100   level of the pinned event (default 60)
/// </summary>
void IonStormClass::Weather_Read_Scenario_INI(CCINIClass const & ini)
{
	char const * const WEATHER = "Weather";
	char type_buf[32];
	_WeatherOverride = WOVR_AUTO;
	if (ini.Get_String(WEATHER, "Type", "Auto", type_buf, sizeof(type_buf)) > 0) {
		if (strcmpi(type_buf, "Rain") == 0) {
			_WeatherOverride = WOVR_RAIN;
		} else if (strcmpi(type_buf, "Snow") == 0) {
			_WeatherOverride = WOVR_SNOW;
		} else if (strcmpi(type_buf, "Spores") == 0 || strcmpi(type_buf, "TiberiumSpore") == 0) {
			_WeatherOverride = WOVR_SPORES;
		} else if (strcmpi(type_buf, "IonStorm") == 0) {
			_WeatherOverride = WOVR_ION;
		} else if (strcmpi(type_buf, "Dust") == 0 || strcmpi(type_buf, "DustStorm") == 0) {
			_WeatherOverride = WOVR_DUST;
		} else if (strcmpi(type_buf, "Blizzard") == 0) {
			_WeatherOverride = WOVR_BLIZZARD;
		} else if (strcmpi(type_buf, "None") == 0 || strcmpi(type_buf, "Clear") == 0) {
			_WeatherOverride = WOVR_NONE;
		} else if (strcmpi(type_buf, "Fog") == 0) {
			_WeatherOverride = WOVR_FOG;
		}
	}

	_WeatherOverrideIntensity = std::clamp(ini.Get_Int(WEATHER, "Intensity", 60), 0, 100);
	char start_buf[32];
	_StartWeatherOverride = WeatherCycle::START_AUTO;
	if (ini.Get_String(WEATHER, "StartWeather", "Auto", start_buf, sizeof(start_buf)) > 0) {
		_StartWeatherOverride = WeatherCycle::Start_Override_From_Name(start_buf);
	}
	_WeatherCycleModel = WEATHER_CYCLE_MODEL_NEW;
	_AuthoredTint[0] = (int)(100.0 * ini.Get_Float("Lighting", "Red", 1.0));
	_AuthoredTint[1] = (int)(100.0 * ini.Get_Float("Lighting", "Green", 1.0));
	_AuthoredTint[2] = (int)(100.0 * ini.Get_Float("Lighting", "Blue", 1.0));
	_AuthoredAmbient = (int)(100.0 * ini.Get_Float("Lighting", "Ambient", 1.0));
	_DayNightEnabled = ini.Get_Bool(WEATHER, "DayNight", true);
	_DayLengthFrames = std::clamp(ini.Get_Int(WEATHER, "DayLength", 45), 4, 240) * TICKS_PER_MINUTE;
	_StartHour = ini.Get_Int(WEATHER, "StartHour", -1);
	if (_StartHour > 23) {
		_StartHour = -1;
	}
	_DaylightModel = DAYLIGHT_MODEL_NEW;
	_MoodStartU = -1;
	_ScriptFrame = _ScriptU = _ScriptRef = -1;
	_AnchorU = -1;

	_WindStormMode = WINDSTORM_AUTO;
	char wind_buf[16];
	if (ini.Get_String(WEATHER, "WindStorms", "Auto", wind_buf, sizeof(wind_buf)) > 0) {
		if (strcmpi(wind_buf, "No") == 0 || strcmpi(wind_buf, "Off") == 0 || strcmpi(wind_buf, "None") == 0) {
			_WindStormMode = WINDSTORM_NO;
		} else if (strcmpi(wind_buf, "Yes") == 0 || strcmpi(wind_buf, "On") == 0 || strcmpi(wind_buf, "Often") == 0) {
			_WindStormMode = WINDSTORM_YES;
		} else if (strcmpi(wind_buf, "Always") == 0) {
			_WindStormMode = WINDSTORM_ALWAYS;
		}
	}

	// The environment atmosphere: a map may name its environment and pin one event.
	_AtmoEnvRequest = -1;
	char env_buf[24];
	if (ini.Get_String(WEATHER, "Environment", "Auto", env_buf, sizeof(env_buf)) > 0) {
		Atmosphere::Env const env = Atmosphere::Env_From_Name(env_buf, static_cast<Atmosphere::Env>(-1));
		_AtmoEnvRequest = static_cast<int>(env);
	}
	_AtmoBiome = ini.Get_Int("RandomMap", "Biome", -1);
	_AtmoPinKind = Atmosphere::KIND_NONE;
	char atmo_buf[32];
	if (ini.Get_String(WEATHER, "Atmosphere", "Auto", atmo_buf, sizeof(atmo_buf)) > 0) {
		_AtmoPinKind = Atmosphere::Kind_From_Name(atmo_buf);
	}
	_AtmoPinLevel = static_cast<float>(std::clamp(ini.Get_Int(WEATHER, "AtmosphereLevel", 60), 0, 100)) / 100.0f;
	_BirdsOverride = static_cast<int>(BirdMath::MODE_AUTO);
	char birds_buf[16];
	if (ini.Get_String(WEATHER, "Birds", "Auto", birds_buf, sizeof(birds_buf)) > 0) {
		_BirdsOverride = static_cast<int>(BirdMath::Mode_From_Name(birds_buf));
	}
	_CrowdsOverride = static_cast<int>(CrowdMath::MODE_AUTO);
	char crowds_buf[16];
	if (ini.Get_String(WEATHER, "Crowds", "", crowds_buf, sizeof(crowds_buf)) > 0
		|| ini.Get_String("Basic", "Crowds", "", crowds_buf, sizeof(crowds_buf)) > 0) {
		_CrowdsOverride = static_cast<int>(CrowdMath::Mode_From_Name(crowds_buf));
	}
	_AtmoEpoch++;
	_Systems.clear();
}


/// <summary>
/// Bench only (SPAWN.INI [Benchmark] ShotWx<n>, viewdiag.cpp): forces the environment, a pinned
/// atmosphere event and its level (0..100), the hour of day and the atmosphere mode for the
/// frames that follow. A name of "Auto", a kind of "Keep", a level, hour or mode below 0 leaves
/// that part alone. Render-only; nothing here is reachable outside a -SPAWN benchmark launch.
/// </summary>
void IonStormClass::Bench_Set_Atmosphere(char const * env, char const * kind, int level, int hour, int mode)
{
	_AtmoBench = true;
	if (env != NULL && strcmpi(env, "Auto") != 0) {
		_AtmoEnvRequest = static_cast<int>(Atmosphere::Env_From_Name(env, static_cast<Atmosphere::Env>(-1)));
	}
	if (kind != NULL && strcmpi(kind, "Keep") != 0) {
		_AtmoPinKind = Atmosphere::Kind_From_Name(kind);
	}
	if (level >= 0) {
		_AtmoPinLevel = static_cast<float>(std::clamp(level, 0, 100)) / 100.0f;
	}
	if (hour >= 0) {
		_StartHour = std::clamp(hour, 0, 23);
	}
	if (mode >= 0) {
		_AtmoMode = std::clamp(mode, 0, 3);
	}
	_AtmoEpoch++;
}


/// <summary>
/// Bench only (SPAWN.INI [Benchmark] ShotWx<n>, viewdiag.cpp): forces tonight's moon phase (lunar.h) for the
/// frames that follow. Render-only; nothing here is reachable outside a -SPAWN benchmark launch.
/// </summary>
void IonStormClass::Bench_Set_Moon(int phase)
{
	_MoonBench = Lunar::Clamp(phase);
}


/// <summary>
/// Bench only (previewfilm.cpp): holds the day clock at an hour, so a long recording keeps its light. Below zero
/// the clock runs again.
/// </summary>
void IonStormClass::Bench_Hold_Hour(float hour)
{
	if (hour < 0.0f) {
		_BenchDayU = -1;
		return;
	}
	_BenchDayU = static_cast<int>(std::fmod(hour, 24.0f) * 65536.0f / 24.0f) & 0xFFFF;
	_DayNightEnabled = true;
}


/// <summary>
/// Sets a multiplayer match's special flags to the lobby's "Ion storms" choice
/// (GameOptionsType::IonStorms) as the scenario is read: under the Definitive rules outside the
/// campaign and the tour, On or Off, or the map file's [SpecialFlags] IonStorms when the lobby left
/// it (-1). Under every other ruleset and session the flags are left alone. The flags are saved with
/// the scenario, so a loaded game keeps the choice.
/// </summary>
void IonStormClass::Weather_Lobby_Ion_Storms(SpecialClass & special, CCINIClass const & ini)
{
	if (Weather_Ion_Suppressed()) {
		special.IsIonStorms = false;
		return;
	}
	if (RuleGate::Weather_Ion_Storms()) {
		int const choice = Session.Options.IonStorms;
		if (choice > 0) {
			special.IsIonStorms = true;
		} else {
			bool const authored_ion = ini.Get_Bool("SpecialFlags", "IonStorms", false);
			bool const mutated_biome = (_AtmoBiome == static_cast<int>(Atmosphere::ENV_MUTATED))
				|| (_AtmoEnvRequest == static_cast<int>(Atmosphere::ENV_MUTATED));
			special.IsIonStorms = authored_ion || mutated_biome;
		}
	}
}


int IonStormClass::Weather_Ion_Level(void)
{
	return((Weather_Regular_Storms() && !IsActive) ? 0 : IonLevel);
}


int IonStormClass::Weather_Storm_Level(void)
{
	return((Weather_Regular_Storms() && !IsActive) ? std::clamp(IonLevel, 0, 1024) : 0);
}


/*
 * [Weather] options read back from a save by Weather_Config_Read, applied by Weather_Post_Load.
 */
static int const WEATHER_CONFIG_COUNT = 20;
static int const WEATHER_CONFIG_COUNT_V19 = 19;	// Saves before persisting _CrowdsOverride.
static int const WEATHER_CONFIG_COUNT_V17 = 17;	// Saves before persisting _AtmoEnvRequest and _AtmoBiome.
static int const WEATHER_CONFIG_COUNT_V15 = 15;	// Saves before WeatherCycle v1 (model 0 legacy chain, auto start).
static int const WEATHER_CONFIG_COUNT_SCRIPT = 10;	// Saves before model 2 (no anchor hour, no map lighting).
static int const WEATHER_CONFIG_COUNT_HOURLY = 7;	// Saves before mission triggers could set the hour (no script frame, hour, reference).
static int const WEATHER_CONFIG_COUNT_OLD = 5;		// Saves before the hour table (no model, no mood start).
static bool _SavedConfigPending = false;
static int _SavedConfigCount = 0;
static int _SavedConfig[WEATHER_CONFIG_COUNT] = {};


/// <summary>
/// Writes the scenario's [Weather] options (type, intensity, day-night switch, day length,
/// start hour) and the light model with the clock start the map's lighting chose, to a save
/// stream as a count followed by that many ints.
/// </summary>
bool IonStormClass::Weather_Config_Write(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}
	int const values[1 + WEATHER_CONFIG_COUNT] = {
		WEATHER_CONFIG_COUNT,
		static_cast<int>(_WeatherOverride),
		_WeatherOverrideIntensity,
		_DayNightEnabled ? 1 : 0,
		_DayLengthFrames,
		_StartHour,
		_DaylightModel,
		_MoodStartU,
		_ScriptFrame,
		_ScriptU,
		_ScriptRef,
		_AnchorU,
		_AuthoredAmbient,
		_AuthoredTint[0],
		_AuthoredTint[1],
		_AuthoredTint[2],
		_WeatherCycleModel,
		_StartWeatherOverride,
		_AtmoEnvRequest,
		_AtmoBiome,
		_CrowdsOverride
	};
	ULONG written = 0;
	return(SUCCEEDED(stream->Write(values, sizeof(values), &written)) && written == sizeof(values));
}


/// <summary>
/// Reads the options Weather_Config_Write stored, for the next Weather_Post_Load to use in
/// place of the scenario file. A NULL or short stream (an older save) leaves nothing pending,
/// and Weather_Post_Load then reads the scenario file as before.
/// </summary>
bool IonStormClass::Weather_Config_Read(IStream * stream)
{
	_SavedConfigPending = false;
	if (stream == NULL) {
		return(false);
	}
	int count = 0;
	ULONG got = 0;
	if (FAILED(stream->Read(&count, sizeof(count), &got)) || got != sizeof(count) || count < WEATHER_CONFIG_COUNT_OLD) {
		return(false);
	}
	int const take = std::min(count, WEATHER_CONFIG_COUNT);
	int values[WEATHER_CONFIG_COUNT] = {};
	ULONG const bytes = static_cast<ULONG>(take * sizeof(int));
	if (FAILED(stream->Read(values, bytes, &got)) || got != bytes) {
		return(false);
	}
	for (int i = 0; i < WEATHER_CONFIG_COUNT; i++) {
		_SavedConfig[i] = values[i];
	}
	_SavedConfigCount = take;
	_SavedConfigPending = true;
	return(true);
}


/// <summary>
/// Restores the derived weather state after a save game load. The [Weather] options come from
/// the save when it carries them (the scenario file may have changed or gone since, and dust
/// storms cut sight, so they are simulation input), otherwise from the scenario file. The
/// day-night tint delta that was in force at the saved frame is recomputed so the director
/// can recover the authored scenario tint exactly.
/// </summary>
void IonStormClass::Weather_Post_Load(void)
{
	Weather_Init();

	if (Scen != NULL && Scen->ScenarioName[0] != '\0') {
		CCFileClass file(Scen->ScenarioName);
		if (file.Is_Available()) {
			CCINIClass ini;
			if (ini.Load(file, false)) {
				Weather_Read_Scenario_INI(ini);
			}
		}
	}

	// A save without the model was made before the hour table and keeps the older curve.
	_DaylightModel = 0;
	_MoodStartU = -1;
	if (_SavedConfigPending) {
		_SavedConfigPending = false;
		if (_SavedConfigCount >= WEATHER_CONFIG_COUNT_HOURLY) {
			_DaylightModel = std::clamp(_SavedConfig[5], 0, DAYLIGHT_MODEL_NEW);
			_MoodStartU = (_SavedConfig[6] >= 0 && _SavedConfig[6] <= 0xFFFF) ? _SavedConfig[6] : -1;
		}
		if (_SavedConfigCount >= WEATHER_CONFIG_COUNT_SCRIPT && _SavedConfig[7] >= 0 && _SavedConfig[8] >= 0 && _SavedConfig[8] <= 0xFFFF) {
			_ScriptFrame = _SavedConfig[7];
			_ScriptU = _SavedConfig[8];
			_ScriptRef = std::clamp(_SavedConfig[9], 0, 200);
		}
		if (_SavedConfigCount >= WEATHER_CONFIG_COUNT_V15) {
			_AnchorU = (_SavedConfig[10] >= 0 && _SavedConfig[10] <= 0xFFFF) ? _SavedConfig[10] : -1;
			_AuthoredAmbient = std::clamp(_SavedConfig[11], 0, 200);
			for (int k = 0; k < 3; k++) {
				_AuthoredTint[k] = std::clamp(_SavedConfig[12 + k], 0, 400);
			}
		} else if (_DaylightModel >= DAYLIGHT_MODEL_MAPLIGHT) {
			_DaylightModel = DAYLIGHT_MODEL_MAPLIGHT - 1;
		}
		if (_SavedConfigCount >= WEATHER_CONFIG_COUNT_V17) {
			_WeatherCycleModel = std::clamp(_SavedConfig[15], 0, WEATHER_CYCLE_MODEL_NEW);
			_StartWeatherOverride = std::clamp(_SavedConfig[16], static_cast<int>(WeatherCycle::START_AUTO), static_cast<int>(WeatherCycle::START_FOG));
		} else {
			_WeatherCycleModel = 0;
			_StartWeatherOverride = WeatherCycle::START_AUTO;
		}
		if (_SavedConfigCount >= WEATHER_CONFIG_COUNT_V19) {
			_AtmoEnvRequest = _SavedConfig[17];
			_AtmoBiome = _SavedConfig[18];
		}
		if (_SavedConfigCount >= WEATHER_CONFIG_COUNT) {
			_CrowdsOverride = std::clamp(_SavedConfig[19], static_cast<int>(CrowdMath::MODE_AUTO), static_cast<int>(CrowdMath::MODE_RICH));
		}
		_WeatherOverride = static_cast<WeatherOverrideType>(std::clamp(_SavedConfig[0], static_cast<int>(WOVR_AUTO), static_cast<int>(WOVR_FOG)));
		_WeatherOverrideIntensity = std::clamp(_SavedConfig[1], 0, 100);
		_DayNightEnabled = _SavedConfig[2] != 0;
		_DayLengthFrames = std::clamp(_SavedConfig[3], 4 * TICKS_PER_MINUTE, 240 * TICKS_PER_MINUTE);
		_StartHour = (_SavedConfig[4] >= 0 && _SavedConfig[4] <= 23) ? _SavedConfig[4] : -1;
		_Systems.clear();
	}

	if (Scen != NULL && _DaylightModel < 1) {
		int const step_frame = Frame - (std::max(Frame, 0) % WEATHER_STEP_FRAMES);
		Weather_Tint_Delta(Weather_Daylight_At(step_frame), Scen->AmbientLight, _TintAppliedR, _TintAppliedG, _TintAppliedB);
	}
	_DirectorPrimed = false;

	// The map is lit before the director runs again, and lamps that shine by night only go by the hour.
	if (Scen != NULL && Day_Night_Clock_Runs()) {
		DaylightLevel = Weather_Daylight_At(Frame);
	}
}


/// <summary>
/// The global weather director. Runs once per logic tick, from IonStormClass::AI.
/// </summary>
/// <param name="held">No tick runs: only what the weather and the light look like, and nothing that belongs to the battle.</param>
void IonStormClass::Weather_AI(bool held)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return;
	}

	unsigned const seed = Weather_Seed();
	bool const snow = Weather_Is_Snow_Theater();

	// The debug log names tonight's moon once a night where it scales the night accuracy penalty (model 3).
	if (Weather_Lunar_Accuracy()) {
		int const moon = Weather_Lunar_Phase(Frame);
		if (moon != _LunarLogged) {
			_LunarLogged = moon;
			DebugString("Weather: moon %s on frame %d, night accuracy penalty %d permille of the quarter moon's (light model %d)\n",
				Lunar::Name(moon), (int)Frame, Lunar::Night_Accuracy_Permille(moon), _DaylightModel);
		}
	}

	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_index = -1;
	Weather_Evaluate(Frame, seed, cloud, precip, ion, dust, sys_index);

	/*
	 * A scripted (or director-started) gameplay ion storm always wins over the schedule.
	 */
	bool const storm_active = Is_Ion_Storm_Active();
	if (storm_active) {
		cloud = 1024;
		precip = std::max(precip, WEATHER_ION_RAIN);
		ion = 1024;
	}
	if (snow && !RuleGate::Weather_Ion_Storms()) {
		ion = 0;		// On snow maps the storm channel is a blizzard, not a dust storm.
	}
	if (storm_active) {
		dust = 0;
	}

	CloudLevel = cloud;
	PrecipLevel = precip;
	IonLevel = ion;
	DustLevel = dust;
	WeatherIntensity = (std::max(precip, dust) * 100) / 1024;

	// A regular storm (Weather_Regular_Storms) is rain for the sound and light states, whatever its look.
	if (ion > 200 && (storm_active || !Weather_Regular_Storms())) {
		CurrentWeather = WEATHER_ION_STORM;
	} else if (dust > 300 && (snow || dust >= precip)) {
		CurrentWeather = snow ? WEATHER_BLIZZARD : WEATHER_DUST_STORM;
	} else if (precip > 40) {
		CurrentWeather = snow ? WEATHER_SNOW : WEATHER_RAIN;
	} else if (!snow && _WeatherOverride == WOVR_SPORES) {
		CurrentWeather = WEATHER_TIBERIUM_SPORE;
	} else {
		CurrentWeather = WEATHER_NONE;
	}

	switch (CurrentWeather) {
		case WEATHER_ION_STORM: LightSourceClass::Set_Weather_State(WEATHER_ILLUM_ION_STORM); break;
		case WEATHER_DUST_STORM: LightSourceClass::Set_Weather_State(WEATHER_ILLUM_DUST_STORM); break;
		case WEATHER_BLIZZARD:   LightSourceClass::Set_Weather_State(WEATHER_ILLUM_BLIZZARD); break;
		case WEATHER_RAIN:      LightSourceClass::Set_Weather_State(WEATHER_ILLUM_RAIN); break;
		case WEATHER_SNOW:      LightSourceClass::Set_Weather_State(WEATHER_ILLUM_SNOW); break;
		case WEATHER_TIBERIUM_SPORE: LightSourceClass::Set_Weather_State(WEATHER_ILLUM_TIBERIUM_SPORE); break;
		default:
			LightSourceClass::Set_Weather_State(cloud > 300 ? WEATHER_ILLUM_OVERCAST : WEATHER_ILLUM_CLEAR);
			break;
	}

	/*
	 * Gameplay ion storms (aircraft grounded, radar down, lightning strikes) are raised by the
	 * director for every ion system of a match whose [SpecialFlags] IonStorms is set: under the
	 * Definitive rules outside the campaign and the tour the lobby's "Ion storms" sets it, otherwise
	 * the map does, and snow maps are left out (Weather_Cycle_Ion_Is_Real).
	 * The decision is made on the exact first frame of the system, from sim state only, so every
	 * peer makes it identically.
	 */
	if (!held && sys_index >= 0 && Weather_Cycle_Ion_Is_Real(snow)) {
		WeatherSystemRec const & sys = _Systems[sys_index];
		if (sys.Type == WSYS_ION && Frame == sys.Start && !storm_active && Deferment == 0) {
			int const warning = (Rule != NULL) ? static_cast<int>(TICKS_PER_SECOND * Rule->LightningDeferment) : 0;
			int const warn = std::clamp(warning, 0, sys.Length / 2);
			int const duration = std::max(sys.Length - warn, 30 * TICKS_PER_SECOND);
			DebugString("Weather: ion storm warned at frame %d, breaks in %d frames, lasts %d frames\n", (int)Frame, warn, duration);
			Ion_Storm_Begin(duration, warn);
		}
	}

	/*
	 * Thunderstorm and ion lightning flashes. Purely cosmetic (a render-only screen flash and
	 * a thunder sound), but scheduled from Frame so it costs nothing to keep deterministic.
	 * On snow maps only an ion storm flashes, and ion is 0 there unless Weather_Ion_Storms.
	 * Weather_Render turns some of them into harmless ground strikes (Weather_Harmless_Strike).
	 */
	if (!held && (!snow || ion > 0)) {
		int storminess = 0;
		if (!snow && precip > 700 && cloud > 900) {
			storminess = precip - 600;
		}
		storminess = std::max(storminess, ion);
		if (storminess > 0) {
			unsigned const window = static_cast<unsigned>(Frame / WEATHER_FLASH_WINDOW);
			unsigned const h = Weather_Hash(seed, window, 0xF1A5u);
			if (static_cast<int>(h % 1024) < (storminess * 55) / 100 &&
				static_cast<int>((h >> 10) % WEATHER_FLASH_WINDOW) == Frame % WEATHER_FLASH_WINDOW) {
				Weather_Flash(520 + static_cast<int>((h >> 20) % 400));
				Trigger_Lightning_Flash();
				// Definitive: occasional harmless thunderstorm lightning ignites a flammable tree (countered by rain).
				if (Rule != NULL && Rulesets::Is_Definitive() && Weather_Active() && Rule->DryLightningTreeFire && !snow && !storm_active
					&& (h % 5u) == 0u && Terrains.Count() > 0) {
					int const start_idx = static_cast<int>((h >> 4) % static_cast<unsigned>(Terrains.Count()));
					for (int step = 0; step < Terrains.Count(); ++step) {
						TerrainClass * tr = Terrains[(start_idx + step) % Terrains.Count()];
						if (tr != NULL && tr->IsActive && !tr->IsInLimbo && tr->Class != NULL
							&& tr->Class->IsFlammable && !tr->Class->IsWaterBased && !tr->Is_On_Fire()
							&& !tr->Class->IsTiberiumSpawn && !tr->Class->IsVeinhole) {
							if (tr->Catch_Fire()) {
								Coord const tcoord = tr->Center_Coord();
								ShaderFX::Tree_Lit(*tr, tcoord);
								_PendingTreeStrikeCoord = tcoord;
								_PendingTreeStrikeFrame = Frame;
							}
							break;
						}
					}
				}
			}
		} else if (Rule != NULL && Rulesets::Is_Definitive() && Weather_Active() && Rule->DryLightningTreeFire
			&& !snow && !storm_active && precip < 100 && dust < 300 && Terrains.Count() > 0) {
			// Rare dry lightning igniting a flammable tree during warm dry weather.
			int const dry_window = 15 * TICKS_PER_SECOND;
			unsigned const dwin = static_cast<unsigned>(Frame / dry_window);
			unsigned const dh = Weather_Hash(seed, dwin, 0x7EE1u);
			if ((dh % 6u) == 0u && static_cast<int>((dh >> 8) % static_cast<unsigned>(dry_window)) == (Frame % dry_window)) {
				int const start_idx = static_cast<int>((dh >> 16) % static_cast<unsigned>(Terrains.Count()));
				for (int step = 0; step < Terrains.Count(); ++step) {
					TerrainClass * tr = Terrains[(start_idx + step) % Terrains.Count()];
					if (tr != NULL && tr->IsActive && !tr->IsInLimbo && tr->Class != NULL
						&& tr->Class->IsFlammable && !tr->Class->IsWaterBased && !tr->Is_On_Fire()
						&& !tr->Class->IsTiberiumSpawn && !tr->Class->IsVeinhole) {
						if (tr->Catch_Fire()) {
							Coord const tcoord = tr->Center_Coord();
							ShaderFX::Tree_Lit(*tr, tcoord);
							_PendingTreeStrikeCoord = tcoord;
							_PendingTreeStrikeFrame = Frame;
							Weather_Flash(680);
							Trigger_Lightning_Flash();
						}
						break;
					}
				}
			}
		}
	}

	if (!Day_Night_Clock_Runs()) {
		return;
	}

	/*
	 * Keep the stock ambient stepper in Logic idle: the director owns Current/DesiredAmbientLight.
	 */
	Scen->AmbientChangeTimer = TICKS_PER_MINUTE;

	/*
	 * Hour table (concept-daylight-weather.md section 5): the clock and the weather replace the
	 * map's ambient and tint, the map's own lighting having chosen the clock's start; a storm takes
	 * the hour's light with the ion modifier, not the map's IonAmbient. Older saves and
	 * [Weather] DayNight=no keep the map's lighting with the weather (and older curve) on top.
	 */
	bool const hourly = Weather_Hourly();
	int const base = (storm_active && !hourly) ? Scen->IonAmbientLight : Scen->AmbientLight;
	bool const first = !_DirectorPrimed;
	if (first) {
		_TintBaseR = Scen->RedTint - _TintAppliedR;
		_TintBaseG = Scen->GreenTint - _TintAppliedG;
		_TintBaseB = Scen->BlueTint - _TintAppliedB;
		if (hourly && _MoodStartU < 0) {
			_MoodStartU = (_DaylightModel >= DAYLIGHT_MODEL_MAPLIGHT) ? Weather_Mood_Start_U() : Weather_Classify_Mood(Scen->AmbientLight, _TintBaseR, _TintBaseG, _TintBaseB);
		}
		if (hourly) {
			int const u = Weather_Day_U(Frame);
			DebugString("Weather: clock at %02d:%02d on frame %d, model %d, map light %d at %d/%d/%d%s\n", (u * 24) / 65536, ((u * 1440) / 65536) % 60, (int)Frame,
				_DaylightModel, _AuthoredAmbient, _AuthoredTint[0], _AuthoredTint[1], _AuthoredTint[2], Weather_Keeps_Map_Light() ? " (kept)" : "");
		}
		_DirectorPrimed = true;
	}

	DaylightLevel = Weather_Daylight_At(Frame);

	if (held && Frame > 0) {
		return;		// The light stands as it was saved, and its next step belongs to the tick.
	}
	if (!first && (Frame % WEATHER_STEP_FRAMES) != 0) {
		return;
	}
	// The hour table's ambient and tint are saved as they stand, so a loaded game waits for the next
	// step exactly as one that never stopped.
	if (hourly && first && Frame >= WEATHER_STEP_FRAMES && (Frame % WEATHER_STEP_FRAMES) != 0) {
		return;
	}

	/*
	 * Relight step (every WEATHER_STEP_FRAMES, integer only). The tint delta is evaluated at the
	 * step frame itself and quantised to 3 points, which keeps it a pure function of Frame (see
	 * Weather_Post_Load). Ambient walks toward its target by at most 4 units per step, so the
	 * change per relight is too small to see while a transition still only costs one tile-cache
	 * rebuild per step.
	 */
	int const step_frame = Frame - (std::max(Frame, 0) % WEATHER_STEP_FRAMES);
	int const step_daylight = Weather_Daylight_At(step_frame);
	bool tint_changed = false;
	int target = 0;
	if (hourly) {
		int const step_u = Weather_Day_U(step_frame);
		int tr, tg, tb;
		Weather_Hour_Tint(step_u, cloud, precip, Weather_Ion_Level(), dust, snow, tr, tg, tb);
		tint_changed = (tr != Scen->RedTint || tg != Scen->GreenTint || tb != Scen->BlueTint);
		if (tint_changed) {
			Scen->RedTint = tr;
			Scen->GreenTint = tg;
			Scen->BlueTint = tb;
		}
		target = Weather_Hour_Ambient(base, step_u, cloud, precip, Weather_Ion_Level(), dust, snow);
	} else {
		int dr, dg, db;
		Weather_Tint_Delta(step_daylight, Scen->AmbientLight, dr, dg, db);
		tint_changed = (dr != _TintAppliedR || dg != _TintAppliedG || db != _TintAppliedB);
		if (tint_changed) {
			_TintAppliedR = dr;
			_TintAppliedG = dg;
			_TintAppliedB = db;
			Scen->RedTint = std::max(1, _TintBaseR + dr);
			Scen->GreenTint = std::max(1, _TintBaseG + dg);
			Scen->BlueTint = std::max(1, _TintBaseB + db);
		}

		/*
		 * A gameplay ion storm already lights the world from the authored IonAmbientLight (and the
		 * stock palette tint), so only the day-night factor is applied on top of it.
		 */
		target = storm_active
			? Weather_Target_Ambient(base, step_daylight, 0, 0, 0, 0, snow)
			: Weather_Target_Ambient(base, step_daylight, cloud, precip, Weather_Ion_Level(), dust, snow);
	}
	int const current = Scen->CurrentAmbientLight;
	int next = current;
	if (first && Frame < WEATHER_STEP_FRAMES) {
		next = target;
	} else if (target != current) {
		int const diff = target - current;
		int const max_step = std::clamp(std::abs(diff) / 8, 1, 4);
		next = current + std::clamp(diff, -max_step, max_step);
	}

	bool const ambient_changed = (next != current);
	if (ambient_changed) {
		Scen->CurrentAmbientLight = next;
		Scen->IsAmbientLightChanged = true;
	}
	Scen->DesiredAmbientLight = Scen->CurrentAmbientLight;

	/*
	 * At most one map-wide lighting pass per step, and one tactical redraw with it. A tint
	 * change has to re-pick every cell's drawer; an ambient change only rescales brightness.
	 */
	if (tint_changed || ambient_changed) {
		/*
		 * Time the map-wide pass itself (not the tactical rebuild it flags, which shows in the
		 * BENCH tactical/shroud fields) for the BENCH relightms field: worst call per window.
		 */
		LARGE_INTEGER t0 = {};
		LARGE_INTEGER t1 = {};
		LARGE_INTEGER freq = {};
		QueryPerformanceCounter(&t0);
		if (tint_changed) {
			LightSourceClass::Relight_Map();
			_BakedAmbient = Scen->CurrentAmbientLight;	// Render-only: what the redrawn tile cache will show.
		} else {
			/*
			 * D2: the cells always take the new ambient (cell lighting is saved state), but while the
			 * GPU grade is drawn a one-unit (1%) ambient step does not rebuild the 4K tile cache: the
			 * grade carries it on the cached tiles, and the next step redraws. This halves the full
			 * rebuilds of a slow dusk or dawn. Tiles redrawn in between for other reasons show the
			 * new value, at most 1% apart from their neighbours. Render-only.
			 */
			Map.Update_Cell_Colors();
			bool const merge = Ion_Grade_Possible() && _BakedAmbient >= 0 && std::abs(Scen->CurrentAmbientLight - _BakedAmbient) <= 1;
			if (!merge) {
				Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
				_BakedAmbient = Scen->CurrentAmbientLight;
			}
		}
		QueryPerformanceCounter(&t1);
		QueryPerformanceFrequency(&freq);
		if (freq.QuadPart > 0) {
			int const us = static_cast<int>(((t1.QuadPart - t0.QuadPart) * 1000000LL) / freq.QuadPart);
			Weather_Perf_RelightMaxUs = std::max(Weather_Perf_RelightMaxUs, us);
		}
		Weather_Perf_Relights++;
	}
}


/// <summary>
/// Shows the weather and the light of this frame in the held map editor (liveplay.h). After a start or a load the
/// director has not worked them out before the first tick, and what the screen shows follows in game time.
/// </summary>
void IonStormClass::Weather_Show(void)
{
	Weather_AI(true);
	_GradeAmbient = -1.0f;
}


/// <summary>
/// Hands over the visible Tiberium cells that spores may rise from this frame, and the clock
/// the spores advance by. Called by the tactical view before Weather_Render.
/// </summary>
void IonStormClass::Weather_Set_Spore_Sources(Coord const * sources, uint8_t const * species, int count, int tiberium_cells, unsigned int time_ms, int total_view_cells)
{
	_SporeSourceCount = std::clamp(count, 0, MAX_SPORE_SOURCE_CELLS);
	for (int i = 0; i < _SporeSourceCount; i++) {
		_SporeSourceCells[i] = sources[i];
		_SporeSourceSpecies[i] = (species != NULL) ? species[i] : 0;
	}
	_SporeTiberiumCells = std::max(0, tiberium_cells);
	_SporeViewCells = (total_view_cells >= 0) ? std::max(_SporeTiberiumCells, total_view_cells) : _SporeTiberiumCells;
	_SporeTime = time_ms;
}


/// <summary>
/// Records a lightning flash for the render path (a brief screen brighten). Never relights
/// cells and never flags a tactical redraw.
/// </summary>
/// <param name="strength">Flash strength, 0..1024.</param>
void IonStormClass::Weather_Flash(int strength)
{
	FlashPeak = std::clamp(strength, 0, 1024);
	FlashSerial++;
	_FlashHasStrike = false;	// Lightning_Bolt sets the strike point after this call.
	_FlashIsClose = false;
	LightSourceClass::Trigger_Lightning_Flash(0.60f + 0.30f * (static_cast<float>(FlashPeak) / 1024.0f));
}


/// <summary>
/// Plays immediate thunder for close lightning strikes only; distant sky flashes rely on
/// ambience.cpp's distance-delayed Thunder_Roll. Audio only.
/// </summary>
void IonStormClass::Trigger_Lightning_Flash(void)
{
	if (!Weather_Flash_Is_Close()) {
		return;
	}
	bool const pick = (Weather_Hash(static_cast<unsigned>(Frame), 0x7B0u, 0) & 1) != 0;
	VocType thunder_voc = VocClass::From_Name(pick ? "Thunder1" : "Thunder2");
	if (thunder_voc == VOC_NONE && Rule != NULL) {
		thunder_voc = Rule->LightningSound;
	}
	if (thunder_voc != VOC_NONE) {
		Sound_Effect(thunder_voc);
	}
}


bool IonStormClass::Weather_Is_Active(void)
{
	return Scen != NULL && !ScenarioInit && !Scen->IsReadingScenario && Weather_Active();
}


bool IonStormClass::Weather_Flash_Is_Close(void)
{
	return _FlashIsClose;
}


int IonStormClass::Sim_Ion_Warning_Frames(void)
{
	return (!Is_Ion_Storm_Active() && Deferment > 0) ? Deferment : 0;
}


int IonStormClass::Sim_Blizzard_Level(void)
{
	return Weather_Is_Snow_Theater() ? Sim_Dust_Level() : 0;
}


static int _SimWindFrame = -1;
static unsigned _SimWindSeed = 0;
static int _SimWindKey = -1;
static int _SimWindValue = 0;

int IonStormClass::Sim_Wind_Speed(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario || !Weather_Active()) {
		return 180;
	}
	unsigned const seed = Weather_Seed();
	bool const snow = Weather_Is_Snow_Theater();
	bool const storm = IonStormClass::Is_Ion_Storm_Active();
	int const key = (Weather_Cycle_Ion_Is_Real(snow) ? (1 << 22) : 0) | (RuleGate::Weather_Ion_Storms() ? (1 << 21) : 0) | (_WeatherCycleModel << 18) | (static_cast<int>(_WeatherOverride) << 12) | (_StartWeatherOverride << 8) | (_WeatherOverrideIntensity << 2) | (snow ? 2 : 0) | (storm ? 1 : 0);
	if (_SimWindFrame == Frame && _SimWindSeed == seed && _SimWindKey == key) {
		return _SimWindValue;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_index = -1;
	Weather_Evaluate(Frame, seed, cloud, precip, ion, dust, sys_index);
	if (storm) {
		cloud = 1024;
		precip = std::max(precip, WEATHER_ION_RAIN);
		ion = 1024;
		dust = 0;
	}
	_SimWindFrame = Frame;
	_SimWindSeed = seed;
	_SimWindKey = key;
	_SimWindValue = WeatherCycle::Wind_Speed(Frame, seed, cloud, precip, dust, ion, snow, TICKS_PER_SECOND);
	return _SimWindValue;
}


/// <summary>
/// Steps the wetness and the snow cover of the ground. Each step rounds, so the value depends on when it was
/// stepped: IonStormClass::AI does it once a frame, and whoever asks only reads. The interface asks for speeds
/// too, on other frames on every machine.
/// </summary>
static void Sim_Surface_Update(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return;
	}
	unsigned const seed = Weather_Seed();
	bool const snow = Weather_Is_Snow_Theater();
	bool const storm = IonStormClass::Is_Ion_Storm_Active();
	int const key = (Weather_Cycle_Ion_Is_Real(snow) ? (1 << 22) : 0) | (RuleGate::Weather_Ion_Storms() ? (1 << 21) : 0) | (Weather_Active() ? (1 << 20) : 0) | (_WeatherCycleModel << 18) | (static_cast<int>(_WeatherOverride) << 12) | (_StartWeatherOverride << 8) | (_WeatherOverrideIntensity << 2) | (snow ? 2 : 0) | (storm ? 1 : 0);
	int const frame = std::max(static_cast<int>(Frame), 0);
	if (_SimSurfFrame == frame && _SimSurfSeed == seed && _SimSurfKey == key) {
		return;
	}
	int const up_tau = (snow ? 25 : 12) * TICKS_PER_SECOND;
	int const down_tau = (snow ? 120 : 90) * TICKS_PER_SECOND;
	if (_SimSurfFrame < 0 || frame < _SimSurfFrame || frame - _SimSurfFrame > TICKS_PER_SECOND * 10 || seed != _SimSurfSeed || key != _SimSurfKey) {
		_SimSurfWet = 0;
		_SimSurfSnow = 0;
		int const step = TICKS_PER_SECOND * 2;
		int const start = std::max(0, frame - TICKS_PER_SECOND * 360);
		for (int f = start; f < frame; f += step) {
			int cloud = 0, precip = 0, ion = 0, dust = 0, sys_index = -1;
			Weather_Evaluate(f, seed, cloud, precip, ion, dust, sys_index);
			if (storm && f == frame) {
				precip = std::max(precip, WEATHER_ION_RAIN);
				dust = 0;
			}
			int const dt = std::min(step, frame - f);
			if (snow) {
				int const tgt = std::clamp((std::max(precip, dust) * 1024) / 600, 0, 1024);
				_SimSurfSnow = WeatherSurface::Step_Level(_SimSurfSnow, tgt, dt, up_tau, down_tau);
			} else {
				int const tgt = std::clamp((precip * 1024) / 600, 0, 1024);
				_SimSurfWet = WeatherSurface::Step_Level(_SimSurfWet, tgt, dt, up_tau, down_tau);
			}
		}
		_SimSurfSeed = seed;
		_SimSurfKey = key;
	} else {
		int cloud = 0, precip = 0, ion = 0, dust = 0, sys_index = -1;
		Weather_Evaluate(frame, seed, cloud, precip, ion, dust, sys_index);
		if (storm) {
			precip = std::max(precip, WEATHER_ION_RAIN);
			dust = 0;
		}
		int const dt = frame - _SimSurfFrame;
		if (snow) {
			int const tgt = std::clamp((std::max(precip, dust) * 1024) / 600, 0, 1024);
			_SimSurfSnow = WeatherSurface::Step_Level(_SimSurfSnow, tgt, dt, up_tau, down_tau);
		} else {
			int const tgt = std::clamp((precip * 1024) / 600, 0, 1024);
			_SimSurfWet = WeatherSurface::Step_Level(_SimSurfWet, tgt, dt, up_tau, down_tau);
		}
	}
	_SimSurfFrame = frame;
}

int IonStormClass::Sim_Wetness(void)
{
	return _SimSurfWet;
}

int IonStormClass::Sim_Snow_Cover(void)
{
	return _SimSurfSnow;
}


std::function<void()> IonStormClass::Keep_Sim_Ground(void)
{
	return Keep_State(_SimSurfFrame, _SimSurfSeed, _SimSurfKey, _SimSurfWet, _SimSurfSnow, _GradeWet);
}


/// <summary>
/// A mission trigger has set the scenario's ambient light (TAction_SET_AMBIENT_LIGHT). Model 2 (new
/// games): the clock never moves; the trigger's ambient is the light of the hour the clock stands at,
/// and the other hours follow from it (maplight.h). Model 1 (older saves): the clock goes on from an hour of the mood that
/// lighting has (the hour it stands at when that is already the mood, otherwise the mood's start
/// hour), and the daylight reference becomes the one that lights that hour at the trigger's
/// ambient, so the director fades to it and the day follows from there. Simulation; does nothing
/// outside the hour table.
/// </summary>
void IonStormClass::Weather_Script_Lighting(int ambient)
{
	if (Scen == NULL || !Weather_Hourly()) {
		return;
	}
	int const frame = std::max(Frame, 0);
	int const now_u = Sim_Day_U_At(frame);

	// Model 2 and later: the clock runs on; the trigger's ambient becomes the light of the hour it stands at.
	if (_DaylightModel >= DAYLIGHT_MODEL_MAPLIGHT) {
		_AnchorU = now_u;
		DebugString("Weather: trigger ambient %d at %02d:%02d on frame %d; the clock runs on\n", ambient, (now_u * 24) / 65536, ((now_u * 1440) / 65536) % 60, frame);
		return;
	}
	int const mood = Weather_Classify_Mood(ambient, _AuthoredTint[0], _AuthoredTint[1], _AuthoredTint[2]);
	int const u = Weather_Mood_Class(now_u) == Weather_Mood_Class(mood) ? now_u : mood;

	int t = 0;
	int const i = Daylight_Row(u, t);
	int const light = std::max(Daylight_Lerp(DAYLIGHT_ROWS[i].Light, DAYLIGHT_ROWS[i + 1].Light, t), 1);
	_ScriptFrame = frame;
	_ScriptU = u;
	_ScriptRef = std::clamp((std::max(ambient, 0) * 1000 + light / 2) / light, 0, 200);
}


/// <summary>
/// Returns the current daylight level, 0 (night) .. 1024 (full day).
/// </summary>
int IonStormClass::Weather_Daylight(void)
{
	return DaylightLevel;
}


/// <summary>
/// Simulation darkness, 0 (full day) .. 1024 (full night), recomputed from Frame. It is the
/// same smoothstep daylight curve the director lights the map with, but evaluated directly
/// from Frame, the [Weather] options and the scenario name, so it never depends on whether
/// Weather_AI has run yet this tick or on anything render-side. Weather (clouds, rain, ion)
/// is deliberately not included: accuracy follows the clock only.
/// </summary>
int IonStormClass::Sim_Darkness(void)
{
	if (Scen == NULL || ScenarioInit || !Day_Night_Clock_Runs()) {
		return 0;
	}
	return 1024 - Sim_Daylight_At(Frame);
}


/// <summary>
/// Simulation: the darkness the night accuracy penalty uses (bullet.cpp Night_Aim_Offset). Sim_Darkness scaled
/// by tonight's moon (lunar.h Night_Penalty: x1.25 at a new moon, x1 at the quarters, x0.75 at a full moon), so
/// 0 .. 1280. Integer only and a pure function of Frame, the weather seed and the saved [Weather] options.
/// Games on light model 1 or 2 (older saves) and maps without the hourly clock get Sim_Darkness unchanged.
/// </summary>
int IonStormClass::Sim_Night_Penalty(void)
{
	int const dark = Sim_Darkness();
	if (dark <= 0 || !Weather_Lunar_Accuracy()) {
		return dark;
	}
	return Lunar::Night_Penalty(dark, Weather_Lunar_Phase(Frame));
}


/*
 * Sim weather evaluation cache: one deterministic integer evaluation per frame and input set
 * (includes _WeatherCycleModel, _StartWeatherOverride, biome, and session mode so memo keys never collide).
 */
static int _SimWeatherFrame = -1;
static unsigned _SimWeatherSeed = 0;
static uint64_t _SimWeatherKey = 0;
static int _SimWeatherCloud = 0;
static int _SimWeatherPrecip = 0;
static int _SimWeatherIon = 0;
static int _SimWeatherDust = 0;
static int _SimWeatherSysType = WSYS_CLEAR;


static uint64_t Sim_Weather_Key(bool snow, bool storm)
{
	uint64_t key = 0ull;
	key |= storm ? 1ull : 0ull;
	key |= snow ? (1ull << 1) : 0ull;
	key |= (static_cast<uint64_t>(std::clamp(_WeatherOverrideIntensity, 0, 255)) & 0xFFull) << 2;
	key |= (static_cast<uint64_t>(static_cast<int>(_WeatherOverride)) & 0x3Full) << 10;
	key |= Weather_Active() ? (1ull << 16) : 0ull;
	key |= RuleGate::Weather_Ion_Storms() ? (1ull << 17) : 0ull;
	key |= Weather_Cycle_Ion_Is_Real(snow) ? (1ull << 18) : 0ull;
	key |= (static_cast<uint64_t>(_WeatherCycleModel) & 0xFull) << 19;
	key |= (static_cast<uint64_t>(_StartWeatherOverride) & 0xFull) << 23;
	key |= (static_cast<uint64_t>(static_cast<int>(Atmo_Sim_Env())) & 0xFull) << 27;
	key |= (Session.Type != GAME_NORMAL) ? (1ull << 31) : 0ull;
	key |= Weather_Ion_Suppressed() ? (1ull << 32) : 0ull;
	return key;
}


static void Sim_Weather_Eval(bool snow, int & out_cloud, int & out_precip, int & out_ion, int & out_dust, int & out_sys_type)
{
	unsigned const seed = Weather_Seed();
	bool const storm = IonStormClass::Is_Ion_Storm_Active();
	uint64_t const key = Sim_Weather_Key(snow, storm);
	if (_SimWeatherFrame == Frame && _SimWeatherSeed == seed && _SimWeatherKey == key) {
		out_cloud = _SimWeatherCloud;
		out_precip = _SimWeatherPrecip;
		out_ion = _SimWeatherIon;
		out_dust = _SimWeatherDust;
		out_sys_type = _SimWeatherSysType;
		return;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_index = -1;
	Weather_Evaluate(Frame, seed, cloud, precip, ion, dust, sys_index);
	int sys_type = WSYS_CLEAR;
	if (storm) {
		cloud = 1024;
		precip = std::max(precip, WEATHER_ION_RAIN);
		ion = 1024;
		dust = 0;
		sys_type = WSYS_ION;
	} else if (!Weather_Active()) {
		sys_type = WSYS_CLEAR;
	} else {
		switch (_WeatherOverride) {
			case WOVR_NONE:
			case WOVR_SPORES:
			case WOVR_FOG:
				sys_type = WSYS_CLEAR;
				break;
			case WOVR_RAIN:
			case WOVR_SNOW:
				sys_type = (_WeatherOverrideIntensity >= 65) ? WSYS_HEAVY : WSYS_LIGHT;
				break;
			case WOVR_ION:
				sys_type = (Weather_Ion_Suppressed() || (Session.Type != GAME_NORMAL && !Weather_Cycle_Ion_Is_Real(snow))) ? WSYS_HEAVY : WSYS_ION;
				break;
			case WOVR_DUST:
			case WOVR_BLIZZARD:
				sys_type = WSYS_DUST;
				break;
			default:
				if (sys_index >= 0 && sys_index < static_cast<int>(_Systems.size())) {
					sys_type = Weather_Drawn_Type(_Systems[sys_index].Type, snow);
				}
				break;
		}
	}
	_SimWeatherFrame = Frame;
	_SimWeatherSeed = seed;
	_SimWeatherKey = key;
	_SimWeatherCloud = std::clamp(cloud, 0, 1024);
	_SimWeatherPrecip = std::clamp(precip, 0, 1024);
	_SimWeatherIon = std::clamp(ion, 0, 1024);
	_SimWeatherDust = std::clamp(dust, 0, 1024);
	_SimWeatherSysType = sys_type;
	out_cloud = _SimWeatherCloud;
	out_precip = _SimWeatherPrecip;
	out_ion = _SimWeatherIon;
	out_dust = _SimWeatherDust;
	out_sys_type = _SimWeatherSysType;
}


bool IonStormClass::Sim_Day_Phase(int & day_u, bool & running)
{
	if (Scen == NULL || ScenarioInit || !Day_Night_Clock_Runs()) {
		day_u = DAY_U(12, 0);
		running = false;
		return false;
	}
	running = _DayNightEnabled && _DayLengthFrames > 0;
	if (running) {
		day_u = Sim_Day_U_At(Frame);
	} else if (_StartHour >= 0) {
		day_u = (std::clamp(_StartHour, 0, 23) * 65536) / 24;
	} else {
		day_u = Weather_Mood_Start_U();
	}
	return true;
}


int IonStormClass::Sim_Hour_Minutes(void)
{
	int day_u = DAY_U(12, 0);
	bool running = false;
	if (!Sim_Day_Phase(day_u, running)) {
		return 12 * 60;
	}
	return std::clamp((day_u * 1440) / 65536, 0, 1439);
}


int IonStormClass::Sim_Cloud_Level(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return 0;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_type = WSYS_CLEAR;
	Sim_Weather_Eval(Weather_Is_Snow_Theater(), cloud, precip, ion, dust, sys_type);
	return cloud;
}


int IonStormClass::Sim_Morning_Fog_Level(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return 0;
	}
	int fog = (_WeatherOverride == WOVR_FOG) ? 1024 : 0;
	if (_StartWeatherOverride == WeatherCycle::START_FOG && _WeatherOverride == WOVR_AUTO) {
		int const t = Weather_Smooth(((Frame - (150 * TICKS_PER_SECOND)) * 1024) / (120 * TICKS_PER_SECOND));
		fog = std::max(fog, (820 * (1024 - t)) / 1024);
	}
	if (Weather_Hourly() && Weather_Active() && _WeatherOverride == WOVR_AUTO) {
		int const length = std::max(_DayLengthFrames, 1);
		int const day = (std::max(Frame, 0) + static_cast<int>((static_cast<long long>(Weather_Mood_Start_U()) * length) / 65536)) / length;
		if (Weather_Hash(Weather_Seed(), static_cast<unsigned>(day), 0xF06u) % 3u == 0u) {
			int const minutes = Sim_Hour_Minutes();
			int const rise = Weather_Smooth(((minutes - 240) * 1024) / 90);
			int const fall = 1024 - Weather_Smooth(((minutes - 420) * 1024) / 120);
			int const morning = static_cast<int>((820LL * rise * fall) / (1024LL * 1024LL));
			fog = std::max(fog, morning);
		}
	}
	if (fog <= 0) {
		return 0;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_type = WSYS_CLEAR;
	Sim_Weather_Eval(Weather_Is_Snow_Theater(), cloud, precip, ion, dust, sys_type);
	int const p_thin = 1024 - Weather_Smooth(((precip - 256) * 1024) / 358);
	int const d_thin = 1024 - std::clamp(dust, 0, 1024);
	int const i_thin = 1024 - std::clamp(ion, 0, 1024);
	int const scaled = static_cast<int>((static_cast<long long>(fog) * p_thin * d_thin * i_thin) / (1024LL * 1024LL * 1024LL));
	return std::clamp(scaled, 0, 1024);
}


int IonStormClass::Sim_Weather_System_Type(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return WSYS_CLEAR;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_type = WSYS_CLEAR;
	Sim_Weather_Eval(Weather_Is_Snow_Theater(), cloud, precip, ion, dust, sys_type);
	return sys_type;
}


/// <summary>
/// Simulation dust storm strength, 0 (none) .. 1024 (full storm); on snow maps this is the
/// blizzard. The same schedule, cross-fade and suppressions as the director's DustLevel (none
/// while a gameplay ion storm rages, none with the match's Active weather off), but evaluated
/// directly from Frame, the weather seed, the [Weather] options and the saved storm flag, so it
/// never depends on whether Weather_AI has run yet this tick or on anything render-side.
/// Integer only.
/// </summary>
int IonStormClass::Sim_Dust_Level(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return 0;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_type = WSYS_CLEAR;
	Sim_Weather_Eval(Weather_Is_Snow_Theater(), cloud, precip, ion, dust, sys_type);
	return dust;
}


/// <summary>
/// Simulation rain, 0 (none) .. 1024 (downpour): the director's precipitation (with the rain a
/// gameplay ion storm brings), evaluated directly from Frame, the weather seed, the [Weather]
/// options and the saved storm flag like Sim_Dust_Level. Snow maps have none: what falls there is
/// snow. The Video page's weather layer (atmosphere.h) is a look and is never read. Integer only.
/// </summary>
int IonStormClass::Sim_Rain_Level(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario || Weather_Is_Snow_Theater()) {
		return 0;
	}
	int cloud = 0, precip = 0, ion = 0, dust = 0, sys_type = WSYS_CLEAR;
	Sim_Weather_Eval(false, cloud, precip, ion, dust, sys_type);
	return precip;
}


/// <summary>
/// Sight range in cells after the dust storm reduction. At full dust strength sight is
/// Rule->DustStormSightPercent of normal (default 60), scaled linearly with the strength,
/// rounded to the nearest cell, never below 2 cells and never above the normal value. Zero or
/// negative sight is returned unchanged. Integer only.
/// </summary>
int IonStormClass::Sim_Sight_Range(int sight)
{
	if (sight <= 0 || Rule == NULL) {
		return sight;
	}
	if (!Storms_Cut_Sight()) {
		return sight;
	}
	long long min_scale = 100LL * 1024;
	// Dust storm / blizzard sight cut.
	int const percent = std::clamp(Weather_Is_Snow_Theater() ? Rule->BlizzardSightPercent : Rule->DustStormSightPercent, 0, 100);
	if (percent < 100) {
		int const dust = Sim_Dust_Level();
		if (dust > 0) {
			long long const s = 100LL * 1024 - static_cast<long long>(100 - percent) * dust;
			min_scale = std::min(min_scale, s);
		}
	}
	// Definitive: heavy rain and moonless night sight reductions.
	if (Rulesets::Is_Definitive() && Weather_Active()) {
		int const rain_pct = std::clamp(Rule->HeavyRainSightPercent, 50, 100);
		if (rain_pct < 100) {
			int const rain = Sim_Rain_Level();
			if (rain > 650) {
				int const t = ((rain - 650) * 1024) / (1024 - 650);
				long long const s = 100LL * 1024 - static_cast<long long>(100 - rain_pct) * t;
				min_scale = std::min(min_scale, s);
			}
		}
		int const night_pct = std::clamp(Rule->NightSightPercent, 50, 100);
		if (night_pct < 100 && Weather_Hourly()) {
			int const dark = std::clamp(Sim_Night_Penalty(), 0, 1024);
			if (dark > 0) {
				long long const s = 100LL * 1024 - static_cast<long long>(100 - night_pct) * dark;
				min_scale = std::min(min_scale, s);
			}
		}
	}
	if (min_scale >= 100LL * 1024) {
		return sight;
	}
	int const reduced = static_cast<int>((static_cast<long long>(sight) * min_scale + 51200) / 102400);
	return std::min(std::max(reduced, 2), sight);
}


static Atmosphere::Env Atmo_Env(void);

/// <summary>
/// Render-only: how far into the night the drawn world is, 0..1024 (from the last director tick).
/// </summary>
/// <summary>
/// Render-only: how strongly the GPU cloud shadow overlay darkens the view, 0 (clear sky) ..
/// 0.29 (full overcast/storm, 0.34 on Mutated maps). Kept soft on ordinary theaters so the shadows
/// read as rich drifting shading on the ground, and deeper on Mutated maps for heavier storm cloud banks.
/// Follows the director's CloudLevel (ramps over a minute).
/// </summary>
float IonStormClass::Render_Cloud_Shadow(void)
{
	Atmosphere::WeatherInputs const wi = Atmosphere::Event_Weather_Inputs(Atmo_State());
	float const cover = std::max(static_cast<float>(std::clamp(CloudLevel, 0, 1024)) / 1024.0f, wi.CloudFloor);
	// With the hour table the cloud shadows follow the sun: none by moonlight.
	float const sun = Weather_Hourly() ? static_cast<float>(std::clamp(DaylightLevel, 0, 1024)) / 1024.0f : 1.0f;
	float const peak = (Atmo_Env() == Atmosphere::ENV_MUTATED) ? 0.36f : 0.29f;
	return peak * cover * sun * (1.0f - std::min(Render_Ion_Storm(), 1.0f));
}


/*
 * Fair-weather clouds (2026-11-15, weather_audit.md section 11, docs/gpu_weather_surfaces.md).
 * Scattered, separate cloud shadows drifting with the wind in clear weather, from the same
 * tileable cloud noise thresholded to a coverage (bgfxbackend.cpp Ensure_Fair_Cloud_Texture).
 * They hand over to the overcast shadows (Render_Cloud_Shadow) as the director's cloud cover
 * rises, so overcast, rain and storms look as before at full cover. Render-only.
 */
static const float WEATHER_FAIR_STRENGTH = 0.24f;		// Darkest point of a patch on ordinary theaters, compensated for 6-pass Gaussian feathering.
static const float WEATHER_FAIR_MUTATED_STRENGTH = 0.36f;	// Mutated lands: keep rich dark cloud shadow centers with wide feathered edges.
static const float WEATHER_FAIR_NIGHT_KEEP = 0.15f;		// Share kept at full night (moonlit shadows barely show).
static const float WEATHER_FAIR_FADE_LO = 0.05f;		// Cloud cover (0..1) where the fair patches start to give way ...
static const float WEATHER_FAIR_FADE_HI = 0.70f;		// ... and where they are gone (the overcast layer has taken over).
static const float WEATHER_FAIR_TILE_SCALE = 1.25f;		// Patch texture repeat, times the overcast layer's (1600 ground px).
static const float WEATHER_FAIR_MUTATED_TILE_SCALE = 1.25f;	// Mutated lands: same cloud pool scale as reference with wide feathered falloff skirts.
static const float WEATHER_FAIR_COVER_CORE = 0.03f;		// All environments: narrow peak core (no hard plateau) ...
static const float WEATHER_FAIR_COVER_EDGE = 0.62f;		// ... feathering softly outward across a wide Gaussian skirt.
static const float WEATHER_FAIR_MUTATED_CORE = 0.03f;	// Mutated lands: same narrow peak core ...
static const float WEATHER_FAIR_MUTATED_EDGE = 0.62f;	// ... and wide Gaussian feathered skirt.


/// <summary>
/// Render-only: strength of the fair-weather cloud shadows, 0 .. WEATHER_FAIR_STRENGTH
/// (or WEATHER_FAIR_MUTATED_STRENGTH on Mutated maps). Fades out as cloud cover rises
/// (the overcast layer takes over), strongly down at night, and to nothing in a dust storm.
/// </summary>
float IonStormClass::Render_Fair_Cloud_Shadow(void)
{
	float const cover = static_cast<float>(std::clamp(CloudLevel, 0, 1024)) / 1024.0f;
	float t = std::clamp((cover - WEATHER_FAIR_FADE_LO) / (WEATHER_FAIR_FADE_HI - WEATHER_FAIR_FADE_LO), 0.0f, 1.0f);
	t = t * t * (3.0f - 2.0f * t);
	float const night = static_cast<float>(Render_Night_Level()) / 1024.0f;
	float const dust = static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f;
	float const keep = Weather_Hourly() ? 0.0f : WEATHER_FAIR_NIGHT_KEEP;
	float const strength = (Atmo_Env() == Atmosphere::ENV_MUTATED) ? WEATHER_FAIR_MUTATED_STRENGTH : WEATHER_FAIR_STRENGTH;
	return strength * std::clamp(cover * 4.0f, 0.0f, 1.0f) * (1.0f - t) * (1.0f - (1.0f - keep) * night) * (1.0f - dust);
}


/*
 * The environment atmosphere (atmosphere.h) as it is this frame: the schedule for the map's
 * environment and the atmosphere mode, with what the director's own precipitation, dust storm or ion
 * storm leaves of it. Render-only; derived from Frame, the weather seed and the scenario.
 */
/// The map's mutated content (mutatedmap.h), counted once per scenario read or load. Render-only; empty while
/// the scenario is being read.
static MutatedMap::Counts const & Weather_Mutated_Counts(void)
{
	static MutatedMap::Counts counts;
	static unsigned key_epoch = 0;
	static bool counted = false;
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		static MutatedMap::Counts const none;
		return none;
	}
	if (counted && key_epoch == _AtmoEpoch) {
		return counts;
	}
	counts = MutatedMap::Counts();
	counted = true;
	key_epoch = _AtmoEpoch;
	auto in_set = [](int base, IsometricTileType set) { return set != ISOTILE_INVALID && base == int(set); };
	for (int y = 0; y < MAP_CELL_H; y++) {
		for (int x = 0; x < MAP_CELL_W; x++) {
			Cell const where(x, y);
			if (!Map.Is_Valid(where)) {
				continue;
			}
			CellClass const & cell = Map[where];
			counts.Cells++;
			IsometricTileTypeClass const * const tile = (cell.ITType >= 0 && cell.ITType < IsometricTileTypes.Count())
				? IsometricTileTypes[cell.ITType]
				: nullptr;
			int const base = (tile != nullptr) ? tile->TileSetBaseID : -1;
			if (tile != nullptr && (
				in_set(base, IsometricTileTypeClass::CrystalTile)
				|| in_set(base, IsometricTileTypeClass::ClearToCrystalLat)
				|| in_set(base, IsometricTileTypeClass::CrystalCliff)
				|| _strnicmp(tile->Filename, "ccliff", 6) == 0
				|| _strnicmp(tile->Filename, "mcclif", 6) == 0)) {
				counts.Crystal++;
			} else if (cell.Is_Tile_Swamp()) {
				counts.Swamp++;
			} else if (tile != nullptr && (
				in_set(base, IsometricTileTypeClass::BlueMoldTile)
				|| in_set(base, IsometricTileTypeClass::ClearToBlueMoldLat))) {
				counts.Mold++;
			} else {
				TerrainClass const * terrain = cell.Cell_Terrain();
				if (terrain != NULL && terrain->Class != NULL && _strnicmp(terrain->Class->Name(), "FONA", 4) == 0) {
					counts.Flora++;
				}
			}
		}
	}
	DebugString("Weather: map terrain mutated %d of %d cells (crystal %d, swamp %d, mold %d, flora %d), %d permille\n",
		MutatedMap::Mutated_Cells(counts), counts.Cells, counts.Crystal, counts.Swamp, counts.Mold, counts.Flora,
		MutatedMap::Share_Permille(counts));
	return counts;
}


/// The environment of the map's theatre, for a map that names none.
static Atmosphere::Env Atmo_Theater_Env(void)
{
	return Theater_Traits(Scen != NULL ? Scen->Theater : THEATER_TEMPERATE).Environment;
}


static Atmosphere::Env Atmo_Env(void)
{
	Atmosphere::Env const of_theatre = Atmo_Theater_Env();
	int biome = _AtmoBiome;
	if (_AtmoEnvRequest < 0 && biome < 0 && MutatedMap::Is_Mutated(Weather_Mutated_Counts(), of_theatre != Atmosphere::ENV_TEMPERATE)) {
		biome = Atmosphere::ENV_MUTATED;
	}
	return Atmosphere::Resolve_Env(_AtmoEnvRequest, biome, of_theatre);
}


// The environment as the simulation reads it (Auto ion storms): counted from the mutated ground only
// (crystal, swamp, mold; flora left out), so destroyed flora cannot flip the verdict after a load.
// Residual: a collapsed crystal cliff piece changes the ground count too, which matters only on a map
// whose share sits at the threshold.
static Atmosphere::Env Atmo_Sim_Env(void)
{
	Atmosphere::Env const of_theatre = Atmo_Theater_Env();
	int biome = _AtmoBiome;
	if (_AtmoEnvRequest < 0 && biome < 0 && MutatedMap::Is_Mutated_Ground(Weather_Mutated_Counts(), of_theatre != Atmosphere::ENV_TEMPERATE)) {
		biome = Atmosphere::ENV_MUTATED;
	}
	return Atmosphere::Resolve_Env(_AtmoEnvRequest, biome, of_theatre);
}


/// The atmosphere options of Temperate and Desert in force now (atmosfeatures.h). Render-only.
static unsigned Atmos_Feature_Active(void)
{
	return AtmosFeatures::Active_Mask(AtmosFeatures::ALL_MASK, _AtmoMode);
}


/// The one hour every atmosphere option reads: the drawn world's (Render_Daylight_Look's look.Hour). Render-only.
static float Atmos_Feature_Hour(void)
{
	bool const hourly = Scen != NULL && !ScenarioInit && Weather_Hourly();
	return AtmosFeatures::Feature_Hour(hourly, hourly ? Weather_Day_U(Frame) : DAY_U(12, 0));
}


static Atmosphere::State const & Atmo_State(void)
{
	static Atmosphere::State state;
	static int key_frame = -2;
	static int key_mode = -1;
	static int key_env = -1;
	static unsigned key_seed = 0;
	static unsigned key_epoch = 0;
	static unsigned key_features = ~0u;
	static Atmosphere::State base;
	if (Scen == NULL || ScenarioInit) {
		state = Atmosphere::State();
		key_frame = -2;
		return state;
	}
	int const mode = _AtmoMode;
	Atmosphere::Env const env = Atmo_Env();
	unsigned const seed = Weather_Seed();
	unsigned const features = Atmos_Feature_Active();
	if (key_frame != Frame || key_mode != mode || key_env != static_cast<int>(env) || key_seed != seed || key_epoch != _AtmoEpoch
		|| key_features != features) {
		Atmosphere::Clock clock;
		if (Weather_Hourly()) {
			clock.DayFrames = static_cast<float>(_DayLengthFrames);
			clock.StartHour = static_cast<float>(Weather_Day_U(0)) * 24.0f / 65536.0f;
		}
		Atmosphere::Override ovr;
		ovr.What = _AtmoPinKind;
		ovr.Level = _AtmoPinLevel;
		ovr.Quiet = (_WeatherOverride != WOVR_AUTO) || !Weather_Active();
		base = Atmosphere::Evaluate(env, static_cast<Atmosphere::Mode>(mode), Frame, seed, clock, ovr);
		// The options read the drawn world's hour; Evaluate keeps its own clock, which the Mutated and snow schedules follow.
		AtmosFeatures::Apply_Air(features, env, static_cast<Atmosphere::Mode>(mode), Atmos_Feature_Hour(), base);
		key_frame = Frame;
		key_mode = mode;
		key_env = static_cast<int>(env);
		key_seed = seed;
		key_epoch = _AtmoEpoch;
		key_features = features;
	}
	// The ion storm is the extreme end of the range: as the director's storm rises the atmosphere gives way to it.
	float const ion = static_cast<float>(std::clamp(std::max(IonStormClass::Weather_Ion_Level(), IonStormClass::Weather_Storm_Level()), 0, 1024)) / 1024.0f;
	float const dust = IonStormClass::Render_Dust_Level();
	float const precip = static_cast<float>(std::clamp(IonStormClass::Weather_Precip_Level(), 0, 1024)) / 1024.0f;
	state = Atmosphere::Apply_Storm(base, std::max({ion, dust, 0.7f * precip}), std::max({ion, dust, 0.5f * precip}));
	// Unpinned precipitation-heavy atmosphere events soften under clear director skies.
	int const cloud_lvl = static_cast<int>(IonStormClass::Render_Cloud_Cover() * 1024.0f + 0.5f);
	if (_AtmoPinKind == Atmosphere::KIND_NONE && cloud_lvl < 450 && state.EventLevel > 0.0f) {
		switch (state.Event) {
			case Atmosphere::KIND_RAIN:
			case Atmosphere::KIND_AUTUMN_RAIN:
			case Atmosphere::KIND_COASTAL_SQUALL:
			case Atmosphere::KIND_TYPHOON_SQUALL:
			case Atmosphere::KIND_ACID_SHOWER:
			case Atmosphere::KIND_SLEET:
			case Atmosphere::KIND_WET_SNOW:
			case Atmosphere::KIND_WHITEOUT: {
				float const t = std::clamp((static_cast<float>(cloud_lvl) - 100.0f) / 350.0f, 0.0f, 1.0f);
				float const sky_keep = t * t * (3.0f - 2.0f * t);
				state.EventLevel *= sky_keep;
				if (state.EventLevel < 0.01f) {
					state.Event = Atmosphere::KIND_NONE;
					state.EventLevel = 0.0f;
				}
				break;
			}
			default:
				break;
		}
	}
	// Mire gas thickens slightly before an incoming storm and gets gently scrubbed down by heavy clean rain.
	if (state.Event == Atmosphere::KIND_MIRE_GAS && state.EventLevel > 0.0f) {
		if (IonStormClass::Sim_Ion_Warning_Frames() > 0 || cloud_lvl > 650) {
			state.EventLevel = std::min(state.EventLevel * 1.15f, 1.0f);
		}
		if (_AtmoPinKind == Atmosphere::KIND_NONE && precip > 0.45f) {
			float const scrub = 1.0f - 0.50f * std::clamp((precip - 0.45f) / 0.45f, 0.0f, 1.0f);
			state.EventLevel *= scrub;
		}
	}
	// Rain washes sand and ochre dust out of the air instead of stacking bright streaks on top of drops.
	float const rain_keep = 1.0f - std::clamp(precip * 2.5f, 0.0f, 1.0f);
	if (rain_keep < 1.0f) {
		for (int i = 0; i < 2; i++) {
			if (state.Dust[i] == Atmosphere::KIND_SAND_DRIFT || state.Dust[i] == Atmosphere::KIND_OCHRE_STORM) {
				state.DustLevel[i] *= rain_keep;
			}
		}
		if (state.Event == Atmosphere::KIND_SAND_DRIFT || state.Event == Atmosphere::KIND_OCHRE_STORM) {
			state.EventLevel *= rain_keep;
		}
	}
	return state;
}


void IonStormClass::Render_Atmo_Weather(float & rain, float & snow, float & dust, float & wind, bool & blizzard)
{
	Atmosphere::WeatherInputs const wi = Atmosphere::Event_Weather_Inputs(Atmo_State());
	rain = wi.Rain;
	snow = wi.Snow;
	dust = wi.Dust;
	wind = wi.Wind;
	blizzard = wi.Blizzard;
}


/// <summary>
/// Render-only: the environment atmosphere's wind, drizzle and dust as sea state inputs (0..1).
/// </summary>
void IonStormClass::Render_Atmosphere_Sea(float & wind, float & rain, float & dust)
{
	Atmosphere::State const & a = Atmo_State();
	wind = std::clamp(std::max(a.SeaWind, a.Wind), 0.0f, 1.0f);
	rain = a.SeaRain;
	dust = a.SeaDust;
}


void IonStormClass::Render_Atmo_Event(int & kind, float & level)
{
	Atmosphere::State const & a = Atmo_State();
	kind = static_cast<int>(a.Event);
	level = a.EventLevel;
}


static float Look_Smooth(float e0, float e1, float x)
{
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


static void Look_Unit_Luma(float * rgb)
{
	float const l = std::max(0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2], 0.01f);
	for (int c = 0; c < 3; c++) {
		rgb[c] /= l;
	}
}


/*
 * Render-only weather modifiers on the hour's look (concept-daylight-weather.md section 3).
 * Morning fog comes on one dawn in three (hashed from the weather seed and the day's number).
 */
static const float WEATHER_FOG_MORNING = 0.24f;		// Veil at the height of a foggy dawn ...
static const float WEATHER_FOG_PINNED = 0.30f;		// ... and under [Weather] Type=Fog.


/// The director's own fog veil at an hour (the morning fog or a pinned fog), thinned by precipitation, dust and
/// an ion storm (each 0..1). The environment's mists are not in it. Render-only.
static float Weather_Director_Fog(bool hourly, float hour, float precip, float dust, float ion)
{
	float fog = (_WeatherOverride == WOVR_FOG) ? WEATHER_FOG_PINNED : 0.0f;
	if (_StartWeatherOverride == WeatherCycle::START_FOG && _WeatherOverride == WOVR_AUTO) {
		float const t = std::clamp((static_cast<float>(Frame) - 2.5f * 60.0f * TICKS_PER_SECOND) / (2.0f * 60.0f * TICKS_PER_SECOND), 0.0f, 1.0f);
		float const start_fade = 1.0f - (t * t * (3.0f - 2.0f * t));
		fog = std::max(fog, WEATHER_FOG_MORNING * start_fade);
	}
	if (hourly && Weather_Active() && _WeatherOverride == WOVR_AUTO) {
		int const length = std::max(_DayLengthFrames, 1);
		int const day = (std::max(Frame, 0) + static_cast<int>((static_cast<long long>(Weather_Mood_Start_U()) * length) / 65536)) / length;
		if (Weather_Hash(Weather_Seed(), static_cast<unsigned>(day), 0xF06u) % 3u == 0u) {
			fog = std::max(fog, WEATHER_FOG_MORNING * Look_Smooth(4.0f, 5.5f, hour) * (1.0f - Look_Smooth(7.0f, 9.0f, hour)));
		}
	}
	// Post-rain sunbreak evaporation mist: warm haze lifts off wet ground as skies clear under sun.
	float const cloud_f = IonStormClass::Render_Cloud_Cover();
	float const daylight_f = static_cast<float>(std::clamp(IonStormClass::Weather_Daylight(), 0, 1024)) / 1024.0f;
	if (_SurfState[0] > 0.35f && precip < 0.15f && cloud_f < 0.55f && daylight_f > 0.45f) {
		Atmosphere::Env const evap_env = Atmo_Env();
		float const evap_peak = (evap_env == Atmosphere::ENV_PACIFICNW) ? 0.13f : ((evap_env == Atmosphere::ENV_TOKYO) ? 0.10f : 0.09f);
		float const evap = evap_peak * Look_Smooth(0.35f, 0.85f, _SurfState[0]) * (1.0f - Look_Smooth(0.25f, 0.55f, cloud_f)) * Look_Smooth(0.45f, 0.85f, daylight_f);
		fog = std::max(fog, evap);
	}
	return(fog * (1.0f - Look_Smooth(0.25f, 0.6f, precip)) * (1.0f - dust) * (1.0f - ion));
}


/// <summary>
/// The in-world time of day for the HUD clock, as a day phase of 0..65535. It runs with the day and night
/// cycle; with the cycle off it holds the start hour, or the hour the map's own lighting suggests. False
/// under the Classic and CnCNet rules, where nothing keeps a time of day. Read-only, a pure function of Frame.
/// </summary>
bool IonStormClass::Clock_Phase(int & phase, bool & running)
{
	if (Scen == NULL || ScenarioInit || !Day_Night_Clock_Runs()) {
		return(false);
	}
	running = _DayNightEnabled && _DayLengthFrames > 0;
	if (running) {
		phase = Weather_Day_U(Frame);
	} else if (_StartHour >= 0) {
		phase = (std::clamp(_StartHour, 0, 23) * 65536) / 24;
	} else {
		phase = Weather_Mood_Start_U();
	}
	return(true);
}


/// Tonight's moon phase (lunar.h) at this frame for the picture and the HUD: the bench's forced phase, else
/// the game's (Weather_Lunar_Phase). Render-only; call only under the hourly clock.
static int Weather_Moon_Phase(int frame)
{
	if (_MoonBench >= 0) {
		return(Lunar::Clamp(_MoonBench));
	}
	return(Weather_Lunar_Phase(frame));
}


/// <summary>
/// Tonight's moon phase (lunar.h) for the HUD clock. False without a running day and night cycle, where the
/// night never changes. Read-only.
/// </summary>
bool IonStormClass::Moon_Phase(int & phase)
{
	if (Scen == NULL || ScenarioInit || !Weather_Hourly()) {
		return(false);
	}
	phase = Weather_Moon_Phase(Frame);
	return(true);
}


/// The word for a weather system of the schedule at its own full levels.
static int Weather_System_Word(int k, bool snow)
{
	WeatherSystemRec const & sys = _Systems[k];
	int const drawn = Weather_Drawn_Type(sys.Type, snow);
	WeatherWord::Levels levels;
	Weather_Type_Targets(drawn, sys.Intensity, levels.Cloud, levels.Precip, levels.Ion, levels.Dust);
	levels.Snow = snow;
	levels.IonIsStorm = (drawn != WSYS_STORM);
	return(WeatherWord::Classify(levels));
}


/// <summary>
/// The weather word for the HUD clock and the next change the schedule already holds: the director's next
/// system that reads differently, a warned ion storm, or the end of a raging one. The schedule is a pure
/// function of the frame and the weather seed, so looking ahead only extends its memo. Read-only.
/// </summary>
bool IonStormClass::Weather_Readout(WeatherWord::Readout & out, bool forecast)
{
	out = WeatherWord::Readout();
	if (Scen == NULL || ScenarioInit) {
		return(false);
	}
	bool const snow = Weather_Is_Snow_Theater();
	bool const hourly = Weather_Hourly();
	float const hour = hourly ? static_cast<float>(Weather_Day_U(Frame)) * 24.0f / 65536.0f : 12.0f;
	WeatherWord::Levels levels;
	levels.Cloud = CloudLevel;
	levels.Precip = PrecipLevel;
	levels.Ion = IonLevel;
	levels.Dust = DustLevel;
	levels.Snow = snow;
	levels.IonActive = Is_Ion_Storm_Active();
	levels.IonIsStorm = !Weather_Regular_Storms() && !(Deferment > 0 && !levels.IonActive);	// A warned storm gathers; it is named when it breaks.
	levels.Spores = (_WeatherOverride == WOVR_SPORES);
	float const fog = Weather_Director_Fog(hourly, hour,
		static_cast<float>(std::clamp(PrecipLevel, 0, 1024)) / 1024.0f,
		static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f,
		static_cast<float>(std::clamp(IonLevel, 0, 1024)) / 1024.0f);
	levels.FogPermille = static_cast<int>(fog * 1000.0f);
	Atmosphere::State const & atmo = Atmo_State();
	levels.Event = (atmo.Event != Atmosphere::KIND_NONE && atmo.EventLevel >= 0.2f);
	out.Now = WeatherWord::Classify(levels);
	if (out.Now == WeatherWord::WORD_EVENT) {
		out.Event = static_cast<int>(atmo.Event);
	}
	if (!forecast) {
		return(true);
	}

	bool const scheduled = Weather_Active() && _WeatherOverride == WOVR_AUTO;
	unsigned const seed = Weather_Seed();
	int const frame = std::max(static_cast<int>(Frame), 0);
	if (levels.IonActive) {
		if (Duration < 0) {
			return(true);
		}
		int const end = StartFrame + Duration + 1;
		int next = WeatherWord::WORD_CLEAR;
		if (scheduled) {
			int k = Weather_System_Index(end, seed);
			next = Weather_System_Word(k, snow);
			for (int step = 0; step < 8 && next == WeatherWord::WORD_ION_STORM; step++) {
				k = Weather_System_Index(_Systems[k].Start + _Systems[k].Length, seed);
				next = Weather_System_Word(k, snow);
			}
		} else {
			WeatherWord::Levels after;
			int index = -1;
			Weather_Evaluate(end, seed, after.Cloud, after.Precip, after.Ion, after.Dust, index);
			after.Snow = snow;
			after.IonIsStorm = !Weather_Regular_Storms();
			next = WeatherWord::Classify(after);
		}
		out.Next = next;
		out.NextSeconds = std::max(end - frame, 0) / TICKS_PER_SECOND;
		return(true);
	}
	if (Deferment > 0) {
		out.Next = WeatherWord::WORD_ION_STORM;
		out.NextSeconds = Deferment / TICKS_PER_SECOND;
		return(true);
	}
	if (scheduled) {
		int k = Weather_System_Index(frame, seed);
		int const now = Weather_System_Word(k, snow);
		for (int step = 0; step < 8; step++) {
			int const start = _Systems[k].Start + _Systems[k].Length;
			k = Weather_System_Index(start, seed);
			int const word = Weather_System_Word(k, snow);
			if (word != now) {
				out.Next = word;
				out.NextSeconds = (start - frame) / TICKS_PER_SECOND;
				break;
			}
		}
	}
	return(true);
}


/// <summary>
/// The hour and weather look of this frame for the GPU world view: sun colour and strength, painted
/// shadow darkness and length, the colour ramp's shadow and highlight colours, desaturation, fog
/// and midday heat. Without the hour table (Classic and CnCNet rules, DayNight=no, older saves)
/// the hour parts hold noon's values and only the weather moves them. Render-only.
/// </summary>
void IonStormClass::Render_Daylight_Look(DaylightLookType & look)
{
	look = DaylightLookType();
	bool const hourly = Scen != NULL && !ScenarioInit && Weather_Hourly();
	look.Hourly = hourly;
	int const u = hourly ? Weather_Day_U(Frame) : DAY_U(12, 0);
	look.Hour = static_cast<float>(u) * 24.0f / 65536.0f;
	int ti = 0;
	int const i = Daylight_Row(u, ti);
	float const t = static_cast<float>(ti) / 1024.0f;
	DaylightRow const & a = DAYLIGHT_ROWS[i];
	DaylightRow const & b = DAYLIGHT_ROWS[i + 1];
	DaylightRow const & noon = DAYLIGHT_ROWS[5];
	auto mix = [t](float x, float y) { return x + (y - x) * t; };
	float sky_noon[3];
	float sun_noon[3];
	for (int c = 0; c < 3; c++) {
		look.Sun[c] = mix(a.Sun[c], b.Sun[c]);
		look.SkyRel[c] = mix(a.Sky[c], b.Sky[c]);
		sky_noon[c] = noon.Sky[c];
		sun_noon[c] = noon.Sun[c];
	}
	/*
	 * A map that keeps its own lighting (maplight.h) is lit at its anchor hour as the map was made: the
	 * sun and sky colours count from that hour's, and the colour they add is scaled down as its tint is.
	 */
	float kept_share = 1.0f;
	if (hourly && Weather_Keeps_Map_Light()) {
		int const anchor_u = Weather_Anchor_U();
		int ta = 0;
		int const ia = Daylight_Row(anchor_u, ta);
		float const tf = static_cast<float>(ta) / 1024.0f;
		for (int c = 0; c < 3; c++) {
			sun_noon[c] = DAYLIGHT_ROWS[ia].Sun[c] + (DAYLIGHT_ROWS[ia + 1].Sun[c] - DAYLIGHT_ROWS[ia].Sun[c]) * tf;
			sky_noon[c] = DAYLIGHT_ROWS[ia].Sky[c] + (DAYLIGHT_ROWS[ia + 1].Sky[c] - DAYLIGHT_ROWS[ia].Sky[c]) * tf;
		}
		int now[3];
		int anchor[3];
		int tint[3];
		int share = 1000;
		Daylight_Colour(u, now);
		Daylight_Colour(anchor_u, anchor);
		MapLight::Tint(_AuthoredTint, now, anchor, tint, &share);
		kept_share = static_cast<float>(share) / 1000.0f;
	}
	Look_Unit_Luma(look.Sun);
	Look_Unit_Luma(look.SkyRel);
	Look_Unit_Luma(sky_noon);
	Look_Unit_Luma(sun_noon);
	for (int c = 0; c < 3; c++) {
		look.SunRel[c] = 1.0f + (look.Sun[c] / sun_noon[c] - 1.0f) * kept_share;
		look.SkyRel[c] = 1.0f + (look.SkyRel[c] / sky_noon[c] - 1.0f) * kept_share;
	}
	if (hourly && Weather_Keeps_Map_Light()) {
		for (int c = 0; c < 3; c++) {
			look.Sun[c] = look.SunRel[c];
		}
		Look_Unit_Luma(look.Sun);
	}
	// The environment's own light (atmosphere.h): a tundra dawn's gold, the desert night's amber, the mutated lands' green.
	Atmosphere::State const & grade = Atmo_State();
	look.Grade = grade.GradeMix;
	bool const is_moonlit = hourly && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_MOONLIGHT) == 0;
	for (int c = 0; c < 3; c++) {
		look.MoonLift[c] = is_moonlit ? grade.MoonLift[c] : 0.0f;
		look.SunRel[c] *= 1.0f + (grade.GradeSun[c] - 1.0f) * grade.GradeMix;
		look.SkyRel[c] *= 1.0f + (grade.GradeSky[c] - 1.0f) * grade.GradeMix;
	}
	look.SunStrength = mix(a.SunStrength, b.SunStrength);
	look.ShadowDark = mix(a.ShadowDark, b.ShadowDark);
	if (Atmo_Env() == Atmosphere::ENV_MUTATED && grade.GradeMix > 0.0f) {
		look.ShadowDark = std::min(look.ShadowDark * (1.0f + 0.18f * grade.GradeMix), 0.72f);
	}
	look.ShadowStretch = mix(a.Stretch, b.Stretch);
	look.LowSun = hourly ? std::clamp((look.ShadowStretch - 1.0f) / 0.3f, 0.0f, 1.0f) : 0.0f;
	look.Moon = hourly ? static_cast<float>(Render_Night_Level()) / 1024.0f : 0.0f;
	if (hourly) {
		// The moon's phase colours and weights the night's key light: silver and firm at a full moon, starlight blue and faint at a new one.
		look.MoonPhase = Weather_Moon_Phase(Frame);
		look.MoonLight = Lunar::Lit(look.MoonPhase);
		float tint[3];
		Lunar::Tint(look.MoonLight, tint);
		for (int k = 0; k < 3; k++) {
			look.Sun[k] *= 1.0f + (tint[k] - 1.0f) * look.Moon;
			look.SunRel[k] *= 1.0f + (tint[k] - 1.0f) * look.Moon;
		}
		Look_Unit_Luma(look.Sun);
		look.SunStrength *= 1.0f + (Lunar::Key(look.MoonLight) - 1.0f) * look.Moon;
	}

	bool const snow = Weather_Is_Snow_Theater();
	float const c = static_cast<float>(Weather_Cover(CloudLevel)) / 1024.0f;
	float const p = static_cast<float>(std::clamp(PrecipLevel, 0, 1024)) / 1024.0f;
	float const ion = static_cast<float>(std::clamp(IonLevel, 0, 1024)) / 1024.0f;
	float const d = static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f;
	look.Ion = ion;

	float fog = Weather_Director_Fog(hourly, look.Hour, p, d, ion);
	// The environment's own mist, fog and haze (atmosphere.h) joins the morning fog, in its own colour.
	Atmosphere::State const & atmo = Atmo_State();
	float const atmo_fog = std::min(atmo.Fog, Atmosphere::FOG_MAX);
	float fog_rgb[3] = {0.74f, 0.76f, 0.78f};
	if (atmo_fog > 0.0f) {
		float const share = atmo_fog / (atmo_fog + fog);
		for (int k = 0; k < 3; k++) {
			fog_rgb[k] += (atmo.FogRgb[k] - fog_rgb[k]) * share;
		}
		fog = std::max(fog, atmo_fog);
	}
	look.Fog = fog;
	float const fog_light = mix(static_cast<float>(a.Light), static_cast<float>(b.Light)) / 1000.0f;
	look.FogRgb[0] = fog_rgb[0] * fog_light;
	look.FogRgb[1] = fog_rgb[1] * fog_light;
	look.FogRgb[2] = fog_rgb[2] * fog_light;

	// The standing haze dims the sun by half as much as a fog of the same veil, so a haze that is always there leaves units readable.
	float const fog_k = std::min(std::max(fog - 0.5f * atmo.HazeFog, 0.0f) / WEATHER_FOG_PINNED, 1.0f);
	Atmosphere::WeatherInputs const atmo_wi = Atmosphere::Event_Weather_Inputs(atmo);
	look.Cover = std::clamp(std::max({c, p, ion, d, (fog - atmo.HazeFog) / WEATHER_FOG_PINNED, atmo.SeaRain, atmo.SeaDust, atmo_wi.CloudFloor}), 0.0f, 1.0f);
	look.SunStrength *= 1.0f - atmo.Dim;
	look.SunStrength *= (1.0f - 0.65f * c) * (1.0f - 0.55f * p) * (1.0f - 0.2f * ion) * (1.0f - 0.5f * d) * (1.0f - 0.8f * fog_k);
	look.ShadowDark *= (1.0f - 0.55f * c) * (1.0f - 0.4f * p) * (1.0f - 0.2f * ion) * (1.0f - 0.5f * d) * (1.0f - 0.7f * fog_k);
	look.Desaturate = std::max({std::min(0.12f * c + (snow ? 0.06f : 0.16f) * p + 0.10f * d, 0.35f), 0.25f * fog_k, atmo.Desat});
	// Long shadows need a sun to throw them.
	look.ShadowStretch = 1.0f + (look.ShadowStretch - 1.0f) * std::clamp(1.0f - 0.8f * c - d - fog_k, 0.0f, 1.0f);

	if (hourly && !snow) {
		float const h = look.Hour;
		float heat = Look_Smooth(11.0f, 13.0f, h) * (1.0f - Look_Smooth(15.0f, 16.5f, h));
		heat *= std::clamp(1.0f - c * 2.0f, 0.0f, 1.0f);
		if (PrecipLevel > 40 || DustLevel > 40 || IonLevel > 0 || fog > 0.01f) {
			heat = 0.0f;
		}
		look.Heat = heat;
	}
	look.Heat = std::max(look.Heat, std::clamp(atmo.Heat, 0.0f, 3.0f));	// Above 1 is a stronger waver than the hour's own.
}


/*
 * Weather on surfaces (docs/gpu_weather_surfaces.md section 1): how wet, snow-dusted and
 * dust-filmed the world's surfaces are, for the GPU world view's wet pavement and the temporary
 * weathering of vehicles and structures. Each builds up over some seconds of game time after its
 * weather starts and fades over a longer time after it stops. Render-only state: never saved,
 * never read by the simulation, no random numbers. After a load (or any jump of the frame
 * counter) it is rebuilt from the director's own schedule, which is a pure function of the
 * frame (Weather_Evaluate), by running the same filter over the last six minutes.
 */
static const float WEATHER_SURF_WET_FULL = 600.0f;		// Precipitation (0..1024) that wets surfaces fully (light rain 420: 0.7).
static const float WEATHER_SURF_WET_UP_S = 12.0f;		// Wetting time constant, game seconds ...
static const float WEATHER_SURF_WET_DOWN_S = 90.0f;		// ... and drying.
static const float WEATHER_SURF_SNOW_UP_S = 25.0f;		// Snow dusting builds ...
static const float WEATHER_SURF_SNOW_DOWN_S = 120.0f;	// ... and melts away.
static const float WEATHER_SURF_DUST_UP_S = 15.0f;		// Dust film settles ...
static const float WEATHER_SURF_DUST_DOWN_S = 60.0f;	// ... and is shed.
static const int WEATHER_SURF_HISTORY_S = 360;			// Rebuilt from this far back after a load.
static const int WEATHER_SURF_HISTORY_STEP_S = 2;		// In steps of this many game seconds.

static unsigned _SurfSeed = 0;

static void Surface_Targets(int precip, int dust, bool snow_theater, float target[4])
{
	float const p = static_cast<float>(std::clamp(precip, 0, 1024));
	float const d = static_cast<float>(std::clamp(dust, 0, 1024));
	target[0] = snow_theater ? 0.0f : std::clamp(p / WEATHER_SURF_WET_FULL, 0.0f, 1.0f);
	target[1] = snow_theater ? 0.0f : p / 1024.0f;
	target[2] = snow_theater ? std::clamp(std::max(p, d) / WEATHER_SURF_WET_FULL, 0.0f, 1.0f) : 0.0f;	// A blizzard is snow too.
	target[3] = snow_theater ? 0.0f : d / 1024.0f;
}

static void Surface_Step(float const target[4], float frames, float clear_sun = 0.0f, float wind_f = 0.35f)
{
	static const float up[4] = { WEATHER_SURF_WET_UP_S, 0.0f, WEATHER_SURF_SNOW_UP_S, WEATHER_SURF_DUST_UP_S };
	static const float down[4] = { WEATHER_SURF_WET_DOWN_S, 0.0f, WEATHER_SURF_SNOW_DOWN_S, WEATHER_SURF_DUST_DOWN_S };
	float const dry_rate = (0.65f + 0.70f * std::clamp(wind_f, 0.0f, 1.0f)) * (0.75f + 0.65f * std::clamp(clear_sun, 0.0f, 1.0f));
	for (int i = 0; i < 4; i++) {
		if (i == 1) {
			_SurfState[1] = target[1];	// Falling rain: as it is now.
			continue;
		}
		float base_s = (target[i] > _SurfState[i]) ? up[i] : down[i];
		if (target[i] <= _SurfState[i] && (i == 0 || i == 2)) {
			base_s /= std::max(dry_rate, 0.4f);
		}
		float const tau = static_cast<float>(TICKS_PER_SECOND) * base_s;
		_SurfState[i] += (target[i] - _SurfState[i]) * (1.0f - std::exp(-frames / tau));
		if (_SurfState[i] < 0.002f && target[i] <= 0.0f) {
			_SurfState[i] = 0.0f;
		}
	}
}


void IonStormClass::Render_Surface_State(float & wet, float & rain, float & snow, float & dust)
{
	wet = rain = snow = dust = 0.0f;
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return;
	}
	bool const snow_theater = Weather_Is_Snow_Theater();
	unsigned const seed = Weather_Seed();
	int const frame = static_cast<int>(Frame);
	float target[4];
	if (_SurfFrame < 0 || frame < _SurfFrame || frame - _SurfFrame > TICKS_PER_SECOND * 10 || seed != _SurfSeed) {
		_SurfState[0] = _SurfState[1] = _SurfState[2] = _SurfState[3] = 0.0f;
		int const step = TICKS_PER_SECOND * WEATHER_SURF_HISTORY_STEP_S;
		int const start = std::max(0, frame - TICKS_PER_SECOND * WEATHER_SURF_HISTORY_S);
		for (int f = start; f < frame; f += step) {
			int cloud = 0, precip = 0, ion = 0, dust_level = 0, sys_index = -1;
			Weather_Evaluate(f, seed, cloud, precip, ion, dust_level, sys_index);
			Surface_Targets(precip, dust_level, snow_theater, target);
			Surface_Step(target, static_cast<float>(std::min(step, frame - f)));
		}
		_SurfFrame = frame;
		_SurfSeed = seed;
	}
	float const cover_f = static_cast<float>(std::clamp(CloudLevel, 0, 1024)) / 1024.0f;
	float const sun_f = static_cast<float>(std::clamp(DaylightLevel, 0, 1024)) / 1024.0f;
	float const clear_sun = (1.0f - cover_f) * sun_f;
	float const wind_f = static_cast<float>(Sim_Wind_Speed()) / 1024.0f;
	Surface_Targets(PrecipLevel, DustLevel, snow_theater, target);
	if (frame > _SurfFrame) {
		Surface_Step(target, static_cast<float>(frame - _SurfFrame), clear_sun, wind_f);
		_SurfFrame = frame;
	} else {
		_SurfState[1] = target[1];
	}
	wet = _SurfState[0];
	rain = _SurfState[1];
	snow = _SurfState[2];
	dust = _SurfState[3];
	Atmosphere::WeatherInputs const wi = Atmosphere::Event_Weather_Inputs(Atmo_State());
	if (snow_theater) {
		snow = std::max(snow, std::max(wi.Snow, wi.Dust));
	} else {
		bool const urban_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
		float const wet_scale = RainLook::Rain_Streaks(wi.Rain, 1.0f, urban_tokyo).WetFromAtmoScale;
		wet = std::max(wet, std::min(wi.Rain * wet_scale, 1.0f));
		rain = std::max(rain, wi.Rain);
		dust = std::max(dust, wi.Dust);
	}
	unsigned const features = Atmos_Feature_Active();
	if (features != 0) {
		float const hour = Atmos_Feature_Hour();
		wet = std::max(wet, AtmosFeatures::Dew_Wet(features, Atmo_Env(), hour));
		dust = std::max(dust, AtmosFeatures::Dust_Film(features, Atmo_Env(), hour));
	}
}


bool IonStormClass::Render_Atmosphere_On(void)
{
	return(_AtmoMode != Atmosphere::MODE_OFF);
}


float IonStormClass::Render_Fair_Cloud_Tile_Scale(void)
{
	return (Atmo_Env() == Atmosphere::ENV_MUTATED) ? WEATHER_FAIR_MUTATED_TILE_SCALE : WEATHER_FAIR_TILE_SCALE;
}


void IonStormClass::Render_Fair_Cloud_Cover(float & core, float & edge)
{
	if (Atmo_Env() == Atmosphere::ENV_MUTATED) {
		core = WEATHER_FAIR_MUTATED_CORE;
		edge = WEATHER_FAIR_MUTATED_EDGE;
		return;
	}
	core = WEATHER_FAIR_COVER_CORE;
	edge = WEATHER_FAIR_COVER_EDGE;
}


float IonStormClass::Render_Cloud_Cover(void)
{
	return static_cast<float>(std::clamp(CloudLevel, 0, 1024)) / 1024.0f;
}


bool IonStormClass::Render_Is_Mutated(void)
{
	return Atmo_Env() == Atmosphere::ENV_MUTATED;
}


/// <summary>
/// Render-only: dust storm strength for the GPU dust haze, 0 (none) .. 1 (full storm).
/// </summary>
float IonStormClass::Render_Blizzard_Level(void)
{
	if (!Weather_Is_Snow_Theater()) {
		return 0.0f;
	}
	float atmo_rain = 0.0f, atmo_snow = 0.0f, atmo_dust = 0.0f, atmo_wind = 0.0f;
	bool atmo_blizzard = false;
	Render_Atmo_Weather(atmo_rain, atmo_snow, atmo_dust, atmo_wind, atmo_blizzard);
	float const dir_bliz = static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f;
	float const atmo_b = atmo_blizzard ? std::max(atmo_dust, atmo_snow * 0.85f) : 0.0f;
	return std::clamp(std::max(dir_bliz, atmo_b), 0.0f, 1.0f);
}


bool IonStormClass::Render_Is_Blizzard(void)
{
	return Weather_Is_Snow_Theater();
}


float IonStormClass::Render_Dust_Level(void)
{
	return static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f;
}


#define WIND_HEADING_PERIOD		(90 * TICKS_PER_SECOND)


static int Wind_Heading()
{
	int const base = Rule ? static_cast<int>(Rule->WindDirection) : -1;
	bool const active = Scen && !ScenarioInit && !Scen->IsReadingScenario && Weather_Active();
	unsigned const seed = active ? Weather_Seed() : 0;
	int const frame = active ? Frame : 0;
	if (active && _WeatherCycleModel >= 1 && _WeatherOverride == WOVR_AUTO) {
		int const k = Weather_System_Index(frame, seed);
		WeatherSystemRec const & sys = _Systems[k];
		int const prev_type = (k > 0) ? _Systems[k - 1].Type : sys.Type;
		int const ramp_t = Weather_Smooth(((frame - sys.Start) * 1024) / WEATHER_RAMP_FRAMES);
		return WeatherWind::Heading_Frontal(base, seed, frame, WIND_HEADING_PERIOD, sys.Type, prev_type, ramp_t);
	}
	return WeatherWind::Heading(base, seed, frame, WIND_HEADING_PERIOD);
}

int IonStormClass::Sim_Wind_Direction()
{
	return WeatherWind::Facing(Wind_Heading());
}

int IonStormClass::Render_Birds_Mode(void)
{
	return _BirdsOverride;
}


void IonStormClass::Render_Base_Wind(float & east, float & north)
{
	int base = Rule ? static_cast<int>(Rule->WindDirection) : -1;
	if (base < 0 || base >= 8) base = 2;
	float const angle = static_cast<float>(base * 1024) * (6.28318530718f / 8192.0f);
	east = std::sin(angle);
	north = std::cos(angle);
}

/// <summary>
/// The wind as it is drawn: the heading of Wind_Heading, so that dust, smoke and rain go where the compass and the
/// simulation say, with the part of the frame that has passed.
/// </summary>
void IonStormClass::Render_Wind(float & east, float & north)
{
	int const base = Rule ? static_cast<int>(Rule->WindDirection) : -1;
	bool const active = Scen && !ScenarioInit && !Scen->IsReadingScenario && Weather_Active();
	double const frame_f = active ? (static_cast<double>(Frame) + static_cast<double>(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f))) : 0.0;
	unsigned const seed = active ? Weather_Seed() : 0;
	double heading = WeatherWind::Heading_Float(base, seed, frame_f, WIND_HEADING_PERIOD);
	if (active && _WeatherCycleModel >= 1 && _WeatherOverride == WOVR_AUTO) {
		int const k = Weather_System_Index(Frame, seed);
		int const type = _Systems[k].Type;
		int const ramp_t = Weather_Smooth(((Frame - _Systems[k].Start) * 1024) / WEATHER_RAMP_FRAMES);
		heading += WeatherWind::Frontal_Shift(type, (k > 0) ? _Systems[k - 1].Type : type, ramp_t);
	}
	double const angle = heading * (6.283185307179586 / 8192.0);
	east = static_cast<float>(std::sin(angle));
	north = static_cast<float>(std::cos(angle));
}


/// Smooth 1D value noise 0..1 at t, one hashed knot per unit; deterministic from the seed.
static float Wind_Noise(float t, unsigned seed, unsigned salt)
{
	float const k0 = std::floor(t);
	float const f = t - k0;
	float const s = f * f * (3.0f - 2.0f * f);
	int const i0 = static_cast<int>(k0);
	float const a = static_cast<float>(Weather_Hash(seed, static_cast<unsigned>(i0), salt) & 0xFFFFu) / 65535.0f;
	float const b = static_cast<float>(Weather_Hash(seed, static_cast<unsigned>(i0 + 1), salt) & 0xFFFFu) / 65535.0f;
	return a + (b - a) * s;
}


/// <summary>
/// Render-only: the light wind storm, 0 (calm, most of the time) .. 1 (strongest gust of the
/// strongest spell). A pure function of the game frame, the weather seed (scenario name and the
/// session seed, the same on every peer), the scenario's [Weather] section and the director's
/// own derived levels, so every player sees the same wind and nothing is saved or sent. A spell
/// lasts 2.5 to 5 minutes (Yes: 2.5 to 4), swells in and out over 30 s, and inside it the level
/// rises and falls in gusts of several seconds. In Auto mode a spell starts in about 40 percent of
/// 9 minute epochs, and only while the weather is unpinned; Yes gives one in every 6 minute epoch
/// under any weather; Always blows without a break; No never. Off with the lobby's Active weather
/// rule. An ion storm or dust storm takes over from it (it fades out as their level rises).
/// </summary>
float IonStormClass::Render_Wind_Storm(void)
{
	static int cache_frame = -1;
	static float cache_alpha = -1.0f;
	static int cache_key = -1;
	static float cache_value = 0.0f;
	static float cache_peak = 0.0f;

	_WindStormPeak = 0.0f;
	// Nothing draws it on the CPU fallback (classic view, frame checksums), so it is not heard there either.
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario || _WindStormMode == WINDSTORM_NO || !Ion_Grade_Possible()) {
		return 0.0f;
	}
	if (_WindStormMode == WINDSTORM_AUTO && _WeatherOverride != WOVR_AUTO) {
		return 0.0f;
	}
	if (!Weather_Active()) {
		return 0.0f;
	}
	float const alpha = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	int const frame = std::max(static_cast<int>(Frame), 0);
	int const key = (static_cast<int>(_WindStormMode) << 24) | (static_cast<int>(_WeatherOverride) << 16) | (std::clamp(IonLevel, 0, 1024) >> 3) | ((std::clamp(DustLevel, 0, 1024) >> 4) << 8);
	if (cache_frame == frame && cache_alpha == alpha && cache_key == key) {
		_WindStormPeak = cache_peak;
		return cache_value;
	}

	unsigned const seed = Weather_Seed();
	float spell = 0.0f;
	if (_WindStormMode == WINDSTORM_ALWAYS) {
		spell = 0.85f;
	} else {
		bool const often = (_WindStormMode == WINDSTORM_YES);
		int const epoch_len = (often ? 6 : 9) * TICKS_PER_MINUTE;
		int const chance = often ? 100 : 25;
		int const len_lo = (5 * TICKS_PER_MINUTE) / 2;
		int const len_hi = (often ? 4 : 5) * TICKS_PER_MINUTE;
		int const lead = 45 * TICKS_PER_SECOND;
		unsigned const epoch = static_cast<unsigned>(frame / epoch_len);
		unsigned const h = Weather_Hash(seed, epoch, 0x71D5u);
		if (static_cast<int>(h % 100u) < chance) {
			int const length = len_lo + static_cast<int>((h >> 8) % static_cast<unsigned>(len_hi - len_lo + 1));
			int const offset = lead + static_cast<int>((h >> 16) % static_cast<unsigned>(epoch_len - length - lead + 1));
			int const u = frame % epoch_len - offset;
			if (u >= 0 && u < length) {
				float const ramp = static_cast<float>(30 * TICKS_PER_SECOND);
				float const t = std::clamp(static_cast<float>(std::min(u, length - u)) / ramp, 0.0f, 1.0f);
				float const strength = 0.60f + 0.40f * static_cast<float>((h >> 24) & 0xFFu) / 255.0f;
				spell = strength * t * t * (3.0f - 2.0f * t);
			}
		}
	}

	float level = 0.0f;
	float peak = 0.0f;
	if (spell > 0.0f) {
		float const ft = static_cast<float>(frame) + alpha;
		float const g = 0.65f * Wind_Noise(ft / 225.0f, seed, 0x6057u) + 0.35f * Wind_Noise(ft / 95.0f + 11.0f, seed, 0x6058u);
		float const u = std::clamp((g - 0.30f) / 0.50f, 0.0f, 1.0f);
		float const gust = u * u * (3.0f - 2.0f * u);
		int const dust = Render_Is_Blizzard() ? 0 : std::clamp(DustLevel, 0, 1024);
		float const other = static_cast<float>(std::max(std::clamp(IonLevel, 0, 1024), dust)) / 1024.0f;
		peak = spell * (1.0f - other);
		level = peak * (0.30f + 0.55f * gust);
	}

	cache_frame = frame;
	cache_alpha = alpha;
	cache_key = key;
	cache_value = level;
	cache_peak = peak;
	_WindStormPeak = peak;
	return level;
}


/// <summary>
/// Render-only: the light wind storm's level without its gusts (the spell's swell, at least
/// Render_Wind_Storm). Particle counts follow this, so a lull fades them rather than removing them mid-flight.
/// </summary>
float IonStormClass::Render_Wind_Storm_Peak(void)
{
	Render_Wind_Storm();
	return _WindStormPeak;
}


float IonStormClass::Render_Storm_Darkness(void)
{
	static float ion_ease = 0.0f;
	static int ion_frame = -1;
	int const frame = static_cast<int>(Frame);
	float const ion_target = (Scen != NULL && !ScenarioInit && Is_Ion_Storm_Active()) ? 1.0f : 0.0f;
	if (ion_frame < 0 || frame < ion_frame || frame - ion_frame > TICKS_PER_SECOND * 10) {
		ion_ease = ion_target;
	} else if (frame > ion_frame) {
		float const step = static_cast<float>(frame - ion_frame) / static_cast<float>(TICKS_PER_SECOND * 3);
		ion_ease += std::clamp(ion_target - ion_ease, -step, step);
	}
	ion_frame = frame;
	float const precip = std::clamp(static_cast<float>(PrecipLevel) / 700.0f, 0.0f, 1.0f);
	return std::clamp(std::max({ ion_ease, precip, Render_Dust_Level() }), 0.0f, 1.0f);
}


int IonStormClass::Render_Night_Level(void)
{
	return std::clamp(1024 - DaylightLevel, 0, 1024);
}


/// By the clock, or by the map's own light where none runs.
int IonStormClass::Night_Lamp_Level(void)
{
	if (Day_Night_Clock_Runs() && _DayNightEnabled && _DayLengthFrames > 0) {
		return Render_Night_Level();
	}
	return TerrainLight::Night_Of_Ambient(Scen != NULL ? Scen->CurrentAmbientLight : 100);
}


/// <summary>
/// Render-only floor for an object's draw brightness, so units stay readable at night. The floor
/// rises with the night from 0 to 55% of the authored scenario ambient, so by day nothing
/// changes and at full night (world at ~37%) units are drawn at no less than 55%. Brighter
/// values (light sources, flashes) pass through untouched.
/// </summary>
int IonStormClass::Night_Object_Brightness(int brightness)
{
	if (Scen == NULL || !_DayNightEnabled) {
		return brightness;
	}
	int const night = Render_Night_Level();
	if (night <= 0) {
		return brightness;
	}
	int const reference = Weather_Hourly() ? Weather_Reference(Scen->AmbientLight) : Scen->AmbientLight;
	int const authored = (NORMAL_LIGHT * std::clamp(reference, 0, 200)) / 100;
	int const floor = (authored * 55 / 100) * night / 1024;
	return std::max(brightness, floor);
}


// Render-only: the ion storm's exposure gain the atmosphere pass last drew the picture with, 1 without a storm.
static float _IonExposureShown = 1.0f;


/// <summary>
/// Render-only: how many times brighter a surface is drawn at the reference daylight than now, from the
/// ambient in force against the reference (the hour table's, or the map's own). With object true, the
/// night floor of Night_Object_Brightness is taken into account, as technos are drawn with it.
/// An ion storm's exposure counts as ambient: the picture is shown that much brighter than its cells are lit.
/// Clamped to 1 .. 3.
/// </summary>
float IonStormClass::Render_Night_Headroom(bool object)
{
	if (Scen == NULL) {
		return 1.0f;
	}
	int const reference = Weather_Hourly() ? Weather_Reference(Scen->AmbientLight) : Scen->AmbientLight;
	float now = std::max(Weather_Shown_Ambient(), 1.0f) * std::max(_IonExposureShown, 1.0f);
	if (object && _DayNightEnabled) {
		now = std::max(now, static_cast<float>(std::clamp(reference, 0, 200)) * 0.55f * static_cast<float>(Render_Night_Level()) / 1024.0f);
	}
	return std::clamp(static_cast<float>(reference) / now, 1.0f, 3.0f);
}


/// <summary>
/// Render-only: per channel, the daylight tint over the tint the drawers apply now (the hour table's
/// moonlight and storm tints are percent multipliers on the colour), clamped to 0.5 .. 2. 1 without a tint.
/// </summary>
void IonStormClass::Render_Night_Tint(float rgb[3])
{
	rgb[0] = rgb[1] = rgb[2] = 1.0f;
	if (Scen == NULL) {
		return;
	}
	bool const hourly = Weather_Hourly();
	bool const kept = hourly && Weather_Keeps_Map_Light();
	int const day[3] = {
		kept ? _AuthoredTint[0] : (hourly ? 100 : _TintBaseR),
		kept ? _AuthoredTint[1] : (hourly ? 100 : _TintBaseG),
		kept ? _AuthoredTint[2] : (hourly ? 100 : _TintBaseB)
	};
	int const now[3] = { Scen->RedTint, Scen->GreenTint, Scen->BlueTint };
	for (int c = 0; c < 3; c++) {
		rgb[c] = std::clamp(static_cast<float>(std::max(day[c], 1)) / static_cast<float>(std::max(now[c], 1)), 0.5f, 2.0f);
	}
}


/// <summary>
/// Render-only: per channel, what the finished picture makes of a bright light, from the environment's grade of this hour (atmosphere.h NightTint
/// and NightSun; fs_worldfx_scene.sc). A light that is to be seen in its own colour is drawn in it over this.
/// </summary>
void IonStormClass::Render_Bright_Tint(float rgb[3])
{
	Atmosphere::State const & now = Atmo_State();
	float const luma = std::max(0.299f * now.GradeSun[0] + 0.587f * now.GradeSun[1] + 0.114f * now.GradeSun[2], 0.1f);
	for (int c = 0; c < 3; c++) {
		rgb[c] = std::clamp(now.WorldTint[c] * (1.0f + (now.GradeSun[c] / luma - 1.0f) * now.GradeMix), 0.25f, 4.0f);
	}
}


/// <summary>
/// Builds a 565 brighten table for a flash level (1..16) toward a 565 target colour. Rebuilt only
/// when the level or the target changes.
/// </summary>
static uint16_t const * Weather_Flash_LUT(int level, int tr, int tg, int tb)
{
	static uint16_t _lut[65536];
	static int _lut_key = -1;
	int const key = (level << 16) | (tr << 11) | (tg << 5) | tb;
	if (key != _lut_key) {
		int const k = (level * 100) / 16;		// Up to ~39% of the way to the target (was 59%; V5, two thirds).
		for (int p = 0; p < 65536; p++) {
			int const r = (p >> 11) & 0x1F;
			int const g = (p >> 5) & 0x3F;
			int const b = p & 0x1F;
			int const nr = r + (((tr - r) * k) >> 8);
			int const ng = g + (((tg - g) * k) >> 8);
			int const nb = b + (((tb - b) * k) >> 8);
			_lut[p] = static_cast<uint16_t>((std::clamp(nr, 0, 31) << 11) | (std::clamp(ng, 0, 63) << 5) | std::clamp(nb, 0, 31));
		}
		_lut_key = key;
	}
	return _lut;
}


/// <summary>
/// Is the cell under a world lepton point inside the playable map and not shrouded? The same
/// test the 16 px CPU mask makes per tile, made per particle for the GPU layer (whose soft
/// edge then comes from the shroud overlay, per pixel).
/// </summary>
static bool Weather_Cell_Clear(float x, float y)
{
	if (x < 0.0f || y < 0.0f) return false;
	int const cx = static_cast<int>(x) / CELL_LEPTON;
	int const cy = static_cast<int>(y) / CELL_LEPTON;
	if (cx >= MAP_CELL_W || cy >= MAP_CELL_H) return false;
	Cell const c(cx, cy);
	if (!Map.In_Local_Radar(c, false) && !EdgeScenery::Shows(c)) return false;
	return !Map.Is_Shrouded_Apparent(Map[c].Cell_Coord());
}


/// <summary>
/// Advances one drop or flake by dt: it falls in world space until it meets its surface; rain
/// then splashes (where visible) and respawns, a snow flake lies there a moment, fading. Returns
/// false when the view scrolled away from it (it is killed and respawns in view next frame).
/// Shared by the CPU and GPU paths.
/// </summary>
static void Weather_Spawn_Splash(float x, float y, float z, bool roof)
{
	WeatherSplash & s = _WeatherSplashes[_SplashRing.Take(MAX_WEATHER_SPLASHES)];
	s.X = x;
	s.Y = y;
	s.Z = z;
	uint8_t skind = roof ? 1 : 0;
	if (!roof) {
		Cell const sc = Coord(static_cast<int>(x), static_cast<int>(y), 0).As_Cell();
		if (Map.Is_Valid(sc)) {
			CellClass const & cell = Map[sc];
			LandType const lt = cell.Land_Type();
			if (lt == LAND_WATER) {
				skind = 2;
			} else if (lt == LAND_ROAD || lt == LAND_ROCK || lt == LAND_WALL || lt == LAND_TUNNEL) {
				skind = 1;
			} else if (Scen != NULL && Scen->Theater == THEATER_TOKYO && lt != LAND_ICE
				&& cell.ITType >= ISOTILE_FIRST && cell.ITType < IsometricTileTypes.Count()
				&& IsometricTileTypes[cell.ITType] != NULL && !IsometricTileTypes[cell.ITType]->IsAllowBuilding) {
				skind = 1;
			}
		}
	}
	s.SurfaceKind = skind;
	s.Roof = roof;
	s.Age = 0.0f;
	s.Active = true;
}

static bool Weather_Advance_Particle(WeatherParticle & p, int w, int h, bool snow, float dt, bool gpu)
{
	float const zpx = Weather_ZPix();
	if (!p.Live) {
		Weather_Spawn_Particle(p, w, h, snow, true);
	}

	if (p.Settle > 0.0f) {
		p.Settle -= dt;
		if (p.Settle <= 0.0f) {
			Weather_Spawn_Particle(p, w, h, snow, false);
		}
	} else {
		p.Z -= p.Speed * dt;
		if (snow) {
			p.Phase += dt * 1.6f;
		}
		if (p.Z <= p.Surface) {
			p.Z = p.Surface;
			if (snow) {
				p.SettleLife = 0.5f + static_cast<float>(Weather_Render_Random(700)) / 1000.0f;
				p.Settle = p.SettleLife;
			} else {
				float lsx, lrow;
				Weather_Project_Ground(p.X, p.Y, lsx, lrow);
				bool const visible = gpu
					? Weather_Cell_Clear(p.X, p.Y)
					: Weather_Visible(static_cast<int>(lsx), static_cast<int>(lrow - p.Surface * zpx));
				if (visible) {
					Weather_Spawn_Splash(p.X, p.Y, p.Surface, p.Roof);
				}
				Weather_Spawn_Particle(p, w, h, snow, false);
			}
		}
	}

	float const max_ground_row = static_cast<float>(h) + (snow ? WEATHER_SNOW_FALL_PX : WEATHER_RAIN_FALL_PX) * 1.6f + 80.0f;
	float sx, ground_row;
	Weather_Project_Ground(p.X, p.Y, sx, ground_row);
	float const side = gpu ? 260.0f : 60.0f;
	if (sx < -side || sx > static_cast<float>(w) + side || ground_row < -60.0f || ground_row > max_ground_row) {
		p.Live = false;
		return false;
	}
	return true;
}


/*
 * GPU weather layer vertices (GPU path of Weather_Render), composite surface pixels.
 */
static std::vector<GpuWeatherVertex> _WxAlpha;
static std::vector<GpuWeatherVertex> _WxAdd;

/*
 * GPU look values (screen pixels at the native resolution; colours 0..1). See weather_audit.md.
 */
static const float WEATHER_RAIN_DROPS = 3600.0f;				// Drops in view at full precipitation, 4K view.
static const float WEATHER_RAIN_R = 172.0f;					// Drop colour by day (0..255) ...
static const float WEATHER_RAIN_G = 186.0f;
static const float WEATHER_RAIN_B = 212.0f;					// ... times 0.30 + 0.70 x ambient.
static const float WEATHER_RAIN_ALPHA_LIGHT = 0.42f;			// Head opacity, light rain ...
static const float WEATHER_RAIN_ALPHA_HEAVY = 0.58f;			// ... heavy rain; the tail fades to 0.
static const float WEATHER_RAIN_HALF_WIDTH_LIGHT = 0.60f;		// Half width in px (anti-aliased).
static const float WEATHER_RAIN_HALF_WIDTH_HEAVY = 0.85f;
static const float WEATHER_RAIN_SLANT_LIGHT = 0.16f;			// Px across per px down, times the wind's screen x.
static const float WEATHER_RAIN_SLANT_HEAVY = 0.30f;
static const float WEATHER_GPU_SPLASH_LIFE = 0.24f;			// Dot 50 ms, then a 2:1 ring 1.8 -> 4.5 px.
static const float WEATHER_SNOW_FLAKES = 2600.0f;				// Flakes in view at full snowfall, 4K view.
static const float WEATHER_SNOW_RADIUS_S = 1.3f;				// 60% of flakes ...
static const float WEATHER_SNOW_RADIUS_M = 2.0f;				// 30% ...
static const float WEATHER_SNOW_RADIUS_L = 2.8f;				// 10%.
static const float WEATHER_SNOW_ALPHA = 0.90f;
static const float WEATHER_SNOW_DRIFT = 0.55f;				// Px downwind per px fallen.
static const float WEATHER_SNOW_SWAY = 5.0f;					// Sideways sway amplitude, px.
static const float WEATHER_BLIZZARD_DRIFT = 1.7f;			// Blizzard: px downwind per px fallen (near-horizontal snow) ...
static const float WEATHER_BLIZZARD_FALL = 1.7f;			// ... flakes falling this much faster ...
static const float WEATHER_BLIZZARD_DENSITY = 1.35f;			// ... and this much denser.
static const float WEATHER_WIND_SNOW_SHARE = 0.45f;			// Light wind storm (b36): falling snow takes this share of the blizzard's drift, fall speed and density at a full gust.
static const float WEATHER_WIND_RAIN_LEAN = 0.9f;			// Rain leans this much further at a full gust.
static const float WEATHER_WIND_DUST_SHARE = 0.5f;			// The dust effects (sand streaks, debris, puffs, leaves; powder in snow) run at this share of a full dust storm at a full gust.
static const float WEATHER_SPORE_RADIUS = 1.1f;				// Mote radius in world pixels (soft additive; was 3.0 at every resolution) ...
static const float WEATHER_SPORE_GAIN = 0.85f;				// ... and strength at full opacity (was 0.60: smaller motes, more of them),
static const float WEATHER_SPORE_HALO_RADIUS = 2.4f;			// with a faint halo (was 7.0 and 0.10).
static const float WEATHER_SPORE_HALO_GAIN = 0.14f;
static const float WEATHER_SPORE_FADE_IN = 1.0f;				// Seconds fading in and out (the classic view's are 0.5 and 1.0; these motes live twice as long).
static const float WEATHER_SPORE_FADE_OUT = 2.0f;
static const int WEATHER_FLASH_RISE_MS = 35;					// Flash envelope: linear rise ...
static const int WEATHER_FLASH_FADE_MS = 420;				// ... then (1 - u)^2.
static const float WEATHER_FLASH_NEAR = 0.40f;				// Gain at the strike (or everywhere) per unit strength.
static const float WEATHER_FLASH_FAR_SHARE = 0.35f;			// Gain away from a strike, share of the near gain.
static const float WEATHER_FLASH_RADIUS = 1100.0f;			// Strike glow radius, px (2:1 ellipse, exp(-2.2 r^2)).
static const float WEATHER_WET_R = 0.12f;					// V9 wet ground at full wetness: darken red 12%,
static const float WEATHER_WET_G = 0.10f;					// green 10%,
static const float WEATHER_WET_B = 0.05f;					// blue 5% (a cool, darker, wet look).
static const int WEATHER_SAND_MAX = 5600;					// V11 sand streaks at a full dust storm (4x cap).
static const float WEATHER_SAND_ALPHA = 0.105f;				// (The dust veil cap itself is in bgfxbackend.cpp.)

/*
 * V11 sand streaks: wind-blown grit near the ground in a dust storm, world-anchored, render-only.
 */
struct SandStreak {
	float X;			// World leptons.
	float Y;
	float Lift;			// Pixels above the ground.
	float Speed;		// Leptons per second, downwind.
	float Age;
	float Life;
	float Len;			// Pixels.
	float Ride;			// Section 9: height it rides at (leptons, eased over what stands in its way).
	float Cross;		// Section 9: crosswind speed share while it is turned aside by an obstacle.
	float Side;			// Which way it is turned aside (+1 / -1).
	bool Live;
};
static SandStreak _Sand[WEATHER_SAND_MAX];
static int _SandEnd = 0;				// No streak at or past it is live.

/*
 * Section 9 (weather_audit.md): the dust storm meets what is in its way. Render-only; every value
 * is a look value. Heights are leptons, screen sizes pixels at the native resolution, speeds
 * leptons per second along the ground unless marked px/s, rates per second at a full storm.
 */
static const float WEATHER_SAND_LOOKAHEAD = 256.0f;			// The stream looks one cell downwind ...
static const float WEATHER_SAND_RISE_RATE = 9.0f;			// ... and lifts toward what stands there (1/s) ...
static const float WEATHER_SAND_FALL_RATE = 2.2f;			// ... and settles back slowly behind it (1/s): the lee.
static const float WEATHER_SAND_LIFT_SHARE = 0.85f;			// Share of the step ahead it climbs before reaching it.
static const float WEATHER_SAND_SPLIT = 0.45f;				// Crosswind speed share while the way ahead is blocked ...
static const float WEATHER_SAND_CROSS_DECAY = 3.0f;			// ... fading once it is clear (1/s).
static const float WEATHER_SAND_BLOCK_STEP = 1.5f;			// A step of this many levels ahead counts as blocking.
static const float WEATHER_SAND_LEE_CALM = 0.55f;			// Opacity taken off at most in the lee ...
static const float WEATHER_SAND_LEE_LEVELS = 3.0f;			// ... reached this many levels above the ground under it.
static const int WEATHER_MOTE_MAX = 1440;					// Tumbling debris motes in view at a full storm.
static const float WEATHER_MOTE_ALPHA = 0.36f;
static const int WEATHER_BIT_MAX = 4096;					// Puffs, grit, leaves and crystal glints (one pool).
static const float WEATHER_PUFF_RATE = 1.6f;				// Windward puffs per cell of a building's face.
static const float WEATHER_PUFF_ALPHA = 0.20f;
static const float WEATHER_UNIT_WISP_RATE = 0.5f;			// Windward wisps off a standing vehicle.
static const float WEATHER_GRIT_RATE = 14.0f;				// Grit streaks off a vehicle at full speed ...
static const float WEATHER_GRIT_ALPHA = 0.20f;
static const float WEATHER_KICK_RATE = 4.0f;				// ... and ground puffs it kicks up.
static const float WEATHER_KICK_ALPHA = 0.16f;
static const float WEATHER_FULL_SPEED = 20.0f;				// Leptons per game frame counted as full speed.
static const float WEATHER_LEAF_RATE = 1.0f;				// Leaves off a tree (flammable terrain object).
static const float WEATHER_LEAF_ALPHA = 0.75f;
static const float WEATHER_GLINT_RATE = 0.6f;				// Crystal glints off a visible Tiberium cell.
static const float WEATHER_GLINT_GAIN = 0.45f;

struct DustMote {
	float X, Y;			// Leptons.
	float Ride, Cross, Side;
	float Speed;
	float Age, Life;
	float Phase, PhaseRate;	// Tumble: hops of |sin(phase)| x Hop px.
	float Hop;
	float Size;
	bool Live;
};
static DustMote _Motes[WEATHER_MOTE_MAX];
static int _MoteEnd = 0;				// No mote at or past it is live.

enum DustBitKind : uint8_t {
	DUST_PUFF,			// Soft sandy disc rising up a windward face and spilling downwind.
	DUST_GRIT,			// Short streak streaming off a moving vehicle.
	DUST_LEAF,			// Fluttering leaf blown off a tree.
	DUST_GLINT			// Additive crystal mote blown off a Tiberium field.
};

struct DustBit {
	float X, Y;			// Ground position, leptons.
	float Base;			// Height under it, leptons (ridden over obstacles for grit and leaves).
	float Lift;			// Pixels above Base.
	float VX, VY;		// Leptons per second.
	float VLift;		// Pixels per second (up).
	float Age, Life;
	float Size0, Size1;	// Pixels (radius, or streak length for grit).
	float Alpha;
	float Phase;
	float Cross, Side;
	float R, G, B;
	DustBitKind Kind;
	bool Live;
};
static DustBit _Bits[WEATHER_BIT_MAX];
static LiveSpan::Ring _BitRing;		// The bits written last: every live one is in its window.

/*
 * Moving vehicles, by pointer (never dereferenced from here): where each stood when game time last
 * advanced and how fast it went, so grit streams only off vehicles that are moving.
 */
struct DustMover {
	int X, Y;
	int Frame;
	float Speed;		// Leptons per game frame.
	int Seen;			// Frame it was last looked at.
};
static std::unordered_map<void const *, DustMover> _Movers;

static inline float Dust_Random(float lo, float hi)
{
	return lo + (hi - lo) * static_cast<float>(Weather_Render_Random(10001)) / 10000.0f;
}

/// How many of something happening rate times a second to make over dt: whole ones plus a chance
/// for the rest. dt is 0 while the game is paused, so nothing spawns then.
static int Dust_Spawn_Count(float rate, float dt)
{
	float const n = std::max(rate * dt, 0.0f);
	int k = static_cast<int>(n);
	if (static_cast<float>(Weather_Render_Random(10000)) < (n - static_cast<float>(k)) * 10000.0f) {
		k++;
	}
	return k;
}

/// Drops every sand streak, mote and dust particle and the vehicle movement memory (new scenario, load).
static void Dust_Reset(void)
{
	for (int i = 0; i < WEATHER_SAND_MAX; i++) {
		_Sand[i].Live = false;
	}
	for (int i = 0; i < WEATHER_MOTE_MAX; i++) {
		_Motes[i].Live = false;
	}
	for (int i = 0; i < WEATHER_BIT_MAX; i++) {
		_Bits[i].Live = false;
	}
	_BitRing.Reset();
	_SandEnd = 0;
	_MoteEnd = 0;
	_Movers.clear();
}

static DustBit & Dust_Alloc_Bit(DustBitKind kind)
{
	DustBit & b = _Bits[_BitRing.Take(WEATHER_BIT_MAX)];
	b = DustBit{};
	b.Kind = kind;
	b.Live = true;
	return b;
}

/// <summary>
/// Section 9: eases a wind-borne particle's riding height (leptons) over what stands in its way.
/// It looks a cell downwind: a building's roof or a rise there pulls it up quickly (so it climbs
/// the windward face before reaching it), and behind the obstacle it settles back slowly (the
/// lee). While the way ahead is blocked by a step of WEATHER_SAND_BLOCK_STEP levels or more it is
/// also pushed across the wind to its side, so a stream splits around a building. Returns the
/// height of the ground or roof under it. Read-only map queries.
/// </summary>
static float Dust_Ride(float x, float y, float dxl, float dyl, float dt, float & ride, float & cross, float side)
{
	float here = 0.0f;
	float ahead = 0.0f;
	bool roof = false;
	Weather_Surface_At(x, y, here, roof);
	Weather_Surface_At(x + dxl * WEATHER_SAND_LOOKAHEAD, y + dyl * WEATHER_SAND_LOOKAHEAD, ahead, roof);
	float const step = ahead - here;
	float const target = here + WEATHER_SAND_LIFT_SHARE * std::max(step, 0.0f);
	float const k = (target > ride)
		? 1.0f - std::exp(-WEATHER_SAND_RISE_RATE * dt)
		: 1.0f - std::exp(-WEATHER_SAND_FALL_RATE * dt);
	ride += (target - ride) * k;
	ride = std::max(ride, here);
	if (step >= WEATHER_SAND_BLOCK_STEP * static_cast<float>(LEVEL_LEPTON_H)) {
		cross += (side * WEATHER_SAND_SPLIT - cross) * (1.0f - std::exp(-WEATHER_SAND_RISE_RATE * dt));
	} else {
		cross *= std::exp(-WEATHER_SAND_CROSS_DECAY * dt);
	}
	return here;
}

/// Opacity left in the lee: the higher a stream rides over the ground under it, the calmer.
static inline float Dust_Lee(float ride, float here)
{
	float const lee = std::clamp((ride - here) / (WEATHER_SAND_LEE_LEVELS * static_cast<float>(LEVEL_LEPTON_H)), 0.0f, 1.0f);
	return 1.0f - WEATHER_SAND_LEE_CALM * lee;
}

/// May something at this point emit dust? In the playable map, not shrouded, and not fogged (a
/// fogged object is the player's memory of it; nothing there may move or give itself away).
static bool Dust_Emitter_Clear(Coord const & c)
{
	if (!Weather_Cell_Clear(static_cast<float>(c.X), static_cast<float>(c.Y))) {
		return false;
	}
	if (Scen != NULL && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
		return false;
	}
	return true;
}

static const float WEATHER_ION_EASE_FRAMES = static_cast<float>(TICKS_PER_SECOND);	// Ion grade in/out time constant.
static const float WEATHER_MOON_GRADE_TINT = 0.5f;		// Share of the moon's colour (lunar.h Tint) the night picture takes.

static inline void Wx_Push(std::vector<GpuWeatherVertex> & out, float x, float y, float u, float v, float k0, float k1, float k2, float k3, float r, float g, float b, float a)
{
	out.push_back(GpuWeatherVertex{ x, y, u, v, k0 + _WxDepthCode, k1, k2, k3, r, g, b, a });
}

/// A soft anti-aliased streak from the head (hx, hy) back to the tail (tx, ty): half width hw
/// pixels, opacity a at the head falling to a * tail at the tail.
static void Wx_Streak(std::vector<GpuWeatherVertex> & out, float hx, float hy, float tx, float ty, float hw, float tail, float r, float g, float b, float a)
{
	float dx = hx - tx;
	float dy = hy - ty;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.5f || a <= 0.004f) return;
	dx /= len;
	dy /= len;
	float const nx = -dy;
	float const ny = dx;
	float const wd = hw + 1.0f;
	float const ex = hx + dx;			// One pixel past the head for its soft cap.
	float const ey = hy + dy;
	float const v0 = -1.0f / len;
	Wx_Push(out, ex + nx * wd, ey + ny * wd,  wd, v0,   0.0f, hw, len, tail, r, g, b, a);
	Wx_Push(out, ex - nx * wd, ey - ny * wd, -wd, v0,   0.0f, hw, len, tail, r, g, b, a);
	Wx_Push(out, tx - nx * wd, ty - ny * wd, -wd, 1.0f, 0.0f, hw, len, tail, r, g, b, a);
	Wx_Push(out, tx + nx * wd, ty + ny * wd,  wd, 1.0f, 0.0f, hw, len, tail, r, g, b, a);
}

/// A streak with a soft cross-section, a round head and a tapering tail (kind 7): the shape of weather
/// particles. Half width hw pixels, opacity a at the head falling to a * tail at the tail.
static void Wx_Soft_Streak(std::vector<GpuWeatherVertex> & out, float hx, float hy, float tx, float ty, float hw, float tail, float r, float g, float b, float a)
{
	float dx = hx - tx;
	float dy = hy - ty;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.5f || a <= 0.004f) return;
	dx /= len;
	dy /= len;
	float const nx = -dy;
	float const ny = dx;
	float const wd = hw + 1.0f;
	float const ex = hx + dx * wd;		// The round head reaches this far past the head point.
	float const ey = hy + dy * wd;
	float const v0 = -wd / len;
	Wx_Push(out, ex + nx * wd, ey + ny * wd,  wd, v0,   7.0f, hw, len, tail, r, g, b, a);
	Wx_Push(out, ex - nx * wd, ey - ny * wd, -wd, v0,   7.0f, hw, len, tail, r, g, b, a);
	Wx_Push(out, tx - nx * wd, ty - ny * wd, -wd, 1.0f, 7.0f, hw, len, tail, r, g, b, a);
	Wx_Push(out, tx + nx * wd, ty + ny * wd,  wd, 1.0f, 7.0f, hw, len, tail, r, g, b, a);
}

/// A soft irregular blob (kind 8, or 9 for a bank lying on the ground, which fades softly against what stands
/// up out of its ground instead of being cut by it): core is the solid share of the radius, seed bends its
/// outline and irregularity (0 .. 0.6) says how much. The quad is larger than the radii so the ragged edge fits.
static void Wx_Wisp(std::vector<GpuWeatherVertex> & out, float cx, float cy, float rx, float ry, float core, float seed, float irregularity, float r, float g, float b, float a, float kind = 8.0f)
{
	if (rx < 0.2f || ry < 0.1f || a <= 0.004f) return;
	float const irr = std::clamp(irregularity, 0.0f, 0.6f);
	float const reach = Atmosphere::Wisp_Reach(irr);
	float const ex = rx * reach + 1.5f;
	float const ey = ry * reach + 1.5f;
	float const ux = ex / rx;
	float const uy = ey / ry;
	Wx_Push(out, cx - ex, cy - ey, -ux, -uy, kind, core, seed, irr, r, g, b, a);
	Wx_Push(out, cx + ex, cy - ey,  ux, -uy, kind, core, seed, irr, r, g, b, a);
	Wx_Push(out, cx + ex, cy + ey,  ux,  uy, kind, core, seed, irr, r, g, b, a);
	Wx_Push(out, cx - ex, cy + ey, -ux,  uy, kind, core, seed, irr, r, g, b, a);
}

/// A gaussian point of light (kind 6) of radius rx by ry, at full strength in the middle.
static void Wx_Point(std::vector<GpuWeatherVertex> & out, float cx, float cy, float rx, float ry, float r, float g, float b, float a)
{
	if (rx < 0.2f || ry < 0.1f || a <= 0.004f) return;
	float const ex = rx + 1.5f;
	float const ey = ry + 1.5f;
	float const ux = ex / rx;
	float const uy = ey / ry;
	Wx_Push(out, cx - ex, cy - ey, -ux, -uy, 6.0f, 0.0f, 0.0f, 0.0f, r, g, b, a);
	Wx_Push(out, cx + ex, cy - ey,  ux, -uy, 6.0f, 0.0f, 0.0f, 0.0f, r, g, b, a);
	Wx_Push(out, cx + ex, cy + ey,  ux,  uy, 6.0f, 0.0f, 0.0f, 0.0f, r, g, b, a);
	Wx_Push(out, cx - ex, cy + ey, -ux,  uy, 6.0f, 0.0f, 0.0f, 0.0f, r, g, b, a);
}

/// A soft disc (kind 1, param = solid core) or ring (kind 2, param = thickness), radii rx by ry.
static void Wx_Disc(std::vector<GpuWeatherVertex> & out, float cx, float cy, float rx, float ry, float kind, float param, float r, float g, float b, float a)
{
	if (rx < 0.2f || ry < 0.1f || a <= 0.004f) return;
	float const ex = rx + 1.5f;
	float const ey = ry + 1.5f;
	float const ux = ex / rx;
	float const uy = ey / ry;
	Wx_Push(out, cx - ex, cy - ey, -ux, -uy, kind, param, 0.0f, 0.0f, r, g, b, a);
	Wx_Push(out, cx + ex, cy - ey,  ux, -uy, kind, param, 0.0f, 0.0f, r, g, b, a);
	Wx_Push(out, cx + ex, cy + ey,  ux,  uy, kind, param, 0.0f, 0.0f, r, g, b, a);
	Wx_Push(out, cx - ex, cy + ey, -ux,  uy, kind, param, 0.0f, 0.0f, r, g, b, a);
}

/// <summary>
/// Visible part of a streak against the CPU depth buffer (buildings and raised terrain in front of
/// it), sampled at five points from the head (t = 0) to the tail (t = 1). Returns false when
/// nothing of it shows. zdrop < 0 means untested (roofs).
/// </summary>
static bool Weather_Trim_Streak(float hx, float hy, float tx, float ty, int zdrop, Rect const & rect, float & t0, float & t1)
{
	t0 = 0.0f;
	t1 = 1.0f;
	if (zdrop < 0) return true;
	int const n = 5;
	int first = -1;
	int last = -1;
	for (int k = 0; k < n; k++) {
		float const t = static_cast<float>(k) / static_cast<float>(n - 1);
		int const x = static_cast<int>(hx + (tx - hx) * t);
		int const y = static_cast<int>(hy + (ty - hy) * t);
		if (Weather_Depth_Pass(x, y, zdrop, rect)) {
			if (first < 0) first = k;
			last = k;
		}
	}
	if (first < 0) return false;
	t0 = (first == 0) ? 0.0f : (static_cast<float>(first) - 0.5f) / static_cast<float>(n - 1);
	t1 = (last == n - 1) ? 1.0f : (static_cast<float>(last) + 0.5f) / static_cast<float>(n - 1);
	return t1 > t0;
}

/// <summary>
/// GPU spores: the live spores as soft additive motes at their projected world position, with
/// the same visibility test, fade and twinkle as Spore_Draw.
/// </summary>
static void Spore_Emit_Gpu(float ox, float oy, Rect const & tactical_rect)
{
	for (int i = 0; i < _SporeSpan.End; i++) {
		SporeParticle const & s = _Spores[i];
		if (!s.Active) {
			continue;
		}
		Point2D pt;
		Coord const coord(static_cast<int>(s.X), static_cast<int>(s.Y), static_cast<int>(s.Z));
		if (!Debug_Map) {
			Cell const scell = coord.As_Cell();
			if (!EdgeScenery::Is_Uncovered(scell) || Map.Is_Shrouded_Apparent(coord)) {
				continue;
			}
		}
		if (TacticalMap == NULL || !TacticalMap->Coord_To_Pixel(coord, pt)) {
			continue;
		}
		float alpha = std::min(1.0f, s.Age / WEATHER_SPORE_FADE_IN);
		alpha = std::min(alpha, (s.Life - s.Age) / WEATHER_SPORE_FADE_OUT);
		alpha *= 0.85f + 0.15f * std::sin(s.Phase * 3.0f);
		alpha = std::clamp(alpha, 0.0f, 1.0f);
		if (alpha <= 0.03f) {
			continue;
		}
		float r = 130.0f / 255.0f, g = 240.0f / 255.0f, b = 130.0f / 255.0f;		// Riparius green.
		if (s.Species == 1) {
			r = 15.0f / 255.0f; g = 180.0f / 255.0f; b = 1.0f;						// Blue Tiberium.
		} else if (s.Species == 2) {
			r = 1.0f; g = 60.0f / 255.0f; b = 50.0f / 255.0f;						// Cruentus red.
		}
		float gsx = 0.0f, grow = 0.0f;
		Weather_Project_Ground(s.X, s.Y, gsx, grow);
		Weather_Tiberium_Depth(s.X, s.Y, s.Z, grow, tactical_rect);
		float const cx = ox + static_cast<float>(pt.X) + 0.5f;
		float const cy = oy + static_cast<float>(pt.Y) + 0.5f;
		Wx_Disc(_WxAdd, cx, cy, WEATHER_SPORE_HALO_RADIUS, WEATHER_SPORE_HALO_RADIUS, 1.0f, 0.0f, r, g, b, alpha * WEATHER_SPORE_HALO_GAIN);
		Wx_Disc(_WxAdd, cx, cy, WEATHER_SPORE_RADIUS, WEATHER_SPORE_RADIUS, 1.0f, 0.15f, r, g, b, alpha * WEATHER_SPORE_GAIN);
	}
	_WxDepthCode = 0.0f;
}


/*
 * Atmosphere particles (atmosphere.h): the dusting and the event of the map's environment, drawn
 * as soft motes, flakes, ash, embers, glints and streaks that live in world space like the spores.
 * Three layers (two dustings and the event) each follow their kind; a kind that leaves lets its
 * particles live out their life, so changes blend. Purely visual: their own random numbers, map
 * reads only, drawn only on the GPU weather layer, nothing in shroud, nothing fed to the simulation.
 */
struct AtmoMote {
	float X;
	float Y;
	float Z;				// Absolute height in leptons (terrain level included).
	float Surface;
	float Age;
	float Life;
	float Phase;
	float Size;				// Size factor 0.7 .. 1.5.
	float Level;			// The layer's level when it spawned.
	float Aux;				// Dust devil: orbit angle.
	float Shown;			// Banks: the share drawn, eased in at spawn and in and out at the shroud (Atmosphere::Ease_Shown).
	float Depth;			// 0 (far) .. 1 (near) depth layer.
	uint8_t Kind;
	uint8_t Layer;
	bool Roof;
	bool Live;
};

static const int MAX_ATMO = Atmosphere::ATMO_POOL;
static AtmoMote _Atmo[MAX_ATMO];
static LiveSpan::Span _AtmoSpan;		// Every live particle lies below its End: the walks stop there.
static float _AtmoBudget[3] = {0.0f, 0.0f, 0.0f};
static bool _GasIsFound = false;		// The places of the poison gas belong to the map in play.
static bool _DevilAlive = false;
static float _DevilX = 0.0f;
static float _DevilY = 0.0f;
static float _DevilAge = 0.0f;

bool IonStormClass::Render_Dust_Devil_Coord(Coord & coord)
{
	if (!_DevilAlive || _DevilAge > 80.0f) {
		return false;
	}
	int const wx = static_cast<int>(_DevilX);
	int const wy = static_cast<int>(_DevilY);
	Coord c(wx, wy, 0);
	c.Z = Map.Get_Height_GL(c);
	coord = c;
	return true;
}
static float _DevilSide = 1.0f;
static float _AtmoWindPx = 0.0f;		// Screen speed of a drift-1 particle this frame, px per second.
static float _AtmoGustK = 1.0f;
static float _AtmoSdirX = 1.0f;			// Unit screen direction of the wind on the ground.
static float _AtmoSdirY = 0.0f;
static int _AtmoQuads = 0;				// Quads the layer drew in the last frame (bench log).
static float _AtmoKeep = 1.0f;			// Share of the wanted particles the quad budget keeps (1 = all).
static bool _AtmoThinned = false;
static unsigned _AtmoFlashSecond = 0xFFFFFFFFu;
static unsigned int _AtmoFlashStart = 0;
static float _AtmoFlashGain = 0.0f;
static float _AtmoFlashRgb[3] = {1.0f, 0.92f, 0.78f};
static bool _AtmoFlashLong = false;		// A bench-forced flash holds its peak for a few frames.
static bool _AtmoFlashArcs = false;
static bool _AtmoFlashBolt = false;
static Atmosphere::Kind _AtmoFlashKind = Atmosphere::KIND_NONE;
static unsigned _AtmoFlashSeed = 0;
static int _AtmoBenchFlashFrame = -1;

static void Atmo_Reset(void)
{
	for (int i = 0; i < MAX_ATMO; i++) {
		_Atmo[i].Live = false;
	}
	_AtmoSpan.Reset();
	_AtmoBudget[0] = _AtmoBudget[1] = _AtmoBudget[2] = 0.0f;
	_GasIsFound = false;
	_DevilAlive = false;
	_AtmoFlashSecond = 0xFFFFFFFFu;
	_AtmoFlashStart = 0;
	_AtmoEpoch++;
}

/// <summary>
/// Bench only (viewdiag.cpp): the sky flash of a pinned event with flashes starts at this game frame and holds its peak
/// for a few frames, so a shot can be taken on a flash. Render-only.
/// </summary>
void IonStormClass::Bench_Force_Flash(int frame)
{
	_AtmoBenchFlashFrame = frame;
}



static inline float Atmo_Rand01(void)
{
	return static_cast<float>(Weather_Render_Random(10000)) / 10000.0f;
}


/// Starts a particle of a kind somewhere over the view. scatter gives it a random age (a field that is filling).
static void Atmo_Spawn(AtmoMote & m, int layer, Atmosphere::Kind kind, float level, int w, int h, bool scatter, float cluster_prob, float margin, float shift_cap, float zoom_scale)
{
	using namespace Atmosphere;
	KindInfo const & ki = Info(kind);
	float const zpx = std::max(Weather_ZPix(), 0.001f);
	float fall_px = 0.0f;
	if (ki.Draw == STYLE_FLAKE || ki.Draw == STYLE_ASH || ki.Draw == STYLE_LEAF) fall_px = 200.0f;
	if (ki.Draw == STYLE_RAIN) fall_px = 260.0f;
	float const edge_y = 40.0f / std::max(zoom_scale, 1.0f);
	// Cloud kinds gather around the Tiberium cells in view; banks (mist, gas) favour cells lower than the average they have met.
	bool const clustered = cluster_prob > 0.0f && _SporeSourceCount > 0 && Atmo_Rand01() < cluster_prob;
	static float bank_mean = -1.0f;
	bool roof = false;
	for (int attempt = 0; attempt < 5; attempt++) {
		if (ki.Draw == STYLE_DEVIL) {
			m.X = _DevilX;
			m.Y = _DevilY;
		} else if (clustered) {
			Coord const & c = _SporeSourceCells[std::min(static_cast<int>(Atmo_Rand01() * static_cast<float>(_SporeSourceCount)), _SporeSourceCount - 1)];
			float const reach = ki.Look.Cluster * static_cast<float>(CELL_LEPTON);
			m.X = static_cast<float>(c.X) + (Atmo_Rand01() + Atmo_Rand01() - 1.0f) * reach;
			m.Y = static_cast<float>(c.Y) + (Atmo_Rand01() + Atmo_Rand01() - 1.0f) * reach;
		} else {
			float const vx = static_cast<float>(w) * Atmo_Rand01() + (Atmo_Rand01() * 2.0f - 1.0f) * margin * 0.5f;
			float const vg = (static_cast<float>(h) + fall_px * 1.2f + edge_y) * Atmo_Rand01() - edge_y;
			float shift = 0.0f;
			if (!scatter) {
				// Fresh particles start upwind, so a fast field stays as dense downwind as it is where it began.
				float flight = ki.Life;
				if (fall_px > 0.0f) flight = std::min(flight, fall_px / std::max(ki.Speed, 1.0f));
				float speed = ki.Drift * _AtmoWindPx;
				if (ki.Draw == STYLE_WIND_STREAK) speed += ki.Speed * 0.35f * _AtmoGustK;
				shift = std::min(speed * flight * 0.5f * Atmo_Rand01(), shift_cap);
			}
			Weather_Unproject_Ground(vx - _AtmoSdirX * shift, vg - _AtmoSdirY * shift, m.X, m.Y);
		}
		Weather_Surface_At(m.X, m.Y, m.Surface, roof);
		if (ki.Draw != STYLE_BANK) break;
		if (bank_mean < 0.0f) bank_mean = m.Surface;
		bool const low = m.Surface <= bank_mean + 4.0f;
		bank_mean += (m.Surface - bank_mean) * 0.02f;
		if (low) break;
	}
	float height_px = 0.0f;
	switch (ki.Draw) {
		case STYLE_SHARD:
		case STYLE_MOTE:        height_px = 6.0f + 150.0f * Atmo_Rand01(); break;
		case STYLE_BANK:        height_px = 2.0f + 26.0f * Atmo_Rand01(); break;
		case STYLE_FLAKE:
		case STYLE_ASH:
		case STYLE_LEAF:
		case STYLE_RAIN:        height_px = fall_px * (0.6f + 0.8f * Atmo_Rand01()); if (scatter) height_px *= Atmo_Rand01(); break;
		case STYLE_WIND_STREAK: height_px = 3.0f + 30.0f * Atmo_Rand01(); break;
		case STYLE_EMBER:       height_px = 2.0f + 50.0f * Atmo_Rand01(); break;
		case STYLE_GLINT:       height_px = 4.0f + 70.0f * Atmo_Rand01(); break;
		case STYLE_DEVIL:       height_px = 1.0f; break;
		default: break;
	}
	m.Z = m.Surface + height_px / zpx;
	m.Life = ki.Life * (0.7f + 0.6f * Atmo_Rand01());
	m.Age = scatter ? Atmo_Rand01() * m.Life * 0.9f : 0.0f;
	m.Phase = Atmo_Rand01() * 6.2832f;
	m.Size = 0.7f + 0.8f * Atmo_Rand01();
	m.Level = level;
	m.Aux = Atmo_Rand01() * 6.2832f;
	m.Shown = 0.0f;
	m.Depth = Atmo_Rand01();
	if (ki.Draw == STYLE_DEVIL) {
		// A gust entrains a ribbon of dust from one side of the footprint.
		m.Age = 0.0f;
		m.Aux = _DevilSide * _DevilAge * 1.47f + (m.Aux - 3.14f) * 0.63f;
	}
	m.Kind = static_cast<uint8_t>(kind);
	m.Layer = static_cast<uint8_t>(layer);
	m.Roof = roof;
	m.Live = true;
}


/// How near the ion storm is that the player has been warned of: 0 none, 1 about to break.
static float Atmo_Storm_Nearness(void)
{
	float const warning = (Rule != NULL) ? static_cast<float>(TICKS_PER_SECOND * Rule->LightningDeferment) : 0.0f;
	float const left = static_cast<float>(IonStormClass::Sim_Ion_Warning_Frames());
	return (warning > 0.0f && left > 0.0f) ? std::clamp(1.0f - left / warning, 0.0f, 1.0f) : 0.0f;
}


/// The units the player sees in a view of this size and round it: where the middles of their bodies are, in view pixels.
static void Atmo_Seen_Units(std::vector<std::pair<float, float>> & seen, float fw, float fh, float round)
{
	seen.clear();
	float const zpx = Weather_ZPix();
	for (int i = 0; i < Feet.Count(); i++) {
		FootClass const * const foot = Feet[i];
		if (foot == NULL || !foot->IsActive || foot->IsInLimbo || !foot->IsDown || foot->In_Which_Layer() == LAYER_UNDERGROUND) {
			continue;
		}
		Coord const at = foot->Center_Coord();
		float sx = 0.0f;
		float row = 0.0f;
		Weather_Project_Ground(static_cast<float>(at.X), static_cast<float>(at.Y), sx, row);
		float const sy = row - static_cast<float>(at.Z) * zpx - GasGround::Look::BODY;
		if (sx >= -round && sx <= fw + round && sy >= -round && sy <= fh + round && Weather_Cell_Clear(static_cast<float>(at.X), static_cast<float>(at.Y))
				&& foot->Visual_Character() != VISUAL_HIDDEN && !Wildlife::Is_Hidden(foot)) {
			seen.push_back({ sx, sy });
		}
	}
}


/// <summary>
/// Draws the poison gas (atmosphere.h KIND_POISON_GAS): soft wide puffs low over the places of the map where it gathers (gasground.h),
/// as banks that thin out where a structure or a tree stands in them. Units are not in the depth those go by, so the puffs near one are drawn
/// weaker. Render-only.
/// </summary>
/// <param name="wind_x">The wind's direction on the map (x east, y south).</param>
/// <param name="rgb">The gas's colour in the light of the hour.</param>
static void Atmo_Emit_Gas(Atmosphere::State const & st, float dt, float ox, float oy, float fw, float fh, float wind_x, float wind_y, float const rgb[3], Rect const & tactical_rect)
{
	using namespace Atmosphere;
	typedef GasGround::Look Look;
	struct Drawn
	{
		float Shown = -1.0f;				// How much of a place's gas shows, eased where the shroud comes and goes; less than 0 out of view.
		float Stays[2] = { 1.0f, 1.0f };	// What the units leave of its two puffs, eased too.
	};
	static std::vector<GasGround::Place> places;
	static std::vector<Drawn> drawn;
	static std::vector<std::pair<float, float>> units;
	static float clock = 0.0f;
	static float carried_x = 0.0f;
	static float carried_y = 0.0f;
	if (st.Event != KIND_POISON_GAS || st.EventLevel <= 0.01f || (Viewdiag_Effects_Off() & VIEWDIAG_OFF_GAS) != 0) {
		return;
	}
	if (!_GasIsFound) {
		_GasIsFound = true;
		std::vector<GasGround::Spot> spots(static_cast<size_t>(MAP_CELL_W) * MAP_CELL_H);
		for (int y = 0; y < MAP_CELL_H; y++) {
			for (int x = 0; x < MAP_CELL_W; x++) {
				Cell const where(x, y);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				TerrainClass const * const terrain = cell.Cell_Terrain();
				GasGround::Spot & spot = spots[static_cast<size_t>(y) * MAP_CELL_W + x];
				spot.Level = static_cast<uint8_t>(cell.Height);
				spot.IsSwamp = cell.Is_Tile_Swamp();
				spot.IsGround = spot.IsSwamp || cell.Land_Type() != LAND_WATER;
				spot.IsVent = terrain != NULL && terrain->Class != NULL && _strnicmp(terrain->Class->Name(), "PVENT", 5) == 0;
			}
		}
		places = GasGround::Find_Places(spots, MAP_CELL_W, Weather_Seed());
		drawn.assign(places.size(), Drawn());
		DebugString("[ATMO] poison gas may lie at %d places of the map\n", static_cast<int>(places.size()));
	}

	clock += dt;
	carried_x += wind_x * Look::PATCH_DRIFT * st.WindScale * dt;
	carried_y += wind_y * Look::PATCH_DRIFT * st.WindScale * dt;
	float const zpx = std::max(Weather_ZPix(), 0.001f);
	float const radius = Look::RADIUS * static_cast<float>(ISO_TILE_PIXEL_W) * 0.70711f;		// Across the screen's rows.
	float const reach = radius * Wisp_Reach(BANK_IRREGULARITY) + 60.0f;
	float const strength = Look::PUFF * st.EventLevel * GasGround::Strength(st.Night, Atmo_Storm_Nearness());
	int puffs = 0;
	Atmo_Seen_Units(units, fw, fh, 2.0f * reach);
	for (size_t i = 0; i < places.size(); i++) {
		GasGround::Place const & place = places[i];
		float const x = place.X * static_cast<float>(CELL_LEPTON);
		float const y = place.Y * static_cast<float>(CELL_LEPTON);
		float sx = 0.0f;
		float row = 0.0f;
		Weather_Project_Ground(x, y, sx, row);
		float const surface = static_cast<float>(Map[Cell(static_cast<int>(place.X), static_cast<int>(place.Y))].Height * LEVEL_LEPTON_H);
		if (sx < -reach || sx > fw + reach || row - surface * zpx < -reach || row - surface * zpx > fh + reach) {
			drawn[i].Shown = -1.0f;
			continue;
		}
		bool const clear = Weather_Cell_Clear(x, y);
		bool const comes = drawn[i].Shown < 0.0f;
		drawn[i].Shown = comes ? (clear ? 1.0f : 0.0f) : Ease_Shown(drawn[i].Shown, clear, dt);
		float const here = strength * Smooth(drawn[i].Shown) * GasGround::Patch(Weather_Seed(), place.X, place.Y, carried_x, carried_y);
		if (here < 0.004f) {
			continue;
		}
		for (int half = 0; half < 2; half++) {
			float const turn = clock / Look::LIFE + static_cast<float>(place.Seed & 1023u) / 1024.0f + 0.5f * static_cast<float>(half);
			float const life = turn - std::floor(turn);
			float const carried = Look::DRIFT * (life - 0.5f) * static_cast<float>(CELL_LEPTON);
			float const phase = Unit(Hash3(place.Seed, static_cast<unsigned>(static_cast<int>(std::floor(turn))), static_cast<unsigned>(half))) * 6.2832f;
			Weather_Project_Ground(x + wind_x * carried, y + wind_y * carried, sx, row);
			float const sy = row - surface * zpx - Look::HEIGHT;
			float nearest = reach * reach;
			for (std::pair<float, float> const & unit : units) {
				float const dx = unit.first - sx;
				float const dy = (unit.second - sy) / BANK_FLAT;
				nearest = std::min(nearest, dx * dx + dy * dy);
			}
			float const stirred = GasGround::Stirred(std::sqrt(nearest) / radius);
			float & stays = drawn[i].Stays[half];
			stays = comes ? stirred : std::clamp(stirred, stays - dt, stays + dt);
			float const alpha = here * GasGround::Swell(life) * stays;
			if (alpha < 0.004f) {
				continue;
			}
			Weather_Bank_Depth(row, surface * zpx, Look::HEIGHT, tactical_rect);
			Wx_Wisp(_WxAlpha, ox + sx + 0.5f, oy + sy + 0.5f, radius, radius * BANK_FLAT, 0.0f, phase, BANK_IRREGULARITY,
				rgb[0], rgb[1], rgb[2], alpha, 9.0f);
			puffs++;
		}
	}
	_WxDepthCode = 0.0f;
	_AtmoQuads += puffs;
	if (_AtmoBench && (Frame % 30) == 0) {
		DebugString("[ATMO] gas frame=%d puffs=%d level=%.2f puff=%.3f\n", (int)Frame, puffs, st.EventLevel, strength);
	}
}


static void Weather_Harmless_Bolt(Coord const & strike, unsigned seed);


/// Spawns render-only world-anchored harmless lightning bolts in view, using the same GPU bolt
/// pipeline as ion storms (sans damage), so scrolling never drags bolts across the screen.
static void Atmo_World_Bolt(Rect const & tactical_rect, unsigned seed, int bolts)
{
	if (TacticalMap == NULL || tactical_rect.Width <= 0 || tactical_rect.Height <= 0 || bolts <= 0) {
		return;
	}
	int spawned = 0;
	for (int arc = 0; arc < bolts && spawned < bolts; arc++) {
		for (unsigned attempt = 0; attempt < 6; attempt++) {
			unsigned const h = Atmosphere::Hash3(seed, static_cast<unsigned>(arc * 17 + static_cast<int>(attempt)), 0x41B7u);
			float const sx = (0.15f + 0.70f * Atmosphere::Unit(h)) * static_cast<float>(tactical_rect.Width);
			float const row = (0.20f + 0.60f * Atmosphere::Unit(h ^ 0x9E3779B9u)) * static_cast<float>(tactical_rect.Height);
			float wx = 0.0f;
			float wy = 0.0f;
			Weather_Unproject_Ground(sx, row, wx, wy);
			if (wx < 0.0f || wy < 0.0f || static_cast<int>(wx) / CELL_LEPTON >= MAP_CELL_W || static_cast<int>(wy) / CELL_LEPTON >= MAP_CELL_H) {
				continue;
			}
			Cell const cell(static_cast<int>(wx) / CELL_LEPTON, static_cast<int>(wy) / CELL_LEPTON);
			if (!Map.Is_Valid(cell) || !Map.In_Radar(cell)) {
				continue;
			}
			CellClass const & cellptr = Map[cell];
			Coord strike(cell, cellptr.IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
			strike.Z += LEVEL_LEPTON_H * cellptr.Height;
			if (cellptr.Cell_Building() != NULL || cellptr.Cell_Techno() != NULL || Map.Is_Shrouded_Apparent(strike)) {
				continue;
			}
			if (_AtmoBench) {
				bool const occupied = cellptr.Cell_Building() != NULL || cellptr.Cell_Techno() != NULL;
				DebugString("[ATMO] world bolt frame=%d cell=%d,%d attempt=%u occupied=%d\n", (int)Frame, (int)cell.X, (int)cell.Y, attempt, occupied ? 1 : 0);
			}
			Weather_Harmless_Bolt(strike, h);
			spawned++;
			break;
		}
	}
}


/// <summary>
/// Updates and draws the atmosphere particles of the GPU weather layer, and the dry flashes of its
/// lightning. Draws nothing with the atmosphere off.
/// </summary>
static void Atmo_Update_Emit(float dt, float ox, float oy, int w, int h, unsigned int now, Rect const & tactical_rect, bool suppress_rain = false)
{
	using namespace Atmosphere;
	if (_AtmoMode <= 0) {
		for (int i = 0; i < _AtmoSpan.End; i++) _Atmo[i].Live = false;
		_AtmoSpan.Reset();
		_DevilAlive = false;
		return;
	}
	State const & st = Atmo_State();
	float const zpx = std::max(Weather_ZPix(), 0.001f);
	// The camera zoom draws a smaller view of the world (observerzoom.h): the count follows the world area shown,
	// and horizontal bounds scale with zoom so zoomed views do not drop or hoard offscreen particles.
	float const area = Zoomed_View_Area(w, h, TacticalScreenRect.Width, TacticalScreenRect.Height);
	float spawn_margin = 160.0f;
	float cull_pad = 240.0f;
	float shift_cap = 700.0f;
	float zoom_scale = 1.0f;
	Zoomed_Atmo_Bounds(w, h, TacticalScreenRect.Width, TacticalScreenRect.Height, 240.0f, spawn_margin, cull_pad, shift_cap, zoom_scale);
	float const fw = static_cast<float>(w);
	float const fh = static_cast<float>(h);

	// The wind on the ground (lepton axes: x east, y south), and what a lepton along it is on the screen.
	float wind_e = 1.0f, wind_n = 0.0f;
	IonStormClass::Render_Wind(wind_e, wind_n);
	float const dxl = wind_e;
	float const dyl = -wind_n;
	float const sdx = (dxl - dyl) * static_cast<float>(ISO_TILE_PIXEL_W / 2) / static_cast<float>(CELL_LEPTON);
	float const sdy = (dxl + dyl) * static_cast<float>(ISO_TILE_PIXEL_H / 2) / static_cast<float>(CELL_LEPTON);
	float const per_lepton = std::max(std::sqrt(sdx * sdx + sdy * sdy), 0.001f);
	float const sdir_x = sdx / per_lepton;
	float const sdir_y = sdy / per_lepton;
	float const gust_k = (0.55f + 0.9f * st.Gust) * SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed());
	float const amb = std::clamp(Weather_Shown_Ambient() / 100.0f, 0.14f, 1.1f);
	float const lum = 0.14f + 0.86f * amb;
	DaylightLookType atmo_day;
	IonStormClass::Render_Daylight_Look(atmo_day);
	float const sky_r = std::clamp(atmo_day.SkyRel[0], 0.65f, 1.1f);
	float const sky_g = std::clamp(atmo_day.SkyRel[1], 0.65f, 1.1f);
	float const sky_b = std::clamp(atmo_day.SkyRel[2], 0.65f, 1.1f);
	_AtmoWindPx = DRIFT_PX * st.WindScale * gust_k;
	_AtmoGustK = gust_k;
	_AtmoSdirX = sdir_x;
	_AtmoSdirY = sdir_y;
	_AtmoQuads = 0;
	int const base_quads = static_cast<int>((_WxAdd.size() + _WxAlpha.size()) / 4);
	auto const over_limit = [&]() { return static_cast<int>((_WxAdd.size() + _WxAlpha.size()) / 4) - base_quads >= ATMO_QUAD_LIMIT; };

	// The three layers: the two dustings and the event.
	Kind const layer_kind[3] = {st.Dust[0], st.Dust[1], st.Event};
	float const layer_level[3] = {st.DustLevel[0], st.DustLevel[1], st.EventLevel};
	int alive[3] = {0, 0, 0};
	for (int i = 0; i < _AtmoSpan.End; i++) {
		if (_Atmo[i].Live) alive[_Atmo[i].Layer]++;
	}

	// The dust devil: one whirl at a time, crossing the view along the wind.
	bool const devil_wanted = st.Event == KIND_DUST_DEVIL && st.EventLevel > 0.05f;
	float devil_strength = 0.0f;
	if (!devil_wanted) {
		_DevilAlive = false;
	}
	if (devil_wanted) {
		if (!_DevilAlive || _DevilAge > 80.0f) {
			float const vx = fw * (0.15f + 0.35f * Atmo_Rand01());
			float const vg = fh * (0.4f + 0.3f * Atmo_Rand01());
			Weather_Unproject_Ground(vx, vg, _DevilX, _DevilY);
			_DevilAge = 0.0f;
			_DevilSide = (Atmo_Rand01() < 0.5f) ? -1.0f : 1.0f;
			_DevilAlive = true;
		}
		_DevilAge += dt;
		float const speed = DEVIL_DRIFT * _AtmoWindPx / per_lepton;
		float const wob = std::sin(_DevilAge * 0.6f) * 0.5f * _DevilSide;
		_DevilX += (dxl - dyl * wob) * speed * dt;
		_DevilY += (dyl + dxl * wob) * speed * dt;
		devil_strength = Smooth(_DevilAge / 5.0f) * Smooth((80.0f - _DevilAge) / 5.0f);
		if (Weather_Cell_Clear(_DevilX, _DevilY)) {
			Cell const foot(static_cast<int>(_DevilX) / CELL_LEPTON, static_cast<int>(_DevilY) / CELL_LEPTON);
			CellClass const & ground = Map[foot];
			if (ground.Land_Type() == LAND_WATER || ground.Cell_Building() != NULL || ground.IsUnderBridge || ground.IsBridgeDeck) {
				devil_strength = 0.0f;
			}
		} else {
			devil_strength = 0.0f;
		}
		{
			float dcx, dcrow;
			Weather_Project_Ground(_DevilX, _DevilY, dcx, dcrow);
			if (dcx < -60.0f || dcx > fw * 0.9f || dcrow < 0.0f || dcrow > fh + 60.0f) {
				_DevilAge = 1000.0f;	// Left the view: a new whirl starts in it on the next frame.
			}
			if (_AtmoBench && (Frame % 30) == 0) {
				DebugString("[ATMO] devil frame=%d age=%.1f strength=%.2f screen=%.0f,%.0f alive=%d\n", (int)Frame, _DevilAge, devil_strength, dcx, dcrow, alive[2]);
			}
		}
	}

	// What each layer holds, thinned by the same share when the three together would draw more quads than the budget.
	int layer_wanted[3] = {0, 0, 0};
	float layer_cluster_prob[3] = {0.0f, 0.0f, 0.0f};
	Kind layer_drawn[3] = {KIND_NONE, KIND_NONE, KIND_NONE};
	for (int layer = 0; layer < 3; layer++) {
		Kind const kind = layer_kind[layer];
		float level = layer_level[layer];
		if (kind == KIND_NONE || level <= 0.01f || Info(kind).Draw == STYLE_NONE) {
			continue;
		}
		if (suppress_rain && Info(kind).Draw == STYLE_RAIN) {
			continue;
		}
		if (Info(kind).Draw == STYLE_DEVIL) {
			level *= devil_strength;
		}
		layer_drawn[layer] = kind;
		layer_wanted[layer] = Clustered_Layer_Wanted(kind, level, area, _SporeSourceCount, _SporeTiberiumCells, _SporeViewCells, layer_cluster_prob[layer]);
	}
	float const keep = Budget_Keep(layer_drawn, layer_wanted);
	_AtmoKeep = keep;
	if (keep < 1.0f) {
		for (int layer = 0; layer < 3; layer++) {
			layer_wanted[layer] = static_cast<int>(static_cast<float>(layer_wanted[layer]) * keep);
		}
		if (!_AtmoThinned || (Frame % 600) == 0) {
			DebugString("[ATMO] quad budget %d: the view would draw more, so every layer is thinned to %.0f%% (frame=%d area=%.2f layers=%d,%d,%d)\n", ATMO_QUAD_BUDGET, keep * 100.0f, (int)Frame, area, layer_wanted[0], layer_wanted[1], layer_wanted[2]);
		}
	}
	_AtmoThinned = keep < 1.0f;

	for (int layer = 0; layer < 3; layer++) {
		Kind const kind = layer_kind[layer];
		float level = layer_level[layer];
		if (layer_drawn[layer] == KIND_NONE) {
			_AtmoBudget[layer] = 0.0f;
			continue;
		}
		KindInfo const & ki = Info(kind);
		if (suppress_rain && ki.Draw == STYLE_RAIN) {
			_AtmoBudget[layer] = 0.0f;
			continue;
		}
		if (ki.Draw == STYLE_DEVIL) {
			level *= devil_strength;
		}
		int const wanted = layer_wanted[layer];
		int const deficit = wanted - alive[layer];
		if (deficit <= 0) {
			_AtmoBudget[layer] = 0.0f;
			continue;
		}
		bool const filling = alive[layer] < wanted / 4;
		// Falling particles end at the ground, and wind-carried particles exit narrower zoomed views early;
		// the spawn rate follows how long particles remain inside the buffered view bounds.
		float life = ki.Life;
		if (ki.Draw == STYLE_RAIN) life = std::min(life, 260.0f / std::max(ki.Speed, 1.0f));
		if (ki.Draw == STYLE_FLAKE || ki.Draw == STYLE_ASH || ki.Draw == STYLE_LEAF) life = std::min(life, 200.0f / std::max(ki.Speed, 1.0f));
		if (ki.Draw != STYLE_DEVIL) {
			float const wind_x = std::fabs(sdir_x) * (ki.Drift * _AtmoWindPx + (ki.Draw == STYLE_WIND_STREAK ? ki.Speed * 0.35f * gust_k : 0.0f));
			float const wind_y = std::fabs(sdir_y) * (ki.Drift * _AtmoWindPx + (ki.Draw == STYLE_WIND_STREAK ? ki.Speed * 0.35f * gust_k : 0.0f));
			if (wind_x > 1.0f && fw > 0.0f) life = std::min(life, (fw + 2.0f * cull_pad) / wind_x);
			if (wind_y > 1.0f && fh > 0.0f) life = std::min(life, (fh + 2.0f * cull_pad) / wind_y);
		}
		float const rate = static_cast<float>(wanted) / std::max(life, 0.3f) * (filling ? 5.0f : 1.0f);
		_AtmoBudget[layer] = std::min(_AtmoBudget[layer] + rate * dt, static_cast<float>(deficit));
		int spawn = static_cast<int>(_AtmoBudget[layer]);
		if (spawn <= 0) continue;
		_AtmoBudget[layer] -= static_cast<float>(spawn);
		for (int i = 0; i < MAX_ATMO && spawn > 0; i++) {
			if (_Atmo[i].Live) continue;
			Atmo_Spawn(_Atmo[i], layer, kind, level, w, h, filling, layer_cluster_prob[layer], spawn_margin, shift_cap, zoom_scale);
			if (_Atmo[i].Live) _AtmoSpan.Use(i);
			spawn--;
			alive[layer]++;
		}
	}

	for (int i = 0; i < _AtmoSpan.End; i++) {
		AtmoMote & m = _Atmo[i];
		if (!m.Live) continue;
		KindInfo const & ki = Info(static_cast<Kind>(m.Kind));
		if (suppress_rain && ki.Draw == STYLE_RAIN) {
			m.Live = false;
			continue;
		}
		m.Age += dt;
		if (m.Age >= m.Life) {
			m.Live = false;
			continue;
		}
		// Depth of the particle: near ones are larger, faster and stronger. A dust devil's particles use Aux as their orbit angle.
		float const depth = (ki.Draw == STYLE_DEVIL) ? 0.5f : m.Aux / 6.2832f;
		float const dk = Depth_Size(depth);
		float const dsp = Depth_Speed(depth);
		float const dal = Depth_Alpha(depth);
		// Motion in world space: the wind carries it; falling styles fall, light ones rise.
		float const carried = ki.Drift * DRIFT_PX * st.WindScale * gust_k * dsp / per_lepton;
		float const drift = ki.Draw == STYLE_DEVIL ? DEVIL_DRIFT * _AtmoWindPx / per_lepton + carried * m.Depth * 0.51f : carried;
		m.X += dxl * drift * dt;
		m.Y += dyl * drift * dt;
		if (ki.Draw == STYLE_WIND_STREAK) {
			float const run = ki.Speed * 0.35f * gust_k * dsp / per_lepton;
			m.X += dxl * run * dt;
			m.Y += dyl * run * dt;
		}
		switch (ki.Draw) {
			case STYLE_FLAKE:
			case STYLE_ASH:
			case STYLE_LEAF:
			case STYLE_RAIN:
				m.Z -= ki.Speed * dsp * dt / zpx;
				if (m.Z <= m.Surface) {
					if (ki.Draw == STYLE_RAIN && ki.Look.Splash > 0.0f && Weather_Cell_Clear(m.X, m.Y)) {
						float ssx, srow;
						Weather_Project_Ground(m.X, m.Y, ssx, srow);
						float const splash_y = srow - m.Surface * zpx;
						if (ssx > 0.0f && ssx < fw && splash_y > 0.0f && splash_y < fh) {
							// Spawn an animated expanding splash ring / spray into _WeatherSplashes instead of a 1-frame flash.
							Weather_Spawn_Splash(m.X, m.Y, m.Surface, m.Roof);
						}
					}
					m.Live = false;
					continue;
				}
				break;
			case STYLE_SHARD:
			case STYLE_MOTE:
			case STYLE_EMBER:
				m.Z += (-ki.Speed + 3.0f * std::sin(m.Phase + m.Age * 0.9f)) * dt / zpx;
				break;
			case STYLE_DEVIL:
				m.Z += ki.Speed * (0.09f + m.Depth * m.Depth) * (0.95f + 0.17f * std::sin(m.Phase + m.Age * 2.1f)) * dt / zpx;
				break;
			default:
				break;
		}
		if (ki.Draw == STYLE_BANK) {
			float cur_surf = m.Surface;
			bool roof = false;
			Weather_Surface_At(m.X, m.Y, cur_surf, roof);
			if (!roof) {
				m.Surface = cur_surf;
				m.Z = Atmosphere::Bank_Ease_Z(m.Z, m.Surface, zpx, dt);
			}
		} else if (m.Z < m.Surface) {
			m.Z = m.Surface;
		}

		float sx, row;
		Weather_Project_Ground(m.X, m.Y, sx, row);
		float height_px = (m.Z - m.Surface) * zpx;
		float const unit = (m.Size - 0.7f) / 0.8f;		// A fixed random 0 .. 1 of the particle.
		if (ki.Draw == STYLE_DEVIL) {
			if (height_px > DEVIL_HEIGHT_PX) {
				m.Live = false;
				continue;
			}
			m.Aux += _DevilSide * (2.4f + 1.2f * unit) * dt / (1.0f + 0.032f * height_px);
			float const radius = Devil_Radius(height_px) * (0.25f + 0.96f * unit);
			sx += radius * std::cos(m.Aux);
			row += radius * 0.5f * std::sin(m.Aux);
		}
		float const sy = row - m.Z * zpx;
		// A bank is dropped only once its whole puff is past the edge of the view, so none is cut off on screen.
		bool const bank = (ki.Draw == STYLE_BANK);
		float const bank_rad = ki.Size * m.Size;
		float const pad_x = bank ? std::max(cull_pad, bank_rad * Wisp_Reach(BANK_IRREGULARITY) + 9.5f) : cull_pad;
		float const pad_y = bank ? std::max(cull_pad, bank_rad * BANK_FLAT * Wisp_Reach(BANK_IRREGULARITY) + 9.5f) : cull_pad;
		if (sx < -pad_x || sx > fw + pad_x || sy < -pad_y || sy > fh + pad_y) {
			m.Live = false;
			continue;
		}
		float const wx = m.X;
		float const wy = m.Y;
		bool const clear = Weather_Cell_Clear(wx, wy);
		if (bank) {
			// A bank fades out over shroud and back in, rather than vanishing whole when its centre's cell does.
			m.Shown = Ease_Shown(m.Shown, clear, dt);
			if (m.Shown <= 0.0f) continue;
		} else if (!clear) {
			continue;
		}
		if (over_limit()) continue;

		float fade = std::min(m.Age / 0.8f, (m.Life - m.Age) / 1.2f);
		fade = std::clamp(fade, 0.0f, 1.0f);
		if (bank) {
			fade *= Smooth(m.Shown);
		}
		float alpha = ki.Alpha * fade * (0.15f + 0.85f * m.Level);
		float const night_gain = 1.0f + (ki.NightGain - 1.0f) * st.Night;
		float const shade = ki.Additive ? 1.0f : lum;
		float const r = ki.Rgb[0] * shade * (ki.Additive ? 1.0f : sky_r);
		float const g = ki.Rgb[1] * shade * (ki.Additive ? 1.0f : sky_g);
		float const b = ki.Rgb[2] * shade * (ki.Additive ? 1.0f : sky_b);
		float const cx = ox + sx + 0.5f;
		float const cy = oy + sy + 0.5f;
		float const rad = ki.Size * dk;
		int const quads_before = static_cast<int>((_WxAdd.size() + _WxAlpha.size()) / 4);
		if (Is_Tiberium_Atmo_Kind(static_cast<Atmosphere::Kind>(m.Kind))) {
			Weather_Tiberium_Depth(wx, wy, m.Z, row, tactical_rect);
		} else if (ki.Draw == STYLE_BANK || ki.Draw == STYLE_DEVIL) {
			Weather_Bank_Depth(row, m.Surface * zpx, std::max(height_px, 0.0f), tactical_rect);
		} else {
			Weather_Particle_Depth(row, m.Roof, tactical_rect);
		}
		switch (ki.Draw) {
			case STYLE_MOTE: {
				alpha *= (0.85f + 0.15f * std::sin(m.Phase * 3.0f + m.Age * 1.7f)) * night_gain * dal;
				if (ki.Additive) {
					Wx_Point(_WxAdd, cx, cy, rad * 1.9f, rad * 1.9f, r, g, b, alpha);
				} else {
					// Dust: a ragged wisp, stretched along the wind.
					Wx_Wisp(_WxAlpha, cx, cy, rad * 1.7f, rad * 1.1f, 0.10f, m.Phase, 0.55f, r, g, b, alpha);
				}
				break;
			}
			case STYLE_DEVIL: {
				float const skirt = 1.0f - Smooth(height_px / 22.0f);
				float const dust = Devil_Shade(height_px) * (0.96f + 0.09f * std::cos(m.Aux));
				float const width = rad * m.Size * (0.74f + 0.21f * m.Age);
				float const a = alpha * Devil_Density(height_px) * (0.83f + 0.17f * std::sin(m.Aux));
				Wx_Wisp(_WxAlpha, cx, cy, width * (1.0f + 0.62f * skirt), width * (0.93f - 0.56f * skirt),
					0.0f, m.Phase, 0.59f, r * dust, g * dust, b * dust, a, 9.0f);
				break;
			}
			case STYLE_BANK: {
				// A low soft puff on the 2:1 ground; many of them overlap into a patchy band.
				// Sized in world pixels, so the camera zoom magnifies it with the ground under it.
				float const grow = 0.85f + 0.15f * std::sin(m.Phase + m.Age * 0.5f);
				float const prad = bank_rad;
				Weather_Bank_Depth(row, m.Surface * zpx, height_px, tactical_rect);
				Wx_Wisp(_WxAlpha, cx, cy, prad * 1.0f * grow, prad * BANK_FLAT * grow, 0.0f, m.Phase, BANK_IRREGULARITY, r, g, b, alpha, 9.0f);
				if (ki.Look.Edge > 0.0f) {
					Wx_Wisp(_WxAlpha, cx, cy, prad * 0.55f * grow, prad * 0.23f * grow, 0.0f, m.Phase + 3.0f, BANK_IRREGULARITY, ki.Look.EdgeRgb[0], ki.Look.EdgeRgb[1], ki.Look.EdgeRgb[2], alpha * ki.Look.Edge, 9.0f);
				}
				break;
			}
			case STYLE_FLAKE: {
				// A small soft flake. Its blur trails along its real screen velocity: the fall plus the wind.
				float const sway = std::sin(m.Phase + m.Age * 1.1f) * 3.0f * dk;
				float const wind_v = ki.Drift * _AtmoWindPx * dsp;
				float const vx = sdir_x * wind_v;
				float const vy = ki.Speed * dsp + sdir_y * wind_v;
				float const boost = ki.Look.Len > 0.0f ? std::sqrt(ki.Look.Len) : 1.0f;
				float const len = Blur_Length(vx, vy, boost, 2.0f * rad + 1.0f);
				float const vlen = std::max(std::sqrt(vx * vx + vy * vy), 1.0f);
				float const tx = cx + sway - vx / vlen * len;
				float const ty = cy - vy / vlen * len;
				float const a = alpha * dal;
				if (ki.Look.Edge > 0.0f) {
					Wx_Soft_Streak(_WxAlpha, cx + sway, cy, tx, ty, rad * 2.2f, 0.0f, ki.Look.EdgeRgb[0], ki.Look.EdgeRgb[1], ki.Look.EdgeRgb[2], a * ki.Look.Edge);
				}
				Wx_Soft_Streak(_WxAlpha, cx + sway, cy, tx, ty, rad, 0.0f, r, g, b, a);
				break;
			}
			case STYLE_ASH: {
				float const flat = 0.35f + 0.65f * std::fabs(std::sin(m.Phase + m.Age * 1.9f));
				Wx_Disc(_WxAlpha, cx, cy, rad, rad * flat, 1.0f, 0.3f, r, g, b, alpha * dal);
				break;
			}
			case STYLE_LEAF: {
				// Tokyo autumn koyo leaves: tumbling crimson maple, golden ginkgo, and burnt-amber zelkova
				// with horizontal fluttering sway keyed deterministically to each leaf's phase.
				float const sway_x = std::sin(m.Phase * 2.1f + m.Age * 2.4f) * 5.5f * dk;
				float const sway_y = std::cos(m.Phase * 1.7f + m.Age * 1.9f) * 1.8f * dk;
				float const tumble = 0.30f + 0.70f * std::fabs(std::sin(m.Phase + m.Age * (2.6f + 0.8f * m.Size)));
				float const leaf_w = rad * (1.25f + 0.35f * m.Size);
				float const leaf_h = leaf_w * tumble * 0.72f;
				float const hue_pick = std::fmod(m.Phase * 1.5915494f, 1.0f);
				float lr = 0.96f, lg = 0.74f, lb = 0.16f;		// Golden ginkgo (icho) ~40%
				if (hue_pick > 0.62f) {
					lr = 0.88f; lg = 0.22f; lb = 0.14f;			// Crimson Japanese maple (momiji) ~38%
				} else if (hue_pick > 0.40f) {
					lr = 0.92f; lg = 0.44f; lb = 0.14f;			// Burnt-amber zelkova (keyaki) ~22%
				}
				Wx_Disc(_WxAlpha, cx + sway_x, cy + sway_y, leaf_w, leaf_h, 1.0f, 0.25f,
					lr * shade * sky_r, lg * shade * sky_g, lb * shade * sky_b, alpha * night_gain * dal);
				break;
			}
			case STYLE_RAIN: {
				// A crisp slanted rain streak backlit at night so rain stays clearly legible over neon avenues & canals.
				bool const urban_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
				RainLook::StreakProfile const sp = RainLook::Rain_Streaks(m.Level, amb, urban_tokyo);
				float const slant = sdir_x * 0.12f * (ki.Look.Slant > 0.0f ? ki.Look.Slant : 1.0f) * (0.45f + gust_k);
				float const boost = (ki.Look.Len > 0.0f ? std::sqrt(ki.Look.Len) : 1.0f) * sp.AtmoLenBoost;
				float const len = Blur_Length(slant * ki.Speed * dsp, ki.Speed * dsp, boost, 4.5f);
				float const inv = 1.0f / std::sqrt(1.0f + slant * slant);
				float const rlum = std::max(lum, sp.AtmoLumFloor + (1.0f - sp.AtmoLumFloor) * amb);
				float const rr = ki.Rgb[0] * rlum * sky_r;
				float const rg = ki.Rgb[1] * rlum * sky_g;
				float const rb = ki.Rgb[2] * rlum * sky_b;
				float const rain_a = std::min(alpha * dal * sp.AtmoAlphaBoost, 0.90f);
				float const rain_r = rad * (urban_tokyo ? 1.25f : 1.12f);
				float const blur = VfxDemo::WeatherStudy ? len * (0.40f + 0.35f * dal) : len;
				Wx_Soft_Streak(_WxAlpha, cx, cy, cx - blur * slant * inv, cy - blur * inv,
					VfxDemo::WeatherStudy ? rain_r * 0.68f : rain_r, 0.0f, rr, rg, rb, rain_a);
				break;
			}
			case STYLE_WIND_STREAK: {
				// Blown along the ground: a soft streak as long as the particle moves in the exposure.
				float const speed = (ki.Drift * _AtmoWindPx + ki.Speed * 0.35f * _AtmoGustK) * dsp;
				float const len = Blur_Length(speed * sdir_x, speed * sdir_y, 1.4f, 2.0f * rad + 1.0f);
				float const streak_a = std::clamp(alpha * dal * (0.6f + 0.5f * st.Gust), 0.0f, 0.75f);
				Wx_Soft_Streak(_WxAlpha, cx, cy, cx - len * sdir_x, cy - len * sdir_y, rad, 0.0f, r, g, b, streak_a);
				break;
			}
			case STYLE_EMBER: {
				float const life_k = 1.0f - m.Age / m.Life;
				float const flick = 0.55f + 0.45f * std::sin(m.Age * 17.0f + m.Phase);
				float const er = r + (0.60f - r) * (1.0f - life_k);
				float const eg = g + (0.15f - g) * (1.0f - life_k);
				float const eb = b + (0.05f - b) * (1.0f - life_k);
				float const a = alpha * flick * std::pow(life_k, 0.7f) * night_gain;
				Wx_Point(_WxAdd, cx, cy, rad * 1.9f, rad * 1.9f, er, eg, eb, a);
				break;
			}
			case STYLE_GLINT: {
				float const tw = std::max(0.0f, std::sin(m.Phase + m.Age * (1.6f + 0.6f * m.Size)));
				float const a = alpha * std::pow(tw, 3.0f) * night_gain * dal;
				float const arm = rad * 2.6f;
				Wx_Point(_WxAdd, cx, cy, rad * 1.8f, rad * 1.8f, r, g, b, a * 0.6f);
				Wx_Point(_WxAdd, cx, cy, rad * 0.8f, rad * 0.8f, 1.0f, 1.0f, 1.0f, a);
				// A streak fades to its tail, so each arm is one of its own.
				Wx_Soft_Streak(_WxAdd, cx, cy, cx + arm, cy, 0.4f, 0.0f, r, g, b, a * 0.7f);
				Wx_Soft_Streak(_WxAdd, cx, cy, cx - arm, cy, 0.4f, 0.0f, r, g, b, a * 0.7f);
				Wx_Soft_Streak(_WxAdd, cx, cy, cx, cy + arm, 0.4f, 0.0f, r, g, b, a * 0.7f);
				Wx_Soft_Streak(_WxAdd, cx, cy, cx, cy - arm, 0.4f, 0.0f, r, g, b, a * 0.7f);
				break;
			}
			case STYLE_SHARD: {
				// A crystal fragment: two crossed thin slivers that turn, round a bright pinpoint.
				float const tw = 0.45f + 0.55f * std::max(0.0f, std::sin(m.Phase * 2.0f + m.Age * 2.3f));
				float const a = alpha * tw * night_gain * dal;
				float const ang = m.Phase + m.Age * (0.8f + 0.5f * m.Size);
				float const ca = std::cos(ang);
				float const sa = std::sin(ang);
				float const lng = rad * 2.0f;
				float const sht = rad * 1.1f;
				Wx_Soft_Streak(_WxAdd, cx + ca * lng, cy + sa * lng, cx - ca * lng, cy - sa * lng, 0.5f, 0.2f, r, g, b, a);
				Wx_Soft_Streak(_WxAdd, cx - sa * sht, cy + ca * sht, cx + sa * sht, cy - ca * sht, 0.45f, 0.2f, r, g, b, a * 0.8f);
				Wx_Point(_WxAdd, cx, cy, rad * 1.1f, rad * 1.1f, 0.9f, 1.0f, 1.0f, a * 0.8f);
				break;
			}
			default:
				break;
		}
		_AtmoQuads += static_cast<int>((_WxAdd.size() + _WxAlpha.size()) / 4) - quads_before;
	}
	_AtmoSpan.Trim([](int i) { return _Atmo[i].Live; });
	_WxDepthCode = 0.0f;
	KindInfo const & gas = Info(KIND_POISON_GAS);
	float const gas_light = std::max(lum, GasGround::Look::LIGHT);
	float const gas_rgb[3] = {gas.Rgb[0] * gas_light * sky_r, gas.Rgb[1] * gas_light * sky_g, gas.Rgb[2] * gas_light * sky_b};
	Atmo_Emit_Gas(st, dt, ox, oy, fw, fh, dxl, dyl, gas_rgb, tactical_rect);
	if (_AtmoBench && (Frame % 30) == 0) {
		int live = 0;
		for (int i = 0; i < _AtmoSpan.End; i++) if (_Atmo[i].Live) live++;
		DebugString("[ATMO] particles frame=%d live=%d quads=%d pool=%d budget=%d keep=%.2f\n", (int)Frame, live, _AtmoQuads, MAX_ATMO, ATMO_QUAD_BUDGET, _AtmoKeep);
	}
	// Heat shimmer: a pale warm haze band across the far upper third of the view (the distortion itself is the shader's).
	if (st.Event == KIND_HEAT_SHIMMER && st.EventLevel > 0.02f) {
		float const ha = 0.30f * st.EventLevel;
		float const hx0 = ox;
		float const hx1 = ox + fw;
		float const ytop = oy + fh * 0.06f;
		float const ymid = oy + fh * 0.22f;
		float const ybot = oy + fh * 0.40f;
		Wx_Push(_WxAdd, hx0, ytop, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, 0.0f);
		Wx_Push(_WxAdd, hx1, ytop, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, 0.0f);
		Wx_Push(_WxAdd, hx1, ymid, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, ha);
		Wx_Push(_WxAdd, hx0, ymid, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, ha);
		Wx_Push(_WxAdd, hx0, ymid, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, ha);
		Wx_Push(_WxAdd, hx1, ymid, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, ha);
		Wx_Push(_WxAdd, hx1, ybot, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, 0.0f);
		Wx_Push(_WxAdd, hx0, ybot, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.82f, 0.50f, 0.0f);
	}
	// Dry flashes: a pure function of the game second, so every player sees them at the same time.
	bool const flashes_allowed = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL;
	if (st.Strikes > 0.0f && flashes_allowed) {
		unsigned const second = static_cast<unsigned>(std::max(Frame, 0)) / static_cast<unsigned>(TICKS_PER_SECOND);
		bool const forced = _AtmoBenchFlashFrame >= 0 && Frame >= _AtmoBenchFlashFrame;
		if (forced || second != _AtmoFlashSecond) {
			_AtmoFlashSecond = second;
			unsigned const roll = Atmosphere::Hash3(Weather_Seed(), second, 0xF1A5u);
			if (forced || Atmosphere::Unit(roll) < st.Strikes / 60.0f) {
				_AtmoFlashStart = now;
				_AtmoFlashLong = forced;
				if (forced) _AtmoBenchFlashFrame = -1;
				KindInfo const & fk = Info(st.Event);
				float const base = fk.Look.Flash > 0.0f ? fk.Look.Flash : 0.05f;
				_AtmoFlashGain = base * (0.75f + 0.25f * Atmosphere::Unit(roll >> 5));
				if (_AtmoBench) DebugString("[ATMO] flash start frame=%d forced=%d event=%d gain=%.2f\n", (int)Frame, forced ? 1 : 0, (int)st.Event, _AtmoFlashGain);
				_AtmoFlashArcs = fk.Look.Flash > 0.0f && (st.Event == Atmosphere::KIND_ION_CHARGE || st.Event == Atmosphere::KIND_OLIVE_CHARGE);
				_AtmoFlashBolt = st.Event == Atmosphere::KIND_DRY_LIGHTNING;
				_AtmoFlashKind = st.Event;
				_AtmoFlashSeed = roll;
				float const * own = fk.Look.FlashRgb;
				bool const has_own = own[0] + own[1] + own[2] > 0.0f;
				for (int c = 0; c < 3; c++) {
					_AtmoFlashRgb[c] = has_own ? own[c] : fk.Rgb[c] + (1.0f - fk.Rgb[c]) * 0.6f;
				}
				if (_AtmoFlashArcs || _AtmoFlashBolt) {
					Atmo_World_Bolt(tactical_rect, roll, _AtmoFlashBolt ? 1 : 2);
				}
			}
		}
	}
	if (_AtmoFlashStart != 0 && flashes_allowed) {
		int const age = static_cast<int>(now - _AtmoFlashStart);
		auto pulse = [](int a, int length) {
			if (a < 0 || a >= length) return 0.0f;
			float const u = static_cast<float>(a) / static_cast<float>(length);
			return (1.0f - u) * (1.0f - u);
		};
		float const env = _AtmoFlashLong ? (age >= 0 && age < 1200 ? 1.0f : 0.0f) : pulse(age, 140) + 0.7f * pulse(age - 190, 200);
		if (env > 0.01f) {
			float const a = _AtmoFlashGain * std::min(env, 1.0f);
			if (_AtmoBench && _AtmoFlashLong && (Frame % 3) == 0) DebugString("[ATMO] flash draw frame=%d a=%.2f age=%d\n", (int)Frame, a, age);
			float const x0 = ox;
			float const y0 = oy;
			float const x1 = ox + fw;
			float const y1 = oy + fh;
			// Brightest at the top of the screen and falling off below, so the ground keeps its darks.
			Wx_Push(_WxAdd, x0, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, GPU_WEATHER_SKY_FLASH_MARK, _AtmoFlashRgb[0], _AtmoFlashRgb[1], _AtmoFlashRgb[2], a);
			Wx_Push(_WxAdd, x1, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, GPU_WEATHER_SKY_FLASH_MARK, _AtmoFlashRgb[0], _AtmoFlashRgb[1], _AtmoFlashRgb[2], a);
			Wx_Push(_WxAdd, x1, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, GPU_WEATHER_SKY_FLASH_MARK, _AtmoFlashRgb[0], _AtmoFlashRgb[1], _AtmoFlashRgb[2], a * 0.2f);
			Wx_Push(_WxAdd, x0, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, GPU_WEATHER_SKY_FLASH_MARK, _AtmoFlashRgb[0], _AtmoFlashRgb[1], _AtmoFlashRgb[2], a * 0.2f);
		}
	}
}


/// <summary>
/// Draws precipitation and lightning flashes over the tactical view. Called in the foreground
/// stage after the tile cache has been restored. Render-only: its random numbers and clock
/// never touch the simulation.
/// </summary>
/*
 * Ion storm interference (concept-daylight-weather.md section 6, L6), render-only: a burst of 80 to
 * 200 ms on each lightning flash of an ion storm and now and then at random while one rages, more
 * often the stronger it is. The picture (Weather_Atmosphere) and the radio (dsaudio.cpp) both
 * follow it. None with Reduce flashes. Own hash and the render clock; nothing feeds the simulation.
 */
static unsigned int _InterfStart = 0;
static unsigned int _InterfLength = 0;
static unsigned int _InterfSeed = 0;
static float _InterfAmp = 1.0f;
static int _InterfFlashSerial = -1;
static unsigned int _InterfWindow = 0xFFFFFFFFu;
static const float WEATHER_ION_TINT_KEEP = 0.0f;		// Share of the scenario ion tint's colour kept on the GPU grade: none, the atmosphere pass colours the scene from it (ionaurora.h Grade).
static const float WEATHER_ION_LIFT = 0.30f;			// Brightening of the GPU grade at a full storm where the atmosphere pass is not drawn (it holds the exposure otherwise).
static const float WEATHER_ION_MAX_GAIN = 2.2f;			// The exposure lifts the storm's own ambient by at most this (ionaurora.h Storm_Dim holds how dark the storm is).
static const float WEATHER_ION_SKY_CUT = 0.40f;			// Share of the hour's sky and sun colour a full storm takes away, so a storm at night is less blue-grey.
static const float WEATHER_ION_SATURATE = 0.70f;		// Share of the overcast's and the rain's desaturation a full storm takes back, so the storm is coloured, not grey.
static const float WEATHER_ION_TIB_SNOW = 0.95f;		// On snow a full storm leaves Tiberium's haze and light this share more.
static const float WEATHER_ION_EASE_S = 1.5f;			// The storm's look eases in and out over this, render clock seconds.
static const float WEATHER_ION_AURORA_GAIN = 1.0f;		// Aurora light at a full storm (ionaurora.h holds its shape and colours) ...
static const float WEATHER_ION_AURORA_SURGE_S = 2.5f;	// ... and the time constant of the surge a bolt gives it around its strike, seconds.
static const float WEATHER_ION_DUST_SHARE = 0.40f;		// Ion dust: share of a full dust storm's streaks at a full ion storm (peak of its gusts is 1.25 times this).
static const float WEATHER_ION_GUST_LOW = 0.30f;		// Ion dust gusts: the share of the peak left in a lull.
static const float WEATHER_ION_GUST_SPEED = 0.7f;		// Ion dust speed change between a lull and a full gust.
static const float WEATHER_ION_HAZE_RATE = 5.0f;		// Ion dust: low haze puffs per second at a full storm and a full gust, at the reference view size.
static const float WEATHER_ION_HAZE_ALPHA = 0.050f;		// Their opacity at the peak.
static const float WEATHER_ION_VIOLET_SNOW = 0.25f;		// Share of the storm colour the blown snow takes.
static const unsigned int WEATHER_INTERF_WINDOW_MS = 400;	// One chance of a random burst per window ...
static const float WEATHER_INTERF_CHANCE = 0.22f;		// ... this likely at full storm.
static const float WEATHER_STORM_INTERF_BETWEEN = 0.5f;	// Regular storm: random bursts this rare and this strong against its flash bursts.


/// <summary>
/// The ion storm dust gust ranges from zero in a lull to one at full strength.
/// </summary>
static float Ion_Dust_Gust(double game_s)
{
	unsigned const seed = Weather_Seed();
	float const t = static_cast<float>(std::fmod(game_s, 1.0e5));
	float const g = 0.60f * Wind_Noise(t / 7.0f, seed, 0x1D57u) + 0.40f * Wind_Noise(t / 2.3f + 5.0f, seed, 0x1D58u);
	float const u = std::clamp((g - 0.25f) / 0.55f, 0.0f, 1.0f);
	return u * u * (3.0f - 2.0f * u);
}


// ion is the ion storm (Weather_Ion_Level) and regular the Definitive regular storm (Weather_Storm_Level),
// whose bursts are IonStormClass::STORM_INTERFERENCE of an ion storm's on a flash and half that between.
static void Weather_Interference_Step(unsigned int now, int ion, int regular, int flash_serial)
{
	bool const light = ion <= 0 && regular > 0;
	int const warn_frames = IonStormClass::Sim_Ion_Warning_Frames();
	bool const pre_warn = (ion <= 0 && regular <= 0 && warn_frames > 0);
	float storm = static_cast<float>(std::clamp(light ? regular : ion, 0, 1024)) / 1024.0f;
	float share = light ? IonStormClass::STORM_INTERFERENCE : 1.0f;
	float between = light ? WEATHER_STORM_INTERF_BETWEEN : 1.0f;
	if (pre_warn) {
		float const ramp = 1.0f - std::clamp(static_cast<float>(warn_frames) / static_cast<float>(std::max(30 * TICKS_PER_SECOND, 1)), 0.0f, 1.0f);
		storm = 0.25f + 0.50f * ramp;
		share = 0.12f + 0.23f * ramp;
		between = 0.55f;
	}
	bool const allowed = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL && storm > 0.2f;
	auto start = [now](unsigned int h, float amp) {
		_InterfStart = now;
		_InterfLength = 80u + (h >> 8) % 121u;
		_InterfSeed = h & 0xFFFFu;
		_InterfAmp = amp;
	};
	if (flash_serial != _InterfFlashSerial) {
		_InterfFlashSerial = flash_serial;
		if (allowed) {
			start(Weather_Hash(now, static_cast<unsigned>(flash_serial), 0x1F7u), share);
		}
	}
	unsigned int const window = now / WEATHER_INTERF_WINDOW_MS;
	if (window != _InterfWindow) {
		_InterfWindow = window;
		unsigned int const h = Weather_Hash(window, 0x5717u, 0);
		if (allowed && static_cast<float>(h % 1000u) < 1000.0f * WEATHER_INTERF_CHANCE * storm * between) {
			start(h, share * between);
		}
	}
	if (!allowed) {
		_InterfLength = 0;
	}
}


/// <summary>
/// Render-only: the interference burst now, 0 none .. 1 (the picture). It
/// runs out on the render clock (the wall clock outside frame-checksum mode), so it never hangs on once the game stops drawing.
/// </summary>
float IonStormClass::Render_Interference(void)
{
	unsigned int const length = _InterfLength;
	unsigned int const age = static_cast<unsigned int>(Spawner_Render_Clock_Ms()) - _InterfStart;
	if (length == 0 || age >= length) {
		return 0.0f;
	}
	float const u = static_cast<float>(age) / static_cast<float>(length);
	return (1.0f - u * u) * _InterfAmp;
}


float IonStormClass::Render_Ion_Storm(void)
{
	return static_cast<float>(std::clamp(Weather_Ion_Level(), 0, 1024)) / 1024.0f * Dev_Look(DEVLOOK_ION_STORM);
}


bool IonStormClass::Render_Ion_Calm(void)
{
	return AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL;
}


static float _LightningFlash = 0.0f;

float IonStormClass::Render_Lightning_Flash(void)
{
	return _LightningFlash;
}


bool IonStormClass::Render_Ion_Strike(unsigned & serial, unsigned & since_ms, float & x, float & y)
{
	if (!_FlashHasStrike || _WeatherRenderFlashStart == 0 || TacticalMap == NULL || Render_Ion_Calm() || Render_Ion_Storm() <= 0.0f) {
		return false;
	}
	since_ms = Spawner_Render_Clock_Ms() - _WeatherRenderFlashStart;
	if (since_ms > 1500u) {
		return false;
	}
	serial = static_cast<unsigned>(_WeatherRenderSeenFlash);
	float row = 0.0f;
	Weather_Project_Ground(static_cast<float>(_FlashStrike.X), static_cast<float>(_FlashStrike.Y), x, row);
	y = row - static_cast<float>(_FlashStrike.Z) * Weather_ZPix();
	return true;
}


/*
 * The ordinary row holds cool blue-white thunderstorm lightning and flashes. The Tiberium row gives
 * ion storms a vivid ionized green halo and afterglow around an intense white-hot core, green-tinted
 * strike light and flashes, an olive cloud, and green radiance on metal. CloudGlow answers strikes
 * in Tiberium green. The olive row is the storm of the Pacific Northwest: the "Olive charge" of its
 * own weather (atmosphere.h) at the strength of a real storm.
 */
static StormPaletteType const STORM_PALETTES[STORM_KIND_COUNT] = {
	{
		{0.68f, 0.84f, 1.0f},						// Bolt: crisp cool electric blue-white.
		{0.48f, 0.68f, 1.0f},						// BoltAfter: cooling blue-violet trail.
		false,										// IsBoltGreen
		{0.76f, 0.88f, 1.0f},						// StrikeLight
		{0.72f, 0.88f, 1.0f},						// StrikeCore
		{0.36f, 0.62f, 1.0f},						// StrikeDome
		{0.68f, 0.86f, 1.0f},						// StrikeRing
		{0.88f, 0.94f, 1.0f},						// Flash
		{29.0f / 31.0f, 60.0f / 63.0f, 1.0f},		// CpuFlash
		{0.50f, 0.46f, 0.66f},						// Cloud
		{0.62f, 0.56f, 1.0f},						// CloudGlow
		0.0f,										// Veins
		{0.55f, 0.45f, 1.0f},						// Sheen
		{-25.0f, -55.0f, 0.0f},						// RainShift
		{158.0f, 146.0f, 196.0f},					// DustStreak
		{88.0f, 78.0f, 118.0f},						// DustMote
		0.0f,										// TiberiumAnswer
		{1.0f, 1.0f, 1.0f},							// Grade
	},
	{
		{0.26f, 1.0f, 0.40f},						// Bolt: intense ionized green halo.
		{0.14f, 0.88f, 0.28f},						// BoltAfter: emerald ionized plasma decay.
		true,
		{0.42f, 1.0f, 0.54f},						// StrikeLight
		{0.14f, 1.0f, 0.24f},
		{0.08f, 0.96f, 0.24f},
		{0.18f, 1.0f, 0.34f},
		{0.74f, 1.0f, 0.82f},						// Flash
		{24.0f / 31.0f, 1.0f, 26.0f / 31.0f},
		{0.50f, 0.54f, 0.40f},
		{0.48f, 1.0f, 0.64f},
		0.07f,
		{0.42f, 1.0f, 0.60f},
		{-25.0f, -8.0f, -60.0f},
		{168.0f, 170.0f, 112.0f},
		{92.0f, 90.0f, 56.0f},
		0.45f,
		{1.0f, 1.0f, 1.0f},
	},
	{
		{0.90f, 0.96f, 0.34f},						// Bolt: a yellow-green halo.
		{0.76f, 0.74f, 0.20f},						// BoltAfter: fading to olive.
		false,
		{0.98f, 0.94f, 0.62f},						// StrikeLight: warm white.
		{0.96f, 0.98f, 0.46f},
		{0.74f, 0.78f, 0.20f},
		{0.94f, 0.96f, 0.36f},
		{1.0f, 0.97f, 0.78f},						// Flash: warm white.
		{1.0f, 61.0f / 63.0f, 24.0f / 31.0f},
		{0.54f, 0.52f, 0.34f},
		{0.92f, 0.92f, 0.50f},
		0.07f,
		{0.88f, 0.92f, 0.44f},
		{-10.0f, -14.0f, -70.0f},
		{178.0f, 170.0f, 108.0f},
		{98.0f, 90.0f, 52.0f},
		0.45f,
		{1.0f, 1.0f, 1.0f},
	},
};
static const float WEATHER_CHARGE_EASE_S = 2.5f;		// Storm kind easing time constant, game seconds.
static const float WEATHER_CHARGE_FULL_ION = 256.0f;	// A cycle ion system is fully charged from this ion level (of 1024) up.
static float _Charge = 0.0f;
static double _ChargeGameTime = -1.0;


StormPaletteType const & IonStormClass::Storm_Palette(StormKindType kind)
{
	if (kind == STORM_KIND_TIBERIUM && Scen != NULL && StormLight::Is_Theaters(Scen->Theater, Scen->IonRedTint, Scen->IonGreenTint, Scen->IonBlueTint)) {
		kind = STORM_KIND_OLIVE;
	}
	return STORM_PALETTES[std::clamp(static_cast<int>(kind), 0, STORM_KIND_COUNT - 1)];
}


/// <summary>
/// Render-only: how far the storm look has moved to the Tiberium-charged kind, 0 .. 1. Every ion
/// storm is charged: a gameplay one (scripted, or raised by the weather director) and the weather
/// cycle's visual-only ion system; a thunderstorm and the Definitive regular storm are not. Eases on
/// game frames, so it holds while the game is paused, and starts settled after a load.
/// </summary>
float IonStormClass::Render_Tiberium_Charge(void)
{
	float const cycle = Weather_Regular_Storms() ? 0.0f : std::clamp(static_cast<float>(IonLevel) / WEATHER_CHARGE_FULL_ION, 0.0f, 1.0f);
	float const target = IsActive ? 1.0f : cycle;
	// Whole frames only: the classic view's frame checksum must see the same colour on every machine.
	double const game_time = static_cast<double>(Frame);
	double const step = game_time - _ChargeGameTime;
	if (_ChargeGameTime < 0.0 || step < 0.0 || step > 30.0 * TICKS_PER_SECOND) {
		_Charge = target;
	} else if (step > 0.0) {
		_Charge += (target - _Charge) * (1.0f - std::exp(-static_cast<float>(step) / (WEATHER_CHARGE_EASE_S * TICKS_PER_SECOND)));
		if (std::fabs(_Charge - target) < 0.002f) {
			_Charge = target;
		}
	}
	_ChargeGameTime = game_time;
	return _Charge;
}


void IonStormClass::Render_Storm_Palette(StormPaletteType & palette)
{
	float const k = Render_Tiberium_Charge();
	StormPaletteType const & a = Storm_Palette(STORM_KIND_ORDINARY);
	StormPaletteType const & b = Storm_Palette(STORM_KIND_TIBERIUM);
	auto mix3 = [k](float * out, float const * x, float const * y) {
		for (int c = 0; c < 3; c++) {
			out[c] = x[c] + (y[c] - x[c]) * k;
		}
	};
	mix3(palette.Bolt, a.Bolt, b.Bolt);
	mix3(palette.BoltAfter, a.BoltAfter, b.BoltAfter);
	palette.IsBoltGreen = b.IsBoltGreen;
	mix3(palette.StrikeLight, a.StrikeLight, b.StrikeLight);
	mix3(palette.StrikeCore, a.StrikeCore, b.StrikeCore);
	mix3(palette.StrikeDome, a.StrikeDome, b.StrikeDome);
	mix3(palette.StrikeRing, a.StrikeRing, b.StrikeRing);
	mix3(palette.Flash, a.Flash, b.Flash);
	mix3(palette.CpuFlash, a.CpuFlash, b.CpuFlash);
	mix3(palette.Cloud, a.Cloud, b.Cloud);
	mix3(palette.CloudGlow, a.CloudGlow, b.CloudGlow);
	palette.Veins = a.Veins + (b.Veins - a.Veins) * k;
	mix3(palette.Sheen, a.Sheen, b.Sheen);
	mix3(palette.RainShift, a.RainShift, b.RainShift);
	mix3(palette.DustStreak, a.DustStreak, b.DustStreak);
	mix3(palette.DustMote, a.DustMote, b.DustMote);
	palette.TiberiumAnswer = a.TiberiumAnswer + (b.TiberiumAnswer - a.TiberiumAnswer) * k;
	mix3(palette.Grade, a.Grade, b.Grade);
}


/// Render-only: the scenario ambient this frame would have without any weather (the hour's or the map's own).
static int Weather_Storm_Free_Ambient(void)
{
	if (Scen == NULL) {
		return 100;
	}
	if (!Day_Night_Clock_Runs()) {
		return Scen->AmbientLight;
	}
	bool const snow = Weather_Is_Snow_Theater();
	if (Weather_Hourly()) {
		return Weather_Hour_Ambient(Scen->AmbientLight, Weather_Day_U(Frame), 0, 0, 0, 0, snow);
	}
	return Weather_Target_Ambient(Scen->AmbientLight, Weather_Daylight_At(Frame), 0, 0, 0, 0, snow);
}


/// Render-only: how dark the ion storm shows the picture at a storm-free scenario ambient, from the map's own storm ambient.
static float Weather_Ion_Dim(int storm_free)
{
	float const day = (Scen != NULL) ? IonAurora::Day_Dim(Scen->IonAmbientLight, Scen->AmbientLight) : IonAurora::DIM_DAY;
	return IonAurora::Storm_Dim(storm_free, day, Viewdiag_Ion_Strength());
}


/// Render-only: the amber end of the storm's colour on the scene, from the map's own ion tint.
static void Weather_Ion_Grade_Amber(float amber[3])
{
	int const tint[3] = { (Scen != NULL) ? Scen->IonRedTint : 100, (Scen != NULL) ? Scen->IonGreenTint : 100, (Scen != NULL) ? Scen->IonBlueTint : 100 };
	IonAurora::Grade_Amber(tint, amber);
}


bool IonStormClass::Render_Is_Storm_Split(void)
{
	return (Viewdiag_Effects_Off() & VIEWDIAG_OFF_STORM_SPLIT) == 0 && Scen != NULL
		&& StormLight::Is_Theaters(Scen->Theater, Scen->IonRedTint, Scen->IonGreenTint, Scen->IonBlueTint);
}


float IonStormClass::Render_Storm_Cast(float green[3], float amber[3])
{
	IonAurora::Grade_Level(IonAurora::GRADE_GREEN, green);
	Weather_Ion_Grade_Amber(amber);
	return IonAurora::Grade_Share(Render_Ion_Storm(), Viewdiag_Ion_Strength());
}


float IonStormClass::Render_Tiberium_Reach(void)
{
	if ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_MOONLIGHT) != 0) {
		return 1.0f;
	}
	return 1.0f - std::clamp(Atmosphere::Get_Profile(Atmo_Env()).TiberiumLess, 0.0f, 0.8f);
}


int IonStormClass::Render_Noon_Ambient(void)
{
	if (Scen == NULL) {
		return 100;
	}
	return std::clamp(std::max(Weather_Hourly() ? Weather_Reference(Scen->AmbientLight) : Scen->AmbientLight, DAYLIGHT_REFERENCE_MIN), 0, 200);
}


float IonStormClass::Render_Tiberium_Share(bool added)
{
	float const storm = std::min(Render_Ion_Storm(), 1.0f);
	if (storm <= 0.0f) {
		if (added && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) != 0) {
			return 0.0f;
		}
		if (added && Atmo_Env() == Atmosphere::ENV_MUTATED) {
			float const night = static_cast<float>(Render_Night_Level()) / 1024.0f;
			return 1.0f + 0.60f * (1.0f - night) * Atmo_State().GradeMix;
		}
		unsigned const features = Atmos_Feature_Active();
		if (added && features != 0) {
			return AtmosFeatures::Glow_Share(features, Atmo_Env(), static_cast<float>(Render_Night_Level()) / 1024.0f);
		}
		return 1.0f;
	}
	int const storm_free = Weather_Storm_Free_Ambient();
	float const share = IonAurora::Tiberium_Share(storm_free, storm);
	if (!added) {
		return share;
	}
	if ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) != 0) {
		return 0.0f;
	}
	float const snow = Weather_Is_Snow_Theater() ? 1.0f + (WEATHER_ION_TIB_SNOW - 1.0f) * storm : 1.0f;
	return share * snow * std::min(1.0f + (Weather_Ion_Dim(storm_free) - 1.0f) * storm, 1.0f);
}


/// The open-ground part of the Dew and Dust options: the levels Render_Surface_State gives roads and sprites from the
/// options alone, without the weather's own wetness and dust (rain and dust storms do not reach open ground). Zero with
/// the atmosphere off, on Mutated and snow, and outside the options' hours. Render-only.
void IonStormClass::Render_Ground_Film(float & dew, float & dust)
{
	dew = dust = 0.0f;
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return;
	}
	unsigned const features = Atmos_Feature_Active();
	if (features != 0) {
		float const hour = Atmos_Feature_Hour();
		dew = AtmosFeatures::Dew_Wet(features, Atmo_Env(), hour);
		dust = AtmosFeatures::Dust_Film(features, Atmo_Env(), hour);
	}
}


/// Game seconds of the Mutated light: the world effects' game clock (RenderInterp::Game_Seconds), so the light follows the
/// game speed and stands still while the game is paused or held by a dialog. The light's only clock. Render-only.
static double Mutated_Seconds(void)
{
	return(RenderInterp::Game_Seconds());
}


/// Hands the GPU world view the Mutated environment's moving light (mutatedlook.h) for this frame, after the atmosphere.
/// Its cloud layers drift with the weather's wind on the game clock and are fixed to the ground. Render-only.
static void Weather_Mutated_Light(DaylightLookType const & look)
{
	static double last_s = -1.0;
	static unsigned last_seed = 0;
	static double offset[6] = {};	// Layer A, layer B, toxic field: x, y in noise units.
	float params[GPU_MUTANT_VEC4 * 4] = {};
	// Relief and Patches of Temperate and Desert: drawn by the normal scene program, fixed on the ground where the
	// map's seed puts them, at the drawn hour, giving way to a director's storm.
	float ground[GPU_GROUND_VEC4 * 4] = {};
	if (Atmo_Env() != Atmosphere::ENV_MUTATED) {
		float day_mix[4];
		Atmosphere::Daypart_Mix(look.Hour, day_mix);
		AtmosFeatures::Ground_Params(Atmos_Feature_Active(), Atmo_Env(), day_mix, Weather_Seed(), Atmo_State().StormKeep, ground);
	}
	GpuPost_Fx_Scene_Ground(ground);
	if (_AtmoMode <= 0 || Atmo_Env() != Atmosphere::ENV_MUTATED) {
		last_s = -1.0;
		GpuPost_Fx_Scene_Mutated(params);
		return;
	}
	Atmosphere::State const & st = Atmo_State();
	unsigned const seed = Weather_Seed();
	double const now = Mutated_Seconds();
	double dt = now - last_s;
	if (last_s < 0.0 || seed != last_seed) {
		// A new map: the fields start where its seed puts them.
		for (int i = 0; i < 6; i++) {
			offset[i] = 64.0 * Atmosphere::Unit(Atmosphere::Hash3(seed, static_cast<std::uint32_t>(i), 0x5A11u));
		}
		dt = 0.0;
	}
	if (dt < 0.0 || dt > 2.0) {
		dt = 0.0;	// A load or a jump of the clock: the fields hold where they are.
	}
	last_s = now;
	last_seed = seed;

	// The wind on the screen (Atmo_Update_Emit's projection), and each layer's heading on the ground plane.
	float wind_e = 1.0f;
	float wind_n = 0.0f;
	IonStormClass::Render_Wind(wind_e, wind_n);
	float const dxl = wind_e;
	float const dyl = -wind_n;
	float const sdx = (dxl - dyl) * static_cast<float>(ISO_TILE_PIXEL_W / 2);
	float const sdy = (dxl + dyl) * static_cast<float>(ISO_TILE_PIXEL_H / 2);
	float heading[2];
	MutatedLook::Layer_Heading(sdx, sdy, 0.0f, heading);
	double const wind_k = SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed()) * static_cast<double>(st.WindScale) * (0.8 + 0.4 * static_cast<double>(st.Gust));
	double const step_a = dt * wind_k * MutatedLook::LAYER_A_SPEED / MutatedLook::LAYER_A_PX;
	double const step_b = dt * wind_k * MutatedLook::LAYER_B_SPEED / MutatedLook::LAYER_B_PX;
	double const step_t = dt * wind_k * MutatedLook::TOXIC_SPEED / MutatedLook::TOXIC_PX;
	offset[0] -= heading[0] * step_a;
	offset[1] -= heading[1] * step_a;
	offset[2] -= heading[0] * step_b;
	offset[3] -= heading[1] * step_b;
	offset[4] -= heading[0] * step_t;
	offset[5] -= heading[1] * step_t;

	MutatedLook::Input in;
	Atmosphere::Daypart_Mix(look.Hour, in.DayMix);
	in.Hour = look.Hour;
	in.Event = st.Event;
	in.EventLevel = st.EventLevel;
	in.Seconds = now;
	in.Seed = seed;
	in.StormKeep = st.StormKeep;
	in.Look = static_cast<MutatedLook::Variant>(Viewdiag_Mutated_Look());
	MutatedLook::Look m = MutatedLook::Evaluate(in);
	if (!MutatedLook::CLOUD_TOP_CUTOUT) {
		MutatedLook::Disable_Top_Cutout(m);
	}
	float const flicker = IonStormClass::Render_Ion_Calm() ? 0.0f : m.Flicker;	// Reduce flashes: no flicker.
	float const p[GPU_MUTANT_VEC4 * 4] = {
		m.Strength, m.Cover, m.Soft, m.Split,
		static_cast<float>(offset[0]), static_cast<float>(offset[1]), static_cast<float>(offset[2]), static_cast<float>(offset[3]),
		m.GapRgb[0], m.GapRgb[1], m.GapRgb[2], m.GapGain,
		m.ShadeRgb[0], m.ShadeRgb[1], m.ShadeRgb[2], m.ShadeDepth,
		m.EdgeRgb[0], m.EdgeRgb[1], m.EdgeRgb[2], m.EdgeGain,
		m.ToxicRgb[0], m.ToxicRgb[1], m.ToxicRgb[2], m.ToxicGain,
		static_cast<float>(offset[4]), static_cast<float>(offset[5]), m.ToxicCut, flicker,
		m.FlickerRgb[0], m.FlickerRgb[1], m.FlickerRgb[2], m.ShaftGain,
		m.ShaftRgb[0], m.ShaftRgb[1], m.ShaftRgb[2], m.MidGain,
		m.MidRgb[0], m.MidRgb[1], m.MidRgb[2], 0.0f,
		m.ShaftDir[0], m.ShaftDir[1], 0.0f, 0.0f,
		1.0f / MutatedLook::LAYER_A_PX, 1.0f / MutatedLook::LAYER_B_PX, 1.0f / MutatedLook::TOXIC_PX, MutatedLook::SHAFT_STEP_PX
	};
	std::memcpy(params, p, sizeof(params));
	GpuPost_Fx_Scene_Mutated(params);
}


/// Render-only helper: tries to load and parse a .cube override file from the working dir, data dir, or MIX path.
static bool Weather_Try_Read_Cube_File(std::string const & rel_path, ColorLut::Cube & out_cube)
{
	static constexpr std::uintmax_t MAX_CUBE_BYTES = 4u * 1024u * 1024u;
	auto try_disk = [&](std::filesystem::path const & p) -> bool {
		std::error_code ec;
		if (!std::filesystem::is_regular_file(p, ec) || ec) {
			return false;
		}
		std::uintmax_t const sz = std::filesystem::file_size(p, ec);
		if (ec || sz == 0 || sz > MAX_CUBE_BYTES) {
			return false;
		}
		std::ifstream in(p, std::ios::binary);
		if (!in) {
			return false;
		}
		std::string buf(static_cast<std::size_t>(sz), '\0');
		if (!in.read(buf.data(), static_cast<std::streamsize>(sz))) {
			return false;
		}
		return ColorLut::Parse_Cube(buf.data(), buf.size(), out_cube);
	};

	if (try_disk(std::filesystem::path(rel_path))) {
		return true;
	}
	std::string const data_dir = Data_Directory_Name();
	if (!data_dir.empty() && try_disk(std::filesystem::path(data_dir) / rel_path)) {
		return true;
	}
	CCFileClass mixed(rel_path.c_str());
	int const sz = mixed.Is_Available() ? mixed.Size() : 0;
	if (sz > 0 && static_cast<std::uintmax_t>(sz) <= MAX_CUBE_BYTES) {
		std::string buf(static_cast<std::size_t>(sz), '\0');
		if (mixed.Read(buf.data(), sz) == sz && ColorLut::Parse_Cube(buf.data(), buf.size(), out_cube)) {
			return true;
		}
	}
	return false;
}


static char const * Weather_Lut_Env_Slug(Atmosphere::Env env)
{
	switch (env) {
		case Atmosphere::ENV_TEMPERATE: return "temperate";
		case Atmosphere::ENV_DESERT:    return "desert";
		case Atmosphere::ENV_MUTATED:   return "mutated";
		case Atmosphere::ENV_TUNDRA:    return "tundra";
		case Atmosphere::ENV_TAIGA:     return "taiga";
		default:                        return nullptr;
	}
}


/// Hands the GPU world view this frame's atmosphere: the hour's colour ramp, weather desaturation,
/// fog and the ion storm's interference (gpupost.h GpuAtmosphere). Render-only.
static void Weather_Atmosphere(DaylightLookType const & look, float flash, bool strike, float flash_x, float flash_y)
{
	_IonExposureShown = 1.0f;
	if (!GpuPost_Fx_Scene_Recording()) {
		return;
	}
	float const day_k = Dev_Look(DEVLOOK_DAYLIGHT);
	GpuAtmosphere a;
	for (int c = 0; c < 3; c++) {
		a.SkyRel[c] = look.SkyRel[c];
		a.SunRel[c] = look.SunRel[c];
		a.FogRgb[c] = look.FogRgb[c];
		a.MoonLift[c] = look.MoonLift[c] * day_k;
	}
	a.ShadowMix = std::max(look.Hourly ? 0.25f * day_k : 0.0f, 0.55f * look.Grade * day_k);
	a.HighMix = std::max(look.Hourly ? 0.20f * day_k : 0.0f, 0.35f * look.Grade * day_k);
	a.Desaturate = std::clamp(look.Desaturate * Dev_Look(DEVLOOK_WEATHER), 0.0f, 0.6f);
	a.Fog = std::clamp(look.Fog * Dev_Look(DEVLOOK_HAZE), 0.0f, 0.62f);
	Atmosphere::Env const cur_env = Atmo_Env();
	bool const atmo_on = IonStormClass::Render_Atmosphere_On();
	bool const rich_atmo = (cur_env == Atmosphere::ENV_PACIFICNW || cur_env == Atmosphere::ENV_TOKYO) && atmo_on;
	a.FogHeightMix = (a.Fog > 0.005f && _WeatherDepthValid) ? 0.75f : 0.0f;
	a.DepthBias = static_cast<float>(_WeatherDepthBias);
	a.ZPixPerLepton = Weather_ZPix();
	a.FogHeightSpan = 600.0f;
	if (rich_atmo) {
		float wet = 0.0f, surf_rain = 0.0f, surf_snow = 0.0f, surf_dust = 0.0f;
		IonStormClass::Render_Surface_State(wet, surf_rain, surf_snow, surf_dust);
		float const cloud_f = IonStormClass::Render_Cloud_Cover();
		float const ion_f = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
		Atmosphere::CoastalLook const cl = Atmosphere::Evaluate_Coastal_Look(
			cur_env, Atmo_State(), look.Hour, wet, surf_rain, cloud_f, ion_f);
		a.RichFog = std::clamp(cl.RichFog * day_k, 0.0f, 1.0f);
		if (a.FogHeightMix > 0.0f) {
			a.FogHeightMix += 0.25f * a.RichFog;
		}
		a.FogHeightSpan -= 200.0f * a.RichFog;
		a.Vibrance = cl.Vibrance * day_k;
		a.OliveShift = cl.OliveShift * Dev_Look(DEVLOOK_WEATHER);
		a.FogHeightLo = cl.FogHeightLo;
		a.FogHeightHi = cl.FogHeightHi;
		float const sun_fog_k = 0.55f + 0.45f * (1.0f - std::clamp(look.Moon, 0.0f, 1.0f));
		for (int c = 0; c < 3; c++) {
			a.FogSunRgb[c] = cl.FogSunRgb[c] * sun_fog_k;
		}
		if (cur_env == Atmosphere::ENV_TOKYO && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_COLOR_LUT) == 0) {
			ColorLut::LookParams const lp = ColorLut::Evaluate(cur_env, Atmo_State(), look.Hour, wet, surf_rain, ion_f);
			if (lp.Strength > 0.001f) {
				static bool _tokyo_luts_init = false;
				static ColorLut::Cube _tokyo_cubes[4];
				static int _tokyo_lut_key = 0;
				static uint8_t _tokyo_strip[ColorLut::STRIP_BYTES];
				if (!_tokyo_luts_init) {
					static ColorLut::Preset const presets[4] = {
						ColorLut::PRESET_TOKYO_DAWN,
						ColorLut::PRESET_TOKYO_DAY,
						ColorLut::PRESET_TOKYO_DUSK,
						ColorLut::PRESET_TOKYO_NIGHT
					};
					static char const * const cube_files[4] = {
						"HD\\Terrain\\TKY\\lut_dawn.cube",
						"HD\\Terrain\\TKY\\lut_day.cube",
						"HD\\Terrain\\TKY\\lut_dusk.cube",
						"HD\\Terrain\\TKY\\lut_night.cube"
					};
					for (int i = 0; i < 4; ++i) {
						bool loaded = false;
						CCFileClass f(cube_files[i]);
						if (f.Is_Available() && f.Size() > 0 && f.Size() <= 4 * 1024 * 1024) {
							std::vector<char> buf(static_cast<size_t>(f.Size()));
							if (f.Open() && f.Read(buf.data(), static_cast<int>(buf.size())) == static_cast<int>(buf.size())) {
								loaded = ColorLut::Parse_Cube(buf.data(), buf.size(), _tokyo_cubes[i]);
							}
							f.Close();
						}
						if (!loaded) {
							_tokyo_cubes[i] = ColorLut::Build_Preset(presets[i], 0.0f);
						}
					}
					_tokyo_luts_init = true;
				}
				if (lp.QuantKey != _tokyo_lut_key) {
					ColorLut::Cube const blended = ColorLut::Blend_Daypart_Cubes(_tokyo_cubes, lp.DayMix, lp.Wet);
					ColorLut::Pack_Strip_Rgba8(blended, _tokyo_strip);
					_tokyo_lut_key = lp.QuantKey;
				}
				GpuPost_Fx_Scene_Color_Lut(_tokyo_strip, _tokyo_lut_key);
				a.LutStrength = std::clamp(lp.Strength * day_k, 0.0f, 1.0f);
				a.NeonProtect = lp.NeonProtect;
				a.WetContrast = lp.WetContrast * Dev_Look(DEVLOOK_WEATHER);
			}
		}
	}

	static bool lut_loaded[2][Atmosphere::ENV_COUNT] = {};
	static ColorLut::Cube lut_cubes[2][Atmosphere::ENV_COUNT][4] = {};
	static uint8_t lut_strip[ColorLut::STRIP_BYTES] = {};
	static int lut_strip_key = 0;

	if (atmo_on && cur_env != Atmosphere::ENV_TOKYO
		&& (Viewdiag_Effects_Off() & VIEWDIAG_OFF_COLOR_LUT) == 0 && ColorLut::Is_Supported_Env(cur_env)) {
		float wet = 0.0f, surf_rain = 0.0f, surf_snow = 0.0f, surf_dust = 0.0f;
		IonStormClass::Render_Surface_State(wet, surf_rain, surf_snow, surf_dust);
		float const ion_f = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
		ColorLut::LookParams const lp = ColorLut::Evaluate(cur_env, Atmo_State(), look.Hour, wet, surf_rain, ion_f);
		if (lp.Strength > 0.002f) {
			bool const snow_folder = (Scen != NULL && Scen->Theater == THEATER_SNOW)
				|| (Scen == NULL && (cur_env == Atmosphere::ENV_TUNDRA || cur_env == Atmosphere::ENV_TAIGA));
			int const tslot = snow_folder ? 1 : 0;
			int const eslot = static_cast<int>(cur_env);
			if (!lut_loaded[tslot][eslot]) {
				char const * const tdir = snow_folder ? "SNO" : "TEM";
				char const * const slug = Weather_Lut_Env_Slug(cur_env);
				static char const * const parts[4] = { "dawn", "day", "dusk", "night" };
				ColorLut::Preset presets[4];
				ColorLut::Env_Presets(cur_env, presets);
				for (int p = 0; p < 4; ++p) {
					bool ok = false;
					if (slug != nullptr) {
						std::string const p1 = std::string("HD\\Terrain\\") + tdir + "\\lut_" + slug + "_" + parts[p] + ".cube";
						ok = Weather_Try_Read_Cube_File(p1, lut_cubes[tslot][eslot][p]);
					}
					if (!ok) {
						std::string const p2 = std::string("HD\\Terrain\\") + tdir + "\\lut_" + parts[p] + ".cube";
						ok = Weather_Try_Read_Cube_File(p2, lut_cubes[tslot][eslot][p]);
					}
					if (!ok) {
						lut_cubes[tslot][eslot][p] = ColorLut::Build_Preset(presets[p], 0.0f);
					}
				}
				lut_loaded[tslot][eslot] = true;
			}
			int const full_key = (lp.QuantKey << 1) | tslot;
			if (full_key != lut_strip_key || lut_strip_key == 0) {
				ColorLut::Cube const blended = ColorLut::Blend_Daypart_Cubes(lut_cubes[tslot][eslot], lp.DayMix, lp.Wet);
				ColorLut::Pack_Strip_Rgba8(blended, lut_strip);
				lut_strip_key = (full_key != 0) ? full_key : 1;
			}
			GpuPost_Fx_Scene_Color_Lut(lut_strip, lut_strip_key);
			a.LutStrength = std::clamp(lp.Strength * day_k, 0.0f, 1.0f);
			a.NeonProtect = lp.NeonProtect;
			a.WetContrast = lp.WetContrast * Dev_Look(DEVLOOK_WEATHER);
		}
	}
	a.Interference = std::clamp(IonStormClass::Render_Interference() * Dev_Look(DEVLOOK_ION_STORM), 0.0f, 2.0f);
	/*
	 * Game seconds from RenderInterp::Game_Seconds() so weather fog drift and surges pause cleanly
	 * and scale with GameSpeed (frame-checksum mode returns deterministic tick milliseconds).
	 */
	double const game_s = RenderInterp::Game_Seconds();
	a.Clock = static_cast<float>(game_s);
	a.Static = 0.03f;
	a.JitterPx = 2.0f;
	a.ChromaPx = 1.0f;
	a.Seed = static_cast<float>(_InterfSeed % 997u);
	a.MapX = (TacticalMap != NULL) ? static_cast<float>(TacticalMap->TacPixelX) : 0.0f;
	a.MapY = (TacticalMap != NULL) ? static_cast<float>(TacticalMap->TacPixelY) : 0.0f;

	// The storm's look eases on game time, so a storm that breaks at once does not pop in.
	static float ion_eased = 0.0f;
	static double ion_sec = 0.0;
	static bool ion_init = false;
	float const ion_target = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
	double const raw_ion_dt = (!ion_init || game_s < ion_sec) ? -1.0 : (game_s - ion_sec);
	ion_sec = game_s;
	ion_init = true;
	if (raw_ion_dt < 0.0 || raw_ion_dt > 2.0) {
		ion_eased = ion_target;
	} else {
		float const ion_dt = static_cast<float>(raw_ion_dt);
		ion_eased += (ion_target - ion_eased) * (1.0f - std::exp(-ion_dt / WEATHER_ION_EASE_S));
		if (std::fabs(ion_eased - ion_target) < 0.002f) {
			ion_eased = ion_target;
		}
	}
	float const ion = ion_eased;
	if (ion > 0.002f && Scen != NULL) {
		a.IonStorm = ion;
		int const storm_free = Weather_Storm_Free_Ambient();
		float const strength = Viewdiag_Ion_Strength();
		a.IonExposure = IonAurora::Exposure_Gain(storm_free, Scen->CurrentAmbientLight, Weather_Ion_Dim(storm_free), ion, WEATHER_ION_MAX_GAIN);
		a.IonGrade = IonAurora::Grade_Share(ion, strength);
		IonAurora::Grade_Level(IonAurora::GRADE_GREEN, a.IonGradeGreen);
		Weather_Ion_Grade_Amber(a.IonGradeAmber);
		a.IonGradeLean = IonAurora::GRADE_LEAN;
		_IonExposureShown = a.IonExposure;
		a.IonNight = IonAurora::Night_Share(storm_free);
		if (IonStormClass::Render_Is_Storm_Split()) {
			typedef StormLight::SplitLook Split;
			a.IonSplit = std::clamp(ion * strength, 0.0f, 1.0f);
			a.IonGrade *= 1.0f - a.IonSplit;
			Split::Level(Split::LIGHT, 1.0f, a.IonSplitLight);
			Split::Level(Split::SHADE, Split::SHADE_GAIN, a.IonSplitShade);
			a.IonSplitFrom = Split::FROM * Split::Range(a.IonNight);
			a.IonSplitTo = Split::TO * Split::Range(a.IonNight);
		}
		a.IonLightSoften = IonAurora::LIGHT_SOFTEN;
		a.IonNeutral = IonAurora::NEUTRAL_NIGHT * a.IonNight * ion;
		a.ShadowMix *= 1.0f - WEATHER_ION_SKY_CUT * ion;
		a.HighMix *= 1.0f - WEATHER_ION_SKY_CUT * ion;
		a.Desaturate *= 1.0f - WEATHER_ION_SATURATE * ion;
		bool const calm = IonStormClass::Render_Ion_Calm();
		// Only a bolt has a place on the map; a flash without one lights no patch of sky.
		a.IonGlow = (calm || !strike) ? 0.0f : std::clamp(flash * ion, 0.0f, 1.5f);
		a.IonGlowX = flash_x;
		a.IonGlowY = flash_y;
		StormPaletteType palette;
		IonStormClass::Render_Storm_Palette(palette);
		for (int c = 0; c < 3; c++) {
			a.IonGlowRgb[c] = palette.Flash[c];
		}
		/*
		 * Aurora surge: a bolt lifts the light around its strike at once and it settles over game seconds.
		 * Its place is kept in map pixels, so it stays on the ground while the view scrolls.
		 */
		static float surge = 0.0f;
		static float surge_map_x = 0.0f;
		static float surge_map_y = 0.0f;
		static double surge_sec = 0.0;
		static bool surge_init = false;
		float const surge_dt = GameClock::Step_Dt(game_s, surge_sec, surge_init, 1.0f);
		surge *= std::exp(-surge_dt / WEATHER_ION_AURORA_SURGE_S);
		if (calm) {
			surge = 0.0f;
		} else if (strike) {
			float const lift = std::clamp(flash * ion, 0.0f, 1.0f);
			if (lift > surge) {
				surge = lift;
				surge_map_x = flash_x + a.MapX;
				surge_map_y = flash_y + a.MapY;
			}
		}
		a.IonSurge = surge;
		a.IonSurgeX = surge_map_x - a.MapX;
		a.IonSurgeY = surge_map_y - a.MapY;
		a.IonAuroraGain = ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_AURORA) != 0) ? 0.0f : WEATHER_ION_AURORA_GAIN * IonAurora::Aurora_Gain(storm_free, strength) * ion * Dev_Look(DEVLOOK_ION_STORM);
		a.IonAuroraClock = static_cast<float>(game_s);
		a.IonShimmer = calm ? 0.0f : 1.0f;
		IonAurora::Drift(game_s, a.IonDrift);
		GpuSprite_Set_Ion_Sheen(palette.Sheen[0], palette.Sheen[1], palette.Sheen[2]);
	} else if (flash > 0.01f && !IonStormClass::Render_Ion_Calm()) {
		// Ordinary thunderstorm local cloud flash glow outside Ion Storms.
		a.IonGlow = std::clamp(flash * 0.85f, 0.0f, 1.0f);
		a.IonGlowX = flash_x;
		a.IonGlowY = flash_y;
		a.IonGlowRgb[0] = 0.76f;
		a.IonGlowRgb[1] = 0.84f;
		a.IonGlowRgb[2] = 1.0f;
	}
	GpuPost_Fx_Scene_Atmosphere(a);
	Weather_Mutated_Light(look);
}


/// Render-only: a lightning bolt from the sky to the strike point that harms nothing. Its zigzag
/// comes from the weather hash; its segments are presentation objects the logic loop only ages.
static void Weather_Harmless_Bolt(Coord const & strike, unsigned seed)
{
	bool const gpu_bolt = ShaderFX::Replaces_Laser_Waves();
	RGBClass const inner(STORM_CPU_BOLT_INNER[0], STORM_CPU_BOLT_INNER[1], STORM_CPU_BOLT_INNER[2]);
	RGBClass const outer(STORM_CPU_BOLT_OUTER[0], STORM_CPU_BOLT_OUTER[1], STORM_CPU_BOLT_OUTER[2]);
	Coord from = strike;
	Coord to = strike;
	for (unsigned k = 0; to.Z < 200 * LEVEL_LEPTON_H && k < 512; k++) {
		unsigned const h = Weather_Hash(seed, k, 0xB017u);
		to.X += static_cast<int>(h % 257u) - 128;
		to.Y += static_cast<int>((h >> 9) % 257u) - 128;
		to.Z += LEVEL_LEPTON_H + static_cast<int>((h >> 18) % static_cast<unsigned>(2 * LEVEL_LEPTON_H + 1));
		LaserDrawClass * segment = new LaserDrawClass(from, to, 0, true, inner, outer, RGBClass(0, 0, 0), 10, true, false, 1, 0, false);
		if (gpu_bolt) {
			segment->FxStyle = LaserDrawClass::FX_LIGHTNING;
			segment->FxAnchor = strike;
		}
		from = to;
	}
	_FlashStrike = strike;
	_FlashHasStrike = true;
	Ambience::Lightning_At(strike);
}


void IonStormClass::Bench_Harmless_Bolt(Cell cell, unsigned seed)
{
	if (!Map.In_Radar(cell)) {
		return;
	}
	CellClass & cellptr = Map[cell];
	Coord strike(cell, cellptr.IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
	strike.Z += LEVEL_LEPTON_H * cellptr.Height;
	Weather_Flash(680);
	Weather_Harmless_Bolt(strike, seed);
}


/*
 * Harmless lightning (Definitive, outside the campaign and the tour): two in three of the weather's
 * own flashes strike open ground in the middle of this player's view, so bolts are seen to land now
 * and then in every regular storm. The flash and its thunder are the director's; the bolt does no
 * damage, plays no sound of its own and reads nothing but the map. A gameplay ion storm, from its
 * warning to its fade (ion interference above 0), keeps its own bolts instead.
 */
static void Weather_Harmless_Strike(Rect const & tactical_rect)
{
	if (TacticalMap == NULL || IonStormClass::Weather_Ion_Level() > 0 || _FlashHasStrike) {
		return;
	}
	unsigned const seed = Weather_Hash(static_cast<unsigned>(IonStormClass::Weather_Flash_Serial()), static_cast<unsigned>(Frame), 0x5717Bu);
	if (seed % 3u == 0u) {
		return;
	}
	for (unsigned k = 0; k < 6; k++) {
		unsigned const h = Weather_Hash(seed, k, 0xC311u);
		float const sx = (0.20f + 0.60f * static_cast<float>(h & 0xFFFFu) / 65535.0f) * static_cast<float>(tactical_rect.Width);
		float const row = (0.25f + 0.55f * static_cast<float>(h >> 16) / 65535.0f) * static_cast<float>(tactical_rect.Height);
		float x = 0.0f;
		float y = 0.0f;
		Weather_Unproject_Ground(sx, row, x, y);
		if (x < 0.0f || y < 0.0f || static_cast<int>(x) / CELL_LEPTON >= MAP_CELL_W || static_cast<int>(y) / CELL_LEPTON >= MAP_CELL_H) {
			continue;
		}
		Cell const cell(static_cast<int>(x) / CELL_LEPTON, static_cast<int>(y) / CELL_LEPTON);
		if (!Map.Is_Valid(cell) || !Map.In_Radar(cell)) {
			continue;
		}
		CellClass & cellptr = Map[cell];
		Coord strike(cell, cellptr.IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0);
		strike.Z += LEVEL_LEPTON_H * cellptr.Height;
		if (cellptr.Cell_Building() != NULL || cellptr.Cell_Techno() != NULL || Map.Is_Shrouded_Apparent(strike)) {
			continue;
		}
		Weather_Harmless_Bolt(strike, h);
		return;
	}
}


/*
 * ---------------------------------------------------------------------------------------------
 *  Revision 10 Lane B3b: Wind-driven 3D ballistic rain, bridge-deck & roof collision,
 *  upwind rain shadows, wind-biased splashes, and roof/bridge eave runoff.
 *  Render-only: separate deterministic LCG RNG, zero simulation writes, never touches Scen RNG.
 * ---------------------------------------------------------------------------------------------
 */
static int const MAX_BALLISTIC_DROPS = 12000;
static int const MAX_BALLISTIC_SPLASHES = 2048;
static int const MAX_EAVE_DRIPS = 160;
static int const MAX_ACTIVE_EAVE_DRIPS = 140;

struct BallisticDrop {
	float X, Y, Z, PrevZ;
	float VX, VY, VZ;
	float Surface;
	float Diameter;
	float Tau;
	float Depth;
	float Phase;
	float Life;
	float ShadowK;
	uint8_t Class;
	uint8_t SurfaceKind;
	bool Roof;
	bool Live;
};

struct BallisticSplash {
	float X, Y, Z;
	float VX, VY;
	float Age, Life;
	float Seed;
	uint8_t Class;
	uint8_t SurfaceKind;
	bool Roof;
	bool Active;
};

struct EaveDrip {
	float X, Y, Z, Surface;
	float VX, VY, VZ;
	float Age, Life;
	bool Live;
};

static BallisticDrop _RainDrops[MAX_BALLISTIC_DROPS] = {};
static BallisticSplash _RainSplashes[MAX_BALLISTIC_SPLASHES] = {};
static EaveDrip _EaveDrips[MAX_EAVE_DRIPS] = {};
static int _RainDropEnd = 0;
static int _RainSplashCursor = 0;
static int _RainDripCursor = 0;
static unsigned _RainEaveScanIdx = 0;
static uint32_t _RainRng = 0x9E3779B9u;
static double _RainLastGameS = -1.0;
static double _RainDriftAlong = 0.0;
static double _RainDriftAcross = 0.0;
static unsigned _RainLastSeed = 0xFFFFFFFFu;
static bool _RainWasActive = false;

static inline uint32_t Rain_Next_U32(void)
{
	_RainRng = _RainRng * 1664525u + 1013904223u;
	return _RainRng;
}

static inline float Rain_Rand01(void)
{
	return static_cast<float>(Rain_Next_U32() >> 8) * (1.0f / 16777216.0f);
}

static inline float Rain_Rand(float lo, float hi)
{
	return lo + (hi - lo) * Rain_Rand01();
}

static void Rain_Reset_Pools(bool reset_drift)
{
	for (int i = 0; i < _RainDropEnd; ++i) _RainDrops[i].Live = false;
	_RainDropEnd = 0;
	for (int i = 0; i < MAX_BALLISTIC_SPLASHES; ++i) _RainSplashes[i].Active = false;
	for (int i = 0; i < MAX_EAVE_DRIPS; ++i) _EaveDrips[i].Live = false;
	_RainSplashCursor = 0;
	_RainDripCursor = 0;
	if (reset_drift) {
		_RainDriftAlong = 0.0;
		_RainDriftAcross = 0.0;
	}
	VfxDemo::Rain_Alpha_Verts().clear();
	VfxDemo::Rain_Add_Verts().clear();
	VfxDemo::Get_Rain_Frame().Enabled = false;
	_RainWasActive = false;
}

static inline float Rain_Depth_Code(float ground_row, bool roof, Rect const & tactical_rect)
{
	if (roof || !_WeatherDepthValid) {
		return 0.0f;
	}
	int const z = std::clamp(Weather_Gpu_Depth_Key(ground_row, tactical_rect) + _WeatherDepthBias - WEATHER_DEPTH_SLACK, 0, 0xFFFF);
	return static_cast<float>(z + 1);
}

static inline void Rain_Push(std::vector<VfxDemo::RainVert> & out, float x, float y, float u, float v, float kind, float depth_code, float k1, float k2, float k3, float r, float g, float b, float a)
{
	out.push_back(VfxDemo::RainVert{ x, y, u, v, kind + 16.0f * depth_code, k1, k2, k3, r, g, b, a });
}

static void Rain_Push_Streak(std::vector<VfxDemo::RainVert> & out, float hx, float hy, float tx, float ty, float kind, float depth_code, float hw, float tail, float r, float g, float b, float a)
{
	if (out.size() + 4 > static_cast<size_t>(VfxDemo::RainPhysics::MAX_RAIN_VERTS)) return;
	float dx = hx - tx;
	float dy = hy - ty;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.5f || a <= 0.004f) return;
	dx /= len;
	dy /= len;
	float const nx = -dy;
	float const ny = dx;
	float const wd = hw + 1.0f;
	float const ex = hx + dx * wd;
	float const ey = hy + dy * wd;
	float const v0 = -wd / len;
	Rain_Push(out, ex + nx * wd, ey + ny * wd,  wd, v0,   kind, depth_code, hw, len, tail, r, g, b, a);
	Rain_Push(out, ex - nx * wd, ey - ny * wd, -wd, v0,   kind, depth_code, hw, len, tail, r, g, b, a);
	Rain_Push(out, tx - nx * wd, ty - ny * wd, -wd, 1.0f, kind, depth_code, hw, len, tail, r, g, b, a);
	Rain_Push(out, tx + nx * wd, ty + ny * wd,  wd, 1.0f, kind, depth_code, hw, len, tail, r, g, b, a);
}

static void Rain_Push_Disc(std::vector<VfxDemo::RainVert> & out, float cx, float cy, float rx, float ry, float kind, float depth_code, float p1, float r, float g, float b, float a)
{
	if (out.size() + 4 > static_cast<size_t>(VfxDemo::RainPhysics::MAX_RAIN_VERTS)) return;
	if (rx < 0.2f || ry < 0.1f || a <= 0.004f) return;
	float const ex = rx + 1.5f;
	float const ey = ry + 1.5f;
	float const ux = ex / rx;
	float const uy = ey / ry;
	Rain_Push(out, cx - ex, cy - ey, -ux, -uy, kind, depth_code, p1, 0.0f, 0.0f, r, g, b, a);
	Rain_Push(out, cx + ex, cy - ey,  ux, -uy, kind, depth_code, p1, 0.0f, 0.0f, r, g, b, a);
	Rain_Push(out, cx + ex, cy + ey,  ux,  uy, kind, depth_code, p1, 0.0f, 0.0f, r, g, b, a);
	Rain_Push(out, cx - ex, cy + ey, -ux,  uy, kind, depth_code, p1, 0.0f, 0.0f, r, g, b, a);
}

static void Rain_Spawn_Drop(BallisticDrop & p, int w, int h, float margin_l, float margin_r, float margin_t, float margin_b,
	float fall_px, float zpx_norm, float u_base_lep, float dxl, float dyl, bool initial)
{
	float const roll = Rain_Rand01();
	if (roll < 0.18f) {
		p.Class = 0;
		p.Diameter = Rain_Rand(2.6f, 4.4f);
	} else if (roll < 0.65f) {
		p.Class = 1;
		p.Diameter = Rain_Rand(1.1f, 2.5f);
	} else {
		p.Class = 2;
		p.Diameter = Rain_Rand(0.4f, 1.0f);
	}
	p.VZ = VfxDemo::RainPhysics::Terminal_Speed_Mps(p.Diameter) * (102.0f / zpx_norm);
	p.Tau = VfxDemo::RainPhysics::Relax_Tau_Sec(p.Diameter);
	float const vx = Rain_Rand(-margin_l, static_cast<float>(w) + margin_r);
	float const vg = Rain_Rand(-margin_t, static_cast<float>(h) + margin_b);
	Weather_Unproject_Ground(vx, vg, p.X, p.Y);
	float surf = 0.0f;
	uint8_t skind = 0;
	bool roof = false;
	Weather_Surface_At_Rain(p.X, p.Y, 1.0e5f, 1.0e5f, surf, skind, roof);
	p.Surface = surf;
	p.SurfaceKind = skind;
	p.Roof = roof;
	float const above_lep = fall_px * Rain_Rand(0.65f, 1.45f) / zpx_norm;
	p.Z = surf + (initial ? above_lep * Rain_Rand01() : above_lep);
	p.PrevZ = p.Z;
	float const shear = VfxDemo::RainPhysics::Log_Shear(p.Z - surf);
	float const hspd = u_base_lep * shear * Rain_Rand(0.85f, 1.15f);
	p.VX = dxl * hspd;
	p.VY = dyl * hspd;
	p.Depth = Rain_Rand01();
	p.Phase = Rain_Rand(0.0f, 6.2831853f);
	p.Life = Rain_Rand(1.8f, 3.8f);
	p.ShadowK = 1.0f;
	p.Live = true;
}

static void Rain_Spawn_Splash(float x, float y, float z, float vx, float vy, uint8_t cls, uint8_t skind, bool roof, float life)
{
	BallisticSplash & s = _RainSplashes[_RainSplashCursor];
	_RainSplashCursor = (_RainSplashCursor + 1) % MAX_BALLISTIC_SPLASHES;
	s.X = x;
	s.Y = y;
	s.Z = z;
	s.VX = vx;
	s.VY = vy;
	s.Age = 0.0f;
	s.Life = life;
	s.Seed = Rain_Rand01();
	s.Class = cls;
	s.SurfaceKind = skind;
	s.Roof = roof;
	s.Active = true;
}

static void Rain_Update_Emit(float ox, float oy, int w, int h, Rect const & tactical_rect, float eff_precip, float wind_storm, float flash_env)
{
	double const game_s = RenderInterp::Game_Seconds();
	float rain_dt = 0.0f;
	if (_RainLastGameS >= 0.0 && game_s >= _RainLastGameS) {
		rain_dt = static_cast<float>(std::clamp(game_s - _RainLastGameS, 0.0, 0.12));
	} else if (game_s < _RainLastGameS) {
		Rain_Reset_Pools(true);
	}
	_RainLastGameS = game_s;

	unsigned const squall_seed = Weather_Seed();
	if (squall_seed != _RainLastSeed) {
		_RainLastSeed = squall_seed;
		_RainRng = squall_seed ^ 0xA341316Cu;
		if (_RainRng == 0u) _RainRng = 0x9E3779B9u;
		Rain_Reset_Pools(true);
	}

	auto & alpha_verts = VfxDemo::Rain_Alpha_Verts();
	auto & add_verts = VfxDemo::Rain_Add_Verts();
	alpha_verts.clear();
	add_verts.clear();

	if (eff_precip <= 0.02f || w <= 0 || h <= 0) {
		if (_RainWasActive) {
			Rain_Reset_Pools(false);
		} else {
			VfxDemo::Get_Rain_Frame().Enabled = false;
		}
		return;
	}
	_RainWasActive = true;

	float const zpx = Weather_ZPix();
	float const zpx_norm = std::max(zpx, 0.05f);
	bool const urban_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
	float const amb = std::clamp(Weather_Shown_Ambient() / 100.0f, 0.14f, 1.1f);
	RainLook::StreakProfile const rl = RainLook::Rain_Streaks(eff_precip, amb, urban_tokyo);

	float wind_e = 1.0f, wind_n = 0.0f;
	IonStormClass::Render_Wind(wind_e, wind_n);
	float const wind_len = std::max(std::hypot(wind_e, wind_n), 0.001f);
	wind_e /= wind_len;
	wind_n /= wind_len;
	float const dxl = wind_e;
	float const dyl = -wind_n;
	float const sim_wind_f = static_cast<float>(IonStormClass::Sim_Wind_Speed()) / 1024.0f;
	float const u_base_lep = 180.0f + 560.0f * sim_wind_f + 420.0f * wind_storm + 260.0f * eff_precip;
	_RainDriftAlong += static_cast<double>(u_base_lep * 0.85f * rain_dt);
	_RainDriftAcross += static_cast<double>(u_base_lep * 0.10f * std::sin(static_cast<float>(game_s) * 0.13f) * rain_dt);
	float const drift_along = static_cast<float>(_RainDriftAlong);
	float const drift_across = static_cast<float>(_RainDriftAcross);

	float const fall_px = 360.0f;
	float const typical_fall_s = 1.15f;
	float const wind_dir_sx = (dxl - dyl) * (24.0f / 256.0f) * u_base_lep * 1.45f * typical_fall_s;
	float const wind_sx_pad = std::fabs(wind_dir_sx);
	float const wind_sy_pad = std::fabs((dxl + dyl) * (12.0f / 256.0f) * u_base_lep * 1.45f * typical_fall_s);
	float const base_side = 220.0f;
	float const margin_l = base_side + std::max(0.0f, wind_dir_sx) + 0.45f * wind_sx_pad;
	float const margin_r = base_side + std::max(0.0f, -wind_dir_sx) + 0.45f * wind_sx_pad;
	float const margin_t = 120.0f + 0.35f * wind_sy_pad;
	float const margin_b = fall_px * 1.55f + 80.0f + 0.55f * wind_sy_pad;

	float const area = Atmosphere::Zoomed_View_Area(w, h, TacticalScreenRect.Width, TacticalScreenRect.Height);
	float const view_k = std::clamp(std::sqrt(std::max(area, 0.0f)), 0.25f, 1.0f);
	float const band = std::clamp((static_cast<float>(w) + margin_l + margin_r) / std::max(static_cast<float>(w) + 440.0f, 1.0f), 1.0f, 1.85f);
	float const base_drops = urban_tokyo ? 11500.0f : 10000.0f;
	int const active = std::clamp(static_cast<int>(base_drops * view_k * band * eff_precip * (0.65f + 0.55f * wind_storm)), 0, MAX_BALLISTIC_DROPS);

	DaylightLookType rain_day;
	IonStormClass::Render_Daylight_Look(rain_day);
	float const r_sky_r = std::clamp(rain_day.SkyRel[0], 0.65f, 1.1f);
	float const r_sky_g = std::clamp(rain_day.SkyRel[1], 0.65f, 1.1f);
	float const r_sky_b = std::clamp(rain_day.SkyRel[2], 0.65f, 1.1f);
	float const ionf = static_cast<float>(std::clamp(IonStormClass::Weather_Ion_Level(), 0, 1024)) / 1024.0f;
	StormPaletteType palette;
	IonStormClass::Render_Storm_Palette(palette);
	float const rain_lum = rl.RainLum;
	float const rain_night_a = rl.NightAlpha;
	float const cr = (WEATHER_RAIN_R + palette.RainShift[0] * ionf) / 255.0f * rain_lum * r_sky_r;
	float const cg = (WEATHER_RAIN_G + palette.RainShift[1] * ionf) / 255.0f * rain_lum * r_sky_g;
	float const cb = (WEATHER_RAIN_B + palette.RainShift[2] * ionf) / 255.0f * rain_lum * r_sky_b;
	float const rain_alpha = rl.HeadAlpha;
	float const rain_hw = rl.HalfWidth;
	float const sr = 205.0f / 255.0f * rain_lum * r_sky_r;
	float const sg = 216.0f / 255.0f * rain_lum * r_sky_g;
	float const sb = 236.0f / 255.0f * rain_lum * r_sky_b;

	VfxDemo::RainImpulse const * impulses = nullptr;
	int const impulse_count = VfxDemo::Get_Rain_Impulses(impulses);
	bool const occ_ready = GpuLight_Get_Occluder_Texture(nullptr);
	uint16_t const * occ_buf = occ_ready ? GpuLight_Occluders() : nullptr;
	int const occ_w = GPU_LIGHT_OCC_W;
	int const occ_h = GPU_LIGHT_OCC_H;
	float const time_s = static_cast<float>(game_s);
	float const sh_ease = (rain_dt > 0.0f) ? (1.0f - std::exp(-rain_dt * 6.0f)) : 0.0f;

	float const cull_l = margin_l + 140.0f;
	float const cull_r = static_cast<float>(w) + margin_r + 140.0f;
	float const cull_t = fall_px * 1.8f + 180.0f;
	float const cull_b = static_cast<float>(h) + margin_b + 140.0f;
	float const fw = static_cast<float>(w);
	float const fh = static_cast<float>(h);

	int const drop_end = std::max(active, _RainDropEnd);
	_RainDropEnd = active;
	for (int i = 0; i < drop_end; ++i) {
		BallisticDrop & p = _RainDrops[i];
		if (i >= active) {
			p.Live = false;
			continue;
		}
		if (!p.Live) {
			Rain_Spawn_Drop(p, w, h, margin_l, margin_r, margin_t, margin_b, fall_px, zpx_norm, u_base_lep, dxl, dyl, true);
		}

		float spd_mul = 1.0f, veer_rad = 0.0f, curtain_k = 1.0f;
		VfxDemo::RainPhysics::Gust_Field(p.X, p.Y, drift_along, drift_across, wind_e, wind_n, time_s, wind_storm, squall_seed, spd_mul, veer_rad, curtain_k);

		float imp_vx = 0.0f, imp_vy = 0.0f, imp_vz = 0.0f;
		if (impulse_count > 0 && impulses != nullptr) {
			for (int k = 0; k < impulse_count; ++k) {
				VfxDemo::RainImpulse const & imp = impulses[k];
				float const dx = p.X - imp.WX;
				float const dy = p.Y - imp.WY;
				float const dz = p.Z - imp.WZ;
				float bvx = 0.0f, bvy = 0.0f, bvz = 0.0f;
				VfxDemo::RainPhysics::Blast_Impulse_At(dx, dy, dz, imp.Age, imp.Radius, imp.Strength, bvx, bvy, bvz);
				imp_vx += bvx;
				imp_vy += bvy;
				imp_vz += bvz;
				if (imp.Swirl) {
					float const dist = std::hypot(dx, dy);
					if (dist > 16.0f && dist < imp.Radius) {
						float const swirl_k = (1.0f - dist / imp.Radius) * std::exp(-imp.Age * 2.0f) * imp.Strength * 0.45f;
						imp_vx += (-dy / dist) * swirl_k;
						imp_vy += ( dx / dist) * swirl_k;
					}
				}
			}
		}

		bool under_bridge = false;
		float deck_z = 0.0f;
		if (rain_dt > 0.0f) {
			float const shear = VfxDemo::RainPhysics::Log_Shear(p.Z - p.Surface);
			float const target_spd = u_base_lep * spd_mul * shear;
			float const cv = std::cos(veer_rad);
			float const sv = std::sin(veer_rad);
			float const ux = (dxl * cv - dyl * sv) * target_spd + imp_vx;
			float const uy = (dxl * sv + dyl * cv) * target_spd + imp_vy;
			float const drag = 1.0f - std::exp(-rain_dt / std::max(p.Tau, 0.04f));
			p.VX += (ux - p.VX) * drag;
			p.VY += (uy - p.VY) * drag;
			p.PrevZ = p.Z;
			p.X += p.VX * rain_dt;
			p.Y += p.VY * rain_dt;
			p.Z += (-p.VZ + imp_vz) * rain_dt;
			p.Life -= rain_dt;

			Rain_Sample_Cell(p.X, p.Y, p.Z, p.PrevZ, p.Surface, p.SurfaceKind, p.Roof, under_bridge, deck_z);

			if (p.Z <= p.Surface) {
				if (Weather_Cell_Clear(p.X, p.Y)) {
					float lsx = 0.0f, lrow = 0.0f;
					Weather_Project_Ground(p.X, p.Y, lsx, lrow);
					float const lsy = lrow - p.Surface * zpx;
					if (lsx >= -40.0f && lsx <= fw + 40.0f && lsy >= -40.0f && lsy <= fh + 40.0f) {
						bool const do_splash = (p.Class == 0)
							|| (p.Class == 1 && Rain_Rand01() < 0.72f)
							|| (p.Class == 2 && p.SurfaceKind >= 1 && Rain_Rand01() < 0.24f);
						if (do_splash) {
							float const life = rl.SplashLife * (p.Class == 0 ? 1.15f : (p.Class == 1 ? 0.92f : 0.72f));
							Rain_Spawn_Splash(p.X, p.Y, p.Surface, p.VX, p.VY, p.Class, p.SurfaceKind, p.Roof, life);
						}
					}
				}
				Rain_Spawn_Drop(p, w, h, margin_l, margin_r, margin_t, margin_b, fall_px, zpx_norm, u_base_lep, dxl, dyl, false);
				continue;
			}
			if (p.Life <= 0.0f) {
				Rain_Spawn_Drop(p, w, h, margin_l, margin_r, margin_t, margin_b, fall_px, zpx_norm, u_base_lep, dxl, dyl, false);
				continue;
			}
		} else {
			float cur_surf = p.Surface;
			uint8_t cur_kind = p.SurfaceKind;
			bool cur_roof = p.Roof;
			Rain_Sample_Cell(p.X, p.Y, p.Z, p.PrevZ, cur_surf, cur_kind, cur_roof, under_bridge, deck_z);
		}

		float sx = 0.0f, ground_row = 0.0f;
		Weather_Project_Ground(p.X, p.Y, sx, ground_row);
		float const hy = ground_row - p.Z * zpx;
		if (sx < -cull_l || sx > cull_r || hy < -cull_t || ground_row > cull_b) {
			if (rain_dt > 0.0f) {
				Rain_Spawn_Drop(p, w, h, margin_l, margin_r, margin_t, margin_b, fall_px, zpx_norm, u_base_lep, dxl, dyl, false);
			}
			continue;
		}
		if (sx < -80.0f || sx > fw + 80.0f || hy < -80.0f || hy > fh + 100.0f) continue;
		if (!Weather_Cell_Clear(p.X, p.Y)) continue;

		// Fast upwind rain-shadow attenuation (1 sample upwind, smoothly eased).
		float const dist_up = 224.0f + 160.0f * (0.5f + 0.5f * std::sin(p.Phase));
		float const ux_lep = p.X - dxl * dist_up;
		float const uy_lep = p.Y - dyl * dist_up;
		float occ_up = p.Z;
		if (ux_lep >= 0.0f && uy_lep >= 0.0f) {
			int const ucx = static_cast<int>(ux_lep) / CELL_LEPTON;
			int const ucy = static_cast<int>(uy_lep) / CELL_LEPTON;
			if (ucx >= 0 && ucy >= 0 && ucx < MAP_CELL_W && ucy < MAP_CELL_H) {
				if (occ_buf != nullptr && ucx < occ_w && ucy < occ_h) {
					occ_up = static_cast<float>(occ_buf[ucy * occ_w + ucx]) / GPU_LIGHT_OCC_SCALE;
				} else {
					Cell const uc(ucx, ucy);
					if (Map.Is_Valid(uc)) {
						CellClass const & ucell = Map[uc];
						occ_up = static_cast<float>(ucell.Height * LEVEL_LEPTON_H);
						BuildingClass const * ub = ucell.Cell_Building();
						if (ub != NULL && ub->Class != NULL) {
							occ_up += static_cast<float>(std::clamp(ub->Class->Lepton_Dimensions().Z, LEVEL_LEPTON_H, LEVEL_LEPTON_H * 10));
						}
					}
				}
			}
		}
		float const slant_ratio = std::clamp(std::hypot(p.VX, p.VY) / std::max(p.VZ, 200.0f), 0.12f, 1.5f);
		float const target_shadow = VfxDemo::RainPhysics::Rain_Shadow_Factor(occ_up - p.Z, dist_up, slant_ratio);
		p.ShadowK += (target_shadow - p.ShadowK) * sh_ease;

		float const vsx = (p.VX - p.VY) * (24.0f / 256.0f);
		float const vsy = (p.VX + p.VY) * (12.0f / 256.0f) - (-p.VZ + imp_vz) * zpx;
		float const depth_scale = 0.72f + 0.50f * p.Depth;
		float const min_len = (p.Class == 0) ? 10.0f : ((p.Class == 1) ? 7.0f : 6.0f);
		float const max_len = (p.Class == 0) ? 78.0f : ((p.Class == 1) ? 58.0f : 38.0f);
		float streak_len = 0.0f, e_gain = 1.0f;
		VfxDemo::RainPhysics::Shutter_Streak(vsx, vsy, VfxDemo::RainPhysics::SHUTTER_SEC,
			min_len * depth_scale, max_len * depth_scale, streak_len, e_gain);
		float const vlen = std::max(std::hypot(vsx, vsy), 1.0f);
		float const dir_x = vsx / vlen;
		float const dir_y = vsy / vlen;

		float const cls_alpha = (p.Class == 0) ? 1.24f : ((p.Class == 1) ? 0.98f : 0.62f);
		float const cls_hw = (p.Class == 0) ? (0.76f + 0.34f * p.Depth)
			: ((p.Class == 1) ? (0.56f + 0.28f * p.Depth) : (0.42f + 0.22f * p.Depth));
		float const cls_tail = (p.Class == 0) ? 0.12f : ((p.Class == 1) ? 0.06f : 0.0f);
		float const gust_contrast = std::pow(std::max(curtain_k, 0.1f), 1.25f);
		float opacity = rain_alpha * cls_alpha * (0.65f + 0.45f * p.Depth) * gust_contrast * e_gain * p.ShadowK;
		if (under_bridge && p.Z < deck_z - 12.0f) {
			opacity *= 0.14f;
		}
		opacity = std::clamp(opacity, 0.0f, 0.92f);
		if (opacity <= 0.004f) continue;

		float const depth_code = Rain_Depth_Code(ground_row, p.Roof, tactical_rect);
		float const hx = ox + sx + 0.5f;
		float const hy_f = oy + hy + 0.5f;
		Rain_Push_Streak(alpha_verts, hx, hy_f, hx - dir_x * streak_len, hy_f - dir_y * streak_len,
			0.0f, depth_code, rain_hw * cls_hw, cls_tail, cr, cg, cb, opacity);
	}

	// Surface-differentiated wind-biased splashes & glints.
	float const wet_k = std::max(_GradeWet, eff_precip * 0.75f);
	for (int i = 0; i < MAX_BALLISTIC_SPLASHES; ++i) {
		BallisticSplash & s = _RainSplashes[i];
		if (!s.Active) continue;
		if (rain_dt > 0.0f) {
			s.Age += rain_dt;
			if (s.Age >= s.Life) {
				s.Active = false;
				continue;
			}
		}
		if (!Weather_Cell_Clear(s.X, s.Y)) continue;
		float fsx = 0.0f, frow = 0.0f;
		Weather_Project_Ground(s.X, s.Y, fsx, frow);
		float const sy = frow - s.Z * zpx;
		if (fsx < -40.0f || fsx > fw + 40.0f || sy < -40.0f || sy > fh + 40.0f) continue;

		float const u = std::clamp(s.Age / std::max(s.Life, 0.01f), 0.0f, 1.0f);
		float const fade = (1.0f - u) * (1.0f - u) * rain_night_a;
		float const x = ox + fsx + 0.5f;
		float const y = oy + sy + 0.5f;
		float const depth_code = Rain_Depth_Code(frow, s.Roof, tactical_rect);

		float wsx = (s.VX - s.VY) * (24.0f / 256.0f);
		float wsy = (s.VX + s.VY) * (12.0f / 256.0f);
		float wlen = std::hypot(wsx, wsy);
		if (wlen < 1.0f) {
			wsx = (dxl - dyl) * 24.0f;
			wsy = (dxl + dyl) * 12.0f;
			wlen = std::max(std::hypot(wsx, wsy), 1.0f);
		}
		float const wdx = wsx / wlen;
		float const wdy = wsy / wlen;

		if (s.SurfaceKind == 2) {
			float const rx = (s.Class == 0 ? 3.2f : 2.2f) + (s.Class == 0 ? 8.5f : 5.5f) * u;
			Rain_Push_Disc(alpha_verts, x, y, rx, rx * 0.5f, 2.0f, depth_code, 0.24f, sr, sg, sb, 0.62f * rain_night_a * (1.0f - u));
			if (u > 0.16f) {
				float const rx2 = rx * 0.56f;
				Rain_Push_Disc(alpha_verts, x, y, rx2, rx2 * 0.5f, 2.0f, depth_code, 0.28f, sr, sg, sb, 0.34f * rain_night_a * (1.0f - u));
			}
			if (s.Class == 0 && s.Age < 0.085f) {
				float const cu = s.Age / 0.085f;
				float const ch = 5.2f * std::sin(3.14159265f * cu);
				Rain_Push_Streak(alpha_verts, x + wdx * 1.4f * cu, y - ch, x, y, 1.0f, depth_code, 0.55f, 0.15f, sr, sg, sb, 0.72f * (1.0f - cu) * rain_night_a);
			}
			if (wet_k > 0.22f && s.Age < 0.14f && (i % rl.GlintMod) == 0) {
				float const ga = (urban_tokyo ? 0.36f : 0.28f) * rain_night_a * wet_k * (1.0f - s.Age / 0.14f);
				Rain_Push_Disc(add_verts, x, y, 1.7f, 1.15f, 4.0f, depth_code, 0.0f, 0.88f * rain_lum * r_sky_r, 0.92f * rain_lum * r_sky_g, rain_lum * r_sky_b, ga);
			}
		} else if (s.SurfaceKind == 1) {
			int const fan_n = (s.Class == 0) ? 3 : 2;
			float const kick = 4.0f * u * (1.0f - u);
			for (int f = 0; f < fan_n; ++f) {
				float const spread = (fan_n == 3) ? (static_cast<float>(f - 1) * 0.65f) : ((f == 0 ? -0.45f : 0.55f));
				float const bias = (f == 1 || (fan_n == 2 && f == 1)) ? 1.35f : 0.90f;
				float const fx = wdx * bias - wdy * spread;
				float const fy = wdy * bias + wdx * spread;
				float const flen = std::max(std::hypot(fx, fy), 0.1f);
				float const ux = fx / flen;
				float const uy = fy / flen;
				float const reach = (1.6f + 4.4f * u) * (s.Class == 0 ? 1.15f : 0.85f);
				float const up = (s.Class == 0 ? 4.4f : 3.0f) * kick * (0.75f + 0.35f * s.Seed);
				Rain_Push_Streak(alpha_verts, x + ux * reach, y + uy * reach * 0.45f - up,
					x + ux * reach * 0.40f, y + uy * reach * 0.18f - up * 0.35f,
					1.0f, depth_code, 0.50f, 0.0f, sr, sg, sb, 0.62f * fade);
			}
			if (eff_precip > 0.42f && s.Class <= 1 && (i % 3) == 0 && s.Age < 0.14f) {
				float const mu = s.Age / 0.14f;
				Rain_Push_Disc(alpha_verts, x + wdx * 1.5f * mu, y - 1.8f - 1.2f * mu, 4.4f + 2.2f * mu, 2.7f + 1.3f * mu,
					3.0f, depth_code, 0.38f, sr, sg, sb, rl.SprayAlpha * eff_precip * rain_night_a * (1.0f - mu));
			}
			if (wet_k > 0.22f && s.Age < 0.14f && (i % rl.GlintMod) == 0) {
				float const ga = (urban_tokyo ? 0.36f : 0.28f) * rain_night_a * wet_k * (1.0f - s.Age / 0.14f);
				Rain_Push_Disc(add_verts, x, y, 1.6f, 1.1f, 4.0f, depth_code, 0.0f, 0.88f * rain_lum * r_sky_r, 0.92f * rain_lum * r_sky_g, rain_lum * r_sky_b, ga);
			}
		} else {
			// Soft soil absorption fleck (dim, muted, no bright ring).
			float const rx = 1.1f + 2.0f * u;
			Rain_Push_Disc(alpha_verts, x, y, rx, rx * 0.55f, 3.0f, depth_code, 0.35f, sr * 0.78f, sg * 0.78f, sb * 0.76f, 0.18f * fade);
		}
	}

	// Roof & bridge eave runoff drips (sparse rotating scan when heavy rain > 0.45).
	int live_drips = 0;
	for (int i = 0; i < MAX_EAVE_DRIPS; ++i) {
		if (_EaveDrips[i].Live) ++live_drips;
	}
	if (eff_precip > 0.45f && rain_dt > 0.0f && live_drips < MAX_ACTIVE_EAVE_DRIPS) {
		static int const N_DX[4] = { 1, -1, 0, 0 };
		static int const N_DY[4] = { 0, 0, 1, -1 };
		int const grid_w = 12;
		int const grid_h = 8;
		int const grid_n = grid_w * grid_h;
		for (int s = 0; s < 16 && live_drips < MAX_ACTIVE_EAVE_DRIPS; ++s) {
			unsigned const slot = _RainEaveScanIdx % static_cast<unsigned>(grid_n);
			_RainEaveScanIdx++;
			int const gx = static_cast<int>(slot % static_cast<unsigned>(grid_w));
			int const gy = static_cast<int>(slot / static_cast<unsigned>(grid_w));
			float const vx = (static_cast<float>(gx) + Rain_Rand01()) * fw / static_cast<float>(grid_w);
			float const vg = (static_cast<float>(gy) + Rain_Rand01()) * fh / static_cast<float>(grid_h);
			float wx = 0.0f, wy = 0.0f;
			Weather_Unproject_Ground(vx, vg, wx, wy);
			if (wx < 0.0f || wy < 0.0f) continue;
			int const cx = static_cast<int>(wx) / CELL_LEPTON;
			int const cy = static_cast<int>(wy) / CELL_LEPTON;
			if (cx <= 0 || cy <= 0 || cx >= MAP_CELL_W - 1 || cy >= MAP_CELL_H - 1) continue;
			Cell const c(cx, cy);
			if (!Map.Is_Valid(c)) continue;
			CellClass const & cell = Map[c];
			float const base_z = static_cast<float>(cell.Height * LEVEL_LEPTON_H);
			float top_z = 0.0f;
			bool has_edge_src = false;
			bool is_bridge = false;
			BuildingClass const * b = cell.Cell_Building();
			if (b != NULL && b->Class != NULL) {
				int const roof_h = std::clamp(b->Class->Lepton_Dimensions().Z, LEVEL_LEPTON_H, LEVEL_LEPTON_H * 10);
				top_z = base_z + static_cast<float>(roof_h);
				has_edge_src = true;
			} else if (cell.IsUnderBridge) {
				top_z = base_z + static_cast<float>(cell.Bridge_Height_Leptons(Coord(static_cast<int>(wx), static_cast<int>(wy), static_cast<int>(base_z))));
				has_edge_src = true;
				is_bridge = true;
			}
			if (!has_edge_src) continue;
			int const start_dir = static_cast<int>(Rain_Next_U32() & 3u);
			for (int di = 0; di < 4; ++di) {
				int const d = (start_dir + di) & 3;
				Cell const nc(cx + N_DX[d], cy + N_DY[d]);
				if (!Map.Is_Valid(nc)) continue;
				CellClass const & ncell = Map[nc];
				float ntop = static_cast<float>(ncell.Height * LEVEL_LEPTON_H);
				BuildingClass const * nb = ncell.Cell_Building();
				if (nb != NULL && nb->Class != NULL) {
					ntop += static_cast<float>(std::clamp(nb->Class->Lepton_Dimensions().Z, LEVEL_LEPTON_H, LEVEL_LEPTON_H * 10));
				} else if (ncell.IsUnderBridge && is_bridge) {
					ntop += static_cast<float>(ncell.Bridge_Height_Leptons(Coord((cx + N_DX[d]) * CELL_LEPTON + 128, (cy + N_DY[d]) * CELL_LEPTON + 128, static_cast<int>(ntop))));
				}
				if (ntop >= top_z - 96.0f) continue;
				float const edge_x = (static_cast<float>(cx) + 0.5f + static_cast<float>(N_DX[d]) * 0.52f + static_cast<float>(N_DY[d]) * Rain_Rand(-0.42f, 0.42f)) * static_cast<float>(CELL_LEPTON);
				float const edge_y = (static_cast<float>(cy) + 0.5f + static_cast<float>(N_DY[d]) * 0.52f + static_cast<float>(N_DX[d]) * Rain_Rand(-0.42f, 0.42f)) * static_cast<float>(CELL_LEPTON);
				if (!Weather_Cell_Clear(edge_x, edge_y)) break;
				EaveDrip & dr = _EaveDrips[_RainDripCursor];
				_RainDripCursor = (_RainDripCursor + 1) % MAX_EAVE_DRIPS;
				dr.X = edge_x;
				dr.Y = edge_y;
				dr.Z = top_z - 4.0f;
				dr.Surface = ntop;
				dr.VX = dxl * u_base_lep * 0.22f;
				dr.VY = dyl * u_base_lep * 0.22f;
				dr.VZ = 900.0f + Rain_Rand(0.0f, 500.0f);
				dr.Age = 0.0f;
				dr.Life = 0.85f;
				dr.Live = true;
				++live_drips;
				break;
			}
		}
	}
	for (int i = 0; i < MAX_EAVE_DRIPS; ++i) {
		EaveDrip & dr = _EaveDrips[i];
		if (!dr.Live) continue;
		if (rain_dt > 0.0f) {
			dr.Age += rain_dt;
			dr.VZ = std::min(dr.VZ + 4200.0f * rain_dt, 5200.0f);
			dr.X += dr.VX * rain_dt;
			dr.Y += dr.VY * rain_dt;
			dr.Z -= dr.VZ * rain_dt;
			if (dr.Z <= dr.Surface || dr.Age >= dr.Life) {
				dr.Live = false;
				continue;
			}
		}
		if (!Weather_Cell_Clear(dr.X, dr.Y)) continue;
		float sx = 0.0f, grow = 0.0f;
		Weather_Project_Ground(dr.X, dr.Y, sx, grow);
		float const sy = grow - dr.Z * zpx;
		if (sx < -24.0f || sx > fw + 24.0f || sy < -24.0f || sy > fh + 24.0f) continue;
		float const vsx = (dr.VX - dr.VY) * (24.0f / 256.0f);
		float const vsy = (dr.VX + dr.VY) * (12.0f / 256.0f) + dr.VZ * zpx;
		float dlen = 0.0f, dgain = 1.0f;
		VfxDemo::RainPhysics::Shutter_Streak(vsx, vsy, VfxDemo::RainPhysics::SHUTTER_SEC, 5.0f, 20.0f, dlen, dgain);
		float const vl = std::max(std::hypot(vsx, vsy), 1.0f);
		float const hx = ox + sx + 0.5f;
		float const hy = oy + sy + 0.5f;
		float const da = std::clamp(0.46f * rain_night_a * dgain * eff_precip, 0.0f, 0.65f);
		Rain_Push_Streak(alpha_verts, hx, hy, hx - (vsx / vl) * dlen, hy - (vsy / vl) * dlen,
			0.0f, 0.0f, 0.52f, 0.14f, cr, cg, cb, da);
	}

	float r_flash_x = 0.5f * fw;
	float r_flash_y = 0.5f * fh;
	float r_flash_rad = 0.0f;
	if (flash_env > 0.0f && _FlashHasStrike && TacticalMap != NULL) {
		float fsx = 0.0f, frow = 0.0f;
		Weather_Project_Ground(static_cast<float>(_FlashStrike.X), static_cast<float>(_FlashStrike.Y), fsx, frow);
		r_flash_x = fsx;
		r_flash_y = frow - static_cast<float>(_FlashStrike.Z) * zpx;
		float const ion_flash = std::min(IonStormClass::Render_Ion_Storm(), 1.0f);
		r_flash_rad = WEATHER_FLASH_RADIUS * (1.0f + (IonAurora::FLASH_RADIUS - 1.0f) * ion_flash);
	}
	float const night_dark = std::max(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, std::clamp(1.0f - amb, 0.0f, 1.0f));
	float const tac_px = static_cast<float>((TacticalMap != NULL) ? TacticalMap->TacPixelX : 0);
	float const tac_py = static_cast<float>((TacticalMap != NULL) ? TacticalMap->TacPixelY : 0);
	VfxDemo::Prepare_Rain_Frame(
		game_s, eff_precip, wind_e, wind_n, sim_wind_f, wind_storm,
		drift_along, drift_across, squall_seed,
		cr, cg, cb, night_dark,
		r_flash_x, r_flash_y, flash_env, r_flash_rad,
		palette.Flash[0], palette.Flash[1], palette.Flash[2],
		tac_px, tac_py, fw, fh,
		static_cast<float>(_WeatherDepthValid ? _WeatherDepthBias : 0), zpx,
		occ_w, occ_ready);
}


void IonStormClass::Weather_Render(Surface & surface, Rect const & tactical_rect)
{
	if (tactical_rect.Width <= 0 || tactical_rect.Height <= 0) {
		return;
	}

	/*
	 * GPU weather layer: drawn on the 32-bit scene target at present time (gpupost.cpp), with no
	 * lock, dirty mark or composite upload. The CPU path below stays as the fallback whenever the
	 * GPU post layer is unavailable,
	 * exactly as the glows fall back.
	 */
	bool const gpu = Video_Gpu_Weather_Available();
	_WeatherGpuDepth = false;	// Set again on the GPU path below; the CPU path tests its own depth buffer.
	_WxDepthCode = 0.0f;
	if (!gpu && surface.Bytes_Per_Pixel() != 2) {
		return;
	}
	Weather_Interference_Step(static_cast<unsigned int>(Spawner_Render_Clock_Ms()), Weather_Ion_Level(), Weather_Storm_Level(), FlashSerial);
	unsigned int const now = static_cast<unsigned int>(Spawner_Render_Clock_Ms());
	_WeatherRenderLastTime = now;

	/*
	 * Rain, snow, splashes, spores and the atmosphere's motes move on game time (GameClock): they follow
	 * GameSpeed and stand still while the game is paused. The step is held to half a game second so a stall
	 * does not throw them across the view. The flash keeps the wall clock: a paused game must not hold the
	 * screen bright.
	 */
	float dt = 0.0f;
	{
		static double last_game_s = -1.0;
		double const game_s = RenderInterp::Game_Seconds();
		if (last_game_s >= 0.0 && game_s >= last_game_s) {
			dt = static_cast<float>(game_s - last_game_s);
		}
		last_game_s = game_s;
	}
	dt = std::clamp(dt, 0.0f, 0.5f);

	/*
	 * Lightning flash: a short wall-clock decay so a paused game does not hold the screen white.
	 */
	int flash_level = 0;
	if (_PendingTreeStrikeCoord != COORD_NONE && Frame >= _PendingTreeStrikeFrame && Frame - _PendingTreeStrikeFrame <= 4) {
		Coord const strike = _PendingTreeStrikeCoord;
		_PendingTreeStrikeCoord = COORD_NONE;
		Weather_Harmless_Bolt(strike, Weather_Hash(static_cast<unsigned>(Frame), static_cast<unsigned>(strike.X), 0x7EE9u));
	}
	if (FlashSerial != _WeatherRenderSeenFlash) {
		_WeatherRenderSeenFlash = FlashSerial;
		_WeatherRenderFlashStart = now;
		if (FlashPeak > 0) {
			Weather_Harmless_Strike(tactical_rect);
			if (_FlashHasStrike && TacticalMap != NULL) {
				float fsx = 0.0f, frow = 0.0f;
				Weather_Project_Ground(static_cast<float>(_FlashStrike.X), static_cast<float>(_FlashStrike.Y), fsx, frow);
				float const pad = 400.0f;
				_FlashIsClose = (fsx >= -pad && fsx <= tactical_rect.Width + pad && frow >= -pad && frow <= tactical_rect.Height + pad);
				if (_FlashIsClose && !Is_Ion_Storm_Active()) {
					Trigger_Lightning_Flash();
				}
			}
		}
	}
	float flash_env = 0.0f;	// GPU flash envelope 0..1.
	if (_WeatherRenderFlashStart != 0 && FlashPeak > 0) {
		// Reduce flashes (Accessibility page) changes only what is drawn: half the brightness, a slower rise, a longer fade.
		bool const soft_flash = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
		int const rise_ms = soft_flash ? 100 : WEATHER_FLASH_RISE_MS;
		int const fade_ms = soft_flash ? 500 : WEATHER_FLASH_FADE_MS;
		int const cpu_ms = soft_flash ? 500 : 300;
		int const age = static_cast<int>(now - _WeatherRenderFlashStart);
		if (age >= 0 && age < rise_ms) {
			flash_env = static_cast<float>(age) / static_cast<float>(rise_ms);
		} else if (age >= rise_ms && age < rise_ms + fade_ms) {
			float const u = static_cast<float>(age - rise_ms) / static_cast<float>(fade_ms);
			flash_env = (1.0f - u) * (1.0f - u);
		}
		// Multi-stroke restrike envelope when ReduceFlashes is off.
		if (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL && age >= 95 && age < 210) {
			float const ru = static_cast<float>(age - 95) / 115.0f;
			float const restrike = 0.65f * std::sin(3.14159265f * ru) * (1.0f - 0.35f * ru);
			flash_env = std::max(flash_env, restrike);
		}
		if (soft_flash) {
			flash_env *= 0.5f;
		}
		if (age >= 0 && age < cpu_ms) {
			int const fade = cpu_ms - age;
			int const f = (fade * fade) / cpu_ms;			// Quadratic tail, cpu_ms -> 0.
			flash_level = (FlashPeak * f * 16) / (1024 * cpu_ms);
			if (soft_flash) {
				flash_level = static_cast<int>(static_cast<float>(flash_level) * 0.5f * std::min(1.0f, static_cast<float>(age + 1) / 100.0f));
			}
		}
	}

	bool spores = (CurrentWeather == WEATHER_TIBERIUM_SPORE) || (_SporeSourceCount > 0) || Spore_Has_Active();
	// An ion storm on a snow map (Definitive only; ion is 0 on snow otherwise) falls as snow.
	bool const snow = (CurrentWeather == WEATHER_SNOW || CurrentWeather == WEATHER_BLIZZARD
		|| (CurrentWeather == WEATHER_ION_STORM && Weather_Is_Snow_Theater()));
	/*
	 * Blizzard wind: 0 in plain snow, 1 at a full blizzard (the storm channel on snow maps).
	 */
	float const wind_storm = Render_Wind_Storm();
	float const wind_peak = Render_Wind_Storm_Peak();
	float const bliz = Weather_Is_Snow_Theater()
		? std::max(static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f, wind_storm * WEATHER_WIND_SNOW_SHARE) : 0.0f;
	// The flake count and spawn band follow the spell without its gusts, so a lull never removes flakes in mid-air.
	float const bliz_count = Weather_Is_Snow_Theater()
		? std::max(static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f, wind_peak * WEATHER_WIND_SNOW_SHARE) : 0.0f;
	/*
	 * Spores rise from any visible Tiberium in every weather (tactical.cpp hands the sources over
	 * each frame), so they must not switch the rain or snow off: before, precipitation vanished
	 * whenever a Tiberium field scrolled into view and came back when it left. Spore weather
	 * itself has no precipitation (PrecipLevel is 0), so it still draws no drops.
	 */
	bool drops = (PrecipLevel > 40);

	if (gpu) {
		if (!_WeatherParticlesGpu) {
			for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) _WeatherParticles[i].Live = false;
			for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) _WeatherSplashes[i].Active = false;
			_WeatherParticlesGpu = true;
		}
		_WxAlpha.clear();
		_WxAdd.clear();
		// GPU world view: occlusion against the world depth target (per pixel, in fs_weather.sc).
		_WeatherGpuDepth = GpuTerrain_Get_World_Depth(nullptr);
		_WxDepthCode = 0.0f;
		int const w = tactical_rect.Width;
		int const h = tactical_rect.Height;
		float const ox = static_cast<float>(tactical_rect.X);
		float const oy = static_cast<float>(tactical_rect.Y);

		// No visibility mask here: the GPU drops test their own cell, and the depth calibration its own points.
		bool const rain_sim = !snow && VfxDemo::RainSim;
		float const precip_dir = static_cast<float>(std::clamp(PrecipLevel, 0, 1024)) / 1024.0f;
		float const eff_precip_rain = std::max(precip_dir, Atmosphere::Event_Weather_Inputs(Atmo_State()).Rain);
		if (drops || spores || _AtmoMode > 0 || (rain_sim && eff_precip_rain > 0.02f)) {
			FrameProf::Scope prof_depth(FrameProf::S_Wx_Depth);
			Weather_Calibrate_Depth(w, h, tactical_rect, now);
		}
		if (rain_sim) {
			if (_WeatherParticleEnd > 0) {
				for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) _WeatherParticles[i].Live = false;
				for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) _WeatherSplashes[i].Active = false;
				_WeatherParticleEnd = 0;
			}
			Rain_Update_Emit(ox, oy, w, h, tactical_rect, eff_precip_rain, wind_storm, flash_env);
		} else if (_RainWasActive) {
			Rain_Reset_Pools(false);
		} else {
			VfxDemo::Rain_Alpha_Verts().clear();
			VfxDemo::Rain_Add_Verts().clear();
			VfxDemo::Get_Rain_Frame().Enabled = false;
		}
		if (drops && !rain_sim) {
			if (snow != _WeatherParticlesSnow) {
				_WeatherParticlesSnow = snow;
				for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) _WeatherParticles[i].Live = false;
				for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) _WeatherSplashes[i].Active = false;
			}

			float const zpx = Weather_ZPix();
			float const precip = static_cast<float>(std::clamp(PrecipLevel, 0, 1024)) / 1024.0f;
			bool const urban_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
			float const amb = std::clamp(Weather_Shown_Ambient() / 100.0f, 0.14f, 1.1f);
			RainLook::StreakProfile const rl = RainLook::Rain_Streaks(precip, amb, urban_tokyo);

			/*
			 * V3/V4 density: the count follows the view's area (reference: the 3672 x 2128 tactical
			 * view at 4K), so a smaller window is not crowded and 4K is not sparse.
			 */
			float const area = Atmosphere::Zoomed_View_Area(w, h, TacticalScreenRect.Width, TacticalScreenRect.Height);
			float const snow_drift = WEATHER_SNOW_DRIFT + (WEATHER_BLIZZARD_DRIFT - WEATHER_SNOW_DRIFT) * bliz;
			/*
			 * Flakes driven near-horizontal land far downwind of where they cross the view, so the
			 * spawn band widens by that much; the count grows with it to keep the same density.
			 */
			_WeatherSpawnMarginExtra = snow ? std::max((WEATHER_BLIZZARD_DRIFT - WEATHER_SNOW_DRIFT) * bliz_count, 0.0f) * WEATHER_SNOW_FALL_PX * 1.6f : 0.0f;
			_WeatherSnowFallScale = 1.0f + (WEATHER_BLIZZARD_FALL - 1.0f) * bliz;
			float const band = (static_cast<float>(w) + 480.0f + 2.0f * _WeatherSpawnMarginExtra) / (static_cast<float>(w) + 480.0f);
			float const full = snow ? WEATHER_SNOW_FLAKES * band * (1.0f + (WEATHER_BLIZZARD_DENSITY - 1.0f) * bliz_count) : rl.DropsAt4K;
			bool const study_rain = VfxDemo::WeatherStudy && !snow;
			float const density = study_rain ? (1.6f + 1.1f * precip) : 1.0f;
			int const active = std::clamp(static_cast<int>(full * area * precip * density), 0, MAX_WEATHER_PARTICLES);

			/*
			 * The slant follows the director's wind (Render_Wind, the same wind as the clouds and
			 * the smoke) on both screen axes. On the ground plane east is screen (1, 0.5) and north
			 * is (1, -0.5). Heavier rain leans more. Snow drifts further than rain.
			 */
			float wind_e = 1.0f, wind_n = 0.0f;
			Render_Wind(wind_e, wind_n);
			float const sim_wind_f = static_cast<float>(Sim_Wind_Speed()) / 1024.0f;
			float const wsx = wind_e + wind_n;
			float const wsy = 0.5f * (wind_e - wind_n);
			float const wlen = std::max(std::sqrt(wsx * wsx + wsy * wsy), 0.001f);
			float const wind_x = wsx / wlen;
			float const wind_y = wsy / wlen;
			float const lean = snow ? snow_drift * (0.65f + 0.70f * sim_wind_f)
				: (rl.SlantLight + (rl.SlantHeavy - rl.SlantLight) * precip) * (0.70f + 0.65f * sim_wind_f) * (1.0f + WEATHER_WIND_RAIN_LEAN * wind_storm);
			float const slant = wind_x * lean;
			float const fall_y = std::max(0.15f, 1.0f + wind_y * lean);
			float const dir_len = std::sqrt(fall_y * fall_y + slant * slant);
			float const dir_x = slant / dir_len;
			float const dir_y = fall_y / dir_len;
			float const snow_streak = (bliz > 0.30f || sim_wind_f > 0.60f) ? 1.0f : 0.0f;
			static SkyClouds::DriftState squall;
			SkyClouds::Step_Drift(squall, RenderInterp::Game_Seconds(), wind_e, wind_n, 500.0 * SkyClouds::Wind_Scale(Sim_Wind_Speed()));
			unsigned const squall_seed = Weather_Seed();

			/*
			 * Drops and flakes scale with scenario ambient while keeping urban neon-backlit rain legible at night.
			 */
			float const rain_lum = rl.RainLum;
			float const snow_lum = 0.35f + 0.65f * amb;
			DaylightLookType rain_day;
			Render_Daylight_Look(rain_day);
			float const r_sky_r = std::clamp(rain_day.SkyRel[0], 0.65f, 1.1f);
			float const r_sky_g = std::clamp(rain_day.SkyRel[1], 0.65f, 1.1f);
			float const r_sky_b = std::clamp(rain_day.SkyRel[2], 0.65f, 1.1f);
			float const ionf = static_cast<float>(std::clamp(Weather_Ion_Level(), 0, 1024)) / 1024.0f;
			StormPaletteType palette;
			Render_Storm_Palette(palette);
			float const cr = (WEATHER_RAIN_R + palette.RainShift[0] * ionf) / 255.0f * rain_lum * r_sky_r;
			float const cg = (WEATHER_RAIN_G + palette.RainShift[1] * ionf) / 255.0f * rain_lum * r_sky_g;
			float const cb = (WEATHER_RAIN_B + palette.RainShift[2] * ionf) / 255.0f * rain_lum * r_sky_b;
			float const rain_alpha = rl.HeadAlpha;
			float const rain_hw = rl.HalfWidth;
			float const rain_len = rl.LengthScale;

			int const particle_end = std::max(active, _WeatherParticleEnd);
			_WeatherParticleEnd = active;
			for (int i = 0; i < particle_end; i++) {
				WeatherParticle & p = _WeatherParticles[i];
				if (i >= active) {
					p.Live = false;
					continue;
				}
				float const dp = std::clamp(p.Depth, 0.0f, 1.0f);
				float const d_spd = 0.75f + 0.55f * dp;
				float const d_len = 0.72f + 0.56f * dp;
				float const d_alp = 0.65f + 0.45f * dp;
				if (!Weather_Advance_Particle(p, w, h, snow, dt * d_spd, true)) continue;
				if (!Weather_Cell_Clear(p.X, p.Y)) continue;

				float sx, ground_row;
				Weather_Project_Ground(p.X, p.Y, sx, ground_row);
				int const zdrop = Weather_Particle_Depth(ground_row, p.Roof, tactical_rect);
				float const fallen_px = (p.Z - p.Surface) * zpx;
				// Spatial squall curtains sweeping across world ground position.
				float const sq_coord = static_cast<float>(((p.X - squall.OffA) * wind_e - (p.Y - squall.OffB) * wind_n) * 0.00028);
				float const squall_k = 0.65f + 0.55f * Wind_Noise(sq_coord, squall_seed, 0x5C01u);

				if (snow) {
					/*
					 * Flakes drift downwind as they fall (they land exactly where their world point
					 * says) and sway; a settled flake fades where it lies.
					 */
					float const fx = sx - fallen_px * slant + std::sin(p.Phase) * WEATHER_SNOW_SWAY;
					float const fy = ground_row - p.Z * zpx - fallen_px * (fall_y - 1.0f);
					if (!Weather_Depth_Pass(static_cast<int>(fx), static_cast<int>(fy), zdrop, tactical_rect)) continue;
					float alpha = WEATHER_SNOW_ALPHA * d_alp * squall_k;
					if (p.Settle > 0.0f) {
						alpha *= std::clamp(p.Settle / p.SettleLife, 0.0f, 1.0f);
					}
					float const rad = ((p.Length <= 1) ? WEATHER_SNOW_RADIUS_S : ((p.Length == 2) ? WEATHER_SNOW_RADIUS_M : WEATHER_SNOW_RADIUS_L)) * d_len;
					if (snow_streak > 0.5f && p.Settle <= 0.0f) {
						float const slen = (5.0f + 9.0f * sim_wind_f) * d_len;
						Wx_Soft_Streak(_WxAlpha, ox + fx + 0.5f, oy + fy + 0.5f,
							ox + fx - slen * dir_x + 0.5f, oy + fy - slen * (0.45f + 0.55f * dir_y) + 0.5f,
							rad * 0.65f, 0.0f, 242.0f / 255.0f * snow_lum, 247.0f / 255.0f * snow_lum, snow_lum, alpha);
					} else {
						Wx_Disc(_WxAlpha, ox + fx + 0.5f, oy + fy + 0.5f, rad, rad, 1.0f, 0.35f,
							242.0f / 255.0f * snow_lum, 247.0f / 255.0f * snow_lum, snow_lum, alpha);
					}
				} else {
					/*
					 * Head at the drop's projected position, laid out backwards along the slant from
					 * the landing point so the drop meets the surface exactly where its world position
					 * says; the tail trails up and upwind, fading to nothing.
					 */
					float dx = slant;
					float dy = fall_y;
					float len = static_cast<float>(p.Length) * rain_len * d_len;
					float width = rain_hw * (0.8f + 0.35f * dp);
					float opacity = rain_alpha * d_alp * squall_k;
					float inv = 1.0f / dir_len;
					if (study_rain) {
						float const near_drop = dp * dp;
						float const gust = 1.0f + 0.64f * (squall_k - 0.92f) + 0.08f * (p.Phase - 3.14f);
						dx *= gust;
						dy = 1.0f + (dy - 1.0f) * gust;
						inv = 1.0f / std::sqrt(dx * dx + dy * dy);
						len *= (0.30f + 0.48f * near_drop) * (p.Speed * zpx / 660.0f);
						width = rain_hw * (0.42f + 0.38f * near_drop);
						opacity *= 0.62f + 0.32f * near_drop;
					}
					float const hx = sx - fallen_px * dx;
					float const hy = ground_row - p.Z * zpx - fallen_px * (dy - 1.0f);
					float const tx = hx - len * (study_rain ? dx * inv : dir_x);
					float const ty = hy - len * (study_rain ? dy * inv : dir_y);
					float t0, t1;
					if (!Weather_Trim_Streak(hx, hy, tx, ty, zdrop, tactical_rect, t0, t1)) continue;
					float const a_head = std::min(opacity * (1.0f - t0), 0.95f);
					float const tail = (1.0f - t1) / std::max(1.0f - t0, 0.05f);
					Wx_Soft_Streak(_WxAlpha,
						ox + hx + (tx - hx) * t0 + 0.5f, oy + hy + (ty - hy) * t0 + 0.5f,
						ox + hx + (tx - hx) * t1 + 0.5f, oy + hy + (ty - hy) * t1 + 0.5f,
						width, tail, cr, cg, cb, a_head);
				}
			}
		}

		_WxDepthCode = 0.0f;	// Sand, motes, grit, leaves and glints: untested; Tiberium spores & motes set their own depth.
		if (spores) {
			FrameProf::Scope prof_spores(FrameProf::S_Wx_Spores);
			Spore_Update(dt, true);
			Spore_Emit_Gpu(ox, oy, tactical_rect);
		}
		{
			FrameProf::Scope prof_atmo(FrameProf::S_Wx_Atmo);
			Atmo_Update_Emit(dt, ox, oy, w, h, now, tactical_rect, rain_sim);
		}

		// Render expanding impact splashes, concentric canal ripples, wet puddle glints, and hard-surface spray
		// for BOTH director rain and atmospheric STYLE_RAIN events.
		if (!rain_sim && _SplashRing.Begin(MAX_WEATHER_SPLASHES) >= 0) {
			float const zpx = Weather_ZPix();
			bool const urban_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
			float const eff_precip = std::max(
				static_cast<float>(std::clamp(PrecipLevel, 0, 1024)) / 1024.0f,
				Atmosphere::Event_Weather_Inputs(Atmo_State()).Rain);
			float const amb = std::clamp(Weather_Shown_Ambient() / 100.0f, 0.14f, 1.1f);
			RainLook::StreakProfile const rl = RainLook::Rain_Streaks(eff_precip, amb, urban_tokyo);
			float const rain_lum = rl.RainLum;
			float const rain_night_a = rl.NightAlpha;
			DaylightLookType rain_day;
			Render_Daylight_Look(rain_day);
			float const r_sky_r = std::clamp(rain_day.SkyRel[0], 0.65f, 1.1f);
			float const r_sky_g = std::clamp(rain_day.SkyRel[1], 0.65f, 1.1f);
			float const r_sky_b = std::clamp(rain_day.SkyRel[2], 0.65f, 1.1f);
			float const sr = 205.0f / 255.0f * rain_lum * r_sky_r;
			float const sg = 216.0f / 255.0f * rain_lum * r_sky_g;
			float const sb = 236.0f / 255.0f * rain_lum * r_sky_b;
			for (int i = _SplashRing.Begin(MAX_WEATHER_SPLASHES); i >= 0; i = _SplashRing.After(i, MAX_WEATHER_SPLASHES)) {
				WeatherSplash & s = _WeatherSplashes[i];
				if (!s.Active) continue;
				s.Age += dt;
				if (s.Age >= rl.SplashLife || snow) {
					s.Active = false;
					continue;
				}
				float fsx, frow;
				Weather_Project_Ground(s.X, s.Y, fsx, frow);
				float const sy = frow - s.Z * zpx;
				int const zs = Weather_Particle_Depth(frow, s.Roof, tactical_rect);
				if (!Weather_Depth_Pass(static_cast<int>(fsx), static_cast<int>(sy), zs, tactical_rect)) continue;
				bool const hard = (s.SurfaceKind == 1);
				bool const on_water = (s.SurfaceKind == 2);
				if (VfxDemo::WeatherStudy && !on_water) {
					float const u = std::clamp(s.Age / rl.SplashLife, 0.0f, 1.0f);
					float const fade = (1.0f - u) * (1.0f - u) * rain_night_a;
					float const x = ox + fsx + 0.5f;
					float const y = oy + sy + 0.5f;
					float const r = (hard ? 1.6f : 1.0f) + u * 2.7f;
					Wx_Disc(_WxAlpha, x, y, r, r * 0.52f, 0.4f, 0.0f, sr, sg, sb, fade * (hard ? 0.46f : 0.18f));
					if (hard && eff_precip > rl.SprayMinPrecip && i % rl.SprayMod == 0) {
						float const kick = 4.0f * u * (1.0f - u);
						float const reach = 1.3f + 3.0f * u;
						for (int side : {-1, 1}) {
							float const h = (side == 1 ? 3.4f : 2.3f) * kick;
							Wx_Soft_Streak(_WxAlpha, x + side * reach, y - h, x + side * reach * 0.45f, y - h * 0.35f,
								0.51f, 0.0f, sr, sg, sb, 0.60f * fade);
						}
					}
				} else if (s.Age < 0.05f) {
					float const dot_r = hard ? 1.7f : (on_water ? 1.4f : 1.0f);
					float const dot_a = (hard ? 0.78f : (on_water ? 0.62f : 0.42f)) * rain_night_a;
					Wx_Disc(_WxAlpha, ox + fsx + 0.5f, oy + sy + 0.5f, dot_r, dot_r, 1.0f, 0.3f, sr, sg, sb, dot_a);
					if (hard && eff_precip > rl.SprayMinPrecip && (i % rl.SprayMod) == 0) {
						// Fine roof/pavement rain spray mist puff in moderate-to-heavy rain.
						Wx_Disc(_WxAlpha, ox + fsx + 0.5f, oy + sy - 1.8f, 4.6f, 2.8f, 0.4f, 0.0f, sr, sg, sb, rl.SprayAlpha * eff_precip * rain_night_a);
					}
				} else {
					float const u = std::clamp((s.Age - 0.05f) / std::max(rl.SplashLife - 0.05f, 0.05f), 0.0f, 1.0f);
					if (on_water) {
						float const rx = 2.8f + 6.0f * u;
						Wx_Disc(_WxAlpha, ox + fsx + 0.5f, oy + sy + 0.5f, rx, rx * 0.5f, 2.0f, 0.24f, sr, sg, sb, 0.62f * rain_night_a * (1.0f - u));
						if (u > 0.18f) {
							float const rx2 = rx * 0.55f;
							Wx_Disc(_WxAlpha, ox + fsx + 0.5f, oy + sy + 0.5f, rx2, rx2 * 0.5f, 2.0f, 0.28f, sr, sg, sb, 0.34f * rain_night_a * (1.0f - u));
						}
					} else {
						float const rx = (hard ? 2.4f : 1.5f) + (hard ? 4.2f : 2.2f) * u;
						float const ra = (hard ? 0.64f : 0.34f) * rain_night_a * (1.0f - u);
						Wx_Disc(_WxAlpha, ox + fsx + 0.5f, oy + sy + 0.5f, rx, rx * 0.5f, 2.0f, 0.28f, sr, sg, sb, ra);
					}
				}
				/*
				 * V9 puddle glints: on wet ground splashes also throw a brief soft specular highlight
				 * (additive, so it reads as backlit raindrop glint on wet asphalt/water).
				 */
				float const wet_k = std::max(_GradeWet, eff_precip * 0.75f);
				if (wet_k > 0.25f && (i % rl.GlintMod) == 0 && s.Age < 0.14f && (!VfxDemo::WeatherStudy || hard || on_water)) {
					float const ga = (urban_tokyo ? 0.36f : 0.28f) * rain_night_a * wet_k * (1.0f - s.Age / 0.14f);
					Wx_Disc(_WxAdd, ox + fsx + 0.5f, oy + sy + 0.5f, 1.6f, 1.1f, 1.0f, 0.2f, 0.88f * rain_lum * r_sky_r, 0.92f * rain_lum * r_sky_g, rain_lum * r_sky_b, ga);
				}
			}
			_SplashRing.Trim(MAX_WEATHER_SPLASHES, [](int i) { return _WeatherSplashes[i].Active; });
			_WxDepthCode = 0.0f;
		}

		/*
		 * V11 and section 9 (weather_audit.md): a dust storm reads through wind-blown sand near
		 * the ground (fast, thin, low opacity, along the director's wind) rather than a heavier
		 * veil, and it meets what is in its way. Streams climb over buildings and split around
		 * them, calmer in their lee; dust puffs up the windward faces of buildings and standing
		 * vehicles; grit streams off moving vehicles and they kick up ground puffs; debris motes
		 * tumble along the ground; trees shed leaves and Tiberium fields shed crystal glints
		 * downwind. Render-only: its own random numbers, map reads only. Nothing spawns or moves
		 * while the game is paused (dt is 0 then). Emitters in shroud or fog, and cloaked units,
		 * emit nothing, and every particle is dropped over a shrouded cell, so nothing hidden is
		 * revealed. Look values: the WEATHER_SAND_*, WEATHER_MOTE_*, WEATHER_PUFF_*, WEATHER_GRIT_*,
		 * WEATHER_KICK_*, WEATHER_LEAF_* and WEATHER_GLINT_* constants above.
		 */
		{
			// The light wind storm runs the same effects at a share of a full storm, gust by gust.
			// Rain washes loose sand/dust out of the air.
			float const dust_precip = static_cast<float>(std::clamp(PrecipLevel, 0, 1024)) / 1024.0f;
			float const rain_keep = snow ? 1.0f : (1.0f - std::clamp(dust_precip * 2.5f, 0.0f, 1.0f));
			float const density = Atmo_Env() == Atmosphere::ENV_DESERT ? 0.55f : 1.0f;
			float const dust = std::max(density * static_cast<float>(std::clamp(DustLevel, 0, 1024)) / 1024.0f, wind_storm * WEATHER_WIND_DUST_SHARE) * rain_keep;
			/*
			 * Ion dust: an ion storm drives a thin share of the streaks and grains in gusts, in the storm's
			 * colour (blown snow on snow maps) moving downwind. The count
			 * follows the storm, the opacity and speed follow the gust.
			 */
			double const ion_game_s = (static_cast<double>(Frame) + static_cast<double>(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f))) / static_cast<double>(TICKS_PER_SECOND);
			float const ion_peak = std::clamp(WEATHER_ION_DUST_SHARE * Render_Ion_Storm(), 0.0f, 0.6f);
			float const ion_gust = (ion_peak > 0.0f) ? Ion_Dust_Gust(ion_game_s) : 0.0f;
			float const ion_dust = ion_peak * (WEATHER_ION_GUST_LOW + (1.25f - WEATHER_ION_GUST_LOW) * ion_gust);
			float const streak_dust = std::max(dust, ion_dust);
			float const ion_share = (ion_dust > 0.0f) ? ion_dust / (ion_dust + dust) : 0.0f;
			float const violet = ion_share * (Weather_Is_Snow_Theater() ? WEATHER_ION_VIOLET_SNOW : 1.0f);
			float const gust_speed = SkyClouds::Wind_Scale(Sim_Wind_Speed()) * (1.0f + WEATHER_ION_GUST_SPEED * (ion_gust - 0.5f) * ion_share);
			// Streak and mote counts follow the spell without its gusts (a lull dims them instead of cutting them off).
			float const dust_count = std::max({dust, wind_peak * WEATHER_WIND_DUST_SHARE, ion_peak});
			float const area = Atmosphere::Zoomed_View_Area(w, h, TacticalScreenRect.Width, TacticalScreenRect.Height);
			bool const storm = dust_count > 0.02f;
			int const sand_active = storm ? std::clamp(static_cast<int>(static_cast<float>(WEATHER_SAND_MAX) * area * dust_count * (Render_Is_Blizzard() ? 1.0f : 0.38f)), 0, WEATHER_SAND_MAX) : 0;
			int const mote_active = storm ? std::clamp(static_cast<int>(static_cast<float>(WEATHER_MOTE_MAX) * area * dust_count), 0, WEATHER_MOTE_MAX) : 0;
			float wind_e = 1.0f, wind_n = 0.0f;
			Render_Wind(wind_e, wind_n);
			float const dxl = wind_e;
			float const dyl = -wind_n;
			float const cxl = -dyl;			// Across the wind on the ground.
			float const cyl = dxl;
			float const zpx = Weather_ZPix();
			float const amb = std::clamp(Weather_Shown_Ambient() / 100.0f, 0.14f, 1.1f);
			float const lum = 0.14f + 0.86f * amb;
			DaylightLookType sand_day;
			Render_Daylight_Look(sand_day);
			float const s_sky_r = std::clamp(sand_day.SkyRel[0], 0.65f, 1.1f);
			float const s_sky_g = std::clamp(sand_day.SkyRel[1], 0.65f, 1.1f);
			float const s_sky_b = std::clamp(sand_day.SkyRel[2], 0.65f, 1.1f);
			/*
			 * On snow maps the same storm is a blizzard: blown snow instead of sand, faster, longer and
			 * brighter streams, snow clumps for debris, snow spray off buildings and vehicles, and no
			 * leaves or crystal glints.
			 */
			bool const blizzard = Render_Is_Blizzard();
			StormPaletteType dust_palette;
			Render_Storm_Palette(dust_palette);
			float const sr = ((blizzard ? 236.0f : 205.0f) + (dust_palette.DustStreak[0] - 205.0f) * violet) / 255.0f * lum * s_sky_r;
			float const sg = ((blizzard ? 242.0f : 172.0f) + (dust_palette.DustStreak[1] - 172.0f) * violet) / 255.0f * lum * s_sky_g;
			float const sb = ((blizzard ? 255.0f : 122.0f) + (dust_palette.DustStreak[2] - 122.0f) * violet) / 255.0f * lum * s_sky_b;
			float const sand_alpha = blizzard ? 0.46f : WEATHER_SAND_ALPHA;
			float const fw = static_cast<float>(w);
			float const fh = static_cast<float>(h);
			auto in_view = [fw, fh](float x, float y, float margin) {
				return x >= -margin && x <= fw + margin && y >= -margin && y <= fh + margin;
			};
			// A ground direction (leptons) as a unit screen direction.
			auto screen_dir = [](float gx, float gy, float & out_x, float & out_y) {
				float x = (gx - gy) * static_cast<float>(ISO_TILE_PIXEL_W / 2);
				float y = (gx + gy) * static_cast<float>(ISO_TILE_PIXEL_H / 2);
				float const l = std::max(std::sqrt(x * x + y * y), 0.001f);
				out_x = x / l;
				out_y = y / l;
			};

			if (storm && !drops) {
				// The puffs are depth tested like the drops: hidden behind what stands in front.
				Weather_Calibrate_Depth(w, h, tactical_rect, now);
			}

			// Sand streaks: ride over obstacles, split around them, calmer in the lee.
			int const sand_end = std::max(sand_active, _SandEnd);
			_SandEnd = sand_active;
			for (int i = 0; i < sand_end; i++) {
				SandStreak & s = _Sand[i];
				if (i >= sand_active) {
					s.Live = false;
					continue;
				}
				if (!s.Live || s.Age >= s.Life) {
					float const vx = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(w + 200))) - 100.0f;
					float const vg = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(h + 40)));
					Weather_Unproject_Ground(vx, vg, s.X, s.Y);
					s.Lift = static_cast<float>(Weather_Render_Random(blizzard ? 90 : 40));
					s.Speed = blizzard ? 2600.0f + static_cast<float>(Weather_Render_Random(1400)) : 1500.0f + static_cast<float>(Weather_Render_Random(900));
					s.Life = 0.6f + static_cast<float>(Weather_Render_Random(800)) / 1000.0f;
					s.Age = s.Live ? 0.0f : s.Life * static_cast<float>(Weather_Render_Random(1000)) / 1000.0f;
					s.Len = blizzard ? 40.0f + static_cast<float>(Weather_Render_Random(48)) : 6.0f + static_cast<float>(Weather_Render_Random(11));
					float surface0 = 0.0f;
					bool roof0 = false;
					Weather_Surface_At(s.X, s.Y, surface0, roof0);
					s.Ride = surface0;
					s.Cross = 0.0f;
					s.Side = (Weather_Render_Random(2) == 0) ? 1.0f : -1.0f;
					s.Live = true;
				} else {
					s.Age += dt;
					s.X += (dxl + cxl * s.Cross) * s.Speed * gust_speed * dt;
					s.Y += (dyl + cyl * s.Cross) * s.Speed * gust_speed * dt;
				}
				if (!Weather_Cell_Clear(s.X, s.Y)) continue;
				float const here = Dust_Ride(s.X, s.Y, dxl, dyl, dt, s.Ride, s.Cross, s.Side);
				float gsx, grow;
				Weather_Project_Ground(s.X, s.Y, gsx, grow);
				float const hy = grow - s.Ride * zpx - s.Lift;
				if (!in_view(gsx, hy, 120.0f)) {
					s.Live = false;
					continue;
				}
				float tdx, tdy;
				screen_dir(dxl + cxl * s.Cross, dyl + cyl * s.Cross, tdx, tdy);
				float const env = std::sin(3.14159265f * std::clamp(s.Age / s.Life, 0.0f, 1.0f));
				Weather_Particle_Depth(grow, false, tactical_rect);
				Wx_Streak(_WxAlpha, ox + gsx, oy + hy, ox + gsx - tdx * s.Len, oy + hy - tdy * s.Len, blizzard ? 0.8f : 0.6f, 0.0f, sr, sg, sb,
					sand_alpha * streak_dust * env * Dust_Lee(s.Ride, here));
				_WxDepthCode = 0.0f;
			}

			// Debris motes: small dark grains tumbling downwind in hops, riding over obstacles too.
			float const mr = ((blizzard ? 246.0f : 95.0f) + (dust_palette.DustMote[0] - 95.0f) * violet) / 255.0f * lum;
			float const mg = ((blizzard ? 249.0f : 78.0f) + (dust_palette.DustMote[1] - 78.0f) * violet) / 255.0f * lum;
			float const mb = ((blizzard ? 255.0f : 58.0f) + (dust_palette.DustMote[2] - 58.0f) * violet) / 255.0f * lum;
			int const mote_end = std::max(mote_active, _MoteEnd);
			_MoteEnd = mote_active;
			for (int i = 0; i < mote_end; i++) {
				DustMote & m = _Motes[i];
				if (i >= mote_active) {
					m.Live = false;
					continue;
				}
				if (!m.Live || m.Age >= m.Life) {
					float const vx = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(w + 200))) - 100.0f;
					float const vg = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(h + 40)));
					Weather_Unproject_Ground(vx, vg, m.X, m.Y);
					float surface0 = 0.0f;
					bool roof0 = false;
					Weather_Surface_At(m.X, m.Y, surface0, roof0);
					m.Ride = surface0;
					m.Cross = 0.0f;
					m.Side = (Weather_Render_Random(2) == 0) ? 1.0f : -1.0f;
					m.Speed = Dust_Random(500.0f, 900.0f);
					m.Life = Dust_Random(1.5f, 3.0f);
					m.Age = m.Live ? 0.0f : m.Life * Dust_Random(0.0f, 1.0f);
					m.Phase = Dust_Random(0.0f, 3.14159265f);
					m.PhaseRate = Dust_Random(9.0f, 14.0f);
					m.Hop = Dust_Random(6.0f, 14.0f);
					m.Size = blizzard ? Dust_Random(1.6f, 2.6f) : Dust_Random(1.1f, 1.8f);
					m.Live = true;
				} else {
					m.Age += dt;
					m.Phase += m.PhaseRate * dt;
					m.X += (dxl + cxl * m.Cross) * m.Speed * gust_speed * dt;
					m.Y += (dyl + cyl * m.Cross) * m.Speed * gust_speed * dt;
				}
				if (!Weather_Cell_Clear(m.X, m.Y)) continue;
				float const here = Dust_Ride(m.X, m.Y, dxl, dyl, dt, m.Ride, m.Cross, m.Side);
				float gsx, grow;
				Weather_Project_Ground(m.X, m.Y, gsx, grow);
				float const my = grow - m.Ride * zpx - std::fabs(std::sin(m.Phase)) * m.Hop;
				if (!in_view(gsx, my, 60.0f)) {
					m.Live = false;
					continue;
				}
				float const env = std::min(1.0f, m.Age / 0.3f) * std::clamp((m.Life - m.Age) / 0.4f, 0.0f, 1.0f);
				Weather_Particle_Depth(grow, false, tactical_rect);
				Wx_Disc(_WxAlpha, ox + gsx, oy + my, m.Size, m.Size, 1.0f, 0.5f, mr, mg, mb, WEATHER_MOTE_ALPHA * streak_dust * env * Dust_Lee(m.Ride, here));
				_WxDepthCode = 0.0f;
			}

			/*
			 * Emitters: what stands in the storm's way. Spawns are counted per second of render time
			 * (Dust_Spawn_Count), so none while paused, and only from what the player may see.
			 */
			if (std::max(dust, wind_peak * WEATHER_WIND_DUST_SHARE) > 0.02f && dt > 0.0f && TacticalMap != NULL) {
				float const pr = (blizzard ? 232.0f : 214.0f) / 255.0f * lum;
				float const pg = (blizzard ? 238.0f : 184.0f) / 255.0f * lum;
				float const pb = (blizzard ? 250.0f : 140.0f) / 255.0f * lum;

				// Buildings: puffs climb the windward face and spill over the roof.
				for (int bi = 0; bi < Buildings.Count(); bi++) {
					BuildingClass * b = Buildings[bi];
					if (b == NULL || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == NULL || b->Class->IsInvisibleInGame) continue;
					Coord const c = b->Center_Coord();
					float gsx, grow;
					Weather_Project_Ground(static_cast<float>(c.X), static_cast<float>(c.Y), gsx, grow);
					if (!in_view(gsx, grow, 320.0f)) continue;
					if (Scen != NULL && Scen->Special.IsFogOfWar && b->IsFogged) continue;
					if (!b->IsOwnedByPlayer && b->Visual_Character() == VISUAL_HIDDEN) continue;
					if (!Dust_Emitter_Clear(c)) continue;
					Point3D const dim = b->Class->Lepton_Dimensions();
					float const hx = static_cast<float>(dim.X) * 0.5f;
					float const hy = static_cast<float>(dim.Y) * 0.5f;
					float const along = std::fabs(dxl) * hx + std::fabs(dyl) * hy;		// Half extent along the wind ...
					float const across = std::fabs(cxl) * hx + std::fabs(cyl) * hy;	// ... and across it.
					float const roof_px = std::clamp(static_cast<float>(dim.Z), static_cast<float>(LEVEL_LEPTON_H), static_cast<float>(LEVEL_LEPTON_H * 10)) * zpx;
					int const n = Dust_Spawn_Count(WEATHER_PUFF_RATE * dust * std::max(2.0f * across / 256.0f, 0.5f), dt);
					for (int k = 0; k < n; k++) {
						float const t = Dust_Random(-1.0f, 1.0f);
						DustBit & p = Dust_Alloc_Bit(DUST_PUFF);
						p.X = static_cast<float>(c.X) - dxl * (along + 40.0f) + cxl * across * t;
						p.Y = static_cast<float>(c.Y) - dyl * (along + 40.0f) + cyl * across * t;
						bool roof = false;
						Weather_Surface_At(p.X, p.Y, p.Base, roof);
						p.Lift = Dust_Random(2.0f, 10.0f);
						p.Phase = roof_px + Dust_Random(4.0f, 14.0f);		// Lift where it tops the roof.
						p.VLift = p.Phase / Dust_Random(0.8f, 1.2f);		// Climbs the face in about a second.
						float const sp = Dust_Random(250.0f, 450.0f);
						p.VX = dxl * sp + cxl * t * 120.0f;
						p.VY = dyl * sp + cyl * t * 120.0f;
						p.Life = Dust_Random(1.0f, 1.8f);
						p.Size0 = Dust_Random(5.0f, 8.0f);
						p.Size1 = Dust_Random(16.0f, 24.0f);
						p.Alpha = WEATHER_PUFF_ALPHA * dust;
						p.R = pr;
						p.G = pg;
						p.B = pb;
					}
				}

				/*
				 * Vehicles: grit streams off the downwind half of a moving one and it kicks up
				 * ground puffs; a standing one only gives off a faint wisp on its windward side.
				 * Movement is measured from where it stood when game time last advanced.
				 */
				for (int ui = 0; ui < Units.Count(); ui++) {
					UnitClass * u = Units[ui];
					if (u == NULL || !u->IsActive || u->IsInLimbo || !u->IsDown || u->Class == NULL) continue;
					Coord const c = u->Center_Coord();
					float gsx, grow;
					Weather_Project_Ground(static_cast<float>(c.X), static_cast<float>(c.Y), gsx, grow);
					if (!in_view(gsx, grow, 200.0f)) continue;
					if (!Dust_Emitter_Clear(c)) continue;
					if (u->Visual_Character() == VISUAL_HIDDEN) continue;
					if (c.Z - Map.Get_Height_GL(c) > 2 * LEVEL_LEPTON_H) continue;	// Airborne (jumpjet, hover over a cliff).
					DustMover & mv = _Movers[static_cast<void const *>(u)];
					if (mv.Seen == 0 && mv.Frame == 0) {
						mv = DustMover{ c.X, c.Y, Frame, 0.0f, Frame };
					}
					if (Frame != mv.Frame) {
						int const df = Frame - mv.Frame;
						float const ddx = static_cast<float>(c.X - mv.X);
						float const ddy = static_cast<float>(c.Y - mv.Y);
						mv.Speed = (df > 0 && df < 30) ? std::sqrt(ddx * ddx + ddy * ddy) / static_cast<float>(df) : 0.0f;
						mv.X = c.X;
						mv.Y = c.Y;
						mv.Frame = Frame;
					}
					mv.Seen = Frame;
					float const moving = std::clamp(mv.Speed / WEATHER_FULL_SPEED, 0.0f, 1.0f);
					Point3D const dim = u->Class->Lepton_Dimensions();
					float const rad = std::clamp(static_cast<float>(std::max(dim.X, dim.Y)) * 0.5f, 60.0f, 200.0f);
					if (moving > 0.05f) {
						int const n = Dust_Spawn_Count(WEATHER_GRIT_RATE * dust * moving, dt);
						for (int k = 0; k < n; k++) {
							DustBit & p = Dust_Alloc_Bit(DUST_GRIT);
							float const a = Dust_Random(0.0f, rad);
							float const t = Dust_Random(-rad, rad);
							p.X = static_cast<float>(c.X) + dxl * a + cxl * t;
							p.Y = static_cast<float>(c.Y) + dyl * a + cyl * t;
							bool roof = false;
							Weather_Surface_At(p.X, p.Y, p.Base, roof);
							p.Lift = Dust_Random(3.0f, 16.0f);
							float const sp = Dust_Random(1800.0f, 2600.0f);
							p.VX = dxl * sp;
							p.VY = dyl * sp;
							p.Life = Dust_Random(0.35f, 0.7f);
							p.Size0 = Dust_Random(8.0f, 16.0f);
							p.Alpha = WEATHER_GRIT_ALPHA * dust;
							p.Side = (Weather_Render_Random(2) == 0) ? 1.0f : -1.0f;
							p.R = (blizzard ? 228.0f : 190.0f) / 255.0f * lum;
							p.G = (blizzard ? 236.0f : 160.0f) / 255.0f * lum;
							p.B = (blizzard ? 250.0f : 115.0f) / 255.0f * lum;
						}
						int const kicks = Dust_Spawn_Count(WEATHER_KICK_RATE * dust * moving, dt);
						for (int k = 0; k < kicks; k++) {
							DustBit & p = Dust_Alloc_Bit(DUST_PUFF);
							float const t = Dust_Random(-rad, rad) * 0.6f;
							p.X = static_cast<float>(c.X) + cxl * t;
							p.Y = static_cast<float>(c.Y) + cyl * t;
							bool roof = false;
							Weather_Surface_At(p.X, p.Y, p.Base, roof);
							p.Lift = 0.0f;
							p.Phase = 14.0f;
							p.VLift = 10.0f;
							p.VX = dxl * 300.0f;
							p.VY = dyl * 300.0f;
							p.Life = Dust_Random(0.6f, 1.0f);
							p.Size0 = 3.0f;
							p.Size1 = 9.0f;
							p.Alpha = WEATHER_KICK_ALPHA * dust;
							p.R = pr;
							p.G = pg;
							p.B = pb;
						}
					} else {
						int const n = Dust_Spawn_Count(WEATHER_UNIT_WISP_RATE * dust, dt);
						for (int k = 0; k < n; k++) {
							DustBit & p = Dust_Alloc_Bit(DUST_PUFF);
							float const t = Dust_Random(-rad, rad);
							p.X = static_cast<float>(c.X) - dxl * (rad + 30.0f) + cxl * t;
							p.Y = static_cast<float>(c.Y) - dyl * (rad + 30.0f) + cyl * t;
							bool roof = false;
							Weather_Surface_At(p.X, p.Y, p.Base, roof);
							p.Lift = 2.0f;
							p.Phase = 28.0f;
							p.VLift = 20.0f;
							p.VX = dxl * 300.0f;
							p.VY = dyl * 300.0f;
							p.Life = Dust_Random(0.8f, 1.2f);
							p.Size0 = 4.0f;
							p.Size1 = 12.0f;
							p.Alpha = 0.6f * WEATHER_PUFF_ALPHA * dust;
							p.R = pr;
							p.G = pg;
							p.B = pb;
						}
					}
				}
				if (_Movers.size() > static_cast<size_t>(4 * Units.Count() + 64)) {
					for (auto it = _Movers.begin(); it != _Movers.end();) {
						it = (Frame - it->second.Seen > 60) ? _Movers.erase(it) : std::next(it);
					}
				}

				// Trees (flammable terrain objects): leaves blown off the crown.
				for (int ti = 0; ti < Terrains.Count(); ti++) {
					TerrainClass * tr = Terrains[ti];
					if (blizzard) break;	// Winter trees have no leaves to lose.
					if (tr == NULL || tr->IsInLimbo || !tr->IsDown || tr->Class == NULL || !tr->Class->IsFlammable) continue;
					Coord const c = tr->Center_Coord();
					float gsx, grow;
					Weather_Project_Ground(static_cast<float>(c.X), static_cast<float>(c.Y), gsx, grow);
					if (!in_view(gsx, grow, 200.0f)) continue;
					int const n = Dust_Spawn_Count(WEATHER_LEAF_RATE * dust, dt);
					if (n <= 0 || !Dust_Emitter_Clear(c)) continue;
					for (int k = 0; k < n; k++) {
						DustBit & p = Dust_Alloc_Bit(DUST_LEAF);
						float const t = Dust_Random(-60.0f, 60.0f);
						p.X = static_cast<float>(c.X) + cxl * t;
						p.Y = static_cast<float>(c.Y) + cyl * t;
						bool roof = false;
						Weather_Surface_At(p.X, p.Y, p.Base, roof);
						p.Lift = Dust_Random(28.0f, 60.0f);
						p.VLift = -Dust_Random(6.0f, 14.0f);
						float const sp = Dust_Random(700.0f, 1100.0f);
						p.VX = dxl * sp;
						p.VY = dyl * sp;
						p.Life = Dust_Random(1.2f, 2.2f);
						p.Size0 = Dust_Random(1.0f, 1.6f);
						p.Phase = Dust_Random(0.0f, 6.2831853f);
						p.Alpha = WEATHER_LEAF_ALPHA;
						p.Side = (Weather_Render_Random(2) == 0) ? 1.0f : -1.0f;
						bool const green = Weather_Render_Random(2) == 0;
						p.R = (green ? 88.0f : 120.0f) / 255.0f * lum;
						p.G = (green ? 104.0f : 92.0f) / 255.0f * lum;
						p.B = (green ? 52.0f : 50.0f) / 255.0f * lum;
					}
				}

				// Tiberium fields: crystal glints carried off downwind (the visible cells the spores use).
				if (_SporeSourceCount > 0 && !blizzard) {
					int const n = std::min(Dust_Spawn_Count(WEATHER_GLINT_RATE * dust * static_cast<float>(std::max(_SporeTiberiumCells, _SporeSourceCount)), dt), 8);
					for (int k = 0; k < n; k++) {
						int const si = static_cast<int>(Weather_Render_Random(static_cast<unsigned>(_SporeSourceCount)));
						Coord const & c = _SporeSourceCells[si];
						DustBit & p = Dust_Alloc_Bit(DUST_GLINT);
						p.X = static_cast<float>(c.X) + Dust_Random(-128.0f, 128.0f);
						p.Y = static_cast<float>(c.Y) + Dust_Random(-128.0f, 128.0f);
						bool roof = false;
						Weather_Surface_At(p.X, p.Y, p.Base, roof);
						p.Lift = Dust_Random(2.0f, 10.0f);
						p.VLift = Dust_Random(4.0f, 12.0f);
						float const sp = Dust_Random(1200.0f, 1800.0f);
						p.VX = dxl * sp;
						p.VY = dyl * sp;
						p.Life = Dust_Random(0.5f, 1.0f);
						p.Size0 = 1.2f;
						p.Phase = Dust_Random(0.0f, 6.2831853f);
						p.Alpha = WEATHER_GLINT_GAIN * dust;
						p.Side = (Weather_Render_Random(2) == 0) ? 1.0f : -1.0f;
						int const species = _SporeSourceSpecies[si];
						p.R = (species == 1) ? 15.0f / 255.0f : ((species == 2) ? 1.0f : 130.0f / 255.0f);
						p.G = (species == 1) ? 180.0f / 255.0f : ((species == 2) ? 60.0f / 255.0f : 240.0f / 255.0f);
						p.B = (species == 1) ? 1.0f : ((species == 2) ? 50.0f / 255.0f : 130.0f / 255.0f);
					}
				}
			}

			// Ion dust haze: broad, faint puffs drifting low along the gusts; they are drawn by the puff pass below.
			if (ion_peak > 0.02f && dt > 0.0f && TacticalMap != NULL) {
				int const n = Dust_Spawn_Count(WEATHER_ION_HAZE_RATE * (ion_dust / WEATHER_ION_DUST_SHARE) * area, dt);
				for (int k = 0; k < n; k++) {
					float const vx = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(w + 200))) - 100.0f;
					float const vg = static_cast<float>(Weather_Render_Random(static_cast<unsigned>(h + 40)));
					float hx = 0.0f;
					float hy = 0.0f;
					Weather_Unproject_Ground(vx, vg, hx, hy);
					if (!Weather_Cell_Clear(hx, hy)) continue;
					DustBit & p = Dust_Alloc_Bit(DUST_PUFF);
					p.X = hx;
					p.Y = hy;
					bool roof = false;
					Weather_Surface_At(p.X, p.Y, p.Base, roof);
					p.Lift = Dust_Random(4.0f, 14.0f);
					p.Phase = 1.0e9f;	// Never climbs a face: it stays a haze.
					p.VLift = 0.0f;
					float const sp = Dust_Random(500.0f, 900.0f) * gust_speed;
					p.VX = dxl * sp;
					p.VY = dyl * sp;
					p.Life = Dust_Random(2.5f, 4.0f);
					p.Size0 = Dust_Random(50.0f, 80.0f);
					p.Size1 = Dust_Random(90.0f, 130.0f);
					p.Alpha = WEATHER_ION_HAZE_ALPHA * std::clamp(ion_dust / WEATHER_ION_DUST_SHARE, 0.0f, 1.25f);
					p.R = sr;
					p.G = sg;
					p.B = sb;
				}
			}

			// Puffs, grit, leaves and glints: move, then draw.
			for (int i = _BitRing.Begin(WEATHER_BIT_MAX); i >= 0; i = _BitRing.After(i, WEATHER_BIT_MAX)) {
				DustBit & p = _Bits[i];
				if (!p.Live) continue;
				p.Age += dt;
				if (p.Age >= p.Life) {
					p.Live = false;
					continue;
				}
				float here = p.Base;
				if (p.Kind == DUST_PUFF) {
					p.Lift += p.VLift * dt;
					if (p.Lift >= p.Phase) {
						// Topped the face: it stops climbing and the wind takes it over the roof.
						p.Lift = std::min(p.Lift, p.Phase + 12.0f);
						p.VLift *= std::exp(-4.0f * dt);
						float const k = 1.0f - std::exp(-2.0f * dt);
						p.VX += (dxl * 900.0f * gust_speed - p.VX) * k;
						p.VY += (dyl * 900.0f * gust_speed - p.VY) * k;
					}
					p.X += p.VX * dt;
					p.Y += p.VY * dt;
				} else {
					here = Dust_Ride(p.X, p.Y, dxl, dyl, dt, p.Base, p.Cross, p.Side);
					float const sp = std::sqrt(p.VX * p.VX + p.VY * p.VY);
					p.X += (p.VX + cxl * p.Cross * sp) * dt;
					p.Y += (p.VY + cyl * p.Cross * sp) * dt;
					p.Lift = std::max(p.Lift + p.VLift * dt, 1.0f);
					p.Phase += dt * ((p.Kind == DUST_LEAF) ? 7.0f : 11.0f);
				}
				if (!Weather_Cell_Clear(p.X, p.Y)) continue;
				float gsx, grow;
				Weather_Project_Ground(p.X, p.Y, gsx, grow);
				float px = gsx;
				float const py = grow - p.Base * zpx - p.Lift;
				if (!in_view(px, py, 80.0f)) continue;
				float const u = std::clamp(p.Age / p.Life, 0.0f, 1.0f);
				switch (p.Kind) {
					case DUST_PUFF: {
						int const zp = Weather_Particle_Depth(grow, false, tactical_rect);
						if (!Weather_Depth_Pass(static_cast<int>(px), static_cast<int>(py), zp, tactical_rect)) break;
						float const rad = p.Size0 + (p.Size1 - p.Size0) * u;
						float const a = p.Alpha * std::min(1.0f, p.Age / 0.15f) * (1.0f - u);
						Wx_Disc(_WxAlpha, ox + px, oy + py, rad, rad * 0.75f, 1.0f, 0.0f, p.R, p.G, p.B, a);
						_WxDepthCode = 0.0f;
						break;
					}
					case DUST_GRIT: {
						float tdx, tdy;
						screen_dir(p.VX / std::max(std::sqrt(p.VX * p.VX + p.VY * p.VY), 1.0f) + cxl * p.Cross,
							p.VY / std::max(std::sqrt(p.VX * p.VX + p.VY * p.VY), 1.0f) + cyl * p.Cross, tdx, tdy);
						float const a = p.Alpha * std::sin(3.14159265f * u) * Dust_Lee(p.Base, here);
						Wx_Streak(_WxAlpha, ox + px, oy + py, ox + px - tdx * p.Size0, oy + py - tdy * p.Size0, 0.55f, 0.0f, p.R, p.G, p.B, a);
						break;
					}
					case DUST_LEAF: {
						px += std::sin(p.Phase) * 4.0f;
						float const a = p.Alpha * std::min(1.0f, p.Age / 0.2f) * std::clamp((p.Life - p.Age) / 0.4f, 0.0f, 1.0f);
						Wx_Disc(_WxAlpha, ox + px, oy + py, p.Size0, p.Size0 * (0.45f + 0.35f * std::fabs(std::cos(p.Phase))), 1.0f, 0.4f, p.R, p.G, p.B, a);
						break;
					}
					case DUST_GLINT: {
						float const a = p.Alpha * std::sin(3.14159265f * u) * (0.7f + 0.3f * std::sin(p.Phase * 3.0f));
						Wx_Disc(_WxAdd, ox + px, oy + py, p.Size0, p.Size0, 1.0f, 0.2f, p.R, p.G, p.B, a);
						break;
					}
				}
			}
			_BitRing.Trim(WEATHER_BIT_MAX, [](int i) { return _Bits[i].Live; });
		}

		// Hot-surface rain steam puffs & wet vehicle wheel spray (render-only fixed ring buffer, no pointer maps).
		if (!snow && dt > 0.0f && TacticalMap != NULL) {
			struct ExtraPuff { float X, Y, Z, VX, VY, VZ, Age, Life, Size0, Size1, Alpha; bool Live; };
			static int const MAX_EXTRA_PUFFS = 160;
			static ExtraPuff extra_puffs[MAX_EXTRA_PUFFS] = {};
			static int extra_cursor = 0;
			float surf_wet = 0.0f, surf_rain = 0.0f, surf_snow = 0.0f, surf_dust = 0.0f;
			Render_Surface_State(surf_wet, surf_rain, surf_snow, surf_dust);
			float const zpx = Weather_ZPix();
			float const amb = std::clamp(Weather_Shown_Ambient() / 100.0f, 0.3f, 1.1f);
			float const lum = 0.45f + 0.55f * amb;
			float const fw = static_cast<float>(w);
			float const fh = static_cast<float>(h);
			float wind_e = 1.0f, wind_n = 0.0f;
			Render_Wind(wind_e, wind_n);
			float const speed = SkyClouds::Wind_Scale(Sim_Wind_Speed());
			wind_e *= speed;
			wind_n *= speed;

			if (surf_rain > 0.45f && (Frame % 6) == 0) {
				int emitted = 0;
				for (int bi = 0; bi < Buildings.Count() && emitted < 4; ++bi) {
					BuildingClass * b = Buildings[bi];
					if (b == NULL || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == NULL || b->Class->IsInvisibleInGame) continue;
					float const heat = Gpu_Building_Heat(b);
					if (heat < 0.25f && b->HealthRatio > Rule->ConditionRed) continue;
					Coord const c = b->Center_Coord();
					float gsx = 0.0f, grow = 0.0f;
					Weather_Project_Ground(static_cast<float>(c.X), static_cast<float>(c.Y), gsx, grow);
					if (gsx < -80.0f || gsx > fw + 80.0f || grow < -80.0f || grow > fh + 80.0f) continue;
					if (!Weather_Cell_Clear(static_cast<float>(c.X), static_cast<float>(c.Y))) continue;
					Point3D const dim = b->Class->Lepton_Dimensions();
					ExtraPuff & pf = extra_puffs[extra_cursor];
					extra_cursor = (extra_cursor + 1) % MAX_EXTRA_PUFFS;
					pf.X = static_cast<float>(c.X) + (static_cast<float>(Weather_Render_Random(101)) / 100.0f - 0.5f) * static_cast<float>(dim.X) * 0.5f;
					pf.Y = static_cast<float>(c.Y) + (static_cast<float>(Weather_Render_Random(101)) / 100.0f - 0.5f) * static_cast<float>(dim.Y) * 0.5f;
					pf.Z = static_cast<float>(c.Z + std::max(dim.Z, LEVEL_LEPTON_H * 2));
					pf.VX = wind_e * 90.0f;
					pf.VY = -wind_n * 90.0f;
					pf.VZ = 90.0f + static_cast<float>(Weather_Render_Random(55));
					pf.Age = 0.0f;
					pf.Life = 1.4f + static_cast<float>(Weather_Render_Random(90)) / 100.0f;
					pf.Size0 = 4.0f;
					pf.Size1 = 15.0f;
					pf.Alpha = 0.14f * surf_rain;
					pf.Live = true;
					++emitted;
				}
			}
			if (surf_wet > 0.45f && (Frame % 3) == 0) {
				int emitted = 0;
				for (int ui = 0; ui < Units.Count() && emitted < 6; ++ui) {
					UnitClass * u = Units[ui];
					if (u == NULL || !u->IsActive || u->IsInLimbo || !u->IsDown || u->Class == NULL) continue;
					if (u->TClass->Speed == SPEED_HOVER || u->HeightAGL > LEVEL_LEPTON_H) continue;
					if (u->Locomotion == NULL || !u->Locomotion->Is_Moving_Now()) continue;
					Coord const c = u->Center_Coord();
					Cell const cc = c.As_Cell();
					if (!Map.Is_Valid(cc) || Map[cc].Land_Type() == LAND_WATER) continue;
					float gsx = 0.0f, grow = 0.0f;
					Weather_Project_Ground(static_cast<float>(c.X), static_cast<float>(c.Y), gsx, grow);
					if (gsx < -40.0f || gsx > fw + 40.0f || grow < -40.0f || grow > fh + 40.0f) continue;
					if (!Weather_Cell_Clear(static_cast<float>(c.X), static_cast<float>(c.Y))) continue;
					ExtraPuff & pf = extra_puffs[extra_cursor];
					extra_cursor = (extra_cursor + 1) % MAX_EXTRA_PUFFS;
					pf.X = static_cast<float>(c.X) + (static_cast<float>(Weather_Render_Random(41)) - 20.0f);
					pf.Y = static_cast<float>(c.Y) + (static_cast<float>(Weather_Render_Random(41)) - 20.0f);
					pf.Z = static_cast<float>(Map.Get_Height_GL(c)) + 8.0f;
					pf.VX = wind_e * 60.0f;
					pf.VY = -wind_n * 60.0f;
					pf.VZ = 45.0f + static_cast<float>(Weather_Render_Random(35));
					pf.Age = 0.0f;
					pf.Life = 0.45f + static_cast<float>(Weather_Render_Random(35)) / 100.0f;
					pf.Size0 = 2.5f;
					pf.Size1 = 7.5f;
					pf.Alpha = 0.16f * surf_wet;
					pf.Live = true;
					++emitted;
				}
			}
			for (int i = 0; i < MAX_EXTRA_PUFFS; ++i) {
				ExtraPuff & pf = extra_puffs[i];
				if (!pf.Live) continue;
				pf.Age += dt;
				if (pf.Age >= pf.Life) {
					pf.Live = false;
					continue;
				}
				pf.X += pf.VX * dt;
				pf.Y += pf.VY * dt;
				pf.Z += pf.VZ * dt;
				if (!Weather_Cell_Clear(pf.X, pf.Y)) continue;
				float gsx = 0.0f, grow = 0.0f;
				Weather_Project_Ground(pf.X, pf.Y, gsx, grow);
				float const py = grow - pf.Z * zpx;
				if (gsx < -40.0f || gsx > fw + 40.0f || py < -40.0f || py > fh + 40.0f) continue;
				float const u = std::clamp(pf.Age / pf.Life, 0.0f, 1.0f);
				float const rad = pf.Size0 + (pf.Size1 - pf.Size0) * u;
				float const a = pf.Alpha * std::sin(3.14159265f * u);
				Weather_Particle_Depth(grow, false, tactical_rect);
				Wx_Disc(_WxAlpha, ox + gsx, oy + py, rad, rad * 0.7f, 0.8f, 0.0f, 0.84f * lum, 0.88f * lum, 0.94f * lum, a);
				_WxDepthCode = 0.0f;
			}
		}

		GpuWeatherFrame frame = {};
		frame.ClipX = tactical_rect.X;
		frame.ClipY = tactical_rect.Y;
		frame.ClipW = tactical_rect.Width;
		frame.ClipH = tactical_rect.Height;
		frame.Verts[GPU_WEATHER_ALPHA] = _WxAlpha.empty() ? nullptr : _WxAlpha.data();
		frame.QuadCount[GPU_WEATHER_ALPHA] = static_cast<int>(_WxAlpha.size() / 4);
		frame.Verts[GPU_WEATHER_ADD] = _WxAdd.empty() ? nullptr : _WxAdd.data();
		frame.QuadCount[GPU_WEATHER_ADD] = static_cast<int>(_WxAdd.size() / 4);
		frame.Grade[0] = frame.Grade[1] = frame.Grade[2] = 1.0f;
		if (Scen != NULL) {
			/*
			 * World grade, on fractional game time (so it stands still while the game is paused).
			 *
			 * V7: the cells are still lit by the director's relight steps (cell lighting is saved
			 * state and must stay exactly as it is), but what reaches the screen glides: on the
			 * frame a step lands the screen shows shown / baked = old / new, i.e. no jump, and the
			 * shown value then crosses to the new one at an even rate until the next step lands, so
			 * a dawn or dusk is one ramp rather than a jump eased over a second every 3 s. A sudden
			 * change (a trigger, a storm) is spread over the same time. Exact for cells lit by the
			 * scenario ambient alone; on cells that local lights also reach the step is
			 * under-compensated in proportion to the lights' share (never a larger jump).
			 *
			 * V6: during a gameplay ion storm whose colour is graded on the GPU, each channel is
			 * multiplied by the scenario's ion tint over its normal tint, which is what replacing
			 * every drawer's tint with the ion tint did on the CPU; it eases in and out over about
			 * a second instead of the old stall behind screen static.
			 */
			double const game_time = static_cast<double>(Frame) + static_cast<double>(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f));
			float frames = (_GradeLastGameTime < 0.0) ? 0.0f : static_cast<float>(game_time - _GradeLastGameTime);
			_GradeLastGameTime = game_time;
			frames = std::clamp(frames, 0.0f, 30.0f);

			int const cur_amb = Scen->CurrentAmbientLight;
			int const cur_tint[3] = { std::max(1, Scen->RedTint), std::max(1, Scen->GreenTint), std::max(1, Scen->BlueTint) };
			if (_BakedAmbient < 0 || std::abs(cur_amb - _BakedAmbient) > 1) {
				_BakedAmbient = cur_amb;	// Relit outside the director (load, trigger, storm): take it as drawn.
			}

			float const span = static_cast<float>(WEATHER_STEP_FRAMES);
			if (_GradeAmbient < 0.0f) {
				_GlideAmbient.Snap(static_cast<float>(cur_amb), game_time);
				for (int c = 0; c < 3; c++) {
					_GlideTint[c].Snap(static_cast<float>(cur_tint[c]), game_time);
				}
			}
			_GlideAmbient.Follow(static_cast<float>(cur_amb), game_time, span);
			_GradeAmbient = _GlideAmbient.Value(game_time, span);
			for (int c = 0; c < 3; c++) {
				_GlideTint[c].Follow(static_cast<float>(cur_tint[c]), game_time, span);
				_GradeTint[c] = _GlideTint[c].Value(game_time, span);
			}

			float const ion_target = (IsActive && _IonTintOnGpu && !Weather_Hourly()) ? 1.0f : 0.0f;
			_GradeIon += (ion_target - _GradeIon) * (1.0f - std::exp(-frames / WEATHER_ION_EASE_FRAMES));
			if (std::fabs(_GradeIon - ion_target) < 0.002f) {
				_GradeIon = ion_target;
			}
			int const ion_tint[3] = { Scen->IonRedTint, Scen->IonGreenTint, Scen->IonBlueTint };

			/*
			 * V9: in heavy rain (precipitation above 500 of 1024, full at 900) the ground gets wet
			 * over about 15 s of game time and dries over about 40 s once the rain eases.
			 */
			float const wet_target = snow ? 0.0f : std::clamp(static_cast<float>(PrecipLevel - 500) / 400.0f, 0.0f, 1.0f);
			float const wet_frames = static_cast<float>(TICKS_PER_SECOND) * ((wet_target > _GradeWet) ? 15.0f : 40.0f);
			_GradeWet += (wet_target - _GradeWet) * (1.0f - std::exp(-frames / wet_frames));
			float const wet[3] = { WEATHER_WET_R, WEATHER_WET_G, WEATHER_WET_B };

			// The storm kind's ambient cast, over the violet the simulation's ion tint leaves in the cells.
			StormPaletteType storm_palette;
			Render_Storm_Palette(storm_palette);
			float const storm_share = std::min(Render_Ion_Storm(), 1.0f);

			// The ion tint colours the picture and leaves its level alone: the atmosphere's exposure sets how dark the storm is.
			bool const exposed = GpuPost_Fx_Scene_Recording();
			float ion_luma = 1.0f;
			if (exposed) {
				static const float luma_w[3] = { 0.299f, 0.587f, 0.114f };
				ion_luma = 0.0f;
				for (int c = 0; c < 3; c++) {
					float const ion_c = std::clamp(static_cast<float>(ion_tint[c]) / static_cast<float>(cur_tint[c]), 0.2f, 2.0f);
					ion_luma += luma_w[c] * (1.0f + (ion_c - 1.0f) * _GradeIon * WEATHER_ION_TINT_KEEP);
				}
				ion_luma = std::max(ion_luma, 0.2f);
			}

			// The hour table tints the cells violet under an ion storm (Weather_Hour_Tint); the picture gets the tint of the same hour and weather without the ion part.
			float ion_untint[3] = { 1.0f, 1.0f, 1.0f };
			int const active_ion = Weather_Ion_Level();
			if (Weather_Hourly() && active_ion > 0) {
				int with[3];
				int without[3];
				int const u = Weather_Day_U(Frame - (std::max(Frame, 0) % WEATHER_STEP_FRAMES));
				bool const snow_theater = Weather_Is_Snow_Theater();
				Weather_Hour_Tint(u, CloudLevel, PrecipLevel, active_ion, DustLevel, snow_theater, with[0], with[1], with[2]);
				Weather_Hour_Tint(u, CloudLevel, PrecipLevel, 0, DustLevel, snow_theater, without[0], without[1], without[2]);
				for (int c = 0; c < 3; c++) {
					ion_untint[c] = static_cast<float>(without[c]) / static_cast<float>(with[c]);
				}
			}

			// The moon's phase (lunar.h): the night picture is brighter and more silver at a full moon, darker and bluer at a new one.
			float moon_grade[3] = { 1.0f, 1.0f, 1.0f };
			if (Weather_Hourly()) {
				float const night = static_cast<float>(Render_Night_Level()) / 1024.0f;
				float const lit = Lunar::Lit(Weather_Moon_Phase(Frame));
				float tint[3];
				Lunar::Tint(lit, tint);
				float const light = 1.0f + (Lunar::Night_Light(lit) - 1.0f) * night;
				for (int c = 0; c < 3; c++) {
					moon_grade[c] = light * (1.0f + (tint[c] - 1.0f) * WEATHER_MOON_GRADE_TINT * night);
				}
			}

			// A cell's light is affine in the ambient (CellClass::Init_Light), so the step is hidden by that affine ratio.
			float const light_offset = Weather_View_Light_Offset(w, h);
			float const per_ambient = static_cast<float>(NORMAL_LIGHT) / 100.0f;
			float const amb_ratio = std::max(per_ambient * _GradeAmbient + light_offset, 1.0f) / std::max(per_ambient * static_cast<float>(std::max(_BakedAmbient, 1)) + light_offset, 1.0f);
			for (int c = 0; c < 3; c++) {
				float g = amb_ratio * (_GradeTint[c] / static_cast<float>(cur_tint[c])) * ion_untint[c] * moon_grade[c];
				float const ion_c = std::clamp(static_cast<float>(ion_tint[c]) / static_cast<float>(cur_tint[c]), 0.2f, 2.0f);
				g *= (1.0f + (ion_c - 1.0f) * _GradeIon * WEATHER_ION_TINT_KEEP) / ion_luma;
				g *= 1.0f - wet[c] * _GradeWet;
				g *= Atmo_State().WorldTint[c];
				g *= 1.0f + (storm_palette.Grade[c] - 1.0f) * storm_share;
				if (!exposed) {
					g *= 1.0f + WEATHER_ION_LIFT * storm_share;
				}
				frame.Grade[c] = std::clamp(g, 0.25f, 1.9f);
			}
			if (_AtmoBench) {
				DebugString("[DAYGLIDE] frame=%d time=%.3f ambient=%d baked=%d shown=%.3f offset=%.1f tint=%d,%d,%d shown_tint=%.2f,%.2f,%.2f grade=%.4f,%.4f,%.4f\n",
					(int)Frame, game_time, cur_amb, _BakedAmbient, _GradeAmbient, light_offset, cur_tint[0], cur_tint[1], cur_tint[2],
					_GradeTint[0], _GradeTint[1], _GradeTint[2], frame.Grade[0], frame.Grade[1], frame.Grade[2]);
			}
		}

		/*
		 * V2/V5 lightning flash on the GPU: dst * (1 + gain), so black (shroud, margins) stays
		 * black and nothing is uploaded from the CPU. About two thirds of the old peak: the old
		 * flash lerped up to 59% of the way to blue-white (a bolt, strength 820: 44%), which on a
		 * mid-grey is a gain of about 0.49; a bolt now peaks at 0.32 around the strike and 0.11
		 * across the rest of the view, atmospheric flashes (no strike) 0.20-0.36 everywhere. The
		 * envelope is softer: a 35 ms rise, then (1 - u)^2 over 420 ms (was quadratic over 300 ms).
		 */
		if (flash_env > 0.0f) {
			float const peak = static_cast<float>(FlashPeak) / 1024.0f;
			// An ion storm's share of a plain storm's flash (ionaurora.h Flash_Far, Flash_Near).
			float const ion_flash = std::min(Render_Ion_Storm(), 1.0f);
			int const flash_ambient = Weather_Storm_Free_Ambient();
			float const ion_far = IonAurora::Flash_Far(flash_ambient, ion_flash);
			float const ion_near = IonAurora::Flash_Near(flash_ambient, ion_flash);
			StormPaletteType palette;
			Render_Storm_Palette(palette);
			frame.FlashColor[0] = palette.Flash[0];
			frame.FlashColor[1] = palette.Flash[1];
			frame.FlashColor[2] = palette.Flash[2];
			if (_FlashHasStrike && TacticalMap != NULL) {
				float fsx, frow;
				Weather_Project_Ground(static_cast<float>(_FlashStrike.X), static_cast<float>(_FlashStrike.Y), fsx, frow);
				frame.FlashX = ox + fsx;
				frame.FlashY = oy + frow - static_cast<float>(_FlashStrike.Z) * Weather_ZPix();
				frame.FlashRadius = WEATHER_FLASH_RADIUS * (1.0f + (IonAurora::FLASH_RADIUS - 1.0f) * ion_flash);
				float const bolt_k = std::min(Dev_Look(DEVLOOK_ION_STORM), 1.5f);	// A bolt's ground flash follows the ion storm slider.
				frame.FlashNear = WEATHER_FLASH_NEAR * peak * flash_env * bolt_k * ion_near;
				frame.FlashFar = WEATHER_FLASH_NEAR * WEATHER_FLASH_FAR_SHARE * peak * flash_env * bolt_k * ion_far;
			} else {
				frame.FlashRadius = 0.0f;
				frame.FlashNear = WEATHER_FLASH_NEAR * peak * flash_env * ion_far;
				frame.FlashFar = frame.FlashNear;
			}
		}
		Video_Set_Weather(frame);
		DaylightLookType look;
		Render_Daylight_Look(look);
		float const glow_x = (frame.FlashRadius > 0.0f) ? frame.FlashX - ox : 0.5f * static_cast<float>(w);
		float const glow_y = (frame.FlashRadius > 0.0f) ? frame.FlashY - oy : 0.5f * static_cast<float>(h);
		Weather_Atmosphere(look, flash_env, frame.FlashRadius > 0.0f, glow_x, glow_y);
		_LightningFlash = Render_Ion_Calm() ? 0.0f : std::clamp(flash_env, 0.0f, 1.0f);
		return;	// Nothing is left for the composite.
	} else if (_WeatherParticlesGpu) {
		_LightningFlash = 0.0f;
		Rain_Reset_Pools(false);
		for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) _WeatherParticles[i].Live = false;
		for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) _WeatherSplashes[i].Active = false;
		_WeatherParticlesGpu = false;
	}

	if (flash_level <= 0 && !drops && !spores) {
		return;
	}

	void * buffer = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		buffer = surface.Lock();
	}
	if (buffer == NULL) {
		return;
	}
	int const stride = surface.Stride();
	char * base = static_cast<char *>(buffer) + tactical_rect.Y * stride + tactical_rect.X * 2;
	int const w = tactical_rect.Width;
	int const h = tactical_rect.Height;

	/*
	 * Only the drops are clipped to the visible-terrain mask (the flash brightens the whole view
	 * and never reads it). Rebuilding it costs one cell lookup per 16x16 tile of the view, every
	 * frame while scrolling, so a flash on its own no longer pays for it.
	 */
	if (drops) {
		Weather_Update_Mask(w, h, now);
	}

	/*
	 * Cloud shadows are no longer drawn here: they were a per-pixel CPU pass over the whole
	 * tactical view every frame (~8.3M pixels at 4K). The GPU now multiplies a tileable cloud
	 * texture over the view at present time (Tactical::Render -> Video_Set_Cloud_Overlay,
	 * strength from Render_Cloud_Shadow, drift on game time).
	 */

	if (flash_level > 0) {
		CompositeDirty_Mark_Surface(&surface, tactical_rect);
		int const level = std::min(flash_level, 16);
		StormPaletteType palette;
		Render_Storm_Palette(palette);
		int const target_r = std::clamp(static_cast<int>(std::lround(palette.CpuFlash[0] * 31.0f)), 0, 31);
		int const target_g = std::clamp(static_cast<int>(std::lround(palette.CpuFlash[1] * 63.0f)), 0, 63);
		int const target_b = std::clamp(static_cast<int>(std::lround(palette.CpuFlash[2] * 31.0f)), 0, 31);
		uint16_t const * lut = Weather_Flash_LUT(level, target_r, target_g, target_b);

		/*
		 * Perf: the flash touches every pixel of the view (about 7.8M at 4K) on each frame of its
		 * 300 ms tail. A 128 KB table lookup per pixel is replaced by the same arithmetic eight
		 * pixels at a time (SSE2), bit-for-bit equal to the table: per 565 channel
		 * c + (((target - c) * k) >> 8) with an arithmetic shift, which never leaves the channel
		 * range for k <= 150, and black (0) pixels are left alone. The table still does the row tails.
		 */
		int const k = (level * 100) / 16;	// Must match Weather_Flash_LUT.
		__m128i const kv = _mm_set1_epi16(static_cast<short>(k));
		__m128i const tr = _mm_set1_epi16(static_cast<short>(target_r));
		__m128i const tg = _mm_set1_epi16(static_cast<short>(target_g));
		__m128i const tb = _mm_set1_epi16(static_cast<short>(target_b));
		__m128i const m5 = _mm_set1_epi16(0x1F);
		__m128i const m6 = _mm_set1_epi16(0x3F);
		__m128i const zero = _mm_setzero_si128();
		for (int y = 0; y < h; y++) {
			uint16_t * line = reinterpret_cast<uint16_t *>(base + y * stride);
			int x = 0;
			for (; x + 8 <= w; x += 8) {
				__m128i const px = _mm_loadu_si128(reinterpret_cast<__m128i const *>(line + x));
				__m128i const r = _mm_and_si128(_mm_srli_epi16(px, 11), m5);
				__m128i const g = _mm_and_si128(_mm_srli_epi16(px, 5), m6);
				__m128i const b = _mm_and_si128(px, m5);
				__m128i const nr = _mm_add_epi16(r, _mm_srai_epi16(_mm_mullo_epi16(_mm_sub_epi16(tr, r), kv), 8));
				__m128i const ng = _mm_add_epi16(g, _mm_srai_epi16(_mm_mullo_epi16(_mm_sub_epi16(tg, g), kv), 8));
				__m128i const nb = _mm_add_epi16(b, _mm_srai_epi16(_mm_mullo_epi16(_mm_sub_epi16(tb, b), kv), 8));
				__m128i const out = _mm_or_si128(_mm_or_si128(_mm_slli_epi16(nr, 11), _mm_slli_epi16(ng, 5)), nb);
				__m128i const is_black = _mm_cmpeq_epi16(px, zero);
				_mm_storeu_si128(reinterpret_cast<__m128i *>(line + x), _mm_andnot_si128(is_black, out));
			}
			for (; x < w; x++) {
				if (line[x] != 0) line[x] = lut[line[x]];
			}
		}
	}

	if (drops || spores) {
		Weather_Calibrate_Depth(w, h, tactical_rect, now);
	}

	if (spores) {
		Spore_Update(dt, false);
		Spore_Draw(surface, base, stride, tactical_rect);
	}

	if (drops) {
		/*
		 * Pixel-art scale precipitation: heavier weather means more drops, never bigger ones.
		 * Everything is clipped to the visible-terrain mask.
		 */
		int const active = std::clamp((WEATHER_CPU_PARTICLES * PrecipLevel) / 1024, 0, WEATHER_CPU_PARTICLES);
		int const ion = Weather_Ion_Level();

		/*
		 * Rain is a low-contrast bluish grey; ion storms push it toward violet. Dust storms carry
		 * no precipitation (their haze is drawn on the GPU), so any drops left over while rain
		 * hands over to dust stay rain coloured.
		 */
		int cr = 155 - (ion * 15) / 1024;
		int cg = 172 - (ion * 50) / 1024;
		int cb = 205;

		float const zpx = Weather_ZPix();

		if (snow != _WeatherParticlesSnow) {
			_WeatherParticlesSnow = snow;
			for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) _WeatherParticles[i].Live = false;
			for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) _WeatherSplashes[i].Active = false;
		}

		for (int i = 0; i < MAX_WEATHER_PARTICLES; i++) {
			WeatherParticle & p = _WeatherParticles[i];
			if (i >= active) {
				p.Live = false;
				continue;
			}

			/*
			 * Fall in world space until the surface (terrain level or roof) is met. Rain splashes
			 * and respawns at once; a snow flake lies on the surface for a moment, fading.
			 */
			if (!Weather_Advance_Particle(p, w, h, snow, dt, false)) {
				continue;		// The view scrolled away from it; respawn in view next frame.
			}

			float sx, ground_row;
			Weather_Project_Ground(p.X, p.Y, sx, ground_row);

			int const zdrop = Weather_Particle_Depth(ground_row, p.Roof, tactical_rect);
			float const fallen_px = (p.Z - p.Surface) * zpx;

			if (snow) {
				int const fx = static_cast<int>(sx + std::sin(p.Phase) * 3.0f);
				int const fy = static_cast<int>(ground_row - p.Z * zpx);
				int alpha = (p.Length == 1) ? 120 : 95;
				if (p.Settle > 0.0f) {
					alpha = static_cast<int>(static_cast<float>(alpha) * std::clamp(p.Settle / p.SettleLife, 0.0f, 1.0f));
				}
				CompositeDirty_Mark_Surface(&surface, Intersect(tactical_rect, Rect(tactical_rect.X + fx, tactical_rect.Y + fy + 1 - p.Length, p.Length, p.Length)));
				for (int dy = 1 - p.Length; dy <= 0; dy++) {
					for (int dx = 0; dx < p.Length; dx++) {
						int const px = fx + dx;
						int const py = fy + dy;
						if (!Weather_Visible(px, py) || !Weather_Depth_Pass(px, py, zdrop, tactical_rect)) continue;
						Weather_Blend_Pixel(base, stride, px, py, 242, 247, 255, alpha);
					}
				}
			} else {
				/*
				 * Head at the drop's projected position. The fixed slant (1 px across per 4 down)
				 * is laid out backwards from the landing point, so the drop meets the surface
				 * exactly where its world position says. Tail trails up and to the left.
				 */
				int const hx = static_cast<int>(sx - fallen_px * 0.25f);
				int const hy = static_cast<int>(ground_row - p.Z * zpx);
				CompositeDirty_Mark_Surface(&surface, Intersect(tactical_rect, Rect(tactical_rect.X + hx - p.Length / 4, tactical_rect.Y + hy - p.Length + 1, p.Length / 4 + 2, p.Length)));
				for (int step = 0; step < p.Length; step++) {
					int const ry = hy - step;
					int const rx = hx - step / 4;
					if (!Weather_Visible(rx, ry) || !Weather_Depth_Pass(rx, ry, zdrop, tactical_rect)) continue;
					int const alpha = 70 - (step * 35) / p.Length;
					Weather_Blend_Pixel(base, stride, rx, ry, cr, cg, cb, alpha);
				}
			}
		}

		/*
		 * Splashes: one pixel on impact, then a tiny 3 pixel crown, gone in about 160ms. They are
		 * anchored to their world impact point (ground or roof) and depth tested like the drops.
		 */
		for (int i = 0; i < MAX_WEATHER_SPLASHES; i++) {
			WeatherSplash & s = _WeatherSplashes[i];
			if (!s.Active) continue;
			s.Age += dt;
			if (s.Age >= WEATHER_SPLASH_LIFE || snow) {
				s.Active = false;
				continue;
			}
			float fsx, frow;
			Weather_Project_Ground(s.X, s.Y, fsx, frow);
			int const sx = static_cast<int>(fsx);
			int const sy = static_cast<int>(frow - s.Z * zpx);
			int const zs = Weather_Particle_Depth(frow, s.Roof, tactical_rect);
			CompositeDirty_Mark_Surface(&surface, Intersect(tactical_rect, Rect(tactical_rect.X + sx - 1, tactical_rect.Y + sy - 1, 3, 2)));
			if (s.Age < 0.06f) {
				if (Weather_Visible(sx, sy) && Weather_Depth_Pass(sx, sy, zs, tactical_rect)) Weather_Blend_Pixel(base, stride, sx, sy, 195, 208, 228, 75);
			} else {
				if (Weather_Visible(sx - 1, sy) && Weather_Depth_Pass(sx - 1, sy, zs, tactical_rect)) Weather_Blend_Pixel(base, stride, sx - 1, sy, 195, 208, 228, 50);
				if (Weather_Visible(sx + 1, sy) && Weather_Depth_Pass(sx + 1, sy, zs, tactical_rect)) Weather_Blend_Pixel(base, stride, sx + 1, sy, 195, 208, 228, 50);
				if (Weather_Visible(sx, sy - 1) && Weather_Depth_Pass(sx, sy - 1, zs, tactical_rect)) Weather_Blend_Pixel(base, stride, sx, sy - 1, 195, 208, 228, 42);
			}
		}
	}

	surface.Unlock();
}


/// <summary>
/// Pins the weather to a type, as a scenario [Weather] Type= would. WEATHER_NONE returns the
/// weather to clear skies; the day-night cycle is unaffected.
/// </summary>
void IonStormClass::Set_Weather(WeatherType type, int intensity)
{
	switch (type) {
		case WEATHER_RAIN: _WeatherOverride = WOVR_RAIN; break;
		case WEATHER_SNOW: _WeatherOverride = WOVR_SNOW; break;
		case WEATHER_TIBERIUM_SPORE: _WeatherOverride = WOVR_SPORES; break;
		case WEATHER_ION_STORM: _WeatherOverride = WOVR_ION; break;
		case WEATHER_DUST_STORM: _WeatherOverride = WOVR_DUST; break;
		case WEATHER_BLIZZARD: _WeatherOverride = WOVR_BLIZZARD; break;
		default: _WeatherOverride = WOVR_NONE; break;
	}
	_WeatherOverrideIntensity = std::clamp(intensity, 0, 100);
	_Systems.clear();
}


/// <summary>
/// Returns the current atmospheric weather condition the render path should draw.
/// </summary>
WeatherType IonStormClass::Get_Weather(void)
{
	return(CurrentWeather);
}


int IonStormClass::Sim_Env(void)
{
	return int(Atmo_Sim_Env());
}


int IonStormClass::Sim_Crowds_Mode(void)
{
	return _CrowdsOverride;
}


bool IonStormClass::Sim_Ion_Approaching(void)
{
	if (Scen == NULL || ScenarioInit || Scen->IsReadingScenario) {
		return false;
	}
	if (Is_Ion_Storm_Active() || Deferment > 0) {
		return true;
	}
	if (!Weather_Active()) {
		return false;
	}
	bool const snow = Weather_Is_Snow_Theater();
	if (_WeatherOverride == WOVR_ION) {
		return !Weather_Ion_Suppressed() && (Session.Type == GAME_NORMAL || Weather_Cycle_Ion_Is_Real(snow));
	}
	if (_WeatherOverride != WOVR_AUTO || !Weather_Cycle_Ion_Is_Real(snow)) {
		return false;
	}
	unsigned const seed = Weather_Seed();
	int const cur_frame = std::max(static_cast<int>(Frame), 0);
	int const probe = cur_frame + 45 * TICKS_PER_SECOND;
	bool const allow_ion = true;
	bool const new_cycle = (_WeatherCycleModel >= 1);
	int const biome = new_cycle ? static_cast<int>(Atmo_Sim_Env()) : (snow ? 0 : 2);
	bool const allow_random_start = new_cycle && (Session.Type != GAME_NORMAL && _WeatherOverride == WOVR_AUTO);
	int const theater_key = (snow ? 1 : 0)
		| (allow_ion ? 2 : 0)
		| (new_cycle ? (1 << 2) : 0)
		| (allow_random_start ? (1 << 3) : 0)
		| ((biome & 0x7) << 4)
		| ((_StartWeatherOverride & 0xF) << 8);

	// Pure stack-only evaluation (works cleanly on cold-start when _Systems is empty or stale,
	// never reads mutable presentation Weather_Ion_Level(), never mutates _Systems, ignores _BenchDayU).
	auto make_first = [&]() -> WeatherSystemRec {
		WeatherSystemRec first;
		first.Start = 0;
		if (new_cycle) {
			WeatherCycle::Initial_System(biome, allow_ion, allow_random_start, _StartWeatherOverride, seed,
				first.Type, first.Length, first.Intensity, TICKS_PER_MINUTE);
		} else {
			first.Type = WSYS_CLEAR;
			first.Length = 3 * TICKS_PER_MINUTE + static_cast<int>(Weather_Hash(seed, 0, 0x1E57u) % (2 * TICKS_PER_MINUTE));
			first.Intensity = 1024;
		}
		return first;
	};
	auto advance = [&](WeatherSystemRec const & prev, unsigned k) -> WeatherSystemRec {
		WeatherSystemRec next;
		next.Start = prev.Start + prev.Length;
		if (new_cycle) {
			int const band = WeatherCycle::Day_Band(Sim_Day_U_At(next.Start));
			next.Type = WeatherCycle::Next_System(prev.Type, biome, band, allow_ion, Weather_Hash(seed, k, 0xA11u));
			next.Length = WeatherCycle::System_Length_Ticks(next.Type, biome, Weather_Hash(seed, k, 0xB22u), TICKS_PER_MINUTE);
		} else {
			next.Type = Weather_Next_Type(prev.Type, Weather_Hash(seed, k, 0xA11u), snow, allow_ion);
			next.Length = Weather_Length(next.Type, Weather_Hash(seed, k, 0xB22u));
		}
		next.Intensity = 640 + static_cast<int>(Weather_Hash(seed, k, 0xC33u) % 385u);
		return next;
	};

	WeatherSystemRec prev_rec{};
	WeatherSystemRec cur_rec{};
	bool has_prev = false;
	unsigned next_k = 0u;
	bool have_cur = false;
	bool have_probe = false;
	bool ion_now = false;
	bool ion_probe = false;

	if (!_Systems.empty() && _SystemsSeed == seed && _SystemsTheater == theater_key) {
		for (size_t i = 0; i < _Systems.size(); ++i) {
			WeatherSystemRec const & s = _Systems[i];
			if (!have_cur && cur_frame >= s.Start && cur_frame < s.Start + s.Length) {
				have_cur = true;
				int tc = 0, tp = 0, ti = 0, td = 0;
				Weather_Type_Targets(Weather_Drawn_Type(s.Type, snow), s.Intensity, tc, tp, ti, td);
				int pi = ti;
				if (i > 0) {
					int pc = 0, pp = 0, pd = 0;
					Weather_Type_Targets(Weather_Drawn_Type(_Systems[i - 1].Type, snow), _Systems[i - 1].Intensity, pc, pp, pi, pd);
				}
				int const t = Weather_Smooth(((cur_frame - s.Start) * 1024) / WEATHER_RAMP_FRAMES);
				int const ion = pi + ((ti - pi) * t) / 1024;
				ion_now = (ion > 16 && !Weather_Regular_Storms()) || (s.Type == WSYS_ION);
			}
			if (!have_probe && probe >= s.Start && probe < s.Start + s.Length) {
				have_probe = true;
				ion_probe = (s.Type == WSYS_ION);
			}
		}
		if (have_cur && have_probe) {
			return ion_now || ion_probe;
		}
		cur_rec = _Systems.back();
		if (_Systems.size() >= 2) {
			prev_rec = _Systems[_Systems.size() - 2];
			has_prev = true;
		}
		next_k = static_cast<unsigned>(_Systems.size());
	} else {
		cur_rec = make_first();
		next_k = 1u;
	}

	for (int guard_steps = 0; guard_steps < 4096; ++guard_steps) {
		if (!have_cur && cur_frame >= cur_rec.Start && cur_frame < cur_rec.Start + cur_rec.Length) {
			have_cur = true;
			int tc = 0, tp = 0, ti = 0, td = 0;
			Weather_Type_Targets(Weather_Drawn_Type(cur_rec.Type, snow), cur_rec.Intensity, tc, tp, ti, td);
			int pi = ti;
			if (has_prev) {
				int pc = 0, pp = 0, pd = 0;
				Weather_Type_Targets(Weather_Drawn_Type(prev_rec.Type, snow), prev_rec.Intensity, pc, pp, pi, pd);
			}
			int const t = Weather_Smooth(((cur_frame - cur_rec.Start) * 1024) / WEATHER_RAMP_FRAMES);
			int const ion = pi + ((ti - pi) * t) / 1024;
			ion_now = (ion > 16 && !Weather_Regular_Storms()) || (cur_rec.Type == WSYS_ION);
		}
		if (!have_probe && probe >= cur_rec.Start && probe < cur_rec.Start + cur_rec.Length) {
			have_probe = true;
			ion_probe = (cur_rec.Type == WSYS_ION);
		}
		if (have_cur && have_probe) {
			break;
		}
		prev_rec = cur_rec;
		has_prev = true;
		cur_rec = advance(prev_rec, next_k++);
		if (cur_rec.Length <= 0) {
			break;
		}
	}
	return ion_now || ion_probe;
}


int IonStormClass::Render_Env(void)
{
	return int(Atmo_Env());
}


int IonStormClass::Render_Crowds_Mode(void)
{
	return _CrowdsOverride;
}


bool IonStormClass::Render_Ion_Approaching(void)
{
	return Sim_Ion_Approaching();
}
