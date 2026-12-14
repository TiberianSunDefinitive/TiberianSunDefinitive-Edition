/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

// What becomes of one key event while the game holds the keyboard (keyhold.h). Pure: no engine
// state, so the tests compile it alone.

enum KeyHoldVerdictType {
	KEYHOLD_PASS,			// Windows and every other program see the key as if nothing held it.
	KEYHOLD_TO_GAME,		// Nobody else sees the key; the game's own keyboard queue gets it.
	KEYHOLD_SWALLOW,		// Nobody sees the key, the game included.
	KEYHOLD_PASS_MASKED,	// Passed, then a mask key follows, so the Windows key alone never opens Start.
};

struct KeyHoldEventType {
	unsigned Vk;		// Virtual key of the event.
	bool Down;			// Key down (or its auto-repeat); false for the release.
	bool Repeat;		// An auto-repeat of a key that is already down.
	bool Injected;		// Made by software (LLKHF_INJECTED), this program's mask key included.
	bool Ctrl;			// Modifiers down when the event arrived.
	bool Shift;
	bool Alt;
	bool Win;
	bool GamePolls;		// The game reads this key's state directly ([Modifiers] keys such as Queue move).
	bool Typing;		// A text field of the game has the keyboard (chat, a name, a save description).
};

// The rule for a new press: every Ctrl, Alt and function-key combination goes to the game except the
// ones Windows itself needs; Windows-key shortcuts are swallowed except lock, task view, the graphics
// reset, input language, HDR and the accessibility tools.
KeyHoldVerdictType KeyHold_Decide(KeyHoldEventType const & event);

char const * KeyHold_Verdict_Name(KeyHoldVerdictType verdict);

// The mask key sent after a lone Windows-key press (unassigned; no keyboard sends it). Windows posts
// it to the game's window like a real key, so the keyboard handler drops it before the game's queue.
unsigned const KEYHOLD_MASK_VK = 0xE8;
bool KeyHold_Is_Mask_Message(unsigned message, unsigned vk);

// Writes "Ctrl+Alt+Esc" and the like for a log line.
void KeyHold_Describe(KeyHoldEventType const & event, char * buffer, int size);


// What became of each key's last press, so its auto-repeats and its release follow it.
enum KeyHoldFateType : std::uint8_t {
	KEYHOLD_FATE_UP,
	KEYHOLD_FATE_PASSED,
	KEYHOLD_FATE_TO_GAME,
	KEYHOLD_FATE_SWALLOWED,
};

struct KeyHoldTrackerType {
	KeyHoldFateType Fate[256];
};

struct KeyHoldStepType {
	KeyHoldVerdictType Verdict;
	bool Block;		// Kept from Windows and every hook after this one.
	bool Post;		// Goes into the game's keyboard queue.
	bool Mask;		// The mask key is to be sent.
};

void KeyHold_Reset(KeyHoldTrackerType & tracker);

// For a fresh install of the hook: keys kept from Windows are forgotten (Windows never saw their press,
// so a release it sees later does nothing), and a passed key is forgotten unless still_down says it is
// down.
void KeyHold_Forget(KeyHoldTrackerType & tracker, bool (*still_down)(unsigned vk));

// One event through the tracker. A press is judged by KeyHold_Decide when holding is open, and passed
// when it is not; an auto-repeat and the release then share its fate whatever the gate or the
// modifiers have become, and an auto-repeat is never posted to the game (its own key path drops them).
KeyHoldStepType KeyHold_Step(KeyHoldTrackerType & tracker, KeyHoldEventType const & event, bool holding);
