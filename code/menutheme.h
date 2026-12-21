#pragma once

#include <cstdint>

namespace MenuTheme {

enum class Choice : uint8_t {
	Renegade = 0,
	Firestorm = 1,
	TiberianSun = 2,
};

inline constexpr Choice Pick(bool has_renegade, bool fs_installed, bool fs_enabled, bool returning_to_multiplayer)
{
	if (has_renegade) {
		return(Choice::Renegade);
	}
	if (returning_to_multiplayer) {
		return((fs_installed && fs_enabled) ? Choice::Firestorm : Choice::TiberianSun);
	}
	return(fs_installed ? Choice::Firestorm : Choice::TiberianSun);
}

}
