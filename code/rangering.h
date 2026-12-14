/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once

/*
 * Range rings (modernization/docs/range_rings.md). While the local player has selected units
 * of his own that must deploy to fire (and the structures they deploy into), the ground round
 * each shows where its weapon can and cannot reach. The same is drawn for the EM Pulse Cannon
 * (the circle its range allows) while a target for the pulse is being chosen or a cannon is
 * selected. For the artillery:
 *
 *   a ring at the longest distance a shot can be fired at, and, where the weapon has a minimum
 *   range, an inner ring at the shortest, the band between them lightly tinted and the dead
 *   zone inside marked with a faint hatch;
 *   a unit that has to deploy and has not shows the same envelope, dashed and untinted, as it
 *   would be where it stands; once deployed (the structure it deploys into) the rings are solid;
 *   a selection of several such units shows one outline, the edge of the ground at least one of
 *   them can fire on, instead of a ring each.
 *
 * The distances are the simulation's own: TechnoTypeClass::In_Range (techtype.cpp) with the
 * weapon's range, minimum range, trajectory and the height of the ground. Rings are circles
 * on the ground, so on screen they are ellipses that follow ramps and cliffs, and they stop at
 * the shroud. The look is deliberately quiet: thin anti-aliased lines, the player's colour at
 * low opacity, no pulse, a 0.15 s fade in and out.
 *
 * Interface layer, GPU world view only (GpuSprite_Skip_Cpu): the lines and tints go to the GPU
 * overlay lists (gpupost.h), drawn after the weather and the shroud and under the CPU interface
 * (selection boxes, health bars, text). With the view off nothing is drawn. Does nothing at all
 * when nothing qualifying is selected. Render-only: reads the simulation, writes nothing the
 * simulation, saves or network can see, and uses no simulation random numbers.
 *
 * Call once a frame in the tactical draw, beside BuildGrid_Draw.
 */
void RangeRing_Draw(void);


/*
 * Support power areas (also GPU world view only): while a support power that acts on an area
 * (a radar scan's RevealRadius, a seeding run's SeedRadius) is being aimed, its outline follows
 * the cursor, drawn over the shroud too; a radar scan fired by the local player or an ally
 * keeps its circle for 12 seconds of wall-clock time after it fires, and while its reveal wave
 * (scanwave.h) is opening the shroud the wave's front is drawn too. RangeRing_Note_Scan is
 * called from SuperClass::Place on every machine: it only records the ring for this client's
 * display and changes nothing the simulation reads.
 */
class Cell;
class HouseClass;
void RangeRing_Note_Scan(Cell const & cell, int radius, HouseClass const * house);
