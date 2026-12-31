// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapcheck.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace MapCheck {

namespace {

using MapCatalog::Entry;
using MapCatalog::Param;
using MapCatalog::Value;
using MapLogic::CellTag;
using MapLogic::Kind;
using MapLogic::MapObject;
using MapLogic::Member;
using MapLogic::Reference;
using MapLogic::Row;
using MapLogic::Step;
using MapLogic::Waypoint;

constexpr int WAYPT_SPECIAL = 100;
constexpr int WAYPT_COUNT = 32767;
constexpr int SPAWN_FIRST = 50;
constexpr int SPAWN_COUNT = 8;
constexpr int PLAYER_AT_FIRST = 4475;
constexpr std::size_t MAX_ID_DEFAULT = 24;
constexpr std::size_t MAX_ID_SHORT = 23;		// char[24] buffers in taskforc.cpp, script.cpp, aitrig.cpp.
constexpr std::size_t MAX_VAR_NAME = 39;		// MAX_VAR_NAME_BUFFER = 40 (scenvarstore.h:22,113).
constexpr std::size_t MAX_TAG_LINE = 127;		// char buffer[128] (tagtype.cpp:216).

char const * const kSpawnNames[SPAWN_COUNT] = {
	"Spawn1", "Spawn2", "Spawn3", "Spawn4", "Spawn5", "Spawn6", "Spawn7", "Spawn8",
};

char const * const kPlayerAtNames[SPAWN_COUNT] = {
	"<Player @ A>", "<Player @ B>", "<Player @ C>", "<Player @ D>",
	"<Player @ E>", "<Player @ F>", "<Player @ G>", "<Player @ H>",
};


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


char Lower_Ascii(char ch) noexcept
{
	return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}


std::string Lower(std::string_view s)
{
	std::string out;
	out.reserve(s.size());
	for (char ch : s) out.push_back(Lower_Ascii(ch));
	return out;
}


bool Equals_CI(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}


bool Is_None_Word(std::string_view s) noexcept
{
	std::string_view const t = Trim(s);
	return t.empty() || Equals_CI(t, "none") || Equals_CI(t, "<none>");
}


bool Is_Spawn_Name(std::string_view s) noexcept
{
	std::string_view const t = Trim(s);
	for (int i = 0; i < SPAWN_COUNT; ++i) {
		if (Equals_CI(t, kSpawnNames[i]) || Equals_CI(t, kPlayerAtNames[i])) return true;
	}
	return false;
}


bool Is_Spawn_Number(int n) noexcept
{
	return (n >= SPAWN_FIRST && n < SPAWN_FIRST + SPAWN_COUNT)
		|| (n >= PLAYER_AT_FIRST && n < PLAYER_AT_FIRST + SPAWN_COUNT);
}


std::optional<int> Parse_Int(std::string_view raw) noexcept
{
	std::string_view s = Trim(raw);
	if (s.empty()) return std::nullopt;
	if (s.front() == '+') {
		s.remove_prefix(1);
		if (s.empty() || s.front() == '-' || s.front() == '+') return std::nullopt;
	}
	int val = 0;
	auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
	if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
	return val;
}


// Matches atoi prefix parsing used by engine INI readers (trigtype.cpp, tevent.cpp, taction.cpp).
int Parse_Atoi(std::string_view raw) noexcept
{
	std::string_view s = Trim(raw);
	if (s.empty()) return 0;
	if (s.front() == '+') s.remove_prefix(1);
	int val = 0;
	std::from_chars(s.data(), s.data() + s.size(), val);
	return val;
}


std::optional<int> Parse_Ini_Int(std::string_view raw) noexcept
{
	std::string_view s = Trim(raw);
	if (s.empty()) return std::nullopt;
	if (s.front() == '$') {
		s.remove_prefix(1);
		if (s.empty()) return std::nullopt;
		unsigned int u = 0;
		auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), u, 16);
		if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
		return static_cast<int>(u);
	}
	if (s.size() > 1 && (s.back() == 'h' || s.back() == 'H')) {
		s.remove_suffix(1);
		unsigned int u = 0;
		auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), u, 16);
		if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
		return static_cast<int>(u);
	}
	return Parse_Int(s);
}


std::optional<int> Parse_Digits(std::string_view key) noexcept
{
	if (key.empty()) return std::nullopt;
	for (char ch : key) {
		if (ch < '0' || ch > '9') return std::nullopt;
	}
	return Parse_Int(key);
}


// Exact decimal index without leading zeros (matches sprintf("%d", i) lookups).
std::optional<int> Parse_Plain_Slot(std::string_view key) noexcept
{
	if (key.empty() || (key.size() > 1 && key.front() == '0')) return std::nullopt;
	return Parse_Digits(key);
}


// Matches WaypointName::To_Number (waypointname.h:40-58).
int Waypoint_Number(std::string_view text) noexcept
{
	std::string_view const s = Trim(text);
	if (s.empty()) return -1;
	int num = 0;
	for (char ch : s) {
		if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
			num = num * 26 + ((ch & 0x1F) - 1) + 1;
			if (num > WAYPT_COUNT) return -1;
		} else {
			return -1;
		}
	}
	return num - 1;
}


// Matches strtok(line, ","): skips empty tokens between commas.
bool Next_NonEmpty_Comma(std::string_view & line, std::string_view & field) noexcept
{
	std::size_t const start = line.find_first_not_of(',');
	if (start == std::string_view::npos) {
		line = {};
		return false;
	}
	line.remove_prefix(start);
	std::size_t const sep = line.find(',');
	if (sep == std::string_view::npos) {
		field = line;
		line = {};
	} else {
		field = line.substr(0, sep);
		line.remove_prefix(sep + 1);
	}
	return true;
}


std::vector<std::string_view> Split_Strtok(std::string_view line)
{
	std::vector<std::string_view> out;
	std::string_view field;
	while (Next_NonEmpty_Comma(line, field)) out.push_back(field);
	return out;
}


std::vector<Step> Parse_Events_Line(std::string_view line)
{
	std::vector<Step> events;
	std::vector<std::string_view> const toks = Split_Strtok(line);
	if (toks.empty()) return events;
	int const wanted = Parse_Atoi(toks[0]);
	std::size_t idx = 1;
	for (int n = 0; n < wanted && idx + 2 < toks.size(); ++n) {
		int const code = Parse_Atoi(toks[idx + 1]);
		int const extra = (code == 3) ? 1 : (code == 4) ? 2 : 0;
		Step s;
		s.Slot.reserve(static_cast<std::size_t>(3 + extra));
		s.Slot.emplace_back(toks[idx++]);
		s.Slot.emplace_back(toks[idx++]);
		s.Slot.emplace_back(toks[idx++]);
		for (int k = 0; k < extra; ++k) {
			if (idx < toks.size()) s.Slot.emplace_back(toks[idx++]);
			else s.Slot.emplace_back("0");
		}
		events.push_back(std::move(s));
	}
	return events;
}


std::vector<Step> Parse_Actions_Line(std::string_view line)
{
	std::vector<Step> actions;
	std::vector<std::string_view> const toks = Split_Strtok(line);
	if (toks.empty()) return actions;
	int const wanted = Parse_Atoi(toks[0]);
	std::size_t const avail = toks.size() - 1;
	int const actual = std::clamp(wanted, 0, static_cast<int>((avail + 7) / 8));
	std::size_t idx = 1;
	for (int n = 0; n < actual; ++n) {
		Step s;
		s.Slot.reserve(8);
		for (int k = 0; k < 8; ++k) {
			if (idx < toks.size()) s.Slot.emplace_back(toks[idx++]);
			else s.Slot.emplace_back("0");
		}
		actions.push_back(std::move(s));
	}
	return actions;
}


enum class AttachNeed { NONE, CELL, OBJECT, CELL_OR_OBJECT };

// Matches Attaches_To(TEventType) in tevent.cpp:864-914.
AttachNeed Event_Attach_Need(int eid) noexcept
{
	switch (eid) {
	case 24: case 25: case 26: case 31:
		return AttachNeed::CELL;
	case 1: case 4:
		return AttachNeed::CELL_OR_OBJECT;
	case 6: case 7: case 29: case 33: case 34: case 35:
	case 38: case 39: case 40: case 41: case 42: case 43: case 44:
	case 48: case 49: case 53: case 54: case 55:
		return AttachNeed::OBJECT;
	default:
		return AttachNeed::NONE;
	}
}


int Diff_Mask(bool easy, bool medium, bool hard) noexcept
{
	return (easy ? 1 : 0) | (medium ? 2 : 0) | (hard ? 4 : 0);
}


// Lazily indexes MapValue::Lists::All(kind) once per Check() call.
class ListCache {
public:
	explicit ListCache(MapValue::Lists const & lists) : Source(lists) {}

	bool Is_Empty(Value kind)
	{
		return Get(kind).Empty;
	}

	bool Has_Number(Value kind, int number)
	{
		KindSet const & set = Get(kind);
		return set.Empty || set.Numbers.contains(number);
	}

	bool Has_Id(Value kind, std::string_view id)
	{
		KindSet const & set = Get(kind);
		return set.Empty || set.IdsLower.contains(Lower(Trim(id)));
	}

	bool Has_Id_Or_Name(Value kind, std::string_view text)
	{
		KindSet const & set = Get(kind);
		if (set.Empty) return true;
		std::string const key = Lower(Trim(text));
		return set.IdsLower.contains(key) || set.NamesLower.contains(key);
	}

	bool Foot_Lists_Ready()
	{
		return !Is_Empty(Value::INFANTRY) && !Is_Empty(Value::UNIT) && !Is_Empty(Value::AIRCRAFT);
	}

	bool Has_Foot_Id(std::string_view id)
	{
		std::string const key = Lower(Trim(id));
		return Get(Value::INFANTRY).IdsLower.contains(key)
			|| Get(Value::UNIT).IdsLower.contains(key)
			|| Get(Value::AIRCRAFT).IdsLower.contains(key);
	}

	bool All_Techno_Lists_Ready()
	{
		return Foot_Lists_Ready() && !Is_Empty(Value::BUILDING);
	}

	bool Has_Techno_Id(std::string_view id)
	{
		return Has_Foot_Id(id) || Get(Value::BUILDING).IdsLower.contains(Lower(Trim(id)));
	}

private:
	struct KindSet {
		bool Loaded = false;
		bool Empty = true;
		std::unordered_set<int> Numbers;
		std::unordered_set<std::string> IdsLower;
		std::unordered_set<std::string> NamesLower;
	};

	KindSet const & Get(Value kind)
	{
		std::size_t const idx = static_cast<std::size_t>(kind);
		if (idx >= Cache.size()) Cache.resize(idx + 1);
		KindSet & set = Cache[idx];
		if (!set.Loaded) {
			set.Loaded = true;
			std::vector<MapValue::Item> const & items = Source.All(kind);
			set.Empty = items.empty();
			if (!set.Empty) {
				set.Numbers.reserve(items.size());
				set.IdsLower.reserve(items.size());
				set.NamesLower.reserve(items.size());
				for (MapValue::Item const & item : items) {
					set.Numbers.insert(item.Number);
					if (!item.Id.empty()) set.IdsLower.insert(Lower(item.Id));
					if (!item.Name.empty()) set.NamesLower.insert(Lower(item.Name));
				}
			}
		}
		return set;
	}

	MapValue::Lists const & Source;
	std::vector<KindSet> Cache;
};


struct OrderKey {
	std::size_t SectionRank = 0;
	std::size_t ItemIndex = 0;
	int PartRank = 0;
	int Where = -1;
};

struct OrderedFinding {
	Finding Data;
	OrderKey Order;
};

struct TrigData {
	std::string Id, House, Linked, Name;
	bool HouseNone = false;
	bool Incomplete = false;
	bool Disabled = false, Easy = true, Medium = true, Hard = true;
	std::vector<Step> Events, Actions;
};

struct TagData {
	std::string Id, Name, Trigger;
	std::size_t RawLen = 0;
};


std::optional<Kind> Logic_Section_Kind(std::string_view sec) noexcept
{
	if (sec == "Triggers" || sec == "Events" || sec == "Actions") return Kind::TRIGGER;
	if (sec == "Tags" || sec == "CellTags") return Kind::TAG;
	if (sec == "TeamTypes") return Kind::TEAM;
	if (sec == "TaskForces") return Kind::TASKFORCE;
	if (sec == "ScriptTypes") return Kind::SCRIPT;
	if (sec == "AITriggerTypes") return Kind::AI_TRIGGER;
	if (sec == "VariableNames") return Kind::VARIABLE;
	if (sec == "Houses") return Kind::HOUSE;
	if (sec == "Waypoints") return Kind::WAYPOINT;
	return std::nullopt;
}


struct RawDuplicate {
	std::string Section;
	std::string Key;
	std::string Value;
	std::size_t EntryOrdinal = 0;
};

// Scans raw INI text matching INIClass::Load (ini.cpp:365-451) to find exact repeated keys
// inside logic sections before MapText::Document collapses them.
std::vector<RawDuplicate> Find_Raw_Duplicate_Keys(std::string const & bytes)
{
	std::vector<RawDuplicate> out;
	std::unordered_map<std::string, std::unordered_set<std::string>> seen_by_sec;
	std::unordered_map<std::string, std::size_t> ordinal_by_sec;
	std::string current_sec;
	bool track = false;

	std::size_t pos = 0;
	std::size_t const len = bytes.size();
	while (pos < len) {
		std::size_t eol = bytes.find('\n', pos);
		if (eol == std::string::npos) eol = len;
		std::size_t end = eol;
		if (end > pos && bytes[end - 1] == '\r') --end;

		std::string_view line(bytes.data() + pos, end - pos);
		std::size_t const nul = line.find('\0');
		if (nul != std::string_view::npos) line = line.substr(0, nul);
		pos = (eol < len) ? (eol + 1) : len;

		std::string_view const trimmed = Trim(line);
		if (!trimmed.empty() && trimmed.front() == '[') {
			std::size_t const close = trimmed.find(']');
			if (close != std::string_view::npos) {
				current_sec.assign(trimmed.substr(1, close - 1));
				track = Logic_Section_Kind(current_sec).has_value();
				continue;
			}
		}
		if (!track) continue;

		std::size_t const semi = line.find(';');
		if (semi != std::string_view::npos) line = line.substr(0, semi);
		std::string_view const clean = Trim(line);
		if (clean.empty() || clean.front() == '=') continue;
		std::size_t const eq = clean.find('=');
		if (eq == std::string_view::npos) continue;
		std::string_view const key = Trim(clean.substr(0, eq));
		std::string_view const val = Trim(clean.substr(eq + 1));
		if (key.empty() || val.empty()) continue;

		std::size_t const ord = ordinal_by_sec[current_sec]++;
		auto & seen = seen_by_sec[current_sec];
		if (!seen.emplace(key).second) {
			out.push_back({current_sec, std::string(key), std::string(val), ord});
		}
	}
	return out;
}


// Marks local variables referenced via {{l_<name>}} in templated text.
void Collect_Template_Locals(
	std::string_view text,
	std::unordered_map<std::string, int> const & var_by_name,
	std::unordered_set<int> & used_vars)
{
	std::size_t pos = 0;
	while ((pos = text.find("{{", pos)) != std::string_view::npos) {
		std::size_t const close = text.find("}}", pos + 2);
		if (close == std::string_view::npos) break;
		std::string_view token = Trim(text.substr(pos + 2, close - (pos + 2)));
		if (token.size() > 2 && Lower_Ascii(token[0]) == 'l' && token[1] == '_') {
			std::string const name = Lower(token.substr(2));
			auto const it = var_by_name.find(name);
			if (it != var_by_name.end()) used_vars.insert(it->second);
		}
		pos = close + 2;
	}
}


char const * Missing_Kind_Noun(Value kind) noexcept
{
	switch (kind) {
	case Value::BUILDING: return "a building";
	case Value::UNIT: return "a vehicle";
	case Value::INFANTRY: return "an infantry type";
	case Value::AIRCRAFT: return "an aircraft";
	case Value::SUPERWEAPON: return "a superweapon";
	case Value::WEAPON: return "a weapon";
	case Value::ANIMATION: return "an animation";
	case Value::VOXEL_ANIMATION: return "a voxel animation";
	case Value::PARTICLE: return "a particle system";
	case Value::COLOUR: return "a color";
	case Value::TEXT: return "a text entry";
	case Value::SPEECH: return "a speech line";
	case Value::SOUND: return "a sound";
	case Value::THEME: return "a music track";
	case Value::MOVIE: return "a movie";
	default: return "an item";
	}
}


// Resolves a trigger action's Team/Trigger/Tag parameter (taction.cpp:520-556).
std::string Resolve_Action_Ref(
	bool code_ok,
	std::string_view raw,
	std::vector<std::string> const & all_ids,
	std::unordered_set<std::string> const & id_set)
{
	if (!code_ok) return {};
	std::string_view const s = Trim(raw);
	if (s.empty() || s == "-1") return {};
	if (s.size() < 3) {
		auto const idx = Parse_Int(s);
		if (!idx || *idx < 0 || static_cast<std::size_t>(*idx) >= all_ids.size()) return {};
		return Lower(all_ids[static_cast<std::size_t>(*idx)]);
	}
	std::string key = Lower(s);
	if (id_set.contains(key)) return key;
	return {};
}


class Checker {
public:
	Checker(MapLogic::Map const & map, MapValue::Lists const & lists)
		: MapRef(map), Doc(map.Document()), Under(map.Below()), Lists(lists)
	{}

	std::vector<Finding> Run()
	{
		Index_Sections();
		Build_Pools();
		Check_Raw_Structure();
		Check_Triggers();
		Check_Tags_And_Attachments();
		Check_Teams();
		Check_TaskForces();
		Check_Scripts();
		Check_AITriggers();
		Check_Team_Max_For_AI();
		Check_Houses();
		Check_Waypoints();
		Check_Triggers_Post();
		Check_Unused();

		std::stable_sort(Items.begin(), Items.end(), [](OrderedFinding const & a, OrderedFinding const & b) {
			if (a.Data.Serious != b.Data.Serious) return a.Data.Serious > b.Data.Serious;
			if (a.Order.SectionRank != b.Order.SectionRank) return a.Order.SectionRank < b.Order.SectionRank;
			if (a.Order.ItemIndex != b.Order.ItemIndex) return a.Order.ItemIndex < b.Order.ItemIndex;
			if (a.Order.PartRank != b.Order.PartRank) return a.Order.PartRank < b.Order.PartRank;
			return a.Order.Where < b.Order.Where;
		});

		std::vector<Finding> out;
		out.reserve(Items.size());
		for (OrderedFinding & item : Items) out.push_back(std::move(item.Data));
		return out;
	}

private:
	void Add(bool serious, Kind kind, std::string id, Reference::By part, int where, std::string text, OrderKey order)
	{
		Items.push_back(OrderedFinding{
			Finding{serious, kind, std::move(id), part, where, std::move(text)},
			order
		});
	}

	std::size_t Section_Rank(std::string_view name) const
	{
		auto const it = SecRank.find(std::string(name));
		return it != SecRank.end() ? it->second : SecRank.size();
	}

	void Index_Sections()
	{
		std::vector<std::string> const secs = Doc.Sections();
		SecRank.reserve(secs.size());
		for (std::size_t i = 0; i < secs.size(); ++i) {
			SecRank.emplace(secs[i], i);
		}
	}

	// Reads all logic sections directly in one O(N) pass to stay well under 20 ms on large maps.
	void Build_Pools()
	{
		HouseEntries = Doc.Entries("Houses");
		TeamEntries = Doc.Entries("TeamTypes");
		TfEntries = Doc.Entries("TaskForces");
		ScriptEntries = Doc.Entries("ScriptTypes");
		TrigEntries = Doc.Entries("Triggers");
		TagEntries = Doc.Entries("Tags");
		AiTrigEntries = Doc.Entries("AITriggerTypes");
		VarEntries = Doc.Entries("VariableNames");

		HouseRows = MapRef.List(Kind::HOUSE);
		Waypoints = MapRef.Waypoints();
		CellTags = MapRef.Cell_Tags();
		Objects = MapRef.Objects();

		PlacedWaypoints.reserve(Waypoints.size());
		for (Waypoint const & wp : Waypoints) PlacedWaypoints.insert(wp.Number);

		// Houses: Base.Houses then map [Houses] (rules.cpp:2228-2240).
		for (std::string const & h : Under.Houses) {
			std::string const hl = Lower(h);
			if (HouseSet.insert(hl).second) AllHouses.push_back(h);
		}
		for (MapText::Entry const & e : HouseEntries) {
			std::string const hl = Lower(e.Value);
			if (!hl.empty() && HouseSet.insert(hl).second) AllHouses.push_back(e.Value);
		}

		// TaskForces: Base.TaskForces then map [TaskForces].
		for (std::string const & id : Under.TaskForces) {
			std::string const low = Lower(id);
			BaseTfSet.insert(low);
			if (TfSet.insert(low).second) AllTfs.push_back(id);
		}
		for (MapText::Entry const & e : TfEntries) {
			std::string const low = Lower(e.Value);
			if (!low.empty() && TfSet.insert(low).second) AllTfs.push_back(e.Value);
		}

		// Scripts: Base.Scripts then map [ScriptTypes].
		for (std::string const & id : Under.Scripts) {
			std::string const low = Lower(id);
			BaseScriptSet.insert(low);
			if (ScriptSet.insert(low).second) AllScripts.push_back(id);
		}
		for (MapText::Entry const & e : ScriptEntries) {
			std::string const low = Lower(e.Value);
			if (!low.empty() && ScriptSet.insert(low).second) AllScripts.push_back(e.Value);
		}

		NumberedScripts = MapRef.Numbered(Kind::SCRIPT);

		// Teams: Base.Teams, map [TeamTypes], Base.TeamsAfterMap (teamtype.cpp:908-941).
		for (std::string const & id : Under.Teams) {
			std::string const low = Lower(id);
			BaseTeamSet.insert(low);
			if (TeamSet.insert(low).second) AllTeams.push_back(id);
		}
		for (MapText::Entry const & e : TeamEntries) {
			std::string const low = Lower(e.Value);
			if (!low.empty() && TeamSet.insert(low).second) AllTeams.push_back(e.Value);
			if (!e.Value.empty()) {
				if (auto const nm = Doc.Get(e.Value, "Name")) {
					if (!nm->empty()) TeamByGivenName.try_emplace(Lower(*nm), low);
				}
			}
		}
		for (std::string const & id : Under.TeamsAfterMap) {
			std::string const low = Lower(id);
			BaseTeamSet.insert(low);
			if (TeamSet.insert(low).second) AllTeams.push_back(id);
		}

		// Triggers (one O(1) Doc.Get per trigger for [Events] and [Actions]).
		Trigs.reserve(TrigEntries.size());
		TrigIds.reserve(TrigEntries.size());
		for (MapText::Entry const & e : TrigEntries) {
			std::string const low = Lower(e.Key);
			if (TrigIndex.contains(low)) continue;
			std::vector<std::string_view> const toks = Split_Strtok(e.Value);
			TrigData t;
			t.Id = e.Key;
			t.Incomplete = toks.size() < 2;
			if (!toks.empty()) {
				std::string_view const h = Trim(toks[0]);
				if (Equals_CI(h, "<none>")) t.HouseNone = true;
				else t.House.assign(h);
			}
			if (toks.size() >= 2) {
				std::string_view const l = Trim(toks[1]);
				if (!Equals_CI(l, "<none>")) t.Linked.assign(l);
			}
			if (toks.size() >= 3) t.Name.assign(toks[2]);
			// Missing token leaves IsEnabled=false (trigtype.cpp:526-531).
			t.Disabled = (toks.size() >= 4) ? (Parse_Atoi(toks[3]) != 0) : true;
			if (toks.size() >= 5) t.Easy = (Parse_Atoi(toks[4]) != 0);
			if (toks.size() >= 6) t.Medium = (Parse_Atoi(toks[5]) != 0);
			if (toks.size() >= 7) t.Hard = (Parse_Atoi(toks[6]) != 0);
			if (auto const ev = Doc.Get("Events", e.Key)) t.Events = Parse_Events_Line(*ev);
			if (auto const ac = Doc.Get("Actions", e.Key)) t.Actions = Parse_Actions_Line(*ac);

			TrigIndex.emplace(low, Trigs.size());
			TrigIds.push_back(t.Id);
			TrigSet.insert(low);
			Trigs.push_back(std::move(t));
		}

		// Tags.
		Tags.reserve(TagEntries.size());
		TagIds.reserve(TagEntries.size());
		for (MapText::Entry const & e : TagEntries) {
			std::string const low = Lower(e.Key);
			if (TagSet.contains(low)) continue;
			std::vector<std::string_view> const toks = Split_Strtok(e.Value);
			TagData tg;
			tg.Id = e.Key;
			tg.RawLen = e.Value.size();
			if (toks.size() >= 2) tg.Name.assign(toks[1]);
			if (toks.size() >= 3) {
				std::string_view const tr = Trim(toks[2]);
				if (!Equals_CI(tr, "<none>")) tg.Trigger.assign(tr);
			}
			TagSet.insert(low);
			TagIds.push_back(tg.Id);
			Tags.push_back(std::move(tg));
		}

		// Local variables by name for {{l_name}} template checks.
		for (MapText::Entry const & e : VarEntries) {
			auto const idx = Parse_Digits(e.Key);
			if (!idx || *idx < 0 || *idx >= MapLogic::MAX_VARIABLES) continue;
			std::string_view val = e.Value;
			std::size_t const comma = val.find(',');
			std::string_view const name = Trim(comma == std::string_view::npos ? val : val.substr(0, comma));
			if (!name.empty() && name.size() <= MAX_VAR_NAME) {
				VarByName.try_emplace(Lower(name), *idx);
			}
		}
	}

	void Check_Raw_Structure()
	{
		// 1. Exact duplicate keys in logic sections (ini.cpp:447).
		for (RawDuplicate const & dup : Find_Raw_Duplicate_Keys(Doc.Bytes())) {
			auto const kind = Logic_Section_Kind(dup.Section);
			if (!kind) continue;
			bool const list_sec = (dup.Section == "TeamTypes" || dup.Section == "TaskForces"
				|| dup.Section == "ScriptTypes" || dup.Section == "Houses");
			std::string id = list_sec ? dup.Value : dup.Key;
			Add(true, *kind, std::move(id), Reference::By::TAG, -1,
				"Appears more than once in the file.",
				{Section_Rank(dup.Section), dup.EntryOrdinal, 0, -1});
		}

		// 2. Case-insensitive duplicate IDs in keyed sections (findmake.h:31-35).
		auto check_key_dups = [&](char const * sec, std::vector<MapText::Entry> const & entries, Kind kind) {
			std::unordered_set<std::string> seen;
			std::size_t const rank = Section_Rank(sec);
			for (std::size_t i = 0; i < entries.size(); ++i) {
				std::string const low = Lower(entries[i].Key);
				if (!seen.insert(low).second) {
					Add(true, kind, entries[i].Key, Reference::By::TAG, -1,
						"Shares an ID with another item.", {rank, i, 0, -1});
				}
			}
		};
		check_key_dups("Triggers", TrigEntries, Kind::TRIGGER);
		check_key_dups("Tags", TagEntries, Kind::TAG);
		check_key_dups("AITriggerTypes", AiTrigEntries, Kind::AI_TRIGGER);

		// 3. Duplicate IDs in list sections and cross-section collisions (all use [<ID>] body sections).
		std::unordered_map<std::string, Kind> section_owner;
		auto check_list_dups = [&](char const * sec, std::vector<MapText::Entry> const & entries, Kind kind) {
			std::unordered_set<std::string> seen;
			std::size_t const rank = Section_Rank(sec);
			for (std::size_t i = 0; i < entries.size(); ++i) {
				std::string const low = Lower(entries[i].Value);
				if (low.empty()) continue;
				if (!seen.insert(low).second) {
					Add(true, kind, entries[i].Value, Reference::By::TAG, -1,
						"Shares an ID with another item.", {rank, i, 0, -1});
				} else {
					auto const [it, inserted] = section_owner.emplace(low, kind);
					if (!inserted && it->second != kind) {
						Add(true, kind, entries[i].Value, Reference::By::TAG, -1,
							"Shares an ID with another kind of item.", {rank, i, 0, -1});
					}
				}
			}
		};
		check_list_dups("TeamTypes", TeamEntries, Kind::TEAM);
		check_list_dups("TaskForces", TfEntries, Kind::TASKFORCE);
		check_list_dups("ScriptTypes", ScriptEntries, Kind::SCRIPT);
		check_list_dups("Houses", HouseEntries, Kind::HOUSE);

		// 4. [VariableNames] out-of-range indices and overlong names (scenvarstore.h:21-22,113).
		std::size_t const var_rank = Section_Rank("VariableNames");
		for (std::size_t i = 0; i < VarEntries.size(); ++i) {
			auto const idx = Parse_Digits(VarEntries[i].Key);
			if (!idx || *idx < 0 || *idx >= MapLogic::MAX_VARIABLES) {
				Add(true, Kind::VARIABLE, VarEntries[i].Key, Reference::By::TAG, -1,
					"Variable number is out of range.", {var_rank, i, 0, -1});
			}
			std::string_view val = VarEntries[i].Value;
			std::size_t const comma = val.find(',');
			std::string_view const name = Trim(comma == std::string_view::npos ? val : val.substr(0, comma));
			if (name.size() > MAX_VAR_NAME) {
				Add(true, Kind::VARIABLE, VarEntries[i].Key, Reference::By::TAG, -1,
					"Name is too long for the game.", {var_rank, i, 1, -1});
			}
		}
	}

	void Check_Triggers()
	{
		std::size_t const rank = Section_Rank("Triggers");
		EnabledBy.resize(Trigs.size());

		for (std::size_t ti = 0; ti < Trigs.size(); ++ti) {
			TrigData const & t = Trigs[ti];

			if (t.Incomplete) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"Entry is incomplete and will be dropped.", {rank, ti, 0, -1});
			}
			if (t.Id.size() > MAX_ID_DEFAULT) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"ID is too long for the game.", {rank, ti, 0, -1});
			}
			if (t.Name.size() > static_cast<std::size_t>(MapLogic::MAX_NAME)) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"Name is too long for the game.", {rank, ti, 0, -1});
			}

			// House: <none> resolves to HOUSE_FIRST (trigtype.cpp:515); missing or unknown deletes trigger.
			bool const house_ok = t.HouseNone
				|| (!t.House.empty() && (HouseSet.contains(Lower(t.House)) || Is_Spawn_Name(t.House)));
			if (!t.Incomplete && !house_ok) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_HOUSE, -1,
					"Names a house that does not exist.", {rank, ti, 1, -1});
			}

			// Difficulty and linked trigger checks.
			int const dm = Diff_Mask(t.Easy, t.Medium, t.Hard);
			if (dm == 0) {
				Add(false, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"Not enabled on any difficulty.", {rank, ti, 2, -1});
			}
			if (!t.Linked.empty()) {
				std::string const link_low = Lower(t.Linked);
				auto const it = TrigIndex.find(link_low);
				if (it == TrigIndex.end()) {
					Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_LINK, -1,
						"Names a linked trigger that does not exist.", {rank, ti, 2, -1});
				} else if (it->second == ti) {
					Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_LINK, -1,
						"Links to itself.", {rank, ti, 2, -1});
				} else {
					std::size_t cur = it->second;
					bool loops = false;
					for (std::size_t steps = 0; steps < Trigs.size(); ++steps) {
						std::string const & nxt = Trigs[cur].Linked;
						if (nxt.empty()) break;
						auto const nit = TrigIndex.find(Lower(nxt));
						if (nit == TrigIndex.end()) break;
						cur = nit->second;
						if (cur == ti) {
							loops = true;
							break;
						}
					}
					if (loops) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_LINK, -1,
							"Linked triggers form a loop.", {rank, ti, 2, -1});
					} else {
						TrigData const & other = Trigs[it->second];
						int const odm = Diff_Mask(other.Easy, other.Medium, other.Hard);
						if (dm != 0 && odm != 0 && (dm & odm) == 0) {
							Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_LINK, -1,
								"Linked trigger is never enabled on the same difficulty.", {rank, ti, 2, -1});
						}
					}
				}
			}

			if (t.Events.empty()) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"Has no events.", {rank, ti, 3, -1});
			} else if (t.Events.size() > static_cast<std::size_t>(MapLogic::MAX_TRIGGER_EVENTS)) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"Has more than 32 events.", {rank, ti, 3, -1});
			}
			if (t.Actions.empty()) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
					"Has no actions.", {rank, ti, 4, -1});
			}

			Check_Trigger_Events(ti, rank);
			Check_Trigger_Actions(ti, rank, dm);
		}
	}

	void Check_Trigger_Events(std::size_t ti, std::size_t rank)
	{
		TrigData const & t = Trigs[ti];
		for (std::size_t ei = 0; ei < t.Events.size(); ++ei) {
			Step const & ev = t.Events[ei];
			int const w = static_cast<int>(ei);
			std::string const prefix = "Event " + std::to_string(ei + 1) + " ";
			int const eid = ev.Id();
			Entry const * spec = MapCatalog::Event(eid);
			if (!spec) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
					prefix + "is not recognized by the game.", {rank, ti, 5, w});
				continue;
			}
			if (spec->Dead) {
				Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
					prefix + "does nothing in the game.", {rank, ti, 5, w});
				continue;
			}
			int const code = Parse_Int(ev.Get(1)).value_or(0);
			for (Param const & p : spec->Params) {
				std::string const raw = ev.Get(static_cast<std::size_t>(p.Slot));
				switch (p.Kind) {
				case Value::HOUSE: {
					auto const v = Parse_Int(raw);
					bool const ok = v && (
						(*v >= 0 && static_cast<std::size_t>(*v) < AllHouses.size())
						|| Is_Spawn_Number(*v)
						|| (p.AnyHouse && *v == -1)
						|| (p.AnyHuman && *v == -4));
					if (!ok) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
							prefix + "names a house that does not exist.", {rank, ti, 5, w});
					}
					break;
				}
				case Value::TEAM: {
					std::string const key = Lower(Trim(raw));
					bool ok = false;
					if (code == 1 && !key.empty()) {
						if (TeamSet.contains(key)) {
							UsedTeams.insert(key);
							ok = true;
						} else if (auto const git = TeamByGivenName.find(key); git != TeamByGivenName.end()) {
							UsedTeams.insert(git->second);
							ok = true;
						}
					}
					if (!ok) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
							prefix + "names a team that does not exist.", {rank, ti, 5, w});
					}
					break;
				}
				case Value::WAYPOINT: {
					auto const v = Parse_Int(raw);
					if (v && *v == WAYPT_SPECIAL) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
							prefix + "uses waypoint 100, which is reserved by the game.", {rank, ti, 5, w});
					} else if (!v || !PlacedWaypoints.contains(*v)) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
							prefix + "names a waypoint that is not placed.", {rank, ti, 5, w});
					}
					break;
				}
				case Value::GLOBAL:
				case Value::LOCAL: {
					auto const v = Parse_Int(raw);
					if (p.Kind == Value::LOCAL && v) UsedVars.insert(*v);
					if (!v || *v < 0 || *v >= MapLogic::MAX_VARIABLES) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
							prefix + "names a variable number out of range.", {rank, ti, 5, w});
					}
					break;
				}
				case Value::BUILDING:
				case Value::UNIT:
				case Value::INFANTRY:
				case Value::AIRCRAFT: {
					if (!Lists.Is_Empty(p.Kind)) {
						auto const v = Parse_Int(raw);
						if (!v || !Lists.Has_Number(p.Kind, *v)) {
							Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
								prefix + "names " + Missing_Kind_Noun(p.Kind) + " that does not exist.", {rank, ti, 5, w});
						}
					}
					break;
				}
				default:
					break;
				}
			}
		}
	}

	void Check_Trigger_Actions(std::size_t ti, std::size_t rank, int dm)
	{
		TrigData const & t = Trigs[ti];
		for (std::size_t ai = 0; ai < t.Actions.size(); ++ai) {
			Step const & ac = t.Actions[ai];
			int const w = static_cast<int>(ai);
			std::string const prefix = "Action " + std::to_string(ai + 1) + " ";
			int const aid = ac.Id();
			Entry const * spec = MapCatalog::Action(aid);
			if (!spec) {
				Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
					prefix + "is not recognized by the game.", {rank, ti, 6, w});
				continue;
			}
			if (spec->Dead) {
				Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
					prefix + "does nothing in the game.", {rank, ti, 6, w});
				continue;
			}
			int const code = Parse_Int(ac.Get(1)).value_or(0);
			for (Param const & p : spec->Params) {
				std::string const raw = ac.Get(static_cast<std::size_t>(p.Slot));
				switch (p.Kind) {
				case Value::HOUSE: {
					auto const v = Parse_Int(raw);
					bool const ok = v && ((*v >= 0 && static_cast<std::size_t>(*v) < AllHouses.size()) || Is_Spawn_Number(*v));
					if (!ok) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a house that does not exist.", {rank, ti, 6, w});
					}
					break;
				}
				case Value::TEAM: {
					// Action 105 (Talk bubble) intentionally clears the bubble when no team is set (taction.cpp:1933).
					if (aid == 105 && (code == 0 || Trim(raw) == "-1" || Is_None_Word(raw))) {
						break;
					}
					std::string const ref = Resolve_Action_Ref(code == 1 || code == 4, raw, AllTeams, TeamSet);
					if (ref.empty()) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a team that does not exist.", {rank, ti, 6, w});
					} else {
						UsedTeams.insert(ref);
					}
					break;
				}
				case Value::TRIGGER: {
					std::string const ref = Resolve_Action_Ref(code == 2, raw, TrigIds, TrigSet);
					if (ref.empty()) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a trigger that does not exist.", {rank, ti, 6, w});
					} else if (auto const it = TrigIndex.find(ref); it != TrigIndex.end()) {
						std::size_t const target = it->second;
						if (aid == 53) EnabledBy[target].push_back({ti, w});
						if (aid == 53 || aid == 22) {
							TrigData const & other = Trigs[target];
							int const odm = Diff_Mask(other.Easy, other.Medium, other.Hard);
							if (dm != 0 && odm != 0 && (dm & odm) == 0) {
								Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
									prefix + "targets a trigger that is never enabled on the same difficulty.", {rank, ti, 6, w});
							}
						}
					}
					break;
				}
				case Value::TAG: {
					std::string const ref = Resolve_Action_Ref(code == 3, raw, TagIds, TagSet);
					if (ref.empty()) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a tag that does not exist.", {rank, ti, 6, w});
					}
					break;
				}
				case Value::WAYPOINT: {
					auto const v = Parse_Int(raw);
					if (v && *v == WAYPT_SPECIAL) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "uses waypoint 100, which is reserved by the game.", {rank, ti, 6, w});
					} else if (!v || !PlacedWaypoints.contains(*v)) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a waypoint that is not placed.", {rank, ti, 6, w});
					}
					break;
				}
				case Value::WAYPOINT_LETTER: {
					int const wn = Waypoint_Number(raw);
					if (wn == WAYPT_SPECIAL) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "uses waypoint 100, which is reserved by the game.", {rank, ti, 6, w});
					} else if (wn < 0 || !PlacedWaypoints.contains(wn)) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a waypoint that is not placed.", {rank, ti, 6, w});
					}
					break;
				}
				case Value::GLOBAL:
				case Value::LOCAL: {
					auto const v = Parse_Int(raw);
					if (p.Kind == Value::LOCAL && v) UsedVars.insert(*v);
					if (!v || *v < 0 || *v >= MapLogic::MAX_VARIABLES) {
						Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
							prefix + "names a variable number out of range.", {rank, ti, 6, w});
					}
					break;
				}
				case Value::BUILDING:
				case Value::SUPERWEAPON:
				case Value::WEAPON:
				case Value::ANIMATION:
				case Value::VOXEL_ANIMATION:
				case Value::PARTICLE:
				case Value::MOVIE: {
					if (!Lists.Is_Empty(p.Kind)) {
						auto const v = Parse_Int(raw);
						if (!v || !Lists.Has_Number(p.Kind, *v)) {
							Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
								prefix + "names " + Missing_Kind_Noun(p.Kind) + " that does not exist.", {rank, ti, 6, w});
						}
					}
					break;
				}
				case Value::SPEECH: {
					if (!Lists.Is_Empty(Value::SPEECH)) {
						bool ok = false;
						if (code == 5) {
							ok = Is_None_Word(raw) ? !Trim(raw).empty() : Lists.Has_Id(Value::SPEECH, raw);
						} else {
							auto const v = Parse_Int(raw);
							ok = v && Lists.Has_Number(Value::SPEECH, *v);
						}
						if (!ok) {
							Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
								prefix + "names a speech line that does not exist.", {rank, ti, 6, w});
						}
					}
					break;
				}
				case Value::SOUND: {
					if (!Lists.Is_Empty(Value::SOUND)) {
						bool ok = false;
						if (code == 6) {
							ok = Is_None_Word(raw) ? !Trim(raw).empty() : Lists.Has_Id(Value::SOUND, raw);
						} else {
							auto const v = Parse_Int(raw);
							ok = v && (*v == -1 || Lists.Has_Number(Value::SOUND, *v));
						}
						if (!ok) {
							Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
								prefix + "names a sound that does not exist.", {rank, ti, 6, w});
						}
					}
					break;
				}
				case Value::THEME: {
					if (!Lists.Is_Empty(Value::THEME)) {
						bool ok = false;
						if (code == 7) {
							ok = Is_None_Word(raw) ? !Trim(raw).empty() : Lists.Has_Id(Value::THEME, raw);
						} else {
							auto const v = Parse_Int(raw);
							ok = v && (*v == -1 || Lists.Has_Number(Value::THEME, *v));
						}
						if (!ok) {
							Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
								prefix + "names a music track that does not exist.", {rank, ti, 6, w});
						}
					}
					break;
				}
				case Value::COLOUR: {
					if (!Lists.Is_Empty(Value::COLOUR)) {
						std::string_view const s = Trim(raw);
						if (!(p.Optional && (s.empty() || s == "0"))) {
							auto const v = Parse_Int(s);
							if (!v || (*v != 0 && !Lists.Has_Number(Value::COLOUR, *v))) {
								Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
									prefix + "names a color that does not exist.", {rank, ti, 6, w});
							}
						}
					}
					break;
				}
				case Value::TEXT: {
					// Action 133 accepts literal text if not a key, and expands {{l_name}}.
					if (aid == 133) {
						Collect_Template_Locals(raw, VarByName, UsedVars);
					} else if (!Lists.Is_Empty(Value::TEXT)) {
						std::string_view const s = Trim(raw);
						bool ok = !s.empty() && Lists.Has_Id(Value::TEXT, s);
						if (!ok) {
							if (auto const v = Parse_Int(s)) ok = Lists.Has_Number(Value::TEXT, *v);
						}
						if (!ok) {
							Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, w,
								prefix + "names a text entry that does not exist.", {rank, ti, 6, w});
						}
					}
					break;
				}
				default:
					break;
				}
			}
		}
	}

	void Check_Tags_And_Attachments()
	{
		std::size_t const tag_rank = Section_Rank("Tags");
		for (std::size_t i = 0; i < Tags.size(); ++i) {
			TagData const & tg = Tags[i];
			if (tg.RawLen > MAX_TAG_LINE) {
				Add(true, Kind::TAG, tg.Id, Reference::By::TAG, -1,
					"Entry is too long for the game.", {tag_rank, i, 0, -1});
			}
			if (tg.Id.size() > MAX_ID_DEFAULT) {
				Add(true, Kind::TAG, tg.Id, Reference::By::TAG, -1,
					"ID is too long for the game.", {tag_rank, i, 0, -1});
			}
			if (tg.Name.size() > static_cast<std::size_t>(MapLogic::MAX_NAME)) {
				Add(true, Kind::TAG, tg.Id, Reference::By::TAG, -1,
					"Name is too long for the game.", {tag_rank, i, 0, -1});
			}
			if (tg.Trigger.empty()) {
				Add(true, Kind::TAG, tg.Id, Reference::By::TAG, -1,
					"Has no trigger.", {tag_rank, i, 1, -1});
			} else if (!TrigIndex.contains(Lower(tg.Trigger))) {
				Add(true, Kind::TAG, tg.Id, Reference::By::TAG, -1,
					"Names a trigger that does not exist.", {tag_rank, i, 1, -1});
			}
		}

		std::size_t const cell_rank = Section_Rank("CellTags");
		std::unordered_set<std::string> bad_cell_tags;
		for (std::size_t i = 0; i < CellTags.size(); ++i) {
			std::string const low = Lower(Trim(CellTags[i].Tag));
			if (low.empty() || !TagSet.contains(low)) {
				if (bad_cell_tags.insert(low).second) {
					Add(true, Kind::TAG, CellTags[i].Tag, Reference::By::CELL, -1,
						"Placed on a map cell, but this tag does not exist.", {cell_rank, i, 0, -1});
				}
			} else {
				CellAttachedTags.insert(low);
			}
		}

		std::unordered_set<std::string> bad_obj_houses;
		std::unordered_set<std::string> bad_obj_types;
		std::unordered_set<std::string> bad_obj_tags;
		for (std::size_t i = 0; i < Objects.size(); ++i) {
			MapObject const & obj = Objects[i];
			if (obj.Section == "Terrain") continue;
			std::size_t const obj_rank = Section_Rank(obj.Section);

			std::string const hl = Lower(Trim(obj.House));
			if (!hl.empty() && !HouseSet.contains(hl) && !Is_Spawn_Name(obj.House)) {
				if (bad_obj_houses.insert(hl).second) {
					Add(true, Kind::HOUSE, obj.House, Reference::By::OBJECT, -1,
						"A placed object belongs to a house that does not exist.", {obj_rank, i, 0, -1});
				}
			}

			Value type_kind = Value::NONE;
			if (obj.Section == "Structures") type_kind = Value::BUILDING;
			else if (obj.Section == "Units") type_kind = Value::UNIT;
			else if (obj.Section == "Infantry") type_kind = Value::INFANTRY;
			else if (obj.Section == "Aircraft") type_kind = Value::AIRCRAFT;
			if (type_kind != Value::NONE && !Lists.Is_Empty(type_kind)) {
				std::string const tl = Lower(Trim(obj.Type));
				if (tl.empty() || !Lists.Has_Id(type_kind, obj.Type)) {
					std::string const dedup = obj.Section + ":" + tl;
					if (bad_obj_types.insert(dedup).second) {
						Add(true, Kind::HOUSE, obj.House, Reference::By::OBJECT, -1,
							std::string("A placed object uses ") + Missing_Kind_Noun(type_kind) + " that does not exist.",
							{obj_rank, i, 1, -1});
					}
				}
			}

			if (!Is_None_Word(obj.Tag)) {
				std::string const tgl = Lower(Trim(obj.Tag));
				if (!TagSet.contains(tgl)) {
					if (bad_obj_tags.insert(tgl).second) {
						Add(true, Kind::TAG, obj.Tag, Reference::By::OBJECT, -1,
							"Attached to a map object, but this tag does not exist.", {obj_rank, i, 2, -1});
					}
				} else {
					ObjAttachedTags.insert(tgl);
				}
			}
		}
	}

	void Check_Teams()
	{
		std::size_t const rank = Section_Rank("TeamTypes");
		std::unordered_set<std::string> seen;
		for (std::size_t i = 0; i < TeamEntries.size(); ++i) {
			std::string const & id = TeamEntries[i].Value;
			if (id.empty()) continue;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;

			if (id.size() > MAX_ID_DEFAULT) {
				Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
					"ID is too long for the game.", {rank, i, 0, -1});
			}
			if (auto const name = Doc.Get(id, "Name"); name && name->size() > static_cast<std::size_t>(MapLogic::MAX_NAME)) {
				Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
					"Name is too long for the game.", {rank, i, 0, -1});
			}

			if (auto const house = Doc.Get(id, "House"); house && !Is_None_Word(*house)) {
				if (!HouseSet.contains(Lower(Trim(*house))) && !Is_Spawn_Name(*house)) {
					Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
						"Names a house that does not exist.", {rank, i, 1, -1});
				}
			}

			std::string const tf = Doc.Get(id, "TaskForce").value_or(std::string{});
			if (Is_None_Word(tf)) {
				Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
					"Has no task force.", {rank, i, 2, -1});
			} else {
				std::string const tfl = Lower(Trim(tf));
				if (!TfSet.contains(tfl)) {
					Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
						"Names a task force that does not exist.", {rank, i, 2, -1});
				} else {
					UsedTfs.insert(tfl);
				}
			}

			std::string const sc = Doc.Get(id, "Script").value_or(std::string{});
			if (Is_None_Word(sc)) {
				Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
					"Has no script.", {rank, i, 3, -1});
			} else {
				std::string const scl = Lower(Trim(sc));
				if (!ScriptSet.contains(scl)) {
					Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
						"Names a script that does not exist.", {rank, i, 3, -1});
				} else {
					UsedScripts.insert(scl);
				}
			}

			if (auto const tg = Doc.Get(id, "Tag"); tg && !Is_None_Word(*tg)) {
				std::string const tgl = Lower(Trim(*tg));
				if (!TagSet.contains(tgl)) {
					Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
						"Names a tag that does not exist.", {rank, i, 4, -1});
				} else {
					// TeamClass attaches its Tag to every member unit (team.cpp:435-436,1169).
					ObjAttachedTags.insert(tgl);
				}
			}

			if (auto const wp = Doc.Get(id, "Waypoint"); wp && !Trim(*wp).empty()) {
				int const wn = Waypoint_Number(*wp);
				if (wn == WAYPT_SPECIAL) {
					Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
						"Uses waypoint 100, which is reserved by the game.", {rank, i, 5, -1});
				} else if (wn < 0 || !PlacedWaypoints.contains(wn)) {
					Add(true, Kind::TEAM, id, Reference::By::TEAM, -1,
						"Names a waypoint that is not placed.", {rank, i, 5, -1});
				}
			}

			// Default MaxAllowed is 0 (teamtype.cpp:162).
			std::string const max_raw = Doc.Get(id, "Max").value_or(std::string{});
			int const max_val = Trim(max_raw).empty() ? 0 : Parse_Ini_Int(max_raw).value_or(0);
			LocalTeamMax.emplace(low, max_val);
			LocalTeamOrder.emplace(low, i);
		}
	}

	void Check_TaskForces()
	{
		std::size_t const rank = Section_Rank("TaskForces");
		bool const check_units = Lists.Foot_Lists_Ready();
		std::unordered_set<std::string> seen;

		for (std::size_t i = 0; i < TfEntries.size(); ++i) {
			std::string const & id = TfEntries[i].Value;
			if (id.empty()) continue;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;

			if (id.size() > MAX_ID_SHORT) {
				Add(true, Kind::TASKFORCE, id, Reference::By::TAG, -1,
					"ID is too long for the game.", {rank, i, 0, -1});
			}

			bool too_many = false;
			int numeric_slots = 0;
			std::vector<std::pair<int, Member>> members;
			for (MapText::Entry const & e : Doc.Entries(id)) {
				if (e.Key == "Name") {
					if (e.Value.size() > static_cast<std::size_t>(MapLogic::MAX_NAME)) {
						Add(true, Kind::TASKFORCE, id, Reference::By::TAG, -1,
							"Name is too long for the game.", {rank, i, 0, -1});
					}
					continue;
				}
				if (auto const slot = Parse_Plain_Slot(e.Key)) {
					++numeric_slots;
					if (*slot >= MapLogic::MAX_MEMBERS || numeric_slots > MapLogic::MAX_MEMBERS) {
						too_many = true;
					} else {
						std::size_t const comma = e.Value.find(',');
						int const qty = Parse_Atoi(comma == std::string::npos ? std::string_view(e.Value) : std::string_view(e.Value).substr(0, comma));
						std::string_view type = (comma == std::string::npos) ? std::string_view{} : Trim(std::string_view(e.Value).substr(comma + 1));
						// sscanf("%d,%63s") stops at whitespace.
						for (std::size_t k = 0; k < type.size(); ++k) {
							if (Is_Trim_Byte(type[k])) {
								type = type.substr(0, k);
								break;
							}
						}
						members.push_back({*slot, Member{qty, std::string(type)}});
					}
				}
			}
			if (too_many) {
				Add(true, Kind::TASKFORCE, id, Reference::By::TAG, -1,
					"Has more than 6 members.", {rank, i, 1, -1});
			}

			std::sort(members.begin(), members.end(), [](auto const & a, auto const & b) {return a.first < b.first;});
			for (std::size_t mi = 0; mi < members.size(); ++mi) {
				Member const & m = members[mi].second;
				std::string const prefix = "Member " + std::to_string(mi + 1) + " ";
				if (m.Count <= 0) {
					Add(true, Kind::TASKFORCE, id, Reference::By::TAG, -1,
						prefix + "has a count of zero or less.", {rank, i, 2, static_cast<int>(mi)});
				}
				if (m.Type.empty()) {
					Add(true, Kind::TASKFORCE, id, Reference::By::TAG, -1,
						prefix + "has no unit type.", {rank, i, 2, static_cast<int>(mi)});
				} else if (check_units && !Lists.Has_Foot_Id(m.Type)) {
					Add(true, Kind::TASKFORCE, id, Reference::By::TAG, -1,
						prefix + "names a unit that does not exist.", {rank, i, 2, static_cast<int>(mi)});
				}
			}
		}
	}

	void Check_Scripts()
	{
		std::size_t const rank = Section_Rank("ScriptTypes");
		std::unordered_set<std::string> seen;

		for (std::size_t i = 0; i < ScriptEntries.size(); ++i) {
			std::string const & id = ScriptEntries[i].Value;
			if (id.empty()) continue;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;

			if (id.size() > MAX_ID_SHORT) {
				Add(true, Kind::SCRIPT, id, Reference::By::TAG, -1,
					"ID is too long for the game.", {rank, i, 0, -1});
			}

			bool too_many = false;
			int numeric_slots = 0;
			std::vector<std::pair<int, Step>> steps;
			for (MapText::Entry const & e : Doc.Entries(id)) {
				if (e.Key == "Name") {
					if (e.Value.size() > static_cast<std::size_t>(MapLogic::MAX_NAME)) {
						Add(true, Kind::SCRIPT, id, Reference::By::TAG, -1,
							"Name is too long for the game.", {rank, i, 0, -1});
					}
					continue;
				}
				if (auto const slot = Parse_Plain_Slot(e.Key)) {
					++numeric_slots;
					if (*slot >= MapLogic::MAX_STEPS || numeric_slots > MapLogic::MAX_STEPS) {
						too_many = true;
					} else {
						std::size_t const comma = e.Value.find(',');
						Step st;
						if (comma == std::string::npos) {
							st.Slot.emplace_back(Trim(e.Value));
							st.Slot.emplace_back("0");
						} else {
							st.Slot.emplace_back(Trim(std::string_view(e.Value).substr(0, comma)));
							st.Slot.emplace_back(Trim(std::string_view(e.Value).substr(comma + 1)));
						}
						steps.push_back({*slot, std::move(st)});
					}
				}
			}
			if (too_many) {
				Add(true, Kind::SCRIPT, id, Reference::By::TAG, -1,
					"Has more than 50 lines.", {rank, i, 1, -1});
			}

			std::sort(steps.begin(), steps.end(), [](auto const & a, auto const & b) {return a.first < b.first;});
			int const line_count = static_cast<int>(steps.size());
			for (std::size_t si = 0; si < steps.size(); ++si) {
				Step const & step = steps[si].second;
				int const w = static_cast<int>(si);
				std::string const prefix = "Line " + std::to_string(si + 1) + " ";
				int const sid = Parse_Int(step.Get(0)).value_or(-1);
				Entry const * spec = MapCatalog::Script_Action(sid);
				if (!spec) {
					Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
						prefix + "is not recognized by the game.", {rank, i, 2, w});
					continue;
				}
				if (sid == 6) {
					// TMISSION_LOOP is 1-based (team.cpp:3535, script.cpp:128,139).
					auto const target = Parse_Int(step.Get(1));
					if (!target || *target < 1 || *target > line_count) {
						Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
							prefix + "jumps to a line that does not exist.", {rank, i, 2, w});
					}
					continue;
				}
				for (Param const & p : spec->Params) {
					std::string const pval = step.Get(static_cast<std::size_t>(p.Slot));
					switch (p.Kind) {
					case Value::WAYPOINT: {
						auto const v = Parse_Int(pval);
						if (v && *v == WAYPT_SPECIAL) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "uses waypoint 100, which is reserved by the game.", {rank, i, 2, w});
						} else if (!v || !PlacedWaypoints.contains(*v)) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names a waypoint that is not placed.", {rank, i, 2, w});
						}
						break;
					}
					case Value::SCRIPT: {
						auto const v = Parse_Int(pval);
						if (!v || *v < 0 || static_cast<std::size_t>(*v) >= NumberedScripts.size()) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names a script that does not exist.", {rank, i, 2, w});
						} else {
							UsedScripts.insert(Lower(NumberedScripts[static_cast<std::size_t>(*v)]));
						}
						break;
					}
					case Value::TEAM: {
						auto const v = Parse_Int(pval);
						if (!v || *v < 0 || static_cast<std::size_t>(*v) >= AllTeams.size()) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names a team that does not exist.", {rank, i, 2, w});
						} else {
							UsedTeams.insert(Lower(AllTeams[static_cast<std::size_t>(*v)]));
						}
						break;
					}
					case Value::HOUSE: {
						auto const v = Parse_Int(pval);
						bool const ok = v && ((*v >= 0 && static_cast<std::size_t>(*v) < AllHouses.size()) || Is_Spawn_Number(*v));
						if (!ok) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names a house that does not exist.", {rank, i, 2, w});
						}
						break;
					}
					case Value::GLOBAL:
					case Value::LOCAL: {
						auto const v = Parse_Int(pval);
						if (p.Kind == Value::LOCAL && v) UsedVars.insert(*v);
						if (!v || *v < 0 || *v >= MapLogic::MAX_VARIABLES) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names a variable number out of range.", {rank, i, 2, w});
						}
						break;
					}
					case Value::BUILDING_PROPERTY: {
						auto const v = Parse_Int(pval);
						int const btype = v ? (*v & 0xFFFF) : -1;
						int const prop = v ? ((*v >> 16) & 0xFFFF) : -1;
						if (!v || *v < 0 || prop > 3 || (!Lists.Is_Empty(Value::BUILDING) && !Lists.Has_Number(Value::BUILDING, btype))) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names a building that does not exist.", {rank, i, 2, w});
						}
						break;
					}
					case Value::ANIMATION_LOOPS: {
						auto const v = Parse_Int(pval);
						int const anim = v ? (*v & 0xFFFF) : -1;
						if (!v || *v < 0 || (!Lists.Is_Empty(Value::ANIMATION) && !Lists.Has_Number(Value::ANIMATION, anim))) {
							Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
								prefix + "names an animation that does not exist.", {rank, i, 2, w});
						}
						break;
					}
					case Value::SPEECH:
					case Value::MOVIE: {
						if (!Lists.Is_Empty(p.Kind)) {
							auto const v = Parse_Int(pval);
							if (!v || !Lists.Has_Number(p.Kind, *v)) {
								Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
									prefix + "names " + Missing_Kind_Noun(p.Kind) + " that does not exist.", {rank, i, 2, w});
							}
						}
						break;
					}
					case Value::SOUND:
					case Value::THEME: {
						if (!Lists.Is_Empty(p.Kind)) {
							auto const v = Parse_Int(pval);
							if (!v || (*v != -1 && !Lists.Has_Number(p.Kind, *v))) {
								Add(true, Kind::SCRIPT, id, Reference::By::SCRIPT, w,
									prefix + "names " + Missing_Kind_Noun(p.Kind) + " that does not exist.", {rank, i, 2, w});
							}
						}
						break;
					}
					default:
						break;
					}
				}
			}
		}
	}

	void Check_AITriggers()
	{
		std::size_t const rank = Section_Rank("AITriggerTypes");
		bool const check_tech = Lists.All_Techno_Lists_Ready();
		std::unordered_set<std::string> seen;

		for (std::size_t i = 0; i < AiTrigEntries.size(); ++i) {
			std::string const & id = AiTrigEntries[i].Key;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;

			if (id.size() > MAX_ID_DEFAULT) {
				Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"ID is too long for the game.", {rank, i, 0, -1});
			}

			std::vector<std::string_view> const toks = Split_Strtok(AiTrigEntries[i].Value);
			if (toks.size() < 7) {
				Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"Entry is incomplete and will be dropped.", {rank, i, 0, -1});
				continue;
			}

			if (toks[0].size() > static_cast<std::size_t>(MapLogic::MAX_NAME)) {
				Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"Name is too long for the game.", {rank, i, 0, -1});
			}

			std::string_view const tm1 = Trim(toks[1]);
			if (Is_None_Word(tm1)) {
				Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"Has no primary team.", {rank, i, 1, -1});
			} else if (tm1.size() > MAX_ID_SHORT) {
				Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"Primary team ID is too long for the game.", {rank, i, 1, -1});
			} else {
				std::string const tl = Lower(tm1);
				if (!TeamSet.contains(tl)) {
					Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
						"Primary team does not exist.", {rank, i, 1, -1});
				} else {
					UsedTeams.insert(tl);
					AiBuiltTeams.insert(tl);
				}
			}

			if (toks.size() >= 15) {
				std::string_view const tm2 = Trim(toks[14]);
				if (!Is_None_Word(tm2)) {
					if (tm2.size() > MAX_ID_SHORT) {
						Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
							"Secondary team ID is too long for the game.", {rank, i, 2, -1});
					} else {
						std::string const tl = Lower(tm2);
						if (!TeamSet.contains(tl)) {
							Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
								"Secondary team does not exist.", {rank, i, 2, -1});
						} else {
							UsedTeams.insert(tl);
							AiBuiltTeams.insert(tl);
						}
					}
				}
			}

			std::string_view const h = Trim(toks[2]);
			if (!h.empty() && !Equals_CI(h, "<all>") && !Equals_CI(h, "<none>")) {
				if (h.size() > MAX_ID_SHORT || !HouseSet.contains(Lower(h))) {
					Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
						"Names a house that does not exist.", {rank, i, 3, -1});
				}
			}

			int const cond = Parse_Atoi(toks[4]);
			std::string_view const obj = Trim(toks[5]);
			if (!Is_None_Word(obj)) {
				if (obj.size() > MAX_ID_SHORT) {
					Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
						"Condition unit or building ID is too long for the game.", {rank, i, 4, -1});
				} else if (check_tech && !Lists.Has_Techno_Id(obj)) {
					Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
						"Condition names a unit or building that does not exist.", {rank, i, 4, -1});
				}
			} else if (cond == 0 || cond == 1) {
				Add(true, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"Condition needs a unit or building, but none is set.", {rank, i, 4, -1});
			}

			bool const easy = (toks.size() >= 16) ? (Parse_Atoi(toks[15]) != 0) : true;
			bool const med = (toks.size() >= 17) ? (Parse_Atoi(toks[16]) != 0) : true;
			bool const hard = (toks.size() >= 18) ? (Parse_Atoi(toks[17]) != 0) : true;
			if (!easy && !med && !hard) {
				Add(false, Kind::AI_TRIGGER, id, Reference::By::AI_TRIGGER, -1,
					"Not enabled on any difficulty.", {rank, i, 5, -1});
			}
		}
	}

	void Check_Team_Max_For_AI()
	{
		std::size_t const rank = Section_Rank("TeamTypes");
		std::unordered_set<std::string> seen;
		for (MapText::Entry const & e : TeamEntries) {
			if (e.Value.empty()) continue;
			std::string const low = Lower(e.Value);
			if (!seen.insert(low).second) continue;
			if (!AiBuiltTeams.contains(low)) continue;
			auto const it = LocalTeamMax.find(low);
			if (it != LocalTeamMax.end() && it->second == 0) {
				Add(true, Kind::TEAM, e.Value, Reference::By::TEAM, -1,
					"Maximum active is 0, so AI triggers cannot build it.", {rank, LocalTeamOrder[low], 6, -1});
			}
		}
	}

	void Check_Houses()
	{
		std::size_t const rank = Section_Rank("Houses");
		bool const check_bldg = !Lists.Is_Empty(Value::BUILDING);
		bool const check_col = !Lists.Is_Empty(Value::COLOUR);
		std::unordered_set<std::string> seen;

		for (std::size_t i = 0; i < HouseRows.size(); ++i) {
			std::string const & id = HouseRows[i].Id;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;

			if (id.size() > MAX_ID_DEFAULT) {
				Add(true, Kind::HOUSE, id, Reference::By::HOUSE, -1,
					"Name is too long for the game.", {rank, i, 0, -1});
			}

			if (auto const allies = Doc.Get(id, "Allies"); allies && !allies->empty()) {
				std::string_view rest = *allies;
				std::string_view tok;
				bool bad_ally = false;
				while (Next_NonEmpty_Comma(rest, tok)) {
					std::string_view const name = Trim(tok);
					if (!name.empty() && !HouseSet.contains(Lower(name))) {
						bad_ally = true;
						break;
					}
				}
				if (bad_ally) {
					Add(true, Kind::HOUSE, id, Reference::By::HOUSE, -1,
						"Names an ally house that does not exist.", {rank, i, 1, -1});
				}
			}

			if (auto const actslike = Doc.Get(id, "ActsLike"); actslike && !Trim(*actslike).empty()) {
				auto const v = Parse_Ini_Int(*actslike);
				if (!v || (*v != -1 && (*v < 0 || static_cast<std::size_t>(*v) >= AllHouses.size()))) {
					Add(true, Kind::HOUSE, id, Reference::By::HOUSE, -1,
						"Acts like a house that does not exist.", {rank, i, 2, -1});
				}
			}

			if (check_col) {
				if (auto const color = Doc.Get(id, "Color"); color && !Trim(*color).empty()) {
					if (!Lists.Has_Id_Or_Name(Value::COLOUR, *color)) {
						Add(true, Kind::HOUSE, id, Reference::By::HOUSE, -1,
							"Names a color that does not exist.", {rank, i, 3, -1});
					}
				}
			}

			if (check_bldg) {
				if (auto const nc_raw = Doc.Get(id, "NodeCount")) {
					int const count = Parse_Ini_Int(*nc_raw).value_or(0);
					for (int ni = 0; ni < count; ++ni) {
						char key[16];
						std::snprintf(key, sizeof(key), "%03d", ni);
						auto const nv = Doc.Get(id, key);
						if (!nv || nv->empty()) break;
						std::string_view view = *nv;
						std::string_view bldg;
						if (!Next_NonEmpty_Comma(view, bldg)) continue;
						bldg = Trim(bldg);
						if (bldg == "-1" || bldg == "-2" || bldg == "-3") continue;
						if (!Lists.Has_Id(Value::BUILDING, bldg)) {
							Add(true, Kind::HOUSE, id, Reference::By::HOUSE, -1,
								"A base node names a building that does not exist.", {rank, i, 4, ni});
							break;
						}
					}
				}
			}
		}
	}

	void Check_Waypoints()
	{
		std::size_t const rank = Section_Rank("Waypoints");
		for (std::size_t i = 0; i < Waypoints.size(); ++i) {
			if (Waypoints[i].Number == WAYPT_SPECIAL) {
				Add(true, Kind::WAYPOINT, "100", Reference::By::TAG, -1,
					"Waypoint 100 is reserved by the game.", {rank, i, 0, -1});
			}
		}
	}

	void Check_Triggers_Post()
	{
		std::size_t const rank = Section_Rank("Triggers");
		std::vector<bool> has_cell(Trigs.size(), false);
		std::vector<bool> has_obj(Trigs.size(), false);

		// Propagate attachments along Tag -> Trigger -> Linked chains (tag.cpp:54-62).
		for (TagData const & tg : Tags) {
			std::string const tgl = Lower(tg.Id);
			bool const hc = CellAttachedTags.contains(tgl);
			bool const ho = ObjAttachedTags.contains(tgl);
			if (!hc && !ho) continue;

			std::string cur_key = Lower(tg.Trigger);
			std::unordered_set<std::size_t> visited;
			while (!cur_key.empty()) {
				auto const it = TrigIndex.find(cur_key);
				if (it == TrigIndex.end() || !visited.insert(it->second).second) break;
				if (hc) has_cell[it->second] = true;
				if (ho) has_obj[it->second] = true;
				std::string const & nxt = Trigs[it->second].Linked;
				if (nxt.empty()) break;
				cur_key = Lower(nxt);
			}
		}

		for (std::size_t ti = 0; ti < Trigs.size(); ++ti) {
			TrigData const & t = Trigs[ti];

			// Self-enable only (serious) vs switched off and never enabled (hint).
			if (t.Disabled) {
				bool other_enables = false;
				int self_action = -1;
				for (auto const & [src, act_where] : EnabledBy[ti]) {
					if (src == ti) {
						if (self_action < 0) self_action = act_where;
					} else {
						other_enables = true;
					}
				}
				if (self_action >= 0 && !other_enables) {
					Add(true, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_ACTION, self_action,
						"Is switched off and only switches itself on.", {rank, ti, 7, self_action});
				} else if (EnabledBy[ti].empty()) {
					Add(false, Kind::TRIGGER, t.Id, Reference::By::TAG, -1,
						"Is switched off and nothing ever switches it on.", {rank, ti, 7, -1});
				}
			}

			// Events that need an attached cell, object, or team.
			for (std::size_t ei = 0; ei < t.Events.size(); ++ei) {
				AttachNeed const need = Event_Attach_Need(t.Events[ei].Id());
				int const w = static_cast<int>(ei);
				std::string const prefix = "Event " + std::to_string(ei + 1) + " ";
				if (need == AttachNeed::CELL && !has_cell[ti]) {
					Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
						prefix + "needs a cell, but nothing is attached.", {rank, ti, 8, w});
				} else if (need == AttachNeed::OBJECT && !has_obj[ti]) {
					Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
						prefix + "needs an object or team, but nothing is attached.", {rank, ti, 8, w});
				} else if (need == AttachNeed::CELL_OR_OBJECT && !has_cell[ti] && !has_obj[ti]) {
					Add(false, Kind::TRIGGER, t.Id, Reference::By::TRIGGER_EVENT, w,
						prefix + "needs a cell or object, but nothing is attached.", {rank, ti, 8, w});
				}
			}
		}
	}

	void Check_Unused()
	{
		// Scan map [Tutorial] for {{l_name}} template references to local variables.
		for (MapText::Entry const & e : Doc.Entries("Tutorial")) {
			Collect_Template_Locals(e.Value, VarByName, UsedVars);
		}

		std::size_t const team_rank = Section_Rank("TeamTypes");
		std::unordered_set<std::string> seen;
		for (std::size_t i = 0; i < TeamEntries.size(); ++i) {
			std::string const & id = TeamEntries[i].Value;
			if (id.empty()) continue;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;
			if (!BaseTeamSet.contains(low) && !UsedTeams.contains(low)) {
				Add(false, Kind::TEAM, id, Reference::By::TEAM, -1,
					"Nobody uses this team.", {team_rank, i, 9, -1});
			}
		}

		std::size_t const tf_rank = Section_Rank("TaskForces");
		seen.clear();
		for (std::size_t i = 0; i < TfEntries.size(); ++i) {
			std::string const & id = TfEntries[i].Value;
			if (id.empty()) continue;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;
			if (!BaseTfSet.contains(low) && !UsedTfs.contains(low)) {
				Add(false, Kind::TASKFORCE, id, Reference::By::TAG, -1,
					"Nobody uses this task force.", {tf_rank, i, 9, -1});
			}
		}

		std::size_t const script_rank = Section_Rank("ScriptTypes");
		seen.clear();
		for (std::size_t i = 0; i < ScriptEntries.size(); ++i) {
			std::string const & id = ScriptEntries[i].Value;
			if (id.empty()) continue;
			std::string const low = Lower(id);
			if (!seen.insert(low).second) continue;
			if (!BaseScriptSet.contains(low) && !UsedScripts.contains(low)) {
				Add(false, Kind::SCRIPT, id, Reference::By::TAG, -1,
					"Nobody uses this script.", {script_rank, i, 9, -1});
			}
		}

		std::size_t const var_rank = Section_Rank("VariableNames");
		std::unordered_set<int> seen_vars;
		for (std::size_t i = 0; i < VarEntries.size(); ++i) {
			auto const idx = Parse_Digits(VarEntries[i].Key);
			if (!idx || *idx < 0 || *idx >= MapLogic::MAX_VARIABLES) continue;
			if (!seen_vars.insert(*idx).second) continue;
			std::string_view val = VarEntries[i].Value;
			std::size_t const comma = val.find(',');
			std::string_view const name = Trim(comma == std::string_view::npos ? val : val.substr(0, comma));
			if (name.empty() || name.size() > MAX_VAR_NAME) continue;
			if (!UsedVars.contains(*idx)) {
				Add(false, Kind::VARIABLE, std::to_string(*idx), Reference::By::TAG, -1,
					"Nobody uses this variable.", {var_rank, i, 9, -1});
			}
		}
	}

	MapLogic::Map const & MapRef;
	MapText::Document const & Doc;
	MapLogic::Base const & Under;
	ListCache Lists;

	std::unordered_map<std::string, std::size_t> SecRank;

	std::vector<MapText::Entry> HouseEntries, TeamEntries, TfEntries, ScriptEntries;
	std::vector<MapText::Entry> TrigEntries, TagEntries, AiTrigEntries, VarEntries;
	std::vector<Row> HouseRows;
	std::vector<Waypoint> Waypoints;
	std::vector<CellTag> CellTags;
	std::vector<MapObject> Objects;

	std::vector<std::string> AllHouses, AllTfs, AllScripts, AllTeams, TrigIds, TagIds;
	std::vector<std::string> NumberedScripts;	// As script steps count them: those the teams name come first.
	std::unordered_set<std::string> HouseSet, TfSet, ScriptSet, TeamSet, TrigSet, TagSet;
	std::unordered_set<std::string> BaseTfSet, BaseScriptSet, BaseTeamSet;
	std::unordered_map<std::string, std::string> TeamByGivenName;
	std::unordered_map<std::string, int> VarByName;
	std::unordered_set<int> PlacedWaypoints;

	std::vector<TrigData> Trigs;
	std::vector<TagData> Tags;
	std::unordered_map<std::string, std::size_t> TrigIndex;

	std::vector<std::vector<std::pair<std::size_t, int>>> EnabledBy;
	std::unordered_set<std::string> CellAttachedTags, ObjAttachedTags;
	std::unordered_set<std::string> UsedTeams, UsedTfs, UsedScripts, AiBuiltTeams;
	std::unordered_set<int> UsedVars;
	std::unordered_map<std::string, int> LocalTeamMax;
	std::unordered_map<std::string, std::size_t> LocalTeamOrder;

	std::vector<OrderedFinding> Items;
};

}


std::vector<Finding> Check(MapLogic::Map const & map, MapValue::Lists const & lists)
{
	Checker checker(map, lists);
	return checker.Run();
}

}
