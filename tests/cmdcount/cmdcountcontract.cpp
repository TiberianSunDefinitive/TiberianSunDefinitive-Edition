/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises how the receiver widens the sender's 16 bit command count across the wrap at 65536.

#include "cmdcount.h"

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

}	// namespace


int main(void)
{
	Check(CommandCount::Widen(0, 0) == 0, "no commands stays at zero");
	Check(CommandCount::Widen(10, 14) == 14, "a larger count moves forward");
	Check(CommandCount::Widen(14, 14) == 14, "a repeated count changes nothing");
	Check(CommandCount::Widen(14, 10) == 14, "a late packet does not move the count back");
	Check(CommandCount::Widen(65530, 5) == 65541, "the count carries across the wrap");
	Check(CommandCount::Widen(65541, 3) == 65541, "a late packet from before the wrap is ignored");
	Check(CommandCount::Widen(200000, static_cast<unsigned short>(200010)) == 200010, "later counts keep following the sender");

	// A sender that issues a command at a time must never stall the receiver's guard.
	unsigned int known = 0;
	bool in_step = true;
	for (unsigned int sent = 1; sent <= 300000; sent++) {
		known = CommandCount::Widen(known, static_cast<unsigned short>(sent));
		in_step = in_step && known == sent;
	}
	Check(in_step, "300000 single steps stay in step through four wraps");

	// A sender that jumps by batches stays in step too, as long as a batch is under half the range.
	known = 0;
	unsigned int sent = 0;
	in_step = true;
	for (int step = 0; step < 5000; step++) {
		sent += 1 + (step % 400);
		known = CommandCount::Widen(known, static_cast<unsigned short>(sent));
		in_step = in_step && known == sent;
	}
	Check(in_step, "batches of up to 400 commands stay in step");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
