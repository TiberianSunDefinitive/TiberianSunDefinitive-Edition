// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "liveplayrules.h"

#include <cstdint>
#include <string>
#include <vector>

class Cell;
class Point2D;
class Surface;

namespace MapLand {
class Land;
}

namespace LandPlan {
struct Plan;
struct Standing;
}

namespace LivePlay {
namespace Ground {

enum class CardKind {
	NONE,
	TILE_GROUND,
	TILE_SET,
	HEIGHT,
	CLIFF,
	SHORE,
	ROAD,
	RAMP,
	BRIDGE,
	TUNNEL_MOUTH,
	TUNNEL_CONNECT,
	COPY_AREA,
	PASTE_AREA,
	MAP_SIZE
};

struct CardInfo {
	CardKind Kind = CardKind::NONE;
	int ChoiceId = -1;
	std::string Name;
	int Tile = -1;
	int Overlay = -1;
	bool Drives = true;
	bool Enabled = true;
	bool Active = false;
	int PieceCount = 1;
};

enum class Outcome { NONE, OK, REFUSED, OPEN_MAP_SIZE, RESTART_NEEDED };

void Reset_Session();
void On_Restarted();
void Clear_Tool();
bool Tool_Active();

int Kind_Count();
char const * Kind_Label(int index);
char const * Kind_Title(int index);
int Active_Kind();
void Select_Kind(int index);

void Fit(int places);
int Page();
int Pages();
void Turn_Page(int delta);
bool Card_At(int place, bool can_edit, CardInfo & out, bool full_name = false);
bool Card_Tip(int place, bool can_edit, char const * blocked_reason, std::string & title, std::string & body);
void Cards_For_Kind(int kind, std::vector<CardInfo> & out);
std::string Card_Internal_Id(CardInfo const & card);
std::string Card_Short_Name(std::string const & full_name);
bool Card_Is_Active(CardInfo const & card);
bool Card_Is_Enabled(CardInfo const & card, bool can_edit);
bool Card_Tip_For(CardInfo const & card, bool can_edit, char const * blocked_reason, std::string & title, std::string & body);
Outcome Pick_Card(int kind, CardInfo const & card, std::string & out_msg);

bool Is_Copy_Active();
bool Is_Remove_Active();
bool Has_Clipboard();

// Renders the card picture from the game's own tile or overlay art into width x height ARGB32 pixels.
bool Render_Card_Art(CardInfo const & card, int width, int height, std::vector<std::uint32_t> & out_argb);

Outcome Click_Card(int place, std::string & out_msg);
Outcome Start_Copy(std::string & out_msg);
Outcome Start_Paste(std::string & out_msg);
Outcome Start_Remove(std::string & out_msg);
Outcome Undo(std::string & out_msg);
Outcome Redo(std::string & out_msg);

Outcome Click_Map(Cell const & cell, std::string & out_msg);
bool Supports_Drag();
bool Is_Dragging();
Outcome Begin_Drag(Cell const & cell, std::string & out_msg);
Outcome Drag_Move(Cell const & cell, std::string & out_msg);
Outcome End_Drag(std::string & out_msg);
void Cancel_Drag();
bool Wants_Key(int key);
bool Queue_Key(int key);
Outcome Process_Key(std::string & out_msg);

void Update_Hover(Point2D const & pointer, bool on_battlefield, bool can_edit);
void Draw_Preview(Surface & surface);
std::string Advice(bool & out_warning);

// Active tool info & option getters/mutators (shared by hotkeys and bottom-bar buttons).
bool Active_Tool_Card(CardInfo & out);
std::string Active_Tool_Subtitle();
std::vector<BarOption> Tool_Options();
bool Apply_Option(BarAction action, int value);
int Brush_Size();
bool Set_Brush_Size(int size);
bool Step_Brush_Size(int delta);
bool Is_Tile_Fill();
bool Toggle_Tile_Fill();
int Tile_Piece_Index();
int Tile_Piece_Count();
bool Step_Tile_Piece(int delta = 1);
bool Is_Flip_Side();
bool Toggle_Flip_Side();
bool Is_Fill_Inside();
bool Toggle_Fill_Inside();
int Edge_Variant();
bool Step_Edge_Variant(int delta = 1);
int Ramp_Form();
bool Step_Ramp_Form(int delta = 1);
bool Has_Bridge_Huts();
bool Toggle_Bridge_Huts();
bool Is_Tunnel_One_Way();
bool Toggle_Tunnel_One_Way();
int Paste_Height_Offset();
bool Step_Paste_Height(int delta);

// Shared helpers for object/feature overlay edits and unified undo/redo.
MapLand::Land const * Current_Land();
std::vector<LandPlan::Standing> const & Current_Standing();
bool Commit_Overlay_Plan(std::string_view label, LandPlan::Plan const & plan, std::string & out_msg);
bool Sync_Land_After_Change(MapLand::Land const & prev, bool & out_ground_changed, bool & out_size_changed);
void Set_Test_Pointer(Point2D const * screen);
bool Has_Test_Pointer();
Point2D Test_Pointer_Or(Point2D const & fallback);

}
}
