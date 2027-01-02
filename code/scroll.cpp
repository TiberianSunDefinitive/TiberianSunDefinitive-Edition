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

/* $Header: /CounterStrike/SCROLL.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SCROLL.CPP                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 01/08/95                                                     *
 *                                                                                             *
 *                  Last Update : August 25, 1995 [JLB]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   ScrollClass::AI -- Handles scroll AI processing.                                          *
 *   ScrollClass::ScrollClass -- Constructor for the scroll class object.                      *
 *   ScrollClass::Set_Autoscroll -- Turns autoscrolling on or off.                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "shroudfx.h"
#include "always.h"
#include "clickdbl.h"
#include "clickslip.h"
#include "placementgate.h"

#include "scroll.h"
#include "overlayhost.h"

#include "_command.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "building.h"
#include "buildplan.h"
#include "cell.h"
#include "command.h"
#include "commandeerpick.h"
#include "dbgprint.h"
#include "edgescenery.h"
#include "gametime.h"
#include "globals.h"
#include "liveplay.h"
#include "goptions.h"
#include "house.h"
#include "hud.h"
#include "incdec.h"
#include "init.h"
#include "inline.h"
#include "keyscroll.h"
#include "misc.h"
#include "moveprev.h"
#include "observerzoom.h"
#include "fpscamera.h"
#include "ordermode.h"
#include "zoomview.h"
#include "overtype.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "suprtype.h"
#include "surface.h"
#include "tactical.h"
#include "vidscale.h"
#include "waypoint.h"
#include "win.h"

#include "special.hh"
#include "gamemode.h"
#include "upgradesellorder.h"

#include <algorithm>


// for some reason in wave..
extern FacingType Facing_Between_Points(Point2D const & pt1, Point2D const & pt2);

#define	SCROLL_DELAY	1

CDTimerClass<SystemTimerClass> ScrollClass::Counter;

// Steps from the scroll tables are paced off the clock at this rate, not off the frames drawn.
#define	SCROLL_STEPS_PER_SECOND	60

// Caps what a poll may cover, so a wait on a dialog or a load does not return as one long jump.
#define	MAX_SCROLL_STEPS_PER_POLL	4.0

static unsigned int _LastScrollPollTime = 0;
static double _ScrollFraction = 0.0;

// Sub-pixel parts of a scaled step, which truncation would otherwise drop at every poll.
static double _EdgeScrollRemainder = 0.0;
// Where the right button went down, composite pixels. The scroll drag is measured from it on the screen: the
// press point in view pixels (RightPressPoint) moves under the hand whenever the camera zoom changes.
static Point2D _RightPressScreen(0, 0);
static Point2D _LeftPressScreen(0, 0);
static int _LeftMaxSlipSq = 0;
static double _CoastRemainderX = 0.0;
static double _CoastRemainderY = 0.0;
static KeyScroll::HoldState _KeyScrollState;
static ClickDbl::State _ClickDbl;


// How far a pointer is from where the left button went down, squared, in the window's own pixels: the hand's slip is as
// long at every size the picture is stretched to.
static int Left_Slip_Sq(int x, int y)
{
	POINT from = { _LeftPressScreen.X, _LeftPressScreen.Y };
	POINT to = { x, y };
	Game_Point_To_Window(from);
	Game_Point_To_Window(to);
	return(ClickSlip::Dist_Sq(from.x, from.y, to.x, to.y));
}



static void Scroll_Held_Keys(ScrollClass & scroll, unsigned now_ms, double scroll_fraction, bool is_mouse_down)
{
	if (!GameInFocus || !TacticalActive || Debug_Map || SpecialDialog != SDLG_NONE
		|| IgnoreInput || is_mouse_down || Session.Messages.Is_Edit() || LivePlay::Search_Focused()
		|| (Scen != NULL && Scen->IsInputLocked && !LivePlay::Editing())) {
		_KeyScrollState.Reset();
		return;
	}

	bool const shift_down = Keyboard->Down(KN_LSHIFT);
	bool const ctrl_down = Keyboard->Down(KN_LCTRL);
	bool const alt_down = Keyboard->Down(KN_LALT);

	int dx = 0;
	int dy = 0;
	for (int i = 0; i < HotkeyCommands.Count(); i++) {
		CommandClass const * cmd = HotkeyCommands.Fetch_By_Position(i);
		if (cmd == NULL) {
			continue;
		}
		KeyScroll::Vector const dir = KeyScroll::Direction_For_Command(cmd->Get_Unique_Name());
		if (dir.Dx == 0 && dir.Dy == 0) {
			continue;
		}
		unsigned const key = static_cast<unsigned>(HotkeyCommands.Fetch_ID_By_Position(i));
		if (Keyboard->Down(static_cast<KeyNumType>(key))
			&& KeyScroll::Modifiers_Match(key, WWKEY_SHIFT_BIT, WWKEY_CTRL_BIT, WWKEY_ALT_BIT, shift_down, ctrl_down, alt_down)) {
			dx += dir.Dx;
			dy += dir.Dy;
		}
	}

	FacingType const facing = KeyScroll::Facing_From_Vector(dx, dy);
	int distance = KeyScroll::Step_Distance(
		_KeyScrollState,
		facing != FACING_NONE,
		now_ms,
		scroll_fraction,
		Options.ScrollRate,
		(Rule != NULL) ? Rule->ScrollMultiplier : 1.0,
		Camera_Zoom());
	if (facing != FACING_NONE && distance > 0) {
		scroll.Scroll_Map(facing, distance, true);
	}
}


/***********************************************************************************************
 * ScrollClass::ScrollClass -- Constructor for the scroll class object.                        *
 *                                                                                             *
 *    This is the constructor for the scroll class object.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ScrollClass::ScrollClass(void) :
	Inertia(0),
	IsCoastScrollAllowed(false),
	RightPressPoint(0,0),
	IsDragOperation(false),
	IsEdgeScrollAllowed(true),
	IsMouseDown(false)
{
	//Counter = SCROLL_DELAY;
}


/// <summary>
/// Lists the members the scroll handler holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void ScrollClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	// Counter -- it paces the inertia ramp off the system clock, so a saved value would carry the
	// time of the save into the loaded game.
	// Inertia -- the state of a drag on the tactical map, which no held button survives to
	// continue.
	// IsCoastScrollAllowed
	// RightPressPoint
	// IsDragOperation
	stream.Serialize(IsEdgeScrollAllowed);
	// IsMouseDown -- likewise the drag state, which no held button survives to continue.
}


/***********************************************************************************************
 * ScrollClass::AI -- Handles scroll AI processing.                                            *
 *                                                                                             *
 *    This routine is called on every input poll for purposes of input processing.             *
 *                                                                                             *
 * INPUT:   input    -- Reference to the keyboard/mouse event that just occurred.              *
 *                                                                                             *
 *          x,y      -- The mouse coordinates.                                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/10/1995 JLB : Created.                                                                 *
 *   08/10/1995 JLB : Revamped for free smooth scrolling.                                      *
 *   08/25/1995 JLB : Handles new scrolling option.                                            *
 *=============================================================================================*/
#define	EVA_WIDTH		80
void ScrollClass::AI(KeyNumType &input, Point2D const & xy)
{
	/*
	 * Edge scrolling is paced by the wall clock and hover follows the real mouse, so a
	 * checksummed benchmark run keeps the camera where the scenario put it.
	 */
	if (!Spawner_Frame_Checksum() && !Spawner_Background()) {
		Scroll_AI();
	}
	BASECLASS::AI(input, xy);
}


// An object picked over the apron must stand inside the play area and be drawn there.
static bool Object_Shown_Past_Edge(ObjectClass * object)
{
	TechnoClass * techno = Dynamic_Cast<TechnoClass *>(object);
	if (techno != NULL && techno->Visual_Character() == VISUAL_HIDDEN) {
		return(false);
	}

	// Raised ground below the bottom edge is playable although the flat test drops it.
	Coord const center = object->Center_Coord();
	if (!Map.In_Local_Radar(center) && !Map.In_Local_Radar(center.As_Cell(), true)) {
		return(false);
	}
	if (MainWindow != NULL && Map.Is_Shrouded_Apparent(center)) {
		return(false);
	}

	if (object->RTTI == RTTI_BUILDING) {
		BuildingClass * building = (BuildingClass *)object;
		if (building->Class->IsInvisibleInGame || (Scen->Special.IsFogOfWar && building->IsFogged)) {
			return(false);
		}
	} else if (Scen->Special.IsFogOfWar && MainWindow != NULL && Map.Is_Fogged_Apparent(center)) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Determines what lies underneath a point on the tactical view.
/// This routine is used by the mouse handling before it can decide on an action. Enemy
/// objects the player is not meant to see -- cloaked units and invisible types -- are not
/// reported, and neither is anything hidden behind shroud or fog.
/// </summary>
/// <param name="point">The mouse position, relative to the tactical view.</param>
/// <param name="cell">Receives the cell that lies under the point.</param>
/// <param name="coord">Receives the coordinate that lies under the point.</param>
/// <param name="object">Receives the object under the point, or NULL if there is none.</param>
/// <param name="fog">Receives whether the spot is covered by fog of war.</param>
/// <param name="shadow">Receives whether the spot is covered by shroud.</param>
/// <returns>bool; Does the point lie over the map?</returns>
bool ScrollClass::Resolve_Point(Point2D const & point, Cell & cell, Coord & coord, ObjectClass * & object, bool & fog, bool & shadow)
{
	object = NULL;
	cell = CELL_NONE;
	coord = COORD_NONE;
	fog = false;
	shadow = false;

	if (point.X < 0 || point.Y < 0) {
		return(false);
	}

	cell = (TacticalMap != NULL) ? TacticalMap->Pixel_To_Cell(point + TacticalRect.TopLeft) : CELL_NONE;
	coord = (TacticalMap != NULL) ? TacticalMap->Pixel_To_Coord(point + TacticalRect.TopLeft) : COORD_NONE;

	/*
	 * The map outside the playable area is drawn under the soft edge's shroud, or as land beyond the edge, but is
	 * not part of the play: its ground cannot be selected, targeted or ordered to. An object on the map whose art
	 * reaches over it can still be picked there.
	 */
	bool apron = cell != CELL_NONE && !Map.In_Playable_Radar(cell) && (ShroudFX_Is_Apron(cell) || EdgeScenery::Shows(cell));

	if (apron) {
		object = (TacticalMap != NULL && Map.In_Radar(coord)) ? TacticalMap->Get_Selectable_Object(point) : NULL;
		if (object == NULL || !Object_Shown_Past_Edge(object)) {
			object = NULL;
			return(false);
		}
		return(true);
	}

	if (TacticalMap != NULL && Map.In_Radar(coord)) {
		Coord coord_height_adjusted = Coord(cell, Map.Get_Height_GL(Coord(cell)));

		shadow = Map.Is_Shrouded_Apparent(coord_height_adjusted) && MainWindow != NULL;
		fog = false;

		if (Scen->Special.IsFogOfWar) {
			BuildingClass* building = Map[coord_height_adjusted].Cell_Building();
			if (building != NULL) {
				fog = building->IsFogged;
			} else {
				fog = Map.Is_Fogged_Apparent(coord_height_adjusted) && MainWindow != NULL;
			}
		}

		/*
		**	Determine the object that the mouse is currently over.
		*/
		if (!shadow && !fog) {
			object = TacticalMap->Get_Selectable_Object(point);

			TechnoClass * techno = Dynamic_Cast<TechnoClass *>(object);
			if (techno != NULL) {
				if (techno->Visual_Character() == VISUAL_HIDDEN) {
					object = NULL;
				}
			}

			if (object != NULL && object->RTTI == RTTI_BUILDING) {
				BuildingClass * building = (BuildingClass *)object;

				if (building->Visual_Character() == VISUAL_HIDDEN || building->Class->IsInvisibleInGame) {
					object = NULL;
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines what a left click at this spot would do.
/// This routine decides both the shape of the mouse cursor and what the click will actually
/// perform. When something is selected, the answer comes from the selected object. Otherwise
/// it reflects whichever special mode the map has been put into -- repair, sell, power,
/// waypoint or super weapon targeting -- and falls back to plain selection.
/// </summary>
/// <param name="cell">The cell the mouse is currently over.</param>
/// <param name="object">The object the mouse is over, or NULL if there is none.</param>
/// <param name="check_fog">Should the action be limited by what the fog of war hides?</param>
/// <returns>Returns with the action that a left click would perform.</returns>
ActionType ScrollClass::What_Action(Cell const & cell, ObjectClass * object, bool check_fog)
{
	ActionType action = ACTION_NONE;

	/*
	**	If there is a currently selected object, then the action to perform if
	**	the left mouse button were clicked must be determined.
	*/
	if (CurrentObject.Count()) {
		if (object != NULL) {
			ObjectClass * lead = Best_Selected_Object();
			action = lead->What_Action(object);
			bool const force_move = (Keyboard->Down(Options.KeyForceMove1) || Keyboard->Down(Options.KeyForceMove2) || Hud_Force_Move()) && Order_Mode() == ORDER_MODE_NONE;
			if (CommandeerPick::Can_Promote_Squad_Action(action, object->Owner() == lead->Owner(), lead->RTTI == RTTI_AIRCRAFT, force_move)) {
				for (int index = 0; index < CurrentObject.Count(); index++) {
					ActionType other = CurrentObject[index]->What_Action(object);
					if (CommandeerPick::Is_Promoted_Squad_Action(other)) {
						action = other;
						break;
					}
				}
			}
			// No attacking, capturing or entering another player's things during a truce (gamemode.h).
			if (GameModes::Truce_Between(lead->Owner_HouseClass(), object)) {
				action = ACTION_NONE;
			}
		} else {
			action = Best_Selected_Object()->What_Action(cell, check_fog);
		}

	} else {

		bool visible = true;
		TechnoClass const * techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)object);

		if (techno != NULL && techno->Visual_Character() == VISUAL_HIDDEN) {
			visible = false;
		}

		if (object != NULL && object->RTTI == RTTI_BUILDING) {
			BuildingClass * building = (BuildingClass *)object;

			if (building->Visual_Character() == VISUAL_HIDDEN) {
				visible = false;
			}
		}

		if (visible && object != NULL && object->Class_Of() != NULL && object->Class_Of()->IsSelectable && (object->RTTI != RTTI_BUILDING || !((BuildingClass *)object)->IsFogged) && (techno == NULL || !techno->IsALoaner)) {
			action = ACTION_SELECT;
		}

		if (Map.IsRepairMode) {
			if (object != NULL && object->Owner_HouseClass() != NULL && object->Owner_HouseClass()->Is_Player_Control() && object->Can_Repair()) {
				action = ACTION_REPAIR;
			} else {
				action = ACTION_NO_REPAIR;
			}
		}

		if (Map.IsPowerMode) {
			action = ACTION_NO_TOGGLE_POWER;
			if (object != NULL && object->Owner_HouseClass() != NULL && object->Owner_HouseClass()->Is_Player_Control() && object->RTTI == RTTI_BUILDING && object->Class_Of()->IsSelectable && !object->Considered_Vehicle()) {
				BuildingClass * bld = (BuildingClass *)object;
				if (bld->Owner_May_Toggle_Power()) {
					action = ACTION_TOGGLE_POWER;
				}
			}
		}

		WaypointClass * waypoint = PlayerPtr->Waypoint_At(cell);
		if (Map.IsWaypointMode) {

			bool shiftdown = Keyboard->Down(Options.KeySelect1) || Keyboard->Down(Options.KeySelect2);
			PathType path = PATH_NONE;
			char waypoint_id;

			if (waypoint != NULL) {
				PlayerPtr->Fetch_Waypoint_Data(waypoint, path, waypoint_id);
			}

			/*
			 * Dragging a waypoint takes priority. Otherwise, a plain click on an earlier
			 * waypoint of the selected path loops it back there, Shift or any other
			 * waypoint picks one up, and an empty cell places a new waypoint if possible.
			 */
			if (Map.DraggedWaypoint != NULL) {
				action = ACTION_DRAG_WAYPOINT;

			} else if (!shiftdown && waypoint != NULL && path == PlayerPtr->SelectedPath &&
					PlayerPtr->Can_Add_Waypoint_To_Path() && PlayerPtr->Paths[path]->Get_Next_Waypoint(waypoint) != NULL) {
				action = ACTION_LOOP_WAYPOINT_PATH;

			} else if (waypoint != NULL) {
				action = ACTION_SELECT_WAYPOINT;

			} else if (PlayerPtr->SelectedPath != PATH_NONE && PlayerPtr->Can_Add_Waypoint_To_Path() && Map.In_Local_Radar(cell)) {
				action = ACTION_PLACE_WAYPOINT;

			} else {
				action = ACTION_NO_PLACE_WAYPOINT;
			}
		}

		if (Map.IsSellMode) {
			if (object != NULL && object->Owner_HouseClass() != NULL && object->Owner_HouseClass()->Is_Player_Control() && object->Can_Demolish()) {
				if (object->RTTI == RTTI_BUILDING) {
					if (object->Considered_Vehicle()) {
						action = ACTION_NO_SELL;
					} else {
						action = ACTION_SELL;
					}
				} else {
					action = ACTION_SELL_UNIT;
				}
			} else {

				/*
				**	Check to see if the cursor is over an owned wall.
				*/
				Coord coord = cell;
				coord.Z = Map.Get_Height_GL(coord);
				int upgrade_slot = -1;
				if (UpgradeSell::Under_Mouse(upgrade_slot) != NULL) {
					// A tower weapon drawn above its own cell: the click sells that one upgrade (upgradesell.h).
					action = ACTION_SELL;
				} else if (!Map.Is_Shrouded_Apparent(coord) && !Map.Is_Fogged_Apparent(coord) &&
					Map[cell].Overlay != OVERLAY_NONE &&
					OverlayTypes[Map[cell].Overlay]->IsWall &&
					Map[cell].Owner != HOUSE_NONE && Houses[Map[cell].Owner]->Is_Player_Control()) {
					action = ACTION_SELL;
				} else {
					action = ACTION_NO_SELL;
				}
			}
		}

		if (Map.IsTargettingMode != SUPER_NONE) {
			ActionType super_action = SuperWeaponTypes[Map.IsTargettingMode]->What_Action(cell, object);
			if (super_action != ACTION_NONE) {
				action = super_action;
			}
		}

		if (action == ACTION_NONE && waypoint != NULL) {
			action = ACTION_ENTER_WAYPOINT_MODE;
		}

		if (Map.PendingObject != NULL) {
			action = ACTION_NONE;
		}
	}

	return(action);
}


/// <summary>
/// Handles scrolling the map when the mouse rests against a screen edge.
/// The direction is taken from where the cursor sits, biased toward the cardinal directions
/// so that the corners are not too easy to hit by accident. The cursor is set to the matching
/// scroll arrow, or its barred version when the map cannot travel that way. Scrolling gathers
/// speed the longer the cursor is held at the edge and coasts back down once it leaves.
/// </summary>
/// <param name="point">The current mouse position, relative to the tactical view.</param>
void ScrollClass::Scroll_Edge(Point2D const & point)
{
	/*
	 * If mouse is down, then don't allow edge scrolling of the tactical map.
	 */
	// A wall drag keeps the button down and still scrolls (buildplan.h).
	if (IsMouseDown != true || BuildPlan::Is_Dragging()) {
		/*
		**	Special check to not scroll within the special no-scroll regions.
		*/
		bool noscroll = false;

		if (!noscroll) {
			Point2D p = TacticalRect.Top_Left() + point;
			int x = p.X;
			int y = p.Y;
			int w = (CompositeSurface->Get_Width()+SidebarSurface->Get_Width()) - 1;
			int h = CompositeSurface->Get_Height() - 1;

			bool at_screen_edge = (y <= 0 || x == 0 || x >= w || y >= h);

			bool player_scrolled=false;

			static 	DirType	dir;
			static 	Dir256	direction;

			/*
			**	Verify that the mouse is over a scroll region.
			*/
			if (Inertia || at_screen_edge) {
				if (at_screen_edge) {

					player_scrolled=true;

					int width = VideoModeWidth;
					int height = VideoModeHeight;

					static double wratio = 0.16;
					static double hratio = 0.21;

					/*
					**	Adjust the mouse coordinates to emphasize the
					**	cardinal directions over the diagonals.
					*/
					int altx = x;
					if (altx < width * wratio) {
						altx = 0;
					} else if (altx > width * (1.0 - wratio)) {
						altx = width - 1;
					} else {
						altx = width / 2;
					}

					int alty = y;
					if (alty < height * hratio) {
						alty = 0;
					} else if (alty > height * (1.0 - hratio)) {
						alty = height - 1;
					} else {
						alty = height / 2;
					}

					dir = Direction(Point2D((VisibleRect.Width/2), (VisibleRect.Height/2)), Point2D(altx, alty));
					direction = dir.As_Dir256();
				}

				int control = Dir_Facing(direction);

				/*
				**	The mouse is over a scroll region so set the mouse shape accordingly if the map
				**	can be scrolled in the direction indicated.
				*/
				static int _rate[9] = {
					0x00E0*2,
					0x00C0*2,
					0x00A0*2,
					0x0080*2,
					0x0060*2,
					0x0040*2,
					0x0020*2,
					0x0010*2,
					0x0008*2
				};

				int rate = 8-Inertia;

				if (rate < Options.ScrollRate+1) {
					rate = Options.ScrollRate+1;
					Inertia = 8-rate;
				}

				/*
				**	Increase the scroll rate if the mouse button is held down.
				*/
				if (Keyboard->Down(KN_RMOUSE)) {
					rate = std::clamp(rate+1, 4, (int)(sizeof(_rate)/sizeof(_rate[0]))-1);
				}

				/*
				**	If options indicate that scrolling should be forced to
				**	one of the 8 facings, then adjust the direction value
				**	accordingly.
				*/
				FacingType facing = Dir_Facing(direction);

				int distance = 1;

				if (!Scroll_Map(facing, distance, false)) {
					Override_Mouse_Shape((MouseType)(MOUSE_NO_N+control), false);
				} else {
					Override_Mouse_Shape((MouseType)(MOUSE_N+control), false);

					int step = int(_rate[rate] * Rule->ScrollMultiplier);
					// A zoomed view keeps the speed the picture moves on screen.
					double scaled = step * _ScrollFraction / Camera_Zoom() + _EdgeScrollRemainder;
					distance = int(scaled);
					_EdgeScrollRemainder = scaled - distance;
					Scroll_Map(facing, distance, true);

					if (Counter == 0 && player_scrolled) {
						Counter = SCROLL_DELAY;
						Inertia++;
					}
				}
			}
			if (!player_scrolled) {
				if (!Counter) {
					Inertia--;
					if (Inertia<0) Inertia++;
					Counter = SCROLL_DELAY;
				}
			}
		}
	}
}


/// <summary>Handles the mouse tracking for the tactical map.
/// This routine is called on every input poll. It feeds the current mouse position to the map as
/// a held drag, a coast scroll, or a plain hover that keeps the action cursor up to date, and
/// lets the map scroll when the cursor rests against a screen edge.</summary>
void ScrollClass::Scroll_AI(void)
{
	unsigned int now = Get_Game_Time();
	_ScrollFraction = 0.0;
	if (_LastScrollPollTime != 0) {
		_ScrollFraction = std::min((now - _LastScrollPollTime) * (SCROLL_STEPS_PER_SECOND / 1000.0), MAX_SCROLL_STEPS_PER_POLL);
	}
	_LastScrollPollTime = now;

	// While FPS perspective view is active, suppress tactical hover, edge scrolling, and RTS key scrolling.
	if (FpsCamera::Active()) {
		_KeyScrollState.Reset();
		HoverObject = NULL;
		return;
	}

	// An overlay that has the mouse also has the screen edge, so neither scrolling nor hover orders run; nor while a
	// HUD wheel is open.
	if (Overlay_Is_Active() || Hud_Wheel_Is_Open()) {
		_KeyScrollState.Reset();
		return;
	}
	// The pointer often rests on the map editor's bar, so there the scroll keys and a drag begun on the map go on.
	bool const over_live_play = (!IgnoreInput || LivePlay::Active()) && LivePlay::Over_Panel(MouseCursor->Get_Mouse_Point());
	if (over_live_play && !IsMouseDown) {
		HoverObject = NULL;
		Scroll_Held_Keys(*this, now, _ScrollFraction, IsMouseDown);
		return;
	}
	if (!IgnoreInput && !over_live_play && Hud_Panel_At(MouseCursor->Get_Mouse_Point())) {
		_KeyScrollState.Reset();
		HoverObject = NULL;
		return;
	}

	if (!IgnoreInput) {
		Point2D tacti = TacticalRect.Top_Left();
		Point2D mouse = MouseCursor->Get_Mouse_Point();
		Point2D point = mouse - tacti;
		Point2D view_point = Observer_Zoom_Screen_To_View(mouse) - tacti;	// Hover over a zoomed observer view.

		if (IsMouseDown == true) {
			_KeyScrollState.Reset();
			// The press was taken in view pixels, so the drag is too, or zoom would make it jump.
			Point2D const drag_point = Observer_Zoom_Screen_To_View_Any(mouse) - tacti;
			// Once a move preview shows (moveprev.h), the pointer moves the preview: no band box, no scroll.
			if (!MovePreview::Showing()) {
				if (Keyboard->Down(KN_LMOUSE)) {
					_LeftMaxSlipSq = std::max(_LeftMaxSlipSq, Left_Slip_Sq(mouse.X, mouse.Y));
					Map.Mouse_Left_Held(drag_point);

					// A wall drag scrolls the map at the screen edge, as the pointer does with no button down (buildplan.h).
					if (BuildPlan::Is_Dragging() && IsEdgeScrollAllowed && !Options.DisableEdgeScrolling && !Debug_Map) {
						Scroll_Edge(point);
					}
				} else if (Keyboard->Down(KN_RMOUSE)) {
					Map.Scroll_Coast(drag_point);
				}
			}
			if (MovePreview::Pending()) {
				Cell cell;
				Coord coord;
				ObjectClass * object = NULL;
				bool fog = false;
				bool shadow = false;
				if (!Resolve_Point(view_point, cell, coord, object, fog, shadow)) {
					cell = CELL_NONE;
					object = NULL;
				}
				MovePreview::Held(cell, object, IsRubberBand || IsDragOperation);
			}
			return;
		} else {
			Cell			cell;						/// cell click happened over
			Coord			coord;						/// coord click happened over
			ObjectClass *	object /*= 0*/;				// what object is in the cell
			bool			fog;						/// is the cell in fog or not
			bool			shadow;						// is the cell in shadow or not
			if (LivePlay::Using_Tool()) {
				// The tool draws its own mark on the ground; the pointer promises no order.
				HoverObject = Resolve_Point(view_point, cell, coord, object, fog, shadow) ? object : NULL;
				Set_Default_Mouse(MOUSE_NORMAL, false);
			} else if (Resolve_Point(view_point, cell, coord, object, fog, shadow)) {
				HoverObject = object;
				Map.Mouse_Left_Up(cell, shadow, object, What_Action(cell, object, true));
			} else {
				HoverObject = NULL;
				// A click does nothing where no map lies under the pointer, so the last order cursor must not stay up.
				if (Tactical_Screen_Rect().Is_Point_Within(mouse)) {
					Set_Default_Mouse(MOUSE_NORMAL, false);
				}
			}
			if (IsEdgeScrollAllowed && !Options.DisableEdgeScrolling && !Debug_Map) {
				Scroll_Edge(point);
			}
			Scroll_Held_Keys(*this, now, _ScrollFraction, IsMouseDown);
		}
	} else {
		_KeyScrollState.Reset();
	}
}


/// <summary>
/// Is the tactical map currently in motion?
/// This routine is used to hold off work that would fight with a scroll already under way. A
/// drag operation counts as scrolling just as much as actual map movement does.
/// </summary>
/// <returns>bool; Is the map moving or being dragged about?</returns>
bool ScrollClass::Is_Scrolling(void) const
{
	if (IsMouseDown || IgnoreInput) {
		return(true);
	}
	if (TacticalMap != NULL && TacticalMap->MoveSpeed != 0) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Handles the mouse messages that drive the tactical map.
/// This routine is called from the main window procedure. It turns raw button presses and
/// releases into tactical map actions, and takes and releases the mouse capture so that a
/// drag survives the cursor leaving the window. Messages arriving while the game is not
/// running, or while input is being ignored, are quietly dropped.
/// </summary>
void ScrollClass::Message_Handler(HWND hwnd, UINT & message, WPARAM & wParam, LPARAM & lParam)
{
	// Capture loss or modal cancellation must always drop an in-flight drag, even if a dialog
	// opened or TacticalActive/IgnoreInput flipped before the message arrived.
	if (message == WM_CANCELMODE || (message == WM_CAPTURECHANGED && ((HWND)lParam) != MainWindow)) {
		FpsCamera::Handle_Capture_Lost();
		_ClickDbl.Capture_Lost(message == WM_CANCELMODE, message == WM_CAPTURECHANGED && ((HWND)lParam) != NULL, IsMouseDown);
		_LeftMaxSlipSq = 0;
		if (IsMouseDown || IsDragOperation || IsCoastScrollAllowed || IsRubberBand || IsTentative || DraggedWaypoint != NULL) {
			Abort_Drag_Select();
		}
		return;
	}

	if (!TacticalActive) {
		_ClickDbl.Clear();
		return;
	}

	if (!ScenarioActive && !Debug_Map) {
		return;
	}

	if (!GameActive) {
		return;
	}

	if (TacticalMap == NULL) {
		return;
	}

	if (MouseCursor == NULL) {
		return;
	}

	if (SpecialDialog != SDLG_NONE) {
		_ClickDbl.Clear();
		return;
	}

	if (IgnoreInput && message != WM_CAPTURECHANGED) {
		_ClickDbl.Clear();
		return;
	}

	// While FPS perspective view is active, route mouse drag-look to FpsCamera and block RTS orders.
	if (FpsCamera::Active()) {
		UINT fps_msg = message;
		if (fps_msg == WM_LBUTTONDBLCLK) fps_msg = WM_LBUTTONDOWN;
		else if (fps_msg == WM_RBUTTONDBLCLK) fps_msg = WM_RBUTTONDOWN;
		if (fps_msg == WM_LBUTTONDOWN || fps_msg == WM_RBUTTONDOWN
			|| fps_msg == WM_LBUTTONUP || fps_msg == WM_RBUTTONUP || fps_msg == WM_MOUSEMOVE) {
			POINTS pts = MAKEPOINTS(lParam);
			FpsCamera::Handle_Mouse_Message(fps_msg, pts.x, pts.y, 0);
		}
		return;
	}

	UINT msg = message;
	if (msg == WM_LBUTTONDBLCLK) {
		if (_ClickDbl.Resolve_Double_Click(true, Map.Click_Mode_Active()) != ClickDbl::Action::Translate_Left_Down) {
			return;
		}
		msg = WM_LBUTTONDOWN;
	} else if (msg == WM_RBUTTONDBLCLK) {
		if (_ClickDbl.Resolve_Double_Click(false, Map.Click_Mode_Active()) != ClickDbl::Action::Translate_Right_Down) {
			return;
		}
		msg = WM_RBUTTONDOWN;
	}

	if (Overlay_Is_Active() && (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)) {
		if (msg == WM_LBUTTONDOWN) _ClickDbl.Record_Left_Press(false);
		else _ClickDbl.Record_Right_Press(false);
		return;
	}

	// With a tool of the map editor in hand the left button is the tool's (liveplay.h). The right one still drags the view,
	// and a click with it that was no drag puts the tool away instead of giving an order.
	if (LivePlay::Using_Tool()) {
		if (msg == WM_LBUTTONDOWN) {
			_ClickDbl.Record_Left_Press(false);
			if (IsMouseDown) Abort_Drag_Select();	// The right button is held, and neither release may give an order.
			return;
		}
		if (msg == WM_RBUTTONUP && IsMouseDown && !IsDragOperation) {
			Abort_Drag_Select();
			IsMouseDown = false;
			ReleaseCapture();
			MovePreview::Release();
			LivePlay::Drop_Tool();
			return;
		}
	}

	// A press that belongs to an open HUD wheel is the wheel's; it reaches the wheel through the input queue.
	if ((msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)
		&& Hud_Wheel_Takes_Press(Point2D(MAKEPOINTS(lParam).x, MAKEPOINTS(lParam).y), msg == WM_LBUTTONDOWN)) {
		if (msg == WM_LBUTTONDOWN) _ClickDbl.Record_Left_Press(false);
		else _ClickDbl.Record_Right_Press(false);
		return;
	}

	// A press or release over any clickable HUD panel (PASSENGERS popup, support powers, etc.) belongs to the HUD, never the map.
	// Only a selection box begun on the map may end over the map editor's bar.
	if ((msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP)
		&& Hud_Panel_At(Point2D(MAKEPOINTS(lParam).x, MAKEPOINTS(lParam).y))
		&& !(msg == WM_LBUTTONUP && IsMouseDown && IsRubberBand && LivePlay::Over_Panel(Point2D(MAKEPOINTS(lParam).x, MAKEPOINTS(lParam).y)))) {
		if (msg == WM_LBUTTONDOWN) _ClickDbl.Record_Left_Press(false);
		else if (msg == WM_RBUTTONDOWN) _ClickDbl.Record_Right_Press(false);
		if (IsMouseDown && (msg == WM_LBUTTONUP || msg == WM_RBUTTONUP)) {
			Abort_Drag_Select();
			IsMouseDown = false;
			ReleaseCapture();
			MovePreview::Release();
		}
		return;
	}

	// While a super weapon is aimed, a press on a power card is the card's alone: the weapon is never fired at the ground under it.
	if (msg == WM_LBUTTONDOWN && Map.IsTargettingMode != SUPER_NONE
		&& Hud_Super_Card_At(Point2D(MAKEPOINTS(lParam).x, MAKEPOINTS(lParam).y))) {
		_ClickDbl.Record_Left_Press(false);
		return;
	}

	Cell			cell;						/// cell click happened over
	Coord			coord;						/// coord click happened over
	ObjectClass *	object;						// what object is in the cell
	bool			fog;						/// is the cell in fog or not
	bool			shadow;						// is the cell in shadow or not
	Point2D			point;						/// click position relative to the tactical view

	switch (msg) {

		case WM_LBUTTONDOWN:
			if (IsMouseDown == false) {
				_ClickDbl.Record_Left_Press(false);

				POINTS pts = MAKEPOINTS(lParam);
				point = Observer_Zoom_Screen_To_View(Point2D(pts.x, pts.y)) - TacticalRect.Top_Left();

				if (Resolve_Point(point, cell, coord, object, fog, shadow)) {
					_ClickDbl.Record_Left_Press(!Map.Click_Mode_Active());
					_LeftPressScreen = Point2D(pts.x, pts.y);
					_LeftMaxSlipSq = 0;
					Map.Mouse_Left_Up(cell, shadow, object, What_Action(cell, object, true));
					Map.Mouse_Left_Press(point);
					SetCapture(MainWindow);
					IsMouseDown = true;
					MovePreview::Press(point, cell, object, true);
				}
			} else {
				_ClickDbl.Clear();
				if (MovePreview::Other_Button()) {
					Abort_Drag_Select();	// The other button drops a held group move: neither release gives an order.
				}
			}
			break;

		case WM_LBUTTONUP:
			if (IsMouseDown == true) {

				POINTS pts = MAKEPOINTS(lParam);
				point = Observer_Zoom_Screen_To_View(Point2D(pts.x, pts.y)) - TacticalRect.Top_Left();

				// A placement released outside the tactical view is not taken; the cell under the pointer is not on the map.
				// Nor is a super weapon's shot released over a power card, which hides its target.
				Rect const trect = Tactical_Screen_Rect();
				if (PlacementGate::Should_Reject_Screen_Release(Map.PendingObjectPtr != NULL, pts.x, pts.y, trect.X, trect.Y, trect.Width, trect.Height)
					|| (Map.IsTargettingMode != SUPER_NONE && Hud_Super_Card_At(Point2D(pts.x, pts.y)))) {
					IsMouseDown = false;
					ReleaseCapture();
					MovePreview::Release();
					break;
				}

				_LeftMaxSlipSq = std::max(_LeftMaxSlipSq, Left_Slip_Sq(pts.x, pts.y));
				Map.Set_Left_Click_Slip_Sq(_LeftMaxSlipSq);
				Resolve_Point(point, cell, coord, object, fog, shadow);
				Map.Mouse_Left_Release(coord, cell, object, What_Action(cell, object, false));
				_LeftMaxSlipSq = 0;
				IsMouseDown = false;
				ReleaseCapture();
				MovePreview::Release();
			}
			break;

		case WM_RBUTTONDOWN:
			if (IsMouseDown == false) {
				_ClickDbl.Record_Right_Press(false);

				POINTS pts = MAKEPOINTS(lParam);
				point = Observer_Zoom_Screen_To_View(Point2D(pts.x, pts.y)) - TacticalRect.Top_Left();

				// A tool of the map editor is put away on the land beyond the map's edge, too.
				if (Resolve_Point(point, cell, coord, object, fog, shadow)
					|| (LivePlay::Using_Tool() && Tactical_Screen_Rect().Is_Point_Within(Point2D(pts.x, pts.y)))) {
					_ClickDbl.Record_Right_Press(!Map.Click_Mode_Active() && !LivePlay::Using_Tool());
					Map.Mouse_Right_Press(point);
					_RightPressScreen = Point2D(pts.x, pts.y);
					SetCapture(MainWindow);
					IsMouseDown = true;
					if (!LivePlay::Using_Tool()) {
						MovePreview::Press(point, cell, object, false);
					}
				}
			} else {
				_ClickDbl.Clear();
				if (MovePreview::Other_Button()) {
					Abort_Drag_Select();	// The other button drops a held group move: neither release gives an order.
				}
			}
			break;

		case WM_RBUTTONUP:
			if (IsMouseDown == true) {
				/*
				**	Modern click scheme: a right click that was not a scroll drag, with no placement
				**	or targeting mode for it to cancel, gives the selection its order where the
				**	mouse is. Worked out before the release clears the drag.
				*/
				bool const order = Options.ClickScheme == OptionsClass::CLICK_SCHEME_MODERN && !Debug_Map && !IsDragOperation && !Map.Click_Mode_Active();

				Map.Mouse_Right_Release(point);
				BASECLASS::Abort_Drag_Select();
				IsMouseDown = false;
				ReleaseCapture();

				if (order) {
					POINTS pts = MAKEPOINTS(lParam);
					point = Observer_Zoom_Screen_To_View(Point2D(pts.x, pts.y)) - TacticalRect.Top_Left();
					if (Resolve_Point(point, cell, coord, object, fog, shadow)) {
						Map.Mouse_Right_Order(coord, cell, object, What_Action(cell, object, false));
					}
				}
				MovePreview::Release();
			}
			break;

		case WM_CAPTURECHANGED:
			if (((HWND)lParam) != MainWindow && IsMouseDown == true) {
				Abort_Drag_Select();
			}
			break;
	}
}


/// <summary>
/// Handles coast scrolling while the right mouse button is dragged.
/// Once the mouse has travelled far enough from the press point to count as a drag rather
/// than a click, the map scrolls away from that point at a speed set by how far the mouse has
/// been pulled and by the player's scroll method and rate options. The cursor is updated to
/// show which directions the map can still travel in. Starting a coast scroll cancels any
/// rubber band selection that was under way.
/// </summary>
/// <param name="point">The current mouse position, relative to the tactical view.</param>
void ScrollClass::Scroll_Coast(Point2D const & point)
{
	if (!GameActive) {
		return;
	}

	if (!TacticalActive && !Debug_Map) {
		return;
	}

	// The pull is the hand's travel on the screen at the zoom shown now, whatever the zoom did since the press.
	Point2D const mouse = (MouseCursor != NULL) ? MouseCursor->Get_Mouse_Point() : _RightPressScreen;
	Point2D const pull(ZoomView::Drag_Pull(_RightPressScreen.X, mouse.X, Camera_Zoom()), ZoomView::Drag_Pull(_RightPressScreen.Y, mouse.Y, Camera_Zoom()));

	if (!IsDragOperation) {
		if (abs(pull.X) > GetSystemMetrics(SM_CXDRAG) * 2
		||	abs(pull.Y) > GetSystemMetrics(SM_CYDRAG) * 2) {
			IsDragOperation = true;
		}
	}

	if (IsDragOperation) {

		if (!IsCoastScrollAllowed) {
			/*
			**	If rubber band mode is in progress, then don't allow scrolling of the tactical map.
			*/
			if (IsRubberBand) {
				Mouse_Right_Release(Point2D(-1,-1));
			} else {
				IsCoastScrollAllowed = true;
			}
		}

		if (IsCoastScrollAllowed) {

			int posx = pull.X;
			int posy = pull.Y;

			static FacingType _facing[FACING_COUNT+1] = {
				FACING_NONE,
				FACING_NE,
				FACING_E,
				FACING_SE,
				FACING_S,
				FACING_SW,
				FACING_W,
				FACING_NW,
				FACING_COUNT
			};

			FacingType face = Facing_Between_Points(Point2D(0, 0), pull);
			if (face != _facing[0]) {
				_facing[0] = face;
			}

			int distx = 0;
			int disty = 0;

			switch (Options.Get_Scroll_Method()) {

				case 0: {
					// This offset stands until the hand moves; the methods below warp the
					// pointer back and so consume it once.
					int stepx = abs(int((double)posx * (1.0 / (double)(Options.ScrollRate + 1))));
					int stepy = abs(int((double)posy * (1.0 / (double)(Options.ScrollRate + 1))));

					double scaledx = stepx * _ScrollFraction + _CoastRemainderX;
					double scaledy = stepy * _ScrollFraction + _CoastRemainderY;
					distx = int(scaledx);
					disty = int(scaledy);
					_CoastRemainderX = scaledx - distx;
					_CoastRemainderY = scaledy - disty;
					break;
				}

				case 1:
					distx = abs(int((double)posx * (12.0 / (double)(Options.ScrollRate + 1))));
					disty = abs(int((double)posy * (12.0 / (double)(Options.ScrollRate + 1))));
					if (distx + disty > 0) {
						POINT pt;
						pt.x = _RightPressScreen.X;
						pt.y = _RightPressScreen.Y;
						Game_Point_To_Screen(pt);
						SetCursorPos(pt.x, pt.y);
					}
					break;

				case 2:
					posx = -posx;
					posy = -posy;
					distx = abs(int((double)posx * (12.0 / (double)(Options.ScrollRate + 1))));
					disty = abs(int((double)posy * (12.0 / (double)(Options.ScrollRate + 1))));
					if (distx + disty > 0) {
						POINT pt;
						pt.x = _RightPressScreen.X;
						pt.y = _RightPressScreen.Y;
						Game_Point_To_Screen(pt);
						SetCursorPos(pt.x, pt.y);
					}
					break;
			}

			int index = 0;
			for (int direction = FACING_FIRST; direction < FACING_COUNT; direction += FACING_90) {
				int dist = 1;
				if (!Map.Scroll_Map((FacingType)direction, dist, false)) {
					index |= 1 << (direction / 2);
				}
			}

			if (posx > 0) {
				Map.Scroll_Map(FACING_E, distx, true);
			} else if (posx < 0) {
				Map.Scroll_Map(FACING_W, distx, true);
			}
			if (posy > 0) {
				Map.Scroll_Map(FACING_S, disty, true);
			} else if (posy < 0) {
				Map.Scroll_Map(FACING_N, disty, true);
			}

			static MouseType _mouse[FACING_COUNT*2] = {
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING_N,
				MOUSE_SCROLL_COASTING_E,
				MOUSE_SCROLL_COASTING_NE,
				MOUSE_SCROLL_COASTING_S,
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING_SE,
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING_W,
				MOUSE_SCROLL_COASTING_NW,
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING_SW,
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING,
				MOUSE_SCROLL_COASTING
			};

			Set_Default_Mouse(_mouse[index], true);
		}
	}
}


/// <summary>
/// Handles the right mouse button being released over the tactical map.
/// A release that ends a coast scroll drag merely restores the normal cursor. Otherwise the
/// base class gets the release and treats it as the ordinary deselect click.
/// </summary>
/// <param name="point">The mouse position, relative to the tactical view.</param>
void ScrollClass::Mouse_Right_Release(Point2D const & point)
{
	if (IsDragOperation) {
		Set_Default_Mouse(MOUSE_NORMAL, Map.IsSmall);
		IsDragOperation = false;
		return;
	}
	BASECLASS::Mouse_Right_Release(point);
}


/// <summary>
/// Handles the right mouse button being pressed over the tactical map.
/// The press point is remembered so that Scroll_Coast can measure any subsequent drag against
/// it. The mouse is shown again in case something had hidden it.
/// </summary>
/// <param name="point">The mouse position, relative to the tactical view.</param>
void ScrollClass::Mouse_Right_Press(Point2D const & point)
{
	if (!IgnoreInput) {
		BASECLASS::Mouse_Right_Press(point);
		RightPressPoint = point;
		_RightPressScreen = Observer_Zoom_View_To_Screen(point + TacticalRect.Top_Left());
		IsDragOperation = false;
		Show_Mouse();
	}
}


/// <summary>
/// Aborts any drag operation currently in progress.
/// Besides letting the base class abandon the rubber band, this routine clears the mouse down
/// latch and hands back the mouse capture, so a drag interrupted by another window does not
/// leave the tactical map convinced the button is still held.
/// </summary>
void ScrollClass::Abort_Drag_Select(void)
{
	BASECLASS::Abort_Drag_Select();
	MovePreview::Release();
	_LeftMaxSlipSq = 0;
	if (IsMouseDown) _ClickDbl.Clear();
	IsMouseDown = false;
	IsDragOperation = false;
	IsCoastScrollAllowed = false;
	HWND hwnd = GetCapture();
	if (hwnd == MainWindow) {
		ReleaseCapture();
	}
}
