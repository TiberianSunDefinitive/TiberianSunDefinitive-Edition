/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for Pacific Northwest walk paths (rmgpaths.h): piece symmetry closure across all 59
// pieces, stride-independence of x/y noise, determinism, relay/vacate ground recovery, patch-rim
// set 204 assignment, and 2-way / 4-way symmetry parity.

#include "rmgpaths.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <utility>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct SimpleRng
{
	uint32_t State = 1;
	explicit SimpleRng(uint32_t seed) : State(seed ? seed : 1u) {}
	int operator()(int lo, int hi)
	{
		if (hi <= lo) return lo;
		uint32_t x = State;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		State = x;
		return lo + int(x % uint32_t(hi - lo + 1));
	}
};

static RMGPaths::Input Make_Grid(int stride, int w, int h, RMGSymmetry::Mode sym)
{
	RMGPaths::Input in;
	in.Stride = stride;
	in.Width = w;
	in.Height = h;
	in.LocalWidth = w - 4;
	in.LocalHeight = h - 4;
	in.CenterSum = (w == h) ? (w - 1) : RMGSymmetry::Center_Sum(in.LocalWidth, in.LocalHeight, 2, 2);
	in.Symmetry = sym;
	in.Cells.resize(size_t(stride * h));
	for (int y = 2; y < h - 2; y++) {
		for (int x = 2; x < w - 2; x++) {
			RMGPaths::CellInfo & ci = in.Cells[size_t(y * stride + x)];
			ci.Flags = RMGPaths::FLAG_THERE;
			ci.Family = RMGPaths::CLEAR;
			ci.Level = 0;
			ci.High = 4;
		}
	}
	return in;
}

static bool Verify_Connections(RMGPaths::Input const & in, RMGPaths::Result const & res)
{
	std::map<std::pair<int, int>, RMGPaths::PlacedCell> by_xy;
	for (RMGPaths::PlacedCell const & pc : res.Cells) {
		if (!HalfCliff::Is_Walk_Path(pc.FurtherSet)) return false;
		if (pc.Piece < 0 || pc.Piece >= RMGPaths::PIECE_COUNT) return false;
		if (!by_xy.emplace(std::make_pair(pc.X, pc.Y), pc).second) return false;
	}
	for (RMGPaths::PlacedCell const & pc : res.Cells) {
		unsigned const open = RMGPaths::PIECE_DEFS[pc.Piece].Open;
		for (int s = 0; s < RMGPaths::SIDES; s++) {
			if ((open & RMGPaths::Bit(s)) == 0u) continue;
			int const nx = pc.X + RMGPaths::Detail::DX[s];
			int const ny = pc.Y + RMGPaths::Detail::DY[s];
			auto const it = by_xy.find({ nx, ny });
			if (it != by_xy.end()) {
				unsigned const n_open = RMGPaths::PIECE_DEFS[it->second.Piece].Open;
				if ((n_open & RMGPaths::Bit(RMGPaths::Opposite(s))) == 0u) {
					return false;
				}
			} else if (in.In_Bounds(nx, ny)) {
				RMGPaths::CellInfo const & ni = in.At(nx, ny);
				bool const allowed_joint = (ni.Flags & RMGPaths::FLAG_ROAD) != 0
					|| ni.Feature == RMGPaths::FEAT_NECK_JOINT
					|| (ni.Flags & RMGPaths::FLAG_TAKEN) != 0;
				if (!allowed_joint) return false;
			} else {
				return false;
			}
		}
	}
	return true;
}

static bool Verify_Symmetry(RMGPaths::Input const & in, RMGPaths::Result const & res)
{
	int const copies = RMGSymmetry::Copy_Count(in.Symmetry);
	if (copies <= 1) return true;
	std::map<std::pair<int, int>, int> pieces;
	for (RMGPaths::PlacedCell const & pc : res.Cells) {
		pieces[{ pc.X, pc.Y }] = pc.Piece;
	}
	for (RMGPaths::PlacedCell const & pc : res.Cells) {
		for (int k = 1; k < copies; k++) {
			RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell({ pc.X, pc.Y }, in.CenterSum, in.Symmetry, k);
			auto const it = pieces.find({ tp.X, tp.Y });
			if (it == pieces.end()) return false;
			if (it->second != RMGPaths::Turned_Piece(pc.Piece, k)) return false;
		}
	}
	return true;
}

int main()
{
	using namespace RMGPaths;

	// 1. All 59 pieces have valid turned images and satisfy involution/group closure.
	bool sym_ok = true;
	for (int p = 0; p < PIECE_COUNT; p++) {
		if (Turned_Piece(p, 0) != p) sym_ok = false;
		for (int k = 1; k < 4; k++) {
			int const t = Turned_Piece(p, k);
			if (t < 0 || t >= PIECE_COUNT) sym_ok = false;
			if (Turned_Piece(t, k) != p) sym_ok = false;
		}
		if (Turned_Piece(Turned_Piece(p, 1), 2) != Turned_Piece(p, 3)) sym_ok = false;
	}
	Check(sym_ok, "all 59 pieces close cleanly under 2-way and 4-way symmetry");

	// 2. Same seed gives identical output regardless of Stride (x/y noise only).
	Input const g1 = Make_Grid(96, 68, 68, RMGSymmetry::Mode::None);
	Input const g2 = Make_Grid(256, 68, 68, RMGSymmetry::Mode::None);
	SimpleRng r1(0x12345678u ^ SALT);
	SimpleRng r2(0x12345678u ^ SALT);
	Result const res1 = Lay(g1, 0x12345678u, r1);
	Result const res2 = Lay(g2, 0x12345678u, r2);
	bool same_stride = !res1.Cells.empty() && res1.Cells.size() == res2.Cells.size() && res1.Things.size() == res2.Things.size();
	for (size_t i = 0; same_stride && i < res1.Cells.size(); i++) {
		same_stride = res1.Cells[i].X == res2.Cells[i].X && res1.Cells[i].Y == res2.Cells[i].Y
			&& res1.Cells[i].Piece == res2.Cells[i].Piece && res1.Cells[i].FurtherSet == res2.Cells[i].FurtherSet;
	}
	Check(same_stride, "identical seed produces identical paths across different strides");
	Check(Verify_Connections(g1, res1), "all generated path open sides match neighbours or valid joints");

	// 3. Patch-rim set 204, interior family sets 201..203, and vacated ground recovery.
	{
		Input gp = Make_Grid(80, 60, 60, RMGSymmetry::Mode::None);
		for (int y = 18; y <= 42; y++) {
			for (int x = 18; x <= 42; x++) {
				gp.Cells[size_t(gp.Pack(x, y))].Family = ROUGH;
			}
		}
		// Place an old path straight across clear -> rough boundary with a sea-path neck at x=9 and a road at x=31.
		gp.Cells[size_t(gp.Pack(9, 30))].Feature = FEAT_NECK_JOINT;
		gp.Cells[size_t(gp.Pack(9, 30))].Flags |= FLAG_TAKEN;
		for (int y = 29; y <= 31; y++) {
			gp.Cells[size_t(gp.Pack(31, y))].Flags |= FLAG_ROAD | FLAG_TAKEN;
		}
		for (int x = 10; x <= 30; x++) {
			gp.Cells[size_t(gp.Pack(x, 30))].OldOpen = uint8_t(Bit(EAST) | Bit(WEST));
		}
		SimpleRng rp(0x2222u ^ SALT);
		Result const resp = Lay(gp, 0x2222u, rp);
		bool saw_rough_or_rim = false;
		bool saw_neck_or_stub = false;
		bool saw_meet = false;
		bool ground_ok = true;
		for (PlacedCell const & pc : resp.Cells) {
			if (pc.FurtherSet == HalfCliff::FURTHER_PATH_ROUGH || pc.FurtherSet == HalfCliff::FURTHER_PATH_RIM) {
				saw_rough_or_rim = true;
			}
			if (pc.Piece >= PIECE_NECK && pc.Piece <= PIECE_STUB + 3) {
				saw_neck_or_stub = true;
			}
			if (pc.Piece >= PIECE_MEET && pc.Piece <= PIECE_MEET + 3) {
				saw_meet = true;
			}
			if (pc.Ground == ROUGH && pc.FurtherSet != HalfCliff::FURTHER_PATH_ROUGH && pc.FurtherSet != HalfCliff::FURTHER_PATH_RIM) {
				ground_ok = false;
			}
		}
		Check(saw_rough_or_rim && saw_neck_or_stub && saw_meet && ground_ok && Verify_Connections(gp, resp),
			"rough patch uses 201/204, sea path gets neck/stub, road gets meet");
	}

	// 4. Relay keeps road/rail cells untouched and handles 2-way & 4-way symmetry exactly.
	{
		Input gs2 = Make_Grid(96, 65, 65, RMGSymmetry::Mode::Rot180);
		gs2.Starts.push_back({ 6, 6 });
		gs2.Starts.push_back({ gs2.CenterSum - 6, gs2.CenterSum - 6 });
		// Add a railway line down column x=32 (must stay untouched).
		for (int y = 2; y < 63; y++) {
			gs2.Cells[size_t(gs2.Pack(32, y))].Flags |= FLAG_TAKEN;
		}
		SimpleRng rs2(0x3333u ^ SALT);
		Result const r_s2 = Lay(gs2, 0x3333u, rs2);
		bool rails_safe = true;
		for (PlacedCell const & pc : r_s2.Cells) {
			if (pc.X == 32) rails_safe = false;
		}
		Check(!r_s2.Cells.empty() && rails_safe && Verify_Symmetry(gs2, r_s2) && Verify_Connections(gs2, r_s2),
			"2-way map stays symmetric, valid, and never overwrites taken rail cells");
	}
	{
		Input gs4 = Make_Grid(96, 64, 64, RMGSymmetry::Mode::FourWay);
		// Make rough ground asymmetric on one quadrant to verify geometry stays symmetric while set follows local ground.
		for (int y = 8; y < 24; y++) {
			for (int x = 8; x < 24; x++) {
				gs4.Cells[size_t(gs4.Pack(x, y))].Family = GREEN;
			}
		}
		SimpleRng rs4(0x4444u ^ SALT);
		Result const r_s4 = Lay(gs4, 0x4444u, rs4);
		Check(!r_s4.Cells.empty() && Verify_Symmetry(gs4, r_s4) && Verify_Connections(gs4, r_s4),
			"4-way map preserves exact piece symmetry even across asymmetric ground");
	}

	std::printf("%s\n", Failures == 0 ? "rmgpaths: all checks passed" : "rmgpaths: FAILURES");
	return Failures == 0 ? 0 : 1;
}
