/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "flightattitude.h"

#include "aircraft.h"
#include "airctype.h"
#include "globals.h"
#include "object.h"
#include "renderinterp.h"
#include "spawner.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <unordered_map>


namespace
{
	// The kick a shot gives it, nose up.
	struct Kick
	{
		ObjectClass const * Owner = nullptr;	// Only compared: the number may have gone to another object.
		float Radians = 0.0f;
		double At = 0.0;
	};

	float const KICK_MOST = 0.18f;
	double const KICK_SETTLES = 14.0;	// At this rate a second.

	std::unordered_map<int, Kick> _Kicks;

	float Left_Of(Kick const & kick, double now)
	{
		return(kick.Radians * static_cast<float>(std::exp(-KICK_SETTLES * std::max(0.0, now - kick.At))));
	}
}


void FlightAttitude::Note_Fire(ObjectClass const * object, float kick_rad)
{
	if (object == nullptr || kick_rad == 0.0f || Spawner_Frame_Checksum()) {
		return;
	}
	double const now = RenderInterp::Wall_Seconds();
	if (_Kicks.size() > 64) {
		for (auto it = _Kicks.begin(); it != _Kicks.end(); ) {
			it = (now - it->second.At > 1.0) ? _Kicks.erase(it) : std::next(it);
		}
	}
	Kick & kick = _Kicks[object->ID];
	float const left = (kick.Owner == object) ? Left_Of(kick, now) : 0.0f;
	kick.Owner = object;
	kick.Radians = std::clamp(left + kick_rad, -KICK_MOST, KICK_MOST);
	kick.At = now;
}


bool FlightAttitude::Compute_Pose(AircraftClass const & air, float & out_pitch_rad, float & out_roll_rad)
{
	if (Spawner_Frame_Checksum() || air.Class == nullptr || air.Class->IsHunterSeeker) {
		return(false);
	}
	out_pitch_rad = 0.0f;
	out_roll_rad = 0.0f;
	float bob = 0.0f;
	RenderInterp::Flight_Pose(&air, out_pitch_rad, out_roll_rad, bob);
	auto const kick = _Kicks.find(air.ID);
	if (kick != _Kicks.end() && kick->second.Owner == &air) {
		out_pitch_rad -= Left_Of(kick->second, RenderInterp::Wall_Seconds());
	}
	return(true);
}


void FlightAttitude::Clear(void)
{
	_Kicks.clear();
}
