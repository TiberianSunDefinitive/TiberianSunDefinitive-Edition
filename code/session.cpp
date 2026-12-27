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

/* $Header: /counterstrike/SESSION.CPP 3     3/10/97 6:23p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SESSION.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Bill R. Randolph                                             *
 *                                                                                             *
 *                   Start Date : 11/30/95                                                     *
 *                                                                                             *
 *                  Last Update : September 10, 1996 [JLB]                                     *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   SessionClass::SessionClass -- Constructor                                                 *
 *   SessionClass::~SessionClass -- Destructor                                                 *
 *   SessionClass::One_Time -- one-time initializations                                        *
 *   SessionClass::Init -- Initializes all values                                              *
 *   SessionClass::Create_Connections -- forms connections to other players                    *
 *   SessionClass::Am_I_Master -- tells if the local system is the "master"                    *
 *   SessionClass::Save -- Saves this class to a file                                          *
 *   SessionClass::Load -- Loads this class from a file                                        *
 *   SessionClass::Read_MultiPlayer_Settings -- reads settings from INI                        *
 *   SessionClass::Write_MultiPlayer_Settings -- writes settings to INI                        *
 *   SessionClass::Read_Scenario_Descriptions -- reads scen. descriptions                      *
 *   SessionClass::Free_Scenario_Descriptions -- frees scen. descriptions                      *
 *   SessionClass::Trap_Object -- searches for an object, for debugging                        *
 *   SessionClass::Compute_Unique_ID -- computes unique local ID number                        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "session.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rules.h"
#include "_theater.h"
#include "addon.h"
#include "ccini.h"
#include "ccmapini.h"
#include "profile.h"
#include "conquer.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "gamedirs.h"		// for Search_Files.
#include "gamemode.h"
#include "globals.h"
#include "ipxmgr.h"
#include "language/language.h"
#include "msgloop.h"
#include "playercolors.h"
#include "netglobal.h"
#include "progress.h"
#include "queue.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "sendfile.h"
#include "mapdigest.h"
#include "scheme.h"
#include "spawner.h"
#include "spawnhouse.h"
#include "special.h"
#include "stats.h"
#include "xstraw.h"

#include <algorithm>
#include <ctime> // for station ID computation
#include <dos.h> // for station ID computation
#include <map>
#include <string>


/***************************** Globals *************************************/
/*---------------------------------------------------------------------------
Min & Max unit count values; index0 = bases OFF, index1 = bases ON
---------------------------------------------------------------------------*/
int SessionClass::CountMin[2] = {1,1};
int SessionClass::CountMax[2] = {50,10};

//---------------------------------------------------------------------------
// This is a list of all the names of the multiplayer scenarios
//---------------------------------------------------------------------------
char SessionClass::Descriptions[100][40];

#if _DEBUG

//---------------------------------------------------------------------------
// These values are used purely for the Mono debug display.  They show the
// names of the Global Channel packet types, and the event types.
//---------------------------------------------------------------------------
char const * SessionClass::GlobalPacketNames[] = {
	"NET_QUERY_GAME",
	"NET_ANSWER_GAME",
	"NET_QUERY_PLAYER",
	"NET_ANSWER_PLAYER",
	"NET_CHAT_ANNOUNCE",
	"NET_CHAT_REQUEST",
	"NET_QUERY_JOIN",
	"NET_CONFIRM_JOIN",
	"NET_REJECT_JOIN",
	"NET_GAME_OPTIONS",
	"NET_SIGN_OFF",
	"NET_GO",
	"NET_MESSAGE",
	"NET_PING",
	"NET_LOADGAME",
	"NET_PROGRESS_REPORT",
	"NET_REQ_SCENARIO",
	"NET_FILE_INFO",
	"NET_FILE_CHUNK",
	"NET_READY_TO_GO",
	"NET_NO_SCENARIO",
	"NET_FILE_INFO_ACK",
	"NET_PUB_GAMEOPT",
	"NET_PRIV_GAMEOPT",
	"NET_PREVIEW_MODE",
	"NET_PREVIEW_ACK",
	"NET_REQ_PREVIEW",
	"NET_PROPOSE_KICK",
	"NET_MOVIE_SKIP",
};

#endif

/***************************************************************************
 * SessionClass::SessionClass -- Constructor                               *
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
 *   11/30/1995 BRR : Created.                                             *
 *=========================================================================*/
SessionClass::SessionClass(void)
{
	Type = GAME_NORMAL;
	IsWDT = false;
	WDTTerritory = 0;
	CommProtocol = DEFAULT_COMM_PROTOCOL;

	Options.ScenarioIndex = 0;
	Options.Bases = false;
	Options.Credits = 0;
	//Options.Tiberium = 0;
	Options.BridgeDestruction = 0;
	Options.Goodies = 0;
	Options.Ghosts = 0;
	Options.UnitCount = 0;
	Options.ShortGame = 0;
	Options.GameSpeed = 0;
	Options.CrapEngineers = 0;

	Options.AlliesAllowed=0;
	Options.HarvTruce=0;
	Options.CTF=0;
	Options.FogOfWar=false;
	Options.Shroud=true;
	Options.Weather=true;
	Options.IonStorms = -1;
	Options.SupportPowers=true;
	Options.MultipleQueues=true;
	Options.ShrinkingZone=true;
	Options.FriendlyFire=true;
	Options.SharedCredits=false;
	Options.BuildOffAlly=false;
	Options.AmbientTrains=true;
	Options.UrbanCivilians=true;
	Options.MCVRedeploy=false;
	Options.CoachMode = false;
	Options.AITakeover = true;
	Options.AllowMCV = true;
	Options.AllowSuperweapons = true;
	Options.AIDifficulty = DIFF_NORMAL;
	Options.AIStyle = 0;
	Options.Ruleset = 0;
	Options.GameMode = 0;
	Options.TimeLimit = -1;
	Options.HordeSetup = -1;

	UniqueID = 0;

	Handle[0] = 0;
	PrefColor = 0;
	ColorIdx = 0;
	House = HOUSE_FIRST;
	Observe = false;

	ObiWan = 0;
	AIOnly = false;
	Solo = 0;
	CampaignDifficulty = DIFF_NORMAL;
	CampaignCDifficulty = DIFF_NORMAL;

	MasterPlayerID = -1;
	memset(MasterPlayerName, 0, sizeof(MasterPlayerName));

	SquadAlliances = false;
	SawGameCompletion = false;
	OutOfSync = false;

	MaxPlayers = MAX_PLAYERS;
	NumPlayers = 0;

	FrameSendRate = DEFAULT_FRAME_SEND_RATE;

	MaxAhead = FrameSendRate * 3;
	MaxMaxAhead = MaxAhead;

	ConnTimeout = 60 * TIMER_SECOND;
	ReconnectTimeout = 40 * TIMER_SECOND;
	LoadReports = 0;

	memset(ConnectionStats, 0, sizeof(ConnectionStats));

	PrecalcMaxAhead = 0;
	PrecalcDesiredFrameRate = 0;

	ShowInternetDebug = false;

	LoadGame = 0;
	EmergencySave = 0;

	MessageScope = ChatScopeType::Everyone;
	MessageTarget = -1;
	LastMessage[0] = 0;

	RecordFile.Set_Name("RECORD.BIN");  // always uses this name
	Record= 0;                          // set via command line
	Play = 0;                           // set via command line
	Attract = 0;                        // set via command line

	NetStealth = 0;
	NetOpen = 0;
	PlayMovies = false;
	SkipScoreScreen = false;
	LoadScreen[0] = '\0';
	LoadScreenX = 0;
	LoadScreenY = 0;
	DifficultyName[0] = '\0';
	GameName[0] = 0;
	GProductID = 0;
	Suspended = 0;

	LatencyFudge = 1;

	MetaSize = MAX_IPX_PACKET_SIZE;

	PlayerIsGDI = true;

	memset(KickVoteCount, 0, sizeof(KickVoteCount));
	memset(KickVoteWho, -1, sizeof(KickVoteWho));

	TrapFrame = 0x7fffffff;     // frame to start trapping object values at
	TrapObjType = RTTI_NONE;    // type of object to trap
	TrapObject.Ptr.All = NULL;  // ptr to object being trapped
	TrapCoord = COORD_NONE;     // COORDINATE of object to trap
	TrapTarget.Invalidate();    // TARGET value of object to trap
	TrapCell = NULL;            // for trapping a cell
	TrapCheckHeap = 0;          // start checking the Heap
	TrapPrintCRC = 0;           // output CRC file
	ForceDesyncFrame = -1;      // deliberate checksum mismatch, disarmed
}	// end of SessionClass


/***************************************************************************
 * SessionClass::~SessionClass -- Destructor                               *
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
 *   11/30/1995 BRR : Created.                                             *
 *=========================================================================*/
SessionClass::~SessionClass(void)
{
}	// end of ~SessionClass


/***************************************************************************
 * SessionClass::One_Time -- one-time initializations                      *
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
 *   12/01/1995 BRR : Created.                                             *
 *=========================================================================*/
void SessionClass::One_Time(void)
{
	//Read_MultiPlayer_Settings();

	// A client-launched game names its scenario outright and never shows the map list.
	if (!Spawner_Is_Requested()) {
		Read_Scenario_Descriptions();
	}

	UniqueID = Compute_Unique_ID();
	DebugString("Session one time init. UniqueID is %08x\n", UniqueID);
}	// end of One_Time


/***************************************************************************
 * SessionClass::Init -- Initializes all values                            *
 *                                                                         *
 * This function should be called for every new game played; it only sets  *
 * those variables that should be set for a new game.                      *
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
 *   11/30/1995 BRR : Created.                                             *
 *=========================================================================*/
void SessionClass::Init(void)
{

}	// end of Init


/***************************************************************************
 * SessionClass::Create_Connections -- forms connections to other players  *
 *                                                                         *
 * This routine uses the contents of the Players vector, combined with     *
 * that of the Houses array, to create connections to each other player.   *
 * It is assumed that 'Players' contains all the other players to connect  *
 * to, and that the HouseClass's have been filled in with players' data.   *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      1 = success, 0 = failure                                           *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   11/30/1995 BRR : Created.                                             *
 *=========================================================================*/
int SessionClass::Create_Connections(void)
{
	int i;

	DebugString("Entering Create_Connections\n");


	if (Session.Type != GAME_IPX && Session.Type != GAME_INTERNET) {
		return(0);
	}

	// Only a launch file names a host; in any other match the lowest seat leads, whoever led the one before.
	if (!Spawner_Is_Active()) {
		Adopt_Master(-1, "");
	}

	//------------------------------------------------------------------------
	// Loop through all entries in 'Players'
	//------------------------------------------------------------------------
	for (i = 0; i < Players.Count(); i++) {
		DebugString("Player %d, Name: %s, ID %d\n", i, Players[i]->Name, Players[i]->Player.ID);

		//.....................................................................
		// Make sure the name matches before creating the connection
		//.....................................................................
		if (!stricmp(Players[i]->Name,
			Houses[Players[i]->Player.ID]->IniName)) {

			if (stricmp(Players[i]->Name, MasterPlayerName) == 0) {
				MasterPlayerID = Players[i]->Player.ID;
			}

			Houses[Players[i]->Player.ID]->SquadID = Players[i]->Player.SquadID;

			unsigned int ip = ntohl(Session.Players[i]->Address.Get_IP());

			DebugString("House[%d] IP = %X  Clan=%d\n",Players[i]->Player.ID, ip, Players[i]->Player.SquadID);

			Houses[Players[i]->Player.ID]->IPAddress = ip;
			Houses[Players[i]->Player.ID]->LostConnection = false;

			// To avoid connecting to myself, skip the 1st entry.
			if (i > 0) {
				Ipx.Create_Connection((int)Players[i]->Player.ID, Players[i]->Name,
					&(Players[i]->Address) );
				Players[i]->Player.ProcessTime = -1;
			}
		} else {
			return(0);
		}
	}

	DebugString("Leaving Create_Connections\n");

	return(1);

}	// end of Create_Connections


/***************************************************************************
 * SessionClass::Am_I_Master -- tells if the local system is the "master"  *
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
 *   11/29/1995 BRR : Created.                                             *
 *=========================================================================*/
bool SessionClass::Am_I_Master(void)
{
	return(PlayerPtr != NULL && PlayerPtr->HeapID == Master_Player_ID());

}	// end of Am_I_Master


/// <summary>
/// Returns the house that decides for the match: the announced host while it still holds a
/// seat, else the lowest seated house. The timing events, the out-of-sync dialog and an
/// in-game load all answer to this one master, and every machine names the same one.
/// </summary>
int SessionClass::Master_Player_ID(void) const
{
	int lowest = -1;
	for (int index = 0; index < Players.Count(); index++) {
		if (Players[index] == NULL) {
			continue;
		}
		int house = Players[index]->Player.ID;
		if (MasterPlayerID >= 0 && house == MasterPlayerID) {
			return(MasterPlayerID);
		}
		if (house >= 0 && (lowest < 0 || house < lowest)) {
			lowest = house;
		}
	}
	return(lowest);
}


/// <summary>
/// Tells every seat that this machine is the host. Sent once the connections exist and again
/// after an in-place load, for the seats whose launch file does not name the host.
/// </summary>
void SessionClass::Announce_Master(void)
{
	if (Players.Count() == 0) {
		return;
	}

	Adopt_Master(Players[0]->Player.ID, Players[0]->Name);

	GlobalPacketType packet;
	NetGlobal::Initialize_Packet(packet, NET_HOST_ANNOUNCE);
	std::snprintf(packet.Name, sizeof(packet.Name), "%s", Players[0]->Name);

	for (int index = 1; index < Players.Count(); index++) {
		Ipx.Send_Global_Message(&packet, sizeof(packet), 1, &Players[index]->Address);
		Ipx.Service();
	}
}


void SessionClass::Adopt_Master(int house, char const * name)
{
	MasterPlayerID = house;
	std::snprintf(MasterPlayerName, sizeof(MasterPlayerName), "%s", name != NULL ? name : "");
}


/*
**	The rules a player last set up for a game they host (and for skirmish), kept with the player
**	so the next game starts the way the last one was left. They sit in the shared settings, in
**	their own section, and follow the profile from there. A game that was set up by somebody
**	else (a spawned match, a world domination territory, a recording) never reads or writes them.
*/
static bool Host_Rules_Apply(SessionClass const & session)
{
	return(!session.IsWDT && !session.Play && !Spawner_Is_Active());
}


static void Load_Host_Rules(SessionClass & session)
{
	// Set before anything can return, so a ruleset left over from a loaded save never reaches a new match.
	session.Options.Ruleset = RULESET_DEFINITIVE;

	if (!Host_Rules_Apply(session) || !ConfigINI.Is_Present("HostGame")) {
		return;
	}

	auto flag = [](char const * key, bool & value) {value = ConfigINI.Get_Bool("HostGame", key, value);};
	auto number = [](char const * key, int & value, int low, int high) {value = std::clamp(ConfigINI.Get_Int("HostGame", key, value), low, high);};

	number("Credits", session.Options.Credits, 0, 100000);
	number("Units", session.Options.UnitCount, 0, 100);
	number("AIPlayers", session.Options.AIPlayers, 0, 7);
	number("Speed", session.Options.GameSpeed, 0, 6);
	number("AIStyle", session.Options.AIStyle, 0, 16);

	// The mode is kept by name, so a reordered mode list falls back to the default. A stored Ruleset is not read.
	char named[32];
	ConfigINI.Get_String("HostGame", "Mode", GameModes::At(session.Options.GameMode).ID, named, sizeof(named));
	session.Options.GameMode = std::max(0, GameModes::Find(named));

	int level = (int)session.Options.AIDifficulty;
	number("AILevel", level, 0, 2);
	session.Options.AIDifficulty = (DiffType)level;
	BuildLevel = std::clamp(ConfigINI.Get_Int("HostGame", "Tech", BuildLevel), 1, MPLAYER_BUILD_LEVEL_MAX);

	flag("Bases", session.Options.Bases);
	flag("Crates", session.Options.Goodies);
	flag("ShortGame", session.Options.ShortGame);
	flag("MultiEngineer", session.Options.CrapEngineers);
	flag("Ghosts", session.Options.Ghosts);
	flag("Allies", session.Options.AlliesAllowed);
	flag("HarvesterTruce", session.Options.HarvTruce);
	flag("CaptureTheFlag", session.Options.CTF);
	flag("Fog", session.Options.FogOfWar);
	flag("Shroud", session.Options.Shroud);
	flag("Weather", session.Options.Weather);
	flag("SupportPowers", session.Options.SupportPowers);
	flag("MultipleQueues", session.Options.MultipleQueues);
	flag("FriendlyFire", session.Options.FriendlyFire);
	flag("SharedCredits", session.Options.SharedCredits);
	flag("AmbientTrains", session.Options.AmbientTrains);
	flag("UrbanCivilians", session.Options.UrbanCivilians);
	flag("MCVRedeploy", session.Options.MCVRedeploy);
	flag("Bridges", session.Options.BridgeDestruction);
	flag("CoachMode", session.Options.CoachMode);
	flag("AITakeover", session.Options.AITakeover);
}


static void Store_Host_Rules(SessionClass const & session)
{
	if (!Host_Rules_Apply(session)) {
		return;
	}

	ConfigINI.Put_Int("HostGame", "Credits", session.Options.Credits);
	ConfigINI.Put_Int("HostGame", "Units", session.Options.UnitCount);
	ConfigINI.Put_Int("HostGame", "AIPlayers", session.Options.AIPlayers);
	ConfigINI.Put_Int("HostGame", "Speed", session.Options.GameSpeed);
	ConfigINI.Put_Int("HostGame", "AIStyle", session.Options.AIStyle);
	ConfigINI.Put_String("HostGame", "Ruleset", Rulesets::ID(RULESET_DEFINITIVE));
	ConfigINI.Put_String("HostGame", "Mode", GameModes::At(session.Options.GameMode).ID);
	ConfigINI.Put_Int("HostGame", "AILevel", (int)session.Options.AIDifficulty);
	ConfigINI.Put_Int("HostGame", "Tech", BuildLevel);

	ConfigINI.Put_Bool("HostGame", "Bases", session.Options.Bases);
	ConfigINI.Put_Bool("HostGame", "Crates", session.Options.Goodies);
	ConfigINI.Put_Bool("HostGame", "ShortGame", session.Options.ShortGame);
	ConfigINI.Put_Bool("HostGame", "MultiEngineer", session.Options.CrapEngineers);
	ConfigINI.Put_Bool("HostGame", "Ghosts", session.Options.Ghosts);
	ConfigINI.Put_Bool("HostGame", "Allies", session.Options.AlliesAllowed);
	ConfigINI.Put_Bool("HostGame", "HarvesterTruce", session.Options.HarvTruce);
	ConfigINI.Put_Bool("HostGame", "CaptureTheFlag", session.Options.CTF);
	ConfigINI.Put_Bool("HostGame", "Fog", session.Options.FogOfWar);
	ConfigINI.Put_Bool("HostGame", "Shroud", session.Options.Shroud);
	ConfigINI.Put_Bool("HostGame", "Weather", session.Options.Weather);
	ConfigINI.Put_Bool("HostGame", "SupportPowers", session.Options.SupportPowers);
	ConfigINI.Put_Bool("HostGame", "MultipleQueues", session.Options.MultipleQueues);
	ConfigINI.Put_Bool("HostGame", "FriendlyFire", session.Options.FriendlyFire);
	ConfigINI.Put_Bool("HostGame", "SharedCredits", session.Options.SharedCredits);
	ConfigINI.Put_Bool("HostGame", "AmbientTrains", session.Options.AmbientTrains);
	ConfigINI.Put_Bool("HostGame", "UrbanCivilians", session.Options.UrbanCivilians);
	ConfigINI.Put_Bool("HostGame", "MCVRedeploy", session.Options.MCVRedeploy);
	ConfigINI.Put_Bool("HostGame", "Bridges", session.Options.BridgeDestruction);
	ConfigINI.Put_Bool("HostGame", "CoachMode", session.Options.CoachMode);
	ConfigINI.Put_Bool("HostGame", "AITakeover", session.Options.AITakeover);
}


/***************************************************************************
 * SessionClass::Read_MultiPlayer_Settings -- reads settings INI           *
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
 *   02/14/1995 BR : Created.                                              *
 *=========================================================================*/
void SessionClass::Read_MultiPlayer_Settings(void)
{
	char buf[128];          // buffer for parsing INI entry

	Rule->Do_HouseTypes(*RuleINI);

	// Get the player's last-used Handle
	ConfigINI.Get_String("MultiPlayer", "Handle", Fetch_String(TXT_NONAME), Handle, sizeof(Handle));

	// Get the player's last-used Color
	PrefColor = ConfigINI.Get_Int("MultiPlayer", "Color", 0);
	if (!PlayerColors::Is_Valid(PrefColor)) {
		PrefColor = 0;
	}

	if (!Session.IsWDT) {
		int previous = House;
		House = (int)ConfigINI.Get_HousesType("MultiPlayer", "Side", (HousesType)House);
		if (Spawn_House_Waypoint((HousesType)House) != -1) {
			House = previous;
		}
	}

	TrapCheckHeap = ConfigINI.Get_Int("MultiPlayer", "CheckHeap", 0);

	Load_Host_Rules(*this);

	// Read special recording playback values, to help find sync bugs
	if (Session.Play) {
		TrapFrame = ConfigINI.Get_Int("SyncBug", "Frame", 0x7fffffff);

		ConfigINI.Get_String("SyncBug", "Type", "NONE", buf, 80);

		if (!stricmp(buf,"AIRCRAFT"))
			TrapObjType = RTTI_AIRCRAFT;
		else if (!stricmp(buf,"ANIM"))
			TrapObjType = RTTI_ANIM;
		else if (!stricmp(buf,"BUILDING"))
			TrapObjType = RTTI_BUILDING;
		else if (!stricmp(buf,"BULLET"))
			TrapObjType = RTTI_BULLET;
		else if (!stricmp(buf,"INFANTRY"))
			TrapObjType = RTTI_INFANTRY;
		else if (!stricmp(buf,"UNIT"))
			TrapObjType = RTTI_UNIT;
		else {
			TrapObjType = RTTI_NONE;
		}

		ConfigINI.Get_String("SyncBug", "Coord", "0", buf, 80);
		int x;
		int y;
		int z;
		sscanf(buf,"%d,%d,%d", &x, &y, &z);
		int target = ConfigINI.Get_Int("SyncBug", "Target", -1);
		TrapTarget.Decode(target);

		ConfigINI.Get_String("SyncBug", "Cell", "0,0", buf, 80);
		sscanf(buf, "%d,%d", &x, &y);
		Cell cell(x, y);
		if (cell != CELL_NONE) {
			TrapCell = &(Map[cell]);
		}

		TrapPrintCRC = ConfigINI.Get_Int("SyncBug", "PrintCRC", 0x7fffffff);
	}
}


/// <summary>
/// Writes the session settings out to a log file.
/// This routine is used when a sync bug or some other multiplayer failure is being
/// recorded, so that the game options and the players' network addresses are captured
/// alongside it.
/// </summary>
/// <param name="out">The file to write the report to.</param>
bool SessionClass::Log_To_File(FILE *out)
{
	int i;

	if (Session.Options.ScenarioIndex < 0) {
		fprintf(out, "BOGUS scenario index!?!\n");
		Session.Options.ScenarioIndex = 0;
	}

	fprintf(out, "Scenario = %s\n", Session.Scenarios[Session.Options.ScenarioIndex]->Description());
	fprintf(out, "Handle = %s\n", Handle);

	for (i = 0; i < NumPlayers; i++) {
		fprintf(out, "Player Addr[%d] = %s\n", i, Session.Players[i]->Address.As_String());
	}
	fprintf(out, "\n");

	fprintf(out, "Address = %s\n\n", Session.HostAddress.As_String());
	fprintf(out,"MaxAhead = %d\n", MaxAhead);
	fprintf(out,"ConnTimeout = %d\n", ConnTimeout);
	fprintf(out,"ReconnectTimeout = %d\n", ReconnectTimeout);
	fprintf(out,"LoadGame = %d\n", LoadGame);
	fprintf(out,"PrefColor = %d\n", PrefColor);
	fprintf(out,"ColorIdx = %d\n", ColorIdx);
	fprintf(out,"House = %d\n", House);
	fprintf(out,"NumPlayers = %d\n", NumPlayers);
	fprintf(out,"Options.Bases = %d\n", Options.Bases);
	fprintf(out,"Options.Credits = %d\n", Options.Credits);
	fprintf(out,"Options.BridgeDestruction = %d\n", Options.BridgeDestruction);
	fprintf(out,"Options.Goodies = %d\n", Options.Goodies);
	fprintf(out,"Options.Ghosts = %d\n", Options.Ghosts);
	fprintf(out,"Options.UnitCount = %d\n", Options.UnitCount);
	fprintf(out,"Options.AIPlayers = %d\n", Options.AIPlayers);
	fprintf(out,"Options.AIDifficulty = %d\n", Options.AIDifficulty);
	fprintf(out,"Options.CoachMode = %d\n", Options.CoachMode);
	fprintf(out,"Options.AITakeover = %d\n", Options.AITakeover);
	fprintf(out,"Options.SupportPowers = %d\n", Options.SupportPowers);
	fprintf(out,"Options.MultipleQueues = %d\n", Options.MultipleQueues);
	fprintf(out,"Options.ShrinkingZone = %d\n", Options.ShrinkingZone);
	fprintf(out,"Options.FriendlyFire = %d\n", Options.FriendlyFire);
	fprintf(out,"Options.SharedCredits = %d\n", Options.SharedCredits);
	fprintf(out,"Options.AmbientTrains = %d\n", Options.AmbientTrains);
	fprintf(out,"Options.UrbanCivilians = %d\n", Options.UrbanCivilians);
	fprintf(out,"ObiWan = %d\n", ObiWan);
	fprintf(out,"AIOnly = %d\n", AIOnly);

	if (Session.Type == GAME_IPX) {
		fprintf(out, "Type = IPX\n");
	} else if (Session.Type == GAME_INTERNET) {
		fprintf(out, "Type = INTERNET\n");
	} else {
		fprintf(out, "Type = !!Unknown!!\n");
	}

	return(true);
}


/***************************************************************************
 * SessionClass::Write_MultiPlayer_Settings -- writes settings INI         *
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
 *   02/14/1995 BR : Created.                                              *
 *=========================================================================*/
void SessionClass::Write_MultiPlayer_Settings(void)
{
	CDFileClass file(CONFIG_FILE_NAME);
	{
		// Save the player's last-used Handle & Color
		ConfigINI.Put_Int("MultiPlayer", "Color", (int)PrefColor);
		ConfigINI.Put_HousesType("MultiPlayer", "Side", (HousesType)House);
		ConfigINI.Put_String("MultiPlayer", "Handle", Handle);
		Store_Host_Rules(*this);

		// These belong to the player's profile as well as to the shared file.
		Profiles.Store_Options(ConfigINI);

		// Write the INI data out to a file.
		ConfigINI.Save_Host_Preserving_Directives(file, false);
	}
}


// The digest a loose map is listed with: its [Digest], or else the digest of its whole file, so a
// guest's same-named copy matches only when its content is the same (mapdigest.h).
static void Loose_Map_Digest(INIClass & ini, char const * file_name, char * digest, size_t size)
{
	ini.Get_String("Digest", "1", "", digest, static_cast<int>(size));
	if (digest[0] == '\0' && !Scenario_File_Digest(file_name, digest, size)) {
		std::snprintf(digest, size, "%s", MapDigest::PLACEHOLDER);
	}
}

/// <summary>
/// Takes the maps off the list whose theater is not installed. Reads no map where every theater is.
/// </summary>
static void Drop_Maps_Without_Theater(DynamicVectorClass<MultiMission *> & maps)
{
	static std::map<std::string, TheaterType> _theaters;		// The list is made anew with every screen that shows it.
	bool is_complete = true;
	for (int theater = THEATER_FIRST; theater < THEATER_COUNT; theater++) {
		is_complete = is_complete && Theater_Is_Installed((TheaterType)theater);
	}
	for (int index = maps.Count() - 1; index >= 0 && !is_complete; index--) {
		std::string const name = maps[index]->Get_Filename();
		auto const known = _theaters.find(name);
		TheaterType const theater = known != _theaters.end() ? known->second : (_theaters[name] = Map_File_Theater(name.c_str()));
		if (!Theater_Is_Installed(theater)) {
			DebugString("Map %s is not offered: theater %s is not installed\n", name.c_str(), Theaters[theater].Name);
			delete maps[index];
			maps.Delete_Index(index);
		}
	}
}


/***************************************************************************
 * SessionClass::Read_Scenario_Descriptions -- reads scen. descriptions    *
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
 *   02/14/1995 BR : Created.                                              *
 *   09/10/1996 JLB : Searches using different method.                     *
 *=========================================================================*/
void SessionClass::Read_Scenario_Descriptions(void)
{
	INIClass ini;
	char name_buffer[64];

	// Clear the scenario description lists
	for (int index = 0; index < Scenarios.Count(); index++) {
		delete Scenarios[index];
	}
	Scenarios.Clear();

	/*
	**	Fetch the main multiplayer scenario packet data.
	*/
	CCFileClass file("MISSIONS.PKT");
	if (file.Is_Available()) {
		ini.Load(file);
		int count = ini.Entry_Count("MultiMaps");
//DebugString( "Found %i missions in Missions.pkt\n", count );
		for (int index = 0; index < count; index++) {
			if (ini.Get_String("MultiMaps", ini.Get_Entry("MultiMaps", index), "", name_buffer, sizeof(name_buffer))) {
				Scenarios.Add(new MultiMission(ini, name_buffer));
			}
		}
/*		//	ajw Copy file for viewing.
		CCFileClass fileCopy( "msns_pkt.txt" );
		file.Seek( 0, SEEK_SET );
		long lSize = file.Size();
		char * pData = new char[ lSize + 1 ];
		file.Read( pData, lSize );
		fileCopy.Write( pData, lSize );
		fileCopy.Close();
*/	}

	/*
	**	Fetch any scenario packet lists and apply them first.
	*/
	for (AddonType addon = ADDON_COUNT; addon > ADDON_BASE_GAME; --addon) {
		if (Addon_Enabled(addon) == true) {
			sprintf(name_buffer, "MULTI%02d.PKT", addon);
			file.Close();
			file.Set_Name(name_buffer);
			if (CCFileClass(name_buffer).Is_Available()) {
				ini.Clear();
				ini.Load(file);

				int count = ini.Entry_Count("MultiMaps");
				for (int index = 0; index < count; index++) {
					if (ini.Get_String("MultiMaps", ini.Get_Entry("MultiMaps", index), "", name_buffer, sizeof(name_buffer))) {
						Scenarios.Add(new MultiMission(ini, name_buffer));
					}
				}
			}
		}
	}

	for (std::string const & name : Search_Files("*.PKT")) {
		if (stricmp(name.c_str(), "MISSIONS.PKT")) {
			file.Close();
			file.Set_Name(name.c_str());
			ini.Clear();
			ini.Load(file);

			int count = ini.Entry_Count("MultiMaps");
			for (int index = 0; index < count; index++) {
				if (ini.Get_String("MultiMaps", ini.Get_Entry("MultiMaps", index), "", name_buffer, sizeof(name_buffer))) {
					Scenarios.Add(new MultiMission(ini, name_buffer));
				}
			}
		}
	}

	ini.Clear();
	file.Close();


	/*
	**	Scan the current directory for any loose .MPR files and build the appropriate entries
	**	into the scenario list list
	*/
	char digest_buffer[32];

	for (std::string const & file_name : Search_Files("*.MPR")) {
		file.Set_Name(file_name.c_str());
		ini.Clear();
		Load_Map_INI_Header(file, ini, false);

		ini.Get_String("Basic", "Name", "No Name", name_buffer, sizeof(name_buffer) );
		Loose_Map_Digest(ini, file_name.c_str(), digest_buffer, sizeof(digest_buffer));
		Scenarios.Add(new MultiMission(file_name.c_str(), name_buffer, digest_buffer,ini.Get_Bool("Basic", "Official", false)));
	}

	// Also discover loose SS_*.MAP dedicated Sole Survivor arenas not already listed by a .PKT file.
	for (std::string const & file_name : Search_Files("SS_*.MAP")) {
		bool dup = false;
		for (int i = 0; i < Scenarios.Count(); i++) {
			if (stricmp(Scenarios[i]->Get_Filename(), file_name.c_str()) == 0) {
				dup = true;
				break;
			}
		}
		if (dup) continue;
		file.Set_Name(file_name.c_str());
		ini.Clear();
		Load_Map_INI_Header(file, ini, false);
		ini.Get_String("Basic", "Name", file_name.c_str(), name_buffer, sizeof(name_buffer));
		Loose_Map_Digest(ini, file_name.c_str(), digest_buffer, sizeof(digest_buffer));
		Scenarios.Add(new MultiMission(file_name.c_str(), name_buffer, digest_buffer, ini.Get_Bool("Basic", "Official", false)));
	}

	Drop_Maps_Without_Theater(Scenarios);

	Options.ScenarioIndex = 0;
}


/***************************************************************************
 * SessionClass::Free_Scenario_Descriptions -- frees scen. descriptions    *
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
 *   06/05/1995 BRR : Created.                                             *
 *=========================================================================*/
void SessionClass::Free_Scenario_Descriptions(void)
{
	//------------------------------------------------------------------------
	// Clear the scenario descriptions & filenames
	//------------------------------------------------------------------------
	for (int index = 0; index < Scenarios.Count(); index++) {
		delete Scenarios[index];
	}
	Scenarios.Clear();
//	Filenum.Clear();

}	/* end of Free_Scenario_Descriptions */


/***************************************************************************
 * SessionClass::Trap_Object -- searches for an object, for debugging      *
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
 *   06/02/1995 BRR : Created.                                             *
 *=========================================================================*/
void SessionClass::Trap_Object(void)
{
#ifdef TRAP_OBJECTS
	int i;

	//------------------------------------------------------------------------
	// Initialize
	//------------------------------------------------------------------------
	TrapObject.Ptr.All = NULL;

	//------------------------------------------------------------------------
	// Search for the object based upon its type, then its coordinate or
	// 'this' pointer value.
	//------------------------------------------------------------------------
	switch (TrapObjType) {
		case RTTI_AIRCRAFT:
			for (i = 0; i < Aircraft.Count(); i++) {
				if (Aircraft[i]->Coord == TrapCoord ||
					Aircraft[i]->As_Target()==TrapTarget) {
					TrapObject.Ptr.Aircraft = Aircraft[i];
					break;
				}
			}
			break;

		case RTTI_ANIM:
			for (i = 0; i < Anims.Count(); i++) {
				if (Anims[i]->Coord == TrapCoord ||
					Anims[i]->As_Target()==TrapTarget) {
					TrapObject.Ptr.Anim = Anims[i];
					break;
				}
			}
			break;

		case RTTI_BUILDING:
			for (i = 0; i < Buildings.Count(); i++) {
				if (Buildings[i]->Coord == TrapCoord ||
					Buildings[i]->As_Target()==TrapTarget) {
					TrapObject.Ptr.Building = Buildings[i];
					break;
				}
			}
			break;

		case RTTI_BULLET:
			for (i = 0; i < Bullets.Count(); i++) {
				if (Bullets[i]->Coord == TrapCoord ||
					Bullets[i]->As_Target()==TrapTarget) {
					TrapObject.Ptr.Bullet = Bullets[i];
					break;
				}
			}
			break;

		case RTTI_INFANTRY:
			for (i = 0; i < Infantry.Count(); i++) {
				if (Infantry[i]->Coord == TrapCoord ||
					Infantry[i]->As_Target()==TrapTarget) {
					TrapObject.Ptr.Infantry = Infantry[i];
					break;
				}
			}
			break;

		case RTTI_UNIT:
			for (i = 0; i < Units.Count(); i++) {
				if (Units[i]->Coord == TrapCoord ||
					Units[i]->As_Target()==TrapTarget) {
					TrapObject.Ptr.Unit = Units[i];
					break;
				}
			}
			break;

		//.....................................................................
		// Last-ditch find-the-object-right-now-darnit loop
		//.....................................................................
		case RTTI_NONE:
			for (i = 0; i < Aircraft.Count(); i++) {
				if (Aircraft.Raw_Ptr(i)->Coord == TrapCoord ||
					Aircraft.Raw_Ptr(i)->As_Target()==TrapTarget) {
					TrapObject.Ptr.Aircraft = Aircraft.Raw_Ptr(i);
					TrapObjType = RTTI_AIRCRAFT;
					return;
				}
			}
			for (i = 0; i < Anims.Count(); i++) {
				if (Anims.Raw_Ptr(i)->Coord == TrapCoord ||
					Anims.Raw_Ptr(i)->As_Target()==TrapTarget) {
					TrapObject.Ptr.Anim = Anims.Raw_Ptr(i);
					TrapObjType = RTTI_ANIM;
					return;
				}
			}
			for (i = 0; i < Buildings.Count(); i++) {
				if (Buildings.Raw_Ptr(i)->Coord == TrapCoord ||
					Buildings.Raw_Ptr(i)->As_Target()==TrapTarget) {
					TrapObject.Ptr.Building = Buildings.Raw_Ptr(i);
					TrapObjType = RTTI_BUILDING;
					return;
				}
			}
			for (i = 0; i < Bullets.Count(); i++) {
				if (Bullets.Raw_Ptr(i)->Coord == TrapCoord ||
					Bullets.Raw_Ptr(i)->As_Target()==TrapTarget) {
					TrapObject.Ptr.Bullet = Bullets.Raw_Ptr(i);
					TrapObjType = RTTI_BULLET;
					return;
				}
			}
			for (i = 0; i < Infantry.Count(); i++) {
				if (Infantry.Raw_Ptr(i)->Coord == TrapCoord ||
					Infantry.Raw_Ptr(i)->As_Target()==TrapTarget) {
					TrapObject.Ptr.Infantry = Infantry.Raw_Ptr(i);
					TrapObjType = RTTI_INFANTRY;
					return;
				}
			}
			for (i = 0; i < Units.Count(); i++) {
				if (Units.Raw_Ptr(i)->Coord == TrapCoord ||
					Units.Raw_Ptr(i)->As_Target()==TrapTarget) {
					TrapObject.Ptr.Unit = Units.Raw_Ptr(i);
					TrapObjType = RTTI_UNIT;
					return;
				}
			}

		default:
			break;
	}
#endif
}


/// <summary>
/// Converts a multiplayer color choice into a color scheme.
/// This routine turns the color a player picked in the lobby into the scheme their units
/// are actually drawn with. A choice that is not one of the multiplayer colors is passed
/// back untouched.
/// </summary>
/// <param name="id">The multiplayer color the player has chosen.</param>
/// <returns>Returns with the color scheme to draw that player with.</returns>
int SessionClass::Color_Index_To_Scheme(int id)
{
	/*
	 * The list holds each scheme twice, and the odd entry of each pair is the lighting-aware
	 * one, so the index is doubled and stepped one past the plain copy.
	 */
	static char _table[] = {
		(2 *  1) + 1,
		(2 * 10) + 1,
		(2 * 23) + 1,
		(2 * 36) + 1,
		(2 * 13) + 1,
		(2 * 27) + 1,
		(2 * 19) + 1,
		(2 * 16) + 1,
	};

	if (id >= 0 && id < (int)sizeof(_table)) {
		return(_table[id]);
	}

	// The colours past the game's eight name their scheme, wherever the rules list it.
	if (PlayerColors::Is_Valid(id)) {
		int const scheme = Fetch_Scheme_Index_By_Name(PlayerColors::Table[id].Scheme, NUM_INTENSITY_LEVELS);
		if (scheme >= 0) {
			return(scheme);
		}
		return(_table[0]);
	}
	return(id);
}


/***************************************************************************
 * SessionClass::Compute_Unique_ID -- computes unique local ID number      *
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
 *   12/07/1995 BRR : Created.                                             *
 *=========================================================================*/
unsigned int SessionClass::Compute_Unique_ID(void)
{
//	time_t tm;
	unsigned int id;
//	struct diskfree_t dtable;
	char *path;
	unsigned i;

	//------------------------------------------------------------------------
	// Start with the seconds since Jan 1, 1970 (system local time)
	//------------------------------------------------------------------------
//	time(&tm);
//	id = (unsigned long)tm;
	id = timeGetTime();

	//------------------------------------------------------------------------
	// Now add in the free space on the hard drive
	//------------------------------------------------------------------------
	unsigned int space_available = Disk_Space_Available();
	Add_CRC(&id, space_available);

	//------------------------------------------------------------------------
	// Add in every byte in the user's path environment variable
	//------------------------------------------------------------------------
	path = getenv("PATH");
	if (path) {
		for (i = 0; i < strlen(path); i++) {
			Add_CRC(&id, (unsigned int)path[i]);
		}
	}

	return(id);
}	// end of Compute_Unique_ID


/// <summary>
/// Constructs a mission from an entry in the mission list.
/// The description, player limits and disc list come out of the section named, while the
/// digest is fetched from the tail of the map file so that the other players' copies can be
/// checked against it. A map that cannot be located is still listed, merely without a
/// digest to its name.
/// </summary>
/// <param name="ini">The INI database that holds the mission list.</param>
/// <param name="name">Name of the section that describes this mission.</param>
MultiMission::MultiMission(INIClass const & ini, char const * name)
{
	char buffer[128];
	char *token;

	assert(name != NULL);

	ScenarioDescription[0] = '\0';
	Digest[0] = '\0';
	Set_Digest(NULL);
	IsOfficial = true;
	SoleSurvivorOnly = false;
	WaypointFree = false;
	MinPlayers = 2;
	MaxPlayers = 4;

	if (name != NULL) {

		strcpy(Filename, name);
		strcat(Filename, ".MAP");

		ini.Get_String(name, "Description", name, ScenarioDescription, sizeof(ScenarioDescription));
		MinPlayers = ini.Get_Int(name, "MinPlayers", MinPlayers);
		MaxPlayers = ini.Get_Int(name, "MaxPlayers", MaxPlayers);
		if (GameModes::Is_Sole_Survivor_Map_Name(Filename) || ini.Get_Bool(name, "SoleSurvivor", false)) {
			SoleSurvivorOnly = true;
		}
		if (ini.Get_String(name, "GameMode", "", buffer, sizeof(buffer)) > 0 && _strnicmp(buffer, "SoleSurvivor", 12) == 0) {
			SoleSurvivorOnly = true;
		}
		if (ini.Get_Bool(name, "WaypointFree", false) || MaxPlayers == 0) {
			WaypointFree = true;
		}

		CCFileClass file(Filename);

		if (!file.Is_Available()) {
			DebugString("Unable to locate scenario %s - No digest info will be loaded\n", Filename);
		}else{
			if (!file.Open()) {
				return;
			}
			char digestbuf[128];

			file.Seek(-((int)sizeof(digestbuf) - 28), SEEK_END);
			memset(digestbuf, 0, sizeof(digestbuf));
			file.Read(digestbuf, sizeof(digestbuf) - 28);
			file.Close();

			char *digest = strstr(digestbuf, "[Digest]");

			if (digest != NULL) {
				CCINIClass mapini;
				BufferStraw straw(digestbuf, sizeof(digestbuf) - 28);
				mapini.Load(straw, false, false);
				mapini.Get_String("Digest", "1", NULL, digestbuf, sizeof(digestbuf));
				Set_Digest(digestbuf);
			}
		}
	}
}


/// <summary>
/// Constructs a mission from a map file found on disk.
/// The map itself is consulted for a better description and for the player limits.
/// </summary>
/// <param name="filename">The map file this mission is played from.</param>
/// <param name="description">The description to show in the scenario list.</param>
/// <param name="digest">The digest the other players' copies are checked against.</param>
/// <param name="official">Is this one of the missions that shipped with the game?</param>
MultiMission::MultiMission(char const * filename, char const * description, char const * digest, bool official)
{
	Set_Filename(filename);
	Set_Description(description);
	Set_Digest(digest);
	Set_Official(official);
	SoleSurvivorOnly = GameModes::Is_Sole_Survivor_Map_Name(filename);
	WaypointFree = false;
	MinPlayers = 2;
	MaxPlayers = 4;

	CCFileClass file(filename);

	if (file.Is_Available() == true) {
		char buffer[256];

		CCINIClass ccini;
		ccini.Load(file, false, false);
		ccini.Get_String( "Multiplay", "Description", "", buffer, sizeof(buffer));

		if (strlen(buffer) != 0) {
			Set_Description(buffer);
		}

		MinPlayers = ccini.Get_Int("Multiplay", "MinPlayers", MinPlayers);
		MaxPlayers = ccini.Get_Int("Multiplay", "MaxPlayers", MaxPlayers);

		if (ccini.Get_Bool("Basic", "SoleSurvivor", false) || ccini.Get_Bool("Multiplay", "SoleSurvivor", false)) {
			SoleSurvivorOnly = true;
		}
		if ((ccini.Get_String("Basic", "GameMode", "", buffer, sizeof(buffer)) > 0 && _strnicmp(buffer, "SoleSurvivor", 12) == 0)
			|| (ccini.Get_String("Multiplay", "GameMode", "", buffer, sizeof(buffer)) > 0 && _strnicmp(buffer, "SoleSurvivor", 12) == 0)) {
			SoleSurvivorOnly = true;
		}
		int wp_count = 0;
		for (int i = 0; i < MAX_START_POSITIONS; i++) {
			char wp[16];
			snprintf(wp, sizeof(wp), "%d", i);
			if (ccini.Get_Int("Waypoints", wp, -1) != -1) {
				wp_count++;
			}
		}
		if (wp_count == 0 && ccini.Get_Int("RandomMap", "NumPlayers", 0) == 0) {
			WaypointFree = true;
		}
	}
}


/// <summary>
/// Sets the description of this mission.
/// This is the text the player is shown in the scenario list, so a mission that arrives
/// without one is given a placeholder rather than an empty line.
/// </summary>
/// <param name="description">The description to record, or NULL if the mission has none.</param>
void MultiMission::Set_Description(char const * description)
{
	if (description != NULL) {
		strncpy(ScenarioDescription, description, ARRAY_SIZE(ScenarioDescription));
		ScenarioDescription[ARRAY_SIZE(ScenarioDescription) - 1] = '\0';
	} else {
		strcpy(ScenarioDescription, "No Description");
	}
}


/// <summary>
/// Sets the map filename for this mission.
/// </summary>
/// <param name="filename">The filename to record, or NULL if the mission has none.</param>
void MultiMission::Set_Filename(char const * filename)
{
	if (filename != NULL) {
		strncpy(Filename, filename, ARRAY_SIZE(Filename));
		Filename[ARRAY_SIZE(Filename) - 1] = '\0';
	} else {
		strcpy(Filename, "No File Name");
	}
}


/// <summary>
/// Sets the digest for this mission.
/// The digest is what the other players' copies of the map are checked against, so a
/// mission that arrives without one is given a placeholder rather than a blank.
/// </summary>
/// <param name="digest">The digest to record, or NULL if the mission has none.</param>
void MultiMission::Set_Digest(char const * digest)
{
	if (digest != NULL) {
		strncpy(Digest, digest, ARRAY_SIZE(Digest));
		Digest[ARRAY_SIZE(Digest) - 1] = '\0';
	} else {
		strcpy(Digest, "No Digest");
	}
}


/// <summary>
/// Sets whether this is an official mission.
/// </summary>
/// <param name="official">Is this one of the missions that shipped with the game?</param>
void MultiMission::Set_Official(bool official)
{
	IsOfficial = official;
}


/// <summary>
/// Updates the scenario loading progress and reports it to the other players.
/// The local gauge only ever moves forward, and a random map is allowed half of it since
/// generating the map is only half of the job. In a multiplayer game the new figure is sent
/// out so the other machines can see how far behind we are.
/// </summary>
/// <param name="percent">How much of the load has been completed, as a percentage.</param>
void SessionClass::Update_Progress(int percent)
{
	if (Debug_Map) return;

	int new_percent = percent;
	if (Scen->IsRandom) {
		new_percent = new_percent / 2;
	}

	if (Progress.Get_Current_Progress(0) * 100.0 < new_percent) {
		Progress.Set_Progress_Percent(0, new_percent);
	}

	if ( Players.Count() == 1 ) return;

	CDTimerClass<SystemTimerClass> timer = 4 * TIMER_SECOND;

	switch (Type) {
		case GAME_IPX:
		case GAME_INTERNET: {
				GlobalPacketType prog_packet;
				memset((void *)&prog_packet, 0, sizeof(prog_packet));

				prog_packet.Command = NET_PROGRESS_REPORT;
				// A receiver refuses a report outside the range, which a bar past full would send.
				prog_packet.Progress.Percent = std::clamp(int(100.0 * Progress.Get_Current_Progress(0)), 0, 100);

				if (prog_packet.Progress.Percent < 99.95) {
					Ipx.Send_Global_Message(&prog_packet, sizeof(prog_packet), 0, NULL);
				}else{
					for (int p=1 ; p<Session.Players.Count() ; p++) {
						Ipx.Send_Global_Message(&prog_packet, sizeof(prog_packet), 1, &Session.Players[p]->Address);
					}
				}

				Call_Back();

				while (Ipx.Global_Num_Send() > 5 && timer > 0) {
					Sleep(20);
					Windows_Message_Handler();
					Call_Back();
				}
			}
			break;

		default:
			break;
	}

	Call_Back();
}


/// <summary>
/// Sets up the fixed alliances for a clan game.
/// Westwood Online hands down the two squad rosters, and this routine allies the players
/// within each squad and then fixes the alliances so that nobody can change sides for the
/// rest of the match. An ordinary game is left to sort out its own alliances.
/// </summary>
void SessionClass::Init_Fixed_Alliances(void)
{
	HouseClass *hptr;
	int i;
	int j;

	SquadAlliances = false;

	if (Type != GAME_INTERNET) {
		return;
	}

	Scen->Special.IsAllianceFixed = false;

	char * names1 = WestwoodOnline_Clan1_Players;
	char * names2 = WestwoodOnline_Clan2_Players;

	DebugString("Squad 1 = %s\n", names1);
	DebugString("Squad 2 = %s\n", names2);

	if (strlen(names1) == 0 || strlen(names2) == 0) {
		return;
	}

	DynamicVectorClass<HouseClass *> squad1;
	DynamicVectorClass<HouseClass *> squad2;

	char * buffer = new char [std::max(strlen(names1), strlen(names2)) + 32];

	strcpy(buffer, names1);
	char * token = strtok(buffer, ",");

	while (token != NULL && *token != '\0') {
		for (i = 0; i < Houses.Count(); i++) {
			hptr = Houses[i];
			if (hptr->IsHuman && (_stricmp(hptr->IniName, token) == 0)) {
				squad1.Add(hptr);
			}
		}
		token = strtok(NULL, ",");
	}

	strcpy(buffer, names2);
	token = strtok(buffer, ",");

	while (token != NULL && *token != '\0') {
		for (i = 0; i < Houses.Count(); i++) {
			hptr = Houses[i];
			if (hptr->IsHuman && (_stricmp(hptr->IniName, token) == 0)) {
				squad2.Add(hptr);
			}
		}
		token = strtok(NULL, ",");
	}

	if (squad1.Count() > 1) {
		for (i = 0; i<squad1.Count(); i++) {
			for (j = 0; j < squad1.Count(); j++) {
				if (squad1[i]->HeapID != squad1[j]->HeapID) {
					squad1[i]->Make_Ally(squad1[j]);
				}
			}
		}
	}

	if (squad2.Count() > 1) {
		for (i = 0; i<squad2.Count(); i++) {
			for (j = 0; j < squad2.Count(); j++) {
				if (squad2[i]->HeapID != squad2[j]->HeapID) {
					squad2[i]->Make_Ally(squad2[j]);
				}
			}
		}
	}

	delete [] buffer;

	SquadAlliances = true;
	Scen->Special.IsAllianceFixed = true;
}


/// <summary>
/// Saves the game options to a save game.
/// </summary>
/// <returns>bool; Were the options written successfully?</returns>
bool GameOptionsType::Save(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}

	SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);
	Serialize(savestream);
	return(SUCCEEDED(savestream.Result()));
}


/// <summary>
/// Loads the game options from a save game.
/// The scenario index is invalidated on the way in, since the saved game brings its own
/// scenario with it.
/// </summary>
/// <returns>bool; Were the options read back successfully?</returns>
bool GameOptionsType::Load(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}

	SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);
	savestream.Set_Context("GameOptionsType");
	Serialize(savestream);
	ScenarioIndex = -1;
	return(SUCCEEDED(savestream.Result()));
}


/// <summary>
/// Lists the members the game options carry.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void GameOptionsType::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(ScenarioIndex);
	stream.Serialize(Bases);
	stream.Serialize(Credits);
	stream.Serialize(BridgeDestruction);
	stream.Serialize(Goodies);
	stream.Serialize(ShortGame);
	stream.Serialize(GameSpeed);
	stream.Serialize(CrapEngineers);
	stream.Serialize(Ghosts);
	stream.Serialize(UnitCount);
	stream.Serialize(AIPlayers);
	stream.Serialize(AIDifficulty);
	stream.Serialize(AlliesAllowed);
	stream.Serialize(HarvTruce);
	stream.Serialize(CTF);
	stream.Serialize(FogOfWar);
	stream.Serialize(MCVRedeploy);
	if (stream.Version() >= 0x000200) {
		stream.Serialize(CoachMode);
		stream.Serialize(AITakeover);
		stream.Serialize(Shroud);
	} else if (stream.Is_Loading()) {
		CoachMode = false;
		AITakeover = true;
		Shroud = true;
	}

	// The mode travels by name, so a reordered MODES.INI still finds it; one that has gone
	// resumes as the standard game.
	if (stream.Version() >= 0x000201) {
		int ruleset = Ruleset;
		char mode[32];
		std::snprintf(mode, sizeof(mode), "%s", GameModes::At(GameMode).ID);
		stream.Serialize(ruleset);
		stream.Serialize(mode);
		if (stream.Is_Loading()) {
			mode[sizeof(mode) - 1] = '\0';
			Ruleset = ruleset >= 0 && ruleset < RULESET_COUNT ? ruleset : (int)RULESET_DEFINITIVE;
			GameMode = std::max(0, GameModes::Find(mode));
		}
	} else if (stream.Is_Loading()) {
		Ruleset = RULESET_DEFINITIVE;
		GameMode = 0;
	}
	if (stream.Version() >= 0x000206) {
		stream.Serialize(AllowMCV);
		stream.Serialize(AllowSuperweapons);
	} else if (stream.Is_Loading()) {
		AllowMCV = true;
		AllowSuperweapons = true;
	}
	stream.Serialize(ScenarioDescription);
	// Older saves omit Weather and SupportPowers and load their default enabled values.
	if (stream.Version() >= 0x00020B) {
		stream.Serialize(Weather);
	} else if (stream.Is_Loading()) {
		Weather = true;
	}
	if (stream.Version() >= 0x00021B) {
		stream.Serialize(SupportPowers);
	} else if (stream.Is_Loading()) {
		SupportPowers = true;
	}
	if (stream.Version() >= 0x000229) {
		stream.Serialize(MultipleQueues);
	} else if (stream.Is_Loading()) {
		MultipleQueues = false;
	}
	// A save from before the shrinking zone loads with it off.
	if (stream.Version() >= SaveStamps::Shrinking_Zone) {
		stream.Serialize(ShrinkingZone);
	} else if (stream.Is_Loading()) {
		ShrinkingZone = false;
	}
	// A save from before the option loads with friendly fire on, as it was played.
	if (stream.Version() >= SaveStamps::Friendly_Fire) {
		stream.Serialize(FriendlyFire);
	} else if (stream.Is_Loading()) {
		FriendlyFire = true;
	}
	// A save from before the option loads with Auto (-1), keeping scenario rules in charge.
	if (stream.Version() >= SaveStamps::Ion_Storms_Option) {
		stream.Serialize(IonStorms);
	} else if (stream.Is_Loading()) {
		IonStorms = -1;
	}
	// A save from before the option loads with every house on its own credits.
	if (stream.Version() >= SaveStamps::Shared_Credits) {
		stream.Serialize(SharedCredits);
	} else if (stream.Is_Loading()) {
		SharedCredits = false;
	}
	if (stream.Version() >= SaveStamps::AllyBuild_Sort_And_Silo_Phases) {
		stream.Serialize(BuildOffAlly);
	} else if (stream.Is_Loading()) {
		BuildOffAlly = false;
	}
	if (stream.Version() >= SaveStamps::Rail_Traffic) {
		stream.Serialize(AmbientTrains);
	} else if (stream.Is_Loading()) {
		AmbientTrains = false;
	}
	if (stream.Version() >= SaveStamps::Urban_Civilians_WaveC) {
		stream.Serialize(UrbanCivilians);
	} else if (stream.Is_Loading()) {
		UrbanCivilians = (stream.Version() >= SaveStamps::Sim_Crowds);
	}
}

/************************** end of session.cpp *****************************/
