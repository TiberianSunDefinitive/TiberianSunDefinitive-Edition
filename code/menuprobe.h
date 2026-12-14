/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class INIClass;

// Menu checks for benchmark launches (SPAWN.INI [Benchmark]). Bench only: without the keys every call does nothing.
//
//   ScoreShot=frame         the local house wins on that frame; the score screen writes its two pages to ShotDir
//                           as SCORE_SUMMARY.BMP and SCORE_STATS.BMP and closes without waiting for a click
//   QuickSave=f1,f2,...     runs the QuickSave command once when each named frame is reached
//   QuickLoad=f1,f2,...     runs the QuickLoad command once when each named frame is reached
//
// A "[MENUPROBE]" line records each action and every jump of the frame counter (a load).

void Menuprobe_Configure(INIClass const & ini);

// Called once per game frame after the simulation.
void Menuprobe_Tick(void);

// The folder the score screen writes its pages to, or nullptr when no score shot was asked for.
char const * Menuprobe_Score_Shot_Dir(void);
