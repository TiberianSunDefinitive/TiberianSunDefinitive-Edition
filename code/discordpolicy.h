/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the Discord integration may do, decided from the player's two switches and the unattended
// test mode. A background run is cut off from Discord whatever the switches say. Nothing here depends
// on CnCNet: the switches belong to the whole game (menus, skirmish, campaign, online).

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

// The player's switches live in two sections of SUN.INI: [Discord] (the whole game's, written by the options
// screen) and [CnCNet] (DiscordStatus, DiscordInvites, DiscordAppId: the keys earlier builds and CnCNet's own
// client read and write). Both are written with the same values. A key is -1 when absent, else 0 or 1.
// A switch is on unless either section turns it off, so [CnCNet] DiscordStatus=0 (the test harness writes it)
// keeps Discord off whatever [Discord] says, and an old SUN.INI with only [CnCNet] keeps its choice.
inline bool Merge_Switch(int discord_key, int cncnet_key)
{
	return(discord_key != 0 && cncnet_key != 0);
}

// The application ID: whichever section names one other than the default, [Discord] first; else the default.
inline std::string Merge_App_Id(std::string const & discord_key, std::string const & cncnet_key, std::string const & fallback)
{
	if (!discord_key.empty() && discord_key != fallback) {
		return(discord_key);
	}
	if (!cncnet_key.empty()) {
		return(cncnet_key);
	}
	return(fallback);
}

// Where the game's status goes. The pipe from Game.exe carries it whether or not the Discord bridge is
// installed: Discord learns the game's process from the pipe (from 26.12.6 to 26.12.12 the bridge took the
// status alone and Game.exe opened no pipe). The bridge, when installed, carries it too for the signed-in account.
struct RoutesType
{
	bool Pipe = false;
	bool Bridge = false;
};

inline RoutesType Presence_Routes(PlanType const & plan, bool bridge_installed)
{
	RoutesType routes;
	routes.Pipe = plan.Status;
	routes.Bridge = bridge_installed;
	return(routes);
}

// The launch key is written only for a plan with invites, and only when the stored command differs.
inline bool Launch_Key_Needs_Write(PlanType const & plan, std::string const & stored_command, std::string const & wanted_command)
{
	return(plan.Invites && stored_command != wanted_command);
}

}
