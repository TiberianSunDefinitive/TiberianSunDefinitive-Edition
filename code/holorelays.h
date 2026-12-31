/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// MenuStudio CnCNet relay site data and pure great-circle geometry (ported from
// modernization/docs/MenuStudio/Globe/previews.js and catalog.mjs). No addresses or IPs.

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace HoloRelays {

double constexpr PI = 3.14159265358979323846;
double constexpr DEG = PI / 180.0;

struct SiteType {
	double Lat;
	double Lon;
	char const * Name;	// Empty for unnamed community sites.
};

struct Vec3 {
	double X, Y, Z;
};

struct LinkType {
	std::vector<Vec3> Points;
	double Duration;
	bool Primary;
};

struct ViewPoseType {
	double Lon;
	double Lat;
};

static constexpr SiteType SITES[] = {
	{ 37.34, -121.89, "SILICON VALLEY" },
	{ 51.51, -0.13, "LONDON" },
	{ 48.86, 2.35, "PARIS" },
	{ 50.11, 8.68, "FRANKFURT" },
	{ 1.35, 103.82, "SINGAPORE" },
	{ 35.68, 139.65, "TOKYO" },
	{ -33.87, 151.21, "SYDNEY" },
	{ 34.05, -118.24, "" },
	{ 41.88, -87.63, "" },
	{ 43.65, -79.38, "" },
	{ 39.04, -77.49, "" },
	{ -23.55, -46.63, "" },
	{ 59.91, 10.75, "" },
	{ 52.52, 13.40, "" },
	{ 60.17, 24.94, "" },
	{ 44.43, 26.10, "" },
	{ 41.01, 28.98, "" },
	{ 55.76, 37.62, "" },
	{ 19.08, 72.88, "" },
	{ 43.24, 76.95, "" },
	{ 13.86, 100.51, "" },
	{ 30.57, 104.07, "" },
	{ 21.03, 105.83, "" },
	{ 26.65, 106.63, "" },
	{ 10.82, 106.63, "" },
	{ 47.89, 106.91, "" },
	{ 23.13, 113.26, "" },
	{ 22.32, 114.17, "" },
	{ 30.59, 114.31, "" },
	{ -31.95, 115.86, "" },
	{ 39.90, 116.41, "" },
	{ 32.06, 118.80, "" },
	{ 30.27, 120.16, "" },
	{ 14.60, 120.98, "" },
	{ 31.23, 121.47, "" },
	{ 25.03, 121.57, "" },
	{ 37.57, 126.98, "" },
};

static constexpr int SITE_COUNT = (int)(sizeof(SITES) / sizeof(SITES[0]));

// Diagram anchors for Epic's example matchmaking regions, independent of the relay chosen for a connection.
static constexpr SiteType EPIC_REGIONS[] = {
	{ 41.0, -115.0, "US WEST" },
	{ 37.0,  -99.0, "US CENTRAL" },
	{ 35.0,  -81.0, "US EAST" },
	{-13.0,  -64.0, "SOUTH AMERICA" },
	{ 46.0,   19.0, "EUROPE" },
};

static constexpr unsigned EPIC_INK = 0x49DEFF;

static constexpr ViewPoseType VIEWS[] = {
	{ -38.0, 56.0 },
	{ 16.0, 25.0 },
	{ 81.0, 29.0 },
	{ 125.0, 18.0 },
	{ 155.0, -4.0 },
	{ 258.0, 25.0 },
};

static constexpr int VIEW_COUNT = (int)(sizeof(VIEWS) / sizeof(VIEWS[0]));

inline Vec3 Unit(double lat, double lon)
{
	double const h = std::cos(lat * DEG);
	return { h * std::sin(lon * DEG), std::sin(lat * DEG), h * std::cos(lon * DEG) };
}

inline double Dot(Vec3 const & a, Vec3 const & b)
{
	return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
}

inline double Ease(double x)
{
	double const t = std::clamp(x, 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

inline double Relay_Tilt_Deg(double lon_deg)
{
	double bearing = std::fmod(lon_deg + 38.0, 360.0);
	if (bearing < 0.0) bearing += 360.0;
	bearing -= 38.0;
	int i = 0;
	for (int k = 0; k < VIEW_COUNT; ++k) {
		if (VIEWS[k].Lon <= bearing) i = k;
	}
	double const start = VIEWS[i].Lon;
	double const from = VIEWS[i].Lat;
	double const end = (i + 1 < VIEW_COUNT) ? VIEWS[i + 1].Lon : 322.0;
	double const to = (i + 1 < VIEW_COUNT) ? VIEWS[i + 1].Lat : VIEWS[0].Lat;
	double const u = Ease((bearing - start) / std::max(1.0, end - start));
	return from + (to - from) * u;
}

inline std::vector<LinkType> Build_Links(void)
{
	std::vector<Vec3> units(SITE_COUNT);
	std::vector<int> hubs;
	for (int i = 0; i < SITE_COUNT; ++i) {
		units[i] = Unit(SITES[i].Lat, SITES[i].Lon);
		if (SITES[i].Name[0] != '\0') hubs.push_back(i);
	}
	std::vector<LinkType> links;
	std::vector<bool> seen((size_t)SITE_COUNT * SITE_COUNT, false);
	for (int i = 0; i < SITE_COUNT; ++i) {
		bool const named = SITES[i].Name[0] != '\0';
		std::vector<int> near_hubs;
		for (int h : hubs) {
			if (h != i) near_hubs.push_back(h);
		}
		std::sort(near_hubs.begin(), near_hubs.end(), [&](int a, int b) {
			return Dot(units[i], units[a]) > Dot(units[i], units[b]);
		});
		int const take = std::min((int)near_hubs.size(), named ? 2 : 1);
		for (int n = 0; n < take; ++n) {
			int const j = near_hubs[n];
			int const lo = std::min(i, j);
			int const hi = std::max(i, j);
			size_t const key = (size_t)lo * SITE_COUNT + (size_t)hi;
			if (seen[key]) continue;
			seen[key] = true;
			double const d = std::clamp(Dot(units[i], units[j]), -1.0, 1.0);
			double const span = std::acos(d);
			int const steps = (int)std::ceil(10.0 + span * 35.0);
			LinkType link;
			link.Primary = named;
			link.Duration = 3.0 + span * 2.0;
			link.Points.reserve((size_t)steps + 1);
			for (int s = 0; s <= steps; ++s) {
				double const t = (double)s / (double)steps;
				double const px = units[i].X + (units[j].X - units[i].X) * t;
				double const py = units[i].Y + (units[j].Y - units[i].Y) * t;
				double const pz = units[i].Z + (units[j].Z - units[i].Z) * t;
				double const len = std::max(1e-6, std::sqrt(px * px + py * py + pz * pz));
				double const lift = (named ? 0.02 + 0.062 * span : 0.008) * std::sin(PI * t);
				double const rad = (1.0 + lift) / len;
				link.Points.push_back({ px * rad, py * rad, pz * rad });
			}
			links.push_back(std::move(link));
		}
	}
	return links;
}

} // namespace HoloRelays
