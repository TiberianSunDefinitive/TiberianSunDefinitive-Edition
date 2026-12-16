/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// When a "new" skirmish computer goes after a veinhole (aiveinthreat.h): the trigger, the size of the force (three to
// six, waiting while fewer are free), who goes and in which order, and the next try after one that failed.

#include "aiveinthreat.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

AIVeinThreat::Threat Hole(void)
{
	AIVeinThreat::Threat threat;
	threat.HoleX = 139;
	threat.HoleY = 100;
	return(threat);
}

}

int main()
{
	using namespace AIVeinThreat;
	Values const values;
	int frame = 500;

	// The trigger.
	Threat empty;
	Check(Is_Empty(empty) && !Is_Threat(empty, values, 0), "an empty record never calls for a force");
	Threat threat = Hole();
	Check(!Is_Threat(threat, values, frame), "a hole that did nothing calls for nothing");
	Note_Harm(threat, 5, false);
	Check(!Is_Threat(threat, values, frame) && threat.Damage == 5, "a little damage is counted but is no threat");
	Note_Harm(threat, 5, true);
	Check(threat.Losses == 1 && !Is_Threat(threat, values, frame), "one loss is not enough at the defaults");
	Note_Harm(threat, 5, true);
	Check(Is_Threat(threat, values, frame), "two losses are a threat");
	threat = Hole();
	for (int i = 0; i < 120; i++) {
		Note_Harm(threat, 5, false);
	}
	Check(threat.Damage == 600 && Is_Threat(threat, values, frame), "600 hit points lost to the veins are a threat");
	threat = Hole();
	threat.RouteHits = 2;
	Check(!Is_Threat(threat, values, frame), "harvesters beside the veins on two looks: not yet");
	threat.RouteHits = 3;
	Check(Is_Threat(threat, values, frame), "on three looks the veins reached the harvest route");
	threat = Hole();
	threat.Reached = true;
	Check(Is_Threat(threat, values, frame), "veins at the base are a threat");

	// A force out, and the try after one that failed.
	frame = 1000;
	Mark_Sent(threat, frame);
	Check(!Is_Threat(threat, values, frame), "no second force while one is out");
	Check(threat.Damage == 0 && threat.Losses == 0 && threat.RouteHits == 0, "sending answers the harm counted so far");
	Check(!Rearm(threat, 1000 + values.GiveUp - 1, values), "the force has its time");
	frame = 1000 + values.GiveUp;
	Check(Rearm(threat, frame, values) && threat.Sent < 0 && threat.Tried, "the hole outlived the force: a try that failed");
	Check(threat.RetryAt == frame + values.Retry, "the next try waits Retry frames");
	Check(!Is_Threat(threat, values, frame + values.Retry - 1), "veins still at the base: not before the wait is over");
	Check(Is_Threat(threat, values, frame + values.Retry), "veins still at the base: tried again after the wait, no new harm needed");
	threat.Reached = false;
	Check(!Is_Threat(threat, values, frame + values.Retry), "veins gone from the base and no loss: no new try");
	Note_Harm(threat, 5, true);
	Check(Is_Threat(threat, values, frame + values.Retry), "after a try that failed, one more loss to the veins calls the next");

	// Losses while the force was out count for the next try.
	threat = Hole();
	Mark_Sent(threat, 2000);
	Note_Harm(threat, 5, true);
	Check(!Is_Threat(threat, values, 2001), "a loss while the force is out calls no second force at once");
	Check(Rearm(threat, 2000 + values.GiveUp, values) && threat.Losses == 1, "the losses since the send are kept");
	Check(Is_Threat(threat, values, 2000 + values.GiveUp + values.Retry), "and they bring the next try after the wait");
	threat = Hole();
	Mark_Sent(threat, 2000);
	Note_Harm(threat, 700, false);
	Rearm(threat, 2000 + values.GiveUp, values);
	Check(threat.Damage == 0 && !Is_Threat(threat, values, 2000 + values.GiveUp + values.Retry), "damage without a kill while the force was out does not");
	Values no_retry = values;
	no_retry.Retry = 0;
	threat = Hole();
	threat.Reached = true;
	Mark_Sent(threat, 3000);
	Rearm(threat, 3000 + values.GiveUp, no_retry);
	Check(Is_Threat(threat, no_retry, 3000 + values.GiveUp), "Retry 0: the next try at once");

	// The force: at least ForceMin, all of those free up to Force; with fewer free it waits.
	Check(Force_Size(0, values) == 0 && Force_Size(2, values) == 0, "fewer than three free: nothing goes, the threat waits");
	Check(Force_Size(3, values) == 3 && Force_Size(5, values) == 5, "three to six: all of those free go");
	Check(Force_Size(40, values) == values.Force, "never more than Force");
	Values off = values;
	off.Force = 0;
	Check(Force_Size(40, off) == 0, "Force 0 sends nothing");
	Values one = values;
	one.ForceMin = 0;
	Check(Force_Size(1, one) == 1 && Force_Size(0, one) == 0, "ForceMin 0 counts as one");

	// The attack teams still gathering at home make up the least force, and only that.
	Check(Draw_Size(1, 5, values) == 2 && Draw_Size(0, 3, values) == 3 && Draw_Size(2, 1, values) == 1, "teams at home give only what three needs");
	Check(Draw_Size(3, 5, values) == 0 && Draw_Size(6, 5, values) == 0, "three idle: no team is touched");
	Check(Draw_Size(1, 1, values) == 0 && Draw_Size(2, 0, values) == 0, "not enough even with the teams: none is taken, the threat waits");
	Check(Draw_Size(0, 9, off) == 0 && Draw_Size(0, 1, one) == 1, "Force 0 draws nothing; ForceMin 0 counts as one");

	// Who goes, and in which order.
	Check(Fires_Direct(true, false), "a direct-fire ground weapon may go");
	Check(!Fires_Direct(true, true), "arcing artillery stays home");
	Check(!Fires_Direct(false, false), "an anti-aircraft weapon cannot hurt the hole");
	Check(Damage_Score(100, 90) == 9000 && Damage_Score(0, 90) == 0 && Damage_Score(100, 0) == 0, "damage against the armour, whole numbers");
	Check(Damage_Score(2000000, 2000000) == 2147483647, "the damage score does not overflow");
	Check(May_Go(false, false), "an ordinary vehicle may go");
	Check(!May_Go(true, false), "deploy-to-fire artillery stays home, as from the attack teams");
	Check(!May_Go(false, true), "a vehicle that deploys into a structure stays home");
	Check(Is_Fit(400, 400, 35) && Is_Fit(140, 400, 35), "a whole vehicle goes, and one at the withdrawal health");
	Check(!Is_Fit(6, 230, 35) && !Is_Fit(139, 400, 35) && !Is_Fit(5, 0, 35), "one the tactics code would send back for repair stays home");
	Check(Is_Fit(4, 400, 0) && !Is_Fit(3, 400, 0) && Is_Fit(400, 400, 500), "the percent is held between 1 and 99, as there");
	Pick proof_far;
	proof_far.Immune = 1;
	proof_far.Cells = 30;
	proof_far.Id = 9;
	Pick near;
	near.Cells = 5;
	near.Id = 7;
	Pick near_low;
	near_low.Cells = 5;
	near_low.Id = 3;
	Pick far;
	far.Cells = 20;
	far.Id = 1;
	Pick strong_far;
	strong_far.Damage = 9000;
	strong_far.Cells = 40;
	strong_far.Id = 99;
	Check(Goes_Before(strong_far, proof_far) && Goes_Before(strong_far, near), "the most damage against the hole first");
	Check(Goes_Before(proof_far, near) && !Goes_Before(near, proof_far), "then vein-proof, however far");
	Check(Goes_Before(near, far) && !Goes_Before(far, near), "then the nearest");
	Check(Goes_Before(near_low, near) && !Goes_Before(near, near_low), "then the lower id");
	Check(!Goes_Before(near, near), "no pick goes before itself");

	// A rule switched off by its value.
	Values none = values;
	none.Losses = 0;
	none.Damage = 0;
	none.RouteHits = 0;
	none.BaseCells = 0;
	threat = Hole();
	threat.Losses = 9;
	threat.Damage = 9000;
	threat.RouteHits = 9;
	threat.Reached = true;
	Check(!Is_Threat(threat, none, frame), "every trigger set to 0: nothing calls for a force");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
