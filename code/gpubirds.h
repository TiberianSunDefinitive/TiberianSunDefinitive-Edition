/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "coord.h"

/// <summary>
/// Render-only ambient and reactive birds for the GPU world view. Never reads or
/// writes simulation random numbers, saves no state, and never leaks shrouded or
/// fogged activity.
/// </summary>
namespace GpuBirds {

	/// Forgets all active birds, cooldown heat, and cached map ecology.
	void Clear(void);

	/// Records a visible disturbance at world coordinate `at`, heating nearby blocks
	/// and flushing birds from quiet uncovered groves or shorelines.
	void Disturb(Coord const & at, float strength, float radius_cells = 7.0f);

	/// Advances and submits visible bird silhouettes and ground shadows for the
	/// current GPU world frame.
	void Render(void);

} // namespace GpuBirds
