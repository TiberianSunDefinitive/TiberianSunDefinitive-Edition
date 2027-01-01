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

/* $Header: /CounterStrike/EVENT.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : EVENT.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 12/09/94                                                     *
 *                                                                                             *
 *                  Last Update : November 10, 1995 [BRR]                                      *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   EventClass::EventClass -- Construct an id and cell based event.                           *
 *   EventClass::EventClass -- Construct simple target type event.                             *
 *   EventClass::EventClass -- Constructor for mission change events.                          *
 *   EventClass::EventClass -- Constructor for navigation computer events.                     *
 *   EventClass::EventClass -- Constructor for object types affecting cells event.             *
 *   EventClass::EventClass -- Constructor for sidebar build events.                           *
 *   EventClass::EventClass -- Constructs event to transfer special flags.                     *
 *   EventClass::EventClass -- Default constructor for event objects.                          *
 *   EventClass::EventClass -- Event for sequencing animations.                                *
 *   EventClass::EventClass -- Megamission assigned to unit.                                   *
 *   EventClass::Execute -- Execute a queued command.                                          *
 *   EventClass::EventClass -- construct a variable-sized event                                *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "event.h"

#include "aircraft.h"
#include "airctype.h"
#include "airdeploy.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "beacon.h"
#include "flare.h"
#include "building.h"
#include "blight.h"
#include "cell.h"
#include "cliffjump.h"
#include "cheats.h"
#include "conquer.h"
#include "coord.h"
#include "data.h"
#include "dbgprint.h"
#include "foot.h"
#include "goptions.h"
#include "horde.h"
#include "buildplan.h"
#include "paveplan.h"
#include "cmdstats.h"
#include "house.h"
#include "hud.h"
#include "infantry.h"
#include "language/language.h"
#include "mouse.h"
#include "netsemantic.h"
#include "nettiming.h"
#include "queue.h"
#include "rules.h"
#include "rulegate.h"
#include "savemgr.h"
#include "scenario.h"
#include "session.h"
#include "startdelivery.h"
#include "stats.h"
#include "super.h"
#include "suprtype.h"
#include "surface.h"
#include "taunt.h"
#include "teamfunds.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "upgradesellorder.h"
#include "vox.h"

#include "color.hh"
#include "house.hh"
#include "ramp.hh"
#include "special.hh"
#include "gamemode.h"


namespace {
	enum class EventRejectReason : unsigned int {
		InvalidType,
		InvalidOrigin,
		MissingOrigin,
		InvalidAllyHouse,
		InvalidAnimationType,
		InvalidAnimationOwner,
		InvalidProductionSelector,
		InvalidSuperWeapon,
		InvalidMission,
		InvalidGameSpeed,
		InvalidRemovedHouse,
		InvalidLatencyFudge,
		UnauthorizedSubject,
		UnauthorizedTiming,
		InvalidTimingValues,
		ObserverGameplay,
		NotInNetworkGames,
		RemovalNotAllowed,
		AllianceNotAllowed,
		SaveTooSoon,
		TargetOffMap,
		Count,
	};

	char const * const EventRejectReasonNames[] = {
		"invalid type",
		"invalid origin",
		"missing origin",
		"invalid ally house",
		"invalid animation type",
		"invalid animation owner",
		"invalid production selector",
		"invalid super weapon",
		"invalid mission",
		"invalid game speed",
		"invalid removed house",
		"invalid latency fudge",
		"unauthorized subject",
		"unauthorized timing",
		"invalid timing values",
		"gameplay order from an observer",
		"order not used in network games",
		"removal of a player who has not left",
		"alliance change not allowed in this match",
		"match save too soon after the last one",
		"target off the map",
	};

	static_assert(ARRAY_SIZE(EventRejectReasonNames) == (int)EventRejectReason::Count);
	unsigned int EventRejectCounts[(unsigned int)EventRejectReason::Count] = {};


	/// <summary>Records a rejected synchronized event.</summary>
	void Log_Event_Rejection(EventRejectReason reason, unsigned int type, int origin, int detail)
	{
		unsigned int const reason_index = (unsigned int)reason;
		unsigned int const count = ++EventRejectCounts[reason_index];
		if (count == 0 || (count & (count - 1)) != 0) {
			return;
		}

		DebugString("Rejected network event: %s, type %u, origin %d, detail %d (count %u)\n",
			EventRejectReasonNames[reason_index], type, origin, detail, count);
	}


	// Abandon_Production takes this in place of a heap index to mean whatever its factory
	// currently holds.
	constexpr int PRODUCTION_ID_NONE = -1;


	bool Production_Type_Is_Valid(RTTIType type)
	{
		switch (type) {
			case RTTI_UNIT:
			case RTTI_UNITTYPE:
			case RTTI_INFANTRY:
			case RTTI_INFANTRYTYPE:
			case RTTI_BUILDING:
			case RTTI_BUILDINGTYPE:
			case RTTI_AIRCRAFT:
			case RTTI_AIRCRAFTTYPE:
				return(true);

			default:
				return(false);
		}
	}


	/// <summary>Accepts a type and heap index that resolve to an object type, or the abandon sentinel with a buildable type.</summary>
	bool Production_Selector_Is_Valid(RTTIType type, int id, bool allow_sentinel)
	{
		if (allow_sentinel && id == PRODUCTION_ID_NONE) {
			return(Production_Type_Is_Valid(type));
		}
		return(Fetch_Techno_Type(type, id) != NULL);
	}


	/// <summary>Is this a mission a player's order gives? The game assigns the others itself, such as a weapon's launch, a sale or a retreat.</summary>
	bool Is_Ordered_Mission(MissionType mission)
	{
		switch (mission) {
			case MISSION_ATTACK:
			case MISSION_MOVE:
			case MISSION_QMOVE:
			case MISSION_GUARD:
			case MISSION_ENTER:
			case MISSION_CAPTURE:
			case MISSION_HARVEST:
			case MISSION_GUARD_AREA:
			case MISSION_UNLOAD:
			case MISSION_SABOTAGE:
			case MISSION_PATROL:
				return(true);

			default:
				return(false);
		}
	}


	/// <summary>Resolves the object controlled by an ownership-gated event.</summary>
	TechnoClass * Event_Subject(EventClass const & event, bool & requires_ownership)
	{
		requires_ownership = true;
		switch (event.Type) {
			case EventClass::POWERON:
			case EventClass::POWEROFF:
			case EventClass::REPAIR:
			case EventClass::PRIMARY:
			case EventClass::IDLE:
			case EventClass::DEPLOY:
			case EventClass::SCATTER:
			case EventClass::SELL:
				return(event.Data.Target.Whom.As_Techno());

			case EventClass::ARCHIVE:
			case EventClass::REVERSE_MOVE:
			case EventClass::CLIFF_JUMP:
			case EventClass::EJECT_PASSENGER:
				return(event.Data.NavCom.Whom.As_Techno());

			case EventClass::PRONE_HOLD:
			case EventClass::STANCE_SET:
			case EventClass::LIGHT_MODE:
				return(event.Data.Stance.Whom.As_Techno());

			case EventClass::UPGRADE_SELL:
				return(event.Data.UpgradeSell.Whom.As_Techno());

			case EventClass::MEGAMISSION:
			case EventClass::MEGAMISSION_F:
				return(event.Data.MegaMission.Whom.As_Techno());

			default:
				requires_ownership = false;
				return(NULL);
		}
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Constructs event to transfer special flags.                       *
 *                                                                                             *
 *    This constructs an event that will transfer the special flags.                           *
 *                                                                                             *
 * INPUT:   data  -- The special flags to be transported to all linked computers.              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, SpecialClass data)
{
	if (index >= 0) {
		ID = index;
		Type = SPECIAL;
		Data.Options.Data = data;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Construct simple target type event.                               *
 *                                                                                             *
 *    This will construct a generic event that needs only a target parameter. The actual       *
 *    event and target values are specified as parameters.                                     *
 *                                                                                             *
 * INPUT:   type  -- The event type to construct.                                              *
 *                                                                                             *
 *          target-- The target value that this event is to apply to.                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, TargetClass target)
{
#ifdef _DEBUG
	DebugString("Adding event %s\n", EventNames[type]);
#endif

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.Target.Whom = target;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/// <summary>
/// Constructs a simple cell type event.
/// This will construct a generic event that needs only a cell parameter. The actual
/// event and cell values are specified as parameters.
/// </summary>
/// <param name="index">The house index of the player originating this event.</param>
/// <param name="type">The event type to construct.</param>
/// <param name="cell">The cell that this event is to apply to.</param>
EventClass::EventClass(int index, unsigned char type, Cell const & cell)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.SellCell.Where = cell;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Default constructor for event objects.                            *
 *                                                                                             *
 *    This constructs a simple event object that requires no parameters other than the         *
 *    type of event it is.                                                                     *
 *                                                                                             *
 * INPUT:   type  -- The type of event to construct.                                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Constructor for general-purpose-data events.                      *
 *                                                                                             *
 * INPUT:   type  -- The type of event to construct.                                           *
 *            val   -- data value                                                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, int val)
{
	DebugString("Adding event %s\n", EventNames[type]);
	if (index >= 0) {
		ID = index;
		Type = type;
		Data.General.Value = val;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;

	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Constructor for navigation computer events.                       *
 *                                                                                             *
 *    Constructor for events that are used to assign the navigation computer.                  *
 *                                                                                             *
 * INPUT:   type     -- The type of event (this constructor can be used by other navigation    *
 *                      type events).                                                          *
 *                                                                                             *
 *          src      -- The object that the event should apply to.                             *
 *                                                                                             *
 *          dest     -- The destination (or target) that the event needs to complete.          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, TargetClass src, TargetClass dest)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.NavCom.Whom = src;
		Data.NavCom.Where = dest;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Event for sequencing animations.                                  *
 *                                                                                             *
 *    This constructor is used for animations that must be created through the event system.   *
 *                                                                                             *
 * INPUT:   anim  -- The animation that will be created.                                       *
 *                                                                                             *
 *          coord -- The location where the animation is to be created.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, AnimType anim, HousesType owner, Coord const & coord)
{
	DebugString("Adding event ANIMATION\n");

	if (index >= 0) {
		ID = index;
		Type = ANIMATION;
		Data.Anim.What = anim;
		Data.Anim.Owner = owner;
		Data.Anim.Where = coord;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Megamission assigned to unit.                                     *
 *                                                                                             *
 *    This is the event that is used to assign most missions to units. It combines both the    *
 *    mission and the target (navcom and tarcom).                                              *
 *                                                                                             *
 * INPUT:   src      -- The object that this mission is to apply to.                           *
 *                                                                                             *
 *          mission  -- The mission to assign to this object.                                  *
 *                                                                                             *
 *          target   -- The target to assign to this object's TarCom.                          *
 *                                                                                             *
 *          destination -- The destination to assign to this object's NavCom.                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, TargetClass src, MissionType mission, TargetClass target, TargetClass destination)
{
	if (index >= 0) {
		ID = index;
		Type = MEGAMISSION;
		Data.MegaMission.Whom = src;
		Data.MegaMission.Mission = mission;
		Data.MegaMission.Target = target;
		Data.MegaMission.Destination = destination;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Megamission assigned to unit.                                     *
 *                                                                                             *
 *    This is the event that is used to assign most missions to units. It combines both the    *
 *    mission and the target (navcom and tarcom).  This variation is used for formation moves. *
 *                                                                                             *
 * INPUT:   src      -- The object that this mission is to apply to.                           *
 *                                                                                             *
 *          mission  -- The mission to assign to this object.                                  *
 *                                                                                             *
 *          target   -- The target to assign to this object's TarCom.                          *
 *                                                                                             *
 *          destination -- The destination to assign to this object's NavCom.                  *
 *                                                                                             *
 *          speed    -- The formation override speed for this move.                            *
 *                                                                                             *
 *          maxspeed -- The formation override maximum speed for this move.                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, TargetClass src, MissionType mission, TargetClass target, TargetClass destination, SpeedType speed, MPHType maxspeed)
{
	DebugString("Adding event MEGAMISSION_F\n");

	if (index >= 0) {
		ID = index;
		Type = MEGAMISSION_F;
		Data.MegaMission_F.Whom = src;
		Data.MegaMission_F.Mission = mission;
		Data.MegaMission_F.Target = TargetClass(target);
		Data.MegaMission_F.Destination = TargetClass(destination);
		Data.MegaMission_F.Speed = speed;
		Data.MegaMission_F.MaxSpeed = maxspeed;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Constructor for sidebar build events.                             *
 *                                                                                             *
 *    This constructor is used for events that deal with an object type and an object ID.      *
 *    Typically, this is used exclusively by the sidebar.                                      *
 *                                                                                             *
 * INPUT:   type     -- The event type of this object.                                         *
 *                                                                                             *
 *          object   -- The object type number.                                                *
 *                                                                                             *
 *          id       -- The object sub-type number.                                            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, RTTIType object, int id)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.Specific.Type = object;
		Data.Specific.ID = id;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Constructor for object types affecting cells event.               *
 *                                                                                             *
 *    This constructor is used for those events that have an object type and associated cell.  *
 *    Typically, this is for building placement after construction has completed.              *
 *                                                                                             *
 * INPUT:   type     -- The event type for this object.                                        *
 *                                                                                             *
 *          object   -- The object type number (actual object is probably inferred from the    *
 *                      sidebar data).                                                         *
 *                                                                                             *
 *          cell     -- The cell location where this event is to occur.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, RTTIType object, Cell const & cell)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.Place.Type = object;
		Data.Place.Where = cell;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- Construct an id and cell based event.                             *
 *                                                                                             *
 *    This constructor is used for those events that require an ID number and a cell location. *
 *                                                                                             *
 * INPUT:   type  -- The event type this will be.                                              *
 *                                                                                             *
 *          id    -- The arbitrary id number to assign.                                        *
 *                                                                                             *
 *          cell  -- The location for this event.                                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, int id, Cell const & cell)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.Special.ID 	= id;
		Data.Special.Where = cell;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::EventClass -- construct a variable-sized event                                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      ptr      ptr to data associated with this event                                        *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/10/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
EventClass::EventClass(int index, unsigned char type, void * ptr, unsigned int size)
{
	DebugString("Adding event %s\n", EventNames[type]);

	if (index >= 0) {
		ID = index;
		Type = type;
		Data.Variable.Pointer = ptr;
		Data.Variable.Size = size;
		Frame = ::Frame;
	} else {
		ID = -1;
		Type = EMPTY;
		Frame = ::Frame;
	}
}


/***********************************************************************************************
 * EventClass::Execute -- Execute a queued command.                                            *
 *                                                                                             *
 *    This routine executes an event. The even must already have been confirmed by any         *
 *    remote machine before calling this routine.                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void EventClass::Execute(void)
{
	TechnoClass * techno = NULL;
	BuildingClass * building = NULL;
	AnimClass * anim = NULL;
	if (Type == EMPTY || Type >= LAST_EVENT) {
		Log_Event_Rejection(EventRejectReason::InvalidType, Type, -1, Type);
		return;
	}
	if (!NetSemantic::Index_Is_Valid(ID, Houses.Count())) {
		Log_Event_Rejection(EventRejectReason::InvalidOrigin, Type, ID, ID);
		return;
	}
	if (Houses[ID] == NULL) {
		Log_Event_Rejection(EventRejectReason::MissingOrigin, Type, ID, ID);
		return;
	}

	HouseClass * house = Houses[ID];

	/*
	**	An observer watches and never plays: only the session events every seat sends (leaving,
	**	game speed, timing, saving) are carried out for it, whatever its client asks for.
	*/
	if (house->IsObserver) {
		switch (Type) {
			case EXIT:
			case OPTIONS:
			case GAMESPEED:
			case RESPONSE_TIME:
			case SAVEGAME:
			case ADDPLAYER:
			case REMOVEPLAYER:
			case TIMING:
			case PROCESS_TIME:
				break;

			default:
				Log_Event_Rejection(EventRejectReason::ObserverGameplay, Type, ID, Type);
				return;
		}
	}

	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		bool requires_ownership = false;
		TechnoClass * subject = Event_Subject(*this, requires_ownership);
		if (requires_ownership) {
			if (subject == NULL || !subject->IsActive || subject->Strength <= 0) {
				return;
			}
			int const owner = subject->House != NULL ? subject->House->HeapID : -1;
			if (!NetSemantic::Subject_Owner_Is_Valid(ID, owner)) {
				Log_Event_Rejection(EventRejectReason::UnauthorizedSubject, Type, ID, owner);
				return;
			}
		}
	}
	if (StartDelivery::Refuses_Event(Type)) {
		return;
	}
	CommandStats::Count(house, *this);
	HouseClass * hptr = NULL;
	const char *str = NULL;
//	Cell cell;
//	Coord coord;
	char txt[256];
	char msg[256];
//	bool formation = false;
	int i;
	int index;
	unsigned int ul;
//	RTTIType rt;

	//if (Debug_Print_Events) {
	//	printf("(%d) Executing %s ID:%d Frame:%d ",
	//		::Frame, EventNames[Type], ID, Frame);
	//}

	switch (Type) {

		case POWERON:
			building = Data.Target.Whom.As_Building();
			if (building && building->IsActive && !building->IsInLimbo && !building->Class->IsFirestormWall) {
				building->Turn_On(true);
			}
			break;

		case POWEROFF:
			building = Data.Target.Whom.As_Building();
			if (building && building->IsActive && !building->IsInLimbo && !building->Class->IsFirestormWall) {
				building->Turn_Off(true);
			}
			break;

		/*
		**	Update the archive target for this building.
		*/
		case ARCHIVE:
			if (Data.NavCom.Where.Is_Off_Map()) {
				Log_Event_Rejection(EventRejectReason::TargetOffMap, Type, ID, (int)Data.NavCom.Where.Value());
				break;
			}
			techno = Data.NavCom.Whom.As_Techno();
			if (techno && techno->IsActive) {
				if (techno->Mission == MISSION_DECONSTRUCTION || techno->MissionQueue == MISSION_DECONSTRUCTION) {
					break;
				}
				techno->ArchiveTarget = Data.NavCom.Where.As_Abstract();
			}
			break;

		/*
		**	Make or break alliance.
		*/
		case ALLY:
			index = Data.General.Value;
			if (!NetSemantic::Index_Is_Valid(index, Houses.Count()) || Houses[index] == NULL) {
				Log_Event_Rejection(EventRejectReason::InvalidAllyHouse, Type, ID, index);
				break;
			}
			if (!house->Can_Change_Alliance(Houses[index])) {
				Log_Event_Rejection(EventRejectReason::AllianceNotAllowed, Type, ID, index);
				break;
			}
			hptr = Houses[index];
			if (house->Is_Ally(hptr)) {
				house->Make_Enemy((HousesType)index);
			} else {
				house->Make_Ally((HousesType)index);
			}
			break;

		/*
		**	Special self destruct action requested. This is active in the multiplayer mode.
		*/
		case DESTRUCT:
			Speech_Note_Resign(house);
			if (house->Flag_To_Die() && house == PlayerPtr && !house->IsDefeated && !house->IsObserver) {
				Hud_Banner(false, TXT_LOST);
			}
			break;

		/*
		**	Update the special control flags. This is necessary so that in a multiplay
		**	game, all machines will agree on the rules. If these options change during
		**	game play, then all players are informed that options have changed.
		*/
		case SPECIAL:
			if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
				Log_Event_Rejection(EventRejectReason::NotInNetworkGames, Type, ID, Type);
				break;
			}
			if (house != NULL) {
				Special = Data.Options.Data;
				Scen->Special = Data.Options.Data;

				snprintf(txt, sizeof(txt), Fetch_String(TXT_SPECIAL_WARNING), (char const *)house->IniName);
				Session.Messages.Add_Message(NULL, 0, txt,
					house->Scheme,
					TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), 1200);
				Map.Flag_To_Redraw();
			}
			break;

		/*
		**	Starts or stops repair on the specified object. This event is triggered by the
		**	player clicking the repair wrench on a building.
		*/
		case REPAIR:
			techno = Data.Target.Whom.As_Techno();
			if (techno && techno->IsActive) {
				techno->Repair(-1);
			}
			break;

		/*
		**	Tells a building/unit to sell. This event is triggered by the player clicking the
		**	sell animating cursor over the building or unit.
		*/
		case SELL:
			techno = Data.Target.Whom.As_Techno();
			if (techno && techno->IsActive && techno->House != NULL
				&& (techno->House->HeapID == ID || (Session.Type == GAME_NORMAL && techno->House->Is_Player_Control()))) {
				if (techno->RTTI == RTTI_BUILDING || techno->Can_Demolish()) {
					techno->Sell_Back(-1);
				}
			} else {
//				if (Is_Target_Cell(Data.Target.Whom)) {
//					Houses.Raw_Ptr(ID)->Sell_Wall(As_Cell(Data.Target.Whom));
//				}
			}
			break;

		/*
		**	Tells the wall at the specified location to sell off.
		*/
		case SELLCELL:
		{
//			cell = Data.SellCell.Cell;
			Cell const wall(Data.SellCell.Where.X, Data.SellCell.Where.Y);
			if (Map.Is_Valid(wall)) {
				HousesType const owner = Map[wall].Owner;
				// A wall is sold by its owner; in the campaign also by the player for another house under his control.
				if (owner == house->HeapID || (Session.Type == GAME_NORMAL && owner != HOUSE_NONE && Houses[owner]->Is_Player_Control())) {
					house->Sell_Wall(wall, false);
				}
			}
			break;
		}

		/*
		**	This even is used to trigger an animation that is generated as a direct
		**	result of player intervention.
		*/
		case ANIMATION:
		{
			if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
				Log_Event_Rejection(EventRejectReason::NotInNetworkGames, Type, ID, Type);
				break;
			}
			int const animation_type = (int)Data.Anim.What;
			int const owner = (int)Data.Anim.Owner;
			if (!NetSemantic::Animation_Type_Is_Valid(animation_type, ANIM_NONE, AnimTypes.Count()) ||
				(animation_type != ANIM_NONE && AnimTypes[animation_type] == NULL)) {
				Log_Event_Rejection(EventRejectReason::InvalidAnimationType, Type, ID, animation_type);
				break;
			}
			if (!NetSemantic::Animation_Owner_Is_Valid(owner, HOUSE_NONE, Houses.Count()) ||
				(owner != HOUSE_NONE && Houses[owner] == NULL)) {
				Log_Event_Rejection(EventRejectReason::InvalidAnimationOwner, Type, ID, owner);
				break;
			}

			Coord coord(Data.Anim.Where.X, Data.Anim.Where.Y);
			coord.Z = Map.Get_Height_GL(coord);
			if (Map[coord].IsUnderBridge) {
				coord.Z += BRIDGE_LEPTON_HEIGHT;
			}
			if (Data.Anim.What == ANIM_NONE) {
				anim = new AnimClass(Rule->MoveFlash, coord);
			} else {
				anim = new AnimClass(AnimTypes[Data.Anim.What], coord);
			}
			if (anim) {
				if (owner != HOUSE_NONE && !Houses[owner]->Is_Player_Control()) {
					anim->Make_Invisible();
				}
			}
			break;
		}

		/*
		**	This event will place the specified object at the specified location.
		**	The event is used to place newly constructed buildings down on the map. The
		**	object type is specified. From this object type, the house can determine the
		**	exact factory and real object pointer to use.
		*/
		case PLACE:
			house->Place_Object(Data.Place.Type, Cell(Data.Place.Where.X, Data.Place.Where.Y));
			break;

		/*
		**	This event starts production of the specified object type. The house can
		**	determine from the type and ID value, what object to begin production on and
		**	what factory to use.
		*/
		case PRODUCE:
			if (!Production_Selector_Is_Valid(Data.Specific.Type, Data.Specific.ID, false)) {
				Log_Event_Rejection(EventRejectReason::InvalidProductionSelector, Type, ID, Data.Specific.ID);
				break;
			}
			house->Begin_Production(Data.Specific.Type, Data.Specific.ID);
			break;

		/*
		**	This event is generated when the player puts production on hold. From the
		**	object type, the factory can be inferred.
		*/
		case SUSPEND:
			house->Suspend_Production(Data.Specific.Type, Data.Specific.ID);
			break;

		/*
		**	This event is generated when the player cancels production of the specified
		**	object type. From the object type, the exact factory can be inferred.
		*/
		case ABANDON:
			if (!Production_Selector_Is_Valid(Data.Specific.Type, Data.Specific.ID, true)) {
				Log_Event_Rejection(EventRejectReason::InvalidProductionSelector, Type, ID, Data.Specific.ID);
				break;
			}
			house->Abandon_Production(Data.Specific.Type, Data.Specific.ID);
			break;

		/*
		**	Toggles the primary factory state of the specified building.
		*/
		case PRIMARY:
			{
				BuildingClass * building = Data.Target.Whom.As_Building();
				if (building && building->IsActive) {
					building->Toggle_Primary();
				}
			}
			break;

		/*
		**	This is the general purpose mission control event. Most player
		**	action routes through this event. It sets a unit's mission, TarCom,
		**	and NavCom to the values specified.
		*/
		case MEGAMISSION_F:
#if 0
			techno = Data.MegaMission_F.Whom.As_Techno();
			if (techno && techno->IsActive && techno->Is_Foot()) {
				((FootClass *)techno)->IsFormationMove = true;
				((FootClass *)techno)->FormationSpeed = Data.MegaMission_F.Speed;
				((FootClass *)techno)->FormationMaxSpeed = Data.MegaMission_F.MaxSpeed;
				FormMove = true;
				FormSpeed = Data.MegaMission_F.Speed;
				FormMaxSpeed = Data.MegaMission_F.MaxSpeed;
				formation = true;
			}
#endif
			// Fall thru to next case...

		case MEGAMISSION:
			if (!NetSemantic::Mission_Is_Valid(Data.MegaMission.Mission, MISSION_NONE, MISSION_COUNT) || !Is_Ordered_Mission(Data.MegaMission.Mission)) {
				Log_Event_Rejection(EventRejectReason::InvalidMission, Type, ID, Data.MegaMission.Mission);
				break;
			}
			if (Data.MegaMission.Target.Is_Off_Map() || Data.MegaMission.Destination.Is_Off_Map()) {
				Log_Event_Rejection(EventRejectReason::TargetOffMap, Type, ID, Data.MegaMission.Mission);
				break;
			}
			//if (Debug_Print_Events) {
			//	printf("Whom:%x Tgt:%x Dest:%x ",
			//		Data.MegaMission.Whom.As_TARGET(),
			//		Data.MegaMission.Target.As_TARGET(),
			//		Data.MegaMission.Destination.As_TARGET());
			//}
			techno = Data.MegaMission.Whom.As_Techno();
			if (techno != NULL && techno->IsActive && techno->Strength > 0 && !techno->IsInLimbo) {

				/*
				**	Fetch a pointer to the object of the mission. If there is an error with
				**	this object, such as it is dead, then bail.
				*/
				ObjectClass * object = NULL;
				if (Data.MegaMission.Target.Is_Valid()) {
					object = Data.MegaMission.Target.As_Object();
					if (object != NULL && (!object->IsActive || object->Strength == 0 || object->IsInLimbo)) {
						break;
//						object = NULL;
//						Data.MegaMission.Target.Invalidate();
					}
				}

				/*
				**	If the destination target is invalid because the object is dead, then
				**	bail from processing this mega mission.
				*/
				if (Data.MegaMission.Destination.Is_Valid()) {
					object = Data.MegaMission.Destination.As_Object();
					if (object != NULL && (!object->IsActive || object->Strength == 0 || object->IsInLimbo)) {
						break;
//						object = NULL;
//						Data.MegaMission.Destination.Invalidate();
					}
				}

				/*
				**	A game mode's truce (gamemode.h): no order against another player's units or
				**	structures (attack, capture, infiltrate, enter) until it ends. Decided here, in
				**	the lockstep, so every machine drops the same orders.
				*/
				if (GameModes::Truce_Between(techno->House, Data.MegaMission.Target.As_Abstract())
					|| GameModes::Truce_Between(techno->House, Data.MegaMission.Destination.As_Abstract())) {
					break;
				}

				if (Data.MegaMission.Mission == MISSION_ENTER && techno->CurrentMission == MISSION_ENTER && techno->Is_Foot()) {
					AbstractClass * target = Data.MegaMission.Destination.As_Abstract();
					if (target != NULL && target->RTTI == RTTI_BUILDING && techno->Contact_With_Whom() == target) {
						break;
					}
				}

				/*
				**	Break any existing tether or team contact, since it is now invalid.
				*/
				if (!techno->IsTethered) {
					techno->Transmit_Message(RADIO_OVER_OUT);
				} else {
					TechnoClass * radio = techno->Contact_With_Whom();
					if (radio != NULL && radio->IsActive) {
						BuildingClass * building = dynamic_cast<BuildingClass *>(radio); /// Note, not As_BuildingClass(), that uses Abstract to Building, this is Techno to Building
						if (building != NULL && building->Class->IsRefinery) {
							techno->Transmit_Message(RADIO_OVER_OUT);
							techno->IsTethered = false;
						}
					}
				}
				if (techno->NearbyObject != NULL) {
					techno->NearbyObject = NULL;
				}
				if (techno->Is_Foot()) {
					//if (!formation) ((FootClass *)techno)->IsFormationMove = false;
					if (((FootClass *)techno)->Team && Data.MegaMission.Mission != MISSION_UNLOAD) {
						((FootClass *)techno)->Team->Remove((FootClass *)techno);
					}
				}

				if (object != NULL) {
					if (PlayerPtr->Is_Ally(techno)) {
						object->Clicked_As_Target();
					}
				}

				/*
				**	Test to see if the navigation target should really be queued rather
				**	than assigned to the object. This would be the case if this is a
				**	special queued move mission and there is already a valid navigation
				**	target for this unit.
				*/
				bool q = (Data.MegaMission.Mission == MISSION_QMOVE);

				// A craft keeps the move it is flying, so a queued point must not start its mission over.
				AircraftClass * const queued_craft = (q && techno->RTTI == RTTI_AIRCRAFT) ? static_cast<AircraftClass *>(techno) : NULL;
				if (queued_craft == NULL) {
					techno->Assign_Mission((MissionType)Data.MegaMission.Mission);
				}

				FootClass * foot = dynamic_cast<FootClass *>(techno); /// Note, not As_FootClass(), that uses Abstract to Foot, this is Techno to Foot
				if (foot != NULL) {
					foot->SuspendedNavCom = NULL;
					foot->ReverseCell = NULL;
					foot->IsHoldingHill = false;
					foot->Restart_Approach();
					foot->AttackOrderFrame = (Data.MegaMission.Mission == MISSION_ATTACK) ? ::Frame : -1;
					foot->EscortGroupFrame = -1;
					foot->EscortPost = Cell(0, 0);
					if (Data.MegaMission.Mission == MISSION_ENTER) {
						foot->EscortCohort = -1;
					} else if (Rule->HealerEscort && foot->RTTI != RTTI_AIRCRAFT && !foot->Is_Escort_Healer()
						&& (Data.MegaMission.Mission == MISSION_ATTACK || Data.MegaMission.Mission == MISSION_PATROL || Data.MegaMission.Mission == MISSION_MOVE)) {
						foot->OrderGroupFrame = ::Frame;
						for (int idx = 0; idx < Feet.Count(); idx++) {
							FootClass const * other = Feet[idx];
							if (other != NULL && other->House == foot->House && other->EscortGroupFrame == ::Frame) {
								foot->EscortCohort = ::Frame;
								break;
							}
						}
					}
				}
				techno->SuspendedTarCom = NULL;

				/*
				**	Guard area mode is handled with care. The specified target is actually
				**	assigned as the location that should be guarded. In addition, the
				**	movement destination is immediately set to this new location.
				*/
				if (Data.MegaMission.Mission == MISSION_GUARD_AREA && techno->Is_Foot()) {
					if (techno->RTTI == RTTI_AIRCRAFT) {
						foot->Clear_Navigation_List();
					}
					techno->Assign_Target(NULL);
					techno->Assign_Destination(Data.MegaMission.Target.As_Abstract());
					techno->ArchiveTarget = Data.MegaMission.Target.As_Abstract();

					/*
					**	A healer guarding itself with a destination was in a group ordered
					**	to attack, attack-move, or patrol (DisplayClass::Active_Click): it escorts
					**	the cohort ordered on this frame (FootClass::Escort_Group_AI).
					*/
					if (Rule->HealerEscort && foot != NULL && Data.MegaMission.Destination.Is_Valid() && Data.MegaMission.Target.As_Abstract() == techno && foot->Is_Escort_Healer()) {
						foot->Assign_Destination(NULL);
						foot->EscortGroupFrame = ::Frame;
						foot->EscortCohort = -1;
						for (int idx = 0; idx < Feet.Count(); idx++) {
							FootClass * other = Feet[idx];
							if (other != NULL && other != foot && other->House == foot->House
								&& other->RTTI != RTTI_AIRCRAFT && !other->Is_Escort_Healer()
								&& (other->OrderGroupFrame == ::Frame || other->AttackOrderFrame == ::Frame)) {
								other->EscortCohort = ::Frame;
							}
						}
					}
				} else {
					if (foot != NULL) {
						foot->ArchiveTarget = NULL;
					}
					if (queued_craft != NULL) {
						queued_craft->Queue_Flight(Data.MegaMission.Destination.As_Abstract());
					} else if (q && foot != NULL) {
						foot->Queue_Navigation_List(Data.MegaMission.Destination.As_Abstract());
					} else {
						if (foot != NULL) {
							foot->Clear_Navigation_List();
						}
						techno->Assign_Target(Data.MegaMission.Target.As_Abstract());
						if (techno->RTTI == RTTI_BUILDING && Session.Type != GAME_NORMAL && techno->House->Is_Human_Player()) {
							((BuildingClass *)techno)->IsTargetOrdered = techno->TarCom != NULL && Data.MegaMission.Mission == MISSION_ATTACK;
						}
						techno->Assign_Destination(Data.MegaMission.Destination.As_Abstract());
					}
				}

#ifdef NEVER
				if ((techno->What_Am_I() == RTTI_UNIT || techno->What_Am_I() == RTTI_INFANTRY) &&
						Data.MegaMission.Mission == MISSION_GUARD_AREA) {

					((FootClass *)techno)->ArchiveTarget = Data.MegaMission.Destination;
				}
#endif
			}
			break;

		/*
		**	Request that the unit/infantry/aircraft go into idle mode.
		*/
		case IDLE:
			techno = Data.Target.Whom.As_Techno();
			if (techno != NULL && techno->IsActive && !techno->IsInLimbo && !techno->IsTethered) {

				if (techno->CurrentMission == MISSION_CONSTRUCTION || techno->CurrentMission == MISSION_DECONSTRUCTION) {
					break;
				}

				if (!techno->IsOnBridge && Map[(Coord const &)techno->PositionCoord].Ramp == RAMP_NONE && techno->Is_On_Elevation()) {
					break;
				}

				if (techno->Is_Foot()) {
					((FootClass *)techno)->NavQueue.Clear();
					((FootClass *)techno)->Clear_Navigation_List();
					((FootClass *)techno)->CurrentPath = PATH_NONE;
					((FootClass *)techno)->NextWaypoint = 0;
					((FootClass *)techno)->WaypointOffsetCell = Cell(0, 0);
					((FootClass *)techno)->WaypointTargetCell = Cell(0, 0);
					((FootClass *)techno)->IsHoldingHill = false;
					((FootClass *)techno)->ReverseCell = NULL;
					((FootClass *)techno)->Stance = Stance::After_Stop(((FootClass *)techno)->Stance);
					if (((FootClass *)techno)->EscortGroupFrame >= 0) {
						techno->ArchiveTarget = &Map[techno->PositionCoord.As_Cell()];
					} else {
						techno->Assign_Archive_Target(NULL);
					}
					((FootClass *)techno)->EscortGroupFrame = -1;
					((FootClass *)techno)->EscortPost = Cell(0, 0);
				} else {
					techno->Assign_Archive_Target(NULL);
				}
				techno->NearbyObject = NULL;
				techno->Transmit_Message(RADIO_OVER_OUT);
				techno->Assign_Destination(NULL);
				techno->Assign_Target(NULL);
				// A harvester keeps the original rule: heading for a refinery it must not be parked on guard in front of a bay.
				bool const stop_guards = (techno->RTTI == RTTI_UNIT || techno->RTTI == RTTI_INFANTRY) && RuleGate::Stop_Guards_In_Place() && Rule->StopGuardsInPlace &&
					!(techno->RTTI == RTTI_UNIT && (((UnitClass *)techno)->Class->IsToHarvest || ((UnitClass *)techno)->Class->IsToVeinHarvest));
				if (stop_guards || (techno->RTTI == RTTI_UNIT && ((UnitClass *)techno)->Class->IsToHarvest && techno->CurrentMission == MISSION_HARVEST)) {
					techno->Assign_Mission(MISSION_GUARD);
					techno->Commence();
				}
			}
			break;

		case DEPLOY:
			techno = Data.Target.Whom.As_Techno();
			if (techno != NULL && techno->IsActive && !techno->IsInLimbo && !techno->IsTethered && techno->StunDuration == 0) {

				/*
				**	Deploy on a garrisoned civilian structure evacuates every occupant.
				**	Only the structure's owner may order it (the event carries the sender).
				*/
				if (techno->RTTI == RTTI_BUILDING) {
					BuildingClass * garrison = (BuildingClass *)techno;
					if (garrison->Class->CanBeOccupied && garrison->Cargo.How_Many() > 0 && garrison->House != NULL
						&& (garrison->House == house || (Session.Type == GAME_NORMAL && garrison->House->Is_Player_Control()))) {
						garrison->Evacuate_Garrison();
					}
					break;
				}

				if (!techno->Can_Deploy_Now()) {
					break;
				}

				if (techno->On_Ground() && !techno->IsOnBridge) {
					if (!Map[(Coord const &)techno->PositionCoord].Ramp != 0 && techno->Is_On_Elevation()) {
						break;
					}
				}

				if (techno->CurrentMission == MISSION_CONSTRUCTION || techno->CurrentMission == MISSION_DECONSTRUCTION
					|| !AirDeploy::Allows_Deploy_Event(
						techno->RTTI == RTTI_AIRCRAFT,
						techno->TClass->Max_Passengers() > 0,
						techno->RTTI == RTTI_AIRCRAFT && static_cast<AircraftClass const *>(techno)->Class->IsCarryall,
						techno->Cargo.How_Many(),
						techno->On_Ground(),
						techno->PositionCell != CELL_NONE && Map[techno->PositionCell].Cell_Building() != NULL)) {
					break;
				}

				bool should_unload = false;
				Cell cell = techno->PositionCell;
				if (cell == CELL_NONE || !techno->On_Ground()) {
					should_unload = true;
				} else {
					building = Map[cell].Cell_Building();
					if (building == NULL || !building->Class->IsWeaponsFactory) {
						should_unload = true;
					}
				}

				if (should_unload) {
					if (techno->Is_Foot()) {
						((FootClass *)techno)->IsHoldingHill = false;
						((FootClass *)techno)->ReverseCell = NULL;
					}
					techno->Transmit_Message(RADIO_OVER_OUT);
					techno->Assign_Destination(NULL);
					techno->Assign_Target(NULL);
					techno->Assign_Mission(MISSION_UNLOAD);
				}
			}
			break;

		/*
		**	Request that the unit/infantry/aircraft scatter from its current location.
		*/
		case SCATTER:
			techno = Data.Target.Whom.As_Techno();
			if (techno != NULL && techno->Is_Foot() && techno->IsActive && !techno->IsInLimbo && !techno->IsTethered) {
				((FootClass *)techno)->IsScattering = true;
				((FootClass *)techno)->IsHoldingHill = false;
				((FootClass *)techno)->ReverseCell = NULL;
				techno->Scatter(COORD_NONE, true, false);
			}
			break;

		/*
		**	If we are placing down the ion cannon blast then lets take
		**	care of it.
		*/
		case SPECIAL_PLACE: {
			if (!NetSemantic::Index_Is_Valid(Data.Special.ID, house->SuperWeapon.Count())) {
				Log_Event_Rejection(EventRejectReason::InvalidSuperWeapon, Type, ID, Data.Special.ID);
				break;
			}

			// A power without a targeting cursor is ordered with no cell.
			Cell const aim(Data.Special.Where.X, Data.Special.Where.Y);
			if (!Map.Is_Valid(aim) && (aim != CELL_NONE || house->SuperWeapon[Data.Special.ID]->Class->Action != ACTION_NONE)) {
				Log_Event_Rejection(EventRejectReason::TargetOffMap, Type, ID, Data.Special.ID);
				break;
			}
			house->Place_Special_Blast((SuperWeaponType)Data.Special.ID, aim);
			break;
		}

		/*
		**	Exit the game.
		**	Give parting message while palette is fading to black.
		*/
		case EXIT:
			//Theme.Queue_Song(THEME_NONE);
			//Stop_Speaking();
			//Speak(VOX_CONTROL_EXIT);
			//while (Is_Speaking()) {
			//	Call_Back();
			//}
			//GameActive = false;
			PlayerAborts = true;
			break;

		/*
		**	Process the options menu, unless we're playing back a recording.
		*/
		case OPTIONS:
			if (!Session.Play) {
				SpecialDialog = SDLG_OPTIONS;
			}
			break;

		/*
		**	Process the options Game Speed
		*/
		case GAMESPEED:
			if (!NetSemantic::Game_Speed_Is_Valid(Data.General.Value)) {
				Log_Event_Rejection(EventRejectReason::InvalidGameSpeed, Type, ID, Data.General.Value);
				break;
			}
			Options.GameSpeed = Data.General.Value;
			Session.Options.GameSpeed = Data.General.Value;

			house = Houses[ID];
			if (house != PlayerPtr && house != NULL) {
				str = Fetch_String(TXT_PLAYER_CHANGED_SPEED);
				if (str != NULL && strlen(str) != 0) {
					sprintf(msg, str, house->IniName.c_str());
					Session.Messages.Add_Message(NULL, 0, msg, house->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), Rule->MessageDelay * TICKS_PER_MINUTE);
				}
			}
			break;

		/*
		**	Adjust connection timing for multiplayer games
		*/
		case RESPONSE_TIME:
		{
			int const master = Drop_Timing_Master();
			if (!Session.Play && !NetSemantic::Timing_Authority_Is_Valid(ID, master)) {
				Log_Event_Rejection(EventRejectReason::UnauthorizedTiming, Type, ID, master);
				break;
			}
			if (!NetSemantic::Response_Time_Is_Valid(Data.FrameInfo.Delay, NETWORK_MIN_MAX_AHEAD, Session.FrameSendRate,
				Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP)) {
				Log_Event_Rejection(EventRejectReason::InvalidTimingValues, Type, ID, Data.FrameInfo.Delay);
				break;
			}
			Session.MaxAhead = Data.FrameInfo.Delay;
			break;
		}

		/*
		**	Save a multiplayer game (this event is only generated in multiplayer mode)
		*/
		case SAVEGAME:
			if (!SaveManager.Request_Player_Save()) {
				Log_Event_Rejection(EventRejectReason::SaveTooSoon, Type, ID, ::Frame);
				// Only the machine that asked shows the note.
				if (house == PlayerPtr) {
					Session.Messages.Add_Message(NULL, 0, "The match was saved moments ago.", house->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
				}
			}
			break;

		/*
		**	Add a new player to the game:
		**	- Form a network connection to him
		**	- Add his name, ID, House etc to our list of players
		**	- Re-sort the ID array
		**	- Place his units on the map
		*/
		case ADDPLAYER:
			// int i;
			// printf("ADDPLAYER EVENT!\n");
			// for (i=0;i<Data.Variable.Size;i++) {
			// 	printf("%d\n", ((char *)Data.Variable.Pointer)[i]);
			// }
			if (ID != PlayerPtr->HeapID) {
				delete [] Data.Variable.Pointer;
			}
			break;

		case REMOVEPLAYER:
			index = Data.General.Value;
			if (!NetSemantic::Index_Is_Valid(index, Houses.Count()) || Houses[index] == NULL) {
				Log_Event_Rejection(EventRejectReason::InvalidRemovedHouse, Type, ID, index);
				break;
			}
			if (!Houses[index]->Is_Human_Player()) {
				break;
			}
			// A player is removed by the agreed order in his own name, or once his own EXIT has run.
			if (!NetSemantic::Removal_Is_Allowed(ID, index, Houses[index]->IsGiverUpper)) {
				Log_Event_Rejection(EventRejectReason::RemovalNotAllowed, Type, ID, index);
				break;
			}

			DebugString("Executing REMOVEPLAYER event. Frame is %d\n", ::Frame);
			SaveManager.Disable_Multiplayer_Saving();
			house = Houses[index];
			if (house->IsObserver) {
				break;
			}
			if ((Session.Type == GAME_INTERNET && WestwoodOnline_Tournament) || !Session.Options.AITakeover) {
				house->Flag_To_Die();
			} else {
				if (house->Is_Human_Player()) {
					house->AI_Takeover();
				}
			}
			break;

		case LATENCYFUDGE:
			if (!NetSemantic::Latency_Fudge_Is_Valid(Data.General.Value)) {
				Log_Event_Rejection(EventRejectReason::InvalidLatencyFudge, Type, ID, Data.General.Value);
				break;
			}
			DebugString("Executing LATENCYFUDGE event. Frame is %d\n", ::Frame);
			Session.LatencyFudge = Data.General.Value;
			DebugString("LatencyFudge is %d\n", Session.LatencyFudge);

			house = Houses[ID];
			if (house != PlayerPtr && house != NULL) {
				str = Fetch_String(TXT_PLAYER_CHANGED_LATENCY);
				if (str != NULL && strlen(str) != 0) {
					sprintf(msg, str, house->IniName.c_str());
					Session.Messages.Add_Message(NULL, 0, msg, house->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), Rule->MessageDelay * TICKS_PER_MINUTE);
				}
			}
			break;

		//
		// This event tells all systems to use new timing values.  It's like
		// RESPONSE_TIME, only it works.  It's only used with the
		// COMM_MULTI_E_COMP protocol.
		//
		case TIMING:
		{
			int const master = Drop_Timing_Master();
			if (!Session.Play && !NetSemantic::Timing_Authority_Is_Valid(ID, master)) {
				Log_Event_Rejection(EventRejectReason::UnauthorizedTiming, Type, ID, master);
				break;
			}

			unsigned int const padding = Scen->Special.IsFogOfWar ? 10 : 0;
			if (Data.Timing.MaxAhead < padding) {
				Log_Event_Rejection(EventRejectReason::InvalidTimingValues, Type, ID, Data.Timing.MaxAhead);
				break;
			}
			unsigned int const max_ahead = Data.Timing.MaxAhead - padding;
			if (!NetSemantic::Timing_Values_Are_Valid(Data.Timing.DesiredFrameRate, max_ahead, Data.Timing.FrameSendRate)) {
				Log_Event_Rejection(EventRejectReason::InvalidTimingValues, Type, ID, max_ahead);
				break;
			}

#if (TIMING_FIX)
			//
			// If MaxAhead is about to increase, we're vulnerable to a Packet-
			// Received-Too-Late error, if any system generates an event after
			// this TIMING event, but before it executes.  So, record the
			// period of vulnerability's frame start & end values, so we
			// can reschedule these events to execute after it's over.
			// The same goes for a new send rate, with which events given
			// before can be dated for a frame that runs none any more.
			//
			NetTiming::Changeover const period = NetTiming::Change_Timing({NewMaxAheadFrame1, NewMaxAheadFrame2}, Frame,
				static_cast<int>(Session.MaxAhead), static_cast<int>(Session.FrameSendRate),
				static_cast<int>(max_ahead), static_cast<int>(Data.Timing.FrameSendRate));
			NewMaxAheadFrame1 = period.Begin;
			NewMaxAheadFrame2 = period.End;
#endif

			ul = Session.MaxMaxAhead;

			Session.DesiredFrameRate = Data.Timing.DesiredFrameRate;
			Session.MaxAhead = max_ahead;

			if (ul <= Session.MaxAhead) {
				Session.MaxMaxAhead = Session.MaxAhead;
			}

			Session.FrameSendRate = Data.Timing.FrameSendRate;

			break;
		}

		//
		// This event tells all systems what the other systems' process
		// timing requirements are; it's used to compute a desired frame rate
		// for the game.
		//
		case PROCESS_TIME:
			for (i = 0; i < Session.Players.Count(); i++) {
				if (ID == Session.Players[i]->Player.ID) {
					Session.Players[i]->Player.ProcessTime = Data.ProcessTime.AverageTicks;
					break;
				}
			}
			break;

		/*
		**	Team beacons: placing, removing and labelling one (beacon.h). They change nothing
		**	the game logic reads.
		*/
		case BEACON_PLACE:
		case BEACON_REMOVE:
		case BEACON_TEXT:
			Beacon_Execute_Event(*this);
			break;

		/*
		**	A player's taunt (taunt.h): a line and a sound for everyone, and no game state.
		*/
		case TAUNT:
			Taunt_Execute_Event(house, Data.General.Value);
			break;

		// Orbital Drop: the house's landing zone for its next waves. Checked against the
		// match state on every machine alike (GameModes::Drop_Set_LZ).
		case DROP_SET_LZ:
			GameModes::Drop_Set_LZ(house, Cell(Data.SellCell.Where.X, Data.SellCell.Where.Y));
			break;

		// The house's cheats (cheats.h). Refused outside skirmish and the campaign.
		case CHEATS:
			Cheats::Execute(house, Data.General.Value);
			break;

		// Orbital Drop: buying cargo into the house's dropship bay and the bay's switches. Checked
		// against the match state on every machine alike (GameModes::Drop_Manifest_Event).
		case DROP_MANIFEST:
			GameModes::Drop_Manifest_Event(house, Data.General.Value);
			break;

		/*
		**	Reverse move (ordermode.h): the move to the cell a MEGAMISSION gives, after which the
		**	cell is kept as the one to back up to where the rules and the unit allow it. Under other
		**	rules, or for a unit that cannot reverse, it stays an ordinary move.
		*/
		case REVERSE_MOVE: {
			FootClass * foot = dynamic_cast<FootClass *>(Data.NavCom.Whom.As_Techno());
			CellClass * cell = Data.NavCom.Where.As_Cell();
			if (foot == NULL || cell == NULL || foot->House == NULL) {
				break;
			}

			// A campaign mission can hand the player a second house, whose units take orders from the same sender.
			if (foot->House != house && !(Session.Type == GAME_NORMAL && foot->House->Is_Player_Control())) {
				break;
			}
			EventClass move(ID, TargetClass(foot), MISSION_MOVE, TargetClass(), TargetClass(cell));
			move.Execute();
			if (foot->IsActive && foot->NavCom == cell && foot->Can_Reverse()) {
				foot->ReverseCell = cell;
			}
			break;
		}

		// The cliff jump (cliffjump.h): only the sender's own soldier, and only off the edge he stands at.
		case CLIFF_JUMP: {
			InfantryClass * infantry = dynamic_cast<InfantryClass *>(Data.NavCom.Whom.As_Techno());
			CellClass * cell = Data.NavCom.Where.As_Cell();
			if (infantry == NULL || cell == NULL || !infantry->IsActive || infantry->House == NULL) {
				break;
			}
			if (infantry->House != house && !(Session.Type == GAME_NORMAL && infantry->House->Is_Player_Control())) {
				break;
			}
			CliffJump::Jump(infantry, cell->CellID);
			break;
		}

		// The Prone order (proneorder.h): holds the sender's soldier down or releases it.
		case PRONE_HOLD: {
			if (!RuleGate::Prone_Order()) {
				break;
			}
			InfantryClass * infantry = dynamic_cast<InfantryClass *>(Data.Stance.Whom.As_Techno());
			if (infantry == NULL || !infantry->IsActive || infantry->IsInLimbo || infantry->Strength <= 0 || infantry->House == NULL) {
				break;
			}
			if (infantry->House != house && !(Session.Type == GAME_NORMAL && infantry->House->Is_Player_Control())) {
				break;
			}
			infantry->Set_Hold_Prone(Data.Stance.IsOn != 0);
			break;
		}

		// A stance (stance.h) for the sender's armed ground unit.
		case STANCE_SET: {
			if (!Rulesets::Is_Definitive() || !Stance::Is_Valid(Data.Stance.IsOn)) {
				break;
			}
			FootClass * foot = dynamic_cast<FootClass *>(Data.Stance.Whom.As_Techno());
			if (foot == NULL || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || foot->House == NULL || foot->RTTI == RTTI_AIRCRAFT) {
				break;
			}
			if (foot->House != house && !(Session.Type == GAME_NORMAL && foot->House->Is_Player_Control())) {
				break;
			}
			// Can_Player_Move and Can_Player_Fire answer for the local player alone, so their other conditions are asked here.
			if (!foot->House->Is_Human_Player() || foot->Is_Immobilized() || foot->PrimaryWeapon == NULL || foot->Is_Renovator()) {
				break;
			}
			foot->Stance = (StanceType)Data.Stance.IsOn;
			if (foot->Stance == STANCE_HOLD_FIRE && foot->CurrentMission != MISSION_ATTACK && foot->MissionQueue != MISSION_ATTACK) {
				foot->Assign_Target(NULL);
			}
			break;
		}

		// Horde Defence: the house is ready for the next level. Checked against the match state on
		// every machine alike (Horde::Send_Now).
		case HORDE_SEND_NOW:
			Horde::Send_Now(house);
			break;

		// Horde Defence: the house votes to raise the difficulty (Horde::Vote_Harder).
		case HORDE_VOTE_HARDER:
			Horde::Vote_Harder(house);
			break;

		// Multiple build queues: the queue the house's next orders of a kind go to (buildqueue.h).
		case BUILD_QUEUE:
			house->Build_Queue_Event(Data.General.Value);
			break;

		// Wall plans (buildplan.h): queue the plan's cells, or hold, resume or cancel queued walls.
		case WALL_PLAN:
			BuildPlan::Wall_Plan_Event(house, Data.WallPlan.Type, Data.WallPlan.Mode,
				Cell(Data.WallPlan.From.X, Data.WallPlan.From.Y), Cell(Data.WallPlan.To.X, Data.WallPlan.To.Y));
			break;

		// Pavement (paveplan.h): level and pave the dragged rectangle at once.
		case PAVE_PLAN:
			PavePlan::Plan_Event(house, Data.PavePlan.Type, Data.PavePlan.Flags,
				Cell(Data.PavePlan.From.X, Data.PavePlan.From.Y), Cell(Data.PavePlan.To.X, Data.PavePlan.To.Y));
			break;

		// A Light Tower's mode (spotlight.h) or a Light Post's color (lamppost.h), for the sender's own building.
		case LIGHT_MODE: {
			BuildingClass * building = dynamic_cast<BuildingClass *>(Data.Stance.Whom.As_Techno());
			if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength <= 0 || building->House != house
				|| !building->House->Is_Human_Player()) {
				break;
			}
			if (building->Class != NULL && LampPost::Is_Colorable_Post(building->Class->IniName, building->Class->LightIntensity, building->Class->IsInvisibleInGame)) {
				if (Data.Stance.IsOn < LampPost::CYCLIC_PRESET_COUNT) {
					building->LampColor = Data.Stance.IsOn;
					building->Update_Light_Source_Tint();
					DebugString("[LIGHT_MODE] frame=%d post=%d color=%d\n", (int)Frame, building->Fetch_ID(), (int)building->LampColor);
				}
				break;
			}
			if (building->BuildingLight != NULL) {
				building->BuildingLight->Player_Set_Mode(Data.Stance.IsOn);
			}
			break;
		}

		// One upgrade sold off its host, which is kept (upgradesell.h); refused orders never sell the host.
		case UPGRADE_SELL:
			UpgradeSell::Execute(house, Data.UpgradeSell.Whom.As_Techno(), Data.UpgradeSell.Upgrade);
			break;

		// A gift of credits to an ally (teamfunds.h).
		case DONATE:
			TeamFunds::Gift_Event(house, Data.Gift.To, Data.Gift.Credits);
			break;

		// Selective disembark of one passenger from a player transport or garrison (passengerroster.h).
		case EJECT_PASSENGER: {
			if (!RuleGate::Selective_Passenger_Eject()) {
				break;
			}
			TechnoClass * host = Data.NavCom.Whom.As_Techno();
			FootClass * passenger = dynamic_cast<FootClass *>(Data.NavCom.Where.As_Techno());
			if (host == NULL || passenger == NULL || !host->IsActive || host->IsInLimbo || host->Strength <= 0 || host->House == NULL
				|| (host->House != house && !(Session.Type == GAME_NORMAL && host->House->Is_Player_Control()))) {
				break;
			}
			if (!passenger->IsActive || !passenger->IsInLimbo || passenger->Strength <= 0 || !host->Has_Passenger(passenger)) {
				break;
			}
			host->Eject_Passenger(passenger);
			break;
		}

		case FLARE_DROP:
			Flare::Execute_Event(*this);
			break;

		/*
		**	Default: do nothing.
		*/
		default:
			break;
	}

	//if (Debug_Print_Events) {
	//	printf("\n");
	//}

}
