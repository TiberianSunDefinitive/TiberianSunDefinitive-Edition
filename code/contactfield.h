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
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * Contact darkening on the ground (docs/gpu_material_maps.md, "Contact darkening"): render-only helpers that need no engine
 * types, so a test can run them. The terrain pass (gputerrain.cpp Contact_Update_Field) fills the inputs and uploads
 * the result; fs_gputerrain.sc applies it to ground pixels only.
 *
 * The ground reference holds four heights a cell side (texel i of a cell at (i + 0.5) / 4 of it), each the
 * simulation's own CellClass::Get_Height at that point, so ramps are exact and a cliff is a step on the cell border.
 * Only three things cast contact: the top edge of a cliff (a texel with a neighbour in another cell two levels or
 * more below it), a wall (overlay or wall-like structure) and a structure body. Ramps, folds and crests never do, so
 * the darkening lies only at cliff bases, walls and structure perimeters.
 *
 * Heights are codes of leptons x 16 (gpulight.h GPU_LIGHT_OCC_SCALE).
 */
namespace ContactField {

int const TEXELS = 4;						// Texels a cell side.
int const REACH = 6;						// Texels the search runs out from a ground texel (1.5 cells), fading with distance.
float const TEXEL_LEPTONS = 64.0f;
float const CODE = 16.0f;					// Height code per lepton.
float const TAN_FULL = 0.8f;				// Rise per lepton of a caster that counts full.
float const SHADOW_CUT = 0.7f;				// Share of a structure's rise dropped where its painted shadow falls (map -Y of it).
int const CLIFF_STEP = 2 * 104;				// Leptons: a step of two levels or more between cells is a cliff (sunshadow.h Fine_Cell).
uint16_t const VOID_CODE = 0xFFFF;			// A texel outside the drawn map: it neither casts nor takes.

enum : uint8_t {
	KIND_GROUND = 0,
	KIND_CLIFF = 1,							// Texel kinds only: the top edge of a cliff.
	KIND_WALL = 2,
	KIND_BODY = 3,
};

struct Field {
	int Cells = 0;
	std::vector<uint16_t> Ground;			// Texels: ground height code, VOID_CODE outside the map.
	std::vector<uint8_t> Kind;				// Cells: KIND_GROUND, KIND_WALL or KIND_BODY.
	std::vector<uint16_t> Raise;			// Cells: height code a wall or a body stands above its ground.
	std::vector<uint16_t> Occ;				// Texels (derived): the height code that casts, 0 for none.
	std::vector<uint8_t> OccKind;			// Texels (derived): the kind that casts.
	std::vector<uint8_t> Busy;				// Cells (derived): something casts in the cell.
	std::vector<uint8_t> Raw;				// Texels (derived): contact 0..255 before the blur.
};

inline void Resize(Field & f, int cells)
{
	size_t const n = size_t(cells) * size_t(cells);
	size_t const t = n * size_t(TEXELS) * size_t(TEXELS);
	f.Cells = cells;
	f.Ground.assign(t, VOID_CODE);
	f.Kind.assign(n, KIND_GROUND);
	f.Raise.assign(n, 0);
	f.Occ.assign(t, 0);
	f.OccKind.assign(t, KIND_GROUND);
	f.Busy.assign(n, 0);
	f.Raw.assign(t, 0);
}

inline int Side(Field const & f)
{
	return f.Cells * TEXELS;
}

/// The top edge of a cliff: a texel with a neighbour (of the eight) in another cell two levels or more below it.
inline bool Cliff_Top(Field const & f, int tx, int ty)
{
	int const side = Side(f);
	uint16_t const h = f.Ground[size_t(ty) * size_t(side) + size_t(tx)];
	if (h == VOID_CODE) {
		return false;
	}
	int const step = int(float(CLIFF_STEP) * CODE);
	int const cx = tx / TEXELS;
	int const cy = ty / TEXELS;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			int const x = tx + dx;
			int const y = ty + dy;
			if ((dx == 0 && dy == 0) || x < 0 || y < 0 || x >= side || y >= side || (x / TEXELS == cx && y / TEXELS == cy)) {
				continue;
			}
			uint16_t const n = f.Ground[size_t(y) * size_t(side) + size_t(x)];
			if (n != VOID_CODE && int(h) - int(n) >= step) {
				return true;
			}
		}
	}
	return false;
}

/// What casts at the texels of cells cx0..cx1 x cy0..cy1 (inclusive), and which of those cells hold any.
inline void Occluders(Field & f, int cx0, int cy0, int cx1, int cy1)
{
	int const side = Side(f);
	for (int cy = cy0; cy <= cy1; ++cy) {
		for (int cx = cx0; cx <= cx1; ++cx) {
			size_t const ci = size_t(cy) * size_t(f.Cells) + size_t(cx);
			uint8_t const kind = f.Kind[ci];
			bool busy = false;
			for (int sy = 0; sy < TEXELS; ++sy) {
				for (int sx = 0; sx < TEXELS; ++sx) {
					int const tx = cx * TEXELS + sx;
					int const ty = cy * TEXELS + sy;
					size_t const ti = size_t(ty) * size_t(side) + size_t(tx);
					uint16_t const g = f.Ground[ti];
					uint16_t occ = 0;
					uint8_t ok = KIND_GROUND;
					if (g != VOID_CODE) {
						if (kind != KIND_GROUND) {
							occ = uint16_t(std::min(int(g) + int(f.Raise[ci]), 65534));
							ok = kind;
						} else if (Cliff_Top(f, tx, ty)) {
							occ = g;
							ok = KIND_CLIFF;
						}
					}
					f.Occ[ti] = occ;
					f.OccKind[ti] = ok;
					busy = busy || occ != 0;
				}
			}
			f.Busy[ci] = busy ? 1 : 0;
		}
	}
}

/// Contact at one ground texel, 0..1: along four axes and both ways, the most of each caster within REACH, its rise
/// over TAN_FULL (at most 1) falling off linearly with distance; the two ways summed per axis (at most 1), the mean of
/// the axes. Inside a wall or a structure, and off the map, 0.
inline float Contact_At(Field const & f, int tx, int ty)
{
	int const side = Side(f);
	size_t const ti = size_t(ty) * size_t(side) + size_t(tx);
	uint16_t const g = f.Ground[ti];
	if (g == VOID_CODE || f.Kind[size_t(ty / TEXELS) * size_t(f.Cells) + size_t(tx / TEXELS)] != KIND_GROUND) {
		return 0.0f;
	}
	float const h0 = float(g);
	static int const axes[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
	float sum = 0.0f;
	for (int a = 0; a < 4; ++a) {
		float const len = (axes[a][0] != 0 && axes[a][1] != 0) ? 1.41421356f : 1.0f;
		float both = 0.0f;
		for (int sgn = 0; sgn < 2; ++sgn) {
			int const dx = sgn ? -axes[a][0] : axes[a][0];
			int const dy = sgn ? -axes[a][1] : axes[a][1];
			float best = 0.0f;
			for (int s = 1; s <= REACH; ++s) {
				int const x = tx + dx * s;
				int const y = ty + dy * s;
				if (x < 0 || y < 0 || x >= side || y >= side) {
					break;
				}
				size_t const oi = size_t(y) * size_t(side) + size_t(x);
				uint16_t const o = f.Occ[oi];
				if (o == 0 || float(o) <= h0) {
					continue;
				}
				float const rise = (float(o) - h0) / (CODE * float(s) * TEXEL_LEPTONS * len);
				float tn = std::min(rise / TAN_FULL, 1.0f) * (1.0f - float(s - 1) / float(REACH));
				if (f.OccKind[oi] == KIND_BODY && dy > 0) {
					tn *= 1.0f - SHADOW_CUT * (float(dy) / len);
				}
				best = std::max(best, tn);
			}
			both += best;
		}
		sum += std::min(both, 1.0f);
	}
	return 0.25f * sum;
}

/// Raw contact for the texels of cells cx0..cx1 x cy0..cy1 (inclusive); Occluders must be current within two cells.
inline void Contact(Field & f, int cx0, int cy0, int cx1, int cy1)
{
	int const side = Side(f);
	int const rc = (REACH + TEXELS - 1) / TEXELS;
	for (int cy = cy0; cy <= cy1; ++cy) {
		for (int cx = cx0; cx <= cx1; ++cx) {
			bool busy = false;
			for (int y = std::max(0, cy - rc); y <= std::min(f.Cells - 1, cy + rc) && !busy; ++y) {
				for (int x = std::max(0, cx - rc); x <= std::min(f.Cells - 1, cx + rc); ++x) {
					if (f.Busy[size_t(y) * size_t(f.Cells) + size_t(x)] != 0) {
						busy = true;
						break;
					}
				}
			}
			for (int sy = 0; sy < TEXELS; ++sy) {
				for (int sx = 0; sx < TEXELS; ++sx) {
					int const tx = cx * TEXELS + sx;
					int const ty = cy * TEXELS + sy;
					float const c = busy ? Contact_At(f, tx, ty) : 0.0f;
					f.Raw[size_t(ty) * size_t(side) + size_t(tx)] = uint8_t(std::clamp(c * 255.0f + 0.5f, 0.0f, 255.0f));
				}
			}
		}
	}
}

/// The uploaded value: a 3 x 3 mean of the raw contact over the neighbours on the same side of any cliff (the foot
/// of a cliff and its top edge are neighbours on the map, not on the screen), 0 inside a wall or a structure.
inline uint8_t Blurred(Field const & f, int tx, int ty)
{
	int const side = Side(f);
	if (f.Kind[size_t(ty / TEXELS) * size_t(f.Cells) + size_t(tx / TEXELS)] != KIND_GROUND) {
		return 0;
	}
	int const h = f.Ground[size_t(ty) * size_t(side) + size_t(tx)];
	int const step = int(float(CLIFF_STEP) * CODE);
	int s = 0;
	int n = 0;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			int const x = tx + dx;
			int const y = ty + dy;
			if (x < 0 || y < 0 || x >= side || y >= side) {
				continue;
			}
			uint16_t const g = f.Ground[size_t(y) * size_t(side) + size_t(x)];
			if (g == VOID_CODE || std::abs(int(g) - h) >= step) {
				continue;
			}
			s += f.Raw[size_t(y) * size_t(side) + size_t(x)];
			++n;
		}
	}
	return uint8_t((s + n / 2) / std::max(n, 1));
}

/// The texel's kind for the diagnostic view: what casts there, else ground.
inline uint8_t Texel_Kind(Field const & f, int tx, int ty)
{
	return f.OccKind[size_t(ty) * size_t(Side(f)) + size_t(tx)];
}

} // namespace ContactField
