/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The friendly fire rule: which hits are turned away when the lobby option is off.

#include "friendlyfire.h"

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


// Arguments: option, damage, has source house, source is victim, same house, allied.
bool Spares(bool on, int damage, bool known, bool self, bool same, bool ally)
{
	return(FriendlyFire::Spares(on, damage, known, self, same, ally));
}


void Test_Option_On(void)
{
	Check(!Spares(true, 50, true, false, true, true), "option on: a hit on the firer's own house lands");
	Check(!Spares(true, 50, true, false, false, true), "option on: a hit on an ally lands");
	Check(!Spares(true, 50, true, false, false, false), "option on: a hit on an enemy lands");
}


void Test_Option_Off(void)
{
	Check(Spares(false, 50, true, false, true, true), "option off: a hit on the firer's own house is turned away");
	Check(Spares(false, 50, true, false, false, true), "option off: a hit on an ally is turned away");
	Check(!Spares(false, 50, true, false, false, false), "option off: a hit on an enemy lands");
	Check(!Spares(false, 50, true, false, false, false), "option off: a hit by a house that has broken the alliance lands");
}


void Test_Exceptions(void)
{
	Check(!Spares(false, 50, false, false, false, false), "no source house (Tiberium, veins, storms) always lands");
	Check(!Spares(false, 50, false, false, true, true), "no source house lands even if the flags were set");
	Check(!Spares(false, 50, true, true, true, true), "a unit that destroys itself still dies");
	Check(!Spares(false, -40, true, false, true, true), "repair and healing to an ally still work");
	Check(!Spares(false, -1, true, false, false, true), "a single point of healing still works");
	Check(!Spares(false, 0, true, false, true, true), "no damage is nothing to turn away");
	Check(Spares(false, 1, true, false, false, true), "a single point of damage to an ally is turned away");
}

}


int main(void)
{
	Test_Option_On();
	Test_Option_Off();
	Test_Exceptions();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
