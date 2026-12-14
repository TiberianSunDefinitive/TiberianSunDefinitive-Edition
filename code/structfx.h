/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Standing structure effects of the GPU world view (render only; structfxmath.h holds the numbers): steam from the
 * power plants' cooling towers that bends with the weather's wind, the refinery's own animated flame drawn as a shader
 * flame, light steam from the refinery while a harvester unloads there, from the Nod war factory's stacks while it
 * produces and from the Construction Yard's stack while it builds, and an upgrade that appears above its structure and
 * fades down into place as it is installed. Nothing here is saved or read by the simulation, and no random number is
 * drawn.
 * Strength: the Developer page's "Structure effects" (DEVLOOK_STRUCTURE_FX); 0 turns them off.
 */

class AnimClass;
class BuildingClass;

namespace StructFX
{
	// BuildingClass::Unlimbo, as an upgrade is installed on a structure in animation slot 'slot'.
	void Upgrade_Installed(BuildingClass const & building, int slot);
	// AnimClass::Draw_It, for an animation drawn with its structure: while the upgrade in that slot is still settling,
	// how many pixels above its place it is drawn and at what opacity. False (and 0, 1) when it rests in place.
	bool Upgrade_Pose(AnimClass const & anim, BuildingClass const & owner, int & lift_px, float & opacity);
	// AnimClass::Draw_It, for an animation drawn with its structure: true when the shader draws it instead (the refinery's
	// flame, its ActiveAnimTwo), so the sprite is left out; the animation itself still runs.
	bool Replaces_Anim(AnimClass const & anim, BuildingClass const & owner);
	// ShaderFX::Render: the steam plumes and refinery flames of the structures in view.
	void Draw(void);
	// ShaderFX::Add_Lights: the refinery flames' light.
	void Add_Lights(void);
	// A new scenario or a load: forget the upgrades settling.
	void Clear(void);
	// Bench only ([Benchmark] UpgradeDropLook, UpgradeDropTrace): which drop look (structfxmath.h DROP_LOOKS) and
	// whether each posed frame is written to the debug log.
	void Set_Drop_Look(int look, bool trace);
}
