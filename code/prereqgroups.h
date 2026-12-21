/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace PrereqGroups {

inline constexpr int CUSTOM_GROUP_BASE = -100;

struct CustomGroup
{
	std::string Name;
	std::vector<int> Buildings;
};

constexpr int Encode_Custom_Group(int index)
{
	return(CUSTOM_GROUP_BASE - index);
}

constexpr bool Is_Custom_Group(int code)
{
	return(code <= CUSTOM_GROUP_BASE);
}

constexpr int Decode_Custom_Group(int code)
{
	return(CUSTOM_GROUP_BASE - code);
}

inline bool Equals_CI(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	for (size_t i = 0; i < a.size(); i++) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return(false);
		}
	}
	return(true);
}

inline int Find_Builtin_Group(std::string_view token)
{
	if (Equals_CI(token, "POWER")) return(-1);
	if (Equals_CI(token, "FACTORY")) return(-2);
	if (Equals_CI(token, "BARRACKS")) return(-3);
	if (Equals_CI(token, "RADAR")) return(-4);
	if (Equals_CI(token, "TECH")) return(-5);
	if (Equals_CI(token, "GDIFACTORY")) return(-6);
	if (Equals_CI(token, "NODFACTORY")) return(-7);
	return(0);
}

inline int Find_Custom_Group(std::vector<CustomGroup> const & groups, std::string_view token)
{
	for (size_t i = 0; i < groups.size(); i++) {
		if (Equals_CI(groups[i].Name, token)) {
			return(Encode_Custom_Group(static_cast<int>(i)));
		}
	}
	return(0);
}

template <typename HasBuildingFn>
bool Is_Group_Satisfied(int const * buildings, int count, HasBuildingFn && has_building)
{
	if (buildings == nullptr || count <= 0) {
		return(false);
	}
	for (int i = 0; i < count; i++) {
		if (has_building(buildings[i])) {
			return(true);
		}
	}
	return(false);
}

}
