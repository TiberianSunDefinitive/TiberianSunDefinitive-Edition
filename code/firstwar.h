#pragma once

#include <cstdint>

namespace FirstWar {

inline constexpr int SUPPLY_RADIUS = 3;
inline constexpr int JAM_RADIUS = 6;


inline bool Within(int dx, int dy, int radius)
{
	return int64_t(dx) * dx + int64_t(dy) * dy <= int64_t(radius) * radius;
}


inline bool Can_Supply(bool allied, bool operational, int carried, int capacity, int dx, int dy, int cell)
{
	return allied && operational && carried >= 0 && carried < capacity && Within(dx, dy, SUPPLY_RADIUS * cell);
}


inline bool Masks_Contact(bool friendly_to_viewer, bool friendly_to_jammer, bool active, int dx, int dy, int cell)
{
	return !friendly_to_viewer && friendly_to_jammer && active && Within(dx, dy, JAM_RADIUS * cell);
}

}
