// Shape dry regions before their cliff faces, buffers and ramp sites are chosen.
#pragma once

#include "rmgtopo.h"


namespace RMGRegions
{
	using namespace RMGTopo;

	// A long exposed side can carry a spur with its own landing. Its shoulders step back into the main ridge.
	// Keep a ramp's runout in front, space at both flanks, and two solid rows behind its neck.
	inline void Draw(Grid & grid, std::uint32_t seed)
	{
		struct Shelf
		{
			int X, Y, Side, Height, Length;
			std::uint32_t Order;
		};
		std::vector<Shelf> sides;
		auto at = [&](int x, int y) {
			return(grid.Is_Valid(x, y) && !grid.Locked[grid.Index(x, y)] ? grid.Elevation[grid.Index(x, y)] : -1);
		};
		for (int y = 1; y < grid.Height - 1; y++) {
			for (int x = 1; x < grid.Width - 1; x++) {
				int const height = at(x, y);
				if (height < TIER_STEP) continue;
				for (int side = 0; side < SIDES; side++) {
					int const across = (side + 1) % SIDES;
					auto rim = [&](int i) {
						int const u = x + DX[across] * i;
						int const v = y + DY[across] * i;
						return(at(u, v) == height && at(u + DX[side], v + DY[side]) == height - TIER_STEP);
					};
					if (!rim(0) || rim(-1)) continue;
					int length = 1;
					while (rim(length)) ++length;
					if (length >= 5) sides.push_back({x, y, side, height, length, Hash2D(x, y, seed + side)});
				}
			}
		}
		std::stable_sort(sides.begin(), sides.end(), [](Shelf const & a, Shelf const & b) { return(a.Order < b.Order); });
		std::vector<unsigned char> held(grid.Elevation.size());
		for (Shelf const & wall : sides) {
			int const side = wall.Side;
			if (grid.Symmetry != RMGSymmetry::Mode::None) {
				// Stay entirely on one side of each mirror line.
				int const dx = wall.X * 2 - grid.CenterSum;
				int const dy = wall.Y * 2 - grid.CenterSum;
				if (std::max(std::abs(dx), std::abs(dy)) <= wall.Length * 2 + 42) continue;
				if (grid.Symmetry == RMGSymmetry::Mode::FourWay && std::abs(std::abs(dx) - std::abs(dy)) <= 2 * wall.Length + 64) continue;
			}
			int const along = (side + 1) % SIDES;
			auto cell = [&](int i, int depth) {
				return RMGSymmetry::Point{wall.X + DX[along] * i + DX[side] * depth, wall.Y + DY[along] * i + DY[side] * depth};
			};
			int const span = 15 + int(wall.Order % 6);
			int const first = wall.Length > span + 1 ? 1 + int((wall.Order >> 8) % (wall.Length - span - 1)) : (wall.Length - span) / 2;
			int const reach = 8 + int((wall.Order >> 16) % 5);
			int const low = wall.Height - TIER_STEP;
			std::vector<RMGSymmetry::Point> spur;
			bool clear = true;
			for (int i = -4; i < span + 4 && clear; i++) {
				int const slope = (wall.Order & 32) ? i : span - 1 - i;
				int const depth = reach - std::max(0, (span - FEATURE_MIN_LEN - 1 - slope) * 2 / 3);
				bool const flank = i < 0 || i >= span;
				bool outside = false;
				for (int d = flank ? 4 : -5; d <= reach + FEATURE_RUNOUT; d++) {
					auto const p = cell(first + i, d);
					int const level = at(p.X, p.Y);
					for (int copy = 1; copy < RMGSymmetry::Copy_Count(grid.Symmetry); copy++) {
						auto const q = RMGSymmetry::Transform_Cell(p, grid.CenterSum, grid.Symmetry, copy);
						if (at(q.X, q.Y) != level) clear = false;
					}
					if (level == low) outside = true;
					if (outside ? (level != low || d < -3) : (level != wall.Height || d > 3)) {
						clear = false;
						break;
					}
					if (held[grid.Index(p.X, p.Y)]) {
						clear = false;
						break;
					}
					if (!flank && outside && d <= depth) spur.push_back(p);
				}
			}
			if (!clear) continue;
			if (Detail::Try_Flip_Block(grid, spur, low, wall.Height, held)) {
				for (int i = -1; i <= wall.Length; i++) {
					auto const p = cell(i, 0);
					if (grid.In(p.X, p.Y)) held[grid.Index(p.X, p.Y)] = 1;
				}
			}
		}
	}
}
