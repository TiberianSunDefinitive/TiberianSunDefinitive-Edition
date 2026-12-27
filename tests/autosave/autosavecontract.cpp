/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the automatic-save ring a client relies on: the name each slot is written under, the
// order the slots turn in, what a launch file may seed, and when the next save falls due.

#include <cstdio>
#include <string>

#include "autosave.h"

namespace {

using KindType = AutosaveClass::KindType;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


std::string Next_Name(AutosaveClass & autosave, KindType kind)
{
	return(AutosaveClass::File_Name(kind, autosave.Advance(kind)));
}

}


int main(void)
{
	/*
	 * A fresh ring writes its first slot, named the way a client reads it back: the prefix, a
	 * single digit, and the save extension.
	 */
	{
		AutosaveClass autosave;

		Check(Next_Name(autosave, KindType::Campaign) == "AUTOSAVE1.SAV",
			"the first campaign autosave is slot one");
		Check(Next_Name(autosave, KindType::Skirmish) == "AUTOSAVE_SKIRMISH1.SAV",
			"a skirmish autosave keeps the prefix a client files by");
	}

	/*
	 * The ring turns through its five slots and starts over, and each ring turns alone.
	 */
	{
		AutosaveClass autosave;
		std::string names;

		for (int index = 0; index <= AutosaveClass::SLOT_COUNT; index++) {
			names += Next_Name(autosave, KindType::Campaign) + " ";
		}

		Check(names == "AUTOSAVE1.SAV AUTOSAVE2.SAV AUTOSAVE3.SAV AUTOSAVE4.SAV AUTOSAVE5.SAV AUTOSAVE1.SAV ",
			"the campaign slots turn in order and start over");
		Check(autosave.Campaign_Slot() == 1, "a save records the slot that follows the one written");
		Check(autosave.Skirmish_Slot() == 0, "turning the campaign ring leaves the skirmish ring alone");
	}

	/*
	 * A launch file seeds where each ring continues from, and a slot the ring does not hold
	 * starts it over rather than naming a file outside the ring.
	 */
	{
		AutosaveClass autosave;

		autosave.Seed_Slots(4, 2);
		Check(Next_Name(autosave, KindType::Campaign) == "AUTOSAVE5.SAV" &&
			Next_Name(autosave, KindType::Campaign) == "AUTOSAVE1.SAV",
			"a seeded campaign ring continues from the slot named");
		Check(Next_Name(autosave, KindType::Skirmish) == "AUTOSAVE_SKIRMISH3.SAV",
			"a seeded skirmish ring continues from its own slot");

		autosave.Seed_Slots(-2, AutosaveClass::SLOT_COUNT);
		Check(autosave.Campaign_Slot() == 0 && autosave.Skirmish_Slot() == 0,
			"a seed the ring does not hold starts it over");
	}

	/*
	 * A save falls due one interval after the last one was scheduled, is armed once, and is
	 * pushed a full interval out by any save that completes in between.
	 */
	{
		AutosaveClass autosave;

		autosave.Schedule(100);
		Check(!autosave.Is_Due(100000), "no interval means no save ever falls due");

		autosave.Set_Interval(300);
		autosave.Schedule(100);
		Check(!autosave.Is_Due(399) && autosave.Is_Due(400) && autosave.Is_Due(401),
			"a save falls due one interval after it was scheduled");

		autosave.Arm();
		Check(!autosave.Is_Due(400), "an armed request is not due again");
		Check(autosave.Take_Armed() && !autosave.Take_Armed(), "an armed request is taken once");

		autosave.Arm();
		autosave.Schedule(400);
		Check(!autosave.Take_Armed(), "a completed save drops an armed request");
		Check(!autosave.Is_Due(699) && autosave.Is_Due(700),
			"a completed save pushes the next one a full interval out");

		autosave.Set_Interval(0);
		autosave.Schedule(700);
		Check(!autosave.Is_Due(100000), "turning the interval off stops the saves");

		autosave.Set_Interval(-5);
		Check(autosave.Interval() == 0, "an interval below zero is off");

		autosave.Arm();
		autosave.Arm();
		Check(autosave.Take_Armed() && !autosave.Take_Armed(),
			"explicit requests coalesce with the timed interval disabled");
		Check(!autosave.Is_Due(100000), "an explicit request does not enable timed saves");
	}

	/*
	 * Single-player saves count real time: five minutes of clock make one due whatever number of
	 * frames passed, a pause or a menu adds almost nothing, and a completed save starts over.
	 */
	{
		AutosaveClass autosave;

		autosave.Set_Interval(5 * AutosaveClass::FRAMES_PER_MINUTE);
		Check(autosave.Interval_Ms() == 5 * 60000, "five minutes of frames is five minutes of real time");
		autosave.Schedule(0);

		unsigned long long now = 1000;
		autosave.Tick_Real(now);
		for (int step = 0; step < 299 * 4; step++) {
			now += 250;
			autosave.Tick_Real(now);
		}
		Check(!autosave.Is_Real_Due(), "just under five minutes of steps is not due");
		for (int step = 0; step < 4; step++) {
			now += 250;
			autosave.Tick_Real(now);
		}
		Check(autosave.Is_Real_Due(), "five minutes of steps is due");

		autosave.Schedule(1);
		now += 3600000;
		autosave.Tick_Real(now);
		now += 3600000;
		autosave.Tick_Real(now);
		Check(!autosave.Is_Real_Due(), "an hour away from the game counts for two steps only");

		autosave.Arm();
		for (int step = 0; step < 5 * 60 * 4; step++) {
			now += 250;
			autosave.Tick_Real(now);
		}
		Check(!autosave.Is_Real_Due(), "an armed request is not due again");
		Check(autosave.Take_Armed(), "the armed request is still there to take");

		autosave.Set_Interval(0);
		autosave.Schedule(2);
		for (int step = 0; step < 100000; step++) {
			now += 250;
			autosave.Tick_Real(now);
		}
		Check(!autosave.Is_Real_Due(), "no interval means no real-time save");
	}

	/*
	 * Multiplayer saves are numbered in the pattern the client lists.
	 */
	{
		Check(Multiplayer_Save_File_Name(0) == "SVGM_000.NET", "the first multiplayer save is SVGM_000.NET");
		Check(Multiplayer_Save_File_Name(MULTIPLAYER_SAVE_SLOTS - 1) == "SVGM_999.NET", "the last multiplayer save is SVGM_999.NET");
		Check(Multiplayer_Save_Slot("SVGM_007.NET") == 7, "a numbered name yields its slot");
		Check(Multiplayer_Save_Slot("svgm_007.net") == 7, "the pattern is matched in any case");
		Check(Multiplayer_Save_Slot("SAVEGAME.NET") == -1, "the old fixed name is not a slot");
		Check(Multiplayer_Save_Slot("SVGM_00A.NET") == -1, "a non-digit is refused");
		Check(Multiplayer_Save_Slot("SVGM_0007.NET") == -1, "four digits are refused");
		Check(Multiplayer_Save_Slot("SVGM_007.SAV") == -1, "another extension is refused");
		Check(Multiplayer_Save_Slot("") == -1 && Multiplayer_Save_Slot(nullptr) == -1, "an empty or null name is refused");
	}

	/*
	 * Saves the players ask for in a network match keep their distance in frames.
	 */
	{
		Check(Player_Save_Is_Spaced(0, -1) && Player_Save_Is_Spaced(5000, -1), "the first request of a match is written");
		Check(!Player_Save_Is_Spaced(1000, 1000) && !Player_Save_Is_Spaced(1000 + PLAYER_SAVE_SPACING_FRAMES - 1, 1000), "a request inside the spacing is not");
		Check(Player_Save_Is_Spaced(1000 + PLAYER_SAVE_SPACING_FRAMES, 1000), "the next one after the spacing is");
		Check(Player_Save_Is_Spaced(200, 1000), "a match gone back to an earlier frame starts over");
	}

	/*
	 * A quick save keeps one file per kind of game, so a skirmish never writes over a campaign.
	 */
	Check(Quick_Save_File_Name(KindType::Campaign) == "QUICKSAVE.SAV",
		"the campaign quick save has one fixed name");
	Check(Quick_Save_File_Name(KindType::Skirmish) == "QUICKSAVE_SKIRMISH.SAV",
		"the skirmish quick save keeps a file of its own");

	/*
	 * A quick load restores only the quick save written in the running match.
	 */
	{
		QuickSaveTieClass tie;
		Check(!tie.Can_Load(KindType::Campaign) && !tie.Can_Load(KindType::Skirmish),
			"a fresh launch loads no quick save left by an earlier one");
		tie.Begin_Match();
		Check(!tie.Can_Load(KindType::Skirmish), "a new match has no quick save of its own yet");
		tie.Saved(KindType::Skirmish);
		Check(tie.Can_Load(KindType::Skirmish), "the quick save of the running match loads");
		Check(!tie.Can_Load(KindType::Campaign), "it does not stand in for the other kind's file");
		Check(tie.Can_Load(KindType::Skirmish), "loading it keeps the match, so it loads again");
		tie.Begin_Match();
		Check(!tie.Can_Load(KindType::Skirmish), "the next match cannot load the last match's quick save");
		tie.Saved(KindType::Skirmish);
		tie.Saved(KindType::Skirmish);
		Check(tie.Can_Load(KindType::Skirmish), "a second quick save in the match replaces the first");
	}

	/*
	 * The save menus list campaign saves and the other kinds apart.
	 */
	{
		Check(Save_List_Shows(SaveListKind::Campaign, true) && !Save_List_Shows(SaveListKind::Campaign, false),
			"the campaign list holds campaign saves only");
		Check(Save_List_Shows(SaveListKind::Skirmish, false) && !Save_List_Shows(SaveListKind::Skirmish, true),
			"the skirmish list holds every other save");
		Check(Save_List_Shows(SaveListKind::All, true) && Save_List_Shows(SaveListKind::All, false),
			"an unsplit list holds both");

		Check(Save_List_Opening(SaveListKind::Campaign, true, false, true, false) == SaveListKind::Campaign,
			"a menu that asks for the campaign list gets it");
		Check(Save_List_Opening(SaveListKind::All, true, true, true, false) == SaveListKind::Campaign,
			"in a campaign the menus open on the campaign list");
		Check(Save_List_Opening(SaveListKind::All, true, false, true, true) == SaveListKind::Skirmish,
			"in a skirmish the menus open on the skirmish list");
		Check(Save_List_Opening(SaveListKind::All, false, false, true, false) == SaveListKind::Skirmish,
			"the archive opens on the kind of the newest save");
		Check(Save_List_Opening(SaveListKind::All, false, false, false, false) == SaveListKind::Campaign,
			"with no saves the archive opens on the campaign list");

		// WDT saves keep their own autosave/quicksave ring, tie, list filter, and opening tab.
		AutosaveClass wdt_ring;
		Check(Next_Name(wdt_ring, KindType::Wdt) == "AUTOSAVE_WDT1.SAV",
			"the first WDT autosave uses AUTOSAVE_WDT1.SAV");
		Check(Quick_Save_File_Name(KindType::Wdt) == "QUICKSAVE_WDT.SAV",
			"the WDT quick save uses QUICKSAVE_WDT.SAV");
		QuickSaveTieClass wdt_tie;
		wdt_tie.Begin_Match();
		wdt_tie.Saved(KindType::Wdt);
		Check(wdt_tie.Can_Load(KindType::Wdt) && !wdt_tie.Can_Load(KindType::Skirmish) && !wdt_tie.Can_Load(KindType::Campaign),
			"WDT quick save tie is isolated from campaign and skirmish");
		Check(Save_List_Shows(SaveListKind::Wdt, false, true) && !Save_List_Shows(SaveListKind::Wdt, false, false)
			&& !Save_List_Shows(SaveListKind::Wdt, true, false) && !Save_List_Shows(SaveListKind::Skirmish, false, true),
			"WDT saves show only under the WDT tab (and All)");
		Check(Save_List_Opening(SaveListKind::All, true, false, false, false, true, false) == SaveListKind::Wdt,
			"in a WDT match the save menu opens on the WDT tab");
		Check(Save_List_Opening(SaveListKind::All, false, false, true, false, false, true) == SaveListKind::Wdt,
			"when the newest save is WDT the archive opens on the WDT tab");
	}

	/*
	 * Configurable SP autosave slot count (0..9): 0 disables timed SP autosaves without blocking
	 * deterministic spawner saves, and loaded slots wrap cleanly into the configured ring.
	 */
	{
		AutosaveClass autosave;
		Check(autosave.Slot_Count() == AutosaveClass::SLOT_COUNT,
			"the default autosave slot count matches SLOT_COUNT (5)");

		autosave.Set_Slot_Count(-3);
		Check(autosave.Slot_Count() == 0, "negative slot count clamps to zero");
		autosave.Set_Slot_Count(42);
		Check(autosave.Slot_Count() == AutosaveClass::MAX_SLOT_COUNT,
			"excessive slot count clamps to MAX_SLOT_COUNT (9)");

		autosave.Set_Slot_Count(3);
		autosave.Seed_Slots(7, 8);
		Check(autosave.Campaign_Slot() == 1 && autosave.Skirmish_Slot() == 2,
			"loaded out-of-range slots wrap into the configured ring");
		Check(autosave.Advance(KindType::Campaign) == 1 && autosave.Advance(KindType::Campaign) == 2 &&
			autosave.Advance(KindType::Campaign) == 0,
			"advancing with custom slot count 3 wraps around cleanly");

		autosave.Set_Slot_Count(0);
		autosave.Seed_Slots(4, 2);
		Check(autosave.Campaign_Slot() == 0 && autosave.Skirmish_Slot() == 0,
			"zero slots hold index at zero");
		autosave.Set_Interval(AutosaveClass::FRAMES_PER_MINUTE);
		autosave.Schedule(0);
		unsigned long long now = 1000;
		autosave.Tick_Real(now);
		for (int i = 0; i < 60; i++) {
			now += 1000;
			autosave.Tick_Real(now);
		}
		Check(!autosave.Is_Real_Due(),
			"zero slot count disables the SP real-time autosave timer");
		Check(autosave.Is_Due(AutosaveClass::FRAMES_PER_MINUTE),
			"zero SP slot count keeps frame-based spawner Is_Due() working");

		autosave.Set_Slot_Count(2);
		Check(autosave.Is_Real_Due(),
			"enabling slots re-allows due real-time autosaves");
	}

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
