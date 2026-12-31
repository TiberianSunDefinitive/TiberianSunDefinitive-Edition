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
#include "wdtchallenge.h"
#include "wdtnet.h"
#include "wdttour.h"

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

// One territory of the tour as the tour screen shows it. Indices run by theatre in the order of
// WDT_THEATRES (wdttour.h), 30 each: 0 to 29 North America, 30 to 59 Europe, 60 to 89 East Asia and so on.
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
	char Biome[20];			// WDTRULES.INI Biome= and Time=, for the screen's pills.
	char Time[12];
	int AdjacentCount;		// Neighbours (Adjacent=), as indices inside the territory's theatre.
	unsigned char Adjacent[WDT_RULES_VIEW_MAX_ADJACENT];
	char Opponents[2][64];	// The enemy commanders a GDI (0) or Nod (1) player meets here, "A" or "A and B"; empty when generic.
	char Style[16];			// The enemies' playing style (Style=); empty for the session's.
	char Challenge[64];		// The battle's challenge as shown (wdtchallenge.h); empty for none.
	bool ChallengeMet;		// Met in this cycle ([Tour] Challenges=).
};

// The tour's battle log ([Tour] Log=, holotour.h): "slot.winner.opened...", newest first.
int const WDT_TOUR_LOG_SIZE = 384;

struct WDTTourType
{
	int Side;				// 2 GDI, 3 Nod, 0 until chosen.
	int CycleID;
	int Difficulty;			// DiffType.
	bool SideConfirmed;		// A saved cycle with a chosen faction locks both choices.
	WDTTourTerritoryType Territory[WDT_TOUR_SLOTS];
	char Log[WDT_TOUR_LOG_SIZE];
	int ChallengesMet;		// Slots in [Tour] Challenges= this cycle.
};

bool WDT_Tour_Read(WDTTourType & tour);
bool WDT_Tour_Read_Handle(char const * handle, WDTTourType & tour);
// A confirmed restart replaces all fronts. A normal start never overwrites a chosen faction.
bool WDT_Tour_Start(int side, int difficulty, bool restart = false);
bool WDT_Tour_Deploy(int territory, bool (*progress)(void));

// Where each tour territory's battlefield preview is cached, keyed by its generator settings and
// seed and by the generator and renderer revisions. A territory without a fixed seed gets an empty
// path, since its battlefield is rolled at deploy time.
int const WDT_PREVIEW_PATH_SIZE = 160;
void WDT_Tour_Preview_Paths(char (*paths)[WDT_PREVIEW_PATH_SIZE]);

// Generates a territory's battlefield from the menu and caches its preview, leaving the session,
// the generator settings and the loaded tour rules as they were. Returns false when it has no fixed seed.
bool WDT_Tour_Render_Preview(int territory, bool (*progress)(void));

// The preview process only (modemaps.h): makes every preview the tour still lacks, the contested territories first.
// Returns false when it was told to stop.
bool WDT_Tour_Render_Missing_Previews(bool (*stop)(void));
bool WDT_Commit_Territory(int index);

// Bench only ([Benchmark] RMGBenchWDT, spawner.cpp): builds tour territory `territory` (0 to WDT_TOUR_SLOTS - 1) from
// its fixed seed and settings as WDT_Tour_Deploy does (Do_Random_Map), with the fallback seeds only
// when `fallback` is set, and leaves the session and generator settings as they were. The map stays in Map.
struct WDTBenchResult
{
	int Seed = 0;		// The territory's fixed seed; 0 when it has none (nothing is built).
	int Used = 0;		// The seed the map was built from.
	int Biome = 0;
	int Width = 0;
	int Height = 0;
	int Players = 0;
	bool Built = false;
	unsigned long long Checksum = 0;	// RMG_Map_Checksum of the map built.
};
WDTBenchResult WDT_Bench_Territory(int territory, bool fallback);

// Records which tour territory, cycle and side the battle being set up for local territory
// `index` of the continent in play counts for.
void WDT_Mark_Battle(int index);

// The name of the territory a tour battle is fought over, or NULL outside a tour battle.
char const * WDT_Battle_Name(void);

// The challenge of the tour battle in play, or none (outside a tour battle, or none that fits its rules);
// slot receives its tour slot, or -1.
WDTChallengeType WDT_Battle_Challenge(int * slot);

class SaveStreamClass;

// Carries Session.IsWDT and the battle WDT_Mark_Battle recorded through a save. A load also
// puts the tour state back for that battle's continent.
void WDT_Serialize_Battle(SaveStreamClass & stream);

// Ends any tour battle; used when a loaded save is not one.
void WDT_Forget_Battle(void);

// Reads metadata of the active tour battle (territory index, cycle ID, side).
void WDT_Active_Battle_Meta(int & territory, int & cycle, int & side);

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
