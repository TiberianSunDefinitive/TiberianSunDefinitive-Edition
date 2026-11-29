/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Which game modes the lobbies offer, free of engine types so that tests/modeavailability
 * runs it alone. A mode that is retired or disabled is simply not in the list, so a stored
 * name or index that points at it must fall back to the standard game (index 0).
 */
namespace ModeAvailability
{
	/// Is a mode offered? A Tacitus Fragments mode is offered only while the mode's switch is on.
	inline bool Is_Offered(bool is_tacitus, bool tacitus_enabled)
	{
		return(!is_tacitus || tacitus_enabled);
	}

	/// A mode index received from a host, a save or a lobby field, or the standard game when it is out of range.
	inline int Valid_Index(int index, int count)
	{
		return(index >= 0 && index < count ? index : 0);
	}
}
