/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "super.hh"
#include "vox.hh"

/// <summary>
/// What the other players hear when a house fires, launches or releases a superweapon. Pure rules,
/// no game state: SuperClass::Place and BuildingClass::Do_MISSION_MISSILE speak the lines. Presentation only.
/// </summary>
namespace SuperDeploy {

	enum AudienceType {
		AUDIENCE_NONE,				// Nothing is spoken to the other players.
		AUDIENCE_RIVALS,			// Every player not in a mutual alliance with the house, and observers.
		AUDIENCE_NOT_CONTROLLER,	// Every machine whose player does not control the house (the original missile rule).
	};

	struct LineType {
		VoxType Voice;
		AudienceType Audience;
	};

	/// The deployment line of a superweapon type. The missiles speak the type's MissileLaunchedVoice=,
	/// passed in. Firestorm is a defence and its activation line is not a deployment; the support powers
	/// (support drop, air raid, radar scan, seed Tiberium) have no line.
	inline LineType Deployment_Line(SuperWeaponType type, VoxType missile_voice)
	{
		switch (type) {
			case SUPER_ION_CANNON:		return(LineType{VOX_ENEMY_ION_LAUNCHED, AUDIENCE_RIVALS});
			case SUPER_EM_PULSE:		return(LineType{VOX_ENEMY_EMP_LAUNCHED, AUDIENCE_RIVALS});
			case SUPER_HUNTER_SEEKER:	return(LineType{VOX_ENEMY_HUNTER_LAUNCHED, AUDIENCE_RIVALS});
			case SUPER_DROP_PODS:		return(LineType{VOX_ENEMY_DROPPODS_INCOMING, AUDIENCE_RIVALS});
			case SUPER_MULTI_MISSILE:
			case SUPER_CHEM_MISSILE:
				return(LineType{missile_voice, missile_voice == VOX_NONE ? AUDIENCE_NONE : AUDIENCE_NOT_CONTROLLER});
			default:
				return(LineType{VOX_NONE, AUDIENCE_NONE});
		}
	}

	/// The line a missile launch speaks on this machine: the type's voice unless this machine's player
	/// controls the launching house. The same for a silo launch and a one-time missile from the map edge.
	inline VoxType Missile_Line(VoxType missile_voice, bool launcher_is_player_control)
	{
		return(launcher_is_player_control ? VOX_NONE : missile_voice);
	}
}
