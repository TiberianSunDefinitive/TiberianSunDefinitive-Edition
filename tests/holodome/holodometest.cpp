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

#include "holocolumn.h"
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


// The template's menu pose (template.html:265-271), which the reference numbers below were computed for.
static HoloDome::DomeType Menu_Dome(void)
{
	HoloDome::DomeType d;
	d.CX = 2560.0;
	d.CY = 2.0 * (171.0 + 0.58 * 628.0);
	d.R = 2.0 * (628.0 - 92.0) / 2.24;
	d.Lat = 40.0;
	d.Lon = -98.0;
	HoloDome::Orient(d);
	return(d);
}


// The menu's pose of stage 2 (proposal 3.1, self-test "planet centre 1421.5, 772, R 646"); the tour's of
// template.html:265-271.
static void Test_Layout(void)
{
	HoloDome::LayoutType m = HoloDome::Layout_Menu();
	CHECK(Near(m.CX, 2843.0, 1e-9) && Near(m.CY, 1544.0, 1e-9) && Near(m.R, 1292.0, 1e-9));
	HoloDome::LayoutType s = HoloDome::Layout_Studio();
	CHECK(Near(s.CX, 2940.0, 1e-9) && Near(s.CY, 1194.0, 1e-9) && Near(s.R, 1400.0, 1e-9));
	CHECK(s.Clip.X == 0.0 && s.Clip.Y == 0.0 && s.Clip.W == 3840.0 && s.Clip.H == 2160.0);
	CHECK(s.Hit.X == 1440.0 && s.Hit.Y == 0.0 && s.Hit.W == 2400.0 && s.Hit.H == 2160.0);
	CHECK(!s.Ground);
	// Drawn over the whole screen with no ground box; clicks only right of the menu column (720-1920 CSS).
	CHECK(m.Clip.X == 0.0 && m.Clip.Y == 0.0 && m.Clip.W == 3840.0 && m.Clip.H == 2160.0);
	CHECK(m.Hit.X == 1440.0 && m.Hit.Y == 0.0 && m.Hit.W == 2400.0 && m.Hit.H == 2160.0);
	CHECK(!m.Ground);
	// The limb's top on the logo band's bottom (126 CSS), its left inside the right column (775.5 CSS).
	CHECK(Near(m.CY - m.R, 252.0, 1e-9) && Near(m.CX - m.R, 1551.0, 1e-9) && m.CX - m.R > m.Hit.X);
	HoloDome::LayoutType t1 = HoloDome::Layout_Tour(1.0);
	CHECK(Near(t1.CX, 1638.0, 1e-9) && Near(t1.R, 880.0, 1e-9) && Near(t1.CY, 1244.0, 1e-9));
	CHECK(t1.Clip.Y == 340.0 && t1.Clip.H == 1560.0);
	HoloDome::LayoutType const ops = HoloDome::Layout_Operations(1.0);
	CHECK(Near(ops.CX, 1400.0, 1e-9) && Near(ops.CY, t1.CY, 1e-9) && ops.Clip.Y == 340.0 && ops.Clip.H == 1576.0);
	HoloDome::LayoutType t2 = HoloDome::Layout_Tour(2.4);
	CHECK(Near(t2.R, 2112.0, 1e-9) && Near(t2.CY, 1687.8564, 1e-3));
	CHECK(t1.Ground && t1.Hit.X == t1.Clip.X && t1.Hit.W == t1.Clip.W && t1.Hit.H == t1.Clip.H);
}


// Picking on the menu's planet answers only inside the hit area.
static void Test_Menu_Pick(void)
{
	HoloDome::LayoutType const m = HoloDome::Layout_Menu();
	HoloDome::DomeType d;
	d.CX = m.CX;
	d.CY = m.CY;
	d.R = m.R;
	HoloDome::Orient(d);
	// On the globe's upper half, inside the hit area: no territory here.
	CHECK(HoloDome::Pick(d, m.Hit, m.CX, m.CY - m.R * 0.5, nullptr, 0, 0) == -1);
	// Under the menu column, and below the deck line, nothing is picked.
	CHECK(HoloDome::Pick(d, m.Hit, 1400.0, m.CY - m.R * 0.2, nullptr, 0, 0) == -2);
	CHECK(HoloDome::Pick(d, m.Hit, m.CX, m.CY + m.R * 0.9, nullptr, 0, 0) == -2);
	// The same point outside a narrower hit area is not picked even though the globe is there.
	// The call-out keeps right of its reticle while its box ends by 1840 CSS, else it goes left.
	CHECK(HoloDome::Callout_Side(3096.0, 400.0) == 1.0 && HoloDome::Callout_Side(3097.0, 400.0) == -1.0);
	HoloDome::RectType const narrow = {3000.0, 0.0, 840.0, 2160.0};
	CHECK(HoloDome::Pick(d, narrow, m.CX, m.CY - m.R * 0.5, nullptr, 0, 0) == -2);
}


static bool Same(HoloColumn::RectType const & r, float x0, float y0, float x1, float y1)
{
	// The preview's self-test zones, CSS px at 1920 x 1080, within 1 CSS px.
	return(std::fabs(r.X - 2.0f * x0) <= 2.0f && std::fabs(r.Y - 2.0f * y0) <= 2.0f && std::fabs(r.X + r.W - 2.0f * x1) <= 2.0f
		&& std::fabs(r.Y + r.H - 2.0f * y1) <= 2.0f);
}


// The main page's column, W3N bar and profile stack against the stage 2 preview's zones (round 7: row 01
// 80-640 x 170-226, QUIT 650-706, W3N 720-1840 x 772-828, player bar 1130.5-1840 x 48-104).
static void Test_Column(void)
{
	// Five tall rows, the record group of three, QUIT.
	std::vector<int> const tiers = {1, 1, 1, 1, 1, 2, 2, 2, 3};
	std::vector<HoloColumn::RectType> const rows = HoloColumn::Rows(tiers);
	CHECK(rows.size() == tiers.size());
	CHECK(Same(rows[0], 80.0f, 170.0f, 640.0f, 226.0f));
	CHECK(Same(rows[4], 80.0f, 394.0f, 640.0f, 450.0f));
	CHECK(Same(rows[5], 80.0f, 488.0f, 640.0f, 534.0f));
	CHECK(Same(rows[7], 80.0f, 580.0f, 640.0f, 626.0f));
	CHECK(Same(rows[8], 80.0f, 650.0f, 640.0f, 706.0f));
	// JOIN A FRIEND is one more tall row: everything below moves one row down.
	std::vector<int> const invited = {1, 1, 1, 1, 1, 1, 2, 2, 2, 3};
	CHECK(Same(HoloColumn::Rows(invited).back(), 80.0f, 706.0f, 640.0f, 762.0f));

	CHECK(Same(HoloColumn::News_Rect(), 720.0f, 772.0f, 1840.0f, 828.0f));

	CHECK(Same(HoloColumn::Stack_Rect(), 1130.5f, 48.0f, 1840.0f, 104.0f));
	CHECK(Same(HoloColumn::Stack_Cell(HoloColumn::CELL_PROFILE), 1258.5f, 48.0f, 1452.5f, 104.0f));
	CHECK(Same(HoloColumn::Stack_Cell(HoloColumn::CELL_AFFILIATION), 1452.5f, 48.0f, 1600.0f, 104.0f));
	CHECK(Same(HoloColumn::Stack_Cell(HoloColumn::CELL_RECORD), 1600.0f, 48.0f, 1740.0f, 104.0f));
	CHECK(Same(HoloColumn::Stack_Cell(HoloColumn::CELL_CLOCK), 1740.0f, 48.0f, 1840.0f, 104.0f));
	// The planet runs under the W3N bar: its deck line is the bar's top edge.
	CHECK(Near(HoloDome::Layout_Menu().CY, HoloColumn::News_Rect().Y, 1e-9));
}


// The stage 2 pose (`pose-r3`, map M4): TAU = acos(tan 28) = 57.879 deg, so the deck stands on the lattice.
static void Test_Pose(void)
{
	CHECK(Near(HoloDome::TAU_DEG, 57.8789728, 1e-6));
	CHECK(Near(std::cos(HoloDome::TAU_DEG * HoloDome::DEG), HoloDome::LATTICE_SLOPE, 1e-12));
	CHECK(Near(HoloDome::LATTICE_SLOPE, std::tan(28.0 * HoloDome::DEG), 1e-15));
	HoloDome::DomeType d;
	HoloDome::Orient(d);
	CHECK(Near(d.Apex[0], 0.0, 1e-15) && Near(d.Apex[1], 0.8469268447, 1e-9) && Near(d.Apex[2], HoloDome::LATTICE_SLOPE, 1e-12));
	// The deck's 45-degree lines (world x = +-z on y = 0) run on screen along the lattice's two families,
	// y -/+ x tan 28 = const (Deck_Point, the shader's deckPoint): the deck's grid is the lattice.
	d.CX = 1000.0;
	d.CY = 800.0;
	d.R = 400.0;
	HoloDome::PointType o = HoloDome::Deck_Point(d, 0.0, 0.0, 0.0);
	HoloDome::PointType a = HoloDome::Deck_Point(d, 0.7, 0.0, 0.7);
	HoloDome::PointType b = HoloDome::Deck_Point(d, 0.7, 0.0, -0.7);
	CHECK(Near((a.Y - o.Y) / (a.X - o.X), HoloDome::LATTICE_SLOPE, 1e-12));
	CHECK(Near((b.Y - o.Y) / (b.X - o.X), -HoloDome::LATTICE_SLOPE, 1e-12));
	// A deck circle is an ellipse of minor / major cos TAU = tan 28.
	HoloDome::PointType e = HoloDome::Deck_Point(d, 0.0, 0.0, 1.0), s = HoloDome::Deck_Point(d, 1.0, 0.0, 0.0);
	CHECK(Near(std::fabs(e.Y - o.Y) / std::fabs(s.X - o.X), HoloDome::LATTICE_SLOPE, 1e-12));
}


// orient() and proj(), template.html:272-280, at TAU 57.879 (pose-r3). The dome is placed here rather than
// from Layout_Menu, so the numbers hold whatever the menu's layout.
static void Test_Orient_Project(void)
{
	HoloDome::DomeType d;
	d.CX = 2560.0;
	d.CY = 1070.48;
	d.R = 2.0 * (628.0 - 92.0) / 2.24;
	d.Lat = 40.0;
	d.Lon = -98.0;
	HoloDome::Orient(d);
	double const m[9] = {-0.139173, 0.0, 0.990268, 0.404688, 0.912684, 0.056875, -0.903802, 0.408665, -0.127021};
	for (int i = 0; i < 9; i++) CHECK(Near(d.M[i], m[i], 1e-6));
	HoloDome::PointType p = HoloDome::Project(d, 40.0, -98.0);
	CHECK(Near(p.X, 2560.0, 1e-6) && Near(p.Y, 939.53987, 1e-3) && p.Visible);
	p = HoloDome::Project(d, 51.0, 0.0);
	CHECK(Near(p.X, 2858.24375, 1e-3) && Near(p.Y, 713.90522, 1e-3) && p.Visible);
	p = HoloDome::Project(d, -30.0, 20.0);
	CHECK(Near(p.X, 2925.94206, 1e-3) && Near(p.Y, 1209.35629, 1e-3) && !p.Visible);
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
	std::vector<uint16_t> ids((size_t)w * h, 0);
	// Territory slot 4 covers 30..50 N, 110..90 W; slot 300 covers 50..60 N, 10..20 E.
	for (int y = 120; y < 140; y++) for (int x = 70; x < 90; x++) ids[(size_t)y * w + x] = 5;
	for (int y = 140; y < 150; y++) for (int x = 190; x < 200; x++) ids[(size_t)y * w + x] = 301;
	HoloDome::PointType p = HoloDome::Project(d, 40.0, -98.0);
	CHECK(HoloDome::Pick(d, clip, p.X, p.Y, ids.data(), w, h) == 4);
	p = HoloDome::Project(d, 55.0, 15.0);
	CHECK(HoloDome::Pick(d, clip, p.X, p.Y, ids.data(), w, h) == 300);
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
	// Decision 26: the orange keeps the green's level as the red, in #FFB238's proportions.
	CHECK(HoloDome::Hot_Derive(0x00FF00) == 0xFFB238u);
	CHECK(HoloDome::Hot_Derive(0x74BC94) == ((0xBCu << 16) | ((0xBCu * 0xB2u / 0xFFu) << 8) | (0xBCu * 0x38u / 0xFFu)));
	CHECK(HoloDome::Orange_Derive(0x00E800, HoloDome::LINE_ORANGE) == 0xE8501Eu);
	unsigned const teal_orbits[2] = {HoloDome::Aces_Srgb_Hex(0x6EBC90), HoloDome::Aces_Srgb_Hex(0x5CA37A)};
	CHECK(HoloDome::Globe_Orbit_Rgb(0, false, teal_orbits) == HoloDome::GDI_GLOBE_ORBIT);
	CHECK(HoloDome::Globe_Orbit_Rgb(1, false, teal_orbits) == teal_orbits[1]);
	CHECK(HoloDome::Globe_Orbit_Rgb(0, true, teal_orbits) == HoloDome::Nod_Derive(teal_orbits[0]));
	CHECK(HoloDome::Globe_Orbit_Rgb(1, true, teal_orbits) == HoloDome::Nod_Derive(teal_orbits[1]));
	CHECK(HoloDome::Globe_Plumb_Rgb(false, teal_orbits[0]) == HoloDome::GDI_GLOBE_ORBIT);
	CHECK(HoloDome::Globe_Plumb_Rgb(true, teal_orbits[0]) == HoloDome::Nod_Derive(teal_orbits[0]));
	CHECK(HoloDome::Globe_Bar_Rgb(false, 0x00F5C8) == HoloDome::GDI_GLOBE_BAR);
	CHECK(HoloDome::Globe_Bar_Rgb(true, 0x00F5C8) == HoloDome::Hot_Derive(0x00F5C8u));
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
	Test_Menu_Pick();
	Test_Column();
	Test_Pose();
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
