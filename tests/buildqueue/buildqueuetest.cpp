/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The rules of the Multiple build queues lobby rule: the numbers factory buildings own, the selection
// a lost building leaves, and the BUILD_QUEUE event's value.

#include "buildqueue.h"

#include <cstdio>


namespace {

using namespace BuildQueue;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Live(void)
{
	Building list[3] = {{false, 4, 1}, {false, 9, 3}, {false, 12, 0}};
	bool live[MAX];
	Check(Live(list, 3, live) == 2, "two numbered buildings own two queues; an unnumbered one owns none yet");
	Check(live[0] && !live[1] && live[2], "the queues are the numbers minus one, with a gap where a factory was lost");
	Check(First_Live(live) == 0, "the first queue there is");

	Building none[1] = {{false, 1, 0}};
	Check(Live(none, 1, live) == 0 && !live[0], "no numbered building owns no queue");
	Check(Clamp(2, live) == 2 && Clamp(MAX, live) == 0 && Clamp(-1, live) == 0, "with none the selection stays on a valid queue and the default is the first");
}


void Test_Clamp(void)
{
	bool live[MAX] = {};
	live[1] = true;
	live[3] = true;
	Check(Clamp(3, live) == 3, "a selected queue that still exists stays selected");
	Check(Clamp(0, live) == 1, "a selected queue whose building is gone falls back to the first queue there is");
	Check(Clamp(2, live) == 1, "a gap in the numbers is not a queue");
	Check(Clamp(MAX + 2, live) == 1 && Clamp(-4, live) == 1, "a damaged selection falls back too");
}


void Test_Slots(void)
{
	Check(Kind_Of_Slot(SLOT_BUILDING) == KIND_STRUCTURE && Kind_Of_Slot(SLOT_DEFENSE) == KIND_STRUCTURE,
		"the structure and defence factories follow the Construction Yard queue");
	Check(Kind_Of_Slot(SLOT_INFANTRY) == KIND_INFANTRY, "the infantry factory is the barracks queue");
	Check(Kind_Of_Slot(SLOT_UNIT) == KIND_UNIT, "the vehicle factory is the war factory queue");
	Check(Kind_Of_Slot(SLOT_AIRCRAFT) == KIND_AIRCRAFT, "the aircraft factory is the helipad queue");
	Check(Kind_Of_Slot(SLOT_COUNT) == -1, "a slot out of range has no kind");
}


void Test_Event_Value(void)
{
	bool all = true;
	for (int kind = 0; kind < KIND_COUNT; kind++) {
		for (int queue = 0; queue < MAX; queue++) {
			int k = -1;
			int q = -1;
			bool const decoded = Decode(Encode(kind, queue), k, q);
			all = all && (decoded ? (Per_Factory(kind) && k == kind && q == queue) : !Per_Factory(kind));
		}
	}
	Check(all, "every per-factory kind and queue up to MAX survives the event value and an aircraft value is refused");
	Check(Encode(KIND_UNIT, 3) == 2 * 16 + 3, "a queue below 16 has the value the first build of the rule wrote");

	int k = 0;
	int q = 0;
	Check(!Decode(Encode(KIND_UNIT, MAX), k, q), "a queue past MAX is refused");
	Check(!Decode(-1, k, q), "a negative value is refused");
	Check(!Decode(Encode(KIND_AIRCRAFT, 0), k, q) && !Decode(Encode(KIND_AIRCRAFT, 5), k, q), "an event naming an aircraft queue is refused");
}


void Test_Follow(void)
{
	Check(Tab_Of_Kind(KIND_INFANTRY, 0) == 2 && Tab_Of_Kind(KIND_INFANTRY, 3) == 2, "a barracks opens the infantry tab");
	Check(Tab_Of_Kind(KIND_UNIT, 0) == 3 && Tab_Of_Kind(KIND_AIRCRAFT, 2) == 3, "a war factory and a helipad open vehicles and aircraft");
	Check(Tab_Of_Kind(KIND_STRUCTURE, 1) == 1 && Tab_Of_Kind(KIND_STRUCTURE, 0) == 0, "a construction yard keeps the structure or defence tab shown");
	Check(Tab_Of_Kind(KIND_STRUCTURE, 2) == 0 && Tab_Of_Kind(KIND_STRUCTURE, 3) == 0, "a construction yard leaves another tab for structures");
	Check(Tab_Of_Kind(-1, 2) == -1 && Tab_Of_Kind(KIND_COUNT, 2) == -1, "no tab for no kind");

	Check(May_Follow(false, false, 1, true), "one own factory selected, nothing else going on");
	Check(!May_Follow(true, false, 1, true), "an observer is never followed");
	Check(!May_Follow(false, true, 1, true), "no follow while placing or aiming");
	Check(!May_Follow(false, false, 2, true) && !May_Follow(false, false, 0, true), "only exactly one selected object");
	Check(!May_Follow(false, false, 1, false), "the one object must be an own factory building");

	Check(!Selection_Is_New(5u, 5u) && Selection_Is_New(5u, 6u) && Selection_Is_New(0xFFFFFFFFu, 0u), "a changed serial is a new selection, wrapping included");
}


void Test_Aircraft(void)
{
	int k0 = 0;
	int q0 = 0;
	Check(!Per_Factory(KIND_STRUCTURE) && Per_Factory(KIND_INFANTRY) && Per_Factory(KIND_UNIT) && !Per_Factory(KIND_AIRCRAFT),
		"only barracks and war factories have a queue per factory building");
	Check(Limit_Of(KIND_UNIT) == MAX && Limit_Of(KIND_AIRCRAFT) == 1 && Limit_Of(KIND_STRUCTURE) == 1, "a house has one aircraft queue and one structure queue");
	Check(!Decode(Encode(KIND_STRUCTURE, 0), k0, q0) && !Decode(Encode(KIND_STRUCTURE, 3), k0, q0), "an event naming a structure queue is refused");

	Check(Time_Scale(1, 1.0) == 1.0 && Time_Scale(0, 1.0) == 1.0, "one yard has no bonus");
	Check(Time_Scale(2, 0.0) == 1.0 && Time_Scale(5, 0.0) == 1.0, "a bonus of 0 gives none");
	Check(Time_Scale(2, 1.0) == 1.0 && Time_Scale(3, 1.0) == 0.5 && Time_Scale(4, 1.0) == 1.0 / 3.0, "the stock rule: at 1 a second yard buys nothing, a third halves the time");
	Check(Time_Scale(2, 2.0) == 0.5 && Time_Scale(2, 0.5) == 2.0, "the stock rule: at 2 a pair halves the time, below 1 a pair is slower");

	bool occupied[MAX] = {};
	Check(Collapse_Keep(occupied) == -1 && !Needs_Collapse(0, occupied), "no aircraft factory: nothing to collapse");
	occupied[0] = true;
	Check(Collapse_Keep(occupied) == 0 && !Needs_Collapse(0, occupied), "the single queue needs no collapse");
	Check(Needs_Collapse(2, occupied), "a selection on another queue collapses");
	occupied[0] = false;
	occupied[3] = true;
	occupied[1] = true;
	Check(Collapse_Keep(occupied) == 1, "the item on the lowest-numbered occupied queue is the one kept");
	Check(Needs_Collapse(0, occupied), "a factory on another queue collapses");
	occupied[1] = false;
	Check(Collapse_Keep(occupied) == 3, "a higher queue is kept when it is the only one in progress");
}



void Test_Order(void)
{
	Building list[4] = {{false, 9, 0}, {false, 3, 0}, {true, 12, 0}, {false, 5, 0}};
	Order(list, 4);
	Check(list[0].Primary && list[0].Index == 12, "an older save's primary factory is numbered first");
	Check(list[1].Index == 3 && list[2].Index == 5 && list[3].Index == 9, "the other buildings follow in list order");

	Building same[3] = {{false, 7, 0}, {false, 2, 0}, {false, 4, 0}};
	Order(same, 3);
	Check(same[0].Index == 2 && same[1].Index == 4 && same[2].Index == 7, "with no primary the lowest list index leads");

	Building one[1] = {{false, 1, 0}};
	Order(one, 1);
	Check(one[0].Index == 1, "one building keeps its place");
	Order(one, 0);
}


void Test_Bind(void)
{
	// An older save: nothing is numbered, so the old positional rule binds the primary first.
	Building old[4] = {{false, 9, 0}, {false, 3, 0}, {true, 12, 0}, {false, 5, 0}};
	Check(Bind(old, 4), "binding an older save gives numbers");
	Check(old[2].Number == 1 && old[1].Number == 2 && old[3].Number == 3 && old[0].Number == 4, "an older save's queues are numbered primary first, then by list position");

	// A factory is lost: the others keep their numbers.
	Building lost[3] = {old[0], old[1], old[3]};
	Check(!Bind(lost, 3), "losing a factory renumbers nothing");
	Check(lost[0].Number == 4 && lost[1].Number == 2 && lost[2].Number == 3, "the remaining factories keep their numbers");

	// A new factory takes the lowest free number, in list order whatever its place.
	Building grown[4] = {lost[0], lost[1], {false, 1, 0}, lost[2]};
	Check(Bind(grown, 4), "a new factory is numbered");
	Check(grown[2].Number == 1 && grown[0].Number == 4 && grown[1].Number == 2 && grown[3].Number == 3, "it takes the lowest free number and the others stay");

	// Two new factories in one frame are numbered in list order.
	Building two[3] = {{false, 8, 2}, {false, 6, 0}, {false, 2, 0}};
	Bind(two, 3);
	Check(two[2].Number == 1 && two[1].Number == 3 && two[0].Number == 2, "two new factories take the free numbers in list order");

	// A number held twice stays with the first in list order.
	Building twice[2] = {{false, 1, 2}, {false, 2, 2}};
	Bind(twice, 2);
	Check(twice[0].Number == 2 && twice[1].Number == 1, "a duplicate number is bound again");

	// Damaged numbers are bound again.
	Building bad[2] = {{false, 1, -3}, {false, 2, MAX + 5}};
	Bind(bad, 2);
	Check(bad[0].Number == 1 && bad[1].Number == 2, "a number out of range is bound again");

	// The hard limit: building MAX + 1 has no queue.
	Building many[LIST_MAX];
	for (int i = 0; i < LIST_MAX; i++) {
		many[i] = {false, i, 0};
	}
	Bind(many, MAX + 1);
	bool all = true;
	for (int i = 0; i < MAX; i++) {
		all = all && many[i].Number == i + 1;
	}
	Check(all && many[MAX].Number == 0, "up to MAX factories each own a queue and the next has none");

	// Binding is stable: running it again changes nothing.
	Check(!Bind(many, MAX + 1), "numbers are never reshuffled by binding again");
}

void Test_Group(void)
{
	int queues[GROUP_MAX] = {};
	int total = 0;

	Selected two[2] = {{KIND_INFANTRY, 2}, {KIND_INFANTRY, 0}};
	Check(Group_Of(two, 2, queues, total) == KIND_INFANTRY && total == 2 && queues[0] == 0 && queues[1] == 2, "two barracks form a group, queues in ascending order");

	Selected three[3] = {{KIND_UNIT, 1}, {KIND_UNIT, 4}, {KIND_UNIT, 2}};
	Check(Group_Of(three, 3, queues, total) == KIND_UNIT && total == 3 && queues[0] == 1 && queues[1] == 2 && queues[2] == 4, "three war factories form a group");

	Selected one[1] = {{KIND_UNIT, 0}};
	Check(Group_Of(one, 1, queues, total) == -1 && total == 0, "one factory is no group");

	Selected mixed[2] = {{KIND_INFANTRY, 0}, {KIND_UNIT, 0}};
	Check(Group_Of(mixed, 2, queues, total) == -1, "a barracks and a war factory are no group");

	Selected withunit[3] = {{KIND_INFANTRY, 0}, {KIND_INFANTRY, 1}, {-1, -1}};
	Check(Group_Of(withunit, 3, queues, total) == -1, "a unit in the selection ends the group");

	Selected yards[2] = {{KIND_STRUCTURE, 0}, {KIND_STRUCTURE, 1}};
	Check(Group_Of(yards, 2, queues, total) == -1, "construction yards are never mirrored");

	Selected pads[2] = {{KIND_AIRCRAFT, -1}, {KIND_AIRCRAFT, -1}};
	Check(Group_Of(pads, 2, queues, total) == -1, "helipads have one queue and are never mirrored");

	Selected unnumbered[2] = {{KIND_INFANTRY, 0}, {KIND_INFANTRY, -1}};
	Check(Group_Of(unnumbered, 2, queues, total) == -1, "a factory with no queue yet ends the group");

	Selected same[2] = {{KIND_INFANTRY, 3}, {KIND_INFANTRY, 3}};
	Check(Group_Of(same, 2, queues, total) == -1, "one queue twice is no group");

	Selected many[12];
	for (int i = 0; i < 12; i++) {
		many[i] = Selected{KIND_UNIT, 11 - i};
	}
	Check(Group_Of(many, 12, queues, total) == KIND_UNIT && total == GROUP_MAX && queues[0] == 0 && queues[GROUP_MAX - 1] == GROUP_MAX - 1, "a large selection mirrors its lowest queues");
	Check(In_Group(queues, total, 3) && !In_Group(queues, total, 9), "membership");
}


void Test_Repeat(void)
{
	Check(Repeat_For(COMMAND_PRODUCE, 1, false, 0, false, false) == 1 && Repeat_For(COMMAND_PRODUCE, 5, false, 4, false, false) == 5, "a produce goes to every queue, with its copies");
	Check(Repeat_For(COMMAND_SUSPEND, 1, false, 0, false, false) == 0 && Repeat_For(COMMAND_SUSPEND, 1, false, 2, true, false) == 1, "a hold goes only to queues building the item");
	Check(Repeat_For(COMMAND_SUSPEND, 1, false, 2, false, false) == 0, "a hold skips a queue holding the item behind another");
	Check(Repeat_For(COMMAND_ABANDON, 1, false, 3, false, false) == 1 && Repeat_For(COMMAND_ABANDON, 1, true, 3, false, false) == 3 && Repeat_For(COMMAND_ABANDON, 1, true, 0, false, false) == 0, "a cancel takes one copy, or all of that queue's copies with shift");
	Check(Repeat_For(COMMAND_PLACE, 1, false, 1, false, true) == 1 && Repeat_For(COMMAND_PLACE, 1, false, 1, false, false) == 0, "a release goes to queues with a finished item");
}


void Test_Plan(void)
{
	Step out[STEPS_MAX];
	int const queues[3] = {4, 1, 2};
	int const once[3] = {1, 1, 1};

	int n = Plan(queues, once, 3, 2, out);
	Check(n == 7, "three queues, the active one in the middle: a choice and a send for each other queue, and a choice back");
	Check(out[0].Select && out[0].Queue == 1 && !out[1].Select && out[1].Queue == 1, "the lowest queue is served first");
	Check(out[2].Select && out[2].Queue == 2 && !out[3].Select && out[3].Queue == 2 && out[4].Queue == 4 && !out[5].Select, "then the next in ascending order");
	Check(out[n - 1].Select && out[n - 1].Queue == 2, "the selection ends where it began");

	int const ascending[3] = {1, 2, 4};
	n = Plan(ascending, once, 3, 1, out);
	Check(n == 7 && out[0].Select && out[0].Queue == 1 && out[2].Queue == 2 && out[4].Queue == 4, "queues are visited in ascending order whatever order they are given");

	int const part[3] = {1, 0, 3};
	n = Plan(queues, part, 3, 2, out);
	Check(n == 5 && out[0].Select && out[0].Queue == 2 && out[1].Repeat == 3 && out[2].Select && out[2].Queue == 4 && out[3].Repeat == 1 && out[4].Select && out[4].Queue == 2, "a queue that takes nothing is skipped");

	int const none[3] = {0, 0, 0};
	Check(Plan(queues, none, 3, 2, out) == 0, "no queue takes it: no events");

	int const five[2] = {5, 5};
	int const pair[2] = {0, 3};
	n = Plan(pair, five, 2, 0, out);
	Check(n == 5 && out[1].Repeat == 5 && out[2].Select && out[2].Queue == 3 && out[3].Repeat == 5 && out[4].Select && out[4].Queue == 0, "shift copies are repeated per queue");
}


void Test_Cameo(void)
{
	Entry a = {2, true, 40, true, false, false};
	Entry b = {1, true, 70, true, false, false};
	Entry c = {0, false, 0, false, false, false};
	Entry pair[2] = {a, b};
	Cameo cameo = Combine(pair, 2);
	Check(cameo.Count == 3 && cameo.Stage == 70 && cameo.State == CAMEO_BUILDING, "the count is the total and the progress that of the furthest-along queue");

	Entry lone[2] = {b, c};
	cameo = Combine(lone, 2);
	Check(cameo.Count == 0 && cameo.Stage == 70, "one copy in one queue shows no count");

	Entry both[2] = {{1, true, 30, true, false, false}, {1, true, 10, true, false, false}};
	cameo = Combine(both, 2);
	Check(cameo.Count == 2, "one in each of two queues shows two");

	Entry waiting[2] = {{1, false, 0, false, false, false}, c};
	cameo = Combine(waiting, 2);
	Check(cameo.Count == 1 && cameo.State == CAMEO_IDLE, "an item waiting in a queue shows its count");

	Entry mix[2] = {{1, true, 90, false, false, true}, {1, true, 20, true, false, false}};
	cameo = Combine(mix, 2);
	Check(cameo.State == CAMEO_BUILDING && cameo.Stage == 20, "a queue that is building decides over one that is held");

	Entry ready[2] = {{1, true, 100, false, true, false}, {1, true, 50, false, false, true}};
	cameo = Combine(ready, 2);
	Check(cameo.State == CAMEO_READY && cameo.Stage == 100, "a finished item decides over a held one");
}


}


int main(void)
{
	Test_Live();
	Test_Clamp();
	Test_Slots();
	Test_Event_Value();
	Test_Order();
	Test_Bind();
	Test_Aircraft();
	Test_Follow();
	Test_Group();
	Test_Repeat();
	Test_Plan();
	Test_Cameo();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
