// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbook.h"

#include "halfcliff.h"
#include "rampcorners.h"
#include "tiledigest.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace LandPlan;

namespace {

int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++Failed;
	}
}

void Put_U32(std::vector<unsigned char> & out, std::size_t at, std::uint32_t v)
{
	out[at + 0] = static_cast<unsigned char>(v & 0xFFu);
	out[at + 1] = static_cast<unsigned char>((v >> 8) & 0xFFu);
	out[at + 2] = static_cast<unsigned char>((v >> 16) & 0xFFu);
	out[at + 3] = static_cast<unsigned char>((v >> 24) & 0xFFu);
}

struct SubSpec {
	bool Present = false;
	unsigned char Height = 0;
	unsigned char Land = 0;
	signed char Ramp = 0;
};

std::vector<unsigned char> Make_Tmp(int w, int h, std::vector<SubSpec> const & subs)
{
	std::size_t const n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
	std::size_t const header_end = 16 + n * 4;
	std::vector<unsigned char> buf(header_end, 0);
	Put_U32(buf, 0, static_cast<std::uint32_t>(w));
	Put_U32(buf, 4, static_cast<std::uint32_t>(h));
	Put_U32(buf, 8, 48);
	Put_U32(buf, 12, 24);
	for (std::size_t i = 0; i < n && i < subs.size(); ++i) {
		if (!subs[i].Present) continue;
		std::size_t const off = buf.size();
		Put_U32(buf, 16 + i * 4, static_cast<std::uint32_t>(off));
		buf.resize(off + 52, 0);
		buf[off + TileDigest::RECORD_HEIGHT] = subs[i].Height;
		buf[off + TileDigest::RECORD_LAND] = subs[i].Land;
		buf[off + TileDigest::RECORD_RAMP] = static_cast<unsigned char>(subs[i].Ramp);
	}
	return buf;
}

void Test_Read_Shape_Valid()
{
	// 2x2 with one empty hole and varied heights/lands/ramps.
	auto const tmp = Make_Tmp(2, 2, {
		{true, 4, 15, 0},
		{false, 0, 0, 0},
		{true, 2, 11, 4},
		{true, 0, 9, 0},
	});
	TileShape s;
	Check(Read_Shape(tmp, s), "valid 2x2 reads");
	Check(s.Exists() && s.Width == 2 && s.Height == 2 && s.Subs.size() == 4, "2x2 dimensions");
	Check(s.At(0, 0)->Present && s.At(0, 0)->Height == 4 && s.At(0, 0)->Kind == Ground::ROCK && s.At(0, 0)->Ramp == 0, "sub (0,0)");
	Check(!s.At(1, 0)->Present, "sub (1,0) hole");
	Check(s.At(0, 1)->Present && s.At(0, 1)->Height == 2 && s.At(0, 1)->Kind == Ground::ROAD && s.At(0, 1)->Ramp == 4, "sub (0,1)");
	Check(s.At(1, 1)->Present && s.At(1, 1)->Height == 0 && s.At(1, 1)->Kind == Ground::WATER && s.At(1, 1)->Ramp == 0, "sub (1,1)");
	Check(s.At(-1, 0) == nullptr && s.At(2, 0) == nullptr && s.At(0, 2) == nullptr, "At bounds");

	// All 16 land bytes and all 21 ramps.
	Ground const expected_land[16] = {
		Ground::CLEAR, Ground::ICE, Ground::ICE, Ground::ICE, Ground::ICE,
		Ground::TUNNEL, Ground::RAIL, Ground::ROCK, Ground::ROCK,
		Ground::WATER, Ground::BEACH, Ground::ROAD, Ground::ROAD,
		Ground::CLEAR, Ground::ROUGH, Ground::ROCK
	};
	for (int land = 0; land < 16; ++land) {
		auto const t = Make_Tmp(1, 1, {{true, static_cast<unsigned char>(land), static_cast<unsigned char>(land), 0}});
		TileShape out;
		Check(Read_Shape(t, out) && out.Subs[0].Kind == expected_land[land], "land byte mapping");
	}
	for (int ramp = 0; ramp < RampCorners::COUNT; ++ramp) {
		auto const t = Make_Tmp(1, 1, {{true, 0, 13, static_cast<signed char>(ramp)}});
		TileShape out;
		Check(Read_Shape(t, out) && out.Subs[0].Ramp == ramp, "ramp value mapping");
	}
}

void Test_Read_Shape_Broken()
{
	auto expect_fail = [](std::span<unsigned char const> bytes, char const * label) {
		TileShape out;
		out.Width = 1;
		out.Height = 1;
		out.Subs.push_back(SubShape{true, 3, Ground::ROCK, 2});
		bool const ok = Read_Shape(bytes, out);
		Check(!ok && !out.Exists() && out.Subs.empty(), label);
	};

	// Empty and short headers.
	std::vector<unsigned char> empty;
	expect_fail(empty, "empty span fails");
	std::vector<unsigned char> short15(15, 0);
	expect_fail(short15, "15-byte header fails");

	// Zero dimensions.
	std::vector<unsigned char> zero_w(64, 0);
	Put_U32(zero_w, 0, 0); Put_U32(zero_w, 4, 1);
	expect_fail(zero_w, "zero width fails");
	Put_U32(zero_w, 0, 1); Put_U32(zero_w, 4, 0);
	expect_fail(zero_w, "zero height fails");

	// Huge / overflowing dimensions.
	std::vector<unsigned char> huge(64, 0);
	Put_U32(huge, 0, 65536); Put_U32(huge, 4, 65536);
	expect_fail(huge, "overflow w*h fails");
	Put_U32(huge, 0, 33); Put_U32(huge, 4, 33);
	expect_fail(huge, "w*h > 1024 fails");

	// Truncated offset table.
	std::vector<unsigned char> trunc_off(24, 0);
	Put_U32(trunc_off, 0, 2); Put_U32(trunc_off, 4, 2);
	expect_fail(trunc_off, "truncated offset table fails");

	// Offset pointing inside header.
	auto bad_off_in = Make_Tmp(1, 1, {{true, 0, 0, 0}});
	Put_U32(bad_off_in, 16, 12);
	expect_fail(bad_off_in, "offset inside header fails");

	// Offset past EOF and near uint32 max.
	auto bad_off_eof = Make_Tmp(1, 1, {{true, 0, 0, 0}});
	Put_U32(bad_off_eof, 16, 0xFFFFFFF0u);
	expect_fail(bad_off_eof, "offset overflow fails");
	Put_U32(bad_off_eof, 16, static_cast<std::uint32_t>(bad_off_eof.size()));
	expect_fail(bad_off_eof, "offset at EOF fails");

	// Truncated record (only 42 bytes after offset, missing RampType at +42).
	auto trunc_rec = Make_Tmp(1, 1, {{true, 0, 0, 0}});
	trunc_rec.resize(20 + 42);
	expect_fail(trunc_rec, "truncated record fails");

	// Invalid land byte (>= 16) and invalid ramp (< 0 or >= 21).
	auto bad_land = Make_Tmp(1, 1, {{true, 0, 16, 0}});
	expect_fail(bad_land, "land >= 16 fails");
	auto bad_ramp_hi = Make_Tmp(1, 1, {{true, 0, 0, 21}});
	expect_fail(bad_ramp_hi, "ramp >= 21 fails");
	auto bad_ramp_lo = Make_Tmp(1, 1, {{true, 0, 0, -1}});
	expect_fail(bad_ramp_lo, "negative ramp fails");

	// All empty subtiles.
	auto all_empty = Make_Tmp(2, 2, {});
	expect_fail(all_empty, "all-zero offsets fails");
}

void Test_Read_Book()
{
	std::string const control =
		"; test theatre\n"
		"[General]\n"
		"ClearTile = 0\n"
		"RampBase = 1\n"
		"SandTile = 2\n"
		"HalfCliffSet = 100\n"
		"HalfCliffRamps = 101\n"
		"NarrowBridgeSet = 102\n"
		"BridgeTopLeft1 = 1\n"
		"TreeFudge = 0\n"
		"ArchBridgeShare = 65\n"
		"\n"
		"[TileSet0000]\n"
		"SetName=Clear\n"
		"FileName=clear\n"
		"TilesInSet=1\n"
		"\n"
		"[TileSet0001]\n"
		"SetName=Ramps\n"
		"FileName=slope\n"
		"TilesInSet=4\n"
		"\n"
		"[TileSet0002]\n"
		"SetName=Sand\n"
		"FileName=sand\n"
		"TilesInSet=1\n"
		"AllowToPlace=no\n"
		"\n"
		"[TileSet0100]\n"
		"SetName=Half Cliffs\n"
		"FileName=hcliff\n"
		"TilesInSet=2\n"
		"\n"
		"[TileSet0101]\n"
		"SetName=Half Ramps\n"
		"FileName=hramp\n"
		"TilesInSet=2\n"
		"\n"
		"[TileSet0103]\n"
		"SetName=Wide Roads\n"
		"FileName=wroad\n"
		"TilesInSet=1\n";

	std::string const latgen =
		"[TESTTH]\n"
		"FirstSet=10\n"
		"FirstTile=50\n"
		"0=SandLat\n"
		"1=SandSlopes\n"
		"\n"
		"[SandLat]\n"
		"SetName=Sand LAT\n"
		"Plain=2\n"
		"Base=0\n"
		"\n"
		"[SandSlopes]\n"
		"SetName=Sand Slopes\n"
		"Plain=2\n"
		"Slopes=yes\n";

	std::map<std::string, std::vector<unsigned char>> files;
	files["clear01.tem"] = Make_Tmp(1, 1, {{true, 0, 13, 0}});
	files["slope01.pnw"] = Make_Tmp(1, 1, {{true, 0, 13, 1}});
	files["slope02.pnw"] = Make_Tmp(1, 1, {{true, 0, 13, 2}});
	files["slope03.pnw"] = Make_Tmp(1, 1, {{true, 0, 13, 3}});
	files["slope04.pnw"] = Make_Tmp(1, 1, {{true, 0, 13, 4}});
	files["sand01.tem"] = Make_Tmp(1, 1, {{true, 0, 14, 0}});
	files["hcliff01.pnw"] = Make_Tmp(1, 2, {{true, 2, 15, 0}, {true, 0, 15, 0}});
	files["hramp01.pnw"] = Make_Tmp(2, 2, {{true, 2, 15, 0}, {true, 0, 15, 0}, {true, 1, 13, 3}, {true, 0, 13, 3}});
	files["wroad01.pnw"] = Make_Tmp(2, 2, {{true, 0, 11, 0}, {true, 0, 11, 0}, {true, 0, 11, 0}, {true, 0, 11, 0}});

	auto reader = [&](std::string_view name, std::vector<unsigned char> & out) -> bool {
		std::string lower(name);
		for (char & c : lower) {
			if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
		}
		auto it = files.find(lower);
		if (it == files.end()) return false;
		out = it->second;
		return true;
	};

	TheatreSpec spec{"TESTTH", "PNW", "TEM", "MMT"};
	Book book;
	Check(Read_Book(spec, control, latgen, reader, book), "Read_Book succeeds");
	Check(book.Theatre == "TESTTH", "Theatre name preserved");
	Check(book.Keys.count("TreeFudge") == 0 && book.Keys.count("ArchBridgeShare") == 0, "non-set keys skipped");
	Check(book.Keys.at("ClearTile") == 0 && book.Keys.at("BridgeTopLeft1") == 1, "General keys read");

	// Base suffix fallback works (clear01.tem, sand01.tem).
	Check(book.Shape(0).Exists() && book.Shape(0).Subs[0].Kind == Ground::CLEAR, "ClearTile fallback to BaseSuffix");
	Check(book.Set("RampBase") && book.Set("RampBase")->First == 1 && book.Set("RampBase")->Count == 4, "RampBase set");
	Check(book.Shape(4).Exists() && book.Shape(4).Subs[0].Ramp == 4, "slope04 ramp 4");
	Check(book.Set("SandTile") && !book.Set("SandTile")->Placeable, "AllowToPlace=no");
	Check(book.Set("sandtile") == book.Set("SandTile"), "case-insensitive Set(key)");

	// LATGEN sets at FirstSet=10, FirstTile=50.
	Check(book.Set(10) && book.Set(10)->First == 50 && book.Set(10)->Count == 16, "LATGEN plain set");
	Check(book.Shape(50).Exists() && book.Shape(50).Subs[0].Kind == Ground::ROUGH && book.Shape(50).Subs[0].Ramp == 0, "LATGEN plain shape");
	Check(book.Set(11) && book.Set(11)->First == 66 && book.Set(11)->Count == 4, "LATGEN slope set");
	Check(book.Shape(69).Exists() && book.Shape(69).Subs[0].Kind == Ground::ROUGH && book.Shape(69).Subs[0].Ramp == 4, "LATGEN slope shape");

	// Fixed sets at 1300 / 1340 and further set 103 at 1416.
	Check(book.Set("HalfCliffSet") && book.Set("HalfCliffSet")->First == 1300, "HalfCliffSet fixed tile");
	Check(book.Shape(1300).Exists() && book.Shape(1300).Width == 1 && book.Shape(1300).Height == 2, "HalfCliffSet tile 0");
	Check(!book.Shape(1301).Exists(), "missing tile yields empty shape");
	Check(book.Set("HalfCliffRamps") && book.Set("HalfCliffRamps")->First == 1340, "HalfCliffRamps fixed tile");
	Check(book.Shape(1340).Exists() && book.Shape(1340).At(1, 1)->Ramp == 3, "HalfCliffRamps tile 0");
	Check(book.Set(103) && book.Set(103)->First == 1416 && book.Shape(1416).Exists() && book.Shape(1416).At(0, 0)->Kind == Ground::ROAD, "further set 103");
	Check(!book.Shape(-1).Exists() && !book.Shape(999999).Exists(), "out-of-range Shape returns empty");
}

} // namespace

int main()
{
	Test_Read_Shape_Valid();
	Test_Read_Shape_Broken();
	Test_Read_Book();
	if (Failed > 0) {
		std::fprintf(stderr, "%d checks failed\n", Failed);
		return 1;
	}
	std::printf("landbooktest: all checks passed\n");
	return 0;
}
