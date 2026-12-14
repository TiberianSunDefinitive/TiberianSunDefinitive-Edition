/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The pure parts of the decision log's measurement lines (code/aiwatch.h).

#include "aiwatch.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


AIWatch::HarvesterFacts Harvesting(int status)
{
	AIWatch::HarvesterFacts facts{};
	facts.Harvest = true;
	facts.Status = status;
	return(facts);
}

}


int main()
{
	using namespace AIWatch;

	// What a harvester is doing.
	{
		HarvesterFacts h = Harvesting(HARVESTING);
		h.OnTiberium = true;
		Check(Harvester_Work(h) == FIELD, "harvesting on Tiberium is field work");
		h.OnTiberium = false;
		Check(Harvester_Work(h) == IDLE, "the harvesting state off Tiberium, standing, is idle (held at home)");
		h.Moving = true;
		Check(Harvester_Work(h) == FIELD, "moving inside its field is field work");

		h = Harvesting(LOOKING);
		h.Moving = true;
		h.ToTiberium = true;
		Check(Harvester_Work(h) == TO_FIELD, "on the way to Tiberium");
		h.ToTiberium = false;
		Check(Harvester_Work(h) == IDLE, "looking, moving to a cell without Tiberium, is idle");

		h = Harvesting(FINDHOME);
		h.Moving = true;
		Check(Harvester_Work(h) == HOME, "on the way to a refinery");
		h.Moving = false;
		Check(Harvester_Work(h) == IDLE, "finding home with no destination is idle");

		h = Harvesting(GOINGTOIDLE);
		h.Moving = true;
		Check(Harvester_Work(h) == IDLE, "out of work is idle");

		h = HarvesterFacts{};
		h.Docking = true;
		Check(Harvester_Work(h) == UNLOAD, "docking or unloading is work whatever the mission");
		h.Docking = false;
		h.Moving = true;
		h.ToTiberium = true;
		Check(Harvester_Work(h) == IDLE, "a move order (a raid's flight) is idle even toward Tiberium");
		Check(Work_Name(HOME)[0] == 'h' && Work_Name(IDLE)[0] == 'i', "names");
	}

	// The first-hit window.
	{
		Hit_Window w;
		Check(!w.Due(5000, true), "no hit yet: nothing to report, even at the match end");
		Check(w.Note(1000, 7), "the first hit is the first");
		Check(!w.Note(1010, 7), "a second hit is not");
		Check(w.Count == 1, "the same unit counts once");
		w.Note(1500, 8);
		w.Note(1900, 9);
		Check(w.Count == 3, "every unit within 900 frames counts");
		w.Note(1901, 10);
		Check(w.Count == 3, "a unit after the window does not");
		Check(!w.Due(1899, false), "the window is open until frame first + 900");
		Check(w.Due(1900, false), "and due on that frame");
		Check(!w.Due(1901, false) && !w.Due(9000, true), "reported once");
		Check(w.First == 1000, "the first frame stays");

		Hit_Window full;
		for (int id = 0; id < Hit_Window::MAX_UNITS + 10; id++) {
			full.Note(100, id);
		}
		Check(full.Count == Hit_Window::MAX_UNITS, "the count stops at the cap");
		Hit_Window early;
		early.Note(100, 1);
		Check(early.Due(400, true), "the match end reports an open window");
	}

	// Harassment spans.
	{
		Span s;
		int start = 0;
		int end = 0;
		Check(!s.Ends(100, 450, true, start, end), "no span open");
		Check(s.Hit(1000), "the first hit opens a span");
		Check(!s.Hit(1200), "a later hit keeps it open");
		Check(!s.Ends(1649, 450, false, start, end), "open until 450 frames after the last hit");
		Check(s.Ends(1650, 450, false, start, end) && start == 1000 && end == 1650, "ends 450 frames after the last hit");
		Check(s.Total == 650 && s.Count == 1, "the total counts it");
		Check(s.Hit(3000), "a new hit opens a new span");
		Check(s.Ends(3100, 450, true, start, end) && start == 3000 && end == 3100, "the match end closes it at the last frame");
		Check(s.Total == 750 && s.Count == 2, "and adds it");
	}

	// How an object was lost, and whether the game's own loss count counts it.
	{
		LossFacts unit{};
		Check(Loss_How(unit) == KILLED && Loss_Counted(unit), "a unit that dies is killed and counted");
		LossFacts sold{};
		sold.Building = true;
		sold.HurtByNone = true;
		Check(Loss_How(sold) == SOLD && !Loss_Counted(sold), "a sold building is sold and not counted");
		LossFacts hit{};
		hit.Building = true;
		Check(Loss_How(hit) == KILLED && Loss_Counted(hit), "a building destroyed is killed and counted");
		hit.Insignificant = true;
		Check(Loss_How(hit) == KILLED && !Loss_Counted(hit), "an insignificant building (a wall) is not counted");
		LossFacts taken{};
		taken.Captured = true;
		Check(Loss_How(taken) == CAPTURED && Loss_Counted(taken), "a captured unit is captured and counted");
		taken.Building = true;
		Check(Loss_How(taken) == CAPTURED && Loss_Counted(taken), "a captured building that was hurt is counted");
		Check(Loss_How_Name(SOLD)[0] == 's' && Loss_How_Name(CAPTURED)[0] == 'c', "names");
	}

	// The leash and the base area, in leptons as the defence and the harassment spans measure them.
	{
		Check(!Beyond_Leash(15 * 256, 15), "exactly 15 cells is within the leash");
		Check(Beyond_Leash(15 * 256 + 1, 15), "a lepton past 15 cells is beyond (the defence compares leptons)");
		Check(Beyond_Leash(15 * 256 + 200, 15), "15.8 cells is beyond, though whole cells read 15");
		Check(!Beyond_Leash(-1, 15), "no base: not beyond");
		Check(In_Base_Area(25 * 256 + 255, 25), "25.99 cells is inside the 25-cell base area (whole cells)");
		Check(!In_Base_Area(26 * 256, 25), "26 cells is outside");
		Check(!In_Base_Area(-1, 25), "no base: outside");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
