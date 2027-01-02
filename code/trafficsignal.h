/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic state machine for British Columbia traffic signals, controlled crossings,
// and Canadian railway grade crossings.
//
// The lights that cars and people obey (Cross_Signal, Walk_Signal) count whole ticks. The simulation asks with its own tick,
// the picture and the lamp light with the tick the frame shows, so all of them see the same light. The rest is presentation.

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
	RAIL_BLOCK,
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
	if (Equals_CI(value, "rail_block")) return Mode::RAIL_BLOCK;
	if (Equals_CI(value, "dead")) return Mode::DEAD;
	if (Equals_CI(value, "static")) return Mode::STATIC;
	return Mode::NONE;
}

inline bool Is_Active_Mode(Mode mode)
{
	return mode >= Mode::CYCLE_EW && mode <= Mode::RAIL_BLOCK;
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
inline std::uint32_t Intersection_Phase_Bits(int cell_x, int cell_y)
{
	int const gx = (cell_x >= 0) ? (cell_x / 6) : ((cell_x - 5) / 6);
	int const gy = (cell_y >= 0) ? (cell_y / 6) : ((cell_y - 5) / 6);
	return Hash_U32(static_cast<std::uint32_t>(gx) * 73856093u ^ static_cast<std::uint32_t>(gy) * 19349663u ^ 0x54524631u) & 0xFFFFFFu;
}


inline double Intersection_Phase_Offset(int cell_x, int cell_y)
{
	return static_cast<double>(Intersection_Phase_Bits(cell_x, cell_y)) / static_cast<double>(0x1000000);
}


constexpr int CLOCK_TICKS = 15;			// One second.
constexpr int CROSS_CYCLE_TICKS = 210;		// Both roads of a junction have had their turn.
constexpr int WALK_CYCLE_TICKS = 360;		// A crossing between junctions.

enum class Axis : unsigned char
{
	ALONG_X,
	ALONG_Y
};

enum class Light : unsigned char
{
	GREEN,
	AMBER,
	RED
};

struct Signal
{
	Light Colour = Light::GREEN;	// What the cars see.
	bool Walk = false;				// The walking man: people may step off the kerb across this road.
	int Rest = 0;					// Ticks until the colour changes.
	int Frame = 0;					// The picture of the pole.
};


constexpr Axis Other_Axis(Axis axis)
{
	return axis == Axis::ALONG_X ? Axis::ALONG_Y : Axis::ALONG_X;
}


// Stateless Tokyo arterial green wave progression: ((origin_x + origin_y) * 6) % cycle.
// Preserves the PNW 6x6 intersection hash for non-Tokyo theaters.
inline int Tokyo_Green_Wave_Phase(int origin_x, int origin_y, int cycle = CROSS_CYCLE_TICKS)
{
	if (cycle <= 0) return 0;
	int const raw = (origin_x + origin_y) * 6;
	int const p = raw % cycle;
	return p < 0 ? p + cycle : p;
}


inline int Cycle_Tick(int origin_x, int origin_y, std::int64_t tick, int cycle, bool tokyo_green_wave = false)
{
	std::int64_t const phase = tokyo_green_wave
		? static_cast<std::int64_t>(Tokyo_Green_Wave_Phase(origin_x, origin_y, cycle))
		: ((static_cast<std::int64_t>(Intersection_Phase_Bits(origin_x, origin_y)) * cycle) >> 24);
	std::int64_t const at = (tick + phase) % cycle;
	return static_cast<int>(at < 0 ? at + cycle : at);
}


/// <summary>
/// The light of a junction for the traffic along one road. Each road has green for 78 ticks and amber for 20, and the other
/// follows 7 ticks later.
/// </summary>
/// <param name="origin_x">The junction's northwest cell.</param>
/// <param name="origin_y">The junction's northwest cell.</param>
/// <param name="approach">The way the traffic goes.</param>
/// <param name="tick">The tick of the simulation, or the one the picture shows.</param>
inline Signal Cross_Signal(int origin_x, int origin_y, Axis approach, std::int64_t tick, bool tokyo_green_wave = false)
{
	constexpr int GREEN_ENDS = 78;
	constexpr int AMBER_ENDS = 98;
	constexpr int CLEAR = 7;
	constexpr int HALF = CROSS_CYCLE_TICKS / 2;

	int const both = Cycle_Tick(origin_x, origin_y, tick, CROSS_CYCLE_TICKS, tokyo_green_wave);
	int const at = approach == Axis::ALONG_X ? both : (both + HALF) % CROSS_CYCLE_TICKS;
	Signal signal;
	if (at < GREEN_ENDS) {
		signal.Rest = GREEN_ENDS - at;
	} else if (at < AMBER_ENDS) {
		signal.Colour = Light::AMBER;
		signal.Rest = AMBER_ENDS - at;
		signal.Frame = 1;
	} else {
		signal.Colour = Light::RED;
		signal.Walk = at >= AMBER_ENDS + CLEAR;
		signal.Rest = CROSS_CYCLE_TICKS - at;
		signal.Frame = both >= HALF + AMBER_ENDS ? 3 : 2;
	}
	return signal;
}


/// <summary>
/// The light of a crossing between junctions. The green flashes until the light is about to change; the people have the walking
/// man for the first half of the red and the flashing hand for the rest.
/// </summary>
inline Signal Walk_Signal(int origin_x, int origin_y, std::int64_t tick, bool tokyo_green_wave = false)
{
	constexpr int FLASH_ENDS = 210;
	constexpr int GREEN_ENDS = 240;
	constexpr int AMBER_ENDS = 263;
	constexpr int WALK_ENDS = 315;

	int const at = Cycle_Tick(origin_x, origin_y, tick, WALK_CYCLE_TICKS, tokyo_green_wave);
	Signal signal;
	if (at < GREEN_ENDS) {
		signal.Rest = GREEN_ENDS - at;
		signal.Frame = at >= FLASH_ENDS ? 2 : at % CLOCK_TICKS < 8 ? 0 : 1;
	} else if (at < AMBER_ENDS) {
		signal.Colour = Light::AMBER;
		signal.Rest = AMBER_ENDS - at;
		signal.Frame = 3;
	} else {
		signal.Colour = Light::RED;
		signal.Walk = at < WALK_ENDS;
		signal.Rest = WALK_CYCLE_TICKS - at;
		signal.Frame = signal.Walk ? 4 : 5;
	}
	return signal;
}


/// <summary>
/// May somebody who needs so many ticks for the road step off the kerb now?
/// </summary>
constexpr bool May_Step_Off(Signal const & signal, int ticks_across)
{
	return signal.Walk && signal.Rest >= ticks_across;
}


inline bool Is_Cross_Mode(Mode mode)
{
	return mode == Mode::CYCLE_EW || mode == Mode::CYCLE_NS;
}


inline bool Is_Walk_Mode(Mode mode)
{
	return mode == Mode::BC_PED_EW || mode == Mode::BC_PED_NS;
}

inline int Rail_Block_Frame(int aspect, int body_frames)
{
	if (body_frames <= 1) return 0;
	return std::clamp(aspect, 0, body_frames - 1);
}

inline int Frame_Of(Mode mode, double clock_s, int cell_x, int cell_y, int body_frames, bool rail_approaching, float rail_dist01)
{
	if (body_frames <= 1) return 0;
	double const safe_clock = std::isfinite(clock_s) ? clock_s : 0.0;
	double const phase = Intersection_Phase_Offset(cell_x, cell_y);
	std::int64_t const tick = static_cast<std::int64_t>(std::floor(safe_clock * CLOCK_TICKS + 1.0e-6));
	int frame = 0;

	switch (mode) {
	case Mode::CYCLE_EW:
	case Mode::CYCLE_NS:
		frame = Cross_Signal(cell_x, cell_y, mode == Mode::CYCLE_EW ? Axis::ALONG_X : Axis::ALONG_Y, tick).Frame;
		break;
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
	case Mode::BC_PED_NS:
		frame = Walk_Signal(cell_x, cell_y, tick).Frame;
		break;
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
			// Unified 1.15 Hz twin-lamp crossing cadence matching RailFX::Crossing_Pulse.
			double const t = Wrap_Positive(safe_clock * 1.15, 1.0);
			frame = (t < 0.5) ? 2 : 3;
		}
		break;
	}
	case Mode::RAIL_STUCK: {
		double const t = Wrap_Positive(safe_clock * 1.15 + phase, 1.0);
		frame = (t < 0.5) ? 0 : 1;
		break;
	}
	case Mode::RAIL_BLOCK:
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
	case Mode::RAIL_BLOCK:
		if (frame == 0) {
			r = 0.16f; g = 0.96f; b = 0.53f; share = 0.90f;
		} else if (frame == 1) {
			r = 1.00f; g = 0.73f; b = 0.14f; share = 0.95f;
		} else {
			r = 1.00f; g = 0.19f; b = 0.15f; share = 0.95f;
		}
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

// Generated crossings use the four facing variants in E, N, W, S order.
inline char const * PNW_Pedestrian_Pole(int lanes, int facing)
{
	static constexpr char const * POLES[] = {"PNWPED01", "PNWPED02", "PNWPED03", "PNWPED04"};
	return lanes >= 2 && facing >= 0 && facing < 4 ? POLES[facing] : nullptr;
}


inline bool Pedestrian_Indicator(char const * name)
{
	int num = 0;
	return Match_Prefix_Number(name, "PNWPED", 1, 4, num)
		|| Match_Prefix_Number(name, "PNWSPX", 1, 2, num)
		|| Match_Prefix_Number(name, "TKYPED", 1, 4, num);
}


inline bool Is_Stop_Sign_Prop(char const * name)
{
	int num = 0;
	return Match_Prefix_Number(name, "TKYSTOP", 1, 4, num)
		|| Match_Prefix_Number(name, "TKYSGN", 1, 2, num);
}


// True when the roadside stop sign (placed on driver's LHT left curb) governs an approach along (dx, dy).
inline bool Stop_Sign_Matches_Approach(char const * name, int dx, int dy)
{
	if ((dx == 0) == (dy == 0)) {
		return false;
	}
	int num = 0;
	if (Match_Prefix_Number(name, "TKYSTOP", 1, 4, num)) {
		if (dy < 0) return num == 1;		// Northbound (-Y): TKYSTOP01 on West curb
		if (dx < 0) return num == 2;		// Westbound  (-X): TKYSTOP02 on South curb
		if (dy > 0) return num == 3;		// Southbound (+Y): TKYSTOP03 on East curb
		if (dx > 0) return num == 4;		// Eastbound  (+X): TKYSTOP04 on North curb
		return false;
	}
	if (Match_Prefix_Number(name, "TKYSGN", 1, 2, num)) {
		return (dy != 0 && num == 1) || (dx != 0 && num == 2);
	}
	return false;
}


inline bool Signal_Arm(char const * name, int & x, int & y)
{
	int num = 0;
	bool matched = Match_Prefix_Number(name, "PNWTRF", 1, 16, num)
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


// A junction, or the zebra of a crossing between junctions, as its tile lies on the road. No width: neither.
struct Site
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;

	bool Is_Any(void) const { return Width > 0; }
	bool Is_Junction(void) const { return Width > 1 && Height > 1; }
	bool operator==(Site const &) const = default;
};

struct Pole
{
	Mode Kind = Mode::NONE;
	char const * Name = nullptr;
};

// Outside the corners in the order of the pole numbers: northwest, southwest, southeast, northeast.
constexpr int CORNERS[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };


/// <summary>
/// Which junction or crossing does a pole belong to? It stands diagonally outside a corner, by its number in a certain one; two
/// junctions close together would else both claim it. A turned copy of a map has poles at other corners.
/// </summary>
/// <param name="site_at">Fetches the Site a cell is part of.</param>
/// <returns>Returns with the site, or one without a width.</returns>
template<typename SiteAt>
inline Site Site_Of_Pole(Pole const & pole, int x, int y, SiteAt site_at)
{
	if (!Is_Cross_Mode(pole.Kind) && !Is_Walk_Mode(pole.Kind)) return Site();
	int number = 0;
	bool const numbered = Match_Prefix_Number(pole.Name, "TKYSIGN", 1, 4, number)
		|| Match_Prefix_Number(pole.Name, "PNWTRF", 1, 4, number)
		|| Match_Prefix_Number(pole.Name, "TKYPED", 1, 4, number);
	for (int i = 0; i < 4; ++i) {
		int const corner = numbered ? (number - 1 + i) % 4 : i;
		int const out_x = CORNERS[corner][0];
		int const out_y = CORNERS[corner][1];
		Site const site = site_at(x - out_x, y - out_y);
		if (site.Is_Any() && site.Is_Junction() == Is_Cross_Mode(pole.Kind)
			&& x == (out_x < 0 ? site.X - 1 : site.X + site.Width) && y == (out_y < 0 ? site.Y - 1 : site.Y + site.Height)) {
			return site;
		}
	}
	return Site();
}


/// <summary>
/// The light of a junction or crossing for the traffic along one road, whichever of its poles still stand.
/// </summary>
/// <param name="pole_at">Fetches the Pole in a cell.</param>
/// <returns>bool; Is there a light?</returns>
template<typename SiteAt, typename PoleAt>
inline bool Site_Signal(Site const & site, Axis approach, std::int64_t tick, SiteAt site_at, PoleAt pole_at, Signal & signal, bool tokyo_green_wave = false)
{
	if (!site.Is_Any()) return false;
	for (auto const & corner : CORNERS) {
		int const x = corner[0] < 0 ? site.X - 1 : site.X + site.Width;
		int const y = corner[1] < 0 ? site.Y - 1 : site.Y + site.Height;
		Pole const pole = pole_at(x, y);
		if (!(Site_Of_Pole(pole, x, y, site_at) == site)) continue;
		if (Is_Walk_Mode(pole.Kind)) {
			signal = Walk_Signal(site.X, site.Y, tick, tokyo_green_wave);
			return true;
		}
		int arm_x = 0;
		int arm_y = 0;
		if (!Signal_Arm(pole.Name, arm_x, arm_y)) continue;
		// The arm reaches out over the road whose cars look at it, so it lies across their way.
		Axis const seen_by = arm_x != 0 ? Axis::ALONG_Y : Axis::ALONG_X;
		Axis const shows = pole.Kind == Mode::CYCLE_EW ? Axis::ALONG_X : Axis::ALONG_Y;
		signal = Cross_Signal(site.X, site.Y, seen_by == shows ? approach : Other_Axis(approach), tick, tokyo_green_wave);
		return true;
	}
	return false;
}


/// <summary>
/// What must a car in this cell stop for when its light is red? It stands before the zebra, which lies between it and the
/// junction. Inside a junction and on a zebra it drives on, unless the zebra is all the room there is behind another junction.
/// </summary>
/// <param name="dx">The way it goes, one cell along one axis.</param>
/// <param name="dy">The way it goes, one cell along one axis.</param>
template<typename SiteAt>
inline Site Stop_Before(int x, int y, int dx, int dy, SiteAt site_at)
{
	if ((dx == 0) == (dy == 0) || site_at(x, y).Is_Any()) return Site();
	Site const next = site_at(x + dx, y + dy);
	if (next.Is_Any()) {
		return !next.Is_Junction() || site_at(x - dx, y - dy).Is_Any() ? next : Site();
	}
	Site const beyond = site_at(x + 2 * dx, y + 2 * dy);
	return beyond.Is_Junction() ? beyond : Site();
}


/// <summary>
/// Whose light holds for somebody about to step on a cell of a road? That of the junction at whose arm, up to two cells out, or in
/// whose middle it lies, or of the crossing.
/// </summary>
/// <param name="dx">The way they go.</param>
/// <param name="dy">The way they go.</param>
/// <param name="across">Receives the way the cars go which they walk across.</param>
template<typename SiteAt>
inline Site Crossed_Site(int x, int y, int dx, int dy, SiteAt site_at, Axis & across)
{
	Site const here = site_at(x, y);
	if (here.Is_Any()) {
		across = here.Is_Junction() ? ((dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? Axis::ALONG_Y : Axis::ALONG_X)
			: here.Width > here.Height ? Axis::ALONG_Y : Axis::ALONG_X;
		return here;
	}
	for (int out = 1; out <= 2; ++out) {
		for (int side = 0; side < 4; ++side) {
			static constexpr int WAY[4][2] = { { 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 } };
			Site const site = site_at(x + WAY[side][0] * out, y + WAY[side][1] * out);
			if (site.Is_Any()) {
				across = WAY[side][0] != 0 ? Axis::ALONG_X : Axis::ALONG_Y;
				return site;
			}
		}
	}
	return Site();
}


/// <summary>
/// Must a car wait here for its light? It stops for amber as well: it is asked only while it can still halt in its cell.
/// </summary>
template<typename SiteAt, typename PoleAt>
inline bool Car_Must_Wait(int x, int y, int dx, int dy, std::int64_t tick, SiteAt site_at, PoleAt pole_at, bool tokyo_green_wave = false)
{
	Signal signal;
	return Site_Signal(Stop_Before(x, y, dx, dy, site_at), dx != 0 ? Axis::ALONG_X : Axis::ALONG_Y, tick, site_at, pole_at, signal, tokyo_green_wave)
		&& signal.Colour != Light::GREEN;
}


/// <summary>
/// Must somebody wait before stepping on this cell of a road?
/// </summary>
/// <param name="ticks_per_cell">How long they take for a cell. Nobody starts who would not reach the other side in time.</param>
/// <param name="speed">Leptons a tick. Above 0 it tells how long a step across a corner takes, which is longer than one along a side.</param>
template<typename SiteAt, typename PoleAt>
inline bool Walker_Must_Wait(int x, int y, int dx, int dy, int ticks_per_cell, std::int64_t tick, SiteAt site_at, PoleAt pole_at, int speed = 0, bool tokyo_green_wave = false)
{
	Axis across = Axis::ALONG_X;
	Site const site = Crossed_Site(x, y, dx, dy, site_at, across);
	Signal signal;
	if (!Site_Signal(site, across, tick, site_at, pole_at, signal, tokyo_green_wave)) return false;
	constexpr int LONGEST = 90;		// The slowest on the widest road would else never find the time.
	int const cells = across == Axis::ALONG_X ? site.Height : site.Width;
	if (speed > 0) {
		int const component = across == Axis::ALONG_X ? dy : dx;
		int const step = std::max(1, (component < 0 ? -component : component) * speed / 256);
		ticks_per_cell = (256 + step - 1) / step;
	}
	return !May_Step_Off(signal, std::min(cells * ticks_per_cell, LONGEST));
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
	return Equals_CI(name, "JPSB61") || Equals_CI(name, "JPSB61R")
		|| Equals_CI(name, "JPSB62") || Equals_CI(name, "JPSB62R")
		|| Equals_CI(name, "TKGATE") || Equals_CI(name, "TKGATE_E")
		|| Equals_CI(name, "JPGATE") || Equals_CI(name, "JPGATE_E");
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
