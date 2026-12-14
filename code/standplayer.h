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

/*
 * The harness's scripted player: a stand-in for a human that reacts, for measuring the computer player
 * (modernization/docs/_triage/plan-ai-overhaul-v2.md, "The stand-ins", stage 2). Benchmark launches only: it reads
 * SPAWN.INI [Benchmark] keys and does nothing without Player=. It plays the local house (the stand-in seat of
 * tools/aimatch), looks at the game only on decision frames spaced by a human reaction delay, sees only what the local
 * house sees (mapped cells, no stealth-hidden objects), and gives its orders through the game's own order queue
 * (Queue_Mission), as clicks do. Its units are placed by the harness, as the stage-1 stand-ins' are.
 *
 *   Player=poke|group|artillery|ambush|raider|rush   the trick it plays (standplayer.cpp lists them)
 *   PlayerReact=ms        the reaction delay in real milliseconds (default 1000)
 *   PlayerFps=n           frames per real second at the speed under test: 20 default speed, 130 the fastest (default 20)
 *   PlayerFrom=frame      the first decision frame; its units are made then (default 600)
 *   PlayerType=TYPE       the unit type of the main squad (default by preset and side)
 *   PlayerCount=n         units in the main squad (default by preset)
 *   PlayerFlee=percent    a squad pulls back below this share of its strength at the start of a sortie (default by preset)
 *   PlayerRest=frames     frames at home before the next sortie (default 450)
 *   PlayerRebuy=frames    frames after a squad is wiped out before a new one is made (default 1800)
 *   PlayerWaves=n         squads made at most, 0 for no limit (default 0; rush 1)
 *
 * Deterministic for a seed: whole numbers, no random numbers, ties broken by object ID, game state only. Not saved;
 * squads hold object IDs, so a bench save and load in the same process keeps them.
 */
void Standplayer_Configure(INIClass const & ini);

// Called once per game frame after the simulation (Benchplay_Tick).
void Standplayer_Tick(void);
