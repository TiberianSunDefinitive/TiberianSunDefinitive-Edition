/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Native in-game update UI for the front-end shell: persistent main menu update
// badge, Update Available modal (with scrollable patch notes), incremental
// download/verify progress modal, and Verify & Repair modal.

#pragma once

class ShellCanvasClass;
struct HoloPaletteType;
struct UpdateSnapshot;

// Draws the subtle faction-themed clickable update badge on the main menu footer
// beside the version number when an update is available. Returns the width drawn
// (0 when hidden because offline, up to date, or in an active match).
float Shell_Update_Draw_Badge(
	ShellCanvasClass & canvas,
	float x,
	float y,
	float height,
	float max_width,
	bool holo,
	HoloPaletteType const * pal,
	bool hover,
	float * out_hit_x = nullptr,
	float * out_hit_y = nullptr,
	float * out_hit_w = nullptr,
	float * out_hit_h = nullptr
);

// Opens the Update Available modal (and transitions cleanly into the download
// progress modal if the player picks Update & Restart). Returns true if the game
// should exit immediately so TSDE-Updater.exe can apply the update and relaunch.
bool Shell_Update_Run_Available(void);

// Triggers a manual Check for Updates and shows progress -> Update Available or
// Up to Date. Returns true if the game should exit to apply an update.
bool Shell_Update_Run_Check(void);

// Triggers Verify & Repair and shows scan progress -> integrity report -> optional
// incremental Repair & Restart. Returns true if the game should exit to repair.
bool Shell_Update_Run_Verify(void);

// Test only (HoloShotSet=updater): renders the update modals over the running
// holotable menu and invokes shoot(context, name) for each visual state.
void Shell_Update_Holo_Shoot(
	void (*shoot)(void * context, char const * state),
	void * context,
	UpdateSnapshot const * override_progress = nullptr
);
