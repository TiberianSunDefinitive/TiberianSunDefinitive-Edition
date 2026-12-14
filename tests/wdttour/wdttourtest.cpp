/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "wdttour.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)


static void Test_Theatres(void)
{
	CHECK(WDT_TOUR_CONTINENTS == 3);
	CHECK(WDT_TOUR_SLOTS == 90);

	// Every theatre maps to its own rule-file continent and back.
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		CHECK(WDT_Map_Part(WDT_Part_Map(part)) == part);
	}
	CHECK(WDT_Part_Map(0) == 0);
	CHECK(WDT_Part_Map(1) == 1);
	CHECK(WDT_Part_Map(2) == WDT_ASIA_MAP_ID);

	// The legacy record's map 2 is still Europe; East Asia has its own number.
	CHECK(WDT_Map_Part(2) == 1);
	CHECK(WDT_Map_Part(WDT_ASIA_MAP_ID) == 2);
	CHECK(WDT_ASIA_MAP_ID != 2);
}


static void Test_Territory_Lines(void)
{
	// GDI player.
	CHECK(std::strcmp(WDT_Territory_Line(1, 2), "TerritoryWin") == 0);
	CHECK(std::strcmp(WDT_Territory_Line(2, 2), "TerritoryLose") == 0);
	CHECK(std::strcmp(WDT_Territory_Line(0, 2), "TerritoryDraw") == 0);
	// Nod player.
	CHECK(std::strcmp(WDT_Territory_Line(2, 3), "TerritoryWin") == 0);
	CHECK(std::strcmp(WDT_Territory_Line(1, 3), "TerritoryLose") == 0);
	CHECK(std::strcmp(WDT_Territory_Line(0, 3), "TerritoryDraw") == 0);
}


static void Test_Owner_Lists(void)
{
	// A record written before East Asia holds 60 owners; the last theatre stays unvisited.
	std::string legacy;
	for (int i = 0; i < 60; i++) {
		legacy += (i == 0 ? "" : ",") + std::to_string(i % 3);
	}
	unsigned char all[WDT_TOUR_SLOTS];
	std::memset(all, 255, sizeof(all));
	CHECK(WDT_Parse_Owner_List(legacy.c_str(), all, WDT_TOUR_SLOTS) == 60);
	CHECK(all[0] == 0 && all[1] == 1 && all[2] == 2 && all[59] == 2);
	bool untouched = true;
	for (int i = 60; i < WDT_TOUR_SLOTS; i++) {
		if (all[i] != 255) untouched = false;
	}
	CHECK(untouched);

	// A full record of 90 fills every slot, spaces and the unvisited marker included.
	std::string full;
	for (int i = 0; i < WDT_TOUR_SLOTS; i++) {
		full += (i == 0 ? "" : ", ") + std::string(i >= 60 ? "255" : "1");
	}
	std::memset(all, 0, sizeof(all));
	CHECK(WDT_Parse_Owner_List(full.c_str(), all, WDT_TOUR_SLOTS) == WDT_TOUR_SLOTS);
	CHECK(all[0] == 1 && all[59] == 1 && all[60] == 255 && all[89] == 255);

	// A list longer than the slots stops at the last slot.
	std::string longer = full + ",2,2,2";
	CHECK(WDT_Parse_Owner_List(longer.c_str(), all, WDT_TOUR_SLOTS) == WDT_TOUR_SLOTS);

	CHECK(WDT_Parse_Owner_List("", all, WDT_TOUR_SLOTS) == 0);
	CHECK(WDT_Parse_Owner_List(nullptr, all, WDT_TOUR_SLOTS) == 0);
}


// The screen wraps the view's west edge against the raster's west edge to [-180, 180) and adds the
// distance along the row; East Asia lies more than 180 degrees east of the tour raster's edge.
static double Test_Wrap180(double degrees)
{
	degrees = std::fmod(degrees + 180.0, 360.0);
	if (degrees < 0.0) degrees += 360.0;
	return(degrees - 180.0);
}


static void Test_Grid_Offset(void)
{
	double const raster_left = -125.0;		// the tour raster starts on the Pacific coast
	struct {double ViewLeft; double Along; double Lon;} const cases[] = {
		{100.0, 20.0, 120.0},				// Hubei: 245 degrees east of the edge
		{-130.0, 10.0, -120.0},				// California: 5 degrees east
		{10.0, 5.0, 15.0},					// central Europe: 140 degrees east
		{150.0, 40.0, 190.0},				// a row running past the date line
	};
	for (auto const & c : cases) {
		double offset = Geo_Grid_Offset(Test_Wrap180(c.ViewLeft - raster_left) + c.Along);
		double expect = std::fmod(c.Lon - raster_left + 720.0, 360.0);
		CHECK(std::fabs(offset - expect) < 1e-9);
		CHECK(offset >= 0.0 && offset < 360.0);
	}
	// West of the raster's edge stays off the raster (more than its width away).
	CHECK(Geo_Grid_Offset(Test_Wrap180(-140.0 - raster_left) + 5.0) > 300.0);
}


// The tour map's frame (shellmapsel.cpp): anchor at (1410, 1020) of 3840 x 2160, the map band
// from 330 to 1916, the list from x 2720, the screen margin 160.
static WDTFrameType Test_Frame(double zoom_min)
{
	WDTFrameType frame;
	frame.AnchorY = 1020.0;
	frame.MapTop = 330.0;
	frame.MapBottom = 1916.0;
	frame.HalfW = 1060.0;
	frame.HalfH = 540.0;
	frame.ZoomMin = zoom_min;
	frame.ZoomMax = 3840.0 / 46.0;
	return(frame);
}


// Where the bounds land in design space for the camera given: west, east, north and south edges.
static void Test_Project_Bounds(double latmin, double latmax, double lonmin, double lonmax, double lat, double lon, double zoom, double edges[4])
{
	double const degree = 3.14159265358979323846 / 180.0;
	double zx = zoom * (std::cos(lat * degree) > 0.25 ? std::cos(lat * degree) : 0.25);
	edges[0] = 1410.0 + (lonmin - lon) * zx;
	edges[1] = 1410.0 + (lonmax - lon) * zx;
	edges[2] = 1020.0 - (latmax - lat) * zoom;
	edges[3] = 1020.0 - (latmin - lat) * zoom;
}


static void Test_Frame_Bounds(void)
{
	double const zoom_min = 3840.0 / 320.0;		// ZOOM_MIN, the closest any other view may zoom out
	double const home_min = 3840.0 / 480.0;		// ZOOM_HOME_MIN

	// The three theatres of the staged WDTMAP_V2.TXT: the Pacific coast of North America to Japan.
	double const tour[4] = {8.1843, 71.1653, -124.7346, 145.825};
	double lat = 0.0, lon = 0.0, zoom = 0.0;
	double edges[4];

	// Held at ZOOM_MIN, as the overview was, the west coast runs off the left of the screen.
	WDT_Frame_Bounds(Test_Frame(zoom_min), tour[0], tour[1], tour[2], tour[3], lat, lon, zoom);
	Test_Project_Bounds(tour[0], tour[1], tour[2], tour[3], lat, lon, zoom, edges);
	CHECK(zoom == zoom_min);
	CHECK(edges[0] < 160.0);

	// Allowed further out, every territory fits the frame: right of the margin, left of the list,
	// inside the map band.
	WDT_Frame_Bounds(Test_Frame(home_min), tour[0], tour[1], tour[2], tour[3], lat, lon, zoom);
	Test_Project_Bounds(tour[0], tour[1], tour[2], tour[3], lat, lon, zoom, edges);
	CHECK(zoom < zoom_min && zoom >= home_min);
	CHECK(edges[0] >= 1410.0 - 1060.5 && edges[1] <= 1410.0 + 1060.5);
	CHECK(edges[0] > 160.0 && edges[1] < 2720.0);
	CHECK(edges[2] > 330.0 && edges[3] < 1916.0);
	CHECK(std::fabs(lon - (tour[2] + tour[3]) / 2.0) < 1e-9);

	// Two theatres (the shipped WDTMAP_V2.TXT) frame as before: the plain fit, at the bounds' middle.
	double const two[4] = {22.0605, 71.1035, -120.0146, 46.1426};
	WDT_Frame_Bounds(Test_Frame(home_min), two[0], two[1], two[2], two[3], lat, lon, zoom);
	double const degree = 3.14159265358979323846 / 180.0;
	double const middle = (two[0] + two[1]) / 2.0;
	double const plain = std::fmin(1060.0 / ((two[3] - two[2]) / 2.0 * std::cos(middle * degree)), 540.0 / ((two[1] - two[0]) / 2.0));
	CHECK(std::fabs(zoom - plain) < 1e-9);
	CHECK(std::fabs(lat - middle) < 1e-9);
	CHECK(zoom > zoom_min);
}


// Distance from a point to the closed outline given, in plain degrees.
static double Test_Outline_Distance(std::vector<float> const & outline, double lat, double lon)
{
	double best = 1e9;
	size_t count = outline.size() / 2;
	for (size_t i = 0; i < count; i++) {
		size_t j = (i + 1) % count;
		double ay = outline[i * 2], ax = outline[i * 2 + 1];
		double by = outline[j * 2], bx = outline[j * 2 + 1];
		double dx = bx - ax, dy = by - ay;
		double l2 = dx * dx + dy * dy;
		double t = l2 > 0.0 ? ((lon - ax) * dx + (lat - ay) * dy) / l2 : 0.0;
		t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
		double ex = ax + t * dx - lon, ey = ay + t * dy - lat;
		best = std::fmin(best, std::sqrt(ex * ex + ey * ey));
	}
	return(best);
}


static void Test_Simplify_Ring(void)
{
	// A wobbly circle of 2,000 points, a degree across, as a coast traced on a fine raster.
	std::vector<float> ring;
	for (int i = 0; i < 2000; i++) {
		double a = i * 2.0 * 3.14159265358979323846 / 2000.0;
		double r = 0.5 + 0.004 * std::sin(a * 97.0);
		ring.push_back((float)(40.0 + r * std::sin(a)));
		ring.push_back((float)(-120.0 + r * std::cos(a)));
	}
	std::vector<float> out;
	double const tolerances[] = {0.01, 0.02, 0.04, 0.16};
	size_t previous = ring.size() / 2;
	for (double tolerance : tolerances) {
		size_t kept = WDT_Simplify_Ring(ring.data(), ring.size() / 2, tolerance, out);
		CHECK(kept == out.size() / 2);
		CHECK(kept >= 3 && kept <= previous);
		previous = kept;
		// Every point dropped lies within the tolerance of what is drawn.
		double worst = 0.0;
		for (size_t i = 0; i < ring.size() / 2; i++) {
			worst = std::fmax(worst, Test_Outline_Distance(out, ring[i * 2], ring[i * 2 + 1]));
		}
		CHECK(worst <= tolerance + 1e-6);
		// The first point is always kept, so neighbouring rings that share it still meet there.
		CHECK(out[0] == ring[0] && out[1] == ring[1]);
	}
	CHECK(WDT_Simplify_Ring(ring.data(), ring.size() / 2, 0.02, out) < 400);

	// A sliver thinner than the tolerance still closes on itself with three points.
	float const sliver[] = {10.0f, 10.0f, 10.001f, 10.5f, 10.0f, 11.0f, 9.999f, 10.5f, 10.0f, 10.2f};
	CHECK(WDT_Simplify_Ring(sliver, 5, 0.1, out) == 3);

	// Too few points to simplify, or no tolerance: copied as they are.
	CHECK(WDT_Simplify_Ring(sliver, 3, 0.1, out) == 3);
	CHECK(WDT_Simplify_Ring(ring.data(), ring.size() / 2, 0.0, out) == ring.size() / 2);
}


int main(void)
{
	Test_Theatres();
	Test_Territory_Lines();
	Test_Owner_Lists();
	Test_Grid_Offset();
	Test_Frame_Bounds();
	Test_Simplify_Ring();
	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("wdttour: all checks passed\n");
	return(0);
}
