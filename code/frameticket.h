/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Bookkeeping for work the renderer finishes some frames after the game asked for it. With the render
// thread the game thread is up to one frame ahead of the renderer: a read-back requested while frame K
// is built is complete once bgfx::frame() has returned K + 2 (bgfx::readTexture returns that number),
// and a screenshot file is written by the render thread some time after the request.

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>


namespace FrameTicket {

constexpr std::uint32_t READBACK_LATENCY = 2;

// Wrap-safe: has bgfx::frame() returned the ticket's frame number or a later one?
inline bool Reached(std::uint32_t completed, std::uint32_t ticket)
{
	return((std::int32_t)(completed - ticket) >= 0);
}

inline std::uint32_t Readback_Ticket(std::uint32_t submit_frame)
{
	return(submit_frame + READBACK_LATENCY);
}


// One outstanding read-back whose destination memory may not be touched until it is ready.
class Readback {
	public:
		void Arm(std::uint32_t ticket) { Ticket = ticket; Pending = true; }
		bool Is_Pending(void) const { return(Pending); }

		// True once, on the first call at or after the ticket's frame; the read-back is then idle again.
		bool Poll(std::uint32_t completed)
		{
			if (!Pending || !Reached(completed, Ticket)) {
				return(false);
			}
			Pending = false;
			return(true);
		}

	private:
		std::uint32_t Ticket = 0;
		bool Pending = false;
};


// Requests handed to the render thread in order, completed in the same order. Push on the game thread
// when asking; Take and Finish on the thread that completes it; Wait_Idle on the game thread.
template <class T>
class RequestQueue {
	public:
		void Push(T const & item)
		{
			std::lock_guard<std::mutex> lock(Lock);
			Items.push_back(item);
			Outstanding++;
		}

		bool Take(T & item)
		{
			std::lock_guard<std::mutex> lock(Lock);
			if (Items.empty()) {
				return(false);
			}
			item = Items.front();
			Items.pop_front();
			return(true);
		}

		void Finish(void)
		{
			{
				std::lock_guard<std::mutex> lock(Lock);
				if (Outstanding > 0) {
					Outstanding--;
				}
			}
			Idle.notify_all();
		}

		unsigned Pending(void)
		{
			std::lock_guard<std::mutex> lock(Lock);
			return(Outstanding);
		}

		bool Wait_Idle(std::chrono::milliseconds timeout)
		{
			std::unique_lock<std::mutex> lock(Lock);
			return(Idle.wait_for(lock, timeout, [this] { return(Outstanding == 0); }));
		}

		void Clear(void)
		{
			{
				std::lock_guard<std::mutex> lock(Lock);
				Items.clear();
				Outstanding = 0;
			}
			Idle.notify_all();
		}

	private:
		std::mutex Lock;
		std::condition_variable Idle;
		std::deque<T> Items;
		unsigned Outstanding = 0;
};

}	// namespace FrameTicket
