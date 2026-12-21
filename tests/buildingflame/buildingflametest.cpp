#include "buildingflame.h"

#include <cstdio>
#include <limits>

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
	// Sanitization clamps negative values to zero and keeps positive values.
	Check(BuildingFlame::Sanitize_Block_Frames(-100) == 0, "negative block frames sanitize to 0");
	Check(BuildingFlame::Sanitize_Block_Frames(0) == 0, "zero block frames stay 0");
	Check(BuildingFlame::Sanitize_Block_Frames(1) == 1, "positive 1 block frame stays 1");
	Check(BuildingFlame::Sanitize_Block_Frames(150) == 150, "positive block frames stay unchanged");

	// Disabled feature (0 or negative) never blocks and never updates last spawn frame.
	Check(!BuildingFlame::Should_Block_Spawn(0, 10, 10), "block_frames=0 never blocks same frame");
	Check(!BuildingFlame::Should_Block_Spawn(0, -1, 0), "block_frames=0 never blocks unset frame");
	Check(!BuildingFlame::Should_Block_Spawn(-5, 10, 12), "negative block_frames never blocks");
	Check(BuildingFlame::Updated_Last_Spawn_Frame(0, -1, 42, true) == -1, "block_frames=0 leaves last frame untouched");
	Check(BuildingFlame::Updated_Last_Spawn_Frame(-1, 5, 42, true) == 5, "negative block_frames leaves last frame untouched");

	// Initial crossing at frame 0 (last == -1) is allowed and arms the timer when a flame spawns.
	Check(!BuildingFlame::Should_Block_Spawn(30, -1, 0), "frame 0 initial crossing is allowed");
	Check(BuildingFlame::Updated_Last_Spawn_Frame(30, -1, 0, true) == 0, "frame 0 flame spawn records 0");

	// Crossing that spawned zero flames (engineer or failed chance roll) does not arm or extend the timer.
	Check(BuildingFlame::Updated_Last_Spawn_Frame(30, -1, 10, false) == -1, "no flame keeps last=-1");
	Check(BuildingFlame::Updated_Last_Spawn_Frame(30, 100, 120, false) == 100, "no flame keeps previous last frame");

	// Interval boundary: blocked for [last, last + block - 1], allowed at exact last + block and after.
	Check(BuildingFlame::Should_Block_Spawn(30, 100, 100), "same frame as last spawn is blocked");
	Check(BuildingFlame::Should_Block_Spawn(30, 100, 101), "last+1 is blocked");
	Check(BuildingFlame::Should_Block_Spawn(30, 100, 129), "last+block-1 is blocked");
	Check(!BuildingFlame::Should_Block_Spawn(30, 100, 130), "exact last+block is allowed");
	Check(!BuildingFlame::Should_Block_Spawn(30, 100, 200), "after interval is allowed");

	// Repeated intervals cycle cleanly.
	int last = -1;
	Check(!BuildingFlame::Should_Block_Spawn(15, last, 5), "first crossing allowed at frame 5");
	last = BuildingFlame::Updated_Last_Spawn_Frame(15, last, 5, true);
	Check(last == 5, "last becomes 5");
	Check(BuildingFlame::Should_Block_Spawn(15, last, 19), "second crossing blocked at frame 19");
	Check(!BuildingFlame::Should_Block_Spawn(15, last, 20), "second crossing allowed at frame 20");
	last = BuildingFlame::Updated_Last_Spawn_Frame(15, last, 20, true);
	Check(last == 20, "last advances to 20");
	Check(BuildingFlame::Should_Block_Spawn(15, last, 34), "third crossing blocked at frame 34");
	Check(!BuildingFlame::Should_Block_Spawn(15, last, 35), "third crossing allowed at frame 35");

	// Block length 1 blocks only the same frame and allows the next frame.
	Check(BuildingFlame::Should_Block_Spawn(1, 50, 50), "block=1 blocks same frame");
	Check(!BuildingFlame::Should_Block_Spawn(1, 50, 51), "block=1 allows next frame");

	// Large-frame overflow safety.
	int const near_max = std::numeric_limits<int>::max() - 5;
	Check(BuildingFlame::Should_Block_Spawn(10, near_max, std::numeric_limits<int>::max()), "large frame delta 5 < 10 blocks");
	Check(!BuildingFlame::Should_Block_Spawn(5, near_max, std::numeric_limits<int>::max()), "large frame delta 5 == 5 allows");

	if (failures == 0) {
		std::printf("BuildingFlameTest: all checks passed\n");
		return 0;
	}
	std::printf("BuildingFlameTest: %d failure(s)\n", failures);
	return 1;
}
