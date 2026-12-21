#include "trailercadence.h"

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
	Check(TrailerCadence::DEFAULT_SPAWN_DELAY == 3, "default SpawnDelay is 3");
	Check(TrailerCadence::Sanitize_Spawn_Delay(0) == 3, "zero SpawnDelay falls back to 3");
	Check(TrailerCadence::Sanitize_Spawn_Delay(-7) == 3, "negative SpawnDelay falls back to 3");
	Check(TrailerCadence::Sanitize_Spawn_Delay(1) == 1, "SpawnDelay=1 kept");
	Check(TrailerCadence::Sanitize_Spawn_Delay(5) == 5, "SpawnDelay=5 kept");

	Check(!TrailerCadence::Should_Spawn_Trailer(false, 1, 0), "missing trailer never spawns");
	Check(TrailerCadence::Should_Spawn_Trailer(true, 3, 0), "default cadence spawns at frame 0");
	Check(!TrailerCadence::Should_Spawn_Trailer(true, 3, 1), "default cadence skips frame 1");
	Check(!TrailerCadence::Should_Spawn_Trailer(true, 3, 2), "default cadence skips frame 2");
	Check(TrailerCadence::Should_Spawn_Trailer(true, 3, 3), "default cadence spawns at frame 3");

	Check(TrailerCadence::Should_Spawn_Trailer(true, 0, 6), "sanitized 0 spawns at frame 6");
	Check(!TrailerCadence::Should_Spawn_Trailer(true, -2, 5), "sanitized negative skips frame 5");
	Check(TrailerCadence::Should_Spawn_Trailer(true, 1, 7), "SpawnDelay=1 spawns every frame");
	Check(TrailerCadence::Should_Spawn_Trailer(true, 5, 10), "SpawnDelay=5 spawns at frame 10");
	Check(!TrailerCadence::Should_Spawn_Trailer(true, 5, 12), "SpawnDelay=5 skips frame 12");
	Check(TrailerCadence::Should_Spawn_Trailer(true, 7, 21), "SpawnDelay=7 spawns at frame 21");

	if (failures == 0) {
		std::printf("TrailerCadenceTest: all checks passed\n");
		return 0;
	}
	std::printf("TrailerCadenceTest: %d failure(s)\n", failures);
	return 1;
}
