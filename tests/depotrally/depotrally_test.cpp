#include "depotrally.h"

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
	using namespace DepotRally;

	// Accepts_Rally_Point matrix
	Expect(!Accepts_Rally_Point(false, false, false, false), "ordinary building rejects rally point");
	Expect(Accepts_Rally_Point(true, false, false, false), "infantry factory accepts rally point");
	Expect(Accepts_Rally_Point(false, true, false, false), "unit factory accepts rally point");
	Expect(Accepts_Rally_Point(false, false, true, false), "aircraft factory accepts rally point");
	Expect(Accepts_Rally_Point(false, false, false, true), "service depot accepts rally point");

	// Exit priority order
	Expect(Choose_Exit_Action({ true, true, true, false, true, true, true }) == ExitAction::AircraftDock, "aircraft dock highest priority");
	Expect(Choose_Exit_Action({ false, true, true, false, true, true, true }) == ExitAction::HarvesterAutoSeek, "harvester auto seek second priority");
	Expect(Choose_Exit_Action({ false, false, true, false, true, true, true }) == ExitAction::UnitArchiveTarget, "AI unit keeps stored ArchiveTarget");

	// Human unit uses own depot rally point (even if unit has ArchiveTarget)
	Expect(Choose_Exit_Action({ false, false, true, true, true, true, true }) == ExitAction::DepotRallyPoint, "human unit uses depot rally point");
	Expect(Choose_Exit_Action({ false, false, false, true, true, true, true }) == ExitAction::DepotRallyPoint, "human unit without archive uses depot rally point");

	// AI unit without stored ArchiveTarget uses same-house depot rally point
	Expect(Choose_Exit_Action({ false, false, false, false, true, true, true }) == ExitAction::DepotRallyPoint, "AI unit without archive uses own depot rally point");

	// Fallback to ExitCell for allied depot, missing rally point, or unreachable rally point
	Expect(Choose_Exit_Action({ false, false, false, true, true, false, true }) == ExitAction::ExitCell, "allied visitor ignores other house depot rally");
	Expect(Choose_Exit_Action({ false, false, false, true, false, true, true }) == ExitAction::ExitCell, "depot without rally falls back to exit cell");
	Expect(Choose_Exit_Action({ false, false, false, true, true, true, false }) == ExitAction::ExitCell, "unreachable/off-map depot rally falls back to exit cell");

	return failures == 0 ? 0 : 1;
}
