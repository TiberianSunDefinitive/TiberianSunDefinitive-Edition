/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies random-map bridge repair hut placement invariants:
// - repair huts are excluded from town/settlement/compound dressing pools
// - a hut site must sit within the 5x5 repair reach of an intact, destroyable low-bridge span
// - abutment-only spans, wiped abutment lanes, cliff height mismatches, distance-3 sites, and
//   sites straddling two separate bridges are rejected
// - mapgen.cpp excludes CABHUT from Generate_Rural_Buildings and preserves bridge overlays

#include "rmghut.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool ok, char const * desc)
{
	std::printf("%-72s %s\n", desc, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

struct CellInfo
{
	OverlayType Overlay = OVERLAY_NONE;
	int Height = 4;
};

struct Grid
{
	int W = 24;
	int H = 24;
	std::vector<CellInfo> Cells;

	explicit Grid(int w = 24, int h = 24) : W(w), H(h), Cells(static_cast<std::size_t>(w * h)) {}

	bool In_Bounds(int x, int y) const
	{
		return(x >= 0 && x < W && y >= 0 && y < H);
	}

	CellInfo & At(int x, int y)
	{
		return(Cells[static_cast<std::size_t>(y * W + x)]);
	}

	CellInfo const & At(int x, int y) const
	{
		return(Cells[static_cast<std::size_t>(y * W + x)]);
	}

	void Stamp_Bridge(LowBridge::Box const & b, LowBridgeFamily family, bool ew)
	{
		if (ew) {
			for (int y = b.Y; y < b.Y + b.Height; y++) {
				for (int x = b.X; x < b.X + b.Width; x++) {
					int const pid = (x == b.X) ? 21 : (x == b.X + b.Width - 1) ? 19 : (1 + (x % 4));
					At(x, y).Overlay = Low_Bridge_Piece_Overlay(family, pid);
				}
			}
		} else {
			for (int y = b.Y; y < b.Y + b.Height; y++) {
				for (int x = b.X; x < b.X + b.Width; x++) {
					int const pid = (y == b.Y) ? 23 : (y == b.Y + b.Height - 1) ? 25 : (10 + (y % 4));
					At(x, y).Overlay = Low_Bridge_Piece_Overlay(family, pid);
				}
			}
		}
	}

	bool Linked(int hx, int hy, LowBridge::Box const * target = nullptr, int max_h_diff = 0) const
	{
		if (!In_Bounds(hx, hy)) {
			return(false);
		}
		return(RMGHut::Linked_To_Destroyable_Low_Bridge(
			hx, hy, At(hx, hy).Height,
			[&](int px, int py) { return(In_Bounds(px, py)); },
			[&](int px, int py) { return(At(px, py).Overlay); },
			[&](int px, int py) { return(At(px, py).Height); },
			target,
			max_h_diff));
	}
};

void Test_Dressing_Filter()
{
	Check(RMGHut::Allowed_In_Town_Dressing(false, false), "ordinary civilian building allowed in town dressing");
	Check(!RMGHut::Allowed_In_Town_Dressing(true, false), "bridge repair hut excluded from town dressing");
	Check(!RMGHut::Allowed_In_Town_Dressing(false, true), "tech structure excluded from town dressing");
	Check(!RMGHut::Allowed_In_Town_Dressing(true, true), "hut with tech flags excluded from town dressing");
}

void Test_Wide_And_Narrow_Linkage()
{
	// Wide 3-lane EW bridge: x = 8..12 (width 5 >= 3), y = 10..12 (height 3).
	Grid g(24, 24);
	LowBridge::Box const wide_ew{8, 10, 5, 3};
	g.Stamp_Bridge(wide_ew, LowBridgeFamily::Wide, true);

	Check(!g.Linked(3, 3, &wide_ew), "open-ground town site with no nearby bridge rejected");
	Check(!g.Linked(8, 10, &wide_ew), "cell on the bridge deck itself rejected");
	Check(g.Linked(8, 9, &wide_ew), "adjacent bank cell (y = b.Y - 1) linked to wide EW bridge");
	Check(g.Linked(7, 8, &wide_ew), "2-cell diagonal bank cell (x = b.X - 1, y = b.Y - 2) linked");
	Check(g.Linked(8, 14, &wide_ew), "2-cell south bank cell (y = b.Y + 4) linked");
	Check(!g.Linked(8, 15, &wide_ew), "old +1 fallback overflow cell (y = b.Y + 5, dist 3) rejected");
	Check(g.Linked(13, 14, &wide_ew), "east fallback cell within 2 cells (x = b.X + W, y = b.Y + 4) linked");
	Check(!g.Linked(15, 11, &wide_ew), "cell 3 steps east of bridge end rejected");

	// Cliff plateau right beside the abutment: rejected at placement (max_h_diff = 0).
	g.At(8, 9).Height = 8;
	Check(!g.Linked(8, 9, &wide_ew, 0), "hut cell on cliff top above bridge bank rejected");
	g.At(8, 9).Height = 4;

	// Wiped abutment lane (simulating unguarded adjacent Overlay = OVERLAY_NONE): rejected.
	g.At(8, 10).Overlay = OVERLAY_NONE;
	Check(!g.Linked(8, 9, &wide_ew), "bridge with wiped abutment lane rejected");
	g.At(8, 10).Overlay = OVERLAY_LOWBRIDGE_21;
	Check(g.Linked(8, 9, &wide_ew), "restored 3-lane abutment accepted again");

	// Wide 3-lane NS bridge: x = 10..12 (width 3), y = 6..10 (height 5).
	Grid g_ns(24, 24);
	LowBridge::Box const wide_ns{10, 6, 3, 5};
	g_ns.Stamp_Bridge(wide_ns, LowBridgeFamily::Wide, false);
	Check(g_ns.Linked(14, 6, &wide_ns), "2-cell east bank cell (x = b.X + 4) linked to wide NS bridge");
	Check(!g_ns.Linked(15, 6, &wide_ns), "old +1 fallback overflow cell (x = b.X + 5, dist 3) rejected");

	// Narrow 2-lane EW bridge: x = 6..9 (width 4 >= 3), y = 12..13 (height 2).
	Grid gn(24, 24);
	LowBridge::Box const narrow_ew{6, 12, 4, 2};
	gn.Stamp_Bridge(narrow_ew, LowBridgeFamily::Narrow, true);
	Check(gn.Linked(5, 11, &narrow_ew), "bank cell beside narrow 2-lane EW bridge linked");
	Check(gn.Linked(4, 15, &narrow_ew), "2-cell corner cell (4, 15) within 5x5 of (6, 13) linked");
	Check(!gn.Linked(4, 16, &narrow_ew), "cell 3 steps south of narrow bridge rejected");

	// 1-lane NS bridge: x = 12 (width 1), y = 6..10 (height 5).
	Grid go(24, 24);
	LowBridge::Box const single_ns{12, 6, 1, 5};
	go.Stamp_Bridge(single_ns, LowBridgeFamily::Single, false);
	Check(go.Linked(14, 7, &single_ns) && go.Linked(10, 7, &single_ns), "bank cells two steps either side of a 1-lane NS bridge linked");
	Check(!go.Linked(15, 7, &single_ns), "cell 3 steps east of a 1-lane bridge rejected");
}

void Test_Non_Destroyable_And_Ambiguous_Spans()
{
	// Abutment-only 2-cell bridge (pieces 21 and 19 only, no middle water deck): not destroyable.
	Grid g_short(24, 24);
	LowBridge::Box const abut_only{10, 10, 2, 3};
	g_short.Stamp_Bridge(abut_only, LowBridgeFamily::Wide, true);
	Check(!g_short.Linked(10, 9, &abut_only), "abutment-only 2-cell bridge (no destroyable middle deck) rejected");

	// Two separate destroyable bridges both visible inside one 5x5 repair window: rejected as ambiguous.
	Grid g_two(24, 24);
	LowBridge::Box const b1{4, 8, 4, 2};
	LowBridge::Box const b2{4, 12, 4, 2};
	g_two.Stamp_Bridge(b1, LowBridgeFamily::Narrow, true);
	g_two.Stamp_Bridge(b2, LowBridgeFamily::Narrow, true);
	Check(!g_two.Linked(5, 10, &b1), "site touching a second bridge in its 5x5 window rejected for target b1");
	Check(!g_two.Linked(5, 10, nullptr), "site straddling two separate bridges in 5x5 rejected in audit");
	Check(g_two.Linked(5, 7, &b1), "outer bank cell seeing only b1 accepted");
}

void Test_Source_Contracts()
{
	std::filesystem::path const mapgen_path = std::filesystem::path(OPENTS_SOURCE_DIR) / "code" / "mapgen.cpp";
	std::ifstream in(mapgen_path, std::ios::binary);
	std::ostringstream ss;
	ss << in.rdbuf();
	std::string const src = ss.str();

	std::size_t const rural_pos = src.find("void MapGeneratorClass::Generate_Rural_Buildings(");
	std::size_t const rural_end = (rural_pos != std::string::npos)
		? src.find("void MapGeneratorClass::Generate_Rural_Units(", rural_pos)
		: std::string::npos;
	std::string const rural_fn = (rural_pos != std::string::npos && rural_end != std::string::npos)
		? src.substr(rural_pos, rural_end - rural_pos)
		: std::string();

	Check(!rural_fn.empty() && rural_fn.find("\"CABHUT\"") == std::string::npos,
		"Generate_Rural_Buildings pool no longer lists CABHUT");
	Check(!rural_fn.empty() && rural_fn.find("Allowed_In_Town_Dressing") != std::string::npos,
		"Generate_Rural_Buildings filters IsBridgeRepairHut via Allowed_In_Town_Dressing");
	Check(src.find("Can_Place_Linked_Bridge_Hut") != std::string::npos,
		"mapgen.cpp gates bridge hut placement on Can_Place_Linked_Bridge_Hut");
}

} // namespace

int main()
{
	Test_Dressing_Filter();
	Test_Wide_And_Narrow_Linkage();
	Test_Non_Destroyable_And_Ambiguous_Spans();
	Test_Source_Contracts();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
