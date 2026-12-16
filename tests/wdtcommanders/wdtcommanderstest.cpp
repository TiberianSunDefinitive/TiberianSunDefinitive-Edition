/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "aiprofile.h"
#include "wdtcommanders.h"

#include <cstdio>
#include <string>
#include <vector>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)


static std::vector<std::string> Default_Roster(int side)
{
	std::vector<std::string> roster;
	for (int i = 0; i < AIProfile::DEFAULT_COMMANDERS_PER_SIDE; i++) {
		roster.push_back(AIProfile::Default_Commander_Name(side, i));
	}
	return(roster);
}


static void Test_Styles(void)
{
	static_assert(WDT_COMMANDER_GENERIC == AIProfile::CMD_CHOICE_GENERIC, "a generic seat must read as generic in Match_Start");

	// The six names of aipersonality.cpp in AIPersonalityIndex order, as gen_wdtrules.py writes them.
	char const * const names[] = {"Balanced", "Rusher", "Turtle", "Guerrilla", "Steamroller", "Urbanist"};
	for (int i = 0; i < WDT_STYLE_COUNT; i++) {
		CHECK(WDT_Style_Index(names[i]) == i);
		CHECK(std::string(WDT_Style_Name(i)) == names[i]);
		CHECK(WDT_Style_Index(WDT_Style_Name(i)) == i);
	}
	CHECK(WDT_Style_Index("steamROLLER") == 4);
	CHECK(WDT_Style_Index("  Turtle \r") == 2);
	CHECK(WDT_Style_Index("") == WDT_STYLE_NONE);
	CHECK(WDT_Style_Index(nullptr) == WDT_STYLE_NONE);
	CHECK(WDT_Style_Index("Random") == WDT_STYLE_NONE);
	CHECK(WDT_Style_Index("Turtles") == WDT_STYLE_NONE);
	CHECK(std::string(WDT_Style_Name(WDT_STYLE_NONE)).empty());
	CHECK(std::string(WDT_Style_Name(WDT_STYLE_COUNT)).empty());
}


static void Test_Roster(void)
{
	std::vector<std::string> const gdi = Default_Roster(AIProfile::SIDE_GDI_IDX);
	std::vector<std::string> const nod = Default_Roster(AIProfile::SIDE_NOD_IDX);

	// Every roster name of the data contract resolves to its own index, in any case.
	char const * const contract_gdi[] = {"Col. Traynor", "Cdr. Mercer", "Maj. Novak", "Col. Sundiata", "Lt. Col. Reyes", "Cdr. Halvorsen"};
	char const * const contract_nod[] = {"Brother Malachi", "Sister Vesper", "Brother Drakov", "Cdr. Gideon", "Sub-Cdr. Kael", "Gen. Moros"};
	for (int i = 0; i < 6; i++) {
		CHECK(WDT_Roster_Index(gdi, contract_gdi[i]) == i);
		CHECK(WDT_Roster_Index(nod, contract_nod[i]) == i);
		CHECK(WDT_Roster_Index(gdi, contract_nod[i]) == -1);
	}
	CHECK(WDT_Roster_Index(nod, "brother malachi") == 0);
	CHECK(WDT_Roster_Index(nod, "") == -1);
	CHECK(WDT_Roster_Index(nod, "Kane") == -1);

	// A named commander wins; an unknown or missing name falls back to the roster entry the slot picks.
	CHECK(WDT_Territory_Commander(nod, "Gen. Moros", 17) == 5);
	CHECK(WDT_Territory_Commander(nod, "Kane", 17) == 17 % 6);
	CHECK(WDT_Territory_Commander(nod, "", 359) == 359 % 6);
	CHECK(WDT_Territory_Commander(std::vector<std::string>(), "Gen. Moros", 3) == WDT_COMMANDER_GENERIC);
	std::vector<std::string> const renamed = {"Alpha", "Bravo", "Charlie"};
	CHECK(WDT_Territory_Commander(renamed, "Cdr. Mercer", 100) == 100 % 3);
	CHECK(WDT_Territory_Commander(renamed, "bravo", 100) == 1);
}


static void Test_Plans(void)
{
	std::vector<std::string> const gdi = Default_Roster(AIProfile::SIDE_GDI_IDX);
	std::vector<std::string> const nod = Default_Roster(AIProfile::SIDE_NOD_IDX);

	// One against one: the enemy is the territory's commander of the other side and plays its style.
	WDTSeatPlanType plan = WDT_Plan_Seats(false, nod, "Sister Vesper", gdi, "Col. Traynor", 42, 1);
	CHECK(plan.Count == 1);
	CHECK(!plan.Ally[0]);
	CHECK(plan.Choice[0] == 1);
	CHECK(plan.Style[0] == 1);
	CHECK(WDT_Opponent_Names(plan, nod) == "Sister Vesper");

	// Two against two: ally first, then two enemies; all three different commanders, enemies on the territory's style.
	for (int slot = 0; slot < 360; slot++) {
		for (int named = -1; named < 6; named++) {
			char const * enemy_name = named >= 0 ? nod[(size_t)named].c_str() : "";
			plan = WDT_Plan_Seats(true, nod, enemy_name, gdi, "", slot, 4);
			CHECK(plan.Count == 3);
			CHECK(plan.Ally[0] && !plan.Ally[1] && !plan.Ally[2]);
			CHECK(plan.Choice[0] >= 0 && plan.Choice[0] < 6);
			CHECK(plan.Choice[1] >= 0 && plan.Choice[1] < 6 && plan.Choice[2] >= 0 && plan.Choice[2] < 6);
			CHECK(plan.Choice[1] != plan.Choice[2]);
			CHECK(named < 0 || plan.Choice[1] == named);
			CHECK(plan.Style[0] == WDT_STYLE_NONE && plan.Style[1] == 4 && plan.Style[2] == 4);
		}
	}
	plan = WDT_Plan_Seats(true, nod, "Gen. Moros", gdi, "Maj. Novak", 7, 4);
	CHECK(plan.Choice[0] == 2 && plan.Choice[1] == 5 && plan.Choice[2] == 0);
	CHECK(WDT_Opponent_Names(plan, nod) == "Gen. Moros and Brother Malachi");

	// The same territory gives the same seats every time.
	WDTSeatPlanType const again = WDT_Plan_Seats(true, nod, "Gen. Moros", gdi, "Maj. Novak", 7, 4);
	for (int i = 0; i < WDT_SEATS_MAX; i++) {
		CHECK(again.Choice[i] == plan.Choice[i] && again.Style[i] == plan.Style[i] && again.Ally[i] == plan.Ally[i]);
	}

	// A one-name roster cannot field two different enemies: the second seat is generic. No roster (AICommanderNames=no):
	// every seat is generic and no name is shown. A style the table does not know leaves the session's.
	std::vector<std::string> const one = {"Solo"};
	plan = WDT_Plan_Seats(true, one, "Solo", gdi, "", 3, 2);
	CHECK(plan.Choice[1] == 0 && plan.Choice[2] == WDT_COMMANDER_GENERIC);
	CHECK(WDT_Opponent_Names(plan, one) == "Solo");
	plan = WDT_Plan_Seats(true, std::vector<std::string>(), "Solo", std::vector<std::string>(), "", 3, 99);
	CHECK(plan.Choice[0] == WDT_COMMANDER_GENERIC && plan.Choice[1] == WDT_COMMANDER_GENERIC && plan.Choice[2] == WDT_COMMANDER_GENERIC);
	CHECK(plan.Style[1] == WDT_STYLE_NONE);
	CHECK(WDT_Opponent_Names(plan, std::vector<std::string>()).empty());
}


// The choices a plan arms are what Match_Start's Resolve_Commander_Choice seats, name for name.
static void Test_Match_Start_Reads_Plan(void)
{
	AIProfile::Dossier dossier;
	AIProfile::Ensure_Roster(dossier);
	AIProfile::Values values;
	std::vector<std::string> const gdi = Default_Roster(AIProfile::SIDE_GDI_IDX);
	std::vector<std::string> const nod = Default_Roster(AIProfile::SIDE_NOD_IDX);

	WDTSeatPlanType const plan = WDT_Plan_Seats(true, gdi, "Cdr. Halvorsen", nod, "Brother Drakov", 200, 0);
	int const sides[3] = {AIProfile::SIDE_NOD_IDX, AIProfile::SIDE_GDI_IDX, AIProfile::SIDE_GDI_IDX};
	unsigned used[AIProfile::SIDES] = {};
	std::string seated[3];
	for (int i = 0; i < 3; i++) {
		int const idx = AIProfile::Resolve_Commander_Choice(dossier, sides[i], plan.Choice[i], used[sides[i]], i, values, 12345u);
		CHECK(idx == plan.Choice[i]);
		used[sides[i]] |= 1u << idx;
		seated[i] = dossier.Commanders[sides[i]][idx].Name;
	}
	CHECK(seated[0] == "Brother Drakov");
	CHECK(seated[1] == "Cdr. Halvorsen");
	CHECK(seated[2] == "Col. Traynor");

	// With AICommanderNames=no every seat is generic, as in a skirmish.
	values.CommanderNames = false;
	CHECK(AIProfile::Resolve_Commander_Choice(dossier, AIProfile::SIDE_GDI_IDX, plan.Choice[1], 0, 1, values, 12345u) == -1);
}


int main(void)
{
	Test_Styles();
	Test_Roster();
	Test_Plans();
	Test_Match_Start_Reads_Plan();
	if (Failures != 0) {
		std::printf("%d failure(s)\n", Failures);
		return(1);
	}
	std::printf("wdtcommanders: all passed\n");
	return(0);
}
