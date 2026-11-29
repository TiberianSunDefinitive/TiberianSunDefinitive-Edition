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

	return(Failures == 0 ? 0 : 1);
}
