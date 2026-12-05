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

#pragma once

#include "win.h"

class Surface;
class PaletteClass;
struct NativeWindow;

void Create_Main_Window ( HINSTANCE instance , int command_show , int width , int height);
NativeWindow Win_Native_Window(HWND window);
bool Win_Window_Drawable_Size(HWND window, int & width, int & height);
int Win_Window_Refresh_Rate(HWND window);

void Load_Title_Screen(char const * name, Surface * surface, PaletteClass * palette);

// Discord's overlay had the focus and has gone without handing it back to the game: the sound kept running for the
// overlay is suspended as a focus loss would have done (overlayhost.cpp Overlay_Poll).
void Focus_Overlay_Left(void);

unsigned int Build_Number(void);
unsigned int Network_Build_Id(void);
