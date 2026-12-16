/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "vox.hh"

#include <cstring>

// The announcer line for another house's defeat: a computer is named by its commander.
namespace SpeechDefeatLogic {

struct CommanderLine {
	char const * Name;
	VoxType Voice;
};

// The default commanders of aiprofile.h Default_Commander_Name, spelled as the house shows them.
inline constexpr CommanderLine COMMANDERS[] = {
	{"Col. Traynor", VOX_DEFEATED_GDI_TRAYNOR},
	{"Cdr. Mercer", VOX_DEFEATED_GDI_MERCER},
	{"Maj. Novak", VOX_DEFEATED_GDI_NOVAK},
	{"Col. Sundiata", VOX_DEFEATED_GDI_SUNDIATA},
	{"Lt. Col. Reyes", VOX_DEFEATED_GDI_REYES},
	{"Cdr. Halvorsen", VOX_DEFEATED_GDI_HALVORSEN},
	{"Brother Malachi", VOX_DEFEATED_NOD_MALACHI},
	{"Sister Vesper", VOX_DEFEATED_NOD_VESPER},
	{"Brother Drakov", VOX_DEFEATED_NOD_DRAKOV},
	{"Cdr. Gideon", VOX_DEFEATED_NOD_GIDEON},
	{"Sub-Cdr. Kael", VOX_DEFEATED_NOD_KAEL},
	{"Gen. Moros", VOX_DEFEATED_NOD_MOROS},
};


/// <summary>
/// Fetches the recorded line that names a commander.
/// </summary>
/// <returns>Returns with the line, or VOX_NONE for a name no recording speaks (a custom roster name).</returns>
inline VoxType Commander_Line(char const * name)
{
	if (name == nullptr) {
		return(VOX_NONE);
	}
	for (CommanderLine const & line : COMMANDERS) {
		if (std::strcmp(line.Name, name) == 0) {
			return(line.Voice);
		}
	}
	return(VOX_NONE);
}


inline bool Is_Defeat_Line(VoxType voice)
{
	return(voice >= VOX_DEFEATED_GDI_TRAYNOR && voice <= VOX_COMPUTER_WAS_DEFEATED);
}


/// <summary>
/// Fetches the line spoken when another house is defeated. A human keeps the stock lines; a
/// computer is announced by its commander's recording, else "Computer was defeated", else the
/// stock defeat line, and never as resigned.
/// </summary>
/// <param name="name">The name the house shows (its commander's name when one was assigned).</param>
/// <param name="resign_line_ready">Can the restored resignation line be spoken?</param>
/// <param name="recorded">Callable: does the mounted voice have a recording of this new line?</param>
template <typename Recorded>
inline VoxType Defeat_Line(bool human, bool resigned, char const * name, bool new_lines_on, bool resign_line_ready, Recorded recorded)
{
	if (human) {
		return((resigned && resign_line_ready) ? VOX_PLAYER_HAS_RESIGNED : VOX_PLAYER_WAS_DEFEATED);
	}
	if (new_lines_on) {
		VoxType const commander = Commander_Line(name);
		if (commander != VOX_NONE && recorded(commander)) {
			return(commander);
		}
		if (recorded(VOX_COMPUTER_WAS_DEFEATED)) {
			return(VOX_COMPUTER_WAS_DEFEATED);
		}
	}
	return(VOX_PLAYER_WAS_DEFEATED);
}

}
