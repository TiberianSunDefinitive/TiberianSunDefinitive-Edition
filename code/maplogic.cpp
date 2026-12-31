// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "maplogic.h"

#include "mapcatalog.h"
#include "waypointname.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <unordered_set>
#include <utility>

namespace MapLogic {

namespace Detail {

struct TokenSpan {
	std::size_t Start = 0;
	std::size_t End = 0;
};

struct ObjectSpec {
	char const * Section;
	int MinFieldsNew;
	int MinFieldsOld;
	int TagSlotNew;
	int TagSlotOld;
};

struct ParsedTrigger {
	Trigger Value;
	std::size_t TokenCount = 0;
};

struct ParsedTag {
	Tag Value;
	std::size_t TokenCount = 0;
};

struct ParsedAITrigger {
	AITrigger Value;
	std::size_t TokenCount = 0;
	std::array<unsigned char, 32> Params{};
};

struct ParsedScriptStep {
	int KeyNum = 0;
	std::string Key;
	Step Value;
};

constexpr std::array<ObjectSpec, 4> OBJECT_SPECS = {{
	{"Units", 6, 5, 7, 6},
	{"Infantry", 6, 5, 8, 7},
	{"Aircraft", 6, 5, 7, 6},
	{"Structures", 6, 5, 6, 5},
}};

bool Is_Trim_Byte(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return u != 0 && u <= 32;
}

char Lower_Ascii(char ch) noexcept
{
	if (ch >= 'A' && ch <= 'Z') return static_cast<char>(ch - 'A' + 'a');
	return ch;
}

bool Equals_CI(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}

std::string To_Lower(std::string_view text)
{
	std::string out(text);
	for (char & ch : out) ch = Lower_Ascii(ch);
	return out;
}

std::string_view Trim_View(std::string_view text) noexcept
{
	std::size_t first = 0;
	while (first < text.size() && Is_Trim_Byte(text[first])) ++first;
	std::size_t last = text.size();
	while (last > first && Is_Trim_Byte(text[last - 1])) --last;
	return text.substr(first, last - first);
}

bool Is_None_Token(std::string_view text) noexcept
{
	std::string_view const t = Trim_View(text);
	return Equals_CI(t, "<none>") || Equals_CI(t, "none");
}

bool Is_Spawn_House_Name(std::string_view name) noexcept
{
	static constexpr char const * const SPAWN[8] = {
		"Spawn1", "Spawn2", "Spawn3", "Spawn4", "Spawn5", "Spawn6", "Spawn7", "Spawn8"
	};
	static constexpr char const * const PLAYER_AT[8] = {
		"<Player @ A>", "<Player @ B>", "<Player @ C>", "<Player @ D>",
		"<Player @ E>", "<Player @ F>", "<Player @ G>", "<Player @ H>"
	};
	for (int i = 0; i < 8; ++i) {
		if (Equals_CI(name, SPAWN[i]) || Equals_CI(name, PLAYER_AT[i])) return true;
	}
	return false;
}

bool Is_Spawn_House_Number(int num) noexcept
{
	return (num >= 50 && num <= 57) || (num >= 4475 && num <= 4482);
}

// Matches strtok(line, ",") and MapRules::Next_Field: skips empty runs between commas.
std::vector<TokenSpan> Split_Strtok(std::string_view line)
{
	std::vector<TokenSpan> spans;
	std::size_t pos = 0;
	while (pos < line.size()) {
		while (pos < line.size() && line[pos] == ',') ++pos;
		if (pos >= line.size()) break;
		std::size_t end = pos;
		while (end < line.size() && line[end] != ',') ++end;
		spans.push_back(TokenSpan{pos, end});
		pos = end;
	}
	return spans;
}

std::string_view Slice(std::string_view line, TokenSpan span) noexcept
{
	return line.substr(span.Start, span.End - span.Start);
}

int Parse_Atoi(std::string_view text) noexcept
{
	std::string buf(text);
	return std::atoi(buf.c_str());
}

bool Parse_Int_Strict(std::string_view text, int & out) noexcept
{
	std::string_view const t = Trim_View(text);
	if (t.empty()) return false;
	std::string buf(t);
	char * endp = nullptr;
	long long const val = std::strtoll(buf.c_str(), &endp, 10);
	if (endp == buf.c_str() || *endp != '\0') return false;
	if (val < INT_MIN || val > INT_MAX) return false;
	out = static_cast<int>(val);
	return true;
}

// Matches INIClass::Get_Int (ini.cpp:1327-1346): $hex, hexh, or atoi decimal.
int Parse_Ini_Int(std::string_view text, int defvalue) noexcept
{
	if (text.empty()) return defvalue;
	std::string buf(text);
	if (buf.front() == '$') {
		char * endp = nullptr;
		unsigned long const u = std::strtoul(buf.c_str() + 1, &endp, 16);
		return endp != buf.c_str() + 1 ? static_cast<int>(u) : defvalue;
	}
	if (Lower_Ascii(buf.back()) == 'h') {
		char * endp = nullptr;
		unsigned long const u = std::strtoul(buf.c_str(), &endp, 16);
		return endp != buf.c_str() && Lower_Ascii(*endp) == 'h' ? static_cast<int>(u) : defvalue;
	}
	return std::atoi(buf.c_str());
}

// Matches EnlistedMemberClass::EnlistedMemberClass (emember.cpp:41): sscanf("%d,%63s").
bool Parse_Member_Line(std::string_view line, Member & out)
{
	std::string buf(line);
	char * endp = nullptr;
	long const qty = std::strtol(buf.c_str(), &endp, 10);
	if (endp == buf.c_str() || *endp != ',') return false;
	char const * p = endp + 1;
	while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) ++p;
	char const * const start = p;
	while (*p != '\0' && !std::isspace(static_cast<unsigned char>(*p)) && (p - start) < 63) ++p;
	if (p == start) return false;
	out.Count = static_cast<int>(qty);
	out.Type.assign(start, static_cast<std::size_t>(p - start));
	return true;
}

// Matches INIClass::Get_Bool (ini.cpp:1790-1812).
bool Parse_Ini_Bool(std::string_view text, bool defvalue) noexcept
{
	if (text.empty()) return defvalue;
	char const c = Lower_Ascii(text.front());
	if (c == 'y' || c == 't' || c == '1') return true;
	if (c == 'n' || c == 'f' || c == '0') return false;
	return defvalue;
}

int Parse_Var_Index(std::string_view key) noexcept
{
	std::string_view const t = Trim_View(key);
	if (t.empty()) return -1;
	long long val = 0;
	for (char ch : t) {
		if (ch < '0' || ch > '9') return -1;
		val = val * 10 + (ch - '0');
		if (val >= MAX_VARIABLES) return -1;
	}
	return static_cast<int>(val);
}

int New_INI_Format(MapText::Document const & text)
{
	auto const v = text.Get("Basic", "NewINIFormat");
	return v.has_value() ? Parse_Ini_Int(*v, 0) : 0;
}

bool Valid_Ini_Key(std::string_view key) noexcept
{
	if (key.empty() || Is_Trim_Byte(key.front()) || Is_Trim_Byte(key.back())) return false;
	for (char ch : key) {
		if (ch == '=' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	if (key.front() == '[' && key.find(']') != std::string_view::npos) return false;
	return true;
}

bool Valid_Ini_Value_Chars(std::string_view val) noexcept
{
	for (char ch : val) {
		if (ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}

bool Valid_Ini_Value(std::string_view val) noexcept
{
	if (val.empty() || Is_Trim_Byte(val.front()) || Is_Trim_Byte(val.back())) return false;
	return Valid_Ini_Value_Chars(val);
}

bool Valid_Section_Name(std::string_view name) noexcept
{
	if (name.empty() || Is_Trim_Byte(name.front()) || Is_Trim_Byte(name.back())) return false;
	for (char ch : name) {
		if (ch == ']' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}

bool Valid_Comma_Token(std::string_view text) noexcept
{
	if (text.empty()) return false;
	for (char ch : text) {
		if (ch == ',' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}

bool Valid_Id(std::string_view id, std::size_t max_len, bool is_section) noexcept
{
	if (id.empty() || id.size() > max_len) return false;
	if (Is_Trim_Byte(id.front()) || Is_Trim_Byte(id.back())) return false;
	if (Is_None_Token(id)) return false;
	if (!Valid_Comma_Token(id)) return false;
	if (is_section) {
		if (!Valid_Section_Name(id)) return false;
	} else {
		if (!Valid_Ini_Key(id)) return false;
	}
	return true;
}

bool Valid_House_Name(std::string_view name) noexcept
{
	if (name.empty() || name.size() > 23) return false;
	if (Is_Trim_Byte(name.front()) || Is_Trim_Byte(name.back())) return false;
	if (Is_None_Token(name) || Equals_CI(name, "<all>") || Is_Spawn_House_Name(name)) return false;
	for (char ch : name) {
		if (ch == ',' || ch == ';' || ch == ']' || ch == '=' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}

bool Would_Be_Header(std::string_view key, std::string_view val) noexcept
{
	if (key.empty() || key.front() != '[') return false;
	return key.find(']') != std::string_view::npos || val.find(']') != std::string_view::npos;
}

bool Valid_NonNeg_Float(std::string_view text) noexcept
{
	if (!Valid_Comma_Token(text)) return false;
	std::string_view const t = Trim_View(text);
	if (t.empty()) return false;
	std::string buf(t);
	char * endp = nullptr;
	double const val = std::strtod(buf.c_str(), &endp);
	if (endp == buf.c_str() || *endp != '\0') return false;
	return std::isfinite(val) && val >= 0.0;
}

std::string Patch_Line_Fields(
	std::string_view old_line,
	std::vector<TokenSpan> const & spans,
	std::vector<std::string> const & want,
	std::vector<bool> const & changed)
{
	bool any = false;
	for (bool c : changed) {
		if (c) {
			any = true;
			break;
		}
	}
	if (!any) return std::string(old_line);

	std::size_t const n = want.size();
	std::size_t const existing = std::min(spans.size(), n);

	std::string out;
	out.reserve(old_line.size() + 32);
	std::size_t cursor = 0;
	for (std::size_t i = 0; i < existing; ++i) {
		if (changed[i]) {
			out.append(old_line, cursor, spans[i].Start - cursor);
			out.append(want[i]);
			cursor = spans[i].End;
		}
	}

	if (spans.size() >= n) {
		out.append(old_line, cursor, old_line.size() - cursor);
		return out;
	}

	// Short line in the file: emit missing fields up to the last changed field.
	out.append(old_line, cursor, old_line.size() - cursor);
	std::size_t last_needed = existing;
	for (std::size_t i = existing; i < n; ++i) {
		if (changed[i]) last_needed = i + 1;
	}
	for (std::size_t i = existing; i < last_needed; ++i) {
		out.push_back(',');
		out.append(want[i]);
	}
	return out;
}

std::string Join_Fields(std::vector<std::string> const & fields)
{
	std::string out;
	for (std::size_t i = 0; i < fields.size(); ++i) {
		if (i > 0) out.push_back(',');
		out.append(fields[i]);
	}
	return out;
}

std::string Replace_Span(std::string_view line, TokenSpan span, std::string_view replacement)
{
	std::string out;
	out.reserve(line.size() - (span.End - span.Start) + replacement.size());
	out.append(line, 0, span.Start);
	out.append(replacement);
	out.append(line, span.End, line.size() - span.End);
	return out;
}

std::optional<std::string> Find_Key_CI(MapText::Document const & text, std::string_view section, std::string_view key)
{
	if (text.Get(section, key).has_value()) return std::string(key);
	for (MapText::Entry const & e : text.Entries(section)) {
		if (Equals_CI(e.Key, key)) return e.Key;
	}
	return std::nullopt;
}

std::optional<std::string> Find_Section_CI(MapText::Document const & text, std::string_view section)
{
	if (text.Has(section)) return std::string(section);
	for (std::string const & s : text.Sections()) {
		if (Equals_CI(s, section)) return s;
	}
	return std::nullopt;
}

// Finds an item id (stored as value) inside a list section like [TeamTypes], [TaskForces], [ScriptTypes], [Houses].
std::optional<std::string> Find_List_Value_CI(MapText::Document const & text, std::string_view section, std::string_view id)
{
	for (MapText::Entry const & e : text.Entries(section)) {
		if (Equals_CI(e.Value, id)) return e.Value;
	}
	return std::nullopt;
}

bool Contains_CI(std::vector<std::string> const & list, std::string_view target) noexcept
{
	for (std::string const & s : list) {
		if (Equals_CI(s, target)) return true;
	}
	return false;
}

bool Is_In_Base(Base const & under, Kind kind, std::string_view id) noexcept
{
	switch (kind) {
	case Kind::HOUSE: return Contains_CI(under.Houses, id);
	case Kind::TEAM: return Contains_CI(under.Teams, id) || Contains_CI(under.TeamsAfterMap, id);
	case Kind::SCRIPT: return Contains_CI(under.Scripts, id);
	case Kind::TASKFORCE: return Contains_CI(under.TaskForces, id);
	case Kind::AI_TRIGGER: return Contains_CI(under.AITriggers, id);
	default: return false;
	}
}

std::vector<std::string> Map_House_Names(MapText::Document const & text, Base const & under)
{
	std::vector<std::string> out;
	std::unordered_set<std::string> seen;
	for (MapText::Entry const & e : text.Entries("Houses")) {
		if (e.Value.empty() || Is_None_Token(e.Value)) continue;
		std::string low = To_Lower(e.Value);
		if (seen.insert(low).second) out.push_back(e.Value);
	}
	for (std::string const & sec : text.Sections()) {
		if (!Contains_CI(under.Houses, sec)) continue;
		std::string low = To_Lower(sec);
		if (seen.insert(low).second) out.push_back(sec);
	}
	return out;
}

std::optional<std::string> Resolve_House_Section(MapText::Document const & text, Base const & under, std::string_view id, bool allow_base_without_section)
{
	if (auto v = Find_List_Value_CI(text, "Houses", id)) {
		if (auto sec = Find_Section_CI(text, *v)) return *sec;
		return *v;
	}
	for (std::string const & b : under.Houses) {
		if (Equals_CI(b, id)) {
			if (auto sec = Find_Section_CI(text, b)) return *sec;
			if (allow_base_without_section) return b;
			return std::nullopt;
		}
	}
	return std::nullopt;
}

std::vector<Step> Parse_Actions_Line(std::string_view line, std::size_t * used_tokens);

std::vector<std::string> Engine_List(MapText::Document const & text, Base const & under, Kind kind)
{
	std::vector<std::string> out;
	std::unordered_set<std::string> seen;
	auto push = [&](std::string_view s) {
		if (s.empty() || Is_None_Token(s)) return;
		std::string low = To_Lower(s);
		if (seen.insert(low).second) out.emplace_back(s);
	};

	switch (kind) {
	case Kind::TRIGGER:
		for (MapText::Entry const & e : text.Entries("Triggers")) push(e.Key);
		break;
	case Kind::TAG:
		// Teams and trigger actions are read before [Tags] and make the tags they name (scenario.cpp:3089-3118,
		// teamtype.cpp:743, taction.cpp:545).
		for (MapText::Entry const & e : text.Entries("TeamTypes")) {
			if (e.Value.empty() || Is_None_Token(e.Value) || !text.Has(e.Value)) continue;
			if (auto tag = text.Get(e.Value, "Tag")) push(*tag);
		}
		for (MapText::Entry const & e : text.Entries("Triggers")) {
			auto const line = text.Get("Actions", e.Key);
			if (!line.has_value()) continue;
			for (Step const & step : Parse_Actions_Line(*line, nullptr)) {
				if (step.Slot.size() >= 3 && step.Slot[2].size() >= 3 && Parse_Atoi(step.Slot[1]) == 3) push(step.Slot[2]);
			}
		}
		for (MapText::Entry const & e : text.Entries("Tags")) push(e.Key);
		break;
	case Kind::TEAM:
		for (std::string const & s : under.Teams) push(s);
		for (MapText::Entry const & e : text.Entries("TeamTypes")) push(e.Value);
		for (std::string const & s : under.TeamsAfterMap) push(s);
		break;
	case Kind::TASKFORCE:
		// TeamTypeClass::Read_All (scenario.cpp:3046) runs before TaskForceClass::Read_All (:3068)
		// and calls Find_Or_Make on each team's TaskForce= (teamtype.cpp:760, abstype.cpp:89).
		for (std::string const & s : under.TaskForces) push(s);
		for (MapText::Entry const & e : text.Entries("TeamTypes")) {
			if (e.Value.empty() || Is_None_Token(e.Value) || !text.Has(e.Value)) continue;
			if (auto tf = text.Get(e.Value, "TaskForce")) push(*tf);
		}
		for (MapText::Entry const & e : text.Entries("TaskForces")) push(e.Value);
		break;
	case Kind::SCRIPT:
		// TeamTypeClass::Read_All (scenario.cpp:3046) runs before ScriptTypeClass::Read_All (:3059)
		// and calls Find_Or_Make on each team's Script= (teamtype.cpp:759, abstype.cpp:89).
		for (std::string const & s : under.Scripts) push(s);
		for (MapText::Entry const & e : text.Entries("TeamTypes")) {
			if (e.Value.empty() || Is_None_Token(e.Value) || !text.Has(e.Value)) continue;
			if (auto sc = text.Get(e.Value, "Script")) push(*sc);
		}
		for (MapText::Entry const & e : text.Entries("ScriptTypes")) push(e.Value);
		break;
	case Kind::AI_TRIGGER:
		for (std::string const & s : under.AITriggers) push(s);
		for (MapText::Entry const & e : text.Entries("AITriggerTypes")) push(e.Key);
		break;
	case Kind::HOUSE:
		// Rule->Addition Do_HouseTypes (rules.cpp:2228-2240), then [Basic] Player (scenario.cpp:5842),
		// then TeamTypeClass::Read_INI House= (teamtype.cpp:716, ccini.cpp:1303-1319).
		for (std::string const & s : under.Houses) push(s);
		for (MapText::Entry const & e : text.Entries("Houses")) push(e.Value);
		if (auto player = text.Get("Basic", "Player"); player.has_value() && !Is_Spawn_House_Name(*player)) {
			push(*player);
		}
		for (MapText::Entry const & e : text.Entries("TeamTypes")) {
			if (e.Value.empty() || Is_None_Token(e.Value) || !text.Has(e.Value)) continue;
			if (auto h = text.Get(e.Value, "House"); h.has_value() && !Is_Spawn_House_Name(*h)) {
				push(*h);
			}
		}
		break;
	default:
		break;
	}
	return out;
}

std::size_t Expected_Event_Slots(int code) noexcept
{
	if (code == 3) return 4;
	if (code == 4) return 5;
	return 3;
}

std::vector<Step> Parse_Events_Line(std::string_view line, std::size_t * used_tokens = nullptr)
{
	std::vector<Step> events;
	std::vector<TokenSpan> const spans = Split_Strtok(line);
	if (spans.empty()) {
		if (used_tokens) *used_tokens = 0;
		return events;
	}

	int const wanted = Parse_Atoi(Slice(line, spans[0]));
	std::size_t idx = 1;
	int count = 0;
	while (count < wanted && idx + 2 < spans.size()) {
		Step s;
		int const code = Parse_Atoi(Slice(line, spans[idx + 1]));
		std::size_t const need = Expected_Event_Slots(code);
		s.Slot.reserve(need);
		for (std::size_t k = 0; k < need; ++k) {
			if (idx < spans.size()) {
				s.Slot.emplace_back(Slice(line, spans[idx]));
				++idx;
			} else {
				s.Slot.emplace_back("0");
			}
		}
		events.push_back(std::move(s));
		++count;
	}
	if (used_tokens) *used_tokens = idx;
	return events;
}

std::vector<Step> Parse_Actions_Line(std::string_view line, std::size_t * used_tokens = nullptr)
{
	std::vector<Step> actions;
	std::vector<TokenSpan> const spans = Split_Strtok(line);
	if (spans.empty()) {
		if (used_tokens) *used_tokens = 0;
		return actions;
	}

	int const wanted = Parse_Atoi(Slice(line, spans[0]));
	std::size_t const available = spans.size() - 1;
	int const actual = std::clamp(wanted, 0, static_cast<int>((available + 7) / 8));
	std::size_t idx = 1;
	for (int i = 0; i < actual; ++i) {
		Step s;
		s.Slot.reserve(8);
		for (std::size_t k = 0; k < 8; ++k) {
			if (idx < spans.size()) {
				s.Slot.emplace_back(Slice(line, spans[idx]));
				++idx;
			} else {
				s.Slot.emplace_back(k == 7 ? "0" : "0");
			}
		}
		actions.push_back(std::move(s));
	}
	if (used_tokens) *used_tokens = idx;
	return actions;
}

ParsedTrigger Parse_Trigger_Line(std::string_view id, std::string_view line)
{
	ParsedTrigger out;
	out.Value.Id.assign(id);
	std::vector<TokenSpan> const spans = Split_Strtok(line);
	out.TokenCount = spans.size();
	if (spans.size() >= 1) {
		std::string_view const h = Trim_View(Slice(line, spans[0]));
		if (!Equals_CI(h, "<none>")) out.Value.House.assign(h);
	}
	if (spans.size() >= 2) {
		std::string_view const l = Trim_View(Slice(line, spans[1]));
		if (!Equals_CI(l, "<none>")) out.Value.Linked.assign(l);
	}
	if (spans.size() >= 3) {
		out.Value.Name.assign(Slice(line, spans[2]));
	}
	// Matches trigtype.cpp:526-531: missing token leaves IsEnabled = false (Disabled = true).
	if (spans.size() >= 4) {
		out.Value.Disabled = (Parse_Atoi(Slice(line, spans[3])) != 0);
	} else {
		out.Value.Disabled = true;
	}
	if (spans.size() >= 5) out.Value.Easy = (Parse_Atoi(Slice(line, spans[4])) != 0);
	if (spans.size() >= 6) out.Value.Medium = (Parse_Atoi(Slice(line, spans[5])) != 0);
	if (spans.size() >= 7) out.Value.Hard = (Parse_Atoi(Slice(line, spans[6])) != 0);
	if (spans.size() >= 8) out.Value.Inherit = (Parse_Atoi(Slice(line, spans[7])) != 0);
	return out;
}

ParsedTag Parse_Tag_Line(std::string_view id, std::string_view line)
{
	ParsedTag out;
	out.Value.Id.assign(id);
	std::vector<TokenSpan> const spans = Split_Strtok(line);
	out.TokenCount = spans.size();
	if (spans.size() >= 1) out.Value.Repeat = Parse_Atoi(Slice(line, spans[0]));
	if (spans.size() >= 2) out.Value.Name.assign(Slice(line, spans[1]));
	if (spans.size() >= 3) {
		std::string_view const tr = Trim_View(Slice(line, spans[2]));
		if (!Equals_CI(tr, "<none>")) out.Value.Trigger.assign(tr);
	}
	return out;
}

void Decode_Params_Hex(std::string_view hex, std::array<unsigned char, 32> & bytes) noexcept
{
	bytes.fill(0);
	std::size_t pos = 0;
	std::size_t i = 0;
	while (pos < hex.size() && i < bytes.size()) {
		while (pos < hex.size() && std::isspace(static_cast<unsigned char>(hex[pos]))) ++pos;
		if (pos >= hex.size()) break;
		char nptr[3] = {hex[pos++], '\0', '\0'};
		if (pos < hex.size()) nptr[1] = hex[pos++];
		bytes[i++] = static_cast<unsigned char>(std::strtol(nptr, nullptr, 16));
	}
}

std::int32_t Read_LE32(std::array<unsigned char, 32> const & bytes, std::size_t offset) noexcept
{
	std::uint32_t const u =
		static_cast<std::uint32_t>(bytes[offset]) |
		(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
		(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
		(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
	return static_cast<std::int32_t>(u);
}

void Write_LE32(std::array<unsigned char, 32> & bytes, std::size_t offset, std::int32_t value) noexcept
{
	std::uint32_t const u = static_cast<std::uint32_t>(value);
	bytes[offset] = static_cast<unsigned char>(u & 0xFFu);
	bytes[offset + 1] = static_cast<unsigned char>((u >> 8) & 0xFFu);
	bytes[offset + 2] = static_cast<unsigned char>((u >> 16) & 0xFFu);
	bytes[offset + 3] = static_cast<unsigned char>((u >> 24) & 0xFFu);
}

std::string Encode_Params_Hex(std::array<unsigned char, 32> const & bytes)
{
	static constexpr char HEX[] = "0123456789abcdef";
	std::string out;
	out.reserve(64);
	for (unsigned char b : bytes) {
		out.push_back(HEX[(b >> 4) & 0xFu]);
		out.push_back(HEX[b & 0xFu]);
	}
	return out;
}

ParsedAITrigger Parse_AITrigger_Line(std::string_view id, std::string_view line)
{
	ParsedAITrigger out;
	AITrigger & a = out.Value;
	a.Id.assign(id);
	a.Weight = "1";
	a.Lowest = "1";
	a.Highest = "1";
	a.Skirmish = false;
	a.BaseDefense = false;
	a.Easy = true;
	a.Medium = true;
	a.Hard = true;
	a.Spare = "0";

	std::vector<TokenSpan> const spans = Split_Strtok(line);
	out.TokenCount = spans.size();
	if (spans.size() >= 1) a.Name.assign(Slice(line, spans[0]));
	if (spans.size() >= 2) {
		std::string_view const t = Trim_View(Slice(line, spans[1]));
		if (!Equals_CI(t, "<none>")) a.Team.assign(t);
	}
	if (spans.size() >= 3) {
		a.House.assign(Trim_View(Slice(line, spans[2])));
	}
	if (spans.size() >= 4) a.TechLevel = Parse_Atoi(Slice(line, spans[3]));
	if (spans.size() >= 5) a.Condition = Parse_Atoi(Slice(line, spans[4]));
	if (spans.size() >= 6) {
		std::string_view const obj = Trim_View(Slice(line, spans[5]));
		if (!Equals_CI(obj, "<none>")) a.Object.assign(obj);
	}
	if (spans.size() >= 7) {
		Decode_Params_Hex(Slice(line, spans[6]), out.Params);
		a.Number = Read_LE32(out.Params, 0);
		a.Compare = Read_LE32(out.Params, 4);
	}
	if (spans.size() >= 8) a.Weight.assign(Slice(line, spans[7]));
	if (spans.size() >= 9) a.Lowest.assign(Slice(line, spans[8]));
	if (spans.size() >= 10) a.Highest.assign(Slice(line, spans[9]));
	if (spans.size() >= 11) a.Skirmish = (Parse_Atoi(Slice(line, spans[10])) != 0);
	if (spans.size() >= 12) a.Spare.assign(Slice(line, spans[11]));
	if (spans.size() >= 13) a.Side = Parse_Atoi(Slice(line, spans[12]));
	if (spans.size() >= 14) a.BaseDefense = (Parse_Atoi(Slice(line, spans[13])) != 0);
	if (spans.size() >= 15) {
		std::string_view const t2 = Trim_View(Slice(line, spans[14]));
		if (!Equals_CI(t2, "<none>")) a.SecondTeam.assign(t2);
	}
	if (spans.size() >= 16) a.Easy = (Parse_Atoi(Slice(line, spans[15])) != 0);
	if (spans.size() >= 17) a.Medium = (Parse_Atoi(Slice(line, spans[16])) != 0);
	if (spans.size() >= 18) a.Hard = (Parse_Atoi(Slice(line, spans[17])) != 0);
	return out;
}

std::optional<Variable> Parse_Variable_Entry(std::string_view key, std::string_view raw)
{
	int const index = Parse_Var_Index(key);
	if (index < 0) return std::nullopt;

	std::string_view name_part = raw;
	std::string_view init_part;
	bool has_comma = false;
	std::size_t const comma = raw.find(',');
	if (comma != std::string_view::npos) {
		name_part = raw.substr(0, comma);
		init_part = Trim_View(raw.substr(comma + 1));
		has_comma = true;
	}

	name_part = Trim_View(name_part);
	if (name_part.empty() || name_part.size() >= 40) return std::nullopt;

	Variable var;
	var.Index = index;
	var.Name.assign(name_part);
	var.Initial = 0;

	if (has_comma && !init_part.empty()) {
		std::string tmp(init_part);
		char * endp = nullptr;
		long long const parsed = std::strtoll(tmp.c_str(), &endp, 10);
		if (endp != tmp.c_str()) {
			while (*endp != '\0' && std::isspace(static_cast<unsigned char>(*endp))) ++endp;
			if (*endp == '\0') {
				if (parsed < INT_MIN) var.Initial = INT_MIN;
				else if (parsed > INT_MAX) var.Initial = INT_MAX;
				else var.Initial = static_cast<int>(parsed);
			}
		}
	}
	return var;
}

// Reads script steps in compacted 0..49 order matching ScriptTypeClass::Read_INI (script.cpp:257-272).
std::vector<ParsedScriptStep> Parse_Script_Steps(MapText::Document const & text, std::string_view script_id)
{
	std::vector<ParsedScriptStep> steps;
	for (MapText::Entry const & e : text.Entries(script_id)) {
		// ScriptTypeClass::Read_INI looks up sprintf("%d", 0..49) (exact decimal, no leading zeros).
		if (e.Key.empty() || (e.Key.size() > 1 && e.Key[0] == '0')) continue;
		int key_num = 0;
		bool all_digits = true;
		for (char ch : e.Key) {
			if (ch < '0' || ch > '9') {
				all_digits = false;
				break;
			}
			key_num = key_num * 10 + (ch - '0');
			if (key_num >= MAX_STEPS) {
				all_digits = false;
				break;
			}
		}
		if (!all_digits) continue;

		Step st;
		std::size_t const comma = e.Value.find(',');
		if (comma != std::string::npos) {
			st.Slot.push_back(e.Value.substr(0, comma));
			st.Slot.push_back(e.Value.substr(comma + 1));
		} else {
			int tm = -1;
			std::string buf(e.Value);
			char * endp = nullptr;
			long const parsed = std::strtol(buf.c_str(), &endp, 10);
			if (endp != buf.c_str()) tm = static_cast<int>(parsed);
			st.Slot.push_back(std::to_string(tm));
			st.Slot.push_back("0");
		}
		steps.push_back(ParsedScriptStep{key_num, e.Key, std::move(st)});
	}
	std::sort(steps.begin(), steps.end(), [](ParsedScriptStep const & a, ParsedScriptStep const & b) {
		return a.KeyNum < b.KeyNum;
	});
	return steps;
}

std::string Patch_Events_Or_Actions_Line(
	std::optional<std::string> const & old_line,
	std::vector<Step> const & old_steps,
	std::size_t old_used_tokens,
	std::vector<Step> const & new_steps)
{
	if (old_line.has_value() && old_steps == new_steps) return *old_line;

	if (old_line.has_value() && old_steps.size() == new_steps.size()) {
		bool same_shape = true;
		for (std::size_t i = 0; i < old_steps.size(); ++i) {
			if (old_steps[i].Slot.size() != new_steps[i].Slot.size()) {
				same_shape = false;
				break;
			}
		}
		if (same_shape) {
			std::vector<TokenSpan> const spans = Split_Strtok(*old_line);
			std::vector<std::string> want;
			std::vector<bool> changed;
			want.reserve(old_used_tokens);
			changed.reserve(old_used_tokens);
			want.emplace_back(spans.empty() ? std::to_string(new_steps.size()) : std::string(Slice(*old_line, spans[0])));
			changed.push_back(false);
			for (std::size_t i = 0; i < new_steps.size(); ++i) {
				for (std::size_t k = 0; k < new_steps[i].Slot.size(); ++k) {
					bool const diff = new_steps[i].Slot[k] != old_steps[i].Slot[k];
					want.push_back(new_steps[i].Slot[k]);
					changed.push_back(diff);
				}
			}
			return Patch_Line_Fields(*old_line, spans, want, changed);
		}
	}

	std::string out = std::to_string(new_steps.size());
	for (Step const & s : new_steps) {
		for (std::string const & tok : s.Slot) {
			out.push_back(',');
			out.append(tok);
		}
	}
	if (old_line.has_value()) {
		std::vector<TokenSpan> const spans = Split_Strtok(*old_line);
		if (old_used_tokens > 0 && old_used_tokens < spans.size()) {
			out.append(*old_line, spans[old_used_tokens - 1].End, old_line->size() - spans[old_used_tokens - 1].End);
		}
	}
	return out;
}

bool Is_Hex8(std::string_view s) noexcept
{
	if (s.size() != 8) return false;
	for (char ch : s) {
		bool const ok = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
		if (!ok) return false;
	}
	return true;
}

std::string Next_Free_Id(MapText::Document const & text, Base const & under)
{
	std::unordered_set<std::string> used;
	auto add = [&](std::string_view s) {
		if (Is_Hex8(s)) used.insert(To_Lower(s));
	};

	for (std::string const & sec : text.Sections()) {
		add(sec);
		for (MapText::Entry const & e : text.Entries(sec)) {
			add(e.Key);
		}
	}
	for (char const * list_sec : {"TeamTypes", "TaskForces", "ScriptTypes", "Houses", "CellTags"}) {
		for (MapText::Entry const & e : text.Entries(list_sec)) add(e.Value);
	}
	for (std::string const & s : under.Houses) add(s);
	for (std::string const & s : under.Teams) add(s);
	for (std::string const & s : under.TeamsAfterMap) add(s);
	for (std::string const & s : under.Scripts) add(s);
	for (std::string const & s : under.TaskForces) add(s);
	for (std::string const & s : under.AITriggers) add(s);

	char buf[16];
	for (std::uint32_t n = 0; n < 0x01000000u; ++n) {
		std::snprintf(buf, sizeof(buf), "%08X", 0x01000000u + n);
		if (used.find(To_Lower(buf)) == used.end()) return std::string(buf);
	}
	return {};
}

std::string Next_Free_List_Key(MapText::Document const & text, std::string_view section)
{
	std::unordered_set<std::string> keys;
	for (MapText::Entry const & e : text.Entries(section)) keys.insert(e.Key);
	for (int n = 0; ; ++n) {
		std::string k = std::to_string(n);
		if (keys.find(k) == keys.end()) return k;
	}
}

std::string Default_House(MapText::Document const & text, Base const & under)
{
	if (auto player = text.Get("Basic", "Player"); player.has_value() && !player->empty() && !Is_None_Token(*player)) {
		return *player;
	}
	for (MapText::Entry const & e : text.Entries("Houses")) {
		if (!e.Value.empty() && !Is_None_Token(e.Value)) return e.Value;
	}
	for (std::string const & h : under.Houses) {
		if (!h.empty() && !Is_None_Token(h)) return h;
	}
	return "<none>";
}

bool Validate_Field_Value(MapCatalog::Field const & field, std::string_view value)
{
	using MapCatalog::Value;
	switch (field.Kind) {
	case Value::NUMBER:
	case Value::HOUSE: {
		int v = 0;
		if (!Parse_Int_Strict(value, v)) return false;
		if ((field.Lowest != 0 || field.Highest != 0) && (v < field.Lowest || v > field.Highest)) return false;
		return true;
	}
	case Value::CHOICE: {
		int v = 0;
		if (!Parse_Int_Strict(value, v)) return false;
		if (!field.Choices.empty()) {
			for (MapCatalog::Choice const & c : field.Choices) {
				if (c.Number == v) return true;
			}
			return false;
		}
		return true;
	}
	case Value::YESNO: {
		return Equals_CI(value, "yes") || Equals_CI(value, "no")
			|| Equals_CI(value, "true") || Equals_CI(value, "false")
			|| value == "1" || value == "0";
	}
	case Value::WAYPOINT_LETTER:
		return value.size() < 64 && WaypointName::To_Number(std::string(value).c_str()) >= 0;
	case Value::TASKFORCE:
	case Value::SCRIPT:
		return Valid_Id(value, 23, true);
	case Value::TAG:
		return Valid_Id(value, 24, false);
	case Value::HOUSE_NAME:
		return value.size() <= 24 && Valid_Comma_Token(value) && !Is_None_Token(value);
	default:
		return true;
	}
}

// Implemented in maprefs.cpp.
void Remap_Numbers(
	MapText::Document & text,
	Base const & under,
	Kind kind,
	std::vector<std::string> const & old_list,
	std::vector<std::string> const & new_list);

} // namespace Detail

using namespace Detail;

// --- Step ---

int Step::Id() const
{
	if (Slot.empty()) return -1;
	int val = -1;
	return Parse_Int_Strict(Slot[0], val) ? val : -1;
}

std::string Step::Get(size_t slot) const
{
	return slot < Slot.size() ? Slot[slot] : std::string{};
}

void Step::Set(size_t slot, std::string_view value)
{
	if (Slot.size() <= slot) Slot.resize(slot + 1);
	Slot[slot].assign(value);
}

// --- Map: List / Has / Number ---

std::vector<Row> Map::List(Kind kind) const
{
	std::vector<Row> rows;
	switch (kind) {
	case Kind::TRIGGER: {
		auto const entries = Text.Entries("Triggers");
		rows.reserve(entries.size());
		for (MapText::Entry const & e : entries) {
			ParsedTrigger const pt = Parse_Trigger_Line(e.Key, e.Value);
			rows.push_back(Row{pt.Value.Id, pt.Value.Name, pt.Value.House, pt.Value.Disabled});
		}
		break;
	}
	case Kind::TAG: {
		auto const entries = Text.Entries("Tags");
		rows.reserve(entries.size());
		for (MapText::Entry const & e : entries) {
			ParsedTag const pt = Parse_Tag_Line(e.Key, e.Value);
			rows.push_back(Row{pt.Value.Id, pt.Value.Name, {}, false});
		}
		break;
	}
	case Kind::TEAM: {
		std::unordered_set<std::string> seen;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || Is_None_Token(e.Value)) continue;
			if (!seen.insert(To_Lower(e.Value)).second) continue;
			std::string name = Text.Get(e.Value, "Name").value_or(e.Value);
			std::string house = Text.Get(e.Value, "House").value_or(std::string{});
			rows.push_back(Row{e.Value, std::move(name), std::move(house), false});
		}
		break;
	}
	case Kind::TASKFORCE: {
		std::unordered_set<std::string> seen;
		for (MapText::Entry const & e : Text.Entries("TaskForces")) {
			if (e.Value.empty() || Is_None_Token(e.Value)) continue;
			if (!seen.insert(To_Lower(e.Value)).second) continue;
			std::string name = Text.Get(e.Value, "Name").value_or(e.Value);
			rows.push_back(Row{e.Value, std::move(name), {}, false});
		}
		break;
	}
	case Kind::SCRIPT: {
		std::unordered_set<std::string> seen;
		for (MapText::Entry const & e : Text.Entries("ScriptTypes")) {
			if (e.Value.empty() || Is_None_Token(e.Value)) continue;
			if (!seen.insert(To_Lower(e.Value)).second) continue;
			std::string name = Text.Get(e.Value, "Name").value_or(e.Value);
			rows.push_back(Row{e.Value, std::move(name), {}, false});
		}
		break;
	}
	case Kind::AI_TRIGGER: {
		auto const entries = Text.Entries("AITriggerTypes");
		rows.reserve(entries.size());
		// Pre-index [AITriggerTypesEnable] once so listing stays O(N).
		std::unordered_set<std::string> en_true, en_false;
		for (MapText::Entry const & en : Text.Entries("AITriggerTypesEnable")) {
			std::string low = To_Lower(en.Key);
			if (Parse_Ini_Bool(en.Value, false)) {
				en_true.insert(low);
				en_false.erase(low);
			} else {
				en_false.insert(low);
				en_true.erase(low);
			}
		}
		for (MapText::Entry const & e : entries) {
			ParsedAITrigger const pa = Parse_AITrigger_Line(e.Key, e.Value);
			std::string const low = To_Lower(e.Key);
			bool enabled = false;
			if (en_true.find(low) != en_true.end()) enabled = true;
			else if (en_false.find(low) != en_false.end()) enabled = false;
			else enabled = Contains_CI(Under.AITriggers, e.Key);
			rows.push_back(Row{pa.Value.Id, pa.Value.Name, pa.Value.House, !enabled});
		}
		break;
	}
	case Kind::VARIABLE: {
		std::array<int, MAX_VARIABLES> pos;
		pos.fill(-1);
		for (MapText::Entry const & e : Text.Entries("VariableNames")) {
			auto v = Parse_Variable_Entry(e.Key, e.Value);
			if (!v.has_value()) continue;
			if (pos[v->Index] >= 0) {
				rows[static_cast<std::size_t>(pos[v->Index])].Name = std::move(v->Name);
			} else {
				pos[v->Index] = static_cast<int>(rows.size());
				rows.push_back(Row{std::to_string(v->Index), std::move(v->Name), {}, false});
			}
		}
		break;
	}
	case Kind::HOUSE: {
		for (std::string const & h : Map_House_Names(Text, Under)) {
			rows.push_back(Row{h, h, {}, false});
		}
		break;
	}
	case Kind::WAYPOINT: {
		for (Waypoint const & w : Waypoints()) {
			rows.push_back(Row{std::to_string(w.Number), WaypointName::From_Number(w.Number), {}, false});
		}
		break;
	}
	}
	return rows;
}

bool Map::Has(Kind kind, std::string_view id) const
{
	if (id.empty()) return false;
	switch (kind) {
	case Kind::TRIGGER: return Find_Key_CI(Text, "Triggers", id).has_value();
	case Kind::TAG: return Find_Key_CI(Text, "Tags", id).has_value();
	case Kind::TEAM: return Find_List_Value_CI(Text, "TeamTypes", id).has_value();
	case Kind::TASKFORCE: return Find_List_Value_CI(Text, "TaskForces", id).has_value();
	case Kind::SCRIPT: return Find_List_Value_CI(Text, "ScriptTypes", id).has_value();
	case Kind::AI_TRIGGER: return Find_Key_CI(Text, "AITriggerTypes", id).has_value();
	case Kind::VARIABLE: {
		int const idx = Parse_Var_Index(id);
		return idx >= 0 && Get_Variable(idx).has_value();
	}
	case Kind::HOUSE:
		return Resolve_House_Section(Text, Under, id, false).has_value();
	case Kind::WAYPOINT: {
		std::string buf(id);
		int const num = WaypointName::Entry_Number(buf.c_str());
		return num >= 0 && Get_Waypoint(num).has_value();
	}
	}
	return false;
}

int Map::Number(Kind kind, std::string_view id) const
{
	if (id.empty()) return -1;
	if (kind == Kind::VARIABLE) {
		int const idx = Parse_Var_Index(id);
		return (idx >= 0 && Get_Variable(idx).has_value()) ? idx : -1;
	}
	if (kind == Kind::WAYPOINT) {
		std::string buf(id);
		int const num = WaypointName::Entry_Number(buf.c_str());
		return (num >= 0 && Get_Waypoint(num).has_value()) ? num : -1;
	}
	std::vector<std::string> const list = Engine_List(Text, Under, kind);
	for (std::size_t i = 0; i < list.size(); ++i) {
		if (Equals_CI(list[i], id)) return static_cast<int>(i);
	}
	return -1;
}

std::vector<std::string> Map::Numbered(Kind kind) const
{
	return Engine_List(Text, Under, kind);
}

std::string Map::By_Number(Kind kind, int number) const
{
	if (number < 0) return {};
	if (kind == Kind::VARIABLE) {
		return Get_Variable(number).has_value() ? std::to_string(number) : std::string{};
	}
	if (kind == Kind::WAYPOINT) {
		return Get_Waypoint(number).has_value() ? std::to_string(number) : std::string{};
	}
	std::vector<std::string> const list = Engine_List(Text, Under, kind);
	if (static_cast<std::size_t>(number) >= list.size()) return {};
	return list[static_cast<std::size_t>(number)];
}

// --- Map: Get_* / Tags_Of ---

std::optional<Trigger> Map::Get_Trigger(std::string_view id) const
{
	auto canon = Find_Key_CI(Text, "Triggers", id);
	if (!canon.has_value()) return std::nullopt;
	auto line = Text.Get("Triggers", *canon);
	if (!line.has_value()) return std::nullopt;

	Trigger t = Parse_Trigger_Line(*canon, *line).Value;
	if (auto ev = Text.Get("Events", *canon)) {
		t.Events = Parse_Events_Line(*ev);
	}
	if (auto act = Text.Get("Actions", *canon)) {
		t.Actions = Parse_Actions_Line(*act);
	}
	return t;
}

std::optional<Tag> Map::Get_Tag(std::string_view id) const
{
	auto canon = Find_Key_CI(Text, "Tags", id);
	if (!canon.has_value()) return std::nullopt;
	auto line = Text.Get("Tags", *canon);
	if (!line.has_value()) return std::nullopt;
	return Parse_Tag_Line(*canon, *line).Value;
}

std::vector<Tag> Map::Tags_Of(std::string_view trigger) const
{
	std::vector<Tag> out;
	if (trigger.empty()) return out;
	for (MapText::Entry const & e : Text.Entries("Tags")) {
		Tag t = Parse_Tag_Line(e.Key, e.Value).Value;
		if (!t.Trigger.empty() && Equals_CI(t.Trigger, trigger)) {
			out.push_back(std::move(t));
		}
	}
	return out;
}

std::optional<TaskForce> Map::Get_TaskForce(std::string_view id) const
{
	auto canon = Find_List_Value_CI(Text, "TaskForces", id);
	if (!canon.has_value()) return std::nullopt;

	TaskForce tf;
	tf.Id = *canon;
	tf.Name = Text.Get(*canon, "Name").value_or(*canon);
	if (auto g = Text.Get(*canon, "Group")) tf.Group = Parse_Ini_Int(*g, -1);

	for (int i = 0; i < MAX_MEMBERS; ++i) {
		auto v = Text.Get(*canon, std::to_string(i));
		if (!v.has_value()) continue;
		Member m;
		if (Parse_Member_Line(*v, m)) tf.Members.push_back(std::move(m));
	}
	return tf;
}

std::optional<Script> Map::Get_Script(std::string_view id) const
{
	auto canon = Find_List_Value_CI(Text, "ScriptTypes", id);
	if (!canon.has_value()) return std::nullopt;

	Script sc;
	sc.Id = *canon;
	sc.Name = Text.Get(*canon, "Name").value_or(*canon);
	for (ParsedScriptStep & ps : Parse_Script_Steps(Text, *canon)) {
		sc.Steps.push_back(std::move(ps.Value));
	}
	return sc;
}

std::optional<AITrigger> Map::Get_AITrigger(std::string_view id) const
{
	auto canon = Find_Key_CI(Text, "AITriggerTypes", id);
	if (!canon.has_value()) return std::nullopt;
	auto line = Text.Get("AITriggerTypes", *canon);
	if (!line.has_value()) return std::nullopt;

	AITrigger a = Parse_AITrigger_Line(*canon, *line).Value;
	if (auto en_key = Find_Key_CI(Text, "AITriggerTypesEnable", *canon)) {
		auto en_val = Text.Get("AITriggerTypesEnable", *en_key);
		a.Enabled = en_val.has_value() ? Parse_Ini_Bool(*en_val, false) : false;
	} else {
		a.Enabled = Contains_CI(Under.AITriggers, *canon);
	}
	return a;
}

std::optional<Variable> Map::Get_Variable(int index) const
{
	if (index < 0 || index >= MAX_VARIABLES) return std::nullopt;
	std::optional<Variable> found;
	for (MapText::Entry const & e : Text.Entries("VariableNames")) {
		auto v = Parse_Variable_Entry(e.Key, e.Value);
		if (v.has_value() && v->Index == index) found = std::move(v);
	}
	return found;
}

// --- Map: Put ---

bool Map::Put(Trigger const & item)
{
	if (!Valid_Id(item.Id, 24, false)) return false;
	if (item.Name.empty() || item.Name.size() > MAX_NAME || !Valid_Comma_Token(item.Name)) return false;
	if (item.Events.size() > MAX_TRIGGER_EVENTS) return false;

	std::string const house_norm = Is_None_Token(item.House) ? std::string{} : std::string(item.House);
	if (!house_norm.empty()) {
		if (house_norm.size() > 24 || Is_Trim_Byte(house_norm.front()) || Is_Trim_Byte(house_norm.back()) || !Valid_Comma_Token(house_norm)) {
			return false;
		}
	}

	std::string const linked_norm = Is_None_Token(item.Linked) ? std::string{} : std::string(item.Linked);
	if (!linked_norm.empty()) {
		if (linked_norm.size() > 24 || Is_Trim_Byte(linked_norm.front()) || Is_Trim_Byte(linked_norm.back()) || !Valid_Comma_Token(linked_norm)) {
			return false;
		}
		if (Equals_CI(linked_norm, item.Id)) return false;
		// Refuse any cycle in LinkedTo (trigtype.cpp:631-636 drops cycles on load).
		std::string cur = linked_norm;
		std::size_t const max_hops = Text.Entries("Triggers").size() + 1;
		for (std::size_t hop = 0; hop < max_hops && !cur.empty(); ++hop) {
			if (Equals_CI(cur, item.Id)) return false;
			auto next_key = Find_Key_CI(Text, "Triggers", cur);
			if (!next_key.has_value()) break;
			auto next_line = Text.Get("Triggers", *next_key);
			if (!next_line.has_value()) break;
			cur = Parse_Trigger_Line(*next_key, *next_line).Value.Linked;
		}
	}

	for (Step const & ev : item.Events) {
		int eid = 0, code = 0;
		if (ev.Slot.size() < 3 || !Parse_Int_Strict(ev.Slot[0], eid) || !Parse_Int_Strict(ev.Slot[1], code)) return false;
		if (ev.Slot.size() != Expected_Event_Slots(code)) return false;
		for (std::string const & tok : ev.Slot) {
			if (!Valid_Comma_Token(tok)) return false;
		}
	}
	if (!item.Events.empty() && Is_Trim_Byte(item.Events.back().Slot.back().back())) return false;
	for (Step const & act : item.Actions) {
		int aid = 0, code = 0;
		if (act.Slot.size() != 8 || !Parse_Int_Strict(act.Slot[0], aid) || !Parse_Int_Strict(act.Slot[1], code)) return false;
		for (std::string const & tok : act.Slot) {
			if (!Valid_Comma_Token(tok)) return false;
		}
	}
	if (!item.Actions.empty() && Is_Trim_Byte(item.Actions.back().Slot.back().back())) return false;

	auto const canon = Find_Key_CI(Text, "Triggers", item.Id);
	std::string const key = canon.value_or(item.Id);
	auto const old_trig_line = Text.Get("Triggers", key);

	std::string new_trig_line;
	std::vector<std::string> const want = {
		house_norm.empty() ? std::string("<none>") : house_norm,
		linked_norm.empty() ? std::string("<none>") : linked_norm,
		item.Name,
		item.Disabled ? "1" : "0",
		item.Easy ? "1" : "0",
		item.Medium ? "1" : "0",
		item.Hard ? "1" : "0",
		item.Inherit ? "1" : "0"
	};

	if (old_trig_line.has_value()) {
		ParsedTrigger const old = Parse_Trigger_Line(key, *old_trig_line);
		std::vector<TokenSpan> const spans = Split_Strtok(*old_trig_line);
		std::vector<bool> const changed = {
			old.Value.House != house_norm,
			old.Value.Linked != linked_norm,
			old.Value.Name != item.Name,
			old.Value.Disabled != item.Disabled,
			old.Value.Easy != item.Easy,
			old.Value.Medium != item.Medium,
			old.Value.Hard != item.Hard,
			old.Value.Inherit != item.Inherit
		};
		new_trig_line = Patch_Line_Fields(*old_trig_line, spans, want, changed);
	} else {
		new_trig_line = Join_Fields(want);
	}

	if (Would_Be_Header(key, new_trig_line)) return false;

	auto const old_ev_line = Text.Get("Events", key);
	std::size_t old_ev_used = 0;
	std::vector<Step> const old_evs = old_ev_line.has_value() ? Parse_Events_Line(*old_ev_line, &old_ev_used) : std::vector<Step>{};
	bool const write_ev = old_ev_line.has_value() ? (old_evs != item.Events) : !item.Events.empty();
	std::string const new_ev_line = write_ev ? Patch_Events_Or_Actions_Line(old_ev_line, old_evs, old_ev_used, item.Events) : std::string{};
	if (write_ev && Would_Be_Header(key, new_ev_line)) return false;

	auto const old_act_line = Text.Get("Actions", key);
	std::size_t old_act_used = 0;
	std::vector<Step> const old_acts = old_act_line.has_value() ? Parse_Actions_Line(*old_act_line, &old_act_used) : std::vector<Step>{};
	bool const write_act = old_act_line.has_value() ? (old_acts != item.Actions) : !item.Actions.empty();
	std::string const new_act_line = write_act ? Patch_Events_Or_Actions_Line(old_act_line, old_acts, old_act_used, item.Actions) : std::string{};
	if (write_act && Would_Be_Header(key, new_act_line)) return false;

	if (!old_trig_line.has_value() || new_trig_line != *old_trig_line) {
		Text.Set("Triggers", key, new_trig_line);
	}
	if (write_ev) Text.Set("Events", key, new_ev_line);
	if (write_act) Text.Set("Actions", key, new_act_line);
	return true;
}

bool Map::Put(Tag const & item)
{
	if (!Valid_Id(item.Id, 24, false)) return false;
	if (item.Repeat < 0 || item.Repeat > 2) return false;
	if (item.Name.empty() || item.Name.size() > MAX_NAME || !Valid_Comma_Token(item.Name)) return false;

	std::string const trig_norm = Is_None_Token(item.Trigger) ? std::string{} : std::string(item.Trigger);
	if (!trig_norm.empty()) {
		if (trig_norm.size() > 24 || Is_Trim_Byte(trig_norm.front()) || Is_Trim_Byte(trig_norm.back()) || !Valid_Comma_Token(trig_norm)) {
			return false;
		}
	}

	auto const canon = Find_Key_CI(Text, "Tags", item.Id);
	std::string const key = canon.value_or(item.Id);
	auto const old_line = Text.Get("Tags", key);

	std::vector<std::string> const want = {
		std::to_string(item.Repeat),
		item.Name,
		trig_norm.empty() ? std::string("<none>") : trig_norm
	};

	std::string new_line;
	if (old_line.has_value()) {
		ParsedTag const old = Parse_Tag_Line(key, *old_line);
		std::vector<TokenSpan> const spans = Split_Strtok(*old_line);
		std::vector<bool> const changed = {
			old.Value.Repeat != item.Repeat,
			old.Value.Name != item.Name,
			old.Value.Trigger != trig_norm
		};
		new_line = Patch_Line_Fields(*old_line, spans, want, changed);
	} else {
		new_line = Join_Fields(want);
	}

	// TagTypeClass::Read_INI reads into char buffer[128] (tagtype.cpp:216).
	if (new_line.size() >= 128 || Would_Be_Header(key, new_line)) return false;
	if (!old_line.has_value() || new_line != *old_line) {
		Text.Set("Tags", key, new_line);
	}
	return true;
}

bool Map::Put(TaskForce const & item)
{
	if (!Valid_Id(item.Id, 23, true)) return false;
	if (item.Name.empty() || item.Name.size() > MAX_NAME || !Valid_Ini_Value(item.Name)) return false;
	if (item.Members.size() > MAX_MEMBERS) return false;

	for (Member const & m : item.Members) {
		if (m.Count <= 0 || m.Type.empty() || m.Type.size() > 63) return false;
		for (char ch : m.Type) {
			if (Is_Trim_Byte(ch) || ch == ',' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
		}
		std::string const line = std::to_string(m.Count) + "," + m.Type;
		if (line.size() >= 128) return false;
	}

	auto const canon = Find_List_Value_CI(Text, "TaskForces", item.Id);
	if (!canon.has_value() && Find_Section_CI(Text, item.Id).has_value()) return false;
	std::string const id = canon.value_or(item.Id);

	if (!canon.has_value()) {
		Text.Set("TaskForces", Next_Free_List_Key(Text, "TaskForces"), id);
	}

	auto const old_name = Text.Get(id, "Name");
	if (old_name.has_value()) {
		if (*old_name != item.Name) Text.Set(id, "Name", item.Name);
	} else if (item.Name != id || !canon.has_value()) {
		Text.Set(id, "Name", item.Name);
	}

	auto const old_group = Text.Get(id, "Group");
	int const old_group_val = old_group.has_value() ? Parse_Ini_Int(*old_group, -1) : -1;
	if (old_group_val != item.Group || (!old_group.has_value() && !canon.has_value())) {
		Text.Set(id, "Group", std::to_string(item.Group));
	}

	// Read current members and check whether existing slots have gaps.
	std::vector<Member> old_members;
	std::array<std::optional<std::string>, MAX_MEMBERS> old_raw;
	bool has_gap = false;
	bool seen_missing = false;
	for (int i = 0; i < MAX_MEMBERS; ++i) {
		old_raw[i] = Text.Get(id, std::to_string(i));
		if (old_raw[i].has_value()) {
			if (seen_missing) has_gap = true;
			Member m;
			if (Parse_Member_Line(*old_raw[i], m)) old_members.push_back(std::move(m));
		} else {
			seen_missing = true;
		}
	}

	if (old_members == item.Members) return true;

	for (std::size_t i = 0; i < item.Members.size(); ++i) {
		Member const & m = item.Members[i];
		std::string const key = std::to_string(i);
		if (!has_gap && i < old_members.size() && old_raw[i].has_value()) {
			if (old_members[i] == m) continue;
			std::vector<TokenSpan> const spans = Split_Strtok(*old_raw[i]);
			if (spans.size() >= 2) {
				std::vector<std::string> const want = {std::to_string(m.Count), m.Type};
				std::vector<bool> const changed = {old_members[i].Count != m.Count, old_members[i].Type != m.Type};
				Text.Set(id, key, Patch_Line_Fields(*old_raw[i], spans, want, changed));
				continue;
			}
		}
		Text.Set(id, key, std::to_string(m.Count) + "," + m.Type);
	}
	for (int i = static_cast<int>(item.Members.size()); i < MAX_MEMBERS; ++i) {
		if (old_raw[i].has_value()) Text.Remove(id, std::to_string(i));
	}
	return true;
}

bool Map::Put(Script const & item)
{
	if (!Valid_Id(item.Id, 23, true)) return false;
	if (item.Name.empty() || item.Name.size() > MAX_NAME || !Valid_Ini_Value(item.Name)) return false;
	if (item.Steps.size() > MAX_STEPS) return false;

	for (Step const & s : item.Steps) {
		int a = 0, b = 0;
		if (s.Slot.size() != 2 || !Valid_Comma_Token(s.Slot[0]) || !Valid_Comma_Token(s.Slot[1])) return false;
		if (!Parse_Int_Strict(s.Slot[0], a) || !Parse_Int_Strict(s.Slot[1], b)) return false;
		if (Is_Trim_Byte(s.Slot[0].front()) || Is_Trim_Byte(s.Slot[1].back())) return false;
		if (s.Slot[0].size() + 1 + s.Slot[1].size() >= 128) return false;
	}

	auto const canon = Find_List_Value_CI(Text, "ScriptTypes", item.Id);
	if (!canon.has_value() && Find_Section_CI(Text, item.Id).has_value()) return false;
	std::string const id = canon.value_or(item.Id);

	std::vector<std::string> old_scripts;
	if (!canon.has_value()) {
		old_scripts = Engine_List(Text, Under, Kind::SCRIPT);
		Text.Set("ScriptTypes", Next_Free_List_Key(Text, "ScriptTypes"), id);
	}

	auto const old_name = Text.Get(id, "Name");
	if (old_name.has_value()) {
		if (*old_name != item.Name) Text.Set(id, "Name", item.Name);
	} else if (item.Name != id || !canon.has_value()) {
		Text.Set(id, "Name", item.Name);
	}

	std::vector<ParsedScriptStep> const old_parsed = Parse_Script_Steps(Text, id);
	bool steps_equal = (old_parsed.size() == item.Steps.size());
	for (std::size_t i = 0; steps_equal && i < old_parsed.size(); ++i) {
		if (old_parsed[i].Value != item.Steps[i]) steps_equal = false;
	}
	if (steps_equal) return true;

	bool has_gap = false;
	for (std::size_t i = 0; i < old_parsed.size(); ++i) {
		if (old_parsed[i].KeyNum != static_cast<int>(i)) {
			has_gap = true;
			break;
		}
	}

	for (std::size_t i = 0; i < item.Steps.size(); ++i) {
		std::string const key = std::to_string(i);
		if (!has_gap && i < old_parsed.size()) {
			if (old_parsed[i].Value == item.Steps[i]) continue;
		}
		Text.Set(id, key, item.Steps[i].Slot[0] + "," + item.Steps[i].Slot[1]);
	}
	if (has_gap) {
		for (ParsedScriptStep const & ps : old_parsed) {
			if (ps.KeyNum >= static_cast<int>(item.Steps.size())) Text.Remove(id, ps.Key);
		}
	} else {
		for (std::size_t i = item.Steps.size(); i < old_parsed.size(); ++i) {
			Text.Remove(id, old_parsed[i].Key);
		}
	}
	if (!canon.has_value()) {
		Remap_Numbers(Text, Under, Kind::SCRIPT, old_scripts, Engine_List(Text, Under, Kind::SCRIPT));
	}
	return true;
}

bool Map::Put(AITrigger const & item)
{
	if (!Valid_Id(item.Id, 24, false)) return false;
	if (item.Name.empty() || item.Name.size() > MAX_NAME || !Valid_Comma_Token(item.Name) || Is_Trim_Byte(item.Name.front())) return false;
	if (item.Condition < -1 || item.Condition > 4) return false;
	if (item.Compare < 0 || item.Compare > 5) return false;
	if (item.Side < 0 || item.Side > 2) return false;

	std::string const team1 = Is_None_Token(item.Team) ? std::string{} : std::string(item.Team);
	std::string const team2 = Is_None_Token(item.SecondTeam) ? std::string{} : std::string(item.SecondTeam);
	std::string const obj = Is_None_Token(item.Object) ? std::string{} : std::string(item.Object);
	std::string const house = item.House.empty() ? std::string("<none>") : std::string(item.House);
	std::string const spare = item.Spare.empty() ? std::string("0") : std::string(item.Spare);

	auto check_ref23 = [](std::string const & s) {
		if (s.empty()) return true;
		return s.size() <= 23 && !Is_Trim_Byte(s.front()) && !Is_Trim_Byte(s.back()) && Valid_Comma_Token(s);
	};
	if (!check_ref23(team1) || !check_ref23(team2) || !check_ref23(obj)) return false;
	if (house.size() > 23 || Is_Trim_Byte(house.front()) || Is_Trim_Byte(house.back()) || !Valid_Comma_Token(house)) return false;
	if (!Valid_NonNeg_Float(item.Weight) || !Valid_NonNeg_Float(item.Lowest) || !Valid_NonNeg_Float(item.Highest)) return false;
	if (!Valid_Comma_Token(spare)) return false;

	auto const canon = Find_Key_CI(Text, "AITriggerTypes", item.Id);
	std::string const key = canon.value_or(item.Id);
	auto const old_line = Text.Get("AITriggerTypes", key);

	std::array<unsigned char, 32> params{};
	bool params_changed = true;
	if (old_line.has_value()) {
		ParsedAITrigger const old = Parse_AITrigger_Line(key, *old_line);
		params = old.Params;
		params_changed = (old.Value.Number != item.Number || old.Value.Compare != item.Compare);
	}
	Write_LE32(params, 0, item.Number);
	Write_LE32(params, 4, item.Compare);

	std::vector<std::string> const want = {
		item.Name,
		team1.empty() ? std::string("<none>") : team1,
		house,
		std::to_string(item.TechLevel),
		std::to_string(item.Condition),
		obj.empty() ? std::string("<none>") : obj,
		Encode_Params_Hex(params),
		item.Weight,
		item.Lowest,
		item.Highest,
		item.Skirmish ? "1" : "0",
		spare,
		std::to_string(item.Side),
		item.BaseDefense ? "1" : "0",
		team2.empty() ? std::string("<none>") : team2,
		item.Easy ? "1" : "0",
		item.Medium ? "1" : "0",
		item.Hard ? "1" : "0"
	};

	std::string new_line;
	if (old_line.has_value()) {
		ParsedAITrigger const old = Parse_AITrigger_Line(key, *old_line);
		std::vector<TokenSpan> const spans = Split_Strtok(*old_line);
		std::vector<bool> const changed = {
			old.Value.Name != item.Name,
			old.Value.Team != team1,
			old.Value.House != house,
			old.Value.TechLevel != item.TechLevel,
			old.Value.Condition != item.Condition,
			old.Value.Object != obj,
			params_changed,
			old.Value.Weight != item.Weight,
			old.Value.Lowest != item.Lowest,
			old.Value.Highest != item.Highest,
			old.Value.Skirmish != item.Skirmish,
			old.Value.Spare != spare,
			old.Value.Side != item.Side,
			old.Value.BaseDefense != item.BaseDefense,
			old.Value.SecondTeam != team2,
			old.Value.Easy != item.Easy,
			old.Value.Medium != item.Medium,
			old.Value.Hard != item.Hard
		};
		new_line = Patch_Line_Fields(*old_line, spans, want, changed);
	} else {
		new_line = Join_Fields(want);
	}

	if (Would_Be_Header(key, new_line)) return false;
	if (!old_line.has_value() || new_line != *old_line) {
		Text.Set("AITriggerTypes", key, new_line);
	}

	auto const en_key = Find_Key_CI(Text, "AITriggerTypesEnable", key);
	if (en_key.has_value()) {
		auto const en_val = Text.Get("AITriggerTypesEnable", *en_key);
		bool const old_en = en_val.has_value() ? Parse_Ini_Bool(*en_val, false) : false;
		if (old_en != item.Enabled) {
			Text.Set("AITriggerTypesEnable", *en_key, item.Enabled ? "yes" : "no");
		}
	} else {
		bool const def_en = Contains_CI(Under.AITriggers, key);
		if (item.Enabled != def_en) {
			Text.Set("AITriggerTypesEnable", key, item.Enabled ? "yes" : "no");
		}
	}
	return true;
}

bool Map::Put(Variable const & item)
{
	if (item.Index < 0 || item.Index >= MAX_VARIABLES) return false;
	if (item.Name.empty() || item.Name.size() >= 40) return false;
	if (Is_Trim_Byte(item.Name.front()) || Is_Trim_Byte(item.Name.back()) || !Valid_Comma_Token(item.Name)) return false;

	std::optional<MapText::Entry> existing;
	std::optional<Variable> old_var;
	for (MapText::Entry const & e : Text.Entries("VariableNames")) {
		auto v = Parse_Variable_Entry(e.Key, e.Value);
		if (v.has_value() && v->Index == item.Index) {
			existing = e;
			old_var = std::move(v);
		}
	}

	if (existing.has_value() && old_var.has_value()) {
		if (*old_var == item) return true;
		std::string new_val;
		std::size_t const comma = existing->Value.find(',');
		if (old_var->Initial == item.Initial) {
			if (comma != std::string::npos) {
				new_val = item.Name + existing->Value.substr(comma);
			} else {
				new_val = item.Name;
			}
		} else if (old_var->Name == item.Name && comma != std::string::npos) {
			new_val = existing->Value.substr(0, comma + 1) + std::to_string(item.Initial);
		} else {
			new_val = item.Name + "," + std::to_string(item.Initial);
		}
		if (new_val.size() >= 128) return false;
		Text.Set("VariableNames", existing->Key, new_val);
		return true;
	}

	std::string const val = item.Name + "," + std::to_string(item.Initial);
	if (val.size() >= 128) return false;
	Text.Set("VariableNames", std::to_string(item.Index), val);
	return true;
}

// --- Map: Get_Field / Set_Field ---

std::string Map::Get_Field(Kind kind, std::string_view id, std::string_view key) const
{
	if (id.empty() || key.empty()) return {};
	if (kind == Kind::TEAM) {
		auto const canon = Find_List_Value_CI(Text, "TeamTypes", id);
		if (!canon.has_value()) return {};
		return Text.Get(*canon, key).value_or(std::string{});
	}
	if (kind == Kind::HOUSE) {
		auto const sec = Resolve_House_Section(Text, Under, id, false);
		if (!sec.has_value()) return {};
		return Text.Get(*sec, key).value_or(std::string{});
	}
	return {};
}

bool Map::Set_Field(Kind kind, std::string_view id, std::string_view key, std::string_view value)
{
	if (id.empty() || !Valid_Ini_Key(key)) return false;

	std::string sec;
	if (kind == Kind::TEAM) {
		auto const canon = Find_List_Value_CI(Text, "TeamTypes", id);
		if (!canon.has_value()) return false;
		sec = *canon;
	} else if (kind == Kind::HOUSE) {
		auto const resolved = Resolve_House_Section(Text, Under, id, true);
		if (!resolved.has_value()) return false;
		sec = *resolved;
	} else {
		return false;
	}

	bool const track_script = (kind == Kind::TEAM && key == "Script");
	bool const track_house = (kind == Kind::TEAM && key == "House");
	bool const track_tag = (kind == Kind::TEAM && key == "Tag");

	if (value.empty()) {
		std::vector<std::string> const old_scripts = track_script ? Engine_List(Text, Under, Kind::SCRIPT) : std::vector<std::string>{};
		std::vector<std::string> const old_houses = track_house ? Engine_List(Text, Under, Kind::HOUSE) : std::vector<std::string>{};
		std::vector<std::string> const old_tags = track_tag ? Engine_List(Text, Under, Kind::TAG) : std::vector<std::string>{};
		Text.Remove(sec, key);
		if (track_script) Remap_Numbers(Text, Under, Kind::SCRIPT, old_scripts, Engine_List(Text, Under, Kind::SCRIPT));
		if (track_house) Remap_Numbers(Text, Under, Kind::HOUSE, old_houses, Engine_List(Text, Under, Kind::HOUSE));
		if (track_tag) Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
		return true;
	}

	if (!Valid_Ini_Value(value) || Would_Be_Header(key, value)) return false;

	if (auto cur = Text.Get(sec, key); cur.has_value() && *cur == value) return true;

	if (kind == Kind::TEAM) {
		if (key == "Name") {
			if (value.size() > MAX_NAME) return false;
		} else {
			for (MapCatalog::Field const & f : MapCatalog::Team_Fields()) {
				if (key == f.Key) {
					if (!Validate_Field_Value(f, value)) return false;
					break;
				}
			}
		}
	} else {
		for (MapCatalog::Field const & f : MapCatalog::House_Fields()) {
			if (key == f.Key) {
				if (!Validate_Field_Value(f, value)) return false;
				break;
			}
		}
	}

	std::vector<std::string> const old_scripts = track_script ? Engine_List(Text, Under, Kind::SCRIPT) : std::vector<std::string>{};
	std::vector<std::string> const old_houses = track_house ? Engine_List(Text, Under, Kind::HOUSE) : std::vector<std::string>{};
	std::vector<std::string> const old_tags = track_tag ? Engine_List(Text, Under, Kind::TAG) : std::vector<std::string>{};
	Text.Set(sec, key, value);
	if (track_script) Remap_Numbers(Text, Under, Kind::SCRIPT, old_scripts, Engine_List(Text, Under, Kind::SCRIPT));
	if (track_house) Remap_Numbers(Text, Under, Kind::HOUSE, old_houses, Engine_List(Text, Under, Kind::HOUSE));
	if (track_tag) Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
	return true;
}

// --- Map: Add / Clone ---

std::string Map::Add(Kind kind, std::string_view name)
{
	switch (kind) {
	case Kind::TRIGGER: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Comma_Token(name)) return {};
		std::string const tid = Next_Free_Id(Text, Under);
		if (tid.empty()) return {};
		std::string const house = Default_House(Text, Under);
		std::string const trig_line = house + ",<none>," + std::string(name) + ",0,1,1,1,0";
		Text.Set("Triggers", tid, trig_line);
		Text.Set("Events", tid, "0");
		Text.Set("Actions", tid, "0");

		std::string const tag_id = Next_Free_Id(Text, Under);
		if (!tag_id.empty()) {
			Text.Set("Tags", tag_id, "0," + std::string(name) + "," + tid);
		}
		return tid;
	}
	case Kind::TAG: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Comma_Token(name)) return {};
		std::string const tag_id = Next_Free_Id(Text, Under);
		if (tag_id.empty()) return {};
		std::string const line = "0," + std::string(name) + ",<none>";
		if (line.size() >= 128) return {};
		Text.Set("Tags", tag_id, line);
		return tag_id;
	}
	case Kind::TEAM: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Ini_Value(name)) return {};
		std::string const tid = Next_Free_Id(Text, Under);
		if (tid.empty()) return {};
		std::vector<std::string> const old_list = Engine_List(Text, Under, Kind::TEAM);
		Text.Set("TeamTypes", Next_Free_List_Key(Text, "TeamTypes"), tid);
		Text.Set(tid, "Name", name);
		Remap_Numbers(Text, Under, Kind::TEAM, old_list, Engine_List(Text, Under, Kind::TEAM));
		return tid;
	}
	case Kind::TASKFORCE: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Ini_Value(name)) return {};
		std::string const id = Next_Free_Id(Text, Under);
		if (id.empty()) return {};
		Text.Set("TaskForces", Next_Free_List_Key(Text, "TaskForces"), id);
		Text.Set(id, "Name", name);
		Text.Set(id, "Group", "-1");
		return id;
	}
	case Kind::SCRIPT: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Ini_Value(name)) return {};
		std::string const id = Next_Free_Id(Text, Under);
		if (id.empty()) return {};
		Text.Set("ScriptTypes", Next_Free_List_Key(Text, "ScriptTypes"), id);
		Text.Set(id, "Name", name);
		return id;
	}
	case Kind::AI_TRIGGER: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Comma_Token(name) || Is_Trim_Byte(name.front())) return {};
		std::string const id = Next_Free_Id(Text, Under);
		if (id.empty()) return {};
		std::string const zeros(64, '0');
		std::string const line = std::string(name) + ",<none>,<all>,0,-1,<none>," + zeros + ",50.000000,10.000000,70.000000,1,0,0,0,<none>,1,1,1";
		Text.Set("AITriggerTypes", id, line);
		Text.Set("AITriggerTypesEnable", id, "yes");
		return id;
	}
	case Kind::VARIABLE: {
		if (name.empty() || name.size() >= 40 || Is_Trim_Byte(name.front()) || Is_Trim_Byte(name.back()) || !Valid_Comma_Token(name)) return {};
		std::array<bool, MAX_VARIABLES> used{};
		for (MapText::Entry const & e : Text.Entries("VariableNames")) {
			if (auto v = Parse_Variable_Entry(e.Key, e.Value)) used[v->Index] = true;
		}
		int free_idx = -1;
		for (int i = 0; i < MAX_VARIABLES; ++i) {
			if (!used[i]) {
				free_idx = i;
				break;
			}
		}
		if (free_idx < 0) return {};
		std::string const key = std::to_string(free_idx);
		Text.Set("VariableNames", key, std::string(name) + ",0");
		return key;
	}
	case Kind::HOUSE: {
		if (!Valid_House_Name(name)) return {};
		if (Find_List_Value_CI(Text, "Houses", name).has_value()) return {};
		if (!Contains_CI(Under.Houses, name) && Find_Section_CI(Text, name).has_value()) return {};
		std::vector<std::string> const old_list = Engine_List(Text, Under, Kind::HOUSE);
		Text.Set("Houses", Next_Free_List_Key(Text, "Houses"), name);
		if (!Find_Section_CI(Text, name).has_value()) {
			Text.Set(name, "IQ", "0");
			Text.Set(name, "Edge", "North");
			Text.Set(name, "Credits", "0");
			Text.Set(name, "PlayerControl", "no");
		}
		Remap_Numbers(Text, Under, Kind::HOUSE, old_list, Engine_List(Text, Under, Kind::HOUSE));
		return std::string(name);
	}
	case Kind::WAYPOINT:
		return {};
	}
	return {};
}

std::string Map::Clone(Kind kind, std::string_view id)
{
	switch (kind) {
	case Kind::TRIGGER: {
		auto const canon = Find_Key_CI(Text, "Triggers", id);
		if (!canon.has_value()) return {};
		auto const trig_line = Text.Get("Triggers", *canon);
		if (!trig_line.has_value()) return {};
		std::string const new_id = Next_Free_Id(Text, Under);
		if (new_id.empty()) return {};

		Text.Set("Triggers", new_id, *trig_line);
		if (auto ev = Text.Get("Events", *canon)) Text.Set("Events", new_id, *ev);
		if (auto act = Text.Get("Actions", *canon)) Text.Set("Actions", new_id, *act);

		std::vector<Tag> const old_tags = Tags_Of(*canon);
		if (old_tags.empty()) {
			ParsedTrigger const pt = Parse_Trigger_Line(*canon, *trig_line);
			std::string const tag_id = Next_Free_Id(Text, Under);
			if (!tag_id.empty()) {
				std::string const tag_name = pt.Value.Name.empty() ? new_id : pt.Value.Name;
				Text.Set("Tags", tag_id, "0," + tag_name + "," + new_id);
			}
		} else {
			for (Tag const & old_tag : old_tags) {
				std::string const tag_id = Next_Free_Id(Text, Under);
				if (tag_id.empty()) break;
				Tag copy = old_tag;
				copy.Id = tag_id;
				copy.Trigger = new_id;
				Put(copy);
			}
		}
		return new_id;
	}
	case Kind::TAG: {
		auto const canon = Find_Key_CI(Text, "Tags", id);
		if (!canon.has_value()) return {};
		auto const line = Text.Get("Tags", *canon);
		if (!line.has_value()) return {};
		std::string const new_id = Next_Free_Id(Text, Under);
		if (new_id.empty()) return {};
		Text.Set("Tags", new_id, *line);
		return new_id;
	}
	case Kind::TEAM: {
		auto const canon = Find_List_Value_CI(Text, "TeamTypes", id);
		if (!canon.has_value()) return {};
		std::string const new_id = Next_Free_Id(Text, Under);
		if (new_id.empty()) return {};
		std::vector<std::string> const old_teams = Engine_List(Text, Under, Kind::TEAM);
		std::vector<std::string> const old_tags = Engine_List(Text, Under, Kind::TAG);
		std::vector<std::string> const old_scripts = Engine_List(Text, Under, Kind::SCRIPT);
		std::vector<std::string> const old_houses = Engine_List(Text, Under, Kind::HOUSE);
		Text.Set("TeamTypes", Next_Free_List_Key(Text, "TeamTypes"), new_id);
		auto const entries = Text.Entries(*canon);
		if (entries.empty()) {
			Text.Set(new_id, "Name", new_id);
		} else {
			for (MapText::Entry const & e : entries) Text.Set(new_id, e.Key, e.Value);
		}
		Remap_Numbers(Text, Under, Kind::TEAM, old_teams, Engine_List(Text, Under, Kind::TEAM));
		Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
		Remap_Numbers(Text, Under, Kind::SCRIPT, old_scripts, Engine_List(Text, Under, Kind::SCRIPT));
		Remap_Numbers(Text, Under, Kind::HOUSE, old_houses, Engine_List(Text, Under, Kind::HOUSE));
		return new_id;
	}
	case Kind::TASKFORCE: {
		auto const canon = Find_List_Value_CI(Text, "TaskForces", id);
		if (!canon.has_value()) return {};
		std::string const new_id = Next_Free_Id(Text, Under);
		if (new_id.empty()) return {};
		Text.Set("TaskForces", Next_Free_List_Key(Text, "TaskForces"), new_id);
		auto const entries = Text.Entries(*canon);
		if (entries.empty()) {
			Text.Set(new_id, "Name", new_id);
		} else {
			for (MapText::Entry const & e : entries) Text.Set(new_id, e.Key, e.Value);
		}
		return new_id;
	}
	case Kind::SCRIPT: {
		auto const canon = Find_List_Value_CI(Text, "ScriptTypes", id);
		if (!canon.has_value()) return {};
		std::string const new_id = Next_Free_Id(Text, Under);
		if (new_id.empty()) return {};
		Text.Set("ScriptTypes", Next_Free_List_Key(Text, "ScriptTypes"), new_id);
		auto const entries = Text.Entries(*canon);
		if (entries.empty()) {
			Text.Set(new_id, "Name", new_id);
		} else {
			for (MapText::Entry const & e : entries) Text.Set(new_id, e.Key, e.Value);
		}
		return new_id;
	}
	case Kind::AI_TRIGGER: {
		auto const canon = Find_Key_CI(Text, "AITriggerTypes", id);
		if (!canon.has_value()) return {};
		auto const line = Text.Get("AITriggerTypes", *canon);
		if (!line.has_value()) return {};
		std::string const new_id = Next_Free_Id(Text, Under);
		if (new_id.empty()) return {};
		Text.Set("AITriggerTypes", new_id, *line);
		if (auto en_key = Find_Key_CI(Text, "AITriggerTypesEnable", *canon)) {
			if (auto en_val = Text.Get("AITriggerTypesEnable", *en_key)) {
				Text.Set("AITriggerTypesEnable", new_id, *en_val);
			}
		}
		return new_id;
	}
	case Kind::VARIABLE: {
		int const idx = Parse_Var_Index(id);
		if (idx < 0) return {};
		std::optional<std::string> raw;
		std::array<bool, MAX_VARIABLES> used{};
		for (MapText::Entry const & e : Text.Entries("VariableNames")) {
			if (auto v = Parse_Variable_Entry(e.Key, e.Value)) {
				used[v->Index] = true;
				if (v->Index == idx) raw = e.Value;
			}
		}
		if (!raw.has_value()) return {};
		int free_idx = -1;
		for (int i = 0; i < MAX_VARIABLES; ++i) {
			if (!used[i]) {
				free_idx = i;
				break;
			}
		}
		if (free_idx < 0) return {};
		std::string const key = std::to_string(free_idx);
		Text.Set("VariableNames", key, *raw);
		return key;
	}
	case Kind::HOUSE: {
		auto const old_sec = Resolve_House_Section(Text, Under, id, false);
		if (!old_sec.has_value()) return {};
		std::string new_name;
		for (int n = 2; n < 10000; ++n) {
			std::string const suffix = " " + std::to_string(n);
			std::size_t const max_base = suffix.size() < 23 ? (23 - suffix.size()) : 0;
			std::string base = old_sec->substr(0, max_base);
			while (!base.empty() && Is_Trim_Byte(base.back())) base.pop_back();
			if (base.empty()) base = "House";
			std::string cand = base + suffix;
			if (!Valid_House_Name(cand)) continue;
			if (Contains_CI(Under.Houses, cand)) continue;
			if (Find_List_Value_CI(Text, "Houses", cand).has_value()) continue;
			if (Find_Section_CI(Text, cand).has_value()) continue;
			new_name = std::move(cand);
			break;
		}
		if (new_name.empty()) return {};

		std::vector<std::string> const old_list = Engine_List(Text, Under, Kind::HOUSE);
		Text.Set("Houses", Next_Free_List_Key(Text, "Houses"), new_name);
		auto const entries = Text.Entries(*old_sec);
		if (entries.empty()) {
			Text.Set(new_name, "IQ", "0");
			Text.Set(new_name, "Edge", "North");
			Text.Set(new_name, "Credits", "0");
			Text.Set(new_name, "PlayerControl", "no");
		} else {
			for (MapText::Entry const & e : entries) Text.Set(new_name, e.Key, e.Value);
		}
		Remap_Numbers(Text, Under, Kind::HOUSE, old_list, Engine_List(Text, Under, Kind::HOUSE));
		return new_name;
	}
	case Kind::WAYPOINT:
		return {};
	}
	return {};
}

// --- Map: Waypoints / CellTags / Objects ---

std::vector<Waypoint> Map::Waypoints() const
{
	// Matches ScenarioClass::Read_Waypoints (scenario.cpp:6218-6241): Entry_Number keys 0..32766, always Y*1000+X, 0 means CELL_NONE.
	std::vector<Waypoint> out;
	for (MapText::Entry const & e : Text.Entries("Waypoints")) {
		int const num = WaypointName::Entry_Number(e.Key.c_str());
		if (num < 0) continue;
		int const val = Parse_Ini_Int(e.Value, 0);
		if (val == 0) continue;
		out.push_back(Waypoint{num, Place{val % 1000, val / 1000}});
	}
	std::sort(out.begin(), out.end(), [](Waypoint const & a, Waypoint const & b) {
		return a.Number < b.Number;
	});
	return out;
}

std::optional<Place> Map::Get_Waypoint(int number) const
{
	if (number < 0 || number >= WaypointName::COUNT) return std::nullopt;
	auto const v = Text.Get("Waypoints", std::to_string(number));
	if (!v.has_value()) return std::nullopt;
	int const val = Parse_Ini_Int(*v, 0);
	if (val == 0) return std::nullopt;
	return Place{val % 1000, val / 1000};
}

bool Map::Put_Waypoint(int number, Place at)
{
	if (number < 0 || number >= WaypointName::COUNT) return false;
	if (at.X < 0 || at.X >= 1000 || at.Y < 0 || at.Y > 32767) return false;
	// ScenarioClass::Read_Waypoints (scenario.cpp:6226) treats val == 0 as CELL_NONE.
	if (at.X == 0 && at.Y == 0) return false;
	if (auto cur = Get_Waypoint(number); cur.has_value() && *cur == at) return true;
	Text.Set("Waypoints", std::to_string(number), std::to_string(at.Y * 1000 + at.X));
	return true;
}

int Map::Free_Waypoint() const
{
	std::unordered_set<int> used;
	for (Waypoint const & w : Waypoints()) used.insert(w.Number);
	for (int n = 8; n < WaypointName::COUNT; ++n) {
		if (n >= 98 && n <= 100) continue;
		if (used.find(n) == used.end()) return n;
	}
	return -1;
}

std::vector<CellTag> Map::Cell_Tags() const
{
	// Matches DisplayClass::Read_INI (display.cpp:3637-3668): Y*1000+X for NewINIFormat >= 4 else Y*128+X; first entry per cell wins.
	int const stride = New_INI_Format(Text) >= 4 ? 1000 : 128;
	std::vector<CellTag> out;
	std::unordered_set<long long> seen;
	for (MapText::Entry const & e : Text.Entries("CellTags")) {
		if (e.Value.empty() || Is_None_Token(e.Value)) continue;
		int const val = std::atoi(e.Key.c_str());
		if (val < 0) continue;
		Place const at{val % stride, val / stride};
		long long const packed = (static_cast<long long>(at.Y) << 32) | static_cast<unsigned int>(at.X);
		if (!seen.insert(packed).second) continue;
		out.push_back(CellTag{at, e.Value});
	}
	return out;
}

bool Map::Put_Cell_Tag(Place at, std::string_view tag)
{
	int const stride = New_INI_Format(Text) >= 4 ? 1000 : 128;
	if (at.X < 0 || at.X >= stride || at.Y < 0 || at.Y > 32767) return false;

	if (!tag.empty()) {
		if (tag.size() > 24 || !Valid_Ini_Value(tag) || !Valid_Comma_Token(tag) || Is_None_Token(tag)) return false;
	}

	std::vector<MapText::Entry> matching;
	for (MapText::Entry const & e : Text.Entries("CellTags")) {
		int const val = std::atoi(e.Key.c_str());
		if (val < 0) continue;
		if (val % stride == at.X && val / stride == at.Y) {
			matching.push_back(e);
		}
	}

	if (tag.empty()) {
		for (MapText::Entry const & e : matching) {
			Text.Remove("CellTags", e.Key);
		}
		return true;
	}

	if (!matching.empty()) {
		if (matching.front().Value == tag) return true;
		Text.Set("CellTags", matching.front().Key, tag);
		return true;
	}

	Text.Set("CellTags", std::to_string(at.Y * stride + at.X), tag);
	return true;
}

std::vector<MapObject> Map::Objects() const
{
	bool const two_cell = New_INI_Format(Text) >= 4;
	int const stride = two_cell ? 1000 : 128;
	std::vector<MapObject> out;

	for (ObjectSpec const & spec : OBJECT_SPECS) {
		int const min_fields = two_cell ? spec.MinFieldsNew : spec.MinFieldsOld;
		int const tag_slot = two_cell ? spec.TagSlotNew : spec.TagSlotOld;
		for (MapText::Entry const & e : Text.Entries(spec.Section)) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (static_cast<int>(spans.size()) < min_fields) continue;
			MapObject obj;
			obj.Section = spec.Section;
			obj.Key = e.Key;
			obj.House.assign(Slice(e.Value, spans[0]));
			obj.Type.assign(Slice(e.Value, spans[1]));
			if (two_cell) {
				obj.At.X = Parse_Atoi(Slice(e.Value, spans[3]));
				obj.At.Y = Parse_Atoi(Slice(e.Value, spans[4]));
			} else {
				int const cell = Parse_Atoi(Slice(e.Value, spans[3]));
				obj.At.X = cell % 128;
				obj.At.Y = cell / 128;
			}
			if (std::string_view(spec.Section) == "Infantry") {
				std::size_t const spot_slot = two_cell ? 5 : 4;
				if (spans.size() > spot_slot) obj.Spot = Parse_Atoi(Slice(e.Value, spans[spot_slot]));
			}
			if (static_cast<int>(spans.size()) > tag_slot) {
				std::string_view const t = Trim_View(Slice(e.Value, spans[static_cast<std::size_t>(tag_slot)]));
				if (!Is_None_Token(t)) obj.Tag.assign(t);
			}
			out.push_back(std::move(obj));
		}
	}

	for (MapText::Entry const & e : Text.Entries("Terrain")) {
		if (e.Value.empty() || Is_None_Token(e.Value)) continue;
		int const val = std::atoi(e.Key.c_str());
		MapObject obj;
		obj.Section = "Terrain";
		obj.Key = e.Key;
		obj.Type = e.Value;
		obj.At = Place{val % stride, val / stride};
		out.push_back(std::move(obj));
	}
	return out;
}

bool Map::Put_Object_Tag(std::string_view section, std::string_view key, std::string_view tag)
{
	ObjectSpec const * spec = nullptr;
	for (ObjectSpec const & s : OBJECT_SPECS) {
		if (section == s.Section) {
			spec = &s;
			break;
		}
	}
	if (spec == nullptr) return false;

	auto const old_val = Text.Get(section, key);
	if (!old_val.has_value()) return false;

	if (!tag.empty()) {
		if (tag.size() > 24 || !Valid_Ini_Value(tag) || !Valid_Comma_Token(tag) || Is_None_Token(tag)) return false;
	}

	bool const two_cell = New_INI_Format(Text) >= 4;
	std::size_t const tag_slot = static_cast<std::size_t>(two_cell ? spec->TagSlotNew : spec->TagSlotOld);
	std::vector<TokenSpan> const spans = Split_Strtok(*old_val);

	if (spans.size() < tag_slot) return false;
	if (spans.size() == tag_slot) {
		if (tag.empty()) return true;
		std::string const next = *old_val + "," + std::string(tag);
		if (next.size() >= 128) return false;
		Text.Set(section, key, next);
		return true;
	}

	std::string_view const cur_tok = Trim_View(Slice(*old_val, spans[tag_slot]));
	std::string_view const cur_tag = Is_None_Token(cur_tok) ? std::string_view{} : cur_tok;
	if (cur_tag == tag) return true;

	std::string const rep = tag.empty() ? std::string("None") : std::string(tag);
	std::string const next = Replace_Span(*old_val, spans[tag_slot], rep);
	if (next.size() >= 128) return false;
	Text.Set(section, key, next);
	return true;
}

// --- Project ---

Project::Project(std::string bytes)
	: Now(bytes), Saved(bytes), Battle(std::move(bytes))
{
}

MapText::Document const & Project::Text() const
{
	return Now;
}

bool Project::Change(std::string_view what, std::function<void(MapText::Document &)> const & change, bool join)
{
	if (!change) return false;

	std::string before = Now.Bytes();
	try {
		change(Now);
	} catch (...) {
		Now = MapText::Document(std::move(before));
		throw;
	}

	std::string const & after = Now.Bytes();
	if (after == before) return false;

	if (join && !Done.empty()) {
		Patch const & last = Done.back();
		before.replace(last.At, last.After.size(), last.Before);
		Done.pop_back();
	}

	std::size_t const min_len = std::min(before.size(), after.size());
	std::size_t prefix = 0;
	while (prefix < min_len && before[prefix] == after[prefix]) ++prefix;

	std::size_t const max_suffix = min_len - prefix;
	std::size_t suffix = 0;
	while (suffix < max_suffix && before[before.size() - 1 - suffix] == after[after.size() - 1 - suffix]) ++suffix;

	Patch p;
	p.What.assign(what);
	p.At = prefix;
	p.Before = before.substr(prefix, before.size() - prefix - suffix);
	p.After = after.substr(prefix, after.size() - prefix - suffix);
	Done.push_back(std::move(p));
	Undone.clear();
	return true;
}

std::string Project::Undo_Name() const
{
	return Done.empty() ? std::string{} : Done.back().What;
}

std::string Project::Redo_Name() const
{
	return Undone.empty() ? std::string{} : Undone.back().What;
}

bool Project::Undo()
{
	if (Done.empty()) return false;
	Patch p = std::move(Done.back());
	Done.pop_back();
	std::string bytes = Now.Bytes();
	bytes.replace(p.At, p.After.size(), p.Before);
	Now = MapText::Document(std::move(bytes));
	Undone.push_back(std::move(p));
	return true;
}

bool Project::Redo()
{
	if (Undone.empty()) return false;
	Patch p = std::move(Undone.back());
	Undone.pop_back();
	std::string bytes = Now.Bytes();
	bytes.replace(p.At, p.Before.size(), p.After);
	Now = MapText::Document(std::move(bytes));
	Done.push_back(std::move(p));
	return true;
}

bool Project::Is_Unsaved() const
{
	return Now.Bytes() != Saved;
}

void Project::Mark_Saved()
{
	Saved = Now.Bytes();
}

bool Project::Is_Ahead_Of_Battle() const
{
	return Now.Bytes() != Battle;
}

void Project::Mark_Battle()
{
	Battle = Now.Bytes();
}

}
