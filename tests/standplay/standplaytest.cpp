/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The decisions of the harness's scripted player (code/standplay.h).

#include "standplay.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


StandPlay::Look Fresh(int frame)
{
	StandPlay::Look look{};
	look.Frame = frame;
	look.PhaseFrame = frame;
	look.Alive = 1;
	look.Strength = 400;
	look.SortieStrength = 400;
	look.EnemyNear = true;
	return(look);
}

}


int main()
{
	using namespace StandPlay;

	// Reaction delay: a second is 20 frames at the default speed and 130 at the owner's fastest.
	Check(React_Frames(1000, 20) == 20 && React_Frames(1000, 130) == 130, "one second is 20 frames at default speed, 130 at fastest");
	Check(React_Frames(1500, 20) == 30 && React_Frames(250, 130) == 33, "fractions of a second round up");
	Check(React_Frames(0, 20) == 1 && React_Frames(-5, 0) == 1, "never less than one frame");
	Check(React_Frames(600000, 130) == 78000, "long delays do not overflow");

	Check(!Is_Decision_Frame(599, 600, 20) && Is_Decision_Frame(600, 600, 20) && Is_Decision_Frame(620, 600, 20)
		&& !Is_Decision_Frame(621, 600, 20), "the player looks on its first frame and every period after");
	Check(!Is_Decision_Frame(700, 600, 0), "a period of 0 never looks");

	Check(Distance(10, 0) == 10 && Distance(-7, 7) == 10 && Distance(6, -3) == 7 && Distance(0, -4) == 4, "distance: longer side plus half the shorter");

	Point const p = Between(Point{ 0, 0 }, Point{ 30, -15 }, 1, 3);
	Check(p.X == 10 && p.Y == -5, "a third of the way");
	Point const s = Stand_Off(Point{ 40, 0 }, Point{ 0, 0 }, 16);
	Check(s.X == 16 && s.Y == 0, "stand-off point on the line, range cells from the target");
	Point const near = Stand_Off(Point{ 10, 3 }, Point{ 0, 0 }, 16);
	Check(near.X == 10 && near.Y == 3, "already in range: stay put");

	Candidate list[] = { { 50, 1, 4 }, { 12, 0, 9 }, { 7, 0, 9 }, { 3, 2, 1 } };
	Check(Pick(list, 4) == 2, "lowest rank, then nearest, then lowest ID");
	Candidate swapped[] = { { 7, 0, 9 }, { 3, 2, 1 }, { 12, 0, 9 }, { 50, 1, 4 } };
	Check(swapped[Pick(swapped, 4)].Id == 7, "the pick does not depend on the list order");
	Check(Pick(list, 0) == -1, "no candidate, no pick");

	// A poking heavy unit: advances, fights, pulls back below half strength, rests, returns.
	Role const poke{ true, false, 50, 0, 450 };
	Look look = Fresh(1000);
	Check(Next(ADVANCE, poke, look) == ADVANCE, "nothing seen: keep advancing");
	look.TargetSeen = true;
	Check(Next(ADVANCE, poke, look) == ENGAGE, "enemy in reach: engage");
	look.Strength = 210;
	Check(Next(ENGAGE, poke, look) == ENGAGE, "above half strength: fight on");
	look.Strength = 190;
	Check(Next(ENGAGE, poke, look) == RETREAT, "below half strength: pull back");
	look.AtHome = false;
	Check(Next(RETREAT, poke, look) == RETREAT, "still on the way home");
	look.AtHome = true;
	Check(Next(RETREAT, poke, look) == REST, "home: rest");
	look.Frame = look.PhaseFrame + 449;
	Check(Next(REST, poke, look) == REST, "rests its full time");
	look.Frame = look.PhaseFrame + 450;
	Check(Next(REST, poke, look) == ADVANCE, "then a new sortie");
	look.Alive = 0;
	Check(Next(ENGAGE, poke, look) == GONE && Next(REST, poke, look) == GONE, "no unit left: gone");

	// A rush never pulls back.
	Role const rush{ false, false, 50, 0, 0 };
	look = Fresh(2000);
	look.TargetSeen = true;
	look.Strength = 10;
	look.Danger = true;
	Check(Next(ENGAGE, rush, look) == ENGAGE, "a rush fights to the end");

	// Bait: fights for a while, then runs.
	Role const bait{ true, false, 0, 60, 200 };
	look = Fresh(3000);
	look.TargetSeen = true;
	look.Frame = 3059;
	Check(Next(ENGAGE, bait, look) == ENGAGE, "bait fights until its time is up");
	look.Frame = 3060;
	Check(Next(ENGAGE, bait, look) == RETREAT, "then runs back past the ambush");
	{
		// A poke's hit and run is at its goal: a fight on the way goes on, and then the march.
		Role const striker{ true, false, 60, 200, 450, false, false, true };
		StandPlay::Look way = Fresh(3000);
		way.TargetSeen = true;
		way.Frame = 3200;
		Check(Next(ENGAGE, striker, way) == ENGAGE, "a poke far from its goal fights on past its strike time");
		way.TargetSeen = false;
		Check(Next(ENGAGE, striker, way) == ADVANCE, "and marches on when the enemy is gone");
		way.Strength = 100;
		Check(Next(ENGAGE, striker, way) == RETREAT, "but a lost fight still sends it home");
		way.Strength = 400;
		way.TargetSeen = true;
		way.NearGoal = true;
		Check(Next(ENGAGE, striker, way) == RETREAT, "near its goal the strike time sends it home");
	}

	// A raider runs from danger even unhurt.
	Role const raider{ true, false, 60, 0, 300 };
	look = Fresh(4000);
	look.TargetSeen = true;
	look.Danger = true;
	Check(Next(ENGAGE, raider, look) == RETREAT && Next(ADVANCE, raider, look) == RETREAT, "a raider runs from danger");

	// A hit-and-run raider strikes a target in reach before it heeds danger, and runs once its strike time is up.
	Role const hitrun{ true, false, 50, 150, 300, true };
	look = Fresh(4500);
	look.TargetSeen = true;
	look.Danger = true;
	Check(Next(ADVANCE, hitrun, look) == ENGAGE, "a hit-and-run raider strikes the harvester in reach despite danger");
	look.Frame = 4500 + 149;
	Check(Next(ENGAGE, hitrun, look) == ENGAGE, "and keeps striking while its strike time lasts");
	look.Strength = 190;
	Check(Next(ENGAGE, hitrun, look) == RETREAT, "unless it is hurt below its flee share");
	look.Strength = 400;
	look.Frame = 4500 + 150;
	Check(Next(ENGAGE, hitrun, look) == RETREAT, "then danger sends it home");
	look.TargetSeen = false;
	Check(Next(ADVANCE, hitrun, look) == RETREAT, "with nothing to strike, danger turns it back at once");
	look.TargetSeen = true;
	look.Danger = false;
	look.Strength = 190;
	Check(Next(ADVANCE, hitrun, look) == RETREAT, "a hurt raider does not start a strike");

	// An ambush goes to its post and waits there.
	Role const ambush{ false, true, 0, 0, 0 };
	look = Fresh(5000);
	Check(Next(ADVANCE, ambush, look) == ADVANCE, "on the way to the post");
	look.AtGoal = true;
	Check(Next(ADVANCE, ambush, look) == HOLD, "at the post: hold");
	look.TargetSeen = true;
	Check(Next(HOLD, ambush, look) == ENGAGE && Next(ADVANCE, ambush, look) == ENGAGE, "an enemy in reach of the post: engage");
	look.TargetSeen = false;
	Check(Next(ENGAGE, ambush, look) == ADVANCE, "enemy gone: back to the post");

	// Artillery holds at its stand-off point and runs from danger.
	Role const artillery{ true, true, 50, 0, 450 };
	look = Fresh(6000);
	look.AtGoal = true;
	look.TargetSeen = true;
	Check(Next(ADVANCE, artillery, look) == ENGAGE, "artillery at its point with a target: fire");
	look.Danger = true;
	Check(Next(ENGAGE, artillery, look) == RETREAT, "artillery runs from danger");
	{
		Role const guns{ true, true, 50, 0, 450, false, true };
		StandPlay::Look away = Fresh(9000);
		away.EnemyNear = false;
		Check(Next(RETREAT, guns, away) == REST, "a short retreat ends once no armed enemy is near");
		away.EnemyNear = true;
		Check(Next(RETREAT, guns, away) == RETREAT, "but not while one is");
		away.EnemyNear = false;
		away.Strength = 100;
		Check(Next(RETREAT, guns, away) == RETREAT, "and a hurt squad goes on home");
		away.Strength = 400;
		Check(Next(RETREAT, artillery, away) == RETREAT, "without the flag a retreat ends only at home");
	}

	Check(Next(GONE, poke, Fresh(7000)) == ADVANCE, "a new wave starts a sortie");
	Check(Phase_Name(HOLD)[0] == 'H' && Phase_Name((Phase)99)[0] == '?', "phase names");

	// Hurt with nothing in sight to pull back from (a veinhole on the way): it presses on.
	{
		StandPlay::Look look = Fresh(5000);
		look.Strength = 190;
		look.EnemyNear = false;
		Check(Next(ADVANCE, poke, look) == ADVANCE, "hurt by nothing it can see: it presses on");
		look.EnemyNear = true;
		Check(Next(ADVANCE, poke, look) == RETREAT, "hurt with an armed enemy near: it pulls back");
	}

	// What the player remembers between looks.
	{
		static Memory memory;
		memory.Clear();
		memory.See(Known{ 30, Point{ 100, 100 }, false, true });
		memory.See(Known{ 20, Point{ 90, 100 }, true, false });
		memory.See(Known{ 10, Point{ 50, 50 }, false, false });
		memory.See(Known{ 30, Point{ 101, 100 }, false, true });
		Check(memory.Count == 3 && memory.Items[0].At.X == 101, "a building seen again is updated, not added");
		auto const armed_first = [](Known const & k) { return(k.Armed ? 0 : 1); };
		Check(memory.Best(Point{ 0, 0 }, armed_first) == 1, "an armed building ranks before a nearer unarmed one");
		Check(memory.Best(Point{ 0, 0 }, [](Known const & k) { return(k.Refinery ? 0 : -1); }) == 0, "the refinery");
		Check(memory.Best(Point{ 0, 0 }, [](Known const & k) { return(k.Id == 99 ? 0 : -1); }) == -1, "none ranked: -1");
		Check(memory.Best(Point{ 0, 0 }, [](Known const &) { return(0); }) == 2, "same rank: the nearest");
		Check(memory.Forget([](Known const & k) { return(k.Id == 20); }) == 1 && memory.Count == 2 && memory.Items[1].Id == 10,
			"forgetting keeps the order of the rest");
		Check(!memory.Visited(3), "no start looked at yet");
		memory.Visit(3);
		memory.Visit(40);
		Check(memory.Visited(3) && !memory.Visited(2) && !memory.Visited(40), "a start looked at is remembered");
		for (int id = 0; id < Memory::MAX + 5; id++) {
			memory.See(Known{ 1000 + id, Point{ 0, 0 }, false, false });
		}
		Check(memory.Count == Memory::MAX, "the memory stops at its cap");
		memory.Clear();
		Check(memory.Count == 0 && !memory.Visited(3), "a new match forgets everything");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
