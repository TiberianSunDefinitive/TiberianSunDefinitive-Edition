#include "harvrefinery.h"
#include "foundrylogic.h"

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

	// Only an unambiguous GDI owner uses the new art on the shared building.
	for (int mask = 0; mask < 8; ++mask) {
		CHECK(FoundryLogic::Use_Foundry((mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0) == (mask == 1));
	}

	// The return stroke retraces the pickup, including each timer rollover.
	using namespace FoundryLogic;
	for (int period = 1; period <= 16; ++period) {
		CHECK(Loader_Frame(0, period, period, false) == FIRST);
		CHECK(Loader_Frame(4, period, period, true) == STORED);
		int previous = PARKED;
		for (int stage = 0; stage < 4; ++stage) {
			for (int tick = 0; tick <= period; ++tick) {
				int const inward = Loader_Frame(stage, period, period - tick, false);
				CHECK(inward >= previous && inward <= STORED);
				CHECK(inward == Loader_Frame(stage + 1, period, tick, true));
				previous = inward;
			}
			CHECK(previous == Loader_Frame(stage + 1, period, period, false));
		}
		CHECK(Loader_Frame(1, period, 0, true) == FIRST);
		CHECK(Loader_Share(0, period, period, 1.0f, false) == 0.0f && Loader_Share(4, period, period, 1.0f, true) == 1.0f);
		CHECK(Loader_Share(3, period, 0, 0.0f, false) == 1.0f && Loader_Share(1, period, 0, 0.0f, true) == 0.0f);
		float last = 0.0f;
		for (int stage = 0; stage < 4; ++stage) {
			for (int remaining = period; remaining > 0; --remaining) {
				// A tick begins where the picture left the one before.
				float const from = Loader_Share(stage, period, remaining, 1.0f, false);
				float const to = Loader_Share(stage, period, remaining, 0.0f, false);
				CHECK(from - last < 1.0e-5f && last - from < 1.0e-5f && to >= from);
				last = to;
			}
		}
	}
	CHECK(Body_Pair(true, true, false, true));
	CHECK(!Body_Pair(false, true, true, true));
	CHECK(!Body_Pair(true, true, true, false));
	CHECK(Body_Pair(false, false, true, false));
	CHECK(!Body_Pair(false, false, false, true));
	CHECK(Cab_Travel(PARKED) == 0 && Cab_Travel(FIRST) == 0);
	CHECK(Cab_Travel(5) > 0 && Cab_Travel(5) < Cab_Travel(9));
	CHECK(Cab_Travel(9) == Cab_Travel(STORED));
	CHECK(Use_Empty_Body(PARKED, false));
	for (int frame = FIRST; frame <= STORED; ++frame) {
		CHECK(!Use_Empty_Body(frame, false));
		CHECK(Use_Empty_Body(frame, true) == (frame >= 15));
	}
	CHECK(Loader_Frame(-1, 0, 0, true) == FIRST);
	CHECK(Loader_Frame(5, 0, -1, false) == STORED);

	if (g_failures > 0) {
		std::fprintf(stderr, "HarvRefineryTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("HarvRefineryTest PASSED\n");
	return(0);
}
