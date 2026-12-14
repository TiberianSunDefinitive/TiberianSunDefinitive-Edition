/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

// The World Domination Tour's theatres. The tour record numbers its slots by theatre: North
// America 0 to 29, Europe 30 to 59, East Asia 60 to 89.
#define WDT_TOUR_SLICE 30
#define WDT_TOUR_CONTINENTS 3
#define WDT_TOUR_SLOTS (WDT_TOUR_SLICE * WDT_TOUR_CONTINENTS)

// The continent number WDTMAP.INI and WDTRULES.INI give East Asia. 2 is taken: the legacy
// WDTHist.ini used it for Europe.
int const WDT_ASIA_MAP_ID = 3;


// The rule-file continent of tour theatre `part`.
inline int WDT_Part_Map(int part)
{
	return(part == 2 ? WDT_ASIA_MAP_ID : part);
}


// The tour theatre of rule-file continent `map_id`.
inline int WDT_Map_Part(int map_id)
{
	if (map_id == WDT_ASIA_MAP_ID) return(2);
	return((map_id == 1 || map_id == 2) ? 1 : 0);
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
