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
#include <vector>

namespace OpenTSEpic {

struct Friend
{
	std::string Id;
	std::string Name;
	bool Online = false;
	std::string Status;
};

bool Available(void);
// Only this opens Epic's sign-in page. Later menus sign in with the remembered account.
void Connect(void);
// Signs out of invitations until the next Connect.
void Disconnect(void);
bool Connected(void);
std::string Status(void);
std::vector<Friend> Friends(void);

// A true result starts the send. Status reports its completion.
bool Invite(std::string const & id, std::string const & code);

// Pump Epic on the menu thread while no invitation can be shown. Signs in again when needed.
void Tick(void);

// Pumps Epic and offers each CnCNet ticket once for review.
std::string Poll_Invite(void);

// Only a successful, authorized acceptance of the outstanding offer returns true.
bool Respond(std::string const & ticket, bool accept);

}
