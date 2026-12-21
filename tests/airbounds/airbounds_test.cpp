#include "airbounds.h"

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
	using AirBounds::Evaluate_Offmap_Cell;
	using AirBounds::OffmapDecision;

	// Playable on-map cells always proceed to normal airspace checks
	for (int s = 0; s < 2; ++s) {
		for (int l = 0; l < 2; ++l) {
			for (int r = 0; r < 2; ++r) {
				Expect(
					Evaluate_Offmap_Cell(true, s != 0, l != 0, r != 0) == OffmapDecision::ContinueChecks,
					"playable cell always continues checks");
			}
		}
	}

	// Off-map cells refused for landing, even when leaving or retreating under strict landing check
	Expect(Evaluate_Offmap_Cell(false, false, false, false) == OffmapDecision::RefuseOffmapLanding, "off-map normal landing refused");
	Expect(Evaluate_Offmap_Cell(false, true, false, false) == OffmapDecision::RefuseOffmapLanding, "off-map strict landing refused");
	Expect(Evaluate_Offmap_Cell(false, true, true, false) == OffmapDecision::RefuseOffmapLanding, "off-map strict landing refused even when team leaves");
	Expect(Evaluate_Offmap_Cell(false, true, false, true) == OffmapDecision::RefuseOffmapLanding, "off-map strict landing refused even when retreating");
	Expect(Evaluate_Offmap_Cell(false, true, true, true) == OffmapDecision::RefuseOffmapLanding, "off-map strict landing refused when both leaving and retreating");

	// Non-strict transit allowed for teams leaving the map or retreating aircraft
	Expect(Evaluate_Offmap_Cell(false, false, true, false) == OffmapDecision::AllowOffmapTransit, "team leaving map allowed off-map");
	Expect(Evaluate_Offmap_Cell(false, false, false, true) == OffmapDecision::AllowOffmapTransit, "retreating aircraft allowed off-map");
	Expect(Evaluate_Offmap_Cell(false, false, true, true) == OffmapDecision::AllowOffmapTransit, "leaving and retreating allowed off-map");

	return failures == 0 ? 0 : 1;
}
