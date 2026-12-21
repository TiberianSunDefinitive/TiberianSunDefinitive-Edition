#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

// Pure helpers and recyclable priority queue for opt-in TiberiumModernQueues (#238, #240).
namespace TibQueue {

inline constexpr int REBUILD_PRIORITY_MAX = 10000;
inline constexpr int REQUEUE_DELAY_SPAN = 50;

inline unsigned int Safe_Abs_Uint(int raw_random)
{
	if (raw_random < 0) {
		return(0u - static_cast<unsigned int>(raw_random));
	}
	return(static_cast<unsigned int>(raw_random));
}

inline int Rebuild_Priority(int raw_random)
{
	return(static_cast<int>(Safe_Abs_Uint(raw_random) % static_cast<unsigned int>(REBUILD_PRIORITY_MAX + 1)));
}

inline int Requeue_Delay(int raw_random)
{
	return(static_cast<int>(Safe_Abs_Uint(raw_random) % static_cast<unsigned int>(REQUEUE_DELAY_SPAN)));
}

inline int Requeue_Spread_Priority(int frame, int raw_random)
{
	return(frame + Requeue_Delay(raw_random));
}

inline int Requeue_Growth_Priority(int frame, int raw_random)
{
	return(frame + Requeue_Delay(raw_random));
}

// Self-contained per-cell recyclable min-heap for deterministic verification without mid-game resets.
class RecyclableCellQueue {
public:
	struct Entry {
		int CellIndex = -1;
		int Priority = 0;
		uint64_t TieOrder = 0;
	};

	explicit RecyclableCellQueue(int cell_count) :
		CellCount(std::max(0, cell_count)),
		InQueue(static_cast<std::size_t>(std::max(0, cell_count)), false),
		NextTieOrder(1),
		RebuildCount(0)
	{
	}

	int Capacity(void) const { return(CellCount); }
	int Count(void) const { return(static_cast<int>(Heap.size())); }
	int Rebuilds(void) const { return(RebuildCount); }

	bool Is_Queued(int cell_index) const
	{
		if (cell_index < 0 || cell_index >= CellCount) {
			return(false);
		}
		return(InQueue[static_cast<std::size_t>(cell_index)]);
	}

	bool Push(int cell_index, int priority)
	{
		if (cell_index < 0 || cell_index >= CellCount) {
			return(false);
		}
		if (InQueue[static_cast<std::size_t>(cell_index)]) {
			return(false);
		}
		Entry entry{cell_index, priority, NextTieOrder++};
		Heap.push_back(entry);
		InQueue[static_cast<std::size_t>(cell_index)] = true;
		Sift_Up(Heap.size() - 1);
		return(true);
	}

	bool Pop(Entry & out)
	{
		if (Heap.empty()) {
			return(false);
		}
		out = Heap[0];
		if (out.CellIndex >= 0 && out.CellIndex < CellCount) {
			InQueue[static_cast<std::size_t>(out.CellIndex)] = false;
		}
		if (Heap.size() == 1) {
			Heap.pop_back();
			return(true);
		}
		Heap[0] = Heap.back();
		Heap.pop_back();
		Sift_Down(0);
		return(true);
	}

	template<class EligibleFn, class RngFn>
	void Rebuild(EligibleFn && eligible, RngFn && rng)
	{
		Heap.clear();
		std::fill(InQueue.begin(), InQueue.end(), false);
		++RebuildCount;
		for (int idx = 0; idx < CellCount; ++idx) {
			if (eligible(idx)) {
				Push(idx, Rebuild_Priority(rng()));
			}
		}
	}

	template<class SpreadPossibleFn, class DoSpreadFn, class RngFn>
	int Run_Spread_Pass(int picks, int frame, SpreadPossibleFn && possible_count, DoSpreadFn && do_spread, RngFn && rng)
	{
		int done = 0;
		Entry item;
		while (done < picks && Pop(item)) {
			int const possibilities = possible_count(item.CellIndex);
			if (possibilities <= 0) {
				continue;
			}
			do_spread(item.CellIndex);
			++done;
			if (possibilities > 1) {
				Push(item.CellIndex, Requeue_Spread_Priority(frame, rng()));
			}
		}
		return(done);
	}

	template<class CanGrowFn, class DoGrowFn, class RngFn>
	int Run_Growth_Pass(int picks, int frame, CanGrowFn && can_grow, DoGrowFn && do_grow, RngFn && rng)
	{
		int done = 0;
		Entry item;
		while (done < picks && Pop(item)) {
			if (!can_grow(item.CellIndex)) {
				continue;
			}
			bool const still_growing = do_grow(item.CellIndex);
			++done;
			if (still_growing) {
				Push(item.CellIndex, Requeue_Growth_Priority(frame, rng()));
			}
		}
		return(done);
	}

private:
	static bool Less(Entry const & a, Entry const & b)
	{
		if (a.Priority != b.Priority) {
			return(a.Priority < b.Priority);
		}
		return(a.TieOrder < b.TieOrder);
	}

	void Sift_Up(std::size_t idx)
	{
		while (idx > 0) {
			std::size_t const parent = (idx - 1) / 2;
			if (!Less(Heap[idx], Heap[parent])) {
				break;
			}
			std::swap(Heap[idx], Heap[parent]);
			idx = parent;
		}
	}

	void Sift_Down(std::size_t idx)
	{
		std::size_t const n = Heap.size();
		while (true) {
			std::size_t smallest = idx;
			std::size_t const left = idx * 2 + 1;
			std::size_t const right = left + 1;
			if (left < n && Less(Heap[left], Heap[smallest])) {
				smallest = left;
			}
			if (right < n && Less(Heap[right], Heap[smallest])) {
				smallest = right;
			}
			if (smallest == idx) {
				break;
			}
			std::swap(Heap[idx], Heap[smallest]);
			idx = smallest;
		}
	}

	int CellCount;
	std::vector<Entry> Heap;
	std::vector<bool> InQueue;
	uint64_t NextTieOrder;
	int RebuildCount;
};

}
