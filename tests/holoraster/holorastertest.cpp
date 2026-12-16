/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holoraster.h"

#include <cstdio>
#include <cstring>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

using HoloRaster::PathType;
using HoloRaster::TerritoryType;

static int const W = 360;
static int const H = 180;

static int At(std::vector<uint16_t> const & ids, double lat, double lon)
{
	int u = (int)std::floor((lon / 360.0 + 0.5) * W);
	int v = (int)std::floor((lat / 180.0 + 0.5) * H);
	return(ids[(size_t)v * W + u]);
}


static void Test_Square(void)
{
	std::vector<TerritoryType> t(3);
	t[1].Rings.push_back({10, 20, 10, 30, 20, 30, 20, 20});
	std::vector<uint16_t> ids = HoloRaster::Build_Ids(t, W, H);
	CHECK(At(ids, 15.0, 25.0) == 2);
	CHECK(At(ids, 10.5, 20.5) == 2);
	CHECK(At(ids, 19.5, 29.5) == 2);
	CHECK(At(ids, 9.5, 25.0) == 0);
	CHECK(At(ids, 15.0, 30.5) == 0);
	size_t filled = 0;
	for (uint16_t v : ids) filled += v != 0;
	CHECK(filled == 100);
	// Row 0 is the south pole.
	CHECK(ids[(size_t)(90 + 15) * W + 180 + 25] == 2);
}


// A ring reaching the date line is clamped to the raster's edge, as buildIds does.
static void Test_Date_Line(void)
{
	std::vector<TerritoryType> t(1);
	t[0].Rings.push_back({60, 170, 60, 185, 65, 185, 65, 170});
	std::vector<uint16_t> ids = HoloRaster::Build_Ids(t, W, H);
	CHECK(At(ids, 62.0, 179.5) == 1);
	CHECK(At(ids, 62.0, 171.0) == 1);
	CHECK(At(ids, 62.0, -179.5) == 0);
}


// Two holes in one territory: even-odd leaves them empty; an island inside a hole is filled.
static void Test_Holes(void)
{
	std::vector<TerritoryType> t(1);
	t[0].Rings.push_back({0, 0, 0, 40, 20, 40, 20, 0});
	t[0].Rings.push_back({5, 5, 5, 15, 15, 15, 15, 5});
	t[0].Rings.push_back({5, 25, 5, 35, 15, 35, 15, 25});
	t[0].Rings.push_back({8, 28, 8, 32, 12, 32, 12, 28});
	std::vector<uint16_t> ids = HoloRaster::Build_Ids(t, W, H);
	CHECK(At(ids, 2.0, 2.0) == 1);
	CHECK(At(ids, 10.0, 10.0) == 0);
	CHECK(At(ids, 6.0, 26.0) == 0);
	CHECK(At(ids, 10.0, 30.0) == 1);
	CHECK(At(ids, 10.0, 20.0) == 1);
}


static void Test_Mip(void)
{
	std::vector<uint32_t> src = {
		0x00000000u, 0x04040404u, 0xFF000000u, 0xFF000000u, 0x10101010u,
		0x08080808u, 0x0C0C0C0Cu, 0xFF000000u, 0x01000000u, 0x10101010u,
	};
	int w = 0, h = 0;
	std::vector<uint32_t> dst = HoloRaster::Mip_Box(src, 5, 2, w, h);
	CHECK(w == 2 && h == 1);
	CHECK(dst[0] == 0x06060606u);
	CHECK(dst[1] == 0xC0000000u);
}


static void Test_Simplify(void)
{
	// A line with a 0.01-degree kink keeps two points at 0.12; a 1-degree kink is kept.
	PathType flat = {0, 0, 0.01, 1, 0, 2};
	CHECK(HoloRaster::Simplify(flat, 0.12).size() == 4);
	PathType bent = {0, 0, 1, 1, 0, 2};
	CHECK(HoloRaster::Simplify(bent, 0.12).size() == 6);
	// A ring is closed for the simplification and handed back open.
	PathType ring = {0, 0, 0, 1, 1, 1, 1, 0};
	CHECK(HoloRaster::Simplify_Ring(ring, 0.03).size() == 8);
}


static void Test_Wdt_Map(void)
{
	std::string text =
		"# comment\n"
		"territory NorthAmerica 3 40.5 -98.25\n"
		"ring NorthAmerica 3 30 -100 30 -90 40 -90 40 -100 30 -100\n"
		"ring Asia 29 10 100 10 101 11 101\n"
		"ring Mars 1 0 0 1 1 2 2\n"
		"ring Europe 30 0 0 1 1 2 2\n";
	std::vector<TerritoryType> t;
	CHECK(HoloRaster::Parse_Wdt_Map(text, t) == 2);
	CHECK(t.size() == (size_t)WDT_TOUR_SLOTS);
	CHECK(t[3].Placed && t[3].Lat == 40.5 && t[3].Lon == -98.25);
	CHECK(t[3].Rings.size() == 1 && t[3].Rings[0].size() == 8);
	CHECK(t[2 * 30 + 29].Rings.size() == 1);
	std::vector<uint16_t> ids = HoloRaster::Build_Ids(t, W, H);
	CHECK(At(ids, 35.0, -95.0) == 4);
}


// The theatres after the first three: every token of the table is read, slots run past 255 and
// the raster keeps ids above 255 (Oceania 29 is slot 359, id 360). Rings cut at the date line
// on both sides fill both edges of the raster.
static void Test_World_Map(void)
{
	std::string text;
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		double const lat = -60.0 + part * 10.0;
		char line[160];
		std::snprintf(line, sizeof(line), "territory %s 5 %.1f %.1f\nring %s 5 %.1f -10 %.1f -2 %.1f -2 %.1f -10\n",
			WDT_THEATRES[part].Token, lat + 4.0, -6.0, WDT_THEATRES[part].Token, lat, lat, lat + 8.0, lat + 8.0);
		text += line;
	}
	text += "ring Oceania 29 -20 175 -20 180 -10 180 -10 175\n";
	text += "ring Oceania 29 -20 -180 -20 -178 -10 -178 -10 -180\n";
	text += "ring oceania 28 0 0 0 1 1 1\n";
	std::vector<TerritoryType> t;
	CHECK(HoloRaster::Parse_Wdt_Map(text, t) == WDT_TOUR_CONTINENTS + 2);
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		TerritoryType const & one = t[(size_t)part * 30 + 5];
		CHECK(one.Placed && one.Rings.size() == 1 && std::fabs(one.Lat - (-56.0 + part * 10.0)) < 1e-9);
	}
	CHECK(t[359].Rings.size() == 2);
	CHECK(t[358].Rings.size() == 1);
	std::vector<uint16_t> ids = HoloRaster::Build_Ids(t, W, H);
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		CHECK(At(ids, -56.0 + part * 10.0, -6.0) == part * 30 + 5 + 1);
	}
	CHECK(At(ids, -15.0, 179.5) == 360);
	CHECK(At(ids, -15.0, -179.5) == 360);
	CHECK(At(ids, -15.0, 170.0) == 0);
}


static void Put(std::vector<uint8_t> & b, void const * p, size_t n)
{
	b.insert(b.end(), (uint8_t const *)p, (uint8_t const *)p + n);
}


static void Put_Item(std::vector<uint8_t> & b, std::vector<float> const & pts)
{
	uint32_t count = (uint32_t)(pts.size() / 2);
	float box[4] = {0, 0, 0, 0};
	Put(b, &count, 4);
	Put(b, box, 16);
	Put(b, pts.data(), pts.size() * 4);
}


// Two levels: only the coarsest is read; tiny land rings and lines of other inks are dropped.
static void Test_Earth_Vec(void)
{
	std::vector<uint8_t> b = {'E', 'V', 'E', 'C'};
	uint32_t version = 1, lods = 2, layers = 2, one = 1, two = 2;
	float tol[2] = {0.01f, 0.1f};
	Put(b, &version, 4);
	Put(b, &lods, 4);
	Put(b, tol, 8);
	// Level 0: one land layer with one ring that must not be read.
	Put(b, &one, 4);
	uint8_t land[4] = {0, 255, 0, 0};
	Put(b, land, 4);
	Put(b, &one, 4);
	Put_Item(b, {0, 0, 0, 50, 50, 50, 50, 0});
	// Level 1: land (a big ring and a tiny one), then lines of ink 112.
	Put(b, &layers, 4);
	Put(b, land, 4);
	Put(b, &two, 4);
	Put_Item(b, {-80, -180, -80, 180, -90, 180, -90, -180});
	Put_Item(b, {1, 1, 1, 1.1f, 1.1f, 1.1f, 1.1f, 1});
	uint8_t lines[4] = {1, 112, 0, 0};
	Put(b, lines, 4);
	Put(b, &one, 4);
	Put_Item(b, {10, 10, 10, 20});

	HoloRaster::EarthType earth;
	CHECK(HoloRaster::Parse_Earth_Vec(b.data(), b.size(), earth));
	CHECK(earth.Land.size() == 1 && earth.Land[0].size() == 8 && earth.Land[0][1] == -180.0);
	CHECK(earth.Lines.size() == 1 && earth.Lines[0].size() == 4);
	// A cut file fails cleanly.
	CHECK(!HoloRaster::Parse_Earth_Vec(b.data(), b.size() - 3, earth));
}


int main(void)
{
	Test_Square();
	Test_Date_Line();
	Test_Holes();
	Test_Mip();
	Test_Simplify();
	Test_Wdt_Map();
	Test_World_Map();
	Test_Earth_Vec();
	if (Failures != 0) {
		std::printf("%d failure(s)\n", Failures);
		return(1);
	}
	std::printf("holoraster: all passed\n");
	return(0);
}
