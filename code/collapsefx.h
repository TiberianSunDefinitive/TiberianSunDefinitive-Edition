/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef COLLAPSEFX_H
#define COLLAPSEFX_H

/*
 * Building collapse (GPU world view, render only; docs/_triage/plan-building-destruction.md). A structure the
 * player saw die goes on being drawn from its last picture (the body with its bib, factory door, every animation
 * and upgrade at its own place, and a voxel turret), which sinks into its footprint in vertical bands while dust
 * rolls out round its base, pieces are flung off and smoke rises from the wreck (collapsemath.h). The simulation removes the
 * structure as before; nothing here is saved or read by it. Option "Building collapse" ([Video] BuildingCollapse).
 */

class BuildingClass;

namespace CollapseFX
{
	// BuildingClass::Limbo, as a destroyed structure (strength 0) is taken off the map: remembers its last picture
	// where the player can see it. Write-only render state; reads no random numbers and changes nothing the
	// simulation reads.
	void Building_Removed(BuildingClass const & building);
	// Tactical::Render after Draw_Objects, GPU world view: the collapsing pictures, their dust and pieces.
	void Draw(void);
	// A new scenario or a load: forget every collapse.
	void Clear(void);
}

#endif
