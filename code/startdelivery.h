/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cell.h"

#include <vector>

class CCINIClass;
class FootClass;
class HouseClass;
class SaveStreamClass;
class TechnoClass;
class TechnoTypeClass;

/*
 * Delivered match start: in a skirmish or network match the starting units are not standing on the map when it opens.
 * A dropship (GDI) or a Montauk (Nod) brings them and leaves. Create_Units makes and places them as always, which
 * settles the armies, the random numbers and where everybody ends up; Begin then lifts them off the map before the
 * first frame, and AI puts them back by one timetable for the whole match (starttimetable.h). Seat n of every house
 * appears on the same frame whatever happens to its transport, and orders open for everybody on one frame.
 *
 * Until then no player's order that moves, builds or sells is carried out, no house's AI runs, the modes' clock stands
 * still, and players can neither attack nor be hurt. Everything here is counted in frames from synced state.
 *
 * Sole Survivor opens the same way, and where its players come back a transport brings them back too (the carriers
 * below). The frame a survivor is back on is the mode's and never depends on the transport. In that mode a transport
 * is nobody's unit: it cannot be hurt or aimed at and does not count as a survivor, so it can neither score nor
 * keep a player in the match.
 */
namespace StartDelivery
{
	/// Reads [StartDelivery] of a rules file. Keys it does not hold keep their values.
	void Read_INI(CCINIClass const & ini);

	/// Puts the settings back to the code's own, before the rules of a scenario are read.
	void Default_Settings(void);

	/// Clears the match state. GameModes::Reset calls it.
	void Reset(void);

	/// Does the match about to start open with a delivery?
	bool Is_Wanted(void);

	/// Lifts the starting armies off the map and writes the timetable: every unit and soldier made since the lists had
	/// the given lengths. Call at the end of Create_Units, after GameModes::Reset.
	void Begin(int units_before, int infantry_before);

	/// Runs the delivery for one game frame. GameModes::AI calls it.
	void AI(void);

	/// Is a delivery under way? Synced, so simulation code may ask.
	bool Is_Active(void);

	/// Is this the tunnelling type that brings a side's starting units? No support power need name it, yet it leaves
	/// the map like a support power's transport (SuperWeaponTypeClass::Is_Support_Aircraft).
	bool Is_Tunnel_Transport(TechnoTypeClass const * type);

	/// Is the object a transport of the delivery that has to wait where it is?
	bool Is_Held(FootClass const * foot);

	/// Does the delivery shield what this house owns?
	bool Is_Shielded(HouseClass const * house);

	/// Is an event of this type (EventClass::EventType) refused until orders open?
	bool Refuses_Event(int type);

	/// Does a transport bring this mode's players back when they respawn?
	bool Brings_Back(void);

	/// Frames a transport needs, from being called until its passenger steps out.
	int Carry_Frames(void);

	/// Calls a transport that has a house's next survivor out near the cell on the given frame.
	void Carry_Back(HouseClass const * house, Cell const & home, int due);

	/// Is a transport called by Carry_Back still bringing this house's survivor?
	bool Is_Carrying(HouseClass const * house);

	/// Puts the survivor on the map: out of the hatch, else as near to where it was going as there is room.
	bool Let_Out_Carried(FootClass * foot);

	/// The cells the survivors of other houses, not allied with this one, are being brought to.
	std::vector<Cell> Carried_Enemies(HouseClass const * house);

	/// Is the object a transport of Sole Survivor, on its way in, waiting or leaving?
	bool Is_Carrier(TechnoClass const * techno);

	/// How many of those a house has on the map.
	int Carriers_Of(HouseClass const * house);

	/// Is there match state for the sync check?
	bool Has_State(void);

	/// Render-only: fills `out` with the landing cells of flying transports currently inbound.
	void Active_Landing_Zones(std::vector<Cell> & out);

	/// A value of the match state for the game's sync check.
	unsigned CRC(void);

	void Serialize(SaveStreamClass & stream);
}
