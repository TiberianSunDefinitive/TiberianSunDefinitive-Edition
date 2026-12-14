/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Reference numbers were computed by running the preview's own formulas
// (menu-reconcile/mock-src/template.html) in node, at the line named beside each.

#include "holodome.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

static bool Near(double a, double b, double eps)
{
	return(std::fabs(a - b) <= eps);
}


static HoloDome::DomeType Menu_Dome(void)
{
	HoloDome::LayoutType l = HoloDome::Layout_Menu();
	HoloDome::DomeType d;
	d.CX = l.CX;
	d.CY = l.CY;
	d.R = l.R;
	d.Lat = 40.0;
	d.Lon = -98.0;
	HoloDome::Orient(d);
	return(d);
}


// layout(), template.html:265-271.
static void Test_Layout(void)
{
	HoloDome::LayoutType m = HoloDome::Layout_Menu();
	CHECK(Near(m.CX, 2560.0, 1e-9) && Near(m.CY, 1070.48, 1e-9) && Near(m.R, 478.5714, 1e-3));
	HoloDome::LayoutType t1 = HoloDome::Layout_Tour(1.0);
	CHECK(Near(t1.CX, 1400.0, 1e-9) && Near(t1.R, 880.0, 1e-9) && Near(t1.CY, 1244.0, 1e-9));
	HoloDome::LayoutType t2 = HoloDome::Layout_Tour(2.4);
	CHECK(Near(t2.R, 2112.0, 1e-9) && Near(t2.CY, 1575.5953, 1e-3));
}


// orient() and proj(), template.html:272-280.
static void Test_Orient_Project(void)
{
	HoloDome::DomeType d = Menu_Dome();
	double const m[9] = {-0.139173, 0.0, 0.990268, 0.453639, 0.888902, 0.063755, -0.880251, 0.458097, -0.123711};
	for (int i = 0; i < 9; i++) CHECK(Near(d.M[i], m[i], 1e-6));
	HoloDome::PointType p = HoloDome::Project(d, 40.0, -98.0);
	CHECK(Near(p.X, 2560.0, 1e-6) && Near(p.Y, 964.97784, 1e-3) && p.Visible);
	p = HoloDome::Project(d, 51.0, 0.0);
	CHECK(Near(p.X, 2858.24373, 1e-3) && Near(p.Y, 720.67836, 1e-3) && p.Visible);
	p = HoloDome::Project(d, -30.0, 20.0);
	CHECK(Near(p.X, 2925.94204, 1e-3) && Near(p.Y, 1194.04733, 1e-3) && !p.Visible);
}


// Unproject inverts Project wherever the point is on the visible half.
static void Test_Round_Trip(void)
{
	HoloDome::DomeType d = Menu_Dome();
	d.Dome = false;
	HoloDome::Orient(d);
	int tried = 0;
	for (int lat = -80; lat <= 80; lat += 10) {
		for (int lon = -180; lon < 180; lon += 15) {
			double v[3];
			HoloDome::View_Vector(d, lat, lon, v);
			if (v[2] < 0.05) continue;
			HoloDome::PointType p = HoloDome::Project(d, lat, lon);
			double la, lo;
			CHECK(HoloDome::Unproject_LatLon(d, p.X, p.Y, la, lo));
			double dl = std::fmod(lo - lon + 540.0, 360.0) - 180.0;
			CHECK(Near(la, lat, 1e-5) && Near(dl, 0.0, 1e-5));
			tried++;
		}
	}
	CHECK(tried > 100);

	// The dome hides the lower half: the screen centre is on it, a point just under the rim is not.
	HoloDome::DomeType h = Menu_Dome();
	double v[3];
	CHECK(HoloDome::On_Globe(h, h.CX, h.CY - h.R * 0.5, v));
	CHECK(!HoloDome::On_Globe(h, h.CX, h.CY + h.R * 0.9, v));
	CHECK(!HoloDome::On_Globe(h, h.CX + h.R * 1.01, h.CY, v));
}


static void Test_Pick(void)
{
	HoloDome::DomeType d = Menu_Dome();
	HoloDome::RectType clip = HoloDome::Layout_Menu().Clip;
	int const w = 360, h = 180;
	std::vector<uint8_t> ids((size_t)w * h, 0);
	// Territory slot 4 covers 30..50 N, 110..90 W.
	for (int y = 120; y < 140; y++) for (int x = 70; x < 90; x++) ids[(size_t)y * w + x] = 5;
	HoloDome::PointType p = HoloDome::Project(d, 40.0, -98.0);
	CHECK(HoloDome::Pick(d, clip, p.X, p.Y, ids.data(), w, h) == 4);
	p = HoloDome::Project(d, 51.0, 0.0);
	CHECK(HoloDome::Pick(d, clip, p.X, p.Y, ids.data(), w, h) == -1);
	CHECK(HoloDome::Pick(d, clip, 100.0, 100.0, ids.data(), w, h) == -2);
}


static void Test_Beam(void)
{
	HoloDome::DomeType d = Menu_Dome();
	CHECK(Near(HoloDome::Beam_Azimuth(d, 51.0, 0.0), 1.8738876, 1e-6));
	CHECK(HoloDome::Beam_Azimuth(d, 40.0, -60.0) > 0.0);
	CHECK(HoloDome::Beam_Azimuth(d, 40.0, -140.0) < 0.0);
}


// The corona energies after 60 steps of the preview's loop at 1/60 s with the beam at 0.5 rad.
static void Test_Corona(void)
{
	float e[HoloDome::CORONA_NEEDLES] = {};
	double last = -1.0;
	for (int s = 0; s < 60; s++) {
		double t = s / 60.0;
		double dt = std::min(0.08, std::max(0.001, last < 0.0 ? 0.0 : t - last));
		last = t;
		HoloDome::Corona_Step(e, t, dt, 0.5);
	}
	CHECK(Near(e[0], 0.3786115, 1e-5));
	CHECK(Near(e[14], 0.9984471, 1e-5));
	CHECK(Near(e[29], 0.1623558, 1e-5));
	CHECK(Near(e[90], 0.1479197, 1e-5));
}


// ACES() and kc(), template.html:465-470.
static void Test_Colours(void)
{
	CHECK(HoloDome::Aces_Srgb_Hex(0x6EBC90) == 0x8EC7A6u);   // 142,199,166
	CHECK(HoloDome::Aces_Srgb_Hex(0x5CA37A) == 0x70B48Cu);   // 112,180,140
	CHECK(HoloDome::Aces_Srgb_Hex(0x00F5C8) == 0x90E1CFu);   // 144,225,207
	CHECK(HoloDome::Aces_Srgb_Hex(0xF4F6F5) == 0xE0E1E0u);   // 224,225,224
	CHECK(HoloDome::Aces_Srgb(0.28, 0.56, 0.42) == 0xACCCBEu); // 172,204,190
	CHECK(HoloDome::Nod_Derive(0x74BC94) == ((0xBCu << 16) | (48u << 8) | 44u));
	// Decision 26: the orange keeps the green's level as the red, in #FF8A2A's proportions.
	CHECK(HoloDome::Hot_Derive(0x00FF00) == 0xFF8A2Au);
	CHECK(HoloDome::Hot_Derive(0x74BC94) == ((0xBCu << 16) | ((0xBCu * 0x8Au / 0xFFu) << 8) | (0xBCu * 0x2Au / 0xFFu)));
	CHECK(HoloDome::Orange_Derive(0x00E800, HoloDome::LINE_ORANGE) == 0xE8501Eu);
	unsigned const teal_orbits[2] = {HoloDome::Aces_Srgb_Hex(0x6EBC90), HoloDome::Aces_Srgb_Hex(0x5CA37A)};
	CHECK(HoloDome::Globe_Orbit_Rgb(0, false, teal_orbits) == HoloDome::GDI_GLOBE_ORBIT);
	CHECK(HoloDome::Globe_Orbit_Rgb(1, false, teal_orbits) == teal_orbits[1]);
	CHECK(HoloDome::Globe_Orbit_Rgb(0, true, teal_orbits) == HoloDome::Nod_Derive(teal_orbits[0]));
	CHECK(HoloDome::Globe_Orbit_Rgb(1, true, teal_orbits) == HoloDome::Nod_Derive(teal_orbits[1]));
	CHECK(HoloDome::Globe_Plumb_Rgb(false, teal_orbits[0]) == HoloDome::GDI_GLOBE_ORBIT);
	CHECK(HoloDome::Globe_Plumb_Rgb(true, teal_orbits[0]) == HoloDome::Nod_Derive(teal_orbits[0]));
	CHECK(HoloDome::Globe_Bar_Rgb(false, 0x00F5C8) == HoloDome::GDI_GLOBE_BAR);
	CHECK(HoloDome::Globe_Bar_Rgb(true, 0x00F5C8) == 0x00F5C8u);
	CHECK(HoloDome::Globe_Sat_Rgb(false, 0xF4F6F5) == HoloDome::GDI_GLOBE_SAT);
	CHECK(HoloDome::Globe_Sat_Rgb(true, 0xF4F6F5) == 0xF4F6F5u);
	CHECK(HoloDome::Globe_Label_Rgb(false, 0xE8F0F4) == HoloDome::GDI_GLOBE_LABEL);
	CHECK(HoloDome::Globe_Label_Rgb(true, 0xE8F0F4) == 0xE8F0F4u);
}


static void Test_Readouts(void)
{
	CHECK(Near(HoloDome::Hash(0.0), 0.14122648, 1e-6));
	CHECK(Near(HoloDome::Hash(13.0), 0.77337974, 1e-6));
	char line[12];
	HoloDome::Telemetry_Line(0, 0.0, line);
	CHECK(std::strcmp(line, "00\xC2\xB7" "00") == 0);
	HoloDome::Telemetry_Line(1, 0.0, line);
	// 2654435761 = 0x9E3779B1: bits 3 and 7 are 0 and 1, low byte B1.
	CHECK(std::strcmp(line, "01\xC2\xB7" "B1") == 0);
}


static void Test_Lattice(void)
{
	// gemini-exact-css.md section 2 at 1920 x 1080: pitchX = 73.44 / tan 28 = 138.12.
	CHECK(Near(HoloDome::Lattice_Pitch_X(), 138.12055, 1e-3));
	double dx, dy;
	HoloDome::Lattice_Drift(0.0, 0.0, 0.0, 0.0, dx, dy);
	CHECK(Near(dx, 0.0, 1e-12) && Near(dy, 0.0, 1e-12));
	// 2 s: 36 px and 19 px; mouse at the right edge adds 16, at the top takes 10.
	HoloDome::Lattice_Drift(2.0, 1.0, -1.0, 0.0, dx, dy);
	CHECK(Near(dx, 52.0, 1e-9) && Near(dy, 9.0, 1e-9));
	// A negative sum wraps into 0..pitch as ((v % p) + p) % p: Gemini's start yaw -2.10836 rad gives -46.38392.
	HoloDome::Lattice_Drift(0.0, 0.0, 0.0, HoloDome::Gemini_Yaw(30.8), dx, dy);
	CHECK(Near(HoloDome::Gemini_Yaw(30.8), -2.1083577, 1e-6));
	CHECK(Near(dx, 138.12055 - 46.383869, 1e-3));
	// 10 s: 180 px wraps once on pitchX, 95 px once on pitchY.
	HoloDome::Lattice_Drift(10.0, 0.0, 0.0, 0.0, dx, dy);
	CHECK(Near(dx, 180.0 - 138.12055, 1e-3) && Near(dy, 95.0 - 73.44, 1e-9));
}


// A streak lies on a drawn line of its family at every moment (decision 20, "align to the grid"), moves with that
// line inside a run, and starts each run where Gemini's wrapped drift puts it.
static void Test_Streaks(void)
{
	CHECK(Near(HoloDome::Streak_Offset(-1), 734.4, 1e-9) && Near(HoloDome::Streak_Offset(1), 0.0, 1e-12));
	HoloDome::StreakTrackType tracks[HoloDome::LATTICE_STREAKS];
	double last[HoloDome::LATTICE_STREAKS] = {};
	double lastterm[HoloDome::LATTICE_STREAKS] = {};
	long long lastpass[HoloDome::LATTICE_STREAKS] = {};
	for (int step = 0; step < 60 * 120; step++) {
		double const t = 3.0 + step / 60.0;
		// A pointer and a yaw that wander, as the menu's.
		double const mx = std::sin(t * 0.7), my = std::cos(t * 0.4), yaw = -2.1 + 0.3 * std::sin(t * 0.1);
		double sx, sy, dx, dy;
		HoloDome::Lattice_Shift(t, mx, my, yaw, sx, sy);
		HoloDome::Lattice_Drift(t, mx, my, yaw, dx, dy);
		for (int s = 0; s < HoloDome::LATTICE_STREAKS; s++) {
			int const dir = HoloDome::Streak_Dir(s);
			double const y = HoloDome::Streak_Intercept(tracks[s], s, t, sx, sy);
			// On a line: the shader draws family lines at i * pitchY + (dy - dir * dx * tan 28).
			double const k = (y - HoloDome::Streak_Line_Term(dir, dx, dy)) / HoloDome::LATTICE_PITCH_Y;
			CHECK(Near(k, std::round(k), 1e-6));
			double const term = HoloDome::Streak_Line_Term(dir, sx, sy);
			long long const pass = HoloDome::Streak_Pass(s, t);
			if (step > 0 && pass == lastpass[s]) {
				// Inside a run it moves exactly as its line does: no jump at a wrap of the drift.
				CHECK(Near(y - last[s], term - lastterm[s], 1e-6));
			} else {
				// A new run starts where Gemini's own code puts it (idx * pitchY + wrapped term + offset).
				double const gemini = (s * 5.0 - 8.0) * HoloDome::LATTICE_PITCH_Y + HoloDome::Streak_Line_Term(dir, dx, dy) + HoloDome::Streak_Offset(dir);
				CHECK(Near(y, gemini, 1e-6));
			}
			last[s] = y;
			lastterm[s] = term;
			lastpass[s] = pass;
		}
	}
}


static void Test_Pulses(void)
{
	HoloDome::PulseGenType a(1), b(1);
	for (int i = 0; i < 20; i++) {
		HoloDome::PulseType p = a.Spawn(0.0), q = b.Spawn(0.0);
		CHECK(std::memcmp(&p, &q, sizeof(p)) == 0);
		CHECK(p.Life >= 1.6 && p.Life <= 3.6);
		CHECK(std::fabs(p.Speed) >= 220.0 && std::fabs(p.Speed) <= 560.0);
		CHECK(p.Birth >= 0.0 && p.Birth <= 2.5);
		// The pulse runs on one of Gemini's lattice lines: its offset across the family is a whole number of
		// line steps, and its head satisfies y -/+ x tan 28 = i * 146.88 (gemini-exact-css.md section 2).
		double k = p.P / HoloDome::Pulse_Line_Step();
		CHECK(Near(k, std::round(k), 1e-9));
		{
			double hx0, hy0, tx0, ty0, al0;
			HoloDome::Pulse_At(p, p.Birth, hx0, hy0, tx0, ty0, al0);
			double const c = hy0 + (p.V[1] > 0.0 ? -1.0 : 1.0) * hx0 * HoloDome::LATTICE_SLOPE;
			double const i = c / (2.0 * HoloDome::LATTICE_PITCH_Y);
			CHECK(Near(i, std::round(i), 1e-6));
		}
		double hx, hy, tx, ty, al;
		CHECK(HoloDome::Pulse_At(p, p.Birth + p.Life * 0.5, hx, hy, tx, ty, al));
		CHECK(Near(al, 0.5, 1e-9));
		CHECK(Near(std::hypot(hx - tx, hy - ty), p.Length, 1e-6));
		CHECK(!HoloDome::Pulse_At(p, p.Birth + p.Life + 0.01, hx, hy, tx, ty, al));
	}
	HoloDome::PulseGenType c(2);
	CHECK(c.Next() != HoloDome::PulseGenType(1).Next());
}


int main(void)
{
	Test_Layout();
	Test_Orient_Project();
	Test_Round_Trip();
	Test_Pick();
	Test_Beam();
	Test_Corona();
	Test_Colours();
	Test_Readouts();
	Test_Lattice();
	Test_Streaks();
	Test_Pulses();
	if (Failures != 0) {
		std::printf("%d failure(s)\n", Failures);
		return(1);
	}
	std::printf("holodome: all passed\n");
	return(0);
}
