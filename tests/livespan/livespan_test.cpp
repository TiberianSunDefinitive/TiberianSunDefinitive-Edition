/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The used part of a fixed pool (livespan.h): a frame's walk costs what is alive, not what the pool holds.

#include "livespan.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

constexpr int POOL = 84000;

// A pool as the particle code keeps it: a live flag per entry, spawns take the lowest free entry.
struct Pool
{
	std::vector<char> Live = std::vector<char>(POOL, 0);
	LiveSpan::Span Span;
	int Visited = 0;

	int Spawn(void)
	{
		for (int i = 0; i < POOL; i++) {
			Visited++;
			if (!Live[i]) {
				Live[i] = 1;
				Span.Use(i);
				return i;
			}
		}
		return -1;
	}

	// One frame's walk: counts the live entries, ends the lives kill names.
	int Walk(std::vector<int> const & kill)
	{
		for (int k : kill) {
			Live[k] = 0;
		}
		int alive = 0;
		for (int i = 0; i < Span.End; i++) {
			Visited++;
			alive += Live[i] ? 1 : 0;
		}
		Span.Trim([&](int i) { return Live[i] != 0; });
		return alive;
	}

	int Count_All(void) const
	{
		int alive = 0;
		for (char l : Live) {
			alive += l ? 1 : 0;
		}
		return alive;
	}
};

} // namespace


int main()
{
	// An empty pool is not walked at all (the fault: three walks of all 84,000 entries a frame with nothing alive).
	Pool pool;
	pool.Visited = 0;
	Check(pool.Walk({}) == 0 && pool.Visited == 0, "an empty pool of 84,000 costs no visit");

	// The walk follows what is alive.
	for (int i = 0; i < 1500; i++) {
		pool.Spawn();
	}
	pool.Visited = 0;
	Check(pool.Walk({}) == 1500 && pool.Visited == 1500 && pool.Span.End == 1500, "1,500 alive: 1,500 visits");

	// A walk with the span sees every live entry the whole pool holds, whatever dies and is spawned again.
	bool same = true;
	unsigned rng = 12345u;
	for (int frame = 0; frame < 400 && same; frame++) {
		std::vector<int> kill;
		for (int k = 0; k < 40; k++) {
			rng = rng * 1664525u + 1013904223u;
			kill.push_back(static_cast<int>((rng >> 8) % 3000u));
		}
		int const walked = pool.Walk(kill);
		same = walked == pool.Count_All();
		for (int k = 0; k < (frame % 3) * 25; k++) {
			pool.Spawn();
		}
		bool below = true;
		for (int i = pool.Span.End; i < POOL && below; i++) {
			below = !pool.Live[i];
		}
		same = same && below;
	}
	Check(same, "400 frames of deaths and spawns: the span's walk counts every live entry, none lies past its end");

	// The end comes down again when the last entries die.
	std::vector<int> all;
	for (int i = 0; i < POOL; i++) {
		if (pool.Live[i]) {
			all.push_back(i);
		}
	}
	pool.Walk(all);
	Check(pool.Span.End == 0, "everything dead: the end is back at 0");
	LiveSpan::Span span;
	span.Use(9);
	span.Use(3);
	Check(span.End == 10, "the end is one past the highest entry used");
	span.Trim([](int i) { return i == 3; });
	Check(span.End == 4, "trimming stops at the last live entry");
	span.Reset();
	Check(span.End == 0, "reset empties it");

	// A ring: the window is the newest entries, oldest first, across the wrap.
	constexpr int CAP = 8;
	LiveSpan::Ring ring;
	int age[CAP] = {};
	bool live[CAP] = {};
	auto spawn = [&](void) { int const i = ring.Take(CAP); live[i] = true; age[i] = 0; return i; };
	Check(spawn() == 0 && spawn() == 1 && spawn() == 2 && ring.Count == 3, "a ring takes entries in order");
	Check(ring.At(0, CAP) == 0 && ring.At(2, CAP) == 2, "the window runs from the oldest to the newest");
	for (int i = 0; i < 7; i++) {
		spawn();
	}
	Check(ring.Count == CAP && ring.Next == 2 && ring.At(0, CAP) == 2 && ring.At(7, CAP) == 1, "a full ring: the window wraps and starts at the entry overwritten next");
	// Entries 2 .. 5 die: the window shrinks to the four newest.
	for (int i = 2; i <= 5; i++) {
		live[i] = false;
	}
	ring.Trim(CAP, [&](int i) { return live[i]; });
	Check(ring.Count == 4 && ring.At(0, CAP) == 6 && ring.At(3, CAP) == 1, "dead entries at the old end leave the window");
	// A dead entry in the middle stays inside it (it is skipped by the walk), and nothing live is ever outside it.
	live[7] = false;
	ring.Trim(CAP, [&](int i) { return live[i]; });
	bool inside = true;
	for (int i = 0; i < CAP; i++) {
		bool in_window = false;
		for (int k = 0; k < ring.Count; k++) {
			in_window = in_window || ring.At(k, CAP) == i;
		}
		inside = inside && (!live[i] || in_window);
	}
	Check(ring.Count == 4 && inside, "a dead entry between live ones keeps the window; every live entry is in it");
	// The same window as index ranges in rising order: what a walk of the whole pool would meet, in its order.
	int from[2], to[2];
	Check(ring.Parts(CAP, from, to) == 2 && from[0] == 0 && to[0] == 2 && from[1] == 6 && to[1] == 8, "a wrapped window is the ranges 0..1 and 6..7");
	{
		std::vector<int> order;
		for (int i = ring.Begin(CAP); i >= 0; i = ring.After(i, CAP)) {
			order.push_back(i);
		}
		Check(order == std::vector<int>({0, 1, 6, 7}), "its walk visits 0, 1, 6, 7");
	}
	{
		LiveSpan::Ring flat;
		flat.Take(CAP);
		flat.Take(CAP);
		flat.Take(CAP);
		Check(flat.Parts(CAP, from, to) == 1 && from[0] == 0 && to[0] == 3, "a window that does not wrap is one range");
		LiveSpan::Ring full;
		for (int i = 0; i < CAP + 3; i++) {
			full.Take(CAP);
		}
		int seen = 0;
		int last = -1;
		bool rising = true;
		int const parts = full.Parts(CAP, from, to);
		for (int k = 0; k < parts; k++) {
			for (int i = from[k]; i < to[k]; i++) {
				rising = rising && i > last;
				last = i;
				seen++;
			}
		}
		Check(seen == CAP && rising, "a full ring's ranges name every entry once, in rising order");
		int walked = 0;
		bool as_ranges = true;
		for (int i = full.Begin(CAP); i >= 0; i = full.After(i, CAP)) {
			as_ranges = as_ranges && i == walked;
			walked++;
		}
		Check(walked == CAP && as_ranges, "Begin and After walk the same entries in the same order");
		LiveSpan::Ring none;
		Check(none.Parts(CAP, from, to) == 0 && none.Begin(CAP) == -1, "an empty window has no range and no walk");
	}
	for (int i = 0; i < CAP; i++) {
		live[i] = false;
	}
	ring.Trim(CAP, [&](int i) { return live[i]; });
	Check(ring.Count == 0, "all dead: the window is empty");
	int const next = ring.Next;
	Check(spawn() == next && ring.Count == 1 && ring.At(0, CAP) == next, "the next spawn goes on from where the ring was");

	// A flag per id is worked out once and kept until cleared.
	LiveSpan::Flags flags;
	int calls = 0;
	auto odd = [&](int id) { return flags.Get(id, [&] { calls++; return (id & 1) != 0; }); };
	bool right = true;
	for (int round = 0; round < 50; round++) {
		for (int id = 0; id < 300; id++) {
			right = right && odd(id) == ((id & 1) != 0);
		}
	}
	Check(right && calls == 300, "15,000 questions about 300 ids: 300 answers worked out, all right");
	flags.Clear();
	calls = 0;
	Check(odd(7) && !odd(8) && calls == 2, "after a clear the answer is worked out again");
	calls = 0;
	Check(odd(-1) && odd(-1) && calls == 2, "an id below zero is answered every time and never kept");

	std::printf("%d failure%s\n", Failures, Failures == 1 ? "" : "s");
	return Failures == 0 ? 0 : 1;
}
