/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Flora structure read from a sprite's silhouette (florastruct.h), the light of a plant after its HD picture (plantglow.h) and the ways a plant moves
// (plantmotion.h).

#include "florastruct.h"
#include "plantglow.h"
#include "plantmotion.h"

#include <algorithm>
#include <cmath>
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

void Test_Plant_Motion(void)
{
	PlantMotion::Motion m;
	Check(PlantMotion::Parse("writhe,45", m) && m.How == PlantMotion::WRITHE && m.Amount == 0.45f, "a line names the way and the percent");
	Check(PlantMotion::Parse(" Breathe ", m) && m.How == PlantMotion::BREATHE && m.Amount == 1.0f, "without a number it is all of it");
	Check(PlantMotion::Parse("none,100", m) && m.How == PlantMotion::STILL && PlantMotion::Parse("sway, 900", m) && m.How == PlantMotion::SWAY && m.Amount == 2.0f,
		"there is an upper limit");
	Check(!PlantMotion::Parse("dance,50", m) && !PlantMotion::Parse("", m) && m.How == PlantMotion::SWAY, "a line that names no way changes nothing");

	bool foot_still = true;
	bool in_bounds = true;
	bool in_room = true;
	bool snakes = false;
	int swelling = 0;
	int steps = 0;
	int top_late = 0;
	PlantMotion::Motion const breathe = { PlantMotion::BREATHE, 1.0f };
	PlantMotion::Motion const writhe = { PlantMotion::WRITHE, 1.0f };
	int const wide = 60;
	int const tall = 90;
	float const breath_px = std::max(0.5f * float(wide) * PlantMotion::Look::BREATH_WIDER, float(tall) * PlantMotion::Look::BREATH_TALLER);
	for (int plant = 0; plant < 20; plant++) {
		float const turn = float(plant) / 20.0f + 0.013f;
		double const period = PlantMotion::Period(PlantMotion::Look::BREATH_SECONDS, turn);
		in_bounds = in_bounds && period >= 4.0 && period <= 7.0;
		float middle_peak = -1.0f, top_peak = -1.0f;
		double middle_at = 0.0, top_at = 0.0;
		for (int i = 0; i < 400; i++) {
			double const seconds = 100.0 + period * i / 400.0;
			foot_still = foot_still && PlantMotion::Breath(turn, 0.0f, seconds) == 0.0f && PlantMotion::Writhe(turn, 0.0f, seconds) == 0.0f;
			float const breath = PlantMotion::Breath(turn, 1.0f, seconds);
			float const shift = PlantMotion::Writhe(turn, 1.0f, seconds);
			in_bounds = in_bounds && breath >= 0.0f && breath <= 1.0f && std::fabs(shift) <= 0.0421f;
			in_room = in_room && breath * breath_px < float(PlantMotion::Margin(breathe, wide, tall)) - 1.0f
				&& std::fabs(shift) * float(tall) < float(PlantMotion::Margin(writhe, wide, tall)) - 1.0f;
			snakes = snakes || shift * PlantMotion::Writhe(turn, 0.4f, seconds) < -0.00002f;
			swelling += (PlantMotion::Breath(turn, 1.0f, seconds + 0.001) > breath) ? 1 : 0;
			steps++;
			float const middle = PlantMotion::Breath(turn, 0.4f, seconds);
			if (middle > middle_peak) {
				middle_peak = middle;
				middle_at = seconds;
			}
			if (breath > top_peak) {
				top_peak = breath;
				top_at = seconds;
			}
		}
		double const late = PlantMotion::Fract((top_at - middle_at) / period);
		top_late += (late > 0.07 && late < 0.11) ? 1 : 0;
	}
	Check(foot_still, "the foot of a plant never moves");
	Check(in_bounds, "its movements keep their measures");
	Check(in_room, "the picture has room for them");
	Check(snakes, "an arm bends both ways at once");
	Check(swelling > steps * 57 / 100 && swelling < steps * 63 / 100, "it breathes in for longer than out");
	Check(top_late == 20, "and its top follows the middle");
}

// A 40 x 60 sprite: a 4 px trunk from row 59 up to row 29, a 30 px wide crown from row 28 to row 4.
std::vector<unsigned char> Tree(int & w, int & h)
{
	w = 40;
	h = 60;
	std::vector<unsigned char> m(size_t(w) * size_t(h), 0);
	for (int y = 29; y < 60; y++) {
		for (int x = 18; x < 22; x++) {
			m[size_t(y) * size_t(w) + size_t(x)] = 1;
		}
	}
	for (int y = 4; y < 29; y++) {
		for (int x = 5; x < 35; x++) {
			m[size_t(y) * size_t(w) + size_t(x)] = 1;
		}
	}
	return m;
}

// A colour as shares of the three Tiberium colours and back: how far is it from the colour, both at the same brightness?
float Mix_Error(float const (&rgb)[3], float (&mix)[3])
{
	PlantGlow::Mix(rgb, mix);
	float back[3] = {};
	PlantGlow::Blend(mix, back);
	float const brightest = std::max(rgb[0], std::max(rgb[1], rgb[2]));
	float error = 0.0f;
	for (int c = 0; c < 3; c++) {
		error = std::max(error, std::fabs(back[c] / PlantGlow::BRIGHTEST - rgb[c] / brightest));
	}
	return error;
}


void Test_Plant_Glow(void)
{
	Check(PlantGlow::Weight(0.0f, false) == 0 && PlantGlow::Weight(1.0f, false) == 0, "a picture with hardly any glow gives no light");
	Check(PlantGlow::Weight(10.0f, false) == 85 && PlantGlow::Weight(10.0f, true) == 85, "ten pixels of glow are a third of a grown cell");
	Check(PlantGlow::Weight(500.0f, false) == PlantGlow::MOST, "a large plant is capped");
	Check(PlantGlow::Weight(500.0f, true) == PlantGlow::MOST_TOUCHED, "one that is only touched is capped lower");

	float mix[3] = {};
	float const olive[3] = { 0.8f, 0.8f, 0.4f };
	Check(Mix_Error(olive, mix) < 0.02f, "olive comes out as olive");
	Check(mix[0] > 0.35f && mix[2] > 0.35f && mix[1] < 0.15f, "olive is green and red with a little blue");
	float const teal[3] = { 0.15f, 0.8f, 0.7f };
	Check(Mix_Error(teal, mix) < 0.08f, "teal comes out as teal");
	Check(mix[0] > 0.2f && mix[1] > 0.4f && mix[2] < PlantGlow::LEAST_SHARE, "teal is blue and green without red");
	Check(std::fabs(mix[0] + mix[1] + mix[2] - 1.0f) < 0.001f, "the shares make one");
	float rgb[3] = {};
	float const frond[3] = { 0.44f, 0.41f, 0.23f };
	float const stem[3] = { 0.44f, 0.34f, 0.26f };
	PlantGlow::Colour(frond, stem, rgb);
	Check(rgb[1] > 2.0f * rgb[0] && rgb[1] > 2.0f * rgb[2], "a faint green glow on brown fronds is green");
	PlantGlow::Mix(rgb, mix);
	Check(mix[0] > 0.7f && PlantGlow::Haze_Gain(mix) < 1.35f, "and its haze is green");
	float const single[3] = { 1.0f, 0.0f, 0.0f };
	float const mixed[3] = { 0.5f, 0.0f, 0.5f };
	Check(PlantGlow::Haze_Gain(single) == 1.0f, "the haze of one colour keeps its weight");
	Check(std::fabs(PlantGlow::Haze_Gain(mixed) * 0.66f - 1.0f) < 0.01f, "the haze of green and red is made as bright as one of them");
	for (int s = 0; s < 3; s++) {
		float const (&pure)[3] = PlantGlow::SPECIES_RGB[s];
		PlantGlow::Mix(pure, mix);
		Check(mix[s] > 0.99f, "a pure colour is that colour alone");
		PlantGlow::Mix(PlantGlow::HAZE_RGB[s], mix, PlantGlow::HAZE_RGB);
		Check(mix[s] > 0.99f, "a pure haze is that haze alone");
	}
	float const amber[3] = { 0.70f, 0.70f, 0.20f };
	float const amber_at_night[3] = { 0.70f * 0.71f, 0.70f * 1.19f, 0.20f * 1.01f };
	float mix_at_night[3] = {};
	PlantGlow::Mix(amber, mix, PlantGlow::HAZE_RGB);
	PlantGlow::Mix(amber_at_night, mix_at_night, PlantGlow::HAZE_RGB);
	Check(mix[2] > 0.45f && mix_at_night[2] < 0.35f, "the haze of an amber glow is greener in a green night, as the glow is");
	float const black[3] = {};
	PlantGlow::Mix(black, mix);
	Check(mix[0] == 1.0f && mix[1] == 0.0f && mix[2] == 0.0f, "no colour is green");
	float const field[3] = { 700.0f, 0.0f, 0.0f };
	PlantGlow::Blend(field, rgb);
	Check(std::fabs(rgb[0] - 0.20f) < 0.001f && std::fabs(rgb[1] - 0.85f) < 0.001f && std::fabs(rgb[2] - 0.25f) < 0.001f, "a patch of green alone keeps the light of a green field");
}

}

int main(void)
{
	Test_Plant_Glow();
	Test_Plant_Motion();
	int w = 0;
	int h = 0;
	std::vector<unsigned char> tree = Tree(w, h);
	FloraStructure s = Flora_Analyse(tree.data(), w, h);
	Check(s.Valid && !s.Bare, "a trunk with a crown is read");
	Check(s.Base == 0 && s.Top == 56, "foot on the image bottom, top 56 rows up");
	Check(s.Crown == 31, "the crown starts above the trunk");
	Check(s.Axis >= 18 && s.Axis <= 21, "the axis is on the trunk");
	Check(s.CrownHalf >= 14 && s.CrownHalf <= 17, "the crown reach is half its width");

	std::vector<unsigned char> clipped(tree);
	for (int y = h - 6; y < h; y++) {
		for (int x = 0; x < w; x++) {
			clipped[size_t(y) * size_t(w) + size_t(x)] = 0;
		}
	}
	FloraStructure c = Flora_Analyse(clipped.data(), w, h);
	Check(c.Valid && c.Base == 6, "rows of empty canvas under the foot are the base");

	// A bush: wide from the foot.
	std::vector<unsigned char> bush(size_t(w) * size_t(h), 0);
	for (int y = 30; y < 60; y++) {
		for (int x = 8; x < 32; x++) {
			bush[size_t(y) * size_t(w) + size_t(x)] = 1;
		}
	}
	FloraStructure b = Flora_Analyse(bush.data(), w, h);
	Check(b.Valid && b.Crown == b.Base, "a bush is all crown");

	// A bare tree: a thin trunk and thin branches, no wide row.
	std::vector<unsigned char> bare(size_t(w) * size_t(h), 0);
	for (int y = 4; y < 60; y++) {
		bare[size_t(y) * size_t(w) + 20] = 1;
		bare[size_t(y) * size_t(w) + 21] = 1;
	}
	FloraStructure d = Flora_Analyse(bare.data(), w, h);
	Check(d.Valid && d.Bare && d.Crown > d.Base && d.Crown < d.Top, "a bare tree gets the default split");

	// Too small or empty.
	std::vector<unsigned char> tiny(size_t(w) * size_t(h), 0);
	tiny[size_t(30) * size_t(w) + 5] = 1;
	Check(!Flora_Analyse(tiny.data(), w, h).Valid, "a single pixel has no structure");
	Check(!Flora_Analyse(nullptr, 0, 0).Valid, "no mask, no structure");

	// Packing round trip.
	float z = 0.0f;
	float pw = 0.0f;
	Flora_Pack(s, z, pw);
	FloraStructure u = Flora_Unpack(z, pw);
	Check(u.Valid && u.Base == s.Base && u.Crown == s.Crown && u.Top == s.Top && u.Axis == s.Axis
		&& u.CrownHalf == s.CrownHalf && u.TrunkHalf == s.TrunkHalf && !u.Bare, "pack and unpack agree");
	// Fx_Flora_Bend removes the high byte to recover the reach and axis.
	for (auto const & stem : { FloraStructure{ true, 0, 23, 50, 11, 6, 17, true }, FloraStructure{ true, 1, 61, 229, 255, 63, 255, true } }) {
		Flora_Pack(stem, z, pw);
		FloraStructure const decoded = Flora_Unpack(z, pw);
		Check(decoded.Valid && decoded.Bare && decoded.Base == stem.Base && decoded.Crown == stem.Crown && decoded.Top == stem.Top
			&& decoded.Axis == stem.Axis && decoded.TrunkHalf == stem.TrunkHalf && decoded.CrownHalf == stem.CrownHalf, "a bare stem keeps its full silhouette");
		float const width_code = std::floor(pw / 65536.0f);
		float const rest = pw - 65536.0f * width_code;
		float const reach = std::floor(rest / 256.0f);
		Check(reach == float(stem.CrownHalf) && rest - 256.0f * reach == float(stem.Axis) && reach < 2.5f * width_code, "bare stems skip branch flutter and preserve the crown in the shader");
	}
	Flora_Pack(FloraStructure{ false, 0, 0, 0, 0, 0, 0, false }, z, pw);
	Check(z == 0.0f && !Flora_Unpack(z, pw).Valid, "an invalid structure packs to zero");

	// Sway profile: rigid foot, small trunk head, full top.
	Check(Flora_Sway_Profile(s, 0.0f) == 0.0f, "no movement at the foot");
	Check(Flora_Sway_Profile(s, 0.3f * float(s.Crown - s.Base)) == 0.0f, "the lower trunk is rigid");
	float const head = Flora_Sway_Profile(s, float(s.Crown - s.Base) - 0.01f);
	Check(head > 0.0f && head <= FloraSwayLook::TRUNK_FLEX + 1.0e-4f, "the trunk head flexes a little");
	float const mid = Flora_Sway_Profile(s, 0.5f * float(s.Crown - s.Base + s.Top - s.Base));
	float const top = Flora_Sway_Profile(s, float(s.Top - s.Base));
	Check(mid > head && mid < top, "the crown moves more toward its top");
	Check(top > 0.99f && top < 1.01f, "the top takes the full movement");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
