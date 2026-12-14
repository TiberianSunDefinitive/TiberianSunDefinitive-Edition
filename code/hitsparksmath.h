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
 * The arithmetic of the sharp sparks a vehicle or structure throws when a laser, railgun, energy
 * or cannon hit strikes it (hitsparks.h): which weapons spark and how, and where each spark is at
 * a given age. Free of engine types so it can be tested. Distances are leptons, times game frames;
 * every random choice is a hash of a seed, never a simulation random number.
 */
namespace HitSparksMath {

enum SparkKind : uint8_t {
	KIND_NONE = 0,
	KIND_FIRE = 1,			// Hot orange-white metal sparks that fly and fall.
	KIND_ELECTRIC = 2,		// Thin blue-white arcs that crackle round the hit.
	KIND_BOTH = 3
};

// What struck, read from the weapon, its projectile and its warhead (hitsparks.cpp fills it).
struct Shot
{
	bool Laser = false;
	bool BigLaser = false;		// Obelisk class.
	bool Railgun = false;
	bool Sonic = false;
	bool FireStream = false;	// Flame and chemical sprayers (UseFireParticles).
	bool Repair = false;		// Negative damage or a repair stream.
	bool Discharge = false;		// A Tiberium Floater's tentacle.
	bool Homing = false;		// Rockets and missiles (projectile ROT > 0).
	bool IonCannon = false;
	bool Firestorm = false;
	bool Emp = false;			// An EMP pulse disabling the object (empulse.cpp).
	bool Fire = false;			// Warhead Fire=yes (incendiary; the Ion Cannon's warhead has it too).
	bool Sparky = false;
	bool Conventional = false;
	int Damage = 0;				// The weapon's damage; the hit's when the weapon is unknown.
};

// A shell this heavy or heavier from a conventional, non-homing gun is a cannon round.
static constexpr int CANNON_DAMAGE = 30;

// The weapon table (progress-sparks-2206.md lists it per rules weapon).
inline SparkKind Kind_Of(Shot const & s)
{
	if (s.Repair || s.Sonic) {
		return KIND_NONE;
	}
	// The energy strikes come before the incendiary rule: rules.ini gives [IonCannonWH] Fire=yes.
	if (s.IonCannon || s.Firestorm || s.Emp || s.Discharge) {
		return KIND_ELECTRIC;
	}
	if (s.FireStream || s.Fire) {
		return KIND_NONE;
	}
	if (s.Railgun) {
		return KIND_BOTH;
	}
	if (s.Laser) {
		return s.BigLaser ? KIND_BOTH : KIND_FIRE;
	}
	if (s.Sparky && !s.Conventional) {
		return KIND_BOTH;		// Plasma (the Cyborg Commando's cannon), or a laser whose firer is gone.
	}
	if (s.Conventional && !s.Sparky && !s.Homing && s.Damage >= CANNON_DAMAGE) {
		return KIND_FIRE;
	}
	return KIND_NONE;			// Bullets (damagefx.cpp's ricochets), rockets, missiles, grenades, bombs, gas, flame.
}

inline bool Has_Fire(SparkKind k) { return k == KIND_FIRE || k == KIND_BOTH; }
inline bool Has_Electric(SparkKind k) { return k == KIND_ELECTRIC || k == KIND_BOTH; }

// Game frames between the bursts of a hit that keeps sparking (a beam held on its target).
static constexpr int BURST_PERIOD = 2;
static constexpr int MAX_HOLD = 30;

// How one hit sparks: streaks per burst, arcs per game frame, and how long it keeps going.
struct Plan
{
	SparkKind Kind = KIND_NONE;
	int Fire = 0;
	int Arcs = 0;
	int Hold = 1;				// Game frames it keeps sparking; 1 = one burst.
	float Speed = 1.0f;			// Scale on the streaks' speed.
	float Life = 1.0f;			// Scale on the streaks' life.
};

// level: 0 off, 1 normal, 2 strong. beam_frames: how long the beam is drawn (lasers), 0 otherwise.
inline Plan Plan_For(Shot const & s, int beam_frames, bool structure, int level)
{
	Plan p;
	p.Kind = (level > 0) ? Kind_Of(s) : KIND_NONE;
	if (p.Kind == KIND_NONE) {
		return p;
	}
	int fire = 0;
	int arcs = 0;
	int hold = 1;
	if (s.IonCannon) {
		arcs = 4; hold = 12;
	} else if (s.Firestorm) {
		arcs = 4; hold = 8;
	} else if (s.Emp) {
		arcs = 3; hold = 8;
	} else if (s.Discharge) {
		arcs = 3; hold = 4;
	} else if (s.Railgun) {
		fire = 6; arcs = 3; hold = 6;
		p.Speed = 1.25f;
	} else if (s.Laser) {
		fire = s.BigLaser ? 7 : 4;
		arcs = s.BigLaser ? 2 : 0;
		hold = std::clamp(beam_frames, 1, MAX_HOLD);
	} else if (p.Kind == KIND_BOTH) {
		fire = 6; arcs = 2; hold = 3;
	} else {
		fire = 5 + std::min(3, s.Damage / 50);	// Cannons: one burst, more off a heavier shell.
		p.Speed = 1.15f;
	}
	if (structure) {
		fire += 2;
	}
	if (level >= 2) {
		fire = (fire * 7 + 3) / 4;
		arcs = (arcs * 7 + 3) / 4;
		p.Life = 1.2f;
	}
	p.Fire = Has_Fire(p.Kind) ? fire : 0;
	p.Arcs = Has_Electric(p.Kind) ? arcs : 0;
	p.Hold = hold;
	return p;
}

// The number of bursts a hit throws over its hold.
inline int Bursts(int hold)
{
	return 1 + (std::max(1, hold) - 1) / BURST_PERIOD;
}

// The hit sits this share of the struck body's radius from its centre.
static constexpr float BODY_REACH = 0.75f;

// Where on a body a hit is placed, in the ground plane (leptons).
struct Spot
{
	bool Show = false;			// False: the shot did not strike this body (a splash victim); nothing is drawn.
	bool Splash = false;		// An area strike's victim: placed on its side facing the blast, which is where it came from.
	float T = 1.0f;				// Share of the way along the segment used (shot: start to end; splash: blast to centre).
	float X = 0.0f, Y = 0.0f;
};

// The first share t in [0, 1] of the segment (sx,sy)->(ex,ey) within r of (cx,cy); -1 when it never comes that close.
inline float Enter_T(float cx, float cy, float r, float sx, float sy, float ex, float ey)
{
	float const ox = sx - cx;
	float const oy = sy - cy;
	float const dx = ex - sx;
	float const dy = ey - sy;
	float const c = ox * ox + oy * oy - r * r;
	if (c <= 0.0f) {
		return 0.0f;
	}
	float const a = dx * dx + dy * dy;
	if (a <= 1.0f) {
		return -1.0f;
	}
	float const b = 2.0f * (ox * dx + oy * dy);
	float const disc = b * b - 4.0f * a * c;
	if (disc < 0.0f) {
		return -1.0f;
	}
	float const t0 = (-b - std::sqrt(disc)) / (2.0f * a);
	return (t0 >= 0.0f && t0 <= 1.0f) ? t0 : -1.0f;
}

/*
 * Where a shot from (sx,sy) that ended at (ex,ey) (the blast, or a beam's end) strikes a body of 'radius' round
 * (cx,cy). The body was struck when the shot ended on it: within its radius, or on a structure's footprint
 * ('on_footprint', which the caller reads from the map). The hit is then where the shot's line enters the body's
 * core (BODY_REACH of the radius), or the shot's end when the line never does. A body the shot did not end on is
 * only caught in the splash and shows nothing, so the blast point on open ground never sparks; except for an
 * 'area' strike (the Ion Cannon), whose blast is the weapon: each body in it is struck on its side facing the blast.
 */
inline Spot Place_Hit(float cx, float cy, float radius, float sx, float sy, float ex, float ey, bool on_footprint, bool area)
{
	Spot spot;
	float const r = radius * BODY_REACH;
	float const mx = ex - cx;
	float const my = ey - cy;
	bool const ended = on_footprint || (mx * mx + my * my <= radius * radius);
	if (ended) {
		float const t = Enter_T(cx, cy, r, sx, sy, ex, ey);
		spot.Show = true;
		spot.T = (t >= 0.0f) ? t : 1.0f;
		spot.X = sx + (ex - sx) * spot.T;
		spot.Y = sy + (ey - sy) * spot.T;
		return spot;
	}
	if (area) {
		float const t = Enter_T(cx, cy, r, ex, ey, cx, cy);
		spot.Show = true;
		spot.Splash = true;
		spot.T = (t >= 0.0f) ? t : 1.0f;
		spot.X = ex + (cx - ex) * spot.T;
		spot.Y = ey + (cy - ey) * spot.T;
	}
	return spot;
}

inline uint32_t Mix(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}

inline float Hash(uint32_t a, uint32_t b)
{
	return static_cast<float>(Mix(a, b) & 0xFFFFFFu) / 16777216.0f;
}

// Fire streaks: speed (leptons a frame), lift, gravity and life (frames), and the streak's length in frames of flight.
static constexpr float FIRE_SPEED_MIN = 18.0f, FIRE_SPEED_MAX = 36.0f;
static constexpr float FIRE_UP_MIN = 8.0f, FIRE_UP_MAX = 22.0f;
static constexpr float FIRE_GRAVITY = 2.6f;
static constexpr float FIRE_LIFE_MIN = 6.0f, FIRE_LIFE_MAX = 11.0f;
static constexpr float FIRE_TAIL = 1.8f;
static constexpr float FIRE_SPREAD = 1.4f;		// Half the fan round the side facing the shot (radians).

struct Point3
{
	float X = 0.0f, Y = 0.0f, Z = 0.0f;
};

struct Streak
{
	bool Live = false;
	Point3 Head;				// Offsets from the hit point.
	Point3 Tail;
	float Left = 0.0f;			// 1 at birth .. 0 at the end of its life.
};

/*
 * Streak i of a burst seeded 'seed', 'age' frames after the burst. 'facing' is the world angle (radians, atan2 of
 * Y, X) from the hit toward where the shot came from: the sparks fly back off that side.
 */
inline Streak Fire_Streak(uint32_t seed, int i, float age, float facing, float speed, float life_scale)
{
	Streak s;
	float const h1 = Hash(seed, 300u + static_cast<uint32_t>(i));
	float const h2 = Hash(seed, 400u + static_cast<uint32_t>(i));
	float const h3 = Hash(seed, 500u + static_cast<uint32_t>(i));
	float const life = (FIRE_LIFE_MIN + (FIRE_LIFE_MAX - FIRE_LIFE_MIN) * h2) * life_scale;
	if (age < 0.0f || age >= life) {
		return s;
	}
	float const ang = facing + (h1 * 2.0f - 1.0f) * FIRE_SPREAD;
	float const sp = (FIRE_SPEED_MIN + (FIRE_SPEED_MAX - FIRE_SPEED_MIN) * h3) * speed;
	float const vx = std::cos(ang) * sp;
	float const vy = std::sin(ang) * sp;
	float const vz = FIRE_UP_MIN + (FIRE_UP_MAX - FIRE_UP_MIN) * h2;
	auto at = [&](float t) {
		Point3 p;
		p.X = vx * t;
		p.Y = vy * t;
		p.Z = vz * t - 0.5f * FIRE_GRAVITY * t * t;
		return p;
	};
	s.Live = true;
	s.Head = at(age);
	s.Tail = at(std::max(0.0f, age - FIRE_TAIL));
	s.Left = 1.0f - age / life;
	return s;
}

// Electric arcs: reach (leptons), kinks, how far a kink strays sideways (share of the arc's length) and how long one arc shape holds.
static constexpr int ARC_POINTS = 5;
static constexpr float ARC_REACH_MIN = 40.0f, ARC_REACH_MAX = 110.0f;
static constexpr float ARC_JAG = 0.28f;
static constexpr float ARC_TAIL = 3.0f;			// Frames the crackle outlasts the hold.

/*
 * Arc 'arc' of a hit seeded 'seed' in game frame 'tick' of its life: ARC_POINTS offsets from the hit point, the
 * first at the hit. A new shape every game frame (the crackle); false when this arc is dark this frame.
 */
inline bool Arc_Shape(uint32_t seed, int arc, int tick, float facing, Point3 (&out)[ARC_POINTS])
{
	uint32_t const s = Mix(seed, 0xA5C3u + static_cast<uint32_t>(arc) * 977u + static_cast<uint32_t>(tick) * 131071u);
	if (Hash(s, 1u) < 0.22f) {
		return false;
	}
	float const ang = facing + (Hash(s, 2u) * 2.0f - 1.0f) * 2.2f;
	float const reach = ARC_REACH_MIN + (ARC_REACH_MAX - ARC_REACH_MIN) * Hash(s, 3u);
	float const rise = (Hash(s, 4u) * 2.0f - 0.6f) * reach * 0.6f;
	float const ux = std::cos(ang);
	float const uy = std::sin(ang);
	for (int k = 0; k < ARC_POINTS; k++) {
		float const u = static_cast<float>(k) / static_cast<float>(ARC_POINTS - 1);
		float const side = (k == 0) ? 0.0f : (Hash(s, 10u + static_cast<uint32_t>(k)) * 2.0f - 1.0f) * ARC_JAG * reach;
		float const lift = (k == 0) ? 0.0f : (Hash(s, 20u + static_cast<uint32_t>(k)) * 2.0f - 1.0f) * ARC_JAG * reach * 0.6f;
		out[k].X = ux * reach * u - uy * side;
		out[k].Y = uy * reach * u + ux * side;
		out[k].Z = rise * u + lift;
	}
	return true;
}

}
