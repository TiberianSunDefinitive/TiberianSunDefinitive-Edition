#include "themescan.h"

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

constexpr int kNone = -1;
constexpr int kQuiet = -2;
constexpr int kPickAnother = -3;

}

int main()
{
	using namespace ThemeScan;

	// Initial state: theme 0 loose, theme 1 side-A only, theme 2 side-B only
	ThemeSlotState slots[3] = {};
	slots[0].FailCount = 4;
	slots[1].FailCount = 2;
	slots[1].Channels = 2;
	slots[1].ExactLength = true;

	int probed[3] = {};
	auto mount_side = [&](bool loose0, bool sideA1, bool sideB2) {
		bool const present[3] = { loose0, sideA1, sideB2 };
		Refresh_Slots(
			slots,
			3,
			[&](int i) { return(present[i]); },
			[&](int i) {
				++probed[i];
				slots[i].Channels = 2;
				slots[i].ExactLength = true;
			});
	};

	// Side A mounts: loose 0 and side-A 1 available; FailCount reset; unavailable 2 cleared and not probed
	mount_side(true, true, false);
	Expect(slots[0].Available && slots[0].FailCount == 0 && probed[0] == 1, "loose theme available and probed");
	Expect(slots[1].Available && slots[1].FailCount == 0 && probed[1] == 1, "side A theme available and probed");
	Expect(!slots[2].Available && slots[2].FailCount == 0 && probed[2] == 0 && slots[2].Channels == 0, "side B unavailable");

	// Switch to Side B: side-A 1 removed, side-B 2 added, loose 0 stays available
	int score = 1;
	int pending = 1;
	mount_side(true, false, true);
	Reconcile_Selection(slots, 3, kNone, kPickAnother, score, pending);
	Expect(slots[0].Available && probed[0] == 2, "competing loose file remains available");
	Expect(!slots[1].Available && slots[1].Channels == 0 && !slots[1].ExactLength, "removed side A theme cleared");
	Expect(slots[2].Available && probed[2] == 1, "newly mounted side B theme becomes eligible");
	Expect(score == kNone, "stale Score cleared to NONE");
	Expect(pending == kPickAnother, "stale Pending cleared to PICK_ANOTHER");

	// Valid Score/Pending remain unchanged when available
	score = 0;
	pending = 2;
	Reconcile_Selection(slots, 3, kNone, kPickAnother, score, pending);
	Expect(score == 0 && pending == 2, "available Score/Pending preserved");

	// Special negative sentinels stay untouched
	score = kQuiet;
	pending = kQuiet;
	Reconcile_Selection(slots, 3, kNone, kPickAnother, score, pending);
	Expect(score == kQuiet && pending == kQuiet, "quiet sentinel preserved");

	// Empty playlist clears both
	mount_side(false, false, false);
	score = 0;
	pending = 2;
	Reconcile_Selection(slots, 3, kNone, kPickAnother, score, pending);
	Expect(score == kNone && pending == kPickAnother, "empty playlist reconciles safely");

	// Staging gate
	Expect(!Should_Refresh_After_Side_Prep(false), "failed staging skips refresh");
	Expect(Should_Refresh_After_Side_Prep(true), "successful staging refreshes");

	// Null / zero bounds safe
	Refresh_Slots(nullptr, 3, [](int) { return(true); }, [](int) {});
	score = 1;
	pending = 1;
	Reconcile_Selection(nullptr, 3, kNone, kPickAnother, score, pending);
	Expect(score == kNone && pending == kPickAnother, "null slots reconcile safely");

	return(failures == 0 ? 0 : 1);
}
