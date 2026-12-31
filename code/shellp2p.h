/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

// Private Play uses only Epic relays. A Discord launch consumes one invitation for review. Returns with 2 when both
// players are ready for the game room in EpicRoom.
int Shell_P2P_Screen(bool from_discord = false);

void Shell_P2P_Holo_Shoot(void (*shoot)(void *, char const *), void * context);

bool Shell_Copy_Invite(std::string const & text);

// Returns raw clipboard text for the receiving screen to validate, or empty on failure.
std::string Shell_Paste_Invite(void);
