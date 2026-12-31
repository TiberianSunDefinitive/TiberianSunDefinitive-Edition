#pragma once

#include <cstdint>

namespace MenuTheme {

enum class Choice : uint8_t {
	Renegade = 0,
	Firestorm = 1,
	TiberianSun = 2,
	None = 3,
};

/// <summary>
/// Which menu scores may play: the file is there and the player has not taken the score out of the playlist.
/// </summary>
struct Playable {
	bool Renegade = false;
	bool Firestorm = false;
	bool TiberianSun = false;
};

/// <summary>
/// Picks the score behind the main menu, in order of preference. A score the player switched off
/// in the playlist is passed over for the next one; with all of them off the menu is silent.
/// </summary>
inline constexpr Choice Pick(Playable playable, bool fs_installed, bool fs_enabled, bool returning_to_multiplayer)
{
	if (playable.Renegade) {
		return(Choice::Renegade);
	}
	bool const firestorm_first = fs_installed && (fs_enabled || !returning_to_multiplayer);
	if (firestorm_first && playable.Firestorm) {
		return(Choice::Firestorm);
	}
	if (playable.TiberianSun) {
		return(Choice::TiberianSun);
	}
	return((fs_installed && playable.Firestorm) ? Choice::Firestorm : Choice::None);
}

}
