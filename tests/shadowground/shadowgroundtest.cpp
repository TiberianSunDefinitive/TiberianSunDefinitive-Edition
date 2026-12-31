/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The shadow of a machine that stays upright, on ground that is not level.

#include "shadowground.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>


namespace {

using ShadowGround::CELL;
using ShadowGround::LEVEL;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-100s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


int const LEFT = -300;			// The view's corner, pixels of the map.
int const TOP = 100;
float const WIDE = 30.0f;		// How far the machine reaches from its middle and up, mesh units.
float const HIGH = 60.0f;

// A map: what a cell is, and how high the ground is at a place, levels.
struct Land
{
	std::function<void(int, int, ShadowGround::Cell &)> Look;
	std::function<double(double, double)> Height;
};

Land Level_Land(void)
{
	return(Land{ [](int, int, ShadowGround::Cell &) {}, [](double, double) { return(0.0); } });
}

// Two ramps up from the line x = 20 to the east or, going the other way, from y = 20 to the north.
Land Hill(bool north)
{
	Land land;
	land.Height = [north](double x, double y) { return(std::clamp(north ? 20.0 - y : x - 20.0, 0.0, 2.0)); };
	land.Look = [north](int x, int y, ShadowGround::Cell & cell) {
		int const up = north ? 19 - y : x - 20;
		cell.Level = std::clamp(up, 0, 2);
		cell.Ramp = (up == 0 || up == 1) ? (north ? 4 : 1) : 0;
	};
	return(land);
}

// The hill to the east, smoothed.
double Smooth_Height(double x)
{
	double const t = std::clamp((x - 19.0) / 4.0, 0.0, 1.0);
	return(2.0 * t * t * (3.0 - 2.0 * t));
}

Land Smooth_Hill(void)
{
	Land land = Hill(false);
	auto const look = land.Look;
	land.Look = [look](int x, int y, ShadowGround::Cell & cell) {
		look(x, y, cell);
		cell.Smooth = x >= 19 && x < 23;
	};
	// Flat between the corners it is drawn with, four to a cell.
	land.Height = [](double x, double) {
		double const from = std::floor(x * 4.0) / 4.0;
		return(Smooth_Height(from) + (Smooth_Height(from + 0.25) - Smooth_Height(from)) * (x - from) * 4.0);
	};
	return(land);
}

// A cliff of so many levels along the line x = 20, or y = 20, its high side before the line or behind it.
Land Cliff(bool north, bool before, int levels)
{
	auto const level = [=](double x, double y) { return(((north ? y : x) < 20.0) == before ? levels : 0); };
	Land land;
	land.Height = [level](double x, double y) { return(double(level(x, y))); };
	land.Look = [level](int x, int y, ShadowGround::Cell & cell) { cell.Level = level(x + 0.5, y + 0.5); };
	return(land);
}

std::vector<ShadowGround::Face> Faces_At(Land const & land, double x, double y)
{
	std::vector<ShadowGround::Face> faces;
	auto const look = [&land](int cx, int cy, ShadowGround::Cell & cell) { land.Look(cx, cy, cell); return(true); };
	auto const smooth = [](int cx, int, float * levels) {
		for (int k = 0; k < 25; ++k) {
			levels[k] = float(Smooth_Height(cx + (k % 5) * 0.25));
		}
	};
	ShadowGround::Collect(x, y, float(land.Height(x, y)), WIDE, HIGH, LEFT, TOP, look, smooth, faces);
	return(faces);
}


struct Spot
{
	double X = 0.0;				// Pixels of the view.
	double Y = 0.0;
	bool Upright = false;		// On a cliff's face.
};

// Where the light through a point of the machine (mesh units east, north and up from its feet) first meets the ground.
Spot Light_Falls(Land const & land, double x, double y, double const (&point)[3])
{
	double const ground = land.Height(x, y);
	double const east = 0.70710678 * (ShadowGround::RIGHT - 2.0 * ShadowGround::UP);
	double const north = 0.70710678 * (ShadowGround::RIGHT + 2.0 * ShadowGround::UP);
	double at_x = 0.0;
	double at_y = 0.0;
	double height = 0.0;
	auto const above = [&](double down) {
		at_x = x + (point[0] + east * down) / CELL;
		at_y = y - (point[1] + north * down) / CELL;
		height = ground + (point[2] - down) / LEVEL;
		return(height - land.Height(at_x, at_y));
	};
	double low = 0.0;
	while (above(low + 0.25) > 0.0) {
		low += 0.25;
	}
	double high = low + 0.25;
	for (int turn = 0; turn < 20; ++turn) {
		double const middle = 0.5 * (low + high);
		(above(middle) > 0.0 ? low : high) = middle;
	}
	Spot spot;
	spot.Upright = above(high) < -0.05;
	spot.X = (at_x - at_y) * 24.0 - LEFT;
	spot.Y = (at_x + at_y - height) * 12.0 - TOP;
	return(spot);
}

// Where the picture has it: at each place whose bit of the outline is this point's. Without faces the outline lies on the ground as it is.
std::vector<Spot> Drawn(Land const & land, std::vector<ShadowGround::Face> const & faces, double x, double y, double const (&point)[3])
{
	double const px = (x - y) * 24.0 - LEFT + 0.70710678 * (point[0] + point[1]) + ShadowGround::RIGHT * point[2];
	double const py = (x + y - land.Height(x, y)) * 12.0 - TOP + 0.35355339 * (point[0] - point[1]) - ShadowGround::UP * point[2];
	if (faces.empty()) {
		return{ Spot{ px, py } };
	}
	std::vector<Spot> spots;
	for (ShadowGround::Face const & face : faces) {
		double at[3][2];
		for (int k = 0; k < 3; ++k) {
			at[k][0] = double(face.At[k].X) + double(ShadowGround::RIGHT * face.At[k].Over);
			at[k][1] = double(face.At[k].Y) + double(ShadowGround::DOWN * face.At[k].Over);
		}
		double const whole = (at[1][0] - at[0][0]) * (at[2][1] - at[0][1]) - (at[2][0] - at[0][0]) * (at[1][1] - at[0][1]);
		double const u = ((px - at[0][0]) * (at[2][1] - at[0][1]) - (at[2][0] - at[0][0]) * (py - at[0][1])) / whole;
		double const v = ((at[1][0] - at[0][0]) * (py - at[0][1]) - (px - at[0][0]) * (at[1][1] - at[0][1])) / whole;
		if (u >= -1.0e-4 && v >= -1.0e-4 && u + v <= 1.0001) {
			Spot spot;
			spot.X = double(face.At[0].X) + u * double(face.At[1].X - face.At[0].X) + v * double(face.At[2].X - face.At[0].X);
			spot.Y = double(face.At[0].Y) + u * double(face.At[1].Y - face.At[0].Y) + v * double(face.At[2].Y - face.At[0].Y);
			spots.push_back(spot);
		}
	}
	return(spots);
}

double Apart(Spot const & one, Spot const & other)
{
	return(std::hypot(one.X - other.X, one.Y - other.Y));
}


// The most that a point's shadow is drawn beside its place, pixels, while the machine walks from one place to the other.
double Worst(Land const & land, double from_x, double from_y, double to_x, double to_y)
{
	double worst = 0.0;
	for (int step = 0; step <= 40; ++step) {
		double const x = from_x + (to_x - from_x) * step / 40.0;
		double const y = from_y + (to_y - from_y) * step / 40.0;
		std::vector<ShadowGround::Face> const faces = Faces_At(land, x, y);
		for (int k = 0; k < 12; ++k) {
			double const point[3] = { 20.0 * std::cos(k * 1.1), 20.0 * std::sin(k * 1.1), 18.0 + 3.8 * k };
			Spot const right = Light_Falls(land, x, y, point);
			std::vector<Spot> const spots = Drawn(land, faces, x, y, point);
			worst = std::max(worst, spots.empty() ? 1000.0 : 0.0);
			for (Spot const & spot : spots) {
				worst = std::max(worst, Apart(spot, right));
			}
		}
	}
	return(worst);
}


void Test_Level(void)
{
	Check(Faces_At(Level_Land(), 20.3, 20.6).empty(), "on level ground the shadow is drawn as before");
	Check(Faces_At(Hill(false), 14.0, 20.6).empty() && !Faces_At(Hill(false), 18.0, 20.6).empty(), "and so it is where a hill is out of its reach");
}


void Test_Slopes(void)
{
	Check(Worst(Hill(false), 16.0, 20.4, 25.0, 20.4) < 0.2, "up a hill to the east, the shadow lies where the light comes down");
	Check(Worst(Hill(true), 20.4, 24.0, 20.4, 15.0) < 0.2, "up a hill to the north");
	Check(Worst(Hill(false), 24.0, 24.0, 17.0, 17.0) < 0.2, "across a hill");
	Check(Worst(Smooth_Hill(), 16.0, 20.4, 25.0, 20.4) < 0.2, "up a hill that is drawn smoothed");
}


// By the middles of the faces.
void Test_Ramps(void)
{
	double worst = 0.0;
	for (int ramp = 1; ramp < RampCorners::COUNT; ++ramp) {
		Land land;
		land.Look = [ramp](int, int, ShadowGround::Cell & cell) { cell.Ramp = ramp; };
		land.Height = [ramp](double x, double y) {
			ShadowGround::Cell cell;
			cell.Ramp = ramp;
			return(double(cell.Surface(float(x - std::floor(x)), float(y - std::floor(y)))));
		};
		for (ShadowGround::Face const & face : Faces_At(land, 20.5, 20.5)) {
			double const height = land.Height(20.5, 20.5) + double(face.At[0].Over + face.At[1].Over + face.At[2].Over) / 3.0 / LEVEL;
			double const across = (double(face.At[0].X + face.At[1].X + face.At[2].X) / 3.0 + LEFT) / 24.0;
			double const along = (double(face.At[0].Y + face.At[1].Y + face.At[2].Y) / 3.0 + TOP) / 12.0 + height;
			worst = std::max(worst, std::fabs(land.Height(0.5 * (along + across), 0.5 * (along - across)) - height));
		}
	}
	Check(worst < 0.01, "on every kind of ramp it lies on the ground");
}


// At an even pace over the foot of a hill and its top.
void Test_Walk(void)
{
	double worst = 0.0;
	for (bool const north : { false, true }) {
		Land const land = Hill(north);
		double const point[3] = { 5.0, 3.0, 40.0 };
		Spot last;
		double sum = 0.0;
		double most = 0.0;
		int const steps = 600;
		for (int step = 0; step <= steps; ++step) {
			double const way = 9.0 * step / steps;
			double const x = north ? 20.4 : 16.0 + way;
			double const y = north ? 24.0 - way : 20.4;
			std::vector<Spot> const spots = Drawn(land, Faces_At(land, x, y), x, y, point);
			Spot const now = spots.empty() ? Spot() : spots.front();
			if (step > 0) {
				sum += Apart(now, last);
				most = std::max(most, Apart(now, last));
			}
			last = now;
		}
		worst = std::max(worst, most / (sum / steps));
	}
	Check(worst < 2.5, "walking up, no part of the shadow leaps");
}


// Every pixel of the ground that the shadow can be on is darkened once, and the ground does not hide it.
void Test_Cover(void)
{
	bool once = true;
	bool shows = true;
	for (bool const north : { false, true }) {
		Land const land = Hill(north);
		double const x = north ? 20.4 : 19.4;
		double const y = north ? 20.6 : 20.4;
		double const level = land.Height(x, y);
		std::vector<ShadowGround::Face> const faces = Faces_At(land, x, y);
		double const feet_x = (x - y) * 24.0 - LEFT;
		double const feet_y = (x + y - level) * 12.0 - TOP;
		for (double py = std::floor(feet_y) - 59.499; py < feet_y + 60.0; py += 1.0) {
			for (double px = std::floor(feet_x) - 59.497; px < feet_x + 120.0; px += 1.0) {
				// The ground seen here.
				double height = 2.5;
				double const across = (px + LEFT) / 24.0;
				double const along = (py + TOP) / 12.0;
				while (land.Height(0.5 * (along + height + across), 0.5 * (along + height - across)) < height) {
					height -= 0.001;
				}
				double const over = (height - level) * LEVEL;
				bool shaded = false;
				for (double up = 0.0; up <= double(HIGH) && !shaded; up += 1.0) {
					double const beside = px - feet_x + ShadowGround::RIGHT * (over - up);
					double const under = py - feet_y + ShadowGround::DOWN * over + ShadowGround::UP * up;
					shaded = std::hypot(beside, 2.0 * under) < double(WIDE);
				}
				if (!shaded) {
					continue;
				}
				int covers = 0;
				for (ShadowGround::Face const & face : faces) {
					ShadowGround::Corner const (&at)[3] = face.At;
					double const whole = double(at[1].X - at[0].X) * double(at[2].Y - at[0].Y) - double(at[2].X - at[0].X) * double(at[1].Y - at[0].Y);
					double const u = ((px - at[0].X) * double(at[2].Y - at[0].Y) - double(at[2].X - at[0].X) * (py - at[0].Y)) / whole;
					double const v = (double(at[1].X - at[0].X) * (py - at[0].Y) - (px - at[0].X) * double(at[1].Y - at[0].Y)) / whole;
					if (u >= 0.0 && v >= 0.0 && u + v < 1.0) {
						++covers;
						// The depths of the ground in this row and of the shadow on it, the smaller the nearer (fs_gpumesh.sc).
						double const drawn = double(at[0].Over) + u * double(at[1].Over - at[0].Over) + v * double(at[2].Over - at[0].Over);
						double const ground = std::ceil(32767.0 - py - 12.0 * height);
						double const shadow = 32768.25 + ShadowGround::Depth(float(level)) - std::floor(py) - 2.0 - 0.8660254 * drawn;
						shows = shows && shadow < ground && shadow > ground - 6.0;
					}
				}
				once = once && covers == 1;
			}
		}
	}
	Check(once, "each pixel of the shadow lies on one face");
	Check(shows, "the ground does not hide it, nor does it show through what stands a level higher");
}


// The share of a machine's points whose shadow is not where the light comes down, or is somewhere else too.
double Astray(Land const & land, double x, double y)
{
	std::vector<ShadowGround::Face> const faces = Faces_At(land, x, y);
	int points = 0;
	int wrong = 0;
	for (int k = 0; k < 2000; ++k) {
		double const reach = 18.0 * std::sqrt((k % 97) / 97.0);
		double const point[3] = { reach * std::cos(k * 2.4), reach * std::sin(k * 2.4), 58.0 * k / 2000.0 };
		if (land.Height(x + point[0] / CELL, y - point[1] / CELL) > land.Height(x, y) + point[2] / LEVEL) {
			continue;			// In the rock.
		}
		Spot const right = Light_Falls(land, x, y, point);
		bool found = right.Upright;
		bool other = false;
		for (Spot const & spot : Drawn(land, faces, x, y, point)) {
			(Apart(spot, right) < 0.5 ? found : other) = true;
		}
		++points;
		wrong += (!found || other) ? 1 : 0;
	}
	return(double(wrong) / points);
}


void Test_Cliffs(void)
{
	double worst = 0.0;
	for (int k = 0; k < 4; ++k) {
		bool const north = k >= 2;
		for (int const levels : { 2, 4, 6 }) {
			Land const land = Cliff(north, (k & 1) == 0, levels);
			// Past the cliff on either side, no nearer than the middles of the cells there: ways lead through them.
			for (double off = 0.5; off <= 3.0; off += 0.25) {
				for (double const at : { 20.0 - off, 20.0 + off }) {
					worst = std::max(worst, Astray(land, north ? 20.4 : at, north ? at : 20.4));
				}
			}
		}
	}
	// The cliff's own shadow ends in steps of a quarter cell, so an eighth of a cell may be wrong there, of a shadow that is a cell long.
	Check(worst < 0.125, "beside a cliff there is one shadow, where the light comes down");
}

}


int main(void)
{
	Test_Level();
	Test_Slopes();
	Test_Ramps();
	Test_Walk();
	Test_Cover();
	Test_Cliffs();
	std::printf("%s\n", Failures == 0 ? "All passed." : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
