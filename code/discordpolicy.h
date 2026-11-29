/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the Discord integration may do, decided from the player's two switches and the unattended
// test mode. A background run is cut off from Discord whatever the switches say.

#pragma once

#include <string>

namespace DiscordPolicy
{

struct PlanType
{
	bool Status = false;		// Open the pipe and send the activity.
	bool Invites = false;		// Subscribe to join events and register the launch command.
};

inline PlanType Decide(bool status_key, bool invites_key, bool background)
{
	PlanType plan;
	plan.Status = status_key && !background;
	plan.Invites = plan.Status && invites_key;
	return(plan);
}

// The launch key is written only for a plan with invites, and only when the stored command differs.
inline bool Launch_Key_Needs_Write(PlanType const & plan, std::string const & stored_command, std::string const & wanted_command)
{
	return(plan.Invites && stored_command != wanted_command);
}

}
