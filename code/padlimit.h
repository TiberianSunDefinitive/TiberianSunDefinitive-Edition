/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/
#pragma once

#include <algorithm>

/*
 * One helipad, one aircraft: a house owns at most as many pad aircraft (aircraft that dock at a
 * helipad) as it has helipads, counting those built, in production and queued. A lost pad destroys
 * no aircraft; it only stops new ones until the count fits again.
 */
namespace PadLimit {

	// Is there no room for one more pad aircraft order?
	inline bool Is_Full(int pads, int owned, int queued)
	{
		return(std::max(owned, 0) + std::max(queued, 0) >= std::max(pads, 0));
	}

	// How many queued orders (unpaid) must be dropped, newest first, for the count to fit the pads.
	// Aircraft already built or in production are never taken away.
	inline int Excess_Queued(int pads, int owned, int queued)
	{
		queued = std::max(queued, 0);
		int const over = std::max(owned, 0) + queued - std::max(pads, 0);
		return(std::clamp(over, 0, queued));
	}

}
