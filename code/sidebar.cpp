/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /counterstrike/SIDEBAR.CPP 2     3/17/97 1:05a Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SIDEBAR.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : October 20, 1994                                             *
 *                                                                                             *
 *                  Last Update : October 9, 1996 [JLB]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   SidebarClass::AI -- Handles player clicking on sidebar area.                              *
 *   SidebarClass::Abandon_Production -- Stops production of the object specified.             *
 *   SidebarClass::Activate -- Controls the sidebar activation.                                *
 *   SidebarClass::Activate_Demolish -- Controls the demolish button on the sidebar.           *
 *   SidebarClass::Activate_Repair -- Controls the repair button on the sidebar.               *
 *   SidebarClass::Activate_Upgrade -- Controls the upgrade button on the sidebar.             *
 *   SidebarClass::Add -- Adds a game object to the sidebar list.                              *
 *   SidebarClass::Draw_It -- Renders the sidebar display.                                     *
 *   SidebarClass::Factory_Link -- Links a factory to a sidebar strip.                         *
 *   SidebarClass::Init_Clear -- Sets sidebar to a known (and deactivated) state               *
 *   SidebarClass::Init_IO -- Adds buttons to the button list                                  *
 *   SidebarClass::Init_Theater -- Performs theater-specific initialization                    *
 *   SidebarClass::One_Time -- Handles the one time game initializations.                      *
 *   SidebarClass::One_Time -- Handles the one time game initializations.                      *
 *   SidebarClass::Recalc -- Examines the sidebar data and updates it as necessary.            *
 *   SidebarClass::Refresh_Cells -- Intercepts the refresh, looking for sidebar controls.      *
 *   SidebarClass::SBGadgetClass::Action -- Special function that controls the mouse over the s*
 *   SidebarClass::Scroll -- Handles scrolling the sidebar object strip.                       *
 *   SidebarClass::Set_Current -- Sets a specified object that controls the sidebar display.   *
 *   SidebarClass::SidebarClass -- Default constructor for the sidebar.                        *
 *   SidebarClass::SidebarClass -- This is the no initialization constructor for the sidebar.  *
 *   SidebarClass::StripClass::AI -- Input and AI processing for the side strip.               *
 *   SidebarClass::StripClass::Abandon_Produ -- Abandons production associated with sidebar.   *
 *   SidebarClass::StripClass::Activate -- Adds the strip buttons to the input system.         *
 *   SidebarClass::StripClass::Add -- Add an object to the side strip.                         *
 *   SidebarClass::StripClass::Deactivate -- Removes the side strip buttons from the input syst*
 *   SidebarClass::StripClass::Draw_It -- Render the sidebar display.                          *
 *   SidebarClass::StripClass::Factory_Link -- Links a factory to a sidebar button.            *
 *   SidebarClass::StripClass::Flag_To_Redra -- Flags the sidebar strip to be redrawn.         *
 *   SidebarClass::StripClass::Get_Special_Cameo -- Fetches the special event cameo shape.     *
 *   SidebarClass::StripClass::Init_Clear -- Sets sidebar to a known (and deactivated) state   *
 *   SidebarClass::StripClass::Init_IO -- Adds buttons to the button list                      *
 *   SidebarClass::StripClass::Init_Theater -- Performs theater-specific initialization        *
 *   SidebarClass::StripClass::One_Time -- Performs one time actions necessary for the side str*
 *   SidebarClass::StripClass::Recalc -- Revalidates the current sidebar list of objects.      *
 *   SidebarClass::StripClass::Scroll -- Causes the side strip to scroll.                      *
 *   SidebarClass::StripClass::SelectClass:: -- Action function when buildable cameo is selecte*
 *   SidebarClass::StripClass::SelectClass:: -- Assigns special values to a buildable select bu*
 *   SidebarClass::StripClass::SelectClass::SelectClass -- Default constructor.                *
 *   SidebarClass::StripClass::StripClass -- Default constructor for the side strip class.     *
 *   SidebarClass::Which_Column -- Determines which column a given type should appear.         *
 *   SidebarClass::Zoom_Mode_Control -- Handles the zoom mode toggle operation.                *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "sidebar.h"

#include "_bench.h"
#include "_convert.h"
#include "_map.h"
#include "observerzoom.h"
#include "fpscamera.h"
#include "_mixfile.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tooltip.h"
#include "bench.h"
#include "building.h"
#include "buildplan.h"
#include "cctooltip.h"
#include "conquer.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "dialog.h"
#include "draw.h"
#include "dsurface.h"
#include "event.h"
#include "factory.h"
#include "font.h"
#include "globals.h"
#include "goptions.h"
#include "house.h"
#include "foundrylogic.h"
#include "houstype.h"
#include "hud.h"
#include "hudcardname.h"
#include "side.hh"
#include "sidebarorder.h"
#include "incdec.h"
#include "_keyboar.h"
#include "keyboard.h"
#include "language/language.h"
#include "liveplayview.h"
#include "map.h"
#include "mixfile.h"
#include "movie.h"
#include "prodbatch.h"
#include "queue.h"
#include "rect.h"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "scheme.h"
#include "streamsched.h"
#include "session.h"
#include "shapeset.h"
#include "super.h"
#include "suprtype.h"
#include "surface.h"
#include "veteranlogic.h"
#include "voc.h"
#include "vox.h"

#include "bench.hh"
#include "pip.hh"
#include "color.hh"

#include <algorithm>
#include <string>
#include <set>
#include <unordered_map>

// Client-local record of every item ever unlocked this match, so EVA announces each new option once.
static std::set<unsigned> SeenUnlocked;

ShapeSet const * SidebarClass::SidebarShape = NULL;
ShapeSet const * SidebarClass::SidebarMiddleShape = NULL;
ShapeSet const * SidebarClass::SidebarBottomShape = NULL;
ShapeSet const * SidebarClass::SidebarAddonShape = NULL;

/***************************************************************************
**	This points to the main sidebar shapes. These include the upgrade and
**	repair buttons.
*/
//TheaterType SidebarClass::StripClass::LastTheater = THEATER_NONE;

enum ButtonNumberType {
	BUTTON_RADAR = 100,
	BUTTON_REPAIR,
	BUTTON_POWER,
	BUTTON_SELL,
	BUTTON_UPGRADE,
	BUTTON_WAYPOINT
};

/*
**	Sidebar buttons
*/
SidebarClass::SBGadgetClass SidebarClass::Background;
ShapeButtonClass SidebarClass::Repair;
ShapeButtonClass SidebarClass::Power;
ShapeButtonClass SidebarClass::Upgrade;
ShapeButtonClass SidebarClass::Waypoint;
ShapeButtonClass SidebarClass::StripClass::UpButton[COLUMNS];
ShapeButtonClass SidebarClass::StripClass::DownButton[COLUMNS];
SidebarClass::StripClass::SelectClass
SidebarClass::StripClass::SelectButton[GRID_COLUMNS][MAX_SLOTS];

bool SidebarClass::IsToBlitSidebar = false;

/*
**	Shape data pointers
*/
ShapeSet * SidebarClass::StripClass::LogoShapes = NULL;
ShapeSet const * SidebarClass::StripClass::ClockShapes;
ShapeSet const * SidebarClass::StripClass::RechargeClockShapes;
ShapeSet const * SidebarClass::StripClass::DarkenShapes;

void Print_Cameo_Text(char const * string, Point2D const & point, Rect const & cliprect, int maxlinelen);


/// <summary>
/// Default constructor for the sidebar background gadget.
/// This gadget exists to cover the sidebar so that the mouse reverts to its normal shape
/// whenever it strays over there. The sidebar gives the gadget its real position and size
/// when it lays itself out.
/// </summary>
SidebarClass::SBGadgetClass::SBGadgetClass(void) :
	GadgetClass(0, 0, 1, 1, LEFTUP)
{
}


/***********************************************************************************************
 * SidebarClass::SidebarClass -- Default constructor for the sidebar.                          *
 *                                                                                             *
 *    Constructor for the sidebar handler. It basically sets up the sidebar to the empty       *
 *    condition.                                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
SidebarClass::SidebarClass(void) :
	BASECLASS(),
	IsCameoText(false),
	IsSidebarActive(false),
	IsToRedrawCredits(false),
	IsToRedraw(true),
	IsRepairActive(false),
	IsUpgradeActive(false),
	IsDemolishActive(false),
	ActiveTab(TAB_STRUCTURES)
{
	/*
	**	Set up the coordinates for the sidebar strips. These coordinates are for
	**	the upper left corner.
	*/
	new (&Column[0]) StripClass(InitClass());
	new (&Column[1]) StripClass(InitClass());

	Column[0].X = COLUMN_ONE_X;
	Column[0].Y = COLUMN_ONE_Y;
	Column[0].ObjectRect = Rect(Column[0].X, Column[0].Y, StripClass::OBJECT_WIDTH, StripClass::OBJECT_HEIGHT * Max_Visible());
	Column[1].X = COLUMN_TWO_X;
	Column[1].Y = COLUMN_TWO_Y;
	Column[1].ObjectRect = Rect(Column[1].X, Column[1].Y, StripClass::OBJECT_WIDTH, StripClass::OBJECT_HEIGHT * Max_Visible());
}


/// <summary>
/// Turns the cameo cost text on or off.
/// This routine is called when the player changes the option. With the text enabled, every
/// build cameo is captioned with its cost, so the sidebar is flagged to redraw itself.
/// </summary>
/// <param name="on">Should the cameo text be displayed?</param>
void SidebarClass::Toggle_Cameo_Text(bool on)
{
	if (on != IsCameoText) {
		IsCameoText = on;
		Hud_Cameo_Text_Changed();
		IsToRedraw = true;
		Flag_To_Redraw();
	}
}


/***********************************************************************************************
 * SidebarClass::One_Time -- Handles the one time game initializations.                        *
 *                                                                                             *
 *    This routine is used to load the graphic data that is needed by the sidebar display. It  *
 *    should only be called ONCE.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once when the game first starts.                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/28/94   JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::One_Time(void)
{
	BASECLASS::One_Time();

	Column[0].One_Time(0);
	Column[1].One_Time(1);

	StripClass::RechargeClockShapes = (ShapeSet const *)MFCD::Retrieve("RCLOCK2.SHP");
	StripClass::ClockShapes = (ShapeSet const *)MFCD::Retrieve("GCLOCK2.SHP");
}


/***********************************************************************************************
 * SidebarClass::Init_Clear -- Sets sidebar to a known (and deactivated) state                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::Init_Clear(void)
{

	BASECLASS::Init_Clear();

	SeenUnlocked.clear();
	ActiveTab = TAB_STRUCTURES;
	for (int t = 0; t < TAB_COUNT; t++) {
		TabFlashFrame[t] = 0;
	}
	TabItemCount = 0;
	TabOrdinaryCount = 0;
	IsTabListDirty = true;
	LastTabState = -1;
	IsTabsToRedraw = true;
	IsToRedraw = true;
	IsRepairActive = false;
	IsUpgradeActive = false;
	IsDemolishActive = false;

	Column[0].Init_Clear();
	Column[1].Init_Clear();
	Hud_Invalidate();

	Activate(false);
}


/***********************************************************************************************
 * SidebarClass::Init_IO -- Adds buttons to the button list                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::Init_IO(void)
{
	BASECLASS::Init_IO();

	SidebarRect.X = Tactical_Screen_Rect().X + Tactical_Screen_Rect().Width;
	SidebarRect.Y = SIDE_Y;
	SidebarRect.Width = 641 - SidebarRect.X;
	SidebarRect.Height = (Tactical_Screen_Rect().Y - SidebarRect.Y) + Tactical_Screen_Rect().Height;

	/*
	**	Add the sidebar's buttons only if we're not in editor mode.
	*/
	if (!Debug_Map) {
		int xoff = -480;
		int yoff = 3;

		Repair.IsSticky = true;
		Repair.ID = BUTTON_REPAIR;
		Repair.X = SidebarRect.X;
		Repair.Y = SidebarRect.Y;
		Repair.DrawOffsetX = xoff;
		Repair.DrawOffsetY = yoff;
		Repair.DrawOnSidebar = true;
		Repair.ShapeDrawer = SidebarDrawer;
		Repair.IsPressed = false;
		Repair.IsToggleType = true;
		Repair.ReflectButtonState = true;

		Upgrade.IsSticky = true;
		Upgrade.ID = BUTTON_UPGRADE;
		Upgrade.X = Repair.X + BUTTON_SPACING;
		Upgrade.Y = Repair.Y;
		Upgrade.DrawOffsetX = xoff;
		Upgrade.DrawOffsetY = yoff;
		Upgrade.DrawOnSidebar = true;
		Upgrade.ShapeDrawer = SidebarDrawer;
		Upgrade.IsPressed = false;
		Upgrade.IsToggleType = true;
		Upgrade.ReflectButtonState = true;

		Power.IsSticky = true;
		Power.ID = BUTTON_POWER;
		Power.X = Upgrade.X + BUTTON_SPACING;
		Power.Y = Upgrade.Y;
		Power.DrawOffsetX = xoff;
		Power.DrawOffsetY = yoff;
		Power.DrawOnSidebar = true;
		Power.ShapeDrawer = SidebarDrawer;
		Power.IsPressed = false;
		Power.IsToggleType = true;
		Power.ReflectButtonState = true;

		Waypoint.IsSticky = true;
		Waypoint.ID = BUTTON_WAYPOINT;
		Waypoint.X = Power.X + BUTTON_SPACING;
		Waypoint.Y = Power.Y;
		Waypoint.DrawOffsetX = xoff;
		Waypoint.DrawOffsetY = yoff;
		Waypoint.DrawOnSidebar = true;
		Waypoint.ShapeDrawer = SidebarDrawer;
		Waypoint.IsPressed = false;
		Waypoint.IsToggleType = true;
		Waypoint.ReflectButtonState = true;

		Waypoint.Enable();

		Column[0].Init_IO(0);
		Column[1].Init_IO(1);

		Reposition_Sidebar();

		/*
		**	If a game was loaded & the sidebar was enabled, pop it up now
		*/
		if (IsSidebarActive) {
			IsSidebarActive = false;
			Activate(1);
//			Background.Zap();
//			Add_A_Button(Background);
		}
	}
}


/// <summary>
/// Loads the sidebar artwork that belongs to the player's house.
/// This routine is called whenever the house the player controls is established. It builds
/// the sidebar's own drawing translation table from the sidebar palette and then fetches
/// the frame, mode button and scroll arrow shapes that are drawn through it.
/// </summary>
void SidebarClass::Init_For_House(void)
{
	int i;

	BASECLASS::Init_For_House();

	PaletteClass pal;

	memmove(&pal, MFCD::Retrieve("SIDEBAR.PAL"), sizeof(pal));

	for (i = 0; i < PaletteClass::COLOR_COUNT; i++) {
		pal[i] = RGBClass(pal[i].Get_Red() * 4, pal[i].Get_Green() * 4, pal[i].Get_Blue() * 4);
	}

	if (SidebarDrawer != NULL) {
		delete SidebarDrawer;
		SidebarDrawer = NULL;
	}

	SidebarDrawer = new ConvertClass(pal, pal, *VisibleSurface, 1, false);
	Hud_Invalidate();		// The player's side, and so the HUD's colours and cameos, may have changed.

	Upgrade.Set_Shape((ShapeSet *)MFCD::Retrieve("SELL.SHP"));
	Upgrade.ShapeDrawer = SidebarDrawer;
	Power.Set_Shape((ShapeSet *)MFCD::Retrieve("POWER.SHP"));
	Power.ShapeDrawer = SidebarDrawer;
	Waypoint.Set_Shape((ShapeSet *)MFCD::Retrieve("WAYP.SHP"));
	Waypoint.ShapeDrawer = SidebarDrawer;
	Repair.Set_Shape((ShapeSet *)MFCD::Retrieve("REPAIR.SHP"));
	Repair.ShapeDrawer = SidebarDrawer;

	SidebarShape = (ShapeSet *)MFCD::Retrieve("SIDE1.SHP");
	SidebarMiddleShape = (ShapeSet *)MFCD::Retrieve("SIDE2.SHP");
	SidebarBottomShape = (ShapeSet *)MFCD::Retrieve("SIDE3.SHP");
	SidebarAddonShape = (ShapeSet *)MFCD::Retrieve("ADDON.SHP");

	for (i = 0; i < COLUMNS; i++) {
		StripClass::UpButton[i].Set_Shape((ShapeSet *)MFCD::Retrieve("R-UP.SHP"));
		StripClass::UpButton[i].ShapeDrawer = SidebarDrawer;
		StripClass::DownButton[i].Set_Shape((ShapeSet *)MFCD::Retrieve("R-DN.SHP"));
		StripClass::DownButton[i].ShapeDrawer = SidebarDrawer;
	}
}


/***********************************************************************************************
 * SidebarClass::Reload_Sidebar -- Loads appropriate sidebar shapes depending on house         *
 *                                                                                             *
 * INPUT:  none                                                                                *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   9/18/1996 BWG : Created.                                                                  *
 *=============================================================================================*/
void SidebarClass::Reload_Sidebar(void)
{
	Column[0].X = COLUMN_ONE_X;
	Column[0].Y = COLUMN_ONE_Y;
	Column[0].ObjectRect = Rect(Column[0].X, Column[0].Y, StripClass::OBJECT_WIDTH, (StripClass::OBJECT_HEIGHT) * Max_Visible());

	Column[1].X = COLUMN_TWO_X;
	Column[1].Y = COLUMN_ONE_Y;
	Column[1].ObjectRect = Rect(Column[1].X, Column[1].Y, StripClass::OBJECT_WIDTH, (StripClass::OBJECT_HEIGHT) * Max_Visible());
}


/***********************************************************************************************
 * SidebarClass::Set_Active_Tab -- Switches active sidebar tab and flags redraw                *
 *                                                                                             *
 * INPUT:   tab -- The tab index (0=BLD, 1=DEF, 2=INF, 3=VEH)                                   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *=============================================================================================*/
void SidebarClass::Set_Active_Tab(int tab)
{
	if (tab < 0 || tab >= TAB_COUNT) {
		return;
	}
	TabFlashFrame[tab] = 0;
	if (tab != ActiveTab) {
		ActiveTab = tab;
		IsTabListDirty = true;
		for (int c = 0; c < COLUMNS; c++) {
			Column[c].TopIndex = 0;
			Column[c].Scroller = 0;
			Column[c].Slid = 0;
			Column[c].IsScrolling = false;
		}
		Refresh_Tab_List();
	}
	Column[0].IsToRedraw = true;
	Column[1].IsToRedraw = true;
	IsTabsToRedraw = true;
	IsToRedraw = true;
	Flag_To_Redraw();
}


/// <summary>
/// Puts a gadget at the head of the button list, ahead of the tactical map's own button, so
/// that it is offered each click first. The v2 HUD's clickable readouts use this so that a
/// click on one never reaches the map beneath it.
/// </summary>
void SidebarClass::Add_First_Button(GadgetClass & gadget)
{
	if (Buttons == &gadget) {
		Remove_A_Button(gadget);
	} else {
		gadget.Remove();
	}
	if (Buttons != NULL) {
		Buttons = (GadgetClass *)&gadget.Add_Head(*Buttons);
	} else {
		Buttons = &gadget;
	}
}


/// <summary>
/// Makes a tab flash for a while so the player notices that something new is waiting on it.
/// The active tab never flashes, and the player is never switched away from the tab in use.
/// </summary>
void SidebarClass::Flash_Tab(int tab)
{
	if (tab < 0 || tab >= TAB_COUNT || tab == ActiveTab) {
		return;
	}
	TabFlashFrame[tab] = Frame + TAB_FLASH_FRAMES;
	IsTabsToRedraw = true;
	Flag_To_Redraw();
}


/// <summary>
/// Rebuilds the active tab's combined item list if either strip's contents or the active tab
/// changed since it was last built, then keeps the strips scrolled within it.
/// Ordinary items are listed in role order (sidebarorder.h); specials follow them. An other-side
/// type whose own-side counterpart is also listed is left out unless it is in production or
/// Sidebar_Counterpart_May_Hide keeps it (factories, prerequisites, Unholy Alliance).
/// </summary>
void SidebarClass::Refresh_Tab_List(void)
{
	auto listed = [this](char const * name) {
		for (int c = 0; c < COLUMNS; c++) {
			for (int i = 0; i < Column[c].BuildableCount; i++) {
				StripClass::BuildType const & build = Column[c].Buildables[i];
				TechnoTypeClass const * tech = (build.BuildableType != RTTI_SPECIAL) ? Fetch_Techno_Type(build.BuildableType, build.BuildableID) : NULL;
				if (tech != NULL && _stricmp(tech->Name(), name) == 0) return(true);
			}
		}
		return(false);
	};
	auto duplicate = [&listed](StripClass::BuildType const & build) {
		if (build.BuildableType == RTTI_SPECIAL || PlayerPtr == NULL) return(false);
		TechnoTypeClass const * tech = Fetch_Techno_Type(build.BuildableType, build.BuildableID);
		char const * own = Sidebar_Own_Counterpart(tech, PlayerPtr);
		return(own != nullptr && listed(own) && Sidebar_Counterpart_May_Hide(tech) && PlayerPtr->Factory_Producing_This(tech) == NULL);
	};

	// The hidden set changes with production, not only with the strips.
	unsigned signature = 2166136261u;
	for (int c = 0; c < COLUMNS; c++) {
		for (int i = 0; i < Column[c].BuildableCount; i++) {
			StripClass::BuildType const & build = Column[c].Buildables[i];
			unsigned const item = (unsigned(build.BuildableType) << 20) ^ (unsigned(build.BuildableID) << 1) ^ (duplicate(build) ? 1u : 0u);
			signature = (signature ^ item) * 16777619u;
		}
	}
	if (!IsTabListDirty && TabListTab == ActiveTab && TabListSignature == signature && TabListCounts[0] == Column[0].BuildableCount && TabListCounts[1] == Column[1].BuildableCount) {
		return;
	}
	IsTabListDirty = false;
	TabListTab = ActiveTab;
	TabListSignature = signature;
	TabItemCount = 0;

	/*
	**	Two passes so superweapon/special cameos (which live on the BLD tab) are appended
	**	after every ordinary item.
	*/
	for (int c = 0; c < COLUMNS; c++) {
		TabListCounts[c] = Column[c].BuildableCount;
	}
	for (int pass = 0; pass < 2; pass++) {
		for (int c = 0; c < COLUMNS; c++) {
			StripClass const & strip = Column[c];
			for (int i = 0; i < strip.BuildableCount; i++) {
				bool special = (strip.Buildables[i].BuildableType == RTTI_SPECIAL);
				if (special != (pass == 1)) continue;
				if (Tab_For_Type(strip.Buildables[i].BuildableType, strip.Buildables[i].BuildableID) == ActiveTab && !duplicate(strip.Buildables[i])) {
					TabItemColumn[TabItemCount] = short(c);
					TabItemIndex[TabItemCount] = short(i);
					TabItemCount++;
				}
			}
		}
		if (pass == 0 && TabItemCount > 1) {
			// Display order only: the strips' Buildables, which save games store, keep their order.
			struct SortItemStruct { BuildOrder::Key Key; short Column; short Index; };
			static SortItemStruct _items[COLUMNS * StripClass::MAX_BUILDABLES];
			for (int k = 0; k < TabItemCount; k++) {
				StripClass::BuildType const & build = Column[TabItemColumn[k]].Buildables[TabItemIndex[k]];
				_items[k] = {Sidebar_Order_Key(Fetch_Techno_Type(build.BuildableType, build.BuildableID)), TabItemColumn[k], TabItemIndex[k]};
			}
			std::stable_sort(_items, _items + TabItemCount, [](SortItemStruct const & a, SortItemStruct const & b) {
				return(BuildOrder::Less(a.Key, b.Key));
			});
			for (int k = 0; k < TabItemCount; k++) {
				TabItemColumn[k] = _items[k].Column;
				TabItemIndex[k] = _items[k].Index;
			}
		}
		if (pass == 0) {
			TabOrdinaryCount = TabItemCount;
		} else {
			int const super_count = TabItemCount - TabOrdinaryCount;
			bool const sort_by_recharge = (Rule != NULL && Rule->IsSortSuperWeaponsByRecharge);
			bool has_any_explicit = false;
			if (super_count > 1 && !sort_by_recharge) {
				for (int k = TabOrdinaryCount; k < TabItemCount; k++) {
					StripClass::BuildType const & build = Column[TabItemColumn[k]].Buildables[TabItemIndex[k]];
					if ((unsigned)build.BuildableID < (unsigned)SuperWeaponTypes.Count() && SuperWeaponTypes[build.BuildableID]->HasCameoSortOrder) {
						has_any_explicit = true;
						break;
					}
				}
			}
			if (super_count > 1 && (sort_by_recharge || has_any_explicit)) {
				struct SuperSortItemStruct { BuildOrder::SuperKey Key; short Column; short Index; };
				static SuperSortItemStruct _super_items[COLUMNS * StripClass::MAX_BUILDABLES];
				for (int k = 0; k < super_count; k++) {
					int const pos = TabOrdinaryCount + k;
					StripClass::BuildType const & build = Column[TabItemColumn[pos]].Buildables[TabItemIndex[pos]];
					BuildOrder::SuperKey sk{};
					sk.Index = build.BuildableID;
					if ((unsigned)build.BuildableID < (unsigned)SuperWeaponTypes.Count()) {
						SuperWeaponTypeClass const * sw = SuperWeaponTypes[build.BuildableID];
						sk.HasExplicitSortOrder = sw->HasCameoSortOrder;
						sk.ExplicitSortOrder = sw->CameoSortOrder;
						sk.RechargeTime = sw->RechargeTime;
					}
					_super_items[k] = {sk, TabItemColumn[pos], TabItemIndex[pos]};
				}
				std::stable_sort(_super_items, _super_items + super_count, [sort_by_recharge](SuperSortItemStruct const & a, SuperSortItemStruct const & b) {
					return(BuildOrder::Super_Less(a.Key, b.Key, sort_by_recharge));
				});
				for (int k = 0; k < super_count; k++) {
					int const pos = TabOrdinaryCount + k;
					TabItemColumn[pos] = _super_items[k].Column;
					TabItemIndex[pos] = _super_items[k].Index;
				}
			}
		}
	}

	Column[0].IsToRedraw = true;
	Column[1].IsToRedraw = true;
	IsTabsToRedraw = true;
	IsToRedraw = true;
	Clamp_Tab_Scroll();
}


/// <summary>
/// Keeps both strips' top row within the active tab's list so that neither can scroll past
/// its end, and keeps the two strips on the same row.
/// </summary>
void SidebarClass::Clamp_Tab_Scroll(void)
{
	int maxtop = std::max(0, ((Tab_Paged_Count() + Grid_Columns() - 1) / Grid_Columns()) - Max_Visible());
	int top = std::clamp(Column[0].TopIndex, 0, maxtop);

	for (int c = 0; c < COLUMNS; c++) {
		if (Column[c].TopIndex != top) {
			Column[c].TopIndex = top;
			Column[c].Scroller = 0;
			Column[c].Slid = 0;
			Column[c].IsScrolling = false;
			Column[c].IsToRedraw = true;
			IsToRedraw = true;
		}
	}
}


/// <summary>
/// Reports how many of the active tab's items its rows are counted from. The v2 HUD keeps the
/// specials that end the list off its grid, so there they fill no rows.
/// </summary>
int SidebarClass::Tab_Paged_Count(void) const
{
	return(Hud_Active() ? TabOrdinaryCount : TabItemCount);
}


/// <summary>
/// Reports how many rows the active tab's list fills across the two strips.
/// </summary>
int SidebarClass::Tab_Row_Count(void)
{
	Refresh_Tab_List();
	return((Tab_Paged_Count() + Grid_Columns() - 1) / Grid_Columns());
}


/// <summary>
/// Resolves an item of the active tab's list to the strip and buildable slot that hold it.
/// </summary>
/// <param name="item">The item number, row * Grid_Columns() + column as displayed.</param>
/// <returns>bool; Is there an item at that position?</returns>
bool SidebarClass::Tab_Item(int item, int & column, int & index)
{
	Refresh_Tab_List();
	column = -1;
	index = -1;
	if (item < 0 || item >= TabItemCount) {
		return(false);
	}
	int c = TabItemColumn[item];
	int i = TabItemIndex[item];
	if (c < 0 || c >= COLUMNS || i < 0 || i >= Column[c].BuildableCount) {
		return(false);
	}
	column = c;
	index = i;
	return(true);
}


/// <summary>
/// Fetches the rectangle, in sidebar surface coordinates, of one tab button.
/// </summary>
Rect SidebarClass::Tab_Rect(int tab) const
{
	return(Rect(TAB_X + tab * TAB_WIDTH + 1, SidebarRect.Y + TAB_Y + 1, TAB_WIDTH - 2, TAB_HEIGHT - 2));
}


/// <summary>
/// Works out how each tab should look: bit t is set while tab t is lit by its flash, and bit
/// (t + 8) while tab t holds something ready to place or fire.
/// </summary>
int SidebarClass::Tab_State(void)
{
	int ready[TAB_COUNT] = {};
	int done[TAB_COUNT] = {};

	if (PlayerPtr != NULL) {
		for (int c = 0; c < COLUMNS; c++) {
			StripClass & strip = Column[c];
			for (int i = 0; i < strip.BuildableCount; i++) {
				StripClass::BuildType & build = strip.Buildables[i];
				int tab = Tab_For_Type(build.BuildableType, build.BuildableID);
				if (build.BuildableType == RTTI_SPECIAL) {
					/*
					**	A ready superweapon does not light a tab: the superweapon cards over the
					**	battlefield are what show it.
					*/
					continue;
				} else if (build.Factory != NULL && build.Factory->Has_Completed()) {
					ready[tab]++;
					done[tab]++;
				}
			}
		}
	}

	bool phase = ((Frame / 4) & 1) != 0;
	int state = 0;
	for (int t = 0; t < TAB_COUNT; t++) {
		if (t != ActiveTab && phase && (Frame < TabFlashFrame[t] || done[t] > 0)) {
			state |= (1 << t);
		}
		if (ready[t] > 0) {
			state |= (1 << (t + 8));
		}
	}
	return(state);
}


/// <summary>
/// Renders the row of tab buttons that sits between the mode buttons and the strips.
/// </summary>
void SidebarClass::Draw_Tabs(void)
{
	static char const * const _labels[TAB_COUNT] = {"BLD", "DEF", "INF", "VEH"};

	/*
	**	Tab category icons. The stock Tiberian Sun sidebar art has no category glyphs (its
	**	SHPs are the backdrop pieces, mode buttons and 64x48 cameos, which turn to mush at
	**	this size), so these are drawn as crisp pixel art in the tab's own colours.
	**	'#' body, '+' highlight, 'x' dark detail; a dark outline is added around the shape.
	*/
	enum { ICON_W = 13, ICON_H = 8 };
	static char const * const _bld[ICON_H] = {	// Structure with smokestack, windows and door.
		"        ##   ",
		"        ##   ",
		"+++++++++++++",
		"#############",
		"#xx##xx##xx##",
		"#############",
		"####xxx######",
		"####xxx######",
	};
	static char const * const _def[ICON_H] = {	// Gun turret on a fortified base.
		"    ++++     ",
		"   +#####    ",
		"   ##########",
		"   #####     ",
		"  #########  ",
		"  #x#x#x#x#  ",
		" +++++++++++ ",
		" ########### ",
	};
	static char const * const _inf[ICON_H] = {	// Rifleman.
		"    ++       ",
		"    ##       ",
		"   +###      ",
		"   ##########",
		"   ###       ",
		"   # #       ",
		"   # #       ",
		"  ## ##      ",
	};
	static char const * const _veh[ICON_H] = {	// Tank.
		"             ",
		"    +++      ",
		"   +#####    ",
		"   ##########",
		" +++++++++++ ",
		"#############",
		"#x#x#x#x#x#x#",
		" ########### ",
	};
	static char const * const * const _icons[TAB_COUNT] = {_bld, _def, _inf, _veh};

	/*
	**	Everything here, text included, is placed in whole-surface coordinates. Text and
	**	shapes are positioned relative to their clipping window, so the window must be
	**	the whole surface (origin 0,0) for the labels to land inside the tab rectangles.
	*/
	Rect surfrect = SidebarSurface->Get_Rect();

	bool is_nod = (PlayerPtr != NULL) && (PlayerPtr->ActLike == HOUSE_BAD || (PlayerPtr->Class != NULL && (PlayerPtr->Class->Side == SIDE_NOD || PlayerPtr->Class->House == HOUSE_BAD)));

	auto pix = [](int r, int g, int b) {
		return(int(DSurface::Build_Hicolor_Pixel(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255))));
	};

	int state = Tab_State();
	LastTabState = state;

	/*
	**	Solid dark band behind the whole tab row, exactly as wide as the two strips,
	**	with a light rule along its bottom so the row reads as its own panel.
	*/
	Rect band(TAB_X, SidebarRect.Y + TAB_Y, TAB_WIDTH * TAB_COUNT, TAB_HEIGHT);
	SidebarSurface->Fill_Rect(surfrect, band, pix(10, 10, 12));
	SidebarSurface->Fill_Rect(surfrect, Rect(band.X, band.Y + band.Height - 1, band.Width, 1), pix(70, 72, 78));

	TextPrintType const tpf = TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT);
	FontClass * font = Font_From_TPF(tpf);
	int fonth = (font != NULL) ? font->Get_Height() : 8;

	for (int t = 0; t < TAB_COUNT; t++) {
		Rect r = Tab_Rect(t);
		bool active = (t == ActiveTab);
		bool lit = (state & (1 << t)) != 0;
		bool ready = (state & (1 << (t + 8))) != 0;

		/*
		**	Base colour at the top and bottom of the vertical gradient.
		**	Faction-dependent metallic styling matching the peer buttons directly above.
		*/
		int tr, tg, tb, br, bg, bb;
		int border, hilite, shadow;

		if (is_nod) {
			// Nod: Deep obsidian/charcoal metallic body with burnished gold rim and crimson active accent
			if (active) {
				tr = 48; tg = 24; tb = 26;
				br = 22; bg = 14; bb = 16;
				border = pix(235, 75, 55);
				hilite = pix(255, 120, 90);
				shadow = pix(140, 30, 20);
			} else if (lit) {
				tr = 60; tg = 46; tb = 26;
				br = 30; bg = 22; bb = 12;
				border = pix(255, 220, 100);
				hilite = pix(255, 235, 140);
				shadow = pix(100, 75, 25);
			} else {
				tr = 36; tg = 38; tb = 42;
				br = 18; bg = 20; bb = 22;
				border = pix(185, 145, 50);
				hilite = pix(215, 175, 75);
				shadow = pix(85, 62, 20);
			}
		} else {
			// GDI: Brushed titanium/steel metallic body with steel rim and warm gold active border
			if (active) {
				tr = 55; tg = 80; tb = 105;
				br = 28; bg = 45; bb = 62;
				border = pix(230, 205, 90);
				hilite = pix(255, 235, 130);
				shadow = pix(120, 100, 35);
			} else if (lit) {
				tr = 96; tg = 118; tb = 138;
				br = 56; bg = 72; bb = 86;
				border = pix(255, 255, 255);
				hilite = pix(210, 230, 250);
				shadow = pix(45, 60, 75);
			} else {
				tr = 78; tg = 98; tb = 115;
				br = 42; bg = 54; bb = 65;
				border = pix(130, 150, 170);
				hilite = pix(175, 195, 215);
				shadow = pix(28, 40, 52);
			}
		}

		/*
		**	Gradient fill, one scan line at a time.
		*/
		int h = std::max(1, r.Height - 1);
		for (int line = 0; line < r.Height; line++) {
			int rr = tr + (br - tr) * line / h;
			int gg = tg + (bg - tg) * line / h;
			int bl = tb + (bb - tb) * line / h;
			SidebarSurface->Fill_Rect(surfrect, Rect(r.X, r.Y + line, r.Width, 1), pix(rr, gg, bl));
		}

		/*
		**	1px rounded chamfers at corners to match peer buttons directly above.
		*/
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X, r.Y, 1, 1), pix(10, 10, 12));
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + r.Width - 1, r.Y, 1, 1), pix(10, 10, 12));
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X, r.Y + r.Height - 1, 1, 1), pix(10, 10, 12));
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + r.Width - 1, r.Y + r.Height - 1, 1, 1), pix(10, 10, 12));

		/*
		**	Outer beveled border matching peer buttons.
		*/
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + 1, r.Y, r.Width - 2, 1), border);
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + 1, r.Y + r.Height - 1, r.Width - 2, 1), border);
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X, r.Y + 1, 1, r.Height - 2), border);
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + r.Width - 1, r.Y + 1, 1, r.Height - 2), border);

		int tl = active ? shadow : hilite;
		int rb = active ? hilite : shadow;
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + 1, r.Y + 1, r.Width - 2, 1), tl);
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + 1, r.Y + 1, 1, r.Height - 2), tl);
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + 1, r.Y + r.Height - 2, r.Width - 2, 1), rb);
		SidebarSurface->Fill_Rect(surfrect, Rect(r.X + r.Width - 2, r.Y + 1, 1, r.Height - 2), rb);

		if (ready) {
			SidebarSurface->Fill_Rect(surfrect, Rect(r.X + r.Width - 6, r.Y + 3, 3, 3), pix(64, 255, 64));
		}

		/*
		**	Category icon in the upper part of the tab: 13x8 embossed metallic pixel art.
		*/
		int press = active ? 1 : 0;
		{
			int body, hi, dark;
			int outline;

			if (is_nod) {
				outline = pix(10, 10, 12);
				if (active) {
					body = pix(255, 220, 85);
					hi = pix(255, 250, 180);
					dark = pix(110, 70, 25);
				} else if (lit) {
					body = pix(255, 240, 120);
					hi = pix(255, 255, 200);
					dark = pix(100, 75, 25);
				} else {
					body = pix(210, 175, 65);
					hi = pix(255, 230, 130);
					dark = pix(85, 62, 20);
				}
			} else {
				outline = pix(16, 20, 26);
				if (active) {
					body = pix(255, 225, 90);
					hi = pix(255, 250, 170);
					dark = pix(95, 70, 28);
				} else if (lit) {
					body = pix(255, 245, 130);
					hi = pix(255, 255, 210);
					dark = pix(90, 70, 25);
				} else {
					body = pix(215, 185, 70);
					hi = pix(255, 240, 150);
					dark = pix(80, 60, 25);
				}
			}

			char const * const * icon = _icons[t];
			int ix = r.X + (r.Width - ICON_W - 2) / 2;
			int iy = r.Y + 3 + press;
			for (int py = -1; py <= ICON_H; py++) {
				for (int px = -1; px <= ICON_W; px++) {
					auto at = [&](int x, int y) {
						return((x >= 0 && x < ICON_W && y >= 0 && y < ICON_H) ? icon[y][x] : ' ');
					};
					char c = at(px, py);
					int colour;
					if (c == '#') {
						colour = body;
					} else if (c == '+') {
						colour = hi;
					} else if (c == 'x') {
						colour = dark;
					} else if (at(px - 1, py) != ' ' || at(px + 1, py) != ' ' || at(px, py - 1) != ' ' || at(px, py + 1) != ' ') {
						colour = outline;
					} else {
						continue;
					}
					SidebarSurface->Fill_Rect(surfrect, Rect(ix + 1 + px, iy + 1 + py, 1, 1), colour);
				}
			}
		}

		/*
		**	Label under the icon, centred, in the cameo caption font.
		*/
		int ty = std::max(r.Y + 3 + ICON_H + 2, r.Y + r.Height - 2 - fonth) + press;
		char const * sname = (active || lit) ? "Yellow" : (is_nod ? "Gold" : "LightGrey");
		ColorScheme * scheme = Fetch_Scheme_By_Name(sname);
		if (scheme == NULL) scheme = Fetch_Scheme_By_Name((active || lit) ? "Yellow" : "LightGrey");
		Fancy_Text_Print(_labels[t], *SidebarSurface, surfrect, Point2D(r.X + r.Width / 2, ty), scheme, TBLACK, tpf);
	}

	IsToBlitSidebar = true;
}


/***********************************************************************************************
 * SidebarClass::Tab_For_Type -- Resolves which sidebar tab an object type belongs to          *
 *                                                                                             *
 * INPUT:   type -- RTTI type of the object                                                    *
 *          id   -- Object ID / Techno ID                                                      *
 *                                                                                             *
 * OUTPUT:  Sidebar tab category index (0..3)                                                  *
 *=============================================================================================*/
/*
**	Defense classification rule (a building type goes on the DEF tab when any holds):
**	  - IsWall, IsGate, IsBaseDefense, IsSAM, IsLaserFence, IsLaserFencePost, IsFirestormWall
**	  - IsSensorArray or IsCloakGenerator (defensive support structures)
**	  - it is a superweapon structure (a SuperWeapon, SuperWeapon2, or SuperWeapon3 that is not a
**	    SupportPower, nuke silo, ICBM launcher, EMP cannon)
**	  - it has a primary weapon (turret/tower/obelisk style).
**	Everything else is on BLD.
*/
static bool Grants_Superweapon(SuperWeaponType super)
{
	if (super == SUPER_NONE) return false;
	if ((unsigned)super >= (unsigned)SuperWeaponTypes.Count()) return true;
	return !SuperWeaponTypes[super]->IsSupportPower;
}


static bool Is_Defense_Building_Depth(int id, int depth)
{
	if (depth > 16) return false;
	if ((unsigned)id >= (unsigned)BuildingTypes.Count()) return false;
	BuildingTypeClass const * b = BuildingTypes[id];
	if (b == NULL) return false;
	if (b->ToTile != NULL) return true;
	// A support power (radar scan, air raid, dropship, seeding) rides on a structure whose own role decides its tab.
	if (Grants_Superweapon(b->SuperWeapon) || Grants_Superweapon(b->SuperWeapon2) || Grants_Superweapon(b->SuperWeapon3) || b->IsNukeSilo || b->IsICBMLauncher || b->IsEMPulseCannon) return true;
	if (b->IsWall || b->IsGate || b->IsBaseDefense || b->IsSAM || b->IsLaserFence || b->IsLaserFencePost || b->IsFirestormWall) return true;
	if (b->IsSensorArray || b->IsCloakGenerator) return true;
	if (b->HasSpotlight) return true;	// Light Tower (GASPOT): searchlight defense, no weapon
	if (b->IsPlug || _stricmp(b->IniName, "GAPLUG") == 0) return true;
	if (_stricmp(b->IniName, "GACTWR") == 0) return true;
	if (_stricmp(b->IniName, "GALITE") == 0) return true;	// Light post: placed with the defences
	if (!b->PowersUpBuilding.empty()) {
		if (_stricmp(b->PowersUpBuilding, "GACTWR") == 0 || _stricmp(b->PowersUpBuilding, "GAPLUG") == 0) return true;
		int target_id = BuildingTypeClass::From_Name(b->PowersUpBuilding);
		if (target_id != -1 && target_id != id && Is_Defense_Building_Depth(target_id, depth + 1)) return true;
	}
	WeaponDataStruct const * w = b->Get_Weapon(0);
	return (w != NULL && w->Weapon != NULL);
}

bool Is_Defense_Building(int id)
{
	return Is_Defense_Building_Depth(id, 0);
}

bool SidebarClass::Is_Defense_Building(int id)
{
	return ::Is_Defense_Building(id);
}

int SidebarClass::Tab_For_Type(RTTIType type, int id)
{
	switch (type) {
		case RTTI_BUILDING:
		case RTTI_BUILDINGTYPE:
			return Is_Defense_Building(id) ? TAB_DEF : TAB_BLD;

		case RTTI_INFANTRY:
		case RTTI_INFANTRYTYPE:
			return TAB_INF;

		case RTTI_UNIT:
		case RTTI_UNITTYPE:
		case RTTI_AIRCRAFT:
		case RTTI_AIRCRAFTTYPE:
			return TAB_VEH;

		case RTTI_SPECIAL:
		case RTTI_SUPERWEAPON:
		case RTTI_SUPERWEAPONTYPE:
			return TAB_DEF;

		default:
			return TAB_BLD;
	}
}


/***********************************************************************************************
 * SidebarClass::Which_Column -- Determines which column a given type should appear.           *
 *                                                                                             *
 *    Use this function to resolve what column the specified object type should be placed      *
 *    into.                                                                                    *
 *                                                                                             *
 * INPUT:   otype -- Pointer to the object type class of the object in question.               *
 *                                                                                             *
 * OUTPUT:  Returns with the column number that the object should be placed in.                *
 *                                                                                             *
 * WARNINGS:   This only picks the strip that stores the entry (and its factory link). What  *
 *             is displayed is the active tab's list, laid out across both strips.             *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/01/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int SidebarClass::Which_Column(RTTIType type)
{
	if (type == RTTI_BUILDINGTYPE || type == RTTI_BUILDING) {
		return(0);
	}
	return(1);
}


/***********************************************************************************************
 * SidebarClass::Factory_Link -- Links a factory to a sidebar strip.                           *
 *                                                                                             *
 *    This routine will link the specified factory to the sidebar strip. A factory must be     *
 *    linked to the sidebar so that as the factory production progresses, the sidebar will     *
 *    show the production progress.                                                            *
 *                                                                                             *
 * INPUT:   factory  -- The factory number to attach.                                          *
 *                                                                                             *
 *          type     -- The object type number.                                                *
 *                                                                                             *
 *          id       -- The object sub-type number.                                            *
 *                                                                                             *
 * OUTPUT:  Was the factory successfully attached to the sidebar strip?                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Factory_Link(FactoryClass * factory, RTTIType type, int id)
{
	assert((unsigned)type < RTTI_COUNT);
	assert(id >= 0);

	return(Column[Which_Column(type)].Factory_Link(factory, type, id));
}


/// <summary>
/// Reports whether an object type is offered on either side strip.
/// </summary>
bool SidebarClass::Is_On_Sidebar(RTTIType type, int id) const
{
	for (int column = 0; column < COLUMNS; column++) {
		StripClass const & strip = Column[column];
		for (int index = 0; index < strip.BuildableCount; index++) {
			if (strip.Buildables[index].BuildableType == type && strip.Buildables[index].BuildableID == id) {
				return(true);
			}
		}
	}
	return(false);
}


/***********************************************************************************************
 * SidebarClass::Activate_Repair -- Controls the repair button on the sidebar.                 *
 *                                                                                             *
 *    Use this routine to turn the repair sidebar button on and off. Typically, the button     *
 *    is enabled when the currently selected structure is friendly and damaged.                *
 *                                                                                             *
 * INPUT:   control  -- The controls how the button is to be activated or deactivated;         *
 *                      0  -- Turn button off.                                                 *
 *                      1  -- Turn button on.                                                  *
 *                      -1 -- Toggle button state.                                             *
 *                                                                                             *
 * OUTPUT:  bool; Was the button previously activated?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Activate_Repair(int control)
{
	bool old = IsRepairActive;

	if (control == -1) {
		control = IsRepairActive ? 0 : 1;
	}
	switch (control) {
		case 1:
			IsRepairActive = true;
			break;

		default:
		case 0:
			IsRepairActive = false;
			break;
	}
	if (old != IsRepairActive) {
		Flag_To_Redraw();
		IsToRedraw = true;

		if (!IsRepairActive) {
//			Help_Text(TXT_NONE);
			Set_Default_Mouse(MOUSE_NORMAL, false);
		}
	}
	return(old);
}


/***********************************************************************************************
 * SidebarClass::Activate_Upgrade -- Controls the upgrade button on the sidebar.               *
 *                                                                                             *
 *    Use this routine to turn the upgrade sidebar button on and off. Typically, the button    *
 *    is enabled when the currently selected structure can be upgraded and disabled otherwise. *
 *                                                                                             *
 * INPUT:   control  -- The controls how the button is to be activated or deactivated;         *
 *                      0  -- Turn button off.                                                 *
 *                      1  -- Turn button on.                                                  *
 *                      -1 -- Toggle button state.                                             *
 *                                                                                             *
 * OUTPUT:  bool; Was the button previously activated?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Activate_Upgrade(int control)
{
	bool old = IsUpgradeActive;
	if (control == -1) {
		control = IsUpgradeActive ? 0 : 1;
	}
	switch (control) {
		case 1:
			IsUpgradeActive = true;
			break;

		default:
		case 0:
			IsUpgradeActive = false;
			break;
	}
	if (old != IsUpgradeActive) {
		Flag_To_Redraw();
		IsToRedraw = true;
		if (!IsUpgradeActive) {
			Set_Default_Mouse(MOUSE_NORMAL, false);
		}
	}
	return(old);
}


/***********************************************************************************************
 * SidebarClass::Activate_Demolish -- Controls the demolish button on the sidebar.             *
 *                                                                                             *
 *    Use this routine to turn the demolish/dismantle sidebar button on and off. Typically,    *
 *    the button is enabled when a friendly building is selected and disabled otherwise.       *
 *                                                                                             *
 * INPUT:   control  -- The controls how the button is to be activated or deactivated;         *
 *                      0  -- Turn button off.                                                 *
 *                      1  -- Turn button on.                                                  *
 *                      -1 -- Toggle button state.                                             *
 *                                                                                             *
 * OUTPUT:  bool; Was the button previously activated?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Activate_Demolish(int control)
{
	bool old = IsDemolishActive;

	if (control == -1) {
		control = IsDemolishActive ? 0 : 1;
	}
	switch (control) {
		case 1:
			IsDemolishActive = true;
			break;

		default:
		case 0:
			IsDemolishActive = false;
			break;
	}
	if (old != IsDemolishActive) {
		Flag_To_Redraw();
		IsToRedraw = true;
		if (!IsDemolishActive) {
			Set_Default_Mouse(MOUSE_NORMAL, false);
		}
	}
	return(old);
}


/***********************************************************************************************
 * SidebarClass::Add -- Adds a game object to the sidebar list.                                *
 *                                                                                             *
 *    This routine is used to add a game object to the sidebar. Call this routine when a       *
 *    factory type building is created. It handles the case of adding an item that has already *
 *    been added -- it just ignores it.                                                        *
 *                                                                                             *
 * INPUT:   object   -- Pointer to the object that is being added.                             *
 *                                                                                             *
 * OUTPUT:  bool; Was the object added to the sidebar?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Add(RTTIType type, int id)
{
	assert((unsigned)type < RTTI_COUNT);

	/*
	**	Add the sidebar only if we're not in editor mode.
	*/
	if (!Debug_Map) {
		int column = Which_Column(type);

		if (Column[column].Add(type, id)) {
			Activate(1);
			IsTabListDirty = true;
			if (!ScenarioInit && type != RTTI_SPECIAL) {
				Flash_Tab(Tab_For_Type(type, id));
			}
			IsTabsToRedraw = true;
			IsToRedraw = true;
			Flag_To_Redraw();
			return(true);
		}
		return(false);
	}

	return(false);
}


/***********************************************************************************************
 * SidebarClass::Scroll -- Handles scrolling the sidebar object strip.                         *
 *                                                                                             *
 *    This routine is used to scroll the sidebar strip of objects. The strip appears whenever  *
 *    a building is selected that can produce units. If the number of units to produce is      *
 *    greater than what the sidebar can hold, this routine is used to scroll the other object  *
 *    into view so they can be selected.                                                       *
 *                                                                                             *
 * INPUT:   up -- Should the scroll be upwards? Upward scrolling reveals object that are       *
 *                later in the list of objects.                                                *
 *                                                                                             *
 * OUTPUT:  bool; Did scrolling occur?                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/28/94   JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Scroll(bool up, int column)
{
	if (_dialog_count != 0) {
		return(false);
	}
	if (LivePlay::Palette_Shown()) {
		return(Page(up, column));
	}

	/*
	**	Both strips show one list between them, so they always scroll together by rows.
	*/
	Refresh_Tab_List();
	bool scr = false;
	for (int c = 0; c < COLUMNS; c++) {
		if (Column[c].Scroll(up)) {
			scr = true;
		}
	}
	if (scr) {
		IsToRedraw = true;
		Flag_To_Redraw();
		return(true);
	}
	if (column == -1) {
		Sound_Effect(Rule->ScoldSound);
	}
	return(false);
}


/// <summary>
/// Handles paging the sidebar object strips.
/// This routine works just like Scroll, save that the strips move a whole screenful of
/// objects at a time. The player is scolded with a sound effect when there is nothing left
/// in that direction to page to.
/// </summary>
/// <param name="up">Should the paging be upwards?</param>
/// <param name="column">The strip to page, or -1 to page both of them together.</param>
/// <returns>bool; Did any paging occur?</returns>
bool SidebarClass::Page(bool up, int column)
{
	if (LivePlay::Palette_Shown()) {
		LivePlay::Want({LivePlay::Action::PAGE, up ? -1 : 1});		// The map editor has the sidebar, and it turns whole pages.
		return(true);
	}
	Refresh_Tab_List();
	bool scr = false;
	for (int c = 0; c < COLUMNS; c++) {
		if (Column[c].Page(up)) {
			scr = true;
		}
	}
	if (scr) {
		IsToRedraw = true;
		Flag_To_Redraw();
		return(true);
	}
	if (column == -1) {
		Sound_Effect(Rule->ScoldSound);
	}
	return(false);
}


/***********************************************************************************************
 * SidebarClass::Draw_It -- Renders the sidebar display.                                       *
 *                                                                                             *
 *    This routine performs the actual drawing of the sidebar display.                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the sidebar imagery changed at all?                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/28/94   JLB : Created.                                                                 *
 *   12/31/1994 JLB : Split rendering off into the sidebar strip class.                        *
 *=============================================================================================*/
void SidebarClass::Draw_It(bool complete)
{
	if (FpsCamera::Active()) {
		return;
	}

	/*
	**	The v2 HUD replaces the sidebar's own rendering. The radar and the layers under it
	**	draw as before; the HUD then brings its cached pieces up to date and copies only
	**	what changed.
	*/
	if (Hud_Active() && !Debug_Map) {
		complete = complete || IsForceCompleteRedraw;
		Map.LastDrawRect = RECT_NONE;

		BASECLASS::Draw_It(complete);

		BStart(BENCH_SIDEBAR);
		if (IsSidebarActive) {
			Refresh_Tab_List();
		}
		bool listchanged = IsToRedraw || IsTabsToRedraw || Column[0].IsToRedraw || Column[1].IsToRedraw;
		Hud_Draw(complete, listchanged);
		Column[0].IsToRedraw = false;
		Column[1].IsToRedraw = false;
		IsTabsToRedraw = false;
		IsToRedraw = false;
		IsForceCompleteRedraw = false;
		IsToRedrawCredits = false;
		IsToBlitSidebar = false;
		BEnd(BENCH_SIDEBAR);
		return;
	}

	complete = complete || IsForceCompleteRedraw;
	Map.LastDrawRect = RECT_NONE;

	BASECLASS::Draw_It(complete);

	BStart(BENCH_SIDEBAR);

	Surface * old = LogicalSurface;
	LogicalSurface = SidebarSurface;

	Rect window(0, 0, SidebarSurface->Get_Width(), SidebarSurface->Get_Height());

	/*
	**	Either strip may show cameos held by the other, so a change to one redraws both.
	**	Anything that moves cameos between slots (tab change, scrolling, list change) also
	**	sets IsToRedraw, so the strips are drawn over a fresh backdrop and slots left empty
	**	do not keep the cameos last drawn there.
	*/
	if (IsSidebarActive && !Debug_Map) {
		Refresh_Tab_List();
		if (Column[0].IsToRedraw || Column[1].IsToRedraw) {
			Column[0].IsToRedraw = true;
			Column[1].IsToRedraw = true;
		}
	}

	if (IsSidebarActive && (IsToRedraw || complete) && !Debug_Map) {
		if (complete || Column[0].IsToRedraw || Column[1].IsToRedraw) {

			int y = SidebarRect.Y;

			/*
			**	The sidebar shape is too big in 640x400 so it needs to be drawn in three chunks.
			*/
			Draw_Shape(*SidebarSurface, *SidebarDrawer, SidebarShape, 0, Point2D(0, y), window, SHAPE_WIN_REL);
			y += SidebarClass::SidebarShape->Get_Height();

			/*
			**	One extra middle section backs the tab row; the stacked sections below it
			**	overlap all but its top TAB_HEIGHT lines.
			*/
			Draw_Shape(*SidebarSurface, *SidebarDrawer, SidebarMiddleShape, 0, Point2D(0, y), window, SHAPE_WIN_REL);
			y += TAB_HEIGHT;

			for (int i = 0; i < Max_Visible(); i++) {
				Draw_Shape(*SidebarSurface, *SidebarDrawer, SidebarMiddleShape, 0, Point2D(0, y), window, SHAPE_WIN_REL);
				y += SidebarMiddleShape->Get_Height();
			}

			Draw_Shape(*SidebarSurface, *SidebarDrawer, SidebarBottomShape, 0, Point2D(0, y), window, SHAPE_WIN_REL);
			Draw_Shape(*SidebarSurface, *SidebarDrawer, SidebarAddonShape, 0, Point2D(0, y + SidebarBottomShape->Get_Height()), window, SHAPE_WIN_REL);

			Column[0].IsToRedraw = true;
			Column[1].IsToRedraw = true;
			IsTabsToRedraw = true;

			/*
			**	The power bar sits on the backdrop just redrawn, so have it render again.
			*/
			PowerClass::IsToRedraw = true;
		}

		Repair.Draw_Me(true);
		Upgrade.Draw_Me(true);
		Power.Draw_Me(true);
		Waypoint.Draw_Me(true);
		IsToBlitSidebar = true;
	}

	/*
	**	Draw the side strip elements by calling their respective draw functions.
	*/
	if (IsSidebarActive) {
		Column[0].Draw_It(complete);
		Column[1].Draw_It(complete);

		/*
		**	The tab row (BLD Q, DEF W, INF E, VEH R) sits in its own
		**	band between the mode buttons and the strips.
		*/
		if (!Debug_Map && (IsTabsToRedraw || complete)) {
			Draw_Tabs();
			IsTabsToRedraw = false;
		}
	}
	if (Repair.IsDrawn) {
		IsToBlitSidebar = true;
		Repair.IsDrawn = false;
	}
	if (Upgrade.IsDrawn) {
		IsToBlitSidebar = true;
		Upgrade.IsDrawn = false;
	}
	if (Power.IsDrawn) {
		IsToBlitSidebar = true;
		Power.IsDrawn = false;
	}
	if (Waypoint.IsDrawn) {
		IsToBlitSidebar = true;
		Waypoint.IsDrawn = false;
	}
	if (ToolTips != NULL) {
		ToolTips->Draw_Current(true);
	}
	IsToRedraw = false;
	IsForceCompleteRedraw = false;

	Blit_Sidebar(complete);
	LogicalSurface = old;

	BEnd(BENCH_SIDEBAR);
}


/// <summary>
/// Copies the sidebar onto the visible screen.
/// This routine is the last step of the sidebar's redraw. When nothing but the credits have
/// changed, only that much is copied, so an idle sidebar costs almost nothing.
/// </summary>
/// <param name="complete">Should the entire sidebar be copied rather than just the portion
/// that changed?</param>
void SidebarClass::Blit_Sidebar(bool complete)
{
	if (IsSidebarActive && GameActive && ScenarioActive) {

		if (!IsToBlitSidebar && !complete) {
			IsToBlitSidebar = false;
			if (Map.LastDrawRect == RECT_NONE) {
				if (IsToRedrawCredits) {
					VisibleSurface->Blit_From(
						Rect((Options.IsSidebarOnRight ? Tactical_Screen_Rect().Width : 0), 0, SIDE_WIDTH, CREDITS_HEIGHT),
						*SidebarSurface,
						Rect(0, 0, SIDE_WIDTH, CREDITS_HEIGHT),
						false,
						true
					);
					IsToRedrawCredits = false;
				}
				IsToBlitSidebar = false;
				return;
			}
		} else {
			IsToBlitSidebar = true;
		}

		if (Map.LastDrawRect == RECT_NONE && !complete) {
			VisibleSurface->Blit_From(Rect((Options.IsSidebarOnRight ? Tactical_Screen_Rect().Width : 0), 0, SIDE_WIDTH, CREDITS_HEIGHT), *SidebarSurface, Rect(0, 0, SIDE_WIDTH, CREDITS_HEIGHT));
			VisibleSurface->Blit_From(Rect((Options.IsSidebarOnRight ? Tactical_Screen_Rect().Width : 0), SIDE_BODY_Y, SIDE_WIDTH, SidebarSurface->Get_Height() - SIDE_BODY_Y), *SidebarSurface, Rect(0, SIDE_BODY_Y, SIDE_WIDTH, SidebarSurface->Get_Height() - SIDE_BODY_Y));
		} else if (!IsToBlitSidebar) {
			VisibleSurface->Blit_From(Rect(Map.LastDrawRect.X + (Options.IsSidebarOnRight ? Tactical_Screen_Rect().Width : 0), Map.LastDrawRect.Y, Map.LastDrawRect.Width, Map.LastDrawRect.Height), *SidebarSurface, Map.LastDrawRect);
		} else {
			Rect sb_rect = SidebarSurface->Get_Rect();
			VisibleSurface->Blit_From(Rect((Options.IsSidebarOnRight ? Tactical_Screen_Rect().Width : 0), 0, sb_rect.Width, sb_rect.Height), *SidebarSurface, Rect(0, 0, sb_rect.Width, sb_rect.Height));
		}
	}
	IsToBlitSidebar = false;
}


/***********************************************************************************************
 * SidebarClass::AI -- Handles player clicking on sidebar area.                                *
 *                                                                                             *
 *    This routine handles the processing necessary when the player clicks on the sidebar.     *
 *    Typically, this is selection of the item to build.                                       *
 *                                                                                             *
 * INPUT:   input -- Reference to the keyboard input value.                                    *
 *                                                                                             *
 *          x,y   -- Mouse coordinates at time of input.                                       *
 *                                                                                             *
 * OUTPUT:  bool; Was the click handled?                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/28/94   JLB : Created.                                                                 *
 *   11/11/1994 JLB : Processes input directly.                                                *
 *   12/26/1994 JLB : Uses factory manager class for construction handling.                    *
 *   12/31/1994 JLB : Simplified to use the sidebar strip class handlers.                      *
 *   12/31/1994 JLB : Uses mouse coordinate parameters.                                        *
 *   06/27/1995 JLB : <TAB> key toggles sidebar.                                               *
 *=============================================================================================*/
void SidebarClass::AI(KeyNumType & input, Point2D const & xy)
{
	if (FpsCamera::Active()) {
		BASECLASS::AI(input, xy);
		return;
	}

	Point2D xy_rel = xy - Point2D(SidebarRect.X, 0);

	if (!Debug_Map) {
		Activate(1);	// Force the sidebar always on in Win95 mode
	}

	if (!Debug_Map) {
		Hud_Follow_Factory_Selection();
		Refresh_Tab_List();

		/*
		**	The scroll arrows of either strip move both strips together, so they are
		**	handled here rather than by the strip that owns the arrow.
		*/
		KeyNumType key = KeyNumType(input & ~KN_UNK);
		for (int c = 0; c < COLUMNS; c++) {
			bool up = (key == KeyNumType(StripClass::UpButton[c].ID|KN_BUTTON));
			bool down = (key == KeyNumType(StripClass::DownButton[c].ID|KN_BUTTON));
			if (up || down) {
				if (up) {
					StripClass::UpButton[c].IsPressed = false;
				} else {
					StripClass::DownButton[c].IsPressed = false;
				}
				bool moved = ((input & KN_UNK) != 0) ? Page(up, c) : Scroll(up, c);
				if (!moved) {
					Sound_Effect(Rule->ScoldSound);
				}
				break;
			}
		}

		Column[0].AI(input, xy_rel);
		Column[1].AI(input, xy_rel);
	}

	if (!Debug_Map && Hud_Active()) {
		Hud_Input(input, xy);
	}

	if (IsSidebarActive && !Debug_Map && !Hud_Active()) {
		// Read-only debounced sidebar cameo hover intent hook (>=160 ms) for predictive 3D streaming.
		{
			StreamSched::Scheduler & sched = StreamSched::Global();
			double const now_sec = sched.Camera().NowSec;
			uint64_t hover_key = 0u;
			RTTIType hover_type = RTTI_NONE;
			int hover_id = -1;
			int const cols = std::min(Grid_Columns(), static_cast<int>(GRID_COLUMNS));
			int const rows = std::min(Max_Visible(), static_cast<int>(StripClass::MAX_SLOTS));
			for (int col = 0; col < cols && hover_key == 0u; ++col) {
				for (int row = 0; row < rows; ++row) {
					StripClass::SelectClass const & btn = StripClass::SelectButton[col][row];
					if (xy.X >= btn.X && xy.X < btn.X + btn.Width && xy.Y >= btn.Y && xy.Y < btn.Y + btn.Height) {
						int item_col = -1;
						int item_idx = -1;
						if (Tab_Item((Column[0].TopIndex + row) * cols + col, item_col, item_idx)) {
							StripClass::BuildType const & b = Column[item_col].Buildables[item_idx];
							hover_type = b.BuildableType;
							hover_id = b.BuildableID;
							hover_key = (static_cast<uint64_t>(hover_type) << 32) | static_cast<uint64_t>(static_cast<uint32_t>(hover_id)) | 1ull;
						}
						break;
					}
				}
			}
			if (sched.Sidebar_Hover().Update(hover_key, hover_key != 0u, now_sec)) {
				if (hover_type == RTTI_SPECIAL && hover_id >= 0 && hover_id < SuperWeaponTypes.Count() && SuperWeaponTypes[hover_id] != NULL) {
					sched.Note_Type_Intent(StreamSched::IntentDomain::SuperWeapon, hover_id, SuperWeaponTypes[hover_id]->Name(),
						StreamSched::Band::P3_Intent, now_sec, 1.5);
				} else if (TechnoTypeClass const * tt = Fetch_Techno_Type(hover_type, hover_id)) {
					StreamSched::IntentDomain dom = StreamSched::IntentDomain::Unit;
					if (hover_type == RTTI_BUILDINGTYPE) dom = StreamSched::IntentDomain::Building;
					else if (hover_type == RTTI_INFANTRYTYPE) dom = StreamSched::IntentDomain::Infantry;
					else if (hover_type == RTTI_AIRCRAFTTYPE) dom = StreamSched::IntentDomain::Aircraft;
					sched.Note_Type_Intent(dom, hover_id, tt->Name(), StreamSched::Band::P3_Intent, now_sec, 1.5);
				}
			}
		}

		/*
		**	A left click inside one of the tab buttons selects that tab. Clicks anywhere
		**	else are left alone.
		*/
		if ((input & ~KN_RLSE_BIT) == KN_LMOUSE) {
			for (int t = 0; t < TAB_COUNT; t++) {
				Rect r = Tab_Rect(t);
				r.X += SidebarRect.X;
				if (xy.X >= r.X && xy.X < r.X + r.Width && xy.Y >= r.Y && xy.Y < r.Y + r.Height) {
					if ((input & KN_RLSE_BIT) == 0) {
						Set_Active_Tab(t);
					}
					input = KN_NONE;
					break;
				}
			}
		}

		/*
		**	Re-render the tab row whenever a tab's flash or ready marker changes.
		*/
		int tabstate = Tab_State();
		if (tabstate != LastTabState) {
			IsTabsToRedraw = true;
			Flag_To_Redraw();
		}

		static int last_granted_rank = -1;
		int const granted_rank = (PlayerPtr != NULL) ? PlayerPtr->Granted_Veterancy_Rank() : 0;
		if (granted_rank != last_granted_rank) {
			last_granted_rank = granted_rank;
			Column[0].IsToRedraw = true;
			Column[1].IsToRedraw = true;
			Flag_To_Redraw();
		}
	}

	if (IsSidebarActive) {

		/*
		**	If there are any buildings in the payer's inventory, then allow the repair
		**	option.
		*/
		if (PlayerPtr->CurBuildings > 0) {
			Activate_Repair(true);
		} else {
			Activate_Repair(false);
		}

		if (input == (BUTTON_REPAIR|KN_BUTTON)) {
			Repair_Mode_Control(-1);
		}

		if (input == (BUTTON_POWER|KN_BUTTON)) {
			Power_Mode_Control(-1);
		}

		if (input == (BUTTON_WAYPOINT|KN_BUTTON)) {
			Waypoint_Mode_Control(-1, false);
		}

		if (input == (BUTTON_UPGRADE|KN_BUTTON)) {
			Sell_Mode_Control(-1);
		}
	}

	if ((!IsRepairMode) && Repair.IsOn) {
		Repair.Turn_Off();
	}

	if ((!IsSellMode) && Upgrade.IsOn) {
		Upgrade.Turn_Off();
	}

	if ((!IsPowerMode) && Power.IsOn) {
		Power.Turn_Off();
	}

	if ((!IsWaypointMode) && Waypoint.IsOn) {
		Waypoint.Turn_Off();
	}

	BASECLASS::AI(input, xy);
}


/***********************************************************************************************
 * SidebarClass::Recalc -- Examines the sidebar data and updates it as necessary.              *
 *                                                                                             *
 *    Occasionally a factory gets destroyed. This routine must be called in such a case        *
 *    because it might be possible that sidebar object need to be removed. This routine will   *
 *    examine all existing objects in the sidebar class and if no possible factory can         *
 *    produce it, then it will be removed.                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine is exhaustive and thus time consuming. Only call it when really    *
 *             necessary. Such as when a factory is destroyed rather than when a non-factory   *
 *             is destroyed.                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/30/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::Recalc(void)
{
	bool redraw = false;

	if (Column[0].Recalc()) {
		redraw = true;
	}
	if (Column[1].Recalc()) {
		redraw = true;
	}
	if (redraw) {
		IsTabListDirty = true;
		Refresh_Tab_List();
		IsTabsToRedraw = true;
		IsToRedraw = true;
		Flag_To_Redraw();
	}
}


/***********************************************************************************************
 * SidebarClass::Activate -- Controls the sidebar activation.                                  *
 *                                                                                             *
 *    Use this routine to turn the sidebar on or off. This routine handles updating the        *
 *    necessary flags.                                                                         *
 *                                                                                             *
 * INPUT:   control  -- Tells what to do with the sidebar according to the following:          *
 *                         0 = Turn sidebar off.                                               *
 *                         1 = Turn sidebar on.                                                *
 *                         -1= Toggle sidebar on or off.                                       *
 *                                                                                             *
 * OUTPUT:  bool; Was the sidebar already on?                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/09/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Activate(int control)
{
	bool old = IsSidebarActive;

	if (Session.Play && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH)
		return(old);

	/*
	**	Determine the new state of the sidebar.
	*/
	switch (control) {
		case -1:
			IsSidebarActive = IsSidebarActive == false;
			break;

		case 1:
			IsSidebarActive = true;
			break;

		default:
		case 0:
			IsSidebarActive = false;
			break;
	}

	/*
	**	Only if there is a change in the state of the sidebar will anything
	**	be done to change it.
	*/
	if (IsSidebarActive != old) {

		/*
		**	If the sidebar is activated but was on the right side of the screen, then
		**	activate it on the left side of the screen.
		*/
		if (IsSidebarActive) {
			Reposition_Sidebar();
			IsToRedraw = true;
			if (!Hud_Active()) {
				Repair.Zap();
				Add_A_Button(Repair);
				Upgrade.Zap();
				Add_A_Button(Upgrade);
				Power.Zap();
				Add_A_Button(Power);
				Waypoint.Zap();
				Add_A_Button(Waypoint);
			}
			Column[0].Activate();
			Column[1].Activate();
			Background.Zap();
			Add_A_Button(Background);
			RadarButton.Zap();
			Add_A_Button(RadarButton);
			Hud_Activate(true);
		} else {
			Stop_Ingame_Movie();
			if (!Hud_Active()) {
				Remove_A_Button(Repair);
				Remove_A_Button(Upgrade);
				Remove_A_Button(Power);
				Remove_A_Button(Waypoint);
			}
			Remove_A_Button(Background);
			Column[0].Deactivate();
			Column[1].Deactivate();
			Remove_A_Button(RadarButton);
			Hud_Activate(false);
		}

		/*
		**	Since the sidebar status has changed, update the map so that the graphics
		**	will be rendered correctly.
		*/
		Flag_To_Redraw(GS_REDRAW_ALL);
	}

	return(old);
}


/***********************************************************************************************
 * SidebarClass::StripClass::StripClass -- Default constructor for the side strip class.       *
 *                                                                                             *
 *    This constructor is used to reset the side strip to default empty state.                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
SidebarClass::StripClass::StripClass(InitClass const &) :
	X(0),
	Y(0),
	ObjectRect(RECT_NONE),
	ID(0),
	IsToRedraw(true),
	IsBuilding(false),
	IsScrollingDown(false),
	IsScrolling(false),
	Flasher(-1),
	TopIndex(0),
	Scroller(0),
	Slid(0),
	LastSlid(0),
	BuildableCount(0)
{
	for (int index = 0; index < MAX_BUILDABLES; index++) {
		Buildables[index].BuildableID = 0;
		Buildables[index].BuildableType = RTTI_NONE;
		Buildables[index].Factory = NULL;
	}
}


/***********************************************************************************************
 * SidebarClass::StripClass::One_Time -- Performs one time actions necessary for the side stri *
 *                                                                                             *
 *    Call this routine ONCE at the beginning of the game. It handles retrieving pointers to   *
 *    the shape files it needs for rendering.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::One_Time(int )
{
	DarkenShapes = (ShapeSet*)MFCD::Retrieve("DARKEN.SHP");
}


/***********************************************************************************************
 * SidebarClass::StripClass::Get_Special_Cameo -- Fetches the special event cameo shape.       *
 *                                                                                             *
 *    This routine will return with a pointer to the cameo data for the special objects that   *
 *    can appear on the sidebar (e.g., nuclear bomb).                                          *
 *                                                                                             *
 * INPUT:   type  -- The special type to fetch the cameo imagery for.                          *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the cameo imagery for the specified special object.      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/19/1995 JLB : commented                                                                *
 *=============================================================================================*/
ShapeSet const * SidebarClass::StripClass::Get_Special_Cameo(SuperWeaponType type)
{
	if ((unsigned)type < (unsigned)SuperWeaponTypes.Count()) {
		return(SuperWeaponTypes[type]->Cameo_For_House(PlayerPtr));
	}
	return(NULL);
}


/***********************************************************************************************
 * SidebarClass::StripClass::Init_Clear -- Sets sidebar to a known (and deactivated) state     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::Init_Clear(void)
{
	IsScrollingDown = false;
	IsScrolling = false;
	IsBuilding = false;
	Flasher = -1;
	TopIndex = 0;
	Slid = 0;
	BuildableCount = 0;

	/*
	**	Since we're resetting the strips, clear out all the buildables & factory pointers.
	*/
	for (int index = 0; index < MAX_BUILDABLES; index++) {
		Buildables[index].BuildableID = 0;
		Buildables[index].BuildableType = RTTI_NONE;
		Buildables[index].Factory = NULL;
	}
}


/***********************************************************************************************
 * SidebarClass::StripClass::Init_IO -- Initializes the strip's buttons                        *
 *                                                                                             *
 * This routine doesn't actually add any buttons to the list.                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::Init_IO(int id)
{
	ID = id;

	UpButton[ID].IsSticky = true;
	UpButton[ID].ID = BUTTON_UP+id;
	UpButton[ID].DrawOnSidebar = true;
	UpButton[ID].ShapeDrawer = SidebarDrawer;
	UpButton[ID].Set_Flags(GadgetClass::RIGHTRELEASE | GadgetClass::RIGHTPRESS | GadgetClass::LEFTRELEASE | GadgetClass::LEFTPRESS);

	DownButton[ID].IsSticky = true;
	DownButton[ID].ID = BUTTON_DOWN+id;
	DownButton[ID].DrawOnSidebar = true;
	DownButton[ID].ShapeDrawer = SidebarDrawer;
	DownButton[ID].Set_Flags(GadgetClass::RIGHTRELEASE | GadgetClass::RIGHTPRESS | GadgetClass::LEFTRELEASE | GadgetClass::LEFTPRESS);

	for (int grid = ID; grid < GRID_COLUMNS; grid += COLUMNS) {
		for (int index = 0; index < MAX_SLOTS; index++) {		// Every slot gets an owner, whatever the layout registers later.
			SelectClass & g = SelectButton[grid][index];
			g.ID = BUTTON_SELECT;
			g.X = SidebarRect.X + Map.Column[ID].X;
			g.Y = SidebarRect.Y + Map.Column[ID].Y + (OBJECT_HEIGHT*index);
			g.Width = OBJECT_WIDTH;
			g.Height = OBJECT_HEIGHT;
			g.Set_Owner(*this, index, grid);
		}
	}

}


/***********************************************************************************************
 * SidebarClass::StripClass::Activate -- Adds the strip buttons to the input system.           *
 *                                                                                             *
 *    This routine will add the side strip buttons to the map's input system. This routine     *
 *    should be called once when the sidebar activates.                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Never call this routine a second time without first calling Deactivate().       *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::Activate(void)
{
	if (!Hud_Active()) {
		UpButton[ID].Zap();
		Map.Add_A_Button(UpButton[ID]);

		DownButton[ID].Zap();
		Map.Add_A_Button(DownButton[ID]);
	}

	for (int grid = ID; grid < Map.Grid_Columns(); grid += COLUMNS) {
		for (int index = 0; index < Map.Button_Slots(); index++) {
			SelectButton[grid][index].Zap();
			Map.Add_A_Button(SelectButton[grid][index]);
		}
	}
}


/***********************************************************************************************
 * SidebarClass::StripClass::Deactivate -- Removes the side strip buttons from the input syste *
 *                                                                                             *
 *    Call this routine to remove all the buttons on the side strip from the map's input       *
 *    system.                                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Never call this routine unless the Activate() function was previously called.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::Deactivate(void)
{
	if (!Hud_Active()) {
		Map.Remove_A_Button(UpButton[ID]);
		Map.Remove_A_Button(DownButton[ID]);
	}
	for (int grid = ID; grid < Map.Grid_Columns(); grid += COLUMNS) {
		for (int index = 0; index < Map.Button_Slots(); index++) {
			Map.Remove_A_Button(SelectButton[grid][index]);
		}
	}
}


/***********************************************************************************************
 * SidebarClass::StripClass::Add -- Add an object to the side strip.                           *
 *                                                                                             *
 *    Use this routine to add a buildable object to the side strip.                            *
 *                                                                                             *
 * INPUT:   object   -- Pointer to the object type that can be built and is to be added to     *
 *                      the side strip.                                                        *
 *                                                                                             *
 * OUTPUT:  bool; Was the object successfully added to the side strip? Failure could be the    *
 *                result of running out of room in the side strip array or the object might    *
 *                already be in the list.                                                      *
 *                                                                                             *
 * WARNINGS:   none.                                                                           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::StripClass::Add(RTTIType type, int id)
{
	if (BuildableCount < MAX_BUILDABLES) {
		for (int index = 0; index < BuildableCount; index++) {
			if (Buildables[index].BuildableType == type && Buildables[index].BuildableID == id) {
				return(false);
			}
		}
		bool first_unlock = SeenUnlocked.insert(((unsigned)type << 16) | (unsigned)id).second;
		if (first_unlock && !ScenarioInit && type != RTTI_SPECIAL) {
			Speak(VOX_NEW_CONSTRUCT);
		}
		Buildables[BuildableCount].BuildableType = type;
		Buildables[BuildableCount].BuildableID = id;
		BuildableCount++;
		IsToRedraw = true;
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * SidebarClass::StripClass::Scroll -- Causes the side strip to scroll.                        *
 *                                                                                             *
 *    Use this routine to flag the side strip to scroll. The direction scrolled is controlled  *
 *    by the parameter. Scrolling is merely initiated by this routine. Subsequent calls to     *
 *    the AI function and the Draw_It function are required to properly give the appearance    *
 *    of scrolling.                                                                            *
 *                                                                                             *
 * INPUT:   bool; Should the side strip scroll UP? If it is to scroll down then pass false.    *
 *                                                                                             *
 * OUTPUT:  bool; Was the side strip started to scroll in the desired direction?               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/1994 JLB : Created.                                                                 *
 *   07/29/1995 JLB : Simplified scrolling logic.                                              *
 *=============================================================================================*/
bool SidebarClass::StripClass::Scroll(bool up)
{
	int rows = Map.Tab_Row_Count();
	if (up) {
		if (TopIndex <= 0) return(false);
		Scroller--;
	} else {
		if (TopIndex+Map.Max_Visible() >= rows) return(false);
		Scroller++;
	}
	return(true);
}


/// <summary>
/// Causes the side strip to scroll by a whole page.
/// Use this routine to flag the side strip to move a full screenful of cameos rather than
/// the single one that Scroll would move. As with scrolling, this routine only starts the
/// motion; the AI and Draw_It routines carry it out.
/// </summary>
/// <param name="up">Should the side strip page UP? If it is to page down then pass false.</param>
/// <returns>bool; Was the side strip started to page in the desired direction?</returns>
bool SidebarClass::StripClass::Page(bool up)
{
	int rows = Map.Tab_Row_Count();
	if (up) {
		if (TopIndex <= 0) return(false);
		Scroller-=Map.Max_Visible();
	} else {
		if (TopIndex+Map.Max_Visible() >= rows) return(false);
		Scroller+=Map.Max_Visible();
	}
	return(true);
}


/***********************************************************************************************
 * SidebarClass::StripClass::Flag_To_Redraw -- Flags the sidebar strip to be redrawn.          *
 *                                                                                             *
 *    This utility routine is called when something changes on the sidebar and it must be      *
 *    reflected the next time drawing is performed.                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::Flag_To_Redraw(void)
{
	/*
	**	A strip's buildables can be shown in either strip, so both are redrawn.
	*/
	Map.Column[0].IsToRedraw = true;
	Map.Column[1].IsToRedraw = true;
	Map.IsTabsToRedraw = true;
	Map.Flag_To_Redraw();
}


static int const AUTO_UPGRADE_RETRY_FRAMES = 45;
static std::unordered_map<FactoryClass const *, int> AutoUpgradeTried;

/// <summary>
/// True at most once every AUTO_UPGRADE_RETRY_FRAMES game frames per factory, so a waiting
/// upgrade is not sent again while its first PLACE event is still in flight.
/// </summary>
static bool Auto_Upgrade_Due(FactoryClass const * factory)
{
	auto it = AutoUpgradeTried.find(factory);
	if (it != AutoUpgradeTried.end() && (unsigned)(Frame - it->second) < (unsigned)AUTO_UPGRADE_RETRY_FRAMES) {
		return(false);
	}
	if (AutoUpgradeTried.size() > 16) {
		AutoUpgradeTried.clear();
	}
	AutoUpgradeTried[factory] = Frame;
	return(true);
}


/// <summary>
/// With [Options] AutoAssignUpgrades on, queues a PLACE event that puts a completed upgrade (an
/// any-slot one such as the Power Turbine, or a Component Tower weapon) on the building
/// Where_To_Place_Upgrade picks. Returns true if an event was queued.
/// </summary>
static bool Auto_Place_Upgrade(TechnoClass const * pending)
{
	if (!Options.AutoAssignUpgrades || pending == NULL || pending->RTTI != RTTI_BUILDING || pending->House == NULL) {
		return(false);
	}
	BuildingTypeClass const * type = ((BuildingClass const *)pending)->Class;
	if (type == NULL || type->PowersUpBuilding.empty() || (type->PowersUpToLevel != -1 && type->PowersUpToLevel <= 0)) {
		return(false);
	}
	Cell where = pending->House->Where_To_Place_Upgrade(type, true);
	if (where == CELL_NONE) {
		return(false);
	}
	OutList.push_back(EventClass(pending->Owner(), EventClass::PLACE, HouseClass::Building_Place_RTTI(type), where));
	return(true);
}


/***********************************************************************************************
 * SidebarClass::StripClass::AI -- Input and AI processing for the side strip.                 *
 *                                                                                             *
 *    The side strip AI processing is performed by this function. This function not only       *
 *    checks for player input, but also handles any graphic logic updating necessary as a      *
 *    result of flashing or construction animation.                                            *
 *                                                                                             *
 * INPUT:   input -- The player input code.                                                    *
 *                                                                                             *
 *          x,y   -- Mouse coordinate to use.                                                  *
 *                                                                                             *
 * OUTPUT:  bool; Did the AI detect that it will need a rendering change? If this routine      *
 *                returns true, then the Draw_It function should be called at the              *
 *                earliest opportunity.                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/1994 JLB : Created.                                                                 *
 *   12/31/1994 JLB : Uses mouse coordinate parameters.                                        *
 *=============================================================================================*/
bool SidebarClass::StripClass::AI(KeyNumType & input, Point2D const & xy)
{
	bool redraw = false;

	/*
	**	The scroll arrows are handled by SidebarClass::AI, which scrolls both strips
	**	together. Reflect the scroll desired direction/value into the scroll
	**	logic handler. This might result in up or down scrolling.
	*/
	if (!IsScrolling && Scroller) {
		int count = Map.Tab_Row_Count();
		if (count <= Map.Max_Visible()) {
			Scroller = 0;
		} else {

			/*
			**	Top of list is moving toward lower ordered entries in the object list. It looks like
			**	the "window" to the object list is moving up even though the actual object images are
			**	scrolling downward.
			*/
			if (Scroller < 0) {
				if (!TopIndex) {
					Scroller = 0;
				} else {
					Scroller++;
					IsScrollingDown = false;
					IsScrolling = true;
					TopIndex--;
					Slid = 0;
				}

			} else {
				if (TopIndex+Map.Max_Visible() >= count) {
					Scroller = 0;
				} else {
					Scroller--;
					Slid = OBJECT_HEIGHT;
					IsScrollingDown = true;
					IsScrolling = true;
				}
			}
		}
	}

	/*
	**	Scroll logic is handled here.
	*/
	if (IsScrolling) {
		if (IsScrollingDown) {
			Slid -= SCROLL_RATE;
			if (Slid <= 0) {
				IsScrolling = false;
				Slid = 0;
				TopIndex++;
			}
		} else {
			Slid += SCROLL_RATE;
			if (Slid >= OBJECT_HEIGHT) {
				IsScrolling = false;
				Slid = 0;
			}
		}
		redraw = true;
		Map.SidebarClass::IsToRedraw = true;
	}

	/*
	**	Handle any flashing logic. Flashing occurs when the player selects an object
	**	and provides the visual feedback of a recognized and legal selection.
	*/
	if (Flasher != -1) {
		if (Graphic_Logic()) {
			redraw = true;
			if (Fetch_Stage() >= 7) {
				Set_Rate(0);
				Set_Stage(0);
				Flasher = -1;
			}
		}
	}

	/*
	**	Handle any building clock animation logic.
	*/
	if (IsBuilding) {
		for (int index = 0; index < BuildableCount; index++) {
			FactoryClass * factory = Buildables[index].Factory;

			if (factory && factory->Has_Changed()) {
				redraw = true;
				if (factory->Has_Completed()) {

					/*
					**	Construction has been completed. Announce this fact to the player and
					**	try to get the object to automatically leave the factory. Buildings are
					**	the main exception to the ability to leave the factory under their own
					**	power.
					*/
					TechnoClass * pending = factory->Get_Object();
					Map.Flash_Tab(SidebarClass::Tab_For_Type(Buildables[index].BuildableType, Buildables[index].BuildableID));
					if (pending != NULL) {
						switch ((RTTIType)pending->RTTI) {
							case RTTI_UNIT:
							case RTTI_AIRCRAFT:
								OutList.push_back(EventClass(pending->Owner(), EventClass::PLACE, pending->RTTI, CELL_NONE));
								Speak(VOX_UNIT_READY);
								break;

							case RTTI_BUILDING:
								Speak(VOX_CONSTRUCTION);
								Auto_Place_Upgrade(pending);
								AutoUpgradeTried[factory] = Frame;
								break;

							case RTTI_INFANTRY:
								OutList.push_back(EventClass(pending->Owner(), EventClass::PLACE, pending->RTTI, CELL_NONE));
								Speak(VOX_UNIT_READY);
								break;
						}
					}
				}
			} else if (factory && Options.AutoAssignUpgrades && factory->Has_Completed() && Auto_Upgrade_Due(factory)) {

				// An upgrade that found no free building when it completed waits for one.
				Auto_Place_Upgrade(factory->Get_Object());
			}
		}
	}

	// A wall plan's clock is not a factory's, so its changes are caught here (buildplan.h).
	{
		static unsigned _plan_key[8];
		unsigned const key = BuildPlan::Cameo_Key();
		if (ID >= 0 && ID < 8 && key != _plan_key[ID]) {
			_plan_key[ID] = key;
			redraw = true;
		}
	}

	/*
	**	If any of the logic determined that this side strip needs to be redrawn, then
	**	set the redraw flag for this side strip.
	*/
	if (redraw) {
		Flag_To_Redraw();
		IsToBlitSidebar = true;
	}

	return(redraw);
}


/// <summary>
/// Fetches the tooltip text for one of the strip's cameos.
/// This routine composes the name and cost line that appears when the mouse lingers over a
/// build cameo.
/// </summary>
/// <param name="id">The cameo slot, counted from the top of the strip as it is displayed.</param>
/// <returns>Returns with a pointer to the help text, or NULL if that slot is empty.</returns>
char const * SidebarClass::StripClass::Help_Text(int id)
{
	static char _buffer[84];

	int column = -1;
	int i = -1;

	if (GameActive && id >= 0 && Map.Tab_Item((id + TopIndex) * Map.Grid_Columns() + ID, column, i)) {
		BuildType const & build = Map.Column[column].Buildables[i];
		{
			if (build.BuildableType == RTTI_SPECIAL) {
				SuperWeaponTypeClass const * super = SuperWeaponTypes[build.BuildableID];
				if (super->Cost <= 0) {
					return(super->Full_Name());
				}
				sprintf(_buffer, Fetch_String(TXT_MONEY_FORMAT_2), super->Full_Name(), super->Cost);
				return(_buffer);
			}

			TechnoTypeClass const * choice = Fetch_Techno_Type(build.BuildableType, build.BuildableID);
			if (choice == NULL) {
				return(NULL);
			}

			sprintf(_buffer, Fetch_String(TXT_MONEY_FORMAT_2), choice->Full_Name(), choice->Cost_Of(PlayerPtr));

			return(_buffer);
		}
	}

	return(NULL);
}


/// <summary>
/// Fetches the sidebar cameo to show the local player for a buildable type.
/// A type shared by both sides may name a Nod-coloured cameo with the art key NodCameo
/// for use when the active producer is Nod. Types without one keep the normal Cameo.
/// </summary>
ShapeSet const * Sidebar_Cameo_For_Player(TechnoTypeClass const * obj)
{
	return(Sidebar_Cameo_For_House(obj, PlayerPtr));
}


ShapeSet const * Sidebar_Cameo_Resolved(TechnoTypeClass const * obj, bool is_nod)
{
	if (obj == NULL) {
		return(NULL);
	}
	obj = obj->Effective_Cameo_Type();
	ShapeSet const * cameo = (ShapeSet const *)obj->Get_Cameo_Data();
	if (!is_nod) {
		return(cameo);
	}

	static std::unordered_map<std::string, ShapeSet const *> _nod_cameos;
	std::string key = obj->Graphic_Name();
	auto found = _nod_cameos.find(key);
	if (found == _nod_cameos.end()) {
		ShapeSet const * alt = NULL;
		char buffer[64];
		if (ArtINI.Get_String(obj->Graphic_Name(), "NodCameo", "", buffer, sizeof(buffer)) > 0) {
			char fname[_MAX_PATH];
			_makepath(fname, NULL, NULL, buffer, ".SHP");
			alt = (ShapeSet const *)MFCD::Retrieve_Or_Loose(fname);
		}
		found = _nod_cameos.emplace(key, alt).first;
	}
	return(found->second != NULL ? found->second : cameo);
}


/// <summary>
/// The cameo of a buildable type for the given house and its active production queue.
/// </summary>
ShapeSet const * Sidebar_Cameo_For_House(TechnoTypeClass const * obj, HouseClass const * house)
{
	if (obj == NULL) {
		return(NULL);
	}
	obj = obj->Effective_Cameo_Type();
	return(Sidebar_Cameo_Resolved(obj, ProductionFaction::Nod_Cameo(*obj, house)));
}


ShapeSet const * Sidebar_Cameo_For_Look(TechnoTypeClass const * obj, HousesType act_like, HouseClass const * house)
{
	if (obj == NULL) {
		return(NULL);
	}
	obj = obj->Effective_Cameo_Type();
	return(Sidebar_Cameo_Resolved(obj, ProductionFaction::Nod_Cameo_For_Look(*obj, act_like, house)));
}


ShapeSet const * Sidebar_Cameo_For_Object(TechnoClass const * object)
{
	if (object == NULL) {
		return(NULL);
	}
	return(Sidebar_Cameo_Resolved(object->Techno_Type_Class(), ProductionFaction::Nod_Cameo_For_Object(*object)));
}


/***********************************************************************************************
 * SidebarClass::StripClass::Draw_It -- Render the sidebar display.                            *
 *                                                                                             *
 *    Use this routine to render the sidebar display. It checks to see if it needs to be       *
 *    redrawn and only redraw if necessary. If the "complete" parameter is true, then it       *
 *    will force redraw the entire strip.                                                      *
 *                                                                                             *
 * INPUT:   complete -- Should the redraw be forced? A force redraw will ignore the redraw     *
 *                      flag.                                                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/31/1994 JLB : Created.                                                                 *
 *   08/06/1995 JLB : Handles multi factory tracking in same strip.                            *
 *=============================================================================================*/
void SidebarClass::StripClass::Draw_It(bool complete)
{
	if (IsToRedraw || complete) {
		IsToRedraw = false;
		IsToBlitSidebar = true;

		/*
		**	Shapes and text drawn through a clipping window are placed relative to that
		**	window's upper left corner. The window starts at the top of this strip's
		**	first slot, so slot i is at Y = i * OBJECT_HEIGHT within it, and nothing
		**	(a cameo sliding in while scrolling, say) can spill up over the tab row.
		*/
		Rect cliprect(0, SidebarRect.Y + Y, SidebarRect.Width, SidebarRect.Height - Y);

		/*
		**	Redraw the scroll buttons.
		*/
		UpButton[ID].Draw_Me(true);
		DownButton[ID].Draw_Me(true);

		/*
		**	Loop through all the buildable objects that are visible in the strip and render
		**	them. Their Y offset may be adjusted if the strip is in the process of scrolling.
		*/
		int max_visible = Map.Max_Visible();
		for (int i = 0; i < max_visible + (IsScrolling ? 1 : 0); i++) {
			ShapeSet const * shapefile = NULL;

			/*
			**	The two strips share the active tab's list: this strip shows every
			**	COLUMNS'th item of each row, beginning with its own ID.
			*/
			int column = -1;
			int index = -1;
			BuildType const * build = NULL;
			if (Map.Tab_Item((TopIndex + i) * COLUMNS + ID, column, index)) {
				build = &Map.Column[column].Buildables[index];
			}
			int x = X;
			int y = i * OBJECT_HEIGHT;

			bool production = false;
			bool completed = false;
			int stage = 0;
			bool darken = false;
			FactoryClass * factory = NULL;
			char const * state = NULL;
			char const * spent = NULL;
			bool isready = false;
			int fundscost = 0;		// A charged power the owner cannot pay for: greyed out, its cost in red.

			/*
			**	If the strip is scrolling, then the offset is adjusted accordingly.
			*/
			if (IsScrolling) {
				y -= OBJECT_HEIGHT - Slid;
			}

			char const * name = NULL;
			TechnoTypeClass const * obj = NULL;

			/*
			**	Fetch the shape number for the object type located at this current working
			**	slot. This shape pointer is used to draw the underlying graphic there.
			*/
			if (build != NULL) {
				SuperWeaponType spc = SUPER_NONE;

				if (build->BuildableType != RTTI_SPECIAL) {

					obj = Fetch_Techno_Type(build->BuildableType, build->BuildableID);
					if (obj != NULL) {

						name = obj->Full_Name();

						/*
						**	If there is already a factory producing this kind of object, then all
						**	objects of this type are displays in a disabled state.
						*/
						bool isbusy = false;
						if (obj->RTTI == RTTI_BUILDINGTYPE) {
							FactoryClass const * busy = PlayerPtr->Fetch_Factory(build->BuildableType, build->BuildableID);
							isbusy = (busy != NULL && busy->Is_Building_Queue_Full());
						}

						if (obj->Who_Can_Build_Me(true, true, true, PlayerPtr) == NULL) {
							isbusy = true;
						}

						if (!isbusy && PlayerPtr->Can_Build(obj, false, false) == -1) {
							isbusy = true;
						}

						if (!isbusy && Options.AutoAssignUpgrades && obj->RTTI == RTTI_BUILDINGTYPE && PlayerPtr->Upgrade_Slot_Missing((BuildingTypeClass const *)obj)) {
							isbusy = true;
						}

						if (!isbusy && PlayerPtr->Is_Upgrade_Queue_Full(obj)) {
							isbusy = true;
							spent = "No slot";
						}

						if (PlayerPtr->Is_Plug_Limited(obj)) {
							isbusy = true;
							spent = "Limit";
						}

						if (PlayerPtr->Is_Threat_Node_Spent(obj)) {
							isbusy = true;
							spent = PlayerPtr->IsThreatNodeLost ? "Lost" : "Built";
						}

						shapefile = Sidebar_Cameo_For_Player(obj);
						factory = build->Factory;
						if (factory != NULL) {
							production	= true;
							completed	= factory->Has_Completed();
							if (completed) {
								state = Fetch_String(TXT_READY);
							}
							stage		= factory->Completion();
							darken		= false;
						} else {
							production  = false;
						//							darken      = IsBuilding;

							/*
							**	Darken the imagery if a factory of a matching type is
							**	already busy.
							*/
							darken = isbusy;
						}
					} else {
						darken = false;
					}

				} else {

					spc = SuperWeaponType(build->BuildableID);
					name = SuperWeaponTypes[spc]->Full_Name();
					shapefile = Get_Special_Cameo(spc);

					production = true;
					completed = PlayerPtr->SuperWeapon[spc]->Is_Charging() == false;
					isready = PlayerPtr->SuperWeapon[spc]->Can_Place();
					state = PlayerPtr->SuperWeapon[spc]->State_String();
					stage = PlayerPtr->SuperWeapon[spc]->Anim_Stage();
					if (isready && PlayerPtr->SuperWeapon[spc]->Is_Unaffordable()) {
						fundscost = PlayerPtr->SuperWeapon[spc]->Class->Cost;
					}
					darken = fundscost > 0;
				}

				if (obj != NULL || spc != SUPER_NONE) {
					/*
					**	If this item is flashing then take care of it.
					**
					*/
					// if (Flasher == index && (Fetch_Stage() & 0x01)) {
					// 	remapper = Map.FadingLight;
					// }

				} else {
					shapefile	= LogoShapes;
					// if (!darken) {
					// 	shapenum		= SB_BLANK;
					// }
				}
			} else {
				shapefile	= LogoShapes;
				production	= false;
			}

			/*
			**	Now that the shape of the object at the current working slot has been found,
			**	draw it and any graphic overlays as necessary.
			*/
			if (shapefile != LogoShapes) {

				if (shapefile != NULL) {
					Draw_Shape(*SidebarSurface, *CameoDrawer, shapefile, 0, Point2D(x, y), cliprect, ShapeFlags_Type(SHAPE_WIN_REL));
				}

				/*
				**	Darken this object because it cannot be produced or is otherwise
				**	unavailable.
				*/
				if (darken) {
					Draw_Shape(*SidebarSurface, *SidebarDrawer, DarkenShapes, 0, Point2D(x, y), cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_DARKEN));
				}

				if (shapefile != NULL && obj != NULL && PlayerPtr != NULL && ObjectTypeClass::PipShapes != NULL) {
					int const rank = (factory != NULL && factory->Has_Completed() && factory->Get_Object() != NULL)
						? VeteranLogic::Cameo_Rank_Of(factory->Get_Object()->Veterancy.Experience)
						: VeteranLogic::Production_Cameo_Rank(obj->RTTI == RTTI_BUILDINGTYPE, obj->IsTrainable, PlayerPtr->Granted_Veterancy_Rank());
					if (rank > 0) {
						PipEnum const pip = (rank >= 2) ? PIP_ELITE : PIP_VETERAN;
						Draw_Shape(*SidebarSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::PipShapes, pip, Point2D(x + 7, y + 7), cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
					}
				}
			}

			if (name != NULL) {
				Print_Cameo_Text(name, Point2D(x, y + CAMEO_TEXT_Y_OFFSET), cliprect, OBJECT_WIDTH-2);
			}

			bool hasqueuecount = false;

			// A wall plan shows as a stock build: its lines in the count, its clock or ON HOLD (buildplan.h).
			int planlines = 0;
			int planstage = 0;
			bool planhold = false;
			bool const planned = obj != NULL && obj->RTTI == RTTI_BUILDINGTYPE && BuildPlan::Cameo_State((BuildingTypeClass const *)obj, planlines, planstage, planhold);
			if (obj != NULL) {
				int oid = (obj->RTTI == RTTI_BUILDINGTYPE) ? BuildingTypes.ID((BuildingTypeClass *)obj) : -1;
				FactoryClass * factory = PlayerPtr->Fetch_Factory(obj->RTTI, oid);

				int total = (factory != NULL) ? factory->Total(obj) : 0;
				bool showcount = factory != NULL && (total > 1 || total > 0 && !factory->Is_Currently_Producing(obj));
				if (planned) {
					total += planlines;
					showcount = showcount || total > 1;
				}
				if (showcount) {
					char count[16];
					snprintf(count, sizeof(count), "%d", total);
					int const count_y = y + TEXT_Y_OFFSET + (total >= 100 ? 14 : 0);
					Simple_Text_Print(count, *SidebarSurface, cliprect, Point2D(x + QUEUE_COUNT_X_OFFSET, count_y), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_RIGHT|TPF_FULLSHADOW|TPF_8POINT), PURPLE);
					hasqueuecount = true;
				}
			}

			if (spent != NULL && !production) {
				Fancy_Text_Print(spent, *SidebarSurface, cliprect, Point2D(x + TEXT_X_OFFSET, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_8POINT));
			}

			/*
			**	Draw the overlapping clock shape if this is object is being constructed.
			**	If the object is completed, then display "Ready" with no clock shape.
			*/
			if (production) {

				/*
				**	Display text showing that the object is ready to place.
				*/
				if (state != NULL) {
					char const * const tone = (fundscost > 0) ? "Red" : "LightBlue";
					if (!hasqueuecount) {
						Fancy_Text_Print(state, *SidebarSurface, cliprect, Point2D(x + TEXT_X_OFFSET, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name(tone), TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_8POINT));
					} else {
						Fancy_Text_Print(state, *SidebarSurface, cliprect, Point2D(x + 2, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name(tone), TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_8POINT));
					}
				}
				if (fundscost > 0) {
					Fancy_Text_Print("%d", *SidebarSurface, cliprect, Point2D(x + 2, y + CAMEO_TEXT_Y_OFFSET - 12), Fetch_Scheme_By_Name("Red"), TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_8POINT), fundscost);
				}

				if (!completed) {

					if (!isready) {
						Draw_Shape(*SidebarSurface, *SidebarDrawer, ClockShapes, stage + 1, Point2D(x, y), cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_TRANSLUCENT50));
					} else {
						Draw_Shape(*SidebarSurface, *SidebarDrawer, RechargeClockShapes, stage + 1, Point2D(x, y), cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_TRANSLUCENT50));
					}

					/*
					**	Display text showing that the construction is temporarily on hold.
					*/
					if (factory && !factory->Is_Building()) {
						if (!hasqueuecount) {
							Fancy_Text_Print(TXT_HOLD, *SidebarSurface, cliprect, Point2D(x + TEXT_X_OFFSET, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_8POINT));
						} else {
							Fancy_Text_Print(TXT_HOLD, *SidebarSurface, cliprect, Point2D(x, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_8POINT));
						}
					}
				}
			} else if (planned) {
				Draw_Shape(*SidebarSurface, *SidebarDrawer, ClockShapes, planstage + 1, Point2D(x, y), cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_TRANSLUCENT50));
				if (planhold) {
					if (!hasqueuecount) {
						Fancy_Text_Print(TXT_HOLD, *SidebarSurface, cliprect, Point2D(x + TEXT_X_OFFSET, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_8POINT));
					} else {
						Fancy_Text_Print(TXT_HOLD, *SidebarSurface, cliprect, Point2D(x, y + TEXT_Y_OFFSET), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_8POINT));
					}
				}
			}
		}

		LastSlid = Slid;

	} else {

		if (UpButton[ID].IsDrawn) {
			IsToBlitSidebar = true;
			UpButton[ID].IsDrawn = false;
		}

		if (DownButton[ID].IsDrawn) {
			IsToBlitSidebar = true;
			DownButton[ID].IsDrawn = false;
		}
	}
}


/***********************************************************************************************
 * SidebarClass::StripClass::Recalc -- Revalidates the current sidebar list of objects.        *
 *                                                                                             *
 *    This routine will revalidate all the buildable objects in the sidebar. This routine      *
 *    comes in handy when a factory has been destroyed, and the sidebar needs to reflect any   *
 *    change that this requires. It checks every object to see if there is a factory available *
 *    that could produce it. If none can be found, then the object is removed from the         *
 *    sidebar.                                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; The sidebar has changed as a result of this call?                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *   06/26/1995 JLB : Doesn't collapse sidebar when buildables removed.                        *
 *=============================================================================================*/
bool SidebarClass::StripClass::Recalc(void)
{
	int ok;

	if (Debug_Map || !BuildableCount) {
		return(false);
	}

	/*
	**	Sweep through all objects listed in the sidebar. If any of those object can
	**	not be created -- even in theory -- then they must be removed form the sidebar and
	**	any current production must be abandoned.
	*/
	bool redraw = false;
	for (int index = 0; index < BuildableCount; index++) {
		TechnoTypeClass const * tech = Fetch_Techno_Type(Buildables[index].BuildableType, Buildables[index].BuildableID);
		if (tech != NULL) {
			BuildingClass const * who = tech->Who_Can_Build_Me(true, false, false, PlayerPtr);
			ok = who != NULL && who->House->Can_Build(tech, true, true) && PlayerPtr->Keeps_Prerequisites(tech);
		} else {
			if ((unsigned)Buildables[index].BuildableID < (unsigned)PlayerPtr->SuperWeapon.Count()) {
				ok = PlayerPtr->SuperWeapon[Buildables[index].BuildableID]->Is_Present();
			} else {
				ok = false;
			}
		}

		if (!ok) {

			/*
			**	Removes this entry from the list.
			*/
			if (BuildableCount > 1 && index < BuildableCount-1) {
				memmove(&Buildables[index], &Buildables[index+1], sizeof(Buildables[0])*((BuildableCount-index)-1));
			}
			redraw = true;
			Buildables[BuildableCount-1].Factory = NULL;
			IsToRedraw = true;
			BuildableCount--;
			index--;
		}
	}

	/*
	**	The scroll position is a row of the active tab's shared list; SidebarClass::Recalc
	**	rebuilds that list and clamps both strips to it.
	*/
	return(redraw);
}


/***********************************************************************************************
 * SidebarClass::StripClass::SelectClass::SelectClass -- Default constructor.                  *
 *                                                                                             *
 *    This is the default constructor for the button that controls the buildable cameos on     *
 *    the sidebar strip.                                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   The coordinates are set to zero by this routine. They must be set to the        *
 *             correct values before this button will function.                                *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
SidebarClass::StripClass::SelectClass::SelectClass(void) :
	ControlClass(0, 0, 0, OBJECT_WIDTH-1, OBJECT_HEIGHT, LEFTPRESS|RIGHTPRESS|LEFTUP),
	Strip(0),
	Index(0),
	GridColumn(0)
{
}


/***********************************************************************************************
 * SidebarClass::StripClass::SelectClass:: -- Assigns special values to a buildable select but *
 *                                                                                             *
 *    Use this routine to set custom buildable vars for this particular select button. It      *
 *    uses this information to properly know what buildable object to start or stop production *
 *    on.                                                                                      *
 *                                                                                             *
 * INPUT:   strip    -- Reference to the strip that owns this buildable button.                *
 *                                                                                             *
 *          index    -- The index (0 .. MAX_VISIBLE-1) of this button. This is used to let     *
 *                      the owning strip know what index this button refers to.                *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::StripClass::SelectClass::Set_Owner(StripClass & strip, int index, int gridcolumn)
{
	Strip = &strip;
	Index = index;
	GridColumn = gridcolumn;
}


static int Queued_Copies(FactoryClass * factory, TechnoTypeClass const * choice)
{
	if (factory == NULL || choice == NULL) {
		return(0);
	}
	int count = factory->Total(choice);
	TechnoClass * active = factory->Get_Object();
	if (active != NULL && active->TClass == choice && count > 0) {
		count--;
	}
	return(count);
}


static void Issue_Produce_Orders(RTTIType otype, int oid, TechnoTypeClass const * choice)
{
	bool const shifted = (choice != NULL && Keyboard != NULL && Keyboard->Down(KN_LSHIFT));
	int const count = ProdBatch::Produce_Count(otype == RTTI_BUILDINGTYPE, shifted);
	if (Hud_Mirror_Send(BuildQueue::COMMAND_PRODUCE, otype, oid, count, false)) {
		return;
	}
	for (int i = 0; i < count; i++) {
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::PRODUCE, otype, oid));
	}
}


static void Issue_Abandon_Orders(RTTIType otype, int oid, int count, bool all = false)
{
	int const clamped = ProdBatch::Clamp_Batch_Count(count);
	if (clamped <= 0) {
		return;
	}
	if (Hud_Mirror_Send(BuildQueue::COMMAND_ABANDON, otype, oid, clamped, all)) {
		return;
	}
	for (int i = 0; i < clamped; i++) {
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::ABANDON, otype, oid));
	}
}


/***********************************************************************************************
 * SidebarClass::StripClass::SelectClass:: -- Action function when buildable cameo is selected *
 *                                                                                             *
 *    This function is called when the buildable icon (cameo) is clicked on. It handles        *
 *    starting and stopping production as indicated.                                           *
 *                                                                                             *
 * INPUT:   flags -- The input event that triggered the call.                                  *
 *                                                                                             *
 *          key   -- The keyboard value at the time of the input.                              *
 *                                                                                             *
 * OUTPUT:  Returns with whether the input list should be scanned further.                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *   10/09/1996 JLB : Sonar pulse converted to regular event type.                             *
 *=============================================================================================*/
int SidebarClass::StripClass::SelectClass::Action(unsigned flags, KeyNumType & key)
{
	if (Strip == NULL) {
		return(1);
	}

	/*
	**	The cameo under this button belongs to the active tab's shared list; fetch it from
	**	whichever strip actually holds it.
	*/
	int column = -1;
	int index = -1;
	if (Index < 0 || !Map.Tab_Item((Strip->TopIndex + Index) * Map.Grid_Columns() + GridColumn, column, index)) {
		return(1);
	}
	StripClass * source = &Map.Column[column];

	flags = Item_Action(source->Buildables[index].BuildableType, source->Buildables[index].BuildableID, source->Buildables[index].Factory, flags);

	ControlClass::Action(flags, key);

	return(true);
}


/// <summary>
/// Carries out a click on one build item.
/// This is the sidebar's build logic proper: a left press starts, resumes, places or fires
/// the item, and a right press holds or cancels it. It is separate from the select button so
/// that anything showing the item (a cameo slot, the v2 HUD's queue) acts on it the same way.
/// </summary>
/// <param name="otype">The kind of item.</param>
/// <param name="oid">The item's identifier within its kind.</param>
/// <param name="factory">The factory linked to the item's slot, if any.</param>
/// <param name="flags">The gadget flags describing the click.</param>
/// <returns>Returns with the flags left for the gadget's own processing.</returns>
unsigned SidebarClass::StripClass::SelectClass::Item_Action(RTTIType otype, int oid, FactoryClass * factory, unsigned flags)
{
	TechnoTypeClass const * choice = NULL;
	SuperWeaponType spc = SUPER_NONE;

	Map.Override_Mouse_Shape(MOUSE_NORMAL);

	if (otype != RTTI_SPECIAL) {
		choice = Fetch_Techno_Type(otype, oid);
	} else {
		spc = SuperWeaponType(oid);
	}

	if (spc != SUPER_NONE) {

		/*
		**	Display the help text if the mouse is over the button.
		*/
		if (flags & LEFTUP) {
			flags &= ~LEFTUP;
		}

		/*
		**	A right mouse button signals "cancel".  If we are in targeting
		**	mode then we don't want to be any more.
		*/
		if (flags & RIGHTPRESS) {
			Map.IsTargettingMode = SUPER_NONE;
		}
		/*
		**	A left mouse press signal "activate".  If our weapon type is
		**	available then we should activate it.
		*/
		if (flags & LEFTPRESS) {

			if ((unsigned)spc < (unsigned)PlayerPtr->SuperWeapon.Count()) {
				if (PlayerPtr->SuperWeapon[spc]->Can_Place() && PlayerPtr->SuperWeapon[spc]->Class->Cost > PlayerPtr->Available_Money()) {
					Speak(VOX_NO_CASH);
					DebugString("Super weapon %s clicked without the credits (cost %d, have %d)\n", PlayerPtr->SuperWeapon[spc]->Class->Name(),
						PlayerPtr->SuperWeapon[spc]->Class->Cost, (int)PlayerPtr->Available_Money());
				} else if (PlayerPtr->SuperWeapon[spc]->Can_Place()) {
					if (PlayerPtr->SuperWeapon[spc]->Class->Action == ACTION_NONE) {
						OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SPECIAL_PLACE, PlayerPtr->SuperWeapon[spc]->Class->HeapID, Cell(0, 0)));
					} else {
						Map.IsTargettingMode = spc;
						Map.AimGuard.Pick(GetTickCount());	// A pick made with a key clears this again (hud.cpp).
						Unselect_All();
						Speak(VOX_SELECT_TARGET, true);	// At once: the usual second of delay outlasts a quick shot.
						DebugString("Super weapon %s armed for targeting\n", PlayerPtr->SuperWeapon[spc]->Class->Name());
					}
				} else {
					DebugString("Super weapon %s clicked while not ready (ready %d, timer running %d, frames left %d)\n", PlayerPtr->SuperWeapon[spc]->Class->Name(),
						(int)PlayerPtr->SuperWeapon[spc]->Is_Ready(), (int)PlayerPtr->SuperWeapon[spc]->Control.Is_Active(), (int)PlayerPtr->SuperWeapon[spc]->Control.Value());
					PlayerPtr->SuperWeapon[spc]->Impatient_Click();
				}
			}
		}

	} else {

		if (choice != NULL) {

			/*
			**	Display the help text if the mouse is over the button.
			*/
			if (flags & LEFTUP) {
				flags &= ~LEFTUP;
			}

			/*
			**	A wall type whose factory holds no copy of it may have a wall plan to hold, cancel
			**	or resume instead (buildplan.h).
			*/
			if (otype == RTTI_BUILDINGTYPE && (flags & (RIGHTPRESS | LEFTPRESS))) {
				FactoryClass * held = PlayerPtr->Fetch_Factory(otype, oid);
				if (held == NULL || held->Total(choice) == 0) {
					if (BuildPlan::Cameo_Click((BuildingTypeClass const *)choice, (flags & RIGHTPRESS) != 0)) {
						return(flags);
					}
				}
			}

			/*
			**	A right mouse button signals "cancel".
			*/
			if (flags & RIGHTPRESS) {

				/*
				**	If production is in progress, put it on hold. If production is already
				**	on hold, then abandon it. Money will be refunded, the factory
				**	manager deleted, and the object under construction is returned to
				**	the free pool.
				*/
				bool const shifted = (Keyboard != NULL && Keyboard->Down(KN_LSHIFT));
				bool const ctrled = (Keyboard != NULL && Keyboard->Down(KN_LCTRL));

				// With several factories selected, a queue of the group that holds the item answers for a shown queue that does not.
				FactoryClass * linked = factory;
				if (factory == NULL && otype != RTTI_BUILDINGTYPE) {
					factory = Hud_Mirror_Holder(otype, oid);
				}
				if (factory != NULL) {
					int const queued = Queued_Copies(factory, choice);
					int const total = (choice != NULL) ? factory->Total(choice) : 0;
					ProdBatch::RightClickDecision const decision = ProdBatch::Resolve_Right_Click(
						otype == RTTI_BUILDINGTYPE, true, factory->Is_Building(), queued, total, shifted, ctrled);
					bool const queued_building_only = (otype == RTTI_BUILDINGTYPE && !shifted && queued > 0);
					bool const clears_pending = (otype != RTTI_BUILDINGTYPE || (choice != NULL && Map.PendingObject == choice));
					if (!queued_building_only && clears_pending && Map.PendingObjectPtr && Dynamic_Cast<TechnoClass *>(Map.PendingObjectPtr)) {
						Map.PendingObjectPtr = NULL;
						Map.PendingObject = NULL;
						Map.PendingHouse = HOUSE_NONE;
						Map.Set_Cursor_Shape(NULL);
					}
					if (decision.Action == ProdBatch::RightClickAction::SUSPEND) {
						Speak(VOX_SUSPENDED);
						if (!Hud_Mirror_Send(BuildQueue::COMMAND_SUSPEND, otype, oid, 1, false)) {
							OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SUSPEND, otype, oid));
						}
						Map.Column[0].IsToRedraw = true;
						Map.Column[1].IsToRedraw = true;
					} else if (decision.Action != ProdBatch::RightClickAction::NONE) {
						Speak(VOX_CANCELED);
						Issue_Abandon_Orders(otype, oid, decision.Count, decision.All);
					}
				} else {
					FactoryClass * fptr = PlayerPtr->Fetch_Factory(otype, oid);
					if (fptr != NULL) {
						ProdBatch::RightClickDecision const decision = ProdBatch::Resolve_Right_Click(
							otype == RTTI_BUILDINGTYPE, false, false, Queued_Copies(fptr, choice),
							(choice != NULL) ? fptr->Total(choice) : 0, shifted, ctrled);
						if (decision.Action != ProdBatch::RightClickAction::NONE) {
							Issue_Abandon_Orders(otype, oid, decision.Count, decision.All);
						}
					}
				}
				factory = linked;
			}

			if (flags & LEFTPRESS) {

				if (factory != NULL && !factory->Is_Building()) {

					/*
					**	If production has completed, then attempt to have the object exit
					**	the factory or go into placement mode.
					*/
					if (factory->Has_Completed()) {

						TechnoClass * pending = factory->Get_Object();
						if (!pending) {
							if (factory->Get_Special_Item() != -1) {
								Map.IsTargettingMode = SUPER_ANY;
							}
						} else {
							BuildingClass * builder = pending->Who_Can_Build_Me(false, false);
							if (!builder) {
								OutList.push_back(EventClass(pending->Owner(), EventClass::ABANDON, otype, oid));
								Speak(VOX_NO_FACTORY);
							} else {

								/*
								**	If the completed object is a building, then change the
								**	game state into building placement mode. This fact is
								**	not transmitted to any linked computers until the moment
								**	the building is actually placed down.
								*/
								if (pending->RTTI == RTTI_BUILDING) {
									if (Map.PendingObjectPtr != pending) {
										if (Map.PendingObjectPtr != NULL) {
											Map.PendingObjectPtr = NULL;
											Map.PendingObject = NULL;
											Map.PendingHouse = HOUSE_NONE;
											Map.Set_Cursor_Shape(NULL);
										}
										PlayerPtr->Manual_Place(builder, (BuildingClass *)pending);
										if (((BuildingClass const *)pending)->Class != NULL) {
											StreamSched::Scheduler & sched = StreamSched::Global();
											sched.Note_Type_Intent(StreamSched::IntentDomain::Building,
												static_cast<int32_t>(((BuildingClass const *)pending)->Class->Fetch_Heap_ID()),
												((BuildingClass const *)pending)->Class->Name(),
												StreamSched::Band::P1_Imminent, sched.Camera().NowSec, 2.0);
										}
									}
								} else {

									/*
									**	For objects that can leave the factory under their own
									**	power, queue this event and process through normal house
									**	production channels.
									*/
									if (!Hud_Mirror_Send(BuildQueue::COMMAND_PLACE, otype, oid, 1, false)) {
										OutList.push_back(EventClass(pending->Owner(), EventClass::PLACE, otype, CELL_NONE));
									}
								}
							}
						}
					} else {

						/*
						**	The factory must have been in a suspended state. Resume construction
						**	normally.
						*/
						if (otype == RTTI_INFANTRYTYPE) {
							Speak(VOX_TRAINING);
						} else {
							Speak(VOX_BUILDING);
						}
						Issue_Produce_Orders(otype, oid, choice);
					}

				} else {

					/*
					**	If there is already a factory attached to this strip but the player didn't click
					**	on the icon that has the attached factory, then say that the factory is busy and
					**	ignore the click.
					*/
					factory = PlayerPtr->Fetch_Factory(otype, oid);
					bool produce = false;
					if (PlayerPtr->Is_Threat_Node_Spent(choice)) {
						Sound_Effect(Rule->ScoldSound);
					} else if ((Options.AutoAssignUpgrades && otype == RTTI_BUILDINGTYPE && choice != NULL && choice->RTTI == RTTI_BUILDINGTYPE && PlayerPtr->Upgrade_Slot_Missing((BuildingTypeClass const *)choice)) || PlayerPtr->Is_Upgrade_Queue_Full(choice)) {
						Speak(Extended_Voice_Or(VOX_UPGRADE_NO_SLOT, VOX_NO_FACTORY));
					} else if (factory != NULL && (factory->Is_Building() || factory->Has_Production_Target())) {
						if (otype == RTTI_BUILDINGTYPE && factory->Is_Building_Queue_Full()) {
							Speak(RuleGate::Structure_Queue() ? Extended_Voice_Or(VOX_BUILDING_QUEUE_FULL, VOX_NO_FACTORY) : VOX_NO_FACTORY);
						} else {
							produce = true;
						}

					} else {

						/*
						**	If this side strip is already busy with production, then ignore the
						**	input and announce this fact.
						*/
						if (otype == RTTI_INFANTRYTYPE) {
							Speak(VOX_TRAINING);
						} else {
							Speak(VOX_BUILDING);
						}
						produce = true;
					}
					if (produce) {
						Issue_Produce_Orders(otype, oid, choice);
					}
				}
			}
		} else {
			flags = 0;
		}
	}

	return(flags);
}


/***********************************************************************************************
 * SidebarClass::SBGadgetClass::Action -- Special function that controls the mouse over the si *
 *                                                                                             *
 *    This routine is called whenever the mouse is over the sidebar. It makes sure that the    *
 *    mouse is always the normal shape while over the sidebar.                                 *
 *                                                                                             *
 * INPUT:   flags -- The event flags that resulted in this routine being called.               *
 *                                                                                             *
 *          key   -- Reference the keyboard code that may be present.                          *
 *                                                                                             *
 * OUTPUT:  Returns that no further keyboard processing is necessary.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/28/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int SidebarClass::SBGadgetClass::Action(unsigned , KeyNumType & )
{
	Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
	return(true);
}


/***********************************************************************************************
 * SidebarClass::StripClass::Factory_Link -- Links a factory to a sidebar button.              *
 *                                                                                             *
 *    This routine will link the specified factory to this sidebar strip. The exact button to  *
 *    link to is determined from the object type and id specified. A linked button is one that *
 *    will show appropriate construction animation (clock shape) that matches the state of     *
 *    the factory.                                                                             *
 *                                                                                             *
 * INPUT:   factory  -- The factory number to link to the sidebar.                             *
 *                                                                                             *
 *          type     -- The object type that this factory refers to.                           *
 *                                                                                             *
 *          id       -- The object sub-type that this factory refers to.                       *
 *                                                                                             *
 * OUTPUT:  Was the factory successfully attached? Failure would indicate that there is no     *
 *          object of the specified type and sub-type in the sidebar list.                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::StripClass::Factory_Link(FactoryClass * factory, RTTIType type, int id)
{
	for (int index = 0; index < BuildableCount; index++) {
		if (Buildables[index].BuildableType == type && Buildables[index].BuildableID == id) {
			Buildables[index].Factory = factory;
			IsBuilding = true;
			/*
			**	Flag that all the icons on this strip need to be redrawn
			*/
			Flag_To_Redraw();
			return(true);
		}
	}
	return(false);
}


/***********************************************************************************************
 * SidebarClass::Abandon_Production -- Stops production of the object specified.               *
 *                                                                                             *
 *    This routine is used to abandon production of the object specified. The factory will     *
 *    be completely disabled by this call.                                                     *
 *                                                                                             *
 * INPUT:   type     -- The object type that is to be abandoned. The sub-type is not needed    *
 *                      since it is presumed there can be only one type in production at any   *
 *                      one time.                                                              *
 *                                                                                             *
 *          factory  -- The factory number that is doing the production.                       *
 *                                                                                             *
 * OUTPUT:  Was the factory successfully abandoned?                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool SidebarClass::Abandon_Production(RTTIType type, FactoryClass * factory)
{
	bool ab0 = Column[0].Abandon_Production(factory);
	bool ab1 = Column[1].Abandon_Production(factory);
	return(ab0 || ab1);
}


/***********************************************************************************************
 * SidebarClass::StripClass::Abandon_Produ -- Abandons production associated with sidebar.     *
 *                                                                                             *
 *    Production of the object associated with this sidebar is abandoned when this routine is  *
 *    called.                                                                                  *
 *                                                                                             *
 * INPUT:   factory  -- The factory index that is to be suspended.                             *
 *                                                                                             *
 * OUTPUT:  Was the production abandonment successful?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *   08/06/1995 JLB : More intelligent abandon logic for multiple factories.                   *
 *=============================================================================================*/
bool SidebarClass::StripClass::Abandon_Production(FactoryClass const * factory)
{
	bool noprod = true;
	bool abandon = false;
	for (int index = 0; index < BuildableCount; index++) {
		if (Buildables[index].Factory == factory) {
			((FactoryClass *)factory)->Abandon();
			Buildables[index].Factory = NULL;
			abandon = true;
		} else {
			if (Buildables[index].Factory != NULL) {
				noprod = false;
			}
		}
	}

	/*
	**	If there was a change to the strip, then flag the strip to be redrawn.
	*/
	if (abandon) {
		Flag_To_Redraw();
	}

	/*
	**	If there is no production whatsoever on this strip, then flag it so.
	*/
	if (noprod) {
		IsBuilding = false;
	}
	return(abandon);
}


/***********************************************************************************************
 * SidebarClass::Zoom_Mode_Control -- Handles the zoom mode toggle operation.                  *
 *                                                                                             *
 *    This is the function that is called when the map button is pressed. It will toggle       *
 *    between the different modes that the radar map can assume.                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/31/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void SidebarClass::Zoom_Mode_Control(void)
{
	/*
	**	If radar is active, cycle as follows:
	**	Zoomed => not zoomed
	**	not zoomed => player status (multiplayer only)
	**	player status => radar spying readout
	**	radar spying readout => zoomed
	*/
	if (Session.Type!=GAME_NORMAL) {
		if (Is_Radar_Existing()) {
			if (Is_Player_Names()) {
				Radar_Activate(1);
				return;
			}
		} else if (Is_Player_Names()) {
			Radar_Activate(0);
			return;
		}

		Radar_Activate(2);
	}
}


/// <summary>
/// Repositions the sidebar and everything that sits on it.
/// This routine is called whenever the sidebar changes which edge of the screen it lives
/// on, or the display it must fit into changes size. The sidebar rectangle is placed first
/// and then the mode buttons, scroll arrows, cameo buttons and their tooltip regions are
/// moved to suit.
/// </summary>
void SidebarClass::Reposition_Sidebar(void)
{
	int index;

	/*
	 * Position the sidebar.
	 */
	SidebarRect.X = Options.IsSidebarOnRight ? Tactical_Screen_Rect().X + Tactical_Screen_Rect().Width : 0;
	SidebarRect.Y = SIDE_Y;
	SidebarRect.Width = Hud_Side_Width();
	SidebarRect.Height = Tactical_Screen_Rect().Height + Tactical_Screen_Rect().Y - SIDE_Y;

	/*
	 * The v2 HUD lays the sidebar out itself: it places the radar pane and moves the cameo
	 * buttons under its cards. The old mode buttons, scroll arrows and pop-up help regions
	 * are not used with it.
	 */
	if (Hud_Active() && !Debug_Map) {
		Hud_Layout();
		BASECLASS::Reposition_Sidebar();
		if (ToolTips) {
			for (index = 0; index < COLUMNS; index++) {
				for (int j = 0; j < 100; j++) {
					ToolTips->Remove((j | (index << 8)) + GADGET_CAMEO);
				}
			}
			ToolTips->Remove(BUTTON_REPAIR);
			ToolTips->Remove(BUTTON_POWER);
			ToolTips->Remove(BUTTON_SELL);
			ToolTips->Remove(BUTTON_WAYPOINT);
			ToolTips->Remove(GADGET_POWER);
		}
		IsToRedraw = true;
		return;
	}

	BASECLASS::Reposition_Sidebar();

	if (!SidebarShape) {
		SidebarShape = (ShapeSet const *)MFCD::Retrieve("SIDEGDI1.SHP");
		SidebarMiddleShape = (ShapeSet const *)MFCD::Retrieve("SIDEGDI2.SHP");
		SidebarBottomShape = (ShapeSet const *)MFCD::Retrieve("SIDEGDI3.SHP");
	}

	/*
	 * Position the sidebar's buttons.
	 */
	Background.Set_Position(SidebarRect.X + 16, Tactical_Screen_Rect().Y);
	Background.Flag_To_Redraw();

	Repair.Set_Position(SidebarRect.X + BUTTON_ONE_X, SidebarRect.Y + BUTTON_ONE_Y);
	Repair.Flag_To_Redraw();
	Repair.DrawOffsetX = -SidebarRect.X;

	Upgrade.Set_Position(Repair.X + BUTTON_SPACING, Repair.Y);
	Upgrade.Flag_To_Redraw();
	Upgrade.DrawOffsetX = -SidebarRect.X;

	Power.Set_Position(Upgrade.X + BUTTON_SPACING, Repair.Y);
	Power.Flag_To_Redraw();
	Power.DrawOffsetX = -SidebarRect.X;

	Waypoint.Set_Position(Power.X + BUTTON_SPACING, Upgrade.Y);
	Waypoint.Flag_To_Redraw();
	Waypoint.DrawOffsetX = -SidebarRect.X;

	/*
	 * Create the tooltips for the sidebar.
	 */
	if (ToolTips) {
		ToolTip tooltip;

		for (index = 0; index < COLUMNS; index++) {
			for (int j = 0; j < 100; j++) {
				ToolTips->Remove((j | (index << 8)) + GADGET_CAMEO);
			}
		}
		int arrowy = SidebarRect.Y + TAB_HEIGHT + Map.Max_Visible() * StripClass::OBJECT_HEIGHT + StripClass::UP_Y_OFFSET;

		for (int col = 0; col < COLUMNS; col++) {

			StripClass::UpButton[col].Set_Position(SidebarRect.X + Column[col].X + StripClass::UP_X_OFFSET, arrowy);
			StripClass::UpButton[col].Flag_To_Redraw();
			StripClass::UpButton[col].DrawOffsetX = -SidebarRect.X;

			StripClass::DownButton[col].Set_Position(SidebarRect.X + Column[col].X + StripClass::DOWN_X_OFFSET, arrowy);
			StripClass::DownButton[col].Flag_To_Redraw();
			StripClass::DownButton[col].DrawOffsetX = -SidebarRect.X;

			for (int i = 0; i < Map.Max_Visible(); i++) {
				StripClass::SelectButton[col][i].Set_Position(SidebarRect.X + Column[col].X, SidebarRect.Y + Column[col].Y + (StripClass::OBJECT_HEIGHT * i));
				StripClass::SelectButton[col][i].Flag_To_Redraw();
				ToolTip tmp;
				tmp.Text = TXT_NONE;
				tmp.ID = (i | (col << 8)) + GADGET_CAMEO;
				tmp.Region.Set(StripClass::SelectButton[col][i].X,	  StripClass::SelectButton[col][i].Y,
								   StripClass::SelectButton[col][i].Width, StripClass::SelectButton[col][i].Height);
				ToolTips->Add(&tmp);
			}

		}

		tooltip.ID = BUTTON_REPAIR;
		tooltip.Text = TXT_REPAIR_MODE;
		tooltip.Region.Set(Repair.X, Repair.Y, Repair.Width, Repair.Height);
		ToolTips->Remove(tooltip.ID);
		ToolTips->Add(&tooltip);

		tooltip.ID = BUTTON_POWER;
		tooltip.Text = TXT_POWER_MODE;
		tooltip.Region.Set(Power.X, Power.Y, Power.Width, Power.Height);
		ToolTips->Remove(tooltip.ID);
		ToolTips->Add(&tooltip);

		tooltip.ID = BUTTON_SELL;
		tooltip.Text = TXT_SELL_MODE;
		tooltip.Region.Set(Upgrade.X, Upgrade.Y, Upgrade.Width, Upgrade.Height);
		ToolTips->Remove(tooltip.ID);
		ToolTips->Add(&tooltip);

		tooltip.ID = BUTTON_WAYPOINT;
		tooltip.Text = TXT_WAYPOINTMODE;
		tooltip.Region.Set(Waypoint.X, Waypoint.Y, Waypoint.Width, Waypoint.Height);
		ToolTips->Remove(tooltip.ID);
		ToolTips->Add(&tooltip);
	}

	int x = 0;
	int y = RadarButton.Y + RadarButton.Height;
	if (Options.IsSidebarOnRight) {
		Background.Set_Position(Tactical_Screen_Rect().X + Tactical_Screen_Rect().Width, y);
	} else {
		Background.Set_Position(x, y);
	}
	Background.Set_Size(SidebarSurface->Get_Width(), SidebarSurface->Get_Height() - y);
}


/// <summary>
/// Fetches the tooltip text for a sidebar gadget.
/// This routine is called by the tooltip manager. Any gadget the map layers underneath do
/// not claim is taken to be a build cameo and handed to the strip that owns it.
/// </summary>
/// <param name="id">The gadget identifier that text is wanted for.</param>
/// <returns>Returns with a pointer to the help text, or NULL if the gadget has none.</returns>
const char * SidebarClass::Help_Text(int id)
{
	const char *text = BASECLASS::Help_Text(id);
	if (text == NULL) {
		id = id - GADGET_CAMEO;
		int index = id >> 8;
		if (index < COLUMNS && index >= 0) {
			text = Column[index].Help_Text(id % 256U);
		}
	}
	return(text);
}


/// <summary>
/// Determines how many cameos a sidebar strip can show.
/// The answer follows from the height of the sidebar, so it varies with the screen
/// resolution. It is used to lay the strips out and to decide when scrolling is called for.
/// </summary>
/// <returns>Returns with the number of build cameos that will fit in one strip.</returns>
/// <remarks>A strip has MAX_SLOTS select buttons, so a taller picture than those can fill
/// shows the slots it has rather than the slots that would fit.</remarks>
int SidebarClass::Max_Visible(void)
{
	/*
	**	The power bar lines up with the strips exactly as in stock (one pixel above the first
	**	cameo), so its top must move down by the same tab row that pushes the strips down.
	*/
	static_assert(POWER_Y == 25 + TAB_HEIGHT, "power.h POWER_Y must track sidebar.h TAB_HEIGHT");

	/*
	**	The v2 HUD shows a fixed page of cards at every resolution.
	*/
	if (Hud_Active()) {
		return(Hud_Rows());
	}

	if (SidebarSurface != NULL && SidebarShape != NULL) {
		Rect r = SidebarRect;
		int fits = (r.Height - SidebarBottomShape->Get_Height() - SidebarShape->Get_Height() - TAB_HEIGHT) / SidebarMiddleShape->Get_Height();
		return(std::clamp(fits, 1, int(StripClass::MAX_SLOTS)));
	}
	return(StripClass::MAX_VISIBLE);
}


/// <summary>
/// Reports how many cameos make up one row of the active tab's list: the strips' own count in
/// the old sidebar, the build grid's three in the v2 HUD.
/// </summary>
int SidebarClass::Grid_Columns(void) const
{
	return(Hud_Active() ? int(GRID_COLUMNS) : int(COLUMNS));
}


/// <summary>
/// Reports how many select buttons each grid column registers. The v2 HUD's row count can change
/// with the caption setting or the display, so it registers every row it could ever show and
/// sizes the unused ones to nothing.
/// </summary>
int SidebarClass::Button_Slots(void)
{
	return(Hud_Active() ? Hud_Max_Rows() : Max_Visible());
}


/// <summary>
/// Determines how many cameos a strip would show on the stock (tab-less) sidebar at the
/// current size. This is the original Max_Visible formula, kept so that the power bar can
/// measure power against the same pip scale the original game uses at this resolution.
/// </summary>
int SidebarClass::Stock_Max_Visible(void)
{
	if (SidebarSurface != NULL && SidebarShape != NULL) {
		Rect r = SidebarRect;
		int fits = (r.Height - SidebarBottomShape->Get_Height() - SidebarShape->Get_Height()) / SidebarMiddleShape->Get_Height();
		return(std::min(fits, int(StripClass::MAX_SLOTS)));
	}
	return(StripClass::MAX_VISIBLE);
}


/// <summary>
/// Prints the descriptive text that goes with a sidebar cameo.
/// This routine is used by the strip renderer to caption a cameo with its name and cost.
/// Text too wide for the space is broken at a space or a hyphen. A name that needs more than
/// two lines is shortened first (hudcardname.h).
/// </summary>
/// <param name="point">Where to print the last line. Earlier lines stack upward from
/// there.</param>
/// <param name="cliprect">The clipping rectangle to print within.</param>
/// <param name="maxlinelen">The width, in pixels, a line may reach before it is broken.</param>
/// <remarks>Nothing at all is printed unless the player has cameo text turned on.</remarks>
void Print_Cameo_Text(char const * string, Point2D const & point, Rect const & cliprect, int maxlinelen)
{
	char buffer[64];

	if (Map.IsCameoText == true && string != NULL) {
		FontClass * font = Font_From_TPF(TextPrintType(TPF_6POINT|TPF_METAL12|TPF_FULLSHADOW));
		Point2D drawpoint = point;

		std::string const title = HudCardName::To_Code_Page(HudCardName::Title(string, [&](char const * text) {
			return(HudCardName::Fits_Two_Lines(HudCardName::To_Code_Page(text), [&](std::string const & line) {return(font->String_Pixel_Width(line.c_str()) <= maxlinelen);}));
		}));
		string = title.c_str();

		if (font->String_Pixel_Width(string) > maxlinelen) {
			int len = strlen(string);
			strcpy(buffer, string);
			string = buffer;

			int w = 0;
			do {
				/*
				**	While the current line is less then the max length...
				*/
				int linelen = font->Char_Pixel_Width(buffer[len]);
				while (linelen <= maxlinelen && len-- > 0) {
					linelen += font->Char_Pixel_Width(buffer[len]);
				}

				/*
				**	Back up to an appropriate location to break.
				*/
				while (linelen > maxlinelen) {
					while (buffer[len] != ' ' && buffer[len] != '-' && buffer[len] != '\0') {
						linelen -= font->Char_Pixel_Width(buffer[len]);
						len++;
					}

					// A hyphen that ends the line is no place to break it.
					if (buffer[len] == '\0' || (buffer[len] == '-' && buffer[len + 1] == '\0')) {
						len = 0;
						break;
					}

					if (linelen <= maxlinelen) {
						break;
					}

					linelen -= font->Char_Pixel_Width(buffer[len]);
					len++;
				}

				if (len <= 0) {
					break;
				}

				if (buffer[len] == ' ') {
					buffer[len] = '\0';
					len++;
				} else if (buffer[len] == '-') {
					len++;
				}

				Fancy_Text_Print("%s", *SidebarSurface, cliprect, drawpoint, Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_EFNT), &buffer[len]);
				buffer[len] = '\0';
				drawpoint.Y -= font->Get_Height();
				w = font->String_Pixel_Width(buffer);

			} while (len > 0 && w > maxlinelen);

			/*
			 * Print the rest of the string.
			 */
			finish:;
		}

		Fancy_Text_Print("%s", *SidebarSurface, cliprect, drawpoint, Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_EFNT), string);
	}
}


/// <summary>
/// Lists the members the sidebar holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void SidebarClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	// SidebarShape -- backdrop artwork, fetched for the player's house by Init_For_House.
	// SidebarMiddleShape
	// SidebarBottomShape
	// SidebarAddonShape
	stream.Serialize(Column);
	// IsToRedraw -- a redraw flag; the load asks for a complete draw anyway.
	stream.Serialize(IsCameoText);
	stream.Serialize(IsSidebarActive);

	// IsForceCompleteRedraw -- likewise redraw flags.
	// IsToRedrawCredits
	// Repair -- the sidebar buttons and their blit flag, all set up again by Init_IO.
	// Upgrade
	// Power
	// Waypoint
	// Background
	// IsToBlitSidebar
	stream.Serialize(IsRepairActive);
	stream.Serialize(IsUpgradeActive);
	stream.Serialize(IsDemolishActive);
}


/// <summary>
/// Lists the members one side strip holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void SidebarClass::StripClass::Serialize(SaveStreamClass & stream)
{
	StageClass::Serialize(stream);

	/*
	 * not saved: X, Y, ObjectRect, ID -- where the strip sits on the sidebar and which strip it
	 * is, both established by the sidebar constructor and Init_IO for the current screen.
	 *
	 * not saved: IsToRedraw -- a redraw flag; the load asks for a complete draw anyway.
	 */
	stream.Serialize(IsBuilding);
	stream.Serialize(IsScrollingDown);
	stream.Serialize(IsScrolling);
	stream.Serialize(Flasher);
	stream.Serialize(TopIndex);
	stream.Serialize(Scroller);
	stream.Serialize(Slid);
	stream.Serialize(LastSlid);
	stream.Serialize(BuildableCount);
	if (stream.Is_Loading()) {
		BuildableCount = std::clamp(BuildableCount, 0, (int)MAX_BUILDABLES);
	}
	stream.Serialize(Buildables);

	/*
	 * not saved: LogoShapes, ClockShapes, RechargeClockShapes, DarkenShapes, UpButton,
	 * DownButton, SelectButton -- cameo artwork and the strip's buttons, all set up again by
	 * One_Time, Init_For_House and Init_IO.
	 */
}
