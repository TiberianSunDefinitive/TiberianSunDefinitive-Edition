/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "coord.h"

class TechnoClass;
class VocClass;

/// <summary>
/// The ambient sound layer (off unless the player turns it on in the audio options).
/// It watches the units the player can see and gives the active ones a quiet world
/// sound through the spatial audio system: an engine loop that follows the unit's speed,
/// settles to idle when it stops, and fades out on the same timing as its headlights.
///
/// It only reads game state, from outside the unit code, and uses no simulation random
/// numbers, so it cannot affect multiplayer sync or saved games. Stealthed units and units
/// under shroud or fog never make a sound, for anyone.
/// </summary>
namespace Ambience {

	/// Called from the game's maintenance callback; rate limits itself.
	void Update(void);

	/// Silences the layer and forgets what it was tracking.
	void Reset(void);

	/// The one teardown every way out of a match goes through (win, loss, abandon, quit from the
	/// options, a failed load, a dropped connection): speech, ambient and spatial sound, effects,
	/// ducked volume and the weather filters go back to their menu state.
	void End_Match(bool cut_voice = true);

	/// Things that happen once on the map and are worth hearing.
	enum EventType {
		EVENT_COLLAPSE			// A bridge span or a cliff coming down.
	};

	/// Notes that something happened at a place. It only queues a sound for the next update
	/// (and only if the layer is on), so it is safe to call from the game logic: it reads and
	/// changes nothing in the simulation.
	void Event(EventType kind, Coord const & at);

	/// Is this one of the Tiberium lifeforms (floater, fiend, visceroid)?
	bool Is_Lifeform(TechnoClass const * techno);

	/// Plays a lifeform's sound as a world effect on Bus 1: active regardless of the ambient
	/// layer toggle, silent unless the place is near the view and not under shroud or fog, and
	/// rate-limited against nearby herd sounds (lifesound.h). Reads and changes nothing in the simulation.
	void Lifeform_Sound(VocClass & voc, Coord const & at, char const * context = NULL);

	/// Audio-visual foley hooks (presentation-only, gated by Options.IsFoleyDestruction & visibility).
	void On_Building_Collapse(Coord const & at, int mode, int effect, int material, int size_kind, bool c4_kill);
	void On_Vehicle_Death(Coord const & at, int archetype, int env, int warhead, bool turret_blowoff);
	void On_Aircraft_Crash_Start(unsigned unit_id, Coord const & at);
	void On_Aircraft_Crash_Move(unsigned unit_id, Coord const & at);
	void On_Aircraft_Crash_Impact(unsigned unit_id, Coord const & at, int env);
	void On_Hit_Impact(Coord const & at, int impact_kind, float gain = 1.0f);
	void On_Vehicle_Idle_Move(Coord const & at, bool heavy);
	void Note_Visible_Combat(Coord const & at, float weight);
	void Lightning_At(Coord const & at);
}
