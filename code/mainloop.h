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

/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando                                                     *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/Commando/mainloop.h                          $*
 *                                                                                             *
 *                      $Author:: Denzil_l                                                    $*
 *                                                                                             *
 *                     $Modtime:: 10/18/01 6:21p                                              $*
 *                                                                                             *
 *                    $Revision:: 4                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "keyboard.h"

bool Main_Loop(void);

// For a stalled network game: is it time to draw another frame at the configured render rate?
bool Stall_Render_Due(void);

/// Returns true when input events should be accepted for the game window.
inline bool NetFocus_Accept_Input(bool in_focus)
{
	return(in_focus);
}

/// Returns true when the game view should render (always when focused, or for visible non-minimized network sessions).
inline bool NetFocus_Should_Render(bool in_focus, bool is_network_session, bool window_visible, bool window_minimized)
{
	return(in_focus || (is_network_session && window_visible && !window_minimized));
}

/// Returns true when a command or unbound key may execute under a scripted input lock.
inline bool InputLock_Should_Execute(bool input_locked, bool has_bound_command, bool is_options_command, bool is_plain_escape)
{
	if (!input_locked) {
		return(true);
	}
	if (has_bound_command) {
		return(is_options_command);
	}
	return(is_plain_escape);
}

void Keyboard_Process(KeyNumType & input);
bool Handle_Keyboard(KeyNumType input);
void Toggle_Visual_Mode(void);
void Multiplayer_Debug_Print(bool noframecheck);
