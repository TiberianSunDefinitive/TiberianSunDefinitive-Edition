/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The levelling rule of pavement (pavelevel.h): verdicts, corner levels, checks and price.

#include "pavelevel.h"
#include "rampcorners.h"

#include <cstdint>
#include <cstdio>
#include <functional>
#include <vector>


namespace {

using namespace PaveLevel;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


int const MAP_W = 48;
int const MAP_H = 48;


/*
 * A small map built from point levels: each cell takes the lowest of its corners as its Height and
 * the ramp its corners give, and may then be given other data (a cliff). The engine reads a point's
 * level from its own cell, as here. A cell is levelable unless marked or within one cell of the edge
 * (Can_Level_Cell wants all eight neighbours on the map).
 */
struct TestMap {
	std::vector<int> Point;				// (MAP_W + 1) x (MAP_H + 1) levels the cells were made from.
	std::vector<int> CellH;
	std::vector<int> CellR;
	std::vector<char> Blocked;			// Per cell: may not be reshaped (a tree, a building, a cliff tile).
	std::vector<char> NoGround;			// Per cell: fails the stock pavement test.
	std::vector<char> Paved;
	std::vector<char> Far;				// Per cell: out of reach.

	TestMap(std::function<int(int, int)> level = [](int, int) { return(0); })
	{
		Point.resize((MAP_W + 1) * (MAP_H + 1));
		for (int y = 0; y <= MAP_H; y++) {
			for (int x = 0; x <= MAP_W; x++) {
				Point[y * (MAP_W + 1) + x] = level(x, y);
			}
		}
		Blocked.assign(MAP_W * MAP_H, 0);
		NoGround.assign(MAP_W * MAP_H, 0);
		Paved.assign(MAP_W * MAP_H, 0);
		Far.assign(MAP_W * MAP_H, 0);
		Derive();
	}

	void Derive(void)
	{
		CellH.assign(MAP_W * MAP_H, 0);
		CellR.assign(MAP_W * MAP_H, 0);
		for (int y = 0; y < MAP_H; y++) {
			for (int x = 0; x < MAP_W; x++) {
				int const c[4] = { P(x, y), P(x + 1, y), P(x + 1, y + 1), P(x, y + 1) };
				int const low = std::min(std::min(c[0], c[1]), std::min(c[2], c[3]));
				int const ramp = Ramp_For(c[0], c[1], c[2], c[3]);
				CellH[y * MAP_W + x] = low;
				CellR[y * MAP_W + x] = ramp < 0 ? 13 : ramp;
			}
		}
	}

	void Set_Cell(int x, int y, int height, int ramp)
	{
		CellH[y * MAP_W + x] = height;
		CellR[y * MAP_W + x] = ramp;
	}

	bool On(int x, int y) const { return(x >= 0 && y >= 0 && x < MAP_W && y < MAP_H); }
	int P(int x, int y) const { return(Point[std::clamp(y, 0, MAP_H) * (MAP_W + 1) + std::clamp(x, 0, MAP_W)]); }

	int Height(int x, int y) const { return(CellH[y * MAP_W + x]); }
	int Ramp(int x, int y) const { return(CellR[y * MAP_W + x]); }

	bool Levelable(int x, int y) const
	{
		if (!On(x, y) || Blocked[y * MAP_W + x]) {
			return(false);
		}
		return(x > 0 && y > 0 && x < MAP_W - 1 && y < MAP_H - 1);
	}

	// The grid and cell inputs the engine's PavePlan::Build fills.
	void Fill(int x0, int y0, int x1, int y1, Grid & grid, std::vector<CellIn> & cells) const
	{
		grid.Reset(x0, y0, x1, y1);
		for (int py = grid.Y0; py < grid.Y0 + grid.Height; py++) {
			for (int px = grid.X0; px < grid.X0 + grid.Width; px++) {
				int const i = grid.Index(px, py);
				if (!On(px, py)) {
					grid.State[i] = VOIDPT;
					continue;
				}
				grid.Level[i] = Height(px, py) + RampCorners::First(Ramp(px, py));
				grid.CellHeight[i] = Height(px, py);
				bool const fixed = !Levelable(px, py) || !Levelable(px - 1, py) || !Levelable(px, py - 1) || !Levelable(px - 1, py - 1);
				grid.State[i] = fixed ? FIXED : FREE;
			}
		}
		cells.clear();
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				CellIn in;
				in.OnMap = On(x, y);
				if (in.OnMap) {
					in.Paved = Paved[y * MAP_W + x] != 0;
					in.GroundOk = NoGround[y * MAP_W + x] == 0;
					in.InReach = Far[y * MAP_W + x] == 0;
					in.OwnFlat = Ramp(x, y) == 0;
				}
				cells.push_back(in);
			}
		}
	}
};


struct Case {
	Grid G;
	std::vector<CellIn> Cells;
	Plan Result;
	int X0, Y0, X1, Y1, Target, Reach, Span;

	Case(TestMap const & map, int x0, int y0, int x1, int y1, int target, int reach = 2, int span = 4, bool cliff_back = true, bool drag = true)
		: X0(x0), Y0(y0), X1(x1), Y1(y1), Target(target), Reach(reach), Span(span)
	{
		map.Fill(x0, y0, x1, y1, G, Cells);
		Result = Solve(G, x0, y0, x1, y1, Cells, target, reach, span, cliff_back, drag);
	}

	void Resolve(bool cliff_back = true, bool drag = true)
	{
		Result = Solve(G, X0, Y0, X1, Y1, Cells, Target, Reach, Span, cliff_back, drag);
	}

	int Verdict(int x, int y) const { return(Result.Verdicts[(y - Y0) * (X1 - X0 + 1) + (x - X0)]); }
	int Old(int px, int py) const { return(G.Level[G.Index(px, py)]); }
	int New(int px, int py) const { return(Result.NewLevel[G.Index(px, py)]); }
	bool Moved(int px, int py) const { return(Result.Changed[G.Index(px, py)] != 0); }

	int Count(int verdict) const
	{
		int count = 0;
		for (unsigned char v : Result.Verdicts) {
			count += (v == verdict) ? 1 : 0;
		}
		return(count);
	}

	bool Any_Moved(void) const
	{
		for (unsigned char c : Result.Changed) {
			if (c) {
				return(true);
			}
		}
		return(false);
	}

	bool Paved_Corner(int px, int py) const
	{
		for (int y = Y0; y <= Y1; y++) {
			for (int x = X0; x <= X1; x++) {
				CellIn const & in = Cells[(y - Y0) * (X1 - X0 + 1) + (x - X0)];
				if (in.OnMap && in.Paved && px >= x && px <= x + 1 && py >= y && py <= y + 1) {
					return(true);
				}
			}
		}
		return(false);
	}

	int Distance_To_Level(int px, int py) const
	{
		int best = 1 << 20;
		for (int y = Y0; y <= Y1; y++) {
			for (int x = X0; x <= X1; x++) {
				if (Verdict(x, y) != LEVEL) {
					continue;
				}
				for (int cy = y; cy <= y + 1; cy++) {
					for (int cx = x; cx <= x + 1; cx++) {
						best = std::min(best, Chebyshev(px, py, cx, cy));
					}
				}
			}
		}
		return(best);
	}

	// Every promise of the rule, checked on the result.
	bool Sound(void) const
	{
		for (int py = G.Y0; py < G.Y0 + G.Height; py++) {
			for (int px = G.X0; px < G.X0 + G.Width; px++) {
				int const i = G.Index(px, py);
				if (!Moved(px, py)) {
					continue;
				}
				if (G.State[i] != FREE || Paved_Corner(px, py)) {
					return(false);
				}
				if (Distance_To_Level(px, py) > Span) {
					return(false);
				}
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if ((dx == 0 && dy == 0) || !G.Inside(px + dx, py + dy)) {
							continue;
						}
						int const j = G.Index(px + dx, py + dy);
						if (G.State[j] != VOIDPT && std::abs(Result.NewLevel[i] - Result.NewLevel[j]) > 1) {
							return(false);
						}
					}
				}
			}
		}
		for (int cy = G.Y0; cy + 1 < G.Y0 + G.Height; cy++) {
			for (int cx = G.X0; cx + 1 < G.X0 + G.Width; cx++) {
				if (!Result.Write[G.Index(cx, cy)]) {
					continue;
				}
				if (Ramp_For(New(cx, cy), New(cx + 1, cy), New(cx + 1, cy + 1), New(cx, cy + 1)) < 0) {
					return(false);
				}
			}
		}
		for (int y = Y0; y <= Y1; y++) {
			for (int x = X0; x <= X1; x++) {
				int const v = Verdict(x, y);
				int const c[4] = { New(x, y), New(x + 1, y), New(x + 1, y + 1), New(x, y + 1) };
				if (v == LEVEL && (c[0] != Target || c[1] != Target || c[2] != Target || c[3] != Target)) {
					return(false);
				}
				if (v == FLAT && Result.Write[G.Index(x, y)] && (c[1] != c[0] || c[2] != c[0] || c[3] != c[0])) {
					return(false);
				}
			}
		}
		return(true);
	}
};


bool Same(Plan const & a, Plan const & b)
{
	return(a.Verdicts == b.Verdicts && a.NewLevel == b.NewLevel && a.Changed == b.Changed && a.Write == b.Write
		&& a.Paved == b.Paved && a.Levelled == b.Levelled && a.Outside == b.Outside && a.Rounds == b.Rounds);
}


// The map after the plan is carried out: written cells take their new corners and paved cells are pavement.
TestMap Carried_Out(TestMap map, Case const & c)
{
	for (int cy = c.G.Y0; cy + 1 < c.G.Y0 + c.G.Height; cy++) {
		for (int cx = c.G.X0; cx + 1 < c.G.X0 + c.G.Width; cx++) {
			if (!map.On(cx, cy) || !c.Result.Write[c.G.Index(cx, cy)]) {
				continue;
			}
			int const k[4] = { c.New(cx, cy), c.New(cx + 1, cy), c.New(cx + 1, cy + 1), c.New(cx, cy + 1) };
			int const low = std::min(std::min(k[0], k[1]), std::min(k[2], k[3]));
			map.Set_Cell(cx, cy, low, Ramp_For(k[0], k[1], k[2], k[3]));
		}
	}
	for (int y = c.Y0; y <= c.Y1; y++) {
		for (int x = c.X0; x <= c.X1; x++) {
			int const v = c.Verdict(x, y);
			if (map.On(x, y) && (v == LEVEL || v == FLAT)) {
				map.Paved[y * MAP_W + x] = 1;
			}
		}
	}
	return(map);
}


uint32_t Seed = 0x2468ACE1u;

int Random(int range)
{
	Seed = Seed * 1664525u + 1013904223u;
	return((int)((Seed >> 8) % (uint32_t)range));
}


// Ground that is valid everywhere: the lowest of a few cones of slope one.
TestMap Random_Field(void)
{
	int const cones = 2 + Random(5);
	int cx[8];
	int cy[8];
	int ch[8];
	for (int i = 0; i < cones; i++) {
		cx[i] = Random(MAP_W);
		cy[i] = Random(MAP_H);
		ch[i] = Random(4);
	}
	TestMap map([&](int x, int y) {
		int level = 7;
		for (int i = 0; i < cones; i++) {
			level = std::min(level, ch[i] + Chebyshev(x, y, cx[i], cy[i]));
		}
		return(level);
	});
	for (int i = 0; i < MAP_W * MAP_H; i++) {
		map.Blocked[i] = Random(100) < 8 ? 1 : 0;
		map.NoGround[i] = Random(100) < 4 ? 1 : 0;
		map.Paved[i] = Random(100) < 3 ? 1 : 0;
	}
	return(map);
}


void Test_Flat_Ground(void)
{
	TestMap map([](int, int) { return(2); });
	Case c(map, 10, 10, 13, 13, 2);
	Check(c.Count(FLAT) == 16, "1. flat ground at the level: every cell is paved as it lies");
	Check(!c.Any_Moved() && c.Result.Levelled == 0, "1. flat ground at the level: no point moves");
	Check(Price(c.Result.Paved, 16, 75, c.Result.Levelled, 10, false) == 75, "1. flat ground at the level: one pad, no level fee");
}


void Test_Even_Rise(void)
{
	TestMap map([](int x, int) { return(x <= 10 ? 0 : 1); });
	Case c(map, 10, 10, 13, 13, 0);
	Check(c.Count(LEVEL) == 16, "2. an even one-level rise: every cell is levelled");
	bool corners = true;
	for (int py = 10; py <= 14; py++) {
		for (int px = 10; px <= 14; px++) {
			corners = corners && c.New(px, py) == 0;
		}
	}
	Check(corners, "2. an even one-level rise: every corner ends at the level");
	Check(c.Sound(), "2. an even one-level rise: the ground outside stays within the slope band");
}


void Test_Random_Fields(void)
{
	bool sound = true;
	bool deterministic = true;
	int levelled = 0;
	for (int round = 0; round < 200; round++) {
		TestMap map = Random_Field();
		int const x0 = 2 + Random(MAP_W - 20);
		int const y0 = 2 + Random(MAP_H - 20);
		int const x1 = x0 + Random(16);
		int const y1 = y0 + Random(16);
		int const target = map.Height(x0, y0);
		bool const cliff = Random(2) == 0;
		Case c(map, x0, y0, x1, y1, target, 2, 4, cliff);
		Case again(map, x0, y0, x1, y1, target, 2, 4, cliff);
		sound = sound && c.Sound();
		deterministic = deterministic && Same(c.Result, again.Result);
		levelled += c.Result.Levelled;
	}
	Check(sound, "3. 200 generated fields: every result passes every check");
	Check(deterministic, "3. 200 generated fields: two solves of one input agree");
	Check(levelled > 0, "3. 200 generated fields: some cells were levelled");
}


void Test_Corner_Beyond_Reach(void)
{
	TestMap map([](int x, int) { return(std::clamp(x - 11, 0, 3)); });
	Case c(map, 10, 10, 13, 13, 0);
	bool far = true;
	bool near = true;
	for (int y = 10; y <= 13; y++) {
		far = far && c.Verdict(13, y) != LEVEL;
		near = near && c.Verdict(11, y) == LEVEL && c.Verdict(12, y) == LEVEL && c.Verdict(10, y) == FLAT;
	}
	Check(far, "4. a corner 3 levels off with reach 2: that cell is not levelled");
	Check(near, "4. a corner 3 levels off with reach 2: the rest are");
	Check(c.Sound(), "4. a corner 3 levels off with reach 2: the result passes the checks");
}


void Test_High_Flat_Cell(void)
{
	TestMap map([](int x, int y) { return((x >= 12 && x <= 13 && y >= 12 && y <= 13) ? 3 : 0); });
	for (int y = 11; y <= 13; y++) {
		for (int x = 11; x <= 13; x++) {
			if (x != 12 || y != 12) {
				map.Blocked[y * MAP_W + x] = 1;
				map.NoGround[y * MAP_W + x] = 1;
			}
		}
	}
	Case c(map, 10, 10, 13, 13, 0);
	Check(c.Verdict(12, 12) == FLAT, "5. a flat cell 3 levels above the level stays flat");
	Check(c.Result.Paved == 16 - 8, "5. a flat cell 3 levels above the level is counted as paved");
}


void Test_Cliff_Foot(void)
{
	TestMap map;
	for (int y = 0; y < MAP_H; y++) {
		for (int x = 13; x < MAP_W; x++) {
			map.Set_Cell(x, y, 4, 0);
		}
		map.Blocked[y * MAP_W + 13] = 1;
		map.NoGround[y * MAP_W + 13] = 1;
	}
	// Cell (12, 12) reads its right corners from the cliff top; cell (10, 12) is levelled near it.
	TestMap near = map;
	near.Set_Cell(10, 12, 0, 1);
	Case c(near, 10, 12, 12, 12, 0);
	Check(c.Verdict(12, 12) == FLAT, "6. a flat cell with one corner on the cliff top is paved as it lies");
	Check(c.Verdict(10, 12) == LEVEL && !c.Any_Moved(), "6. levelling at the cliff foot moves none of the cliff top");
	// Cell (11, 12) has the cliff top two cells down and right: written, it would be clear ground and turn to rock.
	map.Set_Cell(11, 12, 0, 1);
	Case foot(map, 10, 12, 12, 12, 0);
	Check(foot.Verdict(11, 12) == REFUSED_SLOPE && !foot.Any_Moved(), "6. a cell the cliff rule would turn to rock is not written");
	foot.Resolve(false);
	Check(foot.Verdict(11, 12) == LEVEL, "6. without the cliff rule the same cell is levelled");
}


void Test_Distant_Cliff(void)
{
	TestMap map([](int x, int y) {
		if (x >= 17) {
			return(4);
		}
		return((x == 12 && y == 12) ? 1 : 0);
	});
	for (int y = 0; y < MAP_H; y++) {
		map.Blocked[y * MAP_W + 16] = 1;
	}
	Case c(map, 10, 10, 13, 13, 0);
	bool none = c.Count(REFUSED_GROUND) == 0 && c.Count(REFUSED_SLOPE) == 0 && c.Count(REFUSED_REACH) == 0;
	Check(none && c.Result.Levelled == 4, "7. a fixed point 4 levels up, 2 cells off: no cell is refused");
}


void Test_Fixed_Corner(void)
{
	TestMap map([](int x, int y) { return(((x == 11 && y == 11) || (x == 14 && y == 14)) ? 1 : 0); });
	// A tree on the cell above and left of the point fixes it; the cell is outside the rectangle.
	map.Blocked[10 * MAP_W + 10] = 1;
	Case c(map, 11, 11, 16, 16, 0);
	bool sharing = c.Verdict(11, 11) == REFUSED_SLOPE;
	bool bump = c.Verdict(13, 13) == LEVEL && c.Verdict(14, 13) == LEVEL && c.Verdict(13, 14) == LEVEL && c.Verdict(14, 14) == LEVEL;
	Check(sharing, "8. a fixed corner at another level refuses the cell that shares it");
	Check(bump && c.Count(REFUSED_SLOPE) == 1 && c.Count(FLAT) == 36 - 5, "8. a fixed corner at another level refuses only that cell");
}


void Test_Paved_Cells(void)
{
	TestMap map([](int, int) { return(1); });
	map.Paved[13 * MAP_W + 13] = 1;
	map.Paved[11 * MAP_W + 12] = 1;
	Case c(map, 10, 10, 13, 13, 0);
	Check(c.Verdict(13, 13) == SKIP && c.Verdict(12, 11) == SKIP, "9. paved cells are skipped");
	bool kept = !c.Moved(13, 13) && !c.Moved(14, 13) && !c.Moved(14, 14) && !c.Moved(13, 14) && !c.Moved(12, 11) && !c.Moved(13, 12);
	Check(kept, "9. the corners of paved cells do not move");
	Check(c.Result.Paved <= 14 && c.Sound(), "9. paved cells are not counted or charged");
}


void Test_Long_Slope(void)
{
	TestMap map([](int x, int y) {
		if (x == 11 && y == 12) {
			return(1);
		}
		return(std::clamp(x - 13, 0, 8));
	});
	Case c(map, 10, 10, 15, 13, 0);
	bool bump = c.Verdict(10, 11) == LEVEL && c.Verdict(11, 11) == LEVEL && c.Verdict(10, 12) == LEVEL && c.Verdict(11, 12) == LEVEL;
	bool slope = true;
	for (int y = 10; y <= 13; y++) {
		slope = slope && c.Verdict(13, y) != LEVEL && c.Verdict(14, y) != LEVEL;
	}
	Check(slope, "10. a long even slope: cells that would move ground beyond the span are refused");
	Check(bump && c.Sound(), "10. a long even slope: the other cells are levelled");
}


void Test_Cliff_Back(void)
{
	TestMap map([](int, int) { return(1); });
	Case c(map, 12, 12, 12, 12, 0);
	Check(c.Verdict(12, 12) == LEVEL, "11. without a high neighbour the cell is lowered");
	// The cell two down and right is a cliff tile 4 levels up, its own corners fixed.
	int const far = c.G.Index(14, 14);
	c.G.CellHeight[far] = 4;
	for (int py = 14; py <= 15; py++) {
		for (int px = 14; px <= 15; px++) {
			c.G.State[c.G.Index(px, py)] = FIXED;
		}
	}
	c.Resolve(true);
	Check(c.Verdict(12, 12) == FLAT && !c.Any_Moved(), "11. a cell that would end 4 below a neighbour is not lowered");
	c.Resolve(false);
	Check(c.Verdict(12, 12) == LEVEL, "11. without the cliff rule the same cell is lowered");
}


void Test_Half_Cliff_Back(void)
{
	// Ground at 0 up to row 11, a row of slope cells at 12, ground at 1 from row 13. Cell (12, 11) is a tile that
	// may not be reshaped and stands two levels up. Levelling (12, 13) down to 0 would flatten the slope cell
	// (12, 12) between them at 0, two below it.
	auto make = [](bool half_cliff, int nx, int ny) {
		TestMap map([](int, int y) { return(y <= 12 ? 0 : 1); });
		map.Blocked[ny * MAP_W + nx] = 1;
		Case c(map, 12, 13, 12, 13, 0);
		c.G.CellHeight[c.G.Index(nx, ny)] = 2;
		c.G.HalfCliff[c.G.Index(nx, ny)] = half_cliff ? 1 : 0;
		return(c);
	};
	Case plain = make(false, 12, 11);
	plain.Resolve(true);
	Check(plain.Verdict(12, 13) == LEVEL, "11b. beside a plain two-level step the slope behind it is flattened");
	Case half = make(true, 12, 11);
	half.Resolve(true);
	Check(half.Verdict(12, 13) != LEVEL && !half.Any_Moved(), "11b. a cell that would end flat two below half cliff rock is not written");
	half.Resolve(false);
	Check(half.Verdict(12, 13) == LEVEL, "11b. without the cliff rule the same cell is levelled");
	Case two_down = make(true, 14, 14);
	two_down.Resolve(true);
	Check(two_down.Verdict(12, 13) == LEVEL, "11b. half cliff rock at (+2,+2) of the flattened cell does not stop it");
}


void Test_Steep_Beside(void)
{
	TestMap map([](int, int) { return(1); });
	Case c(map, 10, 10, 13, 13, 0);
	// A steep point beside the plan, held by its cell.
	int const steep = c.G.Index(15, 11);
	c.G.Level[steep] = 3;
	c.G.State[steep] = FIXED;
	c.Resolve();
	bool forced = c.Verdict(13, 10) != LEVEL && c.Verdict(13, 11) != LEVEL && c.Verdict(13, 12) != LEVEL;
	Check(c.Sound(), "12. a steep ramp beside the plan: the result passes the checks");
	Check(forced && c.Count(LEVEL) == 13, "12. a steep ramp beside the plan: only the cells forcing it are refused");
}


void Test_Round_Limit(void)
{
	// A staircase of fixed cliff steps beside a wide plan refuses a column a round.
	TestMap map([](int x, int) { return(x >= 30 ? 2 : 1); });
	for (int y = 0; y < MAP_H; y++) {
		map.Blocked[y * MAP_W + 30] = 1;
	}
	Case c(map, 14, 14, 29, 29, 0);
	Check(c.Result.Rounds <= MAX_ROUNDS + 1, "13. the solve ends within the round limit");
	Check(c.Sound(), "13. no Level cell is left with a failed check");
}


void Test_Solve_Again(void)
{
	bool stable = true;
	bool same = true;
	for (int round = 0; round < 40; round++) {
		TestMap map = Random_Field();
		int const x0 = 4 + Random(MAP_W - 24);
		int const y0 = 4 + Random(MAP_H - 24);
		int const x1 = x0 + Random(16);
		int const y1 = y0 + Random(16);
		int const target = map.Height(x0, y0);
		Case first(map, x0, y0, x1, y1, target);
		Case twin(map, x0, y0, x1, y1, target);
		same = same && Same(first.Result, twin.Result);
		TestMap after = Carried_Out(map, first);
		Case second(after, x0, y0, x1, y1, target);
		stable = stable && !second.Any_Moved() && second.Result.Levelled == 0;
	}
	Check(stable, "14. solving the result again changes nothing");
	Check(same, "14. two solves of one input give identical output");
}


void Test_Ramp_For(void)
{
	bool table = true;
	for (int bits = 0; bits < 16; bits++) {
		int const c[4] = { (bits >> 0) & 1, (bits >> 1) & 1, (bits >> 2) & 1, (bits >> 3) & 1 };
		int const ramp = Ramp_For(c[0] + 5, c[1] + 5, c[2] + 5, c[3] + 5);
		if (ramp < 0 || (ramp >= 13 && ramp <= 16) || ramp > 18) {
			table = false;
			continue;
		}
		int const low = (bits == 15) ? 1 : 0;
		for (int k = 0; k < 4; k++) {
			table = table && RampCorners::Levels[ramp][k] == c[k] - low;
		}
	}
	Check(table, "15. the sixteen corner patterns give the table's ramp numbers");
	Check(Ramp_For(0, 1, 2, 1) == -1 && Ramp_For(0, 0, 2, 0) == -1, "15. a two-level spread gives -1");
	Check(Ramp_For(0, 1, 0, 1) == 17 && Ramp_For(1, 0, 1, 0) == 18 && Ramp_For(0, 1, 1, 0) == 1, "15. double and plain ramps are found");
}


void Test_Price(void)
{
	Check(Pads(1, 16) == 1 && Pads(16, 16) == 1 && Pads(17, 16) == 2 && Pads(22, 16) == 2, "16. 1, 16, 17 and 22 cells cost 1, 1, 2 and 2 pads");
	Check(Price(16, 16, 75, 0, 10, true) == 0, "16. a click's pad costs nothing more");
	Check(Price(22, 16, 75, 9, 10, false) == 150 + 90 && Price(16, 16, 75, 6, 10, true) == 60, "16. levelled cells add 10 each");
	Check(Price(0, 16, 75, 0, 10, false) == 0, "16. nothing paved costs nothing");
}


void Test_Rectangle(void)
{
	int a[4];
	int b[4];
	Rectangle(10, 20, 15, 12, 16, a[0], a[1], a[2], a[3]);
	Rectangle(15, 12, 10, 20, 16, b[0], b[1], b[2], b[3]);
	Check(a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3] && a[0] == 10 && a[3] == 20, "17. the same two cells in either order give the same rectangle");
	int x0, y0, x1, y1;
	Rectangle(10, 10, 50, 10, 16, x0, y0, x1, y1);
	Check(x1 - x0 + 1 == 16 && x0 == 10, "17. a 40-cell drag is cut to 16");
	Rectangle(30, 30, -10, 30, 16, x0, y0, x1, y1);
	Check(x1 - x0 + 1 == 16 && x1 == 30, "17. a drag the other way is cut to 16 from its start");
}


void Test_Map_Edge(void)
{
	TestMap map([](int x, int) { return(x >= 2 ? 1 : 0); });
	Case c(map, 0, 0, 5, 5, 0);
	bool voids = true;
	for (int py = c.G.Y0; py < 0; py++) {
		for (int px = c.G.X0; px < c.G.X0 + c.G.Width; px++) {
			voids = voids && !c.Moved(px, py);
		}
	}
	Check(voids && c.Sound(), "18. a rectangle at the map's edge solves without moving a void point");
	Check(c.Verdict(0, 0) != LEVEL, "18. a cell on the map's edge is not levelled");
}


void Test_Click_Reach(void)
{
	TestMap map([](int x, int) { return(x >= 12 ? 1 : 0); });
	for (int y = 10; y <= 13; y++) {
		map.Far[y * MAP_W + 13] = 1;
		map.Far[y * MAP_W + 10] = 1;
	}
	Case click(map, 10, 10, 13, 13, 0, 2, 4, true, false);
	bool never = true;
	bool flat = true;
	for (int y = 10; y <= 13; y++) {
		never = never && click.Verdict(13, y) != LEVEL;
		flat = flat && click.Verdict(10, y) == FLAT;
	}
	Check(never, "19. a click: a cell out of reach is never levelled");
	Check(flat, "19. a click: a flat cell out of reach is paved as it lies");
	Case drag(map, 10, 10, 13, 13, 0);
	Check(drag.Verdict(10, 10) == REFUSED_REACH, "19. a drag refuses a cell out of reach");
}


// A structure's cells may not be reshaped; NoGround is the stock test that refuses them.
void Put_Structure(TestMap & map, int x0, int y0, int w, int h, bool refused)
{
	for (int y = y0; y < y0 + h; y++) {
		for (int x = x0; x < x0 + w; x++) {
			map.Blocked[y * MAP_W + x] = 1;
			map.NoGround[y * MAP_W + x] = refused ? 1 : 0;
		}
	}
}


void Test_Under_Structures(void)
{
	// A slope rising east one level every 3 cells, with a 4x3 structure on a flat shelf at level 2.
	auto shelf = [](int x, int y) { return((x >= 20 && x <= 24 && y >= 20 && y <= 23) ? 2 : std::clamp((x - 14) / 3, 0, 6)); };
	TestMap before(shelf);
	TestMap after(shelf);
	Put_Structure(before, 20, 20, 4, 3, true);
	Put_Structure(after, 20, 20, 4, 3, false);
	Case old_rule(before, 16, 17, 27, 26, 2);
	Case new_rule(after, 16, 17, 27, 26, 2);
	bool refused = true;
	bool flat = true;
	bool still = true;
	for (int y = 20; y < 23; y++) {
		for (int x = 20; x < 24; x++) {
			refused = refused && old_rule.Verdict(x, y) == REFUSED_GROUND;
			flat = flat && new_rule.Verdict(x, y) == FLAT;
			still = still && !new_rule.Result.Write[new_rule.G.Index(x, y)]
				&& !new_rule.Moved(x, y) && !new_rule.Moved(x + 1, y) && !new_rule.Moved(x + 1, y + 1) && !new_rule.Moved(x, y + 1);
		}
	}
	bool others = true;
	for (int y = 17; y <= 26; y++) {
		for (int x = 16; x <= 27; x++) {
			bool const under = x >= 20 && x < 24 && y >= 20 && y < 23;
			others = others && (under || old_rule.Verdict(x, y) == new_rule.Verdict(x, y));
		}
	}
	Check(refused && flat, "20. structure cells the stock test passes are paved as they lie");
	Check(still && new_rule.Sound(), "20. no corner of a structure cell moves and none is written");
	Check(old_rule.Result.NewLevel == new_rule.Result.NewLevel && old_rule.Result.Changed == new_rule.Result.Changed
		&& old_rule.Result.Write == new_rule.Result.Write && others, "20. the ground written and other verdicts are the same");
	Check(new_rule.Result.Paved == old_rule.Result.Paved + 12 && new_rule.Result.Levelled == old_rule.Result.Levelled,
		"20. the 12 cells add to the paved count, not the levelled count");

	// A structure on cells whose data is a ramp: those cells keep their ramp.
	TestMap slope([](int x, int) { return(std::clamp((x - 14) / 3, 0, 6)); });
	Put_Structure(slope, 22, 20, 3, 2, false);
	Case ramp(slope, 18, 18, 27, 24, 2);
	bool kept = true;
	bool any_ramp = false;
	for (int y = 20; y < 22; y++) {
		for (int x = 22; x < 25; x++) {
			bool const own_flat = slope.Ramp(x, y) == 0;
			kept = kept && ramp.Verdict(x, y) == (own_flat ? FLAT : REFUSED_SLOPE);
			any_ramp = any_ramp || !own_flat;
		}
	}
	Check(any_ramp && kept, "20. a structure cell that is a ramp is refused, a flat one is paved");

	// A click: the footprint's structure cells are paved, the rest levels as before.
	Case click_old(before, 18, 19, 21, 22, 2, 2, 4, true, false);
	Case click_new(after, 18, 19, 21, 22, 2, 2, 4, true, false);
	Check(click_old.Result.NewLevel == click_new.Result.NewLevel && click_old.Result.Levelled == click_new.Result.Levelled
		&& click_new.Result.Paved > click_old.Result.Paved, "20. a click: the same ground written, more cells paved");

	// A stroke lying wholly on the structure.
	Case alone(after, 20, 20, 23, 22, 2);
	Check(alone.Result.Paved == 12 && alone.Result.Levelled == 0 && alone.Result.Outside == 0
		&& Price(alone.Result.Paved, 16, 75, alone.Result.Levelled, 10, false) == 75, "20. a stroke on the structure alone: 12 paved, none levelled, one pad");
}

}


int main(void)
{
	Test_Flat_Ground();
	Test_Even_Rise();
	Test_Random_Fields();
	Test_Corner_Beyond_Reach();
	Test_High_Flat_Cell();
	Test_Cliff_Foot();
	Test_Distant_Cliff();
	Test_Fixed_Corner();
	Test_Paved_Cells();
	Test_Long_Slope();
	Test_Cliff_Back();
	Test_Half_Cliff_Back();
	Test_Steep_Beside();
	Test_Round_Limit();
	Test_Solve_Again();
	Test_Ramp_For();
	Test_Price();
	Test_Rectangle();
	Test_Map_Edge();
	Test_Click_Reach();
	Test_Under_Structures();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
