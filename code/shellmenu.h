/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 front-end shell: the main menu and campaign select, drawn as vectors at the
// display's own resolution. It returns the same NSEL_ selections as the graphical menu, so
// everything downstream of the menu is unchanged.

#pragma once

class Surface;
class ShellCanvasClass;

bool Shell_Menu_Wanted(void);
bool Shell_Menu_Available(void);
int Shell_Menu_Run(int & gamemode, bool play_intro);
// Whether the next menu opens on the campaign page, as after a cancelled load from that page.
void Shell_Menu_Return_To_Campaign(bool on);
// Clears cached upscaled/tour video feed lists so newly mounted external cutscenes appear without restart.
void Shell_Menu_Reset_Video_Feeds(void);
bool Shell_Draw_Backdrop(Surface & surface);

// Shared header pieces for the shell screens.
void Shell_Draw_Brand(ShellCanvasClass & canvas);
// Draws the voice of command in the header: EVA for GDI and the menus, CABAL for Nod.
void Shell_Draw_EVA_Tile(ShellCanvasClass & canvas, float right, bool nod = false);
// A click on the logo: plays a random line of that side's voice. While the line plays the logo
// shows it speaking, which screens ask after so they keep redrawing.
void Shell_Logo_Click(bool nod);
bool Shell_Logo_Speaking(void);
void Shell_Draw_Version(ShellCanvasClass & canvas);
