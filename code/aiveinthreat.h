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
 * When a "new" skirmish computer goes after a veinhole (AIOpportunity, aiopportunity.cpp): the threat record of one
 * veinhole for one house and the rule that turns it into one attack. Free of engine types so that tests/aiveinthreat runs
 * it alone. Whole numbers only.
 */
namespace AIVeinThreat
{
	// The rules values (AIOverhaulRules in rules.h, keys AIVein*= in [AI]). Frames, cells and hit points.
	struct Values
	{
		int Losses = 2;			// units or structures the veins destroyed
		int Damage = 600;		// hit points the veins took off the house's objects
		int BaseCells = 12;		// a full vein cell this close to the base centre: the veins reached the base
		int RouteHits = 3;		// checks that found a harvester of the house beside full veins: they reached its harvest route
		int Force = 6;			// units sent at most
		int ForceMin = 3;		// units sent at least: with fewer free the threat waits, armed, until there are this many
		int GiveUp = 4500;		// frames the force has; a hole that still stands then counts as a try that failed
		int Retry = 2700;		// frames after a try that failed before the next (3 game minutes)
	};

	// What one house knows of one veinhole's harm. Hole is the hole's cell, -1 for an empty record.
	struct Threat
	{
		int HoleX = -1;
		int HoleY = -1;
		int Damage = 0;
		int Losses = 0;
		int RouteHits = 0;
		bool Reached = false;		// its veins are within BaseCells of the base centre now
		bool Tried = false;			// a force went and the hole outlived its time
		int RetryAt = 0;			// no force before this frame (after a try that failed)
		int Sent = -1;				// frame a force was sent, -1 none open
	};

	inline bool Is_Empty(Threat const & threat)
	{
		return(threat.HoleX < 0);
	}

	/// Does the record call for a force now? Not while a force is out, nor before the wait after a try that failed; after
	/// that wait, veins still at the base or any loss to them since the last force went call for the next.
	inline bool Is_Threat(Threat const & threat, Values const & values, int frame)
	{
		if (Is_Empty(threat) || threat.Sent >= 0 || frame < threat.RetryAt) {
			return(false);
		}
		if (values.Losses > 0 && threat.Losses >= values.Losses) return(true);
		if (values.Damage > 0 && threat.Damage >= values.Damage) return(true);
		if (values.RouteHits > 0 && threat.RouteHits >= values.RouteHits) return(true);
		if (values.BaseCells > 0 && threat.Reached) return(true);
		return(threat.Tried && values.Losses > 0 && threat.Losses > 0);
	}

	/// Units to send out of able ones free to go: all of them up to Force; none when fewer than ForceMin are free (the
	/// threat then waits until enough are).
	inline int Force_Size(int able, Values const & values)
	{
		int const least = values.ForceMin > 1 ? values.ForceMin : 1;
		if (values.Force <= 0 || able < least) {
			return(0);
		}
		return(able < values.Force ? able : values.Force);
	}

	/// Units to draw from the attack teams still gathering at home when fewer than ForceMin are idle: exactly those missing
	/// from ForceMin, or none when the teams cannot give that many (nothing goes then, and no team is touched).
	inline int Draw_Size(int idle, int gathering, Values const & values)
	{
		int const least = values.ForceMin > 1 ? values.ForceMin : 1;
		if (values.Force < least || idle >= least || idle + gathering < least) {
			return(0);
		}
		return(least - idle);
	}

	/// May a vehicle go? As the attack teams' rule (aiattackctl.cpp Joins_Force): no deploy-to-fire artillery and nothing
	/// that deploys into a structure.
	inline bool May_Go(bool deploy_to_fire, bool deploys_into)
	{
		return(!deploy_to_fire && !deploys_into);
	}

	/// Is it whole enough to go? Below this health the tactics code (AITactics::Decide_Retreat) sends it back for repair.
	inline bool Is_Fit(int strength, int most, int retreat_percent)
	{
		int const least = retreat_percent < 1 ? 1 : (retreat_percent > 99 ? 99 : retreat_percent);
		return(most > 0 && (long long)strength * 100 / most >= least);
	}

	/// May its weapon go? Direct fire only: a projectile that hits the ground and does not arc (no indirect artillery).
	inline bool Fires_Direct(bool anti_ground, bool arcing)
	{
		return(anti_ground && !arcing);
	}

	/// A weapon's damage against an armour: its Attack times the warhead's modifier in whole percents (0 when either is
	/// none; capped, no overflow).
	inline int Damage_Score(int modifier_percent, int attack)
	{
		if (modifier_percent <= 0 || attack <= 0) {
			return(0);
		}
		long long const score = (long long)modifier_percent * attack;
		return(score > 2147483647LL ? 2147483647 : (int)score);
	}

	// One vehicle free to go, for the order of the picks.
	struct Pick
	{
		int Damage = 0;		// its weapon's damage against the hole's armour (Attack times the modifier in whole percents)
		int Immune = 0;		// 1 when the veins cannot hurt it
		int Cells = 0;		// from the hole
		int Id = 0;
	};

	/// The order of the picks: the most damage against the hole first, then vein-proof ones, then the nearest, then the
	/// lower id (a fixed order on every machine).
	inline bool Goes_Before(Pick const & a, Pick const & b)
	{
		if (a.Damage != b.Damage) return(a.Damage > b.Damage);
		if (a.Immune != b.Immune) return(a.Immune > b.Immune);
		if (a.Cells != b.Cells) return(a.Cells < b.Cells);
		return(a.Id < b.Id);
	}

	/// A force went out: the harm counted so far is answered.
	inline void Mark_Sent(Threat & threat, int frame)
	{
		threat.Sent = frame;
		threat.Damage = 0;
		threat.Losses = 0;
		threat.RouteHits = 0;
	}

	/// The force had its time and the hole still stands: the try failed. After Retry more frames the record may call
	/// for another (Is_Threat); the losses since the send are kept, damage and route hits start over. Returns true when
	/// it re-armed.
	inline bool Rearm(Threat & threat, int frame, Values const & values)
	{
		if (threat.Sent < 0 || frame - threat.Sent < values.GiveUp) {
			return(false);
		}
		threat.Sent = -1;
		threat.Tried = true;
		threat.RetryAt = frame + (values.Retry > 0 ? values.Retry : 0);
		threat.Damage = 0;
		threat.RouteHits = 0;
		return(true);
	}

	/// Harm by the veins of this hole to one object of the house.
	inline void Note_Harm(Threat & threat, int damage, bool destroyed)
	{
		if (damage > 0) {
			threat.Damage += damage;
		}
		if (destroyed) {
			threat.Losses++;
		}
	}
}
