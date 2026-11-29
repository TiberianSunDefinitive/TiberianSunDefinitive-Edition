/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>

/// <summary>
/// The envelope that lowers the music, effects and ambience while an EVA or CABAL announcement
/// is heard. It knows nothing of the game: the caller says whether an announcement is sounding
/// or queued and how much real time passed. Presentation only.
/// </summary>
namespace AnnounceDuck {

	struct Tuning {
		float DepthDb = -8.0f;			// Music, effects and ambience at full duck.
		float VoiceDepthDb = -3.0f;		// Unit voices are ducked less.
		float AttackSeconds = 0.15f;	// Time to go from no duck to full duck.
		float ReleaseSeconds = 0.5f;	// Time to come back.
		float HoldSeconds = 0.2f;		// A gap this short between two lines keeps the duck.
	};

	struct State {
		float Amount = 0.0f;			// 0 (no duck) to 1 (full duck).
		float Hold = 0.0f;				// Seconds of duck left after the last line was heard.
	};

	/// Moves the envelope over dt seconds and returns the new amount.
	inline float Step(State & state, bool active, float dt, Tuning const & tuning = Tuning())
	{
		dt = std::clamp(dt, 0.0f, 0.5f);
		if (active) {
			state.Hold = tuning.HoldSeconds;
		} else {
			state.Hold = std::max(state.Hold - dt, 0.0f);
		}
		bool const down = active || state.Hold > 0.0f;
		if (down) {
			state.Amount = std::min(state.Amount + dt / std::max(tuning.AttackSeconds, 0.001f), 1.0f);
		} else {
			state.Amount = std::max(state.Amount - dt / std::max(tuning.ReleaseSeconds, 0.001f), 0.0f);
		}
		return(state.Amount);
	}

	/// The level multiplier at an envelope amount for a depth in decibels (negative).
	inline float Gain(float amount, float depth_db)
	{
		return(std::pow(10.0f, std::clamp(amount, 0.0f, 1.0f) * std::min(depth_db, 0.0f) / 20.0f));
	}

	inline void Reset(State & state)
	{
		state = State();
	}
}
