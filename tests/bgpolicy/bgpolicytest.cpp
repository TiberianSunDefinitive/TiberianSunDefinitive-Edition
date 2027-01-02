#include "bgpolicy.h"
#include "cputopo.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); _Failures++; } } while (0)


static void Test_Quota_Classes_No_Hol_Blocking(void)
{
	BgQuota::Set_Load_Mode(false);
	BgQuota::Configure(BgQuota::Limits{ 1, 1 }, BgQuota::Limits{ 3, 2 });
	CHECK(!BgQuota::In_Load_Mode());
	CHECK(BgQuota::Active_Limits().FastBg == 1);
	CHECK(BgQuota::Active_Limits().HeavyCpu == 1);

	// Saturate HeavyCpu: must NEVER block FastBg!
	BgQuota::Permit heavy = BgQuota::Permit::Try_Acquire(BgQuota::Class::HeavyCpu);
	CHECK(heavy.Held());
	CHECK(BgQuota::Active_Count(BgQuota::Class::HeavyCpu) == 1);
	CHECK(!BgQuota::Permit::Try_Acquire(BgQuota::Class::HeavyCpu).Held());

	BgQuota::Permit fast = BgQuota::Permit::Try_Acquire(BgQuota::Class::FastBg);
	CHECK(fast.Held());
	CHECK(BgQuota::Active_Count(BgQuota::Class::FastBg) == 1);
	CHECK(!BgQuota::Permit::Try_Acquire(BgQuota::Class::FastBg).Held());

	// Move semantics transfer ownership without double release.
	BgQuota::Permit moved(std::move(fast));
	CHECK(!fast.Held());
	CHECK(moved.Held());
	CHECK(BgQuota::Active_Count(BgQuota::Class::FastBg) == 1);

	BgQuota::Permit assigned;
	assigned = std::move(moved);
	CHECK(!moved.Held());
	CHECK(assigned.Held());
	assigned.Release();
	CHECK(!assigned.Held());
	CHECK(BgQuota::Active_Count(BgQuota::Class::FastBg) == 0);

	// Another FastBg still acquires immediately while HeavyCpu stays held.
	BgQuota::Permit fast2(BgQuota::Class::FastBg);
	CHECK(fast2.Held());
	fast2.Release();
	heavy.Release();
	CHECK(BgQuota::Active_Count(BgQuota::Class::HeavyCpu) == 0);
}


static void Test_Quota_Load_Mode_Wake(void)
{
	BgQuota::Set_Load_Mode(false);
	BgQuota::Configure(BgQuota::Limits{ 1, 1 }, BgQuota::Limits{ 3, 2 });

	BgQuota::Permit hold(BgQuota::Class::FastBg);
	std::atomic<int> acquired(0);
	std::atomic<bool> release_workers(false);
	std::mutex cv_mtx;
	std::condition_variable cv;

	std::vector<std::thread> waiters;
	for (int i = 0; i < 2; ++i) {
		waiters.emplace_back([&] {
			BgQuota::Permit p(BgQuota::Class::FastBg);
			acquired.fetch_add(1, std::memory_order_acq_rel);
			cv.notify_all();
			std::unique_lock<std::mutex> lock(cv_mtx);
			cv.wait(lock, [&] { return(release_workers.load(std::memory_order_acquire)); });
		});
	}

	std::this_thread::sleep_for(std::chrono::milliseconds(15));
	CHECK(acquired.load(std::memory_order_acquire) == 0);

	// Entering Match Load raises FastBg limit from 1 -> 3, waking both waiters immediately.
	BgQuota::Set_Load_Mode(true);
	CHECK(BgQuota::In_Load_Mode());
	{
		std::unique_lock<std::mutex> lock(cv_mtx);
		bool const both_woke = cv.wait_for(lock, std::chrono::seconds(2), [&] {
			return(acquired.load(std::memory_order_acquire) == 2);
		});
		CHECK(both_woke);
		CHECK(BgQuota::Active_Count(BgQuota::Class::FastBg) == 3);
		release_workers.store(true, std::memory_order_release);
	}
	cv.notify_all();
	for (std::thread & t : waiters) {
		t.join();
	}
	hold.Release();
	BgQuota::Set_Load_Mode(false);
	CHECK(BgQuota::Active_Count(BgQuota::Class::FastBg) == 0);
	CHECK(BgQuota::Active_Limits().FastBg == 1);
}


static void Test_Quota_Contention_Cap(void)
{
	BgQuota::Set_Load_Mode(false);
	BgQuota::Configure(BgQuota::Limits{ 2, 1 }, BgQuota::Limits{ 4, 2 });

	std::atomic<int> cur_fast(0);
	std::atomic<int> max_fast(0);
	std::atomic<int> cur_heavy(0);
	std::atomic<int> max_heavy(0);

	auto update_max = [](std::atomic<int> & target, int val) {
		int prev = target.load(std::memory_order_relaxed);
		while (val > prev && !target.compare_exchange_weak(prev, val, std::memory_order_relaxed)) {
		}
	};

	std::vector<std::thread> threads;
	for (int i = 0; i < 6; ++i) {
		threads.emplace_back([&] {
			for (int iter = 0; iter < 40; ++iter) {
				BgQuota::Permit p(BgQuota::Class::FastBg);
				int const now = cur_fast.fetch_add(1, std::memory_order_acq_rel) + 1;
				update_max(max_fast, now);
				std::this_thread::yield();
				cur_fast.fetch_sub(1, std::memory_order_acq_rel);
			}
		});
	}
	for (int i = 0; i < 3; ++i) {
		threads.emplace_back([&] {
			for (int iter = 0; iter < 25; ++iter) {
				BgQuota::Permit p(BgQuota::Class::HeavyCpu);
				int const now = cur_heavy.fetch_add(1, std::memory_order_acq_rel) + 1;
				update_max(max_heavy, now);
				std::this_thread::yield();
				cur_heavy.fetch_sub(1, std::memory_order_acq_rel);
			}
		});
	}
	for (std::thread & t : threads) {
		t.join();
	}

	CHECK(max_fast.load() >= 1 && max_fast.load() <= 2);
	CHECK(max_heavy.load() == 1);
	CHECK(BgQuota::Active_Count(BgQuota::Class::FastBg) == 0);
	CHECK(BgQuota::Active_Count(BgQuota::Class::HeavyCpu) == 0);
}


static void Test_BgThread_Configure(void)
{
	std::atomic<bool> priority_ok(true);

	std::thread t1([&] {
		BgThread::Configure_Worker(L"BgPolicyTest worker eco", true);
#ifdef _WIN32
		if (GetThreadPriority(GetCurrentThread()) != THREAD_PRIORITY_BELOW_NORMAL) {
			priority_ok.store(false);
		}
#endif
		BgQuota::Set_Load_Mode(true);
		BgThread::Sync_Eco_Qos();
		BgQuota::Set_Load_Mode(false);
		BgThread::Sync_Eco_Qos();
	});
	t1.join();

	std::thread t2([&] {
		BgThread::Configure_Worker(L"BgPolicyTest worker no-eco", false);
#ifdef _WIN32
		if (GetThreadPriority(GetCurrentThread()) != THREAD_PRIORITY_BELOW_NORMAL) {
			priority_ok.store(false);
		}
#endif
		BgThread::Sync_Eco_Qos();
	});
	t2.join();

	CHECK(priority_ok.load());
}


static void Test_AsyncDecode_Priority_And_Futures(void)
{
	BgQuota::Configure(BgQuota::Limits{ 4, 2 }, BgQuota::Limits{ 4, 2 });
	BgQuota::Set_Load_Mode(false);

	AsyncDecode::Stop();
	CHECK(!AsyncDecode::Running());
	CHECK(AsyncDecode::Worker_Count() == 0);

	// 1 worker makes priority dequeue order completely deterministic.
	CHECK(AsyncDecode::Start(1));
	CHECK(!AsyncDecode::Start(1));
	CHECK(AsyncDecode::Running());
	CHECK(AsyncDecode::Worker_Count() == 1);

	std::mutex gate_mtx;
	std::condition_variable gate_cv;
	bool worker_entered = false;
	bool gate_open = false;

	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Urgent, [&] {
		std::unique_lock<std::mutex> lock(gate_mtx);
		worker_entered = true;
		gate_cv.notify_all();
		gate_cv.wait(lock, [&] { return(gate_open); });
	}));

	{
		std::unique_lock<std::mutex> lock(gate_mtx);
		gate_cv.wait(lock, [&] { return(worker_entered); });
	}

	std::mutex order_mtx;
	std::vector<int> order;
	auto record = [&](int id) {
		std::lock_guard<std::mutex> lock(order_mtx);
		order.push_back(id);
	};

	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Low, [&] { record(301); }));
	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Normal, [&] { record(201); }));
	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Urgent, [&] { record(101); }));
	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Low, [&] { record(302); }));
	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Urgent, [&] { record(102); }));
	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Normal, [&] { record(202); }));
	CHECK(AsyncDecode::Pending_Count() == 6u);

	{
		std::lock_guard<std::mutex> lock(gate_mtx);
		gate_open = true;
	}
	gate_cv.notify_all();

	AsyncDecode::Drain();
	CHECK(AsyncDecode::Pending_Count() == 0u);
	CHECK(order == std::vector<int>({ 101, 102, 201, 202, 301, 302 }));

	// Move-only return type (std::unique_ptr<int>) + exception propagation via Submit_Future.
	std::future<std::unique_ptr<int>> fut = AsyncDecode::Submit_Future(
		AsyncDecode::Priority::Urgent,
		[](int a, int b) { return(std::make_unique<int>(a * b)); },
		6, 7);
	std::unique_ptr<int> val = fut.get();
	CHECK(val != nullptr && *val == 42);

	std::future<int> bad = AsyncDecode::Submit_Future(
		AsyncDecode::Priority::Normal,
		[](void) -> int { throw std::runtime_error("decode-fault"); });
	bool caught = false;
	try {
		(void)bad.get();
	} catch (std::runtime_error const & err) {
		caught = (std::string(err.what()) == "decode-fault");
	}
	CHECK(caught);

	// Stop -> Start restart + cancellation of unstarted queued tasks on Stop().
	AsyncDecode::Stop();
	CHECK(!AsyncDecode::Running());
	CHECK(AsyncDecode::Worker_Count() == 0);

	CHECK(AsyncDecode::Start(1));
	worker_entered = false;
	gate_open = false;
	CHECK(AsyncDecode::Submit(AsyncDecode::Priority::Urgent, [&] {
		std::unique_lock<std::mutex> lock(gate_mtx);
		worker_entered = true;
		gate_cv.notify_all();
		gate_cv.wait(lock, [&] { return(gate_open); });
	}));
	{
		std::unique_lock<std::mutex> lock(gate_mtx);
		gate_cv.wait(lock, [&] { return(worker_entered); });
	}

	std::future<int> cancelled = AsyncDecode::Submit_Future(AsyncDecode::Priority::Low, [](void) { return(99); });
	std::thread releaser([&] {
		std::this_thread::sleep_for(std::chrono::milliseconds(15));
		std::lock_guard<std::mutex> lock(gate_mtx);
		gate_open = true;
		gate_cv.notify_all();
	});
	AsyncDecode::Stop();
	releaser.join();

	bool broke_promise = false;
	try {
		(void)cancelled.get();
	} catch (std::future_error const &) {
		broke_promise = true;
	}
	CHECK(broke_promise);
	CHECK(!AsyncDecode::Running());
}


int main(void)
{
	Test_Quota_Classes_No_Hol_Blocking();
	Test_Quota_Load_Mode_Wake();
	Test_Quota_Contention_Cap();
	Test_BgThread_Configure();
	Test_AsyncDecode_Priority_And_Futures();
	if (_Failures == 0) {
		std::printf("bgpolicy: all checks passed\n");
	}
	return(_Failures == 0 ? 0 : 1);
}
