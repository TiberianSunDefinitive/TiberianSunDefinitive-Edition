/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "keyhold.h"

#include "_command.h"
#include "_keyboar.h"
#include "ccfile.h"
#include "command.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "ini.h"
#include "keyboard.h"
#include "keyholdrule.h"
#include "keyholdthread.h"
#include "liveplay.h"
#include "misc.h"
#include "options.h"
#include "overlayhost.h"
#include "ownrdraw.h"
#include "session.h"
#include "shellscreen.h"
#include "spawner.h"
#include "win.h"

#include <atomic>
#include <cstdio>
#include <cstring>


namespace {

ULONG_PTR const MASK_INFO = 0x4B484C44;		// dwExtraInfo of the mask key this program sends.
UINT const VK_MASK = KEYHOLD_MASK_VK;		// Unassigned; the keyboard handler drops it before the game's queue.
UINT const TM_INSTALL = WM_APP + 1;
UINT const TM_REMOVE = WM_APP + 2;
UINT const TM_MASK = WM_APP + 3;
UINT const REINSTALL_MS = 5000;				// Windows drops a hook that once answers late, without telling.
ULONGLONG const STALL_MS = 1000;

std::atomic<bool> _Dead{false};
std::atomic<bool> _Wanted{false};
std::atomic<bool> _Overlay{false};
std::atomic<bool> _Typing{false};
std::atomic<HWND> _Window{nullptr};
std::atomic<ULONGLONG> _Pumped{0};
std::atomic<std::uint32_t> _Polls[256 / 32];
std::atomic<DWORD> _ThreadId{0};
std::atomic<int> _Installs{0};
std::atomic<int> _Reinstalls{0};
std::atomic<int> _InstallFailures{0};

// Main thread only.
HANDLE _Thread = nullptr;
bool _ThreadFailed = false;
bool _Installed = false;
bool _WasHolding = false;

// Hook thread only.
KeyHoldTrackerType _Tracker;

// Bench probe (main thread only).
int _TableFrame = 0;
int _ProbeFrame = 0;
bool _TableDone = false;
bool _ProbeDone = false;
unsigned _Pending[32];
int _PendingCount = 0;
unsigned _LetThrough = 0;


bool Async_Down(int vk)
{
	return((GetAsyncKeyState(vk) & 0x8000) != 0);
}


bool Still_Down(unsigned vk)
{
	return(vk != 0 && Async_Down((int)vk));
}


bool Game_Polls(unsigned vk)
{
	vk &= 0xFF;
	return((_Polls[vk / 32].load() & (1u << (vk % 32))) != 0);
}


// The gate is checked on every key, so a late removal never holds a key from another program.
bool Holding_Now(void)
{
	if (_Dead.load() || !_Wanted.load() || _Overlay.load()) {
		return(false);
	}
	HWND const window = _Window.load();
	if (window == nullptr || GetForegroundWindow() != window || IsIconic(window)) {
		return(false);
	}
	return(GetTickCount64() - _Pumped.load() < STALL_MS);
}


unsigned Game_Code(KeyHoldEventType const & event)
{
	unsigned key = event.Vk & 0xFF;
	if (event.Shift) key |= WWKEY_SHIFT_BIT;
	if (event.Ctrl) key |= WWKEY_CTRL_BIT;
	if (event.Alt) key |= WWKEY_ALT_BIT;
	if (!event.Down) key |= WWKEY_RLS_BIT;
	return(key);
}


LRESULT CALLBACK Hook_Proc(int code, WPARAM wparam, LPARAM lparam)
{
	if (code == HC_ACTION) {
		KBDLLHOOKSTRUCT const * key = (KBDLLHOOKSTRUCT const *)lparam;
		KeyHoldEventType event = {};
		event.Vk = key->vkCode & 0xFF;
		event.Down = (wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN);
		event.Injected = (key->flags & LLKHF_INJECTED) != 0 || key->dwExtraInfo == MASK_INFO;
		event.Ctrl = Async_Down(VK_CONTROL);
		event.Shift = Async_Down(VK_SHIFT);
		event.Alt = Async_Down(VK_MENU);
		event.Win = Async_Down(VK_LWIN) || Async_Down(VK_RWIN);
		event.GamePolls = Game_Polls(event.Vk);
		event.Typing = _Typing.load();
		KeyHoldStepType const step = KeyHold_Step(_Tracker, event, Holding_Now());
		if (step.Post) {
			HWND const window = _Window.load();
			if (window != nullptr) {
				PostMessage(window, WM_KEYHOLD_KEY, (WPARAM)Game_Code(event), 0);
			}
		}
		if (step.Mask) {
			PostThreadMessage(GetCurrentThreadId(), TM_MASK, 0, 0);
		}
		if (step.Block) {
			return(1);
		}
	}
	return(CallNextHookEx(nullptr, code, wparam, lparam));
}


void Send_Mask(void)
{
	INPUT input[2] = {};
	for (int index = 0; index < 2; index++) {
		input[index].type = INPUT_KEYBOARD;
		input[index].ki.wVk = (WORD)VK_MASK;
		input[index].ki.dwExtraInfo = MASK_INFO;
	}
	input[1].ki.dwFlags = KEYEVENTF_KEYUP;
	SendInput(2, input, sizeof(INPUT));
}


// A fresh install at each gain of the front puts this hook ahead of those installed meanwhile; the
// timer installs it again while holding, in case Windows dropped it.
void Hook_Loop(void *)
{
	HHOOK hook = nullptr;
	UINT_PTR timer = 0;
	KeyHold_Reset(_Tracker);
	MSG msg;
	while (GetMessage(&msg, nullptr, 0, 0) > 0) {
		bool const fresh = msg.message == TM_INSTALL;
		// The timer exists only between TM_INSTALL and TM_REMOVE, so it also retries an install that failed.
		if (fresh || (msg.message == WM_TIMER && msg.hwnd == nullptr)) {
			if (fresh) {
				KeyHold_Forget(_Tracker, Still_Down);
			}
			HHOOK const newer = SetWindowsHookEx(WH_KEYBOARD_LL, Hook_Proc, GetModuleHandle(nullptr), 0);
			if (newer != nullptr) {
				if (hook != nullptr) {
					UnhookWindowsHookEx(hook);
				}
				hook = newer;
				(fresh ? _Installs : _Reinstalls).fetch_add(1);
			} else {
				_InstallFailures.fetch_add(1);
			}
			if (timer == 0) {
				timer = SetTimer(nullptr, 0, REINSTALL_MS, nullptr);
			}
		} else if (msg.message == TM_REMOVE) {
			if (hook != nullptr) {
				UnhookWindowsHookEx(hook);
				hook = nullptr;
			}
			if (timer != 0) {
				KillTimer(nullptr, timer);
				timer = 0;
			}
		} else if (msg.message == TM_MASK) {
			Send_Mask();
		}
	}
	if (hook != nullptr) {
		UnhookWindowsHookEx(hook);
	}
	if (timer != 0) {
		KillTimer(nullptr, timer);
	}
}


// Never in a bench, background, frame-checksum or shell picture run, under a debugger or in the map editor.
bool Allowed_Here(void)
{
	return(Options.HoldKeyboard && !Spawner_Background() && Spawner_Benchmark_Frames() <= 0 && !Spawner_Frame_Checksum()
		&& Shell_Shot_Folder() == nullptr && !IsDebuggerPresent() && !Debug_Map);
}


void Publish_Polls(void)
{
	std::uint32_t words[256 / 32] = {};
	KeyNumType const keys[] = {Options.KeyForceMove1, Options.KeyForceMove2, Options.KeyForceAttack1, Options.KeyForceAttack2,
		Options.KeySelect1, Options.KeySelect2, Options.KeyQueueMove1, Options.KeyQueueMove2};
	for (KeyNumType const key : keys) {
		unsigned const vk = (unsigned)key & 0xFF;
		if (vk != 0) {
			words[vk / 32] |= 1u << (vk % 32);
		}
	}
	for (int word = 0; word < 256 / 32; word++) {
		_Polls[word].store(words[word]);
	}
}


bool Game_Binds(unsigned code)
{
	return(HotkeyCommands.Is_Present((int)code) && HotkeyCommands[(int)code] != nullptr);
}


char const * Command_Name(unsigned code)
{
	if (!HotkeyCommands.Is_Present((int)code)) {
		return("no command");
	}
	CommandClass const * command = HotkeyCommands[(int)code];
	return(command != nullptr ? command->Get_Unique_Name() : "no command");
}


void Log_Table(void)
{
	static int const mods[] = {0, WWKEY_SHIFT_BIT, WWKEY_CTRL_BIT, WWKEY_ALT_BIT, WWKEY_CTRL_BIT | WWKEY_SHIFT_BIT,
		WWKEY_ALT_BIT | WWKEY_SHIFT_BIT, WWKEY_CTRL_BIT | WWKEY_ALT_BIT, WWKEY_CTRL_BIT | WWKEY_ALT_BIT | WWKEY_SHIFT_BIT};
	CCFileClass file("KEYBOARD.INI");
	DebugString("[KEYTABLE] keyboard file %s, %d bindings\n", file.Is_Available() ? "present" : "absent", HotkeyCommands.Count());
	for (int fkey = 0; fkey < 12; fkey++) {
		for (int mod : mods) {
			int const key = (VK_F1 + fkey) | mod;
			char name[64] = {};
			Build_Hotkey_String((KeyNumType)key, name);
			if (HotkeyCommands.Is_Present(key)) {
				CommandClass const * command = HotkeyCommands[key];
				DebugString("[KEYTABLE] %-18s %5d %s (%s)\n", name, key, command != nullptr ? command->Get_Unique_Name() : "?",
					command != nullptr ? command->Get_Display_Name() : "?");
			} else {
				DebugString("[KEYTABLE] %-18s %5d -\n", name, key);
			}
		}
	}
}


struct ProbeEventType {
	unsigned Vk;
	bool Down;
	bool Ctrl;
	bool Shift;
	bool Alt;
	bool Win;
	bool Typing;
	bool Holding;
};


void Run_Probe(void)
{
	// Each combination is pressed and released; the sequences after them check auto-repeats, a
	// modifier let go during a press, the gate closing during a press, and typing.
	static ProbeEventType const events[] = {
		{VK_LWIN, true, false, false, false, false, false, true},
		{VK_LWIN, true, false, false, false, false, false, true},
		{VK_LWIN, false, false, false, false, false, false, true},
		{'E', true, false, false, false, true, false, true}, {'E', false, false, false, false, true, false, true},
		{'D', true, false, false, false, true, false, true}, {'D', false, false, false, false, true, false, true},
		{'G', true, false, false, false, true, false, true}, {'G', false, false, false, false, true, false, true},
		{'S', true, false, true, false, true, false, true}, {'S', false, false, true, false, true, false, true},
		{'L', true, false, false, false, true, false, true}, {'L', false, false, false, false, true, false, true},
		{VK_TAB, true, false, false, false, true, false, true}, {VK_TAB, false, false, false, false, true, false, true},
		{'B', true, true, true, false, true, false, true}, {'B', false, true, true, false, true, false, true},
		{VK_SPACE, true, false, false, false, true, false, true}, {VK_SPACE, false, false, false, false, true, false, true},
		{VK_RETURN, true, true, false, false, true, false, true}, {VK_RETURN, false, true, false, false, true, false, true},
		{VK_OEM_PLUS, true, false, false, false, true, false, true}, {VK_OEM_PLUS, false, false, false, false, true, false, true},
		{'U', true, false, false, false, true, false, true}, {'U', false, false, false, false, true, false, true},
		{'B', true, false, false, true, true, false, true}, {'B', false, false, false, true, true, false, true},
		{VK_ESCAPE, true, false, false, true, false, false, true}, {VK_ESCAPE, false, false, false, true, false, false, true},
		{VK_ESCAPE, true, true, false, false, false, false, true}, {VK_ESCAPE, false, true, false, false, false, false, true},
		{VK_ESCAPE, true, true, true, false, false, false, true}, {VK_ESCAPE, false, true, true, false, false, false, true},
		{VK_TAB, true, false, false, true, false, false, true}, {VK_TAB, false, false, false, true, false, false, true},
		{VK_TAB, true, false, true, true, false, false, true}, {VK_TAB, false, false, true, true, false, false, true},
		{VK_DELETE, true, true, false, true, false, false, true}, {VK_DELETE, false, true, false, true, false, false, true},
		{VK_F4, true, false, false, true, false, false, true}, {VK_F4, false, false, false, true, false, false, true},
		{VK_SPACE, true, false, false, true, false, false, true}, {VK_SPACE, false, false, false, true, false, false, true},
		{VK_F10, true, false, false, false, false, false, true}, {VK_F10, false, false, false, false, false, false, true},
		{VK_F3, true, false, false, false, false, false, true}, {VK_F3, false, false, false, false, false, false, true},
		{VK_F4, true, false, false, false, false, false, true}, {VK_F4, false, false, false, false, false, false, true},
		{VK_F5, true, false, false, false, false, false, true}, {VK_F5, false, false, false, false, false, false, true},
		{VK_F9, true, true, false, false, false, false, true}, {VK_F9, false, true, false, false, false, false, true},
		{'Z', true, false, false, true, false, false, true}, {'Z', false, false, false, true, false, false, true},
		{'A', true, false, false, true, false, false, true}, {'A', false, false, false, true, false, false, true},
		{'Q', true, false, false, false, false, false, true}, {'Q', false, false, false, false, false, false, true},
		{'Q', true, false, false, true, false, false, true}, {'Q', false, false, false, true, false, false, true},
		{'A', true, false, true, false, false, false, true}, {'A', false, false, true, false, false, false, true},
		{VK_SNAPSHOT, true, false, false, false, false, false, true}, {VK_SNAPSHOT, false, false, false, false, false, false, true},
		{VK_VOLUME_UP, true, false, false, false, false, false, true}, {VK_VOLUME_UP, false, false, false, false, false, false, true},
		{VK_LSHIFT, true, false, false, false, false, false, true}, {VK_LSHIFT, false, false, false, false, false, false, true},
		// F2 held through three auto-repeats: one quick save.
		{VK_F2, true, false, false, false, false, false, true},
		{VK_F2, true, false, false, false, false, false, true},
		{VK_F2, true, false, false, false, false, false, true},
		{VK_F2, true, false, false, false, false, false, true},
		{VK_F2, false, false, false, false, false, false, true},
		// Ctrl+1, Ctrl let go, 1 repeats: one Create team 1 and no Select team 1.
		{'1', true, true, false, false, false, false, true},
		{'1', true, false, false, false, false, false, true},
		{'1', true, false, false, false, false, false, true},
		{'1', false, false, false, false, false, false, true},
		// Alt+A pressed, the game loses the front, A repeats and is let go: the press's fate holds.
		{'A', true, false, false, true, false, false, true},
		{'A', true, false, false, true, false, false, false},
		{'A', false, false, false, true, false, false, false},
		// Pressed while not holding: passes, and so do its repeat and release once holding again.
		{'X', true, true, false, false, false, false, false},
		{'X', true, true, false, false, false, false, true},
		{'X', false, true, false, false, false, false, true},
		// Typing in a text field: AltGr (Ctrl+Alt) and Ctrl+V reach the field as they always do.
		{'Q', true, true, false, true, false, true, true}, {'Q', false, true, false, true, false, true, true},
		{'V', true, true, false, false, false, true, true}, {'V', false, true, false, false, false, true, true},
	};
	Publish_Polls();
	KeyHoldTrackerType tracker;
	KeyHold_Reset(tracker);
	HWND const window = MainWindow;
	int delivered = 0;

	// The mask key, offered to the keyboard handler as Windows delivers it, must leave the game's queue
	// empty; a release of X offered the same way is queued, so the handler does take keys here.
	if (Keyboard != nullptr && window != nullptr) {
		for (int guard = 0; guard < 64 && Keyboard->Check(); guard++) {
			Keyboard->Get();
		}
		Keyboard->Message_Handler(window, WM_KEYDOWN, VK_MASK, 1);
		Keyboard->Message_Handler(window, WM_KEYUP, VK_MASK, (LONG)0xC0000001);
		Keyboard->Message_Handler(window, WM_SYSKEYDOWN, VK_MASK, 1);
		Keyboard->Message_Handler(window, WM_SYSKEYUP, VK_MASK, (LONG)0xC0000001);
		unsigned const after_mask = Keyboard->Check();
		Keyboard->Message_Handler(window, WM_KEYUP, 'X', (LONG)0xC0000001);
		unsigned const control = Keyboard->Check();
		for (int guard = 0; guard < 64 && Keyboard->Check(); guard++) {
			Keyboard->Get();
		}
		DebugString("[KEYHOLD] probe mask key 0x%02X: queue after its down/up/sysdown/sysup=%u (%s); control X release queued as %u (%s)\n",
			VK_MASK, after_mask, after_mask == 0 ? "not queued" : "QUEUED", control, control == ('X' | WWKEY_RLS_BIT) ? "queued" : "unexpected");
	}
	for (ProbeEventType const & probe : events) {
		KeyHoldEventType event = {};
		event.Vk = probe.Vk;
		event.Down = probe.Down;
		event.Repeat = probe.Down && tracker.Fate[probe.Vk & 0xFF] != KEYHOLD_FATE_UP;
		event.Ctrl = probe.Ctrl;
		event.Shift = probe.Shift;
		event.Alt = probe.Alt;
		event.Win = probe.Win;
		event.GamePolls = Game_Polls(probe.Vk);
		event.Typing = probe.Typing;
		KeyHoldStepType const step = KeyHold_Step(tracker, event, probe.Holding);
		unsigned const code = Game_Code(event);
		char const * command = event.Down ? Command_Name(code) : "-";
		// An Esc that reaches the game opens the options menu and a quick load replaces the match;
		// either would end the bench run, so those two are judged but not posted.
		bool const post = step.Post && window != nullptr && (probe.Vk & 0xFF) != VK_ESCAPE
			&& std::strcmp(Command_Name(code & ~WWKEY_RLS_BIT), "QuickLoad") != 0;
		char text[64];
		KeyHold_Describe(event, text, sizeof(text));
		DebugString("[KEYHOLD] probe %-26s holding=%d binds=%d polls=%d -> %-11s block=%d post=%d mask=%d %s%s\n", text,
			probe.Holding ? 1 : 0, Game_Binds(code & ~WWKEY_RLS_BIT) ? 1 : 0, event.GamePolls ? 1 : 0, KeyHold_Verdict_Name(step.Verdict),
			step.Block ? 1 : 0, step.Post ? 1 : 0, step.Mask ? 1 : 0, command, step.Post && !post ? " (not posted in the probe)" : "");
		if (post) {
			PostMessage(window, WM_KEYHOLD_KEY, (WPARAM)code, 0);
			delivered++;
		}
	}
	DebugString("[KEYHOLD] probe posted %d key events\n", delivered);
}

}


void KeyHold_Pump(void)
{
	ULONGLONG const now = GetTickCount64();
	_Pumped.store(now);
	_Window.store(MainWindow);
	_Overlay.store(Overlay_Is_Active());

	bool const want = Allowed_Here() && GameInFocus && MainWindow != nullptr && !IsIconic(MainWindow);
	_Wanted.store(want);
	if (want) {
		_Typing.store(Session.Messages.Is_Edit() || Shell_Text_Active() || LivePlay::Search_Focused());
		static ULONGLONG _published = 0;
		if (now - _published > 250) {
			_published = now;
			Publish_Polls();
		}
	}

	if (want && !_Installed && !_Dead.load()) {
		if (_Thread == nullptr && !_ThreadFailed) {
			DWORD id = 0;
			_Thread = KeyHold_Start_Queue_Thread(Hook_Loop, nullptr, &id, THREAD_PRIORITY_HIGHEST);
			_ThreadFailed = _Thread == nullptr;
			_ThreadId.store(id);
			if (_ThreadFailed) {
				DebugString("[KEYHOLD] the hook thread did not start; the keyboard is not held\n");
			}
		}
		if (_Thread != nullptr && PostThreadMessage(_ThreadId.load(), TM_INSTALL, 0, 0)) {
			_Installed = true;
		}
	} else if (!want && _Installed) {
		if (PostThreadMessage(_ThreadId.load(), TM_REMOVE, 0, 0)) {
			_Installed = false;
		}
	}

	if (_Installed != _WasHolding) {
		_WasHolding = _Installed;
		DebugString("[KEYHOLD] %s (installs=%d reinstalls=%d failures=%d)\n", _Installed ? "holding the keyboard" : "keyboard released",
			_Installs.load(), _Reinstalls.load(), _InstallFailures.load());
	}
}


bool KeyHold_Holds_Menu(void)
{
	return(!_Dead.load() && Allowed_Here());
}


void KeyHold_Deliver(unsigned key)
{
	if (Keyboard == nullptr) {
		return;
	}
	bool const press = (key & WWKEY_RLS_BIT) == 0;
	// As on the window message path: presses meant for an open overlay are not the game's.
	if (press && Overlay_Is_Active()) {
		return;
	}
	if (_ProbeFrame > 0) {
		DebugString("[KEYHOLD] delivered %u -> %s\n", key, press ? Command_Name(key) : "release");
		if (press && _PendingCount < (int)ARRAY_SIZE(_Pending)) {
			_Pending[_PendingCount++] = key;
		}
	}
	Keyboard->Put((unsigned short)key);
}


void KeyHold_Emergency_Off(void)
{
	_Dead.store(true);
	_Wanted.store(false);
	DWORD const id = _ThreadId.load();
	if (id != 0) {
		PostThreadMessage(id, WM_QUIT, 0, 0);
	}
}


void KeyHold_Configure(INIClass const & ini)
{
	_TableFrame = ini.Get_Bool("Benchmark", "KeyTable", false) ? 5 : 0;
	_ProbeFrame = ini.Get_Int("Benchmark", "KeyHoldProbe", 0);
	_TableDone = false;
	_ProbeDone = false;
	_PendingCount = 0;
}


void KeyHold_Tick(void)
{
	if (_TableFrame > 0 && !_TableDone && (int)Frame >= _TableFrame) {
		_TableDone = true;
		Log_Table();
	}
	if (_ProbeFrame > 0 && !_ProbeDone && (int)Frame >= _ProbeFrame) {
		_ProbeDone = true;
		DebugString("[KEYHOLD] probe frame=%d installs=%d failures=%d allowed_here=%d\n", (int)Frame, _Installs.load(),
			_InstallFailures.load(), Allowed_Here() ? 1 : 0);
		Run_Probe();
	}
}


bool KeyHold_Probe_Lets_Through(unsigned key)
{
	for (int index = 0; index < _PendingCount; index++) {
		if (_Pending[index] == key) {
			_Pending[index] = _Pending[--_PendingCount];
			_LetThrough = key;
			return(true);
		}
	}
	return(false);
}


void KeyHold_Note_Command(unsigned key, CommandClass const * command)
{
	if (_LetThrough != 0 && key == _LetThrough) {
		DebugString("[KEYHOLD] execute %u -> %s\n", key, command != nullptr ? command->Get_Unique_Name() : "?");
		_LetThrough = 0;
	}
}
