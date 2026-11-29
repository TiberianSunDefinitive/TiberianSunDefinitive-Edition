/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sun shadows on the ground (sunshadow.h): the sun state, the horizon slope on a small height map and the colour scales.

#include "sunshadow.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int const N = 40;
int const CLIFF_ROW = 24;			// Rows at and below it (toward the sun, +Y) stand above the rest.

std::vector<uint16_t> Make_Map(float high_leptons)
{
	std::vector<uint16_t> m(static_cast<size_t>(N) * N, 0);
	for (int y = CLIFF_ROW; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			m[static_cast<size_t>(y) * N + x] = static_cast<uint16_t>(high_leptons * SunShadow::OCC_SCALE);
		}
	}
	return m;
}

SunShadow::Field Field_Of(std::vector<uint16_t> const & m)
{
	SunShadow::Field f;
	f.W = N;
	f.H = N;
	f.Cells = m.data();
	return f;
}

// Rows north of the cliff that its shadow covers, counted from the foot, in one column.
int Shaded_Rows(SunShadow::Field const & f, SunShadow::State const & s)
{
	int n = 0;
	for (int y = CLIFF_ROW - 1; y >= 0; --y) {
		float const slope = SunShadow::Horizon_Slope(f, 20.5f, static_cast<float>(y) + 0.5f, s);
		if (SunShadow::Occlusion(slope, s.Tan) > 0.5f) {
			n++;
		} else {
			break;
		}
	}
	return n;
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
	Check(std::fabs(SunShadow::Shadow_Length(dusk, 100.0f) - 130.0f) < 0.01f, "shadow length is height x tan x stretch");
	Check(SunShadow::Shadow_Length(s, -5.0f) == 0.0f, "no negative length");
}

void Test_Flat_And_Off(void)
{
	std::vector<uint16_t> const flat(static_cast<size_t>(N) * N, static_cast<uint16_t>(208 * SunShadow::OCC_SCALE));
	SunShadow::Field const f = Field_Of(flat);
	SunShadow::State const s = SunShadow::Make_State(true, 0.3f, 1.3f);
	float const slope = SunShadow::Horizon_Slope(f, 10.5f, 10.5f, s);
	Check(slope <= 0.0f, "level ground has no horizon slope");
	Check(std::fabs(SunShadow::Ground_Factor(s, slope) - 1.0f) < 1.0e-5f, "level ground is not scaled");
	SunShadow::State off = s;
	off.On = false;
	std::vector<uint16_t> const m = Make_Map(416.0f);
	Check(SunShadow::Sprite_Deficit(off, Field_Of(m), 20.5f, 23.5f) == 0.0f, "off: objects take no shade");
	Check(SunShadow::Sprite_Deficit(s, SunShadow::Field(), 20.5f, 23.5f) == 0.0f, "no field: objects take no shade");
}

void Test_Reference_Is_Identity(void)
{
	std::vector<uint16_t> const m = Make_Map(416.0f);
	SunShadow::Field const f = Field_Of(m);
	SunShadow::State const ref = SunShadow::Make_State(true, 0.5f, 1.0f);
	bool same = true;
	for (int y = 0; y < N; ++y) {
		for (int x = 0; x < N; ++x) {
			float const slope = SunShadow::Horizon_Slope(f, x + 0.5f, y + 0.5f, ref);
			same = same && std::fabs(SunShadow::Ground_Factor(ref, slope) - 1.0f) < 1.0e-5f;
		}
	}
	Check(same, "at the reference sun the ground colour is unchanged everywhere");
}

void Test_Length_Follows_Stretch(void)
{
	std::vector<uint16_t> const m = Make_Map(832.0f);
	SunShadow::Field const f = Field_Of(m);
	int const noon = Shaded_Rows(f, SunShadow::Make_State(true, 0.5f, 1.0f));
	int const dusk = Shaded_Rows(f, SunShadow::Make_State(true, 0.38f, 1.3f));
	int const low = Shaded_Rows(f, SunShadow::Make_State(true, 0.5f, 0.5f));
	char what[96];
	std::snprintf(what, sizeof(what), "shadow reaches %d rows at 0.5x, %d at 1.0x, %d at 1.3x", low, noon, dusk);
	Check(low < noon && noon < dusk && noon >= 1, what);
	std::vector<uint16_t> const tall = Make_Map(1248.0f);
	Check(Shaded_Rows(Field_Of(tall), SunShadow::Make_State(true, 0.5f, 1.0f)) > noon, "a taller cliff throws a longer shadow");
}

void Test_Dusk_And_Night_Scales(void)
{
	std::vector<uint16_t> const m = Make_Map(832.0f);
	SunShadow::Field const f = Field_Of(m);
	SunShadow::State const dusk = SunShadow::Make_State(true, 0.5f, 1.3f);
	float gain = 0.0f;
	float least = 1.0f;
	for (int y = CLIFF_ROW - 1; y >= 0; --y) {
		float const slope = SunShadow::Horizon_Slope(f, 20.5f, y + 0.5f, dusk);
		gain = std::max(gain, SunShadow::Occlusion(slope, dusk.Tan) - SunShadow::Occlusion(slope, dusk.TanRef));
		least = std::min(least, SunShadow::Ground_Factor(dusk, slope));
	}
	Check(gain > 0.3f, "the dusk shadow covers ground the reference shadow does not");
	Check(least < 0.8f && least >= SunShadow::FACTOR_MIN, "and darkens it");
	SunShadow::State const night = SunShadow::Make_State(true, 0.25f, 1.0f);
	float const foot = SunShadow::Horizon_Slope(f, 20.5f, CLIFF_ROW - 0.5f, night);
	float const f_night = SunShadow::Ground_Factor(night, foot);
	Check(std::fabs(f_night - 1.0f) < 1.0e-5f, "the foot is never lifted above the art at night (darkness 0.25 against 0.5)");
	SunShadow::State const storm = SunShadow::Make_State(true, 0.1f, 1.0f);
	Check(std::fabs(SunShadow::Ground_Factor(storm, foot) - 1.0f) < 1.0e-5f, "nor under heavy cloud");
}

void Test_Sides_Edge_And_Shroud(void)
{
	std::vector<uint16_t> const m = Make_Map(416.0f);
	SunShadow::Field const f = Field_Of(m);
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.3f);
	Check(SunShadow::Horizon_Slope(f, 20.5f, 30.5f, s) <= 0.0f, "high ground beside the cliff is not shaded by it");
	Check(SunShadow::Horizon_Slope(f, 20.5f, N - 0.5f, s) <= 0.0f, "the map edge adds no occluder");
	std::vector<uint16_t> const shroud(static_cast<size_t>(N) * N, 0);
	Check(SunShadow::Horizon_Slope(Field_Of(shroud), 20.5f, 23.5f, s) <= 0.0f, "shroud (zero heights) casts nothing");
	std::vector<uint16_t> const ramp = Make_Map(90.0f);
	Check(SunShadow::Horizon_Slope(Field_Of(ramp), 20.5f, 23.5f, s) <= 0.0f, "a one level step throws no shadow");
	// A cell the shroud test hides holds zero, though its tile is drawn: its high neighbours must not shade it.
	std::vector<uint16_t> hidden = Make_Map(416.0f);
	hidden[static_cast<size_t>(30) * N + 20] = 0;
	Check(SunShadow::Horizon_Slope(Field_Of(hidden), 20.5f, 30.5f, s) > 0.0f, "a hidden cell reads as a pit under its neighbours");
	Check(SunShadow::Horizon_Slope(Field_Of(hidden), 20.5f, 30.5f, s, 416.0f) <= 0.0f, "its own height, given, keeps its neighbours from shading it");
}

void Test_Object_Shade(void)
{
	std::vector<uint16_t> const m = Make_Map(416.0f);
	SunShadow::Field const f = Field_Of(m);
	SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
	float const in = SunShadow::Sprite_Deficit(s, f, 20.5f, CLIFF_ROW - 0.5f);
	float const out = SunShadow::Sprite_Deficit(s, f, 20.5f, 5.5f);
	Check(in > 0.15f && in <= 0.4f + 1.0e-4f && out == 0.0f, "an object in the shadow loses 0.8 x the darkness, one in the sun nothing");
	float worst = 0.0f;
	float prev = SunShadow::Sprite_Deficit(s, f, 20.5f, 8.0f);
	for (float y = 8.0f; y < 23.95f; y += 0.05f) {
		float const d = SunShadow::Sprite_Deficit(s, f, 20.5f, y);
		worst = std::max(worst, std::fabs(d - prev));
		prev = d;
	}
	char what[96];
	std::snprintf(what, sizeof(what), "the shade is continuous in position (largest step %.3f per 0.05 cell)", worst);
	Check(worst < 0.15f, what);
	SunShadow::State const night = SunShadow::Make_State(true, 0.25f, 1.0f);
	Check(SunShadow::Sprite_Deficit(night, f, 20.5f, CLIFF_ROW - 0.5f) < in, "moonlit shadows are lighter than sunlit ones");
}

void Test_Pack(void)
{
	SunShadow::State const s = SunShadow::Make_State(true, 0.4f, 1.2f);
	float u[12];
	SunShadow::Pack_Uniforms(s, u);
	Check(u[0] == 1.0f && u[4] == s.Tan && u[6] == 0.4f && u[10] == SunShadow::BIAS, "uniforms carry the state");
	SunShadow::State off = s;
	off.On = false;
	SunShadow::Pack_Uniforms(off, u);
	Check(u[0] == 0.0f, "off packs zero");
}

}

int main()
{
	Test_State();
	Test_Flat_And_Off();
	Test_Reference_Is_Identity();
	Test_Length_Follows_Stretch();
	Test_Dusk_And_Night_Scales();
	Test_Sides_Edge_And_Shroud();
	Test_Object_Shade();
	Test_Pack();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
