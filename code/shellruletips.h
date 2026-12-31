/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "gamemode.h"

#include <string>

namespace ShellRuleTips {

inline constexpr char const * GAME = "Choose the original Tiberian Sun units and maps or include Firestorm content.";
inline constexpr char const * SPEED = "Sets how fast units move, fight and build in real time.";
inline constexpr char const * CREDITS = "Sets each player's starting funds. Some modes cap this amount.";
inline constexpr char const * UNITS = "Sets how many units each player starts with in modes that use starting forces.";
inline constexpr char const * TECH = "Limits which units and buildings are available. Higher levels unlock more technology.";
inline constexpr char const * ZONE = "The safe area shrinks over time. Units left outside it are destroyed.";
inline constexpr char const * ION = "Ion storms disrupt radar and ground aircraft. Requires active weather.";
inline constexpr char const * HORDE[] = {
	"Sets the strength of the attacking waves.",
	"Sets how many levels of enemy waves to survive.",
	"Defend together in co-op or compete against the other players in versus."
};


inline char const * Mode(GameModeType const & mode)
{
	return(mode.Summary[0] ? mode.Summary : "Choose the objectives, victory conditions and available maps.");
}


inline char const * Time_Limit(bool timed)
{
	return(timed ? "Sets how many minutes a match can last. Off removes the time limit."
		: "This mode sets its own end conditions.");
}


inline std::string Rule(int rule, bool fixed)
{
	static constexpr char const * descriptions[] = {
		"Start with a mobile construction vehicle so you can build a base.",
		"Supply crates appear on the battlefield. Collect them for a surprise.",
		"Enemy movements disappear from view when your units lose sight of them.",
		"Unexplored terrain stays hidden until you scout it.",
		"Attacks can bring down bridges and cut off routes.",
		"Pack a construction yard back into an MCV to move your base.",
		"Lose your last building and MCV and you are defeated, even if other units survive.",
		"Engineers damage healthy enemy buildings. Send another to capture a weakened building.",
		"Harvesters are immune to attack.",
		"Players can form and break alliances during the match.",
		"Weather changes during play, including rain, snow and storms.",
		"Players can build and use special weapons and support powers.",
		"Each barracks and war factory can train or build units independently.",
		"Your weapons can damage your own forces and those of your allies.",
		"Allies collect and spend credits from a shared pool.",
		"Trains run on maps with working railways.",
		"Pedestrians, traffic and emergency vehicles appear in towns."
	};
	static_assert(sizeof(descriptions) / sizeof(descriptions[0]) == MODERULE_COUNT);
	return(std::string(descriptions[rule]) + (fixed ? " Locked by this mode." : ""));
}

}
