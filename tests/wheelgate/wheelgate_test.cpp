#include "wheelgate.h"

#include <cstdio>

int main()
{
	int failures = 0;
	for (int mask = 0; mask < 64; ++mask) {
		bool const game_active = (mask & 1) != 0;
		bool const scenario_active = (mask & 2) != 0;
		bool const tactical_active = (mask & 4) != 0;
		bool const has_player = (mask & 8) != 0;
		bool const movie_playing = (mask & 16) != 0;
		bool const input_locked = (mask & 32) != 0;
		bool const expected = (mask == 15);
		bool const got = WheelGate::Allow_Sidebar_Wheel_Command(game_active, scenario_active, tactical_active, has_player, movie_playing, input_locked);
		if (got != expected) {
			std::fprintf(stderr, "FAIL: mask=%d expected=%d got=%d\n", mask, expected ? 1 : 0, got ? 1 : 0);
			++failures;
		}
	}
	return(failures == 0 ? 0 : 1);
}
