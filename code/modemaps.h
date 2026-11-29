/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Game modes whose rules change the map they are played on. Megawealth turns every Tiberium
// tree and unfed field into a Tiberium Spike and clears the Tiberium.
//
// A match always converts the map it has just read, on every machine, with the conversion the
// mode registers here. The converted copies kept in Cache\ModeMaps\<mode ID>\ (<MAP>_<key>.map,
// a map file that can be opened or copied, and <MAP>_<key>.pvw, its preview) serve the map
// pickers and the player; no match ever reads them.

#pragma once

class MapPreviewClass;

namespace ModeMaps
{
	/// Does the mode at this MODES.INI index change the map it is played on?
	bool Converts(int mode);

	/// Applies the session's mode's conversion, if it has one, to the map that has just been
	/// read. Returns what the conversion placed (Megawealth: Tiberium Spikes). Reads synchronised
	/// state only; Create_Units calls it before anyone is placed.
	int Convert_Loaded_Map(void);

	/// Makes the converted copy and preview of every multiplayer map that has no current one,
	/// for every converting mode, showing progress on the loading screen. Esc stops it; what is
	/// done is kept and the rest is made next time. Does nothing when everything is current.
	/// Only for the menus: never call it during a match.
	void Build_Missing(void);

	/// Loads the mode's converted preview of the map, when a current one exists. False
	/// otherwise, and the caller shows the map's own preview.
	bool Read_Preview(MapPreviewClass & preview, char const * filename, int mode);
}
