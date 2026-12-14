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

/*
 * Tunnel roofs: the TUNTOP01..04 animations a tunnel tile attaches to its cell. 01 and 02 cover the back
 * views (dtunn01/02), 03 and 04 the front views (dtunn03/04), whose roof continues the plateau over the
 * mouth.
 */
namespace TunnelRoof
{
	// 0 none, 1 back roof (TUNTOP01, TUNTOP02), 2 front roof (TUNTOP03, TUNTOP04).
	inline int Kind_Of(char const * name)
	{
		if (name == nullptr) {
			return 0;
		}
		char const * const stem = "TUNTOP0";
		for (int i = 0; i < 7; ++i) {
			if (std::toupper(static_cast<unsigned char>(name[i])) != stem[i]) {
				return 0;
			}
		}
		if (name[7] == '\0' || name[8] != '\0') {
			return 0;
		}
		switch (name[7]) {
			case '1':
			case '2':
				return 1;
			case '3':
			case '4':
				return 2;
			default:
				return 0;
		}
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

	inline int Plateau_Level(int kind, int anchor_level)
	{
		return (kind == 1) ? anchor_level + BACK_DEPTH : anchor_level;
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
	 * fitted to TUNTOP01-04 in both theatres (same rectangles): side(l) = smoothstep(-w, w, a lx + b ly + c), and
	 *   band = max(side(line 1), side(line 2)) * side(gate).
	 * Front roofs: one line along the slab's far edge. Back roofs: the block top's long edge and its end; the gate keeps
	 * the block's vertical end face out of the band. Unused lines are (0, 0, -1, 1) (never band) and (0, 0, 1, 1) (always).
	 * BAND_LINE_FLOATS per roof: line 1, line 2, gate, each a, b, c, w.
	 */
	constexpr int BAND_LINE_FLOATS = 12;

	// 1..4 for TUNTOP01..04, else 0.
	inline int Roof_Number(char const * name)
	{
		return (Kind_Of(name) != 0) ? (name[7] - '0') : 0;
	}

	inline bool Band_Lines(int number, float (&out)[BAND_LINE_FLOATS])
	{
		static float const lines[4][BAND_LINE_FLOATS] = {
			{ 1.0f, 2.0f, -158.0f, 6.0f,   1.0f, 0.0f, -108.0f, 3.0f,   1.0f, 0.0f, -32.0f, 1.5f },	// TUNTOP01: block top x + 2y < 158, x < 108; face x < 32
			{ -1.0f, 2.0f, 20.0f, 6.0f,   -1.0f, 0.0f, 66.0f, 3.0f,   -1.0f, 0.0f, 143.0f, 1.5f },	// TUNTOP02: mirrored: 2y - x < -20, x > 66; face x > 143
			{ -1.0f, -2.0f, 124.0f, 8.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// TUNTOP03: band x + 2y < 124
			{ 1.0f, -2.0f, -25.0f, 8.0f,   0.0f, 0.0f, -1.0f, 1.0f,   0.0f, 0.0f, 1.0f, 1.0f },	// TUNTOP04: band 2y - x < -25
		};
		if (number < 1 || number > 4) {
			return false;
		}
		for (int i = 0; i < BAND_LINE_FLOATS; ++i) {
			out[i] = lines[number - 1][i];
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
