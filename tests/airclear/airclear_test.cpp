/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Aircraft over structures (airclear.h): the lift over tall footprints and the depth against the shared z-shape.

#include "airclear.h"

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

using namespace AirClear;

int const FLIGHT_PX = 69;	// FlightLevel=600 leptons.

// BUILDNGZ.SHP after the -39 load bias, centre column: 65 at its top row falling to 1 at row 192 of 197 (decoded
// 2026-12-13); the tip, row 196, is the footprint's front corner.
int ZShape_Centre_Byte(int rows_above_tip)
{
	if (rows_above_tip < 0 || rows_above_tip > 196) {
		return 0;
	}
	return (rows_above_tip + 1) / 3;
}

// A structure body pixel's nearness as the CPU and GPU key it: base row less z adjust, plus the z-shape byte.
int Body_Nearness(int bottom_row, int front_row, int zadjust, int row)
{
	return bottom_row - 1 - zadjust + ZShape_Centre_Byte(front_row - row);
}

// An aircraft pixel's nearness at its least: the stepped key of its image bottom, taken no lower than its centre
// less the voxel margin.
int Aircraft_Nearness(int ref_row, int adjust)
{
	return ref_row - DEPTH_MARGIN - 1 - adjust;
}

void Test_Distance(void)
{
	Check(Footprint_Distance(300, 300, 256, 256, 1024, 768) == 0, "distance: inside the footprint is 0");
	Check(Footprint_Distance(100, 300, 256, 256, 1024, 768) == 156, "distance: west of it is the X gap");
	Check(Footprint_Distance(300, 900, 256, 256, 1024, 768) == 132, "distance: south of it is the Y gap");
	Check(Footprint_Distance(1024 + 30, 768 + 40, 256, 256, 1024, 768) == 50, "distance: off a corner is the diagonal");
}

void Test_Ramp(void)
{
	Check(Ramp_Weight(0, 512) == 1.0f, "ramp: full on the footprint");
	Check(Ramp_Weight(512, 512) == 0.0f && Ramp_Weight(900, 512) == 0.0f, "ramp: nothing at and past its end");
	bool falls = true;
	for (int d = 1; d <= 512; d++) {
		falls = falls && Ramp_Weight(d, 512) <= Ramp_Weight(d - 1, 512);
	}
	Check(falls, "ramp: never rises with distance");
	Check(Ramp_Weight(256, 512) == 0.5f, "ramp: half way is half");
}

void Test_Lift(void)
{
	int const ground = 0;
	int const at = ground + FLIGHT_PX;
	Check(Lift_For(at, FLIGHT_PX, FLIGHT_PX, 40, 0) == 0, "lift: none over a structure lower than the flight");
	int const tall = 110;	// a skyscraper's art top
	int const over = Lift_For(at, FLIGHT_PX, FLIGHT_PX, tall, 0);
	Check(at + over == tall + CLEARANCE_PX, "lift: over a tall footprint it clears the art top");
	Check(Lift_For(at, FLIGHT_PX, FLIGHT_PX, tall, RAMP_MAX_LEPTONS) == 0, "lift: none past the ramp");
	Check(Lift_For(ground, 0, FLIGHT_PX, tall, 0) == 0, "lift: none for a landed aircraft");
	Check(Lift_For(ground + 20, 20, FLIGHT_PX, tall, 0) < over, "lift: smaller low down (landing, starting)");
	int prev = over;
	int largest_step = 0;
	for (int d = 8; d <= RAMP_MAX_LEPTONS; d += 8) {
		int const l = Lift_For(at, FLIGHT_PX, FLIGHT_PX, tall, d);
		largest_step = std::max(largest_step, prev - l);
		prev = l;
	}
	Check(prev == 0 && largest_step <= 3, "lift: falls smoothly over the ramp (<= 3 px per 8 leptons)");
	Check(Lift_For(at, FLIGHT_PX, FLIGHT_PX, 900, 0) == LIFT_MAX_PX, "lift: capped");
	// The visible height never falls while an aircraft climbs to its flight level beside a tall structure.
	int last = -1;
	bool climbs = true;
	for (int h = 0; h <= FLIGHT_PX; h++) {
		int const v = h + Lift_For(h, h, FLIGHT_PX, tall, 0);
		climbs = climbs && v >= last;
		last = v;
	}
	Check(climbs, "lift: drawn height rises with the real one");
}

void Test_Must_Win(void)
{
	Check(Must_Win(80, 60, 1000, 2000), "win: higher than the art top");
	Check(!Must_Win(60, 80, 1000, 2000), "win: not behind a taller structure");
	Check(Must_Win(60, 80, 2100, 2000), "win: in front of the front corner, whatever its height");
}

// An aircraft at the flight level over a 3x3 structure's footprint, its art overlapping the aircraft's image.
void Test_Depth(void)
{
	int const front = 500;			// the front corner's row
	int const bottom = 504;			// the image's bottom row
	int const zadjust = 0;
	int const ground = front - 30;	// the aircraft's ground row, a little behind the front corner
	int const ref = ground - FLIGHT_PX;
	int const own = -FLIGHT_PX;		// TechnoClass::Get_Z_Adjust: less its height in pixels

	int worst_old = -1000000;
	int body_max = -1000000;
	for (int row = ref - BOX_UP; row <= ref + BOX_DOWN; row++) {
		int const body = Body_Nearness(bottom, front, zadjust, row);
		body_max = std::max(body_max, body);
		worst_old = std::max(worst_old, body - (ref + 15 - own));
	}
	Check(worst_old > 0, "depth: before, the template body was nearer than the aircraft (the fault)");

	int const bound = Structure_Nearness(bottom, front, zadjust, ref - BOX_UP);
	Check(bound >= body_max, "depth: the bound covers every body pixel over the box");
	Pass pass;
	pass.Clamp = Clamp_For(ref, bound);
	int const adjust = Adjust(pass, own);
	Check(Aircraft_Nearness(ref, adjust) > body_max, "depth: after, the aircraft is nearer than every body pixel");

	// An art bottom above the front corner (a wide, open footprint) still keeps the bound.
	int const bound2 = Structure_Nearness(front - 20, front, zadjust, ref - BOX_UP);
	bool covers = true;
	for (int row = ref - BOX_UP; row <= ref + BOX_DOWN; row++) {
		covers = covers && bound2 >= Body_Nearness(front - 20, front, zadjust, row);
	}
	Check(covers, "depth: bound holds with the image bottom above the front corner");

	// A taller structure wholly in front: the guard keeps even the aircraft's nearest pixel behind its whole body,
	// though a lower structure's clamp asks for more.
	int const tall_bottom = ref + 200;
	int body_min = 1000000;
	for (int row = ref - BOX_UP; row <= ref + BOX_DOWN; row++) {
		body_min = std::min(body_min, Body_Nearness(tall_bottom, tall_bottom - 4, zadjust, row));
	}
	Pass guarded;
	guarded.Clamp = std::max(Clamp_For(ref, bound), Guard_For(ref, tall_bottom, zadjust));
	int const kept = Adjust(guarded, own);
	Check(ref + DEPTH_MARGIN - kept < body_min, "depth: a taller structure in front still covers the aircraft");
}

void Test_Structure_Visible(void)
{
	Check(Structure_Visible(false, false, false, false, false), "visible: seen uncloaked structure");
	Check(!Structure_Visible(false, false, false, false, true), "visible: cloaked enemy structure is skipped");
	Check(!Structure_Visible(false, true, false, false, false), "visible: shrouded structure is skipped");
	Check(!Structure_Visible(false, true, true, true, false), "visible: shrouded pre-placed fog snapshot is skipped");
	Check(!Structure_Visible(false, false, true, false, false), "visible: unseen structure built under fog is skipped");
	Check(Structure_Visible(false, false, true, true, false), "visible: remembered fogged snapshot is kept");
	Check(Structure_Visible(false, false, true, true, true), "visible: remembered fogged snapshot ignores later cloak");
	Check(Structure_Visible(true, true, true, false, true), "visible: full-map debug view shows all");
}

void Test_Scope(void)
{
	Check(Scoped_Adjust(-69) == -69, "scope: no change outside a draw");
	{
		Pause idle_pause;
		Check(idle_pause.Lift == 0, "scope: pause outside a draw reports zero lift");
	}
	Pass pass;
	pass.Lift = 30;
	{
		Scope scope(pass);
		Check(Scoped_Adjust(-69) == -99, "scope: a lifted image keys at its own ground row");
		pass.Clamp = -150;
		{
			Scope clamp_scope(pass);
			{
				Pause pause;
				Check(pause.Lift == 30 && Scoped_Adjust(-69) == -69, "scope: pause suspends adjust and reports lift for cargo shadow");
			}
			Check(Scoped_Adjust(-69) == -150, "scope: restored after cargo shadow pause");
		}
	}
	Check(Scoped_Adjust(-69) == -69, "scope: closed after the draw");
	{
		Scope scope(pass);
		Check(Scoped_Adjust(-69) == -150, "scope: the clamp wins when nearer");
	}
}

}

int main(void)
{
	Test_Distance();
	Test_Ramp();
	Test_Lift();
	Test_Must_Win();
	Test_Depth();
	Test_Structure_Visible();
	Test_Scope();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
