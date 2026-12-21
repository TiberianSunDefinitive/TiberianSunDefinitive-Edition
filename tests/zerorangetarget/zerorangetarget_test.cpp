#include "zerorangetarget.h"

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
	using ZeroRangeTarget::Should_Skip_Auto_Target;

	// Buildings with Range <= 0 skipped universally
	Expect(Should_Skip_Auto_Target(true, false, true, 0), "building with Range=0 skipped");
	Expect(Should_Skip_Auto_Target(true, false, true, -256), "building with negative range skipped");

	// Positive range allowed
	Expect(!Should_Skip_Auto_Target(true, false, true, 1), "building with Range=1 allowed");
	Expect(!Should_Skip_Auto_Target(true, false, true, 1280), "building with positive range allowed");

	// Unarmed building left to existing rule
	Expect(!Should_Skip_Auto_Target(true, false, false, 0), "unarmed building not skipped by zero-range rule");

	// Buildings treated as vehicles allowed
	Expect(!Should_Skip_Auto_Target(true, true, true, 0), "Considered_Vehicle building allowed");

	// Non-buildings (units, infantry, aircraft) allowed even if primary range is 0
	Expect(!Should_Skip_Auto_Target(false, false, true, 0), "non-building with Range=0 allowed");
	Expect(!Should_Skip_Auto_Target(false, true, true, -1), "vehicle with negative range allowed");

	return failures == 0 ? 0 : 1;
}
