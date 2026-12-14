/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "do.hh"

/*
**	Which animation sequence an infantry soldier should be showing, for the cases where the
**	sequence follows from the soldier's physical state rather than from an order.
**
**	A jumpjet soldier that is airborne but not travelling, such as one hovering over a hostile
**	structure it took off for, used to fall back to the standing sequence because only the
**	locomotor's travelling states counted as flying. It now keeps the hover or fly sequence until it
**	has landed.
*/
namespace InfantryAnim
{
	inline bool Is_Ground_Pose(DoType doing)
	{
		switch (doing) {
			case DO_NOTHING:
			case DO_STAND_READY:
			case DO_STAND_GUARD:
			case DO_PRONE:
			case DO_WALK:
			case DO_CRAWL:
			case DO_IDLE1:
			case DO_IDLE2:
				return(true);
			default:
				return(false);
		}
	}


	/// The sequence an airborne jumpjet soldier should be switched to, or DO_NOTHING to leave it be.
	/// Firing and other action sequences are left to run.
	inline DoType Airborne_Pose(DoType doing, bool airborne, bool firing, double speed)
	{
		if (!airborne || firing) {
			return(DO_NOTHING);
		}
		if (!Is_Ground_Pose(doing) && doing != DO_HOVER && doing != DO_FLY) {
			return(DO_NOTHING);
		}
		DoType const wanted = speed > 0.8 ? DO_FLY : DO_HOVER;
		return(wanted == doing ? DO_NOTHING : wanted);
	}


	/// The firing animation sequence matching whether a jumpjet soldier is actually airborne.
	inline DoType Fire_Pose(bool airborne, bool prone)
	{
		if (airborne) {
			return(DO_FIREFLY);
		}
		return(prone ? DO_FIRE_PRONE : DO_FIRE_WEAPON);
	}


	/// Is a jumpjet soldier drawn facing its target rather than its own facing? The jumpjet locomotor flies
	/// along the soldier's facing, so one that is travelling and not firing is drawn that way. Drawing it
	/// toward a target it holds while flying elsewhere (a computer soldier picks one up on the way) showed it
	/// flying backwards. Hovering, standing or firing, it faces the target as before.
	inline bool Jumpjet_Faces_Target(bool has_target, bool travelling, bool firing)
	{
		return(has_target && (!travelling || firing));
	}


	/// The idle/ready pose matching whether a jumpjet soldier is airborne or prone on the ground.
	inline DoType Ready_Pose(bool airborne, bool prone)
	{
		if (airborne) {
			return(DO_HOVER);
		}
		return(prone ? DO_PRONE : DO_STAND_READY);
	}
}


/*
**	Debug watch for an infantry soldier that stays in one non-idle sequence for too long. It only
**	observes: nothing here is saved or read by the simulation.
*/
namespace InfantryAnim
{
	struct Watch
	{
		int Doing = DO_NOTHING;
		int Since = 0;
		bool Reported = false;
	};


	/// A sequence a soldier may rest in for as long as it likes.
	inline bool Is_Rest_Pose(DoType doing)
	{
		return(doing == DO_NOTHING || doing == DO_STAND_READY || doing == DO_STAND_GUARD || doing == DO_PRONE);
	}


	/// Travel and holds that last as long as their cause does: a long walk, a hover over a structure, a web.
	inline bool Is_Open_Ended(DoType doing, bool travelling, bool struggling)
	{
		switch (doing) {
			case DO_WALK:
			case DO_CRAWL:
			case DO_FLY:
			case DO_HOVER:
				return(travelling);
			case DO_STRUGGLE:
				return(struggling);
			default:
				return(false);
		}
	}


	/// Advances the watch by one look and returns true once, when the soldier has been stuck for limit frames.
	inline bool Step(Watch & watch, DoType doing, bool travelling, bool struggling, int frame, int limit)
	{
		if (Is_Rest_Pose(doing) || Is_Open_Ended(doing, travelling, struggling)) {
			watch = Watch();
			return(false);
		}
		if (watch.Doing != doing) {
			watch.Doing = doing;
			watch.Since = frame;
			watch.Reported = false;
			return(false);
		}
		if (!watch.Reported && frame - watch.Since >= limit) {
			watch.Reported = true;
			return(true);
		}
		return(false);
	}
}


namespace InfantryAnim
{
	/// The sequence that follows one that has run to its end. A webbed soldier rests, since its
	/// locomotor is held and a walk or fire sequence would repeat in place until the web wears off.
	inline DoType Sequence_End_Pose(bool airborne, bool webbed, bool moving, double speed, bool prone)
	{
		if (airborne) {
			return(speed > 0.8 ? DO_FLY : DO_HOVER);
		}
		if (!webbed && moving && speed > 0.1) {
			return(prone ? DO_CRAWL : DO_WALK);
		}
		return(prone ? DO_PRONE : DO_STAND_READY);
	}
}
