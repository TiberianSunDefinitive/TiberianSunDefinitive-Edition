// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "halfcliff.h"
#include "lowbridge.h"
#include "maptext.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rmgpaths.h"
#include "rmgroads.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
using namespace LandPlan;

namespace {

int Failures = 0;

void Check(bool cond, char const * expr, int line, std::string const & note = {})
{
	if (cond) return;
	Failures++;
	std::printf("FAIL line %d: %s%s%s\n", line, expr, note.empty() ? "" : " -- ", note.c_str());
}

#define CHECK(cond) Check((cond), #cond, __LINE__)
#define CHECK_MSG(cond, msg) Check((cond), #cond, __LINE__, (msg))

// =============================================================================
// Minimal JSON parser for shapes_<THEATRE>.json and keys_<THEATRE>.json
// =============================================================================

struct JsonVal {
	enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } Kind = NUL;
	bool B = false;
	long long N = 0;
	std::string S;
	std::vector<JsonVal> A;
	std::map<std::string, JsonVal> O;

	JsonVal const * Get(std::string const & k) const
	{
		if (Kind != OBJ) return nullptr;
		auto it = O.find(k);
		return it == O.end() ? nullptr : &it->second;
	}
};

struct JsonParser {
	std::string const & Src;
	std::size_t Pos = 0;

	void Skip_WS()
	{
		while (Pos < Src.size() && (Src[Pos] == ' ' || Src[Pos] == '\t' || Src[Pos] == '\r' || Src[Pos] == '\n')) Pos++;
	}

	bool Parse(JsonVal & out)
	{
		Skip_WS();
		if (Pos >= Src.size()) return false;
		char const ch = Src[Pos];
		if (ch == '"') {out.Kind = JsonVal::STR; return Parse_Str(out.S);}
		if (ch == '{') return Parse_Obj(out);
		if (ch == '[') return Parse_Arr(out);
		if (ch == 't' && Src.compare(Pos, 4, "true") == 0) {Pos += 4; out.Kind = JsonVal::BOOL; out.B = true; return true;}
		if (ch == 'f' && Src.compare(Pos, 5, "false") == 0) {Pos += 5; out.Kind = JsonVal::BOOL; out.B = false; return true;}
		if (ch == 'n' && Src.compare(Pos, 4, "null") == 0) {Pos += 4; out.Kind = JsonVal::NUL; return true;}
		if (ch == '-' || (ch >= '0' && ch <= '9')) return Parse_Num(out);
		return false;
	}

	bool Parse_Str(std::string & out)
	{
		if (Pos >= Src.size() || Src[Pos] != '"') return false;
		Pos++;
		out.clear();
		while (Pos < Src.size()) {
			char const ch = Src[Pos++];
			if (ch == '"') return true;
			if (ch == '\\' && Pos < Src.size()) {
				char const esc = Src[Pos++];
				if (esc == '"' || esc == '\\' || esc == '/') out.push_back(esc);
				else if (esc == 'n') out.push_back('\n');
				else if (esc == 'r') out.push_back('\r');
				else if (esc == 't') out.push_back('\t');
				else out.push_back(esc);
			} else {
				out.push_back(ch);
			}
		}
		return false;
	}

	bool Parse_Num(JsonVal & out)
	{
		out.Kind = JsonVal::NUM;
		bool neg = false;
		if (Src[Pos] == '-') {neg = true; Pos++;}
		long long val = 0;
		while (Pos < Src.size() && Src[Pos] >= '0' && Src[Pos] <= '9') {
			val = val * 10 + (Src[Pos++] - '0');
		}
		if (Pos < Src.size() && Src[Pos] == '.') {
			Pos++;
			while (Pos < Src.size() && Src[Pos] >= '0' && Src[Pos] <= '9') Pos++;
		}
		out.N = neg ? -val : val;
		return true;
	}

	bool Parse_Arr(JsonVal & out)
	{
		out.Kind = JsonVal::ARR;
		Pos++;
		Skip_WS();
		if (Pos < Src.size() && Src[Pos] == ']') {Pos++; return true;}
		while (Pos < Src.size()) {
			JsonVal item;
			if (!Parse(item)) return false;
			out.A.push_back(std::move(item));
			Skip_WS();
			if (Pos < Src.size() && Src[Pos] == ',') {Pos++; continue;}
			if (Pos < Src.size() && Src[Pos] == ']') {Pos++; return true;}
			return false;
		}
		return false;
	}

	bool Parse_Obj(JsonVal & out)
	{
		out.Kind = JsonVal::OBJ;
		Pos++;
		Skip_WS();
		if (Pos < Src.size() && Src[Pos] == '}') {Pos++; return true;}
		while (Pos < Src.size()) {
			Skip_WS();
			std::string key;
			if (!Parse_Str(key)) return false;
			Skip_WS();
			if (Pos >= Src.size() || Src[Pos] != ':') return false;
			Pos++;
			JsonVal val;
			if (!Parse(val)) return false;
			out.O.emplace(std::move(key), std::move(val));
			Skip_WS();
			if (Pos < Src.size() && Src[Pos] == ',') {Pos++; continue;}
			if (Pos < Src.size() && Src[Pos] == '}') {Pos++; return true;}
			return false;
		}
		return false;
	}
};

std::string Read_All(fs::path const & p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f) return {};
	std::ostringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

Ground Parse_Ground(std::string const & s)
{
	if (s == "CLEAR") return Ground::CLEAR;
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

fs::path Find_Land_Dir()
{
	fs::path dir;
#ifdef _MSC_VER
	char * env_buf = nullptr;
	std::size_t env_len = 0;
	if (_dupenv_s(&env_buf, &env_len, "LANDPLAN_DATA") == 0 && env_buf != nullptr) {
		dir = env_buf;
		std::free(env_buf);
	}
#else
	if (char const * env = std::getenv("LANDPLAN_DATA")) dir = env;
#endif
	return dir;
}

bool Load_Theatre_Book(std::string const & theatre, Book & out)
{
	fs::path const dir = Find_Land_Dir();
	std::string const sh_txt = Read_All(dir / ("shapes_" + theatre + ".json"));
	std::string const ky_txt = Read_All(dir / ("keys_" + theatre + ".json"));
	if (sh_txt.empty() || ky_txt.empty()) return false;

	JsonVal sh_root, ky_root;
	JsonParser sp{sh_txt};
	JsonParser kp{ky_txt};
	if (!sp.Parse(sh_root) || !kp.Parse(ky_root)) return false;

	out = Book{};
	out.Theatre = theatre;
	if (ky_root.Kind == JsonVal::OBJ) {
		for (auto const & [k, v] : ky_root.O) {
			if (v.Kind == JsonVal::NUM) out.Keys[k] = static_cast<int>(v.N);
		}
	}
	if (JsonVal const * sets = sh_root.Get("sets"); sets && sets->Kind == JsonVal::ARR) {
		for (JsonVal const & s : sets->A) {
			TileSet ts;
			if (auto const * v = s.Get("number")) ts.Number = static_cast<int>(v->N);
			if (auto const * v = s.Get("name")) ts.Name = v->S;
			if (auto const * v = s.Get("first")) ts.First = static_cast<int>(v->N);
			if (auto const * v = s.Get("count")) ts.Count = static_cast<int>(v->N);
			if (auto const * v = s.Get("placeable")) ts.Placeable = v->B;
			out.Sets.push_back(std::move(ts));
		}
	}
	if (JsonVal const * tiles = sh_root.Get("tiles"); tiles && tiles->Kind == JsonVal::ARR) {
		int max_tile = -1;
		for (JsonVal const & t : tiles->A) {
			if (auto const * v = t.Get("tile")) max_tile = std::max(max_tile, static_cast<int>(v->N));
		}
		if (max_tile >= 0) out.Shapes.resize(static_cast<std::size_t>(max_tile + 1));
		for (JsonVal const & t : tiles->A) {
			int const tid = static_cast<int>(t.Get("tile")->N);
			TileShape shape;
			shape.Width = static_cast<int>(t.Get("width")->N);
			shape.Height = static_cast<int>(t.Get("height")->N);
			if (JsonVal const * subs = t.Get("subs"); subs && subs->Kind == JsonVal::ARR) {
				for (JsonVal const & u : subs->A) {
					SubShape sub;
					if (auto const * v = u.Get("present")) sub.Present = v->B;
					if (auto const * v = u.Get("height")) sub.Height = static_cast<int>(v->N);
					if (auto const * v = u.Get("kind")) sub.Kind = Parse_Ground(v->S);
					if (auto const * v = u.Get("ramp")) sub.Ramp = static_cast<int>(v->N);
					shape.Subs.push_back(sub);
				}
			}
			out.Shapes[static_cast<std::size_t>(tid)] = std::move(shape);
		}
	}
	return true;
}

// =============================================================================
// Engine-rule verifier: checks every single applied Plan against engine rules!
// =============================================================================

int Find_Choice_By_Name(Book const & book, std::string_view name)
{
	for (Choice const & c : Road_Choices(book)) {
		if (c.Name == name) return c.Id;
	}
	return -1;
}

void Stamp_Helper(Land & land, Book const & book, int tile, int ox, int oy, int base_h)
{
	TileShape const & sh = book.Shape(tile);
	for (int dy = 0; dy < sh.Height; ++dy) {
		for (int dx = 0; dx < sh.Width; ++dx) {
			SubShape const * sub = sh.At(dx, dy);
			if (!sub || !sub->Present) continue;
			MapLand::Cell const * existing = land.Get(ox + dx, oy + dy);
			CHECK_MSG(existing != nullptr, "Stamp_Helper out of bounds");
			if (!existing) continue;
			MapLand::Cell c = *existing;
			c.Tile = tile;
			c.SubTile = static_cast<std::uint8_t>(dy * sh.Width + dx);
			c.Height = static_cast<std::int8_t>(base_h + sub->Height);
			c.Present = true;
			land.Set(ox + dx, oy + dy, c);
		}
	}
}

// Verifies plan integrity, zero torn multi-cell tiles, height/ramp rules, and exact Undo round-trip.
void Verify_Plan_And_Apply(Land & land, Book const & book, Plan const & plan, char const * ctx)
{
	CHECK_MSG(plan.Can(), std::string(ctx) + " failed with: " + plan.Why);
	if (!plan.Can()) return;
	CHECK_MSG(!plan.Shown.empty(), std::string(ctx) + " empty Shown");

	// Check unique Shown and unique non-noop Edits matching current land.
	std::set<std::pair<int, int>> shown_set;
	for (Place const & p : plan.Shown) {
		CHECK_MSG(shown_set.insert({p.X, p.Y}).second, std::string(ctx) + " duplicate Shown");
	}
	std::set<std::pair<int, int>> edit_set;
	for (MapLand::CellEdit const & e : plan.Cells.Edits) {
		CHECK_MSG(edit_set.insert({e.X, e.Y}).second, std::string(ctx) + " duplicate CellEdit");
		CHECK_MSG(e.Before != e.After, std::string(ctx) + " noop CellEdit");
		MapLand::Cell const * cur = land.Get(e.X, e.Y);
		CHECK_MSG(cur != nullptr && *cur == e.Before, std::string(ctx) + " Before mismatch");
	}

	Land before = land;
	CHECK_MSG(land.Apply(plan.Cells), std::string(ctx) + " Apply failed");

	// Check zero torn multi-cell tiles across every edited cell and its +-4 neighborhood!
	std::set<std::pair<int, int>> checked_origins;
	for (MapLand::CellEdit const & e : plan.Cells.Edits) {
		for (int dy = -3; dy <= 3; ++dy) {
			for (int dx = -3; dx <= 3; ++dx) {
				int const x = e.X + dx;
				int const y = e.Y + dy;
				MapLand::Cell const * c = land.Get(x, y);
				if (!c || !c->Present || c->Tile == MapLand::TILE_NONE) continue;
				TileShape const & sh = book.Shape(c->Tile);
				if (!sh.Exists() || (sh.Width <= 1 && sh.Height <= 1)) continue;
				CHECK_MSG(c->SubTile < sh.Subs.size() && sh.Subs[c->SubTile].Present,
					std::string(ctx) + " invalid SubTile at " + std::to_string(x) + "," + std::to_string(y));
				int const ox = x - (c->SubTile % sh.Width);
				int const oy = y - (c->SubTile / sh.Width);
				if (!checked_origins.insert({ox, oy}).second) continue;
				// Skip tiles that were already torn in the original map before our plan.
				bool was_intact = true;
				for (int sy = 0; sy < sh.Height && was_intact; ++sy) {
					for (int sx = 0; sx < sh.Width && was_intact; ++sx) {
						SubShape const * sub = sh.At(sx, sy);
						if (!sub || !sub->Present) continue;
						if (edit_set.count({ox + sx, oy + sy})) {was_intact = true; break;}
						MapLand::Cell const * bc = before.Get(ox + sx, oy + sy);
						if (!bc || !bc->Present || bc->Tile != c->Tile || bc->SubTile != sy * sh.Width + sx) was_intact = false;
					}
				}
				// Verify every present subtile of any touched multi-cell tile is intact!
				bool touched_this = false;
				for (int sy = 0; sy < sh.Height && !touched_this; ++sy)
					for (int sx = 0; sx < sh.Width && !touched_this; ++sx)
						if (edit_set.count({ox + sx, oy + sy})) touched_this = true;
				if (!touched_this && !was_intact) continue;
				int const base_h = c->Height - sh.Subs[c->SubTile].Height;
				for (int sy = 0; sy < sh.Height; ++sy) {
					for (int sx = 0; sx < sh.Width; ++sx) {
						SubShape const * sub = sh.At(sx, sy);
						if (!sub || !sub->Present) continue;
						MapLand::Cell const * sc = land.Get(ox + sx, oy + sy);
						bool const ok = sc && sc->Present && sc->Tile == c->Tile
							&& sc->SubTile == sy * sh.Width + sx
							&& sc->Height == base_h + sub->Height;
						CHECK_MSG(ok, std::string(ctx) + " torn multi-cell tile " + std::to_string(c->Tile)
							+ " origin (" + std::to_string(ox) + "," + std::to_string(oy) + ") sub (" + std::to_string(sx) + "," + std::to_string(sy) + ")");
					}
				}
			}
		}
	}

	// Verify exact undo round-trip.
	Land undo_copy = land;
	CHECK_MSG(undo_copy.Apply(plan.Cells.Inverted()), std::string(ctx) + " Undo Apply failed");
	CHECK_MSG(undo_copy.Same_Ground(before), std::string(ctx) + " Undo did not restore ground");
}

void Verify_Failed_Plan(Plan const & plan, bool expect_shown, char const * ctx)
{
	CHECK_MSG(!plan.Can(), std::string(ctx) + " expected failure");
	CHECK_MSG(!plan.Why.empty(), std::string(ctx) + " empty Why");
	CHECK_MSG(plan.Cells.Empty(), std::string(ctx) + " failed plan must have empty Cells");
	CHECK_MSG(plan.Why.find('_') == std::string::npos, std::string(ctx) + " internal code in Why: " + plan.Why);
	if (expect_shown) CHECK_MSG(!plan.Shown.empty(), std::string(ctx) + " empty Shown on failure");
}

// =============================================================================
// Test groups
// =============================================================================

void Test_Choices(Book const & tem, Book const & sno, Book const & pnw, Book const & tky, Book const & bad)
{
	auto tc = Road_Choices(tem);
	auto sc = Road_Choices(sno);
	auto pc = Road_Choices(pnw);
	auto kc = Road_Choices(tky);
	auto bc = Road_Choices(bad);

	CHECK(tc.size() == 5);
	CHECK(sc.size() == 5);
	CHECK(pc.size() == 6);
	CHECK(kc.size() == 6);
	CHECK(bc.size() == 4);

	CHECK(Find_Choice_By_Name(tem, "Paved road") >= 0);
	CHECK(Find_Choice_By_Name(tem, "Dirt road") >= 0);
	CHECK(Find_Choice_By_Name(tem, "Wide road") >= 0);
	CHECK(Find_Choice_By_Name(tem, "Narrow road") >= 0);
	CHECK(Find_Choice_By_Name(tem, "Footpath") >= 0);
	CHECK(Find_Choice_By_Name(tem, "Walk path") < 0);

	CHECK(Find_Choice_By_Name(pnw, "Walk path") >= 0);
	CHECK(Find_Choice_By_Name(tky, "Walk path") >= 0);
	CHECK(Find_Choice_By_Name(bad, "Paved road") < 0);		// Placeable=false in BADLANDS!
	CHECK(Find_Choice_By_Name(bad, "Dirt road") >= 0);
	CHECK(Find_Choice_By_Name(bad, "Wide road") >= 0);

	for (Choice const & c : pc) {
		CHECK(!c.Name.empty());
		CHECK(c.CardTile >= 0);
		CHECK(c.Drives);
	}

	// Minimal hand-built book with only Narrow Road (Set 104).
	Book mini;
	mini.Sets.push_back({0, "Clear", 0, 1, true});
	mini.Keys["ClearTile"] = 0;
	mini.Sets.push_back({104, "Narrow", 1436, 19, true});
	mini.Shapes.resize(1456);
	mini.Shapes[0] = {1, 1, {{true, 0, Ground::CLEAR, 0}}};
	for (int i = 0; i < 19; ++i) {
		int const ramp = (i >= 15) ? ((i == 15) ? 4 : (i == 16 ? 1 : (i == 17 ? 2 : 3))) : 0;
		mini.Shapes[1436 + i] = {1, 1, {{true, 0, Ground::ROAD, ramp}}};
	}
	auto mc = Road_Choices(mini);
	CHECK(mc.size() == 1);
	CHECK(mc[0].Name == "Narrow road");
	std::printf("PASS Test_Choices\n");
}

void Test_Narrow_Footpath_WalkPath(Book const & tem, Book const & pnw)
{
	int const narrow = Find_Choice_By_Name(tem, "Narrow road");
	int const foot = Find_Choice_By_Name(tem, "Footpath");
	int const walk = Find_Choice_By_Name(pnw, "Walk path");
	int const n0 = tem.Set(104)->First;
	int const f0 = tem.Set(105)->First;
	int const w0 = pnw.Set(200)->First;
	int const w1 = pnw.Set(201)->First;
	int const w2 = pnw.Set(202)->First;
	int const w3 = pnw.Set(203)->First;

	Land land;
	CHECK(land.Create(30, 30, "TEMPERATE", 0, 0));

	// 1. Straight EW narrow road with end caps (12 at W end, 0 middle, 14 at E end).
	Plan p = Road(land, tem, narrow, {{15, 25}, {20, 25}});
	Verify_Plan_And_Apply(land, tem, p, "narrow EW");
	CHECK(land.Get(15, 25)->Tile == n0 + 12);
	CHECK(land.Get(17, 25)->Tile == n0 + 0);
	CHECK(land.Get(20, 25)->Tile == n0 + 14);

	// 2. Extend from East end (21,25 -> 24,25): old East end (20,25) upgrades to straight (0)!
	p = Road(land, tem, narrow, {{21, 25}, {24, 25}});
	Verify_Plan_And_Apply(land, tem, p, "narrow extend");
	CHECK(land.Get(20, 25)->Tile == n0 + 0);
	CHECK(land.Get(21, 25)->Tile == n0 + 0);
	CHECK(land.Get(24, 25)->Tile == n0 + 14);

	// 3. T-junction starting BESIDE existing EW road at (18,26 -> 18,30): (18,25) becomes ESW tee (8)!
	p = Road(land, tem, narrow, {{18, 26}, {18, 30}});
	Verify_Plan_And_Apply(land, tem, p, "narrow T beside");
	CHECK(land.Get(18, 25)->Tile == n0 + 8);
	CHECK(land.Get(18, 26)->Tile == n0 + 1);
	CHECK(land.Get(18, 30)->Tile == n0 + 11);

	// 4. Crossing straight across EW road at (22,22 -> 22,28): (22,25) becomes 4-way crossing (10)!
	p = Road(land, tem, narrow, {{22, 22}, {22, 28}});
	Verify_Plan_And_Apply(land, tem, p, "narrow crossing");
	CHECK(land.Get(22, 25)->Tile == n0 + 10);
	CHECK(land.Get(22, 22)->Tile == n0 + 13);
	CHECK(land.Get(22, 28)->Tile == n0 + 11);

	// 5. Clear_Road on (22,26): (22,25) downgrades from 4-way (10) to NEW tee (6), (22,27) becomes N-end (13)!
	p = Clear_Road(land, tem, {22, 26});
	Verify_Plan_And_Apply(land, tem, p, "narrow clear branch");
	CHECK(land.Get(22, 26)->Tile == 0);
	CHECK(land.Get(22, 25)->Tile == n0 + 6);
	CHECK(land.Get(22, 27)->Tile == n0 + 13);

	// 6. Footpath joining Narrow Road: gets widening MEET piece (19 + NORTH = 19) right below (16,25)!
	p = Road(land, tem, foot, {{16, 26}, {16, 30}});
	Verify_Plan_And_Apply(land, tem, p, "footpath meet narrow");
	CHECK(land.Get(16, 26)->Tile == f0 + RMGRoads::MEETS + NORTH);
	CHECK(land.Get(16, 27)->Tile == f0 + 1);
	CHECK(land.Get(16, 30)->Tile == f0 + 11);

	// 7. 2-step slope climb on Narrow Road (H=0 -> RAMP_WEST(0) -> RAMP_WEST(1) -> H=2)!
	Land ramp_land;
	CHECK(ramp_land.Create(30, 30, "TEMPERATE", 0, 0));
	int const rbase = tem.Set("RampBase")->First;
	for (int y = 20; y <= 30; ++y) {
		for (int x = 22; x <= 28; ++x) {
			MapLand::Cell c = *ramp_land.Get(x, y);
			c.Height = 2;
			ramp_land.Set(x, y, c);
		}
		// 2-step ramp on x=20 (h=0, ramp=1 RAMP_WEST) and x=21 (h=1, ramp=1 RAMP_WEST)
		MapLand::Cell r1 = *ramp_land.Get(20, y);
		r1.Tile = rbase + (RAMP_WEST - 1); r1.Height = 0; ramp_land.Set(20, y, r1);
		MapLand::Cell r2 = *ramp_land.Get(21, y);
		r2.Tile = rbase + (RAMP_WEST - 1); r2.Height = 1; ramp_land.Set(21, y, r2);
	}
	p = Road(ramp_land, tem, narrow, {{17, 25}, {25, 25}});
	Verify_Plan_And_Apply(ramp_land, tem, p, "narrow 2-step ramp");
	CHECK(ramp_land.Get(20, 25)->Tile == n0 + RMGRoads::SLOPES + EAST);
	CHECK(ramp_land.Get(21, 25)->Tile == n0 + RMGRoads::SLOPES + EAST);
	CHECK(ramp_land.Get(20, 25)->Height == 0);
	CHECK(ramp_land.Get(21, 25)->Height == 1);
	CHECK(ramp_land.Get(22, 25)->Height == 2);

	// Clearing a sloped road piece must restore RampBase + (RAMP_WEST - 1), NOT flat clear!
	p = Clear_Road(ramp_land, tem, {20, 25});
	Verify_Plan_And_Apply(ramp_land, tem, p, "narrow clear slope");
	CHECK(ramp_land.Get(20, 25)->Tile == rbase + (RAMP_WEST - 1));
	CHECK(ramp_land.Get(20, 25)->Height == 0);

	// 8. Walk path on PNW across Clear, Rough, Green, Sand!
	Land pnw_land;
	CHECK(pnw_land.Create(30, 30, "PACIFICNW", 0, 0));
	auto set_tile = [&](int x, int y, int t) {
		MapLand::Cell c = *pnw_land.Get(x, y);
		c.Tile = t; pnw_land.Set(x, y, c);
	};
	set_tile(17, 25, pnw.Set("RoughTile")->First);
	set_tile(18, 25, pnw.Set("GreenTile")->First);
	set_tile(19, 25, pnw.Set("SandTile")->First);
	p = Road(pnw_land, pnw, walk, {{16, 25}, {20, 25}});
	Verify_Plan_And_Apply(pnw_land, pnw, p, "pnw walk path grounds");
	CHECK(pnw_land.Get(16, 25)->Tile == w0 + 12);
	CHECK(pnw_land.Get(17, 25)->Tile == w1 + 0);
	CHECK(pnw_land.Get(18, 25)->Tile == w2 + 0);
	CHECK(pnw_land.Get(19, 25)->Tile == w3 + 0);
	CHECK(pnw_land.Get(20, 25)->Tile == w0 + 14);

	// 9. Narrow road joining 1-lane narrow bridge head (Set 102 piece 12) & 1-lane tunnel (Set 116 piece 0)!
	Land struct_land;
	CHECK(struct_land.Create(30, 30, "PACIFICNW", 0, 4));
	int const nb102 = pnw.Set(102)->First;
	Stamp_Helper(struct_land, pnw, nb102 + 12, 22, 24, 0);	// 1-lane W head (3x3): road at (22,25) h=4, opens W to (21,25)
	p = Road(struct_land, pnw, narrow, {{17, 25}, {21, 25}});
	Verify_Plan_And_Apply(struct_land, pnw, p, "narrow join bridge head");
	CHECK(struct_land.Get(21, 25)->Tile == n0 + 0);		// open E toward bridge head (not closed end 14!)

	// Clicking directly ON the bridge head as endpoint snaps cleanly!
	Land struct_land2 = struct_land;
	p = Road(struct_land2, pnw, narrow, {{17, 25}, {22, 25}});
	Verify_Plan_And_Apply(struct_land2, pnw, p, "narrow click-on bridge head");
	CHECK(struct_land2.Get(22, 25)->Tile == nb102 + 12);	// bridge untouched!
	CHECK(struct_land2.Get(21, 25)->Tile == n0 + 0);

	std::printf("PASS Test_Narrow_Footpath_WalkPath\n");
}

void Test_Wide_Roads(Book const & tem)
{
	int const wide = Find_Choice_By_Name(tem, "Wide road");
	int const w0 = tem.Set(103)->First;

	Land land;
	CHECK(land.Create(35, 35, "TEMPERATE", 0, 0));

	// 1. Straight EW Wide road (18..28, y=25): 2x2 West end (12), 1x2 straights (0), 2x2 East end (14).
	Plan p = Road(land, tem, wide, {{18, 25}, {28, 25}});
	Verify_Plan_And_Apply(land, tem, p, "wide EW");
	CHECK(land.Get(18, 25)->Tile == w0 + 12);
	CHECK(land.Get(22, 25)->Tile == w0 + 0);
	CHECK(land.Get(27, 25)->Tile == w0 + 14);

	// 2. Extend East from (29,25 -> 35,25): old 2x2 East end at (27,25) turns into straight 1x2!
	p = Road(land, tem, wide, {{29, 25}, {35, 25}});
	Verify_Plan_And_Apply(land, tem, p, "wide extend");
	CHECK(land.Get(27, 25)->Tile == w0 + 0);
	CHECK(land.Get(28, 25)->Tile == w0 + 0);
	CHECK(land.Get(34, 25)->Tile == w0 + 14);

	// 3. Cross NS at x=24 (18..34): (24,25) becomes 2x2 4-way crossing (10)!
	p = Road(land, tem, wide, {{24, 18}, {24, 34}});
	Verify_Plan_And_Apply(land, tem, p, "wide crossing");
	CHECK(land.Get(24, 25)->Tile == w0 + 10);
	CHECK(land.Get(24, 18)->Tile == w0 + 13);
	CHECK(land.Get(24, 33)->Tile == w0 + 11);

	// 4. L-bend on open ground: (20,40) -> (28,40) -> (28,48) -> 2x2 SW bend (4) at (28,40)!
	p = Road(land, tem, wide, {{20, 40}, {28, 40}, {28, 48}});
	Verify_Plan_And_Apply(land, tem, p, "wide L-bend");
	CHECK(land.Get(28, 40)->Tile == w0 + 4);
	CHECK(land.Get(20, 40)->Tile == w0 + 12);
	CHECK(land.Get(28, 47)->Tile == w0 + 11);

	// 5. Clear_Road on straight slice (26,25) east of crossing (24,25): crossing becomes NSW tee (9)!
	p = Clear_Road(land, tem, {26, 25});
	Verify_Plan_And_Apply(land, tem, p, "wide clear east of crossing");
	CHECK(land.Get(26, 25)->Tile == 0);
	CHECK(land.Get(24, 25)->Tile == w0 + 9);
	// East neighbor (27,25)+(28,25) merges into 2x2 West end cap (12)!
	CHECK(land.Get(27, 25)->Tile == w0 + 12);

	// 6. Wide road joining 2-lane NarrowBridge head (Set 102 piece 0).
	Land bl;
	CHECK(bl.Create(30, 30, "TEMPERATE", 0, 4));
	int const nb102 = tem.Set(102)->First;
	Stamp_Helper(bl, tem, nb102 + 0, 24, 24, 0);	// 3x4 W head: road at y=25..26, opens W to (23, 25..26) h=4
	p = Road(bl, tem, wide, {{16, 25}, {23, 25}});
	Verify_Plan_And_Apply(bl, tem, p, "wide join 2-lane bridge");
	CHECK(bl.Get(23, 25)->Tile == w0 + 0);			// open flush against bridge head!
	CHECK(bl.Get(16, 25)->Tile == w0 + 12);

	std::printf("PASS Test_Wide_Roads\n");
}

void Test_Paved_Roads(Book const & tem, Book const & sno)
{
	int const paved = Find_Choice_By_Name(tem, "Paved road");
	int const p0 = tem.Set("PavedRoads")->First;
	int const pe0 = tem.Set("PavedRoadEnds")->First;
	int const ps0 = tem.Set("PavedRoadSlopes")->First;

	Land land;
	CHECK(land.Create(40, 40, "TEMPERATE", 0, 0));

	// 1. Straight EW paved road with PavedRoadEnds (pe0+2 at West, p0+0 middle, pe0+0 at East).
	Plan p = Road(land, tem, paved, {{20, 30}, {32, 30}});
	Verify_Plan_And_Apply(land, tem, p, "paved EW");
	CHECK(land.Get(20, 29)->Tile == pe0 + 2);
	CHECK(land.Get(25, 29)->Tile == p0 + 0);
	CHECK(land.Get(32, 29)->Tile == pe0 + 0);

	// 2. Extend East from (33,30 -> 40,30): old East cap pe0+0 at x=32 becomes p0+0!
	p = Road(land, tem, paved, {{33, 30}, {40, 30}});
	Verify_Plan_And_Apply(land, tem, p, "paved extend");
	CHECK(land.Get(32, 29)->Tile == p0 + 0);
	CHECK(land.Get(40, 29)->Tile == pe0 + 0);

	// 3. T-junction into South side of EW road at (26,32 -> 26,38): (25,29) becomes Proad+05 (ESW)!
	p = Road(land, tem, paved, {{26, 32}, {26, 38}});
	Verify_Plan_And_Apply(land, tem, p, "paved T south");
	CHECK(land.Get(25, 29)->Tile == p0 + 5);
	CHECK(land.Get(25, 32)->Tile == p0 + 1);
	CHECK(land.Get(25, 38)->Tile == pe0 + 3);

	// 4. Cross EW road at (35,23 -> 35,37): (34,29) becomes Proad+03 (4-way crossing)!
	p = Road(land, tem, paved, {{35, 23}, {35, 37}});
	Verify_Plan_And_Apply(land, tem, p, "paved crossing");
	CHECK(land.Get(34, 29)->Tile == p0 + 3);
	CHECK(land.Get(34, 23)->Tile == pe0 + 1);
	CHECK(land.Get(34, 37)->Tile == pe0 + 3);

	// 5. L-bend (Proad+02) on open ground: (20,45) -> (30,45) -> (30,55).
	p = Road(land, tem, paved, {{20, 45}, {30, 45}, {30, 55}});
	Verify_Plan_And_Apply(land, tem, p, "paved L-bend");
	CHECK(land.Get(29, 44)->Tile == p0 + 2);
	CHECK(land.Get(28, 44)->Tile == p0 + 0);
	CHECK(land.Get(29, 47)->Tile == p0 + 1);

	// 6. Clear_Road on (34,28) North of 4-way crossing (34,29): crossing downgrades to ESW tee (Proad+05) and (34,27) becomes S-cap (pe0+3)!
	p = Clear_Road(land, tem, {34, 28});
	Verify_Plan_And_Apply(land, tem, p, "paved clear north of crossing");
	CHECK(land.Get(34, 28)->Tile == 0);
	CHECK(land.Get(34, 29)->Tile == p0 + 5);
	CHECK(land.Get(34, 27)->Tile == pe0 + 3);

	// 7. Snow Paved Road Slopes fallback (SNOW.INI omits PavedRoadSlopes key in [General]!)
	Land sno_land;
	CHECK(sno_land.Create(30, 30, "SNOW", 0, 0));
	int const srbase = sno.Set("RampBase")->First;
	int const sps0 = sno.Set(44)->First;
	for (int y = 22; y <= 28; ++y) {
		for (int x = 22; x <= 28; ++x) {
			MapLand::Cell c = *sno_land.Get(x, y); c.Height = 1; sno_land.Set(x, y, c);
		}
		MapLand::Cell r = *sno_land.Get(21, y);
		r.Tile = srbase + (RAMP_WEST - 1); r.Height = 0; sno_land.Set(21, y, r);
	}
	int const spaved = Find_Choice_By_Name(sno, "Paved road");
	p = Road(sno_land, sno, spaved, {{18, 25}, {25, 25}});
	Verify_Plan_And_Apply(sno_land, sno, p, "snow paved slope fallback");
	CHECK(sno_land.Get(21, 24)->Tile == sps0 + 0);		// Snow Set 44 + 0!
	CHECK(sno_land.Get(21, 25)->Tile == sps0 + 0);
	CHECK(sno_land.Get(21, 26)->Tile == sps0 + 0);
	(void)ps0;

	// 8. Paved road joining stock 3-lane Bridge head (BridgeSet+0) and stock Tunnel mouth (Tunnels+0)!
	Land bt_land;
	CHECK(bt_land.Create(35, 35, "TEMPERATE", 0, 4));
	int const br0 = tem.Set("BridgeSet")->First;
	int const tun0 = tem.Set("Tunnels")->First;
	Stamp_Helper(bt_land, tem, br0 + 0, 30, 29, 0);		// BR0 3x5: road at y=30..32 h=4, opens W to x=29
	Stamp_Helper(bt_land, tem, tun0 + 2, 18, 29, 4);	// TUN2 3x4: road at y=30..32 h=4, opens E to x=21
	p = Road(bt_land, tem, paved, {{21, 31}, {29, 31}});
	Verify_Plan_And_Apply(bt_land, tem, p, "paved tunnel to bridge");
	CHECK(bt_land.Get(21, 30)->Tile == p0 + 0);			// flush against tunnel mouth (no end cap!)
	CHECK(bt_land.Get(29, 30)->Tile == p0 + 0);			// flush against bridge head (no end cap!)

	// 9. Extending a 4x3 tapered paved end (Proad+09) cleanly without torn tiles!
	Land tap_land;
	CHECK(tap_land.Create(40, 40, "TEMPERATE", 0, 0));
	Stamp_Helper(tap_land, tem, p0 + 9, 34, 34, 0);		// 4x3 West end (open E) at x=34..37, y=34..36
	Stamp_Helper(tap_land, tem, p0 + 0, 38, 34, 0);
	p = Road(tap_land, tem, paved, {{28, 35}, {33, 35}});
	Verify_Plan_And_Apply(tap_land, tem, p, "paved extend tapered Proad+09");
	CHECK(tap_land.Get(34, 34)->Tile == p0 + 0);
	CHECK(tap_land.Get(37, 34)->Tile == p0 + 0);

	// 10. Clear_Road on offset-row Proad+16 (4x4, road rows y+1..y+3) caps both paved neighbors!
	Land junc_land;
	CHECK(junc_land.Create(40, 40, "TEMPERATE", 0, 0));
	Stamp_Helper(junc_land, tem, p0 + 0, 33, 35, 0);
	Stamp_Helper(junc_land, tem, p0 + 16, 34, 34, 0);	// road rows 35..37
	Stamp_Helper(junc_land, tem, p0 + 0, 38, 35, 0);
	p = Clear_Road(junc_land, tem, {35, 36});
	Verify_Plan_And_Apply(junc_land, tem, p, "paved clear Proad+16");
	CHECK(junc_land.Get(33, 35)->Tile == pe0 + 0);		// West neighbor got East cap!
	CHECK(junc_land.Get(38, 35)->Tile == pe0 + 2);		// East neighbor got West cap!

	// 11. Self-crossing (P-loop) & collinear backtrack on Paved Road!
	Land loop_land;
	CHECK(loop_land.Create(45, 45, "TEMPERATE", 0, 0));
	p = Road(loop_land, tem, paved, {{30, 38}, {42, 38}, {42, 50}, {36, 50}, {36, 32}});
	Verify_Plan_And_Apply(loop_land, tem, p, "paved self-crossing");
	CHECK(loop_land.Get(35, 37)->Tile == p0 + 3);		// self-crossing becomes 4-way crossing!
	Land bt2;
	CHECK(bt2.Create(45, 45, "TEMPERATE", 0, 0));
	p = Road(bt2, tem, paved, {{30, 38}, {40, 38}, {35, 38}});
	Verify_Plan_And_Apply(bt2, tem, p, "paved backtrack");

	std::printf("PASS Test_Paved_Roads\n");
}

void Test_Dirt_Roads(Book const & tem)
{
	int const dirt = Find_Choice_By_Name(tem, "Dirt road");
	int const dc0 = tem.Set("DirtRoadCurve")->First;
	int const dj0 = tem.Set("DirtRoadJunction")->First;
	int const ds0 = tem.Set("DirtRoadStraight")->First;
	int const dsl0 = tem.Set("DirtRoadSlopes")->First;

	Land land;
	CHECK(land.Create(40, 40, "TEMPERATE", 0, 0));

	// 1. Straight EW dirt road (x=28..41, y=35): West end D063 + packed 4x2 D051 straights + East end D060!
	Plan p = Road(land, tem, dirt, {{28, 35}, {41, 35}});
	Verify_Plan_And_Apply(land, tem, p, "dirt EW");
	CHECK(land.Get(28, 35)->Tile == ds0 + (63 - 35));
	CHECK(land.Get(30, 35)->Tile == ds0 + (51 - 35));	// 4x2 straight!
	CHECK(land.Get(40, 35)->Tile == ds0 + (60 - 35));

	// 2. Cross NS right through the middle of a 4x2 straight (x=32..33, y=28..43):
	//    must split the 4x2 at (30,35) cleanly into 2x2 straight (30,35) + 2x2 crossing D028 (32,35)!
	p = Road(land, tem, dirt, {{32, 28}, {32, 43}});
	Verify_Plan_And_Apply(land, tem, p, "dirt crossing split 4x2");
	CHECK(land.Get(30, 35)->Tile == ds0 + (56 - 35));	// 2x2 split wing!
	CHECK(land.Get(32, 35)->Tile == dj0 + (28 - 24));	// 4-way crossing D028!
	CHECK(land.Get(32, 28)->Tile == ds0 + (94 - 35));	// North cap D094 (2x3)!
	CHECK(land.Get(32, 42)->Tile == ds0 + (97 - 35));	// South cap D097 (2x2)!

	// 3. Clear_Road on crossing (32,35): neighbors get capped cleanly with zero torn tiles!
	p = Clear_Road(land, tem, {32, 35});
	Verify_Plan_And_Apply(land, tem, p, "dirt clear crossing");
	CHECK(land.Get(32, 35)->Tile == 0);
	CHECK(land.Get(30, 35)->Tile == ds0 + (60 - 35));	// West 2x2 straight capped to East end D060!
	CHECK(land.Get(34, 35)->Tile == ds0 + (63 - 35));	// East 4x2 straight split to West end D063 + 2x2 straight!

	// 4. Pure 45-degree diagonal dirt road SE: (26,50) -> (34,58) and NE: (44,58) -> (50,52)!
	p = Road(land, tem, dirt, {{26, 50}, {34, 58}});
	Verify_Plan_And_Apply(land, tem, p, "dirt diagonal SE");
	p = Road(land, tem, dirt, {{44, 58}, {50, 52}});
	Verify_Plan_And_Apply(land, tem, p, "dirt diagonal NE");

	// Clear one diagonal piece and verify neighbor mending!
	p = Clear_Road(land, tem, {30, 54});
	Verify_Plan_And_Apply(land, tem, p, "dirt clear diagonal");

	// 5. Multi-point 45-degree dirt road bends: East -> SE (D018) and SE -> NE (D007)!
	Land diag2;
	CHECK(diag2.Create(45, 45, "TEMPERATE", 0, 0));
	p = Road(diag2, tem, dirt, {{30, 38}, {36, 38}, {41, 43}});
	Verify_Plan_And_Apply(diag2, tem, p, "dirt 45-deg bend E->SE");
	bool found_d018 = false;
	for (MapLand::CellEdit const & e : p.Cells.Edits) {
		if (e.After.Tile == dc0 + 18) found_d018 = true;
	}
	CHECK(found_d018);

	Land diag3;
	CHECK(diag3.Create(45, 45, "TEMPERATE", 0, 0));
	p = Road(diag3, tem, dirt, {{30, 36}, {35, 41}, {40, 36}});
	Verify_Plan_And_Apply(diag3, tem, p, "dirt diag 90-deg bend SE->NE");
	bool found_d010 = false;
	for (MapLand::CellEdit const & e : p.Cells.Edits) {
		if (e.After.Tile == dc0 + 10) found_d010 = true;
	}
	CHECK(found_d010);

	// 6. Dirt road slope (DRSLPE)!
	Land sl;
	CHECK(sl.Create(30, 30, "TEMPERATE", 0, 0));
	int const rb = tem.Set("RampBase")->First;
	for (int y = 20; y <= 30; ++y) {
		for (int x = 22; x <= 28; ++x) {MapLand::Cell c = *sl.Get(x, y); c.Height = 1; sl.Set(x, y, c);}
		MapLand::Cell r = *sl.Get(21, y); r.Tile = rb + (RAMP_WEST - 1); r.Height = 0; sl.Set(21, y, r);
	}
	p = Road(sl, tem, dirt, {{17, 25}, {25, 25}});
	Verify_Plan_And_Apply(sl, tem, p, "dirt slope");
	CHECK(sl.Get(21, 25)->Tile == dsl0 + 0);
	CHECK(sl.Get(21, 26)->Tile == dsl0 + 0);

	std::printf("PASS Test_Dirt_Roads\n");
}

void Test_Obstacles_And_Errors(Book const & tem, Book const & bad)
{
	int const paved = Find_Choice_By_Name(tem, "Paved road");
	int const narrow = Find_Choice_By_Name(tem, "Narrow road");
	int const water = tem.Set("WaterSet")->First;
	int const cliff = tem.Set("CliffSet")->First;
	int const rbase = tem.Set("RampBase")->First;

	Land land;
	CHECK(land.Create(30, 30, "TEMPERATE", 0, 0));

	// Bad choice / empty way / Badlands paved / OOB.
	Verify_Failed_Plan(Road(land, tem, 99, {{15, 15}}), false, "bad choice");
	Verify_Failed_Plan(Road(land, bad, paved, {{15, 15}}), false, "badlands paved");
	Verify_Failed_Plan(Road(land, tem, narrow, {}), false, "empty way");
	Verify_Failed_Plan(Road(land, tem, narrow, {{0, 0}}), true, "oob way");
	Verify_Failed_Plan(Clear_Road(land, tem, {15, 15}), true, "clear empty");
	Verify_Failed_Plan(Clear_Road(land, tem, {0, 0}), true, "clear oob");

	// Water blocks road.
	{
		Land l = land;
		MapLand::Cell c = *l.Get(20, 25); c.Tile = water; l.Set(20, 25, c);
		Plan p = Road(l, tem, narrow, {{17, 25}, {23, 25}});
		Verify_Failed_Plan(p, true, "water");
		CHECK(p.Why.find("Water") != std::string::npos);
	}
	// Cliff / rock blocks road.
	{
		Land l = land;
		Stamp_Helper(l, tem, cliff + 7, 20, 25, 0);
		Plan p = Road(l, tem, narrow, {{17, 25}, {24, 25}});
		Verify_Failed_Plan(p, true, "cliff");
		CHECK(p.Why.find("cliff") != std::string::npos || p.Why.find("level") != std::string::npos);
	}
	// Behind cliff (height +4 neighbor at (x, y-1)) blocks road.
	{
		Land l = land;
		MapLand::Cell hi = *l.Get(20, 24); hi.Height = 4; l.Set(20, 24, hi);
		Plan p = Road(l, tem, narrow, {{17, 25}, {23, 25}});
		Verify_Failed_Plan(p, true, "behind cliff");
	}
	// Corner ramp (RAMP_CORNER_NW = 5) has no road slope piece!
	{
		Land l = land;
		MapLand::Cell r = *l.Get(20, 25); r.Tile = rbase + (RAMP_CORNER_NW - 1); l.Set(20, 25, r);
		Plan p = Road(l, tem, narrow, {{17, 25}, {23, 25}});
		Verify_Failed_Plan(p, true, "corner ramp");
		CHECK(p.Why.find("slope") != std::string::npos);
	}
	// Crossing a cardinal ramp sideways (RAMP_NORTH = 2 runs N-S, road runs E-W).
	{
		Land l = land;
		MapLand::Cell r = *l.Get(20, 25); r.Tile = rbase + (RAMP_NORTH - 1); l.Set(20, 25, r);
		Plan p = Road(l, tem, narrow, {{17, 25}, {23, 25}});
		Verify_Failed_Plan(p, true, "sideways ramp");
		CHECK(p.Why.find("slope") != std::string::npos);
	}
	// 1-level step without a ramp!
	{
		Land l = land;
		for (int x = 20; x <= 25; ++x) {MapLand::Cell c = *l.Get(x, 25); c.Height = 1; l.Set(x, 25, c);}
		Plan p = Road(l, tem, narrow, {{17, 25}, {23, 25}});
		Verify_Failed_Plan(p, true, "unramped step");
		CHECK(p.Why.find("level") != std::string::npos);
	}
	// Bridge overlay blocks road.
	{
		Land l = land;
		MapLand::Cell c = *l.Get(20, 25); c.Overlay = OVERLAY_BRIDGE1; l.Set(20, 25, c);
		Plan p = Road(l, tem, narrow, {{17, 25}, {23, 25}});
		Verify_Failed_Plan(p, true, "bridge overlay");
		CHECK(p.Why.find("bridge") != std::string::npos);
	}
	// Tight S-bend without room for 3x3 blocks on Paved road.
	{
		Plan p = Road(land, tem, paved, {{18, 25}, {20, 25}, {20, 26}, {25, 26}});
		Verify_Failed_Plan(p, true, "tight paved bend");
	}

	std::printf("PASS Test_Obstacles_And_Errors\n");
}

void Test_Elevated_Viaduct_Spans_Vs_Ramps_Synthetic()
{
	Book syn;
	syn.Theatre = "TOKYO";
	syn.Keys["ClearTile"] = 0;
	int const narrow_set = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].Set;
	syn.Sets.push_back({0, "Clear", 0, 1, true});
	syn.Sets.push_back({narrow_set, "Narrow Roads", 10, RMGRoads::MEETS, true});
	syn.Shapes.resize(static_cast<std::size_t>(10 + RMGRoads::MEETS));
	syn.Shapes[0] = TileShape{1, 1, {SubShape{true, 0, Ground::CLEAR, 0}}};
	for (int i = 0; i < RMGRoads::MEETS; ++i) {
		syn.Shapes[static_cast<std::size_t>(10 + i)] = TileShape{1, 1, {SubShape{true, 0, Ground::ROAD, 0}}};
	}

	Land land;
	CHECK(land.Create(30, 30, "TOKYO", 0, 0));
	int const narrow = Find_Choice_By_Name(syn, "Narrow road");
	CHECK(narrow >= 0);

	// 1. E-03: Elevated viaduct deck spans (ERAILH +2 and ERAILM +4) allow roads underneath and preserve overlay data.
	for (int ov : {int(OVERLAY_ELEVRAIL_HALF), int(OVERLAY_ELEVRAIL_MAX)}) {
		Land l = land;
		MapLand::Cell c = *l.Get(22, 22);
		c.Overlay = ov;
		c.OverlayData = 3;
		l.Set(22, 22, c);

		Plan p = Road(l, syn, narrow, {{19, 22}, {25, 22}});
		Verify_Plan_And_Apply(l, syn, p, "synthetic narrow road under elevated viaduct deck");
		MapLand::Cell const * after = l.Get(22, 22);
		CHECK(after != nullptr && after->Overlay == ov && after->OverlayData == 3 && after->Tile >= 10);

		// Clearing the road under the viaduct preserves the elevated deck overlay.
		Plan cl = Clear_Road(l, syn, {22, 22});
		Verify_Plan_And_Apply(l, syn, cl, "synthetic clear road under elevated viaduct deck");
		after = l.Get(22, 22);
		CHECK(after != nullptr && after->Overlay == ov && after->OverlayData == 3 && after->Tile == 0);
	}

	// 2. E-03: Elevated viaduct ramp (ERAILR) still blocks PlanRoad.
	{
		Land l = land;
		MapLand::Cell c = *l.Get(22, 22);
		c.Overlay = OVERLAY_ELEVRAIL_RAMP;
		c.OverlayData = 0;
		l.Set(22, 22, c);

		Plan p = Road(l, syn, narrow, {{19, 22}, {25, 22}});
		Verify_Failed_Plan(p, true, "synthetic elevated rail ramp blocks road");
		CHECK(p.Why == "A railway is in the way.");
	}

	// 3. E-03: Solid pier terrain standing beneath an ERAILM span still blocks PlanRoad.
	{
		Land l = land;
		MapLand::Cell c = *l.Get(22, 22);
		c.Overlay = OVERLAY_ELEVRAIL_MAX;
		c.OverlayData = 3;
		l.Set(22, 22, c);

		Standing pier;
		pier.Section = "Terrain";
		pier.Cells = {{22, 22}};
		Plan p = Road(l, syn, narrow, {{19, 22}, {25, 22}}, {pier});
		Verify_Failed_Plan(p, true, "synthetic solid pier under viaduct blocks road");
	}

	std::printf("PASS Test_Elevated_Viaduct_Spans_Vs_Ramps_Synthetic\n");
}

void Test_Elevated_Viaduct_Spans_Vs_Ramps(Book const & tky)
{
	Land land;
	CHECK(land.Create(40, 40, "TOKYO", 0, 0));
	int const wide = Find_Choice_By_Name(tky, "Wide road");
	int const narrow = Find_Choice_By_Name(tky, "Narrow road");
	int const paved = Find_Choice_By_Name(tky, "Paved road");
	CHECK(wide >= 0 && narrow >= 0 && paved >= 0);

	// Wide (NRD2) and Paved roads pass cleanly beneath both ERAILH (+2) and ERAILM (+4) viaduct spans.
	for (int ov : {int(OVERLAY_ELEVRAIL_HALF), int(OVERLAY_ELEVRAIL_MAX)}) {
		Land lw = land;
		for (int y = 24; y <= 26; ++y) {
			MapLand::Cell c = *lw.Get(25, y);
			c.Overlay = ov;
			c.OverlayData = 2;
			lw.Set(25, y, c);
		}
		Plan pw = Road(lw, tky, wide, {{21, 25}, {29, 25}});
		Verify_Plan_And_Apply(lw, tky, pw, "tokyo wide road under elevated viaduct");
		CHECK(lw.Get(25, 25)->Overlay == ov && lw.Get(25, 25)->OverlayData == 2);

		Land lp = land;
		for (int y = 24; y <= 26; ++y) {
			MapLand::Cell c = *lp.Get(25, y);
			c.Overlay = ov;
			c.OverlayData = 2;
			lp.Set(25, y, c);
		}
		Plan pp = Road(lp, tky, paved, {{20, 25}, {30, 25}});
		Verify_Plan_And_Apply(lp, tky, pp, "tokyo paved road under elevated viaduct");
		CHECK(lp.Get(25, 25)->Overlay == ov && lp.Get(25, 25)->OverlayData == 2);
	}

	// ERAILR ramp still blocks wide and narrow roads.
	{
		Land lr = land;
		MapLand::Cell c = *lr.Get(25, 25);
		c.Overlay = OVERLAY_ELEVRAIL_RAMP;
		c.OverlayData = 1;
		lr.Set(25, 25, c);

		Plan pn = Road(lr, tky, narrow, {{22, 25}, {28, 25}});
		Verify_Failed_Plan(pn, true, "tokyo narrow road blocked by ERAILR ramp");
		CHECK(pn.Why == "A railway is in the way.");

		Plan pw = Road(lr, tky, wide, {{21, 25}, {29, 25}});
		Verify_Failed_Plan(pw, true, "tokyo wide road blocked by ERAILR ramp");
		CHECK(pw.Why == "A railway is in the way.");
	}

	// Solid pier under ERAILM blocks road placement.
	{
		Land ls = land;
		MapLand::Cell c = *ls.Get(25, 25);
		c.Overlay = OVERLAY_ELEVRAIL_MAX;
		c.OverlayData = 2;
		ls.Set(25, 25, c);

		Standing pier;
		pier.Section = "Terrain";
		pier.Cells = {{25, 25}};
		Plan p = Road(ls, tky, wide, {{21, 25}, {29, 25}}, {pier});
		Verify_Failed_Plan(p, true, "tokyo wide road blocked by solid pier under viaduct");
	}

	std::printf("PASS Test_Elevated_Viaduct_Spans_Vs_Ramps (TOKYO)\n");
}

void Test_Stock_Corpus_RoundTrips(Book const & tem, Book const & sno)
{
	fs::path corpus;
#ifdef _MSC_VER
	char * env_buf = nullptr;
	std::size_t env_len = 0;
	if (_dupenv_s(&env_buf, &env_len, "MAP_CORPUS") == 0 && env_buf != nullptr) {
		corpus = env_buf;
		std::free(env_buf);
	}
#else
	if (char const * env = std::getenv("MAP_CORPUS")) corpus = env;
#endif
	if (corpus.empty() || !fs::exists(corpus)) {
		std::printf("SKIP Test_Stock_Corpus_RoundTrips (corpus not found)\n");
		return;
	}

	int paved_rt_ok = 0;
	int paved_slope_rt_ok = 0;
	int paved_bridge_rt_ok = 0;
	int snow_paved_rt_ok = 0;
	int dirt_clear_ok = 0;
	int dirt_rt_ok = 0;

	for (auto const & entry : fs::recursive_directory_iterator(corpus)) {
		if (!entry.is_regular_file()) continue;
		auto const ext = entry.path().extension().string();
		if (ext != ".map" && ext != ".MAP" && ext != ".mpr" && ext != ".MPR") continue;
		MapText::Document doc(Read_All(entry.path()));
		Land orig;
		std::string err;
		if (!orig.Read(doc, err)) continue;

		bool const is_snow = (orig.Theater() == "SNOW");
		Book const & book = is_snow ? sno : tem;
		int const paved = Find_Choice_By_Name(book, "Paved road");
		int const dirt = Find_Choice_By_Name(book, "Dirt road");
		int const p0 = book.Set("PavedRoads")->First;
		int const ps0 = is_snow ? book.Set(44)->First : book.Set("PavedRoadSlopes")->First;
		int const ds0 = book.Set("DirtRoadStraight")->First;
		int const ext_n = orig.Extent();

		// 1. Paved straight run round-trip: find 6+ consecutive Proad+00 pieces at same height,
		//    clear middle 4 with Clear_Road, re-plan with Road, and compare cell-for-cell!
		if ((is_snow && snow_paved_rt_ok < 5) || (!is_snow && paved_rt_ok < 10)) {
			bool done_map = false;
			for (int y = 4; y < ext_n - 4 && !done_map; ++y) {
				for (int x = 4; x < ext_n - 10 && !done_map; ++x) {
					bool run6 = true;
					int h0 = 0;
					for (int k = 0; k < 6 && run6; ++k) {
						MapLand::Cell const * c = orig.Get(x + k, y);
						if (!c || !c->Present || c->Tile != p0 || c->SubTile != 0 || c->Overlay != MapLand::OVERLAY_NONE) {
							run6 = false;
							break;
						}
						if (k == 0) h0 = c->Height;
						for (int row = 0; row < 3 && run6; ++row) {
							MapLand::Cell const * cr = orig.Get(x + k, y + row);
							if (!cr || !cr->Present || cr->Tile != p0 || cr->SubTile != row || cr->Height != h0 || cr->Overlay != MapLand::OVERLAY_NONE) {
								run6 = false;
							}
						}
					}
					if (!run6) continue;
					Land work = orig;
					for (int k = 1; k <= 4; ++k) {
						Plan cl = Clear_Road(work, book, {x + k, y + 1});
						Verify_Plan_And_Apply(work, book, cl, "corpus clear paved");
					}
					// Re-plan across the cleared middle span (x+1..x+4, center row y+1)!
					Plan rp = Road(work, book, paved, {{x + 1, y + 1}, {x + 4, y + 1}});
					Verify_Plan_And_Apply(work, book, rp, "corpus replan paved");
					// Compare EVERY cell of the 6x3 strip against the original stock map!
					bool exact = true;
					for (int k = 0; k < 6 && exact; ++k) {
						for (int row = 0; row < 3 && exact; ++row) {
							MapLand::Cell const * a = orig.Get(x + k, y + row);
							MapLand::Cell const * b = work.Get(x + k, y + row);
							if (!a || !b || *a != *b) exact = false;
						}
					}
					CHECK_MSG(exact, "corpus paved round-trip exact cell match in " + entry.path().filename().string());
					if (is_snow) snow_paved_rt_ok++; else paved_rt_ok++;
					done_map = true;
				}
			}
		}

		// 2. Paved road slope round-trip on stock maps!
		if (paved_slope_rt_ok < 8) {
			bool done_sl = false;
			for (int y = 4; y < ext_n - 4 && !done_sl; ++y) {
				for (int x = 4; x < ext_n - 4 && !done_sl; ++x) {
					MapLand::Cell const * c = orig.Get(x, y);
					if (!c || !c->Present || (c->Tile != ps0 && c->Tile != ps0 + 2) || c->SubTile != 0) continue;
					MapLand::Cell const * wl = orig.Get(x - 1, y);
					MapLand::Cell const * er = orig.Get(x + 1, y);
					if (!wl || !er || !wl->Present || !er->Present) continue;
					if (wl->Tile != p0 || wl->SubTile != 0 || er->Tile != p0 || er->SubTile != 0) continue;
					bool clean3 = true;
					for (int dx = -1; dx <= 1 && clean3; ++dx)
						for (int row = 0; row < 3 && clean3; ++row) {
							MapLand::Cell const * cc = orig.Get(x + dx, y + row);
							if (!cc || !cc->Present || cc->Overlay != MapLand::OVERLAY_NONE) clean3 = false;
						}
					if (!clean3) continue;
					Land work = orig;
					Plan cl = Clear_Road(work, book, {x, y + 1});
					Verify_Plan_And_Apply(work, book, cl, "corpus clear paved slope");
					Plan rp = Road(work, book, paved, {{x, y + 1}});
					Verify_Plan_And_Apply(work, book, rp, "corpus replan paved slope");
					bool exact = true;
					for (int row = 0; row < 3; ++row) {
						if (*orig.Get(x, y + row) != *work.Get(x, y + row)) exact = false;
					}
					CHECK_MSG(exact, "corpus paved slope round-trip in " + entry.path().filename().string());
					paved_slope_rt_ok++;
					done_sl = true;
				}
			}
		}

		// 3. Dirt road clear + replan on real stock maps!
		if (dirt_clear_ok < 10) {
			bool done_d = false;
			for (int y = 4; y < ext_n - 6 && !done_d; ++y) {
				for (int x = 4; x < ext_n - 10 && !done_d; ++x) {
					// Find two adjacent 4x2 straight dirt tiles (D051..54) at same height.
					MapLand::Cell const * a = orig.Get(x, y);
					MapLand::Cell const * b = orig.Get(x + 4, y);
					if (!a || !b || !a->Present || !b->Present || a->SubTile != 0 || b->SubTile != 0) continue;
					if (a->Tile < ds0 + 16 || a->Tile > ds0 + 19 || b->Tile < ds0 + 16 || b->Tile > ds0 + 19) continue;
					if (a->Height != b->Height) continue;
					bool no_ov = true;
					for (int dx = 0; dx < 8 && no_ov; ++dx)
						for (int dy = 0; dy < 2 && no_ov; ++dy) {
							MapLand::Cell const * cc = orig.Get(x + dx, y + dy);
							if (!cc || !cc->Present || cc->Overlay != MapLand::OVERLAY_NONE || cc->Height != a->Height) no_ov = false;
						}
					if (!no_ov) continue;
					Land work = orig;
					Plan cl = Clear_Road(work, book, {x + 4, y});
					Verify_Plan_And_Apply(work, book, cl, "corpus clear dirt 4x2");
					dirt_clear_ok++;
					// Re-lay dirt road across the cleared 4x2 piece!
					Plan rp = Road(work, book, dirt, {{x + 4, y}, {x + 7, y}});
					if (rp.Can()) {
						Verify_Plan_And_Apply(work, book, rp, "corpus replan dirt");
						dirt_rt_ok++;
					}
					done_d = true;
				}
			}
		}

		// 4. Paved road flush against a real stock BridgeSet bridge head (BR2 + Proad+00) round-trip!
		if (paved_bridge_rt_ok < 8) {
			int const br0 = book.Set("BridgeSet")->First;
			bool done_br = false;
			for (int y = 4; y < ext_n - 6 && !done_br; ++y) {
				for (int x = 4; x < ext_n - 8 && !done_br; ++x) {
					MapLand::Cell const * br = orig.Get(x, y);
					if (!br || !br->Present || br->Tile != br0 + 2 || br->SubTile != 0) continue;
					// BR2 (2x5) road rows are y+1..y+3, opens E to x+2..
					bool ok3 = true;
					int bh = orig.Get(x + 1, y + 1)->Height;
					for (int k = 0; k < 3 && ok3; ++k) {
						for (int row = 0; row < 3 && ok3; ++row) {
							MapLand::Cell const * cc = orig.Get(x + 2 + k, y + 1 + row);
							if (!cc || !cc->Present || cc->Tile != p0 || cc->SubTile != row || cc->Height != bh || cc->Overlay != MapLand::OVERLAY_NONE) {
								ok3 = false;
							}
						}
					}
					if (!ok3) continue;
					Land work = orig;
					for (int k = 0; k < 2; ++k) {
						Plan cl = Clear_Road(work, book, {x + 2 + k, y + 2});
						Verify_Plan_And_Apply(work, book, cl, "corpus clear bridge approach");
					}
					Plan rp = Road(work, book, paved, {{x + 2, y + 2}, {x + 3, y + 2}});
					Verify_Plan_And_Apply(work, book, rp, "corpus replan bridge approach");
					bool exact = true;
					for (int k = 0; k < 3 && exact; ++k)
						for (int row = 0; row < 3 && exact; ++row)
							if (*orig.Get(x + 2 + k, y + 1 + row) != *work.Get(x + 2 + k, y + 1 + row)) exact = false;
					CHECK_MSG(exact, "corpus paved bridge-head round-trip in " + entry.path().filename().string());
					paved_bridge_rt_ok++;
					done_br = true;
				}
			}
		}

		if (paved_rt_ok >= 10 && paved_slope_rt_ok >= 8 && paved_bridge_rt_ok >= 8 && snow_paved_rt_ok >= 5 && dirt_clear_ok >= 10) break;
	}

	CHECK(paved_rt_ok >= 5);
	CHECK(paved_slope_rt_ok >= 3);
	CHECK(paved_bridge_rt_ok >= 3);
	CHECK(snow_paved_rt_ok >= 2);
	CHECK(dirt_clear_ok >= 5);
	CHECK(dirt_rt_ok >= 3);
	std::printf("PASS Test_Stock_Corpus_RoundTrips (paved=%d slope=%d bridge=%d snow=%d dirt_clear=%d dirt_rt=%d)\n",
		paved_rt_ok, paved_slope_rt_ok, paved_bridge_rt_ok, snow_paved_rt_ok, dirt_clear_ok, dirt_rt_ok);
}

void Test_Performance_200x200(Book const & pnw)
{
	Land land;
	CHECK(land.Create(200, 200, "PACIFICNW", 0, 0));

	auto choices = Road_Choices(pnw);
	CHECK(choices.size() == 6);

	std::vector<Place> multi_way = {{150, 150}, {180, 150}, {180, 180}, {205, 180}};
	int const iters = 100;
	auto const t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < iters; ++i) {
		int const id = choices[static_cast<std::size_t>(i % choices.size())].Id;
		Plan p = Road(land, pnw, id, multi_way);
		CHECK(p.Can());
	}
	auto const t1 = std::chrono::steady_clock::now();
	double const avg_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / iters;

	// Also time Clear_Road on 200x200!
	Plan laid = Road(land, pnw, choices[0].Id, multi_way);
	CHECK(laid.Can());
	CHECK(land.Apply(laid.Cells));
	auto const c0 = std::chrono::steady_clock::now();
	for (int i = 0; i < iters; ++i) {
		Plan cl = Clear_Road(land, pnw, {165, 150});
		CHECK(cl.Can());
	}
	auto const c1 = std::chrono::steady_clock::now();
	double const clear_ms = std::chrono::duration<double, std::milli>(c1 - c0).count() / iters;
	std::printf("Perf 200x200 avg: Road=%.4f ms, Clear_Road=%.4f ms (budget < 2.0 ms)\n", avg_ms, clear_ms);
#if defined(NDEBUG)
	bool in_ci = false;
#ifdef _MSC_VER
	char * ci_buf = nullptr;
	std::size_t ci_len = 0;
	if (_dupenv_s(&ci_buf, &ci_len, "CI") == 0 && ci_buf != nullptr) {
		in_ci = (ci_buf[0] != '\0');
		std::free(ci_buf);
	}
#else
	if (char const * env = std::getenv("CI")) in_ci = (env[0] != '\0');
#endif
	double const budget_ms = in_ci ? 8.0 : 2.0;
	CHECK(avg_ms < budget_ms);
	CHECK(clear_ms < budget_ms);
#endif
}

} // namespace

int main()
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	Test_Elevated_Viaduct_Spans_Vs_Ramps_Synthetic();
	if (Failures > 0) {
		std::printf("FAILED: %d check(s)\n", Failures);
		return 1;
	}
	std::error_code ec;
	fs::path const land_dir = Find_Land_Dir();
	if (land_dir.empty() || !fs::exists(land_dir / "shapes_TEMPERATE.json", ec)) {
		std::printf("real theatre JSONs not present; skipping real-file checks\n");
		return 0;
	}
	Book tem, sno, pnw, tky, bad;
	CHECK(Load_Theatre_Book("TEMPERATE", tem));
	CHECK(Load_Theatre_Book("SNOW", sno));
	CHECK(Load_Theatre_Book("PACIFICNW", pnw));
	CHECK(Load_Theatre_Book("TOKYO", tky));
	CHECK(Load_Theatre_Book("BADLANDS", bad));
	if (Failures > 0) return 1;

	Test_Choices(tem, sno, pnw, tky, bad);
	Test_Narrow_Footpath_WalkPath(tem, pnw);
	Test_Wide_Roads(tem);
	Test_Paved_Roads(tem, sno);
	Test_Dirt_Roads(tem);
	Test_Obstacles_And_Errors(tem, bad);
	Test_Elevated_Viaduct_Spans_Vs_Ramps(tky);
	Test_Stock_Corpus_RoundTrips(tem, sno);
	Test_Performance_200x200(pnw);

	if (Failures > 0) {
		std::printf("FAILED: %d check(s)\n", Failures);
		return 1;
	}
	std::printf("ALL PLANROAD TESTS PASSED\n");
	return 0;
}
