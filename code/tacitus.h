/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class AbstractClass;
class HouseClass;
class ObjectTypeClass;
class SaveStreamClass;
class Surface;
class TechnoClass;

// What the HUD shows of a Tacitus Fragments match for one house's team. Display only.
struct TacitusStatusType
{
	int Level;				// The team's tech level.
	int Stored;				// Fragments the team stores.
	int Carried;			// Fragments the team's units carry.
	int Total;				// Fragments in the match.
	int LeaderStored;		// The most any other team stores.
	int DecodeSeconds;		// Game seconds left of a decoding countdown, or -1 when none runs.
	bool DecodeOwn;			// The countdown is the house's own team's.
	bool Decided;
};

/*
 * Tacitus Fragments (prototype): fragments of the Tacitus lie on the map. A ground unit that
 * drives or walks onto one carries it; carried to a construction yard of its team, it is stored
 * there and raises the team's tech level one step. Every house starts at tech level 1. An enemy
 * unit that stands next to the store takes a fragment out again, and a lost store drops its
 * fragments, setting the team back. A team that stores every fragment and keeps them through the
 * decoding countdown wins. Every function tests the mode, so other modes and the campaign run as
 * before.
 */
namespace Tacitus
{
	/// A skirmish or network match of the mode.
	bool Is_Active(void);

	/// Places the fragments and sets every house to the ladder's first level. Call once a
	/// match's houses are placed, after GameModes::Reset.
	void Start_Match(void);

	/// Clears the match state. GameModes::Reset calls it.
	void Reset(void);

	/// Runs the mode for one game frame: pickups, deliveries, raids, drops, levels, the decoding
	/// countdown and the computers' fetching. GameModes::AI calls it.
	void AI(void);

	/// Drops whatever the object carries or stores; it is leaving play or changing hands.
	/// Detach_This_From_All calls it for every object; a partial detach (all false) does nothing.
	void Detach(AbstractClass const * target, bool all);

	/// Is the object carrying a fragment? Simulation code may ask (speed, cloak).
	bool Is_Carrier(TechnoClass const * techno);

	/// A carrier's speed from what it would be without the fragment.
	int Carrier_Speed(int speed);

	/// Is the type above the house's tech level in a match of the mode? Can_Build refuses it and
	/// a structure of the type does not charge its super weapon.
	bool Bars_Level(HouseClass const * house, ObjectTypeClass const * type);

	/// A value of the match state for the game's sync check.
	unsigned CRC(void);

	/// Saves and loads the match state (save format 0x000230; an older save loads without it).
	void Serialize(SaveStreamClass & stream);

	/// Draws the fragments on the ground and under their carriers. Render only.
	void Draw(Surface & composite);

	/// What the tracker shows; false outside a started match of the mode.
	bool Status(HouseClass const * house, TacitusStatusType & status);
}
