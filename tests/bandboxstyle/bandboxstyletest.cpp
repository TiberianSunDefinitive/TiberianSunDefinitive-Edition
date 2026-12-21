/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for UI.INI selection band styling helpers (#459).

#include "bandboxstyle.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main(void)
{
	using BandBoxStyle::Build_Geometry;
	using BandBoxStyle::Clamp_Transparency;
	using BandBoxStyle::Geometry;
	using BandBoxStyle::Interpolate_Tint;
	using BandBoxStyle::Parse_Tint_Colors;
	using BandBoxStyle::Rgb;

	Rgb dark{10, 20, 30};
	Rgb light{40, 50, 60};
	Check(Parse_Tint_Colors("(0,12,24),(200,220,255)", dark, light) && dark == Rgb{0, 12, 24} && light == Rgb{200, 220, 255}, "parses compact tint pair");
	Check(Parse_Tint_Colors(" ( 1 , 2 , 3 ) , ( 4 , 5 , 6 ) ", dark, light) && dark == Rgb{1, 2, 3} && light == Rgb{4, 5, 6}, "parses spaced tint pair");

	Rgb keep_dark{11, 22, 33};
	Rgb keep_light{44, 55, 66};
	Check(!Parse_Tint_Colors(nullptr, keep_dark, keep_light) && keep_dark == Rgb{11, 22, 33}, "rejects null without mutating output");
	Check(!Parse_Tint_Colors("", keep_dark, keep_light), "rejects empty string");
	Check(!Parse_Tint_Colors("(1,2,3)", keep_dark, keep_light), "rejects single triplet");
	Check(!Parse_Tint_Colors("(1,2,3),(4,5)", keep_dark, keep_light), "rejects incomplete second triplet");
	Check(!Parse_Tint_Colors("(1,2,3),(4,5,256)", keep_dark, keep_light), "rejects channel above 255");
	Check(!Parse_Tint_Colors("(-1,2,3),(4,5,6)", keep_dark, keep_light), "rejects negative channel");
	Check(!Parse_Tint_Colors("(1,2,3),(4,5,6) extra", keep_dark, keep_light), "rejects trailing garbage");
	Check(keep_dark == Rgb{11, 22, 33} && keep_light == Rgb{44, 55, 66}, "failed parses preserve outputs");

	Check(Clamp_Transparency(-10) == 0, "clamps negative transparency to 0");
	Check(Clamp_Transparency(0) == 0, "keeps transparency 0");
	Check(Clamp_Transparency(45) == 45, "keeps in-range transparency");
	Check(Clamp_Transparency(150) == 100, "clamps transparency above 100");

	Rgb const low{10, 30, 50};
	Rgb const high{110, 230, 250};
	Check(Interpolate_Tint(low, high, -20) == low, "ambient below 0 yields dark color");
	Check(Interpolate_Tint(low, high, 0) == low, "ambient 0 yields dark color");
	Check(Interpolate_Tint(low, high, 50) == Rgb{60, 130, 150}, "ambient 50 yields exact midpoint");
	Check(Interpolate_Tint(low, high, 100) == high, "ambient 100 yields light color");
	Check(Interpolate_Tint(low, high, 140) == high, "ambient above 100 yields light color");

	Geometry const plain = Build_Geometry(10, 20, 30, 40, false, false);
	Check(plain.ShadowCount == 0 && plain.BorderCount == 1 && plain.Borders[0] == Geometry::Box{10, 20, 30, 40}, "default geometry draws single border");

	Geometry const thick_shadow = Build_Geometry(10, 20, 30, 40, true, true);
	Check(thick_shadow.ShadowCount == 2 && thick_shadow.BorderCount == 2
		&& thick_shadow.Shadows[0] == Geometry::Box{11, 21, 30, 40}
		&& thick_shadow.Shadows[1] == Geometry::Box{12, 22, 28, 38}
		&& thick_shadow.Borders[0] == Geometry::Box{10, 20, 30, 40}
		&& thick_shadow.Borders[1] == Geometry::Box{11, 21, 28, 38}, "thick+shadow geometry emits outer and inset boxes");

	Geometry const tiny1 = Build_Geometry(5, 6, 1, 1, true, true);
	Check(tiny1.ShadowCount == 1 && tiny1.BorderCount == 1, "1x1 thick drag skips empty inset");

	Geometry const tiny2 = Build_Geometry(5, 6, 2, 2, true, true);
	Check(tiny2.ShadowCount == 1 && tiny2.BorderCount == 1, "2x2 thick drag skips degenerate inset");

	Geometry const empty = Build_Geometry(5, 6, 0, 10, true, true);
	Check(empty.ShadowCount == 0 && empty.BorderCount == 0, "zero-sized drag emits nothing");

	return Failures == 0 ? 0 : 1;
}
