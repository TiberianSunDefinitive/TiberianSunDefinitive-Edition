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

// Gameplay checks for benchmark launches (SPAWN.INI [Benchmark]). Bench only: every key changes or
// logs the simulation of that run, and without them every call does nothing.
//
//   Super<n>=NAME:x:y:frame    the local house fires super weapon NAME at cell x,y on that frame (no charge or cost)
//   Foe<n>=TYPE:x:y:frame      a vehicle or soldier of TYPE for the first rival house at cell x,y on that frame, on guard
//   Deploy<n>=TYPE:x:y:frame   a vehicle of TYPE for the local house at cell x,y on frame 10, told to deploy on that frame
//   Own<n>=TYPE:x:y:stance     a vehicle or soldier of TYPE for the local house at cell x,y on frame 10, on guard with that stance (stance.h)
//   PlayLog=n                  every n frames one "[BENCHPLAY]" line per armed local structure, support aircraft, train car, armed vehicle or soldier and harvester

void Benchplay_Configure(INIClass const & ini);

// Called once per game frame after the simulation.
void Benchplay_Tick(void);

// Whether automated HTOL benchmark mode ([Benchmark] HtolTest=yes) is enabled.
bool Benchplay_Is_Htol_Test(void);
