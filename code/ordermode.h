/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "keyboard.h"
#include "stance.h"

class CommandClass;
class TechnoClass;


/*
 * The order modes of the command bar, the local player's side (Definitive rules only).
 *
 * "AttackMove" latches a click mode: the next left click on open ground sends the selected
 * armed ground units a patrol to the clicked cell (MISSION_PATROL through the ordinary
 * MEGAMISSION event), so they fight what they meet on the way; the rest of the selection gets
 * the plain order a click there gives. Right click and Escape leave the mode without an order.
 * "HoldGround", "AggressiveStance" and "HoldFire" give the selected armed ground units a stance
 * (stance.h) through STANCE_SET events, or Guard when all of them already have it; Hold ground
 * also stops them first. "ReverseMove" latches like attack-move: the next left click on open
 * ground sends the selected units that can reverse (FootClass::Can_Reverse) a REVERSE_MOVE event
 * to their spread cell, and the rest of the selection the plain order. The latch is local input
 * state, like a held key: it is not saved, not sent and never read by the simulation.
 */
enum OrderModeType {
	ORDER_MODE_NONE,
	ORDER_MODE_ATTACK_MOVE,
	ORDER_MODE_REVERSE_MOVE,
};

class CellClass;
class FootClass;

CommandClass const * Order_Create_Attack_Move_Command(void);
CommandClass const * Order_Create_Hold_Ground_Command(void);
CommandClass const * Order_Create_Aggressive_Command(void);
CommandClass const * Order_Create_Hold_Fire_Command(void);
CommandClass const * Order_Create_Reverse_Move_Command(void);

// Are the order modes offered in this match? Only the Definitive rules have them.
bool Order_Modes_Available(void);

// The latched mode, or ORDER_MODE_NONE. The latch lapses when the selection empties.
OrderModeType Order_Mode(void);
bool Order_Attack_Move(void);
bool Order_Reverse_Move(void);

/*
 * Input hooks. Order_Mode_Cancel is offered every right release and Order_Mode_Keyboard every
 * key; each returns true when it left a mode. Order_Mode_Clear leaves any mode; it is called
 * once a map click has used the latch and when the scenario is cleared.
 */
bool Order_Mode_Cancel(void);
bool Order_Mode_Keyboard(KeyNumType & input);
void Order_Mode_Clear(void);

/*
 * Which of the player's objects take each order: armed ground units and infantry that can
 * move, not engineers, not aircraft. Attack-move also leaves out healers and harvesters,
 * which get the plain order instead.
 */
bool Order_Can_Attack_Move(TechnoClass const * techno);
bool Order_Can_Hold_Ground(TechnoClass const * techno);

// Which of the player's objects take a reverse order: armed Drive and Mech vehicles the rules let reverse.
bool Order_Can_Reverse(TechnoClass const * techno);

// Sends the unit's reverse order to the cell, with its move reply.
void Order_Send_Reverse(FootClass * foot, CellClass * cell);

// How many selected objects take a stance, and how many of those have this one now.
void Order_Stance_Count(StanceType stance, int & eligible, int & having);

// Sends the unit's stance to every machine (a STANCE_SET event); nothing is sent when it already has it.
void Order_Send_Stance(FootClass * foot, StanceType stance);
