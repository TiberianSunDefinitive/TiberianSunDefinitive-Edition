/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sun shadows on the ground (sunshadow.h): the sun state, the fine height map, the march on small maps, the colour scales, and the maps kept current from changed cells.

#include "sunshadow.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <random>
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

int const N = 48;
int const CLIFF_ROW = 28;			// North wall: rows at and beyond it (toward the sun, +Y) stand above the rest.

// A map from a height function, with its fine map.
struct Map
{
	std::vector<uint16_t> Cells;
	std::vector<uint16_t> Texels;

	explicit Map(std::function<float(int, int)> const & height)
	{
		Cells.assign(static_cast<size_t>(N) * N, 0);
		for (int y = 0; y < N; ++y) {
			for (int x = 0; x < N; ++x) {
				Cells[static_cast<size_t>(y) * N + x] = static_cast<uint16_t>(height(x, y) * SunShadow::OCC_SCALE);
			}
		}
		Texels.assign(static_cast<size_t>(N) * SunShadow::FINE * N * SunShadow::FINE, 0);
		SunShadow::Build_Fine(Cell_Field(), 0, 0, N, N, Texels.data(), N);
	}

	SunShadow::Field Cell_Field(void) const
	{
		SunShadow::Field f;
		f.W = N;
		f.H = N;
		f.Cells = Cells.data();
		return f;
	}

	SunShadow::Fine Fine(void) const
	{
		SunShadow::Fine f;
		f.Side = N;
		f.Texels = Texels.data();
		f.Cells = Cells.data();
		return f;
	}
};

Map North_Wall(float high)
{
	return Map([high](int, int y) { return y >= CLIFF_ROW ? high : 0.0f; });
}

float Cover(Map const & m, float x, float y, float z, SunShadow::State const & s)
{
	return SunShadow::Ground_Cover(m.Fine(), x, y, z, s);
}

// Cells north of the wall at which the shadow is at half strength, on the column through x.
float Reach(Map const & m, float x, SunShadow::State const & s)
{
	for (float k = 0.02f; k < 24.0f; k += 0.02f) {
		if (Cover(m, x, CLIFF_ROW - k, 0.0f, s) < 0.5f) {
			return k;
		}
	}
	return 24.0f;
}

void Test_State(void)
{
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	float const len = std::sqrt(s.SunX * s.SunX + s.SunY * s.SunY);
	Check(std::fabs(len - 1.0f) < 1.0e-4f, "sun direction is a unit vector");
	Check(s.SunY > 0.9f && s.SunX < 0.0f, "sun lies south-south-west; the painted shadows fall north-north-east");
	float mx, my;
	SunShadow::Map_Dir_From_Screen(1.0f, 0.0f, mx, my);
	Check(std::fabs(mx - 0.7071f) < 1.0e-3f && std::fabs(my + 0.7071f) < 1.0e-3f, "screen right is map north-east (+X, -Y)");
	SunShadow::Map_Dir_From_Screen(0.0f, -1.0f, mx, my);
	Check(mx < -0.5f && my < -0.5f, "screen up is map north-west");
	SunShadow::State const dusk = SunShadow::Make_State(true, 0.38f, 1.3f);
	Check(std::fabs(SunShadow::Shadow_Length(dusk, 100.0f) - 130.0f * SunShadow::CLIFF_TAN) < 0.01f, "shadow length is height x tan x stretch");
	Check(SunShadow::Shadow_Length(s, -5.0f) == 0.0f, "no negative length");
}

void Test_Fine_Map(void)
{
	Map const wall = North_Wall(416.0f);
	SunShadow::Fine const f = wall.Fine();
	Check(SunShadow::Fine_At(f, 20.5f, CLIFF_ROW - 0.13f) == 0.0f && std::fabs(SunShadow::Fine_At(f, 20.5f, CLIFF_ROW + 0.13f) - 416.0f) < 0.1f, "a straight wall: the fine field steps within an eighth of a cell of the border");
	Check(std::fabs(SunShadow::Fine_At(f, 20.5f, static_cast<float>(CLIFF_ROW)) - 208.0f) < 0.1f, "and is at half height on it");
	Check(SunShadow::Cell_At(f, 20.5f, CLIFF_ROW - 0.01f) == 0.0f && SunShadow::Cell_At(f, 20.5f, CLIFF_ROW + 0.01f) == 416.0f, "the cell heights step on the border");
	Check(SunShadow::Cell_At(f, -1.0f, 5.0f) == 0.0f && SunShadow::Cell_At(f, 5.0f, N + 2.0f) == 0.0f, "no height outside the map");
	// A ramp of one level a cell stays a slope.
	Map const ramp([](int, int y) { return 104.0f * static_cast<float>(std::max(0, y - 20)); });
	float const mid = SunShadow::Fine_At(ramp.Fine(), 20.5f, 24.0f);
	Check(std::fabs(mid - 364.0f) < 8.0f, "a ramp of one level a cell is left a slope");
	// A cliff line that runs diagonally over the cells is one line: along it the field's mid contour wanders less than a tenth of a cell.
	Map const diag([](int x, int y) { return (x + y >= 50) ? 416.0f : 0.0f; });
	float lo = 9.0f;
	float hi = -9.0f;
	for (float u = 16.0f; u < 30.0f; u += 0.07f) {
		// From the low side across the line x + y = 50 at (u, 50 - u): where half the height is passed.
		for (float k = -1.5f; k < 1.5f; k += 0.01f) {
			if (SunShadow::Fine_At(diag.Fine(), u + k * 0.7071f, 50.0f - u + k * 0.7071f) >= 208.0f) {
				lo = std::min(lo, k);
				hi = std::max(hi, k);
				break;
			}
		}
	}
	char what[112];
	std::snprintf(what, sizeof(what), "a diagonal cliff line is straight in the fine field (contour within %.2f cells)", hi - lo);
	Check(hi - lo < 0.2f, what);
	// A part rebuilt alone equals the whole.
	std::vector<uint16_t> part(wall.Texels.size(), 0);
	SunShadow::Build_Fine(wall.Cell_Field(), 0, 0, N, N, part.data(), N);
	std::vector<uint16_t> cells = wall.Cells;
	cells[static_cast<size_t>(10) * N + 10] = static_cast<uint16_t>(416.0f * SunShadow::OCC_SCALE);
	SunShadow::Field changed = wall.Cell_Field();
	changed.Cells = cells.data();
	SunShadow::Build_Fine(changed, 9, 9, 12, 12, part.data(), N);
	std::vector<uint16_t> whole(wall.Texels.size(), 0);
	SunShadow::Build_Fine(changed, 0, 0, N, N, whole.data(), N);
	Check(part == whole, "rebuilding the cells round a change gives the whole map's values");
}

void Test_Flat_And_Off(void)
{
	Map const flat([](int, int) { return 208.0f; });
	SunShadow::State const s = SunShadow::Make_State(true, 0.3f, 1.3f);
	Check(Cover(flat, 10.5f, 10.5f, 208.0f, s) == 0.0f, "level ground is not shaded");
	Check(std::fabs(SunShadow::Ground_Factor(s, 0.0f) - 1.0f) < 1.0e-5f, "and not scaled");
	SunShadow::State off = s;
	off.On = false;
	Map const m = North_Wall(416.0f);
	Check(SunShadow::Sprite_Deficit(off, m.Fine(), 20.5f, CLIFF_ROW - 0.5f) == 0.0f, "off: objects take no shade");
	Check(SunShadow::Sprite_Deficit(s, SunShadow::Fine(), 20.5f, CLIFF_ROW - 0.5f) == 0.0f, "no map: objects take no shade");
}

void Test_Foot_Line(void)
{
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	// Wall turned away from the sun (its foot on the north side).
	Map const north = North_Wall(416.0f);
	Check(Cover(north, 20.5f, CLIFF_ROW - 0.01f, 0.0f, noon) == 1.0f && Cover(north, 20.3f, CLIFF_ROW - 0.4f, 0.0f, noon) == 1.0f, "the shadow of a wall turned from the sun begins on its foot line");
	Check(std::fabs(SunShadow::Ground_Factor(noon, Cover(north, 20.5f, CLIFF_ROW - 0.2f, 0.0f, noon)) - 0.5f) < 1.0e-4f, "and is as dark as the hour's darkness there");
	Check(Cover(north, 20.5f, CLIFF_ROW + 0.5f, 416.0f, noon) == 0.0f && Cover(north, 20.5f, CLIFF_ROW + 0.01f, 416.0f, noon) == 0.0f, "the top of the cliff stays lit up to its edge");
	// Wall turned to the sun (its foot on the south side).
	Map const south([](int, int y) { return y < 20 ? 416.0f : 0.0f; });
	bool lit = true;
	for (float k = 0.005f; k < 3.0f; k += 0.005f) {
		lit = lit && Cover(south, 20.37f, 20.0f + k, 0.0f, noon) == 0.0f;
	}
	Check(lit, "no shadow at the foot of a wall turned to the sun");
	// Wall the sun grazes from behind (a face toward +X, the south-east faces of the view): grazing cast is attenuated and softened, fading cleanly past the band without a razor wedge or corner cutoff.
	Map const east([](int x, int) { return x < 20 ? 416.0f : 0.0f; });
	float const want = (416.0f - SunShadow::BIAS) * noon.Tan * -noon.SunX / 256.0f;
	float const east_foot = Cover(east, 20.01f, 20.4f, 0.0f, noon);
	float const east_mid = Cover(east, 20.0f + want * 0.7f, 20.4f, 0.0f, noon);
	float const east_out = Cover(east, 20.0f + want * 1.25f, 20.4f, 0.0f, noon);
	char what[128];
	std::snprintf(what, sizeof(what), "a wall the sun grazes from behind attenuates and softens across its foot (%.3f -> %.3f -> %.3f)", east_foot, east_mid, east_out);
	Check(east_foot > 0.10f && east_foot < 0.45f && east_mid > east_out && east_out == 0.0f, what);
	// South-west corner of an east wall fades smoothly at the tip instead of leaving a razor corner cutoff.
	Map const east_corner([](int x, int y) { return (x < 20 && y <= 24) ? 416.0f : 0.0f; });
	Check(Cover(east_corner, 20.1f, 24.0f, 0.0f, noon) < east_foot * 0.5f && Cover(east_corner, 20.1f, 21.0f, 0.0f, noon) > 0.10f, "an east wall's corner tip fades gently instead of cutting off sharply");
	// The same wall seen from the other side: the sun grazes its face, nothing at the foot.
	Map const west([](int x, int) { return x >= 20 ? 416.0f : 0.0f; });
	lit = true;
	for (float k = 0.005f; k < 2.0f; k += 0.005f) {
		lit = lit && Cover(west, 20.0f - k, 20.4f, 0.0f, noon) == 0.0f;
	}
	Check(lit, "no shadow at the foot of a wall the sun grazes from the front");
}

void Test_Diagonal_Cliffs(void)
{
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	// High toward -X -Y: the cliff looks south, at the sun, and its foot line is a staircase of cell borders. Every point of the low cells is lit, the notches too.
	Map const south([](int x, int y) { return (x + y < 44) ? 416.0f : 0.0f; });
	float worst = 0.0f;
	for (int y = 14; y < 30; ++y) {
		for (int x = 14; x < 30; ++x) {
			if (x + y < 44) {
				continue;
			}
			for (float fy = 0.05f; fy < 1.0f; fy += 0.1f) {
				for (float fx = 0.05f; fx < 1.0f; fx += 0.1f) {
					worst = std::max(worst, Cover(south, x + fx, y + fy, 0.0f, noon));
				}
			}
		}
	}
	Check(worst == 0.0f, "a diagonal cliff turned to the sun: the low ground is lit into every notch");
	// The inner corner of each notch, where the two walls of the staircase meet: ground and the foot of the face, a little to either side.
	SunShadow::State const dusk = SunShadow::Make_State(true, 0.38f, 1.3f);
	worst = 0.0f;
	for (int i = 16; i < 28; ++i) {
		for (float dx = -0.04f; dx < 0.05f; dx += 0.02f) {
			for (float dy = -0.04f; dy < 0.05f; dy += 0.02f) {
				for (float z : { 0.0f, 4.0f, 8.0f, 40.0f, 200.0f, 400.0f }) {
					worst = std::max(worst, SunShadow::Face_Cover(south.Fine(), i + 1.0f + dx, 44.0f - i + dy, z, noon));
					worst = std::max(worst, SunShadow::Face_Cover(south.Fine(), i + 1.0f + dx, 44.0f - i + dy, z, dusk));
				}
			}
		}
	}
	Check(worst == 0.0f, "and so is the face at the inner corner of every notch, from its foot up");
	// High toward -X +Y: the cliff looks east, away from the sun. Shade in every notch, and a far edge with no cell steps.
	Map const east([](int x, int y) { return (y - x > 0) ? 416.0f : 0.0f; });
	bool notch = true;
	for (int c = 14; c < 30; ++c) {
		notch = notch && Cover(east, c + 0.05f, c + 0.95f, 0.0f, noon) == 1.0f && Cover(east, c + 0.5f, c + 0.5f, 0.0f, noon) == 1.0f;
	}
	Check(notch, "a diagonal cliff turned from the sun: shade begins in every notch of its foot line");
	float lo = 99.0f;
	float hi = 0.0f;
	for (float u = 16.0f; u < 28.0f; u += 0.11f) {
		// From the cliff line outward along (1, -1): where the cover passes one half.
		for (float k = 0.5f; k < 9.0f; k += 0.01f) {
			if (Cover(east, u + k * 0.7071f, u - k * 0.7071f, 0.0f, noon) < 0.5f) {
				lo = std::min(lo, k);
				hi = std::max(hi, k);
				break;
			}
		}
	}
	char what[112];
	std::snprintf(what, sizeof(what), "its shadow's far edge is one line (%.2f to %.2f cells from the cliff line)", lo, hi);
	Check(hi - lo < 0.25f && lo > 1.0f, what);
}

void Test_Length(void)
{
	Map const m = North_Wall(416.0f);
	float const noon = Reach(m, 20.3f, SunShadow::Make_State(true, 0.5f, 1.0f));
	float const dusk = Reach(m, 20.3f, SunShadow::Make_State(true, 0.38f, 1.3f));
	float const low = Reach(m, 20.3f, SunShadow::Make_State(true, 0.5f, 0.5f));
	char what[112];
	std::snprintf(what, sizeof(what), "a four level cliff's shadow reaches %.2f cells at 0.5x, %.2f at 1.0x, %.2f at 1.3x", low, noon, dusk);
	Check(low < noon && noon < dusk && noon > 1.8f && noon < 2.4f, what);
	Check(std::fabs(dusk / noon - 1.3f) < 0.06f, "and grows by the hour's stretch");
	Map const tall = North_Wall(1248.0f);
	Check(Reach(tall, 20.3f, SunShadow::Make_State(true, 0.5f, 1.0f)) > 3.0f * noon, "a taller cliff throws a longer shadow");
	// The same shadow at every column: no cell pattern along a straight wall.
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	float lo = 99.0f;
	float hi = 0.0f;
	for (float x = 14.0f; x < 30.0f; x += 0.07f) {
		float const r = Reach(m, x, s);
		lo = std::min(lo, r);
		hi = std::max(hi, r);
	}
	std::snprintf(what, sizeof(what), "the far edge along a straight wall is straight (%.2f to %.2f cells)", lo, hi);
	Check(hi - lo < 0.05f, what);
}

void Test_Receiver_Height(void)
{
	// A terrace two levels up, three cells wide, below a six level cliff: the shadow lies on the terrace at the terrace's height, shorter than on the low ground.
	Map const m([](int, int y) { return y >= CLIFF_ROW ? 624.0f : (y >= CLIFF_ROW - 3 ? 208.0f : 0.0f); });
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	Check(Cover(m, 20.5f, CLIFF_ROW - 0.5f, 208.0f, s) == 1.0f, "a terrace under a cliff is shaded at its own height");
	float const terrace_end = (624.0f - 208.0f - SunShadow::BIAS) * s.Tan / 256.0f;
	Check(Cover(m, 20.5f, CLIFF_ROW - terrace_end - 0.4f, 208.0f, s) == 0.0f && Cover(m, 20.5f, CLIFF_ROW - terrace_end + 0.7f, 208.0f, s) > 0.95f, "and the shadow ends on it where the height above the terrace puts it");
	Check(Cover(m, 20.5f, CLIFF_ROW - 3.1f, 0.0f, s) == 1.0f && Cover(m, 20.5f, CLIFF_ROW - 4.5f, 0.0f, s) == 0.0f, "below the terrace's own wall the low ground is shaded again, as far as that wall's height reaches");
}

void Test_Scales(void)
{
	Map const m = North_Wall(416.0f);
	SunShadow::State const night = SunShadow::Make_State(true, 0.25f, 1.0f);
	float const foot = Cover(m, 20.5f, CLIFF_ROW - 0.5f, 0.0f, night);
	Check(std::fabs(SunShadow::Ground_Factor(night, foot) - 0.75f) < 1.0e-4f, "at night the foot keeps three quarters of its light (darkness 0.25)");
	SunShadow::State const storm = SunShadow::Make_State(true, 0.1f, 1.0f);
	Check(std::fabs(SunShadow::Ground_Factor(storm, foot) - 0.9f) < 1.0e-4f, "and nine tenths under heavy cloud (darkness 0.1)");
	SunShadow::State deep = night;
	deep.Dark = 0.95f;
	Check(SunShadow::Ground_Factor(deep, 1.0f) == SunShadow::FACTOR_MIN && SunShadow::Ground_Factor(deep, 0.0f) == 1.0f, "the scale never lifts the ground and never falls below the floor");
}

void Test_Sides_Edge_And_Shroud(void)
{
	Map const m = North_Wall(416.0f);
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.3f);
	Check(Cover(m, 20.5f, N - 0.5f, 416.0f, s) == 0.0f, "the map edge adds no occluder");
	// Unpopulated (zero-height) regions cast nothing, while a full terrain height field casts cliff shadows
	// across revealed low ground regardless of whether the cliff itself is under shroud.
	Map const empty([](int, int) { return 0.0f; });
	Check(Cover(empty, 20.5f, CLIFF_ROW - 0.5f, 0.0f, s) == 0.0f, "empty (zero height) ground casts nothing");
	Check(Cover(m, 20.5f, CLIFF_ROW - 0.5f, 0.0f, s) == 1.0f, "shroud-invariant cliff height casts full shadow onto low ground");
	Map const low = North_Wall(90.0f);
	Check(Cover(low, 20.5f, CLIFF_ROW - 0.02f, 0.0f, s) == 0.0f, "a step lower than the bias throws no shadow");
	Map const level = North_Wall(104.0f);
	bool none = true;
	for (float k = 0.005f; k < 2.0f; k += 0.005f) {
		none = none && Cover(level, 20.5f, CLIFF_ROW - k, 0.0f, s) == 0.0f;
	}
	Check(none, "nor does a one level step, at the longest shadow of the day");
	Map const ramp([](int, int y) { return 104.0f * static_cast<float>(std::clamp(y - 20, 0, 6)); });
	none = true;
	for (float y = 14.0f; y < 27.0f; y += 0.05f) {
		float const z = SunShadow::Cell_At(ramp.Fine(), 20.5f, y);
		none = none && Cover(ramp, 20.5f, y, z, s) == 0.0f;
	}
	Check(none, "nor a ramp of one level a cell, on its cells or below it");
	// A cell the shroud test hides holds zero, though its tile is drawn at its height: its neighbours do not shade it.
	Map const hidden([](int x, int y) { return (y >= CLIFF_ROW && !(x == 20 && y == 34)) ? 416.0f : 0.0f; });
	Check(Cover(hidden, 20.5f, 34.5f, 416.0f, s) == 0.0f, "a hidden cell drawn at its own height is not shaded by its neighbours");
}

void Test_Faces(void)
{
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	Map const east([](int x, int) { return x < 20 ? 416.0f : 0.0f; });
	float const grazed = SunShadow::Face_Cover(east.Fine(), 20.0f, 20.4f, 200.0f, noon);
	Check(grazed > 0.05f && grazed < 0.2f, "a face the sun grazes from behind (east) takes a little shade of its own, no block");
	Map const north([](int, int y) { return y >= 20 ? 416.0f : 0.0f; });
	Check(SunShadow::Face_Turned(0.0f, -1.0f, noon) == SunShadow::FACE_SHARE && SunShadow::Face_Cover(north.Fine(), 20.4f, 20.0f, 200.0f, noon) == 1.0f, "a face the sun is wholly behind takes the whole share, and lies in its cliff's shadow");
	bool eases = true;
	float last = 0.0f;
	for (int a = 0; a <= 180; ++a) {
		float const t = 3.14159265f * static_cast<float>(a) / 180.0f;
		float const v = SunShadow::Face_Turned(noon.SunX * std::cos(t) - noon.SunY * std::sin(t), noon.SunX * std::sin(t) + noon.SunY * std::cos(t), noon);
		eases = eases && v >= last - 1.0e-6f && v - last < 0.05f;
		last = v;
	}
	Check(eases && last == SunShadow::FACE_SHARE, "a face's own shade grows smoothly as it turns from the sun, a degree at a time");
	Check(SunShadow::Turn_Weight(0.02f) == SunShadow::TURN_FLOOR && SunShadow::Turn_Weight(0.5f) == 1.0f && SunShadow::Turn_Weight(0.2f) > SunShadow::TURN_FLOOR && SunShadow::Turn_Weight(0.2f) < 1.0f, "painted crevices keep a share of a face's own shade, lit rock takes all of it");
	Check(SunShadow::Face_Cover(east.Fine(), 20.0f, 20.4f, 480.0f, noon) == 0.0f, "a rock above the cliff's top is not");
	Map const south([](int, int y) { return y < 20 ? 416.0f : 0.0f; });
	Check(SunShadow::Face_Cover(south.Fine(), 20.4f, 20.0f, 200.0f, noon) == 0.0f, "a face turned to the sun is lit");
	Map const diag([](int x, int y) { return (x + y < 44) ? 416.0f : 0.0f; });
	bool lit = true;
	for (int i = 18; i < 26; ++i) {
		// Cell (i, 43 - i) is high: its wall toward +Y lies on y = 44 - i, the wall of the next step toward +X on x = i + 1.
		lit = lit && SunShadow::Face_Cover(diag.Fine(), i + 0.5f, 44.0f - i, 200.0f, noon) < 0.05f;
		lit = lit && SunShadow::Face_Cover(diag.Fine(), i + 1.0f, 43.5f - i, 200.0f, noon) < 0.05f;
	}
	Check(lit, "a diagonal cliff turned to the sun is lit on both walls of its staircase");
	// Snow and ice cliff lines run in steps two cells long: each step's east wall must not be shaded as an east face (the slabs of 26.12.2).
	Map const steps([](int x, int y) { return (x / 2 + y / 2 < 22) ? 416.0f : 0.0f; });
	float worst_step = 0.0f;
	for (int a = 8; a < 14; ++a) {
		int const b = 21 - a;
		for (float o : { 0.5f, 1.0f, 1.5f }) {
			worst_step = std::max(worst_step, SunShadow::Face_Cover(steps.Fine(), 2.0f * a + 2.0f, 2.0f * b + o, 200.0f, noon));
			worst_step = std::max(worst_step, SunShadow::Face_Cover(steps.Fine(), 2.0f * a + o, 2.0f * b + 2.0f, 200.0f, noon));
		}
	}
	std::printf("  worst own shade on a two-cell staircase: %.3f\n", worst_step);
	Check(worst_step < 0.15f, "a diagonal cliff of two-cell steps is lit on the east walls of its steps too");
	// A lit face under another cliff's shadow: shaded at its foot, lit above the shadow.
	Map const corner([](int, int y) { return (y < 20) ? 416.0f : ((y >= 23) ? 1248.0f : 0.0f); });
	Check(SunShadow::Face_Cover(corner.Fine(), 20.4f, 20.0f, 60.0f, noon) == 1.0f, "a lit face takes another cliff's shadow at its foot");
	Map const far_cliff([](int, int y) { return (y < 20) ? 416.0f : ((y >= 23) ? 832.0f : 0.0f); });
	Check(SunShadow::Face_Cover(far_cliff.Fine(), 20.4f, 20.0f, 60.0f, noon) > SunShadow::Face_Cover(far_cliff.Fine(), 20.4f, 20.0f, 380.0f, noon), "and less of it higher up");
	// The raised part of a ramp is ground, not a face.
	Map const ramp([](int x, int) { return 104.0f * static_cast<float>(std::clamp(24 - x, 0, 6)); });
	Check(SunShadow::Face_Cover(ramp.Fine(), 21.0f, 20.4f, 364.0f, noon) == 0.0f, "the raised part of a ramp is not a face");
	// A bridge head's image stands on the cell border like a face (its rail end 100 to 170 leptons below the deck): no shade of its own, other cliffs' shadows as the deck takes them.
	Map const head([](int x, int y) { return (y >= 26) ? 1248.0f : (x < 20 ? 416.0f : 0.0f); });
	bool lit_piece = true;
	bool dark_face = true;
	for (float z : { 60.0f, 150.0f, 250.0f, 300.0f }) {
		lit_piece = lit_piece && SunShadow::Face_Cover(head.Fine(), 20.0f, 10.5f, z, noon, true) == 0.0f;
		dark_face = dark_face && SunShadow::Face_Cover(head.Fine(), 20.0f, 10.5f, z, noon, false) > 0.05f;
	}
	Check(lit_piece && dark_face, "a bridge head's rail end and abutment take no face shade where a cliff face does");
	Check(SunShadow::Face_Cover(head.Fine(), 20.0f, 10.5f, 4.0f, noon, true) > 0.10f
		&& SunShadow::Face_Cover(head.Fine(), 20.0f, 10.5f, 4.0f, noon, true) <= 0.45f
		&& SunShadow::Face_Cover(south.Fine(), 20.4f, 20.0f, 4.0f, noon, true) == 0.0f,
		"a bridge head's ground foot eases into the adjacent wall cast without shading sunlit banks");
	Check(SunShadow::Face_Cover(head.Fine(), 20.0f, 24.5f, 250.0f, noon, true) == 1.0f && SunShadow::Face_Cover(head.Fine(), 19.5f, 24.5f, 416.0f, noon, true) == 1.0f, "and a taller cliff's shadow as the deck beside them does");
}

void Test_Object_Shade(void)
{
	Map const m = North_Wall(416.0f);
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	float const in = SunShadow::Sprite_Deficit(s, m.Fine(), 20.5f, CLIFF_ROW - 0.5f);
	float const out = SunShadow::Sprite_Deficit(s, m.Fine(), 20.5f, 5.5f);
	Check(std::fabs(in - 0.4f) < 1.0e-4f && out == 0.0f, "an object in the shadow loses 0.8 x the darkness, one in the sun nothing");
	Check(SunShadow::Sprite_Deficit(s, m.Fine(), 20.5f, CLIFF_ROW + 0.5f) == 0.0f, "an object on the cliff's top stands in the sun");
	float worst = 0.0f;
	float prev = SunShadow::Sprite_Deficit(s, m.Fine(), 20.5f, 8.0f);
	for (float y = 8.0f; y < CLIFF_ROW - 0.05f; y += 0.05f) {
		float const d = SunShadow::Sprite_Deficit(s, m.Fine(), 20.5f, y);
		worst = std::max(worst, std::fabs(d - prev));
		prev = d;
	}
	char what[112];
	std::snprintf(what, sizeof(what), "the shade is continuous in position (largest step %.3f per 0.05 cell)", worst);
	Check(worst < 0.15f, what);
	SunShadow::State const night = SunShadow::Make_State(true, 0.25f, 1.0f);
	Check(SunShadow::Sprite_Deficit(night, m.Fine(), 20.5f, CLIFF_ROW - 0.5f) < in, "moonlit shadows are lighter than sunlit ones");
}

void Test_Edge_And_Reach(void)
{
	// The edge of the shadow: one soft fall, no bands from the march's steps, never darker again farther out.
	Map const m = North_Wall(416.0f);
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	float worst = 0.0f;
	float rise = 0.0f;
	float prev = Cover(m, 20.3f, CLIFF_ROW - 0.1f, 0.0f, s);
	for (float k = 0.15f; k < 8.0f; k += 0.05f) {
		float const occ = Cover(m, 20.3f, CLIFF_ROW - k, 0.0f, s);
		worst = std::max(worst, std::fabs(occ - prev));
		rise = std::max(rise, occ - prev);
		prev = occ;
	}
	char what[112];
	std::snprintf(what, sizeof(what), "the shadow's edge falls in steps of at most %.2f per 0.05 cell", worst);
	Check(worst < 0.18f, what);
	Check(rise < 0.02f, "and the shadow never darkens again away from the cliff");
	// Penumbra width stays soft even for a close two-level cliff shadow.
	Map const two = North_Wall(208.0f);
	float two_lo = 99.0f;
	float two_hi = 0.0f;
	for (float k = 0.05f; k < 2.0f; k += 0.01f) {
		float const occ = Cover(two, 20.5f, CLIFF_ROW - k, 0.0f, s);
		if (occ < 0.95f && k < two_lo) {
			two_lo = k;
		}
		if (occ > 0.05f) {
			two_hi = k;
		}
	}
	Check(two_hi - two_lo > 0.20f, "a close two-level cliff keeps a softened penumbra band");
	// A twelve level cliff at the longest shadow of the day: still whole 8 cells out, inside the march.
	Map const tall = North_Wall(1248.0f);
	SunShadow::State const dusk = SunShadow::Make_State(true, 0.38f, 1.3f);
	Check(Cover(tall, 30.5f, CLIFF_ROW - 8.0f, 0.0f, dusk) > 0.98f, "a twelve level cliff's dusk shadow is whole 8 cells out");
	Check(Cover(tall, 30.5f, CLIFF_ROW - 13.0f, 0.0f, dusk) == 0.0f, "and gone 13 cells out");
	Check(Cover(tall, 30.5f, CLIFF_ROW - 5.0f, 0.0f, s) > 0.98f, "and its noon shadow 5 cells out");
}

void Test_Reach(void)
{
	// The reach map may end a march before it starts only where the march would find nothing, at every stretch it allows for.
	std::vector<Map> maps;
	maps.push_back(North_Wall(416.0f));
	maps.push_back(North_Wall(1248.0f));
	maps.emplace_back([](int x, int y) { return (y - x > 0) ? 416.0f : 0.0f; });
	maps.emplace_back([](int x, int y) { return (x + y < 44) ? 832.0f : 0.0f; });
	maps.emplace_back([](int x, int) { return x < 20 ? 416.0f : 0.0f; });
	maps.emplace_back([](int, int y) { return y >= CLIFF_ROW ? 624.0f : (y >= CLIFF_ROW - 3 ? 208.0f : 0.0f); });
	maps.emplace_back([](int x, int y) { return (x == 30 && y == 30) ? 1040.0f : ((x * 7 + y * 13) % 11 == 0 ? 208.0f : 0.0f); });
	bool safe = true;
	bool same = true;
	int skipped = 0;
	int total = 0;
	int shorter = 0;
	int gained = 0;
	for (Map const & m : maps) {
		std::vector<uint16_t> high(static_cast<size_t>(N) * N, 0);
		std::vector<uint16_t> reach(static_cast<size_t>(N) * N, 0);
		SunShadow::Build_High(m.Cell_Field(), 0, 0, N, N, high.data(), N);
		SunShadow::Build_Reach(high.data(), 0, 0, N, N, reach.data(), N);
		for (float stretch : { 1.0f, 1.3f, SunShadow::REACH_STRETCH }) {
			SunShadow::State const s = SunShadow::Make_State(true, 0.5f, stretch);
			for (float y = 0.3f; y < N; y += 0.43f) {
				for (float x = 0.3f; x < N; x += 0.47f) {
					for (float z : { 0.0f, 150.0f, 416.0f }) {
						bool const skip = SunShadow::Reach_Skips(reach.data(), N, static_cast<int>(x), static_cast<int>(y), z);
						total++;
						skipped += skip ? 1 : 0;
						float const whole = SunShadow::Horizon_Slope(m.Fine(), x, y, z, s);
						if (skip && whole * s.Tan > 1.0f - SunShadow::SOFT) {
							safe = false;
						}
						if (!skip) {
							// The march ended where the reach allows loses no shadow. It may find one the whole march misses: the halvings then stand round a near sample instead of a far one that shades nothing.
							float const room = static_cast<float>(reach[static_cast<size_t>(y) * N + static_cast<size_t>(x)]) / SunShadow::OCC_SCALE - z - SunShadow::BIAS;
							float const limit = SunShadow::March_Limit(room, s.Tan);
							shorter += limit < 6000.0f ? 1 : 0;
							float const cut = SunShadow::Horizon_Slope(m.Fine(), x, y, z, s, limit);
							float const delta = SunShadow::Occlusion(cut, s.Tan) - SunShadow::Occlusion(whole, s.Tan);
							if (delta < -0.02f) {
								same = false;
							}
							gained += delta > 0.02f ? 1 : 0;
						}
						// A receiver the bilinear read of the reach takes from the cell beside it, and a face's ray start.
						if (skip && (SunShadow::Horizon_Slope(m.Fine(), x + 0.4f, y - 0.4f, z, s) * s.Tan > 1.0f - SunShadow::SOFT && SunShadow::Reach_Skips(reach.data(), N, static_cast<int>(x + 0.4f), static_cast<int>(y - 0.4f), z))) {
							safe = false;
						}
					}
				}
			}
		}
	}
	char what[112];
	std::snprintf(what, sizeof(what), "the reach map never skips a receiver the march would shade (%d of %d skipped)", skipped, total);
	Check(safe && skipped > total / 4, what);
	std::snprintf(what, sizeof(what), "a march ended where the reach allows loses no shadow (%d ended early, %d found more)", shorter, gained);
	Check(same && shorter > total / 8 && gained < total / 1000, what);
	// A change rebuilt in part equals the whole: the cells round it, then the reach of the cells that look toward it.
	Map const before = North_Wall(416.0f);
	std::vector<uint16_t> cells = before.Cells;
	cells[static_cast<size_t>(20) * N + 30] = static_cast<uint16_t>(832.0f * SunShadow::OCC_SCALE);
	SunShadow::Field changed = before.Cell_Field();
	changed.Cells = cells.data();
	std::vector<uint16_t> high(static_cast<size_t>(N) * N, 0);
	std::vector<uint16_t> reach(static_cast<size_t>(N) * N, 0);
	SunShadow::Build_High(before.Cell_Field(), 0, 0, N, N, high.data(), N);
	SunShadow::Build_Reach(high.data(), 0, 0, N, N, reach.data(), N);
	SunShadow::Build_High(changed, 30 - 2, 20 - 2, 31 + 2, 21 + 2, high.data(), N);
	SunShadow::State const sun = SunShadow::Make_State(true, 0.5f, 1.0f);
	int const far_x = static_cast<int>(std::lround(-sun.SunX * static_cast<float>(SunShadow::REACH_CELLS)));
	int const far_y = static_cast<int>(std::lround(-sun.SunY * static_cast<float>(SunShadow::REACH_CELLS)));
	SunShadow::Build_Reach(high.data(), std::min(30 - 3, 30 - 3 + far_x), std::min(20 - 3, 20 - 3 + far_y), std::max(31 + 3, 31 + 3 + far_x), std::max(21 + 3, 21 + 3 + far_y), reach.data(), N);
	std::vector<uint16_t> high_all(static_cast<size_t>(N) * N, 0);
	std::vector<uint16_t> reach_all(static_cast<size_t>(N) * N, 0);
	SunShadow::Build_High(changed, 0, 0, N, N, high_all.data(), N);
	SunShadow::Build_Reach(high_all.data(), 0, 0, N, N, reach_all.data(), N);
	Check(high == high_all && reach == reach_all, "rebuilding the reach round a change gives the whole map's values");
}

void Test_Pack(void)
{
	SunShadow::State const s = SunShadow::Make_State(true, 0.4f, 1.2f);
	float u[16];
	SunShadow::Pack_Uniforms(s, 256, true, u);
	Check(u[0] == 1.0f && u[4] == s.Tan && u[6] == 0.4f && u[10] == SunShadow::BIAS, "uniforms carry the state");
	Check(u[3] == SunShadow::MARCH_GROW && u[5] == static_cast<float>(SunShadow::MARCH_LINEAR) && u[11] == SunShadow::SOFT, "and the march");
	Check(u[12] == 1.0f / 256.0f && u[13] == SunShadow::FACE_PUSH && u[7] == SunShadow::FACE_SHARE, "and the map's size and the faces");
	Check(u[14] == SunShadow::Reach_Fall() * SunShadow::REACH_SLACK && u[15] > 0.0f, "the reach map is used at a stretch it allows for");
	float v[16];
	SunShadow::Pack_Uniforms(SunShadow::Make_State(true, 0.4f, 2.0f), 256, true, v);
	Check(v[14] == 0.0f, "and not beyond");
	SunShadow::Pack_Uniforms(s, 256, false, v);
	Check(v[14] == 0.0f, "nor without one");
	Check(SunShadow::March_Limit(320.0f, SunShadow::CLIFF_TAN) <= 4.5f * 256.0f && SunShadow::March_Limit(320.0f, SunShadow::CLIFF_TAN * SunShadow::REACH_STRETCH) > 6400.0f, "a four level cliff ends the noon march 4.5 cells out; at the longest stretch nothing ends it");
	SunShadow::State off = s;
	off.On = false;
	SunShadow::Pack_Uniforms(off, 256, true, u);
	Check(u[0] == 0.0f, "off packs zero");
	SunShadow::Pack_Uniforms(s, 0, true, u);
	Check(u[0] == 0.0f, "no map packs zero");
}


// A field of ground heights on a square grid, with the terrain a reveal uncovers.
struct Land
{
	int W;
	std::vector<uint16_t> Cells;

	explicit Land(int w) : W(w), Cells(static_cast<size_t>(w) * w, 0) {}

	SunShadow::Field Field(void) const
	{
		SunShadow::Field f;
		f.W = W;
		f.H = W;
		f.Cells = Cells.data();
		return f;
	}

	// Plateaus, a diagonal cliff line, a ramp and a tall pillar: levels x 104 leptons.
	static uint16_t Terrain(int x, int y)
	{
		int level = 1;
		if (x + y > 150) {
			level = 5;
		}
		if (x > 40 && x < 70 && y > 30 && y < 60) {
			level = 4;
		}
		if (y > 90 && y < 100) {
			level = 1 + (y - 90) / 2;
		}
		if (x == 100 && y == 20) {
			level = 12;
		}
		if ((x * 7 + y * 13) % 23 == 0) {
			level += 2;
		}
		return static_cast<uint16_t>(static_cast<float>(level) * 104.0f * SunShadow::OCC_SCALE);
	}
};

// What the texture holds: it takes only the rectangles the maps report.
struct Mirror
{
	int Side = 0;
	std::vector<uint16_t> Texels;
	std::vector<uint16_t> Reach;
	int Uploaded = 0;		// Cells of the last Take.

	void Take(SunShadow::Ground & g)
	{
		if (Side != g.Side) {
			Side = g.Side;
			Texels.assign(g.Texels.size(), 0xFFFF);
			Reach.assign(g.Reach.size(), 0xFFFF);
		}
		Uploaded = 0;
		size_t const n = static_cast<size_t>(Side) * SunShadow::FINE;
		for (SunShadow::Rect const & r : g.Dirty) {
			Uploaded += (r.X1 - r.X0) * (r.Y1 - r.Y0);
			for (int y = r.Y0; y < r.Y1; ++y) {
				for (int x = r.X0; x < r.X1; ++x) {
					Reach[static_cast<size_t>(y) * Side + x] = g.Reach[static_cast<size_t>(y) * Side + x];
					for (int j = 0; j < SunShadow::FINE; ++j) {
						for (int i = 0; i < SunShadow::FINE; ++i) {
							size_t const t = (static_cast<size_t>(y) * SunShadow::FINE + j) * n + static_cast<size_t>(x) * SunShadow::FINE + i;
							Texels[t] = g.Texels[t];
						}
					}
				}
			}
		}
		g.Dirty.clear();
	}

	bool Same(SunShadow::Ground const & g) const
	{
		return Side == g.Side && Texels == g.Texels && Reach == g.Reach;
	}
};

// True when the maps equal what the whole builders make of the land's cells inside the maps' side.
bool Equals_Whole(SunShadow::Ground const & g, Land const & land)
{
	int const side = g.Side;
	std::vector<uint16_t> cells(static_cast<size_t>(side) * side, 0);
	for (int y = 0; y < std::min(side, land.W); ++y) {
		for (int x = 0; x < std::min(side, land.W); ++x) {
			cells[static_cast<size_t>(y) * side + x] = land.Cells[static_cast<size_t>(y) * land.W + x];
		}
	}
	SunShadow::Field f;
	f.W = side;
	f.H = side;
	f.Cells = cells.data();
	std::vector<uint16_t> texels(g.Texels.size(), 0);
	std::vector<uint16_t> high(cells.size(), 0);
	std::vector<uint16_t> reach(cells.size(), 0);
	SunShadow::Build_Fine(f, 0, 0, side, side, texels.data(), side);
	SunShadow::Build_High(f, 0, 0, side, side, high.data(), side);
	SunShadow::Build_Reach(high.data(), 0, 0, side, side, reach.data(), side);
	return cells == g.Cells && texels == g.Texels && high == g.High && reach == g.Reach;
}

void Test_Cell_Builders(void)
{
	// Fine_Cell and the early end of Reach_Cell give the plain builders' values on level ground, slopes, cliffs and noise, the map's edges included.
	std::mt19937 rng(1282);
	bool fine_same = true;
	bool reach_same = true;
	for (int round = 0; round < 4; ++round) {
		int const side = 40;
		std::vector<uint16_t> cells(static_cast<size_t>(side) * side, 0);
		for (int y = 0; y < side; ++y) {
			for (int x = 0; x < side; ++x) {
				uint16_t v = Land::Terrain(x * 3 + round * 17, y * 3);
				if (round == 1) {
					v = static_cast<uint16_t>(rng() % 30000);
				} else if (round == 2) {
					v = static_cast<uint16_t>(((x / 9 + y / 7) % 3) * 3331 + 17);
				} else if (round == 3) {
					v = (x > 5 && y < 30) ? uint16_t(65535) : uint16_t(1);
				}
				cells[static_cast<size_t>(y) * side + x] = v;
			}
		}
		SunShadow::Field f;
		f.W = side;
		f.H = side;
		f.Cells = cells.data();
		std::vector<uint16_t> texels(static_cast<size_t>(side) * SunShadow::FINE * side * SunShadow::FINE, 0);
		SunShadow::Build_Fine(f, 0, 0, side, side, texels.data(), side);
		for (int y = 0; y < side; ++y) {
			for (int x = 0; x < side; ++x) {
				uint16_t cell[SunShadow::FINE * SunShadow::FINE];
				SunShadow::Fine_Cell(f, x, y, cell);
				for (int j = 0; j < SunShadow::FINE; ++j) {
					for (int i = 0; i < SunShadow::FINE; ++i) {
						fine_same = fine_same && cell[j * SunShadow::FINE + i] == texels[(static_cast<size_t>(y) * SunShadow::FINE + j) * side * SunShadow::FINE + static_cast<size_t>(x) * SunShadow::FINE + i];
					}
				}
			}
		}
		std::vector<uint16_t> high(cells.size(), 0);
		SunShadow::Build_High(f, 0, 0, side, side, high.data(), side);
		uint16_t top = 0;
		for (uint16_t h : high) {
			top = std::max(top, h);
		}
		SunShadow::Taps const taps = SunShadow::Make_Taps();
		for (int y = 0; y < side; ++y) {
			for (int x = 0; x < side; ++x) {
				reach_same = reach_same && SunShadow::Reach_Cell(high.data(), side, x, y, taps) == SunShadow::Reach_Cell(high.data(), side, x, y, taps, static_cast<float>(top));
			}
		}
	}
	Check(fine_same, "a cell's sixteen texels built from its nine heights equal the texel by texel build");
	Check(reach_same, "a cell's reach is the same when its samples end at the map's highest ground");
	SunShadow::Taps const taps = SunShadow::Make_Taps();
	bool grows = taps.Dx[0] == 0 && taps.Dy[0] == 0 && taps.Fall[0] == 0.0f;
	for (int k = 1; k <= SunShadow::REACH_CELLS; ++k) {
		grows = grows && taps.Fall[k] >= taps.Fall[k - 1];
	}
	Check(grows && taps.Dy[SunShadow::REACH_CELLS] > 20 && taps.Dx[SunShadow::REACH_CELLS] < 0, "the reach samples run toward the sun and their fall never shrinks");
}

void Test_Mountains(void)
{
	// A ridge ten levels high on level ground: its cells carry their rock's height and the mark, and the ground map keeps their own.
	int const side = 32;
	float const level = SunShadow::LEVEL_LEPTONS * SunShadow::OCC_SCALE;
	std::vector<uint16_t> own(static_cast<size_t>(side) * side, uint16_t(2.0f * level));
	std::vector<uint16_t> cells = own;
	std::vector<uint16_t> bare = own;
	int const rock[4] = { 3, 12, 8, 2 };		// Levels over the map's zero, row by row of the ridge.
	for (int y = 0; y < 4; ++y) {
		for (int x = 8; x < 24; ++x) {
			size_t const i = static_cast<size_t>(10 + y) * side + static_cast<size_t>(x);
			bare[i] = uint16_t(static_cast<float>(rock[y]) * level);
			cells[i] = uint16_t(bare[i] | SunShadow::ROCK_MARK);
		}
	}
	SunShadow::Field f;
	f.W = side;
	f.H = side;
	f.Cells = cells.data();
	SunShadow::Field plain = f;
	plain.Cells = bare.data();

	// Between two marked rows four texels climb evenly; unmarked cells of the same heights stand up as a wall.
	int const fx = 16 * SunShadow::FINE + 1;
	float steepest = 0.0f;
	float steepest_plain = 0.0f;
	for (int fy = 10 * SunShadow::FINE + 2; fy < 11 * SunShadow::FINE + 1; ++fy) {
		steepest = std::max(steepest, std::fabs(SunShadow::Fine_Value(f, fx, fy + 1) - SunShadow::Fine_Value(f, fx, fy)));
		steepest_plain = std::max(steepest_plain, std::fabs(SunShadow::Fine_Value(plain, fx, fy + 1) - SunShadow::Fine_Value(plain, fx, fy)));
	}
	Check(std::fabs(steepest - 9.0f * SunShadow::LEVEL_LEPTONS / 4.0f) < 1.0f, "the rock of a mountain slopes evenly from cell to cell");
	Check(steepest_plain > 1.9f * steepest, "where cliffs of the same heights stand up as walls");
	// At the mountain's foot the wall stands on the cells' border, as a cliff's does.
	Check(std::fabs(SunShadow::Fine_Value(f, fx, 14 * SunShadow::FINE + 1) - SunShadow::Fine_Value(plain, fx, 14 * SunShadow::FINE + 1)) < 0.1f, "the ground beside it stays as it is");

	bool same = true;
	std::vector<uint16_t> texels(static_cast<size_t>(side) * SunShadow::FINE * side * SunShadow::FINE, 0);
	SunShadow::Build_Fine(f, 0, 0, side, side, texels.data(), side);
	for (int y = 0; y < side; ++y) {
		for (int x = 0; x < side; ++x) {
			uint16_t cell[SunShadow::FINE * SunShadow::FINE];
			SunShadow::Fine_Cell(f, x, y, cell);
			for (int k = 0; k < SunShadow::FINE * SunShadow::FINE; ++k) {
				same = same && cell[k] == texels[(static_cast<size_t>(y) * SunShadow::FINE + static_cast<size_t>(k / SunShadow::FINE)) * side * SunShadow::FINE + static_cast<size_t>(x) * SunShadow::FINE + static_cast<size_t>(k % SunShadow::FINE)];
			}
		}
	}
	Check(same, "both builders give a mountain the same field");

	// The shadow is as long as the rock is high, and an object on a cell of the block stands on its ground.
	SunShadow::Fine fine;
	fine.Side = side;
	fine.Texels = texels.data();
	fine.Cells = cells.data();
	Check(std::fabs(SunShadow::Cell_At(fine, 16.5f, 13.5f) - 2.0f * SunShadow::LEVEL_LEPTONS) < 0.1f, "a cell without rock over it is as high as its ground");
	Check(SunShadow::Cell_At(fine, 16.5f, 11.5f) > 11.9f * SunShadow::LEVEL_LEPTONS, "without the cells' own heights the rock counts as the ground");
	fine.Own = own.data();
	fine.OwnPitch = side;
	Check(SunShadow::Cell_At(fine, 16.5f, 11.5f) == 2.0f * SunShadow::LEVEL_LEPTONS, "an object in a mountain's cell stands on the cell's own ground");
	Check(SunShadow::Cell_At(fine, 2.5f, 2.5f) == 2.0f * SunShadow::LEVEL_LEPTONS, "and beside it as ever");
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	float const ground = 2.0f * SunShadow::LEVEL_LEPTONS;
	float reach = 0.0f;			// Cells from the ridge's crest.
	for (float d = 1.0f; d < 12.0f; d += 0.1f) {
		if (SunShadow::Ground_Cover(fine, 16.5f, 11.5f - d, ground, s) > 0.5f) {
			reach = d;
		}
	}
	float const length = SunShadow::Shadow_Length(s, 10.0f * SunShadow::LEVEL_LEPTONS - SunShadow::BIAS) / SunShadow::CELL_LEPTONS;
	Check(reach > 0.75f * length && reach < 1.1f * length, "its shadow is as long as its rock is high");
	Check(SunShadow::Ground_Cover(fine, 16.5f, 16.5f, ground, s) == 0.0f, "and falls on the side away from the sun only");
	Check(SunShadow::Sprite_Deficit(s, fine, 16.5f, 8.5f) > 0.3f && SunShadow::Sprite_Deficit(s, fine, 16.5f, 15.5f) == 0.0f, "a unit behind the mountain is shaded, one before it is not");
}


void Test_Peak_Shadow(void)
{
	// A lone peak nine levels high: the sun meets its flanks as squarely as its front, so nothing of its shadow is weakened as a wall's end is.
	int const side = 32;
	float const level = SunShadow::LEVEL_LEPTONS * SunShadow::OCC_SCALE;
	float const ground = 2.0f * SunShadow::LEVEL_LEPTONS;
	int const rock[3][3] = { { 3, 4, 3 }, { 4, 11, 4 }, { 3, 4, 3 } };		// Levels over the map's zero.
	std::vector<uint16_t> cells(static_cast<size_t>(side) * side, uint16_t(2.0f * level));
	for (int j = 0; j < 3; ++j) {
		for (int i = 0; i < 3; ++i) {
			cells[static_cast<size_t>(20 + j) * side + static_cast<size_t>(15 + i)] = uint16_t(uint16_t(static_cast<float>(rock[j][i]) * level) | SunShadow::ROCK_MARK);
		}
	}
	SunShadow::Field f;
	f.W = side;
	f.H = side;
	f.Cells = cells.data();
	f.Marks = true;
	size_t const pitch = static_cast<size_t>(side) * SunShadow::FINE;
	std::vector<uint16_t> texels(pitch * pitch, 0);
	SunShadow::Build_Fine(f, 0, 0, side, side, texels.data(), side);
	bool same = true;
	bool marked = true;
	for (int y = 0; y < side; ++y) {
		for (int x = 0; x < side; ++x) {
			uint16_t cell[SunShadow::FINE * SunShadow::FINE];
			SunShadow::Fine_Cell(f, x, y, cell);
			bool const on = x >= 15 && x < 18 && y >= 20 && y < 23;
			bool const far_off = x < 14 || x > 18 || y < 19 || y > 23;
			for (int k = 0; k < SunShadow::FINE * SunShadow::FINE; ++k) {
				uint16_t const texel = texels[(static_cast<size_t>(y) * SunShadow::FINE + static_cast<size_t>(k / SunShadow::FINE)) * pitch + static_cast<size_t>(x) * SunShadow::FINE + static_cast<size_t>(k % SunShadow::FINE)];
				same = same && cell[k] == texel;
				bool const mark = (texel & SunShadow::ROCK_MARK) != 0;
				marked = marked && (mark || !on) && (!mark || !far_off);
			}
		}
	}
	Check(same, "both builders give a mountain's texels the same marks");
	Check(marked, "which say where the mountain lies");

	SunShadow::Fine fine;
	fine.Side = side;
	fine.Texels = texels.data();
	fine.Cells = cells.data();
	fine.Marks = true;
	SunShadow::Fine wall = fine;
	wall.Marks = false;
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	// d cells behind the peak along its shadow, o cells beside the shadow's middle.
	auto const cover = [&](SunShadow::Fine const & map, float d, float o) {
		return SunShadow::Ground_Cover(map, 16.5f + 0.2615f * d + o, 21.5f - d, ground, s);
	};
	auto const width = [&](SunShadow::Fine const & map, float d) {
		int n = 0;
		for (int i = -20; i <= 20; ++i) {
			n += cover(map, d, 0.1f * static_cast<float>(i)) > 0.5f ? 1 : 0;
		}
		return 0.1f * static_cast<float>(n);
	};
	Check(width(fine, 2.5f) > 0.9f && width(wall, 2.5f) < 0.7f, "a peak's shadow is as wide as the peak");
	float rise = 0.0f;
	for (float o : { -0.5f, -0.4f, -0.3f, 0.3f, 0.4f, 0.5f, 0.6f }) {
		float last = cover(fine, 1.5f, o);
		for (int k = 1; k <= 70; ++k) {
			float const c = cover(fine, 1.5f + 0.05f * static_cast<float>(k), o);
			rise = std::max(rise, c - last);
			last = c;
		}
	}
	Check(rise < 0.02f, "and thins out toward its tip without gaps");

	// The kept maps carry the marks as well, and are built anew when a map with mountains follows one without.
	SunShadow::Ground g;
	f.Marks = false;
	g.Update(f, 0, 0, side, side, side);
	int const builds = g.Rebuilds;
	Check(!g.Fine_Map().Marks, "a map without mountains has no marks");
	f.Marks = true;
	g.Update(f, 0, 0, 0, 0, side);
	Check(g.Rebuilds == builds + 1 && g.Fine_Map().Marks && g.Texels == texels, "one with mountains builds them");
	cells[static_cast<size_t>(21) * side + 16] = uint16_t(uint16_t(8.0f * level) | SunShadow::ROCK_MARK);
	g.Update(f, 16, 21, 17, 22, side);
	SunShadow::Build_Fine(f, 0, 0, side, side, texels.data(), side);
	Check(g.Rebuilds == builds + 1 && g.Texels == texels, "and keeps them where a cell changes");
	float u[16];
	SunShadow::Pack_Uniforms(s, side, true, u, true);
	Check(u[0] == 2.0f, "the shader learns of them");
}


void Test_Ground_Maps(void)
{
	int const W = 256;
	Land land(W);
	SunShadow::Ground g;
	Mirror tex;
	std::mt19937 rng(20261204);
	auto const roll = [&rng](int n) { return static_cast<int>(rng() % static_cast<uint32_t>(n)); };

	// A shrouded start: only the ground round the base has a height. The maps are as wide as the map says from the first call.
	int bx0 = W, by0 = W, bx1 = 0, by1 = 0;
	auto const set = [&](int x, int y, uint16_t v) {
		if (x < 0 || y < 0 || x >= W || y >= W || land.Cells[static_cast<size_t>(y) * W + x] == v) {
			return;
		}
		land.Cells[static_cast<size_t>(y) * W + x] = v;
		bx0 = std::min(bx0, x);
		by0 = std::min(by0, y);
		bx1 = std::max(bx1, x + 1);
		by1 = std::max(by1, y + 1);
	};
	auto const update = [&](int min_side) {
		if (bx0 < bx1) {
			g.Update(land.Field(), bx0, by0, bx1, by1, min_side);
		} else {
			g.Update(land.Field(), 0, 0, 0, 0, min_side);
		}
		bx0 = W;
		by0 = W;
		bx1 = 0;
		by1 = 0;
		tex.Take(g);
	};
	auto const reveal = [&](int cx, int cy, int r) {
		for (int y = cy - r; y <= cy + r; ++y) {
			for (int x = cx - r; x <= cx + r; ++x) {
				if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r && x < 128 && y < 128) {
					set(x, y, Land::Terrain(x, y));
				}
			}
		}
	};
	reveal(30, 100, 9);
	update(120);
	Check(g.Side == 128 && g.Whole && g.Rebuilds == 1 && Equals_Whole(g, land) && tex.Same(g), "the first heights build maps as wide as the map (120 cells: 128)");

	// One cell that rises four levels on level ground far from anything: nine cells of texels, twenty-five of the highest ground, the cells that look toward it.
	Land flat(W);
	SunShadow::Ground one;
	Mirror one_tex;
	for (int y = 0; y < 128; ++y) {
		for (int x = 0; x < 128; ++x) {
			flat.Cells[static_cast<size_t>(y) * W + x] = static_cast<uint16_t>(104.0f * SunShadow::OCC_SCALE);
		}
	}
	one.Update(flat.Field(), 0, 0, W, W, 120);
	one_tex.Take(one);
	flat.Cells[static_cast<size_t>(60) * W + 60] = static_cast<uint16_t>(520.0f * SunShadow::OCC_SCALE);
	one.Update(flat.Field(), 60, 60, 61, 61, 120);
	char what[160];
	std::snprintf(what, sizeof(what), "one changed cell touches %d cells of texels, %d of the highest ground, %d of reach", one.FineCells, one.HighCells, one.ReachCells);
	Check(!one.Whole && one.Changed == 1 && one.FineCells == 9 && one.HighCells == 25 && one.ReachCells > 25 && one.ReachCells < 260, what);
	one_tex.Take(one);
	std::snprintf(what, sizeof(what), "and uploads one rectangle of %d cells", one_tex.Uploaded);
	Check(one_tex.Uploaded > 25 && one_tex.Uploaded < 300 && one_tex.Same(one) && Equals_Whole(one, flat), what);

	// Two changes at the two ends of one row, reported as the frame's one box across the map: the work and the upload stay with the two cells.
	flat.Cells[static_cast<size_t>(64) * W + 6] = static_cast<uint16_t>(520.0f * SunShadow::OCC_SCALE);
	flat.Cells[static_cast<size_t>(66) * W + 120] = static_cast<uint16_t>(520.0f * SunShadow::OCC_SCALE);
	one.Update(flat.Field(), 0, 60, 128, 68, 120);
	int const two_rects = static_cast<int>(one.Dirty.size());
	one_tex.Take(one);
	std::snprintf(what, sizeof(what), "two changes a map apart: %d cells of reach, %d rectangles, %d cells uploaded (their box holds %d)", one.ReachCells, two_rects, one_tex.Uploaded, 128 * 8);
	Check(!one.Whole && one.Changed == 2 && one.FineCells == 18 && one.ReachCells < 520 && two_rects == 2 && one_tex.Uploaded < 600 && one_tex.Same(one) && Equals_Whole(one, flat), what);

	// The cell falls back: the highest ground is looked up again where it was the highest, and the maps are level again.
	flat.Cells[static_cast<size_t>(60) * W + 60] = static_cast<uint16_t>(104.0f * SunShadow::OCC_SCALE);
	flat.Cells[static_cast<size_t>(64) * W + 6] = static_cast<uint16_t>(104.0f * SunShadow::OCC_SCALE);
	flat.Cells[static_cast<size_t>(66) * W + 120] = static_cast<uint16_t>(104.0f * SunShadow::OCC_SCALE);
	one.Update(flat.Field(), 0, 60, 128, 68, 120);
	one_tex.Take(one);
	bool level = true;
	for (uint16_t r : one.Reach) {
		level = level && r == static_cast<uint16_t>(104.0f * SunShadow::OCC_SCALE);
	}
	Check(!one.Whole && level && one_tex.Same(one) && Equals_Whole(one, flat), "heights that fall back leave the maps as they were");

	// A strip of eight rows revealed across the whole map (the light pass's refresh of one frame after a reveal): no whole build, work within what the strip holds.
	for (int y = 40; y < 48; ++y) {
		for (int x = 0; x < 128; ++x) {
			set(x, y, Land::Terrain(x, y));
		}
	}
	update(120);
	std::snprintf(what, sizeof(what), "a strip revealed across the map: %d cells changed, %d of texels, %d of reach, %d uploaded", g.Changed, g.FineCells, g.ReachCells, tex.Uploaded);
	Check(!g.Whole && g.Changed > 900 && g.FineCells <= 128 * 10 && g.ReachCells < 128 * 40 && tex.Uploaded < 128 * 40 && tex.Same(g) && Equals_Whole(g, land), what);

	// Many frames of play: units reveal ground, a gap generator hides it again, strips come and go, single cells change at the map's edges and corners.
	bool same = true;
	bool whole = false;
	int checked = 0;
	for (int step = 0; step < 400; ++step) {
		int const kind = roll(10);
		if (kind < 5) {
			reveal(roll(128), roll(128), 2 + roll(6));
			if (roll(3) == 0) {
				reveal(roll(128), roll(128), 2 + roll(4));		// A second group far away in the same frame.
			}
		} else if (kind < 7) {
			int const cx = roll(128);
			int const cy = roll(128);
			int const r = 2 + roll(7);
			for (int y = cy - r; y <= cy + r; ++y) {
				for (int x = cx - r; x <= cx + r; ++x) {
					if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) {
						set(x, y, 0);
					}
				}
			}
		} else if (kind < 8) {
			int const y0 = roll(15) * 8;
			bool const hide = roll(3) == 0;
			for (int y = y0; y < y0 + 8; ++y) {
				for (int x = 0; x < 128; ++x) {
					set(x, y, hide ? uint16_t(0) : Land::Terrain(x, y));
				}
			}
		} else {
			// The cells the samples clamp to: column 0, the last row, the corners.
			int const pick = roll(6);
			int const x = (pick == 0 || pick == 3) ? 0 : ((pick == 1) ? 127 : roll(128));
			int const y = (pick == 2 || pick == 3 || pick == 1) ? 127 : ((pick == 4) ? 0 : roll(128));
			set(x, y, static_cast<uint16_t>(roll(14) * 104 * 16));
		}
		update(120);
		whole = whole || g.Whole;
		same = same && tex.Same(g);
		if (step % 16 == 15) {
			same = same && Equals_Whole(g, land);
			checked++;
		}
	}
	same = same && Equals_Whole(g, land);
	std::snprintf(what, sizeof(what), "400 frames of reveals, hidings and edge cells: the maps equal a whole build (%d checks) and the uploads carry every change", checked + 1);
	Check(same, what);
	Check(g.Rebuilds <= 3 && g.Side == 128, "with a whole build only where more than an eighth of the map changed in one frame");

	// More than an eighth of the cells in one call (a new game on the same map): one whole build.
	int const before = g.Rebuilds;
	for (int y = 0; y < 128; ++y) {
		for (int x = 0; x < 128; ++x) {
			set(x, y, (y < 64) ? uint16_t(0) : Land::Terrain(x + 5, y));
		}
	}
	update(120);
	Check(g.Whole && g.Rebuilds == before + 1 && tex.Same(g) && Equals_Whole(g, land), "a change of most of the map builds it whole once");

	// A height beyond the maps makes them grow; a new, smaller map sizes them anew.
	set(200, 190, Land::Terrain(200, 190));
	update(120);
	Check(g.Side == 256 && g.Whole && tex.Same(g) && Equals_Whole(g, land), "a height beyond the maps makes them grow to hold it");
	set(200, 190, 0);
	set(20, 20, static_cast<uint16_t>(832.0f * SunShadow::OCC_SCALE));
	update(100);
	Check(g.Side == 128 && g.Whole && tex.Same(g) && Equals_Whole(g, land), "a new map of another size sizes them anew");
	update(100);
	Check(!g.Whole && g.Changed == 0 && tex.Uploaded == 0, "and no change is no work");
	SunShadow::Fine const fine = g.Fine_Map();
	Check(fine.Side == 128 && SunShadow::Cell_At(fine, 20.5f, 20.5f) == 832.0f && SunShadow::Fine_At(fine, 20.5f, 20.5f) == 832.0f, "the object test reads the same maps");
}

void Test_Ground_Budget(void)
{
	// A reveal of half the map, noted a strip of eight rows a frame as the light pass's refresh finds it, with a frame's budget of 300 changed cells: no frame takes more than the budget and the row it ends in, the maps always agree with the heights taken so far, and they arrive at the whole build some frames later.
	int const W = 256;
	Land land(W);
	SunShadow::Ground g;
	Mirror tex;
	g.Update(land.Field(), 0, 0, W, W, 120);
	tex.Take(g);
	int most = 0;
	int frames = 0;
	bool steady = true;
	bool whole = false;
	for (; frames < 200; ++frames) {
		if (frames < 8) {
			for (int y = frames * 8; y < frames * 8 + 8; ++y) {
				for (int x = 0; x < 128; ++x) {
					land.Cells[static_cast<size_t>(y) * W + x] = Land::Terrain(x, y);
				}
			}
			g.Note(land.Field(), 0, frames * 8, 128, frames * 8 + 8, 120);
			whole = whole || g.Whole;
		} else if (!g.Behind()) {
			break;
		}
		g.Work(land.Field(), 300);
		most = std::max(most, g.Changed);
		whole = whole || g.Whole;
		tex.Take(g);
		Land taken(g.Side);
		taken.Cells = g.Cells;
		steady = steady && tex.Same(g) && Equals_Whole(g, taken);
	}
	char what[160];
	std::snprintf(what, sizeof(what), "a budget of 300 cells a frame: at most %d taken in a frame, the reveal of 8 frames done after %d", most, frames);
	Check(!whole && most >= 300 && most < 300 + 128 && frames > 8 && frames < 40 && !g.Behind(), what);
	Check(steady && Equals_Whole(g, land), "the maps agree with the heights taken at every frame, and with all of them at the end");

	// More boxes waiting than the list holds become one box over everything: nothing is lost.
	for (int i = 0; i < SunShadow::Ground::PENDING_MAX + 20; ++i) {
		int const x = 3 + (i * 37) % 120;
		int const y = 70 + (i * 11) % 50;
		land.Cells[static_cast<size_t>(y) * W + x] = Land::Terrain(x, y);
		g.Note(land.Field(), x, y, x + 1, y + 1, 120);
	}
	g.Work(land.Field(), 0);
	tex.Take(g);
	Check(!g.Behind() && tex.Same(g) && Equals_Whole(g, land), "more waiting boxes than the list holds lose no change");
}


// Elevated spans: a river at level 2 with a road bridge along X over cells [BX0, BX1) x [BY0, BY0 + 4), its deck 416 above.
int const BRIDGE_SIDE = 120;
int const BX0 = 30;
int const BX1 = 60;
int const BY0 = 40;
float const WATER = 208.0f;
float const DECK = WATER + SunShadow::BRIDGE_LEPTONS;

void Note_Bridge(SunShadow::Ground & g, int x0, int x1, float top)
{
	for (int y = BY0; y < BY0 + 4; ++y) {
		for (int x = x0; x < x1; ++x) {
			g.Note_Deck(x, y, SunShadow::Fine_Code(top));
		}
	}
}

Land River(void)
{
	Land land(BRIDGE_SIDE);
	for (uint16_t & c : land.Cells) {
		c = static_cast<uint16_t>(WATER * SunShadow::OCC_SCALE);
	}
	return land;
}

// The deck maps equal a whole build of the same decks.
bool Decks_Equal_Whole(SunShadow::Ground const & g, Land const & land)
{
	SunShadow::Ground whole;
	whole.Update(land.Field(), 0, 0, land.W, land.W, BRIDGE_SIDE);
	for (int y = 0; y < g.Side; ++y) {
		for (int x = 0; x < g.Side; ++x) {
			uint16_t const top = g.Decks[static_cast<size_t>(y) * g.Side + x];
			if (top != 0) {
				whole.Note_Deck(x, y, top);
			}
		}
	}
	whole.Rebuild(land.Field());
	return whole.Decks == g.Decks && whole.DeckHigh == g.DeckHigh && whole.DeckReach == g.DeckReach;
}

// What the texture's deck channels hold: only the rectangles the maps report.
struct Deck_Mirror
{
	std::vector<uint16_t> Decks;
	std::vector<uint16_t> Reach;

	void Take(SunShadow::Ground & g)
	{
		if (Decks.size() != g.Decks.size()) {
			Decks.assign(g.Decks.size(), 0xFFFF);
			Reach.assign(g.DeckReach.size(), 0xFFFF);
		}
		for (SunShadow::Rect const & r : g.Dirty) {
			for (int y = r.Y0; y < r.Y1; ++y) {
				for (int x = r.X0; x < r.X1; ++x) {
					size_t const n = static_cast<size_t>(y) * g.Side + x;
					Decks[n] = g.Decks[n];
					Reach[n] = g.DeckReach[n];
				}
			}
		}
		g.Dirty.clear();
	}

	bool Same(SunShadow::Ground const & g) const
	{
		return Decks == g.Decks && Reach == g.DeckReach;
	}
};

float Deck_Cover_At(SunShadow::Ground const & g, float x, float y, float z, SunShadow::State const & s)
{
	return SunShadow::Ground_Cover(g.Fine_Map(), x, y, z, s);
}

void Test_Bridge_Geometry(void)
{
	SunShadow::State noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	noon.Shelter = 0.0f;	// What the sun alone casts.
	Land const land = River();
	SunShadow::Ground g;
	g.Update(land.Field(), 0, 0, land.W, land.W, BRIDGE_SIDE);
	Note_Bridge(g, BX0, BX1, DECK);
	g.Work(land.Field(), 0);
	float const mid = 45.5f;

	Check(Deck_Cover_At(g, mid, BY0 - 1.0f, WATER, noon) > 0.9f, "a span casts its shadow on the water beside it, away from the sun");
	Check(Deck_Cover_At(g, mid, BY0 - 5.0f, WATER, noon) == 0.0f, "and not farther than its height and the hour allow");
	Check(Deck_Cover_At(g, mid, BY0 + 3.9f, WATER, noon) < 0.05f, "open air under the span: the sun reaches the water under its near side");
	Check(Deck_Cover_At(g, mid, BY0 + 6.0f, WATER, noon) == 0.0f, "nothing on the sun's side of the span");
	Check(Deck_Cover_At(g, BX1 + 3.5f, BY0 - 1.0f, WATER, noon) == 0.0f, "nothing beside its ends");

	float band = 0.0f;
	for (float y = BY0 - 6.0f; y < BY0 + 6.0f; y += 0.05f) {
		band += Deck_Cover_At(g, mid, y, WATER, noon) * 0.05f;
	}
	Check(band > 2.5f && band < 4.6f, "the shadow band is as wide as the deck's footprint (4 cells), less the open air under it, and its soft edges");

	bool rising = true;
	float prev = 0.0f;
	for (float y = BY0 - 4.5f; y < BY0 - 1.0f; y += 0.05f) {
		float const c = Deck_Cover_At(g, mid, y, WATER, noon);
		rising = rising && c + 1.0e-4f >= prev;
		prev = c;
	}
	Check(rising, "the shadow's far edge rises smoothly toward the span");

	// The edge widens with the distance the ray travels to the deck: the longer shadow of dusk has the softer far edge.
	auto edge = [&](SunShadow::State const & s) {
		float lo = 99.0f, hi = -99.0f;
		for (float y = BY0 - 8.0f; y < BY0; y += 0.02f) {
			float const c = Deck_Cover_At(g, mid, y, WATER, s);
			if (c > 0.05f && y < lo) {
				lo = y;
			}
			if (c < 0.95f && y < BY0 - 1.0f) {
				hi = y;
			}
		}
		return hi - lo;
	};
	SunShadow::State const late = SunShadow::Make_State(true, 0.5f, 1.3f);
	Check(edge(late) > edge(noon) && edge(noon) > 0.3f, "the far edge is soft, and softer the farther the ray runs to the deck");

	Check(Deck_Cover_At(g, mid, BY0 + 1.5f, DECK, noon) == 0.0f, "the deck itself takes no shadow of its span");
	Check(Deck_Cover_At(g, mid, BY0 - 1.0f, DECK - 100.0f, noon) == 0.0f, "nor does a receiver at the girder's height (the bridge's own parts)");
	Check(SunShadow::Face_Cover(g.Fine_Map(), BX0 - 0.2f, BY0 + 1.5f, DECK - 150.0f, noon, true) == 0.0f, "nor a bridge head's rail end or abutment");
	Check(SunShadow::Sprite_Deficit(noon, g.Fine_Map(), mid, BY0 + 1.0f, SunShadow::BRIDGE_LEPTONS) == 0.0f, "a unit on the deck is not shaded by its own deck");
	Check(SunShadow::Sprite_Deficit(noon, g.Fine_Map(), mid, BY0 - 1.0f) > 0.3f, "a boat or hover beside it on the water is");

	SunShadow::State const dusk = SunShadow::Make_State(true, 0.5f, 1.3f);
	Check(Deck_Cover_At(g, mid, BY0 - 3.2f, WATER, dusk) > Deck_Cover_At(g, mid, BY0 - 3.2f, WATER, noon), "the shadow lengthens with the hour's stretch");

	SunShadow::Fine no_decks = g.Fine_Map();
	no_decks.Decks = nullptr;
	Check(Deck_Cover_At(g, mid, BY0 - 1.0f, WATER, noon) > 0.9f && SunShadow::Ground_Cover(no_decks, mid, BY0 - 1.0f, WATER, noon) == 0.0f, "without its deck map the water is in the open (the ground heights hold no deck)");

	// Shroud: tactical.cpp gives a deck under shroud as none.
	SunShadow::Ground hidden;
	hidden.Update(land.Field(), 0, 0, land.W, land.W, BRIDGE_SIDE);
	Note_Bridge(hidden, BX0, BX1, 0.0f);
	hidden.Work(land.Field(), 0);
	Check(Deck_Cover_At(hidden, mid, BY0 - 1.0f, WATER, noon) == 0.0f, "a span under shroud casts nothing");
}

// What lies under a deck is in its shade even where the sun reaches, whichever way the span runs.
void Test_Bridge_Shelter(void)
{
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	SunShadow::State bare = noon;
	bare.Shelter = 0.0f;
	Land const land = River();
	SunShadow::Ground g;
	g.Update(land.Field(), 0, 0, land.W, land.W, BRIDGE_SIDE);
	Note_Bridge(g, BX0, BX1, DECK);
	g.Work(land.Field(), 0);
	float const mid = 45.5f;
	float const near_side = BY0 + 3.25f;

	Check(Deck_Cover_At(g, mid, near_side, WATER, bare) < 0.05f && Deck_Cover_At(g, mid, near_side, WATER, noon) > 0.5f, "the water seen under the near side of an east-west span is in its shade");
	Check(Deck_Cover_At(g, mid, near_side, WATER, noon) <= SunShadow::DECK_SHELTER, "a lighter one than the shadow the sun casts");
	bool falling = true;
	float before = Deck_Cover_At(g, mid, near_side, WATER, noon);
	for (float y = near_side; y < BY0 + 6.0f; y += 0.05f) {
		float const c = Deck_Cover_At(g, mid, y, WATER, noon);
		falling = falling && c <= before + 1.0e-4f && before - c < 0.15f;
		before = c;
	}
	Check(falling && Deck_Cover_At(g, mid, BY0 + 4.0f, WATER, noon) == 0.0f && before == 0.0f, "it fades out up to the deck's edge");
	Check(Deck_Cover_At(g, mid, BY0 - 1.0f, WATER, noon) == Deck_Cover_At(g, mid, BY0 - 1.0f, WATER, bare), "the sun's shadow behind the span stays as it is");
	Check(Deck_Cover_At(g, mid, BY0 + 1.5f, DECK, noon) == 0.0f && Deck_Cover_At(g, mid, BY0 + 1.5f, DECK - 100.0f, noon) == 0.0f, "deck and girder take none");
	Check(SunShadow::Sprite_Deficit(noon, g.Fine_Map(), mid, near_side) > 0.2f, "a boat under it does");
}

void Test_Bridge_Changes(void)
{
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	Land const land = River();
	SunShadow::Ground g;
	Deck_Mirror tex;
	g.Update(land.Field(), 0, 0, land.W, land.W, BRIDGE_SIDE);
	tex.Take(g);
	Check(g.DeckReach[static_cast<size_t>(BY0 - 1) * g.Side + 45] == 0, "no span: every deck reach is zero (the shader's one fetch)");

	Note_Bridge(g, BX0, BX1, DECK);
	g.Work(land.Field(), 1024);
	int const first = g.DeckCells;
	while (g.Behind()) {
		g.Work(land.Field(), 1024);
	}
	tex.Take(g);
	Check(first == 1024 / SunShadow::Ground::DECK_COST && Decks_Equal_Whole(g, land) && tex.Same(g), "laying a span: a frame takes its budget's share of deck cells, and the maps end equal to a whole build and uploaded");

	// A span falls: three cells along it lose their deck.
	Note_Bridge(g, 44, 47, 0.0f);
	g.Work(land.Field(), 1024);
	tex.Take(g);
	Check(!g.Behind() && g.DeckCells == 12 && Decks_Equal_Whole(g, land) && tex.Same(g), "a span destroyed: its cells change in one frame within the budget, uploaded");
	Check(Deck_Cover_At(g, 45.5f, BY0 - 1.0f, WATER, noon) < 0.05f, "and its shadow is gone at once");
	Check(Deck_Cover_At(g, 37.5f, BY0 - 1.0f, WATER, noon) > 0.9f && Deck_Cover_At(g, 55.5f, BY0 - 1.0f, WATER, noon) > 0.9f, "while the spans standing on either side keep theirs");

	Note_Bridge(g, 44, 47, DECK);
	g.Work(land.Field(), 1024);
	tex.Take(g);
	Check(Decks_Equal_Whole(g, land) && tex.Same(g) && Deck_Cover_At(g, 45.5f, BY0 - 1.0f, WATER, noon) > 0.9f, "repaired: the shadow is back and the maps equal a whole build");

	// The same cell noted twice in a frame: the latest note wins.
	g.Note_Deck(50, BY0, 0);
	g.Note_Deck(50, BY0, SunShadow::Fine_Code(DECK));
	g.Work(land.Field(), 1024);
	tex.Take(g);
	Check(g.Decks[static_cast<size_t>(BY0) * g.Side + 50] == SunShadow::Fine_Code(DECK) && Decks_Equal_Whole(g, land) && tex.Same(g), "a cell noted twice keeps its latest deck");

	// A new map or a loaded game: every deck is given again; one not given again goes.
	g.Reset_Decks();
	Note_Bridge(g, BX0, 40, DECK);
	while (g.Behind()) {
		g.Work(land.Field(), 1024);
	}
	tex.Take(g);
	Check(Decks_Equal_Whole(g, land) && tex.Same(g) && Deck_Cover_At(g, 35.5f, BY0 - 1.0f, WATER, noon) > 0.9f && Deck_Cover_At(g, 50.5f, BY0 - 1.0f, WATER, noon) == 0.0f, "decks given anew after a reset replace the old ones");

	// Ground changes and deck changes in one frame, and a whole build with decks waiting.
	Land changed = land;
	for (int x = 10; x < 20; ++x) {
		changed.Cells[static_cast<size_t>(80) * changed.W + x] = static_cast<uint16_t>(624.0f * SunShadow::OCC_SCALE);
	}
	g.Note(changed.Field(), 10, 80, 20, 81, BRIDGE_SIDE);
	Note_Bridge(g, 40, 50, DECK);
	g.Work(changed.Field(), 0);
	tex.Take(g);
	Check(!g.Behind() && Equals_Whole(g, changed) && Decks_Equal_Whole(g, changed) && tex.Same(g), "ground and decks changed in one frame: both maps current");

	SunShadow::Ground fresh;
	Note_Bridge(fresh, BX0, BX1, DECK);
	fresh.Update(land.Field(), 0, 0, land.W, land.W, BRIDGE_SIDE);
	Check(Decks_Equal_Whole(fresh, land) && Deck_Cover_At(fresh, 45.5f, BY0 - 1.0f, WATER, noon) > 0.9f, "decks given before the first build are in it");

	// Cost: a destroyed span touches a few hundred cells, not the map.
	fresh.Dirty.clear();
	Note_Bridge(fresh, 44, 45, 0.0f);
	fresh.Work(land.Field(), 1024);
	int marked = 0;
	for (SunShadow::Rect const & r : fresh.Dirty) {
		marked += (r.X1 - r.X0) * (r.Y1 - r.Y0);
	}
	Check(marked > 0 && marked < 400, "one destroyed deck strip uploads a few hundred cells");
}

void Test_Falls(void)
{
	using namespace SunShadow;
	// Colours read off the stock art (isotem.pal, isosno.pal): foam and spray, cliff rock, ice.
	Check(Fall_Likeness(0.85f, 0.88f, 0.92f, false) > 0.95f, "temperate: white foam is falling water");
	Check(Fall_Likeness(0.55f, 0.62f, 0.75f, false) > 0.95f, "temperate: blue-grey spray is falling water");
	Check(Fall_Likeness(0.45f, 0.32f, 0.20f, false) < 0.01f, "temperate: brown rock is not");
	Check(Fall_Likeness(0.20f, 0.20f, 0.21f, false) < 0.01f, "temperate: dark grey rock is not");
	Check(Fall_Likeness(0.80f, 0.82f, 0.85f, true) > 0.95f, "snow: grey-white foam is falling water");
	Check(Fall_Likeness(0.70f, 0.82f, 0.95f, true) < 0.2f, "snow: blue ice is hardly");
	Check(Fall_Likeness(0.30f, 0.33f, 0.36f, true) < 0.01f, "snow: dark rock is not");
	Check(Fall_Weight(FALL_WEIGHT_LO) == 0.0f && Fall_Weight(FALL_WEIGHT_HI) == 1.0f, "water weight: none at the low mean, full at the high one");
	bool rising = true;
	for (int i = 1; i <= 100; ++i) {
		rising = rising && Fall_Weight(float(i) / 100.0f) >= Fall_Weight(float(i - 1) / 100.0f);
	}
	Check(rising, "water weight never falls as the likeness rises");
	float cast = 0.8f;
	float own = 0.2f;
	Fall_Cover(cast, own, 1.0f);
	Check(own == 0.0f && std::fabs(cast - 0.8f * FALL_CAST) < 1.0e-6f, "falling water: no shade of its own, a lighter cast shadow");
	cast = 0.8f;
	own = 0.2f;
	Fall_Cover(cast, own, 0.0f);
	Check(cast == 0.8f && own == 0.2f, "rock of the same piece keeps both");
	Check(FALL_CAST > 0.3f && FALL_CAST < 1.0f && FALL_SOFT >= 1.0f, "a cast shadow on water is lighter and no harder than on rock");

	// The run's ends: the wall's axis from the height steps, the left and right neighbours along it.
	Check(Fall_Ends(0, 4, true, true, false, false) == 0, "a wall along X with water pieces on both sides along it: no open end");
	Check(Fall_Ends(0, 4, false, true, true, true) == FALL_ENDS_OPEN_LEFT, "along X the left neighbour is X - 1 (the pieces across the wall do not count)");
	Check(Fall_Ends(0, 4, true, false, true, true) == FALL_ENDS_OPEN_RIGHT, "along X the right neighbour is X + 1");
	Check(Fall_Ends(4, 0, true, true, true, false) == (FALL_ENDS_AXIS_Y | FALL_ENDS_OPEN_LEFT), "along Y the left neighbour is Y + 1");
	Check(Fall_Ends(4, 0, true, true, false, true) == (FALL_ENDS_AXIS_Y | FALL_ENDS_OPEN_RIGHT), "along Y the right neighbour is Y - 1");
	// The kind codes: every kind and ends survive the trip, stay in 37 .. 44 and 48 .. 63, and leave the other kinds alone.
	bool trip = true;
	for (int ends = 0; ends < 8; ++ends) {
		for (int kind = 0; kind <= 2; kind += 2) {
			int const code = Fall_Piece_Code(kind, ends);
			int k = -1;
			int e = -1;
			trip = trip && code >= 48 && code <= 63 && Fall_Code_Decode(code, k, e) && k == kind && e == ends;
		}
		int const shore = Fall_Shore_Code(ends);
		int k = -1;
		int e = -1;
		trip = trip && shore >= 37 && shore <= 44 && Fall_Code_Decode(shore, k, e) && k == 33 && e == ends;
	}
	Check(trip, "water piece codes: kind and ends read back from every code");
	bool others = true;
	for (int code = 0; code < 37; ++code) {
		int k = 0;
		int e = 0;
		others = others && !Fall_Code_Decode(code, k, e);
	}
	Check(others, "kinds 0 .. 36 (water, ground, pavement, shore, crystal, bridge) are no water piece");
	// The fade from an open end: none at the end, full half a cell in, nothing changed where the run goes on.
	Check(Fall_End_Fade(0.0f, 1.0f, FALL_ENDS_OPEN_LEFT, FALL_END_CELLS) == 0.0f, "no lighter cast at an open end");
	Check(Fall_End_Fade(FALL_END_CELLS, 1.0f, FALL_ENDS_OPEN_LEFT, FALL_END_CELLS) == 1.0f, "the full lighter cast FALL_END_CELLS in");
	Check(Fall_End_Fade(0.0f, 0.0f, 0, FALL_END_CELLS) == 1.0f, "where the run goes on, its sides take the lighter cast in full");
	bool smooth = true;
	for (int i = 1; i <= 100; ++i) {
		float const a = Fall_End_Fade(float(i - 1) / 100.0f, 1.0f, FALL_ENDS_OPEN_LEFT, FALL_END_CELLS);
		float const b = Fall_End_Fade(float(i) / 100.0f, 1.0f, FALL_ENDS_OPEN_LEFT, FALL_END_CELLS);
		smooth = smooth && b >= a && b - a < 0.04f;
	}
	Check(smooth, "the fade rises from an open end without a step");
	float dl = 0.0f;
	float dr = 0.0f;
	Fall_Diamond_Sides(0.2f, 0.7f, 0, dl, dr);
	Check(dl == 0.2f && std::fabs(dr - 0.8f) < 1.0e-6f, "a diamond on an X wall: its sides are X - 1 and X + 1");
	Fall_Diamond_Sides(0.2f, 0.7f, FALL_ENDS_AXIS_Y, dl, dr);
	Check(std::fabs(dl - 0.3f) < 1.0e-6f && dr == 0.7f, "on a Y wall: Y + 1 on the left, Y - 1 on the right");
	Check(FALL_END_PX == 24.0f * FALL_END_CELLS, "an image fades over as much of its wall as a diamond (24 pixels a cell)");
	// A diamond's weight across a sharp rock/water border: its taps cross one column at a time, a fifth of the mean each.
	bool gentle = true;
	for (int c = 1; c <= FALL_DIAMOND_TAPS_X; ++c) {
		float const step = Fall_Diamond_Weight(float(c) / float(FALL_DIAMOND_TAPS_X)) - Fall_Diamond_Weight(float(c - 1) / float(FALL_DIAMOND_TAPS_X));
		gentle = gentle && step >= 0.0f && step < 0.45f;
	}
	Check(gentle, "a diamond's water weight rises over the border in steps, none of them near half");
	Check(FALL_DIAMOND_TAPS_X * FALL_DIAMOND_TAPS_Y == FALL_TAPS_X * FALL_TAPS_Y && FALL_TAP_DX_DIAMOND * float(FALL_DIAMOND_TAPS_X - 1) >= 12.0f,
		"a diamond reads as many taps as an image, spread over at least half a cell across");

	// NE (W-C) cliff waterfall: dry flanking rock keeps full face shade, while falling water takes no turned/self-step
	// darkening and no horizontal two-tone self-cast band; taller cliffs further behind still cast softly onto it.
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);
	Map const north([](int, int y) { return y >= 20 ? 416.0f : 0.0f; });
	Check(SunShadow::Face_Cover(north.Fine(), 20.4f, 20.0f, 200.0f, noon, false, 0.0f) == 1.0f,
		"NE cliff dry flanking rock still takes full self-cast + turned shadow");
	bool ne_clean = true;
	for (float z : { 30.0f, 120.0f, 220.0f, 340.0f, 400.0f }) {
		ne_clean = ne_clean && SunShadow::Face_Cover(north.Fine(), 20.4f, 20.0f, z, noon, false, 1.0f) == 0.0f;
		ne_clean = ne_clean && SunShadow::Face_Cover(north.Fine(), 20.4f, 20.0f, z, noon, false, 0.35f) == 0.0f;
	}
	Check(ne_clean, "NE (W-C) waterfall fall_w water pixels have no horizontal self-cast band and no turned/self-step darkening");
	Map const east([](int x, int) { return x < 20 ? 416.0f : 0.0f; });
	Check(SunShadow::Face_Cover(east.Fine(), 20.0f, 20.4f, 200.0f, noon, false, 0.4f) == 0.0f,
		"East (W-B) waterfall fall_w water pixels drop turned face darkening");
	Map const north_tall([](int, int y) { return (y >= 22) ? 1040.0f : ((y >= 20) ? 416.0f : 0.0f); });
	float const cast_hi = SunShadow::Face_Cover(north_tall.Fine(), 20.4f, 20.0f, 200.0f, noon, false, 1.0f);
	float const cast_lo = SunShadow::Face_Cover(north_tall.Fine(), 20.4f, 20.0f, 40.0f, noon, false, 1.0f);
	Check(std::fabs(cast_hi - SunShadow::FALL_CAST) < 0.05f && std::fabs(cast_lo - SunShadow::FALL_CAST) < 0.05f,
		"another taller cliff behind an NE waterfall still casts a uniform lighter shadow onto it");
}


void Test_Corner_And_Staircase_Jaggies(void)
{
	SunShadow::State const noon = SunShadow::Make_State(true, 0.5f, 1.0f);

	// (a) Buried corner/foot never returns 1000.0f slope or dist = 0.0f cutout, and Graze_Factor guards dist <= 0.
	Map const east_corner([](int x, int y) { return (x < 20 && y <= 24) ? 416.0f : 0.0f; });
	float dist = 0.0f;
	float const buried_slope = SunShadow::Horizon_Slope_Hit(east_corner.Fine(), 19.8f, 22.0f, 0.0f, noon, dist);
	Check(buried_slope > 0.0f && buried_slope < 50.0f && dist >= 64.0f,
		"buried cliff foot/corner returns continuous slope and nonzero hit distance");
	Check(SunShadow::Graze_Factor(east_corner.Fine(), 19.8f, 22.0f, noon, buried_slope, 0.0f) == 1.0f,
		"Graze_Factor never attenuates a receiver when dist <= 0");
	bool corner_cutout = false;
	for (float y = 21.0f; y <= 23.0f; y += 0.25f) {
		if (Cover(east_corner, 19.85f, y, 0.0f, noon) < 0.10f) {
			corner_cutout = true;
		}
	}
	Map const concave_corner([](int x, int y) { return (x < 20 || y >= 24) ? 416.0f : 0.0f; });
	for (float y = 23.6f; y <= 24.4f; y += 0.1f) {
		if (Cover(concave_corner, 19.95f, y, 0.0f, noon) < 0.85f) {
			corner_cutout = true;
		}
	}
	Check(!corner_cutout, "buried cliff corners keep smooth shadow without white triangular cutouts");

	// (b) 90-degree outer cliff ridge with r0 > 0 still catches close wall at d = 64 instead of skipping sample i = 0,
	//     and a 1-cell North-facing ridge preserves full shade across its width.
	Map const ridge([](int x, int y) { return (x <= 20 && y == 24) ? 624.0f : 0.0f; });
	bool ridge_drop = false;
	for (float y = 23.75f; y <= 24.05f; y += 0.05f) {
		if (Cover(ridge, 19.5f, y, 0.0f, noon) < 0.65f) {
			ridge_drop = true;
		}
	}
	Check(!ridge_drop, "90-degree outer cliff ridge catches d=64 across r0 > 0 without a white corner cutout");

	// (c) Diagonal 2:1 and 3:1 staircase cliffs smooth gradient across tread+riser without 1.0 <-> 0.35 oscillation.
	Map const stair_2_1([](int x, int y) { return (2 * x - y < 20) ? 416.0f : 0.0f; });
	float g_min = 99.0f;
	float g_max = 0.0f;
	for (float y = 14.0f; y <= 26.0f; y += 0.25f) {
		float const cx = std::ceil((y + 20.0f) * 0.5f) + 0.15f;
		float d_hit = 0.0f;
		float const sl = SunShadow::Horizon_Slope_Hit(stair_2_1.Fine(), cx, y, 0.0f, noon, d_hit);
		float const gz = SunShadow::Graze_Factor(stair_2_1.Fine(), cx, y, noon, sl, std::max(d_hit, 64.0f));
		g_min = std::min(g_min, gz);
		g_max = std::max(g_max, gz);
	}
	Map const stair_3_1([](int x, int y) { return (3 * x - y < 40) ? 416.0f : 0.0f; });
	float g3_min = 99.0f;
	float g3_max = 0.0f;
	for (float y = 14.0f; y <= 28.0f; y += 0.25f) {
		float const cx = std::ceil((y + 40.0f) / 3.0f) + 0.15f;
		float d_hit = 0.0f;
		float const sl = SunShadow::Horizon_Slope_Hit(stair_3_1.Fine(), cx, y, 0.0f, noon, d_hit);
		float const gz = SunShadow::Graze_Factor(stair_3_1.Fine(), cx, y, noon, sl, std::max(d_hit, 64.0f));
		g3_min = std::min(g3_min, gz);
		g3_max = std::max(g3_max, gz);
	}
	char what[128];
	std::snprintf(what, sizeof(what), "staircase gradient smooth across tread+riser (2:1=%.3f..%.3f, 3:1=%.3f..%.3f)", g_min, g_max, g3_min, g3_max);
	Check(g_max - g_min < 0.20f && g_min > 0.80f && g3_max - g3_min < 0.35f && g3_min > 0.55f, what);

	// (d) Fine_Blend preserves diagonal symmetry on corner/saddle quads (no 0.707 bulge / 0.293 pinch).
	Check(std::fabs(SunShadow::Fine_Blend(416.0f, 0.0f, 0.0f, 0.0f, 0.25f, 0.25f) - 208.0f) < 1.0e-4f
		&& std::fabs(SunShadow::Fine_Blend(416.0f, 416.0f, 416.0f, 0.0f, 0.75f, 0.75f) - 208.0f) < 1.0e-4f,
		"Fine_Blend splits diagonal staircase corners symmetrically along the 0.5 contour");

	// (e) Densified initial raymarch steps (64, 152, 240, 328, 416) catch a cliff wall at d = 152 before d = 240
	//     and catch a narrow beveled corner tip clipped around d = 152 that sparse steps (64, 240, 416) straddle.
	Map const spur_wall([](int x, int y) { return (x >= 19 && x <= 21 && y == 22) ? 832.0f : 0.0f; });
	float spur_d = 0.0f;
	float const spur_sl = SunShadow::Horizon_Slope_Hit(spur_wall.Fine(), 20.25f, 21.65f, 0.0f, noon, spur_d);
	float const spur_cov = Cover(spur_wall, 20.25f, 21.65f, 0.0f, noon);
	Map const narrow_spur([](int x, int y) { return (x == 20 && y == 22) ? 832.0f : 0.0f; });
	float narrow_d = 0.0f;
	float const narrow_sl = SunShadow::Horizon_Slope_Hit(narrow_spur.Fine(), 20.42f, 21.65f, 0.0f, noon, narrow_d);
	Check(spur_cov > 0.85f && spur_d > 70.0f && spur_d < 200.0f && narrow_sl > 2.4f && narrow_d < 200.0f,
		"densified initial raymarch catches narrow cliff spur around d=152");
}

void Test_Penumbra(void)
{
	Check(SunShadow::Penumbra_Px(0.0f, 0.0f) == SunShadow::PENUMBRA_MIN, "a painted shadow's edge is half a pixel at its caster's foot");
	Check(SunShadow::Penumbra_Px(4.0f, 0.0f) <= 1.3f, "and stays about a pixel over its first few pixels (contact stays crisp)");
	bool rising = true;
	for (float r = 0.0f; r < 80.0f; r += 0.5f) {
		rising = rising && SunShadow::Penumbra_Px(r + 0.5f, 0.0f) >= SunShadow::Penumbra_Px(r, 0.0f);
	}
	Check(rising, "it widens smoothly with the run from the caster");
	Check(std::fabs(SunShadow::Penumbra_Px(30.0f, 0.0f) - (1.25f + 0.067f * 30.0f)) < 1.0e-4f, "a vehicle's 30 px shadow ends 3.3 px soft");
	Check(SunShadow::Penumbra_Px(200.0f, 0.0f) == SunShadow::PENUMBRA_MAX, "never wider than 4.5 px");
	Check(SunShadow::Penumbra_Px(0.0f, 1500.0f) == SunShadow::PENUMBRA_MAX, "an aircraft in flight casts a soft shadow all round");
	Check(SunShadow::Penumbra_Px(0.0f, 200.0f) > 1.5f && SunShadow::Penumbra_Px(0.0f, 200.0f) < SunShadow::PENUMBRA_MAX, "a caster two levels up: softer than at a foot, not yet fully soft");
	Check(SunShadow::Penumbra_Px(0.0f, -50.0f) == SunShadow::PENUMBRA_MIN && SunShadow::Penumbra_Px(-3.0f, 0.0f) == SunShadow::PENUMBRA_MIN, "a negative run or height counts as none");
	Check(SunShadow::PENUMBRA_MAX + 1.0f <= 6.0f, "the quad's margin (gpusprite.cpp CAST_SHADOW_MARGIN 6) holds the widest edge");
}

// The factor a 3D vehicle takes for the shade a sprite takes in its pixels.
void Test_Object_Factor()
{
	float rgb[3];
	SunShadow::Object_Factor(0.0f, 1.0f, rgb);
	Check(rgb[0] == 1.0f && rgb[1] == 1.0f && rgb[2] == 1.0f, "in the sun it keeps its colour");
	SunShadow::Object_Factor(0.4f, 0.0f, rgb);
	Check(std::fabs(rgb[0] - 0.6f) < 1.0e-6f && rgb[1] == rgb[0] && rgb[2] == rgb[0], "in the shadow it loses the deficit, the same in every channel");
	SunShadow::Object_Factor(0.4f, 1.0f, rgb);
	Check(rgb[0] < rgb[1] && rgb[1] < rgb[2] && std::fabs(rgb[2] - (1.0f - 0.84f * 0.4f)) < 1.0e-6f, "a snow day's shadow is blue");
	SunShadow::Object_Factor(0.9f, 0.0f, rgb);
	Check(rgb[1] == SunShadow::FACTOR_MIN, "it never goes black");
}

}

int main()
{
	Test_State();
	Test_Object_Factor();
	Test_Fine_Map();
	Test_Flat_And_Off();
	Test_Foot_Line();
	Test_Diagonal_Cliffs();
	Test_Length();
	Test_Receiver_Height();
	Test_Scales();
	Test_Sides_Edge_And_Shroud();
	Test_Faces();
	Test_Object_Shade();
	Test_Edge_And_Reach();
	Test_Reach();
	Test_Pack();
	Test_Cell_Builders();
	Test_Mountains();
	Test_Peak_Shadow();
	Test_Ground_Maps();
	Test_Ground_Budget();
	Test_Bridge_Geometry();
	Test_Bridge_Shelter();
	Test_Bridge_Changes();
	Test_Penumbra();
	Test_Falls();
	Test_Corner_And_Staircase_Jaggies();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
