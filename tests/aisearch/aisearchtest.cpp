/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The search record of a new computer house: the states of the possible starts, the order of the looks, the best
// guess, the bases, the record's round trip and digest, and the ground travel walk.

#include "aibase.h"
#include "aisearch.h"

#include <cstdio>
#include <limits>
#include <set>
#include <vector>

using namespace AISearch;

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// Four starts on a square 100 cells wide, home at spot 0 (0,0); spots 1 (100,0), 2 (100,100), 3 (0,100), and a far
// spot 4 (200,200). Travel is the straight distance except where noted.
Record Square(void)
{
	Record record;
	record.Started = true;
	record.Home = 0;
	record.HomeX = 0;
	record.HomeY = 0;
	record.Enemies = 1;
	int const xs[5] = { 0, 100, 100, 0, 200 };
	int const ys[5] = { 0, 0, 100, 100, 200 };
	for (int spot = 1; spot < 5; spot++) {
		Start start;
		start.Spot = spot;
		start.X = xs[spot];
		start.Y = ys[spot];
		record.Starts.push_back(start);
	}
	for (int a = 0; a < 5; a++) {
		for (int b = 0; b < 5; b++) {
			record.Travel[a][b] = Cell_Distance(xs[a], ys[a], xs[b], ys[b]);
		}
	}
	return(record);
}


auto const Any = [](int) { return(true); };


void Test_States(void)
{
	Record record = Square();
	int base = -1;
	bool added = false;

	Check(Note_Look(record, 0, false, 100) && record.Starts[0].State == START_UNCONFIRMED, "a look walls could block leaves a start unconfirmed");
	Check(Note_Look(record, 0, true, 110) && record.Starts[0].State == START_EMPTY, "a clear look makes an unconfirmed start empty");
	Check(!Note_Look(record, 0, false, 120) && record.Starts[0].State == START_EMPTY, "a later ground look leaves an empty start empty");

	unsigned const probable = Note_Probable(record, 105, 98, 12, 200);
	Check(probable == 2u && record.Starts[1].State == START_PROBABLY, "a wall, a shot or a death near a start makes it probably taken");
	Check(!Note_Look(record, 1, true, 210) && record.Starts[1].State == START_PROBABLY, "a look that sees nothing leaves probably taken as it is");
	Check(record.Starts[1].Looked && record.Starts[1].LookedClear, "the look still counts as made");

	unsigned const taken = Note_Building(record, 96, 104, 5, 300, 12, 20, 1800, base, added);
	Check(taken == 2u && record.Starts[1].State == START_TAKEN && record.Starts[1].Owner == 5, "a building near a start makes it taken by its owner");
	Check(added && base == 0 && record.Bases.size() == 1 && record.Bases[0].Found == 300, "the first building of a house founds a base");
	Check(record.Bases[0].NextRecheck == 2100 && (record.Found & (1u << 5)) != 0, "the base is due a re-check after the wait, its owner is found");
	Note_Building(record, 110, 104, 5, 320, 12, 20, 1800, base, added);
	Check(!added && base == 0 && record.Bases.size() == 1 && record.Bases[0].LastSeen == 320, "a building within the base reach joins the base");
	Note_Building(record, 10, 190, 5, 330, 12, 20, 1800, base, added);
	Check(added && record.Bases.size() == 2, "a building of the same house far away is a second base: found counts per base");
	Check(Note_Probable(record, 0, 100, 12, 340) == 4u && Note_Probable(record, 96, 104, 12, 350) == 0u, "a taken start does not fall back to probably taken");

	Check(Found_Enemies(record) == 1 && Live_Bases(record) == 2, "two bases of one enemy are one enemy found");
	record.Bases[0].State = BASE_CLOAKED;
	Check(Live_Bases(record) == 2, "a base possibly cloaked still counts as found");
	record.Bases[0].State = BASE_GONE;
	record.Bases[1].State = BASE_GONE;
	Check(Live_Bases(record) == 0 && Found_Enemies(record) == 0, "bases gone count for nothing");
}


void Test_Rounds(void)
{
	Record record = Square();
	Check(!End_Round(record, 10), "a round does not end while a start is unlooked");
	Note_Look(record, 0, false, 20);
	Note_Look(record, 1, true, 30);
	Note_Look(record, 2, false, 40);
	Check(!End_Round(record, 50), "nor with one start left");
	Note_Probable(record, 200, 200, 12, 55);
	Note_Look(record, 3, false, 60);
	Check(End_Round(record, 70) && record.Rounds == 1, "every start looked at and nobody found: a new round");
	bool all = true;
	for (Start const & start : record.Starts) {
		all = all && start.State == START_UNCONFIRMED && !start.Looked && !start.LookedClear;
	}
	Check(all, "every start, empty and probably taken too, goes back to unconfirmed");
	Check(!End_Round(record, 80), "the new round needs new looks");
	Check(record.RoundAt == 70, "the round's start is kept");
	for (int index = 0; index < 4; index++) {
		Note_Look(record, index, false, 90);
	}
	Check(!End_Round(record, 100, 3600), "a round lasts at least its minimum, however soon every start is looked at");
	Check(End_Round(record, 3670, 3600) && record.Rounds == 2 && record.RoundAt == 3670, "then it ends");

	Record found = Square();
	int base = -1;
	bool added = false;
	Note_Building(found, 100, 0, 3, 5, 12, 20, 1800, base, added);
	for (int index = 0; index < 4; index++) {
		Note_Look(found, index, true, 10);
	}
	Check(!End_Round(found, 20), "no new round once a base is found");
}


void Test_Order(void)
{
	Record record = Square();
	Check(Next_Start(record, 0, 0, 0, 0, false, false, Any) == 0, "role 0: the nearest start by travel from home first");
	record.Travel[0][1] = 500;
	Check(Next_Start(record, 0, 0, 0, 0, false, false, Any) == 2, "by ground travel, not by the straight line");
	record.Travel[0][1] = 100;
	bool changed = false;
	Apply_Look(record, 0, 0, NEED_OVER_WALLS, 10, changed);
	Check(Next_Start(record, 1, 100, 0, 0, false, false, Any) == 1, "then the next nearest from where the scout stands");
	Check(Next_Start(record, 1, 100, 0, 0, true, false, Any) == 0, "a scout walls do not stop looks again at a start walls hid from a ground look");

	// Fix round 1 of round 2 (F1): an aircraft's look past the cloak frame leaves only a sensor's look; it is not given
	// back to a flying scout standing over it (nor to any scout walls do not stop), which goes on to the next start.
	Record air = Square();
	Apply_Look(air, 0, Look_Settles(false, false), Look_Leaves(false, false, false, true), 9000, changed);
	Check(air.Starts[0].State == START_UNCONFIRMED && air.Starts[0].Need == NEED_SENSOR, "an aircraft's look after the cloak frame leaves a sensor's need");
	Check(Next_Start(air, 1, 100, 0, 0, true, true, Any) != 0 && Next_Start(air, 1, 100, 0, 0, true, true, Any) == 1,
		"a flying scout over that start is not given it again: it flies on to the next");
	Check(Next_Start(air, 1, 100, 0, 1, true, false, Any) != 0, "nor is a scout that sees over walls, in either role");
	Check(!Is_Candidate(air.Starts[0], true) && !Is_Candidate(air.Starts[0], false), "a start that wants a sensor only is no candidate for a plain look");
	air.Starts[0].Need = NEED_OVER_WALLS | NEED_SENSOR;
	Check(Is_Candidate(air.Starts[0], true) && !Is_Candidate(air.Starts[0], false), "one that also wants a look over walls is, for a scout walls do not stop");
	Check(Next_Start(record, 1, 100, 0, 0, false, false, [](int index) { return(index != 1); }) == 2, "a start another scout heads for is left to it");

	Record four = Square();
	Check(Unknown_Count(four) == 4, "four starts unknown");
	int const first = Next_Start(four, 0, 0, 0, 0, false, false, Any);
	int const second = Next_Start(four, 0, 0, 0, 1, false, false, Any);
	Check(first == 0 && second == 3, "role 1 takes the last start of the tour from home while more than three are unknown");
	Note_Look(four, 3, false, 5);
	Check(Next_Start(four, 0, 0, 0, 1, false, false, Any) == Next_Start(four, 0, 0, 0, 0, false, false, Any), "with three unknown both roles take the nearest");

	Record done = Square();
	for (int index = 0; index < 4; index++) {
		Note_Look(done, index, true, 5);
	}
	Check(Next_Start(done, 0, 0, 0, 0, true, true, Any) == -1, "nothing left once every start is empty");
}


void Test_Guess(void)
{
	Record record = Square();
	Check(Best_Guess(record) == 1, "the guess: the nearest start not ruled out");
	Note_Look(record, 0, true, 10);
	Check(Best_Guess(record) == 3, "an empty start is ruled out");
	Note_Probable(record, 200, 200, 12, 20);
	Check(Best_Guess(record) == 4, "a probably taken start before a nearer unknown one");
	Note_Look(record, 1, true, 30);
	Note_Look(record, 2, true, 40);
	Record two = Square();
	two.Starts.resize(1);
	Check(Best_Guess(two) == 1 && Live_Bases(two) == 0, "two starts: the other one is the guess by elimination, not a find");
	Record none = Square();
	for (int index = 0; index < 4; index++) {
		Note_Look(none, index, true, 5);
	}
	Check(Best_Guess(none) == -1, "no guess when every start is empty");
}


void Test_Bases(void)
{
	Record record = Square();
	int base = -1;
	bool added = false;
	Note_Building(record, 200, 200, 2, 100, 12, 20, 1800, base, added);
	Note_Building(record, 100, 0, 3, 150, 12, 20, 1800, base, added);
	Check(Nearest_Base(record) == 1, "the found base nearest home");
	Check(Due_Recheck(record, 1899) == -1 && Due_Recheck(record, 1900) == 0, "a re-check falls due after its wait");
	Check(Due_Recheck(record, 1950) == 0 && Due_Recheck(record, 1800) == -1, "the earliest due first");
	bool spread = true;
	std::set<int> waits;
	for (uint32_t salt = 0; salt < 200; salt++) {
		int const wait = Recheck_Wait(1800, 2700, salt);
		spread = spread && wait >= 1800 && wait <= 2700;
		waits.insert(wait);
	}
	Check(spread && waits.size() > 50, "re-check waits lie between 2 and 3 game minutes and spread");
	Check(Recheck_Wait(1800, 2700, 7) == Recheck_Wait(1800, 2700, 7), "the wait is the same on every machine");
	int const lowest = std::numeric_limits<int>::min();
	int const highest = std::numeric_limits<int>::max();
	Check(Recheck_Wait(lowest, highest, 7) == lowest, "the whole range of numbers has a wait as well");
	Check(Recheck_Wait(0, highest, 7) >= 0 && Recheck_Wait(-5, 5, 7) >= -5 && Recheck_Wait(-5, 5, 7) <= 5, "a wait stays inside its span");

	int x = 0;
	int y = 0;
	Standoff_Point(100, 100, 0, 100, 30, x, y);
	Check(x == 70 && y == 100, "a re-check looks from outside the reach of the defences seen, toward home");
	Standoff_Point(100, 100, 90, 100, 30, x, y);
	Check(x == 90 && y == 100, "never past home");
}


void Test_Scouts(void)
{
	Record record = Square();
	Check(Note_Scout(record, 11, 1, 10) == 0 && Note_Scout(record, 12, 3, 10) == 1, "the first scout takes role 0, the second role 1");
	Check(Note_Scout(record, 11, 2, 20) == 0 && record.Scouts[0].Target == 2, "a scout keeps its role when sent again");
	Scout const gone = Remove_Scout(record, 11);
	Check(gone.ID == 11 && gone.Role == 0 && record.Scouts.size() == 1, "a dead scout leaves the list");
	Check(Note_Scout(record, 13, -1, 30) == 0, "its replacement takes the free role");
	for (int loss = 0; loss < MAX_LOSSES + 3; loss++) {
		Note_Loss(record, loss, loss, loss, LOSS_DIED);
	}
	Check((int)record.Losses.size() == MAX_LOSSES && record.Losses.front().Frame == 3, "losses keep the latest sixteen");
}


void Test_Dedicated(void)
{
	Record record = Square();
	Check(Scouts_Wanted(record) == 2, "a second scout while more than three starts are unknown and nobody is found");
	Note_Scout(record, 11, TARGET_REST, 10, SCOUT_DEDICATED);
	Note_Scout(record, 20, 2, 12, SCOUT_LOOKER);
	Check(Scouts_Out(record) == 1 && Free_Role(record) == 1, "a looker is no dedicated scout; the next scout takes role 1");
	Check(Note_Scout(record, 12, TARGET_REST, 14, SCOUT_DEDICATED) == 1, "the second dedicated scout goes the other way round");
	record.Starts[0].State = START_UNCONFIRMED;
	Check(Scouts_Wanted(record) == 1, "one scout once three or fewer starts are unknown");
	for (int id = 30; id < 30 + MAX_SCOUTS; id++) {
		Note_Scout(record, id, TARGET_REST, 20, SCOUT_LOOKER);
	}
	bool kept = false;
	for (Scout const & scout : record.Scouts) {
		kept = kept || scout.ID == 11;
	}
	Check(kept && (int)record.Scouts.size() == MAX_SCOUTS, "a full list drops a looker, never a dedicated scout");
	Check(Speed_Scaled(7) == 17 && Speed_Scaled(100) == 255 && Speed_Scaled(-5) == 0, "a Speed= value scales as the rules read it");
}


void Test_Backoff(void)
{
	Check(Backoff_Wait(0, 900, 1800, 3600) == 0 && Backoff_Wait(1, 900, 1800, 3600) == 900
		&& Backoff_Wait(2, 900, 1800, 3600) == 1800 && Backoff_Wait(3, 900, 1800, 3600) == 3600
		&& Backoff_Wait(7, 900, 1800, 3600) == 3600, "replacement at once, then 900, 1,800 and 3,600 frames");

	Record record = Square();
	Scout scout;
	scout.ID = 11;
	scout.Target = 3;
	scout.Sent = 100;
	scout.Kind = SCOUT_DEDICATED;
	Check(!Loss_Is_News(record, scout, 50, 50, 6), "lost far from every start with nothing learned: no news");
	Check(Loss_Is_News(record, scout, 97, 4, 6), "lost within sight of a possible start: news (it saw what shot it)");
	record.News = 150;
	Check(Loss_Is_News(record, scout, 50, 50, 6), "something learned since it was sent: news");
	Scout recheck = scout;
	recheck.Target = TARGET_RECHECK;
	Check(!Loss_Is_News(record, recheck, 97, 4, 6), "a scout lost on a re-check counts toward the back-off whatever it saw");

	record.News = -1;
	int wait = Note_Dedicated_Loss(record, scout, 50, 50, 200, LOSS_DIED, false, 900, 1800, 3600, 2);
	Check(wait == 0 && record.ReplaceAt == 200 && record.Backoff == 1 && record.Lost == 1, "the first loss is replaced at once");
	Check(record.Means == MEANS_FAST, "one loss on an approach keeps the fast means");
	wait = Note_Dedicated_Loss(record, scout, 50, 50, 400, LOSS_DIED, false, 900, 1800, 3600, 2);
	Check(wait == 900 && record.ReplaceAt == 1300 && record.Backoff == 2, "the second waits 900 frames");
	Check(record.Means == MEANS_STRONG, "two losses on one approach: a hover unit, an aircraft or an armed group");
	wait = Note_Dedicated_Loss(record, scout, 50, 50, 1400, LOSS_TURNED_BACK, false, 900, 1800, 3600, 2);
	Check(wait == 1800 && record.TurnedBack == 1, "a scout that turns back counts as a loss");
	wait = Note_Dedicated_Loss(record, scout, 50, 50, 3300, LOSS_DIED, false, 900, 1800, 3600, 2);
	Check(wait == 3600 && record.Backoff == MAX_BACKOFF, "then 3,600 frames");
	wait = Note_Dedicated_Loss(record, scout, 50, 50, 7000, LOSS_DIED, false, 900, 1800, 3600, 2);
	Check(wait == 3600, "and 3,600 frames from then on");
	wait = Note_Dedicated_Loss(record, scout, 97, 4, 8000, LOSS_DIED, true, 900, 1800, 3600, 2);
	Check(wait == 0 && record.Backoff == 1 && record.Losses.back().News, "news resets the wait: replaced at once");

	Scout other = scout;
	other.Target = 1;
	Note_Dedicated_Loss(record, other, 50, 50, 9000, LOSS_DIED, false, 900, 1800, 3600, 2);
	Check(record.Means == MEANS_FAST, "a loss on another approach goes back to the fast means");
	Scout rest = scout;
	rest.Target = TARGET_REST;
	Note_Dedicated_Loss(record, rest, 50, 50, 9100, LOSS_DIED, false, 900, 1800, 3600, 2);
	Note_Dedicated_Loss(record, rest, 50, 50, 9200, LOSS_DIED, false, 900, 1800, 3600, 2);
	Check(record.Means == MEANS_FAST, "losses on other ground are no approach");
}


void Test_Team_Goals(void)
{
	Record record = Square();
	Check(Best_Guess(record) == 1 && Team_Guess(record, 500, 100, 2700) == 1, "a team takes the best guess");
	Claim_Goal(record, 500, 1, 100);
	Check(Team_Guess(record, 501, 200, 2700) == 3, "a second team takes the next start nobody claimed");
	Claim_Goal(record, 501, 3, 200);
	Check(Team_Guess(record, 500, 300, 2700) == 1, "a team keeps its own claim");
	Check(Team_Guess(record, 502, 300, 2700) == 2, "a third team the start after");
	Claim_Goal(record, 502, 2, 300);
	Claim_Goal(record, 503, 4, 300);
	Check(Team_Guess(record, 504, 400, 2700) == 1, "with every start claimed, teams share the best guess");
	Check(Team_Guess(record, 501, 2850, 2700) == 3 && Team_Guess(record, 504, 2850, 2700) == 1, "a claim runs out after the claim time");
	record.Starts[0].State = START_EMPTY;
	Check(Team_Guess(record, 500, 400, 2700) != 1, "a claim on a start ruled out is dropped");
	Check(Prune_Goals(record, 2950, 2700) && record.Goals.size() == 2, "old claims are pruned");
	for (int team = 600; team < 600 + MAX_GOALS + 2; team++) {
		Claim_Goal(record, team, 4, 3100);
	}
	Check((int)record.Goals.size() == MAX_GOALS, "the claim list stays bounded");
}


// Review F10: a goal ground units cannot reach is skipped, not parked at.
void Test_Unreachable_Goals(void)
{
	Record record = Square();
	unsigned const one = 1u << 1;
	Check(Team_Guess(record, 500, 100, 2700, one) == 3, "a team skips the best guess when its ground units cannot reach it");
	Claim_Goal(record, 500, 1, 100);
	Check(Team_Guess(record, 500, 200, 2700, one) == 3, "a team drops its own claim on a start it cannot reach");
	Check(Guess_Excluding(record, one) == 3, "a hunter takes the next guess ground can reach");
	Check(Team_Guess(record, 501, 200, 2700, (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4)) == -1, "no start in reach: no guess");
	Check(Team_Guess(record, 501, 200, 2700, 0) == 3 && Team_Guess(record, 502, 200, 2700) == 3, "with every start in reach, as before");
}


// Review F1: a dedicated scout's death is counted once, whether the dying unit is found first or its deletion is.
void Test_Scout_Death_Once(void)
{
	Check(Orphan_Fate(false, 0, false) == ORPHAN_GONE, "a scout whose object is gone is only taken off the list");
	Check(Orphan_Fate(true, 0, true) == ORPHAN_DIED, "a scout out of its team at strength 0 is dying: its death counts now");
	Check(Orphan_Fate(true, 50, false) == ORPHAN_DIED, "an inactive object is dying too");
	Check(Orphan_Fate(true, 50, true) == ORPHAN_LEFT, "a living scout out of its team is let go, not counted as lost");

	Record record = Square();
	Note_Scout(record, 11, 3, 100, SCOUT_DEDICATED);
	// The scout control finds it dying out of its team and counts it.
	Scout const first = Remove_Scout(record, 11);
	if (first.ID >= 0 && first.Kind == SCOUT_DEDICATED && first.Back < 0) {
		Note_Dedicated_Loss(record, first, 50, 50, 200, LOSS_DIED, false, 900, 1800, 3600, 2);
	}
	// Later the deletion of the object looks for it.
	Scout const second = Remove_Scout(record, 11);
	if (second.ID >= 0 && second.Kind == SCOUT_DEDICATED && second.Back < 0) {
		Note_Dedicated_Loss(record, second, 50, 50, 210, LOSS_DIED, false, 900, 1800, 3600, 2);
	}
	Check(first.ID == 11 && second.ID == -1 && record.Lost == 1 && record.Backoff == 1 && record.Losses.size() == 1,
		"the death is counted once: the deletion finds no entry");
	Check(Scouts_Out(record) == 0, "and no scout is out any more, so a replacement may go");
}


void Test_Clear_Look(void)
{
	Check(Clear_Look(false, false, false, false), "a unit walls do not stop proves a start empty when no enemy can hide a base");
	Check(!Clear_Look(false, false, false, true), "not when an enemy is or may be of a side with a stealth generator");
	Check(Clear_Look(true, true, false, true) && Clear_Look(false, true, true, true), "a sensor's range always proves it");
	Check(!Clear_Look(true, false, false, false), "a look walls could block never does");
	Check(!Clear_Look(false, false, true, false), "with the sensor key only a sensor does");
}


void Test_Record(void)
{
	Record record = Square();
	int base = -1;
	bool added = false;
	Note_Building(record, 100, 0, 3, 150, 12, 20, 1800, base, added);
	Note_Look(record, 2, false, 160);
	Note_Scout(record, 77, 3, 170);
	Note_Loss(record, 5, 6, 180, LOSS_TURNED_BACK);
	record.ReplaceAt = 2700;
	record.Backoff = 2;
	record.Guess = 4;
	record.Enemy = 3;
	record.Rounds = 1;
	record.Bases[0].Killed = 190;
	record.Bases[0].Checked = 2;
	Note_Scout(record, 78, TARGET_RECHECK, 175, SCOUT_DEDICATED);
	record.Scouts.back().Back = 176;
	record.Scouts.back().Leg = 177;
	Scout lost;
	lost.Target = 2;
	Note_Dedicated_Loss(record, lost, 9, 9, 185, LOSS_DIED, true, 900, 1800, 3600, 2);
	record.News = 186;
	record.Want = 4;
	record.WantAir = true;
	record.Pending = 99;
	record.NextTry = 187;
	record.NextRest = 188;
	record.Sent = 3;
	record.NoScout = 600;
	record.CloakPossible = true;
	record.Begun = 22;
	record.WantFor = NEED_SENSOR;
	record.PendingFor = NEED_OVER_WALLS;
	record.RoundAt = 177;
	record.Starts[1].Need = NEED_OVER_WALLS | NEED_SENSOR;
	record.Scouts.back().Does = NEED_SENSOR;
	record.Scouts.back().Repeat = 2;
	record.Scouts.back().MovedAt = 170;
	record.Scouts.back().LastX = 41;
	record.Scouts.back().LastY = 42;
	Claim_Goal(record, 501, 3, 189);

	AIBlock::Writer out;
	Write_Record(record, out);
	AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
	Record back;
	Check(Read_Record(in, back) && in.At_End(), "the record reads back whole");
	AIBlock::Writer again;
	Write_Record(back, again);
	Check(again.Bytes == out.Bytes, "and writes the same bytes again");
	Check(Digest(back) == Digest(record) && Digest(record) != 0, "a loaded record has the digest of the saved one");

	Record changed = record;
	changed.Starts[3].Looked = true;
	Check(Digest(changed) != Digest(record), "every change shows in the digest");
	Record moved = record;
	moved.Scouts.back().MovedAt = 171;
	Record needed = record;
	needed.Starts[0].Need = NEED_SENSOR;
	Check(Digest(moved) != Digest(record) && Digest(needed) != Digest(record), "so do a scout's last move and a start's need");
	Record rounded = record;
	rounded.RoundAt = 178;
	Check(back.RoundAt == 177 && Digest(rounded) != Digest(record), "and the frame the round began");
	Check(back.Begun == 22 && back.WantFor == NEED_SENSOR && back.PendingFor == NEED_OVER_WALLS && back.Starts[1].Need == 3
		&& back.Scouts.back().Does == NEED_SENSOR && back.Scouts.back().Repeat == 2 && back.Scouts.back().LastY == 42,
		"the fields of version 3 come back");
	Check(Digest(Record()) == 0, "a record that never started digests to 0");

	AIBlock::Writer empty;
	Write_Record(Record(), empty);
	AIBlock::Reader empty_in(empty.Bytes.data(), empty.Bytes.size());
	Record cleared = record;
	Check(Read_Record(empty_in, cleared) && !cleared.Started && cleared.Starts.empty(), "an empty record reads back empty");

	std::vector<unsigned char> cut(out.Bytes.begin(), out.Bytes.begin() + out.Bytes.size() / 2);
	AIBlock::Reader cut_in(cut.data(), cut.size());
	Record broken = record;
	Check(!Read_Record(cut_in, broken) && !broken.Started, "a record cut short loads as empty");

	AIBlock::Writer other;
	other.Put(RECORD_VERSION + 1);
	other.Put(1);
	AIBlock::Reader other_in(other.Bytes.data(), other.Bytes.size());
	Record future = record;
	Check(!Read_Record(other_in, future) && !future.Started, "a record of another version loads as empty");
}


// Round 2 (walled): ground reach is the travel table of the match start, never the zones of later walls.
void Test_Ground_Reach(void)
{
	Record record = Square();
	Check(Ground_Reach(record, 2) == 1, "a start the table reaches from home is reachable");
	record.Travel[0][3] = -1;
	Check(Ground_Reach(record, 3) == 0, "one the table does not reach is not");
	Record nohome = Square();
	nohome.Home = -1;
	Check(Ground_Reach(nohome, 2) == -1, "without a home start the caller asks the live zone");
	Record norow = Square();
	for (int b = 1; b < MAX_STARTS; b++) {
		norow.Travel[0][b] = -1;
	}
	Check(Ground_Reach(norow, 2) == -1, "nor when the table has no row for home (zone 0 at the waypoint)");
}


// Round 2 (seer, aircraft): what a look settles and leaves, and from how far it counts.
void Test_Looks(void)
{
	Check(Look_Leaves(false, false, false, false) == 0, "a look past no wall with no cloak possible is clear");
	Check(Look_Leaves(true, false, false, false) == NEED_OVER_WALLS, "a wall on the line leaves a look over walls");
	Check(Look_Leaves(false, false, false, true) == NEED_SENSOR, "a cloak possible leaves a sensor's look");
	Check(Look_Leaves(true, true, false, true) == 0 && Look_Settles(true, true) == (NEED_OVER_WALLS | NEED_SENSOR), "a sensor settles both");
	Check(Look_Leaves(false, false, true, false) == NEED_SENSOR, "the sensor key wants a sensor for every empty start");
	Check(Look_Settles(false, false) == NEED_OVER_WALLS && Look_Settles(true, false) == 0, "a look past no wall settles the walls only");
	Check(Clear_Look(true, false, false, false) == (Look_Leaves(true, false, false, false) == 0), "Clear_Look agrees with Look_Leaves");
	Check(!Cloak_Now(true, 7999, 8000) && Cloak_Now(true, 8000, 8000) && !Cloak_Now(false, 20000, 8000),
		"a cloak is possible only from the cloak frame on, and only against a side that may own one");
	Check(Cloak_Frame(8000, 800, 800) == 8000 && Cloak_Frame(8000, 300, 800) == 3000 && Cloak_Frame(8000, 1600, 800) == 16000,
		"the cloak frame scales with the build speed (MeatGrinder's .3 gives 3,000)");
	Check(!Gone_After_Kill(-1, 5000, 9000, 4500) && !Gone_After_Kill(3000, 2999, 6000, 4500) && Gone_After_Kill(3000, 3000, 3001, 4500)
		&& Gone_After_Kill(3000, -1, 7500, 4500) && !Gone_After_Kill(3000, -1, 7499, 4500),
		"a base with a building seen destroyed is gone once its whole area was seen since, or after the wait");
	Check(Means_Now(MEANS_STRONG, false) == MEANS_FAST && Means_Now(MEANS_STRONG, true) == MEANS_STRONG && Means_Now(MEANS_FAST, false) == MEANS_FAST,
		"the strong means falls back to the plain scout while none can be had, and comes back once it can");
	Check(Cloak_Frame(8000, 0, 800) == 8000 && Cloak_Frame(8000, 300, 0) == 8000 && Cloak_Frame(8000, 333, 800) == 3330,
		"a build speed or reference of zero keeps the key's frame; whole numbers round down");
	Check(Look_Reach(6, 3) == 3 && Look_Reach(10, 3) == 7, "a ground sight keeps the margin");
	Check(Look_Reach(2, 3) == 1 && Look_Reach(1, 3) == 1, "an aircraft's short sight still looks at the cell under it");

	Record record = Square();
	bool state = false;
	Check(Apply_Look(record, 0, 0, NEED_SENSOR, 100, state) && state && record.Starts[0].State == START_UNCONFIRMED
		&& record.Starts[0].Need == NEED_SENSOR, "a ground look after the cloak frame leaves the start unconfirmed, wanting a sensor");
	Check(!Apply_Look(record, 0, NEED_OVER_WALLS, 0, 110, state) && !state && record.Starts[0].State == START_UNCONFIRMED
		&& record.Starts[0].Need == NEED_SENSOR, "an aircraft's look settles no cloak");
	Check(Apply_Look(record, 0, NEED_OVER_WALLS | NEED_SENSOR, 0, 120, state) && state && record.Starts[0].State == START_EMPTY
		&& record.Starts[0].Need == 0, "a sensor's look proves it empty");
	Check(Apply_Look(record, 1, NEED_OVER_WALLS, 0, 130, state) && record.Starts[1].State == START_EMPTY,
		"before the cloak frame a start seen clearly is empty");
	Check(Apply_Look(record, 2, 0, NEED_OVER_WALLS, 140, state) && record.Starts[2].State == START_UNCONFIRMED
		&& record.Starts[2].Need == NEED_OVER_WALLS, "a look from outside walls leaves it unconfirmed, never empty");
	Check(!Apply_Look(record, 2, 0, NEED_OVER_WALLS, 150, state), "the same look again changes nothing");
	Note_Probable(record, 0, 100, 12, 160);
	Check(record.Starts[2].State == START_PROBABLY, "an enemy wall seen near it makes it probably taken");
	Check(Apply_Look(record, 2, NEED_OVER_WALLS, 0, 170, state) && !state && record.Starts[2].State == START_PROBABLY
		&& record.Starts[2].Need == 0, "a look over the walls that sees nothing settles it, and it stays probably taken");
}


// Round 2 (seer): which start wants a second look and which seer goes where.
void Test_Seer(void)
{
	Check(Seer_Does(true, false, false) == NEED_OVER_WALLS && Seer_Does(false, true, false) == NEED_OVER_WALLS, "aircraft and units that see over walls settle walls");
	Check(Seer_Does(false, false, true) == NEED_SENSOR && Seer_Does(false, false, false) == 0, "a mobile sensor settles a cloak; any other unit nothing");
	Record record = Square();
	Check(Seer_Need(record, 12) == 0, "no start wants a second look before any was looked at");
	bool state = false;
	Apply_Look(record, 1, 0, NEED_SENSOR, 100, state);
	Apply_Look(record, 2, 0, NEED_OVER_WALLS, 100, state);
	Check(Seer_Need(record, 12) == (NEED_SENSOR | NEED_OVER_WALLS), "unconfirmed starts with needs want seers");
	auto any = [](int) { return(true); };
	Check(Next_Seer_Start(record, NEED_SENSOR, 0, 0, 0, 12, false, any) == 1, "a sensor goes to the start that wants a sensor");
	Check(Next_Seer_Start(record, NEED_OVER_WALLS, 0, 0, 0, 12, true, any) == 2, "an aircraft to the one walls hid");
	Check(Next_Seer_Start(record, NEED_OVER_WALLS | NEED_SENSOR, 3, 0, 100, 12, false, any) == 2, "a seer that does both takes the nearer");
	Check(Next_Seer_Start(record, NEED_SENSOR, 0, 0, 0, 12, false, [](int index) { return(index != 1); }) == -1, "none where it cannot reach");
	int base = -1;
	bool fresh = false;
	AISearch::Note_Building(record, 104, 100, 7, 200, 12, 20, 1800, base, fresh);
	Check(Seer_Need(record, 12) == NEED_OVER_WALLS, "a start with a found base wants no second look");
	Note_Look(record, 0, false, 210);
	Check(record.Starts[0].Need == 0 && Seer_Need(record, 12) == NEED_OVER_WALLS, "an unconfirmed start with no need wants none (a ground look with no wall and no cloak)");

	// Fix round 1 of round 2 (F8): a seer outside a walled start it cannot stand on.
	Check(Seer_Outside(NEED_OVER_WALLS, 9, 9) == SEER_OUTSIDE_SETTLES, "a seer that sees over walls settles a start within its whole sight");
	Check(Seer_Outside(NEED_OVER_WALLS, 14, 9) == SEER_OUTSIDE_DROPS, "one farther off cannot");
	Check(Seer_Outside(NEED_SENSOR, 2, 9) == SEER_OUTSIDE_DROPS, "a sensor that cannot get in cannot settle it from outside");
	Check(Drop_Need(record, 2, NEED_OVER_WALLS) && record.Starts[2].Need == 0 && Seer_Need(record, 12) == 0
		&& record.Starts[2].State == START_UNCONFIRMED, "a dropped need asks for no seer, and the start stays unconfirmed (no loss, no empty)");
	Check(Next_Seer_Start(record, NEED_OVER_WALLS, 0, 0, 0, 12, false, any) == -1, "so the seer is not sent there again");
	Check(!Drop_Need(record, 2, NEED_OVER_WALLS), "dropping it again changes nothing");
}


// Fix round 1 of round 2 (F3): a seer the factory built never holds back the plain scout.
void Test_Pending(void)
{
	Check(Pending_Use(false, 0, 0, 1, 0, 0) == PENDING_NONE, "nothing kept back, nothing to do");
	Check(Pending_Use(true, 0, 0, 1, 0, 0) == PENDING_TAKE_SCOUT && Pending_Use(true, 0, 1, 1, 0, 0) == PENDING_RELEASE,
		"a plain scout built is taken while one is wanted, else let go");
	Check(Pending_Use(true, NEED_OVER_WALLS, 0, 1, 0, NEED_OVER_WALLS) == PENDING_TAKE_SEER,
		"a seer built while the plain scout is lost or waiting out its back-off is taken at once");
	Check(Pending_Use(true, NEED_OVER_WALLS, 1, 1, 0, NEED_OVER_WALLS) == PENDING_TAKE_SEER, "and while the plain scout is out");
	Check(Pending_Use(true, NEED_SENSOR, 0, 1, 1, NEED_SENSOR) == PENDING_RELEASE, "let go while another seer is out");
	Check(Pending_Use(true, NEED_SENSOR, 0, 1, 0, NEED_OVER_WALLS) == PENDING_RELEASE, "let go once no start wants what it settles");
}


// Round 2 (moveon): the guard against a scout that does not get on.
void Test_Stuck(void)
{
	Check(!Is_Stuck(0, 3, false, -1, 100, 450) && !Is_Stuck(1, 3, false, -1, 100, 450), "a first leg and one retry are no fault");
	Check(Is_Stuck(2, 3, false, -1, 100, 450), "the third leg to the same start running is");
	Check(!Is_Stuck(0, 3, true, 100, 549, 450) && Is_Stuck(0, 3, true, 100, 550, 450), "450 frames on one cell with a leg open is");
	Check(!Is_Stuck(0, 3, false, 100, 5000, 450), "standing with no leg open (waiting for the next) is not");
	Record record = Square();
	Note_Scout(record, 7, 1, 10, SCOUT_DEDICATED);
	Note_Scout(record, 8, 2, 10, SCOUT_DEDICATED);
	record.Scouts.back().Does = NEED_SENSOR;
	record.Scouts.back().Role = SEER_ROLE;
	Check(Scouts_Out(record) == 1 && Seers_Out(record) == 1, "a seer is counted apart from the plain scouts");
	Check(Note_Scout(record, 9, 3, 20, SCOUT_DEDICATED) == 1, "and holds no plain scout's role");
	Check(Find_Scout(record, 8) != nullptr && Find_Scout(record, 8)->Does == NEED_SENSOR && Find_Scout(record, 99) == nullptr, "scouts are found by ID");
}


void Test_Travel(void)
{
	// A 10x10 grid with a wall at x == 5 except a gap at y == 9.
	std::vector<int> dist;
	auto open = [](int, int, int x2, int y2) { return(x2 != 5 || y2 == 9); };
	Travel_From(10, 10, 0, 0, dist, open);
	Check(dist[0] == 0 && dist[4] == 4, "a straight walk counts its steps");
	Check(dist[9] == 18, "a wall makes the walk go round through its gap");
	Check(dist[4 * 10 + 4] == 4, "diagonal steps count one");
	auto shut = [](int, int, int x2, int) { return(x2 != 5); };
	Travel_From(10, 10, 0, 0, dist, shut);
	Check(dist[9] == -1, "-1 where the walk cannot get");
	std::vector<int> twice;
	Travel_From(10, 10, 0, 0, twice, shut);
	Check(twice == dist, "the walk is the same every time");

	// The walk over a map of heights gives the step counts of the general walk.
	{
		uint32_t seed = 777;
		bool same = true;
		int reached = 0;
		int cut_off = 0;
		for (int round = 0; round < 60; round++) {
			int const side = 12 + round;
			std::vector<int> height((size_t)side * side);
			for (int & h : height) {
				seed = seed * 1664525u + 1013904223u;
				unsigned const roll = seed >> 24;
				h = roll < 50u + (unsigned)round ? -1000 : (roll < 235u ? 4 + (int)(roll % 2u) : 7 + (int)(roll % 3u));
			}
			height[0] = 4;
			auto step = [&height, side](int x1, int y1, int x2, int y2) {
				int const to = height[(size_t)y2 * side + x2];
				return(to != -1000 && std::abs(height[(size_t)y1 * side + x1] - to) < 2);
			};
			std::vector<int> dist;
			Travel_From(side, side, 0, 0, dist, step);
			int const stride = side + 2;
			std::vector<unsigned char> ground((size_t)stride * stride, NO_GROUND);
			std::vector<int> targets;
			for (int y = 0; y < side; y++) {
				for (int x = 0; x < side; x++) {
					int const h = height[(size_t)y * side + x];
					if (h != -1000) {
						ground[(size_t)(y + 1) * stride + x + 1] = Ground_Level(h);
					}
					if ((x * 7 + y * 3) % 11 == 0) {
						targets.push_back((y + 1) * stride + x + 1);
					}
				}
			}
			std::vector<int> steps;
			Travel_Steps(stride, ground, stride + 1, targets, steps);
			for (size_t index = 0; index < targets.size(); index++) {
				int const x = targets[index] % stride - 1;
				int const y = targets[index] / stride - 1;
				int const want = dist[(size_t)y * side + x];
				same = same && steps[index] == want;
				(want >= 0 ? reached : cut_off)++;
			}
		}
		Check(same && reached > 100 && cut_off > 100, "the walk over heights counts the steps of the general walk");
	}
}


void Test_Knowledge(void)
{
	Check(!Slot_Knows_All(true) && Slot_Knows_All(false), "a new house past the vision slots is not told everything; classic is as before");
	std::set<uint32_t> values;
	bool range = true;
	for (uint32_t sector = 0; sector < 7396; sector++) {
		uint32_t const jitter = Jitter(1234, sector) % 41u;
		range = range && jitter <= 40;
		values.insert(jitter);
	}
	Check(range && values.size() == 41, "one draw spreads a jitter of 0 to 40 over every sector");
	Check(Jitter(1234, 99) == Jitter(1234, 99) && Jitter(1234, 99) != Jitter(1235, 99), "the same seed gives the same jitter, another seed another");
}

void Test_Urban_Rail_Crossings(void)
{
	// Pick_Secondary must filter rail-only ZoneConnections (tunnels & rail truss bridges) while keeping road crossings.
	bool const road_conn = AIBase::Is_Rail_Only_Crossing(
		AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, false, false, false),
		AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, false, false, false),
		false);
	bool const elev_tun_conn = AIBase::Is_Rail_Only_Crossing(
		AIBase::Is_Rail_Only_Endpoint(false, false, false, true, false, false, false, false),
		false, false);
	bool const further_rail_tun = AIBase::Is_Rail_Only_Crossing(
		false,
		AIBase::Is_Rail_Only_Endpoint(false, false, false, false, true, false, false, false),
		false);
	bool const narrow_rail_truss = AIBase::Is_Rail_Only_Crossing(
		false, false,
		AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, true, false, false));
	bool const train_bridge = AIBase::Is_Rail_Only_Crossing(
		AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, false, false, true),
		false, false);
	Check(!road_conn, "secondary scout: road bridge/tunnel ZoneConnection remains a valid landmark");
	Check(elev_tun_conn && further_rail_tun, "secondary scout: rail tunnel ZoneConnections are filtered out");
	Check(narrow_rail_truss && train_bridge, "secondary scout: rail truss and train bridge ZoneConnections are filtered out");
	Check(!AIBase::Is_Walkable_Bridge_For(true, true, false, false) && AIBase::Is_Walkable_Bridge_For(true, true, true, false),
		"search zone: scouts/ground units beneath elevated rail stay on ground zone; trains stay on deck");
	Check(AIBase::Is_Walkable_Bridge_For(true, false, false, false) && !AIBase::Is_Walkable_Bridge_For(true, false, false, true),
		"search zone: standard road bridges remain walkable for ground scouts and non-walkable for ships");
	Check(AISearch::RECORD_VERSION == 3u, "search record version unchanged (zero AIMemory change)");
}

}


int main()
{
	Test_States();
	Test_Rounds();
	Test_Order();
	Test_Guess();
	Test_Bases();
	Test_Scouts();
	Test_Dedicated();
	Test_Backoff();
	Test_Team_Goals();
	Test_Unreachable_Goals();
	Test_Scout_Death_Once();
	Test_Clear_Look();
	Test_Record();
	Test_Travel();
	Test_Knowledge();
	Test_Ground_Reach();
	Test_Looks();
	Test_Seer();
	Test_Pending();
	Test_Stuck();
	Test_Urban_Rail_Crossings();
	std::printf("%s: %d failure(s)\n", Failures == 0 ? "PASS" : "FAIL", Failures);
	return(Failures == 0 ? 0 : 1);
}
