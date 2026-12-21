/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace RMGVeinhole {

constexpr bool Default_For_Theater(int theater, int temperate_id)
{
	return(theater == temperate_id);
}

constexpr bool Should_Generate(bool has_override, bool override_value, int theater, int temperate_id)
{
	return(has_override ? override_value : Default_For_Theater(theater, temperate_id));
}

}
