// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "mapsettings.h"

#include "_theater.h"
#include "gamemode.h"
#include "globals.h"
#include "keyboard.h"
#include "mapname.h"
#include "mapsession.h"
#include "shelldialogs.h"
#include "shellform.h"
#include "shelllogic.h"
#include "side.h"
#include "special.hh"
#include "stormlight.h"
#include "waypoint.hh"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool Case_Equal(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return true;
}


bool Is_Empty_Or_None(std::string_view s)
{
	return s.empty() || Case_Equal(s, "<none>") || Case_Equal(s, "none");
}


std::string Format_Double(double v)
{
	if (!std::isfinite(v)) v = 0.0;
	if (std::fabs(v) < 1e-9) v = 0.0;
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.4f", v);
	std::string out(buf);
	if (out.find('.') != std::string::npos) {
		while (!out.empty() && out.back() == '0') out.pop_back();
		if (!out.empty() && out.back() == '.') out.push_back('0');
	}
	return out;
}


bool Parse_Double(std::string_view text, double & out)
{
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
	if (text.empty()) return false;
	std::string copy(text);
	char * end = nullptr;
	double const val = std::strtod(copy.c_str(), &end);
	if (end == copy.c_str() || *end != '\0' || !std::isfinite(val)) return false;
	out = val;
	return true;
}


// Encodes UTF-8 UI input to Windows-1252 when representable so engine INI readers (CP_ACP) read it back intact.
std::string Encode_Ini_Text(std::string const & utf8)
{
	if (utf8.empty()) return {};
	bool ascii = true;
	for (unsigned char ch : utf8) {
		if (ch >= 0x80u) {
			ascii = false;
			break;
		}
	}
	if (ascii) return utf8;

	int const wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), nullptr, 0);
	if (wlen <= 0) return utf8;
	std::wstring wide((size_t)wlen, L'\0');
	MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), &wide[0], wlen);

	BOOL used_default = FALSE;
	int const alen = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, wide.data(), wlen, nullptr, 0, nullptr, &used_default);
	if (alen <= 0 || used_default) return utf8;
	std::string out((size_t)alen, '\0');
	WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, wide.data(), wlen, &out[0], alen, nullptr, &used_default);
	return used_default ? utf8 : out;
}


TheaterType Find_Theater_Type(std::string_view name)
{
	for (int i = THEATER_FIRST; i < THEATER_COUNT; ++i) {
		if (Case_Equal(Theaters[i].Name, name)) return static_cast<TheaterType>(i);
	}
	return THEATER_NONE;
}


std::string Theater_Label(std::string_view name)
{
	TheaterType const t = Find_Theater_Type(name);
	switch (t) {
	case THEATER_TEMPERATE: return "Temperate";
	case THEATER_SNOW:      return "Snow";
	case THEATER_PACIFICNW: return "Pacific Northwest";
	case THEATER_TOKYO:     return "Tokyo";
	case THEATER_BADLANDS:  return "Badlands";
	default:                return name.empty() ? "Unknown" : Shown_Name(std::string(name));
	}
}


unsigned Tint_RGB(unsigned base_rgb, double ambient, double red, double green, double blue, double ground, double level, int elev)
{
	double const lum = std::clamp(ambient + ground + double(elev) * level, 0.0, 2.5);
	int const br = int((base_rgb >> 16) & 0xFFu);
	int const bg = int((base_rgb >> 8) & 0xFFu);
	int const bb = int(base_rgb & 0xFFu);
	int const r = std::clamp(int(std::lround(double(br) * lum * red)), 0, 255);
	int const g = std::clamp(int(std::lround(double(bg) * lum * green)), 0, 255);
	int const b = std::clamp(int(std::lround(double(bb) * lum * blue)), 0, 255);
	return (unsigned(r) << 16) | (unsigned(g) << 8) | unsigned(b);
}


constexpr char const * LIGHT_LABELS[12] = {
	"Ambient", "Ground", "Red", "Green", "Blue", "Level step",
	"Storm ambient", "Storm ground", "Storm red", "Storm green", "Storm blue", "Storm level step"
};

constexpr char const * FILM_LABELS[7] = {
	"Intro film", "Briefing film", "Victory film", "Defeat film",
	"Action film", "After score film", "Before map select film"
};


class ShellMapSettingsClass : public ShellFormScreenClass
{
public:
	ShellMapSettingsClass()
	{
		Use_Backdrop(150);
		Use_MenuStudio_Skin();
		if (MapSession::Is_Open()) {
			Before = MapSettings::Read(MapSession::Project().Text());
			Draft = Before;
			Loaded = true;
			NameText = Shown_Name(Draft.Name);
			AuthorText = Shown_Name(Draft.Author);
			BriefingText = Shown_Name(Draft.Mission.Briefing);
			Sync_Light_Texts(true, true);
			CarryMoneyText = Format_Double(Draft.Mission.CarryOverMoney);
			Refresh_Validation();
		} else {
			LoadError = "A random map has no file.";
		}
	}

protected:
	enum TabIndex {
		TAB_GENERAL = 0,
		TAB_LIGHTING = 1,
		TAB_RULES = 2,
		TAB_MISSION = 3,
		TAB_COUNT = 4
	};

	enum ControlId {
		ID_TAB = 1,

		// General
		ID_GEN_NAME = 100,
		ID_GEN_AUTHOR = 101,
		ID_GEN_KIND = 102,
		ID_GEN_ADDON = 103,
		ID_GEN_MIN_PLAYERS = 104,
		ID_GEN_MAX_PLAYERS = 105,
		ID_GEN_GAMEMODE = 106,
		ID_GEN_GAMEMODE_PRESET = 107,

		// Lighting (0..5 Normal, 6..11 Storm)
		ID_LIGHT_FIELD = 200,
		ID_LIGHT_RESET_NORMAL = 220,
		ID_LIGHT_HAS_ION = 221,
		ID_LIGHT_CLEAR_STORM = 222,
		ID_LIGHT_COPY_NORMAL = 223,

		// Rules
		ID_BASIC_FLAG = 300,
		ID_SPECIAL_FLAG = 320,
		ID_INIT_TIME = 340,
		ID_PERCENT = 341,
		ID_URBAN_CROWDS = 350,
		ID_URBAN_DIRECTOR = 351,
		ID_RAIL_TRAFFIC = 352,
		ID_RAIL_BRAKE_HEAVY = 353,
		ID_ROAD_TRAFFIC = 354,
		ID_ROAD_RESPONDERS = 355,

		// Mission
		ID_MSN_PLAYER = 400,
		ID_MSN_THEME = 401,
		ID_MSN_SPEECH = 402,
		ID_MSN_SIDEBAR = 403,
		ID_MSN_NEXT = 404,
		ID_MSN_ALTNEXT = 405,
		ID_MSN_BRIEFING = 406,
		ID_MSN_CARRY_MONEY = 407,
		ID_MSN_CARRY_CAP = 408,
		ID_MSN_DROPSHIPS = 409,
		ID_MSN_HOME = 410,
		ID_MSN_ALTHOME = 411,
		ID_MSN_FLAG = 420,
		ID_MSN_FILM = 430,

		// Footer
		ID_APPLY = 900,
		ID_CANCEL = 901
	};

	static constexpr float WIDTH = 2480.0f;
	static constexpr float HEIGHT = 1520.0f;
	static constexpr float PAD = 64.0f;
	static constexpr float INNER_W = WIDTH - PAD * 2.0f;
	static constexpr float COL_GAP = 60.0f;
	static constexpr float COL0_X = PAD;
	static constexpr float COL0_W = 1140.0f;
	static constexpr float COL1_X = PAD + COL0_W + COL_GAP;
	static constexpr float COL1_W = INNER_W - COL0_W - COL_GAP;

	virtual float Box_Width() const override { return WIDTH; }
	virtual float Box_Height() const override { return HEIGHT; }
	virtual int Abandoned() override { return 0; }

	virtual void Render(ShellCanvasClass & canvas) override
	{
		Form_Begin(canvas);
		Panel(canvas, 0.0f, 0.0f, WIDTH, HEIGHT);
		Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "MAP", "MAP SETTINGS", SHELL_AMBER);

		if (!Loaded) {
			Fit_Field(canvas, PAD, 130.0f, INNER_W, LoadError.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_AMBER);
			Form_Button(ID_CANCEL, 0, WIDTH - PAD - 340.0f, HEIGHT - 44.0f - 96.0f, 340.0f, 96.0f, "CLOSE");
			Form_End(canvas);
			return;
		}

		Render_Tabs(canvas);
		switch (ActiveTab) {
		case TAB_GENERAL:  Render_General(canvas);  break;
		case TAB_LIGHTING: Render_Lighting(canvas); break;
		case TAB_RULES:    Render_Rules(canvas);    break;
		case TAB_MISSION:  Render_Mission(canvas);  break;
		default: break;
		}
		Render_Footer(canvas);
		Form_End(canvas);
	}

	virtual void Text_Entered(int id, int arg, std::string const & text) override
	{
		ApplyError.clear();
		if (id == ID_GEN_NAME) {
			NameText = text;
			if (auto const enc = MapName::Encode_Title(text)) Draft.Name = *enc;
			else Draft.Name = text;
		} else if (id == ID_GEN_AUTHOR) {
			AuthorText = text;
			std::string trimmed = text;
			while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.erase(trimmed.begin());
			while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
			Draft.Author = trimmed.empty() ? std::string{} : Encode_Ini_Text(text);
		} else if (id == ID_GEN_GAMEMODE) {
			Draft.GameMode = text;
		} else if (id == ID_LIGHT_FIELD && arg >= 0 && arg < 12) {
			LightText[arg] = text;
			double val = 0.0;
			if (Parse_Double(text, val)) {
				LightBad[arg] = false;
				Set_Light_Value(arg, val);
				LightText[arg] = Format_Double(val);
				if (arg >= 6) Draft.Light.HasIonKeys = true;
			} else {
				LightBad[arg] = true;
			}
		} else if (id == ID_MSN_NEXT) {
			Draft.Mission.NextScenario = text;
		} else if (id == ID_MSN_ALTNEXT) {
			Draft.Mission.AltNextScenario = text;
		} else if (id == ID_MSN_BRIEFING) {
			BriefingText = text;
			Draft.Mission.Briefing = Encode_Ini_Text(text);
		} else if (id == ID_MSN_CARRY_MONEY) {
			CarryMoneyText = text;
			double val = 0.0;
			if (Parse_Double(text, val)) {
				CarryMoneyBad = false;
				Draft.Mission.CarryOverMoney = val;
				CarryMoneyText = Format_Double(val);
			} else {
				CarryMoneyBad = true;
			}
		}
		Refresh_Validation();
	}

	virtual void Number_Entered(int id, int, int value) override
	{
		ApplyError.clear();
		switch (id) {
		case ID_GEN_MIN_PLAYERS: Draft.MinPlayer = value; break;
		case ID_GEN_MAX_PLAYERS: Draft.MaxPlayer = value; break;
		case ID_INIT_TIME:       Draft.Mission.InitTime = value; break;
		case ID_PERCENT:         Draft.Mission.Percent = value; break;
		case ID_MSN_CARRY_CAP:   Draft.Mission.CarryOverCap = value; break;
		case ID_MSN_DROPSHIPS:   Draft.Mission.StartingDropships = value; break;
		case ID_MSN_HOME:        Draft.Mission.HomeCell = value; break;
		case ID_MSN_ALTHOME:     Draft.Mission.AltHomeCell = value; break;
		default: return;
		}
		Refresh_Validation();
	}

	virtual void Choices(int id, int arg, std::vector<ShellChoiceType> & choices, int & current) override
	{
		OpenChoices.clear();
		current = 0;

		auto push = [&](std::string raw, std::string label, std::string sub = {}) {
			int const idx = (int)OpenChoices.size();
			OpenChoices.push_back(std::move(raw));
			choices.push_back({idx, std::move(label), std::move(sub)});
			return idx;
		};

		if (id == ID_GEN_KIND) {
			choices.push_back({1, "Battle (Multiplayer / Skirmish)"});
			choices.push_back({0, "Mission (Single-player)"});
			current = Draft.MultiplayerOnly ? 1 : 0;
			return;
		}
		if (id == ID_GEN_ADDON) {
			choices.push_back({0, "Tiberian Sun"});
			choices.push_back({1, "Firestorm"});
			if (Draft.RequiredAddOn > 1) {
				choices.push_back({Draft.RequiredAddOn, "Add-on " + std::to_string(Draft.RequiredAddOn)});
			}
			current = Draft.RequiredAddOn;
			return;
		}
		if (id == ID_URBAN_CROWDS) {
			choices.push_back({int(MapSettings::CrowdsOverride::AUTO), "Auto (theatre default)"});
			choices.push_back({int(MapSettings::CrowdsOverride::NONE), "Off (None)"});
			choices.push_back({int(MapSettings::CrowdsOverride::SPARSE), "Sparse (Low)"});
			choices.push_back({int(MapSettings::CrowdsOverride::RICH), "Rich (High)"});
			current = int(Draft.Urban.Crowds);
			return;
		}
		if (id == ID_URBAN_DIRECTOR || id == ID_RAIL_TRAFFIC || id == ID_ROAD_TRAFFIC || id == ID_ROAD_RESPONDERS) {
			choices.push_back({int(MapSettings::OverrideChoice::AUTO), "Auto (theatre default)"});
			choices.push_back({int(MapSettings::OverrideChoice::YES), "Enabled (yes)"});
			choices.push_back({int(MapSettings::OverrideChoice::NO), "Disabled (no)"});
			if (id == ID_URBAN_DIRECTOR) current = int(Draft.Urban.UrbanDirector);
			else if (id == ID_RAIL_TRAFFIC) current = int(Draft.Urban.RailTraffic);
			else if (id == ID_ROAD_TRAFFIC) current = int(Draft.Urban.RoadTraffic);
			else current = int(Draft.Urban.RoadResponders);
			return;
		}
		if (id == ID_RAIL_BRAKE_HEAVY) {
			choices.push_back({int(MapSettings::OverrideChoice::AUTO), "Auto (theatre default)"});
			choices.push_back({int(MapSettings::OverrideChoice::YES), "Brake for heavy (yes)"});
			choices.push_back({int(MapSettings::OverrideChoice::NO), "Crush on track (no)"});
			current = int(Draft.Urban.BrakeForHeavy);
			return;
		}
		if (id == ID_GEN_GAMEMODE_PRESET) {
			push("", "Any (leave blank)");
			char const * const presets[] = {"standard", "SoleSurvivor", "megawealth", "duel", "meatgrind"};
			for (char const * p : presets) {
				int const idx = push(p, p);
				if (Case_Equal(Draft.GameMode, p)) current = idx;
			}
			for (int i = 0; i < GameModes::Count(); ++i) {
				char const * const mid = GameModes::At(i).ID;
				if (!mid || !mid[0]) continue;
				bool seen = false;
				for (std::string const & existing : OpenChoices) {
					if (Case_Equal(existing, mid)) { seen = true; break; }
				}
				if (!seen) {
					int const idx = push(mid, GameModes::At(i).Name, mid);
					if (Case_Equal(Draft.GameMode, mid)) current = idx;
				}
			}
			return;
		}
		if (id == ID_MSN_PLAYER) {
			push("", "Default (first house)");
			bool found = Draft.Mission.Player.empty();
			auto add_house = [&](std::string const & hid, std::string const & label) {
				for (std::string const & existing : OpenChoices) {
					if (Case_Equal(existing, hid)) return;
				}
				int const idx = push(hid, label.empty() ? Shown_Name(hid) : label, label.empty() || Case_Equal(label, hid) ? std::string{} : hid);
				if (Case_Equal(Draft.Mission.Player, hid)) {
					current = idx;
					found = true;
				}
			};
			for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::HOUSE)) {
				add_house(r.Id, Shown_Name(r.Name));
			}
			for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::HOUSE_NAME)) {
				add_house(item.Id, item.Name);
			}
			if (!found) {
				current = push(Draft.Mission.Player, Shown_Name(Draft.Mission.Player), "Not listed");
			}
			return;
		}
		if (id == ID_MSN_SPEECH || id == ID_MSN_SIDEBAR) {
			std::string const & cur = (id == ID_MSN_SPEECH) ? Draft.Mission.SpeechSide : Draft.Mission.SidebarSide;
			push("", "Default (from player side)");
			bool found = cur.empty();
			auto add_side = [&](std::string const & sid) {
				if (sid.empty()) return;
				for (std::string const & existing : OpenChoices) {
					if (Case_Equal(existing, sid)) return;
				}
				int const idx = push(sid, sid);
				if (Case_Equal(cur, sid)) {
					current = idx;
					found = true;
				}
			};
			add_side("GDI");
			add_side("Nod");
			for (int i = 0; i < Sides.Count(); ++i) {
				if (Sides[i] && Sides[i]->Name() && Sides[i]->Name()[0] != '\0') {
					add_side(Sides[i]->Name());
				}
			}
			if (!found) {
				current = push(cur, Shown_Name(cur), "Unknown");
			}
			return;
		}
		if (id == ID_MSN_THEME) {
			std::string const & cur = Draft.Mission.Theme;
			push("", "Default");
			bool found = Is_Empty_Or_None(cur);
			for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::THEME)) {
				if (Is_Empty_Or_None(item.Id)) continue;
				std::string const label = item.Name.empty() ? Shown_Name(item.Id) : item.Name;
				int const idx = push(item.Id, label, Case_Equal(label, item.Id) ? std::string{} : item.Id);
				if (Case_Equal(cur, item.Id)) {
					current = idx;
					found = true;
				}
			}
			if (!found) {
				current = push(cur, Shown_Name(cur), "Unknown");
			}
			return;
		}
		if (id == ID_MSN_FILM && arg >= 0 && arg < 7) {
			std::string const & cur = Film_Ref(Draft, arg);
			push("", "None");
			bool found = Is_Empty_Or_None(cur);
			for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::MOVIE)) {
				if (Is_Empty_Or_None(item.Id)) continue;
				std::string const label = item.Name.empty() ? Shown_Name(item.Id) : item.Name;
				int const idx = push(item.Id, label);
				if (Case_Equal(cur, item.Id)) {
					current = idx;
					found = true;
				}
			}
			if (!found) {
				current = push(cur, Shown_Name(cur), "Unknown");
			}
			return;
		}
	}

	virtual void Picked(int id, int arg, int value) override
	{
		ApplyError.clear();
		if (id == ID_GEN_KIND) {
			Draft.MultiplayerOnly = (value != 0);
		} else if (id == ID_GEN_ADDON) {
			Draft.RequiredAddOn = value;
		} else if (id == ID_URBAN_CROWDS) {
			if (value >= 0 && value <= int(MapSettings::CrowdsOverride::RICH)) {
				Draft.Urban.Crowds = static_cast<MapSettings::CrowdsOverride>(value);
			}
		} else if (id == ID_URBAN_DIRECTOR) {
			if (value >= 0 && value <= int(MapSettings::OverrideChoice::NO)) {
				Draft.Urban.UrbanDirector = static_cast<MapSettings::OverrideChoice>(value);
			}
		} else if (id == ID_RAIL_TRAFFIC) {
			if (value >= 0 && value <= int(MapSettings::OverrideChoice::NO)) {
				Draft.Urban.RailTraffic = static_cast<MapSettings::OverrideChoice>(value);
			}
		} else if (id == ID_RAIL_BRAKE_HEAVY) {
			if (value >= 0 && value <= int(MapSettings::OverrideChoice::NO)) {
				Draft.Urban.BrakeForHeavy = static_cast<MapSettings::OverrideChoice>(value);
			}
		} else if (id == ID_ROAD_TRAFFIC) {
			if (value >= 0 && value <= int(MapSettings::OverrideChoice::NO)) {
				Draft.Urban.RoadTraffic = static_cast<MapSettings::OverrideChoice>(value);
			}
		} else if (id == ID_ROAD_RESPONDERS) {
			if (value >= 0 && value <= int(MapSettings::OverrideChoice::NO)) {
				Draft.Urban.RoadResponders = static_cast<MapSettings::OverrideChoice>(value);
			}
		} else if (id == ID_GEN_GAMEMODE_PRESET) {
			if (value >= 0 && value < (int)OpenChoices.size()) {
				Draft.GameMode = OpenChoices[(size_t)value];
			}
		} else if (id == ID_MSN_PLAYER) {
			if (value >= 0 && value < (int)OpenChoices.size()) {
				Draft.Mission.Player = OpenChoices[(size_t)value];
			}
		} else if (id == ID_MSN_SPEECH) {
			if (value >= 0 && value < (int)OpenChoices.size()) {
				Draft.Mission.SpeechSide = OpenChoices[(size_t)value];
			}
		} else if (id == ID_MSN_SIDEBAR) {
			if (value >= 0 && value < (int)OpenChoices.size()) {
				Draft.Mission.SidebarSide = OpenChoices[(size_t)value];
			}
		} else if (id == ID_MSN_THEME) {
			if (value >= 0 && value < (int)OpenChoices.size()) {
				std::string const & chosen = OpenChoices[(size_t)value];
				if (chosen.empty() && Is_Empty_Or_None(Before.Mission.Theme)) {
					Draft.Mission.Theme = Before.Mission.Theme;
				} else {
					Draft.Mission.Theme = chosen;
				}
			}
		} else if (id == ID_MSN_FILM && arg >= 0 && arg < 7) {
			if (value >= 0 && value < (int)OpenChoices.size()) {
				std::string const & chosen = OpenChoices[(size_t)value];
				std::string const & orig = Film_Ref(Before, arg);
				if (chosen.empty() && Is_Empty_Or_None(orig)) {
					Film_Ref(Draft, arg) = orig;
				} else {
					Film_Ref(Draft, arg) = chosen;
				}
			}
		}
		Refresh_Validation();
	}

	virtual void Checked(int id, int arg, bool on) override
	{
		ApplyError.clear();
		if (id == ID_LIGHT_HAS_ION) {
			Draft.Light.HasIonKeys = on;
			if (!on) {
				Reset_Storm_To_Default();
			}
		} else if (id == ID_BASIC_FLAG) {
			Set_Basic_Flag(arg, on);
		} else if (id == ID_SPECIAL_FLAG) {
			Set_Special_Flag(arg, on);
		} else if (id == ID_MSN_FLAG) {
			Set_Mission_Flag(arg, on);
		}
		Refresh_Validation();
	}

	virtual void Pressed(int id, int) override
	{
		ApplyError.clear();
		if (id == ID_LIGHT_RESET_NORMAL) {
			Draft.Light.Ambient = 1.0;
			Draft.Light.Red = 1.0;
			Draft.Light.Green = 1.0;
			Draft.Light.Blue = 1.0;
			Draft.Light.Ground = 0.0;
			Draft.Light.Level = 0.016;
			Sync_Light_Texts(true, false);
			Refresh_Validation();
		} else if (id == ID_LIGHT_CLEAR_STORM) {
			Draft.Light.HasIonKeys = false;
			Reset_Storm_To_Default();
			Refresh_Validation();
		} else if (id == ID_LIGHT_COPY_NORMAL) {
			Draft.Light.IonAmbient = Draft.Light.Ambient;
			Draft.Light.IonRed = Draft.Light.Red;
			Draft.Light.IonGreen = Draft.Light.Green;
			Draft.Light.IonBlue = Draft.Light.Blue;
			Draft.Light.IonGround = Draft.Light.Ground;
			Draft.Light.IonLevel = Draft.Light.Level;
			Draft.Light.HasIonKeys = true;
			Sync_Light_Texts(false, true);
			Refresh_Validation();
		} else if (id == ID_APPLY) {
			Try_Apply();
		} else if (id == ID_CANCEL) {
			Form_Close(0);
		}
	}

	virtual int Form_Click(int id, int arg, int direction) override
	{
		if (id == ID_TAB && direction > 0 && arg >= 0 && arg < TAB_COUNT) {
			Switch_Tab(arg);
		}
		return -1;
	}

	virtual int Form_Key(int code, int key) override
	{
		if (code == VK_ESCAPE) return 0;
		bool const ctrl = (key & WWKEY_CTRL_BIT) != 0 && (key & WWKEY_ALT_BIT) == 0;
		if (ctrl && code == VK_TAB) {
			bool const shift = (key & WWKEY_SHIFT_BIT) != 0;
			Switch_Tab((ActiveTab + (shift ? TAB_COUNT - 1 : 1)) % TAB_COUNT);
			return -1;
		}
		return -1;
	}

private:
	static std::string & Film_Ref(MapSettings::Settings & s, int idx)
	{
		switch (idx) {
		case 0: return s.Mission.Intro;
		case 1: return s.Mission.Brief;
		case 2: return s.Mission.Win;
		case 3: return s.Mission.Lose;
		case 4: return s.Mission.Action;
		case 5: return s.Mission.PostScore;
		default: return s.Mission.PreMapSelect;
		}
	}

	static std::string const & Film_Ref(MapSettings::Settings const & s, int idx)
	{
		return Film_Ref(const_cast<MapSettings::Settings &>(s), idx);
	}

	double Get_Light_Value(int idx) const
	{
		switch (idx) {
		case 0:  return Draft.Light.Ambient;
		case 1:  return Draft.Light.Ground;
		case 2:  return Draft.Light.Red;
		case 3:  return Draft.Light.Green;
		case 4:  return Draft.Light.Blue;
		case 5:  return Draft.Light.Level;
		case 6:  return Draft.Light.IonAmbient;
		case 7:  return Draft.Light.IonGround;
		case 8:  return Draft.Light.IonRed;
		case 9:  return Draft.Light.IonGreen;
		case 10: return Draft.Light.IonBlue;
		default: return Draft.Light.IonLevel;
		}
	}

	void Set_Light_Value(int idx, double v)
	{
		switch (idx) {
		case 0:  Draft.Light.Ambient = v; break;
		case 1:  Draft.Light.Ground = v; break;
		case 2:  Draft.Light.Red = v; break;
		case 3:  Draft.Light.Green = v; break;
		case 4:  Draft.Light.Blue = v; break;
		case 5:  Draft.Light.Level = v; break;
		case 6:  Draft.Light.IonAmbient = v; break;
		case 7:  Draft.Light.IonGround = v; break;
		case 8:  Draft.Light.IonRed = v; break;
		case 9:  Draft.Light.IonGreen = v; break;
		case 10: Draft.Light.IonBlue = v; break;
		default: Draft.Light.IonLevel = v; break;
		}
	}

	void Sync_Light_Texts(bool normal, bool storm)
	{
		int const lo = normal ? 0 : 6;
		int const hi = storm ? 12 : 6;
		for (int i = lo; i < hi; ++i) {
			LightText[i] = Format_Double(Get_Light_Value(i));
			LightBad[i] = false;
		}
	}

	void Reset_Storm_To_Default()
	{
		if (!Before.Light.HasIonKeys) {
			Draft.Light.IonAmbient = Before.Light.IonAmbient;
			Draft.Light.IonRed = Before.Light.IonRed;
			Draft.Light.IonGreen = Before.Light.IonGreen;
			Draft.Light.IonBlue = Before.Light.IonBlue;
			Draft.Light.IonGround = Before.Light.IonGround;
			Draft.Light.IonLevel = Before.Light.IonLevel;
		} else {
			Draft.Light.IonAmbient = 1.0;
			Draft.Light.IonRed = 1.0;
			Draft.Light.IonGreen = 1.0;
			Draft.Light.IonBlue = 1.0;
			Draft.Light.IonGround = 0.0;
			Draft.Light.IonLevel = 0.016;
		}
		Sync_Light_Texts(false, true);
	}

	bool Get_Basic_Flag(int idx) const
	{
		switch (idx) {
		case 0: return Draft.Basic.TiberiumGrowthEnabled;
		case 1: return Draft.Basic.VeinGrowthEnabled;
		case 2: return Draft.Basic.IceGrowthEnabled;
		case 3: return Draft.Basic.IceDestructionEnabled;
		case 4: return Draft.Basic.TiberiumDeathToVisceroid;
		case 5: return Draft.Basic.FreeRadar;
		case 6: return Draft.Basic.IgnoreGlobalAITriggers;
		case 7: return Draft.Basic.UseMPAIBaseNodes;
		case 8: return Draft.Basic.TruckCrate;
		default: return Draft.Basic.TrainCrate;
		}
	}

	void Set_Basic_Flag(int idx, bool on)
	{
		switch (idx) {
		case 0: Draft.Basic.TiberiumGrowthEnabled = on; break;
		case 1: Draft.Basic.VeinGrowthEnabled = on; break;
		case 2: Draft.Basic.IceGrowthEnabled = on; break;
		case 3: Draft.Basic.IceDestructionEnabled = on; break;
		case 4: Draft.Basic.TiberiumDeathToVisceroid = on; break;
		case 5: Draft.Basic.FreeRadar = on; break;
		case 6: Draft.Basic.IgnoreGlobalAITriggers = on; break;
		case 7: Draft.Basic.UseMPAIBaseNodes = on; break;
		case 8: Draft.Basic.TruckCrate = on; break;
		default: Draft.Basic.TrainCrate = on; break;
		}
	}

	bool Get_Special_Flag(int idx) const
	{
		switch (idx) {
		case 0:  return Draft.Special.TiberiumGrows;
		case 1:  return Draft.Special.TiberiumSpreads;
		case 2:  return Draft.Special.TiberiumExplosive;
		case 3:  return Draft.Special.DestroyableBridges;
		case 4:  return Draft.Special.MCVDeploy;
		case 5:  return Draft.Special.InitialVeteran;
		case 6:  return Draft.Special.FixedAlliance;
		case 7:  return Draft.Special.HarvesterImmune;
		case 8:  return Draft.Special.FogOfWar;
		case 9:  return Draft.Special.Shroud;
		case 10: return Draft.Special.Inert;
		case 11: return Draft.Special.IonStorms;
		case 12: return Draft.Special.Meteorites;
		default: return Draft.Special.Visceroids;
		}
	}

	void Set_Special_Flag(int idx, bool on)
	{
		switch (idx) {
		case 0:  Draft.Special.TiberiumGrows = on; break;
		case 1:  Draft.Special.TiberiumSpreads = on; break;
		case 2:  Draft.Special.TiberiumExplosive = on; break;
		case 3:  Draft.Special.DestroyableBridges = on; break;
		case 4:  Draft.Special.MCVDeploy = on; break;
		case 5:  Draft.Special.InitialVeteran = on; break;
		case 6:  Draft.Special.FixedAlliance = on; break;
		case 7:  Draft.Special.HarvesterImmune = on; break;
		case 8:  Draft.Special.FogOfWar = on; break;
		case 9:  Draft.Special.Shroud = on; break;
		case 10: Draft.Special.Inert = on; break;
		case 11: Draft.Special.IonStorms = on; break;
		case 12: Draft.Special.Meteorites = on; break;
		default: Draft.Special.Visceroids = on; break;
		}
	}

	bool Get_Mission_Flag(int idx) const
	{
		switch (idx) {
		case 0: return Draft.Mission.EndOfGame;
		case 1: return Draft.Mission.SkipScore;
		case 2: return Draft.Mission.OneTimeOnly;
		case 3: return Draft.Mission.SkipMapSelect;
		case 4: return Draft.Mission.TimerInherit;
		default: return Draft.Mission.FillSilos;
		}
	}

	void Set_Mission_Flag(int idx, bool on)
	{
		switch (idx) {
		case 0: Draft.Mission.EndOfGame = on; break;
		case 1: Draft.Mission.SkipScore = on; break;
		case 2: Draft.Mission.OneTimeOnly = on; break;
		case 3: Draft.Mission.SkipMapSelect = on; break;
		case 4: Draft.Mission.TimerInherit = on; break;
		default: Draft.Mission.FillSilos = on; break;
		}
	}

	void Switch_Tab(int tab)
	{
		if (tab == ActiveTab || tab < 0 || tab >= TAB_COUNT) return;
		Leave_Field();
		ActiveTab = tab;
		Reset_Controls();
		Shell_Play_Sound(SHELL_SFX_TAB);
		Dirty = true;
	}

	std::string Find_Parse_Error() const
	{
		for (int i = 0; i < 12; ++i) {
			if (LightBad[i]) return std::string("Enter a valid number for ") + LIGHT_LABELS[i] + ".";
		}
		if (CarryMoneyBad) return "Enter a valid number for Carry-over fraction.";
		return {};
	}

	void Refresh_Validation()
	{
		ValidationError = Find_Parse_Error();
		if (ValidationError.empty()) {
			ValidationError = MapSettings::Validate(Draft);
		}
		Dirty = true;
	}

	bool Has_Changes() const
	{
		return !(Draft == Before);
	}

	void Render_Tabs(ShellCanvasClass & canvas)
	{
		static char const * const LABELS[TAB_COUNT] = {"GENERAL", "LIGHTING", "RULES", "MISSION"};
		float const ty = 92.0f;
		float const th = 64.0f;
		float const gap = 16.0f;
		float const tw = (INNER_W - gap * float(TAB_COUNT - 1)) / float(TAB_COUNT);

		for (int i = 0; i < TAB_COUNT; ++i) {
			float const tx = PAD + float(i) * (tw + gap);
			bool const active = (i == ActiveTab);
			bool const hover = Is_Hover(ID_TAB, i);
			ShellFocusInkType const mark = Shell_Open_Tab(canvas, tx, ty, tw, th, active, hover);
			canvas.Text(tx + tw * 0.5f, ty + 18.0f, LABELS[i], SHELL_FONT_DISPLAY, 26.0f,
				active ? mark.Ink : (hover ? SHELL_WHITE : SHELL_SOFT), SHELL_ALIGN_CENTER, 0.08f);
			Hit(tx, ty, tw, th, ID_TAB, i, SHELL_HIT_BUTTON);
		}
	}

	void Render_General(ShellCanvasClass & canvas)
	{
		float const fh = 62.0f;

		// Left column: Name, Author, Theatre (read-only), Map kind.
		auto const encoded_name = MapName::Encode_Title(NameText);
		size_t const name_bytes = encoded_name.has_value() ? encoded_name->size() : NameText.size();
		bool const name_bad = !encoded_name.has_value() || name_bytes > size_t(MapSettings::MAX_NAME_BYTES);

		Fit_Field(canvas, COL0_X, 196.0f, COL0_W - 220.0f, "Map name", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		std::string const count_str = std::to_string(name_bytes) + " / " + std::to_string(MapSettings::MAX_NAME_BYTES) + " bytes";
		canvas.Text(COL0_X + COL0_W, 196.0f, count_str.c_str(), SHELL_FONT_MONO, 22.0f,
			name_bad ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		Text_Field(ID_GEN_NAME, 0, COL0_X, 228.0f, COL0_W, fh, NameText, MapSettings::MAX_NAME_BYTES * 2, ";");
		if (name_bad) canvas.Fill(COL0_X, 228.0f, 4.0f, fh, SHELL_AMBER);
		Tip(COL0_X, 228.0f, COL0_W, fh, "Shown in the map list. At most 43 Windows-1252 bytes; semicolons are not allowed.");

		Fit_Field(canvas, COL0_X, 326.0f, COL0_W, "Author (leave blank to omit)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Text_Field(ID_GEN_AUTHOR, 0, COL0_X, 358.0f, COL0_W, fh, AuthorText, MapSettings::MAX_AUTHOR_BYTES, ";");

		Fit_Field(canvas, COL0_X, 456.0f, COL0_W, "Theatre (read-only)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Shell_Open_Ground(canvas, COL0_X, 488.0f, COL0_W, fh);
		std::string const theater_shown = Theater_Label(Draft.Theater);
		Fit_Field(canvas, COL0_X + 18.0f, 504.0f, COL0_W - 36.0f, theater_shown.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
		Tip(COL0_X, 488.0f, COL0_W, fh, "A map's theatre is fixed when the map is created and cannot be changed here.");

		Fit_Field(canvas, COL0_X, 586.0f, COL0_W, "Map kind", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		std::string const kind_shown = Draft.MultiplayerOnly ? "Battle (Multiplayer / Skirmish)" : "Mission (Single-player)";
		Pick_Field(ID_GEN_KIND, 0, COL0_X, 618.0f, COL0_W, fh, kind_shown);
		Tip(COL0_X, 618.0f, COL0_W, fh, "Controls whether the map is a multiplayer battle or a single-player mission.");

		// Right column: Required game, Min/Max players, Game mode, File info.
		Fit_Field(canvas, COL1_X, 196.0f, COL1_W, "Required game", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		std::string const addon_shown = Draft.RequiredAddOn == 0 ? "Tiberian Sun"
			: (Draft.RequiredAddOn == 1 ? "Firestorm" : ("Add-on " + std::to_string(Draft.RequiredAddOn)));
		Pick_Field(ID_GEN_ADDON, 0, COL1_X, 228.0f, COL1_W, fh, addon_shown);

		float const half_w = (COL1_W - 36.0f) * 0.5f;
		int const max_cap = std::max(16, std::max(Before.MaxPlayer, Before.MinPlayer));
		Fit_Field(canvas, COL1_X, 326.0f, half_w, "Min players (0 = auto)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_GEN_MIN_PLAYERS, 0, COL1_X, 358.0f, half_w, fh, Draft.MinPlayer, 0, max_cap);
		Tip(COL1_X, 358.0f, half_w, fh, "Minimum player count listed for the map. Set 0 to omit.");

		float const max_x = COL1_X + half_w + 36.0f;
		Fit_Field(canvas, max_x, 326.0f, half_w, "Max players (0 = auto)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_GEN_MAX_PLAYERS, 0, max_x, 358.0f, half_w, fh, Draft.MaxPlayer, 0, max_cap);
		Tip(max_x, 358.0f, half_w, fh, "Maximum player count listed for the map. Set 0 to omit.");

		Fit_Field(canvas, COL1_X, 456.0f, COL1_W, "Game mode (leave blank for any)", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		float const preset_w = 310.0f;
		float const mode_w = COL1_W - preset_w - 20.0f;
		Text_Field(ID_GEN_GAMEMODE, 0, COL1_X, 488.0f, mode_w, fh, Draft.GameMode, 64, ";");
		Pick_Field(ID_GEN_GAMEMODE_PRESET, 0, COL1_X + mode_w + 20.0f, 488.0f, preset_w, fh, "Presets");
		Tip(COL1_X, 488.0f, mode_w, fh, "Optional mode list such as standard, SoleSurvivor, megawealth, or duel.");

		// Info card below.
		Shell_Open_Ground(canvas, COL1_X, 594.0f, COL1_W, 212.0f);
		Fit_Field(canvas, COL1_X + 26.0f, 616.0f, COL1_W - 52.0f, "OPEN FILE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
		std::string const file_shown = MapSession::File_Name().empty() ? "Unsaved map" : Shown_Name(MapSession::File_Name());
		Fit_Field(canvas, COL1_X + 26.0f, 650.0f, COL1_W - 52.0f, file_shown.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
		Fit_Field(canvas, COL1_X + 26.0f, 704.0f, COL1_W - 52.0f,
			"Only settings you change are written to the map file.", SHELL_FONT_BODY, 24.0f, SHELL_SOFT);
		Fit_Field(canvas, COL1_X + 26.0f, 742.0f, COL1_W - 52.0f,
			"Untouched and custom keys stay as they are.", SHELL_FONT_BODY, 24.0f, SHELL_MUTED);
	}

	void Render_Light_Swatch(ShellCanvasClass & canvas, float x, float y, float w, float h,
		double ambient, double red, double green, double blue, double ground, double level, char const * caption)
	{
		Fit_Field(canvas, x, y, w, caption, SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		float const sy = y + 34.0f;
		float const sh = h - 78.0f;

		// 3 sample material rows (grass, concrete, sand/earth) across 4 elevation heights (0, 3, 6, 9).
		static unsigned const BASES[3] = {0x688652u, 0x9C9E98u, 0xA68E68u};
		static char const * const ROW_NAMES[3] = {"Grass", "Concrete", "Earth"};
		static int const ELEVS[4] = {0, 3, 6, 9};

		float const label_w = 136.0f;
		float const grid_x = x + label_w;
		float const grid_w = w - label_w;
		float const cell_w = grid_w / 4.0f;
		float const row_h = sh / 3.0f;

		for (int r = 0; r < 3; ++r) {
			float const ry = sy + float(r) * row_h;
			canvas.Text(x + 8.0f, ry + row_h * 0.5f - 12.0f, ROW_NAMES[r], SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
			for (int c = 0; c < 4; ++c) {
				unsigned const lit = Tint_RGB(BASES[r], ambient, red, green, blue, ground, level, ELEVS[c]);
				canvas.Fill(grid_x + float(c) * cell_w, ry, cell_w - 2.0f, row_h - 2.0f, lit);
			}
		}
		canvas.Frame(grid_x, sy, grid_w - 2.0f, sh - 2.0f, 2.0f, SHELL_RULE2);

		float const foot_y = sy + sh + 12.0f;
		for (int c = 0; c < 4; ++c) {
			char elab[16];
			std::snprintf(elab, sizeof(elab), "Height %d", ELEVS[c]);
			canvas.Text(grid_x + (float(c) + 0.5f) * cell_w, foot_y, elab, SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
		}
	}

	void Render_Lighting(ShellCanvasClass & canvas)
	{
		float const py = 192.0f;
		float const ph = 1104.0f;
		float const pad_in = 32.0f;
		float const fh = 58.0f;

		// Left panel: Normal lighting.
		Shell_Open_Ground(canvas, COL0_X, py, COL0_W, ph);
		Fit_Field(canvas, COL0_X + pad_in, py + 24.0f, 520.0f, "NORMAL LIGHTING", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE);
		Form_Button(ID_LIGHT_RESET_NORMAL, 0, COL0_X + COL0_W - pad_in - 260.0f, py + 16.0f, 260.0f, 48.0f, "RESET NORMAL");

		float const fw0 = (COL0_W - pad_in * 2.0f - 36.0f) * 0.5f;
		for (int i = 0; i < 6; ++i) {
			float const fx = COL0_X + pad_in + float(i % 2) * (fw0 + 36.0f);
			float const fy = py + 96.0f + float(i / 2) * 114.0f;
			Fit_Field(canvas, fx, fy, fw0, LIGHT_LABELS[i], SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
			Text_Field(ID_LIGHT_FIELD, i, fx, fy + 32.0f, fw0, fh, LightText[i], 20, ",;");
			if (LightBad[i]) canvas.Fill(fx, fy + 32.0f, 4.0f, fh, SHELL_AMBER);
		}

		Render_Light_Swatch(canvas, COL0_X + pad_in, py + 472.0f, COL0_W - pad_in * 2.0f, 390.0f,
			Draft.Light.Ambient, Draft.Light.Red, Draft.Light.Green, Draft.Light.Blue,
			Draft.Light.Ground, Draft.Light.Level, "NORMAL PREVIEW");

		char norm_summary[128];
		std::snprintf(norm_summary, sizeof(norm_summary), "Ambient %d%%  RGB %d%% / %d%% / %d%%",
			int(std::lround(Draft.Light.Ambient * 100.0)),
			int(std::lround(Draft.Light.Red * 100.0)),
			int(std::lround(Draft.Light.Green * 100.0)),
			int(std::lround(Draft.Light.Blue * 100.0)));
		Fit_Field(canvas, COL0_X + pad_in, py + 892.0f, COL0_W - pad_in * 2.0f, norm_summary, SHELL_FONT_MONO, 22.0f, SHELL_SOFT);
		Fit_Field(canvas, COL0_X + pad_in, py + 938.0f, COL0_W - pad_in * 2.0f,
			"Neutral daylight is Ambient 1.0, RGB 1.0 / 1.0 / 1.0, Ground 0.0, Level 0.016.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);

		// Right panel: Ion storm lighting.
		Shell_Open_Ground(canvas, COL1_X, py, COL1_W, ph);
		Fit_Field(canvas, COL1_X + pad_in, py + 24.0f, 460.0f, "ION STORM LIGHTING", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE);
		Form_Button(ID_LIGHT_COPY_NORMAL, 0, COL1_X + COL1_W - pad_in - 232.0f * 2.0f - 16.0f, py + 16.0f, 232.0f, 48.0f, "COPY NORMAL");
		Form_Button(ID_LIGHT_CLEAR_STORM, 0, COL1_X + COL1_W - pad_in - 232.0f, py + 16.0f, 232.0f, 48.0f, "CLEAR STORM", Draft.Light.HasIonKeys);
		Tip(COL1_X + COL1_W - pad_in - 232.0f, py + 16.0f, 232.0f, 48.0f, "Removes custom storm lighting so the theatre's own storm colour is used.");

		Check_Field(ID_LIGHT_HAS_ION, 0, COL1_X + pad_in, py + 82.0f, COL1_W - pad_in * 2.0f, 50.0f,
			"Custom storm lighting (off uses theatre default)", Draft.Light.HasIonKeys);

		float const fw1 = (COL1_W - pad_in * 2.0f - 36.0f) * 0.5f;
		for (int i = 0; i < 6; ++i) {
			int const idx = 6 + i;
			float const fx = COL1_X + pad_in + float(i % 2) * (fw1 + 36.0f);
			float const fy = py + 148.0f + float(i / 2) * 104.0f;
			Fit_Field(canvas, fx, fy, fw1, LIGHT_LABELS[idx], SHELL_FONT_MONO, 21.0f,
				Draft.Light.HasIonKeys ? SHELL_MUTED : SHELL_RULE2);
			Text_Field(ID_LIGHT_FIELD, idx, fx, fy + 30.0f, fw1, 56.0f, LightText[idx], 20, ",;");
			if (LightBad[idx]) canvas.Fill(fx, fy + 30.0f, 4.0f, 56.0f, SHELL_AMBER);
		}

		// Compute effective storm preview (theatre default when HasIonKeys is off, matching scenario.cpp:5984-5995).
		double s_amb = Draft.Light.IonAmbient;
		double s_red = Draft.Light.IonRed;
		double s_grn = Draft.Light.IonGreen;
		double s_blu = Draft.Light.IonBlue;
		double s_gnd = Draft.Light.IonGround;
		double s_lvl = Draft.Light.IonLevel;
		char const * storm_caption = "STORM PREVIEW (CUSTOM)";
		if (!Draft.Light.HasIonKeys) {
			TheaterType const th = Find_Theater_Type(Draft.Theater);
			StormLight::Tint const * const st = StormLight::For_Theater(th);
			if (st != nullptr) {
				s_amb = double(StormLight::Ambient(int(std::lround(Draft.Light.Ambient * 100.0)))) / 100.0;
				s_red = double(st->Red) / 100.0;
				s_grn = double(st->Green) / 100.0;
				s_blu = double(st->Blue) / 100.0;
				s_gnd = Draft.Light.Ground;
				s_lvl = Draft.Light.Level;
				storm_caption = "STORM PREVIEW (THEATRE DEFAULT)";
			} else {
				s_amb = Draft.Light.Ambient;
				s_red = Draft.Light.Red;
				s_grn = Draft.Light.Green;
				s_blu = Draft.Light.Blue;
				s_gnd = Draft.Light.Ground;
				s_lvl = Draft.Light.Level;
				storm_caption = "STORM PREVIEW (FOLLOWS NORMAL)";
			}
		}
		Render_Light_Swatch(canvas, COL1_X + pad_in, py + 472.0f, COL1_W - pad_in * 2.0f, 390.0f,
			s_amb, s_red, s_grn, s_blu, s_gnd, s_lvl, storm_caption);

		char storm_summary[128];
		std::snprintf(storm_summary, sizeof(storm_summary), "Storm ambient %d%%  RGB %d%% / %d%% / %d%%",
			int(std::lround(s_amb * 100.0)),
			int(std::lround(s_red * 100.0)),
			int(std::lround(s_grn * 100.0)),
			int(std::lround(s_blu * 100.0)));
		Fit_Field(canvas, COL1_X + pad_in, py + 892.0f, COL1_W - pad_in * 2.0f, storm_summary, SHELL_FONT_MONO, 22.0f, SHELL_SOFT);
		Fit_Field(canvas, COL1_X + pad_in, py + 938.0f, COL1_W - pad_in * 2.0f,
			"Editing any storm value turns custom storm lighting on.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
	}

	void Render_Rules(ShellCanvasClass & canvas)
	{
		float const py = 192.0f;
		float const ph = 1104.0f;
		float const pad_in = 32.0f;

		// Left panel: [Basic] world & growth flags + InitTime + Percent.
		Shell_Open_Ground(canvas, COL0_X, py, COL0_W, ph);
		Fit_Field(canvas, COL0_X + pad_in, py + 24.0f, COL0_W - pad_in * 2.0f, "WORLD & GROWTH", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE);

		static char const * const BASIC_LABELS[10] = {
			"Tiberium grows",
			"Veins grow",
			"Ice grows",
			"Ice breaks",
			"Tiberium death makes visceroid",
			"Free radar",
			"Ignore global AI triggers",
			"Use multiplayer AI base nodes",
			"Trucks drop crates",
			"Trains drop crates"
		};
		float const bw = (COL0_W - pad_in * 2.0f - 24.0f) * 0.5f;
		for (int i = 0; i < 10; ++i) {
			float const cx = COL0_X + pad_in + float(i / 5) * (bw + 24.0f);
			float const cy = py + 84.0f + float(i % 5) * 68.0f;
			Check_Field(ID_BASIC_FLAG, i, cx, cy, bw, 56.0f, BASIC_LABELS[i], Get_Basic_Flag(i));
		}

		Shell_Row_Rule(canvas, COL0_X + pad_in, py + 452.0f, COL0_W - pad_in * 2.0f);
		Fit_Field(canvas, COL0_X + pad_in, py + 480.0f, COL0_W - pad_in * 2.0f, "CLOCK & COMPLETION", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);

		float const nw = (COL0_W - pad_in * 2.0f - 36.0f) * 0.5f;
		Fit_Field(canvas, COL0_X + pad_in, py + 536.0f, nw, "Initial timer", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_INIT_TIME, 0, COL0_X + pad_in, py + 568.0f, nw, 60.0f, Draft.Mission.InitTime, 0, 1000000);
		Tip(COL0_X + pad_in, py + 568.0f, nw, 60.0f, "Starting clock value for the scenario (default 10000).");

		float const px = COL0_X + pad_in + nw + 36.0f;
		Fit_Field(canvas, px, py + 536.0f, nw, "Completion percent", SHELL_FONT_MONO, 22.0f, SHELL_MUTED);
		Number_Field(ID_PERCENT, 0, px, py + 568.0f, nw, 60.0f, Draft.Mission.Percent, 0, 100);
		Tip(px, py + 568.0f, nw, 60.0f, "Scenario completion percentage used by campaign scoring (0 to 100).");

		Shell_Row_Rule(canvas, COL0_X + pad_in, py + 660.0f, COL0_W - pad_in * 2.0f);
		Fit_Field(canvas, COL0_X + pad_in, py + 686.0f, COL0_W - pad_in * 2.0f, "URBAN & RAIL TRAFFIC", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);

		auto crowds_label = [](MapSettings::CrowdsOverride v) -> char const * {
			switch (v) {
			case MapSettings::CrowdsOverride::NONE:   return "Off (None)";
			case MapSettings::CrowdsOverride::SPARSE: return "Sparse (Low)";
			case MapSettings::CrowdsOverride::RICH:   return "Rich (High)";
			case MapSettings::CrowdsOverride::AUTO:
			default:                                  return "Auto (theatre default)";
			}
		};
		auto override_label = [](MapSettings::OverrideChoice v) -> char const * {
			switch (v) {
			case MapSettings::OverrideChoice::YES:  return "Enabled (yes)";
			case MapSettings::OverrideChoice::NO:   return "Disabled (no)";
			case MapSettings::OverrideChoice::AUTO:
			default:                                return "Auto (theatre default)";
			}
		};
		auto brake_label = [](MapSettings::OverrideChoice v) -> char const * {
			switch (v) {
			case MapSettings::OverrideChoice::YES:  return "Brake for heavy (yes)";
			case MapSettings::OverrideChoice::NO:   return "Crush on track (no)";
			case MapSettings::OverrideChoice::AUTO:
			default:                                return "Auto (theatre default)";
			}
		};

		Fit_Field(canvas, COL0_X + pad_in, py + 738.0f, nw, "Urban crowds ([Weather] Crowds)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Pick_Field(ID_URBAN_CROWDS, 0, COL0_X + pad_in, py + 770.0f, nw, 58.0f, crowds_label(Draft.Urban.Crowds));
		Tip(COL0_X + pad_in, py + 770.0f, nw, 58.0f, "Overrides pedestrian and civic crowd density for this map. Auto uses theatre defaults.");

		Fit_Field(canvas, px, py + 738.0f, nw, "Urban director ([UrbanDirector])", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Pick_Field(ID_URBAN_DIRECTOR, 0, px, py + 770.0f, nw, 58.0f, override_label(Draft.Urban.UrbanDirector));
		Tip(px, py + 770.0f, nw, 58.0f, "Enables or disables the urban traffic, geofence, and crowd coordinator for this map.");

		Fit_Field(canvas, COL0_X + pad_in, py + 856.0f, nw, "Ambient trains ([RailTraffic])", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Pick_Field(ID_RAIL_TRAFFIC, 0, COL0_X + pad_in, py + 888.0f, nw, 58.0f, override_label(Draft.Urban.RailTraffic));
		Tip(COL0_X + pad_in, py + 888.0f, nw, 58.0f, "Overrides whether ambient trains run on this map's railway corridors.");

		Fit_Field(canvas, px, py + 856.0f, nw, "Train heavy braking (BrakeForHeavy)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Pick_Field(ID_RAIL_BRAKE_HEAVY, 0, px, py + 888.0f, nw, 58.0f, brake_label(Draft.Urban.BrakeForHeavy));
		Tip(px, py + 888.0f, nw, 58.0f, "Controls whether trains brake for heavy vehicles/MCVs on tracks or crush them.");

		Fit_Field(canvas, COL0_X + pad_in, py + 974.0f, COL0_W - pad_in * 2.0f,
			"Auto omits the override so theatre defaults apply; [UrbanGeofences] stays untouched.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);

		// Right panel: all 14 [SpecialFlags].
		Shell_Open_Ground(canvas, COL1_X, py, COL1_W, ph);
		Fit_Field(canvas, COL1_X + pad_in, py + 24.0f, COL1_W - pad_in * 2.0f, "SPECIAL FLAGS", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE);

		static char const * const SPECIAL_LABELS[14] = {
			"Tiberium grows",
			"Tiberium spreads",
			"Explosive Tiberium",
			"Destroyable bridges",
			"MCV redeploy",
			"Initial veteran units",
			"Fixed alliances",
			"Harvester truce",
			"Fog of war",
			"Shroud",
			"Inert (no firing)",
			"Ion storms",
			"Meteorites",
			"Visceroids"
		};
		float const sw = (COL1_W - pad_in * 2.0f - 24.0f) * 0.5f;
		for (int i = 0; i < 14; ++i) {
			float const cx = COL1_X + pad_in + float(i / 7) * (sw + 24.0f);
			float const cy = py + 84.0f + float(i % 7) * 68.0f;
			Check_Field(ID_SPECIAL_FLAG, i, cx, cy, sw, 56.0f, SPECIAL_LABELS[i], Get_Special_Flag(i));
		}

		Fit_Field(canvas, COL1_X + pad_in, py + 596.0f, COL1_W - pad_in * 2.0f,
			"In skirmish and multiplayer, lobby rules can override these flags.", SHELL_FONT_BODY, 23.0f, SHELL_MUTED);

		Shell_Row_Rule(canvas, COL1_X + pad_in, py + 660.0f, COL1_W - pad_in * 2.0f);
		Fit_Field(canvas, COL1_X + pad_in, py + 686.0f, COL1_W - pad_in * 2.0f, "ROAD TRAFFIC & RESPONDERS", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);

		float const rw = (COL1_W - pad_in * 2.0f - 36.0f) * 0.5f;
		float const rpx = COL1_X + pad_in + rw + 36.0f;

		Fit_Field(canvas, COL1_X + pad_in, py + 738.0f, rw, "Ambient cars ([RoadTraffic] Enabled)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Pick_Field(ID_ROAD_TRAFFIC, 0, COL1_X + pad_in, py + 770.0f, rw, 58.0f, override_label(Draft.Urban.RoadTraffic));
		Tip(COL1_X + pad_in, py + 770.0f, rw, 58.0f, "Overrides whether ambient civilian cars drive on this map's paved roads.");

		Fit_Field(canvas, rpx, py + 738.0f, rw, "Responders ([RoadTraffic] Responders)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Pick_Field(ID_ROAD_RESPONDERS, 0, rpx, py + 770.0f, rw, 58.0f, override_label(Draft.Urban.RoadResponders));
		Tip(rpx, py + 770.0f, rw, 58.0f, "Controls whether police, fire rescue, and ambulance responders dispatch on this map.");

		Fit_Field(canvas, COL1_X + pad_in, py + 860.0f, COL1_W - pad_in * 2.0f,
			"Auto omits the override so theatre and lobby defaults apply.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
	}

	void Render_Mission(ShellCanvasClass & canvas)
	{
		float const fh = 56.0f;
		float const half_w = (COL0_W - 36.0f) * 0.5f;
		float const col0b_x = COL0_X + half_w + 36.0f;

		// Row 0: Player house & Theme.
		Fit_Field(canvas, COL0_X, 192.0f, half_w, "Player house", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		bool player_missing = false;
		std::string const player_shown = Resolve_House_Shown(Draft.Mission.Player, player_missing);
		Pick_Field(ID_MSN_PLAYER, 0, COL0_X, 222.0f, half_w, fh, player_shown, player_missing);

		Fit_Field(canvas, col0b_x, 192.0f, half_w, "Music theme", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		bool theme_missing = false;
		std::string const theme_shown = Resolve_Theme_Shown(Draft.Mission.Theme, theme_missing);
		Pick_Field(ID_MSN_THEME, 0, col0b_x, 222.0f, half_w, fh, theme_shown, theme_missing);

		// Row 1: Speech side & Sidebar side.
		Fit_Field(canvas, COL0_X, 294.0f, half_w, "EVA / speech side", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		bool speech_missing = false;
		std::string const speech_shown = Resolve_Side_Shown(Draft.Mission.SpeechSide, speech_missing);
		Pick_Field(ID_MSN_SPEECH, 0, COL0_X, 324.0f, half_w, fh, speech_shown, speech_missing);

		Fit_Field(canvas, col0b_x, 294.0f, half_w, "Sidebar side", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		bool sidebar_missing = false;
		std::string const sidebar_shown = Resolve_Side_Shown(Draft.Mission.SidebarSide, sidebar_missing);
		Pick_Field(ID_MSN_SIDEBAR, 0, col0b_x, 324.0f, half_w, fh, sidebar_shown, sidebar_missing);

		// Row 2: Next / Alternate next scenario.
		Fit_Field(canvas, COL0_X, 396.0f, half_w, "Next scenario", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Text_Field(ID_MSN_NEXT, 0, COL0_X, 426.0f, half_w, fh, Draft.Mission.NextScenario, 64, ";");

		Fit_Field(canvas, col0b_x, 396.0f, half_w, "Alternate next scenario", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Text_Field(ID_MSN_ALTNEXT, 0, col0b_x, 426.0f, half_w, fh, Draft.Mission.AltNextScenario, 64, ";");

		// Row 3: Briefing text editor + live wrapped preview.
		size_t const brief_bytes = Draft.Mission.Briefing.size();
		bool const brief_over = brief_bytes > size_t(MapSettings::MAX_BRIEFING_BYTES);
		Fit_Field(canvas, COL0_X, 498.0f, COL0_W - 240.0f, "Briefing (use @ for new paragraph)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		std::string const brief_count = std::to_string(brief_bytes) + " / " + std::to_string(MapSettings::MAX_BRIEFING_BYTES) + " bytes";
		canvas.Text(COL0_X + COL0_W, 498.0f, brief_count.c_str(), SHELL_FONT_MONO, 21.0f,
			brief_over ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		Text_Field(ID_MSN_BRIEFING, 0, COL0_X, 528.0f, COL0_W, fh, BriefingText, MapSettings::MAX_BRIEFING_BYTES * 2, ";");
		if (brief_over) canvas.Fill(COL0_X, 528.0f, 4.0f, fh, SHELL_AMBER);

		Render_Briefing_Preview(canvas, COL0_X, 598.0f, COL0_W, 224.0f);

		// Row 4: Carry-over, Dropships, Home cells.
		float const third_w = (COL0_W - 48.0f) / 3.0f;
		Fit_Field(canvas, COL0_X, 842.0f, third_w, "Carry-over (0.0 to 1.0)", SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
		Text_Field(ID_MSN_CARRY_MONEY, 0, COL0_X, 872.0f, third_w, fh, CarryMoneyText, 16, ",;");
		if (CarryMoneyBad) canvas.Fill(COL0_X, 872.0f, 4.0f, fh, SHELL_AMBER);

		float const t1_x = COL0_X + third_w + 24.0f;
		Fit_Field(canvas, t1_x, 842.0f, third_w, "Carry-over cap", SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
		Number_Field(ID_MSN_CARRY_CAP, 0, t1_x, 872.0f, third_w, fh, Draft.Mission.CarryOverCap, 0, 1000000);

		float const t2_x = t1_x + third_w + 24.0f;
		Fit_Field(canvas, t2_x, 842.0f, third_w, "Starting dropships", SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
		Number_Field(ID_MSN_DROPSHIPS, 0, t2_x, 872.0f, third_w, fh, Draft.Mission.StartingDropships, 0, 3);

		Fit_Field(canvas, COL0_X, 944.0f, half_w, "Home waypoint", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Number_Field(ID_MSN_HOME, 0, COL0_X, 974.0f, half_w, fh, Draft.Mission.HomeCell, 0, WAYPT_COUNT - 1);

		Fit_Field(canvas, col0b_x, 944.0f, half_w, "Alternate home waypoint", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		Number_Field(ID_MSN_ALTHOME, 0, col0b_x, 974.0f, half_w, fh, Draft.Mission.AltHomeCell, 0, WAYPT_COUNT - 1);

		// Row 5: 6 Mission flags (2 rows of 3).
		static char const * const MSN_FLAGS[6] = {
			"End of campaign", "Skip score screen", "One time only",
			"Skip map select", "Carry timer", "Fill silos at start"
		};
		for (int i = 0; i < 6; ++i) {
			float const fx = COL0_X + float(i % 3) * (third_w + 24.0f);
			float const fy = 1054.0f + float(i / 3) * 60.0f;
			Check_Field(ID_MSN_FLAG, i, fx, fy, third_w, 52.0f, MSN_FLAGS[i], Get_Mission_Flag(i));
		}

		// Right column: 7 Film pickers inside a quiet panel.
		float const pad_in = 32.0f;
		Shell_Open_Ground(canvas, COL1_X, 192.0f, COL1_W, 990.0f);
		Fit_Field(canvas, COL1_X + pad_in, 214.0f, COL1_W - pad_in * 2.0f, "FILMS", SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE);

		for (int i = 0; i < 7; ++i) {
			float const ry = 266.0f + float(i) * 124.0f;
			Fit_Field(canvas, COL1_X + pad_in, ry, COL1_W - pad_in * 2.0f, FILM_LABELS[i], SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
			bool missing = false;
			std::string const shown = Resolve_Film_Shown(Film_Ref(Draft, i), missing);
			Pick_Field(ID_MSN_FILM, i, COL1_X + pad_in, ry + 32.0f, COL1_W - pad_in * 2.0f, 58.0f, shown, missing);
		}
	}

	void Render_Briefing_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h)
	{
		Shell_Open_Ground(canvas, x, y, w, h);
		if (BriefingText.empty()) {
			canvas.Text(x + 20.0f, y + 18.0f, "No briefing text.", SHELL_FONT_BODY, 23.0f, SHELL_MUTED);
			return;
		}

		std::vector<std::string> paragraphs;
		size_t pos = 0;
		while (pos <= BriefingText.size()) {
			size_t const at = BriefingText.find('@', pos);
			std::string para = (at == std::string::npos) ? BriefingText.substr(pos) : BriefingText.substr(pos, at - pos);
			while (!para.empty() && para.front() == ' ') para.erase(para.begin());
			while (!para.empty() && para.back() == ' ') para.pop_back();
			paragraphs.push_back(std::move(para));
			if (at == std::string::npos) break;
			pos = at + 1;
		}

		canvas.Set_Clip(x + 14.0f, y + 10.0f, w - 28.0f, h - 20.0f);
		float ry = y + 16.0f;
		float const max_y = y + h - 16.0f;
		for (size_t p = 0; p < paragraphs.size() && ry + 22.0f <= max_y; ++p) {
			if (p > 0) ry += 12.0f;
			if (paragraphs[p].empty()) continue;
			for (std::string const & line : Shell_Wrap(canvas, paragraphs[p].c_str(), SHELL_FONT_BODY, 22.0f, w - 40.0f)) {
				if (ry + 22.0f > max_y) break;
				canvas.Text(x + 20.0f, ry, line.c_str(), SHELL_FONT_BODY, 22.0f, SHELL_SOFT);
				ry += 30.0f;
			}
		}
		canvas.Set_Clip(0.0f, 0.0f, WIDTH, HEIGHT);
	}

	std::string Resolve_House_Shown(std::string const & raw, bool & missing) const
	{
		missing = false;
		if (raw.empty()) return "Default (first house)";
		for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::HOUSE)) {
			if (Case_Equal(r.Id, raw)) return r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
		}
		for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::HOUSE_NAME)) {
			if (Case_Equal(item.Id, raw)) return item.Name.empty() ? Shown_Name(item.Id) : item.Name;
		}
		missing = true;
		return Shown_Name(raw);
	}

	std::string Resolve_Side_Shown(std::string const & raw, bool & missing) const
	{
		missing = false;
		if (raw.empty()) return "Default (from player side)";
		if (Case_Equal(raw, "GDI") || Case_Equal(raw, "Nod")) return raw;
		for (int i = 0; i < Sides.Count(); ++i) {
			if (Sides[i] && Sides[i]->Name() && Case_Equal(Sides[i]->Name(), raw)) return Sides[i]->Name();
		}
		missing = true;
		return Shown_Name(raw);
	}

	std::string Resolve_Theme_Shown(std::string const & raw, bool & missing) const
	{
		missing = false;
		if (Is_Empty_Or_None(raw)) return "Default";
		for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::THEME)) {
			if (Case_Equal(item.Id, raw)) return item.Name.empty() ? Shown_Name(item.Id) : item.Name;
		}
		missing = true;
		return Shown_Name(raw);
	}

	std::string Resolve_Film_Shown(std::string const & raw, bool & missing) const
	{
		missing = false;
		if (Is_Empty_Or_None(raw)) return "None";
		for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::MOVIE)) {
			if (Case_Equal(item.Id, raw)) return item.Name.empty() ? Shown_Name(item.Id) : item.Name;
		}
		missing = true;
		return Shown_Name(raw);
	}

	void Render_Footer(ShellCanvasClass & canvas)
	{
		Shell_Row_Rule(canvas, PAD, HEIGHT - 168.0f, INNER_W);

		float const btn_y = HEIGHT - 44.0f - 96.0f;
		float const btn_w = 340.0f;
		float const msg_w = INNER_W - btn_w * 2.0f - 64.0f;
		bool const valid = ValidationError.empty();
		bool const can_apply = (valid && Has_Changes()) || Text_Active();

		if (!ValidationError.empty()) {
			Fit_Field(canvas, PAD, btn_y + 30.0f, msg_w, ValidationError.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_AMBER);
		} else if (!ApplyError.empty()) {
			Fit_Field(canvas, PAD, btn_y + 30.0f, msg_w, ApplyError.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_AMBER);
		} else if (Has_Changes()) {
			Fit_Field(canvas, PAD, btn_y + 32.0f, msg_w, "Applying updates the map for the next start or Reset.", SHELL_FONT_BODY, 24.0f, SHELL_MUTED);
		}

		Form_Button(ID_APPLY, 0, WIDTH - PAD - btn_w * 2.0f - 24.0f, btn_y, btn_w, 96.0f, "APPLY", can_apply);
		Form_Button(ID_CANCEL, 0, WIDTH - PAD - btn_w, btn_y, btn_w, 96.0f, "CANCEL");
	}

	void Try_Apply()
	{
		Leave_Field();
		Refresh_Validation();
		if (!Loaded || !MapSession::Is_Open() || !ValidationError.empty()) return;
		if (!Has_Changes()) {
			Form_Close(0);
			return;
		}

		bool wrote = false;
		bool const changed = MapSession::Change_Text("Map settings", [&](MapText::Document & doc) {
			wrote = MapSettings::Write(doc, Before, Draft);
		});
		if (!changed && !wrote) {
			Form_Close(0);
			return;
		}
		Form_Close(1);
	}

	int ActiveTab = TAB_GENERAL;
	bool Loaded = false;
	MapSettings::Settings Before;
	MapSettings::Settings Draft;
	std::string NameText;
	std::string AuthorText;
	std::string BriefingText;
	std::array<std::string, 12> LightText;
	std::array<bool, 12> LightBad{};
	std::string CarryMoneyText;
	bool CarryMoneyBad = false;
	std::string LoadError;
	std::string ValidationError;
	std::string ApplyError;
	std::vector<std::string> OpenChoices;
};

} // namespace


namespace MapSettings {

void Request_Settings_Dialog()
{
	if (!MapSession::Is_Open()) return;
	SpecialDialog = SDLG_MAP_SETTINGS;
}


void Shell_Map_Settings_Page()
{
	if (!Shell_Dialogs_Available() || !MapSession::Is_Open()) return;
	ShellMapSettingsClass page;
	page.Run();
}

}
