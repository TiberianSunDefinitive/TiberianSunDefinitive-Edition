/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Multi-slot EVA/CABAL speech queue ordering, deduplication, and extended-line yield rules.

#include "speechqueue.h"
#include "superdeploy.h"

#include <cstdio>
#include <vector>


namespace {

using namespace SpeechQueueLogic;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Campaign_Burst_And_Win_Sequence(void)
{
	QueueState q;

	// FSGDI04 mission start queues 00-N508 and 00-N510 in one trigger, then 00-N506 10 ticks later.
	Check(q.Push(VOX_00_N508, VOX_NONE), "first intro line enters empty queue");
	Check(q.Push(VOX_00_N510, VOX_NONE), "second intro line in same trigger is preserved");
	Check(q.Push(VOX_00_N506, VOX_NONE), "third intro line 10 ticks later is preserved");
	Check(q.Count == 3, "all three intro lines stay queued in order");

	Check(q.Pop() == VOX_00_N508, "pops first intro line first");
	Check(q.Pop() == VOX_00_N510, "pops second intro line second");
	Check(q.Pop() == VOX_00_N506, "pops third intro line third");
	Check(q.Empty() && q.Pop() == VOX_NONE, "queue empties cleanly");

	// Core capture plays VOX_BUILDING_CAPTURED, then 5 ticks later 01-N400, then 5 ticks later VOX_ACCOMPLISHED.
	VoxType current = VOX_BUILDING_CAPTURED;
	Check(q.Push(VOX_01_N400, current), "CABAL online queues behind active capture line");
	Check(q.Push(VOX_ACCOMPLISHED, current), "mission accomplished queues behind CABAL online");
	Check(q.Pop() == VOX_01_N400, "CABAL online speaks right after capture line");
	Check(q.Pop() == VOX_ACCOMPLISHED, "mission accomplished speaks right after CABAL online");
}


void Test_Deduplication_And_Invalid(void)
{
	QueueState q;

	Check(!q.Push(VOX_NONE, VOX_NONE), "VOX_NONE is rejected");
	Check(!q.Push(VOX_01_N027, VOX_01_N027), "line already playing is not re-queued");
	Check(q.Push(VOX_01_N027, VOX_NONE), "queued line enters once");
	Check(!q.Push(VOX_01_N027, VOX_NONE), "duplicate line in queue is suppressed");
	Check(q.Count == 1, "only one copy remains queued");
}


void Test_Extended_Yield_And_Preemption(void)
{
	QueueState q;

	// Pending extended chatter is dropped when an original campaign or EVA line arrives.
	Check(q.Push(VOX_TECH_CAPTURED, VOX_NONE), "extended tech-captured line enters empty queue");
	Check(q.Push(VOX_ENEMY_SPOTTED, VOX_NONE), "second extended chatter line appends after first");
	Check(q.Push(VOX_01_N400, VOX_BUILDING_CAPTURED), "original line clears pending extended chatter");
	Check(q.Count == 1 && q.Front() == VOX_01_N400, "original line takes the front slot");

	// New extended chatter yields when an original line is already waiting.
	Check(!q.Push(VOX_WAR_FACTORY_LOST, VOX_NONE), "extended chatter yields behind queued original line");
	Check(q.Count == 1 && q.Front() == VOX_01_N400, "original line stays undisturbed");

	// King of the Hill ending lines carry original-line queue priority.
	Check(!Yields_In_Queue(VOX_KOTH_VICTORY) && !Yields_In_Queue(VOX_KOTH_DEFEAT), "KOTH ending lines do not yield");
	Check(q.Push(VOX_KOTH_VICTORY, VOX_NONE), "KOTH ending line queues behind original line");
	Check(q.Pop() == VOX_01_N400 && q.Pop() == VOX_KOTH_VICTORY, "non-yielding lines preserve FIFO order");
}


void Test_Priority_Extended_Lines_Survive(void)
{
	// A rival's superweapon is announced once, when it is built; an original line that follows within
	// the one second lead-in used to wipe the warning from the queue.
	QueueState q;
	Check(q.Push(VOX_ENEMY_ION_CHARGING, VOX_NONE), "enemy ion cannon warning enters empty queue");
	Check(q.Push(VOX_UNIT_LOST, VOX_NONE), "original line queues after the warning");
	Check(q.Count == 2 && q.Front() == VOX_ENEMY_ION_CHARGING, "warning keeps its place ahead of the original line");

	// A warning raised while an original line waits queues behind it rather than being dropped.
	QueueState busy;
	Check(busy.Push(VOX_STRUCTURE_SOLD, VOX_NONE), "original line waits in queue");
	Check(busy.Push(VOX_ENEMY_CLUSTER_CHARGING, VOX_NONE), "cluster missile warning queues behind waiting original line");
	Check(busy.Push(VOX_ENEMY_CHEM_CHARGING, VOX_NONE), "chemical missile warning from the same silo queues too");
	Check(busy.Pop() == VOX_STRUCTURE_SOLD && busy.Pop() == VOX_ENEMY_CLUSTER_CHARGING && busy.Pop() == VOX_ENEMY_CHEM_CHARGING,
		"original line then both warnings, in order");

	// The achievement unlock line survives a burst of original lines.
	QueueState ach;
	Check(ach.Push(VOX_ACHIEVEMENT_UNLOCKED, VOX_NONE), "achievement line enters empty queue");
	Check(ach.Push(VOX_UNIT_READY, VOX_NONE) && ach.Push(VOX_CONSTRUCTION, VOX_NONE), "original lines follow");
	Check(ach.Count == 3 && ach.Front() == VOX_ACHIEVEMENT_UNLOCKED, "achievement line is still first");

	VoxType const priority[] = {VOX_ENEMY_ION_READY, VOX_ENEMY_ION_LAUNCHED, VOX_ENEMY_CLUSTER_READY, VOX_ENEMY_CHEM_READY,
		VOX_ENEMY_EMP_READY, VOX_ENEMY_FIRESTORM_ACTIVE, VOX_ENEMY_HUNTER_LAUNCHED, VOX_ENEMY_DROPPODS_INCOMING,
		VOX_ENEMY_ION_CHARGING, VOX_ENEMY_CLUSTER_CHARGING, VOX_ENEMY_CHEM_CHARGING, VOX_ENEMY_EMP_CHARGING,
		VOX_ENEMY_EMP_LAUNCHED, VOX_ENEMY_FIRESTORM_READY, VOX_ACHIEVEMENT_UNLOCKED};
	bool none_yield = true;
	for (VoxType voice : priority) {
		if (Yields_In_Queue(voice)) none_yield = false;
	}
	Check(none_yield, "every rival superweapon warning and the achievement line keep their place");

	// Ordinary added chatter still gives way.
	Check(Yields_In_Queue(VOX_ENEMY_SPOTTED) && Yields_In_Queue(VOX_TECH_CAPTURED), "added chatter still yields");
}


void Test_Capacity_And_Clear(void)
{
	QueueState q;

	std::vector<VoxType> pushed;
	for (int i = 0; i < CAPACITY + 4; i++) {
		VoxType const voice = static_cast<VoxType>(VOX_00_N000 + i);
		bool const ok = q.Push(voice, VOX_NONE);
		if (i < CAPACITY) {
			if (ok) pushed.push_back(voice);
		} else {
			Check(!ok, "queue rejects push beyond fixed capacity");
		}
	}
	Check(static_cast<int>(pushed.size()) == CAPACITY && q.Count == CAPACITY, "queue fills to exact capacity");

	q.Clear();
	Check(q.Empty() && q.Front() == VOX_NONE, "clear empties full queue");
}


void Test_Push_Front(void)
{
	QueueState q;
	Check(q.Push(VOX_00_N508, VOX_NONE) && q.Push(VOX_00_N510, VOX_NONE), "two lines wait");
	Check(q.Push_Front(VOX_00_N506) && q.Front() == VOX_00_N506 && q.Count == 3, "a line put at the head speaks before the waiting ones");
	Check(q.Pop() == VOX_00_N506 && q.Pop() == VOX_00_N508 && q.Pop() == VOX_00_N510, "the waiting lines keep their order behind it");

	Check(q.Push(VOX_00_N508, VOX_NONE) && q.Push(VOX_00_N510, VOX_NONE), "two lines wait again");
	Check(q.Push_Front(VOX_00_N510) && q.Count == 2 && q.Pop() == VOX_00_N510 && q.Pop() == VOX_00_N508, "a line already waiting moves to the head, not doubled");
	Check(!q.Push_Front(VOX_NONE) && q.Empty(), "no line is not put at the head");

	for (int i = 0; i < CAPACITY; i++) {
		q.Push(static_cast<VoxType>(VOX_00_N000 + i), VOX_NONE);
	}
	VoxType const last = q.Items[CAPACITY - 1];
	Check(q.Push_Front(VOX_ACCOMPLISHED) && q.Count == CAPACITY && q.Front() == VOX_ACCOMPLISHED && !q.Contains(last), "a full queue drops its last line for the head");
}


// Speak_AI as the game runs it around a focus loss: the playing line, the queue, and the replay.
void Test_Replay_After_Focus_Loss(void)
{
	QueueState q;
	ReplayState r;

	// A line is cut off mid-voice in a match; another waits behind it.
	Check(q.Push(VOX_00_N510, VOX_NONE), "a line waits behind the one playing");
	r.Focus_Lost(VOX_00_N508, false, true);
	VoxType const again = r.Focus_Restored(true);
	Check(again == VOX_00_N508, "the line cut off is spoken again when the focus returns");
	Check(q.Push_Front(again) && q.Front() == VOX_00_N508, "it goes ahead of the waiting line");
	Check(r.Started(q.Pop()), "Speak_AI starts it as the replay");
	Check(r.Focus_Restored(true) == VOX_NONE, "a second return replays nothing more");

	// The replay is cut off in its turn: not replayed again.
	r.Focus_Lost(VOX_00_N508, false, true);
	Check(r.Focus_Restored(true) == VOX_NONE, "a replay cut off again is not replayed a second time");
	Check(!r.Started(q.Pop()), "the next line is not a replay");

	// A later line, even the same one spoken anew after another line, is replayed again.
	r.Focus_Lost(VOX_00_N510, false, true);
	Check(r.Focus_Restored(true) == VOX_00_N510, "the next line cut off is replayed");
	Check(r.Started(VOX_00_N510), "and starts as the replay");
	Check(!r.Started(VOX_00_N508), "a fresh line after it is not a replay");
	r.Focus_Lost(VOX_00_N508, false, true);
	Check(r.Focus_Restored(true) == VOX_00_N508, "the same line spoken anew and cut off is replayed");
	r.Started(VOX_00_N508);

	// Lines that were not cut off.
	ReplayState idle;
	idle.Focus_Lost(VOX_NONE, false, true);
	Check(idle.Focus_Restored(true) == VOX_NONE, "nothing playing: nothing replayed");
	ReplayState tail;
	tail.Focus_Lost(VOX_00_N508, true, true);
	Check(tail.Focus_Restored(true) == VOX_NONE, "a line cut in its silent tail, its voice heard to the end, is not replayed");

	// The match ends while the game is in the background.
	ReplayState ended;
	ended.Focus_Lost(VOX_00_N508, false, true);
	Check(ended.Focus_Restored(false) == VOX_NONE, "a line cut in a match that has ended meanwhile is not replayed");
	Check(ended.Focus_Restored(false) == VOX_NONE && ended.Pending == VOX_NONE, "and is forgotten");

	// Stop_Speaking (the end of a match, a new scenario) empties the queue and forgets the replay.
	ReplayState stopped;
	stopped.Focus_Lost(VOX_00_N508, false, true);
	stopped.Clear();
	Check(stopped.Focus_Restored(true) == VOX_NONE, "nothing is replayed after the queue was emptied");

	// A line over the menus (no match) is replayed on the menus.
	ReplayState menus;
	menus.Focus_Lost(VOX_CONTROL_EXIT, false, false);
	Check(menus.Focus_Restored(false) == VOX_CONTROL_EXIT, "a line cut outside a match is replayed outside a match");

	// Losing the focus again before the replay started keeps it waiting in the queue, once.
	QueueState q2;
	ReplayState r2;
	r2.Focus_Lost(VOX_00_N508, false, true);
	q2.Push_Front(r2.Focus_Restored(true));
	r2.Focus_Lost(VOX_NONE, false, true);
	Check(r2.Focus_Restored(true) == VOX_NONE && q2.Count == 1 && q2.Front() == VOX_00_N508, "a replay still waiting is neither lost nor doubled by a second loss");
	Check(r2.Started(q2.Pop()), "it starts as the replay");
}


void Test_Deployment_Lines(void)
{
	using namespace SuperDeploy;
	VoxType const missile = VOX_MISSILE_LAUNCH_DETECTED;

	// Every superweapon that strikes or lands on a rival is announced to the other players.
	SuperWeaponType const attacks[] = {SUPER_ION_CANNON, SUPER_EM_PULSE, SUPER_HUNTER_SEEKER, SUPER_DROP_PODS,
		SUPER_MULTI_MISSILE, SUPER_CHEM_MISSILE};
	bool all_spoken = true;
	bool none_yield = true;
	for (SuperWeaponType type : attacks) {
		LineType const line = Deployment_Line(type, missile);
		if (line.Voice == VOX_NONE || line.Audience == AUDIENCE_NONE) all_spoken = false;
		if (Yields_In_Queue(line.Voice)) none_yield = false;
	}
	Check(all_spoken, "ion cannon, EMP, hunter-seeker, drop pods and both missiles have a deployment line");
	Check(none_yield, "no deployment line gives way to routine lines in the queue");

	Check(Deployment_Line(SUPER_ION_CANNON, missile).Voice == VOX_ENEMY_ION_LAUNCHED, "ion cannon: ion cannon discharge detected");
	Check(Deployment_Line(SUPER_EM_PULSE, missile).Voice == VOX_ENEMY_EMP_LAUNCHED, "EMP: electromagnetic pulse detected");
	Check(Deployment_Line(SUPER_HUNTER_SEEKER, missile).Voice == VOX_ENEMY_HUNTER_LAUNCHED, "hunter-seeker: enemy hunter-seeker deployed");
	Check(Deployment_Line(SUPER_DROP_PODS, missile).Voice == VOX_ENEMY_DROPPODS_INCOMING, "drop pods: enemy orbital drop detected");
	Check(Deployment_Line(SUPER_MULTI_MISSILE, missile).Voice == missile && Deployment_Line(SUPER_CHEM_MISSILE, missile).Voice == missile,
		"both missiles speak the type's launch voice");
	Check(Deployment_Line(SUPER_ION_CANNON, missile).Audience == AUDIENCE_RIVALS
		&& Deployment_Line(SUPER_MULTI_MISSILE, missile).Audience == AUDIENCE_NOT_CONTROLLER, "rivals hear the new lines; the missile keeps its original audience");

	// Firestorm is a defence and the support powers have no line: nothing new is spoken for them.
	SuperWeaponType const quiet[] = {SUPER_FIRESTORM, SUPER_SUPPORT_DROP, SUPER_AIR_RAID, SUPER_RADAR_SCAN, SUPER_SEED_TIBERIUM};
	bool all_quiet = true;
	for (SuperWeaponType type : quiet) {
		if (Deployment_Line(type, missile).Audience != AUDIENCE_NONE) all_quiet = false;
	}
	Check(all_quiet, "firestorm and the support powers have no deployment line");
	Check(Deployment_Line(SUPER_MULTI_MISSILE, VOX_NONE).Audience == AUDIENCE_NONE, "a missile with MissileLaunchedVoice= empty is silent");

	// The missile line, silo or map edge alike: every machine but the one whose player launched it.
	Check(Missile_Line(missile, false) == missile, "a rival's or the computer's missile is announced");
	Check(Missile_Line(missile, true) == VOX_NONE, "the player's own missile is not announced to them");
	Check(Missile_Line(VOX_NONE, false) == VOX_NONE, "no voice, no line");

	// The missile line queued behind routine lines keeps its place and is not dropped.
	QueueState q;
	Check(q.Push(VOX_UNIT_READY, VOX_NONE) && q.Push(Missile_Line(missile, false), VOX_NONE) && q.Push(VOX_CONSTRUCTION, VOX_NONE),
		"a missile launch line queues between routine lines");
	Check(q.Pop() == VOX_UNIT_READY && q.Pop() == missile && q.Pop() == VOX_CONSTRUCTION, "and is spoken in its turn");
}


}


int main(void)
{
	Test_Campaign_Burst_And_Win_Sequence();
	Test_Deduplication_And_Invalid();
	Test_Extended_Yield_And_Preemption();
	Test_Priority_Extended_Lines_Survive();
	Test_Capacity_And_Clear();
	Test_Push_Front();
	Test_Replay_After_Focus_Loss();
	Test_Deployment_Lines();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
