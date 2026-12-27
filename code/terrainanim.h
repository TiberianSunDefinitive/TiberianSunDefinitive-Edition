/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The picture sequence of animated terrain types (terrain.cpp). Free of engine types so that tests/terrainanim can
// check it.

namespace TerrainAnim
{
	/// <summary>
	/// Tells whether a sequence has run past its last picture. The second half of the frames holds the shadows.
	/// </summary>
	/// <param name="stage">The frame the sequence has reached.</param>
	/// <param name="frames">Number of frames in the shape file, shadows included.</param>
	/// <returns>bool; Is there no picture left to show?</returns>
	constexpr bool Is_Cycle_Over(int stage, int frames)
	{
		int const pictures = frames > 1 ? frames / 2 : 1;
		return(stage >= pictures);
	}
}
