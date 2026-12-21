#pragma once

#include <cstdlib>

namespace AirTrack {

inline bool Is_Flying_Locomotor(
	bool flag_flying_type,
	bool is_jumpjet_loco,
	bool is_flyer_loco,
	bool is_levitate_loco)
{
	return flag_flying_type || is_jumpjet_loco || is_flyer_loco || is_levitate_loco;
}

inline bool Within_Explosion_Radius(int dx, int dy, int dz, int cell_lepton_w)
{
	if (cell_lepton_w <= 0) {
		return false;
	}
	long long const adx = std::llabs(static_cast<long long>(dx));
	long long const ady = std::llabs(static_cast<long long>(dy));
	long long const adz = std::llabs(static_cast<long long>(dz));
	long long const r = static_cast<long long>(cell_lepton_w);
	if (adx >= r || ady >= r || adz >= r) {
		return false;
	}
	return (adx * adx + ady * ady + adz * adz) < (r * r);
}

}
