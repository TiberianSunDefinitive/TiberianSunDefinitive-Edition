#pragma once

namespace HarvRefinery {

inline constexpr int VALUE_WEIGHT = 100;

inline constexpr int Score_Candidate(int tiberium_value, bool has_refinery, int distance_to_refinery)
{
	if (!has_refinery) {
		return(tiberium_value);
	}
	int const dist = (distance_to_refinery > 0) ? distance_to_refinery : 0;
	return(tiberium_value * VALUE_WEIGHT - dist);
}

inline constexpr bool Is_Better_Candidate(int score, int best_score, bool has_best)
{
	return(!has_best || score > best_score);
}

inline constexpr bool Can_Use_Refinery(bool feature_enabled, bool has_refinery, bool refinery_active, bool refinery_in_limbo)
{
	return(feature_enabled && has_refinery && refinery_active && !refinery_in_limbo);
}

}
