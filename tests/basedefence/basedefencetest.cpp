/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The base defence of a "new" computer house: the incident, the answer and its cap, the lost answer, the leash,
// fire from out of sight, who may be drafted, and the saved record.

#include "basedefence.h"

#include <climits>
#include <cstdio>
#include <vector>

using namespace BaseDefence;

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// Sends `count` members of `risk` each with a new answer, as the engine does after Decide.
void Send(Incident & incident, int stage, int frame, Values const & values, int first_id, int count, int risk)
{
	Begin_Answer(incident, stage, frame, values);
	for (int index = 0; index < count; index++) {
		Add_Member(incident, first_id + index, 10 + index, 20, risk, incident.Answers);
		Count_Sent(incident, risk);
	}
}

}


int main()
{
	Values const values;

	// incident: one record for every hit within the window.
	{
		Incident incident;
		Check(!incident.Open && !Call_Due(incident, 0, values, false), "no incident before the first hit");
		Open(incident, 1000, 7);
		Note_Attacker(incident, 501);
		Check(incident.Open && incident.Number == 1 && incident.Total.Incidents == 1, "the first hit opens incident 1");
		Check(Call_Due(incident, 1000, values, false), "the first hit of an incident calls");
		Count_Call(incident, 1000, values);
		Check(!Call_Due(incident, 1100, values, false), "a hit within the delay does not call again");
		Check(Call_Due(incident, 1000 + values.Delay, values, false), "a hit after the delay calls again");
		Check(Call_Due(incident, 1100, values, true), "a hit that lifts the cap calls at once");

		// The attacker drives out of sight and comes back within the window: same incident.
		incident.LastHit = 1000;
		Check(!Expired(incident, 1000 + values.Window, values), "a hit back within the window continues the incident");
		Check(!Note_Attacker(incident, 501) && incident.Attackers.size() == 1, "the same attacker is noted once");
		Note_Attacker(incident, 300);
		Check(incident.Attackers.size() == 2 && incident.Attackers[0] == 300, "attackers are kept by ID, ascending");
		Check(Expired(incident, 1001 + values.Window, values), "a quiet window ends the incident");

		Close(incident);
		Check(!incident.Open && incident.Number == 1 && incident.Total.Incidents == 1 && incident.Group.empty(), "closing keeps the match counts");
		Open(incident, 5000, 9);
		Check(incident.Number == 2 && incident.Total.Incidents == 2 && incident.Here.Calls == 0, "the next hit opens incident 2");
		for (int id = 0; id < 100; id++) {
			Note_Attacker(incident, id);
		}
		Check((int)incident.Attackers.size() == MAX_ATTACKERS, "the attacker list is bounded");
	}

	// answer: sized to the visible attack, capped at half the free army; the cap lifts for the yard or a factory.
	{
		Incident incident;
		Open(incident, 0, 1);
		Plan plan = Decide(incident, 300, 1000, 0, 0, values);
		Check(plan.Stage == STAGE_ANSWER && plan.Want == 300 && plan.Room == 500, "the answer wants the visible risk, room is half the army");
		plan = Decide(incident, 900, 1000, 0, 0, values);
		Check(plan.Want == 500, "a larger attack is answered up to the cap");
		incident.CapLifted = true;
		plan = Decide(incident, 900, 1000, 0, 0, values);
		Check(plan.Want == 900 && plan.Room == INT_MAX, "with the cap lifted the answer meets the whole attack");
		incident.CapLifted = false;

		// Two pokes on two sides share one cap: the group out counts against it.
		Send(incident, STAGE_ANSWER, 0, values, 100, 4, 100);
		Check(Out_Risk(incident) == 400, "the group out is counted");
		plan = Decide(incident, 300, 600, 400, 0, values);
		Check(plan.Room == 100 && plan.Want == 100, "a second poke gets only what the cap has left");

		int const risks[] = { 100, 100, 100, 100 };
		Check(Pick_Count(risks, 4, 250, 1000) == 3, "defenders go until the wanted risk is met");
		Check(Pick_Count(risks, 4, 1000, 250) == 2, "never past the room the cap leaves");
		Check(Pick_Count(risks, 4, 50, 50) == 1, "a small army still sends one");
		Check(Pick_Count(risks, 4, 50, 50, false) == 0, "with a group out the cap holds strictly");
		Check(Pick_Count(risks, 4, 0, 1000) == 0 && Pick_Count(risks, 4, 300, 0) == 0, "nothing wanted or no room: nobody");
		Check(Cap(1000, false, values) == 500, "the cap is half the army");
	}

	// lost: after a lost answer everything free goes up to the cap, or the house holds.
	{
		Incident incident;
		Open(incident, 0, 1);
		Send(incident, STAGE_ANSWER, 0, values, 100, 4, 100);
		Check(!Answer_Lost(incident, values), "an answer with no losses is not lost");
		Member_Lost(incident, 0, false);
		Check(!Answer_Lost(incident, values), "a quarter lost is not lost");
		Member_Lost(incident, 0, true);
		Check(Answer_Lost(incident, values) && incident.LostRisk == 200, "half the answer lost is a lost answer");
		Check(Call_Due(incident, 1, values, false), "a lost answer calls at once");
		Check(incident.Here.Lost == 2 && incident.Here.Beyond == 1 && incident.Total.Beyond == 1, "losses beyond the leash are counted");

		Plan plan = Decide(incident, 400, 1000, 200, 0, values);
		Check(plan.Lost && plan.Stage == STAGE_ALLIN && plan.Want == 400, "enough free: everything free goes, up to the cap");
		Send(incident, STAGE_ALLIN, 10, values, 200, 4, 100);
		Check(!Answer_Lost(incident, values), "the all-in answer starts with nothing lost");
		Member_Lost(incident, Find_Member(incident, 200), false);
		Member_Lost(incident, Find_Member(incident, 201), false);
		plan = Decide(incident, 400, 1000, 400, 0, values);
		Check(plan.Stage == STAGE_HOLD, "a lost all-in answer holds");

		Incident weak;
		Open(weak, 0, 1);
		Send(weak, STAGE_ANSWER, 0, values, 100, 4, 100);
		for (int index = 0; index < 4; index++) {
			Member_Lost(weak, 0, false);
		}
		plan = Decide(weak, 400, 300, 0, 0, values);
		Check(plan.Stage == STAGE_HOLD, "less free than the attacker destroyed: hold");
		weak.Stage = STAGE_HOLD;
		Check(!Call_Due(weak, 100000, values, true), "a holding incident makes no more calls");

		Incident old;
		Open(old, 0, 1);
		Send(old, STAGE_ANSWER, 0, values, 100, 2, 100);
		Member_Lost(old, 0, false);
		Begin_Answer(old, STAGE_ANSWER, 50, values);
		Check(!Answer_Lost(old, values), "losses of an earlier answer do not make the next one lost");
	}

	// leash and dark: the place fire came from is pulled in to the leash around the base centre.
	{
		int x = 40;
		int y = 10;
		Clamp_To_Leash(10, 10, x, y, 15);
		Check(x == 25 && y == 10, "a place 30 cells out is pulled in to 15");
		x = 20;
		y = 14;
		Clamp_To_Leash(10, 10, x, y, 15);
		Check(x == 20 && y == 14, "a place within the leash stays");
		x = 40;
		y = 40;
		Clamp_To_Leash(10, 10, x, y, 15);
		Check(Cell_Distance(x - 10, y - 10) <= 15 && x == y, "a diagonal place stays on its line within the leash");
		Check(Cell_Distance(-6, 3) == 7 && Cell_Distance(3, -6) == 7, "the cell distance is the game's");

		Incident incident;
		Open(incident, 0, 1);
		Plan plan = Decide(incident, 0, 1000, 0, Dark_Want(true, 120), values);
		Check(plan.Want == 120, "fire from out of sight wants at least the nearest defender's risk");
		Check(Dark_Want(false, 120) == 0, "seen fire wants what was seen, nothing more");
		Check(Dark_Want(true, 0) == 0, "with nobody free a dark call wants nothing");
	}

	// Hits on the house's own units (fix round 1): within the leash they join the incident, further out they get no
	// second answer beside an open incident.
	{
		Check(Unit_Hit_Answer(true, true, false) == UNIT_HIT_INCIDENT, "a ground hit on a unit in the base opens the incident");
		Check(Unit_Hit_Answer(true, true, true) == UNIT_HIT_INCIDENT, "a ground hit on a unit in the base joins the open incident");
		Check(Unit_Hit_Answer(true, false, true) == UNIT_HIT_NONE, "a unit far out gets no old answer while an incident is open");
		Check(Unit_Hit_Answer(true, false, false) == UNIT_HIT_OLD, "a unit far out with no incident keeps the reach-limited answer");
		Check(Unit_Hit_Answer(false, true, true) == UNIT_HIT_OLD, "an aircraft attack keeps the air answer");
	}

	// Forming teams are dissolved once per incident and only when the free army is short (fix round 1).
	{
		Check(Suspend_Due(0, 100, 50), "the first call short of its want dissolves forming teams");
		Check(!Suspend_Due(0, 100, 100), "the first call that its free army can meet keeps them");
		Check(!Suspend_Due(1, 100, 0), "a later call never dissolves them");
		Check(!Hurts_Enough(25, 50) && Hurts_Enough(50, 50) && Hurts_Enough(100, 50) && !Hurts_Enough(0, 0),
			"a defender answers only a weapon doing the line's percent to the attacker's armour (a buggy's 25 % on a Titan does not)");
		Check(Hold_After_Pick(0, true, false, 3) && Hold_After_Pick(0, false, false, 0) && !Hold_After_Pick(0, false, true, 0)
			&& !Hold_After_Pick(2, true, false, 0) && !Hold_After_Pick(0, false, false, 2),
			"it holds when a lost answer found nobody, or when nothing free can hurt a seen attacker");
		Check(!Suspend_Due(0, 0, 0), "a call that wants nothing keeps them");
	}

	// The counter armour comes from seen attackers only (fix round 1).
	{
		int none[5] = {};
		Check(Counter_Armor(none, 5) == -1, "with no attacker seen no counter armour is chosen");
		int seen[5] = { 0, 30, 0, 90, 90 };
		Check(Counter_Armor(seen, 5) == 3, "the armour with the most seen risk wins, ties to the lower index");
	}

	// exempt: who may be drafted, and which teams give up their members.
	{
		DraftFacts free;
		free.Armed = true;
		Check(Draftable(free), "an armed unit with no team is free");
		DraftFacts marked = free;
		marked.Recruitable = false;
		Check(!Draftable(marked), "a unit marked unrecruitable (hill, scout) is never drafted");
		DraftFacts attacking = free;
		attacking.InTeam = true;
		Check(!Draftable(attacking), "a member of an attack team is never drafted");
		DraftFacts pool = attacking;
		pool.TeamDefence = true;
		Check(Draftable(pool), "a member of a base-defence team may be drafted");
		DraftFacts hunter = free;
		hunter.Hunting = true;
		Check(!Draftable(hunter), "a hunter on the march is never drafted");
		DraftFacts harvester = free;
		harvester.OtherJob = true;
		Check(!Draftable(harvester), "a harvester or engineer keeps its job");
		Check(Suspends(8, 20, false, false), "a team still forming is dissolved");
		Check(!Suspends(8, 20, true, false), "a team on its way to an attack is kept");
		Check(!Suspends(8, 20, false, true), "a base-defence team is kept");
		Check(!Suspends(30, 20, false, false), "a team above the suspend priority is kept");
	}

	// The counter score and the record.
	{
		Check(Counter_Score(100, 50) > Counter_Score(25, 150), "the counter score weighs the armour modifier");
		Check(Counter_Score(0, 500) == 0, "a weapon that cannot hurt the armour scores 0");

		Incident empty;
		Check(Digest(empty) == 0, "an empty record digests to 0");

		Incident incident;
		Open(incident, 1234, 77);
		Note_Attacker(incident, 5);
		Note_Attacker(incident, 3);
		Send(incident, STAGE_ANSWER, 1234, values, 100, 3, 70);
		Member_Lost(incident, 1, true);
		incident.CapLifted = true;
		incident.DarkX = 12;
		incident.DarkY = 13;
		incident.DarkFrame = 1300;
		incident.CounterArmor = 4;
		incident.Group[0].State = MEMBER_RETURNING;

		AIBlock::Writer out;
		Write(incident, out);
		AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
		Incident back;
		bool const read = Read(back, in);
		Check(read && in.At_End(), "the record reads back whole");
		AIBlock::Writer again;
		Write(back, again);
		Check(again.Bytes == out.Bytes, "the record round trip is exact");
		Check(Digest(back) == Digest(incident) && Digest(incident) != 0, "the digest survives the round trip");
		Check(back.Group.size() == 2 && back.Group[0].State == MEMBER_RETURNING && back.Attackers.size() == 2, "members and attackers survive");

		Incident changed = back;
		changed.Group[1].State = MEMBER_HOME;
		Check(Digest(changed) != Digest(back), "a member's state changes the digest");

		AIBlock::Reader short_in(out.Bytes.data(), out.Bytes.size() - 4);
		Incident cut;
		Check(!Read(cut, short_in) && Digest(cut) == 0, "a record cut short loads empty");
	}

	// The attack lock (step 2, lock).
	{
		Check(Attacks_Locked(true, 1, 2, false, false), "below the minimum a classic house may pick only defence");
		Check(Attacks_Locked(true, 1, 2, true, false), "a new house is locked until it has reached the minimum once");
		Check(!Attacks_Locked(true, 1, 2, true, true), "once reached, a new house is never locked again");
		Check(Attacks_Locked(true, 1, 2, false, true), "the reached flag does nothing for a classic house");
		Check(!Attacks_Locked(false, 0, 2, false, false), "with the rule off nothing is locked");
		Check(!Attacks_Locked(true, 2, 2, false, false), "at the minimum nothing is locked");

		Incident incident;
		Check(!Note_Defence_Teams(incident, 1, 2, 100) && !incident.LockOff, "below the minimum the flag stays off");
		Check(Note_Defence_Teams(incident, 2, 2, 200) && incident.LockOff && incident.LockOffFrame == 200, "reaching the minimum sets the flag");
		Check(!Note_Defence_Teams(incident, 3, 2, 300) && incident.LockOffFrame == 200, "the flag is set once");
		Note_Defence_Teams(incident, 0, 2, 400);
		Check(incident.LockOff, "losing defence teams does not bring the lock back");

		Open(incident, 500, 1);
		Check(incident.LockOff && incident.LockOffFrame == 200, "an incident opening keeps the flag");
		Close(incident);
		Check(incident.LockOff, "an incident closing keeps the flag");
	}

	// Harvester raids (step 2, harv).
	{
		Values values;
		Incident incident;
		int const at = Open_Raid(incident, 900, 33, 40, 50, 44, 58, 1000);
		Check(at == 0 && Find_Raid(incident, 900) == 0 && incident.Harv.Raids == 1, "a hit harvester opens a raid");
		Check(incident.Raids[0].HomeX == -1, "a raid has no home until the harvester flees");
		Check(Find_Raid(incident, 901) == -1, "another harvester has no raid");
		for (int id = 1; id < MAX_RAIDS; id++) {
			Open_Raid(incident, 1000 + id, 33, 0, 0, 0, 0, 1000);
		}
		Check(Open_Raid(incident, 2000, 33, 0, 0, 0, 0, 1000) == -1, "the raid list is bounded");

		Raid raid = incident.Raids[0];
		ShooterFacts near;
		near.Cells = 3;
		near.SeenFrame = 1000 + values.Quiet;
		Check(!Raid_Calm(raid, 1000 + values.Quiet - 1, ShooterFacts{ true, 0, -1 }, values), "no harvester goes back before the quiet time");
		Check(Raid_Calm(raid, 1000 + values.Quiet, ShooterFacts{ true, 0, -1 }, values), "it goes back once the shooter is dead");
		ShooterFacts left = near;
		left.Cells = values.Clear + 1;
		Check(Raid_Calm(raid, 1000 + values.Quiet, left, values), "it goes back once the shooter has moved off");
		Check(!Raid_Calm(raid, 1000 + values.Quiet, near, values), "a shooter still in sight nearby keeps it home");
		Check(!Raid_Calm(raid, 1000 + 2 * values.Quiet - 1, near, values), "it waits the quiet time after the shooter was last seen");
		Check(Raid_Calm(raid, 1000 + 2 * values.Quiet, near, values), "a shooter out of sight for the quiet time lets it go back");
		ShooterFacts gone_dark = left;
		gone_dark.SeenFrame = 1000 + values.Quiet - SEEN_FRAMES - 1;
		Check(!Raid_Calm(raid, 1000 + values.Quiet, gone_dark, values), "where an unseen shooter moved to does not count");
		ShooterFacts unseen = near;
		unseen.SeenFrame = -1;
		Check(Raid_Calm(raid, 1000 + values.Quiet, unseen, values), "a shooter never seen lets it go back after the quiet time");
		raid.LastHit = 1300;
		Check(!Raid_Calm(raid, 1000 + values.Quiet, ShooterFacts{ true, 0, -1 }, values), "a new hit restarts the quiet time");

		Check(!Raid_Over(raid, 5000, values), "a fleeing raid is not over");
		raid.State = RAID_BACK;
		Check(!Raid_Calm(raid, 9000, ShooterFacts{ true, 0, -1 }, values), "a raid back at work is not calmed twice");
		Check(!Raid_Over(raid, 1300 + values.Window, values) && Raid_Over(raid, 1301 + values.Window, values), "a raid ends a window after its last hit");

		Raid fresh;
		Check(Escort_Want(fresh, true, values) == values.Escort && values.Escort == 2, "a raid draws a small escort");
		Check(Escort_Want(fresh, false, values) == 0, "no escort against an aircraft");
		fresh.EscortCalled = true;
		Check(Escort_Want(fresh, true, values) == 0, "the escort is called once per raid");

		// The raids are match-long and saved.
		Incident record;
		Open_Raid(record, 900, 33, 40, 50, 44, 58, 1000);
		record.Raids[0].HomeX = 60;
		record.Raids[0].HomeY = 61;
		record.Raids[0].EscortCalled = true;
		record.Raids[0].Escort.push_back(Guard{ 71, 5, 6 });
		record.Raids[0].Escort.push_back(Guard{ 72, 7, 8 });
		record.Harv.Flights = 3;
		record.Harv.Escorts = 2;
		Note_Defence_Teams(record, 2, 2, 777);
		Check(Digest(record) != 0, "a record with only a raid and the lock flag has a digest");
		Open(record, 1100, 5);
		Check(record.Raids.size() == 1 && record.Harv.Flights == 3, "an incident opening keeps the raids");

		AIBlock::Writer out;
		Write(record, out);
		AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
		Incident back;
		Check(Read(back, in) && in.At_End(), "a version 2 record reads back whole");
		AIBlock::Writer again;
		Write(back, again);
		Check(again.Bytes == out.Bytes && Digest(back) == Digest(record), "the version 2 round trip is exact");
		Check(back.LockOff && back.LockOffFrame == 777 && back.Raids.size() == 1 && back.Raids[0].Escort.size() == 2 &&
			back.Raids[0].Escort[1].Id == 72 && back.Raids[0].HomeY == 61 && back.Raids[0].ShotY == 58 && back.Raids[0].EscortCalled,
			"raids, escorts and the flag survive");

		// A version 1 record (step 1, before the raids) loads with them empty.
		Incident old;
		Open(old, 1234, 77);
		AIBlock::Writer v1;
		Write(old, v1);
		v1.Bytes.resize(v1.Bytes.size() - 7 * 4);
		v1.Bytes[0] = 1;
		v1.Bytes[1] = v1.Bytes[2] = v1.Bytes[3] = 0;
		AIBlock::Reader v1_in(v1.Bytes.data(), v1.Bytes.size());
		Incident loaded;
		Check(Read(loaded, v1_in) && v1_in.At_End() && loaded.Open && loaded.Opened == 1234, "a version 1 record still loads");
		Check(!loaded.LockOff && loaded.Raids.empty() && loaded.Harv.Raids == 0, "it loads with no lock flag and no raids");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
