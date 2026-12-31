// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapland.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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


double Ms_Since(std::chrono::steady_clock::time_point t0)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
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


std::string Encode_B64(std::vector<std::uint8_t> const & data)
{
	static constexpr char T[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	std::size_t i = 0;
	while (i + 3 <= data.size()) {
		std::uint32_t const v = (std::uint32_t(data[i]) << 16) | (std::uint32_t(data[i + 1]) << 8) | data[i + 2];
		out.push_back(T[(v >> 18) & 63]);
		out.push_back(T[(v >> 12) & 63]);
		out.push_back(T[(v >> 6) & 63]);
		out.push_back(T[v & 63]);
		i += 3;
	}
	if (i < data.size()) {
		std::uint32_t v = std::uint32_t(data[i]) << 16;
		bool const has2 = (i + 1 < data.size());
		if (has2) v |= std::uint32_t(data[i + 1]) << 8;
		out.push_back(T[(v >> 18) & 63]);
		out.push_back(T[(v >> 12) & 63]);
		out.push_back(has2 ? T[(v >> 6) & 63] : '=');
		out.push_back('=');
	}
	return out;
}


// Wraps a tiny raw buffer as a single literal LZO1X block + header (for crafting exact test packs).
std::vector<std::uint8_t> Make_Raw_LZO_Block(std::vector<std::uint8_t> const & plain)
{
	std::vector<std::uint8_t> blk;
	if (plain.size() <= 238) {
		blk.push_back(static_cast<std::uint8_t>(17u + plain.size()));
	} else {
		blk.push_back(0u);
		std::size_t rem = plain.size() - 18u;
		while (rem > 255u) {
			blk.push_back(0u);
			rem -= 255u;
		}
		blk.push_back(static_cast<std::uint8_t>(rem));
	}
	blk.insert(blk.end(), plain.begin(), plain.end());
	blk.push_back(0x11u);
	blk.push_back(0x00u);
	blk.push_back(0x00u);

	std::vector<std::uint8_t> framed;
	framed.push_back(static_cast<std::uint8_t>(blk.size() & 0xFFu));
	framed.push_back(static_cast<std::uint8_t>((blk.size() >> 8) & 0xFFu));
	framed.push_back(static_cast<std::uint8_t>(plain.size() & 0xFFu));
	framed.push_back(static_cast<std::uint8_t>((plain.size() >> 8) & 0xFFu));
	framed.insert(framed.end(), blk.begin(), blk.end());
	return framed;
}


void Append_Iso_Rec(std::vector<std::uint8_t> & buf, int x, int y, std::int32_t tile, std::uint8_t sub, std::int8_t h, std::uint8_t ice)
{
	auto u16 = [&](std::uint16_t v) { buf.push_back(v & 0xFFu); buf.push_back((v >> 8) & 0xFFu); };
	auto u32 = [&](std::uint32_t v) { u16(v & 0xFFFFu); u16((v >> 16) & 0xFFFFu); };
	u16(static_cast<std::uint16_t>(static_cast<std::int16_t>(x)));
	u16(static_cast<std::uint16_t>(static_cast<std::int16_t>(y)));
	u32(static_cast<std::uint32_t>(tile));
	buf.push_back(sub);
	buf.push_back(static_cast<std::uint8_t>(h));
	buf.push_back(ice);
}


void Test_Geometry_And_Limits()
{
	Check(MapLand::Size_Fits(1, 1), "1x1 fits");
	Check(MapLand::Size_Fits(499, 500), "499x500 (sum 999) fits");
	Check(MapLand::Size_Fits(998, 1), "998x1 (sum 999) fits");
	Check(!MapLand::Size_Fits(500, 500), "500x500 (sum 1000) refused");
	Check(!MapLand::Size_Fits(0, 50), "0x50 refused");
	Check(!MapLand::Size_Fits(50, 0), "50x0 refused");
	Check(!MapLand::Size_Fits(-5, 50), "negative width refused");

	Check(MapLand::Overlay_File_Side(256, 256) == 512, "sum 512 uses 512 overlay side");
	Check(MapLand::Overlay_File_Side(256, 257) == 1024, "sum 513 uses 1024 overlay side");
	Check(MapLand::Overlay_File_Side(499, 500) == 1024, "sum 999 uses 1024 overlay side");

	int count = 0;
	for (int y = 0; y <= 25; ++y) {
		for (int x = 0; x <= 25; ++x) {
			if (MapLand::In_Map(10, 12, x, y)) ++count;
		}
	}
	Check(count == 12 * (2 * 10 - 1), "In_Map cell count matches H*(2W-1)");
	Check(!MapLand::In_Map(10, 12, 0, 0), "(0,0) never in map");
}


void Test_Basic_Read_Write_And_Dirty_Tracking()
{
	MapLand::Land land;
	Check(land.Create(20, 20, "SNOW", 0, 2), "Create 20x20 map");
	Check(land.Cell_Count() == 20 * 39, "20x20 cell count");

	// Customize several cells.
	MapLand::Cell edited;
	edited.Tile = 42;
	edited.SubTile = 3;
	edited.Height = 7;
	edited.Ice = 1;
	edited.Overlay = 19;
	edited.OverlayData = 11;
	edited.Present = true;
	Check(land.Set(20, 10, edited), "Set in-bounds cell (20,10)");
	Check(!land.Set(1, 1, edited), "Set out-of-bounds cell refused");

	MapLand::Tube tube;
	tube.Enter = {20, 12};
	tube.EnterDir = 4;
	tube.Steps = {4, 4, 4};
	tube.Exit = {20, 15};
	Check(land.Tube_Fits(tube), "Valid tube fits");
	land.Tubes().push_back(tube);

	MapText::Document doc("[Basic]\r\nName=Unit Test\r\nNewINIFormat=4\r\n\r\n[Digest]\r\n1=AAAA\r\n");
	MapLand::WriteReport wr = land.Write(doc, MapLand::WriteOptions::All());
	Check(wr.HeaderWritten && wr.IsoWritten && wr.OverlayWritten && wr.OverlayDataWritten && wr.TubesWritten, "Initial write emits all sections");
	Check(doc.Bytes().find("[IsoMapPack5]") < doc.Bytes().find("[Digest]"), "New sections inserted before [Digest]");

	// Read back into a fresh Land and check untouched Write is byte-for-byte identical.
	std::string err;
	MapLand::Land reloaded;
	Check(reloaded.Read(doc, err) && err.empty(), "Reload written map");
	Check(land.Same_Ground(reloaded), "Reloaded map matches ground cell-for-cell");
	Check(reloaded.Get(20, 10) && *reloaded.Get(20, 10) == edited, "Edited cell came back intact");

	std::string const bytes_before = doc.Bytes();
	MapLand::WriteReport wr_noop = reloaded.Write(doc);
	Check(!wr_noop.HeaderWritten && !wr_noop.IsoWritten && !wr_noop.OverlayWritten && !wr_noop.OverlayDataWritten && !wr_noop.TubesWritten,
		"Untouched write reports nothing written");
	Check(doc.Bytes() == bytes_before, "Untouched document stays byte-for-byte identical");

	// Change ONLY one cell's height: only [IsoMapPack5] rewrites; OverlayPack, OverlayDataPack, Tubes stay byte-for-byte identical.
	std::string const ov_before = doc.Entries("OverlayPack").front().Value;
	std::string const ovd_before = doc.Entries("OverlayDataPack").front().Value;
	std::string const tube_before = doc.Entries("Tubes").front().Value;

	MapLand::Cell hcell = *reloaded.Get(20, 10);
	hcell.Height = 11;
	MapLand::Change ch;
	Check(reloaded.Set(20, 10, hcell, &ch), "Modify height");
	MapLand::WriteReport wr_iso = reloaded.Write(doc);
	Check(wr_iso.IsoWritten && !wr_iso.OverlayWritten && !wr_iso.OverlayDataWritten && !wr_iso.TubesWritten && !wr_iso.HeaderWritten,
		"Height-only edit rewrites only IsoMapPack5");
	Check(doc.Entries("OverlayPack").front().Value == ov_before, "OverlayPack untouched");
	Check(doc.Entries("OverlayDataPack").front().Value == ovd_before, "OverlayDataPack untouched");
	Check(doc.Entries("Tubes").front().Value == tube_before, "Tubes untouched");

	MapLand::Land check_h;
	Check(check_h.Read(doc, err) && check_h.Get(20, 10)->Height == 11, "Changed height comes back on read");

	// Undo back to original and verify Write writes nothing against original bytes.
	MapText::Document orig_doc(bytes_before);
	Check(reloaded.Apply(ch.Inverted()), "Apply inverted change");
	MapLand::WriteReport wr_back = reloaded.Write(orig_doc);
	Check(!wr_back.IsoWritten && orig_doc.Bytes() == bytes_before, "Reverted edit produces zero bytes changed");

	// Extended format 5 overlay (> 254).
	MapLand::Cell ov5 = *reloaded.Get(20, 10);
	ov5.Overlay = 300;
	reloaded.Set(20, 10, ov5);
	MapLand::WriteReport wr_ov5 = reloaded.Write(orig_doc);
	Check(wr_ov5.OverlayWritten && !wr_ov5.IsoWritten && !wr_ov5.OverlayDataWritten, "Overlay-only edit rewrites only OverlayPack");
	Check(orig_doc.Get("Basic", "NewINIFormat") == std::optional<std::string>("5"), "Overlay > 254 upgrades NewINIFormat to 5");
	MapLand::Land check_ov5;
	Check(check_ov5.Read(orig_doc, err) && check_ov5.Get(20, 10)->Overlay == 300 && check_ov5.New_INI_Format() == 5, "Format 5 overlay round-trips");

	// Large map (> 512 sum -> 1024x1024 overlay grid).
	MapLand::Land big;
	Check(big.Create(260, 260, "TEMPERATE", 0, 0), "Create 260x260 map (sum 520 > 512)");
	MapLand::Cell bc = *big.Get(300, 300);
	bc.Overlay = 77;
	bc.OverlayData = 9;
	big.Set(300, 300, bc);
	MapText::Document big_doc("[Basic]\r\nNewINIFormat=4\r\n");
	big.Write(big_doc, MapLand::WriteOptions::All());
	MapLand::Land big_back;
	Check(big_back.Read(big_doc, err) && big_back.Get(300, 300)->Overlay == 77 && big_back.Get(300, 300)->OverlayData == 9,
		"1024-side overlay grid round-trips at (300,300)");
}


void Test_Missing_And_Outside_Entries()
{
	// Craft a 6x6 map with only 2 in-map cells (one duplicated), 1 outside cell (1,1), and 1 outside tube + 1 short tube.
	std::vector<std::uint8_t> iso_plain;
	Append_Iso_Rec(iso_plain, 6, 1, 5, 1, 2, 0);
	Append_Iso_Rec(iso_plain, 6, 1, 9, 2, 4, 1);	// duplicate in-map
	Append_Iso_Rec(iso_plain, 6, 2, 12, 0, 0, 0);
	Append_Iso_Rec(iso_plain, 1, 1, 33, 4, 5, 1);	// outside In_Map(6,6)
	iso_plain.push_back(0); iso_plain.push_back(0); iso_plain.push_back(0); iso_plain.push_back(0);

	std::string const iso_b64 = Encode_B64(Make_Raw_LZO_Block(iso_plain));

	std::string ini =
		"[Basic]\r\nNewINIFormat=4\r\n\r\n"
		"[Map]\r\nSize=0,0,6,6\r\nLocalSize=1,1,4,4\r\nTheater=TEMPERATE\r\n\r\n"
		"[IsoMapPack5]\r\n1=" + iso_b64 + "\r\n\r\n"
		"[Tubes]\r\n"
		"0=6,2,4,6,3,4,-1\r\n"
		"1=1,1,4,1,2,4,-1\r\n"		// outside
		"2=6,2,4\r\n";				// malformed (< 6 fields)

	MapText::Document doc(ini);
	MapLand::Land land;
	std::string err;
	Check(land.Read(doc, err), "Read map with missing/outside/duplicate entries");
	Check(land.Info().IsoTerminated, "Terminator detected");
	Check(land.Info().DuplicateIsoCells == 1, "Duplicate cell counted");
	Check(land.Get(6, 1)->Tile == 9 && land.Get(6, 1)->Height == 4 && land.Get(6, 1)->Present, "Last duplicate wins");
	Check(land.Get(6, 2)->Tile == 12 && land.Get(6, 2)->Present, "Second in-map cell present");
	Check(!land.Get(5, 2)->Present, "Omitted cell marked Present=false");
	Check(land.Info().MissingCells == land.Cell_Count() - 2, "MissingCells count exact");
	Check(static_cast<int>(land.Missing_Cells().size()) == land.Info().MissingCells, "Missing_Cells list matches count");
	Check(land.Info().OutsideIso.size() == 1 && land.Info().OutsideIso[0].X == 1 && land.Info().OutsideIso[0].Y == 1 && land.Info().OutsideIso[0].Tile == 33,
		"Outside IsoMapPack5 entry recorded");
	Check(land.Tubes().size() == 1, "1 valid tube loaded");
	Check(land.Info().OutsideTubes.size() == 1 && land.Info().SkippedTubes == 1, "Outside tube and malformed tube reported");

	// Craft an OverlayPack & OverlayDataPack with an outside-of-map overlay at (0,0) and (1,1).
	{
		std::vector<std::uint8_t> ov_packed;
		std::vector<std::uint8_t> ovd_packed;
		// 32 LCW blocks of 8192 bytes = 262144 bytes (512*512).
		// Block 0: byte 0 = 42 (outside), byte 513 (1,1) = 77 (outside), rest 0xFF.
		// Encode block 0 as literal(1, 42) + RLE(512, 0xFF) + literal(1, 77) + RLE(7678, 0xFF) + 0x80.
		auto append_blk = [](std::vector<std::uint8_t> & dst, std::vector<std::uint8_t> const & blk, std::uint16_t uncomp) {
			dst.push_back(static_cast<std::uint8_t>(blk.size() & 0xFFu));
			dst.push_back(static_cast<std::uint8_t>((blk.size() >> 8) & 0xFFu));
			dst.push_back(static_cast<std::uint8_t>(uncomp & 0xFFu));
			dst.push_back(static_cast<std::uint8_t>((uncomp >> 8) & 0xFFu));
			dst.insert(dst.end(), blk.begin(), blk.end());
		};
		std::vector<std::uint8_t> b0 = {0x81, 42, 0xFE, 0x00, 0x02, 0xFF, 0x81, 77, 0xFE, 0xFE, 0x1D, 0xFF, 0x80};
		std::vector<std::uint8_t> bf = {0xFE, 0x00, 0x20, 0xFF, 0x80};
		append_blk(ov_packed, b0, 8192);
		for (int i = 1; i < 32; ++i) append_blk(ov_packed, bf, 8192);

		std::vector<std::uint8_t> d0 = {0x81, 5, 0xFE, 0xFF, 0x1F, 0x00, 0x80};
		std::vector<std::uint8_t> df = {0xFE, 0x00, 0x20, 0x00, 0x80};
		append_blk(ovd_packed, d0, 8192);
		for (int i = 1; i < 32; ++i) append_blk(ovd_packed, df, 8192);

		MapText::Document doc2(ini);
		doc2.Set("OverlayPack", "1", Encode_B64(ov_packed));
		doc2.Set("OverlayDataPack", "1", Encode_B64(ovd_packed));
		MapLand::Land land2;
		Check(land2.Read(doc2, err), "Read map with outside overlays");
		Check(land2.Info().OutsideOverlays.size() == 2
			&& land2.Info().OutsideOverlays[0] == MapLand::OutsideOverlay{0, 0, 42, 5}
			&& land2.Info().OutsideOverlays[1] == MapLand::OutsideOverlay{1, 1, 77, 0},
			"Outside OverlayPack/OverlayDataPack entries recorded");
	}
}


void Test_Change_And_Region()
{
	MapLand::Land land;
	land.Create(16, 16, "TEMPERATE", 0, 2);
	MapLand::Land const initial = land;

	MapLand::Change c1, c2;
	MapLand::Cell a = *land.Get(16, 5);
	a.Tile = 100; a.Height = 4; a.Overlay = 5; a.OverlayData = 3;
	land.Set(16, 5, a, &c1);

	MapLand::Cell b = *land.Get(16, 6);
	b.Tile = 200; b.Height = 6;
	land.Set(16, 6, b, &c1);

	// c2 modifies (16,5) further and reverts (16,6) back to initial.
	MapLand::Cell a2 = a;
	a2.Tile = 150; a2.Height = 8;
	land.Set(16, 5, a2, &c2);
	land.Set(16, 6, *initial.Get(16, 6), &c2);

	MapLand::Change merged = MapLand::Change::Merged(c1, c2);
	Check(merged.Size() == 1 && merged.Edits[0].X == 16 && merged.Edits[0].Y == 5
		&& merged.Edits[0].Before == *initial.Get(16, 5) && merged.Edits[0].After == a2,
		"Merged change collapses repeat edits and drops reverted cell");

	Check(land.Apply(merged.Inverted()) && land.Same_Ground(initial), "Inverted merged change restores exact initial ground");
	Check(land.Apply(merged) && land.Get(16, 5)->Tile == 150 && land.Get(16, 6)->Tile == 0, "Re-applying merged change succeeds");

	MapLand::Change diff = MapLand::Land::Diff(initial, land);
	Check(diff == merged, "Diff matches merged change");

	// Out-of-bounds change is refused atomically.
	MapLand::Change bad = merged;
	bad.Edits.push_back(MapLand::CellEdit{1, 1, {}, {}});
	MapLand::Land snap = land;
	Check(!land.Apply(bad) && land.Same_Ground(snap), "Out-of-bounds Change refused atomically");

	// Region copy and paste with height offset + edge clipping.
	MapLand::Cell p1 = *land.Get(16, 5);
	p1.Height = 10; p1.Overlay = 12; p1.OverlayData = 4;
	land.Set(16, 5, p1);
	MapLand::Cell p2 = *land.Get(17, 5);
	p2.Tile = 77; p2.SubTile = 2; p2.Height = 125; p2.Ice = 1;
	land.Set(17, 5, p2);

	MapLand::Region reg = land.Copy_Region({16, 5}, {{16, 5}, {17, 5}, {16, 6}, {1, 1}});
	Check(reg.Size() == 3, "Copy_Region skips out-of-bounds source cell");

	// Paste near top corner (16, 1): (16,1) is in map, (17,1) is outside (x-y=16 not < 16), (16,2) is in map.
	MapLand::Land before_paste = land;
	MapLand::PasteReport pr = land.Paste_Region(reg, {16, 1}, +5);
	Check(pr.Placed == 2 && pr.Cut == 1 && pr.CutCells.size() == 1 && pr.CutCells[0] == MapLand::Place{17, 1},
		"Paste_Region clips at map edge and reports cut cell");
	Check(land.Get(16, 1)->Height == 15 && land.Get(16, 1)->Overlay == 12 && land.Get(16, 1)->OverlayData == 4,
		"Paste_Region applies height offset and overlay");
	Check(land.Apply(pr.Applied.Inverted()) && land.Same_Ground(before_paste), "PasteReport::Applied undoes paste cleanly");

	// Height clamp test.
	MapLand::PasteReport clamp_rep = land.Paste_Region(reg, {15, 10}, +10);
	Check(clamp_rep.HeightClamped == 1 && land.Get(16, 10)->Height == 127, "Paste_Region clamps height at MaxHeight");
	land.Apply(clamp_rep.Applied.Inverted());
}


void Test_Resize_All_Sections_And_RoundTrip()
{
	MapLand::Land land;
	land.Create(30, 30, "TEMPERATE", 0, 1);
	land.Set_Local_Size({2, 3, 24, 22});

	// Mark recognizable ground cells and overlays.
	MapLand::Cell c = *land.Get(30, 10);
	c.Tile = 55; c.SubTile = 2; c.Height = 6; c.Ice = 1; c.Overlay = 14; c.OverlayData = 7;
	land.Set(30, 10, c);
	MapLand::Cell edge_c = *land.Get(30, 1);	// top-most cell: will be cut when Top = -2
	edge_c.Tile = 88; edge_c.Overlay = 9;
	land.Set(30, 1, edge_c);

	MapLand::Tube t_keep{{30, 12}, 4, {30, 14}, {4, 4}};
	MapLand::Tube t_cut{{30, 1}, 4, {30, 2}, {4}};
	land.Tubes().push_back(t_keep);
	land.Tubes().push_back(t_cut);

	std::string const ini =
		"[Basic]\r\nName=ResizeTest\r\nNewINIFormat=4\r\n\r\n"
		"[Houses]\r\n0=GDI\r\n1=Nod\r\n\r\n"
		"[GDI]\r\nCredits=100\r\nNodeCount=3\r\n000=GAPOWR,30,10\r\n001=GAPILE,30,1\r\n002=GAWEAP,30,15\r\n\r\n"
		"[Spawn1]\r\nNodeCount=1\r\n000=GAPOWR,30,12\r\n\r\n"
		"[Waypoints]\r\n0=10030\r\n1=1030\r\n98=15030\r\n\r\n"
		"[CellTags]\r\n10030=01000000\r\n1030=01000001\r\n\r\n"
		"[Terrain]\r\n10030=TREE01\r\n1030=TREE02\r\n\r\n"
		"[Smudge]\r\n0=CRATER01,30,10,0\r\n1=CRATER02,30,1,0\r\n\r\n"
		"[Units]\r\n"
		"0=GDI,MMCH,256,30,1,0,Guard,None,0,-1,0,-1,1,0\r\n"		// index 0: edge, will be cut!
		"1=GDI,MMCH,256,30,10,0,Guard,None,0,-1,0,0,1,0\r\n"		// index 1: follows 0 -> should become -1!
		"2=GDI,MMCH,256,30,11,0,Guard,None,0,-1,0,1,1,0\r\n\r\n"	// index 2: follows 1 -> should become 0!
		"[Infantry]\r\n0=GDI,E1,256,30,10,0,Guard,0,None,0,-1,0,1,0\r\n1=GDI,E1,256,30,1,0,Guard,0,None,0,-1,0,1,0\r\n\r\n"
		"[Aircraft]\r\n0=GDI,ORCA,256,30,10,0,Guard,None,0,-1,1,0\r\n\r\n"
		"[Structures]\r\n0=GDI,GAPOWR,256,30,10,0,None,0,0,1,0,0,None,None,None,0,0\r\n\r\n"
		"[ScriptTypes]\r\n0=SCR1\r\n\r\n"
		"[SCR1]\r\nName=MoveScript\r\n0=4,10030\r\n1=4,1030\r\n2=0,1\r\n\r\n"
		"[Actions]\r\n"
		"01000000=2,40,0,0,2,3,24,22,A,11,0,1,3,5,0,0,A\r\n"		// Action 40 shifts, Action 11 must NOT shift!
		"01000001=1,40,0,0,0,0,5,1,A\r\n\r\n"						// Action 40 completely cut when Top=-2
		"[Preview]\r\nSize=0,0,60,30\r\n\r\n"
		"[PreviewPack]\r\n1=AAAA\r\n";

	MapText::Document doc(ini);
	land.Write(doc, MapLand::WriteOptions::All());

	// First test: expand and shrink back -> exact same map!
	{
		MapText::Document doc_rt = doc;
		MapLand::Land land_rt;
		std::string err;
		Check(land_rt.Read(doc_rt, err), "Read before expand/shrink round-trip");
		MapLand::Land const orig_land = land_rt;

		MapLand::ResizeSpec expand{4, 6, 5, 3, 0, 1, false};	// dX = 9, dY = 11; 30x30 -> 40x38
		MapLand::ResizeReport r1 = land_rt.Resize(doc_rt, expand);
		Check(r1.Ok && r1.NewWidth == 40 && r1.NewHeight == 38 && r1.ShiftX == 9 && r1.ShiftY == 11, "Expand succeeds");
		Check(r1.CutCells == 0 && r1.CutOverlays == 0 && r1.Dropped.empty(), "Expand drops nothing");
		Check(doc_rt.Get("Waypoints", "0") == std::optional<std::string>("21039"), "Waypoint shifted (+9,+11)");
		Check(doc_rt.Get("CellTags", "21039") == std::optional<std::string>("01000000"), "CellTag key shifted");
		Check(doc_rt.Get("Terrain", "21039") == std::optional<std::string>("TREE01"), "Terrain key shifted");
		Check(doc_rt.Get("Smudge", "0") == std::optional<std::string>("CRATER01,39,21,0"), "Smudge shifted");
		Check(doc_rt.Get("GDI", "000") == std::optional<std::string>("GAPOWR,39,21"), "House base node shifted");
		Check(doc_rt.Get("Spawn1", "000") == std::optional<std::string>("GAPOWR,39,23"), "Spawn1 base node shifted");
		Check(doc_rt.Get("SCR1", "0") == std::optional<std::string>("4,21039"), "Script TMISSION_MOVECELL shifted");
		Check(doc_rt.Get("SCR1", "2") == std::optional<std::string>("0,1"), "Non-MOVECELL script step untouched");
		Check(doc_rt.Get("Actions", "01000000") == std::optional<std::string>("2,40,0,0,6,8,24,22,A,11,0,1,3,5,0,0,A"),
			"Action 40 shifted (+4,+5) while Action 11 untouched");
		Check(doc_rt.Get("Map", "LocalSize") == std::optional<std::string>("6,8,24,22"), "LocalSize shifted (+4,+5)");

		MapLand::ResizeSpec shrink{-4, -6, -5, -3, 0, 1, false};
		MapLand::ResizeReport r2 = land_rt.Resize(doc_rt, shrink);
		Check(r2.Ok && r2.NewWidth == 30 && r2.NewHeight == 30 && r2.Dropped.empty(), "Shrink back succeeds");

		MapLand::Land land_back;
		Check(land_back.Read(doc_rt, err) && land_back.Same_Ground(orig_land), "Shift there and back restores exact ground");
		Check(doc_rt.Get("Waypoints", "0") == std::optional<std::string>("10030"), "Waypoint restored");
		Check(doc_rt.Get("CellTags", "10030") == std::optional<std::string>("01000000"), "CellTag restored");
		Check(doc_rt.Get("Terrain", "10030") == std::optional<std::string>("TREE01"), "Terrain restored");
		Check(doc_rt.Get("Smudge", "0") == std::optional<std::string>("CRATER01,30,10,0"), "Smudge restored");
		Check(doc_rt.Get("Units", "2") == std::optional<std::string>("GDI,MMCH,256,30,11,0,Guard,None,0,-1,0,1,1,0"), "Unit restored");
		Check(doc_rt.Get("GDI", "000") == std::optional<std::string>("GAPOWR,30,10"), "Base node restored");
		Check(doc_rt.Get("SCR1", "0") == std::optional<std::string>("4,10030"), "Script step restored");
		Check(doc_rt.Get("Actions", "01000000") == std::optional<std::string>("2,40,0,0,2,3,24,22,A,11,0,1,3,5,0,0,A"), "Action 40 restored");
		Check(doc_rt.Get("Map", "LocalSize") == std::optional<std::string>("2,3,24,22"), "LocalSize restored");
	}

	// Second test: cut Top = -2 so edge items drop, Follows remaps, BaseNodes compact, Preview clears.
	{
		MapText::Document doc_cut = doc;
		MapLand::Land land_cut;
		std::string err;
		Check(land_cut.Read(doc_cut, err), "Read before cut test");

		MapLand::ResizeSpec cut{0, 0, -2, 0, 0, 1, true};	// dX = -2, dY = -2; 30x30 -> 30x28
		MapLand::ResizeReport rc = land_cut.Resize(doc_cut, cut);
		Check(rc.Ok && rc.NewWidth == 30 && rc.NewHeight == 28, "Cut resize ok");
		Check(rc.CutCells > 0 && rc.CutOverlays == 1, "Cut cells and cut overlay counted");
		Check(rc.PreviewCleared && !doc_cut.Has("Preview") && !doc_cut.Has("PreviewPack"), "Stale Preview and PreviewPack cleared");

		// Check Units Follows remapping: old index 0 cut -> old 1 becomes idx 0 with Follows=-1, old 2 becomes idx 1 with Follows=0.
		auto const units = doc_cut.Entries("Units");
		Check(units.size() == 2, "1 unit cut, 2 kept");
		Check(units[0].Value == "GDI,MMCH,256,28,8,0,Guard,None,0,-1,0,-1,1,0", "Unit following dropped unit gets Follows=-1");
		Check(units[1].Value == "GDI,MMCH,256,28,9,0,Guard,None,0,-1,0,0,1,0", "Unit following surviving unit gets remapped Follows=0");

		// Check BaseNodes compaction: old 001 cut -> old 002 compacts to 001, old 002 removed, NodeCount=2.
		Check(doc_cut.Get("GDI", "NodeCount") == std::optional<std::string>("2"), "Base NodeCount updated to 2");
		Check(doc_cut.Get("GDI", "000") == std::optional<std::string>("GAPOWR,28,8"), "Base node 000 shifted");
		Check(doc_cut.Get("GDI", "001") == std::optional<std::string>("GAWEAP,28,13"), "Base node 002 compacted to 001");
		Check(!doc_cut.Get("GDI", "002").has_value(), "Old trailing base node 002 removed");

		// Check dropped items across sections.
		Check(!doc_cut.Get("Waypoints", "1").has_value() && doc_cut.Get("Waypoints", "0") == std::optional<std::string>("8028"), "Edge waypoint dropped, interior kept");
		Check(!doc_cut.Get("CellTags", "1030").has_value() && doc_cut.Get("CellTags", "8028") == std::optional<std::string>("01000000"), "Edge cell tag dropped");
		Check(!doc_cut.Get("Terrain", "1030").has_value() && doc_cut.Get("Terrain", "8028") == std::optional<std::string>("TREE01"), "Edge terrain dropped");
		Check(doc_cut.Entries("Smudge").size() == 1 && doc_cut.Get("Smudge", "0") == std::optional<std::string>("CRATER01,28,8,0"), "Edge smudge dropped");
		Check(doc_cut.Entries("Infantry").size() == 1, "Edge infantry dropped");
		Check(land_cut.Tubes().size() == 1 && land_cut.Tubes()[0].Enter == MapLand::Place{28, 10}, "Edge tube dropped, interior tube shifted");
		Check(doc_cut.Get("SCR1", "1") == std::optional<std::string>("4,0"), "Out-of-bounds MOVECELL safely cleared to 0");
		Check(doc_cut.Get("Actions", "01000001") == std::optional<std::string>("1,40,0,0,0,0,0,0,A"), "Out-of-bounds Action 40 zeroed");
		Check(rc.Dropped.size() >= 10, "All dropped items recorded in ResizeReport::Dropped");

		// Invalid resize refused without mutating.
		MapLand::ResizeReport bad = land_cut.Resize(doc_cut, MapLand::ResizeSpec{500, 500, 0, 0});
		Check(!bad.Ok && !bad.Error.empty() && land_cut.Width() == 30, "Resize past 999 limit refused cleanly");
	}

	// Third test: NewINIFormat=3 (stride 128 for Terrain/CellTags/Objects/Script, 1000 for Waypoints).
	{
		MapLand::Land leg;
		leg.Create(20, 20);
		MapText::Document leg_doc(
			"[Basic]\r\nNewINIFormat=3\r\n\r\n"
			"[Waypoints]\r\n0=10020\r\n\r\n"
			"[CellTags]\r\n1300=01000000\r\n\r\n"		// 10*128 + 20 = 1300
			"[Terrain]\r\n1300=TREE01\r\n\r\n"
			"[Units]\r\n0=GDI,MMCH,256,1300,0,Guard,None,0,-1,0,-1,1,0\r\n\r\n"
			"[ScriptTypes]\r\n0=S3\r\n\r\n"
			"[S3]\r\n0=4,1300\r\n");
		leg.Write(leg_doc, MapLand::WriteOptions::All());
		std::string err;
		Check(leg.Read(leg_doc, err) && leg.New_INI_Format() == 3, "Read NewINIFormat=3 map");
		MapLand::ResizeReport r = leg.Resize(leg_doc, MapLand::ResizeSpec{2, 3, 1, 0});	// dX=+3, dY=+4 -> (23, 14)
		Check(r.Ok && r.ShiftX == 3 && r.ShiftY == 4, "Legacy NewINIFormat=3 resize ok");
		Check(leg_doc.Get("Waypoints", "0") == std::optional<std::string>("14023"), "Legacy Waypoints still uses stride 1000");
		int const c128 = 14 * 128 + 23;
		Check(leg_doc.Get("CellTags", std::to_string(c128)) == std::optional<std::string>("01000000"), "Legacy CellTags uses stride 128");
		Check(leg_doc.Get("Terrain", std::to_string(c128)) == std::optional<std::string>("TREE01"), "Legacy Terrain uses stride 128");
		Check(leg_doc.Get("Units", "0") == std::optional<std::string>("GDI,MMCH,256," + std::to_string(c128) + ",0,Guard,None,0,-1,0,-1,1,0"),
			"Legacy Units shifts single-field 128 cell");
		Check(leg_doc.Get("S3", "0") == std::optional<std::string>("4," + std::to_string(c128)), "Legacy Script MOVECELL uses stride 128");
	}

	// Fourth test: Resize crossing the 512 <-> 1024 OverlayPack side boundary + LocalSize total clip fallback.
	{
		MapLand::Land bnd;
		bnd.Create(255, 255);		// sum 510 -> side 512
		bnd.Set_Local_Size({240, 240, 10, 10});
		MapLand::Cell oc = *bnd.Get(255, 100);
		oc.Overlay = 25; oc.OverlayData = 6;
		bnd.Set(255, 100, oc);
		MapText::Document bdoc("[Basic]\r\nNewINIFormat=4\r\n");
		bnd.Write(bdoc, MapLand::WriteOptions::All());
		std::string err;
		Check(bnd.Read(bdoc, err), "Read 255x255 map");
		MapLand::ResizeReport up = bnd.Resize(bdoc, MapLand::ResizeSpec{3, 2, 3, 2});	// 260x260 (sum 520 -> side 1024)
		Check(up.Ok && MapLand::Overlay_File_Side(bnd.Width(), bnd.Height()) == 1024, "Resize crosses 512 -> 1024 side");
		MapLand::Land check_up;
		Check(check_up.Read(bdoc, err) && check_up.Get(255 + 6, 100 + 5)->Overlay == 25 && check_up.Get(255 + 6, 100 + 5)->OverlayData == 6,
			"Overlay survives 512 -> 1024 side upgrade");
		MapLand::ResizeReport dn = check_up.Resize(bdoc, MapLand::ResizeSpec{-3, -2, -3, -2});
		MapLand::Land check_dn;
		Check(dn.Ok && check_dn.Read(bdoc, err) && check_dn.Get(255, 100)->Overlay == 25 && check_dn.Get(255, 100)->OverlayData == 6,
			"Overlay survives 1024 -> 512 side downgrade");

		// Cut off entire LocalSize (was 240..250 -> cut Right=-30, Bottom=-30 -> 225x225).
		MapLand::ResizeReport lc = check_dn.Resize(bdoc, MapLand::ResizeSpec{0, -30, 0, -30});
		Check(lc.Ok && lc.LocalSizeClipped && check_dn.Local_Size() == MapLand::Rect{0, 0, 225, 225},
			"Completely cut LocalSize falls back cleanly to full new map");
	}
}


void Test_Broken_And_Cutoff_Packs()
{
	auto expect_fail = [](std::string const & ini, char const * label) {
		MapText::Document doc(ini);
		MapLand::Land land;
		std::string err;
		bool const ok = land.Read(doc, err);
		Check(!ok && !err.empty(), label);
	};

	expect_fail("[Basic]\r\nNewINIFormat=4\r\n", "Missing [Map] Size refused");
	expect_fail("[Map]\r\nSize=0,0,abc,10\r\n", "Non-numeric Size refused");
	expect_fail("[Map]\r\nSize=0,0,500,500\r\n", "Size sum 1000 (>999) refused");
	expect_fail("[Map]\r\nSize=0,0,0,10\r\n", "Zero width Size refused");
	expect_fail("[Map]\r\nSize=0,0,10,10\r\nLocalSize=1,2,3\r\n", "Malformed LocalSize refused");
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack]\r\n1=AAAA\r\n", "Legacy [IsoMapPack] refused");

	// Base64 errors.
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=!!!BAD!!!\r\n", "Invalid Base64 chars refused");
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=A\r\n", "Truncated Base64 (len 1 mod 4) refused");
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=AA=A\r\n", "Data after Base64 '=' refused");
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=A===\r\n", "Excess Base64 '=' padding refused");

	// Truncated LZO header (2 bytes).
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({0x05, 0x00}) + "\r\n", "Truncated LZO block header refused");
	// Zero CompCount / UncompCount.
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({0, 0, 10, 0}) + "\r\n", "Zero LZO CompCount refused");
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({4, 0, 0, 0, 0x11, 0, 0, 0}) + "\r\n", "Zero LZO UncompCount refused");
	// Oversized LZO block header (claim 30000 bytes).
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({0x30, 0x75, 0x30, 0x75}) + "\r\n", "Oversized LZO header refused");
	// Truncated LZO block payload.
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({0x10, 0x00, 0x0F, 0x00, 0x20, 0x01}) + "\r\n", "Truncated LZO payload refused");
	// Corrupt LZO lookbehind underflow (M2 referencing dist=10 with 0 bytes output).
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({5, 0, 4, 0, 0x40, 0x01, 0x11, 0x00, 0x00}) + "\r\n", "LZO lookbehind underflow refused");
	// Corrupt LZO missing EOF.
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64({5, 0, 4, 0, 21, 1, 2, 3, 4}) + "\r\n", "LZO missing EOF refused");
	// Cut-off IsoMapPack5 mid-record (7 bytes = 4 cell + 3 partial payload).
	expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64(Make_Raw_LZO_Block({10, 0, 1, 0, 0, 0, 0})) + "\r\n", "Cut-off IsoMapPack5 mid-record refused");
	// Cut-off IsoMapPack5 trailing 2 bytes after 1 record.
	{
		std::vector<std::uint8_t> cut;
		Append_Iso_Rec(cut, 10, 1, 0, 0, 0, 0);
		cut.push_back(10);
		cut.push_back(0);
		expect_fail("[Map]\r\nSize=0,0,10,10\r\n[IsoMapPack5]\r\n1=" + Encode_B64(Make_Raw_LZO_Block(cut)) + "\r\n", "Cut-off IsoMapPack5 partial coords refused");
	}

	// Valid tiny map for OverlayPack / OverlayDataPack corruption tests.
	MapLand::Land good;
	good.Create(10, 10);
	MapText::Document good_doc("[Basic]\r\nNewINIFormat=4\r\n");
	good.Write(good_doc, MapLand::WriteOptions::All());

	// Truncated OverlayPack (1 block of 16 bytes instead of 512*512).
	{
		MapText::Document d = good_doc;
		d.Remove_Section("OverlayPack");
		// Valid LCW block expanding to 16 bytes of 0xFF: FE 10 00 FF 80 (5 bytes comp, 16 bytes uncomp).
		d.Set("OverlayPack", "1", Encode_B64({5, 0, 16, 0, 0xFE, 16, 0, 0xFF, 0x80}));
		MapLand::Land l;
		std::string err;
		Check(!l.Read(d, err) && !err.empty(), "Truncated OverlayPack refused");
	}
	// Corrupt LCW lookbehind underflow in OverlayPack.
	{
		MapText::Document d = good_doc;
		d.Remove_Section("OverlayPack");
		// Short copy (0x01, 0x05) with 0 bytes written -> lookbehind underflow!
		d.Set("OverlayPack", "1", Encode_B64({3, 0, 16, 0, 0x01, 0x05, 0x80}));
		MapLand::Land l;
		std::string err;
		Check(!l.Read(d, err) && !err.empty(), "Corrupt LCW lookbehind in OverlayPack refused");
	}
	// Oversized LCW UncompCount (> 8192) in OverlayDataPack.
	{
		MapText::Document d = good_doc;
		d.Remove_Section("OverlayDataPack");
		d.Set("OverlayDataPack", "1", Encode_B64({5, 0, 0x01, 0x20, 0xFE, 16, 0, 0, 0x80}));
		MapLand::Land l;
		std::string err;
		Check(!l.Read(d, err) && !err.empty(), "Oversized LCW UncompCount in OverlayDataPack refused");
	}
	// Truncated OverlayDataPack mid-block.
	{
		MapText::Document d = good_doc;
		d.Remove_Section("OverlayDataPack");
		d.Set("OverlayDataPack", "1", Encode_B64({20, 0, 0x00, 0x20, 0xFE, 0x00, 0x20}));
		MapLand::Land l;
		std::string err;
		Check(!l.Read(d, err) && !err.empty(), "Mid-block truncated OverlayDataPack refused");
	}
}


void Test_Benchmark_230x230()
{
	auto const t_create = std::chrono::steady_clock::now();
	MapLand::Land land;
	Check(land.Create(230, 230, "TEMPERATE", 0, 0), "Create 230x230 map");
	int const ext = land.Extent();
	for (int y = 1; y < ext; ++y) {
		for (int x = 1; x < ext; ++x) {
			MapLand::Cell * c = land.Get(x, y);
			if (!c) continue;
			c->Tile = ((x * 7 + y * 13) % 120);
			c->SubTile = static_cast<std::uint8_t>((x + y) & 7);
			c->Height = static_cast<std::int8_t>((x + y) % 12);
			c->Ice = ((x ^ y) & 31) == 0 ? 1u : 0u;
			if (((x + y) & 15) == 0) {
				c->Overlay = (x * 3 + y) % 200;
				c->OverlayData = static_cast<std::uint8_t>((x + y) % 12);
			}
		}
	}
	for (int i = 0; i < 10; ++i) {
		land.Tubes().push_back(MapLand::Tube{{230, 20 + i * 10}, 4, {230, 25 + i * 10}, {4, 4, 4, 4, 4}});
	}
	double const ms_create = Ms_Since(t_create);

	// Populate 2000 objects/terrain/waypoints/celltags to exercise Resize realistically.
	std::string meta = "[Basic]\r\nName=Bench230\r\nNewINIFormat=4\r\n\r\n[Terrain]\r\n";
	for (int i = 0; i < 1000; ++i) {
		int const x = 150 + (i % 100);
		int const y = 150 + (i / 100);
		meta += std::to_string(y * 1000 + x) + "=TREE01\r\n";
	}
	meta += "\r\n[Units]\r\n";
	for (int i = 0; i < 500; ++i) {
		int const x = 160 + (i % 80);
		int const y = 170 + (i / 80);
		meta += std::to_string(i) + "=GDI,MMCH,256," + std::to_string(x) + "," + std::to_string(y) + ",0,Guard,None,0,-1,0,-1,1,0\r\n";
	}
	meta += "\r\n[CellTags]\r\n";
	for (int i = 0; i < 500; ++i) {
		int const x = 170 + (i % 80);
		int const y = 180 + (i / 80);
		meta += std::to_string(y * 1000 + x) + "=01000000\r\n";
	}
	MapText::Document doc(meta);

	auto const t_write = std::chrono::steady_clock::now();
	land.Write(doc, MapLand::WriteOptions::All());
	double const ms_write = Ms_Since(t_write);

	auto const t_read = std::chrono::steady_clock::now();
	MapLand::Land land2;
	std::string err;
	bool const rok = land2.Read(doc, err);
	double const ms_read = Ms_Since(t_read);
	Check(rok && land.Same_Ground(land2), "230x230 write+read exact match");

	auto const t_noop = std::chrono::steady_clock::now();
	land2.Write(doc);
	double const ms_noop = Ms_Since(t_noop);

	// Change apply + invert + merge on 10,000 cells.
	auto const t_chg = std::chrono::steady_clock::now();
	MapLand::Change ch1, ch2;
	for (int dy = 0; dy < 100; ++dy) {
		for (int dx = 0; dx < 100; ++dx) {
			int const x = 180 + dx;
			int const y = 180 + dy;
			MapLand::Cell v = *land2.Get(x, y);
			v.Height = static_cast<std::int8_t>((v.Height + 1) % 12);
			land2.Set(x, y, v, &ch1);
			v.Height = static_cast<std::int8_t>((v.Height + 1) % 12);
			land2.Set(x, y, v, &ch2);
		}
	}
	MapLand::Change merged = MapLand::Change::Merged(ch1, ch2);
	land2.Apply(merged.Inverted());
	double const ms_chg = Ms_Since(t_chg);
	Check(land2.Same_Ground(land), "230x230 10k-cell Change merge+invert restores exact ground");

	// Region copy + paste (50x50 = 2500 cells).
	auto const t_reg = std::chrono::steady_clock::now();
	MapLand::Region reg = land2.Copy_Rect(180, 180, 229, 229, {180, 180});
	MapLand::PasteReport pr = land2.Paste_Region(reg, {190, 190}, +1);
	land2.Apply(pr.Applied.Inverted());
	double const ms_reg = Ms_Since(t_reg);
	Check(pr.Placed == 2500 && land2.Same_Ground(land), "230x230 50x50 region copy+paste+undo exact");

	// Resize 230x230 -> 240x240 and back.
	auto const t_res1 = std::chrono::steady_clock::now();
	MapLand::ResizeReport rr1 = land2.Resize(doc, MapLand::ResizeSpec{5, 5, 5, 5});
	double const ms_res1 = Ms_Since(t_res1);
	auto const t_res2 = std::chrono::steady_clock::now();
	MapLand::ResizeReport rr2 = land2.Resize(doc, MapLand::ResizeSpec{-5, -5, -5, -5});
	double const ms_res2 = Ms_Since(t_res2);
	Check(rr1.Ok && rr2.Ok && land2.Same_Ground(land), "230x230 resize +5/-5 round-trip exact");

	std::printf("230x230 (%d cells, %zu INI bytes): create %.1f ms, write %.1f ms, read %.1f ms, noop %.1f ms, change(10k) %.1f ms, region(2.5k) %.1f ms, resize+ %.1f ms, resize- %.1f ms\n",
		land.Cell_Count(), doc.Bytes().size(), ms_create, ms_write, ms_read, ms_noop, ms_chg, ms_reg, ms_res1, ms_res2);

	Check(ms_write < 1000.0, "230x230 write < 1000 ms");
	Check(ms_read < 1000.0, "230x230 read < 1000 ms");
	Check(ms_noop < 1000.0, "230x230 untouched write < 1000 ms");
	Check(ms_chg < 1000.0, "230x230 10k-cell change < 1000 ms");
	Check(ms_reg < 1000.0, "230x230 region copy+paste < 1000 ms");
	Check(ms_res1 < 1000.0, "230x230 resize expand < 1000 ms");
	Check(ms_res2 < 1000.0, "230x230 resize shrink < 1000 ms");
}


void Test_Corpus()
{
	std::string const env = Get_Env("MAP_CORPUS");
	std::filesystem::path root = !env.empty() ? std::filesystem::path(env) : std::filesystem::path("F:/SUN-DEV/work/mapeditor/corpus");
	if (!std::filesystem::exists(root)) {
		std::printf("Corpus skipped: folder not found (%s).\n", root.string().c_str());
		return;
	}

	std::vector<std::filesystem::path> maps;
	for (auto const & entry : std::filesystem::recursive_directory_iterator(root)) {
		if (entry.is_regular_file() && entry.path().extension() == ".map") {
			maps.push_back(entry.path());
		}
	}
	std::sort(maps.begin(), maps.end());

	auto const t0 = std::chrono::steady_clock::now();
	int read_ok = 0;
	int untouched_ok = 0;
	int roundtrip_ok = 0;
	int shift_rt_ok = 0;
	int unterminated = 0;
	long long total_cells = 0;
	long long total_missing = 0;
	long long total_tubes = 0;
	double max_read_ms = 0.0;
	double max_write_ms = 0.0;

	for (std::filesystem::path const & path : maps) {
		std::string raw;
		if (!Read_File_Bytes(path, raw)) {
			Check(false, "Read corpus file from disk");
			continue;
		}
		MapText::Document doc(raw);
		MapLand::Land land1;
		std::string err;

		auto const tr = std::chrono::steady_clock::now();
		bool const ok1 = land1.Read(doc, err);
		double const rms = Ms_Since(tr);
		if (rms > max_read_ms) max_read_ms = rms;

		if (!ok1) {
			std::printf("FAIL corpus read %s: %s\n", path.filename().string().c_str(), err.c_str());
			++Failed;
			continue;
		}
		++read_ok;
		total_cells += land1.Cell_Count();
		total_missing += land1.Info().MissingCells;
		total_tubes += static_cast<long long>(land1.Tubes().size());
		if (!land1.Info().IsoTerminated) ++unterminated;

		// 1. Untouched write must keep document byte-for-byte identical.
		MapText::Document doc_untouched = doc;
		MapLand::WriteReport wr0 = land1.Write(doc_untouched);
		if (!wr0.HeaderWritten && !wr0.IsoWritten && !wr0.OverlayWritten && !wr0.OverlayDataWritten && !wr0.TubesWritten
			&& doc_untouched.Bytes() == raw) {
			++untouched_ok;
		} else {
			std::printf("FAIL corpus untouched %s\n", path.filename().string().c_str());
			++Failed;
		}

		// 2. Forced write of all packs and read back must match every cell and tube.
		MapText::Document doc_rw = doc;
		auto const tw = std::chrono::steady_clock::now();
		land1.Write(doc_rw, MapLand::WriteOptions::All());
		double const wms = Ms_Since(tw);
		if (wms > max_write_ms) max_write_ms = wms;

		MapLand::Land land2;
		bool const ok2 = land2.Read(doc_rw, err);
		if (ok2 && land1.Same_Ground(land2)) {
			++roundtrip_ok;
		} else {
			std::printf("FAIL corpus round-trip %s: %s\n", path.filename().string().c_str(), err.c_str());
			++Failed;
		}

		// 3. Shift there and back on a few diverse stock maps (including Action 40 + Tubes + BaseNodes + Preview).
		std::string const fname = path.filename().string();
		if (fname == "fsgdi08.map" || fname == "arivruns.map" || fname == "gdi9d.map" || fname == "1ice6.map" || fname == "nod4a.map") {
			MapText::Document doc_sh = doc;
			MapLand::Land land_sh;
			bool ok_sh = land_sh.Read(doc_sh, err);
			MapLand::ResizeReport r1 = land_sh.Resize(doc_sh, MapLand::ResizeSpec{5, 7, 4, 6, 0, 0, false});
			MapLand::ResizeReport r2 = land_sh.Resize(doc_sh, MapLand::ResizeSpec{-5, -7, -4, -6, 0, 0, false});
			MapLand::Land land_back;
			bool ok_back = land_back.Read(doc_sh, err);
			bool secs_match = true;
			for (char const * sec : {"Map", "Waypoints", "CellTags", "Terrain", "Smudge", "Units", "Infantry", "Aircraft", "Structures", "Actions"}) {
				if (doc_sh.Entries(sec) != doc.Entries(sec)) secs_match = false;
			}
			if (ok_sh && r1.Ok && r2.Ok && ok_back && land1.Same_Ground(land_back) && secs_match) {
				++shift_rt_ok;
			} else {
				std::printf("FAIL corpus shift round-trip %s (ground=%d secs=%d)\n", fname.c_str(), land1.Same_Ground(land_back) ? 1 : 0, secs_match ? 1 : 0);
				++Failed;
			}
		}
	}

	double const total_ms = Ms_Since(t0);
	int const n = static_cast<int>(maps.size());
	Check(read_ok == n, "All corpus maps read");
	Check(untouched_ok == n, "All corpus maps byte-identical untouched");
	Check(roundtrip_ok == n, "All corpus maps round-trip ground identically");
	Check(shift_rt_ok == 5, "5 diverse stock maps shift there and back identically");

	std::printf("Corpus: %d/%d read, %d/%d untouched byte-identical, %d/%d round-tripped, %d/5 shifted there-and-back (cells=%lld, missing=%lld, tubes=%lld, unterminated=%d, total=%.1f ms, max_read=%.1f ms, max_write=%.1f ms)\n",
		read_ok, n, untouched_ok, n, roundtrip_ok, n, shift_rt_ok, total_cells, total_missing, total_tubes, unterminated, total_ms, max_read_ms, max_write_ms);
}

}


int main()
{
	Test_Geometry_And_Limits();
	Test_Basic_Read_Write_And_Dirty_Tracking();
	Test_Missing_And_Outside_Entries();
	Test_Change_And_Region();
	Test_Resize_All_Sections_And_RoundTrip();
	Test_Broken_And_Cutoff_Packs();
	Test_Benchmark_230x230();
	Test_Corpus();

	std::printf("MapLand: %d checks passed, %d failed.\n", Passed, Failed);
	return Failed == 0 ? 0 : 1;
}
