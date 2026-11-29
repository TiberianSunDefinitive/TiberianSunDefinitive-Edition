/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The main menu's hidden duel, "EVA vs CABAL" (docs: modernization/docs/menu_duel.md): a
// paddle-and-ball game EVA and CABAL play against each other, taunting as they score.

#pragma once

// Shows the duel full screen until Escape or a mouse click. Shell only: nothing is saved and
// no game state is read or written. The menu music is left playing.
void Shell_Menu_Duel(void);
