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

// The Equal Earth projection (Savric, Patterson and Jenny, 2018) on the unit sphere, as the World Domination Tour map
// draws the world. Parallels are straight: the plane height Y depends on the latitude only, and along a parallel X is
// K times the longitude from the central meridian (radians). The world spans X +/-K(0) pi and Y +/-Y_Max().
namespace EqualEarth {

double const PI = 3.14159265358979323846;
double const DEGREE = PI / 180.0;
double const A1 = 1.340264;
double const A2 = -0.081106;
double const A3 = 0.000893;
double const A4 = 0.003796;
double const M = 0.86602540378443864676;		// sqrt(3) / 2
double const T_MAX = PI / 3.0;					// The parametric latitude of the poles.

// Plane units per degree of latitude at the equator: a camera zoom in design units per degree of latitude divided by
// this is the design units per plane unit, so the zoom keeps its meaning.
double const PER_DEGREE = A1 * M * DEGREE;

inline double Theta(double lat)
{
	return(std::asin(M * std::sin(lat * DEGREE)));
}

inline double Y_Of(double t)
{
	double const t2 = t * t;
	double const t6 = t2 * t2 * t2;
	return(t * (A1 + A2 * t2 + t6 * (A3 + A4 * t2)));
}

inline double Slope(double t)
{
	double const t2 = t * t;
	double const t6 = t2 * t2 * t2;
	return(A1 + 3.0 * A2 * t2 + t6 * (7.0 * A3 + 9.0 * A4 * t2));
}

// X per radian of longitude along the parallel of parametric latitude t.
inline double K_Of(double t)
{
	return(2.0 * 1.7320508075688772 * std::cos(t) / (3.0 * Slope(t)));
}

inline double Y_Max(void)
{
	return(Y_Of(T_MAX));
}

inline double X_Max(void)
{
	return(K_Of(0.0) * PI);
}

// The parametric latitude of plane height y (|y| <= Y_Max()), by Newton's method.
inline double Theta_From_Y(double y)
{
	double t = y / A1;
	for (int i = 0; i < 12; i++) {
		double const step = (Y_Of(t) - y) / Slope(t);
		t -= step;
		if (std::fabs(step) < 1e-13) break;
	}
	return(t);
}

inline double Lat_From_Theta(double t)
{
	double s = std::sin(t) / M;
	s = s < -1.0 ? -1.0 : (s > 1.0 ? 1.0 : s);
	return(std::asin(s) / DEGREE);
}

// Plane point of a latitude and a longitude east of the central meridian (degrees, -180..180).
inline void Forward(double lat, double east, double & x, double & y)
{
	double const t = Theta(lat);
	x = K_Of(t) * east * DEGREE;
	y = Y_Of(t);
}

// Latitude and longitude east of the central meridian of a plane point; false outside the world's outline.
inline bool Inverse(double x, double y, double & lat, double & east)
{
	if (std::fabs(y) > Y_Max()) return(false);
	double const t = Theta_From_Y(y);
	double const k = K_Of(t);
	lat = Lat_From_Theta(t);
	east = x / k / DEGREE;
	return(std::fabs(east) <= 180.0);
}

// The camera's plane height for a view whose design scale is s (design units per plane unit) and whose centre row has
// 'above' design units of map band above it and 'below' under it: the band stays inside the pole lines, and a world
// lower than the band sits in the band's middle.
inline double Clamp_Centre_Y(double yc, double s, double above, double below)
{
	double const ymax = Y_Max();
	double const hi = ymax - above / s;
	double const lo = -ymax + below / s;
	if (hi < lo) return((below - above) / (2.0 * s));
	return(yc < lo ? lo : (yc > hi ? hi : yc));
}

// The zoom (design units per degree of latitude at the equator) that makes the world 2 * halfw design units wide.
inline double Zoom_For_Width(double halfw)
{
	return(halfw / X_Max() * PER_DEGREE);
}

}
