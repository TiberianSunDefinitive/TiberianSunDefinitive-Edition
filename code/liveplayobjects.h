// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "liveplayrules.h"
#include "mapobjects.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

class Cell;
class HouseClass;
class ObjectClass;
class Point2D;
class Surface;
class TechnoTypeClass;

namespace LivePlay {
namespace Objects {

enum class CardKind : std::uint8_t {
	NONE,
	TERRAIN,		// [Terrain] tree / rock / blossom / ice floe / boxes
	OVERLAY_ROCK,	// Overlay rock (SROCK / TROCK) shown in TREES kind
	TIBERIUM,		// Tiberium brush (Tiberiums[ChoiceId])
	CLEAR_TIBERIUM,	// Clear Tiberium brush
	VEINS,			// Tiberium veins brush (OVERLAY_VEINS)
	VEINHOLE,		// Veinhole monster 3x3 (OVERLAY_VEINHOLE + DUMMY)
	WALL,			// Drag-line wall or fence (OverlayTypes[ChoiceId])
	OVERLAY,		// Single-cell overlay (goodie crate, props, tracks)
	SMUDGE,			// [Smudge] crater or scorch (SmudgeTypes[ChoiceId])
	START			// Multiplayer start position 1..8 (ChoiceId = 0..7)
};

struct CardInfo {
	CardKind Kind = CardKind::NONE;
	int ChoiceId = -1;		// Type heap ID, Tiberium index, or start index 0..7.
	std::string Name;
	bool Enabled = true;
	bool Active = false;
};

struct PlaceCheck {
	bool Valid = false;
	std::vector<MapLand::Place> Cells;
	std::string Why;
	std::string HostKey;	// Non-empty when placing a building upgrade onto a matching host.
};

void Reset_Session();
void On_Restarted();
void Clear_Tool();
bool Tool_Active();

// Features tab (Tab 5): 6 kinds in 3 + 3 rows.
int Kind_Count();
char const * Kind_Label(int index);
char const * Kind_Title(int index);
int Active_Kind();
void Select_Kind(int index);

void Fit(int places);
int Page();
int Pages();
void Turn_Page(int delta);
bool Card_At(int place, bool can_edit, CardInfo & out);
bool Card_Tip(int place, bool can_edit, char const * blocked_reason, std::string & title, std::string & body);
void Cards_For_Kind(int kind, std::vector<CardInfo> & out);
std::string Card_Internal_Id(CardInfo const & card);
bool Card_Is_Active(CardInfo const & card);
bool Card_Tip_For(CardInfo const & card, bool can_edit, char const * blocked_reason, std::string & title, std::string & body);
bool Pick_Card(int kind, CardInfo const & card, std::string & out_msg);

bool Is_Remove_Active();

bool Render_Card_Art(CardInfo const & card, int width, int height, std::vector<std::uint32_t> & out_argb);
bool Render_Techno_Fallback_Art(TechnoTypeClass const * type, HouseClass const * house,
	int width, int height, std::vector<std::uint32_t> & out_argb);

bool Click_Card(int place, std::string & out_msg);
bool Start_Remove(std::string & out_msg);
bool Copy_At(Cell const & cell, std::string & out_msg);

bool Supports_Drag();
bool Is_Dragging();
bool Begin_Drag(Cell const & cell, std::string & out_msg);
bool Drag_Move(Cell const & cell, std::string & out_msg);
bool End_Drag(std::string & out_msg);
void Cancel_Drag();
bool Click_Map(Cell const & cell, std::string & out_msg);
bool Remove_At(Cell const & cell, ObjectClass * obj, std::string & out_msg);

// House name mapping between live houses and map INI entries.
bool Is_Passive_House(HouseClass const * house);
std::string Map_House_Name(HouseClass const * house);
std::string Friendly_House_Label(std::string_view ini_house);

// Placement validation & execution for Buildings, Upgrades, Units, Infantry, Aircraft, and Base nodes.
PlaceCheck Check_Techno_Place(TechnoTypeClass const * type, HouseClass const * house, Cell const & cell, bool base_plan,
	std::vector<ObjectClass const *> const & ignore = {});
bool Place_Techno(TechnoTypeClass const * type, HouseClass const * house, Cell const & cell, std::string & out_msg);

// Placing options (shared across Tabs 0..3 and Features).
int Place_Facing();
bool Step_Place_Facing(int delta = 1);
bool Is_Base_Plan_Mode();
bool Toggle_Base_Plan_Mode();
int Tib_Brush_Size();
bool Set_Tib_Brush_Size(int size);
bool Step_Tib_Brush_Size(int delta);
MapObjects::TiberiumDensity Tib_Density();
bool Step_Tib_Density(int delta = 1);
int Active_Start();
bool Set_Active_Start(int index);

// Bottom-bar options for Feature tools, Techno placing, and multi-selected map objects at Point::START.
bool Active_Tool_Card(CardInfo & out);
std::string Active_Tool_Subtitle();
std::vector<BarOption> Feature_Options();
std::vector<BarOption> Place_Options(TechnoTypeClass const * held_type, bool on_building_tab);
std::vector<BarOption> Selection_Options(std::vector<int> const & seats);
bool Apply_Option(BarAction action, int value, std::vector<int> const & seats, bool using_place_tool, std::string & out_msg);

bool Wants_Key(int key, Tool tool_in_hand, bool at_start, bool on_building_tab);
bool Queue_Key(int key, Tool tool_in_hand, bool at_start, bool on_building_tab);
bool Process_Key(Tool tool_in_hand, bool at_start, std::vector<int> const & seats, std::string & out_msg);

void Update_Hover(Point2D const & pointer, bool on_battlefield, bool can_edit,
	TechnoTypeClass const * held_type, HouseClass const * owner);
void Draw_Preview(Surface & surface, Point2D const & pointer, bool on_battlefield, bool can_edit,
	TechnoTypeClass const * held_type, HouseClass const * owner, int active_tab);
std::string Advice(bool & out_warning, TechnoTypeClass const * held_type, HouseClass const * owner);

// Sync helper: commits map-text object edits, calls MapObjects::Sync_Live, and marks battle synced if safe.
bool Commit_Object_Change(std::string_view label,
	std::function<void(MapText::Document &)> const & edit,
	std::vector<MapObjects::ObjectRef> const * select_after = nullptr);

}
}
