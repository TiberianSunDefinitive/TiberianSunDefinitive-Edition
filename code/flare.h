/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cell.h"
#include "coord.h"
#include "flarelogic.h"
#include "keyboard.h"

struct IStream;
class CommandClass;
class EventClass;
class HouseClass;
class Surface;

/*
 * Tactical lighting/illumination, emergency/distress, and landing flares plus GPU optics
 * for the reworked BEACON map asset and automatic LZ/emergency world effects.
 *
 * Simulation state (active tactical flares, per-house cooldowns) is lockstep-deterministic,
 * synchronized through EventClass::FLARE_DROP (and SUPER_ILLUM_FLARE), CRC-checked, and
 * persisted in its own "FLARES" save stream (SaveStamps::Tactical_Flares).
 *
 * Presentation helpers (Add_Lights, Draw_FX) are strictly render-only: they use
 * RenderInterp::Game_Seconds(), never read or mutate simulation RNG, and never leak
 * shrouded or fogged objects.
 */
namespace Flare {

void Clear(void);
void AI(void);
unsigned CRC(void);

bool Save(IStream * stream);
bool Load(IStream * stream);

void Execute_Event(EventClass const & event);

// Deterministic spawn (from FLARE_DROP, SUPER_ILLUM_FLARE, infantry deploy, or map triggers).
bool Spawn(int house_id, FlareLogic::FlareKind kind, Cell const & where, int duration_override = 0, uint8_t flags = 0);

// Deterministic 0..1024 night-accuracy light-relief boost for BulletClass::Night_Aim_Offset.
int Light_Boost_At(Cell const & cell);

// Finds nearest allied active emergency flare within max_range_leptons for healer/ally priority.
bool Nearest_Emergency(HouseClass const * house, Coord const & from, int max_range_leptons, Coord & out_coord);

// Player targeting & input (same lifecycle as Beacon_* and Drop_LZ_*).
CommandClass const * Create_Illum_Command(void);
CommandClass const * Create_Emergency_Command(void);
void Toggle_Placement(FlareLogic::FlareKind kind);
bool Is_Placing(void);
FlareLogic::FlareKind Placing_Kind(void);
bool Left_Click(Cell const & cell);
bool Cancel_Placement(void);
bool Keyboard(KeyNumType & input);

// Queue a synchronized FLARE_DROP from the local player (used by commands and beacon wheel).
bool Queue_Local_Drop(FlareLogic::FlareKind kind, Cell const & where);

// Render-only GPU world lighting & procedural shader FX passes (called from tactical.cpp).
void Add_Lights(void);
void Draw_FX(void);

} // namespace Flare
