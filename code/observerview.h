/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class HouseClass;
class ObjectClass;
class TechnoClass;

void Observer_Hud_Reset();
void Observer_Hud_Damage(TechnoClass const * object, HouseClass const * attacker, bool destroyed);
int Observer_Inspected_ID();


/*
 * The watched house of a spectator. A spectator is the local player of a skirmish or network
 * match who watches rather than plays: an observer, or a defeated player who was given the whole
 * map (not coach mode, which keeps a defeated player on its allies' side). A spectator may pick
 * one playing house to watch; the v2 sidebar then shows that house's credits, power and
 * production, read only.
 *
 * Interface only: the choice lives on this machine, is never saved or sent, and nothing here
 * writes game state or issues an order.
 */

// Is the local player a spectator in a running skirmish or network match?
bool Observer_View_Spectating(void);

// The house being watched, or NULL when none is (or the local player is not a spectator).
HouseClass * Observer_View_House(void);

// Can a spectator watch this house? Playing houses only: not an observer, not a passive house,
// not the local player's own.
bool Observer_View_Is_Watchable(HouseClass const * house);

// Watches a house, or stops watching with NULL. Ignored unless the local player is a spectator
// and the house can be watched.
void Observer_View_Watch(HouseClass const * house);

// A left click a spectator let go of over the battlefield: an object of a watchable house
// watches that house, open ground stops watching.
void Observer_View_Left_Click(ObjectClass const * object);

// Fills a list with the houses a spectator may watch, in house order, and returns how many.
int Observer_View_Houses(HouseClass ** out, int max);

// Nothing watched, for a new match.
void Observer_View_Reset(void);
