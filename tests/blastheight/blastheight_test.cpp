#include "blastheight.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using BlastHeight::Direct_Building_Distance;

	constexpr int LEVEL_H = 104;
	constexpr int RANGE = 384; // CELL_LEPTON_W + (CELL_LEPTON_W >> 1)

	// Ground impact on standard building (height 200 -> min span 2*104 = 208)
	Expect(Direct_Building_Distance(0, 0, 200, LEVEL_H) == 0, "ground impact distance is zero");

	// Flat ZHeight=0 building uses minimum 2 * LEVEL_H span
	Expect(Direct_Building_Distance(2 * LEVEL_H, 0, 0, LEVEL_H) == 0, "flat building top within min span");
	Expect(Direct_Building_Distance(2 * LEVEL_H + LEVEL_H - 1, 0, 0, LEVEL_H) == 0, "sub-level tolerance above roof ignored");
	Expect(Direct_Building_Distance(2 * LEVEL_H + LEVEL_H, 0, 0, LEVEL_H) == LEVEL_H, "exact level above roof kept");

	// Sub-level tolerance below base
	Expect(Direct_Building_Distance(-(LEVEL_H - 1), 0, 200, LEVEL_H) == 0, "sub-level below base ignored");
	Expect(Direct_Building_Distance(-LEVEL_H, 0, 200, LEVEL_H) == LEVEL_H, "exact level below base kept");

	// Tall building mid-body and roof hit
	Expect(Direct_Building_Distance(300, 0, 600, LEVEL_H) == 0, "mid-body hit on tall building is zero");
	Expect(Direct_Building_Distance(600, 0, 600, LEVEL_H) == 0, "roof hit on tall building is zero");

	// Moderate overhead blast causes falloff distance inside range
	int const mid_air = Direct_Building_Distance(208 + 200, 0, 0, LEVEL_H);
	Expect(mid_air == 200 && mid_air < RANGE, "moderate overhead blast falls off inside range");

	// High AA explosion misses building completely (distance >= range)
	int const high_aa = Direct_Building_Distance(1500, 0, 200, LEVEL_H);
	Expect(high_aa == 1500 - 208 && high_aa >= RANGE, "high AA blast exceeds damage range");

	// Elevated cliff building base height
	Expect(Direct_Building_Distance(416, 416, 400, LEVEL_H) == 0, "cliff base ground hit zero");
	Expect(Direct_Building_Distance(416 + 400 + 500, 416, 400, LEVEL_H) == 500, "overhead blast measured from cliff roof");
	Expect(Direct_Building_Distance(100, 416, 400, LEVEL_H) == 316, "below cliff base blast measured accurately");

	return failures == 0 ? 0 : 1;
}
