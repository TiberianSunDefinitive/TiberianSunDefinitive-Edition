/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Background worker thread policy, 2-class concurrency governor, and small
// bounded priority-ordered async decode pool. Keeps heavy CPU encodes (BC7,
// PSO compiles) from head-of-line blocking visible streaming assets on 4c/6c
// CPUs and keeps Win11 EcoQoS off during match load and on PsoAhead workers.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>


namespace BgThread {

// Configures the calling background worker: thread name, 64 KB stack guarantee,
// THREAD_PRIORITY_BELOW_NORMAL, background-cluster CPU sets when present, and
// Win11 EcoQoS only when allow_eco_qos is true, the topology has lower-efficiency
// background cores, and BgQuota is not in match-load mode. Never pass true for PsoAhead.
void Configure_Worker(wchar_t const * name, bool allow_eco_qos = true);

// Updates the calling worker's EcoQoS state when load mode transitions. Cheap relaxed check
// in steady state; called automatically by BgQuota::Permit.
void Sync_Eco_Qos(void);

}	// namespace BgThread


namespace BgQuota {

enum class Class : uint8_t {
	FastBg = 0,		// Terrain tiles, HD sprites, mesh/audio decode (low-latency visible assets).
	HeavyCpu = 1	// Non-preemptible 100-300 ms BC7 sign encodes and heavy offline CPU builds.
};

struct Limits {
	int FastBg = 1;
	int HeavyCpu = 1;
};

// Configures active-play and match-load concurrency caps.
void Configure(Limits play_limits, Limits load_limits);

// Configures caps from CpuTopo::Current(). Overrides: -1 = topology default, 0 = unlimited, >0 = explicit cap.
void Configure_From_Topology(int play_override = -1, int load_override = -1);

// Switches between Active Play (false) and Match Load (true) caps and EcoQoS gating.
void Set_Load_Mode(bool loading);
bool In_Load_Mode(void);

Limits Active_Limits(void);
int Active_Count(Class cls);

// RAII concurrency permit for one background work item.
class Permit {
public:
	Permit(void) = default;
	explicit Permit(Class cls);
	~Permit(void);

	Permit(Permit && other) noexcept;
	Permit & operator=(Permit && other) noexcept;
	Permit(Permit const &) = delete;
	Permit & operator=(Permit const &) = delete;

	bool Held(void) const { return(_Held); }
	Class Kind(void) const { return(_Class); }
	void Release(void);

	static Permit Try_Acquire(Class cls);

private:
	Permit(Class cls, bool held) : _Class(cls), _Held(held) {}

	Class _Class = Class::FastBg;
	bool _Held = false;
};

}	// namespace BgQuota


namespace AsyncDecode {

enum class Priority : uint8_t {
	Urgent = 0,		// Visible wrecks, active load barriers, urgent decodes.
	Normal = 1,		// Regular streaming meshes, audio/material pre-warm.
	Low = 2			// Speculative background decode.
};

// Starts the bounded worker pool (workers <= 0 picks CpuTopo::Current().AsyncDecodeWorkers).
// Returns false if already running. Submit lazily starts the pool if Start was not called yet.
bool Start(int workers = 0);

// Waits for all queued and active tasks to finish without stopping workers.
void Drain(void);

// Stops accepting new work, cancels unstarted queued tasks, waits for active tasks, and joins workers.
void Stop(void);

bool Running(void);
int Worker_Count(void);
std::size_t Pending_Count(void);

// Enqueues a task at the requested priority (FIFO within the same priority).
bool Submit(Priority priority, std::function<void(void)> fn, BgQuota::Class quota = BgQuota::Class::FastBg);

template <typename Fn, typename ... Args>
auto Submit_Future_Class(Priority priority, BgQuota::Class quota, Fn && fn, Args && ... args)
	-> std::future<std::invoke_result_t<std::decay_t<Fn>, std::decay_t<Args>...>>
{
	using ReturnType = std::invoke_result_t<std::decay_t<Fn>, std::decay_t<Args>...>;
	auto bound = [f = std::forward<Fn>(fn), tup = std::make_tuple(std::forward<Args>(args)...)](void) mutable -> ReturnType {
		return(std::apply(std::move(f), std::move(tup)));
	};
	auto task = std::make_shared<std::packaged_task<ReturnType(void)>>(std::move(bound));
	std::future<ReturnType> future = task->get_future();
	if (!Submit(priority, [task](void) { (*task)(); }, quota)) {
		// Pool could not accept the task (stopping); dropping task sets broken_promise on future.
		task.reset();
	}
	return(future);
}

template <typename Fn, typename ... Args>
auto Submit_Future(Priority priority, Fn && fn, Args && ... args)
	-> std::future<std::invoke_result_t<std::decay_t<Fn>, std::decay_t<Args>...>>
{
	return(Submit_Future_Class(priority, BgQuota::Class::FastBg, std::forward<Fn>(fn), std::forward<Args>(args)...));
}

}	// namespace AsyncDecode
