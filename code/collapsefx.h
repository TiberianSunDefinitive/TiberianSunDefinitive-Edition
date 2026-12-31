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
 * Building and vehicle destruction (GPU world view, render only; docs/_triage/plan-building-destruction.md).
 * A structure the player saw die goes on being drawn from its last picture (the body with its bib, factory
 * door, every animation and upgrade at its own place, and a voxel turret) across four archetype- and cause-driven
 * destruction modes (collapsemath.h): outward ballistic chunk blowout (COLLAPSE_BLOWOUT), mid-height tower shear
 * & sideways topple (COLLAPSE_TOPPLE), staggered cook-off & inward industrial implosion (COLLAPSE_IMPLODE), and
 * enhanced progressive vertical collapse (COLLAPSE_SINK), plus kind-specific electrical, Tiberium, capacitor,
 * and C4 ignition visuals and dynamic GPU lights. The simulation removes the structure as before; nothing here
 * is saved or read by it. Option "Building collapse" ([Video] BuildingCollapse).
 */

class AircraftClass;
class BuildingClass;
class Coord;
class Matrix3D;
class TechnoClass;
class UnitClass;
class WarheadTypeClass;

namespace CollapseFX
{
	// BuildingClass::Limbo, as a destroyed structure (strength 0) is taken off the map: remembers its last picture
	// where the player can see it. Write-only render state; reads no random numbers and changes nothing the
	// simulation reads.
	void Building_Removed(BuildingClass const & building);
	// Is that structure's fall still being shown?
	bool Is_Falling(BuildingClass const & building);
	// UnitClass::Take_Damage, as a vehicle/walker without DeathFrames dies (Strength <= 0): plays render-only
	// archetype physics, turret blow-off, HMEC multi-layer / sprite waist-shear topples, Option 3A smoldering land
	// husks, elemental warhead deaths, or reactive ice/water/shore/swamp sinking ([Video] VehicleDestruction).
	void Unit_Removed(UnitClass const & unit, WarheadTypeClass const * warhead, TechnoClass const * source = nullptr);
	// AircraftClass::Take_Damage / FlyLocomotionClass::Movement_AI: track falling aircraft spiral, GPU fire & smoke
	// ribbons, and post-impact airframe breakup or reactive water/ice plunge (100% render-only).
	void Aircraft_Crashing(AircraftClass const & aircraft, WarheadTypeClass const * warhead, TechnoClass const * source = nullptr);
	void Aircraft_Impacted(AircraftClass const & aircraft, WarheadTypeClass const * warhead, TechnoClass const * source = nullptr);
	void Update_Aircraft_Crash(AircraftClass const & aircraft, Coord const & render_coord, Matrix3D & in_out_matrix);
	bool Is_Aircraft_Spiraling(AircraftClass const & aircraft);
	// UnitClass::Per_Cell_Process / MapClass::Break_Ice / UnitClass::AI / Draw_It: render-only tracking and reactive
	// ice/water/shore/swamp spray, steam, bubbles, ice floes, oil slick, and tilt during live IsSinking.
	void Note_Live_Sinking(UnitClass const & unit);
	void Unit_Sinking_Ended(UnitClass const & unit);
	void Live_Sink_Matrix_Adjust(UnitClass const & unit, Matrix3D & in_out_matrix);
	void Draw_Live_Sinking(UnitClass const & unit);
	// Tactical::Render light pass (inside _GpuLights): dynamic GPU flash lights for dying vehicles and
	// collapsing structures (electrical arcs, Tiberium surges, capacitor discharges, cook-offs, C4 ignition).
	void Add_Lights(void);
	// Tactical::Render after Draw_Objects, GPU world view: the collapsing pictures, chunks, dust and effects.
	void Draw(void);
	// Collects active visible smoldering collapse/wreck fire coordinates for ambient crackling loops.
	int Collect_Smoldering_Fires(Coord * out_coords, bool * out_large, int max_count);
	// gscreen.cpp: damped secondary impact shake in pixels from active collapsing structures.
	void Shake(int & dx, int & dy);
	// Share of a blast's glow left at a point: the fires of a dam that is breaking are drowned by the water.
	float Blast_Share(Coord const & at);
	// Whether a point lies on a dam that has broken, where ground fires are not drawn.
	bool Is_Drowned(Coord const & at);
	// A new scenario or a load: forget every collapse.
	void Clear(void);
}

#endif
