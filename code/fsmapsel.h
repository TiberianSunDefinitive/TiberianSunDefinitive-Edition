/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>
#include <cstring>

// Decisions of the Firestorm mission selection map. No engine dependencies, so a test can run them
// without game assets.

// Does a won campaign mission lead to the mission selection map? Every Firestorm map says
// SkipMapSelect=yes, and the option overrides that for Firestorm only; the base game keeps its own
// skip flags (Chem Lab, GDI 9B).
inline bool Firestorm_Map_Shown(bool option, bool firestorm, bool skip_flag)
{
	return(!skip_flag || (option && firestorm));
}

// The mission number in a Firestorm map name ("FSNOD07" gives 7), or 0 for any other name.
inline int Firestorm_Mission_Number(char const * map)
{
	if (map == nullptr || std::strlen(map) < 7 || (_strnicmp(map, "FSGDI", 5) != 0 && _strnicmp(map, "FSNOD", 5) != 0)) {
		return(0);
	}
	if (!std::isdigit((unsigned char)map[5]) || !std::isdigit((unsigned char)map[6])) {
		return(0);
	}
	return((map[5] - '0') * 10 + (map[6] - '0'));
}

// Firestorm stages show the Earth selection map without the bottom briefing panel or voice-over.
inline bool Firestorm_Map_Brief_Shown(char const * map)
{
	return(Firestorm_Mission_Number(map) == 0);
}

// CABAL goes rogue in Nod mission 5, so from the briefing of that mission on, the Brotherhood's
// own relay speaks on the Nod map instead of CABAL.
inline bool Firestorm_Cabal_Hostile(char const * map)
{
	return(_strnicmp(map != nullptr ? map : "", "FSNOD", 5) == 0 && Firestorm_Mission_Number(map) >= 5);
}

// A voice over kept as a loose file under Speech\ is one of the new announcer lines and follows that
// option; the original voice overs inside the MIX files always play. Firestorm map briefings stay off.
inline bool Briefing_Voice_Allowed(char const * name, bool extended_announcer)
{
	if (name == nullptr || name[0] == '\0') {
		return(false);
	}
	if (_strnicmp(name, "Speech\\EVA\\FSMAP_", 17) == 0 || _strnicmp(name, "Speech/EVA/FSMAP_", 17) == 0 ||
		_strnicmp(name, "Speech\\CABAL\\FSMAP_", 19) == 0 || _strnicmp(name, "Speech/CABAL/FSMAP_", 19) == 0) {
		return(false);
	}
	bool loose = _strnicmp(name, "Speech\\", 7) == 0 || _strnicmp(name, "Speech/", 7) == 0;
	return(!loose || extended_announcer);
}
