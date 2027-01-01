/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "wheelgate.h"

#include "gamewindow.h"

#include "_map.h"
#include "_surface.h"
#include "_xmouse.h"
#include "globals.h"
#include "liveplay.h"
#include "gscreen.h"
#include "hud.h"
#include "init.h"
#include "movies.h"
#include "observerzoom.h"
#include "scenario.h"
#include "shellscreen.h"
#include "video.h"


static bool _HandlingMouseWheel = false;
static int _WheelDelta = 0;


/// <summary>
/// Updates and presents the frame when the application window needs repainting.
/// </summary>
void Game_Window_On_Paint(bool update_surface)
{
	if (Video_Shell_Presenting()) {
		Video_Present_Shell();
		return;
	}
	if (update_surface) {
		if (MouseCursor != NULL && VisibleSurface != NULL && HiddenSurface != NULL && CompositeSurface != NULL) {
			if (ScenarioActive == true) {
				if (Shell_Screen_Is_Open()) {
					Update_Visible_Surface(HiddenSurface);
				} else {
					Map.Blit_Sidebar(true);
					if (Video_Get_Playfield_Present() && _dialog_count <= 0) {
						Video_Mark_Dirty();
					} else {
						Update_Visible_Surface(CompositeSurface);
					}
				}
			} else if (Movie_Is_Playing() == true) {
				Movie_Update_Visible_Surface();
			} else {
				Update_Visible_Surface(HiddenSurface);
			}
		}
	}
	Video_Present_If_Dirty();
}


/// <summary>
/// Stops tactical scrolling from coasting after the right mouse button is released.
/// </summary>
void Game_Window_On_Right_Mouse_Up(void)
{
	Map.Set_Scroll_Coasting_Allowed(false);
}


/// <summary>
/// Applies a mouse wheel step to the sidebar, or, over the battlefield where the camera zoom is
/// allowed (observerzoom.h), to the zoom.
/// </summary>
void Game_Window_On_Mouse_Wheel(int delta)
{
	if (_HandlingMouseWheel) {
		return;
	}

	if (MouseCursor && LivePlay::Over_Panel(MouseCursor->Get_Mouse_Point())) return;
	_WheelDelta += delta;

	// An open HUD wheel takes the notch (Game_Window_Take_Wheel); the camera stays put under it.
	if (Hud_Wheel_Is_Open()) {
		return;
	}

	// Not while a menu is up over the battlefield: its lists take the wheel.
	if (delta != 0 && _dialog_count <= 0 && Shell_Get_Backdrop_Brightness() >= 0.999f && Camera_Zoom_Takes_Input() && MouseCursor != NULL
		&& Tactical_Screen_Rect().Is_Point_Within(MouseCursor->Get_Mouse_Point())) {
		Camera_Zoom_Step(delta / 120.0f, true);
		return;
	}

	// The sidebar commands need a running tactical scenario; menus keep the wheel for their lists.
	if (!WheelGate::Allow_Sidebar_Wheel_Command(GameActive, ScenarioActive, TacticalActive, PlayerPtr != NULL,
			Movie_Is_Playing(), Scen != NULL && Scen->IsInputLocked && !LivePlay::Editing())) {
		return;
	}

	_HandlingMouseWheel = true;
	Execute_Command(delta < 0 ? "SidebarDown" : "SidebarUp");
	_HandlingMouseWheel = false;
}


/// <summary>
/// Collects the mouse wheel movement since the last call, for screens that scroll lists.
/// </summary>
/// <returns>Returns with the accumulated wheel delta; positive is away from the player.</returns>
int Game_Window_Take_Wheel(void)
{
	int delta = _WheelDelta;
	_WheelDelta = 0;
	return(delta);
}
