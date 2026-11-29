/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Hand-off logic for the Discord in-game overlay (overlayhost.cpp). The overlay hooks the
// game's present call and takes over the mouse and keyboard while open, and does not tell the game
// when that happens, so the game infers it from signals it can read. This file holds the pure
// decisions: which loaded module is an overlay, and when the signals add up to "an overlay has
// the input" and to "it has given it back".

#pragma once

#include <cctype>
#include <cstring>

namespace OverlayState {

enum ModuleKind {
	MODULE_NONE,
	MODULE_DISCORD,
};

// Names are compared without regard to case. Only the overlay renderer modules count: loading
// the Discord client library says nothing about an overlay.
inline bool Name_Equals(char const * name, char const * wanted)
{
	if (name == nullptr || wanted == nullptr) {
		return(false);
	}
	while (*name != '\0' && *wanted != '\0') {
		if (std::tolower((unsigned char)*name) != std::tolower((unsigned char)*wanted)) {
			return(false);
		}
		name++;
		wanted++;
	}
	return(*name == *wanted);
}

inline ModuleKind Classify_Module(char const * name)
{
	if (Name_Equals(name, "DiscordHook64.dll") || Name_Equals(name, "DiscordHook.dll")) {
		return(MODULE_DISCORD);
	}
	return(MODULE_NONE);
}

// What one poll can see. Every field is something the game can read without either overlay's SDK.
struct Signals
{
	bool ModulePresent = false;		// An overlay module is loaded in this process.
	bool AppActive = false;			// The game's window has the application focus (GameInFocus).
	bool ConfineWanted = false;		// The game wants the mouse held inside its window.
	bool ClipLost = false;			// The game holds the confinement and somebody else cleared it.
	bool ForegroundOther = false;	// A window that is not the game's has the foreground.
	int InputMessages = 0;			// Mouse and keyboard messages that reached the game since the last poll.
};

enum Event {
	EVENT_NONE,
	EVENT_OPENED,
	EVENT_CLOSED,
};

// A change needs the same reading on consecutive polls so one odd sample does nothing. An overlay
// that has the input is seen by the window losing it to another window, or by the mouse
// confinement being cleared, and it has given it back when the confinement is restored or when
// input reaches the game again. Input that reaches the game while the other signal still shows
// is taken as the overlay passing clicks through (Discord's unlocked overlay), so the game takes
// the input back and waits for that signal to clear before it trusts it again.
class Tracker
{
	public:
		static int const OPEN_POLLS = 2;
		static int const CLOSE_POLLS = 2;
		static int const INPUT_THRESHOLD = 2;

		Event Update(Signals const & signals)
		{
			bool const evidence = signals.ModulePresent && signals.AppActive && (signals.ClipLost || signals.ForegroundOther);

			if (!signals.ModulePresent || !signals.AppActive) {
				// Losing the application focus is the game's own focus handling; the hand-off stands down.
				bool const was = Active;
				Reset();
				return(was ? EVENT_CLOSED : EVENT_NONE);
			}

			if (!evidence) {
				Armed = true;
			}

			if (!Active) {
				if (evidence && Armed) {
					OpenCount++;
					if (OpenCount >= OPEN_POLLS) {
						Active = true;
						OpenCount = 0;
						CloseCount = 0;
						return(EVENT_OPENED);
					}
				} else {
					OpenCount = 0;
				}
				return(EVENT_NONE);
			}

			bool const returned = (signals.ConfineWanted && !signals.ClipLost && !signals.ForegroundOther)
				|| signals.InputMessages >= INPUT_THRESHOLD || !evidence;
			if (returned) {
				CloseCount++;
				if (CloseCount >= CLOSE_POLLS) {
					if (evidence) {
						Armed = false;
					}
					Active = false;
					CloseCount = 0;
					OpenCount = 0;
					return(EVENT_CLOSED);
				}
			} else {
				CloseCount = 0;
			}
			return(EVENT_NONE);
		}

		bool Is_Active(void) const {return(Active);}

		void Reset(void)
		{
			Active = false;
			Armed = true;
			OpenCount = 0;
			CloseCount = 0;
		}

	private:
		bool Active = false;
		bool Armed = true;
		int OpenCount = 0;
		int CloseCount = 0;
};

}
