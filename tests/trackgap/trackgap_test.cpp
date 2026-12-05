/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ground marks along a path that bridges undrawn ticks (trackgap.h).

#include "trackgap.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

constexpr float SPACING = 36.0f;

// Total marks a unit moving speed leptons a tick for ticks ticks leaves when every draw-th tick is drawn.
int Marks_Over(float speed, int ticks, int draw)
{
	float carry = 0.0f;
	int marks = 0;
	int seen = 0;
	for (int frame = draw; frame <= ticks; frame += draw) {
		int const gap = frame - seen;
		carry = TrackGap::Lay_Marks(carry, speed * static_cast<float>(gap), SPACING, [&](float) { marks++; });
		seen = frame;
	}
	return marks;
}

} // namespace


int main()
{
	// A paced draw runs up to four ticks undrawn: the track still continues; a long stall starts it again.
	Check(TrackGap::Bridged(10, 11, 8) && TrackGap::Bridged(10, 14, 8), "one to four undrawn ticks are bridged");
	Check(!TrackGap::Bridged(10, 19, 8) && !TrackGap::Bridged(10, 10, 8), "a stall past the limit, or the same tick, is not");

	// The fault: a track that only continued on consecutive ticks left no mark at all when every second tick was drawn.
	int const every = Marks_Over(6.0f, 240, 1);
	int const second = Marks_Over(6.0f, 240, 2);
	int const fourth = Marks_Over(6.0f, 240, 4);
	std::printf("  marks over 240 ticks at 6 leptons a tick: every tick %d, every second %d, every fourth %d\n", every, second, fourth);
	Check(every == 40, "drawn every tick: one mark every 36 leptons");
	Check(second == every && fourth == every, "drawn every second or fourth tick: the same marks");

	// Marks fall at their own distance along the path, not all at its end.
	std::vector<float> at;
	float const carry = TrackGap::Lay_Marks(30.0f, 80.0f, SPACING, [&](float d) { at.push_back(d); });
	Check(at.size() == 3 && at[0] == 6.0f && at[1] == 42.0f && at[2] == 78.0f, "a path of 80 after a carry of 30 marks at 6, 42 and 78");
	Check(carry == 2.0f, "and carries 2 to the next path");

	// A carry left over from a stretch where no mark could be laid never makes a pile of marks at the start.
	int pile = 0;
	TrackGap::Lay_Marks(500.0f, 10.0f, SPACING, [&](float d) { pile += d <= 0.0f ? 1 : 0; });
	Check(pile == 0, "an old carry larger than the spacing lays no marks at the path's start");

	// Each mark is dated to the tick it was made in.
	Check(TrackGap::Mark_Tick(100, 4, 0.0f, 24.0f) == 96 && TrackGap::Mark_Tick(100, 4, 24.0f, 24.0f) == 100, "path ends date to the first and last tick");
	Check(TrackGap::Mark_Tick(100, 4, 12.0f, 24.0f) == 98, "the middle of the path dates to the middle tick");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
