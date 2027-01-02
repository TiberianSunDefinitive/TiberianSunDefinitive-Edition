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

/* $Header: /CounterStrike/CONQUER.CPP 6     3/13/97 2:05p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : CONQUER.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 3, 1991                                                *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   CC_Draw_Shape -- Custom draw shape handler.                                               *
 *   Call_Back -- Main game maintenance callback routine.                                      *
 *   Color_Cycle -- Handle the general palette color cycling.                                  *
 *   Crate_From_Name -- Given a crate name convert it to a crate type.                         *
 *   Disk_Space_Available -- returns bytes of free disk space                                  *
 *   Do_Record_Playback -- handles saving/loading map pos & current object                     *
 *   Fading_Table_Name -- Builds a theater specific fading table name.                         *
 *   Fetch_Techno_Type -- Convert type and ID into TechnoTypeClass pointer.                    *
 *   Force_CD_Available -- Ensures that specified CD is available.                             *
 *   Get_Radar_Icon -- Builds and alloc a radar icon from a shape file                         *
 *   Handle_Team -- Processes team selection command.                                          *
 *   Handle_View -- Either records or restores the tactical view.                              *
 *   KN_To_Facing -- Converts a keyboard input number into a facing value.                     *
 *   Keyboard_Process -- Processes the tactical map input codes.                               *
 *   Language_Name -- Build filename for current language.                                     *
 *   List_Copy -- Makes a copy of a cell offset list.                                          *
 *   Main_Game -- Main game startup routine.                                                   *
 *   Main_Loop -- This is the main game loop (as a single loop).                               *
 *   Map_Edit_Loop -- a mini-main loop for map edit mode only                                  *
 *   Message_Input -- allows inter-player message input processing                             *
 *   MixFileHandler -- Handles VQ file access.                                                 *
 *   Name_From_Source -- retrieves the name for the given SourceType                           *
 *   Owner_From_Name -- Convert an owner name into a bitfield.                                 *
 *   Play_Movie -- Plays a VQ movie.                                                           *
 *   Shake_The_Screen -- Dispatcher that shakes the screen.                                    *
 *   Shape_Dimensions -- Determine the minimum rectangle for the shape.                        *
 *   Source_From_Name -- Converts ASCII name into SourceType.                                  *
 *   Sync_Delay -- Forces the game into a 15 FPS rate.                                         *
 *   Theater_From_Name -- Converts ASCII name into a theater number.                           *
 *   Unselect_All -- Causes all selected objects to become unselected.                         *
 *   VQ_Call_Back -- Maintenance callback used for VQ movies.                                  *
 *   Game_Registry_Key -- Returns pointer to string containing the registry subkey for the game.
 *   Is_Counterstrike_Installed -- Function to determine the availability of the CS expansion.
 *   Is_Aftermath_Installed -- Function to determine the availability of the AM expansion.
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "conquer.h"
#include "accessoptions.h"
#include "announceduckgame.h"
#include "audioengine.h"
#include "updater/update_service.h"

#include "_command.h"
#include "_keyboar.h"
#include "_map.h"
#include "_palette.h"
#include "_rand.h"
#include "_rules.h"
#include "_source.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "_tooltip.h"
#include "_wsproto.h"
#include "autosave.h"
#include "beacon.h"
#include "bgfxbackend.h"
#include "cliprecorder.h"
#include "perfmon.h"
#include "command.h"
#include "cctooltip.h"
#include "chat.h"
#include "chatspeech.h"
#include "credits.h"
#include "data.h"
#include "dbgprint.h"
#include "desyncdlg.h"
#include "discordrpc.h"
#include "dsaudio.h"
#include "gamemode.h"
#include "shellsetup.h"
#include "spatialaudio.h"
#include "ambience.h"
#include "unitchatter.h"
#include "gamedirs.h"
#include "gamedlg.h"
#include "globals.h"
#include "gpumesh.h"
#include "liveplay.h"
#include "mapobjects.h"
#include "mapsession.h"
#include "mapsettings.h"
#include "shelllogic.h"
#include "shellmapsize.h"
#include "houstype.h"
#include "hud.h"
#include "paveplan.h"
#include "incdec.h"
#include "init.h"
#include "ipxmgr.h"
#include "keyboard.h"
#include "keyhold.h"
#include "language/language.h"
#include "loaddlg.h"
#include "logic.h"
#include "mainloop.h"
#include "mainopt.h"
#include "msgbox.h"
#include "movie.h"
#include "movies.h"
#include "movieskip.h"
#include "mplayer.h"
#include "msgloop.h"
#include "netdlg.h"
#include "netdlg2.h"
#include "netglobal.h"
#include "netshare.h"
#include "observerzoom.h"
#include "options.h"
#include "previewfilm.h"
#include "progress.h"
#include "queue.h"
#include "rules.h"
#include "savemgr.h"
#include "scenario.h"
#include "session.h"
#include "shellload.h"
#include "gpushell.h"
#include "modemaps.h"
#include "shellholo.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "screencaplogic.h"
#include "sidebar.h"
#include "sounddlg.h"
#include "spawner.h"
#include "stats.h"
#include "surface.h"
#include "tactical.h"
#include "techtype.h"
#include "theme.h"
#include "unitind.h"
#include "video.h"
#include "voc.h"
#include "vox.h"
#include "warhead.h"
#include "warheadfx.h"
#include "wsproto.h"

#include "special.hh"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <direct.h>
#include <dos.h>
#include <fcntl.h>
#include <windowsx.h>
#include <filesystem>
#include <io.h>
#include <share.h>
#include <shellapi.h>
#include <span>


/****************************************
**	Function prototypes for this module **
*****************************************/
bool Main_Loop(void);
void Message_Input(KeyNumType &input);
bool Map_Edit_Loop(void);

void Print_MP_Stats(void);

//
// Special module globals for recording and playback
//
extern int TeamEvent;
extern int TeamNumber;


void conquer_noop(void)
{

}


#if NEVER
/***********************************************************************************************
 * Special_Dialog -- Handles the special options dialog.                                       *
 *                                                                                             *
 *    This dialog is used when setting the special game options. It does not appear in the     *
 *    final version of the game.                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/21/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Special_Dialog(void)
{
}
#endif


/// <summary>
/// Handles the in-game menu dialogs.
/// This routine is called by the main loop whenever a dialog has been requested. The
/// scenario is paused for as long as the player stays in the menus, and one menu chains
/// into the next until the player leaves them behind. In a multiplayer game the menus are
/// refused unless the player has already been defeated.
/// </summary>
void Ingame_Menu_Dialog(void)
{
	if (SpecialDialog != SDLG_NONE) {
		if (Session.Type != GAME_NORMAL) {
			if (!LivePlay::Editing() && (PlayerPtr->IsToLose || PlayerPtr->IsToWin || PlayerPtr->IsToDie)) {
				SpecialDialog = SDLG_NONE;
				return;
			}
			if (!_special_dialog_flag && SpecialDialog != SDLG_HOTKEY_HELP) {
				if (PlayerPtr->IsDefeated) {
					_special_dialog_flag = true;
				} else {
					SpecialDialog = SDLG_NONE;
					return;
				}
			}
		}

		/*
		 * The battlefield stays visible (paused) behind the menus, so it keeps its GPU cloud
		 * shadows while they are up, frozen where the last tactical frame left them.
		 * Construct ZoomPopupGuard after Pause_Scenario() so Pause_Scenario() renders _ZoomTarget
		 * at full zoom before pop-up mode holds it.
		 */
		Video_Hold_Cloud_Overlay(true);
		Pause_Scenario();
		if (Camera_Zoom() > 1.0f) {
			Video_Present_Playfield();
		}
		struct ZoomPopupGuard {
			ZoomPopupGuard(void) { Video_Set_Zoom_Popup(true); }
			~ZoomPopupGuard(void) { Video_Set_Zoom_Popup(false); }
		} const zoom_popup_guard;
		(void)zoom_popup_guard;


		while (SpecialDialog != SDLG_NONE) {
			switch (SpecialDialog) {
				#if 0
				case SDLG_SPECIAL:
					Map.Help_Text(TXT_NONE);
					Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
					Special_Dialog();
					Map.Revert_Mouse_Shape();
					SpecialDialog = SDLG_NONE;
					break;
				#endif

				case SDLG_OPTIONS:
					Game_Options_Dialog();
					if (SpecialDialog != SDLG_OPTIONS) {
						break;
					}
					SpecialDialog = SDLG_NONE;
					break;

				case SDLG_QUICKLOAD:
					{
						if (SaveManager.Perform_Quick_Load()) {
							Keyboard->Clear();
							IgnoreInput = Scen->IsInputLocked;
							if (!MouseCursor->Is_Hidden() && Scen->IsInputLocked) {
								Hide_Mouse();
							} else if (MouseCursor->Is_Hidden() && !Scen->IsInputLocked) {
								Show_Mouse();
							}
							Map.Flag_To_Redraw(GS_REDRAW_ALL);
							SpecialDialog = SDLG_NONE;
						} else {
							// The scenario may already be gone. Then the match is over; otherwise the player is left in the options menu.
							WWMessageBox().Process(TXT_ERROR_LOADING_GAME, TXT_OK, TXT_NONE, TXT_NONE);
							SpecialDialog = SDLG_OPTIONS;
							if (PlayerPtr == NULL) {
								GameActive = false;
								SpecialDialog = SDLG_NONE;
							}
						}
					}
					break;

				case SDLG_SETTINGS:
					GameControlsClass().Dialog();
					if (SpecialDialog != SDLG_SETTINGS) {
						break;
					}
					SpecialDialog = SDLG_OPTIONS;
					break;

				case SDLG_SOUND:
					SoundControlsClass().Dialog();
					SpecialDialog = SDLG_SETTINGS;
					break;

				case SDLG_LOAD:
					SpecialDialog = SaveManager.Multiplayer_Load_Prompt() ? SDLG_NONE : SDLG_OPTIONS;
					break;

				case SDLG_KEYBOARD:
					Options.Hotkey_Dialog();
					SpecialDialog = SDLG_SETTINGS;
					break;

				case SDLG_HOTKEY_HELP:
					Shell_Hotkey_Help();
					SpecialDialog = SDLG_NONE;
					break;

				case SDLG_SCRIPTING:
					Shell_Scripting_Page();
					SpecialDialog = SDLG_NONE;
					LivePlay::Scripting_Closed();
					break;

				case SDLG_MAP_SAVE:
					LivePlay::Save_As_Dialog();
					SpecialDialog = SDLG_NONE;
					break;

				case SDLG_MAP_SIZE:
					Shell_Map_Size_Page();
					SpecialDialog = SDLG_NONE;
					Keyboard->Clear();
					Shell_Clear_Chars();
					break;

				case SDLG_MAP_SETTINGS:
					MapSettings::Shell_Map_Settings_Page();
					SpecialDialog = SDLG_NONE;
					LivePlay::Scripting_Closed();
					break;

				case SDLG_OBJ_PROPS:
					MapObjects::Shell_Object_Properties_Page();
					SpecialDialog = SDLG_NONE;
					Keyboard->Clear();
					Shell_Clear_Chars();
					break;

				case SDLG_ABORT:
					switch (Abort_Dialog()) {

						/// cancel
						case 1:
							Queue_Exit();
							SpecialDialog = SDLG_NONE;
							break;

						case 2:
							break;

						// abort
						case 3:
							if (LivePlay::Active()) {
								PlayerAborts = true;
							} else if (Session.Type == GAME_NORMAL) {
								PlayerRestarts = true;
							} else if (PlayerPtr != NULL && (PlayerPtr->IsDefeated || PlayerPtr->IsObserver)) {
								Queue_Exit();
							} else {
								OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::DESTRUCT));
								_special_dialog_flag = false;
							}
							break;

						case IDYES:
							if (LivePlay::Active() && LivePlay::Save_From_Dialog()) {
								Queue_Exit();
							}
							break;

					}
					SpecialDialog = SDLG_NONE;
					break;

				case SDLG_SURRENDER:
					if (!PlayerPtr->IsDefeated && !PlayerPtr->IsToWin && !PlayerPtr->IsToLose && !PlayerPtr->IsToDie && Surrender_Dialog(TXT_SURRENDER)) {
						if (Session.Type == GAME_NORMAL) {
							Speech_Note_Resign(PlayerPtr);
							PlayerPtr->Flag_To_Lose();
						} else {
							OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::DESTRUCT));
							_special_dialog_flag = false;
						}
					}
					SpecialDialog = SDLG_NONE;
					break;

				default:
					break;
			}
		}

		Resume_Scenario();
		Video_Hold_Cloud_Overlay(false);
	}
}


/// <summary>
/// Puts the match that is starting on the player's Discord profile: the kind of game and its
/// mode, the map or mission name, and the clock from now.
/// </summary>
static void Discord_Show_Match(void)
{
	std::string details;
	if (Session.Play) {
		details = "Watching a recording";
	} else if (Session.IsWDT || Session.Type == GAME_WDT) {
		details = "World Domination Tour";
	} else if (Session.Type == GAME_NORMAL) {
		details = LivePlay::Active() ? "Map Editor" : "Campaign";
	} else {
		details = LivePlay::Active() ? "Map Editor"
			: Session.Type == GAME_SKIRMISH ? "Skirmish" : (Session.Type == GAME_INTERNET ? "Online match" : "Network match");
		char const * mode = GameModes::Active().Name;
		if (mode != nullptr && mode[0] != '\0') {
			details += std::string(": ") + mode;
		}
	}
	Discord_Presence(details.c_str(), Scen != nullptr ? Scen->Description : nullptr, time(nullptr));
}


/***********************************************************************************************
 * Main_Game -- Main game startup routine.                                                    *
 *                                                                                             *
 *    This is the first official routine of the game. It handles game initialization and       *
 *    the main game loop control.                                                              *
 *                                                                                             *
 *    Initialization:                                                                          *
 *    - Init_Game handles one-time-only inits                                                  *
 *    - Select_Game is responsible for initializations required for each new game played       *
 *      (these may be different depending on whether a multiplayer game is selected, and       *
 *      other parameters)                                                                      *
 *    - This routine performs any un-inits required, both for each game played, and one-time   *
 *                                                                                             *
 * INPUT:   argc  -- Number of command line arguments (including program name itself).         *
 *                                                                                             *
 *          argv  -- Array of command line argument pointers.                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/01/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void Main_Game(int argc, char * argv[])
{
	static bool fade = true;

	/*
	**	Perform one-time-only initializations
	*/
	int ret = Init_Game(argc, argv);
	if (ret) {
		if (ret < 0) {
			MSGBOXPARAMS params;
			params.cbSize = sizeof(MSGBOXPARAMS);
			params.hwndOwner = MainWindow;
			params.hInstance = ProgramInstance;
			params.lpszText = Fetch_String(TXT_INITGAME_FAILED);
			params.lpszCaption = Fetch_String(TXT_SHORT_TITLE);
			params.dwStyle = (MB_OK | MB_ICONSTOP | MB_SETFOREGROUND | MB_TOPMOST);
			params.lpszIcon = NULL;
			params.dwContextHelpId = NULL;
			params.lpfnMsgBoxCallback = NULL;
			params.dwLanguageId = MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT);
			MessageBoxIndirect(&params);
		}
		return;
	}

	/*
	**	Game processing loop:
	**	1) Select which game to play, or whether to exit (don't fade the palette
	**		on the first game selection, but fade it in on subsequent calls)
	**	2) Invoke either the main-loop routine, or the editor-loop routine,
	**		until they indicate that the user wants to exit the scenario.
	*/
	while (Select_Game(fade)) {
		UpdateService::Instance().Set_Match_Active(true);
		ModeMaps::Stop_Worker();
		fade = false;
		ScenarioInit = 0;		// Kludge.
		fade = true;

		/*
		**	Make the game screen visible, clear the keyboard buffer of spurious
		**	values, and then show the mouse.  This PRESUMES that Select_Game() has
		**	told the map to draw itself.
		*/
		Keyboard->Clear();
		/*
		**	Only show the mouse if we're not playing back a recording.
		*/
		if (Session.Play) {
			Hide_Mouse();
			TeamEvent = 0;
			TeamNumber = 0;
		}

		if (Session.Type == GAME_INTERNET) {
			Register_Game_Start_Time();
			GameStatisticsPacketSent = false;
			PacketLater = NULL;
			ConnectionLost = false;
		}

		if (ToolTips != NULL) {
			ToolTips->Activate(Options.ToolTips);
		}

		IgnoreInput = Scen->IsInputLocked;
		if (!Scen->IsInputLocked) {
			Show_Mouse();
		}

		SpecialDialog = SDLG_NONE;
		_special_dialog_flag = true;

		LivePlay::Begin();
		Discord_Show_Match();

#ifdef _DEBUG
		/*
		**	Scenario-editor version of main-loop processing
		*/
		for (;;) {
			/*
			**	Non-scenario-editor-mode: call the game's main loop
			*/
			if (!Debug_Map) {
				if (Main_Loop()) {
					break;
				}

				Ingame_Menu_Dialog();
				Hud_Transmission_Run();
			} else {

				/*
				**	Scenario-editor-mode: call the editor's main loop
				*/
				if (Map_Edit_Loop()) {
					break;
				}
			}
		}
#else
		/*
		**	Non-editor version of main-loop processing
		*/
		for (;;) {
			/*
			**	Call the game's main loop
			*/
			if (Main_Loop()) {
				break;
			}

			/*
			**	If the SpecialDialog flag is set, invoke the given special dialog.
			**	This must be done outside the main loop, since the dialog will call
			**	Main_Loop(), allowing the game to run in the background.
			*/
			Ingame_Menu_Dialog();

			/*
			**	An in-game movie queued during the frame plays here as a transmission,
			**	with the scenario paused in solo play, for the same reason.
			*/
			Hud_Transmission_Run();
		}
#endif
		LivePlay::End();
		if (Holo_Shot_Live_Play()) {
			bool const over = LivePlay::Shot_Complete();
			DebugString("LivePlay test: returned from the battle, %d checks failed\n", LivePlay::Shot_Failures());
			if (over) ExitProcess(LivePlay::Shot_Failures() ? 5 : 0);
		}
		Stop_Ingame_Movie();
		GpuShell_Clear_Hud_Super();
		GpuShell_Clear_Hud_Cameos();
		GpuShell_Clear_Ingame_Modal();
		UnitInd_Begin_Zoomed(false);

		if (ToolTips != NULL) {
			ToolTips->Activate(false);
		}
		Hide_Mouse();
		PavePlan::Clear();
		Map.PendingObjectPtr = NULL;
		Map.PendingObject = NULL;
		Map.PendingHouse = HOUSE_NONE;
		Map.Set_Cursor_Shape(NULL);
		ScenarioActive = false;
		TacticalActive = false;
		UpdateService::Instance().Set_Match_Active(false);
		Clear_Destruction_Shake();
		Ambience::End_Match();
		GpuMesh_Log_Pictures("at the end of the match");

		DebugString("Game loop finished. Average FPS = %d\n", SecondsPassed ? TotalFrames / SecondsPassed : 0);

		Print_MP_Stats();

		/*
		 * Back on the title screen before Select_Game runs again. Drop to the menu render
		 * size first so the art is scaled into the window rather than a small centered patch.
		 */
		// With the v2 menus the display stays at the play resolution and the v2 standby screen
		// covers the moment; the old title art is only for the old menus.
		if (GameActive && !Spawner_Is_Requested() && Shell_Menu_Wanted() && Shell_Holo_Available()) {
			HoloShellClass::Get().Start_Globe();
		}
		if (!Shell_Transition_Screen("RETURNING TO COMMAND")) {
			Enter_Menu_Display_Mode();
			Title_Screen_Restore(true);
		}

		// Un-initialize whatever needs it, for each game played. The network is shut
		// down rather than left running, so that the next game starts from a fresh
		// one. Playback never opened it, so that case is skipped.
		if (Session.Record || Session.Play) {
			Session.RecordFile.Close();
		}

		if (Session.Type == GAME_IPX) {
			if (!Session.Play) {
				Shutdown_Network();
			}
		}

		/*
		**	If we're playing back, the mouse will be hidden; show it.
		**	Also, set all variables back to normal, to return to the main menu.
		*/
		if (Session.Play) {
			Session.Type = GAME_NORMAL;
			Session.Play = 0;
			Show_Mouse();
		}
	}

	if (MouseCursor != NULL) {
		MouseCursor->Release_Mouse();
	}

	/*
	**	Free the scenario description buffers
	*/
	//Session.Free_Scenario_Descriptions();
}


/***********************************************************************************************
 * Call_Back -- Main game maintenance callback routine.                                        *
 *                                                                                             *
 *    This routine handles all the "real time" processing that needs to                        *
 *    occur. This includes palette fading and sound updating. It needs                         *
 *    to be called as often as possible.                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
void Call_Back(void)
{
	/*
	**	Music and speech maintenance
	*/
	bool const audio_active = (GameInFocus == true || Audio_Kept_Unfocused());
	if (audio_active) {
		AudioEngine::Update();
	}
	if (Audio_Available() && audio_active) {
		Audio_Service_Streams();
		Shell_Load_Screen_Animate();
		Theme.AI();
		Speak_AI();
		Ambience::Update();
		UnitChatter::Update();
		Announce_Duck_Update();
		Spatial.Update();
		Credit_Tick_Service();
	} else {
		Spatial.Suspend();
	}
	Chat_Speech_Service();
	ScreenCapture_Service();

	/*
	 * Network game maintenance.
	 */
	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		IPX_Call_Back();
	}
}


/// <summary>
/// Handles the game maintenance while the random map generator is working.
/// The generator calls this routine through its callback pointer so that sound, music, and
/// network traffic keep flowing while a map is being built.
/// </summary>
/// <returns>bool; Should the map generation be abandoned?</returns>
bool MapGen_Call_Back(void)
{
	Call_Back();
	return(false);
}


static NetGlobal::RejectionCounters GlobalPacketRejections;


/// <summary>Records a rejected global packet.</summary>
static void Record_Global_Packet_Rejection(NetGlobal::DecodeError error)
{
	NetGlobal::RejectionRecord const record = GlobalPacketRejections.Record(error);
	if (record.ShouldLog) {
		DebugString("In-game global packet drop [%s]: %u\n", NetGlobal::Error_Name(error), record.Count);
	}
}


/// <summary>Resolves a registered packet source.</summary>
static NodeNameType * Session_Member_From_Address(IPXAddressClass const & address, int & player_index, NetGlobal::DecodeError & error)
{
	std::array<NetGlobal::Endpoint, MAX_PLAYERS> endpoints = {};
	std::array<NodeNameType *, MAX_PLAYERS> players = {};
	std::array<int, MAX_PLAYERS> player_indices = {};
	std::size_t count = 0;

	player_index = -1;
	for (int index = 0; index < Session.Players.Count(); index++) {
		NodeNameType * player = Session.Players[index];
		if (player != NULL && count < endpoints.size()) {
			endpoints[count] = {player->Address.Get_IP(), player->Address.Get_Port()};
			players[count] = player;
			player_indices[count] = index;
			count++;
		}
	}

	NetGlobal::Endpoint const source{address.Get_IP(), address.Get_Port()};
	NetGlobal::EndpointResolution const resolution = NetGlobal::Resolve_Sender(source, std::span<NetGlobal::Endpoint const>(endpoints.data(), count));
	error = resolution.Error;
	if (resolution.Error != NetGlobal::DecodeError::NONE || resolution.RosterIndex < 0) {
		return(NULL);
	}

	player_index = player_indices[resolution.RosterIndex];
	return(players[resolution.RosterIndex]);
}


/// <summary>Builds the membership facts used to validate a global packet.</summary>
static NetGlobal::ValidationContext Global_Validation_Context(NodeNameType const * sender)
{
	NetGlobal::ValidationContext context;
	for (int index = 0; index < Session.Players.Count(); index++) {
		NodeNameType const * player = Session.Players[index];
		if (player != NULL && player->Player.ID >= 0 && player->Player.ID < static_cast<int>(context.ActivePlayers.size())) {
			context.ActivePlayers[player->Player.ID] = true;
		}
	}

	if (sender != NULL) {
		context.SenderIsMember = true;
		context.SenderPlayerID = sender->Player.ID;
		context.SenderPlayerColor = sender->Player.Color;
	}
	context.MasterPlayerID = Session.Master_Player_ID();
	return(context);
}


/// <summary>
/// Handles the network maintenance for a network game.
/// This routine services the network connection and deals with the global packets that
/// have arrived -- players signing off, chat messages, kick proposals, movie skip votes, and
/// the loading progress the other machines report. It needs to be called as often as possible.
/// </summary>
void IPX_Call_Back(void)
{
	Windows_Message_Handler();

	Ipx.Service();

	// The dialog's heartbeats must keep going while a nested dialog owns the message loop.
	DesyncDialog.Service();

	/*
	**	Read packets only if the game is "closed", so we don't steal global
	**	messages from the connection dialogs.
	*/
	if (!Session.NetOpen) {
		for (int left = IPXManagerClass::GLOBAL_PER_PASS; left > 0 && Ipx.Get_Global_Message (&Session.GPacket, sizeof(Session.GPacket), &Session.GPacketlen, &Session.GAddress, &Session.GProductID); left--) {

			if (Session.GProductID == IPXGlobalConnClass::COMMAND_AND_CONQUER2) {
				int sender_index = -1;
				NetGlobal::DecodeError resolution_error = NetGlobal::DecodeError::SENDER_NOT_MEMBER;
				NodeNameType * sender = Session_Member_From_Address(Session.GAddress, sender_index, resolution_error);
				NetGlobal::ValidationContext const context = Global_Validation_Context(sender);
				NetGlobal::DecodeError error = NetGlobal::Validate_In_Game_Packet(Session.GPacket, Session.GPacketlen, context);
				if (error == NetGlobal::DecodeError::SENDER_NOT_MEMBER && resolution_error == NetGlobal::DecodeError::AMBIGUOUS_SENDER) {
					error = resolution_error;
				}

				if (error != NetGlobal::DecodeError::NONE) {
					Record_Global_Packet_Rejection(error);
				} else {
					switch (Session.GPacket.Command) {
						// The lobby's questions have no answer while a match runs.
						case NET_QUERY_GAME:
						case NET_QUERY_PLAYER:
							break;

						case NET_PROPOSE_KICK:
							error = Kick_Packet_Received(sender->Player.ID, static_cast<int>(Session.GPacket.Kick.KickeeID));
							if (error != NetGlobal::DecodeError::NONE) {
								Record_Global_Packet_Rejection(error);
							}
							break;

						case NET_SIGN_OFF:
							// The running match removes the player at one frame everywhere, through the drop agreement.
							Drop_Note_Absent(*sender, SEAT_LEFT);
							DesyncDialog.Notify_Player_Left(sender->Player.ID, sender->Name);
							break;

						case NET_MESSAGE:
							Chat_Receive(Session.GPacket, Session.GAddress);
							break;

						case NET_HOST_ANNOUNCE:
							if (Drop_Host_Announced(*sender)) {
								DebugString("%s (house %d) hosts the match\n", sender->Name, sender->Player.ID);
							} else {
								DebugString("Ignoring a host announcement from %s while house %d is master\n",
									sender->Name, Session.Master_Player_ID());
							}
							break;

						case NET_DESYNC_HEARTBEAT:
							DesyncDialog.Notify_Heartbeat(sender->Player.ID);
							break;

						case NET_DESYNC_CONTINUE:
							DesyncDialog.Notify_Continue();
							break;

						case NET_LOAD_GAME:
							SaveManager.Multiplayer_Load_Receive(Session.GPacket.LoadGame.Slot);
							break;

						case NET_PROGRESS_REPORT:
							DebugString("Received progress message - %d%% from %s\n", Session.GPacket.Progress.Percent, sender->Name);
							Progress.Set_Progress_Percent(sender_index, Session.GPacket.Progress.Percent);
							if (Session.GPacket.Progress.Percent < 100) {
								Session.LoadReports++;
							}
							break;

						case NET_READY_TO_GO:
							break;

						case NET_MOVIE_SKIP:
							MovieSkip::Receive(sender->Player.ID, Session.GPacket);
							break;

						default:
							Record_Global_Packet_Rejection(NetGlobal::DecodeError::INVALID_COMMAND);
							break;
					}
				}
			}

			Windows_Message_Handler();
			Ipx.Service();
		}
	}
}


/***********************************************************************************************
 * Source_From_Name -- Converts ASCII name into SourceType.                                    *
 *                                                                                             *
 *    This routine is used to convert an ASCII name representing a                             *
 *    SourceType into the actual SourceType value. Typically, this is                          *
 *    used when processing the scenario INI file.                                              *
 *                                                                                             *
 * INPUT:   name  -- The ASCII source name to process.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the SourceType represented by the name                                *
 *          specified.                                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
SourceType Source_From_Name(char const * name)
{
	if (name) {
		for (SourceType source = SOURCE_FIRST; source < SOURCE_COUNT; source++) {
			if (stricmp(SourceName[source], name) == 0) {
				return(source);
			}
		}
	}
	return(SOURCE_NONE);
}


/***********************************************************************************************
 * Name_From_Source -- retrieves the name for the given SourceType                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      source      SourceType to get the name for                                             *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      name of SourceType                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/15/1994 BR : Created.                                                                  *
 *=============================================================================================*/
char const * Name_From_Source(SourceType source)
{
	if ((unsigned)source < SOURCE_COUNT) {
		return(SourceName[source]);
	}
	return("None");
}


/***********************************************************************************************
 * Theater_From_Name -- Converts ASCII name into a theater number.                             *
 *                                                                                             *
 *    This routine converts an ASCII representation of a theater and converts it into a        *
 *    matching theater number. If no match was found, then THEATER_NONE is returned.           *
 *                                                                                             *
 * INPUT:   name  -- Pointer to ASCII name to convert.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the name converted into a theater number.                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/01/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
TheaterType Theater_From_Name(char const * name)
{
	TheaterType	index;

	//if (name) {
		for (index = THEATER_FIRST; index < THEATER_COUNT; index++) {
			if (stricmp(name, Theaters[index].Name) == 0) {
				return(index);
			}
		}
	//}
	return(THEATER_NONE);
}


/***********************************************************************************************
 * KN_To_Facing -- Converts a keyboard input number into a facing value.                       *
 *                                                                                             *
 *    This routine determine which compass direction is represented by the keyboard value      *
 *    provided. It is used for map scrolling and other directional control operations from     *
 *    the keyboard.                                                                            *
 *                                                                                             *
 * INPUT:   input -- The KN number to convert.                                                 *
 *                                                                                             *
 * OUTPUT:  Returns with the facing type that the keyboard number represents. If it could      *
 *          not be translated, then FACING_NONE is returned.                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/28/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
FacingType KN_To_Facing(int input)
{
	input &= ~(KN_ALT_BIT|KN_SHIFT_BIT|KN_CTRL_BIT);
	switch (input) {
		case KN_LEFT:
			return(FACING_W);

		case KN_RIGHT:
			return(FACING_E);

		case KN_UP:
			return(FACING_N);

		case KN_DOWN:
			return(FACING_S);

		case KN_UPLEFT:
			return(FACING_NW);

		case KN_UPRIGHT:
			return(FACING_NE);

		case KN_DOWNLEFT:
			return(FACING_SW);

		case KN_DOWNRIGHT:
			return(FACING_SE);

		default:
			break;
	}
	return(FACING_NONE);
}

#ifdef _DEBUG
/***************************************************************************
 * Map_Edit_Loop -- a mini-main loop for map edit mode only                *
 *                                                                         *
 * INPUT:                                                                  *
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   10/19/1994 BR : Created.                                              *
 *=========================================================================*/
bool Map_Edit_Loop(void)
{
	if (!Debug_Map) return false;

	/*
	**	Redraw the map.
	*/
	Map.Render();

	if (GameActive) {

		/*
		**	Update the display, unless we're inside a dialog.
		*/
		if (SpecialDialog == SDLG_NONE && GameInFocus) {

			Map.Flag_To_Redraw();

			/*
			**	Get user input (keys, mouse clicks).
			*/
			KeyNumType input;
			int x;
			int y;

			Map.Input(input, x, y);

			/*
			**	Process keypress.
			*/
			if (input != KN_NONE) {

				/*
				**
				*/
				int scroll_distance = 21;
				bool scroll = false;

				if (Keyboard->Down(Options.KeySelect1) || Keyboard->Down(Options.KeySelect2)) {
					scroll_distance = scroll_distance * 2.5f;
					scroll = true;
				}

				if (Keyboard->Down(Options.KeyForceAttack1) || Keyboard->Down(Options.KeyForceAttack2)) {
					if (Map.MapRect.Width <= Map.MapRect.Height) {
						scroll_distance = Map.MapRect.Height * CELL_LEPTON;
					} else {
						scroll_distance = Map.MapRect.Width * CELL_LEPTON;
					}
					scroll = true;
				}

				if (scroll) {
					if (input == KN_E_LEFT) {
						Map.Scroll_Map(FACING_W, scroll_distance, true);
					}
					if (input == KN_E_RIGHT) {
						Map.Scroll_Map(FACING_E, scroll_distance, true);
					}
					if (input == KN_E_UP) {
						Map.Scroll_Map(FACING_N, scroll_distance, true);
					}
					if (input == KN_E_DOWN) {
						Map.Scroll_Map(FACING_S, scroll_distance, true);
					}
					input = KN_NONE;
				}

				switch (input) {
					case KN_ESC:
					case KN_SPACE:
						SpecialDialog = SDLG_OPTIONS;
						break;

					/*
					 * Block use of the arrow keys, the interfere with the gadgets.
					 */
					case KN_LEFT:
					case KN_RIGHT:
					case KN_UP:
					case KN_DOWN:
						break;

					default:
						Keyboard_Process(input);
						break;
				};
			}

			/// ::Frame++;

			Map.Render();
			TacticalMap->AI();
		}

	}

	Call_Back();								// maintains Theme.AI() for music
//	Color_Cycle();

	Sleep(1);

	return(!GameActive);
}


/// <summary>
/// Resizes the tactical view to suit the map editor.
/// This routine reallocates the drawing surfaces and hands the map its new view dimensions,
/// so that the tactical display either takes over the whole screen for editing, or shrinks
/// back to leave room for the sidebar and the tab strip.
/// </summary>
/// <param name="flag">Should the tactical view expand to fill the entire screen?</param>
static void Resize_Tactical_View(bool flag)
{
	int _tab_height = Hud_Top_Height();
	int _sidebar_width = Hud_Side_Width();

	if (flag) {

		Rect hidden(0, 0, Options.ScreenWidth-_sidebar_width, Options.ScreenHeight);
		Rect comp(0, 0, Options.ScreenWidth, Options.ScreenHeight);
		Rect tile(0, 0, Options.ScreenWidth, Options.ScreenHeight);
		Rect sidebar(0, 0, _sidebar_width, Options.ScreenHeight);
		Allocate_Surfaces(hidden, comp, tile, sidebar);

		Rect view(0, 0, Options.ScreenWidth, Options.ScreenHeight);
		Map.Set_View_Dimensions(view);

		Sleep(2);

	} else {

		Rect hidden(0, 0, Options.ScreenWidth-_sidebar_width, Options.ScreenHeight);
		Rect comp(0, 0, Options.ScreenWidth-_sidebar_width, Options.ScreenHeight);
		Rect tile(0, 0, Options.ScreenWidth-_sidebar_width, Options.ScreenHeight);
		Rect sidebar(0, 0, _sidebar_width, Options.ScreenHeight);
		Allocate_Surfaces(hidden, comp, tile, sidebar);

		Rect view(0, _tab_height, Options.ScreenWidth-_sidebar_width, Options.ScreenHeight-_tab_height-Hud_Bottom_Height());
		Map.Set_View_Dimensions(view);

		Sleep(2);
	}
}


/***************************************************************************
 * Go_Editor -- Enables/disables the map editor                            *
 *                                                                         *
 * INPUT:                                                                  *
 *      flag      true = go into editor mode; false = go into game mode    *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   10/19/1994 BR : Created.                                              *
 *=========================================================================*/
void Go_Editor(bool flag)
{
	static bool _input_locked = false;

	Keyboard->Clear();

	/*
	 * Toggle the tactical view area.
	 */
	Resize_Tactical_View(flag);

	/*
	**	Go into Scenario Editor mode
	*/
	if (flag) {
		Debug_Map = true;
		Debug_Unshroud = true;

		/*
		 * Added otherwise scrolling does not work
		 */
		_input_locked = IgnoreInput;
		IgnoreInput = false;
		Scen->IsInputLocked = false;

		AllowVoice = false;

		/*
		**	Un-select any selected objects
		*/
		Unselect_All();
		Map.Abort_Drag_Select();

		/*
		**	Turn off the sidebar if it's on
		*/
		Map.Activate(0);

		/*
		**	Reset the map's Button list for the new mode
		*/
		Map.Init_IO();

		/*
		**	Force a complete redraw of the screen
		*/
		HiddenSurface->Fill(0);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		Map.Render();

	} else {

		/*
		**	Go into normal game mode
		*/
		Debug_Map = false;
		Debug_Unshroud = false;

		/*
		 * Added otherwise scrolling does not restore after editor switch.
		 */
		IgnoreInput = _input_locked;
		Scen->IsInputLocked = _input_locked;

		AllowVoice = true;

		/*
		**	Un-select any selected objects
		*/
		Unselect_All();
		Map.Abort_Drag_Select();

		/*
		**	Reset the map's Button list for the new mode
		*/
		Map.Init_IO();

		/*
		**	Force a complete redraw of the screen
		*/
		HiddenSurface->Fill(0);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		Map.Render();
	}

	Update_Visible_Surface(HiddenSurface);
}

#endif


/***********************************************************************************************
 * Unselect_All -- Causes all selected objects to become unselected.                           *
 *                                                                                             *
 *    This routine will unselect all objects that are currently selected.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Unselect_All(void)
{
	Beacon_Unselect();
	while (CurrentObject.Count()) {
		CurrentObject[0]->Unselect();
	}
}


/***********************************************************************************************
 * Fetch_Techno_Type -- Convert type and ID into TechnoTypeClass pointer.                      *
 *                                                                                             *
 *    This routine will convert the supplied RTTI type number and the ID value into a valid    *
 *    TechnoTypeClass pointer. If there is an error in conversion, then NULL is returned.      *
 *                                                                                             *
 * INPUT:   type  -- RTTI type of the techno class object.                                     *
 *                                                                                             *
 *          id    -- Integer representation of the techno sub type number.                     *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the techno type class object specified or NULL if the    *
 *          conversion could not occur.                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
TechnoTypeClass const * Fetch_Techno_Type(RTTIType type, int id)
{
	switch (type) {
		case RTTI_UNITTYPE:
		case RTTI_UNIT:
			if (id >= 0 && id < UnitTypes.Count()) {
				return(TechnoTypeClass *)(UnitTypes[id]);
			}
			break;

		case RTTI_BUILDINGTYPE:
		case RTTI_BUILDING:
			if (id >= 0 && id < BuildingTypes.Count()) {
				return(TechnoTypeClass *)(BuildingTypes[id]);
			}
			break;

		case RTTI_INFANTRYTYPE:
		case RTTI_INFANTRY:
			if (id >= 0 && id < InfantryTypes.Count()) {
				return(TechnoTypeClass *)(InfantryTypes[id]);
			}
			break;

		case RTTI_AIRCRAFTTYPE:
		case RTTI_AIRCRAFT:
			if (id >= 0 && id < AircraftTypes.Count()) {
				return(TechnoTypeClass *)(AircraftTypes[id]);
			}
			break;

		default:
			break;
	}
	return(NULL);
}


/***************************************************************************
 * DISK_SPACE_AVAILABLE -- returns bytes of free disk space                *
 *                                                                         *
 * INPUT:      none                                                        *
 *                                                                         *
 * OUTPUT:     returns amount of free disk space                           *
 *                                                                         *
 * HISTORY:                                                                *
 *   08/11/1995 PWG : Created.                                             *
 *=========================================================================*/
unsigned int Disk_Space_Available(void)
{
	ULARGE_INTEGER freebytecount;		// Free bytes on disk available to caller (caller may not have access to entire disk).
	ULARGE_INTEGER totalbytecount;		// Total bytes on disk.
	ULARGE_INTEGER totalfreebytecount;
	unsigned int diskspace;

	/// This pointer is declared as returning bool, where the API it is bound to returns BOOL.
	bool (__stdcall *getfreediskspaceex) (LPCTSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER);

	DebugString("Checking available disk space\n");

	/*
	 * Measured where the game's saved games will actually go, which is not the current
	 * directory once a player has one of their own.
	 */
	std::string const user_directory = User_File_Write_Name("");
	LPCTSTR const disk = user_directory.empty() ? NULL : user_directory.c_str();

	// Get the free disk space on the drive.
	// NOTE IML: For Win'95, must query for support for GetDiskFreeSpaceEx before using it - otherwise use GetDiskFreeSpace().
	HINSTANCE kernel = GetModuleHandle("KERNEL32.DLL");
	if (kernel != NULL) {
		getfreediskspaceex = (bool (_stdcall*) (LPCTSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER)) GetProcAddress (kernel, "GetDiskFreeSpaceExA");
		if (getfreediskspaceex != NULL) {

			DebugString("Using GetDiskFreeSpaceEx\n");

			// NOTE: This function uses GetDiskFreeSpaceEx() and therefore assumes Win '95 OSR2 or greater.
			if (!getfreediskspaceex(disk, &freebytecount, &totalbytecount, &totalfreebytecount)) {
				DWORD const error = GetLastError();
				DebugString("GetDiskFreeSpaceEx failed with error code %d - %s\n", error, Last_Error_Text(error));
			} else {
				/// Convert to a 32-bit integer.
				diskspace = int(((int)freebytecount.LowPart + ((int)freebytecount.HighPart * (double)((__int64)UINT_MAX + 1))) / (double)1024);
				DebugString("Free disk space is %d Mb\n", diskspace / 1024);
				return(diskspace);
			}
		} else {
			DWORD const error = GetLastError();
			DebugString("GetProcAddress failed with error code %d - %s\n", error, Last_Error_Text(error));
		}
	} else {
		DebugString("Failed to get module handle for KERNEL32.DLL\n");
	}

	DWORD sectorspercluster, bytespersector, freeclustercount, totalclustercount;

	// The Ex version is not available. Use the Win'95 version.
	// QUESTION: SDK docs say that values returned by this function are erroneous if partition > 2Gb.
	//				 Does that mean that the partition is guaranteed to be <= 2Gb if Ex is not available?

	if (GetDiskFreeSpace(disk, &sectorspercluster, &bytespersector, &freeclustercount, &totalclustercount)) {
		diskspace = ((sectorspercluster * bytespersector) / 1024) * freeclustercount;
		DebugString("Free disk space is %d Mb\n", diskspace / 1024);
		return(diskspace);
	}

	return(0);
}


/***********************************************************************************************
 * Crate_From_Name -- Given a crate name convert it to a crate type.                           *
 *                                                                                             *
 *    Use this routine to convert an ASCII crate name into a crate type. If no match could     *
 *    be found, then CRATE_MONEY is assumed.                                                   *
 *                                                                                             *
 * INPUT:   name  -- Pointer to the crate name text to convert into a crate type.              *
 *                                                                                             *
 * OUTPUT:  Returns with the crate name converted into a crate type.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/12/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
CrateType Crate_From_Name(char const * name)
{
	if (name != NULL) {
		for (CrateType crate = CRATE_FIRST; crate < CRATE_COUNT; crate++) {
			if (stricmp(name, CrateNames[crate]) == 0) return(crate);
		}
	}
	return(CRATE_MONEY);
}


/***********************************************************************************************
 * Owner_From_Name -- Convert an owner name into a bitfield.                                   *
 *                                                                                             *
 *    This will take an owner specification and convert it into a bitfield that represents     *
 *    it. Sometimes this will be just a single house bit, but other times it could be          *
 *    all the allies or soviet house bits combined.                                            *
 *                                                                                             *
 * INPUT:   text  -- Pointer to the text to convert into a house bitfield.                     *
 *                                                                                             *
 * OUTPUT:  Returns with the houses specified. The value is in the form of a bit field with    *
 *          one bit per house type.                                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/12/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int Owner_From_Name(char const * text)
{
	int ownable = 0;
	HousesType h = HouseTypeClass::From_Name(text);
	if (h != HOUSE_NONE) {
		ownable |= (1 << h);
	}
	return(ownable);
}


static DestructionShake::State _DestructionShake;

static bool Destruction_Shake_Allowed(void)
{
	return(AccessOptions.ScreenShake && !Spawner_Frame_Checksum());
}

static int Pick_Destruction_Offset(int min_v, int max_v)
{
	return(NonCriticalRandomNumber(min_v, max_v));
}


/***********************************************************************************************
 * Shake_The_Screen -- Dispatcher that shakes the screen.                                      *
 *                                                                                             *
 *    This routine will shake the game screen the number of shakes requested.                  *
 *                                                                                             *
 * INPUT:   shakes   -- The number of shakes to shake the screen.                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/04/1996 BWG : Created.                                                                 *
 *=============================================================================================*/
void Shake_The_Screen(int shakes)
{
	Shake_The_Screen(shakes, NULL);
}


void Shake_The_Screen(int shakes, TechnoTypeClass const * type)
{
	bool const can_shake = (type != NULL) ? type->CanShakeScreen : true;
	int const min_x = (type != NULL) ? type->ShakeScreenMinX : DestructionShake::DEFAULT_MIN_X;
	int const max_x = (type != NULL) ? type->ShakeScreenMaxX : DestructionShake::DEFAULT_MAX_X;
	int const min_y = (type != NULL) ? type->ShakeScreenMinY : DestructionShake::DEFAULT_MIN_Y;
	int const max_y = (type != NULL) ? type->ShakeScreenMaxY : DestructionShake::DEFAULT_MAX_Y;
	DestructionShake::Trigger(_DestructionShake, shakes, can_shake, min_x, max_x, min_y, max_y,
		Destruction_Shake_Allowed(), Spawner_Render_Clock_Ms(), Pick_Destruction_Offset);
}


void Shake_For_Warhead(WarheadTypeClass const * warhead)
{
	if (warhead == NULL || !WarheadFX::Has_Screen_Shake(warhead->ShakeXlo, warhead->ShakeXhi, warhead->ShakeYlo, warhead->ShakeYhi)) {
		return;
	}
	DestructionShake::Trigger(_DestructionShake, 1, true,
		warhead->ShakeXlo, warhead->ShakeXhi, warhead->ShakeYlo, warhead->ShakeYhi,
		Destruction_Shake_Allowed(), Spawner_Render_Clock_Ms(), Pick_Destruction_Offset);
}


void Step_Destruction_Shake(void)
{
	DestructionShake::Step_If_Due(_DestructionShake, Destruction_Shake_Allowed(),
		Spawner_Render_Clock_Ms(), Pick_Destruction_Offset);
}


void Destruction_Shake_Offset(int & dx, int & dy)
{
	DestructionShake::Read_Offset(_DestructionShake, Destruction_Shake_Allowed(), dx, dy);
}


void Clear_Destruction_Shake(void)
{
	_DestructionShake.Clear();
}


namespace {

struct PendingCleanScreenshot
{
	std::string FullPath;
	std::string ShortName;
	bool HasAreaCrop = false;
	int AreaX = 0;
	int AreaY = 0;
	int AreaW = 0;
	int AreaH = 0;
	int FrameW = 0;
	int FrameH = 0;
};

std::deque<PendingCleanScreenshot> _PendingCleanShots;
ScreenCapLogic::AreaSelectState _AreaSelect;
bool _AreaConsumeEscUp = false;
bool _AreaConsumeRButtonUp = false;

bool In_Live_Tactical_View(void)
{
	return(ScenarioActive && !Shell_Screen_Is_Open() && !Movie_Is_Playing() && _dialog_count == 0 && SpecialDialog == SDLG_NONE);
}

bool Capture_Shot_Harness_Active(void)
{
	return(Shell_Shot_Folder() != nullptr || Holo_Shot_Folder() != nullptr || PreviewFilm::Running);
}

bool Pick_Next_Screenshot_File(std::string & full_path, std::string & short_name)
{
	ScreenCapLogic::Timestamp const ts = Image_Current_Local_Timestamp();
	short_name = ScreenCapLogic::Pick_Timestamp_Name(ts, [&](std::string const & candidate) {
		std::string const rel_path = std::string("Screenshots\\") + candidate;
		full_path = User_File_Write_Name(rel_path.c_str());
		return(ScreenCapture_Path_Taken(full_path.c_str()));
	});
	return(!short_name.empty() && ScreenCapture_Ensure_Directory(full_path.c_str()));
}

bool Capture_Clipboard_Enabled(void)
{
	return(ScreenCapLogic::Clipboard_Allowed(
		CaptureOptions.CopyToClipboard,
		Spawner_Background(),
		Spawner_Benchmark_Frames() > 0,
		Spawner_Frame_Checksum(),
		Capture_Shot_Harness_Active()));
}

void Capture_Frame_Size(int & frame_w, int & frame_h)
{
	VideoScaleInfo const & scale = Video_Get_Scale_Info();
	frame_w = scale.GameWidth > 0 ? scale.GameWidth : (HiddenSurface != NULL ? HiddenSurface->Get_Width() : 0);
	frame_h = scale.GameHeight > 0 ? scale.GameHeight : (HiddenSurface != NULL ? HiddenSurface->Get_Height() : 0);
}

void Sync_Area_Overlay(void)
{
	Backend_Set_Area_Select_Overlay(
		_AreaSelect.Active(),
		_AreaSelect.Dragging(),
		_AreaSelect.StartX,
		_AreaSelect.StartY,
		_AreaSelect.CurX,
		_AreaSelect.CurY,
		_AreaSelect.FrameW,
		_AreaSelect.FrameH);
	Video_Mark_Dirty();
}

bool Request_Area_Png(char const * full_path, char const * short_name, int x, int y, int width, int height, int frame_w, int frame_h)
{
	Video_Mark_Dirty();
	return(Backend_Request_Screenshot_Report(
		full_path,
		short_name,
		x,
		y,
		width,
		height,
		frame_w,
		frame_h,
		Capture_Clipboard_Enabled(),
		false,
		true));
}

}	// namespace


bool ScreenCapture_Path_Taken(char const * full_path)
{
	if (full_path == NULL || full_path[0] == '\0') {
		return(true);
	}
	for (PendingCleanScreenshot const & entry : _PendingCleanShots) {
		if (_stricmp(entry.FullPath.c_str(), full_path) == 0) {
			return(true);
		}
	}
	if (GetFileAttributesA(full_path) != INVALID_FILE_ATTRIBUTES) {
		return(true);
	}
	return(Backend_Is_Screenshot_Path_Pending(full_path));
}


bool ScreenCapture_Ensure_Directory(char const * full_path)
{
	if (full_path == NULL || full_path[0] == '\0') {
		return(false);
	}
	std::filesystem::path const dir = std::filesystem::path(full_path).parent_path();
	if (dir.empty()) {
		return(true);
	}
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);
	return(!ec && std::filesystem::is_directory(dir, ec));
}


bool ScreenCapture_Request_Png(char const * full_path, char const * short_name)
{
	VideoScaleInfo const & scale = Video_Get_Scale_Info();
	bool const copy_clipboard = Capture_Clipboard_Enabled();
	Video_Mark_Dirty();
	return(Backend_Request_Screenshot_Report(
		full_path,
		short_name,
		scale.DestX,
		scale.DestY,
		scale.DestWidth,
		scale.DestHeight,
		scale.DrawableWidth,
		scale.DrawableHeight,
		copy_clipboard,
		true,
		false));
}


void ScreenCapture_Trigger(void)
{
	std::string full_path;
	std::string short_name;
	if (!Pick_Next_Screenshot_File(full_path, short_name)) {
		ScreenCapture_Show_Message(false, NULL);
		return;
	}

	// If an earlier screenshot toast is still visible on the tactical screen, wait until
	// GScreenClass::Render() redraws without it so the toast is never burned into the next PNG.
	if (In_Live_Tactical_View() && Session.Messages.Get_Label(SCREENSHOT_MESSAGE_ID) != NULL) {
		if (_PendingCleanShots.size() >= ScreenCapLogic::MAX_DEFERRED_SHOTS) {
			ScreenCapture_Show_Message(false, NULL);
			return;
		}
		_PendingCleanShots.push_back({std::move(full_path), short_name});
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return;
	}

	if (!ScreenCapture_Request_Png(full_path.c_str(), short_name.c_str())) {
		ScreenCapture_Show_Message(false, NULL);
		return;
	}
	if (In_Live_Tactical_View()) {
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
}


void ScreenCapture_Trigger_Clean(void)
{
	if (!In_Live_Tactical_View()) {
		return;
	}
	Rect const & area = Tactical_Screen_Rect();
	if (!area.Is_Valid()) {
		ScreenCapture_Show_Message(false, NULL);
		return;
	}
	int frame_w = 0;
	int frame_h = 0;
	Capture_Frame_Size(frame_w, frame_h);
	if (frame_w < 2 || frame_h < 2) {
		ScreenCapture_Show_Message(false, NULL);
		return;
	}

	std::string full_path;
	std::string short_name;
	if (!Pick_Next_Screenshot_File(full_path, short_name)) {
		ScreenCapture_Show_Message(false, NULL);
		return;
	}

	Video_Mark_Dirty();
	if (!Backend_Request_Clean_Screenshot_Report(
		full_path.c_str(),
		short_name.c_str(),
		area.X,
		area.Y,
		area.Width,
		area.Height,
		frame_w,
		frame_h,
		Capture_Clipboard_Enabled())) {
		ScreenCapture_Show_Message(false, NULL);
		return;
	}
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


void ScreenCapture_Cancel_Area_Select(void)
{
	if (!_AreaSelect.Active()) {
		return;
	}
	_AreaSelect.Cancel();
	if (MainWindow != NULL && GetCapture() == MainWindow && !Spawner_Background()) {
		ReleaseCapture();
	}
	Sync_Area_Overlay();
	if (In_Live_Tactical_View()) {
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
}


bool ScreenCapture_Is_Area_Selecting(void)
{
	return(_AreaSelect.Active());
}


void ScreenCapture_Start_Area_Select(void)
{
	if (_AreaSelect.Active()) {
		ScreenCapture_Cancel_Area_Select();
		return;
	}
	int frame_w = 0;
	int frame_h = 0;
	Capture_Frame_Size(frame_w, frame_h);
	if (frame_w < 2 || frame_h < 2) {
		return;
	}
	// Cancel any in-progress game bandbox without altering current unit selection.
	if (GameActive && MouseCursor != NULL) {
		Map.Abort_Drag_Select();
	}
	int const cur_x = (Keyboard != NULL) ? Get_Mouse_X() : frame_w / 2;
	int const cur_y = (Keyboard != NULL) ? Get_Mouse_Y() : frame_h / 2;
	_AreaConsumeEscUp = false;
	_AreaConsumeRButtonUp = false;
	_AreaSelect.Start(cur_x, cur_y, frame_w, frame_h);
	Sync_Area_Overlay();
}


bool ScreenCapture_Trigger_Area_Rect(int x, int y, int width, int height)
{
	int frame_w = 0;
	int frame_h = 0;
	Capture_Frame_Size(frame_w, frame_h);
	ScreenCapLogic::CropRect const area = ScreenCapLogic::Normalize_Area_Rect(x, y, x + width, y + height, frame_w, frame_h);
	if (area.Width <= 0 || area.Height <= 0) {
		return(false);
	}

	std::string full_path;
	std::string short_name;
	if (!Pick_Next_Screenshot_File(full_path, short_name)) {
		ScreenCapture_Show_Message(false, NULL);
		return(false);
	}

	if (In_Live_Tactical_View() && Session.Messages.Get_Label(SCREENSHOT_MESSAGE_ID) != NULL) {
		if (_PendingCleanShots.size() >= ScreenCapLogic::MAX_DEFERRED_SHOTS) {
			ScreenCapture_Show_Message(false, NULL);
			return(false);
		}
		PendingCleanScreenshot req;
		req.FullPath = std::move(full_path);
		req.ShortName = std::move(short_name);
		req.HasAreaCrop = true;
		req.AreaX = area.X;
		req.AreaY = area.Y;
		req.AreaW = area.Width;
		req.AreaH = area.Height;
		req.FrameW = frame_w;
		req.FrameH = frame_h;
		_PendingCleanShots.push_back(std::move(req));
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}

	if (!Request_Area_Png(full_path.c_str(), short_name.c_str(), area.X, area.Y, area.Width, area.Height, frame_w, frame_h)) {
		ScreenCapture_Show_Message(false, NULL);
		return(false);
	}
	if (In_Live_Tactical_View()) {
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}
	return(true);
}


bool ScreenCapture_Handle_Window_Message(void * hwnd_raw, unsigned int message, uintptr_t wparam, intptr_t lparam)
{
	if (!_AreaSelect.Active()) {
		if (_AreaConsumeEscUp && (message == WM_KEYUP || message == WM_SYSKEYUP) && wparam == VK_ESCAPE) {
			_AreaConsumeEscUp = false;
			return(true);
		}
		if (_AreaConsumeRButtonUp && message == WM_RBUTTONUP) {
			_AreaConsumeRButtonUp = false;
			return(true);
		}
		return(false);
	}

	HWND const hwnd = static_cast<HWND>(hwnd_raw);
	switch (message) {
		case WM_LBUTTONDOWN: {
			int const x = GET_X_LPARAM(lparam);
			int const y = GET_Y_LPARAM(lparam);
			_AreaSelect.Mouse_Down(x, y);
			if (hwnd != NULL && !Spawner_Background()) {
				SetCapture(hwnd);
			}
			Sync_Area_Overlay();
			return(true);
		}

		case WM_MOUSEMOVE: {
			int const x = GET_X_LPARAM(lparam);
			int const y = GET_Y_LPARAM(lparam);
			_AreaSelect.Mouse_Move(x, y);
			Sync_Area_Overlay();
			return(true);
		}

		case WM_LBUTTONUP: {
			int const x = GET_X_LPARAM(lparam);
			int const y = GET_Y_LPARAM(lparam);
			if (hwnd != NULL && GetCapture() == hwnd && !Spawner_Background()) {
				ReleaseCapture();
			}
			ScreenCapLogic::CropRect area = {};
			bool const valid = _AreaSelect.Mouse_Up(x, y, area);
			Sync_Area_Overlay();
			if (valid) {
				ScreenCapture_Trigger_Area_Rect(area.X, area.Y, area.Width, area.Height);
			} else if (In_Live_Tactical_View()) {
				Map.Flag_To_Redraw(GS_REDRAW_ALL);
			}
			return(true);
		}

		case WM_RBUTTONDOWN:
			_AreaConsumeRButtonUp = true;
			ScreenCapture_Cancel_Area_Select();
			return(true);

		case WM_RBUTTONUP:
			_AreaConsumeRButtonUp = false;
			ScreenCapture_Cancel_Area_Select();
			return(true);

		case WM_LBUTTONDBLCLK:
		case WM_RBUTTONDBLCLK:
		case WM_MBUTTONDOWN:
		case WM_MBUTTONUP:
		case WM_MBUTTONDBLCLK:
		case WM_XBUTTONDOWN:
		case WM_XBUTTONUP:
		case WM_MOUSEWHEEL:
		case WM_MOUSEHWHEEL:
			return(true);

		case WM_KEYDOWN:
		case WM_SYSKEYDOWN:
			if (wparam == VK_ESCAPE) {
				_AreaConsumeEscUp = true;
				ScreenCapture_Cancel_Area_Select();
				return(true);
			}
			return(false);

		case WM_KEYHOLD_KEY:
			if ((wparam & 0xFFu) == VK_ESCAPE) {
				if ((wparam & WWKEY_RLS_BIT) == 0) {
					ScreenCapture_Cancel_Area_Select();
				}
				return(true);
			}
			return(false);

		case WM_CAPTURECHANGED:
			if (_AreaSelect.Dragging()) {
				ScreenCapture_Cancel_Area_Select();
			}
			return(false);

		default:
			return(false);
	}
}


bool ScreenCapture_Try_Hotkey(int key)
{
	if ((key & WWKEY_RLS_BIT) != 0) {
		return(false);
	}
	int const lookup = key & (0xFF | WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT);
	if (lookup == KN_NONE || !HotkeyCommands.Is_Present(lookup)) {
		return(false);
	}
	CommandClass const * cmd = HotkeyCommands[lookup];
	if (cmd == NULL || cmd->Get_Unique_Name() == NULL) {
		return(false);
	}
	char const * const name = cmd->Get_Unique_Name();
	if (strcmp(name, "ScreenCapture") != 0
		&& strcmp(name, "ScreenCaptureClean") != 0
		&& strcmp(name, "ScreenCaptureArea") != 0
		&& strcmp(name, "ClipRecordToggle") != 0
		&& strcmp(name, "ClipSaveBuffer") != 0
		&& strcmp(name, "PerfMonitorCycle") != 0
		&& strcmp(name, "PerfMonitorLogToggle") != 0) {
		return(false);
	}
	KeyHold_Note_Command((unsigned)lookup, cmd);
	cmd->Execute();
	return(true);
}


unsigned short ScreenCapture_Bound_Key(void)
{
	for (int index = 0; index < HotkeyCommands.Count(); ++index) {
		CommandClass const * cmd = HotkeyCommands.Fetch_By_Position(index);
		if (cmd != NULL && cmd->Get_Unique_Name() != NULL && strcmp(cmd->Get_Unique_Name(), "ScreenCapture") == 0) {
			return(static_cast<unsigned short>(HotkeyCommands.Fetch_ID_By_Position(index)));
		}
	}
	return(0);
}


bool ScreenCapture_Suppress_Toast(void)
{
	return(!_PendingCleanShots.empty() || Backend_Has_Uncaptured_Player_Screenshot());
}


bool ScreenCapture_Wants_Render(void)
{
	return(!_PendingCleanShots.empty() || _AreaSelect.Active());
}


void ScreenCapture_Flush_Clean_Requests(void)
{
	while (!_PendingCleanShots.empty()) {
		PendingCleanScreenshot req = std::move(_PendingCleanShots.front());
		_PendingCleanShots.pop_front();
		bool const ok = req.HasAreaCrop
			? Request_Area_Png(req.FullPath.c_str(), req.ShortName.c_str(), req.AreaX, req.AreaY, req.AreaW, req.AreaH, req.FrameW, req.FrameH)
			: ScreenCapture_Request_Png(req.FullPath.c_str(), req.ShortName.c_str());
		if (!ok) {
			ScreenCapture_Show_Message(false, NULL);
		}
	}
}


void ScreenCapture_Show_Message(bool ok, char const * short_name)
{
	std::string const msg = Image_Format_Screenshot_Message(ok, Fetch_String(TXT_SCREENSHOT_SAVED), Fetch_String(TXT_SCREENSHOT_FAILED), short_name);
	DebugString("Screenshot: %s\n", msg.c_str());
	if (!ScenarioActive || Rule == NULL || Shell_Screen_Is_Open() || Movie_Is_Playing()) {
		return;
	}
	int const scheme = (PlayerPtr != NULL) ? PlayerPtr->Scheme : 0;
	Session.Messages.Add_Message(NULL, SCREENSHOT_MESSAGE_ID, msg.c_str(), scheme,
		TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), TICKS_PER_SECOND * 4);
	Map.Flag_To_Redraw();
}


void PerfMon_Show_Toast(char const * msg)
{
	if (msg == nullptr || msg[0] == '\0') {
		return;
	}
	if (!ScenarioActive || Rule == NULL || Shell_Screen_Is_Open() || Movie_Is_Playing()) {
		return;
	}
	int const scheme = (PlayerPtr != NULL) ? PlayerPtr->Scheme : 0;
	Session.Messages.Add_Message(NULL, SCREENSHOT_MESSAGE_ID + 1, msg, scheme,
		TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), TICKS_PER_SECOND * 4);
	Map.Flag_To_Redraw();
}


void ScreenCapture_Service(void)
{
	if (!_PendingCleanShots.empty() && !In_Live_Tactical_View()) {
		ScreenCapture_Flush_Clean_Requests();
	}
	bool ok = false;
	std::string display_name;
	while (Backend_Take_Screenshot_Status(ok, display_name)) {
		ScreenCapture_Show_Message(ok, display_name.c_str());
	}
	static bool was_suppressing = false;
	bool const now_suppressing = ScreenCapture_Suppress_Toast();
	if (was_suppressing && !now_suppressing && ScenarioActive && Session.Messages.Get_Label(SCREENSHOT_MESSAGE_ID) != NULL) {
		Map.Flag_To_Redraw();
	}
	was_suppressing = now_suppressing;
	ClipCapture_Service();
}


std::string ScreenCapture_Folder_Path(void)
{
	std::string const raw = User_File_Write_Name("Screenshots");
	std::error_code ec;
	std::filesystem::path const abs = std::filesystem::absolute(std::filesystem::path(raw), ec);
	return(ec ? raw : abs.string());
}


bool ScreenCapture_Open_Folder(void)
{
	if (!ScreenCapLogic::Folder_Open_Allowed(
		Spawner_Background(),
		Spawner_Benchmark_Frames() > 0,
		Spawner_Frame_Checksum(),
		Capture_Shot_Harness_Active())) {
		return(false);
	}
	std::string const folder = ScreenCapture_Folder_Path();
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::path(folder), ec);
	if (ec || !std::filesystem::is_directory(std::filesystem::path(folder), ec)) {
		return(false);
	}
	std::string const args = "\"" + folder + "\"";
	return(reinterpret_cast<INT_PTR>(ShellExecuteA(nullptr, "open", "explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL)) > 32);
}


/***********************************************************************************************
 * List_Copy -- Makes a copy of a cell offset list.                                            *
 *                                                                                             *
 *    This routine will make a copy of a cell offset list. It will only copy the significant   *
 *    elements of the list limited by the maximum length specified.                            *
 *                                                                                             *
 * INPUT:   source   -- Pointer to a cell offset list.                                         *
 *                                                                                             *
 *          len      -- The maximum number of cell offset elements to store in to the          *
 *                      destination list pointer.                                              *
 *                                                                                             *
 *          dest     -- Pointer to the destination list to store the copy into.                *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Ensure that the destination list is large enough to hold the list copy.         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/04/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void List_Copy(Cell const * source, int len, Cell * dest)
{
	if (source == NULL || dest == NULL) {
		return;
	}

	while (len > 0) {
		*dest = *source;
		if (*dest == REFRESH_EOL) return;
		dest++;
		source++;
		len--;
	}

	/// Terminate the list.
	*(dest-1) = REFRESH_EOL;
}


/// <summary>
/// Converts an ASCII name into a VQType.
/// This routine is used when processing the movie names found in the scenario INI file.
/// </summary>
/// <param name="name">Pointer to the ASCII movie name to convert.</param>
/// <returns>Returns with the movie that matches the name. VQ_NONE is returned if there is
/// no match.</returns>
VQType VQ_From_Name(char const * name)
{
	if (name != NULL && strcmpi("<none>", name)) {
		for (int movie = 0; movie < Movies.Count(); movie++) {
			if (stricmp(name, Movies[movie]) == 0) return(VQType(movie));
		}
	}
	return(VQ_NONE);
}


/// <summary>
/// Converts an ASCII name into a LandType.
/// This routine is used when processing the terrain land type specified in an INI file.
/// </summary>
/// <param name="name">Pointer to the ASCII name to convert.</param>
/// <returns>Returns with the land type that matches the name. LAND_NONE is returned if
/// there is no match.</returns>
LandType Land_From_Name(char const * name)
{
	if (name != NULL && strcmpi("<none>", name)) {
		for (LandType land = LAND_FIRST; land < LAND_COUNT; land++) {
			if (stricmp(LandName[land], name) == 0) return(land);
		}
	}
	return(LAND_NONE);
}


/// <summary>
/// Converts a land type into its ASCII name.
/// This routine is used when writing a terrain land type back out to an INI file.
/// </summary>
/// <param name="land">The land type to fetch the name of.</param>
/// <returns>Returns with a pointer to the name of the land type. An illegal land type
/// fetches the "none" name instead.</returns>
char const * Name_From_Land(LandType land)
{
	if ((unsigned)land < LAND_COUNT) {
		return(LandName[land]);
	}
	return("<none>");
}


/// <summary>
/// Converts an ASCII name into a SpeedType.
/// This routine is used when processing the movement speed specified in an INI file.
/// </summary>
/// <param name="name">Pointer to the ASCII name to convert.</param>
/// <returns>Returns with the speed type that matches the name. SPEED_NONE is returned if
/// there is no match.</returns>
SpeedType Speed_From_Name(char const * name)
{
	if (name != NULL && strcmpi("<none>", name)) {
		for (SpeedType speed = SPEED_FIRST; speed < SPEED_COUNT; speed++) {
			if (stricmp(SpeedName[speed], name) == 0) return(speed);
		}
	}
	return(SPEED_NONE);
}


/// <summary>
/// Converts a speed type into its ASCII name.
/// This routine is used when writing a movement speed back out to an INI file.
/// </summary>
/// <param name="speed">The speed type to fetch the name of.</param>
/// <returns>Returns with a pointer to the name of the speed type. An illegal speed type
/// fetches the "none" name instead.</returns>
char const * Name_From_Speed(SpeedType speed)
{
	if ((unsigned)speed < SPEED_COUNT) {
		return(SpeedName[speed]);
	}
	return("<none>");
}


/// <summary>
/// Writes the multiplayer connection statistics out to a text file.
/// Use this routine to dump the round trip times, resends, stalls, and packet loss that
/// were recorded for each player. Only an internet game is reported upon.
/// </summary>
void Print_MP_Stats(void)
{
	if (Session.Type == GAME_INTERNET) {
		FILE *file = fopen("mpstats.txt", "wt");
		if (file != NULL) {
			fprintf(file, "Frames: %d\n", Frame);

			fprintf(file, "Average FPS: %d\n", SecondsPassed != 0 ? TotalFrames / SecondsPassed : 0);
			fprintf(file, "Max MaxAhead: %d\n", Session.MaxMaxAhead);
			fprintf(file, "Latency setting: %d\n", Session.LatencyFudge);
			fprintf(file, "Game speed setting: %d\n", Options.GameSpeed);

			if (PacketTransport != NULL) {
				for (int i = 0; i < PacketTransport->Get_Num_Local_Addresses(); i++) {
					unsigned char *addr = PacketTransport->Get_Local_Address(i);
					if (addr != NULL) {
						unsigned int a = *(unsigned int *)addr;
						fprintf(file, "Local address: %d.%d.%d.%d\n", (a) & 0xFF, (a >> 8) & 0xFF, (a >> 16) & 0xFF, (a >> 24) & 0xFF);
					}
				}
			}

			for (int i = 0; i < MAX_PLAYERS; i++) {

				MPStatsType &stats = Session.ConnectionStats[i];;
				if (stats.Name[0] == '\0') {
					continue;
				}

				fprintf(file, "\nName: %s\n", stats.Name);
				fprintf(file, "Address: %s\n", stats.Address.As_String());
				fprintf(file, "Max avg round trip: %d\n", stats.MaxAvgRoundTrip);
				fprintf(file, "Max round trip: %d\n", stats.MaxRoundTrip);
				fprintf(file, "Resends: %d\n", stats.Resends);
				fprintf(file, "Frame sync stalls: %d\n", stats.FrameSyncStalls);
				fprintf(file, "Command cound stalls: %d\n", stats.CommandCountStalls);
				fprintf(file, "Lost: %d\n", stats.Lost);
				fprintf(file, "Percent lost: %d\n", stats.PercentLost);
			}

			fclose(file);
		}
	}
}
