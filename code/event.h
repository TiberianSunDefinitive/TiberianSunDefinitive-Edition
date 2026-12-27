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

/* $Header: /CounterStrike/EVENT.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : EVENT.H                                                      *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 12/09/94                                                     *
 *                                                                                             *
 *                  Last Update : December 9, 1994 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "coord.h"
#include "special.h"
#include "target.h"

#include "anim.hh"
#include "house.hh"
#include "mission.hh"
#include "mph.hh"
#include "speed.hh"

#include <cstring>

/*
**	This event class is used to contain all external game events (things that the player can
**	do at any time) so that these events can be transported between linked computers. This
**	encapsulation is required in order to ensure that each event affects all computers at the
**	same time (same game frame).
**	NOTE: If you add or remove an event type, you must also update the globals
**	EventLength[] and EventNames[].
*/
#pragma pack(push,1)
class EventClass
{
	public:

		/*
		**	All external events are identified by these labels.
		*/
		enum EventType {
			EMPTY,

			POWERON,
			POWEROFF,
			ALLY,           // Make allie of specified house.
			MEGAMISSION,    // Full change of mission with target and destination.
			MEGAMISSION_F,  // Full change of mission with target and destination, and formation overrides.
			IDLE,           // Request to enter idle mode.
			SCATTER,        // Request to scatter from current location.
			DESTRUCT,       // Self destruct request (surrender action).
			DEPLOY,         // MCV is to deploy at current location.
			PLACE,          // Place building at location specified.
			OPTIONS,        // Bring up options screen.
			GAMESPEED,      // Set game speed
			PRODUCE,        // Start or Resume production.
			SUSPEND,        // Suspend production.
			ABANDON,        // Abandon production.
			PRIMARY,        // Primary factory selected.
			SPECIAL_PLACE,  // Special target location selected
			EXIT,           // Exit game.
			ANIMATION,      // Flash ground as movement feedback.
			REPAIR,         // Repair specified object.
			SELL,           // Sell specified object.
			SELLCELL,       // Sell wall at specified cell.
			SPECIAL,        // Special options control.

			// Private events.
			FRAMESYNC,			// Game-connection packet; includes Scenario CRC & sender's frame #
									// Used to initiate game connection phase & to reconnect;
									// When one of these is received, the receiver knows there are
									// no associated commands in this packet.
			MESSAGE,				// Message to another player (The message is the 40 bytes
									// after the event class).
			RESPONSE_TIME,		// use a new propagation delay value
			FRAMEINFO,			// Game-heartbeat packet; includes Game CRC & command count
									// All packets sent for a frame are prefixed with one of these
			SAVEGAME,   // allows multiplayer games to save
			ARCHIVE,    // Updates archive target on specified object.
			ADDPLAYER,  // Add a new player

			TIMING,				// new timing values for all systems to use
			PROCESS_TIME,		// a system's average processing time, in ticks per frame

			PAGEUSER,			// retired; slot kept, the event type travels in network packets
			REMOVEPLAYER,

			LATENCYFUDGE,

			BEACON_PLACE,		// Place a team beacon at a cell (beacon.h).
			BEACON_REMOVE,		// Remove one of the house's team beacons.
			BEACON_TEXT,		// Set or continue the label of a team beacon.
			TAUNT,				// A player's taunt, by number, for every player to see and hear (taunt.h).
			DROP_SET_LZ,		// Orbital Drop: where the house's dropship waves land (Data.SellCell.Where; gamemode.h).
			CHEATS,				// The house's cheats in skirmish and the campaign (Data.General.Value; cheats.h).
			DROP_MANIFEST,		// Orbital Drop: an order to the house's dropship bay (Data.General.Value; gamemode.h).
			REVERSE_MOVE,		// Back a unit up to a cell (Data.NavCom.Whom, Where; ordermode.h). A move outside the Definitive rules.
			PRONE_HOLD,			// Hold a soldier prone or release it (Data.Stance; proneorder.h). Refused outside the Definitive rules.
			HORDE_SEND_NOW,		// Horde Defence: the house is ready for the next level (no data; horde.h).
			HORDE_VOTE_HARDER,	// Horde Defence: the house votes to raise the difficulty (no data; horde.h).
			BUILD_QUEUE,		// Select one of the house's build queues (Data.General.Value; buildqueue.h).
			WALL_PLAN,			// Queue walls along a run, a box or the base edge; hold, resume or cancel them by type (Data.WallPlan; buildplan.h).
			PAVE_PLAN,			// Level and pave a rectangle at once (Data.PavePlan; paveplan.h). Refused outside the Definitive rules.
			DROP_CUTOFF,		// Private packet like FRAMESYNC, never queued: the match master's agreed cut-off for a dropped player (Data.DropCutoff; dropcut.h).
			STANCE_SET,			// Give a unit a stance (Data.Stance.Whom, IsOn = StanceType; stance.h). Refused outside the Definitive rules.
			DROP_REPORT,		// Private packet, never queued: a machine's last frame and command count for a player it may drop (Data.DropCutoff).
			DROP_QUERY,			// Private packet, never queued: the master asks every machine for such a report, or a machine names a player it is out of step with (Data.DropCutoff).
			DROP_NEED,			// Private packet, never queued: a machine asks for a player's commands or packets it lacks (Data.DropCutoff).
			DROP_RELAY,			// Private packet followed by commands of one player that run at one frame, sent by a machine that holds them (netpacket.h).

			LIGHT_MODE,			// Set a Light Tower's mode (spotlight.h) or a Light Post's color (lamppost.h) (Data.Stance.Whom, IsOn).
			UPGRADE_SELL,		// Sell one upgrade off its host and keep the host (Data.UpgradeSell; upgradesell.h). Refused unless [General] UpgradeSell= is on.
			CLIFF_JUMP,			// Jump a soldier off the cliff he stands at (Data.NavCom.Whom, Where = the landing cell; cliffjump.h).
			DONATE,				// Give credits to an ally (Data.Gift; teamfunds.h).
			EJECT_PASSENGER,	// Disembark a specific passenger from a transport or garrison (Data.NavCom.Whom, Where = passenger; passengerroster.h).
			FLARE_DROP,			// Deploy a tactical lighting/emergency/landing flare at a cell (Data.Beacon.Slot = kind, Where = cell; flare.h).

			LAST_EVENT,			// one past the last event
		};

		unsigned char Type;		// Type of queue command object.

		/*
		** 'Frame' is the frame that the command should execute on.
		**	27 bits gives over 25 days of playing time without wrapping,
		**	at 30 frames per second, so it should be plenty!
		*/
		int Frame;

		/*
		**	This bit tells us if we've already executed this event.
		*/
		bool IsExecuted;

		/*
		**	House index of the player originating this event
		*/
		int ID;

		/*
		**	This union contains the specific data that the event requires.
		*/
		union {
			struct {
				SpecialClass	Data;		// The special option flags.
			} Options;
			struct {
				xCell			Where;			// The cell to sell wall at.
			} SellCell;
			struct {
				xTargetClass	Whom;			// The object to apply the event to.
			} Target;
			struct {
				AnimType		What;   // The animation to create.
				HousesType	Owner;      // The owner of the animation (when it matters).
				xCoord			Where;  // The location to place the animation.
			} Anim;
			struct {
				int 			Value;		// general-purpose data
			} General;
			struct {
				xTargetClass	Whom;			// Whom to apply mission to.
				MissionType	Mission;			// What mission to apply.
				xTargetClass	Target;			// Target to assign.
				xTargetClass	Destination;	// Destination to assign.
			} MegaMission;
			struct {
				xTargetClass	Whom;           // Whom to apply mission to.
				MissionType	Mission;            // What mission to apply.
				xTargetClass	Target;         // Target to assign.
				xTargetClass	Destination;    // Destination to assign.
				SpeedType	Speed;              // Formation override speed.
				MPHType		MaxSpeed;           // Formation override maximum speed.
			} MegaMission_F;
			struct {
				xTargetClass	Whom;   // Whom to apply mission to.
				MissionType Mission;    // What mission to apply.
			} Mission;
			struct {
				xTargetClass	Whom;   // Whom to apply movement change to.
				xTargetClass	Where;  // Where to set NavCom to.
			} NavCom;
			struct {
				xTargetClass	Whom;   // Whom to apply attack change to.
				xTargetClass	Target; // What to set TarCom to.
			} TarCom;
			struct {
				RTTIType		Type;
				int			ID;
			} Specific;
			struct {
				RTTIType		Type;
				xCell			Where;
			} Place;
			struct {
				int			ID;
				xCell			Where;
			} Special;

			/*
			**	This structure is shared by the three team beacon events (beacon.h). It must
			**	not outgrow the union: the size of an event is part of the packet format.
			*/
			struct {
				unsigned char	Slot;			// Which of the house's beacons this is about.
				unsigned char	Offset;			// BEACON_TEXT: where in the label this piece starts.
				xCell			Where;			// BEACON_PLACE: the cell the beacon marks.
				char			Text[16];		// BEACON_TEXT: a piece of the label, zero padded.
			} Beacon;

			// WALL_PLAN (buildplan.h): the wall type's heap index, the plan mode and the two cells it spans.
			struct {
				short			Type;
				unsigned char	Mode;
				xCell			From;
				xCell			To;
			} WallPlan;

			// PAVE_PLAN (paveplan.h): the pavement type's heap index, flags (PavePlan::PLAN_CLICK, PLAN_REMOVE) and the drag's two cells.
			struct {
				short			Type;
				unsigned char	Flags;
				xCell			From;
				xCell			To;
			} PavePlan;

			// PRONE_HOLD, and STANCE_SET with the stance number in IsOn. Whom shares its place with Target.Whom, so the target constructor fills it.
			struct {
				xTargetClass	Whom;
				unsigned char	IsOn;
			} Stance;

			// UPGRADE_SELL (upgradesell.h): the host and the heap index of the upgrade type to take off it. The type is sent, not
			// the slot, so a second order sent before the first runs cannot hit the plug that moved down into the freed slot.
			struct {
				xTargetClass	Whom;
				short			Upgrade;
			} UpgradeSell;

			// DONATE (teamfunds.h): the house that receives, by heap index, and the credits.
			struct {
				int				To;
				int				Credits;
			} Gift;

			/*
			**	This structure is used for FRAMEINFO, FRAMESYNC, and RESPONSE_TIME
			**	events; exactly one of these will be sent each frame, whether there's
			**	data that frame or not.
			**	CRC: the game CRC when this packet was generated; used to detect sync errors
			**	CommandCount: # of commands the sender sent before this packet; used to detect missed packets
			**	Delay: sender's propagation delay value for this frame
			*/
			struct {
				unsigned int CRC;
				unsigned short CommandCount;    // # commands sent before this packet
				unsigned char Delay;            // propagation delay used this frame
														// (Frame - Delay = sender's current frame #)
				unsigned char Parts;            // two bits of each part digest of CRC (syncparts.h)
			} FrameInfo;

			// The drop packets (DROP_CUTOFF, DROP_REPORT, DROP_QUERY, DROP_NEED, DROP_RELAY): laid out like FrameInfo so the
			// packet envelope checks apply unchanged. dropcut.h says what each one puts in the fields.
			struct {
				unsigned int CutFrame;			// A frame number: executed or cut-off, or the first order's frame in a relay.
				unsigned short Count;			// A player's command count, low 16 bits (DropCut::Widen_Near restores the rest).
				unsigned char Delay;			// As FrameInfo.Delay.
				unsigned char House;			// The player's house number in the low 5 bits, flags above (dropcut.h).
			} DropCutoff;

			/*
			**	This structure is used for the special variable-length event.  This event
			**	can be anything the application wants it to be.  Its purpose is to allow
			**	relatively large amounts of data to be associated with the event, without
			**	bloating the size of this union (and thus all other event types).
			*/
			struct {
				void * Pointer;
				unsigned int Size;
			} Variable;

			//
			// This structure sets new timing values for all systems in a multiplayer
			// game.  This structure replaces the RESPONSE_TIME event for
			// the COMM_MULTI_E_COMP protocol.
			//
			struct {
				unsigned short DesiredFrameRate;
				unsigned short MaxAhead;
				unsigned char FrameSendRate;
			} Timing;

			//
			// This structure is transmitted by all systems, and is used to compute
			// the "desired" frame rate for the game.
			//
			struct {
				unsigned short AverageTicks;
			} ProcessTime;

		} Data;

		//-------------- Constructors ---------------------
		EventClass(void) {Type = EMPTY;};
		EventClass(int index, SpecialClass data);
		EventClass(int index, unsigned char type, TargetClass target);
		EventClass(int index, unsigned char type);
		EventClass(int index, unsigned char type, int val);
		EventClass(int index, unsigned char type, Cell const & cell);
		EventClass(int index, unsigned char type, TargetClass src, TargetClass dest);
		EventClass(int index, TargetClass src, MissionType mission, TargetClass target/*=TARGET_NONE*/, TargetClass destination/*=TARGET_NONE*/);

		EventClass(int index, TargetClass src, MissionType mission, TargetClass target, TargetClass destination, SpeedType speed, MPHType maxspeed);

		EventClass(int index, unsigned char type, RTTIType object, int id);
		EventClass(int index, unsigned char type, RTTIType object, Cell const & cell);
		EventClass(int index, unsigned char type, int id, Cell const & cell);
		EventClass(int index, AnimType anim, HousesType owner, Coord const & coord);
		EventClass(int index, unsigned char type, void *ptr, unsigned int size);

		// Process the event.
		void Execute(void);

		int operator == (EventClass & q) {
			return(memcmp(this, &q, sizeof(q)) == 0);
		};

		static unsigned char EventLength[LAST_EVENT];
		static char const * EventNames[LAST_EVENT];
};
#pragma pack(pop)
