// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapland.h"
#include "maptext.h"

#include <string>
#include <string_view>
#include <vector>

// Map settings ([Basic], [Lighting], [SpecialFlags], [Briefing], [Multiplay], [Weather], [UrbanDirector], [RailTraffic], [RoadTraffic])
// and blank-map creation. Pure C++20 over MapText::Document and MapLand::Land: Write diffs before vs after so missing,
// unknown, or odd keys (including [UrbanGeofences]) stay untouched byte-for-byte.
namespace MapSettings {

inline constexpr int MAX_NAME_BYTES = 43;			// DESCRIP_MAX - 1 (sun.h:116).
inline constexpr int MAX_AUTHOR_BYTES = 64;
inline constexpr int BRIEFING_LINE_MAX = 75;		// INIClass::Put_TextBlock line width (ini.cpp:1164).
inline constexpr int MAX_BRIEFING_BYTES = 1024;		// ScenarioClass::BriefingText (scenario.h:297).
inline constexpr int LIGHT_SCALE = 1000;				// Matches sun.h:142 NORMAL_LIGHT.
inline constexpr int MIN_NEW_WIDTH = 14;			// Matches MapSize::MIN_WIDTH (shellmapsize.h:30).
inline constexpr int MIN_NEW_HEIGHT = 18;			// Matches MapSize::MIN_HEIGHT (shellmapsize.h:31).
inline constexpr int MAX_SIZE_SUM = MapLand::MAX_SIZE_SUM;

// [Lighting] (scenario.cpp:447-458, 5973-5995).
struct Lighting {
	double Ambient = 1.0;
	double Red = 1.0;
	double Green = 1.0;
	double Blue = 1.0;
	double Ground = 0.0;
	double Level = 0.016;

	double IonAmbient = 1.0;
	double IonRed = 1.0;
	double IonGreen = 1.0;
	double IonBlue = 1.0;
	double IonGround = 0.0;
	double IonLevel = 0.016;

	bool HasIonKeys = false;						// False when map relies on theater storm defaults (stormlight.h).

	bool operator==(Lighting const &) const = default;
};

// [SpecialFlags] (special.cpp:74-204).
struct SpecialFlags {
	bool TiberiumGrows = false;
	bool TiberiumSpreads = true;
	bool TiberiumExplosive = false;
	bool DestroyableBridges = true;
	bool MCVDeploy = false;
	bool InitialVeteran = false;
	bool FixedAlliance = false;
	bool HarvesterImmune = false;
	bool FogOfWar = false;
	bool Shroud = true;
	bool Inert = false;
	bool IonStorms = false;
	bool Meteorites = false;
	bool Visceroids = false;

	bool operator==(SpecialFlags const &) const = default;
};

// [Basic] world & growth flags (scenario.cpp:421-462, 5912-5960).
struct BasicFlags {
	bool TiberiumGrowthEnabled = true;
	bool VeinGrowthEnabled = true;
	bool IceGrowthEnabled = true;
	bool IceDestructionEnabled = true;
	bool TiberiumDeathToVisceroid = true;
	bool FreeRadar = false;
	bool IgnoreGlobalAITriggers = false;
	bool UseMPAIBaseNodes = false;
	bool TruckCrate = false;
	bool TrainCrate = false;

	bool operator==(BasicFlags const &) const = default;
};

// Mission-facing [Basic] & [Briefing] fields (scenario.cpp:5912-5960).
struct MissionSettings {
	std::string Player;								// [Basic] Player (house in [Houses]).
	std::string SpeechSide;							// [Basic] SpeechSide (GDI / Nod / empty).
	std::string SidebarSide;						// [Basic] SidebarSide (GDI / Nod / empty).
	std::string Theme;								// [Basic] Theme.
	std::string Briefing;							// [Briefing] concatenated text block.

	std::string Intro;								// [Basic] Intro..PreMapSelect film names ("<none>" or empty).
	std::string Brief;
	std::string Win;
	std::string Lose;
	std::string Action;
	std::string PostScore;
	std::string PreMapSelect;

	std::string NextScenario;
	std::string AltNextScenario;

	bool EndOfGame = false;
	bool SkipScore = false;
	bool OneTimeOnly = false;
	bool SkipMapSelect = false;
	bool TimerInherit = false;
	bool FillSilos = false;

	double CarryOverMoney = 0.0;
	int CarryOverCap = 0;
	int StartingDropships = 0;
	int HomeCell = 98;
	int AltHomeCell = 98;
	int Percent = 0;
	int InitTime = 10000;

	bool operator==(MissionSettings const &) const = default;
};

// Tri-state map override (omitted = Auto, "yes" = Yes, "no" = No).
enum class OverrideChoice : std::uint8_t {
	AUTO = 0,
	YES = 1,
	NO = 2
};

// [Weather] Crowds= override matching CrowdMath::ModeOverride (crowdmath.h:39-44, 290-303).
enum class CrowdsOverride : std::uint8_t {
	AUTO = 0,
	NONE = 1,
	SPARSE = 2,
	RICH = 3
};

// [Weather] Crowds= (or [UrbanDirector] CrowdMode=), [UrbanDirector] Enabled=,
// [RailTraffic] Enabled= / BrakeForHeavy=, [RoadTraffic] Enabled= / Responders=.
struct UrbanSettings {
	CrowdsOverride Crowds = CrowdsOverride::AUTO;
	OverrideChoice UrbanDirector = OverrideChoice::AUTO;
	OverrideChoice RailTraffic = OverrideChoice::AUTO;
	OverrideChoice BrakeForHeavy = OverrideChoice::AUTO;
	OverrideChoice RoadTraffic = OverrideChoice::AUTO;
	OverrideChoice RoadResponders = OverrideChoice::AUTO;

	bool operator==(UrbanSettings const &) const = default;
};

struct Settings {
	std::string Name;								// [Basic] Name (CP-1252 <= 43 bytes).
	std::string Author;								// [Basic] Author (left out of the file when empty).
	std::string Theater;							// [Map] Theater (shown on the page, never changed by Write).

	bool MultiplayerOnly = true;					// [Basic] MultiplayerOnly (1/0).
	int RequiredAddOn = 0;							// [Basic] RequiredAddOn (0 = TS, 1 = Firestorm).
	int MinPlayer = 0;								// 0 = omitted; [Basic] MinPlayer (and [Multiplay] MinPlayers if present).
	int MaxPlayer = 0;								// 0 = omitted; [Basic] MaxPlayer (and [Multiplay] MaxPlayers if present).
	std::string GameMode;							// [Basic] GameMode (empty = omitted).

	BasicFlags Basic;
	SpecialFlags Special;
	Lighting Light;
	MissionSettings Mission;
	UrbanSettings Urban;

	bool IsMissionMap = false;						// True when !MultiplayerOnly or [Houses] is present.

	bool operator==(Settings const &) const = default;
};

// Reads all known settings from doc with engine defaults.
Settings Read(MapText::Document const & doc);

// Writes ONLY fields that differ between 'before' and 'after'. Unknown, odd, or untouched keys stay verbatim.
// Author is removed when cleared to empty and never written when empty. Theater is never modified.
bool Write(MapText::Document & doc, Settings const & before, Settings const & after);

// Reads/writes [Briefing] matching INIClass::Get_TextBlock / Put_TextBlock (ini.cpp:1152-1255).
std::string Read_Briefing(MapText::Document const & doc);
void Write_Briefing(MapText::Document & doc, std::string_view text);

// Returns a plain-English error if any setting is out of range, or empty when valid.
std::string Validate(Settings const & settings);

// ---- Blank new map creation (from the MAP EDITOR page) ----

enum class MapKind : std::uint8_t { BATTLE, MISSION };

struct NewMapSpec {
	std::string Title;
	std::string Author;								// Optional; omitted from [Basic] if empty.
	MapKind Kind = MapKind::BATTLE;
	int Width = 96;
	int Height = 96;
	std::string Theater = "TEMPERATE";
	int FillHeight = 0;								// 0..12 clear ground level.
	int Players = 4;								// 2..8 default start positions (Battle only).
	bool Firestorm = false;							// Sets RequiredAddOn=1 when true.

	bool operator==(NewMapSpec const &) const = default;
};

std::string Validate_New_Map(NewMapSpec const & spec);
std::vector<MapLand::Place> Default_Start_Positions(int width, int height, int players);

// Builds a complete, valid blank map INI (clear ground, safe LocalSize margins, neutral lighting,
// default start positions for Battle or [Houses] + camera waypoint 98 for Mission).
bool Build_New_Map(NewMapSpec const & spec, std::string & out_bytes, std::string & out_error);

// ---- Engine dialog hooks (implemented by obj-pages; zero engine headers needed here) ----

void Request_Settings_Dialog();
void Shell_Map_Settings_Page();

}
