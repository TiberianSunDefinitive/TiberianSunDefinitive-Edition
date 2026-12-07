/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "jumpjetqueue.h"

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
	using namespace JumpjetQueue;

	Check(On_Walk_Assign(true, true, true, true, true, false) == WALK_ASSIGN_CLEAR_ENTER,
		"MISSION_ENTER clears nav queue and skips Add_Head");
	Check(On_Walk_Assign(true, true, true, true, true, true) == WALK_ASSIGN_CLEAR_ENTER,
		"MISSION_ENTER clears nav queue even when ArchiveTarget is set");
	Check(On_Walk_Assign(true, true, true, true, false, false) == WALK_ASSIGN_PREPEND_HEAD,
		"normal walk interrupt with no ArchiveTarget prepends target to NavQueue");
	Check(On_Walk_Assign(true, true, true, true, false, true) == WALK_ASSIGN_DIRECT,
		"rally point / ArchiveTarget skips Add_Head and assigns directly");
	Check(On_Walk_Assign(true, true, true, false, true, false) == WALK_ASSIGN_DIRECT,
		"JumpjetLocomotion leaves NavQueue alone");
	Check(On_Walk_Assign(true, true, false, true, true, false) == WALK_ASSIGN_DIRECT,
		"stopped WalkLocomotion assigns directly");
	Check(On_Walk_Assign(false, true, true, true, true, false) == WALK_ASSIGN_DIRECT,
		"null target assigns directly");

	return(Failures == 0 ? 0 : 1);
}
