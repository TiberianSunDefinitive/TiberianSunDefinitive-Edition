#include "walkrate.h"

#include <cstdio>

namespace {

int failures = 0;

void Check(bool ok, char const * label)
{
	if (!ok) {
		std::printf("FAIL: %s\n", label);
		failures++;
	}
}

}

int main()
{
	Check(WalkRateLogic::Sanitize_Walk_Rate(0, 4) == 4, "zero falls back to positive fallback");
	Check(WalkRateLogic::Sanitize_Walk_Rate(-3, 4) == 4, "negative falls back to positive fallback");
	Check(WalkRateLogic::Sanitize_Walk_Rate(0, 0) == 1, "zero with invalid fallback returns 1");
	Check(WalkRateLogic::Sanitize_Walk_Rate(-2, -5) == 1, "negative with negative fallback returns 1");
	Check(WalkRateLogic::Sanitize_Walk_Rate(6, 4) == 6, "positive WalkRate preserved");

	Check(WalkRateLogic::Apply_Art_Override(3, false, 9) == 3, "omitted art key keeps rules value");
	Check(WalkRateLogic::Apply_Art_Override(3, true, 5) == 5, "positive art WalkRate overrides rules");
	Check(WalkRateLogic::Apply_Art_Override(3, true, 0) == 3, "zero art WalkRate keeps rules value");
	Check(WalkRateLogic::Apply_Art_Override(3, true, -2) == 3, "negative art WalkRate keeps rules value");
	Check(WalkRateLogic::Apply_Art_Override(0, false, 0) == 1, "invalid rules WalkRate never divides by zero");
	Check(WalkRateLogic::Apply_Art_Override(-1, true, 0) == 1, "invalid rules and art WalkRate returns 1");

	if (failures == 0) {
		std::printf("WalkRateTest: all checks passed\n");
		return 0;
	}
	std::printf("WalkRateTest: %d failure(s)\n", failures);
	return 1;
}
