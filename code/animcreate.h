/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace AnimCreate {

inline bool Has_Valid_Type(void const * type)
{
	return(type != nullptr);
}

template <typename T>
inline T * Resolve_Indexed(int index, T * const * table, int count)
{
	if (table == nullptr || index < 0 || index >= count) {
		return(nullptr);
	}
	return(table[index]);
}

}
