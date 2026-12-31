/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holoanim.h"
#include "shelltheme.h"

#include <string_view>

#include <utility>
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

static bool Near(double a, double b, double eps)
{
	return(std::fabs(a - b) <= eps);
}


// Values from a 200-step bisection of the same curves (node), at x = 0, .1, ... 1.
static void Test_Curves(void)
{
	double const ease[11] = {0.000000, 0.094796, 0.295244, 0.513315, 0.682541, 0.802403, 0.885229, 0.940765, 0.975625, 0.994316, 1.000000};
	double const out[11] = {0.000000, 0.359123, 0.638151, 0.792679, 0.878446, 0.929579, 0.961255, 0.980862, 0.992411, 0.998287, 1.000000};
	for (int i = 0; i <= 10; i++) {
		CHECK(Near(HoloAnim::Ease(i / 10.0), ease[i], 2e-6));
		CHECK(Near(HoloAnim::Out(i / 10.0), out[i], 2e-6));
	}
}


// The same wall time gives the same value at any frame rate.
static void Test_Frame_Rate_Independence(void)
{
	int const rates[3] = {30, 60, 144};
	double results[3];
	for (int r = 0; r < 3; r++) {
		double v = 0.0;
		for (int f = 0; f < rates[r]; f++) v = HoloAnim::Approach(v, 1.0, 6.0, 1.0 / rates[r]);
		results[r] = v;
	}
	CHECK(Near(results[0], 1.0 - std::exp(-6.0), 1e-9));
	CHECK(Near(results[1], results[0], 1e-9) && Near(results[2], results[0], 1e-9));

	// Longitude goes the short way across the date line and stays in range.
	double lon = HoloAnim::Approach_Angle(170.0, -170.0, 1e6, 1.0);
	CHECK(Near(lon, -170.0, 1e-9));
	lon = HoloAnim::Approach_Angle(170.0, -170.0, std::log(2.0), 1.0);
	CHECK(Near(std::fabs(lon), 180.0, 1e-9));
}


// The tile stagger (delays 0, .05, .1, .15 s, .32 s long, 14 units of rise).
static void Test_Stagger(void)
{
	for (int i = 0; i < 4; i++) {
		double opacity, dy;
		HoloAnim::Fade_In(10.0 + i * 0.05, 10.0, i * 0.05, 0.32, 14.0, opacity, dy);
		CHECK(Near(opacity, 0.0, 1e-12) && Near(dy, 14.0, 1e-12));
		HoloAnim::Fade_In(10.0 + i * 0.05 + 0.16, 10.0, i * 0.05, 0.32, 14.0, opacity, dy);
		CHECK(Near(opacity, 0.802403, 2e-6));
		HoloAnim::Fade_In(11.0, 10.0, i * 0.05, 0.32, 14.0, opacity, dy);
		CHECK(Near(opacity, 1.0, 1e-12) && Near(dy, 0.0, 1e-12));
	}
}


// The rec dot over 1.2 s: 1, .625, .25, .625 by quarters.
static void Test_Blink(void)
{
	CHECK(Near(HoloAnim::Blink(0.1, 1.2, 0.25), 1.0, 1e-12));
	CHECK(Near(HoloAnim::Blink(0.4, 1.2, 0.25), 0.625, 1e-12));
	CHECK(Near(HoloAnim::Blink(0.7, 1.2, 0.25), 0.25, 1e-12));
	CHECK(Near(HoloAnim::Blink(1.0, 1.2, 0.25), 0.625, 1e-12));
	CHECK(Near(HoloAnim::Blink(1.3, 1.2, 0.25), 1.0, 1e-12));
}


static void Test_Panel_Layout(void)
{
	using HoloAnim::Panel;
	Panel const menu{0.06f, 0.25f, 0.30f, 0.61f};
	Panel const submenu{0.06f, 0.21f, 0.30f, 0.40f};
	Panel const bounds = HoloAnim::Union(menu, submenu);
	CHECK(Near(bounds.X, 0.06, 1e-6) && Near(bounds.W, 0.30, 1e-6));
	CHECK(Near(bounds.Y, 0.21, 1e-6) && Near(bounds.H, 0.65, 1e-6));

	Panel const sidebar{0.04f, 0.16f, 0.16f, 0.48f};
	Panel const tall{0.21f, 0.16f, 0.36f, 0.60f};
	Panel const shortGroup{0.21f, 0.16f, 0.36f, 0.23f};
	Panel const extra{0.21f, 0.42f, 0.36f, 0.21f};
	Panel const collapsed = HoloAnim::Collapse(extra, tall.Y + tall.H);
	CHECK(collapsed.H == 0 && collapsed.Y == tall.Y + tall.H);
	CHECK(HoloAnim::Collapse(extra, shortGroup.Y + shortGroup.H).Y == extra.Y);
	for (int i = 0; i <= 100; ++i) {
		float const t = HoloAnim::Travel(i / 100.0f);
		CHECK(Near(1.0 - t, HoloAnim::Travel(1.0f - i / 100.0f), 1e-6));
		Panel const bar = HoloAnim::Grow(menu, sidebar, t);
		Panel const panel = HoloAnim::Unfold(tall, bar, t);
		CHECK(panel.X >= bar.X + bar.W - 1e-6);
		CHECK(Near(panel.X + panel.W, tall.X + tall.W, 1e-6));
		CHECK(panel.Y >= tall.Y && panel.Y + panel.H <= tall.Y + tall.H + 1e-6);
		Panel const above = HoloAnim::Grow(tall, shortGroup, t);
		Panel const below = HoloAnim::Grow(collapsed, extra, t);
		CHECK(below.Y >= above.Y + above.H - 1e-6);
	}
}



static void Test_Menu_Reveal(void)
{
	using namespace HoloAnim;
	Panel const stage{0.05f, 0.21f, 0.32f, 0.62f};
	for (float y : {0.0f, 0.25f, 0.63f, 0.94f}) {
		for (int frame = 0; frame <= 60; frame++) {
			float const travel = Travel(frame / 60.0f);
			auto const reveal = Menu_Reveal(stage, {0.06f, y, 0.3f, 0.06f}, travel);
			CHECK(reveal.X == stage.X && reveal.W == stage.W);
			CHECK(reveal.Y >= stage.Y && reveal.Y + reveal.H <= stage.Y + stage.H + 1e-6f);
			Panels mask;
			mask.Add(reveal);
			float covered = reveal.H;
			mask.Outside(stage, [&](Panel part) {
				CHECK(part.W == stage.W);
				covered += part.H;
			});
			CHECK(Near(covered, stage.H, 1e-5));
			if (frame == 0) CHECK(reveal.H == 0);
			if (frame == 60) CHECK(reveal.H == stage.H);
		}
	}
}


static void Test_Navigation(void)
{
	using Motion = HoloAnim::Navigation;
	using Panel = HoloAnim::Panel;
	for (Panel const button : {Panel{0.04f, 0.35f, 0.32f, 0.07f}, Panel{0.88f, 0.85f, 0.055f, 0.11f}}) {
		for (Panel const target : {Panel{}, Panel{0.25f, 0.3f, 0.5f, 0.4f}}) {
			float last = 0.0f;
			for (int i = 0; i <= 100; i++) {
				float const t = HoloAnim::Travel(i / 100.0f);
				CHECK(t >= last && t <= 1.0f);
				last = t;
				Panel const box = HoloAnim::Grow(button, target, t);
				Panel const back = HoloAnim::Grow(target, button, 1.0f - t);
				CHECK(Near(box.X, back.X, 1e-6) && Near(box.Y, back.Y, 1e-6));
				CHECK(Near(box.W, back.W, 1e-6) && Near(box.H, back.H, 1e-6));
				Panel const uv = HoloAnim::Fit(target, box);
				CHECK(uv.X >= target.X - 1e-6 && uv.Y >= target.Y - 1e-6);
				CHECK(uv.X + uv.W <= target.X + target.W + 1e-6 && uv.Y + uv.H <= target.Y + target.H + 1e-6);
				CHECK(Near(double(uv.W) * double(box.H), double(uv.H) * double(box.W), 1e-6));
				if (i == 0) CHECK(box.X == button.X && box.Y == button.Y && box.W == button.W && box.H == button.H);
				if (i == 100) CHECK(box.X == target.X && box.Y == target.Y && uv.W == target.W && uv.H == target.H);
			}
		}
	}
	for (int i = 0; i <= 100; i++) {
		float const t = i / 100.0f;
		Panel const left = HoloAnim::Carousel(-t);
		Panel const right = HoloAnim::Carousel(1.0f - t);
		CHECK(left.X + left.W < right.X);
		CHECK(Near(left.X + HoloAnim::Carousel(t).X + left.W, 1.0, 1e-6));
		if (i == 0) CHECK(left.X == 0 && left.W == 1 && right.X >= 1);
		if (i == 100) CHECK(right.X == 0 && right.W == 1 && left.X + left.W <= 0);
	}
	CHECK(HoloAnim::Duration(Motion::NextTab) < HoloAnim::Duration(Motion::Forward));
	CHECK(HoloAnim::Duration(Motion::OpenDialog) == HoloAnim::Duration(Motion::CloseDialog));
}


static void Test_Spatial_Navigation(void)
{
	using Motion = HoloAnim::Navigation;
	CHECK(HoloAnim::Direction(Motion::None) == 0 && HoloAnim::Direction(Motion::Forward) == 0);
	for (bool vertical : {false, true}) {
		Motion const next = vertical ? Motion::NextSection : Motion::NextTab;
		Motion const prev = vertical ? Motion::PreviousSection : Motion::PreviousTab;
		CHECK(HoloAnim::Vertical(next) == vertical && HoloAnim::Vertical(prev) == vertical);
		CHECK(HoloAnim::Direction(next) == 1 && HoloAnim::Direction(prev) == -1);
		CHECK(HoloAnim::Duration(next) == HoloAnim::Duration(prev));
		float last[2] = {};
		for (int i = 0; i <= 100; i++) {
			float const t = i / 100.0f;
			for (int col = 0; col < 2; col++) {
				float const p = HoloAnim::Stack_Progress(t, next, col);
				CHECK(p >= last[col] && p <= 1.0f);
				CHECK(Near(p + HoloAnim::Stack_Progress(1.0f - t, prev, col), 1.0, 1e-6));
				if (i == 0 || i == 100) CHECK(Near(p, t, 1e-6));
				last[col] = p;
			}
			if (vertical) CHECK(last[0] == last[1]);
			if (!vertical && i == 50) CHECK(last[1] > last[0]);
			auto const old = HoloAnim::Carousel(-t, vertical);
			auto const fresh = HoloAnim::Carousel(1.0f - t, vertical);
			CHECK(vertical ? old.Y + old.H < fresh.Y : old.X + old.W < fresh.X);
			for (auto const & card : {old, fresh}) {
				CHECK(Near(vertical ? card.X + card.W * 0.5f : card.Y + card.H * 0.5f, 0.5, 1e-6));
			}
		}
	}
}



static void Test_Individual_Panels(void)
{
	using namespace HoloAnim;
	// At the midpoint both faces must still occupy the slot, even when its height changes.
	Panel const short_row = {0.1f, 0.1f, 0.4f, 0.16f};
	Panel const tall_row = {0.1f, 0.2f, 0.4f, 0.53f};
	for (float dir : {-1.0f, 1.0f}) {
		for (bool vertical : {false, true}) {
			for (int i = 0; i <= 100; ++i) {
				float const t = i * 0.01f;
				Panel const dest = vertical ? tall_row : short_row;
				Panel const slot = Grow(short_row, dest, t);
				Panel const a = Intersection(slot, Slide(slot, short_row, -dir * t, vertical));
				Panel const b = Intersection(slot, Slide(slot, dest, dir * (1 - t), vertical));
				Panel const overlap = Intersection(a, b);
				CHECK(overlap.W * overlap.H < 1e-6);
				CHECK(a.W * a.H + b.W * b.H >= 0.90f * slot.W * slot.H);
				if (i == 0) CHECK(Near(a.H, short_row.H, 1e-6));
				if (i == 100) CHECK(Near(b.H, dest.H, 1e-6));
			}
		}
	}
	Panels panes;
	panes.Add({0.2f, 0.1f, 0.3f, 0.6f});
	panes.Add({0.5f, 0.1f, 0.4f, 0.2f});
	panes.Add({0.5f, 0.4f, 0.4f, 0.3f});
	panes.Add({0.2f, 0.1f, 0.3f, 0.6f});
	panes.Add({-1, -1, 0.1f, 0.1f});
	CHECK(panes.Count == 3);
	CHECK(panes.Within({0.5f, 0, 0.5f, 1}).Count == 2);
	float fixed = 0;
	panes.Outside({}, [&](Panel region) {
		fixed += region.W * region.H;
		for (int i = 0; i < panes.Count; i++) {
			Panel const overlap = Intersection(region, panes.Items[i]);
			CHECK(overlap.W * overlap.H < 1e-6);
		}
	});
	CHECK(Near(fixed, 0.62, 1e-6));
	Panels tall;
	tall.Add({0.5f, 0.1f, 0.4f, 0.7f});
	tall.Add({0.2f, 0.1f, 0.3f, 0.5f});
	CHECK(Shared_Columns(panes, tall) && Shared_Columns(tall, panes));
	CHECK(!Shared_Columns(panes, panes.Within({0.5f, 0, 0.5f, 1})));
	for (int i = 0; i <= 100; i++) {
		float const t = i * 0.01f;
		Panel out[3];
		int count = 0;
		Reflow(panes, tall, t, Navigation::NextTab, [&](Panel, Panel, Panel p, float) {out[count++] = p;});
		CHECK(count == 3 && out[1].Y + out[1].H <= out[2].Y + 1e-6);
		count = 0;
		Reflow(tall, panes, 1 - t, Navigation::PreviousTab, [&](Panel, Panel, Panel p, float) {
			CHECK(Near(p.Y, out[count].Y, 1e-6) && Near(p.H, out[count].H, 1e-6));
			count++;
		});
	}
	for (int i = 0; i < panes.Count; i++) {
		Panel const p = panes.Items[i];
		for (int j = 0; j <= 100; j++) {
			float const t = j * 0.01f;
			Panel const box = Dock(p, {0.94f, 0, 0.04f, 0.04f}, t);
			CHECK(box.X >= p.X && box.Y >= p.Y);
			CHECK(box.X + box.W <= p.X + p.W + 1e-6 && box.Y + box.H <= p.Y + p.H + 1e-6);
			if (j == 100) CHECK(box.W == p.W && box.H == p.H);
			CHECK(Near(Panel_Progress(p, t, Navigation::NextTab) + Panel_Progress(p, 1 - t, Navigation::PreviousTab), 1, 1e-6));
			CHECK(Near(Panel_Progress(p, t, Navigation::NextSection) + Panel_Progress(p, 1 - t, Navigation::PreviousSection), 1, 1e-6));
		}
	}
}


static void Test_Archive_Turn(void)
{
	HoloAnim::ArchiveTurn turn;
	CHECK(!turn.Moving() && turn.Offset() == 0);
	turn.Start(5, 0, 6, true);
	CHECK(turn.Moving() && turn.Offset() == 1 && turn.Reveal() == 0);
	turn.Advance(0.1);
	float const mid = turn.Offset();
	CHECK(mid > 0 && mid < 1);
	turn.Start(0, 5, 6, true);
	turn.Advance(0.05);
	turn.Advance(0.05);
	CHECK(Near(turn.Offset(), -mid, 1e-6));
	turn.Advance(0.4);
	CHECK(!turn.Moving() && turn.Reveal() == 1);
	turn.Start(2, 3, 4, true);
	CHECK(turn.Outgoing() && !turn.Show_Map(true, true));
	turn.Advance(turn.Duration / 2);
	CHECK(!turn.Outgoing() && turn.Picture_Time(true) == 0);
	turn.Advance(turn.Duration / 2);
	CHECK(!turn.Moving() && turn.Picture_Time(true) == 0);
	turn.Start(2, 3, 4, false);
	CHECK(!turn.Moving());
	turn.Start(0, 0, 1, true);
	CHECK(!turn.Moving());
}


static void Test_Archive_Media(void)
{
	using Turn = HoloAnim::ArchiveTurn;
	double const cycle = Turn::FilmSeconds + Turn::MapSeconds;
	Turn turn;
	CHECK(!turn.Show_Map(true, true));
	turn.Advance(Turn::FilmSeconds * 0.5);
	CHECK(!turn.Show_Map(true, true));
	turn.Advance(cycle * 0.5);
	CHECK(turn.Show_Map(true, true));
	CHECK(!turn.Show_Map(false, true));
	CHECK(!turn.Show_Map(true, false));
	turn.Advance(Turn::MapSeconds);
	CHECK(!turn.Show_Map(true, true));
	CHECK(Near(turn.Picture_Time(true), Turn::MapSeconds * 0.5, 1e-6));
	CHECK(Near(turn.Picture_Time(false), cycle + Turn::MapSeconds * 0.5, 1e-6));

	for (int rate : {24, 60, 144}) {
		Turn timed;
		for (int pass = 0; pass < (int)(rate * cycle * 2.75); ++pass) timed.Advance(1.0 / rate);
		CHECK(timed.Show_Map(true, true));
		timed.Start(0, 1, 2, true);
		CHECK(!timed.Show_Map(true, true));
		timed.Advance(Turn::Duration);
		CHECK(timed.Picture_Time(true) == 0 && !timed.Show_Map(true, true));
	}
}


static void Test_Menu_Intro(void)
{
	auto film = [](int option, int side) {
		return(std::string_view(Shell_Intro_Stem(Shell_Resolve_Theme_Option(option, side))));
	};
	CHECK(film(0, 0) == "Startup-Green");
	CHECK(film(0, 2) == "Startup-GDI");
	CHECK(film(0, 3) == "Startup-Nod");
	CHECK(film(0, 5) == "Startup-Nod");
	for (int side : {0, 2, 3, 5}) {
		CHECK(film(1, side) == "Startup-Green");
		CHECK(film(2, side) == "Startup-GDI");
		CHECK(film(3, side) == "Startup-Nod");
	}

	CHECK(HoloAnim::Intro_Opacity(0.0) == 1.0);
	CHECK(HoloAnim::Intro_Opacity(336.0 / 60.0) == 1.0);
	CHECK(Near(HoloAnim::Intro_Opacity(347.5 / 60.0), 0.5, 1e-9));
	CHECK(HoloAnim::Intro_Opacity(359.0 / 60.0) == 0.0);
	CHECK(HoloAnim::Intro_Opacity(6.0) == 0.0);
	for (int i = 337; i <= 359; ++i) {
		CHECK(HoloAnim::Intro_Opacity(i / 60.0) < HoloAnim::Intro_Opacity((i - 1) / 60.0));
	}
}


int main(void)
{
	Test_Menu_Intro();
	Test_Archive_Turn();
	Test_Archive_Media();
	Test_Curves();
	Test_Frame_Rate_Independence();
	Test_Stagger();
	Test_Blink();
	Test_Menu_Reveal();
	Test_Navigation();
	Test_Spatial_Navigation();
	Test_Individual_Panels();
	Test_Panel_Layout();
	if (Failures != 0) {
		std::printf("%d failure(s)\n", Failures);
		return(1);
	}
	std::printf("holoanim: all passed\n");
	return(0);
}
