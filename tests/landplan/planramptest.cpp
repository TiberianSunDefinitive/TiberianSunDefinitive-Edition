// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbook.h"
#include "landplan.h"
#include "mapland.h"
#include "maptext.h"

#include "halfcliff.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rampcorners.h"
#include "rmgramps.h"
#include "rmgslopes.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace LandPlan;
namespace fs = std::filesystem;

namespace {

int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++Failed;
	}
}

// ---------------------------------------------------------------------------
// Minimal JSON loader for shapes_<THEATRE>.json and keys_<THEATRE>.json
// ---------------------------------------------------------------------------

struct JsonCursor {
	std::string_view S;
	std::size_t P = 0;

	void Skip_Ws()
	{
		while (P < S.size() && static_cast<unsigned char>(S[P]) <= 32) ++P;
	}
	bool Consume(char ch)
	{
		Skip_Ws();
		if (P < S.size() && S[P] == ch) { ++P; return true; }
		return false;
	}
	bool Read_String(std::string & out)
	{
		Skip_Ws();
		if (P >= S.size() || S[P] != '"') return false;
		++P;
		out.clear();
		while (P < S.size() && S[P] != '"') {
			if (S[P] == '\\' && P + 1 < S.size()) {
				++P;
				out.push_back(S[P++]);
			} else {
				out.push_back(S[P++]);
			}
		}
		if (P >= S.size() || S[P] != '"') return false;
		++P;
		return true;
	}
	bool Read_Int(int & out)
	{
		Skip_Ws();
		bool neg = false;
		if (P < S.size() && S[P] == '-') { neg = true; ++P; }
		if (P >= S.size() || S[P] < '0' || S[P] > '9') return false;
		int v = 0;
		while (P < S.size() && S[P] >= '0' && S[P] <= '9') {
			v = v * 10 + (S[P++] - '0');
		}
		out = neg ? -v : v;
		return true;
	}
	bool Read_Bool(bool & out)
	{
		Skip_Ws();
		if (S.substr(P, 4) == "true") { P += 4; out = true; return true; }
		if (S.substr(P, 5) == "false") { P += 5; out = false; return true; }
		return false;
	}
};

Ground Ground_From_Name(std::string_view n)
{
	if (n == "CLEAR") return Ground::CLEAR;
	if (n == "ROUGH") return Ground::ROUGH;
	if (n == "ROAD") return Ground::ROAD;
	if (n == "WATER") return Ground::WATER;
	if (n == "BEACH") return Ground::BEACH;
	if (n == "ROCK") return Ground::ROCK;
	if (n == "TUNNEL") return Ground::TUNNEL;
	if (n == "RAIL") return Ground::RAIL;
	if (n == "ICE") return Ground::ICE;
	if (n == "WEEDS") return Ground::WEEDS;
	return Ground::CLEAR;
}

std::string Read_Text_File(fs::path const & p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f.is_open()) return {};
	return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool Load_Book_From_Json(fs::path const & dir, std::string const & theatre, Book & out)
{
	std::string const shapes_txt = Read_Text_File(dir / ("shapes_" + theatre + ".json"));
	std::string const keys_txt = Read_Text_File(dir / ("keys_" + theatre + ".json"));
	if (shapes_txt.empty() || keys_txt.empty()) return false;

	out = Book{};
	out.Theatre = theatre;

	// Parse keys_<THEATRE>.json
	{
		JsonCursor c{keys_txt, 0};
		if (!c.Consume('{')) return false;
		while (!c.Consume('}')) {
			std::string k;
			int v = 0;
			if (!c.Read_String(k) || !c.Consume(':') || !c.Read_Int(v)) return false;
			out.Keys[k] = v;
			c.Consume(',');
		}
	}

	// Parse shapes_<THEATRE>.json
	{
		JsonCursor c{shapes_txt, 0};
		if (!c.Consume('{')) return false;
		while (!c.Consume('}')) {
			std::string top_key;
			if (!c.Read_String(top_key) || !c.Consume(':')) return false;
			if (top_key == "theatre") {
				std::string t;
				if (!c.Read_String(t)) return false;
				out.Theatre = t;
			} else if (top_key == "sets") {
				if (!c.Consume('[')) return false;
				while (!c.Consume(']')) {
					if (!c.Consume('{')) return false;
					TileSet ts;
					while (!c.Consume('}')) {
						std::string k;
						if (!c.Read_String(k) || !c.Consume(':')) return false;
						if (k == "number") c.Read_Int(ts.Number);
						else if (k == "name") c.Read_String(ts.Name);
						else if (k == "first") c.Read_Int(ts.First);
						else if (k == "count") c.Read_Int(ts.Count);
						else if (k == "placeable") c.Read_Bool(ts.Placeable);
						c.Consume(',');
					}
					out.Sets.push_back(std::move(ts));
					c.Consume(',');
				}
			} else if (top_key == "tiles") {
				if (!c.Consume('[')) return false;
				while (!c.Consume(']')) {
					if (!c.Consume('{')) return false;
					int tid = -1;
					TileShape shape;
					while (!c.Consume('}')) {
						std::string k;
						if (!c.Read_String(k) || !c.Consume(':')) return false;
						if (k == "tile") c.Read_Int(tid);
						else if (k == "width") c.Read_Int(shape.Width);
						else if (k == "height") c.Read_Int(shape.Height);
						else if (k == "subs") {
							if (!c.Consume('[')) return false;
							while (!c.Consume(']')) {
								if (!c.Consume('{')) return false;
								SubShape sub;
								while (!c.Consume('}')) {
									std::string sk;
									if (!c.Read_String(sk) || !c.Consume(':')) return false;
									if (sk == "present") c.Read_Bool(sub.Present);
									else if (sk == "height") c.Read_Int(sub.Height);
									else if (sk == "kind") {
										std::string gn;
										c.Read_String(gn);
										sub.Kind = Ground_From_Name(gn);
									} else if (sk == "ramp") c.Read_Int(sub.Ramp);
									c.Consume(',');
								}
								shape.Subs.push_back(sub);
								c.Consume(',');
							}
						}
						c.Consume(',');
					}
					if (tid >= 0) {
						if (static_cast<std::size_t>(tid) >= out.Shapes.size()) {
							out.Shapes.resize(static_cast<std::size_t>(tid) + 1);
						}
						out.Shapes[static_cast<std::size_t>(tid)] = std::move(shape);
					}
					c.Consume(',');
				}
			}
			c.Consume(',');
		}
	}
	return true;
}

// ---------------------------------------------------------------------------
// Synthetic Book builder (matches real TEM/PNW/TKY geometry without disk files)
// ---------------------------------------------------------------------------

void Set_Shape(Book & book, int tid, int w, int h, std::vector<SubShape> subs)
{
	if (static_cast<std::size_t>(tid) >= book.Shapes.size()) {
		book.Shapes.resize(static_cast<std::size_t>(tid) + 1);
	}
	book.Shapes[static_cast<std::size_t>(tid)] = TileShape{w, h, std::move(subs)};
}

Book Make_Synthetic_Book(bool with_half, bool with_curved_earth, bool with_curved_road)
{
	Book b;
	b.Theatre = "SYNTH";

	// ClearTile = set 0 (tile 0)
	b.Keys["ClearTile"] = 0;
	b.Sets.push_back(TileSet{0, "Clear", 0, 1, true});
	Set_Shape(b, 0, 1, 1, {{true, 0, Ground::CLEAR, 0}});

	// RampBase = set 9 (tiles 40..59)
	b.Keys["RampBase"] = 9;
	b.Sets.push_back(TileSet{9, "Ramps", 40, 20, true});
	for (int r = 1; r <= 20; ++r) {
		Set_Shape(b, 40 + r - 1, 1, 1, {{true, 0, r >= 17 ? Ground::ROUGH : Ground::CLEAR, r}});
	}

	// CliffSet = set 10 (tiles 60..99) using RMGSlopes::SHAPES
	b.Keys["CliffSet"] = 10;
	b.Sets.push_back(TileSet{10, "Cliffs", 60, 40, true});
	for (int p = 0; p < RMGSlopes::PIECES; ++p) {
		auto const & sh = RMGSlopes::SHAPES[p];
		std::vector<SubShape> subs(static_cast<std::size_t>(sh.Width * sh.Height));
		for (int i = 0; i < sh.Width * sh.Height; ++i) {
			if (RMGSlopes::Is_High(p, i)) subs[static_cast<std::size_t>(i)] = {true, 4, Ground::ROCK, 0};
			else if (RMGSlopes::Is_Low(p, i)) subs[static_cast<std::size_t>(i)] = {true, 0, Ground::ROCK, 0};
		}
		Set_Shape(b, 60 + p, sh.Width, sh.Height, std::move(subs));
	}

	// WaterSet = set 21 (tile 333)
	b.Keys["WaterSet"] = 21;
	b.Sets.push_back(TileSet{21, "Water", 333, 1, true});
	Set_Shape(b, 333, 1, 1, {{true, 0, Ground::WATER, 0}});

	// SlopeSetPieces = set 25 (tiles 403..412) — exact real subtile footprints
	b.Keys["SlopeSetPieces"] = 25;
	b.Sets.push_back(TileSet{25, "Slope Set Pieces", 403, 10, true});
	SubShape const E{false, 0, Ground::CLEAR, 0};
	auto C = [](int h, int r) { return SubShape{true, h, Ground::CLEAR, r}; };
	auto R = [](int h, int r) { return SubShape{true, h, Ground::ROCK, r}; };
	Set_Shape(b, 403, 3, 4, {E, C(3,11), C(3,4),  R(4,0), R(3,3), C(2,4),  R(0,0), R(0,1), C(1,4),  E, C(0,8), C(0,4)});
	Set_Shape(b, 404, 3, 4, {C(3,4), C(3,12), E,  C(2,4), R(3,1), R(4,0),  C(1,4), R(0,3), R(0,0),  C(0,4), C(0,7), E});
	Set_Shape(b, 405, 4, 3, {C(3,3), C(2,3), C(1,3), C(0,3),  C(3,10), R(3,2), R(0,4), C(0,7),  E, R(4,0), R(0,0), E});
	Set_Shape(b, 406, 4, 3, {E, R(4,0), R(0,0), E,  C(3,11), R(3,4), R(0,2), C(0,6),  C(3,3), C(2,3), C(1,3), C(0,3)});
	Set_Shape(b, 407, 3, 4, {E, C(0,5), C(0,2),  R(0,0), R(0,0), C(1,2),  R(4,0), R(3,3), C(2,2),  E, C(3,10), C(3,2)});
	Set_Shape(b, 408, 3, 4, {C(0,2), C(0,6), E,  C(1,2), R(0,3), R(0,0),  C(2,2), E, E,  C(3,2), E, E});
	Set_Shape(b, 409, 2, 2, {R(3,1), R(4,0),  C(3,9), E});
	Set_Shape(b, 410, 4, 3, {E, R(0,0), R(4,0), E,  C(0,5), R(0,0), R(3,4), C(3,12),  C(0,1), C(1,1), C(2,1), C(3,1)});
	Set_Shape(b, 411, 4, 3, {C(0,1), C(1,1), C(2,1), C(3,1),  C(0,8), R(0,4), E, E,  E, R(0,0), E, E});
	Set_Shape(b, 412, 2, 2, {R(3,2), C(3,9),  R(4,0), E});

	if (with_half) {
		b.Keys["HalfCliffSet"] = 100;
		b.Sets.push_back(TileSet{100, "Half Cliffs", 1300, 40, true});
		for (int p = 0; p < RMGSlopes::PIECES; ++p) {
			auto const & sh = RMGSlopes::SHAPES[p];
			std::vector<SubShape> subs(static_cast<std::size_t>(sh.Width * sh.Height));
			for (int i = 0; i < sh.Width * sh.Height; ++i) {
				if (RMGSlopes::Is_High(p, i)) subs[static_cast<std::size_t>(i)] = {true, 2, Ground::ROCK, 0};
				else if (RMGSlopes::Is_Low(p, i)) subs[static_cast<std::size_t>(i)] = {true, 0, Ground::ROCK, 0};
			}
			Set_Shape(b, 1300 + p, sh.Width, sh.Height, std::move(subs));
		}

		b.Keys["HalfCliffRamps"] = 101;
		b.Sets.push_back(TileSet{101, "Half Cliff Ramps", 1340, 8, true});
		Set_Shape(b, 1340, 2, 2, {R(2,0), R(0,0),  C(1,3), C(0,3)});
		Set_Shape(b, 1341, 2, 2, {C(1,3), C(0,3),  R(2,0), R(0,0)});
		Set_Shape(b, 1342, 2, 2, {R(2,0), C(1,4),  R(0,0), C(0,4)});
		Set_Shape(b, 1343, 2, 2, {C(1,4), R(2,0),  C(0,4), R(0,0)});
		Set_Shape(b, 1344, 2, 2, {E, R(2,0),  C(0,1), C(1,1)});
		Set_Shape(b, 1345, 2, 2, {C(0,1), C(1,1),  E, R(2,0)});
		Set_Shape(b, 1346, 2, 2, {E, C(0,2),  R(2,0), C(1,2)});
		Set_Shape(b, 1347, 2, 2, {C(0,2), E,  C(1,2), R(2,0)});
	}

	if (with_curved_earth || with_curved_road) {
		int const cnt = with_curved_road ? RMGRamps::PIECE_COUNT : RMGRamps::EARTH_PIECE_COUNT;
		b.Sets.push_back(TileSet{RMGRamps::SET_NUMBER, "Curved Ramps", RMGRamps::FIRST_TILE, cnt, true});
		for (int p = 0; p < cnt; ++p) {
			RMGRamps::PieceInfo const & info = RMGRamps::PIECES[p];
			std::vector<SubShape> subs(static_cast<std::size_t>(info.Across * info.Down));
			for (int ci = 0; ci < info.CellCount; ++ci) {
				RMGRamps::CellEntry const & ce = RMGRamps::CELLS[info.CellFirst + ci];
				subs[static_cast<std::size_t>(ce.Sub)] = SubShape{
					true,
					static_cast<int>(ce.Height),
					ce.Land == RMGRamps::LAND_ROCK ? Ground::ROCK : Ground::ROAD,
					static_cast<int>(ce.Ramp)
				};
			}
			Set_Shape(b, RMGRamps::FIRST_TILE + p, info.Across, info.Down, std::move(subs));
		}
	}
	return b;
}

// ---------------------------------------------------------------------------
// Independent engine-rule verifier (FootClass::Can_Reach + CliffBack + Corners)
// ---------------------------------------------------------------------------

struct CellInfo {
	int Height = 0;
	int Ramp = 0;
	Ground BaseKind = Ground::CLEAR;
	Ground EffKind = Ground::CLEAR;
	std::int32_t Tile = MapLand::TILE_NONE;
	std::uint8_t Sub = 0;
};

CellInfo Eval_Cell(Land const & land, Book const & book, int x, int y)
{
	CellInfo out;
	MapLand::Cell const * c = land.Get(x, y);
	if (!c) return out;
	out.Height = c->Height;
	out.Tile = c->Tile;
	out.Sub = c->SubTile;
	if (c->Tile != MapLand::TILE_NONE) {
		TileShape const & sh = book.Shape(c->Tile);
		if (sh.Exists() && c->SubTile < sh.Subs.size() && sh.Subs[c->SubTile].Present) {
			out.Ramp = sh.Subs[c->SubTile].Ramp;
			out.BaseKind = sh.Subs[c->SubTile].Kind;
		}
	}
	out.EffKind = out.BaseKind;
	bool const sens = (out.EffKind == Ground::CLEAR || out.EffKind == Ground::WATER || out.EffKind == Ground::BEACH || out.EffKind == Ground::ICE);
	if (sens) {
		constexpr int DX6[6] = {0, -1, 2, 1, -1, 1};
		constexpr int DY6[6] = {-1, 0, 2, 1, 1, -1};
		for (int i = 0; i < 6; ++i) {
			if (MapLand::Cell const * n = land.Get(x + DX6[i], y + DY6[i])) {
				if (n->Height >= out.Height + 4) { out.EffKind = Ground::ROCK; return out; }
			}
		}
		if (out.Ramp == 0) {
			HalfCliff::BackNeighbour nb[HalfCliff::BACK_NEIGHBOURS];
			for (int i = 0; i < HalfCliff::BACK_NEIGHBOURS; ++i) {
				MapLand::Cell const * n = land.Get(x + HalfCliff::BACK_DX[i], y + HalfCliff::BACK_DY[i]);
				nb[i].Height = n ? n->Height : 0;
				bool hr = false;
				if (n && n->Height >= out.Height + 2 && n->Tile != MapLand::TILE_NONE) {
					TileShape const & nsh = book.Shape(n->Tile);
					bool is_rock = nsh.Exists() && n->SubTile < nsh.Subs.size() && nsh.Subs[n->SubTile].Kind == Ground::ROCK;
					if (is_rock) {
						int const further = HalfCliff::Further_Of_Tile(n->Tile);
						hr = HalfCliff::Role_Of_Tile(n->Tile) != HalfCliff::Role::NONE
							|| (further >= 0 && (further == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Half_Slope(further)
								|| (further == HalfCliff::FURTHER_CURVED_RAMPS && RMGRamps::Is_Half_Bank_Cell(n->Tile - RMGRamps::FIRST_TILE, n->SubTile))));
					}
				}
				nb[i].HalfRock = hr;
			}
			if (HalfCliff::Back_Row_Closed(out.Height, false, nb)) {
				out.EffKind = Ground::ROCK;
			}
		}
	}
	return out;
}

bool Is_Passable(Ground g)
{
	return g == Ground::CLEAR || g == Ground::ROUGH || g == Ground::ROAD || g == Ground::BEACH || g == Ground::ICE;
}

bool Verify_Applied_Plan(Land const & land, Book const & book, Plan const & plan, Place low_pt, Place high_pt, char const * tag)
{
	if (!plan.Can()) {
		std::fprintf(stderr, "FAIL [%s]: plan failed: %s\n", tag, plan.Why.c_str());
		++Failed;
		return false;
	}
	if (plan.Cells.Empty()) {
		std::fprintf(stderr, "FAIL [%s]: empty cells on valid plan\n", tag);
		++Failed;
		return false;
	}

	// 1. No unsloped step or corner tear on any modified cell vs its 4 neighbors.
	constexpr int DX[4] = {0, 1, 0, -1};
	constexpr int DY[4] = {-1, 0, 1, 0};
	for (MapLand::CellEdit const & ed : plan.Cells.Edits) {
		CellInfo const a = Eval_Cell(land, book, ed.X, ed.Y);
		if (!Is_Passable(a.EffKind)) continue;
		for (int s = 0; s < 4; ++s) {
			int const nx = ed.X + DX[s];
			int const ny = ed.Y + DY[s];
			if (!land.In_Bounds(nx, ny)) continue;
			CellInfo const b = Eval_Cell(land, book, nx, ny);
			if (!Is_Passable(b.EffKind)) continue;
			if (!RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp)) {
				std::fprintf(stderr, "FAIL [%s]: step without slope (%d,%d h%d r%d) -> (%d,%d h%d r%d)\n",
					tag, ed.X, ed.Y, a.Height, a.Ramp, nx, ny, b.Height, b.Ramp);
				++Failed;
				return false;
			}
			int ca[4], cb[4];
			for (int k = 0; k < 4; ++k) {
				ca[k] = a.Height + RampCorners::Levels[a.Ramp][k];
				cb[k] = b.Height + RampCorners::Levels[b.Ramp][k];
			}
			bool cm = (s == 0) ? (ca[0] == cb[3] && ca[1] == cb[2])
				: (s == 1) ? (ca[1] == cb[0] && ca[2] == cb[3])
				: (s == 2) ? (ca[3] == cb[0] && ca[2] == cb[1])
				: (ca[0] == cb[1] && ca[3] == cb[2]);
			bool same_multi = (a.Tile != MapLand::TILE_NONE && a.Tile == b.Tile && book.Shape(a.Tile).Subs.size() > 1);
		if (!same_multi && !cm) {
				std::fprintf(stderr, "FAIL [%s]: corner mismatch (%d,%d h%d r%d) -> (%d,%d h%d r%d) side %d\n",
					tag, ed.X, ed.Y, a.Height, a.Ramp, nx, ny, b.Height, b.Ramp, s);
				++Failed;
				return false;
			}
		}
	}

	// 2. Drive from low_pt to high_pt via FootClass::Can_Reach.
	int const ext = land.Extent();
	std::vector<unsigned char> vis(static_cast<std::size_t>(ext * ext), 0);
	std::queue<Place> q;
	if (!Is_Passable(Eval_Cell(land, book, low_pt.X, low_pt.Y).EffKind)) {
		std::fprintf(stderr, "FAIL [%s]: low_pt (%d,%d) not passable\n", tag, low_pt.X, low_pt.Y);
		++Failed;
		return false;
	}
	vis[static_cast<std::size_t>(low_pt.Y * ext + low_pt.X)] = 1;
	q.push(low_pt);
	bool ok = false;
	while (!q.empty()) {
		Place cur = q.front();
		q.pop();
		if (cur == high_pt) { ok = true; break; }
		CellInfo const a = Eval_Cell(land, book, cur.X, cur.Y);
		for (int s = 0; s < 4; ++s) {
			int const nx = cur.X + DX[s];
			int const ny = cur.Y + DY[s];
			if (!land.In_Bounds(nx, ny)) continue;
			std::size_t const idx = static_cast<std::size_t>(ny * ext + nx);
			if (vis[idx]) continue;
			CellInfo const b = Eval_Cell(land, book, nx, ny);
			if (!Is_Passable(b.EffKind)) continue;
			if (!RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp)) continue;
			vis[idx] = 1;
			q.push(Place{nx, ny});
		}
	}
	if (!ok) {
		std::fprintf(stderr, "FAIL [%s]: not drivable from (%d,%d) to (%d,%d)\n", tag, low_pt.X, low_pt.Y, high_pt.X, high_pt.Y);
		++Failed;
		return false;
	}
	return true;
}

// Builds a map with a straight cliff (or half-cliff) splitting the map along 'side' at coordinate 'rim'.
Land Make_Straight_Cliff_Map(Book const & book, int side, int low, int drop, bool two_cell_pieces, int cliff_set_first)
{
	Land land;
	land.Create(40, 40, book.Theatre, 0, static_cast<std::int8_t>(low));
	int const hi = low + drop;
	int const rim = 40;
	int const piece_1 = RMGSlopes::Single_Of(side);
	int const piece_2 = (side == SOUTH) ? 4 : (side == EAST) ? 14 : (side == NORTH) ? 22 : 34;

	for (int y = 1; y < land.Extent(); ++y) {
		for (int x = 1; x < land.Extent(); ++x) {
			if (!land.In_Bounds(x, y)) continue;
			bool high = false;
			if (side == SOUTH) high = (y <= rim);
			else if (side == EAST) high = (x <= rim);
			else if (side == NORTH) high = (y >= rim);
			else high = (x >= rim);
			MapLand::Cell c;
			c.Present = true;
			c.Tile = 0;
			c.SubTile = 0;
			c.Height = static_cast<std::int8_t>(high ? hi : low);
			land.Set(x, y, c);
		}
	}

	if (cliff_set_first >= 0) {
		int const step = two_cell_pieces ? 2 : 1;
		int const piece = two_cell_pieces ? piece_2 : piece_1;
		TileShape const & sh = book.Shape(cliff_set_first + piece);
		for (int along = 12; along <= 68; along += step) {
			int const ox = (side == NORTH || side == SOUTH) ? along : rim;
			int const oy = (side == NORTH || side == SOUTH) ? rim : along;
			for (int sy = 0; sy < sh.Height; ++sy) {
				for (int sx = 0; sx < sh.Width; ++sx) {
					int const sub = sy * sh.Width + sx;
					SubShape const & ss = sh.Subs[static_cast<std::size_t>(sub)];
					if (!ss.Present) continue;
					if (!land.In_Bounds(ox + sx, oy + sy)) continue;
					MapLand::Cell c;
					c.Present = true;
					c.Tile = cliff_set_first + piece;
					c.SubTile = static_cast<std::uint8_t>(sub);
					c.Height = static_cast<std::int8_t>(low + ss.Height);
					land.Set(ox + sx, oy + sy, c);
				}
			}
		}
	}
	return land;
}

void Test_Choices()
{
	auto const b_basic = Make_Synthetic_Book(false, false, false);
	auto const c_basic = Ramp_Choices(b_basic);
	Check(c_basic.size() == 2, "basic book offers 2 choices (cliff + slope)");

	auto const b_half = Make_Synthetic_Book(true, false, false);
	auto const c_half = Ramp_Choices(b_half);
	Check(c_half.size() == 3, "with half offers 3 choices");

	auto const b_pnw = Make_Synthetic_Book(true, true, false);
	auto const c_pnw = Ramp_Choices(b_pnw);
	Check(c_pnw.size() == 4, "with curved earth offers 4 choices");

	auto const b_tky = Make_Synthetic_Book(true, true, true);
	auto const c_tky = Ramp_Choices(b_tky);
	Check(c_tky.size() == 5, "with curved road offers 5 choices");
	for (Choice const & ch : c_tky) {
		Check(!ch.Name.empty() && ch.CardTile >= 0 && ch.Drives, "choice metadata valid");
	}
}

void Test_Cliff_And_Half_Ramps(Book const & book, char const * label)
{
	int const cliff_first = book.Set("CliffSet")->First;
	int const half_first = book.Set("HalfCliffSet")->First;

	for (int side = 0; side < 4; ++side) {
		Place const click{40, 40};
		Place const low_pt = (side == SOUTH) ? Place{40, 47}
			: (side == EAST) ? Place{47, 40}
			: (side == NORTH) ? Place{40, 33}
			: Place{33, 40};
		Place const high_pt = (side == SOUTH) ? Place{40, 33}
			: (side == EAST) ? Place{33, 40}
			: (side == NORTH) ? Place{40, 47}
			: Place{47, 40};

		// Full cliff ramps on both 1-cell and 2-cell cliff lines, cycling 4 width variants.
		for (bool two_cell : {false, true}) {
			Land const base = Make_Straight_Cliff_Map(book, side, 2, 4, two_cell, cliff_first);
			std::size_t prev_edits = 0;
			int distinct_variants = 0;
			for (int v = 0; v < 4; ++v) {
				Land copy = base;
				Plan const plan = Ramp(copy, book, 0, click, v);
				char tag[128];
				std::snprintf(tag, sizeof(tag), "%s cliff side=%d 2cell=%d v=%d", label, side, two_cell ? 1 : 0, v);
				Check(plan.Can() && copy.Apply(plan.Cells), tag);
				Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
				if (plan.Cells.Size() != prev_edits) { ++distinct_variants; prev_edits = plan.Cells.Size(); }
				// Invert restores map byte-for-byte.
				Check(copy.Apply(plan.Cells.Inverted()) && copy.Same_Ground(base), "cliff undo round-trip");
			}
			Check(distinct_variants >= 3, "cliff ramp variants cycle widths");
			// Negative variant wrapping and clicking on the cliff foot instead of the rim.
			Plan const p_neg = Ramp(base, book, 0, click, -1);
			Plan const p_pos = Ramp(base, book, 0, click, 3);
			Check(p_neg.Can() && p_neg.Cells == p_pos.Cells, "negative variant wraps cleanly");
			Place const foot_click = (side == SOUTH) ? Place{40, 41}
				: (side == EAST) ? Place{41, 40}
				: (side == NORTH) ? Place{40, 39}
				: Place{39, 40};
			Plan const p_foot = Ramp(base, book, 0, foot_click, 0);
			Check(p_foot.Can() && p_foot.Cells == Ramp(base, book, 0, click, 0).Cells, "clicking cliff foot matches rim click");
		}

		// Half-cliff ramps on both 1-cell and 2-cell half-cliff lines.
		for (bool two_cell : {false, true}) {
			Land const base = Make_Straight_Cliff_Map(book, side, 2, 2, two_cell, half_first);
			for (int v = 0; v < 4; ++v) {
				Land copy = base;
				Plan const plan = Ramp(copy, book, 1, click, v);
				char tag[128];
				std::snprintf(tag, sizeof(tag), "%s half side=%d 2cell=%d v=%d", label, side, two_cell ? 1 : 0, v);
				Check(plan.Can() && copy.Apply(plan.Cells), tag);
				Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
				Check(copy.Apply(plan.Cells.Inverted()) && copy.Same_Ground(base), "half undo round-trip");
			}
		}
	}
}

void Test_Curved_Ramps(Book const & book, bool test_road, char const * label)
{
	int const cliff_first = book.Set("CliffSet")->First;
	int const half_first = book.Set("HalfCliffSet")->First;

	for (int side = 0; side < 4; ++side) {
		Place const click{40, 40};
		Place const low_pt = (side == SOUTH) ? Place{40, 52}
			: (side == EAST) ? Place{52, 40}
			: (side == NORTH) ? Place{40, 28}
			: Place{28, 40};
		Place const high_pt = (side == SOUTH) ? Place{40, 28}
			: (side == EAST) ? Place{28, 40}
			: (side == NORTH) ? Place{40, 52}
			: Place{52, 40};

		// Full earth curved ramps: 4 shapes x 2 mirrored = 8 variants.
		Land const full_base = Make_Straight_Cliff_Map(book, side, 2, 4, true, cliff_first);
		for (int v = 0; v < 8; ++v) {
			Land copy = full_base;
			Plan const plan = Ramp(copy, book, 2, click, v);
			char tag[128];
			std::snprintf(tag, sizeof(tag), "%s curved-full side=%d v=%d", label, side, v);
			Check(plan.Can() && copy.Apply(plan.Cells), tag);
			Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
		}

		// Half earth curved ramps: 2 shapes x 2 mirrored = 4 variants.
		Land const half_base = Make_Straight_Cliff_Map(book, side, 2, 2, true, half_first);
		for (int v = 0; v < 4; ++v) {
			Land copy = half_base;
			Plan const plan = Ramp(copy, book, 2, click, v);
			char tag[128];
			std::snprintf(tag, sizeof(tag), "%s curved-half side=%d v=%d", label, side, v);
			Check(plan.Can() && copy.Apply(plan.Cells), tag);
			Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
		}

		if (test_road) {
			for (int v = 0; v < 4; ++v) {
				Land copy = full_base;
				Plan const plan = Ramp(copy, book, 3, click, v);
				char tag[128];
				std::snprintf(tag, sizeof(tag), "%s curved-road-full side=%d v=%d", label, side, v);
				Check(plan.Can() && copy.Apply(plan.Cells), tag);
				Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
			}
			for (int v = 0; v < 4; ++v) {
				Land copy = half_base;
				Plan const plan = Ramp(copy, book, 3, click, v);
				char tag[128];
				std::snprintf(tag, sizeof(tag), "%s curved-road-half side=%d v=%d", label, side, v);
				Check(plan.Can() && copy.Apply(plan.Cells), tag);
				Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
			}
		}
	}
}

void Test_Single_Slopes(Book const & book)
{
	// 1. Straight 1-level step across map in all 4 directions, outward & inward variants.
	for (int side = 0; side < 4; ++side) {
		Land const base = Make_Straight_Cliff_Map(book, side, 1, 1, false, -1);
		Place const low_pt = (side == SOUTH) ? Place{40, 44} : (side == EAST) ? Place{44, 40} : (side == NORTH) ? Place{40, 36} : Place{36, 40};
		Place const high_pt = (side == SOUTH) ? Place{40, 36} : (side == EAST) ? Place{36, 40} : (side == NORTH) ? Place{40, 44} : Place{44, 40};
		for (int v = 0; v < 2; ++v) {
			Land copy = base;
			Plan const plan = Ramp(copy, book, 4, Place{40, 40}, v);
			char tag[64];
			std::snprintf(tag, sizeof(tag), "1-level straight side=%d v=%d", side, v);
			Check(plan.Can() && copy.Apply(plan.Cells), tag);
			Verify_Applied_Plan(copy, book, plan, low_pt, high_pt, tag);
		}
	}

	// 2. Bounded 1-level square plateau (H=2 on H=1): full rim solved cleanly (outward & inward).
	{
		Land base;
		base.Create(30, 30, book.Theatre, 0, 1);
		for (int y = 26; y <= 34; ++y) {
			for (int x = 26; x <= 34; ++x) {
				MapLand::Cell c = *base.Get(x, y);
				c.Height = 2;
				base.Set(x, y, c);
			}
		}
		for (int v = 0; v < 2; ++v) {
			Land copy = base;
			Plan const plan = Ramp(copy, book, 4, Place{30, 34}, v);
			Check(plan.Can() && copy.Apply(plan.Cells), "1-level plateau rim");
			Verify_Applied_Plan(copy, book, plan, Place{30, 38}, Place{30, 30}, "1-level plateau rim");
			// Verify ZERO unsloped 1-level steps remain anywhere on the entire map!
			for (int y = 1; y < copy.Extent(); ++y) {
				for (int x = 1; x < copy.Extent(); ++x) {
					if (!copy.In_Bounds(x, y)) continue;
					CellInfo const a = Eval_Cell(copy, book, x, y);
					if (copy.In_Bounds(x + 1, y)) {
						CellInfo const b = Eval_Cell(copy, book, x + 1, y);
						Check(RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp), "plateau has no remaining step E");
					}
					if (copy.In_Bounds(x, y + 1)) {
						CellInfo const b = Eval_Cell(copy, book, x, y + 1);
						Check(RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp), "plateau has no remaining step S");
					}
				}
			}
		}
	}

	// 3. L-shaped 1-level terrace (exercises inside corners RAMP_MID_* and outside corners RAMP_CORNER_*).
	{
		Land base;
		base.Create(30, 30, book.Theatre, 0, 0);
		for (int y = 24; y <= 34; ++y) {
			for (int x = 24; x <= 34; ++x) {
				if (x > 29 && y > 29) continue; // cutout creates an inside corner!
				MapLand::Cell c = *base.Get(x, y);
				c.Height = 1;
				base.Set(x, y, c);
			}
		}
		Land copy = base;
		Plan const plan = Ramp(copy, book, 4, Place{27, 34}, 0);
		Check(plan.Can() && copy.Apply(plan.Cells), "L-shaped terrace rim");
		Verify_Applied_Plan(copy, book, plan, Place{33, 33}, Place{27, 27}, "L-shaped terrace rim");
	}

	// 4. Raw uncliffed 2-level step.
	{
		Land base = Make_Straight_Cliff_Map(book, SOUTH, 0, 2, false, -1);
		Land copy = base;
		Plan const plan = Ramp(copy, book, 4, Place{40, 40}, 0);
		Check(plan.Can() && copy.Apply(plan.Cells), "raw 2-level slope");
		Verify_Applied_Plan(copy, book, plan, Place{40, 45}, Place{40, 36}, "raw 2-level slope");
	}
}

void Test_Failure_Reasons(Book const & book)
{
	Land flat;
	flat.Create(30, 30, book.Theatre, 0, 0);

	// Out of bounds.
	Plan p = Ramp(flat, book, 0, Place{0, 0}, 0);
	Check(!p.Can() && p.Cells.Empty() && !p.Shown.empty(), "out of bounds fails cleanly");

	// Flat ground (no edge).
	p = Ramp(flat, book, 0, Place{30, 30}, 0);
	Check(!p.Can() && p.Cells.Empty() && p.Why == "Click a cliff edge.", "flat ground asks for cliff edge");
	p = Ramp(flat, book, 4, Place{30, 30}, 0);
	Check(!p.Can() && p.Cells.Empty() && p.Why == "Click an edge between two levels.", "flat ground asks for level edge");

	// Water in the way.
	Land cliff = Make_Straight_Cliff_Map(book, SOUTH, 0, 4, false, book.Set("CliffSet")->First);
	{
		Land w = cliff;
		MapLand::Cell wc = *w.Get(40, 42);
		wc.Tile = 333; // Water
		w.Set(40, 42, wc);
		p = Ramp(w, book, 0, Place{40, 40}, 0);
		Check(!p.Can() && p.Cells.Empty() && p.Why == "Water is in the way.", "water blocks cliff ramp");
	}

	// Bridge overlay in the way.
	{
		Land br = cliff;
		MapLand::Cell bc = *br.Get(40, 41);
		bc.Overlay = OVERLAY_BRIDGE1;
		br.Set(40, 41, bc);
		p = Ramp(br, book, 0, Place{40, 40}, 0);
		Check(!p.Can() && p.Cells.Empty() && p.Why == "A bridge is in the way.", "bridge blocks cliff ramp");
	}

	// Wall overlay in the way.
	{
		Land wl = cliff;
		MapLand::Cell wc = *wl.Get(40, 39);
		wc.Overlay = OVERLAY_BRICK_WALL;
		wl.Set(40, 39, wc);
		p = Ramp(wl, book, 0, Place{40, 40}, 0);
		Check(!p.Can() && p.Cells.Empty() && p.Why == "A wall is in the way.", "wall blocks cliff ramp");
	}

	// Tunnel tube in the way.
	{
		Land tu = cliff;
		MapLand::Tube tube;
		tube.Enter = Place{40, 41};
		tube.Exit = Place{40, 45};
		tube.Steps = {4, 4, 4, 4};
		tu.Tubes().push_back(tube);
		p = Ramp(tu, book, 0, Place{40, 40}, 0);
		Check(!p.Can() && p.Cells.Empty() && p.Why == "A tunnel is in the way.", "tunnel blocks cliff ramp");
	}

	// Single-cell slope refused on rock cliff.
	p = Ramp(cliff, book, 4, Place{40, 40}, 0);
	Check(!p.Can() && p.Cells.Empty() && p.Why == "Use a cliff ramp on a cliff edge.", "slope asks for cliff ramp on rock");

	// Nearby cliff blocking the low entry (+2,+2 CliffBackImpassability).
	{
		Land blocked = Make_Straight_Cliff_Map(book, SOUTH, 0, 4, false, book.Set("CliffSet")->First);
		// Put a wall of height-4 rock right across y = 44 (low entry is y = 43, closed by (+1,+1) / (+2,+2)!).
		for (int x = 30; x <= 50; ++x) {
			for (int y = 44; y <= 46; ++y) {
				MapLand::Cell c = *blocked.Get(x, y);
				c.Tile = book.Set("CliffSet")->First + 25;
				c.Height = 4;
				blocked.Set(x, y, c);
			}
		}
		p = Ramp(blocked, book, 0, Place{40, 40}, 0);
		Check(!p.Can() && p.Cells.Empty(), "blocked low approach refused");
	}
}

void Test_Performance_200x200(Book const & book)
{
	Land land;
	land.Create(200, 200, book.Theatre, 0, 0);
	int const cliff_first = book.Set("CliffSet")->First;
	int const half_first = book.Set("HalfCliffSet")->First;

	// Build a 4-level cliff across y = 180 and a 2-level half cliff across y = 210 and a 1-level step at y = 230.
	for (int y = 1; y < land.Extent(); ++y) {
		for (int x = 1; x < land.Extent(); ++x) {
			if (!land.In_Bounds(x, y)) continue;
			MapLand::Cell c = *land.Get(x, y);
			if (y <= 180) c.Height = 6;
			else if (y <= 210) c.Height = 2;
			else if (y <= 230) c.Height = 0;
			else c.Height = 1;
			land.Set(x, y, c);
		}
	}
	for (int x = 150; x <= 250; ++x) {
		if (!land.In_Bounds(x, 180) || !land.In_Bounds(x, 181)) continue;
		MapLand::Cell r = *land.Get(x, 180); r.Tile = cliff_first + 7; r.SubTile = 0; r.Height = 6; land.Set(x, 180, r);
		MapLand::Cell f = *land.Get(x, 181); f.Tile = cliff_first + 7; f.SubTile = 1; f.Height = 2; land.Set(x, 181, f);
	}
	for (int x = 150; x <= 250; ++x) {
		if (!land.In_Bounds(x, 210) || !land.In_Bounds(x, 211)) continue;
		MapLand::Cell r = *land.Get(x, 210); r.Tile = half_first + 7; r.SubTile = 0; r.Height = 2; land.Set(x, 210, r);
		MapLand::Cell f = *land.Get(x, 211); f.Tile = half_first + 7; f.SubTile = 1; f.Height = 0; land.Set(x, 211, f);
	}

	struct BenchCase { int Choice; Place At; char const * Name; };
	BenchCase const cases[] = {
		{0, {200, 180}, "Cliff"},
		{1, {200, 210}, "Half"},
		{2, {200, 180}, "Curved"},
		{4, {200, 231}, "Slope"},
	};
	for (BenchCase const & bc : cases) {
		int const iters = 50;
		auto const t0 = std::chrono::steady_clock::now();
		int ok_count = 0;
		for (int i = 0; i < iters; ++i) {
			Plan const p = Ramp(land, book, bc.Choice, bc.At, i);
			if (p.Can()) ++ok_count;
		}
		auto const t1 = std::chrono::steady_clock::now();
		double const avg_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / iters;
		std::printf("200x200 %-6s: avg=%.3f ms (%d/%d ok)\n", bc.Name, avg_ms, ok_count, iters);
		Check(ok_count == iters, "200x200 plan succeeds");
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
		Check(avg_ms < (in_ci ? 8.0 : 2.0), "200x200 plan under budget");
#endif
	}
}

void Test_Real_Theatres_And_Corpus()
{
	fs::path const land_dir("F:/SUN-DEV/work/mapeditor/land");
	if (!fs::exists(land_dir / "shapes_TEMPERATE.json")) {
		std::printf("real theatre JSONs not present; skipping real-file checks\n");
		return;
	}

	Book tem, sno, pnw, tky, bad;
	Check(Load_Book_From_Json(land_dir, "TEMPERATE", tem), "load TEMPERATE JSON");
	Check(Load_Book_From_Json(land_dir, "SNOW", sno), "load SNOW JSON");
	Check(Load_Book_From_Json(land_dir, "PACIFICNW", pnw), "load PACIFICNW JSON");
	Check(Load_Book_From_Json(land_dir, "TOKYO", tky), "load TOKYO JSON");
	Check(Load_Book_From_Json(land_dir, "BADLANDS", bad), "load BADLANDS JSON");

	Check(Ramp_Choices(tem).size() == 3, "TEMPERATE has 3 ramp choices");
	Check(Ramp_Choices(sno).size() == 3, "SNOW has 3 ramp choices");
	Check(Ramp_Choices(pnw).size() == 4, "PACIFICNW has 4 ramp choices");
	Check(Ramp_Choices(tky).size() == 5, "TOKYO has 5 ramp choices");
	Check(Ramp_Choices(bad).size() == 3, "BADLANDS has 3 ramp choices");

	Test_Cliff_And_Half_Ramps(tem, "TEM");
	Test_Cliff_And_Half_Ramps(sno, "SNO");
	Test_Cliff_And_Half_Ramps(pnw, "PNW");
	Test_Cliff_And_Half_Ramps(tky, "TKY");
	Test_Cliff_And_Half_Ramps(bad, "BAD");
	Test_Curved_Ramps(pnw, false, "PNW");
	Test_Curved_Ramps(tky, true, "TKY");

	// Slope-flank match check on PNW Rock Slopes (set 112 -> SFLANK set 130).
	{
		Land slope_cliff = Make_Straight_Cliff_Map(pnw, SOUTH, 0, 4, false, HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SLOPES].FirstTile);
		Plan const p = Ramp(slope_cliff, pnw, 0, Place{40, 40}, 0);
		Check(p.Can(), "PNW slope cliff ramp succeeds");
		bool used_flank = false;
		int const flank_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SLOPE_FLANKS].FirstTile;
		for (MapLand::CellEdit const & ed : p.Cells.Edits) {
			if (ed.After.Tile >= flank_first && ed.After.Tile < flank_first + 80) used_flank = true;
		}
		Check(used_flank, "PNW rock slope cliff uses matching SFLANK piece");
		Check(slope_cliff.Apply(p.Cells), "apply PNW slope cliff ramp");
		Verify_Applied_Plan(slope_cliff, pnw, p, Place{40, 47}, Place{40, 33}, "PNW SFLANK");
	}

	// Corpus test: carve ramps into real straight cliffs across stock TEMPERATE and SNOW maps,
	// AND remove a real stock ramp back to a cliff and re-carve it!
	std::string corpus_str = "F:/SUN-DEV/work/mapeditor/corpus";
	{
		char * env_buf = nullptr;
		std::size_t env_len = 0;
		if (_dupenv_s(&env_buf, &env_len, "MAP_CORPUS") == 0 && env_buf != nullptr) {
			if (env_buf[0] != '\0') corpus_str = env_buf;
			std::free(env_buf);
		}
	}
	fs::path const corpus(corpus_str);
	if (!fs::exists(corpus)) return;

	int maps_tested = 0;
	int stock_carved = 0;
	int stock_rebuilt = 0;

	for (auto const & entry : fs::recursive_directory_iterator(corpus)) {
		if (!entry.is_regular_file()) continue;
		std::string ext = entry.path().extension().string();
		for (char & c : ext) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
		if (ext != ".map" && ext != ".mpr") continue;

		MapText::Document doc(Read_Text_File(entry.path()));
		Land land;
		std::string err;
		if (!land.Read(doc, err)) continue;
		Book const * bk = (land.Theater() == "TEMPERATE") ? &tem : (land.Theater() == "SNOW") ? &sno : nullptr;
		if (!bk) continue;
		++maps_tested;

		int const cliff_first = bk->Set("CliffSet")->First;
		int const slope_first = bk->Set("SlopeSetPieces")->First;

		// 1. Find an untouched straight cliff cell on this real stock map and carve a ramp into it.
		bool carved_here = false;
		for (int y = 8; y < land.Extent() - 8 && !carved_here; ++y) {
			for (int x = 8; x < land.Extent() - 8 && !carved_here; ++x) {
				MapLand::Cell const * c = land.Get(x, y);
				if (!c || !c->Present) continue;
				if (c->Tile < cliff_first || c->Tile >= cliff_first + 40) continue;
				int const piece = c->Tile - cliff_first;
				int const side = RMGSlopes::Edge_Of(piece);
				if (side == RMGSlopes::NO_SIDE) continue;
				Plan const plan = Ramp(land, *bk, 0, Place{x, y}, 0);
				if (!plan.Can()) continue;
				Land after = land;
				Check(after.Apply(plan.Cells), "apply stock cliff ramp");
				// Verify zero broken steps on all edited cells!
				constexpr int DX[4] = {0, 1, 0, -1};
				constexpr int DY[4] = {-1, 0, 1, 0};
				bool clean = true;
				for (MapLand::CellEdit const & ed : plan.Cells.Edits) {
					CellInfo const a = Eval_Cell(after, *bk, ed.X, ed.Y);
					if (!Is_Passable(a.EffKind)) continue;
					for (int s = 0; s < 4; ++s) {
						if (!after.In_Bounds(ed.X + DX[s], ed.Y + DY[s])) continue;
						CellInfo const b = Eval_Cell(after, *bk, ed.X + DX[s], ed.Y + DY[s]);
						if (!Is_Passable(b.EffKind)) continue;
						if (!RMGRamps::Can_Reach(a.Height, a.Ramp, b.Height, b.Ramp)) clean = false;
					}
				}
				Check(clean, "stock map carved ramp has zero broken steps");
				carved_here = true;
				++stock_carved;
			}
		}

		// 2. Find real stock straight SlopeSetPieces ramps (S, E, N, W), restore to a cliff, and re-carve!
		if (stock_rebuilt < 12) {
			for (int y = 6; y < land.Extent() - 8 && stock_rebuilt < 12; ++y) {
				for (int x = 6; x < land.Extent() - 10 && stock_rebuilt < 12; ++x) {
					MapLand::Cell const * p0 = land.Get(x, y);
					if (!p0 || p0->Tile != slope_first || p0->SubTile != 3) continue; // S ramp: +0 subtile (0,1) = high rim
					int const oy = y - 1;
					int const hi = p0->Height;
					int const low = hi - 4;
					if (low < 0) continue;
					int mid_lanes = -1;
					for (int m = 0; m <= 3; ++m) {
						MapLand::Cell const * p1 = land.Get(x + 3 + m + 2, y);
						if (p1 && p1->Tile == slope_first + 1 && p1->SubTile == 5 && p1->Height == hi) {
							mid_lanes = m;
							break;
						}
					}
					if (mid_lanes < 0) continue;
					int const w = 6 + mid_lanes;
					// Only restore the cells actually occupied by the ramp (+0, mid lanes, +1); leave the 4 empty corners untouched.
					Land cleared = land;
					auto is_empty_corner = [&](int dx, int dy) {
						return (dx == 0 || dx == w - 1) && (dy == 0 || dy == 3);
					};
					for (int dy = 0; dy < 4; ++dy) {
						for (int dx = 0; dx < w; ++dx) {
							if (is_empty_corner(dx, dy)) continue;
							MapLand::Cell c = *cleared.Get(x + dx, oy + dy);
							if (dy == 0) { c.Tile = 0; c.SubTile = 0; c.Height = static_cast<std::int8_t>(hi); }
							else if (dy == 1) { c.Tile = cliff_first + 7; c.SubTile = 0; c.Height = static_cast<std::int8_t>(hi); }
							else if (dy == 2) { c.Tile = cliff_first + 7; c.SubTile = 1; c.Height = static_cast<std::int8_t>(low); }
							else { c.Tile = 0; c.SubTile = 0; c.Height = static_cast<std::int8_t>(low); }
							cleared.Set(x + dx, oy + dy, c);
						}
					}
					Place const center{x + w / 2, y};
					bool any_can = false;
					bool exact_match = false;
					for (int v = 0; v < 4; ++v) {
						Plan const rebuilt = Ramp(cleared, *bk, 0, center, v);
						if (!rebuilt.Can()) break;
						any_can = true;
						Land trial = cleared;
						Check(trial.Apply(rebuilt.Cells), "apply rebuilt stock ramp");
						int matched = 0;
						int checked = 0;
						for (int dy = 0; dy < 4; ++dy) {
							for (int dx = 0; dx < w; ++dx) {
								if (is_empty_corner(dx, dy)) continue;
								CellInfo const orig = Eval_Cell(land, *bk, x + dx, oy + dy);
								CellInfo const neu = Eval_Cell(trial, *bk, x + dx, oy + dy);
								++checked;
								if (orig.Height == neu.Height && orig.Ramp == neu.Ramp && (orig.BaseKind == Ground::ROCK) == (neu.BaseKind == Ground::ROCK)) {
									++matched;
								}
							}
						}
						if (matched == checked) {
							exact_match = true;
							break;
						}
					}
					if (!any_can) continue;
					Check(exact_match, "rebuilt stock ramp matches original stock heights/ramps/rock cell-for-cell");
					++stock_rebuilt;
					break;
				}
			}
		}
	}
	std::printf("corpus: maps=%d, carved_on_stock_cliffs=%d, rebuilt_stock_ramps=%d\n", maps_tested, stock_carved, stock_rebuilt);
	Check(maps_tested >= 50 && stock_carved >= 30 && stock_rebuilt >= 3, "corpus ramps verified");
}

} // namespace

int main()
{
	Test_Choices();
	Book const full = Make_Synthetic_Book(true, true, true);
	Test_Cliff_And_Half_Ramps(full, "SYNTH");
	Test_Curved_Ramps(full, true, "SYNTH");
	Test_Single_Slopes(full);
	Test_Failure_Reasons(full);
	Test_Performance_200x200(full);
	Test_Real_Theatres_And_Corpus();

	if (Failed > 0) {
		std::fprintf(stderr, "%d checks failed\n", Failed);
		return 1;
	}
	std::printf("planramptest: all checks passed\n");
	return 0;
}
