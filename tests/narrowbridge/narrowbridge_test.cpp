/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the 2-lane (NLOBRDG01..28, NLOBRDGE1..4) and 1-lane (OLOBRDG01..28, OLOBRDGE1..4) low wood bridges:
// - OverlayType enum slots & predicate helpers
// - 2-lane (0..1) placement & isolation vs 3-lane (0..2)
// - Combat damage, collapse (27/28 gaps), and CABHUT repair round-trip
// - mapgen dirt-road water-crossing planning & CABHUT proximity
// - rules.ini + YRPARITY.INI loading & PCACHE SHP header contracts

#include "overlay.hh"
#include "lowbridge.h"
#include "bridgebuild.h"
#include "damagelook.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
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

struct TestCell {
	OverlayType Overlay = OVERLAY_NONE;
	unsigned char OverlayData = 0;
	int Height = 0;
	bool Clear = true;
	bool Water = false;
	bool Occupier = false;
	bool Cliff = false;
	bool Bridge = false;
	bool Inviolate = false;
};

struct TestGrid {
	int W = 32;
	int H = 32;
	std::vector<TestCell> Cells;

	explicit TestGrid(int w = 32, int h = 32) : W(w), H(h), Cells(static_cast<size_t>(w * h)) {}

	bool In_Bounds(int x, int y) const
	{
		return(x >= 0 && x < W && y >= 0 && y < H);
	}

	TestCell & At(int x, int y)
	{
		return(Cells[static_cast<size_t>(y * W + x)]);
	}

	TestCell const & At(int x, int y) const
	{
		return(Cells[static_cast<size_t>(y * W + x)]);
	}

	void Set_Bridge_Cell(int x, int y, OverlayType ov, unsigned char data)
	{
		if (!In_Bounds(x, y)) return;
		At(x, y).Overlay = ov;
		At(x, y).OverlayData = data;
	}

	bool Hit_Low_Bridge(int x, int y)
	{
		if (!In_Bounds(x, y)) return(false);
		OverlayType const otype = At(x, y).Overlay;
		if (!Overlay_Is_Any_Low_Bridge(otype)) return(false);
		LowBridgeFamily const family = Low_Bridge_Family(otype);
		bool const ew = Low_Bridge_Is_EW(otype);
		if (!ew && !Low_Bridge_Is_NS(otype)) return(false);

		LowBridge::Coord const anchor = LowBridge::Anchor_Cell(x, y, family, ew,
			[&](int px, int py, unsigned char & data) -> OverlayType {
				if (!In_Bounds(px, py)) {
					data = 0;
					return(OVERLAY_NONE);
				}
				data = At(px, py).OverlayData;
				return(At(px, py).Overlay);
			});

		int const pid = Low_Bridge_Piece_Index(At(anchor.X, anchor.Y).Overlay);
		int new_pid = 0;
		int neighbor_mode = 0;
		bool destroyed = false;
		if (!LowBridge::Span_Damage_Next(pid, ew, new_pid, neighbor_mode, destroyed)) {
			return(false);
		}

		int dx[3], dy[3], count = 0;
		LowBridge::Lane_Offsets(family, ew, count, dx, dy);
		OverlayType const new_ov = Low_Bridge_Piece_Overlay(family, new_pid);
		for (int i = 0; i < count; i++) {
			if (In_Bounds(anchor.X + dx[i], anchor.Y + dy[i])) {
				At(anchor.X + dx[i], anchor.Y + dy[i]).Overlay = new_ov;
			}
		}

		int const step_x = ew ? 1 : 0;
		int const step_y = ew ? 0 : 1;
		if (neighbor_mode & 1) {
			Update_Neighbor_Piece(anchor.X - step_x, anchor.Y - step_y, family, ew);
		}
		if (neighbor_mode & 2) {
			Update_Neighbor_Piece(anchor.X + step_x, anchor.Y + step_y, family, ew);
		}
		return(destroyed);
	}

	void Update_Neighbor_Piece(int ax, int ay, LowBridgeFamily family, bool ew)
	{
		if (!In_Bounds(ax, ay) || !LowBridge::Same_Span_Overlay(At(ax, ay).Overlay, family, ew)) {
			return;
		}
		int const cur_pid = Low_Bridge_Piece_Index(At(ax, ay).Overlay);
		int const step_x = ew ? 1 : 0;
		int const step_y = ew ? 0 : 1;
		int const pid_neg = (In_Bounds(ax - step_x, ay - step_y) && LowBridge::Same_Span_Overlay(At(ax - step_x, ay - step_y).Overlay, family, ew))
			? Low_Bridge_Piece_Index(At(ax - step_x, ay - step_y).Overlay) : 0;
		int const pid_pos = (In_Bounds(ax + step_x, ay + step_y) && LowBridge::Same_Span_Overlay(At(ax + step_x, ay + step_y).Overlay, family, ew))
			? Low_Bridge_Piece_Index(At(ax + step_x, ay + step_y).Overlay) : 0;
		int const mask = LowBridge::Neighbor_Mask(pid_neg, pid_pos, ew);
		int const new_pid = LowBridge::Damage_Piece_Next(cur_pid, mask, ew);
		if (new_pid == 0) {
			return;
		}
		int dx[3], dy[3], count = 0;
		LowBridge::Lane_Offsets(family, ew, count, dx, dy);
		OverlayType const new_ov = Low_Bridge_Piece_Overlay(family, new_pid);
		for (int i = 0; i < count; i++) {
			if (In_Bounds(ax + dx[i], ay + dy[i])) {
				At(ax + dx[i], ay + dy[i]).Overlay = new_ov;
			}
		}
	}

	bool Repair_From_Hut(int hut_x, int hut_y)
	{
		if (!LowBridge::Can_Repair_Low_From_Hut(hut_x, hut_y,
			[&](int px, int py) { return(In_Bounds(px, py)); },
			[&](int px, int py) { return(At(px, py).Overlay); })) {
			return(false);
		}
		// Locate first low bridge cell in 5x5 like MapClass::Repair_Bridge.
		int bx = -1, by = -1;
		for (int dx = -2; dx <= 2 && bx < 0; dx++) {
			for (int dy = -2; dy <= 2; dy++) {
				if (In_Bounds(hut_x + dx, hut_y + dy) && Overlay_Is_Any_Low_Bridge(At(hut_x + dx, hut_y + dy).Overlay)) {
					bx = hut_x + dx;
					by = hut_y + dy;
					break;
				}
			}
		}
		if (bx < 0) return(false);

		OverlayType const ov = At(bx, by).Overlay;
		LowBridgeFamily const family = Low_Bridge_Family(ov);
		bool const ew = Low_Bridge_Is_EW(ov);
		LowBridge::Coord const anchor = LowBridge::Anchor_Cell(bx, by, family, ew,
			[&](int px, int py, unsigned char & data) -> OverlayType {
				if (!In_Bounds(px, py)) { data = 0; return(OVERLAY_NONE); }
				data = At(px, py).OverlayData;
				return(At(px, py).Overlay);
			});

		int const step_x = ew ? 1 : 0;
		int const step_y = ew ? 0 : 1;
		int wx = anchor.X;
		int wy = anchor.Y;
		while (In_Bounds(wx - step_x, wy - step_y) && LowBridge::Same_Span_Overlay(At(wx - step_x, wy - step_y).Overlay, family, ew)) {
			wx -= step_x;
			wy -= step_y;
		}
		uint32_t rng = 0x12345678u;
		while (In_Bounds(wx, wy) && LowBridge::Same_Span_Overlay(At(wx, wy).Overlay, family, ew)) {
			rng = rng * 1664525u + 1013904223u;
			int const pid = Low_Bridge_Piece_Index(At(wx, wy).Overlay);
			int const new_pid = LowBridge::Repair_Piece_Next(pid, ew, static_cast<int>((rng >> 16) & 3));
			OverlayType const new_ov = Low_Bridge_Piece_Overlay(family, new_pid);
			int dx[3], dy[3], count = 0;
			LowBridge::Lane_Offsets(family, ew, count, dx, dy);
			for (int i = 0; i < count; i++) {
				if (In_Bounds(wx + dx[i], wy + dy[i])) {
					At(wx + dx[i], wy + dy[i]).Overlay = new_ov;
				}
			}
			wx += step_x;
			wy += step_y;
		}
		return(true);
	}
};

std::string Upper(std::string s)
{
	for (char & c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	return(s);
}

std::string Trim(std::string const & s)
{
	size_t const a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return(std::string());
	size_t const b = s.find_last_not_of(" \t\r\n");
	return(s.substr(a, b - a + 1));
}

bool Parse_Ini(std::filesystem::path const & path,
	std::map<std::string, std::vector<std::pair<std::string, std::string>>> & ordered_sections,
	std::map<std::string, std::map<std::string, std::string>> & map_sections)
{
	std::ifstream in(path);
	if (!in) return(false);
	std::string line, cur_sec;
	while (std::getline(in, line)) {
		size_t const com = line.find(';');
		if (com != std::string::npos) line.erase(com);
		line = Trim(line);
		if (line.empty()) continue;
		if (line.front() == '[') {
			size_t const close = line.find(']');
			cur_sec = Upper(Trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
			continue;
		}
		size_t const eq = line.find('=');
		if (eq != std::string::npos && !cur_sec.empty()) {
			std::string const k = Upper(Trim(line.substr(0, eq)));
			std::string const v = Trim(line.substr(eq + 1));
			ordered_sections[cur_sec].push_back(std::make_pair(k, v));
			map_sections[cur_sec][k] = v;
		}
	}
	return(true);
}

std::string Read_File_Str(std::filesystem::path const & p)
{
	std::ifstream in(p, std::ios::binary);
	if (!in) return(std::string());
	std::ostringstream ss;
	ss << in.rdbuf();
	return(ss.str());
}

void Test_Slots_And_Predicates()
{
	Check(static_cast<int>(OVERLAY_CRATE) == 179, "OVERLAY_CRATE stays at slot 179");
	Check(static_cast<int>(OVERLAY_NARROW_LOWBRIDGE_01) == 180, "OVERLAY_NARROW_LOWBRIDGE_01 starts immediately after CRATE at 180");
	Check(static_cast<int>(OVERLAY_NARROW_LOWBRIDGE_28) == 207, "OVERLAY_NARROW_LOWBRIDGE_28 ends at 207");
	Check(static_cast<int>(OVERLAY_NARROW_LOWBRIDGE_E1) == 208, "OVERLAY_NARROW_LOWBRIDGE_E1 starts at 208");
	Check(static_cast<int>(OVERLAY_NARROW_LOWBRIDGE_E4) == 211, "OVERLAY_NARROW_LOWBRIDGE_E4 ends at 211");
	Check(static_cast<int>(OVERLAY_SINGLE_LOWBRIDGE_01) == 212 && static_cast<int>(OVERLAY_SINGLE_LOWBRIDGE_28) == 239 &&
		static_cast<int>(OVERLAY_SINGLE_LOWBRIDGE_E4) == 243, "OLOBRDG01..28 and OLOBRDGE1..4 take slots 212..243");
	Check(static_cast<int>(OVERLAY_COUNT) == 251 && static_cast<int>(OVERLAY_COUNT) <= 254, "OVERLAY_COUNT == 251 fits inside 1-byte OverlayPack serialization");

	bool predicates_ok = true;
	for (int i = 1; i <= 28; i++) {
		OverlayType const w = Low_Bridge_Piece_Overlay(LowBridgeFamily::Wide, i);
		OverlayType const n = Low_Bridge_Piece_Overlay(LowBridgeFamily::Narrow, i);
		OverlayType const o = Low_Bridge_Piece_Overlay(LowBridgeFamily::Single, i);
		if (!Overlay_Is_Single_Low_Bridge(o) || Overlay_Is_Narrow_Low_Bridge(o) || Overlay_Is_Wide_Low_Bridge(o) || !Overlay_Is_Any_Low_Bridge(o)) predicates_ok = false;
		if (Low_Bridge_Span_Width(o) != 1 || Low_Bridge_Piece_Index(o) != i || Low_Bridge_Is_EW(o) != Low_Bridge_Is_EW(n)) predicates_ok = false;
		if (Overlay_Same_Low_Bridge_Family(o, n) || Overlay_Is_Standing_Low_Bridge(o) != (i <= 26)) predicates_ok = false;
		if (!Overlay_Is_Wide_Low_Bridge(w) || Overlay_Is_Narrow_Low_Bridge(w) || !Overlay_Is_Any_Low_Bridge(w)) predicates_ok = false;
		if (!Overlay_Is_Narrow_Low_Bridge(n) || Overlay_Is_Wide_Low_Bridge(n) || !Overlay_Is_Any_Low_Bridge(n)) predicates_ok = false;
		if (Low_Bridge_Span_Width(w) != 3 || Low_Bridge_Span_Width(n) != 2) predicates_ok = false;
		if (Low_Bridge_Piece_Index(w) != i || Low_Bridge_Piece_Index(n) != i) predicates_ok = false;
		if (Overlay_Same_Low_Bridge_Family(w, n)) predicates_ok = false;
		bool const standing = (i <= 26);
		if (Overlay_Is_Standing_Low_Bridge(w) != standing || Overlay_Is_Standing_Low_Bridge(n) != standing) predicates_ok = false;
		bool const expected_ew = (i <= 9) || (i >= 19 && i <= 22) || (i == 27);
		if (Low_Bridge_Is_EW(n) != expected_ew || Low_Bridge_Is_NS(n) != !expected_ew) predicates_ok = false;
		if (DamageLook::Low_Bridge_Look(Low_Bridge_Piece_Index(n)).Stage != DamageLook::Low_Bridge_Look(i).Stage) predicates_ok = false;
		if (BridgeBuild::Low_Piece_Comes_In(i) != (i == 27 || i == 28)) predicates_ok = false;
	}
	Check(predicates_ok, "all 28 wide/2-lane/1-lane low bridge predicates, span widths, axis & DamageLook/BridgeBuild agree");

	Check(Low_Bridge_Span_Width(OVERLAY_NARROW_LOWBRIDGE_E1) == 2 && Low_Bridge_Span_Width(OVERLAY_LOWBRIDGE_FAKE_END1) == 3, "fake-end span width distinguishes 2-lane vs 3-lane");
	Check(Low_Bridge_Span_Width(OVERLAY_CRATE) == 0 && !Overlay_Is_Any_Low_Bridge(OVERLAY_NARROW_LOWBRIDGE_E1), "non-bridge and fake-end overlays excluded cleanly");
	Check(Low_Bridge_Span_Width(OVERLAY_SINGLE_LOWBRIDGE_E1) == 1 && Low_Bridge_End_Index(OVERLAY_SINGLE_LOWBRIDGE_E4) == 4 &&
		Low_Bridge_End_Index(OVERLAY_NARROW_LOWBRIDGE_E2) == 2 && Low_Bridge_End_Index(OVERLAY_LOWBRIDGE_FAKE_END3) == 3 &&
		Low_Bridge_End_Index(OVERLAY_SINGLE_LOWBRIDGE_28) == 0, "shore end helpers of the three families decode");
}

void Test_2Lane_Vs_3Lane_And_Repair_RoundTrip()
{
	// 1. Place EW 2-lane narrow bridge (y = 10..11, x = 5..9: 21, 01, 02, 03, 19)
	TestGrid g(32, 32);
	for (int x = 5; x <= 9; x++) {
		OverlayType const ov = (x == 5) ? OVERLAY_NARROW_LOWBRIDGE_21
			: (x == 9) ? OVERLAY_NARROW_LOWBRIDGE_19
			: static_cast<OverlayType>(OVERLAY_NARROW_LOWBRIDGE_01 + (x % 4));
		g.Set_Bridge_Cell(x, 10, ov, 0);
		g.Set_Bridge_Cell(x, 11, ov, 1);
	}

	// Verify isolation against both an adjacent touching 2-lane bridge and a parallel 3-lane bridge.
	{
		TestGrid iso(32, 32);
		for (int x = 5; x <= 9; x++) {
			OverlayType const nov = (x == 5) ? OVERLAY_NARROW_LOWBRIDGE_21
				: (x == 9) ? OVERLAY_NARROW_LOWBRIDGE_19
				: OVERLAY_NARROW_LOWBRIDGE_02;
			OverlayType const wov = (x == 5) ? OVERLAY_LOWBRIDGE_21
				: (x == 9) ? OVERLAY_LOWBRIDGE_19
				: OVERLAY_LOWBRIDGE_04;
			iso.Set_Bridge_Cell(x, 8, nov, 0);
			iso.Set_Bridge_Cell(x, 9, nov, 1);
			iso.Set_Bridge_Cell(x, 10, nov, 0);
			iso.Set_Bridge_Cell(x, 11, nov, 1);
			for (int dy = 0; dy < 3; dy++) {
				iso.Set_Bridge_Cell(x, 13 + dy, wov, static_cast<unsigned char>(dy));
			}
		}
		iso.Hit_Low_Bridge(7, 11);
		Check(iso.At(7, 8).Overlay == OVERLAY_NARROW_LOWBRIDGE_02 && iso.At(7, 9).Overlay == OVERLAY_NARROW_LOWBRIDGE_02 &&
			iso.At(7, 12).Overlay == OVERLAY_NONE && iso.At(7, 14).Overlay == OVERLAY_LOWBRIDGE_04,
			"EW 2-lane hit leaves touching parallel 2-lane and wide 3-lane spans uncorrupted");
	}

	// Hit lane 1 (y=11, x=7) of y=10..11 narrow bridge
	bool const d1 = g.Hit_Low_Bridge(7, 11);
	Check(!d1 && g.At(7, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_07 && g.At(7, 11).Overlay == OVERLAY_NARROW_LOWBRIDGE_07,
		"EW 2-lane first hit damages both lanes (07) via lane 1 anchor");
	Check(g.At(6, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_06 && g.At(8, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_05,
		"EW 2-lane first hit propagates cracked flanks (06 west, 05 east)");

	// Second hit collapses middle x=7
	Check(!g.Repair_From_Hut(5, 12), "CABHUT refuses repair while 2-lane span is still standing (07)");
	bool const d2 = g.Hit_Low_Bridge(7, 10);
	Check(d2 && g.At(7, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_27 && g.At(7, 11).Overlay == OVERLAY_NARROW_LOWBRIDGE_27,
		"EW 2-lane second hit collapses both lanes to destroyed gap (27)");
	Check(!Overlay_Is_Standing_Low_Bridge(g.At(7, 10).Overlay) && !Overlay_Is_Standing_Low_Bridge(g.At(7, 11).Overlay),
		"destroyed 2-lane gap cells are non-standing (water beneath impassable)");
	Check(g.At(6, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_09 && g.At(8, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_08,
		"EW 2-lane collapse shears west flank (09) and east flank (08)");
	Check(g.At(7, 9).Overlay == OVERLAY_NONE && g.At(7, 12).Overlay == OVERLAY_NONE,
		"EW 2-lane collapse leaves lateral neighbors (9 and 12) untouched");

	// Hit abutment 19 -> 20, verify it survives as abutment and repairs cleanly
	g.Hit_Low_Bridge(9, 11);
	Check(g.At(9, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_20 && g.At(9, 11).Overlay == OVERLAY_NARROW_LOWBRIDGE_20,
		"EW 2-lane abutment (19) degrades to (20)");

	Check(!g.Repair_From_Hut(2, 10), "CABHUT beyond 5x5 range does not see collapsed 2-lane bridge");
	Check(g.Repair_From_Hut(4, 12), "CABHUT within 5x5 of lane 1 detects & repairs collapsed 2-lane EW span");
	bool ew_repaired_ok = true;
	for (int x = 5; x <= 9; x++) {
		for (int l = 0; l < 2; l++) {
			OverlayType const ov = g.At(x, 10 + l).Overlay;
			if (!Overlay_Is_Narrow_Low_Bridge(ov) || !Overlay_Is_Standing_Low_Bridge(ov)) ew_repaired_ok = false;
			if (g.At(x, 10 + l).OverlayData != static_cast<unsigned char>(l)) ew_repaired_ok = false;
		}
	}
	Check(ew_repaired_ok && g.At(9, 10).Overlay == OVERLAY_NARROW_LOWBRIDGE_19 && !g.Repair_From_Hut(4, 12),
		"EW 2-lane CABHUT repair restores intact abutments, standing planks & OverlayData 0..1");

	// 2. Test NS 2-lane narrow bridge collapse + repair round-trip (x = 18..19, y = 4..8: 23, 10, 11, 12, 25)
	for (int y = 4; y <= 8; y++) {
		OverlayType const ov = (y == 4) ? OVERLAY_NARROW_LOWBRIDGE_23
			: (y == 8) ? OVERLAY_NARROW_LOWBRIDGE_25
			: static_cast<OverlayType>(OVERLAY_NARROW_LOWBRIDGE_10 + (y % 4));
		g.Set_Bridge_Cell(18, y, ov, 0);
		g.Set_Bridge_Cell(19, y, ov, 1);
	}
	Check(!g.Hit_Low_Bridge(19, 6) && g.At(18, 6).Overlay == OVERLAY_NARROW_LOWBRIDGE_16 &&
		g.At(18, 5).Overlay == OVERLAY_NARROW_LOWBRIDGE_14 && g.At(18, 7).Overlay == OVERLAY_NARROW_LOWBRIDGE_15,
		"NS 2-lane first hit sets middle (16) and cracked flanks (14 north, 15 south)");
	Check(g.Hit_Low_Bridge(18, 6) && g.At(18, 6).Overlay == OVERLAY_NARROW_LOWBRIDGE_28 && g.At(19, 6).Overlay == OVERLAY_NARROW_LOWBRIDGE_28 &&
		g.At(18, 5).Overlay == OVERLAY_NARROW_LOWBRIDGE_17 && g.At(18, 7).Overlay == OVERLAY_NARROW_LOWBRIDGE_18,
		"NS 2-lane second hit collapses middle (28) and shears north (17) / south (18)");
	Check(g.At(17, 6).Overlay == OVERLAY_NONE && g.At(20, 6).Overlay == OVERLAY_NONE,
		"NS 2-lane collapse never touches lateral neighbors (17 or 20)");
	Check(g.Repair_From_Hut(20, 4) && g.At(18, 6).Overlay != OVERLAY_NARROW_LOWBRIDGE_28 && Overlay_Is_Standing_Low_Bridge(g.At(19, 6).Overlay),
		"NS 2-lane CABHUT repair restores intact passable bridge across both lanes");
}

void Test_1Lane_Bridge()
{
	// A 1-lane bridge in each axis, with another 1-lane bridge touching the east-west one on each side.
	for (int axis = 0; axis < 2; axis++) {
		bool const ew = (axis == 0);
		TestGrid g(32, 32);
		auto cell = [&](int along, int across) -> TestCell & { return(ew ? g.At(along, across) : g.At(across, along)); };
		auto put = [&](int across) {
			for (int i = 5; i <= 9; i++) {
				int const pid = ew ? ((i == 5) ? 21 : (i == 9) ? 19 : 1 + (i % 4)) : ((i == 5) ? 23 : (i == 9) ? 25 : 10 + (i % 4));
				g.Set_Bridge_Cell(ew ? i : across, ew ? across : i, Low_Bridge_Piece_Overlay(LowBridgeFamily::Single, pid), 0);
			}
		};
		put(9);
		put(10);
		put(11);
		int const damaged = ew ? 7 : 16;
		int const gap = ew ? 27 : 28;
		auto pid_at = [&](int along, int across) { return(Low_Bridge_Piece_Index(cell(along, across).Overlay)); };
		bool const d1 = ew ? g.Hit_Low_Bridge(7, 10) : g.Hit_Low_Bridge(10, 7);
		Check(!d1 && pid_at(7, 10) == damaged, "first hit on a 1-lane bridge damages its one cell");
		bool const d2 = ew ? g.Hit_Low_Bridge(7, 10) : g.Hit_Low_Bridge(10, 7);
		Check(d2 && pid_at(7, 10) == gap && !Overlay_Is_Standing_Low_Bridge(cell(7, 10).Overlay), "second hit opens the gap");
		Check(pid_at(6, 10) == (ew ? 9 : 17) && pid_at(8, 10) == (ew ? 8 : 18), "the pieces either side of the gap become broken ends");
		bool beside_ok = true;
		for (int i = 5; i <= 9; i++) {
			int const pid = ew ? ((i == 5) ? 21 : (i == 9) ? 19 : 1 + (i % 4)) : ((i == 5) ? 23 : (i == 9) ? 25 : 10 + (i % 4));
			if (pid_at(i, 9) != pid || pid_at(i, 11) != pid) beside_ok = false;
		}
		Check(beside_ok, "touching parallel 1-lane bridges keep every piece");
	}

	TestGrid g(32, 32);
	for (int x = 5; x <= 9; x++) {
		g.Set_Bridge_Cell(x, 10, Low_Bridge_Piece_Overlay(LowBridgeFamily::Single, (x == 5) ? 21 : (x == 9) ? 19 : 2), 0);
	}
	g.Hit_Low_Bridge(7, 10);
	g.Hit_Low_Bridge(7, 10);
	bool repaired = g.Repair_From_Hut(4, 12);
	for (int x = 5; x <= 9; x++) {
		if (!Overlay_Is_Single_Low_Bridge(g.At(x, 10).Overlay) || !Overlay_Is_Standing_Low_Bridge(g.At(x, 10).Overlay)) repaired = false;
		if (g.At(x, 9).Overlay != OVERLAY_NONE || g.At(x, 11).Overlay != OVERLAY_NONE) repaired = false;
	}
	Check(repaired, "hut repair restores a 1-lane bridge and writes no cell beside it");
}

void Test_Mapgen_Dirt_Road_Crossings()
{
	auto run_plan = [](TestGrid const & g, int sx, int sy, int dx, int dy, int lanes, int & out_lead, int & out_wlen,
		LowBridge::Box & out_b, bool & out_h, LowBridge::Box & hut_near, LowBridge::Box & hut_far) {
		return(LowBridge::Plan_Narrow_Crossing(
			sx, sy, dx, dy, lanes,
			[&](int px, int py) { return(g.In_Bounds(px, py)); },
			[&](int px, int py, int & h, OverlayType & ov, bool & ic, bool & iw, bool & occ, bool & cl, bool & br, bool & inv) {
				TestCell const & c = g.At(px, py);
				h = c.Height; ov = c.Overlay; ic = c.Clear; iw = c.Water;
				occ = c.Occupier; cl = c.Cliff; br = c.Bridge; inv = c.Inviolate;
			},
			out_lead, out_wlen, out_b, out_h, hut_near, hut_far));
	};

	// EW crossing: clear bank at x=6..8, river at x=9..12, clear far bank at x=13..20 (lanes y=10..11)
	TestGrid mg(32, 32);
	for (int y = 0; y < 32; y++) {
		for (int x = 9; x <= 12; x++) {
			mg.At(x, y).Clear = false;
			mg.At(x, y).Water = true;
		}
	}
	int lead = 0, wlen = 0;
	bool horiz = false;
	LowBridge::Box b{}, h_near{}, h_far{};
	bool const ew_ok = run_plan(mg, 6, 10, 1, 0, 2, lead, wlen, b, horiz, h_near, h_far);
	Check(ew_ok && horiz && lead == 3 && wlen == 4 && b.X == 8 && b.Y == 10 && b.Width == 6 && b.Height == 2,
		"mapgen plans 2-lane EW narrow bridge (width=6, lanes=2) across 4-cell river");

	// Verify every candidate cell in CABHUT boxes is within Chebyshev distance <= 2 of the bridge box.
	auto hut_box_within_2 = [](LowBridge::Box const & hb, LowBridge::Box const & bridge) -> bool {
		for (int y = hb.Y; y < hb.Y + hb.Height + 1; y++) {
			for (int x = hb.X; x < hb.X + hb.Width + 1; x++) {
				int const cx = std::clamp(x, bridge.X, bridge.X + bridge.Width - 1);
				int const cy = std::clamp(y, bridge.Y, bridge.Y + bridge.Height - 1);
				if (std::max(std::abs(x - cx), std::abs(y - cy)) > 2) return(false);
			}
		}
		return(true);
	};
	Check(hut_box_within_2(h_near, b) && hut_box_within_2(h_far, b),
		"EW CABHUT search boxes stay strictly within Chebyshev distance <= 2 of bridge");

	// NS crossing: clear bank y=18..17, river y=14..16 (3 cells), far bank y=13..8 (lanes x=15..16)
	TestGrid mg_ns(32, 32);
	for (int x = 0; x < 32; x++) {
		for (int y = 14; y <= 16; y++) {
			mg_ns.At(x, y).Clear = false;
			mg_ns.At(x, y).Water = true;
		}
	}
	bool const ns_ok = run_plan(mg_ns, 15, 19, 0, -1, 2, lead, wlen, b, horiz, h_near, h_far);
	Check(ns_ok && !horiz && lead == 3 && wlen == 3 && b.X == 15 && b.Y == 13 && b.Width == 2 && b.Height == 5,
		"mapgen plans 2-lane NS narrow bridge (lanes=2, height=5) northward across 3-cell river");
	Check(hut_box_within_2(h_near, b) && hut_box_within_2(h_far, b),
		"NS CABHUT search boxes stay strictly within Chebyshev distance <= 2 of bridge");

	// Reject parallel adjacent bridge within 1 cell laterally & reject height mismatch & reject >12-cell river
	mg.At(9, 12).Overlay = OVERLAY_LOWBRIDGE_01;
	Check(!run_plan(mg, 6, 10, 1, 0, 2, lead, wlen, b, horiz, h_near, h_far),
		"mapgen rejects 2-lane crossing bordering an existing low bridge");
	mg.At(9, 12).Overlay = OVERLAY_NONE;
	mg.At(13, 10).Height = 2;
	Check(!run_plan(mg, 6, 10, 1, 0, 2, lead, wlen, b, horiz, h_near, h_far),
		"mapgen rejects crossing with mismatched bank elevation");

	// Uneven banks: the far bank of the second lane lies one cell further, so only one lane fits.
	TestGrid step(32, 32);
	for (int y = 0; y < 32; y++) {
		for (int x = 9; x <= (y == 11 ? 13 : 12); x++) {
			step.At(x, y).Clear = false;
			step.At(x, y).Water = true;
		}
	}
	Check(!run_plan(step, 6, 10, 1, 0, 2, lead, wlen, b, horiz, h_near, h_far), "mapgen rejects 2-lane crossing between uneven banks");
	Check(run_plan(step, 6, 10, 1, 0, 1, lead, wlen, b, horiz, h_near, h_far) && b.X == 8 && b.Y == 10 && b.Width == 6 && b.Height == 1,
		"mapgen plans a 1-lane crossing on the first lane of uneven banks");
	Check(hut_box_within_2(h_near, b) && hut_box_within_2(h_far, b), "1-lane CABHUT search boxes stay within reach of the bridge");
	Check(run_plan(step, 6, 11, 1, 0, 1, lead, wlen, b, horiz, h_near, h_far) && b.Y == 11 && b.Width == 7 && b.Height == 1,
		"mapgen plans a 1-lane crossing on the second lane of uneven banks");
	step.At(9, 11).Overlay = OVERLAY_NARROW_LOWBRIDGE_01;
	Check(!run_plan(step, 6, 10, 1, 0, 1, lead, wlen, b, horiz, h_near, h_far), "mapgen rejects a 1-lane crossing touching another low bridge");

	// Source check: wide paved crossings stay on LOBRDG while rural roads call narrow crossing helper under Definitive guard.
	std::filesystem::path const mapgen_src = std::filesystem::path(OPENTS_SOURCE_DIR) / "code" / "mapgen.cpp";
	std::string const src = Read_File_Str(mapgen_src);
	Check(!src.empty()
		&& src.find("Map[Cell(x, y)].Overlay = OVERLAY_LOWBRIDGE_21;") != std::string::npos
		&& src.find("Bridge_Rural_Road_Water_Crossings") != std::string::npos
		&& src.find("Low_Bridge_Piece_Overlay(family, horizontal ? 21 : 23)") != std::string::npos
		&& src.find("Rulesets::Is_Definitive()") != std::string::npos,
		"mapgen.cpp keeps wide paved crossings on LOBRDG and gates NLOBRDG dirt-road bridges cleanly");
}

void Test_Ini_And_Asset_Contracts()
{
	std::filesystem::path const src_root(OPENTS_SOURCE_DIR);
	std::vector<std::filesystem::path> dev_candidates = {
		src_root.parent_path(),
		src_root.parent_path().parent_path()
	};
	if (char const * env_dev = std::getenv("SUN_DEV_DIR")) {
		if (*env_dev != '\0') dev_candidates.insert(dev_candidates.begin(), std::filesystem::path(env_dev));
	}

	std::filesystem::path yr_path;
	std::filesystem::path pcache_dir;
	for (auto const & dc : dev_candidates) {
		auto const yr = dc / "game-src" / "EXPAND99" / "YRPARITY.INI";
		if (std::filesystem::exists(yr)) {
			yr_path = yr;
			pcache_dir = dc / "game-src" / "PCACHE";
			break;
		}
	}

	std::vector<std::filesystem::path> game_candidates;
	if (char const * env_game = std::getenv("OPENTS_GAME_DIR")) {
		if (*env_game != '\0') game_candidates.push_back(std::filesystem::path(env_game));
	}
	if (char const * env_sun = std::getenv("SUN_GAME_DIR")) {
		if (*env_sun != '\0') game_candidates.push_back(std::filesystem::path(env_sun));
	}
	game_candidates.push_back(src_root.parent_path());
	game_candidates.push_back(src_root.parent_path().parent_path().parent_path() / "SUN");
	if (!yr_path.empty()) {
		game_candidates.push_back(yr_path.parent_path().parent_path().parent_path().parent_path() / "SUN");
	}

	std::filesystem::path rules_path;
	for (auto const & gc : game_candidates) {
		auto const rp = gc / "rules.ini";
		if (std::filesystem::exists(rp)) {
			rules_path = rp;
			break;
		}
	}

	if (rules_path.empty() || yr_path.empty()) {
		std::printf("%-72s %s\n", "live rules.ini/YRPARITY.INI not present, asset contract scan", "skipped");
		return;
	}

	std::map<std::string, std::vector<std::pair<std::string, std::string>>> r_ord, y_ord;
	std::map<std::string, std::map<std::string, std::string>> r_map, y_map;
	Check(Parse_Ini(rules_path, r_ord, r_map) && Parse_Ini(yr_path, y_ord, y_map), "read rules.ini and YRPARITY.INI");

	std::vector<std::string> ov_list;
	for (auto const & kv : r_ord["OVERLAYTYPES"]) ov_list.push_back(Upper(kv.second));
	Check(ov_list.size() == 180 && ov_list.back() == "CRATE", "rules.ini loads 180 stock overlays ending with CRATE (179)");

	for (auto const & kv : y_ord["OVERLAYTYPES"]) ov_list.push_back(Upper(kv.second));
	// The 1-lane set is added to the game data at its release step; data without it still has the 2-lane set right.
	bool const has_single = (ov_list.size() != static_cast<size_t>(OVERLAY_SINGLE_LOWBRIDGE_01));
	Check(ov_list.size() == static_cast<size_t>(OVERLAY_COUNT) || !has_single,
		"merged rules.ini + YRPARITY.INI overlay list matches C++ OVERLAY_COUNT");
	if (!has_single) {
		std::printf("%-72s %s\n", "game data without the OLOBRDG set, its contract scan", "skipped");
	}

	struct FamilyData { char const * Stem; LowBridgeFamily Family; OverlayType FirstEnd; };
	FamilyData const families[2] = {
		{"NLOBRDG", LowBridgeFamily::Narrow, OVERLAY_NARROW_LOWBRIDGE_E1},
		{"OLOBRDG", LowBridgeFamily::Single, OVERLAY_SINGLE_LOWBRIDGE_E1},
	};
	for (int f = 0; f < (has_single ? 2 : 1); f++) {
		bool names_match = (ov_list.size() >= static_cast<size_t>(families[f].FirstEnd) + 4);
		bool ini_flags_ok = true;
		int ok_shps = 0;
		for (int i = 1; i <= 32 && names_match; i++) {
			bool const end = (i > 28);
			char buf[16];
			if (end) {
				std::snprintf(buf, sizeof(buf), "%sE%d", families[f].Stem, i - 28);
			} else {
				std::snprintf(buf, sizeof(buf), "%s%02d", families[f].Stem, i);
			}
			size_t const slot = end ? static_cast<size_t>(families[f].FirstEnd) + (i - 29)
				: static_cast<size_t>(Low_Bridge_Piece_Overlay(families[f].Family, i));
			if (ov_list[slot] != buf) names_match = false;
			auto it = y_map.find(buf);
			if (it == y_map.end()) { ini_flags_ok = false; break; }
			auto const & sec = it->second;
			if (sec.at("LAND") != "Road" || sec.at("THEATER") != "yes" || sec.at("DEMANDLOAD") != "true") ini_flags_ok = false;
			if (!end) {
				bool const stands = (i <= 26);
				if (sec.at("NOUSETILELANDTYPE") != (stands ? "true" : "false") || sec.at("RADARINVISIBLE") != (stands ? "false" : "true")) ini_flags_ok = false;
			}
			for (char const * theater : {"TEM", "SNO"}) {
				std::ifstream shp(pcache_dir / (std::string(buf) + "." + theater), std::ios::binary);
				uint16_t hdr[4] = {};
				if (shp.read(reinterpret_cast<char *>(hdr), sizeof(hdr)) && hdr[0] == 0 && hdr[1] == 144 && hdr[2] == 96 && hdr[3] == (end ? 2 : 6)) {
					ok_shps++;
				}
			}
		}
		std::printf("%s\n", families[f].Stem);
		Check(names_match, "YRPARITY.INI [OverlayTypes] order matches the C++ enum slots");
		Check(ini_flags_ok, "piece and shore end flags match the standing and gap rules");
		if (std::filesystem::exists(pcache_dir)) {
			Check(ok_shps == 64, "PCACHE holds all 64 SHPs of the family with valid 144x96 headers");
		}
	}
}

} // namespace

int main()
{
	Test_Slots_And_Predicates();
	Test_2Lane_Vs_3Lane_And_Repair_RoundTrip();
	Test_1Lane_Bridge();
	Test_Mapgen_Dirt_Road_Crossings();
	Test_Ini_And_Asset_Contracts();
	return(Failures == 0 ? 0 : 1);
}
