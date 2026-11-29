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

class BuildingClass;
class HouseClass;

/*
 * Threat sensor (BuildingType ThreatSensor=: the Definitive Civilian Array, or the owner's working
 * Threat Rating Node, ThreatNode=, which senses from the structure it is plugged into). While the local
 * player or an allied player owns a working sensor (not during an ion storm), every enemy unit, aircraft, infantry
 * soldier or armed structure within the sensor's radius that is attacking a structure of the
 * player or an ally draws a dotted line in its owner's colour from itself to that structure,
 * through shroud and fog, with marching dots toward the target, and a mark on the radar at
 * both ends. A cloaked or buried attacker the player cannot see shows only a blinking box on
 * its target unless the sensor has ThreatSensorSeesCloaked=yes.
 *
 * With ThreatSensorApproachRange= above 0, an enemy mover within the radius that has been ordered
 * to a destination within that many cells of such a structure (deployed vehicles and mines apart)
 * draws a fainter line of longer dashes to the destination and a small diamond there. The
 * destination is the far end of a planned route. A hidden mover shows only the diamond, blinking.
 * A buried mover or attacker under a cell the player's sensor arrays cover counts as seen.
 *
 * Display only: it reads the game, never writes it, and nothing here is saved, sent, or seen
 * by the AI. Observers already see every attack line, so it draws nothing for them.
 */

/*
 * Draws the threat lines into the composite. The caller holds an interface scope (video.h),
 * as for the order lines.
 */
void ThreatSensor_Draw_Lines(void);

/*
 * Puts back the radar pixels the last marks covered; call before the radar redraws.
 */
void ThreatSensor_Radar_Process(void);

/*
 * Draws the radar marks after the radar's own pixels; radar_rect is where the radar map sits.
 */
void ThreatSensor_Radar_Draw(Rect const & radar_rect);

/*
 * Tells the local player a threat sensor changed hands. Called from BuildingClass::Captured on
 * every machine; only the local player's machine shows a message.
 */
void ThreatSensor_Note_Capture(BuildingClass const * building, HouseClass const * from, HouseClass const * to);

/*
 * Tooltip text for the local player's threat sensor while it is offline: the name and "(offline)".
 * NULL in every other case, and the name alone is shown. The text is in a static buffer that the
 * next call overwrites.
 */
char const * ThreatSensor_Help_Text(BuildingClass const * building, char const * name);
