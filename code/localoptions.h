#pragma once

namespace LocalOptions {

inline constexpr bool Can_Open_Options(
	bool has_player,
	bool is_to_win,
	bool is_to_lose,
	bool is_to_die,
	bool is_playing_replay,
	bool dialog_already_open)
{
	return(has_player && !is_to_win && !is_to_lose && !is_to_die && !is_playing_replay && !dialog_already_open);
}

}
