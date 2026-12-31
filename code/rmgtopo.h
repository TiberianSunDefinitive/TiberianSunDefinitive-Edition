/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure integer stretch-typed cliff topography and isotropic foothill height
// generation for the random map generator.
// Only straight landing pads with clear approaches are reserved for ramps.
// Contour changes use integer noise and are applied to complete symmetry orbits.

#pragma once

#include "rmgclifftile.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace RMGTopo
{
	using RMGCliffTile::StretchKind;

	constexpr int FP = 256;
	constexpr int TIER_STEP = 4;
	constexpr int FEATURE_MIN_LEN = 10;
	constexpr int FEATURE_MAX_LEN = 20;
	constexpr int FEATURE_RUNOUT = 6;
	constexpr int SHEER_MAX_STRAIGHT = 7;
	constexpr int SHEER_MAX_SAWTOOTH = 4;
	constexpr int WALL_MAX_STRAIGHT = 13;	// A ramp approach with the sheer wall that goes on in its line.
	constexpr int CORNER_MAX_CUT = 6;
	constexpr int WATER_MARGIN = 4;

	// Cardinal directions in clockwise order: N, E, S, W.
	constexpr int NORTH = 0;
	constexpr int EAST = 1;
	constexpr int SOUTH = 2;
	constexpr int WEST = 3;
	constexpr int SIDES = 4;

	constexpr int DX[SIDES] = {0, 1, 0, -1};
	constexpr int DY[SIDES] = {-1, 0, 1, 0};

	constexpr int Floor_Div(int a, int b)
	{
		return(a >= 0 ? a / b : -((b - 1 - a) / b));
	}

	constexpr int Transform_Side(int side, RMGSymmetry::Mode mode, int copy)
	{
		constexpr int SWAP_XY[SIDES] = {WEST, SOUTH, EAST, NORTH};
		int const s = ((side % SIDES) + SIDES) % SIDES;
		switch (copy) {
			default:
			case 0: return(s);
			case 1: return(mode == RMGSymmetry::Mode::None ? s : (s + 2) % SIDES);
			case 2: return(mode == RMGSymmetry::Mode::FourWay ? SWAP_XY[s] : s);
			case 3: return(mode == RMGSymmetry::Mode::FourWay ? (SWAP_XY[s] + 2) % SIDES : s);
		}
	}

	inline std::uint32_t Hash2D(int x, int y, std::uint32_t seed)
	{
		std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u
			^ static_cast<std::uint32_t>(y) * 668265263u
			^ (seed * 2246822519u + 0x9E3779B9u);
		h ^= h >> 13;
		h *= 1274126177u;
		h ^= h >> 16;
		return(h);
	}

	// 2D integer value noise in [-FP, +FP] with cubic Hermite smoothstep.
	// fx, fy are in fixed-point units (cell * FP); period is wavelength in cells.
	inline int Value_Noise_FP(int fx, int fy, int period, std::uint32_t seed)
	{
		int const step = std::max(1, period) * FP;
		int const ix = Floor_Div(fx, step);
		int const iy = Floor_Div(fy, step);
		int const tx = ((fx - ix * step) * FP) / step;
		int const ty = ((fy - iy * step) * FP) / step;
		int const sx = (tx * tx * (3 * FP - 2 * tx)) / (FP * FP);
		int const sy = (ty * ty * (3 * FP - 2 * ty)) / (FP * FP);

		auto corner = [&](int cx, int cy) -> int {
			return(static_cast<int>(Hash2D(cx, cy, seed) % 513u) - 256);
		};
		int const v00 = corner(ix, iy);
		int const v10 = corner(ix + 1, iy);
		int const v01 = corner(ix, iy + 1);
		int const v11 = corner(ix + 1, iy + 1);

		int const top = v00 + ((v10 - v00) * sx) / FP;
		int const bot = v01 + ((v11 - v01) * sx) / FP;
		return(top + ((bot - top) * sy) / FP);
	}

	// Domain-warped 2-octave integer noise in [-FP, +FP] for organic 2-4 cell coves/headlands.
	inline int Domain_Warped_Noise_FP(int x, int y, std::uint32_t seed)
	{
		int const fx = x * FP;
		int const fy = y * FP;
		int const wx = Value_Noise_FP(fx, fy, 12, seed ^ 0x13579BDFu) * 3;
		int const wy = Value_Noise_FP(fx, fy, 12, seed ^ 0x2468ACE0u) * 3;
		int const n1 = Value_Noise_FP(fx + wx, fy + wy, 10, seed ^ 0x369CF024u);
		int const n2 = Value_Noise_FP(fx + wx / 2, fy + wy / 2, 5, seed ^ 0x48BF1357u);
		return((n1 * 75 + n2 * 25) / 100);
	}

	// 2-octave isotropic integer value noise in [-FP, +FP] for rolling foothills.
	inline int Isotropic_Hill_Noise_FP(int x, int y, std::uint32_t seed)
	{
		int const fx = x * FP;
		int const fy = y * FP;
		int const broad = Value_Noise_FP(fx, fy, 16, seed ^ 0x51A7B3C9u);
		int const medium = Value_Noise_FP(fx, fy, 7, seed ^ 0x73E19D5Fu);
		return((broad * 70 + medium * 30) / 100);
	}

	struct Grid
	{
		int Width = 0;
		int Height = 0;
		std::vector<unsigned char> InRadar;
		std::vector<int> Elevation;
		std::vector<unsigned char> Locked;
		std::vector<unsigned char> Stretch;		// StretchKind per cell
		RMGSymmetry::Mode Symmetry = RMGSymmetry::Mode::None;
		int CenterSum = 0;

		void Resize(int w, int h)
		{
			Width = w;
			Height = h;
			std::size_t const n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
			InRadar.assign(n, 0);
			Elevation.assign(n, 0);
			Locked.assign(n, 0);
			Stretch.assign(n, static_cast<unsigned char>(StretchKind::PLAIN));
		}

		bool In(int x, int y) const { return(x >= 0 && y >= 0 && x < Width && y < Height); }
		int Index(int x, int y) const { return(y * Width + x); }
		bool Is_Valid(int x, int y) const { return(In(x, y) && InRadar[static_cast<std::size_t>(Index(x, y))] != 0); }
	};

	struct Face
	{
		int X = 0;
		int Y = 0;
		int Side = NORTH;
	};

	struct TopoMetrics
	{
		int TotalFaces = 0;
		int FeatureFaces = 0;
		int SheerFaces = 0;
		int MaxFeatureStraightRun = 0;
		int FeatureRunsAtLeast10 = 0;
		int MaxSheerStraightRun = 0;
		int MaxSheerSawtoothSteps = 0;
	};

	namespace Detail
	{
		inline int Orbit_Cells(Grid const & grid, int x, int y, RMGSymmetry::Point (&out)[4])
		{
			int const copies = RMGSymmetry::Copy_Count(grid.Symmetry);
			int count = 0;
			for (int copy = 0; copy < copies; copy++) {
				RMGSymmetry::Point const p = RMGSymmetry::Transform_Cell({x, y}, grid.CenterSum, grid.Symmetry, copy);
				bool seen = false;
				for (int i = 0; i < count; i++) {
					if (out[i] == p) {
						seen = true;
						break;
					}
				}
				if (!seen) {
					out[count++] = p;
				}
			}
			return(count);
		}

		// Mirrors MapClass::Get_High_Ground_Mask for notch-fill simulation.
		inline unsigned High_Mask(Grid const & grid, int x, int y)
		{
			if (!grid.Is_Valid(x, y)) return(0);
			int const h = grid.Elevation[static_cast<std::size_t>(grid.Index(x, y))];
			unsigned mask = 0;
			// Bit layout: N=1, NE=2, E=4, SE=8, S=16, SW=32, W=64, NW=128.
			constexpr int OX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
			constexpr int OY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
			for (int d = 0; d < 8; d++) {
				int const nx = x + OX[d];
				int const ny = y + OY[d];
				if (grid.Is_Valid(nx, ny) && grid.Elevation[static_cast<std::size_t>(grid.Index(nx, ny))] == h + TIER_STEP) {
					mask |= (1u << d);
				}
			}
			return(mask);
		}

		// Mirrors MapClass::Raise_To_High_Ground notch rules so shaped contours survive Expand_All_High_Ground.
		inline bool Should_Raise_Notch(Grid const & grid, int x, int y)
		{
			constexpr unsigned FN = 1u << 0, FNE = 1u << 1, FE = 1u << 2, FSE = 1u << 3;
			constexpr unsigned FS = 1u << 4, FSW = 1u << 5, FW = 1u << 6, FNW = 1u << 7;
			unsigned const m = High_Mask(grid, x, y);
			if (m == 0) return(false);

			auto has = [](unsigned mask, unsigned all) { return((mask & all) == all); };
			auto only = [](unsigned mask, unsigned of, unsigned want) { return((mask & of) == want); };

			if (has(m, FN | FW | FSW | FNE)) return(true);
			if ((m & FW) != 0 && (High_Mask(grid, x + 1, y) & FE) != 0) return(true);
			if ((m & FE) != 0 && (High_Mask(grid, x - 1, y) & FW) != 0) return(true);
			if ((m & FS) != 0 && (High_Mask(grid, x, y - 1) & FN) != 0) return(true);
			if ((m & FN) != 0 && (High_Mask(grid, x, y + 1) & FS) != 0) return(true);

			if (has(m, FSW | FNE)
				&& (!has(m, FS | FE) || (m & (FN | FNW | FW)) != 0)
				&& (!has(m, FN | FW) || (m & (FS | FSE | FE)) != 0)) return(true);
			if (has(m, FNW | FSE)
				&& (!has(m, FW | FS) || (m & (FN | FE | FNE)) != 0)
				&& (!has(m, FN | FE) || (m & (FW | FSW | FS)) != 0)) return(true);

			if (only(m, FW | FS | FSE, FW | FSE) || only(m, FN | FW | FNE, FW | FNE)
				|| only(m, FSW | FS | FE, FSW | FE) || only(m, FN | FNW | FE, FNW | FE)
				|| only(m, FS | FE | FNE, FS | FNE) || only(m, FNW | FW | FS, FNW | FS)
				|| only(m, FN | FSE | FE, FN | FSE) || only(m, FN | FW | FSW, FN | FSW)) return(true);

			if (has(m, FN | FS) || has(m, FW | FE)) return(true);
			return(false);
		}

		inline bool Can_Set_Height_Safe(Grid const & grid, int x, int y, int new_h, RMGSymmetry::Point const * orbit, int orbit_count)
		{
			if (!grid.Is_Valid(x, y)) return(false);
			std::size_t const idx = static_cast<std::size_t>(grid.Index(x, y));
			if (grid.Locked[idx] != 0) return(false);
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (dx == 0 && dy == 0) continue;
					int const nx = x + dx;
					int const ny = y + dy;
					if (!grid.Is_Valid(nx, ny)) continue;
					bool in_orbit = false;
					for (int k = 0; k < orbit_count; k++) {
						if (orbit[k].X == nx && orbit[k].Y == ny) {
							in_orbit = true;
							break;
						}
					}
					if (in_orbit) continue;
					int const nh = grid.Elevation[static_cast<std::size_t>(grid.Index(nx, ny))];
					if (std::abs(nh - new_h) > TIER_STEP) return(false);
				}
			}
			return(true);
		}

		inline bool Try_Flip_Orbit(Grid & grid, int x, int y, int from_h, int to_h, std::vector<unsigned char> const * protect = nullptr)
		{
			RMGSymmetry::Point orb[4];
			int const n = Orbit_Cells(grid, x, y, orb);
			for (int i = 0; i < n; i++) {
				if (!grid.Is_Valid(orb[i].X, orb[i].Y)) return(false);
				std::size_t const idx = static_cast<std::size_t>(grid.Index(orb[i].X, orb[i].Y));
				if (grid.Locked[idx] != 0 || grid.Elevation[idx] != from_h) return(false);
				if (protect != nullptr && (*protect)[idx] != 0) return(false);
				if (!Can_Set_Height_Safe(grid, orb[i].X, orb[i].Y, to_h, orb, n)) return(false);
			}
			for (int i = 0; i < n; i++) {
				grid.Elevation[static_cast<std::size_t>(grid.Index(orb[i].X, orb[i].Y))] = to_h;
			}
			return(true);
		}

		// Runs Expand_High_Ground notch fill (preserving Locked cells and symmetry).
		inline void Expand_High_Ground_Sim(Grid & grid, std::vector<unsigned char> const * protect = nullptr)
		{
			bool changed = true;
			for (int iter = 0; iter < 16 && changed; iter++) {
				changed = false;
				for (int y = 0; y < grid.Height; y++) {
					for (int x = 0; x < grid.Width; x++) {
						if (!grid.Is_Valid(x, y)) continue;
						std::size_t const idx = static_cast<std::size_t>(grid.Index(x, y));
						if (grid.Locked[idx] != 0) continue;
						if (Should_Raise_Notch(grid, x, y)) {
							int const h = grid.Elevation[idx];
							if (Try_Flip_Orbit(grid, x, y, h, h + TIER_STEP, protect)) {
								changed = true;
							}
						}
					}
				}
			}
		}

		// Extracts ordered clockwise contour chains for elevation threshold T.
		struct Contours
		{
			std::vector<Face> Faces;
			std::vector<int> ChainStart;	// start index in Faces for each chain
			std::vector<int> ChainEnd;		// inclusive end index in Faces
			std::vector<int> FaceChain;		// chain index per face
			std::vector<int> Numbers;		// (cell_index * 4 + side) -> face index or -1
			int Width = 0;
			int Height = 0;

			int Face_Index(int x, int y, int side) const
			{
				if (x < 0 || y < 0 || x >= Width || y >= Height) return(-1);
				return(Numbers[static_cast<std::size_t>((y * Width + x) * SIDES + side)]);
			}
		};

		inline Contours Extract_Contours(Grid const & grid, int threshold)
		{
			Contours out;
			out.Width = grid.Width;
			out.Height = grid.Height;
			out.Numbers.assign(static_cast<std::size_t>(grid.Width) * static_cast<std::size_t>(grid.Height) * SIDES, -1);

			auto is_high = [&](int x, int y) -> bool {
				return(grid.Is_Valid(x, y) && grid.Elevation[static_cast<std::size_t>(grid.Index(x, y))] >= threshold);
			};
			auto is_face = [&](Face const & f) -> bool {
				int const nx = f.X + DX[f.Side];
				int const ny = f.Y + DY[f.Side];
				return(is_high(f.X, f.Y) && grid.Is_Valid(nx, ny) && !is_high(nx, ny));
			};
			auto beside = [&](Face const & f, int turn, Face & other) -> bool {
				int const along = (f.Side + turn) % SIDES;
				int const ox = DX[along];
				int const oy = DY[along];
				int const dx = DX[f.Side];
				int const dy = DY[f.Side];
				other = {f.X, f.Y, along};
				if (is_face(other)) return(true);
				if (!is_high(f.X + ox, f.Y + oy)) return(false);
				other = {f.X + ox, f.Y + oy, f.Side};
				if (is_face(other)) return(true);
				other = {f.X + ox + dx, f.Y + oy + dy, (along + 2) % SIDES};
				return(is_face(other));
			};
			auto key_of = [&](Face const & f) -> std::size_t {
				return(static_cast<std::size_t>((f.Y * grid.Width + f.X) * SIDES + f.Side));
			};

			for (int pass = 0; pass < 2; pass++) {
				for (int y = 0; y < grid.Height; y++) {
					for (int x = 0; x < grid.Width; x++) {
						for (int side = 0; side < SIDES; side++) {
							Face f{x, y, side};
							Face prev;
							if (!is_face(f) || out.Numbers[key_of(f)] >= 0 || (pass == 0 && beside(f, 3, prev))) continue;
							int const chain_id = static_cast<int>(out.ChainStart.size());
							int const start = static_cast<int>(out.Faces.size());
							Face next;
							for (bool more = true; more;) {
								out.Numbers[key_of(f)] = static_cast<int>(out.Faces.size());
								out.Faces.push_back(f);
								out.FaceChain.push_back(chain_id);
								more = beside(f, 1, next) && out.Numbers[key_of(next)] < 0;
								f = next;
							}
							out.ChainStart.push_back(start);
							out.ChainEnd.push_back(static_cast<int>(out.Faces.size()) - 1);
						}
					}
				}
			}
			return(out);
		}

		inline bool Has_Six_Cell_Runout(Grid const & grid, Face const & f, int low_h)
		{
			for (int d = 1; d <= FEATURE_RUNOUT; d++) {
				int const nx = f.X + DX[f.Side] * d;
				int const ny = f.Y + DY[f.Side] * d;
				if (!grid.Is_Valid(nx, ny)) return(false);
				std::size_t const idx = static_cast<std::size_t>(grid.Index(nx, ny));
				if (grid.Locked[idx] != 0 || grid.Elevation[idx] != low_h) return(false);
			}
			return(true);
		}

		inline bool Has_Symmetric_Runout(Grid const & grid, Face const & f, int low_h)
		{
			int const copies = RMGSymmetry::Copy_Count(grid.Symmetry);
			for (int copy = 0; copy < copies; copy++) {
				RMGSymmetry::Point const p = RMGSymmetry::Transform_Cell({f.X, f.Y}, grid.CenterSum, grid.Symmetry, copy);
				Face const cf{p.X, p.Y, Transform_Side(f.Side, grid.Symmetry, copy)};
				if (!Has_Six_Cell_Runout(grid, cf, low_h)) return(false);
			}
			return(true);
		}

		// Marks a block of cells (with symmetry orbits) as a single atomic transaction.
		inline bool Try_Flip_Block(Grid & grid, std::vector<RMGSymmetry::Point> const & cells, int from_h, int to_h, std::vector<unsigned char> const & protect)
		{
			std::vector<int> indices;
			indices.reserve(cells.size() * 4);
			for (RMGSymmetry::Point const & c : cells) {
				RMGSymmetry::Point orb[4];
				int const n = Orbit_Cells(grid, c.X, c.Y, orb);
				for (int i = 0; i < n; i++) {
					if (!grid.Is_Valid(orb[i].X, orb[i].Y)) return(false);
					int const idx = grid.Index(orb[i].X, orb[i].Y);
					if (grid.Locked[static_cast<std::size_t>(idx)] != 0 || protect[static_cast<std::size_t>(idx)] != 0) return(false);
					if (grid.Elevation[static_cast<std::size_t>(idx)] != from_h) return(false);
					if (std::find(indices.begin(), indices.end(), idx) == indices.end()) {
						indices.push_back(idx);
					}
				}
			}
			// Check neighbor height-tier safety against all cells outside the block.
			for (int const idx : indices) {
				int const cx = idx % grid.Width;
				int const cy = idx / grid.Width;
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if (dx == 0 && dy == 0) continue;
						int const nx = cx + dx;
						int const ny = cy + dy;
						if (!grid.Is_Valid(nx, ny)) continue;
						int const nidx = grid.Index(nx, ny);
						if (std::find(indices.begin(), indices.end(), nidx) != indices.end()) continue;
						if (std::abs(grid.Elevation[static_cast<std::size_t>(nidx)] - to_h) > TIER_STEP) return(false);
					}
				}
			}
			for (int const idx : indices) {
				grid.Elevation[static_cast<std::size_t>(idx)] = to_h;
			}
			return(true);
		}

		// How far a corner may be cut along a wall of this length: what is left still holds a ramp approach where there was one.
		constexpr int Corner_Reach(int length)
		{
			int const reach = length < FEATURE_MIN_LEN ? length / 3 : length < FEATURE_MIN_LEN + 4 ? (length - FEATURE_MIN_LEN) / 2 : (length - FEATURE_MIN_LEN - 2) / 2;
			return(reach < CORNER_MAX_CUT ? reach : CORNER_MAX_CUT);
		}

		/*
		 * Cuts the right angles where two walls meet back in steps, the corners that stand out as well as the ones between
		 * two walls. The regions are cut from blocks, so nearly every corner of theirs is one.
		 */
		inline void Cut_Corners(Grid & grid, int tier, std::uint32_t seed)
		{
			std::vector<unsigned char> const open(grid.Elevation.size(), 0);
			Contours const contours = Extract_Contours(grid, tier);
			for (std::size_t c = 0; c < contours.ChainStart.size(); c++) {
				int const start = contours.ChainStart[c];
				int const len = contours.ChainEnd[c] - start + 1;
				auto at = [&](int i) -> Face const & { return(contours.Faces[static_cast<std::size_t>(start + (i % len + len) % len)]); };
				for (int i = 0; i < len; i++) {
					Face const & a = at(i);
					Face const & b = at(i + 1);
					if (a.Side == b.Side || (a.Side + 2) % SIDES == b.Side) continue;
					bool const out = b.Side == (a.Side + 1) % SIDES;
					// The corner cell: the high one that shows both faces, or the low one both faces look at.
					int const x = out ? a.X : a.X + DX[a.Side];
					int const y = out ? a.Y : a.Y + DY[a.Side];
					if (out ? (a.X != b.X || a.Y != b.Y) : (b.X + DX[b.Side] != x || b.Y + DY[b.Side] != y)) continue;
					int before = 0;
					int after = 0;
					while (before < len && at(i - before).Side == a.Side) before++;
					while (after < len && at(i + 1 + after).Side == b.Side) after++;
					int const reach_a = Corner_Reach(before);
					int const reach_b = Corner_Reach(after);
					if (reach_a < 1 || reach_b < 1) continue;
					std::uint32_t const h = Hash2D(x, y, seed ^ 0x3C6EF372u);
					int const cut_a = 1 + static_cast<int>(h % static_cast<std::uint32_t>(reach_a));
					int const cut_b = 1 + static_cast<int>((h >> 8) % static_cast<std::uint32_t>(reach_b));
					// Steps two or three cells long on one of the two walls: one by one they make a saw of the same few pieces.
					int const long_step = 2 + static_cast<int>((h >> 16) & 1u);
					int const step_a = ((h >> 17) & 1u) != 0 ? long_step : 1;
					int const step_b = step_a == 1 ? long_step : 1;
					// Back along either wall from the corner: the faces run clockwise, against their turned side.
					int const ax = -DX[(a.Side + 1) % SIDES];
					int const ay = -DY[(a.Side + 1) % SIDES];
					int const bx = DX[(b.Side + 1) % SIDES];
					int const by = DY[(b.Side + 1) % SIDES];
					std::vector<RMGSymmetry::Point> block;
					for (int q = 0; q < cut_b; q++) {
						for (int p = 0; p < cut_a; p++) {
							if ((p - p % step_a) * cut_b + (q - q % step_b) * cut_a < cut_a * cut_b) block.push_back({x + ax * p + bx * q, y + ay * p + by * q});
						}
					}
					Try_Flip_Block(grid, block, out ? tier : tier - TIER_STEP, out ? tier - TIER_STEP : tier, open);
				}
			}
			Expand_High_Ground_Sim(grid);
		}
	}

	// Pre-symmetrize an integer fixed-point field across all Rot180 / FourWay orbits.
	inline void Symmetrize_Field(std::vector<int> & field, int width, int height, RMGSymmetry::Mode mode, int center_sum)
	{
		if (mode == RMGSymmetry::Mode::None) return;
		int const copies = RMGSymmetry::Copy_Count(mode);
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				RMGSymmetry::Point const p{x, y};
				if (!RMGSymmetry::Is_Canonical_Cell(p, center_sum, mode)) continue;
				int sum = 0;
				int count = 0;
				RMGSymmetry::Point orb[4];
				for (int copy = 0; copy < copies; copy++) {
					RMGSymmetry::Point const q = RMGSymmetry::Transform_Cell(p, center_sum, mode, copy);
					if (q.X < 0 || q.Y < 0 || q.X >= width || q.Y >= height) continue;
					bool seen = false;
					for (int i = 0; i < count; i++) {
						if (orb[i] == q) {
							seen = true;
							break;
						}
					}
					if (!seen) {
						orb[count++] = q;
						sum += field[static_cast<std::size_t>(q.Y * width + q.X)];
					}
				}
				if (count > 0) {
					int const avg = sum / count;
					for (int i = 0; i < count; i++) {
						field[static_cast<std::size_t>(orb[i].Y * width + orb[i].X)] = avg;
					}
				}
			}
		}
	}

	// Main entry point: shapes elevation contours using stretch-typed Feature (~55-65%)
	// and Sheer (~35-45%) stretches, preserving Locked cells, 4-level tiers, and symmetry.
	inline void Shape_Elevation(Grid & grid, std::uint32_t seed)
	{
		std::size_t const total = static_cast<std::size_t>(grid.Width) * static_cast<std::size_t>(grid.Height);
		if (total == 0) return;

		// 1. Symmetrize Locked flags and input Elevation before any contour work.
		if (grid.Symmetry != RMGSymmetry::Mode::None) {
			int const copies = RMGSymmetry::Copy_Count(grid.Symmetry);
			for (int y = 0; y < grid.Height; y++) {
				for (int x = 0; x < grid.Width; x++) {
					RMGSymmetry::Point const p{x, y};
					if (!RMGSymmetry::Is_Canonical_Cell(p, grid.CenterSum, grid.Symmetry)) continue;
					RMGSymmetry::Point orb[4];
					int const n = Detail::Orbit_Cells(grid, x, y, orb);
					bool any_locked = false;
					bool all_valid = true;
					for (int i = 0; i < n; i++) {
						if (!grid.Is_Valid(orb[i].X, orb[i].Y)) {
							all_valid = false;
							any_locked = true;
						} else if (grid.Locked[static_cast<std::size_t>(grid.Index(orb[i].X, orb[i].Y))] != 0) {
							any_locked = true;
						}
					}
					if (any_locked) {
						for (int i = 0; i < n; i++) {
							if (grid.In(orb[i].X, orb[i].Y)) {
								grid.Locked[static_cast<std::size_t>(grid.Index(orb[i].X, orb[i].Y))] = 1;
							}
						}
					} else if (all_valid) {
						int const target_h = grid.Elevation[static_cast<std::size_t>(grid.Index(orb[0].X, orb[0].Y))];
						for (int i = 1; i < n; i++) {
							grid.Elevation[static_cast<std::size_t>(grid.Index(orb[i].X, orb[i].Y))] = target_h;
						}
					}
				}
			}
			(void)copies;
		}

		// 2. Build pre-symmetrized domain-warped integer field.
		std::vector<int> field(total, 0);
		for (int y = 0; y < grid.Height; y++) {
			for (int x = 0; x < grid.Width; x++) {
				field[static_cast<std::size_t>(grid.Index(x, y))] = Domain_Warped_Noise_FP(x, y, seed);
			}
		}
		Symmetrize_Field(field, grid.Width, grid.Height, grid.Symmetry, grid.CenterSum);

		// 3. Collect distinct 4-level elevation thresholds present in the grid.
		std::vector<int> levels;
		for (std::size_t i = 0; i < total; i++) {
			if (grid.InRadar[i] != 0) {
				int const h = grid.Elevation[i];
				if (std::find(levels.begin(), levels.end(), h) == levels.end()) {
					levels.push_back(h);
				}
			}
		}
		std::sort(levels.begin(), levels.end());

		grid.Stretch.assign(total, static_cast<unsigned char>(StretchKind::PLAIN));
		std::vector<unsigned char> feature_protect(total, 0);
		std::vector<unsigned char> sheer_zone(total, 0);

		for (int const tier : levels) {
			if (std::find(levels.begin(), levels.end(), tier - TIER_STEP) == levels.end()) {
				continue;
			}
			int const low_h = tier - TIER_STEP;
			Detail::Cut_Corners(grid, tier, seed);

			// Reserve the longest viable ramp approaches first.
			Detail::Contours const contours = Detail::Extract_Contours(grid, tier);
			std::vector<unsigned char> face_kind(contours.Faces.size(), static_cast<unsigned char>(StretchKind::PLAIN));

			auto stamp_face_orbit = [&](int face_idx, StretchKind kind) {
				Face const & f = contours.Faces[static_cast<std::size_t>(face_idx)];
				int const copies = RMGSymmetry::Copy_Count(grid.Symmetry);
				for (int copy = 0; copy < copies; copy++) {
					RMGSymmetry::Point const p = RMGSymmetry::Transform_Cell({f.X, f.Y}, grid.CenterSum, grid.Symmetry, copy);
					int const cside = Transform_Side(f.Side, grid.Symmetry, copy);
					int const cidx = contours.Face_Index(p.X, p.Y, cside);
					if (cidx >= 0 && face_kind[static_cast<std::size_t>(cidx)] == static_cast<unsigned char>(StretchKind::PLAIN)) {
						face_kind[static_cast<std::size_t>(cidx)] = static_cast<unsigned char>(kind);
					}
				}
			};

			for (std::size_t c = 0; c < contours.ChainStart.size(); c++) {
				int const start = contours.ChainStart[c];
				int const end = contours.ChainEnd[c];
				int const len = end - start + 1;
				if (len < FEATURE_MIN_LEN + 4) {
					for (int i = start; i <= end; i++) {
						stamp_face_orbit(i, StretchKind::SHEER);
					}
					continue;
				}

				// Find the best starting index along the chain where a straight run with 6-cell runout begins.
				int best_offset = 0;
				int best_score = -1;
				for (int off = 0; off < len; off++) {
					int const idx = start + off;
					if (face_kind[static_cast<std::size_t>(idx)] != static_cast<unsigned char>(StretchKind::PLAIN)) continue;
					Face const & f0 = contours.Faces[static_cast<std::size_t>(idx)];
					int run = 0;
					int runout_hits = 0;
					for (int k = 0; k < FEATURE_MIN_LEN && k < len; k++) {
						Face const & fk = contours.Faces[static_cast<std::size_t>(start + (off + k) % len)];
						if (fk.Side == f0.Side) run++;
						if (Detail::Has_Symmetric_Runout(grid, fk, low_h)) runout_hits++;
					}
					int const score = run * 3 + runout_hits * 2;
					if (score > best_score) {
						best_score = score;
						best_offset = off;
					}
				}

				bool want_feature = true;
				int cursor = 0;
				int stretch_no = 0;
				while (cursor < len) {
					int const fidx = start + (best_offset + cursor) % len;
					if (face_kind[static_cast<std::size_t>(fidx)] != static_cast<unsigned char>(StretchKind::PLAIN)) {
						cursor++;
						continue;
					}
					Face const & anchor = contours.Faces[static_cast<std::size_t>(fidx)];
					if (want_feature) {
						// The approach may lie a little further on: with its corners cut a wall seldom begins just here.
						auto lands = [&](int first) {
							Face const & head = contours.Faces[size_t(start + (best_offset + first) % len)];
							for (int k = 0; k < FEATURE_MIN_LEN; ++k) {
								int const idx = start + (best_offset + first + k) % len;
								Face const & next = contours.Faces[size_t(idx)];
								if (next.Side != head.Side || face_kind[size_t(idx)] != static_cast<unsigned char>(StretchKind::PLAIN)
									|| !Detail::Has_Symmetric_Runout(grid, next, low_h)) return(false);
							}
							return(true);
						};
						int skip = 0;
						while (skip < FEATURE_MAX_LEN && cursor + skip + FEATURE_MIN_LEN <= len && !lands(cursor + skip)) skip++;
						if (skip > 0 && skip < FEATURE_MAX_LEN && cursor + skip + FEATURE_MIN_LEN <= len) {
							for (int k = 0; k < skip; k++) stamp_face_orbit(start + (best_offset + cursor + k) % len, StretchKind::SHEER);
							cursor += skip;
							continue;
						}
					}
					int const h = static_cast<int>(Hash2D(anchor.X + stretch_no * 13, anchor.Y + tier * 7, seed ^ 0xA5A5u));
					int const span = want_feature ? FEATURE_MIN_LEN : 20 + (h & 7);

					int actual = 0;
					for (int k = 0; k < span && cursor + k < len; k++) {
						int const idx = start + (best_offset + cursor + k) % len;
						if (face_kind[static_cast<std::size_t>(idx)] != static_cast<unsigned char>(StretchKind::PLAIN)) {
							break;
						}
						actual++;
					}

					bool landing = want_feature && actual == FEATURE_MIN_LEN;
					for (int k = 0; k < actual && landing; ++k) {
						Face const & next = contours.Faces[size_t(start + (best_offset + cursor + k) % len)];
						landing = next.Side == anchor.Side && Detail::Has_Symmetric_Runout(grid, next, low_h);
					}
					StretchKind const kind = landing ? StretchKind::FEATURE : StretchKind::SHEER;
					for (int k = 0; k < actual; k++) {
						int const idx = start + (best_offset + cursor + k) % len;
						stamp_face_orbit(idx, kind);
					}
					cursor += std::max(1, actual);
					want_feature = !want_feature;
					stretch_no++;
				}
			}

			// 3b. Mark FeatureProtected (rim + 2 cells back + 6-cell runout) and SheerZone (radius 3 around sheer faces).
			for (std::size_t i = 0; i < contours.Faces.size(); i++) {
				Face const & f = contours.Faces[i];
				if (face_kind[i] == static_cast<unsigned char>(StretchKind::FEATURE)) {
					for (int d = -2; d <= FEATURE_RUNOUT; d++) {
						int const px = f.X + DX[f.Side] * d;
						int const py = f.Y + DY[f.Side] * d;
						for (int lat = -1; lat <= 1; lat++) {
							int const lx = px + DX[(f.Side + 1) % SIDES] * lat;
							int const ly = py + DY[(f.Side + 1) % SIDES] * lat;
							if (grid.In(lx, ly)) {
								feature_protect[static_cast<std::size_t>(grid.Index(lx, ly))] = 1;
							}
						}
					}
				}
			}
			for (std::size_t i = 0; i < contours.Faces.size(); i++) {
				Face const & f = contours.Faces[i];
				if (face_kind[i] == static_cast<unsigned char>(StretchKind::SHEER)) {
					for (int dy = -3; dy <= 3; dy++) {
						for (int dx = -3; dx <= 3; dx++) {
							int const px = f.X + dx;
							int const py = f.Y + dy;
							if (grid.Is_Valid(px, py)) {
								std::size_t const pidx = static_cast<std::size_t>(grid.Index(px, py));
								if (grid.Locked[pidx] == 0 && feature_protect[pidx] == 0) {
									sheer_zone[pidx] = 1;
								}
							}
						}
					}
				}
			}

			// 3c. Domain-warped organic coves & headlands on SheerZone only (2-4 cells).
			constexpr int DEPTH_THRESH[3] = {44, 108, 178};
			for (int depth = 0; depth < 3; depth++) {
				std::vector<RMGSymmetry::Point> carve;
				std::vector<RMGSymmetry::Point> grow;
				for (int y = 1; y < grid.Height - 1; y++) {
					for (int x = 1; x < grid.Width - 1; x++) {
						RMGSymmetry::Point const p{x, y};
						if (!RMGSymmetry::Is_Canonical_Cell(p, grid.CenterSum, grid.Symmetry)) continue;
						std::size_t const idx = static_cast<std::size_t>(grid.Index(x, y));
						if (sheer_zone[idx] == 0 || feature_protect[idx] != 0 || grid.Locked[idx] != 0) continue;
						int const h = grid.Elevation[idx];
						int const fv = field[idx];
						if (h == tier && fv < -DEPTH_THRESH[depth]) {
							bool adj_low = false;
							for (int s = 0; s < SIDES; s++) {
								if (grid.Is_Valid(x + DX[s], y + DY[s]) && grid.Elevation[static_cast<std::size_t>(grid.Index(x + DX[s], y + DY[s]))] == low_h) {
									adj_low = true;
									break;
								}
							}
							if (adj_low) carve.push_back(p);
						} else if (h == low_h && fv > DEPTH_THRESH[depth]) {
							bool adj_high = false;
							for (int s = 0; s < SIDES; s++) {
								if (grid.Is_Valid(x + DX[s], y + DY[s]) && grid.Elevation[static_cast<std::size_t>(grid.Index(x + DX[s], y + DY[s]))] == tier) {
									adj_high = true;
									break;
								}
							}
							if (adj_high) grow.push_back(p);
						}
					}
				}
				for (RMGSymmetry::Point const & p : carve) {
					Detail::Try_Flip_Orbit(grid, p.X, p.Y, tier, low_h, &feature_protect);
				}
				for (RMGSymmetry::Point const & p : grow) {
					Detail::Try_Flip_Orbit(grid, p.X, p.Y, low_h, tier, &feature_protect);
				}
			}

			// 3d. Balanced morphological Open + Close on SheerZone (remove 1-cell spikes and slits).
			auto morph_pass = [&](bool dilate_step) {
				std::vector<RMGSymmetry::Point> flips;
				for (int y = 1; y < grid.Height - 1; y++) {
					for (int x = 1; x < grid.Width - 1; x++) {
						RMGSymmetry::Point const p{x, y};
						if (!RMGSymmetry::Is_Canonical_Cell(p, grid.CenterSum, grid.Symmetry)) continue;
						std::size_t const idx = static_cast<std::size_t>(grid.Index(x, y));
						if (sheer_zone[idx] == 0 || feature_protect[idx] != 0 || grid.Locked[idx] != 0) continue;
						int high_card = 0;
						for (int s = 0; s < SIDES; s++) {
							if (grid.Is_Valid(x + DX[s], y + DY[s]) && grid.Elevation[static_cast<std::size_t>(grid.Index(x + DX[s], y + DY[s]))] >= tier) {
								high_card++;
							}
						}
						if (!dilate_step && grid.Elevation[idx] == tier && high_card <= 1) {
							flips.push_back(p);
						} else if (dilate_step && grid.Elevation[idx] == low_h && high_card >= 3) {
							flips.push_back(p);
						}
					}
				}
				for (RMGSymmetry::Point const & p : flips) {
					Detail::Try_Flip_Orbit(grid, p.X, p.Y, dilate_step ? low_h : tier, dilate_step ? tier : low_h, &feature_protect);
				}
			};
			morph_pass(false);	// erode spikes
			morph_pass(true);	// dilate slits
			morph_pass(true);	// close small gaps
			morph_pass(false);	// re-erode single protrusions
			Detail::Expand_High_Ground_Sim(grid, &feature_protect);

			// Drift along the contour with at most one cell of displacement between neighbors.
			auto break_walls = [&](void) {
				for (int iter = 0; iter < 5; iter++) {
					Detail::Contours const cur = Detail::Extract_Contours(grid, tier);
					bool any_broken = false;
					for (std::size_t c = 0; c < cur.ChainStart.size(); c++) {
						int const start = cur.ChainStart[c];
						int const end = cur.ChainEnd[c];
						int i = start;
						while (i <= end) {
							Face const & f0 = cur.Faces[static_cast<std::size_t>(i)];
							int const side = f0.Side;
							int j = i;
							while (j <= end) {
								Face const & fj = cur.Faces[static_cast<std::size_t>(j)];
								std::size_t const fidx = static_cast<std::size_t>(grid.Index(fj.X, fj.Y));
								if (fj.Side != side || feature_protect[fidx] != 0 || grid.Locked[fidx] != 0) break;
								j++;
							}
							int const run_len = j - i;
							// A ramp approach in the same line makes one long wall with this run, so the run steps back beside it.
							auto same_line = [&](int from, int turn) {
								int count = 0;
								while (from + turn * count >= start && from + turn * count <= end && cur.Faces[static_cast<std::size_t>(from + turn * count)].Side == side) count++;
								return(count);
							};
							int const ahead = run_len > 0 ? same_line(j, 1) : 0;
							int const behind = run_len > 0 ? same_line(i - 1, -1) : 0;
							bool const long_line = run_len >= 3 && ahead + run_len + behind > WALL_MAX_STRAIGHT;
							if (run_len > SHEER_MAX_STRAIGHT || long_line) {
								int const breaks = std::max((run_len + SHEER_MAX_STRAIGHT - 1) / SHEER_MAX_STRAIGHT - 1, 1);
								int const step = run_len / (breaks + 1);
								for (int b = 1; b <= breaks; b++) {
									int const mid = run_len > SHEER_MAX_STRAIGHT ? i + b * step : behind >= ahead ? i + 1 : j - 2;
									Face const & fm = cur.Faces[static_cast<std::size_t>(mid)];
									int const along = (side + 1) % SIDES;
									int const noise = field[grid.Index(fm.X, fm.Y)];
									int const radius = std::min({mid - i, j - mid - 1, 2 + std::abs(noise) / 96});
									auto drift = [&](bool cove, int reach, int max_depth) {
										std::vector<RMGSymmetry::Point> contour;
										for (int w = -reach; w <= reach; ++w) {
											int const x = fm.X + DX[along] * w;
											int const y = fm.Y + DY[along] * w;
											if (!grid.Is_Valid(x, y)) return false;
											int const strength = field[grid.Index(x, y)] * (cove ? -1 : 1);
											int const depth = std::abs(w) == reach ? 1 : std::min(max_depth, 1 + (strength > 0 || w == 0));
											for (int d = 0; d < depth; ++d) {
												int const offset = cove ? -d : d + 1;
												contour.push_back({x + DX[side] * offset, y + DY[side] * offset});
											}
										}
										return Detail::Try_Flip_Block(grid, contour, cove ? tier : low_h, cove ? low_h : tier, feature_protect);
									};
									if (drift(noise < 0, radius, 2) || drift(noise >= 0, radius, 2)
										|| drift(noise < 0, 1, 1) || drift(noise >= 0, 1, 1)) any_broken = true;
								}
							}
							i = std::max(i + 1, j);
						}
					}
					if (!any_broken) break;
					Detail::Expand_High_Ground_Sim(grid, &feature_protect);
				}
			};
			break_walls();

			// 3f. Break > 4-step 45-degree staircase sawtooths on sheer stretches.
			for (int iter = 0; iter < 5; iter++) {
				Detail::Contours const cur = Detail::Extract_Contours(grid, tier);
				bool any_broken = false;
				for (std::size_t c = 0; c < cur.ChainStart.size(); c++) {
					int const start = cur.ChainStart[c];
					int const end = cur.ChainEnd[c];
					int i = start;
					while (i + 2 <= end) {
						int const s0 = cur.Faces[static_cast<std::size_t>(i)].Side;
						int const s1 = cur.Faces[static_cast<std::size_t>(i + 1)].Side;
						if (s0 == s1 || ((s0 + 2) % SIDES) == s1) {
							i++;
							continue;
						}
						int j = i;
						while (j <= end) {
							Face const & fj = cur.Faces[static_cast<std::size_t>(j)];
							std::size_t const fidx = static_cast<std::size_t>(grid.Index(fj.X, fj.Y));
							int const expected = ((j - i) & 1) == 0 ? s0 : s1;
							if (fj.Side != expected || feature_protect[fidx] != 0 || grid.Locked[fidx] != 0) break;
							j++;
						}
						int const steps = (j - i) / 2;
						if (steps > SHEER_MAX_SAWTOOTH) {
							int const mid = i + ((j - i) / 2);
							Face const & fm = cur.Faces[static_cast<std::size_t>(mid)];
							// Raise a 2x2 / 3-cell buttress into the low corner of the staircase, or carve the high step.
							std::vector<RMGSymmetry::Point> raise_block;
							std::vector<RMGSymmetry::Point> lower_block;
							for (int k = -2; k <= 2; k++) {
								if (mid + k < i || mid + k >= j) continue;
								Face const & fk = cur.Faces[static_cast<std::size_t>(mid + k)];
								int const lx = fk.X + DX[fk.Side];
								int const ly = fk.Y + DY[fk.Side];
								if (grid.Is_Valid(lx, ly) && grid.Elevation[static_cast<std::size_t>(grid.Index(lx, ly))] == low_h) {
									RMGSymmetry::Point pt{lx, ly};
									if (std::find(raise_block.begin(), raise_block.end(), pt) == raise_block.end()) {
										raise_block.push_back(pt);
									}
								}
								RMGSymmetry::Point hpt{fk.X, fk.Y};
								if (std::find(lower_block.begin(), lower_block.end(), hpt) == lower_block.end()) {
									lower_block.push_back(hpt);
								}
							}
							bool ok = false;
							if (raise_block.size() >= 2) {
								ok = Detail::Try_Flip_Block(grid, raise_block, low_h, tier, feature_protect);
							}
							if (!ok && lower_block.size() >= 2) {
								ok = Detail::Try_Flip_Block(grid, lower_block, tier, low_h, feature_protect);
							}
							if (ok) {
								any_broken = true;
							}
						}
						i = std::max(i + 1, j);
					}
				}
				if (!any_broken) break;
				Detail::Expand_High_Ground_Sim(grid, &feature_protect);
			}

			// 3g. Final morphological cleanup after drift/sawtooth breaking to eliminate residual 1-cell zigzag spikes and slits.
			morph_pass(false);
			morph_pass(true);
			morph_pass(false);
			Detail::Expand_High_Ground_Sim(grid, &feature_protect);
			break_walls();		// The cleanup takes some of the small steps away again.
		}

		// 4. Stamp final Stretch classification on every final cliff rim & adjacent low anchor cell.
		// Feature takes priority over Sheer at stretch transitions.
		for (int const tier : levels) {
			if (std::find(levels.begin(), levels.end(), tier - TIER_STEP) == levels.end()) continue;
			Detail::Contours const final_c = Detail::Extract_Contours(grid, tier);
			for (Face const & f : final_c.Faces) {
				std::size_t const rim_idx = static_cast<std::size_t>(grid.Index(f.X, f.Y));
				StretchKind const kind = (feature_protect[rim_idx] != 0 || grid.Locked[rim_idx] != 0) ? StretchKind::FEATURE : StretchKind::SHEER;
				auto mark_cell = [&](int cx, int cy) {
					if (!grid.In(cx, cy)) return;
					std::size_t const cidx = static_cast<std::size_t>(grid.Index(cx, cy));
					unsigned char const cur = grid.Stretch[cidx];
					if (kind == StretchKind::FEATURE || cur == static_cast<unsigned char>(StretchKind::PLAIN)) {
						grid.Stretch[cidx] = static_cast<unsigned char>(kind);
					}
				};
				mark_cell(f.X, f.Y);
				mark_cell(f.X + DX[f.Side], f.Y + DY[f.Side]);
				// Also mark diagonal outside-corner low cells so Place_Cliff diagonal anchors get the right stretch kind.
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if (dx == 0 && dy == 0) continue;
						int const nx = f.X + dx;
						int const ny = f.Y + dy;
						if (grid.Is_Valid(nx, ny) && grid.Elevation[static_cast<std::size_t>(grid.Index(nx, ny))] == tier - TIER_STEP) {
							mark_cell(nx, ny);
						}
					}
				}
			}
		}
	}

	// Measures contour stretch metrics on a shaped grid for a given elevation threshold.
	inline TopoMetrics Measure_Metrics(Grid const & grid, int tier)
	{
		TopoMetrics m;
		Detail::Contours const c = Detail::Extract_Contours(grid, tier);
		m.TotalFaces = static_cast<int>(c.Faces.size());
		for (std::size_t ch = 0; ch < c.ChainStart.size(); ch++) {
			int const start = c.ChainStart[ch];
			int const end = c.ChainEnd[ch];
			int i = start;
			while (i <= end) {
				Face const & f0 = c.Faces[static_cast<std::size_t>(i)];
				unsigned char const sk = grid.Stretch[static_cast<std::size_t>(grid.Index(f0.X, f0.Y))];
				bool const is_feat = sk == static_cast<unsigned char>(StretchKind::FEATURE);
				bool const is_sheer = sk == static_cast<unsigned char>(StretchKind::SHEER);
				if (is_feat) m.FeatureFaces++;
				if (is_sheer) m.SheerFaces++;

				// Straight run length of same Side and same stretch kind.
				int j = i + 1;
				while (j <= end) {
					Face const & fj = c.Faces[static_cast<std::size_t>(j)];
					unsigned char const skj = grid.Stretch[static_cast<std::size_t>(grid.Index(fj.X, fj.Y))];
					if (fj.Side != f0.Side || skj != sk) break;
					j++;
				}
				int const run = j - i;
				if (is_feat) {
					if (run > m.MaxFeatureStraightRun) m.MaxFeatureStraightRun = run;
					if (run >= FEATURE_MIN_LEN) m.FeatureRunsAtLeast10++;
				} else if (is_sheer) {
					if (run > m.MaxSheerStraightRun) m.MaxSheerStraightRun = run;
				}
				i++;
			}

			// Sawtooth run length on sheer faces.
			for (int k = start; k + 2 <= end; k++) {
				Face const & fa = c.Faces[static_cast<std::size_t>(k)];
				Face const & fb = c.Faces[static_cast<std::size_t>(k + 1)];
				if (fa.Side == fb.Side || ((fa.Side + 2) % SIDES) == fb.Side) continue;
				int j = k;
				while (j <= end) {
					Face const & fj = c.Faces[static_cast<std::size_t>(j)];
					unsigned char const skj = grid.Stretch[static_cast<std::size_t>(grid.Index(fj.X, fj.Y))];
					int const expected = ((j - k) & 1) == 0 ? fa.Side : fb.Side;
					if (skj != static_cast<unsigned char>(StretchKind::SHEER) || fj.Side != expected) break;
					j++;
				}
				int const steps = (j - k) / 2;
				if (steps > m.MaxSheerSawtoothSteps) m.MaxSheerSawtoothSteps = steps;
			}
		}
		return(m);
	}

	// Computes 2-octave isotropic integer foothill heights in [-2, +2], modulated by
	// BFS distance to escarpment (gentle talus rise near cliffs, rolling basins between plateaus),
	// and pre-symmetrized across Rot180 / FourWay orbits before quantization.
	inline void Compute_Isotropic_Hill_Heights(
		int width,
		int height,
		std::vector<unsigned char> const & in_radar,
		std::vector<unsigned char> const & is_escarpment,
		int hills_setting,
		RMGSymmetry::Mode sym,
		int center_sum,
		std::uint32_t seed,
		std::vector<int> & out_heights)
	{
		std::size_t const total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
		out_heights.assign(total, 0);
		if (total == 0 || hills_setting < 2) {
			return;
		}

		// 1. Multi-source integer BFS distance from escarpment cells (capped at 12).
		constexpr int DIST_CAP = 12;
		std::vector<int> dist(total, DIST_CAP);
		std::vector<int> queue;
		queue.reserve(total / 8);
		for (std::size_t i = 0; i < total; i++) {
			if (in_radar[i] != 0 && is_escarpment[i] != 0) {
				dist[i] = 0;
				queue.push_back(static_cast<int>(i));
			}
		}
		for (std::size_t head = 0; head < queue.size(); head++) {
			int const idx = queue[head];
			int const d = dist[static_cast<std::size_t>(idx)];
			if (d >= DIST_CAP) continue;
			int const cx = idx % width;
			int const cy = idx / width;
			for (int s = 0; s < SIDES; s++) {
				int const nx = cx + DX[s];
				int const ny = cy + DY[s];
				if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
				std::size_t const nidx = static_cast<std::size_t>(ny * width + nx);
				if (in_radar[nidx] != 0 && dist[nidx] > d + 1) {
					dist[nidx] = d + 1;
					queue.push_back(static_cast<int>(nidx));
				}
			}
		}

		// 2. Evaluate 2-octave isotropic value noise + talus/basin modulation in fixed-point.
		int const clamped_hills = std::clamp(hills_setting, 0, 100);
		// Amplitude in FP units (at Hills=100, peak ~580 -> rounds cleanly into [-2, +2]).
		int const amp = 140 + (clamped_hills * 440) / 100;
		std::vector<int> field(total, 0);
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				std::size_t const idx = static_cast<std::size_t>(y * width + x);
				if (in_radar[idx] == 0) continue;
				int const n = Isotropic_Hill_Noise_FP(x, y, seed);
				int const d = dist[idx];
				int talus = 0;
				if (d == 2) talus = 52;
				else if (d == 3) talus = 38;
				else if (d == 4) talus = 22;
				else if (d == 5) talus = 10;
				else if (d >= 7) talus = -18;
				int const combined = (n * amp) / FP + (talus * clamped_hills) / 100;
				field[idx] = combined;
			}
		}

		// 3. Symmetrize continuous fixed-point field BEFORE quantization.
		Symmetrize_Field(field, width, height, sym, center_sum);

		// 4. Quantize to integer height levels in [-2, +2].
		for (std::size_t i = 0; i < total; i++) {
			if (in_radar[i] == 0) continue;
			int const v = field[i];
			int const q = v >= 0 ? (v + FP / 2) / FP : -((-v + FP / 2) / FP);
			out_heights[i] = std::clamp(q, -2, 2);
		}
	}
}
