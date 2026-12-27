#pragma once

#include <algorithm>

namespace FoundryLogic {

constexpr bool Use_Foundry(bool gdi, bool nod, bool other)
{
	return gdi && !nod && !other;
}


constexpr int PARKED = 0;
constexpr int FIRST = 1;
constexpr int STORED = 27;
constexpr int POSES = STORED + 1;
constexpr int PORTAL = 2 * POSES;
constexpr int TRANSFER = 15;

constexpr bool Body_Pair(bool field_harv, bool empty_horv, bool primary, bool voxels)
{
	return empty_horv ? field_harv && voxels : primary;
}


// The cab comes to rest before the carriages disappear behind the portal.
constexpr int Cab_Travel(int frame)
{
	return std::clamp(frame - FIRST, 0, 8) / 2;
}


constexpr bool Use_Empty_Body(int frame, bool matched)
{
	return frame == PARKED || (frame >= TRANSFER && matched);
}


// The stock chute runs from stage zero to four and back. Its saved timer supplies the in-between poses.
constexpr int Loader_Frame(int stage, int rate, int remaining, bool returning)
{
	int const period = std::clamp(rate, 1, 65535);
	int const elapsed = period - std::clamp(remaining, 0, period);
	int const ticks = std::clamp(stage, 0, 4) * period + (returning ? -elapsed : elapsed);
	int const end = 4 * period;
	return FIRST + ((STORED - FIRST) * std::clamp(ticks, 0, end) + end / 2) / end;
}

}
