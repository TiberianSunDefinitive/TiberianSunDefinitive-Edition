// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapsettings.h"

#include "mapbounds.h"
#include "mapname.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <unordered_set>

namespace MapSettings {

namespace {

// Safe LocalSize margins matching MapClass::Clip_Local_Rect (map.cpp:1075-1078) and shellmapsize.h:27-30.
constexpr int MARGIN_LEFT = 2;
constexpr int MARGIN_RIGHT = 2;
constexpr int MARGIN_TOP = 2;
constexpr int MARGIN_BOTTOM = 6;

constexpr char const * VALID_THEATERS[5] = {
	"TEMPERATE", "SNOW", "PACIFICNW", "TOKYO", "BADLANDS"
};


unsigned char Lower_Ascii(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return (u >= 'A' && u <= 'Z') ? static_cast<unsigned char>(u + ('a' - 'A')) : u;
}


bool Equals_CI(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}


bool Is_Trim_Byte(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return u != 0 && u <= 32;
}


std::string_view Trim(std::string_view s) noexcept
{
	while (!s.empty() && Is_Trim_Byte(s.front())) s.remove_prefix(1);
	while (!s.empty() && Is_Trim_Byte(s.back())) s.remove_suffix(1);
	return s;
}


bool Valid_Single_Line_Value(std::string_view s) noexcept
{
	for (char ch : s) {
		unsigned char const u = static_cast<unsigned char>(ch);
		if (u < 0x20u || u == 0x7Fu || ch == ';') return false;
	}
	return true;
}


// Matches INIClass::Get_Bool (ini.cpp:1790-1812).
bool Parse_Ini_Bool(std::string_view s, bool fallback) noexcept
{
	s = Trim(s);
	if (s.empty()) return fallback;
	switch (Lower_Ascii(s.front())) {
	case 'y':
	case 't':
	case '1':
		return true;
	case 'n':
	case 'f':
	case '0':
		return false;
	default:
		return fallback;
	}
}


int Parse_Atoi(std::string_view s) noexcept
{
	s = Trim(s);
	if (s.empty()) return 0;
	bool neg = false;
	if (s.front() == '-') {
		neg = true;
		s.remove_prefix(1);
	} else if (s.front() == '+') {
		s.remove_prefix(1);
	}
	long long val = 0;
	for (char ch : s) {
		if (ch < '0' || ch > '9') break;
		val = val * 10 + (ch - '0');
		if (val > 2147483648ll) break;
	}
	if (neg) val = -val;
	if (val < std::numeric_limits<int>::min()) return std::numeric_limits<int>::min();
	if (val > std::numeric_limits<int>::max()) return std::numeric_limits<int>::max();
	return static_cast<int>(val);
}


// Matches INIClass::Get_Int (ini.cpp:1327-1346).
int Parse_Ini_Int(std::string_view s, int fallback) noexcept
{
	s = Trim(s);
	if (s.empty()) return fallback;
	if (s.front() == '$') {
		s.remove_prefix(1);
		unsigned int hex = 0;
		auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), hex, 16);
		return (ec == std::errc{} && ptr != s.data()) ? static_cast<int>(hex) : fallback;
	}
	if (Lower_Ascii(s.back()) == 'h') {
		s.remove_suffix(1);
		unsigned int hex = 0;
		auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), hex, 16);
		return (ec == std::errc{} && ptr != s.data()) ? static_cast<int>(hex) : fallback;
	}
	return Parse_Atoi(s);
}


// Matches INIClass::Get_Float (ini.cpp:1551-1570).
double Parse_Ini_Float(std::string_view s, double fallback) noexcept
{
	s = Trim(s);
	if (s.empty()) return fallback;
	std::string buf(s);
	char * end = nullptr;
	double result = std::strtod(buf.c_str(), &end);
	if (end == buf.c_str()) return fallback;
	if (s.find('%') != std::string_view::npos) result *= 0.01;
	return result;
}


bool Get_Bool(MapText::Document const & doc, std::string_view sec, std::string_view key, bool fallback)
{
	auto const raw = doc.Get(sec, key);
	return raw.has_value() ? Parse_Ini_Bool(*raw, fallback) : fallback;
}


// Matches CrowdMath::Mode_From_Name (crowdmath.h:290-303).
CrowdsOverride Parse_Crowds_Override(std::string_view s) noexcept
{
	s = Trim(s);
	if (Equals_CI(s, "None") || Equals_CI(s, "Off") || Equals_CI(s, "No")) return CrowdsOverride::NONE;
	if (Equals_CI(s, "Sparse") || Equals_CI(s, "Low")) return CrowdsOverride::SPARSE;
	if (Equals_CI(s, "Rich") || Equals_CI(s, "High") || Equals_CI(s, "Dense") || Equals_CI(s, "Full")) {
		return CrowdsOverride::RICH;
	}
	return CrowdsOverride::AUTO;
}


// Matches UrbanDirectorMath::Parse_Enabled_Override (urbandirectormath.h:340-355) & INIClass::Get_Bool.
OverrideChoice Parse_Override_Choice(std::string_view s) noexcept
{
	s = Trim(s);
	if (s.empty() || Equals_CI(s, "auto")) return OverrideChoice::AUTO;
	if (Equals_CI(s, "yes") || Equals_CI(s, "true") || Equals_CI(s, "on") || Equals_CI(s, "1")) {
		return OverrideChoice::YES;
	}
	if (Equals_CI(s, "no") || Equals_CI(s, "false") || Equals_CI(s, "off") || Equals_CI(s, "0")) {
		return OverrideChoice::NO;
	}
	return OverrideChoice::AUTO;
}


int Get_Int(MapText::Document const & doc, std::string_view sec, std::string_view key, int fallback)
{
	auto const raw = doc.Get(sec, key);
	return raw.has_value() ? Parse_Ini_Int(*raw, fallback) : fallback;
}


double Get_Float(MapText::Document const & doc, std::string_view sec, std::string_view key, double fallback)
{
	auto const raw = doc.Get(sec, key);
	return raw.has_value() ? Parse_Ini_Float(*raw, fallback) : fallback;
}


std::string Format_Float(double v)
{
	char buf[64];
	std::snprintf(buf, sizeof(buf), "%.6f", static_cast<double>(static_cast<float>(v)));
	return std::string(buf);
}


bool Set_Key(MapText::Document & doc, std::string_view sec, std::string_view key, std::string_view value)
{
	std::string_view const trimmed = Trim(value);
	if (trimmed.empty()) return doc.Remove(sec, key);
	if (auto const cur = doc.Get(sec, key); cur.has_value() && *cur == trimmed) return false;
	doc.Set(sec, key, trimmed);
	return true;
}


char const * Canonical_Theater(std::string_view name) noexcept
{
	std::string_view const t = Trim(name);
	for (char const * known : VALID_THEATERS) {
		if (Equals_CI(t, known)) return known;
	}
	return nullptr;
}


// Converts a (lx, ly) rectangle coordinate inside PlayRect/LocalSize into cell (X, Y) matching
// MapClass::PlayRect_To_Cell_Point (map.cpp:389-394) at odd half-row py = 2*ly + 1 so cells sit strictly
// inside MapBounds::Play_Cells (mapbounds.h:168-175).
MapLand::Place Rect_Point_To_Cell(int map_width, int lx, int ly) noexcept
{
	return MapLand::Place{ly + lx + 1, ly - lx + map_width};
}


std::uint64_t Pack_Place(MapLand::Place p) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(p.Y)) << 32)
		| static_cast<std::uint32_t>(p.X);
}

} // namespace


std::string Read_Briefing(MapText::Document const & doc)
{
	std::vector<MapText::Entry> const entries = doc.Entries("Briefing");
	if (entries.empty()) return {};

	std::size_t approx = entries.size();
	for (MapText::Entry const & e : entries) approx += e.Value.size();

	std::string out;
	out.reserve(approx);
	for (std::size_t i = 0; i < entries.size(); ++i) {
		if (i > 0) out.push_back(' ');
		out.append(entries[i].Value);
	}
	return out;
}


void Write_Briefing(MapText::Document & doc, std::string_view text)
{
	// Normalize line breaks and control whitespace (<= 32) to spaces, matching INIClass::Put_TextBlock (ini.cpp:1179).
	std::string clean;
	clean.reserve(text.size());
	for (char ch : text) {
		unsigned char const u = static_cast<unsigned char>(ch);
		if (u == 0) break;
		if (u <= 32) {
			clean.push_back(' ');
		} else {
			clean.push_back(ch);
		}
	}

	std::string_view view = Trim(clean);
	doc.Remove_Section("Briefing");
	if (view.empty()) return;

	std::size_t pos = 0;
	int index = 1;
	while (pos < view.size()) {
		while (pos < view.size() && view[pos] == ' ') ++pos;
		if (pos >= view.size()) break;

		std::size_t const rem = view.size() - pos;
		std::size_t take = rem;
		if (rem > static_cast<std::size_t>(BRIEFING_LINE_MAX)) {
			// Scan backward from 75 bytes to find a word boundary (ini.cpp:1174-1186).
			std::size_t cut = static_cast<std::size_t>(BRIEFING_LINE_MAX);
			while (cut > 0 && view[pos + cut] != ' ') --cut;
			take = (cut == 0) ? static_cast<std::size_t>(BRIEFING_LINE_MAX) : cut;
		}

		std::string_view line = Trim(view.substr(pos, take));
		if (!line.empty()) {
			doc.Set("Briefing", std::to_string(index++), line);
		}
		pos += take;
	}
}


Settings Read(MapText::Document const & doc)
{
	Settings s;

	s.Name = doc.Get("Basic", "Name").value_or(std::string{});
	s.Author = doc.Get("Basic", "Author").value_or(std::string{});
	s.Theater = doc.Get("Map", "Theater").value_or(std::string("TEMPERATE"));

	// Matches ScenarioClass::Reset (scenario.cpp:432) and Read_INI (scenario.cpp:5929).
	s.MultiplayerOnly = Get_Bool(doc, "Basic", "MultiplayerOnly", false);
	s.RequiredAddOn = Get_Int(doc, "Basic", "RequiredAddOn", 0);

	if (auto const v = doc.Get("Basic", "MinPlayer")) s.MinPlayer = Parse_Ini_Int(*v, 0);
	else if (auto const mv = doc.Get("Multiplay", "MinPlayers")) s.MinPlayer = Parse_Ini_Int(*mv, 0);

	if (auto const v = doc.Get("Basic", "MaxPlayer")) s.MaxPlayer = Parse_Ini_Int(*v, 0);
	else if (auto const mv = doc.Get("Multiplay", "MaxPlayers")) s.MaxPlayer = Parse_Ini_Int(*mv, 0);

	if (auto const v = doc.Get("Basic", "GameMode")) s.GameMode = *v;
	else if (auto const mv = doc.Get("Multiplay", "GameMode")) s.GameMode = *mv;

	// [Basic] world & growth flags (scenario.cpp:421-462, 5912-5960).
	s.Basic.TiberiumGrowthEnabled = Get_Bool(doc, "Basic", "TiberiumGrowthEnabled", s.Basic.TiberiumGrowthEnabled);
	s.Basic.VeinGrowthEnabled = Get_Bool(doc, "Basic", "VeinGrowthEnabled", s.Basic.VeinGrowthEnabled);
	s.Basic.IceGrowthEnabled = Get_Bool(doc, "Basic", "IceGrowthEnabled", s.Basic.IceGrowthEnabled);
	s.Basic.IceDestructionEnabled = Get_Bool(doc, "Basic", "IceDestructionEnabled", s.Basic.IceDestructionEnabled);
	s.Basic.TiberiumDeathToVisceroid = Get_Bool(doc, "Basic", "TiberiumDeathToVisceroid", s.Basic.TiberiumDeathToVisceroid);
	s.Basic.FreeRadar = Get_Bool(doc, "Basic", "FreeRadar", s.Basic.FreeRadar);
	s.Basic.IgnoreGlobalAITriggers = Get_Bool(doc, "Basic", "IgnoreGlobalAITriggers", s.Basic.IgnoreGlobalAITriggers);
	s.Basic.UseMPAIBaseNodes = Get_Bool(doc, "Basic", "UseMPAIBaseNodes", s.Basic.UseMPAIBaseNodes);
	s.Basic.TruckCrate = Get_Bool(doc, "Basic", "TruckCrate", s.Basic.TruckCrate);
	s.Basic.TrainCrate = Get_Bool(doc, "Basic", "TrainCrate", s.Basic.TrainCrate);

	// [SpecialFlags] (special.cpp:74-204).
	s.Special.TiberiumGrows = Get_Bool(doc, "SpecialFlags", "TiberiumGrows", s.Special.TiberiumGrows);
	s.Special.TiberiumSpreads = Get_Bool(doc, "SpecialFlags", "TiberiumSpreads", s.Special.TiberiumSpreads);
	s.Special.TiberiumExplosive = Get_Bool(doc, "SpecialFlags", "TiberiumExplosive", s.Special.TiberiumExplosive);
	s.Special.DestroyableBridges = Get_Bool(doc, "SpecialFlags", "DestroyableBridges", s.Special.DestroyableBridges);
	s.Special.MCVDeploy = Get_Bool(doc, "SpecialFlags", "MCVDeploy", s.Special.MCVDeploy);
	s.Special.InitialVeteran = Get_Bool(doc, "SpecialFlags", "InitialVeteran", s.Special.InitialVeteran);
	s.Special.FixedAlliance = Get_Bool(doc, "SpecialFlags", "FixedAlliance", s.Special.FixedAlliance);
	s.Special.HarvesterImmune = Get_Bool(doc, "SpecialFlags", "HarvesterImmune", s.Special.HarvesterImmune);
	s.Special.FogOfWar = Get_Bool(doc, "SpecialFlags", "FogOfWar", s.Special.FogOfWar);
	s.Special.Shroud = Get_Bool(doc, "SpecialFlags", "Shroud", s.Special.Shroud);
	s.Special.Inert = Get_Bool(doc, "SpecialFlags", "Inert", s.Special.Inert);
	s.Special.IonStorms = Get_Bool(doc, "SpecialFlags", "IonStorms", s.Special.IonStorms);
	s.Special.Meteorites = Get_Bool(doc, "SpecialFlags", "Meteorites", s.Special.Meteorites);
	s.Special.Visceroids = Get_Bool(doc, "SpecialFlags", "Visceroids", s.Special.Visceroids);

	// [Lighting] (scenario.cpp:5973-5995).
	s.Light.Ambient = Get_Float(doc, "Lighting", "Ambient", s.Light.Ambient);
	s.Light.Red = Get_Float(doc, "Lighting", "Red", s.Light.Red);
	s.Light.Green = Get_Float(doc, "Lighting", "Green", s.Light.Green);
	s.Light.Blue = Get_Float(doc, "Lighting", "Blue", s.Light.Blue);
	s.Light.Ground = Get_Float(doc, "Lighting", "Ground", s.Light.Ground);
	s.Light.Level = Get_Float(doc, "Lighting", "Level", s.Light.Level);

	auto const ion_amb = doc.Get("Lighting", "IonAmbient");
	auto const ion_r = doc.Get("Lighting", "IonRed");
	auto const ion_g = doc.Get("Lighting", "IonGreen");
	auto const ion_b = doc.Get("Lighting", "IonBlue");
	auto const ion_gnd = doc.Get("Lighting", "IonGround");
	auto const ion_lvl = doc.Get("Lighting", "IonLevel");

	s.Light.HasIonKeys = ion_amb.has_value() || ion_r.has_value() || ion_g.has_value()
		|| ion_b.has_value() || ion_gnd.has_value() || ion_lvl.has_value();

	s.Light.IonAmbient = ion_amb.has_value() ? Parse_Ini_Float(*ion_amb, s.Light.Ambient) : s.Light.Ambient;
	s.Light.IonRed = ion_r.has_value() ? Parse_Ini_Float(*ion_r, s.Light.Red) : s.Light.Red;
	s.Light.IonGreen = ion_g.has_value() ? Parse_Ini_Float(*ion_g, s.Light.Green) : s.Light.Green;
	s.Light.IonBlue = ion_b.has_value() ? Parse_Ini_Float(*ion_b, s.Light.Blue) : s.Light.Blue;
	s.Light.IonGround = ion_gnd.has_value() ? Parse_Ini_Float(*ion_gnd, s.Light.Ground) : s.Light.Ground;
	s.Light.IonLevel = ion_lvl.has_value() ? Parse_Ini_Float(*ion_lvl, s.Light.Level) : s.Light.Level;

	// Mission [Basic] & [Briefing] fields (scenario.cpp:5912-5960).
	s.Mission.Player = doc.Get("Basic", "Player").value_or(std::string{});
	s.Mission.SpeechSide = doc.Get("Basic", "SpeechSide").value_or(std::string{});
	s.Mission.SidebarSide = doc.Get("Basic", "SidebarSide").value_or(std::string{});
	s.Mission.Theme = doc.Get("Basic", "Theme").value_or(std::string{});
	s.Mission.Briefing = Read_Briefing(doc);

	s.Mission.Intro = doc.Get("Basic", "Intro").value_or(std::string{});
	s.Mission.Brief = doc.Get("Basic", "Brief").value_or(std::string{});
	s.Mission.Win = doc.Get("Basic", "Win").value_or(std::string{});
	s.Mission.Lose = doc.Get("Basic", "Lose").value_or(std::string{});
	s.Mission.Action = doc.Get("Basic", "Action").value_or(std::string{});
	s.Mission.PostScore = doc.Get("Basic", "PostScore").value_or(std::string{});
	s.Mission.PreMapSelect = doc.Get("Basic", "PreMapSelect").value_or(std::string{});

	s.Mission.NextScenario = doc.Get("Basic", "NextScenario").value_or(std::string{});
	s.Mission.AltNextScenario = doc.Get("Basic", "AltNextScenario").value_or(std::string{});

	s.Mission.EndOfGame = Get_Bool(doc, "Basic", "EndOfGame", s.Mission.EndOfGame);
	s.Mission.SkipScore = Get_Bool(doc, "Basic", "SkipScore", s.Mission.SkipScore);
	s.Mission.OneTimeOnly = Get_Bool(doc, "Basic", "OneTimeOnly", s.Mission.OneTimeOnly);
	s.Mission.SkipMapSelect = Get_Bool(doc, "Basic", "SkipMapSelect", s.Mission.SkipMapSelect);
	s.Mission.TimerInherit = Get_Bool(doc, "Basic", "TimerInherit", s.Mission.TimerInherit);
	s.Mission.FillSilos = Get_Bool(doc, "Basic", "FillSilos", s.Mission.FillSilos);

	s.Mission.CarryOverMoney = Get_Float(doc, "Basic", "CarryOverMoney", s.Mission.CarryOverMoney);
	s.Mission.CarryOverCap = Get_Int(doc, "Basic", "CarryOverCap", s.Mission.CarryOverCap);
	s.Mission.StartingDropships = Get_Int(doc, "Basic", "StartingDropships", s.Mission.StartingDropships);
	s.Mission.HomeCell = Get_Int(doc, "Basic", "HomeCell", s.Mission.HomeCell);
	s.Mission.AltHomeCell = Get_Int(doc, "Basic", "AltHomeCell", s.Mission.AltHomeCell);
	s.Mission.Percent = Get_Int(doc, "Basic", "Percent", s.Mission.Percent);
	s.Mission.InitTime = Get_Int(doc, "Basic", "InitTime", s.Mission.InitTime);

	// [UrbanDirector] CrowdMode= overrides [Weather] Crowds= / [Basic] Crowds= (matching UrbanDirector runtime precedence);
	// [UrbanDirector] Enabled=, [RailTraffic] Enabled= / BrakeForHeavy=, [RoadTraffic] Enabled= / Responders=.
	CrowdsOverride ud_crowd = CrowdsOverride::AUTO;
	if (auto const ud = doc.Get("UrbanDirector", "CrowdMode")) ud_crowd = Parse_Crowds_Override(*ud);
	if (ud_crowd != CrowdsOverride::AUTO) s.Urban.Crowds = ud_crowd;
	else if (auto const v = doc.Get("Weather", "Crowds")) s.Urban.Crowds = Parse_Crowds_Override(*v);
	else if (auto const bv = doc.Get("Basic", "Crowds")) s.Urban.Crowds = Parse_Crowds_Override(*bv);

	if (auto const v = doc.Get("UrbanDirector", "Enabled")) s.Urban.UrbanDirector = Parse_Override_Choice(*v);
	if (auto const v = doc.Get("RailTraffic", "Enabled")) s.Urban.RailTraffic = Parse_Override_Choice(*v);
	if (auto const v = doc.Get("RailTraffic", "BrakeForHeavy")) s.Urban.BrakeForHeavy = Parse_Override_Choice(*v);
	if (auto const v = doc.Get("RoadTraffic", "Enabled")) s.Urban.RoadTraffic = Parse_Override_Choice(*v);
	if (auto const v = doc.Get("RoadTraffic", "Responders")) s.Urban.RoadResponders = Parse_Override_Choice(*v);

	s.IsMissionMap = !s.MultiplayerOnly || (doc.Has("Houses") && !doc.Entries("Houses").empty());
	return s;
}


bool Write(MapText::Document & doc, Settings const & before, Settings const & after)
{
	bool changed = false;

	auto put_str = [&](std::string_view sec, std::string_view key, std::string const & b, std::string const & a) {
		if (b != a) changed |= Set_Key(doc, sec, key, a);
	};
	auto put_bool = [&](std::string_view sec, std::string_view key, bool b, bool a) {
		if (b != a) changed |= Set_Key(doc, sec, key, a ? "yes" : "no");
	};
	auto put_int = [&](std::string_view sec, std::string_view key, int b, int a) {
		if (b != a) changed |= Set_Key(doc, sec, key, std::to_string(a));
	};
	auto put_float = [&](std::string_view sec, std::string_view key, double b, double a) {
		if (b != a) changed |= Set_Key(doc, sec, key, Format_Float(a));
	};

	// Never alter [Map] Theater.
	if (before.Name != after.Name) {
		auto const encoded = MapName::Encode_Title(after.Name);
		changed |= Set_Key(doc, "Basic", "Name", encoded.has_value() ? std::string_view(*encoded) : Trim(after.Name));
	}

	// Author: omitted when empty, removed when cleared.
	if (before.Author != after.Author) {
		std::string_view const trimmed = Trim(after.Author);
		if (trimmed.empty()) {
			changed |= doc.Remove("Basic", "Author");
		} else {
			changed |= Set_Key(doc, "Basic", "Author", trimmed);
		}
	}

	if (before.MultiplayerOnly != after.MultiplayerOnly) {
		changed |= Set_Key(doc, "Basic", "MultiplayerOnly", after.MultiplayerOnly ? "1" : "0");
	}
	put_int("Basic", "RequiredAddOn", before.RequiredAddOn, after.RequiredAddOn);

	bool const has_mp = doc.Has("Multiplay");
	if (before.MinPlayer != after.MinPlayer) {
		if (after.MinPlayer <= 0) {
			changed |= doc.Remove("Basic", "MinPlayer");
			if (has_mp) changed |= doc.Remove("Multiplay", "MinPlayers");
		} else {
			std::string const v = std::to_string(after.MinPlayer);
			changed |= Set_Key(doc, "Basic", "MinPlayer", v);
			if (has_mp) changed |= Set_Key(doc, "Multiplay", "MinPlayers", v);
		}
	}
	if (before.MaxPlayer != after.MaxPlayer) {
		if (after.MaxPlayer <= 0) {
			changed |= doc.Remove("Basic", "MaxPlayer");
			if (has_mp) changed |= doc.Remove("Multiplay", "MaxPlayers");
		} else {
			std::string const v = std::to_string(after.MaxPlayer);
			changed |= Set_Key(doc, "Basic", "MaxPlayer", v);
			if (has_mp) changed |= Set_Key(doc, "Multiplay", "MaxPlayers", v);
		}
	}
	if (before.GameMode != after.GameMode) {
		std::string_view const gm = Trim(after.GameMode);
		if (gm.empty()) {
			changed |= doc.Remove("Basic", "GameMode");
			if (has_mp) changed |= doc.Remove("Multiplay", "GameMode");
		} else {
			changed |= Set_Key(doc, "Basic", "GameMode", gm);
			if (has_mp && doc.Get("Multiplay", "GameMode").has_value()) {
				changed |= Set_Key(doc, "Multiplay", "GameMode", gm);
			}
		}
	}

	// [Basic] flags.
	put_bool("Basic", "TiberiumGrowthEnabled", before.Basic.TiberiumGrowthEnabled, after.Basic.TiberiumGrowthEnabled);
	put_bool("Basic", "VeinGrowthEnabled", before.Basic.VeinGrowthEnabled, after.Basic.VeinGrowthEnabled);
	put_bool("Basic", "IceGrowthEnabled", before.Basic.IceGrowthEnabled, after.Basic.IceGrowthEnabled);
	put_bool("Basic", "IceDestructionEnabled", before.Basic.IceDestructionEnabled, after.Basic.IceDestructionEnabled);
	put_bool("Basic", "TiberiumDeathToVisceroid", before.Basic.TiberiumDeathToVisceroid, after.Basic.TiberiumDeathToVisceroid);
	put_bool("Basic", "FreeRadar", before.Basic.FreeRadar, after.Basic.FreeRadar);
	put_bool("Basic", "IgnoreGlobalAITriggers", before.Basic.IgnoreGlobalAITriggers, after.Basic.IgnoreGlobalAITriggers);
	put_bool("Basic", "UseMPAIBaseNodes", before.Basic.UseMPAIBaseNodes, after.Basic.UseMPAIBaseNodes);
	put_bool("Basic", "TruckCrate", before.Basic.TruckCrate, after.Basic.TruckCrate);
	put_bool("Basic", "TrainCrate", before.Basic.TrainCrate, after.Basic.TrainCrate);

	// [SpecialFlags].
	put_bool("SpecialFlags", "TiberiumGrows", before.Special.TiberiumGrows, after.Special.TiberiumGrows);
	put_bool("SpecialFlags", "TiberiumSpreads", before.Special.TiberiumSpreads, after.Special.TiberiumSpreads);
	put_bool("SpecialFlags", "TiberiumExplosive", before.Special.TiberiumExplosive, after.Special.TiberiumExplosive);
	put_bool("SpecialFlags", "DestroyableBridges", before.Special.DestroyableBridges, after.Special.DestroyableBridges);
	put_bool("SpecialFlags", "MCVDeploy", before.Special.MCVDeploy, after.Special.MCVDeploy);
	put_bool("SpecialFlags", "InitialVeteran", before.Special.InitialVeteran, after.Special.InitialVeteran);
	put_bool("SpecialFlags", "FixedAlliance", before.Special.FixedAlliance, after.Special.FixedAlliance);
	put_bool("SpecialFlags", "HarvesterImmune", before.Special.HarvesterImmune, after.Special.HarvesterImmune);
	put_bool("SpecialFlags", "FogOfWar", before.Special.FogOfWar, after.Special.FogOfWar);
	put_bool("SpecialFlags", "Shroud", before.Special.Shroud, after.Special.Shroud);
	put_bool("SpecialFlags", "Inert", before.Special.Inert, after.Special.Inert);
	put_bool("SpecialFlags", "IonStorms", before.Special.IonStorms, after.Special.IonStorms);
	put_bool("SpecialFlags", "Meteorites", before.Special.Meteorites, after.Special.Meteorites);
	put_bool("SpecialFlags", "Visceroids", before.Special.Visceroids, after.Special.Visceroids);

	// [Lighting].
	put_float("Lighting", "Ambient", before.Light.Ambient, after.Light.Ambient);
	put_float("Lighting", "Red", before.Light.Red, after.Light.Red);
	put_float("Lighting", "Green", before.Light.Green, after.Light.Green);
	put_float("Lighting", "Blue", before.Light.Blue, after.Light.Blue);
	put_float("Lighting", "Ground", before.Light.Ground, after.Light.Ground);
	put_float("Lighting", "Level", before.Light.Level, after.Light.Level);

	if (before.Light.HasIonKeys && !after.Light.HasIonKeys) {
		changed |= doc.Remove("Lighting", "IonAmbient");
		changed |= doc.Remove("Lighting", "IonRed");
		changed |= doc.Remove("Lighting", "IonGreen");
		changed |= doc.Remove("Lighting", "IonBlue");
		changed |= doc.Remove("Lighting", "IonGround");
		changed |= doc.Remove("Lighting", "IonLevel");
	} else if (!before.Light.HasIonKeys && after.Light.HasIonKeys) {
		changed |= Set_Key(doc, "Lighting", "IonAmbient", Format_Float(after.Light.IonAmbient));
		changed |= Set_Key(doc, "Lighting", "IonRed", Format_Float(after.Light.IonRed));
		changed |= Set_Key(doc, "Lighting", "IonGreen", Format_Float(after.Light.IonGreen));
		changed |= Set_Key(doc, "Lighting", "IonBlue", Format_Float(after.Light.IonBlue));
		changed |= Set_Key(doc, "Lighting", "IonGround", Format_Float(after.Light.IonGround));
		changed |= Set_Key(doc, "Lighting", "IonLevel", Format_Float(after.Light.IonLevel));
	} else {
		put_float("Lighting", "IonAmbient", before.Light.IonAmbient, after.Light.IonAmbient);
		put_float("Lighting", "IonRed", before.Light.IonRed, after.Light.IonRed);
		put_float("Lighting", "IonGreen", before.Light.IonGreen, after.Light.IonGreen);
		put_float("Lighting", "IonBlue", before.Light.IonBlue, after.Light.IonBlue);
		put_float("Lighting", "IonGround", before.Light.IonGround, after.Light.IonGround);
		put_float("Lighting", "IonLevel", before.Light.IonLevel, after.Light.IonLevel);
	}

	// Mission [Basic] & [Briefing].
	put_str("Basic", "Player", before.Mission.Player, after.Mission.Player);
	put_str("Basic", "SpeechSide", before.Mission.SpeechSide, after.Mission.SpeechSide);
	put_str("Basic", "SidebarSide", before.Mission.SidebarSide, after.Mission.SidebarSide);
	put_str("Basic", "Theme", before.Mission.Theme, after.Mission.Theme);

	if (before.Mission.Briefing != after.Mission.Briefing) {
		bool const had_section = doc.Has("Briefing");
		auto const old_entries = doc.Entries("Briefing");
		Write_Briefing(doc, after.Mission.Briefing);
		if (had_section != doc.Has("Briefing") || old_entries != doc.Entries("Briefing")) {
			changed = true;
		}
	}

	put_str("Basic", "Intro", before.Mission.Intro, after.Mission.Intro);
	put_str("Basic", "Brief", before.Mission.Brief, after.Mission.Brief);
	put_str("Basic", "Win", before.Mission.Win, after.Mission.Win);
	put_str("Basic", "Lose", before.Mission.Lose, after.Mission.Lose);
	put_str("Basic", "Action", before.Mission.Action, after.Mission.Action);
	put_str("Basic", "PostScore", before.Mission.PostScore, after.Mission.PostScore);
	put_str("Basic", "PreMapSelect", before.Mission.PreMapSelect, after.Mission.PreMapSelect);

	put_str("Basic", "NextScenario", before.Mission.NextScenario, after.Mission.NextScenario);
	put_str("Basic", "AltNextScenario", before.Mission.AltNextScenario, after.Mission.AltNextScenario);

	put_bool("Basic", "EndOfGame", before.Mission.EndOfGame, after.Mission.EndOfGame);
	put_bool("Basic", "SkipScore", before.Mission.SkipScore, after.Mission.SkipScore);
	put_bool("Basic", "OneTimeOnly", before.Mission.OneTimeOnly, after.Mission.OneTimeOnly);
	put_bool("Basic", "SkipMapSelect", before.Mission.SkipMapSelect, after.Mission.SkipMapSelect);
	put_bool("Basic", "TimerInherit", before.Mission.TimerInherit, after.Mission.TimerInherit);
	put_bool("Basic", "FillSilos", before.Mission.FillSilos, after.Mission.FillSilos);

	put_float("Basic", "CarryOverMoney", before.Mission.CarryOverMoney, after.Mission.CarryOverMoney);
	put_int("Basic", "CarryOverCap", before.Mission.CarryOverCap, after.Mission.CarryOverCap);
	put_int("Basic", "StartingDropships", before.Mission.StartingDropships, after.Mission.StartingDropships);
	put_int("Basic", "HomeCell", before.Mission.HomeCell, after.Mission.HomeCell);
	put_int("Basic", "AltHomeCell", before.Mission.AltHomeCell, after.Mission.AltHomeCell);
	put_int("Basic", "Percent", before.Mission.Percent, after.Mission.Percent);
	put_int("Basic", "InitTime", before.Mission.InitTime, after.Mission.InitTime);

	// [Weather] Crowds= (clearing shadowing [UrbanDirector] CrowdMode= on edit),
	// [UrbanDirector] Enabled=, [RailTraffic] Enabled= / BrakeForHeavy=, [RoadTraffic] Enabled= / Responders= (diff-only).
	if (before.Urban.Crowds != after.Urban.Crowds) {
		changed |= doc.Remove("UrbanDirector", "CrowdMode");
		switch (after.Urban.Crowds) {
		case CrowdsOverride::NONE:
			changed |= Set_Key(doc, "Weather", "Crowds", "None");
			break;
		case CrowdsOverride::SPARSE:
			changed |= Set_Key(doc, "Weather", "Crowds", "Sparse");
			break;
		case CrowdsOverride::RICH:
			changed |= Set_Key(doc, "Weather", "Crowds", "Rich");
			break;
		case CrowdsOverride::AUTO:
		default:
			changed |= doc.Remove("Weather", "Crowds");
			changed |= doc.Remove("Basic", "Crowds");
			break;
		}
	}

	auto put_override = [&](std::string_view sec, std::string_view key, OverrideChoice b, OverrideChoice a) {
		if (b == a) return;
		switch (a) {
		case OverrideChoice::YES:
			changed |= Set_Key(doc, sec, key, "yes");
			break;
		case OverrideChoice::NO:
			changed |= Set_Key(doc, sec, key, "no");
			break;
		case OverrideChoice::AUTO:
		default:
			changed |= doc.Remove(sec, key);
			break;
		}
	};
	put_override("UrbanDirector", "Enabled", before.Urban.UrbanDirector, after.Urban.UrbanDirector);
	put_override("RailTraffic", "Enabled", before.Urban.RailTraffic, after.Urban.RailTraffic);
	put_override("RailTraffic", "BrakeForHeavy", before.Urban.BrakeForHeavy, after.Urban.BrakeForHeavy);
	put_override("RoadTraffic", "Enabled", before.Urban.RoadTraffic, after.Urban.RoadTraffic);
	put_override("RoadTraffic", "Responders", before.Urban.RoadResponders, after.Urban.RoadResponders);

	return changed;
}


std::string Validate(Settings const & settings)
{
	if (Trim(settings.Name).empty()) {
		return "Enter a map name.";
	}
	if (!MapName::Encode_Title(settings.Name).has_value()) {
		return "Map name must be 1 to 43 valid characters with no semicolons.";
	}

	std::string_view const author = Trim(settings.Author);
	if (!author.empty()) {
		if (author.size() > static_cast<std::size_t>(MAX_AUTHOR_BYTES)) {
			return "Author name can be at most 64 characters.";
		}
		if (!Valid_Single_Line_Value(author)) {
			return "Author name cannot contain semicolons or control characters.";
		}
	}

	if (settings.RequiredAddOn < 0 || settings.RequiredAddOn > 1) {
		return "Required add-on must be Tiberian Sun or Firestorm.";
	}
	if (settings.MinPlayer < 0 || settings.MinPlayer > 8) {
		return "Minimum players must be between 0 and 8.";
	}
	if (settings.MaxPlayer < 0 || settings.MaxPlayer > 8) {
		return "Maximum players must be between 0 and 8.";
	}
	if (settings.MinPlayer > 0 && settings.MaxPlayer > 0 && settings.MinPlayer > settings.MaxPlayer) {
		return "Minimum players cannot exceed maximum players.";
	}
	if (!settings.GameMode.empty() && !Valid_Single_Line_Value(settings.GameMode)) {
		return "Game mode cannot contain semicolons or control characters.";
	}

	auto bad_color = [](double v) noexcept { return !std::isfinite(v) || v < 0.0 || v > 10.0; };
	auto bad_ground = [](double v) noexcept { return !std::isfinite(v) || v < -2.0 || v > 2.0; };
	auto bad_level = [](double v) noexcept { return !std::isfinite(v) || v < -1.0 || v > 1.0; };

	if (bad_color(settings.Light.Ambient) || bad_color(settings.Light.Red)
		|| bad_color(settings.Light.Green) || bad_color(settings.Light.Blue)) {
		return "Normal lighting values must be between 0 and 10.";
	}
	if (bad_ground(settings.Light.Ground) || bad_level(settings.Light.Level)) {
		return "Normal ground or level lighting is out of range.";
	}
	if (settings.Light.HasIonKeys) {
		if (bad_color(settings.Light.IonAmbient) || bad_color(settings.Light.IonRed)
			|| bad_color(settings.Light.IonGreen) || bad_color(settings.Light.IonBlue)) {
			return "Storm lighting values must be between 0 and 10.";
		}
		if (bad_ground(settings.Light.IonGround) || bad_level(settings.Light.IonLevel)) {
			return "Storm ground or level lighting is out of range.";
		}
	}

	if (settings.Mission.Briefing.size() >= static_cast<std::size_t>(MAX_BRIEFING_BYTES)) {
		return "Briefing text can be at most 1023 characters.";
	}
	if (settings.Mission.Briefing.find(';') != std::string::npos) {
		return "Briefing text cannot contain semicolons.";
	}
	if (!std::isfinite(settings.Mission.CarryOverMoney) || settings.Mission.CarryOverMoney < 0.0 || settings.Mission.CarryOverMoney > 1.0) {
		return "Carry-over money must be between 0 and 1.";
	}
	if (settings.Mission.CarryOverCap < 0) {
		return "Carry-over cap cannot be negative.";
	}
	if (settings.Mission.StartingDropships < 0 || settings.Mission.StartingDropships > 3) {
		return "Starting dropships must be between 0 and 3.";
	}
	if (settings.Mission.HomeCell < -1 || settings.Mission.HomeCell >= 32767
		|| settings.Mission.AltHomeCell < -1 || settings.Mission.AltHomeCell >= 32767) {
		return "Home waypoint number is out of range.";
	}
	if (settings.Mission.Percent < 0 || settings.Mission.Percent > 100) {
		return "Percent must be between 0 and 100.";
	}
	if (settings.Mission.InitTime < 0) {
		return "Initial time cannot be negative.";
	}
	if (static_cast<int>(settings.Urban.Crowds) > static_cast<int>(CrowdsOverride::RICH)) {
		return "Urban crowds setting is out of range.";
	}
	if (static_cast<int>(settings.Urban.UrbanDirector) > static_cast<int>(OverrideChoice::NO)
		|| static_cast<int>(settings.Urban.RailTraffic) > static_cast<int>(OverrideChoice::NO)
		|| static_cast<int>(settings.Urban.BrakeForHeavy) > static_cast<int>(OverrideChoice::NO)
		|| static_cast<int>(settings.Urban.RoadTraffic) > static_cast<int>(OverrideChoice::NO)
		|| static_cast<int>(settings.Urban.RoadResponders) > static_cast<int>(OverrideChoice::NO)) {
		return "Urban, road, or rail traffic override is out of range.";
	}

	for (std::string const * field : {
		&settings.Mission.Player, &settings.Mission.SpeechSide, &settings.Mission.SidebarSide,
		&settings.Mission.Theme, &settings.Mission.Intro, &settings.Mission.Brief,
		&settings.Mission.Win, &settings.Mission.Lose, &settings.Mission.Action,
		&settings.Mission.PostScore, &settings.Mission.PreMapSelect,
		&settings.Mission.NextScenario, &settings.Mission.AltNextScenario
	}) {
		if (!field->empty() && !Valid_Single_Line_Value(*field)) {
			return "Mission text fields cannot contain semicolons or control characters.";
		}
	}

	return {};
}


// =============================================================================
// Blank new map creation
// =============================================================================

std::string Validate_New_Map(NewMapSpec const & spec)
{
	if (Trim(spec.Title).empty()) {
		return "Enter a map name.";
	}
	if (!MapName::Encode_Title(spec.Title).has_value()) {
		return "Map name must be 1 to 43 valid characters with no semicolons.";
	}
	if (MapName::File_Name(spec.Title).empty()) {
		return "Map name cannot be used as a file name.";
	}

	std::string_view const author = Trim(spec.Author);
	if (!author.empty()) {
		if (author.size() > static_cast<std::size_t>(MAX_AUTHOR_BYTES)) {
			return "Author name can be at most 64 characters.";
		}
		if (!Valid_Single_Line_Value(author)) {
			return "Author name cannot contain semicolons or control characters.";
		}
	}

	if (spec.Width < MIN_NEW_WIDTH) {
		return "Width must be at least " + std::to_string(MIN_NEW_WIDTH) + ".";
	}
	if (spec.Height < MIN_NEW_HEIGHT) {
		return "Height must be at least " + std::to_string(MIN_NEW_HEIGHT) + ".";
	}
	if (spec.Width + spec.Height > MAX_SIZE_SUM) {
		return "Width and height together can be at most " + std::to_string(MAX_SIZE_SUM) + ".";
	}
	if (Canonical_Theater(spec.Theater) == nullptr) {
		return "Choose a valid theater.";
	}
	if (spec.FillHeight < 0 || spec.FillHeight > 12) {
		return "Ground height must be between 0 and 12.";
	}
	if (spec.Kind == MapKind::BATTLE && (spec.Players < 2 || spec.Players > 8)) {
		return "Players must be between 2 and 8.";
	}
	return {};
}


std::vector<MapLand::Place> Default_Start_Positions(int width, int height, int players)
{
	std::vector<MapLand::Place> out;
	if (!MapLand::Size_Fits(width, height) || width < MIN_NEW_WIDTH || height < MIN_NEW_HEIGHT || players <= 0) {
		return out;
	}
	int const count = std::min(players, 8);
	int const local_x = MARGIN_LEFT;
	int const local_y = MARGIN_TOP;
	int const local_w = width - MARGIN_LEFT - MARGIN_RIGHT;
	int const local_h = height - MARGIN_TOP - MARGIN_BOTTOM;
	if (local_w < 2 || local_h < 2) return out;

	MapBounds::CellArea const area = MapBounds::Play_Cells(width, local_x, local_y, local_w, local_h);

	int const min_lx = local_x + 1;
	int const max_lx = local_x + local_w - 2;
	int const min_ly = local_y + 1;
	int const max_ly = local_y + local_h - 2;

	int const inset_x = std::clamp(local_w / 5, 1, std::max(1, (max_lx - min_lx) / 3));
	int const inset_y = std::clamp(local_h / 5, 1, std::max(1, (max_ly - min_ly) / 3));
	double const cx = 0.5 * static_cast<double>(min_lx + max_lx);
	double const cy = 0.5 * static_cast<double>(min_ly + max_ly);
	double const rx = std::max(1.0, 0.5 * static_cast<double>(max_lx - min_lx) - static_cast<double>(inset_x));
	double const ry = std::max(1.0, 0.5 * static_cast<double>(max_ly - min_ly) - static_cast<double>(inset_y));

	constexpr double PI = 3.14159265358979323846;
	std::unordered_set<std::uint64_t> used;
	out.reserve(static_cast<std::size_t>(count));

	auto is_valid_start = [&](MapLand::Place p) noexcept {
		return MapLand::In_Map(width, height, p.X, p.Y) && MapBounds::Sides_Past(area, p.X, p.Y) == 0;
	};

	for (int i = 0; i < count; ++i) {
		double const angle = -0.75 * PI + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(count);
		int const lx = std::clamp(static_cast<int>(std::lround(cx + rx * std::cos(angle))), min_lx, max_lx);
		int const ly = std::clamp(static_cast<int>(std::lround(cy + ry * std::sin(angle))), min_ly, max_ly);

		MapLand::Place best = Rect_Point_To_Cell(width, lx, ly);
		if (!is_valid_start(best) || used.find(Pack_Place(best)) != used.end()) {
			bool found = false;
			for (int rad = 1; rad <= std::max(local_w, local_h) && !found; ++rad) {
				for (int dy = -rad; dy <= rad && !found; ++dy) {
					for (int dx = -rad; dx <= rad && !found; ++dx) {
						if (std::abs(dx) != rad && std::abs(dy) != rad) continue;
						int const nlx = std::clamp(lx + dx, min_lx, max_lx);
						int const nly = std::clamp(ly + dy, min_ly, max_ly);
						MapLand::Place const cand = Rect_Point_To_Cell(width, nlx, nly);
						if (is_valid_start(cand) && used.find(Pack_Place(cand)) == used.end()) {
							best = cand;
							found = true;
						}
					}
				}
			}
		}

		used.insert(Pack_Place(best));
		out.push_back(best);
	}
	return out;
}


bool Build_New_Map(NewMapSpec const & spec, std::string & out_bytes, std::string & out_error)
{
	out_bytes.clear();
	out_error = Validate_New_Map(spec);
	if (!out_error.empty()) return false;

	auto const encoded_title = MapName::Encode_Title(spec.Title);
	char const * const theater = Canonical_Theater(spec.Theater);
	if (!encoded_title.has_value() || theater == nullptr) {
		out_error = "Invalid map name or theater.";
		return false;
	}

	MapLand::Land land;
	if (!land.Create(spec.Width, spec.Height, theater, 0, static_cast<std::int8_t>(spec.FillHeight))) {
		out_error = "Map dimensions are outside the engine limit.";
		return false;
	}

	MapLand::Rect const local{
		MARGIN_LEFT,
		MARGIN_TOP,
		spec.Width - MARGIN_LEFT - MARGIN_RIGHT,
		spec.Height - MARGIN_TOP - MARGIN_BOTTOM
	};
	land.Set_Local_Size(local);

	// Seed CRLF endings to match stock TS maps.
	MapText::Document doc("[Basic]\r\n");
	bool const is_battle = (spec.Kind == MapKind::BATTLE);

	doc.Set("Basic", "Name", *encoded_title);
	std::string_view const author = Trim(spec.Author);
	if (!author.empty()) {
		doc.Set("Basic", "Author", author);
	}
	doc.Set("Basic", "Official", "no");
	doc.Set("Basic", "NewINIFormat", "4");
	doc.Set("Basic", "MultiplayerOnly", is_battle ? "1" : "0");
	doc.Set("Basic", "RequiredAddOn", spec.Firestorm ? "1" : "0");
	if (is_battle) {
		doc.Set("Basic", "MinPlayer", "2");
		doc.Set("Basic", "MaxPlayer", std::to_string(spec.Players));
	} else {
		doc.Set("Basic", "Player", "GDI");
		doc.Set("Basic", "Intro", "<none>");
		doc.Set("Basic", "Brief", "<none>");
		doc.Set("Basic", "Win", "<none>");
		doc.Set("Basic", "Lose", "<none>");
		doc.Set("Basic", "Action", "<none>");
		doc.Set("Basic", "PostScore", "<none>");
		doc.Set("Basic", "PreMapSelect", "<none>");
		doc.Set("Basic", "CarryOverMoney", "0.000000");
		doc.Set("Basic", "TimerInherit", "no");
		doc.Set("Basic", "FillSilos", "no");
		doc.Set("Basic", "StartingDropships", "0");
		doc.Set("Basic", "HomeCell", "98");
		doc.Set("Basic", "AltHomeCell", "98");
	}
	doc.Set("Basic", "EndOfGame", "no");
	doc.Set("Basic", "SkipScore", "no");
	doc.Set("Basic", "OneTimeOnly", "no");
	doc.Set("Basic", "SkipMapSelect", "no");
	doc.Set("Basic", "Percent", "0");
	doc.Set("Basic", "InitTime", "10000");
	doc.Set("Basic", "CarryOverCap", "0");
	doc.Set("Basic", "TiberiumGrowthEnabled", "yes");
	doc.Set("Basic", "VeinGrowthEnabled", "yes");
	doc.Set("Basic", "IceGrowthEnabled", "yes");
	doc.Set("Basic", "IceDestructionEnabled", "yes");
	doc.Set("Basic", "TiberiumDeathToVisceroid", "yes");
	doc.Set("Basic", "FreeRadar", "no");
	doc.Set("Basic", "IgnoreGlobalAITriggers", "no");
	doc.Set("Basic", "UseMPAIBaseNodes", "no");
	doc.Set("Basic", "TruckCrate", "no");
	doc.Set("Basic", "TrainCrate", "no");

	// [Map] and [IsoMapPack5].
	MapLand::WriteOptions wopts;
	wopts.ForceHeader = true;
	wopts.ForceIso = true;
	land.Write(doc, wopts);
	if (spec.FillHeight != 0) {
		doc.Set("Map", "Level", std::to_string(spec.FillHeight));
	}

	// Neutral [Lighting] without Ion* overrides so theater storm defaults apply.
	doc.Set("Lighting", "Ambient", "1.000000");
	doc.Set("Lighting", "Red", "1.000000");
	doc.Set("Lighting", "Green", "1.000000");
	doc.Set("Lighting", "Blue", "1.000000");
	doc.Set("Lighting", "Ground", "0.000000");
	doc.Set("Lighting", "Level", "0.016000");

	// [SpecialFlags].
	doc.Set("SpecialFlags", "TiberiumGrows", "yes");
	doc.Set("SpecialFlags", "TiberiumSpreads", "yes");
	doc.Set("SpecialFlags", "TiberiumExplosive", "no");
	doc.Set("SpecialFlags", "DestroyableBridges", "yes");
	doc.Set("SpecialFlags", "MCVDeploy", "no");
	doc.Set("SpecialFlags", "InitialVeteran", "no");
	doc.Set("SpecialFlags", "FixedAlliance", "no");
	doc.Set("SpecialFlags", "HarvesterImmune", "no");
	doc.Set("SpecialFlags", "FogOfWar", "no");
	doc.Set("SpecialFlags", "Shroud", "yes");
	doc.Set("SpecialFlags", "Inert", "no");
	doc.Set("SpecialFlags", "IonStorms", "no");
	doc.Set("SpecialFlags", "Meteorites", "no");
	doc.Set("SpecialFlags", "Visceroids", "no");

	if (is_battle) {
		std::vector<MapLand::Place> const starts = Default_Start_Positions(spec.Width, spec.Height, spec.Players);
		for (std::size_t i = 0; i < starts.size(); ++i) {
			doc.Set("Waypoints", std::to_string(i), std::to_string(starts[i].Y * 1000 + starts[i].X));
		}
	} else {
		doc.Set("Houses", "0", "GDI");
		doc.Set("Houses", "1", "Nod");
		doc.Set("Houses", "2", "Neutral");
		doc.Set("Houses", "3", "Special");

		struct HousePreset {
			char const * Name;
			char const * Side;
			char const * Color;
			char const * Edge;
			int ActsLike;
			int Credits;
			int TechLevel;
			int IQ;
			bool PlayerControl;
		};
		constexpr HousePreset PRESETS[4] = {
			{"GDI", "GDI", "Gold", "North", 0, 50, 10, 0, true},
			{"Nod", "Nod", "Red", "South", 1, 50, 10, 3, false},
			{"Neutral", "Civilian", "LightGrey", "North", 2, 0, 1, 0, false},
			{"Special", "Civilian", "LightGrey", "North", 3, 0, 1, 0, false},
		};
		for (HousePreset const & h : PRESETS) {
			doc.Set(h.Name, "Credits", std::to_string(h.Credits));
			doc.Set(h.Name, "Edge", h.Edge);
			doc.Set(h.Name, "ActsLike", std::to_string(h.ActsLike));
			doc.Set(h.Name, "TechLevel", std::to_string(h.TechLevel));
			doc.Set(h.Name, "IQ", std::to_string(h.IQ));
			doc.Set(h.Name, "PlayerControl", h.PlayerControl ? "yes" : "no");
			doc.Set(h.Name, "Allies", h.Name);
			doc.Set(h.Name, "Color", h.Color);
			doc.Set(h.Name, "Side", h.Side);
			doc.Set(h.Name, "PercentBuilt", "0");
			doc.Set(h.Name, "NodeCount", "0");
		}

		// Camera home waypoint 98 at the centre of LocalSize.
		int const mid_lx = local.X + local.Width / 2;
		int const mid_ly = local.Y + local.Height / 2;
		MapLand::Place const center = Rect_Point_To_Cell(spec.Width, mid_lx, mid_ly);
		doc.Set("Waypoints", "98", std::to_string(center.Y * 1000 + center.X));
	}

	out_bytes = doc.Bytes();
	return true;
}

}
