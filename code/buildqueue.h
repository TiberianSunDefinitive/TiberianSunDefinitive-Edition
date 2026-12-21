/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>

/*
 * The lobby rule "Multiple build queues" (RuleGate::Build_Queues): a human house gets one build
 * queue per production building of a kind, each with its own factory. These are the rules the
 * house, the event and the HUD share, free of engine types so that tests/buildqueue runs them.
 */
namespace BuildQueue
{
	// What a queue tab chooses for. The Construction Yard kind holds two factories (structures and defences).
	enum KindType {
		KIND_STRUCTURE,
		KIND_INFANTRY,
		KIND_UNIT,
		KIND_AIRCRAFT,

		KIND_COUNT
	};

	// The house's factory pointers, one per queue each.
	enum SlotType {
		SLOT_BUILDING,
		SLOT_DEFENSE,
		SLOT_INFANTRY,
		SLOT_UNIT,
		SLOT_AIRCRAFT,

		SLOT_COUNT
	};

	// The most queues one kind has: the hard limit on factory buildings that own a queue.
	int const MAX = 24;

	// Saves from before the queue numbers hold four queues per kind.
	int const LEGACY_MAX = 4;

	// The most factory buildings of a kind that are looked at when numbering.
	int const LIST_MAX = 64;

	/*
	 * Whether a kind has one queue per factory building. Only barracks and war factories do. Structures
	 * and defences have the one queue each however many Construction Yards the house owns, and aircraft
	 * the one queue however many helipads: those buildings carry no queue number, and extra ones only
	 * speed the one queue up (Time_Scale).
	 */
	constexpr bool Per_Factory(int kind)
	{
		return(kind == KIND_INFANTRY || kind == KIND_UNIT);
	}

	/*
	 * The multiple factory speed bonus: the factor the build time of a kind that has one queue takes
	 * with the given number of factory buildings. `bonus` is the rules' MultipleFactory. This is the
	 * original game's rule, 1 / ((factories - 1) * bonus), unchanged: at 1 a second factory buys
	 * nothing, below 1 a pair is slower than one, and 0 is no bonus at all.
	 */
	inline double Time_Scale(int factories, double bonus)
	{
		if (factories <= 1 || bonus <= 0.0) {
			return(1.0);
		}
		return(1.0 / ((factories - 1) * bonus));
	}

	// How many queues a house can have of a kind.
	constexpr int Limit_Of(int kind)
	{
		return(Per_Factory(kind) ? MAX : 1);
	}

	// A queue's number is its index plus one, the number the sidebar tab and the building show.
	constexpr int Number_Of(int queue)
	{
		return(queue + 1);
	}

	constexpr int Kind_Of_Slot(int slot)
	{
		switch (slot) {
			case SLOT_BUILDING:
			case SLOT_DEFENSE:		return(KIND_STRUCTURE);
			case SLOT_INFANTRY:		return(KIND_INFANTRY);
			case SLOT_UNIT:			return(KIND_UNIT);
			case SLOT_AIRCRAFT:		return(KIND_AIRCRAFT);
		}
		return(-1);
	}

	// A factory building of a kind. Queue n of the kind belongs to the building that carries number n + 1.
	struct Building {
		bool Primary;		// An older save's primary (leader) factory of the kind: it numbers first.
		int Index;			// The building's place in the global building list: the same on every machine.
		int Number;			// The queue number it owns for its whole life, or 0 for none yet.
	};

	// Binding order: an older save's primary leads; the rest follow in list order.
	constexpr bool Comes_Before(Building const & a, Building const & b)
	{
		return(a.Primary != b.Primary ? a.Primary : a.Index < b.Index);
	}

	inline void Order(Building * list, int count)
	{
		for (int i = 1; i < count; i++) {
			Building const item = list[i];
			int j = i;
			while (j > 0 && Comes_Before(item, list[j - 1])) {
				list[j] = list[j - 1];
				j--;
			}
			list[j] = item;
		}
	}

	/*
	 * Gives every factory building of one kind and house the queue number it keeps. A building
	 * that has a number keeps it, so numbers are never reshuffled when another factory is lost or
	 * sold. One that has none takes the lowest number no other building carries, in binding order:
	 * a save from before numbers existed, where every building is without one, therefore binds by
	 * the old positional rule. A number held twice stays with the first building in list order and
	 * the others are bound again; with more buildings than MAX the rest stay without a queue.
	 * Returns whether any building's number changed.
	 */
	inline bool Bind(Building * list, int count)
	{
		bool changed = false;
		bool used[MAX + 1] = {};

		for (int i = 0; i < count; i++) {
			int const number = list[i].Number;
			if (number < 0 || number > MAX || (number > 0 && used[number])) {
				list[i].Number = 0;
				changed = true;
			} else if (number > 0) {
				used[number] = true;
			}
		}

		Building * order[LIST_MAX];
		int ordered = 0;
		for (int i = 0; i < count && ordered < LIST_MAX; i++) {
			if (list[i].Number == 0) {
				order[ordered++] = &list[i];
			}
		}
		for (int i = 1; i < ordered; i++) {
			Building * item = order[i];
			int j = i;
			while (j > 0 && Comes_Before(*item, *order[j - 1])) {
				order[j] = order[j - 1];
				j--;
			}
			order[j] = item;
		}
		for (int i = 0; i < ordered; i++) {
			for (int number = 1; number <= MAX; number++) {
				if (!used[number]) {
					used[number] = true;
					order[i]->Number = number;
					changed = true;
					break;
				}
			}
		}
		return(changed);
	}

	// Marks the queues a kind has, by index, from its buildings' numbers. Returns how many there are.
	inline int Live(Building const * list, int count, bool * live)
	{
		int total = 0;
		for (int queue = 0; queue < MAX; queue++) {
			live[queue] = false;
		}
		for (int i = 0; i < count; i++) {
			int const number = list[i].Number;
			if (number >= 1 && number <= MAX && !live[number - 1]) {
				live[number - 1] = true;
				total++;
			}
		}
		return(total);
	}

	// The first queue that exists, or the default queue when the house has no factory building of the kind.
	inline int First_Live(bool const * live)
	{
		for (int queue = 0; queue < MAX; queue++) {
			if (live[queue]) {
				return(queue);
			}
		}
		return(0);
	}

	// The selection a house keeps: a queue that is gone falls back to the first one there is.
	inline int Clamp(int selected, bool const * live)
	{
		bool any = false;
		for (int queue = 0; queue < MAX; queue++) {
			any = any || live[queue];
		}
		if (!any) {
			return((selected >= 0 && selected < MAX) ? selected : 0);
		}
		return((selected >= 0 && selected < MAX && live[selected]) ? selected : First_Live(live));
	}

	/*
	 * The BUILD_QUEUE event's value (Data.General.Value): the kind in bits 4 and 5, the queue's low
	 * four bits in bits 0 to 3 and the rest of the queue from bit 6, so that a queue below 16 has
	 * the value the first build of the rule wrote.
	 */
	constexpr int Encode(int kind, int queue)
	{
		return((queue >> 4) * 64 + kind * 16 + (queue & 15));
	}

	// Splits an event value; false for a kind or queue out of range, and for the aircraft kind, which has no queue to choose.
	constexpr bool Decode(int value, int & kind, int & queue)
	{
		if (value < 0) {
			return(false);
		}
		kind = (value / 16) % 4;
		queue = (value / 64) * 16 + value % 16;
		return(Per_Factory(kind) && queue < MAX);
	}

	/*
	 * Collapsing an older save's several aircraft queues into the one. occupied[q] says queue q holds a
	 * factory with something in it. The item in progress stays on the lowest-numbered occupied queue and
	 * moves to the single queue (index 0); every other occupied queue is refunded and its orders are
	 * queued behind the kept one. Returns the queue kept, or -1 when none holds anything.
	 */
	inline int Collapse_Keep(bool const * occupied)
	{
		for (int queue = 0; queue < MAX; queue++) {
			if (occupied[queue]) {
				return(queue);
			}
		}
		return(-1);
	}

	// Whether the aircraft queues of a house need collapsing: one is selected that is not the first, or another holds a factory.
	inline bool Needs_Collapse(int selected, bool const * occupied)
	{
		if (selected != 0) {
			return(true);
		}
		for (int queue = 1; queue < MAX; queue++) {
			if (occupied[queue]) {
				return(true);
			}
		}
		return(false);
	}

	/*
	 * The sidebar tab a factory building opens when it is the one thing selected (tabs 0 and 1 are
	 * structures and defences, 2 infantry, 3 vehicles and aircraft). A Construction Yard keeps the
	 * structure or defence tab already shown, else structures; a barracks opens infantry; a war factory
	 * and a helipad open vehicles and aircraft. -1 for a kind no tab belongs to.
	 */
	constexpr int Tab_Of_Kind(int kind, int current)
	{
		switch (kind) {
			case KIND_STRUCTURE:	return((current == 0 || current == 1) ? current : 0);
			case KIND_INFANTRY:		return(2);
			case KIND_UNIT:
			case KIND_AIRCRAFT:		return(3);
		}
		return(-1);
	}

	/*
	 * Whether selecting a factory building may switch the sidebar: the player is no observer, is not
	 * placing a building or aiming a super weapon, and the one thing selected is an own factory building.
	 */
	constexpr bool May_Follow(bool observer, bool busy, int selected, bool own_factory)
	{
		return(!observer && !busy && selected == 1 && own_factory);
	}

	// Whether the player has selected something since the selection was last followed.
	constexpr bool Selection_Is_New(unsigned seen, unsigned serial)
	{
		return(seen != serial);
	}

	/*
	 * Mirrored production: with two or more own factory buildings of one kind selected, every production
	 * command goes to each of their queues. It is local interface state; the commands travel as ordinary
	 * events (a queue choice, the command, and a queue choice back).
	 */

	// The most queues one group mirrors, so that a command stays within one packet of events.
	int const GROUP_MAX = 8;

	// One selected object as the group rule sees it: Kind is the kind of an own factory building in service, else -1.
	struct Selected {
		int Kind;
		int Queue;		// The building's queue index, or -1 when it has none.
	};

	/*
	 * The kind of queue a selection mirrors, or -1 for none. Every selected object must be an own factory
	 * building of one kind that has a queue per factory and is not the structure kind; units, mixed kinds,
	 * construction yards and helipads give no group. The queues are the lowest GROUP_MAX distinct ones, in
	 * ascending order, and there must be at least two.
	 */
	inline int Group_Of(Selected const * selection, int count, int * queues, int & total)
	{
		total = 0;
		if (count < 2) {
			return(-1);
		}
		int const kind = selection[0].Kind;
		if (kind < 0 || kind == KIND_STRUCTURE || !Per_Factory(kind)) {
			return(-1);
		}
		bool present[MAX] = {};
		int distinct = 0;
		for (int i = 0; i < count; i++) {
			if (selection[i].Kind != kind || selection[i].Queue < 0 || selection[i].Queue >= MAX) {
				return(-1);
			}
			if (!present[selection[i].Queue]) {
				present[selection[i].Queue] = true;
				distinct++;
			}
		}
		if (distinct < 2) {
			return(-1);
		}
		for (int queue = 0; queue < MAX && total < GROUP_MAX; queue++) {
			if (present[queue]) {
				queues[total++] = queue;
			}
		}
		return(kind);
	}

	constexpr bool In_Group(int const * queues, int count, int queue)
	{
		for (int i = 0; i < count; i++) {
			if (queues[i] == queue) {
				return(true);
			}
		}
		return(false);
	}

	enum CommandType {
		COMMAND_PRODUCE,		// One more of an item (copies of it with shift).
		COMMAND_SUSPEND,		// Put the item in production on hold.
		COMMAND_ABANDON,		// Cancel an item, or every copy of it with shift.
		COMMAND_PLACE			// Let a finished item leave.
	};

	/*
	 * How many times a command is sent to one queue of the group. total is how many of the item that queue
	 * holds, building whether the item it builds now is this one, and completed whether its finished item
	 * is this one. A queue that cannot take the order gets none: a hold only a queue building the item,
	 * because a hold stops whatever the queue builds, and a cancel or a release only a queue holding it.
	 * A produce is always sent, and the house refuses it for a full queue, a lost prerequisite or a
	 * missing cost.
	 */
	constexpr int Repeat_For(int command, int copies, bool all, int total, bool building, bool completed)
	{
		switch (command) {
			case COMMAND_PRODUCE:	return(copies);
			case COMMAND_SUSPEND:	return(building ? 1 : 0);
			case COMMAND_ABANDON:	return(total > 0 ? (all ? total : std::min(total, std::max(1, copies))) : 0);
			case COMMAND_PLACE:		return(completed ? 1 : 0);
		}
		return(0);
	}

	// One step of the events a command turns into: choose a queue, or send the command Repeat times.
	struct Step {
		bool Select;
		int Queue;
		int Repeat;
	};

	// The most steps Plan writes for GROUP_MAX queues.
	int const STEPS_MAX = GROUP_MAX * 2 + 1;

	/*
	 * The events of one mirrored command. The queues are visited in ascending queue number whatever order
	 * they are given in, so that every machine charges the house in the same order. Each is chosen first
	 * whatever the house has selected when the events run, and the queue the house had selected is chosen
	 * again at the end. Returns the steps written, none when no queue takes the command.
	 */
	inline int Plan(int const * queues, int const * repeats, int count, int active, Step * out)
	{
		int order[GROUP_MAX];
		int amount[GROUP_MAX];
		int n = 0;
		for (int i = 0; i < count && n < GROUP_MAX; i++) {
			int j = n++;
			while (j > 0 && order[j - 1] > queues[i]) {
				order[j] = order[j - 1];
				amount[j] = amount[j - 1];
				j--;
			}
			order[j] = queues[i];
			amount[j] = repeats[i];
		}
		int steps = 0;
		int current = -1;
		for (int i = 0; i < n; i++) {
			if (amount[i] <= 0) {
				continue;
			}
			if (order[i] != current) {
				out[steps++] = Step{true, order[i], 0};
				current = order[i];
			}
			out[steps++] = Step{false, order[i], amount[i]};
		}
		if (steps > 0 && current != active) {
			out[steps++] = Step{true, active, 0};
		}
		return(steps);
	}

	// What one queue of the group holds of an item.
	struct Entry {
		int Total;			// Copies of the item in the queue, the one in production included.
		bool Producing;		// The item in production is this one.
		int Stage;			// How far that is, in factory steps.
		bool Building;
		bool Ready;
		bool Hold;
	};

	enum CameoState {
		CAMEO_IDLE,
		CAMEO_BUILDING,
		CAMEO_READY,
		CAMEO_HOLD
	};

	struct Cameo {
		int Count;			// The number shown on the cameo, or 0 for none.
		int Stage;			// The progress shown: that of the furthest-along queue.
		int State;
	};

	constexpr int Cameo_Rank(int state)
	{
		return(state == CAMEO_BUILDING ? 3 : (state == CAMEO_READY ? 2 : (state == CAMEO_HOLD ? 1 : 0)));
	}

	/*
	 * What a cameo shows for a group: the copies across all its queues (shown the way one queue shows
	 * its own: from two, or when none is yet in production), and the progress of the furthest-along
	 * queue. Building beats ready beats held.
	 */
	inline Cameo Combine(Entry const * entries, int count)
	{
		Cameo result = {0, 0, CAMEO_IDLE};
		int total = 0;
		bool producing = false;
		for (int i = 0; i < count; i++) {
			total += entries[i].Total;
			if (!entries[i].Producing) {
				continue;
			}
			producing = true;
			int state = CAMEO_IDLE;
			if (entries[i].Building) state = CAMEO_BUILDING;
			else if (entries[i].Ready) state = CAMEO_READY;
			else if (entries[i].Hold) state = CAMEO_HOLD;
			if (state == CAMEO_IDLE) {
				continue;
			}
			if (Cameo_Rank(state) > Cameo_Rank(result.State)) {
				result.State = state;
				result.Stage = entries[i].Stage;
			} else if (Cameo_Rank(state) == Cameo_Rank(result.State) && entries[i].Stage > result.Stage) {
				result.Stage = entries[i].Stage;
			}
		}
		if (total > 1 || (total > 0 && !producing)) {
			result.Count = total;
		}
		return(result);
	}
}
