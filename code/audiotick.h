/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The silent lead-in of a DirectSound one-shot and the money counter's tick cadence. Pure: no engine types.

#include <algorithm>
#include <cstdint>


namespace AudioTick
{
	// The system DirectSound mixer starts a reused buffer at the gain and pan it last played with and glides to
	// the new ones over about 3.4 ms; the lead-in lets that glide run through silence.
	int const LEAD_IN_MS = 8;

	// Shortest real time between two starts of the money tick (the tick is 18.6 ms; the mixer starts voices on a
	// 10 ms grid).
	int64_t const TICK_INTERVAL_US = 20000;

	// A step of the figure that has not been ticked for this long is dropped (a pause, a stall, the end of a game).
	int64_t const TICK_PENDING_LIFE_US = 100000;


	// Bytes of silence ahead of a one-shot sample: whole frames, LEAD_IN_MS at the sample's rate.
	inline int Lead_In_Bytes(int rate, int block_align)
	{
		if (rate <= 0 || block_align <= 0) {
			return(0);
		}
		return((rate * LEAD_IN_MS / 1000) * block_align);
	}


	// The byte that sounds as silence: unsigned 8-bit data centres on 128.
	inline unsigned char Silence_Byte(bool is_16bit)
	{
		return(is_16bit ? 0 : 0x80);
	}


	// Bytes of silence written after a one-shot's data: up to a quarter of the buffer, never past its end.
	inline int Tail_Fill_Bytes(int buffer_size, int lead, int decoded)
	{
		int const used = lead + decoded;
		return(std::clamp(buffer_size - used, 0, buffer_size / 4));
	}


	struct TickState
	{
		bool Pending = false;		// The figure stepped and that step has not been ticked yet.
		bool Up = false;
		int64_t PendingUs = 0;
		bool Started = false;
		int64_t LastStartUs = 0;
	};


	// Records a step of the displayed figure.
	inline void Note_Step(TickState & state, bool up, int64_t now_us)
	{
		state.Pending = true;
		state.Up = up;
		state.PendingUs = now_us;
	}


	// True when a tick should start now; the start is recorded. At most one tick per step of the figure, and
	// never two starts less than TICK_INTERVAL_US apart.
	inline bool Take_Due(TickState & state, int64_t now_us)
	{
		if (!state.Pending) {
			return(false);
		}
		if (now_us - state.PendingUs > TICK_PENDING_LIFE_US) {
			state.Pending = false;
			return(false);
		}
		if (state.Started && now_us - state.LastStartUs < TICK_INTERVAL_US) {
			return(false);
		}
		state.Pending = false;
		state.Started = true;
		state.LastStartUs = now_us;
		return(true);
	}
}
