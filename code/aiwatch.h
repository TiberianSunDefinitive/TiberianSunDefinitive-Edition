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
 * The pure parts of the measurement lines of the computer player's decision log (ailog.cpp, [Benchmark] AIWatch=yes):
 * what a harvester is doing, and the window after the first hit of one house on another's buildings. Free of engine
 * types so that tests/aiwatch runs them alone. Log only: nothing here is read by the simulation.
 */
namespace AIWatch
{
	/// What a harvester is doing, for the HARVSTATE line. Every state but IDLE counts as working.
	enum Work
	{
		FIELD,		// harvesting, or moving inside its field
		TO_FIELD,	// on the way to Tiberium
		HOME,		// on the way to a refinery, or waiting at its dock
		UNLOAD,		// docking or unloading
		IDLE,		// anything else: standing, fleeing, guarding, out of work
		WORK_COUNT
	};

	/// The harvest mission's own states (UnitClass::Do_MISSION_HARVEST).
	enum HarvestStatus
	{
		LOOKING,
		HARVESTING,
		FINDHOME,
		HEADINGHOME,
		GOINGTOIDLE,
	};

	/// What the log reads of one harvester.
	struct HarvesterFacts
	{
		bool Harvest;		// its mission is the harvest mission
		bool Docking;		// its mission is enter or unload, or it is in radio contact with a refinery
		int Status;			// the harvest mission's state (HarvestStatus)
		bool Moving;		// it has a destination
		bool ToTiberium;	// that destination is a cell with Tiberium
		bool OnTiberium;	// it stands on a cell with Tiberium
	};

	inline Work Harvester_Work(HarvesterFacts const & h)
	{
		if (h.Docking) {
			return(UNLOAD);
		}
		if (!h.Harvest) {
			return(IDLE);
		}
		switch (h.Status) {
		case HARVESTING:
			return(h.OnTiberium || h.Moving ? FIELD : IDLE);
		case LOOKING:
			return(h.Moving && h.ToTiberium ? TO_FIELD : IDLE);
		case FINDHOME:
		case HEADINGHOME:
			// Moving to a refinery or to a cell beside a busy one; standing still with no destination is not working.
			return(h.Moving ? HOME : IDLE);
		default:
			return(IDLE);
		}
	}

	inline char const * Work_Name(Work work)
	{
		static char const * const _names[WORK_COUNT] = { "field", "tofield", "home", "unload", "idle" };
		return(work >= 0 && work < WORK_COUNT ? _names[work] : "?");
	}

	/// The first hit of one house's units on the other's buildings, and the distinct units that hit them in the window
	/// that follows.
	struct Hit_Window
	{
		static int const MAX_UNITS = 64;

		int First = -1;		// frame of the first hit, -1 none yet
		int Length = 900;	// frames the window stays open after the first hit
		int Count = 0;		// distinct attacking units in the window
		bool Closed = false;
		int Ids[MAX_UNITS] = {};

		/// A unit hit a building on this frame. True when it was the first hit of all.
		bool Note(int frame, int id)
		{
			bool const first = First < 0;
			if (first) {
				First = frame;
			}
			if (Closed || frame > First + Length) {
				return(first);
			}
			for (int index = 0; index < Count; index++) {
				if (Ids[index] == id) {
					return(first);
				}
			}
			if (Count < MAX_UNITS) {
				Ids[Count++] = id;
			}
			return(first);
		}

		/// Has the window run out on this frame, and is it still to be reported? Marks it reported.
		bool Due(int frame, bool force)
		{
			if (First < 0 || Closed || (!force && frame < First + Length)) {
				return(false);
			}
			Closed = true;
			return(true);
		}
	};

	/// How a house lost an object, for the LOST line.
	enum LossHow
	{
		KILLED,		// destroyed (with or without a living killer)
		SOLD,		// a building its owner sold (BuildingClass sets WhoLastHurtMe to HOUSE_NONE just before)
		CAPTURED,	// taken over by another house (TechnoClass::Captured)
		HOW_COUNT
	};

	/// What the log reads of one lost object.
	struct LossFacts
	{
		bool Building;		// it is a building
		bool Insignificant;	// its type is Insignificant= (walls and the like)
		bool HurtByNone;	// a building whose WhoLastHurtMe is HOUSE_NONE: only a sale sets that (Init sets the owner)
		bool Captured;		// the loss comes from TechnoClass::Captured
	};

	inline LossHow Loss_How(LossFacts const & f)
	{
		if (f.Captured) {
			return(CAPTURED);
		}
		return(f.Building && f.HurtByNone ? SOLD : KILLED);
	}

	inline char const * Loss_How_Name(LossHow how)
	{
		static char const * const _names[HOW_COUNT] = { "killed", "sold", "captured" };
		return(how >= 0 && how < HOW_COUNT ? _names[how] : "?");
	}

	/// Whether the game's own count (HouseClass::UnitsLost, BuildingsLost in TechnoClass::Record_The_Kill) counts the
	/// loss: every unit, soldier and aircraft; a building only if it is not insignificant and was not sold.
	inline bool Loss_Counted(LossFacts const & f)
	{
		return(!f.Building || (!f.Insignificant && !f.HurtByNone));
	}

	/// Past the defence's leash, measured as the defence measures it: leptons against leash cells (aidefend.cpp).
	inline bool Beyond_Leash(int leptons, int leash_cells, int cell_leptons = 256)
	{
		return(leptons >= 0 && leptons > leash_cells * cell_leptons);
	}

	/// Within the harassment radius of a base, in whole cells as the harassment spans measure it (ailog.cpp).
	inline bool In_Base_Area(int leptons, int radius_cells, int cell_leptons = 256)
	{
		return(leptons >= 0 && leptons / cell_leptons <= radius_cells);
	}

	/// The harassment of one computer house: open from the first hit in its base area until `Gap` frames pass
	/// without one.
	struct Span
	{
		int Start = -1;		// -1 none open
		int Last = -1;
		int Total = 0;		// frames of every closed span
		int Count = 0;

		/// A hit counted as harassment on this frame. True when it opened a span.
		bool Hit(int frame)
		{
			bool const opened = Start < 0;
			if (opened) {
				Start = frame;
			}
			Last = frame;
			return(opened);
		}

		/// Does the open span end on this frame (gap frames since its last hit, or force)? Then end is the last hit plus
		/// the gap, capped at the frame, and the span is added to the totals.
		bool Ends(int frame, int gap, bool force, int & start, int & end)
		{
			if (Start < 0 || (!force && frame - Last < gap)) {
				return(false);
			}
			start = Start;
			end = Last + gap < frame ? Last + gap : frame;
			if (end < start) {
				end = start;
			}
			Total += end - start;
			Count++;
			Start = -1;
			return(true);
		}
	};
}
