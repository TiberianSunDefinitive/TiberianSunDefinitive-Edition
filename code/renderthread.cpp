/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "renderthread.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>


namespace RenderThread {

namespace {

std::thread _Thread;
std::atomic<bool> _Stop(false);
std::atomic<std::thread::id> _Id{ std::thread::id() };
std::atomic<std::uint64_t> _RenderedNs(0);
std::atomic<unsigned> _Rendered(0);
Config _Config;

std::mutex _Mutex;
std::condition_variable _Wake;
bool _Ready = false;


void Run_Loop(void)
{
	_Id.store(std::this_thread::get_id());
	if (_Config.On_Start) {
		_Config.On_Start();
	}

	bool first = true;
	while (!_Stop.load()) {
		auto const begin = std::chrono::steady_clock::now();
		StepResult const result = _Config.Step();

		if (first) {
			first = false;
			{
				std::lock_guard<std::mutex> lock(_Mutex);
				_Ready = true;
			}
			_Wake.notify_all();
		}

		if (result == STEP_RENDERED) {
			auto const elapsed = std::chrono::steady_clock::now() - begin;
			_RenderedNs.fetch_add((std::uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count());
			_Rendered.fetch_add(1);
		} else if (result == STEP_IDLE) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	_Id.store(std::thread::id());
}

}	// namespace


bool Start(Config const & config)
{
	if (_Thread.joinable() || !config.Step) {
		return(false);
	}

	_Config = config;
	_Stop.store(false);
	_RenderedNs.store(0);
	_Rendered.store(0);
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_Ready = false;
	}

	_Thread = std::thread(Run_Loop);

	std::unique_lock<std::mutex> lock(_Mutex);
	_Wake.wait(lock, [] { return(_Ready); });
	return(true);
}


void Stop(void)
{
	if (!_Thread.joinable()) {
		return;
	}
	_Stop.store(true);
	_Thread.join();
	_Config = Config();
}


bool Is_Running(void)
{
	return(_Thread.joinable());
}


bool On_Render_Thread(void)
{
	return(_Id.load() == std::this_thread::get_id());
}


void Take_Stats(double * rendered_ms, unsigned * rendered)
{
	std::uint64_t const ns = _RenderedNs.exchange(0);
	unsigned const count = _Rendered.exchange(0);
	if (rendered_ms != nullptr) {
		*rendered_ms = (double)ns / 1.0e6;
	}
	if (rendered != nullptr) {
		*rendered = count;
	}
}

}	// namespace RenderThread
