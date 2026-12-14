/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable menu's quick actions, the parts that are pure choices: which campaign the
// CONTINUE tile carries on, and the session readout. Presentation only.

#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace HoloQuick {

struct CampaignCandidateType {
	bool Next = false;		// The campaign has a mission it has reached and not won.
	std::string Last;		// When a mission of it was last won, "YYYY-MM-DD HH:MM:SS", or empty.
};

// The campaign the player was last at, among those with a next mission: the newest win; with no
// win anywhere, the first in the menu's order. -1 when none has a next mission.
inline int Continue_Target(std::vector<CampaignCandidateType> const & candidates)
{
	int best = -1;
	for (int i = 0; i < (int)candidates.size(); i++) {
		if (!candidates[i].Next) continue;
		if (best < 0 || candidates[i].Last > candidates[(size_t)best].Last) best = i;
	}
	return(best);
}

// The QUIT row's SESSION tile: mm:ss in the first hour ("00:12", as the preview), then "11 H 40".
inline std::string Session_Text(long long seconds)
{
	if (seconds < 0) seconds = 0;
	char buffer[32];
	if (seconds < 3600) {
		std::snprintf(buffer, sizeof(buffer), "%02lld:%02lld", seconds / 60, seconds % 60);
	} else {
		std::snprintf(buffer, sizeof(buffer), "%lld H %02lld", seconds / 3600, seconds / 60 % 60);
	}
	return(buffer);
}

} // namespace HoloQuick
