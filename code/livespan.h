/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <vector>

/*
 * The part of a fixed pool that is in use, so that a frame's walk over the pool costs what is alive and not
 * what the pool could hold. Render-only bookkeeping: the pools themselves stay plain arrays with a live flag.
 */
namespace LiveSpan {

// A pool filled from its start (a spawn takes the lowest free entry): every live entry lies below End.
struct Span
{
	int End = 0;

	// Entry index has just been made live.
	constexpr void Use(int index)
	{
		if (index >= End) {
			End = index + 1;
		}
	}

	// Drops the dead entries at the end; live(index) tells whether an entry is alive. Call after a walk that ends lives.
	template <typename Live>
	constexpr void Trim(Live && live)
	{
		while (End > 0 && !live(End - 1)) {
			--End;
		}
	}

	constexpr void Reset(void)
	{
		End = 0;
	}
};

/*
 * A pool written as a ring (each spawn takes the entry after the last one, the oldest is overwritten): every live
 * entry lies in the Count entries that end before Next. At(0 .. Count - 1) names them oldest first; Parts, or Begin and After,
 * give the same entries in rising index order, which is the order a walk of the whole pool has.
 */
struct Ring
{
	int Next = 0;
	int Count = 0;

	// Takes the entry for a spawn and returns its index.
	constexpr int Take(int capacity)
	{
		int const index = Next;
		Next = (Next + 1) % capacity;
		if (Count < capacity) {
			++Count;
		}
		return index;
	}

	// Pool index of the k-th entry of the window.
	constexpr int At(int k, int capacity) const
	{
		return ((Next - Count + k) % capacity + capacity) % capacity;
	}

	// The window as index ranges [from[k], to[k]) in rising order; returns how many (0, 1 or 2).
	constexpr int Parts(int capacity, int (&from)[2], int (&to)[2]) const
	{
		from[0] = to[0] = from[1] = to[1] = 0;
		if (Count <= 0) {
			return 0;
		}
		int const start = At(0, capacity);
		if (start + Count <= capacity) {
			from[0] = start;
			to[0] = start + Count;
			return 1;
		}
		to[0] = start + Count - capacity;
		from[1] = start;
		to[1] = capacity;
		return 2;
	}

	// A walk of the window in rising index order: for (int i = r.Begin(n); i >= 0; i = r.After(i, n)).
	constexpr int Begin(int capacity) const
	{
		int from[2] = {};
		int to[2] = {};
		return (Parts(capacity, from, to) > 0) ? from[0] : -1;
	}

	constexpr int After(int index, int capacity) const
	{
		int from[2] = {};
		int to[2] = {};
		int const parts = Parts(capacity, from, to);
		for (int k = 0; k < parts; k++) {
			if (index + 1 < to[k]) {
				return (index + 1 > from[k]) ? index + 1 : from[k];
			}
		}
		return -1;
	}

	// Drops the dead entries at the old end of the window; live(index) tells whether an entry is alive.
	template <typename Live>
	constexpr void Trim(int capacity, Live && live)
	{
		while (Count > 0 && !live(At(0, capacity))) {
			--Count;
		}
	}

	constexpr void Reset(void)
	{
		Next = 0;
		Count = 0;
	}
};

/*
 * A yes or no per small id (a type's index), worked out the first time it is asked and kept until Clear.
 * An id below zero is never kept.
 */
class Flags
{
	public:
		template <typename Compute>
		bool Get(int id, Compute && compute)
		{
			if (id < 0) {
				return compute();
			}
			if (static_cast<size_t>(id) >= State.size()) {
				State.resize(static_cast<size_t>(id) + 1, UNKNOWN);
			}
			uint8_t & known = State[static_cast<size_t>(id)];
			if (known == UNKNOWN) {
				known = compute() ? YES : NO;
			}
			return known == YES;
		}

		void Clear(void)
		{
			State.clear();
		}

	private:
		enum : uint8_t { UNKNOWN = 0, NO = 1, YES = 2 };
		std::vector<uint8_t> State;
};

} // namespace LiveSpan
