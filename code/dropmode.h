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

class CommandClass;


/*
 * Orbital Drop, the local player's side: the "SetDropZone" command puts the next map click in
 * landing zone mode. A left click sends the cell as an EventClass::DROP_SET_LZ event, which
 * every machine applies alike (GameModes::Drop_Set_LZ); a click on or next to one of the
 * player's own bays sends its waves back to the bay apron. Right click and Escape leave the
 * mode. Nothing here changes the match by itself.
 */
CommandClass const * Drop_LZ_Create_Command(void);
void Drop_LZ_Toggle_Placement(void);
bool Drop_LZ_Is_Placing(void);

/*
 * Input hooks. Drop_LZ_Left_Click is offered a left release over the map and returns true
 * when the mode took it; Drop_LZ_Cancel is offered every right release and Drop_LZ_Keyboard
 * every key, and each returns true when it left the mode.
 */
bool Drop_LZ_Left_Click(Cell const & cell);
bool Drop_LZ_Cancel(void);
bool Drop_LZ_Keyboard(KeyNumType & input);

// Leaves the mode. Called when the scenario is cleared.
void Drop_LZ_Clear(void);

// The "DropshipBay" command: opens and closes the v2 HUD's dropship bay drawer.
CommandClass const * Drop_Bay_Create_Command(void);

/*
 * Sends the local player's DROP_OP_READY when the pre-match bay cannot be shown (the old
 * sidebar is up instead of the v2 HUD), so that a skirmish never waits for a click that
 * cannot be made. Call once a game frame.
 */
void Drop_Bay_Request_Ready(void);
