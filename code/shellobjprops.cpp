// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "mapobjects.h"

#include "blight.hh"
#include "builtype.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "mapsession.h"
#include "session.h"
#include "shelldialogs.h"
#include "shellform.h"
#include "shelllogic.h"
#include "spawnhouse.h"
#include "special.hh"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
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
	return s.empty() || Case_Equal(s, "none") || Case_Equal(s, "<none>");
}


bool Parse_Strict_Int(std::string_view text, int & out)
{
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
	while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
	if (text.empty()) return false;
	std::string copy(text);
	char * end = nullptr;
	long long const val = std::strtoll(copy.c_str(), &end, 10);
	if (end == copy.c_str() || *end != '\0' || val < INT_MIN || val > INT_MAX) return false;
	out = static_cast<int>(val);
	return true;
}


std::string Friendly_Type_Name(MapObjects::Section kind, std::string_view id)
{
	MapCatalog::Value cat = MapCatalog::Value::UNIT;
	switch (kind) {
	case MapObjects::Section::UNITS:      cat = MapCatalog::Value::UNIT; break;
	case MapObjects::Section::INFANTRY:   cat = MapCatalog::Value::INFANTRY; break;
	case MapObjects::Section::AIRCRAFT:   cat = MapCatalog::Value::AIRCRAFT; break;
	case MapObjects::Section::STRUCTURES: cat = MapCatalog::Value::BUILDING; break;
	default:                              return Shown_Name(std::string(id));
	}
	for (MapValue::Item const & item : MapSession::Lists().All(cat)) {
		if (Case_Equal(item.Id, id)) {
			return item.Name.empty() ? Shown_Name(item.Id) : item.Name;
		}
	}
	return Shown_Name(std::string(id));
}


BuildingTypeClass const * Find_Building_Type(std::string_view id)
{
	if (id.empty()) return nullptr;
	for (int i = 0; i < BuildingTypes.Count(); ++i) {
		BuildingTypeClass const * const bt = BuildingTypes[i];
		if (bt && bt->Name() && Case_Equal(bt->Name(), id)) return bt;
	}
	StructType sid = BuildingTypeClass::From_Name(std::string(id).c_str());
	if (sid != STRUCT_NONE) {
		StructType const placed = BuildingTypeClass::Scenario_Placed_Type(sid);
		if (placed != STRUCT_NONE) sid = placed;
		if (int(sid) >= 0 && int(sid) < BuildingTypes.Count()) return BuildingTypes[sid];
	}
	return nullptr;
}


int Normalize_Rank(int rank_int)
{
	if (rank_int >= MapObjects::RANK_ELITE) return MapObjects::RANK_ELITE;
	if (rank_int >= MapObjects::RANK_VETERAN) return MapObjects::RANK_VETERAN;
	return MapObjects::RANK_ROOKIE;
}


struct UpgradeOption {
	std::string Id;
	std::string Name;
};


class ShellObjPropsClass : public ShellFormScreenClass
{
public:
	ShellObjPropsClass(std::vector<MapObjects::ObjectRef> refs, MapObjects::SelectionSummary summary) :
		Refs(std::move(refs)),
		Summary(std::move(summary))
	{
		Use_Backdrop(150);
		Use_MenuStudio_Skin();
		Init_Data();
		Compute_Height();
	}

protected:
	static constexpr int CHOICE_KEEP_MIXED = -1000;

	enum ControlId {
		ID_HOUSE = 100,
		ID_FACING = 101,
		ID_COMPASS = 102,
		ID_HEALTH = 103,
		ID_RANK = 104,
		ID_TAG = 105,
		ID_GROUP = 106,
		ID_MISSION = 107,
		ID_FOLLOWS = 108,
		ID_ON_BRIDGE = 110,
		ID_RECRUITABLE = 111,
		ID_AUTOCREATE = 112,
		ID_SELLABLE = 120,
		ID_REBUILD = 121,
		ID_AI_REPAIRS = 122,
		ID_POWERED = 123,
		ID_NOMINAL = 124,
		ID_SPOTLIGHT = 125,
		ID_UPGRADE = 130,

		ID_APPLY = 900,
		ID_CANCEL = 901
	};

	static constexpr float WIDTH = 2240.0f;
	static constexpr float PAD = 64.0f;
	static constexpr float INNER_W = WIDTH - PAD * 2.0f;
	static constexpr float COL_GAP = 64.0f;
	static constexpr float COL_W = (INNER_W - COL_GAP) * 0.5f;
	static constexpr float COL0_X = PAD;
	static constexpr float COL1_X = PAD + COL_W + COL_GAP;
	static constexpr float CONTENT_Y = 156.0f;
	static constexpr float FIELD_H = 58.0f;
	static constexpr float ROW_STEP = 102.0f;

	virtual float Box_Width() const override { return WIDTH; }
	virtual float Box_Height() const override { return Height; }
	virtual int Abandoned() override { return 0; }

	virtual void Render(ShellCanvasClass & canvas) override
	{
		Form_Begin(canvas);
		Panel(canvas, 0.0f, 0.0f, WIDTH, Height);
		Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "OBJ", "OBJECT PROPERTIES", SHELL_AMBER);

		Fit_Field(canvas, PAD, 94.0f, INNER_W, Subtitle.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);

		float y0 = CONTENT_Y;
		float y1 = CONTENT_Y;

		// Left column: core properties shared across object types.
		if (Summary.House.Present) {
			Render_House(canvas, COL0_X, y0, COL_W);
			y0 += ROW_STEP;
		}
		if (Summary.Facing.Present) {
			Render_Facing(canvas, COL0_X, y0, COL_W);
			y0 += ROW_STEP;
		}
		if (Summary.Health.Present || Summary.Rank.Present) {
			Render_Health_And_Rank(canvas, COL0_X, y0, COL_W);
			y0 += ROW_STEP;
		}
		if (Summary.Tag.Present) {
			Render_Tag(canvas, COL0_X, y0, COL_W);
			y0 += ROW_STEP;
		}

		bool const has_movers = Has_Movers();
		bool const has_structs = Summary.HasStructures;

		if (has_movers && has_structs) {
			Render_Mover_Fields(canvas, COL0_X, y0, COL_W, false);
			Render_Structure_Fields(canvas, COL1_X, y1, COL_W, true);
		} else if (has_movers) {
			Render_Mover_Fields(canvas, COL1_X, y1, COL_W, true);
		} else if (has_structs) {
			if (Summary.Spotlight.Present) {
				Render_Spotlight(canvas, COL0_X, y0, COL_W);
				y0 += ROW_STEP;
			}
			Render_Structure_Fields(canvas, COL1_X, y1, COL_W, false);
		}

		Render_Footer(canvas);
		Form_End(canvas);
	}

	virtual void Text_Entered(int id, int, std::string const & text) override
	{
		if (id == ID_FACING) {
			Handle_Int_Field(text, Summary.Facing, Patch.Facing, FacingText, FacingBad, 0, 255);
		} else if (id == ID_HEALTH) {
			Handle_Int_Field(text, Summary.Health, Patch.Health, HealthText, HealthBad, 1, MapObjects::MAX_HEALTH);
		} else if (id == ID_GROUP) {
			Handle_Int_Field(text, Summary.Group, Patch.Group, GroupText, GroupBad, -1, 99);
		}
		Refresh_Error();
	}

	virtual void Choices(int id, int arg, std::vector<ShellChoiceType> & choices, int & current) override
	{
		OpenStrings.clear();
		current = CHOICE_KEEP_MIXED;

		auto push_str = [&](std::string raw, std::string label, std::string sub = {}) {
			int const idx = (int)OpenStrings.size();
			OpenStrings.push_back(std::move(raw));
			choices.push_back({idx, std::move(label), std::move(sub)});
			return idx;
		};

		if (id == ID_HOUSE) {
			if (Summary.House.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			std::optional<std::string> const active = Effective_String(Summary.House, Patch.House);
			bool found = !active.has_value();

			auto add_house = [&](std::string const & raw, std::string const & label, std::string const & sub) {
				for (std::string const & ex : OpenStrings) {
					if (Case_Equal(ex, raw)) return;
				}
				int const idx = push_str(raw, label, sub);
				if (active.has_value() && Case_Equal(*active, raw)) {
					current = idx;
					found = true;
				}
			};

			if (Session.Type != GAME_NORMAL) {
				for (int s = 0; s < MapObjects::START_COUNT; ++s) {
					char const * const sp = Spawn_House_Name(s);
					add_house(sp, Spawn_Label(s), sp);
				}
				add_house("Neutral", "Neutral", {});
				add_house("Special", "Special", {});
			} else {
				for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::HOUSE)) {
					std::string const lbl = r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
					add_house(r.Id, lbl, Case_Equal(lbl, r.Id) ? std::string{} : r.Id);
				}
			}
			for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::HOUSE_NAME)) {
				std::string const lbl = item.Name.empty() ? Shown_Name(item.Id) : item.Name;
				add_house(item.Id, lbl, Case_Equal(lbl, item.Id) ? std::string{} : item.Id);
			}
			if (!found && active.has_value()) {
				current = push_str(*active, Shown_Name(*active), "Not listed");
			}
			return;
		}

		if (id == ID_RANK) {
			if (Summary.Rank.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			choices.push_back({MapObjects::RANK_ROOKIE, "Rookie"});
			choices.push_back({MapObjects::RANK_VETERAN, "Veteran"});
			choices.push_back({MapObjects::RANK_ELITE, "Elite"});
			if (auto const active = Effective_Int(Summary.Rank, Patch.Rank)) {
				current = Normalize_Rank(*active);
			}
			return;
		}

		if (id == ID_TAG) {
			if (Summary.Tag.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			std::optional<std::string> const active = Effective_String(Summary.Tag, Patch.Tag);
			int const none_idx = push_str("None", "None");
			bool found = !active.has_value() || Is_Empty_Or_None(*active);
			if (active.has_value() && Is_Empty_Or_None(*active)) current = none_idx;

			for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::TAG)) {
				std::string const lbl = r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
				int const idx = push_str(r.Id, lbl, r.Id);
				if (active.has_value() && Case_Equal(*active, r.Id)) {
					current = idx;
					found = true;
				}
			}
			if (!found && active.has_value()) {
				current = push_str(*active, Shown_Name(*active), "Missing");
			}
			return;
		}

		if (id == ID_MISSION) {
			if (Summary.Mission.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			std::optional<std::string> const active = Effective_String(Summary.Mission, Patch.Mission);
			bool found = !active.has_value();
			for (char const * name : MapObjects::UNIT_MISSIONS) {
				int const idx = push_str(name, name);
				if (active.has_value() && Case_Equal(*active, name)) {
					current = idx;
					found = true;
				}
			}
			if (!found && active.has_value()) {
				current = push_str(*active, Shown_Name(*active), "Custom");
			}
			return;
		}

		if (id == ID_FOLLOWS) {
			if (Summary.Follows.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			std::optional<int> const active = Effective_Int(Summary.Follows, Patch.Follows);
			choices.push_back({-1, "None"});
			if (active.has_value() && *active < 0) current = -1;

			for (int i = 0; i < (int)UnitsList.size(); ++i) {
				bool cycle = false;
				for (int sel_idx : SelectedUnitIndices) {
					if (MapObjects::Follows_Creates_Cycle(UnitsList, sel_idx, i)) {
						cycle = true;
						break;
					}
				}
				if (cycle) continue;
				MapObjects::Unit const & u = UnitsList[(size_t)i];
				std::string const lbl = "#" + std::to_string(i) + " " + Friendly_Type_Name(MapObjects::Section::UNITS, u.Type);
				std::string const sub = Shown_Name(u.House) + " (" + std::to_string(u.At.X) + ", " + std::to_string(u.At.Y) + ")";
				choices.push_back({i, lbl, sub});
				if (active.has_value() && *active == i) current = i;
			}
			return;
		}

		if (id == ID_SPOTLIGHT) {
			if (Summary.Spotlight.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			for (int i = 0; i < MapObjects::SPOTLIGHT_COUNT; ++i) {
				choices.push_back({i, MapObjects::Spotlight_Label(i)});
			}
			if (auto const active = Effective_Int(Summary.Spotlight, Patch.Spotlight)) {
				current = *active;
			}
			return;
		}

		if (id == ID_UPGRADE && arg >= 0 && arg < MapObjects::MAX_UPGRADES) {
			auto const & tri = Summary.Upgrades[(size_t)arg];
			auto const & patch_slot = Patch.Upgrades[(size_t)arg];
			if (tri.Mixed) {
				choices.push_back({CHOICE_KEEP_MIXED, "Keep mixed"});
			}
			std::optional<std::string> const active = Effective_String(tri, patch_slot);
			int const none_idx = push_str("None", "None");
			bool found = !active.has_value() || Is_Empty_Or_None(*active);
			if (active.has_value() && Is_Empty_Or_None(*active)) current = none_idx;

			for (UpgradeOption const & opt : ValidUpgrades) {
				int const idx = push_str(opt.Id, opt.Name, Case_Equal(opt.Name, opt.Id) ? std::string{} : opt.Id);
				if (active.has_value() && Case_Equal(*active, opt.Id)) {
					current = idx;
					found = true;
				}
			}
			if (!found && active.has_value()) {
				current = push_str(*active, Friendly_Type_Name(MapObjects::Section::STRUCTURES, *active), "Not valid for host");
			}
			return;
		}
	}

	virtual void Picked(int id, int arg, int value) override
	{
		if (id == ID_HOUSE) {
			if (value == CHOICE_KEEP_MIXED) {
				Patch.House.reset();
			} else if (value >= 0 && value < (int)OpenStrings.size()) {
				std::string const & chosen = OpenStrings[(size_t)value];
				if (!Summary.House.Mixed && Case_Equal(chosen, Summary.House.Value)) Patch.House.reset();
				else Patch.House = chosen;
			}
		} else if (id == ID_RANK) {
			if (value == CHOICE_KEEP_MIXED) {
				Patch.Rank.reset();
			} else if (!Summary.Rank.Mixed && Normalize_Rank(Summary.Rank.Value) == value) {
				Patch.Rank.reset();
			} else {
				Patch.Rank = value;
			}
		} else if (id == ID_TAG) {
			if (value == CHOICE_KEEP_MIXED) {
				Patch.Tag.reset();
			} else if (value >= 0 && value < (int)OpenStrings.size()) {
				std::string const & chosen = OpenStrings[(size_t)value];
				bool const same_none = Is_Empty_Or_None(chosen) && Is_Empty_Or_None(Summary.Tag.Value);
				if (!Summary.Tag.Mixed && (same_none || Case_Equal(chosen, Summary.Tag.Value))) Patch.Tag.reset();
				else Patch.Tag = chosen;
			}
		} else if (id == ID_MISSION) {
			if (value == CHOICE_KEEP_MIXED) {
				Patch.Mission.reset();
			} else if (value >= 0 && value < (int)OpenStrings.size()) {
				std::string const & chosen = OpenStrings[(size_t)value];
				if (!Summary.Mission.Mixed && Case_Equal(chosen, Summary.Mission.Value)) Patch.Mission.reset();
				else Patch.Mission = chosen;
			}
		} else if (id == ID_FOLLOWS) {
			if (value == CHOICE_KEEP_MIXED) {
				Patch.Follows.reset();
			} else if (!Summary.Follows.Mixed && value == Summary.Follows.Value) {
				Patch.Follows.reset();
			} else {
				Patch.Follows = value;
			}
		} else if (id == ID_SPOTLIGHT) {
			if (value == CHOICE_KEEP_MIXED) {
				Patch.Spotlight.reset();
			} else if (!Summary.Spotlight.Mixed && value == Summary.Spotlight.Value) {
				Patch.Spotlight.reset();
			} else {
				Patch.Spotlight = value;
			}
		} else if (id == ID_UPGRADE && arg >= 0 && arg < MapObjects::MAX_UPGRADES) {
			auto const & tri = Summary.Upgrades[(size_t)arg];
			auto & patch_slot = Patch.Upgrades[(size_t)arg];
			if (value == CHOICE_KEEP_MIXED) {
				patch_slot.reset();
			} else if (value >= 0 && value < (int)OpenStrings.size()) {
				std::string const & chosen = OpenStrings[(size_t)value];
				bool const same_none = Is_Empty_Or_None(chosen) && Is_Empty_Or_None(tri.Value);
				if (!tri.Mixed && (same_none || Case_Equal(chosen, tri.Value))) patch_slot.reset();
				else patch_slot = chosen;
			}
		}
		Refresh_Error();
	}

	virtual void Checked(int id, int, bool) override
	{
		switch (id) {
		case ID_ON_BRIDGE:   Step_Tri_Check(Summary.OnBridge, Patch.OnBridge); break;
		case ID_RECRUITABLE: Step_Tri_Check(Summary.Recruitable, Patch.Recruitable); break;
		case ID_AUTOCREATE:  Step_Tri_Check(Summary.Autocreate, Patch.Autocreate); break;
		case ID_SELLABLE:    Step_Tri_Check(Summary.Sellable, Patch.Sellable); break;
		case ID_REBUILD:     Step_Tri_Check(Summary.Rebuild, Patch.Rebuild); break;
		case ID_AI_REPAIRS:  Step_Tri_Check(Summary.AIRepairs, Patch.AIRepairs); break;
		case ID_POWERED:     Step_Tri_Check(Summary.Powered, Patch.Powered); break;
		case ID_NOMINAL:     Step_Tri_Check(Summary.Nominal, Patch.Nominal); break;
		default: break;
		}
		Dirty = true;
	}

	virtual void Pressed(int id, int arg) override
	{
		if (id == ID_COMPASS && arg >= 0 && arg < MapObjects::COMPASS_COUNT) {
			int const dir = MapObjects::Compass_Dir(arg);
			FacingText = std::to_string(dir);
			FacingBad = false;
			if (!Summary.Facing.Mixed && dir == Summary.Facing.Value) Patch.Facing.reset();
			else Patch.Facing = dir;
			Refresh_Error();
		} else if (id == ID_APPLY) {
			Try_Apply();
		} else if (id == ID_CANCEL) {
			Form_Close(0);
		}
	}

	virtual int Form_Key(int code, int) override
	{
		if (code == VK_ESCAPE) return 0;
		return -1;
	}

private:
	bool Has_Movers() const
	{
		return Summary.HasUnits || Summary.HasInfantry || Summary.HasAircraft;
	}

	static std::optional<std::string> Effective_String(MapObjects::Tri<std::string> const & tri, std::optional<std::string> const & patch)
	{
		if (patch.has_value()) return patch;
		if (tri.Present && !tri.Mixed) return tri.Value;
		return std::nullopt;
	}

	static std::optional<int> Effective_Int(MapObjects::Tri<int> const & tri, std::optional<int> const & patch)
	{
		if (patch.has_value()) return patch;
		if (tri.Present && !tri.Mixed) return tri.Value;
		return std::nullopt;
	}

	static void Step_Tri_Check(MapObjects::Tri<bool> const & tri, std::optional<bool> & patch)
	{
		if (!tri.Mixed) {
			bool const cur = patch.has_value() ? *patch : tri.Value;
			bool const next = !cur;
			if (next == tri.Value) patch.reset();
			else patch = next;
		} else {
			// Cycle Mixed -> On -> Off -> Mixed so mixed values can always be reverted to untouched.
			if (!patch.has_value()) patch = true;
			else if (*patch) patch = false;
			else patch.reset();
		}
	}

	static void Handle_Int_Field(std::string const & text, MapObjects::Tri<int> const & tri,
		std::optional<int> & patch, std::string & field_text, bool & bad, int lo, int hi)
	{
		field_text = text;
		std::string_view sv = text;
		while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
		while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);

		if (tri.Mixed && (sv.empty() || Case_Equal(sv, "mixed"))) {
			patch.reset();
			field_text = "Mixed";
			bad = false;
			return;
		}

		int val = 0;
		if (!Parse_Strict_Int(sv, val) || val < lo || val > hi) {
			bad = true;
			return;
		}
		bad = false;
		field_text = std::to_string(val);
		if (!tri.Mixed && val == tri.Value) patch.reset();
		else patch = val;
	}

	void Init_Data()
	{
		MapText::Document const & doc = MapSession::Project().Text();

		// Build human-readable subtitle describing the selection.
		if (Summary.Count == 1 && !Summary.SameType.empty()) {
			std::string const name = Friendly_Type_Name(Summary.SameSection, Summary.SameType);
			if (Summary.House.Present && !Summary.House.Mixed && !Summary.House.Value.empty()) {
				Subtitle = name + " (" + Resolve_House_Label(Summary.House.Value) + ")";
			} else {
				Subtitle = name;
			}
		} else if (!Summary.SameType.empty()) {
			Subtitle = std::to_string(Summary.Count) + " " + Friendly_Type_Name(Summary.SameSection, Summary.SameType);
		} else {
			std::string parts;
			auto add_part = [&](bool has, MapObjects::Section sec, char const * singular, char const * plural) {
				if (!has) return;
				int n = 0;
				for (MapObjects::ObjectRef const & r : Refs) {
					if (r.Kind == sec) ++n;
				}
				if (n <= 0) return;
				if (!parts.empty()) parts += ", ";
				parts += std::to_string(n) + " " + (n == 1 ? singular : plural);
			};
			add_part(Summary.HasUnits, MapObjects::Section::UNITS, "unit", "units");
			add_part(Summary.HasInfantry, MapObjects::Section::INFANTRY, "infantry", "infantry");
			add_part(Summary.HasAircraft, MapObjects::Section::AIRCRAFT, "aircraft", "aircraft");
			add_part(Summary.HasStructures, MapObjects::Section::STRUCTURES, "structure", "structures");
			Subtitle = std::to_string(Summary.Count) + " selected (" + parts + ")";
		}

		// Initial text values for numeric fields.
		FacingText = Summary.Facing.Mixed ? "Mixed" : std::to_string(Summary.Facing.Value);
		HealthText = Summary.Health.Mixed ? "Mixed" : std::to_string(Summary.Health.Value);
		GroupText = Summary.Group.Mixed ? "Mixed" : std::to_string(Summary.Group.Value);

		// Gather [Units] list and indices of selected units for Follows cycle detection.
		if (Summary.Follows.Present) {
			UnitsList = MapObjects::Read_Units(doc);
			for (MapObjects::ObjectRef const & r : Refs) {
				if (r.Kind != MapObjects::Section::UNITS) continue;
				for (int i = 0; i < (int)UnitsList.size(); ++i) {
					if (UnitsList[(size_t)i].Key == r.Key) {
						SelectedUnitIndices.push_back(i);
						break;
					}
				}
			}
		}

		// Determine valid upgrade options when all selected structures share one host building type.
		if (Summary.HasStructures) {
			std::string common_type;
			bool same_type = true;
			for (MapObjects::ObjectRef const & r : Refs) {
				if (r.Kind != MapObjects::Section::STRUCTURES) continue;
				auto const st = MapObjects::Get_Structure(doc, r.Key);
				if (!st.has_value()) continue;
				if (common_type.empty()) {
					common_type = st->Type;
				} else if (!Case_Equal(common_type, st->Type)) {
					same_type = false;
					break;
				}
			}
			if (same_type && !common_type.empty()) {
				BuildingTypeClass const * const host = Find_Building_Type(common_type);
				int host_slots = host ? std::clamp(host->Upgrades, 0, MapObjects::MAX_UPGRADES) : 0;
				if (host != nullptr) {
					for (int i = 0; i < BuildingTypes.Count(); ++i) {
						BuildingTypeClass const * const bt = BuildingTypes[i];
						if (!bt || !bt->Name() || bt->PowersUpBuilding.empty()) continue;
						if (Case_Equal(bt->PowersUpBuilding.c_str(), host->Name())
							|| Case_Equal(bt->PowersUpBuilding.c_str(), common_type)) {
							std::string const label = (bt->Full_Name() && bt->Full_Name()[0] != '\0')
								? Shell_From_Ansi(bt->Full_Name())
								: Shown_Name(bt->Name());
							ValidUpgrades.push_back({bt->Name(), label});
						}
					}
				}
				if (!ValidUpgrades.empty() && host_slots > 0) {
					UpgradeSlotCount = host_slots;
				}
				for (int s = 0; s < MapObjects::MAX_UPGRADES; ++s) {
					auto const & u = Summary.Upgrades[(size_t)s];
					if (u.Present && (u.Mixed || !Is_Empty_Or_None(u.Value))) {
						UpgradeSlotCount = std::max(UpgradeSlotCount, s + 1);
					}
				}
			}
		}
	}

	void Compute_Height()
	{
		float y0 = CONTENT_Y;
		float y1 = CONTENT_Y;

		if (Summary.House.Present) y0 += ROW_STEP;
		if (Summary.Facing.Present) y0 += ROW_STEP;
		if (Summary.Health.Present || Summary.Rank.Present) y0 += ROW_STEP;
		if (Summary.Tag.Present) y0 += ROW_STEP;

		bool const has_movers = Has_Movers();
		bool const has_structs = Summary.HasStructures;

		auto mover_height = [&]() {
			float h = 0.0f;
			if (Summary.Group.Present || Summary.Mission.Present) h += ROW_STEP;
			if (Summary.Follows.Present) h += ROW_STEP;
			int flags = (Summary.OnBridge.Present ? 1 : 0)
				+ (Summary.Recruitable.Present ? 1 : 0)
				+ (Summary.Autocreate.Present ? 1 : 0);
			if (flags > 0) h += has_structs ? 72.0f : float(flags) * 64.0f + 12.0f;
			return h;
		};

		auto struct_height = [&](bool with_spotlight) {
			float h = 44.0f + 204.0f;		// Heading + 5 checkboxes in 2 cols (3 rows).
			if (with_spotlight && Summary.Spotlight.Present) h += ROW_STEP;
			if (UpgradeSlotCount > 0) h += 44.0f + float(UpgradeSlotCount) * ROW_STEP;
			return h;
		};

		if (has_movers && has_structs) {
			y0 += mover_height();
			y1 += struct_height(true);
		} else if (has_movers) {
			y1 += 44.0f + mover_height();
		} else if (has_structs) {
			if (Summary.Spotlight.Present) y0 += ROW_STEP;
			y1 += struct_height(false);
		}

		Height = std::clamp(std::max(y0, y1) + 196.0f, 640.0f, 1540.0f);
	}

	std::string Spawn_Label(int spawn_idx) const
	{
		std::string label = "Start " + std::to_string(spawn_idx + 1);
		for (int i = 0; i < Houses.Count(); ++i) {
			HouseClass const * const h = Houses[i];
			if (!h || h->SpawnWaypoint != spawn_idx) continue;
			if (h == PlayerPtr) {
				label += " (You)";
			} else if (h->Class && h->Class->Full_Name() && h->Class->Full_Name()[0] != '\0') {
				label += " - " + Shell_From_Ansi(h->Class->Full_Name());
			}
			break;
		}
		return label;
	}

	std::string Resolve_House_Label(std::string const & raw) const
	{
		int const sp = Spawn_House_Waypoint(raw.c_str());
		if (sp >= 0) return Spawn_Label(sp);
		for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::HOUSE)) {
			if (Case_Equal(r.Id, raw)) return r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
		}
		for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::HOUSE_NAME)) {
			if (Case_Equal(item.Id, raw)) return item.Name.empty() ? Shown_Name(item.Id) : item.Name;
		}
		return Shown_Name(raw);
	}

	bool House_Is_Known(std::string const & raw) const
	{
		if (Spawn_House_Waypoint(raw.c_str()) >= 0) return true;
		if (Case_Equal(raw, "Neutral") || Case_Equal(raw, "Special")) return true;
		for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::HOUSE)) {
			if (Case_Equal(r.Id, raw)) return true;
		}
		for (MapValue::Item const & item : MapSession::Lists().All(MapCatalog::Value::HOUSE_NAME)) {
			if (Case_Equal(item.Id, raw)) return true;
		}
		return false;
	}

	void Render_House(ShellCanvasClass & canvas, float x, float y, float w)
	{
		Fit_Field(canvas, x, y, w, "Side / House", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		std::optional<std::string> const active = Effective_String(Summary.House, Patch.House);
		bool missing = false;
		std::string shown = "Mixed";
		if (active.has_value()) {
			shown = Resolve_House_Label(*active);
			missing = !active->empty() && !House_Is_Known(*active);
		}
		Pick_Field(ID_HOUSE, 0, x, y + 30.0f, w, FIELD_H, shown, missing);
	}

	void Render_Facing(ShellCanvasClass & canvas, float x, float y, float w)
	{
		Fit_Field(canvas, x, y, w, "Facing (0 to 255)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		float const num_w = 152.0f;
		float const fy = y + 30.0f;
		Text_Field(ID_FACING, 0, x, fy, num_w, FIELD_H, FacingText, 12, ",;");
		if (FacingBad) canvas.Fill(x, fy, 4.0f, FIELD_H, SHELL_AMBER);

		std::optional<int> const active = Effective_Int(Summary.Facing, Patch.Facing);
		int const active_compass = active.has_value() ? MapObjects::Nearest_Compass(*active) : -1;

		float const bx0 = x + num_w + 16.0f;
		float const gap = 10.0f;
		float const bw = (w - num_w - 16.0f - gap * 7.0f) / 8.0f;
		for (int i = 0; i < MapObjects::COMPASS_COUNT; ++i) {
			float const bx = bx0 + float(i) * (bw + gap);
			Form_Button(ID_COMPASS, i, bx, fy, bw, FIELD_H, MapObjects::Compass_Label(i));
			if (i == active_compass) {
				canvas.Fill(bx, fy + FIELD_H - 5.0f, bw, 5.0f, SHELL_AMBER);
			}
		}
	}

	void Render_Health_And_Rank(ShellCanvasClass & canvas, float x, float y, float w)
	{
		float const fy = y + 30.0f;
		bool const both = Summary.Health.Present && Summary.Rank.Present;
		float const half_w = both ? (w - 36.0f) * 0.5f : w;

		if (Summary.Health.Present) {
			std::string hlabel = "Health (1 to 256)";
			if (auto const active = Effective_Int(Summary.Health, Patch.Health)) {
				int const pct = std::clamp(int(std::lround(double(*active) * 100.0 / double(MapObjects::MAX_HEALTH))), 1, 100);
				hlabel += " - " + std::to_string(pct) + "%";
			}
			Fit_Field(canvas, x, y, half_w, hlabel.c_str(), SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
			Text_Field(ID_HEALTH, 0, x, fy, half_w, FIELD_H, HealthText, 12, ",;");
			if (HealthBad) canvas.Fill(x, fy, 4.0f, FIELD_H, SHELL_AMBER);
		}
		if (Summary.Rank.Present) {
			float const rx = both ? (x + half_w + 36.0f) : x;
			Fit_Field(canvas, rx, y, half_w, "Rank", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
			std::optional<int> const active = Effective_Int(Summary.Rank, Patch.Rank);
			std::string const shown = active.has_value() ? MapObjects::Rank_Label(*active) : "Mixed";
			Pick_Field(ID_RANK, 0, rx, fy, half_w, FIELD_H, shown);
		}
	}

	void Render_Tag(ShellCanvasClass & canvas, float x, float y, float w)
	{
		Fit_Field(canvas, x, y, w, "Tag", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		std::optional<std::string> const active = Effective_String(Summary.Tag, Patch.Tag);
		bool missing = false;
		std::string shown = "Mixed";
		if (active.has_value()) {
			if (Is_Empty_Or_None(*active)) {
				shown = "None";
			} else {
				bool found = false;
				for (MapLogic::Row const & r : MapSession::Map().List(MapLogic::Kind::TAG)) {
					if (Case_Equal(r.Id, *active)) {
						shown = r.Name.empty() ? Shown_Name(r.Id) : Shown_Name(r.Name);
						found = true;
						break;
					}
				}
				if (!found) {
					shown = Shown_Name(*active);
					missing = true;
				}
			}
		}
		Pick_Field(ID_TAG, 0, x, y + 30.0f, w, FIELD_H, shown, missing);
	}

	void Render_Tri_Check(ShellCanvasClass & canvas, int id, float x, float y, float w, float h,
		char const * label, MapObjects::Tri<bool> const & tri, std::optional<bool> const & patch)
	{
		bool const mixed = tri.Mixed && !patch.has_value();
		bool const on = !mixed && (patch.has_value() ? *patch : tri.Value);
		Check_Field(id, 0, x, y, w, h, label, on);
		if (mixed) {
			float const box = std::clamp(h - 16.0f, 24.0f, 40.0f);
			float const bx = x + 14.0f;
			float const by = y + (h - box) * 0.5f;
			canvas.Fill(bx, by, box, box, SHELL_AMBER);
			float const bar_h = std::max(4.0f, box * 0.14f);
			canvas.Fill(bx + box * 0.20f, by + (box - bar_h) * 0.5f, box * 0.60f, bar_h, SHELL_BLACK);
			canvas.Text(x + w - 10.0f, y + h * 0.5f - 11.0f, "MIXED", SHELL_FONT_MONO, 19.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT);
			Tip(x, y, w, h, "Mixed across the selected objects. Click to set on, off, or keep mixed.");
		}
	}

	void Render_Mover_Fields(ShellCanvasClass & canvas, float x, float & y, float w, bool with_heading)
	{
		if (with_heading) {
			Fit_Field(canvas, x, y, w, "ORDERS & BEHAVIOUR", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);
			y += 44.0f;
		}
		if (Summary.Group.Present || Summary.Mission.Present) {
			float const fy = y + 30.0f;
			bool const both = Summary.Group.Present && Summary.Mission.Present;
			float const grp_w = both ? 260.0f : w;
			if (Summary.Group.Present) {
				Fit_Field(canvas, x, y, grp_w, "Group (-1 to 99)", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
				Text_Field(ID_GROUP, 0, x, fy, grp_w, FIELD_H, GroupText, 10, ",;");
				if (GroupBad) canvas.Fill(x, fy, 4.0f, FIELD_H, SHELL_AMBER);
				Tip(x, fy, grp_w, FIELD_H, "Team group number (-1 means no group).");
			}
			if (Summary.Mission.Present) {
				float const mx = both ? (x + grp_w + 28.0f) : x;
				float const mw = both ? (w - grp_w - 28.0f) : w;
				Fit_Field(canvas, mx, y, mw, "Mission", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
				std::optional<std::string> const active = Effective_String(Summary.Mission, Patch.Mission);
				std::string const shown = active.has_value() ? Shown_Name(*active) : "Mixed";
				Pick_Field(ID_MISSION, 0, mx, fy, mw, FIELD_H, shown);
			}
			y += ROW_STEP;
		}
		if (Summary.Follows.Present) {
			Fit_Field(canvas, x, y, w, "Following unit", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
			std::optional<int> const active = Effective_Int(Summary.Follows, Patch.Follows);
			bool missing = false;
			std::string shown = "Mixed";
			if (active.has_value()) {
				if (*active < 0) {
					shown = "None";
				} else if (*active < (int)UnitsList.size()) {
					MapObjects::Unit const & u = UnitsList[(size_t)*active];
					shown = "#" + std::to_string(*active) + " " + Friendly_Type_Name(MapObjects::Section::UNITS, u.Type);
				} else {
					shown = "#" + std::to_string(*active) + " (missing)";
					missing = true;
				}
			}
			Pick_Field(ID_FOLLOWS, 0, x, y + 30.0f, w, FIELD_H, shown, missing);
			Tip(x, y + 30.0f, w, FIELD_H, "Unit this vehicle follows in a convoy. Targets that would form a loop are excluded.");
			y += ROW_STEP;
		}

		// Unit/infantry/aircraft flags.
		struct FlagItem {
			int Id;
			char const * Label;
			MapObjects::Tri<bool> const * Tri;
			std::optional<bool> * PatchOpt;
		};
		std::vector<FlagItem> flags;
		if (Summary.OnBridge.Present) flags.push_back({ID_ON_BRIDGE, "On bridge", &Summary.OnBridge, &Patch.OnBridge});
		if (Summary.Recruitable.Present) flags.push_back({ID_RECRUITABLE, "Recruitable", &Summary.Recruitable, &Patch.Recruitable});
		if (Summary.Autocreate.Present) flags.push_back({ID_AUTOCREATE, "Autocreate", &Summary.Autocreate, &Patch.Autocreate});

		if (!flags.empty()) {
			if (Summary.HasStructures) {
				float const cw = (w - 16.0f * float(flags.size() - 1)) / float(flags.size());
				for (size_t i = 0; i < flags.size(); ++i) {
					Render_Tri_Check(canvas, flags[i].Id, x + float(i) * (cw + 16.0f), y + 4.0f, cw, 54.0f,
						flags[i].Label, *flags[i].Tri, *flags[i].PatchOpt);
				}
				y += 72.0f;
			} else {
				for (FlagItem const & f : flags) {
					Render_Tri_Check(canvas, f.Id, x, y, w, 54.0f, f.Label, *f.Tri, *f.PatchOpt);
					y += 64.0f;
				}
				y += 12.0f;
			}
		}
	}

	void Render_Spotlight(ShellCanvasClass & canvas, float x, float y, float w)
	{
		Fit_Field(canvas, x, y, w, "Spotlight", SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		std::optional<int> const active = Effective_Int(Summary.Spotlight, Patch.Spotlight);
		std::string const shown = active.has_value() ? MapObjects::Spotlight_Label(*active) : "Mixed";
		Pick_Field(ID_SPOTLIGHT, 0, x, y + 30.0f, w, FIELD_H, shown);
	}

	void Render_Structure_Fields(ShellCanvasClass & canvas, float x, float & y, float w, bool with_spotlight)
	{
		Fit_Field(canvas, x, y, w, "STRUCTURE", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);
		y += 44.0f;

		struct StructFlag {
			int Id;
			char const * Label;
			MapObjects::Tri<bool> const * Tri;
			std::optional<bool> * PatchOpt;
		};
		StructFlag const flags[5] = {
			{ID_SELLABLE,   "Sellable",    &Summary.Sellable,  &Patch.Sellable},
			{ID_REBUILD,    "AI rebuilds", &Summary.Rebuild,   &Patch.Rebuild},
			{ID_AI_REPAIRS, "AI repairs",  &Summary.AIRepairs, &Patch.AIRepairs},
			{ID_POWERED,    "Powered on",  &Summary.Powered,   &Patch.Powered},
			{ID_NOMINAL,    "Nominal",     &Summary.Nominal,   &Patch.Nominal}
		};
		float const cw = (w - 24.0f) * 0.5f;
		int slot = 0;
		for (StructFlag const & f : flags) {
			if (!f.Tri->Present) continue;
			float const fx = x + float(slot / 3) * (cw + 24.0f);
			float const fy = y + float(slot % 3) * 62.0f;
			Render_Tri_Check(canvas, f.Id, fx, fy, cw, 54.0f, f.Label, *f.Tri, *f.PatchOpt);
			++slot;
		}
		y += 204.0f;

		if (with_spotlight && Summary.Spotlight.Present) {
			Render_Spotlight(canvas, x, y, w);
			y += ROW_STEP;
		}

		if (UpgradeSlotCount > 0) {
			Fit_Field(canvas, x, y, w, "UPGRADES", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);
			y += 44.0f;
			for (int s = 0; s < UpgradeSlotCount; ++s) {
				char ulabel[32];
				std::snprintf(ulabel, sizeof(ulabel), "Upgrade %d", s + 1);
				Fit_Field(canvas, x, y, w, ulabel, SHELL_FONT_MONO, 21.0f, SHELL_MUTED);

				auto const & tri = Summary.Upgrades[(size_t)s];
				auto const & patch_slot = Patch.Upgrades[(size_t)s];
				std::optional<std::string> const active = Effective_String(tri, patch_slot);
				bool missing = false;
				std::string shown = "Mixed";
				if (active.has_value()) {
					if (Is_Empty_Or_None(*active)) {
						shown = "None";
					} else {
						bool valid = false;
						for (UpgradeOption const & opt : ValidUpgrades) {
							if (Case_Equal(opt.Id, *active)) {
								shown = opt.Name;
								valid = true;
								break;
							}
						}
						if (!valid) {
							shown = Friendly_Type_Name(MapObjects::Section::STRUCTURES, *active);
							missing = true;
						}
					}
				}
				Pick_Field(ID_UPGRADE, s, x, y + 30.0f, w, FIELD_H, shown, missing);
				y += ROW_STEP;
			}
		}
	}

	bool Has_Patch() const
	{
		if (Patch.House || Patch.Facing || Patch.Health || Patch.Rank || Patch.Mission || Patch.Tag
			|| Patch.Group || Patch.OnBridge || Patch.Follows || Patch.Recruitable || Patch.Autocreate
			|| Patch.Sellable || Patch.Rebuild || Patch.Powered || Patch.AIRepairs || Patch.Nominal || Patch.Spotlight) {
			return true;
		}
		for (auto const & u : Patch.Upgrades) {
			if (u.has_value()) return true;
		}
		return false;
	}

	void Refresh_Error()
	{
		Error.clear();
		if (FacingBad) Error = "Facing must be a whole number from 0 to 255.";
		else if (HealthBad) Error = "Health must be a whole number from 1 to 256.";
		else if (GroupBad) Error = "Group must be a whole number from -1 to 99.";
		Dirty = true;
	}

	void Render_Footer(ShellCanvasClass & canvas)
	{
		Shell_Row_Rule(canvas, PAD, Height - 160.0f, INNER_W);

		float const btn_y = Height - 40.0f - 96.0f;
		float const btn_w = 340.0f;
		float const msg_w = INNER_W - btn_w * 2.0f - 64.0f;
		bool const can_apply = (Error.empty() && Has_Patch()) || Text_Active();

		if (!Error.empty()) {
			Fit_Field(canvas, PAD, btn_y + 30.0f, msg_w, Error.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_AMBER);
		} else if (Summary.Count > 1) {
			Fit_Field(canvas, PAD, btn_y + 32.0f, msg_w,
				"Fields shown as Mixed stay untouched unless you change them.", SHELL_FONT_BODY, 23.0f, SHELL_MUTED);
		}

		Form_Button(ID_APPLY, 0, WIDTH - PAD - btn_w * 2.0f - 24.0f, btn_y, btn_w, 96.0f, "APPLY", can_apply);
		Form_Button(ID_CANCEL, 0, WIDTH - PAD - btn_w, btn_y, btn_w, 96.0f, "CANCEL");
	}

	void Try_Apply()
	{
		Leave_Field();
		Refresh_Error();
		if (!Error.empty() || !MapSession::Is_Open()) return;
		if (!Has_Patch()) {
			Form_Close(0);
			return;
		}

		bool applied = false;
		bool const changed = MapSession::Change_Text("Edit object properties", [&](MapText::Document & doc) {
			applied = MapObjects::Apply_Property_Patch(doc, Refs, Patch);
		});
		if (changed && applied) {
			MapObjects::LiveSyncReport const rep = MapObjects::Sync_Live(MapSession::Project().Text());
			MapSession::Note_Live_Sync(rep.NeedsReload);
		}
		Form_Close(changed ? 1 : 0);
	}

	std::vector<MapObjects::ObjectRef> Refs;
	MapObjects::SelectionSummary Summary;
	MapObjects::PropertyPatch Patch;

	std::string Subtitle;
	std::string FacingText;
	std::string HealthText;
	std::string GroupText;
	bool FacingBad = false;
	bool HealthBad = false;
	bool GroupBad = false;
	std::string Error;

	std::vector<MapObjects::Unit> UnitsList;
	std::vector<int> SelectedUnitIndices;
	std::vector<UpgradeOption> ValidUpgrades;
	int UpgradeSlotCount = 0;

	std::vector<std::string> OpenStrings;
	float Height = 820.0f;
};

} // namespace


namespace MapObjects {

void Request_Properties_Dialog()
{
	if (!MapSession::Is_Open()) return;
	SpecialDialog = SDLG_OBJ_PROPS;
}


void Shell_Object_Properties_Page()
{
	if (!Shell_Dialogs_Available() || !MapSession::Is_Open()) return;
	std::vector<ObjectRef> const refs = Live_Selected();
	if (refs.empty()) return;
	SelectionSummary const summary = Summarize_Selection(MapSession::Project().Text(), refs);
	if (summary.Count <= 0) return;

	ShellObjPropsClass page(refs, summary);
	page.Run();
}

}
