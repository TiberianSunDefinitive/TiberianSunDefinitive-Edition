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
#include "keyboard.h"
#include "rect.h"

struct IStream;
class CommandClass;
class EventClass;
class ObjectClass;
class Surface;


/*
 * Team beacons, after Red Alert 2. A player presses the beacon key (the "PlaceBeacon" command)
 * and clicks the map, or the radar, to leave a marker that only that player, the houses that
 * player is allied with and observers can see: a pulsing marker in the owner's colour on the
 * battlefield with the owner's name and an optional short label, and a pinging blip on the
 * radar. Each house may keep BEACON_PER_HOUSE of them; a further one is refused until the
 * player removes one: click it to select it and press Delete, point at it and press Delete,
 * or right-click it while in placement mode. A beacon is not an object: it
 * cannot be attacked, reveals nothing and takes no part in the simulation.
 *
 * The beacons themselves are shared state. Placing, removing and labelling one travel as
 * events (EventClass::BEACON_PLACE, BEACON_REMOVE and BEACON_TEXT), so every machine applies
 * them on the same frame, a recording replays them and a save carries them (in a stream of its
 * own). Nothing here is read by the game logic and the list is left out of the sync checksum.
 * Who sees a beacon is decided on each machine when it is drawn.
 */
int const BEACON_PER_HOUSE = 3;			// The most beacons one house may have standing.
int const BEACON_LABEL_MAX = 32;		// The most characters a beacon's label holds.
int const BEACON_TEXT_PIECE = 16;		// The characters of a label one BEACON_TEXT event carries.

/*
 * Carries out one of the three beacon events. Called from EventClass::Execute on every machine
 * on the event's frame, once the event's house has been checked. A malformed event is ignored.
 */
void Beacon_Execute_Event(EventClass const & event);

/*
 * Forgets every beacon and leaves placement mode. Called when the scenario is cleared, which
 * covers a new game and the start of a load.
 */
void Beacon_Clear(void);

/*
 * Cancels any unfinished beacon label without sending it and clears the selected beacon.
 */
void Beacon_Unselect(void);

/// Pure policy check: a draft beacon label may be published only on explicit submit while the
/// local player may still place beacons and the target slot is active.
inline bool Beacon_May_Commit_Draft(bool explicit_submit, bool local_player_may_place, bool slot_active)
{
	return(explicit_submit && local_player_may_place && slot_active);
}

/*
 * Write the beacons to, and read them back from, a stream of their own in a saved game. A save
 * without the stream loads with no beacons.
 */
bool Beacon_Save(IStream * stream);
bool Beacon_Load(IStream * stream);

/*
 * The "PlaceBeacon" command object, made once for the command list (init.cpp). Executing it
 * enters or leaves placement mode; Beacon_Is_Placing tells an interface button which.
 */
CommandClass const * Beacon_Create_Command(void);
void Beacon_Toggle_Placement(void);
bool Beacon_Is_Placing(void);

/*
 * Input. Beacon_Keyboard is offered each key before the message system and the hotkeys and
 * returns true when it used it: Escape leaves placement mode or drops the selection, Delete
 * removes the player's selected or pointed-at beacon, Enter opens the label entry for the
 * selected one, and while a label is being typed every key goes to it except Delete, which
 * removes the beacon being labelled. Beacon_Left_Click is offered a left release over the map
 * or the radar and returns true when it placed or selected a beacon. Beacon_Cancel_Placement
 * is offered every right release and returns true when placement mode took it, either to
 * remove the player's beacon under the mouse or to leave the mode.
 */
bool Beacon_Keyboard(KeyNumType & input);
bool Beacon_Left_Click(Cell const & cell, ObjectClass const * object, bool dragging, bool on_radar);
bool Beacon_Cancel_Placement(void);

/*
 * Drawing. Beacon_Draw puts the markers and labels of the beacons this player may see on the
 * tactical view; the caller holds an interface scope (video.h), so they sit above the shroud
 * and the weather. Beacon_Radar_Process and Beacon_Radar_Draw keep the radar blips: the first
 * has the radar put back what the blips covered, the second draws them and is handed the
 * radar's place in the sidebar. All three cost a short loop when there is nothing to show.
 */
void Beacon_Draw(Surface & surface);
void Beacon_Radar_Process(void);
void Beacon_Radar_Draw(Rect const & radar_rect);
