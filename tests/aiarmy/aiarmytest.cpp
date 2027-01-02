/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 4 of the computer player: the army record, its points, its leaving rules and the strength check.

#include "aiarmy.h"
#include "aibase.h"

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

}


int main(void)
{
	using namespace AIArmy;
	Values const values;

	// Geometry.
	Check(Isqrt(0) == 0 && Isqrt(1) == 1 && Isqrt(24) == 4 && Isqrt(25) == 5 && Isqrt(2147395600LL) == 46340, "whole square root");
	Check(Straight(0, 0, 3, 4) == 5 && Straight(66, 159, 210, 108) == 152, "straight distance in cells");
	int x = 0;
	int y = 0;
	Toward(0, 0, 100, 0, 25, x, y);
	Check(x == 25 && y == 0, "a point 25 cells along the line");
	Toward(0, 0, 10, 0, 25, x, y);
	Check(x == 10 && y == 0, "never past the end");
	Stage_Point(66, 159, 210, 108, 25, 0, 8, x, y);
	Check(Straight(x, y, 210, 108) >= 24 && Straight(x, y, 210, 108) <= 25 && x < 210, "the staging point is 25 cells short of the target, toward home");
	int x1 = 0;
	int y1 = 0;
	Stage_Point(0, 0, 100, 0, 25, 1, 8, x1, y1);
	int x2 = 0;
	int y2 = 0;
	Stage_Point(0, 0, 100, 0, 25, 2, 8, x2, y2);
	Check(x1 == 75 && y1 == 8 && x2 == 75 && y2 == -8, "the second and third routes stand 8 cells either side of the line");

	// Routes: at most RouteCap ground units each, each kind spread over them.
	Check(Route_Count(1, 12) == 1 && Route_Count(12, 12) == 1 && Route_Count(13, 12) == 2 && Route_Count(100, 12) == MAX_ROUTES, "routes of at most 12 ground units");
	Check(Route_Of(0, 2) == 0 && Route_Of(1, 2) == 1 && Route_Of(2, 2) == 0 && Route_Of(5, 1) == 0, "units take the routes in turn");

	// Leaving: about 70 % arrived, or a timeout.
	Check(!Arrived_Enough(6, 10, 70) && Arrived_Enough(7, 10, 70) && !Arrived_Enough(0, 0, 70), "70 % arrived");
	Army army;
	army.Made = 1000;
	army.PhaseAt = 1000;
	army.Phase = PHASE_HOME;
	for (int index = 0; index < 10; index++) {
		Unit unit;
		unit.Id = 100 + index;
		army.Units.push_back(unit);
	}
	for (int index = 0; index < 7; index++) {
		Note_Arrival(army, index, 1200 + index * 10);
	}
	Check(!Home_Due(army, 1000 + values.JoinWait - 1, 10, values), "home: the join window holds it although 70 % have arrived");
	Check(Home_Due(army, 1000 + values.JoinWait, 10, values), "home: after the join window, with 70 % at the rally point it leaves");
	Army few = army;
	New_Point(few, PHASE_HOME, 1000);
	Check(!Home_Due(few, 1000 + values.HomeWait - 1, 10, values) && Home_Due(few, 1000 + values.HomeWait, 10, values), "home: none arrived, it leaves on the home wait");
	few.GoNow = 1;
	Check(Home_Due(few, 1 + values.DeadlineGather, 10, values), "home: a deadline ask of a record written before (1) sends it at once");
	// ai-567: the deadline's short gather at home.
	Army gather = few;
	gather.GoNow = 2000;
	Check(!Home_Due(gather, 2000 + values.DeadlineGather - 1, 10, values) && Home_Due(gather, 2000 + values.DeadlineGather, 10, values),
		"home: none arrived, the deadline leaves after its short gather");
	Army ready = army;
	ready.GoNow = 2000;
	Check(!Home_Due(army, 1001, 10, values) && Home_Due(ready, 1001, 10, values), "home: on the deadline, 70 % at the rally point leave at once");
	Values no_gather = values;
	no_gather.DeadlineGather = 0;
	Check(Home_Due(gather, 2000, 10, no_gather), "home: a gather of 0 leaves at once, as stage 4 did");

	New_Point(army, PHASE_MARCH, 5000);
	Check(Arrived_Count(army.Units) == 0 && army.FirstArrive < 0, "a new point forgets the arrivals");
	Note_Arrival(army, 0, 6000);
	Note_Arrival(army, 0, 6100);
	Check(army.Units[0].Arrived == 6000 && army.FirstArrive == 6000, "an arrival counts once");
	Check(!Stage_Due(army, 6000 + values.StageWait, 10, values) && !Stage_Due(army, 9000, 10, values), "staging: one early unit starts no clock");
	for (int index = 1; index < 5; index++) {
		Note_Arrival(army, index, 6500 + index * 10);
	}
	Check(Nth_Arrival(army.Units, 5) == 6540 && Nth_Arrival(army.Units, 6) == -1, "the frame by which half had arrived");
	Check(!Stage_Due(army, 6540 + values.StageWait - 1, 10, values) && Stage_Due(army, 6540 + values.StageWait, 10, values), "staging: the stage wait after half arrived");
	Army none = army;
	New_Point(none, PHASE_MARCH, 5000);
	Check(!Stage_Due(none, 5000 + values.MarchWait - 1, 10, values) && Stage_Due(none, 5000 + values.MarchWait, 10, values), "staging: the march wait when nobody arrives");
	for (int index = 5; index < 7; index++) {
		Note_Arrival(army, index, 6000 + index * 40);
	}
	Check(Stage_Due(army, 6300, 10, values), "staging: 7 of 10 arrived");
	Check(Spread(army.Units) == 540, "spread of arrival: first to last");
	none.Shot = SHOT_EARLY;
	Check(Stage_Due(none, 5001, 10, values), "staging: shot at, it leaves early");

	// The strength check: clearly outmatched at 1.5 to 1.
	Check(!Outmatched(6000, 0, 150), "no defence seen: go");
	Check(!Outmatched(6000, 8999, 150) && Outmatched(6000, 9000, 150), "defences worth 1.5 times the wave outmatch it");
	Check(Outmatched(0, 1, 150), "an empty wave against any defence waits");

	// civ-3011: whose objects an army counts as enemy.
	Check(Enemy_Owner(false, false, false) && Enemy_Owner(false, false, true), "a playing house that is no ally is an enemy");
	Check(!Enemy_Owner(true, false, false) && !Enemy_Owner(true, true, true), "an ally never is");
	Check(!Enemy_Owner(false, true, false), "skirmish: the civilians (a passive house) are no wave, fight or raid target");
	Check(Enemy_Owner(false, true, true), "campaign: unchanged, a hostile civilian house still counts");

	// The last leg in hops.
	Check(Hops_For(25, 7, 10) == 3 && Hops_For(10, 7, 10) == 0 && Hops_For(18, 7, 10) == 2, "hops of 7 cells to 10 cells short of the target");
	Hop_Point(0, 0, 25, 0, 10, 1, 3, x, y);
	Check(x == 5 && y == 0, "the first hop goes a third of the way to the strike line");
	Hop_Point(0, 0, 25, 0, 10, 3, 3, x, y);
	Check(x == 15 && y == 0, "the last hop stops 10 cells short of the target");
	Army hop;
	hop.Phase = PHASE_HOP;
	hop.PhaseAt = 100;
	hop.Units = army.Units;
	New_Point(hop, PHASE_HOP, 100);
	Check(!Hop_Due(hop, 100 + values.HopWait - 1, 10, values) && Hop_Due(hop, 100 + values.HopWait, 10, values), "a hop waits for the group at most HopWait frames");
	hop.HitAt = 200;
	Check(Engaged(hop, 200 + values.HitMemory, values) && !Engaged(hop, 201 + values.HitMemory, values), "shot at within the hit memory");

	// Holding teams; late units take the emptiest route.
	army.Teams = { 4, 9 };
	Check(Holds(army, 9) && !Holds(army, 5) && !Holds(army, -1), "the army holds its teams");
	Army idle;
	idle.Teams = { 4 };
	Check(!Holds(idle, 4), "no army: nothing held");
	army.Routes = 2;
	for (int index = 0; index < (int)army.Units.size(); index++) {
		army.Units[index].Route = index < 7 ? 0 : 1;
	}
	Check(Least_Route(army) == 1, "a late unit takes the route with the fewest units");

	// The record: round trip, digest, version, history cap.
	Record record;
	Check(Empty(record) && Digest(record) == 0, "an empty record digests to 0");
	record.NextId = 3;
	record.Now = army;
	record.Now.Id = 2;
	record.Now.StageX[1] = 77;
	record.Now.StageY[1] = 88;
	record.Checks = 4;
	record.Waits = 1;
	record.Answers = 2;
	Done done;
	done.Id = 1;
	done.Size = 10;
	done.Present = 8;
	done.Spread = 120;
	Add_Done(record, done);
	AIBlock::Writer out;
	Write(record, out);
	AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
	Record back;
	Check(Read(back, in), "the record reads back");
	AIBlock::Writer again;
	Write(back, again);
	Check(again.Bytes == out.Bytes && Digest(back) == Digest(record) && Digest(record) != 0, "round trip: same bytes, same digest");
	Check(back.Now.Units.size() == 10 && back.Now.Teams.size() == 2 && back.Now.StageY[1] == 88 && back.History.size() == 1 && back.History[0].Spread == 120,
		"round trip: units, teams, stages and history");
	Record changed = record;
	changed.Now.Units[3].Arrived = 1;
	Check(Digest(changed) != Digest(record), "an arrival changes the digest");
	std::vector<unsigned char> bad = out.Bytes;
	bad[0] = 99;
	AIBlock::Reader wrong(bad.data(), bad.size());
	Record empty;
	Check(!Read(empty, wrong) && Empty(empty), "an unknown version loads as empty");
	AIBlock::Reader shorter(out.Bytes.data(), out.Bytes.size() - 4);
	Check(!Read(empty, shorter) && Empty(empty), "a short record loads as empty");
	Record full;
	for (int index = 0; index < MAX_HISTORY + 5; index++) {
		Done one;
		one.Id = index;
		Add_Done(full, one);
	}
	Check((int)full.History.size() == MAX_HISTORY && full.History.front().Id == 5, "the history keeps the latest armies");
	Check(Median({ 4, 10, 6 }) == 6 && Median({}) == -1, "median");

	// Step 2: the fight's choice of targets.
	Check(Kind_Value(KIND_YARD, false, values) < Kind_Value(KIND_OTHER, false, values)
		&& Kind_Value(KIND_YARD, true, values) > Kind_Value(KIND_ECONOMY, true, values), "the yard comes late, except for Steamroller");
	Check(Kind_Value(KIND_DEFENCE, false, values) > Kind_Value(KIND_FACTORY, false, values), "defences before factories");
	Check(Score(300, 100, 100, 0, 0, false, values) == 300 && Score(300, 50, 100, 0, 0, false, values) == 150, "the score follows the Verses share");
	Check(Score(100, 100, 50, 0, 0, false, values) > Score(100, 100, 100, 0, 0, false, values), "damage already done raises the score");
	Check(Score(100, 100, 100, 5, 0, false, values) < Score(100, 100, 100, 0, 0, false, values), "distance lowers it");
	Check(Score(100, 100, 100, 0, 1000, false, values) < Score(100, 100, 100, 0, 0, false, values), "defences seen around it lower it");
	Check(Score(100, 100, 100, 0, 0, true, values) > Score(110, 100, 100, 0, 0, false, values)
		&& Score(100, 100, 100, 0, 0, true, values) < Score(130, 100, 100, 0, 0, false, values), "the current target keeps a bonus of 25 %");
	Check(Score(0, 100, 100, 3, 0, true, values) > Score(0, 100, 100, 3, 0, false, values), "the bonus holds for a negative score too");
	Check(Frames_To(1000, 1000) == 1000 && Frames_To(500, 0) >= 1000000000, "frames for damage at a rate");
	Check(Want_Units(true, 100, 200, false) && !Want_Units(true, 300, 200, false) && Want_Units(true, 300, 200, true) && !Want_Units(false, 1, 2, true),
		"units when they would kill a quarter first or block the path");
	Check(Next_Mode(MODE_BUILDINGS, true, 1000, 900, 300) == MODE_BUILDINGS && Next_Mode(MODE_BUILDINGS, true, 1200, 900, 300) == MODE_UNITS
		&& Next_Mode(MODE_UNITS, false, 1200, 1100, 300) == MODE_UNITS && Next_Mode(MODE_UNITS, true, 1000, 999, 300) == MODE_UNITS,
		"a switch only after the minimum time in a mode");
	Army fighting;
	fighting.Phase = PHASE_FIGHT;
	fighting.FightAt = 1000;
	Check(!Fight_Yields(fighting, 1000 + values.FightMin - 1, values) && Fight_Yields(fighting, 1000 + values.FightMin, values), "a team at home ends the fight only after FightMin");
	fighting.Phase = PHASE_HOP;
	Check(!Fight_Yields(fighting, 9000, values), "never an army that does not fight");
	Check(Probe_Count(9, 33) == 2 && Probe_Count(1, 33) == 1 && Probe_Count(2, 100) == 1 && Probe_Count(0, 33) == 0, "a probe takes a third, never all");
	Check(Line_Distance(0, 0, 10, 0, 5, 2) == 2 && Line_Distance(0, 0, 10, 0, 15, 0) == 5 && Line_Distance(0, 0, 10, 0, -3, 4) == 5,
		"distance to the path, its ends included");

	// The news: belief and the wait for one more team.
	Check(Belief(500, 0, 3, values) == 500 && Belief(500, 1000, 2, values) == 900 && Belief(0, 60000, 1, values) == 1200, "belief grows with age, to a cap");
	Army news;
	// The default outmatch share is 100 since the tuning step (ai-567): a belief worth the wave itself outmatches it.
	Check(values.Outmatch == 100 && News_Wait(news, 1000, 1000, 100, -1, values) && !News_Wait(news, 1000, 999, 100, -1, values),
		"outmatched by belief: wait for one more team");
	Check(!News_Wait(news, 1000, 1500, 9500, 10000, values) && News_Wait(news, 1000, 1500, 9000, 10000, values), "never past the first-wave deadline");
	news.GoNow = 1;
	Check(!News_Wait(news, 1000, 1500, 100, -1, values), "never on the deadline");
	news.GoNow = 0;
	news.NewsWaited = 1;
	Check(!News_Wait(news, 1000, 1500, 100, -1, values), "only once");

	// The step 2 fields go through the record.
	Record two;
	two.Now.Phase = PHASE_FIGHT;
	two.Now.Mode = MODE_UNITS;
	two.Now.Focus = 77;
	two.Now.Switches = 3;
	Unit probe;
	probe.Id = 9;
	probe.Probe = 1;
	two.Now.Units.push_back(probe);
	two.RaidKey = 12;
	two.SensorState = SENSOR_HELD;
	two.SensorId = 44;
	two.Sent = 5;
	Done fought;
	fought.Switches = 2;
	two.History.push_back(fought);
	AIBlock::Writer out2;
	Write(two, out2);
	Record back2;
	AIBlock::Reader in2(out2.Bytes.data(), out2.Bytes.size());
	Check(Read(back2, in2) && back2.Now.Phase == PHASE_FIGHT && back2.Now.Mode == MODE_UNITS && back2.Now.Focus == 77 && back2.Now.Switches == 3
		&& back2.Now.Units.size() == 1 && back2.Now.Units[0].Probe == 1 && back2.RaidKey == 12 && back2.SensorState == SENSOR_HELD && back2.SensorId == 44
		&& back2.Sent == 5 && back2.History.size() == 1 && back2.History[0].Switches == 2 && Digest(back2) == Digest(two), "the fight, raid and sensor fields round-trip");
	AIBlock::Writer v1;
	v1.Put((uint32_t)1);
	v1.Put_Int(3);
	AIBlock::Reader in1(v1.Bytes.data(), v1.Bytes.size());
	Record old;
	Check(!Read(old, in1) && Empty(old), "a version 1 record loads empty");

	// The fix round: the wait while outmatched, its bound, the answer on the march.
	Army waiting;
	waiting.Phase = PHASE_WAIT;
	waiting.PhaseAt = 1000;
	waiting.WaitSince = 1000;
	waiting.CheckAt = 1000;
	Check(Wait_Step(waiting, 1000 + values.OutmatchRecheck - 1, values) == STEP_STAY, "wait: it stays between two checks");
	Check(Wait_Step(waiting, 1000 + values.OutmatchRecheck, values) == STEP_RECHECK, "wait: a strength check every OutmatchRecheck frames");
	waiting.CheckAt = 1000 + values.OutmatchWait;
	Check(Wait_Step(waiting, 1000 + values.OutmatchWait - 1, values) == STEP_STAY && Wait_Step(waiting, 1000 + values.OutmatchWait, values) == STEP_TIMEOUT,
		"wait: it turns away after OutmatchWait");
	waiting.Shot = SHOT_RETREAT;
	Check(Wait_Step(waiting, 1001, values) == STEP_SHOT, "wait: a hit it could not answer turns it away at once");
	waiting.Shot = SHOT_NONE;
	Check(Turn_Away(waiting, false, true, values) == TURN_RETARGET, "turn: to another base it is not outmatched at");
	Check(Turn_Away(waiting, false, false, values) == TURN_HOME, "turn: home when there is none");
	Check(Turn_Away(waiting, true, true, values) == TURN_HOME, "turn: shot at, home, not to another target");
	waiting.Turns = values.MaxTurns;
	Check(Turn_Away(waiting, false, true, values) == TURN_RELEASE && Turn_Away(waiting, true, false, values) == TURN_RELEASE,
		"turn: after MaxTurns its teams go to their scripts (the cycle is bounded)");
	Values none_turns = values;
	none_turns.MaxTurns = 0;
	waiting.Turns = 0;
	Check(Turn_Away(waiting, false, true, none_turns) == TURN_RELEASE, "turn: MaxTurns 0 never turns away");
	// The cycle home - march - wait - turn, simulated: it ends after MaxTurns + 1 waits.
	int waits = 0;
	Army cycle;
	for (int round = 0; round < 10; round++) {
		waits++;
		int const turn = Turn_Away(cycle, false, false, values);
		if (turn == TURN_RELEASE) {
			break;
		}
		cycle.Turns++;
	}
	Check(waits == values.MaxTurns + 1, "an army outmatched at every check waits MaxTurns + 1 times, then lets its teams go");

	int const leash = values.AnswerCells + values.ArriveCells;
	Check(Keep_Target(PHASE_MARCH, false, leash, 99, values) && Keep_Target(PHASE_HOP, false, leash, -1, values), "keep: a unit near its point fights what comes");
	Check(Keep_Target(PHASE_MARCH, true, 80, 3, values) && Keep_Target(PHASE_WAIT, true, 80, leash, values),
		"keep: on the march, 80 cells from the staging point, an answer goes on while engaged and near the unit");
	Check(!Keep_Target(PHASE_MARCH, false, 80, 3, values), "keep: recalled once the hit memory is over");
	Check(!Keep_Target(PHASE_MARCH, true, 80, leash + 1, values), "keep: recalled when the target is beyond the leash of the unit");
	Check(!Keep_Target(PHASE_HOP, true, 80, 3, values) && !Keep_Target(PHASE_HOME, true, leash + 1, 3, values), "keep: other phases keep the point's leash");

	Army marching;
	marching.Phase = PHASE_MARCH;
	Check(Answer_Due(marching, 100, 7, false, values), "answer: the first one is due");
	marching.AnswerAt = 100;
	marching.AnswerBy = 7;
	Check(!Answer_Due(marching, 101, 7, true, values) && !Answer_Due(marching, 100 + values.HitMemory * 5, 7, true, values),
		"answer: never again a shooter it still fights");
	Check(!Answer_Due(marching, 101, 8, true, values), "answer: two shooters in turn: no new answer within the hit memory");
	Check(Answer_Due(marching, 100 + values.HitMemory, 8, true, values), "answer: one more after the hit memory");
	Check(Answer_Due(marching, 101, 8, false, values), "answer: at once when the shooter answered last is dead or beyond the leash");
	Check(!Answer_Due(marching, 101, 7, false, values) && Answer_Due(marching, 100 + values.HitMemory, 7, false, values),
		"answer: a recalled shooter again only after the hit memory");

	Check(Hit_Reaction(PHASE_MARCH, true, true, true, false) == HIT_ANSWER && Hit_Reaction(PHASE_MARCH, true, true, false, true) == HIT_NONE,
		"hit: a seen shooter close by is answered when due, else nothing");
	Check(Hit_Reaction(PHASE_MARCH, false, true, true, false) == HIT_NONE && Hit_Reaction(PHASE_MARCH, true, false, true, false) == HIT_NONE,
		"hit: far from the staging point an unseen or far shooter changes nothing");
	Check(Hit_Reaction(PHASE_MARCH, false, true, true, true) == HIT_EARLY, "hit: at the staging point the army leaves it early");
	Check(Hit_Reaction(PHASE_WAIT, false, false, true, true) == HIT_RETREAT && Hit_Reaction(PHASE_WAIT, false, false, true, false) == HIT_NONE,
		"hit: waiting, it turns away only for a hit at the staging point");
	Check(Hit_Reaction(PHASE_HOME, true, true, true, true) == HIT_NONE && Hit_Reaction(PHASE_HOP, false, false, true, true) == HIT_NONE,
		"hit: at home and on the last leg the army does not react here");

	Record three;
	three.Now.Phase = PHASE_WAIT;
	three.Now.Turns = 1;
	three.Now.AnswerAt = 1234;
	three.Now.AnswerBy = 56;
	three.Caps = 2;
	three.Sent = 3;
	AIBlock::Writer out3;
	Write(three, out3);
	Record back3;
	AIBlock::Reader in3(out3.Bytes.data(), out3.Bytes.size());
	Check(Read(back3, in3) && back3.Now.Turns == 1 && back3.Now.AnswerAt == 1234 && back3.Now.AnswerBy == 56 && back3.Caps == 2 && Digest(back3) == Digest(three),
		"turns, the answer's budget and the caps round-trip");
	Record turned = three;
	turned.Now.Turns = 2;
	Check(Digest(turned) != Digest(three), "a turn changes the digest");
	std::vector<unsigned char> v2 = out3.Bytes;
	v2[0] = 2;
	AIBlock::Reader in2old(v2.data(), v2.size());
	Record older;
	Check(RECORD_VERSION == 3 && !Read(older, in2old) && Empty(older), "a version 2 record loads empty");

	// A vehicle taken for another job from the army that gathers at home (aifair-3602).
	Army home;
	home.Phase = PHASE_HOME;
	home.Teams = { 4, 6 };
	for (int id = 1; id <= 5; id++) {
		Unit unit;
		unit.Id = id;
		unit.Arrived = id <= 3 ? 1000 : -1;
		home.Units.push_back(unit);
	}
	Check(Gathers_Home(home, 4) && Gathers_Home(home, 6) && !Gathers_Home(home, 5) && !Gathers_Home(home, -1), "gathers: the teams of the army at home");
	Army back_home = home;
	back_home.Left = 2000;
	Check(!Gathers_Home(back_home, 4), "gathers: not a wave that left and came home again");
	Army away = home;
	away.Phase = PHASE_MARCH;
	Check(!Gathers_Home(away, 4), "gathers: not an army on its way");
	home.Made = 0;
	home.PhaseAt = 0;
	Check(!Home_Due(home, values.JoinWait, (int)home.Units.size(), values), "leaves: 3 of 5 arrived are not enough yet");
	Check(Drop_Unit(home, 5) && !Drop_Unit(home, 5) && home.Units.size() == 4 && home.Units[3].Id == 4, "drop: the unit is off the list, once");
	Check(Home_Due(home, values.JoinWait, (int)home.Units.size(), values), "leaves: the smaller army counts by the units it has");

	// Urban Tokyo survivability (22-urban-ai): rally openness, PHASE_HOP snap, garrison defence worth, passive exclusion.
	Check(!AIBase::Rally_Cell_Allowed(true, true, false, false, false, false, false), "rally: rejects LAND_RAILROAD");
	Check(!AIBase::Rally_Cell_Allowed(true, false, true, false, false, false, false), "rally: rejects LAND_TUNNEL");
	Check(!AIBase::Rally_Cell_Allowed(true, false, false, true, false, false, false), "rally: rejects IsUnderBridge");
	Check(!AIBase::Rally_Cell_Allowed(true, false, false, false, true, false, false), "rally: rejects high bridge tiles");
	Check(!AIBase::Rally_Cell_Allowed(true, false, false, false, false, true, false), "rally: rejects small canal bridges");
	Check(!AIBase::Rally_Cell_Allowed(true, false, false, false, false, false, true), "rally: rejects 1-cell canal bridgeheads");
	Check(AIBase::Rally_Cell_Allowed(true, false, false, false, false, false, false), "rally: accepts open ground/street");

	int const score_nrd1_r0 = AIBase::Rally_Cell_Score(3, 0, false);
	int const score_nrd2_r4 = AIBase::Rally_Cell_Score(6, 4, false);
	int const score_plaza_r6 = AIBase::Rally_Cell_Score(9, 6, false);
	int const score_open_r0 = AIBase::Rally_Cell_Score(9, 0, false);
	int const score_tib_r0 = AIBase::Rally_Cell_Score(9, 0, true);
	Check(score_nrd2_r4 > score_nrd1_r0 && score_plaza_r6 > score_nrd2_r4 && score_open_r0 > score_plaza_r6,
		"rally: 3x3 openness prefers NRD2 boulevards/plazas over 1-cell NRD1 alleys, stays put on open ring 0");
	Check(score_nrd1_r0 > score_tib_r0, "rally: infantry Tiberium hazard penalizes Tiberium cells below clear cells");

	// PHASE_HOP deterministic snap off an 8x8 skyscraper block [40..47, 40..47] (zero AIMemory change).
	int hop_x = 0;
	int hop_y = 0;
	Hop_Point(20, 44, 70, 44, 10, 1, 2, hop_x, hop_y);
	Check(hop_x >= 35 && hop_x <= 45, "hop: raw midpoint can fall inside an 8x8 urban skyscraper block");
	int snap_x = 43;
	int snap_y = 43;
	bool snapped = false;
	int best_snap_score = -1000000;
	for (int ring = 1; ring <= AIBase::HOP_SNAP_RADIUS; ring++) {
		for (int dy = -ring; dy <= ring; dy++) {
			for (int dx = -ring; dx <= ring; dx++) {
				if ((dx < 0 ? -dx : dx) != ring && (dy < 0 ? -dy : dy) != ring) {
					continue;
				}
				int const cx = 43 + dx;
				int const cy = 43 + dy;
				bool const blocked = (cx >= 40 && cx <= 47 && cy >= 40 && cy <= 47);
				if (blocked) {
					continue;
				}
				int open = 0;
				for (int oy = -1; oy <= 1; oy++) {
					for (int ox = -1; ox <= 1; ox++) {
						int const nx = cx + ox;
						int const ny = cy + oy;
						if (!(nx >= 40 && nx <= 47 && ny >= 40 && ny <= 47)) {
							open++;
						}
					}
				}
				int const sc = AIBase::Rally_Cell_Score(open, ring, false);
				if (!snapped || sc > best_snap_score) {
					snapped = true;
					best_snap_score = sc;
					snap_x = cx;
					snap_y = cy;
				}
			}
		}
	}
	Check(snapped && !(snap_x >= 40 && snap_x <= 47 && snap_y >= 40 && snap_y <= 47),
		"hop: bounded ring search deterministically snaps off 8x8 skyscraper blocks");

	// Garrisoned skyscrapers & JR stations recognized as KIND_DEFENCE with 1.5x occupant worth.
	Check(!AIBase::Building_Is_Armed(false, false), "garrison: empty civilian skyscraper is unarmed");
	Check(AIBase::Building_Is_Armed(false, true), "garrison: occupied firing skyscraper counts as armed (KIND_DEFENCE)");
	Check(AIBase::Building_Effective_Worth(0, 3000, true) == 4500, "garrison: 10 rocket infantry (3000) -> 4500 defence worth");
	Check(AIBase::Building_Effective_Worth(500, 0, false) == 500, "garrison: normal defence tower keeps base worth unchanged");
	Check(AIBase::Building_Effective_Worth(0, 1200, false) == 0, "garrison: non-firing building adds 0 occupant worth");

	// Passive-owner exclusion for Took_Damage (Classic/Campaign untouched).
	Check(!AIBase::Active_Enemy_Owner(false, true, false) && AIBase::Active_Enemy_Owner(false, true, true),
		"passive: Neutral TKARMD/TKRIOT ignored in skirmish, preserved in campaign");
	Check(AIBase::Active_Enemy_Owner(false, false, false) && !AIBase::Active_Enemy_Owner(true, false, false),
		"passive: real enemy active, ally ignored");

	// Garrison-aware AIKnowControl danger risk, cover garrison cap, and elevated-rail bridge walkability.
	Check(AIBase::Building_Danger_Risk(0, 90, true) == 90 && AIBase::Building_Danger_Risk(0, 0, true) == 1
		&& AIBase::Building_Danger_Risk(0, 90, false) == 0,
		"garrison danger: garrisoned skyscraper reports occupant risk (floor 1), empty reports 0");
	Check(AIBase::Cover_Garrison_Has_Room(0) && AIBase::Cover_Garrison_Has_Room(2) && !AIBase::Cover_Garrison_Has_Room(3),
		"garrison cover: selective cover garrisoning caps at Cargo < 3");
	Check(!AIBase::Is_Walkable_Bridge_For(true, true, false) && AIBase::Is_Walkable_Bridge_For(true, true, true)
		&& AIBase::Is_Walkable_Bridge_For(true, false, false),
		"viaduct zone: elevated rail deck is train-only; road bridge remains walkable");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
