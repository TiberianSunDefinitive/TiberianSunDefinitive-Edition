// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "shelllogic.h"

#include "keyboard.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Most used event and action across the 100 stock maps in the corpus:
// Event 36 ("Local is set", 1,550 uses) and Action 4 ("Create team", 1,349 uses).
int constexpr DEFAULT_NEW_EVENT = 36;
int constexpr DEFAULT_NEW_ACTION = 4;

enum TriggerControlId {
	ID_NAME = 100,
	ID_HOUSE = 101,
	ID_HOUSE_JUMP = 102,
	ID_LINKED = 103,
	ID_LINKED_JUMP = 104,
	ID_REPEAT = 105,
	ID_ENABLED = 106,
	ID_EASY = 107,
	ID_MEDIUM = 108,
	ID_HARD = 109,
	ID_INHERIT = 110,
	ID_TAG_SELECT = 111,
	ID_ATTACHED = 112,
	ID_PICK_CELLS = 113,
	ID_PICK_UNITS = 114,
	ID_EVENTS_LIST = 120,
	ID_EVENT_KIND = 121,
	ID_EVENT_PARAM = 122,
	ID_ACTIONS_LIST = 130,
	ID_ACTION_KIND = 131,
	ID_ACTION_PARAM = 132
};

int constexpr PICK_NEW_ITEM = -2;
int constexpr PICK_NONE = -1;

// Program-internal clipboard for copying event and action lines between triggers.
std::optional<MapLogic::Step> _CopiedEvent;
std::optional<MapLogic::Step> _CopiedAction;

// Keeps the chosen event and action lines across closing and reopening the page for a map pick.
struct TriggerTabMemory {
	int Session = -1;
	std::string LastTriggerId;
	std::string SelectedTagId;
	ShellListState EventList;
	ShellListState ActionList;
};

TriggerTabMemory _TriggerMem;

void Sync_Trigger_Memory()
{
	int const cur = MapSession::Serial();
	if (_TriggerMem.Session != cur) {
		_TriggerMem = TriggerTabMemory{};
		_TriggerMem.Session = cur;
	}
}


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


bool Is_Spawn_House(std::string_view name)
{
	if (name.size() == 6 && Case_Equal(name.substr(0, 5), "Spawn") && name[5] >= '1' && name[5] <= '8') {
		return true;
	}
	if (name.size() == 12 && Case_Equal(name.substr(0, 10), "<Player @ ") && name[10] >= 'A' && name[10] <= 'H' && name[11] == '>') {
		return true;
	}
	return false;
}


bool House_Exists(MapLogic::Map const & map, std::string_view house)
{
	if (house.empty() || Case_Equal(house, "<none>")) return true;
	if (map.Has(MapLogic::Kind::HOUSE, house)) return true;
	for (std::string const & h : map.Below().Houses) {
		if (Case_Equal(h, house)) return true;
	}
	return Is_Spawn_House(house);
}


std::string Unique_New_Name(MapLogic::Map const & map, MapLogic::Kind kind, char const * base_word)
{
	std::string const base = std::string("New ") + base_word;
	std::vector<MapLogic::Row> const rows = map.List(kind);
	auto taken = [&](std::string_view candidate) {
		for (MapLogic::Row const & r : rows) {
			if (Case_Equal(r.Name, candidate) || Case_Equal(r.Id, candidate)) return true;
		}
		if (kind == MapLogic::Kind::HOUSE) {
			for (std::string const & h : map.Below().Houses) {
				if (Case_Equal(h, candidate)) return true;
			}
		}
		return false;
	};
	if (!taken(base)) return base;
	for (int n = 2; n < 10000; ++n) {
		std::string const candidate = base + " " + std::to_string(n);
		if (!taken(candidate)) return candidate;
	}
	return base;
}


bool Would_Link_Cycle(MapLogic::Map const & map, std::string_view start_id, std::string_view target_id)
{
	if (target_id.empty()) return false;
	if (Case_Equal(start_id, target_id)) return true;
	std::string cur(target_id);
	for (int hop = 0; hop < 2048; ++hop) {
		auto t = map.Get_Trigger(cur);
		if (!t.has_value() || t->Linked.empty()) return false;
		if (Case_Equal(t->Linked, start_id)) return true;
		cur = t->Linked;
	}
	return true;
}


char const * Repeat_Label(int repeat)
{
	switch (repeat) {
		case 0:  return "Once";
		case 1:  return "Once for all attached";
		case 2:  return "Again and again";
		default: return "Once";
	}
}


char const * Repeat_Tip(int repeat)
{
	switch (repeat) {
		case 0:  return "Fires once, then removes itself from the map.";
		case 1:  return "Fires only once every attached cell or unit has triggered it.";
		case 2:  return "Stays attached and fires each time its events happen.";
		default: return "";
	}
}


std::string Find_Unit_Label(MapValue::Lists const & lists, MapLogic::MapObject const & obj)
{
	MapCatalog::Value kind = MapCatalog::Value::NONE;
	if (obj.Section == "Structures") kind = MapCatalog::Value::BUILDING;
	else if (obj.Section == "Units") kind = MapCatalog::Value::UNIT;
	else if (obj.Section == "Infantry") kind = MapCatalog::Value::INFANTRY;
	else if (obj.Section == "Aircraft") kind = MapCatalog::Value::AIRCRAFT;

	std::string name;
	if (kind != MapCatalog::Value::NONE) {
		for (MapValue::Item const & item : lists.All(kind)) {
			if (Case_Equal(item.Id, obj.Type)) {
				name = item.Name.empty() ? Shown_Name(item.Id) : Shown_Name(item.Name);
				break;
			}
		}
	}
	if (name.empty()) name = Shown_Name(obj.Type);
	if (!obj.House.empty()) return Shown_Name(obj.House) + " " + name;
	return name;
}


struct Attachment {
	bool IsCell = true;
	std::string Label;
	std::string Sub;
	MapLogic::Place At;
};


std::vector<Attachment> Collect_Attachments(MapLogic::Map const & map, MapValue::Lists const & lists,
	std::vector<MapLogic::Tag> const & tags, std::string & summary)
{
	std::vector<Attachment> out;
	if (tags.empty()) {
		summary = "Nothing";
		return out;
	}

	bool const multi_tag = tags.size() > 1;
	auto find_tag = [&](std::string_view tag_id) -> MapLogic::Tag const * {
		for (MapLogic::Tag const & g : tags) {
			if (Case_Equal(g.Id, tag_id)) return &g;
		}
		return nullptr;
	};

	int cell_count = 0;
	for (MapLogic::CellTag const & ct : map.Cell_Tags()) {
		if (MapLogic::Tag const * g = find_tag(ct.Tag)) {
			++cell_count;
			std::string const label = "Cell " + std::to_string(ct.At.X) + ", " + std::to_string(ct.At.Y);
			std::string const sub = multi_tag ? Shown_Name(g->Name) : "Cell";
			out.push_back({true, label, sub, ct.At});
		}
	}

	std::vector<std::string> obj_names;
	for (MapLogic::MapObject const & obj : map.Objects()) {
		if (obj.Tag.empty()) continue;
		if (MapLogic::Tag const * g = find_tag(obj.Tag)) {
			std::string const name = Find_Unit_Label(lists, obj);
			obj_names.push_back(name);
			std::string const label = name + " (" + std::to_string(obj.At.X) + ", " + std::to_string(obj.At.Y) + ")";
			std::string const sub = multi_tag ? Shown_Name(g->Name) : obj.Section;
			out.push_back({false, label, sub, obj.At});
		}
	}

	summary.clear();
	if (cell_count > 0) {
		summary += std::to_string(cell_count) + (cell_count == 1 ? " cell" : " cells");
	}
	if (!obj_names.empty()) {
		if (!summary.empty()) summary += ", ";
		size_t const show_n = std::min<size_t>(obj_names.size(), 2);
		for (size_t i = 0; i < show_n; ++i) {
			if (i > 0) summary += ", ";
			summary += obj_names[i];
		}
		if (obj_names.size() > show_n) {
			summary += " +" + std::to_string(obj_names.size() - show_n) + " more";
		}
	}
	if (summary.empty()) summary = "Nothing";
	return out;
}


void Clamp_Line_Scroll(ShellListState & list, int count, int visible)
{
	if (count <= 0) {
		list.Current = -1;
		list.Scroll = 0;
		return;
	}
	list.Current = std::clamp(list.Current, 0, count - 1);
	if (list.Current < list.Scroll) list.Scroll = list.Current;
	else if (list.Current >= list.Scroll + visible) list.Scroll = list.Current - visible + 1;
	list.Scroll = std::clamp(list.Scroll, 0, std::max(0, count - visible));
}


class TriggerTabClass : public LogicTabClass
{
	public:
		TriggerTabClass(void) {Sync_Trigger_Memory();}
		virtual MapLogic::Kind Kind(void) const override {return MapLogic::Kind::TRIGGER;}

		virtual void Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area) override;
		virtual void Show_Line(LogicPageClass & page, std::string const & id, MapLogic::Reference::By part, int where) override;
		virtual bool Current_Line(int control, MapLogic::Reference::By & part, int & where) const override;
		virtual void Text_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & text) override;
		virtual void Choices(LogicPageClass & page, std::string const & id, int control, int arg, std::vector<ShellChoiceType> & choices, int & current) override;
		virtual void Picked(LogicPageClass & page, std::string const & id, int control, int arg, int value) override;
		virtual void Checked(LogicPageClass & page, std::string const & id, int control, int arg, bool on) override;
		virtual void Pressed(LogicPageClass & page, std::string const & id, int control, int arg) override;
		virtual void Row_Chosen(LogicPageClass & page, std::string const & id, int control, int index, bool twice) override;
		virtual bool Value_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & raw) override;
		virtual void Map_Answered(LogicPageClass & page, std::string const & id, int control, int arg, MapSession::Answer const & answer) override;
		virtual bool Key(LogicPageClass & page, std::string const & id, int code, int key) override;

	private:
		std::string Active_Tag_Id(MapLogic::Map const & map, std::string const & trigger_id);
		std::string Ensure_Tag(LogicPageClass & page, std::string const & trigger_id);
		bool Line_Has_Problem(LogicPageClass const & page, MapLogic::Map const & map, std::string const & trigger_id,
			MapLogic::Reference::By part, int index, MapCatalog::Entry const * entry, MapLogic::Step const & step) const;
		void Paint_Params(LogicPageClass & page, ShellCanvasClass & canvas, int control,
			float x, float y, float w, MapCatalog::Entry const * entry, MapLogic::Step const & step);

		// What a line says and whether something is wrong with it, kept until the map changes: a trigger can have dozens.
		struct SaidLine {
			std::string Text;
			bool Faulty = false;
		};
		SaidLine const & Say(LogicPageClass const & page, MapLogic::Map const & map, MapLogic::Trigger const & trigger, bool action, int index);
		std::string SaidId;
		std::uint64_t SaidRevision = 0;
		std::vector<std::optional<SaidLine>> Said[2];

		// Picker snapshots rebuilt only when the corresponding picker opens.
		std::vector<std::string> OpenHouseChoices;
		std::vector<std::string> OpenLinkedChoices;
		std::vector<std::string> OpenTagChoices;
		std::vector<Attachment> OpenAttachments;
};


std::string TriggerTabClass::Active_Tag_Id(MapLogic::Map const & map, std::string const & trigger_id)
{
	Sync_Trigger_Memory();
	std::vector<MapLogic::Tag> const tags = map.Tags_Of(trigger_id);
	if (tags.empty()) {
		_TriggerMem.SelectedTagId.clear();
		return {};
	}
	for (MapLogic::Tag const & g : tags) {
		if (g.Id == _TriggerMem.SelectedTagId) return _TriggerMem.SelectedTagId;
	}
	_TriggerMem.SelectedTagId = tags.front().Id;
	return _TriggerMem.SelectedTagId;
}


std::string TriggerTabClass::Ensure_Tag(LogicPageClass & page, std::string const & trigger_id)
{
	MapLogic::Map const map = page.Map();
	std::string existing = Active_Tag_Id(map, trigger_id);
	if (!existing.empty()) return existing;

	std::string created_id;
	page.Change("Add tag", [&](MapLogic::Map & m) {
		auto trig = m.Get_Trigger(trigger_id);
		std::string const tag_name = (trig && !trig->Name.empty()) ? trig->Name : "New tag";
		created_id = m.Add(MapLogic::Kind::TAG, tag_name);
		if (!created_id.empty()) {
			if (auto tag = m.Get_Tag(created_id)) {
				tag->Trigger = trigger_id;
				m.Put(*tag);
			}
		}
	});
	_TriggerMem.SelectedTagId = created_id;
	return created_id;
}


bool TriggerTabClass::Line_Has_Problem(LogicPageClass const & page, MapLogic::Map const & map, std::string const & trigger_id,
	MapLogic::Reference::By part, int index, MapCatalog::Entry const * entry, MapLogic::Step const & step) const
{
	if (entry == nullptr || entry->Dead) return true;
	for (MapCheck::Finding const & f : page.Findings()) {
		if (!f.Serious) break;
		if (f.Kind == MapLogic::Kind::TRIGGER && f.Id == trigger_id && f.Part == part && f.Where == index) {
			return true;
		}
	}
	for (MapCatalog::Param const & p : entry->Params) {
		if (MapValue::Show(map, page.Lists(), p, step).Missing) return true;
	}
	return false;
}


TriggerTabClass::SaidLine const & TriggerTabClass::Say(LogicPageClass const & page, MapLogic::Map const & map,
	MapLogic::Trigger const & trigger, bool action, int index)
{
	if (SaidId != trigger.Id || SaidRevision != MapSession::Revision()) {
		SaidId = trigger.Id;
		SaidRevision = MapSession::Revision();
		Said[0].assign(trigger.Events.size(), std::nullopt);
		Said[1].assign(trigger.Actions.size(), std::nullopt);
	}
	std::optional<SaidLine> & line = Said[action ? 1 : 0][(size_t)index];
	if (!line) {
		MapLogic::Step const & step = (action ? trigger.Actions : trigger.Events)[(size_t)index];
		line = SaidLine{MapValue::Line(map, page.Lists(), action ? MapValue::Family::ACTION : MapValue::Family::EVENT, step),
			Line_Has_Problem(page, map, trigger.Id, action ? MapLogic::Reference::By::TRIGGER_ACTION : MapLogic::Reference::By::TRIGGER_EVENT,
				index, action ? MapCatalog::Action(step.Id()) : MapCatalog::Event(step.Id()), step)};
	}
	return *line;
}


void TriggerTabClass::Paint_Params(LogicPageClass & page, ShellCanvasClass & canvas, int control,
	float x, float y, float w, MapCatalog::Entry const * entry, MapLogic::Step const & step)
{
	if (entry == nullptr || entry->Params.empty()) return;

	int const count = (int)entry->Params.size();
	bool const two_col = count > 3;
	float const col_gap = LogicPageClass::GAP;
	float const row_step = LogicPageClass::LABELLED + 20.0f;
	float const col_w = two_col ? std::floor((w - col_gap) * 0.5f) : w;

	for (int i = 0; i < count; ++i) {
		int const col = two_col ? (i % 2) : 0;
		int const row = two_col ? (i / 2) : i;
		float const px = x + col * (col_w + col_gap);
		float const py = y + row * row_step;
		float const pw = (two_col && col == 1) ? (w - col_w - col_gap) : col_w;
		page.Value_Field(canvas, control, i, px, py, pw, entry->Params[(size_t)i], step);
	}
}


void TriggerTabClass::Paint(LogicPageClass & page, ShellCanvasClass & canvas, std::string const & id, LogicArea const & area)
{
	MapLogic::Map const map = page.Map();
	auto trig_opt = map.Get_Trigger(id);
	if (!trig_opt.has_value()) {
		page.Panel(canvas, area.X, area.Y, area.W, area.H);
		return;
	}
	MapLogic::Trigger const & t = *trig_opt;

	Sync_Trigger_Memory();
	if (id != _TriggerMem.LastTriggerId) {
		_TriggerMem.LastTriggerId = id;
		_TriggerMem.SelectedTagId.clear();
		_TriggerMem.EventList.Current = t.Events.empty() ? -1 : 0;
		_TriggerMem.EventList.Scroll = 0;
		_TriggerMem.ActionList.Current = t.Actions.empty() ? -1 : 0;
		_TriggerMem.ActionList.Scroll = 0;
	}

	std::vector<MapLogic::Tag> const tags = map.Tags_Of(id);
	std::string const active_tag_id = Active_Tag_Id(map, id);
	MapLogic::Tag const * active_tag = nullptr;
	for (MapLogic::Tag const & g : tags) {
		if (g.Id == active_tag_id) {
			active_tag = &g;
			break;
		}
	}

	float const px = area.X;					// 1224
	float const pw = area.W;					// 2456
	float const ix = px + 24.0f;				// 1248
	float const iw = pw - 48.0f;				// 2408

	// --- Band 1: Head (1224, 160, 2456 x 320 -> y=160..480) ---
	float const head_y = area.Y;
	float const head_h = 320.0f;
	page.Panel(canvas, px, head_y, pw, head_h);

	// Row 1 (y=180..272): Name, House, Linked trigger, Repeats.
	float const r1_y = head_y + 20.0f;
	float const r1_fy = r1_y + 32.0f;

	page.Label(canvas, ix, r1_y, 780.0f, "Name");
	page.Text_Field(ID_NAME, 0, ix, r1_fy, 780.0f, LogicPageClass::FIELD, Shown_Name(t.Name), MapLogic::MAX_NAME, ",;");
	std::string const name_tip = "Trigger ID: " + t.Id;
	page.Tip(ix, r1_y, 780.0f, LogicPageClass::LABELLED, name_tip.c_str());

	float const house_x = ix + 804.0f;			// 2052
	bool const house_missing = !House_Exists(map, t.House);
	bool const house_jumpable = !t.House.empty() && map.Has(MapLogic::Kind::HOUSE, t.House);
	std::string const house_shown = (t.House.empty() || Case_Equal(t.House, "<none>")) ? "None" : Shown_Name(t.House);
	page.Label(canvas, house_x, r1_y, 468.0f, "House");
	page.Tip(house_x, r1_y, 468.0f, LogicPageClass::LABELLED, "The house this trigger belongs to.");
	page.Pick_Field(ID_HOUSE, 0, house_x, r1_fy, 384.0f, LogicPageClass::FIELD, house_shown, house_missing);
	page.Form_Button(ID_HOUSE_JUMP, 0, house_x + 392.0f, r1_fy, 76.0f, LogicPageClass::FIELD, "->", house_jumpable);
	page.Tip(house_x + 392.0f, r1_fy, 76.0f, LogicPageClass::FIELD,
		house_jumpable ? "Go to this house." : "Not a map-defined house.");

	float const linked_x = house_x + 492.0f;	// 2544
	bool linked_missing = false;
	bool linked_jumpable = false;
	std::string linked_shown = "None";
	if (!t.Linked.empty()) {
		if (auto lt = map.Get_Trigger(t.Linked)) {
			linked_shown = lt->Name.empty() ? Shown_Name(lt->Id) : Shown_Name(lt->Name);
			linked_jumpable = true;
		} else {
			linked_shown = Shown_Name(t.Linked);
			linked_missing = true;
		}
	}
	page.Label(canvas, linked_x, r1_y, 588.0f, "Linked trigger");
	page.Tip(linked_x, r1_y, 588.0f, LogicPageClass::LABELLED,
		"Another trigger sharing this trigger's tag and attachments; each fires on its own events.");
	page.Pick_Field(ID_LINKED, 0, linked_x, r1_fy, 504.0f, LogicPageClass::FIELD, linked_shown, linked_missing);
	page.Form_Button(ID_LINKED_JUMP, 0, linked_x + 512.0f, r1_fy, 76.0f, LogicPageClass::FIELD, "->", linked_jumpable);
	page.Tip(linked_x + 512.0f, r1_fy, 76.0f, LogicPageClass::FIELD,
		linked_jumpable ? "Go to the linked trigger." : "No linked trigger.");

	float const rep_x = linked_x + 612.0f;		// 3156
	float const rep_w = ix + iw - rep_x;		// 500
	int const cur_repeat = active_tag != nullptr ? active_tag->Repeat : 0;
	page.Label(canvas, rep_x, r1_y, rep_w, "Repeats");
	page.Tip(rep_x, r1_y, rep_w, LogicPageClass::LABELLED, Repeat_Tip(cur_repeat));
	page.Pick_Field(ID_REPEAT, 0, rep_x, r1_fy, rep_w, LogicPageClass::FIELD, Repeat_Label(cur_repeat), false);

	// Row 2 (y=290..350): Checkboxes, optional Tag selector (if >1 tag), Used_By.
	float const r2_y = head_y + 130.0f;			// 290
	float const chk_y = r2_y + 2.0f;			// 292
	float const chk_h = 56.0f;
	page.Check_Field(ID_ENABLED, 0, 1248.0f, chk_y, 280.0f, chk_h, "On at start", !t.Disabled);
	page.Tip(1248.0f, chk_y, 280.0f, chk_h, "Start active when the battle begins.");
	page.Check_Field(ID_EASY, 0, 1544.0f, chk_y, 180.0f, chk_h, "Easy", t.Easy);
	page.Tip(1544.0f, chk_y, 180.0f, chk_h, "Active on Easy difficulty.");
	page.Check_Field(ID_MEDIUM, 0, 1740.0f, chk_y, 216.0f, chk_h, "Medium", t.Medium);
	page.Tip(1740.0f, chk_y, 216.0f, chk_h, "Active on Medium difficulty.");
	page.Check_Field(ID_HARD, 0, 1972.0f, chk_y, 180.0f, chk_h, "Hard", t.Hard);
	page.Tip(1972.0f, chk_y, 180.0f, chk_h, "Active on Hard difficulty.");
	page.Check_Field(ID_INHERIT, 0, 2168.0f, chk_y, 216.0f, chk_h, "Inherit", t.Inherit);
	page.Tip(2168.0f, chk_y, 216.0f, chk_h, "Pass the tag to captured targets and surviving vehicle crew.");

	if (tags.size() > 1 && active_tag != nullptr) {
		std::string const tag_shown = "Tag: " + (active_tag->Name.empty() ? active_tag->Id : Shown_Name(active_tag->Name));
		page.Pick_Field(ID_TAG_SELECT, 0, 2820.0f, r2_y, 512.0f, LogicPageClass::FIELD, tag_shown, false);
		page.Tip(2820.0f, r2_y, 512.0f, LogicPageClass::FIELD,
			"This trigger has several tags. Pick which tag Repeats, Cells and Units edit.");
	}

	page.Used_By(canvas, 3356.0f, r2_y, 300.0f, MapLogic::Kind::TRIGGER, id);

	// Row 3 (y=368..460): Attached to + Cells + Units.
	float const r3_y = head_y + 208.0f;			// 368
	float const r3_fy = r3_y + 32.0f;			// 400
	std::string attach_summary;
	std::vector<Attachment> const attachments = Collect_Attachments(map, page.Lists(), tags, attach_summary);
	page.Label(canvas, ix, r3_y, 2024.0f, "Attached to");
	page.Tip(ix, r3_y, 2024.0f, LogicPageClass::LABELLED,
		"Cells and objects carrying this trigger's tag. Pick one to jump there on the map.");
	page.Pick_Field(ID_ATTACHED, 0, ix, r3_fy, 2024.0f, LogicPageClass::FIELD, attach_summary, false, !attachments.empty());
	page.Form_Button(ID_PICK_CELLS, 0, 3292.0f, r3_fy, 172.0f, LogicPageClass::FIELD, "Cells");
	page.Tip(3292.0f, r3_fy, 172.0f, LogicPageClass::FIELD, "Click cells on the map to attach or remove this trigger's tag.");
	page.Form_Button(ID_PICK_UNITS, 0, 3484.0f, r3_fy, 172.0f, LogicPageClass::FIELD, "Units");
	page.Tip(3484.0f, r3_fy, 172.0f, LogicPageClass::FIELD, "Click units or buildings on the map to attach or remove this trigger's tag.");

	// --- Band 2: Events (1224, 504, 2456 x 636 -> y=504..1140) ---
	float const ev_y = head_y + head_h + LogicPageClass::GAP;	// 504
	float const ev_h = 636.0f;
	float const left_w = 1140.0f;
	float const right_x = ix + left_w + 32.0f;					// 2420
	float const right_w = ix + iw - right_x;					// 1236
	page.Panel(canvas, px, ev_y, pw, ev_h);
	canvas.Fill(ix + left_w + 15.0f, ev_y + 20.0f, 2.0f, ev_h - 40.0f, SHELL_RULE, 150);

	// All events on a trigger must be satisfied for it to fire (trigger.cpp:287-302).
	char const * ev_title = t.Events.size() > 1 ? "Events - all must happen" : "Events";
	page.Lines(canvas, ID_EVENTS_LIST, ix, ev_y + 20.0f, left_w, ev_h - 40.0f, ev_title,
		_TriggerMem.EventList, (int)t.Events.size(), MapLogic::MAX_TRIGGER_EVENTS,
		[&](int idx) {return Say(page, map, t, false, idx).Text;}, [&](int idx) {return Say(page, map, t, false, idx).Faulty;});

	if (_TriggerMem.EventList.Current >= 0 && _TriggerMem.EventList.Current < (int)t.Events.size()) {
		MapLogic::Step const & step = t.Events[(size_t)_TriggerMem.EventList.Current];
		MapCatalog::Entry const * entry = MapCatalog::Event(step.Id());
		std::string const kind_label = entry != nullptr
			? std::string(entry->Name)
			: ("Unknown event " + std::to_string(step.Id()));
		bool const bad_kind = (entry == nullptr || entry->Dead);

		float const ey = ev_y + 20.0f;			// 524
		page.Label(canvas, right_x, ey, right_w, "Event");
		page.Pick_Field(ID_EVENT_KIND, 0, right_x, ey + 32.0f, right_w, LogicPageClass::FIELD, kind_label, bad_kind);
		if (entry != nullptr && entry->Help != nullptr && entry->Help[0] != '\0') {
			page.Tip(right_x, ey, right_w, LogicPageClass::LABELLED, entry->Help);
		}
		Paint_Params(page, canvas, ID_EVENT_PARAM, right_x, ey + LogicPageClass::LABELLED + 24.0f, right_w, entry, step);
	} else {
		canvas.Text(right_x, ev_y + 32.0f, "Add an event to say when this trigger fires.", SHELL_FONT_BODY, 28.0f, SHELL_MUTED);
	}

	// --- Band 3: Actions (1224, 1164, 2456 x 756 -> y=1164..1920) ---
	float const ac_y = ev_y + ev_h + LogicPageClass::GAP;		// 1164
	float const ac_h = area.Y + area.H - ac_y;					// 756
	page.Panel(canvas, px, ac_y, pw, ac_h);
	canvas.Fill(ix + left_w + 15.0f, ac_y + 20.0f, 2.0f, ac_h - 40.0f, SHELL_RULE, 150);

	page.Lines(canvas, ID_ACTIONS_LIST, ix, ac_y + 20.0f, left_w, ac_h - 40.0f, "Actions",
		_TriggerMem.ActionList, (int)t.Actions.size(), 0,
		[&](int idx) {return Say(page, map, t, true, idx).Text;}, [&](int idx) {return Say(page, map, t, true, idx).Faulty;});

	if (_TriggerMem.ActionList.Current >= 0 && _TriggerMem.ActionList.Current < (int)t.Actions.size()) {
		MapLogic::Step const & step = t.Actions[(size_t)_TriggerMem.ActionList.Current];
		MapCatalog::Entry const * entry = MapCatalog::Action(step.Id());
		std::string const kind_label = entry != nullptr
			? std::string(entry->Name)
			: ("Unknown action " + std::to_string(step.Id()));
		bool const bad_kind = (entry == nullptr || entry->Dead);

		float const ay = ac_y + 20.0f;			// 1184
		page.Label(canvas, right_x, ay, right_w, "Action");
		page.Pick_Field(ID_ACTION_KIND, 0, right_x, ay + 32.0f, right_w, LogicPageClass::FIELD, kind_label, bad_kind);
		if (entry != nullptr && entry->Help != nullptr && entry->Help[0] != '\0') {
			page.Tip(right_x, ay, right_w, LogicPageClass::LABELLED, entry->Help);
		}
		Paint_Params(page, canvas, ID_ACTION_PARAM, right_x, ay + LogicPageClass::LABELLED + 24.0f, right_w, entry, step);
	} else {
		canvas.Text(right_x, ac_y + 32.0f, "Add an action to say what happens when this trigger fires.", SHELL_FONT_BODY, 28.0f, SHELL_MUTED);
	}
}


void TriggerTabClass::Show_Line(LogicPageClass & page, std::string const & id, MapLogic::Reference::By part, int where)
{
	Sync_Trigger_Memory();
	MapLogic::Map const map = page.Map();
	auto trig = map.Get_Trigger(id);
	if (!trig.has_value()) return;
	if (_TriggerMem.LastTriggerId != id) {
		_TriggerMem.LastTriggerId = id;
		_TriggerMem.SelectedTagId.clear();
		_TriggerMem.EventList.Current = trig->Events.empty() ? -1 : 0;
		_TriggerMem.EventList.Scroll = 0;
		_TriggerMem.ActionList.Current = trig->Actions.empty() ? -1 : 0;
		_TriggerMem.ActionList.Scroll = 0;
	}
	if (part == MapLogic::Reference::By::TRIGGER_EVENT) {
		_TriggerMem.EventList.Current = where;
		Clamp_Line_Scroll(_TriggerMem.EventList, (int)trig->Events.size(), 9);
		page.Focus(ID_EVENTS_LIST, 0);
	} else if (part == MapLogic::Reference::By::TRIGGER_ACTION) {
		_TriggerMem.ActionList.Current = where;
		Clamp_Line_Scroll(_TriggerMem.ActionList, (int)trig->Actions.size(), 11);
		page.Focus(ID_ACTIONS_LIST, 0);
	}
}


bool TriggerTabClass::Current_Line(int control, MapLogic::Reference::By & part, int & where) const
{
	Sync_Trigger_Memory();
	if (control == ID_EVENTS_LIST || control == ID_EVENT_KIND || control == ID_EVENT_PARAM) {
		if (_TriggerMem.EventList.Current < 0) return false;
		part = MapLogic::Reference::By::TRIGGER_EVENT;
		where = _TriggerMem.EventList.Current;
		return true;
	}
	if (control == ID_ACTIONS_LIST || control == ID_ACTION_KIND || control == ID_ACTION_PARAM) {
		if (_TriggerMem.ActionList.Current < 0) return false;
		part = MapLogic::Reference::By::TRIGGER_ACTION;
		where = _TriggerMem.ActionList.Current;
		return true;
	}
	return false;
}


void TriggerTabClass::Text_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & text)
{
	(void)arg;
	if (control != ID_NAME) return;
	MapLogic::Map const map = page.Map();
	auto trig = map.Get_Trigger(id);
	if (!trig.has_value()) return;
	if (text == Shown_Name(trig->Name)) return;

	page.Change("Rename trigger", [&](MapLogic::Map & m) {
		m.Rename(MapLogic::Kind::TRIGGER, id, text);
	});
}


void TriggerTabClass::Choices(LogicPageClass & page, std::string const & id, int control, int arg,
	std::vector<ShellChoiceType> & choices, int & current)
{
	(void)arg;
	MapLogic::Map const map = page.Map();
	auto trig_opt = map.Get_Trigger(id);
	if (!trig_opt.has_value()) return;
	MapLogic::Trigger const & t = *trig_opt;

	if (control == ID_HOUSE) {
		OpenHouseChoices.clear();
		choices.push_back({PICK_NEW_ITEM, "New house", "", false, 0xFFFFFFFFu, "Create a new house and use it here."});

		auto add_house = [&](std::string const & raw, std::string const & label, std::string const & sub) {
			for (std::string const & existing : OpenHouseChoices) {
				if (Case_Equal(existing, raw)) return;
			}
			int const idx = (int)OpenHouseChoices.size();
			OpenHouseChoices.push_back(raw);
			choices.push_back({idx, label, sub});
			if (Case_Equal(t.House, raw)) current = idx;
		};

		if (!t.House.empty() && !House_Exists(map, t.House)) {
			add_house(t.House, Shown_Name(t.House), "Missing");
		}
		for (MapLogic::Row const & r : map.List(MapLogic::Kind::HOUSE)) {
			add_house(r.Id, Shown_Name(r.Name.empty() ? r.Id : r.Name), "");
		}
		for (std::string const & h : map.Below().Houses) {
			add_house(h, Shown_Name(h), "Rules");
		}
		for (int s = 1; s <= 8; ++s) {
			std::string const sp = "Spawn" + std::to_string(s);
			add_house(sp, "Start " + std::to_string(s) + " player", sp);
		}
		add_house("<none>", "None", "");
		if (t.House.empty()) current = (int)OpenHouseChoices.size() - 1;
		return;
	}

	if (control == ID_LINKED) {
		OpenLinkedChoices.clear();
		choices.push_back({PICK_NEW_ITEM, "New trigger", "", false, 0xFFFFFFFFu, "Create a new trigger and link it to this tag."});
		choices.push_back({PICK_NONE, "None", ""});
		current = PICK_NONE;

		if (!t.Linked.empty() && !map.Get_Trigger(t.Linked).has_value()) {
			int const idx = (int)OpenLinkedChoices.size();
			OpenLinkedChoices.push_back(t.Linked);
			choices.push_back({idx, Shown_Name(t.Linked), "Missing"});
			current = idx;
		}
		for (MapLogic::Row const & r : map.List(MapLogic::Kind::TRIGGER)) {
			if (Would_Link_Cycle(map, id, r.Id)) continue;
			int const idx = (int)OpenLinkedChoices.size();
			OpenLinkedChoices.push_back(r.Id);
			std::string const label = r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
			choices.push_back({idx, label, r.Id});
			if (Case_Equal(t.Linked, r.Id)) current = idx;
		}
		return;
	}

	if (control == ID_REPEAT) {
		std::string const tag_id = Active_Tag_Id(map, id);
		current = 0;
		if (!tag_id.empty()) {
			if (auto g = map.Get_Tag(tag_id)) current = std::clamp(g->Repeat, 0, 2);
		}
		for (int r = 0; r < 3; ++r) {
			choices.push_back({r, Repeat_Label(r), "", false, 0xFFFFFFFFu, Repeat_Tip(r)});
		}
		return;
	}

	if (control == ID_TAG_SELECT) {
		OpenTagChoices.clear();
		std::vector<MapLogic::Tag> const tags = map.Tags_Of(id);
		std::string const active = Active_Tag_Id(map, id);
		current = 0;
		for (int i = 0; i < (int)tags.size(); ++i) {
			MapLogic::Tag const & g = tags[(size_t)i];
			OpenTagChoices.push_back(g.Id);
			std::string const label = g.Name.empty() ? g.Id : Shown_Name(g.Name);
			choices.push_back({i, label, g.Id});
			if (g.Id == active) current = i;
		}
		return;
	}

	if (control == ID_ATTACHED) {
		std::string dummy;
		OpenAttachments = Collect_Attachments(map, page.Lists(), map.Tags_Of(id), dummy);
		current = 0;
		for (int i = 0; i < (int)OpenAttachments.size(); ++i) {
			choices.push_back({i, OpenAttachments[(size_t)i].Label, OpenAttachments[(size_t)i].Sub});
		}
		return;
	}

	if (control == ID_EVENT_KIND) {
		if (_TriggerMem.EventList.Current < 0 || _TriggerMem.EventList.Current >= (int)t.Events.size()) return;
		int const cur_id = t.Events[(size_t)_TriggerMem.EventList.Current].Id();
		current = cur_id;
		for (MapCatalog::Entry const & e : MapCatalog::Events()) {
			if (e.Dead && e.Id != cur_id) continue;
			choices.push_back({e.Id, e.Name, "", false, 0xFFFFFFFFu, e.Help != nullptr ? e.Help : ""});
		}
		return;
	}

	if (control == ID_ACTION_KIND) {
		if (_TriggerMem.ActionList.Current < 0 || _TriggerMem.ActionList.Current >= (int)t.Actions.size()) return;
		int const cur_id = t.Actions[(size_t)_TriggerMem.ActionList.Current].Id();
		current = cur_id;
		for (MapCatalog::Entry const & a : MapCatalog::Actions()) {
			if (a.Dead && a.Id != cur_id) continue;
			choices.push_back({a.Id, a.Name, "", false, 0xFFFFFFFFu, a.Help != nullptr ? a.Help : ""});
		}
		return;
	}
}


void TriggerTabClass::Picked(LogicPageClass & page, std::string const & id, int control, int arg, int value)
{
	(void)arg;
	if (control == ID_HOUSE) {
		if (value == PICK_NEW_ITEM) {
			std::string const name = Unique_New_Name(page.Map(), MapLogic::Kind::HOUSE, "house");
			page.Change("New house", [&](MapLogic::Map & m) {
				auto t = m.Get_Trigger(id);
				if (!t.has_value()) return;
				std::string const hid = m.Add(MapLogic::Kind::HOUSE, name);
				if (hid.empty()) return;
				t->House = hid;
				if (!m.Put(*t)) m.Remove(MapLogic::Kind::HOUSE, hid);
			});
			return;
		}
		if (value >= 0 && value < (int)OpenHouseChoices.size()) {
			std::string const chosen = OpenHouseChoices[(size_t)value];
			page.Change("Change house", [&](MapLogic::Map & m) {
				if (auto t = m.Get_Trigger(id)) {
					t->House = chosen;
					m.Put(*t);
				}
			});
		}
		return;
	}

	if (control == ID_LINKED) {
		if (value == PICK_NEW_ITEM) {
			std::string const name = Unique_New_Name(page.Map(), MapLogic::Kind::TRIGGER, "trigger");
			page.Change("Link new trigger", [&](MapLogic::Map & m) {
				auto t = m.Get_Trigger(id);
				if (!t.has_value()) return;
				std::string const tid = m.Add(MapLogic::Kind::TRIGGER, name);
				if (tid.empty()) return;
				t->Linked = tid;
				if (!m.Put(*t)) m.Remove(MapLogic::Kind::TRIGGER, tid);
			});
			return;
		}
		std::string chosen;
		if (value >= 0 && value < (int)OpenLinkedChoices.size()) {
			chosen = OpenLinkedChoices[(size_t)value];
		} else if (value != PICK_NONE) {
			return;
		}
		page.Change("Change linked trigger", [&](MapLogic::Map & m) {
			if (auto t = m.Get_Trigger(id)) {
				t->Linked = chosen;
				m.Put(*t);
			}
		});
		return;
	}

	if (control == ID_REPEAT) {
		int const rep = std::clamp(value, 0, 2);
		std::string const preferred = _TriggerMem.SelectedTagId;
		page.Change("Change repeats", [&](MapLogic::Map & m) {
			std::vector<MapLogic::Tag> const tags = m.Tags_Of(id);
			std::string tag_id;
			for (MapLogic::Tag const & g : tags) {
				if (g.Id == preferred) {
					tag_id = g.Id;
					break;
				}
			}
			if (tag_id.empty() && !tags.empty()) tag_id = tags.front().Id;
			if (tag_id.empty()) {
				auto trig = m.Get_Trigger(id);
				std::string const tag_name = (trig && !trig->Name.empty()) ? trig->Name : "New tag";
				tag_id = m.Add(MapLogic::Kind::TAG, tag_name);
				if (auto tag = m.Get_Tag(tag_id)) {
					tag->Trigger = id;
					tag->Repeat = rep;
					m.Put(*tag);
				}
				_TriggerMem.SelectedTagId = tag_id;
				return;
			}
			if (auto tag = m.Get_Tag(tag_id)) {
				tag->Repeat = rep;
				m.Put(*tag);
			}
		});
		return;
	}

	if (control == ID_TAG_SELECT) {
		if (value >= 0 && value < (int)OpenTagChoices.size()) {
			_TriggerMem.SelectedTagId = OpenTagChoices[(size_t)value];
		}
		return;
	}

	if (control == ID_ATTACHED) {
		if (value >= 0 && value < (int)OpenAttachments.size()) {
			MapSession::Look_At(OpenAttachments[(size_t)value].At);
			page.Form_Close(0);
		}
		return;
	}

	if (control == ID_EVENT_KIND) {
		int const idx = _TriggerMem.EventList.Current;
		page.Change("Change event", [&](MapLogic::Map & m) {
			auto t = m.Get_Trigger(id);
			if (!t.has_value() || idx < 0 || idx >= (int)t->Events.size()) return;
			if (t->Events[(size_t)idx].Id() == value) return;
			t->Events[(size_t)idx] = MapValue::Make(MapValue::Family::EVENT, value, &t->Events[(size_t)idx]);
			m.Put(*t);
		});
		return;
	}

	if (control == ID_ACTION_KIND) {
		int const idx = _TriggerMem.ActionList.Current;
		page.Change("Change action", [&](MapLogic::Map & m) {
			auto t = m.Get_Trigger(id);
			if (!t.has_value() || idx < 0 || idx >= (int)t->Actions.size()) return;
			if (t->Actions[(size_t)idx].Id() == value) return;
			t->Actions[(size_t)idx] = MapValue::Make(MapValue::Family::ACTION, value, &t->Actions[(size_t)idx]);
			m.Put(*t);
		});
		return;
	}
}


void TriggerTabClass::Checked(LogicPageClass & page, std::string const & id, int control, int arg, bool on)
{
	(void)arg;
	char const * what = nullptr;
	if (control == ID_ENABLED) what = on ? "Enable trigger" : "Disable trigger";
	else if (control == ID_EASY || control == ID_MEDIUM || control == ID_HARD) what = "Change difficulty";
	else if (control == ID_INHERIT) what = "Toggle inherit";
	else return;

	page.Change(what, [&](MapLogic::Map & m) {
		auto t = m.Get_Trigger(id);
		if (!t.has_value()) return;
		if (control == ID_ENABLED) t->Disabled = !on;
		else if (control == ID_EASY) t->Easy = on;
		else if (control == ID_MEDIUM) t->Medium = on;
		else if (control == ID_HARD) t->Hard = on;
		else if (control == ID_INHERIT) t->Inherit = on;
		m.Put(*t);
	});
}


void TriggerTabClass::Pressed(LogicPageClass & page, std::string const & id, int control, int arg)
{
	MapLogic::Map const map = page.Map();
	auto trig_opt = map.Get_Trigger(id);
	if (!trig_opt.has_value()) return;

	if (control == ID_HOUSE_JUMP) {
		if (!trig_opt->House.empty() && map.Has(MapLogic::Kind::HOUSE, trig_opt->House)) {
			page.Go_To(MapLogic::Kind::HOUSE, trig_opt->House);
		}
		return;
	}

	if (control == ID_LINKED_JUMP) {
		if (!trig_opt->Linked.empty() && map.Has(MapLogic::Kind::TRIGGER, trig_opt->Linked)) {
			page.Go_To(MapLogic::Kind::TRIGGER, trig_opt->Linked);
		}
		return;
	}

	if (control == ID_PICK_CELLS || control == ID_PICK_UNITS) {
		std::string const trig_name = Shown_Name(trig_opt->Name.empty() ? trig_opt->Id : trig_opt->Name);
		std::string const tag_id = Ensure_Tag(page, id);
		if (tag_id.empty()) return;
		MapSession::Request req;
		req.What = (control == ID_PICK_CELLS) ? MapSession::Pick::CELL_TAGS : MapSession::Pick::OBJECT_TAGS;
		req.Tag = tag_id;
		req.Hint = (control == ID_PICK_CELLS)
			? ("Click cells to attach or remove " + trig_name + ".")
			: ("Click units or buildings to attach or remove " + trig_name + ".");
		page.Pick_On_Map(control, 0, req);
		return;
	}

	if (control == ID_EVENTS_LIST) {
		int const cur = _TriggerMem.EventList.Current;
		int const count = (int)trig_opt->Events.size();
		switch (arg) {
			case LogicPageClass::LINE_ADD: {
				if (count >= MapLogic::MAX_TRIGGER_EVENTS) return;
				int const pos = (cur >= 0 && cur < count) ? (cur + 1) : count;
				MapLogic::Step const added = MapValue::Make(MapValue::Family::EVENT, DEFAULT_NEW_EVENT);
				if (page.Change("Add event", [&](MapLogic::Map & m) {
					auto t = m.Get_Trigger(id);
					if (!t.has_value() || (int)t->Events.size() >= MapLogic::MAX_TRIGGER_EVENTS) return;
					int const at = std::clamp(pos, 0, (int)t->Events.size());
					t->Events.insert(t->Events.begin() + at, added);
					m.Put(*t);
				})) {
					_TriggerMem.EventList.Current = pos;
					Clamp_Line_Scroll(_TriggerMem.EventList, count + 1, 9);
					page.Open_Picker(ID_EVENT_KIND, 0);
				}
				return;
			}
			case LogicPageClass::LINE_UP:
				if (cur > 0 && cur < count) {
					if (page.Change("Move event", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur <= 0 || cur >= (int)t->Events.size()) return;
						std::swap(t->Events[(size_t)(cur - 1)], t->Events[(size_t)cur]);
						m.Put(*t);
					})) {
						_TriggerMem.EventList.Current = cur - 1;
						Clamp_Line_Scroll(_TriggerMem.EventList, count, 9);
					}
				}
				return;
			case LogicPageClass::LINE_DOWN:
				if (cur >= 0 && cur + 1 < count) {
					if (page.Change("Move event", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur < 0 || cur + 1 >= (int)t->Events.size()) return;
						std::swap(t->Events[(size_t)cur], t->Events[(size_t)(cur + 1)]);
						m.Put(*t);
					})) {
						_TriggerMem.EventList.Current = cur + 1;
						Clamp_Line_Scroll(_TriggerMem.EventList, count, 9);
					}
				}
				return;
			case LogicPageClass::LINE_COPY:
				if (cur >= 0 && cur < count && count < MapLogic::MAX_TRIGGER_EVENTS) {
					if (page.Change("Copy event", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur < 0 || cur >= (int)t->Events.size() || (int)t->Events.size() >= MapLogic::MAX_TRIGGER_EVENTS) return;
						MapLogic::Step const dup = t->Events[(size_t)cur];
						t->Events.insert(t->Events.begin() + cur + 1, dup);
						m.Put(*t);
					})) {
						_TriggerMem.EventList.Current = cur + 1;
						Clamp_Line_Scroll(_TriggerMem.EventList, count + 1, 9);
					}
				}
				return;
			case LogicPageClass::LINE_DELETE:
				if (cur >= 0 && cur < count) {
					if (page.Change("Delete event", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur < 0 || cur >= (int)t->Events.size()) return;
						t->Events.erase(t->Events.begin() + cur);
						m.Put(*t);
					})) {
						_TriggerMem.EventList.Current = std::min(cur, count - 2);
						Clamp_Line_Scroll(_TriggerMem.EventList, count - 1, 9);
					}
				}
				return;
		}
		return;
	}

	if (control == ID_ACTIONS_LIST) {
		int const cur = _TriggerMem.ActionList.Current;
		int const count = (int)trig_opt->Actions.size();
		switch (arg) {
			case LogicPageClass::LINE_ADD: {
				int const pos = (cur >= 0 && cur < count) ? (cur + 1) : count;
				MapLogic::Step const added = MapValue::Make(MapValue::Family::ACTION, DEFAULT_NEW_ACTION);
				if (page.Change("Add action", [&](MapLogic::Map & m) {
					auto t = m.Get_Trigger(id);
					if (!t.has_value()) return;
					int const at = std::clamp(pos, 0, (int)t->Actions.size());
					t->Actions.insert(t->Actions.begin() + at, added);
					m.Put(*t);
				})) {
					_TriggerMem.ActionList.Current = pos;
					Clamp_Line_Scroll(_TriggerMem.ActionList, count + 1, 11);
					page.Open_Picker(ID_ACTION_KIND, 0);
				}
				return;
			}
			case LogicPageClass::LINE_UP:
				if (cur > 0 && cur < count) {
					if (page.Change("Move action", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur <= 0 || cur >= (int)t->Actions.size()) return;
						std::swap(t->Actions[(size_t)(cur - 1)], t->Actions[(size_t)cur]);
						m.Put(*t);
					})) {
						_TriggerMem.ActionList.Current = cur - 1;
						Clamp_Line_Scroll(_TriggerMem.ActionList, count, 11);
					}
				}
				return;
			case LogicPageClass::LINE_DOWN:
				if (cur >= 0 && cur + 1 < count) {
					if (page.Change("Move action", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur < 0 || cur + 1 >= (int)t->Actions.size()) return;
						std::swap(t->Actions[(size_t)cur], t->Actions[(size_t)(cur + 1)]);
						m.Put(*t);
					})) {
						_TriggerMem.ActionList.Current = cur + 1;
						Clamp_Line_Scroll(_TriggerMem.ActionList, count, 11);
					}
				}
				return;
			case LogicPageClass::LINE_COPY:
				if (cur >= 0 && cur < count) {
					if (page.Change("Copy action", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur < 0 || cur >= (int)t->Actions.size()) return;
						MapLogic::Step const dup = t->Actions[(size_t)cur];
						t->Actions.insert(t->Actions.begin() + cur + 1, dup);
						m.Put(*t);
					})) {
						_TriggerMem.ActionList.Current = cur + 1;
						Clamp_Line_Scroll(_TriggerMem.ActionList, count + 1, 11);
					}
				}
				return;
			case LogicPageClass::LINE_DELETE:
				if (cur >= 0 && cur < count) {
					if (page.Change("Delete action", [&](MapLogic::Map & m) {
						auto t = m.Get_Trigger(id);
						if (!t.has_value() || cur < 0 || cur >= (int)t->Actions.size()) return;
						t->Actions.erase(t->Actions.begin() + cur);
						m.Put(*t);
					})) {
						_TriggerMem.ActionList.Current = std::min(cur, count - 2);
						Clamp_Line_Scroll(_TriggerMem.ActionList, count - 1, 11);
					}
				}
				return;
		}
		return;
	}
}


void TriggerTabClass::Row_Chosen(LogicPageClass & page, std::string const & id, int control, int index, bool twice)
{
	(void)id;
	if (control == ID_EVENTS_LIST) {
		_TriggerMem.EventList.Current = index;
		if (twice) page.Open_Picker(ID_EVENT_KIND, 0);
	} else if (control == ID_ACTIONS_LIST) {
		_TriggerMem.ActionList.Current = index;
		if (twice) page.Open_Picker(ID_ACTION_KIND, 0);
	}
}


bool TriggerTabClass::Value_Entered(LogicPageClass & page, std::string const & id, int control, int arg, std::string const & raw)
{
	Sync_Trigger_Memory();
	if (control == ID_EVENT_PARAM) {
		int const idx = _TriggerMem.EventList.Current;
		auto const cur = page.Map().Get_Trigger(id);
		if (!cur.has_value() || idx < 0 || idx >= (int)cur->Events.size()) return false;
		MapCatalog::Entry const * cur_entry = MapCatalog::Event(cur->Events[(size_t)idx].Id());
		if (cur_entry == nullptr || arg < 0 || arg >= (int)cur_entry->Params.size()) return false;
		bool ok = false;
		page.Change("Edit event", [&](MapLogic::Map & m) {
			auto t = m.Get_Trigger(id);
			if (!t.has_value() || idx < 0 || idx >= (int)t->Events.size()) return;
			MapLogic::Step & step = t->Events[(size_t)idx];
			MapCatalog::Entry const * entry = MapCatalog::Event(step.Id());
			if (entry == nullptr || arg < 0 || arg >= (int)entry->Params.size()) return;
			MapValue::Set(*entry, entry->Params[(size_t)arg], step, raw);
			ok = m.Put(*t);
		});
		if (ok) Clamp_Line_Scroll(_TriggerMem.EventList, (int)cur->Events.size(), 9);
		return ok;
	}

	if (control == ID_ACTION_PARAM) {
		int const idx = _TriggerMem.ActionList.Current;
		auto const cur = page.Map().Get_Trigger(id);
		if (!cur.has_value() || idx < 0 || idx >= (int)cur->Actions.size()) return false;
		MapCatalog::Entry const * cur_entry = MapCatalog::Action(cur->Actions[(size_t)idx].Id());
		if (cur_entry == nullptr || arg < 0 || arg >= (int)cur_entry->Params.size()) return false;
		bool ok = false;
		page.Change("Edit action", [&](MapLogic::Map & m) {
			auto t = m.Get_Trigger(id);
			if (!t.has_value() || idx < 0 || idx >= (int)t->Actions.size()) return;
			MapLogic::Step & step = t->Actions[(size_t)idx];
			MapCatalog::Entry const * entry = MapCatalog::Action(step.Id());
			if (entry == nullptr || arg < 0 || arg >= (int)entry->Params.size()) return;
			MapValue::Set(*entry, entry->Params[(size_t)arg], step, raw);
			ok = m.Put(*t);
		});
		if (ok) Clamp_Line_Scroll(_TriggerMem.ActionList, (int)cur->Actions.size(), 11);
		return ok;
	}
	return false;
}


void TriggerTabClass::Map_Answered(LogicPageClass & page, std::string const & id, int control, int arg, MapSession::Answer const & answer)
{
	// CELL_TAGS and OBJECT_TAGS edits are applied live by MapSession while clicking on the map;
	// Paint() re-reads Cell_Tags() and Objects() afresh when the page reopens.
	(void)page;
	(void)id;
	(void)control;
	(void)arg;
	(void)answer;
}


bool TriggerTabClass::Key(LogicPageClass & page, std::string const & id, int code, int key)
{
	bool const pure_ctrl = (key & WWKEY_CTRL_BIT) != 0 && (key & WWKEY_ALT_BIT) == 0;
	bool const no_mod = (key & (WWKEY_CTRL_BIT | WWKEY_ALT_BIT)) == 0;

	if (page.Has_Focus(ID_EVENTS_LIST, 0)) {
		MapLogic::Map const map = page.Map();
		auto t = map.Get_Trigger(id);
		if (!t.has_value()) return false;
		if (pure_ctrl && code == 'C') {
			if (_TriggerMem.EventList.Current >= 0 && _TriggerMem.EventList.Current < (int)t->Events.size()) {
				_CopiedEvent = t->Events[(size_t)_TriggerMem.EventList.Current];
			}
			return true;
		}
		if (pure_ctrl && code == 'V') {
			if (!_CopiedEvent.has_value() || (int)t->Events.size() >= MapLogic::MAX_TRIGGER_EVENTS) return true;
			int const count = (int)t->Events.size();
			int const pos = (_TriggerMem.EventList.Current >= 0 && _TriggerMem.EventList.Current < count) ? (_TriggerMem.EventList.Current + 1) : count;
			MapLogic::Step const pasted = *_CopiedEvent;
			if (page.Change("Paste event", [&](MapLogic::Map & m) {
				auto tr = m.Get_Trigger(id);
				if (!tr.has_value() || (int)tr->Events.size() >= MapLogic::MAX_TRIGGER_EVENTS) return;
				int const at = std::clamp(pos, 0, (int)tr->Events.size());
				tr->Events.insert(tr->Events.begin() + at, pasted);
				m.Put(*tr);
			})) {
				_TriggerMem.EventList.Current = pos;
				Clamp_Line_Scroll(_TriggerMem.EventList, count + 1, 9);
			}
			return true;
		}
		if (no_mod && code == VK_DELETE) {
			Pressed(page, id, ID_EVENTS_LIST, LogicPageClass::LINE_DELETE);
			return true;
		}
	}

	if (page.Has_Focus(ID_ACTIONS_LIST, 0)) {
		MapLogic::Map const map = page.Map();
		auto t = map.Get_Trigger(id);
		if (!t.has_value()) return false;
		if (pure_ctrl && code == 'C') {
			if (_TriggerMem.ActionList.Current >= 0 && _TriggerMem.ActionList.Current < (int)t->Actions.size()) {
				_CopiedAction = t->Actions[(size_t)_TriggerMem.ActionList.Current];
			}
			return true;
		}
		if (pure_ctrl && code == 'V') {
			if (!_CopiedAction.has_value()) return true;
			int const count = (int)t->Actions.size();
			int const pos = (_TriggerMem.ActionList.Current >= 0 && _TriggerMem.ActionList.Current < count) ? (_TriggerMem.ActionList.Current + 1) : count;
			MapLogic::Step const pasted = *_CopiedAction;
			if (page.Change("Paste action", [&](MapLogic::Map & m) {
				auto tr = m.Get_Trigger(id);
				if (!tr.has_value()) return;
				int const at = std::clamp(pos, 0, (int)tr->Actions.size());
				tr->Actions.insert(tr->Actions.begin() + at, pasted);
				m.Put(*tr);
			})) {
				_TriggerMem.ActionList.Current = pos;
				Clamp_Line_Scroll(_TriggerMem.ActionList, count + 1, 11);
			}
			return true;
		}
		if (no_mod && code == VK_DELETE) {
			Pressed(page, id, ID_ACTIONS_LIST, LogicPageClass::LINE_DELETE);
			return true;
		}
	}

	return false;
}

} // namespace


std::unique_ptr<LogicTabClass> Trigger_Tab(void)
{
	return std::make_unique<TriggerTabClass>();
}
