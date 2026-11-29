/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once

#include "coord.h"

class Surface;


/*
 * Directional threat indicator. While the player's radar is active, a pulsing red and amber
 * glow along the edge of the tactical view points toward trouble that lies outside it: the
 * player's own units or structures being hurt by an enemy, the radar's own alerts (base or
 * harvester under attack, an enemy sensed), and enemy units the player can see near the
 * player's buildings. The glow sits where the direction to the trouble leaves the view, is
 * longer and stronger the nearer it is, pulses about once a second and fades out five seconds
 * after the last event there. Several directions can show at once. The glow is cut by sharp
 * alternating scanlines, so it reads as a display readout rather than a soft blur.
 *
 * Nothing shrouded, fogged or cloaked is ever given away: attacks are placed at the player's
 * own unit that was hit, and enemy contacts are only those the radar itself would show.
 * Render-only: it reads the game and keeps its own short list of events; nothing here is read
 * by the simulation, saved, or sent over the network.
 */

/*
 * Tells the indicator that one of the local player's own objects, at this coordinate, was just
 * damaged by an enemy. Called from TechnoClass::Take_Damage. Costs a short scan of the list.
 */
void BattleOverlay_Note_Attack(Coord const & where);

/*
 * Draws the glow into the composite, once a frame, after the battlefield and before the
 * buttons, messages and readouts drawn over it (so those stay on top). The caller holds an
 * interface scope (video.h), which keeps the glow above the weather and the shroud. Does
 * nothing, at the cost of a few tests, while there is no threat to show or the radar is off.
 */
void BattleOverlay_Draw_Threats(Surface & composite);
