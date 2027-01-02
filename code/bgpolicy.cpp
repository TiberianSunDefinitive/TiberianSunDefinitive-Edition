/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bgpolicy.h"
#include "cputopo.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cwchar>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif


namespace {

constexpr int UNLIMITED_QUOTA = 64;

std::atomic<bool> _LoadMode(false);
std::atomic<uint32_t> _LoadEpoch(1u);

thread_local bool _TlsConfigured = false;
thread_local bool _TlsAllowEco = false;
thread_local bool _TlsEcoActive = false;
thread_local uint32_t _TlsSeenEpoch = 0u;


struct QuotaSlot {
	std::mutex Mutex;
	std::condition_variable Cv;
	int Active = 0;
	int PlayLimit = 0;
	int LoadLimit = 0;
};

struct QuotaState {
	std::array<QuotaSlot, 2> Slots;
	std::atomic<bool> Configured{ false };
};

QuotaState & Quota(void)
{
	static QuotaState & state = *new QuotaState;
	return(state);
}


void Ensure_Quota_Configured(void)
{
	if (!Quota().Configured.load(std::memory_order_acquire)) {
		BgQuota::Configure_From_Topology(-1, -1);
	}
}


int Slot_Index(BgQuota::Class cls)
{
	return(cls == BgQuota::Class::HeavyCpu ? 1 : 0);
}


int Current_Limit_Locked(QuotaSlot const & slot)
{
	int const raw = _LoadMode.load(std::memory_order_acquire) ? slot.LoadLimit : slot.PlayLimit;
	return(std::max(1, raw));
}


struct DecodeTask {
	std::function<void(void)> Fn;
	BgQuota::Class Quota = BgQuota::Class::FastBg;
};

struct DecodePoolState {
	std::mutex Mutex;
	std::condition_variable WorkCv;
	std::condition_variable IdleCv;
	std::array<std::deque<DecodeTask>, 3> Queues;
	std::vector<std::thread> Threads;
	int ActiveTasks = 0;
	bool Running = false;
	bool Stopping = false;
};

DecodePoolState & Pool(void)
{
	// Never destroyed at process exit so an abnormal exit cannot meet ~std::thread().
	static DecodePoolState & state = *new DecodePoolState;
	return(state);
}


std::size_t Priority_Index(AsyncDecode::Priority priority)
{
	switch (priority) {
		case AsyncDecode::Priority::Urgent:	return(0u);
		case AsyncDecode::Priority::Normal:	return(1u);
		default:							return(2u);
	}
}


std::size_t Queued_Count_Locked(DecodePoolState const & pool)
{
	return(pool.Queues[0].size() + pool.Queues[1].size() + pool.Queues[2].size());
}


void Decode_Worker_Loop(int index)
{
	wchar_t name[48];
	std::swprintf(name, 48, L"OpenTS async decode %d", index);
	BgThread::Configure_Worker(name, true);

	DecodePoolState & pool = Pool();
	for (;;) {
		DecodeTask task;
		{
			std::unique_lock<std::mutex> lock(pool.Mutex);
			pool.WorkCv.wait(lock, [&] { return(pool.Stopping || Queued_Count_Locked(pool) > 0u); });
			if (pool.Stopping) {
				return;
			}
			for (std::deque<DecodeTask> & q : pool.Queues) {
				if (!q.empty()) {
					task = std::move(q.front());
					q.pop_front();
					break;
				}
			}
			pool.ActiveTasks++;
		}

		try {
			BgQuota::Permit const permit(task.Quota);
			if (task.Fn) {
				task.Fn();
			}
		} catch (...) {
			// Void Submit tasks swallow exceptions; Submit_Future captures them into its std::future.
		}

		// Destroy captured functors outside the mutex before signaling idle.
		task.Fn = nullptr;

		{
			std::lock_guard<std::mutex> lock(pool.Mutex);
			pool.ActiveTasks--;
			if (pool.ActiveTasks == 0 && Queued_Count_Locked(pool) == 0u) {
				pool.IdleCv.notify_all();
			}
		}
	}
}

}	// namespace


namespace BgThread {

void Configure_Worker(wchar_t const * name, bool allow_eco_qos)
{
	CpuTopo::Set_Thread_Name(name);
	CpuTopo::Set_Thread_Stack_Guarantee(64u * 1024u);

#ifdef _WIN32
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif

	CpuTopo::Apply_Background_Cpu_Sets();

	_TlsConfigured = true;
	_TlsAllowEco = allow_eco_qos;
	_TlsSeenEpoch = _LoadEpoch.load(std::memory_order_acquire);

	bool const want_eco = allow_eco_qos && !_LoadMode.load(std::memory_order_acquire) && CpuTopo::Current().AllowPlayEcoQos;
	CpuTopo::Set_Thread_Eco_Qos(want_eco);
	_TlsEcoActive = want_eco;
}


void Sync_Eco_Qos(void)
{
	if (!_TlsConfigured || !_TlsAllowEco) {
		return;
	}
	uint32_t const epoch = _LoadEpoch.load(std::memory_order_acquire);
	if (epoch == _TlsSeenEpoch) {
		return;
	}
	_TlsSeenEpoch = epoch;
	bool const want_eco = !_LoadMode.load(std::memory_order_acquire) && CpuTopo::Current().AllowPlayEcoQos;
	if (want_eco != _TlsEcoActive) {
		CpuTopo::Set_Thread_Eco_Qos(want_eco);
		_TlsEcoActive = want_eco;
	}
}

}	// namespace BgThread


namespace BgQuota {

void Configure(Limits play_limits, Limits load_limits)
{
	QuotaState & state = Quota();
	int const play_fast = std::max(1, play_limits.FastBg);
	int const play_heavy = std::max(1, play_limits.HeavyCpu);
	int const load_fast = std::max(1, load_limits.FastBg);
	int const load_heavy = std::max(1, load_limits.HeavyCpu);

	{
		std::lock_guard<std::mutex> lock(state.Slots[0].Mutex);
		state.Slots[0].PlayLimit = play_fast;
		state.Slots[0].LoadLimit = load_fast;
	}
	state.Slots[0].Cv.notify_all();

	{
		std::lock_guard<std::mutex> lock(state.Slots[1].Mutex);
		state.Slots[1].PlayLimit = play_heavy;
		state.Slots[1].LoadLimit = load_heavy;
	}
	state.Slots[1].Cv.notify_all();

	state.Configured.store(true, std::memory_order_release);
}


void Configure_From_Topology(int play_override, int load_override)
{
	CpuTopo::Plan const topo = CpuTopo::Current();

	Limits play;
	if (play_override == 0) {
		play.FastBg = UNLIMITED_QUOTA;
		play.HeavyCpu = UNLIMITED_QUOTA;
	} else if (play_override > 0) {
		play.FastBg = std::clamp(play_override, 1, UNLIMITED_QUOTA);
		play.HeavyCpu = std::clamp(play_override / 2, 1, play.FastBg);
	} else {
		play.FastBg = topo.FastBgPlay;
		play.HeavyCpu = topo.HeavyCpuPlay;
	}

	Limits load;
	if (load_override == 0) {
		load.FastBg = UNLIMITED_QUOTA;
		load.HeavyCpu = UNLIMITED_QUOTA;
	} else if (load_override > 0) {
		load.FastBg = std::clamp(load_override, 1, UNLIMITED_QUOTA);
		load.HeavyCpu = std::clamp(load_override, 1, UNLIMITED_QUOTA);
	} else {
		load.FastBg = topo.FastBgLoad;
		load.HeavyCpu = topo.HeavyCpuLoad;
	}

	Configure(play, load);
}


void Set_Load_Mode(bool loading)
{
	bool const prev = _LoadMode.exchange(loading, std::memory_order_acq_rel);
	if (prev == loading) {
		return;
	}
	_LoadEpoch.fetch_add(1u, std::memory_order_release);
	QuotaState & state = Quota();
	for (QuotaSlot & slot : state.Slots) {
		std::lock_guard<std::mutex> lock(slot.Mutex);
		slot.Cv.notify_all();
	}
}


bool In_Load_Mode(void)
{
	return(_LoadMode.load(std::memory_order_acquire));
}


Limits Active_Limits(void)
{
	Ensure_Quota_Configured();
	QuotaState & state = Quota();
	Limits out;
	{
		std::lock_guard<std::mutex> lock(state.Slots[0].Mutex);
		out.FastBg = Current_Limit_Locked(state.Slots[0]);
	}
	{
		std::lock_guard<std::mutex> lock(state.Slots[1].Mutex);
		out.HeavyCpu = Current_Limit_Locked(state.Slots[1]);
	}
	return(out);
}


int Active_Count(Class cls)
{
	QuotaSlot & slot = Quota().Slots[static_cast<std::size_t>(Slot_Index(cls))];
	std::lock_guard<std::mutex> lock(slot.Mutex);
	return(slot.Active);
}


Permit::Permit(Class cls)
	: _Class(cls)
	, _Held(false)
{
	Ensure_Quota_Configured();
	BgThread::Sync_Eco_Qos();
	QuotaSlot & slot = Quota().Slots[static_cast<std::size_t>(Slot_Index(cls))];
	{
		std::unique_lock<std::mutex> lock(slot.Mutex);
		slot.Cv.wait(lock, [&] { return(slot.Active < Current_Limit_Locked(slot)); });
		slot.Active++;
	}
	_Held = true;
	BgThread::Sync_Eco_Qos();
}


Permit::~Permit(void)
{
	Release();
}


Permit::Permit(Permit && other) noexcept
	: _Class(other._Class)
	, _Held(other._Held)
{
	other._Held = false;
}


Permit & Permit::operator=(Permit && other) noexcept
{
	if (this != &other) {
		Release();
		_Class = other._Class;
		_Held = other._Held;
		other._Held = false;
	}
	return(*this);
}


void Permit::Release(void)
{
	if (!_Held) {
		return;
	}
	_Held = false;
	QuotaSlot & slot = Quota().Slots[static_cast<std::size_t>(Slot_Index(_Class))];
	{
		std::lock_guard<std::mutex> lock(slot.Mutex);
		slot.Active--;
	}
	slot.Cv.notify_one();
}


Permit Permit::Try_Acquire(Class cls)
{
	Ensure_Quota_Configured();
	BgThread::Sync_Eco_Qos();
	QuotaSlot & slot = Quota().Slots[static_cast<std::size_t>(Slot_Index(cls))];
	std::lock_guard<std::mutex> lock(slot.Mutex);
	if (slot.Active < Current_Limit_Locked(slot)) {
		slot.Active++;
		return(Permit(cls, true));
	}
	return(Permit());
}

}	// namespace BgQuota


namespace AsyncDecode {

bool Start(int workers)
{
	DecodePoolState & pool = Pool();
	std::lock_guard<std::mutex> lock(pool.Mutex);
	if (pool.Running || pool.Stopping) {
		return(false);
	}
	int const count = workers > 0 ? std::clamp(workers, 1, 16) : std::clamp(CpuTopo::Current().AsyncDecodeWorkers, 1, 16);
	pool.Stopping = false;
	pool.Running = true;
	pool.Threads.reserve(static_cast<std::size_t>(count));
	for (int i = 0; i < count; ++i) {
		pool.Threads.emplace_back(Decode_Worker_Loop, i);
	}
	return(true);
}


void Drain(void)
{
	DecodePoolState & pool = Pool();
	std::unique_lock<std::mutex> lock(pool.Mutex);
	pool.IdleCv.wait(lock, [&] { return(pool.ActiveTasks == 0 && Queued_Count_Locked(pool) == 0u); });
}


void Stop(void)
{
	DecodePoolState & pool = Pool();
	std::vector<std::thread> joining;
	std::vector<DecodeTask> dropped;
	{
		std::lock_guard<std::mutex> lock(pool.Mutex);
		if (!pool.Running && pool.Threads.empty()) {
			return;
		}
		pool.Stopping = true;
		for (std::deque<DecodeTask> & q : pool.Queues) {
			while (!q.empty()) {
				dropped.push_back(std::move(q.front()));
				q.pop_front();
			}
		}
		joining.swap(pool.Threads);
	}
	pool.WorkCv.notify_all();

	// Drop queued tasks outside the lock so broken_promise wakes any waiters cleanly.
	dropped.clear();

	for (std::thread & t : joining) {
		if (t.joinable()) {
			t.join();
		}
	}

	{
		std::lock_guard<std::mutex> lock(pool.Mutex);
		pool.Running = false;
		pool.Stopping = false;
		pool.IdleCv.notify_all();
	}
}


bool Running(void)
{
	DecodePoolState & pool = Pool();
	std::lock_guard<std::mutex> lock(pool.Mutex);
	return(pool.Running && !pool.Stopping);
}


int Worker_Count(void)
{
	DecodePoolState & pool = Pool();
	std::lock_guard<std::mutex> lock(pool.Mutex);
	return(static_cast<int>(pool.Threads.size()));
}


std::size_t Pending_Count(void)
{
	DecodePoolState & pool = Pool();
	std::lock_guard<std::mutex> lock(pool.Mutex);
	return(Queued_Count_Locked(pool));
}


bool Submit(Priority priority, std::function<void(void)> fn, BgQuota::Class quota)
{
	if (!fn) {
		return(false);
	}
	DecodePoolState & pool = Pool();
	{
		std::lock_guard<std::mutex> lock(pool.Mutex);
		if (pool.Stopping) {
			return(false);
		}
		if (!pool.Running) {
			int const count = std::clamp(CpuTopo::Current().AsyncDecodeWorkers, 1, 16);
			pool.Running = true;
			pool.Threads.reserve(static_cast<std::size_t>(count));
			for (int i = 0; i < count; ++i) {
				pool.Threads.emplace_back(Decode_Worker_Loop, i);
			}
		}
		pool.Queues[Priority_Index(priority)].push_back(DecodeTask{ std::move(fn), quota });
	}
	pool.WorkCv.notify_one();
	return(true);
}

}	// namespace AsyncDecode
