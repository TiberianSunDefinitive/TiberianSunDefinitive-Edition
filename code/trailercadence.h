/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Projectile trailer animation cadence helper (#346).

#pragma once

namespace TrailerCadence {

inline constexpr int DEFAULT_SPAWN_DELAY = 3;

inline int Sanitize_Spawn_Delay(int delay)
{
	return(delay > 0 ? delay : DEFAULT_SPAWN_DELAY);
}

inline bool Should_Spawn_Trailer(bool has_trailer, int spawn_delay, int frame)
{
	return(has_trailer && (frame % Sanitize_Spawn_Delay(spawn_delay) == 0));
}

}
