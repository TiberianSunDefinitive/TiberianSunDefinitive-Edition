/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tibspreadstage.h"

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

}

int main()
{
	// Omitted (negative) MinSpreadStage preserves stock overlay_data > heap_id / 2.
	Check(!TibSpreadStage::Can_Spread_At_Stage(0, -1, 0), "legacy tib 0 stage 0 cannot spread");
	Check(TibSpreadStage::Can_Spread_At_Stage(1, -1, 0), "legacy tib 0 stage 1 can spread");
	Check(!TibSpreadStage::Can_Spread_At_Stage(1, -1, 2), "legacy tib 2 stage 1 cannot spread");
	Check(TibSpreadStage::Can_Spread_At_Stage(2, -1, 2), "legacy tib 2 stage 2 can spread");
	Check(!TibSpreadStage::Can_Spread_At_Stage(1, -1, 3), "legacy tib 3 stage 1 cannot spread");
	Check(TibSpreadStage::Can_Spread_At_Stage(2, -1, 3), "legacy tib 3 stage 2 can spread");

	// Explicit MinSpreadStage is inclusive.
	Check(!TibSpreadStage::Can_Spread_At_Stage(4, 5, 0), "explicit min 5 rejects stage 4");
	Check(TibSpreadStage::Can_Spread_At_Stage(5, 5, 0), "explicit min 5 allows stage 5");
	Check(TibSpreadStage::Can_Spread_At_Stage(6, 5, 0), "explicit min 5 allows stage 6");
	Check(TibSpreadStage::Can_Spread_At_Stage(0, 0, 3), "explicit min 0 allows stage 0");

	// Effective_Spawn_Stage handles default (5), explicit values, and frame_count clamping.
	Check(TibSpreadStage::Effective_Spawn_Stage(-1, 12) == 5, "omitted spawn stage defaults to 5");
	Check(TibSpreadStage::Effective_Spawn_Stage(0, 12) == 0, "explicit spawn stage 0 kept");
	Check(TibSpreadStage::Effective_Spawn_Stage(8, 12) == 8, "explicit spawn stage 8 kept");
	Check(TibSpreadStage::Effective_Spawn_Stage(20, 12) == 11, "spawn stage clamps to frame_count - 1");
	Check(TibSpreadStage::Effective_Spawn_Stage(-1, 3) == 2, "default spawn stage clamps for short frame count");
	Check(TibSpreadStage::Effective_Spawn_Stage(5, 0) == 0, "zero frame count clamps spawn stage to 0");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
