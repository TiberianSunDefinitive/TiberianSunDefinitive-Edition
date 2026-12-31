/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "diff.hh"

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// The faction and AI level belong to the whole cycle. A saved side predates the SideConfirmed
// flag on some tours, including those imported from WDTHist.ini.
struct WDTTourSetupType
{
	int CycleID;
	int Side;
	int Difficulty;
};


inline int WDT_Tour_Side(int side)
{
	// Legacy faction variants used the same GDI/Nod teams as the announcer and tour results.
	if (side == 2 || side == 4) return(2);
	if (side == 3 || side == 5) return(3);
	return(0);
}


inline WDTTourSetupType WDT_Stored_Tour_Setup(int cycle, int side, int difficulty)
{
	int const level = difficulty < DIFF_EASY ? DIFF_EASY : difficulty > DIFF_HARD ? DIFF_HARD : difficulty;
	return WDTTourSetupType{cycle > 0 ? cycle : 0, cycle > 0 ? WDT_Tour_Side(side) : 0, level};
}


// Validate both choices before touching the record. Older restarts already reserved their
// next cycle with Side=0. Completing that setup must not increment it a second time.
inline bool WDT_Choose_Tour_Setup(WDTTourSetupType & setup, int side, int difficulty, bool restart)
{
	if ((side != 2 && side != 3) || difficulty < DIFF_EASY || difficulty > DIFF_HARD) return(false);
	if (setup.Side != 0 && !restart) return(false);
	if (restart && setup.CycleID == INT_MAX) return(false);
	setup.CycleID = restart ? setup.CycleID + 1 : (setup.CycleID > 0 ? setup.CycleID : 1);
	setup.Side = side;
	setup.Difficulty = difficulty;
	return(true);
}


// One theatre of the World Domination Tour.
struct WDTTheatreType
{
	char const * Token;		// WDTMAP_V2.TXT's continent word, WDTRULES.INI's [Maps] value and section prefix.
	char const * Name;		// As text and the news write it.
	char const * Upper;		// As the screen's headings write it.
	char const * Code;		// Two letters, as in the territory tag "NA 07".
	int MapId;				// The [Maps] number in WDTRULES.INI.
	float MarkLat;			// Where a small world map marks the theatre (the main menu's tour view), in degrees.
	float MarkLon;
};

// The tour's theatres in record order. A theatre's slots are its position times WDT_TOUR_SLICE
// plus the territory's index, so entries are only ever added at the end. Map id 2 is not used: the
// legacy WDTHist.ini numbered Europe 2.
inline constexpr WDTTheatreType WDT_THEATRES[] = {
	{"NorthAmerica", "North America", "NORTH AMERICA", "NA", 0, 40.0f, -98.0f},
	{"Europe", "Europe", "EUROPE", "EU", 1, 50.0f, 15.0f},
	{"Asia", "East Asia", "EAST ASIA", "AS", 3, 33.0f, 113.0f},
	{"Arctic", "Arctic", "ARCTIC", "AR", 4, 72.0f, -40.0f},
	{"LatinAmerica", "Latin America", "LATIN AMERICA", "LA", 5, -15.0f, -60.0f},
	{"NorthAfrica", "North Africa", "NORTH AFRICA", "NF", 6, 20.0f, 0.0f},
	{"Africa", "Sub-Saharan Africa", "SUB-SAHARAN AFRICA", "AF", 7, -12.0f, 25.0f},
	{"MiddleEast", "Middle East", "MIDDLE EAST", "ME", 8, 25.0f, 45.0f},
	{"CentralAsia", "Central Asia", "CENTRAL ASIA", "CA", 9, 50.0f, 62.0f},
	{"Russia", "Russia", "RUSSIA", "RU", 10, 64.0f, 90.0f},
	{"SouthAsia", "South Asia", "SOUTH ASIA", "SA", 11, 15.0f, 80.0f},
	{"Oceania", "Oceania", "OCEANIA", "OC", 12, -25.0f, 135.0f},
};

inline constexpr int WDT_TOUR_SLICE = 30;
inline constexpr int WDT_TOUR_CONTINENTS = (int)(sizeof(WDT_THEATRES) / sizeof(WDT_THEATRES[0]));
inline constexpr int WDT_TOUR_SLOTS = WDT_TOUR_SLICE * WDT_TOUR_CONTINENTS;

// The theatres the original tour and the first expansion shipped, whose 90 territory names are compiled in.
inline constexpr int WDT_TOUR_COMPILED_THEATRES = 3;

// The continent number WDTMAP.INI and WDTRULES.INI give East Asia. 2 is taken: the legacy
// WDTHist.ini used it for Europe.
int const WDT_ASIA_MAP_ID = 3;


// Theatre `part`, clamped into the table.
inline WDTTheatreType const & WDT_Theatre(int part)
{
	return(WDT_THEATRES[part < 0 ? 0 : (part >= WDT_TOUR_CONTINENTS ? WDT_TOUR_CONTINENTS - 1 : part)]);
}


// The theatre of tour slot `slot`, clamped into the table.
inline WDTTheatreType const & WDT_Slot_Theatre(int slot)
{
	return(WDT_Theatre(slot < 0 ? 0 : slot / WDT_TOUR_SLICE));
}


// The rule-file continent of tour theatre `part`.
inline int WDT_Part_Map(int part)
{
	return(WDT_Theatre(part).MapId);
}


// The tour theatre of rule-file continent `map_id`; the legacy map 2 is Europe, and an unknown number North America.
inline int WDT_Map_Part(int map_id)
{
	if (map_id == 2) return(1);
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		if (WDT_THEATRES[part].MapId == map_id) return(part);
	}
	return(0);
}


inline bool WDT_Same_Word(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) return(false);
	for (; *a != '\0' && *b != '\0'; a++, b++) {
		char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
		char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
		if (ca != cb) return(false);
	}
	return(*a == '\0' && *b == '\0');
}


// The theatre whose token (WDTMAP_V2.TXT, WDTRULES.INI) or two-letter code this is, in any case; -1 for none.
inline int WDT_Token_Part(char const * word)
{
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		if (WDT_Same_Word(word, WDT_THEATRES[part].Token) || WDT_Same_Word(word, WDT_THEATRES[part].Code)) return(part);
	}
	return(-1);
}


// The theatre's name as a file-name word: lower case, other characters as '_' ("sub_saharan_africa").
inline std::string WDT_Theatre_File_Name(int part)
{
	std::string out;
	for (char const * c = WDT_Theatre(part).Name; *c != '\0'; c++) {
		if (*c >= 'A' && *c <= 'Z') out += (char)(*c - 'A' + 'a');
		else if ((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9')) out += *c;
		else out += '_';
	}
	return(out);
}


// The tag the screen gives a territory: the theatre's code and the index inside it ("AR 07").
inline std::string WDT_Slot_Tag(int slot)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%s %02d", WDT_Slot_Theatre(slot).Code, slot < 0 ? 0 : slot % WDT_TOUR_SLICE);
	return(text);
}


// The name a territory of a theatre without compiled names shows when WDTRULES.INI gives none
// ("Arctic 07"); the compiled theatres keep their own.
inline std::string WDT_Fallback_Territory_Name(int slot)
{
	char text[40];
	std::snprintf(text, sizeof(text), "%s %02d", WDT_Slot_Theatre(slot).Name, slot < 0 ? 0 : slot % WDT_TOUR_SLICE);
	return(text);
}


inline double WDT_Wrap_Longitude(double degrees)
{
	degrees = std::fmod(degrees + 180.0, 360.0);
	if (degrees < 0.0) degrees += 360.0;
	return(degrees - 180.0);
}


// `lon` moved a whole turn where that brings it within half a turn of `ref`.
inline double WDT_Unwrap_Longitude(double lon, double ref)
{
	return(ref + WDT_Wrap_Longitude(lon - ref));
}


/// <summary>
/// The middle of `count` longitudes, in [-180, 180): each is taken within half a turn of their mean
/// direction before it is averaged, so a theatre across the antimeridian (Oceania, Russia's Chukotka)
/// is met in its own middle rather than on the far side of the world. Longitudes all within half a
/// turn of one another give their plain mean.
/// </summary>
inline double WDT_Mean_Longitude(double const * lons, int count)
{
	if (lons == nullptr || count <= 0) return(0.0);
	double const degree = 3.14159265358979323846 / 180.0;
	double x = 0.0;
	double y = 0.0;
	for (int i = 0; i < count; i++) {
		x += std::cos(lons[i] * degree);
		y += std::sin(lons[i] * degree);
	}
	double const ref = (x == 0.0 && y == 0.0) ? lons[0] : std::atan2(y, x) / degree;
	double sum = 0.0;
	for (int i = 0; i < count; i++) sum += WDT_Unwrap_Longitude(lons[i], ref) - ref;
	return(WDT_Wrap_Longitude(ref + sum / count));
}


// Degrees east of a map raster's west edge for an offset already wrapped to [-180, 180) plus the
// distance along the screen row (so -180 to well past 360): brought into [0, 360), so a raster
// wider than 180 degrees (the tour from the Pacific coast to Japan) is reached all the way across.
inline double Geo_Grid_Offset(double degrees)
{
	if (degrees < 0.0) return(degrees + 360.0);
	if (degrees >= 360.0) return(degrees - 360.0 * (int)(degrees / 360.0));
	return(degrees);
}


// The design-space frame the tour map's whole-tour view must fit (shellmapsel.cpp fills it in).
struct WDTFrameType
{
	double AnchorY = 0.0;		// Design y of the camera's centre.
	double MapTop = 0.0;		// The band between the header and the footer that shows the map.
	double MapBottom = 0.0;
	double HalfW = 0.0;			// How far from the camera's centre a territory may lie.
	double HalfH = 0.0;
	double ZoomMin = 0.0;		// Design units per degree of latitude.
	double ZoomMax = 0.0;
};


/// <summary>
/// Frames the bounds given (degrees) for the tour map's plate carree, whose east-west scale is
/// the zoom times the cosine of the camera's latitude (at least a quarter). The camera's latitude
/// is the bounds' middle, moved where needed so the poles stay off the map band, which a band
/// covering less than 172 degrees of latitude allows. As that latitude changes the east-west
/// scale, the zoom is eased out from the plain fit until the bounds fit at the latitude the
/// camera ends on, or ZoomMin is reached.
/// </summary>
inline void WDT_Frame_Bounds(WDTFrameType const & frame, double latmin, double latmax, double lonmin, double lonmax, double & lat, double & lon, double & zoom)
{
	double const degree = 3.14159265358979323846 / 180.0;
	double const centre = (latmin + latmax) / 2.0;
	double const halfspan = (lonmax - lonmin) / 2.0 > 0.01 ? (lonmax - lonmin) / 2.0 : 0.01;
	double const halfrise = (latmax - latmin) / 2.0 > 0.01 ? (latmax - latmin) / 2.0 : 0.01;
	auto scale_x = [degree](double at) {double c = std::cos(at * degree); return(c > 0.25 ? c : 0.25);};
	auto clamp = [](double value, double low, double high) {return(value < low ? low : (value > high ? high : value));};
	lon = (lonmin + lonmax) / 2.0;
	double fit_w = frame.HalfW / (halfspan * scale_x(centre));
	double fit_h = frame.HalfH / halfrise;
	zoom = clamp(fit_w < fit_h ? fit_w : fit_h, frame.ZoomMin, frame.ZoomMax);
	for (int step = 0; step < 400; step++) {
		double top = 86.0 - (frame.AnchorY - frame.MapTop) / zoom;
		double bottom = -86.0 + (frame.MapBottom - frame.AnchorY) / zoom;
		lat = top >= bottom ? clamp(centre, bottom, top) : centre;
		bool fits = halfspan * zoom * scale_x(lat) <= frame.HalfW + 0.5
			&& (latmax - lat) * zoom <= frame.HalfH + 0.5
			&& (lat - latmin) * zoom <= frame.HalfH + 0.5;
		if (fits || zoom <= frame.ZoomMin) break;
		zoom = zoom * 0.98 > frame.ZoomMin ? zoom * 0.98 : frame.ZoomMin;
	}
}


/// <summary>
/// Simplifies a closed ring of (lat, lon) pairs by Douglas-Peucker: every point dropped lies within
/// `tolerance` degrees of the simplified outline (measured in plain degrees, which overstates the
/// east-west distance, so the result is never coarser than asked). The ring is split at its first
/// point and the point farthest from it; at least those two and one more are kept. Writes the kept
/// pairs to `out` and returns how many points it holds.
/// </summary>
inline size_t WDT_Simplify_Ring(float const * ring, size_t count, double tolerance, std::vector<float> & out)
{
	out.clear();
	if (count < 4 || tolerance <= 0.0) {
		out.assign(ring, ring + count * 2);
		return(count);
	}
	std::vector<unsigned char> keep(count, 0);
	auto distance2 = [ring](size_t a, size_t b, size_t p) {
		double ay = ring[a * 2], ax = ring[a * 2 + 1];
		double by = ring[b * 2], bx = ring[b * 2 + 1];
		double py = ring[p * 2], px = ring[p * 2 + 1];
		double dx = bx - ax, dy = by - ay;
		double length2 = dx * dx + dy * dy;
		double t = length2 > 0.0 ? ((px - ax) * dx + (py - ay) * dy) / length2 : 0.0;
		t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
		double ex = ax + t * dx - px, ey = ay + t * dy - py;
		return(ex * ex + ey * ey);
	};
	size_t split = 1;
	double best = -1.0;
	for (size_t i = 1; i < count; i++) {
		double d = distance2(0, 0, i);
		if (d > best) {best = d; split = i;}
	}
	keep[0] = keep[split] = 1;
	double const limit = tolerance * tolerance;
	std::vector<std::pair<size_t, size_t>> spans = {{0, split}, {split, count}};
	while (!spans.empty()) {
		std::pair<size_t, size_t> span = spans.back();
		spans.pop_back();
		size_t const a = span.first;
		size_t const b = span.second;		// count stands for the first point again
		size_t const bi = b == count ? 0 : b;
		size_t pick = 0;
		double worst = limit;
		for (size_t i = a + 1; i < b; i++) {
			double d = distance2(a, bi, i);
			if (d > worst) {worst = d; pick = i;}
		}
		if (pick != 0) {
			keep[pick] = 1;
			spans.push_back({a, pick});
			spans.push_back({pick, b});
		}
	}
	size_t kept = 0;
	for (size_t i = 0; i < count; i++) {
		if (keep[i]) kept++;
	}
	if (kept < 3) {
		// A sliver thinner than the tolerance keeps one more point, so it still closes on itself.
		keep[split >= 2 ? split / 2 : (split + count) / 2] = 1;
	}
	for (size_t i = 0; i < count; i++) {
		if (!keep[i]) continue;
		out.push_back(ring[i * 2]);
		out.push_back(ring[i * 2 + 1]);
	}
	return(out.size() / 2);
}


// The WDTMAP.INI [VoiceOvers] line the original tour spoke for a territory under the mouse:
// owner 0 contested, 1 GDI, 2 Nod; side 2 GDI, 3 Nod.
inline char const * WDT_Territory_Line(int owner, int side)
{
	if (owner != 1 && owner != 2) return("TerritoryDraw");
	bool const held = (owner == 1 && side == 2) || (owner == 2 && side == 3);
	return(held ? "TerritoryWin" : "TerritoryLose");
}


// Reads a comma-separated owners list into owners[0..max_count); returns how many were read.
// Slots past the end of the list are left as they are, so an older, shorter record keeps the
// later theatres unvisited.
inline int WDT_Parse_Owner_List(char const * text, unsigned char * owners, int max_count)
{
	if (text == nullptr || owners == nullptr || max_count <= 0) return(0);
	int count = 0;
	char const * cursor = text;
	while (*cursor != '\0' && count < max_count) {
		while (*cursor == ' ' || *cursor == ',') cursor++;
		if (*cursor == '\0') break;
		int value = 0;
		bool negative = *cursor == '-';
		if (negative) cursor++;
		while (*cursor >= '0' && *cursor <= '9') {
			value = value * 10 + (*cursor - '0');
			cursor++;
		}
		owners[count++] = (unsigned char)(negative ? -value : value);
		while (*cursor != '\0' && *cursor != ',') cursor++;
	}
	return(count);
}


// The owners list as the tour record writes it: comma-separated, no spaces.
inline std::string WDT_Format_Owner_List(unsigned char const * owners, int count)
{
	std::string out;
	for (int i = 0; owners != nullptr && i < count; i++) {
		if (i) out += ',';
		out += std::to_string((unsigned)owners[i]);
	}
	return(out);
}


// [Benchmark] RMGBenchWDT= (spawner.cpp): "all", "new" (the theatres after the compiled three), or a
// comma-separated list of slots, slot ranges ("90-119") and theatre tokens or codes ("Arctic", "OC");
// an "f:" prefix asks for the fallback seeds. Fills `slots` in the order given, at most
// WDT_TOUR_SLOTS of them; entries that name no slot are skipped. Returns whether "f:" was given.
inline bool WDT_Parse_Bench_List(std::string const & text, std::vector<int> & slots)
{
	slots.clear();
	size_t at = 0;
	bool const fallback = text.size() >= 2 && (text[0] == 'f' || text[0] == 'F') && text[1] == ':';
	if (fallback) at = 2;
	auto add_range = [&slots](int first, int last) {
		for (int slot = first; slot <= last && (int)slots.size() < WDT_TOUR_SLOTS; slot++) {
			if (slot >= 0 && slot < WDT_TOUR_SLOTS) slots.push_back(slot);
		}
	};
	while (at <= text.size() && (int)slots.size() < WDT_TOUR_SLOTS) {
		size_t end = text.find(',', at);
		if (end == std::string::npos) end = text.size();
		std::string entry = text.substr(at, end - at);
		at = end + 1;
		while (!entry.empty() && entry.front() == ' ') entry.erase(entry.begin());
		while (!entry.empty() && entry.back() == ' ') entry.pop_back();
		if (entry.empty()) {
			if (end == text.size()) break;
			continue;
		}
		if (WDT_Same_Word(entry.c_str(), "all")) {
			add_range(0, WDT_TOUR_SLOTS - 1);
		} else if (WDT_Same_Word(entry.c_str(), "new")) {
			add_range(WDT_TOUR_COMPILED_THEATRES * WDT_TOUR_SLICE, WDT_TOUR_SLOTS - 1);
		} else if (entry[0] >= '0' && entry[0] <= '9') {
			int first = 0;
			size_t i = 0;
			while (i < entry.size() && entry[i] >= '0' && entry[i] <= '9' && first < 100000) first = first * 10 + (entry[i++] - '0');
			int last = first;
			if (i < entry.size() && entry[i] == '-') {
				last = 0;
				i++;
				size_t const digits = i;
				while (i < entry.size() && entry[i] >= '0' && entry[i] <= '9' && last < 100000) last = last * 10 + (entry[i++] - '0');
				if (i == digits) last = -1;
			}
			if (i == entry.size()) add_range(first, last);
		} else {
			int const part = WDT_Token_Part(entry.c_str());
			if (part >= 0) add_range(part * WDT_TOUR_SLICE, part * WDT_TOUR_SLICE + WDT_TOUR_SLICE - 1);
		}
		if (end == text.size()) break;
	}
	return(fallback);
}


// The WDTMAP.INI [VoiceOvers] Status line the tour opens with for a side holding `owned` of the
// tour's territories. The thresholds count one theatre of 30, as the original tour had, and are
// scaled to the whole tour; `mega` is set for the Mega variants.
inline char const * WDT_Launch_Status(int owned, int win, int lose, int mega_win, int mega_lose, bool & mega)
{
	mega = false;
	if (owned <= lose * WDT_TOUR_CONTINENTS) {
		mega = owned <= mega_lose * WDT_TOUR_CONTINENTS;
		return("StatusLose");
	}
	if (owned >= win * WDT_TOUR_CONTINENTS) {
		mega = owned >= mega_win * WDT_TOUR_CONTINENTS;
		return("StatusWin");
	}
	return("StatusDraw");
}
