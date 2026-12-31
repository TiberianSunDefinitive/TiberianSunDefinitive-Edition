/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "cheats.h"

#include <objidl.h>

#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "dbgprint.h"
#include "event.h"
#include "globals.h"
#include "liveplay.h"
#include "goptions.h"
#include "house.h"
#include "msglist.h"
#include "rules.h"
#include "session.h"
#include "spawner.h"
#include "vox.h"

#include <cstdio>


namespace {

unsigned const CHEATS_SAVE_VERSION = 1;

/*
 * The match's cheats. Flags and House change only in Execute; Used gathers every flag ever on
 * and is cleared only with the scenario.
 */
int _Flags = 0;
int _House = -1;
int _Used = 0;

// Interface side: has this match taken its cheats from the options (or from a save) yet?
bool _Taken = false;

// A benchmark run of a campaign scenario (spawner-launched, so otherwise refused) turned cheats on.
bool _Bench = false;
bool _BenchOptions = false;

struct CheatNameType {
	int Flag;
	char const * Name;
};

CheatNameType const _Names[] = {
	{CHEAT_GOD_MODE, "God mode"},
	{CHEAT_MONEYBAGS, "Moneybags"},
	{CHEAT_SOCIAL_ENGINEERING, "Social Engineering"},
	{CHEAT_MANIFEST_DESTINY, "Manifest Destiny"},
	{CHEAT_SEE_EVERYTHING, "I can see everything"},
};


// Tells the local player about a change. Display only.
void Announce(char const * text)
{
	char buffer[128];
	std::snprintf(buffer, sizeof(buffer), "%s", text);
	Session.Messages.Add_Message(NULL, 0, buffer, PlayerPtr != NULL ? PlayerPtr->Scheme : 0,
		TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
}


/*
 * What a change means for the local player's own view: the sidebar's lists, the shroud and
 * the messages. Every machine runs the event, but only the player's machine shows it.
 */
void Show_Change(HouseClass * house, int before, int after, bool newly_unrated)
{
	if (house != PlayerPtr) {
		return;
	}

	int const changed = before ^ after;
	if ((changed & CHEAT_SOCIAL_ENGINEERING) != 0) {
		house->IsRecalcNeeded = true;
	}
	// The counter jumps to the new balance rather than ticking a million credits up or down.
	if ((changed & CHEAT_MONEYBAGS) != 0) {
		Map.Credits.AI(true);
	}
	if ((changed & CHEAT_SEE_EVERYTHING) != 0) {
		if ((after & CHEAT_SEE_EVERYTHING) != 0) {
			ScenarioInit++;
			Map.Reveal_The_Map(true);
			ScenarioInit--;
		} else {
			Map.Shroud_The_Map();
		}
	}

	char text[96];
	for (CheatNameType const & name : _Names) {
		if ((changed & name.Flag) != 0) {
			std::snprintf(text, sizeof(text), "Cheat %s: %s", (after & name.Flag) != 0 ? "on" : "off", name.Name);
			Announce(text);
		}
	}
	if (newly_unrated) {
		Announce("Cheats were used: this match is unrated.");
		Speak(VOX_CHEAT_UNRATED);
	}
}

}


bool Cheats::Session_Allows(void)
{
	if (LivePlay::Active()) return false;
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		return(false);
	}
	bool const bench_campaign = (_Bench || _BenchOptions) && Session.Type == GAME_NORMAL;
	return(!Spawner_Is_Active() || bench_campaign);
}


char const * Cheats::Session_Refusal(void)
{
	if (LivePlay::Active()) return "DISABLED IN THE MAP EDITOR";
	bool const bench_campaign = (_Bench || _BenchOptions) && Session.Type == GAME_NORMAL;
	if (Spawner_Is_Active() && !bench_campaign) {
		return("NOT IN LAUNCHED GAMES");
	}
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		return("NOT IN MULTIPLAYER");
	}
	if (PlayerPtr != NULL && PlayerPtr->IsObserver) {
		return("NOT WHILE OBSERVING");
	}
	return(NULL);
}


void Cheats::Reset(void)
{
	_Flags = 0;
	_House = -1;
	_Used = 0;
	_Taken = false;
	_Bench = false;
}


void Cheats::Request_From_Options(void)
{
	if (_Taken || Session.Play || PlayerPtr == NULL) {
		return;
	}
	_Taken = true;
	// Never consume the next regular match's choices or apply them on just the first run of a bookmark.
	if (LivePlay::Active()) return;

	// The choice never reaches a session that forbids it. Options.CheatFlags applies on Frame 0
	// for local single-player campaign (GAME_NORMAL) and local skirmish (GAME_SKIRMISH).
	if (Session_Refusal() != NULL) {
		Options.CheatFlags = 0;
		return;
	}

	int const wanted = Options.CheatFlags & CHEAT_ALL;
	if (wanted != 0) {
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::CHEATS, wanted));
	}
}


void Cheats::Execute(HouseClass * house, int flags)
{
	if (!Session_Allows() || house == NULL || !house->IsHuman || house->IsObserver) {
		return;
	}

	flags &= CHEAT_ALL;
	int const before = house->HeapID == _House ? _Flags : 0;
	bool const newly_unrated = _Used == 0 && flags != 0;

	_Flags = flags;
	_House = house->HeapID;
	_Used |= flags;

	DebugString("Cheats: house %d now %#x (ever %#x) on frame %d\n", _House, _Flags, _Used, Frame);
	Show_Change(house, before, flags, newly_unrated);
}


bool Cheats::Is_On(HouseClass const * house, int cheat)
{
	if ((_Flags & cheat) == 0 || house == NULL || _House < 0 || !Session_Allows()) {
		return(false);
	}
	bool const controlled = Session.Type == GAME_NORMAL && house->IsPlayerControl;
	return(Covers_House(cheat, house->HeapID == _House, controlled));
}


bool Cheats::Spares(ObjectClass const * object)
{
	return(object != NULL && object->Is_Techno() && Is_On(((TechnoClass const *)object)->House, CHEAT_GOD_MODE));
}


void Cheats::Bench_Turn_On(int flags)
{
	if (Session.Type != GAME_NORMAL || PlayerPtr == NULL) {
		return;
	}
	_Bench = true;
	Execute(PlayerPtr, flags);
}


void Cheats::Bench_Allow_Options(bool on)
{
	_BenchOptions = on;
}


bool Cheats::Match_Unrated(void)
{
	return(_Used != 0 || LivePlay::Pending() || LivePlay::Active());
}


int Cheats::CRC(void)
{
	return((_Used << 16) ^ (_Flags << 8) ^ (_House & 0xFF));
}


void Cheats::Map_Resized(void)
{
	if (PlayerPtr != NULL && Is_On(PlayerPtr, CHEAT_SEE_EVERYTHING)) {
		ScenarioInit++;
		Map.Reveal_The_Map(true);
		ScenarioInit--;
	}
}


bool Cheats::Save(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}
	unsigned const version = CHEATS_SAVE_VERSION;
	int const fields[3] = {_Flags, _House, _Used};
	return(SUCCEEDED(stream->Write(&version, sizeof(version), NULL)) && SUCCEEDED(stream->Write(fields, sizeof(fields), NULL)));
}


// The match resumes with the save's cheats; the options' choice waits for the next new match.
bool Cheats::Load(IStream * stream)
{
	_Flags = 0;
	_House = -1;
	_Used = 0;

	bool read = false;
	if (stream != NULL) {
		unsigned version = 0;
		int fields[3] = {0, -1, 0};
		ULONG got = 0;
		if (SUCCEEDED(stream->Read(&version, sizeof(version), &got)) && got == sizeof(version) && version == CHEATS_SAVE_VERSION
			&& SUCCEEDED(stream->Read(fields, sizeof(fields), &got)) && got == sizeof(fields)) {
			if (Session_Allows() && fields[1] >= 0 && fields[1] < Houses.Count()) {
				_Flags = fields[0] & CHEAT_ALL;
				_House = fields[1];
			}
			_Used = fields[2] & CHEAT_ALL;
			read = true;
		}
	}

	_Taken = true;
	return(read);
}


bool Cheats::Save_Is_Unrated(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}
	unsigned version = 0;
	int fields[3] = {0, -1, 0};
	ULONG got = 0;
	if (FAILED(stream->Read(&version, sizeof(version), &got)) || got != sizeof(version) || version != CHEATS_SAVE_VERSION) {
		return(false);
	}
	if (FAILED(stream->Read(fields, sizeof(fields), &got)) || got != sizeof(fields)) {
		return(false);
	}
	return((fields[2] & CHEAT_ALL) != 0);
}
