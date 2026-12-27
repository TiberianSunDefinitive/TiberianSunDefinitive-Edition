/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class AbstractClass;
class Cell;
class HouseClass;
class INIClass;
class TechnoClass;

// Gameplay checks for benchmark launches (SPAWN.INI [Benchmark]). Bench only: every key changes or
// logs the simulation of that run, and without them every call does nothing.
//
//   Super<n>=NAME:x:y:frame    the local house fires super weapon NAME at cell x,y on that frame (no charge or cost)
//   Foe<n>=TYPE:x:y:frame      a vehicle or soldier of TYPE for the first rival house at cell x,y on that frame, on guard; !TYPE puts
//                              it there whatever stands on the cell (a vehicle inside its factory)
//   Deploy<n>=TYPE:x:y:frame   a vehicle of TYPE for the local house at cell x,y on frame 10, told to deploy on that frame
//   Own<n>=TYPE:x:y:stance     a vehicle or soldier of TYPE for the local house at cell x,y on frame 10, on guard with that stance (stance.h)
//   MapCost=frame              on that frame rebuild the zones of the whole map three times and log the times and the program's memory
//   PlayLog=n                  every n frames one "[BENCHPLAY]" line per armed local structure, support aircraft, train car, armed vehicle or soldier and harvester
//
// Stand-ins for the computer player's measurement (tools/aimatch): cells are given relative to the local house's start.
//   Stand<n>=TYPE:dx:dy:frame[:stance]  on that frame a finished building of TYPE (nearest level site), or a vehicle or
//                              soldier on guard with the stance (stance.h, default guard), for the local house at start + dx,dy
//   StandRing<n>=TYPE:r:frame  a building of TYPE (a wall) on every free cell r cells from the start along x or y
//   StandFar<n>=TYPE:inset:frame  a building of TYPE inset cells in from the map corner farthest from the start
//   StandDeploy=frame          the local house's construction vehicles (and no other deploying unit) deploy on that frame
//   StandReport=frame          one "[BENCHPLAY]" line on the local house's buildings, how many are cloaked, and its power
//   StandProbe<n>=TYPE:dx:dy:frame  at frame a vehicle or soldier of the rival house at the start + (dx,dy), sent at once
//                              to the start: a scout coming to the stand-in's base (for StandWatch)
//   StandWatch=radius:every    every `every` frames, log each enemy vehicle or soldier that comes within `radius` cells
//                              of the start (ENTERED), and later whether it died there (KILLED) or got more than two
//                              cells beyond the radius alive (ESCAPED); log only

//   BiteLog=yes                one "[BENCHPLAY]" line per bite of a contact weapon (tertiary.h): what it bites and the strength before it, and every
//                              30 frames the walls and structures around each such vehicle; log only
//   AIWatch=yes                the measurement lines of the computer player's decision log (ailog.h AI_Log_Loss,
//                              AI_Log_Hit, HARVSTATE); log only

void Benchplay_Configure(INIClass const & ini);

// Whether [Benchmark] AIWatch=yes asked for the measurement lines of the decision log.
bool Benchplay_AI_Watch(void);

// Called once per game frame after the simulation.
void Benchplay_Tick(void);

// One "BENCH memory" line: what the program holds now and has held at most.
void Benchplay_Log_Memory(char const * when);

// A contact weapon is about to bite the target ([Benchmark] BiteLog=yes logs it).
void Benchplay_Bite(TechnoClass const & source, AbstractClass const * target);

// Whether automated HTOL benchmark mode ([Benchmark] HtolTest=yes) is enabled.
bool Benchplay_Is_Htol_Test(void);

// [Benchmark] InfantryPhysics=yes|no override (-1 unset, 0 off, 1 on). Forced to 1 by InfantryPhysicsTest=yes.
int Benchplay_Infantry_Physics_Override(void);

// Whether automated Flight Dynamics benchmark mode ([Benchmark] FlightTest=yes) is enabled.
bool Benchplay_Is_Flight_Test(void);

// Whether automated Ground Vehicle Dynamics benchmark mode ([Benchmark] VehicleTest=yes) is enabled.
bool Benchplay_Is_Vehicle_Test(void);

// For the scripted player (standplayer.h): a vehicle, soldier or aircraft of the named type for the house on the
// cell or the nearest free one (NULL if none), and the cell the local house started on.
TechnoClass * Benchplay_Make_Techno(char const * name, HouseClass * house, Cell const & want);
bool Benchplay_Start_Cell(Cell & start);
