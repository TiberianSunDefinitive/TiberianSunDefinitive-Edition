/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "infantryanim3d.h"

#include <algorithm>
#include <cmath>

/*
 * The feet of a soldier drawn as a skinned 3D model. His pose comes from his clips; this puts its feet on the map. A foot that is down
 * stays where it is, rolling over its sole as the clip has it, until it is lifted, and the leg bends to reach it; a foot that moves is off
 * the ground. In the walk each foot comes down and leaves where the clip has it do so. Standing, a foot that is not where his pose and his
 * heading want it takes a step, one after the other, so he steps round when he turns and comes to a stop on both feet.
 *
 * Pure presentation: fed by the drawn place and pose, read by nobody but the drawing. Lengths are mesh units, x east, y north, z up, about
 * his draw point; times are seconds, angles radians.
 */
namespace SoldierFeet
{
	using GpuMeshPose::Mat34;

	inline constexpr double PI = 3.14159265358979323846;
	inline constexpr double GONE = 12.0;		// Farther than this between two pictures he has been set down elsewhere, not walked.
	inline constexpr double STRAY = 1.2;		// Standing, a foot this far from where it belongs is set right,
	inline constexpr double ASKEW = 0.19;		// or one turned this far from it.
	inline constexpr double LEAD = 0.87;		// How far the hips turn ahead of a foot on the ground,
	inline constexpr double LEAD_MOST = 1.3;	// and from where on that foot must come after them at once.
	inline constexpr double STRIDE_TURN = 1.75;	// How far one foot is set round from the other.
	inline constexpr double SECOND_AT = 0.85;	// The second foot leaves the ground when the first has done so much of its step.
	inline constexpr double STEP_LEAST = 0.10;	// How long a step on the spot takes,
	inline constexpr double STEP_MOST = 0.13;
	inline constexpr double TURN_LEAST = 0.16;	// A foot in the air has so much of the walk left at least to come round when he turns.
	inline constexpr double LIFT_WALK = 1.0;	// A foot that goes over the ground is raised as high as this walking,
	inline constexpr double LIFT_LIES = 2.0;	// getting down or up,
	inline constexpr double LIFT_MOST = 2.5;	// and at most as high as this stepping on the spot.
	inline constexpr double SETTLE = 0.012;		// Coming down it finds the ground in about this time.
	inline constexpr double SINK_MOST = 1.8;	// How far the hips give way for a foot that cannot be reached otherwise.

	enum { RIGHT, LEFT };
	inline constexpr int THIGH[2] = { GpuMeshPose::INS_THIGH_R, GpuMeshPose::INS_THIGH_L };
	inline constexpr int SHIN[2] = { GpuMeshPose::INS_SHIN_R, GpuMeshPose::INS_SHIN_L };
	inline constexpr int FOOT[2] = { GpuMeshPose::INS_FOOT_R, GpuMeshPose::INS_FOOT_L };

	struct Vec
	{
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
	};

	inline Vec operator+(Vec a, Vec b) { return { a.X + b.X, a.Y + b.Y, a.Z + b.Z }; }
	inline Vec operator-(Vec a, Vec b) { return { a.X - b.X, a.Y - b.Y, a.Z - b.Z }; }
	inline Vec operator*(Vec a, double k) { return { a.X * k, a.Y * k, a.Z * k }; }
	inline double Dot(Vec a, Vec b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
	inline double Length(Vec a) { return std::sqrt(Dot(a, a)); }

	inline double Wrap(double angle) { return std::remainder(angle, 2.0 * PI); }
	inline double Part(double cycles) { return cycles - std::floor(cycles); }

	inline Vec Turned(Vec v, double angle)
	{
		double const c = std::cos(angle);
		double const s = std::sin(angle);
		return { c * v.X - s * v.Y, s * v.X + c * v.Y, v.Z };
	}

	inline Vec Apply(Mat34 const & m, float const (&p)[3])
	{
		float x, y, z;
		m.Transform_Point(p[0], p[1], p[2], x, y, z);
		return { x, y, z };
	}

	// The shortest turn from one direction to another, about a point that goes to another place with it.
	inline Mat34 Swing(Vec from, Vec to, Vec about, Vec place)
	{
		double const a = Length(from);
		double const b = Length(to);
		Mat34 m = Mat34::Identity();
		if (a > 1.0e-9 && b > 1.0e-9) {
			from = from * (1.0 / a);
			to = to * (1.0 / b);
			Vec const v = { from.Y * to.Z - from.Z * to.Y, from.Z * to.X - from.X * to.Z, from.X * to.Y - from.Y * to.X };
			double const c = Dot(from, to);
			double const k = 1.0 / (1.0 + std::max(c, -0.999));
			double const r[9] = {
				v.X * v.X * k + c, v.X * v.Y * k - v.Z, v.X * v.Z * k + v.Y,
				v.Y * v.X * k + v.Z, v.Y * v.Y * k + c, v.Y * v.Z * k - v.X,
				v.Z * v.X * k - v.Y, v.Z * v.Y * k + v.X, v.Z * v.Z * k + c
			};
			for (int row = 0; row < 3; ++row) {
				for (int col = 0; col < 3; ++col) m.M[row * 4 + col] = float(r[row * 3 + col]);
			}
		}
		float x, y, z;
		m.Rotate_Vec(float(about.X), float(about.Y), float(about.Z), x, y, z);
		m.M[3] = float(place.X) - x;
		m.M[7] = float(place.Y) - y;
		m.M[11] = float(place.Z) - z;
		return m;
	}


	// A foot carries him while it is low and goes back under him. False for a clip in which one does not.
	inline bool Measure_Gait(InfantryAnim3D::ClipSet const & clips, int doing, InfantryAnim3D::FootGait & gait)
	{
		InfantryAnim3D::ClipDesc const & clip = clips.Clips[doing];
		int const frames = int(clip.NumFrames);
		if (frames < 8 || (clip.Flags & InfantryAnim3D::CLIP_LOOPING) == 0u) return false;
		for (int f = 0; f < 2; ++f) {
			std::vector<double> x(static_cast<size_t>(frames));
			std::vector<double> z(static_cast<size_t>(frames));
			double lowest = 1.0e9;
			for (int k = 0; k < frames; ++k) {
				InfantryAnim3D::Pose const & pose = clips.Frames[clip.FirstFrame + k];
				if (((pose.HideMask >> FOOT[f]) & 1u) != 0u) return false;
				Mat34 const node = InfantryAnim3D::Quat_To_Mat34(pose.Nodes[FOOT[f]].Q, pose.Nodes[FOOT[f]].T);
				auto const at = [&](float const (&point)[3]) {
					float const (&bind)[3] = clips.BindPos[FOOT[f]];
					float const rel[3] = { point[0] - bind[0], point[1] - bind[1], point[2] - bind[2] };
					return Apply(node, rel);
				};
				double least = 1.0e9;
				for (float const (&rim)[3] : clips.Feet.Rim[f]) least = std::min(least, at(rim).Z);
				x[size_t(k)] = at(clips.Feet.Mid[f]).X;
				z[size_t(k)] = least;
				lowest = std::min(lowest, least);
			}
			auto const carries = [&](int k) {
				int const at = ((k % frames) + frames) % frames;
				return x[size_t((at + 1) % frames)] < x[size_t((at + frames - 1) % frames)] && z[size_t(at)] < lowest + 0.9;
			};
			int best = 0;
			int first = 0;
			for (int k = 0; k < frames; ++k) {
				if (!carries(k) || carries(k - 1)) continue;
				int run = 1;
				while (run < frames && carries(k + run)) ++run;
				if (run > best) {
					best = run;
					first = k;
				}
			}
			if (best < 3 || best > frames * 4 / 5) return false;
			gait.Touch[f] = float(first) / float(frames);
			gait.Duty[f] = float(best - 1) / float(frames);
		}
		return true;
	}

	/*
	 * What a model's feet are, from its mesh and the clips it walks by. vertex(i, bone, position) gives each vertex, the bone that carries
	 * most of it and its place in the bind pose. False, and the feet stay as the clips have them, for a model without feet of its own.
	 */
	template <class Vertices>
	inline bool Measure(InfantryAnim3D::ClipSet & clips, size_t count, Vertices const & vertex)
	{
		InfantryAnim3D::FootShape & feet = clips.Feet;
		feet = InfantryAnim3D::FootShape();
		if (!clips.IsSkinned) return false;

		for (int f = 0; f < 2; ++f) {
			int bone = -1;
			float at[3] = {};
			double low = 1.0e9;
			for (size_t i = 0; i < count; ++i) {
				vertex(i, bone, at);
				if (bone == FOOT[f]) low = std::min(low, double(at[2]));
			}
			double mid[2] = {};
			int found = 0;
			double sole = low + 0.35;
			for (; found < 3 && sole < low + 1.5; sole += 0.35) {
				found = 0;
				mid[0] = mid[1] = 0.0;
				for (size_t i = 0; i < count; ++i) {
					vertex(i, bone, at);
					if (bone != FOOT[f] || at[2] >= sole) continue;
					mid[0] += at[0];
					mid[1] += at[1];
					++found;
				}
			}
			if (found < 3) return false;
			feet.Mid[f][0] = float(mid[0] / found);
			feet.Mid[f][1] = float(mid[1] / found);
			feet.Mid[f][2] = float(low);
			// The points a foot rests on that is tilted one way or the other: a toe is a little off the ground while he stands.
			double far_out[InfantryAnim3D::SOLE_POINTS];
			std::fill(std::begin(far_out), std::end(far_out), -1.0e9);
			for (size_t i = 0; i < count; ++i) {
				vertex(i, bone, at);
				if (bone != FOOT[f]) continue;
				for (int p = 0; p < InfantryAnim3D::SOLE_POINTS; ++p) {
					double const angle = p * 2.0 * PI / InfantryAnim3D::SOLE_POINTS;
					double const out = 0.5 * ((at[0] - feet.Mid[f][0]) * std::cos(angle) + (at[1] - feet.Mid[f][1]) * std::sin(angle)) - 0.866 * at[2];
					if (out > far_out[p]) {
						far_out[p] = out;
						std::copy(at, at + 3, feet.Rim[f][p]);
					}
				}
			}
		}
		feet.Valid = Measure_Gait(clips, GpuMeshPose::IA_WALK, feet.Walk);
		if (!Measure_Gait(clips, GpuMeshPose::IA_CRAWL, feet.Crawl)) feet.Crawl = feet.Walk;
		return feet.Valid;
	}


	// Each half of the cycle starts on the opposite foot, including the time both soles are down.
	inline double Walk_Start(InfantryAnim3D::FootGait const & gait, double place)
	{
		return Part(gait.Touch[RIGHT] + place);
	}


	enum class Way
	{
		OFF,		// The feet are where the clip has them.
		WALKS,
		STANDS,
		LIES		// On his way down or up.
	};

	// One picture of him.
	struct Ask
	{
		Way How = Way::OFF;
		double Dt = 0.0;				// Since the last picture.
		double X = 0.0;					// Where he is drawn on the map,
		double Y = 0.0;
		double EndX = 0.0;				// and where he comes to stand.
		double EndY = 0.0;
		double Yaw = 0.0;				// Which way his hips are drawn,
		double EndYaw = 0.0;			// and which way they will.
		double Phase = 0.0;				// Of the clip he walks by,
		double Cycles = 0.0;			// how often he has gone through it on this way,
		double Stride = 1.0;			// Forward reach relative to the clip, reciprocal of cadence.
		InfantryAnim3D::FootGait const * Gait = nullptr;	// and when his feet carry him in it.
		double Share = 1.0;				// Lying down or getting up: how much of this he is given, 0 when he lies.
		bool Level = true;				// Nothing round him is higher or lower than he stands.
		InfantryAnim3D::Pose const * Pose = nullptr;	// The pose he is on his way to; the matrices may still blend into it.
	};

	struct Foot
	{
		enum State { DOWN, STEPS, SWINGS };
		State Now = DOWN;
		int Pivot = 0;					// Down: the point of the sole it stands on,
		double X = 0.0;					// where on the map that is,
		double Y = 0.0;
		double Dir = 0.0;				// and which way the foot points.
		double Settles = 0.0;			// How high it still is above the ground.
		double Land = 0.0;				// Swinging: the cycle it comes down in,
		double Span = 0.0;				// how many cycles it is in the air; stepping: how many seconds.
		double OffX = 0.0;				// How far from the clip's foot it was lifted,
		double OffY = 0.0;
		double Turn = 0.0;
		double Rise = 0.0;				// and how much higher.
		double Up = 0.0;				// How high it is raised on its way.
		double Gone = 0.0;				// Stepping: the share of the step done,
		double From = 0.0;				// the heading of the hips it belonged to,
		double Round = 0.0;				// and how far it goes round to the next.
		double High = 0.0;
		double PoseX = 0.0;				// Where the pose he stands in had it in the last picture.
		double PoseY = 0.0;
		double SlopeX = 0.0;			// The ground's rise under it.
		double SlopeY = 0.0;
		double DrawnX = 0.0;			// The middle of its sole on the map as last drawn, which way it pointed and how high it was.
		double DrawnY = 0.0;
		double DrawnDir = 0.0;
		double DrawnUp = 0.0;
	};

	struct Feet
	{
		bool Has = false;
		Way How = Way::OFF;
		Foot Of[2];
		double X = 0.0;
		double Y = 0.0;
		double Yaw = 0.0;
		double Cycles = 0.0;			// Walked in all,
		double Seen = 0.0;				// and Ask::Cycles as they were.
		double Sink = 0.0;
	};


	// Where a pose has the middle of a sole, about his middle and his heading, and which way the foot points.
	struct Print
	{
		Vec Mid;
		double Dir = 0.0;
	};

	inline Print Print_Of(InfantryAnim3D::ClipSet const & clips, InfantryAnim3D::Pose const & pose, int f)
	{
		int const n = FOOT[f];
		Mat34 const node = Multiply(Mat34::RotZ(pose.YawDeltaRad), InfantryAnim3D::Quat_To_Mat34(pose.Nodes[n].Q, pose.Nodes[n].T));
		float const rel[3] = { clips.Feet.Mid[f][0] - clips.BindPos[n][0], clips.Feet.Mid[f][1] - clips.BindPos[n][1], clips.Feet.Mid[f][2] - clips.BindPos[n][2] };
		return { Apply(node, rel), std::atan2(double(node.M[4]), double(node.M[0])) };
	}


	/*
	 * How far his hips turn this picture, from last to yaw: not far ahead of a foot that is down, so that he steps round instead of turning
	 * on it. pose is the one he is on his way to.
	 */
	inline double Lead(Feet const & feet, InfantryAnim3D::ClipSet const & clips, InfantryAnim3D::Pose const & pose, double last, double yaw)
	{
		if (!feet.Has || !clips.Feet.Valid) return yaw;
		for (int round = 0; round < 2; ++round) {
			for (int f = 0; f < 2; ++f) {
				if (feet.Of[f].Now != Foot::DOWN) continue;
				double const own = feet.Of[f].Dir - Print_Of(clips, pose, f).Dir;
				double const ahead = Wrap(yaw - own);
				double const most = std::max(LEAD, std::fabs(Wrap(last - own)));
				if (std::fabs(ahead) > most) yaw -= ahead - std::copysign(most, ahead);
			}
		}
		return yaw;
	}


	// The foot as the pose has it, about his draw point.
	struct Posed
	{
		Mat34 Node;
		Vec Rim[InfantryAnim3D::SOLE_POINTS];
		Vec Mid;
		double Dir = 0.0;
		double Low = 0.0;
		int At = 0;
	};

	// How the drawn foot differs from it: turned about a point, moved, and with its sole so high above the ground.
	struct Moved
	{
		Vec About;
		double X = 0.0;
		double Y = 0.0;
		double Turn = 0.0;
		double Up = 0.0;
	};

	inline Vec Drawn(Moved const & to, Vec point)
	{
		Vec const v = to.About + Turned(point - to.About, to.Turn);
		return { v.X + to.X, v.Y + to.Y, v.Z };
	}

	inline Moved Held(Foot const & foot, Posed const & posed, Ask const & ask)
	{
		Moved to;
		to.About = posed.Rim[foot.Pivot];
		to.X = foot.X - ask.X - to.About.X;
		to.Y = foot.Y - ask.Y - to.About.Y;
		to.Turn = Wrap(foot.Dir - posed.Dir);
		to.Up = foot.Settles;
		return to;
	}

	inline void Set_Down(Foot & foot, Posed const & posed, Ask const & ask, Moved const & to)
	{
		Vec const at = Drawn(to, posed.Rim[posed.At]);
		foot.Now = Foot::DOWN;
		foot.Pivot = posed.At;
		foot.X = ask.X + at.X;
		foot.Y = ask.Y + at.Y;
		foot.Dir = posed.Dir + to.Turn;
		foot.Settles = to.Up;
	}

	// Lifted to come down again in so many cycles of the walk.
	inline void Swing_Off(Foot & foot, Posed const & posed, Ask const & ask, double cycles, double span)
	{
		if (foot.Now != Foot::SWINGS) foot.Up = 0.0;
		foot.Now = Foot::SWINGS;
		foot.OffX = foot.DrawnX - ask.X - posed.Mid.X;
		foot.OffY = foot.DrawnY - ask.Y - posed.Mid.Y;
		foot.Turn = Wrap(foot.DrawnDir - posed.Dir);
		foot.Rise = foot.DrawnUp - posed.Low;
		foot.High = 0.0;
		foot.Span = std::max(span, 1.0e-3);
		foot.Land = cycles + foot.Span;
	}

	// How high a foot in the air is held at least, by how fast it goes over the ground.
	inline double Raise(Foot & foot, Posed const & posed, Ask const & ask, Moved const & to, double most)
	{
		if (ask.Dt > 0.0) {
			double const way = std::hypot(ask.X + posed.Mid.X + to.X - foot.DrawnX, ask.Y + posed.Mid.Y + to.Y - foot.DrawnY);
			foot.Up += (std::min(0.03 * way / ask.Dt, most) - foot.Up) * (1.0 - std::exp(-ask.Dt / 0.01));
		}
		return foot.Up;
	}

	inline void Step_Off(Foot & foot, Print const & print, Ask const & ask, double to, bool aloft)
	{
		Vec const off = Turned({ foot.DrawnX - ask.EndX, foot.DrawnY - ask.EndY, 0.0 }, print.Dir - foot.DrawnDir) - print.Mid;
		foot.Now = Foot::STEPS;
		foot.Gone = 0.0;
		foot.From = ask.Yaw + Wrap(foot.DrawnDir - print.Dir - ask.Yaw);
		foot.Round = to - foot.From;
		foot.OffX = off.X;
		foot.OffY = off.Y;
		foot.Up = foot.DrawnUp;
		double const way = std::hypot(off.X, off.Y) + std::fabs(foot.Round) * std::hypot(print.Mid.X, print.Mid.Y);
		foot.Span = aloft ? STEP_LEAST : std::clamp(STEP_LEAST + 0.004 * way, STEP_LEAST, STEP_MOST);
		foot.High = std::max(std::min(0.9 + 0.15 * way, LIFT_MOST) - foot.Up, 0.0);
	}

	inline Moved Stepped(Foot const & foot, Print const & print, Posed const & posed, Ask const & ask)
	{
		double const t = std::min(foot.Gone, 1.0);
		double const left = (1.0 - t) * (1.0 - t);
		double const heading = foot.From + foot.Round * (1.0 - left);
		Vec const place = Turned({ print.Mid.X + foot.OffX * left, print.Mid.Y + foot.OffY * left, 0.0 }, heading);
		Moved to;
		to.About = posed.Mid;
		to.X = ask.EndX - ask.X + place.X - posed.Mid.X;
		to.Y = ask.EndY - ask.Y + place.Y - posed.Mid.Y;
		to.Turn = Wrap(heading + print.Dir - posed.Dir);
		to.Up = foot.High * std::sin(PI * std::pow(t, 0.75)) + foot.Up * left;
		return to;
	}

	// The leg of a foot that is not where the pose has it, bent anew between the hip and the ankle, and the foot itself.
	inline void Bend_Leg(InfantryAnim3D::ClipSet const & clips, int f, Mat34 const & foot, double turn, double sink, Mat34 * world)
	{
		Vec const hip = Apply(world[THIGH[f]], clips.BindPos[THIGH[f]]);
		Vec const knee = Apply(world[SHIN[f]], clips.BindPos[SHIN[f]]);
		Vec const ankle = Apply(world[FOOT[f]], clips.BindPos[FOOT[f]]);
		Vec const top = { hip.X, hip.Y, hip.Z - sink };
		Vec goal = Apply(foot, clips.BindPos[FOOT[f]]);
		double const upper = Length(knee - hip);
		double const lower = Length(ankle - knee);
		double const reach = (upper + lower) * 0.9995;
		Vec const asked = goal;
		double far_off = Length(goal - top);
		if (far_off > reach) {
			goal = top + (goal - top) * (reach / far_off);
			far_off = reach;
		}
		far_off = std::max(far_off, std::fabs(upper - lower) + 1.0e-3);
		Vec const along = (goal - top) * (1.0 / std::max(Length(goal - top), 1.0e-6));
		// The knee points between the hips and the foot, or ahead with a foot turned right round; a leg that was straight bends ahead.
		double const aside = 0.5 * std::sin(turn);
		Vec const ahead = Turned({ double(foot.M[0]), double(foot.M[4]), 0.0 }, aside - turn);
		Vec const old = (ankle - hip) * (1.0 / std::max(Length(ankle - hip), 1.0e-6));
		Vec bend = (knee - hip) - old * Dot(knee - hip, old);
		double const bent = Length(bend);
		bend = Turned(bend, aside) + ahead * (0.2 * std::max(1.0 - bent, 0.0));
		bend = bend - along * Dot(bend, along);
		double const width = Length(bend);
		bend = (width > 1.0e-6) ? bend * (1.0 / width) : ahead;
		double const down = (upper * upper - lower * lower + far_off * far_off) / (2.0 * far_off);
		Vec const joint = top + along * down + bend * std::sqrt(std::max(upper * upper - down * down, 0.0));
		world[THIGH[f]] = Multiply(Swing(knee - hip, joint - top, hip, top), world[THIGH[f]]);
		world[SHIN[f]] = Multiply(Swing(ankle - knee, goal - joint, knee, joint), world[SHIN[f]]);
		world[FOOT[f]] = foot;
		world[FOOT[f]].M[3] += float(goal.X - asked.X);
		world[FOOT[f]].M[7] += float(goal.Y - asked.Y);
		world[FOOT[f]].M[11] += float(goal.Z - asked.Z);
	}


	/*
	 * Puts the feet of a posed soldier where they belong in this picture, and his hips a little lower where a leg would be too short. world
	 * is what Build_Skinned_Matrices made of the pose. ground(x, y) is the height of the ground at a place of the map against where he
	 * stands; it is asked only where he does not stand on level ground.
	 */
	template <class Ground>
	inline void Place(Feet & feet, InfantryAnim3D::ClipSet const & clips, Ask const & ask, Ground const & ground, Mat34 * world)
	{
		if (ask.How == Way::OFF || !clips.Feet.Valid || ask.Pose == nullptr) {
			feet.Has = false;
			feet.Sink = 0.0;		// It also lowers the end of the barrel (SoldierAct::Barrel_End).
			return;
		}
		InfantryAnim3D::FootShape const & shape = clips.Feet;
		Posed posed[2];
		for (int f = 0; f < 2; ++f) {
			Posed & p = posed[f];
			p.Node = world[FOOT[f]];
			p.Mid = Apply(p.Node, shape.Mid[f]);
			p.Dir = std::atan2(double(p.Node.M[4]), double(p.Node.M[0]));
			for (int i = 0; i < InfantryAnim3D::SOLE_POINTS; ++i) {
				p.Rim[i] = Apply(p.Node, shape.Rim[f][i]);
				if (p.Rim[i].Z < p.Rim[p.At].Z) p.At = i;
			}
			p.Low = p.Rim[p.At].Z;
		}

		bool const fresh = !feet.Has || std::hypot(ask.X - feet.X, ask.Y - feet.Y) > GONE;
		if (fresh) {
			feet = Feet();
			feet.Has = true;
			feet.How = ask.How;
			feet.Yaw = ask.Yaw;
			feet.Seen = ask.Cycles;
			for (int f = 0; f < 2; ++f) {
				Moved as_posed;
				as_posed.About = posed[f].Mid;
				Set_Down(feet.Of[f], posed[f], ask, as_posed);
				feet.Of[f].DrawnX = ask.X + posed[f].Mid.X;
				feet.Of[f].DrawnY = ask.Y + posed[f].Mid.Y;
				feet.Of[f].DrawnDir = posed[f].Dir;
				feet.Of[f].DrawnUp = std::max(posed[f].Low, 0.0);
			}
		}
		double const on = std::clamp(ask.Cycles - (ask.Cycles < feet.Seen ? 0.0 : feet.Seen), 0.0, 0.5);		// Fewer than before: he set off anew.
		feet.Seen = ask.Cycles;
		feet.Cycles += on;
		bool const changed = feet.How != ask.How;
		bool const turns = std::fabs(Wrap(ask.Yaw - feet.Yaw)) > 0.1;
		feet.How = ask.How;
		feet.Yaw = ask.Yaw;

		Moved to[2];
		bool lands[2] = {};
		double const settle = std::exp(-ask.Dt / SETTLE);
		for (int f = 0; f < 2; ++f) {
			Foot & foot = feet.Of[f];
			if (foot.Now != Foot::DOWN) continue;
			Posed const & p = posed[f];
			foot.Settles *= settle;
			if (p.Rim[foot.Pivot].Z > p.Low + 0.08) {
				// It rolls onto the next point of its sole, which is where the turn about the last has brought it.
				Vec const next = Drawn(Held(foot, p, ask), p.Rim[p.At]);
				foot.X = ask.X + next.X;
				foot.Y = ask.Y + next.Y;
				foot.Pivot = p.At;
			}
			to[f] = Held(foot, p, ask);
			Vec const mid = Drawn(to[f], p.Mid);
			foot.DrawnX = ask.X + mid.X;
			foot.DrawnY = ask.Y + mid.Y;
			foot.DrawnDir = foot.Dir;
			foot.DrawnUp = foot.Settles;
		}
		// How far beyond its leg a foot is that stays where it is.
		auto const strain = [&](int f) {
			Vec const hip = Apply(world[THIGH[f]], clips.BindPos[THIGH[f]]);
			Vec const knee = Apply(world[SHIN[f]], clips.BindPos[SHIN[f]]);
			Vec const ankle = Apply(world[FOOT[f]], clips.BindPos[FOOT[f]]);
			Vec const goal = Drawn(to[f], ankle);
			double const reach = Length(knee - hip) + Length(ankle - knee);
			double const rise = reach * reach - (goal.X - hip.X) * (goal.X - hip.X) - (goal.Y - hip.Y) * (goal.Y - hip.Y);
			return hip.Z - (ankle.Z - posed[f].Low) - (rise > 0.0 ? std::sqrt(rise) : 0.0);
		};

		if (ask.How == Way::WALKS) {
			InfantryAnim3D::FootGait const & gait = ask.Gait != nullptr ? *ask.Gait : shape.Walk;
			double const forward_x = std::cos(ask.Yaw);
			double const forward_y = std::sin(ask.Yaw);
			bool swinging[2] = {};
			for (int f = 0; f < 2; ++f) {
				Foot const & foot = feet.Of[f];
				swinging[f] = foot.Now == Foot::SWINGS && (foot.Land - feet.Cycles) > 0.0;
			}
			for (int f = 0; f < 2; ++f) {
				Foot & foot = feet.Of[f];
				double const since = Part(ask.Phase - gait.Touch[f]);
				double const other_since = Part(ask.Phase - gait.Touch[1 - f]);
				bool const carries = since < gait.Duty[f];
				// Lifted out of turn it comes down again within its time on the ground, if there is enough left.
				double const soon = carries && gait.Duty[f] - since > 1.5 * TURN_LEAST ? TURN_LEAST : 1.0 - since;
				if (changed && since > other_since) {
					// Give the trailing foot a first step, capped before the stance foot's toe-off so one foot stays planted.
					double const other_carry = gait.Duty[1 - f] - other_since;
					double const limit = other_carry - 1.0e-5;
					if (limit > 1.0e-4) {
						double const remain = 1.0 - since;
						double const span = std::min(std::max(remain, TURN_LEAST), limit);
						Swing_Off(foot, posed[f], ask, feet.Cycles - on, span + on);
						foot.High = LIFT_WALK * std::min(span / TURN_LEAST, 1.0);
						swinging[f] = (foot.Land - feet.Cycles) > 0.0;
					} else if (foot.Now != Foot::DOWN) {
						Swing_Off(foot, posed[f], ask, feet.Cycles - on, soon + on);
						swinging[f] = (foot.Land - feet.Cycles) > 0.0;
					}
				} else if (foot.Now == Foot::DOWN) {
					bool const imminent_touch = (1.0 - since) < TURN_LEAST;
					bool const other_landing = swinging[1 - f] && (feet.Of[1 - f].Land - feet.Cycles <= std::max(on, 0.06) + 1.0e-4);
					if ((!carries && !(swinging[1 - f] && (imminent_touch || other_landing)))
						|| std::fabs(to[f].Turn) > LEAD_MOST || strain(f) > SINK_MOST) {
						Swing_Off(foot, posed[f], ask, feet.Cycles - on, soon + on);
						if (changed && !swinging[1 - f]) foot.High = LIFT_WALK;
						swinging[f] = (foot.Land - feet.Cycles) > 0.0;
					}
				} else if (changed || foot.Now == Foot::STEPS) {
					Swing_Off(foot, posed[f], ask, feet.Cycles - on, soon + on);
					swinging[f] = (foot.Land - feet.Cycles) > 0.0;
				} else if (turns) {
					// It is not swept round with his hips, but goes from where it is to where it belongs now.
					Swing_Off(foot, posed[f], ask, feet.Cycles - on, std::max(foot.Land - feet.Cycles, TURN_LEAST) + on);
					swinging[f] = (foot.Land - feet.Cycles) > 0.0;
				}
				if (foot.Now != Foot::SWINGS) continue;
				double const left = std::clamp((foot.Land - feet.Cycles) / foot.Span, 0.0, 1.0);
				to[f].About = posed[f].Mid;
				// Reach the new print during swing only. A planted sole stays on its map pivot.
				double const ahead = posed[f].Mid.X * forward_x + posed[f].Mid.Y * forward_y;
				double const extra = (ask.Stride - 1.0) * ahead * (1.0 - left * left);
				to[f].X = foot.OffX * left * left + extra * forward_x;
				to[f].Y = foot.OffY * left * left + extra * forward_y;
				to[f].Turn = foot.Turn * left * left;
				to[f].Up = std::max(posed[f].Low + foot.Rise * left * left, Raise(foot, posed[f], ask, to[f], LIFT_WALK));
				to[f].Up = std::max(to[f].Up, foot.High * 4.0 * left * (1.0 - left));
				lands[f] = left <= 0.0;
				if (lands[f] && foot.DrawnUp < 0.6) {
					// It was all but down in the last picture, and there it stands.
					to[f].X = foot.DrawnX - ask.X - posed[f].Mid.X;
					to[f].Y = foot.DrawnY - ask.Y - posed[f].Mid.Y;
					to[f].Turn = Wrap(foot.DrawnDir - posed[f].Dir);
				}
			}
		} else if (ask.How == Way::STANDS) {
			Print print[2];
			double heading[2];
			for (int f = 0; f < 2; ++f) {
				Foot const & foot = feet.Of[f];
				print[f] = Print_Of(clips, *ask.Pose, f);
				heading[f] = ask.Yaw + Wrap(((foot.Now == Foot::STEPS) ? foot.From + foot.Round : foot.DrawnDir - print[f].Dir) - ask.Yaw);
			}
			double const round = Wrap(ask.EndYaw - ask.Yaw);
			double wrong[2];		// 1 and more: it is to be set right.
			double goal[2];
			bool must[2];
			for (int f = 0; f < 2; ++f) {
				Foot const & foot = feet.Of[f];
				goal[f] = std::clamp(ask.Yaw + round, heading[1 - f] - STRIDE_TURN, heading[1 - f] + STRIDE_TURN);
				Vec const place = Turned(print[f].Mid, goal[f]);
				double const off = std::hypot(ask.EndX + place.X - foot.DrawnX, ask.EndY + place.Y - foot.DrawnY);
				wrong[f] = std::max(off / STRAY, std::fabs(goal[f] - heading[f]) / ASKEW);
				must[f] = foot.Now == Foot::DOWN && (std::fabs(heading[f] - ask.Yaw) > LEAD_MOST || strain(f) > SINK_MOST);
			}
			for (int f = 0; f < 2; ++f) {
				Foot & foot = feet.Of[f];
				bool const same = std::hypot(print[f].Mid.X - foot.PoseX, print[f].Mid.Y - foot.PoseY) < 0.5;
				foot.PoseX = print[f].Mid.X;
				foot.PoseY = print[f].Mid.Y;
				// He stands another way all at once: the step goes on to there from where the foot is.
				if (foot.Now == Foot::STEPS && !same) Step_Off(foot, print[f], ask, goal[f], true);
				if (foot.Now != Foot::SWINGS) continue;
				// One that was in the air for another reason comes down where he stands.
				if (wrong[f] > 1.0 || foot.DrawnUp > 0.3) {
					Step_Off(foot, print[f], ask, goal[f], true);
					continue;
				}
				to[f].About = posed[f].Mid;
				to[f].X = foot.DrawnX - ask.X - posed[f].Mid.X;
				to[f].Y = foot.DrawnY - ask.Y - posed[f].Mid.Y;
				to[f].Turn = Wrap(foot.DrawnDir - posed[f].Dir);
				to[f].Up = foot.DrawnUp;
				Set_Down(foot, posed[f], ask, to[f]);
			}
			// Turning he sets off with the foot on the side he turns to.
			int first = wrong[LEFT] > wrong[RIGHT] ? LEFT : RIGHT;
			if (std::fabs(round) > 0.35 && wrong[LEFT] > 1.0 && wrong[RIGHT] > 1.0) first = round > 0.0 ? LEFT : RIGHT;
			for (int n = 0; n < 2; ++n) {
				int const f = n == 0 ? first : 1 - first;
				Foot const & other = feet.Of[1 - f];
				if (feet.Of[f].Now != Foot::DOWN || wrong[f] <= 1.0) continue;
				if (must[f] || other.Now == Foot::DOWN || other.Gone >= SECOND_AT) Step_Off(feet.Of[f], print[f], ask, goal[f], false);
			}
			for (int f = 0; f < 2; ++f) {
				Foot & foot = feet.Of[f];
				if (foot.Now != Foot::STEPS) {
					// A clip that raises a foot of its own accord keeps it raised.
					to[f].Up += posed[f].Low * std::clamp((posed[f].Low - 0.8) / 0.8, 0.0, 1.0);
					continue;
				}
				foot.Gone += ask.Dt / foot.Span;
				to[f] = Stepped(foot, print[f], posed[f], ask);
				lands[f] = foot.Gone >= 1.0;
			}
		} else {
			// The feet go with the clip, off the ground as long as they go anywhere.
			for (int f = 0; f < 2; ++f) {
				Foot & foot = feet.Of[f];
				if (foot.Now != Foot::SWINGS || changed) Swing_Off(foot, posed[f], ask, 0.0, 1.0);
				double const keep = std::exp(-ask.Dt / 0.04);
				foot.OffX *= keep;
				foot.OffY *= keep;
				foot.Turn *= keep;
				foot.Rise *= keep;
				to[f].About = posed[f].Mid;
				to[f].X = foot.OffX * ask.Share;
				to[f].Y = foot.OffY * ask.Share;
				to[f].Turn = foot.Turn * ask.Share;
				to[f].Up = posed[f].Low + ask.Share * std::max(foot.Rise, Raise(foot, posed[f], ask, to[f], LIFT_LIES) - posed[f].Low);
			}
		}

		Mat34 node[2];
		double sink = 0.0;
		for (int f = 0; f < 2; ++f) {
			Foot & foot = feet.Of[f];
			Posed const & p = posed[f];
			Vec const mid = Drawn(to[f], p.Mid);
			if (lands[f]) {
				Set_Down(foot, p, ask, to[f]);
			}
			foot.DrawnX = ask.X + mid.X;
			foot.DrawnY = ask.Y + mid.Y;
			foot.DrawnDir = p.Dir + to[f].Turn;
			foot.DrawnUp = to[f].Up;

			Vec const at = { to[f].About.X + to[f].X, to[f].About.Y + to[f].Y, 0.0 };
			node[f] = Multiply(Mat34::Translation(float(at.X), float(at.Y), float(to[f].Up - p.Low)),
				Multiply(Mat34::RotZ(float(to[f].Turn)), Multiply(Mat34::Translation(float(-to[f].About.X), float(-to[f].About.Y), 0.0f), p.Node)));
			if (!ask.Level && ask.How != Way::LIES) {
				double const x = ask.X + at.X;
				double const y = ask.Y + at.Y;
				double const height = ground(x, y);
				double const slope_x = 0.25 * (ground(x + 2.0, y) - ground(x - 2.0, y));
				double const slope_y = 0.25 * (ground(x, y + 2.0) - ground(x, y - 2.0));
				double const take = fresh ? 1.0 : 1.0 - std::exp(-ask.Dt / 0.03);
				foot.SlopeX += (slope_x - foot.SlopeX) * take;
				foot.SlopeY += (slope_y - foot.SlopeY) * take;
				node[f] = Multiply(Swing({ 0.0, 0.0, 1.0 }, { -foot.SlopeX, -foot.SlopeY, 1.0 }, at, { at.X, at.Y, height }), node[f]);
			} else {
				foot.SlopeX = 0.0;
				foot.SlopeY = 0.0;
			}
			if (foot.Now != Foot::DOWN || ask.How == Way::LIES) continue;
			Vec const hip = Apply(world[THIGH[f]], clips.BindPos[THIGH[f]]);
			Vec const knee = Apply(world[SHIN[f]], clips.BindPos[SHIN[f]]);
			Vec const ankle = Apply(world[FOOT[f]], clips.BindPos[FOOT[f]]);
			Vec const goal = Apply(node[f], clips.BindPos[FOOT[f]]);
			double const reach = (Length(knee - hip) + Length(ankle - knee)) * 0.999;
			double const rise = reach * reach - (goal.X - hip.X) * (goal.X - hip.X) - (goal.Y - hip.Y) * (goal.Y - hip.Y);
			sink = std::max(sink, hip.Z - goal.Z - (rise > 0.0 ? std::sqrt(rise) : 0.0));
		}
		sink = std::min(sink, SINK_MOST);
		feet.Sink += (sink - feet.Sink) * (fresh ? 1.0 : 1.0 - std::exp(-ask.Dt / (sink > feet.Sink ? 0.015 : 0.06)));
		if (feet.Sink < 1.0e-3) feet.Sink = 0.0;

		for (int f = 0; f < 2; ++f) Bend_Leg(clips, f, node[f], to[f].Turn, feet.Sink, world);
		if (feet.Sink > 0.0) {
			for (int n = 0; n < GpuMeshPose::INS_COUNT; ++n) {
				bool const leg = n == THIGH[0] || n == SHIN[0] || n == FOOT[0] || n == THIGH[1] || n == SHIN[1] || n == FOOT[1];
				if (!leg) world[n].M[11] -= float(feet.Sink);
			}
		}
		feet.X = ask.X;
		feet.Y = ask.Y;
	}
}
