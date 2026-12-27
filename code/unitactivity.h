/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "mission.hh"
#include "stimer.h"

#if defined(WWINLINE) || defined(UNITACTIVITY_WITH_FOOT)
#include "foot.h"
#endif

/// <summary>
/// What counts as a unit being "active", and how long it lingers once it stops.
/// The vehicle lights (tactical.cpp) and the ambient sound layer (ambience.cpp) both read
/// these, so that a unit's headlights and its engine sound always agree: full while it is
/// under way, held up or working; held for the grace period after it stops; then eased out.
/// Read-only queries; nothing here changes simulation state.
/// </summary>
namespace UnitActivity {

	static const long GRACE = TICKS_PER_SECOND * 4;		// Kept at full this long after stopping.
	static const long FADE = TICKS_PER_SECOND;			// ... then eased down over this long.

	/// Is a harvester actively collecting Tiberium or veins at a resource cell right now?
	inline bool Harvester_Actively_Harvesting(
		bool harvester,
		int mission,
		bool is_harvesting,
		bool has_navcom,
		int speed,
		bool loco_moving,
		bool load_below_full,
		bool cell_has_resource)
	{
		return(harvester
			&& mission == MISSION_HARVEST
			&& is_harvesting
			&& !has_navcom
			&& speed == 0
			&& !loco_moving
			&& load_below_full
			&& cell_has_resource);
	}

	/// Is a harvester actively unloading cargo at a dock right now?
	inline bool Harvester_Actively_Unloading(bool harvester, int mission, bool is_dumping)
	{
		return(harvester && mission == MISSION_UNLOAD && is_dumping);
	}

#if defined(WWINLINE) || defined(UNITACTIVITY_WITH_FOOT)
	/// Is the unit actually travelling? A soldier's speed also asks how wet the ground is, which steps with every question (ion.cpp), so for him the throttle answers.
	inline bool Under_Way(FootClass * obj)
	{
		return(obj->RTTI == RTTI_INFANTRY ? obj->Speed > 0 : obj->Current_Speed() > 0);
	}

	/// Stopped for the moment but about to move: it still has somewhere to go, or is turning.
	inline bool Held_Up(FootClass * obj)
	{
		return(!Under_Way(obj) && (obj->NavCom != NULL || obj->PrimaryFacing.Is_Rotating()));
	}

	/// A harvester that is actively harvesting or unloading counts as busy even though it stands still.
	inline bool Working(FootClass * obj, bool harvester)
	{
		return(harvester && obj != NULL && obj->Is_Actively_Working());
	}

	inline bool Is_Active(FootClass * obj, bool harvester)
	{
		return(Under_Way(obj) || Held_Up(obj) || Working(obj, harvester));
	}
#endif

	/// Does an aircraft need its lights? In the air, moving or about to, or unloading; a landed idle one
	/// (on a pad or off it) turns them off after the same grace and fade as a parking vehicle.
	inline bool Aircraft_Lights_Needed(bool airborne, bool moving, bool held_up, bool unloading)
	{
		return(airborne || moving || held_up || unloading);
	}

	/// The level (1 = full, 0 = parked) for a unit that has been inactive for this many frames.
	inline float Level(long idle)
	{
		if (idle < 0) return(0.0f);
		if (idle < GRACE) return(1.0f);
		if (idle < GRACE + FADE) return(1.0f - static_cast<float>(idle - GRACE) / static_cast<float>(FADE));
		return(0.0f);
	}
}
