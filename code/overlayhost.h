/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Being a good host for the Discord in-game overlay. The game does not link the SDK: it
// notices the overlay module in its own process, infers from window and mouse signals when the
// overlay has the input, and steps aside until the overlay gives it back. See overlaystate.h.

#pragma once

#include <windows.h>

// Writes the overlay modules found, the renderer, the presentation mode and whether the renderer
// has its own thread to the debug log.
void Overlay_Log_Startup(char const * renderer, bool vsync, bool render_thread);

// Called from the message pump. Cheap: it only samples a few times a second, and does nothing
// but look for an overlay module while none is loaded.
void Overlay_Poll(void);

// Called for every message the main window receives.
void Overlay_Note_Message(UINT message);

// An overlay appears to have the input.
bool Overlay_Is_Active(void);

// An overlay appears to have the input and a single player game should hold still.
bool Overlay_Wants_Pause(void);

// The application focus was lost. Returns true if the overlay hand-off was holding the mouse
// release, so the focus handler recaptures the mouse when the focus returns.
bool Overlay_Focus_Lost(void);

// The application focus returned to the game window.
void Overlay_Focus_Restored(void);

// True when the legacy overlay hook module is loaded and expects regular presents even when idle.
bool Overlay_Needs_Present(void);

// True when a visible topmost Discord process window overlapping the game has foreground focus.
bool Overlay_Foreground_Is_Discord(void);
