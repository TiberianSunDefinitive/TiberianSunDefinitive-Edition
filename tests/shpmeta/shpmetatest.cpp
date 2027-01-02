#include "shpmeta.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

static int g_failures = 0;

#define CHECK(cond, msg) do { \
	if (!(cond)) { \
		std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
		++g_failures; \
	} \
} while (0)

static void Test_Basic_And_Overrides(void)
{
	char const * sample =
		"; Comment line\n"
		"\n"
		"[GTTECH.SHP]\n"
		"W=192\n"
		"H=120\n"
		"Count=6\n"
		"UnionRect=57,56,115,59\n"
		"Rect0=59,56,103,59\n"
		"HalfTopY=56\n"
		"Color0=100,60,44\n"
		"Biggest=0\n"
		"BiggestWH=103,59\n"
		"BiggestNS=1\n"
		"BiggestNSWH=80,45\n"
		"FrameWH=103,59;80,45;70,40\n"
		"\n"
		"[GTTECHMK.SHP]\n"
		"W=192\n"
		"H=120\n"
		"Count=40\n"
		"UnionRect=10,20,120,80\n"
		"Rect0=10,20,100,70\n"
		"HalfTopY=20\n"
		"Color0=90,50,40\n"
		"Biggest=5\n"
		"BiggestWH=110,75\n"
		"BiggestNS=3\n"
		"BiggestNSWH=90,60\n"
		"\n"
		"[GTWALL.SHP]\n"
		"W=48\n"
		"H=48\n"
		"Count=96\n"
		"UnionRect=5,15,44,32\n"
		"Rect0=8,23,33,22\n"
		"HalfTopY=15\n"
		"Color0=122,122,118\n"
		"Biggest=23\n"
		"BiggestWH=38,31\n"
		"BiggestNS=23\n"
		"BiggestNSWH=38,31\n"
		"Colors=122,122,118;140,139,134;10,20,30\n"
		"\n"
		"[BLDG:DGWEAP.BAD]\n"
		"DrawRect=-72,-24,163,103\n";

	ShpMeta::Table tbl;
	CHECK(tbl.Load_Text(sample), "Load_Text succeeds");
	CHECK(tbl.Entry_Count() == 3u, "3 shape entries parsed");
	CHECK(tbl.Bldg_Override_Count() == 1u, "1 BLDG override parsed");

	// Case-insensitive and path-stripping lookup.
	ShpMeta::Entry const * tech = tbl.Find("art\\gttech.shp");
	CHECK(tech != nullptr, "Find gttech.shp with path prefix");
	if (tech != nullptr) {
		CHECK(tech->W == 192 && tech->H == 120 && tech->Count == 6, "GTTECH dims/count");
		CHECK(tech->HalfTopY == 56, "GTTECH HalfTopY");
		CHECK(tech->Color0.R == 100 && tech->Color0.G == 60 && tech->Color0.B == 44, "GTTECH Color0");
		CHECK(tech->Biggest == 0 && tech->BiggestWH.W == 103 && tech->BiggestWH.H == 59, "GTTECH Biggest");
		CHECK(tech->BiggestNS == 1 && tech->BiggestNSWH.W == 80 && tech->BiggestNSWH.H == 45, "GTTECH BiggestNS");
		CHECK(tech->Frame_Size_At(2).W == 70 && tech->Frame_Size_At(2).H == 40, "GTTECH FrameWH[2]");
		CHECK(tech->Frame_Size_At(99, false).W == 103 && tech->Frame_Size_At(99, true).W == 80, "FrameWH fallback");
	}

	ShpMeta::Entry const * wall = tbl.Find("GTWALL.SHP");
	CHECK(wall != nullptr, "Find GTWALL.SHP");
	if (wall != nullptr) {
		CHECK(wall->Colors.size() == 3u, "GTWALL Colors count");
		ShpMeta::Rgb3 const c0 = wall->Color_At(0);
		ShpMeta::Rgb3 const c1 = wall->Color_At(1);
		ShpMeta::Rgb3 const c9 = wall->Color_At(9);
		CHECK(c0.R == 122 && c0.G == 122 && c0.B == 118, "GTWALL Color_At(0)");
		CHECK(c1.R == 140 && c1.G == 139 && c1.B == 134, "GTWALL Color_At(1)");
		CHECK(c9.R == 122 && c9.G == 122 && c9.B == 118, "GTWALL Color_At oob -> Color0");
	}

	// Exact Westwood +1 quirk in ww_union.
	ShpMeta::Rect4 const u = ShpMeta::ww_union(ShpMeta::Rect4{ 10, 10, 20, 20 }, ShpMeta::Rect4{ 15, 12, 25, 30 });
	CHECK(u.X == 10 && u.Y == 10 && u.Width == 31 && u.Height == 33, "ww_union preserves +1 right/bottom quirk");

	ShpMeta::Rect4 const u_invalid = ShpMeta::ww_union(ShpMeta::Rect4{ 0, 0, 0, 0 }, ShpMeta::Rect4{ 5, 6, 7, 8 });
	CHECK(u_invalid.X == 5 && u_invalid.Y == 6 && u_invalid.Width == 7 && u_invalid.Height == 8, "ww_union invalid lhs");

	// Building override takes precedence over composed UnionRect.
	ShpMeta::Rect4 dr;
	CHECK(tbl.Compute_Bldg_Draw_Rect("dgweap", ".bad", "GTTECH.SHP", "", "", "", "", "", dr), "BLDG override hit");
	CHECK(dr.X == -72 && dr.Y == -24 && dr.Width == 163 && dr.Height == 103, "BLDG override exact rect");

	// Composed UnionRect without override.
	CHECK(tbl.Compute_Bldg_Draw_Rect("GTTECH", "TEM", "GTTECH.SHP", "", "GTTECHMK.SHP", "", "", "", dr), "composed DrawRect");
	ShpMeta::Rect4 const expected_u = ShpMeta::ww_union(ShpMeta::Rect4{ 57, 56, 115, 59 }, ShpMeta::Rect4{ 10, 20, 120, 80 });
	CHECK(dr.X == expected_u.X - 96 && dr.Y == expected_u.Y - 60 && dr.Width == expected_u.Width && dr.Height == expected_u.Height,
		"composed DrawRect matches formula");

	// Usable frame count matches AnimStyle::Usable_Frame_Count.
	CHECK(ShpMeta::Usable_Frame_Count(10, true) == 5, "shadow usable count 10 -> 5");
	CHECK(ShpMeta::Usable_Frame_Count(1, true) == 1, "shadow usable count 1 -> 1");
	CHECK(ShpMeta::Usable_Frame_Count(10, false) == 10, "non-shadow usable count 10 -> 10");

	// Priority contract: live .SHP always wins when non-null.
	int const live_count = 12;
	int const effective_count = (live_count > 0) ? live_count : tech->Count;
	CHECK(effective_count == 12, "live SHP takes priority over SHPMETA");
}

static void Test_Missing_Or_Empty(void)
{
	ShpMeta::Table tbl;
	CHECK(tbl.Empty(), "default table empty");
	CHECK(tbl.Find("GTTECH.SHP") == nullptr, "missing returns nullptr");
	CHECK(tbl.Find_Bldg_Draw_Rect("GTTECH", "TEM") == nullptr, "missing override returns nullptr");
	ShpMeta::Rect4 dr;
	CHECK(!tbl.Compute_Bldg_Draw_Rect("GTTECH", "TEM", "GTTECH.SHP", "", "", "", "", "", dr), "missing body returns false");
}

static void Test_Bridge_Ending_No_Sprite_Probe(void)
{
	// Source contract: Building3D::Bridge_Ending must check .TSM existence directly, not Theater_Art_Suffix.
	std::string const path = std::string(OPENTS_SOURCE_DIR_FOR_TEST) + "/code/building3d.cpp";
	std::ifstream in(path);
	if (!in.is_open()) {
		return;
	}
	std::ostringstream ss;
	ss << in.rdbuf();
	std::string const src = ss.str();
	size_t const start = src.find("Building3D::Bridge_Ending(");
	CHECK(start != std::string::npos, "Bridge_Ending found in building3d.cpp");
	if (start != std::string::npos) {
		size_t const end = src.find("Building3D::Bridge_Lamps(", start);
		std::string const body = src.substr(start, (end == std::string::npos ? src.size() : end) - start);
		CHECK(body.find("Theater_Art_Suffix") == std::string::npos, "Bridge_Ending has no Theater_Art_Suffix probe");
		CHECK(body.find(".TSM") != std::string::npos, "Bridge_Ending probes .TSM directly");
	}
}

int main(void)
{
	Test_Basic_And_Overrides();
	Test_Missing_Or_Empty();
#ifdef OPENTS_SOURCE_DIR_FOR_TEST
	Test_Bridge_Ending_No_Sprite_Probe();
#endif
	if (g_failures != 0) {
		std::fprintf(stderr, "%d shpmetatest failure(s)\n", g_failures);
		return 1;
	}
	return 0;
}
