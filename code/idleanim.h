/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

/*
 * Vehicle idle animations (modernization/docs/idle_animations.md). Presentation only: a pose
 * is a render-time offset of a standing vehicle's drawing, worked out from the unit's ID and
 * the game clock. Nothing here is saved, checksummed or read by the simulation, and no game
 * random number is drawn.
 *
 * The first part (schedule, curves, poses) is free of engine types so that it can be tested
 * alone. Times are game seconds (TICKS_PER_SECOND frames), so everything stops while the
 * game is paused and follows the game speed, as the turret sweep and infantry idles do.
 */
namespace IdleAnim
{
	enum IdleType : int
	{
		IDLE_NONE = -1,

		// Subtle.
		IDLE_SCAN,
		IDLE_SETTLE,
		IDLE_SHUDDER,
		IDLE_DRIFT,
		IDLE_SWAY,
		IDLE_STEP,
		IDLE_TWITCH,
		IDLE_REV,
		IDLE_SWEEP,
		IDLE_LIFT,

		// Character.
		IDLE_JOG,
		IDLE_MOONWALK,
		IDLE_STOMP,
		IDLE_SQUAT,
		IDLE_DOUGHNUT,
		IDLE_WHEELIE,
		IDLE_TURRETSPIN,
		IDLE_NOD,
		IDLE_SHAKE,
		IDLE_SIGH,
		IDLE_BOUNCE,
		IDLE_PIROUETTE,
		IDLE_TREMBLE,
		IDLE_WAVE,
		IDLE_WAGGLE,
		IDLE_SCUTTLE,
		IDLE_WIGGLE,
		IDLE_TAPSTEP,

		IDLE_COUNT
	};

	// What a unit's drawing can show; an animation needs all of its bits.
	enum : unsigned
	{
		CAN_TURRET = 1,		// A turret drawn from SecondaryFacing.
		CAN_ROTATE = 2,		// A voxel body: yaw, pitch and roll.
		CAN_WALK = 4,		// A walk cycle (sprite walk frames or voxel motion frames).
		CAN_LIFT = 8,		// A body drawn apart from its shadow.
		CAN_GUN = 16,		// A voxel turret whose gun (its barrel, or the turret itself) can be raised.
		CAN_CIRCLE = 32		// A turret free to turn all the way round (no TurretArc= in the rules).
	};

	struct AnimInfo
	{
		char const * Name;
		bool Character;
		float Duration;		// Game seconds.
		unsigned Needs;
	};

	inline AnimInfo const & Info(int anim)
	{
		static constexpr AnimInfo _Table[IDLE_COUNT] = {
			{"scan", false, 5.0f, CAN_TURRET},
			{"settle", false, 2.2f, CAN_ROTATE},
			{"shudder", false, 1.6f, CAN_ROTATE},
			{"drift", false, 5.0f, CAN_ROTATE},
			{"sway", false, 2.8f, 0},
			{"step", false, 1.8f, CAN_WALK},
			{"twitch", false, 1.2f, CAN_ROTATE},
			{"rev", false, 1.4f, 0},
			{"sweep", false, 7.0f, CAN_TURRET},
			{"lift", false, 3.2f, CAN_GUN},
			{"jog", true, 4.0f, CAN_WALK},
			{"moonwalk", true, 6.0f, CAN_WALK},
			{"stomp", true, 3.6f, CAN_LIFT},
			{"squat", true, 3.0f, CAN_LIFT},
			{"doughnut", true, 3.2f, CAN_ROTATE},
			{"wheelie", true, 2.8f, CAN_ROTATE},
			{"turretspin", true, 3.0f, CAN_TURRET | CAN_CIRCLE},
			{"nod", true, 3.2f, CAN_ROTATE},
			{"shake", true, 1.8f, CAN_ROTATE},
			{"sigh", true, 3.6f, CAN_ROTATE},
			{"bounce", true, 2.0f, CAN_LIFT},
			{"pirouette", true, 6.0f, CAN_ROTATE},
			{"tremble", true, 2.2f, CAN_TURRET},
			{"wave", true, 3.0f, CAN_TURRET},
			{"waggle", true, 2.6f, CAN_ROTATE},
			{"scuttle", true, 2.4f, 0},
			{"wiggle", true, 1.8f, CAN_ROTATE},
			{"tapstep", true, 2.2f, CAN_WALK},
		};
		return(_Table[anim]);
	}


	// The animation of that name (ASCII, any case), or IDLE_NONE.
	inline int Find(char const * name)
	{
		if (name == nullptr) {
			return(IDLE_NONE);
		}
		for (int anim = 0; anim < IDLE_COUNT; anim++) {
			char const * a = Info(anim).Name;
			char const * b = name;
			while (*a != '\0' && *b != '\0' && *a == ((*b >= 'A' && *b <= 'Z') ? *b + ('a' - 'A') : *b)) {
				a++;
				b++;
			}
			if (*a == '\0' && *b == '\0') {
				return(anim);
			}
		}
		return(IDLE_NONE);
	}


	/*
	 * A pose. Angles are radians in the voxel model's frame: BodyYaw and TurretYaw turn as
	 * Matrix3D::Rotate_Z does (counter-clockwise on the map), Pitch raises the nose, Roll tips
	 * the body sideways. Forward and Side are a ground slide in leptons along the unit's own
	 * facing and to its right; Lift raises the body (not its shadow) in screen pixels.
	 * GunPitch raises the gun (its barrel, or the whole turret where it has no
	 * barrel). WalkPhase counts walk cycles from the rest frame while Walk is set.
	 */
	struct Pose
	{
		float BodyYaw = 0.0f;
		float TurretYaw = 0.0f;
		float Pitch = 0.0f;
		float Roll = 0.0f;
		float Forward = 0.0f;
		float Side = 0.0f;
		float Lift = 0.0f;
		float GunPitch = 0.0f;
		float WalkPhase = 0.0f;
		bool Walk = false;
	};

	constexpr float PI = 3.14159265358979f;
	constexpr float TWO_PI = 2.0f * PI;
	constexpr float MAX_SLIDE = 85.0f;		// Leptons: a third of a cell.
	constexpr float MAX_LIFT = 6.0f;		// Pixels.
	constexpr float MAX_TILT = 16.0f * PI / 180.0f;
	constexpr float MAX_GUN = 12.0f * PI / 180.0f;
	constexpr double CANCEL_MS = 200.0;		// Real time, the same at every game speed: two game frames were one or two pictures at a fast one.
	constexpr float GROUND_NEAR = 8.0f;		// Leptons over the ground: a floating craft's body keeps still up to here,
	constexpr float GROUND_CLEAR = 60.0f;	// and moves as it does in the air from here on.


	constexpr float Deg(float degrees)
	{
		return(degrees * PI / 180.0f);
	}


	inline float Ease(float x)
	{
		x = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
		return(x * x * (3.0f - 2.0f * x));
	}


	// sin^2 hump over [0, 1]: zero, with zero slope, at both ends.
	inline float Hump(float x)
	{
		if (x <= 0.0f || x >= 1.0f) {
			return(0.0f);
		}
		float const s = std::sin(PI * x);
		return(s * s);
	}


	// The hump over [start, start + length].
	inline float Bump(float t, float start, float length)
	{
		return(Hump((t - start) / length));
	}


	// 0 -> 1 over the first fade, 1 until the last fade, 1 -> 0 over it; eased both ways.
	inline float Hold(float t, float duration, float in, float out)
	{
		if (t <= 0.0f || t >= duration) {
			return(0.0f);
		}
		if (t < in) {
			return(Ease(t / in));
		}
		if (t > duration - out) {
			return(Ease((duration - t) / out));
		}
		return(1.0f);
	}


	inline float Wrap_Angle(float a)
	{
		a = std::fmod(a, TWO_PI);
		if (a > PI) {
			a -= TWO_PI;
		} else if (a < -PI) {
			a += TWO_PI;
		}
		return(a);
	}


	constexpr uint32_t Mix(uint32_t x)
	{
		x ^= x >> 16;
		x *= 0x7FEB352Du;
		x ^= x >> 15;
		x *= 0x846CA68Bu;
		x ^= x >> 16;
		return(x);
	}


	constexpr uint32_t Hash(uint32_t a, uint32_t b)
	{
		return(Mix(a * 0x9E3779B1u ^ Mix(b + 0x632BE5ABu)));
	}


	constexpr double Unit01(uint32_t h)
	{
		return(static_cast<double>(h >> 8) * (1.0 / 16777216.0));
	}


	/*
	 * The animation's pose t game seconds after it started; the rest pose outside its
	 * duration. The seed picks the direction and size within the animation's range.
	 */
	inline Pose Evaluate(int anim, float t, uint32_t seed)
	{
		Pose p;
		if (anim < 0 || anim >= IDLE_COUNT) {
			return(p);
		}
		float const d = Info(anim).Duration;
		if (t <= 0.0f || t >= d) {
			return(p);
		}
		float const dir = (seed & 1u) ? 1.0f : -1.0f;
		float const u = static_cast<float>(Unit01(Mix(seed)));

		switch (anim) {
			case IDLE_SCAN:
				p.TurretYaw = dir * Deg(30.0f + 15.0f * u) * Hold(t, d, 1.4f, 1.4f);
				break;

			case IDLE_SETTLE:
				p.Pitch = Deg(1.4f) * std::sin(TWO_PI * 1.3f * t) * Hold(t, d, 0.15f, 0.9f);
				break;

			case IDLE_SHUDDER: {
				float const h = Hold(t, d, 0.3f, 0.6f);
				p.Roll = Deg(0.5f) * std::sin(TWO_PI * 4.5f * t) * h;
				p.Pitch = Deg(0.3f) * std::sin(TWO_PI * 3.1f * t + 1.0f) * h;
				break;
			}

			case IDLE_DRIFT: {
				float const h = Hump(t / d);
				p.BodyYaw = dir * Deg(5.0f) * h;
				p.Roll = dir * Deg(1.5f) * h;
				p.Side = -dir * 8.0f * h;
				break;
			}

			case IDLE_SWAY: {
				float const s = std::sin(TWO_PI * t / 1.4f) * Hold(t, d, 0.4f, 0.4f);
				p.Roll = Deg(1.5f) * s;
				p.Side = 10.0f * s;
				break;
			}

			case IDLE_STEP:
				p.Walk = true;
				p.WalkPhase = 0.5f * Hump(t / d);
				break;

			case IDLE_TWITCH:
				p.BodyYaw = dir * Deg(3.0f) * (Bump(t, 0.0f, 0.45f) - 0.7f * Bump(t, 0.55f, 0.45f));
				break;

			case IDLE_REV:
				p.Side = 12.0f * std::sin(TWO_PI * 5.0f * t) * Hold(t, d, 0.3f, 0.4f);
				break;

			case IDLE_SWEEP:
				// Out to one side, across to the other and back, slowly.
				p.TurretYaw = dir * Deg(32.0f + 10.0f * u) * std::sin(TWO_PI * t / d) * Hold(t, d, 0.8f, 0.8f);
				break;

			case IDLE_LIFT:
				p.GunPitch = Deg(6.0f + 4.0f * u) * Hold(t, d, 0.9f, 0.9f);
				break;

			case IDLE_JOG:
				p.Walk = true;
				p.WalkPhase = 4.0f * Ease(t / d);
				p.Lift = 3.0f * std::fabs(std::sin(TWO_PI * p.WalkPhase)) * Hold(t, d, 0.5f, 0.5f);
				break;

			case IDLE_MOONWALK: {
				float const x = t / d;
				p.Walk = true;
				p.WalkPhase = 4.0f * Ease(x);
				p.Forward = -70.0f * (x < 0.55f ? Ease(x / 0.55f) : 1.0f - Ease((x - 0.55f) / 0.45f));
				break;
			}

			case IDLE_STOMP: {
				int const k = t < 1.8f ? 0 : 1;
				float const v = (t - 1.8f * k) / 1.8f;
				p.Lift = 4.0f * (v < 0.7f ? Ease(v / 0.7f) : 1.0f - Ease((v - 0.7f) / 0.3f));
				p.Walk = true;
				p.WalkPhase = 0.5f * k + 0.5f * Ease(v);
				p.Pitch = Deg(1.0f) * p.Lift / 4.0f;
				break;
			}

			case IDLE_SQUAT: {
				float const h = Hold(t, d, 0.9f, 1.1f);
				p.Lift = -3.0f * h;
				p.Pitch = Deg(-1.5f) * h;
				break;
			}

			case IDLE_DOUGHNUT:
				p.BodyYaw = dir * TWO_PI * Ease(t / d);
				p.Roll = -dir * Deg(4.0f) * Hump(t / d);
				break;

			case IDLE_WHEELIE: {
				float const h = Hold(t, d, 0.5f, 0.7f);
				p.Pitch = Deg(14.0f) * h + Deg(1.5f) * std::sin(TWO_PI * 2.0f * t) * h * h;
				p.Lift = 10.0f * std::sin(p.Pitch);
				break;
			}

			case IDLE_TURRETSPIN:
				p.TurretYaw = dir * TWO_PI * Ease(t / d);
				break;

			case IDLE_NOD:
				p.Pitch = Deg(7.0f) * Hold(t, d, 1.0f, 1.2f);
				break;

			case IDLE_SHAKE: {
				float const s = std::sin(TWO_PI * 4.0f * t) * Hold(t, d, 0.2f, 0.6f);
				p.Roll = Deg(3.5f) * s;
				p.Side = 6.0f * s;
				break;
			}

			case IDLE_SIGH:
				p.Pitch = Deg(2.0f) * Bump(t, 0.0f, 1.4f) - Deg(1.2f) * Bump(t, 1.4f, 2.2f);
				break;

			case IDLE_BOUNCE: {
				float const s = std::sin(TWO_PI * t / d);
				p.Lift = (2.5f + u) * s * s * (1.0f - 0.35f * t / d);
				p.Pitch = Deg(0.8f) * std::sin(2.0f * TWO_PI * t / d) * Hump(t / d);
				break;
			}

			case IDLE_PIROUETTE:
				p.BodyYaw = dir * TWO_PI * Ease(t / d);
				p.Roll = dir * Deg(2.0f) * Hump(t / d);
				break;

			case IDLE_TREMBLE: {
				float const h = Hold(t, d, 0.3f, 0.5f);
				p.TurretYaw = Deg(2.5f) * std::sin(TWO_PI * 6.0f * t) * h;
				p.Roll = Deg(0.3f) * std::sin(TWO_PI * 7.3f * t) * h;
				break;
			}

			case IDLE_WAVE:
				p.TurretYaw = dir * Deg(28.0f) * std::sin(TWO_PI * t / 1.5f) * Hold(t, d, 0.5f, 0.5f);
				break;

			case IDLE_WAGGLE: {
				float const h = Hold(t, d, 0.4f, 0.5f);
				p.Roll = Deg(4.0f) * std::sin(TWO_PI * t / 1.3f) * h;
				p.BodyYaw = dir * Deg(5.0f) * std::sin(TWO_PI * t / 1.3f + 0.5f) * h;
				break;
			}

			case IDLE_SCUTTLE:
				p.Side = dir * 40.0f * std::sin(TWO_PI * t / 1.2f) * Hold(t, d, 0.3f, 0.3f);
				break;

			case IDLE_WIGGLE: {
				float const h = Hold(t, d, 0.3f, 0.5f);
				p.BodyYaw = Deg(4.0f) * std::sin(TWO_PI * 2.5f * t) * h;
				p.Pitch = Deg(-1.0f) * Hump(t / d);
				break;
			}

			case IDLE_TAPSTEP:
				p.Walk = true;
				p.WalkPhase = 0.25f * (Bump(t, 0.0f, 1.0f) + Bump(t, 1.1f, 1.0f));
				break;
		}
		return(p);
	}


	// Drops what the unit's drawing cannot show.
	inline Pose Mask(Pose p, unsigned caps)
	{
		if (!(caps & CAN_ROTATE)) {
			p.BodyYaw = 0.0f;
			p.Pitch = 0.0f;
			p.Roll = 0.0f;
		}
		if (!(caps & CAN_TURRET)) {
			p.TurretYaw = 0.0f;
		}
		if (!(caps & CAN_LIFT)) {
			p.Lift = 0.0f;
		}
		if (!(caps & CAN_GUN)) {
			p.GunPitch = 0.0f;
		}
		if (!(caps & CAN_WALK)) {
			p.Walk = false;
		}
		return(p);
	}


	inline bool Can_Play(int anim, unsigned caps)
	{
		return(anim >= 0 && anim < IDLE_COUNT && (Info(anim).Needs & ~caps) == 0);
	}


	/*
	 * How far the body of a hovering craft may play an animation at this height over the ground (leptons): not at all while it
	 * lies there, all of it on its cushion.
	 */
	inline float Float_Share(float height)
	{
		return(Ease((height - GROUND_NEAR) / (GROUND_CLEAR - GROUND_NEAR)));
	}


	// The pose of a craft that far off the ground: its body turns, slides and tilts only by that share, its launcher as ever.
	inline Pose Grounded(Pose p, float share)
	{
		p.BodyYaw = Wrap_Angle(p.BodyYaw) * share;
		p.Pitch *= share;
		p.Roll *= share;
		p.Forward *= share;
		p.Side *= share;
		return(p);
	}


	// Is there anything in this animation for a craft that lies on the ground?
	inline bool Plays_On_Ground(int anim)
	{
		return(anim == IDLE_SCAN || anim == IDLE_SWEEP || anim == IDLE_LIFT || anim == IDLE_TURRETSPIN || anim == IDLE_WAVE || anim == IDLE_TREMBLE);
	}


	/*
	 * The weight left on a pose cancelled since milliseconds ago: 1 at the cancel, 0 from CANCEL_MS on. A cancelled
	 * pose eases back by the shortest turn and stops walking: the drawer has the legs, which go on from where they are.
	 */
	inline float Cancel_Weight(double since)
	{
		if (since >= CANCEL_MS) {
			return(0.0f);
		}
		return(1.0f - Ease(static_cast<float>(since / CANCEL_MS)));
	}


	inline Pose Cancelled(Pose p, double since)
	{
		float const w = Cancel_Weight(since);
		Pose out;
		out.BodyYaw = Wrap_Angle(p.BodyYaw) * w;
		out.TurretYaw = Wrap_Angle(p.TurretYaw) * w;
		out.Pitch = p.Pitch * w;
		out.Roll = p.Roll * w;
		out.Forward = p.Forward * w;
		out.Side = p.Side * w;
		out.Lift = p.Lift * w;
		out.GunPitch = p.GunPitch * w;
		return(out);
	}


	inline bool Is_Rest(Pose const & p)
	{
		return(p.BodyYaw == 0.0f && p.TurretYaw == 0.0f && p.Pitch == 0.0f && p.Roll == 0.0f
			&& p.Forward == 0.0f && p.Side == 0.0f && p.Lift == 0.0f && p.GunPitch == 0.0f && !p.Walk);
	}


	/*
	 * Schedule. Each unit has its own period between pmin and pmax (from its ID) and its own
	 * phase; time is cut into slots of that period and the slot's animation starts at a point
	 * from 10 to 70 percent into it, again from the ID and the slot number. So a unit starts
	 * exactly one animation per period on average, and neighbours do not start together.
	 */
	struct Slot
	{
		long long Index;
		double Start;
	};


	inline double Period(uint32_t id, double pmin, double pmax, uint32_t salt)
	{
		return(pmin + (pmax - pmin) * Unit01(Hash(id, salt)));
	}


	inline Slot Slot_At(uint32_t id, double clock, double pmin, double pmax, uint32_t salt)
	{
		double const period = Period(id, pmin, pmax, salt);
		double const phase = period * Unit01(Hash(id, salt + 1u));
		long long const index = static_cast<long long>(std::floor((clock - phase) / period));
		double const jitter = 0.1 + 0.6 * Unit01(Hash(id ^ static_cast<uint32_t>(index * 2654435761LL), salt + 2u));
		return(Slot{index, phase + static_cast<double>(index) * period + jitter * period});
	}


	// The seed of one played animation: its direction and size.
	inline uint32_t Anim_Seed(uint32_t id, long long slot)
	{
		return(Hash(id, static_cast<uint32_t>(slot) * 0x27D4EB2Du + 7u));
	}


	constexpr uint32_t SALT_SUBTLE = 0x51u;
	constexpr uint32_t SALT_CHARACTER = 0xC4u;
	constexpr uint32_t SALT_INFANTRY = 0x1Fu;
	constexpr uint32_t SALT_GLANCE = 0x2Bu;


	/*
	 * Character pieces run in a few lanes at once. A lane is free for a start once its last piece
	 * ended and the gap has passed; Take marks the lane with the earliest end busy until end.
	 */
	constexpr int CHARACTER_LANES = 2;

	struct CharacterLanes
	{
		double End[CHARACTER_LANES] = {-1.0e9, -1.0e9};

		void Reset(void)
		{
			for (double & e : End) e = -1.0e9;
		}

		bool Free(double start, double gap) const
		{
			for (double e : End) if (start >= e + gap) return(true);
			return(false);
		}

		int Take(double end)
		{
			int lane = 0;
			for (int i = 1; i < CHARACTER_LANES; i++) if (End[i] < End[lane]) lane = i;
			End[lane] = end;
			return(lane);
		}

		void Release(int lane, double now)
		{
			if (lane >= 0 && lane < CHARACTER_LANES && now < End[lane]) End[lane] = now;
		}
	};


	/*
	 * Standing infantry shift their weight now and then: a one pixel rise of the body, never the
	 * shadow, for the middle half of INFANTRY_SHIFT seconds, once per own period (8 to 16 s) in
	 * slots of the schedule above. The result is in screen pixels, 0 or 1.
	 */
	constexpr double INFANTRY_SHIFT = 1.4;

	inline int Infantry_Lift(uint32_t id, double clock)
	{
		Slot const slot = Slot_At(id, clock, 8.0, 16.0, SALT_INFANTRY);
		double const t = (clock - slot.Start) / INFANTRY_SHIFT;
		return(Hump(static_cast<float>(t)) > 0.5f ? 1 : 0);
	}


	/*
	 * Standing infantry glance aside now and then: drawn one facing step (of eight) to one side
	 * for INFANTRY_GLANCE seconds, once per own period (12 to 24 s). The result is -1, 0 or +1
	 * facing steps; the side comes from the ID and the slot.
	 */
	constexpr double INFANTRY_GLANCE = 1.5;

	inline int Infantry_Glance(uint32_t id, double clock)
	{
		Slot const slot = Slot_At(id, clock, 12.0, 24.0, SALT_GLANCE);
		double const t = clock - slot.Start;
		if (t < 0.0 || t >= INFANTRY_GLANCE) {
			return(0);
		}
		return((Anim_Seed(id, slot.Index) & 1u) != 0 ? 1 : -1);
	}


	/*
	 * The same glance for a soldier whose sheet has pictures between the facings: it turns aside and back over
	 * INFANTRY_GLANCE_TURN seconds each. The result runs from -1 to +1 facing steps.
	 */
	constexpr double INFANTRY_GLANCE_TURN = 0.25;

	inline float Infantry_Glance_Turn(uint32_t id, double clock)
	{
		int const side = Infantry_Glance(id, clock);
		if (side == 0) {
			return(0.0f);
		}
		double const t = clock - Slot_At(id, clock, 12.0, 24.0, SALT_GLANCE).Start;
		return(static_cast<float>(side * std::clamp(std::min(t, INFANTRY_GLANCE - t) / INFANTRY_GLANCE_TURN, 0.0, 1.0)));
	}


	/*
	 * Engine side (idleanim.cpp). A draw pose is a pose resolved for one unit's drawing this
	 * frame: angles as above, TurretFacing the drawn turret's turn (body and turret yaw) as a
	 * DirType step (for choices the drawing makes by facing), the slide and lift in screen
	 * pixels, and the walk frame to show
	 * in place of the rest frame (-1 for none; WalkFrames is the cycle length it was resolved for).
	 */
	struct DrawPose
	{
		bool Active = false;
		bool Rotates = false;
		float BodyYaw = 0.0f;
		float TurretYaw = 0.0f;
		float Pitch = 0.0f;
		float Roll = 0.0f;
		int TurretFacing = 0;
		int SlideX = 0;
		int SlideY = 0;
		int Lift = 0;
		float GunPitch = 0.0f;
		float WalkPhase = 0.0f;
		bool Walk = false;

		// The frame of a walk cycle of frames frames to show, or -1.
		int Walk_Frame(int frames) const
		{
			if (!Walk || frames <= 1) {
				return(-1);
			}
			int frame = static_cast<int>(std::floor(WalkPhase * frames + 0.5f)) % frames;
			return(frame < 0 ? frame + frames : frame);
		}
	};
}

class UnitClass;
class InfantryClass;

namespace IdleAnim
{
	/*
	 * Screen pixels to raise a standing infantry unit's body this frame (0 or 1). Render use
	 * only: reads the unit, keeps no state, draws no random number.
	 */
	int Infantry_Draw_Lift(InfantryClass const & infantry);

	/*
	 * Facing steps (of eight) to turn a standing infantry unit's drawn frame by this frame: -1, 0
	 * or +1. Render use only, as above; nonzero only in a standing sequence.
	 */
	int Infantry_Draw_Glance(InfantryClass const & infantry);
	float Infantry_Draw_Glance_Turn(InfantryClass const & infantry);	// Infantry_Glance_Turn, under the same conditions.

	/*
	 * The idle pose to draw the unit with this frame; the rest pose (Active false) when the
	 * option is off, the unit is not idle or nothing is playing. Render use only: updates the
	 * presentation side table, never the unit.
	 */
	DrawPose Pose_For(UnitClass const & unit);

	// Bench only (previewfilm.cpp): starts an animation now. False when the option is off, the unit is busy or it cannot play it.
	bool Bench_Begin(UnitClass const & unit, int anim);

	/*
	 * Forgets every unit's idle state. Called with RenderInterp::Clear (scenario start, load).
	 */
	void Clear(void);
}
