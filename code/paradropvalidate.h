#pragma once

namespace ParadropValidate {

enum class ParachuteKind {
	Standard,
	Bomb,
};

struct PlacementInput {
	bool InPlayableRadar = false;
	bool IsUnderBridge = false;
	bool IsBridgeTraversable = false;
	bool IsFoot = false;
	bool CanEnterCell = false;
	bool IsUnit = false;
};

struct PlacementResult {
	bool Allowed = false;
	bool OnBridge = false;
	bool CenterInCell = false;
};

inline PlacementResult Validate_Placement(PlacementInput const & in)
{
	if (!in.InPlayableRadar) {
		return {};
	}
	if (in.IsUnderBridge && !in.IsBridgeTraversable) {
		return {};
	}
	if (in.IsFoot && !in.CanEnterCell) {
		return {};
	}
	return {
		true,
		in.IsUnderBridge && in.IsBridgeTraversable,
		in.IsUnit,
	};
}

inline ParachuteKind Select_Parachute_Kind(bool is_bullet)
{
	return is_bullet ? ParachuteKind::Bomb : ParachuteKind::Standard;
}

}
