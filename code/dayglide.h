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

// The picture's day and night light (ion.cpp world grade). The weather director moves the scenario's ambient and
// tint in integer steps on its relight schedule, because they are saved and checked simulation state. The screen
// shows them through a DayGlide instead: render-only, read on fractional game time, so it stands still while the
// game is paused and moves with the game speed.
namespace DayGlide
{
	// A shown value that follows a value set in steps. When the target changes, it glides from what it shows at
	// that moment to the new target at a constant rate over span game frames. Steps that land span frames apart
	// therefore join into one unbroken ramp, and a sudden jump (a trigger, a load into a storm) is spread out too.
	struct Glide
	{
		float From = 0.0f;
		float To = 0.0f;
		double Start = 0.0;
		bool Primed = false;

		// The shown value at game time now (frames, fractional).
		float Value(double now, float span) const
		{
			if (!Primed) {
				return(To);
			}
			double const t = (span > 0.0f) ? (now - Start) / static_cast<double>(span) : 1.0;
			return(From + (To - From) * static_cast<float>(std::clamp(t, 0.0, 1.0)));
		}

		// Shows value at once, with nothing to glide.
		void Snap(float value, double now)
		{
			From = value;
			To = value;
			Start = now;
			Primed = true;
		}

		// Takes the target in force at game time now. Time running backwards by more than the render clock's
		// jitter (a load, a restart) snaps to it.
		void Follow(float target, double now, float span)
		{
			if (!Primed || now + 2.0 < Start) {
				Snap(target, now);
				return;
			}
			if (target != To) {
				From = Value(now, span);
				To = target;
				Start = now;
			}
		}
	};
}
