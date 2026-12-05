/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Removing pavement, the Alt brush's stroke flags and the pavement brush's grid marks (paveremove.h).

#include "paveremove.h"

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


PaveRemove::CellIn Cell(bool onmap, bool pavement, bool covered, bool reach)
{
	PaveRemove::CellIn in;
	in.OnMap = onmap;
	in.Pavement = pavement;
	in.Covered = covered;
	in.InReach = reach;
	return(in);
}

}


int main()
{
	using namespace PaveRemove;

	Check(Verdict(Cell(true, true, false, true)) == PaveLevel::FLAT, "open pavement in reach is cleared");
	Check(Verdict(Cell(true, false, false, true)) == PaveLevel::SKIP, "bare ground is passed over");
	Check(Verdict(Cell(true, true, true, true)) == PaveLevel::REFUSED_GROUND, "pavement under a structure or wall stays");
	Check(Verdict(Cell(true, true, false, false)) == PaveLevel::REFUSED_REACH, "pavement out of the base's reach stays");
	Check(Verdict(Cell(false, true, false, true)) == PaveLevel::REFUSED_GROUND, "off the map: refused");

	std::vector<CellIn> cells = { Cell(true, true, false, true), Cell(true, false, false, true), Cell(true, true, true, true), Cell(true, true, false, true) };
	std::vector<unsigned char> verdicts;
	Check(Solve(cells, verdicts) == 2 && verdicts.size() == 4, "a stroke clears only the open pavement");
	Check(verdicts[0] == PaveLevel::FLAT && verdicts[1] == PaveLevel::SKIP && verdicts[2] == PaveLevel::REFUSED_GROUND && verdicts[3] == PaveLevel::FLAT, "and keeps the cells in row order");

	Check(Brush_Mark(false, true, false, false) == MARK_OPEN, "laying: pavement already there is not marked blocked");
	Check(Brush_Mark(false, false, false, true) == MARK_BUILD, "laying: ground that takes pavement is open");
	Check(Brush_Mark(false, false, true, false) == MARK_BLOCKED, "laying: ground that does not is blocked");
	Check(Brush_Mark(true, true, false, false) == MARK_BUILD, "removing: open pavement is open to the brush");
	Check(Brush_Mark(true, true, true, false) == MARK_BLOCKED, "removing: pavement under a structure is blocked");
	Check(Brush_Mark(true, false, false, true) == MARK_OPEN, "removing: bare ground is passed over");

	Check(!Brush_Removes(false, false), "pavement pad without Alt: the brush lays");
	Check(Brush_Removes(false, true), "pavement pad with Alt held: the brush removes");
	Check(Brush_Removes(true, false), "a PaveRemove= type removes without Alt");

	Check(Stroke_Flags(false, true) == FLAG_CLICK, "a laying click spends the pad");
	Check(Stroke_Flags(false, false) == 0, "a laying drag keeps the pad");
	Check(Stroke_Flags(true, true) == FLAG_REMOVE, "an Alt click is a one-cell removal, not a click");
	Check(Stroke_Flags(true, false) == FLAG_REMOVE, "an Alt drag sends the remove flag");
	Check(FLAG_CLICK != FLAG_REMOVE && (FLAG_CLICK & FLAG_REMOVE) == 0, "the flags are separate bits");
	Check((FLAG_CLICK | FLAG_REMOVE) <= 0xFF, "the flags fit the event's byte");

	Check(Flags_Remove(Stroke_Flags(true, false), false) && !Flags_Click(Stroke_Flags(true, false), false), "a received removal clears and keeps the pad");
	Check(!Flags_Remove(Stroke_Flags(false, true), false) && Flags_Click(Stroke_Flags(false, true), false), "a received laying click paves and spends the pad");
	Check(!Flags_Remove(0, false) && !Flags_Click(0, false), "a received laying drag paves and keeps the pad");
	Check(Flags_Remove(FLAG_CLICK, true) && !Flags_Click(FLAG_CLICK, true), "a PaveRemove= type's click clears and keeps the pad");
	Check(Flags_Remove(FLAG_CLICK | FLAG_REMOVE, false) && !Flags_Click(FLAG_CLICK | FLAG_REMOVE, false), "both bits: a removal wins");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
