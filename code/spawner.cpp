/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#include "always.h"

#include "spawner.h"
#include "viewdiag.h"
#include "benchplay.h"
#include "wildbench.h"
#include "menuprobe.h"
#include "soakinject.h"

#include "spawnerconfig.h"
#include "aiseat.h"

#include "_map.h"
#include "addon.h"
#include "savemgr.h"
#include "campaign.h"
#include "cell.h"
#include "ccfile.h"
#include "ccini.h"
#include "computerlevel.h"
#include "conquer.h"
#include "dbgprint.h"
#include "enviro.h"
#include "frameprof.h"
#include "globals.h"
#include "goptions.h"
#include "houstype.h"
#include "init.h"
#include "ipxmgr.h"
#include "wspudp.h"
#include "language/language.h"
#include "loaddlg.h"
#include "mapgen.h"
#include "mplayer.h"
#include "netshare.h"
#include "msgbox.h"
#include "rmgbench.h"
#include "rmgsymmetry.h"
#include "packetseal.h"
#include "previewfilm.h"
#include "rulesmatch.h"
#include "saveload.h"
#include "savever.h"
#include "scenario.h"
#include "session.h"
#include "sockethandover.h"
#include "gamemode.h"
#include "shellcncnet.h"
#include "keyhold.h"
#include "stimer.h"
#include "worlddom.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include <winsock.h>
#include <mmsystem.h>


static_assert(HOUSE_NAME_MAX == MPLAYER_NAME_MAX,
	"a seat is judged and ordered by the name the session carries");

/*
 * Only the first launch runs. A later call answers false, so the process exits rather than
 * falling into the menu.
 */
static bool SpawnRequested = false;
static bool SpawnConsumed = false;
static SpawnerConfigClass SpawnConfig;
static int SpawnLifeformsOverride = -1;

/*
 * Benchmark harness switches from SPAWN.INI [Benchmark]. They are kept out of the launch
 * contract because they change nothing a match depends on.
 */
static int BenchmarkFrames = 0;
static bool FrameChecksum = false;

/*
 * [Benchmark] AIMode= (every computer seat) and AIMode<N>= (seat MultiN of SPAWN.INI) are parsed
 * into SpawnConfig.SeatAIForce so they participate in Session_Identity_CRC().
 */
static std::vector<std::pair<NodeNameType const *, int>> SeatNodeForce;

/*
 * [Benchmark] Background=yes makes the process a background citizen for unattended tests: no focus,
 * capture, cursor or hotkey calls, real input ignored, no audio device opened. Off unless asked for.
 */
static bool BackgroundMode = false;
static bool AudioLogMode = false;
static volatile bool BackgroundQuit = false;
static int BackgroundWaitSeconds = 90;

// Never deleted at exit, where its thread could outlive what it uses.
static P2P::SocketHolderClass * LinkHolder = nullptr;

/*
 * [Benchmark] Phase1Opt=no runs the original render code paths instead of the Phase 1
 * byte-identical optimisations, so their frame checksums can be compared. Defined in tactical.cpp.
 */
extern bool Phase1_Optimisations;

/*
 * [Benchmark] Phase2Opt=no runs the original simulation code paths. Defined in logic.cpp.
 */
extern bool Phase2_Optimisations;


/*
 * Loopback-only check for [Soak] order injection so multi-process local soak tests keep working
 * while non-loopback multiplayer matches reject injected orders.
 */
static bool Spawner_Is_Loopback_Only(SpawnerConfigClass const & cfg)
{
	// A background test run may reach the other copies through a relay on this machine.
	if (cfg.TunnelPort != 0 && (!BackgroundMode || cfg.TunnelAddress != "127.0.0.1")) {
		return(false);
	}
	for (int index = 0; index < cfg.HumanCount && index < SpawnerConfigClass::SLOT_COUNT; index++) {
		if (index != cfg.LocalSlot && cfg.Slots[index].Address != "127.0.0.1") {
			return(false);
		}
	}
	return(true);
}


/// <summary>Frames to run before a benchmark launch exits, or 0 when it runs normally.</summary>
int Spawner_Benchmark_Frames(void)
{
	return(BenchmarkFrames);
}


/// <summary>Is this launch a background test run (SPAWN.INI [Benchmark] Background=yes)?</summary>
bool Spawner_Background(void)
{
	return(BackgroundMode);
}


/// <summary>Does this background test run record its sound file requests ([Benchmark] AudioLog=yes)?</summary>
bool Spawner_Audio_Log(void)
{
	return(AudioLogMode);
}


/// <summary>
/// Reads only [Benchmark] Background, early in startup, because the window and the audio device
/// are made long before the launch file is read in full. Does nothing unless a launch was requested.
/// </summary>
void Spawner_Read_Background(void)
{
	if (!SpawnRequested) {
		return;
	}
	CCFileClass file("SPAWN.INI");
	if (!file.Is_Available()) {
		return;
	}
	CCINIClass ini;
	ini.Load(file, false);
	BackgroundMode = ini.Get_Bool("Benchmark", "Background", false);
	AudioLogMode = BackgroundMode && ini.Get_Bool("Benchmark", "AudioLog", false);
	BackgroundWaitSeconds = std::max(5, ini.Get_Int("Benchmark", "BackgroundWaitSec", 90));
	if (BackgroundMode) {
		DebugString("[Spawner] Background mode: no focus, capture, cursor or audio device; input ignored\n");
	}
}


/// <summary>Asks a background run to leave: the loops that wait on something end and the game exits.</summary>
void Spawner_Background_Request_Quit(void)
{
	BackgroundQuit = true;
}


/// <summary>Has a background run been asked to leave?</summary>
bool Spawner_Background_Quit(void)
{
	return(BackgroundMode && BackgroundQuit);
}


/// <summary>
/// Has a wait that began at start_ms (GetTickCount) gone on too long for an unattended run?
/// Always false outside background mode.
/// </summary>
bool Spawner_Background_Wait_Expired(unsigned start_ms)
{
	return(BackgroundMode && (unsigned)(GetTickCount() - start_ms) > (unsigned)BackgroundWaitSeconds * 1000u);
}


/// <summary>Should each simulated frame's tactical image be checksummed into the log?</summary>
bool Spawner_Frame_Checksum(void)
{
	return(FrameChecksum);
}


/// <summary>The harness force of a computer seat's value (AISeat::FORCE_NONE, NEW or CLASSIC).</summary>
int Spawner_AI_Seat(NodeNameType const * seat)
{
	for (auto const & entry : SeatNodeForce) {
		if (entry.first == seat) {
			return(entry.second);
		}
	}
	return(AISeat::FORCE_NONE);
}


/// <summary>
/// The clock render-only effects run on: the wall clock in normal play, game time (Frame, in
/// milliseconds) in frame-checksum mode so a repeated match draws identical pixels.
/// </summary>
unsigned Spawner_Render_Clock_Ms(void)
{
	if (PreviewFilm::Running) {
		return(PreviewFilm::Ms());
	}
	if (FrameChecksum) {
		return(static_cast<unsigned>(Frame) * (1000u / TICKS_PER_SECOND));
	}
	return(static_cast<unsigned>(timeGetTime()));
}


/// <summary>
/// Frame-checksum mode: one game tick of easing the first time a Frame is drawn, none on a repeat draw.
/// </summary>
float Spawner_Render_Step_Dt(int * last_frame)
{
	if (*last_frame == Frame) {
		return(0.0f);
	}
	*last_frame = Frame;
	return(1.0f / static_cast<float>(TICKS_PER_SECOND));
}


/// <summary>
/// Refuses the launch, telling the player why and leaving the reason in the log.
/// </summary>
/// <param name="fault">A printf style description of the fault.</param>
/// <returns>false, so a caller can refuse and return in one statement.</returns>
static bool Spawner_Refuse(char const * fault, ...)
{
	char buffer[256];

	va_list args;
	va_start(args, fault);
	std::vsnprintf(buffer, sizeof(buffer), fault, args);
	va_end(args);

	DebugString("[Spawner] Refusing to launch: %s\n", buffer);

	// The box must not run a match that is gone or not agreed on.
	Session.Suspended++;
	WWMessageBox().Process(buffer, TXT_OK);
	Session.Suspended--;

	return(false);
}


// Bench only: builds one random map, reporting an access violation instead of ending the process.
static bool Spawner_RMG_Sweep_Build(bool & built)
{
	__try {
		built = Do_Random_Map(NULL, MapGen_Call_Back);
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		built = false;
		return(false);
	}
	return(true);
}


// [Benchmark] RMGMaps=yes: every map a sweep or a tour run builds is left beside the game.
static bool RMGBenchMaps = false;


static void Spawner_RMG_Write_Map(char const * kind, int number)
{
	if (RMGBenchMaps) {
		std::string const name = kind + std::to_string(number) + ".MAP";
		Write_Scenario_INI(name.c_str(), true);
	}
}


static unsigned Spawner_RMG_Sweep_Hash(unsigned value)
{
	value += 0x9E3779B9u;
	value = (value ^ (value >> 16)) * 0x85EBCA6Bu;
	value = (value ^ (value >> 13)) * 0xC2B2AE35u;
	return(value ^ (value >> 16));
}


/// <summary>
/// Bench only (SPAWN.INI [Benchmark] RMGSweep=first:count): builds the random maps of cases first to
/// first+count-1 without the screen. Case n draws every generator setting the skirmish panel offers
/// from a fixed hash of n, extremes included (a fifth of the cases play Sole Survivor, up to 16
/// starts); cases -1 and -2 are the settings of the two generator crashes of 2026-12-13, and cases
/// from 100000 on walk the extremes of players, map size, water, symmetry and cliffs. Each case
/// logs a "[RMGSWEEP] begin" line with its settings before the build and an "[RMGSWEEP] end" line
/// after it, so a case that hangs or ends the process is the one with no end line. A built case
/// then logs its vein cells and its checksum with the vein frames masked (RMG_Log_Vein_Cells).
/// </summary>
static void Spawner_RMG_Sweep(int first, int count)
{
	static int const _water[] = {0, 10, 21, 30, 45, 62, 80, 100};
	static int const _slider[] = {0, 1, 25, 50, 75, 99, 100};
	int const mode_before = Session.Options.GameMode;
	int sole_mode = -1;
	for (int mode = 0; mode < GameModes::Count(); mode++) {
		if (GameModes::At(mode).SoleSurvivor) {
			sole_mode = mode;
			break;
		}
	}

	for (int n = first; n < first + count; n++) {
		MapSeedClass & data = RandomMapGen.SeedData;
		bool sole = false;
		if (n == -1) {
			// 22:08:32, mapgen.cpp:7322.
			data.Biome = 1; data.Hills = 75; data.Time = 2; data.WaterAmount = 62; data.NumPlayers = 4;
			data.Tiberium = 98; data.TiberiumLayout = 90; data.Vegetation = 88; data.Cities = 34;
			data.Width = 3; data.Height = 0; data.Accessibility = 71; data.Cliffs = 46; data.Seed = 1338;
			data.TiberiumWildlife = 0; data.VeinholeMonsters = 0; data.TechStructures = 3; data.Symmetry = 2;
			data.UseTechStructures = true; data.UseIonStorms = false; data.UseBlueTiberium = true; data.UseTransitions = false;
		} else if (n == -2) {
			// 22:06:35, mapgen.cpp:7297.
			data.Biome = 2; data.Hills = 69; data.Time = 1; data.WaterAmount = 100; data.NumPlayers = 2;
			data.Tiberium = 1; data.TiberiumLayout = 100; data.Vegetation = 59; data.Cities = 41;
			data.Width = 3; data.Height = 0; data.Accessibility = 100; data.Cliffs = 84; data.Seed = 62639;
			data.TiberiumWildlife = 30; data.VeinholeMonsters = 0; data.TechStructures = 4; data.Symmetry = 1;
			data.UseTechStructures = true; data.UseIonStorms = true; data.UseBlueTiberium = true; data.UseTransitions = false;
		} else if (n >= 100000) {
			// Extremes: 2, 8 or 16 (Sole Survivor) starts x smallest or largest map x no or most water x each symmetry x no or most cliffs, 72 per seed.
			int const combo = (n - 100000) % 72;
			static int const _players[] = {2, 8, 16};
			sole = combo % 3 == 2 && sole_mode >= 0;
			data.NumPlayers = _players[combo % 3];
			data.Width = data.Height = ((combo / 3) % 2) * 3;
			data.WaterAmount = ((combo / 6) % 2) * 100;
			data.Symmetry = (combo / 12) % 3;
			data.Cliffs = ((combo / 36) % 2) * 100;
			data.Seed = (int)(Spawner_RMG_Sweep_Hash((unsigned)((n - 100000) / 72)) % 65536);
			data.Biome = BIOME_TEMPERATE;
			data.Hills = data.Accessibility = data.Tiberium = data.TiberiumLayout = data.Vegetation = data.Cities = 50;
			data.Time = TIME_OF_DAY_AFTERNOON;
			data.TiberiumWildlife = 0; data.VeinholeMonsters = 0; data.TechStructures = 4;
			data.UseTechStructures = true; data.UseIonStorms = false; data.UseBlueTiberium = true; data.UseTransitions = true;
		} else {
			unsigned h = Spawner_RMG_Sweep_Hash((unsigned)n);
			auto next = [&h](unsigned range) { h = Spawner_RMG_Sweep_Hash(h); return((int)(h % range)); };
			sole = sole_mode >= 0 && next(5) == 0;
			data.Biome = n % BIOME_COUNT;
			data.Seed = next(65536);
			data.NumPlayers = sole ? 2 + next(15) : 2 + next(7);
			data.Width = next(4);
			data.Height = next(4);
			data.WaterAmount = _water[next(ARRAY_SIZE(_water))];
			data.Cliffs = _slider[next(ARRAY_SIZE(_slider))];
			data.Hills = _slider[next(ARRAY_SIZE(_slider))];
			data.Accessibility = _slider[next(ARRAY_SIZE(_slider))];
			data.Tiberium = std::max(1, _slider[next(ARRAY_SIZE(_slider))]);
			data.TiberiumLayout = _slider[next(ARRAY_SIZE(_slider))];
			data.Vegetation = _slider[next(ARRAY_SIZE(_slider))];
			data.Cities = _slider[next(ARRAY_SIZE(_slider))];
			data.Time = next(TIME_OF_DAY_COUNT);
			data.Symmetry = next(3);
			data.TiberiumWildlife = _slider[next(ARRAY_SIZE(_slider))];
			data.VeinholeMonsters = next(6);
			data.TechStructures = 1 + next(8);
			data.UseTechStructures = next(2) != 0;
			data.UseIonStorms = next(2) != 0;
			data.UseBlueTiberium = next(2) != 0;
			data.UseTransitions = next(2) != 0;
		}
		Session.Options.GameMode = sole ? sole_mode : mode_before;
		data.Fixup_Settings();

		DebugString("[RMGSWEEP] begin n=%d seed=%d biome=%d size=%d,%d players=%d sole=%d water=%d cliffs=%d hills=%d access=%d tib=%d layout=%d veg=%d cities=%d time=%d sym=%d wild=%d veinmon=%d tech=%d/%d ion=%d blue=%d trans=%d\n",
			n, data.Seed, data.Biome, data.Width, data.Height, data.NumPlayers, sole ? 1 : 0, data.WaterAmount, data.Cliffs, data.Hills,
			data.Accessibility, data.Tiberium, data.TiberiumLayout, data.Vegetation, data.Cities, data.Time, data.Symmetry,
			data.TiberiumWildlife, data.VeinholeMonsters, data.UseTechStructures ? 1 : 0, data.TechStructures,
			data.UseIonStorms ? 1 : 0, data.UseBlueTiberium ? 1 : 0, data.UseTransitions ? 1 : 0);

		int const scenario_init = ScenarioInit;
		RMGBenchNoCache = true;
		RMGQuietProgress = true;
		RMGProgressPercent = 0;
		unsigned const began = Spawner_Render_Clock_Ms();
		bool built = false;
		bool const survived = Spawner_RMG_Sweep_Build(built);
		unsigned const took = Spawner_Render_Clock_Ms() - began;
		RMGQuietProgress = false;
		RMGBenchNoCache = false;
		if (!survived) {
			ScenarioInit = scenario_init;
			RandomMapGen.Cleanup();
		}

		unsigned long long const checksum = built ? RMG_Map_Checksum() : 0ull;
		DebugString("[RMGSWEEP] end n=%d result=%s starts=%d/%d joined=%d holes=%d ms=%u map=%016llX\n",
			n, !survived ? "crashed" : (built ? "built" : "failed"), RandomMapGen.StartsPlaced, data.Start_Count(), built ? RMG_Joined_Starts() : 0, RMGHoleCount.Left, took, checksum);
		if (built) {
			Spawner_RMG_Write_Map("RMGSWEEP", n);
			RMG_Log_Vein_Cells(n);
		}
	}
	Session.Options.GameMode = mode_before;
	DebugString("[RMGSWEEP] done first=%d count=%d\n", first, count);
}


/// <summary>
/// Bench only (SPAWN.INI [Benchmark] RMGBench): builds the random maps listed, as the skirmish
/// screen's generator does, and logs one "[RMGBENCH]" line for each with its build time and a
/// checksum of the map (RMG_Map_Checksum); the launch then ends without a match, or goes on to
/// the match of the file with RMGBenchPlay=yes. Entries are
/// separated by '/', at most 20: seed:biome:width:height:players[:flags]. Flag 'c' lets the entry
/// be served from the rmcache (to time a hit), flag 'f' forgets what the generator kept from the
/// map before, so the entry is built from a fresh start, flag 's' builds it with Sole Survivor as
/// the game mode (whose player limit is up to 16), flag 'm' writes it to RMGBench<n>.map, flag 'g' builds it a second time
/// and logs whether a match would take the two for one map, before and after the height of one cell is changed. Flag 'u'
/// sets Cities to 80 and 'z' to 0, 'w' sets Water to 90, as a map by the sea needs, and 'q' asks for four equal quarters. The
/// other settings are fixed middling values, as a player might leave them. "joined" counts the starts ground units can reach
/// from the first one on the finished map.
/// RMGBenchWDT=all builds every tour territory once from its fixed seed and settings, as the tour
/// deploys it (WDT_Bench_Territory), and logs one "[RMGBENCH] wdt=" line for each with whether
/// every start fitted; RMGBenchWDT=f:3,41 builds the territories listed with the fallback seeds.
/// Entries may also be ranges (90-119), theatre tokens or codes (Arctic, OC), or "new" for every
/// theatre after the first three (WDT_Parse_Bench_List).
/// RMGMaps=yes leaves every map of a sweep or a tour run beside the game (RMGSWEEP<n>.MAP, RMGWDT<n>.MAP).
/// </summary>
/// <returns>bool; Was a bench run that ends the launch?</returns>
static bool Spawner_RMG_Bench(CCINIClass const & ini)
{
	RMGBenchMaps = ini.Get_Bool("Benchmark", "RMGMaps", false);
	std::string const wdt = ini.Get_String("Benchmark", "RMGBenchWDT");
	if (!wdt.empty()) {
		std::vector<int> territories;
		bool const fallback = WDT_Parse_Bench_List(wdt, territories);
		int failed = 0;
		for (int territory : territories) {
			RMGBenchNoCache = true;
			RMGQuietProgress = true;
			RMGProgressPercent = 0;
			unsigned const began = Spawner_Render_Clock_Ms();
			WDTBenchResult const result = WDT_Bench_Territory(territory, fallback);
			unsigned const took = Spawner_Render_Clock_Ms() - began;
			RMGQuietProgress = false;
			RMGBenchNoCache = false;
			if (result.Seed != 0 && !result.Built) failed++;
			RMGHutAudit const huts = result.Built ? RMG_Audit_Bridge_Huts(false) : RMGHutAudit{};
			DebugString("[RMGBENCH] wdt=%d seed=%d used=%d biome=%d size=%d,%d players=%d built=%d starts=%d huts=%d linked=%d unlinked=%d holes=%d ms=%u map=%016llX\n",
				territory, result.Seed, result.Used, result.Biome, result.Width, result.Height, result.Players,
				result.Built ? 1 : 0, RandomMapGen.StartsPlaced, huts.Huts, huts.Linked, huts.Unlinked, RMGHoleCount.Left, took, result.Checksum);
			if (result.Built) {
				Spawner_RMG_Write_Map("RMGWDT", territory);
			}
		}
		DebugString("[RMGBENCH] done wdt=%d failed=%d fallback=%d\n", (int)territories.size(), failed, fallback ? 1 : 0);
		return(true);
	}

	char text[512] = {};
	ini.Get_String("Benchmark", "RMGSweep", "", text, sizeof(text));
	if (text[0] != '\0') {
		int first = 0;
		int count = 0;
		if (sscanf_s(text, "%d:%d", &first, &count) == 2) {
			Spawner_RMG_Sweep(first, count);
		}
		return(true);
	}

	ini.Get_String("Benchmark", "RMGBench", "", text, sizeof(text));
	if (text[0] == '\0') {
		return(false);
	}

	std::string const scenario = Scen->ScenarioName;
	int count = 0;
	char * next = nullptr;
	for (char * entry = strtok_s(text, "/", &next); entry != nullptr && count < 20; entry = strtok_s(nullptr, "/", &next), count++) {
		int seed = 0;
		int biome = 0;
		int width = 1;
		int height = 1;
		int players = 2;
		char flags[8] = {};
		if (sscanf_s(entry, "%d:%d:%d:%d:%d:%7s", &seed, &biome, &width, &height, &players, flags, (unsigned)sizeof(flags)) < 5) {
			DebugString("[RMGBENCH] n=%d unreadable entry '%s'\n", count, entry);
			continue;
		}

		// Flag 's': the first mode that starts the players on open ground, for this entry only.
		int const mode_before = Session.Options.GameMode;
		if (strchr(flags, 's') != nullptr) {
			for (int mode = 0; mode < GameModes::Count(); mode++) {
				if (GameModes::At(mode).SoleSurvivor) {
					Session.Options.GameMode = mode;
					break;
				}
			}
		}

		MapSeedClass & data = RandomMapGen.SeedData;
		data.Seed = seed;
		data.Biome = biome;
		data.Width = width;
		data.Height = height;
		data.NumPlayers = players;
		data.Symmetry = MapSeedClass::Default_Symmetry_For_Players(players);
		if (strchr(flags, 'q') != nullptr) {
			data.Symmetry = (int)RMGSymmetry::Mode::FourWay;
		}
		data.Hills = 50;
		data.Cliffs = 40;
		data.WaterAmount = (strchr(flags, 'w') != nullptr) ? 90 : 30;
		data.Tiberium = 50;
		data.TiberiumLayout = 50;
		data.Vegetation = 50;
		data.Cities = (strchr(flags, 'u') != nullptr) ? 80 : (strchr(flags, 'z') != nullptr) ? 0 : 30;
		data.Accessibility = 50;
		data.Time = TIME_OF_DAY_AFTERNOON;
		data.Fixup_Settings();

		if (strchr(flags, 'f') != nullptr) {
			RandomMapGen.Forget_Kept_Map();
		}
		RMGBenchNoCache = strchr(flags, 'c') == nullptr;
		RMGQuietProgress = true;
		RMGProgressPercent = 0;
		FrameProf::Cycles_To_Ms(0);
		unsigned long long const cpu_began = FrameProf::Thread_Cycles();
		unsigned const began = Spawner_Render_Clock_Ms();
		bool const built = Do_Random_Map(NULL, MapGen_Call_Back);
		unsigned const took = Spawner_Render_Clock_Ms() - began;
		double const cpu_took = FrameProf::Cycles_To_Ms(FrameProf::Thread_Cycles() - cpu_began);
		RMGQuietProgress = false;
		RMGBenchNoCache = false;

		unsigned long long const checksum = (!built || RMGCacheHit) ? 0ull : RMG_Map_Checksum();
		RMGHutAudit const huts = (!built || RMGCacheHit) ? RMGHutAudit{} : RMG_Audit_Bridge_Huts(strchr(flags, 'h') != nullptr);
		DebugString("[RMGBENCH] n=%d seed=%d biome=%d size=%d,%d players=%d set=%d starts=%d joined=%d mode=%s flags=%s built=%d hit=%d huts=%d linked=%d unlinked=%d rt=%d holes=%d ms=%u map=%016llX cpu=%.0f\n",
			count, seed, biome, width, height, players, data.NumPlayers, RMGCacheHit ? data.Start_Count() : RandomMapGen.StartsPlaced,
			(built && !RMGCacheHit) ? RMG_Joined_Starts() : 0,
			GameModes::Active().ID, flags, built ? 1 : 0, RMGCacheHit ? 1 : 0,
			huts.Huts, huts.Linked, huts.Unlinked, huts.RoundTripOk, RMGCacheHit ? -1 : RMGHoleCount.Left, took, checksum, cpu_took);
		if (built && !RMGCacheHit && strchr(flags, 'm') != nullptr) {
			std::string const name = "RMGBench" + std::to_string(count) + ".map";
			Write_Scenario_INI(name.c_str(), true);
		}
		if (built && !RMGCacheHit && strchr(flags, 'g') != nullptr) {
			unsigned long long const ground = RMG_Ground_Checksum();
			unsigned const host = RulesMatch::Map_Identity(ScenarioMapDigest, ground);
			RMGBenchNoCache = true;
			bool const again = Do_Random_Map(NULL, MapGen_Call_Back);
			RMGBenchNoCache = false;
			unsigned const guest = RulesMatch::Map_Identity(ScenarioMapDigest, RMG_Ground_Checksum());
			Cell const cell = Scen->Get_Waypoint_Cell(WAYPOINT(0));
			Map[cell].Height++;
			unsigned const changed = RulesMatch::Map_Identity(ScenarioMapDigest, RMG_Ground_Checksum());
			Map[cell].Height--;
			DebugString("[RMGBENCH] ground n=%d again=%d ground=%016llX host=%08X guest=%08X %s, cell %d,%d one level up: guest=%08X %s\n",
				count, again ? 1 : 0, ground, host, guest, host == guest ? "accepted" : "refused",
				cell.X, cell.Y, changed, host == changed ? "accepted" : "refused");
		}
		Session.Options.GameMode = mode_before;
	}
	Benchplay_Log_Memory("rmgbench");
	DebugString("[RMGBENCH] done entries=%d\n", count);
	if (ini.Get_Bool("Benchmark", "RMGBenchPlay", false)) {
		// The match asked for follows, as one follows the previews of the skirmish screen.
		Scen->Set_Scenario_Name(scenario.c_str());
		return(false);
	}
	return(true);
}


/// <summary>
/// Converts a seat's alliance list into the bit mask a node carries.
/// </summary>
/// <returns>One bit set per seat this one is allied with.</returns>
static unsigned Spawner_Allies_Mask(SpawnerConfigClass::SlotType const & seat)
{
	unsigned mask = 0;

	for (int ally : seat.Alliances) {
		if (ally >= 0 && ally < SpawnerConfigClass::SLOT_COUNT) {
			mask |= 1u << ally;
		}
	}

	return(mask);
}


/// <summary>
/// The difficulty a seat is played at, logged when it differs from the one asked for.
/// </summary>
/// <returns>The difficulty to play the seat at, or -1 for the session default.</returns>
static int Spawner_Seat_Handicap(int index, int asked)
{
	int played = SpawnerConfigClass::Playable_Handicap(asked);

	if (played != asked) {
		DebugString("[Spawner] Seat %d asked for difficulty %d and is played at %d.\n",
			index + 1, asked, played);
	}

	return(played);
}


/// <summary>
/// Tells the session who is playing at this machine.
/// </summary>
static void Spawner_Seat_Local(void)
{
	SpawnerConfigClass::SlotType const & local = SpawnConfig.Slots[SpawnConfig.LocalSlot];

	std::snprintf(Session.Handle, sizeof(Session.Handle), "%s",
		local.Name.empty() ? "Player" : local.Name.c_str());
	Session.House = local.Country;
	Session.ColorIdx = local.Color;
	Session.PrefColor = Session.ColorIdx;
}


/// <summary>
/// Adds one human seat to the list the houses are created from.
/// </summary>
static void Spawner_Seat_Human(int index)
{
	SpawnerConfigClass::SlotType const & seat = SpawnConfig.Slots[index];

	NodeNameType * node = new NodeNameType;
	std::snprintf(node->Name, sizeof(node->Name), "%s",
		seat.Name.empty() ? "Player" : seat.Name.c_str());
	node->Player.House = seat.Country;
	node->Player.Color = seat.Color;
	node->Player.ProcessTime = -1;
	node->Player.SpawnChoice = seat.StartingPosition;
	node->Player.AlliesMask = Spawner_Allies_Mask(seat);
	node->Player.IsObserver = seat.IsSpectator;

	// Through a tunnel a machine is addressed by its tunnel number, written where the port goes.
	if (SpawnConfig.TunnelPort != 0 && SpawnConfig.TunnelVersion == 3) {
		node->Address.Set_Address(seat.TunnelId3, htons(TUNNEL_V3_PEER_PORT));
	} else if (SpawnConfig.TunnelPort != 0) {
		node->Address.Set_Address(0, htons((unsigned short)seat.Port));
	} else if (seat.Port > 0) {
		node->Address.Set_Address(inet_addr(seat.Address.c_str()), htons((unsigned short)seat.Port));
	}

	Session.Players.Add(node);
}


/// <summary>
/// Adds the human seats, this machine's first, because the game takes the first entry to be
/// the local player.
/// </summary>
static void Spawner_Seat_Humans(void)
{
	Spawner_Seat_Human(SpawnConfig.LocalSlot);

	for (int index = 0; index < SpawnConfig.HumanCount; index++) {
		if (index != SpawnConfig.LocalSlot) {
			Spawner_Seat_Human(index);
		}
	}

	Session.NumPlayers = SpawnConfig.HumanCount;
}


/// <summary>
/// Adds the computer seats the client named to the list the houses are created from.
/// </summary>
static void Spawner_Seat_Computers(void)
{
	// Handicap 0 is the rules' easy table, which makes the hardest opponent.
	static char const * const _ai_names[DIFF_COUNT] = { "Hard AI", "Medium AI", "Easy AI" };

	for (int index = SpawnConfig.HumanCount; index < SpawnerConfigClass::SLOT_COUNT; index++) {
		SpawnerConfigClass::SlotType const & seat = SpawnConfig.Slots[index];
		if (seat.Occupancy != SpawnerConfigClass::OccupancyType::Computer) {
			continue;
		}

		NodeNameType * node = new NodeNameType;
		node->Player.House = seat.Country;
		node->Player.Color = seat.Color;
		node->Player.Handicap = Spawner_Seat_Handicap(index, seat.Handicap);
		node->Player.Personality = seat.Personality;
		node->Player.SpawnChoice = seat.StartingPosition;
		node->Player.AlliesMask = Spawner_Allies_Mask(seat);
		SeatNodeForce.emplace_back(node, SpawnConfig.SeatAIForce[index]);

		// Session difficulty is numbered the opposite way round from a seat's handicap.
		if (SpawnConfig.AINamesByDifficulty) {
			int played = node->Player.Handicap >= 0
				? node->Player.Handicap
				: (int)Computer_Handicap(SpawnConfig.AIDifficulty);
			std::snprintf(node->Name, sizeof(node->Name), "%s",
				_ai_names[std::clamp(played, 0, DIFF_COUNT - 1)]);
		}

		Session.Computers.Add(node);
	}
}


/// <summary>
/// Copies the launch file's match options into the session and the game options.
/// </summary>
static void Spawner_Bind_Options(void)
{
	Session.Options.Bases = SpawnConfig.Bases;
	Session.Options.Credits = SpawnConfig.Credits;
	Session.Options.BridgeDestruction = SpawnConfig.BridgeDestroy;
	Session.Options.Goodies = SpawnConfig.Crates;
	Session.Options.ShortGame = SpawnConfig.ShortGame;
	Session.Options.GameSpeed = SpawnConfig.GameSpeed;
	Session.Options.CrapEngineers = SpawnConfig.MultiEngineer;
	Session.Options.UnitCount = SpawnConfig.UnitCount;
	Session.Options.AIPlayers = SpawnConfig.AIPlayers;
	Session.Options.AIDifficulty = (DiffType)SpawnConfig.AIDifficulty;
	Session.Options.AIStyle = SpawnConfig.AIStyle;

	// Every machine maps the same file alike, so a client asking for Classic or CnCNet still gets one match, on Definitive.
	int const asked = Rulesets::Find(SpawnConfig.Ruleset.c_str());
	if (asked >= 0 && !Rulesets::Offered(asked)) {
		DebugString("[Spawner] SPAWN.INI asks for the %s rules, which are no longer played; the match is played on Definitive.\n", Rulesets::Name(asked));
	}
	Session.Options.Ruleset = RULESET_DEFINITIVE;

	// A mode name this build does not know plays as the default, as it would in the official client.
	Session.Options.GameMode = std::max(0, GameModes::Find(SpawnConfig.GameMode.c_str()));
	Session.Options.TimeLimit = SpawnConfig.TimeLimit;
	Session.Options.HordeSetup = SpawnConfig.HordeSetup;
	Session.Options.AlliesAllowed = SpawnConfig.AlliesAllowed;
	Session.Options.FogOfWar = SpawnConfig.FogOfWar;
	Session.Options.Shroud = SpawnConfig.Shroud;
	Session.Options.Weather = SpawnConfig.Weather;
	Session.Options.IonStorms = SpawnConfig.IonStorms;
	Session.Options.SupportPowers = SpawnConfig.SupportPowers;
	Session.Options.MultipleQueues = SpawnConfig.MultipleQueues;
	Session.Options.FriendlyFire = SpawnConfig.FriendlyFire;
	Session.Options.SharedCredits = SpawnConfig.SharedCredits;
	Session.Options.BuildOffAlly = SpawnConfig.BuildOffAlly;
	Session.Options.AmbientTrains = SpawnConfig.AmbientTrains;
	Session.Options.UrbanCivilians = SpawnConfig.UrbanCivilians;
	// SPAWN.INI has no key for it, and a value left by a skirmish or an older save would fail the match hash.
	Session.Options.ShrinkingZone = true;
	Session.Options.MCVRedeploy = SpawnConfig.MCVRedeploy;
	Session.Options.CoachMode = SpawnConfig.CoachMode;

	// The file names what a departing player does; the session names what becomes of the seat.
	Session.Options.AITakeover = !SpawnConfig.AutoSurrender;

	Session.Options.HarvTruce = SpawnConfig.HarvesterTruce;
	if (Session.Type == GAME_SKIRMISH) {
		Scenario_Set_Lifeforms_Override(SpawnLifeformsOverride);
		if (SpawnLifeformsOverride >= 0) {
			bool const life_on = (SpawnLifeformsOverride > 0);
			Special.IsVisceroid = life_on;
			if (Scen != NULL) {
				Scen->Special.IsVisceroid = life_on;
			}
			RandomMapGen.SeedData.TiberiumWildlife = life_on
				? std::max(RandomMapGen.SeedData.TiberiumWildlife, 30)
				: 0;
		}
	} else {
		Scenario_Set_Lifeforms_Override(-1);
	}

	// These live outside the session's option block.
	Options.GameSpeed = SpawnConfig.GameSpeed;
	BuildLevel = SpawnConfig.TechLevel;
	Session.PlayMovies = SpawnConfig.PlayMoviesInMultiplayer;
	Session.ConnTimeout = SpawnConfig.ConnTimeout;
	Session.ReconnectTimeout = SpawnConfig.ReconnectTimeout;

	// Init_Random uses this for a game played alone, and draws its own seed when it is zero.
	CustomSeed = SpawnConfig.Seed;

	/*
	 * Read, not honored. Every field the reader carries is bound here or in the functions around
	 * this one, consulted when a launch is refused, or listed here, so a new field forces a decision.
	 *
	 *   MapName                       - shown while loading; bound with the scenario below.
	 *   IsCampaign, LoadSaveGame,
	 *   SaveGameName                  - read to decide the kind of launch and name the save.
	 *   Tournament, WriteStatistics   - naming a match and reporting how it went.
	 *   AttackNeutralUnits,
	 *   ScrapMetal                    - options the game has no setting of its own for yet.
	 *   QuickMatch                    - what a player is shown around the match.
	 *
	 * Spawner_Bind_Presentation binds SkipScoreScreen, CustomLoadScreen, CustomLoadScreenX,
	 * CustomLoadScreenY and DifficultyName. The network takes GameID when it opens.
	 */
}


/// <summary>
/// Hands the session what a launch file asks a player be shown, so that the scenario and the
/// score screen need know nothing of launch files.
/// </summary>
static void Spawner_Bind_Presentation(void)
{
	Session.SkipScoreScreen = SpawnConfig.SkipScoreScreen;
	std::snprintf(Session.LoadScreen, sizeof(Session.LoadScreen), "%s", SpawnConfig.CustomLoadScreen.c_str());
	Session.LoadScreenX = SpawnConfig.CustomLoadScreenX;
	Session.LoadScreenY = SpawnConfig.CustomLoadScreenY;
	std::snprintf(Session.DifficultyName, sizeof(Session.DifficultyName), "%s", SpawnConfig.DifficultyName.c_str());
}


/// <summary>
/// Hands the game the automatic-save schedule and ring positions the launch file names. A
/// resumed save overrides the positions when it loads.
/// </summary>
static void Spawner_Bind_Autosave(void)
{
	SaveManager.Autosave.Set_Interval(SpawnConfig.AutoSaveInterval);
	SaveManager.Autosave.Seed_Slots(SpawnConfig.NextCampaignAutoSave, SpawnConfig.NextSkirmishAutoSave);
}


/// <summary>
/// Names the host the launch file gives: this machine, or the seat with the host's name. A file
/// without that name leaves it to the host's announcement once the connections exist, and the
/// lowest seat stands in until then.
/// </summary>
static void Spawner_Bind_Master(void)
{
	if (SpawnConfig.IsHost && Session.Players.Count() > 0) {
		Session.Adopt_Master(Session.Players[0]->Player.ID, Session.Players[0]->Name);
		return;
	}

	// A host left from an earlier match does not count. The seats get their houses later, so only the name is set here.
	Session.Adopt_Master(-1, "");
	if (SpawnConfig.HostName.empty()) {
		return;
	}
	for (int index = 0; index < Session.Players.Count(); index++) {
		if (_stricmp(Session.Players[index]->Name, SpawnConfig.HostName.c_str()) == 0) {
			Session.Adopt_Master(-1, Session.Players[index]->Name);
			return;
		}
	}
	DebugString("[Spawner] SPAWN.INI names %s as the host, and no seat has that name\n", SpawnConfig.HostName.c_str());
}


/// <summary>
/// Sends the host announcement when this machine's launch file made it the host: once the
/// connections exist, and again after an in-place load.
/// </summary>
void Spawner_Announce_Master(void)
{
	// Loading is over, and the match does not use the link yet.
	if (LinkHolder != nullptr) {
		LinkHolder->Close();
		DebugString("[Spawner] Link closed after loading; %u datagrams received\n", LinkHolder->Received());
		delete LinkHolder;
		LinkHolder = nullptr;
	}

	if (Spawner_Is_Active() && SpawnConfig.IsHost && Session.Type == GAME_INTERNET) {
		Session.Announce_Master();
	}
}


/// <summary>
/// Names the scenario the session plays, in place of the menu's map list.
/// </summary>
static void Spawner_Bind_Scenario(void)
{
	std::snprintf(Scen->ScenarioName, sizeof(Scen->ScenarioName), "%s", SpawnConfig.ScenarioName.c_str());
	std::snprintf(Session.ScenarioFileName, sizeof(Session.ScenarioFileName), "%s", SpawnConfig.ScenarioName.c_str());
	std::snprintf(Session.Options.ScenarioDescription, sizeof(Session.Options.ScenarioDescription),
		"%s", SpawnConfig.MapName.c_str());

	Session.Options.ScenarioIndex = -1;
	Session.ScenarioFileLength = CCFileClass(Scen->ScenarioName).Size();
	Session.ScenarioIsOfficial = false;
	Session.ScenarioDigest[0] = '\0';
}


/// <summary>
/// Opens the network a match against other machines is played over, through the tunnel the
/// file names or straight to the address each seat carries.
/// </summary>
/// <returns>bool; Is the network ready to carry the match?</returns>
static bool Spawner_Wire_Network(void)
{
	if (SpawnConfig.TunnelPort != 0 && SpawnConfig.TunnelVersion == 3) {
		Ipx.Configure_Tunnel_V3(SpawnConfig.TunnelId3,
			inet_addr(SpawnConfig.TunnelAddress.c_str()), htons((unsigned short)SpawnConfig.TunnelPort), (unsigned)SpawnConfig.GameID);
	} else if (SpawnConfig.TunnelPort != 0) {
		Ipx.Configure_Tunnel(htons((unsigned short)SpawnConfig.TunnelId),
			inet_addr(SpawnConfig.TunnelAddress.c_str()), htons((unsigned short)SpawnConfig.TunnelPort));
	} else {
		Ipx.Configure_Direct_Peers((unsigned short)SpawnConfig.ListenPort, (unsigned)SpawnConfig.GameID);
	}

	// The local seat is first, so every seat after it is another machine.
	for (int index = 1; index < Session.Players.Count(); index++) {
		Ipx.Add_Peer(Session.Players[index]->Address);
	}

	if (!Ipx.Init()) {
		return(Spawner_Refuse("The network could not be opened."));
	}

	// Loading-screen progress goes out before the in-game timing is set, and the manager's
	// default 33 ms retry floods a slow link.
	Ipx.Set_Timing(TIMER_SECOND, (unsigned int)-1, 10 * TIMER_SECOND);

	return(true);
}


/// <summary>
/// Resumes the saved game a launch file names. The save carries the game and its houses,
/// while a match against other machines takes its seats and their addresses from the file.
/// </summary>
/// <param name="gameloaded">Set when the save loads, so the caller starts no scenario.</param>
/// <returns>bool; Is the saved game running?</returns>
static bool Spawner_Resume(bool & gameloaded)
{
	if (SpawnConfig.SaveGameName.empty()) {
		return(Spawner_Refuse("The file asks to resume a saved game without naming one."));
	}

	SaveVersionInfo info;
	if (!Get_Savefile_Info(SpawnConfig.SaveGameName.c_str(), &info)) {
		return(Spawner_Refuse("The saved game %s is missing or unreadable.", SpawnConfig.SaveGameName.c_str()));
	}

	if (info.Get_Internal_Version() != ExpectedGameVersion) {
		return(Spawner_Refuse("The saved game was made by another version of the game."));
	}

	// A client never arranges a local network game, so no launch file describes one.
	GameType type = (GameType)info.Get_Game_Type();
	if (type == GAME_IPX) {
		return(Spawner_Refuse("Resuming a game arranged over the local network is not supported."));
	}

	/*
	 * The file seats the same people again, so the network opens before the load and the queue
	 * synchronizes at the resumed frame.
	 */
	if (type == GAME_INTERNET) {
		std::string fault;
		if (!SpawnConfig.Is_Playable(HouseTypes.Count(), MAX_MPLAYER_COLORS, fault)) {
			return(Spawner_Refuse("%s", fault.c_str()));
		}

		Clear_Vector(&Session.Players);
		Clear_Vector(&Session.Computers);

		Spawner_Seat_Local();
		Spawner_Seat_Humans();
		Spawner_Bind_Master();

		if (!Spawner_Wire_Network()) {
			return(false);
		}

		Session.LoadGame = true;
	}

	if (!LoadOptionsClass().Load_File(SpawnConfig.SaveGameName.c_str())) {
		return(Spawner_Refuse("The saved game %s could not be loaded.", SpawnConfig.SaveGameName.c_str()));
	}

	if (type == GAME_INTERNET && !Reconcile_Players()) {
		return(Spawner_Refuse("The saved game and the file do not agree on who is playing."));
	}

	/*
	 * A save carries the options it was played under, but game speed, whether movies play and
	 * the waits this machine keeps are the player's own.
	 */
	Options.GameSpeed = SpawnConfig.GameSpeed;
	Session.PlayMovies = SpawnConfig.PlayMoviesInMultiplayer;
	Session.ConnTimeout = SpawnConfig.ConnTimeout;
	Session.ReconnectTimeout = SpawnConfig.ReconnectTimeout;

	gameloaded = true;

	return(true);
}


/// <summary>
/// Assembles the campaign mission a launch asks for: the mission, its difficulty pair, and
/// the scenario flags carried over from an earlier mission.
/// </summary>
/// <returns>bool; Can the campaign the file describes be played?</returns>
static bool Spawner_Setup_Campaign(void)
{
	if (SpawnConfig.CampaignDifficulty < 0 || SpawnConfig.CampaignDifficulty >= DIFF_COUNT ||
		SpawnConfig.CampaignCDifficulty < 0 || SpawnConfig.CampaignCDifficulty >= DIFF_COUNT) {
		return(Spawner_Refuse("A campaign is played at difficulty 0, 1 or 2, and the file says %d and %d.",
			SpawnConfig.CampaignDifficulty, SpawnConfig.CampaignCDifficulty));
	}

	if (SpawnConfig.CampaignID < -1 || SpawnConfig.CampaignID >= Campaigns.Count()) {
		return(Spawner_Refuse("The file names campaign %d, and there are %d.",
			SpawnConfig.CampaignID, Campaigns.Count()));
	}

	Session.Type = GAME_NORMAL;
	Options.GameSpeed = SpawnConfig.GameSpeed;
	Session.CampaignDifficulty = (DiffType)SpawnConfig.CampaignDifficulty;
	Session.CampaignCDifficulty = (DiffType)SpawnConfig.CampaignCDifficulty;
	Scen->Campaign = (CampaignType)SpawnConfig.CampaignID;

	// Init_Random starts from this seed when it is not zero, which makes a mission run repeatable.
	CustomSeed = SpawnConfig.Seed_Or(CustomSeed);

	// A fresh launch carries nothing over, so the file's flags replace an earlier mission's.
	new (&Environment) EnvironmentClass;
	for (int index = 0; index < SpawnerConfigClass::GLOBAL_VALUE_COUNT; index++) {
		int const val = (index < SpawnerConfigClass::GLOBAL_FLAG_COUNT && SpawnConfig.GlobalFlagValues[index] == 0 && SpawnConfig.GlobalFlags[index])
			? 1
			: SpawnConfig.GlobalFlagValues[index];
		Environment.Globals[index] = val;
	}

	std::snprintf(Scen->ScenarioName, sizeof(Scen->ScenarioName), "%s", SpawnConfig.ScenarioName.c_str());

	return(true);
}


/// <summary>
/// Assembles the session a launch asks for, in place of what a setup dialog commits.
/// </summary>
static void Spawner_Setup_Session(void)
{
	Session.Type = SpawnConfig.Launch_Type() == SpawnerConfigClass::LaunchType::Multiplayer
		? GAME_INTERNET : GAME_SKIRMISH;

	// Every machine must draw alike, and no lobby is there to share a seed.
	if (Session.Type == GAME_INTERNET) {
		Seed = SpawnConfig.Seed;
	}

	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);

	Spawner_Bind_Options();

	if (Session.Type == GAME_INTERNET) {
		Commit_Session_Specials();
	}

	Spawner_Seat_Local();
	Spawner_Seat_Humans();
	Spawner_Seat_Computers();
	Spawner_Bind_Master();
	Spawner_Bind_Scenario();
}


/// <summary>
/// Records that a client asked the game to launch what SPAWN.INI describes.
/// </summary>
void Spawner_Request(void)
{
	SpawnRequested = true;
	PacketSeal::Take_Over();
}


void Spawner_Take_Link(void)
{
	std::uintptr_t const pipe = P2P::Find_Pipe_Argument(GetCommandLineA());
	if (pipe == 0 || LinkHolder != nullptr) {
		return;
	}
	LinkHolder = new P2P::SocketHolderClass;
	P2P::SocketHolderClass::ResultType const result = LinkHolder->Take(pipe, P2P::KeepAliveClass::Unpack);
	if (result == P2P::SocketHolderClass::ResultType::NONE) {
		delete LinkHolder;
		LinkHolder = nullptr;
		DebugString("[Spawner] No link was handed over\n");
	} else {
		DebugString("[Spawner] Link taken over from the lobby%s\n",
			result == P2P::SocketHolderClass::ResultType::REBOUND ? " on a new socket" : "");
	}
}


/// <summary>
/// Did a client ask the game to launch what its file describes?
/// </summary>
bool Spawner_Is_Requested(void)
{
	return(SpawnRequested);
}


/// <summary>
/// Is the running game the one a launch file described? Asked by code that must leave a
/// client's choices alone.
/// </summary>
bool Spawner_Is_Active(void)
{
	return(SpawnConsumed);
}


/// <summary>
/// Does the match run through a CnCNet relay? A match whose machines reach each other
/// directly, as the client's LAN mode arranges, does not.
/// </summary>
bool Spawner_Is_Tunnelled(void)
{
	return(SpawnConsumed && SpawnConfig.TunnelPort != 0);
}


/// <summary>
/// Returns the launch file's session identity digest, which two peers handed the same match
/// share, or 0 when the game was not launched from a spawn file.
/// </summary>
int Spawner_Session_Identity(void)
{
	return(Spawner_Is_Active() ? SpawnConfig.Session_Identity_CRC() : 0);
}


/// <summary>
/// Reads the launch file and assembles the game it describes, in place of the menu. Answers
/// false once that game has ended, so the process exits rather than showing one.
/// </summary>
/// <param name="gameloaded">Set when the launch resumed a saved game.</param>
/// <returns>bool; Is a game ready to start?</returns>
bool Spawner_Prepare(bool & gameloaded)
{
	if (SpawnConsumed) {
		return(false);
	}

	// A test run may go through the local network lobby first, which writes the file read below.
	if (!Shell_LAN_Room_Run()) {
		return(false);
	}

	CCFileClass file("SPAWN.INI");
	if (!file.Is_Available()) {
		return(Spawner_Refuse("SPAWN.INI is missing, and it says what to launch."));
	}

	CCINIClass ini;
	ini.Load(file, false);
	SpawnConfig.Read_INI(ini);
	SpawnLifeformsOverride = -1;
	if (ini.Is_Present("Settings", "Visceroids")) {
		SpawnLifeformsOverride = ini.Get_Bool("Settings", "Visceroids", false) ? 1 : 0;
	} else if (ini.Is_Present("Settings", "Lifeforms")) {
		SpawnLifeformsOverride = ini.Get_Bool("Settings", "Lifeforms", false) ? 1 : 0;
	} else if (ini.Is_Present("Settings", "TiberiumWildlife")) {
		SpawnLifeformsOverride = ini.Get_Int("Settings", "TiberiumWildlife", 0) > 0 ? 1 : 0;
	}
	if (SpawnConfig.ScenarioName == SpawnerConfigClass::REFUSED_SCENARIO) {
		DebugString("[Spawner] The scenario SPAWN.INI names is not a file on this machine.\n");
	}

	BenchmarkFrames = std::max(0, ini.Get_Int("Benchmark", "BenchmarkFrames", 0));
	FrameChecksum = ini.Get_Bool("Benchmark", "FrameChecksum", false);
	BackgroundMode = ini.Get_Bool("Benchmark", "Background", false);
	AudioLogMode = BackgroundMode && ini.Get_Bool("Benchmark", "AudioLog", false);
	// Resuming the save of a match against other machines counts as such a match.
	SpawnerConfigClass::LaunchType const launch = SpawnConfig.Launch_Type();
	bool const is_mp = launch == SpawnerConfigClass::LaunchType::Multiplayer
		|| (launch == SpawnerConfigClass::LaunchType::Resume && SpawnConfig.HumanCount > 1);
	if (!is_mp || Spawner_Is_Loopback_Only(SpawnConfig)) {
		Soak_Inject_Configure(ini, SpawnConfig.LocalSlot);
		Wildbench_Configure(ini);
	}
	Viewdiag_Configure(ini);
	if (!is_mp) {
		Benchplay_Configure(ini);
	}
	Menuprobe_Configure(ini);
	KeyHold_Configure(ini);
	Phase1_Optimisations = ini.Get_Bool("Benchmark", "Phase1Opt", true);
	Phase2_Optimisations = ini.Get_Bool("Benchmark", "Phase2Opt", true);
	for (int index = 0; index < SpawnerConfigClass::SLOT_COUNT; index++) {
		if (SpawnConfig.SeatAIForce[index] != AISeat::FORCE_NONE) {
			DebugString("[Spawner] Benchmark: seat %d forced %s\n", index + 1, AISeat::Name(SpawnConfig.SeatAIForce[index]));
		}
	}
	if (BenchmarkFrames > 0 || FrameChecksum || !Phase1_Optimisations || !Phase2_Optimisations) {
		DebugString("[Spawner] Benchmark mode: frames=%d checksum=%d phase1opt=%d phase2opt=%d\n", BenchmarkFrames, FrameChecksum ? 1 : 0, Phase1_Optimisations ? 1 : 0, Phase2_Optimisations ? 1 : 0);
	}

	SpawnConsumed = true;

	Spawner_Bind_Autosave();
	Spawner_Bind_Presentation();

	/*
	 * Every kind of launch is played at this speed, so it is checked before the kinds part.
	 */
	if (SpawnConfig.GameSpeed < 0 || SpawnConfig.GameSpeed >= OptionsClass::MAX_SPEED_SETTING) {
		return(Spawner_Refuse("The file asks for game speed %d, and the game has 0 through %d.",
			SpawnConfig.GameSpeed, OptionsClass::MAX_SPEED_SETTING - 1));
	}

	// A seat names its country by the rules' own numbering, so the roster is read first.
	Prepare_Side_Roster();

	if (SpawnConfig.Launch_Type() == SpawnerConfigClass::LaunchType::Resume) {
		return(Spawner_Resume(gameloaded));
	}

	Disable_Addon(ADDON_ANY);
	if (SpawnConfig.Firestorm) {
		Enable_Addon(ADDON_FIRESTORM);
		Set_Required_Addon(ADDON_FIRESTORM);
	}

	if (SpawnConfig.Launch_Type() == SpawnerConfigClass::LaunchType::Campaign) {
		if (!Spawner_Setup_Campaign()) {
			return(false);
		}
	} else {
		std::string fault;
		if (!SpawnConfig.Is_Playable(HouseTypes.Count(), MAX_MPLAYER_COLORS, fault)) {
			return(Spawner_Refuse("%s", fault.c_str()));
		}

		Spawner_Setup_Session();
	}

	if (Spawner_RMG_Bench(ini) || RMGBench::Run(ini)) {
		return(false);
	}

	DebugString("[Spawner] Launching %s with session identity %08x.\n",
		Scen->ScenarioName, SpawnConfig.Session_Identity_CRC());

	// The network comes last, once the session it carries is fully assembled.
	if (Session.Type == GAME_INTERNET && !Spawner_Wire_Network()) {
		return(false);
	}

	return(true);
}
