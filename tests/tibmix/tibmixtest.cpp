/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a refinery or silo shows its Tiberium mix: pip split, fill look and fill remap.

#include "tibmix.h"

#include <cstdio>
#include <cstring>


namespace {

using namespace TibMix;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Split_Pips(void)
{
	int blue = -1;
	int green = -1;
	Split_Pips(5, 60, 0, blue, green);
	Check(blue == 0 && green == 5, "all green fills every pip green");
	Split_Pips(5, 0, 60, blue, green);
	Check(blue == 5 && green == 0, "all blue fills every pip blue");
	Split_Pips(4, 30, 30, blue, green);
	Check(blue == 2 && green == 2, "half and half splits the pips evenly");
	Split_Pips(5, 40, 20, blue, green);
	Check(blue == 2 && green == 3, "a third blue of five pips rounds to two blue");
	Split_Pips(3, 0, 0, blue, green);
	Check(blue == 0 && green == 3, "an empty store gives no blue pips");
	Split_Pips(0, 10, 50, blue, green);
	Check(blue == 0 && green == 0, "no pips stays no pips");

	bool sums = true;
	bool monotonic = true;
	for (int pips = 0; pips <= 10; pips++) {
		int last = 0;
		for (int other = 0; other <= 80; other++) {
			Split_Pips(pips, 80 - other, other, blue, green);
			if (blue + green != pips || blue < 0 || green < 0) sums = false;
			if (blue < last) monotonic = false;
			last = blue;
		}
	}
	Check(sums, "blue and green pips always add up to the stock pip count");
	Check(monotonic, "blue pips never fall as the blue share rises");

	Split_Pips(5, 2000000000, 2000000000, blue, green);
	Check(blue + green == 5, "large amounts do not overflow");
}


void Test_Fill_Look(void)
{
	Check(Fill_Look(0, 0) == LOOK_GREEN, "an empty silo looks green");
	Check(Fill_Look(60, 0) == LOOK_GREEN, "a green silo looks green");
	Check(Fill_Look(41, 19) == LOOK_GREEN, "under a third blue looks green");
	Check(Fill_Look(40, 20) == LOOK_MIXED, "exactly a third blue looks mixed");
	Check(Fill_Look(30, 30) == LOOK_MIXED, "half blue looks mixed");
	Check(Fill_Look(20, 40) == LOOK_MIXED, "exactly two thirds blue looks mixed");
	Check(Fill_Look(19, 41) == LOOK_BLUE, "over two thirds blue looks blue");
	Check(Fill_Look(0, 60) == LOOK_BLUE, "a blue silo looks blue");
}


void Test_Fill_Remap(void)
{
	unsigned char table[256];
	Build_Fill_Remap(LOOK_GREEN, table);
	bool identity = true;
	for (int i = 0; i < 256; i++) {
		if (table[i] != i) identity = false;
	}
	Check(identity, "the green look leaves every index alone");

	Build_Fill_Remap(LOOK_BLUE, table);
	bool outside = true;
	bool inside = true;
	for (int i = 0; i < 256; i++) {
		bool const crystal = i >= FILL_FIRST && i <= FILL_LAST;
		if (!crystal && table[i] != i) outside = false;
		if (crystal && (table[i] < 192 || table[i] > 199)) inside = false;
	}
	Check(outside, "the blue look touches only the crystal indices 168 to 175");
	Check(inside, "the blue look sends every crystal index to the blue ramp 192 to 199");

	bool ordered = true;
	for (int i = FILL_FIRST + 1; i <= FILL_LAST; i++) {
		if (table[i] < table[i - 1]) ordered = false;
	}
	Check(ordered, "the blue ramp keeps the crystals' light to dark order");

	Build_Fill_Remap(LOOK_MIXED, table);
	int changed = 0;
	for (int i = FILL_FIRST; i <= FILL_LAST; i++) {
		if (table[i] != i) changed++;
	}
	Check(changed == 4 && table[168] != 168 && table[169] == 169, "the mixed look turns every second crystal index blue");
}

}

void Test_Silo_Steadiness()
{
	using namespace TibMix;
	Check(Hold_Share(0.30f, 0.33f) == 0.30f && Hold_Share(0.30f, 0.36f) == 0.36f, "a blue share within the band keeps the share shown");

	// A share jittering near the one third limit must not flip the look every step.
	float shown = 0.30f;
	int blue = Target_Blue(shown, 0);
	int flips = 0;
	float const jitter[] = { 0.32f, 0.30f, 0.33f, 0.31f, 0.33f, 0.32f };
	for (float share : jitter) {
		shown = Hold_Share(shown, share);
		int const next = Target_Blue(shown, blue);
		if (next != blue) flips++;
		blue = next;
	}
	Check(blue == 0 && flips == 0, "a share jittering just over a third stays green");
	Check(Target_Blue(0.40f, 0) == FILL_COUNT / 2 && Target_Blue(0.31f, FILL_COUNT / 2) == FILL_COUNT / 2, "mixed holds a little under its lower limit");
	Check(Target_Blue(0.70f, 0) == FILL_COUNT && Target_Blue(0.65f, FILL_COUNT) == FILL_COUNT, "blue holds a little under its limit");

	float level = 0.0f;
	level = Fade_Level(level, FILL_COUNT, 50.0f);
	Check(level > 0.0f && level < (float)FILL_COUNT, "a change fades in rather than switching in one step");
	Check(Fade_Level(level, FILL_COUNT, 5000.0f) == (float)FILL_COUNT, "a long gap lands on the target");
	Check(Fade_Level(3.0f, 3, 16.0f) == 3.0f && Fade_Level(2.0f, 5, 0.0f) == 2.0f, "no time or no gap leaves the level alone");

	Check(Hold_Stage(2, 2.55f) == 2 && Hold_Stage(2, 2.7f) == 3, "the drawn stage holds past its rounding edge, then follows");
	Check(Hold_Stage(0, 0.1f) == 1 && Hold_Stage(0, 3.9f) == 3, "a first stage is the plain rounding, kept within 1 to 3");

	unsigned char table[256];
	Build_Fill_Remap_Count(0, table);
	bool identity = true;
	for (int i = 0; i < 256; i++) if (table[i] != i) identity = false;
	Check(identity, "no blue crystals leaves every index alone");
	unsigned char mixed[256];
	Build_Fill_Remap(LOOK_MIXED, mixed);
	Build_Fill_Remap_Count(FILL_COUNT / 2, table);
	Check(std::memcmp(table, mixed, 256) == 0, "four blue crystals match the stock mixed look");
	Build_Fill_Remap_Count(FILL_COUNT, table);
	unsigned char blueall[256];
	Build_Fill_Remap(LOOK_BLUE, blueall);
	Check(std::memcmp(table, blueall, 256) == 0, "all blue crystals match the stock blue look");
}


int main(void)
{
	Test_Split_Pips();
	Test_Fill_Look();
	Test_Fill_Remap();
	Test_Silo_Steadiness();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
