// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "elevrail.h"
#include "halfcliff.h"
#include "lowbridge.h"
#include "maptext.h"
#include "overlay.hh"
#include "rmghut.h"
#include "suspension_math.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace LandPlan;

namespace {

int g_failures = 0;

#define CHECK(expr) do { \
	if (!(expr)) { \
		std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
		++g_failures; \
	} \
} while (0)

std::string Read_File_All(fs::path const & p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f) return {};
	std::ostringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

// -----------------------------------------------------------------------------
// Minimal JSON loader for shapes_<THEATRE>.json and keys_<THEATRE>.json
// -----------------------------------------------------------------------------

struct JsonCursor {
	std::string const & S;
	std::size_t P = 0;

	void Skip()
	{
		while (P < S.size() && (S[P] == ' ' || S[P] == '\t' || S[P] == '\r' || S[P] == '\n')) ++P;
	}
	bool Consume(char c)
	{
		Skip();
		if (P < S.size() && S[P] == c) { ++P; return true; }
		return false;
	}
	std::string String()
	{
		Skip();
		if (P >= S.size() || S[P] != '"') return {};
		++P;
		std::string out;
		while (P < S.size() && S[P] != '"') {
			if (S[P] == '\\' && P + 1 < S.size()) { ++P; out.push_back(S[P++]); }
			else out.push_back(S[P++]);
		}
		if (P < S.size()) ++P;
		return out;
	}
	int Int()
	{
		Skip();
		bool neg = false;
		if (P < S.size() && S[P] == '-') { neg = true; ++P; }
		int v = 0;
		while (P < S.size() && S[P] >= '0' && S[P] <= '9') { v = v * 10 + (S[P++] - '0'); }
		return neg ? -v : v;
	}
	bool Bool()
	{
		Skip();
		if (S.compare(P, 4, "true") == 0) { P += 4; return true; }
		if (S.compare(P, 5, "false") == 0) { P += 5; return false; }
		return false;
	}
	void Skip_Value()
	{
		Skip();
		if (P >= S.size()) return;
		if (S[P] == '"') { String(); return; }
		if (S[P] == '{') {
			++P;
			while (P < S.size() && !Consume('}')) {
				String(); Consume(':'); Skip_Value(); Consume(',');
			}
			return;
		}
		if (S[P] == '[') {
			++P;
			while (P < S.size() && !Consume(']')) {
				Skip_Value(); Consume(',');
			}
			return;
		}
		while (P < S.size() && S[P] != ',' && S[P] != '}' && S[P] != ']' && S[P] != ' ' && S[P] != '\r' && S[P] != '\n') ++P;
	}
};

Ground Parse_Ground(std::string const & s)
{
	if (s == "ROUGH") return Ground::ROUGH;
	if (s == "ROAD") return Ground::ROAD;
	if (s == "WATER") return Ground::WATER;
	if (s == "BEACH") return Ground::BEACH;
	if (s == "ROCK") return Ground::ROCK;
	if (s == "TUNNEL") return Ground::TUNNEL;
	if (s == "RAIL") return Ground::RAIL;
	if (s == "ICE") return Ground::ICE;
	if (s == "WEEDS") return Ground::WEEDS;
	return Ground::CLEAR;
}

bool Load_Real_Book(fs::path const & land_dir, std::string const & theatre, Book & book)
{
	std::string const keys_txt = Read_File_All(land_dir / ("keys_" + theatre + ".json"));
	std::string const shapes_txt = Read_File_All(land_dir / ("shapes_" + theatre + ".json"));
	if (keys_txt.empty() || shapes_txt.empty()) return false;

	book = Book{};
	book.Theatre = theatre;

	{
		JsonCursor jc{keys_txt};
		if (!jc.Consume('{')) return false;
		while (!jc.Consume('}')) {
			std::string k = jc.String();
			jc.Consume(':');
			int v = jc.Int();
			book.Keys[k] = v;
			jc.Consume(',');
		}
	}
	{
		JsonCursor jc{shapes_txt};
		if (!jc.Consume('{')) return false;
		while (!jc.Consume('}')) {
			std::string k = jc.String();
			jc.Consume(':');
			if (k == "sets" && jc.Consume('[')) {
				while (!jc.Consume(']')) {
					TileSet ts;
					if (jc.Consume('{')) {
						while (!jc.Consume('}')) {
							std::string fk = jc.String();
							jc.Consume(':');
							if (fk == "number") ts.Number = jc.Int();
							else if (fk == "name") ts.Name = jc.String();
							else if (fk == "first") ts.First = jc.Int();
							else if (fk == "count") ts.Count = jc.Int();
							else if (fk == "placeable") ts.Placeable = jc.Bool();
							else jc.Skip_Value();
							jc.Consume(',');
						}
					}
					book.Sets.push_back(std::move(ts));
					jc.Consume(',');
				}
			} else if (k == "tiles" && jc.Consume('[')) {
				while (!jc.Consume(']')) {
					int tid = -1;
					TileShape sh;
					if (jc.Consume('{')) {
						while (!jc.Consume('}')) {
							std::string fk = jc.String();
							jc.Consume(':');
							if (fk == "tile") tid = jc.Int();
							else if (fk == "width") sh.Width = jc.Int();
							else if (fk == "height") sh.Height = jc.Int();
							else if (fk == "subs" && jc.Consume('[')) {
								while (!jc.Consume(']')) {
									SubShape sub;
									if (jc.Consume('{')) {
										while (!jc.Consume('}')) {
											std::string sk = jc.String();
											jc.Consume(':');
											if (sk == "present") sub.Present = jc.Bool();
											else if (sk == "height") sub.Height = jc.Int();
											else if (sk == "kind") sub.Kind = Parse_Ground(jc.String());
											else if (sk == "ramp") sub.Ramp = jc.Int();
											else jc.Skip_Value();
											jc.Consume(',');
										}
									}
									sh.Subs.push_back(sub);
									jc.Consume(',');
								}
							} else {
								jc.Skip_Value();
							}
							jc.Consume(',');
						}
					}
					if (tid >= 0) {
						if (static_cast<std::size_t>(tid) >= book.Shapes.size()) {
							book.Shapes.resize(static_cast<std::size_t>(tid) + 1);
						}
						book.Shapes[static_cast<std::size_t>(tid)] = std::move(sh);
					}
					jc.Consume(',');
				}
			} else {
				jc.Skip_Value();
			}
			jc.Consume(',');
		}
	}
	return !book.Sets.empty() && !book.Shapes.empty();
}

// Hand-built synthetic book for standalone CI runs without external JSON files.
Book Make_Synthetic_Book()
{
	Book b;
	b.Theatre = "TEST";
	auto add_shape = [&](int id, int w, int h, std::vector<SubShape> subs) {
		if (static_cast<std::size_t>(id) >= b.Shapes.size()) b.Shapes.resize(static_cast<std::size_t>(id) + 1);
		b.Shapes[static_cast<std::size_t>(id)] = TileShape{w, h, std::move(subs)};
	};
	auto mk = [](int h, Ground g, bool p = true) { return SubShape{p, h, g, 0}; };

	b.Keys["ClearTile"] = 0;
	b.Sets.push_back({0, "Clear", 0, 1, true});
	add_shape(0, 1, 1, {mk(0, Ground::CLEAR)});

	b.Keys["WaterSet"] = 21;
	b.Sets.push_back({21, "Water", 333, 1, true});
	add_shape(333, 1, 1, {mk(0, Ground::WATER)});

	// BridgeSet (set 19, first 296, 16 tiles)
	b.Keys["BridgeSet"] = 19;
	b.Keys["BridgeTopLeft1"] = 1;
	b.Keys["BridgeTopLeft2"] = 2;
	b.Keys["BridgeBottomRight1"] = 3;
	b.Keys["BridgeTopRight1"] = 4;
	b.Keys["BridgeTopRight2"] = 5;
	b.Keys["BridgeBottomLeft1"] = 6;
	b.Keys["BridgeMiddle1"] = 7;
	b.Keys["BridgeMiddle2"] = 12;
	b.Sets.push_back({19, "Bridges", 296, 16, true});
	auto add_stock_bridge_set = [&](int first, Ground mid) {
		std::vector<SubShape> tl = {
			mk(4, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK),
			mk(4, Ground::ROAD), mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(4, mid),          mk(4, mid),          mk(0, Ground::ROCK),
			mk(4, Ground::ROAD), mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(4, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)
		};
		std::vector<SubShape> br = {
			mk(0, Ground::ROCK), mk(4, Ground::ROCK),
			mk(4, Ground::ROAD), mk(4, Ground::ROAD),
			mk(4, mid),          mk(4, mid),
			mk(4, Ground::ROAD), mk(4, Ground::ROAD),
			mk(0, Ground::ROCK), mk(4, Ground::ROCK)
		};
		std::vector<SubShape> tr = {
			mk(4, Ground::ROCK), mk(4, Ground::ROAD), mk(4, mid), mk(4, Ground::ROAD), mk(4, Ground::ROCK),
			mk(0, Ground::ROCK), mk(4, Ground::ROAD), mk(4, mid), mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)
		};
		std::vector<SubShape> bl = {
			mk(0, Ground::ROCK), mk(4, Ground::ROAD), mk(4, mid), mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(4, Ground::ROCK), mk(4, Ground::ROAD), mk(4, mid), mk(4, Ground::ROAD), mk(4, Ground::ROCK)
		};
		std::vector<SubShape> mew = {
			mk(0, Ground::ROCK), mk(0, Ground::ROCK),
			mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(4, mid),          mk(0, Ground::ROCK),
			mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(0, Ground::ROCK), mk(0, Ground::ROCK)
		};
		std::vector<SubShape> mns = {
			mk(0, Ground::ROCK, false), mk(4, Ground::ROAD), mk(4, mid), mk(4, Ground::ROAD), mk(0, Ground::ROCK),
			mk(0, Ground::ROCK),        mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)
		};
		add_shape(first + 0, 3, 5, tl);
		add_shape(first + 1, 3, 5, tl);
		add_shape(first + 2, 2, 5, br);
		add_shape(first + 3, 5, 3, tr);
		add_shape(first + 4, 5, 3, tr);
		add_shape(first + 5, 5, 2, bl);
		for (int i = 6; i <= 10; ++i) add_shape(first + i, 2, 5, mew);
		for (int i = 11; i <= 15; ++i) add_shape(first + i, 5, 2, mns);
	};
	add_stock_bridge_set(296, Ground::ROAD);

	b.Keys["TrainBridgeSet"] = 37;
	b.Sets.push_back({37, "TrainBridges", 566, 16, true});
	add_stock_bridge_set(566, Ground::RAIL);

	// NarrowBridgeSet (set 102, first 1380, 36 tiles)
	b.Keys["NarrowBridgeSet"] = 102;
	b.Sets.push_back({102, "Narrow Elevated Bridges", 1380, 36, true});
	auto add_narrow_group = [&](int first, int lanes, Ground g) {
		int const rows = lanes + 2;
		std::vector<SubShape> w(static_cast<std::size_t>(3 * rows));
		std::vector<SubShape> e(static_cast<std::size_t>(2 * rows));
		std::vector<SubShape> pew(static_cast<std::size_t>(2 * rows));
		for (int r = 0; r < rows; ++r) {
			bool const lane = (r >= 1 && r <= lanes);
			w[r * 3 + 0] = mk(4, lane ? g : Ground::ROCK);
			w[r * 3 + 1] = mk(lane ? 4 : 0, lane ? g : Ground::ROCK);
			w[r * 3 + 2] = mk(0, Ground::ROCK);
			e[r * 2 + 0] = mk(lane ? 4 : 0, lane ? g : Ground::ROCK);
			e[r * 2 + 1] = mk(4, lane ? g : Ground::ROCK);
			pew[r * 2 + 0] = mk(lane ? 4 : 0, lane ? g : Ground::ROCK);
			pew[r * 2 + 1] = mk(0, Ground::ROCK);
		}
		std::vector<SubShape> n(static_cast<std::size_t>(rows * 3));
		std::vector<SubShape> s(static_cast<std::size_t>(rows * 2));
		std::vector<SubShape> pns(static_cast<std::size_t>(rows * 2));
		for (int c = 0; c < rows; ++c) {
			bool const lane = (c >= 1 && c <= lanes);
			n[0 * rows + c] = mk(4, lane ? g : Ground::ROCK);
			n[1 * rows + c] = mk(lane ? 4 : 0, lane ? g : Ground::ROCK);
			n[2 * rows + c] = mk(0, Ground::ROCK);
			s[0 * rows + c] = mk(lane ? 4 : 0, lane ? g : Ground::ROCK);
			s[1 * rows + c] = mk(4, lane ? g : Ground::ROCK);
			pns[0 * rows + c] = mk(lane ? 4 : 0, lane ? g : Ground::ROCK, c != 0);
			pns[1 * rows + c] = mk(0, Ground::ROCK);
		}
		add_shape(first + 0, 3, rows, w);
		add_shape(first + 1, 2, rows, e);
		add_shape(first + 2, 2, rows, pew);
		add_shape(first + 3, rows, 3, n);
		add_shape(first + 4, rows, 2, s);
		add_shape(first + 5, rows, 2, pns);
	};
	add_narrow_group(1380, 2, Ground::ROAD);
	add_narrow_group(1392, 1, Ground::ROAD);
	add_narrow_group(1404, 2, Ground::RAIL);
	add_narrow_group(1410, 1, Ground::RAIL);

	// Suspension (set 180, first 5100, 12 tiles)
	b.Sets.push_back({180, "Suspension Bridges", 5100, 12, true});
	add_narrow_group(5100, 2, Ground::ROAD);
	add_shape(5106, 2, 4, b.Shape(5102).Subs);
	add_shape(5107, 4, 2, b.Shape(5105).Subs);
	std::vector<SubShape> blk = {mk(0, Ground::ROCK), mk(0, Ground::ROCK, false), mk(0, Ground::ROCK, false), mk(0, Ground::ROCK)};
	add_shape(5108, 1, 4, blk);
	add_shape(5109, 1, 4, blk);
	add_shape(5110, 4, 1, blk);
	add_shape(5111, 4, 1, blk);

	// Creeks (set 106) and Small Bridges (set 110)
	b.Sets.push_back({106, "Creeks", 1480, 2, true});
	add_shape(1480, 1, 1, {mk(0, Ground::WATER)});
	add_shape(1481, 1, 1, {mk(0, Ground::WATER)});
	b.Sets.push_back({110, "Small Bridges", 1690, 10, true});
	for (int i = 0; i < 10; ++i) {
		bool const ew = (i % 2) == 0;
		int const wide = (i == 2 || i == 3) ? 2 : 1;
		int const w = ew ? 3 : wide;
		int const h = ew ? wide : 3;
		add_shape(1690 + i, w, h, std::vector<SubShape>(static_cast<std::size_t>(w * h), mk(0, Ground::ROAD)));
	}
	return b;
}

int Choice_By_Name(std::vector<Choice> const & choices, std::string_view needle)
{
	for (Choice const & c : choices) {
		if (c.Name.find(needle) != std::string::npos) return c.Id;
	}
	return -1;
}

// Builds a test map with two high banks at `bank_h` separated by a valley [v0..v1] at `valley_h` (optional water).
MapLand::Land Make_Canyon(int w, int h, bool ew, int v0, int v1, int bank_h, int valley_h, int valley_tile = 0)
{
	MapLand::Land land;
	land.Create(w, h, "TEMPERATE", 0, static_cast<std::int8_t>(bank_h));
	int const ext = land.Extent();
	for (int y = 0; y < ext; ++y) {
		for (int x = 0; x < ext; ++x) {
			MapLand::Cell * c = land.Get(x, y);
			if (!c) continue;
			int const u = ew ? x : y;
			if (u >= v0 && u <= v1) {
				c->Height = static_cast<std::int8_t>(valley_h);
				c->Tile = valley_tile;
			}
		}
	}
	return land;
}

// Independent engine-rule verifier for stock high bridge Compute_Zone_Connections (map.cpp:3660-3775).
bool Verify_Stock_High_Span(MapLand::Land const & land, Book const & book, bool is_rail, bool ew, int deck_t, int anchor_near, int anchor_far)
{
	TileSet const * set = book.Set(is_rail ? "TrainBridgeSet" : "BridgeSet");
	if (!set) return false;
	int const base = set->First;
	OverlayType const ov = is_rail
		? (ew ? OVERLAY_RAIL_BRIDGE1 : OVERLAY_RAIL_BRIDGE2)
		: (ew ? OVERLAY_BRIDGE1 : OVERLAY_BRIDGE2);
	std::uint8_t const want_ovd = ew ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1;

	auto cell = [&](int u) -> MapLand::Cell const * {
		return ew ? land.Get(u, deck_t) : land.Get(deck_t, u);
	};
	MapLand::Cell const * cn = cell(anchor_near);
	MapLand::Cell const * cf = cell(anchor_far);
	if (!cn || !cf) return false;
	int const off_n = cn->Tile - base;
	int const off_f = cf->Tile - base;
	if (ew) {
		if ((off_n != 0 && off_n != 1) || cn->SubTile != 7) return false;
		if (off_f != 2 || cf->SubTile != 4) return false;
	} else {
		if ((off_n != 3 && off_n != 4) || cn->SubTile != 7) return false;
		if (off_f != 5 || cf->SubTile != 2) return false;
	}

	int span_run = 0;
	for (int u = anchor_near + 1; u < anchor_far; ++u) {
		MapLand::Cell const * c = cell(u);
		if (!c) return false;
		int const off = c->Tile - base;
		bool const is_pier_anchor = ew ? (off == 6 && c->SubTile == 4) : (off == 11 && c->SubTile == 2);
		if (is_pier_anchor) {
			if (span_run <= 0 || span_run >= 30) return false;
			span_run = 0;
			continue;
		}
		if (c->Overlay != static_cast<std::int32_t>(ov) || c->OverlayData != want_ovd) return false;
		++span_run;
	}
	return span_run > 0 && span_run < 30;
}

// Independent engine-rule verifier for CABHUT on a stock high bridge (map.cpp:12858, 5814).
bool Verify_Stock_Hut(MapLand::Land const & land, Book const & book, bool is_rail, Place hut)
{
	TileSet const * set = book.Set(is_rail ? "TrainBridgeSet" : "BridgeSet");
	if (!set) return false;
	int const base = set->First;
	bool found_end = false;
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			MapLand::Cell const * c = land.Get(hut.X + dx, hut.Y + dy);
			if (!c) continue;
			if (c->Tile >= base && c->Tile < base + 16) {
				int const off = c->Tile - base;
				found_end = (off >= 0 && off <= 5);
			}
		}
	}
	if (!found_end) return false;
	// Verify 8-ray walk up to 3 steps hits an IsUnderBridge cell.
	OverlayType const ov_ew = is_rail ? OVERLAY_RAIL_BRIDGE1 : OVERLAY_BRIDGE1;
	OverlayType const ov_ns = is_rail ? OVERLAY_RAIL_BRIDGE2 : OVERLAY_BRIDGE2;
	auto is_under = [&](int x, int y) {
		for (int d = -1; d <= 2; ++d) {
			if (MapLand::Cell const * c = land.Get(x, y + d); c && c->Overlay == static_cast<std::int32_t>(ov_ew)) return true;
			if (MapLand::Cell const * c = land.Get(x + d, y); c && c->Overlay == static_cast<std::int32_t>(ov_ns)) return true;
		}
		return false;
	};
	for (int dir = 0; dir < 8; ++dir) {
		Place p = hut;
		for (int step = 1; step <= 3; ++step) {
			p = MapLand::Adjacent(p, dir);
			if (is_under(p.X, p.Y)) return true;
		}
	}
	return false;
}

void Test_Synthetic_All_Kinds(Book const & book)
{
	std::vector<Choice> const choices = Bridge_Choices(book);
	int const id_high_road = Choice_By_Name(choices, "High road");
	int const id_high_rail = Choice_By_Name(choices, "High rail");
	int const id_two_road = Choice_By_Name(choices, "Two-lane concrete");
	int const id_truss_road = Choice_By_Name(choices, "One-lane truss");
	int const id_two_rail = Choice_By_Name(choices, "Two-track rail");
	int const id_truss_rail = Choice_By_Name(choices, "One-track rail");
	int const id_susp = Choice_By_Name(choices, "Suspension");
	int const id_low3 = Choice_By_Name(choices, "Low bridge (3");
	int const id_low2 = Choice_By_Name(choices, "Low bridge (2");
	int const id_low1 = Choice_By_Name(choices, "Low bridge (1");
	int const id_creek1 = Choice_By_Name(choices, "Stone creek");
	int const id_creek2 = Choice_By_Name(choices, "Wide creek");
	int const id_erail_lo = Choice_By_Name(choices, "Low elevated");
	int const id_erail_hi = Choice_By_Name(choices, "High elevated");

	CHECK(id_high_road >= 0 && id_high_rail >= 0);
	CHECK(id_two_road >= 0 && id_truss_road >= 0 && id_two_rail >= 0 && id_truss_rail >= 0);
	CHECK(id_susp >= 0);
	CHECK(id_low3 >= 0 && id_low2 >= 0 && id_low1 >= 0);
	CHECK(id_creek1 >= 0 && id_creek2 >= 0);
	CHECK(id_erail_lo >= 0 && id_erail_hi >= 0);

	// 1. Stock high road & rail bridges: EW & NS, plus piers on a 35-cell canyon, plus error rules.
	for (bool is_rail : {false, true}) {
		int const cid = is_rail ? id_high_rail : id_high_road;
		for (bool ew : {true, false}) {
			MapLand::Land land = Make_Canyon(50, 50, ew, 45, 56, 6, 2, 0);
			Place const p0 = ew ? Place{43, 50} : Place{50, 43};
			Place const p1 = ew ? Place{58, 50} : Place{50, 58};
			Plan plan = Bridge(land, book, cid, p0, p1, true);
			CHECK(plan.Can());
			CHECK(plan.NewObjects.size() == 2);
			MapLand::Land orig = land;
			CHECK(land.Apply(plan.Cells));
			CHECK(Verify_Stock_High_Span(land, book, is_rail, ew, 50, 45, 56));
			for (Object const & obj : plan.NewObjects) {
				CHECK(obj.Section == "Structures" && obj.Type == "CABHUT");
				CHECK(Verify_Stock_Hut(land, book, is_rail, obj.At));
			}
			// Clear by clicking deck, and verify full restore + re-plan matches!
			Place const deck = ew ? Place{50, 50} : Place{50, 50};
			Plan clr = Clear_Bridge(land, book, deck);
			CHECK(clr.Can());
			CHECK(land.Apply(clr.Cells));
			CHECK(land.Same_Ground(orig));
			// Also test clearing by clicking side lane (across1)!
			CHECK(land.Apply(plan.Cells));
			Place const side_lane = ew ? Place{50, 49} : Place{49, 50};
			Plan clr2 = Clear_Bridge(land, book, side_lane);
			CHECK(clr2.Can());
			CHECK(land.Apply(clr2.Cells));
			CHECK(land.Same_Ground(orig));
		}
		// Long 36-cell canyon requires automatic pier placement so every span < 30.
		MapLand::Land long_land = Make_Canyon(80, 80, true, 55, 92, 6, 2, 0);
		Plan lp = Bridge(long_land, book, cid, {52, 75}, {95, 75}, true);
		CHECK(lp.Can());
		CHECK(long_land.Apply(lp.Cells));
		CHECK(Verify_Stock_High_Span(long_land, book, is_rail, true, 75, 55, 92));
	}

	// Error checks: unlevel banks, wrong valley drop (2 instead of 4).
	{
		MapLand::Land bad_lvl = Make_Canyon(40, 40, true, 35, 42, 6, 2, 0);
		bad_lvl.Get(44, 40)->Height = 4;
		Plan p = Bridge(bad_lvl, book, id_high_road, {33, 40}, {44, 40}, false);
		CHECK(!p.Can() && !p.Why.empty());

		MapLand::Land half_drop = Make_Canyon(40, 40, true, 35, 42, 4, 2, 0);
		Plan p2 = Bridge(half_drop, book, id_high_road, {33, 40}, {44, 40}, false);
		CHECK(!p2.Can() && !p2.Why.empty());
	}

	// 2. Narrow 2-lane concrete & 1-lane truss (road & rail), including auto piers on truss > 6 cells!
	for (int cid : {id_two_road, id_truss_road, id_two_rail, id_truss_rail}) {
		bool const is_truss = (cid == id_truss_road || cid == id_truss_rail);
		for (bool ew : {true, false}) {
			// Valley width 14 => gap 12 => truss MUST place piers so every span is in [2..6]!
			MapLand::Land land = Make_Canyon(60, 60, ew, 48, 61, 6, 2, 0);
			Place const p0 = ew ? Place{46, 55} : Place{55, 46};
			Place const p1 = ew ? Place{63, 55} : Place{55, 63};
			Plan plan = Bridge(land, book, cid, p0, p1, true);
			CHECK(plan.Can());
			CHECK(!plan.NewObjects.empty());
			MapLand::Land orig = land;
			CHECK(land.Apply(plan.Cells));
			// Verify span lengths & deck overlays
			OverlayType const want_ov = is_truss
				? (ew ? OVERLAY_HIGHBRIDGE_TRUSS_EW : OVERLAY_HIGHBRIDGE_TRUSS_NS)
				: (ew ? OVERLAY_HIGHBRIDGE_TWO_EW : OVERLAY_HIGHBRIDGE_TWO_NS);
			int run = 0, spans = 0;
			for (int u = 49; u < 61; ++u) {
				MapLand::Cell const * c = ew ? land.Get(u, 55) : land.Get(55, u);
				CHECK(c != nullptr);
				if (c->Overlay == static_cast<std::int32_t>(want_ov)) {
					++run;
				} else {
					CHECK(run >= (is_truss ? 2 : 1));
					if (is_truss) CHECK(run <= 6);
					++spans;
					run = 0;
				}
			}
			CHECK(run >= (is_truss ? 2 : 1));
			if (is_truss) CHECK(run <= 6 && spans >= 1);

			Plan clr = Clear_Bridge(land, book, ew ? Place{54, 55} : Place{55, 54});
			CHECK(clr.Can());
			CHECK(land.Apply(clr.Cells));
			CHECK(land.Same_Ground(orig));
		}
	}

	// 3. Suspension bridge: 14-cell single span (bank towers + anchorage blocks) & 24-cell 2-pier water span!
	{
		// Single span (gap = 14 -> valley [44..59])
		MapLand::Land s1 = Make_Canyon(60, 60, true, 44, 59, 6, 2, 333);
		Plan p1 = Bridge(s1, book, id_susp, {40, 55}, {63, 55}, true);
		CHECK(p1.Can());
		CHECK(p1.NewObjects.size() == 2);
		MapLand::Land orig1 = s1;
		CHECK(s1.Apply(p1.Cells));
		// Check outer anchorage blocks at anchor_near - 3 = 41 and anchor_far + 3 = 62 (rows 0 and 3 -> y = 53 and 56).
		CHECK(s1.Get(41, 53)->Tile == 5108 && s1.Get(41, 56)->Tile == 5108);
		CHECK(s1.Get(62, 53)->Tile == 5109 && s1.Get(62, 56)->Tile == 5109);
		// Clicking an outer anchorage block itself must clear the entire suspension bridge!
		Plan c1 = Clear_Bridge(s1, book, {41, 53});
		CHECK(c1.Can());
		CHECK(s1.Apply(c1.Cells));
		CHECK(s1.Same_Ground(orig1));

		// 2-pier water span (gap = 24 -> valley [40..65], all water 333!)
		MapLand::Land s2 = Make_Canyon(70, 70, false, 40, 65, 6, 2, 333);
		Plan p2 = Bridge(s2, book, id_susp, {65, 37}, {65, 68}, true);
		CHECK(p2.Can());
		MapLand::Land orig2 = s2;
		CHECK(s2.Apply(p2.Cells));
		// Verify water pier tiles (5107) were stamped, and clicking a pier clears the whole bridge!
		int water_pier_cells = 0;
		Place pier_click{65, 52};
		for (int y = 40; y <= 65; ++y) {
			if (s2.Get(65, y)->Tile == 5107) {
				++water_pier_cells;
				pier_click = Place{65, y};
			}
		}
		CHECK(water_pier_cells == 4);	// 2 water piers * 2 rows each on deck column.
		Plan c2 = Clear_Bridge(s2, book, pier_click);
		CHECK(c2.Can());
		CHECK(s2.Apply(c2.Cells));
		CHECK(s2.Same_Ground(orig2));

		// Too narrow (< 12) must fail!
		MapLand::Land s3 = Make_Canyon(40, 40, true, 35, 44, 6, 2, 333);
		Plan p3 = Bridge(s3, book, id_susp, {33, 40}, {46, 40}, false);
		CHECK(!p3.Can());
	}

	// 4. Low bridges (3, 2, 1 lanes), EW & NS, huts verified with RMGHut + LowBridge::Can_Repair_Low_From_Hut!
	for (int idx = 0; idx < 3; ++idx) {
		int const cid = (idx == 0) ? id_low3 : (idx == 1) ? id_low2 : id_low1;
		for (bool ew : {true, false}) {
			MapLand::Land land = Make_Canyon(40, 40, ew, 36, 41, 2, 2, 333);
			Place const p0 = ew ? Place{34, 40} : Place{40, 34};
			Place const p1 = ew ? Place{43, 40} : Place{40, 43};
			Plan plan = Bridge(land, book, cid, p0, p1, true);
			CHECK(plan.Can());
			CHECK(plan.NewObjects.size() == 2);
			MapLand::Land orig = land;
			CHECK(land.Apply(plan.Cells));

			auto in_b = [&](int x, int y) { return land.In_Bounds(x, y); };
			auto get_ov = [&](int x, int y) { return static_cast<OverlayType>(land.Get(x, y)->Overlay); };
			auto get_h = [&](int x, int y) { return static_cast<int>(land.Get(x, y)->Height); };
			for (Object const & obj : plan.NewObjects) {
				CHECK(RMGHut::Linked_To_Destroyable_Low_Bridge(obj.At.X, obj.At.Y, 2, in_b, get_ov, get_h, nullptr, 0));
			}

			// Parallel low bridge directly touching must never touch the existing bridge, and a boxed-in 1-cell slot must fail!
			int const lanes = (idx == 0) ? 3 : (idx == 1) ? 2 : 1;
			// Place a second bridge leaving only a 1-cell-wide gap beside the first, then verify a bridge in that gap is rejected.
			Place const far0 = ew ? Place{34, 40 + lanes + 2} : Place{40 + lanes + 2, 34};
			Place const far1 = ew ? Place{43, 40 + lanes + 2} : Place{40 + lanes + 2, 43};
			MapLand::Land boxed = land;
			Plan second = Bridge(boxed, book, id_low1, far0, far1, false);
			CHECK(second.Can());
			CHECK(boxed.Apply(second.Cells));
			// Now the 1-cell gap right between the two bridges touches both on every shift within +-1 -> rejected!
			Place const gap0 = ew ? Place{34, 40 + lanes + 1} : Place{40 + lanes + 1, 34};
			Place const gap1 = ew ? Place{43, 40 + lanes + 1} : Place{40 + lanes + 1, 43};
			Plan touching = Bridge(boxed, book, id_low1, gap0, gap1, false);
			if (touching.Can()) {
				// If shifted out past the second bridge, verify ZERO cells touch either existing bridge!
				for (MapLand::CellEdit const & e : touching.Cells.Edits) {
					for (int lat : {-1, 1}) {
						int const nx = ew ? e.X : (e.X + lat);
						int const ny = ew ? (e.Y + lat) : e.Y;
						CHECK(!Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(boxed.Get(nx, ny)->Overlay)));
					}
				}
			}

			Plan clr = Clear_Bridge(land, book, ew ? Place{38, 40} : Place{40, 38});
			CHECK(clr.Can());
			CHECK(land.Apply(clr.Cells));
			CHECK(land.Same_Ground(orig));
		}
	}

	// 5. Small creek bridges (1-lane and 2-lane) + wrong orientation rejected.
	{
		MapLand::Land land;
		land.Create(30, 30, "PACIFICNW", 0, 2);
		// NS creek run (tile 1481) along x = 30.
		for (int y = 25; y <= 35; ++y) land.Get(30, y)->Tile = 1481;
		MapLand::Land orig = land;
		Plan p1 = Bridge(land, book, id_creek1, {28, 30}, {32, 30}, false);
		CHECK(p1.Can());
		CHECK(land.Apply(p1.Cells));
		CHECK(land.Get(30, 30)->Tile == 1690 && land.Get(30, 30)->SubTile == 1);
		Plan clr = Clear_Bridge(land, book, {30, 30});
		CHECK(clr.Can());
		CHECK(land.Apply(clr.Cells));
		CHECK(land.Same_Ground(orig));

		// Wrong direction (NS bridge along NS creek) must fail.
		Plan wrong = Bridge(land, book, id_creek1, {30, 28}, {30, 32}, false);
		CHECK(!wrong.Can());
	}

	// 6. Elevated railway: bank-to-bank (+2 and +4) AND flat overpass with ramps!
	{
		// +2 bank-to-bank
		MapLand::Land g2 = Make_Canyon(40, 40, true, 36, 42, 4, 2, 0);
		Plan p2 = Bridge(g2, book, id_erail_lo, {34, 40}, {44, 40}, false);
		CHECK(p2.Can());
		CHECK(g2.Apply(p2.Cells));
		for (int x = 36; x <= 42; ++x) {
			CHECK(g2.Get(x, 40)->Overlay == OVERLAY_ELEVRAIL_HALF && g2.Get(x, 40)->OverlayData == 3);
		}
		Plan c2 = Clear_Bridge(g2, book, {39, 40});
		CHECK(c2.Can());
		CHECK(g2.Apply(c2.Cells));
		for (int x = 36; x <= 42; ++x) CHECK(g2.Get(x, 40)->Overlay == MapLand::OVERLAY_NONE);

		// Flat overpass (+2): 4 ramp up + 3 deck + 4 ramp down = 11 cells.
		MapLand::Land flat;
		flat.Create(40, 40, "TEMPERATE", 0, 2);
		MapLand::Land orig = flat;
		Plan pf = Bridge(flat, book, id_erail_lo, {30, 40}, {40, 40}, false);
		CHECK(pf.Can());
		CHECK(flat.Apply(pf.Cells));
		// Check ElevRail::Can_Train_Step_Height continuity across all 11 cells!
		for (int x = 30; x < 40; ++x) {
			auto const * a = flat.Get(x, 40);
			auto const * b = flat.Get(x + 1, 40);
			int const la = ElevRail::Deck_Height_Levels(static_cast<OverlayType>(a->Overlay), a->OverlayData);
			int const lb = ElevRail::Deck_Height_Levels(static_cast<OverlayType>(b->Overlay), b->OverlayData);
			CHECK(ElevRail::Can_Train_Step_Height(la, lb));
			CHECK((ElevRail::Track_Allowed_Dirs(static_cast<OverlayType>(a->Overlay), a->OverlayData) & (1u << 2)) != 0);
			CHECK((ElevRail::Track_Allowed_Dirs(static_cast<OverlayType>(b->Overlay), b->OverlayData) & (1u << 6)) != 0);
		}
		Plan cf = Clear_Bridge(flat, book, {35, 40});
		CHECK(cf.Can());
		CHECK(flat.Apply(cf.Cells));
		CHECK(flat.Same_Ground(orig));
	}
}

void Test_Corpus_Bridges(fs::path const & land_dir, fs::path const & corpus_dir)
{
	std::map<std::string, Book> books;
	for (char const * th : {"TEMPERATE", "SNOW", "PACIFICNW", "TOKYO", "BADLANDS"}) {
		Book b;
		if (Load_Real_Book(land_dir, th, b)) {
			auto const ch = Bridge_Choices(b);
			CHECK(!ch.empty());
			books[th] = std::move(b);
		}
	}
	if (books.empty()) return;

	// Verify theatre-specific choices: PACIFICNW & TOKYO have suspension & creek bridges; TEMPERATE & SNOW do not.
	if (books.count("PACIFICNW")) {
		auto const ch = Bridge_Choices(books["PACIFICNW"]);
		CHECK(Choice_By_Name(ch, "Suspension") >= 0);
		CHECK(Choice_By_Name(ch, "Stone creek") >= 0);
	}
	if (books.count("TEMPERATE")) {
		auto const ch = Bridge_Choices(books["TEMPERATE"]);
		CHECK(Choice_By_Name(ch, "Suspension") < 0);
		CHECK(Choice_By_Name(ch, "Stone creek") < 0);
	}
	if (books.count("SNOW")) {
		auto const ch = Bridge_Choices(books["SNOW"]);
		CHECK(Choice_By_Name(ch, "High road") >= 0);
		CHECK(Choice_By_Name(ch, "High rail") >= 0);
	}

	if (!fs::exists(corpus_dir)) return;

	int stock_high_tested = 0, stock_high_replan_ok = 0, stock_high_exact_deck = 0;
	int stock_rail_tested = 0, stock_rail_replan_ok = 0;
	int stock_low_tested = 0, stock_low_clear_ok = 0, stock_low_replan_ok = 0;

	for (auto const & entry : fs::recursive_directory_iterator(corpus_dir)) {
		if (!entry.is_regular_file()) continue;
		std::string ext = entry.path().extension().string();
		if (ext != ".map" && ext != ".mpr" && ext != ".MAP" && ext != ".MPR") continue;

		MapText::Document doc(Read_File_All(entry.path()));
		MapLand::Land land;
		std::string err;
		if (!land.Read(doc, err)) continue;
		auto const bit = books.find(land.Theater());
		if (bit == books.end()) continue;
		Book const & book = bit->second;
		auto const choices = Bridge_Choices(book);
		int const id_hr = Choice_By_Name(choices, "High road");
		int const id_ht = Choice_By_Name(choices, "High rail");
		int const id_lw = Choice_By_Name(choices, "Low bridge (3");

		TileSet const * bs = book.Set("BridgeSet");
		TileSet const * ts = book.Set("TrainBridgeSet");
		int const n = land.Extent();

		// Test intact stock high road & rail bridges: Clear -> Replan -> Compare cells!
		for (int is_rail = 0; is_rail < 2; ++is_rail) {
			TileSet const * set = is_rail ? ts : bs;
			if (!set) continue;
			int const base = set->First;
			OverlayType const ov_ew = is_rail ? OVERLAY_RAIL_BRIDGE1 : OVERLAY_BRIDGE1;
			OverlayType const ov_ns = is_rail ? OVERLAY_RAIL_BRIDGE2 : OVERLAY_BRIDGE2;

			for (int y = 0; y < n; ++y) {
				for (int x = 0; x < n; ++x) {
					MapLand::Cell const * c = land.Get(x, y);
					if (!c || c->Tile < base || c->Tile >= base + 6 || c->SubTile != 7) continue;
					int const off = c->Tile - base;
					bool const ew = (off == 0 || off == 1);
					if (!ew && off != 3 && off != 4) continue;

					// Find intact single-span far head (no piers, intact deck, standard valley depth).
					int far_u = -1;
					bool intact = true;
					int piers = 0;
					int const anchor_near = ew ? x : y;
					int const deck_t = ew ? y : x;
					OverlayType const ov = ew ? ov_ew : ov_ns;
					for (int k = 1; k <= 35; ++k) {
						int const u = anchor_near + k;
						MapLand::Cell const * q = ew ? land.Get(u, deck_t) : land.Get(deck_t, u);
						if (!q) { intact = false; break; }
						if (q->Tile >= base && q->Tile < base + 16) {
							int const qoff = q->Tile - base;
							if ((ew && qoff == 2 && q->SubTile == 4) || (!ew && qoff == 5 && q->SubTile == 2)) {
								far_u = u;
								break;
							}
							if ((ew && qoff >= 6 && qoff <= 10) || (!ew && qoff >= 11 && qoff <= 15)) {
								++piers;
								continue;
							}
						}
						if (q->Overlay != static_cast<std::int32_t>(ov)) intact = false;
					}
					if (far_u < 0 || !intact) continue;

					if (is_rail) ++stock_rail_tested; else ++stock_high_tested;

					// Clear the bridge.
					Place const mid = ew ? Place{(anchor_near + far_u) / 2, deck_t} : Place{deck_t, (anchor_near + far_u) / 2};
					Plan clr = Clear_Bridge(land, book, mid);
					CHECK(clr.Can());
					if (!clr.Can()) continue;

					MapLand::Land cleared = land;
					CHECK(cleared.Apply(clr.Cells));
					// Undo restores verbatim!
					MapLand::Land undone = cleared;
					CHECK(undone.Apply(clr.Cells.Inverted()));
					CHECK(undone.Same_Ground(land));

					// Re-plan between the cleared bank rims!
					Place const p_from = ew ? Place{anchor_near - 1, deck_t} : Place{deck_t, anchor_near - 1};
					Place const p_to = ew ? Place{far_u + 1, deck_t} : Place{deck_t, far_u + 1};
					Plan rep = Bridge(cleared, book, is_rail ? id_ht : id_hr, p_from, p_to, true);
					if (rep.Can()) {
						if (is_rail) ++stock_rail_replan_ok; else ++stock_high_replan_ok;
						MapLand::Land rebuilt = cleared;
						CHECK(rebuilt.Apply(rep.Cells));
						CHECK(Verify_Stock_High_Span(rebuilt, book, is_rail != 0, ew, deck_t, anchor_near, far_u));
						for (Object const & hut : rep.NewObjects) {
							CHECK(Verify_Stock_Hut(rebuilt, book, is_rail != 0, hut.At));
						}
						if (piers == 0 && !is_rail) {
							bool decks_match = true;
							for (int u = anchor_near + 1; u < far_u; ++u) {
								MapLand::Cell const * a = ew ? land.Get(u, deck_t) : land.Get(deck_t, u);
								MapLand::Cell const * b = ew ? rebuilt.Get(u, deck_t) : rebuilt.Get(deck_t, u);
								if (a->Overlay != b->Overlay) decks_match = false;
							}
							if (decks_match) ++stock_high_exact_deck;
						}
					}
				}
			}
		}

		// Test intact stock 3-lane low bridges: Clear -> Undo + Replan!
		bool tested_low_in_map = false;
		for (int y = 0; y < n && !tested_low_in_map; ++y) {
			for (int x = 0; x < n && !tested_low_in_map; ++x) {
				MapLand::Cell const * c = land.Get(x, y);
				if (!c || !Overlay_Is_Wide_Low_Bridge(static_cast<OverlayType>(c->Overlay))) continue;
				int const pid = Low_Bridge_Piece_Index(static_cast<OverlayType>(c->Overlay));
				if ((pid != 21 && pid != 23) || c->OverlayData != 1) continue;
				tested_low_in_map = true;
				++stock_low_tested;

				bool const ew = (pid == 21);
				int end_u = ew ? x : y;
				int const t = ew ? y : x;
				while (true) {
					MapLand::Cell const * q = ew ? land.Get(end_u + 1, t) : land.Get(t, end_u + 1);
					if (!q || !Overlay_Is_Wide_Low_Bridge(static_cast<OverlayType>(q->Overlay))) break;
					++end_u;
				}
				Plan clr = Clear_Bridge(land, book, {x, y});
				if (clr.Can()) {
					++stock_low_clear_ok;
					MapLand::Land cleared = land;
					CHECK(cleared.Apply(clr.Cells));
					Place const p0 = ew ? Place{x, y} : Place{x, y};
					Place const p1 = ew ? Place{end_u, t} : Place{t, end_u};
					Plan rep = Bridge(cleared, book, id_lw, p0, p1, true);
					if (rep.Can()) ++stock_low_replan_ok;
				}
			}
		}
	}

	std::printf("[CORPUS BRIDGES] high_road=%d/%d (exact_deck=%d) high_rail=%d/%d low_clear=%d/%d low_replan=%d/%d\n",
		stock_high_replan_ok, stock_high_tested, stock_high_exact_deck,
		stock_rail_replan_ok, stock_rail_tested,
		stock_low_clear_ok, stock_low_tested, stock_low_replan_ok, stock_low_tested);
	CHECK(stock_high_tested >= 100);
	CHECK(stock_high_replan_ok * 100 >= stock_high_tested * 85);	// High coverage across real hand-built TS stock maps.
	CHECK(stock_rail_tested >= 10);
	CHECK(stock_rail_replan_ok * 100 >= stock_rail_tested * 80);
	CHECK(stock_low_tested >= 30);
	CHECK(stock_low_clear_ok == stock_low_tested);
}

std::string Get_Env_String(char const * name)
{
#ifdef _MSC_VER
	char * val = nullptr;
	std::size_t len = 0;
	if (_dupenv_s(&val, &len, name) != 0 || !val) return {};
	std::string out(val);
	std::free(val);
	return out;
#else
	char const * val = std::getenv(name);
	return val ? std::string(val) : std::string{};
#endif
}

void Test_Performance_200x200(Book const & book)
{
	MapLand::Land land = Make_Canyon(200, 200, true, 180, 195, 6, 2, 0);
	auto const choices = Bridge_Choices(book);
	int const cid = Choice_By_Name(choices, "High road");

	constexpr int ITERS = 50;
	auto const t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < ITERS; ++i) {
		Plan p = Bridge(land, book, cid, {178, 200 + (i % 5)}, {198, 200 + (i % 5)}, true);
		CHECK(p.Can());
	}
	auto const t1 = std::chrono::steady_clock::now();
	double const avg_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / ITERS;
	std::printf("[PERF BRIDGES] 200x200 avg=%.3f ms/plan\n", avg_ms);
#if defined(NDEBUG)
	double const budget_ms = !Get_Env_String("CI").empty() ? 8.0 : 2.0;
	CHECK(avg_ms < budget_ms);
#endif
}

} // namespace

int main()
{
	Book const synth = Make_Synthetic_Book();
	Test_Synthetic_All_Kinds(synth);
	Test_Performance_200x200(synth);

	fs::path const land_dir = "F:/SUN-DEV/work/mapeditor/land";
	std::string const env_corpus = Get_Env_String("MAP_CORPUS");
	fs::path const corpus_dir = !env_corpus.empty() ? fs::path(env_corpus) : fs::path("F:/SUN-DEV/work/mapeditor/corpus");
	if (fs::exists(land_dir / "shapes_TEMPERATE.json")) {
		Book pnw;
		if (Load_Real_Book(land_dir, "PACIFICNW", pnw)) {
			Test_Synthetic_All_Kinds(pnw);
			Test_Performance_200x200(pnw);
		}
		Test_Corpus_Bridges(land_dir, corpus_dir);
	}

	if (g_failures != 0) {
		std::fprintf(stderr, "planbridgetest: %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("planbridgetest: all passed\n");
	return 0;
}
