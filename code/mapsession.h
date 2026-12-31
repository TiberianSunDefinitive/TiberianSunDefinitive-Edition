// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "maplogic.h"
#include "mapvalue.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// The map that is open in the editor: its text with all changes, and the names of the running game. From the opening of the battle to its end.
namespace MapSession {

enum class Pick {
	NONE,
	WAYPOINT,		// A click on open ground makes a waypoint or moves the one given, a click on an existing one chooses it.
	CELL,			// One cell.
	CELL_TAGS,		// Every click puts the tag given on a cell or takes it away.
	OBJECT_TAGS,	// Every click hangs a unit or building of the map on the tag given or frees it.
	BUILDING		// One building, for its type.
};

struct Request {
	Pick What = Pick::NONE;
	int Waypoint = -1;						// WAYPOINT: the one to move; -1 to choose or make one.
	std::string Tag;
	std::string Hint;						// "Click a place for Convoy start." Shown in the bar.
};

struct Answer {
	Pick What = Pick::NONE;					// NONE: called off.
	int Waypoint = -1;
	MapLogic::Place At;
	std::string Type;
	bool Made = false;						// WAYPOINT: true when clicking open ground added this waypoint.
};

void Begin();
void End();
int Serial();								// Another one for every map opened.
bool Is_Open();								// False for a generated map, which has no file.

MapLogic::Project & Project();
MapLogic::Map Map();						// For reading.
MapValue::Lists const & Lists();
// All three go through Project and read the lists again where needed.
bool Change(std::string_view what, std::function<void(MapLogic::Map &)> const & change, bool join = false);
bool Change_Text(std::string_view what, std::function<void(MapText::Document &)> const & change);	// For what MapLogic::Map does not know.
bool Undo();
bool Redo();

// The page closes for these, and comes back as it was when the click is made.
void Pick_On_Map(Request const & request);
bool Take_Answer(Answer & answer);			// Once, by the page that asked.
void Look_At(MapLogic::Place at);			// Closes the page and moves the camera there.

// Session state and hooks for the editor bar, saving, restarts and map picking.
std::string const & File_Name();			// Current scenario name the editor works on.
bool Is_Own_File();
bool Is_Unsaved();
bool Is_Ahead_Of_Battle();
bool Is_Ground_Dirty();
void Mark_Ground_Dirty();
void Note_Live_Sync(bool needs_reload);
bool Sync_Live();							// Syncs live frame-0 map objects from Project().Text(); true when no reload is needed.
std::uint64_t Revision();
void On_Battle_Restarted(bool from_project, bool succeeded);
void Note_Saved(std::string const & scenario_name, std::string const & prepared_bytes, bool keep_battle_sync);

bool Has_Pending_Pick();
Request Take_Pending_Pick();
void Finish_Pick(Answer const & answer);
bool Take_Pending_Look_At(MapLogic::Place & at);

}
