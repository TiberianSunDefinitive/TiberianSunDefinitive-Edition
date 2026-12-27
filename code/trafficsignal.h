/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic state machine for British Columbia traffic signals, controlled crossings,
// and Canadian railway grade crossings. Presentation only: reads RenderInterp::Game_Seconds()
// and never touches simulation state, RNG, saves, or checksums.

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace TrafficSignal {

enum class Mode : unsigned char
{
	NONE = 0,
	CYCLE_EW,
	CYCLE_NS,
	FLASH_RED,
	FLASH_AMBER,
	SHORT_ERRATIC,
	BC_PED_EW,
	BC_PED_NS,
	SPECIAL_XWALK,
	RAIL_GATE,
	RAIL_STUCK,
	DEAD,
	STATIC
};

inline bool Equals_CI(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) return false;
	while (*a != '\0' && *b != '\0') {
		if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

inline Mode Parse_Mode(char const * value)
{
	if (value == nullptr) return Mode::NONE;
	if (Equals_CI(value, "cycle_ew")) return Mode::CYCLE_EW;
	if (Equals_CI(value, "cycle_ns")) return Mode::CYCLE_NS;
	if (Equals_CI(value, "flash_red")) return Mode::FLASH_RED;
	if (Equals_CI(value, "flash_amber")) return Mode::FLASH_AMBER;
	if (Equals_CI(value, "short_erratic")) return Mode::SHORT_ERRATIC;
	if (Equals_CI(value, "bc_ped_ew")) return Mode::BC_PED_EW;
	if (Equals_CI(value, "bc_ped_ns")) return Mode::BC_PED_NS;
	if (Equals_CI(value, "special_xwalk")) return Mode::SPECIAL_XWALK;
	if (Equals_CI(value, "rail_gate")) return Mode::RAIL_GATE;
	if (Equals_CI(value, "rail_stuck")) return Mode::RAIL_STUCK;
	if (Equals_CI(value, "dead")) return Mode::DEAD;
	if (Equals_CI(value, "static")) return Mode::STATIC;
	return Mode::NONE;
}

inline bool Is_Active_Mode(Mode mode)
{
	return mode >= Mode::CYCLE_EW && mode <= Mode::RAIL_STUCK;
}

inline std::uint32_t Hash_U32(std::uint32_t x)
{
	x ^= x >> 16;
	x *= 0x7FEB352Du;
	x ^= x >> 15;
	x *= 0x846CA68Bu;
	x ^= x >> 16;
	return x;
}

inline double Wrap_Positive(double value, double period)
{
	if (period <= 0.0 || !std::isfinite(value)) return 0.0;
	double const r = std::fmod(value, period);
	return r < 0.0 ? r + period : r;
}

// Nearby intersections share a phase. Use the junction origin for poles on opposite sides of a block boundary.
inline double Intersection_Phase_Offset(int cell_x, int cell_y)
{
	int const gx = (cell_x >= 0) ? (cell_x / 6) : ((cell_x - 5) / 6);
	int const gy = (cell_y >= 0) ? (cell_y / 6) : ((cell_y - 5) / 6);
	std::uint32_t const h = Hash_U32(static_cast<std::uint32_t>(gx) * 73856093u ^ static_cast<std::uint32_t>(gy) * 19349663u ^ 0x54524631u);
	return static_cast<double>(h & 0xFFFFFFu) / static_cast<double>(0x1000000);
}

inline int Frame_Of(Mode mode, double clock_s, int cell_x, int cell_y, int body_frames, bool rail_approaching, float rail_dist01)
{
	if (body_frames <= 1) return 0;
	double const safe_clock = std::isfinite(clock_s) ? clock_s : 0.0;
	double const phase = Intersection_Phase_Offset(cell_x, cell_y);
	int frame = 0;

	switch (mode) {
	case Mode::CYCLE_EW: {
		// 14.0s synchronized cycle: EW green [0,5.2), amber [5.2,6.5), red [6.5,13.5), all-red [13.5,14.0).
		double const t = Wrap_Positive(safe_clock + phase * 14.0, 14.0);
		if (t < 5.2) frame = 0;
		else if (t < 6.5) frame = 1;
		else if (t < 13.5) frame = 2;
		else frame = 3;
		break;
	}
	case Mode::CYCLE_NS: {
		// Opposite 14.0s phase: red [0,7.0), NS green [7.0,12.2), amber [12.2,13.5), all-red [13.5,14.0).
		double const t = Wrap_Positive(safe_clock + phase * 14.0, 14.0);
		if (t < 7.0) frame = 2;
		else if (t < 12.2) frame = 0;
		else if (t < 13.5) frame = 1;
		else frame = 3;
		break;
	}
	case Mode::FLASH_RED:
	case Mode::FLASH_AMBER: {
		double const t = Wrap_Positive(safe_clock + phase, 1.0);
		frame = (t < 0.5) ? 0 : 1;
		break;
	}
	case Mode::SHORT_ERRATIC: {
		std::int64_t const bucket = static_cast<std::int64_t>(std::floor(safe_clock / 0.18));
		std::uint32_t const h = Hash_U32(static_cast<std::uint32_t>(cell_x) * 374761393u
			^ static_cast<std::uint32_t>(cell_y) * 668265263u
			^ static_cast<std::uint32_t>(bucket) * 2246822519u);
		static constexpr int PATTERN[16] = { 2, 2, 0, 2, 1, 2, 3, 2, 0, 1, 2, 2, 3, 2, 2, 0 };
		frame = PATTERN[h & 15u];
		break;
	}
	case Mode::BC_PED_EW:
	case Mode::BC_PED_NS: {
		// BC MVA s.131 24.0s pedestrian-controlled cycle: 1 Hz flashing green rest [0,14.0).
		double const t = Wrap_Positive(safe_clock + phase * 24.0, 24.0);
		if (t < 14.0) frame = (Wrap_Positive(t, 1.0) < 0.5) ? 0 : 1;
		else if (t < 16.0) frame = 2;
		else if (t < 17.5) frame = 3;
		else if (t < 21.0) frame = 4;
		else frame = 5;
		break;
	}
	case Mode::SPECIAL_XWALK: {
		double const t = Wrap_Positive(safe_clock + phase, 1.0);
		frame = (t < 0.5) ? 0 : 1;
		break;
	}
	case Mode::RAIL_GATE: {
		if (!rail_approaching) {
			frame = 0;
		} else if (rail_dist01 > 0.72f) {
			frame = 1;
		} else {
			double const t = Wrap_Positive(safe_clock * 1.1, 1.0);
			frame = (t < 0.5) ? 2 : 3;
		}
		break;
	}
	case Mode::RAIL_STUCK: {
		double const t = Wrap_Positive(safe_clock * 1.1 + phase, 1.0);
		frame = (t < 0.5) ? 0 : 1;
		break;
	}
	case Mode::DEAD:
	case Mode::STATIC:
	case Mode::NONE:
	default:
		frame = 0;
		break;
	}

	return std::clamp(frame, 0, body_frames - 1);
}

inline void Light_Tint(Mode mode, int frame, float & r, float & g, float & b, float & share)
{
	r = 0.0f;
	g = 0.0f;
	b = 0.0f;
	share = 0.0f;

	switch (mode) {
	case Mode::CYCLE_EW:
	case Mode::CYCLE_NS:
		if (frame == 0) {
			r = 0.16f; g = 0.96f; b = 0.53f; share = 0.90f;
		} else if (frame == 1) {
			r = 1.00f; g = 0.73f; b = 0.14f; share = 0.95f;
		} else {
			r = 1.00f; g = 0.19f; b = 0.15f; share = 0.95f;
		}
		break;
	case Mode::FLASH_RED:
		if (frame == 0) {
			r = 1.00f; g = 0.19f; b = 0.15f; share = 0.95f;
		}
		break;
	case Mode::FLASH_AMBER:
		if (frame == 0) {
			r = 1.00f; g = 0.73f; b = 0.14f; share = 0.95f;
		}
		break;
	case Mode::SHORT_ERRATIC:
		if (frame == 0) {
			r = 1.00f; g = 0.73f; b = 0.14f; share = 0.55f;
		} else if (frame == 1) {
			r = 1.00f; g = 0.48f; b = 0.16f; share = 1.00f;
		} else if (frame == 3) {
			r = 1.00f; g = 0.19f; b = 0.15f; share = 0.50f;
		}
		break;
	case Mode::BC_PED_EW:
	case Mode::BC_PED_NS:
		if (frame == 0 || frame == 2) {
			r = 0.16f; g = 0.96f; b = 0.53f; share = 0.90f;
		} else if (frame == 3) {
			r = 1.00f; g = 0.73f; b = 0.14f; share = 0.95f;
		} else if (frame == 4 || frame == 5) {
			r = 1.00f; g = 0.19f; b = 0.15f; share = 0.95f;
		}
		break;
	case Mode::SPECIAL_XWALK:
		r = 0.95f; g = 0.94f; b = 0.86f; share = 0.92f;
		break;
	case Mode::RAIL_GATE:
		if (frame >= 1) {
			r = 1.00f; g = 0.19f; b = 0.15f; share = 0.95f;
		}
		break;
	case Mode::RAIL_STUCK:
		r = 1.00f; g = 0.19f; b = 0.15f; share = 0.85f;
		break;
	case Mode::DEAD:
	case Mode::STATIC:
	case Mode::NONE:
	default:
		break;
	}
}

inline bool Match_Prefix_Number(char const * name, char const * prefix, int min_num, int max_num, int & num_out)
{
	if (name == nullptr || prefix == nullptr) return false;
	int i = 0;
	for (; prefix[i] != '\0'; ++i) {
		if (std::toupper(static_cast<unsigned char>(name[i])) != prefix[i]) {
			return false;
		}
	}
	if (std::isdigit(static_cast<unsigned char>(name[i])) == 0 || std::isdigit(static_cast<unsigned char>(name[i + 1])) == 0) {
		return false;
	}
	int const number = (name[i] - '0') * 10 + (name[i + 1] - '0');
	if (number < min_num || number > max_num) {
		return false;
	}
	num_out = number;
	return true;
}

// Tokyo places poles diagonally outside the corners, starting in the northwest and proceeding counterclockwise.
template<typename WidthAt>
inline void Tokyo_Junction_Origin(char const * name, int & x, int & y, WidthAt width_at)
{
	int number = 0;
	if (!Match_Prefix_Number(name, "TKYSIGN", 1, 4, number) || name[9] != '\0') return;
	bool const east = number >= 3;
	bool const south = number == 2 || number == 3;
	int const width = width_at(x + (east ? -1 : 1), y + (south ? -1 : 1));
	if (width == 2 || width == 3) {
		x += east ? -width : 1;
		y += south ? -width : 1;
	}
}


inline bool Signal_Arm(char const * name, int & x, int & y)
{
	int num = 0;
	bool matched = Match_Prefix_Number(name, "PNWTRF", 1, 16, num)
		|| Match_Prefix_Number(name, "TKYSIGN", 1, 4, num)
		|| Match_Prefix_Number(name, "PNWPED", 1, 4, num)
		|| Match_Prefix_Number(name, "PNWSPX", 1, 2, num)
		|| Match_Prefix_Number(name, "PNWXNG", 1, 4, num)
		|| Match_Prefix_Number(name, "TKYSIGN", 1, 4, num)
		|| Match_Prefix_Number(name, "TKYXNG", 1, 4, num);
	if (!matched) {
		return false;
	}
	static constexpr int WAY[4][2] = { { 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 } };
	x = WAY[(num - 1) % 4][0];
	y = WAY[(num - 1) % 4][1];
	return true;
}

inline bool Is_Rail_Crossing_Prop(char const * name)
{
	int num = 0;
	if (Match_Prefix_Number(name, "PNWXNG", 1, 8, num)
		|| Match_Prefix_Number(name, "TKYXNG", 1, 4, num)) {
		return true;
	}
	if (name == nullptr) {
		return false;
	}
	auto eq = [](char const * a, char const * b) {
		while (*a != '\0' && *b != '\0') {
			if (std::toupper(static_cast<unsigned char>(*a)) != std::toupper(static_cast<unsigned char>(*b))) {
				return false;
			}
			++a;
			++b;
		}
		return *a == '\0' && *b == '\0';
	};
	return eq(name, "JPSB61") || eq(name, "JPSB61R") || eq(name, "JPSB62") || eq(name, "JPSB62R");
}

// Overhead railway spans and catenary structures (e.g. Kosenkyo pedestrian overpass JPRP10/10B,
// overhead catenary masts/portals/wires JPRC01..04[B]) carry occ=0 so trains pass beneath them,
// but must render ABOVE rolling stock instead of flattening onto the ground plane.
inline bool Is_Rail_Overhead_Prop(char const * name, bool * is_span = nullptr)
{
	if (is_span != nullptr) {
		*is_span = false;
	}
	if (name == nullptr) {
		return false;
	}
	auto is_dir_end = [](char c) {
		return c == '\0' || c == 'B' || c == 'b';
	};
	if (Equals_CI(name, "JPRP10") || Equals_CI(name, "JPRP10B")) {
		if (is_span != nullptr) {
			*is_span = true;
		}
		return true;
	}
	if ((name[0] == 'J' || name[0] == 'j')
		&& (name[1] == 'P' || name[1] == 'p')
		&& (name[2] == 'R' || name[2] == 'r')
		&& (name[3] == 'C' || name[3] == 'c')) {
		bool const is_01_04 = (name[4] == '0' && name[5] >= '1' && name[5] <= '4');
		bool const is_09_10 = ((name[4] == '0' && name[5] == '9') || (name[4] == '1' && name[5] == '0'));
		if ((is_01_04 || is_09_10) && is_dir_end(name[6]) && (name[6] == '\0' || name[7] == '\0')) {
			if (is_span != nullptr && (is_09_10 || name[5] == '4')) {
				*is_span = true;
			}
			return true;
		}
	}
	return false;
}

}
