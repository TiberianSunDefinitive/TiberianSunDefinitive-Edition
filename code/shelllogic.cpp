// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shelllogic.h"

#include "keyboard.h"
#include "shelldialogs.h"
#include "win.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Outer frame and pane measures in 3840 x 2160 shell design units.
float constexpr BACK_X = 136.0f, BACK_Y = 40.0f, BACK_W = 3568.0f, BACK_H = 2080.0f;
float constexpr TABS_X = 160.0f, TABS_Y = 64.0f, TABS_W = 3520.0f, TABS_H = 76.0f;
float constexpr LIST_X = 160.0f, LIST_Y = 160.0f, LIST_W = 1040.0f, LIST_H = 1760.0f;
float constexpr TAB_X = 1224.0f, TAB_Y = 160.0f, TAB_W = 2456.0f, TAB_H = 1760.0f;
float constexpr FOOT_X = 160.0f, FOOT_Y = 1940.0f, FOOT_W = 3520.0f, FOOT_H = 104.0f;
float constexpr FOOT_BTN_Y = 1948.0f, FOOT_BTN_H = 88.0f;

int constexpr TAB_COUNT = 8;
size_t constexpr MAX_HISTORY = 40;

// Frame control IDs (< 100); tab controls start at 100.
enum FrameControlId {
	ID_TAB = 1,
	ID_FILTER = 20,
	ID_SORT = 21,
	ID_NEW = 22,
	ID_COPY = 23,
	ID_DELETE = 24,
	ID_UP = 25,
	ID_DOWN = 26,
	ID_LIST = 27,
	ID_BACK = 30,
	ID_UNDO = 31,
	ID_REDO = 32,
	ID_PROBLEMS = 33,
	ID_CLOSE = 34
};

int constexpr PICK_NEW_ITEM = -2;
int constexpr VK_MOUSE_BACK = 0x05;		// VK_XBUTTON1, if ever forwarded by WWKeyboardClass.

struct TabMemory {
	std::string SelectedId;
	ShellListState List;
	bool SortByName = false;
};

struct BackEntry {
	MapLogic::Kind Kind = MapLogic::Kind::TRIGGER;
	std::string Id;
};

struct PendingPick {
	bool Active = false;
	bool ForNewWaypoint = false;
	bool ForValueField = false;
	bool HasLine = false;
	MapLogic::Kind TabKind = MapLogic::Kind::TRIGGER;
	std::string ItemId;
	int Control = -1;
	int Arg = 0;
	MapCatalog::Value ValueKind = MapCatalog::Value::NONE;
	MapLogic::Reference::By LinePart = MapLogic::Reference::By::TAG;
	int LineIndex = -1;
};

struct LogicMemory {
	int Session = -1;
	int ActiveTab = 0;
	TabMemory Tabs[TAB_COUNT];
	std::vector<BackEntry> History;
	PendingPick Pick;
};

LogicMemory _Memory;


void Reset_Memory_If_New_Project()
{
	int const current = MapSession::Serial();
	if (_Memory.Session != current) {
		_Memory = LogicMemory{};
		_Memory.Session = current;
	}
}


int Tab_Index(MapLogic::Kind kind)
{
	switch (kind) {
		case MapLogic::Kind::TRIGGER:
		case MapLogic::Kind::TAG:        return 0;
		case MapLogic::Kind::TEAM:       return 1;
		case MapLogic::Kind::TASKFORCE:  return 2;
		case MapLogic::Kind::SCRIPT:     return 3;
		case MapLogic::Kind::AI_TRIGGER: return 4;
		case MapLogic::Kind::VARIABLE:   return 5;
		case MapLogic::Kind::HOUSE:      return 6;
		case MapLogic::Kind::WAYPOINT:   return 7;
	}
	return 0;
}


MapLogic::Kind Tab_Kind(int index)
{
	static MapLogic::Kind const KINDS[TAB_COUNT] = {
		MapLogic::Kind::TRIGGER,
		MapLogic::Kind::TEAM,
		MapLogic::Kind::TASKFORCE,
		MapLogic::Kind::SCRIPT,
		MapLogic::Kind::AI_TRIGGER,
		MapLogic::Kind::VARIABLE,
		MapLogic::Kind::HOUSE,
		MapLogic::Kind::WAYPOINT
	};
	return KINDS[std::clamp(index, 0, TAB_COUNT - 1)];
}


char const * Tab_Label(int index)
{
	static char const * const LABELS[TAB_COUNT] = {
		"Triggers", "Teams", "Task forces", "Scripts",
		"AI triggers", "Variables", "Houses", "Waypoints"
	};
	return LABELS[std::clamp(index, 0, TAB_COUNT - 1)];
}


char const * Kind_Word(MapLogic::Kind kind)
{
	switch (kind) {
		case MapLogic::Kind::TRIGGER:    return "trigger";
		case MapLogic::Kind::TAG:        return "tag";
		case MapLogic::Kind::TEAM:       return "team";
		case MapLogic::Kind::TASKFORCE:  return "task force";
		case MapLogic::Kind::SCRIPT:     return "script";
		case MapLogic::Kind::AI_TRIGGER: return "AI trigger";
		case MapLogic::Kind::VARIABLE:   return "variable";
		case MapLogic::Kind::HOUSE:      return "house";
		case MapLogic::Kind::WAYPOINT:   return "waypoint";
	}
	return "item";
}


char const * Kind_Title(MapLogic::Kind kind)
{
	switch (kind) {
		case MapLogic::Kind::TRIGGER:    return "Trigger";
		case MapLogic::Kind::TAG:        return "Tag";
		case MapLogic::Kind::TEAM:       return "Team";
		case MapLogic::Kind::TASKFORCE:  return "Task force";
		case MapLogic::Kind::SCRIPT:     return "Script";
		case MapLogic::Kind::AI_TRIGGER: return "AI trigger";
		case MapLogic::Kind::VARIABLE:   return "Variable";
		case MapLogic::Kind::HOUSE:      return "House";
		case MapLogic::Kind::WAYPOINT:   return "Waypoint";
	}
	return "Item";
}


char const * Empty_Tab_Prompt(MapLogic::Kind kind)
{
	switch (kind) {
		case MapLogic::Kind::TRIGGER:    return "No triggers yet.";
		case MapLogic::Kind::TEAM:       return "No teams yet.";
		case MapLogic::Kind::TASKFORCE:  return "No task forces yet.";
		case MapLogic::Kind::SCRIPT:     return "No scripts yet.";
		case MapLogic::Kind::AI_TRIGGER: return "No AI triggers yet.";
		case MapLogic::Kind::VARIABLE:   return "No variables yet.";
		case MapLogic::Kind::HOUSE:      return "This map has no houses of its own; battles use the players' houses.";
		case MapLogic::Kind::WAYPOINT:   return "No waypoints yet.";
		default:                         return "Nothing here yet.";
	}
}


std::string Waypoint_Role(int number)
{
	if (number >= 0 && number <= 7) return "Start " + std::to_string(number + 1);
	if (number == 98) return "Camera at start";
	if (number == 99) return "Reinforcements";
	if (number == 100) return "Reserved";
	return {};
}


bool Is_Valid_Utf8(std::string_view s)
{
	size_t i = 0;
	while (i < s.size()) {
		unsigned char const b0 = static_cast<unsigned char>(s[i]);
		if (b0 < 0x80u) {
			++i;
		} else if (b0 >= 0xC2u && b0 <= 0xDFu) {
			if (i + 1 >= s.size()) return false;
			if ((static_cast<unsigned char>(s[i + 1]) & 0xC0u) != 0x80u) return false;
			i += 2;
		} else if (b0 >= 0xE0u && b0 <= 0xEFu) {
			if (i + 2 >= s.size()) return false;
			unsigned char const b1 = static_cast<unsigned char>(s[i + 1]);
			unsigned char const b2 = static_cast<unsigned char>(s[i + 2]);
			if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return false;
			if (b0 == 0xE0u && b1 < 0xA0u) return false;
			if (b0 == 0xEDu && b1 >= 0xA0u) return false;
			i += 3;
		} else if (b0 >= 0xF0u && b0 <= 0xF4u) {
			if (i + 3 >= s.size()) return false;
			unsigned char const b1 = static_cast<unsigned char>(s[i + 1]);
			unsigned char const b2 = static_cast<unsigned char>(s[i + 2]);
			unsigned char const b3 = static_cast<unsigned char>(s[i + 3]);
			if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return false;
			if (b0 == 0xF0u && b1 < 0x90u) return false;
			if (b0 == 0xF4u && b1 >= 0x90u) return false;
			i += 4;
		} else {
			return false;
		}
	}
	return true;
}


void Append_Utf8(std::string & out, uint32_t cp)
{
	if (cp < 0x80u) {
		out.push_back(static_cast<char>(cp));
	} else if (cp < 0x800u) {
		out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	} else if (cp < 0x10000u) {
		out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	}
}


bool Case_Equal(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		unsigned char const ca = static_cast<unsigned char>(a[i]);
		unsigned char const cb = static_cast<unsigned char>(b[i]);
		if (std::tolower(ca) != std::tolower(cb)) return false;
	}
	return true;
}


bool Case_Less(std::string_view a, std::string_view b)
{
	size_t const n = std::min(a.size(), b.size());
	for (size_t i = 0; i < n; ++i) {
		int const ca = std::tolower(static_cast<unsigned char>(a[i]));
		int const cb = std::tolower(static_cast<unsigned char>(b[i]));
		if (ca != cb) return ca < cb;
	}
	return a.size() < b.size();
}


bool Parse_Int(std::string_view s, int & out)
{
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
	if (s.empty()) return false;
	std::string copy(s);
	char * end = nullptr;
	long long const v = std::strtoll(copy.c_str(), &end, 10);
	if (end == copy.c_str() || *end != '\0') return false;
	out = static_cast<int>(std::clamp<long long>(v, INT_MIN, INT_MAX));
	return true;
}


bool Parse_Bool(std::string_view s)
{
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
	if (s.empty()) return false;
	char const c = s.front();
	if (c == 'y' || c == 'Y' || c == 't' || c == 'T') return true;
	if (c == 'n' || c == 'N' || c == 'f' || c == 'F') return false;
	int n = 0;
	return Parse_Int(s, n) && n != 0;
}


bool Parse_Cell(std::string_view s, MapLogic::Place & out)
{
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
	if (s.empty()) return false;

	size_t const sep = s.find_first_of(", ");
	if (sep != std::string_view::npos) {
		std::string_view left = s.substr(0, sep);
		std::string_view right = s.substr(sep + 1);
		while (!right.empty() && (right.front() == ',' || right.front() == ' ' || right.front() == '\t')) {
			right.remove_prefix(1);
		}
		int x = -1, y = -1;
		if (Parse_Int(left, x) && Parse_Int(right, y) && x >= 0 && y >= 0 && x < 1000 && y < 1000) {
			out = {x, y};
			return true;
		}
		return false;
	}

	int packed = 0;
	if (Parse_Int(s, packed) && packed > 0) {
		out = {packed % 1000, packed / 1000};
		return true;
	}
	return false;
}


std::string Format_Float_Bits(std::string_view raw)
{
	int bits = 0;
	if (!Parse_Int(raw, bits)) return "0";
	float value = 0.0f;
	static_assert(sizeof(float) == sizeof(int));
	std::memcpy(&value, &bits, sizeof(float));
	if (!std::isfinite(value)) value = 0.0f;
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.6g", value);
	return buf;
}


bool Parse_Float_Bits(std::string_view text, std::string & raw_out)
{
	std::string copy(text);
	char * end = nullptr;
	float const value = std::strtof(copy.c_str(), &end);
	if (end == copy.c_str() || !std::isfinite(value)) return false;
	int bits = 0;
	std::memcpy(&bits, &value, sizeof(int));
	raw_out = std::to_string(bits);
	return true;
}


bool Is_Rules_House(MapLogic::Map const & map, std::string_view id)
{
	for (std::string const & h : map.Below().Houses) {
		if (Case_Equal(h, id)) return true;
	}
	return false;
}


std::string Unique_New_Name(MapLogic::Map const & map, MapLogic::Kind kind)
{
	std::string const base = std::string("New ") + Kind_Word(kind);
	std::vector<MapLogic::Row> const rows = map.List(kind);
	auto taken = [&](std::string_view candidate) {
		for (MapLogic::Row const & r : rows) {
			if (Case_Equal(r.Name, candidate) || Case_Equal(r.Id, candidate)) return true;
		}
		if (kind == MapLogic::Kind::HOUSE && Is_Rules_House(map, candidate)) return true;
		return false;
	};
	if (!taken(base)) return base;
	for (int n = 2; n < 10000; ++n) {
		std::string const candidate = base + " " + std::to_string(n);
		if (!taken(candidate)) return candidate;
	}
	return base;
}


std::string Item_Label(MapLogic::Map const & map, MapLogic::Kind kind, std::string_view id)
{
	if (id.empty()) return {};
	switch (kind) {
		case MapLogic::Kind::TRIGGER:
			if (auto t = map.Get_Trigger(id)) return t->Name.empty() ? std::string(id) : Shown_Name(t->Name);
			break;
		case MapLogic::Kind::TAG:
			if (auto g = map.Get_Tag(id)) return g->Name.empty() ? std::string(id) : Shown_Name(g->Name);
			break;
		case MapLogic::Kind::TEAM: {
			std::string const n = map.Get_Field(kind, id, "Name");
			return n.empty() ? std::string(id) : Shown_Name(n);
		}
		case MapLogic::Kind::TASKFORCE:
			if (auto f = map.Get_TaskForce(id)) return f->Name.empty() ? std::string(id) : Shown_Name(f->Name);
			break;
		case MapLogic::Kind::SCRIPT:
			if (auto s = map.Get_Script(id)) return s->Name.empty() ? std::string(id) : Shown_Name(s->Name);
			break;
		case MapLogic::Kind::AI_TRIGGER:
			if (auto a = map.Get_AITrigger(id)) return a->Name.empty() ? std::string(id) : Shown_Name(a->Name);
			break;
		case MapLogic::Kind::VARIABLE: {
			int idx = -1;
			if (Parse_Int(id, idx)) {
				if (auto v = map.Get_Variable(idx)) {
					return v->Name.empty() ? ("Variable " + std::to_string(idx)) : Shown_Name(v->Name);
				}
				return "Variable " + std::to_string(idx);
			}
			break;
		}
		case MapLogic::Kind::HOUSE:
			return Shown_Name(std::string(id));
		case MapLogic::Kind::WAYPOINT:
			return "Waypoint " + std::string(id);
	}
	return Shown_Name(std::string(id));
}


std::string Find_List_Name(MapValue::Lists const & lists, MapCatalog::Value kind, std::string_view type_id)
{
	for (MapValue::Item const & item : lists.All(kind)) {
		if (Case_Equal(item.Id, type_id)) {
			return item.Name.empty() ? Shown_Name(item.Id) : Shown_Name(item.Name);
		}
	}
	return {};
}


std::string Object_Display_Name(MapValue::Lists const & lists, MapLogic::MapObject const & obj)
{
	std::string name;
	if (obj.Section == "Structures") name = Find_List_Name(lists, MapCatalog::Value::BUILDING, obj.Type);
	else if (obj.Section == "Units") name = Find_List_Name(lists, MapCatalog::Value::UNIT, obj.Type);
	else if (obj.Section == "Infantry") name = Find_List_Name(lists, MapCatalog::Value::INFANTRY, obj.Type);
	else if (obj.Section == "Aircraft") name = Find_List_Name(lists, MapCatalog::Value::AIRCRAFT, obj.Type);
	if (name.empty()) name = Shown_Name(obj.Type);
	if (!obj.House.empty()) return Shown_Name(obj.House) + " " + name;
	return name;
}


// Deterministic internal IDs keep focus and open pickers stable across frames even if siblings appear or hide.
int Value_Internal_Base(int tab_control, int tab_arg)
{
	int const c = std::max(0, tab_control - 100) & 0x3FF;
	int const a = std::max(0, tab_arg) & 0xFF;
	return 10000 + c * 2048 + a * 8;
}


int Line_Button_Internal_Id(int tab_control, LogicPageClass::LineButton btn)
{
	int const c = std::max(0, tab_control - 100) & 0x3FF;
	return 3000000 + c * 8 + static_cast<int>(btn);
}


int Used_By_Internal_Id(int slot)
{
	return 4000000 + slot;
}


// Resolves a raw parameter/field value to a map item that Go_To can open.
bool Resolve_Jump_Target(MapLogic::Map const & map, MapCatalog::Value kind, std::string_view raw,
	MapLogic::Kind & out_kind, std::string & out_id)
{
	if (raw.empty() || Case_Equal(raw, "<none>") || Case_Equal(raw, "<all>") || Case_Equal(raw, "None")) {
		return false;
	}
	int num = -1;
	bool const is_num = Parse_Int(raw, num);

	auto resolve_id_or_num = [&](MapLogic::Kind k, bool allow_num) -> bool {
		if (map.Has(k, raw)) {
			out_kind = k;
			out_id = std::string(raw);
			return true;
		}
		if (allow_num && is_num && num >= 0) {
			std::string const by_num = map.By_Number(k, num);
			if (!by_num.empty() && map.Has(k, by_num)) {
				out_kind = k;
				out_id = by_num;
				return true;
			}
		}
		return false;
	};

	switch (kind) {
		case MapCatalog::Value::TEAM:      return resolve_id_or_num(MapLogic::Kind::TEAM, true);
		case MapCatalog::Value::TRIGGER:   return resolve_id_or_num(MapLogic::Kind::TRIGGER, true);
		case MapCatalog::Value::SCRIPT:    return resolve_id_or_num(MapLogic::Kind::SCRIPT, true);
		case MapCatalog::Value::TASKFORCE: return resolve_id_or_num(MapLogic::Kind::TASKFORCE, false);
		case MapCatalog::Value::TAG: {
			std::string tag_id;
			if (map.Has(MapLogic::Kind::TAG, raw)) {
				tag_id = std::string(raw);
			} else if (is_num && num >= 0) {
				tag_id = map.By_Number(MapLogic::Kind::TAG, num);
			}
			if (tag_id.empty()) return false;
			if (auto tag = map.Get_Tag(tag_id)) {
				if (!tag->Trigger.empty() && map.Has(MapLogic::Kind::TRIGGER, tag->Trigger)) {
					out_kind = MapLogic::Kind::TRIGGER;
					out_id = tag->Trigger;
					return true;
				}
			}
			return false;
		}
		case MapCatalog::Value::LOCAL:
			if (is_num && num >= 0 && num < MapLogic::MAX_VARIABLES) {
				std::string const idx_id = std::to_string(num);
				if (map.Has(MapLogic::Kind::VARIABLE, idx_id)) {
					out_kind = MapLogic::Kind::VARIABLE;
					out_id = idx_id;
					return true;
				}
			}
			return false;
		case MapCatalog::Value::HOUSE:
			return resolve_id_or_num(MapLogic::Kind::HOUSE, true);
		case MapCatalog::Value::HOUSE_NAME:
			return resolve_id_or_num(MapLogic::Kind::HOUSE, false);
		default:
			return false;
	}
}


bool Has_Line(MapLogic::Map const & map, std::string_view id, MapLogic::Reference::By part, int where)
{
	if (id.empty() || where < 0) return false;
	if (part == MapLogic::Reference::By::TRIGGER_EVENT) {
		auto const t = map.Get_Trigger(id);
		return t.has_value() && where < (int)t->Events.size();
	}
	if (part == MapLogic::Reference::By::TRIGGER_ACTION) {
		auto const t = map.Get_Trigger(id);
		return t.has_value() && where < (int)t->Actions.size();
	}
	if (part == MapLogic::Reference::By::SCRIPT) {
		auto const s = map.Get_Script(id);
		return s.has_value() && where < (int)s->Steps.size();
	}
	return false;
}


bool Is_Unset_Code_Ref(MapCatalog::Param const & param, MapLogic::Step const & step)
{
	if (param.Slot < 2) return false;
	if (param.Kind != MapCatalog::Value::TEAM && param.Kind != MapCatalog::Value::TRIGGER && param.Kind != MapCatalog::Value::TAG) {
		return false;
	}
	int code = 0;
	return !Parse_Int(step.Get(1), code) || code == 0;
}


char const * Target_Property_Name(int prop)
{
	switch (prop) {
		case 0: return "Least threat";
		case 1: return "Greatest threat";
		case 2: return "Nearest";
		case 3: return "Farthest";
		default: return "Unknown";
	}
}

} // namespace


std::string Shown_Name(std::string const & bytes)
{
	if (bytes.empty() || Is_Valid_Utf8(bytes)) return bytes;

	static uint16_t const WIN1252[32] = {
		0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
		0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
		0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
		0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
	};

	std::string out;
	out.reserve(bytes.size() + bytes.size() / 4);
	for (unsigned char const b : bytes) {
		if (b < 0x80u) {
			out.push_back(static_cast<char>(b));
		} else if (b < 0xA0u) {
			Append_Utf8(out, WIN1252[b - 0x80u]);
		} else {
			Append_Utf8(out, b);
		}
	}
	return out;
}


LogicPageClass::LogicPageClass(void)
{
	Use_Backdrop(165);
	Use_MenuStudio_Skin();
	Reset_Memory_If_New_Project();

	Tabs[0] = Trigger_Tab();
	Tabs[1] = Team_Tab();
	Tabs[2] = TaskForce_Tab();
	Tabs[3] = Script_Tab();
	Tabs[4] = AITrigger_Tab();
	Tabs[5] = Variable_Tab();
	Tabs[6] = House_Tab();
	Tabs[7] = Waypoint_Tab();

	Refresh_Findings();
}


bool LogicPageClass::Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const
{
	return Design_Rect_To_Backdrop(BACK_X, BACK_Y, BACK_W, BACK_H, x, y, w, h);
}


void LogicPageClass::Refresh_Findings(void)
{
	MapLogic::Map const map = Map();
	CheckFindings = MapCheck::Check(map, Lists());
}


bool LogicPageClass::Has_Serious_Finding(MapLogic::Kind kind, std::string const & id) const
{
	for (MapCheck::Finding const & f : CheckFindings) {
		if (!f.Serious) break;		// MapCheck::Check orders serious findings first.
		if (f.Kind == kind && f.Id == id) return true;
	}
	return false;
}


void LogicPageClass::Refresh_Rows(MapLogic::Map const & map)
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(tab);
	TabMemory & tm = _Memory.Tabs[tab];

	CachedRows = map.List(kind);
	std::vector<int> order;
	order.reserve(CachedRows.size());
	for (int i = 0; i < (int)CachedRows.size(); ++i) order.push_back(i);

	if (tm.SortByName && kind != MapLogic::Kind::WAYPOINT) {
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
			return Case_Less(Shown_Name(CachedRows[(size_t)a].Name), Shown_Name(CachedRows[(size_t)b].Name));
		});
	}

	VisibleRows.clear();
	VisibleRows.reserve(order.size());
	for (int idx : order) {
		MapLogic::Row const & r = CachedRows[(size_t)idx];
		std::string const label = Shown_Name(r.Name);
		std::string sub = r.Id;
		if (!r.House.empty()) {
			sub.push_back(' ');
			sub.append(Shown_Name(r.House));
		}
		if (kind == MapLogic::Kind::WAYPOINT) {
			int wp = -1;
			if (Parse_Int(r.Id, wp)) {
				std::string const role = Waypoint_Role(wp);
				if (!role.empty()) {
					sub.push_back(' ');
					sub.append(role);
				}
			}
		}
		if (Form_Filter_Match(label, sub, tm.List.Filter)) {
			VisibleRows.push_back(idx);
		}
	}

	// Keep the remembered item selected if it still exists in the filtered list; otherwise clamp cleanly.
	int cur = -1;
	if (!tm.SelectedId.empty()) {
		for (int idx : VisibleRows) {
			if (CachedRows[(size_t)idx].Id == tm.SelectedId) {
				cur = idx;
				break;
			}
		}
	}
	if (cur < 0 && !VisibleRows.empty()) {
		cur = VisibleRows.front();
		tm.SelectedId = CachedRows[(size_t)cur].Id;
	} else if (VisibleRows.empty()) {
		if (CachedRows.empty()) tm.SelectedId.clear();
		cur = -1;
	}
	tm.List.Current = cur;
}


std::string LogicPageClass::Current_Id(void) const
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	TabMemory const & tm = _Memory.Tabs[tab];
	if (VisibleRows.empty()) return {};
	if (tm.List.Current >= 0 && tm.List.Current < (int)CachedRows.size()) {
		return CachedRows[(size_t)tm.List.Current].Id;
	}
	return {};
}


void LogicPageClass::Select_Row_Id(std::string const & id, bool clear_filter_if_hidden)
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	TabMemory & tm = _Memory.Tabs[tab];
	tm.SelectedId = id;

	MapLogic::Map const map = Map();
	Refresh_Rows(map);

	bool found = false;
	int vis_pos = -1;
	for (int i = 0; i < (int)VisibleRows.size(); ++i) {
		if (CachedRows[(size_t)VisibleRows[(size_t)i]].Id == id) {
			found = true;
			vis_pos = i;
			tm.List.Current = VisibleRows[(size_t)i];
			break;
		}
	}
	if (!found && clear_filter_if_hidden && !tm.List.Filter.empty()) {
		tm.List.Filter.clear();
		Refresh_Rows(map);
		for (int i = 0; i < (int)VisibleRows.size(); ++i) {
			if (CachedRows[(size_t)VisibleRows[(size_t)i]].Id == id) {
				vis_pos = i;
				tm.List.Current = VisibleRows[(size_t)i];
				break;
			}
		}
	}
	if (vis_pos >= 0) {
		int const visible = 27;
		if (vis_pos < tm.List.Scroll) tm.List.Scroll = vis_pos;
		else if (vis_pos >= tm.List.Scroll + visible) tm.List.Scroll = vis_pos - visible + 1;
		tm.List.Scroll = std::max(0, tm.List.Scroll);
	}
	Dirty = true;
}


bool LogicPageClass::Change(char const * what, std::function<void(MapLogic::Map &)> const & change, bool join)
{
	bool const do_join = join || JoinNextChange;
	bool const changed = MapSession::Change(what != nullptr ? what : "Edit", change, do_join);
	if (changed) {
		if (do_join) JoinNextChange = false;
		Changed();
	}
	return changed;
}


bool LogicPageClass::Apply_With_New(bool made, std::function<bool()> const & apply)
{
	if (!made) return apply ? apply() : false;
	JoinNextChange = true;
	bool const ok = apply ? apply() : false;
	bool const joined = !JoinNextChange;
	JoinNextChange = false;
	if (!ok) {
		MapSession::Undo();
		Changed();
		return false;
	}
	if (!joined) Changed();
	return true;
}


bool LogicPageClass::Fresh_Value(ValueBinding const & vb, std::string & raw_out, MapLogic::Step * step_out) const
{
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(active_tab);
	std::string const cur_id = Current_Id();
	LogicTabClass const * tab = Tabs[active_tab].get();
	if (cur_id.empty() || tab == nullptr) return false;
	MapLogic::Map const map = Map();

	if (vb.IsParam) {
		MapLogic::Reference::By part = MapLogic::Reference::By::TAG;
		int line = -1;
		if (!tab->Current_Line(vb.TabControl, part, line)) return false;
		MapLogic::Step step;
		if (part == MapLogic::Reference::By::TRIGGER_EVENT) {
			auto const t = map.Get_Trigger(cur_id);
			if (!t || line < 0 || line >= (int)t->Events.size()) return false;
			step = t->Events[(size_t)line];
		} else if (part == MapLogic::Reference::By::TRIGGER_ACTION) {
			auto const t = map.Get_Trigger(cur_id);
			if (!t || line < 0 || line >= (int)t->Actions.size()) return false;
			step = t->Actions[(size_t)line];
		} else if (part == MapLogic::Reference::By::SCRIPT) {
			auto const s = map.Get_Script(cur_id);
			if (!s || line < 0 || line >= (int)s->Steps.size()) return false;
			step = s->Steps[(size_t)line];
		} else {
			return false;
		}
		raw_out = step.Get((size_t)std::max(0, vb.Param.Slot));
		if (step_out != nullptr) *step_out = std::move(step);
		return true;
	}

	if (vb.Field.Key == nullptr) return false;
	if (kind == MapLogic::Kind::AI_TRIGGER) {
		auto const ai = map.Get_AITrigger(cur_id);
		if (!ai) return false;
		if (Case_Equal(vb.Field.Key, "Team")) raw_out = ai->Team;
		else if (Case_Equal(vb.Field.Key, "SecondTeam")) raw_out = ai->SecondTeam;
		else return false;
		return true;
	}
	if (!map.Has(kind, cur_id)) return false;
	raw_out = map.Get_Field(kind, cur_id, vb.Field.Key);
	if (raw_out.empty() && vb.Field.Default != nullptr && vb.Field.Default[0] != '\0') {
		raw_out = vb.Field.Default;
	}
	return true;
}


bool LogicPageClass::Change_Text(char const * what, std::function<void(MapText::Document &)> const & change)
{
	bool const changed = MapSession::Change_Text(what != nullptr ? what : "Edit", change);
	if (changed) Changed();
	return changed;
}


void LogicPageClass::Changed(void)
{
	++DataGen;
	Reset_Controls();
	Refresh_Findings();
	Dirty = true;
}


void LogicPageClass::Go_To(MapLogic::Kind kind, std::string const & id, MapLogic::Reference::By part, int where)
{
	Leave_Field();
	int const cur_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const cur_kind = Tab_Kind(cur_tab);
	std::string const cur_id = Current_Id();

	std::string target_id = id;
	if (kind == MapLogic::Kind::TAG) {
		MapLogic::Map const map = Map();
		if (auto tag = map.Get_Tag(target_id)) {
			if (!tag->Trigger.empty()) {
				kind = MapLogic::Kind::TRIGGER;
				target_id = tag->Trigger;
			} else {
				return;
			}
		} else {
			return;
		}
	}

	if (!cur_id.empty() && (cur_kind != kind || cur_id != target_id) && Map().Has(cur_kind, cur_id)) {
		if (_Memory.History.empty() || _Memory.History.back().Kind != cur_kind || _Memory.History.back().Id != cur_id) {
			_Memory.History.push_back({cur_kind, cur_id});
			if (_Memory.History.size() > MAX_HISTORY) {
				_Memory.History.erase(_Memory.History.begin());
			}
		}
	}

	_Memory.ActiveTab = Tab_Index(kind);
	Reset_Controls();
	Select_Row_Id(target_id, true);
	if (where >= 0 && Tabs[_Memory.ActiveTab] != nullptr) {
		Tabs[_Memory.ActiveTab]->Show_Line(*this, target_id, part, where);
	}
	Dirty = true;
}


void LogicPageClass::Go_Back(void)
{
	Leave_Field();
	MapLogic::Map const map = Map();
	while (!_Memory.History.empty()) {
		BackEntry const entry = _Memory.History.back();
		_Memory.History.pop_back();
		if (map.Has(entry.Kind, entry.Id)) {
			_Memory.ActiveTab = Tab_Index(entry.Kind);
			Reset_Controls();
			Select_Row_Id(entry.Id, true);
			return;
		}
	}
	Dirty = true;
}


void LogicPageClass::Switch_Tab(int tab_index)
{
	int const next = std::clamp(tab_index, 0, TAB_COUNT - 1);
	if (next == _Memory.ActiveTab) return;
	Leave_Field();
	_Memory.ActiveTab = next;
	Reset_Controls();
	Dirty = true;
}


void LogicPageClass::Look_At_And_Close(MapLogic::Place at)
{
	Leave_Field();
	MapSession::Look_At(at);
	Form_Close(0);
}


void LogicPageClass::Pick_On_Map(int control, int arg, MapSession::Request const & request)
{
	Leave_Field();
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	_Memory.Pick = PendingPick{};
	_Memory.Pick.Active = true;
	_Memory.Pick.TabKind = Tab_Kind(active_tab);
	_Memory.Pick.ItemId = Current_Id();
	_Memory.Pick.Control = control;
	_Memory.Pick.Arg = arg;
	if (Tabs[active_tab] != nullptr) {
		_Memory.Pick.HasLine = Tabs[active_tab]->Current_Line(control, _Memory.Pick.LinePart, _Memory.Pick.LineIndex);
	}
	MapSession::Pick_On_Map(request);
	Form_Close(0);
}


int LogicPageClass::Shot_Line_Button(int control, LineButton kind) const
{
	for (LineButtonBinding const & button : LineButtons) {
		if (button.TabControl == control && button.Kind == kind) return button.ButtonId;
	}
	return -1;
}


int LogicPageClass::Shot_Value_Button(int control, int arg, int part) const
{
	for (ValueBinding const & b : ValueBindings) {
		if (b.TabControl == control && b.TabArg == arg) {
			if (part == 0) return b.MainId;
			if (part == 1) return b.SecondId;
			if (part == 2) return b.JumpId;
			if (part == 3) return b.MapId;
			if (part == 4) return b.ShowId;
		}
	}
	return -1;
}


int LogicPageClass::Shot_Current_Line(int control) const
{
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	if (Tabs[active_tab] == nullptr) return -1;
	MapLogic::Reference::By part = MapLogic::Reference::By::TAG;
	int where = -1;
	return Tabs[active_tab]->Current_Line(control, part, where) ? where : -1;
}


int LogicPageClass::Shot_Active_Tab(void) const
{
	return std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
}


std::string LogicPageClass::Shot_Current_Id(void) const
{
	return Current_Id();
}


void LogicPageClass::Deliver_Map_Answer(void)
{
	MapSession::Answer answer;
	bool const has_answer = MapSession::Take_Answer(answer);
	if (!_Memory.Pick.Active) return;

	PendingPick const req = _Memory.Pick;
	_Memory.Pick = PendingPick{};
	++DataGen;
	unsigned const gen_before = DataGen;
	_Memory.ActiveTab = Tab_Index(req.TabKind);
	if (!req.ItemId.empty()) Select_Row_Id(req.ItemId, true);

	MapLogic::Map const map = Map();
	LogicTabClass * tab = Tabs[Tab_Index(req.TabKind)].get();
	bool const line_ok = !req.HasLine || Has_Line(map, req.ItemId, req.LinePart, req.LineIndex);
	if (req.HasLine && line_ok && tab != nullptr) {
		tab->Show_Line(*this, req.ItemId, req.LinePart, req.LineIndex);
	}

	if (!has_answer || answer.What == MapSession::Pick::NONE) {
		Refresh_Findings();
		return;
	}

	if (req.ForNewWaypoint) {
		int wp = answer.Waypoint;
		if (wp < 0 && answer.At.X >= 0 && answer.At.Y >= 0) {
			wp = map.Free_Waypoint();
		}
		if (wp >= 0) {
			if (!map.Get_Waypoint(wp).has_value() && answer.At.X >= 0 && answer.At.Y >= 0) {
				Change("Add waypoint", [&](MapLogic::Map & m) { m.Put_Waypoint(wp, answer.At); });
			}
			Select_Row_Id(std::to_string(wp), true);
		}
		if (DataGen == gen_before) Refresh_Findings();
		return;
	}

	if (tab == nullptr || (!req.ItemId.empty() && !map.Has(req.TabKind, req.ItemId)) || !line_ok) {
		if (answer.Made) {
			MapSession::Undo();
			Changed();
		} else {
			Refresh_Findings();
		}
		return;
	}

	if (req.ForValueField) {
		bool made = answer.Made;
		std::string raw;
		if (req.ValueKind == MapCatalog::Value::WAYPOINT || req.ValueKind == MapCatalog::Value::WAYPOINT_LETTER) {
			int wp = answer.Waypoint;
			if (wp < 0 && answer.At.X >= 0 && answer.At.Y >= 0) wp = map.Free_Waypoint();
			if (wp >= 0) {
				if (!map.Get_Waypoint(wp).has_value() && answer.At.X >= 0 && answer.At.Y >= 0) {
					made = MapSession::Change("Add waypoint", [&](MapLogic::Map & m) { m.Put_Waypoint(wp, answer.At); });
				}
				raw = (req.ValueKind == MapCatalog::Value::WAYPOINT_LETTER)
					? MapValue::Waypoint_Letters(wp)
					: std::to_string(wp);
			}
		} else if (req.ValueKind == MapCatalog::Value::CELL) {
			if (answer.At.X >= 0 && answer.At.Y >= 0) {
				raw = std::to_string(answer.At.Y * 1000 + answer.At.X);
			}
		} else if (req.ValueKind == MapCatalog::Value::BUILDING) {
			for (MapValue::Item const & item : Lists().All(MapCatalog::Value::BUILDING)) {
				if (Case_Equal(item.Id, answer.Type)) {
					raw = std::to_string(item.Number);
					break;
				}
			}
		}
		Apply_With_New(made, [&]() {
			return !raw.empty() && tab->Value_Entered(*this, req.ItemId, req.Control, req.Arg, raw);
		});
		if (req.HasLine) tab->Show_Line(*this, req.ItemId, req.LinePart, req.LineIndex);
		if (DataGen == gen_before) Refresh_Findings();
		return;
	}

	tab->Map_Answered(*this, req.ItemId, req.Control, req.Arg, answer);
	if (req.HasLine) tab->Show_Line(*this, req.ItemId, req.LinePart, req.LineIndex);
	if (DataGen == gen_before) Refresh_Findings();
}


void LogicPageClass::Label(ShellCanvasClass & canvas, float x, float y, float w, char const * text)
{
	if (text == nullptr || text[0] == '\0') return;
	Fit_Field(canvas, x, y + 4.0f, w, text, SHELL_FONT_MONO, 24.0f, SHELL_MUTED);
}


void LogicPageClass::Value_Field(ShellCanvasClass & canvas, int control, int arg, float x, float y, float w,
	MapCatalog::Param const & param, MapLogic::Step const & step)
{
	ValueBinding bind;
	bind.TabControl = control;
	bind.TabArg = arg;
	bind.IsParam = true;
	bind.Param = param;
	bind.Step = step;
	bind.Raw = step.Get((size_t)std::max(0, param.Slot));
	Value_Field_Impl(canvas, bind, x, y, w, param.Label, param.Help, param.Kind, bind.Raw);
}


void LogicPageClass::Value_Field(ShellCanvasClass & canvas, int control, int arg, float x, float y, float w,
	MapCatalog::Field const & field, std::string const & raw)
{
	ValueBinding bind;
	bind.TabControl = control;
	bind.TabArg = arg;
	bind.IsParam = false;
	bind.Field = field;
	bind.Raw = raw;
	Value_Field_Impl(canvas, bind, x, y, w, field.Label, field.Help, field.Kind, raw);
}


void LogicPageClass::Value_Field_Impl(ShellCanvasClass & canvas, ValueBinding & bind, float x, float y, float w,
	char const * label, char const * help, MapCatalog::Value kind, std::string const & raw)
{
	int const base = Value_Internal_Base(bind.TabControl, bind.TabArg);
	bind.MainId = base + 0;

	Label(canvas, x, y, w, label);
	if (help != nullptr && help[0] != '\0') {
		Tip(x, y, w, LABELLED, help);
	}

	float const fy = y + 32.0f;
	float const fh = FIELD;
	std::string const effective = (!bind.IsParam && raw.empty() && bind.Field.Default != nullptr)
		? std::string(bind.Field.Default)
		: raw;

	MapLogic::Map const map = Map();
	auto show_value = [&]() -> MapValue::Shown {
		if (bind.IsParam) return MapValue::Show(map, Lists(), bind.Param, bind.Step);
		return MapValue::Show(map, Lists(), kind, bind.Field.Choices, effective);
	};

	switch (kind) {
		case MapCatalog::Value::NONE:
			ValueBindings.push_back(std::move(bind));
			return;

		case MapCatalog::Value::YESNO: {
			bool const on = Parse_Bool(effective);
			Check_Field(bind.MainId, 0, x, fy, w, fh, "Yes", on);
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::NUMBER:
		case MapCatalog::Value::FRAMES:
		case MapCatalog::Value::SECONDS:
		case MapCatalog::Value::CREDITS: {
			int val = 0;
			Parse_Int(effective, val);
			int lo = INT_MIN;
			int hi = INT_MAX;
			if (!bind.IsParam && (bind.Field.Lowest != 0 || bind.Field.Highest != 0)) {
				lo = bind.Field.Lowest;
				hi = bind.Field.Highest;
			} else if (kind == MapCatalog::Value::FRAMES || kind == MapCatalog::Value::SECONDS) {
				lo = 0;
			}
			Number_Field(bind.MainId, 0, x, fy, w, fh, std::clamp(val, lo, hi), lo, hi);
			if (kind == MapCatalog::Value::FRAMES) {
				char note[192];
				std::snprintf(note, sizeof(note), "%s%.2f seconds (15 frames per second).",
					help != nullptr && help[0] != '\0' ? (std::string(help) + " ").c_str() : "",
					val / 15.0);
				Tip(x, y, w, LABELLED, note);
			}
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::FLOAT_BITS: {
			Text_Field(bind.MainId, 0, x, fy, w, fh, Format_Float_Bits(effective), 32, ",;");
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::NAME:
		case MapCatalog::Value::HOUSE_NAMES: {
			bool const is_name = (kind == MapCatalog::Value::NAME);
			Text_Field(bind.MainId, 0, x, fy, w, fh, Shown_Name(effective),
				is_name ? MapLogic::MAX_NAME : 256, is_name ? ",;" : ";");
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::CELL: {
			bind.MapId = base + 3;
			bind.ShowId = base + 4;
			MapLogic::Place cell;
			std::string cell_text;
			if (Parse_Cell(effective, cell)) {
				bind.ShowPlace = cell;
				bind.CanShow = true;
				cell_text = std::to_string(cell.X) + ", " + std::to_string(cell.Y);
			}
			float const show_w = 120.0f;
			float const map_w = 108.0f;
			float const field_w = std::max(80.0f, w - map_w - show_w - 16.0f);
			Text_Field(bind.MainId, 0, x, fy, field_w, fh, cell_text, 24, ";");
			Form_Button(bind.MapId, 0, x + field_w + 8.0f, fy, map_w, fh, "Map");
			Tip(x + field_w + 8.0f, fy, map_w, fh, "Click a cell on the map.");
			Form_Button(bind.ShowId, 0, x + field_w + 8.0f + map_w + 8.0f, fy, show_w, fh, "Show", bind.CanShow);
			Tip(x + field_w + 8.0f + map_w + 8.0f, fy, show_w, fh, bind.CanShow ? "Show this cell on the map." : "No cell set.");
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::BUILDING_PROPERTY: {
			bind.SecondId = base + 1;
			int packed = 0;
			Parse_Int(effective, packed);
			bind.PackedLow = packed & 0xFFFF;
			bind.PackedHigh = (packed >> 16) & 0xFFFF;

			std::string bldg_text;
			bool bldg_missing = true;
			for (MapValue::Item const & item : Lists().All(MapCatalog::Value::BUILDING)) {
				if (item.Number == bind.PackedLow) {
					bldg_text = item.Name.empty() ? Shown_Name(item.Id) : Shown_Name(item.Name);
					bldg_missing = false;
					break;
				}
			}
			if (bldg_missing) bldg_text = "Building " + std::to_string(bind.PackedLow);

			float const left_w = std::floor((w - 12.0f) * 0.60f);
			float const right_w = w - left_w - 12.0f;
			Pick_Field(bind.MainId, 0, x, fy, left_w, fh, bldg_text, bldg_missing);
			Pick_Field(bind.SecondId, 0, x + left_w + 12.0f, fy, right_w, fh,
				Target_Property_Name(bind.PackedHigh), bind.PackedHigh < 0 || bind.PackedHigh > 3);
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::ANIMATION_LOOPS: {
			bind.SecondId = base + 1;
			int packed = 0;
			Parse_Int(effective, packed);
			bind.PackedLow = packed & 0xFFFF;
			bind.PackedHigh = (packed >> 16) & 0xFFFF;

			std::string anim_text;
			bool anim_missing = true;
			for (MapValue::Item const & item : Lists().All(MapCatalog::Value::ANIMATION)) {
				if (item.Number == bind.PackedLow) {
					anim_text = item.Name.empty() ? Shown_Name(item.Id) : Shown_Name(item.Name);
					anim_missing = false;
					break;
				}
			}
			if (anim_missing) anim_text = "Animation " + std::to_string(bind.PackedLow);

			float const right_w = std::min(168.0f, std::floor(w * 0.35f));
			float const left_w = w - right_w - 12.0f;
			Pick_Field(bind.MainId, 0, x, fy, left_w, fh, anim_text, anim_missing);
			Number_Field(bind.SecondId, 0, x + left_w + 12.0f, fy, right_w, fh, bind.PackedHigh, 0, 32767);
			Tip(x + left_w + 12.0f, fy, right_w, fh, "Loop count.");
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::WAYPOINT:
		case MapCatalog::Value::WAYPOINT_LETTER: {
			bind.MapId = base + 3;
			bind.ShowId = base + 4;
			MapValue::Shown const shown = show_value();
			int wp = -1;
			if (kind == MapCatalog::Value::WAYPOINT_LETTER) wp = MapValue::Waypoint_Number(effective);
			else Parse_Int(effective, wp);
			if (wp >= 0) {
				if (auto place = map.Get_Waypoint(wp)) {
					bind.ShowPlace = *place;
					bind.CanShow = true;
				}
			}
			float const show_w = 120.0f;
			float const map_w = 108.0f;
			float const pick_w = std::max(120.0f, w - map_w - show_w - 16.0f);
			std::string const shown_text = shown.Text.empty() ? "None" : Shown_Name(shown.Text);
			Pick_Field(bind.MainId, 0, x, fy, pick_w, fh, shown_text, shown.Missing);
			Form_Button(bind.MapId, 0, x + pick_w + 8.0f, fy, map_w, fh, "Map");
			Tip(x + pick_w + 8.0f, fy, map_w, fh, "Pick or place a waypoint on the map.");
			Form_Button(bind.ShowId, 0, x + pick_w + 8.0f + map_w + 8.0f, fy, show_w, fh, "Show", bind.CanShow);
			Tip(x + pick_w + 8.0f + map_w + 8.0f, fy, show_w, fh, bind.CanShow ? "Show this waypoint on the map." : "Waypoint is not on the map.");
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::BUILDING: {
			bind.MapId = base + 3;
			MapValue::Shown const shown = show_value();
			float const map_w = 108.0f;
			float const pick_w = std::max(120.0f, w - map_w - 8.0f);
			std::string const shown_text = shown.Text.empty() ? "None" : Shown_Name(shown.Text);
			Pick_Field(bind.MainId, 0, x, fy, pick_w, fh, shown_text, shown.Missing);
			Form_Button(bind.MapId, 0, x + pick_w + 8.0f, fy, map_w, fh, "Map");
			Tip(x + pick_w + 8.0f, fy, map_w, fh, "Click a building on the map.");
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::TEAM:
		case MapCatalog::Value::TRIGGER:
		case MapCatalog::Value::TAG:
		case MapCatalog::Value::SCRIPT:
		case MapCatalog::Value::TASKFORCE:
		case MapCatalog::Value::LOCAL:
		case MapCatalog::Value::HOUSE:
		case MapCatalog::Value::HOUSE_NAME: {
			bind.JumpId = base + 2;
			bool const unset_code_ref = bind.IsParam && Is_Unset_Code_Ref(bind.Param, bind.Step);
			bind.CanJump = !unset_code_ref && Resolve_Jump_Target(map, kind, effective, bind.JumpKind, bind.JumpTarget);
			bind.Newable = true;
			if (kind == MapCatalog::Value::TEAM) {
				bind.NewKind = MapLogic::Kind::TEAM;
				bind.NewAsNumber = bind.IsParam && bind.Param.Slot == 1;
			} else if (kind == MapCatalog::Value::TRIGGER) {
				bind.NewKind = MapLogic::Kind::TRIGGER;
			} else if (kind == MapCatalog::Value::TAG) {
				bind.NewKind = MapLogic::Kind::TAG;
			} else if (kind == MapCatalog::Value::SCRIPT) {
				bind.NewKind = MapLogic::Kind::SCRIPT;
				bind.NewAsNumber = bind.IsParam;
			} else if (kind == MapCatalog::Value::TASKFORCE) {
				bind.NewKind = MapLogic::Kind::TASKFORCE;
			} else if (kind == MapCatalog::Value::LOCAL) {
				bind.NewKind = MapLogic::Kind::VARIABLE;
			} else if (kind == MapCatalog::Value::HOUSE) {
				bind.NewKind = MapLogic::Kind::HOUSE;
				bind.NewAsNumber = true;
			} else {
				bind.NewKind = MapLogic::Kind::HOUSE;
			}

			MapValue::Shown const shown = show_value();
			float const jump_w = 76.0f;
			float const pick_w = std::max(120.0f, w - jump_w - 8.0f);
			std::string const shown_text = shown.Text.empty() ? "None" : Shown_Name(shown.Text);
			Pick_Field(bind.MainId, 0, x, fy, pick_w, fh, shown_text, shown.Missing);
			Form_Button(bind.JumpId, 0, x + pick_w + 8.0f, fy, jump_w, fh, "->", bind.CanJump);
			if (bind.CanJump) {
				std::string const tip = "Go to " + Item_Label(map, bind.JumpKind, bind.JumpTarget);
				Tip(x + pick_w + 8.0f, fy, jump_w, fh, tip.c_str());
			} else {
				Tip(x + pick_w + 8.0f, fy, jump_w, fh, "Nothing in this map to jump to.");
			}
			ValueBindings.push_back(std::move(bind));
			return;
		}

		case MapCatalog::Value::TEXT: {
			bool const banner = bind.IsParam && bind.Step.Id() == 133;
			if (Lists().All(MapCatalog::Value::TEXT).empty()) {
				Text_Field(bind.MainId, 0, x, fy, w, fh, Shown_Name(effective), 128, ",;");
				ValueBindings.push_back(std::move(bind));
				return;
			}
			if (banner) {
				bind.SecondId = base + 1;
				float const pick_w = std::min(300.0f, std::floor(w * 0.30f));
				float const text_w = std::max(120.0f, w - pick_w - 8.0f);
				Text_Field(bind.MainId, 0, x, fy, text_w, fh, Shown_Name(effective), 128, ",;");
				Pick_Field(bind.SecondId, 0, x + text_w + 8.0f, fy, pick_w, fh, "Game texts", false);
				Tip(x + text_w + 8.0f, fy, pick_w, fh, "Pick a message from the game's own texts.");
				ValueBindings.push_back(std::move(bind));
				return;
			}
			MapValue::Shown const shown = show_value();
			std::string const shown_text = shown.Text.empty() ? "None" : Shown_Name(shown.Text);
			Pick_Field(bind.MainId, 0, x, fy, w, fh, shown_text, shown.Missing);
			ValueBindings.push_back(std::move(bind));
			return;
		}

		default: {
			MapValue::Shown const shown = show_value();
			std::string const shown_text = shown.Text.empty() ? "None" : Shown_Name(shown.Text);
			Pick_Field(bind.MainId, 0, x, fy, w, fh, shown_text, shown.Missing);
			ValueBindings.push_back(std::move(bind));
			return;
		}
	}
}


void LogicPageClass::Used_By(ShellCanvasClass & canvas, float x, float y, float w, MapLogic::Kind kind, std::string const & id)
{
	if (RefCacheGen != DataGen || RefCacheKind != kind || RefCacheId != id) {
		RefCacheGen = DataGen;
		RefCacheKind = kind;
		RefCacheId = id;
		RefCache = Map().References(kind, id);
	}
	int const count = (int)RefCache.size();
	std::string const label = count == 0
		? "Not used"
		: ("Used by " + std::to_string(count));
	int const pid = Used_By_Internal_Id((int)UsedByBindings.size());
	UsedByBindings.push_back({pid, kind, id});
	Pick_Field(pid, 0, x, y, w, FIELD, label, false, count > 0);
	Tip(x, y, w, FIELD, count > 0 ? "Show everything in the map that uses this item." : "Nothing in the map names this item.");
}


void LogicPageClass::Lines(ShellCanvasClass & canvas, int control, float x, float y, float w, float h, char const * title,
	ShellListState & list, int count, int most, std::function<std::string(int)> const & text, std::function<bool(int)> const & faulty)
{
	if (count <= 0) {
		list.Current = -1;
	} else if (list.Current < 0 || list.Current >= count) {
		list.Current = std::clamp(list.Current, 0, count - 1);
	}

	float const head_h = 56.0f;
	float const btn_gap = 8.0f;
	float const w_add = 100.0f;
	float const w_up = 88.0f;
	float const w_down = 120.0f;
	float const w_copy = 112.0f;
	float const w_del = 144.0f;
	float const btns_w = w_add + w_up + w_down + w_copy + w_del + btn_gap * 4.0f;
	float bx = x + w - btns_w;

	std::string head = title != nullptr ? title : "";
	head += " (" + std::to_string(count) + ")";
	float const title_w = std::max(60.0f, bx - x - 16.0f);
	Fit_Field(canvas, x, y + 12.0f, title_w, head.c_str(), SHELL_FONT_DISPLAY, 28.0f, SHELL_SOFT);

	bool const can_add = (most <= 0 || count < most);
	bool const has_sel = (list.Current >= 0 && list.Current < count);
	bool const can_up = has_sel && list.Current > 0;
	bool const can_down = has_sel && list.Current + 1 < count;
	bool const can_copy = has_sel && can_add;
	bool const can_del = has_sel;

	auto add_btn = [&](LineButton kind, float bw, char const * label, bool enabled, char const * tip) {
		int const bid = Line_Button_Internal_Id(control, kind);
		LineButtons.push_back({bid, control, kind});
		Form_Button(bid, 0, bx, y, bw, head_h, label, enabled);
		if (tip != nullptr) Tip(bx, y, bw, head_h, tip);
		bx += bw + btn_gap;
	};
	add_btn(LINE_ADD, w_add, "Add", can_add, "Add a new line after the selected one.");
	add_btn(LINE_UP, w_up, "Up", can_up, "Move the selected line up.");
	add_btn(LINE_DOWN, w_down, "Down", can_down, "Move the selected line down.");
	add_btn(LINE_COPY, w_copy, "Copy", can_copy, "Duplicate the selected line.");
	add_btn(LINE_DELETE, w_del, "Delete", can_del, "Remove the selected line.");

	float const list_y = y + head_h + 8.0f;
	float const list_h = std::max(LINE, h - head_h - 8.0f);
	std::vector<int> rows;
	rows.reserve((size_t)std::max(0, count));
	for (int i = 0; i < count; ++i) rows.push_back(i);

	List(control, x, list_y, w, list_h, LINE, list, rows, [&](ShellCanvasClass & cv, int idx, float rx, float ry, float rw, float rh, bool cur) {
		char num_buf[16];
		std::snprintf(num_buf, sizeof(num_buf), "%d.", idx + 1);
		cv.Text(rx + 18.0f, ry + 15.0f, num_buf, SHELL_FONT_MONO, 24.0f, SHELL_MUTED);

		std::string const line = text ? Shown_Name(text(idx)) : std::string();
		bool const bad = faulty && faulty(idx);
		unsigned const ink = bad ? SHELL_AMBER : (cur ? SHELL_WHITE : SHELL_SOFT);
		Fit_Field(cv, rx + 84.0f, ry + 13.0f, std::max(24.0f, rw - 100.0f), line.c_str(), SHELL_FONT_BODY, 28.0f, ink);
	});
	if (count == 0) {
		canvas.Text(x + 20.0f, list_y + 14.0f, "None yet.", SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
	}
}


LogicPageClass::ValueBinding const * LogicPageClass::Find_Value(int internal_id) const
{
	for (ValueBinding const & b : ValueBindings) {
		if (b.MainId == internal_id || b.SecondId == internal_id
			|| b.JumpId == internal_id || b.MapId == internal_id || b.ShowId == internal_id) {
			return &b;
		}
	}
	return nullptr;
}


LogicPageClass::LineButtonBinding const * LogicPageClass::Find_Line_Button(int internal_id) const
{
	for (LineButtonBinding const & b : LineButtons) {
		if (b.ButtonId == internal_id) return &b;
	}
	return nullptr;
}


LogicPageClass::UsedByBinding const * LogicPageClass::Find_Used_By(int internal_id) const
{
	for (UsedByBinding const & b : UsedByBindings) {
		if (b.PickerId == internal_id) return &b;
	}
	return nullptr;
}


void LogicPageClass::Render(ShellCanvasClass & canvas)
{
	Form_Begin(canvas);
	NextInternalId = 10000;
	ValueBindings.clear();
	LineButtons.clear();
	UsedByBindings.clear();

	MapLogic::Map const map = Map();
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(active_tab);
	TabMemory & tm = _Memory.Tabs[active_tab];
	Refresh_Rows(map);

	// Outer modal backing, plain with top and bottom hairlines.
	Shell_Modal_Backing(canvas, BACK_X, BACK_Y, BACK_W, BACK_H);
	canvas.Fill(BACK_X, BACK_Y, BACK_W, 2.0f, SHELL_RULE);
	canvas.Fill(BACK_X, BACK_Y + BACK_H - 2.0f, BACK_W, 2.0f, SHELL_RULE);

	// Top tab bar: 8 plain tabs across x=160..3680, y=64..140.
	float const tab_gap = 12.0f;
	float tx = TABS_X;
	for (int i = 0; i < TAB_COUNT; ++i) {
		float const tw = (i < 4) ? 430.0f : 429.0f;
		bool const on = (i == active_tab);
		bool const hover = Is_Hover(ID_TAB, i);
		Shell_Quiet_Ground(canvas, tx, TABS_Y, tw, TABS_H, on || hover);
		if (on) Shell_Key_Bar(canvas, tx, TABS_Y, TABS_H);
		unsigned const ink = on || hover ? SHELL_WHITE : SHELL_SOFT;
		canvas.Text(tx + tw * 0.5f, TABS_Y + 21.0f, Tab_Label(i), SHELL_FONT_DISPLAY, 30.0f, ink, SHELL_ALIGN_CENTER, 0.06f);
		Hit(tx, TABS_Y, tw, TABS_H, ID_TAB, i, SHELL_HIT_BUTTON);
		char tip_buf[64];
		std::snprintf(tip_buf, sizeof(tip_buf), "%s (Ctrl+%d)", Tab_Label(i), i + 1);
		Tip(tx, TABS_Y, tw, TABS_H, tip_buf);
		tx += tw + tab_gap;
	}

	// Left list panel: 160, 160, 1040 x 1760.
	Panel(canvas, LIST_X, LIST_Y, LIST_W, LIST_H);
	Filter_Field(ID_FILTER, 184.0f, 184.0f, 592.0f, FIELD, tm.List, "Filter...");
	Tip(184.0f, 184.0f, 592.0f, FIELD, "Filter list (Ctrl+F).");

	char count_buf[32];
	if (tm.List.Filter.empty()) {
		std::snprintf(count_buf, sizeof(count_buf), "%d", (int)CachedRows.size());
	} else {
		std::snprintf(count_buf, sizeof(count_buf), "%d / %d", (int)VisibleRows.size(), (int)CachedRows.size());
	}
	canvas.Text(936.0f, 184.0f + 17.0f, count_buf, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);

	bool const can_sort = (kind != MapLogic::Kind::WAYPOINT);
	Check_Field(ID_SORT, 0, 948.0f, 184.0f, 228.0f, FIELD, "By name", can_sort && tm.SortByName, can_sort);
	Tip(948.0f, 184.0f, 228.0f, FIELD, "Sort rows by name instead of file order.");

	std::string const cur_id = Current_Id();
	bool const has_cur = !cur_id.empty() && tm.List.Current >= 0 && tm.List.Current < (int)CachedRows.size();
	bool const can_new = (kind == MapLogic::Kind::VARIABLE)
		? ((int)CachedRows.size() < MapLogic::MAX_VARIABLES)
		: (kind == MapLogic::Kind::WAYPOINT ? map.Free_Waypoint() >= 0 : true);
	bool const can_copy = has_cur && kind != MapLogic::Kind::WAYPOINT
		&& (kind != MapLogic::Kind::VARIABLE || (int)CachedRows.size() < MapLogic::MAX_VARIABLES);
	bool const can_delete = has_cur && (kind != MapLogic::Kind::HOUSE || !Is_Rules_House(map, cur_id));
	bool const can_reorder = has_cur && !tm.SortByName
		&& kind != MapLogic::Kind::VARIABLE && kind != MapLogic::Kind::WAYPOINT;
	bool const can_up = can_reorder && tm.List.Current > 0;
	bool const can_down = can_reorder && tm.List.Current + 1 < (int)CachedRows.size();

	Form_Button(ID_NEW, 0, 184.0f, 260.0f, 184.0f, 56.0f, "New", can_new);
	Tip(184.0f, 260.0f, 184.0f, 56.0f, "New item (Ctrl+N).");
	Form_Button(ID_COPY, 0, 380.0f, 260.0f, 184.0f, 56.0f, "Copy", can_copy);
	Tip(380.0f, 260.0f, 184.0f, 56.0f, "Copy selected item (Ctrl+D).");
	Form_Button(ID_DELETE, 0, 576.0f, 260.0f, 212.0f, 56.0f, "Delete", can_delete);
	Tip(576.0f, 260.0f, 212.0f, 56.0f, "Delete selected item (Del).");
	Form_Button(ID_UP, 0, 800.0f, 260.0f, 180.0f, 56.0f, "Up", can_up);
	Tip(800.0f, 260.0f, 180.0f, 56.0f, "Move up in file order.");
	Form_Button(ID_DOWN, 0, 992.0f, 260.0f, 184.0f, 56.0f, "Down", can_down);
	Tip(992.0f, 260.0f, 184.0f, 56.0f, "Move down in file order.");

	List(ID_LIST, 184.0f, 336.0f, 992.0f, 1560.0f, LINE, tm.List, VisibleRows,
		[&](ShellCanvasClass & cv, int idx, float rx, float ry, float rw, float rh, bool cur) {
			MapLogic::Row const & r = CachedRows[(size_t)idx];
			bool const serious = Has_Serious_Finding(kind, r.Id);
			bool const dimmed = (kind == MapLogic::Kind::TRIGGER && r.Disabled);
			unsigned const ink = serious ? SHELL_AMBER
				: (dimmed ? (cur ? SHELL_SOFT : SHELL_MUTED) : (cur ? SHELL_WHITE : SHELL_SOFT));

			if (kind == MapLogic::Kind::VARIABLE) {
				cv.Text(rx + 20.0f, ry + 15.0f, r.Id.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_MUTED);
				std::string const shown = r.Name.empty() ? "(Unnamed)" : Shown_Name(r.Name);
				Fit_Field(cv, rx + 104.0f, ry + 13.0f, std::max(24.0f, rw - 120.0f), shown.c_str(), SHELL_FONT_BODY, 28.0f, ink);
				return;
			}

			if (kind == MapLogic::Kind::WAYPOINT) {
				cv.Text(rx + 20.0f, ry + 15.0f, r.Id.c_str(), SHELL_FONT_MONO, 26.0f, cur ? SHELL_WHITE : SHELL_SOFT);
				int wp = -1;
				std::string role = Parse_Int(r.Id, wp) ? Waypoint_Role(wp) : std::string();
				if (role.empty() && !r.Name.empty() && r.Name != r.Id) role = Shown_Name(r.Name);
				if (!role.empty()) {
					Fit_Field(cv, rx + 132.0f, ry + 13.0f, std::max(24.0f, rw - 148.0f), role.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_MUTED);
				}
				return;
			}

			float right_room = rw - 36.0f;
			if (!r.House.empty() && (kind == MapLogic::Kind::TRIGGER || kind == MapLogic::Kind::TEAM || kind == MapLogic::Kind::AI_TRIGGER)) {
				std::string const house = Fit(cv, Shown_Name(r.House).c_str(), SHELL_FONT_MONO, 24.0f, rw * 0.30f);
				float const hw = cv.Text(rx + rw - 16.0f, ry + 15.0f, house.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
				right_room = std::max(40.0f, rw - hw - 52.0f);
			}
			std::string const shown = r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
			Fit_Field(cv, rx + 20.0f, ry + 13.0f, right_room, shown.c_str(), SHELL_FONT_BODY, 28.0f, ink);
		});

	if (CachedRows.empty()) {
		canvas.Text(204.0f, 352.0f, "None yet.", SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
	} else if (VisibleRows.empty()) {
		canvas.Text(204.0f, 352.0f, "No matches.", SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
	}

	// Active tab area: 1224, 160, 2456 x 1760.
	LogicArea const area{TAB_X, TAB_Y, TAB_W, TAB_H};
	if (has_cur && Tabs[active_tab] != nullptr) {
		Tabs[active_tab]->Paint(*this, canvas, cur_id, area);
		if (PendingFocusName) {
			PendingFocusName = false;
			if (!Text_Active()) Focus_First_Text(100);
		}
	} else {
		PendingFocusName = false;
		Panel(canvas, TAB_X, TAB_Y, TAB_W, TAB_H);
		char const * msg = CachedRows.empty() ? Empty_Tab_Prompt(kind) : "No item matches the filter.";
		canvas.Text(TAB_X + 36.0f, TAB_Y + 36.0f, msg, SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
	}

	// Foot bar: y = 1940, h = 104 (buttons y = 1948, h = 88).
	bool const can_back = !_Memory.History.empty();
	Form_Button(ID_BACK, 0, FOOT_X, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, "Back", can_back);
	if (can_back) {
		BackEntry const & prev = _Memory.History.back();
		std::string const tip = "Back to " + Item_Label(map, prev.Kind, prev.Id) + " (Alt+Left).";
		Tip(FOOT_X, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, tip.c_str());
	} else {
		Tip(FOOT_X, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, "Nothing to go back to.");
	}

	std::string const undo_name = MapSession::Project().Undo_Name();
	bool const can_undo = !undo_name.empty();
	Form_Button(ID_UNDO, 0, 404.0f, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, "Undo", can_undo);
	if (can_undo) {
		std::string const tip = "Undo: " + undo_name + " (Ctrl+Z).";
		Tip(404.0f, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, tip.c_str());
	} else {
		Tip(404.0f, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, "Nothing to undo.");
	}

	std::string const redo_name = MapSession::Project().Redo_Name();
	bool const can_redo = !redo_name.empty();
	Form_Button(ID_REDO, 0, 648.0f, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, "Redo", can_redo);
	if (can_redo) {
		std::string const tip = "Redo: " + redo_name + " (Ctrl+Y).";
		Tip(648.0f, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, tip.c_str());
	} else {
		Tip(648.0f, FOOT_BTN_Y, 220.0f, FOOT_BTN_H, "Nothing to redo.");
	}

	if (!CheckFindings.empty()) {
		int const total = (int)CheckFindings.size();
		bool const any_serious = CheckFindings.front().Serious;
		std::string const label = total == 1 ? "1 problem" : (std::to_string(total) + " problems");
		Pick_Field(ID_PROBLEMS, 0, 916.0f, FOOT_BTN_Y, 420.0f, FOOT_BTN_H, label, any_serious);
		Tip(916.0f, FOOT_BTN_Y, 420.0f, FOOT_BTN_H, "Serious problems first. Pick one to jump to it.");
	}

	Form_Button(ID_CLOSE, 0, 3320.0f, FOOT_BTN_Y, 360.0f, FOOT_BTN_H, "Close");
	Tip(3320.0f, FOOT_BTN_Y, 360.0f, FOOT_BTN_H, "Close scripting page (Esc).");

	Form_End(canvas);
}


void LogicPageClass::Do_New(void)
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(tab);
	MapLogic::Map const map = Map();

	if (kind == MapLogic::Kind::WAYPOINT) {
		if (map.Free_Waypoint() < 0) return;
		Leave_Field();
		_Memory.Pick = PendingPick{};
		_Memory.Pick.Active = true;
		_Memory.Pick.ForNewWaypoint = true;
		_Memory.Pick.TabKind = MapLogic::Kind::WAYPOINT;
		MapSession::Request req;
		req.What = MapSession::Pick::WAYPOINT;
		req.Waypoint = -1;
		req.Hint = "Click a place for the new waypoint.";
		MapSession::Pick_On_Map(req);
		Form_Close(0);
		return;
	}

	if (kind == MapLogic::Kind::VARIABLE && (int)map.List(kind).size() >= MapLogic::MAX_VARIABLES) return;

	std::string const name = Unique_New_Name(map, kind);
	std::string const what = std::string("New ") + Kind_Word(kind);
	std::string new_id;
	if (!Change(what.c_str(), [&](MapLogic::Map & m) { new_id = m.Add(kind, name); })) return;
	if (!new_id.empty()) {
		Select_Row_Id(new_id, true);
		PendingFocusName = true;
		Focus(100, 0);
	}
}


void LogicPageClass::Do_Copy(void)
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(tab);
	std::string const cur_id = Current_Id();
	if (cur_id.empty() || kind == MapLogic::Kind::WAYPOINT) return;
	if (kind == MapLogic::Kind::VARIABLE && (int)CachedRows.size() >= MapLogic::MAX_VARIABLES) return;

	std::string const what = std::string("Copy ") + Kind_Word(kind);
	std::string new_id;
	if (!Change(what.c_str(), [&](MapLogic::Map & m) { new_id = m.Clone(kind, cur_id); })) return;
	if (!new_id.empty()) {
		Select_Row_Id(new_id, true);
		PendingFocusName = true;
		Focus(100, 0);
	}
}


void LogicPageClass::Do_Delete(void)
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(tab);
	std::string const cur_id = Current_Id();
	if (cur_id.empty()) return;

	MapLogic::Map const map = Map();
	if (kind == MapLogic::Kind::HOUSE && Is_Rules_House(map, cur_id)) return;

	std::vector<MapLogic::Reference> const refs = map.References(kind, cur_id);
	if (!refs.empty()) {
		std::string const label = Item_Label(map, kind, cur_id);
		int const n = (int)refs.size();
		std::string const msg = label + " is used by " + std::to_string(n)
			+ (n == 1 ? " other. Delete it?" : " others. Delete it?");
		if (Shell_Message_Box(msg.c_str(), "Delete", "Cancel", nullptr, 1) != 0) {
			Dirty = true;
			return;
		}
	}

	// Remember the neighbour so selection stays nearby after deletion.
	std::string next_id;
	for (size_t i = 0; i < VisibleRows.size(); ++i) {
		if (CachedRows[(size_t)VisibleRows[i]].Id == cur_id) {
			if (i + 1 < VisibleRows.size()) next_id = CachedRows[(size_t)VisibleRows[i + 1]].Id;
			else if (i > 0) next_id = CachedRows[(size_t)VisibleRows[i - 1]].Id;
			break;
		}
	}

	std::string const what = std::string("Delete ") + Kind_Word(kind);
	if (kind == MapLogic::Kind::WAYPOINT) {
		int wp = -1;
		if (!Parse_Int(cur_id, wp)) return;
		if (!Change(what.c_str(), [&](MapLogic::Map & m) { m.Remove_Waypoint(wp); })) return;
	} else {
		if (!Change(what.c_str(), [&](MapLogic::Map & m) { m.Remove(kind, cur_id); })) return;
	}

	_Memory.Tabs[tab].SelectedId = next_id;
	Refresh_Rows(Map());
	Dirty = true;
}


void LogicPageClass::Do_Move(int delta)
{
	int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	MapLogic::Kind const kind = Tab_Kind(tab);
	TabMemory const & tm = _Memory.Tabs[tab];
	std::string const cur_id = Current_Id();
	if (cur_id.empty() || tm.SortByName || kind == MapLogic::Kind::VARIABLE || kind == MapLogic::Kind::WAYPOINT) return;

	std::string const what = std::string("Move ") + Kind_Word(kind);
	if (!Change(what.c_str(), [&](MapLogic::Map & m) { m.Move(kind, cur_id, delta); })) return;
	Select_Row_Id(cur_id, false);
}


void LogicPageClass::Do_Undo(void)
{
	if (!MapSession::Undo()) return;
	++DataGen;
	Reset_Controls();
	Refresh_Findings();
	Refresh_Rows(Map());
	Dirty = true;
}


void LogicPageClass::Do_Redo(void)
{
	if (!MapSession::Redo()) return;
	++DataGen;
	Reset_Controls();
	Refresh_Findings();
	Refresh_Rows(Map());
	Dirty = true;
}


void LogicPageClass::Text_Entered(int id, int arg, std::string const & text)
{
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	std::string const cur_id = Current_Id();
	LogicTabClass * tab = Tabs[active_tab].get();
	if (tab == nullptr || cur_id.empty()) return;

	if (ValueBinding const * vb = Find_Value(id)) {
		MapCatalog::Value const kind = vb->IsParam ? vb->Param.Kind : vb->Field.Kind;
		std::string raw;
		if (kind == MapCatalog::Value::FLOAT_BITS) {
			if (!Parse_Float_Bits(text, raw)) return;
		} else if (kind == MapCatalog::Value::CELL) {
			MapLogic::Place p;
			if (text.empty()) {
				raw = "0";
			} else if (Parse_Cell(text, p)) {
				raw = std::to_string(p.Y * 1000 + p.X);
			} else {
				return;
			}
		} else {
			raw = text;
		}
		tab->Value_Entered(*this, cur_id, vb->TabControl, vb->TabArg, raw);
		return;
	}

	if (id >= 100 && id < 10000) {
		tab->Text_Entered(*this, cur_id, id, arg, text);
	}
}


void LogicPageClass::Number_Entered(int id, int arg, int value)
{
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	std::string const cur_id = Current_Id();
	LogicTabClass * tab = Tabs[active_tab].get();
	if (tab == nullptr || cur_id.empty()) return;

	if (ValueBinding const * vb = Find_Value(id)) {
		MapCatalog::Value const kind = vb->IsParam ? vb->Param.Kind : vb->Field.Kind;
		if (kind == MapCatalog::Value::ANIMATION_LOOPS && id == vb->SecondId) {
			int packed_cur = (vb->PackedHigh << 16) | (vb->PackedLow & 0xFFFF);
			std::string fresh_raw;
			if (Fresh_Value(*vb, fresh_raw)) Parse_Int(fresh_raw, packed_cur);
			int const packed = ((value & 0x7FFF) << 16) | (packed_cur & 0xFFFF);
			tab->Value_Entered(*this, cur_id, vb->TabControl, vb->TabArg, std::to_string(packed));
			return;
		}
		tab->Value_Entered(*this, cur_id, vb->TabControl, vb->TabArg, std::to_string(value));
		return;
	}

	if (id >= 100 && id < 10000) {
		tab->Number_Entered(*this, cur_id, id, arg, value);
	}
}


void LogicPageClass::Choices(int id, int arg, std::vector<ShellChoiceType> & choices, int & current)
{
	MapLogic::Map const map = Map();

	if (id == ID_PROBLEMS) {
		current = 0;
		for (int i = 0; i < (int)CheckFindings.size(); ++i) {
			MapCheck::Finding const & f = CheckFindings[(size_t)i];
			std::string const item = Item_Label(map, f.Kind, f.Id);
			std::string label = item.empty() ? f.Text : (item + ": " + f.Text);
			std::string sub = std::string(Kind_Title(f.Kind)) + (f.Serious ? " (error)" : " (note)");
			choices.push_back({i, std::move(label), std::move(sub)});
		}
		return;
	}

	if (UsedByBinding const * ub = Find_Used_By(id)) {
		int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
		std::string target_id = ub->Id;
		if (ub->Kind == Tab_Kind(active_tab)) {
			std::string const cur = Current_Id();
			if (!cur.empty()) target_id = cur;
		}
		OpenUsedByRefs = map.References(ub->Kind, target_id);
		std::vector<MapLogic::MapObject> objs;
		bool objs_loaded = false;
		current = 0;
		for (int i = 0; i < (int)OpenUsedByRefs.size(); ++i) {
			MapLogic::Reference const & r = OpenUsedByRefs[(size_t)i];
			std::string label;
			std::string sub;
			switch (r.From) {
				case MapLogic::Reference::By::TRIGGER_LINK:
					label = "Trigger: " + Item_Label(map, MapLogic::Kind::TRIGGER, r.Id);
					sub = "Linked";
					break;
				case MapLogic::Reference::By::TRIGGER_EVENT:
					label = "Trigger: " + Item_Label(map, MapLogic::Kind::TRIGGER, r.Id);
					sub = "Event " + std::to_string(r.Where + 1);
					break;
				case MapLogic::Reference::By::TRIGGER_ACTION:
					label = "Trigger: " + Item_Label(map, MapLogic::Kind::TRIGGER, r.Id);
					sub = "Action " + std::to_string(r.Where + 1);
					break;
				case MapLogic::Reference::By::TRIGGER_HOUSE:
					label = "Trigger: " + Item_Label(map, MapLogic::Kind::TRIGGER, r.Id);
					sub = "House";
					break;
				case MapLogic::Reference::By::TAG:
					label = "Tag: " + Item_Label(map, MapLogic::Kind::TAG, r.Id);
					sub = r.Id;
					break;
				case MapLogic::Reference::By::TEAM:
					label = "Team: " + Item_Label(map, MapLogic::Kind::TEAM, r.Id);
					sub = r.Id;
					break;
				case MapLogic::Reference::By::SCRIPT:
					label = "Script: " + Item_Label(map, MapLogic::Kind::SCRIPT, r.Id);
					sub = "Line " + std::to_string(r.Where + 1);
					break;
				case MapLogic::Reference::By::AI_TRIGGER:
					label = "AI trigger: " + Item_Label(map, MapLogic::Kind::AI_TRIGGER, r.Id);
					sub = r.Id;
					break;
				case MapLogic::Reference::By::HOUSE:
					label = "House: " + Shown_Name(r.Id);
					sub = "Allies";
					break;
				case MapLogic::Reference::By::CELL: {
					MapLogic::Place p;
					label = Parse_Cell(r.Id, p)
						? ("Cell " + std::to_string(p.X) + ", " + std::to_string(p.Y))
						: ("Cell " + r.Id);
					sub = "Map";
					break;
				}
				case MapLogic::Reference::By::OBJECT: {
					if (!objs_loaded) {
						objs = map.Objects();
						objs_loaded = true;
					}
					std::string obj_label = r.Section + " " + r.Id;
					for (MapLogic::MapObject const & obj : objs) {
						if (obj.Section == r.Section && obj.Key == r.Id) {
							obj_label = Object_Display_Name(Lists(), obj)
								+ " (" + std::to_string(obj.At.X) + ", " + std::to_string(obj.At.Y) + ")";
							break;
						}
					}
					label = std::move(obj_label);
					sub = "Map";
					break;
				}
			}
			choices.push_back({i, std::move(label), std::move(sub)});
		}
		return;
	}

	if (ValueBinding const * vb = Find_Value(id)) {
		MapCatalog::Value const kind = vb->IsParam ? vb->Param.Kind : vb->Field.Kind;
		std::string fresh_raw;
		MapLogic::Step fresh_step;
		bool const has_fresh = Fresh_Value(*vb, fresh_raw, vb->IsParam ? &fresh_step : nullptr);
		std::string const & raw = has_fresh ? fresh_raw : vb->Raw;
		MapLogic::Step const & step = (has_fresh && vb->IsParam) ? fresh_step : vb->Step;
		int packed_cur = (vb->PackedHigh << 16) | (vb->PackedLow & 0xFFFF);
		if (has_fresh && (kind == MapCatalog::Value::BUILDING_PROPERTY || kind == MapCatalog::Value::ANIMATION_LOOPS)) {
			Parse_Int(raw, packed_cur);
		}
		int const packed_low = packed_cur & 0xFFFF;
		int const packed_high = (packed_cur >> 16) & 0xFFFF;

		if (kind == MapCatalog::Value::BUILDING_PROPERTY) {
			if (id == vb->MainId) {
				current = packed_low;
				for (MapValue::Item const & item : Lists().All(MapCatalog::Value::BUILDING)) {
					std::string const label = item.Name.empty() ? Shown_Name(item.Id) : Shown_Name(item.Name);
					choices.push_back({item.Number, label, Shown_Name(item.Id)});
				}
			} else {
				current = packed_high;
				for (int p = 0; p < 4; ++p) {
					choices.push_back({p, Target_Property_Name(p), ""});
				}
			}
			return;
		}
		if (kind == MapCatalog::Value::ANIMATION_LOOPS && id == vb->MainId) {
			current = packed_low;
			for (MapValue::Item const & item : Lists().All(MapCatalog::Value::ANIMATION)) {
				std::string const label = item.Name.empty() ? Shown_Name(item.Id) : Shown_Name(item.Name);
				choices.push_back({item.Number, label, Shown_Name(item.Id)});
			}
			return;
		}

		OpenValueChoices = vb->IsParam
			? MapValue::Choices(map, Lists(), vb->Param, step)
			: MapValue::Choices(map, Lists(), vb->Field, raw);

		if (vb->Newable) {
			bool const allow_new = (vb->NewKind != MapLogic::Kind::VARIABLE)
				|| ((int)map.List(MapLogic::Kind::VARIABLE).size() < MapLogic::MAX_VARIABLES);
			if (allow_new) {
				MapLogic::Kind const shown_kind = (vb->NewKind == MapLogic::Kind::TAG) ? MapLogic::Kind::TRIGGER : vb->NewKind;
				std::string const new_label = std::string("New ") + Kind_Word(shown_kind);
				std::string const new_tip = "Create a new " + std::string(Kind_Word(shown_kind)) + " and pick it here.";
				choices.push_back({PICK_NEW_ITEM, new_label, "", false, 0xFFFFFFFFu, new_tip});
			}
		}

		current = -1;
		for (int i = 0; i < (int)OpenValueChoices.size(); ++i) {
			MapValue::Choice const & c = OpenValueChoices[(size_t)i];
			choices.push_back({i, Shown_Name(c.Name), Shown_Name(c.Sub)});
			if (c.Now && current < 0) current = i;
		}
		return;
	}

	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	std::string const cur_id = Current_Id();
	if (id >= 100 && id < 10000 && Tabs[active_tab] != nullptr && !cur_id.empty()) {
		Tabs[active_tab]->Choices(*this, cur_id, id, arg, choices, current);
	}
}


void LogicPageClass::Picked(int id, int arg, int value)
{
	if (id == ID_PROBLEMS) {
		if (value >= 0 && value < (int)CheckFindings.size()) {
			MapCheck::Finding const f = CheckFindings[(size_t)value];
			Go_To(f.Kind, f.Id, f.Part, f.Where);
		}
		return;
	}

	if (Find_Used_By(id) != nullptr) {
		if (value < 0 || value >= (int)OpenUsedByRefs.size()) return;
		MapLogic::Reference const r = OpenUsedByRefs[(size_t)value];
		MapLogic::Map const map = Map();
		switch (r.From) {
			case MapLogic::Reference::By::TRIGGER_LINK:
			case MapLogic::Reference::By::TRIGGER_HOUSE:
				Go_To(MapLogic::Kind::TRIGGER, r.Id);
				return;
			case MapLogic::Reference::By::TRIGGER_EVENT:
			case MapLogic::Reference::By::TRIGGER_ACTION:
				Go_To(MapLogic::Kind::TRIGGER, r.Id, r.From, r.Where);
				return;
			case MapLogic::Reference::By::TAG:
				Go_To(MapLogic::Kind::TAG, r.Id);
				return;
			case MapLogic::Reference::By::TEAM:
				Go_To(MapLogic::Kind::TEAM, r.Id);
				return;
			case MapLogic::Reference::By::SCRIPT:
				Go_To(MapLogic::Kind::SCRIPT, r.Id, MapLogic::Reference::By::SCRIPT, r.Where);
				return;
			case MapLogic::Reference::By::AI_TRIGGER:
				Go_To(MapLogic::Kind::AI_TRIGGER, r.Id);
				return;
			case MapLogic::Reference::By::HOUSE:
				Go_To(MapLogic::Kind::HOUSE, r.Id);
				return;
			case MapLogic::Reference::By::CELL: {
				MapLogic::Place p;
				if (Parse_Cell(r.Id, p)) Look_At_And_Close(p);
				return;
			}
			case MapLogic::Reference::By::OBJECT: {
				for (MapLogic::MapObject const & obj : map.Objects()) {
					if (obj.Section == r.Section && obj.Key == r.Id) {
						Look_At_And_Close(obj.At);
						return;
					}
				}
				return;
			}
		}
		return;
	}

	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	std::string const cur_id = Current_Id();
	LogicTabClass * tab = Tabs[active_tab].get();
	if (tab == nullptr || cur_id.empty()) return;

	if (ValueBinding const * vb_ptr = Find_Value(id)) {
		ValueBinding const vb = *vb_ptr;		// Copy before any Change invalidates ValueBindings.
		MapCatalog::Value const kind = vb.IsParam ? vb.Param.Kind : vb.Field.Kind;
		int packed_cur = (vb.PackedHigh << 16) | (vb.PackedLow & 0xFFFF);
		if (kind == MapCatalog::Value::BUILDING_PROPERTY || kind == MapCatalog::Value::ANIMATION_LOOPS) {
			std::string fresh_raw;
			if (Fresh_Value(vb, fresh_raw)) Parse_Int(fresh_raw, packed_cur);
		}
		int const packed_low = packed_cur & 0xFFFF;
		int const packed_high = (packed_cur >> 16) & 0xFFFF;

		if (kind == MapCatalog::Value::BUILDING_PROPERTY) {
			int const packed = (id == vb.MainId)
				? ((packed_high << 16) | (value & 0xFFFF))
				: (((value & 0xFFFF) << 16) | packed_low);
			tab->Value_Entered(*this, cur_id, vb.TabControl, vb.TabArg, std::to_string(packed));
			return;
		}
		if (kind == MapCatalog::Value::ANIMATION_LOOPS && id == vb.MainId) {
			int const packed = ((packed_high & 0x7FFF) << 16) | (value & 0xFFFF);
			tab->Value_Entered(*this, cur_id, vb.TabControl, vb.TabArg, std::to_string(packed));
			return;
		}

		if (value == PICK_NEW_ITEM && vb.Newable) {
			MapLogic::Reference::By line_part = MapLogic::Reference::By::TAG;
			int line_index = -1;
			bool const has_line = tab->Current_Line(vb.TabControl, line_part, line_index);

			MapLogic::Kind const add_kind = (vb.NewKind == MapLogic::Kind::TAG) ? MapLogic::Kind::TRIGGER : vb.NewKind;
			std::string const name = Unique_New_Name(Map(), add_kind);
			std::string const what = std::string("New ") + Kind_Word(add_kind);
			std::string created_id;
			std::string created_raw;
			if (!MapSession::Change(what.c_str(), [&](MapLogic::Map & m) {
				created_id = m.Add(add_kind, name);
				if (created_id.empty()) return;
				if (vb.NewKind == MapLogic::Kind::TAG) {
					std::vector<MapLogic::Tag> const tags = m.Tags_Of(created_id);
					if (!tags.empty()) created_raw = tags.front().Id;
				} else if (vb.NewAsNumber) {
					int const n = m.Number(add_kind, created_id);
					if (n >= 0) created_raw = std::to_string(n);
				} else {
					created_raw = created_id;
				}
			})) {
				return;
			}
			if (Apply_With_New(true, [&]() {
				return !created_raw.empty() && tab->Value_Entered(*this, cur_id, vb.TabControl, vb.TabArg, created_raw);
			})) {
				if (add_kind == Tab_Kind(active_tab)) Select_Row_Id(cur_id, false);
				if (has_line) tab->Show_Line(*this, cur_id, line_part, line_index);
			}
			return;
		}

		if (value >= 0 && value < (int)OpenValueChoices.size()) {
			std::string const raw = OpenValueChoices[(size_t)value].Raw;
			tab->Value_Entered(*this, cur_id, vb.TabControl, vb.TabArg, raw);
		}
		return;
	}

	if (id >= 100 && id < 10000) {
		tab->Picked(*this, cur_id, id, arg, value);
	}
}


void LogicPageClass::Checked(int id, int arg, bool on)
{
	if (id == ID_SORT) {
		int const tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
		_Memory.Tabs[tab].SortByName = on;
		Dirty = true;
		return;
	}

	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	std::string const cur_id = Current_Id();
	LogicTabClass * tab = Tabs[active_tab].get();
	if (tab == nullptr || cur_id.empty()) return;

	if (ValueBinding const * vb = Find_Value(id)) {
		std::string const raw = vb->IsParam ? (on ? "1" : "0") : (on ? "yes" : "no");
		tab->Value_Entered(*this, cur_id, vb->TabControl, vb->TabArg, raw);
		return;
	}

	if (id >= 100 && id < 10000) {
		Dirty = true;
		tab->Checked(*this, cur_id, id, arg, on);
	}
}


void LogicPageClass::Pressed(int id, int arg)
{
	if (id == ID_NEW)    { Do_New(); return; }
	if (id == ID_COPY)   { Do_Copy(); return; }
	if (id == ID_DELETE) { Do_Delete(); return; }
	if (id == ID_UP)     { Do_Move(-1); return; }
	if (id == ID_DOWN)   { Do_Move(1); return; }
	if (id == ID_BACK)   { Go_Back(); return; }
	if (id == ID_UNDO)   { Do_Undo(); return; }
	if (id == ID_REDO)   { Do_Redo(); return; }
	if (id == ID_CLOSE)  { Leave_Field(); Form_Close(0); return; }

	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	std::string const cur_id = Current_Id();
	LogicTabClass * tab = Tabs[active_tab].get();
	if (tab == nullptr || cur_id.empty()) return;

	if (LineButtonBinding const * lb_ptr = Find_Line_Button(id)) {
		LineButtonBinding const lb = *lb_ptr;
		tab->Pressed(*this, cur_id, lb.TabControl, static_cast<int>(lb.Kind));
		return;
	}

	if (ValueBinding const * vb_ptr = Find_Value(id)) {
		ValueBinding const vb = *vb_ptr;
		MapCatalog::Value const kind = vb.IsParam ? vb.Param.Kind : vb.Field.Kind;
		if (id == vb.JumpId) {
			std::string fresh_raw;
			MapLogic::Step fresh_step;
			bool const has_fresh = Fresh_Value(vb, fresh_raw, vb.IsParam ? &fresh_step : nullptr);
			std::string const & raw = has_fresh ? fresh_raw : vb.Raw;
			MapLogic::Step const & step = (has_fresh && vb.IsParam) ? fresh_step : vb.Step;
			if (vb.IsParam && Is_Unset_Code_Ref(vb.Param, step)) return;
			MapLogic::Kind jump_kind = vb.JumpKind;
			std::string jump_target;
			if (Resolve_Jump_Target(Map(), kind, raw, jump_kind, jump_target)) {
				Go_To(jump_kind, jump_target);
			}
			return;
		}
		if (id == vb.ShowId) {
			std::string fresh_raw;
			std::string const & raw = Fresh_Value(vb, fresh_raw) ? fresh_raw : vb.Raw;
			if (kind == MapCatalog::Value::CELL) {
				MapLogic::Place cell;
				if (Parse_Cell(raw, cell)) Look_At_And_Close(cell);
				return;
			}
			if (kind == MapCatalog::Value::WAYPOINT || kind == MapCatalog::Value::WAYPOINT_LETTER) {
				int wp = -1;
				if (kind == MapCatalog::Value::WAYPOINT_LETTER) wp = MapValue::Waypoint_Number(raw);
				else Parse_Int(raw, wp);
				if (wp >= 0) {
					if (auto place = Map().Get_Waypoint(wp)) Look_At_And_Close(*place);
				}
				return;
			}
			if (vb.CanShow) Look_At_And_Close(vb.ShowPlace);
			return;
		}
		if (id == vb.MapId) {
			MapSession::Request req;
			if (kind == MapCatalog::Value::WAYPOINT || kind == MapCatalog::Value::WAYPOINT_LETTER) {
				req.What = MapSession::Pick::WAYPOINT;
				req.Waypoint = -1;
				req.Hint = "Click a place or an existing waypoint.";
			} else if (kind == MapCatalog::Value::CELL) {
				req.What = MapSession::Pick::CELL;
				req.Hint = "Click a cell on the map.";
			} else if (kind == MapCatalog::Value::BUILDING) {
				req.What = MapSession::Pick::BUILDING;
				req.Hint = "Click a building on the map.";
			} else {
				return;
			}
			Leave_Field();
			_Memory.Pick = PendingPick{};
			_Memory.Pick.Active = true;
			_Memory.Pick.ForValueField = true;
			_Memory.Pick.TabKind = Tab_Kind(active_tab);
			_Memory.Pick.ItemId = Current_Id();
			_Memory.Pick.Control = vb.TabControl;
			_Memory.Pick.Arg = vb.TabArg;
			_Memory.Pick.ValueKind = kind;
			_Memory.Pick.HasLine = tab->Current_Line(vb.TabControl, _Memory.Pick.LinePart, _Memory.Pick.LineIndex);
			MapSession::Pick_On_Map(req);
			Form_Close(0);
			return;
		}
		return;
	}

	if (id >= 100 && id < 10000) {
		Dirty = true;
		tab->Pressed(*this, cur_id, id, arg);
	}
}


void LogicPageClass::Row_Chosen(int id, int index, bool twice)
{
	int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
	if (id == ID_LIST) {
		if (index >= 0 && index < (int)CachedRows.size()) {
			_Memory.Tabs[active_tab].SelectedId = CachedRows[(size_t)index].Id;
			Dirty = true;
		}
		return;
	}

	std::string const cur_id = Current_Id();
	if (id >= 100 && id < 10000 && Tabs[active_tab] != nullptr && !cur_id.empty()) {
		Tabs[active_tab]->Row_Chosen(*this, cur_id, id, index, twice);
	}
}


int LogicPageClass::Form_Click(int id, int arg, int direction)
{
	if (id == ID_TAB && direction > 0 && arg >= 0 && arg < TAB_COUNT) {
		Switch_Tab(arg);
		return -1;
	}
	return -1;
}


int LogicPageClass::Form_Key(int code, int key)
{
	bool const pure_ctrl = (key & WWKEY_CTRL_BIT) != 0 && (key & WWKEY_ALT_BIT) == 0;
	bool const pure_alt = (key & WWKEY_ALT_BIT) != 0 && (key & WWKEY_CTRL_BIT) == 0;
	bool const shift = (key & WWKEY_SHIFT_BIT) != 0;

	if (code == VK_ESCAPE) {
		Leave_Field();
		return 0;
	}

	if ((pure_alt && code == VK_LEFT) || code == VK_MOUSE_BACK) {
		Go_Back();
		return -1;
	}

	if (pure_ctrl) {
		if (code == 'Z') {
			if (!Text_Active()) {
				if (shift) Do_Redo();
				else Do_Undo();
			}
			return -1;
		}
		if (code == 'Y') {
			if (!Text_Active()) Do_Redo();
			return -1;
		}
		if (code == 'F') {
			Leave_Field();
			Focus(ID_FILTER, 0);
			return -1;
		}
		if (code == 'N') {
			Leave_Field();
			Do_New();
			return -1;
		}
		if (code == 'D') {
			Leave_Field();
			Do_Copy();
			return -1;
		}
		if (code >= '1' && code <= '8') {
			Switch_Tab(code - '1');
			return -1;
		}
		if (code == VK_TAB) {
			Switch_Tab((_Memory.ActiveTab + (shift ? TAB_COUNT - 1 : 1)) % TAB_COUNT);
			return -1;
		}
	}

	if (!Text_Active()) {
		if (code == VK_DELETE && Has_Focus(ID_LIST, 0)) {
			Do_Delete();
			return -1;
		}
		int const active_tab = std::clamp(_Memory.ActiveTab, 0, TAB_COUNT - 1);
		std::string const cur_id = Current_Id();
		if (Tabs[active_tab] != nullptr && !cur_id.empty()) {
			Tabs[active_tab]->Key(*this, cur_id, code, key);
		}
	}
	return -1;
}


void Shell_Scripting_Page(void)
{
	if (!MapSession::Is_Open()) return;
	LogicPageClass page;
	page.Deliver_Map_Answer();
	page.Run();
}
