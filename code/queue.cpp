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

/* $Header: /counterstrike/QUEUE.CPP 6     3/14/97 5:12p Steve_tall $ */
/***************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 *                                                                         *
 *                 Project Name : Command & Conquer                        *
 *                                                                         *
 *                    File Name : QUEUE.CPP                                *
 *                                                                         *
 *                   Programmer : Bill R. Randolph                         *
 *                                                                         *
 *                   Start Date : 11/28/95                                 *
 *                                                                         *
 *                  Last Update : October 14, 1996 [BRR]                   *
 *                                                                         *
 *-------------------------------------------------------------------------*
 * Functions for Queueing Events:                                          *
 *   Queue_Mission -- Queue a mega mission event.                          *
 *   Queue_Options -- Queue the options event.                             *
 *   Queue_Exit -- Add the exit game event to the queue.                   *
 *                                                                         *
 * Functions for processing Queued Events:                                 *
 *   Queue_AI -- Process all queued events.                                *
 *   Queue_AI_Normal -- Process all queued events.                         *
 *   Queue_AI_Multiplayer -- Process all queued events.                    *
 *                                                                         *
 * Main Multiplayer Queue Logic:                                           *
 *   Wait_For_Players -- Waits for other systems to come on-line           *
 *   Generate_Timing_Event -- computes & queues a RESPONSE_TIME event      *
 *   Process_Send_Period -- timing for sending packets every 'n' frames    *
 *   Send_Packets -- sends out events from the OutList                     *
 *   Send_FrameSync -- Sends a FRAMESYNC packet                            *
 *   Process_Receive_Packet -- processes an incoming packet                *
 *   Process_Serial_Packet -- Handles an incoming serial packet            *
 *   Can_Advance -- determines if it's OK to advance to the next frame     *
 *   Process_Reconnect_Dialog -- processes the reconnection dialog         *
 *   Handle_Timeout -- attempts to reconnect; if fails, bails.             *
 *   Stop_Game -- stops the game                                           *
 *                                                                         *
 * Packet Compression / Decompression:                                     *
 *   Build_Send_Packet -- Builds a big packet from a bunch of little ones. *
 *   Add_Uncompressed_Events -- adds uncompressed events to a packet       *
 *   Add_Compressed_Events -- adds compressed events to a packet           *
 *   Breakup_Receive_Packet -- Splits a big packet into little ones.       *
 *   Extract_Uncompressed_Events -- extracts events from a packet          *
 *   Extract_Compressed_Events -- extracts events from a packet            *
 *                                                                         *
 * DoList Management:                                                      *
 *   Execute_DoList -- Executes commands from the DoList                   *
 *   Clean_DoList -- Cleans out old events from the DoList                 *
 *   Queue_Record -- Records the DoList to disk                            *
 *   Queue_Playback -- plays back queue entries from a record file         *
 *                                                                         *
 * Debugging:                                                              *
 *   Compute_Game_CRC -- Computes a CRC value of the entire game.          *
 *   Add_CRC -- Adds a value to a CRC                                      *
 *   Print_CRCs -- Prints a data file for finding Sync Bugs                *
 *   Init_Queue_Mono -- inits mono display                                 *
 *   Update_Queue_Mono -- updates mono display                             *
 *   Print_Framesync_Values -- displays frame-sync variables               *
 *   Check_Mirror -- Checks mirror memory                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "habitatmap.h"
#include "queue.h"
#include "localoptions.h"
#include "mainthread.h"
#include "startdelivery.h"
#include "flare.h"
#include "roadtraffic.h"
#include "simcrowd.h"
#include "urbandirector.h"
#include "vox.h"

#include "_keyboar.h"
#include "_logic.h"
#include "_map.h"
#include "_mono.h"
#include "_rtti.h"
#include "_rules.h"
#include "_script.h"
#include "_surface.h"
#include "_tactica.h"
#include "_vanim.h"
#include "_warhead.h"
#include "_weapon.h"
#include "_xmouse.h"
#include "aifix.h"
#include "aimemory.h"
#include "aiseat.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "animtype.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "cheats.h"
#include "cmdstats.h"
#include "connmgr.h"
#include "conquer.h"
#include "crc.h"
#include "data.h"
#include "dbgprint.h"
#include "desyncdlg.h"
#include "dsurface.h"
#include "empulse.h"
#include "factory.h"
#include "adaptdelay.h"
#include "desyncvote.h"
#include "detour.h"
#include "dropcut.h"
#include "soakinject.h"
#include "spawner.h"
#include "connect.h"
#include "gamemode.h"
#include "nettiming.h"
#include "horde.h"
#include "musicalchairs.h"
#include "tacitus.h"
#include "kamikazetracker.h"
#include "zonemode.h"
#include "buildplan.h"
#include "getcpu.h"
#include "globals.h"
#include "liveplay.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "incdec.h"
#include "infantry.h"
#include "infatype.h"
#include "ipxmgr.h"
#include "keyboard.h"
#include "language/language.h"
#include "light.h"
#include "mainloop.h"
#include "mono.h"
#include "msgbox.h"
#include "msgloop.h"
#include "netdlg.h"
#include "netglobal.h"
#include "netpacket.h"
#include "netsemantic.h"
#include "netshare.h"
#include "opents_build.h"
#include "overlay.h"
#include "overtype.h"
#include "ownrdraw.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "ptype.h"
#include "rules.h"
#include "rulesmatch.h"
#include "reconnectview.h"
#include "savemgr.h"
#include "scenario.h"
#include "scheme.h"
#include "script.h"
#include "session.h"
#include "shellreconnect.h"
#include "side.h"
#include "smudge.h"
#include "smudtype.h"
#include "stats.h"
#include "stimer.h"
#include "syncrechook.h"
#include "syncparts.h"
#include "syncreport.h"
#include "tactical.h"
#include "taction.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "teamfunds.h"
#include "terrain.h"
#include "tevent.h"
#include "tiberium.h"
#include "trigger.h"
#include "trigtype.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "version.h"
#include "warhead.h"
#include "waypoint.h"
#include "weapon.h"
#include "railtraffic.h"
#include "wildlife.h"
#include "windlg.h"
#include "winstub.h"
#include "wsproto.h"
#include "playstats.h"
#include "achievements.h"

#include "special.hh"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <optional>
#include <vector>


/********************************** Defines *********************************/
//#define SHOW_MONO		0			// Replaced with _DEBUG


/********************************** Globals *********************************/
//---------------------------------------------------------------------------
// GameCRC is the current computed CRC value for this frame.
// CRC[] is a record of our last 32 game CRC's.
//---------------------------------------------------------------------------
static unsigned int GameCRC;
// The parts GameCRC is folded from, this frame and for the last frames (indexed like CRC[]), and the map's Tiberium digest.
static SyncParts::Digests GameParts;
static SyncParts::Digests PartsRing[256];
static SyncParts::OreDigest OreMap;
static unsigned int CRC[256] =
	{0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0,0,0,0,0,
	 0,0,0,0,0,0};


//...........................................................................
// Mono debugging variables:
// NetMonoMode: 0 = show connection output, 1 = flowcount output
// NewMonoMode: set by anything that toggles NetMonoMode; re-inits screen
// IsMono: used for taking control of Mono screen away from the engine
//...........................................................................
int NetMonoMode = 1;
int NewMonoMode = 1;
static int IsMono = 0;
int SentFrameSyncCount = 0;

//---------------------------------------------------------------------------
// Several routines return various codes; here's an enum for all of them.
//---------------------------------------------------------------------------
enum RetcodeType {
	RC_NORMAL,              // no news is good news
	RC_SCENARIO_MISMATCH,   // scenario mismatch
	RC_NOT_RESPONDING,      // other player not responding (timeout/hung up)
	RC_CANCEL,              // user cancelled
	RC_LOAD_PENDING,        // every machine agreed to load a save; the main loop performs it
	RC_OUT_OF_SYNC,         // the player quit at the out-of-sync screen
};


struct FrameSyncStruct {
	int frame;				/// other players' frame #
	unsigned int sent;		// # cmds other player claims to have sent
	unsigned int recv;		// # cmds actually received from others
	unsigned int timing;

	FrameSyncStruct(void);
};


/// <summary>
/// Constructs an empty frame sync record.
/// The counters start at zero and the frame number starts out invalid, so that a player
/// who has not reported in yet cannot be mistaken for one sitting on frame zero.
/// </summary>
FrameSyncStruct::FrameSyncStruct(void)
{
	frame = -1;
	sent = 0;
	recv = 0;
	timing = 0;
}


//........................................................................
// Frame-sync'ing variables
//........................................................................
FrameSyncStruct SyncBarFrameSync[MAX_PLAYERS - 1];
BasicTimerClass<SystemTimerClass> SentFrameSyncTimer;
FrameSyncStruct TheirFrameSync[MAX_PLAYERS - 1];
unsigned short SentCommandCount;								// # cmds I've sent out

static std::array<unsigned int, static_cast<std::size_t>(NetPacket::DecodeError::COUNT)>
	NetworkPacketDrops = {};
static unsigned int NetStallCount = 0;
static unsigned long long NetStallTotalMs = 0;
static int NetLastStallMs = 0;
static int NetLastStallFrame = 0;
static constexpr std::uint32_t MAXIMUM_REPORTED_FRAME_LEAD = 250;
static constexpr long long MARK_LAPSE_MS = 5000;		// A player who still plays this long after a sign-off counts as present again.
static constexpr long long VOTE_KEEP_MS = 15000;		// Votes older than this do not count for the next wait.


/// <summary>Records and rate-limits one stable event-packet rejection reason.</summary>
void Record_Network_Packet_Drop(NetPacket::DecodeError error)
{
	std::size_t const index = static_cast<std::size_t>(error);
	if (error == NetPacket::DecodeError::NONE || index >= NetworkPacketDrops.size()) {
		return;
	}

	unsigned int const count = ++NetworkPacketDrops[index];
	if (count == 1 || (count & (count - 1)) == 0) {
		DebugString("Network event packet drop [%s]: %u\n", NetPacket::Error_Name(error), count);
	}
}



/********************************* Prototypes *******************************/
//...........................................................................
// Main multiplayer queue logic
//...........................................................................
static void Queue_AI_Normal(void);
static void Queue_AI_Multiplayer(void);
static RetcodeType Wait_For_Players(int first_time, ConnManClass *net,
	int resend_delta, int dialog_time, int timeout, char *multi_packet_buf,
	int multi_packet_max, int my_sent, FrameSyncStruct *their);
static void Generate_Timing_Event(ConnManClass *net, int my_sent);
static void Generate_Real_Timing_Event(ConnManClass *net, int my_sent);
static int Stall_Floor_Now(void);
static void Note_Stall(int wait_ms);
static void Reset_Stall_Delay(void);
static void Generate_Process_Time_Event(ConnManClass *net);
static int Process_Send_Period(ConnManClass *net);	//, int init);
static int Send_Packets(ConnManClass *net, char *multi_packet_buf,
	int multi_packet_max, int max_ahead, int my_sent);
static void Send_FrameSync(ConnManClass *net, int cmd_count);
struct DropAnnouncement {
	int House;
	bool Reprieve;
	unsigned int CutFrame;
	unsigned int Count;
	long long At;
};
static DropCut::Member DropMember;
static DropCut::Arbiter DropArbiter;
static DropCut::OrderLog<EventClass> DropLog;
static DropCut::Gathering<EventClass> DropGathering;
static DropCut::Hearsay DropHearsay;
static Detour::Intake DropIntake;
static Detour::Desk DropDesk;
static DesyncVote::Notices DropNotices;
static std::vector<DropAnnouncement> DropAnnouncements;
static unsigned int DropOwnCount;								// # cmds I've sent, not cut to 16 bits
static int DropHost = -1;										// the host the match began with
static std::uint32_t DropSeats;									// houses whose exit or removal has not run yet
static std::uint32_t DropOutOfStep;								// houses this machine has named, for when it comes to lead
static std::array<long long, DropCut::MAX_HOUSE + 1> DropMarkedAt;	// when a seat was last marked as lost or left
static int DropBegan;											// the frame this match, or the loaded one, went on from
static bool DropSelfExit = false;
static bool DropScreenShown;									// the out-of-sync screen has stood during the present wait
static bool BadCountWritten;
static unsigned int LateOrders;
static unsigned int OtherIdentities;							// frame syncs of a running match that name another one
static long long LastVoteAt;									// when a vote was last cast or came in, 0 for never
static long long Drop_Clock_Ms(void);
static void Drop_Resend(ConnManClass *net, FrameSyncStruct *their);
static void Drop_Service(ConnManClass *net, FrameSyncStruct *their);
static void Drop_Tell_Player(void);
static void Drop_Request(ConnManClass *net, FrameSyncStruct *their, int index, bool stalled);
static void Remove_Player_Now(ConnManClass *net, int kickee, bool error);
static void Drop_Align_Removals(void);
static void Drop_Close_House(int house);
static void Drop_Player_Exit(ConnManClass *net, FrameSyncStruct *their, int house, size_t at);
static RetcodeType Out_Of_Step_Screen(void);
static NodeNameType * Current_Player_From_ID(int player);
static RetcodeType Process_Receive_Packet(ConnManClass *net,
	char *multi_packet_buf, int id, int packetlen, FrameSyncStruct *their, BasicTimerClass<SystemTimerClass> *timer);
static int Can_Advance(ConnManClass *net, int max_ahead, FrameSyncStruct *their, int *frame_stall, int *count_stall);
static int Process_Reconnect_Dialog(CDTimerClass<SystemTimerClass> *timeout_timer,
	FrameSyncStruct *their, int num_conn, int reconn, int fresh,
	BasicTimerClass<SystemTimerClass> *timer);
static int Handle_Timeout(ConnManClass *net, FrameSyncStruct *their);
static void Stop_Game(bool=false);
INT_PTR CALLBACK Reconnect_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
static void Close_Reconnect_Dialog(void);
void Propose_Kick_Player(HWND window, int id);
bool Cast_Kick_Vote(int kicker, int kickee);
void Multiplayer_Debug_Print(bool noframecheck);

//...........................................................................
// Packet compression/decompression:
//...........................................................................
static int Build_Send_Packet(void *buf, int bufsize, int frame_delay,
	int num_cmds, int cap, int & processed);
int Add_Uncompressed_Events(void *buf, int bufsize, int frame_delay, int size,
	int cap);
int Add_Compressed_Events(void *buf, int bufsize, int frame_delay, int size,
	int cap,  int & processed);

//...........................................................................
// DoList management:
//...........................................................................
static int Execute_DoList(int max_houses, HousesType base_house,
	ConnManClass *net, CDTimerClass<FrameTimerClass> *skip_crc,
//	ConnManClass *net, TCountDownTimerClass *skip_crc,
	FrameSyncStruct *their);
static void Clean_DoList(ConnManClass *net);
static void Queue_Record(void);
static void Queue_Playback(void);

//...........................................................................
// Debugging:
//...........................................................................
static void Compute_Game_CRC(void);
static void Step_Ore_Digest(void);
static void Log_Sim_Frame_Checksum(void);
void Add_CRC(unsigned int *crc, unsigned int val);
static void Init_Queue_Mono(ConnManClass *net);
static void Update_Queue_Mono(ConnManClass *net, int flow_index);
static void Print_Framesync_Values(int curframe, unsigned int max_ahead,
	int num_connections, FrameSyncStruct *their, unsigned short my_sent);

void Dump_Packet_Too_Late_Stuff(EventClass *event);


/**************************************************************************  *
 * Queue_Mission -- Queue a mega mission event.                              *
 *                                                                           *
 * This routine is called when the player causes a change to a game unit.    *
 * The event that initiates the change is queued to as a result of a call    *
 * to this routine.                                                          *
 *                                                                           *
 * INPUT:                                                                    *
 *      whom      Whom this mission request applies to (a friendly unit).    *
 *    mission   The mission to assign to this object.                        *
 *    target   The target of this mission (if any).                          *
 *    dest      The movement destination for this mission (if any).          *
 *                                                                           *
 * OUTPUT:                                                                   *
 *      Was the mission request queued successfully?                         *
 *                                                                           *
 * WARNINGS:                                                                 *
 *      none.                                                                *
 *                                                                           *
 * HISTORY:                                                                  *
 *   09/21/1995 JLB : Created.                                               *
 *=========================================================================*/
bool Queue_Mission(TargetClass whom, MissionType mission, TargetClass & target, TargetClass & destination)
{
	OutList.push_back(EventClass(PlayerPtr->HeapID, whom, mission, target, destination));
	return(true);
}


/***********************************************************************************************
 * Queue_Mission -- Queue a mega mission event, formation override for common speed.           *
 *                                                                                             *
 *    This routine is called when the player causes a change to a game unit. The event that    *
 *    initiates the change is queued to as a result of a call to this routine.                 *
 *                                                                                             *
 * INPUT:   whom     -- Whom this mission request applies to (a friendly unit).                *
 *                                                                                             *
 *          mission  -- The mission to assign to this object.                                  *
 *                                                                                             *
 *          target   -- The target of this mission (if any).                                   *
 *                                                                                             *
 *          dest     -- The movement destination for this mission (if any).                    *
 *                                                                                             *
 *            speed      -- The override speed for this unit.                                  *
 *                                                                                             *
 *            maxspeed -- The override maximum speed for this unit.                            *
 *                                                                                             *
 * OUTPUT:  Was the mission request queued successfully?                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/21/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Queue_Mission(TargetClass whom, MissionType mission, TargetClass & target, TargetClass & destination, SpeedType speed, MPHType maxspeed)
{
	OutList.push_back(EventClass(PlayerPtr->HeapID, whom, mission, target, destination, speed, maxspeed));
	return(true);
}


/***************************************************************************
 * Queue_Options -- Queue the options event.                               *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      Was the options screen event queued successfully?                  *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   09/21/1995 JLB : Created.                                             *
 *=========================================================================*/
bool Queue_Options(void)
{
	// The menu stays shut while the end of a battle counts down. The map editor can hold time in the middle of that.
	bool const ending = PlayerPtr != NULL && !LivePlay::Editing();
	if (!LocalOptions::Can_Open_Options(
		PlayerPtr != NULL,
		ending && PlayerPtr->IsToWin,
		ending && PlayerPtr->IsToLose,
		ending && PlayerPtr->IsToDie,
		Session.Play,
		SpecialDialog != SDLG_NONE)) {
		return(false);
	}

	SpecialDialog = SDLG_OPTIONS;
	return(true);

}		/* end of Queue_Options */


/***************************************************************************
 * Queue_Exit -- Add the exit game event to the queue.                     *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      Was the exit event queued successfully?                            *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   09/21/1995 JLB : Created.                                             *
 *=========================================================================*/
bool Queue_Exit(void)
{
	// A paused local sandbox does not drain the simulation queue.
	if (LivePlay::Active()) {
		PlayerAborts = true;
		return true;
	}
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::EXIT));
	return(true);

}		/* end of Queue_Exit */


/***************************************************************************
 * Queue_AI -- Process all queued events.                                  *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   09/21/1995 JLB : Created.                                             *
 *=========================================================================*/
void Queue_AI(void)
{
	MAIN_THREAD_ASSERT("Queue_AI");
	if (Session.Play) {
		Queue_Playback();
	}

	else {

		switch (Session.Type) {

			case GAME_SKIRMISH:
			case GAME_NORMAL:
				Queue_AI_Normal();
				break;

			case GAME_IPX:
			case GAME_INTERNET:
				Queue_AI_Multiplayer();
				break;
		}
	}
}	/* end of Queue_AI */


/***************************************************************************
 * Queue_AI_Normal -- Process all queued events.                           *
 *                                                                         *
 * This is the "normal" version of the queue management routine.  It does  *
 * the following:                                                          *
 * - Transfers items in the OutList to the DoList                          *
 * - Executes any commands in the DoList that are supposed to be done on   *
 *   this frame #                                                          *
 * - Cleans out the DoList                                                 *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   09/21/1995 JLB : Created.                                             *
 *=========================================================================*/
static void Queue_AI_Normal(void)
{
	// Does nothing unless a friendly fire run configured the injector (soakinject.h).
	Soak_Inject_Events();

	//------------------------------------------------------------------------
	// Move events from the OutList (events generated by this player) into the
	// DoList (the list of events to execute).
	//------------------------------------------------------------------------
	while (!OutList.empty()) {
		OutList.front().IsExecuted = false;
		Sync_Record_Event(OutList.front(), SYNC_EVENT_QUEUED);
		DoList.push_back(OutList.front());
		OutList.pop_front();
	}

	//------------------------------------------------------------------------
	// Save the DoList to disk, if we're in "Record" mode
	//------------------------------------------------------------------------
	if (Session.Record) {
		Queue_Record();
	}

	//------------------------------------------------------------------------
	// Execute the DoList; if an error occurs, bail out.
	//------------------------------------------------------------------------
	if (!Execute_DoList(1, PlayerPtr->Class->House, NULL, NULL, NULL)) {
		GameActive = 0;
		return;
	}

	//------------------------------------------------------------------------
	// Clean out the DoList
	//------------------------------------------------------------------------
	Clean_DoList(NULL);

}	/* end of Queue_AI_Normal */


/***************************************************************************
 * Queue_AI_Multiplayer -- Process all queued events.                      *
 *                                                                         *
 * This is the network version of the queue management routine.  It does   *
 * the following:                                                          *
 * - If this is the 1st frame, waits for other systems to signal ready     *
 * - Generates a timing event, to allow the connection time to be dynamic  *
 * - Handles timing related to sending packets every 'n' frames            *
 * - Sends outgoing events                                                 *
 * - Frame-syncs to the other systems (see below)                          *
 * - Executes & cleans out the DoList                                      *
 *                                                                         *
 * The Frame-Sync'ing logic is the heart & soul of network play.  It works *
 * by ensuring that any system won't out-run the other system by more than *
 * 'Session.MaxAhead' frames; this in turn ensures that a packet's         *
 * execution frame # won't have been passed by the time that packet is     *
 * received by all systems.                                                *
 *                                                                         *
 * To achieve this, the system must keep track of all other system's       *
 * current frame #'s; these are stored in an array called 'their_frame[]'. *
 * However, because current frame #'s are sent in FRAMEINFO packets, which *
 * don't require an ACK, and command packets are sent in packets requiring *
 * an ACK, it's possible for a command packet to get lost, and the next    *
 * frame's FRAMEINFO packet to not get lost; the other system may then     *
 * advance past the frame # the command is to execute on!  So, to prevent  *
 * this, all FRAMEINFO packets include a CommandCount field.  This value   *
 * tells the other system how many events were sent before this packet.    *
 * This system can therefore keep track of how many commands it's          *
 * actually received, and compare it to the CommandCount field, to see if  *
 * it's missed an event packet.  The # of events we've received from each  *
 * system is stored in 'their_recv[]', and the # events they say they've   *
 * sent is stored in 'their_sent[]'.                                       *
 *                                                                         *
 * Thus, two conditions must be met in order to advance to the next frame: *
 * - Our current frame # must be < their_frame + Session.MaxAhead          *
 * - their_recv[i] must be >= their_sent[i]                                *
 *                                                                         *
 * 'their_frame[] is updated by Process_Receive_Packet()                   *
 * 'their_recv[] is updated by Process_Receive_Packet()                    *
 * 'their_sent[] is updated by Process_Receive_Packet()                    *
 * 'my_sent' is updated by this routine.                                   *
 *                                                                         *
 * The order of the arrays their_frame[] etc is the same order the         *
 * connections are created in.  The Sender's ID is passed to               *
 * Connection_Index() to obtain the array index.                           *
 *                                                                         *
 * The only routines allowed to pop up dialogs are:                        *
 *    Wait_For_Players() (the reconnect dialog, and with three or more     *
 *       machines the out-of-sync screen)                                  *
 *    Execute_DoList() (the out-of-sync screen with two machines, and the  *
 *       box of a playback)                                                *
 *                                                                         *
 * Sign-off's are detected by:                                             *
 * - Timing out while waiting for a packet                                 *
 * - Detecting that the other player is now at the score screen or         *
 *   connection dialog (serial)                                            *
 * - If we see an EventClass::EXIT event on the private channel            *
 *                                                                         *
 * The current communications protocol, COMM_PROTOCOL_MULTI_E_COMP, has    *
 * the following properties:                                               *
 * - It compresses packets, so that the minimum number of bytes are        *
 *   transmitted.  Packets are compressed by extracting all info common to *
 *   the events into the packet header, and then sending only the bytes    *
 *   relevant to each type of event.  For instance, if 100 infantry guys   *
 *   are told to move to the same location, the command itself & the       *
 *   location will be included in the 1st movement command only; after     *
 *   that, there will be a rep count then 99 infantry TARGET numbers,      *
 *   identifying all the infantry told to move.                            *
 * - The protocol also only sends packets out every 'n' frames.  This cuts *
 *   the data rate dramatically.  It means that 'Session.MaxAhead' must be *
 *   divisible by 'n'; also, the minimum value for 'Session.MaxAhead' is   *
 *   'n * 2', to give both sides some "breathing" room in case a FRAMEINFO *
 *   packet gets missed.                                                   *
 *                                                                         *
 * Note:  For synchronization-waiting loops (like waiting to hear from all *
 * other players, waiting to advance to the next frame, etc), use          *
 * Net.Num_Connections() rather than Session.NumPlayers; this reflects the *
 * actual # of connections, and can be "faked" into playing even when      *
 * there aren't any other players actually there.  A typical example of    *
 * this is playing back a recorded game.  For command-execution loops, use *
 * Session.NumPlayers.  This ensures all commands get executed, even if    *
 * there isn't a human generating those commands.                          *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Queue_AI_Multiplayer(void)
{
	if (Session.Type == GAME_SKIRMISH) return;

	// Nothing of the running match is sent or executed once every machine has agreed to load.
	if (SaveManager.Multiplayer_Load_Is_Pending()) return;

	//........................................................................
	// Enums:
	//........................................................................
	static struct {
		int MIXFILE_RESEND_DELTA;	// ticks b/w resends
		int FRAMESYNC_DLG_TIME;		// timeout waiting for mixfiles.
		int FRAMESYNC_TIMEOUT;		// time until displaying reconnect dialog
	} _timings[8] = {
		{ 0, 0, 0 },
		{ 120, 900, 420 },
		{ 120, 900, 420 },
		{ 60, 900, 420 },
		{ 60, 900, 420 },
		{ 0, 0, 0 },
		{ 0, 0, 0 },
		{ 0, 0, 0 }
	};

	//........................................................................
	// Variables for sending, receiving & parsing packets:
	//........................................................................
	ConnManClass *net;					// ptr to access all multiplayer functions
	EventClass packet;					// for sending single frame-sync's
	char *multi_packet_buf;				// buffer for sending/receiving
	int multi_packet_max;				// max length of multi_packet_buf
	bool is_error;

	//........................................................................
	// Timing variables
	//........................................................................
	static CDTimerClass<FrameTimerClass> skip_crc;	// to delay the CRC check

	//........................................................................
	// Other misc variables
	//........................................................................
	int i;
	RetcodeType rc;
	int reconnect_dlg = 0;				// 1 = the reconnect dialog is displayed

	//------------------------------------------------------------------------
	// Initialize the packet buffer pointer & its max size
	//------------------------------------------------------------------------
		multi_packet_buf = Session.MetaPacket;
		multi_packet_max = Session.MetaSize;
		net = &Ipx;

	//------------------------------------------------------------------------
	// Debug stuff
	//------------------------------------------------------------------------
	Init_Queue_Mono(net);
	Update_Queue_Mono (net, 0);

	//------------------------------------------------------------------------
	// Compute the Game's CRC
	//------------------------------------------------------------------------
	Step_Ore_Digest();
	Compute_Game_CRC();

	/*
	**	A deliberate mismatch waits for the startup suppression to expire, or the checksum
	**	it corrupts is never compared. The house number keeps two armed machines from
	**	corrupting themselves identically, which would leave them in sync with each other.
	*/
	if (Session.ForceDesyncFrame >= 1 && Frame >= Session.ForceDesyncFrame
		&& !Session.LoadGame && skip_crc == 0) {

		Session.ForceDesyncFrame = Soak_Desync_Stays() ? Frame + 1 : -1;
		GameCRC ^= 0x5A5A5A5Au + (unsigned int)(PlayerPtr != NULL ? PlayerPtr->HeapID : 0);
		DebugString("Forcing a checksum mismatch on frame %d for out-of-sync testing\n", Frame);
	}

	CRC[Frame & (ARRAY_SIZE(CRC) - 1)] = GameCRC;
	PartsRing[Frame & (ARRAY_SIZE(CRC) - 1)] = GameParts;

	// Soak harness log: the value this frame's sync check compares, taken at the same point on every machine.
	Log_Sim_Frame_Checksum();

	// Diagnostics only: reads the simulation and is never compared between machines.
	Sync_Fingerprint_Record();

	//------------------------------------------------------------------------
	// If we've just started a game, or loaded a multiplayer game, we must
	// wait for all other systems to signal ready.
	//------------------------------------------------------------------------
	if (Frame==0 || Session.LoadGame) {
		//.....................................................................
		// Initialize static locals
		//.....................................................................
		for (i = 0; i < MAX_PLAYERS - 1; i++) {
			TheirFrameSync[i].frame = -1;
			TheirFrameSync[i].sent = 0;
			TheirFrameSync[i].recv = 0;
		}
		DropMember.Clear();
		DropArbiter.Clear();
		DropLog.Clear();
		DropGathering.Clear();
		DropHearsay.Clear();
		DropIntake.Clear();
		DropDesk.Clear();
		DropNotices.Clear();
		DropAnnouncements.clear();
		DropOwnCount = 0;
		DropHost = Session.Master_Player_ID();
		DropSeats = 0;
		for (i = 0; i < Session.Players.Count(); i++) {
			DropSeats |= DropCut::Bit(Session.Players[i]->Player.ID);
		}
		DropOutOfStep = 0;
		DropMarkedAt.fill(Drop_Clock_Ms());
		DropBegan = Frame;
		DropSelfExit = false;
		BadCountWritten = false;
		LateOrders = 0;
		OtherIdentities = 0;
		LastVoteAt = 0;
		skip_crc = ARRAY_SIZE(CRC);
		SentCommandCount = 0;
		NetStallCount = 0;
		NetStallTotalMs = 0;
		NetLastStallMs = 0;
		NetLastStallFrame = 0;
		Reset_Stall_Delay();
		for (i = 0; i < ARRAY_SIZE(CRC); i++)
			CRC[i] = 0;

		//.....................................................................
		// If we've loaded a saved game:
		// - If this game was saved as the result of a lost connection, clear
		//   the CRC value so it will always match the other system's
		// - Otherwise, use the GameCRC value, so we'll compare save-game files
		//   rather than scenario INI files
		//.....................................................................
		if (Session.LoadGame) {
			if (Session.EmergencySave)
				ScenarioCRC = 0;
			else
				ScenarioCRC = GameCRC;
		} else {
			ScenarioCRC = 0;
		}

		// A machine on another version, architecture, ruleset or set of rules is refused at the
		// first sync as a mismatch.
		unsigned long long const ground = Session.LoadGame ? 0ull : ScenarioGround;
		unsigned int const map_digest = Session.LoadGame ? 0u : RulesMatch::Map_Identity(ScenarioMapDigest, ground);
		unsigned int const match_hash = Rulesets::Match_Hash(map_digest);
		// The revision of the per-frame check is part of the identity: a machine that computes it differently is refused here.
		ScenarioCRC ^= Network_Build_Id() ^ match_hash ^ SyncParts::Mix(SyncParts::SEED, SyncParts::CHECK_REVISION)
			^ SyncParts::Mix(SyncParts::SEED, DropCut::PROTOCOL_REVISION);
		DebugString("Match identity: build %08X rules %08X map %08X ground %016llX tree %s\n", Network_Build_Id(), match_hash, map_digest, ground, OPENTS_TREE_DIGEST);

		//.....................................................................
		// Send our initial FRAMESYNC packet
		//.....................................................................
		SentFrameSyncCount = 0;
		SentFrameSyncTimer = BasicTimerClass<SystemTimerClass>();
		Send_FrameSync(net, SentCommandCount);

		//.....................................................................
		// Wait for the other guys
		//.....................................................................
		rc = Wait_For_Players (1, net, _timings[Session.Type].MIXFILE_RESEND_DELTA, _timings[Session.Type].FRAMESYNC_DLG_TIME,
			Session.ReconnectTimeout, multi_packet_buf, multi_packet_max,
			SentCommandCount, TheirFrameSync);

		if (rc == RC_LOAD_PENDING) {
			return;
		}

		if (rc != RC_NORMAL) {
			if (Session.Type == GAME_INTERNET){
				Register_Game_End_Time();
			}
			is_error = true;
			Session.Suspended++;
			if (rc == RC_NOT_RESPONDING) {
				WWMessageBox().Process (TXT_SYSTEM_NOT_RESPONDING, TXT_OK);
			}
			else if (rc == RC_SCENARIO_MISMATCH) {
				WWMessageBox().Process (TXT_SCENARIOS_DO_NOT_MATCH, TXT_OK);
			}
			else if (rc == RC_CANCEL) {
				is_error = false;
			}
			Session.Suspended--;
			Stop_Game(!is_error);
			return;
		}

		//.....................................................................
		// Re-initialize frame numbers (in case somebody signed off while I was
		//	waiting for MIX files to load; we would have fallen through, but
		//	their frame # would still be -1).
		//.....................................................................
		for (i = 0; i < MAX_PLAYERS - 1; i++) {
			Session.PlayerLatency[i] = 0;
			TheirFrameSync[i].frame = 0;
		}

		//.....................................................................
		// Reset the network response time computation, now that we're both
		// sending data again  (loading MIX files will have introduced
		// deceptively large values).
		//.....................................................................
		net->Reset_Response_Time(true);

		//.....................................................................
		// Initialize the frame timers
		//.....................................................................
		if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
			Process_Send_Period(net);//, 1);
		}

		//.....................................................................
		// Turn off our special load-game flags
		//.....................................................................
		if (Session.LoadGame) {
			Session.EmergencySave = false;
			Session.LoadGame = false;
		}

	} 	// end of Frame 0 wait

	//------------------------------------------------------------------------
	// Adjust connection timing parameters every 128 frames.
	//------------------------------------------------------------------------

	else if ( (Frame & 0x007f) == 0) {
		//
		// If we're using the new spiffy protocol, do proper timing handling.
		// If we're the net "master", compute our desired frame rate & new
		// 'MaxAhead' value.
		//
		//if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {

			//
			// All systems will transmit their required process time.
			//
			Generate_Process_Time_Event(net);

		//} else {
		// 	//
		// 	// For the older protocols, do the old broken timing handling.
		// 	//
		// 	Generate_Timing_Event(net, SentCommandCount);
		// }
	}

	//
	// The game "host" will transmit timing adjustment events.
	//
	if (PlayerPtr != NULL && Drop_Timing_Master() == PlayerPtr->HeapID && (Session.PrecalcMaxAhead != 0 || Session.PrecalcDesiredFrameRate != 0 || !(char)Frame)) {
		Generate_Real_Timing_Event(net, SentCommandCount);
	}

	//------------------------------------------------------------------------
	// Only process every 'FrameSendRate' frames
	//------------------------------------------------------------------------
	if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
		if (!Process_Send_Period(net)) {	//, 0)) {
			if (IsMono) {
				MonoClass::Disable();
			}
			return;
		}
	}

	Soak_Inject_Events();

	//------------------------------------------------------------------------
	// Send our data packet(s); update my command-sent counter
	//------------------------------------------------------------------------
	SentCommandCount += Send_Packets(net, multi_packet_buf, multi_packet_max,
		Session.MaxAhead, SentCommandCount);

	//------------------------------------------------------------------------
	// If this is our first time through, we're done.
	//------------------------------------------------------------------------
	if (Frame==0) {
		if (IsMono) {
			MonoClass::Disable();
		}
		return;
	}

	//------------------------------------------------------------------------
	// Frame-sync'ing: wait until it's OK to advance to the next frame.
	//------------------------------------------------------------------------
	DropScreenShown = false;
	auto const wait_started = std::chrono::steady_clock::now();
	rc = Wait_For_Players (0, net,
	NetTiming::Stall_Resend_Delta(net->Response_Time()),
	std::max((int) net->Response_Time() * 3, _timings[Session.Type].FRAMESYNC_TIMEOUT ),
	Session.ReconnectTimeout,
	multi_packet_buf, multi_packet_max, SentCommandCount, TheirFrameSync);

	if (rc == RC_LOAD_PENDING) {
		return;
	}

	if (rc != RC_NORMAL) {
		DebugString("Wait_For_Players returned %d\n", rc);
		if (Session.Type == GAME_INTERNET) {
			Register_Game_End_Time();
		}
		is_error = true;
		Session.Suspended++;
		if (rc == RC_NOT_RESPONDING) {
			WWMessageBox().Process (TXT_SYSTEM_NOT_RESPONDING, TXT_OK);
		}
		else if (rc == RC_SCENARIO_MISMATCH) {
			WWMessageBox().Process (TXT_SCENARIOS_DO_NOT_MATCH, TXT_OK);
		}
		else if (rc == RC_CANCEL) {
			is_error = false;
		}
		Session.Suspended--;
		Stop_Game(!is_error);
		return;
	}

	// The time the out-of-sync screen stood is no stall of the network.
	if (!DropScreenShown) {
		int const waited_ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - wait_started).count());
		if (waited_ms > 0) {
			++NetStallCount;
			NetStallTotalMs += static_cast<unsigned long long>(waited_ms);
			NetLastStallMs = waited_ms;
			NetLastStallFrame = Frame;
		}
		Note_Stall(waited_ms);
	}

	Drop_Align_Removals();

	//------------------------------------------------------------------------
	// Save the DoList to disk, if we're in "Record" mode
	//------------------------------------------------------------------------
	if (Session.Record) {
		Queue_Record();
	}

	//------------------------------------------------------------------------
	// Execute the DoList; if an error occurs, bail out.
	//------------------------------------------------------------------------
	if (!Execute_DoList(Session.MaxPlayers, HOUSE_FIRST, net, &skip_crc, TheirFrameSync)) {
		DebugString("Failure executing DoList\n");
		if (Session.Type == GAME_INTERNET){
			Register_Game_End_Time();
		}
		Stop_Game();
		return;
	}

	//------------------------------------------------------------------------
	// Clean out the DoList
	//------------------------------------------------------------------------
	Clean_DoList(net);

	if (IsMono) {
		MonoClass::Disable();
	}

}	// end of Queue_AI_Multiplayer


/// <summary>
/// Waits for the other players to reach the end of the game.
/// This routine is called once the game is decided but the other systems may still be a
/// few frames behind. It keeps the connections serviced, the frame syncs flowing and the
/// map rendering until everybody has caught up, then signs off with a flurry of frame
/// syncs so nobody is left waiting on us. A player who never answers is given up on rather
/// than waited for forever.
/// </summary>
void Wait_For_End_Of_Queue(void)
{
	DebugString("Waiting to exit game\n");

	//........................................................................
	// Enums:
	//........................................................................
	enum {
		MIXFILE_RESEND_DELTA = 2 * TIMER_SECOND,     // ticks b/w resends
		MIXFILE_TIMEOUT = 2 * TIMER_MINUTE,          // timeout waiting for mixfiles.
		FRAMESYNC_DLG_TIME = (3*TIMER_SECOND),       // time until displaying reconnect dialog
		FRAMESYNC_TIMEOUT = (15*TIMER_SECOND),       // timeout waiting for frame sync packet
	};

	//........................................................................
	// Variables for sending, receiving & parsing packets:
	//........................................................................
	ConnManClass *net;					// ptr to access all multiplayer functions
	EventClass packet;					// for sending single frame-sync's
	char *multi_packet_buf;				// buffer for sending/receiving
	int multi_packet_max;				// max length of multi_packet_buf
	int their_oldest_frame;			// other players' oldest frame #
	int their_oldest_index;
	int i;


	//........................................................................
	// Variables for sending, receiving & parsing packets:
	//........................................................................
	EventClass *event;      // event ptr for parsing incoming packets
	int packetlen;          // size of meta-packet sent, & received
	int id;                 // id of other player
	int messages_this_loop; // to limit # messages processed each loop
	int message_limit;      // max # messages we'll read each frame
	RetcodeType rc;
	int num_ready;							// # players signalling ready
	num_ready = 0;

	int x,y;


	//------------------------------------------------------------------------
	// Initialize the packet buffer pointer & its max size
	//------------------------------------------------------------------------
		multi_packet_buf = Session.MetaPacket;
		multi_packet_max = Session.MetaSize;
		net = &Ipx;

	//------------------------------------------------------------------------
	// Send our data packet(s); update my command-sent counter
	//------------------------------------------------------------------------
	SentCommandCount += Send_Packets(net, multi_packet_buf, multi_packet_max,
		Session.MaxAhead, SentCommandCount);

	CDTimerClass<SystemTimerClass> timer1 = TIMER_SECOND / 4;
	CDTimerClass<SystemTimerClass> timer2 = 10 * TIMER_SECOND;
	BasicTimerClass<SystemTimerClass> timer3;

	DebugString("Entering wait loop\n");

	while (true) {

		Keyboard->Check();

		Update_Queue_Mono (net, 2);

		//---------------------------------------------------------------------
		// Resend a frame-sync packet if longer than one propagation delay goes
		// by; this prevents a "deadlock".  If he's waiting for me to advance,
		// but has missed my last few FRAMEINFO packets, I may be waiting for
		// him to advance.  Resending a FRAMESYNC ensures he knows what frame
		// number I'm on.
		//---------------------------------------------------------------------
		if (!timer1) {
			timer1 = TIMER_SECOND / 4;		// time to retry
			Update_Queue_Mono (net, 3);
			DebugString("Resending framesync\n");
			Send_FrameSync(net, SentCommandCount);
		}

		//---------------------------------------------------------------------
		// Service the connections
		//---------------------------------------------------------------------
		net->Service();

		if (!timer2) {
			DebugString("Timed out waiting for end game!\n");
			return;
		}


		//---------------------------------------------------------------------
		// Check for an incoming message.  We must still process commands
		// even if 'first_time' is set, in case the other system got my 1st
		// FRAMESYNC, but I didn't get his; he'll be at the next frame, and
		// may be sending commands.
		// We have to limit the number of incoming messages we handle; it's
		// possible to go into an infinite loop processing modem messages.
		// (This feature is disabled for Ten; we need to keep the TCP buffers
		// clear, so we read all the packets we can every time.)
		//---------------------------------------------------------------------
		messages_this_loop = 0;
		message_limit = MAX_EVENTS;

		while ( (messages_this_loop++ < message_limit) &&
			net->Get_Private_Message (multi_packet_buf, multi_packet_max, &packetlen, &id) ) {

			Keyboard->Check();

			Update_Queue_Mono (net, 5);

			/*..................................................................
			Get an event ptr to the incoming message
			..................................................................*/
			event = (EventClass *)multi_packet_buf;

			//------------------------------------------------------------------
				// Process the incoming packet
				//------------------------------------------------------------------
				rc = Process_Receive_Packet(net, multi_packet_buf, id, packetlen, TheirFrameSync, &timer3);

			//..................................................................
			// Service the connection, to clean out the receive queues
			//..................................................................
			net->Service();
		}

		Call_Back();

		if (SpecialDialog == SDLG_NONE) {
			KeyNumType key;
			Map.Input(key, x, y);
			if (key) {
				Keyboard_Process(key);
			}
			TacticalMap->AI();
			Map.Render();
		}

		//------------------------------------------------------------------------
		//	Find the oldest frame # in 'their_frame'
		//------------------------------------------------------------------------
		their_oldest_index = -1;
		their_oldest_frame = Frame + 1000;
		for (i = 0; i < net->Num_Connections(); i++) {
			if (TheirFrameSync[i].frame < their_oldest_frame) {
				their_oldest_frame = TheirFrameSync[i].frame;
				their_oldest_index = i;
			}
		}

		if (int(their_oldest_frame + Session.FrameSendRate) < Frame) {
			DebugString("Waiting for player %d on frame %d\n", their_oldest_index, TheirFrameSync[their_oldest_index].frame);
			continue;
		}
		break;

	}

	DebugString("their_oldest_frame = %d\n", their_oldest_frame);
	DebugString("All players have finished - ready to proceed to score screen\n");

	Send_FrameSync(net, SentCommandCount);
	Send_FrameSync(net, SentCommandCount);
	Send_FrameSync(net, SentCommandCount);
	Send_FrameSync(net, SentCommandCount);
}


// Whether every player has been heard from who is not known to be gone.
static bool Everybody_Answered(ConnManClass *net, FrameSyncStruct *their)
{
	for (int i = 0; i < net->Num_Connections(); i++) {
		NodeNameType const * const seat = Current_Player_From_ID(net->Connection_ID(i));
		if (their[i].frame == -1 && (seat == NULL || seat->Player.Absence == SEAT_PRESENT)) {
			return(false);
		}
	}
	return(true);
}

/***************************************************************************
 * Wait_For_Players -- Waits for other systems to come on-line             *
 *                                                                         *
 * This routine performs the most critical logic in multiplayer; that of   *
 * synchronizing my frame number with those of the other systems.          *
 *                                                                         *
 * INPUT:                                                                  *
 *      first_time            1 = 1st time this routine is called          *
 *      net                  ptr to connection manager                     *
 *      resend_delta         time (ticks) between FRAMESYNC resends        *
 *      dialog_time            time (ticks) until pop up a reconnect dialog*
 *      timeout               time (ticks) until we give up the ghost      *
 *      multi_packet_buf      buffer to store packets in                   *
 *      my_sent               # commands I've sent so far                  *
 *      their_frame            array of their frame #'s                    *
 *      their_sent            array of their CommandCount values           *
 *      their_recv            array of # cmds I've received from them      *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      RC_NORMAL            OK to advance to the next frame               *
 *      RC_CANCEL            user hit 'Cancel' at the timeout countdown dlg*
 *      RC_NOT_RESPONDING      other player(s) not responding              *
 *      RC_SCENARIO_MISMATCH   scenario's don't match (first_time only)    *
 *      RC_LOAD_PENDING      every machine agreed to load a save           *
 *      RC_OUT_OF_SYNC       user quit at the out-of-sync screen           *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int SyncWaitElapsed;		/// how long Wait_For_Players has been waiting
static int SyncWaitTimeout;		/// the whole wait before the decision, in ticks

static RetcodeType Wait_For_Players(int first_time, ConnManClass *net,
	int resend_delta, int dialog_time, int timeout, char *multi_packet_buf,
	int multi_packet_max, int my_sent, FrameSyncStruct *their)
{
	SyncWaitTimeout = timeout;

	//........................................................................
	// Variables for sending, receiving & parsing packets:
	//........................................................................
	EventClass *event;      // event ptr for parsing incoming packets
	int packetlen;          // size of meta-packet sent, & received
	int id;                 // id of other player
	int messages_this_loop; // to limit # messages processed each loop
	int message_limit;      // max # messages we'll read each frame

	/*
	 * ........................................................................
	 * Variables for the frame-sync stall display
	 * ........................................................................
	 */
	bool stall_drawn = false;			/// true = the current stall has been recorded
	int loop_count;						/// # of times through the wait loop

	//........................................................................
	// Timing variables
	//........................................................................
	CDTimerClass<SystemTimerClass> retry_timer;		// time between FRAMESYNC packet resends
	CDTimerClass<SystemTimerClass> dialog_timer;	// time to pop up a dialog
	CDTimerClass<SystemTimerClass> timeout_timer;	// general-purpose timeout
	BasicTimerClass<SystemTimerClass> timer;

	//........................................................................
	// Dialog variables
	//........................................................................
	int reconnect_dlg = 0;				// 1 = the reconnect dialog is displayed

	//........................................................................
	// Other misc variables
	//........................................................................
	KeyNumType input;   // for user input
	int x,y;            // for map input
	RetcodeType rc;

	//------------------------------------------------------------------------
	// Wait to hear from all other players
	//------------------------------------------------------------------------
	retry_timer = resend_delta; // time to retry
	dialog_timer = dialog_time; // time to show dlg
	timeout_timer = timeout;    // time to bail out
	timer = 0;
	loop_count = 0;
	unsigned const wait_began = GetTickCount();
	long long const standing_since = Drop_Clock_Ms();

	while (1) {
		Keyboard->Check();

		// A background test run has nobody to answer the reconnect dialog: it leaves when closed,
		// and when the other machines have not answered for the longest wait it will sit through.
		if (Spawner_Background_Quit() || Spawner_Background_Wait_Expired(wait_began)) {
			if (reconnect_dlg) {
				Close_Reconnect_Dialog();
			}
			DebugString("Background mode: giving up the wait for the other players\n");
			return(first_time ? RC_NOT_RESPONDING : RC_CANCEL);
		}

		// A load every machine agreed on ends the wait; the main loop performs it.
		if (SaveManager.Multiplayer_Load_Is_Pending()) {
			if (reconnect_dlg) {
				Close_Reconnect_Dialog();
			}
			return(RC_LOAD_PENDING);
		}

		Update_Queue_Mono (net, 2);

		//---------------------------------------------------------------------
		// Resend a frame-sync packet if longer than one propagation delay goes
		// by; this prevents a "deadlock".  If he's waiting for me to advance,
		// but has missed my last few FRAMEINFO packets, I may be waiting for
		// him to advance.  Resending a FRAMESYNC ensures he knows what frame
		// number I'm on.
		//---------------------------------------------------------------------
		if (!retry_timer) {
			retry_timer = resend_delta;		// time to retry
			Update_Queue_Mono (net, 3);
			Send_FrameSync(net, my_sent);
			Drop_Resend(net, their);
		}

		//---------------------------------------------------------------------
		// Service the connections
		//---------------------------------------------------------------------
		net->Service();

		//---------------------------------------------------------------------
		// Pop up a reconnect dialog if enough time goes by
		//---------------------------------------------------------------------
		if (!dialog_timer && SpecialDialog==SDLG_NONE) {
			int fresh = (reconnect_dlg==0);
			int reconn = (first_time==0);

			if (Process_Reconnect_Dialog(&timeout_timer, their,				//	(Returns immediately.)
				net->Num_Connections(), reconn, fresh, &timer)) {
				if (reconnect_dlg) {
					Close_Reconnect_Dialog();
				}
				// The others hear of it at once and need not wait for the whole limit.
				if (!first_time) {
					Sign_Off_Match();
				}
				return(RC_CANCEL);
			}

			/*
			 * ..................................................................
			 * Tally one pending kick proposal per pass.
			 * ..................................................................
			 */
			if (Session.KickProposals.Count() > 0) {
				Cast_Kick_Vote(Session.KickProposals[0]->Kick.KickerID, Session.KickProposals[0]->Kick.KickeeID);
				delete Session.KickProposals[0];
				Session.KickProposals.Delete_Index(0);
			}

			/*
			 * ..................................................................
			 * Kick anyone who has been voted out by all the other players.
			 * ..................................................................
			 */
			for (int i = 0; i < Session.Players.Count(); i++) {
				int const player_id = Session.Players[i]->Player.ID;
				if (player_id < 0 || player_id >= MAX_PLAYERS) {
					continue;
				}

				int votes = Session.KickVoteCount[player_id];
				// With two players the other one's vote alone does not put this machine out.
				if (votes >= Session.Players.Count() - 1 && !(i == 0 && Session.Players.Count() == 2)) {
					if (i == 0) {
						DebugString("Kicking player %s from the game due to %d votes\n", Session.Players[i]->Name, votes);
						DebugString("Outvoted player is me!\n");
						if (reconnect_dlg) {
							Close_Reconnect_Dialog();
						}
						return(RC_CANCEL);
					}
					// The master goes by the votes it has counted itself; a master who is voted out is left by everybody.
					if (!first_time && Session.Players[i]->Player.Absence != SEAT_LEFT
						&& (Session.Am_I_Master() || player_id == Session.Master_Player_ID())) {
						DebugString("Kicking player %s from the game due to %d votes\n", Session.Players[i]->Name, votes);
						Drop_Note_Absent(*Session.Players[i], SEAT_LEFT);
					}
				}
			}

			reconnect_dlg = 1;
		}
		//---------------------------------------------------------------------
		// After a drop the dialog timer starts over while the shell screen is
		// still up; it keeps drawing and taking input meanwhile.
		//---------------------------------------------------------------------
		else if (reconnect_dlg && SpecialDialog==SDLG_NONE && Shell_Reconnect_Is_Open()) {
			if (Process_Reconnect_Dialog(&timeout_timer, their,
				net->Num_Connections(), (first_time==0), 0, &timer)) {
				Close_Reconnect_Dialog();
				if (!first_time) {
					Sign_Off_Match();
				}
				return(RC_CANCEL);
			}
		}

		//---------------------------------------------------------------------
		// Exit if too much time goes by (the other system has crashed or
		// bailed)
		//---------------------------------------------------------------------
		if (!timeout_timer) {
			//..................................................................
			// For the first-time run, just give up; something's wrong.
			//..................................................................
			if (first_time) {
				if (reconnect_dlg) {
					Close_Reconnect_Dialog();
				}
				return(RC_NOT_RESPONDING);
			}
			//..................................................................
			// Otherwise, we're in the middle of a game; so, the modem &
			// network must deal with a timeout differently.
			//..................................................................
			else {
				Update_Queue_Mono (net, 4);

				if (Handle_Timeout(net, their)) {
					Map.Flag_To_Redraw(GS_REDRAW_ALL);	// erase modem reconnect dialog
					Map.Render();
					retry_timer = resend_delta;
					dialog_timer = dialog_time;
					timeout_timer = timeout;
				} else {
					if (reconnect_dlg) {
						Close_Reconnect_Dialog();
					}
					return(RC_NOT_RESPONDING);
				}
			}
		}

		//---------------------------------------------------------------------
		// Check for an incoming message.  We must still process commands
		// even if 'first_time' is set, in case the other system got my 1st
		// FRAMESYNC, but I didn't get his; he'll be at the next frame, and
		// may be sending commands.
		// We have to limit the number of incoming messages we handle; it's
		// possible to go into an infinite loop processing modem messages.
		//---------------------------------------------------------------------
		messages_this_loop = 0;
		message_limit = MAX_EVENTS;

		while ( (messages_this_loop++ < message_limit) &&
			net->Get_Private_Message (multi_packet_buf, multi_packet_max, &packetlen, &id) ) {

			Keyboard->Check();

			Update_Queue_Mono (net, 5);

			/*..................................................................
			Get an event ptr to the incoming message
			..................................................................*/
			event = (EventClass *)multi_packet_buf;

			//------------------------------------------------------------------
			// Process the incoming packet
			//------------------------------------------------------------------
			rc = Process_Receive_Packet(net, multi_packet_buf, id, packetlen, their, &timer);
			//..................................................................
			// Scenario's don't match
			//..................................................................
			if (rc == RC_SCENARIO_MISMATCH) {
				if (reconnect_dlg) {
					Close_Reconnect_Dialog();
				}
				return(RC_SCENARIO_MISMATCH);
			}

			//..................................................................
			// Service the connection, to clean out the receive queues
			//..................................................................
			net->Service();
		}

		Drop_Service(net, their);
		if (DropSelfExit) {
			if (reconnect_dlg) {
				Close_Reconnect_Dialog();
			}
			Sign_Off_Match();
			Drop_Tell_Player();
			return(RC_CANCEL);
		}

		//---------------------------------------------------------------------
		// The out-of-sync screen opens once two machines name the same player;
		// what this machine alone sees different stops nobody.
		//---------------------------------------------------------------------
		if (!first_time && DropNotices.Is_Due(PlayerPtr->HeapID, net->Num_Connections() + 1, Drop_Clock_Ms(), standing_since)) {
			if (reconnect_dlg) {
				Close_Reconnect_Dialog();
				reconnect_dlg = 0;
			}
			rc = Out_Of_Step_Screen();
			if (rc != RC_NORMAL) {
				return(rc);
			}
			retry_timer = resend_delta;
			dialog_timer = dialog_time;
			timeout_timer = timeout;
		}

		//---------------------------------------------------------------------
		// Debug output
		//---------------------------------------------------------------------
		if (reconnect_dlg) {
			Print_Framesync_Values(Frame, Session.MaxAhead, net->Num_Connections(),
				their, my_sent);
		}

		//---------------------------------------------------------------------
		// Attempt to advance to the next frame.
		//---------------------------------------------------------------------
		//.....................................................................
		// For the first-time run, just check to see if we've heard from
		// everyone.
		//.....................................................................
		if (first_time) {
			if (Everybody_Answered(net, their)) {
				break;
			}
		}
		//.....................................................................
		// For in-game processing, we have to check their_sent, their_recv,
		// their_frame, etc.
		//.....................................................................
		else {
			int frame_stall;					/// who's holding up the frame count
			int count_stall;					/// who's holding up the command count

			if (Can_Advance(net, Session.MaxAhead, their, &frame_stall, &count_stall)) {
				break;
			}

			/*
			 * ..................................................................
			 * Record (and optionally display) who's stalling the game.
			 * ..................................................................
			 */
			int show_stall = 1;
			if (Session.ShowInternetDebug && loop_count > 0 && (!stall_drawn || frame_stall != -1 || count_stall != -1)) {
				Multiplayer_Debug_Print(true);
			} else if (stall_drawn) {
				show_stall = 0;
			}
			if (show_stall) {
				if (frame_stall != -1) {
					if (Session.ShowInternetDebug) {
						VisibleSurface->Fill_Rect(Rect(frame_stall + 100, 475, 35, 3), DSurface::Build_Hicolor_Pixel(255, 255, 40));
					}
					Session.ConnectionStats[frame_stall].FrameSyncStalls++;
				}
				if (count_stall != -1) {
					if (Session.ShowInternetDebug) {
						VisibleSurface->Fill_Rect(Rect(count_stall + 140, 475, 40, 3), DSurface::Build_Hicolor_Pixel(255, 40, 40));
					}
					Session.ConnectionStats[count_stall].CommandCountStalls++;
				}
				stall_drawn = true;
			}
		}

		//---------------------------------------------------------------------
		// Service game stuff.  Servicing the map's input, and rendering the
		// map, allows the map to scroll even though we're hung up waiting for
		// packets.  Don't do this if 'first_time' is set, since users could be
		// waiting a very long time for all systems to load the scenario, and
		// it gets frustrating being able to scroll around without doing
		// anything.
		//---------------------------------------------------------------------
		Call_Back();
		bool drew = false;
		if (!first_time && SpecialDialog == SDLG_NONE && reconnect_dlg==0 && Stall_Render_Due()) {
			Map.Input(input, x, y);
			if (input)
				Keyboard_Process(input);
			TacticalMap->AI();
			Map.Render();
			drew = true;
		}

		// A stalled game waits for packets; it need not use a whole core to do it.
		if (!drew) {
			Sleep(1);
		}

		loop_count++;

	}	/* end of while */

	if (reconnect_dlg) {
		Close_Reconnect_Dialog();
	}
	if (stall_drawn && Session.ShowInternetDebug) {
		Rect rect(100, 475, 540, 4);
		VisibleSurface->Fill_Rect(rect, 0);
	}
	return(RC_NORMAL);

}	// end of Wait_For_Players


/***************************************************************************
 * Generate_Timing_Event -- computes & queues a RESPONSE_TIME event        *
 *                                                                         *
 * This routine adjusts the connection timing on the local system; it also *
 * optionally generates a RESPONSE_TIME event, to tell all systems to      *
 * dynamically adjust the current MaxAhead value.  This allows both the    *
 * MaxAhead & the connection retry logic to have dynamic timing, to adjust *
 * to varying line conditions.                                             *
 *                                                                         *
 * INPUT:                                                                  *
 *      net         ptr to connection manager                              *
 *      my_sent      # commands I've sent out so far                       *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Generate_Timing_Event(ConnManClass *net, int my_sent)
{
	unsigned int resp_time;			// connection response time, in ticks
	EventClass ev;

	//------------------------------------------------------------------------
	// Measure the current connection response time.  This time will be in
	// 60ths of a second, and represents full round-trip time of a packet.
	// To convert to one-way packet time, divide by 2; to convert to game
	// frames, divide again by 4, assuming a game rate of 15 fps.
	//------------------------------------------------------------------------
	resp_time = net->Response_Time();

	//------------------------------------------------------------------------
	//	Adjust my connection retry timing; only do this if I've sent out more
	// than 5 commands, so I know I have a measure of the response time.
	//------------------------------------------------------------------------
	if (my_sent > 5) {

		net->Set_Timing (resp_time + TIMER_SECOND / 6, -1, (resp_time * 4) + TIMER_SECOND / 4);

		//.....................................................................
		// If I'm the network "master", I'm also responsible for updating the
		// MaxAhead value on all systems, so do that here too.
		//.....................................................................
		if (Session.Am_I_Master()) {
			ev.Type = EventClass::RESPONSE_TIME;
			//..................................................................
			// For multi-frame compressed events, the MaxAhead must be an even
			// multiple of the FrameSendRate.
			//..................................................................
			if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
				ev.Data.FrameInfo.Delay = std::max( ((((resp_time / 8) +
					(Session.FrameSendRate - 1)) / Session.FrameSendRate) *
					Session.FrameSendRate), (Session.FrameSendRate * 2) );
			}
			//..................................................................
			// For sending packets every frame, just use the 1-way connection
			// response time.
			//..................................................................
			else {
				if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
					ev.Data.FrameInfo.Delay = std::max<unsigned int>( (resp_time / 8),
						 NETWORK_MIN_MAX_AHEAD );
				}
			}
			OutList.push_back(ev);
		}
	}

}	// end of Generate_Timing_Event


// The host's stall reaction. Wall-clock time only decides when the host sends a TIMING event; the
// delay itself changes on every machine when that event executes.
static AdaptiveDelay StallDelay;

static long long Stall_Clock_Ms(void)
{
	return(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

static int Stall_Floor_Now(void)
{
	return(StallDelay.Floor(Stall_Clock_Ms()));
}

static void Reset_Stall_Delay(void)
{
	StallDelay.Reset();
}


void Queue_Get_Net_Perf_Stats(QueueNetPerfStats & out)
{
	out.StallCount = NetStallCount;
	out.TotalStallMs = NetStallTotalMs;
	out.LastStallMs = NetLastStallMs;
	out.LastStallFrame = NetLastStallFrame;
	out.StallFloorFrames = Stall_Floor_Now();
	out.TotalPacketDrops = 0;
	for (unsigned int count : NetworkPacketDrops) {
		out.TotalPacketDrops += count;
	}
	out.SentCommandCount = SentCommandCount;
}

static void Note_Stall(int wait_ms)
{
	if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH || PlayerPtr == NULL || Drop_Timing_Master() != PlayerPtr->HeapID) {
		return;
	}
	// One timing order at a time: this one would put back the send rate and the speed of before the one that still waits.
	for (EventClass const & event : DoList) {
		if (event.Type == EventClass::TIMING && event.ID == PlayerPtr->HeapID && !event.IsExecuted) {
			return;
		}
	}
	// At its lowest speed the match waits for a slower machine in every send period; more input delay does not shorten that.
	int slowest = 0;
	for (int i = 1; i < Session.Players.Count(); i++) {
		slowest = std::max(slowest, (int)Session.Players[i]->Player.ProcessTime);
	}
	wait_ms -= NetTiming::Slow_Machine_Wait_Ms(slowest, Session.DesiredFrameRate, (int)Session.FrameSendRate);
	int const request = StallDelay.On_Wait(wait_ms, Stall_Clock_Ms(), Session.MaxAhead, Session.DesiredFrameRate, Session.FrameSendRate);
	if (request == 0) {
		return;
	}
	DebugString("Stall of %d ms: asking for an input delay of %d frames on frame %d\n", wait_ms, request, Frame);
	EventClass ev;
	ev.Type = EventClass::TIMING;
	ev.Data.Timing.DesiredFrameRate = Session.DesiredFrameRate;
	ev.Data.Timing.MaxAhead = request + (Scen->Special.IsFogOfWar ? 10 : 0);
	ev.Data.Timing.FrameSendRate = Session.FrameSendRate;
	OutList.push_back(ev);
}


/***************************************************************************
 * Generate_Real_Timing_Event -- Generates a TIMING event                  *
 *                                                                         *
 * INPUT:                                                                  *
 *      net         ptr to connection manager                              *
 *      my_sent      # commands I've sent out so far                       *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   07/02/1996 BRR : Created.                                             *
 *=========================================================================*/
static void Generate_Real_Timing_Event(ConnManClass *net, int my_sent)
{
	unsigned int resp_time;			// connection response time, in ticks
	EventClass ev;
	int highest_ticks;
	int i;
	int specified_frame_rate;

	if (Session.PrecalcMaxAhead != 0 || Session.PrecalcDesiredFrameRate != 0) {
		DebugString("Sending precalculated network timings on frame %d\n", Frame);

		ev.Type = EventClass::TIMING;
		ev.Data.Timing.DesiredFrameRate = Session.PrecalcDesiredFrameRate;
		ev.Data.Timing.MaxAhead = Session.PrecalcMaxAhead;
		ev.Data.Timing.FrameSendRate = Session.PrecalcDesiredFrameRate > 30u ? 10 : 5;

		OutList.push_back(ev);

		Session.PrecalcMaxAhead = 0;
		Session.PrecalcDesiredFrameRate = 0;

		return;
	}


	//
	// If we haven't sent out at least 5 guaranteed-delivery packets, don't
	// bother trying to measure our connection response time; just return.
	//
	if (my_sent < 5) {
		return;
	}

	//
	// Find the highest processing time we have stored
	//
	highest_ticks = 0;
	int slowest_house = -1;
	for (i = 0; i < Session.Players.Count(); i++) {

		//
		// If we haven't heard from all systems yet, bail out.
		//
		if (Session.Players[i]->Player.ProcessTime == -1) {
			return;
		}
		if (Session.Players[i]->Player.ProcessTime > highest_ticks) {
			highest_ticks = Session.Players[i]->Player.ProcessTime;
			slowest_house = Session.Players[i]->Player.ID;
		}
	}

	//
	// The desired frame rate is the lower of what the user has dialed into the options screen
	// and what the slowest machine can run at. The new values reach the session only when the
	// event executes, on every machine at the same frame, the sender included.
	//
	switch (Options.GameSpeed) {
		case 0:
			specified_frame_rate = 60;
			break;
		case 1:
			specified_frame_rate = 45;
			break;
		default:
			specified_frame_rate = 60 / Options.GameSpeed;
			break;
	}

	//
	// Measure the current connection response time.  This time will be in
	// 60ths of a second, and represents full round-trip time of a packet.
	//
	NetTiming::Input input;
	input.HighestTicks = highest_ticks;
	input.SpecifiedFrameRate = specified_frame_rate;
	input.ResponseTime = net->Response_Time();
	// A player whose packets go through this machine is as far away as both lines and the pass here together.
	for (Detour::Desk::Wish const & wish : DropDesk.All(Drop_Clock_Ms())) {
		int const from = net->Connection_Index(wish.House);
		int const to = net->Connection_Index(wish.Asker);
		if (from >= 0 && to >= 0) {
			input.ResponseTime = std::max<unsigned int>(input.ResponseTime, Ipx.Avg_Response_Time(from) + Ipx.Avg_Response_Time(to)
				+ 2 * Session.FrameSendRate * TIMER_SECOND / std::max(1, Session.DesiredFrameRate));
		}
	}
	input.LatencyFudge = Session.LatencyFudge;
	input.IsInternet = (Session.Type == GAME_INTERNET);
	input.CurrentSendRate = Session.FrameSendRate;
	input.IsFogOfWar = Scen->Special.IsFogOfWar;
	NetTiming::Result timing = NetTiming::Compute(input);
	if (timing.DesiredFrameRate < specified_frame_rate) {
		DebugString("Match speed %d instead of %d: house %d needs %d ms per frame\n", timing.DesiredFrameRate, specified_frame_rate, slowest_house, highest_ticks);
	}
	int const fog_padding = Scen->Special.IsFogOfWar ? 10 : 0;
	timing.MaxAhead = NetTiming::Apply_Floor(timing.MaxAhead - fog_padding, Stall_Floor_Now(), timing.FrameSendRate) + fog_padding;
	resp_time = timing.ResponseTime;
	if (input.ResponseTime != 0 && Session.LatencyFudge >= 0 && Session.LatencyFudge <= 3) {
		DebugString("Response time = %d\n", resp_time);
	}

	ev.Type = EventClass::TIMING;
	ev.Data.Timing.DesiredFrameRate = timing.DesiredFrameRate;
	ev.Data.Timing.MaxAhead = timing.MaxAhead;
	ev.Data.Timing.FrameSendRate = timing.FrameSendRate;

	OutList.push_back(ev);

	//
	// Adjust my connection retry timing.  These values set the retry timeout
	// to just over one round-trip time, the 'maxretries' to -1, and the
	// connection timeout to allow for about 4 retries.
	//
	if (Session.Players.Count() == 1 && resp_time == 0) {
		resp_time = TIMER_SECOND / 2;
	}
	net->Set_Timing (NetTiming::Retry_Delta(resp_time), -1, std::max<unsigned>(2 * TIMER_SECOND, (resp_time*8) + TIMER_SECOND / 4), false);
}


/***************************************************************************
 * Generate_Process_Time_Event -- Generates a PROCESS_TIME event           *
 *                                                                         *
 * INPUT:                                                                  *
 *      net         ptr to connection manager                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   07/02/1996 BRR : Created.                                             *
 *=========================================================================*/
static void Generate_Process_Time_Event(ConnManClass *net)
{
	EventClass ev;
	int avgticks;
	unsigned int resp_time;			// connection response time, in ticks

	//
	// Measure the current connection response time.  This time will be in
	// 60ths of a second, and represents full round-trip time of a packet.
	// To convert to one-way packet time, divide by 2; to convert to game
	// frames, ....uh....
	//
	resp_time = net->Response_Time();

	//
	// Adjust my connection retry timing.  These values set the retry timeout
	// to just over one round-trip time, the 'maxretries' to -1, and the
	// connection timeout to allow for about 4 retries.
	//
	switch (Session.LatencyFudge) {
		case 0:
			DebugString("Response time = %d\n", resp_time);
			break;
		case 1:
			resp_time += resp_time >> 1;
			DebugString("Response time = %d\n", resp_time);
			break;
		case 2:
			resp_time *= 2;
			DebugString("Response time = %d\n", resp_time);
			break;
		case 3:
			resp_time *= 3;
			DebugString("Response time = %d\n", resp_time);
			break;
	}
	net->Set_Timing (NetTiming::Retry_Delta(resp_time), -1, std::max<unsigned>(2 * TIMER_SECOND, (resp_time * 8) + TIMER_SECOND / 4), false);

	if (IsMono) {
		MonoClass::Enable();
		Mono_Set_Cursor(0,23);
		Mono_Printf("Processing Ticks:%03d Frames:%03d\n", Session.ProcessTicks,Session.ProcessFrames);
		MonoClass::Disable();
	}

	avgticks = Session.ProcessTicks / Session.ProcessFrames;

	ev.Type = EventClass::PROCESS_TIME;
	ev.Data.ProcessTime.AverageTicks = avgticks;
	OutList.push_back(ev);

	Session.ProcessTicks = 0;
	Session.ProcessFrames = 0;

	if (Session.Type == GAME_INTERNET && (Frame & 0x3FF) == 0) {
		net->Reset_Response_Time(false);
	}
}


/***************************************************************************
 * Process_Send_Period -- timing for sending packets every 'n' frames      *
 *                                                                         *
 * This function is for a CommProtocol of COMM_PROTOCOL_MULTI_E_COMP only. *
 * It determines if it's time to send a packet or not.                     *
 *                                                                         *
 * INPUT:                                                                  *
 *      net      ptr to connection manager                                 *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      1 = it's time to send a packet; 0 = don't send a packet this frame.*
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Process_Send_Period(ConnManClass *net)	//, int init)
{
	//------------------------------------------------------------------------
	// If the current frame # is not an even multiple of 'FrameSendRate', then
	// it's not time to send a packet; just return.
	//------------------------------------------------------------------------
	if (Frame != (int)(((Frame + (Session.FrameSendRate - 1)) /
		Session.FrameSendRate) * Session.FrameSendRate) ) {

		net->Service();

		if (IsMono) {
			MonoClass::Disable();
		}

		return(0);
	}

	return(1);


}	// end of Process_Send_Period


/***************************************************************************
 * Send_Packets -- sends out events from the OutList                       *
 *                                                                         *
 * This routine computes how many events can be sent this frame, and then  *
 * builds the "meta-packet" & sends it.                                    *
 *                                                                         *
 * The 'cap' value is the max # of events we can send.  Ideally, it should *
 * be based upon the bandwidth of our connection.  Currently, it's just    *
 * hardcoded to prevent the modem from having to resend "too much" data,   *
 * which is about 200 bytes per frame.                                     *
 *                                                                         *
 * INPUT:                                                                  *
 *      net                  ptr to connection manager                     *
 *      multi_packet_buf      buffer to store packets in                   *
 *      multi_packet_max      max size of multi_packet_buf                 *
 *      max_ahead            current game MaxAhead value                   *
 *      my_sent               # commands I've sent this game               *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      # events sent, NOT including the FRAMEINFO event                   *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Send_Packets(ConnManClass *net, char *multi_packet_buf,
	int multi_packet_max, int max_ahead, int my_sent)
{
	int cnt;
	int cap;        // max # events to send, NOT including FRAMEINFO event
	int ack_req;    // 0 = no ack required on outgoing packet
	int packetlen;  // size of meta-packet sent
	int processed;
	int num = 0;

	// Only what another machine can take is sent: a packet with anything else in it is refused there as a whole.
	std::erase_if(OutList, [](EventClass const & event) { return(!NetPacket::Is_Relayable(event.Type)); });

	cap = (int)OutList.size();
	cnt = cap;

	//------------------------------------------------------------------------
	// Build our meta-packet & transmit it.
	//------------------------------------------------------------------------
	while (1) {
		//Keyboard->Check();

		Update_Queue_Mono (net, 1);

		//.....................................................................
		// If there are no commands this frame, we'll just be sending a FRAMEINFO
		//	packet; no ack is required.  For the modem's sake, check
		// Session.NumPlayers; no ACK is needed if we're just sending to someone
		// who's left the game.
		//.....................................................................
		if (cap == 0 || OutList.empty() || Session.NumPlayers == 1) {
			ack_req = 0;
		}
		else {
			ack_req = 1;
		}

		//.....................................................................
		// Build & send out our message
		//.....................................................................
		packetlen = Build_Send_Packet (multi_packet_buf, multi_packet_max,
			max_ahead, my_sent + num, cap, processed);

		// The own commands are kept by number too, for a machine that asks for them again.
		for (int i = processed; i > 0; i--) {
			EventClass const & order = DoList[DoList.size() - i];
			DropOwnCount++;
			DropLog.Add(PlayerPtr->HeapID, DropOwnCount, order, Frame - 3 * static_cast<int>(Session.MaxAhead));
		}

		cap -= processed;
		num += processed;
		if (processed) {
			ack_req = 1;
		}

		net->Send_Private_Message (multi_packet_buf, packetlen, ack_req);
		SentFrameSyncCount++;

		//.....................................................................
		// Call Service() to actually send the packet
		//.....................................................................
		net->Service();

		//.....................................................................
		// Stop if there's no more data to send, or if our send queue is
		// filling up.
		//.....................................................................
		if (OutList.empty() || (int)OutList.size() > cnt) {
			break;
		}
		if (cap == 0) {
			break;
		}
	}

	return(num);

}	// end of Send_Packets


/***************************************************************************
 * Send_FrameSync -- Sends a FRAMESYNC packet                              *
 *                                                                         *
 * This routine is used to periodically remind the other systems that      *
 * we're still here, and to tell them what frame # we're on, in case       *
 * they've missed my FRAMEINFO packets.                                    *
 *                                                                         *
 * INPUT:                                                                  *
 *      net            ptr to connection manager                           *
 *      cmd_count      # commands I've sent so far                         *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Send_FrameSync(ConnManClass *net, int cmd_count)
{
	EventClass packet;

	//------------------------------------------------------------------------
	// Build a frame-sync event to send.  FRAMESYNC packets contain a
	// scenario-based CRC rather than a game-state-based CRC, to let the
	// games compare scenario CRC's on startup.
	//------------------------------------------------------------------------
	memset (&packet, 0, sizeof(EventClass));
	packet.Type = EventClass::FRAMESYNC;
	if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
		packet.Frame = ((Frame + Session.MaxAhead + (Session.FrameSendRate - 1)) /
			 Session.FrameSendRate) * Session.FrameSendRate;
	}
	else {
		packet.Frame = Frame + Session.MaxAhead;
	}
	packet.ID = PlayerPtr->HeapID;
	packet.Data.FrameInfo.CRC = ScenarioCRC;
	packet.Data.FrameInfo.CommandCount = cmd_count;
	packet.Data.FrameInfo.Delay = Session.MaxAhead;

	//------------------------------------------------------------------------
	// Send the event.  For modem, this just sends to the other player;
	// for network, it sends to everyone we're connected to.
	//------------------------------------------------------------------------

	net->Send_Private_Message (&packet, (offsetof(EventClass, Data) +
		size_of(EventClass, Data.FrameInfo)), 0 );
	SentFrameSyncCount++;
	return;

}	// end of Send_FrameSync


static long long Drop_Clock_Ms(void)
{
	return(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// A player heard from within half the reconnect timeout is reachable from this machine.
static long long Drop_Alive_Window_Ms(void)
{
	return(std::max<long long>(1000, (long long)Session.ReconnectTimeout * 1000 / TIMER_SECOND / 2));
}

static bool Drop_Is_Live(void)
{
	return((Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) && PlayerPtr != NULL && Frame > 0 && !Session.LoadGame);
}

// The houses of every machine in the match: this one and each connection.
static std::uint32_t Drop_Roster(ConnManClass *net)
{
	std::uint32_t mask = DropCut::Bit(PlayerPtr->HeapID);
	for (int i = 0; i < net->Num_Connections(); i++) {
		mask |= DropCut::Bit(net->Connection_ID(i));
	}
	return(mask);
}


// The houses of the other players whose seats carry at least this mark.
static std::uint32_t Drop_Absent(SeatAbsenceType least)
{
	std::uint32_t mask = 0;
	for (int i = 1; i < Session.Players.Count(); i++) {
		if (Session.Players[i] != NULL && Session.Players[i]->Player.Absence >= least) {
			mask |= DropCut::Bit(Session.Players[i]->Player.ID);
		}
	}
	return(mask);
}


// How many of a player's commands this machine holds.
static unsigned int Drop_Held(ConnManClass *net, FrameSyncStruct *their, int house)
{
	if (house == PlayerPtr->HeapID) {
		return(DropOwnCount);
	}
	int const index = net->Connection_Index(house);
	if (index >= 0 && index < net->Num_Connections()) {
		return(their[index].recv);
	}
	DropCut::Cut const * cut = DropMember.Find_Cut(house);
	return(cut != NULL ? cut->Held : 0);
}


// The frame a command runs at: its own, or the end of the changeover period Execute_DoList moves it to.
static int Drop_Run_Frame(EventClass const & order)
{
#if (TIMING_FIX)
	if (order.Type != EventClass::FRAMEINFO && order.Frame > NewMaxAheadFrame1 && order.Frame < NewMaxAheadFrame2) {
		return(NewMaxAheadFrame2);
	}
#endif
	return(order.Frame);
}


// The later of the frame this machine is at and the frame of the player's last held command.
static unsigned int Drop_Frame_Held(int house)
{
	int frame = Frame;
	for (EventClass const & event : DoList) {
		if (event.ID == house && event.Type != EventClass::FRAMEINFO && !event.IsExecuted) {
			frame = std::max(frame, Drop_Run_Frame(event));
		}
	}
	return(static_cast<unsigned int>(frame));
}


// The latest frame a player's command can be dated for: a player is at most one input delay ahead of this machine and
// dates the commands one more ahead.
static int Drop_Latest_Date(void)
{
	return(Frame + 2 * static_cast<int>(MAXIMUM_REPORTED_FRAME_LEAD) + static_cast<int>(Session.FrameSendRate));
}


// Whether a player's missing commands or frames keep this machine where it is.
static bool Drop_Holds_Up(FrameSyncStruct const *their, int index)
{
	return(their[index].recv < their[index].sent || Frame >= their[index].frame + static_cast<int>(Session.MaxAhead));
}


// The connection the time limit is charged to next: one that keeps this machine from moving on, or -1. A player the master has been
// asked about already is not charged again.
static int Drop_Blocker(ConnManClass *net, FrameSyncStruct const *their)
{
	long long const now = Drop_Clock_Ms();
	std::vector<DropCut::Wait> waits;
	for (int i = 0; i < net->Num_Connections(); i++) {
		int const house = net->Connection_ID(i);
		if (Drop_Holds_Up(their, i) && DropMember.Find_Hold(house) == NULL) {
			waits.push_back({i, !DropMember.Is_Alive(house, now, Drop_Alive_Window_Ms()), their[i].recv < their[i].sent, their[i].frame});
		}
	}
	return(DropCut::Choose_Blocker(waits));
}


// The connection the waiting screen names, or -1: the player the master has been asked about, or else the one charged next.
static int Drop_Shown_Blocker(ConnManClass *net, FrameSyncStruct const *their)
{
	std::span<DropCut::Member::Hold const> const holds = DropMember.All_Holds();
	return(holds.empty() ? Drop_Blocker(net, their) : net->Connection_Index(holds.front().Suspect));
}


static void Drop_Fill(EventClass & packet, unsigned char type, int house, unsigned char flags, unsigned int frame, unsigned int count)
{
	memset(&packet, 0, sizeof(EventClass));
	packet.Type = type;
	if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
		packet.Frame = ((Frame + Session.MaxAhead + (Session.FrameSendRate - 1)) /
			 Session.FrameSendRate) * Session.FrameSendRate;
	} else {
		packet.Frame = Frame + Session.MaxAhead;
	}
	packet.ID = PlayerPtr->HeapID;
	packet.Data.DropCutoff.CutFrame = frame;
	packet.Data.DropCutoff.Count = static_cast<unsigned short>(count);
	packet.Data.DropCutoff.Delay = static_cast<unsigned char>(Session.MaxAhead);
	packet.Data.DropCutoff.House = DropCut::Pack_House(house, flags);
}

// Sends one drop packet to one machine, or to all. What is sent again and again until it is answered needs no `ack`.
static void Drop_Send(ConnManClass *net, unsigned char type, int house, unsigned char flags, unsigned int frame, unsigned int count, int ack, int conn_id)
{
	EventClass packet;
	Drop_Fill(packet, type, house, flags, frame, count);
	net->Send_Private_Message(&packet, (offsetof(EventClass, Data) + size_of(EventClass, Data.DropCutoff)), ack, conn_id);
}


// The frame for which the player's own EXIT waits in the DoList, or -1.
static int Drop_Exit_Date(int house)
{
	for (EventClass const & event : DoList) {
		if (event.Type == EventClass::EXIT && event.ID == house && !event.IsExecuted) {
			return(Drop_Run_Frame(event));
		}
	}
	return(-1);
}


// True when the player's own EXIT is waiting in the DoList. It removes the player at one frame on every
// machine, so a sign-off that follows it needs no agreement, and holding frames would keep it from running.
static bool Drop_Exit_Pending(int house)
{
	return(Drop_Exit_Date(house) >= 0);
}


// The houses of the players who have left, or whose own exit waits here. Nobody waits for what they say or stand at.
static std::uint32_t Drop_Leaving(void)
{
	std::uint32_t mask = Drop_Absent(SEAT_LEFT);
	for (EventClass const & event : DoList) {
		if (event.Type == EventClass::EXIT && !event.IsExecuted) {
			mask |= DropCut::Bit(event.ID);
		}
	}
	return(mask);
}


// The players who have not been heard for a moment: those silent for the whole time limit, who are `lost`, or the others, who may
// come back.
static std::uint32_t Drop_Silent(ConnManClass *net, bool lost)
{
	long long const now = Drop_Clock_Ms();
	std::uint32_t mask = 0;
	for (int i = 0; i < net->Num_Connections(); i++) {
		int const house = net->Connection_ID(i);
		if (!DropMember.Is_Alive(house, now, DropCut::HEARD_MS) && DropMember.Is_Alive(house, now, 2 * Drop_Alive_Window_Ms()) != lost) {
			mask |= DropCut::Bit(house);
		}
	}
	return(mask);
}


// Sends a machine the commands `first` to `last` of a player, as many in a packet as run at one frame, and only so many packets
// at a time. The machine asks again until it has them, so they need no ack.
static void Drop_Send_Relays(ConnManClass *net, int house, unsigned int first, unsigned int last, int conn_id)
{
	if (Session.CommProtocol == COMM_PROTOCOL_SINGLE_NO_COMP) {
		return;
	}
	std::array<std::byte, MAX_IPX_PACKET_SIZE> buffer;
	size_t const head_length = offsetof(EventClass, Data) + size_of(EventClass, Data.DropCutoff);
	unsigned int ordinal = first;
	for (int packet = 0; packet < DropCut::RELAY_PACKETS && ordinal <= last; packet++) {
		EventClass const * logged = DropLog.Get(house, ordinal);
		if (logged == NULL) {
			return;
		}
		int const frame = logged->Frame;
		EventClass head;
		Drop_Fill(head, EventClass::DROP_RELAY, house, 0, static_cast<unsigned int>(frame), ordinal);
		memcpy(buffer.data(), &head, head_length);
		size_t length = head_length;
		while (logged != NULL && logged->Frame == frame && ordinal <= last) {
			size_t const body = NetPacket::Encode_Relay_Body(*logged, std::span(buffer).subspan(length));
			if (body == 0) {
				break;
			}
			length += body;
			ordinal++;
			logged = DropLog.Get(house, ordinal);
		}
		if (length == head_length) {
			return;
		}
		net->Send_Private_Message(buffer.data(), static_cast<int>(length), 0, conn_id);
		net->Service();
	}
}


// Somebody who has left, or whose exit is waiting here, does not count as heard.
static void Drop_Send_Report(ConnManClass *net, FrameSyncStruct *their, int suspect, int ack, int conn_id)
{
	bool const leaves = (Drop_Leaving() & DropCut::Bit(suspect)) != 0;
	unsigned char const flags = !leaves && DropMember.Is_Alive(suspect, Drop_Clock_Ms(), Drop_Alive_Window_Ms())
		? DropCut::FLAG_HEARD : static_cast<unsigned char>(0);
	Drop_Send(net, EventClass::DROP_REPORT, suspect, flags, Drop_Frame_Held(suspect), Drop_Held(net, their, suspect), ack, conn_id);
}

static void Drop_Query_All(ConnManClass *net, int suspect, int ack)
{
	for (int i = 0; i < net->Num_Connections(); i++) {
		int const id = net->Connection_ID(i);
		if (id != suspect) {
			Drop_Send(net, EventClass::DROP_QUERY, suspect, 0, 0, 0, ack, id);
		}
	}
}


// Whether this machine leads for good. One that has taken over and not settled yet who leads speaks for nobody else.
static bool Drop_Leads(ConnManClass *net)
{
	return(Session.Master_Player_ID() == PlayerPtr->HeapID && DropMember.Former_Master(Drop_Roster(net)) < 0);
}


/// <summary>
/// Tells whose timing orders count: the host the match began with, and once that house's exit or removal has run,
/// the lowest house of a player still in the match. Only orders change the answer, so it is the same on every
/// machine at every frame, whatever each of them knows about its lines.
/// </summary>
/// <returns>The house, or -1 when nobody is left.</returns>
int Drop_Timing_Master(void)
{
	return((DropSeats & DropCut::Bit(DropHost)) != 0 ? DropHost : DropCut::Elect_Master(DropSeats, 0));
}


// The longest input delay a machine that goes on from frame `until` can run with: the present one, or one that a waiting timing
// order sets before that delay has run out.
static int Drop_Longest_Ahead(int until)
{
	int const authority = Drop_Timing_Master();
	bool const goes = Drop_Exit_Pending(authority) || DropMember.Find_Cut(authority) != NULL;
	int ahead = static_cast<int>(Session.MaxAhead);
	for (EventClass const & event : DoList) {
		if (event.Type == EventClass::TIMING && !event.IsExecuted && (goes || event.ID == authority) && Drop_Run_Frame(event) <= until + ahead) {
			ahead = std::max(ahead, static_cast<int>(event.Data.Timing.MaxAhead));
		}
	}
	return(std::min(ahead, static_cast<int>(MAXIMUM_REPORTED_FRAME_LEAD)));
}


// The furthest frame a machine can stand at on the packets of a player, whether that machine answers or not.
static int Drop_Reach(FrameSyncStruct const & their)
{
	int const base = std::min(their.frame, Frame + Drop_Longest_Ahead(Frame));
	return(base + Drop_Longest_Ahead(base));
}


// The furthest frame this machine, or another one that stays and is not in `except`, is known to stand at.
static int Drop_Furthest(ConnManClass *net, FrameSyncStruct const *their, std::uint32_t except)
{
	int furthest = Frame;
	except |= Drop_Leaving();
	for (int i = 0; i < net->Num_Connections(); i++) {
		if ((except & DropCut::Bit(net->Connection_ID(i))) == 0) {
			// Everybody waits at a multiple of the send rate, and a packet names that frame or one shortly after it.
			furthest = std::max(furthest, their[i].frame - their[i].frame % static_cast<int>(Session.FrameSendRate));
		}
	}
	return(std::min(furthest, Frame + Drop_Longest_Ahead(Frame)));
}


// Adopts a house as the match master on this machine.
void Drop_Adopt_Master(int house)
{
	DropHearsay.Rejoin(house);
	for (int i = 0; i < Session.Players.Count(); i++) {
		if (Session.Players[i] != NULL && Session.Players[i]->Player.ID == house) {
			Session.Adopt_Master(house, Session.Players[i]->Name);
			DesyncDialog.Notify_Master_Changed();
			return;
		}
	}
	Session.MasterPlayerID = house;
}


/// <summary>
/// Takes a player's announcement that he hosts the match. Where the launch file has named the host, only that player's
/// counts. Otherwise the first one does that comes during the first 256 frames after the match began or was resumed. A
/// timing order that runs in that time counts only where its giver is known as the host already.
/// </summary>
/// <returns>True when that player is the host here.</returns>
bool Drop_Host_Announced(NodeNameType const & seat)
{
	if (Session.MasterPlayerName[0] != '\0') {
		return(stricmp(seat.Name, Session.MasterPlayerName) == 0);
	}
	if (Session.Type != GAME_INTERNET || (Drop_Is_Live() && Frame >= DropBegan + 256)) {
		return(false);
	}
	DropHost = seat.Player.ID;
	Session.Adopt_Master(seat.Player.ID, seat.Name);
	DesyncDialog.Notify_Master_Changed();
	return(true);
}


static void Drop_Leave(char const * why)
{
	if (!DropSelfExit) {
		DebugString("Drop agreement: %s, leaving the match on frame %d\n", why, Frame);
		DropSelfExit = true;
	}
}


// Says why the match ends here. A player who is quitting, or whom all the others voted out, knows already.
static void Drop_Tell_Player(void)
{
	int const me = PlayerPtr->HeapID;
	bool const voted_out = me >= 0 && me < MAX_PLAYERS && Session.KickVoteCount[me] > 0
		&& Session.KickVoteCount[me] >= Session.Players.Count() - 1;
	if (Drop_Exit_Pending(me) || voted_out) {
		return;
	}
	Session.Suspended++;
	WWMessageBox().Process("Connection to the other players lost.", TXT_OK);
	Session.Suspended--;
}


// Starts the master's collection for a suspect: this machine holds, asks everybody, and adds its own report. A master
// whose own exit is under way decides nothing any more, since other machines may have run that exit already.
static void Drop_Open_Slot(ConnManClass *net, FrameSyncStruct *their, int suspect, bool stalled)
{
	long long const now = Drop_Clock_Ms();
	bool const has_left = (Drop_Absent(SEAT_LEFT) & DropCut::Bit(suspect)) != 0;
	if (Drop_Exit_Pending(PlayerPtr->HeapID) || DropGathering.Is_Open(suspect) || !DropArbiter.Open(suspect, stalled, now, has_left)) {
		return;
	}
	// What was announced about this player before no longer counts.
	std::erase_if(DropAnnouncements, [suspect](DropAnnouncement const & note) { return(note.House == suspect); });
	DropMember.Open_Hold(suspect, now, static_cast<unsigned int>(Frame));
	Drop_Query_All(net, suspect, 1);
	DropArbiter.Note(suspect, PlayerPtr->HeapID, DropMember.Is_Alive(suspect, now, Drop_Alive_Window_Ms()),
		Frame, Drop_Held(net, their, suspect));
	DebugString("Drop agreement: collecting reports on house %d%s, frame %d\n", suspect, stalled ? " (stalled)" : "", Frame);
}

// A machine's own reason to ask about a player: a stalled connection or a lost seat. Nothing is removed
// here; the machine holds its frames and the master decides.
static void Drop_Request(ConnManClass *net, FrameSyncStruct *their, int index, bool stalled)
{
	if (!Drop_Is_Live() || index < 0 || index >= net->Num_Connections()) {
		return;
	}
	int const suspect = net->Connection_ID(index);
	if (suspect < 0 || suspect > DropCut::MAX_HOUSE || DropMember.Find_Hold(suspect) != NULL || DropMember.Find_Cut(suspect) != NULL) {
		return;
	}

	std::uint32_t const roster = Drop_Roster(net);
	int master = Session.Master_Player_ID();
	bool const alone_with_suspect = (roster & ~DropCut::Bit(PlayerPtr->HeapID) & ~DropCut::Bit(suspect)) == 0;
	if (master != PlayerPtr->HeapID && alone_with_suspect) {
		// Nobody else can be asked, so this machine settles it itself.
		if (master == suspect) {
			DropMember.Exclude_Master(suspect);
		}
		Drop_Adopt_Master(PlayerPtr->HeapID);
		master = PlayerPtr->HeapID;
	}

	if (master == PlayerPtr->HeapID) {
		if (Drop_Exit_Pending(PlayerPtr->HeapID)) {
			Drop_Leave("the own exit is held up");
			return;
		}
		Drop_Open_Slot(net, their, suspect, stalled);
		return;
	}
	DebugString("Drop agreement: house %d is not answering, frame %d, master is house %d\n", suspect, Frame, master);
	DropMember.Open_Hold(suspect, Drop_Clock_Ms(), static_cast<unsigned int>(Frame));
	if (master != suspect && net->Connection_Index(master) >= 0) {
		Drop_Send_Report(net, their, suspect, 1, master);
	}
}


// Takes a player's next command: queues it, counts it and keeps it under its number. The machine that leads refuses one whose
// frame has passed, which cannot come from a player who is in step with it, and one more than a match can have waiting, and sends
// that player away.
static bool Drop_Take_Order(ConnManClass *net, FrameSyncStruct *their, int index, EventClass const & order)
{
	int const house = net->Connection_ID(index);
	NodeNameType * const seat = Current_Player_From_ID(house);
	bool const leads = Drop_Is_Live() && seat != NULL && Drop_Leads(net);
	int const keep_from = Frame - 3 * static_cast<int>(Session.MaxAhead);
	DropLog.Trim(house, keep_from);
	bool const full = DropLog.Kept(house) >= (leads ? DropCut::KEEP_LIMIT : 2 * DropCut::KEEP_LIMIT);
	if (leads && (full || Drop_Run_Frame(order) < Frame)) {
		if (seat->Player.Absence != SEAT_LEFT) {
			DebugString("%s order of house %d is for frame %d, and this is frame %d%s\n", EventClass::EventNames[order.Type], house, order.Frame, Frame,
				full ? "; too many wait" : "");
			Drop_Note_Absent(*seat, SEAT_LEFT);
		}
		return(false);
	}
	if (full) {
		return(false);
	}
	EventClass queued = order;
	queued.ID = house;
	queued.IsExecuted = false;
	DoList.push_back(queued);
	their[index].recv++;
	their[index].sent = std::max(their[index].sent, their[index].recv);
	DropLog.Add(house, their[index].recv, queued, keep_from);
	return(true);
}


// Takes the kept commands that follow the player's last one here: the player's own, and the master's when it was asked for them.
static void Drop_Take_Kept(ConnManClass *net, FrameSyncStruct *their, int index)
{
	int const house = net->Connection_ID(index);
	long long const now = Drop_Clock_Ms();
	std::uint32_t const givers = DropCut::Bit(house) | (DropIntake.Is_Open(house, now) ? DropCut::Bit(Session.Master_Player_ID()) : 0u);
	while (EventClass const * copy = DropGathering.From(house, their[index].recv + 1, givers)) {
		if (!Drop_Take_Order(net, their, index, *copy)) {
			return;
		}
		DropGathering.Taken(house, their[index].recv, now);
	}
}


// Whether one machine's word is enough for a command of a player who goes: it concerns nobody but that player. What a
// house sells, takes apart or blows up counts too when all of it is destroyed at the removal. Where allies share their
// credits, a command that brings or costs some at once concerns them as well.
static bool Drop_One_Copy_Is_Enough(EventClass const & order)
{
	bool const house_falls = (Session.Type == GAME_INTERNET && WestwoodOnline_Tournament) || !Session.Options.AITakeover;
	bool const shared = TeamFunds::Is_Shared();
	switch (order.Type) {
		case EventClass::SELL:
		case EventClass::SELLCELL:
		case EventClass::UPGRADE_SELL:
			return(house_falls && !shared);

		case EventClass::DESTRUCT:
			return(house_falls);

		case EventClass::WALL_PLAN:
		case EventClass::PAVE_PLAN:
		case EventClass::DROP_MANIFEST:
			return(!shared);

		case EventClass::MEGAMISSION:
			return((house_falls && !shared) || order.Data.MegaMission.Mission != MISSION_DECONSTRUCTION);

		case EventClass::MEGAMISSION_F:
			return((house_falls && !shared) || order.Data.MegaMission_F.Mission != MISSION_DECONSTRUCTION);

		default:
			return(NetPacket::Is_Own_Affair(order.Type));
	}
}


static bool Drop_Same_Order(EventClass const & first, EventClass const & second)
{
	return(first.Type == second.Type && first.ID == second.ID && Drop_Run_Frame(first) == Drop_Run_Frame(second)
		&& memcmp(&first.Data, &second.Data, sizeof(first.Data)) == 0);
}


// Leaves out a player's last `excess` commands, which an agreed cut-off does not keep. One that has run here already is only
// counted: the checksum tells whether it mattered.
static void Drop_Discard(int house, unsigned int excess, unsigned int agreed)
{
	std::vector<unsigned char> candidate(DoList.size(), 0);
	for (size_t j = 0; j < DoList.size(); j++) {
		candidate[j] = DoList[j].ID == house && DoList[j].Type != EventClass::FRAMEINFO && DoList[j].Type != EventClass::REMOVEPLAYER;
	}
	DropCut::Tail const tail = DropCut::Select_Tail(candidate, excess);
	unsigned int ran = tail.Shortfall;
	for (size_t index : tail.Indices) {
		if (DoList[index].IsExecuted) {
			ran++;
		}
		DoList[index].IsExecuted = true;
	}
	DebugString("Drop agreement: house %d keeps %u commands, %u discarded, %u already run\n", house, agreed, excess - ran, ran);
}

// Queues the player's removal once this machine holds every command the cut-off keeps, so the removal
// follows those commands in the DoList on every machine.
static void Drop_Queue_Removal(int victim, unsigned int cut_frame)
{
	EventClass removal;
	memset(&removal, 0, sizeof(removal));
	removal.Type = EventClass::REMOVEPLAYER;
	removal.ID = victim;
	removal.Frame = static_cast<int>(DropCut::Removal_Frame(cut_frame));
	removal.Data.General.Value = victim;
	DoList.push_back(removal);
}

// Moves an agreed removal whose frame was skipped onto this frame. The DoList runs only every FrameSendRate
// frames, and those frames are the same on every machine, so the removal still runs at one frame everywhere,
// is not refused as too late, and is recorded.
static void Drop_Align_Removals(void)
{
	for (EventClass & event : DoList) {
		if (event.Type == EventClass::REMOVEPLAYER && !event.IsExecuted && event.Frame <= Frame
			&& event.ID == event.Data.General.Value && DropMember.Find_Cut(event.ID) != NULL) {
			DebugString("Drop agreement: house %d is removed at frame %d\n", event.ID, Frame);
			event.Frame = Frame;
		}
	}
}


// A house whose player has gone gives no more commands: what still waits here of them does not run.
static void Drop_Close_House(int house)
{
	DropSeats &= ~DropCut::Bit(house);
	for (EventClass & event : DoList) {
		if (event.ID == house && event.Type != EventClass::FRAMEINFO) {
			event.IsExecuted = true;
		}
	}
}


/// <summary>
/// Takes a player's connection down and closes the gap in everything that is kept in the order of the connections.
/// Every removal of a connection from a running match goes through here.
/// </summary>
/// <param name="house">The player's house.</param>
void Remove_Connection(int house)
{
	int const index = Ipx.Connection_Index(house);
	int const last = std::min(Ipx.Num_Connections(), MAX_PLAYERS - 1) - 1;
	if (index >= 0 && index <= last) {
		for (int i = index; i < last; i++) {
			TheirFrameSync[i] = TheirFrameSync[i + 1];
			SyncBarFrameSync[i] = SyncBarFrameSync[i + 1];
			Session.PlayerLatency[i] = Session.PlayerLatency[i + 1];
		}
		std::rotate(Session.ConnectionStats + index, Session.ConnectionStats + index + 1, Session.ConnectionStats + last + 1);
	}

	Forget_Kick_Player(house);
	DropIntake.Forget(house);
	DropDesk.Forget(house);
	DropHearsay.Forget(house);
	DropNotices.Forget(house);
	Ipx.Delete_Connection(house);
}


// Takes what this machine lacks of an agreed cut-off as far as it counts by now, asks for the rest, and queues the removal once
// nothing is missing. What the player or the master sent counts by itself. Another machine's copy counts when a second one gives
// the same, and alone only while the master is silent or when nobody else is left. After a time the rest is left out here.
static void Drop_Fill_Cut(ConnManClass *net, int house)
{
	DropCut::Cut const * cut = DropMember.Find_Cut(house);
	if (cut == NULL) {
		return;
	}
	long long const now = Drop_Clock_Ms();
	int const master = Session.Master_Player_ID();
	bool const single = net->Num_Connections() < 2 || !DropMember.Is_Alive(master, now, DropCut::GATHER_LIMIT_MS);
	auto const enough = [net](EventClass const & copy) { return(net->Num_Connections() < 2 || Drop_One_Copy_Is_Enough(copy)); };
	while (!DropMember.Cut_Complete(*cut)) {
		unsigned int const next = cut->Held + 1;
		EventClass const * copy = DropGathering.From(house, next, DropCut::Bit(house) | DropCut::Bit(master));
		if (copy == NULL) {
			copy = DropGathering.Confirmed(house, next, single, enough, Drop_Same_Order);
		}
		if (copy == NULL) {
			break;
		}
		EventClass queued = *copy;
		queued.ID = house;
		queued.IsExecuted = false;
		DoList.push_back(queued);
		DropLog.Add(house, next, queued, Frame - 3 * static_cast<int>(Session.MaxAhead));
		DropMember.Note_Relayed(house, now);
		DropGathering.Taken(house, next, now);
	}
	if (!DropMember.Cut_Complete(*cut) && DropMember.Cut_Expired(*cut, now, 2 * Drop_Alive_Window_Ms())) {
		DebugString("Drop agreement: going on without commands %u to %u of house %d\n", cut->Held + 1, cut->Count, house);
		DropMember.Do_Without(house);
	}
	if (DropMember.Cut_Complete(*cut)) {
		DropGathering.Close(house);
		Drop_Queue_Removal(house, cut->CutFrame);
	} else if (DropGathering.Ask_Is_Due(house, now, Detour::ASK_AGAIN_MS)) {
		Drop_Send(net, EventClass::DROP_NEED, house, 0, 0, cut->Held, 0, ConnManClass::CONNECTION_NONE);
	}
}


// Removes the player from this machine at the agreed cut-off. The connection goes now so nobody waits on it;
// the player's house leaves the simulation at the agreed frame, through a REMOVEPLAYER every machine adds.
static void Drop_Apply_Decision(ConnManClass *net, FrameSyncStruct *their, int victim, unsigned int cut_frame, unsigned int count, bool pass_on)
{
	int const index = net->Connection_Index(victim);
	if (DropMember.Find_Cut(victim) != NULL || index < 0) {
		DropMember.Close_Hold(victim);
		return;
	}
	if (static_cast<unsigned int>(Frame) > DropCut::Removal_Frame(cut_frame)) {
		// The removal runs at once then, and the checksum tells whether it mattered.
		DebugString("Drop agreement: the cut-off frame %u of house %d is behind frame %d\n", cut_frame, victim, Frame);
	}

	unsigned int held = their[index].recv;
	std::uint8_t const flags = pass_on ? DropCut::FLAG_FORWARDED : std::uint8_t(0);
	if (pass_on) {
		// The master may not reach everybody, the one who goes least of all: pass the decision on while this machine still can.
		Drop_Send(net, EventClass::DROP_CUTOFF, victim, flags, cut_frame, count, 1, ConnManClass::CONNECTION_NONE);
	}
	// The line to the one who goes ends here and repeats nothing, so that one is told five times in all.
	for (int copy = 0; copy < 4; copy++) {
		Drop_Send(net, EventClass::DROP_CUTOFF, victim, flags, cut_frame, count, 0, victim);
	}
	net->Service();
	if (held > count) {
		Drop_Discard(victim, held - count, count);
		held = count;
	}
	// Who is still heard has not lost the line: a player who was voted out, is out of step or gave an order too late.
	bool const lost = (Drop_Absent(SEAT_LEFT) & DropCut::Bit(victim)) == 0
		&& !DropMember.Is_Alive(victim, Drop_Clock_Ms(), Drop_Alive_Window_Ms());
	DropMember.Begin_Cut(victim, cut_frame, count, held, Drop_Clock_Ms());
	DropMember.Close_Hold(victim);
	DebugString("Drop agreement: removing house %d, cut-off frame %u count %u (held %u), removal at the first frame run after %u\n",
		victim, cut_frame, count, held, cut_frame);

	if (DropMember.Former_Master(Drop_Roster(net)) == victim) {
		DropMember.Clear_Former_Masters();
	}
	Remove_Player_Now(net, index, lost);
	Drop_Fill_Cut(net, victim);
}

// A player stays. A former master that answers again gets its place back.
static void Drop_Reprieve(int house)
{
	if (DropMember.Find_Hold(house) != NULL) {
		DebugString("Drop agreement: house %d stays in the match\n", house);
	}
	DropMember.Close_Hold(house);
	DropHearsay.Take_Back(house);
	if ((DropMember.Excluded_Masters() & DropCut::Bit(house)) != 0 && Ipx.Connection_Index(house) >= 0) {
		DropMember.Restore_Master(house);
		DropMember.Restart_Holds(Drop_Clock_Ms());
		DropArbiter.Close();
		DropGathering.Stop();
		Drop_Adopt_Master(house);
		DebugString("Drop agreement: house %d answers again and leads\n", house);
	}
}

// Sends the master's decision to every machine, then applies it here.
static void Drop_Announce(ConnManClass *net, FrameSyncStruct *their, int house, bool goes, unsigned int cut_frame, unsigned int count)
{
	DropAnnouncements.push_back({house, !goes, cut_frame, count, Drop_Clock_Ms()});
	Drop_Send(net, EventClass::DROP_CUTOFF, house, goes ? static_cast<unsigned char>(0) : DropCut::FLAG_REPRIEVE, cut_frame, count, 1, ConnManClass::CONNECTION_NONE);
	net->Service();
	if (goes) {
		Drop_Apply_Decision(net, their, house, cut_frame, count, false);
	} else {
		Drop_Reprieve(house);
	}
}

// Every machine takes the master's decision as its own. A decision from anybody else is only noted: it counts for a
// machine that has lost its master, once others say the same (Drop_Follow_Others).
static void Drop_On_Decision(ConnManClass *net, FrameSyncStruct *their, int sender, int house, unsigned char flags, unsigned int frame, unsigned short count16)
{
	int const master = Session.Master_Player_ID();
	bool const reprieve = (flags & DropCut::FLAG_REPRIEVE) != 0;
	bool const forwarded = !reprieve && (flags & DropCut::FLAG_FORWARDED) != 0;
	if (house < 0 || house > DropCut::MAX_HOUSE || house == sender) {
		return;
	}
	if (sender == master) {
		DropMember.Master_Answered(master);
	}
	if (reprieve) {
		if (sender == master && house != PlayerPtr->HeapID) {
			Drop_Reprieve(house);
		}
		return;
	}
	if ((Drop_Absent(SEAT_LEFT) & DropCut::Bit(sender)) != 0) {
		return;
	}
	// The notice that the own exit has run elsewhere is only noted: the exit runs here too, a moment later.
	if (house == PlayerPtr->HeapID && sender == master && !forwarded) {
		Drop_Leave("this machine is removed");
		return;
	}
	if (frame > static_cast<unsigned int>(Drop_Latest_Date()) + MAXIMUM_REPORTED_FRAME_LEAD) {
		return;
	}
	if (sender != master || forwarded) {
		if (house != PlayerPtr->HeapID && net->Connection_Index(house) < 0) {
			return;
		}
		bool const is_new = DropHearsay.Note(house, sender, forwarded, frame, count16);
		unsigned int const held = Drop_Held(net, their, house);
		if (is_new && house != PlayerPtr->HeapID && DropCut::Widen_Near(held, count16) > held) {
			// Whoever tells it may be gone when the player's last commands are needed: they are fetched now and kept.
			DropGathering.Expect(house);
			Drop_Send(net, EventClass::DROP_NEED, house, 0, 0, held, 1, sender);
		}
		NodeNameType * const seat = Current_Player_From_ID(sender);
		if (!forwarded && Drop_Leads(net) && seat != NULL) {
			// The sender goes its own way from here on, so it no longer plays this match.
			DebugString("Drop agreement: house %d has decided about house %d itself\n", sender, house);
			Drop_Note_Absent(*seat, SEAT_LEFT);
		}
		return;
	}
	Drop_Apply_Decision(net, their, house, frame, DropCut::Widen_Near(Drop_Held(net, their, house), count16), true);
}


// A decision that comes while this machine still waits for the match to begin, or for a loaded one, is noted and carried out
// as soon as it runs. Nobody waits for a player the master has removed.
static void Drop_Note_Early(ConnManClass *net, int sender, int house, unsigned char flags, unsigned int frame, unsigned short count16)
{
	if ((flags & DropCut::FLAG_REPRIEVE) != 0 || house == sender || frame > static_cast<unsigned int>(Drop_Latest_Date()) + MAXIMUM_REPORTED_FRAME_LEAD
		|| (house != PlayerPtr->HeapID && net->Connection_Index(house) < 0)) {
		return;
	}
	DropHearsay.Note(house, sender, (flags & DropCut::FLAG_FORWARDED) != 0, frame, count16);
	NodeNameType * const seat = Current_Player_From_ID(house);
	if (sender == Session.Master_Player_ID() && house != PlayerPtr->HeapID && seat != NULL) {
		Drop_Note_Absent(*seat, SEAT_LOST);
	}
}


// The master takes a machine's report on a suspect. `frame` is the frame the reporter is at.
static void Drop_On_Report(ConnManClass *net, FrameSyncStruct *their, int reporter, int suspect, unsigned char flags, int frame, unsigned short count16)
{
	if (Session.Master_Player_ID() != PlayerPtr->HeapID || suspect < 0 || suspect > DropCut::MAX_HOUSE || suspect == PlayerPtr->HeapID) {
		return;
	}
	if (DropCut::Cut const * cut = DropMember.Find_Cut(suspect)) {
		// The reporter missed that this player went: tell it again, or its wait never ends.
		if (Drop_Leads(net)) {
			Drop_Send(net, EventClass::DROP_CUTOFF, suspect, DropCut::FLAG_FORWARDED, cut->CutFrame, cut->Count, 0, reporter);
		}
		return;
	}
	if (net->Connection_Index(suspect) < 0 || DropGathering.Is_Open(suspect)) {
		return;
	}

	// A count no machine can have reached is not used; the report still counts as an answer.
	unsigned int const held = Drop_Held(net, their, suspect);
	unsigned int const told = DropCut::Widen_Near(held, count16);
	unsigned int const claimed = told <= held + DropCut::LOG_CAPACITY ? told : 0;
	bool const heard = (flags & DropCut::FLAG_HEARD) != 0;

	if (!DropArbiter.Is_Open(suspect)) {
		long long const now = Drop_Clock_Ms();
		bool const has_left = (Drop_Absent(SEAT_LEFT) & DropCut::Bit(suspect)) != 0;
		if (!has_left && DropMember.Is_Alive(suspect, now, DropCut::HEARD_MS)) {
			// The master hears the player itself, so only the line between those two is broken.
			Drop_Send(net, EventClass::DROP_CUTOFF, suspect, DropCut::FLAG_REPRIEVE, 0, 0, 1, reporter);
			return;
		}
		// A report shortens nobody's time: a player has the whole reconnect timeout to be heard here again.
		if (!has_left && DropMember.Is_Alive(suspect, now, 2 * Drop_Alive_Window_Ms())) {
			return;
		}
		Drop_Open_Slot(net, their, suspect, false);
	}
	DropArbiter.Note(suspect, reporter, heard, frame, claimed);
}

// A machine is asked to report on a suspect, which it does for every other player it knows, or is told that one is out of step.
// It holds its frames only for the master.
static void Drop_On_Query(ConnManClass *net, FrameSyncStruct *their, int sender, int suspect, unsigned char flags)
{
	long long const now = Drop_Clock_Ms();
	if ((flags & DropCut::FLAG_MISMATCH) != 0) {
		DropNotices.Note(sender, suspect, now);
		return;
	}
	if (suspect < 0 || suspect > DropCut::MAX_HOUSE || suspect == PlayerPtr->HeapID) {
		return;
	}
	if (DropCut::Cut const * cut = DropMember.Find_Cut(suspect)) {
		// The player is gone here already. The one who asks may have missed at which frame.
		Drop_Send(net, EventClass::DROP_CUTOFF, suspect, DropCut::FLAG_FORWARDED, cut->CutFrame, cut->Count, 0, sender);
		Drop_Send_Report(net, their, suspect, 0, sender);
		return;
	}
	if (net->Connection_Index(suspect) < 0) {
		return;
	}
	int const master = Session.Master_Player_ID();
	bool from_master = sender == master;
	if (!from_master && suspect == master && !DropMember.Is_Alive(master, now, Drop_Alive_Window_Ms())
		&& sender == DropCut::Elect_Master(Drop_Roster(net), DropMember.Excluded_Masters() | DropCut::Bit(master))) {
		// The next master in line asks about a master that is silent here too: follow it.
		DropMember.Exclude_Master(master);
		Drop_Adopt_Master(sender);
		from_master = true;
		DebugString("Drop agreement: house %d takes over as master\n", sender);
	}
	if (from_master) {
		DropMember.Open_Hold(suspect, now, static_cast<unsigned int>(Frame));
	}
	Drop_Send_Report(net, their, suspect, 0, sender);
}

// A machine lacks some of a player's commands: send what is held. The master also begins to pass that player's packets on, when
// it has more of the player than the machine that asks. One that is only slowed down has to lack a whole input delay of frames.
static void Drop_On_Need(ConnManClass *net, FrameSyncStruct *their, int requester, int house, unsigned char flags, unsigned int frame, unsigned short count16)
{
	if (house < 0 || house > DropCut::MAX_HOUSE || house == requester) {
		return;
	}
	long long const now = Drop_Clock_Ms();
	DropCut::Cut const * cut = DropMember.Find_Cut(house);
	unsigned int const held = Drop_Held(net, their, house);
	unsigned int const limit = cut != NULL ? std::min(held, cut->Count) : held;
	unsigned int const asked = DropCut::Widen_Near(limit, count16);
	if (DropDesk.May_Answer(requester, house, now)) {
		if (cut != NULL && Drop_Leads(net)) {
			Drop_Send(net, EventClass::DROP_CUTOFF, house, DropCut::FLAG_FORWARDED, cut->CutFrame, cut->Count, 0, requester);
		}
		Drop_Send_Relays(net, house, asked + 1, limit, requester);
	}

	int const index = net->Connection_Index(house);
	if (Session.Master_Player_ID() != PlayerPtr->HeapID || index < 0 || index >= net->Num_Connections()) {
		return;
	}
	bool const stuck = (flags & DropCut::FLAG_STUCK) != 0;
	long long const ahead = stuck ? 0 : static_cast<long long>(Session.MaxAhead) - 1;
	bool const more = (stuck && limit > asked) || their[index].frame > static_cast<long long>(frame) + ahead;
	if (DropDesk.Ask(requester, house, more, now)) {
		DebugString("Passing the packets of house %d on to house %d, frame %d\n", house, requester, Frame);
	}
}

// Somebody's copies of a player's commands: those this machine has asked the master or the player for, those of a player who goes
// or is told to have gone, or those inside an agreed cut-off. They are kept under their numbers and taken in the player's order.
static void Drop_On_Relay(ConnManClass *net, FrameSyncStruct *their, int relayer, int house, unsigned short count16, std::span<NetPacket::DecodedEvent const> orders)
{
	if (house < 0 || house > DropCut::MAX_HOUSE || house == PlayerPtr->HeapID) {
		return;
	}
	DropCut::Cut const * cut = DropMember.Find_Cut(house);
	int const index = net->Connection_Index(house);
	bool const seated = cut == NULL && index >= 0 && index < net->Num_Connections();
	if (seated) {
		bool const asked = (relayer == Session.Master_Player_ID() || relayer == house) && DropIntake.Is_Open(house, Drop_Clock_Ms());
		if (!asked && !DropGathering.Is_Expected(house)) {
			return;
		}
	} else if (cut == NULL || DropMember.Cut_Complete(*cut)) {
		return;
	}

	unsigned int const held = seated ? their[index].recv : cut->Held;
	unsigned int ordinal = DropCut::Widen_Near(held + 1, count16);
	for (NetPacket::DecodedEvent const & order : orders) {
		if (order.Event.Frame <= Drop_Latest_Date() + static_cast<int>(MAXIMUM_REPORTED_FRAME_LEAD)) {
			DropGathering.Note(house, relayer, held, ordinal, order.Event);
		}
		ordinal++;
	}
	if (seated) {
		Drop_Take_Kept(net, their, index);
	} else {
		Drop_Fill_Cut(net, house);
	}
}

// The lowest seat nobody has given up on takes over from a master that stopped answering or left.
static void Drop_Elect(ConnManClass *net, FrameSyncStruct *their)
{
	int const old_master = Session.Master_Player_ID();
	std::uint32_t const roster = Drop_Roster(net);
	std::uint32_t const has_left = Drop_Absent(SEAT_LEFT);
	std::uint32_t const lost = Drop_Absent(SEAT_LOST) & ~has_left;
	DropMember.Exclude_Master(old_master);
	int next = DropCut::Elect_Master(roster, DropMember.Excluded_Masters() | has_left);
	while (next >= 0 && (lost & DropCut::Bit(next)) != 0) {
		DropMember.Exclude_Master(next);
		next = DropCut::Elect_Master(roster, DropMember.Excluded_Masters() | has_left);
	}
	DebugString("Drop agreement: master house %d did not answer or has left, house %d takes over\n", old_master, next);
	if (next < 0) {
		Drop_Leave("no master is left");
		return;
	}
	if (next == PlayerPtr->HeapID && Drop_Exit_Pending(next)) {
		Drop_Leave("the own exit is under way and the next master is needed");
		return;
	}
	Drop_Adopt_Master(next);
	DropMember.Restart_Holds(Drop_Clock_Ms());
	if (next != PlayerPtr->HeapID) {
		for (DropCut::Member::Hold const & hold : DropMember.All_Holds()) {
			if (hold.Suspect != next) {
				Drop_Send_Report(net, their, hold.Suspect, 1, next);
			}
		}
		return;
	}
	std::vector<int> suspects;
	for (DropCut::Member::Hold const & hold : DropMember.All_Holds()) {
		suspects.push_back(hold.Suspect);
	}
	for (int i = 0; i < net->Num_Connections(); i++) {
		if ((DropMember.Excluded_Masters() & DropCut::Bit(net->Connection_ID(i))) != 0) {
			suspects.push_back(net->Connection_ID(i));
		}
	}
	for (int suspect : suspects) {
		Drop_Open_Slot(net, their, suspect, false);
	}
}


/// <summary>
/// Notes that a seat's player is gone or lost. Nothing is removed here: the seat stays, through the loading screen
/// and an in-place load too, and the running match takes the player out at one frame on every machine.
/// </summary>
/// <param name="seat">The player's seat.</param>
/// <param name="how">What is known. A weaker word never replaces a stronger one.</param>
void Drop_Note_Absent(NodeNameType & seat, SeatAbsenceType how)
{
	if (seat.Player.Absence >= how) {
		return;
	}
	int const house = seat.Player.ID;
	DebugString("%s (house %d) %s\n", seat.Name, house, how == SEAT_LEFT ? "counts as gone" : "no longer answers");
	seat.Player.Absence = how;
	if (house >= 0 && house <= DropCut::MAX_HOUSE) {
		DropMarkedAt[house] = Drop_Clock_Ms();
	}

	// Somebody has to lead at once, on the out-of-sync screen as well. Once a load is agreed on, whoever asked for it stays the
	// host on every machine until the agreement takes him out of the loaded match.
	if (Drop_Is_Live() && !SaveManager.Multiplayer_Load_Is_Pending() && house != PlayerPtr->HeapID && house == Session.Master_Player_ID()) {
		if (how == SEAT_LOST) {
			DropMember.Open_Hold(house, Drop_Clock_Ms(), static_cast<unsigned int>(Frame));
		}
		Drop_Elect(&Ipx, TheirFrameSync);
	}
}


// Resends what has not been answered; called with every frame-sync retry. The first copies went out with an ack, these
// need none: a copy that is lost is followed by the next, and a broken line does not fill up with them.
static void Drop_Resend(ConnManClass *net, FrameSyncStruct *their)
{
	long long const now = Drop_Clock_Ms();
	int const master = Session.Master_Player_ID();
	if (master != PlayerPtr->HeapID && net->Connection_Index(master) >= 0) {
		for (DropCut::Member::Hold const & hold : DropMember.All_Holds()) {
			if (hold.Suspect != master) {
				Drop_Send_Report(net, their, hold.Suspect, 0, master);
			}
		}
	}
	for (int suspect : DropArbiter.Open_Suspects()) {
		Drop_Query_All(net, suspect, 0);
	}
	for (DropAnnouncement const & note : DropAnnouncements) {
		if (now - note.At < DropCut::SETTLE_LIMIT_MS) {
			Drop_Send(net, EventClass::DROP_CUTOFF, note.House, note.Reprieve ? DropCut::FLAG_REPRIEVE : static_cast<unsigned char>(0), note.CutFrame, note.Count, 0, ConnManClass::CONNECTION_NONE);
		}
	}
}

// How far the agreement has got, for the connection screen. False when no drop is being agreed.
bool Drop_Agreement_Progress(DropCut::Progress & progress)
{
	progress = DropCut::Progress();
	if (PlayerPtr == NULL || !DropMember.Any_Pending()) {
		return(false);
	}
	long long const now = Drop_Clock_Ms();
	progress.Active = true;
	for (DropCut::Member::Hold const & hold : DropMember.All_Holds()) {
		DropCut::Slot const * slot = DropArbiter.Peek(hold.Suspect);
		if (slot != NULL && !slot->Decided) {
			std::uint32_t const expected = Drop_Roster(&Ipx) & ~DropCut::Bit(hold.Suspect);
			progress.Needed = std::popcount(expected);
			progress.Answered = std::popcount(slot->Reported & expected);
			progress.TotalTicks = DropCut::Limit_Ticks(DropCut::COLLECT_LIMIT_MS, 0);
			progress.RemainingTicks = DropCut::Limit_Ticks(DropCut::COLLECT_LIMIT_MS, now - slot->AwayAt);
		} else {
			progress.Needed = 1;
			progress.TotalTicks = DropCut::Limit_Ticks(DropCut::HOLD_LIMIT_MS, 0);
			progress.RemainingTicks = DropCut::Limit_Ticks(DropCut::HOLD_LIMIT_MS, now - hold.Opened);
		}
		return(true);
	}
	for (DropCut::Cut const & cut : DropMember.All_Cuts()) {
		if (!DropMember.Cut_Complete(cut)) {
			progress.Needed = static_cast<int>(cut.Count);
			progress.Answered = static_cast<int>(cut.Held);
			progress.TotalTicks = DropCut::Limit_Ticks(DropCut::SETTLE_LIMIT_MS, 0);
			progress.RemainingTicks = DropCut::Limit_Ticks(DropCut::SETTLE_LIMIT_MS, now - cut.Moved);
			return(true);
		}
	}
	return(true);
}


// Whether the numbers somebody tells of a removal can still be met by everybody who has not told them: nobody is past the
// frame, and nobody has run a command they leave out. What two machines have told is met here even if it is late for others.
static bool Drop_Can_Meet(ConnManClass *net, FrameSyncStruct const *their, DropCut::Hearsay::Entry const & told, unsigned int held, unsigned int count)
{
	int const furthest = std::popcount(told.By) >= 2 ? Frame : Drop_Furthest(net, their, told.By | DropCut::Bit(told.House));
	if (count > held || static_cast<unsigned int>(furthest) > DropCut::Removal_Frame(told.CutFrame)
		|| told.CutFrame > static_cast<unsigned int>(Drop_Latest_Date())) {
		return(false);
	}
	unsigned int excess = held - count;
	for (size_t j = DoList.size(); excess > 0 && j-- > 0; ) {
		EventClass const & event = DoList[j];
		if (event.ID != told.House || event.Type == EventClass::FRAMEINFO || event.Type == EventClass::REMOVEPLAYER) {
			continue;
		}
		if (event.IsExecuted || Drop_Run_Frame(event) < furthest) {
			return(false);
		}
		excess--;
	}
	return(excess == 0);
}


// The master takes the commands it lacks of a player who goes, as long as every machine can still run them, then announces the
// cut-off with what it holds itself.
static void Drop_Gather(ConnManClass *net, FrameSyncStruct *their)
{
	long long const now = Drop_Clock_Ms();
	for (int house : DropGathering.Open_Houses()) {
		if (DropMember.Find_Cut(house) != NULL) {
			continue;		// Agreed already; Drop_Fill_Cut takes what this machine lacks of it.
		}
		int const index = net->Connection_Index(house);
		if (index < 0 || index >= net->Num_Connections()) {
			DropGathering.Close(house);
			continue;
		}
		int const latest = Frame + 2 * Drop_Longest_Ahead(Frame + static_cast<int>(Session.MaxAhead)) + static_cast<int>(Session.FrameSendRate);
		// Who has not reported may hold more than this machine knows.
		DropCut::Slot const * const slot = DropArbiter.Peek(house);
		std::uint32_t const unknown = slot != NULL ? ~slot->Reported : ~0u;
		std::uint32_t lacking = 0;
		for (;;) {
			unsigned int const next = their[index].recv + 1;
			bool const over = DropGathering.Is_Expired(house, now);
			lacking = over ? 0 : DropGathering.Lacking(house, next, Drop_Roster(net) & ~Drop_Leaving());
			EventClass const * copy = DropGathering.From(house, next, DropCut::Bit(house));
			if (copy == NULL) {
				copy = DropGathering.Confirmed(house, next, lacking == 0, Drop_One_Copy_Is_Enough, Drop_Same_Order);
			}
			if (copy == NULL) {
				break;
			}
			int const date = Drop_Run_Frame(*copy);
			if (date > latest || date < Drop_Furthest(net, their, DropGathering.Holders(house, next) | unknown)
				|| !Drop_Take_Order(net, their, index, *copy)) {
				lacking = 0;
				break;
			}
			DropGathering.Taken(house, their[index].recv, now);
		}
		if (lacking != 0) {
			if (DropGathering.Ask_Is_Due(house, now, Detour::ASK_AGAIN_MS)) {
				for (int i = 0; i < net->Num_Connections(); i++) {
					int const id = net->Connection_ID(i);
					if ((lacking & DropCut::Bit(id)) != 0) {
						Drop_Send(net, EventClass::DROP_NEED, house, 0, 0, their[index].recv, 0, id);
					}
				}
			}
			continue;
		}

		int const furthest = Frame + Drop_Longest_Ahead(Frame);
		int cut_frame = std::max(static_cast<int>(Drop_Frame_Held(house)), Drop_Reach(their[index]));
		if (slot != NULL) {
			cut_frame = std::max(cut_frame, std::min(slot->Frame, furthest));
		}
		for (int i = 0; i < net->Num_Connections(); i++) {
			if (i != index) {
				cut_frame = std::max(cut_frame, std::min(their[i].frame, furthest));
			}
		}
		cut_frame = std::min(cut_frame, Drop_Latest_Date());
		unsigned int count = their[index].recv;
		if (DropCut::Hearsay::Entry const * told = DropHearsay.Told(house)) {
			// Somebody has carried this removal out already: with the same numbers it runs at the same frame here.
			unsigned int const other = DropCut::Widen_Near(count, told->Count);
			if (Drop_Can_Meet(net, their, *told, count, other)) {
				cut_frame = static_cast<int>(told->CutFrame);
				count = other;
			}
		}
		DropGathering.Close(house);
		Drop_Announce(net, their, house, true, static_cast<unsigned int>(cut_frame), count);
	}
}


// Asks for the packets of players who keep this machine waiting: a member asks the master, the master the player.
static void Drop_Ask(ConnManClass *net, FrameSyncStruct *their)
{
	long long const now = Drop_Clock_Ms();
	int const master = Session.Master_Player_ID();
	for (int i = 0; i < net->Num_Connections(); i++) {
		DropIntake.Note_Blocked(net->Connection_ID(i), Drop_Holds_Up(their, i), now);
	}
	std::uint32_t const back = DropIntake.Service(now);
	if (back != 0) {
		// What was measured while a player's packets came through the master says nothing about the own line.
		net->Reset_Response_Time(true);
	}
	for (int i = 0; i < net->Num_Connections(); i++) {
		int const house = net->Connection_ID(i);
		if ((back & DropCut::Bit(house)) != 0) {
			DebugString("House %d is back on its own line, frame %d\n", house, Frame);
		}
		if (DropIntake.Is_Due(house, now)) {
			DropIntake.Note_Asked(house, now);
			// When a command has been missing all that time no frame counts as heard, so the master passes the player on even if it
			// holds no more itself.
			bool const stuck = DropIntake.Is_Supplied(house) || DropIntake.Is_Stuck(house, now);
			unsigned char const flags = stuck ? DropCut::FLAG_STUCK : static_cast<unsigned char>(0);
			int const heard = stuck && their[i].recv < their[i].sent ? 0 : std::max(their[i].frame, 0);
			Drop_Send(net, EventClass::DROP_NEED, house, flags, static_cast<unsigned int>(heard), their[i].recv, 0,
				master == PlayerPtr->HeapID ? house : master);
		}
	}
}


// Brings the marks on the seats up to date. One that was lost on the loading or the out-of-sync screen and answers after all
// stays. Where another machine leads, a player who is said to have left and still plays on after a while counts as present
// again. A lost master is passed over, and the others who are lost are put to the master.
static void Drop_Settle_Seats(ConnManClass *net, FrameSyncStruct *their)
{
	long long const now = Drop_Clock_Ms();
	int const master = Session.Master_Player_ID();
	for (int i = 1; i < Session.Players.Count(); i++) {
		NodeNameType & seat = *Session.Players[i];
		int const house = seat.Player.ID;
		if (house < 0 || house > DropCut::MAX_HOUSE) {
			continue;
		}
		if (seat.Player.Absence == SEAT_LOST && DropMember.Is_Alive(house, now, Drop_Alive_Window_Ms())) {
			seat.Player.Absence = SEAT_PRESENT;
		} else if (seat.Player.Absence == SEAT_LEFT && master != PlayerPtr->HeapID && master != house
			&& DropMember.Is_Alive(house, now, now - DropMarkedAt[house] - MARK_LAPSE_MS)) {
			DebugString("%s (house %d) still plays, frame %d\n", seat.Name, house, Frame);
			seat.Player.Absence = SEAT_PRESENT;
		}
	}
	std::uint32_t const lost = Drop_Absent(SEAT_LOST) & ~Drop_Absent(SEAT_LEFT);
	while (!DropSelfExit && (lost & DropCut::Bit(Session.Master_Player_ID())) != 0) {
		DropMember.Open_Hold(Session.Master_Player_ID(), now, static_cast<unsigned int>(Frame));
		Drop_Elect(net, their);
	}
	for (int i = 1; i < Session.Players.Count(); i++) {
		if (Session.Players[i]->Player.Absence == SEAT_LOST) {
			Session.Players[i]->Player.Absence = SEAT_PRESENT;
			Drop_Request(net, their, net->Connection_Index(Session.Players[i]->Player.ID), false);
		}
	}
}


// A machine that took over settles who leads before it decides anything else: the old master if it answers again,
// then the one next in line that has lost it too. False while that is open or the office went to another.
static bool Drop_Settle_Office(ConnManClass *net, FrameSyncStruct *their)
{
	std::uint32_t const roster = Drop_Roster(net);
	int const former = DropMember.Former_Master(roster);
	if (former < 0) {
		return(true);
	}
	long long const now = Drop_Clock_Ms();
	long long const window = Drop_Alive_Window_Ms();
	std::uint32_t const has_left = Drop_Absent(SEAT_LEFT);
	std::uint32_t const excluded = DropMember.Excluded_Masters() & roster;
	std::uint32_t const expected = roster & ~Drop_Leaving() & ~Drop_Silent(net, true);
	for (int house = 0; house <= DropCut::MAX_HOUSE; house++) {
		if ((excluded & DropCut::Bit(house)) == 0) {
			continue;
		}
		Drop_Open_Slot(net, their, house, false);
		if (DropArbiter.Is_Open(house) && !DropArbiter.Ready(house, expected, now, Drop_Silent(net, false))) {
			return(false);
		}
	}
	if (!DropArbiter.Is_Open(former) || (roster & ~DropCut::Bit(PlayerPtr->HeapID) & ~DropCut::Bit(former)) == 0) {
		return(true);		// Decided already and its commands are being collected, or nobody else to ask: the ordinary decision does it.
	}
	for (int house = 0; house <= DropCut::MAX_HOUSE; house++) {
		if ((excluded & ~has_left & DropCut::Bit(house)) != 0 && !DropMember.Is_Alive(house, now, window)
			&& DropArbiter.Is_Outvoted(house, roster)) {
			Drop_Leave("the others still hear a master this machine lost");
			return(false);
		}
	}
	int next = -1;
	if ((has_left & DropCut::Bit(former)) == 0 && DropMember.Is_Alive(former, now, window)) {
		next = former;
	}
	for (int house = 0; house <= DropCut::MAX_HOUSE && next < 0; house++) {
		if (house != former && (excluded & ~has_left & DropCut::Bit(house)) != 0 && DropMember.Is_Alive(house, now, window)
			&& DropArbiter.Is_Silent_For(former, house)) {
			next = house;
		}
	}
	if (next < 0) {
		return(true);
	}
	Drop_Announce(net, their, next, false, 0, 0);
	return(false);
}


// What others have told counts in two cases. A machine that has lost its master takes a decision once enough of those it still
// hears have told it. And what a machine told before it led here counts from the moment it leads.
static void Drop_Follow_Others(ConnManClass *net, FrameSyncStruct *their)
{
	if (DropHearsay.Is_Empty() || DropSelfExit) {
		return;
	}
	long long const now = Drop_Clock_Ms();
	long long const window = Drop_Alive_Window_Ms();
	int const me = PlayerPtr->HeapID;
	bool const leads = Session.Master_Player_ID() == me;
	bool lost = leads ? DropMember.Former_Master(Drop_Roster(net)) >= 0 : !DropMember.Is_Alive(Session.Master_Player_ID(), now, window);

	DropCut::Hearsay::View view;
	view.Self = me;
	view.Master = leads ? DropMember.Former_Master(Drop_Roster(net)) : Session.Master_Player_ID();
	view.Frame = static_cast<unsigned int>(Frame);
	view.Left = Drop_Absent(SEAT_LEFT);
	bool stuck = false;
	for (int i = 0; i < net->Num_Connections(); i++) {
		int const house = net->Connection_ID(i);
		stuck = stuck || DropIntake.Is_Stuck(house, now);
		if (DropMember.Is_Alive(house, now, window)) {
			view.Heard |= DropCut::Bit(house) & ~view.Left;
		} else if (!DropMember.Is_Alive(house, now, 2 * window)) {
			view.Silent |= DropCut::Bit(house);
		}
		// The notice of an exit that is waiting here, with nothing to hold it up, says nothing new: that player goes by the exit.
		// Once the machine that leads has run it, or when that player led, nobody decides about the player any more, so a wait for
		// the decision ends. Another machine's word is not enough: the one that leads counts on this machine standing where it has
		// reported.
		DropCut::Hearsay::Entry const * told = DropHearsay.Told(house);
		if (told != NULL && !Drop_Holds_Up(their, i) && Drop_Exit_Date(house) == static_cast<int>(told->CutFrame) + 1) {
			view.Passing |= DropCut::Bit(house);
			int const master = Session.Master_Player_ID();
			if (!leads && (house == master || (told->By & DropCut::Bit(master)) != 0)) {
				DropMember.Close_Hold(house);
			}
		}
	}
	stuck = stuck || DropMember.Any_Pending();
	// The own exit, too, runs here a moment after the others have run it. Whoever has run it sends nothing more, so a machine
	// that is held up then leaves without it.
	DropCut::Hearsay::Entry const * own = DropHearsay.Told(me);
	if (own != NULL && Drop_Exit_Date(me) == static_cast<int>(own->CutFrame) + 1) {
		if (stuck) {
			Drop_Leave("the own exit is held up");
			return;
		}
		view.Passing |= DropCut::Bit(me);
	}

	while (DropCut::Hearsay::Entry const * settled = lost ? DropHearsay.Settled(view) : DropHearsay.Told_By(Session.Master_Player_ID(), view.Passing)) {
		DropCut::Hearsay::Entry const entry = *settled;
		DropHearsay.Close(entry.House);
		if (entry.House == me) {
			Drop_Leave("this machine is removed, as the others tell it");
			return;
		}
		DebugString("Drop agreement: following the others about house %d\n", entry.House);
		Drop_Apply_Decision(net, their, entry.House, entry.CutFrame, DropCut::Widen_Near(Drop_Held(net, their, entry.House), entry.Count), true);
		if (entry.Decider >= 0 && net->Connection_Index(entry.Decider) >= 0 && Session.Master_Player_ID() != entry.Decider) {
			Drop_Adopt_Master(entry.Decider);
			DropMember.Clear_Former_Masters();
			DropArbiter.Close();
			DropGathering.Stop();
			DropMember.Restart_Holds(now);
			lost = false;
			DebugString("Drop agreement: house %d leads\n", entry.Decider);
		}
	}
}


// A player whose own exit waits here for the frame at which others have run it has left, and nobody repeats his last packets.
// Once he has held this machine up for a while, or anybody has while he leads, it goes on without him.
static void Drop_Settle_Exits(ConnManClass *net)
{
	long long const now = Drop_Clock_Ms();
	bool stuck = false;
	for (int i = 0; i < net->Num_Connections(); i++) {
		stuck = stuck || DropIntake.Is_Stuck(net->Connection_ID(i), now);
	}
	for (int i = 1; stuck && i < Session.Players.Count(); i++) {
		NodeNameType & seat = *Session.Players[i];
		int const house = seat.Player.ID;
		DropCut::Hearsay::Entry const * told = DropHearsay.Told(house);
		if (told != NULL && Drop_Exit_Date(house) == static_cast<int>(told->CutFrame) + 1
			&& (house == Session.Master_Player_ID() || DropIntake.Is_Stuck(house, now))) {
			Drop_Note_Absent(seat, SEAT_LEFT);
		}
	}
}


// Runs the agreement's decisions and time limits; called every pass of the wait loop.
static void Drop_Service(ConnManClass *net, FrameSyncStruct *their)
{
	if (!Drop_Is_Live()) {
		return;
	}
	long long const now = Drop_Clock_Ms();

	for (DropCut::Member::Hold const & hold : std::vector<DropCut::Member::Hold>(DropMember.All_Holds().begin(), DropMember.All_Holds().end())) {
		if (net->Connection_Index(hold.Suspect) < 0) {
			DropMember.Close_Hold(hold.Suspect);
		}
	}
	// Whoever put a player out alone, while the match goes on with that player, has left it, and so has whoever is out of step
	// with it. The machine that leads says so.
	if (Session.Master_Player_ID() == PlayerPtr->HeapID) {
		std::uint32_t const gone = DropHearsay.Left_Behind(static_cast<unsigned int>(Frame)) | DropOutOfStep;
		DropOutOfStep = 0;
		for (int i = 1; i < Session.Players.Count(); i++) {
			if ((gone & DropCut::Bit(Session.Players[i]->Player.ID)) != 0) {
				Drop_Note_Absent(*Session.Players[i], SEAT_LEFT);
			}
		}
	}
	Drop_Settle_Exits(net);
	while (!DropSelfExit && (Drop_Absent(SEAT_LEFT) & DropCut::Bit(Session.Master_Player_ID())) != 0) {
		Drop_Elect(net, their);
	}
	Drop_Settle_Seats(net, their);
	Drop_Ask(net, their);
	if (DropSelfExit) {
		return;
	}

	int const me = PlayerPtr->HeapID;
	if (Session.Master_Player_ID() == me) {
		if (Drop_Exit_Pending(me) && !DropMember.All_Holds().empty()) {
			Drop_Leave("the own exit is held up");
			return;
		}
		std::uint32_t const has_left = Drop_Absent(SEAT_LEFT);
		for (int i = 0; i < net->Num_Connections(); i++) {
			int const house = net->Connection_ID(i);
			if ((has_left & DropCut::Bit(house)) == 0) {
				continue;
			}
			if (Drop_Holds_Up(their, i)) {
				Drop_Request(net, their, i, false);
			} else if (!Drop_Exit_Pending(house)) {
				Drop_Open_Slot(net, their, house, false);
			}
			if (DropSelfExit) {
				return;
			}
		}
		// A wait this machine began before it became the master has nobody else to decide it.
		for (DropCut::Member::Hold const & hold : std::vector<DropCut::Member::Hold>(DropMember.All_Holds().begin(), DropMember.All_Holds().end())) {
			if (!DropArbiter.Is_Open(hold.Suspect) && DropMember.Hold_Expired(hold, now)) {
				Drop_Open_Slot(net, their, hold.Suspect, false);
			}
		}
		std::uint32_t const roster = Drop_Roster(net);
		bool const settled = Drop_Settle_Office(net, their);
		if (DropSelfExit || Session.Master_Player_ID() != me) {
			return;
		}
		int const former = DropMember.Former_Master(roster);
		std::uint32_t const lost = Drop_Silent(net, true);
		for (int suspect : DropArbiter.Open_Suspects()) {
			if (!settled || (former >= 0 && suspect != former)) {
				continue;
			}
			DropCut::Evidence const evidence = (has_left & DropCut::Bit(suspect)) != 0 ? DropCut::Evidence::LEFT
				: DropMember.Is_Alive(suspect, now, Drop_Alive_Window_Ms()) ? DropCut::Evidence::HEARD : DropCut::Evidence::SILENT;
			DropCut::Slot const slot = *DropArbiter.Peek(suspect);
			std::optional<DropCut::Verdict> const verdict = DropArbiter.Decide(suspect, roster & ~Drop_Leaving() & ~lost, evidence, now, Drop_Silent(net, false));
			if (!verdict) {
				continue;
			}
			if (verdict->Goes) {
				DropGathering.Open(suspect, slot.Count, now);
				// Whoever is lost at that moment and has not told what it holds cannot be sure to go on with the same match.
				for (int i = 1; i < Session.Players.Count(); i++) {
					if ((lost & ~slot.Reported & ~DropCut::Bit(suspect) & DropCut::Bit(Session.Players[i]->Player.ID)) != 0) {
						Drop_Note_Absent(*Session.Players[i], SEAT_LEFT);
					}
				}
			} else {
				Drop_Announce(net, their, suspect, false, 0, 0);
			}
		}
		Drop_Gather(net, their);
	} else {
		for (DropCut::Member::Hold const & hold : DropMember.All_Holds()) {
			if (!DropMember.Hold_Expired(hold, now)) {
				continue;
			}
			int const master = Session.Master_Player_ID();
			int const former = DropMember.Former_Master(Drop_Roster(net));
			if (former >= 0 && (Drop_Absent(SEAT_LEFT) & DropCut::Bit(former)) == 0 && DropMember.Is_Alive(former, now, Drop_Alive_Window_Ms())) {
				Drop_Reprieve(former);
			} else if (net->Connection_Index(master) >= 0 && DropMember.Is_Alive(master, now, Drop_Alive_Window_Ms())) {
				// The master never reports on itself, so a hold on a master that still answers would never close.
				DropMember.Close_Hold(master);
				DropMember.Restart_Holds(now);
			} else if (!DropMember.Is_Alive(master, now, 2 * Drop_Alive_Window_Ms())) {
				Drop_Elect(net, their);
			}
			break;
		}
	}

	for (DropCut::Cut const & cut : DropMember.All_Cuts()) {
		if (!DropMember.Cut_Complete(cut)) {
			Drop_Fill_Cut(net, cut.Victim);
		}
	}
	Drop_Follow_Others(net, their);
}


/// <summary>
/// A player's own EXIT runs, which it does at one frame on every machine. The connection goes, commands the player gave
/// after it no longer run, and the house is handed over here, so nobody has to send an order for it and an agreed
/// removal that still waits is not needed any more. The others are told, for whoever did not get the EXIT.
/// </summary>
/// <param name="at">The EXIT's place in the DoList.</param>
static void Drop_Player_Exit(ConnManClass *net, FrameSyncStruct *their, int house, size_t at)
{
	// Counts the commands from the EXIT on. A shorter input delay can date a later one before it, and then that has run everywhere.
	unsigned int late = 0;
	for (size_t k = at; k < DoList.size(); k++) {
		if (DoList[k].ID == house && DoList[k].Type != EventClass::FRAMEINFO && DoList[k].Type != EventClass::REMOVEPLAYER) {
			late = k > at && DoList[k].IsExecuted ? 0 : late + 1;
		}
	}
	Drop_Close_House(house);

	int const index = net != NULL ? net->Connection_Index(house) : -1;
	if (index >= 0 && index < net->Num_Connections()) {
		unsigned int const kept = their[index].recv - late;
		unsigned int const cut_frame = static_cast<unsigned int>(Frame) - 1;		// The removal runs one frame later, which is now.
		DropMember.Begin_Cut(house, cut_frame, kept, kept, Drop_Clock_Ms());
		DropMember.Close_Hold(house);
		DropGathering.Close(house);
		Drop_Send(net, EventClass::DROP_CUTOFF, house, DropCut::FLAG_FORWARDED, cut_frame, kept, 1, ConnManClass::CONNECTION_NONE);
		net->Service();
		Destroy_Connection(house, 0);
	}
	if (Session.Play) {
		Session.NumPlayers--;
	}

	EventClass removal(house, EventClass::REMOVEPLAYER, house);
	Sync_Record_Event(removal, SYNC_EVENT_EXECUTED);
	removal.Execute();
}


/// <summary>
/// Shows the out-of-sync screen and carries out what the master chose there. When the match goes on, also because nobody else came
/// and the screen closed by itself, the players this machine has named are gone for it, if it is the one that decides: the machine
/// that leads, or one that has named the master and so goes its own way. Any other one only keeps them in mind for the case that it
/// comes to lead.
/// </summary>
/// <returns>RC_NORMAL to play on, RC_LOAD_PENDING for the agreed load, RC_OUT_OF_SYNC when this player quits.</returns>
static RetcodeType Out_Of_Step_Screen(void)
{
	std::uint32_t named = DropNotices.Named_By(PlayerPtr->HeapID);
	for (int house = 0; house < MAX_PLAYERS; house++) {
		if ((named & DropCut::Bit(house)) != 0) {
			Sync_Mark_Out_Of_Sync(house);
		} else if (Sync_Is_Out_Of_Sync(house)) {
			named |= DropCut::Bit(house);
		}
	}
	DropNotices.Close();
	DropScreenShown = true;

	DesyncDialogClass::OutcomeType const outcome = DesyncDialog.Run();
	if (outcome == DesyncDialogClass::OutcomeType::Load) {
		return(RC_LOAD_PENDING);
	}
	if (outcome == DesyncDialogClass::OutcomeType::Quit) {
		Sign_Off_Match();
		return(RC_OUT_OF_SYNC);
	}
	// What the others told before the decision is read only now, so from here on only a difference this machine sees itself opens
	// the screen again.
	DropNotices.Stop_Following();

	// No private packet was read meanwhile, so everybody who is still here counts as just heard.
	int const master = Session.Master_Player_ID();
	bool const decides = master == PlayerPtr->HeapID || (named & DropCut::Bit(master)) != 0;
	if (!decides) {
		DropOutOfStep |= named;
	}
	for (int i = 1; i < Session.Players.Count(); i++) {
		NodeNameType & seat = *Session.Players[i];
		if (decides && (named & DropCut::Bit(seat.Player.ID)) != 0) {
			DropMember.Close_Hold(seat.Player.ID);		// The wait for that player begins anew, with this answer.
			Drop_Note_Absent(seat, SEAT_LEFT);
		} else if (seat.Player.Absence == SEAT_PRESENT) {
			DropMember.Note_Heard(seat.Player.ID, Drop_Clock_Ms());
		}
	}
	DropArbiter.Close();
	DropGathering.Stop();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	return(RC_NORMAL);
}


/// <summary>
/// Readies the network play for the match a save is about to put in the place of the running one. A player whose packets came
/// through the master counts as lost, since only the own line can start a match; the machines find out again who hears whom
/// before it runs. The timing goes back to what every match begins with.
/// </summary>
void Queue_Prepare_Load(void)
{
	for (int i = 1; i < Session.Players.Count(); i++) {
		if (DropIntake.Is_Supplied(Session.Players[i]->Player.ID)) {
			Drop_Note_Absent(*Session.Players[i], SEAT_LOST);
		}
	}
	Session.FrameSendRate = DEFAULT_FRAME_SEND_RATE;
	Session.MaxAhead = Session.FrameSendRate * 3;
	Session.DesiredFrameRate = 30;
	NewMaxAheadFrame1 = 0;
	NewMaxAheadFrame2 = 0;
}


/***************************************************************************
 * Process_Receive_Packet -- processes an incoming packet                  *
 *                                                                         *
 * This routine receives a packet from another system, adds it to our      *
 * execution queue (the DoList), and updates my arrays of their frame #,   *
 * their commands-sent, and their commands-received.                       *
 *                                                                         *
 * INPUT:                                                                  *
 *      net               ptr to connection manager                        *
 *      multi_packet_buf   buffer containing packet(s) to parse            *
 *      id                  id of sender                                   *
 *      their_frame         array containing frame #'s of other players    *
 *      their_sent         array containing command count of other players *
 *      their_recv         array containing # recv'd cmds from other players*
 *                                                                         *
 * OUTPUT:                                                                 *
 *      RC_NORMAL:               nothing unusual happened, although        *
 *                            their_sent or their_recv may have been       *
 *                              altered                                    *
 *      RC_SCENARIO_MISMATCH:   FRAMEINFO scenario CRC doesn't match;      *
 *                            only before the match, or a loaded one, runs *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static RetcodeType Process_Receive_Packet(ConnManClass *net,
	char *multi_packet_buf, int id, int packetlen, FrameSyncStruct *their, BasicTimerClass<SystemTimerClass> *timer)
{
	NetPacket::Encoding const encoding = Session.CommProtocol == COMM_PROTOCOL_SINGLE_NO_COMP
		? NetPacket::Encoding::UNCOMPRESSED : NetPacket::Encoding::COMPRESSED;
	std::span<std::byte const> const packet(
		reinterpret_cast<std::byte const *>(multi_packet_buf),
		packetlen > 0 ? static_cast<std::size_t>(packetlen) : 0);
	long long const now = Drop_Clock_Ms();
	bool const live = Drop_Is_Live();

	// The master passes a player's packets on, as they are, to a machine that has asked for them.
	int source = id;
	if (encoding == NetPacket::Encoding::COMPRESSED && live && id == Session.Master_Player_ID()) {
		int const named = NetPacket::Envelope_Sender(packet);
		if (named != PlayerPtr->HeapID && DropIntake.Is_Open(named, now)) {
			source = named;
		}
	}
	bool const passed = source != id;

	NetPacket::DecodeResult decoded = NetPacket::Decode_Event_Packet(packet, encoding, source);
	if (!decoded.Succeeded() || !decoded.HasEnvelope) {
		Record_Network_Packet_Drop(decoded.Succeeded()
			? NetPacket::DecodeError::INVALID_PREFIX : decoded.Failure.Code);
		return(RC_NORMAL);
	}

	// Every command of a packet can be handed to another machine, so all of them hold the same ones under the same numbers.
	for (std::size_t i = 1; i < decoded.Events.size(); i++) {
		if (!NetPacket::Is_Relayable(decoded.Events[i].Event.Type)) {
			Record_Network_Packet_Drop(NetPacket::DecodeError::INVALID_EVENT_TYPE);
			return(RC_NORMAL);
		}
	}

	// One that comes through the master may be as far ahead of the master as the master is of this machine.
	EventClass const & event = decoded.Envelope;
	std::optional<std::int64_t> const reported_frame = NetPacket::Compute_Reported_Frame(event.Frame, event.Data.FrameInfo.Delay,
		Frame, passed ? 2 * MAXIMUM_REPORTED_FRAME_LEAD : MAXIMUM_REPORTED_FRAME_LEAD);
	if (!reported_frame) {
		Record_Network_Packet_Drop(NetPacket::DecodeError::INVALID_FRAME_ARITHMETIC);
		return(RC_NORMAL);
	}
	int const frame = static_cast<int>(*reported_frame);

	//------------------------------------------------------------------------
	// Get the index of the player the packet speaks for
	//------------------------------------------------------------------------
	int const index = net->Connection_Index(source);
	if (index < 0 || index >= net->Num_Connections()) {
		Record_Network_Packet_Drop(NetPacket::DecodeError::INVALID_CONNECTION);
		return(RC_NORMAL);
	}

	// Machines compare the match identity before the match, or a loaded one, runs. One that names another is refused, and does not
	// count as heard. The word of a player who has left already ends nothing.
	if (event.Type == EventClass::FRAMESYNC && event.Data.FrameInfo.CRC != ScenarioCRC && !live) {
		NodeNameType const * const seat = Current_Player_From_ID(source);
		return(seat != NULL && seat->Player.Absence != SEAT_PRESENT ? RC_NORMAL : RC_SCENARIO_MISMATCH);
	}

	DropMember.Note_Heard(id, now);

	//------------------------------------------------------------------------
	// The drop agreement's packets carry no command count, and the frame in them does not count as progress: it is sent
	// while the sender's commands may still be on their way.
	//------------------------------------------------------------------------
	if (event.Type == EventClass::DROP_CUTOFF || event.Type == EventClass::DROP_REPORT || event.Type == EventClass::DROP_QUERY
		|| event.Type == EventClass::DROP_NEED || event.Type == EventClass::DROP_RELAY) {
		unsigned char const flags = static_cast<unsigned char>(event.Data.DropCutoff.House & ~DropCut::HOUSE_MASK);
		int const house = DropCut::House_Of(event.Data.DropCutoff.House);
		if (!live) {
			if (event.Type == EventClass::DROP_CUTOFF) {
				Drop_Note_Early(net, id, house, flags, event.Data.DropCutoff.CutFrame, event.Data.DropCutoff.Count);
			}
			return(RC_NORMAL);
		}
		switch (event.Type) {
			case EventClass::DROP_CUTOFF:
				Drop_On_Decision(net, their, id, house, flags, event.Data.DropCutoff.CutFrame, event.Data.DropCutoff.Count);
				break;
			case EventClass::DROP_REPORT:
				Drop_On_Report(net, their, id, house, flags, frame, event.Data.DropCutoff.Count);
				break;
			case EventClass::DROP_QUERY:
				Drop_On_Query(net, their, id, house, flags);
				break;
			case EventClass::DROP_NEED:
				Drop_On_Need(net, their, id, house, flags, event.Data.DropCutoff.CutFrame, event.Data.DropCutoff.Count);
				break;
			default:
				if (decoded.Events.size() > 1) {
					Drop_On_Relay(net, their, id, house, event.Data.DropCutoff.Count, std::span(decoded.Events).subspan(1));
				}
				break;
		}
		return(RC_NORMAL);
	}

	// A machine that has put somebody out by itself runs another match from there on. What the master passes on belongs to this one.
	if (!passed && source != Session.Master_Player_ID() && DropHearsay.Is_Apart(source)) {
		return(RC_NORMAL);
	}

	if (passed && DropIntake.Note_Passed(source, now)) {
		// From here on the copy that comes through the master says how far the player has got.
		their[index].frame = std::max(Frame - static_cast<int>(Session.MaxAhead), 0);
		their[index].sent = their[index].recv;
		DebugString("The packets of house %d come through house %d from frame %d on\n", source, id, Frame);
	}
	bool const counts = passed || !DropIntake.Is_Supplied(source);

	//------------------------------------------------------------------------
	//	Note the other player's frame # (at the time this packet was sent)
	//------------------------------------------------------------------------
	if (counts && their[index].frame < frame) {
		their[index].frame = frame;

		if (Session.Type != GAME_INTERNET) {
			Session.PlayerLatency[index] = 0;
		} else {
			unsigned int f = Ipx.Avg_Response_Time(index) / 2;
			f *= LastFramesPerSecond;
			Session.PlayerLatency[index] = (Frame - (f / TIMER_SECOND)) - frame;
		}
	}

	//------------------------------------------------------------------------
	// Extract the other player's CommandCount.  This count is the number of
	// commands sent before this packet, so it tells the place of the packet's
	// own commands in the player's order.
	//------------------------------------------------------------------------
	unsigned int const commands = decoded.Events.empty() ? 0 : static_cast<unsigned int>(decoded.Events.size() - 1);
	unsigned int const base = encoding == NetPacket::Encoding::COMPRESSED
		? DropCut::Widen_Near(their[index].recv, event.Data.FrameInfo.CommandCount) : their[index].recv;
	if (counts && base > their[index].sent + 500 && !BadCountWritten) {
		BadCountWritten = true;
		FILE *fp;
		fp = fopen("badcount.txt","wt");
		if (fp) {
			fprintf(fp,"Event Type:%s\n",EventClass::EventNames[event.Type]);
			fprintf(fp,"Frame:%d  ID:%d  IsExec:%d\n",
				event.Frame,
				event.ID,
				event.IsExecuted);
			if (event.Type != EventClass::FRAMEINFO) {
				fprintf(fp,"!!!!!!!!! bad bug, bad bug !!!!!!!!!\n");//fprintf(fp,"Wrong Event Type!\n");
			} else {
				fprintf(fp,"CRC:%x  CommandCount:%d  Delay:%d\n",
					event.Data.FrameInfo.CRC,
					event.Data.FrameInfo.CommandCount,
					event.Data.FrameInfo.Delay);
			}
			fclose(fp);
		}
	}
	if (counts) {
		their[index].sent = std::max(their[index].sent, base + commands);
	}

	//------------------------------------------------------------------------
	// If this packet was not a FRAMESYNC packet:
	// - Add the events in it to our DoList
	// - Increment our commands-received counter by the number of non-
	//   FRAMEINFO packets received
	// A command that comes twice, on the player's own line and through the
	// master, is taken once; commands behind a gap are kept until it closes.
	//------------------------------------------------------------------------
	if (event.Type != EventClass::FRAMESYNC) {
		Detour::Share const share = Detour::Split(their[index].recv, base, commands);
		// One checksum of a player for each frame is enough, and one for a frame that has passed is not compared.
		if (!decoded.Events.empty() && event.Frame >= Frame && std::none_of(DoList.begin(), DoList.end(), [&event](EventClass const & waiting) {
				return(waiting.Type == EventClass::FRAMEINFO && waiting.ID == event.ID && waiting.Frame == event.Frame); })) {
			DoList.push_back(decoded.Events[0].Event);
		}
		for (unsigned int i = share.Skip; i < share.Skip + share.Take; i++) {
			if (!Drop_Take_Order(net, their, index, decoded.Events[i + 1].Event)) {
				break;
			}
		}
		if (share.Gap) {
			for (unsigned int i = 1; i <= commands; i++) {
				DropGathering.Note(source, id, their[index].recv, base + i, decoded.Events[i].Event);
			}
		} else {
			Drop_Take_Kept(net, their, index);
		}
	}

	//------------------------------------------------------------------------
	// If the event was a FRAMESYNC packet, there will be no commands to add.
	// The ScenarioCRC value in it was checked above if it could still matter.
	//------------------------------------------------------------------------
	else {
		if (event.Data.FrameInfo.CRC != ScenarioCRC) {
			OtherIdentities++;
			if ((OtherIdentities & (OtherIdentities - 1)) == 0) {
				DebugString("Frame sync of house %d names another match identity, frame %d (%u so far)\n", source, Frame, OtherIdentities);
			}
		}
		their[index].timing = *timer;
	}

	if (!passed) {
		DropIntake.Note_Direct(source, their[index].recv >= base + commands, now);
		if (live && Session.Master_Player_ID() == PlayerPtr->HeapID) {
			std::uint32_t const askers = DropDesk.Askers(source, now);
			for (int i = 0; askers != 0 && i < net->Num_Connections(); i++) {
				if ((askers & DropCut::Bit(net->Connection_ID(i))) != 0) {
					net->Send_Private_Message(multi_packet_buf, packetlen, commands > 0 ? 1 : 0, net->Connection_ID(i));
				}
			}
		}
	}

	return(RC_NORMAL);

}	// end of Process_Receive_Packet


/***************************************************************************
 * Can_Advance -- determines if it's OK to advance to the next frame       *
 *                                                                         *
 * This routine uses the current values stored in their_frame[],           *
 * their_send[], and their_recv[] to see if it's OK to advance to the next *
 * game frame.  We must not advance if:                                    *
 * - If our frame # would be too far ahead of the slowest player (the      *
 *   lowest their_frame[] value).  "Too far" means                         *
 *   (Frame >= their_frame + MaxAhead).                                    *
 * - our current command count doesn't match the sent command count of one *
 *   other player (meaning that we've missed a command packet from that    *
 *   player, and thus the frame # we're receiving from him may be due to a *
 *   FRAMEINFO packet sent later than the command, so we shouldn't use     *
 *   this frame # to see if we should advance; we should wait until we     *
 *   have all the commands before we advance.                              *
 *                                                                         *
 * Of course, this routine assumes the values in their_frame[] etc are     *
 * kept current by the caller.                                             *
 *                                                                         *
 * INPUT:                                                                  *
 *      net            ptr to connection manager                           *
 *      max_ahead      max frames ahead                                    *
 *      their_frame      array of their frame #'s                          *
 *      their_sent      array of their sent command count                  *
 *      their_recv      array of their # received commands                 *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      1 = OK to advance; 0 = not OK                                      *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Can_Advance(ConnManClass *net, int max_ahead, FrameSyncStruct *their, int *frame_stall, int *count_stall)
{
	int their_oldest_frame;    // other players' oldest frame #
	int count_ok;               // true = my cmd count matches theirs
	int i;

	*frame_stall = -1;

	//------------------------------------------------------------------------
	// Special case for modem: if the other player has left, go ahead and
	// advance to the next frame; don't wait on him.
	//------------------------------------------------------------------------
	if (Session.NumPlayers == 1) {
		return(1);
	}

	// Nobody moves on while the survivors agree on a dropped player, or still lack some of the player's commands.
	if (DropMember.Any_Pending()) {
		*count_stall = -1;
		return(0);
	}

	//------------------------------------------------------------------------
	//	Find the oldest frame # in 'their_frame'
	//------------------------------------------------------------------------
	their_oldest_frame = Frame + 1000;
	for (i = 0; i < net->Num_Connections(); i++) {
		if (their[i].frame < their_oldest_frame) {
			their_oldest_frame = their[i].frame;
			*frame_stall = i;
		}
	}

	//------------------------------------------------------------------------
	// I can advance to the next frame IF:
	// 1) I'm less than a one-way propagation delay ahead of the other
	//    players' frame numbers, AND
	//	2) their_recv[i] >= their_sent[i] (ie I've received all the commands
	//    the other players have sent so far).
	//------------------------------------------------------------------------
	count_ok = 1;
	for (i = 0; i < net->Num_Connections(); i++) {
		if (their[i].recv < their[i].sent) {
			count_ok = 0;
			break;
		}
	}
	if (count_ok) {
		if (Frame < (their_oldest_frame + max_ahead)) {
			return(1);
		}
		i = -1;
	}

	//------------------------------------------------------------------------
	/// If the frame # isn't the bottleneck, don't blame anyone for it.
	//------------------------------------------------------------------------
	if (Frame < (their_oldest_frame + max_ahead)) {
		*frame_stall = -1;
	}
	*count_stall = i;

	return(0);

}	// end of Can_Advance


/***************************************************************************
 * Process_Reconnect_Dialog -- processes the reconnection dialog           *
 *                                                                         *
 * This routine [re]draws the reconnection dialog; if 'reconn' is set,     *
 * it tells the user who we're trying to reconnect to; otherwise, is just  *
 * says something generic like "Waiting for connections".                  *
 *                                                                         *
 * INPUT:                                                                  *
 *      timeout_timer   ptr to count down timer, showing time remaining    *
 *      their_frame      array of other players' frame #'s                 *
 *      num_conn         # connections in 'their_frame'                    *
 *      reconn         1 = reconnect, 0 = waiting for first-time connection*
 *      fresh            1 = draw from scratch, 0 = only update time counter*
 *                                                                         *
 * OUTPUT:                                                                 *
 *      1 = user wants to cancel, 0 = not                                  *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
/// <summary>
/// Collects what the waiting screen shows from the session and the frame-sync records. It
/// reads the network state and changes none of it.
/// </summary>
static void Build_Wait_Input(ReconnectView::Input & input, CDTimerClass<SystemTimerClass> * timeout_timer,
	FrameSyncStruct * their, int num_conn, int reconn)
{
	input.Where = reconn ? ReconnectView::Situation::InGame : ReconnectView::Situation::Start;
	input.RemainingTicks = (int)*timeout_timer;
	input.TotalTicks = SyncWaitTimeout;
	input.Drops = (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET);
	input.Tournament = (Session.Type == GAME_INTERNET && WestwoodOnline_Tournament);
	input.ComputerTakesOver = Session.Options.AITakeover;
	input.Blocker = reconn ? Drop_Shown_Blocker(&Ipx, their) : -1;

	int const master = Session.Master_Player_ID();
	for (int i = 0; i < Session.Players.Count(); i++) {
		NodeNameType const * node = Session.Players[i];
		// At the start nobody waits for a player who has been given up.
		if (node == NULL || (!reconn && i > 0 && node->Player.Absence != SEAT_PRESENT)) {
			continue;
		}
		ReconnectView::PlayerInput player;
		player.Name = node->Name;
		player.Id = node->Player.ID;
		player.Color = node->Player.Color;
		player.Local = (i == 0);
		player.Observer = node->Player.IsObserver;
		player.Host = (player.Id == master);

		int const index = player.Local ? -1 : Ipx.Connection_Index(player.Id);
		if (index >= 0 && index < num_conn && index < MAX_PLAYERS - 1) {
			player.ConnIndex = index;
			player.Frame = their[index].frame;
			player.Heard = (their[index].frame != -1);
			int ticks = SyncWaitElapsed - (int)their[index].timing;
			player.HeardTicks = ticks >= 0 ? ticks : SyncWaitElapsed;
		}

		if (player.Id >= 0 && player.Id < MAX_PLAYERS) {
			int const votes = std::clamp(Session.KickVoteCount[player.Id], 0, (int)MAX_PLAYERS);
			for (int vote = 0; vote < votes; vote++) {
				player.VoterIds.push_back(Session.KickVoteWho[player.Id][vote]);
			}
		}
		input.Players.push_back(player);
	}
}


// Votes from an earlier wait do not count for this one. The others may have voted before this machine opened its screen, so the
// recent ones stay.
static void Clear_Old_Votes(void)
{
	if (LastVoteAt != 0 && Drop_Clock_Ms() < LastVoteAt + VOTE_KEEP_MS) {
		return;
	}
	while (Session.KickProposals.Count()) {
		delete Session.KickProposals[0];
		Session.KickProposals.Delete_Index(0);
	}
	memset(Session.KickVoteCount, 0, sizeof(Session.KickVoteCount));
	memset(Session.KickVoteWho, 0xFF, sizeof(Session.KickVoteWho));
}


static int Process_Reconnect_Dialog(CDTimerClass<SystemTimerClass> *timeout_timer,
	FrameSyncStruct *their, int num_conn, int reconn, int fresh,
	BasicTimerClass<SystemTimerClass> *timer)
{
	static int displayed_time = 0;	// time value currently displayed

	static HWND disconnect_dialog;  /// the disconnect/kick dialog
	static int disconnect_return;   /// set to IDCANCEL by Reconnect_Dialog_Proc

	int new_time;
	int oldest_index;						// index of person requiring a reconnect
	int i;
	char buf[256];							// for dialog text

	//------------------------------------------------------------------------
	/// Update the frame-sync progress info for Draw_Sync_Bars.
	//------------------------------------------------------------------------
	SyncWaitElapsed = *timer;
	for (i = 0; i < num_conn; i++) {
		SyncBarFrameSync[i] = their[i];
	}

	//------------------------------------------------------------------------
	/// The first time through, create the disconnect/kick dialog.
	//------------------------------------------------------------------------
	if (fresh) {
		TacticalActive = false;
		disconnect_return = -1;
		disconnect_dialog = NULL;
		if (Shell_Reconnect_Begin()) {
			//------------------------------------------------------------------
			// The shell screen takes the place of the dialog; the votes of an
			// earlier wait go, just as when the dialog's list is filled.
			//------------------------------------------------------------------
			Clear_Old_Votes();
		} else {
			disconnect_dialog = WS_Create_Dialog(ProgramInstance, IDD_MPLAYER_DISCONNECT, MainWindow, Reconnect_Dialog_Proc, true);
			Center_Window_Within_Window(disconnect_dialog);
			if (disconnect_dialog) {
				SetWindowLongPtr(disconnect_dialog, DWLP_USER, (LONG_PTR)&disconnect_return);
				MouseCursor->Hide_Mouse();
				ShowWindow(disconnect_dialog, SW_SHOWNORMAL);
				UpdateWindow(disconnect_dialog);
				MouseCursor->Show_Mouse();
			}
		}
	}

	// A soak copy votes by itself, once for each wait.
	if (fresh && reconn && Soak_Vote_Against() >= 0) {
		for (i = 1; i < Session.Players.Count(); i++) {
			if (Session.Players[i]->Player.ID == Soak_Vote_Against()) {
				Propose_Kick_Player(NULL, i);
				break;
			}
		}
	}

	//------------------------------------------------------------------------
	// The shell screen is drawn and polled on every pass of the wait loop.
	//------------------------------------------------------------------------
	if (Shell_Reconnect_Is_Open()) {
		ReconnectView::Input input;
		Build_Wait_Input(input, timeout_timer, their, num_conn, reconn);
		ReconnectView::View const view = ReconnectView::Build_View(input);
		int const choice = Shell_Reconnect_Step(view);

		if (choice == SHELL_RECONNECT_LEAVE) {
			Shell_Reconnect_End();
			TacticalActive = true;
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			return(1);
		}
		int const row = choice - SHELL_RECONNECT_VOTE;
		if (choice >= SHELL_RECONNECT_VOTE && row < (int)view.Rows.size()) {
			for (int i = 1; i < Session.Players.Count(); i++) {
				if (Session.Players[i] != NULL && Session.Players[i]->Player.ID == view.Rows[(size_t)row].Id) {
					Propose_Kick_Player(NULL, i);
					break;
				}
			}
		}
		return(0);
	}

	//------------------------------------------------------------------------
	/// If the user hit Cancel, bail out of the game.
	//------------------------------------------------------------------------
	if (disconnect_return == IDCANCEL) {
		WS_Destroy_Dialog(disconnect_dialog, false);
		TacticalActive = true;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(1);
	}

	//------------------------------------------------------------------------
	// Convert the timer to seconds
	//------------------------------------------------------------------------
	new_time = *timeout_timer / TIMER_SECOND;

	//------------------------------------------------------------------------
	// If the timer has changed, or 'fresh' is set, redraw the dialog
	//------------------------------------------------------------------------
	if (fresh || new_time != displayed_time) {
		displayed_time = new_time;

		HWND item = GetDlgItem(disconnect_dialog, IDC_DISCONNECT_TIME_REMAINING);
		if (item) {
			sprintf(buf, Fetch_String(TXT_TIME_ALLOWED), displayed_time);
			SendMessage(item, WM_SETTEXT, 0, (LPARAM)buf);
		}
		if (!(displayed_time & 1)) {
			PostMessage(disconnect_dialog, WM_PAINT, 0, 0);
		}

		/*
		 * On creation, discard stale votes and fill the message list box.
		 */
		if (fresh) {
			Clear_Old_Votes();

			HWND listbox = GetDlgItem(disconnect_dialog, IDC_DISCONNECT_MESSAGES);
			if (listbox) {
				if (reconn) {
					//...............................................................
					// Find the index of the person we're trying to reconnect to
					//...............................................................
					oldest_index = std::max(Drop_Shown_Blocker(&Ipx, their), 0);
					if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
						sprintf(buf, Fetch_String(TXT_RECONNECTING_TO), Ipx.Connection_Name(Ipx.Connection_ID(oldest_index)));
					} else {
						sprintf(buf, Fetch_String(TXT_RECONNECTING_TO), Session.Players[1]->Name);
					}
					ListBox_AddString(listbox, buf);
					ListBox_AddString(listbox, "");
					if (Session.Type == GAME_INTERNET) {
						ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP3));
						ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP3B));
						ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP3C));
					}
					ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP2));
					if (Session.Type == GAME_INTERNET) {
						ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP2B));
					} else if (Session.Type == GAME_IPX) {
						ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP4));
					}
					ListBox_AddString(listbox, "");
					ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP5));
					ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_HELP1));
					ListBox_AddString(listbox, "");
				} else {
					sprintf(buf, Fetch_String(TXT_WAITING_FOR_CONNECTIONS));
					ListBox_AddString(listbox, buf);
				}
			}
		}
	}

	return(0);

}	// end of Process_Reconnect_Dialog

// The old Win32 reconnect dialog has rows for eight players only. It opens only when the shell
// screens cannot (Shell_Reconnect_Begin fails); the shell reconnect screen lists every player.
static int SyncNameButtonControlsIDs[8] = {
	IDC_DISCONNECT_PLAYER1,
	IDC_DISCONNECT_PLAYER2,
	IDC_DISCONNECT_PLAYER3,
	IDC_DISCONNECT_PLAYER4,
	IDC_DISCONNECT_PLAYER5,
	IDC_DISCONNECT_PLAYER6,
	IDC_DISCONNECT_PLAYER7,
	IDC_DISCONNECT_PLAYER8
};
static int SyncBarControlIDs[ARRAY_SIZE(SyncNameButtonControlsIDs)] = {
	IDC_DISCONNECT_PLAYER1_BOX,
	IDC_DISCONNECT_PLAYER2_BOX,
	IDC_DISCONNECT_PLAYER3_BOX,
	IDC_DISCONNECT_PLAYER4_BOX,
	IDC_DISCONNECT_PLAYER5_BOX,
	IDC_DISCONNECT_PLAYER6_BOX,
	IDC_DISCONNECT_PLAYER7_BOX,
	IDC_DISCONNECT_PLAYER8_BOX
};


/// <summary>
/// Fetches the connection index for a player.
/// </summary>
/// <param name="player">The player ID to look up.</param>
/// <returns>Returns with the connection index that belongs to the player.</returns>
static int Connection_Index(int player)
{
	return(Ipx.Connection_Index(player));
}


/// <summary>
/// Draws the frame sync bars on the reconnect dialog.
/// Every player in the game gets a bar that shrinks and changes color as the wait on that
/// player drags on, so the humans can see who the game is actually stalled on.
/// </summary>
/// <param name="window">The reconnect dialog that owns the bar controls.</param>
void Draw_Sync_Bars(HWND window)
{
	for (int i = 0; i < Session.Players.Count() && i < ARRAY_SIZE(SyncBarControlIDs); i++) {
		RECT bar_winrect;
		Get_Display_Rect(GetDlgItem(window, SyncBarControlIDs[i]), &bar_winrect);

		Rect bar_rect;
		bar_rect.X = bar_winrect.left;
		bar_rect.Y = bar_winrect.top;
		bar_rect.Width = bar_winrect.right - bar_winrect.left;
		bar_rect.Height = bar_winrect.bottom - bar_winrect.top;

		int playerid = Connection_Index(Session.Players[i]->Player.ID);

		unsigned progress;
		if (i == 0) {
			progress = 0;
		} else {
			progress = SyncWaitElapsed - SyncBarFrameSync[playerid].timing;
		}

		unsigned short color = DSurface::Build_Hicolor_Pixel(0, 200, 0);
		if (progress > 240) {
			color = DSurface::Build_Hicolor_Pixel(200, 200, 0);
			if (progress > 480) {
				color = DSurface::Build_Hicolor_Pixel(200, 0, 0);
			}
		}

		int w = std::max(100 - (int)(100 * progress / 1200), 0) * bar_rect.Width;
		bar_rect.Width = std::max(6, w / 100);

		AlternateSurface->Fill_Rect(AlternateSurface->Get_Rect(), bar_rect, color);
	}
}

bool Cast_Kick_Vote(int kicker, int kickee);


/// <summary>
/// Finds a current session player by the stable ID used in the kick-vote arrays.
/// </summary>
/// <param name="player">The player ID to find.</param>
/// <returns>The matching current player, or NULL when the ID is not active.</returns>
static NodeNameType * Current_Player_From_ID(int player)
{
	if (player < 0 || player >= MAX_PLAYERS) {
		return(NULL);
	}

	for (int index = 0; index < Session.Players.Count(); index++) {
		NodeNameType * current = Session.Players[index];
		if (current != NULL && current->Player.ID == player) {
			return(current);
		}
	}
	return(NULL);
}


/// <summary>
/// Reports whether one player has already cast a counted vote against another.
/// </summary>
static bool Kick_Vote_Already_Cast(int kicker, int kickee)
{
	if (kicker < 0 || kicker >= MAX_PLAYERS || kickee < 0 || kickee >= MAX_PLAYERS) {
		return(false);
	}

	int const votes = Session.KickVoteCount[kickee];
	if (votes < 0 || votes > MAX_PLAYERS) {
		return(false);
	}
	for (int index = 0; index < votes; index++) {
		if (Session.KickVoteWho[kickee][index] == kicker) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Reports whether the bounded pending queue already contains this exact vote.
/// </summary>
static bool Kick_Proposal_Already_Pending(int kicker, int kickee)
{
	for (int index = 0; index < Session.KickProposals.Count(); index++) {
		GlobalPacketType const * proposal = Session.KickProposals[index];
		if (proposal != NULL
			&& proposal->Kick.KickerID == static_cast<unsigned int>(kicker)
			&& proposal->Kick.KickeeID == static_cast<unsigned int>(kickee)) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Removes a departing player as both a kick target and a voter, including pending proposals.
/// </summary>
/// <param name="player">The stable player ID leaving the current session.</param>
void Forget_Kick_Player(int player)
{
	if (player < 0 || player >= MAX_PLAYERS) {
		return;
	}

	for (int index = Session.KickProposals.Count() - 1; index >= 0; index--) {
		GlobalPacketType * proposal = Session.KickProposals[index];
		if (proposal == NULL
			|| proposal->Kick.KickerID == static_cast<unsigned int>(player)
			|| proposal->Kick.KickeeID == static_cast<unsigned int>(player)) {
			delete proposal;
			Session.KickProposals.Delete_Index(index);
		}
	}

	for (int target = 0; target < MAX_PLAYERS; target++) {
		int retained[MAX_PLAYERS];
		int retained_count = 0;
		int const votes = Session.KickVoteCount[target];
		if (target != player && votes >= 0 && votes <= MAX_PLAYERS) {
			for (int index = 0; index < votes; index++) {
				int const voter = Session.KickVoteWho[target][index];
				if (voter != player && Current_Player_From_ID(voter) != NULL) {
					retained[retained_count++] = voter;
				}
			}
		}

		memset(Session.KickVoteWho[target], 0xFF, sizeof(Session.KickVoteWho[target]));
		if (retained_count > 0) {
			memcpy(Session.KickVoteWho[target], retained, retained_count * sizeof(retained[0]));
		}
		Session.KickVoteCount[target] = retained_count;
	}
}

/// <summary>
/// Trims the message list box and scrolls it to the end.
/// Use this routine after adding a line to the reconnect dialog's message list, so that
/// the list stays a manageable length and the newest message stays in view.
/// </summary>
/// <param name="listbox">The list box to trim.</param>
void ListBox_Trim(HWND listbox)
{
	int string_count = ListBox_GetCount(listbox);
	if (string_count > 50) {
		ListBox_DeleteString(listbox, 0);
		string_count--;
	}
	ListBox_SetTopIndex(listbox, string_count - 1);
}


/// <summary>
/// Proposes that a player be kicked out of the game.
/// This routine is called when one of the kick buttons on the reconnect dialog is pressed.
/// The proposal is sent to every other player and the local vote is cast right away.
/// Proposing to kick yourself, or to kick anybody at all during a tournament game, earns
/// nothing but a message in the dialog.
/// </summary>
/// <param name="window">The reconnect dialog to report the outcome in.</param>
/// <param name="id">Index into the session player list of the one to be kicked.</param>
void Propose_Kick_Player(HWND window, int id)
{
	if (id < 0 || id >= Session.Players.Count()) {
		return;
	}

	DebugString("Propose_Kick_Player %d - %s. Local id is %d\n", id, Session.Players[id]->Name, Session.Players[0]->Player.ID);
	HWND listbox = GetDlgItem(window, IDC_DISCONNECT_MESSAGES);

	if (id == 0) {
		ListBox_AddString(listbox, Fetch_String(TXT_RECONNECT_KICK_SELF));
		ListBox_Trim(listbox);
		return;
	}

	if (Session.Type == GAME_INTERNET && WestwoodOnline_Tournament) {
		ListBox_AddString(listbox, Fetch_String(TXT_CANT_KICK));
		ListBox_Trim(listbox);
		return;
	}

	int const kicker = Session.Players[0]->Player.ID;
	int const kickee = Session.Players[id]->Player.ID;
	if (Current_Player_From_ID(kicker) == NULL || Current_Player_From_ID(kickee) == NULL
		|| Kick_Vote_Already_Cast(kicker, kickee)) {
		return;
	}

	GlobalPacketType gpacket;
	NetGlobal::Initialize_Packet(gpacket, NET_PROPOSE_KICK);
	strncpy(gpacket.Name, Session.Players[0]->Name, ARRAY_SIZE(gpacket.Name) - 1);
	gpacket.Name[ARRAY_SIZE(gpacket.Name) - 1] = '\0';
	gpacket.Kick.KickerID = static_cast<unsigned int>(kicker);
	gpacket.Kick.KickeeID = static_cast<unsigned int>(kickee);

	for (int i = 1; i < Session.Players.Count(); i++) {
		DebugString("Sending kick proposal to %s\n", Session.Players[i]->Name);
		Ipx.Send_Global_Message(&gpacket, sizeof(gpacket), 1, &Session.Players[i]->Address);
	}

	Cast_Kick_Vote(kicker, kickee);
}


/// <summary>
/// Handles a kick proposal arriving from another player.
/// The canonical voter and target are copied into a bounded, deduplicated queue so that the
/// wait-for-players loop can act on the proposal when it next gets the chance.
/// </summary>
/// <param name="kicker">The current member matched from the packet's source address.</param>
/// <param name="kickee">The current member that voter wants removed.</param>
/// <returns>NONE when queued, otherwise the reason the proposal was refused.</returns>
NetGlobal::DecodeError Kick_Packet_Received(int kicker, int kickee)
{
	NodeNameType * kicker_player = Current_Player_From_ID(kicker);
	NodeNameType * kickee_player = Current_Player_From_ID(kickee);
	if (kicker_player == NULL || kickee_player == NULL) {
		return(NetGlobal::DecodeError::INVALID_KICK_PLAYER);
	}
	if (kicker == kickee) {
		return(NetGlobal::DecodeError::SELF_KICK);
	}
	// The first vote of a new wait ends what an earlier one has left.
	if (!Shell_Reconnect_Is_Open() && WS_Find_Dialog(IDD_MPLAYER_DISCONNECT) == NULL) {
		Clear_Old_Votes();
	}
	if (Kick_Vote_Already_Cast(kicker, kickee)
		|| Kick_Proposal_Already_Pending(kicker, kickee)) {
		return(NetGlobal::DecodeError::DUPLICATE_KICK_PROPOSAL);
	}
	if (Session.KickProposals.Count() >= MAX_PLAYERS * MAX_PLAYERS) {
		return(NetGlobal::DecodeError::KICK_PROPOSAL_QUEUE_FULL);
	}

	GlobalPacketType * newpacket = new GlobalPacketType;
	NetGlobal::Initialize_Packet(*newpacket, NET_PROPOSE_KICK);
	strncpy(newpacket->Name, kicker_player->Name, ARRAY_SIZE(newpacket->Name) - 1);
	newpacket->Name[ARRAY_SIZE(newpacket->Name) - 1] = '\0';
	newpacket->Kick.KickerID = static_cast<unsigned int>(kicker);
	newpacket->Kick.KickeeID = static_cast<unsigned int>(kickee);
	if (!Session.KickProposals.Add(newpacket)) {
		delete newpacket;
		return(NetGlobal::DecodeError::KICK_PROPOSAL_QUEUE_FULL);
	}
	LastVoteAt = Drop_Clock_Ms();

	return(NetGlobal::DecodeError::NONE);
}


/// <summary>
/// Records a vote to kick a player out of the game.
/// A player gets only the one vote against any given victim, so a repeat vote is quietly
/// discarded. In a network game the vote is announced in the reconnect dialog's message
/// list, so everyone can see who wants whom gone.
/// </summary>
/// <param name="kicker">Player ID of the one casting the vote.</param>
/// <param name="kickee">Player ID of the one being voted against.</param>
/// <returns>True when a new bounded vote was recorded.</returns>
bool Cast_Kick_Vote(int kicker, int kickee)
{
	char buffer[256];
	NodeNameType * kicker_player = Current_Player_From_ID(kicker);
	NodeNameType * kickee_player = Current_Player_From_ID(kickee);
	if (kicker_player == NULL || kickee_player == NULL || kicker == kickee) {
		return(false);
	}
	if (Kick_Vote_Already_Cast(kicker, kickee)) {
		return(false);
	}

	int votes = Session.KickVoteCount[kickee];
	if (votes < 0 || votes >= MAX_PLAYERS) {
		return(false);
	}

	Session.KickVoteWho[kickee][votes] = kicker;
	Session.KickVoteCount[kickee]++;
	LastVoteAt = Drop_Clock_Ms();

	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		DebugString("Player %s votes to kick player %s from the game\n",
			kicker_player->Name, kickee_player->Name);
		snprintf(buffer, sizeof(buffer), Fetch_String(TXT_RECONNECT_KICK_RECEIVED),
			kicker_player->Name, kickee_player->Name);

		HWND topwindow = WS_Top_Window();
		HWND listbox = GetDlgItem(topwindow, IDC_DISCONNECT_MESSAGES);
		ListBox_AddString(listbox, buffer);
		ListBox_Trim(listbox);
	}

	return(true);
}


/// <summary>
/// Handles the messages for the reconnect dialog.
/// This is the dialog that appears when the game stalls waiting on somebody. It paints the
/// per-player sync bars and offers a kick button for each player in the game.
/// </summary>
INT_PTR CALLBACK Reconnect_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	int * rc = (int *)GetWindowLongPtr(window, DWLP_USER);

	switch (message) {
		case IDCANCEL:
			Remove_Modeless_Dialog(window);
			break;

		case WM_DRAWITEM:
			OwnerDraw::Draw_Item((DRAWITEMSTRUCT *)lparam);
			return(TRUE);

		case WM_PAINT:
			OwnerDraw::Draw_Dialog_Back(window);
			Draw_Sync_Bars(window);
			ValidateRect(window, NULL);
			break;

		case WM_INITDIALOG: {
			OwnerDraw::Subclass_Dialog(window, 0);
			Center_Window_Within_Window(window);
			Add_Modeless_Dialog(window);

			int i;
			for (i = 0; i < ARRAY_SIZE(SyncNameButtonControlsIDs); i++) {
				HWND button = GetDlgItem(window, SyncNameButtonControlsIDs[i]);
				EnableWindow(button, FALSE);
				HWND bar = GetDlgItem(window, SyncBarControlIDs[i]);
				EnableWindow(bar, FALSE);
			}

			for (i = 0; i < ARRAY_SIZE(SyncNameButtonControlsIDs); i++) {
				HWND button = GetDlgItem(window, SyncNameButtonControlsIDs[i]);
				HWND bar = GetDlgItem(window, SyncBarControlIDs[i]);
				if (i < Session.Players.Count()) {
					SendMessage(button, WM_SETTEXT, 0, (LPARAM)Session.Players[i]->Name);
					EnableWindow(button, TRUE);
					EnableWindow(bar, TRUE);
				} else {
					DestroyWindow(button);
					DestroyWindow(bar);
				}
			}
			break;
		}

		case WM_MOVING:
			return(On_WM_MOVING(window, wparam, lparam));

		case WM_CTLCOLORMSGBOX:
		case WM_CTLCOLOREDIT:
		case WM_CTLCOLORLISTBOX:
		case WM_CTLCOLORBTN:
		case WM_CTLCOLORDLG:
		case WM_CTLCOLORSCROLLBAR:
		case WM_CTLCOLORSTATIC:
			return((INT_PTR)GetStockObject(BLACK_BRUSH));

		case WM_ERASEBKGND:
			return(TRUE);

		case WM_COMMAND:
			switch (LOWORD(wparam)) {
				case IDC_DISCONNECT_PLAYER1:
					Propose_Kick_Player(window, 0);
					break;

				case IDC_DISCONNECT_PLAYER2:
					Propose_Kick_Player(window, 1);
					break;

				case IDC_DISCONNECT_PLAYER3:
					Propose_Kick_Player(window, 2);
					break;

				case IDC_DISCONNECT_PLAYER4:
					Propose_Kick_Player(window, 3);
					break;

				case IDC_DISCONNECT_PLAYER5:
					Propose_Kick_Player(window, 4);
					break;

				case IDC_DISCONNECT_PLAYER6:
					Propose_Kick_Player(window, 5);
					break;

				case IDC_DISCONNECT_PLAYER7:
					Propose_Kick_Player(window, 6);
					break;

				case IDC_DISCONNECT_PLAYER8:
					Propose_Kick_Player(window, 7);
					break;

				case IDCANCEL:
					*rc = IDCANCEL;
					break;
			}
			break;
	}

	return(FALSE);
}


/// The name comes from the TS demo build, which ships this routine with symbols.

/// <summary>
/// Closes the reconnect dialog if it is showing.
/// This routine is called once the stalled players have caught up. The tactical map is
/// switched back on and forced to redraw, since the dialog was sitting on top of it.
/// </summary>
static void Close_Reconnect_Dialog(void)
{
	//------------------------------------------------------------------------
	// If the reconnect dialog was shown, force the map to redraw.
	//------------------------------------------------------------------------
	if (Shell_Reconnect_Is_Open()) {
		Shell_Reconnect_End();
		TacticalActive = true;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		Map.Render();
		return;
	}

	HWND dialog = WS_Find_Dialog(IDD_MPLAYER_DISCONNECT);
	if (dialog) {
		WS_Destroy_Dialog(dialog, false);
		TacticalActive = true;
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		Map.Render();
	}
}


/// <summary>
/// Removes a player's connection from this machine once every machine has agreed to drop the player.
/// The house is flagged as having lost its connection, the game statistics are shipped off if the
/// game is effectively decided, and the connection itself is destroyed. The house leaves the
/// simulation later, at the agreed frame.
/// </summary>
/// <param name="kickee">Connection index of the player to be removed.</param>
/// <param name="error">Should the disconnection be reported as an error?</param>
static void Remove_Player_Now(ConnManClass *net, int kickee, bool error)
{
	/*
	 * Kicking several players inside a minute is treated as spam rather than as a series of
	 * resignations, so those kicks leave the victims' resigner flags alone.
	 */
	static int last_kick_time;
	bool spamkick = false;
	if (time(NULL) - last_kick_time >= 60) {
		last_kick_time = time(NULL);
	} else {
		spamkick = true;
		last_kick_time = time(NULL);
	}

	int id = net->Connection_ID(kickee);
	DebugString("Removing player %d from the game - Frame is %d\n", id, Frame);

	if (id == -1) {
		DebugString("Remove_Player_Now bailing - bad house ID\n");
		return;
	}

	Houses[id]->LostConnection = true;

	if (CountAliveTeams(Houses[id]) == 1 && Session.Type == GAME_INTERNET && !GameStatisticsPacketSent) {
		Register_Game_End_Time();
		ConnectionLost = true;
		if (!spamkick) {
			Session.SawGameCompletion = true;
		}
		for (int i = 0; i < Houses.Count(); i++) {
			HouseClass * house = Houses[i];
			if (house != NULL && !house->IsDefeated && house->IsHuman) {
				house->LostConnection = true;
			}
		}
		Send_Statistics_Packet();
	}

	if (CountAliveTeams(Houses[id]) > 1 && !spamkick) {
		Houses[id]->IsResigner = true;
	}

	Destroy_Connection(id, error);
}


/***************************************************************************
 * Handle_Timeout -- handles a timeout in the wait-for-players loop        *
 *                                                                         *
 * This routine "gracefully" handles a timeout in the frame-sync loop.     *
 *                                                                         *
 * The network game must find the connection that's causing the timeout,   *
 * and put it to the match master.  The game continues, even if there are  *
 * no more human players left.                                             *
 *                                                                         *
 * INPUT:                                                                  *
 *      net               ptr to connection manager                        *
 *      their_frame         array containing frame #'s of other players    *
 *      their_sent         array containing command count of other players *
 *      their_recv         array containing # recv'd cmds from other players*
 *                                                                         *
 * OUTPUT:                                                                 *
 *      1 = it's OK; reset timeout timers & keep processing                *
 *      0 = game over, man                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Handle_Timeout(ConnManClass *net, FrameSyncStruct *their)
{
	//------------------------------------------------------------------------
	// For network, find the player who keeps this machine waiting. One who is
	// merely behind the others is not at fault.
	//------------------------------------------------------------------------
	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		Drop_Request(net, their, Drop_Blocker(net, their), true);

#if 0
		id = net->Connection_ID(oldest_index);
		/*
		**	Send the game statistics packet now if the game is effectivly over
		*/
		if (Session.Players.Count() == 2 &&
				Session.Type == GAME_INTERNET &&
				!GameStatisticsPacketSent) {
			Register_Game_End_Time();
			ConnectionLost = true;
			Send_Statistics_Packet();		//	Disconnect, and I'll be the only one left.
		}

		if (id != ConnManClass::CONNECTION_NONE) {
			for (i = oldest_index; i < net->Num_Connections() - 1; i++) {
				their[i].frame = their[i+1].frame;
				their[i].sent = their[i+1].sent;
				their[i].recv = their[i+1].recv;
			}
			if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
				Destroy_Connection(id,1);
			}
		}
#endif
	}

	return(1);

}	// end of Handle_Timeout


/***************************************************************************
 * Stop_Game -- stops the game                                             *
 *                                                                         *
 * This routine clears any global flags that need it, in preparation for   *
 * halting the game prematurely.                                           *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/22/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Stop_Game(bool is_cancelled)
{
	// A game cut off by the network goes on the player's record as dropped; one the player
	// called off, as left.
	Play_Stats_Record(is_cancelled ? STATS_ABORT : STATS_DISCONNECT);
	Achievements_Match_End(is_cancelled ? STATS_ABORT : STATS_DISCONNECT);

	Session.LoadGame = false;
	Session.EmergencySave = false;
	GameActive = 0;
	if (IsMono) {
		MonoClass::Disable();
	}

	if (Session.Type == GAME_INTERNET){
		ConnectionLost = true;
		if (!is_cancelled) Session.SawGameCompletion = true;
		Session.OutOfSync = true;
		Register_Game_End_Time();
		Send_Statistics_Packet();
	}
}	// end of Stop_Game


/***************************************************************************
 * Build_Send_Packet -- Builds a big packet from a bunch of little ones.   *
 *                                                                         *
 * This routine takes events from the OutList, and puts them into a        *
 * "meta-packet", which is transmitted to all systems we're connected to.  *
 * Also, these events are added to our own DoList.                         *
 *                                                                         *
 * Every Meta-Packet we send uses a FRAMEINFO packet as a header; this     *
 * tells the other systems what frame we're on, as well as serving as a    *
 * standard packet header.                                                 *
 *                                                                         *
 * INPUT:                                                                  *
 *      buf            buffer to store packet in                           *
 *      bufsize         max size of buffer                                 *
 *      frame_delay      desired frame delay to attach to all outgoing packets*
 *      num_cmds         value to use for the CommandCount field           *
 *      cap            max # events to send                                *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      new size of packet                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 * 'num_cmds' should be the number of commands sent before this packet, not *
 * counting those the packet itself carries.                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Build_Send_Packet(void *buf, int bufsize, int frame_delay,
	int num_cmds, int cap, int & processed)
{
	int size = 0;
	EventClass *finfo;

	//------------------------------------------------------------------------
	// All events start with a FRAMEINFO event; fill this part in.
	//------------------------------------------------------------------------
	//........................................................................
	// Set the event type
	//........................................................................
	finfo = (EventClass *)buf;
	finfo->Type = EventClass::FRAMEINFO;
	processed = 0;
	//........................................................................
	// Set the frame to execute this event on; this is protocol-specific
	//........................................................................
	if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
		finfo->Frame = ((Frame + frame_delay + (Session.FrameSendRate - 1)) /
			 Session.FrameSendRate) * Session.FrameSendRate;
	}
	else {
		finfo->Frame = Frame + frame_delay;
	}
	//........................................................................
	// Fill in the rest of the event
	//........................................................................
	finfo->ID = PlayerPtr->HeapID;
	finfo->Data.FrameInfo.CRC = GameCRC;
	finfo->Data.FrameInfo.Parts = GameParts.Hint();
	finfo->Data.FrameInfo.CommandCount = num_cmds;
	finfo->Data.FrameInfo.Delay = frame_delay;

	//------------------------------------------------------------------------
	// Initialize the # of bytes processed; this is protocol-specific
	//------------------------------------------------------------------------
	if (Session.CommProtocol==COMM_PROTOCOL_SINGLE_NO_COMP) {
		size += sizeof(EventClass);
	}
	else {
		size += (offsetof(EventClass, Data) +
			size_of(EventClass, Data.FrameInfo));
	}

	//------------------------------------------------------------------------
	// Transfer all events from the OutList into the DoList, building our
	// packet while we go.
	//------------------------------------------------------------------------
	switch (Session.CommProtocol) {
		//.....................................................................
		// COMM_PROTOCOL_SINGLE_NO_COMP:
		// We'll send at least a FRAMEINFO every single frame, no compression
		//.....................................................................
		case (COMM_PROTOCOL_SINGLE_NO_COMP):
			size = Add_Uncompressed_Events(buf, bufsize, frame_delay, size, cap);
			break;

		//.....................................................................
		// COMM_PROTOCOL_SINGLE_E_COMP:
		//   Compress a group of packets into our send buffer; send out
		//   compressed packets every frame.
		// COMM_PROTOCOL_MULTI_E_COMP:
		//   Compress a group of packets into our send buffer; send out
		//   compressed packets every 'n' frames.
		//.....................................................................
		case (COMM_PROTOCOL_SINGLE_E_COMP):
		case (COMM_PROTOCOL_MULTI_E_COMP):
			size = Add_Compressed_Events(buf, bufsize, frame_delay, size, cap, processed);
			break;

		//.....................................................................
		// Default: We have no idea what to do, so do nothing.
		//.....................................................................
		default:
			size = 0;
			break;
	}

	return( size );

}	/* end of Build_Send_Packet */


/***************************************************************************
 * Add_Uncompressed_Events -- adds uncompressed events to a packet         *
 *                                                                         *
 * INPUT:                                                                  *
 *      buf            buffer to store packet in                           *
 *      bufsize         max size of buffer                                 *
 *      frame_delay      desired frame delay to attach to all outgoing packets*
 *      size            current packet size                                *
 *      cap            max # events to process                             *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      new size value                                                     *
 *                                                                         *
 * WARNINGS:                                                               *
 *      This routine MUST check to be sure it doesn't overflow the buffer. *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 DRD : Created.                                             *
 *=========================================================================*/
static int Add_Uncompressed_Events(void *buf, int bufsize, int frame_delay,
	int size, int cap)
{
	int num = 0;			// # of events processed
	int ev_size;			// size of event we're adding

	//------------------------------------------------------------------------
	// Loop until there are no more events, or we've processed our max # of
	// events, or the buffer is full.
	//------------------------------------------------------------------------
	while (!OutList.empty() && (num < cap)) {

		//Keyboard->Check();

		if (OutList.front().Type==EventClass::ADDPLAYER) {
			ev_size = sizeof(EventClass) + OutList.front().Data.Variable.Size;
		}
		else {
			ev_size = sizeof(EventClass);
		}
		//.....................................................................
		// Will the next event exceed the size of the buffer?  If so, break.
		//.....................................................................
		if ( (size + ev_size) > bufsize ) {
			return(size);
		}

		//.....................................................................
		// Set the event's frame delay
		//.....................................................................
		OutList.front().Frame = Frame + frame_delay;

		//.....................................................................
		// Set the event's ID
		//.....................................................................
		OutList.front().ID = PlayerPtr->HeapID;

		//.....................................................................
		// Transfer the event in OutList to DoList, un-queue the OutList event.
		//.....................................................................
		OutList.front().IsExecuted = 0;
		Sync_Record_Event(OutList.front(), SYNC_EVENT_QUEUED);
		DoList.push_back(OutList.front());

		//.....................................................................
		// Add event to the send packet
		//.....................................................................
		if (OutList.front().Type==EventClass::ADDPLAYER) {
			memcpy ( ((char *)buf) + size, &OutList.front(), sizeof(EventClass) );
			size += sizeof(EventClass);
			memcpy ( ((char *)buf) + size,
				OutList.front().Data.Variable.Pointer,
				OutList.front().Data.Variable.Size);
			size += OutList.front().Data.Variable.Size;
		}
		else {
			memcpy ( ((char *)buf) + size, &OutList.front(), sizeof(EventClass) );
			size += sizeof(EventClass);
		}

		//.....................................................................
		// Increment our event counter; delete the last event from the queue
		//.....................................................................
		num++;
		OutList.pop_front();
	}

	return(size);

}	// end of Add_Uncompressed_Events


/***************************************************************************
 * Add_Compressed_Events -- adds an compressed events to a packet          *
 *                                                                         *
 * INPUT:                                                                  *
 *      buf            buffer to store packet in                           *
 *      bufsize         max size of buffer                                 *
 *      frame_delay      desired frame delay to attach to all outgoing packets*
 *      size            reference to current packet size                   *
 *      cap            max # events to process                             *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      new size value                                                     *
 *                                                                         *
 * WARNINGS:                                                               *
 *      This routine MUST check to be sure it doesn't overflow the buffer. *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 DRD : Created.                                             *
 *=========================================================================*/
static int Add_Compressed_Events(void *buf, int bufsize, int frame_delay,
	int size, int cap, int & processed)
{
	int num = 0;                        // # of events processed
	unsigned char eventtype;            // type of event being compressed
	EventClass prevevent;               // last event processed
	int datasize;                       // size of element plucked from event union
	int storedsize;                     // actual # bytes stored from event
	unsigned char *unitsptr = NULL;     // ptr to buffer pos to store mega. rep count
	unsigned char numunits = 0;         // megamission rep count value
	bool missiondup = false;            // flag: is this event a megamission repeat?

	//------------------------------------------------------------------------
	// clear previous event
	//------------------------------------------------------------------------
	memset (&prevevent, 0, sizeof(EventClass));

	if (Debug_Print_Events) {
		DebugString("\nFrame %d: Building Send Packet\n", Frame);
	}

	//------------------------------------------------------------------------
	// Loop until there are no more events, we've processed our max # of
	// events, or the buffer is full.
	//------------------------------------------------------------------------
	while (!OutList.empty() && (num < cap)) {

		//Keyboard->Check();

		eventtype = OutList.front().Type;
		datasize = EventClass::EventLength[ eventtype ];
		//.....................................................................
		// For a variable-sized event, pull the size from the event; otherwise,
		// the size will be the data element size plus the event type value.
		// (The other data elements in the event, Frame, ID, etc, are stored
		// in the packet header.)
		//.....................................................................
		if (eventtype==EventClass::ADDPLAYER) {
			storedsize = datasize + size_of(EventClass, Type) +
				OutList.front().Data.Variable.Size;
		}
		else {
			storedsize = datasize + size_of(EventClass, Type);
		}

		//.....................................................................
		// MegaMission compression:  MegaMissions are stored as:
		//   EventType
		//   Rep Count
		//   MegaMission structure (event # 1 only)
		//   Whom #2
		//   Whom #3
		//   Whom #4
		//   ...
		//   Whom #n
		//.....................................................................
		if (prevevent.Type == EventClass::MEGAMISSION) {
			//..................................................................
			// If previous & current events are both MegaMissions:
			//..................................................................
			if (eventtype == EventClass::MEGAMISSION) {
				//...............................................................
				// If the Mission, Target, & Destination are the same, compress
				// the events into one:
				// - Change datasize to the size of the 'Whom' field only
				// - set total # bytes to store to the size of the 'Whom' only
				// - increment the MegaMission rep count
				// - set the MegaMission rep flag
				//...............................................................
				if (OutList.front().Data.MegaMission.Mission ==
					prevevent.Data.MegaMission.Mission &&
					OutList.front().Data.MegaMission.Target ==
						prevevent.Data.MegaMission.Target &&
					OutList.front().Data.MegaMission.Destination ==
						prevevent.Data.MegaMission.Destination) {

					if (Debug_Print_Events) {
						DebugString("      adding Whom:%x Mission:%s Target:%x Dest:%x\n",
						OutList.front().Data.MegaMission.Whom.Encode(),
						MissionClass::Mission_Name(OutList.front().Data.MegaMission.Mission),
						OutList.front().Data.MegaMission.Target.Encode(),
						OutList.front().Data.MegaMission.Destination.Encode());
					}

					datasize = sizeof(prevevent.Data.MegaMission.Whom);
					storedsize = datasize;
					numunits++;
					missiondup = true;
				}
				//...............................................................
				// Data doesn't match; start a new run of MegaMissions:
				// - Store previous MegaMission rep count
				// - Init 'unitsptr' to buffer pos after next EventType
				// - set total # bytes to store to 'datasize' + sizeof(EventType) +
				//   sizeof (numunits)
				// - init the MegaMission rep count to 1
				// - clear the MegaMission rep flag
				//...............................................................
				else {

					if (Debug_Print_Events) {
						DebugString("  New MEGAMISSION run:\n");
					}

					*unitsptr = numunits;
					unitsptr = ((unsigned char *)buf) + size +
						size_of(EventClass, Type);
					storedsize += sizeof(numunits);
					numunits = 1;
					missiondup = false;
				}
			}
			//..................................................................
			// Previous event was a MegaMission, but this one isn't: end the
			// run of MegaMissions:
			// - Store previous MegaMission rep count
			// - Clear variables
			//..................................................................
			else {
				*unitsptr = numunits;   // save # events in our run
				unitsptr = NULL;        // init other values
				numunits = 0;
				missiondup = false;
			}
		}

		//.....................................................................
		// The previous event is not a MEGAMISSION but the current event is:
		// Set up a new run of MegaMissions:
		// - Init 'unitsptr' to buffer pos after next EventType
		// - set total # bytes to store to 'datasize' + sizeof(EventType) +
		//   sizeof (numunits)
		// - init the MegaMission rep count to 1
		// - clear the MegaMission rep flag
		//.....................................................................
		else if (eventtype == EventClass::MEGAMISSION) {

			if (Debug_Print_Events) {
				DebugString("  New MEGAMISSION run:\n");
			}

			unitsptr = ((unsigned char *)buf) + size +
				size_of(EventClass, Type);
			storedsize += sizeof(numunits);
			numunits = 1;
			missiondup = false;
		}

		//.....................................................................
		// Will the next event exceed the size of the buffer?  If so,
		// stop compressing.
		//.....................................................................
		if ( (size + storedsize) > bufsize )
			break;

		//.....................................................................
		// Set the event's frame delay (this is protocol-dependent)
		//.....................................................................
		if (Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
			OutList.front().Frame = ((Frame + frame_delay +
				(Session.FrameSendRate - 1)) / Session.FrameSendRate) *
				Session.FrameSendRate;
		}
		else {
			OutList.front().Frame = Frame + frame_delay;
		}

		//.....................................................................
		// Set the event's ID
		//.....................................................................
		OutList.front().ID = PlayerPtr->HeapID;

		//.....................................................................
		// Transfer the event in OutList to DoList, un-queue the OutList event.
		//.....................................................................
		OutList.front().IsExecuted = 0;
		DoList.push_back( OutList.front() );

		//---------------------------------------------------------------------
		// Compress the event into the send packet buffer
		//---------------------------------------------------------------------
		switch ( eventtype ) {
			//..................................................................
			// RESPONSE_TIME: just use the Delay field of the FrameInfo union
			//..................................................................
			case (EventClass::RESPONSE_TIME):

				*(unsigned char *)( ((char *)buf) + size) = eventtype;

				memcpy ( ((char *)buf) + size + size_of(EventClass, Type),
					&OutList.front().Data.FrameInfo.Delay, datasize );

				size += (datasize + size_of(EventClass, Type));
				break;

			//..................................................................
			// MEGAMISSION:
			//..................................................................
			case (EventClass::MEGAMISSION):
				//...............................................................
				// Repeated mission in a run:
				//   - Update the rep count (in case we break out)
				//   - Copy the Whom field only
				//...............................................................
				if (missiondup) {
					*unitsptr = numunits;

					memcpy ( ((char *)buf) + size,
						&OutList.front().Data.MegaMission.Whom, datasize );

					size += datasize;
				}
				//...............................................................
				// 1st mission in a run:
				//   - Init the rep count (in case we break out)
				//   - Set the EventType
				//   - Copy the MegaMission structure, leaving room for 'numunits'
				//...............................................................
				else {
					*unitsptr = numunits;

					*(unsigned char *)( ((char *)buf) + size) = eventtype;

					memcpy ( ((char *)buf) + size +
						size_of(EventClass, Type) + sizeof(numunits),
						&OutList.front().Data.MegaMission, datasize );

					size += (datasize + size_of(EventClass, Type) + sizeof(numunits));
				}
				break;

			//..................................................................
			// Variable-sized packets: Copy the packet Size & the buffer
			//..................................................................
			case (EventClass::ADDPLAYER):
				*(unsigned char *)( ((char *)buf) + size) = eventtype;

				memcpy ( ((char *)buf) + size + size_of(EventClass, Type),
					&OutList.front().Data.Variable.Size, datasize );
				size += (datasize + size_of(EventClass, Type));

				memcpy ( ((char *)buf) + size,
					OutList.front().Data.Variable.Pointer,
					OutList.front().Data.Variable.Size);
				size += OutList.front().Data.Variable.Size;

				break;

			//..................................................................
			// Default case: Just copy over the data field from the union
			//..................................................................
			default:
				*(unsigned char *)( ((char *)buf) + size) = eventtype;

				memcpy ( ((char *)buf) + size + size_of(EventClass, Type),
					&OutList.front().Data, datasize );

				size += (datasize + size_of(EventClass, Type));

				break;
		}

		//---------------------------------------------------------------------
		// update # events processed
		//---------------------------------------------------------------------
		num++;

		//---------------------------------------------------------------------
		// Update 'prevevent'
		//---------------------------------------------------------------------
		memcpy ( &prevevent, &OutList.front(), sizeof(EventClass) );

		//---------------------------------------------------------------------
		// Go to the next event to process
		//---------------------------------------------------------------------
		OutList.pop_front();
	}

//	if (Debug_Print_Events) {
//		DebugString("\n");
//	}

	processed = num;
	return(size);

}	// end of Add_Compressed_Events


/***************************************************************************
 * Execute_DoList -- Executes commands from the DoList                     *
 *                                                                         *
 * This routine executes any events in the DoList that need to be executed *
 * on the current game frame.  The events must be executed in a special    *
 * order, so that all systems execute all events in exactly the same       *
 * order.                                                                  *
 *                                                                         *
 * This routine also handles checking the Game CRC sent by other systems   *
 * against my own, to be sure we're still in sync.                         *
 *                                                                         *
 * INPUT:                                                                  *
 *      max_houses   # houses to execute commands for                      *
 *      base_house   HousesType to start with                              *
 *      net         ptr to connection manager; NULL if none                *
 *      skip_crc      a frame-based countdown timer; if it's non-zero, the *
 *                  CRC check will be skipped.  Ignored if NULL.           *
 *      their_frame   array of their frame #'s                             *
 *      their_sent   array of # commands they've sent                      *
 *      their_recv   array of # commands I've received from them           *
 *                                                                         *
 * (their_xxx are ignored if 'net' is NULL.)                               *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      1 = OK, 0 = the player quit at the out-of-sync screen              *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Execute_DoList(int max_houses, HousesType base_house,
	ConnManClass *net, CDTimerClass<FrameTimerClass> *skip_crc,
	FrameSyncStruct *their)
{
	HousesType house;
	HouseClass *hptr;
	int i,j;
	int index;

#if (TIMING_FIX)
	//
	// If MPlayerMaxAhead is recomputed such that it increases, the systems
	// may try to free-run to the new MaxAhead value.  If so, they may miss
	// an event that was generated after the TIMING event was created, but
	// before it executed; this event will be scheduled with the older,
	// shorter MaxAhead value.  If a system doesn't receive this event, it
	// may execute past the frame it's scheduled to execute on, creating
	// a Packet-Recieved-Too-Late error.  To prevent this, find any events
	// that are scheduled to execute during this "period of vulnerability",
	// and re-schedule for the end of that period.
	//
	for (j = 0; j < (int)DoList.size(); j++) {
		if (DoList[j].Type != EventClass::FRAMEINFO &&
			DoList[j].Frame > NewMaxAheadFrame1 &&
			DoList[j].Frame < NewMaxAheadFrame2) {
			DebugString("DoList: Moving event from frame %d to frame %d\n", DoList[j].Frame, NewMaxAheadFrame2);
			DoList[j].Frame = NewMaxAheadFrame2;
		}
	}
	DropLog.Reschedule_Window(NewMaxAheadFrame1, NewMaxAheadFrame2, NewMaxAheadFrame2);
#endif

	//------------------------------------------------------------------------
	// Compare the checksums the other systems reported before executing any of
	// this frame's events, so that a report describes the same frame boundary on
	// every machine, and so that a frame several players disagree on is reported
	// once naming all of them.
	//
	// A null skip_crc timer means the caller wants the comparison; the recording
	// playback caller relies on that.
	//------------------------------------------------------------------------
	if (skip_crc == NULL || *skip_crc == 0) {

		EventClass mismatches[MAX_PLAYERS];
		int mismatch_count = 0;
		bool fresh = false;		// Whether one of them is a difference this machine has not told yet.

		// Among three machines or more a difference is told to the others, and the screen opens when another one sees it too.
		bool const shared = net != NULL && (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) && net->Num_Connections() >= 2;

		for (j = 0; j < (int)DoList.size(); j++) {

			if (DoList[j].Type != EventClass::FRAMEINFO
				|| DoList[j].Frame != Frame
				|| DoList[j].IsExecuted
				|| DoList[j].Data.FrameInfo.Delay >= ARRAY_SIZE(CRC)) {
				continue;
			}

			//..................................................................
			// The identifier arrived over the network, so it is bounded before it
			// reaches the heap or the out-of-sync flags.
			//..................................................................
			if (!NetSemantic::Index_Is_Valid(DoList[j].ID, Houses.Count())
				|| DoList[j].ID >= MAX_PLAYERS
				|| Sync_Is_Out_Of_Sync(DoList[j].ID)) {
				continue;
			}

			hptr = Houses[(HousesType)(DoList[j].ID)];
			if (hptr == NULL || (!hptr->IsHuman && !hptr->IsPlayerControl)) {
				continue;
			}

			index = ((DoList[j].Frame - DoList[j].Data.FrameInfo.Delay) &
				ARRAY_SIZE(CRC)-1);
			if (CRC[index] == DoList[j].Data.FrameInfo.CRC) {
				continue;
			}
			bool const known = shared && (DropNotices.Named_By(PlayerPtr->HeapID) & DropCut::Bit(DoList[j].ID)) != 0;
			if (shared && !DropNotices.Note(PlayerPtr->HeapID, DoList[j].ID, Drop_Clock_Ms())) {
				continue;
			}
			fresh = fresh || !known;

			DebugString("Player %s (house %d) has gone out of sync on frame %d\n",
				hptr->IniName.c_str(), DoList[j].ID, Frame);
			{
				unsigned int const parts = SyncParts::Differing(PartsRing[index].Hint(), DoList[j].Data.FrameInfo.Parts);
				char text[64];
				SyncParts::Describe(parts, text, sizeof(text));
				DebugString("Checksum parts that differ from house %d on frame %d: %s\n", DoList[j].ID, DoList[j].Frame - DoList[j].Data.FrameInfo.Delay, parts != 0 ? text : "not told");
				Sync_Set_Diverged_Parts(DoList[j].ID, parts);
			}
			if (shared) {
				Drop_Send(net, EventClass::DROP_QUERY, DoList[j].ID, DropCut::FLAG_MISMATCH, 0, 0, 1, ConnManClass::CONNECTION_NONE);
			} else {
				Sync_Mark_Out_Of_Sync(DoList[j].ID);
			}

			if (mismatch_count < ARRAY_SIZE(mismatches)) {
				mismatches[mismatch_count] = DoList[j];
				mismatch_count++;
			}
		}

		if (mismatch_count > 0) {

			if (fresh) {
				Report_Out_Of_Sync(mismatches, mismatch_count, CRC, ARRAY_SIZE(CRC));
			}

			if (shared) {

				// Wait_For_Players opens the screen as soon as another machine names the same player.

			} else if (net == NULL || (Session.Type != GAME_IPX && Session.Type != GAME_INTERNET)) {

				// A recording has nobody to decide with, so it keeps the plain box.
				Session.Suspended++;
				std::string notice = Fetch_String(TXT_OUT_OF_SYNC);
				for (int index = 0; index < mismatch_count; index++) {
					HouseClass const * out = Houses[(HousesType)mismatches[index].ID];
					if (out != NULL) {
						notice += (index == 0 ? "\n\nNo longer matching: " : ", ") + std::string(out->IniName.c_str());
					}
				}
				if (Sync_Diverged_Parts_Text()[0] != '\0') {
					notice += std::string("\n\nIt first differed in: ") + Sync_Diverged_Parts_Text() + ".";
				}
				notice += "\n\nEvery machine has to play the same game step for step. ";
				if (Sync_Last_Report_Path()[0] != '\0') {
					notice += std::string("A sync report was saved to ") + Sync_Last_Report_Path() + ".";
				}
				int choice = WWMessageBox().Process(notice.c_str(), TXT_CONTINUE, TXT_STOP);
				Session.Suspended--;
				if (choice != 0) {
					return(0);
				}
				Map.Flag_To_Redraw(GS_REDRAW_ALL);

			} else if (SaveManager.Multiplayer_Load_Is_Pending()) {

				// The load every machine agreed on brings them back into step.
				return(1);

			} else {
				switch (Out_Of_Step_Screen()) {
					case RC_LOAD_PENDING:
						return(1);

					case RC_OUT_OF_SYNC:
						return(0);

					default:
						break;
				}
			}
		}
	}

	//------------------------------------------------------------------------
	// Execute the DoList.  Events must be executed in the same order on all
	//	systems; so, execute them in the order of the HouseClass array.  This
	// array is stored in the same order on all systems.
	//------------------------------------------------------------------------
	for (i = 0; i < Houses.Count(); i++) {
		//.....................................................................
		// Convert our index into a HousesType value
		//.....................................................................
		house = (HousesType)(i);
		hptr = Houses[house];

		//.....................................................................
		// If for some reason this house doesn't exist, skip it.
		// Also, if this house has exited the game, skip it.  (The user can
		// generate events after he exits, because the exit event is scheduled
		// at least FrameSendRate*3 frames ahead.  If one system gets these
		// packets & another system doesn't, they'll go out of sync because
		// they aren't checking the CommandCount for that house, since that
		// house isn't connected any more.)
		//.....................................................................
		if (!hptr) {
			continue;
		}
		if (!hptr->IsHuman && !hptr->IsPlayerControl) {
			continue;
		}

		//.....................................................................
		// Loop through all events
		//.....................................................................
		for (j = 0; j < (int)DoList.size(); j++) {

			if (net)
				Update_Queue_Mono (net, 6);

			//..................................................................
			// If this event was from the currently-executing player ID, and it's
			// time to execute it, execute it.
			//..................................................................
			if (DoList[j].ID == hptr->HeapID && Frame >= DoList[j].Frame &&
				!DoList[j].IsExecuted) {

				//...............................................................
				// It's too late to execute this packet, so it doesn't run; the
				// checksum tells whether the machines still agree.
				// (Hack: disable this check for solo or skirmish mode.)
				//...............................................................
				if (Frame > DoList[j].Frame && DoList[j].Type !=
					EventClass::FRAMEINFO && Session.Type != GAME_NORMAL &&
					Session.Type != GAME_SKIRMISH) {
					LateOrders++;
					if (LateOrders == 1) {
						Dump_Packet_Too_Late_Stuff(&DoList[j]);
					}
					if ((LateOrders & (LateOrders - 1)) == 0) {
						DebugString("%s order of house %d for frame %d came too late, frame %d (%u so far)\n",
							EventClass::EventNames[DoList[j].Type], DoList[j].ID, DoList[j].Frame, Frame, LateOrders);
					}
					DoList[j].IsExecuted = 1;
					continue;
				}

				//...............................................................
				// Only execute EXIT & OPTIONS commands if they're from myself.
				//...............................................................
				if (DoList[j].Type==EventClass::EXIT ||
						DoList[j].Type==EventClass::OPTIONS ||
						DoList[j].Type==EventClass::PAGEUSER) {

					if (DoList[j].Type==EventClass::EXIT) {
						int house_count = Houses.Count();
						/*
						**	Flag that this house lost because it quit.
						*/
						HousesType quithouse = HOUSE_NONE;
						HouseClass *quithptr = NULL;

						for (int player = 0; player < house_count ; player++) {
							quithouse = (HousesType)(player);
							quithptr = Houses[quithouse];
							if (!quithptr) {
								continue;
							}
							if (quithptr->HeapID == DoList[j].ID) {
								quithptr->IsGiverUpper = true;
								break;
							}
						}

						/*
						**	Send the game statistics packet now since the game is effectivly over
						*/
						if (CountAliveTeams(quithptr) == 1 &&
								Session.Type == GAME_INTERNET &&
								!GameStatisticsPacketSent) {
							Session.SawGameCompletion = true;
							Register_Game_End_Time();
							Send_Statistics_Packet();		// Event - player aborted, and there were only 2 left.
						}
						if (Session.Type == GAME_INTERNET && !GameStatisticsPacketSent && PlayerPtr != NULL && PlayerPtr == quithptr) {
							DebugString("Sending game results because I quit, but didn't see completion");
							Send_Statistics_Packet();
						}
					}

					if (Debug_Print_Events) {
						if (DoList[j].Type==EventClass::EXIT) {
							DebugString("Exit Event: ID:%d (%s),  Event Frame:%d,  My Frame:%d\n",
								DoList[j].ID,
								Houses[(HousesType)(DoList[j].ID)]->IniName.c_str(),
								DoList[j].Frame,
								Frame);
						}
					}

					if (DoList[j].ID == PlayerPtr->HeapID) {
						Sync_Record_Event(DoList[j], SYNC_EVENT_EXECUTED);
						DoList[j].Execute();
					} else if (DoList[j].Type==EventClass::EXIT) {
					//............................................................
					// If this EXIT event isn't from myself, destroy the connection
					//	for that player and hand the house over.  The HousesType for
					// this event is the connection ID.
					//............................................................
						Drop_Player_Exit(net, their, house, j);
					}
				}

				//...............................................................
				// A FRAMEINFO event carries no action of its own; the checksum it
				// reports was compared before this loop began.
				//...............................................................
				else if (DoList[j].Type == EventClass::FRAMEINFO) {
				}
				//...............................................................
				// Execute other commands
				//...............................................................
				else {
					Sync_Record_Event(DoList[j], SYNC_EVENT_EXECUTED);
					DoList[j].Execute();
					if (DoList[j].Type == EventClass::REMOVEPLAYER) {
						Drop_Close_House(DoList[j].Data.General.Value);
					}
				}

				//...............................................................
				// Mark this event as executed.
				//...............................................................
				DoList[j].IsExecuted = 1;
			}
		}
	}

	return(1);

}	// end of Execute_DoList


/***************************************************************************
 * Clean_DoList -- Cleans out old events from the DoList                   *
 *                                                                         *
 * Currently, an event can only be removed from the DoList if it's at the  *
 * head of the list; and event can't be removed from the middle.  So,      *
 * this routine loops as long as the next event in the DoList has been     *
 * executed, it's removed.                                                 *
 *                                                                         *
 * INPUT:                                                                  *
 *      net      ptr to connection manager; ignored if NULL                *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Clean_DoList(ConnManClass *net)
{
	while (!DoList.empty()) {
		if (net)
			Update_Queue_Mono (net, 7);

		//.....................................................................
		// Discard events that have been executed, OR it's too late to execute.
		//	(This happens if another player exits the game; he'll leave FRAMEINFO
		// events lying around in my queue.  They won't have been "executed",
		//	because his IPX connection was destroyed.)
		//.....................................................................
		if ( (DoList.front().IsExecuted) || (Frame > DoList.front().Frame) ) {
			DoList.pop_front();
		}
		else {
			break;
		}
	}

}	// end of Clean_DoList


/***************************************************************************
 * Queue_Record -- Records the DoList to disk                              *
 *                                                                         *
 * This routine just saves any events in the DoList to disk; we can later  *
 * "play back" the recording just be pulling events from disk rather than  *
 * from the network!                                                       *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   08/14/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Queue_Record(void)
{
	if (Frame == 0 && Session.Type != GAME_NORMAL) return;

	int i,j;

	//------------------------------------------------------------------------
	//	Compute # of events to save this frame
	//------------------------------------------------------------------------
	j = 0;
	for (i = 0; i < (int)DoList.size(); i++) {
		if (Frame == DoList[i].Frame && !DoList[i].IsExecuted) {
			j++;
		}
	}

	//------------------------------------------------------------------------
	//	Save the # of events, then all events.
	//------------------------------------------------------------------------
	Session.RecordFile.Write (&j,sizeof(j));
	for (i = 0; i < (int)DoList.size(); i++) {
		if (Frame == DoList[i].Frame && !DoList[i].IsExecuted) {
			Session.RecordFile.Write (&DoList[i],sizeof (EventClass));
			j--;
		}
	}

}	/* end of Queue_Record */


/***************************************************************************
 * Queue_Playback -- plays back queue entries from a record file           *
 *                                                                         *
 * This routine reads events from disk, putting them into the DoList;      *
 * it then executes the DoList just like the network version does.  The    *
 * result is that the game "plays back" like a recording.                  *
 *                                                                         *
 * This routine detects mouse motion and stops playback, so it can work    *
 * like an "attract" mode, showing a demo of the game itself.              *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   05/15/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Queue_Playback(void)
{
	int numevents;
	EventClass event;
	int i;
	int ok;
	static int mx,my;
	int max_houses;
	HousesType base_house;
	int key;
	int testframe;

	//------------------------------------------------------------------------
	// If the user hits ESC, stop the playback
	//------------------------------------------------------------------------
	if (Keyboard->Check()) {
		key = Keyboard->Get();
		if (key == KA_ESC || Session.Attract) {
			GameActive = 0;
			return;
		}
	}

	//------------------------------------------------------------------------
	// If we're in "Attract" mode, and the user moves the mouse, stop the
	// playback.
	//------------------------------------------------------------------------
	if (Session.Attract && Frame > 0 &&
		(mx != Get_Mouse_X() || my != Get_Mouse_Y())) {
		GameActive = 0;
		return;
	}
	mx = Get_Mouse_X();
	my = Get_Mouse_Y();

	//------------------------------------------------------------------------
	// Compute the Game's CRC
	//------------------------------------------------------------------------
	Step_Ore_Digest();
	Compute_Game_CRC();
	CRC[Frame & (ARRAY_SIZE(CRC) - 1)] = GameCRC;
	PartsRing[Frame & (ARRAY_SIZE(CRC) - 1)] = GameParts;

	//------------------------------------------------------------------------
	// If we've reached the CRC print frame, do so & exit
	//------------------------------------------------------------------------
	if (Frame >= Session.TrapPrintCRC) {
		Print_CRCs(NULL, 0, CRC, ARRAY_SIZE(CRC));
		Emergency_Exit();
		exit(0);
	}

	//------------------------------------------------------------------------
	// Don't read anything the first time through (since the Queue_AI_Network
	//	routine didn't write anything the first time through); do this after the
	// CRC is computed, since we'll still need a CRC for Frame 0.
	//------------------------------------------------------------------------
	if (Frame==0 && Session.Type!=GAME_NORMAL) {
		return;
	}

	//------------------------------------------------------------------------
	// Only process every 'FrameSendRate' frames
	//------------------------------------------------------------------------
	testframe = ((Frame + (Session.FrameSendRate - 1)) /
		Session.FrameSendRate) * Session.FrameSendRate;
	if ( (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) &&
		Session.CommProtocol == COMM_PROTOCOL_MULTI_E_COMP) {
		if (Frame != testframe) {
			return;
		}
	}

	//------------------------------------------------------------------------
	// Read the DoList from disk
	//------------------------------------------------------------------------
	ok = 1;
	if (Session.RecordFile.Read (&numevents, sizeof(numevents)) ==
		sizeof(numevents)) {
		for (i = 0; i < numevents; i++) {
			if (Session.RecordFile.Read (&event, sizeof(EventClass)) ==
				sizeof(EventClass)) {
				event.IsExecuted = 0;
				DoList.push_back(event);
			}
			else {
				ok = 0;
				break;
			}
		}
	}
	else {
		ok = 0;
	}

	if (!ok) {
		GameActive = 0;
		return;
	}


	//------------------------------------------------------------------------
	// Execute the DoList; if an error occurs, bail out.
	//------------------------------------------------------------------------
	if (Session.Type == GAME_NORMAL) {
		max_houses = 1;
		base_house = PlayerPtr->Class->House;
	}
	else {
		max_houses = Session.MaxPlayers;
		base_house = HOUSE_FIRST;
	}
	if (!Execute_DoList(max_houses, base_house, NULL, NULL, NULL)) {
		GameActive = 0;
		return;
	}

	//------------------------------------------------------------------------
	// Clean out the DoList
	//------------------------------------------------------------------------
	Clean_DoList(NULL);

}	/* end of Queue_Playback */


/***************************************************************************
 * Compute_Game_CRC -- Computes a CRC value of the entire game.            *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   05/09/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Compute_Game_CRC(void)
{
	int i,j;
	InfantryClass *infp;
	UnitClass *unitp;
	BuildingClass *bldgp;
	ObjectClass *objp;

	GameCRC = 0;
	//------------------------------------------------------------------------
	// Infantry
	//------------------------------------------------------------------------
	for (i = 0; i < Infantry.Count(); i++) {
		infp = (InfantryClass *)Infantry[i];
		Add_CRC (&GameCRC, (int)infp->PositionCoord.As_Int() + (int)infp->PrimaryFacing.Current().As_Dir256());
	}

	//------------------------------------------------------------------------
	// Units
	//------------------------------------------------------------------------
	for (i = 0; i < Units.Count(); i++) {
		unitp = (UnitClass *)Units[i];
		Add_CRC (&GameCRC, (int)unitp->PositionCoord.As_Int() + (int)unitp->PrimaryFacing.Current().As_Dir256() +
			(int)unitp->SecondaryFacing.Current().As_Dir256());
	}

	//------------------------------------------------------------------------
	// Buildings
	//------------------------------------------------------------------------
	for (i = 0; i < Buildings.Count(); i++) {
		bldgp = (BuildingClass *)Buildings[i];
		Add_CRC (&GameCRC, (int)bldgp->PositionCoord.As_Int() + (int)bldgp->PrimaryFacing.Current().As_Dir256());
	}

	//------------------------------------------------------------------------
	// Map Layers
	//------------------------------------------------------------------------
	for (i = 0; i < LAYER_COUNT; i++) {
		for (j = 0; j < Map.Layer[i].Count(); j++) {
			objp = Map.Layer[i][j];
			if (objp->RTTI == RTTI_ANIM && objp->Fetch_ID() == -2) {
				continue;
			}
			Add_CRC (&GameCRC, (int)objp->PositionCoord.As_Int() + (int)objp->RTTI);
		}
	}

	//------------------------------------------------------------------------
	// Logic Layers
	//------------------------------------------------------------------------
	for (i = 0; i < Logic.Count(); i++) {
		objp = Logic[i];
		if (objp->RTTI == RTTI_ANIM && objp->Fetch_ID() == -2) {
			continue;
		}
		Add_CRC (&GameCRC, (int)objp->PositionCoord.As_Int() + (int)objp->RTTI);
	}

	//------------------------------------------------------------------------
	//	A random #
	//------------------------------------------------------------------------
	Add_CRC(&GameCRC, Scen->RandomNumber);

	// Orbital Drop keeps wave clocks, landing zones and zone holders outside the objects.
	if (Session.Type != GAME_NORMAL) {
		Add_CRC(&GameCRC, (int)GameModes::Core_CRC());
	}
	if (HouseClass::Match_Decided_Frame() >= 0) {
		Add_CRC(&GameCRC, HouseClass::Match_Decided_Frame());
	}
	if (GameModes::Is_Drop_Active()) {
		Add_CRC(&GameCRC, (int)GameModes::Drop_CRC());
	}
	if (GameModes::Is_Arena_Active()) {
		Add_CRC(&GameCRC, (int)GameModes::Arena_CRC());
	}
	if (GameModes::Is_Timed_Active()) {
		Add_CRC(&GameCRC, (int)GameModes::Timed_CRC());
	}
	if (StartDelivery::Has_State()) {
		Add_CRC(&GameCRC, (int)StartDelivery::CRC());
	}
	if (unsigned const flare_crc = Flare::CRC(); flare_crc != 1u) {
		Add_CRC(&GameCRC, (int)flare_crc);
	}
	if (Horde::Is_Active()) {
		Add_CRC(&GameCRC, (int)Horde::CRC());
	}
	if (MusicalChairs::Is_Active()) {
		Add_CRC(&GameCRC, (int)MusicalChairs::CRC());
	}
	if (Tacitus::Is_Active()) {
		Add_CRC(&GameCRC, (int)Tacitus::CRC());
	}
	if (!KamikazeTracker::Is_Empty()) {
		CRCEngine kamikaze_crc;
		KamikazeTracker::Compute_CRC(kamikaze_crc);
		Add_CRC(&GameCRC, (int)kamikaze_crc());
	}
	// Sole Survivor's shrinking zone: the boundary, the clocks and every object's time outside. Nothing in any other match.
	if (ZoneMode::Is_Active()) {
		Add_CRC(&GameCRC, (int)ZoneMode::CRC());
	}
	// The computer houses' memory and seat values (aimemory.h); a match without either keeps its CRC as before.
	if (unsigned const memory = AIMemory::Digest()) {
		Add_CRC(&GameCRC, memory);
	}

	// Queued wall plans and placements waiting for units (buildplan.h); none queued leaves the CRC as before.
	if (BuildPlan::Is_Active()) {
		Add_CRC(&GameCRC, BuildPlan::CRC());
	}

	// The map sorted for the animals' habitats (habitatmap.h); no type with Habitat= leaves the CRC as before.
	if (unsigned const habitats = Habitat::CRC()) {
		Add_CRC(&GameCRC, habitats);
	}
	if (unsigned const animals = Wildlife::CRC()) {
		Add_CRC(&GameCRC, animals);
	}
	if (unsigned const urban = UrbanDirector::CRC()) {
		Add_CRC(&GameCRC, urban);
	}
	if (unsigned const trains = RailTraffic::CRC()) {
		Add_CRC(&GameCRC, trains);
	}
	if (unsigned const crowds = SimCrowd::CRC()) {
		Add_CRC(&GameCRC, crowds);
	}
	if (unsigned const road = RoadTraffic::CRC()) {
		Add_CRC(&GameCRC, road);
	}

	// Command counts (cmdstats.h); none counted leaves the CRC as before.
	if (unsigned const commands = CommandStats::CRC()) {
		Add_CRC(&GameCRC, commands);
	}

	// Cheats (cheats.h); a match that never used one keeps its CRC as before.
	if (Cheats::Match_Unrated()) {
		Add_CRC(&GameCRC, Cheats::CRC());
	}

	//------------------------------------------------------------------------
	// Credits, stored Tiberium, power and the map's Tiberium. Only fields the simulation
	// owns: nothing displayed (VisibleCredits) and nothing read through the local player.
	//------------------------------------------------------------------------
	GameParts.Value[SyncParts::UNITS] = GameCRC;
	unsigned int credits = SyncParts::SEED;
	unsigned int power = SyncParts::SEED;
	for (i = 0; i < Houses.Count(); i++) {
		HouseClass const * housep = Houses[i];
		if (housep == NULL) {
			continue;
		}
		credits = SyncParts::Mix(credits, (unsigned int)i);
		credits = SyncParts::Mix(credits, (unsigned int)housep->Credits);
		for (int slot = 0; slot < 4; slot++) {
			credits = SyncParts::Mix(credits, (unsigned int)housep->Tiberium.Get_Amount(slot));
		}
		for (int slot = 4; slot < Tiberiums.Count(); slot++) {
			credits = SyncParts::Mix(credits, (unsigned int)housep->Tiberium.Get_Amount(slot));
		}
		power = SyncParts::Mix(power, (unsigned int)i);
		power = SyncParts::Mix(power, (unsigned int)housep->Power);
		power = SyncParts::Mix(power, (unsigned int)housep->Drain);
	}
	GameParts.Value[SyncParts::CREDITS] = credits;
	GameParts.Value[SyncParts::POWER] = power;
	GameParts.Value[SyncParts::ORE] = OreMap.Value();
	GameCRC = GameParts.Combined();

}	/* end of Compute_Game_CRC */


/// <summary>
/// Brings the map's Tiberium digest up to this frame: one slice of the map per frame (1/64 of its cells),
/// all of it after a reset. Every machine steps it at the same point of the same frame.
/// </summary>
static void Step_Ore_Digest(void)
{
	// The digest depends on the side it numbers the cells by: the old one on every map that fits it, else the map's own.
	int const side = std::max(MapBounds::SMALL_SIDE, Map.Cell_Extent());
	OreMap.Step(Frame, side * side, [side](int index) -> unsigned int {
		Cell const cell(index % side, index / side);
		if (!Map.Is_Valid(cell)) {
			return(0);
		}
		CellClass const & cellptr = Map[cell];
		// The overlay's variety is only a choice of picture; the type of Tiberium and its stage are what the game plays by.
		if (cellptr.Overlay == OVERLAY_NONE || !OverlayTypes[cellptr.Overlay]->IsTiberium) {
			return(0);
		}
		return(SyncParts::OreDigest::Pack((int)Which_Tiberium_Type(cellptr.Overlay), cellptr.OverlayData));
	});
}


/// <summary>
/// Forgets the map's Tiberium digest so the next frame computes all of it; called when a match or a load starts.
/// </summary>
void Queue_Reset_Sync_Parts(void)
{
	OreMap.Reset();
	GameParts = SyncParts::Digests();
	for (SyncParts::Digests & parts : PartsRing) {
		parts = SyncParts::Digests();
	}
}


/// <summary>
/// Fetches the part digests this machine computed for a frame still held in the ring (the last 256 frames).
/// </summary>
bool Queue_Frame_Parts(int frame, SyncParts::Digests & out)
{
	if (frame < 0 || frame > Frame || Frame - frame >= (int)ARRAY_SIZE(CRC)) {
		return(false);
	}
	out = PartsRing[frame & (ARRAY_SIZE(CRC) - 1)];
	return(true);
}


/// <summary>
/// Soak harness logging ([Benchmark] FrameChecksum): one SIMCRC line per simulated frame, written from the
/// lockstep queue right after the frame's checksum is stored, so it is the very value that is exchanged and
/// compared, taken at the same point of the frame on every machine and whether or not the window is drawn.
/// It holds the simulation only: no image, no local state. Every line goes straight to the file.
/// </summary>
static void Log_Sim_Frame_Checksum(void)
{
	static int last_frame = -1;
	if (!Spawner_Frame_Checksum() || Frame == last_frame) {
		return;
	}
	last_frame = Frame;

	unsigned sim = 0;
	for (int index = 0; index < Logic.Count(); index++) {
		ObjectClass const * object = Logic[index];
		sim = sim * 31u + static_cast<unsigned>(object->PositionCoord.As_Int()) + static_cast<unsigned>(object->RTTI);
	}
	Random2Class generator = Scen->RandomNumber;
	DebugString("SIMCRC frame=%u game=%08x sim=%08x objs=%d rng=%08x units=%08x credits=%08x power=%08x ore=%08x ai=%08x\n", static_cast<unsigned>(Frame), GameCRC, sim,
		Logic.Count(), static_cast<unsigned>(generator()), GameParts.Value[SyncParts::UNITS], GameParts.Value[SyncParts::CREDITS],
		GameParts.Value[SyncParts::POWER], GameParts.Value[SyncParts::ORE], AIMemory::Last_Digest());

	if (Frame % 100 == 0) {
		Net_Bundle_Log("frame");
	}
}


/// <summary>
/// Computes the checksum the lockstep queue compares between players, for diagnostics.
/// </summary>
/// <returns>Returns the checksum of the game as it stands; the value the queue holds for the
/// current frame and the scenario's random number generator are left as they were.</returns>
unsigned int Queue_Game_CRC_Snapshot(void)
{
	unsigned int const held = GameCRC;
	// The parts travel with GameCRC in the next frame-sync event, so they are put back with it.
	SyncParts::Digests const held_parts = GameParts;
	// The checksum draws a number from the scenario generator, so a diagnostic call must put it back.
	Random2Class const generator = Scen->RandomNumber;
	Compute_Game_CRC();
	Scen->RandomNumber = generator;
	unsigned int const crc = GameCRC;
	GameCRC = held;
	GameParts = held_parts;
	return(crc);
}


/// <summary>
/// Describes what the game checksum is made of, for the frame-checksum log: one hash of the infantry, units and
/// buildings (places and facings), one of the map layers, how many objects each layer holds, the four parts the
/// game checksum is combined from, the generator's next number and an order-free hash of the logic objects. The
/// game is left as it was.
/// </summary>
void Queue_Game_CRC_Parts(char * out, unsigned size)
{
	unsigned int movers = 0;
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass const * infp = (InfantryClass const *)Infantry[i];
		Add_CRC(&movers, (int)infp->PositionCoord.As_Int() + (int)infp->PrimaryFacing.Current().As_Dir256());
	}
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * unitp = (UnitClass const *)Units[i];
		Add_CRC(&movers, (int)unitp->PositionCoord.As_Int() + (int)unitp->PrimaryFacing.Current().As_Dir256() + (int)unitp->SecondaryFacing.Current().As_Dir256());
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * bldgp = (BuildingClass const *)Buildings[i];
		Add_CRC(&movers, (int)bldgp->PositionCoord.As_Int() + (int)bldgp->PrimaryFacing.Current().As_Dir256());
	}
	unsigned int layers = 0;
	char counts[64] = "";
	for (int i = 0; i < LAYER_COUNT; i++) {
		for (int j = 0; j < Map.Layer[i].Count(); j++) {
			ObjectClass const * objp = Map.Layer[i][j];
			if (objp->RTTI == RTTI_ANIM && objp->Fetch_ID() == -2) {
				continue;
			}
			Add_CRC(&layers, (int)objp->PositionCoord.As_Int() + (int)objp->RTTI);
		}
		size_t const used = strlen(counts);
		snprintf(counts + used, sizeof(counts) - used, "%s%d", i == 0 ? "" : "/", Map.Layer[i].Count());
	}
	unsigned int const held = GameCRC;
	SyncParts::Digests const held_parts = GameParts;
	Random2Class const generator = Scen->RandomNumber;
	Compute_Game_CRC();
	SyncParts::Digests const parts = GameParts;
	Scen->RandomNumber = generator;
	GameCRC = held;
	GameParts = held_parts;
	Random2Class copy = Scen->RandomNumber;
	unsigned int const rng = static_cast<unsigned int>(copy());
	unsigned int logic = 0;
	for (int i = 0; i < Logic.Count(); i++) {
		ObjectClass const * objp = Logic[i];
		logic += SyncParts::Mix(SyncParts::SEED, static_cast<unsigned int>(objp->PositionCoord.As_Int()) * 31u + static_cast<unsigned int>(objp->RTTI));
	}
	snprintf(out, size, "movers=%08x layers=%08x lc=%s units=%08x credits=%08x power=%08x ore=%08x rng=%08x logicset=%08x", movers, layers, counts,
		parts.Value[SyncParts::UNITS], parts.Value[SyncParts::CREDITS], parts.Value[SyncParts::POWER], parts.Value[SyncParts::ORE], rng, logic);
}


/***************************************************************************
 * Add_CRC -- Adds a value to a CRC                                        *
 *                                                                         *
 * INPUT:                                                                  *
 *      crc      ptr to crc                                                *
 *      val      value to add                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none                                                               *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   05/09/1995 BRR : Created.                                             *
 *=========================================================================*/
void Add_CRC(unsigned int *crc, unsigned int val)
{
	int hibit;

	if ( (*crc) & 0x80000000) {
		hibit = 1;
	}
	else {
		hibit = 0;
	}

	(*crc) <<= 1;
	(*crc) += val;
	(*crc) += hibit;

}	/* end of Add_CRC */


/***************************************************************************
 * Init_Queue_Mono -- inits mono display                                   *
 *                                                                         *
 * This routine steals control of the mono screen away from the rest of    *
 * the engine, by setting the global IsMono; if IsMono is set, the other   *
 * routines in this module turn off the Mono display when they're done     *
 * with it, so the rest of the engine won't over-write what we're writing. *
 *                                                                         *
 * INPUT:                                                                  *
 *      net      ptr to connection manager                                 *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Init_Queue_Mono(ConnManClass *net)
{
#ifdef _DEBUG
	//------------------------------------------------------------------------
	// Set 'IsMono' so we can steal the mono screen from the engine
	//------------------------------------------------------------------------
	if ((Frame==0 || Session.LoadGame) && MonoClass::Is_Enabled()) {
		IsMono = true;
	}

	//------------------------------------------------------------------------
	// Enable mono output for our stuff; we must Disable it before we return
	// control to the engine.
	//------------------------------------------------------------------------
	if (IsMono)
		MonoClass::Enable();

	if (net->Num_Connections() > 0) {
		//.....................................................................
		// Network mono debugging screen
		//.....................................................................
		if (NetMonoMode==0) {
			if (Frame==0 || Session.LoadGame || NewMonoMode) {
				net->Configure_Debug (0, sizeof (CommHeaderType),
					size_of(EventClass, Type), (char **)EventClass::EventNames, 0, 27);
				net->Mono_Debug_Print (0,1);
				NewMonoMode = 0;
			}
			else {
				net->Mono_Debug_Print (0,0);
			}
		}
		//.....................................................................
		// Flow control debugging output
		//.....................................................................
		else {
			if (NewMonoMode) {
				Mono_Clear_Screen();
				Mono_Printf("                         Queue AI:\n");	// flowcount[0]
				Mono_Printf("                Build Packet Loop:\n");	// flowcount[1]
				Mono_Printf("                       Frame Sync:\n");	// flowcount[2]
				Mono_Printf("                Frame Sync Resend:\n");	// flowcount[3]
				Mono_Printf("               Frame Sync Timeout:\n");	// flowcount[4]
				Mono_Printf("           Frame Sync New Message:\n");	// flowcount[5]
				Mono_Printf("                 DoList Execution:\n");	// flowcount[6]
				Mono_Printf("                  DoList Cleaning:\n");	// flowcount[7]
				Mono_Printf("\n");
				Mono_Printf("                            Frame:\n");
				Mono_Printf("                 Session.MaxAhead:\n");
				Mono_Printf("                       their_recv:\n");
				Mono_Printf("                       their_sent:\n");
				Mono_Printf("                          my_sent:\n");
				NewMonoMode = 0;
			}
		}
	}
#else
	net = net;
#endif
}	// end of Init_Queue_Mono


/***************************************************************************
 * Update_Queue_Mono -- updates mono display                               *
 *                                                                         *
 * INPUT:                                                                  *
 *      net            ptr to connection manager                           *
 *      flow_index      index # for flow-count updates                     *
 *                     -1: display                                         *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Update_Queue_Mono(ConnManClass *net, int flow_index)
{
#ifdef _DEBUG
	static int flowcount[20] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};

	//------------------------------------------------------------------------
	// If 'NetMonoMode' is 1, display flowcount info
	//------------------------------------------------------------------------
	if (NetMonoMode==1) {
		if (flow_index >= 0 && flow_index < 20) {
			Mono_Set_Cursor(35,flow_index);
			flowcount[flow_index]++;
			Mono_Printf("%d",flowcount[flow_index]);
		}
	}
	//------------------------------------------------------------------------
	// Otherwise, display the connection debug screen
	//------------------------------------------------------------------------
	else {
		net->Mono_Debug_Print (0,0);
	}

#else
	flow_index = flow_index;
	net = net;
#endif

}	// end of Update_Queue_Mono


/***************************************************************************
 * Print_Framesync_Values -- displays frame-sync variables                 *
 *                                                                         *
 * INPUT:                                                                  *
 *      curframe               current game Frame #                        *
 *      max_ahead            max-ahead value                               *
 *      num_connections      # connections                                 *
 *      their_recv            # commands I've received from my connections *
 *      their_sent            # commands each connection claims to have sent*
 *      my_sent               # commands I've sent                         *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/21/1995 BRR : Created.                                             *
 *=========================================================================*/
static void Print_Framesync_Values(int curframe, unsigned int max_ahead,
	int num_connections, FrameSyncStruct *their, unsigned short my_sent)
{
#ifdef _DEBUG
	int i;

	if (NetMonoMode==1) {
		Mono_Set_Cursor(35,9);
		Mono_Printf("%d",curframe);

		Mono_Set_Cursor(35,10);
		Mono_Printf("%d",max_ahead);

		for (i = 0; i < num_connections; i++) {
			Mono_Set_Cursor(35 + i*5,11);
//			Mono_Printf("%4d",(int)their_recv[i]);
		}

		for (i = 0; i < num_connections; i++) {
			Mono_Set_Cursor(35 + i*5,12);
//			Mono_Printf("%4d",(int)their_sent[i]);
		}

		Mono_Set_Cursor(35,13);
		Mono_Printf("%4d",(int)my_sent);
	}
#else
	curframe = curframe;
	max_ahead = max_ahead;
	num_connections = num_connections;
	their = their;
	my_sent = my_sent;
#endif
}	// end of Print_Framesync_Values


/***************************************************************************
 * Dump_Packet_Too_Late_Stuff -- Dumps a debug file to disk                *
 *                                                                         *
 * INPUT:                                                                  *
 *      event      ptr to event to print                                   *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/28/1996 BRR : Created.                                             *
 *=========================================================================*/
void Dump_Packet_Too_Late_Stuff(EventClass *event)
{
	DebugString("Packet received too late!\n");
	DebugString("--------- Event data: -------------------\n");
	DebugString("Type:       %s\n",EventClass::EventNames[event->Type]);
	DebugString("Frame:      %d\n",event->Frame);
	DebugString("ID:         %d\n",event->ID);
	DebugString("MaxAhead=%d\n",Session.MaxAhead);
	DebugString("Frame=%d\n",Frame);
	DebugString("FrameSendRate=%d\n", Session.FrameSendRate);
}



/*************************** end of queue.cpp ******************************/
