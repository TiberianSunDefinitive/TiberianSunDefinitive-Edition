// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "liveplayrules.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class AbstractClass;
class LogicPageClass;
class Point2D;
class Surface;
class TechnoTypeClass;

namespace LivePlay {

// The map editor. A battle opened from its page (shellsetup.h) is held before its first tick and can be changed there.
// Play lets it run live, and it can be held again, changed and sent back at any time.
bool Available(bool observing);
void Request();
bool Pending();
void Begin();
void End();
void Note_Scenario_Start(char const * filename);

// The map as its file has it, nothing laid over it, kept since the battle was opened or since Set_Map_Text. Null for a generated map, which has no text.
std::string const * Map_Text();
// Starts the battle afresh from this text and stays held at its beginning. The camera, the chosen side, and the tool palette stay.
// Asked while a page is open; the work is done by the next Hold_Tick, never in the middle of a picture or a tick. Map_Text() is the new text at once.
void Set_Map_Text(std::string bytes);
bool Is_Restart_Due();
// What the last restart left undone, for one plain line on screen. Empty when all went well.
std::string Restart_Note();

// The two moments a battle can go back to, held in memory only (saveload.cpp).
bool Save_Bookmark(Point point);
bool Load_Bookmark(Point point);
void Discard_Bookmarks();

bool Active();
bool Editing();
bool Over_Panel(Point2D const & screen);
Box Panel_Bounds();

// While time is held the game takes its ordinary input. A tool in hand has the left button on the battlefield.
bool Using_Tool();
void Drop_Tool();
TechnoTypeClass const * Held_Unit_Type();
std::vector<BarOption> Editor_Bar_Options();
bool Run_Editor_Bar_Option(BarAction action, int value);
bool Take_Click(int key);
bool Take_Key(int key);

// Sidebar item search keyboard capture (reuses FormTextClass).
bool Search_Focused();
void Search_Char(wchar_t ch);
bool Search_Key(int key);
void Release_Search_Focus();

// Editor bottom-bar queries (implemented in hud.cpp, used by hidden checks).
bool Editor_Bar_Shown();
Box Editor_Bar_Bounds();
Box Editor_Bar_Option_Bounds(BarAction action, int value = 0);
int Editor_Bar_Battle_Count();

bool Hold_Tick();
void Check_Outcome();

// True from the start of a return until its first picture is drawn. What is on the screen stays there for so long.
bool Is_Between_Pictures();
void Draw(Surface & surface);

// True while a unit leaves the map in a way that Undo can take back. Those who fight, follow or lead it keep it in mind.
bool Is_Returnable();
bool Keeps_In_Mind(AbstractClass const & other);

// Called by Ingame_Menu_Dialog when the scripting page or Save As box closes, and by the exit prompt's Save choice.
void Scripting_Closed();
void Save_As_Dialog();
bool Save_From_Dialog();

// Test only: the driver of HoloShotSet=liveplay (liveplayshot.cpp), and a hidden-run helper for the scripting page.
bool Shot_Complete();
int Shot_Failures();
bool Shot_Scripting(std::function<void(LogicPageClass &, std::function<bool(char const *)> const &)> const & drive);

}
