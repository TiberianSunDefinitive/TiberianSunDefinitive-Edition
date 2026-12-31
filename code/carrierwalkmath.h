/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshvehicle.h"

#include <algorithm>
#include <cmath>
#include <limits>

/*
 * The way of a soldier over the ramp of a carrier (at the bow or stern). Mesh units in the space of the hull: x forward, y to the left,
 * z up from the ground it stands on. No engine types; carrierwalk.h reads the game.
 */
namespace CarrierWalkMath
{

struct Place
{
	float X = 0.0f, Y = 0.0f, Z = 0.0f;
};

struct Hull
{
	char const * Model;
	float Rear, Front, Side;
	float TipX, TipZ;			// Where the deck of the open ramp ends.
};

// The carriers whose models have a ramp.
inline constexpr Hull HULLS[] = {
	{ "APC",    -20.4f, 20.5f, 11.5f,  19.6f, 0.5f },
	{ "TDM113", -13.1f, 16.3f,  9.1f, -23.9f, 0.9f },
	{ "SAPC",   -15.4f, 27.8f, 10.1f, -19.2f, 3.0f },
	{ "MNTK",   -39.9f, 41.0f, 22.5f, -51.9f, 0.8f },
};

inline constexpr float RUNS = 45.0f;		// Mesh units a second, half as fast again as a soldier walks.
inline constexpr float WALKS = 28.0f;
inline constexpr float CLIMBS = 26.0f;
inline constexpr float TAKEN = 10.0f;		// How near he comes to the middle of the carrier in the game.
inline constexpr float HURRIES = 1.2f;		// Seconds; from then on he gets faster, so that the longest way does not take much longer.
inline constexpr float BESIDE = 3.2f;		// The room he leaves beside the hull.
inline constexpr float WITHIN = 3.0f;		// How far behind the sill his way ends.
inline constexpr float STRIDE = 33.0f;		// The way of one turn of the walking clip (InfantryFrames::Walk_Timing at a soldier's speed).


struct Carrier
{
	float SillX = 0.0f, Sill = 0.0f;		// The hinge.
	float TopX = 0.0f, Top = 0.0f;			// The upper edge of the opening.
	float TipX = 0.0f, TipZ = 0.0f;
	float Foot = 0.0f;						// Where he steps on the ground outside it.
	float BoxRear = 0.0f, BoxFront = 0.0f;	// What he has to walk round.
	float Side = 0.0f;
	float Door = 0.0f;						// Half its width.
	bool Front = false;						// True = bow ramp (+X); false = stern ramp (-X).

	float Dir(void) const { return Front ? 1.0f : -1.0f; }
};

// False for a hull that has no such ramp.
inline bool Find(char const * model, Carrier & out)
{
	GpuMeshPose::TransportDoorPlace const * const door = GpuMeshPose::Find_Transport_Door(model);
	Hull const * const hull = (model != nullptr) ? GpuMeshPose::Find_Row(HULLS, model, [](Hull const &) { return true; }) : nullptr;
	if (door == nullptr || hull == nullptr) return false;
	out.Front = door->Front;
	out.SillX = door->HingeX;
	out.Sill = door->HingeZ;
	out.TopX = door->HingeX + door->LeanX;
	out.Top = door->TopZ;
	out.TipX = hull->TipX;
	out.TipZ = hull->TipZ;
	out.Side = hull->Side + BESIDE;
	out.Door = door->HalfWidth;
	if (door->Front) {
		out.Foot = std::max(hull->TipX + 0.6f + 0.6f * hull->TipZ, hull->Front + 0.8f);
		out.BoxRear = hull->Rear - BESIDE;
		out.BoxFront = hull->Front;
	} else {
		out.Foot = hull->TipX - 0.6f - 0.6f * hull->TipZ;
		out.BoxRear = door->HingeX;
		out.BoxFront = hull->Front + BESIDE;
	}
	return true;
}


// Whether the straight way between two places of the ground misses the hull.
inline bool Free_Way(Carrier const & c, Place const & a, Place const & b)
{
	float const low[2] = { c.BoxRear + 0.05f, -c.Side + 0.05f };
	float const high[2] = { c.BoxFront - 0.05f, c.Side - 0.05f };
	float const from[2] = { a.X, a.Y };
	float const way[2] = { b.X - a.X, b.Y - a.Y };
	float in = 0.0f;
	float out = 1.0f;
	for (int k = 0; k < 2; ++k) {
		if (std::fabs(way[k]) < 1.0e-6f) {
			if (from[k] <= low[k] || from[k] >= high[k]) return true;
			continue;
		}
		float const p = (low[k] - from[k]) / way[k];
		float const q = (high[k] - from[k]) / way[k];
		in = std::max(in, std::min(p, q));
		out = std::min(out, std::max(p, q));
	}
	return in >= out;
}


// The next place on the shortest way round the hull, and how long all of it is.
inline Place Around(Carrier const & c, Place const & from, Place const & to, float & length)
{
	auto const apart = [](Place const & a, Place const & b) { return std::hypot(a.X - b.X, a.Y - b.Y); };
	auto const inside = [&c](Place const & p) { return p.X > c.BoxRear + 0.05f && p.X < c.BoxFront - 0.05f && std::fabs(p.Y) < c.Side - 0.05f; };
	length = apart(from, to);
	if (inside(from) || Free_Way(c, from, to)) return to;

	// If the goal lies slightly inside the padded margin beside or behind the hull, route around to its nearest outside edge first.
	Place goal = to;
	if (inside(to)) {
		float const d_rear = to.X - c.BoxRear;
		float const d_front = c.BoxFront - to.X;
		float const d_left = c.Side - to.Y;
		float const d_right = to.Y + c.Side;
		float const best_d = std::min({ d_rear, d_front, d_left, d_right });
		if (best_d == d_rear) goal.X = c.BoxRear;
		else if (best_d == d_front) goal.X = c.BoxFront;
		else if (best_d == d_left) goal.Y = c.Side;
		else goal.Y = -c.Side;
		if (Free_Way(c, from, goal)) return to;
	}

	Place const corner[4] = { { c.BoxRear, c.Side }, { c.BoxFront, c.Side }, { c.BoxFront, -c.Side }, { c.BoxRear, -c.Side } };
	float rest[4];
	for (int k = 0; k < 4; ++k) {
		rest[k] = Free_Way(c, corner[k], goal) ? apart(corner[k], goal) : std::numeric_limits<float>::max();
	}
	for (int turn = 0; turn < 3; ++turn) {
		for (int k = 0; k < 4; ++k) {
			for (int next : { (k + 1) % 4, (k + 3) % 4 }) {
				if (rest[next] < 1.0e6f) rest[k] = std::min(rest[k], rest[next] + apart(corner[k], corner[next]));
			}
		}
	}
	int best = -1;
	float shortest = std::numeric_limits<float>::max();
	for (int k = 0; k < 4; ++k) {
		if (rest[k] > 1.0e6f || !Free_Way(c, from, corner[k])) continue;
		float const all = apart(from, corner[k]) + rest[k];
		// He stands at this corner: on to the next one.
		if (apart(from, corner[k]) < 0.01f || all >= shortest) continue;
		shortest = all;
		best = k;
	}
	if (best < 0) return to;
	length = shortest + apart(goal, to);
	return Place{ corner[best].X, corner[best].Y, from.Z };
}


enum class Leg
{
	TO_RAMP,		// Over the ground to the foot of the ramp; there he waits until the game has taken him aboard.
	STEP_UP,
	UP,
	INSIDE,
	ABOARD,
	OUTSIDE,
	STEP_DOWN,
	DOWN,
	HOME,			// From the foot of the ramp to where he is in the game.
	THERE
};

struct Man
{
	Place At;
	Leg Way = Leg::TO_RAMP;
	float Beside = 0.0f;		// How far from the middle of the ramp he goes.
	float Age = 0.0f;			// Seconds on the ground.
	float Waits = 0.0f;			// For the door.
	float Walked = 0.0f;
	float Heads = 0.0f;			// Radians to the left of where the hull points.
	bool Aboard = false;		// In the game.
	bool Moves = false;
};


inline void Advance(Man & man, Carrier const & c, Place const & own, float dt)
{
	float const dir = c.Dir();
	Place const foot = { c.Foot, man.Beside, 0.0f };
	Place const tip = { c.TipX, man.Beside, c.TipZ };
	Place const sill = { c.SillX, man.Beside, c.Sill };
	Place const deep = { c.SillX - dir * WITHIN, man.Beside, c.Sill };
	float rest = std::clamp(dt, 0.0f, 0.25f);
	if (rest <= 0.0f) return;
	man.Moves = false;
	if (man.Waits > 0.0f) {
		float const waits = std::min(man.Waits, rest);
		man.Waits -= waits;
		rest -= waits;
	}
	bool const ground = man.Way == Leg::TO_RAMP || man.Way == Leg::HOME;
	if (ground) man.Age += rest;
	for (int turn = 0; turn < 12 && rest > 1.0e-5f; ++turn) {
		if (man.Way == Leg::ABOARD || man.Way == Leg::THERE) return;
		bool const walks = man.Way == Leg::TO_RAMP || man.Way == Leg::HOME;
		Place const goal = (man.Way == Leg::TO_RAMP || man.Way == Leg::DOWN) ? foot
			: (man.Way == Leg::STEP_UP || man.Way == Leg::STEP_DOWN) ? tip
			: (man.Way == Leg::UP || man.Way == Leg::OUTSIDE) ? sill
			: (man.Way == Leg::INSIDE) ? deep : own;
		float whole = std::sqrt((goal.X - man.At.X) * (goal.X - man.At.X) + (goal.Y - man.At.Y) * (goal.Y - man.At.Y) + (goal.Z - man.At.Z) * (goal.Z - man.At.Z));
		Place const next = walks ? Around(c, man.At, goal, whole) : goal;
		float const dx = next.X - man.At.X;
		float const dy = next.Y - man.At.Y;
		float const dz = walks ? 0.0f : next.Z - man.At.Z;
		float const away = std::sqrt(dx * dx + dy * dy + dz * dz);
		float pace = walks ? RUNS * (1.0f + 1.5f * std::max(man.Age - HURRIES, 0.0f)) : CLIMBS;
		if (man.Way == Leg::TO_RAMP && !man.Aboard) {
			// He comes to the ramp as the game takes him aboard, which it does near the middle of the carrier.
			float const left = std::max(std::hypot(own.X, own.Y) - TAKEN, 0.0f);
			pace = std::clamp(whole * WALKS / std::max(left, 1.0f), 0.7f * WALKS, RUNS);
		}
		float const step = std::min(away, pace * rest);
		if (step > 1.0e-4f) {
			float const share = step / away;
			man.At.X += dx * share;
			man.At.Y += dy * share;
			man.At.Z += (goal.Z - man.At.Z) * std::clamp(step / std::max(whole, step), 0.0f, 1.0f);
			if (std::hypot(dx, dy) > 0.02f) man.Heads = std::atan2(dy, dx);
			man.Walked += step;
			man.Moves = true;
		}
		rest -= step / pace;
		if (step < away || std::fabs(next.X - goal.X) + std::fabs(next.Y - goal.Y) > 1.0e-4f) continue;
		man.At = goal;
		switch (man.Way) {
			case Leg::TO_RAMP:
				if (!man.Aboard) return;
				man.Way = Leg::STEP_UP;
				break;
			case Leg::STEP_UP: man.Way = Leg::UP; break;
			case Leg::UP: man.Way = Leg::INSIDE; break;
			case Leg::INSIDE: man.Way = Leg::ABOARD; break;
			case Leg::OUTSIDE: man.Way = Leg::STEP_DOWN; break;
			case Leg::STEP_DOWN: man.Way = Leg::DOWN; break;
			case Leg::DOWN:
				man.Way = Leg::HOME;
				man.Age = 0.0f;
				break;
			case Leg::HOME: man.Way = Leg::THERE; break;
			default: break;
		}
	}
}


/*
 * How much of him shows. Soldiers are drawn about as tall as the hull, not as the opening, so he goes as his feet come to the sill, before his
 * head could stand out of the roof.
 */
inline float Shows(Man const & man, Carrier const & c)
{
	if (man.Way == Leg::ABOARD) return 0.0f;
	if (man.Way == Leg::TO_RAMP || man.Way == Leg::HOME || man.Way == Leg::THERE) return 1.0f;
	float const dir = c.Dir();
	float const steep = std::max(dir * (c.Foot - c.SillX), 1.0f);
	float const lean = std::max(dir * (c.TopX - c.SillX), 0.0f);
	float const span = std::max(std::min(0.6f + 0.6f * steep, 5.0f), lean > 0.1f ? (lean + 1.6f) : 0.0f);
	float const out_dist = dir * (man.At.X - c.SillX);
	float const u = std::clamp((out_dist + 0.6f) / span, 0.0f, 1.0f);
	return u * u * (3.0f - 2.0f * u);
}

// Whether the door has to stay open for him.
inline bool Needs_Door(Man const & man, Carrier const & c)
{
	if (man.Way == Leg::TO_RAMP) return c.Dir() * (man.At.X - c.SillX) > 0.0f && std::hypot(man.At.X - c.Foot, man.At.Y - man.Beside) < 12.0f;
	return man.Way != Leg::ABOARD && man.Way != Leg::HOME && man.Way != Leg::THERE;
}

}	// namespace CarrierWalkMath
