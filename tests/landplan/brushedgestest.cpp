// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbook.h"
#include "landbrush.h"
#include "mapland.h"
#include "maptext.h"

#include "halfcliff.h"
#include "latgen.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rmgcoast.h"
#include "rmgslopes.h"
#include "rmgways.h"
#include "tiledigest.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
using namespace LandBrush;
using LandPlan::SubShape;
using LandPlan::TileSet;
using LandPlan::TileShape;

namespace {

int Failed = 0;
int Checks = 0;

void Check(bool ok, char const * msg)
{
	++Checks;
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++Failed;
	}
}

void Check_Fmt(bool ok, std::string const & msg)
{
	Check(ok, msg.c_str());
}

// ---------------------------------------------------------------------------
// Minimal JSON loader for shapes_<THEATRE>.json and keys_<THEATRE>.json
// ---------------------------------------------------------------------------

struct JsonCursor {
	std::string_view S;
	std::size_t P = 0;

	void Skip_Ws() { while (P < S.size() && static_cast<unsigned char>(S[P]) <= 32) ++P; }
	bool Consume(char ch) { Skip_Ws(); if (P < S.size() && S[P] == ch) { ++P; return true; } return false; }
	bool Read_String(std::string & out)
	{
		Skip_Ws();
		if (P >= S.size() || S[P] != '"') return false;
		++P;
		out.clear();
		while (P < S.size() && S[P] != '"') {
			if (S[P] == '\\' && P + 1 < S.size()) { ++P; out.push_back(S[P++]); }
			else out.push_back(S[P++]);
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
		while (P < S.size() && S[P] >= '0' && S[P] <= '9') v = v * 10 + (S[P++] - '0');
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

std::string Read_Text(fs::path const & p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f.is_open()) return {};
	return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool Load_Json_Book(fs::path const & dir, std::string const & theatre, LandPlan::Book & out)
{
	std::string const shapes_txt = Read_Text(dir / ("shapes_" + theatre + ".json"));
	std::string const keys_txt = Read_Text(dir / ("keys_" + theatre + ".json"));
	if (shapes_txt.empty() || keys_txt.empty()) return false;

	out = LandPlan::Book{};
	out.Theatre = theatre;
	{
		JsonCursor c{keys_txt, 0};
		if (!c.Consume('{')) return false;
		while (!c.Consume('}')) {
			std::string k; int v = 0;
			if (!c.Read_String(k) || !c.Consume(':') || !c.Read_Int(v)) return false;
			out.Keys[k] = v;
			c.Consume(',');
		}
	}
	{
		JsonCursor c{shapes_txt, 0};
		if (!c.Consume('{')) return false;
		while (!c.Consume('}')) {
			std::string tk;
			if (!c.Read_String(tk) || !c.Consume(':')) return false;
			if (tk == "theatre") {
				std::string t; c.Read_String(t); out.Theatre = t;
			} else if (tk == "sets") {
				if (!c.Consume('[')) return false;
				while (!c.Consume(']')) {
					if (!c.Consume('{')) return false;
					TileSet ts;
					while (!c.Consume('}')) {
						std::string k; c.Read_String(k); c.Consume(':');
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
			} else if (tk == "tiles") {
				if (!c.Consume('[')) return false;
				while (!c.Consume(']')) {
					if (!c.Consume('{')) return false;
					int tid = -1;
					TileShape sh;
					while (!c.Consume('}')) {
						std::string k; c.Read_String(k); c.Consume(':');
						if (k == "tile") c.Read_Int(tid);
						else if (k == "width") c.Read_Int(sh.Width);
						else if (k == "height") c.Read_Int(sh.Height);
						else if (k == "subs") {
							c.Consume('[');
							while (!c.Consume(']')) {
								c.Consume('{');
								SubShape sub;
								while (!c.Consume('}')) {
									std::string sk; c.Read_String(sk); c.Consume(':');
									if (sk == "present") c.Read_Bool(sub.Present);
									else if (sk == "height") c.Read_Int(sub.Height);
									else if (sk == "kind") { std::string gn; c.Read_String(gn); sub.Kind = Ground_From_Name(gn); }
									else if (sk == "ramp") c.Read_Int(sub.Ramp);
									c.Consume(',');
								}
								sh.Subs.push_back(sub);
								c.Consume(',');
							}
						}
						c.Consume(',');
					}
					if (tid >= 0) {
						if (static_cast<std::size_t>(tid) >= out.Shapes.size()) out.Shapes.resize(static_cast<std::size_t>(tid) + 1);
						out.Shapes[static_cast<std::size_t>(tid)] = std::move(sh);
					}
					c.Consume(',');
				}
			}
			c.Consume(',');
		}
	}
	return true;
}

fs::path Find_Land_Dir()
{
	std::vector<fs::path> const cands = {
		"F:/SUN-DEV/work/mapeditor/land",
		"../../land",
		"../land",
	};
	for (fs::path const & p : cands) {
		std::error_code ec;
		if (fs::exists(p / "shapes_TEMPERATE.json", ec)) return p;
	}
	return {};
}

fs::path Find_Corpus_Dir()
{
#ifdef _MSC_VER
	char * env_buf = nullptr;
	std::size_t env_len = 0;
	if (_dupenv_s(&env_buf, &env_len, "MAP_CORPUS") == 0 && env_buf != nullptr) {
		fs::path p(env_buf);
		std::free(env_buf);
		std::error_code ec;
		if (fs::exists(p, ec)) return p;
	}
#else
	if (char const * env = std::getenv("MAP_CORPUS")) {
		std::error_code ec;
		if (fs::exists(env, ec)) return fs::path(env);
	}
#endif
	std::vector<fs::path> const cands = {
		"F:/SUN-DEV/work/mapeditor/corpus",
		"../../corpus",
	};
	for (fs::path const & p : cands) {
		std::error_code ec;
		if (fs::exists(p, ec)) return p;
	}
	return {};
}

// ---------------------------------------------------------------------------
// Synthetic TMP builder for ArtProbe verification
// ---------------------------------------------------------------------------

void Put_U32(std::vector<unsigned char> & buf, std::size_t at, std::uint32_t v)
{
	buf[at + 0] = static_cast<unsigned char>(v & 0xFFu);
	buf[at + 1] = static_cast<unsigned char>((v >> 8) & 0xFFu);
	buf[at + 2] = static_cast<unsigned char>((v >> 16) & 0xFFu);
	buf[at + 3] = static_cast<unsigned char>((v >> 24) & 0xFFu);
}

// Builds a valid TMP file where pixels on specified sides (bitmask of Side::NORTH..WEST) get palette index water_idx
// and other pixels get land_idx (or all water when full_water_mask has the subtile bit set).
std::vector<unsigned char> Build_Synth_Tmp(TileShape const & shape, std::uint8_t water_sides,
	std::uint32_t full_water_mask, std::uint8_t water_idx, std::uint8_t land_idx)
{
	int const count = shape.Width * shape.Height;
	std::size_t const header_end = TileDigest::OFFSETS + static_cast<std::size_t>(count) * 4;
	std::size_t const rec_size = LatGen::RECORD_HEADER + LatGen::DIAMOND_BYTES;
	int present = 0;
	for (int i = 0; i < count; ++i) {
		if (shape.Subs[static_cast<std::size_t>(i)].Present) ++present;
	}
	std::vector<unsigned char> buf(header_end + static_cast<std::size_t>(present) * rec_size, 0);
	Put_U32(buf, 0, static_cast<std::uint32_t>(shape.Width));
	Put_U32(buf, 4, static_cast<std::uint32_t>(shape.Height));
	Put_U32(buf, 8, 48);
	Put_U32(buf, 12, 24);

	std::size_t cursor = header_end;
	for (int sy = 0; sy < shape.Height; ++sy) {
		for (int sx = 0; sx < shape.Width; ++sx) {
			int const sub = sy * shape.Width + sx;
			if (!shape.Subs[static_cast<std::size_t>(sub)].Present) continue;
			Put_U32(buf, TileDigest::OFFSETS + static_cast<std::size_t>(sub) * 4, static_cast<std::uint32_t>(cursor));
			buf[cursor + TileDigest::RECORD_HEIGHT] = static_cast<unsigned char>(shape.Subs[static_cast<std::size_t>(sub)].Height);
			buf[cursor + TileDigest::RECORD_LAND] = 13;
			buf[cursor + TileDigest::RECORD_RAMP] = 0;

			unsigned char * px = buf.data() + cursor + LatGen::RECORD_HEADER;
			bool const all_w = sub < 32 && ((full_water_mask >> sub) & 1u) != 0;
			for (int dy = 0; dy < LatGen::TILE_H; ++dy) {
				int const hs = LatGen::Half_Span(dy);
				if (hs <= 0) continue;
				int const min_x = LatGen::TILE_W / 2 - hs;
				int const max_x = LatGen::TILE_W / 2 + hs;
				for (int dx = min_x; dx < max_x; ++dx) {
					bool w = all_w;
					if (!w) {
						float const u_plus_v = (static_cast<float>(dy) + 0.5f) / 12.0f;
						float const u_minus_v = (static_cast<float>(dx) + 0.5f - 24.0f) / 24.0f;
						float const u = 0.5f * (u_plus_v + u_minus_v);
						float const v = 0.5f * (u_plus_v - u_minus_v);
						if ((water_sides & (1u << static_cast<int>(Side::NORTH))) && v < 0.35f) w = true;
						if ((water_sides & (1u << static_cast<int>(Side::EAST)))  && u > 0.65f) w = true;
						if ((water_sides & (1u << static_cast<int>(Side::SOUTH))) && v > 0.65f) w = true;
						if ((water_sides & (1u << static_cast<int>(Side::WEST)))  && u < 0.35f) w = true;
					}
					*px++ = w ? water_idx : land_idx;
				}
			}
			cursor += rec_size;
		}
	}
	return buf;
}

// ---------------------------------------------------------------------------
// Soundness checkers (engine rules, never our own relaxed guess)
// ---------------------------------------------------------------------------

int Count_Unwalled_Jumps(Land const & land, LandPlan::Book const & base, Book const & book,
	int x0, int y0, int x1, int y1)
{
	int jumps = 0;
	static constexpr int DX[4] = {0, 1, 0, -1};
	static constexpr int DY[4] = {-1, 0, 1, 0};
	for (int y = std::max(1, y0); y <= std::min(land.Extent() - 1, y1); ++y) {
		for (int x = std::max(1, x0); x <= std::min(land.Extent() - 1, x1); ++x) {
			if (!land.In_Bounds(x, y)) continue;
			MapLand::Cell const * const a = land.Get(x, y);
			if (a == nullptr || !a->Present) continue;
			if (book.Cliff_Of(a->Tile) != nullptr) continue;
			TileShape const & sha = base.Shape(a->Tile);
			SubShape sa{true, 0, Ground::CLEAR, 0};
			if (sha.Exists() && a->SubTile < sha.Subs.size() && sha.Subs[a->SubTile].Present) sa = sha.Subs[a->SubTile];
			if (sa.Kind == Ground::ROCK || sa.Ramp != 0) continue;

			for (int d = 0; d < 2; ++d) { // Check N and E to avoid double counting.
				int const nx = x + DX[d];
				int const ny = y + DY[d];
				if (!land.In_Bounds(nx, ny)) continue;
				MapLand::Cell const * const b = land.Get(nx, ny);
				if (b == nullptr || !b->Present) continue;
				if (book.Cliff_Of(b->Tile) != nullptr) continue;
				TileShape const & shb = base.Shape(b->Tile);
				SubShape sb{true, 0, Ground::CLEAR, 0};
				if (shb.Exists() && b->SubTile < shb.Subs.size() && shb.Subs[b->SubTile].Present) sb = shb.Subs[b->SubTile];
				if (sb.Kind == Ground::ROCK || sb.Ramp != 0) continue;
				if (std::abs(static_cast<int>(a->Height) - static_cast<int>(b->Height)) >= 2) {
					++jumps;
				}
			}
		}
	}
	return jumps;
}

int Count_Torn_Placed_Tiles(Land const & land, LandPlan::Book const & base, std::vector<MapLand::CellEdit> const & edits)
{
	int torn = 0;
	std::set<std::pair<int, int>> checked_origins;
	for (MapLand::CellEdit const & ed : edits) {
		MapLand::Cell const * const c = land.Get(ed.X, ed.Y);
		if (c == nullptr || !c->Present || c->Tile == MapLand::TILE_NONE || c->Tile < 0) continue;
		TileShape const & sh = base.Shape(c->Tile);
		if (!sh.Exists() || (sh.Width == 1 && sh.Height == 1)) continue;
		int const ox = ed.X - (c->SubTile % sh.Width);
		int const oy = ed.Y - (c->SubTile / sh.Width);
		if (!checked_origins.insert({ox, oy}).second) continue;
		for (int py = 0; py < sh.Height; ++py) {
			for (int px = 0; px < sh.Width; ++px) {
				int const sub = py * sh.Width + px;
				if (!sh.Subs[static_cast<std::size_t>(sub)].Present) continue;
				MapLand::Cell const * const sc = land.Get(ox + px, oy + py);
				if (sc == nullptr || !sc->Present || sc->Tile != c->Tile || sc->SubTile != sub) {
					++torn;
					break;
				}
			}
		}
	}
	return torn;
}

bool Is_Water_Like_Tile(LandPlan::Book const & base, std::int32_t tile, bool dry_mode, bool ice_mode)
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return false;
	auto in_k = [&](char const * k) {
		TileSet const * ts = base.Set(k);
		return ts != nullptr && tile >= ts->First && tile < ts->First + ts->Count;
	};
	if (ice_mode) return in_k("Ice1Set") || in_k("Ice2Set") || in_k("Ice3Set");
	if (dry_mode) return in_k("DryRiverSet");
	return in_k("WaterSet");
}

int Count_Raw_Water_Land_Seams(Land const & land, LandPlan::Book const & base, Book const & book,
	int x0, int y0, int x1, int y1, bool dry_mode = false, bool ice_mode = false)
{
	int seams = 0;
	for (int y = std::max(1, y0); y <= std::min(land.Extent() - 1, y1); ++y) {
		for (int x = std::max(1, x0); x <= std::min(land.Extent() - 1, x1); ++x) {
			if (!land.In_Bounds(x, y)) continue;
			MapLand::Cell const * const c = land.Get(x, y);
			if (c == nullptr || !c->Present || !Is_Water_Like_Tile(base, c->Tile, dry_mode, ice_mode)) continue;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (dx == 0 && dy == 0) continue;
					int const nx = x + dx, ny = y + dy;
					if (!land.In_Bounds(nx, ny)) continue;
					MapLand::Cell const * const nb = land.Get(nx, ny);
					if (nb == nullptr || !nb->Present) continue;
					if (nb->Height != c->Height) continue;
					if (Is_Water_Like_Tile(base, nb->Tile, dry_mode, ice_mode)) continue;
					if (book.Shore_Of(nb->Tile) != nullptr) continue;
					if (CliffPiece const * cp = book.Cliff_Of(nb->Tile)) {
						if (cp->WaterFoot) continue;
					}
					// Waterfall / bridge / swamp / rock water edge allowed on stock maps.
					TileShape const & nsh = base.Shape(nb->Tile);
					if (nsh.Exists() && nb->SubTile < nsh.Subs.size()) {
						Ground const gk = nsh.Subs[nb->SubTile].Kind;
						if (gk == Ground::WATER || gk == Ground::BEACH || gk == Ground::ROCK) continue;
					}
					++seams;
				}
			}
		}
	}
	return seams;
}

// ---------------------------------------------------------------------------
// Test 1: Build_Edge_Book across all 5 theatres + shifted synthetic book + ArtProbe
// ---------------------------------------------------------------------------

void Test_Edge_Book_And_Theatres(fs::path const & land_dir,
	std::map<std::string, LandPlan::Book> & base_books,
	std::map<std::string, Book> & edge_books)
{
	char const * const THEATRES[5] = {"TEMPERATE", "SNOW", "PACIFICNW", "TOKYO", "BADLANDS"};
	for (char const * th : THEATRES) {
		LandPlan::Book base;
		Check_Fmt(Load_Json_Book(land_dir, th, base), std::string("load json book ") + th);
		Book eb;
		Check_Fmt(Build_Edge_Book(base, eb), std::string("Build_Edge_Book ") + th);

		auto const cc = Cliff_Choices(base, eb);
		auto const sc = Shore_Choices(base, eb);
		Check_Fmt(cc.size() >= 3, std::string(th) + " has at least Full, Half, Water cliffs");
		Check_Fmt(!sc.empty(), std::string(th) + " has shore choices");

		// Verify WaterCliffs: 28 pieces, NO back faces, slots 22..27 are Joiner.
		TileSet const * const wc = base.Set("WaterCliffs");
		Check_Fmt(wc != nullptr, std::string(th) + " has WaterCliffs set");
		int wc_count = 0, wc_joiners = 0, wc_back = 0;
		for (CliffPiece const & p : eb.Cliffs) {
			if (wc != nullptr && p.SetNumber == wc->Number) {
				++wc_count;
				if (p.Joiner) ++wc_joiners;
				if (p.BackFace) ++wc_back;
				Check_Fmt(p.WaterFoot, std::string(th) + " WaterCliff WaterFoot=true");
				Check_Fmt(p.Drop == 4, std::string(th) + " WaterCliff Drop=4");
			}
		}
		Check_Fmt(wc_count == 28 && wc_joiners == 6 && wc_back == 0,
			std::string(th) + " WaterCliffs 28 pieces, 6 joiners, 0 back faces");

		// Verify HalfCliffSet Drop == 2, CliffSet Drop == 4.
		TileSet const * const cs = base.Set("CliffSet");
		TileSet const * const hcs = base.Set("HalfCliffSet");
		int cs_cnt = 0, cs_back = 0, hcs_cnt = 0, hcs_back = 0;
		for (CliffPiece const & p : eb.Cliffs) {
			if (cs && p.SetNumber == cs->Number) { ++cs_cnt; if (p.BackFace) ++cs_back; Check(p.Drop == 4, "CliffSet Drop==4"); }
			if (hcs && p.SetNumber == hcs->Number) { ++hcs_cnt; if (p.BackFace) ++hcs_back; Check(p.Drop == 2, "HalfCliffSet Drop==2"); }
		}
		Check_Fmt(cs_cnt == 40 && cs_back == 18, std::string(th) + " CliffSet 40 pieces, 18 back faces");
		Check_Fmt(hcs_cnt == 40 && hcs_back == 18, std::string(th) + " HalfCliffSet 40 pieces, 18 back faces");

		// Check theatre-specific sets.
		bool const is_snow = (std::string_view(th) == "SNOW");
		bool const has_dry = (std::string_view(th) == "PACIFICNW" || std::string_view(th) == "TOKYO" || std::string_view(th) == "BADLANDS");
		bool const has_walls = (std::string_view(th) == "PACIFICNW" || std::string_view(th) == "TOKYO");

		auto has_choice = [](std::vector<Choice> const & v, int id) {
			return std::any_of(v.begin(), v.end(), [id](Choice const & c) { return c.Id == id; });
		};
		Check_Fmt(has_choice(sc, 4) == is_snow, std::string(th) + " Ice shore choice matches SNOW only");
		Check_Fmt(has_choice(sc, 1) == has_dry, std::string(th) + " Dry river bank choice matches Is_Dry_Pair");
		Check_Fmt(has_choice(sc, 2) == has_walls, std::string(th) + " Sea wall choice matches PNW/TOKYO");
		Check_Fmt(has_choice(sc, 3) == has_walls, std::string(th) + " Sea path choice matches PNW/TOKYO");
		Check_Fmt(has_choice(cc, 4) == has_walls, std::string(th) + " Retaining wall choice matches PNW/TOKYO");
		Check_Fmt(has_choice(cc, 3) == !is_snow, std::string(th) + " Crystal cliff choice matches non-SNOW");

		base_books[th] = std::move(base);
		edge_books[th] = std::move(eb);
	}

	// Verify ZERO hardcoded tile numbers: shift all tile IDs in TEMPERATE by +4000 and rebuild!
	{
		LandPlan::Book shifted = base_books["TEMPERATE"];
		int const shift = 4000;
		for (TileSet & s : shifted.Sets) s.First += shift;
		std::vector<TileShape> new_shapes(shifted.Shapes.size() + static_cast<std::size_t>(shift));
		for (std::size_t i = 0; i < shifted.Shapes.size(); ++i) {
			new_shapes[i + static_cast<std::size_t>(shift)] = shifted.Shapes[i];
		}
		shifted.Shapes = std::move(new_shapes);

		Book seb;
		Check(Build_Edge_Book(shifted, seb), "Build_Edge_Book works with +4000 shifted tile IDs");
		Check(seb.Cliffs.size() == edge_books["TEMPERATE"].Cliffs.size(), "shifted Cliffs count matches");
		Check(seb.Shores.size() == edge_books["TEMPERATE"].Shores.size(), "shifted Shores count matches");
		if (!seb.Cliffs.empty()) {
			Check(seb.Cliffs[0].Tile == edge_books["TEMPERATE"].Cliffs[0].Tile + shift, "shifted Cliff tile ID tracks Book");
		}
	}

	// Verify ArtProbe with synthesized TMP diamond pixels + temperate & snow palettes (WaterShore::Art_Water)!
	{
		LandPlan::Book const & base = base_books["TEMPERATE"];
		TileSet const * const shore_set = base.Set("ShorePieces");
		TileSet const * const wcliff_set = base.Set("WaterCliffs");
		Check(shore_set != nullptr && wcliff_set != nullptr, "ArtProbe sets exist");

		ArtProbe probe;
		probe.HasPalette = true;
		probe.SnowTheatre = false;
		// Index 1: vivid water blue (r=20, g=60, b=210 -> (b-r)/s = 190/290 = 0.65 > 0.16 => Art_Water == 1.0).
		probe.PaletteRgb[1 * 3 + 0] = 20;
		probe.PaletteRgb[1 * 3 + 1] = 60;
		probe.PaletteRgb[1 * 3 + 2] = 210;
		// Index 2: dry sand/rock brown (r=180, g=150, b=90 -> (b-r)/s < 0 => Art_Water == 0.0).
		probe.PaletteRgb[2 * 3 + 0] = 180;
		probe.PaletteRgb[2 * 3 + 1] = 150;
		probe.PaletteRgb[2 * 3 + 2] = 90;

		int const test_shore_tile = shore_set->First + 0;		// SHORE01 (2x2), paint WEST+NORTH as a distinctive probe test!
		int const test_wcliff_tile = wcliff_set->First + 4;		// WCliff05 (2x2 [4R 4R / 0R 0R]), paint SOUTH water on low subs!
		int const test_corner_tile = shore_set->First + 6;		// SHORE07 (2x2), paint subtile 3 as full water!

		probe.ReadTile = [&](int tile, std::vector<unsigned char> & out_tmp) -> bool {
			if (tile == test_shore_tile) {
				out_tmp = Build_Synth_Tmp(base.Shape(tile), (1u << Side::NORTH) | (1u << Side::WEST), 0u, 1, 2);
				return true;
			}
			if (tile == test_wcliff_tile) {
				out_tmp = Build_Synth_Tmp(base.Shape(tile), (1u << Side::SOUTH), 0u, 1, 2);
				return true;
			}
			if (tile == test_corner_tile) {
				out_tmp = Build_Synth_Tmp(base.Shape(tile), (1u << Side::SOUTH) | (1u << Side::EAST), (1u << 3), 1, 2);
				return true;
			}
			return false;
		};

		Book art_book;
		Check(Build_Edge_Book(base, art_book, probe), "Build_Edge_Book with ArtProbe succeeds");

		ShorePiece const * sp0 = art_book.Shore_Of(test_shore_tile);
		Check(sp0 != nullptr && sp0->WaterSides == ((1u << Side::NORTH) | (1u << Side::WEST)),
			"ArtProbe derives ShorePiece WaterSides from TMP diamond pixels");

		ShorePiece const * sp6 = art_book.Shore_Of(test_corner_tile);
		Check(sp6 != nullptr && ((sp6->WaterSubMask >> 3) & 1u) != 0
			&& (sp6->WaterSides & ((1u << Side::SOUTH) | (1u << Side::EAST))) == ((1u << Side::SOUTH) | (1u << Side::EAST)),
			"ArtProbe derives WaterSubMask and WaterSides on corner tile");

		CliffPiece const * wp4 = art_book.Cliff_Of(test_wcliff_tile);
		Check(wp4 != nullptr && wp4->WaterSides == (1u << Side::SOUTH),
			"ArtProbe derives WaterCliff WaterSides from low subtiles");

		// Also verify SnowTheatre palette branch of WaterShore::Art_Water.
		ArtProbe snow_probe = probe;
		snow_probe.SnowTheatre = true;
		// Snow dark blue water: r=20, g=80, b=110 -> s=210, (b-r)/s=0.42>0.10, (b-g)/s=0.142<0.18, lum=0.25<0.56 => Art_Water > 0.5!
		snow_probe.PaletteRgb[1 * 3 + 0] = 20;
		snow_probe.PaletteRgb[1 * 3 + 1] = 80;
		snow_probe.PaletteRgb[1 * 3 + 2] = 110;
		// Bright snow white: r=230, g=235, b=240 -> lum > 0.66 => Art_Water == 0.0!
		snow_probe.PaletteRgb[2 * 3 + 0] = 230;
		snow_probe.PaletteRgb[2 * 3 + 1] = 235;
		snow_probe.PaletteRgb[2 * 3 + 2] = 240;

		Book snow_art;
		Check(Build_Edge_Book(base_books["SNOW"], snow_art, snow_probe), "Build_Edge_Book with snow ArtProbe succeeds");
		CliffPiece const * swp = snow_art.Cliff_Of(base_books["SNOW"].Set("WaterCliffs")->First + 4);
		Check(swp != nullptr && swp->WaterSides == (1u << Side::SOUTH), "Snow ArtProbe detects water and rejects snow white");
	}
}

// ---------------------------------------------------------------------------
// Test 2: Closed rings (plateau, pit, half cliff, water cliff, crystal, slopes,
//         lake, island, dry river, sea wall, sea path, snow ice)
// ---------------------------------------------------------------------------

void Test_Closed_Rings(std::map<std::string, LandPlan::Book> const & base_books,
	std::map<std::string, Book> const & edge_books)
{
	LandPlan::Book const & tem = base_books.at("TEMPERATE");
	Book const & teb = edge_books.at("TEMPERATE");

	// 2a. Full cliff closed-ring plateau (both via CloseRing and via way.back()==way.front()).
	{
		Land land;
		land.Create(50, 50, "TEMPERATE", 0, 2);
		std::vector<Place> const rect = {{40, 40}, {52, 40}, {52, 52}, {40, 52}};
		CliffOptions opts;
		opts.CloseRing = true;
		opts.FillInside = true;
		opts.Variant = 1;
		Plan const p1 = Cliff(land, tem, teb, 0, rect, opts);
		Check(p1.Can() && !p1.Cells.Empty(), "full cliff plateau plans cleanly");

		std::vector<Place> rect_closed = rect;
		rect_closed.push_back(rect.front());
		CliffOptions opts2;
		opts2.CloseRing = false;
		opts2.Variant = 1;
		Plan const p2 = Cliff(land, tem, teb, 0, rect_closed, opts2);
		Check(p2.Can() && p2.Cells == p1.Cells, "way.back()==way.front() implies CloseRing");

		// Variant changes selection deterministically.
		CliffOptions opts3 = opts;
		opts3.Variant = 7;
		Plan const p3 = Cliff(land, tem, teb, 0, rect, opts3);
		Check(p3.Can() && !(p3.Cells == p1.Cells), "Variant changes cliff piece variations");

		Check(land.Apply(p1.Cells), "apply full cliff plateau");
		Check(land.Get(46, 46)->Height == 6, "plateau center lifted from 2 to 6 (+4)");
		Check(Count_Unwalled_Jumps(land, tem, teb, 35, 35, 58, 58) == 0, "plateau has zero unwalled jumps");
		Check(Count_Torn_Placed_Tiles(land, tem, p1.Cells.Edits) == 0, "plateau has zero torn half-tiles");

		// Check anti-repetition on straight south wall y=52, x=41..51: no two consecutive 2x2 pieces share the same tile!
		int prev_tile = -1;
		int repeats = 0;
		for (int x = 41; x <= 51; ++x) {
			MapLand::Cell const * c = land.Get(x, 52);
			CliffPiece const * cp = teb.Cliff_Of(c->Tile);
			if (cp != nullptr && cp->Width == 2 && c->SubTile == 0) {
				if (c->Tile == prev_tile) ++repeats;
				prev_tile = c->Tile;
			}
		}
		Check(repeats == 0, "no adjacent variant repeats on straight cliff stretch");
	}

	// 2b. Full cliff closed-ring pit (FlipSide) & height ceiling/floor refusals.
	{
		Land land;
		land.Create(50, 50, "TEMPERATE", 0, 6);
		std::vector<Place> const rect = {{40, 40}, {52, 40}, {52, 52}, {40, 52}};
		CliffOptions opts;
		opts.CloseRing = true;
		opts.FlipSide = true;
		Plan const pit = Cliff(land, tem, teb, 0, rect, opts);
		Check(pit.Can() && !pit.Cells.Empty(), "full cliff pit plans cleanly at height 6");
		Check(land.Apply(pit.Cells), "apply pit");
		Check(land.Get(46, 46)->Height == 2, "pit center lowered from 6 to 2 (-4)");
		Check(Count_Unwalled_Jumps(land, tem, teb, 35, 35, 58, 58) == 0, "pit has zero unwalled jumps");
		Check(Count_Torn_Placed_Tiles(land, tem, pit.Cells.Edits) == 0, "pit has zero torn half-tiles");

		// Floor refusal at height 2 for full cliff pit (2 - 4 < 0).
		Land low_land;
		low_land.Create(40, 40, "TEMPERATE", 0, 2);
		Plan const low_pit = Cliff(low_land, tem, teb, 0, {{35, 35}, {45, 35}, {45, 45}, {35, 45}}, opts);
		Check(!low_pit.Can() && !low_pit.Why.empty() && !low_pit.Shown.empty(), "full cliff pit refused at height 2");

		// Ceiling refusal at height 10 for full cliff plateau (10 + 4 > 12).
		Land hi_land;
		hi_land.Create(40, 40, "TEMPERATE", 0, 10);
		CliffOptions hi_opts; hi_opts.CloseRing = true;
		Plan const hi_plat = Cliff(hi_land, tem, teb, 0, {{35, 35}, {45, 35}, {45, 45}, {35, 45}}, hi_opts);
		Check(!hi_plat.Can() && !hi_plat.Why.empty(), "full cliff plateau refused at height 10 (> MAX_HEIGHT 12)");

		// Half cliff plateau SUCCEEDS at height 10 (10 + 2 == 12)!
		Plan const half_hi = Cliff(hi_land, tem, teb, 1, {{35, 35}, {45, 35}, {45, 45}, {35, 45}}, hi_opts);
		Check(half_hi.Can(), "half cliff plateau succeeds at height 10 -> 12");
		Check(hi_land.Apply(half_hi.Cells), "apply half cliff plateau at 10->12");
		Check(hi_land.Get(40, 40)->Height == 12, "half cliff lifted 10 -> 12");
		Check(Count_Unwalled_Jumps(hi_land, tem, teb, 30, 30, 50, 50) == 0, "half cliff plateau has zero unwalled jumps");
	}

	// 2c. WaterCliffs closed-ring island plateau (front faces = WaterCliffs, back faces = CliffSet) and sunken water basin!
	{
		Land land;
		int const wtile = tem.Set("WaterSet")->First + 8; // 1x1 water
		land.Create(50, 50, "TEMPERATE", wtile, 0);
		std::vector<Place> const rect = {{40, 40}, {50, 40}, {50, 50}, {40, 50}};
		CliffOptions opts; opts.CloseRing = true;
		Plan const wc_isl = Cliff(land, tem, teb, 2, rect, opts);
		Check(wc_isl.Can() && !wc_isl.Cells.Empty(), "WaterCliffs island plateau plans cleanly");
		Check(land.Apply(wc_isl.Cells), "apply WaterCliffs island plateau");
		Check(land.Get(45, 45)->Height == 4 && land.Get(45, 45)->Tile == 0, "WaterCliffs island interior is dry clear at height 4");
		Check(Count_Unwalled_Jumps(land, tem, teb, 35, 35, 55, 55) == 0, "WaterCliffs island has zero unwalled jumps");
		Check(Count_Torn_Placed_Tiles(land, tem, wc_isl.Cells.Edits) == 0, "WaterCliffs island has zero torn tiles");

		// South face y=50 must be WaterCliffs, North face y=40 must be CliffSet back piece!
		CliffPiece const * south_cp = teb.Cliff_Of(land.Get(45, 50)->Tile);
		CliffPiece const * north_cp = teb.Cliff_Of(land.Get(45, 40)->Tile);
		Check(south_cp != nullptr && south_cp->WaterFoot && !south_cp->BackFace, "WaterCliffs S face uses WaterCliffs");
		Check(north_cp != nullptr && !north_cp->WaterFoot && north_cp->BackFace, "WaterCliffs N face uses CliffSet back piece");

		// WaterCliffs sunken basin (FlipSide on height-4 land).
		Land basin_land;
		basin_land.Create(50, 50, "TEMPERATE", 0, 4);
		CliffOptions bopts; bopts.CloseRing = true; bopts.FlipSide = true;
		Plan const wc_basin = Cliff(basin_land, tem, teb, 2, rect, bopts);
		Check(wc_basin.Can(), "WaterCliffs sunken water basin plans cleanly");
		Check(basin_land.Apply(wc_basin.Cells), "apply WaterCliffs basin");
		Check(basin_land.Get(45, 45)->Height == 0 && Is_Water_Like_Tile(tem, basin_land.Get(45, 45)->Tile, false, false),
			"WaterCliffs basin interior is water at height 0");
		Check(Count_Unwalled_Jumps(basin_land, tem, teb, 35, 35, 55, 55) == 0, "WaterCliffs basin has zero unwalled jumps");
	}

	// 2d. Crystal cliff, Retaining wall, and theatre slopes (PACIFICNW).
	{
		LandPlan::Book const & pnw = base_books.at("PACIFICNW");
		Book const & peb = edge_books.at("PACIFICNW");
		std::vector<Place> const rect = {{35, 35}, {45, 35}, {45, 45}, {35, 45}};
		CliffOptions opts; opts.CloseRing = true;

		// Crystal cliff (id 3)
		{
			Land l; l.Create(45, 45, "PACIFICNW", 0, 0);
			Plan const p = Cliff(l, pnw, peb, 3, rect, opts);
			Check(p.Can() && l.Apply(p.Cells), "Crystal cliff closed ring succeeds");
			Check(Count_Unwalled_Jumps(l, pnw, peb, 30, 30, 50, 50) == 0, "Crystal cliff zero unwalled jumps");
			TileSet const * cc = pnw.Set("CrystalCliff");
			bool used_crystal = false;
			for (auto const & e : p.Cells.Edits) {
				if (e.After.Tile >= cc->First && e.After.Tile < cc->First + cc->Count) used_crystal = true;
			}
			Check(used_crystal, "Crystal cliff uses CrystalCliff tiles on front faces");
		}
		// Retaining wall (id 4, Drop=2)
		{
			Land l; l.Create(45, 45, "PACIFICNW", 0, 0);
			Plan const p = Cliff(l, pnw, peb, 4, rect, opts);
			Check(p.Can() && l.Apply(p.Cells), "Retaining wall closed ring succeeds");
			Check(l.Get(40, 40)->Height == 2, "Retaining wall lifts interior by 2");
			Check(Count_Unwalled_Jumps(l, pnw, peb, 30, 30, 50, 50) == 0, "Retaining wall zero unwalled jumps");
		}
		// Rock Slopes (id 5, Drop=4)
		{
			Land l; l.Create(45, 45, "PACIFICNW", 0, 0);
			Plan const p = Cliff(l, pnw, peb, 5, rect, opts);
			Check(p.Can() && l.Apply(p.Cells), "Rock slopes closed ring succeeds");
			Check(l.Get(40, 40)->Height == 4, "Rock slopes lifts interior by 4");
			Check(Count_Unwalled_Jumps(l, pnw, peb, 30, 30, 50, 50) == 0, "Rock slopes zero unwalled jumps");
		}
	}

	// 2e. Shore closed-ring lake (including notched L-shape testing Expand_Water/Prune_Water) & Island (FlipSide inside 2x2 WaterSet sea)!
	{
		Land land;
		land.Create(50, 50, "TEMPERATE", 0, 0);
		// L-shaped lake with a notch.
		std::vector<Place> const poly = {{38, 38}, {50, 38}, {50, 44}, {44, 44}, {44, 50}, {38, 50}};
		ShoreOptions sopts; sopts.CloseRing = true;
		Plan const lake = Shore(land, tem, teb, 0, poly, sopts);
		Check(lake.Can() && !lake.Cells.Empty(), "Shore closed-ring lake plans cleanly");
		Check(land.Apply(lake.Cells), "apply lake");
		Check(Is_Water_Like_Tile(tem, land.Get(41, 41)->Tile, false, false), "lake interior filled with WaterSet");
		Check(Count_Raw_Water_Land_Seams(land, tem, teb, 32, 32, 56, 56) == 0, "lake has zero raw water/land seams");
		Check(Count_Torn_Placed_Tiles(land, tem, lake.Cells.Edits) == 0, "lake has zero torn shore/water tiles");

		// Island inside 2x2 WaterSet sea!
		Land sea;
		sea.Create(50, 50, "TEMPERATE", 0, 0);
		int const w2x2 = tem.Set("WaterSet")->First; // 2x2 water tile!
		for (int y = 20; y < 70; y += 2) {
			for (int x = 20; x < 70; x += 2) {
				for (int sub = 0; sub < 4; ++sub) {
					if (MapLand::Cell * c = sea.Get(x + (sub & 1), y + (sub >> 1))) {
						c->Tile = w2x2;
						c->SubTile = static_cast<std::uint8_t>(sub);
					}
				}
			}
		}
		ShoreOptions iopts; iopts.CloseRing = true; iopts.FlipSide = true;
		std::vector<Place> const isl_rect = {{40, 40}, {50, 40}, {50, 50}, {40, 50}};
		Plan const isl = Shore(sea, tem, teb, 0, isl_rect, iopts);
		Check(isl.Can() && !isl.Cells.Empty(), "Shore closed-ring island inside 2x2 WaterSet sea succeeds");
		Check(sea.Apply(isl.Cells), "apply island");
		Check(sea.Get(45, 45)->Tile == 0, "island center cleared to ClearTile");
		Check(Count_Raw_Water_Land_Seams(sea, tem, teb, 34, 34, 56, 56) == 0, "island has zero raw water/land seams");
		Check(Count_Torn_Placed_Tiles(sea, tem, isl.Cells.Edits) == 0, "island has zero torn tiles (2x2 water cleanly split)");

		// Flipped island on dry land must refuse!
		Land dry;
		dry.Create(40, 40, "TEMPERATE", 0, 0);
		Plan const bad_isl = Shore(dry, tem, teb, 0, {{35, 35}, {45, 35}, {45, 45}, {35, 45}}, iopts);
		Check(!bad_isl.Can() && !bad_isl.Why.empty(), "flipped island refused on dry land");
	}

	// 2f. Dry river bank, Sea wall, Sea path (PACIFICNW) & Snow Ice shore (SNOW).
	{
		LandPlan::Book const & pnw = base_books.at("PACIFICNW");
		Book const & peb = edge_books.at("PACIFICNW");
		std::vector<Place> const rect = {{36, 36}, {46, 36}, {46, 46}, {36, 46}};
		ShoreOptions sopts; sopts.CloseRing = true;

		// Dry river bank (id 1)
		{
			Land l; l.Create(45, 45, "PACIFICNW", 0, 0);
			Plan const p = Shore(l, pnw, peb, 1, rect, sopts);
			Check(p.Can() && l.Apply(p.Cells), "Dry river bank closed pool succeeds");
			Check(Is_Water_Like_Tile(pnw, l.Get(41, 41)->Tile, true, false), "Dry river pool interior filled with DryRiverSet");
			Check(Count_Raw_Water_Land_Seams(l, pnw, peb, 30, 30, 52, 52, true, false) == 0, "Dry river pool zero seams");
		}
		// Sea wall (id 2) & Sea path (id 3)
		for (int cid : {2, 3}) {
			Land l; l.Create(45, 45, "PACIFICNW", 0, 0);
			Plan const p = Shore(l, pnw, peb, cid, rect, sopts);
			Check(p.Can() && l.Apply(p.Cells), cid == 2 ? "Sea wall lake succeeds" : "Sea path lake succeeds");
			Check(Count_Raw_Water_Land_Seams(l, pnw, peb, 30, 30, 52, 52) == 0, "Sea wall/path lake zero seams");
		}

		// Snow Ice shore (id 4)
		LandPlan::Book const & sno = base_books.at("SNOW");
		Book const & seb = edge_books.at("SNOW");
		{
			Land l; l.Create(45, 45, "SNOW", 0, 0);
			Plan const p = Shore(l, sno, seb, 4, rect, sopts);
			Check(p.Can() && l.Apply(p.Cells), "Snow Ice shore closed sheet succeeds");
			Check(Is_Water_Like_Tile(sno, l.Get(41, 41)->Tile, false, true), "Snow Ice sheet interior filled with Ice1Set");
			Check(Count_Raw_Water_Land_Seams(l, sno, seb, 30, 30, 52, 52, false, true) == 0, "Snow Ice sheet zero seams");
			// North edge of ice sheet (y=36, x=41) has ice to S -> IceSetLut[8] == 4!
			TileSet const * is = sno.Set("IceShoreSet");
			Check(l.Get(41, 36)->Tile == is->First + 4, "Snow Ice shore N edge matches IceSetLut[S]=4");
			// South edge of ice sheet (y=46, x=41) has ice to N -> IceSetLut[128] == 1!
			Check(l.Get(41, 46)->Tile == is->First + 1, "Snow Ice shore S edge matches IceSetLut[N]=1");
		}
	}
}

// ---------------------------------------------------------------------------
// Test 3: Open-end joining & whole-piece Clear_Cliff / Clear_Shore
// ---------------------------------------------------------------------------

void Test_Open_Ends_And_Clear(LandPlan::Book const & tem, Book const & teb)
{
	// Cliff open-end joining (matching base height & high side).
	{
		Land land;
		land.Create(45, 45, "TEMPERATE", 0, 2);
		Plan const a = Cliff(land, tem, teb, 0, {{35, 40}, {41, 40}});
		Check(a.Can() && land.Apply(a.Cells), "place first open cliff stretch");

		std::vector<Place> const ends = Cliff_Open_Ends(land, tem, teb, 0, {41, 40}, 4);
		Check(std::find(ends.begin(), ends.end(), Place{41, 40}) != ends.end(), "Cliff_Open_Ends finds east open end");

		// Join from the open end cell (41, 40) continuing east to (47, 40) — even if FlipSide is passed differently!
		Plan const b = Cliff(land, tem, teb, 0, {{41, 40}, {47, 40}});
		Check(b.Can() && land.Apply(b.Cells), "join second cliff stretch onto open end");
		Check(Count_Torn_Placed_Tiles(land, tem, b.Cells.Edits) == 0, "joined cliff has zero torn tiles");

		// (41, 40) should no longer be an open end!
		std::vector<Place> const ends_after = Cliff_Open_Ends(land, tem, teb, 0, {41, 40}, 2);
		Check(std::find(ends_after.begin(), ends_after.end(), Place{41, 40}) == ends_after.end(), "joined cliff end is now closed");

		// Clear_Cliff on subtile 3 (foot!) of a 2x2 piece removes ALL 4 subtiles cleanly!
		MapLand::Cell const * const foot = land.Get(43, 41);
		Check(foot != nullptr && teb.Cliff_Of(foot->Tile) != nullptr, "foot cell holds cliff tile");
		int const orig_w = teb.Cliff_Of(foot->Tile)->Width;
		int const orig_h = teb.Cliff_Of(foot->Tile)->Height;
		Plan const cl = Clear_Cliff(land, tem, teb, {43, 41});
		Check(cl.Can() && static_cast<int>(cl.Cells.Size()) == orig_w * orig_h, "Clear_Cliff removes whole piece from foot click");
		Check(land.Apply(cl.Cells), "apply Clear_Cliff");
		Check(land.Get(43, 40)->Tile == 0 && land.Get(43, 40)->Height == 6, "Clear_Cliff restores high rim at high height");
		Check(land.Get(43, 41)->Tile == 0 && land.Get(43, 41)->Height == 2, "Clear_Cliff restores low foot at low height");
	}

	// Shore open-end joining & Clear_Shore whole-piece removal.
	{
		Land land;
		land.Create(45, 45, "TEMPERATE", 0, 0);
		Plan const a = Shore(land, tem, teb, 0, {{35, 40}, {41, 40}});
		Check(a.Can() && land.Apply(a.Cells), "place first open shore stretch");

		std::vector<Place> const ends = Shore_Open_Ends(land, tem, teb, 0, {41, 40}, 3);
		Check(!ends.empty(), "Shore_Open_Ends finds open shore end");

		Plan const b = Shore(land, tem, teb, 0, {{41, 40}, {47, 40}});
		Check(b.Can() && land.Apply(b.Cells), "join second shore stretch onto open end");
		Check(Count_Torn_Placed_Tiles(land, tem, b.Cells.Edits) == 0, "joined shore has zero torn tiles");

		// Clear_Shore on subtile 0 of a 2x2 shore piece removes all 4 subtiles.
		MapLand::Cell const * const sc = land.Get(43, 40);
		Check(sc != nullptr && teb.Shore_Of(sc->Tile) != nullptr, "shore tile present");
		int const want_cells = teb.Shore_Of(sc->Tile)->Width * teb.Shore_Of(sc->Tile)->Height;
		Plan const cl = Clear_Shore(land, tem, teb, {43, 40});
		Check(cl.Can() && static_cast<int>(cl.Cells.Size()) == want_cells, "Clear_Shore removes whole shore piece");
	}

	// 3b. Open-contour FlipSide & FillInside=false on closed rings, plus Clear_Cliff / Clear_Shore refusals.
	{
		Land land;
		land.Create(45, 45, "TEMPERATE", 0, 2);

		// Open Cliff FlipSide: default high=N (front S-facing), FlipSide high=S (back N-facing).
		CliffOptions f0, f1;
		f0.FlipSide = false;
		f1.FlipSide = true;
		Plan const cf0 = Cliff(land, tem, teb, 0, {{35, 40}, {41, 40}}, f0);
		Plan const cf1 = Cliff(land, tem, teb, 0, {{35, 40}, {41, 40}}, f1);
		Check(cf0.Can() && cf1.Can(), "open Cliff succeeds for both FlipSide=false and FlipSide=true");
		Land l0 = land, l1 = land;
		l0.Apply(cf0.Cells);
		l1.Apply(cf1.Cells);
		CliffPiece const * cp0 = teb.Cliff_Of(l0.Get(38, 40)->Tile);
		CliffPiece const * cp1 = teb.Cliff_Of(l1.Get(38, 40)->Tile);
		Check(cp0 != nullptr && !cp0->BackFace && cp0->HighNeighbors == DIR_N, "open Cliff FlipSide=false faces S (high N)");
		Check(cp1 != nullptr && cp1->BackFace && cp1->HighNeighbors == DIR_S, "open Cliff FlipSide=true faces N (high S)");

		// Closed ring FillInside=false preserves already-raised plateau interior (including a building inside!).
		Land plat = land;
		for (int y = 37; y <= 45; ++y)
			for (int x = 37; x <= 45; ++x) plat.Get(x, y)->Height = 6;
		CliffOptions hollow;
		hollow.CloseRing = true;
		hollow.FillInside = false;
		Plan const ph = Cliff(plat, tem, teb, 0, {{36, 36}, {46, 36}, {46, 46}, {36, 46}}, hollow,
			{{"Structures", "0", "GAPOWR", {{41, 41}}}});
		Check(ph.Can() && plat.Apply(ph.Cells), "closed Cliff with FillInside=false walls existing plateau without disturbing interior building");
		Check(Count_Unwalled_Jumps(plat, tem, teb, 32, 32, 50, 50) == 0, "hollow cliff ring has zero unwalled jumps");

		// Open Shore FlipSide: default water=S (SHORE01..04), FlipSide water=N (SHORE17..20).
		ShoreOptions sf0, sf1;
		sf0.FlipSide = false;
		sf1.FlipSide = true;
		Plan const s0 = Shore(land, tem, teb, 0, {{35, 40}, {41, 40}}, sf0);
		Plan const s1 = Shore(land, tem, teb, 0, {{35, 40}, {41, 40}}, sf1);
		Check(s0.Can() && s1.Can(), "open Shore succeeds for both FlipSide=false and FlipSide=true");
		Land sl0 = land, sl1 = land;
		sl0.Apply(s0.Cells);
		sl1.Apply(s1.Cells);
		ShorePiece const * sp0 = teb.Shore_Of(sl0.Get(38, 40)->Tile);
		ShorePiece const * sp1 = teb.Shore_Of(sl1.Get(38, 40)->Tile);
		Check(sp0 != nullptr && sp0->WaterNeighbors == DIR_S, "open Shore FlipSide=false puts water S");
		Check(sp1 != nullptr && sp1->WaterNeighbors == DIR_N, "open Shore FlipSide=true puts water N");

		// Clear_Cliff / Clear_Shore refusals on empty ground, out-of-bounds, and standing building.
		Plan const cc_empty = Clear_Cliff(land, tem, teb, {38, 40});
		Check(!cc_empty.Can() && !cc_empty.Why.empty(), "Clear_Cliff refuses empty ground");
		Plan const cs_empty = Clear_Shore(land, tem, teb, {38, 40});
		Check(!cs_empty.Can() && !cs_empty.Why.empty(), "Clear_Shore refuses empty ground");
		Plan const cc_oob = Clear_Cliff(land, tem, teb, {0, 0});
		Check(!cc_oob.Can() && !cc_oob.Why.empty(), "Clear_Cliff refuses out-of-bounds");
		Plan const cc_bldg = Clear_Cliff(l0, tem, teb, {38, 40}, {{"Structures", "0", "GAPOWR", {{38, 40}}}});
		Check(!cc_bldg.Can() && cc_bldg.Why == "A building is in the way.", "Clear_Cliff refuses building");
		Plan const cs_tree = Clear_Shore(sl0, tem, teb, {38, 40}, {{"Terrain", "0", "TREE01", {{38, 40}}}});
		Check(!cs_tree.Can() && cs_tree.Why == "A tree is in the way.", "Clear_Shore refuses tree");
	}
}

// ---------------------------------------------------------------------------
// Test 4: Standing rule enforcement (uniform across Cliff, Clear_Cliff, Shore, Clear_Shore)
// ---------------------------------------------------------------------------

void Test_Standing_Rules(LandPlan::Book const & tem, Book const & teb)
{
	Land land;
	land.Create(45, 45, "TEMPERATE", 0, 0);

	std::vector<Place> const rect = {{36, 36}, {46, 36}, {46, 46}, {36, 46}};
	CliffOptions copts; copts.CloseRing = true;
	ShoreOptions sopts; sopts.CloseRing = true;

	// Buildings & trees on cliff rim or lifted interior -> refused with Why & Shown!
	{
		Plan const pb = Cliff(land, tem, teb, 0, rect, copts, {{"Structures", "0", "GAPOWR", {{41, 41}}}});
		Check(!pb.Can() && pb.Why == "A building is in the way." && !pb.Shown.empty(), "Cliff refuses building in lifted interior");

		Plan const pt = Cliff(land, tem, teb, 0, rect, copts, {{"Terrain", "0", "TREE01", {{41, 46}}}});
		Check(!pt.Can() && pt.Why == "A tree is in the way." && !pt.Shown.empty(), "Cliff refuses tree on cliff rim");

		// Unit on cliff rim -> refused (becomes ROCK).
		Plan const pu_rim = Cliff(land, tem, teb, 0, rect, copts, {{"Units", "0", "MMCH", {{41, 46}}}});
		Check(!pu_rim.Can() && pu_rim.Why == "A unit is in the way.", "Cliff refuses unit on cliff rim");

		// Unit behind north cliff rim (41, 35) -> refused (behind-cliff closed!).
		Plan const pu_back = Cliff(land, tem, teb, 0, rect, copts, {{"Infantry", "0", "E1", {{41, 35}}}});
		Check(!pu_back.Can() && pu_back.Why == "A unit is in the way.", "Cliff refuses unit trapped behind cliff");

		// Unit on flat lifted plateau center (41, 41) -> ALLOWED (rides flat height change)!
		Plan const pu_ok = Cliff(land, tem, teb, 0, rect, copts, {{"Units", "0", "MMCH", {{41, 41}}}});
		Check(pu_ok.Can(), "Cliff allows unit riding flat lifted plateau center");

		// Half cliff behind-cliff unit check!
		Plan const phu_back = Cliff(land, tem, teb, 1, rect, copts, {{"Units", "0", "MMCH", {{41, 35}}}});
		Check(!phu_back.Can() && phu_back.Why == "A unit is in the way.", "Half cliff refuses unit trapped behind half cliff");
	}

	// Shores: building/tree refused; unit refused in water interior, ALLOWED on passable beach!
	{
		Plan const sb = Shore(land, tem, teb, 0, rect, sopts, {{"Structures", "0", "GAPOWR", {{41, 36}}}});
		Check(!sb.Can() && sb.Why == "A building is in the way.", "Shore refuses building on shore");

		Plan const st = Shore(land, tem, teb, 0, rect, sopts, {{"Terrain", "0", "TREE01", {{41, 41}}}});
		Check(!st.Can() && st.Why == "A tree is in the way.", "Shore refuses tree in lake");

		Plan const su_water = Shore(land, tem, teb, 0, rect, sopts, {{"Units", "0", "MMCH", {{41, 41}}}});
		Check(!su_water.Can() && su_water.Why == "A unit is in the way.", "Shore refuses unit in water interior");

		// Unit on flat beach cell (41, 35) of N shore -> ALLOWED (Ground::BEACH is passable!).
		Plan const su_beach = Shore(land, tem, teb, 0, rect, sopts, {{"Units", "0", "MMCH", {{41, 35}}}});
		Check(su_beach.Can(), "Shore allows unit on passable beach cell");
	}

	// Protected map features: bridges, tunnels, roads, walls, rails.
	{
		Land l = land;
		l.Get(41, 46)->Overlay = OVERLAY_BRICK_WALL;
		Plan const pw = Cliff(l, tem, teb, 0, rect, copts);
		Check(!pw.Can() && pw.Why == "A wall is in the way.", "Cliff protects wall overlay");

		l = land;
		l.Get(41, 41)->Overlay = OVERLAY_BRIDGE1;
		Plan const pbr = Shore(l, tem, teb, 0, rect, sopts);
		Check(!pbr.Can() && pbr.Why == "A bridge is in the way.", "Shore protects bridge overlay");

		l = land;
		l.Get(41, 46)->Overlay = OVERLAY_TRAIN_01;
		Plan const prl = Cliff(l, tem, teb, 0, rect, copts);
		Check(!prl.Can() && prl.Why == "A railway is in the way.", "Cliff protects rail overlay");

		l = land;
		l.Tubes().push_back(MapLand::Tube{{41, 46}, 0, {41, 36}, {0}});
		Plan const ptub = Cliff(l, tem, teb, 0, rect, copts);
		Check(!ptub.Can() && ptub.Why == "A tunnel is in the way.", "Cliff protects tunnel tube");

		l = land;
		l.Get(41, 46)->Tile = tem.Set("PavedRoads")->First;
		Plan const prd = Shore(l, tem, teb, 0, rect, sopts);
		Check(!prd.Can() && prd.Why == "A road is in the way.", "Shore protects road tile");
	}

	// Tiberium does NOT block; cleared on rock/water, preserved on flat lifted plateau!
	{
		Land l = land;
		l.Get(41, 46)->Overlay = OVERLAY_TIBERIUM05;
		l.Get(41, 46)->OverlayData = 8;
		l.Get(41, 41)->Overlay = OVERLAY_TIBERIUM05;
		l.Get(41, 41)->OverlayData = 8;
		Plan const p = Cliff(l, tem, teb, 0, rect, copts);
		Check(p.Can() && l.Apply(p.Cells), "Tiberium does not block Cliff");
		Check(l.Get(41, 46)->Overlay == MapLand::OVERLAY_NONE, "Tiberium cleared on cliff rock");
		Check(l.Get(41, 41)->Overlay == OVERLAY_TIBERIUM05, "Tiberium preserved on flat clear lifted plateau");

		Land ls = land;
		ls.Get(41, 41)->Overlay = OVERLAY_TIBERIUM05;
		Plan const ps = Shore(ls, tem, teb, 0, rect, sopts);
		Check(ps.Can() && ls.Apply(ps.Cells), "Tiberium does not block Shore");
		Check(ls.Get(41, 41)->Overlay == MapLand::OVERLAY_NONE, "Tiberium cleared on water fill");
	}
}

// ---------------------------------------------------------------------------
// Test 5: 100-map stock corpus round-trip (Cliffs, WaterCliffs, Shores, Snow IceShore)
// ---------------------------------------------------------------------------

void Test_Corpus_Roundtrip(fs::path const & corpus_dir,
	std::map<std::string, LandPlan::Book> const & base_books,
	std::map<std::string, Book> const & edge_books)
{
	int maps_loaded = 0;
	int cliff_maps_tested = 0, cliff_maps_passed = 0;
	int wcliff_maps_tested = 0, wcliff_maps_passed = 0;
	int shore_maps_tested = 0, shore_maps_passed = 0;
	int ice_maps_tested = 0, ice_maps_passed = 0;
	int wcliff_joiners_tested = 0;

	std::vector<fs::path> map_files;
	for (auto const & entry : fs::recursive_directory_iterator(corpus_dir)) {
		if (!entry.is_regular_file()) continue;
		auto const ext = entry.path().extension().string();
		if (ext == ".map" || ext == ".mpr") map_files.push_back(entry.path());
	}
	std::sort(map_files.begin(), map_files.end());

	for (fs::path const & mpath : map_files) {
		std::string const txt = Read_Text(mpath);
		MapText::Document doc(txt);
		std::string err;
		Land orig;
		if (!orig.Read(doc, err)) continue;
		auto const bit = base_books.find(orig.Theater());
		if (bit == base_books.end()) continue;
		LandPlan::Book const & base = bit->second;
		Book const & eb = edge_books.at(orig.Theater());
		++maps_loaded;

		TileSet const * const cs = base.Set("CliffSet");
		TileSet const * const wcs = base.Set("WaterCliffs");
		TileSet const * const shs = base.Set("ShorePieces");
		TileSet const * const iss = (orig.Theater() == "SNOW") ? base.Set("IceShoreSet") : nullptr;
		int const ext_n = orig.Extent();

		// Helper: verify if a cliff piece at (ox, oy) has ALL its present subtiles intact on orig.
		auto whole_cliff_at = [&](Land const & l, int x, int y, CliffPiece const *& out_cp, int & ox, int & oy) -> bool {
			MapLand::Cell const * c = l.Get(x, y);
			if (!c || !c->Present) return false;
			out_cp = eb.Cliff_Of(c->Tile);
			if (!out_cp) return false;
			ox = x - (c->SubTile % out_cp->Width);
			oy = y - (c->SubTile / out_cp->Width);
			for (int py = 0; py < out_cp->Height; ++py) {
				for (int px = 0; px < out_cp->Width; ++px) {
					int const sub = py * out_cp->Width + px;
					if (((out_cp->PresentMask >> sub) & 1u) == 0) continue;
					MapLand::Cell const * sc = l.Get(ox + px, oy + py);
					if (!sc || !sc->Present || sc->Tile != out_cp->Tile || sc->SubTile != sub) return false;
				}
			}
			return true;
		};

		// ---- 5a. Dry CliffSet stretch round-trip ----
		if (cs != nullptr) {
			bool tested_map = false;
			// Find a clean intact straight/corner CliffSet stretch of 1..3 adjacent pieces whose plateau side is clean high ground.
			for (int y = 4; y < ext_n - 4 && !tested_map; ++y) {
				for (int x = 4; x < ext_n - 4 && !tested_map; ++x) {
					CliffPiece const * cp = nullptr;
					int ox = 0, oy = 0;
					if (!whole_cliff_at(orig, x, y, cp, ox, oy)) continue;
					if (cp->SetNumber != cs->Number || ox != x || oy != y) continue;
					// Pick a straight piece (S=4..7, E=14..17, N=22..25, W=34..37) so we can trace a 1..3 piece stretch along it!
					int const s = cp->Slot;
					int step_dx = 0, step_dy = 0;
					if (s >= 4 && s <= 7) { step_dx = 1; step_dy = 0; }
					else if (s >= 14 && s <= 17) { step_dx = 0; step_dy = 1; }
					else if (s >= 22 && s <= 25) { step_dx = 1; step_dy = 0; }
					else if (s >= 34 && s <= 37) { step_dx = 0; step_dy = 1; }
					else continue;

					// Verify neighborhood has no pre-existing unwalled jumps or tubes/overlays on our piece.
					Land work = orig;
					std::vector<Place> cleared_anchors;
					std::vector<Place> rim_way;
					std::vector<int> orig_groups;
					std::vector<int> orig_heights;

					int cx = ox, cy = oy;
					for (int k = 0; k < 3; ++k) {
						CliffPiece const * kcp = nullptr;
						int kox = 0, koy = 0;
						if (!whole_cliff_at(work, cx, cy, kcp, kox, koy)) break;
						if (kcp->SetNumber != cs->Number) break;
						if ((kcp->HighNeighbors != cp->HighNeighbors) || (kcp->BackFace != cp->BackFace)) break;
						Plan const cl = Clear_Cliff(work, base, eb, {kox, koy});
						if (!cl.Can()) break;
						work.Apply(cl.Cells);
						cleared_anchors.push_back({kox, koy});
						int const span = (step_dx != 0) ? kcp->Width : kcp->Height;
						for (int t = 0; t < span; ++t) {
							Place rp{kox + step_dx * t, koy + step_dy * t};
							rim_way.push_back(rp);
							orig_groups.push_back(kcp->Group);
							orig_heights.push_back(orig.Get(rp.X, rp.Y)->Height);
						}
						cx = kox + step_dx * span;
						cy = koy + step_dy * span;
					}
					if (rim_way.empty()) continue;

					// Check baseline unwalled jumps around this box before our edit (some stock maps have handcrafted quirks elsewhere).
					int const bx0 = rim_way.front().X - 3, by0 = rim_way.front().Y - 3;
					int const bx1 = rim_way.back().X + 3, by1 = rim_way.back().Y + 3;
					if (Count_Unwalled_Jumps(orig, base, eb, bx0, by0, bx1, by1) != 0) continue;

					Plan const replanned = Cliff(work, base, eb, 0, rim_way);
					if (!replanned.Can()) continue;

					++cliff_maps_tested;
					tested_map = true;
					Check_Fmt(work.Apply(replanned.Cells), "apply replanned CliffSet on " + mpath.filename().string());
					int const jumps = Count_Unwalled_Jumps(work, base, eb, bx0, by0, bx1, by1);
					int const torn = Count_Torn_Placed_Tiles(work, base, replanned.Cells.Edits);

					bool match_ok = (jumps == 0 && torn == 0);
					for (std::size_t i = 0; i < rim_way.size() && match_ok; ++i) {
						MapLand::Cell const * nc = work.Get(rim_way[i].X, rim_way[i].Y);
						CliffPiece const * ncp = nc ? eb.Cliff_Of(nc->Tile) : nullptr;
						if (ncp == nullptr || ncp->SetNumber != cs->Number
							|| ncp->HighNeighbors != cp->HighNeighbors
							|| ncp->BackFace != cp->BackFace
							|| nc->Height != orig_heights[i]) {
							match_ok = false;
						}
					}
					if (!match_ok) {
						std::fprintf(stderr, "  [CliffSet %s] jumps=%d torn=%d rim_way=%zu orig_h=%d orig_hn=0x%x back=%d\n",
							mpath.filename().string().c_str(), jumps, torn, rim_way.size(), orig_heights[0], cp->HighNeighbors, cp->BackFace ? 1 : 0);
						for (std::size_t i = 0; i < rim_way.size(); ++i) {
							MapLand::Cell const * nc = work.Get(rim_way[i].X, rim_way[i].Y);
							CliffPiece const * ncp = nc ? eb.Cliff_Of(nc->Tile) : nullptr;
							std::fprintf(stderr, "    (%d,%d) tile=%d sub=%d h=%d (want h=%d) slot=%d hn=0x%x back=%d\n",
								rim_way[i].X, rim_way[i].Y, nc ? nc->Tile : -1, nc ? nc->SubTile : -1, nc ? nc->Height : -1,
								orig_heights[i], ncp ? ncp->Slot : -1, ncp ? ncp->HighNeighbors : 0, ncp ? (ncp->BackFace ? 1 : 0) : -1);
						}
					}
					if (match_ok) ++cliff_maps_passed;
					Check_Fmt(match_ok, "CliffSet round-trip matches stock on " + mpath.filename().string());
				}
			}
		}

		// ---- 5b. WaterCliffs stretch round-trip (including WCliff23..28 joiners!) ----
		if (wcs != nullptr) {
			bool tested_map = false;
			for (int pass = 0; pass < 3 && !tested_map; ++pass) {
				for (int y = 2; y < ext_n - 2 && !tested_map; ++y) {
					for (int x = 2; x < ext_n - 2 && !tested_map; ++x) {
						CliffPiece const * cp = nullptr;
						int ox = 0, oy = 0;
						if (!whole_cliff_at(orig, x, y, cp, ox, oy)) continue;
						if (cp->SetNumber != wcs->Number || ox != x || oy != y) continue;
						int const s = cp->Slot;
						int step_dx = 0, step_dy = 0;
						if (pass == 0) {
							if (cp->Joiner) continue;
							if (s >= 4 && s <= 7) { step_dx = 1; step_dy = 0; }
							else if (s >= 14 && s <= 17) { step_dx = 0; step_dy = 1; }
							else continue;
						} else if (pass == 1) {
							if (cp->Joiner || s >= 22) continue;
						} else {
							if (!cp->Joiner) continue;
						}

						Land work = orig;
						std::vector<Place> rim_way;
						std::vector<int> orig_heights;
						if (pass == 0) {
							int cx = ox, cy = oy;
							for (int k = 0; k < 2; ++k) {
								CliffPiece const * kcp = nullptr;
								int kox = 0, koy = 0;
								if (!whole_cliff_at(work, cx, cy, kcp, kox, koy)) break;
								if (kcp->SetNumber != wcs->Number || kcp->Joiner || kcp->HighNeighbors != cp->HighNeighbors) break;
								Plan const cl = Clear_Cliff(work, base, eb, {kox, koy});
								if (!cl.Can()) break;
								work.Apply(cl.Cells);
								int const span = (step_dx != 0) ? kcp->Width : kcp->Height;
								for (int t = 0; t < span; ++t) {
									Place rp{kox + step_dx * t, koy + step_dy * t};
									rim_way.push_back(rp);
									orig_heights.push_back(orig.Get(rp.X, rp.Y)->Height);
								}
								cx = kox + step_dx * span;
								cy = koy + step_dy * span;
							}
						} else {
							Plan const cl = Clear_Cliff(work, base, eb, {ox, oy});
							if (!cl.Can()) continue;
							work.Apply(cl.Cells);
							for (int py = 0; py < cp->Height; ++py) {
								for (int px = 0; px < cp->Width; ++px) {
									int const sub = py * cp->Width + px;
									bool const use_sub = (cp->HighMask != 0) ? (((cp->HighMask >> sub) & 1u) != 0) : (sub == 0);
									if (!use_sub) continue;
									Place rp{ox + px, oy + py};
									rim_way.push_back(rp);
									orig_heights.push_back(orig.Get(rp.X, rp.Y)->Height);
								}
							}
						}
						if (rim_way.empty()) continue;

						int const bx0 = rim_way.front().X - 3, by0 = rim_way.front().Y - 3;
						int const bx1 = rim_way.back().X + 3, by1 = rim_way.back().Y + 3;
						if (Count_Unwalled_Jumps(orig, base, eb, bx0, by0, bx1, by1) != 0) continue;

						Plan const replanned = Cliff(work, base, eb, 2, rim_way);
						if (!replanned.Can()) continue;

						++wcliff_maps_tested;
						tested_map = true;
						Check_Fmt(work.Apply(replanned.Cells), "apply replanned WaterCliffs on " + mpath.filename().string());
						int const jumps = Count_Unwalled_Jumps(work, base, eb, bx0, by0, bx1, by1);
						int const torn = Count_Torn_Placed_Tiles(work, base, replanned.Cells.Edits);

						bool match_ok = (jumps == 0 && torn == 0);
						for (std::size_t i = 0; i < rim_way.size() && match_ok; ++i) {
							MapLand::Cell const * nc = work.Get(rim_way[i].X, rim_way[i].Y);
							CliffPiece const * ncp = nc ? eb.Cliff_Of(nc->Tile) : nullptr;
							if (ncp == nullptr || ncp->SetNumber != wcs->Number
								|| !ncp->WaterFoot
								|| (pass == 0 && ncp->HighNeighbors != cp->HighNeighbors)
								|| nc->Height != orig_heights[i]) {
								match_ok = false;
							}
						}
						if (!match_ok) {
							std::fprintf(stderr, "  [WaterCliffs %s] jumps=%d torn=%d rim_way=%zu orig_hn=0x%x\n",
								mpath.filename().string().c_str(), jumps, torn, rim_way.size(), cp->HighNeighbors);
							for (std::size_t i = 0; i < rim_way.size(); ++i) {
								MapLand::Cell const * nc = work.Get(rim_way[i].X, rim_way[i].Y);
								CliffPiece const * ncp = nc ? eb.Cliff_Of(nc->Tile) : nullptr;
								std::fprintf(stderr, "    (%d,%d) tile=%d sub=%d h=%d (want h=%d) set=%d slot=%d hn=0x%x wf=%d\n",
									rim_way[i].X, rim_way[i].Y, nc ? nc->Tile : -1, nc ? nc->SubTile : -1, nc ? nc->Height : -1,
									orig_heights[i], ncp ? ncp->SetNumber : -1, ncp ? ncp->Slot : -1, ncp ? ncp->HighNeighbors : 0, ncp ? (ncp->WaterFoot ? 1 : 0) : -1);
							}
						}
						if (match_ok) ++wcliff_maps_passed;
						Check_Fmt(match_ok, "WaterCliffs round-trip matches stock on " + mpath.filename().string());
					}
				}
			}

			// Also test clearing & re-planning WCliff24..27 joiners directly when present on stock maps!
			if (wcliff_joiners_tested < 10) {
				for (int y = 4; y < ext_n - 4 && wcliff_joiners_tested < 10; ++y) {
					for (int x = 4; x < ext_n - 4 && wcliff_joiners_tested < 10; ++x) {
						CliffPiece const * cp = nullptr;
						int ox = 0, oy = 0;
						if (!whole_cliff_at(orig, x, y, cp, ox, oy)) continue;
						if (cp->SetNumber != wcs->Number || !cp->Joiner || ox != x || oy != y) continue;
						if (cp->Slot < 23 || cp->Slot > 26) continue;
						Land work = orig;
						Plan const cl = Clear_Cliff(work, base, eb, {ox, oy});
						if (!cl.Can()) continue;
						work.Apply(cl.Cells);
						Plan const rep = Cliff(work, base, eb, 2, {{ox, oy}});
						if (rep.Can() && work.Apply(rep.Cells)) {
							CliffPiece const * ncp = eb.Cliff_Of(work.Get(ox, oy)->Tile);
							if (ncp != nullptr && ncp->SetNumber == wcs->Number && ncp->Joiner) {
								++wcliff_joiners_tested;
							}
						}
					}
				}
			}
		}

		// ---- 5c. ShorePieces stretch round-trip ----
		if (shs != nullptr) {
			bool tested_map = false;
			auto whole_shore_at = [&](Land const & l, int x, int y, ShorePiece const *& out_sp, int & ox, int & oy) -> bool {
				MapLand::Cell const * c = l.Get(x, y);
				if (!c || !c->Present) return false;
				out_sp = eb.Shore_Of(c->Tile);
				if (!out_sp || out_sp->SetNumber != shs->Number || out_sp->Slot >= 40) return false;
				ox = x - (c->SubTile % out_sp->Width);
				oy = y - (c->SubTile / out_sp->Width);
				for (int py = 0; py < out_sp->Height; ++py) {
					for (int px = 0; px < out_sp->Width; ++px) {
						int const sub = py * out_sp->Width + px;
						if (((out_sp->PresentMask >> sub) & 1u) == 0) continue;
						MapLand::Cell const * sc = l.Get(ox + px, oy + py);
						if (!sc || !sc->Present || sc->Tile != out_sp->Tile || sc->SubTile != sub) return false;
					}
				}
				return true;
			};

			for (int y = 4; y < ext_n - 4 && !tested_map; ++y) {
				for (int x = 4; x < ext_n - 4 && !tested_map; ++x) {
					ShorePiece const * sp = nullptr;
					int ox = 0, oy = 0;
					if (!whole_shore_at(orig, x, y, sp, ox, oy)) continue;
					if (ox != x || oy != y || sp->Pass != 1) continue;
					int const s = sp->Slot;
					if (s >= 32 || (s % 8) >= 4) continue; // straight shore piece!
					int const dir_idx = s / 8;
					int const step_dx = (dir_idx == 0 || dir_idx == 2) ? 1 : 0;
					int const step_dy = (dir_idx == 1 || dir_idx == 3) ? 1 : 0;

					Land work = orig;
					std::vector<Place> coast_way;
					std::vector<Place> cleared_cells;
					int cx = ox, cy = oy;
					for (int k = 0; k < 2; ++k) {
						ShorePiece const * ksp = nullptr;
						int kox = 0, koy = 0;
						if (!whole_shore_at(work, cx, cy, ksp, kox, koy)) break;
						if (ksp->WaterNeighbors != sp->WaterNeighbors) break;
						Plan const cl = Clear_Shore(work, base, eb, {kox, koy});
						if (!cl.Can()) break;
						work.Apply(cl.Cells);
						for (auto const & e : cl.Cells.Edits) cleared_cells.push_back({e.X, e.Y});
						int const span = (step_dx != 0) ? ksp->Width : ksp->Height;
						for (int t = 0; t < span; ++t) {
							// Water-adjacent contour cell (the cell whose AnchorDX/AnchorDY produces (kox, koy)).
							Place cp_cell{kox - ksp->AnchorDX + step_dx * t, koy - ksp->AnchorDY + step_dy * t};
							coast_way.push_back(cp_cell);
						}
						cx = kox + step_dx * span;
						cy = koy + step_dy * span;
					}
					if (coast_way.empty()) continue;

					int const bx0 = coast_way.front().X - 3, by0 = coast_way.front().Y - 3;
					int const bx1 = coast_way.back().X + 3, by1 = coast_way.back().Y + 3;
					if (Count_Raw_Water_Land_Seams(orig, base, eb, bx0, by0, bx1, by1) != 0) continue;

					Plan const replanned = Shore(work, base, eb, 0, coast_way);
					if (!replanned.Can()) continue;

					++shore_maps_tested;
					tested_map = true;
					Check_Fmt(work.Apply(replanned.Cells), "apply replanned ShorePieces on " + mpath.filename().string());
					int const seams = Count_Raw_Water_Land_Seams(work, base, eb, bx0, by0, bx1, by1);
					int const torn = Count_Torn_Placed_Tiles(work, base, replanned.Cells.Edits);

					bool match_ok = (seams == 0 && torn == 0);
					for (Place const & cc : coast_way) {
						MapLand::Cell const * nc = work.Get(cc.X, cc.Y);
						ShorePiece const * nsp = nc ? eb.Shore_Of(nc->Tile) : nullptr;
						// Accept exact straight orientation OR a Pass-2 inner corner whose water mask includes the straight side
						// (when stock map had real WaterSet on two adjacent sides of the cell).
						bool const orient_ok = (nsp != nullptr && nsp->SetNumber == shs->Number
							&& (nsp->WaterNeighbors == sp->WaterNeighbors
								|| (nsp->Pass == 2 && (nsp->WaterNeighbors & sp->WaterNeighbors) == sp->WaterNeighbors)));
						if (!orient_ok) {
							match_ok = false;
						}
					}
					if (!match_ok) {
						std::fprintf(stderr, "  [ShorePieces %s] seams=%d torn=%d coast_way=%zu orig_wn=0x%x\n",
							mpath.filename().string().c_str(), seams, torn, coast_way.size(), sp->WaterNeighbors);
						for (Place const & cc : coast_way) {
							MapLand::Cell const * nc = work.Get(cc.X, cc.Y);
							ShorePiece const * nsp = nc ? eb.Shore_Of(nc->Tile) : nullptr;
							std::fprintf(stderr, "    (%d,%d) tile=%d sub=%d slot=%d wn=0x%x\n",
								cc.X, cc.Y, nc ? nc->Tile : -1, nc ? nc->SubTile : -1, nsp ? nsp->Slot : -1, nsp ? nsp->WaterNeighbors : 0);
						}
					}
					if (match_ok) ++shore_maps_passed;
					Check_Fmt(match_ok, "ShorePieces round-trip matches stock on " + mpath.filename().string());
				}
			}
		}

		// ---- 5d. Snow IceShoreSet round-trip ----
		if (iss != nullptr) {
			bool tested_map = false;
			for (int y = 4; y < ext_n - 4 && !tested_map; ++y) {
				for (int x = 4; x < ext_n - 4 && !tested_map; ++x) {
					MapLand::Cell const * c = orig.Get(x, y);
					if (!c || !c->Present) continue;
					ShorePiece const * sp = eb.Shore_Of(c->Tile);
					if (!sp || sp->SetNumber != iss->Number || sp->Slot <= 0) continue;
					// Clear this ice shore cell and replan with Ice shore (id 4).
					Land work = orig;
					Plan const cl = Clear_Shore(work, base, eb, {x, y});
					if (!cl.Can()) continue;
					work.Apply(cl.Cells);
					Plan const rep = Shore(work, base, eb, 4, {{x, y}});
					if (!rep.Can()) continue;
					++ice_maps_tested;
					tested_map = true;
					Check_Fmt(work.Apply(rep.Cells), "apply replanned IceShore on " + mpath.filename().string());
					Check_Fmt(work.Get(x, y)->Tile == c->Tile, "IceShore slot matches stock IceSetLut on " + mpath.filename().string());
					if (work.Get(x, y)->Tile == c->Tile) ++ice_maps_passed;
				}
			}
		}
	}

	std::printf("Corpus summary: %d maps | CliffSet %d/%d | WaterCliffs %d/%d (joiners %d) | ShorePieces %d/%d | IceShore %d/%d\n",
		maps_loaded, cliff_maps_passed, cliff_maps_tested,
		wcliff_maps_passed, wcliff_maps_tested, wcliff_joiners_tested,
		shore_maps_passed, shore_maps_tested,
		ice_maps_passed, ice_maps_tested);

	Check(maps_loaded == 100, "loaded all 100 stock corpus maps");
	Check(cliff_maps_tested >= 95 && cliff_maps_passed == cliff_maps_tested, "CliffSet corpus round-trip passes across stock maps");
	Check(wcliff_maps_tested >= 60 && wcliff_maps_passed == wcliff_maps_tested, "WaterCliffs corpus round-trip passes across stock maps");
	Check(wcliff_joiners_tested >= 3, "WaterCliffs WCliff24..27 joiners round-tripped on stock maps");
	Check(shore_maps_tested >= 85 && shore_maps_passed == shore_maps_tested, "ShorePieces corpus round-trip passes across stock maps");
	Check(ice_maps_tested >= 15 && ice_maps_passed == ice_maps_tested, "Snow IceShoreSet corpus round-trip passes across stock snow maps");
}

// ---------------------------------------------------------------------------
// Test 6: Performance benchmark (< 2 ms per mouse move on a 200x200 map)
// ---------------------------------------------------------------------------

void Test_Timing_200x200(LandPlan::Book const & tem, Book const & teb)
{
	Land land;
	Check(land.Create(200, 200, "TEMPERATE", 0, 2), "create 200x200 map");

	constexpr int ITERS = 40;
	std::vector<double> cliff_ms, shore_ms;
	cliff_ms.reserve(ITERS);
	shore_ms.reserve(ITERS);

	for (int i = 0; i < ITERS; ++i) {
		int const cx = 160 + (i % 20);
		int const cy = 160 + (i / 20) * 5;
		std::vector<Place> const ring = {{cx, cy}, {cx + 16, cy}, {cx + 16, cy + 16}, {cx, cy + 16}};
		CliffOptions copts; copts.CloseRing = true; copts.Variant = i;
		auto const t0 = std::chrono::steady_clock::now();
		Plan const cp = Cliff(land, tem, teb, 0, ring, copts);
		auto const t1 = std::chrono::steady_clock::now();
		Check(cp.Can(), "bench cliff ring succeeds");
		cliff_ms.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());

		ShoreOptions sopts; sopts.CloseRing = true; sopts.Variant = i;
		auto const s0 = std::chrono::steady_clock::now();
		Plan const sp = Shore(land, tem, teb, 0, ring, sopts);
		auto const s1 = std::chrono::steady_clock::now();
		Check(sp.Can(), "bench shore ring succeeds");
		shore_ms.push_back(std::chrono::duration<double, std::milli>(s1 - s0).count());
	}

	auto summarize = [](std::vector<double> & v, double & avg, double & p95) {
		std::sort(v.begin(), v.end());
		double sum = 0;
		for (double x : v) sum += x;
		avg = sum / static_cast<double>(v.size());
		p95 = v[static_cast<std::size_t>(v.size() * 95 / 100)];
	};
	double c_avg = 0, c_p95 = 0, s_avg = 0, s_p95 = 0;
	summarize(cliff_ms, c_avg, c_p95);
	summarize(shore_ms, s_avg, s_p95);
	std::printf("Timing 200x200 (16x16 closed ring): Cliff avg=%.3f ms p95=%.3f ms | Shore avg=%.3f ms p95=%.3f ms\n",
		c_avg, c_p95, s_avg, s_p95);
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
	Check(c_avg < budget_ms && c_p95 < budget_ms, "Cliff < budget per mouse move on 200x200 map");
	Check(s_avg < budget_ms && s_p95 < budget_ms, "Shore < budget per mouse move on 200x200 map");
#endif
}

} // namespace

int main()
{
	fs::path const land_dir = Find_Land_Dir();
	if (land_dir.empty()) {
		std::printf("real theatre JSONs not present; skipping real-file checks\n");
		return 0;
	}

	std::map<std::string, LandPlan::Book> base_books;
	std::map<std::string, Book> edge_books;

	Test_Edge_Book_And_Theatres(land_dir, base_books, edge_books);
	Test_Closed_Rings(base_books, edge_books);
	Test_Open_Ends_And_Clear(base_books["TEMPERATE"], edge_books["TEMPERATE"]);
	Test_Standing_Rules(base_books["TEMPERATE"], edge_books["TEMPERATE"]);

	fs::path const corpus_dir = Find_Corpus_Dir();
	if (!corpus_dir.empty()) {
		Test_Corpus_Roundtrip(corpus_dir, base_books, edge_books);
	} else {
		std::printf("corpus directory not found; skipping corpus roundtrip\n");
	}

	Test_Timing_200x200(base_books["TEMPERATE"], edge_books["TEMPERATE"]);

	if (Failed > 0) {
		std::fprintf(stderr, "brushedgestest: %d/%d check(s) FAILED\n", Failed, Checks);
		return 1;
	}
	std::printf("brushedgestest: all %d checks passed\n", Checks);
	return 0;
}
