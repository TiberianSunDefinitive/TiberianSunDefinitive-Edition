/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "dict.h"
#include "globals.h"
#include "playercolors.h"
#include "preview.h"
#include "wstring.h"

class HouseClass;
class IPXAddressClass;
struct GlobalPacketType;

// The lobby's packets are fetched here, all but the blocks of a file: what is left out of a packet reads as zero,
// and each of its texts ends inside its own field.
bool Lobby_Get_Packet(GlobalPacketType & packet, int & length, IPXAddressClass & address, unsigned short & product_id);

// The side a packet names if a lobby seat can take it, else the first such side.
int Lobby_Valid_House(int house);

// Room for an encoded options string with any file name; what goes out must fit the packet whole.
constexpr int GAMEOPT_TEXT_SIZE = 4096;

/*
 * A host numbers its options lists and counts on in its next room. LobbyList is the last one this
 * machine sent or took, LobbySeatsSince the first one that shows the present seats.
 */
extern int LobbyList;
extern int LobbySeatsSince;

// Does the host's last list name this player? Before the first one everybody passes.
bool Lobby_Is_Listed_Player(char const * name);

// Does this guest have a seat for every name on the host's last list?
bool Lobby_Seats_Known(void);

// Is this one of the maps this machine lists itself?
bool Is_Listed_Map(char const * filename);

int ODMessageBox(const char *text, int type, bool (*callback)(void), bool large = false);
INT_PTR CALLBACK ODMessageBox_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

bool Set_Scenario_Info_From_Index(int index);
void Commit_Session_Specials(void);
void PregameSetup(void);
void Update_Network_Dialog_Preview(HWND win);
void Receive_Random_Map_Preview(void);
void Send_Preview_To_Guests(void);
int CountAliveTeams(HouseClass * house);

int RandomMapWaypointCount(int index);
bool Map_Has_Ion_Storms(char const * filename, char const * digest, bool is_definitive);
int Scenario_Dialog(HWND hWndParent);

unsigned int Wstring_Hash(Wstring & string);


void __cdecl PMessagePrintf(int color, const char * fmt, ...);
void __cdecl SMessagePrintf(int color, const char * fmt, ...);

void _DrawMessage(int color, const char * msg, HWND window);
void _SetMessageString(HWND window,  const char * msg, int len, int color);

HWND GameoptWindow(void);

void PumpGameopts(bool, bool = false);
bool DecodePubGameopt(char * options, char * name);
void SendPublicGameopts(char const * options);
void SendPrivateGameopts(char const * player, char const * options);
void DisplayGameopts(HWND window, BOOL initialize);

void LBSaveSelections(HWND win, Dictionary<Wstring,bool> & lbdict);
void LBRestoreSelections(HWND win, Dictionary<Wstring,bool> & lbdict);

// Sixteen hex digits naming the generated map; cache_name also hashes the preview cache version (rmcache entry).
char * CalcRandomMapDigest(bool cache_name = false);
int CreateRandomMap(void);

extern COLORREF PlayerColorTable[PlayerColors::COUNT];

// A player colour's name for the screens: the game's own text for the first eight.
char const * Player_Color_Name(int color);

/*
 * These are the predefined colors that PMessagePrintf and SMessagePrintf display their
 * messages in.
 */
extern const COLORREF ColorSystem;
extern const COLORREF ColorUser;
extern const COLORREF ColorPriv;
extern const COLORREF ColorPrivAction;
extern const COLORREF ColorAction;
extern const COLORREF ColorOp;
extern const COLORREF ColorPaged;
extern const COLORREF ColorMe;
extern const COLORREF ColorNoJoin;


extern MapPreviewClass *MultiplayerMapPreview;

extern bool IsRandomMap;

extern int IsColorChangePending;
