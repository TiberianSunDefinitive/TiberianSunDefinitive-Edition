#include "menutheme.h"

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
	using namespace MenuTheme;

	// Exhaustive 2^4 truth table for MenuTheme::Pick (#117).
	for (int mask = 0; mask < 16; ++mask) {
		bool const has_ren = (mask & 1) != 0;
		bool const fs_installed = (mask & 2) != 0;
		bool const fs_enabled = (mask & 4) != 0;
		bool const returning_mp = (mask & 8) != 0;
		Choice expected = Choice::TiberianSun;
		if (has_ren) {
			expected = Choice::Renegade;
		} else if (returning_mp) {
			expected = (fs_installed && fs_enabled) ? Choice::Firestorm : Choice::TiberianSun;
		} else {
			expected = fs_installed ? Choice::Firestorm : Choice::TiberianSun;
		}
		Check(Pick(has_ren, fs_installed, fs_enabled, returning_mp) == expected, mask);
	}

	if (g_failures > 0) {
		std::fprintf(stderr, "MenuThemeTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("MenuThemeTest PASSED\n");
	return(0);
}
