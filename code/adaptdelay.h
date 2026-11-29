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

/*
 * The host's reaction to a stall. When the wait for the other players runs long, the host asks every
 * machine for a larger input delay at once instead of waiting for the next regular timing event, and
 * keeps the regular events from lowering it again until the game has been calm for a while, then
 * lets it down a step at a time. Only the host runs this; the delay changes on every machine
 * through the TIMING event, at the same frame.
 */

class AdaptiveDelay {
public:
	static constexpr int STALL_MS = 250;			// A wait this long counts as a stall.
	static constexpr int GIVE_UP_MS = 10000;		// A longer one is a disconnect, not jitter.
	static constexpr int COOLDOWN_MS = 2000;		// Between two requests.
	static constexpr int CALM_MS = 30000;			// Without a stall before the floor starts to fall.
	static constexpr int STEP_MS = 5000;			// Per send period of fall after that.
	static constexpr int MAX_EXTRA_FRAMES = 30;		// What one stall may add.
	static constexpr int MAX_AHEAD_LIMIT = 250;

	void Reset(void)
	{
		Floor_ = 0;
		LastStallMs = 0;
		LastRequestMs = 0;
		HaveRequested = false;
		SendRate = 1;
	}

	/// Reports that a wait took wait_ms and ended at now_ms. Returns the input delay to ask for,
	/// or 0 when the current one stands.
	int On_Wait(int wait_ms, long long now_ms, int current_max_ahead, int frame_rate, int send_rate)
	{
		if (wait_ms < STALL_MS || wait_ms > GIVE_UP_MS || send_rate < 1 || frame_rate < 1) {
			return(0);
		}
		LastStallMs = now_ms;
		SendRate = send_rate;
		if (HaveRequested && now_ms - LastRequestMs < COOLDOWN_MS) {
			return(0);
		}

		int extra = (wait_ms * frame_rate + 999) / 1000;
		extra = std::min(extra, MAX_EXTRA_FRAMES);
		int target = ((current_max_ahead + extra + send_rate - 1) / send_rate) * send_rate;
		target = std::min(target, (MAX_AHEAD_LIMIT / send_rate) * send_rate);
		if (target <= current_max_ahead) {
			return(0);
		}
		Floor_ = target;
		LastRequestMs = now_ms;
		HaveRequested = true;
		return(target);
	}

	/// The smallest input delay the regular timing event may ask for now; 0 when there is none.
	int Floor(long long now_ms)
	{
		if (Floor_ > 0 && now_ms - LastStallMs > CALM_MS) {
			long long const steps = 1 + (now_ms - LastStallMs - CALM_MS) / STEP_MS;
			long long const lowered = Floor_ - steps * SendRate;
			if (lowered <= 0) {
				Floor_ = 0;
			} else {
				return(static_cast<int>(lowered));
			}
		}
		return(Floor_);
	}

private:
	int Floor_ = 0;
	long long LastStallMs = 0;
	long long LastRequestMs = 0;
	bool HaveRequested = false;
	int SendRate = 1;
};
