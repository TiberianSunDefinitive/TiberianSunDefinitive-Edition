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

#include "runidentity.h"
#include <cstdio>

struct IStream;
class SaveVersionInfo;

/*
**	SAVELOAD.CPP
*/
int Load_Misc_Values(IStream * stream);
int Save_Misc_Values(IStream * stream);
bool Get_Savefile_Info(char const * name, SaveVersionInfo * info);
bool Savefile_Is_Unrated(char const * name);	// Was the save made in a match that used cheats (cheats.h)?
bool Savefile_Is_WDT(char const * name);		// Was the save made during a World Domination Tour battle?
bool Save_Game(const char *file_name, char const * descr);
bool Load_Game(const char *file_name);
bool Reconcile_Players(void);
void Print_Heap_CRCs(FILE * fp);
void Add_Heap_Fingerprints(struct SyncFingerprint & print);

/*
 * True when this build will list and attempt to load a save with that stamp. Exact match
 * always qualifies; every older stamp listed in savestamps.h is also accepted, with version-gated
 * members. The stamp is a counter of its own and does not follow the release number.
 */
bool Is_Compatible_Save_Version(unsigned int version);

RunIdentity::Id Active_Playthrough_Run_Id(void);
bool Has_Active_Playthrough_Run(void);
void Begin_New_Playthrough_Run(void);
void Clear_Active_Playthrough_Run(void);
bool Allow_Save_Run_Identity(SaveVersionInfo const & info, bool multiplayer_list = false);
bool Can_Load_Savefile_In_Current_Context(char const * file_name, bool multiplayer_list = false);

extern unsigned int ExpectedGameVersion;
