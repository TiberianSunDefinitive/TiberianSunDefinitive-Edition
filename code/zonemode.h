/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "shrinkzone.h"

class Cell;
class FootClass;
class HouseClass;
class SaveStreamClass;
class TechnoClass;

/*
 * The Sole Survivor shrinking zone in the engine (manual page modes/sole-survivor-zone). The rules are in
 * shrinkzone.h; this runs them on the simulation frame, destroys what stays outside, keeps the state in
 * saves and in the sync check, and answers the questions the display asks.
 *
 * Everything outside this mode is untouched: Is_Active is false in every other mode, in the campaign, in the
 * deathmatch variant and in a match whose host turned the lobby row off, and then no function here changes
 * any state or draws anything.
 */
namespace ZoneMode
{
	/// Is the zone in force in the match being played? Synchronised state only.
	bool Is_Active(void);

	/// Does the mode at this MODES.INI index offer the zone (the lobby shows its row)?
	bool Offered(int mode);

	/// Clears the zone when a match starts or the settings are read again.
	void Reset(void);

	/// One simulation frame, from GameModes::AI.
	void AI(void);

	/// Saves and loads the state (save format 0x00023B). A save from before it loads with the zone off.
	void Serialize(SaveStreamClass & stream);

	/// The state for the per-frame sync check; zero when the zone is not in force.
	unsigned CRC(void);

	/// A digest of the settings and the lobby row for the match hash; zero when the mode has no zone.
	unsigned Config_Digest(void);

	/// May a crate be placed here? True for everything while the zone is not in force.
	bool Crate_Allowed(Cell const & cell);

	/// Computer players: is the cell inside the zone they are heading for? True while the zone is not in force.
	bool Cell_Is_Safe(Cell const & cell);

	/// Computer players: sends a unit outside the next zone into it. Returns true when it gave an order.
	bool Steer(FootClass * foot);

	struct StatusType
	{
		bool Started = false;
		int Stage = 0;						// ShrinkZone::StageType
		int Phase = 0;						// 1 based number of the zone being waited for or shrunk to.
		int Phases = 0;						// The zones, the collapse included.
		bool Collapse = false;				// The zone being waited for or shrunk to is nothing.
		bool Decided = false;				// One team is left: the zone has stopped.
		ShrinkZone::Circle Cur;
		ShrinkZone::Circle Next;
		bool HasNext = false;
		int SecondsLeft = 0;				// To the shrink (waiting) or until it stops (shrinking).
		int FramesPerSecond = 30;
		int OwnShortest = -1;				// Least time left for any object of the local player's team that is outside; -1 for none.
		int AnyShortest = -1;				// The same over every team.
		int Frame = 0;
	};

	/// What the display shows. False while the zone is not in force. Display only.
	bool Status(StatusType & status);

	/// Seconds left before the object is destroyed, when it is outside the zone; false when it is not exposed. Display only.
	bool Exposed_Seconds(TechnoClass const * object, int & seconds);
}
