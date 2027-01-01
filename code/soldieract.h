/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "soldierfeet.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

/*
 * What a soldier drawn as a 3D model is seen doing. The simulation says what he does tick by tick; this makes one picture of it, in real
 * time where the ticks would have it over in a blink: he gets down and up, kicks back from a shot and fidgets at one pace at every game
 * speed, and his weapon is on the target when the shot leaves it.
 *
 * Pure presentation: fed by the simulation, read by nobody but the drawing. Times are seconds, angles radians from east to north.
 */
namespace SoldierAct
{
	using namespace GpuMeshPose;
	using InfantryAnim3D::ClipDesc;
	using InfantryAnim3D::ClipSet;
	using InfantryAnim3D::FireShape;
	using InfantryAnim3D::InfantryGaitProfile;
	using InfantryAnim3D::NodePose;
	using InfantryAnim3D::Pose;
	using SoldierFeet::Part;
	using SoldierFeet::Vec;
	using SoldierFeet::Wrap;

	inline constexpr double BEATS = 15.0;			// Pictures of the original a second, by which the length of a clip is given.
	inline constexpr double DOWN_TIME = 0.20;		// Getting down takes so long,
	inline constexpr double UP_TIME = 0.30;			// getting up
	inline constexpr double HURRIED = 0.06;			// and getting down when he shoots already.
	inline constexpr double TARGET_KEPT = 0.5;		// So long after he has lost his target he lowers the weapon.
	inline constexpr double RECOIL_TIME = 0.12;		// How long the weapon jumps back in his hands,
	inline constexpr double FLAME_TIME = 0.07;		// and its flame burns.
	inline constexpr double FIDGET_EVERY = 8.0;		// Standing about he does something no more often than this.
	inline constexpr double TWIST_MOST = 1.3;		// How far his upper body turns beyond his hips standing,
	inline constexpr double TWIST_LYING = 0.78;		// lying,
	inline constexpr double TWIST_EASY = 0.7;		// and when he only looks where he goes.
	inline constexpr double LEGS_LYING = 14.0;		// Lying his legs come round at this rate.
	inline constexpr double ELEVATION_MOST = 1.1;	// Matches InfantryAnim3D::Build_*_Matrices aim clamp (~63 deg).

	/*
	 * How high a 3D soldier tilts his upper body to aim at a target. Direct-fire weapons aim geometrically along
	 * the line to the target (never using the ballistic mortar arc or its DIR_NW failure fallback); arcing weapons
	 * follow the simulation pitch when it points forward and fall back to a modest forward lob otherwise.
	 */
	inline double Aim_Elevation(double dx, double dz, bool arcing, double sim_pitch)
	{
		double const geom = std::atan2(dz, std::max(dx, 64.0));
		if (!arcing) {
			return std::clamp(geom, -ELEVATION_MOST, ELEVATION_MOST);
		}
		if (std::isfinite(sim_pitch) && std::fabs(sim_pitch) <= 1.35) {
			return std::clamp(sim_pitch, -ELEVATION_MOST, ELEVATION_MOST);
		}
		return std::clamp(geom + 0.35, -ELEVATION_MOST, ELEVATION_MOST);
	}

	// What the simulation says of him for one picture.
	struct Seen
	{
		double Dt = 0.0;				// Since he was last drawn.
		int Doing = IA_READY;			// What he does in the tick shown,
		int Next = IA_READY;			// and in the one after it, which the picture is on its way to.
		double Stage = 0.0;				// How many pictures he is into it,
		int Count = 1;					// of how many.
		double Walked = 0.0;			// How often he has gone through the walk since he set off,
		double Crawled = 0.0;			// and through the crawl, which goes faster.
		InfantryGaitProfile Gait;
		double Place = 0.0;				// His own place in the cycle, 0 .. 1. Below 0 he begins where the clip does.
		bool Moves = false;				// He is drawn on his way.
		bool Prone = false;
		bool Legless = false;
		bool Aloft = false;				// He flies.
		bool OnFoot = true;				// He stands or walks on the ground: his feet are put on it.
		bool Target = false;
		double Facing = 0.0;
		double ToTarget = 0.0;			// Which way his target is,
		double Elevation = 0.0;			// and how high.
		double Glance = 0.0;			// How far he looks round, standing ready.
		bool TimedIdle = false;			// The crowd supplies the timing of its own idle clips.
		double ShotIn = -1.0;			// Until his next shot is seen; below 0 when none is due.
		int Shot = -100;				// The tick of his last shot,
		double ShotAge = 1.0e6;			// and how long it has been seen.
		double Falls = 0.0;				// How long the simulation takes to get him down.
	};

	// What is kept of him from one picture to the next.
	struct Look
	{
		bool Has = false;
		ClipSet const * Clips = nullptr;	// Only compared.
		int Act = -1;
		Pose From;						// Where he came from when he began this,
		Pose Shown;						// and how he was drawn last.
		double Blend = 1.0;				// How far he is on his way from the one,
		double Span = 0.0;				// and how long that takes.
		double Chest = 0.0;				// Which way his upper body looks,
		double Hips = 0.0;				// and his legs.
		double To = 0.0;				// Where he wants to look.
		double Elevation = 0.0;
		double Glance = 0.0;
		double Lie = 0.0;				// 0 he stands, 1 he lies.
		double SinceTarget = 1.0e6;
		double SinceShot = 1.0e6;
		int Shot = -100;
		int Fidget = -1;				// The clip he plays standing about,
		double FidgetAge = 0.0;
		double Quiet = 0.0;				// and how long ago he last did anything of the kind.
		double Held = 0.0;				// Which way he stands meanwhile.
		double Facing = 0.0;			// What the simulation had him do last,
		int Doing = IA_READY;
		bool Calm = false;
		double Walked = 0.0;			// and Seen::Walked and Seen::Place as they were.
		double Place = 0.0;
		SoldierFeet::Feet Feet;
	};

	// One picture of him: what his matrices are made of, and what his feet have to do in it.
	struct Shown
	{
		Pose Figure;
		Pose Goal;						// The same without what is left of the last pose.
		uint16_t Flags = 0;
		double Twist = 0.0;				// How far his upper body looks past Look::Hips.
		double Recoil = 0.0;			// 1 .. 0,
		double Flame = -1.0;			// 0 .. 1 while it burns.
		SoldierFeet::Ask Feet;
	};


	inline bool Goes(int doing) { return doing == IA_WALK || doing == IA_CRAWL; }
	inline bool Fires(int doing) { return doing == IA_FIRE || doing == IA_FIRE_PRONE || doing == IA_FIREFLY; }

	// Actions whose clip has all of him, from the first picture to the last: dying, falling and flying.
	inline bool Whole(int doing) { return doing >= IA_GUN_DEATH && doing <= IA_STRUGGLE; }

	inline double Seconds_Of(ClipSet const & clips, int doing)
	{
		return (clips.Clips[doing].NumFrames > 1u) ? clips.Clips[doing].Beats / BEATS : 0.0;
	}

	// How far into its clip an action is that goes on by the simulation's pictures.
	inline double Staged(ClipSet const & clips, int doing, double stage, int count)
	{
		ClipDesc const * const clip = InfantryAnim3D::Find_Clip(clips, doing);
		if (clip == nullptr || clip->NumFrames <= 1u) return 0.0;
		if ((clip->Flags & InfantryAnim3D::CLIP_LOOPING) != 0u) return count > 1 ? Part(stage / count) : 0.0;
		int const whole = (clip->Flags & InfantryAnim3D::CLIP_FULL_BEAT_SPAN) != 0u ? count : count - 1;
		return std::clamp(stage / std::max(whole, 1), 0.0, 1.0);
	}


	inline void Turned_By(float const (&q)[4], float const (&v)[3], float (&out)[3])
	{
		Mat34 const m = InfantryAnim3D::Quat_To_Mat34(q, v);
		m.Rotate_Vec(v[0], v[1], v[2], out[0], out[1], out[2]);
	}

	inline void Times(float const (&a)[4], float const (&b)[4], float (&out)[4])
	{
		out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
		out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
		out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
		out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
	}

	/*
	 * Between a standing and a lying pose. The poses hold every part of him by itself, and half way between two of them that lie at a right
	 * angle he would be a dwarf: so his hips go from one to the other, and the rest of him as it is held to them.
	 */
	inline void Between(Pose const & a, Pose const & b, double share, Pose & out)
	{
		static_assert(int(IN_PELVIS) == 0 && int(INS_PELVIS) == 0);
		float const t = float(share);
		InfantryAnim3D::Blend_Poses(a, b, t, out);
		if (((a.HideMask | b.HideMask) & 1u) != 0u) return;
		auto const held = [](Pose const & p, uint32_t n) {
			NodePose const & hips = p.Nodes[0];
			float const back[4] = { -hips.Q[0], -hips.Q[1], -hips.Q[2], hips.Q[3] };
			float const off[3] = { p.Nodes[n].T[0] - hips.T[0], p.Nodes[n].T[1] - hips.T[1], p.Nodes[n].T[2] - hips.T[2] };
			NodePose rel;
			Times(back, p.Nodes[n].Q, rel.Q);
			Turned_By(back, off, rel.T);
			return rel;
		};
		NodePose const hips = out.Nodes[0];
		for (uint32_t n = 1; n < out.NodeCount; ++n) {
			if ((((a.HideMask | b.HideMask) >> n) & 1u) != 0u) continue;
			NodePose const from = held(a, n);
			NodePose const to = held(b, n);
			NodePose rel;
			InfantryAnim3D::Slerp_Quat(from.Q, to.Q, t, rel.Q);
			for (int c = 0; c < 3; ++c) rel.T[c] = std::lerp(from.T[c], to.T[c], t);
			Times(hips.Q, rel.Q, out.Nodes[n].Q);
			InfantryAnim3D::Normalize_Quat(out.Nodes[n].Q);
			float off[3];
			Turned_By(hips.Q, rel.T, off);
			for (int c = 0; c < 3; ++c) out.Nodes[n].T[c] = hips.T[c] + off[c];
		}
	}


	// How a clip that fires holds the weapon. Most kick again and again, every fourth or eighth frame, for a burst; one of the kicks is taken for a shot.
	inline FireShape Measure_Fire(ClipSet const & clips, int doing)
	{
		FireShape out;
		ClipDesc const & clip = clips.Clips[doing];
		int const frames = int(clip.NumFrames);
		int const node = clips.IsSkinned ? int(INS_WEAPON) : int(IN_WEAPON);
		if (frames == 0 || !clips.HasTip) return out;
		std::vector<Vec> tip;
		std::vector<Vec> grip;
		std::vector<double> aside;
		for (int k = 0; k < frames; ++k) {
			Pose const & pose = clips.Frames[clip.FirstFrame + k];
			if (((pose.HideMask >> node) & 1u) != 0u) return out;
			Mat34 const m = InfantryAnim3D::Quat_To_Mat34(pose.Nodes[node].Q, pose.Nodes[node].T);
			double const yaw = Wrap(std::atan2(double(m.M[4]), double(m.M[0])) + pose.YawDeltaRad);
			double const pitch = std::asin(std::clamp(double(m.M[8]), -1.0, 1.0));
			if (std::fabs(yaw) > 0.52 || std::fabs(pitch) > 0.7) return out;
			float end[3] = {};
			for (int c = 0; c < 3; ++c) end[c] = clips.Tip[c] - (clips.IsSkinned ? clips.BindPos[node][c] : 0.0f);
			tip.push_back(SoldierFeet::Apply(m, end));
			grip.push_back({ m.M[3], m.M[7], m.M[11] });
			aside.push_back(yaw);
		}
		int const hold = std::max(frames - 2, 0);
		std::vector<double> off;
		for (int k = 0; k < frames; ++k) {
			off.push_back(std::max(Length(tip[size_t(k)] - tip[size_t(hold)]), Length(grip[size_t(k)] - grip[size_t(hold)])));
			if (off.back() > 9.0) return out;
		}
		out.Aims = true;
		out.Aside = float(aside[size_t(hold)]);
		if (frames < 20) return out;
		double const last = double(frames - 1);
		out.Hold = float(hold / last);
		int peak = 5;
		for (int k = 5; k <= 8; ++k) if (off[size_t(k)] > off[size_t(peak)]) peak = k;
		int from = peak;
		while (from > 0 && off[size_t(from - 1)] < off[size_t(from)] - 0.1) --from;
		int to = peak;
		auto const kicks = [&](int k) { return off[size_t(k + 1)] - off[size_t(k)]; };
		if (kicks(from + 4) > 0.9 * kicks(from)) to = from + 4;
		else if (kicks(from + 8) > 0.6 * kicks(from)) to = from + 8;
		else while (to < hold && off[size_t(to)] > 0.05) ++to;
		out.Kick = float(from / last);
		out.Calm = float(to / last);
		out.Seconds = float((to - from) * (clip.Beats / BEATS / last));
		return out;
	}

	// What the drawing has to know of a model's clips beyond the clips, found once when it is loaded.
	inline void Measure(ClipSet & clips, float const * barrel)
	{
		clips.HasTip = barrel != nullptr;
		if (barrel != nullptr) std::copy(barrel, barrel + 3, clips.Tip);
		clips.Fire = Measure_Fire(clips, IA_FIRE);
		if (clips.Fire.Aims) clips.FireProne = Measure_Fire(clips, IA_FIRE_PRONE);
		if (clips.Fire.Aims) clips.FireFly = Measure_Fire(clips, IA_FIREFLY);

		static_assert(int(IN_TORSO) == int(INS_CHEST));
		auto const high = [&](int doing, bool end) {
			ClipDesc const & clip = clips.Clips[doing];
			return double(clips.Frames[clip.FirstFrame + (end ? clip.NumFrames - 1u : 0u)].Nodes[INS_CHEST].T[2]);
		};
		if (clips.Clips[IA_READY].NumFrames == 0u || clips.Clips[IA_PRONE].NumFrames == 0u) return;
		double const stands = high(IA_READY, false);
		double const drop = stands - high(IA_PRONE, false);
		clips.Lies = drop > 0.3 * stands;
		auto const leads = [&](int doing, double from, double to) {
			return clips.Lies && clips.Clips[doing].NumFrames > 2u && std::fabs(high(doing, false) - from) < 0.75 * drop && std::fabs(high(doing, true) - to) < 0.2 * drop;
		};
		clips.Falls = leads(IA_DOWN, stands, stands - drop);
		clips.Rises = leads(IA_UP, stands - drop, stands);
	}


	// Into the clip of an aimed shot: the kick runs once, whatever the ticks, and then he keeps the weapon up.
	inline double Aim_At(FireShape const & fire, double since)
	{
		if (since >= fire.Seconds) return fire.Hold;
		return std::lerp(double(fire.Kick), double(fire.Calm), since / fire.Seconds);
	}


	inline double Smooth(double t)
	{
		t = std::clamp(t, 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	// The share of what is left that is done in a picture, at so many times a second.
	inline double Eased(double rate, double dt)
	{
		return 1.0 - std::exp(-rate * dt);
	}

	// A heading that has come so near another, or a share of the way there.
	inline double Drawn_After(double heading, double other, double most, double share = 1.0)
	{
		double const behind = Wrap(other - heading);
		return (std::fabs(behind) > most) ? heading + (behind - std::copysign(most, behind)) * share : heading;
	}

	// Lying his legs are swept round after him: they reach far and would be elsewhere from one picture to the next.
	inline double Swept_After(double hips, double chest, double dt)
	{
		return Drawn_After(hips, chest, TWIST_LYING, Eased(30.0, dt));
	}

	// On the way down and up. Where the clips are only a pose, or he uses his weapon, he goes straight from one to the other.
	inline void Lying(ClipSet const & clips, double lie, bool down, bool straight, Pose const & up, Pose const & flat, Pose & out)
	{
		if (straight || !(clips.Falls || (!down && clips.Rises))) {
			Between(up, flat, Smooth(lie), out);
			return;
		}
		Pose clip;
		if (!down && clips.Rises) InfantryAnim3D::Sample_Clip(clips, IA_UP, float(1.0 - lie), clip);
		else InfantryAnim3D::Sample_Clip(clips, IA_DOWN, float(lie), clip);
		if (lie < 0.4) Between(up, clip, Smooth(lie / 0.4), out);
		else if (lie > 0.8) Between(clip, flat, Smooth((lie - 0.8) / 0.2), out);
		else out = clip;
	}


	// Rotate a whole chain together so a carried item stays in both hands.
	inline void Turn_Chain(Pose & pose, int pivot, float roll, float pitch, float yaw, std::initializer_list<int> nodes)
	{
		if ((pose.HideMask & (1u << pivot)) != 0) return;
		float rotation[4] = { 0.5f * roll, 0.5f * pitch, 0.5f * yaw, 1.0f };
		InfantryAnim3D::Normalize_Quat(rotation);
		auto const & at = pose.Nodes[pivot].T;
		Mat34 const m = InfantryAnim3D::Quat_To_Mat34(rotation, at);
		for (int n : nodes) {
			if ((pose.HideMask & (1u << n)) != 0) continue;
			NodePose & node = pose.Nodes[n];
			NodePose const was = node;
			Times(rotation, was.Q, node.Q);
			m.Transform_Point(was.T[0] - at[0], was.T[1] - at[1], was.T[2] - at[2], node.T[0], node.T[1], node.T[2]);
		}
	}


	inline void Posture(Pose & pose, InfantryGaitProfile const & gait, bool walks, double phase, bool planted)
	{
		using Style = InfantryGaitProfile::Style;
		bool const skin = pose.NodeCount == INS_COUNT;
		float const angle = float(phase) * 2.0f * PI_F;
		float const side = walks ? std::sin(angle) : 0.0f;
		float const lead = walks ? std::cos(angle - 0.28f) : 0.0f;
		float const lean = gait.Lean + (walks ? gait.WalkLean : 0.0f);
		float const roll = gait.WalkRoll * side + (gait.Kind == Style::CARRY ? 0.026f : 0.0f);
		float const turn = (gait.Swing - 1.0f) * 0.18f * (side - lead);
		int const pelvis = skin ? int(INS_PELVIS) : int(IN_PELVIS);
		int const head = skin ? int(INS_HEAD) : int(IN_HEAD);
		if (walks && planted) {
			float const sway = pose.Nodes[pelvis].T[1] * (gait.Sway - 1.0f);
			for (uint32_t i = 0; i < pose.NodeCount; ++i) pose.Nodes[i].T[1] += sway;
		}
		if (skin) {
			bool const free = (pose.HideMask & (1u << INS_WEAPON)) && (pose.HideMask & (1u << INS_WEAPON_L));
			if (walks && free && (gait.Kind == Style::BRISK || gait.Kind == Style::STROLL || gait.Kind == Style::SHUFFLE || gait.Kind == Style::CARRY)) {
				float const swing = 0.26f * lead * (gait.Swing - 1.0f);
				float const right = gait.Kind == Style::CARRY ? -0.18f * lead : swing;
				Turn_Chain(pose, INS_UARM_R, 0.0f, right, 0.0f, { INS_UARM_R, INS_FARM_R, INS_HAND_R, INS_FING_R });
				Turn_Chain(pose, INS_UARM_L, 0.0f, -swing, 0.0f, { INS_UARM_L, INS_FARM_L, INS_HAND_L, INS_FING_L });
			}
			Turn_Chain(pose, INS_CHEST, roll, lean, turn, { INS_CHEST, INS_HEAD, INS_UARM_R, INS_FARM_R, INS_HAND_R, INS_FING_R,
				INS_UARM_L, INS_FARM_L, INS_HAND_L, INS_FING_L, INS_WEAPON, INS_WEAPON_L });
		} else {
			Turn_Chain(pose, IN_TORSO, roll, lean, turn, { IN_TORSO, IN_HEAD, IN_UARM_R, IN_FARM_R, IN_UARM_L, IN_FARM_L, IN_WEAPON });
		}
		Turn_Chain(pose, head, gait.HeadTilt, -0.5f * lean, gait.HeadYaw, { head });
	}


	// How long he takes from what he did to what he does.
	inline double Blend_Time(int from, int to)
	{
		if (from == to) return 0.0;
		if (Whole(to) || Fires(to)) return 0.055;
		if (Fires(from) && !Goes(to)) return 0.2;
		return 0.11;
	}


	/*
	 * The next picture of him. What is left to do with it: the matrices of out.Figure, his hips at look.Hips and his upper body out.Twist
	 * past them, and SoldierFeet::Place with out.Feet, to which the caller adds where he is drawn.
	 */
	inline void Show(Look & look, ClipSet const & clips, Seen const & seen, Shown & out)
	{
		bool const first = !look.Has || look.Clips != &clips;
		if (first) look = Look();
		double const dt = first ? 0.0 : seen.Dt;
		int const doing = seen.Doing;

		look.SinceShot = first ? seen.ShotAge : (seen.Shot != look.Shot) ? 0.0 : look.SinceShot + dt;
		look.Shot = seen.Shot;
		look.SinceTarget = seen.Target ? 0.0 : look.SinceTarget + dt;
		bool const shoots = look.SinceShot <= 0.0;		// This picture is the first to show the shot.

		// On his last step to where he shoots from he takes aim already.
		bool const goes = Goes(seen.Next) || (Goes(doing) && seen.ShotIn < 0.0) || (seen.Moves && (doing == IA_DOWN || doing == IA_UP));
		bool const down = seen.Prone || seen.Legless;
		bool const whole = !goes && Whole(doing);

		double const lies = down ? 1.0 : 0.0;
		if (first || whole || (shoots && !down)) {
			look.Lie = lies;
		} else if (dt > 0.0 && look.Lie != lies) {
			double left = (goes ? DOWN_TIME : down ? std::max(DOWN_TIME, seen.Falls) : UP_TIME) * std::fabs(lies - look.Lie);
			if (down && look.SinceShot < HURRIED) left = std::min(left, HURRIED - look.SinceShot + dt);
			if (!down && seen.ShotIn >= 0.0) left = std::min(left, seen.ShotIn + dt);
			look.Lie = (left > dt) ? look.Lie + (lies - look.Lie) * dt / left : lies;
		}

		// The weapon stays up while he has a target. The kick of the last shot is seen to its end.
		bool const hovers = whole && (doing == IA_HOVER || doing == IA_FIREFLY);
		FireShape const & fire = hovers ? clips.FireFly : down ? clips.FireProne : clips.Fire;
		bool const aims = fire.Aims && !goes && (!whole || hovers) && (look.SinceTarget < TARGET_KEPT || look.SinceShot < fire.Seconds);

		/*
		 * Standing about the simulation has him fidget by the tick, four times as often at the fast game speed as at the original's. Some of
		 * that is drawn, in real time, and he stands as he stood otherwise.
		 */
		bool const idles = doing == IA_IDLE1 || doing == IA_IDLE2;
		bool const calm = (idles || doing == IA_READY || doing == IA_GUARD) && !goes && !down && !aims && !seen.Target && look.Lie <= 0.0;
		bool const timed_idle = calm && idles && seen.TimedIdle;
		if (!calm || first || timed_idle) {
			look.Fidget = -1;
			look.Quiet = FIDGET_EVERY * (first ? 1.0 : 0.6) * Part(seen.Place);
			look.Held = seen.Facing;
		} else {
			look.Quiet += dt;
			look.FidgetAge += dt;
			if (look.Fidget >= 0 && look.FidgetAge >= Seconds_Of(clips, look.Fidget)) look.Fidget = -1;
			if (look.Quiet >= FIDGET_EVERY) {
				if (idles && look.Doing != doing) {
					look.Fidget = doing;
					look.FidgetAge = 0.0;
					look.Quiet = 0.0;
				} else if (!idles && std::fabs(Wrap(seen.Facing - look.Facing)) > 0.1) {
					look.Held = seen.Facing;
					look.Quiet = 0.0;
				}
			}
		}
		look.Facing = seen.Facing;
		look.Doing = doing;

		// His pose, standing and lying.
		int act = (doing == IA_GUARD) ? int(IA_GUARD) : int(IA_READY);
		int up = act;
		int flat = IA_PRONE;
		double up_at = 0.0;
		double flat_at = 0.0;
		double const walked = seen.Walked * seen.Gait.Cadence;
		if (goes) {
			up = act = IA_WALK;
			flat = IA_CRAWL;
			auto const start = [&](InfantryAnim3D::FootGait const & gait) {
				return (seen.Place < 0.0) ? 0.0 : clips.Feet.Valid ? SoldierFeet::Walk_Start(gait, seen.Place) : seen.Place;
			};
			up_at = Part(start(clips.Feet.Walk) + walked);
			flat_at = clips.Lies ? Part(std::max(seen.Place, 0.0) + seen.Crawled * seen.Gait.Cadence) : Part(start(clips.Feet.Crawl) + walked);
		} else if (aims) {
			act = hovers ? int(IA_FIREFLY) : int(IA_FIRE);
			if (hovers || clips.Fire.Aims) {
				up = act;
				up_at = Aim_At(hovers ? clips.FireFly : clips.Fire, look.SinceShot);
			}
			if (clips.FireProne.Aims) {
				flat = IA_FIRE_PRONE;
				flat_at = Aim_At(clips.FireProne, look.SinceShot);
			}
		} else if (timed_idle) {
			up = act = doing;
			up_at = std::clamp(seen.Stage / std::max(seen.Count, 1), 0.0, 1.0);
		} else if (look.Fidget >= 0) {
			up = act = look.Fidget;
			up_at = look.FidgetAge / std::max(Seconds_Of(clips, act), 1.0e-3);
		} else if (whole || Fires(doing)) {
			act = doing;
			(doing == IA_FIRE_PRONE ? flat : up) = doing;
			(doing == IA_FIRE_PRONE ? flat_at : up_at) = Staged(clips, doing, seen.Stage, seen.Count);
		}
		uint16_t up_flags = 0;
		uint16_t flat_flags = 0;
		if (look.Lie < 1.0 || whole) {
			InfantryAnim3D::Sample_Clip(clips, up, float(up_at), out.Goal, &up_flags);
			if (goes || (calm && (up == IA_READY || up == IA_GUARD))) {
				Posture(out.Goal, seen.Gait, goes, up_at, clips.Feet.Valid && seen.OnFoot);
			}
		}
		if (look.Lie > 0.0 && !whole) {
			Pose lying;
			InfantryAnim3D::Sample_Clip(clips, flat, float(flat_at), lying, &flat_flags);
			if (look.Lie < 1.0) {
				Pose const standing = out.Goal;
				Lying(clips, look.Lie, down, aims || flat == IA_FIRE_PRONE, standing, lying, out.Goal);
			} else {
				out.Goal = lying;
			}
		}
		out.Flags = (whole || look.Lie < 0.5) ? up_flags : flat_flags;
		if (aims) out.Flags |= InfantryAnim3D::CLIP_BREATHE;

		// Out of the last pose into this one, there with the shot when one is due.
		int const kind = act + (down && !whole ? 64 : 0);
		// Off again in the tick he stopped in, or come from the ramp of a carrier, he is elsewhere in the walk at once.
		bool const leaps = goes && (seen.Walked < look.Walked || seen.Walked > look.Walked + 0.5 || seen.Place != look.Place);
		bool const calm_posture = calm && (up == IA_READY || up == IA_GUARD);
		bool const calm_changed = !first && look.Calm != calm_posture && look.Act == kind;
		look.Walked = seen.Walked;
		look.Place = seen.Place;
		look.Calm = calm_posture;
		if (look.Act != kind || leaps || calm_changed) {
			double const span = first ? 0.0 : Blend_Time(look.Act & 63, act);
			look.From = look.Shown;
			look.Blend = (first || look.Shown.NodeCount != out.Goal.NodeCount) ? 1.0 : 0.0;
			look.Span = (span > 0.0) ? (aims ? 0.09 : span) : 0.075;
			look.Act = kind;
		}
		look.Blend = std::min(look.Blend + dt / look.Span, 1.0);
		bool const timed = seen.ShotIn >= 0.0 && (aims || Fires(doing));
		if (timed && dt > 0.0) look.Blend = std::max(look.Blend, 1.0 - (1.0 - look.Blend) * seen.ShotIn / (seen.ShotIn + dt));
		if (shoots && aims) look.Blend = 1.0;
		if (look.Blend < 1.0) InfantryAnim3D::Blend_Poses(look.From, out.Goal, float(look.Blend * (2.0 - look.Blend)), out.Figure);
		else out.Figure = out.Goal;
		look.Shown = out.Figure;

		// His upper body comes round first, at once for a shot, and his legs step after it.
		bool const at_target = seen.Target && (aims || Fires(doing));
		if (at_target) look.To = seen.ToTarget - (aims ? fire.Aside : 0.0);
		else if (!aims || first) look.To = calm ? look.Held : seen.Facing;
		double const left = Wrap(look.To - look.Chest);
		double const rise = (aims || Fires(doing)) ? std::clamp(seen.Elevation, -ELEVATION_MOST, ELEVATION_MOST) : 0.0;
		auto const eased = [dt](double rate) { return Eased(rate, dt); };
		if (first || (shoots && at_target)) {
			look.Chest = look.To;
			look.Elevation = rise;
		} else {
			double const sure = timed && dt > 0.0 ? dt / (seen.ShotIn + dt) : 0.0;
			look.Chest += left * std::max(sure, eased(goes || whole ? 20.0 : aims ? 25.0 : 14.0));
			look.Elevation += (rise - look.Elevation) * std::max(sure, eased(24.0));
		}
		look.Glance += ((calm && look.Fidget < 0 ? seen.Glance : 0.0) - look.Glance) * (first ? 1.0 : eased(24.0));
		if (first) {
			look.Hips = look.Chest;
		} else {
			double const come = look.Hips + Wrap(look.To - look.Hips) * eased(look.Lie > 0.5 ? LEGS_LYING : goes ? 30.0 : aims ? 25.0 : whole ? 20.0 : 14.0);
			look.Hips = SoldierFeet::Lead(look.Feet, clips, out.Goal, look.Hips, come);
		}
		if (!aims) look.Chest = Drawn_After(look.Chest, look.Hips, TWIST_EASY);
		else if (look.Lie > 0.5) look.Hips = Swept_After(look.Hips, look.Chest, dt);
		else look.Hips = Drawn_After(look.Hips, look.Chest, TWIST_MOST);
		look.Chest = Wrap(look.Chest);
		look.Hips = Wrap(look.Hips);
		out.Twist = Wrap(look.Chest - look.Hips);

		out.Recoil = std::max(1.0 - look.SinceShot / RECOIL_TIME, 0.0);
		out.Flame = (look.SinceShot < FLAME_TIME) ? look.SinceShot / FLAME_TIME : -1.0;

		SoldierFeet::Ask & feet = out.Feet;
		feet = SoldierFeet::Ask();
		feet.Pose = &out.Goal;
		feet.Dt = dt;
		feet.Yaw = look.Hips;
		feet.EndYaw = look.To;
		bool const upright = look.Lie < 0.5;
		double const lie = clips.Lies ? look.Lie : 0.0;
		feet.Phase = upright ? up_at : flat_at;
		feet.Cycles = walked;
		feet.Stride = 1.0 / seen.Gait.Cadence;
		feet.Gait = upright ? &clips.Feet.Walk : &clips.Feet.Crawl;
		feet.Share = down ? 1.0 - Smooth((lie - 0.8) / 0.2) : 1.0;
		if (!seen.OnFoot || seen.Aloft || whole || seen.Legless || lie >= 1.0) feet.How = SoldierFeet::Way::OFF;
		else if (goes && (down ? lie <= 0.0 : lie < 0.5)) feet.How = SoldierFeet::Way::WALKS;
		else if (lie > 0.0) feet.How = SoldierFeet::Way::LIES;
		else feet.How = SoldierFeet::Way::STANDS;

		look.Has = true;
		look.Clips = &clips;
	}


	/*
	 * Where the end of his barrel is, about his draw point, in the first picture of a shot he makes now. False for one whose weapon the
	 * clips do not have on the target, or who was not drawn of late.
	 */
	inline bool Barrel_End(Look const & look, ClipSet const & clips, bool lying, bool aloft, double to_target, double elevation, Vec & end,
		float lean = 0.0f, float tilt = 0.0f)
	{
		FireShape const & fire = aloft ? clips.FireFly : lying ? clips.FireProne : clips.Fire;
		if (!look.Has || look.Clips != &clips || !fire.Aims || (lying && clips.Lies && look.Lie < 0.8)) return false;
		int const node = clips.IsSkinned ? int(INS_WEAPON) : int(IN_WEAPON);
		Pose pose;
		uint16_t flags = 0;
		InfantryAnim3D::Sample_Clip(clips, aloft ? IA_FIREFLY : lying ? IA_FIRE_PRONE : IA_FIRE, float(Aim_At(fire, 0.0)), pose, &flags);
		double const chest = to_target - fire.Aside;
		// His hips have begun to follow in that picture, which comes about a hundredth of a second after the last.
		double const dt = 0.01;
		double const hips = lying ? Swept_After(look.Hips + Wrap(chest - look.Hips) * Eased(LEGS_LYING, dt), chest, dt) : Drawn_After(look.Hips, chest, TWIST_MOST);
		float const twist = float(Wrap(chest - hips));
		Mat34 parts[SKIN_NODES_MAX];
		uint32_t hidden = 0;
		flags |= InfantryAnim3D::CLIP_AIM_OVERLAY;
		if (clips.IsSkinned) {
			InfantryAnim3D::Build_Skinned_Matrices(pose, clips.BindPos, flags, float(hips), lean, tilt, float(elevation), 1.0f, 0.0f, 0.0f, false, parts, hidden, twist);
		} else {
			InfantryAnim3D::Build_World_Matrices(pose, flags, float(hips), lean, tilt, float(elevation), 1.0f, 0.0f, 0.0f, false, parts, hidden, twist);
		}
		if (((hidden >> node) & 1u) != 0u) return false;
		end = SoldierFeet::Apply(parts[node], clips.Tip);
		end.Z -= look.Feet.Sink;
		return true;
	}
}
