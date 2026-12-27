/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks how the heights of the trees on slopes are read.

#include "treelift.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

}


int main()
{
	std::vector<std::int8_t> pixels;
	Check(TreeLift::Parse("-7,13", pixels) && pixels == std::vector<std::int8_t>{-7, 13}, "one whole number for each slot");
	Check(TreeLift::Parse(" -7 , 13,,-,5", pixels) && pixels == std::vector<std::int8_t>{-7, 13, 0, 0, 5}, "spaces do not count, an empty place and a dash are 0");
	Check(TreeLift::Parse("", pixels) && pixels.empty(), "an empty line has none");
	Check(TreeLift::Parse("0", pixels) && pixels.size() == 1 && TreeLift::Parse("96,-96", pixels) && pixels.size() == 2, "up to two full cliffs");
	bool is_refused = true;
	for (char const * text : {"7x", "1,2,a", "97", "-97", "1.5", "--3", "99999999999999999999", "1 2"}) {
		is_refused = is_refused && !TreeLift::Parse(text, pixels) && pixels.empty();
	}
	Check(is_refused, "a line with anything else is refused");
	Check(TreeLift::Depth(0) == 0 && TreeLift::Depth(20) == -20 && TreeLift::Depth(-7) == -1, "a raised tree is as near as its cell, a lowered one nearer");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
