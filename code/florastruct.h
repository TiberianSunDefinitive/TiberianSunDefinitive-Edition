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
#include <cmath>
#include <vector>

/*
 * The structure of a flora sprite (a tree, a Tiberium plant, a bush) read from the art itself: where its foot is, how
 * far the trunk rises and where the crown starts, how wide the crown is. The sway in fs_gpusprite.sc follows it (the
 * foot and trunk stay put, the crown and its outer branches move) and the baked material maps use the same rule
 * (tools/matbake/florastruct.py is the same algorithm in Python; keep them equal). Pure functions of the opaque mask, no
 * engine types, render-only (docs/gpu_flora_structure.md).
 *
 * All heights are rows above the bottom of the image's rectangle. The foot is the lowest opaque row.
 */
struct FloraStructure
{
	bool Valid;			// False: a sprite too small or too sparse to read (a pebble, a single twig); the sway keeps its old formula.
	int Base;			// Rows between the image bottom and the lowest opaque row (the planted foot).
	int Crown;			// Height of the lowest crown row's bottom edge (>= Base; equal to Base when the sprite is all crown, a bush).
	int Top;			// Height of the top edge of the highest opaque row.
	int Axis;			// Trunk axis: image column (x) of the foot.
	int TrunkHalf;		// Half the trunk's width in pixels.
	int CrownHalf;		// The crown's widest reach from the axis, either side.
	bool Bare;			// No crown was found (a dead tree, bare branches): Crown is the default split.
};

struct FloraStructureParams
{
	static constexpr int MIN_ROWS = 8;				// Fewer opaque rows than this: not a plant to analyse.
	static constexpr float TRUNK_FROM = 0.05f;		// The trunk reference rows lie 5 to 22 percent of the plant's height above the foot
	static constexpr float TRUNK_TO = 0.22f;		// (the roots flare below them, the crown starts above).
	static constexpr float CROWN_WIDTH = 2.2f;		// A row this many trunk widths wide (and at least CROWN_MARGIN px wider) starts the crown.
	static constexpr int CROWN_MARGIN = 6;
	static constexpr float BARE_SPLIT = 0.45f;		// No crown found: the crown is taken to start this share of the way up.
	static constexpr int BUSH_MIN_WIDTH = 12;		// ...and the sprite is at least this wide (a thin sprite of one width is a bare tree).
	static constexpr float BUSH_SHARE = 0.60f;		// The foot row is already this wide against the widest row: all crown.
};

/*
 * opaque: w * h, row-major, top row first, non-zero = opaque. Returns the structure of the sprite.
 */
inline FloraStructure Flora_Analyse(unsigned char const * opaque, int w, int h)
{
	FloraStructure out = { false, 0, 0, 0, 0, 0, 0, false };
	if (opaque == nullptr || w <= 0 || h <= 0) {
		return out;
	}
	std::vector<int> count(size_t(h), 0);
	std::vector<int> minx(size_t(h), w);
	std::vector<int> maxx(size_t(h), -1);
	int lowest = -1;
	int highest = -1;
	int widest = 0;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			if (opaque[size_t(y) * size_t(w) + size_t(x)] != 0) {
				count[size_t(y)]++;
				minx[size_t(y)] = std::min(minx[size_t(y)], x);
				maxx[size_t(y)] = std::max(maxx[size_t(y)], x);
			}
		}
		if (count[size_t(y)] > 0) {
			if (highest < 0) {
				highest = y;
			}
			lowest = y;
			widest = std::max(widest, count[size_t(y)]);
		}
	}
	if (lowest < 0) {
		return out;
	}
	int const rows = lowest - highest + 1;
	out.Base = h - 1 - lowest;
	out.Top = h - highest;
	if (rows < FloraStructureParams::MIN_ROWS) {
		out.Crown = out.Base;
		return out;
	}

	// The trunk's reference rows: the roots flare below, the crown spreads above.
	int const ref_lo = lowest - std::max(2, int(float(rows) * FloraStructureParams::TRUNK_TO + 0.5f));
	int const ref_hi = lowest - std::max(1, int(float(rows) * FloraStructureParams::TRUNK_FROM + 0.5f));
	std::vector<int> widths;
	long axis_sum = 0;
	long axis_n = 0;
	for (int y = std::max(ref_lo, highest); y <= ref_hi; y++) {
		if (count[size_t(y)] > 0) {
			widths.push_back(count[size_t(y)]);
			for (int x = minx[size_t(y)]; x <= maxx[size_t(y)]; x++) {
				if (opaque[size_t(y) * size_t(w) + size_t(x)] != 0) {
					axis_sum += x;
					axis_n++;
				}
			}
		}
	}
	if (widths.empty()) {
		widths.push_back(std::max(count[size_t(lowest)], 2));
		axis_sum = (minx[size_t(lowest)] + maxx[size_t(lowest)]) / 2;
		axis_n = 1;
	}
	std::sort(widths.begin(), widths.end());
	int const trunk_w = std::max(widths[widths.size() / 2], 2);
	out.Axis = int(axis_sum / axis_n);
	out.TrunkHalf = std::max(1, trunk_w / 2);

	// The crown starts at the first row, going up, that is much wider than the trunk for two rows running.
	int const limit = std::max(int(FloraStructureParams::CROWN_WIDTH * float(trunk_w) + 0.5f), trunk_w + FloraStructureParams::CROWN_MARGIN);
	int crown_row = -1;
	if (widest >= FloraStructureParams::BUSH_MIN_WIDTH && float(count[size_t(lowest)]) > FloraStructureParams::BUSH_SHARE * float(widest)) {
		crown_row = lowest;
	} else {
		for (int y = ref_hi; y > highest; y--) {
			if (count[size_t(y)] > limit && count[size_t(y - 1)] > limit) {
				crown_row = y;
				// Walk down while the rows below stay wide: the crown's own lowest row.
				while (crown_row + 1 <= lowest && count[size_t(crown_row + 1)] > limit) {
					crown_row++;
				}
				break;
			}
		}
	}
	if (crown_row < 0) {
		out.Bare = true;
		crown_row = lowest - int(float(rows) * FloraStructureParams::BARE_SPLIT + 0.5f);
		crown_row = std::clamp(crown_row, highest, lowest);
	}
	out.Crown = h - 1 - crown_row;
	int reach = 1;
	for (int y = highest; y <= crown_row; y++) {
		if (count[size_t(y)] > 0) {
			reach = std::max({ reach, out.Axis - minx[size_t(y)], maxx[size_t(y)] - out.Axis });
		}
	}
	out.CrownHalf = reach;
	out.Valid = true;
	return out;
}

/*
 * The structure in two floats for a sprite record's free parameter slots (exact: each is below 2^24), read back by
 * Flora_Unpack in the shader's own arithmetic (fs_gpusprite.sc Fx_Flora_Unpack):
 *   z = base + 256 crown + 65536 top           (each 0 .. 255, a taller sprite is clamped)
 *   w = axis + 256 crown half + 65536 trunk half + bit 23 for bare stems  (axis, crown half 0 .. 255, trunk half 0 .. 63)
 * z = 0 means no structure (the sway keeps its old formula).
 */
inline constexpr int FLORA_BARE_FLAG = 1 << 23;

inline void Flora_Pack(FloraStructure const & s, float & z, float & w)
{
	if (!s.Valid) {
		z = 0.0f;
		w = 0.0f;
		return;
	}
	int const top = std::clamp(s.Top, 1, 255);
	int const crown = std::clamp(s.Crown, 0, 255);
	int const base = std::clamp(s.Base, 0, 255);
	z = float(base + 256 * crown + 65536 * top);
	w = float(std::clamp(s.Axis, 0, 255) + 256 * std::clamp(s.CrownHalf, 0, 255) + 65536 * std::clamp(s.TrunkHalf, 0, 63)
		+ (s.Bare ? FLORA_BARE_FLAG : 0));
}

inline FloraStructure Flora_Unpack(float z, float w)
{
	FloraStructure s = { false, 0, 0, 0, 0, 0, 0, false };
	// These floats hold exact integers. Adding half a unit can round an odd axis up when bit 23 is set.
	int const iz = int(z);
	int const iw = int(w);
	s.Top = iz >> 16;
	if (s.Top <= 0) {
		return s;
	}
	s.Crown = (iz >> 8) & 255;
	s.Base = iz & 255;
	s.Axis = iw & 255;
	s.CrownHalf = (iw >> 8) & 255;
	s.TrunkHalf = (iw >> 16) & 63;
	s.Bare = (iw & FLORA_BARE_FLAG) != 0;
	s.Valid = true;
	return s;
}

/*
 * How far a pixel `rel` rows above the planted foot moves, as a share of the sprite's top movement 0..1, and how much more
 * or less the outer branches move than the crown's middle. Mirrors Fx_Flora_Profile in fs_gpusprite.sc.
 *   The trunk (foot to the crown's start) is rigid over its lower TRUNK_RIGID share and takes at most TRUNK_FLEX of the
 *   top movement at its head; the crown's movement then grows from that to the full movement at its top with CROWN_EXP.
 *   Across the crown the weight runs from OUTER_MIN on the trunk's axis to OUTER_MAX at the crown's edge.
 */
struct FloraSwayLook
{
	static constexpr float TRUNK_RIGID = 0.40f;
	static constexpr float TRUNK_FLEX = 0.10f;
	static constexpr float CROWN_EXP = 1.35f;
	static constexpr float OUTER_MIN = 0.70f;
	static constexpr float OUTER_MAX = 1.30f;
};

inline float Flora_Sway_Profile(FloraStructure const & s, float rel)
{
	float const trunk = float(std::max(s.Crown - s.Base, 0));
	float const total = float(std::max(s.Top - s.Base, 1));
	if (rel <= 0.0f) {
		return 0.0f;
	}
	if (rel < trunk) {
		float const t = std::clamp((rel / trunk - FloraSwayLook::TRUNK_RIGID) / (1.0f - FloraSwayLook::TRUNK_RIGID), 0.0f, 1.0f);
		return FloraSwayLook::TRUNK_FLEX * t * t;
	}
	float const span = std::max(total - trunk, 1.0f);
	float const c = std::clamp((rel - trunk) / span, 0.0f, 1.0f);
	float const grow = c * c * (3.0f - 2.0f * c) * 0.5f + c * 0.5f;		// Eases in, reaches 1 at the top.
	float const shaped = grow < 0.0001f ? 0.0f : std::pow(grow, FloraSwayLook::CROWN_EXP);
	return FloraSwayLook::TRUNK_FLEX + (1.0f - FloraSwayLook::TRUNK_FLEX) * shaped;
}
