/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "keyholdrule.h"

#include <windows.h>

#include <cstdio>


namespace {

bool Is_Modifier(unsigned vk)
{
	switch (vk) {
		case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
		case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
		case VK_MENU: case VK_LMENU: case VK_RMENU:
			return(true);
	}
	return(false);
}


bool Is_Win(unsigned vk)
{
	return(vk == VK_LWIN || vk == VK_RWIN);
}


// Volume, mute, media, browser and launch keys.
bool Is_Media(unsigned vk)
{
	return(vk >= VK_BROWSER_BACK && vk <= VK_LAUNCH_APP2);
}


bool Is_Function(unsigned vk)
{
	return(vk >= VK_F1 && vk <= VK_F24);
}


bool Is_IME_Key(unsigned vk)
{
	switch (vk) {
		case VK_KANA: case VK_IME_ON: case VK_JUNJA: case VK_FINAL:
		case VK_HANJA: case VK_IME_OFF: case VK_CONVERT: case VK_NONCONVERT:
		case VK_ACCEPT: case VK_MODECHANGE: case VK_PROCESSKEY:
		case VK_OEM_ATTN: case VK_OEM_FINISH:
		case VK_OEM_COPY: case VK_OEM_AUTO: case VK_OEM_ENLW: case VK_OEM_BACKTAB:
			return(true);
	}
	return(false);
}


// Windows-key shortcuts that are never held: lock, task view, the graphics driver reset, input
// language, HDR, and the accessibility tools some players need (Narrator, Magnifier, the on-screen
// keyboard, the accessibility settings, colour filters).
bool Win_Never_Held(KeyHoldEventType const & e)
{
	switch (e.Vk) {
		case 'L':
		case VK_TAB:
		case VK_SPACE:
		case 'U':
		case VK_OEM_PLUS: case VK_ADD:
		case VK_OEM_MINUS: case VK_SUBTRACT:
		case VK_ESCAPE:
			return(true);
		case 'B':
			return((e.Ctrl && e.Shift) || e.Alt);
		case VK_RETURN:
		case 'O':
		case 'C':
			return(e.Ctrl);
	}
	return(false);
}

}


KeyHoldVerdictType KeyHold_Decide(KeyHoldEventType const & e)
{
	// Software keys, this program's mask key among them, and the modifiers themselves always pass,
	// so Windows' idea of which keys are down stays true.
	if (e.Injected || Is_Modifier(e.Vk)) {
		return(KEYHOLD_PASS);
	}

	// Windows sees the Windows key itself, so that the shortcuts it keeps work; a mask key after the
	// first press keeps the key alone from opening Start.
	if (Is_Win(e.Vk)) {
		return((e.Down && !e.Repeat) ? KEYHOLD_PASS_MASKED : KEYHOLD_PASS);
	}

	if (Is_Media(e.Vk) || e.Vk == VK_SNAPSHOT || Is_IME_Key(e.Vk)) {
		return(KEYHOLD_PASS);
	}

	// Never held: the secure attention sequence, task switching, Task Manager, closing the window.
	if (e.Ctrl && e.Alt && e.Vk == VK_DELETE) {
		return(KEYHOLD_PASS);
	}
	if (e.Win) {
		return(Win_Never_Held(e) ? KEYHOLD_PASS : KEYHOLD_SWALLOW);
	}
	// Windows and the active IME handle mode changes even outside a text field.
	if ((e.Ctrl && !e.Alt && e.Vk == VK_SPACE)
		|| (!e.Ctrl && e.Alt && e.Vk == VK_OEM_3)
		|| ((e.Ctrl || e.Alt) && e.Vk == VK_CAPITAL)
		|| (e.Ctrl && !e.Alt && !e.Shift && e.Vk == VK_OEM_PERIOD)) {
		return(KEYHOLD_PASS);
	}
	if (e.Alt && e.Vk == VK_TAB) {
		return(KEYHOLD_PASS);
	}
	if (e.Ctrl && e.Shift && !e.Alt && e.Vk == VK_ESCAPE) {
		return(KEYHOLD_PASS);
	}
	if (e.Alt && e.Vk == VK_F4) {
		return(KEYHOLD_PASS);
	}

	// Windows' own Start and window-cycling keys go to the game, which reads them as Esc.
	if (e.Vk == VK_ESCAPE && (e.Ctrl || e.Alt)) {
		return(KEYHOLD_TO_GAME);
	}

	// While text is typed, AltGr and the editing keys behave as they always do; a key the game polls
	// would never read as down if it were kept from Windows.
	if (e.Typing || e.GamePolls) {
		return(KEYHOLD_PASS);
	}

	// Plain and shifted keys other than function keys pass: nothing else claims them over a game.
	if (e.Ctrl || e.Alt || Is_Function(e.Vk)) {
		return(KEYHOLD_TO_GAME);
	}

	return(KEYHOLD_PASS);
}


bool KeyHold_Is_Mask_Message(unsigned message, unsigned vk)
{
	bool const key_message = message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN || message == WM_SYSKEYUP;
	return(key_message && vk == KEYHOLD_MASK_VK);
}


char const * KeyHold_Verdict_Name(KeyHoldVerdictType verdict)
{
	switch (verdict) {
		case KEYHOLD_PASS: return("pass");
		case KEYHOLD_TO_GAME: return("to-game");
		case KEYHOLD_SWALLOW: return("swallow");
		case KEYHOLD_PASS_MASKED: return("pass-masked");
	}
	return("?");
}


void KeyHold_Describe(KeyHoldEventType const & e, char * buffer, int size)
{
	if (buffer == nullptr || size <= 0) {
		return;
	}
	char key[24];
	if (e.Vk >= VK_F1 && e.Vk <= VK_F24) {
		std::snprintf(key, sizeof(key), "F%u", e.Vk - VK_F1 + 1);
	} else if ((e.Vk >= 'A' && e.Vk <= 'Z') || (e.Vk >= '0' && e.Vk <= '9')) {
		std::snprintf(key, sizeof(key), "%c", (char)e.Vk);
	} else {
		char const * name = nullptr;
		switch (e.Vk) {
			case VK_ESCAPE: name = "Esc"; break;
			case VK_TAB: name = "Tab"; break;
			case VK_SPACE: name = "Space"; break;
			case VK_RETURN: name = "Enter"; break;
			case VK_DELETE: name = "Del"; break;
			case VK_LWIN: name = "LWin"; break;
			case VK_RWIN: name = "RWin"; break;
			case VK_SNAPSHOT: name = "PrtSc"; break;
			case VK_VOLUME_UP: name = "VolUp"; break;
			case VK_OEM_PLUS: name = "Plus"; break;
			case VK_LSHIFT: name = "LShift"; break;
			case VK_LCONTROL: name = "LCtrl"; break;
			case VK_LMENU: name = "LAlt"; break;
		}
		if (name != nullptr) {
			std::snprintf(key, sizeof(key), "%s", name);
		} else {
			std::snprintf(key, sizeof(key), "vk%02X", e.Vk);
		}
	}
	std::snprintf(buffer, (size_t)size, "%s%s%s%s%s%s%s", e.Win && !Is_Win(e.Vk) ? "Win+" : "", e.Ctrl ? "Ctrl+" : "",
		e.Alt ? "Alt+" : "", e.Shift ? "Shift+" : "", key, e.Down ? "" : " up", e.Repeat ? " repeat" : "");
}


void KeyHold_Reset(KeyHoldTrackerType & tracker)
{
	for (KeyHoldFateType & fate : tracker.Fate) {
		fate = KEYHOLD_FATE_UP;
	}
}


void KeyHold_Forget(KeyHoldTrackerType & tracker, bool (*still_down)(unsigned vk))
{
	for (unsigned vk = 0; vk < 256; vk++) {
		KeyHoldFateType & fate = tracker.Fate[vk];
		if (fate == KEYHOLD_FATE_TO_GAME || fate == KEYHOLD_FATE_SWALLOWED) {
			fate = KEYHOLD_FATE_UP;
		} else if (fate == KEYHOLD_FATE_PASSED && (still_down == nullptr || !still_down(vk))) {
			fate = KEYHOLD_FATE_UP;
		}
	}
}


KeyHoldStepType KeyHold_Step(KeyHoldTrackerType & tracker, KeyHoldEventType const & event, bool holding)
{
	KeyHoldStepType step = {KEYHOLD_PASS, false, false, false};
	KeyHoldFateType & fate = tracker.Fate[event.Vk & 0xFF];

	if (!event.Down) {
		if (fate == KEYHOLD_FATE_TO_GAME) {
			step = {KEYHOLD_TO_GAME, true, true, false};
		} else if (fate == KEYHOLD_FATE_SWALLOWED) {
			step = {KEYHOLD_SWALLOW, true, false, false};
		}
		fate = KEYHOLD_FATE_UP;
		return(step);
	}

	if (fate != KEYHOLD_FATE_UP) {
		if (fate == KEYHOLD_FATE_TO_GAME) {
			step = {KEYHOLD_TO_GAME, true, false, false};
		} else if (fate == KEYHOLD_FATE_SWALLOWED) {
			step = {KEYHOLD_SWALLOW, true, false, false};
		}
		return(step);
	}

	if (!holding) {
		fate = KEYHOLD_FATE_PASSED;
		return(step);
	}

	KeyHoldEventType press = event;
	press.Repeat = false;
	step.Verdict = KeyHold_Decide(press);
	switch (step.Verdict) {
		case KEYHOLD_TO_GAME:
			fate = KEYHOLD_FATE_TO_GAME;
			step.Block = true;
			step.Post = true;
			break;
		case KEYHOLD_SWALLOW:
			fate = KEYHOLD_FATE_SWALLOWED;
			step.Block = true;
			break;
		case KEYHOLD_PASS_MASKED:
			fate = KEYHOLD_FATE_PASSED;
			step.Mask = true;
			break;
		case KEYHOLD_PASS:
		default:
			fate = KEYHOLD_FATE_PASSED;
			break;
	}
	return(step);
}
