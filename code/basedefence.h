/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aiblock.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <vector>

/*
 * The base defence of a "new" computer house (stage 2 of modernization/docs/_triage/plan-ai-overhaul-v2.md), free of
 * engine types so that tests/basedefence runs it alone. basedefence.cpp applies it to the game.
 *
 * Every attack on the base within a time window is one incident. The first answer is one group sized to what the
 * house can see of the attack, capped at a share of its free army (the cap lifts when the construction yard or a
 * factory is hit). After a lost answer there is no second group of that size: everything free goes at once up to the
 * cap, or, where even that is less than the attacker has destroyed, the house holds at its static defences and builds
 * what hurts the attacker. Defenders chase no further than the leash from the base centre and return to their posts.
 *
 * Whole numbers only: risks are TechnoTypeClass::Risk, distances cells, times full frame numbers.
 */
namespace BaseDefence
{
	enum StageType
	{
		STAGE_NONE = 0,		// no answer yet
		STAGE_ANSWER = 1,	// one group sized to the visible attack
		STAGE_ALLIN = 2,	// the first answer was lost: everything free, up to the cap
		STAGE_HOLD = 3,		// hold at the static defences and build counters; no more groups
	};

	enum MemberState
	{
		MEMBER_OUT = 0,			// sent, counts against the cap
		MEMBER_RETURNING = 1,	// pulled back by the leash, walking to its post
		MEMBER_HOME = 2,		// back at its post: free for the next call
	};

	constexpr int MAX_ATTACKERS = 32;
	constexpr int MAX_MEMBERS = 64;

	// Frames within which a shooter must have been marked by the house's vision to count as seen.
	constexpr int SEEN_FRAMES = 12;

	// The house tick runs every this many frames.
	constexpr int TICK_FRAMES = 8;

	// The record layout written by Write; a later version may append fields (Read leaves them at their defaults).
	// 2: the attack lock flag and the harvester raids.
	constexpr uint32_t RECORD_VERSION = 2;

	constexpr int MAX_RAIDS = 8;
	constexpr int MAX_ESCORTS = 4;

	/// The rules values (RulesClass::AIOverhaul) and the existing call spacing (BaseDefenseDelay).
	struct Values
	{
		int Window = 900;		// frames without a hit that close an incident
		int Cap = 50;			// percent of the free army one incident may commit
		int Answer = 100;		// percent of the visible attack's risk the answer aims at
		int LostShare = 50;		// percent of an answer's risk lost that makes the answer lost
		int Leash = 15;			// cells from the base centre a defender may chase
		int Delay = 225;		// frames between two calls of one incident
		int Quiet = 450;		// frames without a hit (and the shooter unseen) before a harvester goes back to work
		int Clear = 12;			// cells the shooter must have moved from where it last fired to have left
		int Escort = 2;			// units a raided harvester draws
	};

	enum RaidState
	{
		RAID_FLEE = 0,		// the harvester heads home and is held there
		RAID_BACK = 1,		// it went back to work; the raid closes after the window without a hit
	};

	struct Guard
	{
		int Id = 0;
		int PostX = 0;
		int PostY = 0;
	};

	/// A harvester under fire.
	struct Raid
	{
		int Harvester = 0;		// ID
		int Shooter = 0;		// ID of the latest shooter
		int PlaceX = 0;			// cell where it was last hit
		int PlaceY = 0;
		int ShotX = 0;			// cell the shooter fired from
		int ShotY = 0;
		int HomeX = -1;			// cell it flees to, -1 before it fled
		int HomeY = -1;
		int Opened = -1;		// frame
		int LastHit = -1;		// frame
		int State = RAID_FLEE;
		bool EscortCalled = false;
		std::vector<Guard> Escort;	// in the order sent
	};

	struct HarvCounts
	{
		int Raids = 0;		// raids opened
		int Flights = 0;	// flight orders given
		int Escorts = 0;	// escorts sent
		int Backs = 0;		// harvesters sent back to work
	};

	struct Member
	{
		int Id = 0;				// AbstractClass::ID of the defender
		int PostX = 0;			// cell it was taken from, where it returns
		int PostY = 0;
		int Answer = 0;			// the answer (1, 2, ...) it was sent with; 0 for a holder
		int Risk = 0;
		int State = MEMBER_OUT;
	};

	struct Counts
	{
		int Incidents = 0;	// incidents opened
		int Calls = 0;		// calls made (also those that sent nobody)
		int Sent = 0;		// defenders sent
		int Lost = 0;		// defenders lost while in a group
		int Beyond = 0;		// of those, lost further than the leash from the base centre
	};

	struct Incident
	{
		int Number = 0;			// ordinal of the current or last incident; 0 before the first
		bool Open = false;
		int Opened = -1;		// frame
		int LastHit = -1;		// frame
		int NextCall = -1;		// frame from which the next ordinary call may be made
		int Stage = STAGE_NONE;
		int Answers = 0;		// groups sent in this incident
		bool CapLifted = false;
		int AnswerRisk = 0;		// risk of the latest answer when sent
		int AnswerLost = 0;		// risk of it lost since
		int LostRisk = 0;		// risk of defenders lost in this incident
		int Anchor = -1;		// ID of the building or unit last hit
		int DarkX = -1;			// the place fire from out of sight came from (pulled in to the leash), or -1
		int DarkY = -1;
		int DarkFrame = -1;
		int CounterArmor = -1;	// armour the house builds against while it holds, or -1
		Counts Here;			// this incident's counts (Incidents unused)
		Counts Total;			// the match's counts
		std::vector<int> Attackers;		// IDs that hit the base in this incident, ascending
		std::vector<Member> Group;		// in the order they were sent

		// Match-long (kept by Open and Close).
		bool LockOff = false;	// the minimum of defence teams was reached: the attack lock is gone for the match
		int LockOffFrame = -1;
		HarvCounts Harv;
		std::vector<Raid> Raids;		// in the order opened
	};

	/// Carries the match-long part of a record over a reset of the incident part.
	inline void Keep_Match_Part(Incident const & from, Incident & to)
	{
		to.Total = from.Total;
		to.Number = from.Number;
		to.LockOff = from.LockOff;
		to.LockOffFrame = from.LockOffFrame;
		to.Harv = from.Harv;
		to.Raids = from.Raids;
	}

	/// Is the open incident over: more than the window since the last hit?
	inline bool Expired(Incident const & incident, int frame, Values const & values)
	{
		return(incident.Open && frame - incident.LastHit > values.Window);
	}

	/// Starts a new incident; the match counts and the number carry on.
	inline void Open(Incident & incident, int frame, int anchor)
	{
		Incident const before = incident;
		incident = Incident{};
		Keep_Match_Part(before, incident);
		incident.Total.Incidents++;
		incident.Number++;
		incident.Open = true;
		incident.Opened = frame;
		incident.LastHit = frame;
		incident.Anchor = anchor;
	}

	/// Ends the incident: the group is let go (the caller sends it to its posts first).
	inline void Close(Incident & incident)
	{
		Incident const before = incident;
		incident = Incident{};
		Keep_Match_Part(before, incident);
	}

	/// Notes an attacker; true if it is new to the incident. The list keeps at most MAX_ATTACKERS.
	inline bool Note_Attacker(Incident & incident, int id)
	{
		auto const at = std::lower_bound(incident.Attackers.begin(), incident.Attackers.end(), id);
		if (at != incident.Attackers.end() && *at == id) {
			return(false);
		}
		if ((int)incident.Attackers.size() >= MAX_ATTACKERS) {
			return(false);
		}
		incident.Attackers.insert(at, id);
		return(true);
	}

	/// The risk the group has out (sent or walking back), which counts against the cap.
	inline int Out_Risk(Incident const & incident)
	{
		int risk = 0;
		for (Member const & member : incident.Group) {
			if (member.State != MEMBER_HOME) {
				risk += member.Risk;
			}
		}
		return(risk);
	}

	inline int Find_Member(Incident const & incident, int id)
	{
		for (int index = 0; index < (int)incident.Group.size(); index++) {
			if (incident.Group[index].Id == id) {
				return(index);
			}
		}
		return(-1);
	}

	/// Was the latest answer lost: has it lost at least the lost share of its risk?
	inline bool Answer_Lost(Incident const & incident, Values const & values)
	{
		return(incident.Answers > 0 && incident.AnswerRisk > 0 &&
			(int64_t)incident.AnswerLost * 100 >= (int64_t)incident.AnswerRisk * values.LostShare);
	}

	/// Is a call due on this hit? The first hit of an incident calls, a lost answer or a lifted cap calls at once,
	/// otherwise calls are spaced by the delay. cap_lifted_now: this very hit lifted the cap.
	inline bool Call_Due(Incident const & incident, int frame, Values const & values, bool cap_lifted_now)
	{
		if (!incident.Open || incident.Stage == STAGE_HOLD) {
			return(false);
		}
		if (incident.Here.Calls == 0 || cap_lifted_now || Answer_Lost(incident, values)) {
			return(true);
		}
		return(frame >= incident.NextCall);
	}

	/// The most risk one incident may commit out of an army (free plus out) of this risk.
	inline int Cap(int army_risk, bool lifted, Values const & values)
	{
		if (lifted) {
			return(INT_MAX);
		}
		return((int)((int64_t)army_risk * values.Cap / 100));
	}

	struct Plan
	{
		int Stage = STAGE_NONE;
		int Want = 0;		// risk to send now (0: send nobody)
		int Room = 0;		// risk the cap still allows
		bool Lost = false;	// the call follows a lost answer
	};

	/// What a call on fire from out of sight wants at least: the risk of the nearest defender that could go (the
	/// shooter is not known, so its own risk is not read). 0 when the fire was seen.
	inline int Dark_Want(bool dark, int nearest_risk)
	{
		return(dark ? std::max(0, nearest_risk) : 0);
	}

	/*
	 * What a call does. force: risk of the attack the house sees; free: risk of the free army that could go;
	 * out: risk of the group already out; dark_risk: Dark_Want, which the answer wants at least.
	 */
	inline Plan Decide(Incident const & incident, int force, int free, int out, int dark_risk, Values const & values)
	{
		Plan plan;
		int const cap = Cap(free + out, incident.CapLifted, values);
		plan.Room = cap == INT_MAX ? INT_MAX : std::max(0, cap - out);
		plan.Lost = Answer_Lost(incident, values);

		if (incident.Stage == STAGE_HOLD) {
			plan.Stage = STAGE_HOLD;
			return(plan);
		}

		if (plan.Lost) {
			if (incident.Stage == STAGE_ALLIN) {
				plan.Stage = STAGE_HOLD;
				return(plan);
			}
			int const all = std::min(free, plan.Room);
			if (all < incident.LostRisk) {
				plan.Stage = STAGE_HOLD;
				return(plan);
			}
			plan.Stage = STAGE_ALLIN;
			plan.Want = all;
			return(plan);
		}

		if (incident.Stage == STAGE_ALLIN) {
			plan.Stage = STAGE_ALLIN;
			plan.Want = std::min(free, plan.Room);
			return(plan);
		}

		plan.Stage = STAGE_ANSWER;
		int want = (int)((int64_t)force * values.Answer / 100);
		want = std::max(want, dark_risk);
		plan.Want = std::min(want, plan.Room);
		return(plan);
	}

	/*
	 * How many of the candidates (risks in the order they would be sent) go: until their risk reaches want, never
	 * past room. When nothing of the group is out (first_free), the first one goes whenever want and room are above
	 * 0, so a small army still answers; otherwise the cap holds strictly.
	 */
	inline int Pick_Count(int const * risks, int count, int want, int room, bool first_free = true)
	{
		if (want <= 0 || room <= 0) {
			return(0);
		}
		int64_t sum = 0;
		int taken = 0;
		for (int index = 0; index < count; index++) {
			if (sum >= want) {
				break;
			}
			if ((taken > 0 || !first_free) && sum + risks[index] > room) {
				break;
			}
			sum += risks[index];
			taken++;
		}
		return(taken);
	}

	/// Adds a sent defender, or re-sends a member that was home. False when the group is full.
	inline bool Add_Member(Incident & incident, int id, int post_x, int post_y, int risk, int answer)
	{
		int const at = Find_Member(incident, id);
		if (at >= 0) {
			Member & member = incident.Group[at];
			member.Answer = answer;
			member.Risk = risk;
			member.State = MEMBER_OUT;
			return(true);
		}
		if ((int)incident.Group.size() >= MAX_MEMBERS) {
			return(false);
		}
		Member member;
		member.Id = id;
		member.PostX = post_x;
		member.PostY = post_y;
		member.Answer = answer;
		member.Risk = risk;
		member.State = MEMBER_OUT;
		incident.Group.push_back(member);
		return(true);
	}

	/// Begins an answer of this stage: the risk sent with it is added by Count_Sent.
	inline void Begin_Answer(Incident & incident, int stage, int frame, Values const & values)
	{
		incident.Stage = stage;
		incident.Answers++;
		incident.AnswerRisk = 0;
		incident.AnswerLost = 0;
		incident.NextCall = frame + values.Delay;
	}

	inline void Count_Sent(Incident & incident, int risk)
	{
		incident.AnswerRisk += risk;
		incident.Here.Sent++;
		incident.Total.Sent++;
	}

	inline void Count_Call(Incident & incident, int frame, Values const & values)
	{
		incident.Here.Calls++;
		incident.Total.Calls++;
		incident.NextCall = frame + values.Delay;
	}

	/// A member died. beyond: it was further than the leash from the base centre.
	inline void Member_Lost(Incident & incident, int index, bool beyond)
	{
		Member const member = incident.Group[index];
		incident.LostRisk += member.Risk;
		if (member.Answer != 0 && member.Answer == incident.Answers) {
			incident.AnswerLost += member.Risk;
		}
		incident.Here.Lost++;
		incident.Total.Lost++;
		if (beyond) {
			incident.Here.Beyond++;
			incident.Total.Beyond++;
		}
		incident.Group.erase(incident.Group.begin() + index);
	}

	/// The cell distance the game uses (the longer axis plus half the shorter).
	inline int Cell_Distance(int dx, int dy)
	{
		dx = dx < 0 ? -dx : dx;
		dy = dy < 0 ? -dy : dy;
		return(dx > dy ? dx + dy / 2 : dy + dx / 2);
	}

	/// The place (x, y) pulled in along the line from the centre to at most leash cells from it.
	inline void Clamp_To_Leash(int center_x, int center_y, int & x, int & y, int leash)
	{
		int const dx = x - center_x;
		int const dy = y - center_y;
		int const distance = Cell_Distance(dx, dy);
		if (distance <= leash || distance == 0) {
			return;
		}
		x = center_x + (int)((int64_t)dx * leash / distance);
		y = center_y + (int)((int64_t)dy * leash / distance);
	}

	/// What the free-army filter is asked about one of the house's units or infantry.
	struct DraftFacts
	{
		bool Recruitable = true;	// IsTeamRecruitable and IsAutocreateRecruitable (King of the Hill, the scout)
		bool InTeam = false;
		bool TeamDefence = false;	// its team is a base-defence team
		bool Hunting = false;		// on a hunt of its own (an army on the march without a team)
		bool OtherJob = false;		// harvester, engineer, agent, thief, capturer, deploys to fire
		bool Armed = false;
		bool HoldingHill = false;
	};

	/// May the unit be drafted? Never a marked unit, a member of a team other than a base-defence team (a team that
	/// is still forming is dissolved first by Suspends), or a hunter.
	inline bool Draftable(DraftFacts const & facts)
	{
		if (!facts.Recruitable || !facts.Armed || facts.OtherJob || facts.Hunting || facts.HoldingHill) {
			return(false);
		}
		return(!facts.InTeam || facts.TeamDefence);
	}

	/// Is a team dissolved to free its members for a call? Only one still forming: never one launched (on its way to
	/// an attack) and never a base-defence team.
	inline bool Suspends(int priority, int suspend_priority, bool launched, bool defence)
	{
		return(priority < suspend_priority && !launched && !defence);
	}

	/// Does the first call of an incident dissolve the house's teams still forming? Only when the risk it may draft
	/// (able_risk) falls short of what it wants; later calls never do, so attack teams can fill during an incident.
	inline bool Suspend_Due(int calls_before, int want, int able_risk)
	{
		return(calls_before == 0 && want > 0 && able_risk < want);
	}

	/// May a unit whose weapon does verses_percent of its damage to the attacker's armour (the Verses table, whole
	/// percent) answer it? Only at line percent or more (AIDefenceHurt), so buggies are not sent against Titans; never at 0.
	inline bool Hurts_Enough(int verses_percent, int line)
	{
		return(verses_percent > 0 && verses_percent >= line);
	}

	/// After a call's pick: hold at the defences when nobody was sent and the answer was lost, or when the attacker is
	/// seen and no free unit can hurt it (able: the candidates that can).
	inline bool Hold_After_Pick(int sent, bool lost, bool dark, int able)
	{
		return(sent == 0 && (lost || (!dark && able == 0)));
	}

	enum UnitHitType
	{
		UNIT_HIT_INCIDENT = 0,	// the hit goes into the incident, as a hit on a building does
		UNIT_HIT_NONE = 1,		// an incident is open: no answer of the old routine beside it
		UNIT_HIT_OLD = 2,		// the reach-limited old routine answers (a unit far out, an aircraft)
	};

	/// What a hit on one of the house's own units (a fleeing harvester aside) gets. within_leash: the unit is within
	/// the leash of the base centre.
	inline int Unit_Hit_Answer(bool ground_attacker, bool within_leash, bool incident_open)
	{
		if (!ground_attacker) {
			return(UNIT_HIT_OLD);
		}
		if (within_leash) {
			return(UNIT_HIT_INCIDENT);
		}
		return(incident_open ? UNIT_HIT_NONE : UNIT_HIT_OLD);
	}

	/// The armour to build counters against while the house holds: the one with the most risk among the attackers it
	/// saw; -1 when it saw none (then nothing is built: the armour of an unseen shooter is not known).
	inline int Counter_Armor(int const * seen_risk, int count)
	{
		int best = -1;
		for (int index = 0; index < count; index++) {
			if (seen_risk[index] > 0 && (best < 0 || seen_risk[index] > seen_risk[best])) {
				best = index;
			}
		}
		return(best);
	}

	/// How well a weapon answers an armour: its warhead's modifier as a whole percent times its damage.
	inline int Counter_Score(int modifier_percent, int damage)
	{
		if (modifier_percent <= 0 || damage <= 0) {
			return(0);
		}
		int64_t const score = (int64_t)modifier_percent * damage;
		return(score > INT_MAX ? INT_MAX : (int)score);
	}

	/*
	 * The attack lock. While a house holds fewer base-defence teams than its minimum it may pick only defence teams.
	 * For a "new" house the lock is gone for the rest of the match once the minimum has been reached (lock_off).
	 */
	inline bool Attacks_Locked(bool rule_on, int teams, int minimum, bool new_house, bool lock_off)
	{
		if (!rule_on || teams >= minimum) {
			return(false);
		}
		return(!(new_house && lock_off));
	}

	/// Notes the defence-team count of a "new" house; true when this reached the minimum for the first time.
	inline bool Note_Defence_Teams(Incident & incident, int teams, int minimum, int frame)
	{
		if (incident.LockOff || teams < minimum) {
			return(false);
		}
		incident.LockOff = true;
		incident.LockOffFrame = frame;
		return(true);
	}

	inline int Find_Raid(Incident const & incident, int harvester)
	{
		for (int index = 0; index < (int)incident.Raids.size(); index++) {
			if (incident.Raids[index].Harvester == harvester) {
				return(index);
			}
		}
		return(-1);
	}

	/// Opens a raid on the harvester; its index, or -1 when the list is full.
	inline int Open_Raid(Incident & incident, int harvester, int shooter, int place_x, int place_y, int shot_x, int shot_y, int frame)
	{
		if ((int)incident.Raids.size() >= MAX_RAIDS) {
			return(-1);
		}
		Raid raid;
		raid.Harvester = harvester;
		raid.Shooter = shooter;
		raid.PlaceX = place_x;
		raid.PlaceY = place_y;
		raid.ShotX = shot_x;
		raid.ShotY = shot_y;
		raid.HomeX = -1;	// set when it flees
		raid.HomeY = -1;
		raid.Opened = frame;
		raid.LastHit = frame;
		incident.Raids.push_back(raid);
		incident.Harv.Raids++;
		return((int)incident.Raids.size() - 1);
	}

	/// What the house tick knows about a raid's shooter.
	struct ShooterFacts
	{
		bool Gone = false;		// dead, deleted or no longer an enemy
		int Cells = 0;			// how far it has moved from where it last fired
		int SeenFrame = -1;		// the frame the house's vision last marked it (-1: never)
	};

	/// May a fleeing harvester go back to work? Not before Quiet frames without a hit; then once the shooter is gone,
	/// has been seen to leave (in the house's sight now, more than Clear cells from where it last fired), or has been
	/// out of the house's sight for Quiet frames. Where an unseen shooter is does not count.
	inline bool Raid_Calm(Raid const & raid, int frame, ShooterFacts const & shooter, Values const & values)
	{
		if (raid.State != RAID_FLEE || frame - raid.LastHit < values.Quiet) {
			return(false);
		}
		bool const seen_now = shooter.SeenFrame >= 0 && frame - shooter.SeenFrame <= SEEN_FRAMES;
		if (shooter.Gone || (seen_now && shooter.Cells > values.Clear)) {
			return(true);
		}
		return(shooter.SeenFrame < 0 || frame - shooter.SeenFrame >= values.Quiet);
	}

	/// Is a raid over: back at work and no hit for the window?
	inline bool Raid_Over(Raid const & raid, int frame, Values const & values)
	{
		return(raid.State == RAID_BACK && frame - raid.LastHit > values.Window);
	}

	/// How many escorts a raid calls (once per raid, and only for a shooter the escort can fight).
	inline int Escort_Want(Raid const & raid, bool ground_shooter, Values const & values)
	{
		if (raid.EscortCalled || !ground_shooter) {
			return(0);
		}
		return(std::clamp(values.Escort, 0, MAX_ESCORTS));
	}

	/*
	 * The saved record (tag DFNC of the memory block): a version word, then the fields in a fixed order. Frames
	 * are full frame numbers; members and attackers are object IDs.
	 */
	inline void Write(Incident const & incident, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		out.Put_Int(incident.Number);
		out.Put_Int(incident.Open ? 1 : 0);
		out.Put_Int(incident.Opened);
		out.Put_Int(incident.LastHit);
		out.Put_Int(incident.NextCall);
		out.Put_Int(incident.Stage);
		out.Put_Int(incident.Answers);
		out.Put_Int(incident.CapLifted ? 1 : 0);
		out.Put_Int(incident.AnswerRisk);
		out.Put_Int(incident.AnswerLost);
		out.Put_Int(incident.LostRisk);
		out.Put_Int(incident.Anchor);
		out.Put_Int(incident.DarkX);
		out.Put_Int(incident.DarkY);
		out.Put_Int(incident.DarkFrame);
		out.Put_Int(incident.CounterArmor);
		for (Counts const * counts : { &incident.Here, &incident.Total }) {
			out.Put_Int(counts->Incidents);
			out.Put_Int(counts->Calls);
			out.Put_Int(counts->Sent);
			out.Put_Int(counts->Lost);
			out.Put_Int(counts->Beyond);
		}
		AIBlock::Put_Keys(out, incident.Attackers);
		out.Put((uint32_t)incident.Group.size());
		for (Member const & member : incident.Group) {
			out.Put_Int(member.Id);
			out.Put_Int(member.PostX);
			out.Put_Int(member.PostY);
			out.Put_Int(member.Answer);
			out.Put_Int(member.Risk);
			out.Put_Int(member.State);
		}
		// Version 2.
		out.Put_Int(incident.LockOff ? 1 : 0);
		out.Put_Int(incident.LockOffFrame);
		out.Put_Int(incident.Harv.Raids);
		out.Put_Int(incident.Harv.Flights);
		out.Put_Int(incident.Harv.Escorts);
		out.Put_Int(incident.Harv.Backs);
		out.Put((uint32_t)incident.Raids.size());
		for (Raid const & raid : incident.Raids) {
			out.Put_Int(raid.Harvester);
			out.Put_Int(raid.Shooter);
			out.Put_Int(raid.PlaceX);
			out.Put_Int(raid.PlaceY);
			out.Put_Int(raid.ShotX);
			out.Put_Int(raid.ShotY);
			out.Put_Int(raid.HomeX);
			out.Put_Int(raid.HomeY);
			out.Put_Int(raid.Opened);
			out.Put_Int(raid.LastHit);
			out.Put_Int(raid.State);
			out.Put_Int(raid.EscortCalled ? 1 : 0);
			out.Put((uint32_t)raid.Escort.size());
			for (Guard const & guard : raid.Escort) {
				out.Put_Int(guard.Id);
				out.Put_Int(guard.PostX);
				out.Put_Int(guard.PostY);
			}
		}
	}

	/// Reads what Write wrote. False (and the record empty) if the bytes are short or the version unknown.
	inline bool Read(Incident & incident, AIBlock::Reader & in)
	{
		incident = Incident{};
		uint32_t version = 0;
		int open = 0;
		int lifted = 0;
		bool ok = in.Get(version) && version >= 1;
		ok = ok && in.Get_Int(incident.Number) && in.Get_Int(open) && in.Get_Int(incident.Opened) &&
			in.Get_Int(incident.LastHit) && in.Get_Int(incident.NextCall) && in.Get_Int(incident.Stage) &&
			in.Get_Int(incident.Answers) && in.Get_Int(lifted) && in.Get_Int(incident.AnswerRisk) &&
			in.Get_Int(incident.AnswerLost) && in.Get_Int(incident.LostRisk) && in.Get_Int(incident.Anchor) &&
			in.Get_Int(incident.DarkX) && in.Get_Int(incident.DarkY) && in.Get_Int(incident.DarkFrame) &&
			in.Get_Int(incident.CounterArmor);
		for (Counts * counts : { &incident.Here, &incident.Total }) {
			ok = ok && in.Get_Int(counts->Incidents) && in.Get_Int(counts->Calls) && in.Get_Int(counts->Sent) &&
				in.Get_Int(counts->Lost) && in.Get_Int(counts->Beyond);
		}
		ok = ok && AIBlock::Get_Keys(in, incident.Attackers);
		uint32_t members = 0;
		ok = ok && in.Get(members) && members <= (uint32_t)MAX_MEMBERS;
		for (uint32_t index = 0; ok && index < members; index++) {
			Member member;
			ok = in.Get_Int(member.Id) && in.Get_Int(member.PostX) && in.Get_Int(member.PostY) &&
				in.Get_Int(member.Answer) && in.Get_Int(member.Risk) && in.Get_Int(member.State);
			if (ok) {
				incident.Group.push_back(member);
			}
		}
		if (ok && version >= 2) {
			int lock_off = 0;
			ok = in.Get_Int(lock_off) && in.Get_Int(incident.LockOffFrame) && in.Get_Int(incident.Harv.Raids) &&
				in.Get_Int(incident.Harv.Flights) && in.Get_Int(incident.Harv.Escorts) && in.Get_Int(incident.Harv.Backs);
			incident.LockOff = lock_off != 0;
			uint32_t raids = 0;
			ok = ok && in.Get(raids) && raids <= (uint32_t)MAX_RAIDS;
			for (uint32_t index = 0; ok && index < raids; index++) {
				Raid raid;
				int called = 0;
				uint32_t escorts = 0;
				ok = in.Get_Int(raid.Harvester) && in.Get_Int(raid.Shooter) && in.Get_Int(raid.PlaceX) && in.Get_Int(raid.PlaceY) &&
					in.Get_Int(raid.ShotX) && in.Get_Int(raid.ShotY) && in.Get_Int(raid.HomeX) && in.Get_Int(raid.HomeY) && in.Get_Int(raid.Opened) && in.Get_Int(raid.LastHit) &&
					in.Get_Int(raid.State) && in.Get_Int(called) && in.Get(escorts) && escorts <= (uint32_t)MAX_ESCORTS;
				raid.EscortCalled = called != 0;
				for (uint32_t at = 0; ok && at < escorts; at++) {
					Guard guard;
					ok = in.Get_Int(guard.Id) && in.Get_Int(guard.PostX) && in.Get_Int(guard.PostY);
					if (ok) {
						raid.Escort.push_back(guard);
					}
				}
				if (ok) {
					incident.Raids.push_back(raid);
				}
			}
		}
		if (!ok) {
			incident = Incident{};
			return(false);
		}
		incident.Open = open != 0;
		incident.CapLifted = lifted != 0;
		return(true);
	}

	/// The record's part of the frame check: a function of its contents alone, 0 for an empty record.
	inline uint32_t Digest(Incident const & incident)
	{
		if (incident.Number == 0 && !incident.Open && incident.Group.empty() && incident.Total.Calls == 0 && !incident.LockOff &&
				incident.Raids.empty() && incident.Harv.Raids == 0) {
			return(0);
		}
		AIBlock::Writer out;
		Write(incident, out);
		uint32_t digest = 0x44464E43u;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at] | ((uint32_t)out.Bytes[at + 1] << 8) |
				((uint32_t)out.Bytes[at + 2] << 16) | ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1 : digest);
	}
}
