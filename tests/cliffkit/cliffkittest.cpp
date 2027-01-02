/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Lays the kit of walls on made-up ground and checks that every border between a high and a low cell is either on exactly one part or
// left to its picture together with all of both its cells.

#include "cliffkit.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <map>
#include <random>
#include <string>
#include <tuple>

using namespace CliffKit;

namespace {

int Failures = 0;

void Check(bool condition, std::string const & what)
{
	if (!condition) {
		std::printf("FAILED  %s\n", what.c_str());
		++Failures;
	}
}

// Rows of cells: a digit is the level. Below it, if given, their kinds: w, t, h a style, . plain, r a ramp or another picture, m the mouth of a tunnel.
Layout Ground_Of(std::vector<std::string> const & levels, std::vector<std::string> const & kinds = {})
{
	Layout out;
	out.Size(int(levels[0].size()), int(levels.size()));
	for (int y = 0; y < out.H; ++y) {
		for (int x = 0; x < out.W; ++x) {
			Ground & g = out.Cells[size_t(y) * size_t(out.W) + size_t(x)];
			g.Level = int8_t(levels[size_t(y)][size_t(x)] - '0');
			char const kind = kinds.empty() ? '?' : kinds[size_t(y)][size_t(x)];
			g.Kind = kind == 'r' ? OTHER : kind == 'm' ? MOUTH : kind == '.' ? PLAIN : kind == 't' ? STYLE_FIRST + 1 : STYLE_FIRST;
		}
	}
	if (kinds.empty()) {
		// As the maps have it: a wall has its style on the high cell of each of its borders, and on the low one of those that are seen.
		std::vector<Ground> walls = out.Cells;
		for (int y = 0; y < out.H; ++y) {
			for (int x = 0; x < out.W; ++x) {
				bool wall = false;
				for (int side = 0; side < 4; ++side) {
					Ground const low = out.At(x + Layout::DX(side), y + Layout::DY(side)), high = out.At(x - Layout::DX(side), y - Layout::DY(side));
					int const own = out.At(x, y).Level;
					wall = wall || (low.Kind != OFF_MAP && low.Level < own) || (side < 2 && high.Kind != OFF_MAP && high.Level > own);
				}
				walls[size_t(y) * size_t(out.W) + size_t(x)].Kind = wall ? STYLE_FIRST : PLAIN;
			}
		}
		out.Cells = walls;
	}
	return out;
}

struct Seen
{
	int Parts[PART_COUNT] = {};
	int Borders = 0, Laid = 0, Pictures = 0;
};

// Counts for itself which border each part stands on, and holds that against the ground.
Seen Prove(Layout const & map, Stock const & stock, std::string const & name)
{
	Seen out;
	std::map<std::tuple<int, int, int>, int> on;
	std::map<std::tuple<int, int, int>, int> quarters;
	for (Part const & p : map.Parts) {
		++out.Parts[p.Type];
		int const t = p.Turn;
		switch (p.Type) {
			case PART_I: ++on[{ p.X, p.Y, t }]; ++on[{ p.X, p.Y, (t + 1) & 3 }]; break;
			case PART_B: ++on[t == 0 ? std::make_tuple(int(p.X), p.Y - 1, 2) : std::make_tuple(p.X - 1, int(p.Y), 3)]; break;
			case PART_O: ++quarters[{ p.X, p.Y, t }]; break;
			case PART_BI:
			case PART_BO: break;
			default: ++on[{ p.X, p.Y, t }]; break;
		}
		bool const is_rim = p.Type == PART_B || p.Type == PART_BI || p.Type == PART_BO;
		Check(map.At(p.X, p.Y).Level == p.Level, name + ": a part stands on the ground of its cell");
		Check(!is_rim || p.Turn < 2, name + ": a rim is turned to the north or the west");
		Check(stock.Is(p.Style, p.High, p.Type), name + ": only parts there are");
	}
	for (int y = 0; y < map.H; ++y) {
		for (int x = 0; x < map.W; ++x) {
			for (int side = 0; side < 4; ++side) {
				int const hx = x - Layout::DX(side), hy = y - Layout::DY(side);
				Ground const low = map.At(x, y), high = map.At(hx, hy);
				int const times = on.count({ x, y, side }) ? on[{ x, y, side }] : 0;
				on.erase({ x, y, side });
				int const step = high.Level - low.Level;
				if (low.Kind == OFF_MAP || high.Kind == OFF_MAP || step <= 0) {
					Check(times == 0, name + ": no part where there is no step");
					continue;
				}
				++out.Borders;
				out.Laid += times;
				bool const ours_low = low.Kind >= STYLE_FIRST && side < 2, ours_high = high.Kind >= STYLE_FIRST;
				bool const taken = (!ours_low || map.Covers(x, y)) && (!ours_high || map.Covers(hx, hy)) && (ours_low || ours_high) && (step == FULL || step == HALF);
				bool const others = Layout::Is_Other(low) || Layout::Is_Other(high);
				Check(times <= 1, name + ": no border twice");
				if (times == 1) {
					Check(taken, name + ": a border that is laid has no picture left");
				} else {
					++out.Pictures;
					// The faces a picture draws: the front ones with either cell, the rims with the high one.
					Check(others || !((ours_low && map.Covers(x, y)) || (ours_high && map.Covers(hx, hy))), name + ": a border that is not laid keeps both its pictures");
				}
			}
			// One high cell of four round a corner: the quarter before it is laid once, unless rims alone meet there.
			for (int t = 0; t < 4; ++t) {
				int const hx = x - Layout::DX(t) - Layout::DX(t + 1), hy = y - Layout::DY(t) - Layout::DY(t + 1);
				Layout::Border const a = map.Border_Of(hx + Layout::DX(t), hy + Layout::DY(t), t);
				Layout::Border const b = map.Border_Of(hx + Layout::DX(t + 1), hy + Layout::DY(t + 1), (t + 1) & 3);
				bool const corner = map.At(x, y).Kind != OFF_MAP && a.High != 0 && a.Laid && b.High == a.High && b.Laid && a.Style == b.Style
					&& map.At(hx, hy).Level - map.At(x, y).Level == a.High;
				int const wanted = (corner && !(t == 2 && stock.Is(a.Style, a.High, PART_B))) ? 1 : 0;
				Check((quarters.count({ x, y, t }) ? quarters[{ x, y, t }] : 0) == wanted, name + ": one quarter before each outer corner");
			}
		}
	}
	Check(on.empty(), name + ": no part off the map");
	return out;
}

uint8_t const LEDGES[STYLES_MAX][2] = { { 0, 0 }, { 2, 1 } };

// Every plant stands on the hill over a wall that is laid, or on a ledge there is.
void Prove_Plants(Layout & map, std::string const & name)
{
	Growth growth;
	std::fill(std::begin(growth.Top), std::end(growth.Top), uint8_t(100));
	std::fill(std::begin(growth.Ledge), std::end(growth.Ledge), uint8_t(100));
	map.Grow(growth, LEDGES);
	for (Plant const & plant : map.Plants) {
		Check(map.At(plant.X, plant.Y).Level == plant.Level, name + ": a plant stands on the ground of its cell");
		if (plant.Ledge < 0) {
			Check(map.Covers(plant.X, plant.Y), name + ": a plant on the hill stands where the picture has gone");
			for (int side = 0; side < 4; ++side) Check(map.Border_Of(plant.X, plant.Y, side).High == 0, name + ": no plant in the way of a wall");
		} else {
			Check(plant.Ledge < LEDGES[plant.Style][Stock::Row(plant.High)] && map.Border_Of(plant.X, plant.Y, plant.Turn).Laid, name + ": a plant on a ledge there is");
		}
	}
}

Seen Lay(char const * name, Layout map, Stock const & stock = Stock::All())
{
	map.Lay(stock);
	Seen const seen = Prove(map, stock, name);
	Prove_Plants(map, name);
	std::printf("%-34s %3d borders, %3d laid, %3d pictures:", name, seen.Borders, seen.Laid, seen.Pictures);
	for (int k = 0; k < PART_COUNT; ++k) if (seen.Parts[k]) std::printf(" %d %s", seen.Parts[k], PART_NAMES[k]);
	std::printf("\n");
	return seen;
}

}

int main()
{
	// The same run in the two orientations. Its first three parts straddle an eight-cell batch boundary.
	Stock rock = Stock::All();
	rock.Relief[0][0] = rock.Relief[0][1] = rock.Relief[1][0] = true;
	for (int turn = 0; turn < 2; ++turn) {
		Layout cliff;
		for (int i = 0; i < 96; ++i) {
			Part p;
			p.X = int16_t(turn ? 5 : 7 + i);
			p.Y = int16_t(turn ? 104 - i : 5);
			p.Turn = uint8_t(turn);
			p.Type = uint8_t(i % 3);
			p.High = uint8_t(turn ? HALF : FULL);
			cliff.Parts.push_back(p);
		}
		auto const plain = cliff.Parts;
		cliff.Vary_Rock(rock);
		auto const faces = cliff.Parts;
		int last = -1, seen = 0;
		Check(faces.front().Relief != 0, "a formation can cross a batch boundary");
		for (size_t i = 0; i < faces.size();) {
			if (!faces[i].Relief) {
				++i;
				continue;
			}
			int const shape = (faces[i].Relief - 1) / RUN_LENGTH;
			Check(shape < FORMATIONS && shape != last, "consecutive formations differ");
			last = shape;
			seen |= 1 << shape;
			if (i + RUN_LENGTH > faces.size()) {
				Check(false, "incomplete formation");
				break;
			}
			for (int j = 0; j < RUN_LENGTH; ++j) {
				Check(faces[i++].Relief == 1 + shape * RUN_LENGTH + j, "the pieces follow the face in order");
			}
		}
		Check(seen == (1 << FORMATIONS) - 1, "all profiles occur on a long run");
		std::reverse(cliff.Parts.begin(), cliff.Parts.end());
		cliff.Vary_Rock(rock);
		Check(std::equal(faces.begin(), faces.end(), cliff.Parts.rbegin()), "order of discovery does not affect the shape");
		cliff.Vary_Rock(Stock::All());
		Check(std::equal(plain.begin(), plain.end(), cliff.Parts.rbegin()), "ordinary parts survive a missing rock kit");
	}
	Stock extended = rock;
	extended.Crags[0][0] = extended.Crags[0][1] = true;
	int cuts = 0;
	for (int turn = 0; turn < 2; ++turn) {
		for (int length = 1; length <= 128; ++length) {
			Layout cliff;
			for (int i = 0; i < length; ++i) {
				Part p;
				p.X = int16_t(turn ? length : 7 + i);
				p.Y = int16_t(turn ? 136 - i : length);
				p.Turn = uint8_t(turn);
				p.High = uint8_t(turn ? HALF : FULL);
				cliff.Parts.push_back(p);
			}
			cliff.Vary_Rock(rock);
			auto const previous = cliff.Parts;
			cliff.Vary_Rock(extended);
			auto const varied = cliff.Parts;
			int recent[3] = { -1, -1, -1 };
			for (int i = 0; i < length;) {
				int const first = varied[i].Relief - RUN_PARTS - 1;
				if (!varied[i].Relief) {
					Check(length - i <= 3, "only a short tail can use plain faces");
					++i;
					continue;
				}
				int cut = 0;
				while (cut < CRAGS && CRAG_START[cut] != first) ++cut;
				Check(cut < CRAGS, "a complete formation starts at its first piece");
				if (cut == CRAGS) break;
				cuts |= 1 << cut;
				for (int last : recent) Check(cut != last, "a cut skips the three preceding formations");
				recent[2] = recent[1];
				recent[1] = recent[0];
				recent[0] = cut;
				int const width = CRAG_START[cut + 1] - first;
				Check(i + width <= length, "a cut stays on its run");
				if (i + width > length) break;
				for (int j = 0; j < width; ++j) {
					Check(varied[i++].Relief == RUN_PARTS + 1 + first + j, "consecutive rock pieces across batches");
				}
			}
			std::reverse(cliff.Parts.begin(), cliff.Parts.end());
			cliff.Vary_Rock(extended);
			Check(std::equal(varied.begin(), varied.end(), cliff.Parts.rbegin()), "reproducible cut order");
			cliff.Vary_Rock(rock);
			Check(std::equal(previous.begin(), previous.end(), cliff.Parts.rbegin()), "missing extension restores the three-cell kit");
		}
	}
	Check(cuts == (1 << CRAGS) - 1, "all cuts used");
	Check(Mirrored_Relief(0u) == 0u, "zero relief mirrors to zero");
	for (uint8_t r = 1u; r <= uint8_t(RUN_PARTS + CRAG_PARTS); ++r) {
		Check(Mirrored_Relief(Mirrored_Relief(r)) == r, "mirrored relief is an involution");
	}
	{
		Layout cliff;
		for (int i = 0; i < 64; ++i) {
			Part p;
			p.X = int16_t(10 + i);
			p.Y = 12;
			p.Turn = 0;
			p.High = FULL;
			cliff.Parts.push_back(p);
		}
		cliff.Vary_Rock(extended);
		int seen_mirror = 0;
		for (size_t i = 0; i < cliff.Parts.size();) {
			if (!cliff.Parts[i].Relief) { ++i; continue; }
			int const first = cliff.Parts[i].Relief - RUN_PARTS - 1;
			int cut = 0;
			while (cut < CRAGS && CRAG_START[cut] != first) ++cut;
			if (cut == CRAGS) break;
			int const width = CRAG_START[cut + 1] - first;
			uint8_t const m = cliff.Parts[i].Flags & FLAG_MIRROR;
			seen_mirror |= m ? 2 : 1;
			for (int j = 0; j < width; ++j) {
				Check((cliff.Parts[i + j].Flags & FLAG_MIRROR) == m, "all slots in a formation share mirror flag");
			}
			i += size_t(width);
		}
		Check(seen_mirror == 3, "both mirrored and unmirrored formations occur");
	}
	std::printf("variable rock runs of 1 to 128 cells in both orientations checked\n");
	for (int stop = 0; stop < 6; ++stop) {
		Layout cliff;
		for (int i = 0; i < 5; ++i) {
			Part p;
			p.X = int16_t(i);
			if (i == 2) {
				if (stop == 0) continue;
				if (stop == 1) p.Type = PART_I;
				if (stop == 2) p.Style = 1;
				if (stop == 3) p.Level = 2;
				if (stop == 4) p.High = HALF;
				if (stop == 5) p.Type = PART_TL;
			}
			cliff.Parts.push_back(p);
		}
		auto const plain = cliff.Parts;
		cliff.Vary_Rock(rock);
		Check(cliff.Parts == plain, "a profile stops at gaps, corners, style and height changes and tunnel ends");
	}
	std::printf("rock formations on full south and half east faces, order, gaps and fallback checked\n");

	for (int turn = 0; turn < 4; ++turn) {
		for (int lanes = 1; lanes <= 3; ++lanes) {
			Portal const shape{turn, lanes, lanes == 3};
			int count = 0;
			int side_count = 0;
			int first = -1;
			bool slots[2][15] = {};
			for (int row = 0; row < shape.Depth(); ++row) {
				for (int along = 0; along < shape.Width(); ++along) {
					if (!shape.Present(along, row)) continue;
					int const sub = shape.Sub(along, row);
					bool const side = shape.Side(along);
					if (sub < 0 || sub >= 15) {
						Check(false, "portal slot bounds");
						continue;
					}
					Check(!slots[side][sub], "each portal subtile belongs to one cell");
					slots[side][sub] = true;
					if (!side && (first == -1 || sub < first)) first = sub;
					++count;
					side_count += side;
				}
			}
			Check(first == int(!shape.Stock), "first occupied subtile");
			Check(count == (shape.Stock ? 15 : (shape.Front() ? 3 * lanes + 4 : 2 * lanes + 2)), "portal footprint");
			Check(side_count == (shape.Stock && shape.Front() ? 3 : 0), "side strip only on front stock tunnels");
			int const approach = shape.LowRow();
			int const crest = approach + (shape.Front() ? -1 : 1);
			Check(!shape.Plateau(approach) && shape.Plateau(crest), "the face runs along the plateau edge");
			Check(shape.Lane(shape.Axis()), "anchor belongs to the road");
			Check(shape.X(shape.Axis(), approach) - shape.X(shape.Axis(), crest) == Layout::DX(turn)
				&& shape.Y(shape.Axis(), approach) - shape.Y(shape.Axis(), crest) == Layout::DY(turn), "portal opens away from hill");
			int const sign = Layout::DX(turn + 1) + Layout::DY(turn + 1);
			Check(2 * shape.Axis() + (lanes == 2 ? sign : 0) == shape.Width() - 1, "even and odd spans share a centred arch");
		}
	}
	std::printf("12 portal footprints across four directions checked\n");
	Seen s = Lay("one cell alone (a pillar)", Ground_Of({ "00000", "00000", "00400", "00000", "00000" }));
	Check(s.Laid == 4 && s.Parts[PART_S] + s.Parts[PART_SB] == 2 && s.Parts[PART_O] == 3 && s.Parts[PART_B] == 2 && s.Parts[PART_BO] == 1, "a pillar: two faces, three quarters, two rims and their joint");
	s = Lay("a hill", Ground_Of({ "0000000", "0444440", "0444440", "0444440", "0444440", "0000000" }));
	Check(s.Laid == 18 && s.Pictures == 0 && s.Parts[PART_O] == 3 && s.Parts[PART_BO] == 1 && s.Parts[PART_B] == 9, "a hill is closed all round");
	s = Lay("a pit", Ground_Of({ "4444444", "4000004", "4000004", "4000004", "4000004", "4444444" }));
	Check(s.Laid == 18 && s.Pictures == 0 && s.Parts[PART_I] == 3 && s.Parts[PART_BI] == 1, "a pit: three inner corners and a joint of rims");
	s = Lay("a pit of one cell", Ground_Of({ "44444", "44444", "44044", "44444", "44444" }));
	Check(s.Laid == 4 && s.Parts[PART_I] == 0, "four walls round one cell are four pieces");
	s = Lay("zigzag every cell", Ground_Of({ "4444440", "4444400", "4444000", "4440000", "4400000", "4000000" }));
	Check(s.Pictures == 0 && s.Parts[PART_I] >= 4 && s.Parts[PART_O] >= 4, "a zigzag is corners alone");
	s = Lay("zigzag the other way", Ground_Of({ "0444444", "0044444", "0004444", "0000444", "0000044", "0000004" }));
	Check(s.Pictures == 0, "a zigzag of a face and a rim");
	s = Lay("zigzag every second cell", Ground_Of({ "44444400", "44444400", "44440000", "44440000", "44000000", "44000000", "00000000" }));
	Check(s.Pictures == 0, "a slow zigzag");
	s = Lay("a bay", Ground_Of({ "4444444", "4440444", "4440444", "4440444", "0000000", "0000000" }));
	Check(s.Pictures == 0, "a bay one cell wide");
	s = Lay("two hills that touch", Ground_Of({ "000000", "044000", "044000", "000440", "000440", "000000" }));
	Check(s.Pictures == 0, "two hills at one corner");
	s = Lay("full meets half", Ground_Of({ "4444444", "4444444", "4442222", "0000000", "0000000" }));
	Check(s.Pictures == 0 && s.Parts[PART_ER] + s.Parts[PART_EL] >= 1, "the full wall is closed where the half one begins");
	s = Lay("half on half", Ground_Of({ "4444444", "4444444", "2222222", "2222222", "0000000", "0000000" }));
	Check(s.Pictures == 0 && s.Laid == 14, "two half walls above each other");
	s = Lay("into a ramp", Ground_Of({ "44444444", "44444444", "00000200", "00000000" }, { "........", "wwwww.ww", "wwwwwrww", "........" }));
	Check(s.Parts[PART_TR] == 0 && s.Parts[PART_ER] == 0 && s.Laid >= 5, "a wall runs on into the picture of a ramp");
	s = Lay("into a tunnel", Ground_Of({ "44444444", "44444444", "00000000", "00000000" }, { "........", "wwwwwwww", "wwwmmwww", "........" }));
	Check(s.Parts[PART_TR] == 1 && s.Parts[PART_TL] == 1 && s.Parts[PART_ER] + s.Parts[PART_EL] == 0, "a wall runs flat into the mouth of a tunnel");
	Stock bare = Stock::All();
	bare.Bare = 1u;
	s = Lay("a pit without rims", Ground_Of({ "4444444", "4000004", "4000004", "4000004", "4000004", "4444444" }), bare);
	Check(s.Laid == 18 && s.Pictures == 0 && s.Parts[PART_I] == 1, "without rims only the inner corner of two near sides is whole");
	s = Lay("a style meets another", Ground_Of({ "44444444", "44444444", "00000000", "00000000" }, { "........", "wwwwtttt", "wwwwtttt", "........" }));
	Check(s.Laid == 8 && s.Parts[PART_ER] == 1 && s.Parts[PART_EL] == 1, "each style is closed where the other begins");
	s = Lay("a step of three levels", Ground_Of({ "77777777", "77777777", "33344433", "00000000" }, { "........", "wwwwwwww", "wwwwwwww", "........" }));
	Check(s.Pictures > 0, "a step the kit has not stays a picture");
	Lay("bare ground", Ground_Of({ "4444", "4444", "0000" }, { "....", "....", "...." }));

	Stock few;
	few.Has[0][0] = few.Has[0][1] = uint16_t((1u << PART_S) | (1u << PART_O));
	s = Lay("two parts alone, a hill", Ground_Of({ "0000000", "0444440", "0444440", "0444440", "0000000" }), few);
	Check(s.Pictures == 0 && s.Parts[PART_O] == 4 && s.Parts[PART_S] == 16, "S and O make a whole hill");
	Lay("two parts alone, a zigzag", Ground_Of({ "4444440", "4444400", "4444000", "4440000", "4400000", "4000000" }), few);
	Stock full_only;
	full_only.Has[0][0] = few.Has[0][0];
	s = Lay("no half walls in stock", Ground_Of({ "444444", "444444", "222222", "222222" }), full_only);
	Check(s.Laid == 0, "what is not in stock stays a picture");

	s = Lay("stock tunnel with the road under its roof", Ground_Of({ "44444444", "44400444", "00000000", "00000000" },
		{ "........", "wwwmmwww", "wwwmmwww", "........" }));
	Check(s.Parts[PART_TL] == 1 && s.Parts[PART_TR] == 1, "both cheeks meet a recessed portal");

	s = Lay("wall against a raised tunnel roof", Ground_Of({ "444444444", "444444444", "000000000", "000000000" },
		{ ".........", "wwmmmmmww", "wwmmmmmww", "........." }));
	Check(s.Parts[PART_TL] == 1 && s.Parts[PART_TR] == 1, "both edges run up to the roof");
	Check(!s.Parts[PART_B] && !s.Parts[PART_BO] && !s.Parts[PART_BI], "no stray rim along the side of the roof");

	Layout coast = Ground_Of({ "44444444", "44444444", "00000000", "00000000" });
	for (Ground & g : coast.Cells) {
		if (g.Kind >= STYLE_FIRST) g.Kind = STYLE_FIRST + 7;
	}
	coast.Lay(Stock::All());
	Check(coast.Taken == 8, "full coastal run");
	coast.Lay(Stock{});
	Check(coast.Taken == 0 && coast.Parts.empty(), "missing coast retains the pictures");
	for (Ground & g : coast.Cells) g.Level = 0;
	coast.Lay(Stock::All());
	Check(coast.Parts.empty() && !coast.Covers(2, 1), "no wall after a collapse");

	Layout bluff = Ground_Of({ "44444444", "44444444", "00000000", "00000000" });
	for (Ground & g : bluff.Cells) {
		if (g.Kind >= STYLE_FIRST) g.Kind = STYLE_FIRST + 10;
	}
	Stock bluff_stock = Stock::All();
	bluff_stock.Crags[10][0] = true;
	bluff_stock.Relief[10][0] = true;
	bluff.Lay(bluff_stock);
	bluff.Vary_Rock(bluff_stock);
	Check(bluff.Taken == 8 && std::any_of(bluff.Parts.begin(), bluff.Parts.end(), [](Part const & p) { return p.Style == 10 && p.Relief > RUN_PARTS; }),
		"style slot 10 (BLUFF) lays and emits CRAG relief without ROCK1..9");

	std::mt19937 roll(20261230u);
	int laid = 0, borders = 0;
	for (int round = 0; round < 12000; ++round) {
		Layout map;
		map.Size(12, 12);
		int const kind = round % 4;
		std::vector<std::string> levels(12, std::string(12, '0'));
		for (auto & row : levels) for (char & c : row) c = kind == 0 ? "04"[roll() % 2] : kind == 1 ? "024"[roll() % 3] : kind == 2 ? "02468"[roll() % 5] : "00013444"[roll() % 8];
		map = Ground_Of(levels);
		if (round % 3) {
			for (Ground & g : map.Cells) {
				unsigned const r = roll() % 40u;
				if (r == 0u) g.Kind = OTHER;
				else if (r == 1u) g.Kind = PLAIN;
				else if (r < 8u && g.Kind >= STYLE_FIRST) g.Kind = STYLE_FIRST + 1;
			}
		}
		Stock const stock = round % 5 == 4 ? few : round % 7 == 3 ? bare : Stock::All();
		map.Lay(stock);
		Seen const seen = Prove(map, stock, "ground at random");
		Prove_Plants(map, "ground at random");
		laid += seen.Laid;
		borders += seen.Borders;
		if (kind == 0 && round % 3 == 0 && round % 5 != 4) {
			Check(seen.Pictures == 0, "random ground of full steps is laid whole");
		}
		if (Failures > 20) break;
	}
	std::printf("12000 grounds at random: %d borders, %d laid\n", borders, laid);
	std::printf(Failures == 0 ? "all right\n" : "%d failures\n", Failures);
	return Failures == 0 ? 0 : 1;
}
