/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "vox.hh"
#include "wdtnet.h"

enum {
	WDT_OUTCOME_NONE = 0,
	WDT_OUTCOME_WIN,
	WDT_OUTCOME_LOSE,
	WDT_OUTCOME_ABORT
};

bool WDT_Setup_Game(bool first_time);
bool WDT_Prepare_Skirmish(void);
bool WDT_Accept_Battlefield(void);
bool WDT_Play_Next_Battle(bool first_time);
void WDT_Note_Outcome(int outcome);
VoxType WDT_Take_Pending_Line(void);	// The line the last recorded battle left to speak, once; VOX_NONE when none.
int WDT_Pick_Local_Territory(WorldDominationTour::Campaign * campaign);
bool Request_WDT_Cycle(void);
WDTState * WDT_Get_New_State(void);
void WDT_Start_New_Campaign(WDTState *state);
WDTTerritory *WDT_Get_Territory(int index);
bool WDT_Is_Allowed(void);
bool WDT_Has_World_Map(void);
bool WDT_Territory_Uses_Ion_Storms(int index);
char const * WDT_Territory_Profile_Name(int index);

#define WDT_RULES_VIEW_MAX_ADJACENT 12

// A territory's rules as WDTRULES.INI sets them, for screens and the session setup to read.
struct WDTTerritoryRulesView
{
	bool FromRuleFile;			// False when the rule file is not in use; the rest then holds stock defaults.
	char const * ProfileName;
	char const * Summary;
	bool AllowMCV;
	bool Superweapons;
	bool IonStorms;
	bool Capital;
	bool LockMap;
	int LoadoutBudget;
	int AdjacentCount;
	unsigned char Adjacent[WDT_RULES_VIEW_MAX_ADJACENT];
};

WDTTerritoryRulesView WDT_Territory_Rules(int index);
bool WDT_Read_Progress(char const * handle, int & side, int & map_id, int & gdi, int & nod, int & contested);

#define WDT_TOUR_SLICE 30
#define WDT_TOUR_SLOTS (WDT_TOUR_SLICE * 2)

// One territory of the tour as the tour screen shows it. Index 0 to 29 is North America, 30 to 59 Europe.
struct WDTTourTerritoryType
{
	char Name[40];
	char Profile[48];
	char Summary[128];
	int Owner;				// WDTState::CONTESTED, GDI or NOD.
	int Tech;
	int Credits;
	int Players;
	int Units;
	bool FromRuleFile;
	bool Bases;
	bool AllowMCV;
	bool Superweapons;
	bool IonStorms;
	bool Capital;
};

struct WDTTourType
{
	int Side;				// 2 GDI, 3 Nod, 0 until chosen.
	int CycleID;
	int Difficulty;			// DiffType.
	bool SideConfirmed;		// False for a new or imported record until the player confirms the side once.
	WDTTourTerritoryType Territory[WDT_TOUR_SLOTS];
};

bool WDT_Tour_Read(WDTTourType & tour);
void WDT_Tour_Set_Side(int side);
void WDT_Tour_Set_Difficulty(int difficulty);
void WDT_Tour_Restart(void);
bool WDT_Tour_Deploy(int territory, bool (*progress)(void));

// Where each tour territory's battlefield preview is cached, keyed by its generator settings and
// seed and by the generator and renderer revisions. A territory without a fixed seed gets an empty
// path, since its battlefield is rolled at deploy time.
int const WDT_PREVIEW_PATH_SIZE = 160;
void WDT_Tour_Preview_Paths(char (*paths)[WDT_PREVIEW_PATH_SIZE]);

// Generates a territory's battlefield from the menu and caches its preview, leaving the session,
// the generator settings and the loaded tour rules as they were. Returns false when it has no fixed seed.
bool WDT_Tour_Render_Preview(int territory, bool (*progress)(void));
bool WDT_Commit_Territory(int index);

// Records which tour territory, cycle and side the battle being set up for local territory
// `index` of the continent in play counts for.
void WDT_Mark_Battle(int index);

// The name of the territory a tour battle is fought over, or NULL outside a tour battle.
char const * WDT_Battle_Name(void);

class SaveStreamClass;

// Carries Session.IsWDT and the battle WDT_Mark_Battle recorded through a save. A load also
// puts the tour state back for that battle's continent.
void WDT_Serialize_Battle(SaveStreamClass & stream);

// Ends any tour battle; used when a loaded save is not one.
void WDT_Forget_Battle(void);

class INIClass;

// The active profile's tour record, Profiles\<name>\WDT.INI, section [Tour]. The first load
// imports the legacy WDTHist.ini entry for `handle`. Save writes the profile file.
bool WDT_Load_Tour_Record(INIClass & ini, char const * handle);
bool WDT_Save_Tour_Record(INIClass const & ini);

/// Owning smart pointer; deletes the held object on destruction and reassignment.
template <class T>
class WDTPointer
{
public:
	WDTPointer(T *ptr = NULL) : Ptr(ptr) {}
	~WDTPointer(void)
	{
		if (Ptr != NULL) {
			delete Ptr;
			Ptr = NULL;
		}
	}

	const WDTPointer<T> & operator=(T * ptr)
	{
		if (Ptr != NULL) {
			delete Ptr;
		}
		Ptr = ptr;
		return(*this);
	}

	T *operator *(void) const
	{
		return(Ptr);
	}

	/*
	 * This is the object the pointer owns. Assigning over it or destroying the pointer
	 * deletes it, which is the whole point of the wrapper.
	 */
	T *Ptr;
};
