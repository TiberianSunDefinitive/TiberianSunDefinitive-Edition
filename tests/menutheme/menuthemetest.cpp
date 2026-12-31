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

	// The original choice while every score is in the playlist (#117).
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
		Check(Pick({has_ren, true, true}, fs_installed, fs_enabled, returning_mp) == expected, mask);
	}

	// Whatever is switched off in the playlist never plays, and the menu is silent only when
	// nothing the installation can play is left on.
	for (int mask = 0; mask < 64; ++mask) {
		Playable const on = {(mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0};
		bool const fs_installed = (mask & 8) != 0;
		Choice const choice = Pick(on, fs_installed, (mask & 16) != 0, (mask & 32) != 0);
		Check(choice != Choice::Renegade || on.Renegade, 0x100 | mask);
		Check(choice != Choice::Firestorm || (on.Firestorm && fs_installed), 0x200 | mask);
		Check(choice != Choice::TiberianSun || on.TiberianSun, 0x300 | mask);
		bool const any = on.Renegade || on.TiberianSun || (on.Firestorm && fs_installed);
		Check((choice == Choice::None) == !any, 0x400 | mask);
	}

	// Renegade's menu music switched off with Firestorm installed: Firestorm's own menu music.
	Check(Pick({false, true, true}, true, true, false) == Choice::Firestorm, 0x500);
	Check(Pick({false, false, true}, true, true, false) == Choice::TiberianSun, 0x501);

	if (g_failures > 0) {
		std::fprintf(stderr, "MenuThemeTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("MenuThemeTest PASSED\n");
	return(0);
}
