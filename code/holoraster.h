/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable globe's map data: the coarsest level of Shell\EARTHVEC.BIN and the tour's
// territory rings from Shell\WDTMAP_V2.TXT, simplified as the menu preview's prep.py does, and
// the equirectangular territory id raster the dome shader and the picking read (16 bits a cell: slot + 1).
// Raster row 0 is the south pole (v = lat / 180 + .5), as the preview's textures are sampled.

#pragma once

#include "wdttour.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace HoloRaster {

int const TOUR_SLICE = WDT_TOUR_SLICE;
int const TOUR_REGIONS = WDT_TOUR_SLOTS;

// A ring or line as (lat, lon) pairs in degrees.
using PathType = std::vector<double>;

struct EarthType {
	std::vector<PathType> Land;    // filled rings (even-odd), stroked as coast
	std::vector<PathType> Lines;   // country borders (ink 112)
};

struct TerritoryType {
	bool Placed = false;
	double Lat = 0.0, Lon = 0.0;
	std::vector<PathType> Rings;
};


// prep.py's iterative Douglas-Peucker on (lat, lon) pairs.
inline PathType Simplify(PathType const & pts, double tolerance)
{
	size_t n = pts.size() / 2;
	if (n < 3) return(pts);
	std::vector<char> keep(n, 0);
	keep[0] = keep[n - 1] = 1;
	std::vector<std::pair<size_t, size_t>> stack{{0, n - 1}};
	while (!stack.empty()) {
		auto [a, c] = stack.back();
		stack.pop_back();
		double ax = pts[a * 2], ay = pts[a * 2 + 1], dx = pts[c * 2] - ax, dy = pts[c * 2 + 1] - ay;
		double length = std::hypot(dx, dy), best = 0.0;
		size_t index = 0;
		for (size_t i = a + 1; i < c; i++) {
			double px = pts[i * 2], py = pts[i * 2 + 1];
			double d = length > 0.0 ? std::fabs((px - ax) * dy - (py - ay) * dx) / length : std::hypot(px - ax, py - ay);
			if (d > best) {
				best = d;
				index = i;
			}
		}
		if (best > tolerance && index > 0) {
			keep[index] = 1;
			stack.push_back({a, index});
			stack.push_back({index, c});
		}
	}
	PathType out;
	for (size_t i = 0; i < n; i++) {
		if (keep[i]) {
			out.push_back(pts[i * 2]);
			out.push_back(pts[i * 2 + 1]);
		}
	}
	return(out);
}


// prep.py's enc(): the preview stores every coordinate to 0.01 degree.
inline void Round_Hundredths(PathType & pts)
{
	for (double & v : pts) v = std::round(v * 100.0) / 100.0;
}


// A closed ring simplified as prep.py does: closed for the simplification, then reopened.
inline PathType Simplify_Ring(PathType ring, double tolerance)
{
	if (ring.size() < 4) return(ring);
	ring.push_back(ring[0]);
	ring.push_back(ring[1]);
	PathType out = Simplify(ring, tolerance);
	if (out.size() >= 2) out.resize(out.size() - 2);
	return(out);
}


// The coarsest level of an EARTHVEC.BIN image: land rings over a quarter degree and ink-112 lines.
inline bool Parse_Earth_Vec(uint8_t const * bytes, size_t size, EarthType & earth)
{
	earth = EarthType();
	if (bytes == nullptr || size < 16 || std::memcmp(bytes, "EVEC", 4) != 0) return(false);
	size_t at = 4;
	auto take = [&](void * out, size_t length) {
		if (at + length > size) return(false);
		std::memcpy(out, bytes + at, length);
		at += length;
		return(true);
	};
	uint32_t version = 0, lods = 0;
	if (!take(&version, 4) || !take(&lods, 4) || version != 1 || lods == 0 || lods > 16) return(false);
	at += (size_t)lods * 4;
	for (uint32_t lod = 0; lod < lods; lod++) {
		uint32_t layers = 0;
		if (!take(&layers, 4) || layers > 64) return(false);
		bool keep = lod + 1 == lods;
		for (uint32_t l = 0; l < layers; l++) {
			uint8_t head[4] = {};
			uint32_t items = 0;
			if (!take(head, 4) || !take(&items, 4)) return(false);
			for (uint32_t i = 0; i < items; i++) {
				uint32_t count = 0;
				float box[4];
				if (!take(&count, 4) || !take(box, 16)) return(false);
				if ((size_t)count * 8 > size - at) return(false);
				if (keep) {
					PathType pts((size_t)count * 2);
					for (size_t k = 0; k < pts.size(); k++) {
						float v;
						std::memcpy(&v, bytes + at + k * 4, 4);
						pts[k] = v;
					}
					if (head[0] == 0) {
						double la0 = 1e9, la1 = -1e9, lo0 = 1e9, lo1 = -1e9;
						for (size_t k = 0; k + 1 < pts.size(); k += 2) {
							la0 = std::min(la0, pts[k]);
							la1 = std::max(la1, pts[k]);
							lo0 = std::min(lo0, pts[k + 1]);
							lo1 = std::max(lo1, pts[k + 1]);
						}
						if (count >= 4 && !(la1 - la0 < 0.25 && lo1 - lo0 < 0.25)) {
							PathType ring = Simplify_Ring(std::move(pts), 0.12);
							if (ring.size() >= 6) {
								Round_Hundredths(ring);
								earth.Land.push_back(std::move(ring));
							}
						}
					} else if (head[1] == 112) {
						PathType line = Simplify(pts, 0.12);
						if (line.size() >= 4) {
							Round_Hundredths(line);
							earth.Lines.push_back(std::move(line));
						}
					}
				}
				at += (size_t)count * 8;
			}
		}
	}
	return(true);
}


// WDTMAP_V2.TXT: "territory <Continent> <n> <lat> <lon>" and "ring <Continent> <n> lat lon ...".
// Rings are simplified to 0.03 degree as prep.py does. Slots are theatre * 30 + n, the theatre by its
// token in wdttour.h's table.
inline int Parse_Wdt_Map(std::string const & text, std::vector<TerritoryType> & out)
{
	out.assign(TOUR_REGIONS, TerritoryType());
	size_t at = 0;
	while (at < text.size()) {
		size_t end = text.find('\n', at);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(at, end - at);
		at = end + 1;
		if (line.empty() || line[0] == '#') continue;
		char word[32] = "", continent[32] = "";
		int index = 0, used = 0;
		if (std::sscanf(line.c_str(), "%31s %31s %d%n", word, continent, &index, &used) != 3) continue;
		int part = WDT_Token_Part(continent);
		if (part < 0 || index < 0 || index >= TOUR_SLICE) continue;
		TerritoryType & t = out[(size_t)part * TOUR_SLICE + index];
		char const * cursor = line.c_str() + used;
		if (std::strcmp(word, "territory") == 0) {
			t.Placed = std::sscanf(cursor, "%lf %lf", &t.Lat, &t.Lon) == 2;
		} else if (std::strcmp(word, "ring") == 0) {
			PathType pts;
			while (*cursor != '\0') {
				char * next = nullptr;
				double v = std::strtod(cursor, &next);
				if (next == cursor) break;
				pts.push_back(v);
				cursor = next;
			}
			if (pts.size() < 6 || (pts.size() & 1) != 0) continue;
			if (pts[0] != pts[pts.size() - 2] || pts[1] != pts[pts.size() - 1]) {
				pts.push_back(pts[0]);
				pts.push_back(pts[1]);
			}
			PathType ring = Simplify(pts, 0.03);
			if (ring.size() >= 2) ring.resize(ring.size() - 2);
			if (ring.size() >= 6) {
				Round_Hundredths(ring);
				t.Rings.push_back(std::move(ring));
			}
		}
	}
	int outlined = 0;
	for (TerritoryType const & t : out) outlined += t.Rings.empty() ? 0 : 1;
	return(outlined);
}


// The preview's buildIds(): slot + 1 per pixel by even-odd scanline fill, 0 where none.
inline std::vector<uint16_t> Build_Ids(std::vector<TerritoryType> const & territories, int width, int height)
{
	std::vector<uint16_t> ids((size_t)width * height, 0);
	struct EdgeType {double X0, Y0, X1, Y1;};
	std::vector<EdgeType> edges;
	std::vector<double> xs;
	for (size_t slot = 0; slot < territories.size() && slot < 65535; slot++) {
		edges.clear();
		double y0 = 1e9, y1 = -1e9;
		for (PathType const & r : territories[slot].Rings) {
			size_t n = r.size() / 2;
			for (size_t i = 0; i < n; i++) {
				size_t j = (i + 1) % n;
				double xa = (r[i * 2 + 1] / 360.0 + 0.5) * width, ya = (r[i * 2] / 180.0 + 0.5) * height;
				double xb = (r[j * 2 + 1] / 360.0 + 0.5) * width, yb = (r[j * 2] / 180.0 + 0.5) * height;
				if (ya == yb) continue;
				edges.push_back(ya < yb ? EdgeType{xa, ya, xb, yb} : EdgeType{xb, yb, xa, ya});
				y0 = std::min({y0, ya, yb});
				y1 = std::max({y1, ya, yb});
			}
		}
		if (edges.empty()) continue;
		int ylo = std::max(0, (int)std::floor(y0)), yhi = std::min(height - 1, (int)std::ceil(y1));
		for (int y = ylo; y <= yhi; y++) {
			double yc = y + 0.5;
			xs.clear();
			for (EdgeType const & e : edges) {
				if (yc >= e.Y0 && yc < e.Y1) xs.push_back(e.X0 + (yc - e.Y0) * (e.X1 - e.X0) / (e.Y1 - e.Y0));
			}
			std::sort(xs.begin(), xs.end());
			for (size_t k = 0; k + 1 < xs.size(); k += 2) {
				// JavaScript Math.round: halves round up.
				int a0 = std::max(0, (int)std::floor(xs[k] + 0.5)), a1 = std::min(width, (int)std::floor(xs[k + 1] + 0.5));
				if (a1 > a0) std::fill(ids.begin() + (size_t)y * width + a0, ids.begin() + (size_t)y * width + a1, (uint16_t)(slot + 1));
			}
		}
	}
	return(ids);
}


// One 2 x 2 box-filtered level below an RGBA8 image (odd edges repeat their last texel).
inline std::vector<uint32_t> Mip_Box(std::vector<uint32_t> const & src, int width, int height, int & outw, int & outh)
{
	outw = std::max(1, width / 2);
	outh = std::max(1, height / 2);
	std::vector<uint32_t> dst((size_t)outw * outh);
	for (int y = 0; y < outh; y++) {
		int sy0 = std::min(height - 1, y * 2), sy1 = std::min(height - 1, y * 2 + 1);
		for (int x = 0; x < outw; x++) {
			int sx0 = std::min(width - 1, x * 2), sx1 = std::min(width - 1, x * 2 + 1);
			uint32_t p[4] = {src[(size_t)sy0 * width + sx0], src[(size_t)sy0 * width + sx1], src[(size_t)sy1 * width + sx0], src[(size_t)sy1 * width + sx1]};
			uint32_t out = 0;
			for (int c = 0; c < 32; c += 8) {
				unsigned s = 0;
				for (uint32_t v : p) s += (v >> c) & 0xFF;
				out |= ((s + 2) / 4) << c;
			}
			dst[(size_t)y * outw + x] = out;
		}
	}
	return(dst);
}

} // namespace HoloRaster
