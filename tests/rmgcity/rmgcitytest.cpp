/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "rmgcity.h"

#include <cstdio>
#include <random>
#include <string>
#include <vector>

static int _Failures = 0;

static void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		++_Failures;
	}
}

static void Add_Four_Fronts(RMGCity::Catalog & cat, char const * kind, int w, int h, char const * wards, int weight, int most, int garr)
{
	static char const LETTERS[4] = { 'S', 'E', 'N', 'W' };
	for (int d = 0; d < 4; ++d) {
		int const fw = (d == 1 || d == 3) ? h : w;
		int const fh = (d == 1 || d == 3) ? w : h;
		char line[160];
		std::snprintf(line, sizeof(line), "%s%c,%s,%c,%d,%d,%s,%d,%d,%d",
			kind, LETTERS[d], kind, LETTERS[d], fw, fh, wards, weight, most, garr);
		RMGCity::Entry e;
		bool const ok = RMGCity::Read_Entry(line, e);
		Check(ok, line);
		if (ok) cat.push_back(std::move(e));
	}
}

static RMGCity::Catalog Build_Sample_Catalog()
{
	RMGCity::Catalog cat;
	Add_Four_Fronts(cat, "TKCRP1", 3, 3, "core", 24, 10, 12);
	Add_Four_Fronts(cat, "TKCRP2", 3, 3, "core", 22, 10, 12);
	Add_Four_Fronts(cat, "TKZAK1", 2, 2, "core+corner", 26, 14, 8);
	Add_Four_Fronts(cat, "TKZAK2", 2, 2, "core", 24, 14, 8);
	Add_Four_Fronts(cat, "TKZAK3", 2, 1, "core", 20, 16, 6);
	Add_Four_Fronts(cat, "TKDPT1", 4, 3, "core+corner", 18, 6, 15);
	Add_Four_Fronts(cat, "TKAKI1", 3, 2, "core", 22, 10, 10);
	Add_Four_Fronts(cat, "TKMNS1", 3, 2, "mid", 26, 16, 10);
	Add_Four_Fronts(cat, "TKMNS2", 3, 2, "mid", 24, 16, 10);
	Add_Four_Fronts(cat, "TKAPR1", 2, 2, "mid", 26, 18, 8);
	Add_Four_Fronts(cat, "TKKNB1", 2, 2, "mid+corner", 24, 16, 6);
	Add_Four_Fronts(cat, "TKIZK1", 2, 1, "mid", 26, 20, 6);
	Add_Four_Fronts(cat, "TKSHP1", 2, 2, "mid", 22, 16, 8);
	Add_Four_Fronts(cat, "TKHOS1", 2, 1, "mid+park", 24, 20, 5);
	Add_Four_Fronts(cat, "TKGDIC", 3, 2, "civic+corner", 18, 8, 8);
	Add_Four_Fronts(cat, "TKKOBN", 1, 1, "civic+micro", 22, 16, 4);
	Add_Four_Fronts(cat, "TKFIRE", 3, 2, "civic", 16, 6, 8);
	Add_Four_Fronts(cat, "TKSHRN", 3, 2, "park", 18, 6, 8);
	Add_Four_Fronts(cat, "TKSLUC", 3, 2, "river", 20, 8, 6);
	Add_Four_Fronts(cat, "TKMIC1", 1, 1, "micro", 28, 32, 0);
	Add_Four_Fronts(cat, "TKMIC2", 1, 1, "micro", 26, 32, 0);
	Add_Four_Fronts(cat, "TKPEN1", 1, 1, "core+micro", 26, 24, 4);
	Add_Four_Fronts(cat, "TKPEN2", 1, 1, "core+micro", 24, 24, 4);
	return(cat);
}

static RMGCity::Catalog Build_Quarantine_Catalog()
{
	RMGCity::Catalog cat = Build_Sample_Catalog();
	Add_Four_Fronts(cat, "TKQMSN", 3, 2, "quarantine", 28, 12, 10);
	Add_Four_Fronts(cat, "TKQKNB", 2, 2, "quarantine+corner", 26, 12, 6);
	Add_Four_Fronts(cat, "TKQSHP", 2, 1, "quarantine", 24, 14, 4);
	Add_Four_Fronts(cat, "TKQPEN", 1, 1, "quarantine+micro", 22, 16, 4);
	Add_Four_Fronts(cat, "TKQBRC", 3, 2, "breach", 26, 8, 8);
	Add_Four_Fronts(cat, "TKQBR2", 2, 2, "breach", 24, 10, 6);
	Add_Four_Fronts(cat, "TKQDCN", 3, 2, "quarantine+civic", 22, 8, 6);
	Add_Four_Fronts(cat, "TKQMON", 2, 1, "quarantine+civic", 24, 10, 4);
	return(cat);
}

static RMGCity::PlanInput Build_Map(RMGSymmetry::Mode mode)
{
	RMGCity::PlanInput in;
	in.Width = 100;
	in.Height = 100;
	in.LocalX = 4;
	in.LocalY = 4;
	in.LocalW = 92;
	in.LocalH = 92;
	in.Symmetry = mode;
	in.CenterSum = 2 * in.LocalX + in.LocalW - 1;
	in.StartParkRadius = 8;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 24;
	in.AlikeRoom = 5;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);

	// Diagonal river/canal corner band + hill rim strip.
	for (int y = 4; y < 96; ++y) {
		for (int x = 4; x < 96; ++x) {
			if (x <= 7 || x >= 92 || y <= 7 || y >= 92) {
				in.HillMask[size_t(y) * in.Width + size_t(x)] = 1;
			}
		}
	}
	in.Starts.push_back(RMGSymmetry::Point{ 18, 18 });
	in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 18, in.CenterSum - 18 });
	if (mode == RMGSymmetry::Mode::FourWay) {
		in.Starts.push_back(RMGSymmetry::Point{ 18, in.CenterSum - 18 });
		in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 18, 18 });
	}
	return(in);
}

static int Turned_Road_Piece(int piece, RMGSymmetry::Mode mode, int copy)
{
	if (copy <= 0 || mode == RMGSymmetry::Mode::None || piece < 0 || piece >= 15) return(piece);
	unsigned open = 0;
	for (unsigned m = 1; m <= 15; ++m) {
		if (RMGCity::RoadDetail::Piece_For(m) == piece) { open = m; break; }
	}
	auto turn_side = [&](int s) -> int {
		// 0=N, 1=E, 2=S, 3=W
		static int const C[4][4] = {
			{ 0, 1, 2, 3 },
			{ 2, 3, 0, 1 },
			{ 3, 2, 1, 0 },
			{ 1, 0, 3, 2 }
		};
		int const ci = (mode == RMGSymmetry::Mode::Rot180) ? (copy & 1) : (copy & 3);
		return(C[ci][s & 3]);
	};
	unsigned turned = 0;
	for (int s = 0; s < 4; ++s) {
		if ((open & (1u << s)) != 0) turned |= (1u << turn_side(s));
	}
	return(RMGCity::RoadDetail::Piece_For(turned));
}

static void Verify_Road_Tiles(RMGCity::PlanInput const & in, RMGCity::PlanOutput const & p, char const * label)
{
	size_t const N = size_t(in.Width) * size_t(in.Height);
	Check(p.RoadTiles.size() == N, (std::string(label) + ": RoadTiles sized to grid").c_str());
	Check(p.Stats.WideRoadCells > 0 && p.Stats.NarrowRoadCells > 0,
		(std::string(label) + ": both NRD2 wide boulevards and NRD1 local streets composed").c_str());
	Check(p.Stats.RoadJunctionPieces > 0,
		(std::string(label) + ": intersection pieces composed for traffic signals & stop signs").c_str());
	Check(p.Stats.WideRoadCells + p.Stats.NarrowRoadCells == p.Stats.AvenueCells,
		(std::string(label) + ": every AvenueMask cell has a valid NRD2 or NRD1 tile").c_str());

	bool subtiles_intact = true;
	int covered_wide = 0;
	for (int y = 0; y < in.Height && subtiles_intact; ++y) {
		for (int x = 0; x < in.Width && subtiles_intact; ++x) {
			size_t const k = size_t(y) * size_t(in.Width) + size_t(x);
			RMGCity::RoadTileStamp const rt = p.RoadTiles[k];
			if ((rt.Kind != 0) != (p.AvenueMask[k] != 0)) {
				subtiles_intact = false;
				break;
			}
			if (rt.Kind == 1) {
				if (rt.Piece > 14 || rt.SubTile != 0) subtiles_intact = false;
			} else if (rt.Kind == 2 && rt.SubTile == 0) {
				int const pw = (rt.Piece == 0) ? 1 : 2;
				int const ph = (rt.Piece == 1) ? 1 : 2;
				for (int dy = 0; dy < ph; ++dy) {
					for (int dx = 0; dx < pw; ++dx) {
						if (x + dx >= in.Width || y + dy >= in.Height) { subtiles_intact = false; break; }
						RMGCity::RoadTileStamp const sub = p.RoadTiles[size_t(y + dy) * size_t(in.Width) + size_t(x + dx)];
						if (sub.Kind != 2 || sub.Piece != rt.Piece || sub.SubTile != uint8_t(dy * pw + dx)) {
							subtiles_intact = false;
							break;
						}
						++covered_wide;
					}
				}
			}
		}
	}
	Check(subtiles_intact && covered_wide == p.Stats.WideRoadCells,
		(std::string(label) + ": 100% of multi-cell NRD2 subtiles intact with zero torn pieces").c_str());

	int const copies = RMGSymmetry::Copy_Count(in.Symmetry);
	if (copies > 1) {
		bool road_sym_ok = true;
		for (int y = 0; y < in.Height && road_sym_ok; ++y) {
			for (int x = 0; x < in.Width && road_sym_ok; ++x) {
				RMGCity::RoadTileStamp const rt = p.RoadTiles[size_t(y) * size_t(in.Width) + size_t(x)];
				if (rt.Kind == 0 || rt.SubTile != 0) continue;
				int const pw = (rt.Kind == 1) ? 1 : ((rt.Piece == 0) ? 1 : 2);
				int const ph = (rt.Kind == 1) ? 1 : ((rt.Piece == 1) ? 1 : 2);
				for (int c = 1; c < copies; ++c) {
					int rw = 0, rh = 0;
					RMGSymmetry::Point const tp = RMGCity::Transform_Rect_Anchor(x, y, pw, ph, in.CenterSum, in.Symmetry, c, rw, rh);
					int const exp_piece = Turned_Road_Piece(rt.Piece, in.Symmetry, c);
					RMGCity::RoadTileStamp const tc = p.RoadTiles[size_t(tp.Y) * size_t(in.Width) + size_t(tp.X)];
					if (tc.Kind != rt.Kind || int(tc.Piece) != exp_piece || tc.SubTile != 0) {
						road_sym_ok = false;
						break;
					}
				}
			}
		}
		Check(road_sym_ok, (std::string(label) + ": NRD2/NRD1 road pieces mirror and rotate symmetrically").c_str());
	}
}

static void Verify_Plan(RMGSymmetry::Mode mode, char const * label)
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput const in = Build_Map(mode);
	std::mt19937 rng1(1337), rng2(1337);
	auto roll1 = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng1)); };
	auto roll2 = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng2)); };

	RMGCity::PlanResult const r1 = RMGCity::Plan_City_With_Palette(in, cat, roll1);
	RMGCity::PlanResult const r2 = RMGCity::Plan_City_With_Palette(in, cat, roll2);
	RMGCity::PlanOutput const & p = r1.Plan;

	char buf[160];
	std::snprintf(buf, sizeof(buf), "%s: deterministic placement count (%d vs %d)", label, p.Stats.TotalPlacements, r2.Plan.Stats.TotalPlacements);
	Check(p.Stats.TotalPlacements == r2.Plan.Stats.TotalPlacements, buf);
	bool exact_det = (p.Placements.size() == r2.Plan.Placements.size());
	for (size_t i = 0; i < p.Placements.size() && exact_det; ++i) {
		RMGCity::Placement const & a = p.Placements[i];
		RMGCity::Placement const & b = r2.Plan.Placements[i];
		if (a.EntryIndex != b.EntryIndex || a.X != b.X || a.Y != b.Y || a.W != b.W || a.H != b.H || a.Ward != b.Ward || a.Group != b.Group) {
			exact_det = false;
		}
	}
	Check(exact_det, (std::string(label) + ": 100% deterministic placement coordinates, kinds, and groups").c_str());
	Check(p.Stats.TotalPlacements >= 400, (std::string(label) + ": dense urban placement >= 400").c_str());
	Check(p.Stats.MinStartParkCells >= RMGCity::MIN_START_PARK_CELLS, (std::string(label) + ": guaranteed buildable park >= 110 per start").c_str());
	Check(p.Stats.StartsConnected, (std::string(label) + ": all start parks BFS connected").c_str());

	// Verify zero overlap between buildings, avenues, hills, water, and parks, plus high urban block density.
	std::vector<int> occ(size_t(in.Width) * size_t(in.Height), -1);
	bool any_bad_overlap = false;
	bool any_alike_fail = false;
	int bldg_cells = 0;
	for (size_t i = 0; i < p.Placements.size(); ++i) {
		RMGCity::Placement const & pl = p.Placements[i];
		RMGCity::Entry const & e = r1.Palette[size_t(pl.EntryIndex)];
		bldg_cells += pl.W * pl.H;
		for (int dy = 0; dy < pl.H; ++dy) {
			for (int dx = 0; dx < pl.W; ++dx) {
				size_t const k = size_t(pl.Y + dy) * in.Width + size_t(pl.X + dx);
				if (occ[k] >= 0 || p.AvenueMask[k] || p.ParkMask[k] || in.HillMask[k] || in.WaterMask[k]) {
					any_bad_overlap = true;
				}
				occ[k] = int(i);
			}
		}
		for (size_t j = i + 1; j < p.Placements.size(); ++j) {
			RMGCity::Placement const & q = p.Placements[j];
			if (r1.Palette[size_t(q.EntryIndex)].Kind != e.Kind) continue;
			int const ox = std::max(0, std::max(q.X - (pl.X + pl.W), pl.X - (q.X + q.W)));
			int const oy = std::max(0, std::max(q.Y - (pl.Y + pl.H), pl.Y - (q.Y + q.H)));
			if (std::max(ox, oy) < in.AlikeRoom) {
				any_alike_fail = true;
			}
		}
	}
	int block_pave_cells = 0;
	int open_cells = 0;
	for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
		for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
			size_t const k = size_t(y) * size_t(in.Width) + size_t(x);
			if (p.PaveMask[k] && !p.AvenueMask[k]) ++block_pave_cells;
			if (!in.HillMask[k] && !in.WaterMask[k] && occ[k] < 0) ++open_cells;
		}
	}
	int const block_fill_pct = (block_pave_cells > 0) ? ((bldg_cells * 100) / block_pave_cells) : 0;
	int const min_fill_pct = (mode == RMGSymmetry::Mode::FourWay) ? 45 : 55;
	std::snprintf(buf, sizeof(buf), "%s: urban block fill %d%% >= %d%% (%d/%d cells)", label, block_fill_pct, min_fill_pct, bldg_cells, block_pave_cells);
	Check(block_fill_pct >= min_fill_pct, buf);

	// Verify zero trapped courtyard pockets: global BFS from Start 0 must reach >= 99% of all open non-building cells.
	std::vector<uint8_t> reach(size_t(in.Width) * size_t(in.Height), 0);
	std::queue<RMGSymmetry::Point> rq;
	RMGSymmetry::Point const s0 = in.Starts[0];
	reach[size_t(s0.Y) * size_t(in.Width) + size_t(s0.X)] = 1;
	rq.push(s0);
	int reached_open = 0;
	while (!rq.empty()) {
		RMGSymmetry::Point const cur = rq.front(); rq.pop();
		++reached_open;
		static int const DX[4] = { 1, -1, 0, 0 };
		static int const DY[4] = { 0, 0, 1, -1 };
		for (int d = 0; d < 4; ++d) {
			int const nx = cur.X + DX[d], ny = cur.Y + DY[d];
			if (nx < in.LocalX || ny < in.LocalY || nx >= in.LocalX + in.LocalW || ny >= in.LocalY + in.LocalH) continue;
			size_t const nk = size_t(ny) * size_t(in.Width) + size_t(nx);
			if (reach[nk] || in.HillMask[nk] || in.WaterMask[nk] || occ[nk] >= 0) continue;
			reach[nk] = 1;
			rq.push(RMGSymmetry::Point{ nx, ny });
		}
	}
	int const trapped = open_cells - reached_open;
	std::snprintf(buf, sizeof(buf), "%s: zero trapped open courtyard pockets (%d trapped of %d)", label, trapped, open_cells);
	Check(trapped * 100 <= open_cells, buf);

	// Verify diagonal 1x1 traffic-signal corners outside Major x Major 2x2 NRD2 junctions stay free of buildings.
	bool signal_corners_clear = true;
	for (int y = in.LocalY; y + 1 < in.LocalY + in.LocalH && signal_corners_clear; ++y) {
		for (int x = in.LocalX; x + 1 < in.LocalX + in.LocalW && signal_corners_clear; ++x) {
			RMGCity::RoadTileStamp const & rt = p.RoadTiles[size_t(y) * size_t(in.Width) + size_t(x)];
			if (rt.Kind != 2 || rt.SubTile != 0 || rt.Piece < 6 || rt.Piece > 10) continue;
			RMGSymmetry::Point const cs[4] = { { x - 1, y - 1 }, { x + 2, y - 1 }, { x - 1, y + 2 }, { x + 2, y + 2 } };
			for (RMGSymmetry::Point const & sc : cs) {
				if (sc.X >= in.LocalX && sc.Y >= in.LocalY && sc.X < in.LocalX + in.LocalW && sc.Y < in.LocalY + in.LocalH) {
					if (occ[size_t(sc.Y) * size_t(in.Width) + size_t(sc.X)] >= 0) {
						signal_corners_clear = false;
						break;
					}
				}
			}
		}
	}
	Check(signal_corners_clear, (std::string(label) + ": 2x2 boulevard junction traffic-signal corners stay building-free").c_str());
	Check(!any_bad_overlap, (std::string(label) + ": zero overlap with buildings/avenues/parks/hills/water").c_str());
	Check(!any_alike_fail, (std::string(label) + ": ALIKE_ROOM >= 5 enforced").c_str());

	// Verify exact mirrored counts & rotated facings per symmetry group.
	int const expected_copies = RMGSymmetry::Copy_Count(mode);
	if (expected_copies > 1) {
		bool sym_ok = (p.Stats.TotalPlacements % expected_copies) == 0;
		for (size_t i = 0; i < p.Placements.size() && sym_ok; i += size_t(expected_copies)) {
			RMGCity::Placement const & p0 = p.Placements[i];
			RMGCity::Entry const & e0 = r1.Palette[size_t(p0.EntryIndex)];
			for (int c = 1; c < expected_copies; ++c) {
				RMGCity::Placement const & pc = p.Placements[i + size_t(c)];
				RMGCity::Entry const & ec = r1.Palette[size_t(pc.EntryIndex)];
				int rw = 0, rh = 0;
				RMGSymmetry::Point const tp = RMGCity::Transform_Rect_Anchor(p0.X, p0.Y, p0.W, p0.H, in.CenterSum, mode, c, rw, rh);
				RMGCity::Front const rf = RMGCity::Rotate_Front(e0.Facing, mode, c);
				if (pc.Group != p0.Group || pc.X != tp.X || pc.Y != tp.Y || pc.W != rw || pc.H != rh || ec.Kind != e0.Kind || ec.Facing != rf) {
					sym_ok = false;
					break;
				}
			}
		}
		Check(sym_ok, (std::string(label) + ": exact mirrored coordinates and rotated facings").c_str());
	}
	Verify_Road_Tiles(in, p, label);

	std::printf("INFO %s: placements=%d kinds=%d ave=%d (nrd2=%d nrd1=%d junc=%d) pave=%d park=%d min_park=%d\n",
		label, p.Stats.TotalPlacements, p.Stats.UniqueKindsUsed, p.Stats.AvenueCells,
		p.Stats.WideRoadCells, p.Stats.NarrowRoadCells, p.Stats.RoadJunctionPieces,
		p.Stats.PaveCells, p.Stats.ParkCells, p.Stats.MinStartParkCells);
}

static void Verify_Diamond_Map()
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in;
	in.Width = 120;
	in.Height = 120;
	in.Symmetry = RMGSymmetry::Mode::Rot180;
	in.CenterSum = RMGSymmetry::Center_Sum(48, 48, 2, 5);
	in.StartParkRadius = 8;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 24;
	in.AlikeRoom = 5;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.ValidMask.assign(N, 0);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);

	int min_x = in.Width, min_y = in.Height, max_x = -1, max_y = -1;
	for (int y = 0; y < in.Height; ++y) {
		for (int x = 0; x < in.Width; ++x) {
			if (x + y >= 55 && x + y <= 167 && std::abs(x - y) <= 50) {
				in.ValidMask[size_t(y) * in.Width + size_t(x)] = 1;
				min_x = std::min(min_x, x);
				min_y = std::min(min_y, y);
				max_x = std::max(max_x, x);
				max_y = std::max(max_y, y);
			}
		}
	}
	in.LocalX = min_x;
	in.LocalY = min_y;
	in.LocalW = max_x - min_x + 1;
	in.LocalH = max_y - min_y + 1;
	in.Starts.push_back(RMGSymmetry::Point{ 40, 40 });
	in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 40, in.CenterSum - 40 });

	std::mt19937 rng(4242);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Check(p.Stats.TotalPlacements >= 60, "Diamond Rot180: placements >= 60");
	Check(p.Stats.MinStartParkCells >= RMGCity::MIN_START_PARK_CELLS, "Diamond Rot180: guaranteed buildable park >= 110 per start");
	Check(p.Stats.StartsConnected, "Diamond Rot180: all start parks BFS connected");

	std::vector<int> occ(N, -1);
	bool all_in_diamond = true;
	bool any_bad_overlap = false;
	bool any_alike_fail = false;
	for (size_t i = 0; i < p.Placements.size(); ++i) {
		RMGCity::Placement const & pl = p.Placements[i];
		RMGCity::Entry const & e = r.Palette[size_t(pl.EntryIndex)];
		for (int dy = 0; dy < pl.H; ++dy) {
			for (int dx = 0; dx < pl.W; ++dx) {
				size_t const k = size_t(pl.Y + dy) * in.Width + size_t(pl.X + dx);
				if (!in.ValidMask[k]) all_in_diamond = false;
				if (occ[k] >= 0 || p.AvenueMask[k] || p.ParkMask[k] || in.HillMask[k] || in.WaterMask[k]) {
					any_bad_overlap = true;
				}
				occ[k] = int(i);
			}
		}
		for (size_t j = i + 1; j < p.Placements.size(); ++j) {
			RMGCity::Placement const & q = p.Placements[j];
			if (r.Palette[size_t(q.EntryIndex)].Kind != e.Kind) continue;
			int const ox = std::max(0, std::max(q.X - (pl.X + pl.W), pl.X - (q.X + q.W)));
			int const oy = std::max(0, std::max(q.Y - (pl.Y + pl.H), pl.Y - (q.Y + q.H)));
			if (std::max(ox, oy) < in.AlikeRoom) any_alike_fail = true;
		}
	}
	Check(all_in_diamond, "Diamond Rot180: zero out-of-diamond placements");
	Check(!any_bad_overlap, "Diamond Rot180: zero overlap with buildings/avenues/parks/hills/water");
	Check(!any_alike_fail, "Diamond Rot180: ALIKE_ROOM >= 5 enforced");

	bool sym_ok = (p.Stats.TotalPlacements % 2) == 0;
	for (size_t i = 0; i < p.Placements.size() && sym_ok; i += 2) {
		RMGCity::Placement const & p0 = p.Placements[i];
		RMGCity::Placement const & p1 = p.Placements[i + 1];
		RMGCity::Entry const & e0 = r.Palette[size_t(p0.EntryIndex)];
		RMGCity::Entry const & e1 = r.Palette[size_t(p1.EntryIndex)];
		int rw = 0, rh = 0;
		RMGSymmetry::Point const tp = RMGCity::Transform_Rect_Anchor(p0.X, p0.Y, p0.W, p0.H, in.CenterSum, in.Symmetry, 1, rw, rh);
		RMGCity::Front const rf = RMGCity::Rotate_Front(e0.Facing, in.Symmetry, 1);
		if (p1.Group != p0.Group || p1.X != tp.X || p1.Y != tp.Y || p1.W != rw || p1.H != rh || e1.Kind != e0.Kind || e1.Facing != rf) {
			sym_ok = false;
		}
	}
	Check(sym_ok, "Diamond Rot180: exact mirrored coordinates and rotated facings");

	std::printf("INFO Diamond Rot180: placements=%d kinds=%d ave=%d pave=%d park=%d min_park=%d\n",
		p.Stats.TotalPlacements, p.Stats.UniqueKindsUsed, p.Stats.AvenueCells, p.Stats.PaveCells, p.Stats.ParkCells, p.Stats.MinStartParkCells);
}

static void Verify_Tiberium_Quarantine(RMGSymmetry::Mode mode, char const * label)
{
	RMGCity::Catalog const cat = Build_Quarantine_Catalog();
	RMGCity::PlanInput in = Build_Map(mode);
	in.MaxPaletteKinds = 36;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.TiberiumMask.assign(N, 0);
	auto idx = [&](int x, int y) { return(size_t(y) * size_t(in.Width) + size_t(x)); };
	int const copies = RMGSymmetry::Copy_Count(mode);

	auto stamp_tib = [&](int x0, int y0, int w, int h, uint8_t kind) {
		for (int dy = 0; dy < h; ++dy) {
			for (int dx = 0; dx < w; ++dx) {
				for (int c = 0; c < copies; ++c) {
					RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x0 + dx, y0 + dy }, in.CenterSum, mode, c);
					size_t const tk = idx(tp.X, tp.Y);
					in.TiberiumMask[tk] = kind;
					in.BlockedMask[tk] = 1;
				}
			}
		}
	};
	// Urban Blue Vinifera field + urban Municipal Green field
	stamp_tib(34, 24, 4, 4, 2);
	stamp_tib(22, 46, 3, 4, 1);

	std::mt19937 rng(7777);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Check(p.Stats.QuarantinePadCells > 0, (std::string(label) + ": stamps containment pad cells").c_str());
	Check(p.Stats.QuarantineThroatCells > 0, (std::string(label) + ": carves harvester entry throats").c_str());
	Check(p.Stats.QuarantineShoulderCells > 0, (std::string(label) + ": reserves Blue decon shoulders").c_str());
	Check(p.Stats.QuarantinePlacements > 0, (std::string(label) + ": places WARD_QUARANTINE/BREACH structures around Tiberium").c_str());
	Check(p.Stats.StartsConnected, (std::string(label) + ": all start parks remain BFS connected").c_str());

	bool paved_over_tib = false;
	bool bld_over_pad = false;
	for (size_t k = 0; k < N; ++k) {
		if ((in.TiberiumMask[k] != 0 || p.PadTile[k] != Quarantine::PAD_NONE || p.QuarantineZone[k] == 3)
			&& (p.AvenueMask[k] || p.PaveMask[k])) {
			paved_over_tib = true;
		}
	}
	for (RMGCity::Placement const & pl : p.Placements) {
		for (int dy = 0; dy < pl.H; ++dy) {
			for (int dx = 0; dx < pl.W; ++dx) {
				size_t const k = idx(pl.X + dx, pl.Y + dy);
				if (in.TiberiumMask[k] != 0 || p.PadTile[k] != Quarantine::PAD_NONE || p.QuarantineZone[k] == 3) {
					bld_over_pad = true;
				}
			}
		}
	}
	Check(!paved_over_tib, (std::string(label) + ": zero avenues/pavement over Tiberium, pads, or decon shoulders").c_str());
	Check(!bld_over_pad, (std::string(label) + ": zero buildings placed on Tiberium, pads, or decon shoulders").c_str());

	std::printf("INFO %s: placements=%d qplace=%d qpads=%d qthroats=%d qshoulders=%d\n",
		label, p.Stats.TotalPlacements, p.Stats.QuarantinePlacements,
		p.Stats.QuarantinePadCells, p.Stats.QuarantineThroatCells, p.Stats.QuarantineShoulderCells);
}


static void Verify_Walled_Tiberium_Compounds(RMGSymmetry::Mode mode, char const * label)
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in = Build_Map(mode);
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.TiberiumMask.assign(N, 0);

	int const copies = RMGSymmetry::Copy_Count(mode);
	auto stamp_tib_patch = [&](int cx, int cy, int rad, uint8_t kind) {
		for (int dy = -rad; dy <= rad; ++dy) {
			for (int dx = -rad; dx <= rad; ++dx) {
				if (dx * dx + dy * dy > rad * rad) continue;
				for (int c = 0; c < copies; ++c) {
					RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ cx + dx, cy + dy }, in.CenterSum, mode, c);
					if (tp.X >= 0 && tp.Y >= 0 && tp.X < in.Width && tp.Y < in.Height) {
						size_t const k = size_t(tp.Y) * size_t(in.Width) + size_t(tp.X);
						in.TiberiumMask[k] = kind;
						in.BlockedMask[k] = 1;
					}
				}
			}
		}
	};

	// Natural green Riparius field outside Start Park + contested mid-map Blue Vinifera OLL vault.
	stamp_tib_patch(31, 20, 2, 1);
	stamp_tib_patch(49, 34, 2, 2);

	std::mt19937 rng(777);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Check(p.Stats.ContainmentCompounds >= copies, (std::string(label) + ": containment compounds detected").c_str());
	Check(p.Stats.ContainmentCells > 0, (std::string(label) + ": containment interior carved").c_str());
	Check(p.Stats.WallCells > 0, (std::string(label) + ": GAWALL concrete perimeter walls placed").c_str());
	Check(p.Stats.GateCells > 0, (std::string(label) + ": wide harvester gates punched").c_str());
	Check(p.Stats.SiloApronCells > 0, (std::string(label) + ": built-in Silo Aprons reserved").c_str());
	Check(p.Stats.StartsConnected, (std::string(label) + ": starts remain connected with containment walls").c_str());

	// Verify zero avenue/pavement/park/wall overwrite on raw Tiberium crystals, and zero buildings inside containment/walls/gates/aprons.
	bool tib_clean = true;
	for (size_t k = 0; k < N; ++k) {
		if (in.TiberiumMask[k] != 0) {
			if (p.AvenueMask[k] || p.PaveMask[k] || p.ParkMask[k] || p.WallMask[k] || p.GateMask[k] || p.SiloApronMask[k]) {
				tib_clean = false;
				break;
			}
		}
	}
	Check(tib_clean, (std::string(label) + ": raw Tiberium cells untouched by avenues/pavement/walls").c_str());

	std::vector<uint8_t> occ(N, 0);
	bool bldg_clean = true;
	for (RMGCity::Placement const & pl : p.Placements) {
		for (int dy = 0; dy < pl.H; ++dy) {
			for (int dx = 0; dx < pl.W; ++dx) {
				size_t const k = size_t(pl.Y + dy) * size_t(in.Width) + size_t(pl.X + dx);
				occ[k] = 1;
				if (p.ContainmentMask[k] || p.WallMask[k] || p.GateMask[k] || p.SiloApronMask[k] || p.PlazaMask[k] || p.ParkMask[k] || p.AvenueMask[k]) {
					bldg_clean = false;
				}
			}
		}
	}
	Check(bldg_clean, (std::string(label) + ": zero buildings inside containment yards, gates, silo aprons, or plazas").c_str());

	// Verify exact symmetry invariance of WallMask, GateMask, ContainmentMask, and SiloApronMask.
	bool mask_sym_ok = true;
	for (int y = in.LocalY; y < in.LocalY + in.LocalH && mask_sym_ok; ++y) {
		for (int x = in.LocalX; x < in.LocalX + in.LocalW && mask_sym_ok; ++x) {
			size_t const k0 = size_t(y) * size_t(in.Width) + size_t(x);
			for (int c = 1; c < copies; ++c) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, in.CenterSum, mode, c);
				size_t const kc = size_t(tp.Y) * size_t(in.Width) + size_t(tp.X);
				if (p.WallMask[k0] != p.WallMask[kc] || p.GateMask[k0] != p.GateMask[kc]
					|| p.ContainmentMask[k0] != p.ContainmentMask[kc] || p.SiloApronMask[k0] != p.SiloApronMask[kc]) {
					mask_sym_ok = false;
					break;
				}
			}
		}
	}
	Check(mask_sym_ok, (std::string(label) + ": containment walls, gates, and silo aprons are symmetry-exact").c_str());

	// Verify a harvester driving from Start 0 across open non-wall, non-building ground can reach every Tiberium field through the gates.
	std::vector<uint8_t> reach(N, 0);
	std::queue<RMGSymmetry::Point> q;
	RMGSymmetry::Point const s0 = in.Starts[0];
	reach[size_t(s0.Y) * size_t(in.Width) + size_t(s0.X)] = 1;
	q.push(s0);
	while (!q.empty()) {
		RMGSymmetry::Point const cur = q.front(); q.pop();
		static int const DX[4] = { 1, -1, 0, 0 };
		static int const DY[4] = { 0, 0, 1, -1 };
		for (int d = 0; d < 4; ++d) {
			int const nx = cur.X + DX[d], ny = cur.Y + DY[d];
			if (nx < in.LocalX || ny < in.LocalY || nx >= in.LocalX + in.LocalW || ny >= in.LocalY + in.LocalH) continue;
			size_t const nk = size_t(ny) * size_t(in.Width) + size_t(nx);
			if (reach[nk] || in.HillMask[nk] || in.WaterMask[nk] || occ[nk] || p.WallMask[nk]) continue;
			reach[nk] = 1;
			q.push(RMGSymmetry::Point{ nx, ny });
		}
	}
	bool all_tib_reachable = true;
	for (size_t k = 0; k < N; ++k) {
		if (in.TiberiumMask[k] != 0 && !reach[k]) {
			all_tib_reachable = false;
			break;
		}
	}
	Check(all_tib_reachable, (std::string(label) + ": harvesters reach every walled Tiberium crystal through open gates").c_str());

	std::printf("INFO %s: compounds=%d walls=%d gates=%d silo_aprons=%d placements=%d\n",
		label, p.Stats.ContainmentCompounds, p.Stats.WallCells, p.Stats.GateCells, p.Stats.SiloApronCells, p.Stats.TotalPlacements);
}

static void Verify_Giant_Map_Tier(int side, int expected_min_start_park, int expected_min_district_parks, char const * label)
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in;
	in.Width = side + 8;
	in.Height = side + 8;
	in.LocalX = 4;
	in.LocalY = 4;
	in.LocalW = side;
	in.LocalH = side;
	in.Symmetry = RMGSymmetry::Mode::Rot180;
	in.CenterSum = 2 * in.LocalX + in.LocalW - 1;
	in.StartParkRadius = 9;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 24;
	in.AlikeRoom = 5;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);
	in.TiberiumMask.assign(N, 0);

	int const start_off = std::max(24, side / 8);
	in.Starts.push_back(RMGSymmetry::Point{ in.LocalX + start_off, in.LocalY + start_off });
	in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - (in.LocalX + start_off), in.CenterSum - (in.LocalY + start_off) });

	// Add symmetric walled Tiberium yards on the Giant map.
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			for (int c = 0; c < 2; ++c) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(
					RMGSymmetry::Point{ in.LocalX + start_off + 18 + dx, in.LocalY + start_off + dy }, in.CenterSum, in.Symmetry, c);
				size_t const k = size_t(tp.Y) * size_t(in.Width) + size_t(tp.X);
				in.TiberiumMask[k] = 1;
				in.BlockedMask[k] = 1;
			}
		}
	}

	std::mt19937 rng(2026);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Check(p.Stats.TotalPlacements <= p.Stats.MaxPlacementsCap && p.Stats.MaxPlacementsCap <= RMGCity::MAX_PLACEMENTS_CEILING,
		(std::string(label) + ": civilian building count obeys Giant-map budget cap").c_str());
	Check(p.Stats.TotalPlacements >= 1600,
		(std::string(label) + ": multi-ward skyline remains densely populated").c_str());
	Check(p.Stats.MinStartParkCells >= expected_min_start_park,
		(std::string(label) + ": spacious Start Park scales up for Giant map").c_str());
	Check(p.Stats.DistrictParksPlaced >= expected_min_district_parks,
		(std::string(label) + ": multiple contested District Parks + Central Park placed").c_str());
	Check(p.Stats.PlazaCells > 0,
		(std::string(label) + ": dedicated 5x5 tech plazas carved for GAOLLW/CAMACH/CAHOSP").c_str());
	Check(p.Stats.StartsConnected,
		(std::string(label) + ": start parks connected across multi-ward grid").c_str());

	// Confirm buildings span all 4 quadrants (no top-left exhaustion bias when MaxPlacementsCap triggers).
	int const mid = in.CenterSum / 2;
	int quad_counts[4] = {};
	for (RMGCity::Placement const & pl : p.Placements) {
		int const qx = (pl.X > mid) ? 1 : 0;
		int const qy = (pl.Y > mid) ? 2 : 0;
		quad_counts[qx | qy]++;
	}
	bool all_quads = quad_counts[0] > 20 && quad_counts[1] > 20 && quad_counts[2] > 20 && quad_counts[3] > 20;
	Check(all_quads, (std::string(label) + ": buildings distributed evenly across all 4 map quadrants").c_str());

	std::printf("INFO %s (%dx%d): playable=%d cap=%d placements=%d min_start_park=%d district_parks=%d plazas=%d walls=%d\n",
		label, side, side, p.Stats.PlayableCells, p.Stats.MaxPlacementsCap, p.Stats.TotalPlacements,
		p.Stats.MinStartParkCells, p.Stats.DistrictParksPlaced, p.Stats.PlazaCells, p.Stats.WallCells);
}

static void Verify_Rail_Harbor_And_Airport_Reserves(RMGSymmetry::Mode mode, char const * label)
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in;
	in.Width = 160;
	in.Height = 160;
	in.LocalX = 4;
	in.LocalY = 4;
	in.LocalW = 152;
	in.LocalH = 152;
	in.Symmetry = mode;
	in.CenterSum = 2 * in.LocalX + in.LocalW - 1;
	in.StartParkRadius = 8;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 24;
	in.AlikeRoom = 5;
	in.ReserveAirport = true;
	in.ReserveFarm = true;

	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);
	in.RailMask.assign(N, 0);

	int const copies = RMGSymmetry::Copy_Count(mode);
	in.Starts.push_back(RMGSymmetry::Point{ 20, 20 });
	in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 20, in.CenterSum - 20 });
	if (mode == RMGSymmetry::Mode::FourWay) {
		in.Starts.push_back(RMGSymmetry::Point{ 20, in.CenterSum - 20 });
		in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 20, 20 });
	}

	// Substantial coastal water basin (16x10 = 160 cells >= 120 threshold) mirrored symmetrically.
	for (int y = 4; y < 14; ++y) {
		for (int x = 68; x < 84; ++x) {
			for (int c = 0; c < copies; ++c) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{ x, y }, in.CenterSum, mode, c);
				in.WaterMask[size_t(tp.Y) * size_t(in.Width) + size_t(tp.X)] = 1;
			}
		}
	}

	// Planned railway corridor (straight EW rail y=46 across x=6..60 with a reserved curve knee at x=61..63).
	for (int x = 6; x <= 60; ++x) {
		in.RailMask[size_t(46) * size_t(in.Width) + size_t(x)] = 2; // straight EW rail
	}
	for (int x = 61; x <= 63; ++x) {
		in.RailMask[size_t(46) * size_t(in.Width) + size_t(x)] = 1; // reserved curve buffer
	}

	std::mt19937 rng(9090);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Verify_Road_Tiles(in, p, label);
	Check(p.Stats.RailReserveCells > 0, (std::string(label) + ": 5-cell railway right-of-way reserved").c_str());
	Check(p.Stats.HarborReserveCells > 0, (std::string(label) + ": 6-cell substantial-water harbor apron reserved").c_str());
	int farm_cells = 0;
	bool kept_open = true;
	for (size_t k = 0; k < N; ++k) {
		if (!p.FarmMask[k]) continue;
		++farm_cells;
		kept_open = kept_open && !p.AirportMask[k] && !p.AvenueMask[k] && !p.PaveMask[k] && !p.ParkMask[k] && !p.RailReserveMask[k];
	}
	Check(kept_open && farm_cells == copies * 19 * 17, "each side has a clear farm plot outside the parks");
	Check(p.Stats.AirportReserveCells == copies * 36 * 28, (std::string(label) + ": symmetric 36x28 Haneda airport pad reserved").c_str());

	std::vector<uint8_t> occ(N, 0);
	for (RMGCity::Placement const & pl : p.Placements) {
		for (int dy = 0; dy < pl.H; ++dy) {
			for (int dx = 0; dx < pl.W; ++dx) {
				occ[size_t(pl.Y + dy) * size_t(in.Width) + size_t(pl.X + dx)] = 1;
			}
		}
	}

	bool reserves_clear = true;
	bool crossings_orthogonal = true;
	int airport_road_contacts = 0;
	for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
		for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
			size_t const k = size_t(y) * size_t(in.Width) + size_t(x);
			if (p.RailReserveMask[k]) {
				if (occ[k] || p.PaveMask[k] || p.WallMask[k]) reserves_clear = false;
			}
			if (p.HarborReserveMask[k]) {
				if (occ[k] || p.PaveMask[k]) reserves_clear = false;
			}
			if (p.AirportMask[k]) {
				if (occ[k] || p.PaveMask[k] || p.AvenueMask[k] || p.WallMask[k] || p.RailReserveMask[k]) {
					reserves_clear = false;
				}
				static int const DX[4] = { 1, -1, 0, 0 };
				static int const DY[4] = { 0, 0, 1, -1 };
				for (int d = 0; d < 4; ++d) {
					int const nx = x + DX[d], ny = y + DY[d];
					if (nx >= 0 && ny >= 0 && nx < in.Width && ny < in.Height && p.AvenueMask[size_t(ny) * size_t(in.Width) + size_t(nx)]) {
						++airport_road_contacts;
					}
				}
			}
			// Check every explicit input rail cell: curves never get roads; straight EW rail only gets NS straight road (Piece == 1).
			if (in.RailMask[k] == 1 && p.AvenueMask[k]) {
				crossings_orthogonal = false;
			} else if (in.RailMask[k] == 2 && p.AvenueMask[k]) {
				if (p.RoadTiles[k].Piece != 1) crossings_orthogonal = false;
			}
		}
	}
	Check(reserves_clear, (std::string(label) + ": zero buildings or PaveTile inside rail, harbor, and airport reserves").c_str());
	Check(crossings_orthogonal, (std::string(label) + ": roads cross planned rails strictly orthogonally on straight track").c_str());
	Check(airport_road_contacts >= copies, (std::string(label) + ": airport reserve pad docked by road spur").c_str());

	std::printf("INFO %s: rail_res=%d harbor_res=%d airport_res=%d airport_spurs=%d placements=%d\n",
		label, p.Stats.RailReserveCells, p.Stats.HarborReserveCells, p.Stats.AirportReserveCells, airport_road_contacts, p.Stats.TotalPlacements);
}

static void Verify_Carve_Corridor_NonSquare()
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in;
	in.Width = 110;
	in.Height = 76;
	in.LocalX = 4;
	in.LocalY = 4;
	in.LocalW = 102;
	in.LocalH = 68;
	in.Symmetry = RMGSymmetry::Mode::None;
	in.CenterSum = 2 * in.LocalX + in.LocalW - 1;
	in.StartParkRadius = 7;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 24;
	in.AlikeRoom = 5;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);
	in.Starts.push_back(RMGSymmetry::Point{ 18, 56 });
	in.Starts.push_back(RMGSymmetry::Point{ 90, 20 });

	std::mt19937 rng(5150);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Check(p.Stats.StartsConnected, "CarveCorridor NonSquare: starts connected across non-square W != H grid");
	Check(p.Stats.AvenueCells > 0 && p.Stats.WideRoadCells > 0 && p.Stats.NarrowRoadCells > 0,
		"CarveCorridor NonSquare: builds intact NRD2 + NRD1 network");
	Verify_Road_Tiles(in, p, "CarveCorridor NonSquare");
}

static void Verify_Wide_Junction_Rail_Preservation()
{
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in = Build_Map(RMGSymmetry::Mode::Rot180);
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.RailMask.assign(N, 0);

	// cx0 = 49, cx1 = 50 -> wide_axes includes 49 (central 2x2 wide box at 49..50, 49..50) and 31/67 (step=9, wide_mod=2 -> d=18).
	// 1) Run a straight EW rail right through y=50 across the central 2x2 box (49..50, 49..50) -> NS wide boulevard must stay intact NRD2!
	for (int x = 14; x <= 44; ++x) {
		in.RailMask[size_t(50) * size_t(in.Width) + size_t(x)] = 2;
	}
	// 2) Place a rail curve (value 1) at (33, 33) so its 2-cell RailReserveMask clips ONLY corner (31, 31) of the 2x2 wide box (30..31, 30..31).
	in.RailMask[size_t(33) * size_t(in.Width) + size_t(33)] = 1;
	// 3) Run another straight EW rail across y=32 so it touches the bottom row (31) of the 2x2 wide box (30..31, 30..31) at x=67..68.
	for (int x = 60; x <= 78; ++x) {
		in.RailMask[size_t(32) * size_t(in.Width) + size_t(x)] = 2;
	}

	std::mt19937 rng(6161);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = r.Plan;

	Verify_Road_Tiles(in, p, "WideJuncRail Rot180");

	// Recompute wide_axes identically to Plan_City to verify ZERO 1x1 NRD1 tiles exist inside ANY 2x2 wide junction box.
	int const cx0 = in.CenterSum / 2;
	int const cx1 = cx0 + (in.CenterSum & 1);
	std::vector<int> wide_axes;
	if ((in.CenterSum & 1) == 1) wide_axes.push_back(cx0);
	int const step = in.BlockSize + 1;
	for (int g_idx = 1, d = step; d < std::max(in.LocalW, in.LocalH); d += step, ++g_idx) {
		if ((g_idx % 2) == 0) {
			if (cx0 - d - 1 >= 0) wide_axes.push_back(cx0 - d - 1);
			if (cx1 + d < std::max(in.Width, in.Height) - 1) wide_axes.push_back(cx1 + d);
		}
	}
	bool any_nrd1_in_wide_box = false;
	bool saw_intact_ns_crossing_box = false;
	for (int y0 : wide_axes) {
		if (y0 < 0 || y0 + 1 >= in.Height) continue;
		for (int x0 : wide_axes) {
			if (x0 < 0 || x0 + 1 >= in.Width) continue;
			bool box_touches_rail = false;
			int nrd2_ns_cells = 0;
			for (int dy = 0; dy < 2; ++dy) {
				for (int dx = 0; dx < 2; ++dx) {
					size_t const k = size_t(y0 + dy) * size_t(in.Width) + size_t(x0 + dx);
					if (p.RailReserveMask[k]) box_touches_rail = true;
					if (p.RoadTiles[k].Kind == 1) any_nrd1_in_wide_box = true;
					if (p.RoadTiles[k].Kind == 2 && p.RoadTiles[k].Piece == 1) ++nrd2_ns_cells;
				}
			}
			if (box_touches_rail && nrd2_ns_cells == 4) saw_intact_ns_crossing_box = true;
		}
	}
	Check(!any_nrd1_in_wide_box, "WideJuncRail: zero 2x2 wide junction boxes collapse into 1x1 NRD1 clumps");
	Check(saw_intact_ns_crossing_box, "WideJuncRail: 2x2 wide box overlapping straight EW rail preserves intact 2-lane NS NRD2 crossing");
}

static void Verify_Crossing_Corners_And_Height_Cap_And_Rail_Lots(RMGSymmetry::Mode mode, int rail_y, int expected_yard_apron, char const * label)
{
	RMGCity::Catalog cat = Build_Sample_Catalog();
	// Populate realistic ZHeight values matching YRPARITY.INI (tall skyscrapers >= 6 vs low-rise <= 4).
	for (RMGCity::Entry & e : cat) {
		if (e.Kind == "TKCRP1" || e.Kind == "TKCRP2" || e.Kind == "TKDPT1") e.ZHeight = 12;
		else if (e.Kind == "TKZAK1" || e.Kind == "TKZAK2" || e.Kind == "TKZAK3" || e.Kind == "TKAKI1") e.ZHeight = 9;
		else if (e.Kind == "TKMNS1" || e.Kind == "TKMNS2" || e.Kind == "TKAPR1" || e.Kind == "TKSHP1" || e.Kind == "TKGDIC" || e.Kind == "TKFIRE") e.ZHeight = 6;
		else if (e.Kind == "TKPEN1" || e.Kind == "TKPEN2") e.ZHeight = 7;
		else e.ZHeight = 3; // TKKNB1, TKIZK1, TKHOS1, TKKOBN, TKMIC1/2, TKSHRN, TKSLUC -> low-rise <= 4
	}
	// Inject 2-facing-only TKSTN1/TKSTN2 into the [City] catalog to verify M-07 blocks detached [City] station placements.
	{
		RMGCity::Entry e;
		Check(RMGCity::Read_Entry("TKSTN1S,TKSTN1,S,4,2,civic,80,6,14", e), "parse TKSTN1S"); e.ZHeight = 7; cat.push_back(e);
		Check(RMGCity::Read_Entry("TKSTN1E,TKSTN1,E,2,4,civic,80,6,14", e), "parse TKSTN1E"); e.ZHeight = 7; cat.push_back(e);
		Check(RMGCity::Read_Entry("TKSTN2S,TKSTN2,S,3,1,civic,80,6,8", e), "parse TKSTN2S"); e.ZHeight = 6; cat.push_back(e);
		Check(RMGCity::Read_Entry("TKSTN2E,TKSTN2,E,1,3,civic,80,6,8", e), "parse TKSTN2E"); e.ZHeight = 6; cat.push_back(e);
	}

	RMGCity::PlanInput in;
	in.Width = 140;
	in.Height = 140;
	in.LocalX = 4;
	in.LocalY = 4;
	in.LocalW = 132;
	in.LocalH = 132;
	in.Symmetry = mode;
	in.CenterSum = 2 * in.LocalX + in.LocalW - 1;
	in.StartParkRadius = 8;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 40;
	in.AlikeRoom = 5;
	size_t const N = size_t(in.Width) * size_t(in.Height);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);
	in.RailMask.assign(N, 0);

	in.Starts.push_back(RMGSymmetry::Point{ 18, 18 });
	in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 18, in.CenterSum - 18 });
	if (mode == RMGSymmetry::Mode::FourWay) {
		in.Starts.push_back(RMGSymmetry::Point{ 18, in.CenterSum - 18 });
		in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 18, 18 });
	}

	// Long straight EW rail at rail_y (27..28 cells from start y=18 -> >= 18 start clearance!), spanning multiple NRD2 & NRD1 avenues.
	for (int x = 10; x <= 78; ++x) {
		in.RailMask[size_t(rail_y) * size_t(in.Width) + size_t(x)] = 2;
	}

	std::mt19937 rng1(8080), rng2(8080);
	auto roll1 = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng1)); };
	auto roll2 = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng2)); };
	RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll1);
	RMGCity::PlanResult const r2 = RMGCity::Plan_City_With_Palette(in, cat, roll2);
	RMGCity::PlanOutput const & p = r.Plan;

	Verify_Road_Tiles(in, p, label);
	Check(p.ReservedRailLots.size() == r2.Plan.ReservedRailLots.size()
		&& p.CrossingCornerMask == r2.Plan.CrossingCornerMask
		&& p.RailFrontHeightCapMask == r2.Plan.RailFrontHeightCapMask,
		(std::string(label) + ": rail lots, crossing corners, and front height cap are deterministic").c_str());

	// 1. Verify all 4 LHT crossing corners around every NRD2 and NRD1 straight crossing are reserved and unobstructed.
	int crossings_checked = 0;
	bool all_corners_reserved = true;
	for (int y = 0; y < in.Height; ++y) {
		for (int x = 0; x < in.Width; ++x) {
			size_t const k = size_t(y) * size_t(in.Width) + size_t(x);
			if (!p.AvenueMask[k]) continue;
			// Check symmetrically materialized rail cells via CrossingCornerMask around every straight crossing.
			RMGCity::RoadTileStamp const rt = p.RoadTiles[k];
			if (in.RailMask[k] == 2) {
				if (rt.Kind == 2 && rt.SubTile == 0 && rt.Piece == 1) {
					++crossings_checked;
					int const cx[4] = { x - 1, x + 2, x - 1, x + 2 };
					int const cy[4] = { y - 1, y - 1, y + 1, y + 1 };
					for (int i = 0; i < 4; ++i) {
						size_t const ck = size_t(cy[i]) * size_t(in.Width) + size_t(cx[i]);
						if (!p.CrossingCornerMask[ck] || p.AvenueMask[ck] || p.PaveMask[ck] || p.WallMask[ck] || p.PlazaMask[ck]) {
							all_corners_reserved = false;
						}
					}
				} else if (rt.Kind == 1 && rt.Piece == 1) {
					++crossings_checked;
					int const cx[4] = { x - 1, x + 1, x - 1, x + 1 };
					int const cy[4] = { y - 1, y - 1, y + 1, y + 1 };
					for (int i = 0; i < 4; ++i) {
						size_t const ck = size_t(cy[i]) * size_t(in.Width) + size_t(cx[i]);
						if (!p.CrossingCornerMask[ck] || p.AvenueMask[ck] || p.PaveMask[ck] || p.WallMask[ck] || p.PlazaMask[ck]) {
							all_corners_reserved = false;
						}
					}
				}
			}
		}
	}
	Check(crossings_checked >= 2 && p.Stats.CrossingCornerCells >= crossings_checked * 4,
		(std::string(label) + ": NRD2/NRD1 rail crossings found and corners tallied").c_str());
	Check(all_corners_reserved,
		(std::string(label) + ": all 4 LHT crossing corners reserved and free of roads/pavement/walls/plazas").c_str());

	// 2. Verify front-side (+X/+Y) height cap (ZHeight <= 4), zero detached TKSTN1/2, and zero buildings on corners/lots.
	Check(p.Stats.RailFrontCapCells > 0, (std::string(label) + ": 1..3-cell front-side height-cap band populated").c_str());
	bool any_tall_in_front_cap = false;
	bool any_detached_tkstn = false;
	bool any_bldg_on_corner_or_lot = false;
	int low_rise_in_front_cap = 0;
	int tall_behind_rail = 0;
	for (RMGCity::Placement const & pl : p.Placements) {
		RMGCity::Entry const & e = r.Palette[size_t(pl.EntryIndex)];
		if (e.Kind == "TKSTN1" || e.Kind == "TKSTN2") any_detached_tkstn = true;
		bool touches_cap = false;
		for (int dy = 0; dy < pl.H; ++dy) {
			for (int dx = 0; dx < pl.W; ++dx) {
				size_t const k = size_t(pl.Y + dy) * size_t(in.Width) + size_t(pl.X + dx);
				if (p.CrossingCornerMask[k] || p.RailLotMask[k]) any_bldg_on_corner_or_lot = true;
				if (p.RailFrontHeightCapMask[k]) touches_cap = true;
			}
		}
		if (touches_cap) {
			if (e.ZHeight > RMGCity::RAIL_FRONT_HEIGHT_CAP) any_tall_in_front_cap = true;
			else ++low_rise_in_front_cap;
		} else if (e.ZHeight > RMGCity::RAIL_FRONT_HEIGHT_CAP) {
			++tall_behind_rail;
		}
	}
	Check(!any_tall_in_front_cap, (std::string(label) + ": zero buildings with ZHeight > 4 in 1..3-cell front-side band").c_str());
	Check(low_rise_in_front_cap > 0, (std::string(label) + ": low-rise buildings (ZHeight <= 4) still populate front-side lots").c_str());
	Check(tall_behind_rail > 0, (std::string(label) + ": tall skyscrapers still populate outside front-side cap").c_str());
	Check(!any_detached_tkstn, (std::string(label) + ": zero detached [City] TKSTN1/TKSTN2 placements").c_str());
	Check(!any_bldg_on_corner_or_lot, (std::string(label) + ": zero buildings placed on crossing corners or reserved rail lots").c_str());

	// 3. Verify Same-Side Paired Mirroring trackside station & yard lots + >= 18-cell start clearance.
	int const copies = RMGSymmetry::Copy_Count(mode);
	int station_lots = 0;
	int yard_lots = 0;
	bool yard_apron_ok = true;
	bool same_side_ok = true;
	bool clearance_ok = true;
	bool lot_masks_clean = true;
	for (RMGCity::RailLot const & lot : p.ReservedRailLots) {
		if (lot.Kind == RMGCity::RailLotKind::STATION) {
			++station_lots;
		} else {
			++yard_lots;
			if (lot.Apron != expected_yard_apron) yard_apron_ok = false;
		}
		if (lot.Facing == RMGCity::Front::S) {
			if (lot.Y != lot.TrackY + 1 + lot.Apron || lot.X != lot.TrackX || lot.W != lot.TrackLen) same_side_ok = false;
		} else if (lot.Facing == RMGCity::Front::E) {
			if (lot.X != lot.TrackX + 1 + lot.Apron || lot.Y != lot.TrackY || lot.H != lot.TrackLen) same_side_ok = false;
		} else {
			same_side_ok = false;
		}
		int const ex0 = (lot.Facing == RMGCity::Front::S) ? lot.TrackX : (lot.TrackX + 1);
		int const ey0 = (lot.Facing == RMGCity::Front::S) ? (lot.TrackY + 1) : lot.TrackY;
		int const ew = (lot.Facing == RMGCity::Front::S) ? lot.TrackLen : (lot.Apron + lot.W);
		int const eh = (lot.Facing == RMGCity::Front::S) ? (lot.Apron + lot.H) : lot.TrackLen;
		for (int dy = 0; dy < eh; ++dy) {
			for (int dx = 0; dx < ew; ++dx) {
				int const cx = ex0 + dx, cy = ey0 + dy;
				size_t const ck = size_t(cy) * size_t(in.Width) + size_t(cx);
				if (!p.RailLotMask[ck] || p.AvenueMask[ck] || p.PaveMask[ck] || p.CrossingCornerMask[ck]) lot_masks_clean = false;
				for (RMGSymmetry::Point const & st : in.Starts) {
					if (std::max(std::abs(cx - st.X), std::abs(cy - st.Y)) < RMGCity::RAIL_LOT_START_CLEAR) {
						clearance_ok = false;
					}
				}
			}
		}
	}
	Check(station_lots >= copies && (station_lots % copies) == 0,
		(std::string(label) + ": symmetric Same-Side Paired station lots reserved").c_str());
	Check(yard_lots >= copies && (yard_lots % copies) == 0 && yard_apron_ok,
		(std::string(label) + ": symmetric Same-Side Paired yard/depot lots reserved with expected apron").c_str());
	if (mode == RMGSymmetry::Mode::FourWay) {
		int s_count = 0, e_count = 0;
		for (RMGCity::RailLot const & lot : p.ReservedRailLots) {
			if (lot.Facing == RMGCity::Front::S) ++s_count;
			if (lot.Facing == RMGCity::Front::E) ++e_count;
		}
		Check(s_count > 0 && s_count == e_count,
			(std::string(label) + ": equal S (+Y of E-W) and E (+X of N-S) Same-Side Paired lots").c_str());
	}
	Check(same_side_ok, (std::string(label) + ": every E-W copy anchors S on +Y and every N-S copy anchors E on +X").c_str());
	Check(clearance_ok, (std::string(label) + ": every reserved rail lot cell keeps >= 18-cell clearance from all starts").c_str());
	Check(lot_masks_clean, (std::string(label) + ": reserved rail lot masks are clear of avenues, pavement, and crossing corners").c_str());

	std::printf("INFO %s: crossings=%d corners=%d front_cap=%d low_in_cap=%d tall_out=%d lots=%d (stn=%d yrd=%d apron=%d)\n",
		label, crossings_checked, p.Stats.CrossingCornerCells, p.Stats.RailFrontCapCells,
		low_rise_in_front_cap, tall_behind_rail, p.Stats.ReservedRailLotCount, station_lots, yard_lots, expected_yard_apron);
}

static void Verify_Partial_Front_Symmetry()
{
	// Verify that 2-orientation (S+E) and single-front square (S) TOKYO.INI kinds pair cleanly under Rot180 and FourWay.
	// TKSTN1 is deliberately excluded from detached [City] placement (M-07), while TKTORI and TKMIC4 still place symmetrically.
	RMGCity::Catalog cat = Build_Sample_Catalog();
	auto add_line = [&](char const * line) {
		RMGCity::Entry e;
		Check(RMGCity::Read_Entry(line, e), line);
		cat.push_back(std::move(e));
	};
	add_line("TKSTN1S,TKSTN1,S,4,2,civic,26,10,14");
	add_line("TKSTN1E,TKSTN1,E,2,4,civic,26,10,14");
	add_line("TKTORIS,TKTORI,S,2,1,park,28,12,0");
	add_line("TKTORIE,TKTORI,E,1,2,park,28,12,0");
	add_line("TKMIC4S,TKMIC4,S,1,1,micro,30,32,0");

	std::vector<int> const kinds = RMGCity::Number_Kinds(cat);
	for (size_t i = 0; i < cat.size(); ++i) {
		if (cat[i].Kind == "TKSTN1" || cat[i].Kind == "TKTORI" || cat[i].Kind == "TKMIC4") {
			for (int c = 1; c < 4; ++c) {
				int const rw = RMGCity::Swaps_Axes(RMGSymmetry::Mode::FourWay, c) ? cat[i].FootH : cat[i].FootW;
				int const rh = RMGCity::Swaps_Axes(RMGSymmetry::Mode::FourWay, c) ? cat[i].FootW : cat[i].FootH;
				RMGCity::Front const rf = RMGCity::Rotate_Front(cat[i].Facing, RMGSymmetry::Mode::FourWay, c);
				int const tw = RMGCity::Find_Twin_Index(cat, kinds, kinds[i], rf, rw, rh);
				Check(tw >= 0 && cat[size_t(tw)].FootW == rw && cat[size_t(tw)].FootH == rh,
					"Partial-front axial/square kind finds valid symmetric twin under FourWay");
			}
		}
	}

	for (RMGSymmetry::Mode const mode : { RMGSymmetry::Mode::Rot180, RMGSymmetry::Mode::FourWay }) {
		RMGCity::PlanInput in = Build_Map(mode);
		in.MaxPaletteKinds = 64;
		std::mt19937 rng(5150);
		auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
		RMGCity::PlanResult const r = RMGCity::Plan_City_With_Palette(in, cat, roll);
		int partial_placed = 0;
		int detached_tkstn1 = 0;
		for (RMGCity::Placement const & pl : r.Plan.Placements) {
			std::string const & k = r.Palette[size_t(pl.EntryIndex)].Kind;
			if (k == "TKTORI" || k == "TKMIC4") ++partial_placed;
			if (k == "TKSTN1") ++detached_tkstn1;
		}
		Check(partial_placed > 0, "Partial-front Tokyo kinds place symmetrically under Rot180/FourWay");
		Check(detached_tkstn1 == 0, "Detached [City] TKSTN1 remains excluded under M-07");
	}
}

static void Verify_Quarantine_Rail_Reserve_Exclusion()
{
	// 1. Direct Quarantine::Plan_Quarantine_Pads check: neither municipal/blue pads, curbs, throats,
	//    nor 2-cell Blue decon shoulders may ever stamp onto RailReserveMask cells.
	int const W = 64, H = 64;
	size_t const N = size_t(W) * size_t(H);
	Quarantine::PadPlanInput qin;
	qin.Width = W;
	qin.Height = H;
	qin.Symmetry = RMGSymmetry::Mode::Rot180;
	qin.CenterSum = W - 1;
	qin.ValidMask.assign(N, 1);
	qin.WaterMask.assign(N, 0);
	qin.HillMask.assign(N, 0);
	qin.ParkMask.assign(N, 0);
	qin.RiverbankMask.assign(N, 0);
	qin.TiberiumMask.assign(N, 0);
	qin.RailReserveMask.assign(N, 0);

	// 5-cell wide horizontal RailReserveMask centered on y = 24 (rows 22..26) + its Rot180 twin (rows 37..41).
	for (int x = 0; x < W; ++x) {
		for (int dy = -2; dy <= 2; ++dy) {
			qin.RailReserveMask[size_t(24 + dy) * size_t(W) + size_t(x)] = 1;
			qin.RailReserveMask[size_t(39 + dy) * size_t(W) + size_t(x)] = 1;
		}
	}
	// Blue Vinifera field immediately south of the top rail reserve (y = 28..32, x = 16..22) and Green Riparius nearby.
	for (int y = 28; y <= 32; ++y) {
		for (int x = 16; x <= 22; ++x) {
			qin.TiberiumMask[size_t(y) * size_t(W) + size_t(x)] = 2;
		}
	}
	for (int y = 14; y <= 19; ++y) {
		for (int x = 28; x <= 34; ++x) {
			qin.TiberiumMask[size_t(y) * size_t(W) + size_t(x)] = 1;
		}
	}

	Quarantine::PadPlanOutput const qout = Quarantine::Plan_Quarantine_Pads(qin);
	bool any_pad_on_rail = false;
	bool any_qzone_on_rail = false;
	for (size_t k = 0; k < N; ++k) {
		if (qin.RailReserveMask[k] != 0) {
			if (qout.PadTile[k] != Quarantine::PAD_NONE) any_pad_on_rail = true;
			if (qout.QuarantineZone[k] != 0) any_qzone_on_rail = true;
		}
	}
	Check(!any_pad_on_rail, "Quarantine RailReserveMask: zero pad, curb, throat, or shoulder tiles on planned rail reserve");
	Check(!any_qzone_on_rail, "Quarantine RailReserveMask: zero quarantine/shoulder zone tags on planned rail reserve");
	Check(qout.PadCells > 0 && qout.ShoulderCells > 0, "Quarantine RailReserveMask: unobstructed sides still stamp pads and blue decon shoulders");

	// 2. End-to-end RMGCity::Plan_City_With_Palette check: dual corridors on a Giant map reserve >= 1 station lot
	//    per corridor, keep quarantine pads off RailReserveMask, and keep Giant Start Parks off RailReserveMask.
	RMGCity::Catalog const cat = Build_Sample_Catalog();
	RMGCity::PlanInput in;
	in.Width = 200;
	in.Height = 200;
	in.LocalX = 4;
	in.LocalY = 4;
	in.LocalW = 192;
	in.LocalH = 192;
	in.Symmetry = RMGSymmetry::Mode::Rot180;
	in.CenterSum = 2 * in.LocalX + in.LocalW - 1;
	in.StartParkRadius = 8;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 40;
	in.AlikeRoom = 5;
	size_t const CN = size_t(in.Width) * size_t(in.Height);
	in.WaterMask.assign(CN, 0);
	in.HillMask.assign(CN, 0);
	in.BlockedMask.assign(CN, 0);
	in.TiberiumMask.assign(CN, 0);
	in.RailMask.assign(CN, 0);
	in.Starts.push_back(RMGSymmetry::Point{ 24, 28 });
	in.Starts.push_back(RMGSymmetry::Point{ in.CenterSum - 24, in.CenterSum - 28 });

	// Corridor 1 at y = 46 (exact distance 18 from start y=28: Giant Start Park must not overwrite RailReserveMask!,
	// and rows 47..49 are clear of the NRD2 avenue at y=44..45 and narrow avenue at y=54).
	// Corridor 2 at y = 82 (distinct second corridor, rows 83..85 clear of y=80..81 and y=90).
	for (int x = 10; x <= 140; ++x) {
		in.RailMask[size_t(46) * size_t(in.Width) + size_t(x)] = 2;
		in.RailMask[size_t(82) * size_t(in.Width) + size_t(x)] = 2;
	}
	// Blue Tiberium field right beside Corridor 1 at y = 50..54, x = 60..66.
	for (int y = 50; y <= 54; ++y) {
		for (int x = 60; x <= 66; ++x) {
			size_t const k = size_t(y) * size_t(in.Width) + size_t(x);
			in.TiberiumMask[k] = 2;
			in.BlockedMask[k] = 1;
		}
	}

	std::mt19937 rng(7331);
	auto roll = [&](int lo, int hi) { return(lo >= hi ? lo : std::uniform_int_distribution<int>(lo, hi)(rng)); };
	RMGCity::PlanResult const res = RMGCity::Plan_City_With_Palette(in, cat, roll);
	RMGCity::PlanOutput const & p = res.Plan;

	bool city_pad_on_rail = false;
	bool city_park_on_rail = false;
	for (size_t k = 0; k < CN; ++k) {
		if (p.RailReserveMask[k] != 0) {
			if (p.PadTile[k] != Quarantine::PAD_NONE) city_pad_on_rail = true;
			if (p.ParkMask[k] != 0) city_park_on_rail = true;
		}
	}
	Check(!city_pad_on_rail, "RMGCity RailReserveMask: zero quarantine pad tiles overlap RailReserveMask");
	Check(!city_park_on_rail, "RMGCity Giant StartPark: start park growth never overwrites RailReserveMask");

	bool cor1_has_station = false;
	bool cor2_has_station = false;
	for (RMGCity::RailLot const & lot : p.ReservedRailLots) {
		if (lot.Kind != RMGCity::RailLotKind::STATION) continue;
		if (lot.TrackY == 46 || lot.TrackY == in.CenterSum - 46) cor1_has_station = true;
		if (lot.TrackY == 82 || lot.TrackY == in.CenterSum - 82) cor2_has_station = true;
	}
	Check(cor1_has_station && cor2_has_station, "RMGCity DualCorridor: reserves >= 1 station lot on each distinct corridor");
}

int main()
{
	Verify_Plan(RMGSymmetry::Mode::None, "None");
	Verify_Plan(RMGSymmetry::Mode::Rot180, "Rot180");
	Verify_Plan(RMGSymmetry::Mode::FourWay, "FourWay");
	Verify_Diamond_Map();
	Verify_Partial_Front_Symmetry();
	Verify_Tiberium_Quarantine(RMGSymmetry::Mode::Rot180, "Tiberium-Rot180");
	Verify_Tiberium_Quarantine(RMGSymmetry::Mode::FourWay, "Tiberium-FourWay");
	Verify_Walled_Tiberium_Compounds(RMGSymmetry::Mode::Rot180, "WalledTib Rot180");
	Verify_Walled_Tiberium_Compounds(RMGSymmetry::Mode::FourWay, "WalledTib FourWay");
	Verify_Giant_Map_Tier(230, 220, 4, "Huge");
	Verify_Giant_Map_Tier(350, 270, 6, "Gigantic");
	Verify_Giant_Map_Tier(480, 320, 10, "Colossal");
	Verify_Rail_Harbor_And_Airport_Reserves(RMGSymmetry::Mode::Rot180, "Reserves Rot180");
	Verify_Rail_Harbor_And_Airport_Reserves(RMGSymmetry::Mode::FourWay, "Reserves FourWay");
	Verify_Carve_Corridor_NonSquare();
	Verify_Wide_Junction_Rail_Preservation();
	Verify_Crossing_Corners_And_Height_Cap_And_Rail_Lots(RMGSymmetry::Mode::None, 42, 1, "RailProtect None (Apron1)");
	Verify_Crossing_Corners_And_Height_Cap_And_Rail_Lots(RMGSymmetry::Mode::Rot180, 42, 1, "RailProtect Rot180 (Apron1)");
	Verify_Crossing_Corners_And_Height_Cap_And_Rail_Lots(RMGSymmetry::Mode::FourWay, 42, 1, "RailProtect FourWay (Apron1)");
	Verify_Crossing_Corners_And_Height_Cap_And_Rail_Lots(RMGSymmetry::Mode::Rot180, 46, 0, "RailProtect Rot180 (FlushYard)");
	Verify_Quarantine_Rail_Reserve_Exclusion();

	if (_Failures != 0) {
		std::printf("RMGCityTest: %d failure(s)\n", _Failures);
		return(1);
	}
	std::printf("RMGCityTest: all checks passed\n");
	return(0);
}
