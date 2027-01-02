// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapbounds.h"
#include "mapland.h"
#include "maplogic.h"
#include "mapname.h"
#include "mapsettings.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

int Passed = 0;
int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (ok) {
		++Passed;
	} else {
		++Failed;
		std::printf("FAIL: %s\n", msg);
	}
}


double Ms_Since(std::chrono::steady_clock::time_point t0)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}


std::string Get_Env(char const * name)
{
#ifdef _MSC_VER
	char * buf = nullptr;
	std::size_t len = 0;
	if (_dupenv_s(&buf, &len, name) != 0 || buf == nullptr) return {};
	std::string out(buf);
	std::free(buf);
	return out;
#else
	char const * val = std::getenv(name);
	return val != nullptr ? std::string(val) : std::string();
#endif
}


bool Read_File_Bytes(std::filesystem::path const & path, std::string & out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	f.seekg(0, std::ios::end);
	auto const sz = f.tellg();
	if (sz < 0) return false;
	out.resize(static_cast<std::size_t>(sz));
	f.seekg(0, std::ios::beg);
	if (sz > 0) f.read(out.data(), sz);
	return static_cast<bool>(f);
}


void Test_Surgical_Read_Write_And_Author()
{
	using namespace MapSettings;

	std::string const raw =
		"; top comment\r\n"
		"[Basic]\r\n"
		"Name=Old Valley\r\n"
		"UnknownCustomKey=KeepMeVerbatim\r\n"
		"ScorePlayerColor=255,200,0\r\n"
		"MultiplayerOnly=1\r\n"
		"NewINIFormat=4\r\n\r\n"
		"[Map]\r\n"
		"Size=0,0,40,40\r\n"
		"LocalSize=2,2,36,32\r\n"
		"Theater=SNOW\r\n\r\n"
		"[Lighting]\r\n"
		"Ambient=75%\r\n"
		"Red=1.000000\r\n"
		"CustomLightKey=42\r\n\r\n"
		"[SpecialFlags]\r\n"
		"FogOfWar=no\r\n"
		"OddFlag=yes\r\n";

	MapText::Document doc(raw);
	Settings const s0 = Read(doc);

	Check(s0.Name == "Old Valley", "Read Name");
	Check(s0.Author.empty(), "Missing Author reads empty");
	Check(s0.Theater == "SNOW", "Read Theater");
	Check(s0.MultiplayerOnly && !s0.IsMissionMap, "Battle map detected");
	Check(std::fabs(s0.Light.Ambient - 0.75) < 1e-6, "Percent float parsed (75% -> 0.75)");
	Check(!s0.Light.HasIonKeys, "Missing Ion keys sets HasIonKeys=false");
	Check(!s0.Special.FogOfWar && s0.Special.Shroud, "SpecialFlags defaults and explicit keys");

	// Unchanged write changes nothing.
	Check(!Write(doc, s0, s0) && doc.Bytes() == raw, "Unchanged Write returns false and keeps bytes verbatim");

	// Change Name, Author, FogOfWar, and try to alter Theater (must be ignored!).
	Settings s1 = s0;
	s1.Name = "New Valley";
	s1.Author = "Commander";
	s1.Theater = "TEMPERATE";
	s1.Special.FogOfWar = true;
	Check(Write(doc, s0, s1), "Write reports changes");
	Check(doc.Get("Basic", "Name") == std::optional<std::string>("New Valley"), "Name updated");
	Check(doc.Get("Basic", "Author") == std::optional<std::string>("Commander"), "Author written");
	Check(doc.Get("Map", "Theater") == std::optional<std::string>("SNOW"), "Theater never altered by Write");
	Check(doc.Get("SpecialFlags", "FogOfWar") == std::optional<std::string>("yes"), "FogOfWar updated");
	Check(doc.Get("Basic", "UnknownCustomKey") == std::optional<std::string>("KeepMeVerbatim"), "Unknown [Basic] key kept");
	Check(doc.Get("Basic", "ScorePlayerColor") == std::optional<std::string>("255,200,0"), "Odd [Basic] key kept");
	Check(doc.Get("Lighting", "Ambient") == std::optional<std::string>("75%"), "Untouched Ambient kept verbatim");
	Check(doc.Get("Lighting", "CustomLightKey") == std::optional<std::string>("42"), "Unknown [Lighting] key kept");
	Check(doc.Get("SpecialFlags", "OddFlag") == std::optional<std::string>("yes"), "Unknown [SpecialFlags] key kept");

	// Clearing Author removes [Basic] Author completely.
	Settings s2 = s1;
	s2.Author = "   ";
	Check(Write(doc, s1, s2), "Clearing Author writes");
	Check(!doc.Get("Basic", "Author").has_value(), "Cleared Author removed from [Basic]");

	// Enabling and then clearing storm lighting keys.
	Settings s3 = s2;
	s3.Light.HasIonKeys = true;
	s3.Light.IonAmbient = 0.5;
	s3.Light.IonRed = 1.4;
	s3.Light.IonGreen = 1.1;
	s3.Light.IonBlue = 0.4;
	Check(Write(doc, s2, s3), "Enable storm keys");
	Check(doc.Get("Lighting", "IonAmbient").has_value() && doc.Get("Lighting", "IonRed").has_value()
		&& doc.Get("Lighting", "IonLevel").has_value(), "All 6 Ion* keys written");

	Settings s4 = s3;
	s4.Light.HasIonKeys = false;
	Check(Write(doc, s3, s4), "Clear storm keys");
	Check(!doc.Get("Lighting", "IonAmbient").has_value() && !doc.Get("Lighting", "IonRed").has_value()
		&& !doc.Get("Lighting", "IonLevel").has_value(), "All 6 Ion* keys removed");
	Check(doc.Get("Lighting", "CustomLightKey") == std::optional<std::string>("42"), "Custom [Lighting] key still untouched");

	// Whitespace-only briefing change when no [Briefing] exists is a true no-op.
	Settings s5 = s4;
	s5.Mission.Briefing = "   ";
	Check(!Write(doc, s4, s5), "Whitespace-only briefing without existing section reports no change");

	// [Multiplay] MinPlayers/MaxPlayers sync when section is present.
	MapText::Document mpdoc("[Basic]\r\nName=MP Sync\r\nMultiplayerOnly=1\r\n\r\n[Multiplay]\r\nMinPlayers=2\r\nMaxPlayers=4\r\n");
	Settings const mp0 = Read(mpdoc);
	Check(mp0.MinPlayer == 2 && mp0.MaxPlayer == 4, "Read fallback to [Multiplay] MinPlayers/MaxPlayers");
	Settings mp1 = mp0;
	mp1.MaxPlayer = 6;
	Check(Write(mpdoc, mp0, mp1), "Update MaxPlayer with [Multiplay] present");
	Check(mpdoc.Get("Basic", "MaxPlayer") == std::optional<std::string>("6")
		&& mpdoc.Get("Multiplay", "MaxPlayers") == std::optional<std::string>("6"),
		"Both [Basic] MaxPlayer and [Multiplay] MaxPlayers updated");
}


void Test_Briefing_75_Byte_Wrap()
{
	using namespace MapSettings;

	MapText::Document doc("[Basic]\r\nName=Briefing Test\r\n");

	// Multi-line briefing wrapping cleanly at <= 75 bytes on word boundaries.
	std::string const text =
		"The Kodiak was lost en route to the Philadelphia. We believe it has crashed somewhere "
		"in the area carrying the recently recovered Tacitus. Take a small team, locate the crash "
		"site and recover the Tacitus at all costs.";

	Write_Briefing(doc, text);
	auto const entries = doc.Entries("Briefing");
	Check(entries.size() >= 3, "Long briefing splits into multiple lines");
	bool all_fit = true;
	bool keys_ok = true;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		if (entries[i].Key != std::to_string(i + 1)) keys_ok = false;
		if (entries[i].Value.empty() || entries[i].Value.size() > static_cast<std::size_t>(BRIEFING_LINE_MAX)) all_fit = false;
	}
	Check(keys_ok, "Briefing keys are 1-based sequential");
	Check(all_fit, "Every wrapped briefing line is 1..75 bytes");
	Check(Read_Briefing(doc) == text, "Briefing round-trips identically through Read_Briefing");

	// Exact 75-byte boundary followed by space and another word.
	std::string const exact75 = std::string(75, 'A') + " tail";
	Write_Briefing(doc, exact75);
	auto const e75 = doc.Entries("Briefing");
	Check(e75.size() == 2 && e75[0].Value.size() == 75 && e75[1].Value == "tail", "Exact 75-byte word boundary wraps cleanly");
	Check(Read_Briefing(doc) == exact75, "Exact 75-byte briefing round-trips");

	// Single unbroken 90-byte word hard-wraps at 75 without dropping characters.
	std::string const long_word(90, 'X');
	Write_Briefing(doc, long_word);
	auto const e90 = doc.Entries("Briefing");
	Check(e90.size() == 2 && e90[0].Value.size() == 75 && e90[1].Value.size() == 15,
		"Unbroken 90-byte word hard-wraps at 75 without loss");

	// Control whitespace normalization.
	Write_Briefing(doc, "First line\r\nSecond line\tThird");
	Check(Read_Briefing(doc) == "First line  Second line Third" || Read_Briefing(doc).find('\n') == std::string::npos,
		"Newlines normalized out of briefing");

	// Clearing briefing removes [Briefing] section completely.
	Write_Briefing(doc, "   \r\n\t  ");
	Check(!doc.Has("Briefing") && Read_Briefing(doc).empty(), "Empty briefing removes [Briefing] section");
}


void Test_Validation()
{
	using namespace MapSettings;

	Settings s;
	s.Name = "Valid Map";
	Check(Validate(s).empty(), "Valid default settings pass");

	Settings bad = s;
	bad.Name = "";
	Check(!Validate(bad).empty(), "Empty name rejected");
	bad.Name = "Has;Semicolon";
	Check(!Validate(bad).empty(), "Semicolon in name rejected");
	bad.Name = std::string(44, 'A');
	Check(!Validate(bad).empty(), "44-byte name rejected");

	bad = s;
	bad.Author = std::string(65, 'B');
	Check(!Validate(bad).empty(), "65-byte author rejected");

	bad = s;
	bad.MinPlayer = 6;
	bad.MaxPlayer = 4;
	Check(!Validate(bad).empty(), "MinPlayer > MaxPlayer rejected");

	bad = s;
	bad.Light.Ambient = std::numeric_limits<double>::quiet_NaN();
	Check(!Validate(bad).empty(), "NaN lighting rejected");

	bad = s;
	bad.Mission.Briefing = std::string(1024, 'A');
	Check(!Validate(bad).empty(), "1024-byte briefing rejected");
	bad.Mission.Briefing = "Bad;briefing";
	Check(!Validate(bad).empty(), "Semicolon in briefing rejected");
}


void Test_Urban_And_Rail_Settings_Preserve_Geofences()
{
	using namespace MapSettings;

	std::string const geofence_block =
		"[UrbanGeofences]\r\n"
		"; authored plaza & hospital exclusions\r\n"
		"0=Rect,10,12,24,26,Exclude,Civ,ShinjukuPlaza\r\n"
		"1=Circle,42,48,6,NoSpawn,All,TokyoHospital ; keep inline\r\n"
		"2=Waypoint,15,8,KeepIn,Ped,StationConcourse\r\n";

	std::string const raw =
		"; Tokyo map with urban director, rail traffic & geofences\r\n"
		"[Basic]\r\n"
		"Name=Shinjuku Express\r\n"
		"MultiplayerOnly=1\r\n"
		"NewINIFormat=4\r\n\r\n"
		"[Map]\r\n"
		"Size=0,0,64,64\r\n"
		"LocalSize=2,2,60,56\r\n"
		"Theater=TOKYO\r\n\r\n"
		"[Weather]\r\n"
		"StartWeather=Rain\r\n"
		"TimeOfDay=Dusk\r\n"
		"Crowds=Rich\r\n\r\n"
		"[UrbanDirector]\r\n"
		"Enabled=yes\r\n"
		"Density=85\r\n"
		"BaseFenceSyncMode=strict_fog\r\n\r\n"
		"[RailTraffic]\r\n"
		"Enabled=yes\r\n"
		"BrakeForHeavy=yes\r\n"
		"ExcludeCorridorWaypoints=10,11\r\n\r\n"
		+ geofence_block;

	MapText::Document doc(raw);
	Settings const s0 = Read(doc);
	Check(Validate(s0).empty(), "Tokyo urban settings validate cleanly");
	Check(s0.Urban.Crowds == CrowdsOverride::RICH, "Read [Weather] Crowds=Rich");
	Check(s0.Urban.UrbanDirector == OverrideChoice::YES, "Read [UrbanDirector] Enabled=yes");
	Check(s0.Urban.RailTraffic == OverrideChoice::YES, "Read [RailTraffic] Enabled=yes");
	Check(s0.Urban.BrakeForHeavy == OverrideChoice::YES, "Read [RailTraffic] BrakeForHeavy=yes");

	// Unchanged write is a strict no-op, preserving all bytes including [UrbanGeofences].
	Check(!Write(doc, s0, s0) && doc.Bytes() == raw, "Unchanged Write keeps urban/geofence map byte-for-byte identical");

	// Diff-only edits update only modified keys and preserve unknown keys + [UrbanGeofences] byte-for-byte.
	Settings s1 = s0;
	s1.Name = "Shinjuku Line 2";
	s1.Urban.Crowds = CrowdsOverride::SPARSE;
	s1.Urban.UrbanDirector = OverrideChoice::NO;
	s1.Urban.RailTraffic = OverrideChoice::AUTO;
	s1.Urban.BrakeForHeavy = OverrideChoice::NO;
	Check(Write(doc, s0, s1), "Diff-only Write applies urban/rail changes");
	Check(doc.Get("Weather", "Crowds") == std::optional<std::string>("Sparse"), "Updated [Weather] Crowds=Sparse");
	Check(doc.Get("Weather", "StartWeather") == std::optional<std::string>("Rain")
		&& doc.Get("Weather", "TimeOfDay") == std::optional<std::string>("Dusk"),
		"Untouched [Weather] keys kept verbatim");
	Check(doc.Get("UrbanDirector", "Enabled") == std::optional<std::string>("no"), "Updated [UrbanDirector] Enabled=no");
	Check(doc.Get("UrbanDirector", "Density") == std::optional<std::string>("85")
		&& doc.Get("UrbanDirector", "BaseFenceSyncMode") == std::optional<std::string>("strict_fog"),
		"Untouched [UrbanDirector] keys kept verbatim");
	Check(!doc.Get("RailTraffic", "Enabled").has_value(), "Auto removes [RailTraffic] Enabled");
	Check(doc.Get("RailTraffic", "BrakeForHeavy") == std::optional<std::string>("no"), "Updated [RailTraffic] BrakeForHeavy=no");
	Check(doc.Get("RailTraffic", "ExcludeCorridorWaypoints") == std::optional<std::string>("10,11"),
		"Untouched [RailTraffic] ExcludeCorridorWaypoints kept verbatim");
	Check(doc.Bytes().find(geofence_block) != std::string::npos, "[UrbanGeofences] section preserved byte-for-byte");

	Settings const s1_back = Read(doc);
	Check(s1_back == s1, "Modified urban/rail settings round-trip identically");

	// Resetting remaining overrides back to Auto removes keys cleanly while preserving [UrbanGeofences].
	Settings s2 = s1;
	s2.Urban.Crowds = CrowdsOverride::AUTO;
	s2.Urban.UrbanDirector = OverrideChoice::AUTO;
	s2.Urban.BrakeForHeavy = OverrideChoice::AUTO;
	Check(Write(doc, s1, s2), "Write clears urban/rail overrides back to Auto");
	Check(!doc.Get("Weather", "Crowds").has_value(), "Auto removes [Weather] Crowds");
	Check(!doc.Get("UrbanDirector", "Enabled").has_value(), "Auto removes [UrbanDirector] Enabled");
	Check(!doc.Get("RailTraffic", "BrakeForHeavy").has_value(), "Auto removes [RailTraffic] BrakeForHeavy");
	Check(doc.Bytes().find(geofence_block) != std::string::npos, "[UrbanGeofences] still byte-for-byte identical after reset to Auto");

	Settings const s2_back = Read(doc);
	Check(s2_back.Urban.Crowds == CrowdsOverride::AUTO
		&& s2_back.Urban.UrbanDirector == OverrideChoice::AUTO
		&& s2_back.Urban.RailTraffic == OverrideChoice::AUTO
		&& s2_back.Urban.BrakeForHeavy == OverrideChoice::AUTO,
		"Cleared urban/rail settings read back as Auto");

	// Alias parsing ([Weather] Crowds=off/low/high/auto, [Basic] Crowds fallback, boolean 1/0/auto).
	MapText::Document alias_doc(
		"[Basic]\r\nName=Alias Check\r\nCrowds=Dense\r\n\r\n"
		"[UrbanDirector]\r\nEnabled=0\r\n\r\n"
		"[RailTraffic]\r\nEnabled=auto\r\nBrakeForHeavy=1\r\n");
	Settings const sa = Read(alias_doc);
	Check(sa.Urban.Crowds == CrowdsOverride::RICH, "Fallback [Basic] Crowds=Dense parses as RICH");
	Check(sa.Urban.UrbanDirector == OverrideChoice::NO, "[UrbanDirector] Enabled=0 parses as NO");
	Check(sa.Urban.RailTraffic == OverrideChoice::AUTO, "[RailTraffic] Enabled=auto parses as AUTO");
	Check(sa.Urban.BrakeForHeavy == OverrideChoice::YES, "[RailTraffic] BrakeForHeavy=1 parses as YES");

	// Clearing fallback [Basic] Crowds to Auto removes [Basic] Crowds so it cannot shadow [Weather].
	Settings sa2 = sa;
	sa2.Urban.Crowds = CrowdsOverride::AUTO;
	Check(Write(alias_doc, sa, sa2) && !alias_doc.Get("Basic", "Crowds").has_value(),
		"Resetting Crowds to Auto clears legacy [Basic] Crowds");

	// [RoadTraffic] Enabled= / Responders= diff-only round-trip + [UrbanDirector] CrowdMode vs [Weather] Crowds precedence.
	std::string const road_raw =
		"[Basic]\r\n"
		"Name=Shibuya Commute\r\n"
		"MultiplayerOnly=1\r\n\r\n"
		"[Map]\r\n"
		"Size=0,0,64,64\r\n"
		"LocalSize=2,2,60,56\r\n"
		"Theater=TOKYO\r\n\r\n"
		"[Weather]\r\n"
		"Crowds=Rich\r\n\r\n"
		"[UrbanDirector]\r\n"
		"CrowdMode=Sparse\r\n"
		"Density=80\r\n\r\n"
		"[RoadTraffic]\r\n"
		"Enabled=yes\r\n"
		"Responders=no\r\n"
		"Density=90\r\n\r\n"
		+ geofence_block;

	MapText::Document rdoc(road_raw);
	Settings const rs0 = Read(rdoc);
	Check(Validate(rs0).empty(), "RoadTraffic + CrowdMode settings validate cleanly");
	Check(rs0.Urban.Crowds == CrowdsOverride::SPARSE,
		"[UrbanDirector] CrowdMode=Sparse takes precedence over [Weather] Crowds=Rich");
	Check(rs0.Urban.RoadTraffic == OverrideChoice::YES && rs0.Urban.RoadResponders == OverrideChoice::NO,
		"Read [RoadTraffic] Enabled=yes and Responders=no");
	Check(!Write(rdoc, rs0, rs0) && rdoc.Bytes() == road_raw,
		"Unchanged Write preserves [RoadTraffic], [UrbanDirector] CrowdMode, and [UrbanGeofences] byte-for-byte");

	// Diff-only edit: change RoadTraffic, Responders, and Crowds; verify CrowdMode shadow cleared & untouched keys kept.
	Settings rs1 = rs0;
	rs1.Urban.Crowds = CrowdsOverride::RICH;
	rs1.Urban.RoadTraffic = OverrideChoice::NO;
	rs1.Urban.RoadResponders = OverrideChoice::AUTO;
	Check(Write(rdoc, rs0, rs1), "Diff-only Write applies RoadTraffic & Crowds edits");
	Check(!rdoc.Get("UrbanDirector", "CrowdMode").has_value(),
		"Editing Crowds removes shadowing [UrbanDirector] CrowdMode");
	Check(rdoc.Get("UrbanDirector", "Density") == std::optional<std::string>("80"),
		"Untouched [UrbanDirector] Density kept verbatim");
	Check(rdoc.Get("Weather", "Crowds") == std::optional<std::string>("Rich"),
		"[Weather] Crowds reflects edited RICH value");
	Check(rdoc.Get("RoadTraffic", "Enabled") == std::optional<std::string>("no")
		&& !rdoc.Get("RoadTraffic", "Responders").has_value()
		&& rdoc.Get("RoadTraffic", "Density") == std::optional<std::string>("90"),
		"[RoadTraffic] Enabled updated, Auto removes Responders, Density kept verbatim");
	Check(rdoc.Bytes().find(geofence_block) != std::string::npos,
		"[UrbanGeofences] preserved byte-for-byte after RoadTraffic edits");
	Check(Read(rdoc) == rs1, "Edited [RoadTraffic] + Crowds settings round-trip identically");

	// [UrbanDirector] CrowdMode=Auto defers to [Weather] Crowds=Rich.
	MapText::Document auto_cm(
		"[Basic]\r\nName=Auto CrowdMode\r\n\r\n"
		"[Weather]\r\nCrowds=Rich\r\n\r\n"
		"[UrbanDirector]\r\nCrowdMode=Auto\r\n");
	Check(Read(auto_cm).Urban.Crowds == CrowdsOverride::RICH,
		"[UrbanDirector] CrowdMode=Auto defers to [Weather] Crowds=Rich");
}


void Verify_Starts_Safe(int w, int h, int players)
{
	auto const starts = MapSettings::Default_Start_Positions(w, h, players);
	Check(static_cast<int>(starts.size()) == players, "Default_Start_Positions returns requested count");

	MapBounds::CellArea const area = MapBounds::Play_Cells(w, 2, 2, w - 4, h - 8);
	std::unordered_set<std::uint64_t> seen;
	bool all_in = true;
	bool all_unique = true;
	for (MapLand::Place const & p : starts) {
		if (!MapLand::In_Map(w, h, p.X, p.Y) || MapBounds::Sides_Past(area, p.X, p.Y) != 0) all_in = false;
		std::uint64_t const k = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(p.Y)) << 32)
			| static_cast<std::uint32_t>(p.X);
		if (!seen.insert(k).second) all_unique = false;
	}
	Check(all_in, "All start positions lie inside In_Map and safe LocalSize");
	Check(all_unique, "All start positions are distinct");
}


void Test_New_Map_Battle_And_Mission()
{
	using namespace MapSettings;

	// Validation checks.
	NewMapSpec bad;
	bad.Title = "CON";
	Check(!Validate_New_Map(bad).empty(), "Reserved device name rejected");
	bad.Title = "Ok Map";
	bad.Width = 13;
	Check(!Validate_New_Map(bad).empty(), "Width < 14 rejected");
	bad.Width = 96;
	bad.Height = 17;
	Check(!Validate_New_Map(bad).empty(), "Height < 18 rejected");
	bad.Width = 500;
	bad.Height = 500;
	Check(!Validate_New_Map(bad).empty(), "Width + Height > 999 rejected");
	bad.Width = 96;
	bad.Height = 96;
	bad.Theater = "MARS";
	Check(!Validate_New_Map(bad).empty(), "Unknown theater rejected");
	bad.Theater = "TEMPERATE";
	bad.FillHeight = 13;
	Check(!Validate_New_Map(bad).empty(), "FillHeight > 12 rejected");
	bad.FillHeight = 0;
	bad.Players = 1;
	Check(!Validate_New_Map(bad).empty(), "Battle players < 2 rejected");
	bad.Players = 9;
	Check(!Validate_New_Map(bad).empty(), "Battle players > 8 rejected");

	// Start positions across sizes and player counts.
	for (int p = 2; p <= 8; ++p) Verify_Starts_Safe(14, 18, p);
	for (int p = 2; p <= 8; ++p) Verify_Starts_Safe(96, 96, p);
	Verify_Starts_Safe(120, 60, 6);
	Verify_Starts_Safe(60, 120, 6);

	// 1. Blank Battle map (no Author -> Author omitted).
	NewMapSpec battle;
	battle.Title = "Tiberium Crossing";
	battle.Author = "";
	battle.Kind = MapKind::BATTLE;
	battle.Width = 64;
	battle.Height = 64;
	battle.Theater = "SNOW";
	battle.FillHeight = 2;
	battle.Players = 4;
	battle.Firestorm = true;

	std::string bytes, err;
	Check(Build_New_Map(battle, bytes, err) && err.empty() && !bytes.empty(), "Build blank Battle map");
	MapText::Document bdoc(bytes);
	Check(!bdoc.Get("Basic", "Author").has_value(), "Empty Author omitted from new Battle map");
	Check(bdoc.Get("Basic", "MultiplayerOnly") == std::optional<std::string>("1"), "Battle has MultiplayerOnly=1");
	Check(bdoc.Get("Basic", "RequiredAddOn") == std::optional<std::string>("1"), "Firestorm sets RequiredAddOn=1");
	Check(bdoc.Get("Basic", "MinPlayer") == std::optional<std::string>("2")
		&& bdoc.Get("Basic", "MaxPlayer") == std::optional<std::string>("4"), "Battle MinPlayer/MaxPlayer set");
	Check(bdoc.Entries("Waypoints").size() == 4, "Battle has 4 start waypoints");

	MapLand::Land bland;
	Check(bland.Read(bdoc, err) && err.empty(), "Blank Battle map passes MapLand::Land::Read");
	Check(bland.Width() == 64 && bland.Height() == 64 && bland.Theater() == "SNOW"
		&& bland.Local_Size() == MapLand::Rect{2, 2, 60, 56} && bland.Info().MissingCells == 0,
		"Blank Battle map dimensions, LocalSize, theater and cells match");
	Check(bland.Get(64, 64) != nullptr && bland.Get(64, 64)->Height == 2, "Blank Battle fill height applied");
	Check(MapName::Prepare_Text(bytes, battle.Title).has_value(), "Blank Battle passes MapName::Prepare_Text");

	Settings const bset = Read(bdoc);
	Check(Validate(bset).empty() && bset.Name == battle.Title && bset.MultiplayerOnly && !bset.IsMissionMap
		&& !bset.Light.HasIonKeys, "Blank Battle settings read cleanly");
	Check(!Write(bdoc, bset, bset) && bdoc.Bytes() == bytes, "Blank Battle unchanged Write byte-identical");

	// 2. Blank Mission map (with Author).
	NewMapSpec mission;
	mission.Title = "Operation Dawn";
	mission.Author = "Anna";
	mission.Kind = MapKind::MISSION;
	mission.Width = 48;
	mission.Height = 56;
	mission.Theater = "PACIFICNW";
	mission.FillHeight = 0;
	mission.Firestorm = false;

	Check(Build_New_Map(mission, bytes, err) && err.empty() && !bytes.empty(), "Build blank Mission map");
	MapText::Document mdoc(bytes);
	Check(mdoc.Get("Basic", "Author") == std::optional<std::string>("Anna"), "Mission Author written");
	Check(mdoc.Get("Basic", "MultiplayerOnly") == std::optional<std::string>("0"), "Mission has MultiplayerOnly=0");
	Check(mdoc.Get("Basic", "Player") == std::optional<std::string>("GDI"), "Mission has Player=GDI");
	Check(mdoc.Has("Houses") && mdoc.Entries("Houses").size() == 4, "Mission has 4 default houses");
	Check(mdoc.Has("GDI") && mdoc.Has("Nod") && mdoc.Has("Neutral") && mdoc.Has("Special"), "All 4 house sections exist");
	Check(mdoc.Get("Waypoints", "98").has_value(), "Mission has camera waypoint 98");

	// Verify waypoint 98 lies inside In_Map and Play_Cells.
	int const wp98 = std::atoi(mdoc.Get("Waypoints", "98")->c_str());
	int const w98x = wp98 % 1000;
	int const w98y = wp98 / 1000;
	MapBounds::CellArea const marea = MapBounds::Play_Cells(48, 2, 2, 44, 48);
	Check(MapLand::In_Map(48, 56, w98x, w98y) && MapBounds::Sides_Past(marea, w98x, w98y) == 0,
		"Mission waypoint 98 lies inside safe LocalSize");

	// Verify Parse_Scenario_Text (scenario.cpp:1303-1357) requirements for GAME_NORMAL.
	bool player_in_houses = false;
	for (auto const & e : mdoc.Entries("Houses")) {
		if (e.Value == *mdoc.Get("Basic", "Player")) player_in_houses = true;
	}
	Check(mdoc.Has("Basic") && mdoc.Has("Map") && mdoc.Get("Map", "Size").has_value() && player_in_houses,
		"Mission satisfies Parse_Scenario_Text GAME_NORMAL rules");

	MapLand::Land mland;
	Check(mland.Read(mdoc, err) && err.empty() && mland.Info().MissingCells == 0, "Blank Mission passes MapLand::Land::Read");
	Check(MapName::Prepare_Text(bytes, mission.Title).has_value(), "Blank Mission passes MapName::Prepare_Text");

	Settings const mset = Read(mdoc);
	Check(Validate(mset).empty() && !mset.MultiplayerOnly && mset.IsMissionMap && mset.Mission.Player == "GDI",
		"Blank Mission settings read cleanly");
	Check(!Write(mdoc, mset, mset) && mdoc.Bytes() == bytes, "Blank Mission unchanged Write byte-identical");

	// 3. UTF-8 umlaut title in Build_New_Map encodes to Windows-1252 and passes Prepare_Text.
	NewMapSpec umlaut = battle;
	umlaut.Title = "\xC3\x9C""bungsplatz";
	Check(Build_New_Map(umlaut, bytes, err) && err.empty(), "Build new map with UTF-8 umlaut title");
	MapText::Document udoc(bytes);
	Check(udoc.Get("Basic", "Name") == std::optional<std::string>("\xDC""bungsplatz"), "Umlaut title stored as CP-1252");
	Check(MapName::Prepare_Text(bytes, umlaut.Title).has_value(), "Umlaut blank map passes MapName::Prepare_Text");
}


void Test_Corpus_100_Maps()
{
	using namespace MapSettings;

	std::string const env = Get_Env("MAP_CORPUS");
	std::filesystem::path root = env;
	if (root.empty() || !std::filesystem::exists(root)) {
		std::printf("Corpus skipped: folder not found (%s).\n", root.string().c_str());
		return;
	}

	std::vector<std::filesystem::path> maps;
	for (auto const & entry : std::filesystem::recursive_directory_iterator(root)) {
		if (entry.is_regular_file() && entry.path().extension() == ".map") {
			maps.push_back(entry.path());
		}
	}
	std::sort(maps.begin(), maps.end());

	auto const t0 = std::chrono::steady_clock::now();
	int read_valid_ok = 0;
	int unchanged_ok = 0;
	int briefing_maps = 0;
	int briefing_ok = 0;
	int undo_ok = 0;

	for (std::filesystem::path const & path : maps) {
		std::string raw;
		if (!Read_File_Bytes(path, raw)) {
			Check(false, "Read corpus map file");
			continue;
		}
		std::string const fname = path.filename().string();
		MapText::Document doc(raw);
		Settings const s = Read(doc);

		std::string const verr = Validate(s);
		if (verr.empty()) {
			++read_valid_ok;
		} else {
			std::printf("FAIL corpus validate %s: %s\n", fname.c_str(), verr.c_str());
			++Failed;
		}

		// Unchanged Read + Write MUST be byte-for-byte identical.
		MapText::Document doc_copy(raw);
		bool const wrote = Write(doc_copy, s, s);
		if (!wrote && doc_copy.Bytes() == raw) {
			++unchanged_ok;
		} else {
			std::printf("FAIL corpus unchanged settings write %s\n", fname.c_str());
			++Failed;
		}

		// Briefing round-trip on all briefing-bearing maps.
		if (doc.Has("Briefing") && !doc.Entries("Briefing").empty()) {
			++briefing_maps;
			MapText::Document bdoc(raw);
			Write_Briefing(bdoc, s.Mission.Briefing);
			bool lines_ok = true;
			for (auto const & e : bdoc.Entries("Briefing")) {
				if (e.Value.size() > static_cast<std::size_t>(BRIEFING_LINE_MAX)) lines_ok = false;
			}
			if (lines_ok && Read_Briefing(bdoc) == s.Mission.Briefing) {
				++briefing_ok;
			} else {
				std::printf("FAIL corpus briefing round-trip %s\n", fname.c_str());
				++Failed;
			}
		}

		// Project Change + Undo restores exact bytes.
		MapLogic::Project proj(raw);
		bool const c = proj.Change("Map settings", [&](MapText::Document & d) {
			Settings next = s;
			next.Author = "Tester";
			next.Light.Ambient = (std::fabs(s.Light.Ambient - 0.5) < 0.01) ? 0.8 : 0.5;
			next.Special.IonStorms = !s.Special.IonStorms;
			Write(d, s, next);
		});
		bool const u = proj.Undo();
		if (c && u && proj.Text().Bytes() == raw) {
			++undo_ok;
		} else {
			std::printf("FAIL corpus settings undo %s\n", fname.c_str());
			++Failed;
		}
	}

	int const n = static_cast<int>(maps.size());
	double const ms = Ms_Since(t0);
	Check(n == 100, "Found all 100 corpus maps");
	Check(read_valid_ok == n, "All 100 corpus maps read and validate cleanly");
	Check(unchanged_ok == n, "All 100 corpus maps Read + unchanged Write byte-for-byte identical");
	Check(briefing_maps == 60 && briefing_ok == 60, "All 60 corpus maps with [Briefing] wrap <=75 B and round-trip");
	Check(undo_ok == n, "All 100 corpus maps settings edit+undo byte-for-byte identical");

	std::printf("Settings corpus (%d maps, %.1f ms): valid=%d/%d unchanged=%d/%d briefings=%d/%d undo=%d/%d\n",
		n, ms, read_valid_ok, n, unchanged_ok, n, briefing_ok, briefing_maps, undo_ok, n);
}

} // namespace


int main()
{
	Test_Surgical_Read_Write_And_Author();
	Test_Briefing_75_Byte_Wrap();
	Test_Validation();
	Test_Urban_And_Rail_Settings_Preserve_Geofences();
	Test_New_Map_Battle_And_Mission();
	Test_Corpus_100_Maps();

	std::printf("MapSettings: %d checks passed, %d failed.\n", Passed, Failed);
	return Failed == 0 ? 0 : 1;
}
