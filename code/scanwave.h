/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The radar scan's reveal wave. A scan no longer opens its whole disc in one frame: a front travels out from the
// target over RevealWaveSeconds= (as game frames, see Wave_Frames) and the shroud opens behind it. The schedule is
// whole numbers of game frames since the scan landed, so every machine reveals the same cells on the same frame; the
// last step is the same
// MapClass::Sight_From call at the full RevealRadius that the instant scan made, so the cells revealed when the wave
// is over are exactly the cells the instant scan revealed. The front drawn on screen (rangering.cpp) is presentation.

#include <algorithm>

namespace ScanWave
{
	// The wave's length. RevealWaveSeconds= gives it in seconds (default 1, at most 3), kept as whole milliseconds.
	// When a scan lands it becomes a number of game frames, once, from the game speed in force on that frame
	// (Wave_Frames); the scan keeps that number, so a speed change during the wave does not change the wave.
	// RevealWaveFrames= overrides it with a fixed number of game frames (0 to 300; unset by default).
	constexpr int DEFAULT_MS = 1000;
	constexpr int MS_MAX = 3000;
	constexpr int FRAMES_UNSET = -1;
	constexpr int FRAMES_MAX = 300;

	// The nominal frame rate of a game speed, in frames per second as Num / Den. It reads only the game speed setting
	// and whether the game is a network game, which every peer holds alike (the speed reaches every peer at the start
	// and through the lockstep GAMESPEED event), never a measured rate or a clock.
	//   Campaign and skirmish (mainloop.cpp Paced_Tick_Ms): speed n runs a frame every n * 16 ms, 62.5 / n a second.
	//   Speed 0 (Fastest) has no frame length of its own: the pacer runs it at FASTEST_TICKS_PER_SECOND, 140 a second.
	//   Network play (queue.cpp, the frame rate the master asks for): speed 0 60, speed 1 45, speed n 60 / n a second,
	//   the most the lockstep runs at; a slow machine can lower it for everyone.
	constexpr int FASTEST_FRAMES_PER_SECOND = 140;
	constexpr int SPEED_MAX = 6;

	struct Rate
	{
		int Num;
		int Den;
	};

	constexpr Rate Nominal_Rate(int speed, bool network)
	{
		speed = std::clamp(speed, 0, SPEED_MAX);
		if (network) {
			if (speed == 0) {
				return(Rate{60, 1});
			}
			if (speed == 1) {
				return(Rate{45, 1});
			}
			return(Rate{60 / speed, 1});
		}
		if (speed == 0) {
			return(Rate{FASTEST_FRAMES_PER_SECOND, 1});
		}
		return(Rate{125, 2 * speed});
	}

	// Game frames of a wave `ms` milliseconds long at that speed, rounded to the nearest frame; a wave of any length
	// above 0 takes at least one frame, 0 ms is the instant reveal.
	constexpr int Frames_For_Ms(int ms, int speed, bool network)
	{
		ms = std::clamp(ms, 0, MS_MAX);
		if (ms == 0) {
			return(0);
		}
		Rate const rate = Nominal_Rate(speed, network);
		long long const den = 1000LL * rate.Den;
		long long const frames = ((long long)ms * rate.Num * 2 + den) / (den * 2);
		return(std::max(1, (int)frames));
	}

	// The frames a scan's wave takes: the type's RevealWaveFrames= when set, else its RevealWaveSeconds= at the speed.
	constexpr int Wave_Frames(int frames, int ms, int speed, bool network)
	{
		if (frames >= 0) {
			return(std::min(frames, FRAMES_MAX));
		}
		return(Frames_For_Ms(ms, speed, network));
	}

	// Reads RevealWaveSeconds= ("1", "1.0", "0.75", ".5") into whole milliseconds without floating point, dropping
	// any decimal after the third. Anything else (a sign, a letter, an empty value) gives `fallback`.
	constexpr int Parse_Ms(char const * text, int fallback)
	{
		if (text == nullptr) {
			return(fallback);
		}
		while (*text == ' ' || *text == '\t') {
			text++;
		}
		long long whole = 0;
		int ms = 0;
		int places = 0;
		bool digits = false;
		bool point = false;
		for (; *text != '\0' && *text != ' ' && *text != '\t' && *text != ';'; text++) {
			char const c = *text;
			if (c == '.' && !point) {
				point = true;
				continue;
			}
			if (c < '0' || c > '9') {
				return(fallback);
			}
			digits = true;
			if (!point) {
				whole = std::min(whole * 10 + (c - '0'), 1000000LL);
			} else if (places < 3) {
				ms = ms * 10 + (c - '0');
				places++;
			}
		}
		if (!digits) {
			return(fallback);
		}
		for (; places < 3; places++) {
			ms *= 10;
		}
		return((int)std::min(whole * 1000 + ms, 1000000000LL));
	}

	// RevealWaveLook=: a thin ring, or a wider field front with a trailing band.
	constexpr int LOOK_RING = 0;
	constexpr int LOOK_FIELD = 1;

	// The radius in cells that MapClass::Sight_From reveals on the frame `elapsed` frames after landing; below 1
	// reveals nothing (Sight_From ignores it). A cell Sight_From counts at radius k lies less than k + 1 cells from
	// the centre, and it is revealed once the front, (reveal + 1) * elapsed / duration cells out, has reached k + 1,
	// so it opens behind the front. From `duration` frames on it is the full radius.
	constexpr int Revealed_Radius(int elapsed, int reveal, int duration)
	{
		if (duration <= 0 || elapsed >= duration) {
			return(reveal);
		}
		if (elapsed <= 0 || reveal <= 0) {
			return(0);
		}
		return(std::clamp((reveal + 1) * elapsed / duration - 1, 0, reveal));
	}

	// Whether the wave is over on that frame: the full radius has been revealed and the scan's wave state is cleared.
	constexpr bool Is_Done(int elapsed, int duration)
	{
		return(duration <= 0 || elapsed >= duration);
	}

	// Presentation: the front's distance from the target in leptons (256 to a cell) at a fractional frame time.
	inline float Front_Leptons(float elapsed, int reveal, int duration)
	{
		if (duration <= 0) {
			return((float)((reveal + 1) * 256));
		}
		float const t = std::clamp(elapsed / (float)duration, 0.0f, 1.0f);
		return((float)((reveal + 1) * 256) * t);
	}

	// Presentation: the front's opacity, in quickly and gone after the first two thirds of the wave.
	inline float Front_Alpha(float elapsed, int duration)
	{
		if (duration <= 0) {
			return(0.0f);
		}
		float const in = std::clamp(elapsed / 2.0f, 0.0f, 1.0f);
		float const tail = (float)duration * 0.2f;
		float const out = std::clamp(((float)duration * (2.0f / 3.0f) - elapsed) / std::max(tail, 1.0f), 0.0f, 1.0f);
		return(in * out);
	}
}
