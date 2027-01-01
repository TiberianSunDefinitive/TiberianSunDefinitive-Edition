/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins which key combinations the game holds while it is in front, how a press decides its
// auto-repeats and its release, and that the hook thread's first message is never lost.

#include <cstdio>

#include <windows.h>

#include "keyholdrule.h"
#include "keyholdthread.h"

namespace {

int Failures = 0;


struct Mods {
	bool Ctrl;
	bool Shift;
	bool Alt;
	bool Win;
};


KeyHoldEventType Event(unsigned vk, Mods mods, bool down = true)
{
	KeyHoldEventType event = {};
	event.Vk = vk;
	event.Down = down;
	event.Ctrl = mods.Ctrl;
	event.Shift = mods.Shift;
	event.Alt = mods.Alt;
	event.Win = mods.Win;
	return(event);
}


KeyHoldVerdictType Decide(unsigned vk, Mods mods, bool down = true, bool repeat = false, bool injected = false, bool polls = false, bool typing = false)
{
	KeyHoldEventType event = Event(vk, mods, down);
	event.Repeat = repeat;
	event.Injected = injected;
	event.GamePolls = polls;
	event.Typing = typing;
	return(KeyHold_Decide(event));
}


void Check(KeyHoldVerdictType got, KeyHoldVerdictType want, char const * what)
{
	bool const ok = got == want;
	std::printf("%-62s %-12s %s\n", what, KeyHold_Verdict_Name(got), ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}


void Check_Step(KeyHoldStepType got, KeyHoldVerdictType verdict, bool block, bool post, bool mask, char const * what)
{
	bool const ok = got.Verdict == verdict && got.Block == block && got.Post == post && got.Mask == mask;
	std::printf("%-62s %-12s block=%d post=%d mask=%d %s\n", what, KeyHold_Verdict_Name(got.Verdict), got.Block ? 1 : 0,
		got.Post ? 1 : 0, got.Mask ? 1 : 0, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}


void Check_True(bool got, char const * what)
{
	std::printf("%-62s %s\n", what, got ? "ok" : "FAILED");
	if (!got) {
		Failures++;
	}
}


Mods const none = {false, false, false, false};
Mods const ctrl = {true, false, false, false};
Mods const alt = {false, false, true, false};
Mods const shift = {false, true, false, false};
Mods const win = {false, false, false, true};
Mods const ctrlalt = {true, false, true, false};


void Rule_Tests(void)
{
	// Never held: what Windows itself needs.
	Check(Decide(VK_DELETE, ctrlalt), KEYHOLD_PASS, "Ctrl+Alt+Del passes");
	Check(Decide('L', win), KEYHOLD_PASS, "Win+L passes");
	Check(Decide(VK_TAB, alt), KEYHOLD_PASS, "Alt+Tab passes");
	Check(Decide(VK_TAB, {false, true, true, false}), KEYHOLD_PASS, "Alt+Shift+Tab passes");
	Check(Decide(VK_TAB, ctrlalt), KEYHOLD_PASS, "Ctrl+Alt+Tab passes");
	Check(Decide(VK_ESCAPE, {true, true, false, false}), KEYHOLD_PASS, "Ctrl+Shift+Esc passes");
	Check(Decide(VK_TAB, win), KEYHOLD_PASS, "Win+Tab passes");
	Check(Decide('B', {true, true, false, true}), KEYHOLD_PASS, "Win+Ctrl+Shift+B passes");
	Check(Decide(VK_F4, alt), KEYHOLD_PASS, "Alt+F4 passes");

	// Input language, HDR and the accessibility tools pass.
	Check(Decide(VK_SPACE, win), KEYHOLD_PASS, "Win+Space (input language) passes");
	Check(Decide('B', {false, false, true, true}), KEYHOLD_PASS, "Win+Alt+B (HDR) passes");
	Check(Decide(VK_RETURN, {true, false, false, true}), KEYHOLD_PASS, "Win+Ctrl+Enter (Narrator) passes");
	Check(Decide(VK_OEM_PLUS, win), KEYHOLD_PASS, "Win+Plus (Magnifier) passes");
	Check(Decide(VK_OEM_MINUS, win), KEYHOLD_PASS, "Win+Minus (Magnifier) passes");
	Check(Decide(VK_ADD, win), KEYHOLD_PASS, "Win+keypad Plus (Magnifier) passes");
	Check(Decide(VK_ESCAPE, win), KEYHOLD_PASS, "Win+Esc (Magnifier off) passes");
	Check(Decide('O', {true, false, false, true}), KEYHOLD_PASS, "Win+Ctrl+O (on-screen keyboard) passes");
	Check(Decide('U', win), KEYHOLD_PASS, "Win+U (accessibility settings) passes");
	Check(Decide('C', {true, false, false, true}), KEYHOLD_PASS, "Win+Ctrl+C (colour filters) passes");

	// The Windows key: Windows sees it, and the first press is masked.
	Check(Decide(VK_LWIN, none), KEYHOLD_PASS_MASKED, "LWin press passes behind a mask key");
	Check(Decide(VK_RWIN, none), KEYHOLD_PASS_MASKED, "RWin press passes behind a mask key");
	Check(Decide(VK_LWIN, none, true, true), KEYHOLD_PASS, "LWin auto-repeat passes unmasked");
	Check(Decide(VK_LWIN, none, false), KEYHOLD_PASS, "LWin release passes");
	Check(Decide('E', win), KEYHOLD_SWALLOW, "Win+E is swallowed");
	Check(Decide('D', win), KEYHOLD_SWALLOW, "Win+D is swallowed");
	Check(Decide('G', win), KEYHOLD_SWALLOW, "Win+G is swallowed");
	Check(Decide('1', win), KEYHOLD_SWALLOW, "Win+1 is swallowed");
	Check(Decide(VK_UP, win), KEYHOLD_SWALLOW, "Win+Up is swallowed");
	Check(Decide('S', {false, true, false, true}), KEYHOLD_SWALLOW, "Win+Shift+S is swallowed");
	Check(Decide('C', win), KEYHOLD_SWALLOW, "Win+C (without Ctrl) is swallowed");
	Check(Decide('O', win), KEYHOLD_SWALLOW, "Win+O (without Ctrl) is swallowed");
	Check(Decide('B', win), KEYHOLD_SWALLOW, "Win+B (alone) is swallowed");
	Check(Decide('E', win, true, false, false, false, true), KEYHOLD_SWALLOW, "Win+E is swallowed while typing too");

	// Windows' switching keys go to the game.
	Check(Decide(VK_ESCAPE, alt), KEYHOLD_TO_GAME, "Alt+Esc goes to the game");
	Check(Decide(VK_ESCAPE, {false, true, true, false}), KEYHOLD_TO_GAME, "Alt+Shift+Esc goes to the game");
	Check(Decide(VK_ESCAPE, ctrl), KEYHOLD_TO_GAME, "Ctrl+Esc goes to the game");
	Check(Decide(VK_ESCAPE, ctrl, true, false, false, false, true), KEYHOLD_TO_GAME, "Ctrl+Esc goes to the game while typing");

	// Other Ctrl, Alt and function-key combinations go to the game, bound or not.
	Check(Decide('Z', alt), KEYHOLD_TO_GAME, "Alt+Z goes to the game");
	Check(Decide('R', alt), KEYHOLD_TO_GAME, "Alt+R goes to the game");
	Check(Decide('S', {true, true, false, false}), KEYHOLD_TO_GAME, "Ctrl+Shift+S goes to the game");
	Check(Decide('1', ctrl), KEYHOLD_TO_GAME, "Ctrl+1 goes to the game");
	Check(Decide(VK_SPACE, alt), KEYHOLD_TO_GAME, "Alt+Space goes to the game");
	Check(Decide(VK_RETURN, alt), KEYHOLD_TO_GAME, "Alt+Enter goes to the game");
	Check(Decide(VK_F2, none), KEYHOLD_TO_GAME, "F2 goes to the game");
	Check(Decide(VK_F3, none), KEYHOLD_TO_GAME, "F3 goes to the game");
	Check(Decide(VK_F10, none), KEYHOLD_TO_GAME, "F10 goes to the game");
	Check(Decide(VK_F9, ctrl), KEYHOLD_TO_GAME, "Ctrl+F9 goes to the game");
	Check(Decide(VK_F1, shift), KEYHOLD_TO_GAME, "Shift+F1 goes to the game");
	Check(Decide(VK_F9, alt), KEYHOLD_TO_GAME, "Alt+F9 goes to the game");
	Check(Decide('Q', ctrlalt), KEYHOLD_TO_GAME, "AltGr+Q outside a text field goes to the game");

	// Plain and shifted keys, keys the game polls, and typing pass.
	Check(Decide('Q', none), KEYHOLD_PASS, "plain Q passes");
	Check(Decide('A', shift), KEYHOLD_PASS, "Shift+A passes");
	Check(Decide(VK_SPACE, none), KEYHOLD_PASS, "plain Space passes");
	Check(Decide('Q', alt, true, false, false, true), KEYHOLD_PASS, "Alt+Q passes when the game polls Q");
	Check(Decide('Q', ctrlalt, true, false, false, false, true), KEYHOLD_PASS, "AltGr+Q passes while typing");
	Check(Decide('V', ctrl, true, false, false, false, true), KEYHOLD_PASS, "Ctrl+V passes while typing");
	Check(Decide(VK_F2, none, true, false, false, false, true), KEYHOLD_PASS, "F2 passes while typing");

	// Always passed: modifiers, software keys, media and print screen.
	Check(Decide(VK_LSHIFT, none), KEYHOLD_PASS, "LShift passes");
	Check(Decide(VK_LCONTROL, none), KEYHOLD_PASS, "LCtrl passes");
	Check(Decide(VK_LMENU, none), KEYHOLD_PASS, "LAlt passes");
	Check(Decide(VK_CONTROL, alt), KEYHOLD_PASS, "Ctrl pressed with Alt down passes");
	Check(Decide('E', win, true, false, true), KEYHOLD_PASS, "injected Win+E passes");
	Check(Decide('1', ctrl, true, false, true), KEYHOLD_PASS, "injected Ctrl+1 passes");
	Check(Decide(0xE8, none, true, false, true), KEYHOLD_PASS, "the injected mask key passes");
	Check(Decide(VK_VOLUME_UP, none), KEYHOLD_PASS, "Volume up passes");
	Check(Decide(VK_MEDIA_PLAY_PAUSE, ctrl), KEYHOLD_PASS, "Ctrl+Play passes");
	Check(Decide(VK_SNAPSHOT, none), KEYHOLD_PASS, "Print Screen passes");
	Check(Decide(VK_SNAPSHOT, alt), KEYHOLD_PASS, "Alt+Print Screen passes");
}


void IME_Tests(void)
{
	Check(Decide(VK_SPACE, ctrl), KEYHOLD_PASS, "Ctrl+Space passes");
	Check(Decide(VK_SPACE, {true, true, false, false}), KEYHOLD_PASS, "Ctrl+Shift+Space passes");
	Check(Decide(VK_OEM_3, alt), KEYHOLD_PASS, "Alt+grave passes");
	Check(Decide(VK_OEM_3, {false, true, true, false}), KEYHOLD_PASS, "Alt+tilde passes");
	Check(Decide(VK_CAPITAL, ctrl), KEYHOLD_PASS, "Ctrl+CapsLock passes");
	Check(Decide(VK_CAPITAL, alt), KEYHOLD_PASS, "Alt+CapsLock passes");
	Check(Decide(VK_CAPITAL, ctrlalt), KEYHOLD_PASS, "Ctrl+Alt+CapsLock passes");
	Check(Decide(VK_OEM_PERIOD, ctrl), KEYHOLD_PASS, "Ctrl+period passes");
	Check(Decide(VK_OEM_PERIOD, {true, true, false, false}), KEYHOLD_TO_GAME, "Ctrl+Shift+period stays in the game");
	Check(Decide(VK_OEM_PERIOD, ctrlalt), KEYHOLD_TO_GAME, "Ctrl+Alt+period stays in the game");
	Check(Decide(VK_OEM_3, ctrlalt), KEYHOLD_TO_GAME, "Ctrl+Alt+grave stays in the game");
	Check(Decide(VK_SPACE, ctrlalt), KEYHOLD_TO_GAME, "Ctrl+Alt+Space stays in the game");
	Check(Decide(VK_CAPITAL, {true, false, false, true}), KEYHOLD_SWALLOW, "Win+Ctrl+CapsLock stays blocked");
	Check(Decide(VK_LSHIFT, ctrl), KEYHOLD_PASS, "Ctrl+LShift (IME / input switch) passes");
	Check(Decide(VK_RSHIFT, ctrl), KEYHOLD_PASS, "Ctrl+RShift (IME / input switch) passes");
	Check(Decide(VK_LCONTROL, shift), KEYHOLD_PASS, "Shift+LCtrl (IME / input switch) passes");
	Check(Decide(VK_LSHIFT, alt), KEYHOLD_PASS, "Alt+LShift (input language switch) passes");
	Check(Decide(VK_RSHIFT, alt), KEYHOLD_PASS, "Alt+RShift (input language switch) passes");
	Check(Decide(VK_LMENU, shift), KEYHOLD_PASS, "Shift+LAlt (input language switch) passes");

	unsigned const keys[] = {VK_KANA, VK_HANGUL, VK_IME_ON, VK_JUNJA, VK_FINAL, VK_HANJA, VK_KANJI, VK_IME_OFF,
		VK_CONVERT, VK_NONCONVERT, VK_ACCEPT, VK_MODECHANGE, VK_PROCESSKEY,
		VK_OEM_ATTN, VK_OEM_FINISH, VK_OEM_COPY, VK_OEM_AUTO, VK_OEM_ENLW, VK_OEM_BACKTAB};
	for (unsigned vk : keys) {
		bool passes = true;
		for (int mask = 0; mask < 16; mask++) {
			Mods const mods = {(mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0, (mask & 8) != 0};
			if (Decide(vk, mods) != KEYHOLD_PASS) passes = false;
		}
		char label[64];
		std::snprintf(label, sizeof(label), "IME key 0x%02X passes with any modifiers", vk);
		Check_True(passes, label);
	}

	KeyHoldTrackerType tracker;
	KeyHold_Reset(tracker);
	Check_Step(KeyHold_Step(tracker, Event(VK_SPACE, ctrl), true), KEYHOLD_PASS, false, false, false, "Ctrl+Space press passes");
	Check_Step(KeyHold_Step(tracker, Event(VK_SPACE, alt), true), KEYHOLD_PASS, false, false, false, "Space repeat after Ctrl changes to Alt passes");
	Check_Step(KeyHold_Step(tracker, Event(VK_SPACE, alt, false), true), KEYHOLD_PASS, false, false, false, "Space release passes");
	Check_Step(KeyHold_Step(tracker, Event(VK_SPACE, alt), true), KEYHOLD_TO_GAME, true, true, false, "New Alt+Space press goes to the game");
}


void Step_Tests(void)
{
	KeyHoldTrackerType tracker;
	KeyHold_Reset(tracker);

	// A held key's auto-repeats are kept from Windows and never reach the game a second time.
	Check_Step(KeyHold_Step(tracker, Event(VK_F2, none), true), KEYHOLD_TO_GAME, true, true, false, "F2 press: to the game, posted");
	Check_Step(KeyHold_Step(tracker, Event(VK_F2, none), true), KEYHOLD_TO_GAME, true, false, false, "F2 repeat: kept, not posted");
	Check_Step(KeyHold_Step(tracker, Event(VK_F2, none), true), KEYHOLD_TO_GAME, true, false, false, "F2 repeat again: kept, not posted");
	Check_Step(KeyHold_Step(tracker, Event(VK_F2, none, false), true), KEYHOLD_TO_GAME, true, true, false, "F2 release: posted");
	Check_True(tracker.Fate[VK_F2] == KEYHOLD_FATE_UP, "F2 is up afterwards");

	// Ctrl let go during a press: the repeat of 1 is not judged again as a plain 1.
	Check_Step(KeyHold_Step(tracker, Event('1', ctrl), true), KEYHOLD_TO_GAME, true, true, false, "Ctrl+1 press: to the game");
	Check_Step(KeyHold_Step(tracker, Event('1', none), true), KEYHOLD_TO_GAME, true, false, false, "1 repeat after Ctrl let go: kept, not posted");
	Check_Step(KeyHold_Step(tracker, Event('1', none, false), true), KEYHOLD_TO_GAME, true, true, false, "1 release: kept from Windows, posted");
	Check_Step(KeyHold_Step(tracker, Event('1', none), true), KEYHOLD_PASS, false, false, false, "next plain 1 press passes as a press");
	Check_Step(KeyHold_Step(tracker, Event('1', none, false), true), KEYHOLD_PASS, false, false, false, "its release passes");

	// The gate closes during a press: the repeat and the release still follow the press.
	Check_Step(KeyHold_Step(tracker, Event('A', alt), true), KEYHOLD_TO_GAME, true, true, false, "Alt+A press while holding");
	Check_Step(KeyHold_Step(tracker, Event('A', alt), false), KEYHOLD_TO_GAME, true, false, false, "A repeat after the front is lost: kept");
	Check_Step(KeyHold_Step(tracker, Event('A', alt, false), false), KEYHOLD_TO_GAME, true, true, false, "A release after the front is lost: kept");
	Check_Step(KeyHold_Step(tracker, Event('A', alt), false), KEYHOLD_PASS, false, false, false, "next Alt+A while not holding passes");
	Check_Step(KeyHold_Step(tracker, Event('A', alt, false), true), KEYHOLD_PASS, false, false, false, "its release passes though holding again");

	// A key pressed while not holding passes through its repeats and release once holding.
	Check_Step(KeyHold_Step(tracker, Event('X', ctrl), false), KEYHOLD_PASS, false, false, false, "Ctrl+X press while not holding passes");
	Check_Step(KeyHold_Step(tracker, Event('X', ctrl), true), KEYHOLD_PASS, false, false, false, "its repeat passes once holding");
	Check_Step(KeyHold_Step(tracker, Event('X', ctrl, false), true), KEYHOLD_PASS, false, false, false, "its release passes");

	// The Windows key: one mask at the first press, none for its repeats.
	Check_Step(KeyHold_Step(tracker, Event(VK_LWIN, none), true), KEYHOLD_PASS_MASKED, false, false, true, "LWin press: masked");
	Check_Step(KeyHold_Step(tracker, Event(VK_LWIN, win), true), KEYHOLD_PASS, false, false, false, "LWin repeat: no second mask");
	Check_Step(KeyHold_Step(tracker, Event('E', win), true), KEYHOLD_SWALLOW, true, false, false, "Win+E: swallowed, not posted");
	Check_Step(KeyHold_Step(tracker, Event('E', win), true), KEYHOLD_SWALLOW, true, false, false, "E repeat: swallowed");
	Check_Step(KeyHold_Step(tracker, Event('E', none, false), true), KEYHOLD_SWALLOW, true, false, false, "E release: swallowed");
	Check_Step(KeyHold_Step(tracker, Event(VK_LWIN, none, false), true), KEYHOLD_PASS, false, false, false, "LWin release passes");

	// A release with no press seen (pressed before the hook) passes.
	Check_Step(KeyHold_Step(tracker, Event('K', ctrl, false), true), KEYHOLD_PASS, false, false, false, "release of a key never seen down passes");

	// A fresh install forgets keys kept from Windows, and passed keys that are no longer down.
	KeyHold_Reset(tracker);
	KeyHold_Step(tracker, Event(VK_F5, none), true);
	KeyHold_Step(tracker, Event('W', none), true);
	KeyHold_Step(tracker, Event('S', none), true);
	KeyHold_Forget(tracker, [](unsigned vk) {return(vk == 'W');});
	Check_True(tracker.Fate[VK_F5] == KEYHOLD_FATE_UP, "fresh install forgets a key kept from Windows");
	Check_True(tracker.Fate['W'] == KEYHOLD_FATE_PASSED, "fresh install keeps a passed key still down");
	Check_True(tracker.Fate['S'] == KEYHOLD_FATE_UP, "fresh install forgets a passed key that is up");
	Check_Step(KeyHold_Step(tracker, Event(VK_F5, none), true), KEYHOLD_TO_GAME, true, true, false, "F5 after a fresh install is a new press");
}


// The Windows-key mask reaches the game's window as a key; the keyboard handler must never queue it.
void Mask_Tests(void)
{
	Check_True(KEYHOLD_MASK_VK == 0xE8, "the mask key is vk 0xE8 (unassigned)");
	Check_True(KeyHold_Is_Mask_Message(WM_KEYDOWN, KEYHOLD_MASK_VK), "mask WM_KEYDOWN is dropped");
	Check_True(KeyHold_Is_Mask_Message(WM_KEYUP, KEYHOLD_MASK_VK), "mask WM_KEYUP is dropped");
	Check_True(KeyHold_Is_Mask_Message(WM_SYSKEYDOWN, KEYHOLD_MASK_VK), "mask WM_SYSKEYDOWN is dropped");
	Check_True(KeyHold_Is_Mask_Message(WM_SYSKEYUP, KEYHOLD_MASK_VK), "mask WM_SYSKEYUP is dropped");
	Check_True(!KeyHold_Is_Mask_Message(WM_KEYDOWN, VK_LWIN), "LWin WM_KEYDOWN is kept");
	Check_True(!KeyHold_Is_Mask_Message(WM_KEYDOWN, VK_F2), "F2 WM_KEYDOWN is kept");
	Check_True(!KeyHold_Is_Mask_Message(WM_KEYUP, 'X'), "X WM_KEYUP is kept");
	Check_True(!KeyHold_Is_Mask_Message(WM_LBUTTONDOWN, KEYHOLD_MASK_VK), "a mouse message with wParam 0xE8 is kept");
	Check_True(!KeyHold_Is_Mask_Message(WM_CHAR, KEYHOLD_MASK_VK), "WM_CHAR 0xE8 (a typed character) is kept");
}


struct LoopType {
	UINT Message;
	int Seen;
};


void Count_Loop(void * context)
{
	LoopType * loop = (LoopType *)context;
	MSG msg;
	while (GetMessage(&msg, nullptr, 0, 0) > 0) {
		if (msg.message == loop->Message) {
			loop->Seen++;
		}
	}
}


void Thread_Tests(void)
{
	// The first message posted straight after the start must arrive, every time.
	int lost = 0;
	int failed = 0;
	for (int run = 0; run < 200; run++) {
		LoopType loop = {WM_APP + 1, 0};
		DWORD id = 0;
		HANDLE const thread = KeyHold_Start_Queue_Thread(Count_Loop, &loop, &id, THREAD_PRIORITY_HIGHEST);
		if (thread == nullptr || id == 0) {
			failed++;
			continue;
		}
		if (!PostThreadMessage(id, WM_APP + 1, 0, 0)) {
			lost++;
		}
		PostThreadMessage(id, WM_QUIT, 0, 0);
		WaitForSingleObject(thread, 5000);
		CloseHandle(thread);
		if (loop.Seen != 1) {
			lost++;
		}
	}
	std::printf("thread starts: 200, failed %d, first message lost %d\n", failed, lost);
	Check_True(failed == 0, "every hook thread start succeeds");
	Check_True(lost == 0, "no first message is lost");
}

}


int main(void)
{
	Rule_Tests();
	IME_Tests();
	Step_Tests();
	Mask_Tests();
	Thread_Tests();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
