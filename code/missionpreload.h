/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <unordered_set>

// Pure selection and deduplication helpers for scenario-local 3D asset preloading.
// Presentation/load only: never touches simulation state.
namespace MissionPreload {

inline constexpr bool Should_Preload_Team(bool is_local_scope, bool referenced_by_action)
{
	return is_local_scope || referenced_by_action;
}

inline constexpr bool Should_Preload_Infantry_Side(int house_side_known, bool house_is_nod, bool want_nod)
{
	if (!house_side_known) {
		return true;
	}
	return house_is_nod == want_nod;
}

struct TypeSideKey
{
	std::uint64_t TypePtr = 0;
	bool IsNod = false;

	bool operator==(TypeSideKey const & o) const
	{
		return TypePtr == o.TypePtr && IsNod == o.IsNod;
	}
};

struct TypeSideHash
{
	std::size_t operator()(TypeSideKey const & k) const noexcept
	{
		return static_cast<std::size_t>(k.TypePtr ^ (k.TypePtr >> 33) ^ (k.IsNod ? 0x9E3779B97F4A7C15ull : 0ull));
	}
};

inline bool Mark_Seen(std::unordered_set<TypeSideKey, TypeSideHash> & seen, void const * type_ptr, bool is_nod = false)
{
	if (type_ptr == nullptr) {
		return false;
	}
	return seen.insert(TypeSideKey{ reinterpret_cast<std::uint64_t>(type_ptr), is_nod }).second;
}

// Stream the next damage stage (and rubble when near final stage or LeaveRubble) during Look_Ahead
// only when the building is within foreground reach and the GPU loader has spare budget.
inline constexpr bool Should_Stream_Next_Stage(bool within_reach, bool has_spare, int stage_idx, int stage_count)
{
	return within_reach && has_spare && stage_idx >= 0 && stage_idx + 1 < stage_count;
}

inline constexpr bool Should_Stream_Rubble(bool within_reach, bool has_spare, bool has_rubble, bool leave_rubble, int stage_idx, int stage_count)
{
	return within_reach && has_spare && has_rubble && (leave_rubble || stage_idx + 1 >= stage_count - 1);
}

}	// namespace MissionPreload
