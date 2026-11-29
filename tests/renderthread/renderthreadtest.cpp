#include "frameticket.h"
#include "renderthread.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

static int _Failures = 0;

#define CHECK(condition) do { if (!(condition)) { std::printf("FAIL line %d: %s\n", __LINE__, #condition); _Failures++; } } while (0)


static void Test_Tickets(void)
{
	CHECK(FrameTicket::Readback_Ticket(10) == 12);
	CHECK(!FrameTicket::Reached(11, 12));
	CHECK(FrameTicket::Reached(12, 12));
	CHECK(FrameTicket::Reached(13, 12));
	// Wrap around the 32-bit frame counter.
	CHECK(FrameTicket::Reached(1, FrameTicket::Readback_Ticket(0xFFFFFFFFu)));
	CHECK(!FrameTicket::Reached(0xFFFFFFFFu, FrameTicket::Readback_Ticket(0xFFFFFFFFu)));

	FrameTicket::Readback readback;
	CHECK(!readback.Is_Pending());
	CHECK(!readback.Poll(100));
	readback.Arm(FrameTicket::Readback_Ticket(50));
	CHECK(readback.Is_Pending());
	CHECK(!readback.Poll(51));
	CHECK(readback.Poll(52));
	CHECK(!readback.Is_Pending());
	CHECK(!readback.Poll(53));
}


static void Test_Queue(void)
{
	FrameTicket::RequestQueue<int> queue;
	int item = 0;
	CHECK(!queue.Take(item));
	CHECK(queue.Wait_Idle(std::chrono::milliseconds(1)));

	queue.Push(1);
	queue.Push(2);
	CHECK(queue.Pending() == 2);
	CHECK(!queue.Wait_Idle(std::chrono::milliseconds(1)));

	std::thread worker([&queue] {
		int taken = 0;
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
		for (int expected = 1; expected <= 2; expected++) {
			CHECK(queue.Take(taken));
			CHECK(taken == expected);
			queue.Finish();
		}
	});
	CHECK(queue.Wait_Idle(std::chrono::seconds(5)));
	worker.join();
	CHECK(queue.Pending() == 0);

	queue.Push(3);
	queue.Clear();
	CHECK(queue.Pending() == 0);
	CHECK(!queue.Take(item));
}


static void Test_Thread(void)
{
	CHECK(!RenderThread::Is_Running());
	CHECK(!RenderThread::On_Render_Thread());
	CHECK(!RenderThread::Start(RenderThread::Config()));

	std::atomic<int> steps(0);
	std::atomic<bool> started(false);
	std::atomic<bool> step_on_render_thread(true);

	RenderThread::Config config;
	config.On_Start = [&started] { started.store(true); };
	config.Step = [&] {
		if (!RenderThread::On_Render_Thread()) {
			step_on_render_thread.store(false);
		}
		int const n = steps.fetch_add(1);
		if (n == 0) {
			return(RenderThread::STEP_IDLE);
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
		return(RenderThread::STEP_RENDERED);
	};

	CHECK(RenderThread::Start(config));
	CHECK(started.load());
	CHECK(steps.load() >= 1);
	CHECK(RenderThread::Is_Running());
	CHECK(!RenderThread::Start(config));
	CHECK(!RenderThread::On_Render_Thread());

	for (int wait = 0; wait < 500 && steps.load() < 5; wait++) {
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
	}
	RenderThread::Stop();
	CHECK(!RenderThread::Is_Running());
	CHECK(step_on_render_thread.load());
	CHECK(steps.load() >= 5);

	double ms = 0.0;
	unsigned rendered = 0;
	RenderThread::Take_Stats(&ms, &rendered);
	CHECK(rendered >= 3);
	CHECK(ms > 0.0);
	RenderThread::Take_Stats(&ms, &rendered);
	CHECK(rendered == 0);

	// A second start after a stop works.
	steps.store(0);
	CHECK(RenderThread::Start(config));
	RenderThread::Stop();
}


int main(void)
{
	Test_Tickets();
	Test_Queue();
	Test_Thread();
	if (_Failures == 0) {
		std::printf("renderthread: all tests passed\n");
	}
	return(_Failures == 0 ? 0 : 1);
}
