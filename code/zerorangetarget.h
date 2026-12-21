#pragma once

namespace ZeroRangeTarget {

inline bool Should_Skip_Auto_Target(
	bool is_building,
	bool considered_vehicle,
	bool has_primary_weapon,
	int primary_range)
{
	return is_building && !considered_vehicle && has_primary_weapon && primary_range <= 0;
}

}
