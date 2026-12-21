/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace LayerSafe {

inline bool Accept_Submission(void const * object)
{
	return(object != nullptr);
}

template <typename T, typename SortKeyFn>
inline void Bubble_Pass(T ** items, int count, SortKeyFn && sort_key)
{
	if (items == nullptr || count < 2) {
		return;
	}
	for (int index = 0; index < count - 1; ++index) {
		T * o1 = items[index + 1];
		T * o2 = items[index];
		if (o1 == nullptr || o2 == nullptr) {
			continue;
		}
		if (sort_key(o1) < sort_key(o2)) {
			items[index + 1] = o2;
			items[index] = o1;
		}
	}
}

template <typename T>
inline int Compact_Nulls(T ** items, int count)
{
	if (items == nullptr || count <= 0) {
		return(0);
	}
	int write = 0;
	for (int read = 0; read < count; ++read) {
		if (items[read] != nullptr) {
			items[write++] = items[read];
		}
	}
	return(write);
}

}
