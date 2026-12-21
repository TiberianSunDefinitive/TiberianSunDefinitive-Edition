/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holomark.h"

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

static bool Near(double a, double b, double eps) {return(std::fabs(a - b) <= eps);}

int main()
{
	using namespace HoloMark;

	// Lines and closing.
	std::vector<SubpathType> subs;
	CHECK(Parse_Path("M0,0 L10,0 L10,10 Z", subs));
	CHECK(subs.size() == 1);
	CHECK(subs[0].Points.size() == 3);
	CHECK(subs[0].Closed);

	// A cubic ends at its end point and starts from the current point.
	CHECK(Parse_Path("M0,0 C0,10 10,10 10,0", subs, 8));
	CHECK(subs[0].Points.size() == 9);
	CHECK(Near(subs[0].Points.back().X, 10.0, 1e-9) && Near(subs[0].Points.back().Y, 0.0, 1e-9));
	CHECK(Near(subs[0].Points[4].Y, 7.5, 1e-9));	// B(.5) of 0, 10, 10, 0

	// The falcon's ring: "A48,48 0 1,1 49.9,2" from (50, 2) is (nearly) the whole circle of radius 48 about (49.95, 50).
	CHECK(Parse_Path(GDI_SHAPES[0].D, subs));
	CHECK(subs.size() == 2);
	double worst = 0.0;
	for (PointType const & p : subs[0].Points) worst = std::max(worst, std::fabs(std::hypot(p.X - 49.95, p.Y - 50.0) - 48.0));
	CHECK(worst < 0.05);
	double maxy = 0.0;
	for (PointType const & p : subs[0].Points) maxy = std::max(maxy, p.Y);
	CHECK(Near(maxy, 98.0, 0.05));

	// Every path of the three symbols reads.
	for (char const * d : W3N_PATHS) CHECK(Parse_Path(d, subs) && !subs.empty());
	for (ShapeType const & s : GDI_SHAPES) CHECK(Parse_Path(s.D, subs) && !subs.empty());
	for (ShapeType const & s : NOD_SHAPES) CHECK(Parse_Path(s.D, subs) && !subs.empty());
	for (ShapeType const & s : CABAL_SHAPES) {
		CHECK(Parse_Path(s.D, subs) && !subs.empty());
		for (SubpathType const & sp : subs) {
			CHECK(!sp.Points.empty());
			for (PointType const & p : sp.Points) {
				CHECK(p.X >= -1.0 && p.X <= CABAL_VIEW_W + 1.0 && p.Y >= -1.0 && p.Y <= CABAL_VIEW_H + 1.0);
			}
		}
	}
	for (char const * d : GDI_CUT_POLYGONS) CHECK(Parse_Path(d, subs) && subs.size() == 1);
	for (CutLineType const & l : GDI_CUT_LINES) CHECK(Parse_Path(l.D, subs) && !subs[0].Closed);
	CHECK(!Parse_Path("M0,0 X1,1", subs));

	// The gradient's stops.
	CHECK(Gradient_At(0.0) == 0xEFE99C);
	CHECK(Gradient_At(1.0) == 0x46420E);
	CHECK(Gradient_At(0.495) == 0x333008);

	// The Nod copper (decision 27): Gemini's offsets, the same HSL lightness at every stop (light-to-dark kept),
	// the light stops at #FF8A2A's hue, the others at #E8501E's.
	{
		auto hsl = [](unsigned rgb, double & h, double & l) {
			double const r = ((rgb >> 16) & 0xFF) / 255.0, g = ((rgb >> 8) & 0xFF) / 255.0, b = (rgb & 0xFF) / 255.0;
			double const mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
			l = (mx + mn) / 2.0;
			h = d <= 0.0 ? 0.0 : mx == r ? 60.0 * std::fmod((g - b) / d + 6.0, 6.0) : mx == g ? 60.0 * ((b - r) / d + 2.0) : 60.0 * ((r - g) / d + 4.0);
		};
		double hot_h, line_h, l;
		hsl(0xFF8A2A, hot_h, l);
		hsl(0xE8501E, line_h, l);
		for (int i = 0; i < 7; i++) {
			CHECK(W3N_GRADIENT_NOD[i].Offset == W3N_GRADIENT[i].Offset);
			double gh, gl, nh, nl;
			hsl(W3N_GRADIENT[i].Rgb, gh, gl);
			hsl(W3N_GRADIENT_NOD[i].Rgb, nh, nl);
			CHECK(Near(nl, gl, 1.0 / 255.0));
			CHECK(Near(nh, gl >= 0.5 ? hot_h : line_h, 1.5));
		}
		CHECK(Gradient_At(0.0, true) == 0xEFC19C);
		CHECK(Gradient_At(1.0, true) == 0x461C0E);
		CHECK(Gradient_At(0.495, false) == 0x333008);
	}

	// The split: at scale 1 rows 44 and 47 keep .4 of themselves, rows 45 and 46 nothing.
	CHECK(Near(Split_Keep(44.0, 1.0), 0.4, 1e-9));
	CHECK(Near(Split_Keep(45.0, 1.0), 0.0, 1e-9));
	CHECK(Near(Split_Keep(47.0, 1.0), 0.4, 1e-9));
	CHECK(Near(Split_Keep(10.0, 1.0), 1.0, 1e-9));

	// The blur keeps the total away from the edges.
	{
		int const w = 41, h = 41;
		std::vector<float> plane((size_t)w * h, 0.0f);
		plane[20 * w + 20] = 1.0f;
		Gaussian_Blur(plane, w, h, 2.0);
		double sum = 0.0;
		for (float v : plane) sum += v;
		CHECK(Near(sum, 1.0, 1e-4));
		CHECK(plane[20 * w + 20] > plane[20 * w + 22]);
	}

	// A flat surface lights at ks * (N.H)^n with N straight up: H.z = (1 + sin 48) / |L + z|.
	{
		int const w = 8, h = 8;
		std::vector<float> flat((size_t)w * h, 1.0f);
		std::vector<float> spec;
		BevelType const b;
		Specular(flat, w, h, b, spec);
		double const lz = std::sin(48.0 * 3.14159265358979323846 / 180.0), lxy = std::cos(48.0 * 3.14159265358979323846 / 180.0);
		double const hz = (lz + 1.0) / std::sqrt(lxy * lxy + (lz + 1.0) * (lz + 1.0));
		double const expect = 0.95 * std::pow(hz, 24.0);
		CHECK(Near(spec[(4 * w + 4) * 4 + 0], expect, 1e-5));					// red of #fffad0 is 1
		CHECK(Near(spec[(4 * w + 4) * 4 + 3], expect, 1e-5));					// alpha is the largest channel
		CHECK(Near(spec[(4 * w + 4) * 4 + 2], expect * 0xD0 / 255.0, 1e-5));
	}

	// The bevel leaves an empty picture empty and keeps a solid picture's inside, lit by the flat specular.
	{
		int const w = 32, h = 32;
		std::vector<float> rgba((size_t)w * h * 4, 0.0f);
		Bevel(rgba, w, h, 1.0);
		bool empty = true;
		for (float v : rgba) empty = empty && v == 0.0f;
		CHECK(empty);
		for (int y = 4; y < 28; y++) for (int x = 4; x < 28; x++) {
			float * p = &rgba[((size_t)y * w + x) * 4];
			p[0] = p[1] = p[2] = 0.2f;
			p[3] = 1.0f;
		}
		Bevel(rgba, w, h, 1.0);
		float const * c = &rgba[((size_t)16 * w + 16) * 4];
		CHECK(Near(c[3], 1.0, 1e-5));
		CHECK(c[0] > 0.2f && c[0] < 0.5f);	// .2 under the flat highlight (about .18 of #fffad0)
		// The top-left edge faces the light (azimuth 232: up and left): brighter than the bottom-right one.
		float const * tl = &rgba[((size_t)5 * w + 5) * 4];
		float const * br = &rgba[((size_t)26 * w + 26) * 4];
		CHECK(tl[0] > br[0]);
	}

	if (Failures == 0) std::printf("holomark: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
