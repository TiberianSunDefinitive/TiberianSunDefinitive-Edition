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

namespace OpenTSSteam {

// Call on the foreground menu thread. Available checks whether the overlay can send invitations.
bool Available(void);

// True means Steam was asked to open its friend picker. Delivery is up to the player.
bool Invite(std::string const & code);

// Opens the Steam client's friends list. Needs no Steam application or SDK. False means Steam did not open.
bool Open_Chat(void);

// Pumps callbacks and returns a pending CnCNet ticket once for the player to review.
std::string Poll_Invite(void);

}
