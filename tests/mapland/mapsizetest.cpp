// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "shellmapsize.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

int Passed = 0;
int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (ok) {
		++Passed;
	} else {
		++Failed;
		std::printf("FAIL: %s\n", msg);
	}
}

std::string Get_Env(char const * name)
{
#ifdef _MSC_VER
	char * buf = nullptr;
	std::size_t len = 0;
	if (_dupenv_s(&buf, &len, name) != 0 || buf == nullptr) return {};
	std::string out(buf);
	std::free(buf);
	return out;
#else
	char const * val = std::getenv(name);
	return val != nullptr ? std::string(val) : std::string();
#endif
}

bool Read_File_Bytes(std::filesystem::path const & path, std::string & out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	f.seekg(0, std::ios::end);
	auto const sz = f.tellg();
	if (sz < 0) return false;
	out.resize(static_cast<std::size_t>(sz));
	f.seekg(0, std::ios::beg);
	if (sz > 0) f.read(out.data(), sz);
	return static_cast<bool>(f);
}

// Converts a ResizeReport from MapLand::Resize into OutsideCounts for exact parity checks.
MapSize::OutsideCounts Counts_From_Report(MapLand::ResizeReport const & rep)
{
	MapSize::OutsideCounts out;
	out.Overlays = rep.CutOverlays;
	for (MapLand::DroppedItem const & item : rep.Dropped) {
		if (item.Section == "Units" || item.Section == "Infantry" || item.Section == "Aircraft") ++out.MapUnits;
		else if (item.Section == "Structures") ++out.Buildings;
		else if (item.Section == "Waypoints") ++out.Waypoints;
		else if (item.Section == "Tubes") ++out.Tunnels;
		else if (item.Section == "Terrain") ++out.Terrain;
		else if (item.Section == "CellTags") ++out.CellTags;
		else if (item.Section == "Smudge") ++out.Smudges;
		else if (item.Section == "Actions") ++out.Triggers;
		else if (item.Key.size() == 3 && item.Key[0] >= '0' && item.Key[0] <= '9'
			&& item.Key[1] >= '0' && item.Key[1] <= '9' && item.Key[2] >= '0' && item.Key[2] <= '9') {
			++out.BaseNodes;
		} else {
			++out.Triggers;
		}
	}
	return out;
}

void Test_Validation_And_Limits()
{
	// Minimum valid map: 14 x 18 with (2, 2, 10, 10).
	MapSize::Draft d;
	d.OldWidth = 14;
	d.OldHeight = 18;
	d.OldLocal = MapSize::Full_Local_Size(14, 18);
	d.Local = d.OldLocal;
	Check(d.OldLocal == MapLand::Rect{2, 2, 10, 10}, "Full_Local_Size on 14x18 is 2,2,10,10");

	MapSize::Validation v = MapSize::Validate(d);
	Check(v.Ok, "14x18 with 2,2,10,10 is valid");
	Check(v.EffectiveLocal == MapLand::Rect{2, 2, 10, 10}, "Clip_Local_Size keeps 2,2,10,10");

	// One column too small.
	d.Left = -1;
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.WidthError.empty(), "Width 13 rejected at width field");

	// One row too small.
	d.Left = 0;
	d.Bottom = -1;
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.HeightError.empty(), "Height 17 rejected at height field");

	// Upper engine limit: W + H <= 999.
	d = {};
	d.OldWidth = 500;
	d.OldHeight = 499;
	d.OldLocal = MapSize::Full_Local_Size(500, 499);
	d.Local = d.OldLocal;
	v = MapSize::Validate(d);
	Check(v.Ok, "500 + 499 = 999 is valid");

	d.Right = 1;
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.SumError.empty(), "501 + 499 = 1000 rejected with sum error");

	// Extreme valid aspect ratios at sum 999.
	d = {};
	d.OldWidth = 14;
	d.OldHeight = 985;
	d.OldLocal = MapSize::Full_Local_Size(14, 985);
	d.Local = d.OldLocal;
	Check(MapSize::Validate(d).Ok, "14x985 (sum 999) is valid");

	d = {};
	d.OldWidth = 981;
	d.OldHeight = 18;
	d.OldLocal = MapSize::Full_Local_Size(981, 18);
	d.Local = d.OldLocal;
	Check(MapSize::Validate(d).Ok, "981x18 (sum 999) is valid");

	// Stock map with bottom margin 5 (1ice6.map style) stays valid; engine clips bottom margin to 6.
	d = {};
	d.OldWidth = 198;
	d.OldHeight = 99;
	d.OldLocal = {3, 4, 95, 90};
	d.Local = d.OldLocal;
	v = MapSize::Validate(d);
	Check(v.Ok, "Bottom margin 5 with >= 10 playable rows is valid");
	Check(v.EffectiveLocal == MapLand::Rect{3, 4, 95, 89}, "EffectiveLocal clips bottom margin to 6");

	// LocalSize leaving fewer than 10 playable columns after right margin 2.
	d = {};
	d.OldWidth = 40;
	d.OldHeight = 40;
	d.OldLocal = {2, 2, 36, 32};
	d.Local = {29, 2, 11, 32};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalXError.empty(), "Local X leaving 9 playable columns rejected at X field");

	// LocalSize leaving fewer than 10 playable rows after bottom margin 6.
	d.Local = {2, 25, 36, 15};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalYError.empty(), "Local Y leaving 9 playable rows rejected at Y field");

	// LocalSize overhanging right/bottom edges.
	d.Local = {2, 2, 45, 32};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalWError.empty(), "Local Width past right edge rejected at Width field");

	d.Local = {2, 2, 36, 45};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalHError.empty(), "Local Height past bottom edge rejected at Height field");

	// LocalSize too small directly.
	d.Local = {2, 2, 9, 32};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalWError.empty(), "Local Width < 10 rejected");

	d.Local = {2, 2, 36, 9};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalHError.empty(), "Local Height < 10 rejected");

	// Negative Local X/Y rejected.
	d.Local = {-1, 2, 20, 20};
	v = MapSize::Validate(d);
	Check(!v.Ok && !v.LocalXError.empty(), "Negative Local X rejected");
}

void Test_Default_Local_Tracking()
{
	MapSize::Draft d;
	d.OldWidth = 60;
	d.OldHeight = 60;
	d.OldLocal = {10, 8, 40, 40};
	d.Local = d.OldLocal;

	d.Left = 5;
	d.Top = 3;
	MapSize::Sync_Default_Local(d);
	Check(d.Local == MapLand::Rect{15, 11, 40, 40}, "Default local shifts by (Left, Top)");

	// Returning deltas to 0 restores OldLocal verbatim.
	d.Left = 0;
	d.Top = 0;
	MapSize::Sync_Default_Local(d);
	Check(d.Local == d.OldLocal && !d.Has_Changes(), "Zero deltas restore OldLocal and Has_Changes is false");

	// Shrinking clamps Local inside new bounds.
	d.Right = -20;
	MapSize::Sync_Default_Local(d);
	Check(d.Local == MapLand::Rect{10, 8, 30, 40}, "Shrinking right clamps Local width to new map");

	// Fit_Local_To_Map sets full playable local area and locks LocalEdited.
	MapSize::Fit_Local_To_Map(d);
	Check(d.Local == MapLand::Rect{2, 2, 36, 52} && d.LocalEdited, "Fit_Local_To_Map sets 2,2,W-4,H-8 and LocalEdited");

	// Further side edits keep custom Local once LocalEdited is true.
	d.Bottom = 10;
	MapSize::Sync_Default_Local(d);
	Check(d.Local == MapLand::Rect{2, 2, 36, 52}, "Custom Local is preserved when LocalEdited is true");
}

void Test_Count_Outside_And_Resize_Parity()
{
	MapLand::Land land;
	Check(land.Create(40, 40, "TEMPERATE", 0, 0), "Create 40x40 test map");
	land.Set_Local_Size({2, 2, 36, 32});

	// Place overlays near left/top/right/bottom corners of the diamond.
	// In 40x40: valid cells have x+y > 40, x-y < 40, y-x < 40, x+y <= 120.
	// Near left corner (x-y ~ -39): (10, 45) -> x+y=55, y-x=35.
	// Near right corner (x-y ~ +39): (45, 10) -> x+y=55, x-y=35.
	// Near top corner (x+y ~ 41): (22, 21) -> x+y=43.
	// Near bottom corner (x+y ~ 120): (58, 59) -> x+y=117.
	// Center: (40, 40) -> x+y=80, x-y=0.
	auto set_ov = [&](int x, int y) {
		MapLand::Cell c;
		c.Tile = 0;
		c.Present = true;
		c.Overlay = 24;
		c.OverlayData = 1;
		Check(land.Set(x, y, c), "Set overlay in bounds");
	};
	set_ov(10, 45);
	set_ov(45, 10);
	set_ov(22, 21);
	set_ov(58, 59);
	set_ov(40, 40);

	// One tube near left edge (will be cut) and one in center (stays).
	land.Tubes().push_back(MapLand::Tube{{10, 45}, 2, {12, 45}, {2, 2}});
	land.Tubes().push_back(MapLand::Tube{{40, 40}, 2, {42, 40}, {2, 2}});

	MapText::Document doc;
	doc.Set("Basic", "Name", "SizeTest");
	doc.Set("Basic", "NewINIFormat", "4");
	doc.Set("Houses", "0", "GDI");
	doc.Set("GDI", "NodeCount", "2");
	doc.Set("GDI", "000", "GAPOWR,10,45");
	doc.Set("GDI", "001", "GAPOWR,40,40");
	doc.Set("Units", "0", "GDI,MMCH,256,10,45,0,Guard,None,0,0,0,-1,0,0");
	doc.Set("Units", "1", "GDI,MMCH,256,40,40,0,Guard,None,0,0,0,0,0,0");
	doc.Set("Infantry", "0", "GDI,E1,256,10,45,0,Guard,0,None,0,0,0,0");
	doc.Set("Aircraft", "0", "GDI,ORCA,256,45,10,0,Guard,None,0,0,0");
	doc.Set("Structures", "0", "GDI,GAPOWR,256,10,45,0,None,1,0,0,0,0,0");
	doc.Set("Structures", "1", "GDI,GAPOWR,256,40,40,0,None,1,0,0,0,0,0");
	doc.Set("Waypoints", "0", "45010");	// (10, 45)
	doc.Set("Waypoints", "1", "40040");	// (40, 40)
	doc.Set("CellTags", "45010", "01000000");
	doc.Set("CellTags", "40040", "01000000");
	doc.Set("Terrain", "45010", "TREE01");
	doc.Set("Terrain", "40040", "TREE01");
	doc.Set("Smudge", "0", "CRATER01,10,45,0");
	doc.Set("Smudge", "1", "CRATER01,40,40,0");
	doc.Set("Actions", "01000000", "1,40,0,0,0,0,5,5,0");
	doc.Set("ScriptTypes", "0", "01000001");
	doc.Set("01000001", "0", "4,45010");
	doc.Set("01000001", "1", "4,40040");
	land.Write(doc, MapLand::WriteOptions::All());

	// Re-read clean baseline.
	std::string err;
	MapLand::Land base;
	Check(base.Read(doc, err), "Re-read populated test map");

	std::vector<MapLand::Place> placed = {{10, 45}, {40, 40}};

	// 1. No-op and expansion drop nothing.
	MapSize::Draft d = MapSize::Draft::From_Land(base);
	Check(!MapSize::Count_Outside(base, doc, d, placed).Any(), "No-op reports 0 outside");
	d.Left = 5; d.Right = 5; d.Top = 5; d.Bottom = 5;
	Check(!MapSize::Count_Outside(base, doc, d, placed).Any(), "Expansion reports 0 outside");

	// 2. Cut left by 10: everything at (10,45) and Action 40 [0..5] leaves the map.
	d = MapSize::Draft::From_Land(base);
	d.Left = -10;
	MapSize::Sync_Default_Local(d);
	MapSize::OutsideCounts preview = MapSize::Count_Outside(base, doc, d, placed);
	Check(preview.MapUnits == 2, "Cut left previews 2 map units (1 unit + 1 infantry)");
	Check(preview.PlacedUnits == 1, "Cut left previews 1 placed unit");
	Check(preview.Units() == 3, "Total units is 3 (2 map + 1 placed)");
	Check(preview.Buildings == 1, "Cut left previews 1 building");
	Check(preview.Waypoints == 1, "Cut left previews 1 waypoint");
	Check(preview.Tunnels == 1, "Cut left previews 1 tunnel");
	Check(preview.Terrain == 1, "Cut left previews 1 tree/rock");
	Check(preview.Overlays == 1, "Cut left previews 1 overlay");
	Check(preview.CellTags == 1, "Cut left previews 1 cell tag");
	Check(preview.Smudges == 1, "Cut left previews 1 smudge");
	Check(preview.BaseNodes == 1, "Cut left previews 1 base node");
	Check(preview.Triggers == 2, "Cut left previews 2 trigger/script targets (Action 40 + MoveCell)");

	// Compare preview against actual MapLand::Resize!
	MapText::Document doc_copy = doc;
	MapLand::Land land_copy = base;
	MapLand::ResizeReport rep = land_copy.Resize(doc_copy, MapLand::ResizeSpec{-10, 0, 0, 0});
	Check(rep.Ok, "Actual Resize succeeds");
	MapSize::OutsideCounts actual = Counts_From_Report(rep);
	actual.PlacedUnits = preview.PlacedUnits;
	Check(preview == actual, "Preview counts match MapLand::Resize exactly across all kinds");

	// Formatting check (plain English, singular/plural).
	std::string summary = MapSize::Format_Outside_Summary(preview);
	Check(summary.find("3 units (1 placed)") != std::string::npos, "Summary shows map + placed units");
	Check(summary.find("1 building") != std::string::npos, "Summary shows singular building");
	Check(summary.find("2 script targets") != std::string::npos, "Summary shows plural script targets");
	Check(summary.find("LocalSize") == std::string::npos && summary.find("IsoMapPack") == std::string::npos, "No internal names in summary");

	// 3. Cut right by 10: drops aircraft and overlay at (45,10).
	d = MapSize::Draft::From_Land(base);
	d.Right = -10;
	MapSize::OutsideCounts pr_r = MapSize::Count_Outside(base, doc, d, placed);
	MapText::Document doc_r = doc;
	MapLand::Land land_r = base;
	MapLand::ResizeReport rep_r = land_r.Resize(doc_r, MapLand::ResizeSpec{0, -10, 0, 0});
	Check(rep_r.Ok && pr_r == Counts_From_Report(rep_r), "Cut right preview matches Resize exactly");
	Check(pr_r.MapUnits == 1 && pr_r.Overlays == 1 && pr_r.PlacedUnits == 0, "Cut right drops only aircraft + right overlay");

	// 4. Cut top and bottom by 6 each: drops top (22,21) and bottom (58,59) overlays.
	d = MapSize::Draft::From_Land(base);
	d.Top = -6;
	d.Bottom = -6;
	MapSize::OutsideCounts pr_tb = MapSize::Count_Outside(base, doc, d, placed);
	MapText::Document doc_tb = doc;
	MapLand::Land land_tb = base;
	MapLand::ResizeReport rep_tb = land_tb.Resize(doc_tb, MapLand::ResizeSpec{0, 0, -6, -6});
	Check(rep_tb.Ok && pr_tb == Counts_From_Report(rep_tb), "Cut top+bottom preview matches Resize exactly");
	Check(pr_tb.Overlays == 2, "Cut top+bottom drops 2 overlays");
}

void Test_Lepton_Shift_And_Plan_Geometry()
{
	// Infantry standing at sub-cell spot offset (+64, +192) inside cell (20, 30).
	int lx = 20 * 256 + 64;
	int ly = 30 * 256 + 192;
	Check(MapSize::Cell_Of_Leptons(lx, ly) == MapLand::Place{20, 30}, "Cell_Of_Leptons extracts cell");

	// Resize 40x40 -> +5 left, +3 top => shift (+8, +3), new size 45x43.
	bool ok = MapSize::Shift_Lepton_Pos(45, 43, 8, 3, lx, ly);
	Check(ok && lx == 28 * 256 + 64 && ly == 33 * 256 + 192, "Shift_Lepton_Pos moves cell and preserves sub-cell offset");

	// Undo shift (-8, -3) back to 40x40 restores exact position.
	ok = MapSize::Shift_Lepton_Pos(40, 40, -8, -3, lx, ly);
	Check(ok && lx == 20 * 256 + 64 && ly == 30 * 256 + 192, "Undo Shift_Lepton_Pos restores exact lepton position");

	// Unit shifted off-map returns false and leaves coordinates intact.
	int ox = 10 * 256 + 128;
	int oy = 45 * 256 + 128;
	ok = MapSize::Shift_Lepton_Pos(30, 40, -10, 0, ox, oy);
	Check(!ok && ox == 10 * 256 + 128 && oy == 45 * 256 + 128, "Out-of-map unit returns false without mutating");

	// Plan geometry stays strictly inside target box for no-op, expand, shrink, mixed, invalid.
	auto in_box = [](MapSize::PlanRect const & r, float bx, float by, float bw, float bh) {
		return r.Valid() && r.X >= bx - 0.01f && r.Y >= by - 0.01f
			&& r.X + r.W <= bx + bw + 0.01f && r.Y + r.H <= by + bh + 0.01f;
	};
	MapSize::Draft d;
	d.OldWidth = 80;
	d.OldHeight = 60;
	d.OldLocal = {2, 2, 76, 52};
	d.Local = d.OldLocal;

	MapSize::PlanLayout p0 = MapSize::Compute_Plan(d, 100.0f, 50.0f, 600.0f, 400.0f);
	Check(p0.Valid && !p0.HasCut && !p0.HasAdded, "No-op plan has neither cut nor added");
	Check(in_box(p0.Old, 100.0f, 50.0f, 600.0f, 400.0f) && in_box(p0.New, 100.0f, 50.0f, 600.0f, 400.0f), "No-op rects fit box");
	Check(std::fabs(p0.Old.X - p0.New.X) < 0.01f && std::fabs(p0.Old.W - p0.New.W) < 0.01f, "No-op Old == New");

	d.Left = 20; d.Right = -10; d.Top = -15; d.Bottom = 25;
	MapSize::Sync_Default_Local(d);
	MapSize::PlanLayout pm = MapSize::Compute_Plan(d, 100.0f, 50.0f, 600.0f, 400.0f);
	Check(pm.Valid && pm.HasCut && pm.HasAdded, "Mixed plan flags both cut and added");
	Check(in_box(pm.Old, 100.0f, 50.0f, 600.0f, 400.0f), "Mixed Old fits box");
	Check(in_box(pm.New, 100.0f, 50.0f, 600.0f, 400.0f), "Mixed New fits box");
	Check(in_box(pm.Overlap, 100.0f, 50.0f, 600.0f, 400.0f), "Mixed Overlap fits box");
	Check(in_box(pm.Visible, 100.0f, 50.0f, 600.0f, 400.0f), "Mixed Visible fits box");

	d.Left = -200;
	MapSize::PlanLayout bad = MapSize::Compute_Plan(d, 100.0f, 50.0f, 600.0f, 400.0f);
	Check(!bad.Valid, "Negative new width gives invalid plan without crash");
}

void Test_Apply_And_Undo_RoundTrip()
{
	MapLand::Land land;
	Check(land.Create(40, 40, "TEMPERATE", 0, 0), "Create 40x40 map for Apply");
	land.Set_Local_Size({2, 2, 36, 32});
	MapText::Document doc;
	doc.Set("Basic", "Name", "ApplyTest");
	doc.Set("Basic", "NewINIFormat", "4");
	doc.Set("Map", "Level", "4");
	doc.Set("Waypoints", "0", "45010");
	land.Write(doc, MapLand::WriteOptions::All());
	std::string const original_bytes = doc.Bytes();
	std::string const original_iso = doc.Entries("IsoMapPack5").empty() ? "" : doc.Entries("IsoMapPack5").front().Value;

	// 1. LocalSize-only change leaves IsoMapPack5 verbatim.
	MapSize::Draft d = MapSize::Draft::From_Land(land);
	d.Local = {4, 4, 30, 26};
	d.LocalEdited = true;
	std::string err;
	Check(MapSize::Apply(doc, d, err) && err.empty(), "Apply LocalSize-only change succeeds");
	Check(doc.Get("Map", "LocalSize").value_or("") == "4,4,30,26", "LocalSize updated in doc");
	Check(doc.Get("Map", "Size").value_or("") == "0,0,40,40", "Size untouched");
	Check(!doc.Entries("IsoMapPack5").empty() && doc.Entries("IsoMapPack5").front().Value == original_iso,
		"IsoMapPack5 bytes untouched on LocalSize-only change");

	// 2. Resize + custom LocalSize in one Apply, using [Map] Level=4 for newly added cells.
	doc = MapText::Document(original_bytes);
	d = MapSize::Draft::From_Land(land);
	d.Left = 6;
	d.Right = 4;
	d.Top = 2;
	d.Bottom = 2;
	MapSize::Fit_Local_To_Map(d);
	Check(MapSize::Apply(doc, d, err) && err.empty(), "Apply resize + Fit_Local_To_Map succeeds");

	MapLand::Land after;
	Check(after.Read(doc, err), "Read back resized doc");
	Check(after.Width() == 50 && after.Height() == 44, "Resized dimensions are 50x44");
	Check(after.Local_Size() == MapLand::Rect{2, 2, 46, 36}, "Custom LocalSize written");
	// Newly added cell on top edge (25, 26 -> x+y=51, new W=50) should have height 4 from [Map] Level.
	MapLand::Cell const * added_cell = after.Get(25, 26);
	Check(added_cell != nullptr && added_cell->Height == 4, "Newly added cell uses [Map] Level height");

	// 3. Invalid draft leaves doc untouched.
	std::string const before_bad = doc.Bytes();
	d.Left = -100;
	Check(!MapSize::Apply(doc, d, err) && !err.empty(), "Invalid draft refused");
	Check(doc.Bytes() == before_bad, "Refused Apply leaves doc byte-identical");

	// 4. Undo (restoring original bytes) brings back old size and waypoint cleanly.
	MapText::Document undone(original_bytes);
	MapLand::Land back;
	Check(back.Read(undone, err) && back.Same_Ground(land) && undone.Get("Waypoints", "0").value_or("") == "45010",
		"Undo restores original size, ground and waypoints");
}

void Test_Corpus_Parity()
{
	std::string const corpus_dir = Get_Env("MAP_CORPUS");
	if (corpus_dir.empty() || !std::filesystem::exists(corpus_dir)) {
		std::printf("Corpus: skipped (MAP_CORPUS not set)\n");
		return;
	}

	int total = 0;
	int valid_on_open = 0;
	int parity_ok = 0;
	for (auto const & entry : std::filesystem::recursive_directory_iterator(corpus_dir)) {
		if (!entry.is_regular_file()) continue;
		if (entry.path().extension() != ".map") continue;
		std::string bytes;
		if (!Read_File_Bytes(entry.path(), bytes)) continue;
		MapText::Document doc(bytes);
		MapLand::Land land;
		std::string err;
		if (!land.Read(doc, err)) continue;
		++total;

		MapSize::Draft d = MapSize::Draft::From_Land(land);
		if (MapSize::Validate(d).Ok) ++valid_on_open;

		// Cross-check Count_Outside vs MapLand::Resize on 5 diverse stock maps.
		std::string const fname = entry.path().filename().string();
		if (fname == "fsgdi08.map" || fname == "1ice6.map" || fname == "arivruns.map"
			|| fname == "g_canyon.map" || fname == "sup_bh_r.map") {
			d.Left = -8;
			d.Right = -6;
			d.Top = -5;
			d.Bottom = -4;
			MapSize::Sync_Default_Local(d);
			MapSize::OutsideCounts preview = MapSize::Count_Outside(land, doc, d);
			MapText::Document doc_copy = doc;
			MapLand::Land land_copy = land;
			MapLand::ResizeReport rep = land_copy.Resize(doc_copy, MapLand::ResizeSpec{-8, -6, -5, -4});
			if (rep.Ok && preview == Counts_From_Report(rep)) {
				++parity_ok;
			} else {
				std::printf("FAIL corpus parity %s\n", fname.c_str());
				++Failed;
			}
		}
	}

	Check(total == 100, "Checked all 100 stock corpus maps");
	Check(valid_on_open == 100, "All 100 stock maps validate cleanly on open");
	Check(parity_ok == 5, "5/5 diverse stock maps match Count_Outside vs MapLand::Resize exactly");
	std::printf("Corpus: %d maps checked, %d valid on open, %d/5 resize-preview parity exact\n", total, valid_on_open, parity_ok);
}

} // namespace

int main()
{
	Test_Validation_And_Limits();
	Test_Default_Local_Tracking();
	Test_Count_Outside_And_Resize_Parity();
	Test_Lepton_Shift_And_Plan_Geometry();
	Test_Apply_And_Undo_RoundTrip();
	Test_Corpus_Parity();

	std::printf("MapSize: %d checks passed, %d failed.\n", Passed, Failed);
	return Failed == 0 ? 0 : 1;
}
