/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>

namespace WeatherWind {

inline unsigned Weather_Hash(unsigned a, unsigned b, unsigned c)
{
	unsigned h = a * 0x9E3779B1u;
	h ^= (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= (c + 0x165667B1u) * 0xC2B2AE3Du;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}


/// Integer smoothstep, 0..1024 in and out.
inline int Weather_Smooth(int x)
{
	x = std::clamp(x, 0, 1024);
	return static_cast<int>((static_cast<long long>(x) * x * (3072 - 2 * x)) >> 20);
}

// One octant is 1024 units, clockwise from map north.
inline int Heading(int base, unsigned seed, int frame, int period)
{
	if (base < 0 || base >= 8) base = 2;
	if (frame <= 0 || period <= 0) return base * 1024;

	auto offset = [seed](int epoch) {
		if (epoch == 0) return 0;
		unsigned const roll = Weather_Hash(seed, epoch, 0x57494Eu);
		// Alternate odd and even offsets so consecutive targets always differ.
		return (epoch & 1) ? (roll & 1u ? 1 : -1) : (static_cast<int>(roll % 3u) - 1) * 2;
	};
	int const epoch = frame / period;
	int const start = offset(epoch);
	int const blend = Weather_Smooth((frame % period) * 1024 / period);
	return ((base + start + 8) * 1024 + (offset(epoch + 1) - start) * blend) % 8192;
}

inline int Facing(int heading)
{
	return ((heading + 512) / 1024) % 8;
}

} // namespace WeatherWind
