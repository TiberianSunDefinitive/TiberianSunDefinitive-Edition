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
#include "discordrpc.h"
#include "globals.h"
#include "misc.h"
#include "overlaystate.h"
#include "ownrdraw.h"
#include "dsaudio.h"
#include "spawner.h"
#include "win.h"
#include "winstub.h"

#include <cstdio>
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
bool KeepaliveDue = false;
bool ReleasedForOverlay = false;
ULONGLONG LastPoll = 0;
ULONGLONG LastScan = 0;
int Messages = 0;
bool LastClipLost = false;
bool LastOtherInFront = false;
bool LastOopActive = false;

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
		if (MouseCursor != nullptr && GameInFocus && !Debug_Map && !OwnerDraw::Has_Mouse_Capture()) {
			MouseCursor->Capture_Mouse();
		}
	}
}

}


namespace {

bool Process_Elevated(void)
{
	HANDLE token = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
		return(false);
	}
	TOKEN_ELEVATION elevation{};
	DWORD size = 0;
	bool const got = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size) != FALSE;
	CloseHandle(token);
	return(got && elevation.TokenIsElevated != 0);
}

char HostileLayerToken[64] = "";
bool HostileLayerScanned = false;
bool HostileLayerAutoCleared = false;

char const * const APPCOMPAT_LAYERS_SUBKEY = "Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";

void Compat_Layers(HKEY root, char const * exe, char * out, DWORD size)
{
	out[0] = '\0';
	if (RegGetValueA(root, APPCOMPAT_LAYERS_SUBKEY, exe, RRF_RT_REG_SZ,
		nullptr, out, &size) != ERROR_SUCCESS) {
		out[0] = '\0';
	}
}

bool Heal_Legacy_User_Compat_Layers(char const * exe, char const * user, char const * machine)
{
	if (Spawner_Background() || exe == nullptr || exe[0] == '\0' || user == nullptr || user[0] == '\0') {
		return(false);
	}
	char cleaned[512] = {};
	if (!OverlayState::Strip_Legacy_Color_Layers(user, cleaned, (int)sizeof(cleaned))) {
		return(false);
	}
	HKEY key = nullptr;
	if (RegOpenKeyExA(HKEY_CURRENT_USER, APPCOMPAT_LAYERS_SUBKEY, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
		return(false);
	}
	LONG rc = ERROR_SUCCESS;
	if (cleaned[0] == '\0') {
		rc = RegDeleteValueA(key, exe);
	} else {
		rc = RegSetValueExA(key, exe, 0, REG_SZ, reinterpret_cast<BYTE const *>(cleaned), (DWORD)(std::strlen(cleaned) + 1));
	}
	RegCloseKey(key);
	if (rc != ERROR_SUCCESS) {
		return(false);
	}
	DebugString("Overlay: cleared obsolete reduced-color Windows compatibility layer from HKCU (was \"%s\", now \"%s\"); restart Game.exe for full 32-bit color\n",
		user, cleaned);
	char remaining[64] = {};
	bool const still_hostile = OverlayState::Hostile_Layer(cleaned, remaining, (int)sizeof(remaining))
		|| OverlayState::Hostile_Layer(machine, remaining, (int)sizeof(remaining));
	return(!still_hostile);
}

bool Query_Hostile_Layers(char * exe, size_t exe_size, char * user, size_t user_size, char * machine, size_t machine_size, char * word, size_t word_size)
{
	exe[0] = '\0';
	GetModuleFileNameA(nullptr, exe, (DWORD)exe_size);
	Compat_Layers(HKEY_CURRENT_USER, exe, user, (DWORD)user_size);
	Compat_Layers(HKEY_LOCAL_MACHINE, exe, machine, (DWORD)machine_size);
	word[0] = '\0';
	return(OverlayState::Hostile_Layer(user, word, (int)word_size) || OverlayState::Hostile_Layer(machine, word, (int)word_size));
}

}


void Overlay_Log_Startup(char const * renderer, bool vsync, bool render_thread)
{
	Scan_Modules();
	DebugString("Overlay: Discord module %s\n", DiscordLoaded ? "present" : "absent");

	// What Windows applies to this executable decides whether Discord's overlay can reach it at all.
	char exe[MAX_PATH];
	char user[512];
	char machine[512];
	char word[64];
	bool const hostile = Query_Hostile_Layers(exe, sizeof(exe), user, sizeof(user), machine, sizeof(machine), word, sizeof(word));
	HostileLayerScanned = true;
	if (hostile) {
		std::snprintf(HostileLayerToken, sizeof(HostileLayerToken), "%s", word);
	} else {
		HostileLayerToken[0] = '\0';
	}
	HostileLayerAutoCleared = Heal_Legacy_User_Compat_Layers(exe, user, machine);
	bool const elevated = Process_Elevated();
	DebugString("Overlay: process elevated %s, compatibility layers user \"%s\", machine \"%s\"\n", elevated ? "yes" : "no", user, machine);
	if (hostile) {
		if (HostileLayerAutoCleared) {
			DebugString("Overlay: obsolete compatibility layer %s was cleared from HKCU and will be gone after restarting Game.exe\n", word);
		} else {
			DebugString("Overlay: compatibility layer %s is set on this executable and works against Discord's overlay; clear it under Properties, Compatibility\n", word);
		}
	}
	if (elevated) {
		DebugString("Overlay: the game runs as administrator; Discord's overlay reaches it only when Discord runs as administrator too\n");
	}

	DebugString("Overlay: renderer %s, %s, vsync %s, render thread %s, flip-model swap chain, back buffer 8-bit BGRA or HDR10 (see the HDR: lines)\n",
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

	bool const main_fg = MainWindow != nullptr && GetForegroundWindow() == MainWindow;
	if (!DiscordLoaded && OverlayState::Keepalive_Present_Due(Spawner_Background(), DiscordLoaded, Discord_Settings().Status, main_fg, true)) {
		KeepaliveDue = true;
	}

	int const messages = Messages;
	Messages = 0;

	Signals signals;
	signals.ModulePresent = DiscordLoaded;
	signals.OopOverlayActive = Overlay_Foreground_Is_Discord();
	if (Suspend_Kept_Audio(GameInFocus, Audio_Kept_Unfocused(), signals.OopOverlayActive)) {
		Focus_Overlay_Left();
	}
	if (!signals.ModulePresent && !signals.OopOverlayActive && !Hand.Is_Active()) {
		LastClipLost = false;
		LastOtherInFront = false;
		LastOopActive = false;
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

	if (signals.ClipLost != LastClipLost || signals.ForegroundOther != LastOtherInFront || signals.OopOverlayActive != LastOopActive) {
		DebugString("Overlay: signals changed (mouse confinement cleared: %s, other window in front: %s, oop discord: %s)\n",
			signals.ClipLost ? "yes" : "no", signals.ForegroundOther ? "yes" : "no",
			signals.OopOverlayActive ? "yes" : "no");
	}
	LastClipLost = signals.ClipLost;
	LastOtherInFront = signals.ForegroundOther;
	LastOopActive = signals.OopOverlayActive;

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
	if (Overlay_Foreground_Is_Discord()) {
		if (Hand.Is_Active()) {
			DebugString("Overlay: Discord out-of-process overlay took focus\n");
		}
		ReleasedForOverlay = false;
		LastClipLost = false;
		LastOtherInFront = false;
		LastOopActive = true;
		return(held);
	}
	if (Hand.Is_Active()) {
		DebugString("Overlay: focus lost while the overlay was open, leaving the mouse to the focus handler\n");
	}
	Hand.Reset();
	ReleasedForOverlay = false;
	LastClipLost = false;
	LastOtherInFront = false;
	LastOopActive = false;
	return(held);
}


void Overlay_Focus_Restored(void)
{
	if (!Overlay_Foreground_Is_Discord()) {
		if (Hand.Is_Active() && !Other_Window_In_Front()) {
			Hand.Reset();
		}
		ReleasedForOverlay = false;
		LastOopActive = false;
	}
}


void Overlay_Note_Deferred_Capture(void)
{
	if (Hand.Is_Active() || Overlay_Foreground_Is_Discord()) {
		ReleasedForOverlay = true;
	}
}


bool Overlay_Needs_Present(void)
{
	if (Spawner_Background()) {
		KeepaliveDue = false;
		return(false);
	}
	if (DiscordLoaded) {
		KeepaliveDue = false;
		return(true);
	}
	bool const due = KeepaliveDue;
	KeepaliveDue = false;
	return(due);
}


char const * Overlay_Hostile_Compat_Layer(void)
{
	if (Spawner_Background()) {
		return(nullptr);
	}
	if (!HostileLayerScanned) {
		char exe[MAX_PATH];
		char user[512];
		char machine[512];
		char word[64];
		bool const hostile = Query_Hostile_Layers(exe, sizeof(exe), user, sizeof(user), machine, sizeof(machine), word, sizeof(word));
		HostileLayerScanned = true;
		if (hostile) {
			std::snprintf(HostileLayerToken, sizeof(HostileLayerToken), "%s", word);
		} else {
			HostileLayerToken[0] = '\0';
		}
		HostileLayerAutoCleared = Heal_Legacy_User_Compat_Layers(exe, user, machine);
	}
	return(HostileLayerToken[0] != '\0' ? HostileLayerToken : nullptr);
}


bool Overlay_Hostile_Compat_Cleared(void)
{
	return(HostileLayerAutoCleared);
}


bool Overlay_Foreground_Is_Discord(void)
{
	if (Spawner_Background() || MainWindow == nullptr) {
		return(false);
	}
	HWND const fg = GetForegroundWindow();
	if (fg == nullptr || fg == MainWindow || !IsWindowVisible(fg)) {
		return(false);
	}
	// If focus sits on an owned child control inside Discord's OOP overlay, check its root ancestors too.
	HWND check = fg;
	bool topmost = (GetWindowLongPtrW(check, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
	if (!topmost) {
		HWND const root = GetAncestor(fg, GA_ROOT);
		if (root != nullptr && IsWindowVisible(root) && (GetWindowLongPtrW(root, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0) {
			check = root;
			topmost = true;
		} else {
			HWND const owner = GetAncestor(fg, GA_ROOTOWNER);
			if (owner != nullptr && IsWindowVisible(owner) && (GetWindowLongPtrW(owner, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0) {
				check = owner;
				topmost = true;
			}
		}
	}
	if (!topmost) {
		return(false);
	}
	RECT fg_rect{};
	RECT game_rect{};
	RECT overlap{};
	if (!GetWindowRect(check, &fg_rect) || !GetWindowRect(MainWindow, &game_rect)) {
		return(false);
	}
	bool const overlaps = IntersectRect(&overlap, &fg_rect, &game_rect) != FALSE;
	if (!overlaps) {
		return(false);
	}
	DWORD pid = 0;
	GetWindowThreadProcessId(fg, &pid);
	if (pid == 0 || pid == GetCurrentProcessId()) {
		return(false);
	}
	HANDLE const proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (proc == nullptr) {
		return(false);
	}
	char path[MAX_PATH] = {};
	DWORD len = DWORD(sizeof(path));
	BOOL const got = QueryFullProcessImageNameA(proc, 0, path, &len);
	CloseHandle(proc);
	if (!got) {
		return(false);
	}
	char const * base = path;
	for (char const * p = path; *p != '\0'; ++p) {
		if (*p == '\\' || *p == '/') {
			base = p + 1;
		}
	}
	return(Classify_Oop_Window(base, topmost, overlaps));
}
