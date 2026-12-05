/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Depth of upright effect quads against sprites (cfxdepth.h).

#include "cfxdepth.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A laser fence beam 10 rows over its foot at row 100, its depth offset as shaderfx.cpp Depth() gives it (bias 6), and the
// key of the beam's quad at a row below the beam, without and with the upright slope.
constexpr float FOOT = 100.0f;
constexpr float HEIGHT = 10.0f;
constexpr float ANCHOR_ROW = FOOT - HEIGHT;
constexpr float ANCHOR_OFFSET = -HEIGHT - 6.0f;

float Flat_Key(float row)
{
	return CfxDepth::Quad_Key(row, ANCHOR_OFFSET);
}

float Upright_Key(float row)
{
	return CfxDepth::Quad_Key(row, ANCHOR_OFFSET + CfxDepth::Upright_Offset(row - ANCHOR_ROW));
}

} // namespace


int main()
{
	// A unit standing in the next cell south (foot 12 rows lower), a pixel 8 rows above its foot.
	float const unit_foot = FOOT + 12.0f;
	float const row = unit_foot - 8.0f;
	float const unit = CfxDepth::Upright(unit_foot, row);
	Check(Flat_Key(row) < unit, "ground slope: the glow under the beam is nearer than a unit south of it (the fault)");
	Check(Upright_Key(row) > unit, "upright slope: that unit stands in front of the glow");

	// Two cells south, its feet: still in front.
	float const far_foot = FOOT + 24.0f;
	Check(Upright_Key(far_foot - 2.0f) > CfxDepth::Upright(far_foot, far_foot - 2.0f), "upright slope: a unit two cells south stands in front");

	// The beam itself still stands in front of a building behind it (foot 5 rows north) at the beam's row.
	float const back_foot = FOOT - 5.0f;
	Check(Upright_Key(ANCHOR_ROW) < CfxDepth::Upright(back_foot, ANCHOR_ROW), "upright slope: the beam is drawn over a structure behind it");

	// At the anchor nothing changes.
	Check(Upright_Key(ANCHOR_ROW) == Flat_Key(ANCHOR_ROW), "the anchor row keeps the caller's depth");

	// Upright keys step a third of a unit nearer per row up from the anchor, as an upright sprite's do.
	bool same = true;
	for (float r = ANCHOR_ROW - 20.0f; r <= ANCHOR_ROW + 20.0f; r += 1.0f) {
		float const want = Flat_Key(ANCHOR_ROW) + (CfxDepth::Upright(FOOT, r) - CfxDepth::Upright(FOOT, ANCHOR_ROW));
		float const got = Upright_Key(r);
		same = same && got - want < 0.02f && want - got < 0.02f;
	}
	Check(same, "upright keys follow an upright sprite's slope through the anchor");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
