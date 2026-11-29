/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace CaptureSwap {

// Does a change of owner count as a capture? A Musical Chairs swap never does. A garrison taking
// over or handing back a civilian structure does not either in the campaign: the structure is
// neither destroyed nor entered, so its tag must not see a "destroyed" or "entered" event.
// Multiplayer and skirmish keep the capture record they always had.
inline bool Is_Silent_Transfer(bool musical_swap, bool garrison_transfer, bool campaign)
{
	return(musical_swap || (garrison_transfer && campaign));
}

}
