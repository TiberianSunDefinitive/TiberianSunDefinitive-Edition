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
// Holds steady for the first 75% of each period, then eases smoothly by at most +/-1 octant
// within [-2, +2] octants of base, so wind shifts feel gradual rather than whipsawing.
inline double Heading_Float(int base, unsigned seed, double frame_f, int period)
{
	if (base < 0 || base >= 8) base = 2;
	if (frame_f <= 0.0 || period <= 0) return static_cast<double>(base * 1024);

	auto offset = [seed](int ep) {
		if (ep <= 0) return 0;
		int pos = 0;
		int const steps = std::min(ep, 2000);
		for (int k = 1; k <= steps; ++k) {
			unsigned const roll = Weather_Hash(seed, static_cast<unsigned>(k), 0x57494Eu);
			if (pos >= 2) pos = 1;
			else if (pos <= -2) pos = -1;
			else pos += (roll & 1u) ? 1 : -1;
		}
		return pos;
	};
	double const period_d = static_cast<double>(period);
	int const epoch = static_cast<int>(frame_f / period_d);
	double const u = (frame_f - static_cast<double>(epoch) * period_d) / period_d;
	double blend = 0.0;
	if (u > 0.75) {
		double const t = std::clamp((u - 0.75) / 0.25, 0.0, 1.0);
		blend = t * t * (3.0 - 2.0 * t);
	}
	double const start = static_cast<double>(offset(epoch));
	double const next = static_cast<double>(offset(epoch + 1));
	double h = static_cast<double>(base + 8) * 1024.0 + (start + (next - start) * blend) * 1024.0;
	while (h >= 8192.0) h -= 8192.0;
	while (h < 0.0) h += 8192.0;
	return h;
}

inline int Heading(int base, unsigned seed, int frame, int period)
{
	return static_cast<int>(Heading_Float(base, seed, static_cast<double>(frame), period)) % 8192;
}

inline int Facing(int heading)
{
	return ((heading + 512) / 1024) % 8;
}

// Frontal backing/veering offset in 1/8192 circle units for WeatherCycle::System values.
inline int Frontal_Offset(int sys_type)
{
	switch (sys_type) {
		case 1:  return 512;    // Overcast
		case 2:  return 1024;   // Light
		case 3:  return 1536;   // Heavy
		case 4:  return 2048;   // Ion
		case 5:  return -1024;  // Dust / Blizzard
		case 6:  return 1536;   // Storm
		default: return 0;      // Clear
	}
}

inline int Frontal_Shift(int sys_type, int prev_sys_type, int ramp_t)
{
	int const t = std::clamp(ramp_t, 0, 1024);
	int const o0 = Frontal_Offset(prev_sys_type);
	int const o1 = Frontal_Offset(sys_type);
	return o0 + ((o1 - o0) * t) / 1024;
}

inline int Heading_Frontal(int base, unsigned seed, int frame, int period, int sys_type, int prev_sys_type, int ramp_t)
{
	int const h = Heading(base, seed, frame, period);
	return (((h + Frontal_Shift(sys_type, prev_sys_type, ramp_t)) % 8192) + 8192) % 8192;
}

inline char const * Force_Label(int speed_0_1024)
{
	if (speed_0_1024 < 220) return "Calm";
	if (speed_0_1024 < 420) return "Breeze";
	if (speed_0_1024 < 640) return "Windy";
	if (speed_0_1024 < 840) return "Gale";
	return "Storm";
}

} // namespace WeatherWind
