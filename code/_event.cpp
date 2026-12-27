/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"

#include "event.h"


/***************************************************************************
**	Table of what data is really used in the EventClass struct for different
**	events.  This table must be kept current with the EventType enum.
*/
unsigned char EventClass::EventLength[EventClass::LAST_EVENT] = {
	0,                                               // EMPTY
	size_of(EventClass, Data.Target),                // POWERON
	size_of(EventClass, Data.Target),                // POWEROFF
	size_of(EventClass, Data.General),               // ALLY
	size_of(EventClass, Data.MegaMission),           // MEGAMISSION
	size_of(EventClass, Data.MegaMission_F),         // MEGAMISSION_F
	size_of(EventClass, Data.Target),                // IDLE
	size_of(EventClass, Data.Target),                // SCATTER
	0,                                               // DESTRUCT
	size_of(EventClass, Data.Target),                // DEPLOY
	size_of(EventClass, Data.Place),                 // PLACE
	0,                                               // OPTIONS
	size_of(EventClass, Data.General),               // GAMESPEED
	size_of(EventClass, Data.Specific),              // PRODUCE
	size_of(EventClass, Data.Specific),              // SUSPEND
	size_of(EventClass, Data.Specific),              // ABANDON
	size_of(EventClass, Data.Target),                // PRIMARY
	size_of(EventClass, Data.Special),               // SPECIAL_PLACE
	0,                                               // EXIT
	size_of(EventClass, Data.Anim),                  // ANIMATION
	size_of(EventClass, Data.Target),                // REPAIR
	size_of(EventClass, Data.Target),                // SELL
	size_of(EventClass, Data.SellCell),              // SELLCELL
	size_of(EventClass, Data.Options),               // SPECIAL
	0,                                               // FRAMESYNC
	0,                                               // MESSAGE
	size_of(EventClass, Data.FrameInfo.Delay),       // RESPONSE_TIME
	size_of(EventClass, Data.FrameInfo),             // FRAMEINFO
	0,                                               // SAVEGAME
	size_of(EventClass, Data.NavCom),                // ARCHIVE
	size_of(EventClass, Data.Variable.Size),         // ADDPLAYER
	size_of(EventClass, Data.Timing),                // TIMING
	size_of(EventClass, Data.ProcessTime),           // PROCESS_TIME
	0,                                               // PAGEUSER
	size_of(EventClass, Data.General),               // REMOVEPLAYER
	size_of(EventClass, Data.General),               // LATENCYFUDGE
	size_of(EventClass, Data.Beacon),                // BEACON_PLACE
	size_of(EventClass, Data.Beacon),                // BEACON_REMOVE
	size_of(EventClass, Data.Beacon),                // BEACON_TEXT
	size_of(EventClass, Data.General),               // TAUNT
	size_of(EventClass, Data.SellCell),              // DROP_SET_LZ
	size_of(EventClass, Data.General),               // CHEATS
	size_of(EventClass, Data.General),               // DROP_MANIFEST
	size_of(EventClass, Data.NavCom),                // REVERSE_MOVE
	size_of(EventClass, Data.Stance),                // PRONE_HOLD
	0,                                               // HORDE_SEND_NOW
	0,                                               // HORDE_VOTE_HARDER
	size_of(EventClass, Data.General),               // BUILD_QUEUE
	size_of(EventClass, Data.WallPlan),              // WALL_PLAN
	size_of(EventClass, Data.PavePlan),              // PAVE_PLAN
	size_of(EventClass, Data.DropCutoff),            // DROP_CUTOFF
	size_of(EventClass, Data.Stance),                // STANCE_SET
	size_of(EventClass, Data.DropCutoff),            // DROP_REPORT
	size_of(EventClass, Data.DropCutoff),            // DROP_QUERY
	size_of(EventClass, Data.DropCutoff),            // DROP_NEED
	size_of(EventClass, Data.DropCutoff),            // DROP_RELAY
	size_of(EventClass, Data.Stance),                // LIGHT_MODE
	size_of(EventClass, Data.UpgradeSell),           // UPGRADE_SELL
	size_of(EventClass, Data.NavCom),                // CLIFF_JUMP
	size_of(EventClass, Data.Gift),                  // DONATE
	size_of(EventClass, Data.NavCom),                // EJECT_PASSENGER
	size_of(EventClass, Data.Beacon),                // FLARE_DROP
};

char const * EventClass::EventNames[EventClass::LAST_EVENT] = {
	"EMPTY",
	"POWERON",
	"POWEROFF",
	"ALLY",
	"MEGAMISSION",
	"MEGAMISSION_F",
	"IDLE",
	"SCATTER",
	"DESTRUCT",
	"DEPLOY",
	"PLACE",
	"OPTIONS",
	"GAMESPEED",
	"PRODUCE",
	"SUSPEND",
	"ABANDON",
	"PRIMARY",
	"SPECIAL_PLACE",
	"EXIT",
	"ANIMATION",
	"REPAIR",
	"SELL",
	"SELLCELL",
	"SPECIAL",
	"FRAMESYNC",
	"MESSAGE",
	"RESPONSE_TIME",
	"FRAMEINFO",
	"SAVEGAME",
	"ARCHIVE",
	"ADDPLAYER",
	"TIMING",
	"PROCESS_TIME",
	"PAGEUSER",
	"REMOVEPLAYER",
	"LATENCYFUDGE",
	"BEACON_PLACE",
	"BEACON_REMOVE",
	"BEACON_TEXT",
	"TAUNT",
	"DROP_SET_LZ",
	"CHEATS",
	"DROP_MANIFEST",
	"REVERSE_MOVE",
	"PRONE_HOLD",
	"HORDE_SEND_NOW",
	"HORDE_VOTE_HARDER",
	"BUILD_QUEUE",
	"WALL_PLAN",
	"PAVE_PLAN",
	"DROP_CUTOFF",
	"STANCE_SET",
	"DROP_REPORT",
	"DROP_QUERY",
	"DROP_NEED",
	"DROP_RELAY",
	"LIGHT_MODE",
	"UPGRADE_SELL",
	"CLIFF_JUMP",
	"DONATE",
	"EJECT_PASSENGER",
	"FLARE_DROP",
};

static_assert(offsetof(EventClass, Data.DropCutoff.Delay) - offsetof(EventClass, Data.DropCutoff) ==
	offsetof(EventClass, Data.FrameInfo.Delay) - offsetof(EventClass, Data.FrameInfo),
	"DROP_CUTOFF must keep the FRAMEINFO delay offset");
static_assert(size_of(EventClass, Data.DropCutoff) == size_of(EventClass, Data.FrameInfo));
