// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapvalue.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace MapValue {

namespace {

using MapCatalog::Entry;
using MapCatalog::Field;
using MapCatalog::Param;
using MapCatalog::Value;

constexpr int WAYPT_COUNT = 32767;
constexpr int FRAMES_PER_SECOND = 15;
constexpr int SPAWN_FIRST = 50;
constexpr int SPAWN_COUNT = 8;
constexpr int PLAYER_AT_FIRST = 4475;

char const * const kTargetProperties[4] = {
	"Least threat",
	"Greatest threat",
	"Nearest",
	"Farthest",
};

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


std::string_view Trim(std::string_view text) noexcept
{
	while (!text.empty() && Is_Trim_Byte(text.front())) text.remove_prefix(1);
	while (!text.empty() && Is_Trim_Byte(text.back())) text.remove_suffix(1);
	return text;
}


char Lower_Ascii(char ch) noexcept
{
	return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}


bool Equals_CI(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}


std::optional<int> Parse_Int(std::string_view raw) noexcept
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return std::nullopt;
	// from_chars rejects leading '+', which INI numbers occasionally carry.
	std::string_view parse = s;
	if (parse.front() == '+') {
		parse.remove_prefix(1);
		if (parse.empty() || parse.front() == '-' || parse.front() == '+') return std::nullopt;
	}
	int val = 0;
	auto const [ptr, ec] = std::from_chars(parse.data(), parse.data() + parse.size(), val);
	if (ec != std::errc{} || ptr != parse.data() + parse.size()) return std::nullopt;
	return val;
}


std::optional<int> Parse_Waypoint_Entry_Key(std::string_view key) noexcept
{
	// Matches WaypointName::Entry_Number (waypointname.h:61): plain decimal without leading zeros.
	if (key.empty() || (key.size() > 1 && key.front() == '0')) return std::nullopt;
	for (char ch : key) {
		if (ch < '0' || ch > '9') return std::nullopt;
	}
	auto const n = Parse_Int(key);
	if (!n || *n < 0 || *n >= WAYPT_COUNT) return std::nullopt;
	return n;
}


bool Is_None_Word(std::string_view s) noexcept
{
	return s.empty() || Equals_CI(s, "none") || Equals_CI(s, "<none>");
}


std::optional<bool> Parse_Bool(std::string_view raw) noexcept
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return std::nullopt;
	if (auto const n = Parse_Int(s)) return *n != 0;
	switch (Lower_Ascii(s.front())) {
	case 'y':
	case 't': return true;
	case 'n':
	case 'f': return false;
	default: return std::nullopt;
	}
}


int Spawn_From_Name(std::string_view name) noexcept
{
	for (int i = 0; i < SPAWN_COUNT; ++i) {
		if (Equals_CI(name, kSpawnNames[i]) || Equals_CI(name, kPlayerAtNames[i])) return i;
	}
	return -1;
}


int Spawn_From_Number(int n) noexcept
{
	if (n >= SPAWN_FIRST && n < SPAWN_FIRST + SPAWN_COUNT) return n - SPAWN_FIRST;
	if (n >= PLAYER_AT_FIRST && n < PLAYER_AT_FIRST + SPAWN_COUNT) return n - PLAYER_AT_FIRST;
	return -1;
}


std::string Spawn_Label(int slot)
{
	return std::string("Player at ") + static_cast<char>('A' + slot);
}


std::string Format_Grouped(long long value)
{
	bool const neg = value < 0;
	unsigned long long mag = neg ? (0ull - static_cast<unsigned long long>(value)) : static_cast<unsigned long long>(value);
	std::string digits = std::to_string(mag);
	std::string out;
	out.reserve(digits.size() + digits.size() / 3 + (neg ? 1 : 0));
	if (neg) out.push_back('-');
	for (std::size_t i = 0; i < digits.size(); ++i) {
		if (i > 0 && (digits.size() - i) % 3 == 0) out.push_back(',');
		out.push_back(digits[i]);
	}
	return out;
}


std::string Format_Seconds(int seconds)
{
	return std::to_string(seconds) + (seconds == 1 || seconds == -1 ? " second" : " seconds");
}


std::string Format_Frames(int frames)
{
	std::string sec;
	if (frames % FRAMES_PER_SECOND == 0) {
		sec = Format_Seconds(frames / FRAMES_PER_SECOND);
	} else {
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%.1f", static_cast<double>(frames) / FRAMES_PER_SECOND);
		sec = buf;
		if (sec.size() >= 2 && sec.ends_with(".0")) sec.resize(sec.size() - 2);
		sec += (sec == "1" || sec == "-1") ? " second" : " seconds";
	}
	return sec + " (" + std::to_string(frames) + (frames == 1 || frames == -1 ? " frame)" : " frames)");
}


std::string Format_Float_Bits(int bits)
{
	float const f = std::bit_cast<float>(static_cast<std::uint32_t>(bits));
	if (!std::isfinite(f)) return std::to_string(bits);
	if (f == 0.0f) return "0";
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(f));
	return buf;
}


std::string Folded(std::string_view text)
{
	std::string low(text);
	for (char & c : low) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return low;
}


template <typename T>
std::unordered_map<std::string, int> Count_Names(std::vector<T> const & items)
{
	std::unordered_map<std::string, int> counts;
	counts.reserve(items.size());
	for (T const & it : items) {
		if (!it.Name.empty()) ++counts[Folded(it.Name)];
	}
	return counts;
}


std::string Display_Item(Item const & it, std::unordered_map<std::string, int> const & counts)
{
	if (it.Name.empty()) {
		return !it.Id.empty() ? it.Id : std::to_string(it.Number);
	}
	if (it.Id.empty() || Equals_CI(it.Name, it.Id)) return it.Name;
	auto const found = counts.find(Folded(it.Name));
	if (found != counts.end() && found->second > 1) {
		return it.Name + " (" + it.Id + ")";
	}
	return it.Name;
}


std::string Display_Item(std::vector<Item> const & items, std::size_t idx)
{
	Item const & it = items[idx];
	if (it.Name.empty()) {
		return !it.Id.empty() ? it.Id : std::to_string(it.Number);
	}
	if (it.Id.empty() || Equals_CI(it.Name, it.Id)) return it.Name;
	for (std::size_t j = 0; j < items.size(); ++j) {
		if (j != idx && Equals_CI(items[j].Name, it.Name)) {
			return it.Name + " (" + it.Id + ")";
		}
	}
	return it.Name;
}


struct NamedEntry {
	int Number = -1;
	std::string Id;
	std::string Name;
	bool FromMap = false;
};


std::string Display_Named(NamedEntry const & it, std::unordered_map<std::string, int> const & counts)
{
	if (it.Name.empty()) {
		return !it.Id.empty() ? it.Id : std::to_string(it.Number);
	}
	if (it.Id.empty() || Equals_CI(it.Name, it.Id)) return it.Name;
	auto const found = counts.find(Folded(it.Name));
	if (found != counts.end() && found->second > 1) {
		return it.Name + " (" + it.Id + ")";
	}
	return it.Name;
}


std::string Display_Named(std::vector<NamedEntry> const & items, std::size_t idx)
{
	NamedEntry const & it = items[idx];
	if (it.Name.empty()) {
		return !it.Id.empty() ? it.Id : std::to_string(it.Number);
	}
	if (it.Id.empty() || Equals_CI(it.Name, it.Id)) return it.Name;
	for (std::size_t j = 0; j < items.size(); ++j) {
		if (j != idx && Equals_CI(items[j].Name, it.Name)) {
			return it.Name + " (" + it.Id + ")";
		}
	}
	return it.Name;
}


std::size_t Find_List_Index_By_Number(std::vector<Item> const & items, int number)
{
	for (std::size_t i = 0; i < items.size(); ++i) {
		if (items[i].Number == number) return i;
	}
	return items.size();
}


std::size_t Find_List_Index_By_Id(std::vector<Item> const & items, std::string_view id)
{
	for (std::size_t i = 0; i < items.size(); ++i) {
		if (!items[i].Id.empty() && Equals_CI(items[i].Id, id)) return i;
	}
	return items.size();
}


bool Has_Id_CI(std::vector<NamedEntry> const & entries, std::string_view id)
{
	for (NamedEntry const & e : entries) {
		if (Equals_CI(e.Id, id)) return true;
	}
	return false;
}


std::vector<Item> const & Extra_List(Lists const & lists, Value list_kind)
{
	std::vector<Item> const & direct = lists.All(list_kind);
	if (!direct.empty()) return direct;
	if (list_kind == Value::HOUSE) return lists.All(Value::HOUSE_NAME);
	return direct;
}


// Collects map entries first, then base/game entries that the map does not override. The page asks for this for every line it
// draws, and a mission with the game's own teams below it has hundreds of them.
std::vector<NamedEntry> Collect_Logic(MapLogic::Map const & map, Lists const & lists, MapLogic::Kind logic_kind, Value list_kind)
{
	std::vector<NamedEntry> out;
	std::vector<Item> const & extra = Extra_List(lists, list_kind);

	std::unordered_map<std::string, int> numbers;
	std::vector<std::string> const numbered = map.Numbered(logic_kind);
	numbers.reserve(numbered.size());
	for (std::size_t i = 0; i < numbered.size(); ++i) numbers.emplace(Folded(numbered[i]), static_cast<int>(i));
	auto number = [&](std::string const & low) {
		auto const found = numbers.find(low);
		return found == numbers.end() ? -1 : found->second;
	};

	std::unordered_map<std::string, Item const *> known;
	known.reserve(extra.size());
	for (Item const & it : extra) if (!it.Id.empty()) known.emplace(Folded(it.Id), &it);
	auto known_name = [&](std::string const & low) {
		auto const found = known.find(low);
		return found == known.end() ? std::string{} : found->second->Name;
	};

	std::unordered_set<std::string> seen;
	for (MapLogic::Row const & row : map.List(logic_kind)) {
		if (row.Id.empty() && row.Name.empty()) continue;
		std::string const low = Folded(row.Id);
		out.push_back({number(low), row.Id, row.Name.empty() ? known_name(low) : row.Name, true});
		seen.insert(low);
	}

	auto add_global = [&](std::vector<std::string> const & ids) {
		for (std::string const & id : ids) {
			if (id.empty()) continue;
			std::string const low = Folded(id);
			if (seen.insert(low).second) out.push_back({number(low), id, known_name(low), false});
		}
	};

	MapLogic::Base const & base = map.Below();
	switch (logic_kind) {
	case MapLogic::Kind::HOUSE:
		add_global(base.Houses);
		break;
	case MapLogic::Kind::TEAM:
		add_global(base.Teams);
		add_global(base.TeamsAfterMap);
		break;
	case MapLogic::Kind::SCRIPT:
		add_global(base.Scripts);
		break;
	case MapLogic::Kind::TASKFORCE:
		add_global(base.TaskForces);
		break;
	default:
		break;
	}

	// Include remaining game items supplied only via Lists (e.g. standalone tests or rules-only entries).
	if (logic_kind != MapLogic::Kind::TRIGGER && logic_kind != MapLogic::Kind::TAG) {
		for (Item const & it : extra) {
			if (it.Id.empty() && it.Name.empty()) continue;
			std::string const id = !it.Id.empty() ? it.Id : it.Name;
			std::string const low = Folded(id);
			if (!seen.insert(low).second) continue;
			int const num = number(low);
			out.push_back({num < 0 ? it.Number : num, id, it.Name, false});
		}
	}
	return out;
}


struct WaypointEntry {
	int Number = -1;
	std::string Name;
};


std::vector<WaypointEntry> Collect_Waypoints(MapLogic::Map const & map, Lists const & lists)
{
	std::vector<WaypointEntry> out;
	std::vector<Item> const & extra = lists.All(Value::WAYPOINT);

	auto find_extra_name = [&](int n) -> std::string {
		std::size_t const idx = Find_List_Index_By_Number(extra, n);
		return idx < extra.size() ? extra[idx].Name : std::string{};
	};

	for (MapText::Entry const & ent : map.Document().Entries("Waypoints")) {
		auto const num = Parse_Waypoint_Entry_Key(ent.Key);
		auto const cell = Parse_Int(ent.Value);
		if (!num || !cell || *cell <= 0) continue;
		out.push_back({*num, find_extra_name(*num)});
	}
	for (Item const & it : extra) {
		if (it.Number < 0 || it.Number >= WAYPT_COUNT) continue;
		bool seen = false;
		for (WaypointEntry const & w : out) {
			if (w.Number == it.Number) {
				seen = true;
				break;
			}
		}
		if (!seen) out.push_back({it.Number, it.Name});
	}
	std::sort(out.begin(), out.end(), [](WaypointEntry const & a, WaypointEntry const & b) {
		return a.Number < b.Number;
	});
	return out;
}


std::string Waypoint_Display(std::vector<WaypointEntry> const & placed, int number, bool & missing)
{
	for (WaypointEntry const & w : placed) {
		if (w.Number == number) {
			missing = false;
			return !w.Name.empty() ? w.Name : ("Waypoint " + std::to_string(number));
		}
	}
	missing = true;
	return "Waypoint " + std::to_string(number);
}


std::vector<Item> Collect_Technos(Lists const & lists)
{
	std::vector<Item> const & direct = lists.All(Value::TECHNO_NAME);
	if (!direct.empty()) return direct;
	std::vector<Item> combined;
	for (Value kind : {Value::INFANTRY, Value::UNIT, Value::AIRCRAFT, Value::BUILDING}) {
		std::vector<Item> const & part = lists.All(kind);
		combined.insert(combined.end(), part.begin(), part.end());
	}
	return combined;
}


std::vector<Item> const & Colour_List(Lists const & lists)
{
	std::vector<Item> const & named = lists.All(Value::COLOUR_NAME);
	return !named.empty() ? named : lists.All(Value::COLOUR);
}


struct VarEntry {
	int Index = -1;
	std::string Name;
};


std::vector<VarEntry> Collect_Locals(MapLogic::Map const & map)
{
	std::vector<VarEntry> out;
	for (MapLogic::Row const & row : map.List(MapLogic::Kind::VARIABLE)) {
		auto const idx = Parse_Int(row.Id);
		if (!idx || *idx < 0 || *idx >= MapLogic::MAX_VARIABLES) continue;
		out.push_back({*idx, row.Name});
	}
	return out;
}


std::string Display_Var(VarEntry const & v, std::unordered_map<std::string, int> const & counts)
{
	if (v.Name.empty()) return "Variable " + std::to_string(v.Index);
	auto const found = counts.find(Folded(v.Name));
	if (found != counts.end() && found->second > 1) {
		return v.Name + " (" + std::to_string(v.Index) + ")";
	}
	return v.Name;
}


std::string Display_Var(std::vector<VarEntry> const & vars, std::size_t idx)
{
	VarEntry const & v = vars[idx];
	if (v.Name.empty()) return "Variable " + std::to_string(v.Index);
	for (std::size_t j = 0; j < vars.size(); ++j) {
		if (j != idx && Equals_CI(vars[j].Name, v.Name)) {
			return v.Name + " (" + std::to_string(v.Index) + ")";
		}
	}
	return v.Name;
}


bool Pointer_In_Span(Entry const & entry, std::span<Entry const> table) noexcept
{
	if (table.empty()) return false;
	Entry const * p = &entry;
	return p >= table.data() && p < table.data() + table.size();
}


Family Family_Of(Entry const & entry, Param const & param, MapLogic::Step const & step) noexcept
{
	if (Pointer_In_Span(entry, MapCatalog::Script_Actions())) return Family::SCRIPT;
	if (Pointer_In_Span(entry, MapCatalog::Actions())) return Family::ACTION;
	if (Pointer_In_Span(entry, MapCatalog::Events())) return Family::EVENT;
	if (param.Slot == 1) return Family::SCRIPT;
	if (step.Slot.size() >= 8) return Family::ACTION;
	if (Entry const * a = MapCatalog::Action(entry.Id); a && a->Name && entry.Name && std::string_view(a->Name) == entry.Name) {
		return Family::ACTION;
	}
	if (Entry const * e = MapCatalog::Event(entry.Id); e && e->Name && entry.Name && std::string_view(e->Name) == entry.Name) {
		return Family::EVENT;
	}
	return param.Slot >= 5 ? Family::ACTION : Family::EVENT;
}


bool Is_Dead_Step(Param const & param, MapLogic::Step const & step) noexcept
{
	int const id = step.Id();
	if (id < 0) return false;
	if (param.Slot == 1) {
		Entry const * e = MapCatalog::Script_Action(id);
		return e != nullptr && e->Dead;
	}
	if (step.Slot.size() >= 8) {
		Entry const * e = MapCatalog::Action(id);
		return e != nullptr && e->Dead;
	}
	if (step.Slot.size() >= 3) {
		Entry const * e = MapCatalog::Event(id);
		return e != nullptr && e->Dead;
	}
	return false;
}


bool Is_Action_Step(Param const & param, MapLogic::Step const & step) noexcept
{
	return param.Slot >= 2 && step.Slot.size() >= 8;
}


bool Is_Script_Param(Param const & param) noexcept
{
	return param.Slot == 1;
}


Entry const * Lookup_Entry(Family family, int id)
{
	switch (family) {
	case Family::EVENT: return MapCatalog::Event(id);
	case Family::ACTION: return MapCatalog::Action(id);
	case Family::SCRIPT: return MapCatalog::Script_Action(id);
	}
	return nullptr;
}


Shown Show_House_Number(MapLogic::Map const & map, Lists const & lists, std::span<MapCatalog::Choice const> choices,
	bool allow_any_house, bool allow_any_human, std::string_view raw)
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return {};
	auto const n = Parse_Int(s);
	if (!n) return {std::string(s), true};

	for (MapCatalog::Choice const & c : choices) {
		if (c.Number == *n) return {c.Name, false};
	}
	if (*n == -1) return allow_any_house ? Shown{"Any house", false} : Shown{std::string(s), true};
	if (*n == -4) return allow_any_human ? Shown{"Any human player", false} : Shown{std::string(s), true};
	if (*n == MapLogic::HOUSE_GONE) return {"Removed house", true};
	if (int const spawn = Spawn_From_Number(*n); spawn >= 0) return {Spawn_Label(spawn), false};

	std::vector<NamedEntry> const houses = Collect_Logic(map, lists, MapLogic::Kind::HOUSE, Value::HOUSE);
	std::string const by_num = map.By_Number(MapLogic::Kind::HOUSE, *n);
	if (!by_num.empty()) {
		for (std::size_t i = 0; i < houses.size(); ++i) {
			if (Equals_CI(houses[i].Id, by_num)) return {Display_Named(houses, i), false};
		}
		return {by_num, false};
	}
	for (std::size_t i = 0; i < houses.size(); ++i) {
		if (houses[i].Number == *n) return {Display_Named(houses, i), false};
	}
	return {std::string(s), true};
}


Shown Show_House_Name(MapLogic::Map const & map, Lists const & lists, std::string_view raw)
{
	std::string_view const s = Trim(raw);
	if (Is_None_Word(s)) return {};
	if (int const spawn = Spawn_From_Name(s); spawn >= 0) return {Spawn_Label(spawn), false};
	std::vector<NamedEntry> const houses = Collect_Logic(map, lists, MapLogic::Kind::HOUSE, Value::HOUSE);
	for (std::size_t i = 0; i < houses.size(); ++i) {
		if (Equals_CI(houses[i].Id, s) || (!houses[i].Name.empty() && Equals_CI(houses[i].Name, s))) {
			return {Display_Named(houses, i), false};
		}
	}
	return {std::string(s), true};
}


Shown Show_Logic_Ref(MapLogic::Map const & map, Lists const & lists, MapLogic::Kind logic_kind, Value list_kind,
	std::string_view raw, bool numeric_only, bool allow_short_numeric)
{
	std::string_view const s = Trim(raw);
	if (s.empty() || s == "-1" || Equals_CI(s, "<none>")) return {};

	std::vector<NamedEntry> const entries = Collect_Logic(map, lists, logic_kind, list_kind);

	auto find_by_num = [&](int n) -> Shown {
		std::string const by_num = map.By_Number(logic_kind, n);
		if (!by_num.empty()) {
			for (std::size_t i = 0; i < entries.size(); ++i) {
				if (Equals_CI(entries[i].Id, by_num)) return {Display_Named(entries, i), false};
			}
			return {by_num, false};
		}
		for (std::size_t i = 0; i < entries.size(); ++i) {
			if (entries[i].Number == n) return {Display_Named(entries, i), false};
		}
		return {std::string(s), true};
	};

	if (numeric_only) {
		auto const n = Parse_Int(s);
		if (!n) return {std::string(s), true};
		if (*n < 0) return {};
		return find_by_num(*n);
	}

	if (allow_short_numeric && s.size() < 3) {
		if (auto const n = Parse_Int(s)) {
			if (*n < 0) return {};
			return find_by_num(*n);
		}
	}

	for (std::size_t i = 0; i < entries.size(); ++i) {
		if (Equals_CI(entries[i].Id, s)) return {Display_Named(entries, i), false};
	}

	return {std::string(s), true};
}


Shown Show_Audio(Lists const & lists, Value kind, std::string_view raw, bool force_number, bool force_name)
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return {};
	if (force_name && Is_None_Word(s)) return {};
	if (!force_number && !force_name && Is_None_Word(s)) return {};

	std::vector<Item> const & items = lists.All(kind);
	if (!force_name) {
		if (auto const n = Parse_Int(s)) {
			if (*n < 0) return {};
			std::size_t const idx = Find_List_Index_By_Number(items, *n);
			if (idx < items.size()) return {Display_Item(items, idx), false};
			if (force_number) return {std::string(s), true};
		} else if (force_number) {
			return {std::string(s), true};
		}
	}

	std::size_t const idx = Find_List_Index_By_Id(items, s);
	if (idx < items.size()) return {Display_Item(items, idx), false};
	return {std::string(s), true};
}


Shown Show_List_By_Number(Lists const & lists, Value kind, std::string_view raw, bool optional_zero_default = false)
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return {};
	auto const n = Parse_Int(s);
	if (!n) return {std::string(s), true};
	std::vector<Item> const & items = lists.All(kind);
	std::size_t const idx = Find_List_Index_By_Number(items, *n);
	if (idx < items.size()) return {Display_Item(items, idx), false};
	if (optional_zero_default && *n == 0) return {"Default", false};
	return {std::string(s), true};
}


Shown Show_Text_Key(Lists const & lists, std::string_view raw, bool allow_literal)
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return {};
	std::vector<Item> const & items = lists.All(Value::TEXT);
	std::size_t idx = Find_List_Index_By_Id(items, s);
	if (idx == items.size()) {
		if (auto const n = Parse_Int(s)) {
			for (std::size_t i = 0; i < items.size(); ++i) {
				if (items[i].Id.empty() && items[i].Number == *n) {
					idx = i;
					break;
				}
			}
		}
	}
	if (idx < items.size()) {
		Item const & it = items[idx];
		if (!it.Name.empty()) return {it.Name, false};
		return {!it.Id.empty() ? it.Id : std::to_string(it.Number), false};
	}
	return {std::string(s), !allow_literal};
}


Shown Show_Core(MapLogic::Map const & map, Lists const & lists, Value kind, std::span<MapCatalog::Choice const> choices,
	std::string_view raw, bool allow_any_house, bool allow_any_human, bool optional_zero_default, bool allow_literal_text,
	int step_code, bool has_step, bool is_script, bool is_action)
{
	std::string_view const s = Trim(raw);
	switch (kind) {
	case Value::NONE:
		return {};
	case Value::NUMBER: {
		if (s.empty()) return {};
		return {std::string(s), !Parse_Int(s).has_value()};
	}
	case Value::FLOAT_BITS: {
		if (s.empty()) return {};
		auto const bits = Parse_Int(s);
		if (!bits) return {std::string(s), true};
		return {Format_Float_Bits(*bits), false};
	}
	case Value::FRAMES: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n) return {std::string(s), true};
		return {Format_Frames(*n), false};
	}
	case Value::SECONDS: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n) return {std::string(s), true};
		return {Format_Seconds(*n), false};
	}
	case Value::CREDITS: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n) return {std::string(s), true};
		return {Format_Grouped(*n) + (*n == 1 || *n == -1 ? " credit" : " credits"), false};
	}
	case Value::YESNO: {
		if (s.empty()) return {};
		auto const b = Parse_Bool(s);
		if (!b) return {std::string(s), true};
		return {*b ? "Yes" : "No", false};
	}
	case Value::HOUSE:
		return Show_House_Number(map, lists, choices, allow_any_house, allow_any_human, s);
	case Value::HOUSE_NAME:
		return Show_House_Name(map, lists, s);
	case Value::HOUSE_NAMES: {
		if (s.empty()) return {};
		std::string out;
		bool missing = false;
		std::size_t pos = 0;
		while (pos <= s.size()) {
			std::size_t const comma = s.find(',', pos);
			std::string_view const part = Trim(comma == std::string_view::npos ? s.substr(pos) : s.substr(pos, comma - pos));
			if (!part.empty()) {
				Shown const one = Show_House_Name(map, lists, part);
				if (!one.Text.empty()) {
					if (!out.empty()) out += ", ";
					out += one.Text;
				}
				if (one.Missing) missing = true;
			}
			if (comma == std::string_view::npos) break;
			pos = comma + 1;
		}
		return {std::move(out), missing};
	}
	case Value::TEAM:
		if (has_step && !is_script && step_code == 0) return {};
		return Show_Logic_Ref(map, lists, MapLogic::Kind::TEAM, Value::TEAM, s, is_script, is_action || !has_step);
	case Value::TRIGGER:
		if (has_step && step_code == 0) return {};
		return Show_Logic_Ref(map, lists, MapLogic::Kind::TRIGGER, Value::TRIGGER, s, false, is_action || !has_step);
	case Value::TAG:
		if (has_step && step_code == 0) return {};
		return Show_Logic_Ref(map, lists, MapLogic::Kind::TAG, Value::TAG, s, false, is_action || !has_step);
	case Value::SCRIPT:
		return Show_Logic_Ref(map, lists, MapLogic::Kind::SCRIPT, Value::SCRIPT, s, is_script, !has_step);
	case Value::TASKFORCE:
		return Show_Logic_Ref(map, lists, MapLogic::Kind::TASKFORCE, Value::TASKFORCE, s, false, false);
	case Value::GLOBAL: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n || *n < 0 || *n >= MapLogic::MAX_VARIABLES) return {std::string(s), true};
		std::vector<Item> const & globals = lists.All(Value::GLOBAL);
		std::size_t const idx = Find_List_Index_By_Number(globals, *n);
		if (idx < globals.size()) return {Display_Item(globals, idx), false};
		return {"Variable " + std::to_string(*n), false};
	}
	case Value::LOCAL: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n || *n < 0 || *n >= MapLogic::MAX_VARIABLES) return {std::string(s), true};
		std::vector<VarEntry> const locals = Collect_Locals(map);
		for (std::size_t i = 0; i < locals.size(); ++i) {
			if (locals[i].Index == *n) return {Display_Var(locals, i), false};
		}
		if (auto const var = map.Get_Variable(*n); var && !var->Name.empty()) {
			return {var->Name, false};
		}
		return {"Variable " + std::to_string(*n), false};
	}
	case Value::BUILDING:
	case Value::UNIT:
	case Value::INFANTRY:
	case Value::AIRCRAFT:
	case Value::SUPERWEAPON:
	case Value::WEAPON:
	case Value::ANIMATION:
	case Value::VOXEL_ANIMATION:
	case Value::PARTICLE:
	case Value::MOVIE:
		return Show_List_By_Number(lists, kind, s);
	case Value::COLOUR:
		return Show_List_By_Number(lists, Value::COLOUR, s, optional_zero_default);
	case Value::COLOUR_NAME: {
		if (Is_None_Word(s)) return {};
		std::vector<Item> const & items = Colour_List(lists);
		std::size_t const idx = Find_List_Index_By_Id(items, s);
		if (idx < items.size()) return {Display_Item(items, idx), false};
		for (std::size_t i = 0; i < items.size(); ++i) {
			if (!items[i].Name.empty() && Equals_CI(items[i].Name, s)) return {Display_Item(items, i), false};
		}
		return {std::string(s), true};
	}
	case Value::TECHNO_NAME: {
		if (Is_None_Word(s)) return {};
		std::vector<Item> const technos = Collect_Technos(lists);
		std::size_t idx = Find_List_Index_By_Id(technos, s);
		if (idx < technos.size()) return {Display_Item(technos, idx), false};
		std::vector<Item> const & buildings = lists.All(Value::BUILDING);
		idx = Find_List_Index_By_Id(buildings, s);
		if (idx < buildings.size()) return {Display_Item(buildings, idx), false};
		return {std::string(s), true};
	}
	case Value::WAYPOINT: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n || *n < 0 || *n >= WAYPT_COUNT) return {std::string(s), true};
		bool missing = false;
		std::string text = Waypoint_Display(Collect_Waypoints(map, lists), *n, missing);
		return {std::move(text), missing};
	}
	case Value::WAYPOINT_LETTER: {
		if (s.empty()) return {};
		int const n = Waypoint_Number(s);
		if (n < 0) return {std::string(s), true};
		bool missing = false;
		std::string text = Waypoint_Display(Collect_Waypoints(map, lists), n, missing);
		return {std::move(text), missing};
	}
	case Value::CELL: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n || *n < 0) return {std::string(s), true};
		return {"Cell " + std::to_string(*n % 1000) + ", " + std::to_string(*n / 1000), false};
	}
	case Value::TEXT:
		return Show_Text_Key(lists, s, allow_literal_text);
	case Value::SPEECH: {
		bool const force_num = is_script || (has_step && step_code == 0);
		bool const force_name = has_step && !is_script && step_code == 5;
		return Show_Audio(lists, Value::SPEECH, s, force_num, force_name);
	}
	case Value::SOUND: {
		bool const force_num = is_script || (has_step && step_code == 0);
		bool const force_name = has_step && !is_script && step_code == 6;
		return Show_Audio(lists, Value::SOUND, s, force_num, force_name);
	}
	case Value::THEME: {
		bool const force_num = is_script || (has_step && step_code == 0);
		bool const force_name = has_step && !is_script && step_code == 7;
		return Show_Audio(lists, Value::THEME, s, force_num, force_name);
	}
	case Value::BUILDING_PROPERTY: {
		if (s.empty()) return {};
		auto const val = Parse_Int(s);
		if (!val) return {std::string(s), true};
		int const btype = *val & 0xFFFF;
		int const prop = (*val >> 16) & 0xFFFF;
		Shown const b = Show_List_By_Number(lists, Value::BUILDING, std::to_string(btype));
		bool const bad_prop = prop < 0 || prop >= 4;
		std::string const pname = bad_prop ? ("Mode " + std::to_string(prop)) : std::string(kTargetProperties[prop]);
		return {b.Text + " (" + pname + ")", b.Missing || bad_prop};
	}
	case Value::ANIMATION_LOOPS: {
		if (s.empty()) return {};
		auto const val = Parse_Int(s);
		if (!val) return {std::string(s), true};
		int const anim = *val & 0xFFFF;
		int const loops = (*val >> 16) & 0xFFFF;
		Shown const a = Show_List_By_Number(lists, Value::ANIMATION, std::to_string(anim));
		if (loops <= 0) return a;
		return {a.Text + " (" + std::to_string(loops) + (loops == 1 ? " loop)" : " loops)"), a.Missing};
	}
	case Value::CHOICE: {
		if (s.empty()) return {};
		auto const n = Parse_Int(s);
		if (!n) return {std::string(s), true};
		for (MapCatalog::Choice const & c : choices) {
			if (c.Number == *n) return {c.Name, false};
		}
		return {std::string(s), true};
	}
	case Value::CHOICE_NAME: {
		if (s.empty()) return {};
		for (MapCatalog::Choice const & c : choices) {
			if ((c.Key && Equals_CI(c.Key, s)) || Equals_CI(c.Name, s)) return {c.Name, false};
		}
		return {std::string(s), true};
	}
	case Value::NAME:
		return {std::string(s), false};
	}
	return {};
}


void Prepend_Missing(std::vector<Choice> & out, std::string_view raw, std::string name = {}, std::string sub = {})
{
	if (raw.empty()) return;
	for (Choice const & c : out) {
		if (c.Now) return;
	}
	if (name.empty()) name = std::string(raw);
	out.insert(out.begin(), Choice{std::string(raw), std::move(name), std::move(sub), true});
}


std::vector<Choice> Choices_Core(MapLogic::Map const & map, Lists const & lists, Value kind, std::span<MapCatalog::Choice const> choices,
	std::string_view raw, bool is_field, bool optional, bool allow_any_house, bool allow_any_human, int step_code, bool has_step, bool is_script, bool is_action)
{
	std::string_view const s = Trim(raw);
	std::vector<Choice> out;

	switch (kind) {
	case Value::NONE:
	case Value::NUMBER:
	case Value::FLOAT_BITS:
	case Value::FRAMES:
	case Value::SECONDS:
	case Value::CREDITS:
	case Value::CELL:
	case Value::NAME:
		return out;

	case Value::YESNO: {
		auto const b = Parse_Bool(s);
		out.push_back({is_field ? "no" : "0", "No", "", b.has_value() && !*b});
		out.push_back({is_field ? "yes" : "1", "Yes", "", b.has_value() && *b});
		if (!s.empty() && !b.has_value()) Prepend_Missing(out, s);
		return out;
	}

	case Value::CHOICE: {
		auto const n = Parse_Int(s);
		for (MapCatalog::Choice const & c : choices) {
			out.push_back({std::to_string(c.Number), c.Name, "", n.has_value() && *n == c.Number});
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}

	case Value::CHOICE_NAME: {
		for (MapCatalog::Choice const & c : choices) {
			char const * key = c.Key ? c.Key : c.Name;
			bool const now = !s.empty() && (Equals_CI(s, key) || Equals_CI(s, c.Name));
			out.push_back({key, c.Name, "", now});
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}

	case Value::HOUSE: {
		auto const cur = Parse_Int(s);
		for (MapCatalog::Choice const & c : choices) {
			out.push_back({std::to_string(c.Number), c.Name, "", cur.has_value() && *cur == c.Number});
		}
		if (allow_any_house) out.push_back({"-1", "Any house", "", cur.has_value() && *cur == -1});
		if (allow_any_human) out.push_back({"-4", "Any human player", "", cur.has_value() && *cur == -4});

		std::vector<NamedEntry> const houses = Collect_Logic(map, lists, MapLogic::Kind::HOUSE, Value::HOUSE);
		auto const counts = Count_Names(houses);
		for (std::size_t i = 0; i < houses.size(); ++i) {
			if (houses[i].Number < 0) continue;
			std::string const label = Display_Named(houses[i], counts);
			std::string const sub = Equals_CI(label, houses[i].Id) ? std::to_string(houses[i].Number) : houses[i].Id;
			out.push_back({std::to_string(houses[i].Number), label, sub, cur.has_value() && *cur == houses[i].Number});
		}
		for (int i = 0; i < SPAWN_COUNT; ++i) {
			int const num = SPAWN_FIRST + i;
			bool const now = cur.has_value() && (*cur == num || *cur == PLAYER_AT_FIRST + i);
			out.push_back({std::to_string(num), Spawn_Label(i), kSpawnNames[i], now});
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}

	case Value::HOUSE_NAME: {
		if (is_field) out.push_back({"", "None", "", Is_None_Word(s)});
		std::vector<NamedEntry> const houses = Collect_Logic(map, lists, MapLogic::Kind::HOUSE, Value::HOUSE);
		auto const counts = Count_Names(houses);
		for (std::size_t i = 0; i < houses.size(); ++i) {
			std::string const label = Display_Named(houses[i], counts);
			std::string const sub = Equals_CI(label, houses[i].Id) ? std::string{} : houses[i].Id;
			bool const now = !s.empty() && Equals_CI(houses[i].Id, s);
			out.push_back({houses[i].Id, label, sub, now});
		}
		int const cur_spawn = Spawn_From_Name(s);
		for (int i = 0; i < SPAWN_COUNT; ++i) {
			out.push_back({kSpawnNames[i], Spawn_Label(i), kSpawnNames[i], cur_spawn == i});
		}
		if (!Is_None_Word(s)) Prepend_Missing(out, s);
		return out;
	}

	case Value::HOUSE_NAMES: {
		std::vector<std::string_view> selected;
		std::size_t pos = 0;
		while (pos <= s.size()) {
			std::size_t const comma = s.find(',', pos);
			std::string_view const part = Trim(comma == std::string_view::npos ? s.substr(pos) : s.substr(pos, comma - pos));
			if (!part.empty()) selected.push_back(part);
			if (comma == std::string_view::npos) break;
			pos = comma + 1;
		}
		auto has_sel = [&](std::string_view id) {
			for (std::string_view p : selected) {
				if (Equals_CI(p, id)) return true;
			}
			return false;
		};
		std::vector<NamedEntry> const houses = Collect_Logic(map, lists, MapLogic::Kind::HOUSE, Value::HOUSE);
		auto const counts = Count_Names(houses);
		for (std::size_t i = 0; i < houses.size(); ++i) {
			std::string const label = Display_Named(houses[i], counts);
			std::string const sub = Equals_CI(label, houses[i].Id) ? std::string{} : houses[i].Id;
			out.push_back({houses[i].Id, label, sub, has_sel(houses[i].Id)});
		}
		for (std::string_view p : selected) {
			if (!Has_Id_CI(houses, p)) {
				out.insert(out.begin(), Choice{std::string(p), std::string(p), "", true});
			}
		}
		return out;
	}

	case Value::TEAM:
	case Value::TRIGGER:
	case Value::TAG:
	case Value::SCRIPT:
	case Value::TASKFORCE: {
		MapLogic::Kind const lkind = (kind == Value::TEAM) ? MapLogic::Kind::TEAM
			: (kind == Value::TRIGGER) ? MapLogic::Kind::TRIGGER
			: (kind == Value::TAG) ? MapLogic::Kind::TAG
			: (kind == Value::SCRIPT) ? MapLogic::Kind::SCRIPT
			: MapLogic::Kind::TASKFORCE;
		bool const use_number = is_script;
		bool const empty_ref = s.empty() || s == "-1" || Equals_CI(s, "<none>")
			|| (has_step && !is_script && step_code == 0 && (kind == Value::TEAM || kind == Value::TRIGGER || kind == Value::TAG));

		std::string cur_id;
		auto const cur_num = Parse_Int(s);
		if (!empty_ref) {
			if (use_number && cur_num && *cur_num >= 0) {
				cur_id = map.By_Number(lkind, *cur_num);
			} else if ((is_action || !has_step) && !use_number && s.size() < 3 && cur_num && *cur_num >= 0) {
				cur_id = map.By_Number(lkind, *cur_num);
			} else {
				cur_id = std::string(s);
			}
		}

		if (is_field || optional) out.push_back({"", "None", "", empty_ref});
		std::vector<NamedEntry> const entries = Collect_Logic(map, lists, lkind, kind);
		auto const counts = Count_Names(entries);
		out.reserve(out.size() + entries.size());
		for (std::size_t i = 0; i < entries.size(); ++i) {
			if (use_number && entries[i].Number < 0) continue;
			std::string const raw_val = use_number ? std::to_string(entries[i].Number) : entries[i].Id;
			std::string const label = Display_Named(entries[i], counts);
			std::string const sub = Equals_CI(label, entries[i].Id)
				? (entries[i].Number >= 0 ? std::to_string(entries[i].Number) : std::string{})
				: entries[i].Id;
			bool const now = !empty_ref && (
				(!cur_id.empty() && Equals_CI(entries[i].Id, cur_id))
				|| (use_number && cur_num && entries[i].Number == *cur_num));
			out.push_back({raw_val, label, sub, now});
		}
		if (!empty_ref) Prepend_Missing(out, s);
		return out;
	}

	case Value::LOCAL: {
		auto const cur = Parse_Int(s);
		std::vector<VarEntry> const locals = Collect_Locals(map);
		auto const counts = Count_Names(locals);
		out.reserve(locals.size());
		for (std::size_t i = 0; i < locals.size(); ++i) {
			out.push_back({std::to_string(locals[i].Index), Display_Var(locals[i], counts), std::to_string(locals[i].Index),
				cur.has_value() && *cur == locals[i].Index});
		}
		if (cur && *cur >= 0 && *cur < MapLogic::MAX_VARIABLES) {
			bool found = false;
			for (Choice const & c : out) if (c.Now) found = true;
			if (!found) {
				out.insert(out.begin(), Choice{std::to_string(*cur), "Variable " + std::to_string(*cur), std::to_string(*cur), true});
			}
		} else if (!s.empty()) {
			Prepend_Missing(out, s);
		}
		return out;
	}

	case Value::GLOBAL: {
		auto const cur = Parse_Int(s);
		std::vector<Item> const & globals = lists.All(Value::GLOBAL);
		auto const counts = Count_Names(globals);
		out.reserve(globals.size());
		for (std::size_t i = 0; i < globals.size(); ++i) {
			if (globals[i].Id.empty() && globals[i].Name.empty() && globals[i].Number < 0) continue;
			std::string const label = Display_Item(globals[i], counts);
			out.push_back({std::to_string(globals[i].Number), label, std::to_string(globals[i].Number),
				cur.has_value() && *cur == globals[i].Number});
		}
		if (cur && *cur >= 0 && *cur < MapLogic::MAX_VARIABLES) {
			bool found = false;
			for (Choice const & c : out) if (c.Now) found = true;
			if (!found) {
				out.insert(out.begin(), Choice{std::to_string(*cur), "Variable " + std::to_string(*cur), std::to_string(*cur), true});
			}
		} else if (!s.empty()) {
			Prepend_Missing(out, s);
		}
		return out;
	}

	case Value::WAYPOINT:
	case Value::WAYPOINT_LETTER: {
		bool const letter = kind == Value::WAYPOINT_LETTER;
		int cur = -1;
		if (!s.empty()) {
			if (letter) cur = Waypoint_Number(s);
			else if (auto const n = Parse_Int(s); n && *n >= 0 && *n < WAYPT_COUNT) cur = *n;
		}
		if (is_field || optional) out.push_back({"", "None", "", s.empty()});
		std::vector<WaypointEntry> const placed = Collect_Waypoints(map, lists);
		for (WaypointEntry const & w : placed) {
			std::string const letters = Waypoint_Letters(w.Number);
			std::string const label = !w.Name.empty() ? w.Name : ("Waypoint " + std::to_string(w.Number));
			out.push_back({letter ? letters : std::to_string(w.Number), label, letter ? std::to_string(w.Number) : letters,
				cur == w.Number});
		}
		if (!s.empty()) {
			if (cur >= 0) Prepend_Missing(out, letter ? Waypoint_Letters(cur) : std::to_string(cur), "Waypoint " + std::to_string(cur), "");
			else Prepend_Missing(out, s);
		}
		return out;
	}

	case Value::SPEECH:
	case Value::SOUND:
	case Value::THEME: {
		std::vector<Item> const & items = lists.All(kind);
		// Keep numeric form when editing an existing numeric action or any script step; otherwise use names.
		bool const keep_number = is_script || (has_step && step_code == 0 && !s.empty());
		auto const cur_num = Parse_Int(s);
		bool const cur_is_num = is_script || (has_step && step_code == 0) || (!has_step && cur_num.has_value());
		bool const empty_ref = s.empty() || (!cur_is_num && Is_None_Word(s)) || (cur_is_num && cur_num && *cur_num < 0);

		auto const counts = Count_Names(items);
		out.reserve(items.size());
		for (std::size_t i = 0; i < items.size(); ++i) {
			Item const & it = items[i];
			if (it.Id.empty() && it.Name.empty()) continue;
			std::string const raw_val = (!keep_number && !it.Id.empty()) ? it.Id : std::to_string(it.Number);
			std::string const label = Display_Item(it, counts);
			std::string const sub = !it.Id.empty() && !Equals_CI(label, it.Id) ? it.Id : std::to_string(it.Number);
			bool const now = !empty_ref && (cur_is_num
				? (cur_num.has_value() && *cur_num == it.Number)
				: (!it.Id.empty() && Equals_CI(it.Id, s)));
			out.push_back({raw_val, label, sub, now});
		}
		if (!empty_ref) Prepend_Missing(out, s);
		return out;
	}

	case Value::TEXT: {
		std::vector<Item> const & items = lists.All(Value::TEXT);
		auto const cur_num = Parse_Int(s);
		auto const counts = Count_Names(items);
		out.reserve(items.size());
		for (std::size_t i = 0; i < items.size(); ++i) {
			Item const & it = items[i];
			if (it.Id.empty() && it.Name.empty()) continue;
			std::string const raw_val = !it.Id.empty() ? it.Id : std::to_string(it.Number);
			std::string const label = Display_Item(it, counts);
			bool const now = !s.empty() && ((!it.Id.empty() && Equals_CI(it.Id, s))
				|| (it.Id.empty() && cur_num.has_value() && *cur_num == it.Number));
			out.push_back({raw_val, label, raw_val, now});
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}

	case Value::BUILDING:
	case Value::UNIT:
	case Value::INFANTRY:
	case Value::AIRCRAFT:
	case Value::SUPERWEAPON:
	case Value::WEAPON:
	case Value::ANIMATION:
	case Value::VOXEL_ANIMATION:
	case Value::PARTICLE:
	case Value::COLOUR:
	case Value::MOVIE: {
		auto const cur = Parse_Int(s);
		std::vector<Item> const & items = lists.All(kind);
		auto const counts = Count_Names(items);
		out.reserve(items.size());
		for (std::size_t i = 0; i < items.size(); ++i) {
			Item const & it = items[i];
			if (it.Id.empty() && it.Name.empty()) continue;
			std::string const label = Display_Item(it, counts);
			std::string const sub = !it.Id.empty() && !Equals_CI(label, it.Id) ? it.Id : std::to_string(it.Number);
			out.push_back({std::to_string(it.Number), label, sub, cur.has_value() && *cur == it.Number});
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}

	case Value::COLOUR_NAME: {
		if (is_field) out.push_back({"", "Default", "", Is_None_Word(s)});
		std::vector<Item> const & items = Colour_List(lists);
		auto const counts = Count_Names(items);
		out.reserve(out.size() + items.size());
		for (std::size_t i = 0; i < items.size(); ++i) {
			Item const & it = items[i];
			if (it.Id.empty() && it.Name.empty()) continue;
			std::string const key = !it.Id.empty() ? it.Id : it.Name;
			std::string const label = Display_Item(it, counts);
			bool const now = !s.empty() && (Equals_CI(key, s) || (!it.Name.empty() && Equals_CI(it.Name, s)));
			out.push_back({key, label, Equals_CI(label, key) ? std::string{} : key, now});
		}
		if (!Is_None_Word(s)) Prepend_Missing(out, s);
		return out;
	}

	case Value::TECHNO_NAME: {
		if (is_field) out.push_back({"", "None", "", Is_None_Word(s)});
		std::vector<Item> const technos = Collect_Technos(lists);
		auto const counts = Count_Names(technos);
		out.reserve(out.size() + technos.size());
		for (std::size_t i = 0; i < technos.size(); ++i) {
			Item const & it = technos[i];
			if (it.Id.empty() && it.Name.empty()) continue;
			std::string const key = !it.Id.empty() ? it.Id : it.Name;
			std::string const label = Display_Item(it, counts);
			out.push_back({key, label, Equals_CI(label, key) ? std::string{} : key, !s.empty() && Equals_CI(key, s)});
		}
		if (!Is_None_Word(s)) Prepend_Missing(out, s);
		return out;
	}

	case Value::BUILDING_PROPERTY: {
		auto const cur = Parse_Int(s);
		std::vector<Item> const & buildings = lists.All(Value::BUILDING);
		auto const counts = Count_Names(buildings);
		out.reserve(buildings.size() * 4);
		for (std::size_t i = 0; i < buildings.size(); ++i) {
			Item const & b = buildings[i];
			if (b.Id.empty() && b.Name.empty()) continue;
			std::string const bname = Display_Item(b, counts);
			for (int prop = 0; prop < 4; ++prop) {
				int const packed = (prop << 16) | (b.Number & 0xFFFF);
				out.push_back({std::to_string(packed), bname + " (" + kTargetProperties[prop] + ")", b.Id,
					cur.has_value() && *cur == packed});
			}
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}

	case Value::ANIMATION_LOOPS: {
		auto const cur = Parse_Int(s);
		int const cur_loops = cur ? ((*cur >> 16) & 0xFFFF) : 1;
		int const keep_loops = cur_loops > 0 ? cur_loops : 1;
		int const cur_anim = cur ? (*cur & 0xFFFF) : -1;
		std::vector<Item> const & anims = lists.All(Value::ANIMATION);
		auto const counts = Count_Names(anims);
		out.reserve(anims.size());
		for (std::size_t i = 0; i < anims.size(); ++i) {
			Item const & a = anims[i];
			if (a.Id.empty() && a.Name.empty()) continue;
			int const loops = (cur.has_value() && a.Number == cur_anim) ? cur_loops : keep_loops;
			int const packed = (loops << 16) | (a.Number & 0xFFFF);
			std::string const aname = Display_Item(a, counts);
			out.push_back({std::to_string(packed), aname, a.Id, cur.has_value() && a.Number == cur_anim});
		}
		if (!s.empty()) Prepend_Missing(out, s);
		return out;
	}
	}
	return out;
}


int Parse_Waypoint_Any(std::string_view raw) noexcept
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return -1;
	if (int const by_letter = Waypoint_Number(s); by_letter >= 0) return by_letter;
	if (auto const n = Parse_Int(s); n && *n >= 0 && *n < WAYPT_COUNT) return *n;
	return -1;
}


std::string Encode_Float_Bits(std::string_view raw)
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return "0";
	if (s.find('.') == std::string_view::npos && s.find('e') == std::string_view::npos && s.find('E') == std::string_view::npos) {
		return std::string(s);
	}
	std::string tmp(s);
	char * endp = nullptr;
	float const f = std::strtof(tmp.c_str(), &endp);
	if (endp == tmp.c_str() || *endp != '\0' || !std::isfinite(f)) return std::string(s);
	return std::to_string(static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(f)));
}


std::string Encode_Cell(std::string_view raw)
{
	std::string_view const s = Trim(raw);
	if (s.empty()) return "0";
	std::size_t const comma = s.find(',');
	if (comma != std::string_view::npos) {
		auto const x = Parse_Int(s.substr(0, comma));
		auto const y = Parse_Int(s.substr(comma + 1));
		if (x && y && *x >= 0 && *x < 1000 && *y >= 0) {
			return std::to_string(*y * 1000 + *x);
		}
	}
	return std::string(s);
}


bool Params_Compatible(Param const & src, Param const & dst) noexcept
{
	if (src.Kind == dst.Kind) {
		if (src.Kind == Value::CHOICE) {
			return src.Choices.data() == dst.Choices.data() && src.Choices.size() == dst.Choices.size();
		}
		return true;
	}
	return (src.Kind == Value::WAYPOINT && dst.Kind == Value::WAYPOINT_LETTER)
		|| (src.Kind == Value::WAYPOINT_LETTER && dst.Kind == Value::WAYPOINT);
}


std::string Shorten_Text(std::string_view text)
{
	std::string clean;
	clean.reserve(text.size());
	bool space = false;
	for (char ch : text) {
		if (ch == '\r' || ch == '\n' || ch == '\t' || ch == ' ') {
			if (!clean.empty()) space = true;
		} else {
			if (space) {
				clean.push_back(' ');
				space = false;
			}
			clean.push_back(ch);
		}
	}
	constexpr std::size_t LIMIT = 60;
	if (clean.size() <= LIMIT) return clean;
	std::size_t cut = LIMIT - 3;
	std::size_t const sp = clean.rfind(' ', cut);
	if (sp != std::string::npos && sp >= LIMIT / 2) cut = sp;
	clean.resize(cut);
	while (!clean.empty() && clean.back() == ' ') clean.pop_back();
	clean += "...";
	return clean;
}


bool Optional_Is_Default(Param const & param, MapLogic::Step const & step)
{
	std::string const val = step.Get(static_cast<std::size_t>(param.Slot));
	std::string_view const s = Trim(val);
	if (param.Kind == Value::TEAM || param.Kind == Value::TRIGGER || param.Kind == Value::TAG) {
		return step.Get(1) == "0" || s.empty() || s == "-1" || Equals_CI(s, "<none>");
	}
	if (s.empty() || s == "0") return true;
	if (param.Kind == Value::CHOICE && param.Slot == 7 && step.Get(1) == "1") return true;
	return false;
}

}


std::string Waypoint_Letters(int number)
{
	if (number < 0 || number >= WAYPT_COUNT) return {};
	std::string out;
	for (int rest = number + 1; rest > 0; rest = (rest - 1) / 26) {
		out.insert(out.begin(), static_cast<char>('A' + (rest - 1) % 26));
	}
	return out;
}


int Waypoint_Number(std::string_view letters)
{
	std::string_view const s = Trim(letters);
	if (s.empty()) return -1;
	int number = 0;
	for (char ch : s) {
		if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
			number = number * 26 + ((ch & 0x1F) - 1) + 1;
			if (number > WAYPT_COUNT) return -1;
		} else {
			return -1;
		}
	}
	return number - 1;
}


Shown Show(MapLogic::Map const & map, Lists const & lists, Value kind, std::span<MapCatalog::Choice const> choices, std::string_view raw)
{
	return Show_Core(map, lists, kind, choices, raw, true, true, false, false, 0, false, false, false);
}


Shown Show(MapLogic::Map const & map, Lists const & lists, Param const & param, MapLogic::Step const & step)
{
	bool const is_script = Is_Script_Param(param);
	bool const is_action = Is_Action_Step(param, step);
	int const code = is_script ? 0 : Parse_Int(step.Get(1)).value_or(0);
	std::string raw = step.Get(static_cast<std::size_t>(param.Slot));
	if (is_action && step.Id() == 105 && param.Slot == 7 && code != 4) raw = "0";
	bool const allow_literal = is_action && step.Id() == 133 && param.Kind == Value::TEXT;
	bool const opt_zero_colour = param.Optional && param.Kind == Value::COLOUR;
	return Show_Core(map, lists, param.Kind, param.Choices, raw, param.AnyHouse, param.AnyHuman, opt_zero_colour,
		allow_literal, code, true, is_script, is_action);
}


std::vector<Choice> Choices(MapLogic::Map const & map, Lists const & lists, Param const & param, MapLogic::Step const & step)
{
	if (Is_Dead_Step(param, step)) return {};
	bool const is_script = Is_Script_Param(param);
	bool const is_action = Is_Action_Step(param, step);
	int const code = is_script ? 0 : Parse_Int(step.Get(1)).value_or(0);
	std::string raw = step.Get(static_cast<std::size_t>(param.Slot));
	if (is_action && step.Id() == 105 && param.Slot == 7 && code != 4) raw = "0";
	return Choices_Core(map, lists, param.Kind, param.Choices, raw, false, param.Optional, param.AnyHouse, param.AnyHuman,
		code, true, is_script, is_action);
}


std::vector<Choice> Choices(MapLogic::Map const & map, Lists const & lists, Field const & field, std::string_view raw)
{
	std::string_view const effective = Trim(raw).empty() && field.Default && field.Default[0] != '\0'
		? std::string_view(field.Default) : raw;
	return Choices_Core(map, lists, field.Kind, field.Choices, effective, true, false, false, false, 0, false, false, false);
}


void Set(Entry const & entry, Param const & param, MapLogic::Step & step, std::string_view raw)
{
	Family const family = Family_Of(entry, param, step);
	std::string_view const s = Trim(raw);

	if (family == Family::SCRIPT) {
		if (step.Slot.size() < 2) step.Slot.resize(2, "0");
		step.Set(0, std::to_string(entry.Id));
		std::string val = param.Kind == Value::CELL ? Encode_Cell(s) : (s.empty() ? std::string("0") : std::string(s));
		step.Set(1, val);
		return;
	}

	if (family == Family::EVENT) {
		std::size_t const need = entry.Code == 4 ? 5 : (entry.Code == 3 ? 4 : 3);
		if (step.Slot.size() < need) step.Slot.resize(need, "0");
		step.Set(0, std::to_string(entry.Id));
		if (param.Kind == Value::TEAM) {
			bool const clear = s.empty() || s == "-1" || (s == "0" && (step.Get(1).empty() || step.Get(1) == "0"));
			if (clear) {
				step.Set(1, "0");
				step.Set(2, "0");
			} else {
				step.Set(1, "1");
				step.Set(2, s);
			}
			return;
		}
		step.Set(1, std::to_string(entry.Code));
		step.Set(static_cast<std::size_t>(param.Slot), s.empty() ? std::string_view("0") : s);
		return;
	}

	// Action: always 8 tokens.
	if (step.Slot.size() < 8) {
		std::size_t const old = step.Slot.size();
		step.Slot.resize(8, "0");
		if (old < 8 && entry.Code != 4) step.Slot[7] = "A";
	}
	step.Set(0, std::to_string(entry.Id));

	bool const mirror_waypoint = entry.Params.size() == 1
		&& (param.Kind == Value::WAYPOINT || param.Kind == Value::WAYPOINT_LETTER);

	switch (param.Kind) {
	case Value::TEAM:
	case Value::TRIGGER:
	case Value::TAG: {
		bool const clear = s.empty() || s == "-1" || Equals_CI(s, "<none>")
			|| (s == "0" && (step.Get(1).empty() || step.Get(1) == "0"));
		if (clear) {
			step.Set(1, "0");
			step.Set(2, "0");
		} else {
			int code = entry.Code;
			if (entry.Id == 105 && step.Get(1) == "1") {
				auto const bubble = Parse_Int(step.Get(7));
				if (!bubble || *bubble == 0) code = 1;
			}
			step.Set(1, std::to_string(code));
			step.Set(2, s);
		}
		return;
	}

	case Value::SPEECH:
	case Value::SOUND:
	case Value::THEME: {
		if (s.empty()) {
			if (step.Get(1) == "0") {
				step.Set(1, "0");
				step.Set(2, "-1");
			} else {
				step.Set(1, std::to_string(entry.Code));
				step.Set(2, "none");
			}
		} else if (Parse_Int(s).has_value()) {
			step.Set(1, "0");
			step.Set(2, s);
		} else {
			step.Set(1, std::to_string(entry.Code));
			step.Set(2, s);
		}
		return;
	}

	case Value::WAYPOINT: {
		int const n = Parse_Waypoint_Any(s);
		step.Set(1, "0");
		if (n >= 0) {
			step.Set(static_cast<std::size_t>(param.Slot), std::to_string(n));
			if (mirror_waypoint) step.Set(7, Waypoint_Letters(n));
		} else if (s.empty()) {
			step.Set(static_cast<std::size_t>(param.Slot), "0");
			if (mirror_waypoint) step.Set(7, "A");
		} else {
			step.Set(static_cast<std::size_t>(param.Slot), s);
		}
		return;
	}

	case Value::WAYPOINT_LETTER: {
		int const n = Parse_Waypoint_Any(s);
		if (mirror_waypoint) step.Set(1, "0");
		if (n >= 0) {
			step.Set(7, Waypoint_Letters(n));
			if (mirror_waypoint) step.Set(2, std::to_string(n));
		} else if (s.empty()) {
			step.Set(7, "A");
			if (mirror_waypoint) step.Set(2, "0");
		} else {
			step.Set(7, s);
		}
		return;
	}

	case Value::FLOAT_BITS:
		step.Set(1, "0");
		step.Set(static_cast<std::size_t>(param.Slot), Encode_Float_Bits(s));
		return;

	case Value::YESNO: {
		auto const b = Parse_Bool(s);
		step.Set(1, "0");
		step.Set(static_cast<std::size_t>(param.Slot), b.has_value() ? (*b ? "1" : "0") : (s.empty() ? "0" : s));
		return;
	}

	case Value::FRAMES:
		step.Set(static_cast<std::size_t>(param.Slot), s.empty() ? std::string_view("0") : s);
		return;

	default:
		if (param.Slot == 7 && entry.Id == 105) {
			std::string_view const val = s.empty() ? std::string_view("0") : s;
			step.Set(7, val);
			if (step.Get(1) == "1" && val != "0") step.Set(1, "4");
			return;
		}
		if (entry.Code == 0) step.Set(1, "0");
		step.Set(static_cast<std::size_t>(param.Slot), s.empty() ? std::string_view("0") : s);
		return;
	}
}


MapLogic::Step Make(Family family, int id, MapLogic::Step const * from)
{
	Entry const * dst = Lookup_Entry(family, id);
	MapLogic::Step out;

	if (family == Family::SCRIPT) {
		out.Slot = {std::to_string(id), "0"};
		if (id == 6) out.Slot[1] = "1";
		else if (id == 34) out.Slot[1] = "2";
		else if (id == 51) out.Slot[1] = std::to_string(1 << 16);
	} else if (family == Family::EVENT) {
		int const code = dst ? dst->Code : 0;
		if (code == 4) out.Slot = {std::to_string(id), "4", "0", "0", "0"};
		else if (code == 3) out.Slot = {std::to_string(id), "3", "0", "0"};
		else out.Slot = {std::to_string(id), "0", "0"};
		if (dst && !dst->Params.empty() && dst->Params[0].AnyHouse) out.Slot[2] = "-1";
	} else {
		out.Slot = {std::to_string(id), "0", "0", "0", "0", "0", "0", "A"};
		if (dst && (dst->Code == 5 || dst->Code == 6 || dst->Code == 7)) {
			out.Slot[1] = std::to_string(dst->Code);
			out.Slot[2] = "none";
		} else if (id == 101) {
			out.Slot[7] = "60";
		} else if (id == 105) {
			out.Slot[7] = "0";
		} else if (id == 48) {
			out.Slot[2] = "2";
		} else if (id == 73) {
			out.Slot[2] = "100";
		} else if (id == 30 || id == 85 || id == 86 || id == 87) {
			out.Slot[2] = "1";
		}
	}

	if (!from || !dst) return out;
	Entry const * src = Lookup_Entry(family, from->Id());
	if (!src) return out;

	std::vector<bool> used(src->Params.size(), false);
	for (Param const & dp : dst->Params) {
		for (std::size_t i = 0; i < src->Params.size(); ++i) {
			if (used[i]) continue;
			Param const & sp = src->Params[i];
			if (!Params_Compatible(sp, dp)) continue;
			used[i] = true;

			std::string const raw = from->Get(static_cast<std::size_t>(sp.Slot));
			if (raw.empty()) break;

			if (family != Family::SCRIPT && (sp.Kind == Value::TEAM || sp.Kind == Value::TRIGGER || sp.Kind == Value::TAG)) {
				if (from->Get(1) == "0" || raw == "-1") break;
			}
			if (sp.Kind == Value::HOUSE) {
				auto const h = Parse_Int(raw);
				if (h && ((*h == -1 && !dp.AnyHouse) || (*h == -4 && !dp.AnyHuman))) break;
			}
			if (sp.Kind == Value::WAYPOINT && dp.Kind == Value::WAYPOINT_LETTER) {
				auto const n = Parse_Int(raw);
				if (n && *n >= 0 && *n < WAYPT_COUNT) Set(*dst, dp, out, Waypoint_Letters(*n));
			} else if (sp.Kind == Value::WAYPOINT_LETTER && dp.Kind == Value::WAYPOINT) {
				int const n = Waypoint_Number(raw);
				if (n >= 0) Set(*dst, dp, out, std::to_string(n));
			} else {
				Set(*dst, dp, out, raw);
			}
			break;
		}
	}
	return out;
}


std::string Line(MapLogic::Map const & map, Lists const & lists, Family family, MapLogic::Step const & step)
{
	int const id = step.Id();
	if (id < 0) return {};
	Entry const * entry = Lookup_Entry(family, id);
	if (!entry) return "Unknown (" + std::to_string(id) + ")";
	if (entry->Params.empty()) return entry->Name;

	// Natural infix order for 3-parameter variable comparisons and operations.
	bool const infix_three = entry->Params.size() == 3 && entry->Params[1].Kind == Value::CHOICE
		&& (entry->Params[0].Kind == Value::GLOBAL || entry->Params[0].Kind == Value::LOCAL);

	std::vector<std::string> parts;
	parts.reserve(entry->Params.size());
	for (Param const & p : entry->Params) {
		if (p.Optional && Optional_Is_Default(p, step)) continue;
		Shown const shown = Show(map, lists, p, step);
		if (shown.Text.empty()) continue;
		parts.push_back(p.Kind == Value::TEXT ? Shorten_Text(shown.Text) : shown.Text);
	}
	if (parts.empty()) return entry->Name;

	std::string out = entry->Name;
	out += ": ";
	char const * sep = (infix_three && parts.size() == 3) ? " " : ", ";
	for (std::size_t i = 0; i < parts.size(); ++i) {
		if (i > 0) out += sep;
		out += parts[i];
	}
	return out;
}

}
