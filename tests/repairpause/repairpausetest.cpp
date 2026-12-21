#include "repairpause.h"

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
	using namespace RepairPause;

	int const moneys[3] = {9, 10, 11};
	int const cost = 10;

	// Exhaustive truth table for Should_Hold_Unpaid (#366).
	for (int mask = 0; mask < 16; ++mask) {
		bool const gate = (mask & 1) != 0;
		bool const rule = (mask & 2) != 0;
		bool const repairing = (mask & 4) != 0;
		bool const human = (mask & 8) != 0;
		for (int money : moneys) {
			bool const expected = gate && rule && repairing && human && (money < cost);
			CHECK(Should_Hold_Unpaid(gate, rule, repairing, human, money, cost) == expected);
		}
	}

	// Exhaustive truth table for Should_Clear_Repair (#366).
	for (int mask = 0; mask < 16; ++mask) {
		bool const captured = (mask & 1) != 0;
		bool const selling = (mask & 2) != 0;
		bool const completed = (mask & 4) != 0;
		bool const cancel = (mask & 8) != 0;
		bool const expected = captured || selling || completed || cancel;
		CHECK(Should_Clear_Repair(captured, selling, completed, cancel) == expected);
	}

	if (g_failures > 0) {
		std::fprintf(stderr, "RepairPauseTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("RepairPauseTest PASSED\n");
	return(0);
}
