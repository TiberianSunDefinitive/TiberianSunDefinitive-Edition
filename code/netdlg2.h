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

#pragma once

struct GlobalPacketType;
class IPXAddressClass;

int Net2FirstFreeColor(int reqcolor, int index);
bool Net2Callback(void);
void Net2DisplayUsers(void);
bool Net2Init_Network(void);
void Net2EncodeGameopt(char *out);
bool Net2_Gameopt_Fits(void);
void Net2SetAccept(char *who, int status);
int Net2GetAccept(char *who);
int Net2SetHouseAndColor(char *who, int house, int color);
bool Decrypt_Serial(char *buffer);
bool Net2Remote_Connect(void);
bool Process_Global_Packet(GlobalPacketType *packet, IPXAddressClass *address);
void Net2DisplayGameList(void);

// The v2 lobby's way into the lobby dialogs, which keep running hidden beneath it.
int Net2_Shell_Dialog(void);
int Net2_Shell_Current_Game(void);
int Net2_Shell_Join_State(void);
bool Net2_Shell_Game_Started(void);
void Net2_Shell_Hide_Dialogs(void);
bool Net2_Shell_Enabled(int id);
bool Net2_Shell_Has(int id);
void Net2_Shell_Command(int id);
void Net2_Shell_Respond(int response);
void Net2_Shell_Start(void);
void Net2_Shell_Select_Game(int sel, bool join);
void Net2_Shell_Set_Name(char const * name);
void Net2_Shell_Set_Lobby_Color(int color);
void Net2_Shell_Send_Chat(char const * text);
void Net2_Shell_Set_Combo(int id, int index);
int Net2_Shell_Get_Combo(int id);
int Net2_Shell_Combo_Count(int id);
int Net2_Shell_Combo_Data(int id, int index);
void Net2_Shell_Set_Check(int id, bool on);
bool Net2_Shell_Get_Check(int id);
bool Net2_Shell_Get_Slider(int id, int & low, int & high, int & pos);
void Net2_Shell_Set_Slider(int id, int pos);
void Net2_Shell_Set_Scenario(int index);
void Net2_Shell_Kick(int index);
