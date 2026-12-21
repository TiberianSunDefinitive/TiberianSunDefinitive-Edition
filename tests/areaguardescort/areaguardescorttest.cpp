/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "areaguardescort.h"

#include <climits>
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

}

int main()
{
	using namespace AreaGuardEscort;

	Check(Cells_To_Leptons(0) == UNSET, "zero cells converts to unset");
	Check(Cells_To_Leptons(-5) == UNSET, "negative cells convert to unset");
	Check(Cells_To_Leptons(3) == 768, "positive cells convert to leptons");
	Check(Cells_To_Leptons(INT_MAX) == (INT_MAX / LEPTONS_PER_CELL) * LEPTONS_PER_CELL, "huge cell count avoids overflow");
	Check(Leptons_To_Cells(UNSET) == UNSET && Leptons_To_Cells(0) == UNSET, "non-positive leptons convert to unset");
	Check(Leptons_To_Cells(768) == 3, "positive leptons convert back to cells");

	Check(Resolve_Range(UNSET, UNSET) == UNSET, "both unset yields unset");
	Check(Resolve_Range(UNSET, 1024) == 1024, "type unset falls back to global");
	Check(Resolve_Range(0, 1024) == 1024, "type zero falls back to global");
	Check(Resolve_Range(512, 1024) == 512, "positive type overrides global");

	// Stock behavior when unset or guarding a cell.
	auto d = Evaluate(false, false, false, false, true, 1000, 1000, UNSET, UNSET, UNSET, UNSET);
	Check(!d.ReturnToArchive && !d.ClearTarget, "unset strict greater-than keeps target at exact stock range");
	d = Evaluate(false, false, false, false, true, 1001, 1000, UNSET, UNSET, UNSET, UNSET);
	Check(d.ReturnToArchive && d.ClearTarget, "unset returns and clears target past stock range");
	d = Evaluate(true, false, false, false, true, 2000, 1000, 512, 512, 768, 768);
	Check(d.ReturnToArchive && d.ClearTarget, "cell guard uses stock rule past range");
	d = Evaluate(true, false, false, false, false, 1000, 1000, 512, 512, 768, 768);
	Check(!d.ReturnToArchive && !d.ClearTarget, "cell guard ignores configured escort range");

	// Active guards suppress return.
	d = Evaluate(false, true, false, false, true, 5000, 1000, 256, 256, 256, 256);
	Check(!d.ReturnToArchive && !d.ClearTarget, "holding suppresses return");
	d = Evaluate(false, false, true, false, true, 5000, 1000, 256, 256, 256, 256);
	Check(!d.ReturnToArchive && !d.ClearTarget, "firing suppresses return");
	d = Evaluate(false, false, false, true, true, 5000, 1000, 256, 256, 256, 256);
	Check(!d.ReturnToArchive && !d.ClearTarget, "active nav suppresses return");

	// Target active with EscortRange set and AbandonTargetEscortRange unset: keep pursuing target.
	d = Evaluate(false, false, false, false, true, 4000, 1000, UNSET, 512, UNSET, UNSET);
	Check(!d.ReturnToArchive && !d.ClearTarget, "configured escort alone does not abandon active target");

	// Target active with AbandonTargetEscortRange: inclusive >= threshold.
	d = Evaluate(false, false, false, false, true, 1279, 1000, UNSET, 512, UNSET, 1280);
	Check(!d.ReturnToArchive && !d.ClearTarget, "target kept below abandon distance");
	d = Evaluate(false, false, false, false, true, 1280, 1000, UNSET, 512, UNSET, 1280);
	Check(d.ReturnToArchive && d.ClearTarget, "target abandoned at exact abandon distance");
	d = Evaluate(false, false, false, false, true, 1024, 1000, UNSET, 512, 768, 1280);
	Check(d.ReturnToArchive && d.ClearTarget, "per-type abandon overrides global");

	// No target with EscortRange: inclusive >= threshold.
	d = Evaluate(false, false, false, false, false, 511, 1000, UNSET, 512, UNSET, UNSET);
	Check(!d.ReturnToArchive && !d.ClearTarget, "idle escort stays below escort distance");
	d = Evaluate(false, false, false, false, false, 512, 1000, UNSET, 512, UNSET, UNSET);
	Check(d.ReturnToArchive && !d.ClearTarget, "idle escort returns at exact escort distance");
	d = Evaluate(false, false, false, false, false, 768, 1000, 1024, 512, UNSET, UNSET);
	Check(!d.ReturnToArchive && !d.ClearTarget, "per-type escort overrides smaller global");

	// No target with only AbandonTargetEscortRange set: falls back to stock follow distance.
	d = Evaluate(false, false, false, false, false, 1000, 1000, UNSET, UNSET, UNSET, 2048);
	Check(!d.ReturnToArchive && !d.ClearTarget, "idle with only abandon uses stock strict comparison");
	d = Evaluate(false, false, false, false, false, 1001, 1000, UNSET, UNSET, UNSET, 2048);
	Check(d.ReturnToArchive && !d.ClearTarget, "idle with only abandon returns past stock range");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
