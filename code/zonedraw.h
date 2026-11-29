/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rect.h"

/*
 * Sole Survivor's shrinking zone as the player sees it (zonemode.h). Presentation only: reads the zone's state,
 * writes nothing the simulation, saves or network can see, and uses no simulation random numbers. Animation
 * runs on the render clock; the boundary itself is the simulation's, stepping with the frame.
 *
 * World view, GPU world view only (GpuSprite_Skip_Cpu): a wall of light along the current boundary on the
 * ground, its glow, a faint tint over the ground outside it, a thinner dashed outline of the next zone, and an
 * arrow toward the zone while a unit of the local player is outside. Lines and tints go to the GPU overlay lists
 * (gpupost.h), after the weather and the shroud and under the interface, and stop at the map edge. Call once a
 * frame in the tactical draw, beside RangeRing_Draw.
 */
void ZoneDraw_World(void);

/// The radar's part: ZoneDraw_Radar_Process puts back what the zone covered, once a frame ahead of the radar's own drawing, and
/// ZoneDraw_Radar_Draw draws the current boundary and the next zone on the radar map.
void ZoneDraw_Radar_Process(void);
void ZoneDraw_Radar_Draw(Rect const & radar_rect);
