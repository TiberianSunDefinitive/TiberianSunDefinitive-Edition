#include "airboard.h"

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
	using AirBoard::Evaluate_Can_Load;
	using AirBoard::Result;

	// Static rejections: no capacity, missing sender, non-ally, vehicle on infantry-only transport
	Expect(Evaluate_Can_Load(0, true, true, false, false, false, false, false, true) == Result::Static, "zero capacity static");
	Expect(Evaluate_Can_Load(-1, true, true, false, false, false, false, false, true) == Result::Static, "negative capacity static");
	Expect(Evaluate_Can_Load(4, false, true, false, false, false, false, false, true) == Result::Static, "null sender static");
	Expect(Evaluate_Can_Load(4, true, false, false, false, false, false, false, true) == Result::Static, "non-ally static");
	Expect(Evaluate_Can_Load(4, true, true, true, false, false, false, false, true) == Result::Static, "unit on non-vehicle transport static");

	// Negative rejections: tethered, docked to building, carryall carrying vehicle, full capacity
	Expect(Evaluate_Can_Load(4, true, true, false, false, true, false, false, true) == Result::Negative, "tethered refused");
	Expect(Evaluate_Can_Load(4, true, true, false, false, false, true, false, true) == Result::Negative, "building contact refused");
	Expect(Evaluate_Can_Load(4, true, true, false, false, false, false, true, true) == Result::Negative, "carryall holding vehicle refused");
	Expect(Evaluate_Can_Load(4, true, true, true, true, false, false, true, true) == Result::Negative, "carryall holding vehicle refuses another unit");
	Expect(Evaluate_Can_Load(4, true, true, false, false, true, true, true, true) == Result::Negative, "all blockers refused");
	Expect(Evaluate_Can_Load(4, true, true, false, false, false, false, false, false) == Result::Negative, "full transport refused");

	// Roger acceptances: free infantry transport, undocked transport, released carryall, vehicle-carrying transport
	Expect(Evaluate_Can_Load(4, true, true, false, false, false, false, false, true) == Result::Roger, "free transport accepts passenger");
	Expect(Evaluate_Can_Load(4, true, true, true, true, false, false, false, true) == Result::Roger, "vehicle-carrying transport accepts unit");
	Expect(Evaluate_Can_Load(1, true, true, false, true, false, false, false, true) == Result::Roger, "free carryall accepts infantry after release");

	return failures == 0 ? 0 : 1;
}
