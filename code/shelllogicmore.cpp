// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shelllogic.h"

#include "shelldialogs.h"

#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

constexpr float PAD = 32.0f;
constexpr float HOUSE_PAD = 28.0f;
constexpr float HOUSE_GAP_Y = 20.0f;
constexpr int ALLIES_COLS = 4;
constexpr int ALLIES_ROWS = 10;
constexpr int ALLIES_PER_PAGE = ALLIES_COLS * ALLIES_ROWS;

// Condition values from aitrig.h (AITriggerEnum).
constexpr int COND_ENEMY_OWNS = 0;
constexpr int COND_HOUSE_OWNS = 1;
constexpr int COND_ENEMY_CREDITS = 4;

// Actions and script steps that touch local variables (taction.hh, tmission.hh).
constexpr int ACT_SET_LOCAL = 56;
constexpr int ACT_CLEAR_LOCAL = 57;
constexpr int ACT_GLOBAL_BY_LOCAL = 121;
constexpr int ACT_LOCAL_BY_CONST = 124;
constexpr int ACT_LOCAL_BY_GLOBAL = 125;
constexpr int ACT_LOCAL_BY_LOCAL = 126;
constexpr int ACT_INC_LOCAL = 127;
constexpr int ACT_DEC_LOCAL = 128;
constexpr int ACT_RAND_LOCAL = 130;
constexpr int ACT_PRINT_LOCAL = 132;


unsigned char Lower_Ascii(unsigned char ch)
{
	return (ch >= 'A' && ch <= 'Z') ? static_cast<unsigned char>(ch + ('a' - 'A')) : ch;
}


bool Same_CI(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(static_cast<unsigned char>(a[i])) != Lower_Ascii(static_cast<unsigned char>(b[i]))) return false;
	}
	return true;
}


std::string Trim(std::string_view s)
{
	size_t b = 0;
	while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
	size_t e = s.size();
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
	return std::string(s.substr(b, e - b));
}


bool Parse_Int(std::string_view s, int & out)
{
	std::string const t = Trim(s);
	if (t.empty()) return false;
	int val = 0;
	auto const [ptr, ec] = std::from_chars(t.data(), t.data() + t.size(), val);
	if (ec != std::errc{} || ptr != t.data() + t.size()) return false;
	out = val;
	return true;
}


bool Parse_Bool(std::string_view raw, bool fallback)
{
	std::string const t = Trim(raw);
	if (t.empty()) return fallback;
	char const c = static_cast<char>(Lower_Ascii(static_cast<unsigned char>(t[0])));
	if (c == 'y' || c == 't' || c == '1') return true;
	if (c == 'n' || c == 'f' || c == '0') return false;
	return fallback;
}


// AITriggerTypeClass::Read_INI parses weights with (unsigned int)atof(tok) (aitrig.cpp:851-866).
int Parse_Weight(std::string const & text)
{
	if (text.empty()) return 0;
	char * end = nullptr;
	double const v = std::strtod(text.c_str(), &end);
	if (end == text.c_str() || !std::isfinite(v) || v < 0.0) return 0;
	if (v > 100000.0) return 100000;
	return static_cast<int>(std::floor(v));
}


std::string Format_Weight(int value, std::string const & previous)
{
	int const clamped = std::clamp(value, 0, 100000);
	if (previous.empty() || previous.find('.') != std::string::npos) {
		return std::to_string(clamped) + ".000000";
	}
	return std::to_string(clamped);
}


float Centered_Text_Y(float y, float h, float size)
{
	return y + h * 0.5f - size * 0.56f;
}


void Paint_Empty(LogicPageClass & page, ShellCanvasClass & canvas, LogicArea const & area, char const * line)
{
	page.Panel(canvas, area.X, area.Y, area.W, area.H);
	page.Fit_Field(canvas, area.X + 40.0f, area.Y + 40.0f, std::max(60.0f, area.W - 80.0f),
		line, SHELL_FONT_BODY, 30.0f, SHELL_MUTED);
}


void Paint_Ref_Row(LogicPageClass & page, ShellCanvasClass & canvas, float x, float y, float w, float h,
	bool current, std::string const & left, std::string const & right)
{
	float const right_w = right.empty() ? 0.0f : std::min(w * 0.46f, 920.0f);
	float const left_w = std::max(60.0f, w - 38.0f - (right.empty() ? 0.0f : right_w + 18.0f));
	page.Fit_Field(canvas, x + 20.0f, Centered_Text_Y(y, h, 26.0f), left_w, left.c_str(),
		SHELL_FONT_BODY, 26.0f, current ? SHELL_WHITE : SHELL_SOFT);
	if (!right.empty()) {
		std::string const shown = page.Fit(canvas, right.c_str(), SHELL_FONT_BODY, 24.0f, right_w);
		canvas.Text(x + w - 18.0f, Centered_Text_Y(y, h, 24.0f), shown.c_str(), SHELL_FONT_BODY, 24.0f,
			current ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT);
	}
}


bool Is_Base_House(MapLogic::Map const & map, std::string_view id)
{
	for (std::string const & base : map.Below().Houses) {
		if (Same_CI(base, id)) return true;
	}
	return false;
}


std::string Player_House(MapLogic::Map const & map)
{
	return Trim(map.Document().Get("Basic", "Player").value_or(""));
}


std::string Find_Map_House_Id(MapLogic::Map const & map, std::string_view name)
{
	for (MapLogic::Row const & row : map.List(MapLogic::Kind::HOUSE)) {
		if (Same_CI(row.Id, name)) return row.Id;
	}
	return {};
}


std::vector<std::string> Split_Allies(std::string_view raw)
{
	std::vector<std::string> out;
	size_t pos = 0;
	while (pos <= raw.size()) {
		size_t const comma = raw.find(',', pos);
		std::string tok = Trim(comma == std::string_view::npos ? raw.substr(pos) : raw.substr(pos, comma - pos));
		if (!tok.empty()) out.push_back(std::move(tok));
		if (comma == std::string_view::npos) break;
		pos = comma + 1;
	}
	return out;
}


bool Has_Ally(std::vector<std::string> const & allies, std::string_view target)
{
	for (std::string const & a : allies) {
		if (Same_CI(a, target)) return true;
	}
	return false;
}


std::string Set_Ally(std::string_view raw, std::string_view target, bool on)
{
	std::vector<std::string> allies = Split_Allies(raw);
	if (on) {
		if (!Has_Ally(allies, target)) allies.emplace_back(target);
	} else {
		allies.erase(std::remove_if(allies.begin(), allies.end(),
			[&](std::string const & a) {return Same_CI(a, target);}), allies.end());
	}
	std::string joined;
	for (size_t i = 0; i < allies.size(); ++i) {
		if (i > 0) joined += ',';
		joined += allies[i];
	}
	return joined;
}


char const * Lookup_Choice_Name(std::span<MapCatalog::Choice const> choices, int value)
{
	for (MapCatalog::Choice const & c : choices) {
		if (c.Number == value) return c.Name;
	}
	return nullptr;
}


struct ObjectOption {
	std::string Id;
	std::string Label;
	bool DuplicateName = false;
};


std::vector<ObjectOption> Collect_Condition_Objects(MapValue::Lists const & lists)
{
	static constexpr MapCatalog::Value KINDS[] = {
		MapCatalog::Value::BUILDING,
		MapCatalog::Value::INFANTRY,
		MapCatalog::Value::UNIT,
		MapCatalog::Value::AIRCRAFT,
	};
	std::vector<ObjectOption> out;
	std::unordered_map<std::string, int> name_counts;
	for (MapCatalog::Value kind : KINDS) {
		for (MapValue::Item const & item : lists.All(kind)) {
			if (item.Id.empty()) continue;
			std::string const label = item.Name.empty() ? item.Id : Shown_Name(item.Name);
			++name_counts[label];
			out.push_back({item.Id, label, false});
		}
	}
	for (ObjectOption & opt : out) {
		auto const it = name_counts.find(opt.Label);
		if (it != name_counts.end() && it->second > 1) opt.DuplicateName = true;
	}
	return out;
}


void Go_To_Reference(LogicPageClass & page, MapLogic::Reference const & ref)
{
	using By = MapLogic::Reference::By;
	switch (ref.From) {
		case By::TRIGGER_LINK:
		case By::TRIGGER_EVENT:
		case By::TRIGGER_ACTION:
		case By::TRIGGER_HOUSE:
			page.Go_To(MapLogic::Kind::TRIGGER, ref.Id, ref.From, ref.Where);
			return;
		case By::TAG:
			if (auto const tag = page.Map().Get_Tag(ref.Id)) {
				if (!tag->Trigger.empty()) {
					page.Go_To(MapLogic::Kind::TRIGGER, tag->Trigger);
				}
			}
			return;
		case By::TEAM:
			page.Go_To(MapLogic::Kind::TEAM, ref.Id);
			return;
		case By::SCRIPT:
			page.Go_To(MapLogic::Kind::SCRIPT, ref.Id, ref.From, ref.Where);
			return;
		case By::AI_TRIGGER:
			page.Go_To(MapLogic::Kind::AI_TRIGGER, ref.Id);
			return;
		case By::HOUSE:
			page.Go_To(MapLogic::Kind::HOUSE, ref.Id);
			return;
		case By::CELL: {
			int packed = -1;
			if (Parse_Int(ref.Id, packed) && packed >= 0) {
				page.Leave_Field();
				MapSession::Look_At({packed % 1000, packed / 1000});
				page.Form_Close(0);
			}
			return;
		}
		case By::OBJECT:
			for (MapLogic::MapObject const & obj : page.Map().Objects()) {
				if (obj.Section == ref.Section && obj.Key == ref.Id && obj.At.X >= 0 && obj.At.Y >= 0) {
					page.Leave_Field();
					MapSession::Look_At(obj.At);
					page.Form_Close(0);
					return;
				}
			}
			return;
	}
}


void Describe_Reference(MapLogic::Map const & map, MapLogic::Reference const & ref, bool include_kind,
	std::string & left, std::string & right)
{
	using By = MapLogic::Reference::By;
	left.clear();
	right.clear();

	switch (ref.From) {
		case By::TRIGGER_EVENT:
		case By::TRIGGER_ACTION:
		case By::TRIGGER_LINK:
		case By::TRIGGER_HOUSE: {
			auto const trig = map.Get_Trigger(ref.Id);
			std::string const name = trig && !trig->Name.empty() ? Shown_Name(trig->Name) : ref.Id;
			left = include_kind ? "Trigger: " + name : name;
			if (ref.From == By::TRIGGER_EVENT) {
				right = "Event " + std::to_string(ref.Where + 1);
				if (trig && ref.Where >= 0 && ref.Where < static_cast<int>(trig->Events.size())) {
					if (MapCatalog::Entry const * e = MapCatalog::Event(trig->Events[(size_t)ref.Where].Id())) {
						right += ": ";
						right += e->Name;
					}
				}
			} else if (ref.From == By::TRIGGER_ACTION) {
				right = "Action " + std::to_string(ref.Where + 1);
				if (trig && ref.Where >= 0 && ref.Where < static_cast<int>(trig->Actions.size())) {
					if (MapCatalog::Entry const * e = MapCatalog::Action(trig->Actions[(size_t)ref.Where].Id())) {
						right += ": ";
						right += e->Name;
					}
				}
			} else if (ref.From == By::TRIGGER_LINK) {
				right = "Linked trigger";
			} else {
				right = "House";
			}
			return;
		}
		case By::SCRIPT: {
			auto const scr = map.Get_Script(ref.Id);
			std::string const name = scr && !scr->Name.empty() ? Shown_Name(scr->Name) : ref.Id;
			left = include_kind ? "Script: " + name : name;
			right = "Step " + std::to_string(ref.Where + 1);
			if (scr && ref.Where >= 0 && ref.Where < static_cast<int>(scr->Steps.size())) {
				if (MapCatalog::Entry const * e = MapCatalog::Script_Action(scr->Steps[(size_t)ref.Where].Id())) {
					right += ": ";
					right += e->Name;
				}
			}
			return;
		}
		case By::TEAM: {
			std::string const tname = map.Get_Field(MapLogic::Kind::TEAM, ref.Id, "Name");
			std::string const name = !tname.empty() ? Shown_Name(tname) : ref.Id;
			left = include_kind ? "Team: " + name : name;
			right = "Team waypoint";
			return;
		}
		case By::AI_TRIGGER: {
			auto const ai = map.Get_AITrigger(ref.Id);
			std::string const name = ai && !ai->Name.empty() ? Shown_Name(ai->Name) : ref.Id;
			left = include_kind ? "AI trigger: " + name : name;
			right = "AI trigger";
			return;
		}
		case By::HOUSE:
			left = include_kind ? "House: " + Shown_Name(ref.Id) : Shown_Name(ref.Id);
			right = "House";
			return;
		case By::TAG: {
			auto const tag = map.Get_Tag(ref.Id);
			std::string const name = tag && !tag->Name.empty() ? Shown_Name(tag->Name) : ref.Id;
			left = include_kind ? "Tag: " + name : name;
			right = "Tag";
			return;
		}
		case By::CELL: {
			int packed = -1;
			if (Parse_Int(ref.Id, packed) && packed >= 0) {
				left = "Cell " + std::to_string(packed % 1000) + ", " + std::to_string(packed / 1000);
			} else {
				left = "Cell " + ref.Id;
			}
			right = "Cell tag";
			return;
		}
		case By::OBJECT:
			left = ref.Section + " " + ref.Id;
			right = "Map object";
			return;
	}
}


void Classify_Var_Ref(MapLogic::Map const & map, int var_index, MapLogic::Reference const & ref, bool & sets, bool & reads)
{
	sets = false;
	reads = false;
	using By = MapLogic::Reference::By;
	if (ref.From == By::TRIGGER_EVENT) {
		reads = true;
		return;
	}
	if (ref.From == By::SCRIPT) {
		sets = true;
		return;
	}
	if (ref.From == By::TRIGGER_ACTION) {
		auto const trig = map.Get_Trigger(ref.Id);
		if (trig && ref.Where >= 0 && ref.Where < static_cast<int>(trig->Actions.size())) {
			MapLogic::Step const & step = trig->Actions[(size_t)ref.Where];
			int const aid = step.Id();
			if (aid == ACT_GLOBAL_BY_LOCAL || aid == ACT_PRINT_LOCAL) {
				reads = true;
				return;
			}
			if (aid == ACT_LOCAL_BY_LOCAL) {
				int dst = -1, src = -1;
				if (Parse_Int(step.Get(2), dst) && dst == var_index) sets = true;
				if (Parse_Int(step.Get(4), src) && src == var_index) reads = true;
				if (!sets && !reads) sets = true;
				return;
			}
			if (aid == ACT_SET_LOCAL || aid == ACT_CLEAR_LOCAL || aid == ACT_LOCAL_BY_CONST
				|| aid == ACT_LOCAL_BY_GLOBAL || aid == ACT_INC_LOCAL || aid == ACT_DEC_LOCAL || aid == ACT_RAND_LOCAL) {
				sets = true;
				return;
			}
		}
		sets = true;
		return;
	}
	reads = true;
}


// Static descriptors so Value_Field references stable storage.
constexpr MapCatalog::Field AI_TEAM1_FIELD = {
	"Team", "First team", "Primary team built when this AI trigger runs.", MapCatalog::Value::TEAM, "", {}, 0, 0, false
};
constexpr MapCatalog::Field AI_TEAM2_FIELD = {
	"SecondTeam", "Second team", "Optional second team built alongside the first.", MapCatalog::Value::TEAM, "", {}, 0, 0, false
};


// -----------------------------------------------------------------------------
// Tab 1: AI triggers
// -----------------------------------------------------------------------------
class AITriggerTabClass : public LogicTabClass
{
	public:
		enum {
			CTRL_NAME = 100,
			CTRL_HOUSE,
			CTRL_HOUSE_GO,
			CTRL_SIDE,
			CTRL_ENABLED,
			CTRL_CONDITION,
			CTRL_OBJECT,
			CTRL_COMPARE,
			CTRL_NUMBER,
			CTRL_TEAM1,
			CTRL_TEAM2,
			CTRL_WEIGHT,
			CTRL_LOWEST,
			CTRL_HIGHEST,
			CTRL_EASY,
			CTRL_MEDIUM,
			CTRL_HARD,
			CTRL_SKIRMISH,
			CTRL_BASE_DEF
		};

		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::AI_TRIGGER;}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			MapLogic::Map const map = page.Map();
			auto const opt = id.empty() ? std::optional<MapLogic::AITrigger>{} : map.Get_AITrigger(id);
			if (!opt) {
				Paint_Empty(page, canvas, area, "No AI triggers yet.");
				return;
			}
			MapLogic::AITrigger const & tr = *opt;
			float const x0 = area.X + PAD;
			float const iw = area.W - PAD * 2.0f;

			// Panel 1: Name, House or all, Side, On.
			float const p1_y = area.Y;
			float const p1_h = 156.0f;
			page.Panel(canvas, area.X, p1_y, area.W, p1_h);
			float const y1 = p1_y + PAD;

			page.Label(canvas, x0, y1, 1020.0f, "Name");
			page.Text_Field(CTRL_NAME, 0, x0, y1 + 32.0f, 1020.0f, LogicPageClass::FIELD,
				Shown_Name(tr.Name), MapLogic::MAX_NAME, ",;");
			std::string const name_tip = "Name of this AI trigger (" + tr.Id + ").";
			page.Tip(x0, y1, 1020.0f, LogicPageClass::LABELLED, name_tip.c_str());

			float const hx = x0 + 1044.0f;
			std::string house_shown;
			bool house_missing = false;
			std::string const map_house_id = Resolve_House_Display(map, tr.House, house_shown, house_missing);
			page.Label(canvas, hx, y1, 624.0f, "House");
			page.Pick_Field(CTRL_HOUSE, 0, hx, y1 + 32.0f, 540.0f, LogicPageClass::FIELD, house_shown, house_missing);
			page.Tip(hx, y1, 540.0f, LogicPageClass::LABELLED, "House that can run this trigger in missions, or all houses.");
			page.Form_Button(CTRL_HOUSE_GO, 0, hx + 548.0f, y1 + 32.0f, 76.0f, LogicPageClass::FIELD, "->", !map_house_id.empty());
			page.Tip(hx + 548.0f, y1 + 32.0f, 76.0f, LogicPageClass::FIELD, "Open this house.");

			float const sx = x0 + 1692.0f;
			char const * side_name = Lookup_Choice_Name(MapCatalog::AI_Sides(), tr.Side);
			page.Label(canvas, sx, y1, 420.0f, "Side");
			page.Pick_Field(CTRL_SIDE, 0, sx, y1 + 32.0f, 420.0f, LogicPageClass::FIELD,
				side_name ? std::string(side_name) : std::to_string(tr.Side), side_name == nullptr);
			page.Tip(sx, y1, 420.0f, LogicPageClass::LABELLED, "Faction allowed to use this trigger.");

			float const ox = x0 + 2136.0f;
			page.Check_Field(CTRL_ENABLED, 0, ox, y1 + 32.0f, 256.0f, LogicPageClass::FIELD, "On", tr.Enabled);
			page.Tip(ox, y1 + 32.0f, 256.0f, LogicPageClass::FIELD, "Whether this trigger is active in missions.");

			// Panel 2: Condition sentence (who, what, compare, number; only the fields this condition uses).
			float const p2_y = p1_y + p1_h + LogicPageClass::GAP;
			float const p2_h = 156.0f;
			page.Panel(canvas, area.X, p2_y, area.W, p2_h);
			float const y2 = p2_y + PAD;

			char const * cond_name = Lookup_Choice_Name(MapCatalog::AI_Conditions(), tr.Condition);
			page.Label(canvas, x0, y2, 620.0f, "Condition");
			page.Pick_Field(CTRL_CONDITION, 0, x0, y2 + 32.0f, 620.0f, LogicPageClass::FIELD,
				cond_name ? std::string(cond_name) : std::to_string(tr.Condition), cond_name == nullptr);
			page.Tip(x0, y2, 620.0f, LogicPageClass::LABELLED, "When the computer may choose this trigger.");

			bool const uses_object = (tr.Condition == COND_ENEMY_OWNS || tr.Condition == COND_HOUSE_OWNS);
			bool const uses_compare = uses_object || (tr.Condition == COND_ENEMY_CREDITS);

			if (uses_object) {
				float const obx = x0 + 644.0f;
				std::string obj_shown;
				bool obj_missing = false;
				Resolve_Object_Display(page.Lists(), tr.Object, obj_shown, obj_missing);
				page.Label(canvas, obx, y2, 860.0f, "Unit or building");
				page.Pick_Field(CTRL_OBJECT, 0, obx, y2 + 32.0f, 860.0f, LogicPageClass::FIELD, obj_shown, obj_missing);
				page.Tip(obx, y2, 860.0f, LogicPageClass::LABELLED, "Building, infantry, vehicle, or aircraft counted by this condition.");
			}
			if (uses_compare) {
				float const cmx = x0 + 1528.0f;
				char const * cmp_name = Lookup_Choice_Name(MapCatalog::AI_Compares(), tr.Compare);
				page.Label(canvas, cmx, y2, 480.0f, "Compare");
				page.Pick_Field(CTRL_COMPARE, 0, cmx, y2 + 32.0f, 480.0f, LogicPageClass::FIELD,
					cmp_name ? std::string(cmp_name) : std::to_string(tr.Compare), cmp_name == nullptr);
				page.Tip(cmx, y2, 480.0f, LogicPageClass::LABELLED, "How the actual count or credits are compared to the number.");

				float const nmx = x0 + 2032.0f;
				char const * num_label = (tr.Condition == COND_ENEMY_CREDITS) ? "Credits" : "Count";
				page.Label(canvas, nmx, y2, 360.0f, num_label);
				page.Number_Field(CTRL_NUMBER, 0, nmx, y2 + 32.0f, 360.0f, LogicPageClass::FIELD,
					tr.Number, std::min(0, tr.Number), 999999999);
				page.Tip(nmx, y2, 360.0f, LogicPageClass::LABELLED,
					tr.Condition == COND_ENEMY_CREDITS ? "Credit amount compared against the enemy." : "Number of objects to compare against.");
			}

			// Panel 3: First and second teams.
			float const p3_y = p2_y + p2_h + LogicPageClass::GAP;
			float const p3_h = 156.0f;
			page.Panel(canvas, area.X, p3_y, area.W, p3_h);
			float const y3 = p3_y + PAD;
			page.Value_Field(canvas, CTRL_TEAM1, 0, x0, y3, 1184.0f, AI_TEAM1_FIELD, tr.Team);
			page.Value_Field(canvas, CTRL_TEAM2, 0, x0 + 1208.0f, y3, 1184.0f, AI_TEAM2_FIELD, tr.SecondTeam);

			// Panel 4: Weights and flags.
			float const p4_y = p3_y + p3_h + LogicPageClass::GAP;
			float const p4_h = 264.0f;
			page.Panel(canvas, area.X, p4_y, area.W, p4_h);
			float const y4 = p4_y + PAD;

			page.Label(canvas, x0, y4, 340.0f, "Weight");
			page.Number_Field(CTRL_WEIGHT, 0, x0, y4 + 32.0f, 340.0f, LogicPageClass::FIELD, Parse_Weight(tr.Weight), 0, 100000);
			page.Tip(x0, y4, 340.0f, LogicPageClass::LABELLED, "Starting chance weight when the computer picks a ready trigger.");

			page.Label(canvas, x0 + 364.0f, y4, 340.0f, "Lowest weight");
			page.Number_Field(CTRL_LOWEST, 0, x0 + 364.0f, y4 + 32.0f, 340.0f, LogicPageClass::FIELD, Parse_Weight(tr.Lowest), 0, 100000);
			page.Tip(x0 + 364.0f, y4, 340.0f, LogicPageClass::LABELLED, "Minimum weight after failed attempts.");

			page.Label(canvas, x0 + 728.0f, y4, 340.0f, "Highest weight");
			page.Number_Field(CTRL_HIGHEST, 0, x0 + 728.0f, y4 + 32.0f, 340.0f, LogicPageClass::FIELD, Parse_Weight(tr.Highest), 0, 100000);
			page.Tip(x0 + 728.0f, y4, 340.0f, LogicPageClass::LABELLED, "Maximum weight after successful attempts.");

			Shell_Row_Rule(canvas, x0, y4 + 116.0f, iw);

			float const fy = y4 + 140.0f;
			page.Check_Field(CTRL_EASY, 0, x0, fy, 240.0f, LogicPageClass::FIELD, "Easy", tr.Easy);
			page.Tip(x0, fy, 240.0f, LogicPageClass::FIELD, "Allow this trigger on Easy difficulty.");

			page.Check_Field(CTRL_MEDIUM, 0, x0 + 264.0f, fy, 260.0f, LogicPageClass::FIELD, "Medium", tr.Medium);
			page.Tip(x0 + 264.0f, fy, 260.0f, LogicPageClass::FIELD, "Allow this trigger on Medium difficulty.");

			page.Check_Field(CTRL_HARD, 0, x0 + 548.0f, fy, 240.0f, LogicPageClass::FIELD, "Hard", tr.Hard);
			page.Tip(x0 + 548.0f, fy, 240.0f, LogicPageClass::FIELD, "Allow this trigger on Hard difficulty.");

			page.Check_Field(CTRL_SKIRMISH, 0, x0 + 812.0f, fy, 280.0f, LogicPageClass::FIELD, "Skirmish", tr.Skirmish);
			page.Tip(x0 + 812.0f, fy, 280.0f, LogicPageClass::FIELD, "Allow this trigger outside missions.");

			page.Check_Field(CTRL_BASE_DEF, 0, x0 + 1116.0f, fy, 360.0f, LogicPageClass::FIELD, "Base defense", tr.BaseDefense);
			page.Tip(x0 + 1116.0f, fy, 360.0f, LogicPageClass::FIELD, "Mark as a base defense trigger (the engine also checks the team's own setting).");
		}

		void Text_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & text) override
		{
			if (control != CTRL_NAME || text.empty()) return;
			auto const opt = page.Map().Get_AITrigger(id);
			if (!opt || Shown_Name(opt->Name) == text) return;
			std::string const next = text;
			page.Change("Rename AI trigger", [&](MapLogic::Map & m) {
				if (auto item = m.Get_AITrigger(id)) {
					item->Name = next;
					m.Put(*item);
				}
			});
		}

		void Number_Entered(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			auto const opt = page.Map().Get_AITrigger(id);
			if (!opt) return;
			if (control == CTRL_NUMBER) {
				if (opt->Number == value) return;
				char const * what = (opt->Condition == COND_ENEMY_CREDITS) ? "Change credits" : "Change condition count";
				page.Change(what, [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Number = value;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_WEIGHT) {
				if (Parse_Weight(opt->Weight) == value) return;
				std::string const formatted = Format_Weight(value, opt->Weight);
				page.Change("Change weight", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Weight = formatted;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_LOWEST) {
				if (Parse_Weight(opt->Lowest) == value) return;
				std::string const formatted = Format_Weight(value, opt->Lowest);
				page.Change("Change lowest weight", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Lowest = formatted;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_HIGHEST) {
				if (Parse_Weight(opt->Highest) == value) return;
				std::string const formatted = Format_Weight(value, opt->Highest);
				page.Change("Change highest weight", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Highest = formatted;
						m.Put(*item);
					}
				});
			}
		}

		void Choices(LogicPageClass & page, std::string const & id, int control, int,
			std::vector<ShellChoiceType> & choices, int & current) override
		{
			MapLogic::Map const map = page.Map();
			auto const opt = map.Get_AITrigger(id);
			if (!opt) return;
			MapLogic::AITrigger const & tr = *opt;

			if (control == CTRL_HOUSE) {
				OpenHouseValues.clear();
				current = 0;
				auto add_house = [&](std::string const & raw, std::string const & label, std::string const & sub) {
					int const idx = static_cast<int>(OpenHouseValues.size());
					OpenHouseValues.push_back(raw);
					choices.push_back({idx, label, sub});
					if (Same_CI(tr.House, raw) || (tr.House.empty() && Same_CI(raw, "<none>"))) {
						current = idx;
					}
				};
				std::string shown;
				bool missing = false;
				Resolve_House_Display(map, tr.House, shown, missing);
				if (missing) add_house(tr.House, shown, "Missing");
				add_house("<all>", "All houses", "");
				add_house("<none>", "None", "");
				std::vector<std::string> seen;
				for (MapLogic::Row const & row : map.List(MapLogic::Kind::HOUSE)) {
					add_house(row.Id, Shown_Name(row.Id), "");
					seen.push_back(row.Id);
				}
				for (std::string const & base : map.Below().Houses) {
					bool dup = false;
					for (std::string const & s : seen) {
						if (Same_CI(s, base)) {dup = true; break;}
					}
					if (!dup) add_house(base, Shown_Name(base), "Rules");
				}
				return;
			}

			if (control == CTRL_SIDE) {
				Fill_Catalog_Choices(MapCatalog::AI_Sides(), tr.Side, choices, current);
				return;
			}

			if (control == CTRL_CONDITION) {
				Fill_Catalog_Choices(MapCatalog::AI_Conditions(), tr.Condition, choices, current);
				return;
			}

			if (control == CTRL_COMPARE) {
				Fill_Catalog_Choices(MapCatalog::AI_Compares(), tr.Compare, choices, current);
				return;
			}

			if (control == CTRL_OBJECT) {
				OpenObjectValues.clear();
				current = 0;
				std::vector<ObjectOption> const all = Collect_Condition_Objects(page.Lists());
				bool found = tr.Object.empty();
				for (ObjectOption const & o : all) {
					if (Same_CI(o.Id, tr.Object)) {found = true; break;}
				}
				if (!found) {
					OpenObjectValues.push_back(tr.Object);
					choices.push_back({0, Shown_Name(tr.Object), "Missing"});
					current = 0;
				}
				int const none_idx = static_cast<int>(OpenObjectValues.size());
				OpenObjectValues.push_back("");
				choices.push_back({none_idx, "None", ""});
				if (tr.Object.empty()) current = none_idx;
				for (ObjectOption const & o : all) {
					int const idx = static_cast<int>(OpenObjectValues.size());
					OpenObjectValues.push_back(o.Id);
					choices.push_back({idx, o.Label, o.Id});
					if (!tr.Object.empty() && Same_CI(o.Id, tr.Object)) current = idx;
				}
			}
		}

		void Picked(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			auto const opt = page.Map().Get_AITrigger(id);
			if (!opt) return;

			if (control == CTRL_HOUSE) {
				if (value < 0 || value >= static_cast<int>(OpenHouseValues.size())) return;
				std::string const next = OpenHouseValues[(size_t)value];
				if (Same_CI(opt->House, next)) return;
				page.Change("Change house", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->House = next;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_SIDE) {
				if (opt->Side == value) return;
				page.Change("Change side", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Side = value;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_CONDITION) {
				if (opt->Condition == value) return;
				page.Change("Change condition", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Condition = value;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_COMPARE) {
				if (opt->Compare == value) return;
				page.Change("Change comparison", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Compare = value;
						m.Put(*item);
					}
				});
				return;
			}
			if (control == CTRL_OBJECT) {
				if (value < 0 || value >= static_cast<int>(OpenObjectValues.size())) return;
				std::string const next = OpenObjectValues[(size_t)value];
				if (Same_CI(opt->Object, next)) return;
				page.Change("Change condition object", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Object = next;
						m.Put(*item);
					}
				});
			}
		}

		void Checked(LogicPageClass & page, std::string const & id, int control, int, bool on) override
		{
			auto const opt = page.Map().Get_AITrigger(id);
			if (!opt) return;

			char const * what = nullptr;
			if (control == CTRL_ENABLED) what = "Toggle AI trigger";
			else if (control == CTRL_EASY) what = "Toggle Easy";
			else if (control == CTRL_MEDIUM) what = "Toggle Medium";
			else if (control == CTRL_HARD) what = "Toggle Hard";
			else if (control == CTRL_SKIRMISH) what = "Toggle Skirmish";
			else if (control == CTRL_BASE_DEF) what = "Toggle base defense";
			else return;

			page.Change(what, [&](MapLogic::Map & m) {
				if (auto item = m.Get_AITrigger(id)) {
					if (control == CTRL_ENABLED) item->Enabled = on;
					else if (control == CTRL_EASY) item->Easy = on;
					else if (control == CTRL_MEDIUM) item->Medium = on;
					else if (control == CTRL_HARD) item->Hard = on;
					else if (control == CTRL_SKIRMISH) item->Skirmish = on;
					else if (control == CTRL_BASE_DEF) item->BaseDefense = on;
					m.Put(*item);
				}
			});
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int) override
		{
			if (control != CTRL_HOUSE_GO) return;
			MapLogic::Map const map = page.Map();
			auto const opt = map.Get_AITrigger(id);
			if (!opt) return;
			std::string const house_id = Find_Map_House_Id(map, opt->House);
			if (!house_id.empty()) {
				page.Go_To(MapLogic::Kind::HOUSE, house_id);
			}
		}

		bool Value_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & raw) override
		{
			if (control != CTRL_TEAM1 && control != CTRL_TEAM2) return false;
			auto const opt = page.Map().Get_AITrigger(id);
			if (!opt) return false;
			std::string const cleaned = (raw.empty() || Same_CI(raw, "<none>") || raw == "-1") ? std::string() : raw;
			bool ok = false;
			if (control == CTRL_TEAM1) {
				if (opt->Team == cleaned) return true;
				page.Change("Change first team", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->Team = cleaned;
						ok = m.Put(*item);
					}
				});
			} else {
				if (opt->SecondTeam == cleaned) return true;
				page.Change("Change second team", [&](MapLogic::Map & m) {
					if (auto item = m.Get_AITrigger(id)) {
						item->SecondTeam = cleaned;
						ok = m.Put(*item);
					}
				});
			}
			return ok;
		}

	private:
		static void Fill_Catalog_Choices(std::span<MapCatalog::Choice const> table, int now,
			std::vector<ShellChoiceType> & out, int & current)
		{
			current = now;
			if (Lookup_Choice_Name(table, now) == nullptr) {
				out.push_back({now, std::to_string(now), "Unknown"});
			}
			for (MapCatalog::Choice const & c : table) {
				out.push_back({c.Number, c.Name, ""});
			}
		}

		static std::string Resolve_House_Display(MapLogic::Map const & map, std::string const & house,
			std::string & shown, bool & missing)
		{
			missing = false;
			if (Same_CI(house, "<all>")) {
				shown = "All houses";
				return {};
			}
			if (house.empty() || Same_CI(house, "<none>")) {
				shown = "None";
				return {};
			}
			std::string const map_id = Find_Map_House_Id(map, house);
			if (!map_id.empty()) {
				shown = Shown_Name(map_id);
				return map_id;
			}
			for (std::string const & base : map.Below().Houses) {
				if (Same_CI(base, house)) {
					shown = Shown_Name(base);
					return {};
				}
			}
			shown = Shown_Name(house);
			missing = true;
			return {};
		}

		static void Resolve_Object_Display(MapValue::Lists const & lists, std::string const & obj_id,
			std::string & shown, bool & missing)
		{
			missing = false;
			if (obj_id.empty()) {
				shown = "None";
				return;
			}
			for (ObjectOption const & o : Collect_Condition_Objects(lists)) {
				if (Same_CI(o.Id, obj_id)) {
					shown = o.DuplicateName ? (o.Label + " (" + o.Id + ")") : o.Label;
					return;
				}
			}
			shown = Shown_Name(obj_id);
			missing = true;
		}

		std::vector<std::string> OpenHouseValues;
		std::vector<std::string> OpenObjectValues;
};


// -----------------------------------------------------------------------------
// Tab 2: Variables
// -----------------------------------------------------------------------------
class VariableTabClass : public LogicTabClass
{
	public:
		enum {
			CTRL_NAME = 100,
			CTRL_INITIAL,
			CTRL_SET_LIST,
			CTRL_SET_OPEN,
			CTRL_READ_LIST,
			CTRL_READ_OPEN
		};

		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::VARIABLE;}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			int var_idx = -1;
			MapLogic::Map const map = page.Map();
			auto const opt = Parse_Int(id, var_idx) ? map.Get_Variable(var_idx) : std::optional<MapLogic::Variable>{};
			if (!opt) {
				Paint_Empty(page, canvas, area, "No variables yet.");
				return;
			}
			if (LastId != id) {
				LastId = id;
				SetList = ShellListState{};
				ReadList = ShellListState{};
			}

			MapLogic::Variable const & var = *opt;
			float const x0 = area.X + PAD;

			// Panel 1: Name and starting number.
			float const p1_y = area.Y;
			float const p1_h = 156.0f;
			page.Panel(canvas, area.X, p1_y, area.W, p1_h);
			float const y1 = p1_y + PAD;

			// Local variable buffer is 40 bytes including NUL (scenario.cpp:5673).
			page.Label(canvas, x0, y1, 1480.0f, "Name");
			page.Text_Field(CTRL_NAME, 0, x0, y1 + 32.0f, 1480.0f, LogicPageClass::FIELD,
				Shown_Name(var.Name), 39, ",;");
			std::string const name_tip = "Name of local variable " + std::to_string(var.Index) + ".";
			page.Tip(x0, y1, 1480.0f, LogicPageClass::LABELLED, name_tip.c_str());

			float const vx = x0 + 1504.0f;
			page.Label(canvas, vx, y1, 380.0f, "Start value");
			page.Number_Field(CTRL_INITIAL, 0, vx, y1 + 32.0f, 380.0f, LogicPageClass::FIELD,
				var.Initial, INT_MIN, INT_MAX);
			page.Tip(vx, y1, 380.0f, LogicPageClass::LABELLED,
				"Value at the start of the battle (0 counts as no, any other number as yes).");

			// Split references into who sets and who reads this variable.
			std::vector<MapLogic::Reference> set_refs, read_refs;
			Split_Refs(map, id, var.Index, set_refs, read_refs);
			Clamp_List(SetList, static_cast<int>(set_refs.size()));
			Clamp_List(ReadList, static_cast<int>(read_refs.size()));

			float const bot_y = p1_y + p1_h + LogicPageClass::GAP;
			float const bot_h = area.Y + area.H - bot_y;
			float const half_w = std::floor((area.W - LogicPageClass::GAP) * 0.5f);
			Paint_Usage_Panel(page, canvas, map, area.X, bot_y, half_w, bot_h,
				"Set by", "Nothing sets this variable.", CTRL_SET_LIST, CTRL_SET_OPEN, SetList, set_refs);
			Paint_Usage_Panel(page, canvas, map, area.X + half_w + LogicPageClass::GAP, bot_y,
				area.W - half_w - LogicPageClass::GAP, bot_h,
				"Read by", "Nothing reads this variable.", CTRL_READ_LIST, CTRL_READ_OPEN, ReadList, read_refs);
		}

		void Text_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & text) override
		{
			if (control != CTRL_NAME || text.empty()) return;
			int var_idx = -1;
			if (!Parse_Int(id, var_idx)) return;
			auto const opt = page.Map().Get_Variable(var_idx);
			if (!opt || Shown_Name(opt->Name) == text) return;
			std::string const next = text;
			page.Change("Rename variable", [&](MapLogic::Map & m) {
				if (auto item = m.Get_Variable(var_idx)) {
					item->Name = next;
					m.Put(*item);
				}
			});
		}

		void Number_Entered(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			if (control != CTRL_INITIAL) return;
			int var_idx = -1;
			if (!Parse_Int(id, var_idx)) return;
			auto const opt = page.Map().Get_Variable(var_idx);
			if (!opt || opt->Initial == value) return;
			page.Change("Change start value", [&](MapLogic::Map & m) {
				if (auto item = m.Get_Variable(var_idx)) {
					item->Initial = value;
					m.Put(*item);
				}
			});
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int) override
		{
			if (control != CTRL_SET_OPEN && control != CTRL_READ_OPEN) return;
			int var_idx = -1;
			if (!Parse_Int(id, var_idx)) return;
			std::vector<MapLogic::Reference> set_refs, read_refs;
			Split_Refs(page.Map(), id, var_idx, set_refs, read_refs);
			auto const & refs = (control == CTRL_SET_OPEN) ? set_refs : read_refs;
			int const sel = (control == CTRL_SET_OPEN) ? SetList.Current : ReadList.Current;
			if (sel >= 0 && sel < static_cast<int>(refs.size())) {
				Go_To_Reference(page, refs[(size_t)sel]);
			}
		}

		void Row_Chosen(LogicPageClass & page, std::string const & id, int control, int index, bool twice) override
		{
			if (!twice || (control != CTRL_SET_LIST && control != CTRL_READ_LIST)) return;
			int var_idx = -1;
			if (!Parse_Int(id, var_idx)) return;
			std::vector<MapLogic::Reference> set_refs, read_refs;
			Split_Refs(page.Map(), id, var_idx, set_refs, read_refs);
			auto const & refs = (control == CTRL_SET_LIST) ? set_refs : read_refs;
			if (index >= 0 && index < static_cast<int>(refs.size())) {
				Go_To_Reference(page, refs[(size_t)index]);
			}
		}

	private:
		static void Clamp_List(ShellListState & list, int count)
		{
			if (count <= 0) {
				list.Current = -1;
				list.Scroll = 0;
			} else if (list.Current >= count) {
				list.Current = count - 1;
			}
		}

		static void Split_Refs(MapLogic::Map const & map, std::string const & id, int var_idx,
			std::vector<MapLogic::Reference> & sets_out, std::vector<MapLogic::Reference> & reads_out)
		{
			sets_out.clear();
			reads_out.clear();
			for (MapLogic::Reference const & ref : map.References(MapLogic::Kind::VARIABLE, id)) {
				bool sets = false, reads = false;
				Classify_Var_Ref(map, var_idx, ref, sets, reads);
				if (sets) sets_out.push_back(ref);
				if (reads) reads_out.push_back(ref);
			}
		}

		static void Paint_Usage_Panel(LogicPageClass & page, ShellCanvasClass & canvas, MapLogic::Map const & map,
			float px, float py, float pw, float ph, char const * title, char const * empty_text,
			int list_ctrl, int open_ctrl, ShellListState & list, std::vector<MapLogic::Reference> const & refs)
		{
			page.Panel(canvas, px, py, pw, ph);
			float const ix = px + PAD;
			float const iw = pw - PAD * 2.0f;
			float const hy = py + 24.0f;

			std::string const head = std::string(title) + " (" + std::to_string(refs.size()) + ")";
			page.Fit_Field(canvas, ix, hy + 12.0f, std::max(60.0f, iw - 204.0f), head.c_str(),
				SHELL_FONT_DISPLAY, 26.0f, SHELL_SOFT);

			bool const can_open = list.Current >= 0 && list.Current < static_cast<int>(refs.size());
			page.Form_Button(open_ctrl, 0, ix + iw - 180.0f, hy, 180.0f, LogicPageClass::LINE, "Open", can_open);
			page.Tip(ix + iw - 180.0f, hy, 180.0f, LogicPageClass::LINE, "Jump to the selected reference.");

			Shell_Row_Rule(canvas, ix, hy + 70.0f, iw);

			float const ly = hy + 84.0f;
			float const lh = std::max(LogicPageClass::LINE, ph - 140.0f);
			if (refs.empty()) {
				page.Fit_Field(canvas, ix + 16.0f, ly + 16.0f, std::max(60.0f, iw - 32.0f),
					empty_text, SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
				return;
			}

			std::vector<int> rows(refs.size());
			for (size_t i = 0; i < refs.size(); ++i) rows[i] = static_cast<int>(i);
			page.List(list_ctrl, ix, ly, iw, lh, LogicPageClass::LINE, list, rows,
				[&](ShellCanvasClass & cv, int idx, float rx, float ry, float rw, float rh, bool cur) {
					std::string left, right;
					Describe_Reference(map, refs[(size_t)idx], false, left, right);
					Paint_Ref_Row(page, cv, rx, ry, rw, rh, cur, left, right);
				});
			page.Tip(ix, ly, iw, lh, "Double-click or press Enter to open.");
		}

		std::string LastId;
		ShellListState SetList;
		ShellListState ReadList;
};


// -----------------------------------------------------------------------------
// Tab 3: Houses
// -----------------------------------------------------------------------------
class HouseTabClass : public LogicTabClass
{
	public:
		enum {
			CTRL_NAME = 100,
			CTRL_MAKE_PLAYER,
			CTRL_FIELD,
			CTRL_BOOL,
			CTRL_BOTH_WAYS,
			CTRL_ALLY,
			CTRL_ALLIES_PREV,
			CTRL_ALLIES_NEXT,
			CTRL_NEW_EMPTY
		};

		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::HOUSE;}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			MapLogic::Map const map = page.Map();
			if (id.empty() || !map.Has(MapLogic::Kind::HOUSE, id)) {
				page.Panel(canvas, area.X, area.Y, area.W, area.H);
				page.Fit_Field(canvas, area.X + 40.0f, area.Y + 40.0f, std::max(60.0f, area.W - 80.0f),
					"No houses yet. Skirmish battles get their houses from the players.",
					SHELL_FONT_BODY, 30.0f, SHELL_SOFT);
				page.Form_Button(CTRL_NEW_EMPTY, 0, area.X + 40.0f, area.Y + 108.0f, 280.0f, LogicPageClass::FIELD, "New house");
				page.Tip(area.X + 40.0f, area.Y + 108.0f, 280.0f, LogicPageClass::FIELD, "Add a house section to this map.");
				return;
			}
			if (LastId != id) {
				LastId = id;
				AlliesPage = 0;
			}

			float const x0 = area.X + HOUSE_PAD;
			float const iw = area.W - HOUSE_PAD * 2.0f;
			float const col_w = std::floor((iw - LogicPageClass::GAP * 3.0f) * 0.25f);
			float const col_step = col_w + LogicPageClass::GAP;

			// Panel 1: Name, player mark, "Player's house" button, Used by.
			float const p1_y = area.Y;
			float const p1_h = 140.0f;
			page.Panel(canvas, area.X, p1_y, area.W, p1_h);

			bool const base_house = Is_Base_House(map, id);
			bool const is_player = Same_CI(Player_House(map), id);

			page.Label(canvas, x0, p1_y + 24.0f, 980.0f, "Name");
			page.Text_Field(CTRL_NAME, 0, x0, p1_y + 56.0f, 980.0f, LogicPageClass::FIELD,
				Shown_Name(id), 24, ",;[]=", !base_house);
			page.Tip(x0, p1_y + 24.0f, 980.0f, LogicPageClass::LABELLED,
				base_house ? "Built-in rules house; cannot be renamed." : "House name (renaming updates triggers, teams, and objects).");

			if (is_player) {
				float const mx = x0 + 1004.0f;
				float const my = p1_y + 56.0f;
				Shell_Quiet_Ground(canvas, mx, my, 220.0f, LogicPageClass::FIELD, true);
				Shell_Key_Bar(canvas, mx, my, LogicPageClass::FIELD);
				canvas.Text(mx + 113.0f, Centered_Text_Y(my, LogicPageClass::FIELD, 28.0f),
					"Player", SHELL_FONT_BODY, 28.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
				page.Tip(mx, my, 220.0f, LogicPageClass::FIELD, "This is the human player's house in missions.");
			}

			float const bx = x0 + 1248.0f;
			page.Form_Button(CTRL_MAKE_PLAYER, 0, bx, p1_y + 56.0f, 360.0f, LogicPageClass::FIELD, "Player's house", !is_player);
			page.Tip(bx, p1_y + 56.0f, 360.0f, LogicPageClass::FIELD,
				is_player ? "Already the human player's house." : "Make this the human player's house in missions.");

			page.Used_By(canvas, x0 + iw - 440.0f, p1_y + 56.0f, 440.0f, MapLogic::Kind::HOUSE, id);

			// Group active non-Allies fields from MapCatalog::House_Fields().
			auto const fields = MapCatalog::House_Fields();
			std::vector<int> general, ratios, rules_vals, rules_bools;
			Group_House_Fields(fields, general, ratios, rules_vals, rules_bools);

			// Panel 2: General house fields (2 rows x 4 cols).
			float const p2_y = p1_y + p1_h + HOUSE_GAP_Y;
			float const p2_h = 248.0f;
			page.Panel(canvas, area.X, p2_y, area.W, p2_h);
			Paint_Field_Grid(page, canvas, map, id, fields, general, x0, p2_y + 24.0f, col_w, col_step, 108.0f, 4, 8);

			// Panel 3: Computer team ratios (1 row x 4 cols).
			float const p3_y = p2_y + p2_h + HOUSE_GAP_Y;
			float const p3_h = 168.0f;
			page.Panel(canvas, area.X, p3_y, area.W, p3_h);
			canvas.Text(x0, p3_y + 20.0f, "Computer teams", SHELL_FONT_DISPLAY, 24.0f, SHELL_MUTED);
			Paint_Field_Grid(page, canvas, map, id, fields, ratios, x0, p3_y + 52.0f, col_w, col_step, 108.0f, 4, 4);

			// Panel 4: Rules multipliers & flags (2 rows x 4 cols + 1 row of checkboxes).
			float const p4_y = p3_y + p3_h + HOUSE_GAP_Y;
			float const p4_h = 348.0f;
			page.Panel(canvas, area.X, p4_y, area.W, p4_h);
			canvas.Text(x0, p4_y + 20.0f, "Rules", SHELL_FONT_DISPLAY, 24.0f, SHELL_MUTED);
			Paint_Field_Grid(page, canvas, map, id, fields, rules_vals, x0, p4_y + 52.0f, col_w, col_step, 108.0f, 4, 8);
			for (size_t i = 0; i < rules_bools.size() && i < 4; ++i) {
				int const fidx = rules_bools[i];
				MapCatalog::Field const & field = fields[(size_t)fidx];
				float const fx = x0 + static_cast<float>(i) * col_step;
				float const fy = p4_y + 268.0f;
				std::string const raw = map.Get_Field(MapLogic::Kind::HOUSE, id, field.Key);
				bool const on = Parse_Bool(raw, Parse_Bool(field.Default != nullptr ? field.Default : "", false));
				page.Check_Field(CTRL_BOOL, fidx, fx, fy, col_w, LogicPageClass::LINE, field.Label, on);
				page.Tip(fx, fy, col_w, LogicPageClass::LINE, field.Help);
			}

			// Panel 5: Allies checkboxes of the other houses, one-way with optional "Both ways".
			float const p5_y = p4_y + p4_h + HOUSE_GAP_Y;
			float const p5_h = area.Y + area.H - p5_y;
			page.Panel(canvas, area.X, p5_y, area.W, p5_h);

			canvas.Text(x0, p5_y + 32.0f, "Allies", SHELL_FONT_DISPLAY, 26.0f, SHELL_SOFT);
			page.Check_Field(CTRL_BOTH_WAYS, 0, x0 + 224.0f, p5_y + 20.0f, 300.0f, LogicPageClass::LINE, "Both ways", BothWays);
			page.Tip(x0 + 224.0f, p5_y + 20.0f, 300.0f, LogicPageClass::LINE,
				"Also update the other house's allies list when toggling an ally.");

			std::vector<std::string> const others = Other_Houses(map, id);
			int const pages = std::max(1, (static_cast<int>(others.size()) + ALLIES_PER_PAGE - 1) / ALLIES_PER_PAGE);
			AlliesPage = std::clamp(AlliesPage, 0, pages - 1);
			if (pages > 1) {
				page.Form_Button(CTRL_ALLIES_PREV, 0, x0 + iw - 360.0f, p5_y + 20.0f, 168.0f, LogicPageClass::LINE, "Prev", AlliesPage > 0);
				page.Form_Button(CTRL_ALLIES_NEXT, 0, x0 + iw - 168.0f, p5_y + 20.0f, 168.0f, LogicPageClass::LINE, "Next", AlliesPage + 1 < pages);
			}

			Shell_Row_Rule(canvas, x0, p5_y + 88.0f, iw);

			if (others.empty()) {
				page.Fit_Field(canvas, x0, p5_y + 112.0f, iw, "No other houses in this map.", SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
				return;
			}

			std::vector<std::string> const my_allies = Split_Allies(map.Get_Field(MapLogic::Kind::HOUSE, id, "Allies"));
			int const start = AlliesPage * ALLIES_PER_PAGE;
			for (int slot = 0; slot < ALLIES_PER_PAGE; ++slot) {
				int const idx = start + slot;
				if (idx >= static_cast<int>(others.size())) break;
				std::string const & other = others[(size_t)idx];
				bool const i_ally = Has_Ally(my_allies, other);
				bool const they_ally = Has_Ally(Split_Allies(map.Get_Field(MapLogic::Kind::HOUSE, other, "Allies")), id);
				int const row = slot / ALLIES_COLS;
				int const col = slot % ALLIES_COLS;
				float const cx = x0 + static_cast<float>(col) * col_step;
				float const cy = p5_y + 104.0f + static_cast<float>(row) * 64.0f;
				std::string const shown = Shown_Name(other);
				page.Check_Field(CTRL_ALLY, idx, cx, cy, col_w, LogicPageClass::LINE, shown.c_str(), i_ally);

				std::string tip;
				if (i_ally && they_ally) tip = "Mutual alliance with " + shown + ".";
				else if (i_ally) tip = "One-way: friendly to " + shown + ", but not the reverse.";
				else if (they_ally) tip = "One-way: " + shown + " is friendly to this house, not the reverse.";
				else tip = "Not allied with " + shown + ".";
				page.Tip(cx, cy, col_w, LogicPageClass::LINE, tip.c_str());
			}
		}

		void Text_Entered(LogicPageClass & page, std::string const & id, int control, int, std::string const & text) override
		{
			if (control != CTRL_NAME) return;
			MapLogic::Map const map = page.Map();
			if (Is_Base_House(map, id)) return;
			std::string const name = Trim(text);
			if (name.empty() || name == id || name == Shown_Name(id)) return;
			bool renamed = false;
			page.Change("Rename house", [&](MapLogic::Map & m) {
				renamed = m.Rename(MapLogic::Kind::HOUSE, id, name);
			});
			if (renamed) {
				page.Go_To(MapLogic::Kind::HOUSE, name);
			}
		}

		bool Value_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & raw) override
		{
			if (control != CTRL_FIELD) return false;
			auto const fields = MapCatalog::House_Fields();
			if (arg < 0 || arg >= static_cast<int>(fields.size())) return false;
			MapLogic::Map const map = page.Map();
			if (!map.Has(MapLogic::Kind::HOUSE, id)) return false;
			MapCatalog::Field const & field = fields[(size_t)arg];
			std::string const old_raw = map.Get_Field(MapLogic::Kind::HOUSE, id, field.Key);
			std::string const def = field.Default != nullptr ? field.Default : "";
			if (old_raw.empty() && Same_CI(raw, def)) return true;
			if (raw == old_raw) return true;
			std::string const key = field.Key;
			std::string const val = raw;
			bool ok = false;
			page.Change("Change house", [&](MapLogic::Map & m) {
				ok = m.Set_Field(MapLogic::Kind::HOUSE, id, key, val);
			});
			return ok;
		}

		void Checked(LogicPageClass & page, std::string const & id, int control, int arg, bool on) override
		{
			if (control == CTRL_BOTH_WAYS) {
				BothWays = on;
				// Re-focus to mark the screen dirty even when toggled twice or via Space.
				page.Focus(-1);
				page.Focus(CTRL_BOTH_WAYS, 0);
				return;
			}
			if (control == CTRL_BOOL) {
				auto const fields = MapCatalog::House_Fields();
				if (arg < 0 || arg >= static_cast<int>(fields.size())) return;
				MapCatalog::Field const & field = fields[(size_t)arg];
				std::string const old_raw = page.Map().Get_Field(MapLogic::Kind::HOUSE, id, field.Key);
				bool const def_on = Parse_Bool(field.Default != nullptr ? field.Default : "", false);
				if (old_raw.empty() && on == def_on) return;
				std::string const key = field.Key;
				std::string const val = on ? "yes" : "no";
				page.Change("Change house", [&](MapLogic::Map & m) {
					m.Set_Field(MapLogic::Kind::HOUSE, id, key, val);
				});
				return;
			}
			if (control == CTRL_ALLY) {
				std::vector<std::string> const others = Other_Houses(page.Map(), id);
				if (arg < 0 || arg >= static_cast<int>(others.size())) return;
				std::string const other = others[(size_t)arg];
				std::string const self = id;
				bool const both = BothWays;
				page.Change("Change allies", [&](MapLogic::Map & m) {
					std::string const cur_a = m.Get_Field(MapLogic::Kind::HOUSE, self, "Allies");
					std::string const next_a = Set_Ally(cur_a, other, on);
					if (next_a != cur_a) m.Set_Field(MapLogic::Kind::HOUSE, self, "Allies", next_a);
					if (both) {
						std::string const cur_b = m.Get_Field(MapLogic::Kind::HOUSE, other, "Allies");
						std::string const next_b = Set_Ally(cur_b, self, on);
						if (next_b != cur_b) m.Set_Field(MapLogic::Kind::HOUSE, other, "Allies", next_b);
					}
				});
			}
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int) override
		{
			if (control == CTRL_MAKE_PLAYER) {
				if (Same_CI(Player_House(page.Map()), id)) return;
				std::string const target = id;
				page.Change_Text("Set player house", [&](MapText::Document & doc) {doc.Set("Basic", "Player", target);});
				return;
			}
			if (control == CTRL_ALLIES_PREV) {
				if (AlliesPage > 0) {
					--AlliesPage;
					page.Focus(-1);
					page.Focus(CTRL_ALLIES_PREV, 0);
				}
				return;
			}
			if (control == CTRL_ALLIES_NEXT) {
				++AlliesPage;
				page.Focus(-1);
				page.Focus(CTRL_ALLIES_NEXT, 0);
				return;
			}
			if (control == CTRL_NEW_EMPTY) {
				MapLogic::Map const map = page.Map();
				std::string candidate = "New house";
				for (int n = 2; map.Has(MapLogic::Kind::HOUSE, candidate) || Is_Base_House(map, candidate); ++n) {
					candidate = "New house " + std::to_string(n);
				}
				std::string created;
				page.Change("Add house", [&](MapLogic::Map & m) {
					created = m.Add(MapLogic::Kind::HOUSE, candidate);
				});
				if (!created.empty()) {
					page.Go_To(MapLogic::Kind::HOUSE, created);
					page.Focus(CTRL_NAME);
				}
			}
		}

	private:
		static int Field_Group(char const * key)
		{
			if (Same_CI(key, "Color") || Same_CI(key, "Side") || Same_CI(key, "ActsLike") || Same_CI(key, "Edge")
				|| Same_CI(key, "Credits") || Same_CI(key, "TechLevel") || Same_CI(key, "IQ") || Same_CI(key, "PlayerControl")) {
				return 0;
			}
			if (Same_CI(key, "RatioAITriggerTeam") || Same_CI(key, "RatioTeamAircraft")
				|| Same_CI(key, "RatioTeamInfantry") || Same_CI(key, "RatioTeamUnits")) {
				return 1;
			}
			return 2;
		}

		static void Group_House_Fields(std::span<MapCatalog::Field const> fields,
			std::vector<int> & general, std::vector<int> & ratios,
			std::vector<int> & rules_vals, std::vector<int> & rules_bools)
		{
			for (int i = 0; i < static_cast<int>(fields.size()); ++i) {
				MapCatalog::Field const & f = fields[(size_t)i];
				if (f.Unused || Same_CI(f.Key, "Allies")) continue;
				int const g = Field_Group(f.Key);
				if (g == 0) general.push_back(i);
				else if (g == 1) ratios.push_back(i);
				else if (f.Kind == MapCatalog::Value::YESNO) rules_bools.push_back(i);
				else rules_vals.push_back(i);
			}
		}

		static void Paint_Field_Grid(LogicPageClass & page, ShellCanvasClass & canvas, MapLogic::Map const & map,
			std::string const & id, std::span<MapCatalog::Field const> fields, std::vector<int> const & indices,
			float x0, float y0, float col_w, float col_step, float row_step, int cols, int limit)
		{
			int const n = std::min(static_cast<int>(indices.size()), limit);
			for (int slot = 0; slot < n; ++slot) {
				int const fidx = indices[(size_t)slot];
				MapCatalog::Field const & field = fields[(size_t)fidx];
				float const fx = x0 + static_cast<float>(slot % cols) * col_step;
				float const fy = y0 + static_cast<float>(slot / cols) * row_step;
				std::string const raw = map.Get_Field(MapLogic::Kind::HOUSE, id, field.Key);
				if (field.Kind == MapCatalog::Value::YESNO) {
					bool const on = Parse_Bool(raw, Parse_Bool(field.Default != nullptr ? field.Default : "", false));
					page.Check_Field(CTRL_BOOL, fidx, fx, fy + 32.0f, col_w, LogicPageClass::FIELD, field.Label, on);
					page.Tip(fx, fy + 32.0f, col_w, LogicPageClass::FIELD, field.Help);
				} else {
					std::string const shown = (raw.empty() && field.Default != nullptr) ? std::string(field.Default) : raw;
					page.Value_Field(canvas, CTRL_FIELD, fidx, fx, fy, col_w, field, shown);
				}
			}
		}

		static std::vector<std::string> Other_Houses(MapLogic::Map const & map, std::string const & self)
		{
			std::vector<std::string> out;
			for (MapLogic::Row const & row : map.List(MapLogic::Kind::HOUSE)) {
				if (!Same_CI(row.Id, self)) out.push_back(row.Id);
			}
			return out;
		}

		std::string LastId;
		bool BothWays = false;
		int AlliesPage = 0;
};


// -----------------------------------------------------------------------------
// Tab 4: Waypoints
// -----------------------------------------------------------------------------
class WaypointTabClass : public LogicTabClass
{
	public:
		enum {
			CTRL_CELL_X = 100,
			CTRL_CELL_Y,
			CTRL_SHOW,
			CTRL_MOVE,
			CTRL_NEW,
			CTRL_DELETE,
			CTRL_USED_LIST,
			CTRL_USED_OPEN
		};

		MapLogic::Kind Kind(void) const override {return MapLogic::Kind::WAYPOINT;}

		void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override
		{
			int num = -1;
			MapLogic::Map const map = page.Map();
			auto const place = Parse_Int(id, num) ? map.Get_Waypoint(num) : std::optional<MapLogic::Place>{};
			if (!place) {
				page.Panel(canvas, area.X, area.Y, area.W, area.H);
				page.Fit_Field(canvas, area.X + 40.0f, area.Y + 40.0f, std::max(60.0f, area.W - 80.0f),
					"No waypoints yet. Place one on the map.", SHELL_FONT_BODY, 30.0f, SHELL_SOFT);
				page.Form_Button(CTRL_NEW, -1, area.X + 40.0f, area.Y + 108.0f, 300.0f, LogicPageClass::FIELD, "New waypoint");
				page.Tip(area.X + 40.0f, area.Y + 108.0f, 300.0f, LogicPageClass::FIELD,
					"Click on the map to place a new waypoint.");
				return;
			}
			if (LastId != id) {
				LastId = id;
				UsedList = ShellListState{};
			}

			float const x0 = area.X + PAD;
			float const iw = area.W - PAD * 2.0f;

			// Panel 1: Number, purpose, cell coordinates, Show / Move / New / Delete.
			float const p1_y = area.Y;
			float const p1_h = 156.0f;
			page.Panel(canvas, area.X, p1_y, area.W, p1_h);
			float const y1 = p1_y + PAD;

			bool const reserved = (num == 100);
			std::string const num_str = std::to_string(num);
			std::string const letters = MapValue::Waypoint_Letters(num);

			page.Label(canvas, x0, y1, 220.0f, "Waypoint");
			Shell_Quiet_Ground(canvas, x0, y1 + 32.0f, 220.0f, LogicPageClass::FIELD, false);
			page.Fit_Field(canvas, x0 + 18.0f, Centered_Text_Y(y1 + 32.0f, LogicPageClass::FIELD, 30.0f), 184.0f,
				num_str.c_str(), SHELL_FONT_BODY, 30.0f, reserved ? SHELL_AMBER : SHELL_WHITE);
			std::string const num_tip = reserved
				? "Waypoint 100 is reserved by the game and should not be used."
				: ("Waypoint " + num_str + (letters.empty() ? "." : " (letter " + letters + ")."));
			page.Tip(x0, y1, 220.0f, LogicPageClass::LABELLED, num_tip.c_str());

			std::string const purpose = Waypoint_Purpose(num);
			page.Label(canvas, x0 + 244.0f, y1, 460.0f, "Purpose");
			Shell_Quiet_Ground(canvas, x0 + 244.0f, y1 + 32.0f, 460.0f, LogicPageClass::FIELD, false);
			page.Fit_Field(canvas, x0 + 262.0f, Centered_Text_Y(y1 + 32.0f, LogicPageClass::FIELD, 30.0f), 424.0f,
				purpose.c_str(), SHELL_FONT_BODY, 30.0f, reserved ? SHELL_AMBER : SHELL_SOFT);
			page.Tip(x0 + 244.0f, y1, 460.0f, LogicPageClass::LABELLED, Waypoint_Purpose_Tip(num));

			page.Label(canvas, x0 + 728.0f, y1, 220.0f, "Cell X");
			page.Number_Field(CTRL_CELL_X, 0, x0 + 728.0f, y1 + 32.0f, 220.0f, LogicPageClass::FIELD, place->X, 0, 999);
			page.Tip(x0 + 728.0f, y1, 220.0f, LogicPageClass::LABELLED, "Horizontal cell coordinate on the map.");

			page.Label(canvas, x0 + 972.0f, y1, 220.0f, "Cell Y");
			page.Number_Field(CTRL_CELL_Y, 0, x0 + 972.0f, y1 + 32.0f, 220.0f, LogicPageClass::FIELD, place->Y, 0, 999);
			page.Tip(x0 + 972.0f, y1, 220.0f, LogicPageClass::LABELLED, "Vertical cell coordinate on the map.");

			bool const valid_place = (place->X >= 0 && place->Y >= 0);
			float const by = y1 + 32.0f;
			page.Form_Button(CTRL_SHOW, 0, x0 + 1404.0f, by, 228.0f, LogicPageClass::FIELD, "Show", valid_place);
			page.Tip(x0 + 1404.0f, by, 228.0f, LogicPageClass::FIELD, "Close this page and center the camera on this waypoint.");

			page.Form_Button(CTRL_MOVE, num, x0 + 1656.0f, by, 228.0f, LogicPageClass::FIELD, "Move");
			page.Tip(x0 + 1656.0f, by, 228.0f, LogicPageClass::FIELD, "Click a new place on the map for this waypoint.");

			page.Form_Button(CTRL_NEW, -1, x0 + 1908.0f, by, 228.0f, LogicPageClass::FIELD, "New");
			page.Tip(x0 + 1908.0f, by, 228.0f, LogicPageClass::FIELD, "Click on the map to place a new waypoint.");

			page.Form_Button(CTRL_DELETE, num, x0 + 2160.0f, by, 232.0f, LogicPageClass::FIELD, "Delete");
			page.Tip(x0 + 2160.0f, by, 232.0f, LogicPageClass::FIELD, "Remove this waypoint from the map.");

			// Panel 2: Who names this waypoint.
			std::vector<MapLogic::Reference> const refs = map.References(MapLogic::Kind::WAYPOINT, id);
			if (refs.empty()) {
				UsedList.Current = -1;
				UsedList.Scroll = 0;
			} else if (UsedList.Current >= static_cast<int>(refs.size())) {
				UsedList.Current = static_cast<int>(refs.size()) - 1;
			}

			float const bot_y = p1_y + p1_h + LogicPageClass::GAP;
			float const bot_h = area.Y + area.H - bot_y;
			page.Panel(canvas, area.X, bot_y, area.W, bot_h);

			float const hy = bot_y + 24.0f;
			std::string const head = "Used by (" + std::to_string(refs.size()) + ")";
			page.Fit_Field(canvas, x0, hy + 12.0f, std::max(60.0f, iw - 204.0f), head.c_str(),
				SHELL_FONT_DISPLAY, 26.0f, SHELL_SOFT);

			bool const can_open = UsedList.Current >= 0 && UsedList.Current < static_cast<int>(refs.size());
			page.Form_Button(CTRL_USED_OPEN, 0, x0 + iw - 180.0f, hy, 180.0f, LogicPageClass::LINE, "Open", can_open);
			page.Tip(x0 + iw - 180.0f, hy, 180.0f, LogicPageClass::LINE, "Jump to the selected reference.");

			Shell_Row_Rule(canvas, x0, hy + 70.0f, iw);

			float const ly = hy + 84.0f;
			float const lh = std::max(LogicPageClass::LINE, bot_h - 140.0f);
			if (refs.empty()) {
				page.Fit_Field(canvas, x0 + 16.0f, ly + 16.0f, std::max(60.0f, iw - 32.0f),
					"Nothing names this waypoint.", SHELL_FONT_BODY, 26.0f, SHELL_MUTED);
				return;
			}

			std::vector<int> rows(refs.size());
			for (size_t i = 0; i < refs.size(); ++i) rows[i] = static_cast<int>(i);
			page.List(CTRL_USED_LIST, x0, ly, iw, lh, LogicPageClass::LINE, UsedList, rows,
				[&](ShellCanvasClass & cv, int idx, float rx, float ry, float rw, float rh, bool cur) {
					std::string left, right;
					Describe_Reference(map, refs[(size_t)idx], true, left, right);
					Paint_Ref_Row(page, cv, rx, ry, rw, rh, cur, left, right);
				});
			page.Tip(x0, ly, iw, lh, "Double-click or press Enter to open.");
		}

		void Number_Entered(LogicPageClass & page, std::string const & id, int control, int, int value) override
		{
			if (control != CTRL_CELL_X && control != CTRL_CELL_Y) return;
			int num = -1;
			if (!Parse_Int(id, num)) return;
			auto const cur = page.Map().Get_Waypoint(num);
			if (!cur) return;
			MapLogic::Place next = *cur;
			if (control == CTRL_CELL_X) next.X = value;
			else next.Y = value;
			if (next == *cur) return;
			page.Change("Move waypoint", [&](MapLogic::Map & m) {
				m.Put_Waypoint(num, next);
			});
		}

		void Pressed(LogicPageClass & page, std::string const & id, int control, int arg) override
		{
			if (control == CTRL_NEW) {
				MapSession::Request req;
				req.What = MapSession::Pick::WAYPOINT;
				req.Waypoint = -1;
				req.Hint = "Click on the map to place a new waypoint.";
				page.Pick_On_Map(CTRL_NEW, -1, req);
				return;
			}

			int num = -1;
			if (!Parse_Int(id, num)) return;

			if (control == CTRL_SHOW) {
				if (auto const place = page.Map().Get_Waypoint(num)) {
					if (place->X >= 0 && place->Y >= 0) {
						page.Leave_Field();
						MapSession::Look_At(*place);
						page.Form_Close(0);
					}
				}
				return;
			}
			if (control == CTRL_MOVE) {
				MapSession::Request req;
				req.What = MapSession::Pick::WAYPOINT;
				req.Waypoint = num;
				req.Hint = "Click a new place for Waypoint " + std::to_string(num) + ".";
				page.Pick_On_Map(CTRL_MOVE, num, req);
				return;
			}
			if (control == CTRL_DELETE) {
				auto const refs = page.Map().References(MapLogic::Kind::WAYPOINT, id);
				if (!refs.empty()) {
					char msg[160];
					std::snprintf(msg, sizeof(msg), "Waypoint %d is used by %d %s. Delete it?",
						num, static_cast<int>(refs.size()), refs.size() == 1 ? "other" : "others");
					if (Shell_Message_Box(msg, "Delete", "Cancel", nullptr, 1) != 0) {
						page.Focus(-1);
						page.Focus(CTRL_DELETE, num);
						return;
					}
				}
				page.Change("Delete waypoint", [&](MapLogic::Map & m) {
					m.Remove_Waypoint(num);
				});
				return;
			}
			if (control == CTRL_USED_OPEN) {
				auto const refs = page.Map().References(MapLogic::Kind::WAYPOINT, id);
				if (UsedList.Current >= 0 && UsedList.Current < static_cast<int>(refs.size())) {
					Go_To_Reference(page, refs[(size_t)UsedList.Current]);
				}
			}
			(void)arg;
		}

		void Row_Chosen(LogicPageClass & page, std::string const & id, int control, int index, bool twice) override
		{
			if (!twice || control != CTRL_USED_LIST) return;
			auto const refs = page.Map().References(MapLogic::Kind::WAYPOINT, id);
			if (index >= 0 && index < static_cast<int>(refs.size())) {
				Go_To_Reference(page, refs[(size_t)index]);
			}
		}

		void Map_Answered(LogicPageClass & page, std::string const & id, int control, int arg,
			MapSession::Answer const & answer) override
		{
			if (answer.What == MapSession::Pick::NONE) return;

			if (control == CTRL_MOVE) {
				int num = arg;
				if (num < 0 && !Parse_Int(id, num)) return;
				if (num < 0 || answer.At.X < 0 || answer.At.Y < 0) return;
				auto const cur = page.Map().Get_Waypoint(num);
				if (!cur || *cur != answer.At) {
					page.Change("Move waypoint", [&](MapLogic::Map & m) {
						m.Put_Waypoint(num, answer.At);
					});
				}
				return;
			}

			if (control == CTRL_NEW) {
				MapLogic::Map const map = page.Map();
				if (answer.Waypoint >= 0 && map.Get_Waypoint(answer.Waypoint).has_value()) {
					page.Go_To(MapLogic::Kind::WAYPOINT, std::to_string(answer.Waypoint));
					return;
				}
				if (answer.At.X < 0 || answer.At.Y < 0) return;
				int const num = (answer.Waypoint >= 0 && answer.Waypoint != 100) ? answer.Waypoint : map.Free_Waypoint();
				if (num < 0) return;
				bool added = false;
				page.Change("Add waypoint", [&](MapLogic::Map & m) {
					added = m.Put_Waypoint(num, answer.At);
				});
				if (added) {
					page.Go_To(MapLogic::Kind::WAYPOINT, std::to_string(num));
				}
			}
		}

	private:
		static std::string Waypoint_Purpose(int num)
		{
			if (num >= 0 && num <= 7) return "Start " + std::to_string(num + 1);
			if (num == 98) return "Camera at the start";
			if (num == 99) return "Reinforcements";
			if (num == 100) return "Reserved by the game";
			return "General";
		}

		static char const * Waypoint_Purpose_Tip(int num)
		{
			if (num >= 0 && num <= 7) return "Player starting location in skirmish and multiplayer.";
			if (num == 98) return "Where the camera looks when the battle starts.";
			if (num == 99) return "Default entry point for special reinforcements.";
			if (num == 100) return "Taken by the game engine; avoid placing anything on waypoint 100.";
			return "General waypoint used by triggers, teams, and scripts.";
		}

		std::string LastId;
		ShellListState UsedList;
};

} // namespace


std::unique_ptr<LogicTabClass> AITrigger_Tab(void)
{
	return std::make_unique<AITriggerTabClass>();
}


std::unique_ptr<LogicTabClass> Variable_Tab(void)
{
	return std::make_unique<VariableTabClass>();
}


std::unique_ptr<LogicTabClass> House_Tab(void)
{
	return std::make_unique<HouseTabClass>();
}


std::unique_ptr<LogicTabClass> Waypoint_Tab(void)
{
	return std::make_unique<WaypointTabClass>();
}
