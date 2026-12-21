#include "harvrefinery.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

}

int main(void)
{
	using namespace HarvRefinery;

	// Fallback scoring without refinery preserves raw value.
	CHECK(Score_Candidate(0, false, 50) == 0);
	CHECK(Score_Candidate(12, false, 50) == 12);
	CHECK(Score_Candidate(25, false, -10) == 25);

	// Vinifera score formula: value * 100 - max(0, dist).
	CHECK(Score_Candidate(5, true, 0) == 500);
	CHECK(Score_Candidate(5, true, -7) == 500);
	CHECK(Score_Candidate(5, true, 12) == 488);
	CHECK(Score_Candidate(0, true, 50) == -50);

	// Equal richness: closer refinery wins.
	CHECK(Score_Candidate(10, true, 3) > Score_Candidate(10, true, 10));

	// Higher value beats closer lower-value cell unless distance delta exceeds 100.
	CHECK(Score_Candidate(11, true, 20) > Score_Candidate(10, true, 1));
	CHECK(Score_Candidate(10, true, 1) > Score_Candidate(11, true, 150));

	// Strict '>' tie-breaking with explicit has_best (supports negative scores).
	CHECK(Is_Better_Candidate(-50, 0, false));
	CHECK(!Is_Better_Candidate(-50, -50, true));
	CHECK(Is_Better_Candidate(-49, -50, true));
	CHECK(!Is_Better_Candidate(-51, -50, true));
	CHECK(!Is_Better_Candidate(500, 500, true));

	// Exhaustive 2^4 truth table for Can_Use_Refinery.
	for (int mask = 0; mask < 16; ++mask) {
		bool const enabled = (mask & 1) != 0;
		bool const has_ref = (mask & 2) != 0;
		bool const active = (mask & 4) != 0;
		bool const limbo = (mask & 8) != 0;
		bool const expected = enabled && has_ref && active && !limbo;
		CHECK(Can_Use_Refinery(enabled, has_ref, active, limbo) == expected);
	}

	if (g_failures > 0) {
		std::fprintf(stderr, "HarvRefineryTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("HarvRefineryTest PASSED\n");
	return(0);
}
