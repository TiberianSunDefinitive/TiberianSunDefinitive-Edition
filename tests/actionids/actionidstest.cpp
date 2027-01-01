/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include <cassert>
#include <cstdio>

#include "housecolor.h"
#include "need.hh"
#include "taction.hh"

static_assert(TACTION_TALK_BUBBLE == 105, "the stock action set ends at 105");
static_assert(TACTION_GIVE_CREDITS == 106, "Give Credits is 106");
static_assert(TACTION_ENABLE_SHORT_GAME == 107, "Enable Short Game is 107");
static_assert(TACTION_DISABLE_SHORT_GAME == 108, "Disable Short Game is 108");
static_assert(TACTION_CREATE_BUILDING_AT == 109, "Create Building At is 109");
static_assert(TACTION_HOUSE_DESTROY_ALL == 110, "Destroy all of is 110");
static_assert(TACTION_MAKE_ELITE == 111, "Make Elite is 111");
static_assert(TACTION_ENABLE_ALLY_REVEAL == 112, "Enable Ally Reveal is 112");
static_assert(TACTION_DISABLE_ALLY_REVEAL == 113, "Disable Ally Reveal is 113");
static_assert(TACTION_CREATE_AUTOSAVE == 114, "Create Autosave is 114");
static_assert(TACTION_DELETE_OBJECT == 115, "Delete Attached Objects is 115");
static_assert(TACTION_ALL_ASSIGN_MISSION == 116, "All Assign Mission is 116");
static_assert(TACTION_MAKE_ALLY_ONE_WAY == 117, "Make Ally (One-Way) is 117");
static_assert(TACTION_MAKE_ENEMY_ONE_WAY == 118, "Make Enemy (One-Way) is 118");
static_assert(TACTION_DETACH_SOUND == 139, "Vinifera actions end at 139");
static_assert(TACTION_CHANGE_HOUSE_COLOR == 140, "Change House Color is 140");

static_assert(NEED_HOUSE_AND_CREDITS > NEED_TALK_BUBBLE && NEED_STRUCTURE_PLACEMENT > NEED_HOUSE_AND_CREDITS,
	"the payload types the new actions need follow the stock ones");


int main(void)
{
	HouseColor::SchemeEntry const schemes[] = {
		{"LightGold", 1, true},
		{"LightGold", 32, true},
		{"Gold", 1, true},
		{"Gold", 32, true},
		{"DarkRed", 1, true},
		{"DarkRed", 32, true},
		{"Broken", 1, true},
		{"Broken", 32, false},
	};
	auto fetch = [&](int i) { return schemes[i]; };
	int const count = static_cast<int>(sizeof(schemes) / sizeof(schemes[0]));

	int failures = 0;
	auto check = [&](bool cond, char const * msg) {
		if (!cond) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			++failures;
		}
	};

	check(HouseColor::Resolve_Lit_Scheme("Gold", 0, count, fetch) == 3, "named Gold");
	check(HouseColor::Resolve_Lit_Scheme("  gOlD \t", 0, count, fetch) == 3, "trimmed case-insensitive Gold");
	check(HouseColor::Resolve_Lit_Scheme("DarkRed", 0, count, fetch) == 5, "named DarkRed");
	check(HouseColor::Resolve_Lit_Scheme("0", 0, count, fetch) == 1, "index 0");
	check(HouseColor::Resolve_Lit_Scheme("1", 1, count, fetch) == 3, "index 1");
	check(HouseColor::Resolve_Lit_Scheme("2", 2, count, fetch) == 5, "index 2");
	check(HouseColor::Resolve_Lit_Scheme("", 1, count, fetch) == 3, "empty text fallback");
	check(HouseColor::Resolve_Lit_Scheme("Broken", 0, count, fetch) == -1, "null converter rejected by name");
	check(HouseColor::Resolve_Lit_Scheme("3", 3, count, fetch) == -1, "null converter rejected by index");
	check(HouseColor::Resolve_Lit_Scheme("4", 4, count, fetch) == -1, "out of range index");
	check(HouseColor::Resolve_Lit_Scheme("-1", -1, count, fetch) == -1, "negative string rejected");
	check(HouseColor::Resolve_Lit_Scheme("NotAColor", 0, count, fetch) == -1, "unknown name rejected");
	check(HouseColor::Resolve_Lit_Scheme("", -1, count, fetch) == -1, "negative fallback rejected");
	check(HouseColor::Resolve_Lit_Scheme("", 0, 1, fetch) == -1, "short table rejected");

	if (failures != 0) {
		return 1;
	}
	std::printf("%-64s %s\n", "last stock and extended trigger action numbers are pinned", "ok");
	return 0;
}
