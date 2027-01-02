/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "renderjobs.h"
#include "mainthread.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <thread>
#include <utility>
#include <vector>

#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
#include <immintrin.h>
#endif


namespace RenderJobs {

namespace {

// Gate word bit layout:
//   bits 63..16 (48 bits): monotonic job generation
//   bit  15:               OPEN (1 while workers may enter the current job)
//   bit  14:               STOP (1 while the pool is shutting down)
//   bits 13..0  (14 bits): active worker count currently inside Take_Parts()
constexpr uint64_t GATE_ACTIVE_MASK = 0x3FFFu;
constexpr uint64_t GATE_STOP_BIT = uint64_t(1) << 14;
constexpr uint64_t GATE_OPEN_BIT = uint64_t(1) << 15;
constexpr unsigned GATE_GEN_SHIFT = 16u;
constexpr uint64_t GATE_GEN_MASK = (uint64_t(1) << 48) - 1u;

constexpr uint64_t Make_Gate(uint64_t gen, bool open, bool stop, uint32_t active)
{
	return(((gen & GATE_GEN_MASK) << GATE_GEN_SHIFT)
		| (open ? GATE_OPEN_BIT : 0u)
		| (stop ? GATE_STOP_BIT : 0u)
		| (static_cast<uint64_t>(active) & GATE_ACTIVE_MASK));
}

constexpr uint64_t Gate_Gen(uint64_t state)
{
	return(state >> GATE_GEN_SHIFT);
}

constexpr uint32_t Gate_Active(uint64_t state)
{
	return(static_cast<uint32_t>(state & GATE_ACTIVE_MASK));
}

constexpr bool Gate_Is_Open(uint64_t state)
{
	return((state & GATE_OPEN_BIT) != 0u);
}

constexpr bool Gate_Is_Stop(uint64_t state)
{
	return((state & GATE_STOP_BIT) != 0u);
}

inline void Cpu_Pause(void)
{
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
	_mm_pause();
#endif
}


// Never destroyed: an exit that skips Stop must not meet the destructor of a running thread.
std::vector<std::thread> & _Threads = *new std::vector<std::thread>;
Config _Config;

// Dedicated cache lines prevent false sharing between read-only job parameters,
// the hot atomic ticket counter, the worker wake epoch, and the active/entry gate.
struct alignas(64) JobLine {
	std::function<void(int)> const * Fn = nullptr;
	int Parts = 0;
};

struct alignas(64) TicketLine {
	std::atomic<int> Next{ 0 };
};

struct alignas(64) WakeLine {
	std::atomic<uint32_t> Epoch{ 0u };
};

struct alignas(64) GateLine {
	std::atomic<uint64_t> State{ 0u };
};

struct alignas(64) ExceptionLine {
	std::atomic<bool> Claimed{ false };
	std::atomic<bool> Ready{ false };
	std::exception_ptr Error;
};

JobLine _Job;
TicketLine _Ticket;
WakeLine _Wake;
GateLine _Gate;
ExceptionLine _Exc;

uint64_t _LocalGen = 0u;
int _ScopeDepth = 0;
bool _Running = false;
thread_local bool _IsWorker = false;
std::atomic<unsigned> _JobsRun(0);
std::atomic<unsigned> _PartsRun(0);
std::atomic<std::uint64_t> _WorkerBusyNs(0);
std::atomic<int> _ActiveWorkers(0);


void Record_Worker_Exception(std::exception_ptr exc)
{
	bool expected = false;
	if (_Exc.Claimed.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
		_Exc.Error = std::move(exc);
		_Exc.Ready.store(true, std::memory_order_release);
	}
}


void Take_Parts(void)
{
	int const parts = _Job.Parts;
	std::function<void(int)> const * const fn = _Job.Fn;
	for (;;) {
		int const part = _Ticket.Next.fetch_add(1, std::memory_order_relaxed);
		if (part >= parts) {
			return;
		}
		_PartsRun.fetch_add(1, std::memory_order_relaxed);
		(*fn)(part);
	}
}


void Worker_Loop(int index, uint64_t start_gen)
{
	_IsWorker = true;
	if (_Config.On_Start) {
		_Config.On_Start(index);
	}

	uint64_t seen_gen = start_gen;
	for (;;) {
		uint32_t const wake_before = _Wake.Epoch.load(std::memory_order_acquire);
		uint64_t state = _Gate.State.load(std::memory_order_acquire);
		if (Gate_Is_Stop(state)) {
			return;
		}

		bool entered = false;
		while (Gate_Is_Open(state) && Gate_Gen(state) != seen_gen) {
			if (Gate_Is_Stop(state)) {
				return;
			}
			if (_Gate.State.compare_exchange_weak(
					state, state + 1u, std::memory_order_acq_rel, std::memory_order_acquire)) {
				seen_gen = Gate_Gen(state);
				entered = true;
				break;
			}
		}
		if (entered) {
			_ActiveWorkers.fetch_add(1, std::memory_order_relaxed);
			auto const begin = std::chrono::steady_clock::now();
			try {
				Take_Parts();
			} catch (...) {
				// Stop claiming parts and deliver the first worker exception to Main after the barrier.
				_Ticket.Next.store(_Job.Parts, std::memory_order_relaxed);
				Record_Worker_Exception(std::current_exception());
			}
			auto const elapsed = std::chrono::steady_clock::now() - begin;
			_WorkerBusyNs.fetch_add(static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count()), std::memory_order_relaxed);
			_ActiveWorkers.fetch_sub(1, std::memory_order_relaxed);
			uint64_t const prev = _Gate.State.fetch_sub(1u, std::memory_order_acq_rel);
			if (Gate_Active(prev) == 1u && !Gate_Is_Open(prev)) {
				_Gate.State.notify_one();
			}
			continue;
		}

		// Park directly without post-job worker spinning.
		_Wake.Epoch.wait(wake_before, std::memory_order_acquire);
	}
}


// Closes job entry and drains all active workers before unwinding caller stack state or resetting _Running.
struct RunGuard {
	std::exception_ptr & OutWorkerError;
	bool MainThrew = true;

	explicit RunGuard(std::exception_ptr & out_worker_error)
		: OutWorkerError(out_worker_error)
	{
	}

	~RunGuard(void)
	{
		if (MainThrew) {
			_Ticket.Next.store(_Job.Parts, std::memory_order_relaxed);
		}

		uint64_t state = _Gate.State.fetch_and(~GATE_OPEN_BIT, std::memory_order_acq_rel);
		state &= ~GATE_OPEN_BIT;

		// Brief Main-only pause before kernel wait when a worker is microseconds from finishing.
		for (int spins = 0; spins < 64 && Gate_Active(state) > 0u; ++spins) {
			Cpu_Pause();
			state = _Gate.State.load(std::memory_order_acquire);
		}
		while (Gate_Active(state) > 0u) {
			_Gate.State.wait(state, std::memory_order_acquire);
			state = _Gate.State.load(std::memory_order_acquire);
		}

		if (!MainThrew && _Exc.Ready.load(std::memory_order_acquire)) {
			OutWorkerError = std::move(_Exc.Error);
		}
		_Exc.Error = nullptr;
		_Exc.Claimed.store(false, std::memory_order_relaxed);
		_Exc.Ready.store(false, std::memory_order_relaxed);

		_Job.Fn = nullptr;
		_Job.Parts = 0;
		_Running = false;
	}
};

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
	MAIN_THREAD_ASSERT("RenderJobs::Start");
	if (!_Threads.empty() || config.Workers <= 0) {
		return(false);
	}
	_Config = config;
	_Gate.State.store(Make_Gate(_LocalGen, false, false, 0u), std::memory_order_release);

	uint64_t const start_gen = _LocalGen;
	_Threads.reserve((std::size_t)config.Workers);
	for (int i = 0; i < config.Workers; i++) {
		_Threads.emplace_back(Worker_Loop, i, start_gen);
	}
	return(true);
}


void Stop(void)
{
	MAIN_THREAD_ASSERT("RenderJobs::Stop");
	if (_Threads.empty()) {
		return;
	}
	_Gate.State.fetch_or(GATE_STOP_BIT, std::memory_order_acq_rel);
	_Wake.Epoch.fetch_add(1u, std::memory_order_acq_rel);
	_Wake.Epoch.notify_all();
	for (std::thread & thread : _Threads) {
		thread.join();
	}
	_Threads.clear();
	_Config = Config();
	_Gate.State.store(Make_Gate(_LocalGen, false, false, 0u), std::memory_order_release);
}


int Worker_Count(void)
{
	return((int)_Threads.size());
}


bool On_Worker_Thread(void)
{
	return(_IsWorker);
}


void Take_Stats(Stats & out)
{
	out.Jobs = _JobsRun.exchange(0, std::memory_order_relaxed);
	out.Parts = _PartsRun.exchange(0, std::memory_order_relaxed);
	out.BusyMs = static_cast<double>(_WorkerBusyNs.exchange(0, std::memory_order_relaxed)) / 1.0e6;
	out.ActiveWorkers = _ActiveWorkers.load(std::memory_order_relaxed);
	out.TotalWorkers = static_cast<int>(_Threads.size());
}


Scope::Scope(void)
{
	MAIN_THREAD_ASSERT("RenderJobs::Scope");
	_ScopeDepth++;
}


Scope::~Scope(void)
{
	MAIN_THREAD_ASSERT("RenderJobs::~Scope");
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
	if (_IsWorker) {
		for (int part = 0; part < parts; part++) {
			fn(part);
		}
		return;
	}
	MAIN_THREAD_ASSERT("RenderJobs::Run");
	if (parts == 1 || _Threads.empty() || _ScopeDepth <= 0 || _Running) {
		for (int part = 0; part < parts; part++) {
			fn(part);
		}
		return;
	}

	_JobsRun.fetch_add(1, std::memory_order_relaxed);
	_Running = true;
	_Job.Fn = &fn;
	_Job.Parts = parts;
	_Ticket.Next.store(0, std::memory_order_relaxed);
	_Exc.Error = nullptr;
	_Exc.Claimed.store(false, std::memory_order_relaxed);
	_Exc.Ready.store(false, std::memory_order_relaxed);

	_LocalGen = (_LocalGen + 1u) & GATE_GEN_MASK;
	if (_LocalGen == 0u) {
		_LocalGen = 1u;
	}
	_Gate.State.store(Make_Gate(_LocalGen, true, false, 0u), std::memory_order_release);
	_Wake.Epoch.fetch_add(1u, std::memory_order_release);
	_Wake.Epoch.notify_all();

	std::exception_ptr worker_error;
	{
		RunGuard guard(worker_error);
		Take_Parts();
		guard.MainThrew = false;
	}
	if (worker_error) {
		std::rethrow_exception(worker_error);
	}
}

}	// namespace RenderJobs
