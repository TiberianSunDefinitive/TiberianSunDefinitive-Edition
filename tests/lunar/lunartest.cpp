/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The moon phase's pure logic (lunar.h).

#include "lunar.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.001f);
}

int main()
{
	using namespace Lunar;

	int const day = 45 * 60 * 15;
	Check(Night_Number(0, day) == 0, "the first noon is night 0");
	Check(Night_Number(-day / 3, day) == 0, "a noon shortly before frame 0 still counts as night 0");
	Check(Night_Number(day - 7, day) == 1, "the next noon is night 1");
	Check(Night_Number(5 * day + 11, day) == 5, "five days on is night 5");
	Check(Night_Number(-day, day) == -1, "a noon a day before frame 0 is night -1");
	Check(Night_Number(123, 0) == 123, "a zero day length is taken as one frame");

	bool steps = true;
	for (int n = -20; n < 20; n++) {
		if (Phase_Of_Night(n + 1, 3) != (Phase_Of_Night(n, 3) + 1) % CYCLE_NIGHTS) {
			steps = false;
		}
		if (Phase_Of_Night(n, 3) < 0 || Phase_Of_Night(n, 3) >= CYCLE_NIGHTS) {
			steps = false;
		}
	}
	Check(steps, "each night is the next phase, negative nights included");
	Check(Phase_Of_Night(0, 0) == PHASE_NEW && Phase_Of_Night(0, 4) == PHASE_FULL, "the offset picks the first night's phase");
	Check(Phase_Of_Night(0, 0xFFFFFFFFu) == static_cast<int>(0xFFFFFFFFu % CYCLE_NIGHTS), "a large offset wraps");

	Check(Lit(PHASE_NEW) == 0.0f, "a new moon is dark");
	Check(Lit(PHASE_FULL) == 1.0f, "a full moon is fully lit");
	Check(Near(Lit(PHASE_FIRST_QUARTER), 0.5f) && Near(Lit(PHASE_LAST_QUARTER), 0.5f), "the quarters are half lit");
	Check(Lit(PHASE_WAXING_CRESCENT) < Lit(PHASE_FIRST_QUARTER) && Lit(PHASE_FIRST_QUARTER) < Lit(PHASE_WAXING_GIBBOUS), "the moon waxes to full");
	Check(Near(Lit(PHASE_WAXING_GIBBOUS), Lit(PHASE_WANING_GIBBOUS)), "waxing and waning are symmetric");
	Check(Waxing(PHASE_WAXING_CRESCENT) && Waxing(PHASE_WAXING_GIBBOUS) && !Waxing(PHASE_NEW) && !Waxing(PHASE_FULL) && !Waxing(PHASE_LAST_QUARTER), "waxing is new to full");

	Check(Near(Night_Light(0.0f), 0.75f) && Near(Night_Light(1.0f), 1.20f), "night light runs 300 to 480 permille of the fixed 400");
	Check(Night_Light(0.5f) > 0.95f && Night_Light(0.5f) < 1.0f, "a quarter moon night is close to the old fixed night");
	Check(Key(0.0f) < Key(0.5f) && Key(0.5f) < Key(1.0f), "the moon's shading grows with its light");

	float full[3];
	float dark[3];
	Tint(1.0f, full);
	Tint(0.0f, dark);
	float const lf = 0.299f * full[0] + 0.587f * full[1] + 0.114f * full[2];
	float const ld = 0.299f * dark[0] + 0.587f * dark[1] + 0.114f * dark[2];
	Check(Near(lf, 1.0f) && Near(ld, 1.0f), "the moon's tint keeps luma 1");
	Check(full[2] / full[0] < dark[2] / dark[0], "a new moon night is bluer than a full moon night");
	Check(full[0] > 1.0f && full[2] < 1.0f, "a full moon is more silver than the table's night colour");

	bool names = true;
	for (int p = 0; p < CYCLE_NIGHTS; p++) {
		for (int q = p + 1; q < CYCLE_NIGHTS; q++) {
			if (std::strcmp(Name(p), Name(q)) == 0) {
				names = false;
			}
		}
	}
	Check(names, "every phase has its own name");
	Check(std::strcmp(Name(-1), Name(PHASE_WANING_CRESCENT)) == 0 && std::strcmp(Name(CYCLE_NIGHTS), Name(PHASE_NEW)) == 0, "phase numbers wrap");

	// The night accuracy penalty (simulation, integer only).
	static_assert(Night_Accuracy_Permille(PHASE_FIRST_QUARTER) == 1000, "quarter moon keeps the old penalty");
	static_assert(Night_Penalty(1024, PHASE_NEW) == 1280 && Night_Penalty(1024, PHASE_FULL) == 768, "compile-time ends");
	Check(LIGHT_MODEL == 3, "the moon's accuracy rule is light model 3");
	Check(!Scales_Accuracy(0) && !Scales_Accuracy(1) && !Scales_Accuracy(2), "light models 0, 1 and 2 (older saves) keep the old penalty");
	Check(Scales_Accuracy(3) && Scales_Accuracy(4), "light model 3 and later scale it by the moon");

	bool lit_table = true;
	for (int p = 0; p < CYCLE_NIGHTS; p++) {
		int const rounded = static_cast<int>(Lit(p) * 1000.0f + 0.5f);
		if (Lit_Permille(p) != rounded) {
			lit_table = false;
		}
	}
	Check(lit_table, "the integer lit table is the rounded lit share");
	Check(Lit_Permille(-1) == Lit_Permille(PHASE_WANING_CRESCENT) && Lit_Permille(CYCLE_NIGHTS) == Lit_Permille(PHASE_NEW), "the lit table wraps");

	int const want[CYCLE_NIGHTS] = { 1250, 1177, 1000, 823, 750, 823, 1000, 1177 };
	bool scale = true;
	int sum = 0;
	for (int p = 0; p < CYCLE_NIGHTS; p++) {
		if (Night_Accuracy_Permille(p) != want[p]) {
			scale = false;
		}
		sum += Night_Accuracy_Permille(p);
	}
	Check(scale, "penalty 1250 new, 1177 crescent, 1000 quarter, 823 gibbous, 750 full");
	Check(sum == 1000 * CYCLE_NIGHTS, "over a whole cycle the penalty averages the old one");

	bool quarters = true;
	bool ordered = true;
	bool bounded = true;
	for (int d = -5; d <= 1024; d++) {
		int const plain = (d > 0) ? d : 0;
		if (Night_Penalty(d, PHASE_FIRST_QUARTER) != plain || Night_Penalty(d, PHASE_LAST_QUARTER) != plain) {
			quarters = false;
		}
		if (!(Night_Penalty(d, PHASE_FULL) <= Night_Penalty(d, PHASE_WAXING_GIBBOUS) && Night_Penalty(d, PHASE_WAXING_GIBBOUS) <= Night_Penalty(d, PHASE_FIRST_QUARTER)
			&& Night_Penalty(d, PHASE_FIRST_QUARTER) <= Night_Penalty(d, PHASE_WAXING_CRESCENT) && Night_Penalty(d, PHASE_WAXING_CRESCENT) <= Night_Penalty(d, PHASE_NEW))) {
			ordered = false;
		}
		for (int p = 0; p < CYCLE_NIGHTS; p++) {
			int const v = Night_Penalty(d, p);
			long long const ref = (d > 0) ? (static_cast<long long>(d) * want[p]) / 1000 : 0;
			if (v < 0 || v > 1280 || v != ref || v != Night_Penalty(d, p + CYCLE_NIGHTS)) {
				bounded = false;
			}
		}
	}
	Check(quarters, "at the quarters the penalty's darkness is exactly 26.12.1's");
	Check(ordered, "the darker the moon, the larger the penalty, at every darkness");
	Check(bounded, "the penalty's darkness is 0..1280 and matches a 64-bit reference");
	Check(Night_Penalty(0, PHASE_NEW) == 0 && Night_Penalty(0, PHASE_FULL) == 0, "no penalty by day whatever the moon");

	// The night accuracy maths of bullet.cpp at full night with the default rules (P = 100, N = 256).
	int const f_new = (Night_Penalty(1024, PHASE_NEW) * 100) / 100;
	int const f_quarter = (Night_Penalty(1024, PHASE_FIRST_QUARTER) * 100) / 100;
	int const f_full = (Night_Penalty(1024, PHASE_FULL) * 100) / 100;
	Check((200 * f_new) / 1024 == 250 && (200 * f_quarter) / 1024 == 200 && (200 * f_full) / 1024 == 150, "instant-hit miss chance 25% new, 20% quarter, 15% full");
	Check((256 * f_new) / 1024 == 320 && (256 * f_quarter) / 1024 == 256 && (256 * f_full) / 1024 == 192, "arcing scatter 320, 256 and 192 leptons");

	// The phase sequence is a pure integer function of the night number and the seed's offset.
	bool same = true;
	for (int n = 0; n < 64; n++) {
		for (unsigned off = 0; off < 16; off++) {
			if (Phase_Of_Night(n, off) != static_cast<int>((static_cast<unsigned>(n) + off) % CYCLE_NIGHTS)) {
				same = false;
			}
		}
	}
	Check(same, "phase = (night + offset) mod 8 for non-negative nights");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
