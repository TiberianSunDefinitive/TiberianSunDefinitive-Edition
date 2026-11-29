/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Vector pointers drawn at the display's own resolution. Each one stands in for a frame
// of MOUSE.SHP, so the game keeps choosing pointers and animation steps exactly as before.

#pragma once

#include "win.h"

HCURSOR Vector_Cursor_Build(int frame);
int Vector_Cursor_Size(void);
void Vector_Cursor_Dump(int frame, int size, char const * path);
