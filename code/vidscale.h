/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Conversions between the window's own pixels and the frame the game draws in. The two
// differ whenever the frame is scaled or letterboxed to fit the window, so anything that
// reads a position from Windows has to come through here before the game sees it.

#pragma once

#include "win.h"

class Surface;
template<class T> class TRect;
typedef TRect<int> Rect;

bool Video_Scaling_Active(void);

void Window_Point_To_Game(POINT & point);
void Game_Point_To_Window(POINT & point);
void Screen_Point_To_Game(POINT & point);
void Game_Point_To_Screen(POINT & point);

void Clamp_To_Game(POINT & point);
void Get_Logical_Cursor_Pos(HWND window, POINT & point);

/*
 * The real cursor position in screen coordinates. A background test run (SPAWN.INI [Benchmark]
 * Background=yes) never reads the owner's pointer: it is told the middle of its own window.
 */
BOOL Win_Get_Cursor_Pos(POINT * point);

Rect Video_Calculate_FMV_Rect(int movie_width, int movie_height, int screen_width, int screen_height);
Rect Video_Calculate_FMV_Rect(int movie_width, int movie_height, int screen_width, int screen_height, int shape);
bool Video_Scale_Smooth(Surface & dest, Rect const & destrect, Surface const & src, Rect const & srcrect);

