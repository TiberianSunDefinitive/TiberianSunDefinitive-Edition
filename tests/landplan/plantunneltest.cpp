// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "halfcliff.h"
#include "maprules.h"
#include "maptext.h"
#include "rmgslopes.h"
#include "rmgtunnels.h"
#include "tunnelset.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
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

	// Stock Tunnels (53), Tunnel Side (54), TrackTunnels (55)
	b.Keys["Tunnels"] = 53;
	b.Keys["TrackTunnels"] = 55;
	b.Sets.push_back({53, "Tunnel Floor", 707, 4, true});
	b.Sets.push_back({54, "Tunnel Side", 711, 2, true});
	b.Sets.push_back({55, "TrackTunnel Floor", 713, 4, true});
	auto add_stock_tunnels = [&](int first, Ground mid) {
		std::vector<SubShape> w = {
			mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK),
			mk(0, Ground::TUNNEL), mk(0, Ground::ROAD), mk(0, Ground::ROAD),
			mk(0, Ground::TUNNEL), mk(0, mid),          mk(0, mid),
			mk(0, Ground::TUNNEL), mk(0, Ground::ROAD), mk(0, Ground::ROAD),
			mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)
		};
		std::vector<SubShape> n = {
			mk(0, Ground::ROCK), mk(0, Ground::TUNNEL), mk(0, Ground::TUNNEL), mk(0, Ground::TUNNEL), mk(0, Ground::ROCK),
			mk(0, Ground::ROCK), mk(0, Ground::ROAD),   mk(0, mid),            mk(0, Ground::ROAD),   mk(0, Ground::ROCK),
			mk(0, Ground::ROCK), mk(0, Ground::ROAD),   mk(0, mid),            mk(0, Ground::ROAD),   mk(0, Ground::ROCK)
		};
		std::vector<SubShape> e = {
			mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK),
			mk(0, Ground::TUNNEL), mk(0, Ground::ROAD), mk(0, Ground::ROAD),
			mk(0, Ground::TUNNEL), mk(0, mid),          mk(0, mid),
			mk(0, Ground::TUNNEL), mk(0, Ground::ROAD), mk(0, Ground::ROAD)
		};
		std::vector<SubShape> s = {
			mk(0, Ground::ROCK), mk(0, Ground::TUNNEL), mk(0, Ground::TUNNEL), mk(0, Ground::TUNNEL),
			mk(0, Ground::ROCK), mk(0, Ground::ROAD),   mk(0, mid),            mk(0, Ground::ROAD),
			mk(0, Ground::ROCK), mk(0, Ground::ROAD),   mk(0, mid),            mk(0, Ground::ROAD)
		};
		add_shape(first + 0, 3, 5, w);
		add_shape(first + 1, 5, 3, n);
		add_shape(first + 2, 3, 4, e);
		add_shape(first + 3, 4, 3, s);
	};
	add_stock_tunnels(707, Ground::ROAD);
	add_stock_tunnels(713, Ground::RAIL);
	add_shape(711, 3, 1, {mk(4, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)});
	add_shape(712, 1, 3, {mk(4, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)});

	// Further sets: 115 (2-lane lit road), 116 (1-lane rock road), 117 (1-lane stone rail)
	auto add_further_tunnel = [&](int set_num, int first, int lanes, Ground lane_g) {
		b.Sets.push_back({set_num, "Further Tunnel", first, 4, true});
		TunnelSet::Shape const sh{lanes};
		for (int side = 0; side < 4; ++side) {
			int const floor = RMGTunnels::Floor_Of(side);
			RMGTunnels::Block const blk = RMGTunnels::Block_Of(sh, side);
			std::vector<SubShape> subs(static_cast<std::size_t>(blk.Is.Width * blk.Is.Height));
			for (int i = 0; i < blk.Is.Width * blk.Is.Height; ++i) {
				RMGTunnels::Place const pl = RMGTunnels::Place_Of(sh, side, i);
				if (!sh.Has_Cell(floor, pl.Row, pl.Along)) {
					subs[static_cast<std::size_t>(i)] = SubShape{false, 0, Ground::CLEAR, 0};
					continue;
				}
				bool const high = sh.Is_High(floor, pl.Row, pl.Along);
				bool const is_tun = (pl.Row == TunnelSet::Shape::Row_In(floor) && sh.Is_Lane(pl.Along));
				bool const is_lane = sh.Is_Lane(pl.Along) && !high;
				Ground const g = is_tun ? Ground::TUNNEL : (is_lane ? lane_g : Ground::ROCK);
				subs[static_cast<std::size_t>(i)] = mk(high ? 4 : 0, g);
			}
			add_shape(first + floor, blk.Is.Width, blk.Is.Height, std::move(subs));
		}
	};
	add_further_tunnel(115, 2000, 2, Ground::ROAD);
	add_further_tunnel(116, 2010, 1, Ground::ROAD);
	add_further_tunnel(117, 2020, 1, Ground::RAIL);

	// ElevRail 3x3 Max (215) & Half (218)
	auto add_erail_tun = [&](int set_num, int first) {
		b.Sets.push_back({set_num, "ElevRail Tunnel", first, 4, true});
		std::vector<SubShape> ew = {
			mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK),
			mk(0, Ground::RAIL), mk(0, Ground::TUNNEL), mk(0, Ground::RAIL),
			mk(0, Ground::ROCK), mk(0, Ground::ROCK), mk(0, Ground::ROCK)
		};
		std::vector<SubShape> ns = {
			mk(0, Ground::ROCK), mk(0, Ground::RAIL), mk(0, Ground::ROCK),
			mk(0, Ground::ROCK), mk(0, Ground::TUNNEL), mk(0, Ground::ROCK),
			mk(0, Ground::ROCK), mk(0, Ground::RAIL), mk(0, Ground::ROCK)
		};
		add_shape(first + 0, 3, 3, ew);
		add_shape(first + 1, 3, 3, ns);
		add_shape(first + 2, 3, 3, ew);
		add_shape(first + 3, 3, 3, ns);
	};
	add_erail_tun(215, 6740);
	add_erail_tun(218, 6770);

	return b;
}

MapLand::Land Make_Plateau(int w, int h, int x0, int y0, int x1, int y1, int low_h, int high_h)
{
	MapLand::Land land;
	land.Create(w, h, "TEMPERATE", 0, static_cast<std::int8_t>(low_h));
	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			if (MapLand::Cell * c = land.Get(x, y)) c->Height = static_cast<std::int8_t>(high_h);
		}
	}
	return land;
}

void Apply_Plan_Tubes(MapLand::Land & land, Plan const & plan)
{
	std::vector<int> gone = plan.GoneTubes;
	std::sort(gone.rbegin(), gone.rend());
	for (int idx : gone) {
		if (idx >= 0 && static_cast<std::size_t>(idx) < land.Tubes().size()) {
			land.Tubes().erase(land.Tubes().begin() + idx);
		}
	}
	for (MapLand::Tube const & t : plan.NewTubes) {
		land.Tubes().push_back(t);
	}
}

// Verifies EVERY engine rule for all tubes in `land` (land-live.md section 4, tube.cpp:208).
void Verify_All_Tubes_Engine_Sound(MapLand::Land const & land, Book const & book)
{
	std::set<std::pair<int, int>> seen_enter;
	for (MapLand::Tube const & t : land.Tubes()) {
		CHECK(land.Tube_Fits(t));
		CHECK(!t.Steps.empty());
		CHECK(static_cast<int>(t.Steps.size()) <= MapLand::MAX_TUBE_STEPS);
		CHECK(t.EnterDir == 0 || t.EnterDir == 2 || t.EnterDir == 4 || t.EnterDir == 6);
		// No duplicate Enter!
		CHECK(seen_enter.insert({t.Enter.X, t.Enter.Y}).second);
		// Enter and Exit must both be Ground::TUNNEL!
		MapLand::Cell const * ce = land.Get(t.Enter.X, t.Enter.Y);
		MapLand::Cell const * cx = land.Get(t.Exit.X, t.Exit.Y);
		CHECK(ce != nullptr && cx != nullptr);
		TileShape const & te = book.Shape(ce->Tile);
		TileShape const & tx = book.Shape(cx->Tile);
		CHECK(te.Exists() && te.At(ce->SubTile % te.Width, ce->SubTile / te.Width)->Kind == Ground::TUNNEL);
		CHECK(tx.Exists() && tx.At(cx->SubTile % tx.Width, cx->SubTile / tx.Width)->Kind == Ground::TUNNEL);
		// Walk steps and verify exact landing on Exit & every step in bounds!
		Place cur = t.Enter;
		for (int d : t.Steps) {
			CHECK(d >= 0 && d <= 7);
			cur = MapLand::Adjacent(cur, d);
			CHECK(land.In_Bounds(cur.X, cur.Y));
		}
		CHECK(cur == t.Exit);
	}
}

void Test_All_Mouths_And_Tubes(Book const & book)
{
	auto const choices = Tunnel_Choices(book);
	CHECK(!choices.empty());

	// Test every available choice in this book on all 4 cliff faces of a 20x20 plateau!
	for (Choice const & ch : choices) {
		bool const is_half = (ch.Name.find("(low)") != std::string::npos);
		int const drop = is_half ? 2 : 4;
		MapLand::Land land = Make_Plateau(70, 70, 50, 50, 75, 75, 2, 2 + drop);

		// Place mouths on all 4 sides: West (x=50), East (x=75), North (y=50), South (y=75).
		Place const clicks[4] = {{50, 62}, {75, 62}, {62, 50}, {62, 75}};
		Place mouth_cells[4]{};
		for (int i = 0; i < 4; ++i) {
			Plan mp = Tunnel_Mouth(land, book, ch.Id, clicks[i]);
			CHECK(mp.Can());
			CHECK(!mp.Cells.Empty());
			CHECK(land.Apply(mp.Cells));
			// Find a Ground::TUNNEL cell in mp.Shown for clicking later.
			bool found_tun = false;
			for (Place const & sp : mp.Shown) {
				MapLand::Cell const * c = land.Get(sp.X, sp.Y);
				if (!c) continue;
				TileShape const & ts = book.Shape(c->Tile);
				if (ts.Exists() && ts.At(c->SubTile % ts.Width, c->SubTile / ts.Width)->Kind == Ground::TUNNEL) {
					mouth_cells[i] = sp;
					found_tun = true;
					break;
				}
			}
			CHECK(found_tun);
		}

		// Connect West <-> East (bidirectional, straight)
		Plan t_ew = Tunnel(land, book, {mouth_cells[0], mouth_cells[1]}, false);
		CHECK(t_ew.Can());
		CHECK(!t_ew.NewTubes.empty() && (t_ew.NewTubes.size() % 2 == 0));
		Apply_Plan_Tubes(land, t_ew);
		Verify_All_Tubes_Engine_Sound(land, book);

		// Connect North <-> South with explicit bend waypoints!
		Plan t_ns = Tunnel(land, book, {mouth_cells[2], {58, 60}, {66, 66}, mouth_cells[3]}, false);
		CHECK(t_ns.Can());
		Apply_Plan_Tubes(land, t_ns);
		Verify_All_Tubes_Engine_Sound(land, book);

		// Re-connect West -> South (90-degree corner, one-way) — must replace old West outgoing tubes in GoneTubes!
		Plan t_corner = Tunnel(land, book, {mouth_cells[0], {62, 62}, mouth_cells[3]}, true);
		CHECK(t_corner.Can());
		CHECK(!t_corner.GoneTubes.empty());
		Apply_Plan_Tubes(land, t_corner);
		Verify_All_Tubes_Engine_Sound(land, book);

		// Clear_Tunnel on a mid-tube underground cell removes the entire pair; mouths stay untouched!
		MapLand::Land before_clear = land;
		Place mid_cell = mouth_cells[0];
		for (MapLand::Tube const & tb : land.Tubes()) {
			if (tb.Enter == mouth_cells[0] && tb.Steps.size() >= 2) {
				mid_cell = MapLand::Adjacent(tb.Enter, tb.Steps[0]);
				break;
			}
		}
		Plan ct = Clear_Tunnel(land, book, mid_cell);
		CHECK(ct.Can());
		CHECK(ct.Cells.Empty());
		CHECK(!ct.GoneTubes.empty());
		Apply_Plan_Tubes(land, ct);
		CHECK(MapLand::Land::Diff(land, before_clear).Empty());
		Verify_All_Tubes_Engine_Sound(land, book);
	}

	// Test error cases:
	// 1. Wrong cliff drop (4 vs 2)
	{
		MapLand::Land half_plat = Make_Plateau(50, 50, 40, 40, 55, 55, 2, 4);
		int full_choice = -1, half_choice = -1;
		for (Choice const & c : choices) {
			if (c.Name.find("(low)") != std::string::npos && half_choice < 0) half_choice = c.Id;
			if (c.Name.find("(low)") == std::string::npos && full_choice < 0) full_choice = c.Id;
		}
		if (full_choice >= 0) {
			Plan fail = Tunnel_Mouth(half_plat, book, full_choice, {40, 47});
			CHECK(!fail.Can() && !fail.Why.empty());
		}
		if (half_choice >= 0) {
			MapLand::Land full_plat = Make_Plateau(50, 50, 40, 40, 55, 55, 2, 6);
			Plan fail = Tunnel_Mouth(full_plat, book, half_choice, {40, 47});
			CHECK(!fail.Can() && !fail.Why.empty());
		}
	}
	// 2. Over 99 steps must fail cleanly!
	{
		MapLand::Land big = Make_Plateau(150, 150, 100, 100, 215, 130, 2, 6);
		int const ch0 = choices.front().Id;
		Plan m0 = Tunnel_Mouth(big, book, ch0, {100, 115});
		Plan m1 = Tunnel_Mouth(big, book, ch0, {215, 115});
		CHECK(m0.Can() && m1.Can());
		CHECK(big.Apply(m0.Cells) && big.Apply(m1.Cells));
		Plan too_long = Tunnel(big, book, {{100, 115}, {215, 115}}, false);
		CHECK(!too_long.Can() && too_long.Why.find("99") != std::string::npos);
	}
	// 3. Narrow road mouth to narrow rail mouth mismatch (same 1-lane width, opposite bed) must fail!
	{
		int narrow_road = -1, narrow_rail = -1, stock_road = -1;
		for (Choice const & c : choices) {
			if (c.Name == "Rock road tunnel") narrow_road = c.Id;
			if (c.Name == "Stone rail tunnel") narrow_rail = c.Id;
			if (c.Name == "Road tunnel") stock_road = c.Id;
		}
		if (narrow_road >= 0 && narrow_rail >= 0) {
			MapLand::Land land = Make_Plateau(60, 60, 45, 45, 65, 65, 2, 6);
			Plan m0 = Tunnel_Mouth(land, book, narrow_road, {45, 55});
			Plan m1 = Tunnel_Mouth(land, book, narrow_rail, {65, 55});
			CHECK(m0.Can() && m1.Can());
			CHECK(land.Apply(m0.Cells) && land.Apply(m1.Cells));
			Plan mismatch = Tunnel(land, book, {{45, 55}, {65, 55}}, false);
			CHECK(!mismatch.Can() && !mismatch.Why.empty());
		}
		// 4. Different lane counts (3-lane stock road vs 1-lane rock road) must fail!
		if (stock_road >= 0 && narrow_road >= 0) {
			MapLand::Land land = Make_Plateau(60, 60, 45, 45, 65, 65, 2, 6);
			Plan m0 = Tunnel_Mouth(land, book, stock_road, {45, 55});
			Plan m1 = Tunnel_Mouth(land, book, narrow_road, {65, 55});
			CHECK(m0.Can() && m1.Can());
			CHECK(land.Apply(m0.Cells) && land.Apply(m1.Cells));
			Plan lane_mismatch = Tunnel(land, book, {{45, 55}, {65, 55}}, false);
			CHECK(!lane_mismatch.Can() && !lane_mismatch.Why.empty());
		}
	}
}

void Test_Corpus_Tunnels(fs::path const & land_dir, fs::path const & corpus_dir)
{
	std::map<std::string, Book> books;
	for (char const * th : {"TEMPERATE", "SNOW", "PACIFICNW", "TOKYO", "BADLANDS"}) {
		Book b;
		if (Load_Real_Book(land_dir, th, b)) {
			// Verify DirtTunnels/DirtTrackTunnels swap fix across ALL 5 theatres!
			auto const ch = Tunnel_Choices(b);
			int dirt_road = 0, dirt_rail = 0;
			for (Choice const & c : ch) {
				if (c.Name == "Dirt road tunnel") { CHECK(c.Drives); ++dirt_road; }
				if (c.Name == "Dirt rail tunnel") { CHECK(!c.Drives); ++dirt_rail; }
			}
			int const dirt = std::string_view(th) == "TOKYO" ? 0 : 1;
			CHECK(dirt_road == dirt && dirt_rail == dirt);
			books[th] = std::move(b);
		}
	}
	if (books.empty()) return;

	// TOKYO offers its 4 further and 8 elevrail/Shinkansen sets; the 4 stock ones have closed walls for pictures.
	if (books.count("TOKYO")) {
		CHECK(Tunnel_Choices(books["TOKYO"]).size() == 12);
		Test_All_Mouths_And_Tubes(books["TOKYO"]);
	}
	if (books.count("BADLANDS")) {
		// BADLANDS has 4 stock + Rock Road (116) + Stone Rail (117) = 6 sets.
		CHECK(Tunnel_Choices(books["BADLANDS"]).size() == 6);
	}

	if (!fs::exists(corpus_dir)) return;

	int maps_with_tubes = 0;
	int pairs_cleared = 0;
	int pairs_replanned = 0;

	for (auto const & entry : fs::recursive_directory_iterator(corpus_dir)) {
		if (!entry.is_regular_file()) continue;
		std::string ext = entry.path().extension().string();
		if (ext != ".map" && ext != ".mpr" && ext != ".MAP" && ext != ".MPR") continue;

		MapText::Document doc(Read_File_All(entry.path()));
		MapLand::Land land;
		std::string err;
		if (!land.Read(doc, err) || land.Tubes().empty()) continue;
		auto const bit = books.find(land.Theater());
		if (bit == books.end()) continue;
		Book const & book = bit->second;
		++maps_with_tubes;

		// Test Clear_Tunnel and Tunnel re-plan on every connected (non-stub) mouth pair!
		MapLand::Land work = land;
		while (true) {
			int pick = -1;
			for (std::size_t i = 0; i < work.Tubes().size(); ++i) {
				if (!work.Tubes()[i].Steps.empty()) {
					pick = static_cast<int>(i);
					break;
				}
			}
			if (pick < 0) break;
			Place const ent = work.Tubes()[static_cast<std::size_t>(pick)].Enter;
			Place const extp = work.Tubes()[static_cast<std::size_t>(pick)].Exit;

			Plan clr = Clear_Tunnel(work, book, ent);
			CHECK(clr.Can());
			CHECK(clr.Cells.Empty());
			CHECK(!clr.GoneTubes.empty());
			std::size_t const before_n = work.Tubes().size();
			Apply_Plan_Tubes(work, clr);
			CHECK(work.Tubes().size() < before_n);
			++pairs_cleared;

			// Re-plan between the exact same two mouths!
			Plan rep = Tunnel(work, book, {ent, extp}, false);
			CHECK(rep.Can());
			if (rep.Can()) {
				++pairs_replanned;
				MapLand::Land check_land = work;
				Apply_Plan_Tubes(check_land, rep);
				// Verify every new tube passes all engine rules!
				for (MapLand::Tube const & nt : rep.NewTubes) {
					CHECK(check_land.Tube_Fits(nt));
					Place cur = nt.Enter;
					for (int d : nt.Steps) cur = MapLand::Adjacent(cur, d);
					CHECK(cur == nt.Exit);
					CHECK(static_cast<int>(nt.Steps.size()) <= MapLand::MAX_TUBE_STEPS);
				}
			}
		}
	}

	std::printf("[CORPUS TUNNELS] maps=%d pairs_cleared=%d pairs_replanned=%d\n",
		maps_with_tubes, pairs_cleared, pairs_replanned);
	CHECK(maps_with_tubes == 22);
	CHECK(pairs_cleared > 0 && pairs_replanned == pairs_cleared);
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
	MapLand::Land land = Make_Plateau(200, 200, 170, 170, 210, 210, 2, 6);
	int const cid = Tunnel_Choices(book).front().Id;

	constexpr int ITERS = 50;
	auto const t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < ITERS; ++i) {
		Plan p = Tunnel_Mouth(land, book, cid, {170, 185 + (i % 10)});
		CHECK(p.Can());
	}
	auto const t1 = std::chrono::steady_clock::now();
	double const mouth_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / ITERS;

	Plan m0 = Tunnel_Mouth(land, book, cid, {170, 190});
	Plan m1 = Tunnel_Mouth(land, book, cid, {210, 190});
	CHECK(land.Apply(m0.Cells) && land.Apply(m1.Cells));

	auto const t2 = std::chrono::steady_clock::now();
	for (int i = 0; i < ITERS; ++i) {
		Plan p = Tunnel(land, book, {{170, 190}, {190, 195}, {210, 190}}, false);
		CHECK(p.Can());
	}
	auto const t3 = std::chrono::steady_clock::now();
	double const tube_ms = std::chrono::duration<double, std::milli>(t3 - t2).count() / ITERS;

	std::printf("[PERF TUNNELS] 200x200 mouth=%.3f ms/plan tube=%.3f ms/plan\n", mouth_ms, tube_ms);
#if defined(NDEBUG)
	double const budget_ms = !Get_Env_String("CI").empty() ? 8.0 : 2.0;
	CHECK(mouth_ms < budget_ms && tube_ms < budget_ms);
#endif
}

} // namespace

int main()
{
	Book const synth = Make_Synthetic_Book();
	Test_All_Mouths_And_Tubes(synth);
	Test_Performance_200x200(synth);

	fs::path const land_dir = "F:/SUN-DEV/work/mapeditor/land";
	std::string const env_corpus = Get_Env_String("MAP_CORPUS");
	fs::path const corpus_dir = !env_corpus.empty() ? fs::path(env_corpus) : fs::path("F:/SUN-DEV/work/mapeditor/corpus");
	if (fs::exists(land_dir / "shapes_TEMPERATE.json")) {
		Test_Corpus_Tunnels(land_dir, corpus_dir);
	}

	if (g_failures != 0) {
		std::fprintf(stderr, "plantunneltest: %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("plantunneltest: all passed\n");
	return 0;
}
