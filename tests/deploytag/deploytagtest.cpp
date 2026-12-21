/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "deploytag.h"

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
	using namespace DeployTag;

	Check(!Transfer_Before_Stun(false), "default off keeps post-Stun transfer");
	Check(Transfer_Before_Stun(true), "enabled option transfers before Stun");

	// Failed Unlimbo leaves tag on source unit unchanged.
	auto r = Simulate_Transfer(true, 2, false, false, true);
	Check(!r.TransferredBeforeStun && !r.TransferredAfterStun && r.SourceHasTag && !r.TargetHasTag && r.FinalAttachCount == 2,
		"failed deploy keeps tag on vehicle (off)");
	r = Simulate_Transfer(true, 2, false, true, true);
	Check(!r.TransferredBeforeStun && !r.TransferredAfterStun && r.SourceHasTag && !r.TargetHasTag && r.FinalAttachCount == 2,
		"failed deploy keeps tag on vehicle (on)");

	// No tag present.
	r = Simulate_Transfer(false, 0, true, true, true);
	Check(!r.TransferredBeforeStun && !r.TransferredAfterStun && !r.TargetHasTag && !r.SourceHasTag && r.FinalAttachCount == 0,
		"untagged deploy transfers nothing");

	// Default off when Stun clears tag (AI loss reproduction).
	r = Simulate_Transfer(true, 1, true, false, true);
	Check(!r.TransferredBeforeStun && !r.TransferredAfterStun && !r.TargetHasTag && !r.SourceHasTag && r.FinalAttachCount == 0,
		"default off loses tag if Stun clears it");

	// Default off when Stun keeps tag (normal human case).
	r = Simulate_Transfer(true, 1, true, false, false);
	Check(!r.TransferredBeforeStun && r.TransferredAfterStun && r.TargetHasTag && !r.SourceHasTag && r.FinalAttachCount == 1,
		"default off transfers after Stun when retained");

	// PersistTagsOnAIDeploy=yes preserves tag and AttachCount even if Stun clears tag.
	r = Simulate_Transfer(true, 1, true, true, true);
	Check(r.TransferredBeforeStun && !r.TransferredAfterStun && r.TargetHasTag && !r.SourceHasTag && r.FinalAttachCount == 1,
		"enabled option preserves tag when Stun clears it");
	r = Simulate_Transfer(true, 3, true, true, false);
	Check(r.TransferredBeforeStun && !r.TransferredAfterStun && r.TargetHasTag && !r.SourceHasTag && r.FinalAttachCount == 3,
		"enabled option does not duplicate tag or drift AttachCount");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
