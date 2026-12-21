/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "voc.hh"

namespace VoxelAnimSound {

struct RemovalState {
	bool HasType = false;
	bool IsActive = false;
	bool IsInLimbo = true;
	bool GameActive = false;
	bool ScenarioInit = false;
	VocType StopSound = VOC_NONE;
};

// Local removal sound guard: active, unlimboed, live-game voxels play StopSound once.
inline constexpr bool Should_Play_Stop_Sound(RemovalState const & state) noexcept
{
	return state.HasType
		&& state.IsActive
		&& !state.IsInLimbo
		&& state.GameActive
		&& !state.ScenarioInit
		&& state.StopSound != VOC_NONE;
}

}
