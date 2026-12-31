/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Decision 15b: Engine controller for text-only character AI chatter & taunts.
// Presentation-only: never alters simulation state, Scen->RandomNumber, or checksums.

#pragma once

#include "aichatter.h"
#include "keepstate.h"

class HouseClass;


namespace AIChatterControl
{
	void Reset(void);
	std::function<void()> Keep(void);		// Who has said what, and when (keepstate.h).
	void House_AI(HouseClass * house);
	void Notify(HouseClass const * house, AIChatter::Event ev, bool bypass_cooldown = false);
	void Notify_Defeated(HouseClass const * defeated_house);
}
