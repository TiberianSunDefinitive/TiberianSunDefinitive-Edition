// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shelllogic.h"

#include "airctype.h"
#include "globals.h"
#include "infatype.h"
#include "keyboard.h"
#include "mapvalue.h"
#include "techtype.h"
#include "unittype.h"
#include "win.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <climits>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

float constexpr PAD_X = 32.0f;
float constexpr PAD_Y = 20.0f;
float constexpr USED_W = 280.0f;
float constexpr LINES_W = 1224.0f;
float constexpr MID_GAP = 28.0f;
size_t constexpr CLIP_LIMIT = 4096;
std::string_view constexpr STEP_CLIP_PREFIX = "OpenTS-ScriptStep:";

// Survives closing and reopening the scripting page, matching Triggers tab copy/paste.
std::optional<MapLogic::Step> _CopiedStep;

// Keeps the chosen script step across closing and reopening the page for a map pick.
struct ScriptTabMemory {
	int Session = -1;
	std::string LastId;
	ShellListState StepsList;
};

ScriptTabMemory _ScriptMem;

void Sync_Script_Memory()
{
	int const cur = MapSession::Serial();
	if (_ScriptMem.Session != cur) {
		_ScriptMem = ScriptTabMemory{};
		_ScriptMem.Session = cur;
	}
}


float Text_Y(float y, float h, float size)
{
	return y + h * 0.5f - size * 0.56f;
}


void Keep_Row_Visible(ShellListState & list, int count, int visible)
{
	if (count <= 0) {
		list.Current = -1;
		list.Scroll = 0;
		return;
	}
	list.Current = std::clamp(list.Current, 0, count - 1);
	int const vis = std::max(1, visible);
	if (list.Current < list.Scroll) list.Scroll = list.Current;
	else if (list.Current >= list.Scroll + vis) list.Scroll = list.Current - vis + 1;
	list.Scroll = std::clamp(list.Scroll, 0, std::max(0, count - vis));
}


bool Equals_Icase(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		unsigned char const ca = static_cast<unsigned char>(a[i]);
		unsigned char const cb = static_cast<unsigned char>(b[i]);
		if (std::tolower(ca) != std::tolower(cb)) return false;
	}
	return true;
}


bool In_List_Icase(std::vector<std::string> const & list, std::string_view needle)
{
	if (needle.empty()) return false;
	for (std::string const & item : list) {
		if (Equals_Icase(item, needle)) return true;
	}
	return false;
}


std::string_view Trim(std::string_view s)
{
	while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
	return s;
}


bool Parse_Int(std::string_view text, int & out)
{
	text = Trim(text);
	if (text.empty()) return false;
	int val = 0;
	auto const [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), val);
	if (ec != std::errc{} || ptr != text.data() + text.size()) return false;
	out = val;
	return true;
}


bool Parse_Bool(std::string_view raw, bool fallback)
{
	raw = Trim(raw);
	if (raw.empty()) return fallback;
	switch (raw.front()) {
		case 'Y': case 'y': case 'T': case 't': case '1': return true;
		case 'N': case 'n': case 'F': case 'f': case '0': return false;
		default: return fallback;
	}
}


bool Matches_Default(MapCatalog::Field const & field, std::string_view raw)
{
	std::string_view const def = field.Default != nullptr ? std::string_view(field.Default) : std::string_view();
	if (field.Kind == MapCatalog::Value::YESNO) {
		bool const def_on = Parse_Bool(def, false);
		return Parse_Bool(raw, def_on) == def_on;
	}
	if (field.Kind == MapCatalog::Value::NUMBER || field.Kind == MapCatalog::Value::CHOICE
		|| field.Kind == MapCatalog::Value::FRAMES || field.Kind == MapCatalog::Value::SECONDS
		|| field.Kind == MapCatalog::Value::CREDITS || field.Kind == MapCatalog::Value::FLOAT_BITS) {
		int a = 0, b = 0;
		if (Parse_Int(raw, a) && Parse_Int(def, b)) return a == b;
		return Trim(raw) == Trim(def);
	}
	if (def.empty()) {
		std::string_view const t = Trim(raw);
		return t.empty() || Equals_Icase(t, "<none>");
	}
	return raw == def;
}


bool Clipboard_Utf8(bool write, std::string & utf8)
{
	if (write) {
		if (utf8.empty() || !OpenClipboard(MainWindow)) return false;
		bool done = false;
		int const wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
		if (wlen > 0) {
			HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (static_cast<size_t>(wlen) + 1u) * sizeof(wchar_t));
			if (mem != nullptr) {
				wchar_t * dst = static_cast<wchar_t *>(GlobalLock(mem));
				if (dst != nullptr) {
					MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), dst, wlen);
					dst[wlen] = L'\0';
					GlobalUnlock(mem);
					done = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
				}
				if (!done) GlobalFree(mem);
			}
		}
		CloseClipboard();
		return done;
	}

	utf8.clear();
	if (!OpenClipboard(MainWindow)) return false;
	if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
		HANDLE const data = GetClipboardData(CF_UNICODETEXT);
		if (data != nullptr) {
			wchar_t const * src = static_cast<wchar_t const *>(GlobalLock(data));
			if (src != nullptr) {
				size_t const max_units = std::min<size_t>(GlobalSize(data) / sizeof(wchar_t), CLIP_LIMIT);
				size_t const wlen = wcsnlen(src, max_units);
				if (wlen > 0) {
					int const u8len = WideCharToMultiByte(CP_UTF8, 0, src, static_cast<int>(wlen), nullptr, 0, nullptr, nullptr);
					if (u8len > 0) {
						utf8.resize(static_cast<size_t>(u8len));
						WideCharToMultiByte(CP_UTF8, 0, src, static_cast<int>(wlen), &utf8[0], u8len, nullptr, nullptr);
					}
				}
				GlobalUnlock(data);
			}
		}
	}
	CloseClipboard();
	return true;
}


std::string Encode_Script_Step(MapLogic::Step const & step)
{
	std::string out(STEP_CLIP_PREFIX);
	for (size_t i = 0; i < step.Slot.size(); ++i) {
		if (i > 0) out.push_back(',');
		out += step.Slot[i];
	}
	return out;
}


std::optional<MapLogic::Step> Decode_Script_Step(std::string_view text)
{
	text = Trim(text);
	if (text.size() <= STEP_CLIP_PREFIX.size() || text.substr(0, STEP_CLIP_PREFIX.size()) != STEP_CLIP_PREFIX) {
		return std::nullopt;
	}
	text.remove_prefix(STEP_CLIP_PREFIX.size());
	MapLogic::Step step;
	size_t pos = 0;
	while (pos <= text.size()) {
		size_t const comma = text.find(',', pos);
		std::string_view const part = Trim(comma == std::string_view::npos ? text.substr(pos) : text.substr(pos, comma - pos));
		for (unsigned char ch : part) {
			if (ch < 0x20u || ch == ';') return std::nullopt;
		}
		step.Slot.emplace_back(part);
		if (step.Slot.size() > 8) return std::nullopt;
		if (comma == std::string_view::npos) break;
		pos = comma + 1;
	}
	int action_id = -1;
	if (step.Slot.empty() || !Parse_Int(step.Slot[0], action_id) || action_id < 0) return std::nullopt;
	if (step.Slot.size() < 2) step.Slot.emplace_back("0");
	return step;
}


void Draw_Empty_Tab(LogicPageClass & page, ShellCanvasClass & canvas, LogicArea const & area, char const * message, bool warn = false)
{
	page.Panel(canvas, area.X, area.Y, area.W, area.H);
	page.Fit_Field(canvas, area.X + PAD_X, area.Y + 32.0f, std::max(32.0f, area.W - PAD_X * 2.0f),
		message, SHELL_FONT_BODY, 30.0f, warn ? SHELL_AMBER : SHELL_MUTED);
}


bool Find_Techno_Display(MapValue::Lists const & lists, std::string_view type_id, std::string & out_name)
{
	if (type_id.empty()) {
		out_name = "(None)";
		return false;
	}
	static constexpr MapCatalog::Value kKinds[] = {
		MapCatalog::Value::INFANTRY,
		MapCatalog::Value::UNIT,
		MapCatalog::Value::AIRCRAFT
	};
	for (MapCatalog::Value kind : kKinds) {
		for (MapValue::Item const & item : lists.All(kind)) {
			if (Equals_Icase(item.Id, type_id)) {
				out_name = !item.Name.empty() ? Shown_Name(item.Name) : item.Id;
				return true;
			}
		}
	}
	out_name = std::string(type_id);
	return false;
}


std::string First_Techno_Id(MapValue::Lists const & lists)
{
	static constexpr MapCatalog::Value kKinds[] = {
		MapCatalog::Value::INFANTRY,
		MapCatalog::Value::UNIT,
		MapCatalog::Value::AIRCRAFT
	};
	for (MapCatalog::Value kind : kKinds) {
		auto const & items = lists.All(kind);
		if (!items.empty()) return items.front().Id;
	}
	return {};
}


std::string Techno_Id_At(MapValue::Lists const & lists, int index)
{
	if (index < 0) return {};
	static constexpr MapCatalog::Value kKinds[] = {
		MapCatalog::Value::INFANTRY,
		MapCatalog::Value::UNIT,
		MapCatalog::Value::AIRCRAFT
	};
	int offset = index;
	for (MapCatalog::Value kind : kKinds) {
		auto const & items = lists.All(kind);
		if (offset < static_cast<int>(items.size())) return items[static_cast<size_t>(offset)].Id;
		offset -= static_cast<int>(items.size());
	}
	return {};
}


std::string Member_Line(MapValue::Lists const & lists, MapLogic::Member const & member, bool & missing)
{
	std::string name;
	bool const found = Find_Techno_Display(lists, member.Type, name);
	missing = !found || member.Count <= 0;
	return std::to_string(member.Count) + " " + name;
}


long long TaskForce_Cost(MapLogic::TaskForce const & tf, bool & available)
{
	if (InfantryTypes.Count() <= 0 && UnitTypes.Count() <= 0 && AircraftTypes.Count() <= 0) {
		available = false;
		return 0;
	}
	available = true;
	long long total = 0;
	for (MapLogic::Member const & m : tf.Members) {
		if (m.Count <= 0 || m.Type.empty()) continue;
		int unit_cost = 0;
		int idx = InfantryTypeClass::From_Name(m.Type.c_str());
		if (idx != INFANTRY_NONE && idx >= 0 && idx < InfantryTypes.Count() && InfantryTypes[idx] != nullptr) {
			unit_cost = InfantryTypes[idx]->Raw_Cost();
		} else {
			idx = UnitTypeClass::From_Name(m.Type.c_str());
			if (idx != UNIT_NONE && idx >= 0 && idx < UnitTypes.Count() && UnitTypes[idx] != nullptr) {
				unit_cost = UnitTypes[idx]->Raw_Cost();
			} else {
				idx = AircraftTypeClass::From_Name(m.Type.c_str());
				if (idx != AIRCRAFT_NONE && idx >= 0 && idx < AircraftTypes.Count() && AircraftTypes[idx] != nullptr) {
					unit_cost = AircraftTypes[idx]->Raw_Cost();
				}
			}
		}
		if (unit_cost > 0) total += static_cast<long long>(m.Count) * static_cast<long long>(unit_cost);
	}
	return total;
}


// What a script line says and whether something is wrong with it, computed in one pass and kept until the map changes.
struct SaidScriptStep {
	std::string Text;
	bool Faulty = false;
};


SaidScriptStep Build_Script_Step_Said(MapLogic::Map const & map, MapValue::Lists const & lists, MapLogic::Step const & step, int step_count)
{
	int const id = step.Id();
	if (id < 0) return {{}, true};
	MapCatalog::Entry const * entry = MapCatalog::Script_Action(id);
	if (entry == nullptr) return {"Unknown (" + std::to_string(id) + ")", true};

	bool faulty = entry->Dead;
	if (entry->Id == 6) {
		int target = 0;
		if (!Parse_Int(step.Get(1), target) || target < 1 || target > step_count) faulty = true;
	}
	if (entry->Params.empty()) return {entry->Name, faulty};

	std::string out = entry->Name;
	bool any = false;
	for (MapCatalog::Param const & param : entry->Params) {
		MapValue::Shown const shown = MapValue::Show(map, lists, param, step);
		if (shown.Missing) faulty = true;
		if (param.Optional) {
			std::string const val = step.Get(static_cast<size_t>(param.Slot));
			std::string_view const sv = Trim(val);
			if (sv.empty() || sv == "0") continue;
		}
		if (shown.Text.empty()) continue;
		out += any ? ", " : ": ";
		out += shown.Text;
		any = true;
	}
	return {std::move(out), faulty};
}


struct ScriptSaidCache {
	std::string ScriptId;
	std::uint64_t Revision = 0;
	std::vector<std::optional<SaidScriptStep>> Lines;

	SaidScriptStep const & Say(MapLogic::Map const & map, MapValue::Lists const & lists, MapLogic::Script const & sc, int index)
	{
		if (ScriptId != sc.Id || Revision != MapSession::Revision() || Lines.size() != sc.Steps.size()) {
			ScriptId = sc.Id;
			Revision = MapSession::Revision();
			Lines.assign(sc.Steps.size(), std::nullopt);
		}
		std::optional<SaidScriptStep> & line = Lines[static_cast<size_t>(index)];
		if (!line) {
			line = Build_Script_Step_Said(map, lists, sc.Steps[static_cast<size_t>(index)], static_cast<int>(sc.Steps.size()));
		}
		return *line;
	}
};


void Step_Waypoint_On_Copy(MapLogic::Map const & map, MapLogic::Step & step)
{
	MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
	if (entry == nullptr) return;
	for (MapCatalog::Param const & param : entry->Params) {
		if (param.Kind == MapCatalog::Value::WAYPOINT) {
			int wp = -1;
			if (Parse_Int(step.Get(static_cast<size_t>(param.Slot)), wp) && wp >= 0 && wp < INT_MAX && map.Get_Waypoint(wp + 1).has_value()) {
				MapValue::Set(*entry, param, step, std::to_string(wp + 1));
			}
		} else if (param.Kind == MapCatalog::Value::WAYPOINT_LETTER) {
			int const wp = MapValue::Waypoint_Number(step.Get(static_cast<size_t>(param.Slot)));
			if (wp >= 0 && wp < INT_MAX && map.Get_Waypoint(wp + 1).has_value()) {
				MapValue::Set(*entry, param, step, MapValue::Waypoint_Letters(wp + 1));
			}
		}
	}
}


int Team_Flag_Group(std::string_view key, int & order)
{
	static constexpr std::string_view kCreation[] = {
		"Autocreate", "Prebuild", "Recruiter", "Reinforce", "AreTeamMembersRecruitable", "Full", "OnTransOnly"
	};
	static constexpr std::string_view kTravel[] = {
		"Droppod", "Loadable", "TransportsReturnOnUnload", "GuardSlower", "AvoidThreats", "IonImmune"
	};
	static constexpr std::string_view kCombat[] = {
		"Aggressive", "Suicide", "Annoyance", "Whiner", "IsBaseDefense", "OnlyTargetHouseEnemy"
	};
	for (int i = 0; i < static_cast<int>(std::size(kCreation)); ++i) {
		if (key == kCreation[i]) {order = i; return 0;}
	}
	for (int i = 0; i < static_cast<int>(std::size(kTravel)); ++i) {
		if (key == kTravel[i]) {order = i; return 1;}
	}
	for (int i = 0; i < static_cast<int>(std::size(kCombat)); ++i) {
		if (key == kCombat[i]) {order = i; return 2;}
	}
	order = 100;
	return -1;
}


char const * Team_Field_Undo(MapCatalog::Field const & field)
{
	std::string_view const key = field.Key != nullptr ? std::string_view(field.Key) : std::string_view();
	if (key == "House") return "Change house";
	if (key == "TaskForce") return "Change task force";
	if (key == "Script") return "Change script";
	if (key == "Waypoint") return "Change waypoint";
	if (key == "Tag") return "Change tag";
	if (key == "VeteranLevel") return "Change veterancy";
	if (key == "Priority") return "Change priority";
	if (key == "Max") return "Change max active";
	if (key == "Group") return "Change group";
	if (key == "SkirmishGroup") return "Change skirmish group";
	if (key == "Loadable") return "Toggle loadable";
	if (key == "Full") return "Toggle start full";
	if (key == "Annoyance") return "Toggle annoyance";
	if (key == "GuardSlower") return "Toggle guard slower";
	if (key == "Recruiter") return "Toggle recruiter";
	if (key == "Autocreate") return "Toggle autocreate";
	if (key == "Prebuild") return "Toggle prebuild";
	if (key == "Reinforce") return "Toggle reinforce";
	if (key == "Droppod") return "Toggle drop pod";
	if (key == "Whiner") return "Toggle whiner";
	if (key == "Suicide") return "Toggle suicide";
	if (key == "Aggressive") return "Toggle aggressive";
	if (key == "OnTransOnly") return "Toggle tag transports";
	if (key == "AvoidThreats") return "Toggle avoid threats";
	if (key == "IonImmune") return "Toggle ion immune";
	if (key == "IsBaseDefense") return "Toggle base defense";
	if (key == "OnlyTargetHouseEnemy") return "Toggle enemy target";
	if (key == "TransportsReturnOnUnload") return "Toggle transport return";
	if (key == "AreTeamMembersRecruitable") return "Toggle recruitable";
	return field.Kind == MapCatalog::Value::YESNO ? "Toggle team flag" : "Change team";
}


int Find_Field_Index(std::span<MapCatalog::Field const> fields, std::string_view key)
{
	for (int i = 0; i < static_cast<int>(fields.size()); ++i) {
		if (!fields[static_cast<size_t>(i)].Unused && fields[static_cast<size_t>(i)].Key != nullptr
			&& std::string_view(fields[static_cast<size_t>(i)].Key) == key) {
			return i;
		}
	}
	return -1;
}


class TeamTabClass : public LogicTabClass
{
	public:
		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::TEAM;}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			MapLogic::Map const map = page.Map();
			if (id.empty()) {
				Draw_Empty_Tab(page, canvas, area, "No teams yet.");
				return;
			}
			if (!map.Has(MapLogic::Kind::TEAM, id)) {
				bool const global = In_List_Icase(map.Below().Teams, id) || In_List_Icase(map.Below().TeamsAfterMap, id);
				Draw_Empty_Tab(page, canvas, area, global ? "Game team (read-only)." : "Team not found.", !global);
				return;
			}
			if (id != LastId) {
				LastId = id;
				TfPreview = {};
				ScriptPreview = {};
			}

			auto const fields = MapCatalog::Team_Fields();
			int const idx_house = Find_Field_Index(fields, "House");
			int const idx_tf = Find_Field_Index(fields, "TaskForce");
			int const idx_script = Find_Field_Index(fields, "Script");
			int const idx_wp = Find_Field_Index(fields, "Waypoint");
			int const idx_tag = Find_Field_Index(fields, "Tag");

			std::vector<int> number_fields;
			struct FlagSlot {int Index; int Order;};
			std::array<std::vector<FlagSlot>, 3> flag_cols;

			for (int i = 0; i < static_cast<int>(fields.size()); ++i) {
				MapCatalog::Field const & f = fields[static_cast<size_t>(i)];
				if (f.Unused || f.Key == nullptr) continue;
				if (i == idx_house || i == idx_tf || i == idx_script || i == idx_wp || i == idx_tag) continue;
				if (f.Kind == MapCatalog::Value::YESNO) {
					int order = 100;
					int col = Team_Flag_Group(f.Key, order);
					if (col < 0) {
						col = 0;
						if (flag_cols[1].size() < flag_cols[static_cast<size_t>(col)].size()) col = 1;
						if (flag_cols[2].size() < flag_cols[static_cast<size_t>(col)].size()) col = 2;
					}
					flag_cols[static_cast<size_t>(col)].push_back({i, order});
				} else {
					number_fields.push_back(i);
				}
			}
			for (auto & col : flag_cols) {
				std::stable_sort(col.begin(), col.end(), [](FlagSlot const & a, FlagSlot const & b) {return a.Order < b.Order;});
			}

			float const in_x = area.X + PAD_X;
			float const in_w = area.W - PAD_X * 2.0f;
			float const gap = LogicPageClass::GAP;

			// Head and numeric fields.
			float const head_h = 356.0f;
			page.Panel(canvas, area.X, area.Y, area.W, head_h);

			float const r1_y = area.Y + PAD_Y;
			float const name_w = 1180.0f;
			float const house_w = in_w - name_w - USED_W - gap * 2.0f;

			std::string const raw_name = map.Get_Field(MapLogic::Kind::TEAM, id, "Name");
			std::string const shown_name = raw_name.empty() ? id : Shown_Name(raw_name);
			page.Label(canvas, in_x, r1_y, name_w, "Name");
			page.Text_Field(CTRL_NAME, 0, in_x, r1_y + 32.0f, name_w, LogicPageClass::FIELD, shown_name, MapLogic::MAX_NAME, ";");
			std::string const id_tip = "ID: " + id;
			page.Tip(in_x, r1_y, name_w, LogicPageClass::LABELLED, id_tip.c_str());

			if (idx_house >= 0) {
				Paint_Value_Field(page, canvas, map, id, fields, idx_house, in_x + name_w + gap, r1_y, house_w);
			}
			page.Used_By(canvas, in_x + in_w - USED_W, r1_y + 32.0f, USED_W, MapLogic::Kind::TEAM, id);

			float const r2_y = r1_y + LogicPageClass::LABELLED + 20.0f;
			float const tf_w = 620.0f;
			float const sc_w = 620.0f;
			float const wp_w = 560.0f;
			float const tag_w = in_w - tf_w - sc_w - wp_w - gap * 3.0f;
			if (idx_tf >= 0) Paint_Value_Field(page, canvas, map, id, fields, idx_tf, in_x, r2_y, tf_w);
			if (idx_script >= 0) Paint_Value_Field(page, canvas, map, id, fields, idx_script, in_x + tf_w + gap, r2_y, sc_w);
			if (idx_wp >= 0) Paint_Value_Field(page, canvas, map, id, fields, idx_wp, in_x + tf_w + sc_w + gap * 2.0f, r2_y, wp_w);
			if (idx_tag >= 0) Paint_Value_Field(page, canvas, map, id, fields, idx_tag, in_x + tf_w + sc_w + wp_w + gap * 3.0f, r2_y, tag_w);

			float const r3_y = r2_y + LogicPageClass::LABELLED + 20.0f;
			int const num_count = static_cast<int>(number_fields.size());
			if (num_count > 0) {
				float const num_w = (in_w - gap * static_cast<float>(num_count - 1)) / static_cast<float>(num_count);
				for (int i = 0; i < num_count; ++i) {
					Paint_Value_Field(page, canvas, map, id, fields, number_fields[static_cast<size_t>(i)],
						in_x + static_cast<float>(i) * (num_w + gap), r3_y, num_w);
				}
			}

			// Yes/no flags grouped in three columns.
			float const flags_y = area.Y + head_h + gap;
			int max_rows = 1;
			for (auto const & col : flag_cols) {
				max_rows = std::max(max_rows, static_cast<int>(col.size()));
			}
			float check_h = 56.0f;
			float check_step = 62.0f;
			float flags_h = 66.0f + static_cast<float>(max_rows) * check_step - (check_step - check_h) + 18.0f;
			float const max_flags_h = (area.Y + area.H) - flags_y;
			if (flags_h > max_flags_h) {
				check_step = std::max(50.0f, (max_flags_h - 84.0f) / static_cast<float>(max_rows));
				check_h = std::max(46.0f, check_step - 4.0f);
				flags_h = std::min(max_flags_h, 66.0f + static_cast<float>(max_rows) * check_step + 18.0f);
			}
			page.Panel(canvas, area.X, flags_y, area.W, flags_h);

			static constexpr char const * kGroupNames[3] = {"Creation", "Travel", "Combat"};
			float const col_gap = 28.0f;
			float const col_w = (in_w - col_gap * 2.0f) / 3.0f;
			for (int c = 0; c < 3; ++c) {
				float const cx = in_x + static_cast<float>(c) * (col_w + col_gap);
				canvas.Text(cx + 14.0f, flags_y + 18.0f, kGroupNames[c], SHELL_FONT_MONO, 24.0f, SHELL_MUTED);
				Shell_Row_Rule(canvas, cx, flags_y + 54.0f, col_w);
				auto const & col = flag_cols[static_cast<size_t>(c)];
				for (int r = 0; r < static_cast<int>(col.size()); ++r) {
					int const fidx = col[static_cast<size_t>(r)].Index;
					MapCatalog::Field const & f = fields[static_cast<size_t>(fidx)];
					float const fy = flags_y + 66.0f + static_cast<float>(r) * check_step;
					std::string const raw = map.Get_Field(MapLogic::Kind::TEAM, id, f.Key);
					bool const def_on = Parse_Bool(f.Default != nullptr ? f.Default : "", false);
					bool const on = Parse_Bool(raw, def_on);
					char const * label = f.Label != nullptr ? f.Label : f.Key;
					page.Check_Field(CTRL_FIELD_BASE + fidx, 0, cx, fy, col_w, check_h, label, on);
					if (f.Help != nullptr && f.Help[0] != '\0') {
						page.Tip(cx, fy, col_w, check_h, f.Help);
					}
				}
			}

			// Compact previews of the assigned task force and script below, when space permits.
			float const prev_y = flags_y + flags_h + gap;
			float const prev_h = (area.Y + area.H) - prev_y;
			if (prev_h >= 180.0f) {
				float const half_w = (area.W - gap) * 0.5f;
				Paint_TaskForce_Preview(page, canvas, map, id, area.X, prev_y, half_w, prev_h);
				Paint_Script_Preview(page, canvas, map, id, area.X + half_w + gap, prev_y, area.W - half_w - gap, prev_h);
			}
		}

		void Text_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & text) override
		{
			if (control != CTRL_NAME || id.empty()) return;
			MapLogic::Map const map = page.Map();
			if (!map.Has(MapLogic::Kind::TEAM, id)) return;
			std::string const raw = map.Get_Field(MapLogic::Kind::TEAM, id, "Name");
			if (raw.empty() && text == id) return;
			if (!raw.empty() && Shown_Name(raw) == text) return;
			page.Change("Rename team", [&](MapLogic::Map & m) {m.Rename(MapLogic::Kind::TEAM, id, text);});
		}

		bool Value_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & raw) override
		{
			if (id.empty() || control < CTRL_FIELD_BASE) return false;
			auto const fields = MapCatalog::Team_Fields();
			int const idx = control - CTRL_FIELD_BASE;
			if (idx < 0 || idx >= static_cast<int>(fields.size())) return false;
			MapCatalog::Field const & f = fields[static_cast<size_t>(idx)];
			if (f.Unused || f.Key == nullptr) return false;

			MapLogic::Map const map = page.Map();
			if (!map.Has(MapLogic::Kind::TEAM, id)) return false;
			std::string const cur = map.Get_Field(MapLogic::Kind::TEAM, id, f.Key);
			if (cur == raw) return true;
			if (cur.empty() && Matches_Default(f, raw)) return true;

			bool ok = false;
			page.Change(Team_Field_Undo(f), [&](MapLogic::Map & m) {
				ok = m.Set_Field(MapLogic::Kind::TEAM, id, f.Key, raw);
			});
			return ok;
		}

		void Map_Answered(LogicPageClass & page, std::string const & id, int control, int arg, MapSession::Answer const & answer) override
		{
			if (answer.What == MapSession::Pick::WAYPOINT && answer.Waypoint >= 0) {
				Value_Entered(page, id, control, arg, MapValue::Waypoint_Letters(answer.Waypoint));
			}
		}

		void Checked(LogicPageClass & page, std::string const & id, int control, int, bool on) override
		{
			if (id.empty() || control < CTRL_FIELD_BASE) return;
			auto const fields = MapCatalog::Team_Fields();
			int const idx = control - CTRL_FIELD_BASE;
			if (idx < 0 || idx >= static_cast<int>(fields.size())) return;
			MapCatalog::Field const & f = fields[static_cast<size_t>(idx)];
			if (f.Unused || f.Key == nullptr || f.Kind != MapCatalog::Value::YESNO) return;

			MapLogic::Map const map = page.Map();
			if (!map.Has(MapLogic::Kind::TEAM, id)) return;
			std::string const cur = map.Get_Field(MapLogic::Kind::TEAM, id, f.Key);
			bool const def_on = Parse_Bool(f.Default != nullptr ? f.Default : "", false);
			if (cur.empty() && on == def_on) return;
			if (!cur.empty() && Parse_Bool(cur, def_on) == on) return;

			page.Change(Team_Field_Undo(f), [&](MapLogic::Map & m) {
				m.Set_Field(MapLogic::Kind::TEAM, id, f.Key, on ? "yes" : "no");
			});
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int) override
		{
			if (id.empty()) return;
			MapLogic::Map const map = page.Map();
			if (!map.Has(MapLogic::Kind::TEAM, id)) return;
			if (control == CTRL_OPEN_TF) {
				std::string const tf_id = map.Get_Field(MapLogic::Kind::TEAM, id, "TaskForce");
				if (map.Has(MapLogic::Kind::TASKFORCE, tf_id)) {
					page.Go_To(MapLogic::Kind::TASKFORCE, tf_id);
				}
				return;
			}
			if (control == CTRL_OPEN_SCRIPT) {
				std::string const sc_id = map.Get_Field(MapLogic::Kind::TEAM, id, "Script");
				if (map.Has(MapLogic::Kind::SCRIPT, sc_id)) {
					int const where = ScriptPreview.Current >= 0 ? ScriptPreview.Current : 0;
					page.Go_To(MapLogic::Kind::SCRIPT, sc_id, MapLogic::Reference::By::SCRIPT, where);
				}
			}
		}

		void Row_Chosen(LogicPageClass & page, std::string const & id, int control, int index, bool twice) override
		{
			if (id.empty()) return;
			if (control == CTRL_TF_PREVIEW) {
				TfPreview.Current = index;
				if (!twice) return;
				MapLogic::Map const map = page.Map();
				std::string const tf_id = map.Get_Field(MapLogic::Kind::TEAM, id, "TaskForce");
				if (map.Has(MapLogic::Kind::TASKFORCE, tf_id)) {
					page.Go_To(MapLogic::Kind::TASKFORCE, tf_id);
				}
				return;
			}
			if (control == CTRL_SCRIPT_PREVIEW) {
				ScriptPreview.Current = index;
				if (!twice) return;
				MapLogic::Map const map = page.Map();
				std::string const sc_id = map.Get_Field(MapLogic::Kind::TEAM, id, "Script");
				if (map.Has(MapLogic::Kind::SCRIPT, sc_id)) {
					page.Go_To(MapLogic::Kind::SCRIPT, sc_id, MapLogic::Reference::By::SCRIPT, index);
				}
			}
		}

	private:
		enum {
			CTRL_NAME = 100,
			CTRL_FIELD_BASE = 110,
			CTRL_OPEN_TF = 200,
			CTRL_OPEN_SCRIPT = 201,
			CTRL_TF_PREVIEW = 202,
			CTRL_SCRIPT_PREVIEW = 203
		};

		static void Paint_Value_Field(LogicPageClass & page, ShellCanvasClass & canvas, MapLogic::Map const & map,
			std::string const & id, std::span<MapCatalog::Field const> fields, int idx, float x, float y, float w)
		{
			MapCatalog::Field const & f = fields[static_cast<size_t>(idx)];
			std::string const raw = map.Get_Field(MapLogic::Kind::TEAM, id, f.Key);
			// Pass the default explicitly so picker Choices marks the default when the key is absent.
			std::string const shown = (raw.empty() && f.Default != nullptr && f.Default[0] != '\0')
				? std::string(f.Default)
				: raw;
			page.Value_Field(canvas, CTRL_FIELD_BASE + idx, 0, x, y, w, f, shown);
		}

		void Paint_TaskForce_Preview(LogicPageClass & page, ShellCanvasClass & canvas, MapLogic::Map const & map,
			std::string const & id, float x, float y, float w, float h)
		{
			page.Panel(canvas, x, y, w, h);
			float const px = x + PAD_X;
			float const pw = w - PAD_X * 2.0f;
			float const open_w = 192.0f;
			float const open_h = LogicPageClass::FIELD;

			std::string const tf_id = map.Get_Field(MapLogic::Kind::TEAM, id, "TaskForce");
			bool const no_tf = tf_id.empty() || Equals_Icase(tf_id, "<none>");
			auto const tf = no_tf ? std::nullopt : map.Get_TaskForce(tf_id);
			bool const can_open = tf.has_value();

			page.Fit_Field(canvas, px, Text_Y(y + 18.0f, open_h, 26.0f), pw - open_w - 16.0f, "Task force units", SHELL_FONT_DISPLAY, 26.0f, SHELL_SOFT);
			page.Form_Button(CTRL_OPEN_TF, 0, px + pw - open_w, y + 18.0f, open_w, open_h, "Open", can_open);
			Shell_Row_Rule(canvas, px, y + 90.0f, pw);

			float const list_y = y + 102.0f;
			float const avail_h = h - 102.0f - 20.0f;
			if (no_tf) {
				page.Fit_Field(canvas, px, list_y + 12.0f, pw, "No task force selected.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
				return;
			}
			if (!tf) {
				bool const global = In_List_Icase(map.Below().TaskForces, tf_id);
				page.Fit_Field(canvas, px, list_y + 12.0f, pw,
					global ? "Game task force (read-only)." : "Task force not found.", SHELL_FONT_BODY, 30.0f,
					global ? SHELL_MUTED : SHELL_AMBER);
				return;
			}
			int const count = static_cast<int>(tf->Members.size());
			if (count <= 0) {
				page.Fit_Field(canvas, px, list_y + 12.0f, pw, "No units in this task force.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
				return;
			}
			if (TfPreview.Current >= count) TfPreview.Current = count - 1;

			bool cost_ok = false;
			long long const total_cost = TaskForce_Cost(*tf, cost_ok);
			float const foot_h = cost_ok && avail_h >= 160.0f ? 44.0f : 0.0f;
			float const list_h = foot_h > 0.0f ? avail_h - foot_h - 8.0f : avail_h;

			std::vector<int> rows;
			rows.reserve(static_cast<size_t>(count));
			for (int i = 0; i < count; ++i) rows.push_back(i);

			MapValue::Lists const & lists = page.Lists();
			page.List(CTRL_TF_PREVIEW, px, list_y, pw, list_h, LogicPageClass::LINE, TfPreview, rows,
				[&](ShellCanvasClass & cv, int idx, float rx, float ry, float rw, float rh, bool cur) {
					bool missing = false;
					std::string const line = Member_Line(lists, tf->Members[static_cast<size_t>(idx)], missing);
					unsigned const ink = missing ? SHELL_AMBER : (cur ? SHELL_WHITE : SHELL_SOFT);
					page.Fit_Field(cv, rx + 18.0f, Text_Y(ry, rh, 28.0f), std::max(16.0f, rw - 32.0f), line.c_str(), SHELL_FONT_BODY, 28.0f, ink);
				});
			if (foot_h > 0.0f) {
				std::string const cost_line = "Cost: " + std::to_string(total_cost);
				page.Fit_Field(canvas, px + 18.0f, list_y + list_h + 14.0f, pw - 32.0f, cost_line.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
			}
		}

		void Paint_Script_Preview(LogicPageClass & page, ShellCanvasClass & canvas, MapLogic::Map const & map,
			std::string const & id, float x, float y, float w, float h)
		{
			page.Panel(canvas, x, y, w, h);
			float const px = x + PAD_X;
			float const pw = w - PAD_X * 2.0f;
			float const open_w = 192.0f;
			float const open_h = LogicPageClass::FIELD;

			std::string const sc_id = map.Get_Field(MapLogic::Kind::TEAM, id, "Script");
			bool const no_sc = sc_id.empty() || Equals_Icase(sc_id, "<none>");
			auto const sc = no_sc ? std::nullopt : map.Get_Script(sc_id);
			bool const can_open = sc.has_value();

			page.Fit_Field(canvas, px, Text_Y(y + 18.0f, open_h, 26.0f), pw - open_w - 16.0f, "Script steps", SHELL_FONT_DISPLAY, 26.0f, SHELL_SOFT);
			page.Form_Button(CTRL_OPEN_SCRIPT, 0, px + pw - open_w, y + 18.0f, open_w, open_h, "Open", can_open);
			Shell_Row_Rule(canvas, px, y + 90.0f, pw);

			float const list_y = y + 102.0f;
			float const list_h = h - 102.0f - 20.0f;
			if (no_sc) {
				page.Fit_Field(canvas, px, list_y + 12.0f, pw, "No script selected.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
				return;
			}
			if (!sc) {
				bool const global = In_List_Icase(map.Below().Scripts, sc_id);
				page.Fit_Field(canvas, px, list_y + 12.0f, pw,
					global ? "Game script (read-only)." : "Script not found.", SHELL_FONT_BODY, 30.0f,
					global ? SHELL_MUTED : SHELL_AMBER);
				return;
			}
			int const count = static_cast<int>(sc->Steps.size());
			if (count <= 0) {
				page.Fit_Field(canvas, px, list_y + 12.0f, pw, "No steps in this script.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
				return;
			}
			if (ScriptPreview.Current >= count) ScriptPreview.Current = count - 1;

			std::vector<int> rows;
			rows.reserve(static_cast<size_t>(count));
			for (int i = 0; i < count; ++i) rows.push_back(i);

			MapValue::Lists const & lists = page.Lists();
			page.List(CTRL_SCRIPT_PREVIEW, px, list_y, pw, list_h, LogicPageClass::LINE, ScriptPreview, rows,
				[&](ShellCanvasClass & cv, int idx, float rx, float ry, float rw, float rh, bool cur) {
					SaidScriptStep const & said = SaidScript.Say(map, lists, *sc, idx);
					char num_buf[16];
					std::snprintf(num_buf, sizeof(num_buf), "%d.", idx + 1);
					cv.Text(rx + 18.0f, ry + 15.0f, num_buf, SHELL_FONT_MONO, 24.0f, SHELL_MUTED);
					std::string const line = Shown_Name(said.Text);
					unsigned const ink = said.Faulty ? SHELL_AMBER : (cur ? SHELL_WHITE : SHELL_SOFT);
					page.Fit_Field(cv, rx + 78.0f, Text_Y(ry, rh, 28.0f), std::max(24.0f, rw - 94.0f), line.c_str(), SHELL_FONT_BODY, 28.0f, ink);
				});
		}

		std::string LastId;
		ShellListState TfPreview;
		ShellListState ScriptPreview;
		ScriptSaidCache SaidScript;
};


class TaskForceTabClass : public LogicTabClass
{
	public:
		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::TASKFORCE;}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			MapLogic::Map const map = page.Map();
			if (id.empty()) {
				Draw_Empty_Tab(page, canvas, area, "No task forces yet.");
				return;
			}
			auto const tf = map.Get_TaskForce(id);
			if (!tf) {
				bool const global = In_List_Icase(map.Below().TaskForces, id);
				Draw_Empty_Tab(page, canvas, area, global ? "Game task force (read-only)." : "Task force not found.", !global);
				return;
			}

			int const count = static_cast<int>(tf->Members.size());
			if (id != LastId) {
				LastId = id;
				MembersList.Current = count > 0 ? 0 : -1;
				MembersList.Scroll = 0;
			}
			if (count <= 0) {
				MembersList.Current = -1;
				MembersList.Scroll = 0;
			} else if (MembersList.Current < 0 || MembersList.Current >= count) {
				MembersList.Current = std::clamp(MembersList.Current, 0, count - 1);
			}

			float const in_x = area.X + PAD_X;
			float const in_w = area.W - PAD_X * 2.0f;
			float const gap = LogicPageClass::GAP;

			// Header: Name, Group, total Cost, Used_By.
			float const head_h = 132.0f;
			page.Panel(canvas, area.X, area.Y, area.W, head_h);

			float const r1_y = area.Y + PAD_Y;
			float const group_w = 280.0f;
			bool cost_ok = false;
			long long const total_cost = TaskForce_Cost(*tf, cost_ok);
			float const cost_w = cost_ok ? 300.0f : 0.0f;
			float const name_w = in_w - group_w - USED_W - gap * 2.0f - (cost_ok ? cost_w + gap : 0.0f);

			page.Label(canvas, in_x, r1_y, name_w, "Name");
			page.Text_Field(CTRL_NAME, 0, in_x, r1_y + 32.0f, name_w, LogicPageClass::FIELD, Shown_Name(tf->Name), MapLogic::MAX_NAME, ";");
			std::string const id_tip = "ID: " + id;
			page.Tip(in_x, r1_y, name_w, LogicPageClass::LABELLED, id_tip.c_str());

			float const group_x = in_x + name_w + gap;
			page.Label(canvas, group_x, r1_y, group_w, "Group");
			page.Number_Field(CTRL_GROUP, 0, group_x, r1_y + 32.0f, group_w, LogicPageClass::FIELD, tf->Group, -2, 99999);
			page.Tip(group_x, r1_y, group_w, LogicPageClass::LABELLED, "Recruiting group (-1 for none, -2 for any).");

			if (cost_ok) {
				float const cost_x = group_x + group_w + gap;
				page.Label(canvas, cost_x, r1_y, cost_w, "Cost");
				Shell_Quiet_Ground(canvas, cost_x, r1_y + 32.0f, cost_w, LogicPageClass::FIELD, false);
				std::string const cost_text = std::to_string(total_cost);
				page.Fit_Field(canvas, cost_x + 18.0f, Text_Y(r1_y + 32.0f, LogicPageClass::FIELD, 30.0f),
					cost_w - 36.0f, cost_text.c_str(), SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
				page.Tip(cost_x, r1_y, cost_w, LogicPageClass::LABELLED, "Combined credit cost of all units.");
			}

			page.Used_By(canvas, in_x + in_w - USED_W, r1_y + 32.0f, USED_W, MapLogic::Kind::TASKFORCE, id);

			// Body: Members list on left, count and unit picker on right.
			float const body_y = area.Y + head_h + gap;
			float const body_h = (area.Y + area.H) - body_y;
			page.Panel(canvas, area.X, body_y, area.W, body_h);

			MapValue::Lists const & lists = page.Lists();
			page.Lines(canvas, CTRL_LINES, in_x, body_y + PAD_Y, LINES_W, body_h - PAD_Y * 2.0f, "Members",
				MembersList, count, MapLogic::MAX_MEMBERS,
				[&](int idx) {
					bool missing = false;
					return Member_Line(lists, tf->Members[static_cast<size_t>(idx)], missing);
				},
				[&](int idx) {
					bool missing = false;
					Member_Line(lists, tf->Members[static_cast<size_t>(idx)], missing);
					return missing;
				});

			float const ed_x = in_x + LINES_W + MID_GAP;
			float const ed_w = in_w - LINES_W - MID_GAP;
			float const ed_y = body_y + PAD_Y;
			float const count_w = 260.0f;
			float const unit_w = ed_w - count_w - gap;

			bool const has_sel = MembersList.Current >= 0 && MembersList.Current < count;
			int const sel_count = has_sel ? tf->Members[static_cast<size_t>(MembersList.Current)].Count : 0;
			std::string sel_unit;
			bool sel_missing = false;
			if (has_sel) {
				sel_missing = !Find_Techno_Display(lists, tf->Members[static_cast<size_t>(MembersList.Current)].Type, sel_unit);
			}

			page.Label(canvas, ed_x, ed_y, count_w, "Count");
			page.Number_Field(CTRL_COUNT, 0, ed_x, ed_y + 32.0f, count_w, LogicPageClass::FIELD, sel_count, 1, 999, has_sel);
			page.Tip(ed_x, ed_y, count_w, LogicPageClass::LABELLED, "Number of units of this type.");

			float const unit_x = ed_x + count_w + gap;
			page.Label(canvas, unit_x, ed_y, unit_w, "Unit");
			page.Pick_Field(CTRL_TYPE, 0, unit_x, ed_y + 32.0f, unit_w, LogicPageClass::FIELD, sel_unit, sel_missing, has_sel);
			page.Tip(unit_x, ed_y, unit_w, LogicPageClass::LABELLED, "Infantry, vehicle, or aircraft type.");

			if (!has_sel) {
				page.Fit_Field(canvas, ed_x, ed_y + LogicPageClass::LABELLED + 28.0f, ed_w,
					"Add a unit to this task force.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
			}
		}

		void Text_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & text) override
		{
			if (control != CTRL_NAME || id.empty()) return;
			auto const tf = page.Map().Get_TaskForce(id);
			if (!tf || Shown_Name(tf->Name) == text) return;
			page.Change("Rename task force", [&](MapLogic::Map & m) {m.Rename(MapLogic::Kind::TASKFORCE, id, text);});
		}

		void Number_Entered(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			if (id.empty()) return;
			auto const tf = page.Map().Get_TaskForce(id);
			if (!tf) return;
			if (control == CTRL_GROUP) {
				if (tf->Group == value) return;
				page.Change("Change group", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur) {cur->Group = value; m.Put(*cur);}
				});
				return;
			}
			if (control == CTRL_COUNT) {
				int const sel = MembersList.Current;
				if (sel < 0 || sel >= static_cast<int>(tf->Members.size())) return;
				if (tf->Members[static_cast<size_t>(sel)].Count == value) return;
				page.Change("Change unit count", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur && sel < static_cast<int>(cur->Members.size())) {
						cur->Members[static_cast<size_t>(sel)].Count = value;
						m.Put(*cur);
					}
				});
			}
		}

		void Choices(LogicPageClass & page, std::string const & id, int control, int, std::vector<ShellChoiceType> & choices, int & current) override
		{
			if (control != CTRL_TYPE || id.empty()) return;
			auto const tf = page.Map().Get_TaskForce(id);
			if (!tf) return;
			int const sel = MembersList.Current;
			if (sel < 0 || sel >= static_cast<int>(tf->Members.size())) return;

			std::string const & cur_type = tf->Members[static_cast<size_t>(sel)].Type;
			MapValue::Lists const & lists = page.Lists();
			static constexpr struct {MapCatalog::Value Kind; char const * Group;} kKinds[] = {
				{MapCatalog::Value::INFANTRY, "Infantry"},
				{MapCatalog::Value::UNIT, "Vehicle"},
				{MapCatalog::Value::AIRCRAFT, "Aircraft"}
			};

			current = -1;
			int value = 0;
			for (auto const & k : kKinds) {
				for (MapValue::Item const & item : lists.All(k.Kind)) {
					std::string label = !item.Name.empty() ? Shown_Name(item.Name) : item.Id;
					std::string sub = !item.Name.empty() ? item.Id : std::string();
					choices.push_back({value, std::move(label), std::move(sub), false, 0xFFFFFFFFu, k.Group});
					if (current < 0 && Equals_Icase(item.Id, cur_type)) current = value;
					++value;
				}
			}
			if (current < 0 && !cur_type.empty()) {
				choices.insert(choices.begin(), {-1, cur_type, "Missing", false, 0xFFFFFFFFu, ""});
				current = -1;
			}
		}

		void Picked(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			if (control != CTRL_TYPE || id.empty() || value < 0) return;
			auto const tf = page.Map().Get_TaskForce(id);
			if (!tf) return;
			int const sel = MembersList.Current;
			if (sel < 0 || sel >= static_cast<int>(tf->Members.size())) return;

			std::string const next_type = Techno_Id_At(page.Lists(), value);
			if (next_type.empty() || Equals_Icase(next_type, tf->Members[static_cast<size_t>(sel)].Type)) return;
			page.Change("Change unit type", [&](MapLogic::Map & m) {
				auto cur = m.Get_TaskForce(id);
				if (cur && sel < static_cast<int>(cur->Members.size())) {
					cur->Members[static_cast<size_t>(sel)].Type = next_type;
					m.Put(*cur);
				}
			});
		}

		void Row_Chosen(LogicPageClass &, std::string const &, int control, int index, bool) override
		{
			if (control == CTRL_LINES) MembersList.Current = index;
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int arg) override
		{
			if (control != CTRL_LINES || id.empty()) return;
			auto const tf = page.Map().Get_TaskForce(id);
			if (!tf) return;
			int const count = static_cast<int>(tf->Members.size());
			int const sel = MembersList.Current;

			if (arg == LogicPageClass::LINE_ADD) {
				if (count >= MapLogic::MAX_MEMBERS) return;
				std::string const def_type = First_Techno_Id(page.Lists());
				if (def_type.empty()) return;
				int const insert_at = (sel >= 0 && sel < count) ? sel + 1 : count;
				if (page.Change("Add unit", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur && static_cast<int>(cur->Members.size()) < MapLogic::MAX_MEMBERS) {
						int const at = std::clamp(insert_at, 0, static_cast<int>(cur->Members.size()));
						cur->Members.insert(cur->Members.begin() + at, {1, def_type});
						m.Put(*cur);
					}
				})) {
					MembersList.Current = insert_at;
					Keep_Row_Visible(MembersList, count + 1, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_COPY) {
				if (sel < 0 || sel >= count || count >= MapLogic::MAX_MEMBERS) return;
				int const insert_at = sel + 1;
				if (page.Change("Copy unit", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur && sel < static_cast<int>(cur->Members.size())
						&& static_cast<int>(cur->Members.size()) < MapLogic::MAX_MEMBERS) {
						MapLogic::Member const copy = cur->Members[static_cast<size_t>(sel)];
						cur->Members.insert(cur->Members.begin() + insert_at, copy);
						m.Put(*cur);
					}
				})) {
					MembersList.Current = insert_at;
					Keep_Row_Visible(MembersList, count + 1, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_UP) {
				if (sel <= 0 || sel >= count) return;
				if (page.Change("Move unit up", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur && sel > 0 && sel < static_cast<int>(cur->Members.size())) {
						std::swap(cur->Members[static_cast<size_t>(sel)], cur->Members[static_cast<size_t>(sel - 1)]);
						m.Put(*cur);
					}
				})) {
					MembersList.Current = sel - 1;
					Keep_Row_Visible(MembersList, count, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_DOWN) {
				if (sel < 0 || sel + 1 >= count) return;
				if (page.Change("Move unit down", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur && sel >= 0 && sel + 1 < static_cast<int>(cur->Members.size())) {
						std::swap(cur->Members[static_cast<size_t>(sel)], cur->Members[static_cast<size_t>(sel + 1)]);
						m.Put(*cur);
					}
				})) {
					MembersList.Current = sel + 1;
					Keep_Row_Visible(MembersList, count, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_DELETE) {
				if (sel < 0 || sel >= count) return;
				if (page.Change("Delete unit", [&](MapLogic::Map & m) {
					auto cur = m.Get_TaskForce(id);
					if (cur && sel < static_cast<int>(cur->Members.size())) {
						cur->Members.erase(cur->Members.begin() + sel);
						m.Put(*cur);
					}
				})) {
					MembersList.Current = std::min(sel, count - 2);
					Keep_Row_Visible(MembersList, count - 1, VISIBLE_ROWS);
				}
			}
		}

		bool Key(LogicPageClass & page, std::string const & id, int code, int key) override
		{
			if (id.empty() || page.Is_Taking_Text()) return false;
			bool const no_mod = (key & (WWKEY_CTRL_BIT | WWKEY_ALT_BIT | WWKEY_SHIFT_BIT)) == 0;
			if (no_mod && code == VK_DELETE && page.Has_Focus(CTRL_LINES, 0)) {
				Pressed(page, id, CTRL_LINES, LogicPageClass::LINE_DELETE);
				return true;
			}
			return false;
		}

	private:
		enum {
			CTRL_NAME = 100,
			CTRL_GROUP = 101,
			CTRL_LINES = 102,
			CTRL_COUNT = 103,
			CTRL_TYPE = 104,
			VISIBLE_ROWS = 26
		};

		std::string LastId;
		ShellListState MembersList;
};


class ScriptTabClass : public LogicTabClass
{
	public:
		ScriptTabClass(void) {Sync_Script_Memory();}
		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::SCRIPT;}

		void Show_Line(LogicPageClass & page, std::string const & id, MapLogic::Reference::By part, int where) override
		{
			Sync_Script_Memory();
			if (part != MapLogic::Reference::By::SCRIPT || where < 0) return;
			auto const sc = page.Map().Get_Script(id);
			if (!sc) return;
			_ScriptMem.LastId = id;
			_ScriptMem.StepsList.Current = where;
			Keep_Row_Visible(_ScriptMem.StepsList, static_cast<int>(sc->Steps.size()), VISIBLE_ROWS);
			page.Focus(CTRL_LINES, 0);
		}

		bool Current_Line(int control, MapLogic::Reference::By & part, int & where) const override
		{
			Sync_Script_Memory();
			if (control == CTRL_LINES || control == CTRL_ACTION
				|| (control >= CTRL_PARAM_BASE && control <= CTRL_RAW_PARAM)) {
				if (_ScriptMem.StepsList.Current < 0) return false;
				part = MapLogic::Reference::By::SCRIPT;
				where = _ScriptMem.StepsList.Current;
				return true;
			}
			return false;
		}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			Sync_Script_Memory();
			MapLogic::Map const map = page.Map();
			if (id.empty()) {
				Draw_Empty_Tab(page, canvas, area, "No scripts yet.");
				return;
			}
			auto const sc = map.Get_Script(id);
			if (!sc) {
				bool const global = In_List_Icase(map.Below().Scripts, id);
				Draw_Empty_Tab(page, canvas, area, global ? "Game script (read-only)." : "Script not found.", !global);
				return;
			}

			int const count = static_cast<int>(sc->Steps.size());
			if (id != _ScriptMem.LastId) {
				_ScriptMem.LastId = id;
				_ScriptMem.StepsList.Current = count > 0 ? 0 : -1;
				_ScriptMem.StepsList.Scroll = 0;
			}
			if (count <= 0) {
				_ScriptMem.StepsList.Current = -1;
				_ScriptMem.StepsList.Scroll = 0;
			} else if (_ScriptMem.StepsList.Current < 0 || _ScriptMem.StepsList.Current >= count) {
				_ScriptMem.StepsList.Current = std::clamp(_ScriptMem.StepsList.Current, 0, count - 1);
			}

			float const in_x = area.X + PAD_X;
			float const in_w = area.W - PAD_X * 2.0f;
			float const gap = LogicPageClass::GAP;

			// Header: Name and Used_By.
			float const head_h = 132.0f;
			page.Panel(canvas, area.X, area.Y, area.W, head_h);

			float const r1_y = area.Y + PAD_Y;
			float const name_w = in_w - USED_W - gap;
			page.Label(canvas, in_x, r1_y, name_w, "Name");
			page.Text_Field(CTRL_NAME, 0, in_x, r1_y + 32.0f, name_w, LogicPageClass::FIELD, Shown_Name(sc->Name), MapLogic::MAX_NAME, ";");
			std::string const id_tip = "ID: " + id;
			page.Tip(in_x, r1_y, name_w, LogicPageClass::LABELLED, id_tip.c_str());

			page.Used_By(canvas, in_x + in_w - USED_W, r1_y + 32.0f, USED_W, MapLogic::Kind::SCRIPT, id);

			// Body: Steps list on left, action picker and parameters on right.
			float const body_y = area.Y + head_h + gap;
			float const body_h = (area.Y + area.H) - body_y;
			page.Panel(canvas, area.X, body_y, area.W, body_h);

			MapValue::Lists const & lists = page.Lists();
			// LogicPageClass::Lines draws the 1-based step number itself, so return only the step summary.
			page.Lines(canvas, CTRL_LINES, in_x, body_y + PAD_Y, LINES_W, body_h - PAD_Y * 2.0f, "Steps",
				_ScriptMem.StepsList, count, MapLogic::MAX_STEPS,
				[&](int idx) {return SaidScript.Say(map, lists, *sc, idx).Text;},
				[&](int idx) {return SaidScript.Say(map, lists, *sc, idx).Faulty;});

			float const ed_x = in_x + LINES_W + MID_GAP;
			float const ed_w = in_w - LINES_W - MID_GAP;
			float const ed_y = body_y + PAD_Y;

			bool const has_sel = _ScriptMem.StepsList.Current >= 0 && _ScriptMem.StepsList.Current < count;
			MapLogic::Step const * sel_step = has_sel ? &sc->Steps[static_cast<size_t>(_ScriptMem.StepsList.Current)] : nullptr;
			MapCatalog::Entry const * entry = sel_step != nullptr ? MapCatalog::Script_Action(sel_step->Id()) : nullptr;

			std::string action_shown;
			bool action_missing = false;
			if (has_sel) {
				if (entry != nullptr) {
					action_shown = entry->Name != nullptr ? entry->Name : "";
					action_missing = entry->Dead;
				} else {
					action_shown = "Unknown (" + std::to_string(sel_step->Id()) + ")";
					action_missing = true;
				}
			}

			page.Label(canvas, ed_x, ed_y, ed_w, "Action");
			page.Pick_Field(CTRL_ACTION, 0, ed_x, ed_y + 32.0f, ed_w, LogicPageClass::FIELD, action_shown, action_missing, has_sel);
			if (entry != nullptr && entry->Help != nullptr && entry->Help[0] != '\0') {
				page.Tip(ed_x, ed_y, ed_w, LogicPageClass::LABELLED, entry->Help);
			}

			float const param_y = ed_y + LogicPageClass::LABELLED + gap;
			if (has_sel && entry != nullptr) {
				int const pcount = static_cast<int>(entry->Params.size());
				for (int p = 0; p < pcount; ++p) {
					float const py = param_y + static_cast<float>(p) * (LogicPageClass::LABELLED + gap);
					if (py + LogicPageClass::LABELLED > body_y + body_h - PAD_Y) break;
					page.Value_Field(canvas, CTRL_PARAM_BASE + p, p, ed_x, py, ed_w, entry->Params[static_cast<size_t>(p)], *sel_step);
				}
			} else if (has_sel && entry == nullptr) {
				int raw_val = 0;
				Parse_Int(sel_step->Get(1), raw_val);
				page.Label(canvas, ed_x, param_y, 360.0f, "Parameter");
				page.Number_Field(CTRL_RAW_PARAM, 0, ed_x, param_y + 32.0f, 360.0f, LogicPageClass::FIELD, raw_val, INT_MIN, INT_MAX, true);
			} else if (!has_sel) {
				page.Fit_Field(canvas, ed_x, param_y + 12.0f, ed_w, "Add a step to this script.", SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
			}
		}

		void Text_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & text) override
		{
			if (control != CTRL_NAME || id.empty()) return;
			auto const sc = page.Map().Get_Script(id);
			if (!sc || Shown_Name(sc->Name) == text) return;
			page.Change("Rename script", [&](MapLogic::Map & m) {m.Rename(MapLogic::Kind::SCRIPT, id, text);});
		}

		void Number_Entered(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			if (control != CTRL_RAW_PARAM || id.empty()) return;
			auto const sc = page.Map().Get_Script(id);
			if (!sc) return;
			int const sel = _ScriptMem.StepsList.Current;
			if (sel < 0 || sel >= static_cast<int>(sc->Steps.size())) return;
			std::string const next = std::to_string(value);
			if (sc->Steps[static_cast<size_t>(sel)].Get(1) == next) return;
			page.Change("Edit step", [&](MapLogic::Map & m) {
				auto cur = m.Get_Script(id);
				if (cur && sel < static_cast<int>(cur->Steps.size())) {
					cur->Steps[static_cast<size_t>(sel)].Set(1, next);
					m.Put(*cur);
				}
			});
		}

		void Choices(LogicPageClass & page, std::string const & id, int control, int, std::vector<ShellChoiceType> & choices, int & current) override
		{
			if (control != CTRL_ACTION || id.empty()) return;
			auto const sc = page.Map().Get_Script(id);
			if (!sc) return;
			int const sel = _ScriptMem.StepsList.Current;
			if (sel < 0 || sel >= static_cast<int>(sc->Steps.size())) return;

			int const cur_id = sc->Steps[static_cast<size_t>(sel)].Id();
			current = cur_id;
			auto const actions = MapCatalog::Script_Actions();

			MapCatalog::Entry const * cur_entry = MapCatalog::Script_Action(cur_id);
			if (cur_entry == nullptr) {
				choices.push_back({cur_id, "Unknown (" + std::to_string(cur_id) + ")", "", false, 0xFFFFFFFFu, ""});
			} else if (cur_entry->Dead) {
				choices.push_back({cur_id, cur_entry->Name != nullptr ? cur_entry->Name : "", "", false, 0xFFFFFFFFu,
					cur_entry->Help != nullptr ? cur_entry->Help : ""});
			}
			for (MapCatalog::Entry const & e : actions) {
				if (e.Dead) continue;
				choices.push_back({e.Id, e.Name != nullptr ? e.Name : "", "", false, 0xFFFFFFFFu,
					e.Help != nullptr ? e.Help : ""});
			}
		}

		void Picked(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			if (control != CTRL_ACTION || id.empty()) return;
			auto const sc = page.Map().Get_Script(id);
			if (!sc) return;
			int const sel = _ScriptMem.StepsList.Current;
			if (sel < 0 || sel >= static_cast<int>(sc->Steps.size())) return;
			if (sc->Steps[static_cast<size_t>(sel)].Id() == value) return;
			if (MapCatalog::Script_Action(value) == nullptr) return;

			page.Change("Change step", [&](MapLogic::Map & m) {
				auto cur = m.Get_Script(id);
				if (cur && sel < static_cast<int>(cur->Steps.size())) {
					MapLogic::Step const prev = cur->Steps[static_cast<size_t>(sel)];
					cur->Steps[static_cast<size_t>(sel)] = MapValue::Make(MapValue::Family::SCRIPT, value, &prev);
					m.Put(*cur);
				}
			});
		}

		bool Value_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & raw) override
		{
			Sync_Script_Memory();
			if (id.empty() || control < CTRL_PARAM_BASE || control >= CTRL_RAW_PARAM) return false;
			auto const sc = page.Map().Get_Script(id);
			if (!sc) return false;
			int const sel = _ScriptMem.StepsList.Current;
			if (sel < 0 || sel >= static_cast<int>(sc->Steps.size())) return false;

			MapLogic::Step const & step = sc->Steps[static_cast<size_t>(sel)];
			MapCatalog::Entry const * entry = MapCatalog::Script_Action(step.Id());
			if (entry == nullptr) return false;
			int const p_idx = control - CTRL_PARAM_BASE;
			if (p_idx < 0 || p_idx >= static_cast<int>(entry->Params.size())) return false;
			MapCatalog::Param const & param = entry->Params[static_cast<size_t>(p_idx)];
			if (step.Get(static_cast<size_t>(param.Slot)) == raw) {
				Keep_Row_Visible(_ScriptMem.StepsList, static_cast<int>(sc->Steps.size()), VISIBLE_ROWS);
				return true;
			}

			bool ok = false;
			page.Change("Edit step", [&](MapLogic::Map & m) {
				auto cur = m.Get_Script(id);
				if (cur && sel < static_cast<int>(cur->Steps.size())) {
					MapCatalog::Entry const * e = MapCatalog::Script_Action(cur->Steps[static_cast<size_t>(sel)].Id());
					if (e != nullptr && p_idx < static_cast<int>(e->Params.size())) {
						MapValue::Set(*e, e->Params[static_cast<size_t>(p_idx)], cur->Steps[static_cast<size_t>(sel)], raw);
						ok = m.Put(*cur);
					}
				}
			});
			if (ok) Keep_Row_Visible(_ScriptMem.StepsList, static_cast<int>(sc->Steps.size()), VISIBLE_ROWS);
			return ok;
		}

		void Map_Answered(LogicPageClass & page, std::string const & id, int control, int arg, MapSession::Answer const & answer) override
		{
			if (answer.What == MapSession::Pick::WAYPOINT && answer.Waypoint >= 0) {
				Value_Entered(page, id, control, arg, std::to_string(answer.Waypoint));
			} else if (answer.What == MapSession::Pick::CELL && answer.At.X >= 0 && answer.At.Y >= 0) {
				Value_Entered(page, id, control, arg, std::to_string(answer.At.Y * 1000 + answer.At.X));
			}
		}

		void Row_Chosen(LogicPageClass &, std::string const &, int control, int index, bool) override
		{
			if (control == CTRL_LINES) _ScriptMem.StepsList.Current = index;
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int arg) override
		{
			if (control != CTRL_LINES || id.empty()) return;
			auto const sc = page.Map().Get_Script(id);
			if (!sc) return;
			int const count = static_cast<int>(sc->Steps.size());
			int const sel = _ScriptMem.StepsList.Current;

			if (arg == LogicPageClass::LINE_ADD) {
				if (count >= MapLogic::MAX_STEPS) return;
				int def_action = 0;
				for (MapCatalog::Entry const & e : MapCatalog::Script_Actions()) {
					if (!e.Dead) {def_action = e.Id; break;}
				}
				int const insert_at = (sel >= 0 && sel < count) ? sel + 1 : count;
				if (page.Change("Add step", [&](MapLogic::Map & m) {
					auto cur = m.Get_Script(id);
					if (cur && static_cast<int>(cur->Steps.size()) < MapLogic::MAX_STEPS) {
						int const at = std::clamp(insert_at, 0, static_cast<int>(cur->Steps.size()));
						cur->Steps.insert(cur->Steps.begin() + at, MapValue::Make(MapValue::Family::SCRIPT, def_action));
						m.Put(*cur);
					}
				})) {
					_ScriptMem.StepsList.Current = insert_at;
					Keep_Row_Visible(_ScriptMem.StepsList, count + 1, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_COPY) {
				if (sel < 0 || sel >= count || count >= MapLogic::MAX_STEPS) return;
				int const insert_at = sel + 1;
				if (page.Change("Copy step", [&](MapLogic::Map & m) {
					auto cur = m.Get_Script(id);
					if (cur && sel < static_cast<int>(cur->Steps.size())
						&& static_cast<int>(cur->Steps.size()) < MapLogic::MAX_STEPS) {
						MapLogic::Step copy = cur->Steps[static_cast<size_t>(sel)];
						Step_Waypoint_On_Copy(m, copy);
						cur->Steps.insert(cur->Steps.begin() + insert_at, std::move(copy));
						m.Put(*cur);
					}
				})) {
					_ScriptMem.StepsList.Current = insert_at;
					Keep_Row_Visible(_ScriptMem.StepsList, count + 1, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_UP) {
				if (sel <= 0 || sel >= count) return;
				if (page.Change("Move step up", [&](MapLogic::Map & m) {
					auto cur = m.Get_Script(id);
					if (cur && sel > 0 && sel < static_cast<int>(cur->Steps.size())) {
						std::swap(cur->Steps[static_cast<size_t>(sel)], cur->Steps[static_cast<size_t>(sel - 1)]);
						m.Put(*cur);
					}
				})) {
					_ScriptMem.StepsList.Current = sel - 1;
					Keep_Row_Visible(_ScriptMem.StepsList, count, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_DOWN) {
				if (sel < 0 || sel + 1 >= count) return;
				if (page.Change("Move step down", [&](MapLogic::Map & m) {
					auto cur = m.Get_Script(id);
					if (cur && sel >= 0 && sel + 1 < static_cast<int>(cur->Steps.size())) {
						std::swap(cur->Steps[static_cast<size_t>(sel)], cur->Steps[static_cast<size_t>(sel + 1)]);
						m.Put(*cur);
					}
				})) {
					_ScriptMem.StepsList.Current = sel + 1;
					Keep_Row_Visible(_ScriptMem.StepsList, count, VISIBLE_ROWS);
				}
				return;
			}
			if (arg == LogicPageClass::LINE_DELETE) {
				if (sel < 0 || sel >= count) return;
				if (page.Change("Delete step", [&](MapLogic::Map & m) {
					auto cur = m.Get_Script(id);
					if (cur && sel < static_cast<int>(cur->Steps.size())) {
						cur->Steps.erase(cur->Steps.begin() + sel);
						m.Put(*cur);
					}
				})) {
					_ScriptMem.StepsList.Current = std::min(sel, count - 2);
					Keep_Row_Visible(_ScriptMem.StepsList, count - 1, VISIBLE_ROWS);
				}
			}
		}

		bool Key(LogicPageClass & page, std::string const & id, int code, int key) override
		{
			if (id.empty() || page.Is_Taking_Text()) return false;
			bool const no_mod = (key & (WWKEY_CTRL_BIT | WWKEY_ALT_BIT | WWKEY_SHIFT_BIT)) == 0;
			if (no_mod && code == VK_DELETE && page.Has_Focus(CTRL_LINES, 0)) {
				Pressed(page, id, CTRL_LINES, LogicPageClass::LINE_DELETE);
				return true;
			}

			bool const ctrl = (key & WWKEY_CTRL_BIT) != 0 && (key & WWKEY_ALT_BIT) == 0 && (key & WWKEY_SHIFT_BIT) == 0;
			if (!ctrl) return false;

			if (code == 'C') {
				auto const sc = page.Map().Get_Script(id);
				if (!sc) return false;
				int const sel = _ScriptMem.StepsList.Current;
				if (sel < 0 || sel >= static_cast<int>(sc->Steps.size())) return false;
				_CopiedStep = sc->Steps[static_cast<size_t>(sel)];
				std::string encoded = Encode_Script_Step(*_CopiedStep);
				Clipboard_Utf8(true, encoded);
				return true;
			}

			if (code == 'V') {
				auto const sc = page.Map().Get_Script(id);
				if (!sc || static_cast<int>(sc->Steps.size()) >= MapLogic::MAX_STEPS) return false;

				std::optional<MapLogic::Step> paste;
				std::string clip;
				if (Clipboard_Utf8(false, clip)) {
					paste = Decode_Script_Step(clip);
				}
				if (!paste) paste = _CopiedStep;
				if (!paste) return false;

				int const count = static_cast<int>(sc->Steps.size());
				int const sel = _ScriptMem.StepsList.Current;
				int const insert_at = (sel >= 0 && sel < count) ? sel + 1 : count;
				if (page.Change("Paste step", [&](MapLogic::Map & m) {
					auto cur = m.Get_Script(id);
					if (cur && static_cast<int>(cur->Steps.size()) < MapLogic::MAX_STEPS) {
						int const at = std::clamp(insert_at, 0, static_cast<int>(cur->Steps.size()));
						cur->Steps.insert(cur->Steps.begin() + at, *paste);
						m.Put(*cur);
					}
				})) {
					_ScriptMem.StepsList.Current = insert_at;
					Keep_Row_Visible(_ScriptMem.StepsList, count + 1, VISIBLE_ROWS);
				}
				return true;
			}
			return false;
		}

	private:
		enum {
			CTRL_NAME = 100,
			CTRL_LINES = 101,
			CTRL_ACTION = 102,
			CTRL_PARAM_BASE = 110,
			CTRL_RAW_PARAM = 130,
			VISIBLE_ROWS = 26
		};

		ScriptSaidCache SaidScript;
};

} // namespace


std::unique_ptr<LogicTabClass> Team_Tab(void)
{
	return std::make_unique<TeamTabClass>();
}


std::unique_ptr<LogicTabClass> TaskForce_Tab(void)
{
	return std::make_unique<TaskForceTabClass>();
}


std::unique_ptr<LogicTabClass> Script_Tab(void)
{
	return std::make_unique<ScriptTabClass>();
}
