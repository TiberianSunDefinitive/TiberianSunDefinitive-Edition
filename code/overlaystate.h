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

// Discord out-of-process overlay (v3) renders from a separate Discord host process rather than
// injecting DiscordHook64.dll into the game.
inline bool Is_Discord_Process_Name(char const * name)
{
	return(Name_Equals(name, "Discord.exe")
		|| Name_Equals(name, "DiscordPTB.exe")
		|| Name_Equals(name, "DiscordCanary.exe")
		|| Name_Equals(name, "DiscordDevelopment.exe")
		|| Name_Equals(name, "DiscordOverlayHost.exe"));
}

inline bool Classify_Oop_Window(char const * process_name, bool topmost, bool overlaps_game)
{
	return(topmost && overlaps_game && Is_Discord_Process_Name(process_name));
}

// The game kept its sound running for Discord's out-of-process overlay (the focus went to it) and the overlay is gone
// while the game is still not active: the sound is suspended late, as a plain focus loss would have done.
inline bool Suspend_Kept_Audio(bool app_active, bool audio_kept, bool oop_overlay_active)
{
	return(!app_active && audio_kept && !oop_overlay_active);
}

// True when a swap-chain keepalive present should run on this tick so DXGI overlay
// hooks do not starve on static menus before DiscordLoaded flips true.
inline bool Keepalive_Present_Due(
	bool background,
	bool discord_loaded,
	bool discord_status_enabled,
	bool main_window_foreground,
	bool poll_tick_due)
{
	if (background) {
		return(false);
	}
	if (discord_loaded) {
		return(true);
	}
	return(discord_status_enabled && main_window_foreground && poll_tick_due);
}


// The first Windows compatibility layer in a Layers value (AppCompatFlags, words separated by spaces) that works
// against Discord's overlay: a run-as-administrator flag (an elevated game and a normal Discord cannot reach each
// other), a reduced colour or 640x480 mode, the 8/16-bit sync shim, or an old Windows version mode. The word is
// copied to out; false when there is none.
inline bool Hostile_Layer(char const * layers, char * out, int size)
{
	static char const * const hostile[] = {
		"RUNASADMIN", "16BITCOLOR", "256COLOR", "640X480", "8And16BitTimedPriSync",
		"WIN95", "WIN98", "NT4SP5", "WIN2000", "WINXP", "WINXPSP2", "WINXPSP3",
	};
	if (layers == nullptr || out == nullptr || size <= 0) {
		return(false);
	}
	char word[64];
	char const * p = layers;
	while (*p != '\0') {
		while (*p == ' ') {
			p++;
		}
		int length = 0;
		while (*p != '\0' && *p != ' ') {
			if (length + 1 < (int)sizeof(word)) {
				word[length++] = *p;
			}
			p++;
		}
		word[length] = '\0';
		char const * bare = (word[0] == '~' || word[0] == '$') ? word + 1 : word;
		for (char const * wanted : hostile) {
			if (Name_Equals(bare, wanted)) {
				int at = 0;
				for (; bare[at] != '\0' && at + 1 < size; at++) {
					out[at] = bare[at];
				}
				out[at] = '\0';
				return(true);
			}
		}
	}
	return(false);
}

// Removes obsolete legacy 8/16-bit colour mode and 640x480 Windows compatibility tokens
// (left over from original 1999 installers or PCA) while keeping any other user flags.
// Returns true if any obsolete token was stripped and writes the cleaned string into out
// (empty string when no meaningful tokens remain, meaning the registry value can be removed).
inline bool Strip_Legacy_Color_Layers(char const * layers, char * out, int size)
{
	static char const * const obsolete[] = {
		"16BITCOLOR", "256COLOR", "640X480", "8And16BitTimedPriSync", "DWM8And16BitMitigation",
	};
	if (out != nullptr && size > 0) {
		out[0] = '\0';
	}
	if (layers == nullptr || out == nullptr || size <= 0) {
		return(false);
	}
	bool stripped = false;
	bool saw_marker = false;
	char marker = '\0';
	int out_len = 0;
	int kept_tokens = 0;
	char word[64];
	char const * p = layers;
	while (*p != '\0') {
		while (*p == ' ' || *p == '\t') {
			p++;
		}
		if (*p == '\0') {
			break;
		}
		int length = 0;
		while (*p != '\0' && *p != ' ' && *p != '\t') {
			if (length + 1 < (int)sizeof(word)) {
				word[length++] = *p;
			}
			p++;
		}
		word[length] = '\0';
		if (length == 1 && (word[0] == '~' || word[0] == '$')) {
			if (!saw_marker && kept_tokens == 0) {
				saw_marker = true;
				marker = word[0];
			}
			continue;
		}
		char const * bare = (word[0] == '~' || word[0] == '$') ? word + 1 : word;
		bool const has_inline_marker = (bare != word);
		if (has_inline_marker && !saw_marker && kept_tokens == 0) {
			saw_marker = true;
			marker = word[0];
		}
		bool is_obsolete = false;
		for (char const * drop : obsolete) {
			if (Name_Equals(bare, drop)) {
				is_obsolete = true;
				break;
			}
		}
		if (is_obsolete) {
			stripped = true;
			continue;
		}
		if (kept_tokens == 0 && saw_marker) {
			if (out_len + 2 < size) {
				out[out_len++] = marker;
				out[out_len++] = ' ';
			}
		} else if (kept_tokens > 0) {
			if (out_len + 1 < size) {
				out[out_len++] = ' ';
			}
		}
		for (int i = 0; bare[i] != '\0' && out_len + 1 < size; i++) {
			out[out_len++] = bare[i];
		}
		out[out_len] = '\0';
		kept_tokens++;
	}
	if (kept_tokens == 0) {
		out[0] = '\0';
	}
	return(stripped);
}

// What one poll can see. Every field is something the game can read without either overlay's SDK.
struct Signals
{
	bool ModulePresent = false;		// An overlay module is loaded in this process.
	bool OopOverlayActive = false;	// A visible topmost Discord process window overlapping the game has focus.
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
			bool const oop = signals.OopOverlayActive;
			bool const legacy = signals.ModulePresent && signals.AppActive && (signals.ClipLost || signals.ForegroundOther);
			bool const evidence = oop || legacy;

			if (!oop && (!signals.ModulePresent || !signals.AppActive)) {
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

			bool const returned = oop
				? (signals.InputMessages >= INPUT_THRESHOLD)
				: ((signals.ConfineWanted && !signals.ClipLost && !signals.ForegroundOther)
					|| signals.InputMessages >= INPUT_THRESHOLD || !evidence);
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
