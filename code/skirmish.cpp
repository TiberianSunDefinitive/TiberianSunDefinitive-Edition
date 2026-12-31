/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "skirmish.h"

#include "_rules.h"
#include "computerlevel.h"
#include "data.h"
#include "globals.h"
#include "goptions.h"
#include "houstype.h"
#include "init.h"
#include "language/language.h"
#include "mapgen.h"
#include "modemaps.h"
#include "mplayer.h"
#include "msgbox.h"
#include "netshare.h"
#include "newmenu.h"
#include "ownrdraw.h"
#include "preview.h"
#include "rules.h"
#include "shellmenu.h"
#include "shellsetup.h"
#include "win.h"

#include <algorithm>

INT_PTR CALLBACK Skirmish_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
BOOL Skirmish_On_WM_INITDIALOG(HWND window, WPARAM wparam, LPARAM lparam);

static int const AIStatusCtrlIDs[7] = {
	IDC_SKIRMISH_STATUS_1, IDC_SKIRMISH_STATUS_2, IDC_SKIRMISH_STATUS_3,
	IDC_SKIRMISH_STATUS_4, IDC_SKIRMISH_STATUS_5, IDC_SKIRMISH_STATUS_6, IDC_SKIRMISH_STATUS_7
};
static int const AISideCtrlIDs[7] = {
	IDC_SKIRMISH_SIDE_1, IDC_SKIRMISH_SIDE_2, IDC_SKIRMISH_SIDE_3,
	IDC_SKIRMISH_SIDE_4, IDC_SKIRMISH_SIDE_5, IDC_SKIRMISH_SIDE_6, IDC_SKIRMISH_SIDE_7
};
static int const AIColorCtrlIDs[7] = {
	IDC_SKIRMISH_COLOR_1, IDC_SKIRMISH_COLOR_2, IDC_SKIRMISH_COLOR_3,
	IDC_SKIRMISH_COLOR_4, IDC_SKIRMISH_COLOR_5, IDC_SKIRMISH_COLOR_6, IDC_SKIRMISH_COLOR_7
};
static int const StartCtrlIDs[8] = {
	IDC_SKIRMISH_START_0,
	IDC_SKIRMISH_START_1, IDC_SKIRMISH_START_2, IDC_SKIRMISH_START_3,
	IDC_SKIRMISH_START_4, IDC_SKIRMISH_START_5, IDC_SKIRMISH_START_6, IDC_SKIRMISH_START_7
};
static int const TeamCtrlIDs[8] = {
	IDC_SKIRMISH_TEAM_0,
	IDC_SKIRMISH_TEAM_1, IDC_SKIRMISH_TEAM_2, IDC_SKIRMISH_TEAM_3,
	IDC_SKIRMISH_TEAM_4, IDC_SKIRMISH_TEAM_5, IDC_SKIRMISH_TEAM_6, IDC_SKIRMISH_TEAM_7
};

static void Populate_Start_Locations(HWND window, int waypoint_count)
{
	if (waypoint_count <= 0) waypoint_count = 8;
	for (int s = 0; s < 8; s++) {
		HWND handle = GetDlgItem(window, StartCtrlIDs[s]);
		if (!handle) continue;
		int prev_sel = ComboBox_GetCurSel(handle);
		int prev_data = (prev_sel != CB_ERR) ? (int)ComboBox_GetItemData(handle, prev_sel) : -1;

		ComboBox_ResetContent(handle);
		int item = ComboBox_AddString(handle, "???");
		ComboBox_SetItemData(handle, item, -1);

		int new_sel = 0;
		for (int w = 0; w < waypoint_count && w < MAX_START_POSITIONS; w++) {
			char label[16];
			sprintf(label, "%d", w + 1);
			item = ComboBox_AddString(handle, label);
			ComboBox_SetItemData(handle, item, w);
			if (prev_data == w) {
				new_sel = item;
			}
		}
		ComboBox_SetCurSel(handle, new_sel);
	}
}

static void Update_AI_Slot_State(HWND window, int ai_slot)
{
	if (ai_slot < 0 || ai_slot >= 7) return;
	HWND status_h = GetDlgItem(window, AIStatusCtrlIDs[ai_slot]);
	if (!status_h) return;
	int sel = ComboBox_GetCurSel(status_h);
	int status = (sel != CB_ERR) ? (int)ComboBox_GetItemData(status_h, sel) : -1;
	BOOL enabled = (status != -1) ? TRUE : FALSE;

	EnableWindow(GetDlgItem(window, AISideCtrlIDs[ai_slot]), enabled);
	EnableWindow(GetDlgItem(window, AIColorCtrlIDs[ai_slot]), enabled);
	EnableWindow(GetDlgItem(window, StartCtrlIDs[ai_slot + 1]), enabled);
	EnableWindow(GetDlgItem(window, TeamCtrlIDs[ai_slot + 1]), enabled);
}


/// <summary>
/// Handles a control notification from the skirmish dialog.
/// This routine services the buttons and check boxes of the setup dialog. When the player
/// accepts the dialog, the slider and combo box settings are harvested into the session
/// options and the local player is added to the player list; when the player cancels, only
/// the handle, side, and color are remembered.
/// </summary>
/// <param name="message">The identifier of the control that sent the notification.</param>
/// <param name="lparam">The notification code that came with the command.</param>
void Skirmish_On_WM_COMMAND(HWND window, int message, WPARAM wparam, LPARAM lparam)
{
	int * rc = (int *)GetWindowLongPtr(window, DWLP_USER);
	char buffer[256];
	HWND handle;

	// Check if an AI status combo changed
	for (int i = 0; i < 7; i++) {
		if (message == AIStatusCtrlIDs[i]) {
			Update_AI_Slot_State(window, i);
			return;
		}
	}

	// Check if a Start position combo changed (prevent duplicates)
	for (int s = 0; s < 8; s++) {
		if (message == StartCtrlIDs[s] && lparam == CBN_SELCHANGE) {
			HWND self_h = GetDlgItem(window, StartCtrlIDs[s]);
			if (self_h) {
				int sel = ComboBox_GetCurSel(self_h);
				int chosen_pos = (sel != CB_ERR) ? (int)ComboBox_GetItemData(self_h, sel) : -1;
				if (chosen_pos != -1) {
					for (int other = 0; other < 8; other++) {
						if (other == s) continue;
						HWND other_h = GetDlgItem(window, StartCtrlIDs[other]);
						if (!other_h) continue;
						int osel = ComboBox_GetCurSel(other_h);
						int opos = (osel != CB_ERR) ? (int)ComboBox_GetItemData(other_h, osel) : -1;
						if (opos == chosen_pos) {
							ComboBox_SetCurSel(other_h, 0); // Reset to "???" (-1)
						}
					}
				}
			}
			return;
		}
	}

	switch (message) {
		case IDOK: {
			if (lparam == 0) {
				EnableWindow(GetDlgItem(window, IDOK), FALSE);

				int active_ais = 0;
				for (int i = 0; i < 7; i++) {
					HWND status_h = GetDlgItem(window, AIStatusCtrlIDs[i]);
					if (status_h) {
						int sel = ComboBox_GetCurSel(status_h);
						int st = (sel != CB_ERR) ? (int)ComboBox_GetItemData(status_h, sel) : -1;
						if (st != -1) active_ais++;
					}
				}

				int total_players = 1 + active_ais;
				int waypoint_count = RandomMapWaypointCount(Session.Options.ScenarioIndex);
				if (waypoint_count > 0 && waypoint_count < total_players) {
					sprintf(buffer, Fetch_String(TXT_SCENARIO_TOO_SMALL), waypoint_count);
					WWMessageBox().Process(buffer, TXT_OK);
					EnableWindow(GetDlgItem(window, IDOK), TRUE);
					return;
				}

				GetWindowText(GetDlgItem(window, IDC_SKIRMISH_NAME), Session.Handle, sizeof(Session.Handle));

				handle = GetDlgItem(window, IDC_SKIRMISH_UNITCOUNT);
				if (handle) Session.Options.UnitCount = Slider_GetPos(handle);

				handle = GetDlgItem(window, IDC_SKIRMISH_TECHLEVEL);
				if (handle) BuildLevel = Slider_GetPos(handle);

				handle = GetDlgItem(window, IDC_SKIRMISH_CREDITS);
				if (handle) Session.Options.Credits = Slider_GetPos(handle);

				handle = GetDlgItem(window, IDC_GAME_SPEED_SLIDER);
				if (handle) {
					Session.Options.GameSpeed = 6 - Slider_GetPos(handle);
					Options.GameSpeed = Session.Options.GameSpeed;
				}

				// Human player settings
				handle = GetDlgItem(window, IDC_SKIRMISH_SIDE);
				if (handle) {
					int sel = ComboBox_GetCurSel(handle);
					if (sel != CB_ERR) {
						Session.House = (int)ComboBox_GetItemData(handle, sel);
					}
				}

				handle = GetDlgItem(window, IDC_SKIRMISH_COLOR);
				if (handle) {
					Session.ColorIdx = ComboBox_GetCurSel(handle);
					Session.PrefColor = Session.ColorIdx;
				}

				int human_start = -1;
				handle = GetDlgItem(window, IDC_SKIRMISH_START_0);
				if (handle) {
					int sel = ComboBox_GetCurSel(handle);
					if (sel != CB_ERR) human_start = (int)ComboBox_GetItemData(handle, sel);
				}

				int human_team = 0;
				handle = GetDlgItem(window, IDC_SKIRMISH_TEAM_0);
				if (handle) {
					int sel = ComboBox_GetCurSel(handle);
					if (sel != CB_ERR) human_team = (int)ComboBox_GetItemData(handle, sel);
				}

				Clear_Vector(&Session.Players);
				Clear_Vector(&Session.Computers);

				NodeNameType * who = new NodeNameType;
				if (who) {
					strcpy(who->Name, Session.Handle);
					who->Player.House = Session.House;
					who->Player.Color = Session.ColorIdx;
					who->Player.SpawnChoice = human_start;
					who->Player.ProcessTime = -1;
					who->Player.IsObserver = false;
					Session.Players.Add(who);
				}

				int seat_teams[MAX_PLAYERS];
				memset(seat_teams, 0, sizeof(seat_teams));
				seat_teams[0] = human_team;
				int seated_count = 1;

				bool color_taken[8];
				memset(color_taken, 0, sizeof(color_taken));
				if (Session.ColorIdx >= 0 && Session.ColorIdx < 8) {
					color_taken[Session.ColorIdx] = true;
				}

				bool start_taken[MAX_PLAYERS];
				memset(start_taken, 0, sizeof(start_taken));
				if (human_start >= 0 && human_start < MAX_PLAYERS) {
					start_taken[human_start] = true;
				}

				for (int i = 0; i < 7; i++) {
					HWND status_h = GetDlgItem(window, AIStatusCtrlIDs[i]);
					if (!status_h) continue;
					int sel = ComboBox_GetCurSel(status_h);
					int diff = (sel != CB_ERR) ? (int)ComboBox_GetItemData(status_h, sel) : -1;
					if (diff == -1) continue;

					NodeNameType * bot = new NodeNameType;
					bot->Player.Handicap = Computer_Handicap(diff);

					int bot_side = -1;
					HWND side_h = GetDlgItem(window, AISideCtrlIDs[i]);
					if (side_h) {
						sel = ComboBox_GetCurSel(side_h);
						if (sel != CB_ERR) bot_side = (int)ComboBox_GetItemData(side_h, sel);
					}
					bot->Player.House = bot_side;

					int bot_color = -1;
					HWND color_h = GetDlgItem(window, AIColorCtrlIDs[i]);
					if (color_h) {
						sel = ComboBox_GetCurSel(color_h);
						if (sel != CB_ERR) bot_color = (int)ComboBox_GetItemData(color_h, sel);
					}
					if (bot_color >= 0 && bot_color < 8) {
						color_taken[bot_color] = true;
					} else {
						for (int c = 0; c < 8; c++) {
							if (!color_taken[c]) {
								bot_color = c;
								color_taken[c] = true;
								break;
							}
						}
						if (bot_color == -1) bot_color = 0;
					}
					bot->Player.Color = bot_color;

					int bot_start = -1;
					HWND start_h = GetDlgItem(window, StartCtrlIDs[i + 1]);
					if (start_h) {
						sel = ComboBox_GetCurSel(start_h);
						if (sel != CB_ERR) bot_start = (int)ComboBox_GetItemData(start_h, sel);
					}
					if (bot_start >= 0 && bot_start < MAX_PLAYERS) {
						if (start_taken[bot_start]) {
							bot_start = -1;
						} else {
							start_taken[bot_start] = true;
						}
					}
					bot->Player.SpawnChoice = bot_start;

					int bot_team = 0;
					HWND team_h = GetDlgItem(window, TeamCtrlIDs[i + 1]);
					if (team_h) {
						sel = ComboBox_GetCurSel(team_h);
						if (sel != CB_ERR) bot_team = (int)ComboBox_GetItemData(team_h, sel);
					}
					seat_teams[seated_count] = bot_team;

					snprintf(bot->Name, sizeof(bot->Name), "%s", Fetch_String(TXT_COMPUTER));
					bot->Player.ProcessTime = -1;
					bot->Player.IsObserver = false;
					Session.Computers.Add(bot);
					seated_count++;
				}

				Session.Options.AIPlayers = Session.Computers.Count();
				if (Session.Computers.Count() > 0) {
					Session.Options.AIDifficulty = Computer_Level(Session.Computers[0]->Player.Handicap);
				}

				for (int s = 0; s < seated_count; s++) {
					unsigned mask = 0;
					if (seat_teams[s] > 0) {
						for (int t = 0; t < seated_count; t++) {
							if (s != t && seat_teams[s] == seat_teams[t]) {
								mask |= (1u << t);
							}
						}
					}
					if (s == 0) {
						Session.Players[0]->Player.AlliesMask = mask;
					} else {
						Session.Computers[s - 1]->Player.AlliesMask = mask;
					}
				}

				handle = GetDlgItem(window, IDC_SKIRMISH_BASES);
				if (handle) Session.Options.Bases = Button_GetCheck(handle) == BST_CHECKED;
				handle = GetDlgItem(window, IDC_SKIRMISH_CRATES);
				if (handle) Session.Options.Goodies = Button_GetCheck(handle) == BST_CHECKED;
				handle = GetDlgItem(window, IDC_SKIRMISH_FOG);
				if (handle) Session.Options.FogOfWar = Button_GetCheck(handle) == BST_CHECKED;
				handle = GetDlgItem(window, IDC_SKIRMISH_SHROUD);
				if (handle) Session.Options.Shroud = Button_GetCheck(handle) == BST_CHECKED;
				handle = GetDlgItem(window, IDC_SKIRMISH_BRIDGES);
				if (handle) Session.Options.BridgeDestruction = Button_GetCheck(handle) == BST_CHECKED;
				handle = GetDlgItem(window, IDC_REDEPLOY_MCV);
				if (handle) Session.Options.MCVRedeploy = Button_GetCheck(handle) == BST_CHECKED;
				handle = GetDlgItem(window, IDC_SHORT_GAME);
				if (handle) Session.Options.ShortGame = Button_GetCheck(handle) == BST_CHECKED;
				Session.Options.HarvTruce = false;
				handle = GetDlgItem(window, IDC_MULTI_ENGINEER);
				if (handle) Session.Options.CrapEngineers = Button_GetCheck(handle) == BST_CHECKED;

				if (MultiplayerMapPreview) {
					delete MultiplayerMapPreview;
					MultiplayerMapPreview = NULL;
				}
				*rc = IDOK;
			}
		}
			break;

		case IDCANCEL:
			if (!lparam) {
				GetWindowText(GetDlgItem(window, IDC_SKIRMISH_NAME), Session.Handle, sizeof(Session.Handle));
				handle = GetDlgItem(window, IDC_SKIRMISH_SIDE);
				if (handle) {
					int sel = ComboBox_GetCurSel(handle);
					if (sel != CB_ERR) {
						Session.House = (int)ComboBox_GetItemData(handle, sel);
					}
				}
				handle = GetDlgItem(window, IDC_SKIRMISH_COLOR);
				if (handle) {
					Session.ColorIdx = ComboBox_GetCurSel(handle);
					Session.PrefColor = Session.ColorIdx;
				}
				*rc = IDCANCEL;
			}
			break;

		case IDC_SHORT_GAME:
			handle = GetDlgItem(window, IDC_SHORT_GAME);
			if (handle && Button_GetCheck(handle) == BST_CHECKED) {
				SendDlgItemMessage(window, IDC_SKIRMISH_BASES, BM_SETCHECK, TRUE, 0);
			}
			break;

		case IDC_MULTIMAP: {
			int old_scen = Session.Options.ScenarioIndex;
			strcpy(buffer, Session.ScenarioFileName);
			strcpy(buffer, Session.Options.ScenarioDescription);
			ShowWindow(window, SW_HIDE);
			if (Scenario_Dialog(MainWindow) == IDCANCEL) {
				Session.Options.ScenarioIndex = old_scen;
				Set_Scenario_Info_From_Index(old_scen);
				Update_Network_Dialog_Preview(window);
				ShowWindow(window, SW_SHOW);
				if (stricmp(Session.Scenarios[Session.Options.ScenarioIndex]->Get_Filename(), RANDOM_MAP_FILE_NAME) == 0) {
					delete MultiplayerMapPreview;
					MultiplayerMapPreview = new MapPreviewClass;
					MultiplayerMapPreview->Read_PCX_Preview("RandMap.img");
					if (MultiplayerMapPreview->Get_Preview_Surface() == NULL) {
						Update_Network_Dialog_Preview(window);
					}
					InvalidateRect(window, NULL, FALSE);
				} else {
					Update_Network_Dialog_Preview(window);
				}
				InvalidateRect(window, NULL, FALSE);
			} else {
				ShowWindow(window, SW_SHOW);
				if (Set_Scenario_Info_From_Index(Session.Options.ScenarioIndex) == true) {
					SendDlgItemMessage(window, IDC_SCENARIONAME, WM_SETTEXT, 0, (LPARAM)Session.Options.ScenarioDescription);
					if (stricmp(Session.Scenarios[Session.Options.ScenarioIndex]->Get_Filename(), "RandMap.Sed") == 0) {
						if (MultiplayerMapPreview != NULL) {
							delete MultiplayerMapPreview;
							MultiplayerMapPreview = new MapPreviewClass;
							MultiplayerMapPreview->Read_PCX_Preview("RandMap.img");
						}
						if (MultiplayerMapPreview->Get_Preview_Surface() == NULL) {
							Update_Network_Dialog_Preview(window);
						}
						InvalidateRect(window, NULL, FALSE);
					} else {
						Update_Network_Dialog_Preview(window);
					}
				} else {
					Session.Options.ScenarioIndex = old_scen;
				}
			}
			int wp = RandomMapWaypointCount(Session.Options.ScenarioIndex);
			Populate_Start_Locations(window, wp > 0 ? wp : 8);
		}
			break;

		case IDC_SKIRMISH_BASES:
			handle = GetDlgItem(window, IDC_SKIRMISH_BASES);
			if (handle && Button_GetCheck(handle) != 1) {
				SendDlgItemMessage(window, IDC_SHORT_GAME, BM_SETCHECK, 0, 0);
			}
			break;
	}
}


/// <summary>
/// Handles the skirmish game setup dialog.
/// This routine is used by the main menu when the player picks a skirmish game. The house
/// and side rules are re-read first so that the dialog offers the current playable sides,
/// and the chosen settings are recorded as the player's multiplayer preferences on the way
/// out.
/// </summary>
/// <returns>bool; Did the player accept the settings and ask for the game to start?</returns>
bool Skirmish_Mode_Dialog(void)
{
	int rc = -1;

	Prepare_Side_Roster();

	if (Shell_Menu_Wanted()) {
		int shell = Shell_Skirmish_Setup();
		if (shell >= 0) {
			// The map editor has a setup of its own; what the player last chose for matches stays as it was.
			if (!Shell_Live_Play_Page()) Session.Write_MultiPlayer_Settings();
			return(shell == 1);
		}
	}
	// The dialog below is skirmish only.
	if (Shell_Live_Play_Page()) return(false);

	// Legacy non-shell fallback: build and render previews only when the vector shell didn't run.
	if (ModeMaps::Build_Missing()) {
		MapPreviewClass::Render_Missing_Previews();
	}

	Hide_Mouse();
	Draw_Menu_Background();
	Show_Mouse();

	HWND dialog = OwnerDraw::Begin_Dialog(IDD_SKIRMISH, Skirmish_Dialog_Proc);
	if (dialog) {
		SetWindowLongPtr(dialog, DWLP_USER, (LONG_PTR)&rc);
		OwnerDraw::Display_Dialog(dialog);
		while (rc != IDOK && rc != IDCANCEL) {
			if (OwnerDraw::Dialog_Message_Handler() == IDOK) {
				break;
			}
			Title_Screen_Restore();
		}
		OwnerDraw::End_Dialog(dialog);
	}

	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}

	Session.Write_MultiPlayer_Settings();

	if (rc == IDCANCEL) {
		Hide_Mouse();
		Draw_Menu_Background();
		Show_Mouse();
	}

	if (rc == IDOK) {
		return(true);
	}

	return(false);
}


/// <summary>
/// Handles the messages sent to the skirmish setup dialog.
/// The owner draw dialog handler is given first refusal on every message. Anything it
/// leaves alone is dealt with here -- dialog setup, button and slider notifications, and
/// repainting the map preview.
/// </summary>
/// <returns>Returns with TRUE if the message was handled, otherwise FALSE so that Windows
/// performs its default processing.</returns>
INT_PTR CALLBACK Skirmish_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	INT_PTR rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);

	if (rc == 0) {

		switch (message) {
			case WM_COMMAND:
				Skirmish_On_WM_COMMAND(window, LOWORD(wparam), lparam, HIWORD(wparam));
				return(TRUE);

			case WM_INITDIALOG:
				return(Skirmish_On_WM_INITDIALOG(window, wparam, lparam));

			case WM_PAINT:
				if (MultiplayerMapPreview) {
					MultiplayerMapPreview->Blit_Preview(window);
				}
				ValidateRect(window, NULL);
				break;

			case WM_HSCROLL: {
				int code = LOWORD(wparam);
				if (code != SB_THUMBPOSITION && code != SB_THUMBTRACK) {
					Slider_GetPos((HWND)lparam);
				}
				switch (GetDlgCtrlID((HWND)lparam)) {
					case IDC_SKIRMISH_UNITCOUNT:
						GetDlgItem(window, IDC_SKIRMISH_UNITCOUNT_LABEL);
						break;
					case IDC_SKIRMISH_TECHLEVEL:
						GetDlgItem(window, IDC_SKIRMISH_TECHLEVEL_LABEL);
						break;
					case IDC_SKIRMISH_CREDITS:
						GetDlgItem(window, IDC_SKIRMISH_CREDITS_LABEL);
						break;
					case IDC_GAME_SPEED_SLIDER:
						GetDlgItem(window, IDC_SKIRMISH_GAMESPEED_LABEL);
						break;
				}
			}
				break;
		}
		return(FALSE);
	}
	return(rc);
}


/// <summary>
/// Prepares the skirmish dialog for display.
/// This routine fills the sliders, side and color combo boxes, and option check boxes
/// with the player's current multiplayer settings, selects the starting scenario, and
/// puts up its map preview.
/// </summary>
/// <returns>Always FALSE, so that Windows leaves the keyboard focus where the dialog
/// template put it.</returns>
BOOL Skirmish_On_WM_INITDIALOG(HWND window, WPARAM wparam, LPARAM lparam)
{
	#define MP_MIN_MONEY 2500

	HWND handle = GetDlgItem(window, IDC_SKIRMISH_UNITCOUNT);
	if (handle) {
		Slider_SetRange(handle, SessionClass::CountMin[1], SessionClass::CountMax[1]);
		Slider_SetPos(handle, Session.Options.UnitCount);
	}

	handle = GetDlgItem(window, IDC_SKIRMISH_TECHLEVEL);
	if (handle) {
		Slider_SetRange(handle, 1, MPLAYER_BUILD_LEVEL_MAX);
		Slider_SetPos(handle, BuildLevel);
	}

	handle = GetDlgItem(window, IDC_SKIRMISH_CREDITS);
	if (handle) {
		Slider_SetRange(handle, MP_MIN_MONEY, Rule->MPMaxMoney);
		Slider_SetPos(handle, Session.Options.Credits);
		SendMessage(handle, OD_SETTRACKSTEP, 0, 250);
	}

	handle = GetDlgItem(window, IDC_GAME_SPEED_SLIDER);
	if (handle) {
		Slider_SetRange(handle, 0, 6);
		Slider_SetPos(handle, 6 - Session.Options.GameSpeed);
	}

	handle = GetDlgItem(window, IDC_SKIRMISH_NAME);
	if (handle) SetWindowText(handle, Session.Handle);

	// Human player Side dropdown
	handle = GetDlgItem(window, IDC_SKIRMISH_SIDE);
	if (handle) {
		ComboBox_ResetContent(handle);
		int sel_index = 0;
		for (int i = 0; i < HouseTypes.Count(); i++) {
			if (HouseTypes[i]->IsMultiplay) {
				int item = ComboBox_AddString(handle, HouseTypes[i]->GivenName);
				ComboBox_SetItemData(handle, item, HouseTypes[i]->House);
				if (HouseTypes[i]->House == Session.House) {
					sel_index = item;
				}
			}
		}
		ComboBox_SetCurSel(handle, sel_index);
	}

	// Human player Color dropdown
	int const color_txts[8] = {
		TXT_GOLD, TXT_RED, TXT_BLUE, TXT_GREEN,
		TXT_ORANGE, TXT_SKY_BLUE, TXT_PURPLE, TXT_PINK
	};

	SendDlgItemMessage(window, IDC_SKIRMISH_COLOR, CB_RESETCONTENT, 0, 0);
	for (int c = 0; c < 8; c++) {
		SendDlgItemMessage(window, IDC_SKIRMISH_COLOR, CB_INSERTSTRING, -1, (LPARAM)Fetch_String(color_txts[c]));
		SendDlgItemMessage(window, IDC_SKIRMISH_COLOR, OD_SETCOLOR, c, (LPARAM)PlayerColorTable[c]);
	}
	int human_color = (Session.PrefColor >= 0 && Session.PrefColor < 8) ? Session.PrefColor : 0;
	SendDlgItemMessage(window, IDC_SKIRMISH_COLOR, CB_SETCURSEL, human_color, 0);

	// AI Rows (Slots 1..7)
	for (int i = 0; i < 7; i++) {
		// Status combo
		HWND status_h = GetDlgItem(window, AIStatusCtrlIDs[i]);
		if (status_h) {
			ComboBox_ResetContent(status_h);
			int item = ComboBox_AddString(status_h, "Closed");
			ComboBox_SetItemData(status_h, item, -1);
			item = ComboBox_AddString(status_h, "Easy AI");
			ComboBox_SetItemData(status_h, item, DIFF_EASY);
			item = ComboBox_AddString(status_h, "Medium AI");
			ComboBox_SetItemData(status_h, item, DIFF_NORMAL);
			item = ComboBox_AddString(status_h, "Hard AI");
			ComboBox_SetItemData(status_h, item, DIFF_HARD);

			if (i < 3) {
				ComboBox_SetCurSel(status_h, 2); // Medium AI default
			} else {
				ComboBox_SetCurSel(status_h, 0); // Closed default
			}
		}

		// Side combo
		HWND side_h = GetDlgItem(window, AISideCtrlIDs[i]);
		if (side_h) {
			ComboBox_ResetContent(side_h);
			int item = ComboBox_AddString(side_h, "Random");
			ComboBox_SetItemData(side_h, item, -1);
			int multiplay_count = 0;
			for (int h = 0; h < HouseTypes.Count(); h++) {
				if (HouseTypes[h]->IsMultiplay) {
					item = ComboBox_AddString(side_h, HouseTypes[h]->GivenName);
					ComboBox_SetItemData(side_h, item, HouseTypes[h]->House);
					multiplay_count++;
				}
			}
			int sel = 0;
			if (multiplay_count > 0) {
				sel = (i % multiplay_count) + 1;
			}
			ComboBox_SetCurSel(side_h, sel);
		}

		// Color combo
		HWND color_h = GetDlgItem(window, AIColorCtrlIDs[i]);
		if (color_h) {
			ComboBox_ResetContent(color_h);
			int item = ComboBox_AddString(color_h, "Random");
			ComboBox_SetItemData(color_h, item, -1);
			for (int c = 0; c < 8; c++) {
				item = ComboBox_AddString(color_h, Fetch_String(color_txts[c]));
				ComboBox_SetItemData(color_h, item, c);
				SendMessage(color_h, OD_SETCOLOR, item, (LPARAM)PlayerColorTable[c]);
			}
			int default_col = ((human_color + 1 + i) % 8) + 1;
			ComboBox_SetCurSel(color_h, default_col);
		}

		Update_AI_Slot_State(window, i);
	}

	// Team combos (Slots 0..7)
	for (int s = 0; s < 8; s++) {
		HWND team_h = GetDlgItem(window, TeamCtrlIDs[s]);
		if (!team_h) continue;
		ComboBox_ResetContent(team_h);

		int item = ComboBox_AddString(team_h, "---");
		ComboBox_SetItemData(team_h, item, 0);

		char const * const teams[4] = { "A", "B", "C", "D" };
		for (int t = 0; t < 4; t++) {
			item = ComboBox_AddString(team_h, teams[t]);
			ComboBox_SetItemData(team_h, item, t + 1);
		}
		ComboBox_SetCurSel(team_h, 0);
	}

	// Checkboxes
	handle = GetDlgItem(window, IDC_SKIRMISH_BASES);
	if (handle) Button_SetCheck(handle, Session.Options.Bases ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_SKIRMISH_CRATES);
	if (handle) Button_SetCheck(handle, Session.Options.Goodies ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_SKIRMISH_FOG);
	if (handle) Button_SetCheck(handle, Session.Options.FogOfWar ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_SKIRMISH_SHROUD);
	if (handle) Button_SetCheck(handle, Session.Options.Shroud ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_SKIRMISH_BRIDGES);
	if (handle) Button_SetCheck(handle, Session.Options.BridgeDestruction ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_REDEPLOY_MCV);
	if (handle) Button_SetCheck(handle, Session.Options.MCVRedeploy ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_MULTI_ENGINEER);
	if (handle) Button_SetCheck(handle, Session.Options.CrapEngineers ? BST_CHECKED : BST_UNCHECKED);

	handle = GetDlgItem(window, IDC_SHORT_GAME);
	if (handle) Button_SetCheck(handle, Session.Options.ShortGame ? BST_CHECKED : BST_UNCHECKED);

	Set_Scenario_Info_From_Index(0);
	Session.Options.ScenarioIndex = 0;
	SendDlgItemMessage(window, IDC_SCENARIONAME, WM_SETTEXT, 0, (LPARAM)Session.Options.ScenarioDescription);
	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);

	int wp = RandomMapWaypointCount(Session.Options.ScenarioIndex);
	Populate_Start_Locations(window, wp > 0 ? wp : 8);

	Update_Network_Dialog_Preview(window);
	return(FALSE);
}
