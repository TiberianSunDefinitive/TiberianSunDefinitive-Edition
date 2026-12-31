/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "buildingrigs.h"

#include "anim.h"
#include "animtype.h"
#include "barracksdoor.h"
#include "building.h"
#include "builtype.h"
#include "foundrylogic.h"
#include "renderinterp.h"
#include "turretsink.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>

namespace {

// How far NAMISL_A has run, in its pictures; below 0 while it does not. Its damaged version runs the same.
float Silo_Picture(BuildingClass const & building)
{
	for (AnimClass const * anim : building.Anims) {
		if (anim == nullptr || anim->Class == nullptr || anim->Delay > 0
			|| (stricmp(anim->Class->IniName, "NAMISL_A") != 0 && stricmp(anim->Class->IniName, "NAMISL_AD") != 0)) continue;
		float const rate = float(std::max(anim->Fetch_Rate(), 1));
		float const part = (rate - 1.0f - float(anim->Fetch_Timer()) - float(RenderInterp::Behind())) / rate;
		return std::max(float(anim->Fetch_Stage()) + part, 0.0f);
	}
	return -1.0f;
}


// How far the tank of the harvester that unloads is inside, 0 .. 1 (Vehicle3D::Tank_In, which asks for the truck's model as well).
float Tank_Share(BuildingClass const & building)
{
	TechnoClass const * const client = building.Contact_With_Whom();
	if (client == nullptr || client->RTTI != RTTI_UNIT) return 0.0f;
	UnitClass const & truck = *static_cast<UnitClass const *>(client);
	if (!truck.IsDumping) return 0.0f;
	AnimClass const * const back = building.Anims[BANIM_PRODUCTION];
	AnimClass const * const anim = back != nullptr ? back : building.Anims[BANIM_PRE_PRODUCTION];
	if (anim == nullptr) return truck.Status == 4 ? 0.0f : 1.0f;
	return FoundryLogic::Loader_Share(anim->Fetch_Stage(), anim->Fetch_Rate(), anim->Fetch_Timer(), float(RenderInterp::Behind()), back != nullptr);
}

}	// namespace


void BuildingRigs::Advance(BuildingClass const & building, std::string_view id, float seconds, float seen, bool fired, State & state)
{
	if (id == "NASAM") {
		state.Sam.Step(seconds, building.TarCom != nullptr, fired, float(building.Arm.Value()) * GpuMeshRigs::TICK);
	} else if (id == "GAPILE") {
		state.Barracks.Step(seconds, seen, BarracksDoor::Passes(building));
	}
}


void BuildingRigs::Read(BuildingClass const & building, std::string_view id, State const & state, GpuMeshRigs::RigInput & rig)
{
	if (id == "NASAM") {
		state.Sam.Read(rig);
	} else if (id == "NAMISL") {
		rig.SiloPicture = Silo_Picture(building);
	} else if (id == "GAREFN") {
		rig.Tank = Tank_Share(building);
	} else if (id == "NALASR") {
		TurretSink::Rig(&building, rig);
	}
}


float BuildingRigs::Bay_Open(BuildingClass const & building)
{
	auto const & door = building.Door;
	if (door.Is_Door_Open()) return 1.0f;
	if (!door.Is_Door_Opening() && !door.Is_Door_Closing()) return 0.0f;
	float const ticks = std::max(float(building.Class->DeployTime * TICKS_PER_MINUTE), 1.0f);
	float const done = std::clamp(float(door.Percent_Complete()) - float(RenderInterp::Behind()) / ticks, 0.0f, 1.0f);
	return door.Is_Door_Closing() ? 1.0f - done : done;
}
