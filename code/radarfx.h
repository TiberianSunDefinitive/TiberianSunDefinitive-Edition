/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

/*
 * The HUD radar pane's power-up and collapse (manual change record radar-transition). Presentation
 * only: the timeline follows the radar's on/off state and the render clock
 * (Spawner_Render_Clock_Ms, game time in frame-checksum mode) and nothing here is saved,
 * checksummed or read by the simulation. Free of engine types so that it can be tested alone.
 */
namespace RadarFx
{
	enum Look : int
	{
		LOOK_ONLINE,		// The radar owns the pane.
		LOOK_OFFLINE,		// The steady "no signal" face.
		LOOK_POWERUP,		// Static giving way to the scope, a scan line sweeping down.
		LOOK_COLLAPSE		// The scope closing to a line, then static.
	};

	enum Cause : int
	{
		CAUSE_NONE,		// Nothing known: the face says no signal alone.
		CAUSE_NO_RADAR,
		CAUSE_LOW_POWER,
		CAUSE_JAMMED
	};

	// Time for the pane to open or close completely; a reversal part way takes the part that is left.
	unsigned constexpr POWERUP_MS = 800;
	unsigned constexpr COLLAPSE_MS = 480;

	/// Why the radar is down. A blackout or storm outranks the other two: it ends by itself and says so.
	inline Cause Cause_Of(bool jammed, bool has_building, bool low_power)
	{
		if (jammed) return(CAUSE_JAMMED);
		if (!has_building) return(CAUSE_NO_RADAR);
		if (low_power) return(CAUSE_LOW_POWER);
		return(CAUSE_NONE);
	}

	inline char const * Cause_Text(Cause cause)
	{
		switch (cause) {
			case CAUSE_NO_RADAR: return("NO RADAR BUILDING");
			case CAUSE_LOW_POWER: return("LOW POWER");
			case CAUSE_JAMMED: return("JAMMED");
			default: return(nullptr);
		}
	}

	/// How far open the pane is, 0 closed to 1 open, along a transition started at an openness.
	struct Timeline
	{
		bool Seen = false;
		bool Online = false;
		bool Moving = false;
		bool Finish = false;
		float From = 0.0f;
		unsigned Start = 0;

		/// Steps the timeline. Returns the look and, for a transition, how open the pane is.
		/// Reduced motion skips the transition: the pane changes at once.
		Look Update(bool online, unsigned now, bool reduced, float & openness)
		{
			if (!Seen) {
				Seen = true;
				Online = online;
			}
			if (online != Online) {
				float const here = Moving ? Openness_At(now) : (Online ? 1.0f : 0.0f);
				Online = online;
				From = here;
				Start = now;
				Moving = !reduced && here != (online ? 1.0f : 0.0f);
			} else if (reduced) {
				Moving = false;
			}
			if (Moving) {
				float const open = Openness_At(now);
				if (open != (Online ? 1.0f : 0.0f)) {
					openness = open;
					return(Online ? LOOK_POWERUP : LOOK_COLLAPSE);
				}
				Moving = false;
				Finish = Online;
			}
			openness = Online ? 1.0f : 0.0f;
			return(Online ? LOOK_ONLINE : LOOK_OFFLINE);
		}

		/// True once after a power-up has finished, so the radar can redraw its map.
		bool Take_Finished()
		{
			bool const finished = Finish;
			Finish = false;
			return(finished);
		}

		float Openness_At(unsigned now) const
		{
			float const target = Online ? 1.0f : 0.0f;
			float const span = target > From ? target - From : From - target;
			float const full = Online ? (float)POWERUP_MS : (float)COLLAPSE_MS;
			float const length = span * full;
			unsigned const elapsed = now - Start;
			if (length <= 0.0f || elapsed >= (unsigned)length || elapsed > 0x7FFFFFFFu) {
				return(target);
			}
			float const t = (float)elapsed / length;
			return(From + (target - From) * t);
		}
	};
}
