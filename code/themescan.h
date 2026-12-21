/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace ThemeScan {

struct ThemeSlotState {
	bool Available = false;
	int FailCount = 0;
	int Channels = 0;
	bool ExactLength = false;
};

struct PlaybackSelection {
	int Score = -1;
	int Pending = -1;
};

template <typename ExistsFn, typename ProbeFn>
inline void Refresh_Slots(ThemeSlotState * slots, int count, ExistsFn && exists, ProbeFn && probe)
{
	if (slots == nullptr || count <= 0) {
		return;
	}
	for (int i = 0; i < count; ++i) {
		bool const present = exists(i);
		slots[i].Available = present;
		slots[i].FailCount = 0;
		slots[i].Channels = 0;
		slots[i].ExactLength = false;
		if (present) {
			probe(i);
		}
	}
}

inline void Reconcile_Selection(
	ThemeSlotState const * slots,
	int count,
	int theme_none,
	int theme_pick_another,
	int & score,
	int & pending)
{
	if (score >= 0 && (slots == nullptr || score >= count || !slots[score].Available)) {
		score = theme_none;
	}
	if (pending >= 0 && (slots == nullptr || pending >= count || !slots[pending].Available)) {
		pending = theme_pick_another;
	}
}

inline bool Should_Refresh_After_Side_Prep(bool staging_succeeded)
{
	return(staging_succeeded);
}

}
