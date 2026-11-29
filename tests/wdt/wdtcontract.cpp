/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <windows.h>

#include "always.h"
#include "ccfile.h"
#include "cdfile.h"
#include "ramfile.h"
#include "mixfile.h"
#include "_mixfile.h"
#include "ini.h"
#include "wdtnet.h"
#include "_pk.h"
#include "pk.h"
#include "rndstraw.h"
#include "addon.h"

// Stubs required by engine components in test harness
void Call_Back(void) {}
RandomStraw CryptRandom;
class Random2Class;
void Sync_Record_Random_Impl(Random2Class const &, int, int, int, bool, void const *) {}
char const * Fetch_String(int) { return ""; }
bool Addon_Enabled(AddonType) { return true; }
class INIClass;
bool WDT_Load_Tour_Record(INIClass &, char const *) { return false; }
bool WDT_Save_Tour_Record(INIClass const &) { return false; }
void Tc32_On_Shp_Retrieved(char const *, void const *) {}

enum BiomeType {
	BIOME_TUNDRA,
	BIOME_TAIGA,
	BIOME_TEMPERATE,
	BIOME_DESERT,
	BIOME_MUTATED,
	BIOME_COUNT,

	BIOME_FIRST = 0,
};

#define ASSERT_TRUE(expr) \
    do { \
        if (!(expr)) { \
            std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
            std::fflush(stdout); \
            std::exit(1); \
        } \
    } while (0)

#define ASSERT_EQ(a, b) \
    do { \
        if ((a) != (b)) { \
            std::printf("FAIL: %s == %s (%lld != %lld) at %s:%d\n", \
                #a, #b, (long long)(a), (long long)(b), __FILE__, __LINE__); \
            std::fflush(stdout); \
            std::exit(1); \
        } \
    } while (0)

#define ASSERT_STREQ(a, b) \
    do { \
        if (std::strcmp((a), (b)) != 0) { \
            std::printf("FAIL: \"%s\" == \"%s\" at %s:%d\n", (a), (b), __FILE__, __LINE__); \
            std::fflush(stdout); \
            std::exit(1); \
        } \
    } while (0)

static char const * const WDTNorthAmericaNames[30] = {
	"North Pacific", "Northern Rockies", "Dakotas", "Black Hills", "Lake Superior",
	"Lawrence", "Northern Gulf", "New England", "Sierra Nevada", "Salt Lake",
	"Great Divide", "Great Plains", "Western Gateway", "Great Lakes", "Appalachians",
	"Southern Cal", "Southern Desert", "White Sands", "Dodge", "Ozarks",
	"Ohio River", "Roanoke", "Gila Desert", "Panhandle", "Texas Gulf",
	"Gulf Coast", "Savannah", "Baja", "Sierra Madre", "Southern Gulf"
};

static char const * const WDTEuropeNames[30] = {
	"Eire", "Britannia", "Norway", "Sweden", "Finland",
	"Bay of Biscay", "La Seine", "Germany", "Poland", "Baltic",
	"Belarus", "Ukraine", "North Atlantic", "Ebro", "Gulf of Lions",
	"Alps", "Liguria", "Adriatic Coast", "Danube Delta", "Black Sea",
	"Sierra Morena", "Sardinia", "Tyrrhenia", "Aegean Coast", "Dardanelles",
	"Mesopotamia", "Gibraltar", "South Med", "Sahara", "Tunisia"
};

static char const * WDT_Local_Territory_Name(int map_id, int index)
{
	if (index < 0) {
		return "Territory";
	}
	char const * const * names = (map_id == 1 || map_id == 2) ? WDTEuropeNames : WDTNorthAmericaNames;
	return names[index % 30];
}

static char const * WDT_Local_Map_Name(int map_id)
{
	return (map_id == 1 || map_id == 2) ? "Europe" : "North America";
}

static void WDT_Apply_Territory_Rules(WDTTerritory * territory, int map_id, int index)
{
	char const * name = WDT_Local_Territory_Name(map_id, index);
	territory->Index = index;
	territory->UnitCount = (unsigned char)(4 + (index % 7));
	territory->TechLevel = (unsigned char)(6 + (index % 5));
	territory->StartingCredits = (unsigned short)(5000 + (index % 5) * 2500);
	territory->NumPlayers = ((index % 5) == 4) ? 4 : 2;
	territory->Width = (unsigned char)(1 + (index % 3));
	territory->Height = (unsigned char)(1 + ((index / 2) % 3));
	territory->Time = (unsigned char)(index % 4);
	territory->Veinholes = (unsigned char)(index % 3);
	territory->Biome = BIOME_TEMPERATE;
	territory->WaterDefault = 40;
	territory->HillsDefault = 40;
	territory->CliffsDefault = 35;
	territory->VegetationDefault = 45;
	territory->CitiesDefault = 30;
	territory->TiberiumAmountDefault = 50;
	territory->TiberiumFieldsDefault = 45;

	if (strstr(name, "Desert") || strstr(name, "Sahara") || strstr(name, "Gila") ||
		strstr(name, "Baja") || strstr(name, "White Sands") || strstr(name, "Cal")) {
		territory->Biome = BIOME_DESERT;
		territory->WaterDefault = 15;
		territory->VegetationDefault = 15;
		territory->HillsDefault = 45;
	} else if (strstr(name, "Norway") || strstr(name, "Sweden") || strstr(name, "Finland") ||
		strstr(name, "Dakotas") || strstr(name, "Rockies")) {
		territory->Biome = BIOME_TUNDRA;
		territory->WaterDefault = 35;
		territory->HillsDefault = 60;
		territory->VegetationDefault = 25;
	} else if (strstr(name, "Alps") || strstr(name, "Hills") || strstr(name, "Divide") ||
		strstr(name, "Sierra") || strstr(name, "Appalach")) {
		territory->Biome = BIOME_TAIGA;
		territory->HillsDefault = 75;
		territory->CliffsDefault = 70;
		territory->AccessibilityDefault = 30;
	}

	if (strstr(name, "Gulf") || strstr(name, "Pacific") || strstr(name, "Atlantic") ||
		strstr(name, "Baltic") || strstr(name, "Med") || strstr(name, "Coast") ||
		strstr(name, "Lake") || strstr(name, "Sea") || strstr(name, "Biscay")) {
		territory->WaterDefault = 80;
	}

	if (Addon_Enabled(ADDON_FIRESTORM) && (index % 11) == 10) {
		territory->Biome = BIOME_MUTATED;
	}
}

static void WDT_Seed_Front_Line(unsigned char * owners, int count)
{
	int first_contested = (count * 2) / 5;
	int first_nod = (count * 3) / 5;
	if (first_nod <= first_contested) {
		first_nod = first_contested + 1;
	}
	for (int i = 0; i < count; i++) {
		if (i < first_contested) {
			owners[i] = WDTState::GDI;
		} else if (i < first_nod) {
			owners[i] = WDTState::CONTESTED;
		} else {
			owners[i] = WDTState::NOD;
		}
	}
}

static void WDT_Advance_Front(unsigned char * owners, int count, int captured, int winner)
{
	if (owners == NULL || captured < 0 || captured >= count) {
		return;
	}
	owners[captured] = (unsigned char)winner;
	int loser = (winner == WDTState::GDI) ? WDTState::NOD : WDTState::GDI;
	if (captured > 0 && owners[captured - 1] == loser) {
		owners[captured - 1] = WDTState::CONTESTED;
	}
	if (captured + 1 < count && owners[captured + 1] == loser) {
		owners[captured + 1] = WDTState::CONTESTED;
	}
}

static int WDT_Parse_Owners(char const * text, unsigned char * owners, int max_count)
{
	if (text == NULL || owners == NULL || max_count <= 0) {
		return 0;
	}

	int count = 0;
	char const * cursor = text;
	while (*cursor != '\0' && count < max_count) {
		while (*cursor == ' ' || *cursor == ',') {
			cursor++;
		}
		if (*cursor == '\0') {
			break;
		}
		owners[count++] = (unsigned char)std::atoi(cursor);
		while (*cursor != '\0' && *cursor != ',') {
			cursor++;
		}
	}
	return count;
}

static bool Contract_WDT_Has_World_Map(void)
{
	if (CCFileClass("WDTMAP.INI").Is_Available()) {
		return (CCFileClass("GDILogo.SHP").Is_Available() || CCFileClass("NODLogo.SHP").Is_Available());
	}
	if (CCFileClass("WDT.MIX").Is_Available()) {
		MFCD mix("WDT.MIX", &FastKey);
		if (CCFileClass("WDTMAP.INI").Is_Available()) {
			return (CCFileClass("GDILogo.SHP").Is_Available() || CCFileClass("NODLogo.SHP").Is_Available());
		}
	}
	return false;
}

static void Init_Keys(void)
{
	RAMFileClass file((void *)Keys, std::strlen((char *)Keys));
	INIClass ini;
	ini.Load(file);
	FastKey = ini.Get_PKey(true);
}

// -----------------------------------------------------------------------------
// Test 1: Mixfile mounting and public key decryption
// -----------------------------------------------------------------------------
static void Test_Mix_Mount_And_FastKey(void)
{
	std::printf("[TEST 1] MIX mount and public key decryption...\n");
	Init_Keys();
	ASSERT_TRUE(FastKey.Plain_Block_Size() > 0);

	CDFileClass::Add_Search_Drive("c:\\Westwood\\SUN\\");
	if (!CCFileClass("WDT.MIX").Is_Available()) {
		// Needs the installed game data, which a fresh clone does not have: ctest reports it as skipped.
		std::printf("SKIP: WDT.MIX is not available (game data not installed)\n");
		std::fflush(stdout);
		std::exit(77);
	}

	// Mount encrypted WDT.MIX
	MFCD * wdtmix = new MFCD("WDT.MIX", &FastKey);
	ASSERT_TRUE(wdtmix != NULL);

	// Inside WDT.MIX, WDTMAP.INI and faction logos must be present
	ASSERT_TRUE(CCFileClass("WDTMAP.INI").Is_Available());
	ASSERT_TRUE(CCFileClass("GDILogo.SHP").Is_Available());
	ASSERT_TRUE(CCFileClass("NODLogo.SHP").Is_Available());

	delete wdtmix;
	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 2: WDT_Has_World_Map contract validation
// -----------------------------------------------------------------------------
static void Test_WDT_Has_World_Map_Contract(void)
{
	std::printf("[TEST 2] WDT_Has_World_Map contract...\n");
	// 1. When WDT.MIX is not currently mounted, Contract_WDT_Has_World_Map() auto-mounts and returns true
	ASSERT_TRUE(Contract_WDT_Has_World_Map());

	// 2. When WDT.MIX is mounted, Contract_WDT_Has_World_Map() returns true immediately
	MFCD * wdtmix = new MFCD("WDT.MIX", &FastKey);
	ASSERT_TRUE(Contract_WDT_Has_World_Map());
	delete wdtmix;

	// 3. Nonexistent file test returns false
	ASSERT_TRUE(!CCFileClass("NONEXISTENT_MAP_TEST.XYZ").Is_Available());

	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 3: WDTMAP.INI Continent and Territory Structures
// -----------------------------------------------------------------------------
static void Test_WdtMap_Continents_And_Territories(void)
{
	std::printf("[TEST 3] WDTMAP.INI continent and territory parsing...\n");
	MFCD * wdtmix = new MFCD("WDT.MIX", &FastKey);

	CCFileClass file("WDTMAP.INI");
	ASSERT_TRUE(file.Is_Available());
	INIClass ini;
	ini.Load(file);
	file.Close();

	// Check [MAPS]
	int map_count = ini.Entry_Count("MAPS");
	ASSERT_EQ(map_count, 2);

	// Check Map 0: North America
	char const * entry0 = ini.Get_Entry("MAPS", 0);
	ASSERT_STREQ(entry0, "0");
	char sec0[64];
	ini.Get_String("MAPS", entry0, "", sec0, sizeof(sec0));
	ASSERT_STREQ(sec0, "NorthAmerica");

	char reg_name0[64], reg_pfx0[64];
	ini.Get_String(sec0, "RegionName", "", reg_name0, sizeof(reg_name0));
	ini.Get_String(sec0, "RegionPrefix", "", reg_pfx0, sizeof(reg_pfx0));
	ASSERT_STREQ(reg_name0, "America");
	ASSERT_STREQ(reg_pfx0, "NA");

	// Enumerate all 30 North America territories
	for (int i = 0; i < 30; i++) {
		char terr_entry[32], terr_sec[64], terr_name[64];
		std::sprintf(terr_entry, "Territory%02d", i);
		int len = ini.Get_String(sec0, terr_entry, "", terr_sec, sizeof(terr_sec));
		ASSERT_TRUE(len > 0);
		ini.Get_String(terr_sec, "Name", "", terr_name, sizeof(terr_name));
		ASSERT_STREQ(terr_name, WDTNorthAmericaNames[i]);
		ASSERT_STREQ(WDT_Local_Territory_Name(0, i), WDTNorthAmericaNames[i]);
	}

	// Check Map 1: Europe
	char const * entry1 = ini.Get_Entry("MAPS", 1);
	ASSERT_STREQ(entry1, "1");
	char sec1[64];
	ini.Get_String("MAPS", entry1, "", sec1, sizeof(sec1));
	ASSERT_STREQ(sec1, "Europe");

	char reg_name1[64], reg_pfx1[64];
	ini.Get_String(sec1, "RegionName", "", reg_name1, sizeof(reg_name1));
	ini.Get_String(sec1, "RegionPrefix", "", reg_pfx1, sizeof(reg_pfx1));
	ASSERT_STREQ(reg_name1, "Europe");
	ASSERT_STREQ(reg_pfx1, "EE");

	// Enumerate all 30 Europe territories
	for (int i = 0; i < 30; i++) {
		char terr_entry[32], terr_sec[64], terr_name[64];
		std::sprintf(terr_entry, "Territory%02d", i);
		int len = ini.Get_String(sec1, terr_entry, "", terr_sec, sizeof(terr_sec));
		ASSERT_TRUE(len > 0);
		ini.Get_String(terr_sec, "Name", "", terr_name, sizeof(terr_name));
		ASSERT_STREQ(terr_name, WDTEuropeNames[i]);
		ASSERT_STREQ(WDT_Local_Territory_Name(1, i), WDTEuropeNames[i]);
	}

	// Verify Map names
	ASSERT_STREQ(WDT_Local_Map_Name(0), "North America");
	ASSERT_STREQ(WDT_Local_Map_Name(1), "Europe");
	ASSERT_STREQ(WDT_Local_Map_Name(2), "Europe");

	delete wdtmix;
	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 4: Territory Rules Application & Biomes
// -----------------------------------------------------------------------------
static void Test_Territory_Rules_And_Biomes(void)
{
	std::printf("[TEST 4] Territory rules application and biome assignments...\n");

	// North America (map 0)
	for (int i = 0; i < 30; i++) {
		WDTTerritory terr;
		WDT_Apply_Territory_Rules(&terr, 0, i);
		ASSERT_EQ(terr.Index, i);
		ASSERT_TRUE(terr.StartingCredits >= 5000 && terr.StartingCredits <= 15000);
		ASSERT_TRUE(terr.TechLevel >= 6 && terr.TechLevel <= 10);
		ASSERT_TRUE(terr.UnitCount >= 4 && terr.UnitCount <= 10);
		ASSERT_TRUE(terr.NumPlayers == 2 || terr.NumPlayers == 4);

		char const * name = WDTNorthAmericaNames[i];
		if ((i % 11) == 10) {
			ASSERT_EQ(terr.Biome, BIOME_MUTATED);
		} else if (std::strstr(name, "Desert") || std::strstr(name, "White Sands") || std::strstr(name, "Cal") || std::strstr(name, "Baja")) {
			ASSERT_EQ(terr.Biome, BIOME_DESERT);
			ASSERT_EQ(terr.WaterDefault, 15);
		} else if (std::strstr(name, "Rockies") || std::strstr(name, "Dakotas")) {
			ASSERT_EQ(terr.Biome, BIOME_TUNDRA);
		} else if (std::strstr(name, "Appalach") || std::strstr(name, "Divide") || std::strstr(name, "Sierra") || std::strstr(name, "Hills")) {
			ASSERT_EQ(terr.Biome, BIOME_TAIGA);
			ASSERT_EQ(terr.HillsDefault, 75);
			ASSERT_EQ(terr.CliffsDefault, 70);
		}

		if (std::strstr(name, "Pacific") || std::strstr(name, "Gulf") || std::strstr(name, "Lake")) {
			ASSERT_EQ(terr.WaterDefault, 80);
		}
	}

	// Europe (map 1)
	for (int i = 0; i < 30; i++) {
		WDTTerritory terr;
		WDT_Apply_Territory_Rules(&terr, 1, i);
		ASSERT_EQ(terr.Index, i);
		char const * name = WDTEuropeNames[i];

		if ((i % 11) == 10) {
			ASSERT_EQ(terr.Biome, BIOME_MUTATED);
		} else if (std::strstr(name, "Sahara")) {
			ASSERT_EQ(terr.Biome, BIOME_DESERT);
			ASSERT_EQ(terr.WaterDefault, 15);
		} else if (std::strstr(name, "Norway") || std::strstr(name, "Sweden") || std::strstr(name, "Finland")) {
			ASSERT_EQ(terr.Biome, BIOME_TUNDRA);
		} else if (std::strstr(name, "Alps") || std::strstr(name, "Sierra")) {
			ASSERT_EQ(terr.Biome, BIOME_TAIGA);
			ASSERT_EQ(terr.HillsDefault, 75);
		}

		if (std::strstr(name, "Atlantic") || std::strstr(name, "Baltic") || std::strstr(name, "Med") ||
			std::strstr(name, "Sea") || std::strstr(name, "Coast") || std::strstr(name, "Biscay")) {
			ASSERT_EQ(terr.WaterDefault, 80);
		}
	}

	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 5: Front Line Seeding and Advancement
// -----------------------------------------------------------------------------
static void Test_Front_Line_Seeding_And_Progression(void)
{
	std::printf("[TEST 5] Front line seeding and campaign progression...\n");
	unsigned char owners[30];
	WDT_Seed_Front_Line(owners, 30);

	// Count owners: 12 GDI, 6 Contested, 12 Nod
	int gdi_count = 0, contested_count = 0, nod_count = 0;
	for (int i = 0; i < 30; i++) {
		if (owners[i] == WDTState::GDI) gdi_count++;
		else if (owners[i] == WDTState::CONTESTED) contested_count++;
		else if (owners[i] == WDTState::NOD) nod_count++;
	}
	ASSERT_EQ(gdi_count, 12);
	ASSERT_EQ(contested_count, 6);
	ASSERT_EQ(nod_count, 12);

	for (int i = 0; i < 12; i++) ASSERT_EQ(owners[i], WDTState::GDI);
	for (int i = 12; i < 18; i++) ASSERT_EQ(owners[i], WDTState::CONTESTED);
	for (int i = 18; i < 30; i++) ASSERT_EQ(owners[i], WDTState::NOD);

	// GDI captures territory 12
	WDT_Advance_Front(owners, 30, 12, WDTState::GDI);
	ASSERT_EQ(owners[12], WDTState::GDI);

	// GDI captures all contested territories up to territory 17
	for (int i = 13; i <= 17; i++) {
		WDT_Advance_Front(owners, 30, i, WDTState::GDI);
		ASSERT_EQ(owners[i], WDTState::GDI);
	}
	// After territory 17 (previously adjacent to Nod 18) was captured by GDI,
	// territory 18 should become Contested!
	ASSERT_EQ(owners[18], WDTState::CONTESTED);

	// Continue advancing GDI until territory 29 is captured
	for (int i = 18; i < 30; i++) {
		WDT_Advance_Front(owners, 30, i, WDTState::GDI);
		ASSERT_EQ(owners[i], WDTState::GDI);
	}

	// Verify all 30 territories are now GDI
	for (int i = 0; i < 30; i++) {
		ASSERT_EQ(owners[i], WDTState::GDI);
	}

	// Reset front and simulate Nod complete sweep
	WDT_Seed_Front_Line(owners, 30);
	for (int i = 17; i >= 0; i--) {
		WDT_Advance_Front(owners, 30, i, WDTState::NOD);
		ASSERT_EQ(owners[i], WDTState::NOD);
	}
	for (int i = 0; i < 30; i++) {
		ASSERT_EQ(owners[i], WDTState::NOD);
	}

	// Edge case tests
	WDT_Advance_Front(NULL, 30, 5, WDTState::GDI);
	WDT_Advance_Front(owners, 30, -1, WDTState::GDI);
	WDT_Advance_Front(owners, 30, 30, WDTState::GDI);

	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 6: Faction Choices, Outcome Mapping, and Extended Factions
// -----------------------------------------------------------------------------
static void Test_Faction_Choices_And_Extended_Factions(void)
{
	std::printf("[TEST 6] Faction choices and extended faction mapping...\n");

	// Factions: 2=GDI, 3=NOD, 4=FORGOTTEN, 5=CABAL
	enum OutcomeType { WIN = 1, LOSE = 2 };

	auto Compute_Winner = [](int chosen_side, int outcome) -> int {
		bool is_nod = (chosen_side == 3 || chosen_side == 5);
		int winner = is_nod ? WDTState::NOD : WDTState::GDI;
		if (outcome == LOSE) {
			winner = is_nod ? WDTState::GDI : WDTState::NOD;
		}
		return winner;
	};

	// GDI (2): Win -> GDI, Lose -> NOD
	ASSERT_EQ(Compute_Winner(2, WIN), WDTState::GDI);
	ASSERT_EQ(Compute_Winner(2, LOSE), WDTState::NOD);

	// Nod (3): Win -> NOD, Lose -> GDI
	ASSERT_EQ(Compute_Winner(3, WIN), WDTState::NOD);
	ASSERT_EQ(Compute_Winner(3, LOSE), WDTState::GDI);

	// Forgotten (4, allied with GDI): Win -> GDI, Lose -> NOD
	ASSERT_EQ(Compute_Winner(4, WIN), WDTState::GDI);
	ASSERT_EQ(Compute_Winner(4, LOSE), WDTState::NOD);

	// CABAL (5, allied with Nod): Win -> NOD, Lose -> GDI
	ASSERT_EQ(Compute_Winner(5, WIN), WDTState::NOD);
	ASSERT_EQ(Compute_Winner(5, LOSE), WDTState::GDI);

	// Test WorldDominationTour::State territory counting for extended factions
	WDTState state;
	state.NumTerritories = 30;
	state.NumTicks = 1;
	state.OwnerHistory = new unsigned char *[1];
	state.OwnerHistory[0] = new unsigned char[30];
	WDT_Seed_Front_Line(state.OwnerHistory[0], 30);

	WorldDominationTour::State snap(&state, 0);

	auto Count_For_Faction = [&snap](int player_faction) -> int {
		int canonical = (player_faction == 3 || player_faction == 5) ? 3 : 2;
		return snap.Count_Owned_Territories(canonical);
	};

	ASSERT_EQ(Count_For_Faction(2), 12); // GDI
	ASSERT_EQ(Count_For_Faction(3), 12); // Nod
	ASSERT_EQ(Count_For_Faction(4), 12); // Forgotten
	ASSERT_EQ(Count_For_Faction(5), 12); // CABAL

	// Advance GDI
	WDT_Advance_Front(state.OwnerHistory[0], 30, 12, WDTState::GDI);
	ASSERT_EQ(Count_For_Faction(2), 13);
	ASSERT_EQ(Count_For_Faction(4), 13);
	ASSERT_EQ(Count_For_Faction(3), 12);
	ASSERT_EQ(Count_For_Faction(5), 12);

	delete[] state.OwnerHistory[0];
	delete[] state.OwnerHistory;
	state.OwnerHistory = NULL;
	state.NumTicks = 0;

	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 7: WDTState, CampaignProperties, Campaign, and Conflict Lifecycle
// -----------------------------------------------------------------------------
static void Test_WDTState_Campaign_And_Conflict(void)
{
	std::printf("[TEST 7] WDTState, Campaign, and Conflict lifecycle...\n");

	WDTState * state = new WDTState;
	state->MapID = 0;
	state->CycleID = 42;
	state->CycleLength = 10;
	state->NumTerritories = 30;
	state->NumTicks = 2;
	state->TickTime = 60;
	state->IsPreviousCycle = false;

	state->ShortDesc = new char[32];
	std::strcpy(state->ShortDesc, "Test North America");
	state->LongDesc = new char[32];
	std::strcpy(state->LongDesc, "Test North America Cycle");
	state->WebURL = new char[1];
	state->WebURL[0] = '\0';

	state->OwnerHistory = new unsigned char *[2];
	state->OwnerHistory[0] = new unsigned char[30];
	state->OwnerHistory[1] = new unsigned char[30];
	WDT_Seed_Front_Line(state->OwnerHistory[0], 30);
	WDT_Seed_Front_Line(state->OwnerHistory[1], 30);
	// In tick 1, GDI captured territory 12
	WDT_Advance_Front(state->OwnerHistory[1], 30, 12, WDTState::GDI);

	for (int i = 0; i < 30; i++) {
		WDTTerritory * terr = new WDTTerritory;
		WDT_Apply_Territory_Rules(terr, 0, i);
		state->Territories.Add(terr);
	}

	// Properties and Campaign validation
	{
		WorldDominationTour::CampaignProperties props(state);
		ASSERT_EQ(props.Get_Cycle_ID(), 42);
		ASSERT_EQ(props.Get_Map_ID(), 0);
		ASSERT_EQ(props.Get_Current_Tick(), 1);
		ASSERT_STREQ(props.Get_Short_Desc(), "Test North America");

		WorldDominationTour::Campaign campaign("TestCampaign", props);
		ASSERT_EQ(campaign.Properties.Get_Cycle_ID(), 42);
		ASSERT_STREQ(campaign.Name, "TestCampaign");
		ASSERT_TRUE(campaign.Is_Different_Cycle()); // Fresh campaign differs from recorded cycle 0

		// Initial tick 1 has 5 contested territories remaining (13, 14, 15, 16, 17)
		// because territory 12 was captured by GDI
		ASSERT_EQ(campaign.Conflicts.Count(), 5);

		// FindConflict tests
		WorldDominationTour::Conflict * c12 = campaign.FindConflict(12);
		ASSERT_TRUE(c12 == NULL); // 12 is owned by GDI now, not in dispute

		WorldDominationTour::Conflict * c13 = campaign.FindConflict(13);
		ASSERT_TRUE(c13 != NULL);
		ASSERT_TRUE(c13->Is_Territory_Set());
		ASSERT_EQ(c13->Get_Territory_Index(), 13);

		WorldDominationTour::Conflict * c0 = campaign.FindConflict(0);
		ASSERT_TRUE(c0 == NULL);

		WorldDominationTour::Conflict * c29 = campaign.FindConflict(29);
		ASSERT_TRUE(c29 == NULL);
	}

	delete state;
	std::printf("  -> PASS\n");
}

// -----------------------------------------------------------------------------
// Test 8: WDTHist.ini Serialization and Parsing Round-Trip
// -----------------------------------------------------------------------------
static void Test_WDTHist_Serialization_And_Parsing(void)
{
	std::printf("[TEST 8] WDTHist.ini serialization and parsing...\n");

	// 1. Parsing tests
	unsigned char parsed[30];
	char const * owners_str = "1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0,0,2,2,2,2,2,2,2,2,2,2,2,2";
	int count = WDT_Parse_Owners(owners_str, parsed, 30);
	ASSERT_EQ(count, 30);
	for (int i = 0; i < 12; i++) ASSERT_EQ(parsed[i], 1);
	for (int i = 12; i < 18; i++) ASSERT_EQ(parsed[i], 0);
	for (int i = 18; i < 30; i++) ASSERT_EQ(parsed[i], 2);

	// Whitespace tolerance
	unsigned char parsed_ws[6];
	int count_ws = WDT_Parse_Owners(" 1 ,  0 , 2, 1 , 0 , 2 ", parsed_ws, 6);
	ASSERT_EQ(count_ws, 6);
	ASSERT_EQ(parsed_ws[0], 1);
	ASSERT_EQ(parsed_ws[1], 0);
	ASSERT_EQ(parsed_ws[2], 2);
	ASSERT_EQ(parsed_ws[3], 1);
	ASSERT_EQ(parsed_ws[4], 0);
	ASSERT_EQ(parsed_ws[5], 2);

	// Edge cases
	ASSERT_EQ(WDT_Parse_Owners(NULL, parsed, 30), 0);
	ASSERT_EQ(WDT_Parse_Owners("", parsed, 30), 0);
	ASSERT_EQ(WDT_Parse_Owners("1,2,3", NULL, 30), 0);
	ASSERT_EQ(WDT_Parse_Owners("1,2,3", parsed, 0), 0);

	// 2. INI round-trip
	INIClass ini;
	ini.Put_Int("TestUser", "CampaignID", 77, 0);
	ini.Put_Int("TestUser", "Previous", 3, 0);
	ini.Put_Int("TestUser", "PlayerFaction", 5, 0); // CABAL
	ini.Put_Int("TestUser", "MapID", 1, 0); // Europe
	ini.Put_String("TestUser", "Owners", owners_str);

	// Serialize to RAM buffer and read back
	char buffer[2048];
	std::memset(buffer, 0, sizeof(buffer));
	RAMFileClass ram(buffer, sizeof(buffer));
	ini.Save(ram);

	INIClass loaded_ini;
	RAMFileClass read_ram(buffer, std::strlen(buffer));
	loaded_ini.Load(read_ram);

	ASSERT_EQ(loaded_ini.Get_Int("TestUser", "CampaignID", -1), 77);
	ASSERT_EQ(loaded_ini.Get_Int("TestUser", "Previous", -1), 3);
	ASSERT_EQ(loaded_ini.Get_Int("TestUser", "PlayerFaction", -1), 5);
	ASSERT_EQ(loaded_ini.Get_Int("TestUser", "MapID", -1), 1);

	char loaded_owners[512];
	loaded_ini.Get_String("TestUser", "Owners", "", loaded_owners, sizeof(loaded_owners));
	ASSERT_STREQ(loaded_owners, owners_str);

	unsigned char roundtrip_parsed[30];
	int rcount = WDT_Parse_Owners(loaded_owners, roundtrip_parsed, 30);
	ASSERT_EQ(rcount, 30);
	for (int i = 0; i < 30; i++) {
		ASSERT_EQ(roundtrip_parsed[i], parsed[i]);
	}

	std::printf("  -> PASS\n");
}

int main(void)
{
	std::setvbuf(stdout, NULL, _IONBF, 0);
	std::setvbuf(stderr, NULL, _IONBF, 0);

	std::printf("========================================\n");
	std::printf("Running OpenTS WDT Contract Test Suite\n");
	std::printf("========================================\n");

	Test_Mix_Mount_And_FastKey();
	Test_WDT_Has_World_Map_Contract();
	Test_WdtMap_Continents_And_Territories();
	Test_Territory_Rules_And_Biomes();
	Test_Front_Line_Seeding_And_Progression();
	Test_Faction_Choices_And_Extended_Factions();
	Test_WDTState_Campaign_And_Conflict();
	Test_WDTHist_Serialization_And_Parsing();

	std::printf("========================================\n");
	std::printf("ALL WDT CONTRACT TESTS PASSED (100%%)!\n");
	std::printf("========================================\n");
	return 0;
}
