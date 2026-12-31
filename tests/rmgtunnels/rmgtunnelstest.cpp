/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's road tunnels: that a mouth keeps its shape on a turned copy of the map, that the lanes
// lead from way in to way in and back over the same cells, and which tunnel is fair and worth its place.

#include "rmgtunnels.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <utility>
#include <vector>

using namespace RMGTunnels;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

using Point = std::pair<int, int>;

constexpr int DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr int DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

Point Plus(Spot const & spot, Offset const & at)
{
	return {spot.X + at.X, spot.Y + at.Y};
}

constexpr Shape SHAPES[2] = {TunnelSet::Shape_Of_Further(HalfCliff::FURTHER_LIT_ROAD_TUNNELS), TunnelSet::Shape_Of_Further(HalfCliff::FURTHER_ROCK_ROAD_TUNNELS)};

Spot Copy(Shape const & shape, Spot const & spot, int sum, int copy)
{
	Size const size = Rim(shape, spot.Side);
	RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({spot.X, spot.Y}, size.Width, size.Height, sum, RMGSymmetry::Mode::FourWay, copy);
	return {RMGRoads::Turned(spot.Side, copy), at.X, at.Y};
}

Point Copy(Point const & point, int sum, int copy)
{
	RMGSymmetry::Point const at = RMGSymmetry::Transform_Cell({point.first, point.second}, sum, RMGSymmetry::Mode::FourWay, copy);
	return {at.X, at.Y};
}

// The cells of a mouth, by its tile.
std::set<Point> Cells(Shape const & shape, Spot const & spot)
{
	std::set<Point> cells;
	Block const block = Block_Of(shape, spot.Side);
	for (int i = 0; i < block.Is.Width * block.Is.Height; i++) {
		Place const place = Place_Of(shape, spot.Side, i);
		if (shape.Has_Cell(Floor_Of(spot.Side), place.Row, place.Along)) cells.insert({spot.X + block.At.X + i % block.Is.Width, spot.Y + block.At.Y + i / block.Is.Width});
	}
	return cells;
}

void Test_Mouths()
{
	bool is_whole = true;
	bool is_in = true;
	bool is_led = true;
	bool is_turned = true;
	for (Shape const & shape : SHAPES) for (int side = 0; side < SIDES; side++) {
		Spot const spot = {side, 40, 60};
		int const floor = Floor_Of(side);
		std::set<Point> const cells = Cells(shape, spot);
		std::set<Point> wanted;
		for (int row = -3; row < 4; row++) {
			for (int along = -1; along <= shape.Wide(); along++) {
				if (shape.Has_Cell(floor, row, along)) wanted.insert(Plus(spot, Cell_Of(side, row, along)));
			}
		}
		is_whole = is_whole && cells == wanted;

		int const facing = TunnelSet::Way_In(floor);
		for (int lane = 0; lane < shape.Lanes; lane++) {
			Point const in = Plus(spot, Way_In(side, lane));
			Point const before = Plus(spot, Approach(side, lane));
			is_in = is_in && cells.count(in) == 1 && cells.count(before) == 0;
			Point walk = before;
			for (int steps = 0; walk != in && steps < 4; steps++) {
				walk = {walk.first + DX[facing], walk.second + DY[facing]};
				is_led = is_led && cells.count(walk) == 1;
			}
			is_led = is_led && walk == in;
		}

		for (int copy = 1; copy < 4; copy++) {
			Spot const other = Copy(shape, spot, 301, copy);
			std::set<Point> cliff;
			std::set<Point> own_cliff;
			std::set<Point> roads;
			std::set<Point> own_roads;
			for (int along = 0; along < shape.Wide(); along++) {
				cliff.insert(Copy(Plus(spot, Cell_Of(side, 0, along)), 301, copy));
				own_cliff.insert(Plus(other, Cell_Of(other.Side, 0, along)));
			}
			for (int lane = 0; lane < shape.Lanes; lane++) {
				roads.insert(Copy(Plus(spot, Approach(side, lane)), 301, copy));
				own_roads.insert(Plus(other, Approach(other.Side, lane)));
			}
			is_turned = is_turned && cliff == own_cliff && roads == own_roads;
		}
	}
	Check(is_whole, "the tile of a mouth holds the cells of its shape");
	Check(is_in, "the ways in are cells of the mouth, the cells before it are not");
	Check(is_led, "from before the mouth it goes straight on over its cells to the way in");
	Check(is_turned, "a mouth takes the turned cliff on a copy of the map, and the same cells lead to it");
}

void Test_Ways()
{
	bool is_matched = true;
	bool is_there = true;
	bool is_back = true;
	bool is_straight = true;
	int ways = 0;
	for (Shape const & shape : SHAPES) for (int side : {WEST, NORTH}) {
		for (int length = LENGTH_LEAST - 1; length <= LENGTH_MOST + 1; length++) {
			for (int across = -ACROSS_MOST - 1; across <= ACROSS_MOST + 1; across++) {
				Spot const first = {side, 100, 100};
				int const rim = 100 + length;
				Spot const last = side == WEST ? Spot{EAST, rim, 100 + across} : Spot{SOUTH, 100 + across, rim};
				Way way;
				bool const is_wanted = length >= LENGTH_LEAST && length <= LENGTH_MOST && abs(across) <= ACROSS_MOST && abs(across) <= length - 2 * STRAIGHT;
				is_matched = is_matched && Match(first, last, way) == is_wanted && !Match(last, first, way);
				if (!is_wanted) continue;
				Match(first, last, way);
				ways++;
				std::vector<int> const there = Steps_Of(side, way, false);
				std::vector<int> const back = Steps_Of(side, way, true);
				int const in = TunnelSet::Way_In(Floor_Of(side));
				for (int i = 0; i < STRAIGHT; i++) {
					is_straight = is_straight && there[i] == in && there[there.size() - 1 - i] == in && back[i] == (in + 4) % 8 && back[back.size() - 1 - i] == (in + 4) % 8;
				}
				for (int lane = 0; lane < shape.Lanes; lane++) {
					Point const from = Plus(first, Way_In(first.Side, lane));
					Point const to = Plus(last, Way_In(last.Side, lane));
					std::vector<Point> path(1, from);
					for (int facing : there) path.push_back({path.back().first + DX[facing], path.back().second + DY[facing]});
					is_there = is_there && path.back() == to && (int)there.size() == length;
					Point walk = to;
					for (size_t i = 0; i < back.size(); i++) {
						walk = {walk.first + DX[back[i]], walk.second + DY[back[i]]};
						is_back = is_back && walk == path[path.size() - 2 - i];
					}
				}
			}
		}
	}
	Way way;
	Check(is_matched && ways > 500, "mouths match that face away from each other and lie close enough");
	Check(!Match({WEST, 0, 0}, {SOUTH, 20, 0}, way) && !Match({NORTH, 0, 0}, {NORTH, 0, 20}, way) && !Match({WEST, 20, 0}, {EAST, 0, 0}, way), "and no others");
	Check(is_there, "every lane leads from way in to way in");
	Check(is_back, "and back over the same cells");
	Check(is_straight, "three steps straight on behind each mouth");
}

void Test_Corners()
{
	bool is_matched = true;
	bool is_there = true;
	bool is_back = true;
	bool is_straight = true;
	bool is_copied = true;
	int ways = 0;
	for (Shape const & shape : SHAPES) for (int in_side : {WEST, EAST}) for (int out_side : {NORTH, SOUTH}) {
		for (int x = -45; x <= 45; x += 3) for (int y = -45; y <= 45; y += 2) {
			Spot const first = {in_side, 100, 100};
			Spot const last = {out_side, 100 + x, 100 + y};
			Way way;
			if (!Match_Corner(shape, first, last, way)) continue;
			ways++;
			is_matched = is_matched && way.IsCorner && way.Length >= LENGTH_LEAST && way.Length <= LENGTH_MOST && (in_side == WEST) == (x > 0) && (out_side == SOUTH) == (y > 0);
			int longest = 0;
			for (int lane = 0; lane < shape.Lanes; lane++) {
				std::vector<int> const there = Steps_Round(shape, first, last, lane, false);
				std::vector<int> const back = Steps_Round(shape, first, last, lane, true);
				longest = std::max(longest, (int)there.size());
				for (int i = 0; i < STRAIGHT; i++) {
					is_straight = is_straight && there[i] == TunnelSet::Way_In(Floor_Of(in_side)) && back[i] == TunnelSet::Way_In(Floor_Of(out_side));
				}
				std::vector<Point> path(1, Plus(first, Way_In(first.Side, lane)));
				for (int facing : there) path.push_back({path.back().first + DX[facing], path.back().second + DY[facing]});
				is_there = is_there && path.back() == Plus(last, Way_In(last.Side, Lane_Round(shape, first, last, lane)));
				Point walk = path.back();
				for (size_t i = 0; i < back.size(); i++) {
					walk = {walk.first + DX[back[i]], walk.second + DY[back[i]]};
					is_back = is_back && walk == path[path.size() - 2 - i];
				}
			}
			is_matched = is_matched && std::abs(longest - way.Length) <= 2;
			for (int copy = 1; copy < 4; copy++) {
				Spot a = Copy(shape, first, 301, copy);
				Spot b = Copy(shape, last, 301, copy);
				if (!Is_Along_X(a.Side)) std::swap(a, b);
				Way turned;
				is_copied = is_copied && Match_Corner(shape, a, b, turned) && turned.Length == way.Length;
			}
		}
	}
	Way way;
	Check(is_matched && ways > 500, "mouths on two sides of a corner match when both ways go into the hill");
	Check(!Match_Corner(SHAPES[0], {WEST, 0, 0}, {EAST, 20, 0}, way) && !Match_Corner(SHAPES[0], {NORTH, 0, 0}, {WEST, 0, 20}, way), "and no others");
	Check(is_there && is_back && is_straight, "the lanes lead round the corner and back over the same cells, straight on behind each mouth");
	Check(is_copied, "a tunnel round a corner is as long on every copy of the map");
}

void Test_Choice()
{
	Check(Tunnels_For_Map(100, 100) == 1 && Tunnels_For_Map(140, 140) == 2, "one tunnel, two on a large map");
	Check(Is_Worth(SHAPES[0], -1, 500) && Is_Worth(SHAPES[0], 200, 125) && !Is_Worth(SHAPES[0], 199, 125), "a tunnel opens a way or saves fifteen cells");
	Check(Is_Worth(SHAPES[0], 155, 125, LEAST_SAVED) && !Is_Worth(SHAPES[0], 154, 125, LEAST_SAVED) && !Is_Worth(SHAPES[1], -1, 125, LEAST_SAVED),
		"at a second look six cells are enough, and one lane still never is the only way");
	Check(!Is_Worth(SHAPES[1], -1, 500) && Is_Worth(SHAPES[1], 200, 125), "one of a single lane is never the only way");
	Check(Is_Fair_Way(300, 300) && Is_Fair_Way(300, 200) && !Is_Fair_Way(300, 199) && !Is_Fair_Way(300, 301) && !Is_Fair_Way(300, -1), "between starts the way never gets longer, or shorter by more than a third");
	Check(Is_Fair_Way(-1, -1) && !Is_Fair_Way(-1, 50), "starts that lie apart stay apart");
	Check(Are_Fair_Shares({5000, 5000}, {5300, 4700}) && !Are_Fair_Shares({5000, 5000}, {5500, 4500}), "no player gets much more ground near to them");
	Check(Are_Fair_Shares({5000, 5000}, {5400, 5400}) && !Are_Fair_Shares({5000, 5000}, {5000, 6000}), "new ground is shared as well");
	Check(Are_Fair_Shares({}, {}) && Are_Fair_Shares({0, 0}, {0, 0}), "nothing to share is fair");

	std::uint32_t state = 77;
	auto roll = [&state](int lo, int hi) {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return lo + (int)(state % (std::uint32_t)(hi - lo + 1));
	};
	bool is_other = true;
	int rocks = 0;
	for (int i = 0; i < 400; i++) {
		bool const first = Is_Rock_First(0, false, roll);
		rocks += first ? 1 : 0;
		is_other = is_other && Is_Rock_First(1, first, roll) != first;
	}
	Check(is_other && rocks > 150 && rocks < 250, "either kind comes first, the second is the other one");
	bool is_fit = true;
	for (bool const is_path : {false, true}) {
		is_fit = is_fit && RMGRoads::Cells_Wide(Road_To(false, is_path)) == SHAPES[0].Lanes && RMGRoads::Cells_Wide(Road_To(true, is_path)) == SHAPES[1].Lanes;
	}
	Check(is_fit && Road_To(true, true) == Kind::PATH && Road_To(true, false) == Kind::NARROW, "a road is as wide as the lanes it leads to");
}

}

int main(void)
{
	Check(FAR_ROAD >= 36 && FAR_LENGTH >= FAR_ROAD + 12, "a distant road with a bend is in reach of a mouth");
	Test_Mouths();
	Test_Ways();
	Test_Corners();
	Test_Choice();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
