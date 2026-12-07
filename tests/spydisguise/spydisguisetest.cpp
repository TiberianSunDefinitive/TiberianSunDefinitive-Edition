/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#ifndef SPYDISGUISE_PURE_ONLY
#define SPYDISGUISE_PURE_ONLY
#endif
#include "spydisguise.h"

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

} // namespace


int main()
{
	using SpyDisguise::Show_Disguise;

	Check(!Show_Disguise(false, false, false, true, true, false), "non-spy infantry never shows disguise");
	Check(!Show_Disguise(true, false, true, true, true, true), "own spy shows real image, name, and colour");
	Check(!Show_Disguise(true, false, false, true, true, true), "allied spy shows real image, name, and colour");
	Check(Show_Disguise(true, false, false, true, true, false), "enemy spy appears disguised to local player");

	// Spectator view: no watched house shows all spies undisguised; watching a house adopts its alliances.
	Check(!Show_Disguise(true, true, false, false, true, false), "unwatched observer sees real spy (null viewer is safe)");
	Check(!Show_Disguise(true, true, true, true, true, true), "observer watching spy owner sees real spy");
	Check(!Show_Disguise(true, true, false, true, true, true), "observer watching ally sees real spy");
	Check(Show_Disguise(true, true, true, true, true, false), "observer watching rival sees enemy spy disguised");

	// Null owner / null viewer safety.
	Check(!Show_Disguise(true, false, false, false, true, false), "null PlayerPtr does not crash or claim disguise");
	Check(!Show_Disguise(true, false, false, true, false, false), "null spy owner does not claim disguise");

	return(Failures == 0 ? 0 : 1);
}
