#include "renderjobs.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); _Failures++; } } while (0)


static void Test_Sizes(void)
{
	CHECK(RenderJobs::Pool_Size(0) == 0);
	CHECK(RenderJobs::Pool_Size(1) == 0);
	CHECK(RenderJobs::Pool_Size(2) == 0);
	CHECK(RenderJobs::Pool_Size(3) == 1);
	CHECK(RenderJobs::Pool_Size(8) == 6);
	CHECK(RenderJobs::Pool_Size(10) == 8);
	CHECK(RenderJobs::Pool_Size(32) == 8);
}


static void Test_Bands(void)
{
	for (int rows = 0; rows <= 300; rows += 7) {
		for (int parts = 1; parts <= 9; parts++) {
			CHECK(RenderJobs::Band_Begin(rows, parts, 0) == 0);
			CHECK(RenderJobs::Band_Begin(rows, parts, parts) == rows);
			int covered = 0;
			for (int i = 0; i < parts; i++) {
				int const begin = RenderJobs::Band_Begin(rows, parts, i);
				int const end = RenderJobs::Band_Begin(rows, parts, i + 1);
				CHECK(begin == covered);
				CHECK(end >= begin);
				covered = end;
			}
			CHECK(covered == rows);
		}
	}
}


// Each part fills its own buffer; the buffers are joined in part order.
static std::vector<int> Gather(int rows, int parts)
{
	std::vector<std::vector<int>> bands((size_t)parts);
	RenderJobs::Run(parts, [&](int part) {
		int const begin = RenderJobs::Band_Begin(rows, parts, part);
		int const end = RenderJobs::Band_Begin(rows, parts, part + 1);
		for (int row = begin; row < end; row++) {
			bands[(size_t)part].push_back(row * row + 1);
		}
	});
	std::vector<int> joined;
	for (std::vector<int> const & band : bands) {
		joined.insert(joined.end(), band.begin(), band.end());
	}
	return(joined);
}


static void Test_Serial(void)
{
	// No workers: every part runs on the caller, in order, in or out of scope.
	CHECK(RenderJobs::Worker_Count() == 0);
	CHECK(RenderJobs::Parts_For(200, 8) == 1);
	std::vector<int> order;
	std::thread::id const self = std::this_thread::get_id();
	bool same_thread = true;
	RenderJobs::Run(5, [&](int part) {
		order.push_back(part);
		same_thread = same_thread && std::this_thread::get_id() == self;
	});
	CHECK(same_thread);
	CHECK(order == std::vector<int>({ 0, 1, 2, 3, 4 }));
	RenderJobs::Run(0, [&](int) { CHECK(false); });
}


static void Test_Pool(void)
{
	std::atomic<int> started(0);
	RenderJobs::Config config;
	config.Workers = 3;
	config.On_Start = [&](int) { started.fetch_add(1); };
	CHECK(RenderJobs::Start(config));
	CHECK(!RenderJobs::Start(config));
	CHECK(RenderJobs::Worker_Count() == 3);
	CHECK(!RenderJobs::On_Worker_Thread());

	std::vector<int> const serial = Gather(203, 1);

	// Out of scope the workers are not used.
	{
		CHECK(RenderJobs::Parts_For(203, 8) == 1);
		std::thread::id const self = std::this_thread::get_id();
		std::atomic<bool> same_thread(true);
		RenderJobs::Run(4, [&](int) {
			if (std::this_thread::get_id() != self) {
				same_thread.store(false);
			}
		});
		CHECK(same_thread.load());
	}

	{
		RenderJobs::Scope scope;
		CHECK(RenderJobs::Parts_For(203, 8) == 4);
		CHECK(RenderJobs::Parts_For(15, 8) == 1);
		CHECK(RenderJobs::Parts_For(17, 8) == 2);
		CHECK(RenderJobs::Parts_For(0, 8) == 1);

		// Every part runs exactly once, whatever thread takes it, many forks in a row.
		for (int round = 0; round < 20000; round++) {
			int const parts = 1 + round % 7;
			std::vector<std::atomic<int>> hits((size_t)parts);
			RenderJobs::Run(parts, [&](int part) { hits[(size_t)part].fetch_add(1); });
			bool once = true;
			for (std::atomic<int> const & hit : hits) {
				once = once && hit.load() == 1;
			}
			if (!once) {
				CHECK(once);
				break;
			}
		}

		// The joined result is the serial result for every part count.
		for (int parts = 1; parts <= 9; parts++) {
			CHECK(Gather(203, parts) == serial);
		}

		// A Run from inside a part is serial on that part's thread.
		std::atomic<int> inner(0);
		std::atomic<int> part_count(0);
		RenderJobs::Run(4, [&](int) {
			part_count.fetch_add(1);
			CHECK(RenderJobs::Parts_For(100, 1) == 1 || !RenderJobs::On_Worker_Thread());
			RenderJobs::Run(3, [&](int) { inner.fetch_add(1); });
		});
		CHECK(part_count.load() == 4);
		CHECK(inner.load() == 12);
	}

	RenderJobs::Stop();
	CHECK(started.load() == 3);
	CHECK(RenderJobs::Worker_Count() == 0);
	RenderJobs::Stop();

	// The pool can be started again.
	config.Workers = 2;
	CHECK(RenderJobs::Start(config));
	{
		RenderJobs::Scope scope;
		CHECK(Gather(203, 3) == serial);
	}
	RenderJobs::Stop();
}


static void Test_Stop_Start_Cycles(void)
{
	std::vector<int> const serial = Gather(137, 1);

	for (int cycle = 0; cycle < 15; ++cycle) {
		std::atomic<int> started(0);
		RenderJobs::Config config;
		config.Workers = 1 + (cycle % 4);
		config.On_Start = [&](int) { started.fetch_add(1, std::memory_order_relaxed); };
		CHECK(RenderJobs::Start(config));

		// Brief pause before first Run after restart: new workers must not execute a phantom prior generation.
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		{
			RenderJobs::Scope scope;
			for (int job = 0; job < 10; ++job) {
				CHECK(Gather(137, 2 + (job % 5)) == serial);
			}
		}
		RenderJobs::Stop();
		CHECK(started.load() == config.Workers);
		CHECK(RenderJobs::Worker_Count() == 0);
	}
}


static void Test_Exception_Recovery(void)
{
	RenderJobs::Config config;
	config.Workers = 3;
	CHECK(RenderJobs::Start(config));
	std::vector<int> const serial = Gather(191, 1);

	{
		RenderJobs::Scope scope;

		// 1. Main throws while workers are actively running parts: RunGuard must drain every active worker
		// before stack-captured objects are destroyed and before _Running is cleared.
		for (int trial = 0; trial < 20; ++trial) {
			std::atomic<int> workers_in_flight(0);
			std::atomic<bool> uaf_detected(false);
			bool caught = false;
			try {
				struct StackGuard {
					std::atomic<uint32_t> Canary{ 0x5A5AA5A5u };
					~StackGuard(void) { Canary.store(0xDEADBEEFu, std::memory_order_release); }
				} local_stack;

				RenderJobs::Run(12, [&](int part) {
					if (!RenderJobs::On_Worker_Thread()) {
						// Let at least one worker enter before throwing on Main.
						if (part >= 0) {
							std::this_thread::sleep_for(std::chrono::milliseconds(1));
							throw std::runtime_error("main-throw");
						}
					} else {
						workers_in_flight.fetch_add(1, std::memory_order_acq_rel);
						std::this_thread::sleep_for(std::chrono::milliseconds(2));
						if (local_stack.Canary.load(std::memory_order_acquire) != 0x5A5AA5A5u) {
							uaf_detected.store(true, std::memory_order_relaxed);
						}
						workers_in_flight.fetch_sub(1, std::memory_order_acq_rel);
					}
				});
			} catch (std::runtime_error const & err) {
				caught = (std::string(err.what()) == "main-throw");
				CHECK(workers_in_flight.load(std::memory_order_acquire) == 0);
			}
			CHECK(caught);
			CHECK(!uaf_detected.load());
			// Pool must immediately work again after Main threw.
			CHECK(Gather(191, 4) == serial);
		}

		// 2. Worker throws: must NOT call std::terminate(), must drain all workers, and must propagate to Main.
		int worker_catches = 0;
		for (int trial = 0; trial < 20; ++trial) {
			std::atomic<int> workers_in_flight(0);
			std::atomic<bool> uaf_detected(false);
			bool caught = false;
			try {
				struct StackGuard {
					std::atomic<uint32_t> Canary{ 0x13572468u };
					~StackGuard(void) { Canary.store(0xDEADBEEFu, std::memory_order_release); }
				} local_stack;

				RenderJobs::Run(8, [&](int) {
					if (RenderJobs::On_Worker_Thread()) {
						workers_in_flight.fetch_add(1, std::memory_order_acq_rel);
						if (local_stack.Canary.load(std::memory_order_acquire) != 0x13572468u) {
							uaf_detected.store(true, std::memory_order_relaxed);
						}
						workers_in_flight.fetch_sub(1, std::memory_order_acq_rel);
						throw std::runtime_error("worker-throw");
					}
					// Slow Main slightly so a worker claims a part and throws.
					std::this_thread::sleep_for(std::chrono::milliseconds(1));
				});
			} catch (std::runtime_error const & err) {
				caught = (std::string(err.what()) == "worker-throw");
				CHECK(workers_in_flight.load(std::memory_order_acquire) == 0);
			}
			if (caught) {
				worker_catches++;
			}
			CHECK(!uaf_detected.load());
			CHECK(workers_in_flight.load(std::memory_order_acquire) == 0);
			CHECK(Gather(191, 4) == serial);
		}
		CHECK(worker_catches > 0);

		// 3. All threads throw simultaneously (race on first exception capture).
		{
			bool caught = false;
			try {
				RenderJobs::Run(8, [&](int) {
					throw std::runtime_error("multi-throw");
				});
			} catch (std::runtime_error const & err) {
				caught = (std::string(err.what()) == "multi-throw");
			}
			CHECK(caught);
			CHECK(Gather(191, 4) == serial);
		}
	}

	RenderJobs::Stop();
}


static void Test_Contention_Zero_Uaf(void)
{
	RenderJobs::Config config;
	config.Workers = 4;
	CHECK(RenderJobs::Start(config));

	std::atomic<bool> uaf_or_mismatch(false);
	{
		RenderJobs::Scope scope;
		for (int round = 0; round < 10000; ++round) {
			int const parts = 1 + (round % 12);
			std::vector<std::atomic<int>> hits((size_t)parts);
			{
				struct StackPayload {
					std::atomic<uint32_t> Canary{ 0xCAFEBABEu };
					int Round = 0;
					~StackPayload(void) { Canary.store(0xBAD0F00Du, std::memory_order_release); }
				} payload;
				payload.Round = round;

				RenderJobs::Run(parts, [&](int part) {
					if (payload.Canary.load(std::memory_order_acquire) != 0xCAFEBABEu || payload.Round != round) {
						uaf_or_mismatch.store(true, std::memory_order_relaxed);
					}
					if (part >= 0 && part < parts) {
						hits[(size_t)part].fetch_add(1, std::memory_order_relaxed);
					} else {
						uaf_or_mismatch.store(true, std::memory_order_relaxed);
					}
				});
			}
			for (std::atomic<int> const & h : hits) {
				if (h.load(std::memory_order_relaxed) != 1) {
					uaf_or_mismatch.store(true, std::memory_order_relaxed);
				}
			}
			if (uaf_or_mismatch.load(std::memory_order_relaxed)) {
				break;
			}
		}
	}
	CHECK(!uaf_or_mismatch.load());
	RenderJobs::Stop();
}


int main(void)
{
	Test_Sizes();
	Test_Bands();
	Test_Serial();
	Test_Pool();
	Test_Stop_Start_Cycles();
	Test_Exception_Recovery();
	Test_Contention_Zero_Uaf();
	if (_Failures == 0) {
		std::printf("renderjobs: all checks passed\n");
	}
	return(_Failures == 0 ? 0 : 1);
}
