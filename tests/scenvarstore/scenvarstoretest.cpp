/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "scenvarstore.h"

#include <climits>
#include <cstdio>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// Index parsing bounds and rejection of malformed keys.
	Check(ScenVarStore::EXTENDED_FLAG_COUNT == 500, "extended flag count is 500");
	Check(ScenVarStore::Parse_Index("0", 500) == 0, "index 0 accepted");
	Check(ScenVarStore::Parse_Index("499", 500) == 499, "index 499 accepted");
	Check(ScenVarStore::Parse_Index(" 42 ", 500) == 42, "whitespace-padded index accepted");
	Check(ScenVarStore::Parse_Index("500", 500) == -1, "index 500 rejected");
	Check(ScenVarStore::Parse_Index("-1", 500) == -1, "negative index rejected");
	Check(ScenVarStore::Parse_Index("", 500) == -1, "empty index rejected");
	Check(ScenVarStore::Parse_Index("12abc", 500) == -1, "trailing garbage rejected");
	Check(ScenVarStore::Parse_Index(nullptr, 500) == -1, "null index rejected");

	// Named entry parsing and 40-byte buffer protection.
	auto g_ok = ScenVarStore::Parse_Named_Entry("123", "  BossPhase  ", 500, false);
	Check(g_ok.Valid && g_ok.Index == 123 && g_ok.Name == "BossPhase" && !g_ok.HasInitialValue, "valid global entry parsed and trimmed");

	std::string const max_ok(39, 'A');
	std::string const too_long(40, 'B');
	Check(ScenVarStore::Parse_Named_Entry("1", max_ok.c_str(), 500, false).Valid, "39-char name fits in 40-byte buffer");
	Check(!ScenVarStore::Parse_Named_Entry("1", too_long.c_str(), 500, false).Valid, "40-char name rejected to prevent overflow");
	Check(!ScenVarStore::Parse_Named_Entry("1", "   ", 500, false).Valid, "blank name rejected");
	Check(!ScenVarStore::Parse_Named_Entry("1", nullptr, 500, false).Valid, "null value rejected");
	Check(!ScenVarStore::Parse_Named_Entry("500", "Valid", 500, false).Valid, "out-of-range index rejected");

	// Local entries with signed 32-bit initial values.
	auto l_neg = ScenVarStore::Parse_Named_Entry("499", "Counter,-2147483648", 500, true);
	Check(l_neg.Valid && l_neg.Index == 499 && l_neg.Name == "Counter" && l_neg.HasInitialValue && l_neg.InitialValue == INT_MIN, "local entry parses INT_MIN");
	auto l_clamp = ScenVarStore::Parse_Named_Entry("2", "Big,999999999999", 500, true);
	Check(l_clamp.Valid && l_clamp.HasInitialValue && l_clamp.InitialValue == INT_MAX, "local entry clamps overflow to INT_MAX");
	auto l_noinit = ScenVarStore::Parse_Named_Entry("3", "Plain", 500, true);
	Check(l_noinit.Valid && l_noinit.Name == "Plain" && !l_noinit.HasInitialValue, "local entry without comma keeps no initial value");

	// Spawner boolean and integer parsing.
	Check(ScenVarStore::Parse_Spawner_Flag("yes") == 1, "spawner yes -> 1");
	Check(ScenVarStore::Parse_Spawner_Flag("TRUE") == 1, "spawner TRUE -> 1");
	Check(ScenVarStore::Parse_Spawner_Flag("no") == 0, "spawner no -> 0");
	Check(ScenVarStore::Parse_Spawner_Flag("false") == 0, "spawner false -> 0");
	Check(ScenVarStore::Parse_Spawner_Flag("-12") == -12, "spawner negative integer parsed");
	Check(ScenVarStore::Parse_Spawner_Flag("42") == 42, "spawner positive integer parsed");
	Check(ScenVarStore::Parse_Spawner_Flag("999999999999") == INT_MAX, "spawner overflow clamps to INT_MAX");
	Check(ScenVarStore::Parse_Spawner_Flag("garbage") == 0, "spawner invalid text returns 0");
	Check(ScenVarStore::Parse_Spawner_Flag(nullptr) == 0, "spawner null returns 0");

	// Legacy trigger events 27/28/36/37 linkage.
	Check(ScenVarStore::Event_Links_Global(27, 7, 0, 0, 7), "GLOBAL_SET links target global");
	Check(ScenVarStore::Event_Links_Global(28, 7, 0, 0, 7), "GLOBAL_CLEAR links target global");
	Check(!ScenVarStore::Event_Links_Global(27, 7, 0, 0, 8), "GLOBAL_SET ignores other global");
	Check(ScenVarStore::Event_Links_Local(36, 9, 0, 0, 9), "LOCAL_SET links target local");
	Check(ScenVarStore::Event_Links_Local(37, 9, 0, 0, 9), "LOCAL_CLEAR links target local");

	// Exhaustive linkage check across all 24 comparison events (56..79).
	for (int ev = 56; ev <= 79; ev++) {
		int const idx = ev - 56;
		bool const is_local = idx >= 12;
		int const group = (idx % 12) / 3;
		int const op_kind = idx % 3;
		int const lhs = 100 + idx;
		int const rhs = 200 + idx;
		int const d2 = (group == 0) ? 999 : rhs;
		int const d3 = (group == 0) ? rhs : 999;

		Check(ScenVarStore::Event_Links_Global(ev, lhs, d2, d3, lhs) == !is_local, "compare event lhs global link matches");
		Check(ScenVarStore::Event_Links_Local(ev, lhs, d2, d3, lhs) == is_local, "compare event lhs local link matches");
		Check(ScenVarStore::Event_Links_Global(ev, lhs, d2, d3, rhs) == (op_kind == 1), "compare event rhs global link matches");
		Check(ScenVarStore::Event_Links_Local(ev, lhs, d2, d3, rhs) == (op_kind == 2), "compare event rhs local link matches");
		Check(!ScenVarStore::Event_Links_Global(ev, lhs, d2, d3, 499), "compare event ignores unrelated global");
		Check(!ScenVarStore::Event_Links_Local(ev, lhs, d2, d3, 499), "compare event ignores unrelated local");
	}

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
