/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies that a generated map saved under a name another saved map already has gets a name of its own.

#include "rmgsavename.h"

#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	std::vector<std::string> const none;
	Check(RMGSaveName::Unique("Temperate Medium x Large 4P 123", none) == "Temperate Medium x Large 4P 123", "a free name is kept");

	std::vector<std::string> const one = {"Lakes"};
	Check(RMGSaveName::Unique("Lakes", one) == "Lakes (2)", "a taken name gets (2)");
	Check(RMGSaveName::Unique("LAKES", one) == "LAKES (2)", "case does not tell names apart");
	Check(RMGSaveName::Unique("Lakes 2", one) == "Lakes 2", "a different name is kept");

	std::vector<std::string> const many = {"Lakes", "lakes (2)", "Lakes (3)"};
	Check(RMGSaveName::Unique("Lakes", many) == "Lakes (4)", "the first free number is used");
	Check(RMGSaveName::Unique("Lakes (2)", many) == "Lakes (2) (2)", "a numbered name that is taken is numbered again");

	Check(RMGSaveName::Same("Abc", "aBC") && !RMGSaveName::Same("Abc", "Abcd"), "names compare without case");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
