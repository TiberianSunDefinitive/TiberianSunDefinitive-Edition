#include "spawnreveal.h"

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

void Test_Reveal_Radius(void)
{
	CHECK(SpawnReveal::REVEAL_RADIUS == 2);
}

void Test_Should_Reveal_Local_View(void)
{
	// Exhaustive 9-boolean truth table (512 combinations).
	for (int mask = 0; mask < (1 << 9); ++mask) {
		bool const is_spawner = (mask & (1 << 0)) != 0;
		bool const reveal_on_fire = (mask & (1 << 1)) != 0;
		bool const has_owner = (mask & (1 << 2)) != 0;
		bool const owner_player_ctrl = (mask & (1 << 3)) != 0;
		bool const firer_owned = (mask & (1 << 4)) != 0;
		bool const firer_discovered = (mask & (1 << 5)) != 0;
		bool const shrouded = (mask & (1 << 6)) != 0;
		bool const fogged = (mask & (1 << 7)) != 0;
		bool const firer_aircraft = (mask & (1 << 8)) != 0;

		bool const expected = is_spawner
			&& reveal_on_fire
			&& has_owner
			&& owner_player_ctrl
			&& ((!firer_owned && !firer_discovered)
				|| ((shrouded || fogged) && (!firer_aircraft || !firer_owned)));

		bool const actual = SpawnReveal::Should_Reveal_Local_View(
			is_spawner,
			reveal_on_fire,
			has_owner,
			owner_player_ctrl,
			firer_owned,
			firer_discovered,
			shrouded,
			fogged,
			firer_aircraft);

		CHECK(actual == expected);
	}
}

void Test_Should_Note_Explored_Shot(void)
{
	// Exhaustive 4-boolean truth table (16 combinations).
	for (int mask = 0; mask < (1 << 4); ++mask) {
		bool const is_spawner = (mask & (1 << 0)) != 0;
		bool const reveal_on_fire = (mask & (1 << 1)) != 0;
		bool const has_owner = (mask & (1 << 2)) != 0;
		bool const owner_human = (mask & (1 << 3)) != 0;

		bool const expected = is_spawner && reveal_on_fire && has_owner && owner_human;
		bool const actual = SpawnReveal::Should_Note_Explored_Shot(
			is_spawner,
			reveal_on_fire,
			has_owner,
			owner_human);

		CHECK(actual == expected);
	}
}

}

int main(void)
{
	Test_Reveal_Radius();
	Test_Should_Reveal_Local_View();
	Test_Should_Note_Explored_Shot();

	if (g_failures > 0) {
		std::fprintf(stderr, "SpawnRevealTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("SpawnRevealTest PASSED\n");
	return(0);
}
