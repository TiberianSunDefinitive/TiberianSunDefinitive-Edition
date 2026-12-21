/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace FactoryFilter {

// Decides whether a factory may build a techno type under BuiltAt= and ExclusiveFactory=.
constexpr bool Allows_Factory(bool factory_is_exclusive, bool has_built_at_list, bool factory_in_built_at)
{
	if (has_built_at_list) {
		return(factory_in_built_at);
	}
	if (factory_is_exclusive) {
		return(false);
	}
	return(true);
}

}
