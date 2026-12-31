/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a soldier drawn as a 3D model walks, turns, aims, lies down and stands about, picture by picture.

#include "infantryframes.h"
#include "soldieract.h"
#include "soldierway.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>


namespace {

using namespace GpuMeshPose;
using InfantryAnim3D::ClipSet;
using InfantryAnim3D::Pose;
using SoldierFeet::Vec;
using SoldierFeet::Wrap;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


double const UNIT = 33.9411255 / 256.0;		// Mesh units in a lepton.
double const PICTURES = 110.0;				// A second.
int const SPEED = 12;						// Leptons a tick.
int const SIDE[2] = { -1, 1 };				// Of SoldierFeet::RIGHT and LEFT.
int const WALK_COUNT = 6;					// Pictures of the original's walk and crawl.
int const CRAWL_COUNT = 6;
int const FIRE_COUNT = 6;


// ---- A soldier of sticks.

struct Skin
{
	int Bone;
	float At[3];
};

struct Figure
{
	ClipSet Clips;
	std::vector<Skin> Feet;
};

// What a pose of him is made from: lengths in mesh units, he looks along x.
struct Stance
{
	double Hips = 12.5;						// How high they are,
	double Lean = 0.0;						// how far he is bent forward, radians,
	double Ankle[2][2] = { { 0.8, 1.0 }, { -0.8, 1.0 } };	// and how far ahead and how high his ankles.
	Vec Weapon = { 2.0, -1.0, 13.0 };
	double Aside = 0.8;						// Where it points: to the left,
};

void Bone(Pose & pose, int node, Vec at, double lean, double aside = 0.0)
{
	InfantryAnim3D::NodePose & out = pose.Nodes[node];
	out.Q[0] = 0.0f;
	out.Q[1] = float(std::sin(0.5 * lean));
	out.Q[2] = float(std::sin(0.5 * aside));
	out.Q[3] = float((aside != 0.0) ? std::cos(0.5 * aside) : std::cos(0.5 * lean));
	out.T[0] = float(at.X);
	out.T[1] = float(at.Y);
	out.T[2] = float(at.Z);
}

Pose Posed(ClipSet const & clips, Stance const & stance)
{
	Pose pose;
	pose.NodeCount = INS_COUNT;
	pose.HideMask = 1u << INS_WEAPON_L;
	Vec const hips = { 0.0, 0.0, stance.Hips };
	double const c = std::cos(stance.Lean);
	double const s = std::sin(stance.Lean);
	for (int n = 0; n < INS_COUNT; ++n) {
		float const (&bind)[3] = clips.BindPos[n];
		double const up = bind[2] - clips.BindPos[INS_PELVIS][2];
		Bone(pose, n, { bind[0] * c + up * s, bind[1], hips.Z - bind[0] * s + up * c }, stance.Lean);
	}
	Bone(pose, INS_WEAPON, stance.Weapon, 0.0, stance.Aside);
	for (int f = 0; f < 2; ++f) {
		Vec const hip = { 0.0, 1.5 * SIDE[f], stance.Hips };
		Vec const ankle = { stance.Ankle[f][0], 1.5 * SIDE[f], stance.Ankle[f][1] };
		Vec const along = ankle - hip;
		double const far_off = Length(along);
		double const bend = std::sqrt(std::max(36.0 - 0.25 * far_off * far_off, 0.0)) / far_off;
		Vec const knee = hip + along * 0.5 + Vec{ -along.Z * bend, 0.0, along.X * bend };
		Bone(pose, SoldierFeet::THIGH[f], hip, std::atan2(hip.X - knee.X, hip.Z - knee.Z));
		Bone(pose, SoldierFeet::SHIN[f], knee, std::atan2(knee.X - ankle.X, knee.Z - ankle.Z));
		Bone(pose, SoldierFeet::FOOT[f], ankle, 0.0);
	}
	return pose;
}

Stance Lying(bool aims)
{
	Stance out;
	out.Hips = 2.0;
	out.Lean = 1.4;
	for (double (&ankle)[2] : out.Ankle) {
		ankle[0] = -11.5;
		ankle[1] = 1.5;
	}
	out.Weapon = { aims ? 8.0 : 7.0, -1.0, 4.0 };
	out.Aside = aims ? 0.0 : 0.5;
	return out;
}

template <class Frame>
void Add_Clip(ClipSet & clips, int doing, int frames, uint16_t flags, float beats, Frame const & frame)
{
	clips.Clips[doing].FirstFrame = uint32_t(clips.Frames.size());
	clips.Clips[doing].NumFrames = uint16_t(frames);
	clips.Clips[doing].Flags = flags;
	clips.Clips[doing].Beats = beats;
	for (int k = 0; k < frames; ++k) {
		clips.Frames.push_back(Posed(clips, frame(k)));
	}
}

Figure Make_Soldier(void)
{
	Figure out;
	ClipSet & clips = out.Clips;
	clips.Valid = true;
	clips.IsSkinned = true;
	clips.NodeCount = INS_COUNT;
	auto const bind = [&clips](int node, float x, float y, float z) {
		clips.BindPos[node][0] = x;
		clips.BindPos[node][1] = y;
		clips.BindPos[node][2] = z;
	};
	bind(INS_PELVIS, 0.0f, 0.0f, 13.0f);
	bind(INS_CHEST, 0.0f, 0.0f, 17.0f);
	bind(INS_HEAD, 0.0f, 0.0f, 22.0f);
	bind(INS_WEAPON, 3.0f, -1.5f, 16.0f);
	for (int f = 0; f < 2; ++f) {
		float const side = float(SIDE[f]);
		int const arm = (f == SoldierFeet::RIGHT) ? INS_UARM_R : INS_UARM_L;
		for (int n = 0; n < 4; ++n) bind(arm + n, 1.5f * float(n), 3.0f * side, 20.0f - float(n));
		bind(SoldierFeet::THIGH[f], 0.0f, 1.5f * side, 13.0f);
		bind(SoldierFeet::SHIN[f], 0.0f, 1.5f * side, 7.0f);
		bind(SoldierFeet::FOOT[f], 0.0f, 1.5f * side, 1.0f);
		for (float x : { -1.0f, 2.5f }) {
			for (float y : { -0.7f, 0.7f }) {
				for (float z : { 0.0f, 1.0f }) out.Feet.push_back({ SoldierFeet::FOOT[f], { x, 1.5f * side + y, z } });
			}
		}
	}

	using namespace InfantryAnim3D;
	Add_Clip(clips, IA_READY, 1, CLIP_BREATHE, 1.0f, [](int) { return Stance(); });
	Add_Clip(clips, IA_GUARD, 1, CLIP_BREATHE, 1.0f, [](int) { return Stance(); });
	Add_Clip(clips, IA_PRONE, 1, 0, 1.0f, [](int) { return Lying(false); });
	Add_Clip(clips, IA_WALK, 24, CLIP_LOOPING, 6.0f, [](int k) {
		Stance at;
		for (int f = 0; f < 2; ++f) {
			double const past = SoldierFeet::Part(k / 24.0 - 0.12 - 0.5 * f);
			double const air = (past - 0.36) / 0.64;
			at.Ankle[f][0] = (air < 0.0) ? 3.5 - 7.0 * past / 0.36 : -3.5 * std::cos(air * SoldierFeet::PI);
			at.Ankle[f][1] = 1.0 + ((air < 0.0) ? 0.0 : 2.5 * std::sin(air * SoldierFeet::PI));
		}
		at.Hips = 12.0;
		return at;
	});
	Add_Clip(clips, IA_CRAWL, 24, CLIP_LOOPING, 6.0f, [](int k) {
		Stance at = Lying(false);
		for (int f = 0; f < 2; ++f) at.Ankle[f][0] = -9.5 + 2.0 * std::cos((k / 24.0 + 0.5 * f) * 2.0 * SoldierFeet::PI);
		return at;
	});
	auto const kick = [](int k) { return (k % 8 == 6) ? 1.2 : (k % 8 == 7) ? 0.8 : (k % 8 == 0 && k > 0 && k < 20) ? 0.3 : 0.0; };
	Add_Clip(clips, IA_FIRE, 24, 0, 6.0f, [&kick](int k) {
		Stance at;
		at.Weapon = { 3.0 - kick(k), -1.5, 17.0 };
		at.Aside = 0.0;
		return at;
	});
	Add_Clip(clips, IA_FIRE_PRONE, 24, 0, 6.0f, [&kick](int k) {
		Stance at = Lying(true);
		at.Weapon.X -= kick(k);
		return at;
	});
	auto const falls = [](double share) {
		Stance const up;
		Stance at = Lying(false);
		at.Hips = std::lerp(up.Hips, at.Hips, share);
		at.Lean *= share;
		at.Weapon = up.Weapon + (at.Weapon - up.Weapon) * share;
		at.Aside = std::lerp(up.Aside, at.Aside, share);
		for (int f = 0; f < 2; ++f) {
			for (int c = 0; c < 2; ++c) at.Ankle[f][c] = std::lerp(up.Ankle[f][c], at.Ankle[f][c], share);
		}
		return at;
	};
	Add_Clip(clips, IA_DOWN, 12, 0, 2.0f, [&falls](int k) { return falls(k / 11.0); });
	Add_Clip(clips, IA_UP, 12, 0, 2.0f, [&falls](int k) { return falls(1.0 - k / 11.0); });
	Add_Clip(clips, IA_IDLE1, 24, 0, 15.0f, [](int k) {
		Stance at;
		at.Aside = 0.8 + 0.6 * std::sin(k / 23.0 * SoldierFeet::PI);
		return at;
	});

	SoldierFeet::Measure(clips, out.Feet.size(), [&out](size_t i, int & bone, float (&at)[3]) {
		bone = out.Feet[i].Bone;
		std::copy(out.Feet[i].At, out.Feet[i].At + 3, at);
	});
	float const barrel[3] = { 11.0f, -1.5f, 16.0f };
	SoldierAct::Measure(clips, barrel);
	return out;
}


// ---- What the simulation has him do, tick by tick, and what is kept of it for the drawing.

struct Moment
{
	int Doing = IA_READY;
	int Stage = 0;
	bool Prone = false;
	bool Target = false;
	int ShotDue = -1;		// Ticks to the next shot, -1 when none is coming.
	int Shot = -100;
	double Facing = 0.0;
	double ToTarget = 0.0;
	SoldierWay::Place At;	// Leptons, y north.
	SoldierWay::Place Drawn;
	double Walked = 0.0;
	double Crawled = 0.0;
};

struct Soldier
{
	Moment Now;
	std::vector<Moment> Ticks;
	std::vector<SoldierWay::Place> Path;
	size_t Next = 0;
	bool HasHead = false;
	int Tick = 0;

	// WalkLocomotionClass::Movement_AI: he looks for the next spot in a tick of its own, and is set down on it from ARRIVES away.
	void Run(void)
	{
		SoldierWay::Place const before = Now.At;
		int const speed = Now.Prone ? SPEED - SPEED / 3 : SPEED;
		SoldierWay::Place const head = (Next < Path.size()) ? Path[Next] : Now.At;
		bool walks = Next < Path.size();
		if (walks && !HasHead) {
			HasHead = true;
			Now.Facing = std::atan2(head.Y - Now.At.Y, head.X - Now.At.X);
		} else if (walks) {
			double const left = std::hypot(head.X - Now.At.X, head.Y - Now.At.Y);
			if (left < SoldierWay::ARRIVES) {
				Now.At = head;
				HasHead = false;
				++Next;
				walks = Next < Path.size();
			} else {
				Now.At.X += std::trunc((head.X - Now.At.X) / left * speed);
				Now.At.Y += std::trunc((head.Y - Now.At.Y) / left * speed);
			}
		}
		int const doing = Now.Doing;
		if (walks) Now.Doing = Now.Prone ? IA_CRAWL : IA_WALK;
		else if (SoldierAct::Goes(Now.Doing)) Now.Doing = Now.Prone ? IA_PRONE : IA_READY;
		Now.Stage = (Now.Doing == doing) ? Now.Stage + 1 : 0;
		if (SoldierAct::Goes(Now.Doing)) {
			Now.Walked += SoldierWay::Pace(false, speed, SPEED) / WALK_COUNT;
			Now.Crawled += SoldierWay::Pace(true, speed, SPEED) / CRAWL_COUNT;
		} else {
			Now.Walked = Now.Crawled = 0.0;
		}
		SoldierWay::Place const goes_to = HasHead ? head : Now.At;
		Now.Drawn = SoldierWay::Step(Now.Drawn, Now.At, Now.At.X != before.X || Now.At.Y != before.Y, goes_to, walks ? speed : 0);
		Ticks.push_back(Now);
		++Tick;
	}

	void Run(int ticks) { for (int i = 0; i < ticks; ++i) Run(); }

	void Stand_At(double x, double y)
	{
		Now.At = Now.Drawn = { x, y };
		Ticks.push_back(Now);
	}

	void Walk_To(std::vector<SoldierWay::Place> const & path)
	{
		Path = path;
		Next = 0;
		HasHead = false;
	}
};


// ---- The pictures of it.

struct Picture
{
	double Ms = 0.0;
	Vec At;								// Where he is drawn, mesh units.
	Vec Sole[2][4];						// The corners of his soles on the map.
	double Low[2] = {};
	Vec Muzzle;
	double Points = 0.0;				// Which way the barrel points.
	double Flame = -1.0;
	double Lie = 0.0;
	double Hips = 0.0;
	double Phase = 0.0;
	int Act = 0;
	Mat34 World[INS_COUNT];

	double Lowest(void) const { return std::min(Low[0], Low[1]); }
	Vec Foot(int f) const { return (Sole[f][0] + Sole[f][1] + Sole[f][2] + Sole[f][3]) * 0.25; }
};

double const NO_SLOPE = 0.0;

struct Camera
{
	Figure const & Who;
	double TicksASecond;
	int Id = 7;
	double Slope = NO_SLOPE;			// What the ground rises by to the east.
	SoldierAct::Look Look;
	SoldierAct::Shown Shown;
	double Last = -1.0;

	Picture Take(std::vector<Moment> const & ticks, double ms)
	{
		double const at = std::min(ms * 0.001 * TicksASecond, double(ticks.size() - 1));
		size_t const lo = size_t(at);
		Moment const & was = ticks[lo];
		Moment const & is = ticks[std::min(lo + 1, ticks.size() - 1)];
		double const share = at - double(lo);

		SoldierAct::Seen seen;
		seen.Dt = (Last < 0.0) ? 0.0 : (ms - Last) * 0.001;
		Last = ms;
		seen.Doing = was.Doing;
		seen.Next = is.Doing;
		seen.Stage = was.Stage + share;
		seen.Count = FIRE_COUNT;
		float const walk = SoldierWay::Pace(false, SPEED, SPEED) / WALK_COUNT;
		float const crawl = SoldierWay::Pace(true, SPEED, SPEED) / CRAWL_COUNT;
		seen.Walked = InfantryFrames::Cycles_At(float(was.Walked), float(is.Walked), walk, float(share));
		seen.Crawled = InfantryFrames::Cycles_At(float(was.Crawled), float(is.Crawled), crawl, float(share));
		seen.Place = InfantryFrames::Own_Place(Id);
		seen.Moves = was.Drawn.X != is.Drawn.X || was.Drawn.Y != is.Drawn.Y;
		seen.Prone = is.Prone;
		seen.Target = is.Target;
		seen.Facing = is.Facing;
		seen.ToTarget = is.ToTarget;
		seen.ShotIn = (is.ShotDue >= 0) ? (is.ShotDue - share) / TicksASecond : -1.0;
		seen.Shot = is.Shot;
		seen.Falls = 2.0 / TicksASecond;
		SoldierAct::Show(Look, Who.Clips, seen, Shown);

		Picture out;
		out.Ms = ms;
		out.At = { std::lerp(was.Drawn.X, is.Drawn.X, share) * UNIT, std::lerp(was.Drawn.Y, is.Drawn.Y, share) * UNIT, 0.0 };
		out.At.Z = Slope * out.At.X;
		uint32_t hidden = 0;
		InfantryAnim3D::Build_Skinned_Matrices(Shown.Figure, Who.Clips.BindPos, Shown.Flags, float(Look.Hips), 0.0f, 0.0f, 0.0f,
			float(Shown.Recoil), 0.0f, 0.0f, false, out.World, hidden, float(Shown.Twist));
		SoldierFeet::Ask & feet = Shown.Feet;
		feet.X = out.At.X;
		feet.Y = out.At.Y;
		feet.EndX = is.At.X * UNIT;
		feet.EndY = is.At.Y * UNIT;
		feet.Level = Slope == NO_SLOPE;
		double const stands = out.At.Z;
		double const slope = Slope;
		SoldierFeet::Place(Look.Feet, Who.Clips, feet, [slope, stands](double x, double) { return slope * x - stands; }, out.World);

		for (int f = 0; f < 2; ++f) {
			out.Low[f] = 1.0e9;
			int corner = 0;
			for (Skin const & point : Who.Feet) {
				if (point.Bone != SoldierFeet::FOOT[f] || point.At[2] > 0.0f) continue;
				Vec const on = SoldierFeet::Apply(out.World[SoldierFeet::FOOT[f]], point.At) + out.At;
				out.Low[f] = std::min(out.Low[f], on.Z - Slope * on.X);
				out.Sole[f][corner++] = on;
			}
		}
		out.Muzzle = SoldierFeet::Apply(out.World[INS_WEAPON], Who.Clips.Tip) + out.At;
		out.Points = std::atan2(double(out.World[INS_WEAPON].M[4]), double(out.World[INS_WEAPON].M[0]));
		out.Flame = Shown.Flame;
		out.Lie = Look.Lie;
		out.Hips = Look.Hips;
		out.Phase = Shown.Feet.Phase;
		out.Act = Look.Act & 63;
		return out;
	}

	std::vector<Picture> Film(std::vector<Moment> const & ticks)
	{
		std::vector<Picture> out;
		double const end = double(ticks.size() - 1) / TicksASecond * 1000.0;
		for (int i = 0; i * 1000.0 / PICTURES <= end; ++i) out.push_back(Take(ticks, i * 1000.0 / PICTURES));
		return out;
	}
};


// How far a foot that is on the ground in one picture and the next goes over it between them, at most.
double Slides(std::vector<Picture> const & film)
{
	double most = 0.0;
	for (size_t i = 1; i < film.size(); ++i) {
		for (int f = 0; f < 2; ++f) {
			if (film[i].Low[f] > 0.05 || film[i - 1].Low[f] > 0.05) continue;
			double least = 1.0e9;
			for (int c = 0; c < 4; ++c) {
				Vec const way = film[i].Sole[f][c] - film[i - 1].Sole[f][c];
				least = std::min(least, std::hypot(way.X, way.Y));
			}
			most = std::max(most, least);
		}
	}
	return most;
}

// How far a foot goes between two pictures, at most.
double Longest_Way(std::vector<Picture> const & film)
{
	double most = 0.0;
	for (size_t i = 1; i < film.size(); ++i) {
		for (int f = 0; f < 2; ++f) most = std::max(most, Length(film[i].Foot(f) - film[i - 1].Foot(f)));
	}
	return most;
}

double Longest_Leg(ClipSet const & clips, std::vector<Picture> const & film)
{
	double most = 0.0;
	for (Picture const & p : film) {
		for (int f = 0; f < 2; ++f) {
			Vec const hip = SoldierFeet::Apply(p.World[SoldierFeet::THIGH[f]], clips.BindPos[SoldierFeet::THIGH[f]]);
			Vec const ankle = SoldierFeet::Apply(p.World[SoldierFeet::FOOT[f]], clips.BindPos[SoldierFeet::FOOT[f]]);
			most = std::max(most, Length(ankle - hip));
		}
	}
	return most;
}


// ---- The tests.

void Test_Way(void)
{
	bool at_once = true;
	bool even = true;
	bool near_it = true;
	bool arrives = true;
	for (int speed : { 6, 8, 10, 12, 15, 17, 24 }) {
		SoldierWay::Place sim;
		SoldierWay::Place drawn;
		double fastest = 0.0;
		double slowest = 1.0e9;
		int tick = 0;
		for (int cell = 1; cell <= 4; ++cell) {
			SoldierWay::Place const head = { 256.0 * cell, 0.0 };
			for (bool looks = true; sim.X != head.X; looks = false, ++tick) {
				double const before = sim.X;
				if (!looks) sim.X = (head.X - sim.X < SoldierWay::ARRIVES) ? head.X : sim.X + speed;
				bool const there = sim.X == head.X;
				SoldierWay::Place const next = SoldierWay::Step(drawn, sim, sim.X != before, there ? sim : head, (there && cell == 4) ? 0.0 : speed);
				double const way = next.X - drawn.X;
				at_once = at_once && (tick > 0 || way > 0.5 * speed);
				if (tick > 0) {
					fastest = std::max(fastest, way);
					slowest = std::min(slowest, way);
				}
				near_it = near_it && std::fabs(next.X - sim.X) <= std::max(double(speed), SoldierWay::ARRIVES) + 1.0e-6;
				drawn = next;
			}
			arrives = arrives && drawn.X == sim.X;
		}
		even = even && slowest > 0.75 * fastest;
	}
	Check(at_once, "he sets off in the tick he is ordered to");
	Check(even, "he never stands still between two cells, and goes evenly");
	Check(near_it, "between two spots he is no more than a step from where the simulation has him");
	Check(arrives, "and on every spot he is where it has him");

	SoldierWay::Place const held = { 100.0, 0.0 };
	SoldierWay::Place drawn = { 112.0, 0.0 };
	double step = 0.0;
	for (int tick = 0; tick < 6; ++tick) {
		SoldierWay::Place const next = SoldierWay::Step(drawn, held, false, held, 0.0);
		step = std::max(step, std::fabs(next.X - drawn.X));
		drawn = next;
	}
	Check(drawn.X == held.X && step <= SoldierWay::GIVES_WAY + 1.0e-6, "held up on his way he comes back to his place without a jump");
	SoldierWay::Place const thrown = SoldierWay::Step({ 0.0, 0.0 }, { 900.0, 0.0 }, true, { 900.0, 0.0 }, 0.0);
	Check(thrown.X == 900.0, "set down elsewhere he is there at once");
}


std::vector<Moment> Round_The_Corner(void)
{
	Soldier man;
	man.Stand_At(0.0, 0.0);
	man.Run(8);
	man.Walk_To({ { 256.0, 0.0 }, { 512.0, 0.0 }, { 768.0, 256.0 }, { 768.0, 512.0 }, { 512.0, 256.0 } });
	man.Run(180);
	return man.Ticks;
}

void Test_Walk(Figure const & who)
{
	std::vector<Moment> const ticks = Round_The_Corner();
	bool stays = true;
	bool lifts = true;
	bool smooth = true;
	bool rests = true;
	bool holds = true;
	for (double rate : { 15.0, 62.5 }) {
		for (int id = 1; id <= 12; ++id) {
			Camera camera{ who, rate, id };
			std::vector<Picture> const film = camera.Film(ticks);
			stays = stays && Slides(film) < 0.35;
			smooth = smooth && Longest_Way(film) < 6.0;
			holds = holds && Longest_Leg(who.Clips, film) < 12.01;

			size_t first = 0;
			while (first + 1 < film.size() && Length(film[first].At - film[0].At) < 0.25) ++first;
			lifts = lifts && std::max(film[first].Low[0], film[first].Low[1]) > 0.1;

			size_t last = film.size() - 1;
			while (last > 0 && Length(film[last].At - film.back().At) <= 0.0) --last;
			for (size_t i = last; i < film.size(); ++i) {
				if (film[i].Ms < film[last].Ms + 260.0) continue;
				rests = rests && std::max(film[i].Low[0], film[i].Low[1]) < 0.3;
				for (int f = 0; f < 2; ++f) rests = rests && Length(film[i].Foot(f) - film.back().Foot(f)) < 0.05;
			}
		}
	}
	Check(stays, "walking, round corners and to a stop a foot on the ground stays where it is");
	Check(lifts, "one foot is off the ground in the first picture that shows him moved");
	Check(smooth, "no foot jumps from one picture to the next");
	Check(rests, "a quarter of a second after he has stopped he stands still on both feet");
	Check(holds, "no leg gets longer than it is");
}

void Test_Slope(Figure const & who)
{
	Soldier man;
	man.Stand_At(0.0, 0.0);
	man.Walk_To({ { 256.0, 0.0 }, { 512.0, 0.0 }, { 256.0, 256.0 } });
	man.Run(120);
	Camera camera{ who, 62.5 };
	camera.Slope = 104.0 / 256.0;
	std::vector<Picture> const film = camera.Film(man.Ticks);
	double lowest = 0.0;
	double highest = 0.0;
	for (Picture const & p : film) lowest = std::min(lowest, p.Lowest());
	for (size_t i = film.size() - 20; i < film.size(); ++i) highest = std::max({ highest, film[i].Low[0], film[i].Low[1] });
	Check(lowest > -0.25 && highest < 0.25, "on a ramp no foot is in the ground, and both are on it when he stands");
	Check(Slides(film) < 0.4, "nor does one slide up or down it");
}

void Test_Turn(Figure const & who)
{
	bool steps = true;
	bool carried = true;
	bool there = true;
	bool starts = true;
	for (double turn : { 0.8, -1.6, 2.4, 3.1 }) {
		Soldier man;
		man.Stand_At(0.0, 0.0);
		man.Now.Target = true;		// He turns to it, and does not stand about.
		man.Run(4);
		man.Now.Facing = man.Now.ToTarget = turn;
		man.Run(60);
		Camera camera{ who, 62.5 };
		std::vector<Picture> const film = camera.Film(man.Ticks);
		steps = steps && Slides(film) < 0.1;
		size_t first = 0;
		while (first < film.size() && std::fabs(Wrap(film[first].Hips - film[0].Hips)) < 1.0e-6) ++first;
		double up = 0.0;
		for (size_t i = first; i < std::min(first + 3, film.size()); ++i) up = std::max({ up, film[i].Low[0], film[i].Low[1] });
		starts = starts && up > 0.1;
		for (Picture const & p : film) carried = carried && p.Lowest() < 1.0;		// The second goes up as the first comes down.
		for (size_t i = 0; i < film.size(); ++i) {
			if (film[i].Ms > film[first].Ms + 450.0) there = there && std::fabs(Wrap(film[i].Points - turn)) < 0.02 && std::max(film[i].Low[0], film[i].Low[1]) < 0.05;
		}
	}
	Check(steps, "turning on the spot he does not turn on his feet");
	Check(starts, "his first foot goes up as he begins to turn");
	Check(carried, "one of them carries him all the way round");
	Check(there, "half a second later he stands on both and faces where he should");
}

void Test_Group(void)
{
	double nearest = 1.0;
	for (int a = 100; a < 112; ++a) {
		for (int b = a + 1; b < 112; ++b) {
			double const apart = std::fabs(std::remainder(double(InfantryFrames::Own_Place(a)) - InfantryFrames::Own_Place(b), 1.0));
			nearest = std::min(nearest, apart);
		}
	}
	double const next = std::fabs(std::remainder(double(InfantryFrames::Own_Place(41)) - InfantryFrames::Own_Place(42), 1.0));
	Check(nearest > 0.04 && next > 0.3, "of twelve men no two are at the same place in the walk, neighbours least of all");
	Check(InfantryFrames::Own_Place(41) == InfantryFrames::Own_Place(41), "and each keeps his own");
}


struct Shots
{
	std::vector<Moment> Ticks;
	std::vector<int> At;
};

// He gets a target at tick 10 and shoots at it every so many ticks, the first time after a warning of two or, lying, of none.
Shots Shoot(double to, bool prone, int every, int count)
{
	Shots out;
	Soldier man;
	man.Now.Prone = prone;
	man.Now.Doing = prone ? IA_PRONE : IA_READY;
	man.Stand_At(0.0, 0.0);
	man.Run(9);
	int const warning = prone ? 0 : 2;
	for (int i = 0; i < count * every; ++i) {
		int const into = i % every;
		man.Now.Target = true;
		man.Now.Facing = man.Now.ToTarget = to;
		if (into == 0) {
			man.Now.Doing = prone ? IA_FIRE_PRONE : IA_FIRE;
			man.Now.Stage = -1;
		} else if (into == FIRE_COUNT) {
			man.Now.Doing = prone ? IA_PRONE : IA_READY;
		}
		man.Now.ShotDue = (into < warning) ? warning - into : -1;
		if (into == warning) {
			man.Now.Shot = 1000 + man.Tick;
			out.At.push_back(int(man.Ticks.size()));
		}
		man.Run();
	}
	out.Ticks = man.Ticks;
	return out;
}

void Test_Aim(Figure const & who)
{
	bool points = true;
	bool told = true;
	bool stays = true;
	bool feet = true;
	bool once = true;
	bool same = true;
	double burns[2] = {};
	int speed = 0;
	for (double rate : { 15.0, 62.5 }) {
		for (bool prone : { false, true }) {
			for (int way = 0; way < 8; ++way) {
				double const to = Wrap(way * SoldierFeet::PI / 4.0 + 0.2);
				Shots const shots = Shoot(to, prone, 24, 5);
				Camera camera{ who, rate };
				std::vector<Picture> film;
				int shot = -100;
				int flames = 0;
				bool burnt = false;
				double lit = 0.0;
				for (int i = 0; i * 1000.0 / PICTURES * 0.001 * rate <= double(shots.Ticks.size() - 1); ++i) {
					double const ms = i * 1000.0 / PICTURES;
					Moment const & is = shots.Ticks[std::min(size_t(ms * 0.001 * rate) + 1, shots.Ticks.size() - 1)];
					bool const shoots = is.Shot != shot;
					Vec end;
					// The shot is made before the picture that shows it, and is told then where it starts.
					bool const known = shoots && camera.Look.Has && SoldierAct::Barrel_End(camera.Look, who.Clips, prone, false, to, 0.0, end);
					film.push_back(camera.Take(shots.Ticks, ms));
					Picture const & p = film.back();
					double const off = std::fabs(Wrap(p.Points - to));
					if (shoots) {
						shot = is.Shot;
						points = points && off < 0.01;
						told = told && known && Length(end + p.At - p.Muzzle) < (prone ? 0.6 : 0.1);
					}
					if (shot > 0) stays = stays && off < 0.02;
					bool const burning = p.Flame >= 0.0;
					flames += burning && !burnt;
					lit += burning ? 1000.0 / PICTURES : 0.0;
					burnt = burning;
				}
				once = once && flames == 5;
				burns[speed] = lit / 5.0;
				if (!prone) feet = feet && Slides(film) < 0.1;
			}
		}
		++speed;
	}
	same = std::fabs(burns[0] - burns[1]) < 5.0 && burns[0] > 50.0 && burns[0] < 90.0;
	Check(points, "every shot leaves with the weapon on the target, the first one too, standing and lying");
	Check(told, "where the shot is said to start the end of the barrel is drawn");
	Check(stays, "between two shots he does not lower the weapon");
	Check(feet, "and his feet do not turn on the ground meanwhile");
	Check(once, "each shot has one flame");
	Check(same, "and it burns as long at any game speed");
}


double Time_To(std::vector<Picture> const & film, double lies, size_t from)
{
	size_t begins = from;
	while (begins < film.size() && film[begins].Lie == film[from].Lie) ++begins;
	size_t ends = begins;
	while (ends < film.size() && film[ends].Lie != lies) ++ends;
	return (ends < film.size()) ? film[ends].Ms - film[begins - 1].Ms : 1.0e9;
}

void Test_Down_And_Up(Figure const & who)
{
	bool falls = true;
	bool rises = true;
	bool slides = true;
	bool whole = true;
	for (double rate : { 15.0, 62.5 }) {
		Soldier man;
		man.Stand_At(0.0, 0.0);
		man.Run(10);
		man.Now.Doing = IA_DOWN;
		man.Now.Prone = true;
		man.Run(2);
		man.Now.Doing = IA_PRONE;
		man.Run(60);
		size_t const up_at = size_t(double(man.Ticks.size() - 1) / rate * PICTURES);
		man.Now.Doing = IA_UP;
		man.Now.Prone = false;
		man.Run(2);
		man.Now.Doing = IA_READY;
		man.Run(60);
		Camera camera{ who, rate };
		std::vector<Picture> const film = camera.Film(man.Ticks);
		double const down = Time_To(film, 1.0, 0);
		double const up = Time_To(film, 0.0, up_at);
		falls = falls && down > 180.0 && down < 220.0;
		rises = rises && up > 280.0 && up < 320.0;
		slides = slides && Slides(film) < 1.0;
		for (size_t i = 1; i < film.size(); ++i) {
			// Half way down he is as long as ever.
			Vec const head = SoldierFeet::Apply(film[i].World[INS_HEAD], who.Clips.BindPos[INS_HEAD]);
			Vec const hips = SoldierFeet::Apply(film[i].World[INS_PELVIS], who.Clips.BindPos[INS_PELVIS]);
			whole = whole && std::fabs(Length(head - hips) - 9.0) < 0.3;
		}
	}
	Check(falls, "he is down in a fifth of a second at any game speed");
	Check(rises, "and up again in a little less than a third");
	Check(slides, "without his feet being drawn along the ground");
	Check(whole, "and his body is as long half way as at both ends");

	// He is shot at and shoots back from the ground at once.
	Soldier man;
	man.Stand_At(0.0, 0.0);
	man.Run(10);
	man.Now.Prone = true;
	man.Now.Target = true;
	man.Now.Doing = IA_FIRE_PRONE;
	man.Now.Shot = 1000 + man.Tick;
	man.Run(20);
	Camera camera{ who, 15.0 };
	Check(Time_To(camera.Film(man.Ticks), 1.0, 0) < 90.0, "and in less than half of that when he shoots already");
}

void Test_Crawl(Figure const & who)
{
	bool even = true;
	for (double rate : { 15.0, 62.5 }) {
		Soldier man;
		man.Now.Prone = true;
		man.Now.Doing = IA_PRONE;
		man.Stand_At(0.0, 0.0);
		man.Walk_To({ { 256.0, 0.0 }, { 512.0, 0.0 }, { 768.0, 0.0 } });
		man.Run(90);
		Camera camera{ who, rate };
		std::vector<Picture> const film = camera.Film(man.Ticks);
		double least = 1.0;
		double most = 0.0;
		for (size_t i = 2; i < film.size(); ++i) {
			if (film[i].Act != IA_WALK || film[i - 1].Act != IA_WALK || film[i].Ms > 85.0 / rate * 1000.0) continue;
			double const on = SoldierFeet::Part(film[i].Phase - film[i - 1].Phase);
			least = std::min(least, on);
			most = std::max(most, on);
		}
		even = even && most > 0.0 && least > 0.9 * most;
	}
	Check(even, "he crawls evenly, across the cells as well");
}

void Test_Idle(Figure const & who)
{
	double const rate = 62.5;
	Soldier man;
	man.Stand_At(0.0, 0.0);
	int fidgets = 0;
	int turns = 0;
	for (int n = 0; n < 120; ++n) {		// A minute and a half: something every three quarters of a second.
		if (n % 3 == 0) {
			man.Now.Doing = IA_IDLE1;
			man.Run(15);
			man.Now.Doing = IA_READY;
			man.Run(32);
			++fidgets;
		} else {
			man.Now.Facing = Wrap(man.Now.Facing + 1.2);
			man.Run(47);
			++turns;
		}
	}
	Camera camera{ who, rate };
	std::vector<Picture> const film = camera.Film(man.Ticks);
	int drawn = 0;
	int cut = 0;
	double began = 0.0;
	double turned = 0.0;
	int turns_drawn = 0;
	for (size_t i = 1; i < film.size(); ++i) {
		bool const was = film[i - 1].Act == IA_IDLE1;
		bool const is = film[i].Act == IA_IDLE1;
		if (is && !was) {
			++drawn;
			began = film[i].Ms;
		} else if (was && !is) {
			cut += film[i].Ms - began < 960.0;
		}
		bool const turning = std::fabs(Wrap(film[i].Hips - film[i - 1].Hips)) > 0.002;
		if (turning && film[i].Ms - turned > 500.0) ++turns_drawn;
		if (turning) turned = film[i].Ms;
	}
	Check(drawn > 0 && turns_drawn > 0, "standing about he still does something now and then");
	Check(3 * (drawn + turns_drawn) <= fidgets + turns, "at the fast game speed no more than a third of what the simulation has him do");
	Check(cut == 0, "and he does it to the end");
	Check(Slides(film) < 0.1, "stepping round where he turns");
}

void Test_Once_More(Figure const & who)
{
	std::vector<Moment> const ticks = Round_The_Corner();
	Camera once{ who, 62.5 };
	Camera twice{ who, 62.5 };
	double apart = 0.0;
	for (int i = 0; i < 300; ++i) {
		double const ms = i * 1000.0 / PICTURES;
		Picture const a = once.Take(ticks, ms);
		twice.Take(ticks, ms);
		Picture const b = twice.Take(ticks, ms);
		for (int f = 0; f < 2; ++f) apart = std::max(apart, Length(a.Foot(f) - b.Foot(f)));
	}
	Check(apart < 0.02, "drawn twice in a picture he looks as if drawn once");

	Soldier man;
	man.Stand_At(0.0, 0.0);
	man.Run(40);
	man.Stand_At(2000.0, 700.0);
	man.Run(40);
	Camera camera{ who, 62.5 };
	std::vector<Picture> const film = camera.Film(man.Ticks);
	double off = 0.0;
	for (Picture const & p : film) {
		if (p.At.X > 0.0 && p.At.X < 2000.0 * UNIT) continue;
		for (int f = 0; f < 2; ++f) off = std::max(off, Length(p.Foot(f) - p.At));
	}
	Check(off < 4.0, "set down elsewhere his feet are under him at once");
}

void Test_Without_Feet(Figure const & who)
{
	Figure old = who;
	old.Clips.Feet.Valid = false;
	Camera camera{ old, 62.5 };
	std::vector<Moment> const ticks = Round_The_Corner();
	double apart = 0.0;
	for (int i = 0; i < 200; ++i) {
		Picture const p = camera.Take(ticks, i * 1000.0 / PICTURES);
		Mat34 plain[INS_COUNT];
		uint32_t hidden = 0;
		InfantryAnim3D::Build_Skinned_Matrices(camera.Shown.Figure, old.Clips.BindPos, camera.Shown.Flags, float(camera.Look.Hips), 0.0f, 0.0f, 0.0f,
			float(camera.Shown.Recoil), 0.0f, 0.0f, false, plain, hidden, float(camera.Shown.Twist));
		for (int n = 0; n < INS_COUNT; ++n) {
			for (int c = 0; c < 12; ++c) apart = std::max(apart, double(std::fabs(plain[n].M[c] - p.World[n].M[c])));
		}
	}
	Check(apart == 0.0, "a model without feet of its own keeps the pose of its clip");
}

void Test_Elevation(Figure const & who)
{
	// Direct-fire weapons aim geometrically along the line to target, ignoring ballistic DIR_NW (+135 deg) spikes.
	Check(std::fabs(SoldierAct::Aim_Elevation(1024.0, 0.0, false, 2.35619)) < 1.0e-6,
		"direct-fire on level ground aims dead level even if sim BarrelPitch spiked to DIR_NW");
	double const uphill = SoldierAct::Aim_Elevation(512.0, 208.0, false, -0.5);
	Check(uphill > 0.35 && uphill < 0.42, "direct-fire uphill aims smoothly up along the slope");
	double const anti_air = SoldierAct::Aim_Elevation(400.0, 500.0, false, 2.35619);
	Check(anti_air > 0.85 && anti_air <= SoldierAct::ELEVATION_MOST, "direct-fire AA aims up at aircraft without flipping backward");
	double const point_blank = SoldierAct::Aim_Elevation(10.0, -65.0, false, -1.4);
	Check(point_blank > -0.85 && point_blank < -0.70, "point-blank direct-fire clamps horizontal denominator against nose-diving");

	// Arcing weapons honour valid forward pitches and reject backward DIR_NW fallbacks.
	Check(std::fabs(SoldierAct::Aim_Elevation(768.0, 0.0, true, 0.45) - 0.45) < 1.0e-6,
		"arcing weapon keeps valid forward simulation pitch");
	double const lob_fallback = SoldierAct::Aim_Elevation(768.0, 0.0, true, 2.35619);
	Check(lob_fallback > 0.25 && lob_fallback < 0.45, "arcing weapon rejects DIR_NW backward spike with forward lob");

	// SoldierAct::Show clamps elevation on shot snap so decay never stalls against the clamp.
	SoldierAct::Look look;
	SoldierAct::Seen seen;
	seen.Doing = seen.Next = IA_FIRE;
	seen.Target = true;
	seen.Shot = 10;
	seen.ShotAge = 0.0;
	seen.Elevation = 2.35619;
	SoldierAct::Shown out;
	SoldierAct::Show(look, who.Clips, seen, out);
	Check(look.Elevation <= SoldierAct::ELEVATION_MOST + 1.0e-6, "Show clamps look.Elevation on shot snap");
}

}


int main()
{
	Figure const who = Make_Soldier();
	Check(who.Clips.Feet.Valid && who.Clips.Fire.Aims && who.Clips.FireProne.Aims && who.Clips.Lies && who.Clips.Falls && who.Clips.Rises,
		"the clips are understood");
	Test_Way();
	Test_Walk(who);
	Test_Slope(who);
	Test_Turn(who);
	Test_Group();
	Test_Aim(who);
	Test_Elevation(who);
	Test_Down_And_Up(who);
	Test_Crawl(who);
	Test_Idle(who);
	Test_Once_More(who);
	Test_Without_Feet(who);

	std::printf("%d failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
