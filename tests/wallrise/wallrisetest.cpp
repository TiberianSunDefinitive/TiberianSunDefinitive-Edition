/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The arithmetic of a wall section rising out of the ground.

#include "wallrisemath.h"

#include <cstdio>
#include <cstdlib>
#include <vector>


namespace {

using namespace WallRiseMath;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


/*
 * A 4 x 4 frame, rows top to bottom:
 *   . 5 . .
 *   . 5 . 7
 *   3 5 . 7
 *   3 . . .
 * Column bases 3, 2, -1, 2; top row 0.
 */
unsigned char const Frame[16] = {
	0, 5, 0, 0,
	0, 5, 0, 7,
	3, 5, 0, 7,
	3, 0, 0, 0,
};


// The same frame RLE-coded as the shape files code it: per row its byte length, then pixels, a zero and a count of clear ones.
std::vector<unsigned char> Rle_Frame(void)
{
	std::vector<unsigned char> data;
	auto row = [&data](std::vector<unsigned char> const & bytes) {
		unsigned short const len = (unsigned short)(bytes.size() + 2);
		data.push_back((unsigned char)(len & 0xFF));
		data.push_back((unsigned char)(len >> 8));
		data.insert(data.end(), bytes.begin(), bytes.end());
	};
	row({ 0, 1, 5, 0, 2 });
	row({ 0, 1, 5, 0, 1, 7 });
	row({ 3, 5, 0, 1, 7 });
	row({ 3, 0, 3 });
	return(data);
}


void Test_Progress(void)
{
	Check(Progress(0.0f) == 0.0f, "progress at the start is 0");
	Check(std::abs(Progress(465.0f) - 0.5f) < 0.001f, "progress at 465 ms is a half");
	Check(Progress(930.0f) == 1.0f && Progress(5000.0f) == 1.0f, "progress at 930 ms and beyond is 1");
	Check(Progress(-50.0f) == 0.0f, "progress before the start is 0");
}


void Test_Sink(void)
{
	Check(Sink(40, 0.0f) == 40, "a height of 40 sinks 40 at the start");
	Check(Sink(40, 0.5f) == 10, "a height of 40 sinks 10 half way");
	Check(Sink(40, 1.0f) == 0, "a risen section sinks 0");
	bool never_negative = true;
	bool never_grows = true;
	int last = Sink(40, 0.0f);
	for (int step = 0; step <= 100; step++) {
		int const sink = Sink(40, step / 100.0f);
		never_negative = never_negative && sink >= 0;
		never_grows = never_grows && sink <= last;
		last = sink;
	}
	Check(never_negative, "the sink is never negative");
	Check(never_grows, "the sink never grows as the rise goes on");
}


void Test_Shake(void)
{
	bool off = true;
	bool late = true;
	bool early = true;
	bool middle = true;
	for (int ms = 0; ms < 930; ms += 7) {
		float const p = Progress((float)ms);
		off = off && Shake((float)ms, 5u, p, false) == 0;
		int const dx = Shake((float)ms, 5u, p, true);
		if (p >= 0.85f) {
			late = late && dx == 0;
		} else if (p >= 0.5f) {
			middle = middle && std::abs(dx) <= 1;
		} else {
			early = early && std::abs(dx) <= SHAKE_PX;
		}
	}
	Check(off, "no shake with the option off");
	Check(late, "no shake from 0.85 of the rise on");
	Check(early, "at most 2 px of shake below half way");
	Check(middle, "at most 1 px of shake between 0.5 and 0.85");
	Check(Shake(10.0f, 0u, 0.1f, true) != Shake(10.0f, 1u, 0.1f, true), "two cells shake out of step");
}


void Test_Profile(void)
{
	short plain[4] = {};
	int const top = Profile_Plain(Frame, 4, 4, plain);
	Check(plain[0] == 3 && plain[1] == 2 && plain[3] == 2 && top == 0, "a plain frame's columns end on their lowest opaque row");
	Check(plain[2] == -1, "an empty column has no base");

	std::vector<unsigned char> const rle = Rle_Frame();
	short coded[4] = {};
	int const rle_top = Profile_Rle(rle.data(), 4, 4, coded);
	bool same = rle_top == top;
	for (int x = 0; x < 4; x++) {
		same = same && coded[x] == plain[x];
	}
	Check(same, "the RLE-coded frame gives the same profile");
}


void Test_Strip(void)
{
	short const profile[6] = { 4, 4, 4, 6, 6, -1 };
	int base = 0;
	int width = 0;
	Check(Strip(profile, 6, 0, 2, base, width) && base == 4 && width == 3, "a run ends where the base row changes");
	Check(Strip(profile, 6, 3, 2, base, width) && base == 6 && width == 2, "the next run has its own base");
	Check(!Strip(profile, 6, 0, 5, base, width) && width == 3, "nothing shows when the sink is past the base");
	Check(!Strip(profile, 6, 5, 0, base, width) && width == 1, "an empty column shows nothing");
}


void Test_Depth(void)
{
	Check(Depth_Offset(12, 9, true) == 12, "an RLE strip adds the sink");
	Check(Depth_Offset(12, 9, false) == 12 - 9 - 3, "a plain strip adds the sink less the rows cut and a third of them");
	Check(Depth_Offset(0, 0, false) == 0, "a standing plain strip adds nothing");
}

}


int main(void)
{
	Test_Progress();
	Test_Sink();
	Test_Shake();
	Test_Profile();
	Test_Strip();
	Test_Depth();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
