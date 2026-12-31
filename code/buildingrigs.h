/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "barracksdoormath.h"
#include "meshrigs.h"

#include <string_view>

class BuildingClass;

/*
 * What the moving parts of a building's model (meshrigs.h) follow in the game. It only reads the game: what it keeps between pictures is the
 * drawing's own.
 */
namespace BuildingRigs
{
	struct State
	{
		GpuMeshRigs::SamBattery Sam;
		BarracksDoorMath::Leaves Barracks;
	};

	// Once a picture, seconds after the last, of which seen also passed on the wall. fired: the building has fired since then.
	void Advance(BuildingClass const & building, std::string_view id, float seconds, float seen, bool fired, State & state);

	void Read(BuildingClass const & building, std::string_view id, State const & state, GpuMeshRigs::RigInput & rig);

	// How far the bay door of MWAR is open at the moment this picture shows, 0 .. 1. It moves with the game's timer and without steps.
	float Bay_Open(BuildingClass const & building);
}
