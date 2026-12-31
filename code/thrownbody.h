/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "infantryphysics.h"

#include <algorithm>
#include <cmath>
#include <vector>

/*
 * Which of the dead a blast throws, and the flight of one who is a picture (infantryphysicsfx.h); one with a model is a Doll
 * (ragdoll.h). For drawing only: floating point, and nothing the simulation may read. No engine types; unit-tested. Places are in
 * leptons, speeds in leptons per tick.
 */
namespace ThrownBody
{
	inline constexpr float GRAVITY = 5.5f;
	inline constexpr float AIR_KEEP = 0.985f;
	inline constexpr float BOUNCE_SPEED = 6.0f;		// He bounces once, if he comes down faster than this.
	inline constexpr float RISE_MOST = 34.0f;		// About one height level up.
	inline constexpr float STEP_MOST = 52.0f;		// Half a level: higher ground stops him, and he falls over a deeper edge.
	inline constexpr int TICKS_MOST = 200;
	inline constexpr int SINK_TICKS = 10;
	inline constexpr float SINK_DEPTH = 64.0f;
	inline constexpr int FALL_TICKS = 6;			// Nobody falls over faster, however short his flight.

	// How the simulation let him die.
	struct Death
	{
		int InfantryDeath = 0;
		bool Tumbles = false;		// Shot out of the air: he falls by himself.
		bool Webbed = false;
		bool InPod = false;
	};

	// The burning and the electrocuted die in an animation of their own.
	inline bool Is_Thrown(Death const & death)
	{
		return(death.InfantryDeath != 4 && death.InfantryDeath != 5 && !death.Tumbles && !death.Webbed && !death.InPod);
	}

	// The upward speed of a dead man. The knockback of a living one hardly leaves the ground.
	inline float Rise(float vx, float vy, float vz)
	{
		return(std::max(vz, std::min(1.1f * std::sqrt(vx * vx + vy * vy), RISE_MOST)));
	}

	struct Ground
	{
		float Z = 0.0f;
		bool Bridge = false;		// Z is the deck's.
		bool Solid = false;			// A structure, a wall or the end of the map.
		bool Water = false;
		bool Ice = false;
		bool Wet = false;
	};

	struct Place
	{
		float X = 0.0f;
		float Y = 0.0f;
		float Z = 0.0f;
		bool Bridge = false;
	};

	struct Flight
	{
		std::vector<Place> Path;	// One place a tick, the first where he was hit.
		int Touch = 0;				// The tick he comes down in.
		bool Sunk = false;			// In water, and under it at the end.

		int Rest(void) const {return(static_cast<int>(Path.size()) - 1);}

		Place At(float tick) const
		{
			float const at = std::clamp(tick, 0.0f, static_cast<float>(Rest()));
			int const from = static_cast<int>(at);
			int const to = std::min(from + 1, Rest());
			float const share = at - static_cast<float>(from);
			Place place = Path[from];
			place.X += (Path[to].X - place.X) * share;
			place.Y += (Path[to].Y - place.Y) * share;
			place.Z += (Path[to].Z - place.Z) * share;
			return(place);
		}
	};

	// ground_at(x, y, on_bridge) tells the Ground of a place.
	template<class GroundAt>
	Flight Fly(Place const & start, float vx, float vy, float vz, GroundAt ground_at)
	{
		Flight flight;
		flight.Path.push_back(start);
		Place at = start;
		bool in_air = true;
		bool bounced = false;

		auto const cell = [](float v) {return(static_cast<int>(std::floor(v / static_cast<float>(InfantryPhysics::CELL_LEPTONS))));};
		auto const move = [&]() {
			float const x = at.X + vx;
			float const y = at.Y + vy;
			if (cell(x) != cell(at.X) || cell(y) != cell(at.Y)) {
				Ground const next = ground_at(x, y, at.Bridge);
				if (next.Solid || next.Z > at.Z + STEP_MOST) {
					vx = vy = 0.0f;
					return;
				}
			}
			at.X = x;
			at.Y = y;
		};

		while (static_cast<int>(flight.Path.size()) <= TICKS_MOST) {
			if (in_air) {
				vz -= GRAVITY;
				vx *= AIR_KEEP;
				vy *= AIR_KEEP;
				move();
				at.Z += vz;
			} else {
				Ground const under = ground_at(at.X, at.Y, at.Bridge);
				float const slowing = under.Ice ? 0.40f : (under.Wet ? 0.85f : 1.35f);
				float const speed = std::sqrt(vx * vx + vy * vy);
				if (speed <= slowing) {
					break;
				}
				vx *= (speed - slowing) / speed;
				vy *= (speed - slowing) / speed;
				move();
			}

			Ground const ground = ground_at(at.X, at.Y, at.Bridge);
			at.Bridge = ground.Bridge;
			bool const down = in_air ? (at.Z <= ground.Z) : (at.Z <= ground.Z + STEP_MOST);
			if (!down) {
				vz = in_air ? vz : 0.0f;
				in_air = true;
				flight.Path.push_back(at);
				continue;
			}
			at.Z = ground.Z;
			flight.Path.push_back(at);
			if (in_air && vz > 0.0f) {
				continue;		// Still on his way up, over rising ground.
			}
			if (flight.Touch == 0) {
				flight.Touch = flight.Rest();
			}
			if (ground.Water) {
				flight.Sunk = true;
				for (int k = 0; k < SINK_TICKS; k++) {
					at.Z -= SINK_DEPTH / static_cast<float>(SINK_TICKS);
					flight.Path.push_back(at);
				}
				break;
			}
			if (in_air && !bounced && vz < -BOUNCE_SPEED) {
				bounced = true;
				vz *= -0.30f;
				vx *= 0.65f;
				vy *= 0.65f;
			} else {
				in_air = false;
			}
		}
		while (flight.Rest() < FALL_TICKS) {
			flight.Path.push_back(at);
		}
		return(flight);
	}
}
