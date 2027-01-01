/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * The feet of the two-legged walkers as places on the map (walkfeet.h), the steady heading of a march (turnsmooth.h) and the clock of the
 * Core Defender's arms (meshspecial.h).
 */

#include "meshspecial.h"
#include "turnsmooth.h"
#include "walkfeet.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using namespace GpuMeshPose;

namespace {

int g_walk_fails = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_walk_fails;
	}
}

float const TITAN[TN_COUNT][3] = {
	{  0.0f,  0.0f, 14.5f },
	{  0.0f,  5.5f,  0.0f },
	{  4.3f,  0.1f, -5.8f },
	{ -3.9f,  0.0f, -6.2f },
	{  0.0f, -5.5f,  0.0f },
	{  4.3f, -0.1f, -5.8f },
	{ -3.9f,  0.0f, -6.2f },
	{ -0.8f,  0.0f,  4.5f },
	{  1.8f, -7.8f,  4.0f },
	{  5.5f,  0.0f,  0.2f },
};

double const PICTURE_MS = 1000.0 / 60.0;
double const TICK_MS = 16.0;
double const PACE = 1.4;		// Mesh units a tick.

double Flat(double, double) { return 0.0; }

// A machine that goes where it is told, picture by picture, and what its feet do on the way.
struct Walker
{
	WalkGear Gear;
	TwoFeet Feet;
	double X = 0.0, Y = 0.0, Yaw = 0.0;
	double Slide = 0.0;			// Farthest a foot has moved in a picture that found it and left it on the ground.
	double Step = 0.0;			// Farthest a foot has moved in a picture at all.
	double Near = 1.0e6;		// Least room between the two.

	explicit Walker(WalkGear const & gear) : Gear(gear) { Picture(0.0, 0.0, false, 0.0); }

	bool Both_Down(void) const { return Feet.Feet[0].Down && Feet.Feet[1].Down; }

	template<class Ground>
	void Picture(double go, double turn, bool under, double ms, Ground && ground)
	{
		TwoFeet const was = Feet;
		bool const begun = Feet.Started();
		Yaw += turn;
		X += go * std::cos(Yaw);
		Y += go * std::sin(Yaw);
		WalkMotion m;
		double const ticks = std::max(ms, 1.0) / TICK_MS;
		m.March = std::fabs(go) / ticks;
		m.Turn = turn / ticks;
		m.NextMarch = go / ticks;
		m.NextTurn = m.Turn;
		m.TickMs = TICK_MS;
		m.Under = under;
		m.HasEnd = true;
		m.End[0] = X;
		m.End[1] = Y;
		m.End[2] = Yaw;
		Feet.Advance(Gear, m, X, Y, ground(X, Y), Yaw, ms, false, ground);
		if (!begun) {
			return;
		}
		for (int k = 0; k < 2; ++k) {
			double const moved = std::hypot(Feet.Feet[k].X - was.Feet[k].X, Feet.Feet[k].Y - was.Feet[k].Y);
			Step = std::max(Step, moved);
			if (was.Feet[k].Down && Feet.Feet[k].Down && Feet.Feet[k].Since > ms) {
				Slide = std::max(Slide, moved);
			}
		}
		Near = std::min(Near, std::hypot(Feet.Feet[0].X - Feet.Feet[1].X, Feet.Feet[0].Y - Feet.Feet[1].Y));
	}
	void Picture(double go, double turn, bool under, double ms) { Picture(go, turn, under, ms, Flat); }

	void March(int pictures) { for (int i = 0; i < pictures; ++i) Picture(PACE * PICTURE_MS / TICK_MS, 0.0, true, PICTURE_MS); }
};

void Test_Start_And_Stop(WalkGear const & gear, char const * who)
{
	char line[160];
	auto check = [&](bool cond, char const * what) {
		std::snprintf(line, sizeof(line), "%s: %s", who, what);
		Check(cond, line);
	};

	Walker w(gear);
	check(w.Both_Down(), "at rest it stands on both feet");
	w.March(1);
	check(!w.Both_Down(), "the first picture of a movement has a foot off the ground");
	check(w.Feet.Feet[0].Down || w.Feet.Feet[1].Down, "and the other one on it");
	w.March(119);
	check(w.Slide < 0.01, "a foot on the ground stays where it is");

	// Wherever in its step it is stopped, it is at rest soon and then nothing moves.
	for (int more = 0; more < 24; ++more) {
		Walker s(gear);
		s.March(60 + more);
		int still = 0;
		while (!s.Both_Down() && still < 60) {
			s.Picture(0.0, 0.0, false, PICTURE_MS);
			++still;
		}
		for (int i = still; i < 24; ++i) s.Picture(0.0, 0.0, false, PICTURE_MS);
		TwoFeet const at = s.Feet;
		for (int i = 0; i < 20; ++i) s.Picture(0.0, 0.0, false, PICTURE_MS);
		check(s.Both_Down(), "stopped, both feet are down after 400 ms");
		check(at.Feet[0].X == s.Feet.Feet[0].X && at.Feet[1].X == s.Feet.Feet[1].X, "and stay there");
		check(s.Slide < 0.01, "and neither slid there");
		double const dx = s.Feet.Feet[0].X - s.Feet.Feet[1].X;
		check(std::fabs(dx - (gear.Rest[0][0] - gear.Rest[1][0])) < 0.25 * gear.Stride, "one beside the other");
	}
}

void Test_Corner(WalkGear const & gear, char const * who)
{
	char line[160];
	for (int way = -1; way <= 1; way += 2) {
		Walker w(gear);
		w.March(60);
		for (int i = 0; i < 20; ++i) w.Picture(PACE, way * 1.5707963 / 20.0, true, PICTURE_MS);
		w.March(60);
		std::snprintf(line, sizeof(line), "%s: no foot slides round a corner", who);
		Check(w.Slide < 0.05, line);
		std::snprintf(line, sizeof(line), "%s: round a corner no foot is set on the other", who);
		Check(w.Near > 2.0, line);
	}
}

/*
 * A march of two cells, a corner on the spot and two cells more, or only a turn on the spot, as the game shows them: places in whole leptons
 * once a tick, pictures between two ticks at a rate of their own. What the feet do is read off a posed Titan, not off the walk's own notes.
 */
struct Shown
{
	int Changes = 0;			// Between marching and turning.
	int Steps = 0;
	double Slide = 0.0;			// Farthest a sole that is on the ground in two pictures running moves between them, on the straight,
	double Corner = 0.0;		// and round the corner.
	double Rise = 0.0;			// Farthest an ankle goes up in a picture in which marching becomes turning or the reverse, and
	double Usual = 0.0;			// in any other.
	double First = 0.0;			// Milliseconds the first step is in the air,
	double Normal = 0.0;		// and the longest of the march.
	double Rest = 0.0;			// Milliseconds from the last picture with movement to the last in which a foot does anything.
};

Shown Show(int gait, double tick_ms, double pictures, double corner, bool march, double offset)
{
	static int const PARENTS[TN_COUNT] = { -1, 0, 1, 2, 0, 4, 5, 0, 7, 7 };
	double const lepton = 33.9411255 / 256.0;
	double const pi = 3.14159265358979323846;
	struct Tick { int X, Y; double Yaw; bool Under; };
	std::vector<Tick> ticks;
	double x = 0.0, y = 0.0, yaw = 0.0;
	auto const add = [&](bool under) { ticks.push_back({ int(x), int(y), yaw, under }); };
	for (int i = 0; i < 6; ++i) add(false);
	double const turn = 7.03 * pi / 180.0;
	auto const straight = [&](int from) {
		for (int i = from; i < 52; ++i) {
			x += 10.0 * std::cos(yaw);
			y -= 10.0 * std::sin(yaw);
			add(true);
		}
	};
	if (march) straight(0);
	int const turning = int(ticks.size());
	int gone = 0;
	for (double left = std::fabs(corner); left > 0.0; left -= turn) {
		yaw += std::copysign(std::min(turn, left), corner);
		if (march && left < 4.0 * turn) {
			// It is on its way again before the drawn heading has quite come round.
			x += 10.0 * std::cos(yaw);
			y -= 10.0 * std::sin(yaw);
			++gone;
		}
		add(true);
	}
	int const turned = int(ticks.size());
	if (march) straight(gone);
	int const stopped = int(ticks.size());
	for (int i = 0; i < int(600.0 / tick_ms) + 3; ++i) add(false);

	WalkGear const gear = Biped_Gear(TITAN, Gait_Style(gait), 34.0);
	TwoFeet walk;
	Shown out;
	double const ms = 1000.0 / pictures;
	bool was_turning = false, any = false, was_down[2] = { true, true };
	double left_at[2] = {}, last_ankle[2] = {}, last_sole[2][2][3] = {}, moved_at = 0.0, last_x = 0.0, last_y = 0.0, last_yaw = 0.0;
	int landed = 0;
	for (double now = 2.0 * tick_ms + offset; now < double(ticks.size() - 1) * tick_ms; now += ms) {
		// The picture is between the tick before and this one; the walk is told of the latest there is.
		int const latest = int(now / tick_ms);
		double const share = now / tick_ms - latest;
		Tick const & a = ticks[size_t(latest - 1)];
		Tick const & b = ticks[size_t(latest)];
		double const px = std::round(a.X + (b.X - a.X) * share) * lepton;
		double const py = -std::round(a.Y + (b.Y - a.Y) * share) * lepton;
		double const pa = a.Yaw + (b.Yaw - a.Yaw) * share;
		WalkMotion m = Walk_Motion([&](long long c, double & ox, double & oy, double & oa) { Tick const & t = ticks[size_t(c)]; ox = t.X; oy = t.Y; oa = t.Yaw; },
			std::max(latest - 3, 0), latest, lepton);
		m.TickMs = tick_ms;
		m.Under = b.Under;
		walk.Advance(gear, m, px, py, 0.0, pa, ms, false, Flat);

		TitanPoseInput in;
		in.BodyYawRad = float(pa);
		in.GaitStyle = gait;
		walk.Pose(in);
		Mat34 w[TN_COUNT];
		Evaluate_Titan_Nodes(TITAN, PARENTS, in, w);
		bool const goes = any && (px != last_x || py != last_y || pa != last_yaw);
		if (goes) moved_at = now;
		bool const change = any && walk.Turning != was_turning && walk.Going;
		out.Changes += change ? 1 : 0;
		for (int k = 0; k < 2; ++k) {
			Mat34 const & foot = w[k ? TN_FOOT_R : TN_FOOT_L];
			double sole[2][3];
			double least = 1.0e6;
			for (int end = 0; end < 2; ++end) {
				float sx, sy, sz;
				foot.Transform_Point(end ? -in.SoleHeel : in.SoleToe, 0.0f, -2.5f, sx, sy, sz);
				sole[end][0] = sx + px;
				sole[end][1] = sy + py;
				sole[end][2] = sz;
				if (any && std::max(double(sz), last_sole[k][end][2]) < 0.08) {
					least = std::min(least, std::hypot(sole[end][0] - last_sole[k][end][0], sole[end][1] - last_sole[k][end][1]));
				}
			}
			if (least < 1.0e5) {
				bool const round = latest >= turning - 1 && latest <= turned + 12;
				double & worst = round ? out.Corner : out.Slide;
				worst = std::max(worst, least);
			}
			if (any) {
				double const up = foot.M[11] - last_ankle[k];
				double & most = (change && !was_down[k]) ? out.Rise : out.Usual;
				most = std::max(most, up);
			}
			bool const down = walk.Feet[k].Down;
			if (was_down[k] && !down) {
				left_at[k] = now;
				out.Steps++;
			}
			if (!was_down[k] && down) {
				double const took = now - left_at[k];
				if (landed++ == 0) out.First = took;
				else if (latest < turning) out.Normal = std::max(out.Normal, took);
			}
			if (any && latest >= stopped && (!down || !was_down[k])) out.Rest = now - moved_at;
			was_down[k] = down;
			last_ankle[k] = foot.M[11];
			std::copy(&sole[0][0], &sole[0][0] + 6, &last_sole[k][0][0]);
		}
		was_turning = walk.Turning;
		last_x = px;
		last_y = py;
		last_yaw = pa;
		any = true;
	}
	return out;
}

void Test_As_Shown(void)
{
	double const quarter = 1.5707963;
	char line[200];
	for (int gait : { int(GAIT_CLASSIC), int(GAIT_HEAVY) }) {
		for (double tick_ms : { 16.0, 48.0, 67.0, 200.0 }) {
			for (double pictures : { 60.0, 110.0, 165.0 }) {
				Shown worst;
				double normal = 0.0;
				int fewest = 1000;
				for (int v = 0; v < 8; ++v) {
					Shown const s = Show(gait, tick_ms, pictures, (v & 1) ? quarter : -quarter, true, v * 0.123 * tick_ms);
					worst.Changes = std::max(worst.Changes, s.Changes);
					worst.Slide = std::max(worst.Slide, s.Slide);
					worst.Corner = std::max(worst.Corner, s.Corner);
					worst.Rise = std::max(worst.Rise, s.Rise);
					worst.Usual = std::max(worst.Usual, s.Usual);
					worst.First = std::max(worst.First, s.First);
					worst.Rest = std::max(worst.Rest, s.Rest);
					normal = std::max(normal, s.Normal);
					Shown const t = Show(gait, tick_ms, pictures, (v & 1) ? quarter : -quarter, false, v * 0.123 * tick_ms);
					worst.Corner = std::max(worst.Corner, t.Corner);
					worst.Rest = std::max(worst.Rest, t.Rest);
					fewest = std::min(fewest, t.Steps);
				}
				auto const check = [&](bool cond, char const * what) {
					std::snprintf(line, sizeof(line), "gait %d, a tick of %.0f ms, %.0f pictures a second: %s", gait, tick_ms, pictures, what);
					Check(cond, line);
				};
				std::printf("walk, gait %d, tick %3.0f ms, %3.0f pictures/s: changes %d, slide %.2f, corner %.2f, rise %.2f of %.2f, first step %3.0f of %3.0f ms, rest %3.0f ms, steps of a quarter turn %d\n",
					gait, tick_ms, pictures, worst.Changes, worst.Slide, worst.Corner, worst.Rise, worst.Usual, worst.First, normal, worst.Rest, fewest);
				check(worst.Changes == 2, "one corner is one turn, not a flicker between marching and turning");
				check(worst.Slide < 0.5, "on the straight no sole slides over the ground");
				check(worst.Corner < 1.5, "nor much round a corner");
				check(worst.Rise <= std::max(worst.Usual, 0.5), "a foot in the air is not thrown up when a march becomes a turn");
				check(worst.First < 0.75 * normal + 1000.0 / pictures && worst.First < 300.0, "the first step is a short one");
				check(worst.Rest < 420.0, "it is soon at rest");
				check(fewest >= 2, "it turns on the spot step by step");
			}
		}
	}
}

void Test_Pause(void)
{
	WalkClock clock;
	Check(clock.Step(1000, 5.0) == 0.0, "the first picture takes no time");
	Check(clock.Step(1016, 5.016) == 16.0, "a picture takes the time since the last");
	Check(clock.Step(1032, 5.016) == 0.0, "while the game stands the legs do");
	Check(clock.Step(1048, 5.032) == 32.0, "a late tick's time is made up");
	for (unsigned t = 1064; t < 4000; t += 16) clock.Step(t, 5.032);
	Check(clock.Step(4000, 5.048) <= 16.0, "a pause's time is not");

	Walker w(Biped_Gear(TITAN, Gait_Style(GAIT_CLASSIC), 34.0));
	w.March(37);
	TwoFeet const was = w.Feet;
	for (int i = 0; i < 30; ++i) w.Picture(0.0, 0.0, true, 0.0);
	Check(was.Feet[0].X == w.Feet.Feet[0].X && was.Feet[1].X == w.Feet.Feet[1].X && was.Feet[0].Lift == w.Feet.Feet[0].Lift && was.Phase == w.Feet.Phase,
		"in a pause a machine holds the step it is in");
}

void Test_Ground(void)
{
	// A ramp one cell long and one level high.
	auto ramp = [](double x, double) { return std::clamp(x * 0.5, 0.0, 17.0); };
	auto step = [](double x, double) { return (x > 0.0) ? 17.0 : 0.0; };
	auto const foot = [](double x, auto && ground) {
		WalkGear gear = Biped_Gear(TITAN, Gait_Style(GAIT_CLASSIC), 34.0);
		gear.Rest[0][0] = gear.Rest[1][0] = 0.0;
		TwoFeet feet;
		feet.Advance(gear, WalkMotion(), x, 0.0, 0.0, 0.0, PICTURE_MS, false, ground);
		return feet.Feet[0];
	};
	TwoFeet::Foot const on = foot(17.0, ramp);
	Check(std::fabs(on.Z - 8.5) < 1.0e-6 && std::fabs(on.Climb[0] - 0.5) < 1.0e-6 && on.Climb[1] == 0.0, "a sole takes the slope of a ramp");
	TwoFeet::Foot const low = foot(0.0, ramp);
	Check(low.Z > 0.0 && low.Z < 3.0, "at a ramp's foot it lies across the hollow");
	TwoFeet::Foot const edge = foot(-2.0, step);
	Check(edge.Z == 0.0 && edge.Climb[0] == 0.0, "beside an edge it lies flat");

	Walker w(Biped_Gear(TITAN, Gait_Style(GAIT_CLASSIC), 34.0));
	w.X = -60.0;
	w.Feet.Clear();
	double under = 0.0;
	for (int i = 0; i < 100; ++i) {
		w.Picture(1.4, 0.0, true, PICTURE_MS, ramp);
		for (TwoFeet::Foot const & f : w.Feet.Feet) if (f.Down) under = std::max(under, ramp(f.X, f.Y) - f.Z);
	}
	Check(under < 0.1, "going up a ramp no standing foot is in the ground");
	Check(w.Slide < 0.05, "nor slides on it");
}

void Test_Motion(void)
{
	double const x[] = { 0.0, 10.0, 20.0, 20.0 };
	WalkMotion const m = Walk_Motion([&](long long c, double & px, double & py, double & a) { px = x[c]; py = 100.0; a = 0.0; }, 0, 3, 0.5);
	Check(std::fabs(m.March - 5.0) < 1.0e-9, "the pace is the farthest of the ticks shown");
	Check(m.NextMarch == 0.0, "the latest one stood still");
	Check(m.HasEnd && m.End[0] == 10.0 && m.End[1] == -50.0 && m.End[2] == 0.0, "and is where the machine ends up");
	WalkMotion const one = Walk_Motion([&](long long, double & px, double & py, double & a) { px = py = a = 0.0; }, 3, 3, 0.5);
	Check(!one.HasEnd && one.March == 0.0, "one tick tells of no movement");
}

void Test_Settle(void)
{
	WalkGear const gear = Biped_Gear(TITAN, Gait_Style(GAIT_CLASSIC), 34.0);
	TitanPoseInput in;
	in.Held = true;
	in.Feet[0].X = float(gear.Rest[0][0]) + 4.0f;
	in.Feet[0].Lift = 2.0f;
	TitanPoseInput half = in;
	Settle_Feet(half, gear, 0.5f);
	Check(half.Held && std::fabs(half.Feet[0].X - float(gear.Rest[0][0]) - 2.0f) < 1.0e-4f && std::fabs(half.Feet[0].Lift - 1.0f) < 1.0e-6f,
		"packing up, half of what the walk left is gone at half the time");
	Settle_Feet(in, gear, 0.0f);
	Check(!in.Held, "at the end it stands as its model does");
}

void Test_Heading(void)
{
	// To the next cell, down and right: the simulation's facing drifts and springs back, the drawn one does not.
	TurnSmooth::SteadyHeading h;
	unsigned short const way = TurnSmooth::Heading_Of(256.0, 256.0);
	h.Reset(way);
	int worst = 0;
	for (int cell = 0; cell < 3; ++cell) {
		for (int i = 0; i < 25; ++i) {
			int const at = cell * 256 + i * 10;
			unsigned short const facing = static_cast<unsigned short>(way + i * 100);
			h.Tick(at, at, true, (cell + 1) * 256, (cell + 1) * 256, false, facing, facing, 1280);
			worst = std::max(worst, std::abs(TurnSmooth::Angle_Delta(way, h.Drawn)));
		}
	}
	Check(worst <= 64, "a straight march is drawn at one heading");

	// Stopped it keeps that, until it is turned to something.
	unsigned short const left = static_cast<unsigned short>(way + 2400);
	for (int i = 0; i < 20; ++i) h.Tick(768, 768, false, 768, 768, false, left, left, 1280);
	Check(std::abs(TurnSmooth::Angle_Delta(way, h.Drawn)) <= 64, "stopped it does not turn by itself");
	unsigned short const other = static_cast<unsigned short>(way + 16384);
	for (int i = 0; i < 20; ++i) h.Tick(768, 768, false, 768, 768, false, other, other, 1280);
	Check(h.Drawn == other, "turned to something it follows");

	// Turning about, it goes round the side the simulation goes round, whichever side of its heading it stands on.
	bool same = true, there = true;
	for (int off = -3600; off <= 3600; off += 400) {
		for (int about = -32000; about <= 32000; about += 64000) {
			h.Reset(static_cast<unsigned short>(way + off));
			h.Rests = true;
			h.Kept = way;
			unsigned short const goal = static_cast<unsigned short>(way + about);
			int turned = 0;
			for (int i = 1; i <= 40; ++i) {
				unsigned short const facing = static_cast<unsigned short>(way + ((about > 0) ? std::min(i * 1280, about) : std::max(-i * 1280, about)));
				unsigned short const was = h.Drawn;
				h.Tick(768, 768, true, 768 + ((about > 0) ? -181 : -181), 768 - 181, false, facing, goal, 1280);
				int const step = TurnSmooth::Angle_Delta(was, h.Drawn);
				turned += step;
				same = same && (i > 20 || step == 0 || (step > 0) == (about > 0));
			}
			there = there && std::abs(TurnSmooth::Angle_Delta(h.Drawn, h.Aim)) <= 1 && std::abs(turned) > 24576 && std::abs(turned) < 40000;
		}
	}
	Check(same, "turning about it goes the way round the simulation goes");
	Check(there, "and comes to the way it walks");
}

void Test_Arms(void)
{
	CoreDefender::ArmClock arms;
	Check(!arms.Fires(), "at rest the arms are down");
	arms.Advance(6, 0.5, 1.0);
	Check(arms.Fires() && arms.Tick == 6.5f, "a shot takes them where the simulation says");
	for (int i = 0; i < 8; ++i) arms.Advance(-1, 0.0, 1.0);
	Check(arms.Fires() && arms.Tick == -1.5f, "after it they come down tick by tick");
	for (int i = 0; i < 20; ++i) arms.Advance(-1, 0.0, 1.0);
	Check(!arms.Fires() && arms.Tick == -9.5f, "and are at rest again");
}

void Test_Titan_Stop_Settle(void)
{
	WalkGear const gear = Biped_Gear(TITAN, Gait_Style(GAIT_CLASSIC), 34.0);
	GaitStyleDesc const & g = Gait_Style(GAIT_CLASSIC);
	TwoFeet feet;
	WalkMotion m;
	m.March = 34.0 / 30.0;
	m.TickMs = 16.0;
	double x = 0.0;
	feet.Advance(gear, m, 0.0, 0.0, 0.0, 0.0, 16.0, false, Flat);
	m.Under = true;
	for (int i = 0; i < 45; ++i) {
		x += m.March;
		feet.Advance(gear, m, x, 0.0, 0.0, 0.0, 16.0, false, Flat);
	}
	m.Under = false;
	float peak_drop = 0.0f, peak_pitch = 0.0f;
	for (int i = 0; i < 50; ++i) {
		feet.Advance(gear, m, x, 0.0, 0.0, 0.0, 16.0, false, Flat);
		TitanPoseInput p;
		feet.Pose(p, &g);
		peak_drop = std::max(peak_drop, p.StopDrop);
		peak_pitch = std::max(peak_pitch, p.StopPitchRad);
	}
	TitanPoseInput end_p;
	feet.Pose(end_p, &g);
	Check(peak_drop > 0.25f && peak_pitch > 0.005f, "Titan stop produces a brief mechanical settle dip");
	Check(end_p.StopDrop == 0.0f && end_p.StopPitchRad == 0.0f && end_p.StopRollRad == 0.0f, "Titan standing after stop settle is steady");
	TitanPoseInput other_p;
	feet.Pose(other_p);
	Check(other_p.StopDrop == 0.0f && other_p.StopPitchRad == 0.0f && other_p.StopRollRad == 0.0f, "other walkers receive no Titan stop settle");

	// Wolverine mechanical stop-settling (film-grounded gait).
	static constexpr float WOLV_PIVOTS[7][3] = {
		{ 0.0f, 0.0f, 12.63f },
		{ -0.88f, 4.28f, -0.59f }, { 1.37f, 0.0f, -3.94f }, { 0.87f, 0.0f, -6.79f },
		{ -0.88f, -4.28f, -0.59f }, { 1.37f, 0.0f, -3.94f }, { 0.87f, 0.0f, -6.79f }
	};
	GaitStyleDesc const & wg = Gait_Style(GAIT_WOLVERINE);
	Check(wg.StopSettleMs == 230.0 && g.StopSettleMs == 300.0, "the lighter Wolverine settles sooner than the Titan");
	float wd, w_pitch, wr, td, tp, tr;
	Stop_Settle_Curve(wg.StopSettleMs, wd, w_pitch, wr, wg.StopSettleMs);
	Stop_Settle_Curve(wg.StopSettleMs, td, tp, tr, g.StopSettleMs);
	Check(wd == 0.0f && w_pitch == 0.0f && wr == 0.0f && td < 0.0f && tp < 0.0f, "the Wolverine is still during the Titan's rebound");
	WalkGear const wgear = Biped_Gear(WOLV_PIVOTS, wg, 27.05);
	Test_Start_And_Stop(wgear, "Wolverine");
	Test_Corner(wgear, "Wolverine");
	TwoFeet wfeet;
	WalkMotion wm;
	wm.March = 27.05 / 12.0;
	wm.TickMs = 16.0;
	double wx = 0.0;
	wfeet.Advance(wgear, wm, 0.0, 0.0, 0.0, 0.0, 16.0, false, Flat);
	wm.Under = true;
	for (int i = 0; i < 36; ++i) {
		wx += wm.March;
		wfeet.Advance(wgear, wm, wx, 0.0, 0.0, 0.0, 16.0, false, Flat);
	}
	wm.Under = false;
	float wdrop = 0.0f, wpitch = 0.0f;
	for (int i = 0; i < 50; ++i) {
		wfeet.Advance(wgear, wm, wx, 0.0, 0.0, 0.0, 16.0, false, Flat);
		TitanPoseInput wp;
		wfeet.Pose(wp, &wg);
		wdrop = std::max(wdrop, wp.StopDrop);
		wpitch = std::max(wpitch, wp.StopPitchRad);
	}
	TitanPoseInput wend;
	wfeet.Pose(wend, &wg);
	Check(wdrop > 0.30f && wpitch > 0.01f, "Wolverine stop produces a crisp mechanical settle dip");
	Check(wend.StopDrop == 0.0f && wend.StopPitchRad == 0.0f && wend.StopRollRad == 0.0f, "Wolverine standing after stop settle is steady");
}


void Test_Wolverine_Aim(void)
{
	static constexpr float pivots[WN_COUNT][3] = {
		{ -0.88f, 0.0f, 12.96f },
		{ 0.0f, 4.28f, 0.0f }, { 1.36f, 0.0f, -3.94f }, { 0.87f, 0.0f, -6.79f },
		{ 0.0f, -4.28f, 0.0f }, { 1.36f, 0.0f, -3.94f }, { 0.87f, 0.0f, -6.79f },
		{ 0.88f, 0.0f, 1.40f },
		{ 1.24f, 7.40f, 6.20f }, { -3.76f, 1.43f, -8.02f }, { 10.21f, -0.62f, 0.0f }, { 12.4f, -0.62f, 0.0f },
		{ 1.24f, -7.40f, 6.20f }, { -3.76f, -1.43f, -8.02f }, { 10.21f, 0.62f, 0.0f }, { 12.4f, 0.62f, 0.0f }
	};
	GaitStyleDesc const & gait = Gait_Style(GAIT_WOLVERINE);

	// C1: Geometric line-of-sight target pitch (level when idle/marching, uphill elevates, downhill depresses).
	Check(Wolverine_Target_Pitch(false, 1024.0f, 0.0f, 300.0f) == 0.0f, "idle/marching Wolverine carries guns dead level");
	Check(Wolverine_Target_Pitch(true, 1024.0f, 0.0f, 0.0f) == 0.0f, "level target keeps Wolverine guns level");
	float const uphill = Wolverine_Target_Pitch(true, 1024.0f, 0.0f, 104.0f);
	float const steep_up = Wolverine_Target_Pitch(true, 512.0f, 0.0f, 416.0f);
	float const downhill = Wolverine_Target_Pitch(true, 1536.0f, 0.0f, -104.0f);
	float const steep_down = Wolverine_Target_Pitch(true, 768.0f, 0.0f, -416.0f);
	Check(uphill > 0.09f && uphill < 0.11f, "uphill target elevates Wolverine guns smoothly");
	Check(std::fabs(steep_up - WOLVERINE_ELEVATION) < 1.0e-5f, "steep uphill clamps to WOLVERINE_ELEVATION");
	Check(downhill < -0.06f && downhill > -0.07f, "downhill target depresses Wolverine guns smoothly");
	Check(std::fabs(steep_down + WOLVERINE_ARM_SWING) < 1.0e-5f, "steep downhill clamps to -WOLVERINE_ARM_SWING");
	Check(Wolverine_Target_Pitch(true, std::numeric_limits<float>::quiet_NaN(), 0.0f, 100.0f) == 0.0f, "non-finite LOS returns level");

	TitanPoseInput in;
	in.GaitStyle = GAIT_WOLVERINE;
	in.SoleToe = 5.685f;
	in.SoleHeel = 5.415f;
	in.StridePx = Stride_Limit(pivots, gait);
	for (float pitch : { -1.0f, -0.03f, 0.0f, 0.06f, 1.0f }) {
		in.BarrelPitchRad = pitch;
		Mat34 world[WN_COUNT];
		Evaluate_Rig_Nodes(RIG_WOLVERINE, pivots, RIG_TABLE[RIG_WOLVERINE].Parents, in, world);
		float const want = std::clamp(pitch, -WOLVERINE_ARM_SWING, WOLVERINE_ELEVATION);
		for (int gun : { WN_GUN_L, WN_GUN_R }) {
			Check(std::fabs(std::asin(world[gun].M[8]) - want) < 0.001f, "both Wolverine guns follow the clamped elevation");
		}
	}

	// M7: Standing or walking crouched keeps Wolverine torso socketed onto its pelvis (<= +0.20 over rest when standing crouched).
	for (float crouch : { 0.0f, 0.18f, 0.50f }) {
		TitanPoseInput st;
		st.GaitStyle = GAIT_WOLVERINE;
		st.SoleToe = 5.685f;
		st.SoleHeel = 5.415f;
		st.StridePx = Stride_Limit(pivots, gait);
		st.Crouch = crouch;
		Mat34 loc[WN_COUNT], world[WN_COUNT];
		Pose_Rig(RIG_WOLVERINE, pivots, gait, st, loc);
		To_World(loc, RIG_TABLE[RIG_WOLVERINE].Parents, WN_COUNT, world);
		Check(loc[WN_TORSO].M[11] - pivots[WN_TORSO][2] <= 0.20f, "crouching Wolverine torso stays socketed onto pelvis");
		for (int thigh : { TN_THIGH_L, TN_THIGH_R }) {
			Check(world[thigh].M[11] - world[thigh + 1].M[11] > 1.05f, "standing crouched Wolverine keeps knees below chest");
		}
	}

	// M5: Downhill walking arm-swing attenuates smoothly with no C^0 flat-clipping and never exceeds +WOLVERINE_ARM_SWING.
	{
		GaitStyleDesc pure_swing = gait;
		pure_swing.Steady = 0.0f;
		for (float pitch : { -0.035f, -0.070f }) {
			float prev = 0.0f, prev_d = 0.0f;
			float lo = 10.0f, hi = -10.0f;
			float max_d2 = 0.0f;
			for (int i = 0; i < 64; ++i) {
				TitanPoseInput dn;
				dn.GaitStyle = GAIT_WOLVERINE;
				dn.WalkWeight = 1.0f;
				dn.WalkPhase = float(i) / 64.0f;
				dn.StridePx = Stride_Limit(pivots, gait);
				dn.BarrelPitchRad = pitch;
				Mat34 loc[WN_COUNT];
				Pose_Rig(RIG_WOLVERINE, pivots, pure_swing, dn, loc);
				float const sy = std::atan2(loc[WN_ARM_L].M[2], loc[WN_ARM_L].M[0]);
				lo = std::min(lo, sy);
				hi = std::max(hi, sy);
				if (i >= 2) max_d2 = std::max(max_d2, std::fabs((sy - prev) - prev_d));
				if (i >= 1) prev_d = sy - prev;
				prev = sy;
			}
			Check(hi <= WOLVERINE_ARM_SWING + 1.0e-4f, "downhill arm swing respects rearward shoulder clearance");
			if (pitch == -0.035f) {
				Check((hi - lo) > 0.065f && max_d2 < 0.001f, "intermediate downhill swing is smooth and unclipped");
			} else {
				Check((hi - lo) < 1.0e-4f, "full downhill aim holds steady at rearward limit without half-cycle clip");
			}
		}
	}

	// M6: Hull roll + crouch + elevation keep guns level in yaw and symmetric L/R (no shoulder*hold cross-coupling).
	{
		TitanPoseInput rl;
		rl.GaitStyle = GAIT_WOLVERINE;
		rl.BodyRollRad = 0.12f;
		rl.BodyPitchRad = -0.04f;
		rl.BarrelPitchRad = WOLVERINE_ELEVATION;
		rl.Crouch = 0.18f;
		rl.SoleToe = 5.685f;
		rl.SoleHeel = 5.415f;
		rl.StridePx = Stride_Limit(pivots, gait);
		Mat34 world[WN_COUNT];
		Evaluate_Rig_Nodes(RIG_WOLVERINE, pivots, RIG_TABLE[RIG_WOLVERINE].Parents, rl, world);
		float const yaw_l = std::atan2(world[WN_GUN_L].M[4], world[WN_GUN_L].M[0]);
		float const yaw_r = std::atan2(world[WN_GUN_R].M[4], world[WN_GUN_R].M[0]);
		float const roll_l = std::atan2(world[WN_GUN_L].M[9], world[WN_GUN_L].M[5]);
		float const roll_r = std::atan2(world[WN_GUN_R].M[9], world[WN_GUN_R].M[5]);
		Check(std::fabs(yaw_l) < 0.007f && std::fabs(yaw_r) < 0.007f, "hull roll does not cross-couple into Wolverine gun yaw");
		Check(std::fabs(yaw_l - yaw_r) < 1.0e-4f && std::fabs(roll_l - roll_r) < 1.0e-4f, "crouch and roll preserve exact L/R gun symmetry");

		GaitStyleDesc full_steady = gait;
		full_steady.Steady = 1.0f;
		Mat34 loc_full[WN_COUNT], world_full[WN_COUNT];
		Pose_Rig(RIG_WOLVERINE, pivots, full_steady, rl, loc_full);
		To_World(loc_full, RIG_TABLE[RIG_WOLVERINE].Parents, WN_COUNT, world_full);
		float const fyaw = std::atan2(world_full[WN_GUN_L].M[4], world_full[WN_GUN_L].M[0]);
		float const froll = std::atan2(world_full[WN_GUN_L].M[9], world_full[WN_GUN_L].M[5]);
		Check(std::fabs(fyaw) < 1.0e-4f && std::fabs(froll) < 1.0e-4f, "full stabilization holds exact zero yaw and roll under hull roll and crouch");
	}

	// C2 & M8: Held-mode uphill & downhill TS ramps keep smooth positive swing clearance (no ramp drag or 3.3x velocity slam),
	// and Held-mode crouch with hull pitch respects the 75-degree pelvis-space thigh bound.
	{
		WalkGear const wgear = Biped_Gear(pivots, gait, 27.05);
		for (double slope : { 104.0 / 256.0, -104.0 / 256.0 }) {
			auto const ramp = [slope](double x, double) { return slope * x; };
			TwoFeet feet;
			WalkMotion wm;
			wm.March = 27.05 / 12.0;
			wm.TickMs = 16.0;
			double wx = 0.0;
			feet.Advance(wgear, wm, 0.0, 0.0, 0.0, 0.0, 16.0, false, ramp);
			wm.Under = true;
			for (int i = 0; i < 40; ++i) {
				wx += wm.March * 0.25;
				feet.Advance(wgear, wm, wx, 0.0, ramp(wx, 0.0), 0.0, 4.0, false, ramp);
			}
			float max_clear = 0.0f;
			int mid_swing = 0, cleared_mid = 0;
			float prev_z[2] = {};
			bool has_prev = false;
			float max_dz = 0.0f;
			for (int i = 0; i < 80; ++i) {
				wx += wm.March * 0.25;
				double const gz = ramp(wx, 0.0);
				feet.Advance(wgear, wm, wx, 0.0, gz, 0.0, 4.0, false, ramp);
				TitanPoseInput wp;
				feet.Pose(wp, &gait);
				wp.GaitStyle = GAIT_WOLVERINE;
				wp.SoleToe = 5.685f;
				wp.SoleHeel = 5.415f;
				wp.StridePx = float(wgear.Stride);
				wp.BodyPitchRad = float(std::atan(slope) * 0.6);
				Mat34 world[WN_COUNT];
				Evaluate_Rig_Nodes(RIG_WOLVERINE, pivots, RIG_TABLE[RIG_WOLVERINE].Parents, wp, world);
				for (int s = 0; s < 2; ++s) {
					int const fnode = (s == 0) ? TN_FOOT_L : TN_FOOT_R;
					float const fx = world[fnode].M[3];
					float const fz = world[fnode].M[11];
					float const rest_z = pivots[TN_PELVIS][2] + pivots[TN_SHIN_L][2] + pivots[TN_FOOT_L][2];
					float const above_ramp = fz - (float(slope * fx) + rest_z);
					if (wp.Feet[s].Lift > 0.8f) {
						++mid_swing;
						if (above_ramp > 0.4f) ++cleared_mid;
						max_clear = std::max(max_clear, above_ramp);
					}
					if (has_prev) max_dz = std::max(max_dz, std::fabs(fz - prev_z[s]));
					prev_z[s] = fz;
				}
				has_prev = true;
			}
			Check(mid_swing > 0 && cleared_mid == mid_swing && max_clear > 1.2f, "Wolverine swing foot keeps full clearance on TS ramp");
			Check(max_dz < 1.2f, "Wolverine ramp swing has no discontinuous vertical slam");
		}

		// M8: Pelvis-space thigh clearance stays <= 75.1 deg under steady-state Held flat walk + crouch,
		// and crouch never pushes thigh past max(75.1 deg, uncrouched) even during startup or BodyPitch.
		TwoFeet cfeet;
		WalkMotion cm;
		cm.March = 27.05 / 12.0;
		cm.TickMs = 16.0;
		double cx = 0.0;
		cfeet.Advance(wgear, cm, 0.0, 0.0, 0.0, 0.0, 16.0, false, Flat);
		cm.Under = true;
		float max_steady_crouch_deg = 0.0f;
		float max_excess = 0.0f;
		for (int i = 0; i < 80; ++i) {
			cx += cm.March * 0.5;
			cfeet.Advance(wgear, cm, cx, 0.0, 0.0, 0.0, 8.0, false, Flat);
			TitanPoseInput cp;
			cfeet.Pose(cp, &gait);
			cp.GaitStyle = GAIT_WOLVERINE;
			cp.SoleToe = 5.685f;
			cp.SoleHeel = 5.415f;
			cp.StridePx = float(wgear.Stride);
			auto const peak_thigh = [&](TitanPoseInput const & pin) {
				Mat34 loc[WN_COUNT];
				Pose_Rig(RIG_WOLVERINE, pivots, gait, pin, loc);
				float hi = 0.0f;
				for (int s = 0; s < 2; ++s) {
					int const th = (s == 0) ? TN_THIGH_L : TN_THIGH_R;
					int const sh = th + 1;
					float kx, ky, kz;
					loc[th].Rotate_Vec(pivots[sh][0], pivots[sh][1], pivots[sh][2], kx, ky, kz);
					hi = std::max(hi, std::atan2(kx, -kz) * 180.0f / PI_F);
				}
				return hi;
			};
			for (float bp : { 0.0f, -0.08f }) {
				cp.BodyPitchRad = bp;
				cp.Crouch = 0.0f;
				float const no_crouch = peak_thigh(cp);
				cp.Crouch = 0.18f;
				float const with_crouch = peak_thigh(cp);
				max_excess = std::max(max_excess, with_crouch - std::max(75.1f, no_crouch));
				if (bp == 0.0f && i >= 20) {
					max_steady_crouch_deg = std::max(max_steady_crouch_deg, with_crouch);
				}
			}
		}
		Check(max_steady_crouch_deg <= 75.1f, "Held steady-state flat walk with crouch respects pelvis-space 75-degree thigh limit");
		Check(max_excess <= 0.1f, "Held crouch never pushes thigh past 75 degrees on startup or hull pitch");
	}

	for (float turn : { -1.0f, 0.0f, 1.0f }) {
		for (float crouch : { 0.0f, 0.18f, 0.50f }) {
			for (int i = 0; i < 48; ++i) {
				in.WalkPhase = float(i) / 48.0f;
				in.WalkWeight = 1.0f;
				in.TurnStep = turn;
				in.Crouch = crouch;
				in.BarrelPitchRad = 0.0f;
				in.Shake = 0.0f;
				Mat34 rest[WN_COUNT], aimed[WN_COUNT];
				Pose_Rig(RIG_WOLVERINE, pivots, gait, in, rest);
				in.BarrelPitchRad = (i % 2) ? -1.0f : 1.0f;
				in.Shake = (i % 3) ? 1.0f : -1.0f;
				Pose_Rig(RIG_WOLVERINE, pivots, gait, in, aimed);
				Mat34 world[WN_COUNT];
				To_World(aimed, RIG_TABLE[RIG_WOLVERINE].Parents, WN_COUNT, world);
				if (turn == 0.0f) {
					for (int thigh : { TN_THIGH_L, TN_THIGH_R }) {
						Check(world[thigh].M[11] - world[thigh + 1].M[11] > 0.90f, "a walking or crouching Wolverine keeps both knees clear of its chest");
					}
				}
				for (int node = TN_PELVIS; node <= WN_TORSO; ++node) {
					for (int k = 0; k < 12; ++k) {
						Check(aimed[node].M[k] == rest[node].M[k], "aiming and firing leave the torso and legs alone");
					}
				}
				for (int gun : { WN_GUN_L, WN_GUN_R }) {
					Check(std::fabs(aimed[gun].M[8] - rest[gun].M[8]) < 0.010f, "only the firing tremble and tiny cuff stabilization turn a gun in its cuff");
				}
			}
		}
	}
}

}	// namespace


int Walk_Feet_Tests(void)
{
	WalkGear const titan = Biped_Gear(TITAN, Gait_Style(GAIT_CLASSIC), 34.0);
	WalkGear const heavy = Biped_Gear(TITAN, Gait_Style(GAIT_HEAVY), 34.0);
	WalkGear const defender = CoreDefender::Walk_Gear();
	Test_Start_And_Stop(titan, "Titan");
	Test_Start_And_Stop(heavy, "Titan, heavy gait");
	Test_Start_And_Stop(defender, "Core Defender");
	Test_Corner(titan, "Titan");
	Test_Corner(defender, "Core Defender");
	Test_As_Shown();
	Test_Pause();
	Test_Ground();
	Test_Motion();
	Test_Settle();
	Test_Titan_Stop_Settle();
	Test_Wolverine_Aim();
	Test_Heading();
	Test_Arms();
	return g_walk_fails;
}
