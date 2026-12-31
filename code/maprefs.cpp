// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "maplogic.h"

#include "mapcatalog.h"
#include "waypointname.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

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

bool Is_Trim_Byte(char ch) noexcept;
bool Equals_CI(std::string_view a, std::string_view b) noexcept;
std::string To_Lower(std::string_view text);
std::string_view Trim_View(std::string_view text) noexcept;
bool Is_None_Token(std::string_view text) noexcept;
bool Is_Spawn_House_Number(int num) noexcept;
std::vector<TokenSpan> Split_Strtok(std::string_view line);
std::string_view Slice(std::string_view line, TokenSpan span) noexcept;
int Parse_Atoi(std::string_view text) noexcept;
bool Parse_Int_Strict(std::string_view text, int & out) noexcept;
int Parse_Ini_Int(std::string_view text, int defvalue) noexcept;
int Parse_Var_Index(std::string_view key) noexcept;
int New_INI_Format(MapText::Document const & text);
bool Valid_Ini_Value(std::string_view val) noexcept;
bool Valid_Comma_Token(std::string_view text) noexcept;
bool Valid_House_Name(std::string_view name) noexcept;
std::string Patch_Line_Fields(
	std::string_view old_line,
	std::vector<TokenSpan> const & spans,
	std::vector<std::string> const & want,
	std::vector<bool> const & changed);
std::string Replace_Span(std::string_view line, TokenSpan span, std::string_view replacement);
std::optional<std::string> Find_Key_CI(MapText::Document const & text, std::string_view section, std::string_view key);
std::optional<std::string> Find_Section_CI(MapText::Document const & text, std::string_view section);
std::optional<std::string> Find_List_Value_CI(MapText::Document const & text, std::string_view section, std::string_view id);
bool Contains_CI(std::vector<std::string> const & list, std::string_view target) noexcept;
bool Is_In_Base(Base const & under, Kind kind, std::string_view id) noexcept;
std::vector<std::string> Map_House_Names(MapText::Document const & text, Base const & under);
std::optional<std::string> Resolve_House_Section(MapText::Document const & text, Base const & under, std::string_view id, bool allow_base_without_section);
std::vector<std::string> Engine_List(MapText::Document const & text, Base const & under, Kind kind);
std::vector<Step> Parse_Events_Line(std::string_view line, std::size_t * used_tokens = nullptr);
std::vector<Step> Parse_Actions_Line(std::string_view line, std::size_t * used_tokens = nullptr);
ParsedTrigger Parse_Trigger_Line(std::string_view id, std::string_view line);
ParsedTag Parse_Tag_Line(std::string_view id, std::string_view line);
ParsedAITrigger Parse_AITrigger_Line(std::string_view id, std::string_view line);
std::optional<Variable> Parse_Variable_Entry(std::string_view key, std::string_view raw);
std::vector<ParsedScriptStep> Parse_Script_Steps(MapText::Document const & text, std::string_view script_id);
std::string Patch_Events_Or_Actions_Line(
	std::optional<std::string> const & old_line,
	std::vector<Step> const & old_steps,
	std::size_t old_used_tokens,
	std::vector<Step> const & new_steps);

namespace {

bool Is_Trigger_Present(MapText::Document const & text, std::string_view id)
{
	return text.Get("Triggers", id).has_value() || Find_Key_CI(text, "Triggers", id).has_value();
}

std::unordered_map<int, int> Build_Index_Map(std::vector<std::string> const & old_list, std::vector<std::string> const & new_list)
{
	std::unordered_map<std::string, int> new_pos;
	new_pos.reserve(new_list.size() * 2 + 1);
	for (std::size_t i = 0; i < new_list.size(); ++i) {
		new_pos.emplace(To_Lower(new_list[i]), static_cast<int>(i));
	}
	std::unordered_map<int, int> map;
	map.reserve(old_list.size() * 2 + 1);
	for (std::size_t i = 0; i < old_list.size(); ++i) {
		auto const it = new_pos.find(To_Lower(old_list[i]));
		map[static_cast<int>(i)] = (it != new_pos.end()) ? it->second : -1;
	}
	return map;
}

bool Map_Has_Changes(std::unordered_map<int, int> const & idx_map) noexcept
{
	for (auto const & [old_i, new_i] : idx_map) {
		if (old_i != new_i) return true;
	}
	return false;
}

void Rewrite_Events(MapText::Document & text, auto && visitor)
{
	for (MapText::Entry const & e : text.Entries("Events")) {
		if (!Is_Trigger_Present(text, e.Key)) continue;
		std::size_t used = 0;
		std::vector<Step> const old_steps = Parse_Events_Line(e.Value, &used);
		std::vector<Step> new_steps = old_steps;
		bool changed = false;
		for (Step & step : new_steps) {
			if (visitor(step)) changed = true;
		}
		if (changed) {
			text.Set("Events", e.Key, Patch_Events_Or_Actions_Line(e.Value, old_steps, used, new_steps));
		}
	}
}

void Rewrite_Actions(MapText::Document & text, auto && visitor)
{
	for (MapText::Entry const & e : text.Entries("Actions")) {
		if (!Is_Trigger_Present(text, e.Key)) continue;
		std::size_t used = 0;
		std::vector<Step> const old_steps = Parse_Actions_Line(e.Value, &used);
		std::vector<Step> new_steps = old_steps;
		bool changed = false;
		for (Step & step : new_steps) {
			if (visitor(step)) changed = true;
		}
		if (changed) {
			text.Set("Actions", e.Key, Patch_Events_Or_Actions_Line(e.Value, old_steps, used, new_steps));
		}
	}
}

void Rewrite_Scripts(MapText::Document & text, auto && visitor)
{
	std::unordered_set<std::string> seen;
	for (MapText::Entry const & sc_entry : text.Entries("ScriptTypes")) {
		if (sc_entry.Value.empty() || Is_None_Token(sc_entry.Value)) continue;
		if (!seen.insert(To_Lower(sc_entry.Value)).second) continue;
		for (ParsedScriptStep ps : Parse_Script_Steps(text, sc_entry.Value)) {
			Step next = ps.Value;
			if (visitor(next) && next != ps.Value) {
				text.Set(sc_entry.Value, ps.Key, next.Slot[0] + "," + next.Slot[1]);
			}
		}
	}
}

bool Action_Matches_Code_Ref(
	Step const & step,
	int wanted_code_a,
	int wanted_code_b,
	std::string_view target_id,
	int target_num)
{
	if (step.Slot.size() < 3) return false;
	int const code = Parse_Atoi(step.Slot[1]);
	if (code != wanted_code_a && code != wanted_code_b) return false;
	std::string_view const p1 = step.Slot[2];
	int val = 0;
	if (Parse_Int_Strict(p1, val) && val == -1) return false;
	if (p1.size() < 3) {
		return target_num >= 0 && Parse_Atoi(p1) == target_num;
	}
	return Equals_CI(p1, target_id);
}

void Clear_Action_Code_Ref(Step & step, int code)
{
	if (code == 4) {
		// Keep code=4 (TEAM_AND_TIME) so slot 7 frames/choice stay intact; -1 sets Team = NULL (taction.cpp:526).
		step.Slot[2] = "-1";
	} else {
		// Engine writer emits code=0, val=0 for null Team/Trigger/Tag (taction.cpp:382-472).
		step.Slot[1] = "0";
		step.Slot[2] = "0";
	}
}

void Clear_Tags_References(MapText::Document & text, std::unordered_set<std::string> const & tag_lows, std::unordered_set<int> const & tag_nums)
{
	if (tag_lows.empty()) return;

	// [CellTags]
	for (MapText::Entry const & e : text.Entries("CellTags")) {
		if (tag_lows.find(To_Lower(e.Value)) != tag_lows.end()) {
			text.Remove("CellTags", e.Key);
		}
	}

	// Objects: [Units], [Infantry], [Aircraft], [Structures] -> tag field becomes "None".
	bool const two_cell = New_INI_Format(text) >= 4;
	for (ObjectSpec const & spec : OBJECT_SPECS) {
		std::size_t const tag_slot = static_cast<std::size_t>(two_cell ? spec.TagSlotNew : spec.TagSlotOld);
		for (MapText::Entry const & e : text.Entries(spec.Section)) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (spans.size() <= tag_slot) continue;
			std::string_view const tok = Trim_View(Slice(e.Value, spans[tag_slot]));
			if (tag_lows.find(To_Lower(tok)) != tag_lows.end()) {
				text.Set(spec.Section, e.Key, Replace_Span(e.Value, spans[tag_slot], "None"));
			}
		}
	}

	// Teams: remove Tag key.
	std::unordered_set<std::string> seen_teams;
	for (MapText::Entry const & e : text.Entries("TeamTypes")) {
		if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
		if (auto t = text.Get(e.Value, "Tag"); t.has_value() && tag_lows.find(To_Lower(*t)) != tag_lows.end()) {
			text.Remove(e.Value, "Tag");
		}
	}

	// Trigger [Actions]: code=3 (TAG) matching by name or short number.
	Rewrite_Actions(text, [&](Step & step) {
		if (step.Slot.size() < 3) return false;
		if (Parse_Atoi(step.Slot[1]) != 3) return false;
		std::string_view const p1 = step.Slot[2];
		int val = 0;
		if (Parse_Int_Strict(p1, val) && val == -1) return false;
		bool hit = false;
		if (p1.size() < 3) {
			hit = tag_nums.find(Parse_Atoi(p1)) != tag_nums.end();
		} else {
			hit = tag_lows.find(To_Lower(p1)) != tag_lows.end();
		}
		if (!hit) return false;
		Clear_Action_Code_Ref(step, 3);
		return true;
	});
}

void Update_Allies_For_House(MapText::Document & text, Base const & under, std::string_view old_house, std::string_view new_house)
{
	// Only real house sections, never [Spawn1..8].
	for (std::string const & hsec : Map_House_Names(text, under)) {
		auto const allies = text.Get(hsec, "Allies");
		if (!allies.has_value()) continue;
		std::vector<TokenSpan> const spans = Split_Strtok(*allies);
		if (spans.empty()) continue;

		if (!new_house.empty()) {
			std::vector<std::string> want;
			std::vector<bool> changed;
			want.reserve(spans.size());
			changed.reserve(spans.size());
			bool any = false;
			for (TokenSpan sp : spans) {
				std::string_view const tok = Slice(*allies, sp);
				if (Equals_CI(Trim_View(tok), old_house)) {
					want.emplace_back(new_house);
					changed.push_back(true);
					any = true;
				} else {
					want.emplace_back(tok);
					changed.push_back(false);
				}
			}
			if (any) {
				text.Set(hsec, "Allies", Patch_Line_Fields(*allies, spans, want, changed));
			}
		} else {
			bool any = false;
			std::vector<std::string> kept;
			kept.reserve(spans.size());
			for (TokenSpan sp : spans) {
				std::string_view const tok = Slice(*allies, sp);
				if (Equals_CI(Trim_View(tok), old_house)) {
					any = true;
				} else {
					kept.emplace_back(tok);
				}
			}
			if (any) {
				if (kept.empty()) {
					text.Remove(hsec, "Allies");
				} else {
					std::string out;
					for (std::size_t i = 0; i < kept.size(); ++i) {
						if (i > 0) out.push_back(',');
						out.append(kept[i]);
					}
					text.Set(hsec, "Allies", out);
				}
			}
		}
	}
}

void Append_Tag_References(
	MapText::Document const & text,
	std::unordered_set<std::string> const & tag_lows,
	std::unordered_set<int> const & tag_nums,
	std::vector<Reference> & out)
{
	if (tag_lows.empty()) return;

	// Trigger actions (code=3).
	for (MapText::Entry const & e : text.Entries("Actions")) {
		if (!Is_Trigger_Present(text, e.Key)) continue;
		std::vector<Step> const acts = Parse_Actions_Line(e.Value);
		for (std::size_t i = 0; i < acts.size(); ++i) {
			Step const & s = acts[i];
			if (s.Slot.size() < 3 || Parse_Atoi(s.Slot[1]) != 3) continue;
			std::string_view const p1 = s.Slot[2];
			int val = 0;
			if (Parse_Int_Strict(p1, val) && val == -1) continue;
			bool const hit = (p1.size() < 3)
				? (tag_nums.find(Parse_Atoi(p1)) != tag_nums.end())
				: (tag_lows.find(To_Lower(p1)) != tag_lows.end());
			if (hit) out.push_back(Reference{Reference::By::TRIGGER_ACTION, e.Key, {}, static_cast<int>(i)});
		}
	}

	// Teams.
	std::unordered_set<std::string> seen_teams;
	for (MapText::Entry const & e : text.Entries("TeamTypes")) {
		if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
		if (auto t = text.Get(e.Value, "Tag"); t.has_value() && tag_lows.find(To_Lower(*t)) != tag_lows.end()) {
			out.push_back(Reference{Reference::By::TEAM, e.Value, {}, -1});
		}
	}

	// Cells.
	for (MapText::Entry const & e : text.Entries("CellTags")) {
		if (tag_lows.find(To_Lower(e.Value)) != tag_lows.end()) {
			out.push_back(Reference{Reference::By::CELL, e.Key, {}, -1});
		}
	}

	// Objects.
	bool const two_cell = New_INI_Format(text) >= 4;
	for (ObjectSpec const & spec : OBJECT_SPECS) {
		std::size_t const tag_slot = static_cast<std::size_t>(two_cell ? spec.TagSlotNew : spec.TagSlotOld);
		for (MapText::Entry const & e : text.Entries(spec.Section)) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (spans.size() <= tag_slot) continue;
			std::string_view const tok = Trim_View(Slice(e.Value, spans[tag_slot]));
			if (tag_lows.find(To_Lower(tok)) != tag_lows.end()) {
				out.push_back(Reference{Reference::By::OBJECT, e.Key, spec.Section, -1});
			}
		}
	}
}

} // namespace

void Remap_Numbers(
	MapText::Document & text,
	Base const & under,
	Kind kind,
	std::vector<std::string> const & old_list,
	std::vector<std::string> const & new_list)
{
	std::unordered_map<int, int> const idx_map = Build_Index_Map(old_list, new_list);
	if (!Map_Has_Changes(idx_map)) return;

	if (kind == Kind::TEAM) {
		// Script line 18 (Change team, Value::TEAM).
		Rewrite_Scripts(text, [&](Step & step) {
			MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind != MapCatalog::Value::TEAM) continue;
				std::size_t const sl = static_cast<std::size_t>(p.Slot);
				if (sl >= step.Slot.size()) continue;
				int old_num = -1;
				if (!Parse_Int_Strict(step.Slot[sl], old_num)) continue;
				auto const it = idx_map.find(old_num);
				if (it == idx_map.end() || it->second == old_num) continue;
				// -1 is harmless in TeamClass::TMission_TEAMCHANGE (team.cpp:2923).
				step.Slot[sl] = std::to_string(it->second);
				changed = true;
			}
			return changed;
		});

		// Trigger [Actions]: short (<3 char) team indices for code 1 or 4.
		Rewrite_Actions(text, [&](Step & step) {
			if (step.Slot.size() < 3) return false;
			int const code = Parse_Atoi(step.Slot[1]);
			if (code != 1 && code != 4) return false;
			std::string_view const p1 = step.Slot[2];
			int old_num = -1;
			if (p1.size() >= 3 || !Parse_Int_Strict(p1, old_num) || old_num < 0) return false;
			auto const it = idx_map.find(old_num);
			if (it == idx_map.end() || it->second == old_num) return false;
			if (it->second < 0) {
				Clear_Action_Code_Ref(step, code);
			} else if (it->second >= 100 && static_cast<std::size_t>(it->second) < new_list.size()) {
				// 3+ digits would trigger Find_Or_Make in taction.cpp:529; write IniName instead.
				step.Slot[2] = new_list[static_cast<std::size_t>(it->second)];
			} else {
				step.Slot[2] = std::to_string(it->second);
			}
			return true;
		});
		return;
	}

	if (kind == Kind::SCRIPT) {
		// Script line 17 (Change script, Value::SCRIPT).
		Rewrite_Scripts(text, [&](Step & step) {
			MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind != MapCatalog::Value::SCRIPT) continue;
				std::size_t const sl = static_cast<std::size_t>(p.Slot);
				if (sl >= step.Slot.size()) continue;
				int old_num = -1;
				if (!Parse_Int_Strict(step.Slot[sl], old_num)) continue;
				auto const it = idx_map.find(old_num);
				if (it == idx_map.end() || it->second == old_num) continue;
				// -1 is harmless in TeamClass::TMission_SCRIPT (team.cpp:2961).
				step.Slot[sl] = std::to_string(it->second);
				changed = true;
			}
			return changed;
		});
		return;
	}

	if (kind == Kind::TRIGGER || kind == Kind::TAG) {
		int const wanted_code = (kind == Kind::TRIGGER) ? 2 : 3;
		Rewrite_Actions(text, [&](Step & step) {
			if (step.Slot.size() < 3) return false;
			if (Parse_Atoi(step.Slot[1]) != wanted_code) return false;
			std::string_view const p1 = step.Slot[2];
			int old_num = -1;
			if (p1.size() >= 3 || !Parse_Int_Strict(p1, old_num) || old_num < 0) return false;
			auto const it = idx_map.find(old_num);
			if (it == idx_map.end() || it->second == old_num) return false;
			if (it->second < 0) {
				Clear_Action_Code_Ref(step, wanted_code);
			} else if (it->second >= 100 && static_cast<std::size_t>(it->second) < new_list.size()) {
				step.Slot[2] = new_list[static_cast<std::size_t>(it->second)];
			} else {
				step.Slot[2] = std::to_string(it->second);
			}
			return true;
		});
		return;
	}

	if (kind == Kind::HOUSE) {
		auto remap_house_slot = [&](Step & step, MapCatalog::Param const & p) {
			std::size_t const sl = static_cast<std::size_t>(p.Slot);
			if (sl >= step.Slot.size()) return false;
			int old_num = -1;
			if (!Parse_Int_Strict(step.Slot[sl], old_num) || old_num < 0 || Is_Spawn_House_Number(old_num)) return false;
			auto const it = idx_map.find(old_num);
			if (it == idx_map.end() || it->second == old_num) return false;
			step.Slot[sl] = std::to_string(it->second < 0 && p.AnyHouse ? HOUSE_GONE : it->second);
			return true;
		};

		Rewrite_Events(text, [&](Step & step) {
			if (step.Slot.size() < 3 || Parse_Atoi(step.Slot[1]) != 0) return false;
			MapCatalog::Entry const * entry = MapCatalog::Event(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind == MapCatalog::Value::HOUSE && remap_house_slot(step, p)) changed = true;
			}
			return changed;
		});

		Rewrite_Actions(text, [&](Step & step) {
			if (step.Slot.size() < 3 || Parse_Atoi(step.Slot[1]) != 0) return false;
			MapCatalog::Entry const * entry = MapCatalog::Action(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind == MapCatalog::Value::HOUSE && remap_house_slot(step, p)) changed = true;
			}
			return changed;
		});

		Rewrite_Scripts(text, [&](Step & step) {
			MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind == MapCatalog::Value::HOUSE && remap_house_slot(step, p)) changed = true;
			}
			return changed;
		});

		for (std::string const & hsec : Map_House_Names(text, under)) {
			auto const acts = text.Get(hsec, "ActsLike");
			if (!acts.has_value()) continue;
			int const old_num = Parse_Ini_Int(*acts, -1);
			if (old_num < 0 || Is_Spawn_House_Number(old_num)) continue;
			auto const it = idx_map.find(old_num);
			if (it == idx_map.end() || it->second == old_num) continue;
			text.Set(hsec, "ActsLike", std::to_string(it->second));
		}
	}
}

} // namespace Detail

using namespace Detail;

// --- Map::References ---

std::vector<Reference> Map::References(Kind kind, std::string_view id) const
{
	std::vector<Reference> out;
	if (id.empty()) return out;

	switch (kind) {
	case Kind::TRIGGER: {
		int const trig_num = Number(Kind::TRIGGER, id);

		// Linked triggers.
		for (MapText::Entry const & e : Text.Entries("Triggers")) {
			ParsedTrigger const pt = Parse_Trigger_Line(e.Key, e.Value);
			if (!pt.Value.Linked.empty() && Equals_CI(pt.Value.Linked, id)) {
				out.push_back(Reference{Reference::By::TRIGGER_LINK, e.Key, {}, -1});
			}
		}

		// Trigger actions targeting this trigger (code=2).
		for (MapText::Entry const & e : Text.Entries("Actions")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const acts = Parse_Actions_Line(e.Value);
			for (std::size_t i = 0; i < acts.size(); ++i) {
				if (Action_Matches_Code_Ref(acts[i], 2, 2, id, trig_num)) {
					out.push_back(Reference{Reference::By::TRIGGER_ACTION, e.Key, {}, static_cast<int>(i)});
				}
			}
		}

		// Tags attached to this trigger, plus everything attached to those tags.
		std::unordered_set<std::string> tag_lows;
		std::unordered_set<int> tag_nums;
		auto const tag_entries = Text.Entries("Tags");
		for (std::size_t i = 0; i < tag_entries.size(); ++i) {
			ParsedTag const pt = Parse_Tag_Line(tag_entries[i].Key, tag_entries[i].Value);
			if (!pt.Value.Trigger.empty() && Equals_CI(pt.Value.Trigger, id)) {
				out.push_back(Reference{Reference::By::TAG, tag_entries[i].Key, {}, -1});
				tag_lows.insert(To_Lower(tag_entries[i].Key));
				int const tn = Number(Kind::TAG, tag_entries[i].Key);
				if (tn >= 0) tag_nums.insert(tn);
			}
		}
		Append_Tag_References(Text, tag_lows, tag_nums, out);
		break;
	}

	case Kind::TAG: {
		std::unordered_set<std::string> tag_lows{To_Lower(id)};
		std::unordered_set<int> tag_nums;
		int const tn = Number(Kind::TAG, id);
		if (tn >= 0) tag_nums.insert(tn);
		Append_Tag_References(Text, tag_lows, tag_nums, out);
		break;
	}

	case Kind::TEAM: {
		int const team_num = Number(Kind::TEAM, id);

		// Events (code=1: Team leaves map).
		for (MapText::Entry const & e : Text.Entries("Events")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const evs = Parse_Events_Line(e.Value);
			for (std::size_t i = 0; i < evs.size(); ++i) {
				if (evs[i].Slot.size() >= 3 && Parse_Atoi(evs[i].Slot[1]) == 1 && Equals_CI(evs[i].Slot[2], id)) {
					out.push_back(Reference{Reference::By::TRIGGER_EVENT, e.Key, {}, static_cast<int>(i)});
				}
			}
		}

		// Actions (code=1 or code=4).
		for (MapText::Entry const & e : Text.Entries("Actions")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const acts = Parse_Actions_Line(e.Value);
			for (std::size_t i = 0; i < acts.size(); ++i) {
				if (Action_Matches_Code_Ref(acts[i], 1, 4, id, team_num)) {
					out.push_back(Reference{Reference::By::TRIGGER_ACTION, e.Key, {}, static_cast<int>(i)});
				}
			}
		}

		// Script action 18 (Change team).
		if (team_num >= 0) {
			std::unordered_set<std::string> seen;
			for (MapText::Entry const & sc : Text.Entries("ScriptTypes")) {
				if (sc.Value.empty() || !seen.insert(To_Lower(sc.Value)).second) continue;
				std::vector<ParsedScriptStep> const steps = Parse_Script_Steps(Text, sc.Value);
				for (std::size_t i = 0; i < steps.size(); ++i) {
					MapCatalog::Entry const * entry = MapCatalog::Script_Action(steps[i].Value.Id());
					if (entry == nullptr) continue;
					for (MapCatalog::Param const & p : entry->Params) {
						if (p.Kind != MapCatalog::Value::TEAM) continue;
						int val = -1;
						if (Parse_Int_Strict(steps[i].Value.Get(static_cast<std::size_t>(p.Slot)), val) && val == team_num) {
							out.push_back(Reference{Reference::By::SCRIPT, sc.Value, {}, static_cast<int>(i)});
							break;
						}
					}
				}
			}
		}

		// AI triggers (Team1 or Team2).
		for (MapText::Entry const & e : Text.Entries("AITriggerTypes")) {
			ParsedAITrigger const pa = Parse_AITrigger_Line(e.Key, e.Value);
			if ((!pa.Value.Team.empty() && Equals_CI(pa.Value.Team, id))
				|| (!pa.Value.SecondTeam.empty() && Equals_CI(pa.Value.SecondTeam, id))) {
				out.push_back(Reference{Reference::By::AI_TRIGGER, e.Key, {}, -1});
			}
		}
		break;
	}

	case Kind::TASKFORCE: {
		std::unordered_set<std::string> seen;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || !seen.insert(To_Lower(e.Value)).second) continue;
			if (auto tf = Text.Get(e.Value, "TaskForce"); tf.has_value() && Equals_CI(*tf, id)) {
				out.push_back(Reference{Reference::By::TEAM, e.Value, {}, -1});
			}
		}
		break;
	}

	case Kind::SCRIPT: {
		int const sc_num = Number(Kind::SCRIPT, id);

		std::unordered_set<std::string> seen_teams;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
			if (auto sc = Text.Get(e.Value, "Script"); sc.has_value() && Equals_CI(*sc, id)) {
				out.push_back(Reference{Reference::By::TEAM, e.Value, {}, -1});
			}
		}

		if (sc_num >= 0) {
			std::unordered_set<std::string> seen_sc;
			for (MapText::Entry const & sc : Text.Entries("ScriptTypes")) {
				if (sc.Value.empty() || !seen_sc.insert(To_Lower(sc.Value)).second) continue;
				std::vector<ParsedScriptStep> const steps = Parse_Script_Steps(Text, sc.Value);
				for (std::size_t i = 0; i < steps.size(); ++i) {
					MapCatalog::Entry const * entry = MapCatalog::Script_Action(steps[i].Value.Id());
					if (entry == nullptr) continue;
					for (MapCatalog::Param const & p : entry->Params) {
						if (p.Kind != MapCatalog::Value::SCRIPT) continue;
						int val = -1;
						if (Parse_Int_Strict(steps[i].Value.Get(static_cast<std::size_t>(p.Slot)), val) && val == sc_num) {
							out.push_back(Reference{Reference::By::SCRIPT, sc.Value, {}, static_cast<int>(i)});
							break;
						}
					}
				}
			}
		}
		break;
	}

	case Kind::AI_TRIGGER:
		break;

	case Kind::VARIABLE: {
		int const var_idx = Parse_Var_Index(id);
		if (var_idx < 0) break;

		for (MapText::Entry const & e : Text.Entries("Events")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const evs = Parse_Events_Line(e.Value);
			for (std::size_t i = 0; i < evs.size(); ++i) {
				if (evs[i].Slot.size() < 3) continue;
				int const code = Parse_Atoi(evs[i].Slot[1]);
				if (code != 0 && code != 3 && code != 4) continue;
				MapCatalog::Entry const * entry = MapCatalog::Event(evs[i].Id());
				if (entry == nullptr) continue;
				for (MapCatalog::Param const & p : entry->Params) {
					if (p.Kind != MapCatalog::Value::LOCAL) continue;
					int val = -1;
					if (Parse_Int_Strict(evs[i].Get(static_cast<std::size_t>(p.Slot)), val) && val == var_idx) {
						out.push_back(Reference{Reference::By::TRIGGER_EVENT, e.Key, {}, static_cast<int>(i)});
						break;
					}
				}
			}
		}

		for (MapText::Entry const & e : Text.Entries("Actions")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const acts = Parse_Actions_Line(e.Value);
			for (std::size_t i = 0; i < acts.size(); ++i) {
				if (acts[i].Slot.size() < 3 || Parse_Atoi(acts[i].Slot[1]) != 0) continue;
				MapCatalog::Entry const * entry = MapCatalog::Action(acts[i].Id());
				if (entry == nullptr) continue;
				for (MapCatalog::Param const & p : entry->Params) {
					if (p.Kind != MapCatalog::Value::LOCAL) continue;
					int val = -1;
					if (Parse_Int_Strict(acts[i].Get(static_cast<std::size_t>(p.Slot)), val) && val == var_idx) {
						out.push_back(Reference{Reference::By::TRIGGER_ACTION, e.Key, {}, static_cast<int>(i)});
						break;
					}
				}
			}
		}

		std::unordered_set<std::string> seen_sc;
		for (MapText::Entry const & sc : Text.Entries("ScriptTypes")) {
			if (sc.Value.empty() || !seen_sc.insert(To_Lower(sc.Value)).second) continue;
			std::vector<ParsedScriptStep> const steps = Parse_Script_Steps(Text, sc.Value);
			for (std::size_t i = 0; i < steps.size(); ++i) {
				MapCatalog::Entry const * entry = MapCatalog::Script_Action(steps[i].Value.Id());
				if (entry == nullptr) continue;
				for (MapCatalog::Param const & p : entry->Params) {
					if (p.Kind != MapCatalog::Value::LOCAL) continue;
					int val = -1;
					if (Parse_Int_Strict(steps[i].Value.Get(static_cast<std::size_t>(p.Slot)), val) && val == var_idx) {
						out.push_back(Reference{Reference::By::SCRIPT, sc.Value, {}, static_cast<int>(i)});
						break;
					}
				}
			}
		}
		break;
	}

	case Kind::HOUSE: {
		int const house_num = Number(Kind::HOUSE, id);
		bool const valid_num = (house_num >= 0 && !Is_Spawn_House_Number(house_num));

		// Trigger owner.
		for (MapText::Entry const & e : Text.Entries("Triggers")) {
			ParsedTrigger const pt = Parse_Trigger_Line(e.Key, e.Value);
			if (!pt.Value.House.empty() && Equals_CI(pt.Value.House, id)) {
				out.push_back(Reference{Reference::By::TRIGGER_HOUSE, e.Key, {}, -1});
			}
		}

		if (valid_num) {
			for (MapText::Entry const & e : Text.Entries("Events")) {
				if (!Is_Trigger_Present(Text, e.Key)) continue;
				std::vector<Step> const evs = Parse_Events_Line(e.Value);
				for (std::size_t i = 0; i < evs.size(); ++i) {
					if (evs[i].Slot.size() < 3 || Parse_Atoi(evs[i].Slot[1]) != 0) continue;
					MapCatalog::Entry const * entry = MapCatalog::Event(evs[i].Id());
					if (entry == nullptr) continue;
					for (MapCatalog::Param const & p : entry->Params) {
						if (p.Kind != MapCatalog::Value::HOUSE) continue;
						int val = -1;
						if (Parse_Int_Strict(evs[i].Get(static_cast<std::size_t>(p.Slot)), val) && val == house_num) {
							out.push_back(Reference{Reference::By::TRIGGER_EVENT, e.Key, {}, static_cast<int>(i)});
							break;
						}
					}
				}
			}

			for (MapText::Entry const & e : Text.Entries("Actions")) {
				if (!Is_Trigger_Present(Text, e.Key)) continue;
				std::vector<Step> const acts = Parse_Actions_Line(e.Value);
				for (std::size_t i = 0; i < acts.size(); ++i) {
					if (acts[i].Slot.size() < 3 || Parse_Atoi(acts[i].Slot[1]) != 0) continue;
					MapCatalog::Entry const * entry = MapCatalog::Action(acts[i].Id());
					if (entry == nullptr) continue;
					for (MapCatalog::Param const & p : entry->Params) {
						if (p.Kind != MapCatalog::Value::HOUSE) continue;
						int val = -1;
						if (Parse_Int_Strict(acts[i].Get(static_cast<std::size_t>(p.Slot)), val) && val == house_num) {
							out.push_back(Reference{Reference::By::TRIGGER_ACTION, e.Key, {}, static_cast<int>(i)});
							break;
						}
					}
				}
			}

			std::unordered_set<std::string> seen_sc;
			for (MapText::Entry const & sc : Text.Entries("ScriptTypes")) {
				if (sc.Value.empty() || !seen_sc.insert(To_Lower(sc.Value)).second) continue;
				std::vector<ParsedScriptStep> const steps = Parse_Script_Steps(Text, sc.Value);
				for (std::size_t i = 0; i < steps.size(); ++i) {
					MapCatalog::Entry const * entry = MapCatalog::Script_Action(steps[i].Value.Id());
					if (entry == nullptr) continue;
					for (MapCatalog::Param const & p : entry->Params) {
						if (p.Kind != MapCatalog::Value::HOUSE) continue;
						int val = -1;
						if (Parse_Int_Strict(steps[i].Value.Get(static_cast<std::size_t>(p.Slot)), val) && val == house_num) {
							out.push_back(Reference{Reference::By::SCRIPT, sc.Value, {}, static_cast<int>(i)});
							break;
						}
					}
				}
			}
		}

		// Teams.
		std::unordered_set<std::string> seen_teams;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
			if (auto h = Text.Get(e.Value, "House"); h.has_value() && Equals_CI(*h, id)) {
				out.push_back(Reference{Reference::By::TEAM, e.Value, {}, -1});
			}
		}

		// AI triggers.
		for (MapText::Entry const & e : Text.Entries("AITriggerTypes")) {
			ParsedAITrigger const pa = Parse_AITrigger_Line(e.Key, e.Value);
			if (Equals_CI(pa.Value.House, id)) {
				out.push_back(Reference{Reference::By::AI_TRIGGER, e.Key, {}, -1});
			}
		}

		// Objects.
		for (ObjectSpec const & spec : OBJECT_SPECS) {
			for (MapText::Entry const & e : Text.Entries(spec.Section)) {
				std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
				if (spans.empty()) continue;
				if (Equals_CI(Trim_View(Slice(e.Value, spans[0])), id)) {
					out.push_back(Reference{Reference::By::OBJECT, e.Key, spec.Section, -1});
				}
			}
		}

		// Other houses (Allies or ActsLike).
		for (std::string const & hsec : Map_House_Names(Text, Under)) {
			if (Equals_CI(hsec, id)) continue;
			bool hit = false;
			if (auto allies = Text.Get(hsec, "Allies")) {
				for (TokenSpan sp : Split_Strtok(*allies)) {
					if (Equals_CI(Trim_View(Slice(*allies, sp)), id)) {
						hit = true;
						break;
					}
				}
			}
			if (!hit && valid_num) {
				if (auto acts = Text.Get(hsec, "ActsLike"); acts.has_value() && Parse_Ini_Int(*acts, -1) == house_num) {
					hit = true;
				}
			}
			if (hit) out.push_back(Reference{Reference::By::HOUSE, hsec, {}, -1});
		}
		break;
	}

	case Kind::WAYPOINT: {
		std::string buf(id);
		int const wp_num = WaypointName::Entry_Number(buf.c_str());
		if (wp_num < 0) break;

		// Events (event 34: Comes near waypoint).
		for (MapText::Entry const & e : Text.Entries("Events")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const evs = Parse_Events_Line(e.Value);
			for (std::size_t i = 0; i < evs.size(); ++i) {
				if (evs[i].Slot.size() < 3 || Parse_Atoi(evs[i].Slot[1]) != 0) continue;
				MapCatalog::Entry const * entry = MapCatalog::Event(evs[i].Id());
				if (entry == nullptr) continue;
				for (MapCatalog::Param const & p : entry->Params) {
					if (p.Kind != MapCatalog::Value::WAYPOINT) continue;
					int val = -1;
					if (Parse_Int_Strict(evs[i].Get(static_cast<std::size_t>(p.Slot)), val) && val == wp_num) {
						out.push_back(Reference{Reference::By::TRIGGER_EVENT, e.Key, {}, static_cast<int>(i)});
						break;
					}
				}
			}
		}

		// Actions (numeric WAYPOINT in slot 2 or letter WAYPOINT_LETTER in slot 7).
		for (MapText::Entry const & e : Text.Entries("Actions")) {
			if (!Is_Trigger_Present(Text, e.Key)) continue;
			std::vector<Step> const acts = Parse_Actions_Line(e.Value);
			for (std::size_t i = 0; i < acts.size(); ++i) {
				if (acts[i].Slot.size() < 8) continue;
				int const code = Parse_Atoi(acts[i].Slot[1]);
				MapCatalog::Entry const * entry = MapCatalog::Action(acts[i].Id());
				if (entry == nullptr) continue;
				bool hit = false;
				for (MapCatalog::Param const & p : entry->Params) {
					if (p.Kind == MapCatalog::Value::WAYPOINT && code == 0) {
						int val = -1;
						if (Parse_Int_Strict(acts[i].Get(static_cast<std::size_t>(p.Slot)), val) && val == wp_num) {
							hit = true;
							break;
						}
					} else if (p.Kind == MapCatalog::Value::WAYPOINT_LETTER && code != 4) {
						std::string const letters = acts[i].Get(static_cast<std::size_t>(p.Slot));
						if (WaypointName::To_Number(letters.c_str()) == wp_num) {
							hit = true;
							break;
						}
					}
				}
				if (hit) out.push_back(Reference{Reference::By::TRIGGER_ACTION, e.Key, {}, static_cast<int>(i)});
			}
		}

		// Scripts (1, 3, 15, 16).
		std::unordered_set<std::string> seen_sc;
		for (MapText::Entry const & sc : Text.Entries("ScriptTypes")) {
			if (sc.Value.empty() || !seen_sc.insert(To_Lower(sc.Value)).second) continue;
			std::vector<ParsedScriptStep> const steps = Parse_Script_Steps(Text, sc.Value);
			for (std::size_t i = 0; i < steps.size(); ++i) {
				MapCatalog::Entry const * entry = MapCatalog::Script_Action(steps[i].Value.Id());
				if (entry == nullptr) continue;
				for (MapCatalog::Param const & p : entry->Params) {
					if (p.Kind != MapCatalog::Value::WAYPOINT) continue;
					int val = -1;
					if (Parse_Int_Strict(steps[i].Value.Get(static_cast<std::size_t>(p.Slot)), val) && val == wp_num) {
						out.push_back(Reference{Reference::By::SCRIPT, sc.Value, {}, static_cast<int>(i)});
						break;
					}
				}
			}
		}

		// Teams (Waypoint=).
		std::unordered_set<std::string> seen_teams;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
			if (auto wp = Text.Get(e.Value, "Waypoint"); wp.has_value() && WaypointName::To_Number(wp->c_str()) == wp_num) {
				out.push_back(Reference{Reference::By::TEAM, e.Value, {}, -1});
			}
		}
		break;
	}
	}

	return out;
}

// --- Map::Rename ---

bool Map::Rename(Kind kind, std::string_view id, std::string_view name)
{
	if (id.empty()) return false;

	switch (kind) {
	case Kind::TRIGGER: {
		auto t = Get_Trigger(id);
		if (!t.has_value()) return false;
		t->Name.assign(name);
		return Put(*t);
	}
	case Kind::TAG: {
		auto t = Get_Tag(id);
		if (!t.has_value()) return false;
		t->Name.assign(name);
		return Put(*t);
	}
	case Kind::TEAM: {
		if (name.empty() || name.size() > MAX_NAME || !Valid_Ini_Value(name)) return false;
		return Set_Field(Kind::TEAM, id, "Name", name);
	}
	case Kind::TASKFORCE: {
		auto tf = Get_TaskForce(id);
		if (!tf.has_value()) return false;
		tf->Name.assign(name);
		return Put(*tf);
	}
	case Kind::SCRIPT: {
		auto sc = Get_Script(id);
		if (!sc.has_value()) return false;
		sc->Name.assign(name);
		return Put(*sc);
	}
	case Kind::AI_TRIGGER: {
		auto a = Get_AITrigger(id);
		if (!a.has_value()) return false;
		a->Name.assign(name);
		return Put(*a);
	}
	case Kind::VARIABLE: {
		int const idx = Parse_Var_Index(id);
		auto v = Get_Variable(idx);
		if (!v.has_value()) return false;
		v->Name.assign(name);
		return Put(*v);
	}
	case Kind::HOUSE: {
		if (Contains_CI(Under.Houses, id)) return false;
		auto const old_name_opt = Find_List_Value_CI(Text, "Houses", id);
		if (!old_name_opt.has_value()) return false;
		std::string const old_name = *old_name_opt;
		if (!Valid_House_Name(name)) return false;
		if (old_name == name) return true;

		bool const case_only = Equals_CI(old_name, name);
		if (!case_only) {
			if (Contains_CI(Under.Houses, name)) return false;
			if (Find_List_Value_CI(Text, "Houses", name).has_value()) return false;
			if (Find_Section_CI(Text, name).has_value()) return false;
		}

		// 1. [Houses] list.
		for (MapText::Entry const & e : Text.Entries("Houses")) {
			if (Equals_CI(e.Value, old_name)) {
				Text.Set("Houses", e.Key, name);
			}
		}

		// 2. The house's own section.
		if (auto const old_sec = Find_Section_CI(Text, old_name); old_sec.has_value() && *old_sec != name) {
			std::vector<MapText::Entry> const entries = Text.Entries(*old_sec);
			Text.Remove_Section(*old_sec);
			for (MapText::Entry const & e : entries) {
				Text.Set(name, e.Key, e.Value);
			}
		}

		// 3. Allies lists in all house sections (not [Spawn..]).
		Update_Allies_For_House(Text, Under, old_name, name);

		// 4. [Basic] Player.
		if (auto p = Text.Get("Basic", "Player"); p.has_value() && Equals_CI(*p, old_name)) {
			Text.Set("Basic", "Player", name);
		}

		// 5. Triggers.
		for (MapText::Entry const & e : Text.Entries("Triggers")) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (spans.empty()) continue;
			if (Equals_CI(Trim_View(Slice(e.Value, spans[0])), old_name)) {
				Text.Set("Triggers", e.Key, Replace_Span(e.Value, spans[0], name));
			}
		}

		// 6. Teams.
		std::unordered_set<std::string> seen_teams;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
			if (auto h = Text.Get(e.Value, "House"); h.has_value() && Equals_CI(*h, old_name)) {
				Text.Set(e.Value, "House", name);
			}
		}

		// 7. [AITriggerTypes].
		for (MapText::Entry const & e : Text.Entries("AITriggerTypes")) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (spans.size() < 3) continue;
			if (Equals_CI(Trim_View(Slice(e.Value, spans[2])), old_name)) {
				Text.Set("AITriggerTypes", e.Key, Replace_Span(e.Value, spans[2], name));
			}
		}

		// 8. All objects (Units, Infantry, Aircraft, Structures; Terrain has no house).
		for (ObjectSpec const & spec : OBJECT_SPECS) {
			for (MapText::Entry const & e : Text.Entries(spec.Section)) {
				std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
				if (spans.empty()) continue;
				if (Equals_CI(Trim_View(Slice(e.Value, spans[0])), old_name)) {
					Text.Set(spec.Section, e.Key, Replace_Span(e.Value, spans[0], name));
				}
			}
		}
		return true;
	}
	case Kind::WAYPOINT:
		return false;
	}
	return false;
}

// --- Map::Remove / Map::Remove_Waypoint ---

bool Map::Remove_Waypoint(int number)
{
	if (number < 0 || number >= WaypointName::COUNT) return false;
	if (!Get_Waypoint(number).has_value()) return false;

	Text.Remove("Waypoints", std::to_string(number));

	// Events: event 34 (Comes near waypoint).
	Rewrite_Events(Text, [&](Step & step) {
		if (step.Slot.size() < 3 || Parse_Atoi(step.Slot[1]) != 0) return false;
		MapCatalog::Entry const * entry = MapCatalog::Event(step.Id());
		if (entry == nullptr) return false;
		bool changed = false;
		for (MapCatalog::Param const & p : entry->Params) {
			if (p.Kind != MapCatalog::Value::WAYPOINT) continue;
			std::size_t const sl = static_cast<std::size_t>(p.Slot);
			int val = -1;
			if (sl < step.Slot.size() && Parse_Int_Strict(step.Slot[sl], val) && val == number) {
				step.Slot[sl] = "-1";
				changed = true;
			}
		}
		return changed;
	});

	// Actions: numeric WAYPOINT -> "-1", letter WAYPOINT_LETTER -> "0" (Waypoint_From_Name("0") == -1).
	Rewrite_Actions(Text, [&](Step & step) {
		if (step.Slot.size() < 8) return false;
		int const code = Parse_Atoi(step.Slot[1]);
		MapCatalog::Entry const * entry = MapCatalog::Action(step.Id());
		if (entry == nullptr) return false;
		bool changed = false;
		for (MapCatalog::Param const & p : entry->Params) {
			std::size_t const sl = static_cast<std::size_t>(p.Slot);
			if (sl >= step.Slot.size()) continue;
			if (p.Kind == MapCatalog::Value::WAYPOINT && code == 0) {
				int val = -1;
				if (Parse_Int_Strict(step.Slot[sl], val) && val == number) {
					step.Slot[sl] = "-1";
					changed = true;
				}
			} else if (p.Kind == MapCatalog::Value::WAYPOINT_LETTER && code != 4) {
				if (WaypointName::To_Number(step.Slot[sl].c_str()) == number) {
					step.Slot[sl] = "0";
					changed = true;
				}
			}
		}
		return changed;
	});

	// Scripts: 1, 3, 15, 16 -> "-1".
	Rewrite_Scripts(Text, [&](Step & step) {
		MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
		if (entry == nullptr) return false;
		bool changed = false;
		for (MapCatalog::Param const & p : entry->Params) {
			if (p.Kind != MapCatalog::Value::WAYPOINT) continue;
			std::size_t const sl = static_cast<std::size_t>(p.Slot);
			int val = -1;
			if (sl < step.Slot.size() && Parse_Int_Strict(step.Slot[sl], val) && val == number) {
				step.Slot[sl] = "-1";
				changed = true;
			}
		}
		return changed;
	});

	// Teams: remove Waypoint key (teamtype.cpp:824 + waypoint.cpp:36).
	std::unordered_set<std::string> seen_teams;
	for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
		if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
		if (auto wp = Text.Get(e.Value, "Waypoint"); wp.has_value() && WaypointName::To_Number(wp->c_str()) == number) {
			Text.Remove(e.Value, "Waypoint");
		}
	}
	return true;
}

bool Map::Remove(Kind kind, std::string_view id)
{
	if (id.empty()) return false;

	switch (kind) {
	case Kind::TRIGGER: {
		auto const canon = Find_Key_CI(Text, "Triggers", id);
		if (!canon.has_value()) return false;
		std::string const tid = *canon;

		std::vector<std::string> const old_trigs = Engine_List(Text, Under, Kind::TRIGGER);
		std::vector<std::string> const old_tags = Engine_List(Text, Under, Kind::TAG);
		int const old_trig_num = Number(Kind::TRIGGER, tid);

		// Collect tags belonging to this trigger.
		std::unordered_set<std::string> tag_lows;
		std::unordered_set<int> tag_nums;
		std::vector<std::string> tag_keys;
		for (MapText::Entry const & e : Text.Entries("Tags")) {
			ParsedTag const pt = Parse_Tag_Line(e.Key, e.Value);
			if (!pt.Value.Trigger.empty() && Equals_CI(pt.Value.Trigger, tid)) {
				tag_keys.push_back(e.Key);
				tag_lows.insert(To_Lower(e.Key));
				int const tn = Number(Kind::TAG, e.Key);
				if (tn >= 0) tag_nums.insert(tn);
			}
		}

		// Remove the trigger itself.
		Text.Remove("Triggers", tid);
		if (auto ek = Find_Key_CI(Text, "Events", tid)) Text.Remove("Events", *ek);
		if (auto ak = Find_Key_CI(Text, "Actions", tid)) Text.Remove("Actions", *ak);

		// Remove its tags and free everything attached to them.
		for (std::string const & tk : tag_keys) Text.Remove("Tags", tk);
		Clear_Tags_References(Text, tag_lows, tag_nums);

		// Clear Linked on other triggers.
		for (MapText::Entry const & e : Text.Entries("Triggers")) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (spans.size() >= 2 && Equals_CI(Trim_View(Slice(e.Value, spans[1])), tid)) {
				Text.Set("Triggers", e.Key, Replace_Span(e.Value, spans[1], "<none>"));
			}
		}

		// Clear Trigger actions referencing this trigger by name (numbers handled by Remap_Numbers too).
		Rewrite_Actions(Text, [&](Step & step) {
			if (!Action_Matches_Code_Ref(step, 2, 2, tid, old_trig_num)) return false;
			Clear_Action_Code_Ref(step, 2);
			return true;
		});

		Remap_Numbers(Text, Under, Kind::TRIGGER, old_trigs, Engine_List(Text, Under, Kind::TRIGGER));
		Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
		return true;
	}

	case Kind::TAG: {
		auto const canon = Find_Key_CI(Text, "Tags", id);
		if (!canon.has_value()) return false;
		std::string const tag_id = *canon;

		std::vector<std::string> const old_tags = Engine_List(Text, Under, Kind::TAG);
		std::unordered_set<std::string> tag_lows{To_Lower(tag_id)};
		std::unordered_set<int> tag_nums;
		int const tn = Number(Kind::TAG, tag_id);
		if (tn >= 0) tag_nums.insert(tn);

		Text.Remove("Tags", tag_id);
		Clear_Tags_References(Text, tag_lows, tag_nums);
		Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
		return true;
	}

	case Kind::TEAM: {
		auto const canon = Find_List_Value_CI(Text, "TeamTypes", id);
		if (!canon.has_value()) return false;
		std::string const tid = *canon;

		std::vector<std::string> const old_list = Engine_List(Text, Under, Kind::TEAM);
		std::vector<std::string> const old_scripts = Engine_List(Text, Under, Kind::SCRIPT);
		std::vector<std::string> const old_houses = Engine_List(Text, Under, Kind::HOUSE);
		std::vector<std::string> const old_tags = Engine_List(Text, Under, Kind::TAG);
		int const old_num = Number(Kind::TEAM, tid);
		bool const still_in_base = Is_In_Base(Under, Kind::TEAM, tid);

		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (Equals_CI(e.Value, tid)) Text.Remove("TeamTypes", e.Key);
		}
		if (auto sec = Find_Section_CI(Text, tid)) Text.Remove_Section(*sec);

		if (!still_in_base) {
			// Events (code=1 -> code=0, val=0 per tevent.cpp:627-633).
			Rewrite_Events(Text, [&](Step & step) {
				if (step.Slot.size() >= 3 && Parse_Atoi(step.Slot[1]) == 1 && Equals_CI(step.Slot[2], tid)) {
					step.Slot[1] = "0";
					step.Slot[2] = "0";
					return true;
				}
				return false;
			});

			// Actions (code=1 or code=4).
			Rewrite_Actions(Text, [&](Step & step) {
				if (!Action_Matches_Code_Ref(step, 1, 4, tid, old_num)) return false;
				Clear_Action_Code_Ref(step, Parse_Atoi(step.Slot[1]));
				return true;
			});

			// AI triggers (Team1 / Team2 -> <none>).
			for (MapText::Entry const & e : Text.Entries("AITriggerTypes")) {
				std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
				std::vector<std::string> want;
				std::vector<bool> changed;
				bool any = false;
				want.reserve(spans.size());
				changed.reserve(spans.size());
				for (std::size_t i = 0; i < spans.size(); ++i) {
					std::string_view const tok = Slice(e.Value, spans[i]);
					if ((i == 1 || i == 14) && Equals_CI(Trim_View(tok), tid)) {
						want.emplace_back("<none>");
						changed.push_back(true);
						any = true;
					} else {
						want.emplace_back(tok);
						changed.push_back(false);
					}
				}
				if (any) Text.Set("AITriggerTypes", e.Key, Patch_Line_Fields(e.Value, spans, want, changed));
			}
		}

		// Remaps script 18 (teams), script 17 (team-referenced script order), house numbers (undeclared team House=) and
		// tag numbers (team-referenced tag order).
		Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
		Remap_Numbers(Text, Under, Kind::TEAM, old_list, Engine_List(Text, Under, Kind::TEAM));
		Remap_Numbers(Text, Under, Kind::SCRIPT, old_scripts, Engine_List(Text, Under, Kind::SCRIPT));
		Remap_Numbers(Text, Under, Kind::HOUSE, old_houses, Engine_List(Text, Under, Kind::HOUSE));
		return true;
	}

	case Kind::TASKFORCE: {
		auto const canon = Find_List_Value_CI(Text, "TaskForces", id);
		if (!canon.has_value()) return false;
		std::string const tf_id = *canon;
		bool const still_in_base = Is_In_Base(Under, Kind::TASKFORCE, tf_id);

		for (MapText::Entry const & e : Text.Entries("TaskForces")) {
			if (Equals_CI(e.Value, tf_id)) Text.Remove("TaskForces", e.Key);
		}
		if (auto sec = Find_Section_CI(Text, tf_id)) Text.Remove_Section(*sec);

		if (!still_in_base) {
			std::unordered_set<std::string> seen;
			for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
				if (e.Value.empty() || !seen.insert(To_Lower(e.Value)).second) continue;
				if (auto tf = Text.Get(e.Value, "TaskForce"); tf.has_value() && Equals_CI(*tf, tf_id)) {
					Text.Remove(e.Value, "TaskForce");
				}
			}
		}
		return true;
	}

	case Kind::SCRIPT: {
		auto const canon = Find_List_Value_CI(Text, "ScriptTypes", id);
		if (!canon.has_value()) return false;
		std::string const sc_id = *canon;

		std::vector<std::string> const old_list = Engine_List(Text, Under, Kind::SCRIPT);
		bool const still_in_base = Is_In_Base(Under, Kind::SCRIPT, sc_id);

		for (MapText::Entry const & e : Text.Entries("ScriptTypes")) {
			if (Equals_CI(e.Value, sc_id)) Text.Remove("ScriptTypes", e.Key);
		}
		if (auto sec = Find_Section_CI(Text, sc_id)) Text.Remove_Section(*sec);

		if (!still_in_base) {
			std::unordered_set<std::string> seen;
			for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
				if (e.Value.empty() || !seen.insert(To_Lower(e.Value)).second) continue;
				if (auto sc = Text.Get(e.Value, "Script"); sc.has_value() && Equals_CI(*sc, sc_id)) {
					Text.Remove(e.Value, "Script");
				}
			}
		}

		// Remaps script 17 (to -1 if removed, or new index if shifted).
		Remap_Numbers(Text, Under, Kind::SCRIPT, old_list, Engine_List(Text, Under, Kind::SCRIPT));
		return true;
	}

	case Kind::AI_TRIGGER: {
		auto const canon = Find_Key_CI(Text, "AITriggerTypes", id);
		if (!canon.has_value()) return false;
		std::string const ait_id = *canon;
		Text.Remove("AITriggerTypes", ait_id);
		if (!Is_In_Base(Under, Kind::AI_TRIGGER, ait_id)) {
			if (auto ek = Find_Key_CI(Text, "AITriggerTypesEnable", ait_id)) {
				Text.Remove("AITriggerTypesEnable", *ek);
			}
		}
		return true;
	}

	case Kind::VARIABLE: {
		int const idx = Parse_Var_Index(id);
		if (idx < 0 || !Get_Variable(idx).has_value()) return false;

		for (MapText::Entry const & e : Text.Entries("VariableNames")) {
			if (Parse_Var_Index(e.Key) == idx) Text.Remove("VariableNames", e.Key);
		}

		Rewrite_Events(Text, [&](Step & step) {
			if (step.Slot.size() < 3) return false;
			int const code = Parse_Atoi(step.Slot[1]);
			if (code != 0 && code != 3 && code != 4) return false;
			MapCatalog::Entry const * entry = MapCatalog::Event(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind != MapCatalog::Value::LOCAL) continue;
				std::size_t const sl = static_cast<std::size_t>(p.Slot);
				int val = -1;
				if (sl < step.Slot.size() && Parse_Int_Strict(step.Slot[sl], val) && val == idx) {
					step.Slot[sl] = "-1";
					changed = true;
				}
			}
			return changed;
		});

		Rewrite_Actions(Text, [&](Step & step) {
			if (step.Slot.size() < 3 || Parse_Atoi(step.Slot[1]) != 0) return false;
			MapCatalog::Entry const * entry = MapCatalog::Action(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind != MapCatalog::Value::LOCAL) continue;
				std::size_t const sl = static_cast<std::size_t>(p.Slot);
				int val = -1;
				if (sl < step.Slot.size() && Parse_Int_Strict(step.Slot[sl], val) && val == idx) {
					step.Slot[sl] = "-1";
					changed = true;
				}
			}
			return changed;
		});

		Rewrite_Scripts(Text, [&](Step & step) {
			MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
			if (entry == nullptr) return false;
			bool changed = false;
			for (MapCatalog::Param const & p : entry->Params) {
				if (p.Kind != MapCatalog::Value::LOCAL) continue;
				std::size_t const sl = static_cast<std::size_t>(p.Slot);
				int val = -1;
				if (sl < step.Slot.size() && Parse_Int_Strict(step.Slot[sl], val) && val == idx) {
					step.Slot[sl] = "-1";
					changed = true;
				}
			}
			return changed;
		});
		return true;
	}

	case Kind::HOUSE: {
		if (Contains_CI(Under.Houses, id)) return false;
		auto const house_opt = Find_List_Value_CI(Text, "Houses", id);
		if (!house_opt.has_value()) return false;
		std::string const house_name = *house_opt;

		std::vector<std::string> const old_list = Engine_List(Text, Under, Kind::HOUSE);

		for (MapText::Entry const & e : Text.Entries("Houses")) {
			if (Equals_CI(e.Value, house_name)) Text.Remove("Houses", e.Key);
		}
		if (auto sec = Find_Section_CI(Text, house_name)) Text.Remove_Section(*sec);

		// Allies lists in remaining house sections.
		Update_Allies_For_House(Text, Under, house_name, {});

		// [Basic] Player: remove key (Get_HousesType("<none>") would create a bogus house, ccini.cpp:1314).
		if (auto p = Text.Get("Basic", "Player"); p.has_value() && Equals_CI(*p, house_name)) {
			Text.Remove("Basic", "Player");
		}

		// Triggers -> <none>.
		for (MapText::Entry const & e : Text.Entries("Triggers")) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (!spans.empty() && Equals_CI(Trim_View(Slice(e.Value, spans[0])), house_name)) {
				Text.Set("Triggers", e.Key, Replace_Span(e.Value, spans[0], "<none>"));
			}
		}

		// Teams -> remove House key.
		std::unordered_set<std::string> seen_teams;
		for (MapText::Entry const & e : Text.Entries("TeamTypes")) {
			if (e.Value.empty() || !seen_teams.insert(To_Lower(e.Value)).second) continue;
			if (auto h = Text.Get(e.Value, "House"); h.has_value() && Equals_CI(*h, house_name)) {
				Text.Remove(e.Value, "House");
			}
		}

		// AI triggers -> <none>.
		for (MapText::Entry const & e : Text.Entries("AITriggerTypes")) {
			std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
			if (spans.size() >= 3 && Equals_CI(Trim_View(Slice(e.Value, spans[2])), house_name)) {
				Text.Set("AITriggerTypes", e.Key, Replace_Span(e.Value, spans[2], "<none>"));
			}
		}

		// Objects -> <none> (House_From_Name("<none>") == NULL, keeps field count intact).
		for (ObjectSpec const & spec : OBJECT_SPECS) {
			for (MapText::Entry const & e : Text.Entries(spec.Section)) {
				std::vector<TokenSpan> const spans = Split_Strtok(e.Value);
				if (!spans.empty() && Equals_CI(Trim_View(Slice(e.Value, spans[0])), house_name)) {
					Text.Set(spec.Section, e.Key, Replace_Span(e.Value, spans[0], "<none>"));
				}
			}
		}

		// Remap house numbers in events, actions, script line 20, and ActsLike.
		Remap_Numbers(Text, Under, Kind::HOUSE, old_list, Engine_List(Text, Under, Kind::HOUSE));
		return true;
	}

	case Kind::WAYPOINT: {
		std::string buf(id);
		int const num = WaypointName::Entry_Number(buf.c_str());
		return num >= 0 && Remove_Waypoint(num);
	}
	}
	return false;
}

// --- Map::Move ---

void Map::Move(Kind kind, std::string_view id, int by)
{
	if (id.empty() || by == 0) return;

	char const * section = nullptr;
	bool by_key = false;
	bool has_numbers = false;
	switch (kind) {
	case Kind::TRIGGER: section = "Triggers"; by_key = true; has_numbers = true; break;
	case Kind::TAG: section = "Tags"; by_key = true; has_numbers = true; break;
	case Kind::AI_TRIGGER: section = "AITriggerTypes"; by_key = true; has_numbers = false; break;
	case Kind::TEAM: section = "TeamTypes"; by_key = false; has_numbers = true; break;
	case Kind::TASKFORCE: section = "TaskForces"; by_key = false; has_numbers = false; break;
	case Kind::SCRIPT: section = "ScriptTypes"; by_key = false; has_numbers = true; break;
	case Kind::HOUSE: section = "Houses"; by_key = false; has_numbers = true; break;
	case Kind::VARIABLE:
	case Kind::WAYPOINT:
		return;
	}

	std::vector<MapText::Entry> const entries = Text.Entries(section);
	std::size_t const n = entries.size();
	if (n <= 1) return;

	std::size_t pos = n;
	for (std::size_t i = 0; i < n; ++i) {
		std::string_view const cand = by_key ? std::string_view(entries[i].Key) : std::string_view(entries[i].Value);
		if (Equals_CI(cand, id)) {
			pos = i;
			break;
		}
	}
	if (pos == n) return;

	long long const raw_target = static_cast<long long>(pos) + static_cast<long long>(by);
	std::size_t const target = static_cast<std::size_t>(std::clamp<long long>(raw_target, 0, static_cast<long long>(n) - 1));
	if (target == pos) return;

	std::vector<std::string> old_list;
	std::vector<std::string> old_scripts;
	std::vector<std::string> old_houses;
	std::vector<std::string> old_tags;
	if (has_numbers) old_list = Engine_List(Text, Under, kind);
	if (kind == Kind::TEAM) {
		old_scripts = Engine_List(Text, Under, Kind::SCRIPT);
		old_houses = Engine_List(Text, Under, Kind::HOUSE);
		old_tags = Engine_List(Text, Under, Kind::TAG);
	}

	std::vector<std::string> keys;
	keys.reserve(n);
	for (MapText::Entry const & e : entries) keys.push_back(e.Key);
	std::string moved = std::move(keys[pos]);
	keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(pos));
	keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(target), std::move(moved));
	Text.Reorder(section, keys);

	if (has_numbers) {
		Remap_Numbers(Text, Under, kind, old_list, Engine_List(Text, Under, kind));
	}
	if (kind == Kind::TEAM) {
		Remap_Numbers(Text, Under, Kind::SCRIPT, old_scripts, Engine_List(Text, Under, Kind::SCRIPT));
		Remap_Numbers(Text, Under, Kind::HOUSE, old_houses, Engine_List(Text, Under, Kind::HOUSE));
		Remap_Numbers(Text, Under, Kind::TAG, old_tags, Engine_List(Text, Under, Kind::TAG));
	}
}

}
