/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Overlay module names and the hand-off between the game and an overlay (overlaystate.h).

#include "overlaystate.h"

#include <cstdio>
#include <cstring>

using namespace OverlayState;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static Signals Quiet(void)
{
	Signals s;
	s.ModulePresent = true;
	s.AppActive = true;
	s.ConfineWanted = true;
	return(s);
}

static Signals Opened_Signals(void)
{
	Signals s = Quiet();
	s.ClipLost = true;
	return(s);
}

static void Open(Tracker & t)
{
	t.Update(Opened_Signals());
	t.Update(Opened_Signals());
}

int main()
{
	Check(Classify_Module("discordhook64.DLL") == MODULE_DISCORD, "module names ignore case");
	Check(Classify_Module("DiscordHook64.dll") == MODULE_DISCORD && Classify_Module("DiscordHook.dll") == MODULE_DISCORD, "Discord overlay module");
	Check(Classify_Module("OtherOverlay64.dll") == MODULE_NONE, "only the Discord overlay module counts");
	Check(Classify_Module("discord_game_sdk.dll") == MODULE_NONE, "other Discord libraries are not an overlay");
	Check(Classify_Module("DiscordHook64.dll.bak") == MODULE_NONE, "a longer name does not match");
	Check(Classify_Module(nullptr) == MODULE_NONE, "no name is no overlay");

	{
		Tracker t;
		Check(t.Update(Quiet()) == EVENT_NONE && !t.Is_Active(), "quiet signals leave the game in charge");
		Check(t.Update(Opened_Signals()) == EVENT_NONE && !t.Is_Active(), "one odd reading does nothing");
		Check(t.Update(Quiet()) == EVENT_NONE, "the odd reading is forgotten");
		Check(t.Update(Opened_Signals()) == EVENT_NONE && t.Update(Opened_Signals()) == EVENT_OPENED && t.Is_Active(), "two readings in a row open the hand-off");
		Check(t.Update(Opened_Signals()) == EVENT_NONE && t.Is_Active(), "it stays open while the signals stay");
	}

	{
		Tracker t;
		Signals s = Opened_Signals();
		s.ModulePresent = false;
		t.Update(s);
		Check(t.Update(s) == EVENT_NONE && !t.Is_Active(), "without an overlay module nothing opens");
		s = Opened_Signals();
		s.AppActive = false;
		t.Update(s);
		Check(t.Update(s) == EVENT_NONE && !t.Is_Active(), "without the application focus nothing opens");
	}

	{
		Tracker t;
		Signals s = Quiet();
		s.ConfineWanted = false;
		s.ForegroundOther = true;
		t.Update(s);
		Check(t.Update(s) == EVENT_OPENED, "another window in front opens it even with no confinement");
	}

	{
		Tracker t;
		Open(t);
		Signals s = Opened_Signals();
		s.InputMessages = 5;
		Check(t.Update(s) == EVENT_NONE && t.Update(s) == EVENT_CLOSED && !t.Is_Active(), "input reaching the game for two polls closes it");
		Check(t.Update(Opened_Signals()) == EVENT_NONE && t.Update(Opened_Signals()) == EVENT_NONE && !t.Is_Active(), "it does not reopen while the old signal persists");
		t.Update(Quiet());
		t.Update(Opened_Signals());
		Check(t.Update(Opened_Signals()) == EVENT_OPENED, "it reopens once the signal has cleared and returned");
	}

	{
		Tracker t;
		Open(t);
		Signals s = Opened_Signals();
		s.InputMessages = 1;
		t.Update(s);
		Check(t.Update(Opened_Signals()) == EVENT_NONE && t.Is_Active(), "a stray message does not close it");
	}

	{
		Tracker t;
		Open(t);
		Check(t.Update(Quiet()) == EVENT_NONE && t.Update(Quiet()) == EVENT_CLOSED && !t.Is_Active(), "the confinement coming back closes it");
	}

	{
		Tracker t;
		Open(t);
		Signals s = Opened_Signals();
		s.AppActive = false;
		Check(t.Update(s) == EVENT_CLOSED && !t.Is_Active(), "losing the application focus ends the hand-off at once");
		Check(t.Update(Quiet()) == EVENT_NONE, "and a later quiet reading reports nothing");
	}

	{
		Tracker t;
		Open(t);
		t.Reset();
		Check(!t.Is_Active(), "reset stands the hand-off down");
	}

	{
		Check(Is_Discord_Process_Name("discord.exe") && Is_Discord_Process_Name("DiscordCanary.exe")
			&& Is_Discord_Process_Name("DiscordPTB.exe") && Is_Discord_Process_Name("DiscordDevelopment.exe")
			&& Is_Discord_Process_Name("DiscordOverlayHost.exe")
			&& !Is_Discord_Process_Name("DiscordHook64.dll") && !Is_Discord_Process_Name(nullptr),
			"Discord OOP host executable classification");
		Check(Classify_Oop_Window("Discord.exe", true, true)
			&& !Classify_Oop_Window("Discord.exe", false, true)
			&& !Classify_Oop_Window("Discord.exe", true, false)
			&& !Classify_Oop_Window("notepad.exe", true, true),
			"OOP overlay window requires Discord process, topmost, and overlap");

		Tracker t;
		Signals s;
		s.ModulePresent = false;
		s.AppActive = false;
		s.OopOverlayActive = true;
		Check(t.Update(s) == EVENT_NONE && t.Update(s) == EVENT_OPENED && t.Is_Active(),
			"OOP Discord overlay opens without module loaded or app focus");
		s.OopOverlayActive = false;
		s.AppActive = true;
		Check(t.Update(s) == EVENT_CLOSED && !t.Is_Active(),
			"OOP Discord overlay closes promptly when focus returns");
	}

	{
		Check(!Suspend_Kept_Audio(false, true, true), "sound keeps running while Discord's overlay has the focus");
		Check(Suspend_Kept_Audio(false, true, false), "sound is suspended once the overlay is gone and the game is still in the background");
		Check(!Suspend_Kept_Audio(true, true, false) && !Suspend_Kept_Audio(false, false, false),
			"nothing to suspend when the game has the focus or the sound was already suspended");
	}

	{
		char word[32];
		Check(Hostile_Layer("HIGHDPIAWARE 16BITCOLOR 8And16BitTimedPriSync", word, sizeof(word)) && std::strcmp(word, "16BITCOLOR") == 0,
			"the reduced colour layer the old installers set is found");
		Check(Hostile_Layer("~ RUNASADMIN", word, sizeof(word)) && std::strcmp(word, "RUNASADMIN") == 0, "run as administrator is found");
		Check(Hostile_Layer("$ win98", word, sizeof(word)) && std::strcmp(word, "WIN98") != 0 && std::strcmp(word, "win98") == 0,
			"layers are matched without regard to case and copied as written");
		Check(!Hostile_Layer("HIGHDPIAWARE DISABLEDXMAXIMIZEDWINDOWEDMODE", word, sizeof(word)), "DPI and full-screen optimisation layers are harmless");
		Check(!Hostile_Layer("", word, sizeof(word)) && !Hostile_Layer(nullptr, word, sizeof(word)), "no layers, nothing found");
		char tiny[4];
		Check(Hostile_Layer("16BITCOLOR", tiny, sizeof(tiny)) && std::strcmp(tiny, "16B") == 0, "the copy is cut to the buffer");
	}

	{
		char cleaned[128];
		Check(Strip_Legacy_Color_Layers("HIGHDPIAWARE 16BITCOLOR 8And16BitTimedPriSync", cleaned, sizeof(cleaned))
			&& std::strcmp(cleaned, "HIGHDPIAWARE") == 0, "legacy 16-bit colour and sync shims are stripped");
		Check(Strip_Legacy_Color_Layers("~ 16BITCOLOR 8And16BitTimedPriSync", cleaned, sizeof(cleaned))
			&& cleaned[0] == '\0', "marker-only remainder clears the value completely");
		Check(Strip_Legacy_Color_Layers("~ RUNASADMIN 16BITCOLOR", cleaned, sizeof(cleaned))
			&& std::strcmp(cleaned, "~ RUNASADMIN") == 0, "unrelated user layers and marker survive stripping");
		Check(Strip_Legacy_Color_Layers("$ DWM8And16BitMitigation 256COLOR", cleaned, sizeof(cleaned))
			&& cleaned[0] == '\0', "DWM 8/16-bit mitigation and 256-colour shims are stripped");
		Check(!Strip_Legacy_Color_Layers("HIGHDPIAWARE DISABLEDXMAXIMIZEDWINDOWEDMODE", cleaned, sizeof(cleaned)),
			"harmless layers are left untouched");
		Check(!Strip_Legacy_Color_Layers("", cleaned, sizeof(cleaned)) && !Strip_Legacy_Color_Layers(nullptr, cleaned, sizeof(cleaned)),
			"empty or null layers report nothing stripped");
	}

	{
		Check(!Keepalive_Present_Due(true, true, true, true, true), "background run never keeps presenting");
		Check(Keepalive_Present_Due(false, true, false, false, false), "loaded legacy hook keeps presenting even off-tick");
		Check(Keepalive_Present_Due(false, false, true, true, true), "menu keepalive runs on poll tick before DiscordLoaded flips true");
		Check(!Keepalive_Present_Due(false, false, false, true, true), "disabled Discord status does not force idle keepalive");
		Check(!Keepalive_Present_Due(false, false, true, false, true), "unfocused game window does not force idle keepalive");
		Check(!Keepalive_Present_Due(false, false, true, true, false), "between poll ticks does not trigger keepalive before load");
	}

	return(Failures == 0 ? 0 : 1);
}
