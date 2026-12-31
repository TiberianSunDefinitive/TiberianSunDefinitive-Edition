/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "mission.hh"

#include <string>

class AbstractClass;
class HouseClass;
class TechnoClass;

/// <summary>
/// Extended unit voices and idle chatter (CHATTER.INI, Chatter\ folder). Unit types listed in
/// a profile answer orders from a larger pool of lines, call out what happens to them in a fight,
/// and talk among themselves while they stand idle. Each soldier keeps one voice for life, picked
/// from his object ID.
///
/// Presentation only. The Note_ functions are called from the game logic on every machine; they
/// record what happened in this module's own state and touch nothing else. Nothing here reads a
/// synchronised random number, writes to a game object, or is saved or sent. Only what the local
/// player may see is ever voiced. With both options off (and with no CHATTER.INI) the game sounds
/// exactly as before.
/// </summary>
namespace UnitChatter {

	enum ResponseType {
		RESPONSE_SELECT,
		RESPONSE_MOVE,
		RESPONSE_ATTACK
	};

	enum PreviewType {
		PREVIEW_ORDER,
		PREVIEW_REACTION,
		PREVIEW_IDLE
	};

	/// For the options screen: a recorded line of the side, its level on the voice bus and whether
	/// it is heard over the radio. False when no line of that kind is installed.
	bool Preview_Line(PreviewType type, bool nod, std::string & file, float & gain, bool & radio);

	/// For the options screen: a structure's select sound and its level.
	bool Preview_Building(std::string & file, float & gain);

	/// Called from the game's maintenance callback; rate limits itself.
	void Update(void);

	/// Silences every line and forgets every unit; CHATTER.INI is read again on next use.
	void Reset(void);

	/// True if CHATTER.INI loaded at least one voice set whose WAV file actually exists on disk or in a MIX.
	bool Has_Audio_Samples(void);

	/// Plays a command response from the unit's extended voice when the option is on and its
	/// type has one. Returns true if the response was dealt with here (a line played, or one
	/// was dropped because another started a moment ago); false if the caller should play the
	/// original line as before.
	bool Response(TechnoClass * techno, ResponseType kind);

	/// The local player selected one of his own structures: plays its short sound from
	/// BUILDSEL.INI when Options.IsBuildingSelectSounds is on. Flat, not positional, with a
	/// short guard so a box-selected group sounds once.
	void Building_Select(TechnoClass * techno);

	/// A bombing or strafing run of the owner's support power begins: plays one pilot line to the
	/// local player when the owner is the local player and has voices of its side (presentation only;
	/// call it from the place where the power is launched, on every machine).
	void Bombing_Run(HouseClass const * owner);

	/// The local player gave this unit an order (from Player_Assign_Mission, before its response).
	void Note_Order(TechnoClass const * techno, MissionType mission, AbstractClass const * target, AbstractClass const * destination);

	/// The unit fired a shot at the target.
	void Note_Fire(TechnoClass const * techno, AbstractClass const * target);

	/// The unit took damage (positive) from the source, which may be NULL.
	void Note_Damage(TechnoClass const * victim, TechnoClass const * source);

	/// The victim was destroyed; source may be NULL.
	void Note_Kill(TechnoClass const * victim, TechnoClass const * source);

	/// The vehicle is about to crush infantry (its next kill is a crush).
	void Note_Crush(TechnoClass const * crusher);

	/// The unit left its factory.
	void Note_Produced(TechnoClass const * techno);
}
