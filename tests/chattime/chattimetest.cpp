/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How long a chat line stays on screen (chattime.h).

#include "chattime.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	int const second = 60;
	int const notice = 540;		// MessageDelay=.6 minute of 900 ticks: 9 seconds.

	Check(ChatTime::Timeout(notice, 20, second) == 18 * second, "a short line stays 18 seconds, double the notice time");
	Check(ChatTime::Timeout(120, 20, second) == 12 * second, "a short notice time still gives at least 12 seconds");
	Check(ChatTime::Timeout(notice, 60, second) == 18 * second, "sixty characters is not yet long");
	Check(ChatTime::Timeout(notice, 80, second) == 19 * second, "a long line gains a second per twenty characters");
	Check(ChatTime::Timeout(notice, 1000, second) == 26 * second, "the extra time is capped at eight seconds");
	Check(ChatTime::Timeout(notice, 0, second) > notice, "chat outlasts a notice");
	return(Failures == 0 ? 0 : 1);
}
