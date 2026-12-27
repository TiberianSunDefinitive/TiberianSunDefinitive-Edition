/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The chain of the objects in a cell. Each object has one Next, so one that stands in several cells has to be the last of every chain it is
 * in: whatever comes into one of its cells is put before it there, and nothing of that cell can be reached from the others.
 */
namespace OccupyChain
{
	/// <summary>Puts an object that stands in several cells behind everything in one of them.</summary>
	/// <param name="first">The head of that cell's chain.</param>
	/// <param name="object">The object, which may be in the chains of its other cells already.</param>
	template<class T>
	inline void Put_Last(T *& first, T * object)
	{
		T ** at = &first;
		while (*at != nullptr) {
			if (*at == object) {
				return;
			}
			at = &(*at)->Next;
		}
		*at = object;
		object->Next = nullptr;
	}
}
