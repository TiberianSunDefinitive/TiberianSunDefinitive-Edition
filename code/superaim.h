/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Guards a super weapon or support power against a double click on its card: the second click, when the
// pointer has already left the card, would land on the map and fire it. Local input only; the simulation
// never sees a click this turns away. All times are milliseconds on one wrapping clock; a click's are the ones
// Windows stamped on its messages, so a slow frame between the click and its handling does not count as waiting.
namespace SuperAim
{
	/// A click pressed too early still fires when it is held this long.
	inline constexpr unsigned int HOLD_MS = 350;

	struct Guard
	{
		bool IsPicked = false;		// The weapon being aimed was picked with a click, not a key.
		bool IsPressed = false;		// The button went down over the map since the pick.
		unsigned int PickMs = 0;
		unsigned int PressMs = 0;

		void Pick(unsigned int now) { IsPicked = true; IsPressed = false; PickMs = now; }
		void Clear(void) { IsPicked = false; IsPressed = false; }
		void Press(unsigned int now) { IsPressed = true; PressMs = now; }

		/// Is the click let go now the second half of a double click on the card?
		bool Is_Stray(unsigned int now, unsigned int double_click_ms) const
		{
			if (!IsPicked) return(false);
			unsigned int const down = IsPressed ? PressMs : now;
			// The pick is noted when its frame runs, so a click made during that frame may carry an earlier time.
			int const since_pick = (int)(down - PickMs);
			return(since_pick < (int)double_click_ms && now - down < HOLD_MS);
		}
	};
}
