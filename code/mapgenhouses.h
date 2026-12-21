/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <vector>

namespace MapGenHouses {

template <typename Ptr>
inline std::vector<int> Declared_Indices_To_Create(int existing_houses, Ptr const * house_types, int house_type_count)
{
	std::vector<int> indices;
	if (existing_houses > 0 || house_types == nullptr || house_type_count <= 0) {
		return(indices);
	}
	indices.reserve(static_cast<std::size_t>(house_type_count));
	for (int i = 0; i < house_type_count; ++i) {
		if (house_types[i] != nullptr) {
			indices.push_back(i);
		}
	}
	return(indices);
}

template <typename Ptr>
inline int Default_Player_Index(Ptr const * house_types, int house_type_count, int preferred = 0)
{
	if (house_types == nullptr || house_type_count <= 0) {
		return(-1);
	}
	if (preferred >= 0 && preferred < house_type_count && house_types[preferred] != nullptr) {
		return(preferred);
	}
	for (int i = 0; i < house_type_count; ++i) {
		if (house_types[i] != nullptr) {
			return(i);
		}
	}
	return(-1);
}

}
