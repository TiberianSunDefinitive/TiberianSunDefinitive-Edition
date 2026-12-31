/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a vehicle follows another one (keepdistance.h): two in line, one lepton count a tick, with the cells booked as the game books them.

#include "keepdistance.h"

#include <cstdio>
#include <cstdlib>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-100s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Run
{
	int Stands = 0;			// Ticks the one behind stood after it had set out.
	int Closest = 100000;
	int Jerk = 0;			// Its largest change of speed in a tick after the first two cells.
	int Way = 0;
};

// The one ahead leaves a cell in the tick after it has reached its middle; the one behind may then set out for that cell.
Run Follow(int step, int ahead, int behind, bool keeps, int ticks, int cells = 1, int halt = 0)
{
	Run run;
	// Next to each other both set out from rest; farther apart the one behind comes up at full speed.
	int a = step * cells, b = 0, goal = 0, speed = (cells == 1) ? 0 : behind, last = speed;
	for (int tick = 0; tick < ticks; tick++) {
		bool const stands = halt != 0 && a >= halt;
		if (!stands) {
			a += ahead;
		}
		if (b == goal && a > goal + step && !(halt != 0 && goal + step >= halt)) {
			goal += step;
		}
		int want = (b < goal) ? behind : 0;
		if (want > 0 && keeps) {
			want = KeepDistance::Brake(speed, std::min(behind, speed + 1), KeepDistance::Allowed(a - b, step, stands ? 0 : ahead));
		}
		if (want == 0 && b > 0 && !stands) {
			run.Stands++;
		}
		speed = want;
		if (b > 2 * step && !stands) {
			run.Jerk = std::max(run.Jerk, std::abs(want - last));
		}
		last = want;
		b += want;
		if (b >= goal && a > goal + step && !(halt != 0 && goal + step >= halt)) {
			goal += step;		// What is left of its step is driven on into the next cell.
		}
		b = std::min(b, goal);
		run.Closest = std::min(run.Closest, a - b);
	}
	run.Way = b;
	return(run);
}

}


int main(void)
{
	bool stands = true, smooth = true, apart = true, keeps_up = true, stopped = true;
	auto fails = [](bool & all, bool now, char const * what, int step, int cells, int ahead, int behind, Run const & run) {
		if (!now && all) {
			std::printf("   first %s: step %d, %d apart, speeds %d and %d: stood %d, closest %d, jerk %d, way %d\n", what, step, cells, ahead, behind, run.Stands, run.Closest, run.Jerk, run.Way);
		}
		all = all && now;
	};
	for (int step : { 256, 362 }) {
		for (int cells : { 1, 3 }) {
			for (int ahead = 2; ahead <= 30; ahead++) {
				for (int behind = ahead; behind <= 40; behind++) {
					Run const is = Follow(step, ahead, behind, true, 3000, cells);
					Run const was = Follow(step, ahead, behind, false, 3000, cells);
					fails(stands, is.Stands == 0, "stand", step, cells, ahead, behind, is);
					fails(smooth, is.Jerk <= 1 + behind / 5, "lurch", step, cells, ahead, behind, is);
					fails(apart, is.Closest >= step - 1, "too near", step, cells, ahead, behind, is);
					// No faster than the one ahead, it cannot make up what it lost when it set out.
					fails(keeps_up, behind == ahead || is.Way >= std::min(was.Way, step * cells + ahead * 3000 - step - 2 * KeepDistance::SLACK), "left behind", step, cells, ahead, behind, is);
					Run const halt = Follow(step, ahead, behind, true, 6000, cells, step * 9);
					fails(stopped, halt.Way == step * 8, "short of its cell", step, cells, ahead, behind, halt);
				}
			}
		}
	}
	Check(stands, "behind a slower one it never stands");
	Check(smooth, "and never lurches");
	Check(apart, "and is never nearer than a step");
	Check(keeps_up, "it stays close behind, or gets as far as one that runs up and stops");
	Check(stopped, "behind one that stops it still reaches the cell it has booked");

	bool moves = true;
	for (int gap = 0; gap < 2000; gap++) {
		for (int ahead = 0; ahead <= 40; ahead++) {
			moves = moves && KeepDistance::Allowed(gap, 256, ahead) >= 1 && KeepDistance::Allowed(gap, 362, ahead) >= 1;
		}
	}
	Check(moves, "it may always move on");
	Check(KeepDistance::Brake(1, 1, 1) == 1 && KeepDistance::Brake(20, 21, 3) == 16 && KeepDistance::Brake(4, 5, 9) == 5 && KeepDistance::Brake(3, 4, 2) == 2, "it brakes over several ticks and is never made faster");
	std::printf("%d failure(s)\n", Failures);
	return(Failures ? 1 : 0);
}
