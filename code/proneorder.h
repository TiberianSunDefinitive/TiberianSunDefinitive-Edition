/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class CommandClass;
class TechnoClass;


/*
 * The Prone order of the command bar ("ProneOrder", Definitive rules only through
 * RuleGate::Prone_Order). It toggles InfantryClass::IsHoldingProne on the selected infantry by
 * sending one PRONE_HOLD event per soldier; the hold itself is simulation state, saved and in the CRC.
 * The toggle rule is in pronepick.h.
 */
CommandClass const * Prone_Create_Command(void);

// Is the order offered now: Definitive rules, and a local player who may give orders?
bool Prone_Available(void);

// Which of the player's objects take the Prone order.
bool Prone_Can(TechnoClass const * techno);

// How many selected objects can hold prone, and how many of those hold now.
void Prone_Count(int & eligible, int & holding);
