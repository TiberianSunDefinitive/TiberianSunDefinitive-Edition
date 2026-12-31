#include "clickslip.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_failures;
	}
}

}

int main(void)
{
	using namespace ClickSlip;

	Check(Threshold_Px(0) == 12, "zero dpi falls back to 96 dpi (12 px)");
	Check(Threshold_Px(96) == 12, "100% dpi threshold is 12 px");
	Check(Threshold_Px(144) == 18, "150% dpi threshold is 18 px");
	Check(Threshold_Px(192) == 24, "200% dpi threshold is 24 px");
	Check(Threshold_Px(288) == 36, "300% dpi threshold is 36 px");

	// Small slip without a unit in the band cancels the band back to an ordinary click.
	Check(Should_Cancel_Band(Dist_Sq(100, 100, 106, 108), 96, false), "10 px slip at 100% cancels empty band");
	Check(!Should_Cancel_Band(Dist_Sq(100, 100, 112, 100), 96, false), "12 px drag at 100% stays a band");
	Check(Should_Cancel_Band(Dist_Sq(100, 100, 112, 100), 192, false), "12 px slip at 200% cancels empty band");
	Check(!Should_Cancel_Band(Dist_Sq(100, 100, 124, 100), 192, false), "24 px drag at 200% stays a band");
	Check(Should_Cancel_Band(Dist_Sq(100, 100, 135, 100), 288, false), "35 px slip at 300% cancels empty band");

	// A band holding a unit stays a selection even if tiny.
	Check(!Should_Cancel_Band(Dist_Sq(100, 100, 102, 102), 96, true), "tiny band holding a unit stays a band");

	// A large drag pulled back near its start keeps its large max distance and stays cancelled.
	int max_sq = Dist_Sq(100, 100, 220, 100);
	Check(!Should_Cancel_Band(max_sq, 96, false), "large drag pulled back to start stays a band");

	if (g_failures > 0) {
		std::fprintf(stderr, "ClickSlipTest FAILED (%d)\n", g_failures);
		return(1);
	}
	std::printf("ClickSlipTest PASSED\n");
	return(0);
}
