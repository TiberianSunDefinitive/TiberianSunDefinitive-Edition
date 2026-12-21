#pragma once

namespace AirBounds {

enum class OffmapDecision {
	ContinueChecks,
	AllowOffmapTransit,
	RefuseOffmapLanding,
};

inline OffmapDecision Evaluate_Offmap_Cell(
	bool in_playable_radar,
	bool strict_landing,
	bool team_leaving_map,
	bool retreating)
{
	if (in_playable_radar) {
		return OffmapDecision::ContinueChecks;
	}
	if (!strict_landing && (team_leaving_map || retreating)) {
		return OffmapDecision::AllowOffmapTransit;
	}
	return OffmapDecision::RefuseOffmapLanding;
}

}
