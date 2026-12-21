#pragma once

namespace AirBoard {

enum class Result {
	Static,
	Negative,
	Roger,
};

inline Result Evaluate_Can_Load(
	int max_passengers,
	bool has_sender,
	bool is_ally,
	bool sender_is_unit,
	bool carries_vehicles,
	bool is_tethered,
	bool in_contact_with_building,
	bool has_toted_vehicle,
	bool can_fit_passenger)
{
	if (max_passengers <= 0 || !has_sender || !is_ally) {
		return Result::Static;
	}
	if (sender_is_unit && !carries_vehicles) {
		return Result::Static;
	}
	if (is_tethered || in_contact_with_building || has_toted_vehicle) {
		return Result::Negative;
	}
	return can_fit_passenger ? Result::Roger : Result::Negative;
}

}
