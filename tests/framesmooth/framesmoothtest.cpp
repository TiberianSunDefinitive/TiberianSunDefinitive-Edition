/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Draw-time frame smoothing: blend factor, next stage, walk phase from distance and the sidecar pack lookup.

#include "framesmooth.h"

#include <cmath>
#include <cstdio>
#include <cstring>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.005f);
}


void Put16(std::vector<unsigned char> & v, int value)
{
	v.push_back((unsigned char)(value & 255));
	v.push_back((unsigned char)(value >> 8));
}


std::vector<unsigned char> Pack_Bytes(char const * name, int sim, int sub, int first)
{
	std::vector<unsigned char> v = { 'O', 'T', 'S', 'F' };
	Put16(v, 1);
	Put16(v, 1);
	char field[16] = {};
	std::strncpy(field, name, 15);
	v.insert(v.end(), field, field + 16);
	Put16(v, sim);
	Put16(v, sub);
	Put16(v, first);
	Put16(v, 0);
	return(v);
}

}


int main()
{
	using namespace FrameSmooth;

	// Blend factor: the timer counts rate - 1 down to 0, alpha is the position inside the tick.
	Check(Near(Blend_Share(4, 3, 0.0f, false), 0.0f), "first tick of a 4-tick stage starts at 0");
	Check(Near(Blend_Share(4, 3, 1.0f, false), 0.25f), "end of the first tick is a quarter");
	Check(Near(Blend_Share(4, 0, 1.0f, false), 1.0f), "end of the last tick reaches 1");
	Check(Near(Blend_Share(4, 1, 0.5f, false), 0.625f), "mid third tick");
	Check(Near(Blend_Share(1, 0, 0.5f, false), 0.5f), "one-tick stage follows alpha");
	Check(Near(Blend_Share(4, 1, 0.5f, true), 0.75f), "disabled takes no render phase");
	Check(Near(Blend_Share(4, 0, 1.0f, false, 0.5f), 0.5f), "strength scales the share");
	Check(Blend_Share(0, 0, 1.0f, false) == 0.0f, "no rate, no blend");
	Check(Blend_Share(4, 9, 1.0f, false) <= 1.0f && Blend_Share(4, -3, 1.0f, false) <= 1.0f, "out-of-range timer stays in 0..1");
	float const q = Blend_Share(7, 2, 0.37f, false);
	Check(std::fabs(q * 255.0f - std::round(q * 255.0f)) < 1e-3f, "share is a whole 8-bit step");

	// Next stage.
	Check(Next_Stage(3, 1, 10, 0, 10, false, false) == 4, "plain step");
	Check(Next_Stage(9, 1, 10, 0, 10, false, false) == -1, "last stage of a one-shot has no next");
	Check(Next_Stage(9, 1, 10, 2, 10, false, true) == 2, "looping animation wraps to the loop start");
	Check(Next_Stage(0, -1, 10, 0, 10, false, false) == -1, "reverse past the start ends");
	Check(Next_Stage(9, 1, 10, 0, 10, true, false) == 8, "ping-pong turns at the end");
	Check(Next_Stage(0, -1, 10, 0, 10, true, false) == 1, "ping-pong turns at the start");

	// Which animations are soft.
	Check(Is_Soft_Anim("smokey2") && Is_Soft_Anim("STEAMPUF"), "smoke and steam are soft");
	Check(!Is_Soft_Anim("EXPLOSML") && !Is_Soft_Anim("GARADR_A") && !Is_Soft_Anim("SMOKE") && !Is_Soft_Anim(nullptr), "explosions, dishes and unknown names are not");

	// Walk phase.
	Check(Walk_Frame(0.0f, 6) == 0 && Walk_Frame(0.5f, 6) == 3 && Walk_Frame(0.9999f, 6) == 5 && Walk_Frame(2.0f, 6) == 5, "frame from cycle fraction");
	Check(Walk_Frame(0.7f, 1) == 0, "single frame cycle");

	WalkTrack t;
	Walk_Advance(t, 0.0, 2);
	Check(Near(Walk_Fraction(t, 0.4f), 0.4f), "before a stride is known the time fraction is used");
	for (int stage = 3; stage < 6; stage++) {
		Walk_Advance(t, 40.0, stage);
	}
	Walk_Advance(t, 40.0, 0);
	Check(t.Stride == 0.0, "the partial cycle seen first is not taken for a stride");
	for (int stage = 1; stage < 4; stage++) {
		Walk_Advance(t, 40.0, stage);
	}
	Walk_Advance(t, 40.0, 0);
	Check(std::fabs(t.Stride - 160.0) < 1e-6, "stride measured at the second wrap");
	Check(Near(Walk_Fraction(t, 0.9f), 0.0f), "the cycle restarts at the wrap");
	Walk_Advance(t, 40.0, 0);
	Check(Near(Walk_Fraction(t, 0.0f), 0.25f), "a quarter of the stride is a quarter of the cycle");
	Check(Walk_Frame(Walk_Fraction(t, 0.0f), 6) == 1, "which draws the second frame of six");
	Walk_Advance(t, 400.0, 0);
	Check(Walk_Fraction(t, 0.0f) < 1.0f, "overrun holds on the last frame");
	WalkTrack s = t;
	Walk_Advance(s, 0.0, 1);
	float const held = Walk_Fraction(s, 0.0f);
	Walk_Advance(s, 0.0, 2);
	Check(Walk_Fraction(s, 0.0f) == held, "a standing soldier does not advance with the simulation's stage");
	Walk_Advance(t, -50.0, 0);
	Check(Walk_Fraction(t, 0.0f) >= 0.0f, "negative distance is ignored");

	// Sidecar pack.
	FramePack pack;
	Check(!pack.Parse(nullptr, 0), "no data is no pack");
	std::vector<unsigned char> good = Pack_Bytes("SMOKEY", 11, 2, 40);
	Check(pack.Parse(good.data(), good.size()) && !pack.Empty(), "well-formed pack parses");
	Check(pack.Lookup("smokey", 3, 0.0f) == -1, "fraction 0 is the stock frame");
	Check(pack.Lookup("SMOKEY", 3, 0.4f) == 40 + 3 * 2, "first in-between of stage 3");
	Check(pack.Lookup("SMOKEY", 3, 0.7f) == 40 + 3 * 2 + 1, "second in-between of stage 3");
	Check(pack.Lookup("SMOKEY", 11, 0.5f) == -1 && pack.Lookup("FIRE1", 3, 0.5f) == -1, "stage past the sheet and unlisted names give no frame");
	std::vector<unsigned char> bad = good;
	bad.pop_back();
	Check(!pack.Parse(bad.data(), bad.size()) && pack.Empty(), "truncated pack is refused and leaves nothing");
	bad = good;
	bad[0] = 'X';
	Check(!pack.Parse(bad.data(), bad.size()), "wrong magic is refused");
	Check(!pack.Load_File("no such file.otsf") && pack.Empty(), "missing file leaves the pack empty");
	Check(Extra_Frame("SMOKEY", 3, 0.5f) == -1, "no pack is loaded by default, so the hook gives the stock frame");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
