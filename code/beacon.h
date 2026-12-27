/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "beaconmsg.h"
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
 * or the bar's Beacon button and presses on the map, or the radar, to leave a marker that only
 * that player, the houses that player is allied with and observers can see: a pulsing marker in
 * the owner's colour on the battlefield with the owner's name and an optional short label, and a
 * pinging blip on the radar.
 *
 * With the HUD, that press opens the beacon wheel (hud.cpp) around the point: hold, move to a
 * ready-made message (beaconmsg.h) and let go to place the beacon with that message in one
 * gesture, or click to place a plain beacon and then click a message, Type... for words of one's
 * own, or the centre to leave it plain. A click on one of the player's own beacons opens the same
 * wheel on it to relabel it or remove it. The keyboard stays an option: Enter labels the selected
 * beacon, Delete removes it. With the classic sidebar a click places the beacon and opens the
 * label line, as before.
 *
 * Each house may keep BEACON_PER_HOUSE of them; a further one is refused until the player
 * removes one: through the wheel, by selecting it and pressing Delete, by pointing at it and
 * pressing Delete, or by right-clicking it while in placement mode. A beacon is not an object:
 * it cannot be attacked, reveals nothing and takes no part in the simulation.
 *
 * The beacons themselves are shared state. Placing, removing and labelling one travel as
 * events (EventClass::BEACON_PLACE, BEACON_REMOVE and BEACON_TEXT), so every machine applies
 * them on the same frame, a recording replays them and a save carries them (in a stream of its
 * own). Nothing here is read by the game logic and the list is left out of the sync checksum.
 * Who sees a beacon is decided on each machine when it is drawn. A wheel message travels as an
 * ordinary label; the glyph beside it is worked out from the words wherever it is drawn.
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
bool Beacon_Delete_Selected(void);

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
 * or the radar and returns true when it placed or selected a beacon; with the HUD the beacon
 * wheel does both, and a release that still reaches it in placement mode (a press over a HUD
 * panel) is taken without placing. Beacon_Cancel_Placement is offered every right release and
 * returns true when placement mode took it, either to remove the player's beacon under the
 * mouse or to leave the mode.
 */
bool Beacon_Keyboard(KeyNumType & input);
bool Beacon_Left_Click(Cell const & cell, ObjectClass const * object, bool dragging, bool on_radar);
bool Beacon_Cancel_Placement(void);

/*
 * The beacon wheel's side of things (hud.cpp draws the wheel and runs the gesture). A wheel is
 * either a PLACE wheel, opened by a press in placement mode, whose beacon does not exist yet and
 * whose cell was fixed at the press, or a LABEL wheel on one of the local player's own beacons
 * (standing, or placed a moment ago and still on its way). Everything a pick does goes through
 * the existing beacon events.
 */
struct BeaconWheelType {
	bool Label;									// A LABEL wheel (Slot), else a PLACE wheel (Where).
	int Slot;
	Cell Where;
	bool HasCell;								// Where holds the cell pressed on the battlefield (not the radar).
};

/*
 * Asked by the window procedure (through Hud_Wheel_Takes_Press) for a left press on the
 * battlefield that no HUD panel covers: does it open a beacon wheel? True for a press on one of
 * the player's own markers (outside placement mode only where no object is under it), and in
 * placement mode for a press that lands on the map. Fills in the wheel it opens.
 */
bool Beacon_Takes_Press(Point2D const & screen, BeaconWheelType & wheel);

/*
 * Is a chat line (not a beacon label) being typed? No beacon wheel opens then: a click in
 * placement mode places a plain beacon as it did before the wheel (Beacon_Left_Click).
 */
bool Beacon_Chat_Is_Open(void);

/*
 * Starts a wheel at the queued press. A LABEL wheel selects its beacon, as a click on the marker
 * always did. A PLACE wheel at the beacon limit, or for a cell off the local radar, is refused as
 * a click was before (scold, notice, placement ends) and false is returned; so is one for a
 * player who may no longer place (defeated), whose placement then ends without a sound.
 */
bool Beacon_Wheel_Begin(BeaconWheelType & wheel);

/*
 * May the wheel stay open? A PLACE wheel while placement can still place; a LABEL wheel while its
 * beacon stands or is on its way.
 */
bool Beacon_Wheel_Valid(BeaconWheelType const & wheel);

/*
 * Where the wheel's beacon is on the screen (composite pixels): the PLACE cell or the marker's
 * foot. False when it is off the battlefield (pressed on the radar, or scrolled out of view).
 */
bool Beacon_Wheel_Anchor(BeaconWheelType const & wheel, Point2D & screen);

/*
 * The picks. Beacon_Wheel_Place places the PLACE wheel's beacon, with the words as its label when
 * they are given, in the same frame (the PLACE event goes first, so the label always finds the
 * beacon), ends placement and returns the slot, or -1 when it was refused (limit, off the radar).
 * Beacon_Wheel_Set_Label sends a label, Beacon_Wheel_Type opens the label line for the slot,
 * Beacon_Wheel_Remove removes the beacon, Beacon_Wheel_End_Placement leaves placement mode.
 */
int Beacon_Wheel_Place(BeaconWheelType const & wheel, char const * words);
void Beacon_Wheel_Set_Label(int slot, char const * words);
void Beacon_Wheel_Type(int slot);
void Beacon_Wheel_Remove(int slot);
void Beacon_Wheel_End_Placement(void);

/*
 * The label of one of the local player's beacons, empty when it has none or does not stand.
 */
char const * Beacon_Wheel_Label(int slot);

/*
 * Drawing. Beacon_Draw puts the markers and labels of the beacons this player may see on the
 * tactical view; the caller holds an interface scope (video.h), so they sit above the shroud
 * and the weather. Beacon_Radar_Process and Beacon_Radar_Draw keep the radar blips: the first
 * has the radar put back what the blips covered, the second draws them and is handed the
 * radar's place in the sidebar. All three cost a short loop when there is nothing to show.
 */
void Beacon_Draw(Surface & surface);
void Beacon_Add_Lights(void);
void Beacon_Radar_Process(void);
void Beacon_Radar_Draw(Rect const & radar_rect);
