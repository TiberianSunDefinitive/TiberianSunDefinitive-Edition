/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The HUD wheels' pure logic (radialmenu.h), the taunt table's entry parser (tauntline.h), the icon table (hudicon.h)
// and the quick replies' rules (quickreply.h).

#include "hudicon.h"
#include "quickreply.h"
#include "radialmenu.h"
#include "tauntline.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace RadialMenu;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b, float eps = 0.01f)
{
	return(std::fabs(a - b) <= eps);
}

// A point at distance d and angle deg from (cx, cy).
static void At(WheelGeomType const & w, float d, float deg, float & x, float & y)
{
	Point_At(w.CX, w.CY, d, deg, x, y);
}

// The arch as hud.cpp opens it on a bar whose top edge is at y 2064 of a 2160-line screen, times the scale; one chip.
static WheelGeomType Arch(float scale, int inner, int wedges)
{
	WheelGeomType w{};
	w.Layout = Arch_Layout(scale);
	Arch_Centre(w.Layout, 0.0f, 2064.0f * scale, w.CX, w.CY);
	w.Wedges = wedges;
	w.Arch = true;
	w.Inner = inner;
	w.Origin = BoxType{w.CX - 380.0f * scale, w.CY + 12.0f * scale, 72.0f * scale, 72.0f * scale};
	w.Chips[0] = BoxType{w.CX - 196.0f * scale, w.CY - 84.0f * scale, 392.0f * scale, 68.0f * scale};
	w.ChipCount = 1;
	return(w);
}

static WheelGeomType Beacon_Wheel(float scale)
{
	WheelGeomType w{};
	w.CX = 800.0f;
	w.CY = 500.0f;
	w.Layout = Beacon_Layout(scale);
	w.Wedges = 10;
	return(w);
}

static TargetType Hit_At(WheelGeomType const & w, float d, float deg, bool hold, bool flick)
{
	float x, y;
	At(w, d, deg, x, y);
	return(Hit(w, x, y, hold, flick));
}

static bool Is_Wedge(TargetType t, int wedge)
{
	return(t.Kind == TARGET_WEDGE && t.Wedge == wedge);
}


static void Test_Geometry(void)
{
	Check(Near(Angle_Of(0.0f, -1.0f), 0.0f), "Angle_Of: up is 0");
	Check(Near(Angle_Of(1.0f, 0.0f), 90.0f), "Angle_Of: right is 90");
	Check(Near(Angle_Of(0.0f, 1.0f), 180.0f), "Angle_Of: down is 180");
	Check(Near(Angle_Of(-1.0f, 0.0f), 270.0f), "Angle_Of: left is 270");
	float const just_left = Angle_Of(-std::sin(0.001f * PI_F / 180.0f), -std::cos(0.001f * PI_F / 180.0f));
	Check(just_left > 359.99f && just_left < 360.0f, "Angle_Of: a hair left of up wraps to 359.99x");
	float x, y;
	Point_At(10.0f, 10.0f, 5.0f, 90.0f, x, y);
	Check(Near(x, 15.0f) && Near(y, 10.0f), "Point_At: 90 degrees is to the right");

	// Ten wedges, wedge 0 centred on the top: it spans 342 to 18, a border belongs to the wedge clockwise of it.
	Check(Wedge_At(0.0f, 10) == 0, "ring n10: 0 is wedge 0");
	Check(Wedge_At(342.0f, 10) == 0, "ring n10: border 342 is wedge 0");
	Check(Wedge_At(341.99f, 10) == 9, "ring n10: 341.99 is wedge 9");
	Check(Wedge_At(17.99f, 10) == 0, "ring n10: 17.99 is wedge 0");
	Check(Wedge_At(18.0f, 10) == 1, "ring n10: border 18 is wedge 1");
	Check(Wedge_At(359.99f, 10) == 0, "ring n10: 359.99 is wedge 0");
	Check(Near(Wedge_Mid(0, 10), 0.0f) && Near(Wedge_Mid(1, 10), 36.0f), "ring n10: Wedge_Mid");

	float pts[64];
	int const n = Sector_Points(0.0f, 0.0f, 10.0f, 20.0f, 0.0f, 36.0f, 4.0f, pts, 32);
	Check(n == 20, "Sector_Points: 36 degrees at 4 degree steps is 2 x 10 points");
	Check(Near(pts[0], 0.0f) && Near(pts[1], -20.0f), "Sector_Points: first point on the outer radius at a0");
	Check(Sector_Points(0.0f, 0.0f, 10.0f, 20.0f, 0.0f, 36.0f, 4.0f, pts, 19) == 0, "Sector_Points: too little room gives 0");
}


static void Test_Arch(void)
{
	float const scales[2] = {0.5f, 1.0f};
	for (float scale : scales) {
		WheelGeomType const w = Arch(scale, 5, 10);
		LayoutType const & l = w.Layout;
		float const e = 0.1f;

		// The middle of every slot is that slot, and the slots cover the half ring from end to end without a gap.
		bool mids = true;
		for (int wedge = 0; wedge < w.Wedges; wedge++) {
			SectorType const s = Wedge_Sector(w, wedge);
			mids = mids && Is_Wedge(Hit_At(w, (s.R1 + s.R2) / 2.0f, (s.A0 + s.A1) / 2.0f, false, false), wedge);
			mids = mids && (wedge == 0 || wedge == 5 ? Near(s.A0, -90.0f) : Near(s.A0, Wedge_Sector(w, wedge - 1).A1));
		}
		Check(mids && Near(Wedge_Sector(w, 4).A1, 90.0f) && Near(Wedge_Sector(w, 9).A1, 90.0f), "arch: each slot's middle picks it, left to right, inner row first");
		Check(Is_Wedge(Hit_At(w, l.BandR - e, 0.0f, false, false), 2) && Is_Wedge(Hit_At(w, l.BandR + e, 0.0f, false, false), 7), "arch: the rows part at BandR");
		Check(Hit_At(w, l.CentreR - e, 0.0f, false, false).Kind == TARGET_CENTRE, "arch: inside the rows is the centre");
		Check(Is_Wedge(Hit_At(w, l.OuterR + l.EdgeSlack - e, 0.0f, true, false), 7) && Hit_At(w, l.OuterR + e, 0.0f, false, false).Kind == TARGET_OUTSIDE, "arch: a hold just past the edge still picks, a click there is outside");
		Check(Hit_At(w, l.OuterR + l.EdgeSlack + e, 0.0f, false, false).Kind == TARGET_OUTSIDE, "arch: a click further out is outside");
		Check(Hit_At(w, l.OuterR * 1.5f, 30.0f, true, false).Kind == TARGET_OUTSIDE, "arch: held by a key, past the edge is outside");
		Check(Is_Wedge(Hit_At(w, l.OuterR * 1.5f, 30.0f, true, true), 8), "arch: dragged from its button, the direction picks past the edge");

		// The bar cancels; only the button the arch belongs to is the origin.
		Check(Hit(w, w.Origin.X + 10.0f * scale, w.Origin.Y + 10.0f * scale, true, true).Kind == TARGET_ORIGIN, "arch: its button is the origin");
		Check(Hit(w, w.CX + 400.0f * scale, w.CY + 20.0f * scale, true, true).Kind == TARGET_OUTSIDE, "arch: elsewhere on the bar is outside, also in a drag");
		Check(Hit(w, w.CX + 400.0f * scale, w.CY - 1.0f, true, true).Kind == TARGET_WEDGE, "arch: just above the bar is a slot");

		TargetType const chip = Hit(w, w.CX, w.CY - 50.0f * scale, false, false);
		Check(chip.Kind == TARGET_CHIP && chip.Wedge == 0 && Hit(w, w.CX, w.CY - 50.0f * scale, true, true) == chip, "arch: the chip in the centre, clicked or let go on");

		// It stands whole on the view, clear of the power cards' column (x 16 to 144, eight cards from y 568).
		Check(w.CX - Plate_Radius(l) > 0.0f, "arch: its left end is on the view");
		float const corner_x = w.CX - 144.0f * scale;
		float const corner_y = w.CY - (568.0f + 8 * 132.0f - 8.0f) * scale;
		Check(std::sqrt(corner_x * corner_x + corner_y * corner_y) > l.OuterR + l.EdgeSlack, "arch: no power card lies under it");
	}

	WheelGeomType const one = Arch(1.0f, 0, 3);
	Check(Is_Wedge(Hit_At(one, one.Layout.CentreR + 10.0f, 0.0f, false, false), 1) && Near(Wedge_Sector(one, 1).R1, one.Layout.CentreR), "arch: with no inner row the outer one takes its place");
}


static void Test_Ring(void)
{
	WheelGeomType const b = Beacon_Wheel(0.5f);
	float const e = 0.05f;
	Check(Is_Wedge(Hit_At(b, 100.0f, 0.0f, false, false), 0), "ring: top is wedge 0");
	Check(Is_Wedge(Hit_At(b, 100.0f, 340.0f, false, false), 9), "ring: 340 is wedge 9");
	Check(Is_Wedge(Hit_At(b, 100.0f, 17.5f, false, false), 0), "ring: 17.5 is wedge 0");
	Check(Is_Wedge(Hit_At(b, 100.0f, 18.5f, false, false), 1), "ring: 18.5 is wedge 1");
	Check(Hit_At(b, b.Layout.CentreR - e, 90.0f, false, false).Kind == TARGET_CENTRE, "ring: the open middle is the centre");
	Check(Hit_At(b, b.Layout.OuterR + e, 36.0f, false, false).Kind == TARGET_OUTSIDE, "ring: a click past the edge is outside");
	Check(Is_Wedge(Hit_At(b, b.Layout.OuterR + b.Layout.EdgeSlack - e, 36.0f, true, false), 1), "ring: a hold without flick keeps the edge slack");
	Check(Hit_At(b, b.Layout.OuterR + b.Layout.EdgeSlack + e, 36.0f, true, false).Kind == TARGET_OUTSIDE, "ring: a hold without flick past the slack is outside");
	Check(Is_Wedge(Hit_At(b, b.Layout.OuterR * 10.0f, 36.0f, true, true), 1), "ring: a flick far past the edge picks by angle");
	Check(Is_Flick(500.0f, 400.0f, 500.0f, 400.0f) && !Is_Flick(520.0f, 400.0f, 500.0f, 400.0f), "ring: a flick only where the clamp did not move it");
}


static void Test_Gesture(void)
{
	WheelGeomType const w = Beacon_Wheel(1.0f);
	float const s = 1.0f;
	float const move = HOLD_MOVE_UNITS * s;

	// A press held for any time without moving is a tap.
	GestureType g;
	g.Open(CONTROL_LEFT, 0, 100.0f, 100.0f, 0, false);
	for (unsigned t = 0; t < 10000; t += 100) {
		g.Tick(t, true, true, true);
	}
	GestureEventType ev = g.Release(w, 103.0f, 104.0f, s);
	Check(ev.Kind == EV_TAP && g.Phase == PHASE_OPEN, "gesture: a long press without moving is a tap");

	// Exactly the hold distance stays pressed; a hair more is a hold; from the centre, a wedge and outside.
	float const starts[3][2] = {{w.CX, w.CY}, {w.CX + 300.0f, w.CY}, {w.CX + 900.0f, w.CY}};
	for (int i = 0; i < 3; i++) {
		GestureType h;
		h.Open(CONTROL_LEFT, 0, starts[i][0], starts[i][1], 0, false);
		h.Move(starts[i][0] + move / 2.0f, starts[i][1] + move / 2.0f, s);
		Check(h.Phase == PHASE_PRESSED, "gesture: |dx|+|dy| equal to the hold distance stays pressed");
		Check(h.Pointed(w, starts[i][0] + 300.0f, starts[i][1]).Kind == TARGET_NONE, "gesture: nothing is pointed while pressed");
		h.Move(starts[i][0] + move / 2.0f + 0.1f, starts[i][1] + move / 2.0f, s);
		Check(h.Phase == PHASE_HOLDING, "gesture: past the hold distance is a hold");
	}

	// The movement fell between two polls: a release in PRESSED past the hold distance is a hold release there.
	GestureType f;
	f.Open(CONTROL_LEFT, 0, w.CX, w.CY, 0, true);
	float x, y;
	At(w, w.Layout.OuterR * 2.0f, 36.0f, x, y);
	ev = f.Release(w, x, y, s);
	Check(ev.Kind == EV_HOLD_RELEASE && Is_Wedge(ev.Target, 1), "gesture: a fast flick between polls picks by angle");

	// A hold release on a line.
	GestureType h;
	h.Open(CONTROL_LEFT, 0, w.CX, w.CY, 0, false);
	At(w, 300.0f, 36.0f, x, y);
	h.Move(x, y, s);
	Check(Is_Wedge(h.Pointed(w, x, y), 1), "gesture: a hold points at the wedge under it");
	ev = h.Release(w, x, y, s);
	Check(ev.Kind == EV_HOLD_RELEASE && Is_Wedge(ev.Target, 1) && h.Phase == PHASE_OPEN, "gesture: hold release on a line");

	// Click mode: a left press is a click.
	ev = h.Left_Press(w, x, y, s);
	Check(ev.Kind == EV_CLICK && Is_Wedge(ev.Target, 1), "gesture: in click mode a press clicks");

	// Key control: a left press stands for the key's release.
	GestureType k;
	k.Open(CONTROL_KEY, 'T', w.CX, w.CY, 0, true);
	ev = k.Left_Press(w, w.CX + 2.0f, w.CY, s);
	Check(ev.Kind == EV_TAP && k.Phase == PHASE_OPEN, "gesture: key wheel, left press without moving is the tap");
	k.Open(CONTROL_KEY, 'T', w.CX, w.CY, 0, true);
	ev = k.Left_Press(w, x, y, s);
	Check(ev.Kind == EV_HOLD_RELEASE && Is_Wedge(ev.Target, 1), "gesture: key wheel, left press after moving picks");

	// An arch opens on the bar wherever the pointer is: its key let go before the pointer reached it leaves it open,
	// a left press out there backs out, and on a slot either picks.
	WheelGeomType const a = Arch(1.0f, 5, 10);
	k.Open(CONTROL_KEY, 'T', 3000.0f, 500.0f, 0, false);
	k.Move(2500.0f, 900.0f, s);
	ev = k.Release(a, 2500.0f, 900.0f, s);
	Check(ev.Kind == EV_TAP && k.Phase == PHASE_OPEN, "gesture: key arch, the key up on the way is a tap");
	k.Open(CONTROL_KEY, 'T', 3000.0f, 500.0f, 0, false);
	ev = k.Left_Press(a, 2500.0f, 900.0f, s);
	Check(ev.Kind == EV_HOLD_RELEASE && ev.Target.Kind == TARGET_OUTSIDE, "gesture: key arch, a left press outside is outside");
	At(a, 400.0f, 0.0f, x, y);
	k.Open(CONTROL_KEY, 'T', 3000.0f, 500.0f, 0, false);
	ev = k.Release(a, x, y, s);
	Check(ev.Kind == EV_HOLD_RELEASE && Is_Wedge(ev.Target, 2), "gesture: key arch, the key up on a slot picks");

	// Backing out from every phase.
	PhaseType const phases[3] = {PHASE_PRESSED, PHASE_HOLDING, PHASE_OPEN};
	for (PhaseType p : phases) {
		GestureType b;
		b.Open(CONTROL_LEFT, 0, 0.0f, 0.0f, 0, false);
		b.Phase = p;
		Check(b.Right_Press().Kind == EV_BACK_RIGHT && b.Escape().Kind == EV_BACK_ESC, "gesture: right press and Escape back out");
	}
	GestureType c;
	Check(c.Right_Press().Kind == EV_NONE && c.Escape().Kind == EV_NONE, "gesture: a closed wheel ignores them");

	// The release grace: control up with the queue empty.
	GestureType l;
	l.Open(CONTROL_LEFT, 0, 0.0f, 0.0f, 1000, false);
	Check(l.Tick(1010, false, true, true).Kind == EV_NONE, "grace: first sight of the control up starts the wait");
	Check(l.Tick(1010 + RELEASE_GRACE_MS - 1, false, true, true).Kind == EV_NONE, "grace: one ms short is nothing");
	Check(l.Tick(1010 + RELEASE_GRACE_MS, false, true, true).Kind == EV_LOST, "grace: the full wait is lost, never a pick");
	l.Open(CONTROL_LEFT, 0, 0.0f, 0.0f, 1000, false);
	l.Tick(1010, false, false, true);
	Check(l.Tick(1010 + RELEASE_GRACE_MS * 4, false, false, true).Kind == EV_NONE, "grace: an event waiting in the queue holds it");
	l.Open(CONTROL_LEFT, 0, 0.0f, 0.0f, 1000, false);
	l.Tick(1010, false, true, false);
	Check(l.Tick(1010 + RELEASE_GRACE_MS * 4, false, true, false).Kind == EV_NONE, "grace: not polled in demo runs");
	l.Open(CONTROL_LEFT, 0, 0.0f, 0.0f, 1000, false);
	l.Tick(1010, false, true, true);
	l.Tick(1100, true, true, true);
	Check(l.Tick(1010 + RELEASE_GRACE_MS, false, true, true).Kind == EV_NONE, "grace: seen down again restarts the wait");

	// Stale: no tick for STALE_MS.
	GestureType st;
	st.Open(CONTROL_NONE, 0, 0.0f, 0.0f, 5000, false);
	Check(st.Tick(5000 + STALE_MS - 1, true, true, true).Kind == EV_NONE, "stale: a tick in time is nothing");
	Check(st.Tick(5000 + STALE_MS - 1 + STALE_MS, true, true, true).Kind == EV_LOST, "stale: a gap of STALE_MS is lost");
	Check(st.Is_Stale(5000 + 10 * STALE_MS), "stale: Is_Stale after the gap");
}


static void Test_Swallow(void)
{
	SwallowType s;
	s.Taken(true);
	Check(s.Release(true) && !s.Release(true), "swallow: a taken press swallows its release once");
	GestureType g;
	g.Open(CONTROL_LEFT, 0, 0.0f, 0.0f, 0, false);
	s.Taken(true);			// The wheel closes with the button down.
	g.Close();
	Check(s.Release(true), "swallow: the flag survives the gesture's close");
	s.Taken(false);
	s.Press(false);
	Check(!s.Release(false), "swallow: a new press clears a stale flag");
	s.Taken(false);			// A right back-out during a left hold.
	s.Taken(true);
	Check(s.Release(false) && s.Release(true), "swallow: a right back-out during a hold swallows both releases");
}


static void Test_Layout(void)
{
	LayoutType const half = Arch_Layout(0.5f);
	LayoutType const full = Arch_Layout(1.0f);
	Check(Near(half.OuterR * 2.0f, full.OuterR) && Near(half.CentreR * 2.0f, full.CentreR) && Near(half.BandR * 2.0f, full.BandR),
		"layout: radii scale with the HUD");
	Check(Near(Beacon_Layout(0.5f).OuterR * 2.0f, Beacon_Layout(1.0f).OuterR), "layout: the ring's radii scale too");

	struct AreaCase { float Scale; BoxType Area; };
	// Tactical views of 1920x1080 and 3840x2160 under a command bar.
	AreaCase const cases[2] = {{0.5f, BoxType{0.0f, 0.0f, 1920.0f, 1010.0f}}, {1.0f, BoxType{0.0f, 0.0f, 3840.0f, 2020.0f}}};
	for (AreaCase const & a : cases) {
		LayoutType const l = Beacon_Layout(a.Scale);
		float const xs[3] = {a.Area.X, a.Area.X + a.Area.W / 2.0f, a.Area.X + a.Area.W - 1.0f};
		float const ys[3] = {a.Area.Y, a.Area.Y + a.Area.H / 2.0f, a.Area.Y + a.Area.H - 1.0f};
		bool inside = true;
		bool middle_kept = true;
		for (float px : xs) {
			for (float py : ys) {
				float cx = px;
				float cy = py;
				Clamp_Centre(l, a.Area, cx, cy);
				BoxType const box = Plate_Box(l, cx, cy, false);
				inside = inside && box.X >= a.Area.X + l.Margin - 0.01f && box.X + box.W <= a.Area.X + a.Area.W - l.Margin + 0.01f
					&& box.Y >= a.Area.Y + l.Margin - 0.01f && box.Y + box.H <= a.Area.Y + a.Area.H - l.Margin + 0.01f;
				if (px == xs[1] && py == ys[1]) {
					middle_kept = Near(cx, px) && Near(cy, py);
				}
			}
		}
		Check(inside, "clamp: every edge and corner keeps the whole ring on the area");
		Check(middle_kept, "clamp: a ring in the middle is not moved");
	}
	float cx = 0.0f;
	float cy = 0.0f;
	Clamp_Centre(Beacon_Layout(1.0f), BoxType{100.0f, 50.0f, 300.0f, 200.0f}, cx, cy);
	Check(Near(cx, 250.0f) && Near(cy, 150.0f), "clamp: an area smaller than the ring centres it");
}


static int Inner_Of(std::vector<int> const & table)
{
	std::vector<int> cats;
	for (int line : Display_Order(table)) {
		cats.push_back(table[(size_t)line]);
	}
	return(Inner_Count(cats));
}


static void Test_Content(void)
{
	PageType p = Page_Of(13, 0);
	Check(Page_Count(13) == 1 && p.Count == 13 && !p.More && p.Wedges == 13, "pages: 13 lines are one page without More");
	Check(Page_Count(14) == 2, "pages: 14 lines are two pages");
	p = Page_Of(14, 0);
	Check(p.First == 0 && p.Count == 12 && p.More && p.Wedges == 13, "pages: page 1 of 14 is 12 lines and More");
	p = Page_Of(14, 1);
	Check(p.First == 12 && p.Count == 2 && p.More && p.Wedges == 3, "pages: page 2 of 14 is 2 lines and More");
	p = Page_Of(14, 2);
	Check(p.First == 0, "pages: More on the last page wraps to the first");
	Check(Page_Of(0, 0).Wedges == 0, "pages: no lines, no wedges");

	// The shipped tables; categories 0 mock, 1 demand, 2 threat, 3 gloat.
	std::vector<int> const gdi = {0, 1, 1, 2, 2, 2, 0, 1, 2, 2};
	std::vector<int> const expect = {0, 6, 1, 2, 7, 3, 4, 5, 8, 9};
	Check(Display_Order(gdi) == expect, "order: GDI mock 1 7, demand 2 3 8, threat 4 5 6 9 10");
	Check(Inner_Of(gdi) == 5, "rows: GDI mock and demand inside, threat outside");

	std::vector<int> const nod = {0, 3, 2, 2, 2, 2, 0, 0, 3, 2, 0, 2};
	std::vector<int> const nexpect = {0, 6, 7, 10, 1, 8, 2, 3, 4, 5, 9, 11};
	Check(Display_Order(nod) == nexpect, "order: Nod mock 1 7 8 11, gloat 2 9, threat 3 4 5 6 10 12");
	Check(Inner_Of(nod) == 6, "rows: Nod mock and gloat inside, threat outside");

	Check(Inner_Count(std::vector<int>(QUICK_REPLY_COUNT, 0)) == 5, "rows: eleven replies are five inside, six outside");
	bool fits = true;
	for (int total = 0; total <= ARCH_MAX; total++) {
		int const inner = Inner_Count(std::vector<int>((size_t)total, 0));
		fits = fits && inner >= 0 && inner <= INNER_MAX && total - inner <= OUTER_MAX && inner <= total - inner;
	}
	Check(fits, "rows: any page fits its rows, the inner one never the longer");

	std::string first, second;
	Check(Split_Label("On my way", first, second) == 1 && first == "On my way" && second.empty(), "label: a short one stays on one row");
	Check(Split_Label("Meet me at the bridge", first, second) == 2 && first == "Meet me at" && second == "the bridge", "label: a long one parts at the middle space");
	Check(Split_Label("Aaaaaaaaaaaaaaaaaaaaaa", first, second) == 1 && first.size() == 22, "label: without a space it stays whole");
}


static void Test_Icons(void)
{
	bool sound = true;
	for (HudIcon::IconType const & icon : HudIcon::Table) {
		sound = sound && HudIcon::Find(icon.Name) == (int)(&icon - HudIcon::Table) && icon.Parts[0].Path != nullptr && icon.Parts[HudIcon::MAX_PARTS].Path == nullptr;
		for (HudIcon::PartType const & part : icon.Parts) {
			if (part.Path == nullptr) {
				break;
			}
			std::vector<HudIcon::RunType> const runs = HudIcon::Flatten(part.Path);
			sound = sound && !runs.empty();
			for (HudIcon::RunType const & run : runs) {
				sound = sound && run.XY.size() >= 4 && run.XY.size() % 2 == 0;
				for (float value : run.XY) {
					sound = sound && std::fabs(value) <= 13.0f;
				}
			}
		}
	}
	Check(sound, "icons: every icon is found by its name and its paths stay in the box");
	Check(HudIcon::Find("none") < 0 && HudIcon::Find(nullptr) < 0, "icons: an unknown name is none");
	std::vector<HudIcon::RunType> const runs = HudIcon::Flatten("M0 0C0 4 8 4 8 0ZM-1 -2L3 4");
	Check(runs.size() == 2 && runs[0].Closed && runs[0].XY.size() == 18 && Near(runs[0].XY[8], 4.0f) && Near(runs[0].XY[9], 3.0f)
		&& !runs[1].Closed && runs[1].XY.size() == 4, "icons: the path reader cuts a curve into eight lines and keeps the runs apart");
}


static void Test_Replies(void)
{
	QuickRepliesType r;
	r.Reset();
	bool icons = true;
	for (QuickReplyType const & reply : r.Reply) {
		icons = icons && HudIcon::Find(reply.Icon) >= 0 && Quick_Reply_Clean(reply.Words) == reply.Words;
	}
	Check(icons && r.Is_Default(), "replies: every default has its icon and words that keep");

	r.Set_Words(0, "  Roger;  that, over  ");
	Check(std::string(r.Reply[0].Words) == "Roger  that, over" && !r.Is_Default(), "replies: typed words lose the ends and the semicolon");
	std::string const entry = r.Entry(0);
	QuickRepliesType back;
	back.Reset();
	back.Set_Entry(0, entry);
	Check(std::string(back.Reply[0].Words) == r.Reply[0].Words && std::string(back.Reply[0].Icon) == "check", "replies: an entry reads back as it was written, commas included");
	r.Set_Words(0, "   ");
	Check(std::string(r.Reply[0].Words) == "Yes", "replies: emptied words give the default back");
	r.Set_Words(1, std::string(40, 'x'));
	Check((int)std::string(r.Reply[1].Words).size() == QUICK_REPLY_WORDS, "replies: words are cut to length");
	r.Set_Entry(2, "");
	Check(std::string(r.Reply[2].Words) == "Thanks" && std::string(r.Reply[2].Icon) == "heart", "replies: a missing entry is the default");
	r.Set_Entry(2, "nosuch,Cheers");
	Check(std::string(r.Reply[2].Words) == "Cheers" && std::string(r.Reply[2].Icon) == "heart", "replies: an unknown icon is the default one");
	std::string const start = r.Reply[3].Icon;
	r.Next_Icon(3, 1);
	bool const moved = start != r.Reply[3].Icon;
	r.Next_Icon(3, -1);
	for (int turn = 0; turn < HudIcon::COUNT; turn++) {
		r.Next_Icon(3, 1);
	}
	Check(moved && start == r.Reply[3].Icon, "replies: the icons step both ways and come round");
	r.Reset();
	Check(r.Is_Default(), "replies: Reset gives the defaults");
}


static void Test_Decide(void)
{
	TargetType const none{TARGET_NONE, -1};
	auto ev = [](GestureEventKind kind, TargetType target) {return(GestureEventType{kind, target});};
	TargetType const line{TARGET_WEDGE, 0};
	TargetType const more{TARGET_WEDGE, 1};
	ChoiceType const taunt[2] = {{CHOICE_LINE, true}, {CHOICE_MORE, true}};

	Check(Decide(KIND_TAUNT, ev(EV_TAP, none), taunt, 2, false) == OUT_TO_OPEN, "taunt: tap opens click mode");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, line), taunt, 2, false) == OUT_SEND, "taunt: hold release on a line sends");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, line), taunt, 2, true) == OUT_SCOLD_CLOSE, "taunt: hold release while cooling scolds and closes");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, more), taunt, 2, false) == OUT_PAGE, "taunt: hold release on More pages");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, TargetType{TARGET_ORIGIN, -1}), taunt, 2, false) == OUT_TO_OPEN, "taunt: hold release on the button opens click mode");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, TargetType{TARGET_CENTRE, -1}), taunt, 2, false) == OUT_CLOSE, "taunt: hold release on the centre closes");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, TargetType{TARGET_OUTSIDE, -1}), taunt, 2, false) == OUT_CLOSE, "taunt: hold release outside closes");
	Check(Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, none), taunt, 2, false) == OUT_CLOSE, "taunt: hold release on nothing closes");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, line), taunt, 2, false) == OUT_SEND, "taunt: click on a line sends");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, line), taunt, 2, true) == OUT_SCOLD, "taunt: click while cooling scolds and stays");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, more), taunt, 2, false) == OUT_PAGE, "taunt: click on More pages");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, TargetType{TARGET_CHIP, 0}), taunt, 2, true) == OUT_CHIP
		&& Decide(KIND_TAUNT, ev(EV_HOLD_RELEASE, TargetType{TARGET_CHIP, 0}), taunt, 2, false) == OUT_CHIP, "taunt: a click or a release on the chip presses it, also while cooling");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, TargetType{TARGET_CENTRE, -1}), taunt, 2, false) == OUT_CLOSE, "taunt: click on the centre closes");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, TargetType{TARGET_OUTSIDE, -1}), taunt, 2, false) == OUT_CLOSE, "taunt: click outside closes");
	Check(Decide(KIND_TAUNT, ev(EV_CLICK, TargetType{TARGET_ORIGIN, -1}), taunt, 2, false) == OUT_CLOSE, "taunt: click on the button closes");
	Check(Decide(KIND_TAUNT, ev(EV_BACK_RIGHT, none), taunt, 2, false) == OUT_CLOSE
		&& Decide(KIND_TAUNT, ev(EV_BACK_ESC, none), taunt, 2, false) == OUT_CLOSE
		&& Decide(KIND_TAUNT, ev(EV_LOST, none), taunt, 2, false) == OUT_CLOSE, "taunt: right click, Escape and lost close");

	ChoiceType const gifts[2] = {{CHOICE_LINE, true}, {CHOICE_LINE, false}};
	TargetType const dear{TARGET_WEDGE, 1};
	Check(Decide(KIND_GIVE, ev(EV_TAP, none), gifts, 2, false) == OUT_TO_OPEN && Decide(KIND_GIVE, ev(EV_CLICK, TargetType{TARGET_WEDGE, 0}), gifts, 2, false) == OUT_SEND
		&& Decide(KIND_GIVE, ev(EV_CLICK, dear), gifts, 2, false) == OUT_SCOLD && Decide(KIND_GIVE, ev(EV_HOLD_RELEASE, dear), gifts, 2, false) == OUT_SCOLD_CLOSE
		&& Decide(KIND_GIVE, ev(EV_BACK_ESC, none), gifts, 2, false) == OUT_CLOSE, "give: a sum the player holds is sent, one that is too dear only scolds");
	Check(Decide(KIND_CHAT, ev(EV_TAP, none), taunt, 2, false) == OUT_TO_OPEN && Decide(KIND_CHAT, ev(EV_CLICK, line), taunt, 2, false) == OUT_SEND
		&& Decide(KIND_CHAT, ev(EV_HOLD_RELEASE, line), taunt, 2, false) == OUT_SEND, "chat: a tap opens, a click or a hold release on a reply sends");
	Check(Decide(KIND_CHAT, ev(EV_CLICK, TargetType{TARGET_CHIP, 2}), taunt, 2, false) == OUT_CHIP && Decide(KIND_CHAT, ev(EV_CLICK, TargetType{TARGET_OUTSIDE, -1}), taunt, 2, false) == OUT_CLOSE
		&& Decide(KIND_CHAT, ev(EV_BACK_ESC, none), taunt, 2, false) == OUT_CLOSE, "chat: the chips, outside and Escape");

	ChoiceType beacon[10];
	for (int i = 0; i < 8; i++) {
		beacon[i] = ChoiceType{CHOICE_MESSAGE, true};
	}
	beacon[8] = ChoiceType{CHOICE_TYPE, true};
	beacon[9] = ChoiceType{CHOICE_REMOVE, true};
	TargetType const msg{TARGET_WEDGE, 1};
	TargetType const type{TARGET_WEDGE, 8};
	TargetType const remove{TARGET_WEDGE, 9};
	Check(Decide(KIND_BEACON_PLACE, ev(EV_TAP, none), beacon, 10, false) == OUT_PLACE_PLAIN_TO_LABEL, "place: tap places plain, label wheel");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_HOLD_RELEASE, msg), beacon, 10, false) == OUT_PLACE_MESSAGE, "place: hold release on a message");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_HOLD_RELEASE, type), beacon, 10, false) == OUT_PLACE_TYPE, "place: hold release on Type...");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_HOLD_RELEASE, remove), beacon, 10, false) == OUT_CLOSE_END_PLACEMENT, "place: hold release on Cancel");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_HOLD_RELEASE, TargetType{TARGET_CENTRE, -1}), beacon, 10, false) == OUT_PLACE_PLAIN, "place: hold release on the centre places plain");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_HOLD_RELEASE, TargetType{TARGET_OUTSIDE, -1}), beacon, 10, false) == OUT_CLOSE, "place: hold release outside places nothing");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_BACK_RIGHT, none), beacon, 10, false) == OUT_CLOSE, "place: right click keeps placement");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_BACK_ESC, none), beacon, 10, false) == OUT_CLOSE_END_PLACEMENT, "place: Escape ends placement");
	Check(Decide(KIND_BEACON_PLACE, ev(EV_LOST, none), beacon, 10, false) == OUT_CLOSE, "place: lost keeps placement");

	Check(Decide(KIND_BEACON_LABEL, ev(EV_CLICK, msg), beacon, 10, false) == OUT_LABEL, "label: click on a message labels");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_CLICK, type), beacon, 10, false) == OUT_TYPE, "label: click on Type...");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_CLICK, remove), beacon, 10, false) == OUT_REMOVE, "label: click on Remove");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_CLICK, TargetType{TARGET_CENTRE, -1}), beacon, 10, false) == OUT_CLOSE_END_PLACEMENT, "label: click on the centre keeps the label");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_CLICK, TargetType{TARGET_OUTSIDE, -1}), beacon, 10, false) == OUT_CLOSE_END_PLACEMENT, "label: click outside keeps the label");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_BACK_RIGHT, none), beacon, 10, false) == OUT_CLOSE, "label: right click closes");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_BACK_ESC, none), beacon, 10, false) == OUT_CLOSE_END_PLACEMENT, "label: Escape closes, placement ends");
	Check(Decide(KIND_BEACON_LABEL, ev(EV_HOLD_RELEASE, msg), beacon, 10, false) == OUT_CLOSE, "label: no hold release in a label wheel");
}


struct ShippedLine { char const * Side; char const * Plain; char const * Tag; };

// The shipped table's entries (after "n=") and their labels and icons.
static ShippedLine const _Shipped[] = {
	{"GDI", "mock,E01.wav,Inferior Tactics detected.", "Inferior|low"},
	{"GDI", "demand,E02.wav,Retreat is your only logical option.", "Retreat|back"},
	{"GDI", "demand,E03.wav,Surrender is your only logical option.", "Surrender|flag"},
	{"GDI", "threat,E04.wav,Your defeat is at hand.", "Defeat|skull"},
	{"GDI", "threat,E05.wav,You have been marked for termination.", "Marked|mark"},
	{"GDI", "threat,E06.wav,Time to erase the human factor from this equation.", "Erase|nohuman"},
	{"GDI", "mock,E07.wav,Your probability of success is insignificant and dropping.", "No chance|fall"},
	{"GDI", "demand,E08.wav,Surrender is acceptable and preferable against the odds that you are facing.", "Yield|hand"},
	{"GDI", "threat,E09.wav,Data received indicates that you are a threat. Prepare for sterilization.", "Sterilize|rad"},
	{"GDI", "threat,E10.wav,Defeat of enemy predicted in T-minus 3, 2, 1.", "3, 2, 1|timer"},
	{"NOD", "mock,C01.wav,Inferior tactics detected.", "Inferior|low"},
	{"NOD", "gloat,C02.wav,Observe superior tactics while you still have human eyes.", "Observe|eye"},
	{"NOD", "threat,C03.wav,Your defeat is at hand.", "Defeat|skull"},
	{"NOD", "threat,C04.wav,You have been marked for termination.", "Marked|mark"},
	{"NOD", "threat,C05.wav,Time to erase the human factor from this equation.", "Erase|nohuman"},
	{"NOD", "threat,C06.wav,Prepare for decimation, for you are not worthy of assimilation.", "Decimate|burst"},
	{"NOD", "mock,C07.wav,You make this easy, fleshbag.", "Fleshbag|human"},
	{"NOD", "mock,C08.wav,We tire of your insignificant defiance.", "We tire|zzz"},
	{"NOD", "gloat,C09.wav,The sacrifice of the many is but pleasure for the few.", "Sacrifice|drop"},
	{"NOD", "threat,C10.wav,Terminator protocols initiated, proceeding with final sweep.", "Sweep|sweep"},
	{"NOD", "mock,C11.wav,You amuse me.", "Amusing|laugh"},
	{"NOD", "threat,C12.wav,Run, humans!", "Run!|run"},
};


static void Test_Taunt_Line(void)
{
	bool same = true;
	bool keys = true;
	bool tags = true;
	for (ShippedLine const & entry : _Shipped) {
		std::string c1, f1, w1, t1, c2, f2, w2, t2;
		bool const a = TauntLine::Split_Entry(entry.Plain, c1, f1, w1, t1);
		bool const b = TauntLine::Split_Entry(std::string(entry.Plain) + "|" + entry.Tag, c2, f2, w2, t2);
		same = same && a && b && c1 == c2 && f1 == f2 && w1 == w2 && t1.empty();
		keys = keys && TauntLine::Fingerprint_Key(entry.Side, c1, f1, w1) == TauntLine::Fingerprint_Key(entry.Side, c2, f2, w2);
		tags = tags && t2 == entry.Tag && !TauntLine::Tag_Part(t2, 0).empty() && HudIcon::Find(TauntLine::Tag_Part(t2, 1).c_str()) >= 0;
	}
	Check(same, "tag: every shipped line splits the same with and without its tag");
	Check(keys, "tag: the fingerprint key is the same with and without tags");
	Check(tags, "tag: every shipped tag is kept as written and names an icon");

	std::string c, f, w, t;
	TauntLine::Split_Entry("threat,E10.wav,Defeat of enemy predicted in T-minus 3, 2, 1.|3, 2, 1|timer", c, f, w, t);
	Check(c == "threat" && f == "E10.wav" && w == "Defeat of enemy predicted in T-minus 3, 2, 1.", "tag: words with commas survive");
	Check(TauntLine::Tag_Part(t, 0) == "3, 2, 1" && TauntLine::Tag_Part(t, 1) == "timer", "tag: 3, 2, 1|timer gives the label and the icon");
	TauntLine::Split_Entry("demand,E08.wav,Surrender is acceptable and preferable against the odds that you are facing.|Yield|hand", c, f, w, t);
	Check(w.size() == 76, "tag: GDI 8 keeps all 76 characters of its words");
	TauntLine::Split_Entry("mock,X.wav,Words.", c, f, w, t);
	Check(t.empty() && TauntLine::Tag_Part(t, 0).empty() && TauntLine::Tag_Part(t, 1).empty(), "tag: an entry without | has no tag");
	TauntLine::Split_Entry("mock,X.wav,Words.|One|Two|Three", c, f, w, t);
	Check(t == "One|Two", "tag: a third part is dropped");
	TauntLine::Split_Entry("mock,X.wav,Words.|Abcdefghijklmnopqrst|  b  ", c, f, w, t);
	Check(t == "Abcdefghijklmnop|b", "tag: parts are cut to 16 characters and trimmed");
	Check(!TauntLine::Split_Entry("10", c, f, w, t) && !TauntLine::Split_Entry("mock,X.wav", c, f, w, t), "tag: Count= and short lines are not entries");
	std::string const longw(120, 'a');
	TauntLine::Split_Entry("mock,X.wav," + longw + "|Tag", c, f, w, t);
	Check(w.size() == 96 && t == "Tag", "tag: words are cut at 96 without losing the tag");
}


int main()
{
	Test_Geometry();
	Test_Arch();
	Test_Ring();
	Test_Gesture();
	Test_Swallow();
	Test_Layout();
	Test_Content();
	Test_Icons();
	Test_Replies();
	Test_Decide();
	Test_Taunt_Line();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
