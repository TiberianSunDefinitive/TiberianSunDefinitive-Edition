/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "renderjobs.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>


namespace RenderJobs {

namespace {

// Never destroyed: an exit that skips Stop must not meet the destructor of a running thread.
std::vector<std::thread> & _Threads = *new std::vector<std::thread>;
Config _Config;

std::mutex _Mutex;
std::condition_variable _Work;		// A job was published, or the pool is stopping.
std::condition_variable _Done;		// A worker left the job.
bool _Stop = false;
std::uint64_t _Generation = 0;
int _Active = 0;					// Workers that have taken up the current job and not left it yet.

// The job. Written only under _Mutex while no worker is active; read by workers only while active.
std::function<void(int)> const * _Fn = nullptr;
int _Parts = 0;
std::atomic<int> _Next(0);

int _ScopeDepth = 0;
bool _Running = false;
thread_local bool _IsWorker = false;


void Take_Parts(void)
{
	for (;;) {
		int const part = _Next.fetch_add(1, std::memory_order_relaxed);
		if (part >= _Parts) {
			return;
		}
		(*_Fn)(part);
	}
}


void Worker_Loop(int index)
{
	_IsWorker = true;
	if (_Config.On_Start) {
		_Config.On_Start(index);
	}

	std::uint64_t seen = 0;
	for (;;) {
		{
			std::unique_lock<std::mutex> lock(_Mutex);
			_Work.wait(lock, [&] { return(_Stop || _Generation != seen); });
			if (_Stop) {
				return;
			}
			seen = _Generation;
			_Active++;
		}
		Take_Parts();
		{
			std::lock_guard<std::mutex> lock(_Mutex);
			_Active--;
		}
		_Done.notify_all();
	}
}

}	// namespace


int Pool_Size(unsigned hardware_threads)
{
	if (hardware_threads <= 2) {
		return(0);
	}
	return((int)std::min<unsigned>(hardware_threads - 2, 8));
}


unsigned Hardware_Threads(void)
{
	return(std::thread::hardware_concurrency());
}


bool Start(Config const & config)
{
	if (!_Threads.empty() || config.Workers <= 0) {
		return(false);
	}
	_Config = config;
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_Stop = false;
	}
	_Threads.reserve((std::size_t)config.Workers);
	for (int i = 0; i < config.Workers; i++) {
		_Threads.emplace_back(Worker_Loop, i);
	}
	return(true);
}


void Stop(void)
{
	if (_Threads.empty()) {
		return;
	}
	{
		std::lock_guard<std::mutex> lock(_Mutex);
		_Stop = true;
	}
	_Work.notify_all();
	for (std::thread & thread : _Threads) {
		thread.join();
	}
	_Threads.clear();
	_Config = Config();
}


int Worker_Count(void)
{
	return((int)_Threads.size());
}


bool On_Worker_Thread(void)
{
	return(_IsWorker);
}


Scope::Scope(void)
{
	_ScopeDepth++;
}


Scope::~Scope(void)
{
	_ScopeDepth--;
}


int Parts_For(int rows, int min_rows_per_part, int parts_per_thread)
{
	if (_IsWorker || _Threads.empty() || _ScopeDepth <= 0 || _Running || rows <= 0) {
		return(1);
	}
	int const by_rows = rows / std::max(1, min_rows_per_part);
	return(std::clamp(by_rows, 1, ((int)_Threads.size() + 1) * parts_per_thread));
}


int Band_Begin(int rows, int parts, int index)
{
	if (parts <= 0 || index <= 0) {
		return(0);
	}
	if (index >= parts) {
		return(rows);
	}
	return((int)((std::int64_t)rows * index / parts));
}


void Run(int parts, std::function<void(int)> const & fn)
{
	if (parts <= 0) {
		return;
	}
	if (_IsWorker || parts == 1 || _Threads.empty() || _ScopeDepth <= 0 || _Running) {
		for (int part = 0; part < parts; part++) {
			fn(part);
		}
		return;
	}

	_Running = true;
	{
		std::unique_lock<std::mutex> lock(_Mutex);
		// A worker that woke late for the last job may still be looking at it.
		_Done.wait(lock, [] { return(_Active == 0); });
		_Fn = &fn;
		_Parts = parts;
		_Next.store(0, std::memory_order_relaxed);
		_Generation++;
	}
	_Work.notify_all();

	Take_Parts();

	{
		std::unique_lock<std::mutex> lock(_Mutex);
		_Done.wait(lock, [] { return(_Active == 0); });
		_Fn = nullptr;
		_Parts = 0;
	}
	_Running = false;
}

}	// namespace RenderJobs
