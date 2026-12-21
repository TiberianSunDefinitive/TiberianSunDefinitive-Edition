#include "tibqueue.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

struct Lcg {
	uint32_t State = 0x12345678u;
	int Next(void)
	{
		State = State * 1664525u + 1013904223u;
		return(static_cast<int>(State));
	}
};

std::string Read_File(char const * rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return(std::string());
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

void Test_Priority_Ranges(void)
{
	int const edges[] = {
		std::numeric_limits<int>::min(),
		std::numeric_limits<int>::min() + 1,
		-10002,
		-10001,
		-10000,
		-50,
		-49,
		-1,
		0,
		1,
		49,
		50,
		10000,
		10001,
		std::numeric_limits<int>::max()
	};
	for (int v : edges) {
		int const rp = TibQueue::Rebuild_Priority(v);
		Check(rp >= 0 && rp <= 10000, "rebuild priority stays in [0, 10000]");
		int const sp = TibQueue::Requeue_Spread_Priority(1234, v);
		Check(sp >= 1234 && sp <= 1283, "spread requeue priority stays in [Frame, Frame+49]");
		int const gp = TibQueue::Requeue_Growth_Priority(5678, v);
		Check(gp >= 5678 && gp <= 5727, "growth requeue priority stays in [Frame, Frame+49]");
	}
	Check(TibQueue::Requeue_Spread_Priority(900, 0) == 900, "spread requeue priority never drops to 0 when Frame > 0");
	Check(TibQueue::Requeue_Growth_Priority(900, 0) == 900, "growth requeue priority never drops to 0 when Frame > 0");

	Lcg rng_a{42u};
	Lcg rng_b{42u};
	TibQueue::RecyclableCellQueue qa(64);
	TibQueue::RecyclableCellQueue qb(64);
	qa.Rebuild([](int i) { return((i % 3) == 0); }, [&] { return(rng_a.Next()); });
	qb.Rebuild([](int i) { return((i % 3) == 0); }, [&] { return(rng_b.Next()); });
	Check(qa.Count() == qb.Count() && qa.Count() == 22, "peer rebuilds yield identical queue counts");
	TibQueue::RecyclableCellQueue::Entry ea, eb;
	bool same_order = true;
	while (qa.Pop(ea) && qb.Pop(eb)) {
		if (ea.CellIndex != eb.CellIndex || ea.Priority != eb.Priority) {
			same_order = false;
			break;
		}
		if (ea.Priority < 0 || ea.Priority > 10000) {
			same_order = false;
			break;
		}
	}
	Check(same_order && qa.Count() == 0 && qb.Count() == 0, "peers produce identical rebuild order and priorities");
}

void Test_Dead_Entries_And_Recycling(void)
{
	TibQueue::RecyclableCellQueue growth(16);
	growth.Push(0, 1);
	growth.Push(1, 2);
	growth.Push(2, 3);
	growth.Push(3, 4);
	Check(!growth.Push(1, 0), "duplicate cell push rejected");

	std::vector<int> alive = {0, 0, 1, 1};
	std::vector<int> grown;
	Lcg rng{99u};
	int const done = growth.Run_Growth_Pass(
		2,
		500,
		[&](int idx) { return(alive[static_cast<std::size_t>(idx)] != 0); },
		[&](int idx) {
			grown.push_back(idx);
			return(false);
		},
		[&] { return(rng.Next()); });
	Check(done == 2, "dead growth entries spend zero picks");
	Check(grown.size() == 2 && grown[0] == 2 && grown[1] == 3, "live cells after dead entries are processed");
	Check(!growth.Is_Queued(0) && !growth.Is_Queued(1), "dead entries clear queued flag so re-germination works");
	Check(growth.Push(0, 510), "cleared dead cell can be re-queued");

	// Long stress run: 60,000 push/pop/requeue cycles on 64-cell capacity with zero mid-game rebuilds.
	TibQueue::RecyclableCellQueue spread(64);
	Lcg srng{777u};
	spread.Rebuild([](int i) { return(i < 32); }, [&] { return(srng.Next()); });
	int const initial_rebuilds = spread.Rebuilds();
	int frame = 100;
	for (int cycle = 0; cycle < 60000; ++cycle) {
		int const picks = (cycle % 3) + 1;
		spread.Run_Spread_Pass(
			picks,
			frame,
			[](int idx) { return((idx & 1) == 0 ? 2 : 1); },
			[](int) {},
			[&] { return(srng.Next()); });
		spread.Push(cycle % 64, TibQueue::Requeue_Spread_Priority(frame, srng.Next()));
		if ((cycle % 10) == 0) {
			++frame;
		}
	}
	Check(spread.Rebuilds() == initial_rebuilds, "60k cycles trigger zero mid-game rebuilds");
	Check(spread.Count() <= spread.Capacity(), "recyclable queue count never exceeds map cell capacity");

	TibQueue::RecyclableCellQueue::Entry prev{};
	bool has_prev = false;
	bool sorted = true;
	TibQueue::RecyclableCellQueue::Entry cur{};
	while (spread.Pop(cur)) {
		if (has_prev && cur.Priority < prev.Priority) {
			sorted = false;
			break;
		}
		prev = cur;
		has_prev = true;
	}
	Check(sorted, "min-heap ordering remains valid after 60k cycles");
}

void Test_Source_Contracts(void)
{
	std::string const rules_h = Read_File("code/rules.h");
	std::string const rules_cpp = Read_File("code/rules.cpp");
	std::string const tib_cpp = Read_File("code/tiberium.cpp");

	Check(rules_h.find("IsTiberiumModernQueues") != std::string::npos, "RulesClass declares IsTiberiumModernQueues");
	Check(rules_cpp.find("\"TiberiumModernQueues\"") != std::string::npos, "RulesClass reads TiberiumModernQueues");
	Check(rules_cpp.find("SaveStamps::Modern_Queues_And_Start_Options") != std::string::npos, "RulesClass serializes under 0x000262");

	Check(tib_cpp.find("Modern_Tiberium_Queues()") != std::string::npos, "tiberium.cpp gates modern queues behind opt-in");
	Check(tib_cpp.find("Original_Tiberium_Passes()") != std::string::npos, "tiberium.cpp keeps legacy Original_Tiberium_Passes branch");
	Check(tib_cpp.find("TibQueue::Rebuild_Priority") != std::string::npos, "tiberium.cpp uses 0..10000 rebuild priority");
	Check(tib_cpp.find("TibQueue::Requeue_Spread_Priority") != std::string::npos, "tiberium.cpp uses Frame..Frame+49 spread requeue");
	Check(tib_cpp.find("TibQueue::Requeue_Growth_Priority") != std::string::npos, "tiberium.cpp uses Frame..Frame+49 growth requeue");
	Check(tib_cpp.find("map_cells + 1 : map_cells") != std::string::npos, "tiberium.cpp reserves full map capacity for recyclable heap");
}

}

int main(void)
{
	Test_Priority_Ranges();
	Test_Dead_Entries_And_Recycling();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "TibQueueTest FAILED (%d failures)\n", g_failures);
		return(EXIT_FAILURE);
	}
	std::printf("TibQueueTest PASSED\n");
	return(EXIT_SUCCESS);
}
