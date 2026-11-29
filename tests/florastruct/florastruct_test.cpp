/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Flora structure read from a sprite's silhouette (florastruct.h).

#include "florastruct.h"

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

}

int main(void)
{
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
		&& u.CrownHalf == s.CrownHalf && u.TrunkHalf == s.TrunkHalf, "pack and unpack agree");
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
