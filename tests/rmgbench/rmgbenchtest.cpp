/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks how the entries of a bench list of random maps are read.

#include "rmgbench.h"

#include <cstdio>
#include <string>

using namespace RMGBench;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


void Test_All(void)
{
	Entry entry;
	std::string fault;
	Check(Read_Entry("PacificNW:2:0:6:27181", entry, fault) && entry.Theater == 5 && entry.Width == 2 && entry.Height == 0 && entry.Players == 6
		&& entry.Seed == 27181 && entry.Settings.empty(), "an entry without settings");
	Check(Read_Entry(" tokyo : 230 : 350 : 8 : 7 : UrbanPresence=80, UseIonStorms=yes,Symmetry=0 ", entry, fault) && entry.Theater == 6 && entry.Width == 230
		&& entry.Height == 350 && entry.Settings.size() == 3 && entry.Settings[0].first == "UrbanPresence" && entry.Settings[0].second == 80
		&& entry.Settings[1].second == 1 && entry.Settings[2].second == 0, "one with settings and blanks, in small letters");
	Check(Read_Entry("7:1:1:2:5:", entry, fault) && entry.Theater == 7 && entry.Settings.empty(), "a theater by its number");
	Check(!Read_Entry("Atlantis:1:1:2:5", entry, fault) && !fault.empty(), "no such theater");
	Check(!Read_Entry("9:1:1:2:5", entry, fault) && !Read_Entry("-1:1:1:2:5", entry, fault), "no such theater number");
	Check(!Read_Entry("Desert:1:1:2", entry, fault), "too few parts");
	Check(!Read_Entry("Desert:1:big:2:5", entry, fault), "a size that is no number");
	Check(!Read_Entry("Desert:1:1:2:5:Vegetation", entry, fault) && !Read_Entry("Desert:1:1:2:5:Vegetation=much", entry, fault), "settings without a number");
}

}


int main(void)
{
	Test_All();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
