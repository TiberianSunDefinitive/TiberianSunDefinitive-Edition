/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "keyboard.h"
#include "vector.h"

#include <vector>

class AbstractClass;
class FootClass;
class INIClass;
class ObjectClass;

/*
 * Group move preview (docs/move_preview.md). Holding the order button on open ground with a
 * group selected shows, after HOLD_MS, a flat-coloured ghost of every unit on the cell it will be
 * sent to. While it shows, the pointer moves the preview (no band box, no scroll); releasing gives
 * exactly the shown orders unless a shown cell has become blocked, and the ghosts go at once.
 * Escape or the other mouse button drops the order. [Options] MovePreview turns it off.
 *
 * Where a group goes is worked out by groupmove.h, on the clicking machine only, and sent as one
 * order event per unit, as the stock code did. [General] GroupMoveFormation (Definitive rules)
 * picks the shape-keeping formation over the stock spread. The preview itself is local input and
 * presentation state: nothing of it is saved, sent or read by the simulation.
 */
namespace MovePreview
{

constexpr unsigned HOLD_MS = 300;			// Hold before the preview shows.
constexpr unsigned REPLAN_MS = 250;			// While shown, the cells are worked out again this often (units move).

struct Order
{
	ObjectClass * Object = nullptr;
	FootClass * Unit = nullptr;
	Cell Target;				// The cell the order names.
	Cell Shown;					// Where the unit will head (FootClass::Move_Order), CELL_NONE when it refuses.
	bool Anchor = false;
	bool Follower = false;
	bool Fallback = false;
};

struct Plan
{
	Cell Clicked;
	bool Formation = false;
	std::vector<Order> Orders;	// In the order they are given.
};

/*
 * Works out the orders for movers (the selected units Active_Click spreads, in selection order)
 * to the clicked cell, by the rule [General] GroupMoveFormation picks. Reads the map and the units
 * only.
 */
void Build_Plan(DynamicVectorClass<ObjectClass *> const & movers, Cell const & clicked, Plan & plan);

/*
 * Active_Click: the plan the player saw, if a preview was shown for this cell and these movers and
 * none of its cells has become blocked. False: work it out again.
 */
bool Take_Shown_Plan(DynamicVectorClass<ObjectClass *> const & movers, Cell const & clicked, Plan & plan);

// Input (scroll.cpp). A press on the tactical map; only a group move with the button that gives orders arms the preview.
void Press(Point2D const & view_point, Cell const & cell, ObjectClass * object, bool left_button);
// A group move press is held (shown or not yet). Showing: the preview shows (the drag then neither bands nor scrolls).
bool Pending(void);
bool Showing(void);
// The active preview plan while Showing() is true, else nullptr. Read-only.
Plan const * Active_Plan(void);
// Every input poll while a pending press is held: the cell and object under the pointer (CELL_NONE off the map), and
// whether the drag has become a band box or a scroll, which ends a press not yet shown.
void Held(Cell const & cell, ObjectClass * object, bool dragging);
// The other mouse button went down while one is held: true when that drops a pending order (the caller then ends the press).
bool Other_Button(void);
// The press ended (released, aborted, capture lost): the preview goes.
void Release(void);
bool Keyboard(KeyNumType & input);

// Removes an object that is leaving the game.
void Detach(AbstractClass const * target);

// Tactical::Render, after the world objects and before the interface: the ghosts (GPU world view only).
void Draw_Ghosts(void);

// Bench ([Benchmark] PreviewFrame and the keys below it, viewdiag.cpp): holds a preview without a mouse.
void Bench_Configure(INIClass const & ini);
void Bench_Tick(void);

}	// namespace MovePreview
