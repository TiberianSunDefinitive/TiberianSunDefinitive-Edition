/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "autosave.h"
#include "mpload.h"

#include <string>

/*
 * The save and load policy of a running game: when a save is written and under which name,
 * and how every machine of a network match agrees to load one. Serialization stays in
 * saveload.cpp.
 */
class SaveManagerClass
{
	public:

		AutosaveClass Autosave;
		MultiplayerLoadClass MultiplayerLoad;

		bool Request_Save_Game(char const * file_name, char const * descr, bool quiet = false);
		void Request_Quick_Save(void);

		// The quick save of this kind of game was written in the running match and can be loaded.
		bool Quick_Load_Ready(void) const;
		// Loads the running match's quick save in place of the game; false if it failed partway.
		bool Perform_Quick_Load(void);
		// A scenario started or a save other than the quick save was loaded: a new match begins.
		void Quick_Save_Begin_Match(void);
		bool Quick_Load_In_Progress(void) const {return(QuickLoadInProgress);}
		bool Request_Multiplayer_Save(char const * descr, bool quiet);
		bool Request_Player_Save(void);
		void Post_Save_Notice(int text);
		// A loaded save without its map picture, as after a cloud restore, gets one drawn from the battlefield.
		void Restore_Thumbnail(char const * file_name);

		void Reset_Multiplayer_Save_State(void);
		void Disable_Multiplayer_Saving(void);
		bool Is_Multiplayer_Saving_Allowed(void) const;
		void Multiplayer_Saves_Begin_Match(bool resumed);

		bool Multiplayer_Load_Is_Allowed(void) const;
		bool Multiplayer_Load_Prompt(void);
		bool Multiplayer_Load_Request(int slot);
		void Multiplayer_Load_Receive(int slot);
		bool Multiplayer_Load_Is_Pending(void) const;

		// The frame-boundary save and load work, in the order the main loop ran it.
		void Service(void);

	private:

		void Autosave_Service(void);
		void Quick_Save_Service(void);
		void Process_Pending_Save_Game(void);
		void Process_Pending_Load_Game(void);
		bool Perform_Multiplayer_Load(char const * file_name);
		int Next_Multiplayer_Save_Slot(void);
		void Write_Spawn_Copy(void);

		bool MultiplayerSavingAllowed = true;
		bool MultiplayerSavePending = false;
		bool MultiplayerSaveQuiet = false;
		int LastPlayerSaveFrame = -1;
		bool SpawnCopyPending = false;
		std::string PendingSaveFileName;
		std::string PendingSaveDescription;
		std::string PendingThumbnail;
		bool QuickSaveRequested = false;
		bool QuickLoadInProgress = false;
		QuickSaveTieClass QuickSaveTie;
};

extern SaveManagerClass SaveManager;
