#include "localoptions.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, int mask)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL mask=0x%X\n", mask);
		++g_failures;
	}
}

}

int main(void)
{
	// Exhaustive 2^6 truth table for Can_Open_Options (#461).
	for (int mask = 0; mask < 64; ++mask) {
		bool const has_player = (mask & 1) != 0;
		bool const is_to_win = (mask & 2) != 0;
		bool const is_to_lose = (mask & 4) != 0;
		bool const is_to_die = (mask & 8) != 0;
		bool const is_playing_replay = (mask & 16) != 0;
		bool const dialog_already_open = (mask & 32) != 0;
		bool const expected = has_player && !is_to_win && !is_to_lose && !is_to_die && !is_playing_replay && !dialog_already_open;
		Check(LocalOptions::Can_Open_Options(has_player, is_to_win, is_to_lose, is_to_die, is_playing_replay, dialog_already_open) == expected, mask);
	}

	if (g_failures > 0) {
		std::fprintf(stderr, "LocalOptionsTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("LocalOptionsTest PASSED\n");
	return(0);
}
