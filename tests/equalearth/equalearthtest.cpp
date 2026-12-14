/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "equalearth.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)


// The published extent of the world on the unit sphere: 2.7066 and 1.3173.
static void Test_Extent(void)
{
	CHECK(std::fabs(EqualEarth::X_Max() - 2.7066) < 1e-4);
	CHECK(std::fabs(EqualEarth::Y_Max() - 1.3173) < 1e-4);
	double x, y;
	EqualEarth::Forward(90.0, 0.0, x, y);
	CHECK(std::fabs(y - EqualEarth::Y_Max()) < 1e-12);
	EqualEarth::Forward(0.0, 180.0, x, y);
	CHECK(std::fabs(x - EqualEarth::X_Max()) < 1e-12 && std::fabs(y) < 1e-12);
	// The poles are lines, not points.
	EqualEarth::Forward(-90.0, 180.0, x, y);
	CHECK(x > 1.0 && std::fabs(y + EqualEarth::Y_Max()) < 1e-12);
	// Parallels get shorter towards the poles, and the plane height grows with latitude.
	double previous_k = 1e9;
	double previous_y = -1e9;
	for (double lat = 0.0; lat <= 90.0; lat += 5.0) {
		double const t = EqualEarth::Theta(lat);
		CHECK(EqualEarth::K_Of(t) < previous_k);
		CHECK(EqualEarth::Y_Of(t) > previous_y);
		previous_k = EqualEarth::K_Of(t);
		previous_y = EqualEarth::Y_Of(t);
	}
}


// Forward then inverse returns the point to 1e-9 degrees over the globe.
static void Test_Round_Trip(void)
{
	double worst = 0.0;
	for (double lat = -89.5; lat <= 89.5; lat += 0.5) {
		for (double east = -179.5; east <= 179.5; east += 0.5) {
			double x, y, back_lat, back_east;
			EqualEarth::Forward(lat, east, x, y);
			CHECK(EqualEarth::Inverse(x, y, back_lat, back_east));
			worst = std::fmax(worst, std::fmax(std::fabs(back_lat - lat), std::fabs(back_east - east)));
		}
	}
	CHECK(worst < 1e-9);
	std::printf("equalearth: round trip worst error %.3g degrees\n", worst);

	// Outside the world's outline the inverse says so.
	double lat, east;
	CHECK(!EqualEarth::Inverse(0.0, EqualEarth::Y_Max() + 0.01, lat, east));
	CHECK(!EqualEarth::Inverse(EqualEarth::X_Max() + 0.01, 0.0, lat, east));
	double x, y;
	EqualEarth::Forward(60.0, 180.0, x, y);
	CHECK(!EqualEarth::Inverse(x + 0.01, y, lat, east));
	CHECK(EqualEarth::Inverse(x - 0.01, y, lat, east));
}


// The tour screen's numbers: the map band from design y 330 to 1916 around the camera row 1020, the world 2500 design
// units wide between the left margin and the list, and the zooms a chosen territory may take (12 to 83.5).
static void Test_Framing(void)
{
	double const above = 1020.0 - 330.0;
	double const below = 1916.0 - 1020.0;
	double const halfw = 1250.0;
	double const zoom = EqualEarth::Zoom_For_Width(halfw);
	double const s = zoom / EqualEarth::PER_DEGREE;
	CHECK(std::fabs(EqualEarth::X_Max() * s - halfw) < 1e-9);
	CHECK(zoom > 9.0 && zoom < 9.6);

	// The whole world is lower than the band: it is centred in the band, both pole lines inside it.
	double const yc = EqualEarth::Clamp_Centre_Y(0.0, s, above, below);
	double const top = 1020.0 - (EqualEarth::Y_Max() - yc) * s;
	double const bottom = 1020.0 - (-EqualEarth::Y_Max() - yc) * s;
	CHECK(top > 330.0 && bottom < 1916.0);
	CHECK(std::fabs((top + bottom) * 0.5 - (330.0 + 1916.0) * 0.5) < 1e-6);

	// At every zoom a chosen territory may take and every camera latitude, no row of the band lies beyond a pole.
	int bad = 0;
	for (double z = 12.0; z <= 3840.0 / 46.0; z *= 1.07) {
		double const sz = z / EqualEarth::PER_DEGREE;
		bool const fits = 2.0 * EqualEarth::Y_Max() * sz >= above + below;
		for (double lat = -90.0; lat <= 90.0; lat += 1.0) {
			double const y = EqualEarth::Clamp_Centre_Y(EqualEarth::Y_Of(EqualEarth::Theta(lat)), sz, above, below);
			double const band_top = y + above / sz;
			double const band_bottom = y - below / sz;
			if (fits && (band_top > EqualEarth::Y_Max() + 1e-12 || band_bottom < -EqualEarth::Y_Max() - 1e-12)) bad++;
			if (!fits && std::fabs(y - (below - above) / (2.0 * sz)) > 1e-12) bad++;
		}
	}
	CHECK(bad == 0);
	// A camera already clear of the poles is left where it is.
	double const sz = 40.0 / EqualEarth::PER_DEGREE;
	double const y45 = EqualEarth::Y_Of(EqualEarth::Theta(45.0));
	CHECK(EqualEarth::Clamp_Centre_Y(y45, sz, above, below) == y45);
}


// The tour's central meridian, 11E: the tour (124.7W to 145.8E) lies well inside the world, and the edge meridian
// (169W) runs between Little Diomede (168.93W, on the west edge with Alaska) and Big Diomede (169.05W, on the east
// edge with Chukotka).
static void Test_Tour_Meridian(void)
{
	auto east_of = [](double lon) {return(std::fmod(lon - 11.0 + 540.0, 360.0) - 180.0);};
	CHECK(east_of(-124.7) > -140.0 && east_of(-124.7) < -130.0);
	CHECK(east_of(145.8) > 130.0 && east_of(145.8) < 140.0);
	CHECK(east_of(-168.93) < -179.0);
	CHECK(east_of(-169.05) > 179.0);
}


int main(void)
{
	Test_Extent();
	Test_Round_Trip();
	Test_Framing();
	Test_Tour_Meridian();
	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("equalearth: all checks passed\n");
	return(0);
}
