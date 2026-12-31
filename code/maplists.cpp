// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "maplists.h"

#include "_rules.h"
#include "_weapon.h"
#include "accessoptions.h"
#include "addon.h"
#include "airctype.h"
#include "aitrig.h"
#include "animtype.h"
#include "benchplay.h"
#include "builtype.h"
#include "captions.h"
#include "ccfile.h"
#include "ccini.h"
#include "devoptions.h"
#include "evaregistry.h"
#include "gamemode.h"
#include "globals.h"
#include "houstype.h"
#include "infatype.h"
#include "langrulesload.h"
#include "movie.h"
#include "psystype.h"
#include "rules.h"
#include "scenario.h"
#include "scenvarstore.h"
#include "scheme.h"
#include "script.h"
#include "session.h"
#include "shellscreen.h"
#include "side.h"
#include "suprtype.h"
#include "taskforc.h"
#include "teamtype.h"
#include "theme.h"
#include "tutorial.h"
#include "unittype.h"
#include "vanimtype.h"
#include "voc.h"
#include "vox.h"
#include "waypoint.hh"
#include "waypointname.h"
#include "weapon.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

extern DynamicVectorClass<VocClass *> Vocs;

namespace {

constexpr size_t MAX_CAPTION_FILE = 1024 * 1024;
constexpr size_t INI_NAME_MAX = 24;
constexpr size_t SCRIPT_TF_NAME_MAX = 23;


bool Equals_CI(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) return false;
	}
	return true;
}


std::string Upper_Ascii(std::string_view text)
{
	std::string out(text);
	for (char & ch : out) {
		if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - ('a' - 'A'));
	}
	return out;
}


std::string Display_Name(char const * name)
{
	if (name == nullptr || name[0] == '\0') return {};
	return Shell_From_Ansi(name);
}


// Matches INIClass::Get_Int (ini.cpp:1327-1346): $hex, hexh, or atoi decimal.
int Parse_Ini_Int(std::string_view raw, int def)
{
	if (raw.empty()) return def;
	std::string copy(raw);
	int value = def;
	if (copy[0] == '$') {
		std::sscanf(copy.c_str(), "$%x", &value);
		return value;
	}
	if (std::tolower(static_cast<unsigned char>(copy.back())) == 'h') {
		std::sscanf(copy.c_str(), "%xh", &value);
		return value;
	}
	return std::atoi(copy.c_str());
}


// Positive decimal integer key for [Tutorial], or -1 for non-numeric keys.
int Parse_NonNeg_Int(std::string_view key)
{
	if (key.empty()) return -1;
	long long value = 0;
	for (char ch : key) {
		if (ch < '0' || ch > '9') return -1;
		value = value * 10 + (ch - '0');
		if (value > INT_MAX) return -1;
	}
	return static_cast<int>(value);
}


// Matches TFind_Or_Make (findmake.h:22-36) and TStringID<24> truncation (stringid.h:80-85).
bool Add_Unique(std::vector<std::string> & list, std::string_view raw, size_t max_len)
{
	if (raw.empty()) return false;
	if (raw.size() > max_len) raw = raw.substr(0, max_len);
	if (Equals_CI(raw, "none") || Equals_CI(raw, "<none>")) return false;
	if (raw.size() > INI_NAME_MAX) raw = raw.substr(0, INI_NAME_MAX);
	for (std::string const & existing : list) {
		if (Equals_CI(existing, raw)) return false;
	}
	list.emplace_back(raw);
	return true;
}


bool Contains_CI(std::vector<std::string> const & list, std::string_view raw)
{
	for (std::string const & existing : list) {
		if (Equals_CI(existing, raw)) return true;
	}
	return false;
}


bool Valid_Find_Name(std::string_view raw)
{
	return !raw.empty() && !Equals_CI(raw, "none") && !Equals_CI(raw, "<none>");
}


// Cached read-only overlay loader matching RulesClass::Initialize (rules.cpp:150-185).
CCINIClass const * Load_Cached_Overlay(char const * primary, char const * fallback = nullptr, bool lang_check = false)
{
	struct Cached {
		std::string Key;
		bool Available = false;
		CCINIClass Ini;
	};
	static std::vector<std::unique_ptr<Cached>> cache;

	std::string key = primary ? primary : "";
	if (fallback) {
		key += '|';
		key += fallback;
	}
	if (lang_check) key += "|lang";

	for (auto const & entry : cache) {
		if (entry->Key == key) return entry->Available ? &entry->Ini : nullptr;
	}

	auto entry = std::make_unique<Cached>();
	entry->Key = std::move(key);
	CCFileClass file(primary);
	if (!file.Is_Available() && fallback != nullptr) {
		file.Set_Name(fallback);
	}
	bool const avail = file.Is_Available() == true;
	if (avail) {
		if (lang_check) {
			int const loaded = entry->Ini.Load(file, LangRulesLoad::USE_DIGEST_CHECK);
			entry->Available = LangRulesLoad::Should_Apply(LangRulesLoad::Evaluate_Load(avail, loaded));
		} else if (entry->Ini.Load(file, false)) {
			entry->Available = true;
		}
	}
	CCINIClass const * result = entry->Available ? &entry->Ini : nullptr;
	cache.push_back(std::move(entry));
	return result;
}


// Mirrors RulesClass::Do_HouseTypes (rules.cpp:2228-2240).
void Read_Houses_From_INI(CCINIClass const & ini, std::vector<std::string> & out)
{
	char buffer[32];
	int const count = ini.Entry_Count("Houses");
	for (int i = 0; i < count; ++i) {
		if (ini.Get_String("Houses", ini.Get_Entry("Houses", i), "", buffer, sizeof(buffer))) {
			Add_Unique(out, buffer, INI_NAME_MAX);
		}
	}
}


// Mirrors TeamTypeClass::Read_INI's Script= and TaskForce= Find_Or_Make calls (teamtype.cpp:710, 756-757).
void Read_Team_Refs(CCINIClass const & ini, char const * ininame, std::vector<std::string> & scripts, std::vector<std::string> & taskforces)
{
	if (!ini.Section_Present(ininame)) return;
	char buffer[128];
	if (ini.Get_String(ininame, "Script", "", buffer, sizeof(buffer)) != 0) {
		Add_Unique(scripts, buffer, INI_NAME_MAX);
	}
	if (ini.Get_String(ininame, "TaskForce", "", buffer, sizeof(buffer)) != 0) {
		Add_Unique(taskforces, buffer, INI_NAME_MAX);
	}
}


// Mirrors TeamTypeClass::Read_All (teamtype.cpp:898-918).
void Read_Teams_From_INI(CCINIClass const & ini, std::vector<std::string> & teams, std::vector<std::string> & scripts, std::vector<std::string> & taskforces)
{
	char buffer[32];
	int const count = ini.Entry_Count("TeamTypes");
	for (int i = 0; i < count; ++i) {
		char const * const entry = ini.Get_Entry("TeamTypes", i);
		if (!entry) continue;
		buffer[0] = '\0';
		ini.Get_String("TeamTypes", entry, "", buffer, sizeof(buffer));
		if (ini.Is_Present("TeamTypesAfterMap", buffer)) continue;
		if (!Valid_Find_Name(buffer)) continue;
		std::string name(buffer);
		if (name.size() > INI_NAME_MAX) name.resize(INI_NAME_MAX);
		Add_Unique(teams, name, INI_NAME_MAX);
		Read_Team_Refs(ini, name.c_str(), scripts, taskforces);
	}
}


// Mirrors TeamTypeClass::Read_After_Map (teamtype.cpp:928-942).
void Read_After_Map_From_INI(CCINIClass const & ini, std::vector<std::string> const & before,
	std::vector<std::string> & after, std::vector<std::string> & scripts, std::vector<std::string> & taskforces)
{
	int const count = ini.Entry_Count("TeamTypesAfterMap");
	for (int i = 0; i < count; ++i) {
		char const * const entry = ini.Get_Entry("TeamTypesAfterMap", i);
		if (!entry || !ini.Is_Present(entry)) continue;
		if (!Valid_Find_Name(entry)) continue;
		std::string name(entry);
		if (name.size() > INI_NAME_MAX) name.resize(INI_NAME_MAX);
		if (Contains_CI(before, name) || Contains_CI(after, name)) continue;
		after.push_back(name);
		Read_Team_Refs(ini, name.c_str(), scripts, taskforces);
	}
}


// Mirrors ScriptTypeClass::Read_All (script.cpp:287-305) and TaskForceClass::Read_All (taskforc.cpp:166-184).
void Read_Named_List_From_INI(CCINIClass const & ini, char const * section, std::vector<std::string> & out)
{
	char name[24];
	int const count = ini.Entry_Count(section);
	for (int i = 0; i < count; ++i) {
		char const * const entry = ini.Get_Entry(section, i);
		if (!entry) continue;
		if (ini.Get_String(section, entry, "", name, sizeof(name)) <= 0) continue;
		Add_Unique(out, name, SCRIPT_TF_NAME_MAX);
	}
}


// Mirrors AITriggerTypeClass::Read_All (aitrig.cpp:616-636).
void Read_AITriggers_From_INI(CCINIClass const & ini, std::vector<std::string> & out)
{
	int const count = ini.Entry_Count("AITriggerTypes");
	for (int i = 0; i < count; ++i) {
		char const * const entry = ini.Get_Entry("AITriggerTypes", i);
		if (entry) Add_Unique(out, entry, INI_NAME_MAX);
	}
}


// Announcer captions table from Captions\<language>\speech.csv (mirrors speechcaptions.cpp:80-217).
struct CaptionCache {
	std::unordered_map<std::string, std::string> Table;
	std::string Language;
	bool Loaded = false;

	static void Parse_Csv(std::string const & data, std::vector<std::vector<std::string>> & rows)
	{
		std::vector<std::string> row;
		std::string field;
		bool quoted = false;
		size_t at = (data.size() >= 3
			&& static_cast<unsigned char>(data[0]) == 0xEF
			&& static_cast<unsigned char>(data[1]) == 0xBB
			&& static_cast<unsigned char>(data[2]) == 0xBF) ? 3 : 0;
		for (; at < data.size(); ++at) {
			char const ch = data[at];
			if (quoted) {
				if (ch == '"') {
					if (at + 1 < data.size() && data[at + 1] == '"') {
						field += '"';
						++at;
					} else {
						quoted = false;
					}
				} else {
					field += ch;
				}
			} else if (ch == '"') {
				quoted = true;
			} else if (ch == ',') {
				row.push_back(field);
				field.clear();
			} else if (ch == '\n' || ch == '\r') {
				if (ch == '\r' && at + 1 < data.size() && data[at + 1] == '\n') ++at;
				row.push_back(field);
				field.clear();
				if (row.size() > 1 || !row[0].empty()) rows.push_back(std::move(row));
				row.clear();
			} else {
				field += ch;
			}
		}
		if (!field.empty() || !row.empty()) {
			row.push_back(field);
			rows.push_back(std::move(row));
		}
	}

	bool Read_Language(std::string const & language)
	{
		std::ifstream file(Caption_Folder() + language + "\\speech.csv", std::ios::binary);
		if (!file) return false;
		std::ostringstream stream;
		stream << file.rdbuf();
		std::string const data = stream.str();
		if (data.size() > MAX_CAPTION_FILE) return false;

		std::vector<std::vector<std::string>> rows;
		Parse_Csv(data, rows);
		if (rows.empty()) return false;

		int stem = -1, voice = -1, line = -1;
		for (size_t col = 0; col < rows[0].size(); ++col) {
			if (Equals_CI(rows[0][col], "stem")) stem = static_cast<int>(col);
			else if (Equals_CI(rows[0][col], "voice")) voice = static_cast<int>(col);
			else if (Equals_CI(rows[0][col], "text")) line = static_cast<int>(col);
		}
		if (stem < 0 || voice < 0 || line < 0) return false;

		int const needed = std::max(stem, std::max(voice, line)) + 1;
		for (size_t i = 1; i < rows.size(); ++i) {
			auto const & row = rows[i];
			if (static_cast<int>(row.size()) < needed) continue;
			std::string const & s = row[static_cast<size_t>(stem)];
			std::string const & t = row[static_cast<size_t>(line)];
			if (s.empty() || t.empty()) continue;
			char code = 'A';
			if (Equals_CI(row[static_cast<size_t>(voice)], "EVA")) code = 'E';
			else if (Equals_CI(row[static_cast<size_t>(voice)], "CABAL")) code = 'C';
			Table[Upper_Ascii(s) + "-" + code] = t;
		}
		return !Table.empty();
	}

	void Ensure()
	{
		std::string const language = AccessOptions.CaptionLanguage;
		if (Loaded && Language == language) return;
		Table.clear();
		Loaded = true;
		Language = language;
		if (!Read_Language(language) && !Equals_CI(language, "en")) {
			Read_Language("en");
		}
	}

	std::string Find(std::string_view stem, bool cabal) const
	{
		if (stem.empty()) return {};
		std::string const upper = Upper_Ascii(stem);
		char const first = cabal ? 'C' : 'E';
		char const other = cabal ? 'E' : 'C';
		for (char code : {first, 'A', other}) {
			auto const it = Table.find(upper + "-" + code);
			if (it != Table.end()) return it->second;
		}
		return {};
	}
};

CaptionCache Captions;


std::string Waypoint_Label(int number, int x, int y)
{
	char buffer[96];
	if (number == WAYPT_HOME) {
		std::snprintf(buffer, sizeof(buffer), "Waypoint %d, Home (%d, %d)", number, x, y);
	} else if (number == WAYPT_REINF) {
		std::snprintf(buffer, sizeof(buffer), "Waypoint %d, Reinforcements (%d, %d)", number, x, y);
	} else if (number == WAYPT_SPECIAL) {
		std::snprintf(buffer, sizeof(buffer), "Waypoint %d, Special (%d, %d)", number, x, y);
	} else if (number >= 0 && number < 8 && Session.Type != GAME_NORMAL) {
		std::snprintf(buffer, sizeof(buffer), "Waypoint %d, Start %d (%d, %d)", number, number + 1, x, y);
	} else {
		std::snprintf(buffer, sizeof(buffer), "Waypoint %d (%d, %d)", number, x, y);
	}
	return buffer;
}


template<class T>
void Fill_Named_Types(DynamicVectorClass<T *> const & source, std::vector<MapValue::Item> & out, bool want_name)
{
	out.clear();
	out.reserve(static_cast<size_t>(std::max(0, source.Count())));
	for (int i = 0; i < source.Count(); ++i) {
		T const * const type = source[i];
		if (!type) continue;
		out.push_back({i, type->Name() ? type->Name() : "", want_name ? Display_Name(type->Full_Name()) : ""});
	}
}


template<class T>
bool Compare_Live_List(char const * label, std::vector<std::string> const & expected, DynamicVectorClass<T *> const & live, std::string & why)
{
	int const live_count = live.Count();
	int const exp_count = static_cast<int>(expected.size());
	int const common = std::min(exp_count, live_count);
	for (int i = 0; i < common; ++i) {
		char const * const got = live[i] ? live[i]->Name() : "";
		if (!Equals_CI(expected[static_cast<size_t>(i)], got ? got : "")) {
			char buf[192];
			std::snprintf(buf, sizeof(buf), "%s[%d]: expected '%s', live '%s'",
				label, i, expected[static_cast<size_t>(i)].c_str(), got ? got : "");
			why = buf;
			return false;
		}
	}
	if (exp_count != live_count) {
		char buf[128];
		std::snprintf(buf, sizeof(buf), "%s count: expected %d, live %d", label, exp_count, live_count);
		why = buf;
		return false;
	}
	return true;
}

}


void MapListsClass::Read(MapLogic::Map const * map)
{
	Fill_Named_Types(BuildingTypes, ListBuildings, true);
	Fill_Named_Types(UnitTypes, ListUnits, true);
	Fill_Named_Types(InfantryTypes, ListInfantry, true);
	Fill_Named_Types(AircraftTypes, ListAircraft, true);
	Fill_Named_Types(SuperWeaponTypes, ListSuperWeapons, true);
	Fill_Named_Types(Weapons, ListWeapons, false);
	Fill_Named_Types(AnimTypes, ListAnimations, false);
	Fill_Named_Types(VoxelAnimTypes, ListVoxelAnimations, true);
	Fill_Named_Types(ParticleSystemTypes, ListParticles, false);

	// RulesClass::Color_Schemes creates two entries per colour: [2*n] (IntensityLevels==1, used by text actions 11/133)
	// and [2*n+1] (IntensityLevels!=1, matched by Get_Scheme_Index for [House] Color=).
	ListColours.clear();
	ListColourNames.clear();
	for (int i = 0; i < ColorSchemes.Count(); i += 2) {
		if (!ColorSchemes[i] || !ColorSchemes[i]->Name) continue;
		ListColours.push_back({i / 2, ColorSchemes[i]->Name, ""});
	}
	int colour_seq = 0;
	for (int i = 0; i < ColorSchemes.Count(); ++i) {
		if (!ColorSchemes[i] || !ColorSchemes[i]->Name || ColorSchemes[i]->IntensityLevels == 1) continue;
		ListColourNames.push_back({colour_seq++, ColorSchemes[i]->Name, ""});
	}

	// Waypoints: map text takes precedence over live Scen so edits show up before reload.
	ListWaypoints.clear();
	if (map != nullptr) {
		std::vector<std::pair<int, Cell>> placed;
		for (MapText::Entry const & entry : map->Document().Entries("Waypoints")) {
			int const number = WaypointName::Entry_Number(entry.Key.c_str());
			if (number < 0) continue;
			int const packed = Parse_Ini_Int(entry.Value, 0);
			if (packed == 0) continue;
			placed.push_back({number, Cell(packed % 1000, packed / 1000)});
		}
		std::sort(placed.begin(), placed.end(), [](auto const & a, auto const & b) {return a.first < b.first;});
		ListWaypoints.reserve(placed.size());
		for (auto const & [number, cell] : placed) {
			ListWaypoints.push_back({number, WaypointName::From_Number(number), Waypoint_Label(number, cell.X, cell.Y)});
		}
	} else if (Scen != nullptr) {
		for (int i = 0; i < WAYPT_COUNT; ++i) {
			if (!Scen->Is_Valid_Waypoint(i)) continue;
			Cell const cell = Scen->Get_Waypoint_Cell(i);
			ListWaypoints.push_back({i, WaypointName::From_Number(i), Waypoint_Label(i, cell.X, cell.Y)});
		}
	}

	// Tutorial texts: map [Tutorial] overrides checked before TUTORIAL.INI base (tutorial.cpp:94-110).
	ListTexts.clear();
	std::unordered_set<std::string> seen_text;
	if (map != nullptr) {
		for (MapText::Entry const & entry : map->Document().Entries("Tutorial")) {
			if (entry.Key.empty() || entry.Value.empty()) continue;
			if (seen_text.insert(entry.Key).second) {
				ListTexts.push_back({Parse_NonNeg_Int(entry.Key), entry.Key, Shell_From_Ansi(entry.Value.c_str())});
			}
		}
	} else {
		std::vector<std::pair<int, std::pair<std::string, std::string>>> over_texts;
		for (auto const & [key, value] : TutorialText.Entries(true)) {
			if (key.empty() || value.empty()) continue;
			over_texts.push_back({Parse_NonNeg_Int(key), {key, value}});
		}
		std::sort(over_texts.begin(), over_texts.end(), [](auto const & a, auto const & b) {
			bool const anum = a.first >= 0;
			bool const bnum = b.first >= 0;
			if (anum != bnum) return anum;
			if (anum) return a.first < b.first;
			return a.second.first < b.second.first;
		});
		for (auto const & [num, kv] : over_texts) {
			if (seen_text.insert(kv.first).second) {
				ListTexts.push_back({num, kv.first, Shell_From_Ansi(kv.second.c_str())});
			}
		}
	}
	std::vector<std::pair<int, std::pair<std::string, std::string>>> base_texts;
	for (auto const & [key, value] : TutorialText.Entries(false)) {
		if (key.empty() || value.empty() || seen_text.count(key) != 0) continue;
		base_texts.push_back({Parse_NonNeg_Int(key), {key, value}});
	}
	std::sort(base_texts.begin(), base_texts.end(), [](auto const & a, auto const & b) {
		bool const anum = a.first >= 0;
		bool const bnum = b.first >= 0;
		if (anum != bnum) return anum;
		if (anum) return a.first < b.first;
		return a.second.first < b.second.first;
	});
	for (auto const & [num, kv] : base_texts) {
		ListTexts.push_back({num, kv.first, Shell_From_Ansi(kv.second.c_str())});
	}

	// EVA speech: custom EVA.INI registry if loaded, otherwise Speech[0..VOX_COUNT-1] with captions from speech.csv.
	ListSpeech.clear();
	Captions.Ensure();
	bool const cabal = Scen != nullptr
		&& (Scen->SpeechSide == SIDE_NOD || (Scen->SpeechSide == SIDE_NONE && !Scen->IsGDI));
	EvaRegistry::Registry const & eva = Get_Eva_Registry();
	if (eva.IsCustom) {
		char const * side_name = cabal ? "Nod" : "GDI";
		if (Scen != nullptr) {
			SideType const side = Scen->SpeechSide != SIDE_NONE ? Scen->SpeechSide : (Scen->IsGDI ? SIDE_GDI : SIDE_NOD);
			if (side >= 0 && side < Sides.Count() && Sides[side] != nullptr) {
				side_name = Sides[side]->Name();
			}
		}
		ListSpeech.reserve(eva.Entries.size());
		for (size_t i = 0; i < eva.Entries.size(); ++i) {
			EvaRegistry::Announcement const & entry = eva.Entries[i];
			std::string caption = !entry.Text.empty()
				? Shell_From_Ansi(entry.Text.c_str())
				: Captions.Find(eva.Resolve_Sound_Stem(static_cast<int>(i), side_name), cabal);
			if (caption.empty()) caption = entry.Name;
			ListSpeech.push_back({static_cast<int>(i), entry.Name, std::move(caption)});
		}
	} else {
		ListSpeech.reserve(VOX_COUNT);
		for (int i = 0; i < VOX_COUNT; ++i) {
			std::string id = Speech[i] ? Speech[i] : "";
			std::string caption = Captions.Find(id, cabal);
			if (caption.empty()) caption = id;
			ListSpeech.push_back({i, std::move(id), std::move(caption)});
		}
	}

	// Sounds: Vocs[0..Count-1] have no readable titles in SOUND.INI.
	ListSounds.clear();
	ListSounds.reserve(static_cast<size_t>(std::max(0, Vocs.Count())));
	for (int i = 0; i < Vocs.Count(); ++i) {
		char const * const name = Voc_Name(static_cast<VocType>(i));
		std::string id = name ? name : "";
		ListSounds.push_back({i, id, id});
	}

	// Music themes: Base_Name is the INI id, Full_Name is the track title.
	ListThemes.clear();
	int const theme_count = Theme.Max_Themes();
	ListThemes.reserve(static_cast<size_t>(std::max(0, theme_count)));
	for (int i = 0; i < theme_count; ++i) {
		char const * const base = Theme.Base_Name(static_cast<ThemeType>(i));
		char const * const full = Theme.Full_Name(static_cast<ThemeType>(i));
		std::string id = base ? base : "";
		std::string title = (full && full[0] != '\0') ? Shell_From_Ansi(full) : id;
		ListThemes.push_back({i, std::move(id), std::move(title)});
	}

	// Movies: ART.INI / ARTFS.INI [Movies] have no readable titles.
	ListMovies.clear();
	ListMovies.reserve(static_cast<size_t>(std::max(0, Movies.Count())));
	for (int i = 0; i < Movies.Count(); ++i) {
		std::string id = Movies[i] ? Movies[i] : "";
		ListMovies.push_back({i, id, id});
	}

	// Global variables (RULES.INI [VariableNames]).
	ListGlobals.clear();
	if (Scen != nullptr) {
		for (int i = 0; i < SCEN_GLOBAL_COUNT; ++i) {
			if (Scen->GlobalFlags[i].VariableName[0] == '\0') continue;
			ListGlobals.push_back({i, std::to_string(i), Shell_From_Ansi(Scen->GlobalFlags[i].VariableName)});
		}
	}

	// Local variables: map [VariableNames] takes precedence over Scen->LocalFlags.
	ListLocals.clear();
	if (map != nullptr) {
		std::array<std::string, SCEN_LOCAL_COUNT> names{};
		for (MapText::Entry const & entry : map->Document().Entries("VariableNames")) {
			ScenVarStore::ParsedVarEntry const parsed = ScenVarStore::Parse_Named_Entry(
				entry.Key.c_str(), entry.Value.c_str(), SCEN_LOCAL_COUNT, true);
			if (parsed.Valid) names[static_cast<size_t>(parsed.Index)] = parsed.Name;
		}
		for (int i = 0; i < SCEN_LOCAL_COUNT; ++i) {
			if (names[static_cast<size_t>(i)].empty()) continue;
			ListLocals.push_back({i, std::to_string(i), Shell_From_Ansi(names[static_cast<size_t>(i)].c_str())});
		}
	} else if (Scen != nullptr) {
		for (int i = 0; i < SCEN_LOCAL_COUNT; ++i) {
			if (Scen->LocalFlags[i].VariableName[0] == '\0') continue;
			ListLocals.push_back({i, std::to_string(i), Shell_From_Ansi(Scen->LocalFlags[i].VariableName)});
		}
	}

	// Houses by name: rules base plus map [Houses], with live Full_Name() when loaded.
	ListHouses.clear();
	if (map != nullptr) {
		std::vector<std::string> ids = map->Below().Houses;
		for (MapText::Entry const & entry : map->Document().Entries("Houses")) {
			Add_Unique(ids, entry.Value, INI_NAME_MAX);
		}
		ListHouses.reserve(ids.size());
		for (size_t i = 0; i < ids.size(); ++i) {
			std::string display;
			if (auto mapped = map->Document().Get(ids[i], "Name"); mapped && !mapped->empty()) {
				display = Shell_From_Ansi(mapped->c_str());
			} else {
				for (int h = 0; h < HouseTypes.Count(); ++h) {
					if (HouseTypes[h] && Equals_CI(HouseTypes[h]->Name(), ids[i])) {
						display = Display_Name(HouseTypes[h]->Full_Name());
						break;
					}
				}
			}
			if (display.empty()) display = Shell_From_Ansi(ids[i].c_str());
			ListHouses.push_back({static_cast<int>(i), ids[i], std::move(display)});
		}
	} else {
		Fill_Named_Types(HouseTypes, ListHouses, true);
	}

	// TaskForce members: Infantry -> Unit -> Aircraft (emember.cpp:41-56; buildings are rejected).
	ListTechnos.clear();
	ListTechnos.reserve(static_cast<size_t>(std::max(0, InfantryTypes.Count() + UnitTypes.Count() + AircraftTypes.Count())));
	int seq = 0;
	auto append_technos = [&](auto const & source) {
		for (int i = 0; i < source.Count(); ++i) {
			auto const * const type = source[i];
			if (!type) continue;
			ListTechnos.push_back({seq++, type->Name() ? type->Name() : "", Display_Name(type->Full_Name())});
		}
	};
	append_technos(InfantryTypes);
	append_technos(UnitTypes);
	append_technos(AircraftTypes);
}


std::vector<MapValue::Item> const & MapListsClass::All(MapCatalog::Value kind) const
{
	static std::vector<MapValue::Item> const empty;
	switch (kind) {
	case MapCatalog::Value::BUILDING: return ListBuildings;
	case MapCatalog::Value::UNIT: return ListUnits;
	case MapCatalog::Value::INFANTRY: return ListInfantry;
	case MapCatalog::Value::AIRCRAFT: return ListAircraft;
	case MapCatalog::Value::SUPERWEAPON: return ListSuperWeapons;
	case MapCatalog::Value::WEAPON: return ListWeapons;
	case MapCatalog::Value::ANIMATION: return ListAnimations;
	case MapCatalog::Value::VOXEL_ANIMATION: return ListVoxelAnimations;
	case MapCatalog::Value::PARTICLE: return ListParticles;
	case MapCatalog::Value::COLOUR: return ListColours;
	case MapCatalog::Value::COLOUR_NAME: return ListColourNames;
	case MapCatalog::Value::WAYPOINT:
	case MapCatalog::Value::WAYPOINT_LETTER: return ListWaypoints;
	case MapCatalog::Value::TEXT: return ListTexts;
	case MapCatalog::Value::SPEECH: return ListSpeech;
	case MapCatalog::Value::SOUND: return ListSounds;
	case MapCatalog::Value::THEME: return ListThemes;
	case MapCatalog::Value::MOVIE: return ListMovies;
	case MapCatalog::Value::GLOBAL: return ListGlobals;
	case MapCatalog::Value::LOCAL: return ListLocals;
	case MapCatalog::Value::HOUSE_NAME:
	case MapCatalog::Value::HOUSE_NAMES: return ListHouses;
	case MapCatalog::Value::TECHNO_NAME: return ListTechnos;
	default: return empty;
	}
}


MapLogic::Base Map_Base()
{
	MapLogic::Base base;

	// Houses in RulesClass::Initialize order (rules.cpp:1191-1358).
	if (RuleINI != nullptr) {
		Read_Houses_From_INI(*RuleINI, base.Houses);
	}
	if (CCINIClass const * lang = Load_Cached_Overlay("LANGRULE.INI", nullptr, true)) {
		Read_Houses_From_INI(*lang, base.Houses);
	}
	bool const firestorm = Addon_Enabled(ADDON_FIRESTORM) == true;
	if (firestorm) {
		Read_Houses_From_INI(Rulesets::Firestorm_Rules(), base.Houses);
	}
	if (CCINIClass const * langfs = Load_Cached_Overlay("LANGFS.INI")) {
		Read_Houses_From_INI(*langfs, base.Houses);
	}
	if (Rulesets::Is_Definitive()) {
		if (CCINIClass const * yrini = Load_Cached_Overlay("YRPARITY.INI", "YRPARITY_COMPLETE.INI")) {
			Read_Houses_From_INI(*yrini, base.Houses);
		}
		if (CCINIClass const * spike = Load_Cached_Overlay("TSPIKE.INI")) {
			Read_Houses_From_INI(*spike, base.Houses);
		}
		if (Session.Type == GAME_SKIRMISH && (Dev_Htol_Demo_Enabled() || Benchplay_Is_Htol_Test())) {
			if (CCINIClass const * htol = Load_Cached_Overlay("HTOL.INI")) {
				Read_Houses_From_INI(*htol, base.Houses);
			}
		}
	}
	if (GameModes::Active().RulesOverlay[0] != '\0') {
		CCINIClass modeini;
		if (GameModes::Rules_Overlay(modeini)) {
			Read_Houses_From_INI(modeini, base.Houses);
		}
	}

	// AI lists in scenario.cpp:3042-3081 order: TeamTypeClass::Read_All creates referenced Scripts and TaskForces first.
	CCINIClass const & ai = Rulesets::AI_Rules();
	CCINIClass const * const fs_ai = firestorm ? &Rulesets::Firestorm_AI_Rules() : nullptr;

	Read_Teams_From_INI(ai, base.Teams, base.Scripts, base.TaskForces);
	if (fs_ai) Read_Teams_From_INI(*fs_ai, base.Teams, base.Scripts, base.TaskForces);

	Read_After_Map_From_INI(ai, base.Teams, base.TeamsAfterMap, base.Scripts, base.TaskForces);
	if (fs_ai) Read_After_Map_From_INI(*fs_ai, base.Teams, base.TeamsAfterMap, base.Scripts, base.TaskForces);

	Read_Named_List_From_INI(ai, "ScriptTypes", base.Scripts);
	if (fs_ai) Read_Named_List_From_INI(*fs_ai, "ScriptTypes", base.Scripts);

	Read_Named_List_From_INI(ai, "TaskForces", base.TaskForces);
	if (fs_ai) Read_Named_List_From_INI(*fs_ai, "TaskForces", base.TaskForces);

	Read_AITriggers_From_INI(ai, base.AITriggers);
	if (fs_ai) Read_AITriggers_From_INI(*fs_ai, base.AITriggers);

	return base;
}


bool Map_Lists_Agree(MapLogic::Map const & map, std::string & why)
{
	why.clear();
	MapLogic::Base const & below = map.Below();
	MapText::Document const & doc = map.Document();

	std::vector<std::string> houses = below.Houses;
	for (MapText::Entry const & entry : doc.Entries("Houses")) {
		Add_Unique(houses, entry.Value, INI_NAME_MAX);
	}
	if (!Compare_Live_List("HouseTypes", houses, HouseTypes, why)) return false;

	std::vector<std::string> teams = below.Teams;
	for (MapText::Entry const & entry : doc.Entries("TeamTypes")) {
		std::string val = entry.Value.size() > 31 ? entry.Value.substr(0, 31) : entry.Value;
		if (doc.Get("TeamTypesAfterMap", val).has_value()) continue;
		Add_Unique(teams, val, INI_NAME_MAX);
	}
	for (std::string const & after : below.TeamsAfterMap) {
		Add_Unique(teams, after, INI_NAME_MAX);
	}
	if (!Compare_Live_List("TeamTypes", teams, TeamTypes, why)) return false;

	std::vector<std::string> scripts = below.Scripts;	// Then those the map's teams name, which are read before the list.
	for (MapText::Entry const & entry : doc.Entries("TeamTypes")) {
		if (auto const script = doc.Get(entry.Value, "Script")) Add_Unique(scripts, *script, SCRIPT_TF_NAME_MAX);
	}
	for (MapText::Entry const & entry : doc.Entries("ScriptTypes")) {
		Add_Unique(scripts, entry.Value, SCRIPT_TF_NAME_MAX);
	}
	if (!Compare_Live_List("ScriptTypes", scripts, ScriptTypes, why)) return false;

	// Not the task forces: nothing in a map names them by number, and the game puts those its own teams name first.

	std::vector<std::string> aitriggers = below.AITriggers;
	for (MapText::Entry const & entry : doc.Entries("AITriggerTypes")) {
		Add_Unique(aitriggers, entry.Key, INI_NAME_MAX);
	}
	if (!Compare_Live_List("AITriggerTypes", aitriggers, AITriggerTypes, why)) return false;

	return true;
}
