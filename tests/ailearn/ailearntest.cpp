/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 6 of the computer player: learning within a match (evidence, the one formula, sides, crossings, times, the record).

#include "aibase.h"
#include "ailearn.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>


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
	using namespace AILearn;
	Values const values;

	// The level sets the speed.
	Check(Level_Percent(0, values) == 25 && Level_Percent(1, values) == 50 && Level_Percent(2, values) == 100 && Level_Percent(9, values) == 100,
		"Easy slow, Medium half, Hard full");
	Check(Needed(2, 100) == 2 && Needed(2, 50) == 4 && Needed(2, 25) == 8 && Needed(2, 0) == INT_MAX, "two results at Hard, four at Medium, none at 0");

	// Evidence by kind, scaled by the level, fading by events.
	Record record;
	Note_Loss(record, KIND_AIRCRAFT, 1000, 100);
	Note_Loss(record, KIND_AIRCRAFT, 1000, 50);
	Check(record.Evidence[KIND_AIRCRAFT] == 1500 && record.Losses[KIND_AIRCRAFT] == 2, "a loss adds its value times the level's percent");
	Note_Loss(record, KIND_AIRCRAFT, 1000, 0);
	Note_Loss(record, 7, 1000, 100);
	Check(record.Evidence[KIND_AIRCRAFT] == 1500 && record.Losses[KIND_AIRCRAFT] == 2, "nothing at 0 percent or for no kind");
	Check(Pressure(record, KIND_AIRCRAFT, values) == 50 && Pressure(record, KIND_INFANTRY, values) == 0, "pressure: 1,500 of 3,000 credits is half");
	Note_Loss(record, KIND_AIRCRAFT, 900000000, 100);
	Check(record.Evidence[KIND_AIRCRAFT] == EVIDENCE_CAP && Pressure(record, KIND_AIRCRAFT, values) == 100, "evidence is capped, pressure at most full");
	record.Evidence[KIND_AIRCRAFT] = 1500;
	int halved = Note_Event(record, values);
	Check(halved == 0 && record.Evidence[KIND_AIRCRAFT] == 1500 && record.Quiet[KIND_AIRCRAFT] == 1, "one event without a loss: nothing yet");
	Note_Loss(record, KIND_AIRCRAFT, 100, 100);
	Check(record.Quiet[KIND_AIRCRAFT] == 0, "a loss renews the evidence");
	Note_Event(record, values);
	halved = Note_Event(record, values);
	Check((halved & (1 << KIND_AIRCRAFT)) != 0 && record.Evidence[KIND_AIRCRAFT] == 800, "two events without a loss halve it");
	Check(record.Events == 3, "events are counted");

	Record cloak;
	Note_Cloak_Loss(cloak, 600, 100);
	Note_Cloak_Loss(cloak, 600, 100);
	Check(cloak.Cloak == 1200 && cloak.CloakLosses == 2, "losses to units that cloak add up");
	Note_Event(cloak, values);
	halved = Note_Event(cloak, values);
	Check((halved & (1 << KINDS)) != 0 && cloak.Cloak == 600 && cloak.CloakLosses == 1, "and fade like the rest");

	// The one formula, per draw and per group: the group's total stays.
	Check(Mul_Div(3, 4, 2) == 6 && Mul_Div(-7, 3, 2) == -10 && Mul_Div(7, -3, -2) == 10, "a x b / c toward zero");
	Check(Mul_Div(INT64_MAX, 4, 8) == INT64_MAX / 2 && Mul_Div((int64_t)1 << 40, (int64_t)1 << 40, (int64_t)1 << 50) == (int64_t)1 << 30,
		"in 128 bits");
	Check(Mul_Div(INT64_MAX, INT64_MAX, 1) == INT64_MAX && Mul_Div(-INT64_MAX, INT64_MAX, 1) == -INT64_MAX, "held within the range");
	auto make = [](int start, int own, bool defence, int a0, int a1, int a2, int a3) {
		Drawable draw;
		draw.Start = start;
		draw.Own = own;
		draw.Defence = defence;
		draw.Answer[0] = a0;
		draw.Answer[1] = a1;
		draw.Answer[2] = a2;
		draw.Answer[3] = a3;
		return(draw);
	};
	// The review's case: 1 anti-air and 4 other attack triggers of equal weight, then 4 and 1; full aircraft pressure.
	int const none[KINDS] = { 0, 0, 0, 0 };
	int const air_full[KINDS] = { 0, 0, 100, 0 };
	auto group_sum = [](std::vector<Drawable> const & draws, std::vector<int> const & delta, bool defence, int & triggers) {
		int sum = 0;
		triggers = 0;
		for (size_t index = 0; index < draws.size(); index++) {
			if (draws[index].Defence == defence) {
				sum += delta[index];
				triggers++;
			}
		}
		return(sum);
	};
	auto inside = [&](std::vector<int> const & factor) {
		bool ok = true;
		for (int value : factor) {
			ok = ok && value >= values.FactorMin && value <= values.FactorMax;
		}
		return(ok);
	};
	std::vector<int> factor;
	std::vector<int> delta;
	std::vector<Drawable> one_air = { make(100, 100, false, 40, 40, 100, 10), make(100, 100, false, 60, 60, 0, 40), make(100, 100, false, 60, 60, 0, 40),
		make(100, 100, false, 60, 60, 0, 40), make(100, 100, false, 60, 60, 0, 40), make(100, 100, true, 50, 50, 0, 0) };
	Draw_Factors(one_air, none, values, factor, delta);
	Check(factor == std::vector<int>(6, 100) && delta == std::vector<int>(6, 0), "no evidence: the data value");
	Draw_Factors(one_air, air_full, values, factor, delta);
	int triggers = 0;
	int sum = group_sum(one_air, delta, false, triggers);
	Check(factor[0] > 100 && factor[1] < 100 && factor[1] == factor[4] && inside(factor), "1 anti-air of 5: it goes up, the others down");
	Check(sum >= -triggers && sum <= triggers && delta[5] == 0, "and the attack total stays (within 1 per trigger); defence untouched");
	Check(factor[0] == 200 && factor[1] == 75 && delta[0] == 100 && delta[1] == -25, "held at double: the others give a quarter each");
	std::vector<Drawable> four_air = { make(100, 100, false, 40, 40, 100, 10), make(100, 100, false, 40, 40, 100, 10), make(100, 100, false, 40, 40, 100, 10),
		make(100, 100, false, 40, 40, 100, 10), make(100, 100, false, 60, 60, 0, 40) };
	Draw_Factors(four_air, air_full, values, factor, delta);
	sum = group_sum(four_air, delta, false, triggers);
	Check(factor[4] == 50 && factor[0] == 112 && sum >= -triggers && sum <= triggers && inside(factor),
		"4 anti-air of 5: held at half for the one, the total stays");
	// Unequal data values, two groups, all four kinds, the bounds biting.
	std::vector<Drawable> mixed = { make(500, 520, false, 90, 10, 100, 0), make(50, 40, false, 0, 100, 0, 100), make(1200, 1300, false, 30, 70, 0, 60),
		make(75, 75, false, 100, 0, 50, 0), make(333, 300, false, 10, 10, 10, 10), make(200, 210, true, 100, 0, 100, 0), make(20, 25, true, 0, 100, 0, 100),
		make(700, 650, true, 50, 50, 50, 50) };
	int const pressures[][KINDS] = { { 100, 0, 100, 0 }, { 37, 81, 5, 64 }, { 100, 100, 100, 100 }, { 0, 0, 1, 0 }, { 12, 0, 0, 0 } };
	bool conserved = true;
	bool bounded = true;
	bool moved = false;
	for (auto const & pressure : pressures) {
		Draw_Factors(mixed, pressure, values, factor, delta);
		for (int group = 0; group < 2; group++) {
			sum = group_sum(mixed, delta, group == 1, triggers);
			conserved = conserved && sum >= -triggers && sum <= triggers;
		}
		bounded = bounded && inside(factor);
		for (size_t index = 0; index < mixed.size(); index++) {
			moved = moved || delta[index] != 0;
			bounded = bounded && mixed[index].Own + delta[index] >= 1;
		}
	}
	Check(conserved && bounded && moved, "unequal data values: each group's total stays, every factor within its bounds");
	Values tight = values;
	tight.Gain = 5000;
	tight.FactorMin = 90;
	tight.FactorMax = 105;
	Draw_Factors(mixed, pressures[2], tight, factor, delta);
	bool tight_ok = true;
	int at_bound = 0;
	for (int value : factor) {
		tight_ok = tight_ok && value >= 90 && value <= 105;
		at_bound += value <= 91 || value >= 104 ? 1 : 0;
	}
	sum = group_sum(mixed, delta, false, triggers);
	Check(tight_ok && at_bound >= 1 && sum >= -triggers && sum <= triggers, "a clamp that bites scales the whole group down, total kept");
	std::vector<Drawable> low_own = { make(100, 30, false, 0, 0, 0, 0), make(100, 100, false, 0, 0, 100, 0), make(100, 100, false, 0, 0, 0, 0) };
	Draw_Factors(low_own, air_full, values, factor, delta);
	sum = group_sum(low_own, delta, false, triggers);
	Check(factor[0] == 100 && delta[0] == 0 && factor[1] > 100 && sum >= -triggers && sum <= triggers,
		"a trigger stage 3 holds below half keeps its weight and is left out");
	Check(Learned_Weight(500, 0) == 500 && Learned_Weight(505, 500) == 1005 && Learned_Weight(495, -250) == 245, "weight = own + what learning moved");
	Check(Learned_Weight(0, 0) == 0 && Learned_Weight(10, -20) == 1, "no weight stays none; a weight keeps at least 1");

	int team[KINDS] = {};
	Team_Answer({ 300, 100 }, { { 100, 0, 100, 0 }, { 0, 100, 0, 100 } }, team);
	Check(team[0] == 75 && team[1] == 25 && team[2] == 75 && team[3] == 25, "a team's answer is its members' by cost");
	Team_Answer({}, {}, team);
	Check(team[0] == 0 && team[2] == 0, "an empty team answers nothing");

	// Sides of the screen.
	Check(Side_Of(-5, -5) == 0 && Side_Of(5, -5) == 2 && Side_Of(5, 5) == 4 && Side_Of(-5, 5) == 6, "north, east, south and west on the screen");
	Check(Side_Of(0, -5) == 1 && Side_Of(5, 0) == 3 && Side_Of(0, 5) == 5 && Side_Of(-5, 0) == 7 && Side_Of(0, 0) == -1, "and the corners");
	bool round = true;
	for (int side = 0; side < SIDES; side++) {
		int dx = 0;
		int dy = 0;
		Side_Vector(side, dx, dy);
		round = round && Side_Of(dx, dy) == side && Straight(0, 0, dx, dy) >= 99 && Straight(0, 0, dx, dy) <= 101;
	}
	Check(round, "a side's vector lies on that side, about 100 long");

	Record sides;
	Check(Favoured_Side(sides, values) == -1, "no attacks: no side");
	Note_Side(sides, 2, 900, 100);
	Check(Favoured_Side(sides, values) == -1, "below the minimum: no side");
	Note_Side(sides, 2, 600, 100);
	Note_Side(sides, 6, 1000, 100);
	Check(Favoured_Side(sides, values) == 2, "the side with the most, holding half");
	Note_Side(sides, 6, 1000, 100);
	Note_Side(sides, 4, 1500, 100);
	Check(Favoured_Side(sides, values) == -1, "a side needs half of all: 2,000 of 5,000 is less, none");
	Record tower;
	Note_Side(tower, 3, 2500, 100);
	Check(Tower_Due(tower, 3, 1000, values) && !Tower_Due(tower, 3, 3000, values), "a tower only when the side's attackers were worth more");
	tower.Towers = 2;
	Check(!Tower_Due(tower, 3, 1000, values), "at most two towers");
	tower.Towers = 1;
	Check(Tower_Due(tower, 3, 1000, values) && !Tower_Due(tower, 3, 1300, values), "each further tower needs more");
	tower.TowerPending = 3;
	Check(!Tower_Due(tower, 3, 1, values), "one waits for the planner at a time");

	// Crossings.
	Record cross;
	Note_Crossing(cross, 50, 60, 100, 100, false, values);
	Check(!Avoided(cross, 50, 60, 100, 100, 2, values), "one loss: not yet");
	Note_Crossing(cross, 50, 60, 105, 105, false, values);
	Check(Avoided(cross, 50, 60, 100, 100, 2, values) && cross.Crossings.size() == 1, "two losses toward the same base: avoided");
	Check(!Avoided(cross, 50, 60, 10, 10, 2, values), "not for another target");
	Note_Crossing(cross, 50, 60, 100, 100, true, values);
	Check(!Avoided(cross, 50, 60, 100, 100, 2, values) && cross.Crossings.empty(), "a success resets it");
	Note_Crossing(cross, 1, 1, 1, 1, true, values);
	Check(cross.Crossings.empty(), "a success at a crossing without a record keeps nothing");

	std::vector<Way> ways = { { 50, 40, 50, 60, true }, { 80, 40, 80, 60, false }, { 300, 40, 300, 60, false } };
	int nx = 0;
	int ny = 0;
	Check(Pick_Way(ways, 50, 0, 50, 100, values.CrossDetour, nx, ny) == 1 && nx == 80 && ny == 40, "another crossing: the nearest end toward home");
	ways[1].Avoid = true;
	Check(Pick_Way(ways, 50, 0, 50, 100, values.CrossDetour, nx, ny) == -1, "none within the detour: none");
	ways[0].Avoid = false;
	Check(Pick_Way(ways, 50, 0, 50, 100, values.CrossDetour, nx, ny) == 0, "an avoided one comes back once it is not avoided");

	// Taking a crossing: members near both of its ends, in either order.
	std::vector<Way> bridge = { { 50, 40, 50, 50, false }, { 90, 40, 90, 42, false } };
	Record walk;
	bool fresh = false;
	Check(End_Reach(bridge[0], 3) == 3 && End_Reach(bridge[1], 3) == 0, "a short crossing's ends are near only on their cells");
	Check(Cross_Step(walk, bridge, { { 50, 37 }, { 52, 39 } }, 3, fresh) == -1 && fresh && walk.Nears == 1, "near one end: kept, not taken");
	Check(Cross_Step(walk, bridge, { { 48, 38 } }, 3, fresh) == -1 && !fresh, "still near it: nothing new");
	Check(Cross_Step(walk, bridge, { { 47, 41 }, { 53, 42 }, { 54, 37 } }, 3, fresh) == -1 && walk.Nears == 1,
		"marching along the edge past that end: no crossing");
	Check(Cross_Step(walk, bridge, { { 51, 52 } }, 3, fresh) == 0 && walk.Nears == 2, "then near the other end: taken");
	Record back_way;
	Check(Cross_Step(back_way, bridge, { { 50, 51 } }, 3, fresh) == -1 && Cross_Step(back_way, bridge, { { 49, 40 } }, 3, fresh) == 0,
		"in the other order too");
	Record short_one;
	Check(Cross_Step(short_one, bridge, { { 90, 41 } }, 3, fresh) == -1 && short_one.Nears == 0, "between the ends of a short one: neither");
	Check(Cross_Step(short_one, bridge, { { 90, 40 } }, 3, fresh) == -1 && Cross_Step(short_one, bridge, { { 90, 42 } }, 3, fresh) == 1,
		"on one end, then on the other: taken");
	Record crowd;
	for (int index = 0; index < MAX_NEAR + 2; index++) {
		std::vector<Way> one = { { 200 + index * 20, 10, 200 + index * 20, 30, false } };
		Cross_Step(crowd, one, { { 200 + index * 20, 10 } }, 3, fresh);
	}
	Check(crowd.Nears == MAX_NEAR && crowd.NearX[0] == 240, "the oldest end seen goes first");

	// When.
	Record when;
	Note_Attack(when, 3000);
	Check(Attack_Interval(when, 2) == -1 && When_Wait(when, 6000, 2, values) == 0, "one attack: nothing expected");
	Note_Attack(when, 6000);
	Check(Attack_Interval(when, 2) == 3000, "two attacks: the usual gap");
	Check(When_Wait(when, 8000, 2, values) == 0, "far from the expected time: no wait");
	Check(When_Wait(when, 8500, 2, values) == 9600 - 8500, "within the window before it: wait until it has passed");
	Check(When_Wait(when, 9500, 2, values) == 100, "within the window after it: the rest of the window");
	Check(When_Wait(when, 12000, 2, values) == 600, "the next expected time too");
	Check(When_Wait(when, 6000 + 3000 * 40 + 100, 2, values) == 500 && when.Attacks.size() == 2, "no fading by time, however many frames pass");
	Check(When_Wait(when, 9000, 4, values) == 0, "Medium needs more attacks");
	Note_Attack(when, 5000);
	Check(when.Attacks.size() == 2, "an attack before the last is not kept");
	Record fade = when;
	Check(!When_Wave(fade, values) && fade.WhenQuiet == 1 && fade.Attacks.size() == 2, "one wave without an attack: kept");
	Check(When_Wave(fade, values) && fade.Attacks.empty() && fade.WhenQuiet == 0, "two waves without an attack: cleared");
	Record renew = when;
	When_Wave(renew, values);
	Note_Attack(renew, 9100);
	Check(renew.WhenQuiet == 0 && !When_Wave(renew, values) && renew.Attacks.size() == 3, "an attack starts the count again");
	Record none_yet;
	Check(!When_Wave(none_yet, values) && none_yet.WhenQuiet == 0, "nothing to fade: nothing counted");

	// Weak spots.
	Check(Weaker(400, 1000, values) && !Weaker(500, 1000, values) && !Weaker(0, 0, values), "a spot under half the centre's defence");

	// The score screen's lines.
	char line[160];
	Adapt adapt;
	adapt.What = ADAPT_KIND;
	adapt.Detail = KIND_AIRCRAFT;
	adapt.Count = 6;
	Adapt_Text(adapt, line, (int)sizeof(line));
	Check(std::strcmp(line, "Adapted: more anti-air after 6 losses to aircraft") == 0, "the plan's own line");
	adapt.What = ADAPT_SENSOR;
	adapt.Count = 1;
	Adapt_Text(adapt, line, (int)sizeof(line));
	Check(std::strcmp(line, "Adapted: a sensor array at home after 1 loss to units that cloak") == 0, "the sensor's line");
	Record many;
	for (int index = 0; index < MAX_ADAPTS + 3; index++) {
		Add_Adapt(many, index, ADAPT_SIDE, 1, index);
	}
	Check((int)many.Adapts.size() == MAX_ADAPTS && many.Adapts.front().Frame == 3, "the oldest adaptation goes first");

	// The record.
	Record empty;
	Check(Empty(empty) && Digest(empty) == 0, "an empty record digests to 0");
	Record full = record;
	full.Side[3] = 1234;
	full.TowerPending = 3;
	full.SensorState = SENSOR_HELD;
	full.SensorId = 77;
	full.StageX[2] = 15;
	full.Crossings = cross.Crossings;
	Note_Crossing(full, 9, 8, 7, 6, false, values);
	full.Attacks = when.Attacks;
	full.Adapts = many.Adapts;
	full.WhenQuiet = 1;
	full.Nears = walk.Nears;
	std::copy(walk.NearX, walk.NearX + MAX_NEAR, full.NearX);
	std::copy(walk.NearY, walk.NearY + MAX_NEAR, full.NearY);
	AIBlock::Writer out;
	Write(full, out);
	Record back;
	AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
	Check(Read(back, in) && in.At_End() && Digest(back) == Digest(full) && Digest(full) != 0, "the record round-trips with its digest");
	Check(back.Side[3] == 1234 && back.TowerPending == 3 && back.SensorId == 77 && back.StageX[2] == 15 && back.Crossings.size() == 1
		&& back.Attacks.size() == 2 && back.Adapts.size() == MAX_ADAPTS && back.WhenQuiet == 1 && back.Nears == 2 && back.NearY[1] == 50,
		"every part comes back");
	Record changed = full;
	changed.Evidence[KIND_INFANTRY]++;
	Check(Digest(changed) != Digest(full), "evidence changes the digest");
	std::vector<unsigned char> bad = out.Bytes;
	bad[0] = 9;
	AIBlock::Reader in_bad(bad.data(), bad.size());
	Record unknown;
	Check(!Read(unknown, in_bad) && Empty(unknown), "an unknown version loads empty");
	AIBlock::Reader in_short(out.Bytes.data(), out.Bytes.size() - 4);
	Record cut;
	Check(!Read(cut, in_short) && Empty(cut), "a cut record loads empty");

	// Urban Tokyo survivability (22-urban-ai): rail-only ZoneConnection filtering, garrison Known_Defence, passive exclusion.
	Check(!AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, false, false, false), "rail filter: road bridge/tunnel endpoint stays passable");
	Check(AIBase::Is_Rail_Only_Endpoint(true, false, false, false, false, false, false, false), "rail filter: rejects LAND_RAILROAD endpoint");
	Check(AIBase::Is_Rail_Only_Endpoint(false, true, false, false, false, false, false, false), "rail filter: rejects elevated rail overlay");
	Check(AIBase::Is_Rail_Only_Endpoint(false, false, true, false, false, false, false, false), "rail filter: rejects rail bridge overlay");
	Check(AIBase::Is_Rail_Only_Endpoint(false, false, false, true, false, false, false, false), "rail filter: rejects Is_ElevRail_Tunnel");
	Check(AIBase::Is_Rail_Only_Endpoint(false, false, false, false, true, false, false, false), "rail filter: rejects FURTHER_STONE/LIT_RAIL_TUNNELS");
	Check(AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, true, false, false), "rail filter: rejects NarrowHigh::Is_Rail_Deck");
	Check(AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, false, true, false), "rail filter: rejects NarrowHigh rail span anchor");
	Check(AIBase::Is_Rail_Only_Endpoint(false, false, false, false, false, false, false, true), "rail filter: rejects Is_Tile_Train_Bridge");
	Check(AIBase::Is_Rail_Only_Crossing(false, false, true) && !AIBase::Is_Rail_Only_Crossing(false, false, false),
		"rail filter: rejects rail deck crossing while preserving road crossings");
	Check(AIBase::Building_Is_Armed(false, true) && AIBase::Building_Effective_Worth(0, 1200, true) == 1800,
		"garrison: Known_Defence values garrisoned skyscraper at 1.5x occupant cost");
	Check(!AIBase::Active_Enemy_Owner(false, true, false) && AIBase::Active_Enemy_Owner(false, true, true),
		"passive: Note_Kill ignores Neutral passive killers in skirmish, keeps campaign identical");
	Check(RECORD_VERSION == 2u, "learn record version unchanged (zero AIMemory change)");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
