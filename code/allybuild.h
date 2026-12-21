#pragma once

#include <cstdint>

namespace AllyBuild {

enum class Eligibility : int8_t {
	Unset = -1,
	No = 0,
	Yes = 1,
};

inline constexpr Eligibility From_Raw(int8_t raw)
{
	if (raw == 0) {
		return(Eligibility::No);
	}
	if (raw == 1) {
		return(Eligibility::Yes);
	}
	return(Eligibility::Unset);
}

inline constexpr bool Can_Build_Off_Structure(
	bool is_same_house,
	bool is_base_structure,
	bool build_off_ally,
	bool mutual_ally,
	bool is_construction_yard,
	bool base_normal,
	bool occupiable,
	Eligibility eligible_for_ally)
{
	if (is_same_house) {
		return(is_base_structure);
	}
	if (!build_off_ally || !mutual_ally || occupiable) {
		return(false);
	}
	if (eligible_for_ally == Eligibility::No) {
		return(false);
	}
	if (eligible_for_ally == Eligibility::Yes) {
		return(true);
	}
	return(is_construction_yard && base_normal);
}

}
