/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "theatertraits.h"

namespace RMGVeinhole {

constexpr bool Default_For_Theater(TheaterType theater)
{
	return(Theater_Traits(theater).IsVeinholes);
}

constexpr bool Should_Generate(bool has_override, bool override_value, TheaterType theater)
{
	return(has_override ? override_value : Default_For_Theater(theater));
}


// Cells kept between a veinhole and every start on the given try. A crowded map that has no such place in most of the
// tries takes one just clear of a base.
constexpr int Start_Distance(int tries, int max_tries)
{
	return(tries * 4 < max_tries * 3 ? 25 : 16);
}

}
