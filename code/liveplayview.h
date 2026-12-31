// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "liveplayrules.h"

#include <cstdint>
#include <string>
#include <vector>

class Point2D;
class Surface;
class TechnoTypeClass;

namespace LivePlay {
namespace Ground {struct CardInfo;}
namespace Objects {struct CardInfo;}
}

// The map editor's two places on the screen: a bar over the battlefield (liveplaypanel.cpp), and the game's own sidebar,
// which shows the editor's tools and units instead of the build lists while time is held (hud.cpp).
namespace LivePlay {

// Both only note what the player wants. It is carried out between two passes (liveplay.cpp).
bool Can(Action id);
void Want(Hit hit);
void Click_Button(Hit hit);		// The same for a click on a button, with its sound. A double click counts once.

// What the thing under the pointer is and does, or why it cannot be used now.
struct Help {
	std::string Title;
	std::string Key;
	std::string Body;
};
Help Explain(Action id);

bool Palette_Shown();
Tool Tool_In_Hand();
int Palette_Tab();										// 0 structures, 1 defences, 2 infantry, 3 vehicles & aircraft, 4 ground, 5 features.
std::vector<int> const & Palette_Sides();				// The houses still in the battle.
int Palette_Side();										// The one the units are placed for, -1 for none.
void Palette_Fit(int places);							// How many cards there is room for.
int Palette_Page();
int Palette_Pages();
TechnoTypeClass const * Palette_Type(int place);		// The unit on a card of the page shown, null for an empty place.
bool Palette_In_Hand(TechnoTypeClass const * type);
bool Palette_Is_Building_Context();						// True on building tabs or while holding a building (e.g. picked from search).
bool Can_Edit_Map_Text();								// True while held at the starting setup on a map with a file.
char const * Map_Edit_Blocked_Reason();

// List view toggle (remembered in MAPEDIT.INI) and grouped list separator query.
bool Palette_List_View();
void Set_Palette_List_View(bool on);
bool Palette_List_Group_Break(int place);

// Every listed techno entry on tabs 0..3 (used to detect look-alikes that share name and picture).
std::vector<TechnoTypeClass const *> Tab_Techno_Entries(int tab);

// Sidebar search state, text editing, pagination and cross-tab result queries.
bool Search_Focused();
void Focus_Search(bool select_all = false);
void Release_Search_Focus();
bool Search_Active();
std::string const & Search_Text();
void Clear_Search(bool keep_focus = false);
void Search_Click_Caret(size_t byte_pos, bool extend_selection, bool double_click);
size_t Search_Caret_Pos();
size_t Search_Selection_Start();
size_t Search_Selection_End();
bool Search_Has_Selection();
std::uint64_t Search_Revision();
void Search_Layout_Fit(float avail_h);
std::vector<SearchHeadingSlot> const & Search_Page_Headings();
std::vector<SearchItemSlot> const & Search_Page_Items();
int Search_Result_Count();
int Search_Item_Tab(int item_index);
TechnoTypeClass const * Search_Item_Techno(int item_index);
bool Search_Item_Ground(int item_index, bool can_edit, Ground::CardInfo & out, bool full_name = false);
bool Search_Item_Feature(int item_index, bool can_edit, Objects::CardInfo & out);
bool Search_Item_Tip(int item_index, char const * blocked_reason, std::string & title, std::string & stats, std::string & body);


// What the bar shows.
struct View {
	Mode State = Mode::OFF;
	std::string Moment;			// Where on the timeline the battle is.
	std::string Line;			// What the player should know, empty for nothing.
	bool Warning = false;		// The line says why something did not work.
	Action Hover = Action::NONE;
	unsigned Enabled = 0;		// One bit for each action.
	bool Keys = false;

	bool operator==(View const &) const = default;
};

Action Bar_Pick(Point2D const & at);
Box Bar_Bounds(bool line);					// On the screen, with or without the line below.
Box Bar_Bounds(Action id);
void Draw_Bar(Surface & surface, View const & view);
void Release_Bar();

}
