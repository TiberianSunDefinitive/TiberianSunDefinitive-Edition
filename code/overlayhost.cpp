/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "overlayhost.h"

#include "_xmouse.h"
#include "dbgprint.h"
#include "globals.h"
#include "misc.h"
#include "overlaystate.h"
#include "spawner.h"
#include "win.h"

#include <cstdlib>

namespace {

using namespace OverlayState;

int const POLL_MS = 250;
int const MODULE_SCAN_MS = 2000;

struct ModuleName
{
	char const * Name;
	ModuleKind Kind;
};

ModuleName const Modules[] = {
	{"DiscordHook64.dll", MODULE_DISCORD},
	{"DiscordHook.dll", MODULE_DISCORD},
};

Tracker Hand;
bool DiscordLoaded = false;
bool ReleasedForOverlay = false;
ULONGLONG LastPoll = 0;
ULONGLONG LastScan = 0;
int Messages = 0;
bool LastClipLost = false;
bool LastOtherInFront = false;

bool Loaded(ModuleKind kind)
{
	// A background test run takes no part in an overlay hand-off.
	if (Spawner_Background()) {
		return(false);
	}
	for (ModuleName const & module : Modules) {
		if (module.Kind == kind && GetModuleHandleA(module.Name) != nullptr) {
			return(true);
		}
	}
	return(false);
}

void Scan_Modules(void)
{
	bool const discord = Loaded(MODULE_DISCORD);
	if (discord != DiscordLoaded) {
		DiscordLoaded = discord;
		DebugString("Overlay: Discord overlay module %s\n", discord ? "loaded" : "unloaded");
	}
}

bool Same_Rect(RECT const & a, RECT const & b)
{
	return(a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom);
}

// A confinement to the whole virtual desktop looks the same as none, so on a single monitor
// where the game covers the desktop this can never report a loss.
bool Clip_Is_Lost(bool wanted)
{
	if (!wanted || WindowedMode || MainWindow == nullptr) {
		return(false);
	}
	RECT expected;
	GetClientRect(MainWindow, &expected);
	ClientToScreen(MainWindow, (LPPOINT)&expected.left);
	ClientToScreen(MainWindow, (LPPOINT)&expected.right);

	RECT desktop;
	desktop.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
	desktop.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
	desktop.right = desktop.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
	desktop.bottom = desktop.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
	if (Same_Rect(expected, desktop)) {
		return(false);
	}
	RECT clip;
	if (!GetClipCursor(&clip)) {
		return(false);
	}
	return(Same_Rect(clip, desktop));
}

bool Other_Window_In_Front(void)
{
	HWND foreground = GetForegroundWindow();
	if (foreground == nullptr || MainWindow == nullptr) {
		return(false);
	}
	return(GetAncestor(foreground, GA_ROOTOWNER) != GetAncestor(MainWindow, GA_ROOTOWNER));
}

void Release_Mouse_For_Overlay(void)
{
	if (MouseCursor != nullptr && MouseCursor->Is_Captured()) {
		ReleasedForOverlay = true;
		MouseCursor->Release_Mouse();
	}
}

void Take_Mouse_Back(void)
{
	if (ReleasedForOverlay) {
		ReleasedForOverlay = false;
		if (MouseCursor != nullptr && GameInFocus && !Debug_Map) {
			MouseCursor->Capture_Mouse();
		}
	}
}

}


void Overlay_Log_Startup(char const * renderer, bool vsync, bool render_thread)
{
	Scan_Modules();
	DebugString("Overlay: Discord module %s\n", DiscordLoaded ? "present" : "absent");

	DebugString("Overlay: renderer %s, %s, vsync %s, render thread %s, flip-model swap chain, 8-bit BGRA back buffer (no HDR output)\n",
		renderer != nullptr ? renderer : "unknown", WindowedMode ? "windowed" : "borderless fullscreen", vsync ? "on" : "off",
		render_thread ? "on" : "off");
}


void Overlay_Note_Message(UINT message)
{
	if ((message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) || message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
		Messages++;
	}
}


void Overlay_Poll(void)
{
	ULONGLONG const now = GetTickCount64();
	if (now - LastScan >= MODULE_SCAN_MS) {
		LastScan = now;
		Scan_Modules();
	}
	if (now - LastPoll < POLL_MS) {
		return;
	}
	LastPoll = now;

	int const messages = Messages;
	Messages = 0;

	Signals signals;
	signals.ModulePresent = DiscordLoaded;
	if (!signals.ModulePresent) {
		return;
	}
	signals.AppActive = GameInFocus && MainWindow != nullptr;
	signals.ConfineWanted = !WindowedMode && (ReleasedForOverlay || (MouseCursor != nullptr && MouseCursor->Is_Captured()));
	signals.ClipLost = Clip_Is_Lost(signals.ConfineWanted && !ReleasedForOverlay);
	signals.ForegroundOther = signals.AppActive && Other_Window_In_Front();
	signals.InputMessages = messages;

	// With the mouse released the game cannot see its own confinement, so the reading that opened the
	// hand-off stands until the window or the input says otherwise.
	if (Hand.Is_Active() && ReleasedForOverlay) {
		signals.ClipLost = LastClipLost;
	}

	if (signals.ClipLost != LastClipLost || signals.ForegroundOther != LastOtherInFront) {
		DebugString("Overlay: signals changed (mouse confinement cleared: %s, other window in front: %s)\n",
			signals.ClipLost ? "yes" : "no", signals.ForegroundOther ? "yes" : "no");
	}
	LastClipLost = signals.ClipLost;
	LastOtherInFront = signals.ForegroundOther;

	Event const event = Hand.Update(signals);
	if (event == EVENT_OPENED) {
		DebugString("Overlay: overlay appears open, releasing the mouse and holding game input\n");
		Release_Mouse_For_Overlay();
	} else if (event == EVENT_CLOSED) {
		DebugString("Overlay: overlay appears closed, taking the mouse and input back\n");
		Take_Mouse_Back();
	}
}


bool Overlay_Is_Active(void)
{
	return(Hand.Is_Active());
}


bool Overlay_Wants_Pause(void)
{
	return(Hand.Is_Active());
}


bool Overlay_Focus_Lost(void)
{
	bool const held = ReleasedForOverlay;
	if (Hand.Is_Active()) {
		DebugString("Overlay: focus lost while the overlay was open, leaving the mouse to the focus handler\n");
	}
	Hand.Reset();
	ReleasedForOverlay = false;
	LastClipLost = false;
	LastOtherInFront = false;
	return(held);
}
