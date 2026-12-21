/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The world filter of the camera zoom (worldfilter.h): setting names, the menu cycler, and Pixel AA's still
// scroll (the snap of the sampling origin and the coverage weights).

#include "worldfilter.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// One row of screen pixels of a 1-D world at a zoom, sampled from map origin 'origin' (map pixels) the way
// fs_wscale.sc's Pixel AA mode weights two texels (here blended plainly: the grid phase is what is tested).
std::vector<double> Render(std::vector<double> const & world, double origin, double zoom, int pixels)
{
	std::vector<double> out((size_t)pixels, 0.0);
	for (int x = 0; x < pixels; x++) {
		float edge = 0.0f;
		float const p = (float)(origin + (x + 0.5) / zoom);
		float const w = WorldFilter::Coverage_Right(p, (float)zoom, &edge);
		int const b = (int)edge;
		out[(size_t)x] = w * world[(size_t)b] + (1.0f - w) * world[(size_t)(b - 1)];
	}
	return(out);
}


// Scrolls one map pixel per step and returns the largest difference between a frame and the previous frame
// moved by the screen distance the picture travelled (0: every step is a rigid move by whole pixels).
double Crawl(double zoom, bool snap)
{
	std::vector<double> world(600);
	for (size_t i = 0; i < world.size(); i++) {
		world[i] = ((i * 7919u) % 5u) < 2u ? 255.0 : 0.0;	// High contrast, uneven.
	}
	int const pixels = 300;
	double worst = 0.0;
	std::vector<double> previous;
	double previous_origin = 0.0;
	for (int step = 0; step < 24; step++) {
		double const map = 40.0 + step;
		double const origin = map + (snap ? WorldFilter::Snap_Shift(map, zoom) : 0.0);
		std::vector<double> const frame = Render(world, origin, zoom, pixels);
		if (!previous.empty()) {
			double const moved = (origin - previous_origin) * zoom;	// Screen pixels the picture moved left.
			int const whole = (int)std::lround(moved);
			if (std::fabs(moved - whole) > 1.0e-6) {
				worst = std::max(worst, 255.0);	// Not a whole-pixel move at all.
			}
			for (int x = 0; x + whole < pixels; x++) {
				worst = std::max(worst, std::fabs(frame[(size_t)x] - previous[(size_t)(x + whole)]));
			}
		}
		previous = frame;
		previous_origin = origin;
	}
	return(worst);
}

}


int main()
{
	using namespace WorldFilter;

	Check(From_Name("None", -1) == SCALER_NONE, "WorldScaler=None reads as no filter");
	Check(From_Name("pixelaa", -1) == SCALER_PIXEL_AA, "WorldScaler names ignore case");
	Check(From_Name("PixelAAx", 7) == 7 && From_Name("", 7) == 7 && From_Name(nullptr, 7) == 7, "an unknown or empty name keeps the fallback");
	bool round_trip = true;
	for (int i = 0; i < SCALER_COUNT; i++) {
		round_trip = round_trip && From_Name(Name(i), -1) == i && Info(i).Label[0] != '\0' && Info(i).Tip[0] != '\0';
	}
	Check(round_trip, "every filter's name reads back to itself and has a label and a hover text");
	Check(Next(SCALER_COUNT - 1, 1) == SCALER_NONE && Next(SCALER_NONE, -1) == SCALER_COUNT - 1, "the menu cycler wraps both ways");
	Check(Next(99, 1) == Next(SCALER_NONE, 1), "an out-of-range setting cycles from Off");
	Check(Clamp_Sharpen(-5) == 0 && Clamp_Sharpen(150) == 100 && Clamp_Sharpen(50) == 50, "sharpening is kept to 0..100 percent");
	Check(!Active(SCALER_NONE, 0), "no filter and no sharpening: the pass does not run");
	Check(Active(SCALER_PIXEL_AA, 0) && Active(SCALER_NONE, 10) && !Active(SCALER_COUNT, 0), "a filter or the sharpening runs the pass; an unknown filter does not");

	// The experimental scalers: each is stored by a name of its own, drawn by its shader family in the mode
	// that shader expects, and only the basic family takes the sharpening.
	bool unique = true;
	for (int i = 0; i < SCALER_COUNT; i++) {
		for (int j = i + 1; j < SCALER_COUNT; j++) {
			unique = unique && From_Name(Name(j), -1) != i && std::strcmp(Info(i).Label, Info(j).Label) != 0;
		}
	}
	Check(unique, "every filter has its own stored name and menu label");
	Check(SCALER_COUNT == 12 && From_Name("xBRZ", -1) == SCALER_XBRZ && From_Name("hq4x", -1) == SCALER_HQ4X, "the twelve settings: Off, Pixel AA and the ten scalers");
	Check(Family_Of(SCALER_NONE) == FAMILY_BASIC && Family_Of(SCALER_PIXEL_AA) == FAMILY_BASIC && Family_Of(SCALER_CATMULL_ROM) == FAMILY_BASIC
		&& Family_Of(SCALER_LANCZOS2_VEHICLES) == FAMILY_BASIC, "Off, Pixel AA and the kernels are fs_wscale's");
	Check(Family_Of(SCALER_XBR) == FAMILY_XBR && Family_Of(SCALER_XBR_NOBLEND) == FAMILY_XBR && Family_Of(SCALER_XBR_DEDITHER) == FAMILY_XBR
		&& Family_Of(SCALER_XBRZ) == FAMILY_XBRZ && Family_Of(SCALER_HQ2X) == FAMILY_HQX && Family_Of(SCALER_HQ4X) == FAMILY_HQX, "the edge and pattern scalers have their own shaders");
	Check(Mode(SCALER_NONE) == 0 && Mode(SCALER_PIXEL_AA) == 1 && Mode(SCALER_CATMULL_ROM) == 2 && Mode(SCALER_LANCZOS2) == 3
		&& Mode(SCALER_CATMULL_ROM_VEHICLES) == 2 && Mode(SCALER_LANCZOS2_VEHICLES) == 3, "fs_wscale modes: 0 standard, 1 Pixel AA, 2 Catmull-Rom, 3 Lanczos2");
	Check(Mode(SCALER_XBR_NOBLEND) == 0 && Mode(SCALER_XBR) == 1 && Mode(SCALER_XBR_DEDITHER) == 2, "fs_ws_xbr modes: 0 hard edges, 1 anti-aliased, 2 dither blend");
	Check(Mode(SCALER_HQ2X) == 2 && Mode(SCALER_HQ4X) == 4, "fs_ws_hqx takes the factor");
	bool vehicles = true;
	bool sharpening = true;
	bool snaps = !Snaps_Origin(SCALER_NONE) && !Snaps_Origin(SCALER_COUNT);
	for (int i = 0; i < SCALER_COUNT; i++) {
		vehicles = vehicles && Vehicles_Only(i) == (i == SCALER_CATMULL_ROM_VEHICLES || i == SCALER_LANCZOS2_VEHICLES);
		sharpening = sharpening && Takes_Sharpening(i) == (Family_Of(i) == FAMILY_BASIC);
		snaps = snaps && (i == SCALER_NONE || Snaps_Origin(i));
		Check(!Snaps_Origin(i, true), "zoom glides preserve the overlay origin");
	}
	Check(vehicles, "only the two vehicle variants are limited to voxel vehicles");
	Check(sharpening && !Takes_Sharpening(SCALER_XBR) && Takes_Sharpening(SCALER_NONE), "the sharpening goes with Off, Pixel AA and the kernels only");
	Check(snaps, "every experimental filter holds the scroll phase still; Off keeps today's sampling");

	// The snap: forward, below one screen pixel, onto a whole screen pixel.
	double const zooms[] = { 1.189207, 1.25, 1.414214, 1.5, 1.681793, 2.0, 2.378414, 3.0, 3.363586, 4.0 };
	bool snapped = true;
	bool small = true;
	for (double z : zooms) {
		for (int i = 0; i < 400; i++) {
			double const origin = i * 0.37 + (i % 3) * 13.0;
			double const s = Snap_Shift(origin, z);
			double const screen = (origin + s) * z;
			snapped = snapped && std::fabs(screen - std::round(screen)) < 1.0e-6;
			small = small && s >= 0.0 && s < 1.0 / z + 1.0e-9;
		}
	}
	Check(snapped, "the shifted origin times the zoom is a whole screen pixel at every zoom");
	Check(small, "the shift is forward and below one screen pixel");
	bool whole_zero = true;
	for (int i = 0; i < 100; i++) {
		whole_zero = whole_zero && Snap_Shift(i, 2.0) == 0.0 && Snap_Shift(i, 4.0) == 0.0 && Snap_Shift(i, 3.0) == 0.0;
	}
	Check(whole_zero, "a whole zoom on a whole origin is not shifted (point sampling as before)");
	Check(Snap_Shift(10.0, 0.0) == 0.0, "no zoom: no shift");

	// Coverage weights: a pixel inside one texel takes it whole; at a whole zoom every weight is 0 or 1.
	bool flat = true;
	for (double z : { 2.0, 3.0, 4.0 }) {
		for (int x = 0; x < 64; x++) {
			float const w = Coverage_Right((float)(17.0 + (x + 0.5) / z), (float)z);
			flat = flat && (w == 0.0f || w == 1.0f);
		}
	}
	Check(flat, "Pixel AA at a whole zoom copies texels (weights 0 or 1)");
	float edge = 0.0f;
	float const half = Coverage_Right(10.0f, 1.5f, &edge);
	Check(std::fabs(half - 0.5f) < 1.0e-5f && edge == 10.0f, "a pixel centred on a texel edge takes half of each texel");

	// The crawl, as a 1-D scroll of one map pixel per step.
	bool crawl_today = false;
	bool still = true;
	for (double z : { 1.189207, 1.414214, 1.5, 1.681793, 2.378414 }) {
		crawl_today = crawl_today || Crawl(z, false) > 10.0;
		still = still && Crawl(z, true) < 0.5;	// Under one 8-bit level: float rounding only.
	}
	Check(crawl_today, "without the snap a scroll step is not a rigid move at fractional zooms (the crawl)");
	Check(still, "with the snap every scroll step moves the picture rigidly by whole pixels");
	Check(Crawl(2.0, false) < 0.5 && Crawl(2.0, true) < 0.5, "at 2x scrolling was and stays rigid");

	// The Developer page's demo pictures: one Shell file per filter, named by the stored name.
	char file[64];
	Check(Demo_File(SCALER_NONE, file, sizeof(file)) && std::strcmp(file, "ZOOMDEMO_None.PNG") == 0, "Off's demo is ZOOMDEMO_None.PNG");
	Check(Demo_File(SCALER_XBRZ, file, sizeof(file)) && std::strcmp(file, "ZOOMDEMO_xBRZ.PNG") == 0, "a filter's demo carries its stored name");
	bool demo_unique = true;
	for (int i = 0; i < SCALER_COUNT; i++) {
		char a[64];
		demo_unique = demo_unique && Demo_File(i, a, sizeof(a));
		for (int j = i + 1; j < SCALER_COUNT; j++) {
			char b[64];
			demo_unique = demo_unique && Demo_File(j, b, sizeof(b)) && _stricmp(a, b) != 0;
		}
	}
	Check(demo_unique, "every filter has a demo file of its own, also on a case-blind file system");
	char tiny[8];
	Check(!Demo_File(SCALER_NONE, tiny, sizeof(tiny)) && tiny[0] == '\0', "a name that does not fit is refused, not cut");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
