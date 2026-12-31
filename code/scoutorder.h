/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "keepstate.h"

class CommandClass;
class TechnoClass;


/*
 * The Scout order of the command bar ("ScoutOrder", Definitive rules only, like the order modes in
 * ordermode.h). It is interface automation on the ordering player's machine: the selected units are
 * sent ordinary MEGAMISSION move orders through OutList, one leg at a time, toward ground the local
 * player has not uncovered (then, under fog of war, ground unseen longest, else a tour of the map).
 * The goals come from the local shroud and fog, which only this machine has; the simulation sees
 * plain moves. Which units scout is local interface state: not sent, not saved, not in the CRC. Any
 * other order to a scout ends its scouting, as do its death, capture and entering a transport.
 * The choices themselves are in scoutpick.h.
 */
CommandClass const * Scout_Create_Command(void);

// Runs the automation once a game frame, before Queue_AI sends the frame's events.
void Scout_Order_AI(void);

// Forgets every scout and the map grid; called when the scenario is cleared.
void Scout_Order_Clear(void);

// Every scout with his way as it is now (keepstate.h).
std::function<void()> Scout_Order_Keep(void);

// Which of the player's objects take the Scout order.
bool Scout_Can(TechnoClass const * techno);

bool Scout_Is_Scouting(TechnoClass const * techno);

// How many selected objects can scout, and how many of those scout now.
void Scout_Count(int & eligible, int & scouting);

// Is the order offered now: Definitive rules, and not a campaign map shown whole without fog?
bool Scout_Available(void);
