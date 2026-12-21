/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// WalkRate sanitization and art-override helpers (#354).

#pragma once

namespace WalkRateLogic {

inline int Sanitize_Walk_Rate(int rate, int fallback = 1)
{
	return(rate > 0 ? rate : (fallback > 0 ? fallback : 1));
}

inline int Apply_Art_Override(int rules_walk_rate, bool art_has_key, int art_walk_rate)
{
	int const base = Sanitize_Walk_Rate(rules_walk_rate, 1);
	return((art_has_key && art_walk_rate > 0) ? art_walk_rate : base);
}

}
