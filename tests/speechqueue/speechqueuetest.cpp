/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Multi-slot EVA/CABAL speech queue ordering, deduplication, and extended-line yield rules.

#include "speechqueue.h"

#include <cstdio>
#include <vector>


namespace {

using namespace SpeechQueueLogic;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Campaign_Burst_And_Win_Sequence(void)
{
	QueueState q;

	// FSGDI04 mission start queues 00-N508 and 00-N510 in one trigger, then 00-N506 10 ticks later.
	Check(q.Push(VOX_00_N508, VOX_NONE), "first intro line enters empty queue");
	Check(q.Push(VOX_00_N510, VOX_NONE), "second intro line in same trigger is preserved");
	Check(q.Push(VOX_00_N506, VOX_NONE), "third intro line 10 ticks later is preserved");
	Check(q.Count == 3, "all three intro lines stay queued in order");

	Check(q.Pop() == VOX_00_N508, "pops first intro line first");
	Check(q.Pop() == VOX_00_N510, "pops second intro line second");
	Check(q.Pop() == VOX_00_N506, "pops third intro line third");
	Check(q.Empty() && q.Pop() == VOX_NONE, "queue empties cleanly");

	// Core capture plays VOX_BUILDING_CAPTURED, then 5 ticks later 01-N400, then 5 ticks later VOX_ACCOMPLISHED.
	VoxType current = VOX_BUILDING_CAPTURED;
	Check(q.Push(VOX_01_N400, current), "CABAL online queues behind active capture line");
	Check(q.Push(VOX_ACCOMPLISHED, current), "mission accomplished queues behind CABAL online");
	Check(q.Pop() == VOX_01_N400, "CABAL online speaks right after capture line");
	Check(q.Pop() == VOX_ACCOMPLISHED, "mission accomplished speaks right after CABAL online");
}


void Test_Deduplication_And_Invalid(void)
{
	QueueState q;

	Check(!q.Push(VOX_NONE, VOX_NONE), "VOX_NONE is rejected");
	Check(!q.Push(VOX_01_N027, VOX_01_N027), "line already playing is not re-queued");
	Check(q.Push(VOX_01_N027, VOX_NONE), "queued line enters once");
	Check(!q.Push(VOX_01_N027, VOX_NONE), "duplicate line in queue is suppressed");
	Check(q.Count == 1, "only one copy remains queued");
}


void Test_Extended_Yield_And_Preemption(void)
{
	QueueState q;

	// Pending extended chatter is dropped when an original campaign or EVA line arrives.
	Check(q.Push(VOX_TECH_CAPTURED, VOX_NONE), "extended tech-captured line enters empty queue");
	Check(q.Push(VOX_ENEMY_SPOTTED, VOX_NONE), "second extended chatter line appends after first");
	Check(q.Push(VOX_01_N400, VOX_BUILDING_CAPTURED), "original line clears pending extended chatter");
	Check(q.Count == 1 && q.Front() == VOX_01_N400, "original line takes the front slot");

	// New extended chatter yields when an original line is already waiting.
	Check(!q.Push(VOX_WAR_FACTORY_LOST, VOX_NONE), "extended chatter yields behind queued original line");
	Check(q.Count == 1 && q.Front() == VOX_01_N400, "original line stays undisturbed");

	// King of the Hill ending lines carry original-line queue priority.
	Check(!Yields_In_Queue(VOX_KOTH_VICTORY) && !Yields_In_Queue(VOX_KOTH_DEFEAT), "KOTH ending lines do not yield");
	Check(q.Push(VOX_KOTH_VICTORY, VOX_NONE), "KOTH ending line queues behind original line");
	Check(q.Pop() == VOX_01_N400 && q.Pop() == VOX_KOTH_VICTORY, "non-yielding lines preserve FIFO order");
}


void Test_Capacity_And_Clear(void)
{
	QueueState q;

	std::vector<VoxType> pushed;
	for (int i = 0; i < CAPACITY + 4; i++) {
		VoxType const voice = static_cast<VoxType>(VOX_00_N000 + i);
		bool const ok = q.Push(voice, VOX_NONE);
		if (i < CAPACITY) {
			if (ok) pushed.push_back(voice);
		} else {
			Check(!ok, "queue rejects push beyond fixed capacity");
		}
	}
	Check(static_cast<int>(pushed.size()) == CAPACITY && q.Count == CAPACITY, "queue fills to exact capacity");

	q.Clear();
	Check(q.Empty() && q.Front() == VOX_NONE, "clear empties full queue");
}

}


int main(void)
{
	Test_Campaign_Burst_And_Win_Sequence();
	Test_Deduplication_And_Invalid();
	Test_Extended_Yield_And_Preemption();
	Test_Capacity_And_Clear();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
