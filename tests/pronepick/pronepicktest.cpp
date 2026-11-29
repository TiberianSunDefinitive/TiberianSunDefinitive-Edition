/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The toggle rule and the button lamp of the Prone order over mixed selections.

#include "pronepick.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}	// namespace


int main()
{
	using namespace PronePick;

	Check(Toggle(0, 0) == TOGGLE_NONE, "nothing that can hold: the order does nothing");
	Check(Toggle(3, 0) == TOGGLE_HOLD, "none holding: all hold");
	Check(Toggle(3, 1) == TOGGLE_HOLD, "some holding: all hold");
	Check(Toggle(3, 2) == TOGGLE_HOLD, "all but one holding: all hold");
	Check(Toggle(3, 3) == TOGGLE_RELEASE, "all holding: all release");
	Check(Toggle(1, 1) == TOGGLE_RELEASE, "a lone holding soldier is released");

	Check(Lamp(0, 0) == LAMP_OFF, "lamp off with nothing that can hold");
	Check(Lamp(4, 0) == LAMP_OFF, "lamp off with none holding");
	Check(Lamp(4, 2) == LAMP_HALF, "lamp half with some holding");
	Check(Lamp(4, 4) == LAMP_ON, "lamp on with all holding");

	Check(Detection_Range(1536, 100, 384) == 1536, "detection at 100%: the full range");
	Check(Detection_Range(1536, 60, 384) == 921, "detection at 60%: three fifths of the range");
	Check(Detection_Range(512, 50, 384) == 384, "detection never below point-blank");
	Check(Detection_Range(256, 0, 384) == 256, "a range inside point-blank is kept");
	Check(Detection_Range(1536, 0, 384) == 384, "detection at 0%: point-blank only");
	Check(Detection_Range(768, 60, 576) == 576, "a three cell scan keeps the touching cells");

	static_assert(Toggle(2, 2) == TOGGLE_RELEASE);

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
