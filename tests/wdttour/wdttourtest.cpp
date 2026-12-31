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


static void Test_Tour_Setup(void)
{
	WDTTourSetupType fresh = WDT_Stored_Tour_Setup(0, 0, DIFF_NORMAL);
	CHECK(fresh.CycleID == 0 && fresh.Side == 0);
	CHECK(!WDT_Choose_Tour_Setup(fresh, 1, DIFF_NORMAL, false));
	CHECK(!WDT_Choose_Tour_Setup(fresh, 3, DIFF_COUNT, false));
	CHECK(!WDT_Choose_Tour_Setup(fresh, 2, -1, false));
	CHECK(fresh.CycleID == 0 && fresh.Side == 0 && fresh.Difficulty == DIFF_NORMAL);

	for (int side : {2, 3}) {
		for (int level = DIFF_EASY; level <= DIFF_HARD; level++) {
			WDTTourSetupType start = fresh;
			CHECK(WDT_Choose_Tour_Setup(start, side, level, false));
			CHECK(start.CycleID == 1 && start.Side == side && start.Difficulty == level);
			WDTTourSetupType resume = WDT_Stored_Tour_Setup(start.CycleID, start.Side, start.Difficulty);
			int const other_level = (level + 1) % DIFF_COUNT;
			CHECK(!WDT_Choose_Tour_Setup(resume, 5 - side, level, false));
			CHECK(!WDT_Choose_Tour_Setup(resume, side, other_level, false));
			CHECK(!WDT_Choose_Tour_Setup(resume, 0, other_level, true));
			CHECK(resume.CycleID == 1 && resume.Side == side && resume.Difficulty == level);
			CHECK(WDT_Choose_Tour_Setup(resume, 5 - side, other_level, true));
			CHECK(resume.CycleID == 2 && resume.Side == 5 - side && resume.Difficulty == other_level);
		}
	}

	// A pending restart already has its new ID. Legacy records with a valid side resume directly.
	WDTTourSetupType pending = WDT_Stored_Tour_Setup(9, 0, DIFF_EASY);
	CHECK(WDT_Choose_Tour_Setup(pending, 3, DIFF_HARD, false));
	CHECK(pending.CycleID == 9 && pending.Side == 3 && pending.Difficulty == DIFF_HARD);
	CHECK(WDT_Stored_Tour_Setup(9, 4, DIFF_NORMAL).Side == 2);
	CHECK(WDT_Stored_Tour_Setup(9, 5, DIFF_NORMAL).Side == 3);
	CHECK(WDT_Stored_Tour_Setup(-1, 3, DIFF_NORMAL).Side == 0);
	CHECK(WDT_Stored_Tour_Setup(8, 2, 9).Difficulty == DIFF_HARD);
	WDTTourSetupType last = WDT_Stored_Tour_Setup(INT_MAX, 3, DIFF_NORMAL);
	CHECK(!WDT_Choose_Tour_Setup(last, 2, DIFF_HARD, true));
	CHECK(last.CycleID == INT_MAX && last.Side == 3 && last.Difficulty == DIFF_NORMAL);
}


static void Test_Theatres(void)
{
	CHECK(WDT_TOUR_CONTINENTS == 12);
	CHECK(WDT_TOUR_SLOTS == 360);

	// Every theatre maps to its own rule-file continent and back, by its token and by its code, and
	// every token, code and map id is its own.
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		WDTTheatreType const & t = WDT_THEATRES[part];
		CHECK(WDT_Map_Part(WDT_Part_Map(part)) == part);
		CHECK(WDT_Part_Map(part) == (part < 2 ? part : part + 1));
		CHECK(WDT_Token_Part(t.Token) == part);
		CHECK(WDT_Token_Part(t.Code) == part);
		CHECK(std::strlen(t.Code) == 2 && std::strlen(t.Name) <= 18 && std::strlen(t.Upper) == std::strlen(t.Name));
		for (size_t i = 0; t.Name[i] != '\0'; i++) {
			CHECK(t.Upper[i] == ((t.Name[i] >= 'a' && t.Name[i] <= 'z') ? t.Name[i] - 'a' + 'A' : t.Name[i]));
		}
		for (int other = 0; other < part; other++) {
			CHECK(std::strcmp(WDT_THEATRES[other].Token, t.Token) != 0);
			CHECK(std::strcmp(WDT_THEATRES[other].Code, t.Code) != 0);
			CHECK(WDT_THEATRES[other].MapId != t.MapId);
		}
		CHECK(t.MapId != 2);
	}
	CHECK(WDT_Part_Map(0) == 0);
	CHECK(WDT_Part_Map(1) == 1);
	CHECK(WDT_Part_Map(2) == WDT_ASIA_MAP_ID);
	CHECK(WDT_Part_Map(11) == 12);

	// The legacy record's map 2 is still Europe; East Asia has its own number; an unknown number is North America.
	CHECK(WDT_Map_Part(2) == 1);
	CHECK(WDT_Map_Part(WDT_ASIA_MAP_ID) == 2);
	CHECK(WDT_ASIA_MAP_ID != 2);
	CHECK(WDT_Map_Part(13) == 0 && WDT_Map_Part(-1) == 0);

	// The tokens as WDTMAP_V2.TXT and WDTRULES.INI write them, in any case; nothing else matches.
	char const * const tokens[] = {"NorthAmerica", "Europe", "Asia", "Arctic", "LatinAmerica", "NorthAfrica", "Africa", "MiddleEast", "CentralAsia", "Russia", "SouthAsia", "Oceania"};
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) CHECK(WDT_Token_Part(tokens[part]) == part);
	CHECK(WDT_Token_Part("northamerica") == 0 && WDT_Token_Part("OCEANIA") == 11 && WDT_Token_Part("oc") == 11);
	CHECK(WDT_Token_Part("Mars") == -1 && WDT_Token_Part("") == -1 && WDT_Token_Part(nullptr) == -1 && WDT_Token_Part("Asi") == -1 && WDT_Token_Part("Asias") == -1);

	// Slots, tags, file names and the names of territories without compiled names.
	CHECK(WDT_Slot_Theatre(0).MapId == 0 && WDT_Slot_Theatre(89).MapId == 3 && WDT_Slot_Theatre(90).MapId == 4);
	CHECK(WDT_Slot_Theatre(359).MapId == 12 && WDT_Slot_Theatre(360).MapId == 12 && WDT_Slot_Theatre(-5).MapId == 0);
	CHECK(WDT_Slot_Tag(7) == "NA 07" && WDT_Slot_Tag(97) == "AR 07" && WDT_Slot_Tag(359) == "OC 29" && WDT_Slot_Tag(285) == "RU 15");
	CHECK(WDT_Theatre_File_Name(0) == "north_america" && WDT_Theatre_File_Name(1) == "europe" && WDT_Theatre_File_Name(2) == "east_asia");
	CHECK(WDT_Theatre_File_Name(6) == "sub_saharan_africa");
	CHECK(WDT_Fallback_Territory_Name(97) == "Arctic 07" && WDT_Fallback_Territory_Name(359) == "Oceania 29");
	CHECK(WDT_Fallback_Territory_Name(6 * 30 + 29).size() < 40);
	CHECK(std::strcmp(WDT_Theatre(6).Upper, "SUB-SAHARAN AFRICA") == 0 && std::strcmp(WDT_Theatre(99).Code, "OC") == 0);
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

	// A full record fills every slot, spaces and the unvisited marker included.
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

	// A record of today's 90 values loads into the world tour: the nine new theatres stay unvisited.
	std::string ninety;
	for (int i = 0; i < 90; i++) ninety += (i == 0 ? "" : ",") + std::to_string(i % 3);
	std::memset(all, 255, sizeof(all));
	CHECK(WDT_Parse_Owner_List(ninety.c_str(), all, WDT_TOUR_SLOTS) == 90);
	CHECK(all[89] == 2 && all[90] == 255 && all[359] == 255);

	// The world tour's 360 values go out and come back, the last theatre included.
	for (int i = 0; i < WDT_TOUR_SLOTS; i++) all[i] = (unsigned char)(i >= 300 ? 255 : i % 3);
	std::string const written = WDT_Format_Owner_List(all, WDT_TOUR_SLOTS);
	CHECK(written.find(' ') == std::string::npos && written.size() > 512);
	unsigned char back[WDT_TOUR_SLOTS];
	std::memset(back, 7, sizeof(back));
	CHECK(WDT_Parse_Owner_List(written.c_str(), back, WDT_TOUR_SLOTS) == WDT_TOUR_SLOTS);
	CHECK(std::memcmp(all, back, sizeof(all)) == 0);
	CHECK(WDT_Format_Owner_List(all, 3) == "0,1,2");
	CHECK(WDT_Format_Owner_List(nullptr, 3).empty());
}


static void Test_Bench_List(void)
{
	std::vector<int> slots;
	CHECK(!WDT_Parse_Bench_List("all", slots));
	CHECK((int)slots.size() == WDT_TOUR_SLOTS && slots.front() == 0 && slots.back() == 359);
	CHECK(WDT_Parse_Bench_List("f:all", slots) && (int)slots.size() == WDT_TOUR_SLOTS);
	CHECK(!WDT_Parse_Bench_List("new", slots));
	CHECK(slots.size() == 270 && slots.front() == 90 && slots.back() == 359);

	// The old forms: a list, and a list with the fallback seeds.
	CHECK(WDT_Parse_Bench_List("f:3,41", slots) && slots.size() == 2 && slots[0] == 3 && slots[1] == 41);
	CHECK(!WDT_Parse_Bench_List("3, 41 ,300", slots) && slots.size() == 3 && slots[2] == 300);

	// Ranges, theatres by token and by code, in the order given; what names no slot is skipped.
	CHECK(!WDT_Parse_Bench_List("88-91,Oceania,ar", slots));
	CHECK(slots.size() == 4 + 30 + 30);
	CHECK(slots[0] == 88 && slots[3] == 91 && slots[4] == 330 && slots[33] == 359 && slots[34] == 90 && slots[63] == 119);
	CHECK(!WDT_Parse_Bench_List("360,999,-4,Mars,12x,5-,,7", slots) && slots.size() == 1 && slots[0] == 7);
	CHECK(!WDT_Parse_Bench_List("", slots) && slots.empty());

	// At most one tour's worth.
	CHECK(!WDT_Parse_Bench_List("all,all", slots) && (int)slots.size() == WDT_TOUR_SLOTS);
}


static void Test_Launch_Status(void)
{
	// WDTMAP.INI's thresholds count 30 territories: 17 win, 9 lose, 22 and 4 for the Mega lines.
	bool mega = true;
	CHECK(std::strcmp(WDT_Launch_Status(13 * WDT_TOUR_CONTINENTS, 17, 9, 22, 4, mega), "StatusDraw") == 0 && !mega);
	CHECK(std::strcmp(WDT_Launch_Status(17 * WDT_TOUR_CONTINENTS, 17, 9, 22, 4, mega), "StatusWin") == 0 && !mega);
	CHECK(std::strcmp(WDT_Launch_Status(22 * WDT_TOUR_CONTINENTS, 17, 9, 22, 4, mega), "StatusWin") == 0 && mega);
	CHECK(std::strcmp(WDT_Launch_Status(9 * WDT_TOUR_CONTINENTS, 17, 9, 22, 4, mega), "StatusLose") == 0 && !mega);
	CHECK(std::strcmp(WDT_Launch_Status(4 * WDT_TOUR_CONTINENTS, 17, 9, 22, 4, mega), "StatusLose") == 0 && mega);
	CHECK(std::strcmp(WDT_Launch_Status(9 * WDT_TOUR_CONTINENTS + 1, 17, 9, 22, 4, mega), "StatusDraw") == 0);
	CHECK(std::strcmp(WDT_Launch_Status(WDT_TOUR_SLOTS, 17, 9, 22, 4, mega), "StatusWin") == 0 && mega);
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


// A theatre's middle: plain longitudes give their mean; a theatre across the antimeridian is met in its own middle.
static void Test_Mean_Longitude(void)
{
	double const americas[] = {-125.0, -100.0, -65.0};
	CHECK(std::fabs(WDT_Mean_Longitude(americas, 3) - (-96.6666666667)) < 1e-6);
	double const oceania[] = {115.0, 135.0, 150.0, 174.0, 178.0, -179.0, -157.0};
	double const mean = WDT_Mean_Longitude(oceania, 7);
	CHECK(std::fabs(mean - (115.0 + 135.0 + 150.0 + 174.0 + 178.0 + 181.0 + 203.0) / 7.0) < 1e-6);
	double const russia[] = {21.0, 40.0, 60.0, 90.0, 130.0, 160.0, -175.0};
	CHECK(std::fabs(WDT_Mean_Longitude(russia, 7) - (21.0 + 40.0 + 60.0 + 90.0 + 130.0 + 160.0 + 185.0) / 7.0) < 1e-6);
	double const edge[] = {179.0, -179.0};
	CHECK(std::fabs(std::fabs(WDT_Mean_Longitude(edge, 2)) - 180.0) < 1e-6);
	CHECK(WDT_Mean_Longitude(nullptr, 0) == 0.0);
	CHECK(std::fabs(WDT_Unwrap_Longitude(-175.0, 160.0) - 185.0) < 1e-9);
	CHECK(std::fabs(WDT_Unwrap_Longitude(20.0, -175.0) - (-340.0)) < 1e-9);
	CHECK(std::fabs(WDT_Wrap_Longitude(540.0) - (-180.0)) < 1e-9 && std::fabs(WDT_Wrap_Longitude(-190.0) - 170.0) < 1e-9);
	// Every theatre's mark lies on the map.
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		CHECK(WDT_THEATRES[part].MarkLat > -60.0f && WDT_THEATRES[part].MarkLat < 80.0f);
		CHECK(WDT_THEATRES[part].MarkLon >= -180.0f && WDT_THEATRES[part].MarkLon <= 180.0f);
	}
}


int main(void)
{
	Test_Tour_Setup();
	Test_Theatres();
	Test_Territory_Lines();
	Test_Owner_Lists();
	Test_Bench_List();
	Test_Launch_Status();
	Test_Grid_Offset();
	Test_Frame_Bounds();
	Test_Simplify_Ring();
	Test_Mean_Longitude();
	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("wdttour: all checks passed\n");
	return(0);
}
