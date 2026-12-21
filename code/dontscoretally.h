/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace DontScoreTally {

struct KillAccounting
{
	bool AwardVeterancy;
	bool AwardScore;
	bool RecordKillerTally;
	bool RecordVictimLoss;
};

constexpr KillAccounting Evaluate(bool victim_dont_score)
{
	if (victim_dont_score) {
		return(KillAccounting{false, false, false, true});
	}
	return(KillAccounting{true, true, true, true});
}

}
