/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/
#pragma once

#include "pavelevel.h"

/*
 * Removing pavement (Alt held over a carried pavement pad, or a PaveRemove= type; paveplan.h):
 * which cells of a click or drag go back to bare ground. Only the player's kind of pavement (the
 * type's tile and its edge pieces) is cleared; pavement under a wall or a structure stays, and the
 * cell must be in the type's reach of the house's base, as for laying it. No levelling. No engine
 * includes, so tests can use it.
 */
namespace PaveRemove
{
	// PAVE_PLAN flags (PavePlan::PLAN_CLICK, PLAN_REMOVE).
	int const FLAG_CLICK = 1;		// A click: hands the carried pad back and pays by the cell for what it lays.
	int const FLAG_REMOVE = 2;		// The stroke clears pavement.

	// The brush clears pavement: Alt is held over the carried pad, or the type only removes.
	inline bool Brush_Removes(bool type_removes, bool alt_held)
	{
		return(type_removes || alt_held);
	}

	// The flags a stroke is sent with. A removal never spends the pad, so it is never a click.
	inline int Stroke_Flags(bool remove, bool click)
	{
		return(remove ? FLAG_REMOVE : (click ? FLAG_CLICK : 0));
	}

	// What a received stroke does: clear, and whether it is a click that spends the pad.
	inline bool Flags_Remove(int flags, bool type_removes)
	{
		return((flags & FLAG_REMOVE) != 0 || type_removes);
	}

	inline bool Flags_Click(int flags, bool type_removes)
	{
		return(!Flags_Remove(flags, type_removes) && (flags & FLAG_CLICK) != 0);
	}

	struct CellIn {
		bool OnMap = false;
		bool Pavement = false;		// The type's tile or one of its edge pieces.
		bool Covered = false;		// A structure or a wall stands on it.
		bool InReach = false;
	};

	inline unsigned char Verdict(CellIn const & in)
	{
		if (!in.OnMap) {
			return(PaveLevel::REFUSED_GROUND);
		}
		if (!in.Pavement) {
			return(PaveLevel::SKIP);
		}
		if (in.Covered) {
			return(PaveLevel::REFUSED_GROUND);
		}
		if (!in.InReach) {
			return(PaveLevel::REFUSED_REACH);
		}
		return(PaveLevel::FLAT);
	}

	// The cells a stroke clears and the verdict of each, row by row.
	inline int Solve(std::vector<CellIn> const & cells, std::vector<unsigned char> & verdicts)
	{
		verdicts.assign(cells.size(), PaveLevel::SKIP);
		int cleared = 0;
		for (size_t at = 0; at < cells.size(); at++) {
			verdicts[at] = Verdict(cells[at]);
			cleared += (verdicts[at] == PaveLevel::FLAT) ? 1 : 0;
		}
		return(cleared);
	}

	enum GridMark : unsigned char {
		MARK_OPEN,		// A stroke passes over it and changes nothing: no mark.
		MARK_BUILD,		// A stroke changes it.
		MARK_BLOCKED	// A stroke would change it but may not.
	};

	/*
	 * How the build area grid marks a cell while a pavement brush is carried. Laying: pavement or
	 * road is passed over, ground that takes pavement is open to it, anything else is blocked.
	 * Removing: the type's pavement is open to it, pavement under a structure or wall is blocked,
	 * anything else is passed over.
	 */
	inline GridMark Brush_Mark(bool removing, bool paved, bool covered, bool ground_ok)
	{
		if (removing) {
			return(!paved ? MARK_OPEN : (covered ? MARK_BLOCKED : MARK_BUILD));
		}
		return(paved ? MARK_OPEN : (ground_ok ? MARK_BUILD : MARK_BLOCKED));
	}
}
