/*
**	Pure, simulation-free helpers for achievement progress reconciliation,
**	offered mode filtering, and King of the Hill hold victory checks.
**
**	Shared between `code/achievements.cpp` and standalone CTest targets so
**	production logic and unit tests cannot drift apart.
*/

#pragma once

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <string>
#include <vector>

namespace AchievementsLogic {

inline constexpr int DEFAULT_SET_MAX = 32;

inline std::string To_Upper_ASCII(std::string text)
{
	for (char & c : text) {
		c = (char)toupper((unsigned char)c);
	}
	return text;
}

inline bool Is_Valid_Set_Token(std::string const & token)
{
	if (token.empty() || token.size() > 40) return false;
	for (char c : token) {
		if (!isalnum((unsigned char)c) && c != '_') return false;
	}
	return true;
}

inline bool Is_Retired_Mode_Id(std::string const & mode_id)
{
	std::string upper = To_Upper_ASCII(mode_id);
	return upper == "SNIPERARENA" || upper == "MUSICALCHAIRS" || upper == "TACITUSFRAGMENTS" || upper == "TIMEDBATTLE";
}

inline bool Is_Offered_Mode_Id(std::string const & mode_id, std::vector<std::string> const & offered_modes)
{
	if (!Is_Valid_Set_Token(mode_id) || Is_Retired_Mode_Id(mode_id)) return false;
	std::string upper = To_Upper_ASCII(mode_id);
	for (std::string const & offered : offered_modes) {
		if (To_Upper_ASCII(offered) == upper) return true;
	}
	return false;
}

inline std::vector<std::string> Filter_Offered_Modes(
	std::vector<std::string> const & stored_modes,
	std::vector<std::string> const & offered_modes,
	int max_items = DEFAULT_SET_MAX)
{
	std::vector<std::string> filtered;
	for (std::string const & item : stored_modes) {
		if (!Is_Offered_Mode_Id(item, offered_modes)) continue;
		std::string upper = To_Upper_ASCII(item);
		if ((int)filtered.size() >= max_items) break;
		if (std::find(filtered.begin(), filtered.end(), upper) == filtered.end()) {
			filtered.push_back(std::move(upper));
		}
	}
	return filtered;
}

/*
**	Monotonically reconciles cumulative match/win progress across both stored
**	ACHIEVE.INI progress, the bounded 60-match history ring buffer, and lifetime
**	RECORD.INI totals without double-counting across live updates and retro scans.
*/
inline int Reconcile_Monotonic_Progress(int stored_progress, int history_count, int lifetime_total)
{
	return std::max({0, stored_progress, history_count, lifetime_total});
}

/*
**	King of the Hill hold victory strictly requires the active hill victory
**	condition (Hill_Won_By_Hold), never a generic Hill_Decided() / elimination end.
*/
inline bool Hill_Victory_Earned(
	bool hill_active,
	bool won_by_hold,
	bool holder_on_team,
	int player_hold_ms,
	int target_ms)
{
	if (!hill_active || !won_by_hold) return false;
	if (holder_on_team) return true;
	return target_ms > 0 && player_hold_ms >= target_ms;
}

/*
**	Only an unlock earned while the match is still being played goes to the in-match notice. What
**	the end of a match or a tour result awards is shown on the score screen; queued for the notice,
**	it came up (and was announced) when the next match drew its first frame.
*/
inline bool Feeds_Match_Notice(bool match_open, bool scenario_active)
{
	return match_open && scenario_active;
}

} // namespace AchievementsLogic
