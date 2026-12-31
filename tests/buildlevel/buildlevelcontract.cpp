/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Building foundation terrain levelling contract (buildlevel.h): eligibility, surcharge, solver invariants and target selection.

#include "buildlevel.h"
#include "rampcorners.h"

#include <cstdint>
#include <cstdio>
#include <functional>
#include <vector>


namespace {

using namespace BuildingLevel;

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


struct TestMap {
	std::vector<int> Point;
	std::vector<int> CellH;
	std::vector<int> CellR;
	std::vector<char> Blocked;		// Unlevelable (building, tree, cliff, pavement, road).
	std::vector<char> NoGround;		// Fails Is_Clear_To_Build(..., ignore_ramp=true).
	std::vector<char> Units;		// Held only by own/allied movable units.
	std::vector<char> HalfCliff;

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
		Units.assign(MAP_W * MAP_H, 0);
		HalfCliff.assign(MAP_W * MAP_H, 0);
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
				int const ramp = PaveLevel::Ramp_For(c[0], c[1], c[2], c[3]);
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

	void Fill(int x0, int y0, int x1, int y1, std::function<bool(int, int)> occupied_fn,
		PaveLevel::Grid & grid, std::vector<CellIn> & cells) const
	{
		grid.Reset(x0, y0, x1, y1);
		for (int py = grid.Y0; py < grid.Y0 + grid.Height; py++) {
			for (int px = grid.X0; px < grid.X0 + grid.Width; px++) {
				int const i = grid.Index(px, py);
				if (!On(px, py)) {
					grid.State[i] = PaveLevel::VOIDPT;
					continue;
				}
				grid.Level[i] = Height(px, py) + RampCorners::First(Ramp(px, py));
				grid.CellHeight[i] = Height(px, py);
				grid.HalfCliff[i] = HalfCliff[py * MAP_W + px] ? 1 : 0;
				bool const fixed = !Levelable(px, py) || !Levelable(px - 1, py) || !Levelable(px, py - 1) || !Levelable(px - 1, py - 1);
				grid.State[i] = fixed ? PaveLevel::FIXED : PaveLevel::FREE;
			}
		}
		cells.clear();
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				CellIn in;
				in.Occupied = occupied_fn(x, y);
				in.OnMap = On(x, y);
				if (in.Occupied && in.OnMap) {
					bool const blocked = NoGround[y * MAP_W + x] != 0;
					bool const units = Units[y * MAP_W + x] != 0;
					in.GroundOk = !blocked;
					in.UnitsBlock = !blocked && units;
					in.Levelable = Levelable(x, y);
					in.OwnFlat = (Ramp(x, y) == 0);
				}
				cells.push_back(in);
			}
		}
	}
};


struct Case {
	PaveLevel::Grid G;
	std::vector<CellIn> Cells;
	Plan Result;
	int X0, Y0, X1, Y1, Primary, Reach, Span;

	Case(TestMap const & map, int x0, int y0, int x1, int y1, int primary,
		int reach = DEFAULT_REACH, int span = DEFAULT_SLOPE_SPAN, bool cliff_back = true,
		std::function<bool(int, int)> occupied_fn = [](int, int) { return(true); })
		: X0(x0), Y0(y0), X1(x1), Y1(y1), Primary(primary), Reach(reach), Span(span)
	{
		map.Fill(x0, y0, x1, y1, occupied_fn, G, Cells);
		Result = Solve_Footprint(G, x0, y0, x1, y1, Cells, primary, reach, span, cliff_back);
	}

	int Verdict(int x, int y) const { return(Result.Verdicts[(y - Y0) * (X1 - X0 + 1) + (x - X0)]); }
	int New(int px, int py) const { return(Result.NewLevel[G.Index(px, py)]); }
	bool Moved(int px, int py) const { return(Result.Changed[G.Index(px, py)] != 0); }

	bool Any_Moved(void) const
	{
		for (unsigned char c : Result.Changed) {
			if (c) {
				return(true);
			}
		}
		return(false);
	}

	int Distance_To_Free_Level(int px, int py) const
	{
		int best = 1 << 20;
		for (int y = Y0; y <= Y1; y++) {
			for (int x = X0; x <= X1; x++) {
				if (Verdict(x, y) != LEVEL) {
					continue;
				}
				for (int cy = y; cy <= y + 1; cy++) {
					for (int cx = x; cx <= x + 1; cx++) {
						if (G.State[G.Index(cx, cy)] == PaveLevel::FREE) {
							best = std::min(best, PaveLevel::Chebyshev(px, py, cx, cy));
						}
					}
				}
			}
		}
		return(best);
	}

	bool Sound(void) const
	{
		for (int py = G.Y0; py < G.Y0 + G.Height; py++) {
			for (int px = G.X0; px < G.X0 + G.Width; px++) {
				int const i = G.Index(px, py);
				if (!Moved(px, py)) {
					continue;
				}
				if (G.State[i] != PaveLevel::FREE) {
					return(false);
				}
				if (Distance_To_Free_Level(px, py) > Span) {
					return(false);
				}
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						if ((dx == 0 && dy == 0) || !G.Inside(px + dx, py + dy)) {
							continue;
						}
						int const j = G.Index(px + dx, py + dy);
						if (G.State[j] != PaveLevel::VOIDPT && std::abs(Result.NewLevel[i] - Result.NewLevel[j]) > 1) {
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
				if (PaveLevel::Ramp_For(New(cx, cy), New(cx + 1, cy), New(cx + 1, cy + 1), New(cx, cy + 1)) < 0) {
					return(false);
				}
			}
		}
		if (Result.Legal && Result.NeedsLevel) {
			for (int y = Y0; y <= Y1; y++) {
				for (int x = X0; x <= X1; x++) {
					size_t const at = (size_t)(y - Y0) * (X1 - X0 + 1) + (x - X0);
					if (!Cells[at].Occupied) {
						continue;
					}
					int const v = Result.Verdicts[at];
					if (v != FLAT && v != LEVEL) {
						return(false);
					}
					if (v == LEVEL) {
						if (New(x, y) != Result.Target || New(x + 1, y) != Result.Target
							|| New(x + 1, y + 1) != Result.Target || New(x, y + 1) != Result.Target) {
							return(false);
						}
					} else if (Result.Write[G.Index(x, y)]) {
						if (New(x, y) != Result.Target || New(x + 1, y) != Result.Target
							|| New(x + 1, y + 1) != Result.Target || New(x, y + 1) != Result.Target) {
							return(false);
						}
					}
				}
			}
		}
		return(true);
	}
};


bool Same(Plan const & a, Plan const & b)
{
	return(a.Verdicts == b.Verdicts && a.NewLevel == b.NewLevel && a.Changed == b.Changed && a.Write == b.Write
		&& a.Target == b.Target && a.Occupied == b.Occupied && a.Levelled == b.Levelled && a.Blocked == b.Blocked
		&& a.Outside == b.Outside && a.Rounds == b.Rounds && a.NeedsLevel == b.NeedsLevel && a.Legal == b.Legal
		&& a.HasUnits == b.HasUnits);
}


TestMap Carried_Out(TestMap map, Case const & c)
{
	for (int cy = c.G.Y0; cy + 1 < c.G.Y0 + c.G.Height; cy++) {
		for (int cx = c.G.X0; cx + 1 < c.G.X0 + c.G.Width; cx++) {
			if (!map.On(cx, cy) || !c.Result.Write[c.G.Index(cx, cy)]) {
				continue;
			}
			int const k[4] = { c.New(cx, cy), c.New(cx + 1, cy), c.New(cx + 1, cy + 1), c.New(cx, cy + 1) };
			int const low = std::min(std::min(k[0], k[1]), std::min(k[2], k[3]));
			map.Set_Cell(cx, cy, low, PaveLevel::Ramp_For(k[0], k[1], k[2], k[3]));
		}
	}
	return(map);
}


uint32_t Seed = 0x13579BDFu;

int Random(int range)
{
	Seed = Seed * 1664525u + 1013904223u;
	return((int)((Seed >> 8) % (uint32_t)range));
}


TestMap Random_Field(void)
{
	int const cones = 2 + Random(5);
	int cx[8], cy[8], ch[8];
	for (int i = 0; i < cones; i++) {
		cx[i] = Random(MAP_W);
		cy[i] = Random(MAP_H);
		ch[i] = Random(4);
	}
	TestMap map([&](int x, int y) {
		int level = 7;
		for (int i = 0; i < cones; i++) {
			level = std::min(level, ch[i] + PaveLevel::Chebyshev(x, y, cx[i], cy[i]));
		}
		return(level);
	});
	for (int i = 0; i < MAP_W * MAP_H; i++) {
		map.Blocked[i] = Random(100) < 6 ? 1 : 0;
		map.NoGround[i] = Random(100) < 3 ? 1 : 0;
	}
	return(map);
}


void Test_Eligibility_And_Surcharge(void)
{
	Check(Type_Eligible(false, false, false, false, false, false, true, false), "1. ordinary land building is eligible");
	Check(!Type_Eligible(true, false, false, false, false, false, true, false), "1. ToTile pavement is excluded");
	Check(!Type_Eligible(false, true, false, false, false, false, true, false), "1. wall plan type is excluded");
	Check(!Type_Eligible(false, false, true, false, false, false, true, false), "1. IsWall type is excluded");
	Check(!Type_Eligible(false, false, false, true, false, false, true, false), "1. upgrade plug is excluded");
	Check(!Type_Eligible(false, false, false, false, true, false, true, false), "1. gate is excluded");
	Check(!Type_Eligible(false, false, false, false, false, true, true, false), "1. laser fence is excluded");
	Check(!Type_Eligible(false, false, false, false, false, false, false, false), "1. naval/non-SPEED_NONE structure is excluded");
	Check(!Type_Eligible(false, false, false, false, false, false, true, true), "1. PlaceAnywhere type is excluded");

	Check(Surcharge(2000, 25, 0) == 0, "2. zero levelled cells charges zero");
	Check(Surcharge(2000, 0, 4) == 0, "2. zero percent charges zero");
	Check(Surcharge(0, 25, 4) == 0, "2. zero cost building charges zero");
	Check(Surcharge(300, 25, 2) == 75 && Surcharge(150, 25, 1) == 38 && Surcharge(2000, 25, 9) == 500,
		"2. 25% surcharge rounds to nearest credit");
	Check(Surcharge(1, 25, 1) == 1, "2. positive cost and percent charges at least 1 credit");
	Check(Sanitize_Cost_Percent(-5) == 0 && Sanitize_Cost_Percent(900) == MAX_COST_PERCENT, "2. cost percent clamps to 0..500");
	Check(Sanitize_Reach(-1) == 0 && Sanitize_Reach(99) == MAX_REACH, "2. reach clamps to 0..12");
	Check(Sanitize_Slope_Span(-1) == 0 && Sanitize_Slope_Span(99) == MAX_SLOPE_SPAN, "2. slope span clamps to 0..11");
}


void Test_Flat_Fast_Path(void)
{
	TestMap map([](int, int) { return(2); });
	Case c(map, 10, 10, 12, 12, 2);
	Check(!c.Result.NeedsLevel && c.Result.Legal && c.Result.Levelled == 0 && !c.Any_Moved(),
		"3. flat ground needs no levelling and moves no points");
	Check(Surcharge(1000, 25, c.Result.Levelled) == 0, "3. flat ground pays zero surcharge");
}


void Test_Simple_Slope(void)
{
	TestMap map([](int x, int) { return(x <= 10 ? 1 : 2); });
	Case c(map, 10, 10, 12, 12, 1);
	Check(c.Result.NeedsLevel && c.Result.Legal && c.Result.Target == 1 && c.Result.Levelled == 9,
		"4. 3x3 building on one-level rise levels all 9 cells to target 1");
	Check(c.Sound(), "4. 3x3 building on one-level rise satisfies all geometric invariants");
	TestMap after = Carried_Out(map, c);
	Case again(after, 10, 10, 12, 12, 1);
	Check(!again.Result.NeedsLevel && again.Result.Legal && again.Result.Levelled == 0 && !again.Any_Moved(),
		"4. re-solving carried-out ground needs no further levelling");
}


void Test_Flush_Against_Existing_Base_Or_Pavement(void)
{
	// Flat base/pavement at x <= 10 (height 2), slope rising east to 3 at x >= 12.
	TestMap map([](int x, int) { return(x <= 11 ? 2 : 3); });
	for (int y = 9; y <= 13; y++) {
		map.Blocked[y * MAP_W + 10] = 1;	// Existing structure or pavement along x == 10.
	}
	Case c(map, 11, 10, 12, 11, 2);
	Check(c.Result.NeedsLevel && c.Result.Legal && c.Result.Target == 2 && c.Result.Levelled == 4,
		"5. building placed flush against existing flat base levels adjacent slope to height 2");
	bool base_untouched = true;
	for (int y = 9; y <= 13; y++) {
		base_untouched = base_untouched && !c.Moved(10, y) && !c.Moved(11, y) && !c.Result.Write[c.G.Index(10, y)];
	}
	Check(base_untouched && c.Sound(), "5. existing base/pavement corners and cells never move");
}


void Test_All_Or_Nothing_Refusal(void)
{
	TestMap map([](int x, int) { return(x <= 10 ? 1 : 2); });
	map.NoGround[11 * MAP_W + 11] = 1;	// Tree inside the 3x3 footprint.
	Case blocked(map, 10, 10, 12, 12, 1);
	Check(blocked.Result.NeedsLevel && !blocked.Result.Legal && blocked.Result.Blocked == 1,
		"6. one blocked cell refuses the whole building placement");

	// A 3-level slope (0..3) exceeds reach=2 from target 0, so the solver picks target 1 (within 2 of both 0 and 3).
	TestMap gentle_three([](int x, int) { return(std::clamp(x - 10, 0, 3)); });
	Case mid_target(gentle_three, 10, 10, 13, 12, 0);
	Check(mid_target.Result.NeedsLevel && mid_target.Result.Legal && mid_target.Result.Target == 1 && mid_target.Sound(),
		"6. 3-level slope falls back from target 0 to target 1 within reach 2");

	// Pinned at 0 on the west and rising 3 levels to the east: no target height is within reach 2 of all corners.
	TestMap steep([](int x, int) { return(std::clamp(x - 10, 0, 3)); });
	steep.Blocked[10 * MAP_W + 10] = 1;
	steep.Blocked[11 * MAP_W + 10] = 1;
	steep.Blocked[12 * MAP_W + 10] = 1;
	Case too_steep(steep, 10, 10, 13, 12, 0);
	Check(too_steep.Result.NeedsLevel && !too_steep.Result.Legal && too_steep.Result.Blocked > 0,
		"6. corner beyond reach from pinned height refuses the whole building placement");

	// Unpinned 5-level slope (0..5): exceeds 2*reach, so no target height can reach both ends.
	TestMap very_steep([](int x, int) { return(std::clamp(x - 10, 0, 5)); });
	Case too_tall(very_steep, 10, 10, 15, 11, 0);
	Check(too_tall.Result.NeedsLevel && !too_tall.Result.Legal && too_tall.Result.Blocked > 0,
		"6. 5-level slope exceeds 2*reach and refuses the whole building placement");
}


void Test_Fallback_Target_And_Pinned_Split(void)
{
	// Cell (12, 10) is flat pavement pinned at height 2; (10, 10) and (11, 10) slope down to height 1.
	TestMap map([](int x, int) { return(x >= 12 ? 2 : 1); });
	map.Blocked[10 * MAP_W + 12] = 1;
	Case c(map, 10, 10, 12, 10, 1);	// Primary target is 1 (pointer), which fails because (12,10) is pinned at 2.
	Check(c.Result.NeedsLevel && c.Result.Legal && c.Result.Target == 2 && c.Result.Levelled == 2 && c.Sound(),
		"7. primary target blocked by pinned pavement falls back cleanly to height 2");

	// Pin both ends at different heights (1 and 2): no single flat plane is possible.
	map.Blocked[10 * MAP_W + 10] = 1;
	Case split(map, 10, 10, 12, 10, 1);
	Check(split.Result.NeedsLevel && !split.Result.Legal,
		"7. pinned cells at two different heights cannot be levelled into one plane");
}


void Test_Refinery_Hole_Footprint(void)
{
	auto refinery_occ = [](int x, int y) { return(!(x == 12 && y == 11)); };	// BSIZE_33_REF hole at (2, 1).
	TestMap map([](int x, int) { return(x <= 10 ? 1 : 2); });
	Case c(map, 10, 10, 12, 12, 1, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, true, refinery_occ);
	Check(c.Result.Legal && c.Result.Occupied == 8 && c.Verdict(12, 11) == OUTSIDE && c.Result.Levelled == 8 && c.Sound(),
		"8. refinery 8-cell footprint levels cleanly and ignores dock hole in Occupied count");
	Check(c.New(12, 11) == 1 && c.New(13, 11) == 1 && c.New(13, 12) == 1 && c.New(12, 12) == 1,
		"8. morphable refinery dock hole flattens smoothly with surrounding footprint");
}


void Test_Cliff_Back_And_Half_Cliff(void)
{
	// Lowering cell (12, 12) beside a cliff 4 levels up at (14, 14) must be refused when cliff_back is on.
	TestMap map([](int x, int) { return(x <= 11 ? 0 : 1); });
	Case c(map, 11, 12, 12, 12, 0, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, true);
	Check(c.Result.Legal && c.Result.Levelled == 2, "9. without cliff behind it, 2x1 footprint lowers to 0");

	map.Set_Cell(14, 14, 4, 0);
	map.Blocked[14 * MAP_W + 14] = 1;
	Case cliff(map, 11, 12, 12, 12, 0, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, true);
	// Primary 0 fails cliff-back on (12,12), so solver falls back to height 1 (raising (11,12) to 1 avoids 4-level cliff drop).
	Check(cliff.Result.Legal && cliff.Result.Target == 1 && cliff.Sound(),
		"9. cliff-back blocks lowering to 0 and safely chooses height 1 instead");

	// Ground at 0 up to y=12, ramp row at y=12, flat at 1 from y=13; half-cliff rock at (12,11) height 2.
	// Top corners of (12,12) are pinned at 0 by (12,11), so only target 0 can level the 1x2 footprint (12,12)..(12,13),
	// which flattens (12,12) two levels below the half-cliff rock at (12,11).
	auto make_half = [](bool half_cliff) {
		TestMap hc([](int, int y) { return(y <= 12 ? 0 : 1); });
		hc.Blocked[11 * MAP_W + 12] = 1;
		hc.Set_Cell(12, 11, 2, 0);
		hc.HalfCliff[11 * MAP_W + 12] = half_cliff ? 1 : 0;
		return(hc);
	};
	Case plain_step(make_half(false), 12, 12, 12, 13, 0, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, true);
	Check(plain_step.Result.Legal && plain_step.Result.Target == 0 && plain_step.Sound(),
		"9. beside a plain 2-level step the ramp levels cleanly to 0");
	Case half(make_half(true), 12, 12, 12, 13, 0, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, true);
	Check(!half.Result.Legal, "9. half-cliff rock prevents flattening cell two levels below it");
	Case half_off(make_half(true), 12, 12, 12, 13, 0, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, false);
	Check(half_off.Result.Legal && half_off.Result.Target == 0,
		"9. without cliff_back the same half-cliff cell levels to 0");
}


void Test_Units_And_Slope_Span(void)
{
	TestMap map([](int x, int) { return(x <= 10 ? 1 : 2); });
	map.Units[11 * MAP_W + 11] = 1;
	Case with_unit(map, 10, 10, 11, 11, 1);
	Check(with_unit.Result.Legal && with_unit.Result.NeedsLevel && with_unit.Result.HasUnits && with_unit.Sound(),
		"10. friendly movable unit on sloped footprint marks HasUnits while staying legally levelable");

	// Long rising slope beyond span 4: cannot push slope back past span 4 from target 0.
	TestMap long_slope([](int x, int) { return(std::clamp(x - 10, 0, 8)); });
	long_slope.Blocked[10 * MAP_W + 10] = 1;	// Pin left side at 0 so only target 0 could fit both.
	Case span_hit(long_slope, 10, 10, 12, 10, 0, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, true);
	Check(!span_hit.Result.Legal, "10. slope rippling past BuildingLevelSlopeSpan refuses placement");
}


void Test_Random_Fields(void)
{
	bool sound = true;
	bool deterministic = true;
	bool idempotent = true;
	int legal_levelled = 0;
	for (int round = 0; round < 200; round++) {
		TestMap map = Random_Field();
		int const w = 1 + Random(4);
		int const h = 1 + Random(4);
		int const x0 = 3 + Random(MAP_W - 10);
		int const y0 = 3 + Random(MAP_H - 10);
		int const x1 = x0 + w - 1;
		int const y1 = y0 + h - 1;
		int const primary = map.Height(x0 + (w - 1) / 2, y0 + (h - 1) / 2);
		bool const cliff = Random(2) == 0;
		Case c(map, x0, y0, x1, y1, primary, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, cliff);
		Case twin(map, x0, y0, x1, y1, primary, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, cliff);
		sound = sound && c.Sound();
		deterministic = deterministic && Same(c.Result, twin.Result);
		if (c.Result.Legal && c.Result.NeedsLevel && c.Result.Levelled > 0) {
			legal_levelled++;
			TestMap after = Carried_Out(map, c);
			Case again(after, x0, y0, x1, y1, c.Result.Target, DEFAULT_REACH, DEFAULT_SLOPE_SPAN, cliff);
			idempotent = idempotent && !again.Result.NeedsLevel && again.Result.Legal && again.Result.Levelled == 0 && !again.Any_Moved();
		}
	}
	Check(sound, "11. 200 random fields: every plan passes every geometric invariant");
	Check(deterministic, "11. 200 random fields: repeated solves produce identical output");
	Check(idempotent, "11. 200 random fields: re-solving carried-out terrain needs no further levelling");
	Check(legal_levelled > 0, "11. 200 random fields: exercised legal levelling cases");
}

}


int main(void)
{
	Test_Eligibility_And_Surcharge();
	Test_Flat_Fast_Path();
	Test_Simple_Slope();
	Test_Flush_Against_Existing_Base_Or_Pavement();
	Test_All_Or_Nothing_Refusal();
	Test_Fallback_Target_And_Pinned_Split();
	Test_Refinery_Hole_Footprint();
	Test_Cliff_Back_And_Half_Cliff();
	Test_Units_And_Slope_Span();
	Test_Random_Fields();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
