/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "desync.h"
#include "shelldesync.h"
#include "win.h"

#include <cstdint>
#include <string>
#include <vector>

/*
 * The dialog shown when a network game goes out of sync. The master chooses to load a saved
 * game, to continue without the players out of sync, or to quit; everyone else waits. Both
 * variants list the players with their state and carry a chat box. Game logic is halted while
 * it is up, and the network is kept alive with heartbeats.
 */
class DesyncDialogClass
{
	public:
		enum class OutcomeType {
			Continue,
			Load,
			Quit,
			Alone,					// The match goes on, since nobody to decide with has opened the dialog.
		};

		// Blocks until a decision has been made; the network is serviced throughout.
		OutcomeType Run(void);

		bool Is_Active(void) const {return(Window != NULL || ShellShown);}

		// Sends the heartbeat and sets silent players aside; called from the network maintenance
		// so that both outlive a nested dialog's message loop.
		void Service(void);

		// While the dialog is not open only the master's decision is kept, for a short time.
		void Notify_Chat(char const * name, char const * text);
		void Notify_Player_Left(int house, char const * name);
		void Notify_Continue(void);
		void Notify_Heartbeat(int house);
		void Notify_Master_Changed(void);

	private:
		void Create_Dialog(void);
		void Destroy_Dialog(void);
		void Fit_To_Screen(void);
		void Become_Host_If_Promoted(void);
		void Update_Player_List(void);
		void Build_View(ShellDesyncViewType & view) const;
		char const * Player_Name(int house) const;
		void Refill_Chat_List(void);
		void Append_Chat_Line(char const * line);
		void Send_Chat(void);
		void On_Chat_Edit_Focus(bool gained);
		void Send_Heartbeat(void);
		void Send_Continue(void);
		void Check_Timeouts(void);
		bool Is_Alone(std::int64_t now) const;
		void Start_Countdown(void);
		void Update_Countdown_Text(void);
		void Draw_Countdown_Bar(HWND window);
		static INT_PTR CALLBACK Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

		HWND Window = NULL;
		bool ShellShown = false;
		mutable std::int64_t LoadCheckedAt = INT64_MIN;
		mutable bool LoadFilesPresent = false;
		bool IsHostDialog = false;
		int Decision = 0;
		bool ContinueReceived = false;
		bool ChatPlaceholderActive = false;
		bool CountdownActive = false;
		bool QuitEnabled = false;
		std::int64_t OpenedAt = 0;
		int LastCountdownSecond = -1;
		DesyncClass State;
		std::vector<std::string> ChatBacklog;
};

extern DesyncDialogClass DesyncDialog;
