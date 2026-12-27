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
#include <cctype>
#include <iterator>

/*
 * Tunnel roofs: the animations a tunnel tile attaches to its cell, four for each family of tunnels. 01 and 02 cover the
 * back views (dtunn01/02), 03 and 04 the front views (dtunn03/04), whose roof continues the plateau over the mouth. The
 * families of the sets 115 to 118 have front roofs alone.
 */
namespace TunnelRoof
{
	// The names of the roofs without their number: stock, sets 115..118 (tunnelset.h), then rail/Tokyo sets 215..222.
	constexpr char const * STEMS[] = {
		"TUNTOP0", "PTOPA0", "PTOPB0", "PTOPC0", "PTOPD0",
		"RTTOPA0", "RTTOPB0", "RTTOPC0",
		"HRTOPA0", "HRTOPB0", "HRTOPC0",
		"TKTOPD0", "HKTOPD0"
	};

	// 1..4 for the roofs 01..04 of any family, else 0. Family is the place of its stem, -1 for none.
	inline int Roof_Number(char const * name, int * family = nullptr)
	{
		if (family != nullptr) {
			*family = -1;
		}
		if (name == nullptr) {
			return 0;
		}
		for (int f = 0; f < int(std::size(STEMS)); ++f) {
			char const * const stem = STEMS[f];
			int i = 0;
			while (stem[i] != '\0' && std::toupper(static_cast<unsigned char>(name[i])) == stem[i]) {
				++i;
			}
			if (stem[i] == '\0') {
				bool const is_roof = name[i] >= '1' && name[i] <= '4' && name[i + 1] == '\0';
				if (is_roof && family != nullptr) {
					*family = f;
				}
				return is_roof ? name[i] - '0' : 0;
			}
		}
		return 0;
	}

	inline int Family_Of(char const * name)
	{
		int family = -1;
		Roof_Number(name, &family);
		return family;
	}

	// 0 none, 1 back roof (01, 02), 2 front roof (03, 04).
	inline int Kind_Of(char const * name)
	{
		return (Roof_Number(name) + 1) / 2;
	}

	inline bool Is_Roof(char const * name)
	{
		return Roof_Number(name) != 0;
	}

	// No tile set of the theatre attaches this roof.
	constexpr int NO_THEATRE_ZADJUST = -0x7fffffff;

	/*
	 * The depth offset a roof is drawn with (presentation only). cell.cpp attaches every roof at -45 and the
	 * anim saves that value and feeds it to the sync checksum, so it stays as it is. A front roof is drawn at
	 * its theatre's ZAdjust instead (-100 in every stock theatre): anything shallower lets the top rows of the
	 * tunnel tile's black interior art win the depth test along the roof's far edge (item 23a). Taking it at
	 * draw time also mends roofs restored from saves made before the fix.
	 */
	inline int Draw_ZAdjust(int kind, int saved_zadjust, int theatre_zadjust)
	{
		if (kind == 2 && theatre_zadjust != NO_THEATRE_ZADJUST) {
			return theatre_zadjust;
		}
		return saved_zadjust;
	}

	/*
	 * Light, sun and ground per pixel (tunnelroofgpu.cpp, fs_gpusprite.sc "Tunnel roofs"; presentation only). A roof
	 * lies on the plateau the tunnel runs through: a front roof's anchor cell is on it, a back roof's anchor is the
	 * tunnel cell BACK_DEPTH levels below it.
	 */
	constexpr int BACK_DEPTH = 4;
	constexpr int MAX_SLOTS = 16;			// Roofs lit per pixel per frame; the rest draw unshaded through their anchor's light.
	constexpr int GRID = 4;					// Sun grid samples per axis over a roof's footprint on the plateau.
	constexpr int LEVEL_PX = 15;			// Screen pixels per height level.

	inline int Back_Depth(char const * name)
	{
		if (name != nullptr) {
			unsigned char const c0 = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(name[0])));
			unsigned char const c1 = static_cast<unsigned char>(std::toupper(static_cast<unsigned char>(name[1])));
			if ((c0 == 'H' && c1 == 'R') || (c0 == 'H' && c1 == 'K')) {
				return 2;
			}
		}
		return BACK_DEPTH;
	}

	inline int Plateau_Level(int kind, int anchor_level)
	{
		return (kind == 1) ? anchor_level + BACK_DEPTH : anchor_level;
	}

	inline int Plateau_Level(char const * name, int anchor_level)
	{
		int const kind = Kind_Of(name);
		return (kind == 1) ? anchor_level + Back_Depth(name) : anchor_level;
	}

	// The record's code in parameter texel 4 w: 2 + slot + 16 level + 512 (ground class + 1). Other records keep
	// an object light's share there (-1 .. 1), so a code is always 2 or more.
	inline float Pack_Code(int slot, int level, int ground_class)
	{
		int const s = (slot < 0) ? 0 : ((slot >= 16) ? 15 : slot);
		int const l = (level < 0) ? 0 : ((level > 31) ? 31 : level);
		int const c = (ground_class < -1) ? -1 : ((ground_class > 15) ? 15 : ground_class);
		return float(2 + s + 16 * l + 512 * (c + 1));
	}

	inline void Unpack_Code(float code, int & slot, int & level, int & ground_class)
	{
		int const v = int(code + 0.5f) - 2;
		slot = v % 16;
		level = (v / 16) % 32;
		ground_class = v / 512 - 1;
	}

	/*
	 * The map offset in cells (dx_cells along X, dy_cells along Y) of the screen pixel (dx, dy) away from a point
	 * drawn at height level `from`, taken on the plane at level `to` (the terrain shader's extra-image placement).
	 */
	inline void Screen_To_Map(float dx, float dy, float from, float to, float & dx_cells, float & dy_cells)
	{
		float const by = dy + (to - from) * float(LEVEL_PX);
		dx_cells = by * (1.0f / 24.0f) + dx * (1.0f / 48.0f);
		dy_cells = by * (1.0f / 24.0f) - dx * (1.0f / 48.0f);
	}

	/*
	 * The ground band of a roof's art (FIX b of the diagnosis's challenge). The band of rubble and ground lies over the
	 * tunnel's own cells, so the map cannot tell it from the slab; the split is a property of the art. Each roof's
	 * frame 0 is split by straight lines in its own pixels (lx, ly from the frame rectangle's top left, pixel centres),
	 * fitted to TUNTOP01-04 in both theatres (same rectangles), and for the narrower roofs of the sets 115 to 118 to theirs: side(l) = smoothstep(-w, w, a lx + b ly + c), and
	 *   band = max(side(line 1), side(line 2)) * side(gate).
	 * Front roofs: one line along the slab's far edge. Back roofs: the block top's long edge and its end; the gate keeps
	 * the block's vertical end face out of the band. Unused lines are (0, 0, -1, 1) (never band) and (0, 0, 1, 1) (always).
	 * BAND_LINE_FLOATS per roof: line 1, line 2, gate, each a, b, c, w.
	 */
	constexpr int BAND_LINE_FLOATS = 12;

	inline bool Band_Lines(char const * name, float (&out)[BAND_LINE_FLOATS])
	{
		static float const lines[8][BAND_LINE_FLOATS] = {
			{ 1.0f, 2.0f, -158.0f, 6.0f,   1.0f, 0.0f, -108.0f, 3.0f,   1.0f, 0.0f, -32.0f, 1.5f },	// TUNTOP01: block top x + 2y < 158, x < 108; face x < 32
			{ -1.0f, 2.0f, 20.0f, 6.0f,   -1.0f, 0.0f, 66.0f, 3.0f,   -1.0f, 0.0f, 143.0f, 1.5f },	// TUNTOP02: mirrored: 2y - x < -20, x > 66; face x > 143
			{ -1.0f, -2.0f, 124.0f, 8.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// TUNTOP03: band x + 2y < 124
			{ 1.0f, -2.0f, -25.0f, 8.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// TUNTOP04: band 2y - x < -25
			{ -1.0f, -2.0f, 163.2f, 6.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// PTOPA03, over two lanes
			{ 1.0f, -2.0f, 49.2f, 6.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// PTOPA04
			{ -1.0f, -2.0f, 139.2f, 6.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// PTOPB03 to PTOPD03, over one lane
			{ 1.0f, -2.0f, 49.2f, 6.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// PTOPB04 to PTOPD04
		};
		int const number = Roof_Number(name);
		int const family = Family_Of(name);
		if (number < 1 || (family >= 1 && family <= 4 && number < 3)) {
			return false;
		}
		int const line = (family == 0 || (family >= 5 && number <= 2))
			? (number - 1)
			: (number + (family == 1 ? 1 : 3));
		for (int i = 0; i < BAND_LINE_FLOATS; ++i) {
			out[i] = lines[line][i];
		}
		return true;
	}

	// The shader's band weight (fs_gpusprite.sc Roof_Band) at frame pixel centre (lx, ly).
	inline float Band_Weight(float const (&l)[BAND_LINE_FLOATS], float lx, float ly)
	{
		auto side = [&](int k) {
			float const w = l[k + 3];
			float const t = std::clamp((l[k] * lx + l[k + 1] * ly + l[k + 2] + w) / (2.0f * w), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		};
		return std::max(side(0), side(4)) * side(8);
	}
}
