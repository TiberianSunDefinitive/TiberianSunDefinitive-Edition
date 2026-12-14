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
/// is heard. It knows nothing of the game: the caller says whether a voice can be heard at this
/// moment (speechenvelope.h) and how much real time passed. Presentation only.
/// </summary>
namespace AnnounceDuck {

	struct Tuning {
		float DepthDb = -8.0f;			// Music, effects and ambience at full duck.
		float VoiceDepthDb = -3.0f;		// Unit voices are ducked less.
		float AttackSeconds = 0.08f;	// Time to go from no duck to full duck.
		float ReleaseSeconds = 0.4f;	// Time to come back.
		float HoldSeconds = 0.3f;		// A gap this short between two heard lines keeps the duck.
	};

	/// The tuning at a strength from the options: 0 is no duck, 1 the full depths above.
	inline Tuning At_Strength(float strength)
	{
		Tuning tuning;
		strength = std::clamp(strength, 0.0f, 1.0f);
		tuning.DepthDb *= strength;
		tuning.VoiceDepthDb *= strength;
		return(tuning);
	}

	struct State {
		float Amount = 0.0f;			// 0 (no duck) to 1 (full duck).
		float Hold = 0.0f;				// Seconds of duck left after the last line was heard.
	};

	/// Moves the envelope over dt seconds and returns the new amount. Active is whether a voice is
	/// heard now. More says another line is waiting to play: only then does the hold keep the duck
	/// across the gap; without it the duck lets go as soon as nothing is heard.
	inline float Step(State & state, bool active, float dt, Tuning const & tuning = Tuning(), bool more = true)
	{
		dt = std::clamp(dt, 0.0f, 0.5f);
		if (active) {
			state.Hold = tuning.HoldSeconds;
		} else if (!more) {
			state.Hold = 0.0f;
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

	/// Whether the silence at the start of a line joins it to the voice heard before: that voice was
	/// heard since_heard seconds ago and this line's voice starts in until_voice seconds. A gap no
	/// longer than the bridge keeps the duck, as a pause inside one line does. Negative means unknown.
	inline bool Bridges(float since_heard, float until_voice, float bridge)
	{
		return(since_heard >= 0.0f && until_voice >= 0.0f && since_heard + until_voice <= bridge);
	}

	/// Whether the duck is to be down now: a voice is heard, or the line playing was heard and has
	/// gone quiet while another waits to follow it as soon as it ends (the silence at the end of a
	/// recording is not let up between two lines), or the next line's voice follows within the bridge.
	inline bool Holds(bool heard, bool after_voice, bool more, bool bridged = false)
	{
		return(heard || (after_voice && more) || bridged);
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

	/// The depth of the dip under a transmission or a radar movie at full strength: the original half
	/// level, 20 log10(0.5) dB.
	inline constexpr float MOVIE_DIP_DB = -6.0206f;

	/// The master volume, in percent, while a transmission or a radar movie plays. The announcer duck
	/// options govern it: off lowers nothing; on, the depth scales in decibels with the strength as the
	/// announcer duck does, so 1 is the original half level and 0 lowers nothing.
	inline int Movie_Dip_Percent(bool enabled, float strength)
	{
		if (!enabled) {
			return(100);
		}
		strength = std::clamp(strength, 0.0f, 1.0f);
		return((int)std::lround(100.0f * std::pow(10.0f, MOVIE_DIP_DB * strength / 20.0f)));
	}
}
