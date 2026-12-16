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
#include <cstdint>
#include <vector>

/*
 * Stage 4 of the computer-player overhaul, waves that gather and fight (modernization/docs/_triage/plan-ai-overhaul-v2.md),
 * free of engine types so that tests/aiarmy runs it alone. The teams of one attack join an army: it gathers at a rally
 * point at home, marches to staging points short of the target (one per route of at most RouteCap ground units),
 * leaves when about ArrivePercent of its units have arrived or a timeout passes, weighs itself against the defences seen
 * near the target, and takes the last leg in hops that wait for the group before its teams run their scripts. The record
 * is the ARMY record of the computer memory block (aimemory.h). Whole numbers only.
 */
namespace AIArmy
{
	constexpr uint32_t RECORD_VERSION = 3;	// 2: the fight, the raid, the sensor (step 2); 3: the bound on turning away and the
											// answer's budget; an older record (never shipped) loads empty
	constexpr int MAX_TEAMS = 16;		// teams one army holds; a team beyond it launches on its own
	constexpr int MAX_UNITS = 64;		// ground units one army keeps track of
	constexpr int MAX_ROUTES = 4;
	constexpr int MAX_HISTORY = 32;		// armies that arrived, kept for the match summary (the oldest goes first)

	// The rules values (RulesClass::Army); see rules.cpp for the keys. Frames and cells.
	struct Values
	{
		int RouteCap = 12;			// ground units on one route (the movement test: 16 did not jam, so the plan's upper value)
		int HomeDistance = 6;		// cells from home toward the target of the home rally point
		int StageDistance = 25;		// cells short of the target of the staging point (plan: 20 to 30)
		int RouteSpread = 8;		// cells between the staging points of two routes, across the line to the target
		int ArrivePercent = 70;		// share of the units that must have arrived before the army leaves a point
		int ArriveCells = 4;		// a unit this close to its point has arrived
		int JoinWait = 900;			// frames the army waits at home for more teams after it was made
		int HomeWait = 2400;		// frames at home after which it leaves with what has arrived
		int StageWait = 1500;		// frames after half the units reached the staging point after which it leaves (the movement test, 16
									// units over 150 cells: half in at 2,571 frames, 70 % at 3,079, the last at 4,168)
		int MarchWait = 6000;		// frames after leaving home after which it leaves the staging point in any case
		int DeadlineGather = 1050;	// ai-89: frames the first-wave deadline lets the army gather at home (it leaves sooner once
									// ArrivePercent have arrived); 0 leaves at once, as stage 4 did
		int HopCells = 7;			// cells of one hop of the last leg (plan: 6 to 8)
		int HopWait = 450;			// frames a hop waits for the group at most
		int StrikeCells = 10;		// the hops end this close to the target; the teams' scripts take over
		int Jitter = 3;				// cells of variation of a rally or staging point, from the shared random numbers
		int JitterFrames = 150;		// frames of variation of a leaving time
		int Outmatch = 100;			// percent: defences seen worth this share of the wave or more outmatch it (plan: 1.5 to 1;
									// ai-567 tuning: 100, a wave no longer goes in against defences worth more than itself)
		int DefenceRadius = 12;		// cells around the target whose defences count
		int OutmatchWait = 3000;	// frames an outmatched army waits for more teams before it picks another target or goes home
		int OutmatchRecheck = 90;	// frames between two strength checks of an army that waits outmatched (teams join it)
		int MaxTurns = 1;			// times one army may turn away from an outmatched target (home, or to another target);
									// after that its teams go to their scripts (ARMYRELEASE why=outmatched_cap)
		int AnswerCells = 10;		// a shooter seen this close is answered (the wave's leash while it waits)
		int HitMemory = 150;		// frames a hit counts as "shot at"

		// The fight at the target (step 2, "targets with a leash").
		int LeashCells = 10;		// a unit target farther than this from the wave's anchor is never chased (plan: about 10)
		int ModeHold = 300;			// frames the wave stays in a mode (buildings or units) before it may switch again
		int TargetBonus = 25;		// percent added to the score of the current target
		int QuarterPercent = 25;	// switch to units when they would kill this share of the wave before the building falls
		int BlockCells = 2;			// an armed enemy this close to the line from the wave to its building blocks its path
		int ProbePercent = 33;		// share of the wave sent toward fire from out of sight
		int ProbeTime = 450;		// frames a probe looks before it comes back
		int FollowCells = 24;		// a cleared target: the next known building this close to the anchor is taken
		int FightTime = 4500;		// frames of fight after which the teams' scripts take over in any case (a team ready at home
									// ends the fight sooner: it makes the next army)
		int FightMin = 3000;		// frames of fight before a team ready at home may end it
		int ScoreDefence = 300;		// kind values of a building target
		int ScoreFactory = 200;
		int ScoreEconomy = 150;
		int ScoreYard = 50;			// the construction yard comes late ...
		int ScoreYardSteamroller = 250;	// ... except for Steamroller
		int ScoreOther = 100;

		// The raid while it gathers, the news, the styles, the sensor.
		int RaidSize = 4;			// ground units at most of a team that may raid (ai-567 tuning: 3 to 4, the staged small teams hold 4)
		int RaidTime = 3000;		// frames a raid is led before its script takes over
		int NewsFactory = 200;		// credits of defence allowed per factory seen, per 1,000 frames since the base was last seen
		int NewsAgeCap = 6000;		// frames of age the allowance stops growing at
		int NewsWait = 900;			// frames an army that the belief outmatches waits at home for one more team
		int RusherJoinWait = 0;		// frames Rusher's first army waits for more teams (its first wave is small and early)
		int UrbanistWaitPercent = 200;	// Urbanist's home waits, percent of the others'
		int Sensor = 1;				// an army against a (possibly) cloaked base takes a mobile sensor along
		int SensorSpare = 4;		// cells inside the sensor's reach of the target that it deploys at
		int SensorSafe = 2;			// cells beyond the reach of the defences seen that it deploys at
	};

	enum : int { PHASE_NONE = 0, PHASE_HOME = 1, PHASE_MARCH = 2, PHASE_WAIT = 3, PHASE_HOP = 4, PHASE_FIGHT = 5 };

	// What the wave fights at the target.
	enum : int { MODE_BUILDINGS = 0, MODE_UNITS = 1 };

	// Kinds of a building target.
	enum : int { KIND_OTHER = 0, KIND_DEFENCE = 1, KIND_FACTORY = 2, KIND_ECONOMY = 3, KIND_YARD = 4 };

	// The army's sensor (one per house at a time).
	enum : int { SENSOR_NONE = 0, SENSOR_WANTED = 1, SENSOR_BUILT = 2, SENSOR_HELD = 3, SENSOR_DEPLOYED = 4 };

	// What a hit while the army marches or waits asks of the next update.
	enum : int { SHOT_NONE = 0, SHOT_EARLY = 1, SHOT_RETREAT = 2 };

	// What a hit on a unit of a marching or waiting army does (Hit_Reaction).
	enum : int { HIT_NONE = 0, HIT_ANSWER = 1, HIT_EARLY = 2, HIT_RETREAT = 3 };

	// The step of an army that waits outmatched at its staging point (Wait_Step).
	enum : int { STEP_STAY = 0, STEP_RECHECK = 1, STEP_SHOT = 2, STEP_TIMEOUT = 3 };

	// Where an outmatched army turns when it stops waiting (Turn_Away).
	enum : int { TURN_RETARGET = 0, TURN_HOME = 1, TURN_RELEASE = 2 };

	struct Unit
	{
		int Id = -1;		// AbstractClass::ID
		int Route = 0;
		int Arrived = -1;	// frame it reached its current point, -1 not yet
		int Probe = 0;		// 1 while it looks for fire from out of sight
	};

	struct Army
	{
		int Id = -1;
		int Phase = PHASE_NONE;
		int Made = -1;				// frame the army was made (or came home to wait again)
		int PhaseAt = -1;			// frame the current phase began
		int Left = -1;				// frame it left home
		int TargetX = -1;
		int TargetY = -1;
		int TargetOwner = -1;		// house slot of the target's owner, -1 a guessed start
		int HomeX = 0;				// the home rally point
		int HomeY = 0;
		int Routes = 0;
		int StageX[MAX_ROUTES] = {};
		int StageY[MAX_ROUTES] = {};
		int Hop = 0;				// hops ordered on the last leg
		int Hops = 0;				// hops the last leg takes
		int LeaveAt = -1;			// frame chosen to leave the current point, -1 none yet
		int FirstArrive = -1;		// frame the first unit reached the current point
		int Value = 0;				// the wave at the last strength check, credits
		int Defence = 0;			// the defences seen near the target then
		int CheckAt = -1;			// frame of the last strength check
		int WaitSince = -1;
		int HitAt = -1;				// frame of the last hit by an enemy
		int HitBy = -1;				// the shooter's AbstractClass::ID
		int Shot = SHOT_NONE;
		int GoNow = 0;				// the first-wave deadline asked it to leave home: the frame it asked (ai-567; 1 in a record
									// written before, which leaves at once), 0 none
		int Sent = 0;				// ground units when it left home
		int Mode = MODE_BUILDINGS;	// the fight: buildings or units
		int ModeAt = -1;			// frame the mode began
		int Focus = -1;				// AbstractClass::ID of the building it fights (or last fought)
		int AnchorX = -1;			// the leash's centre: the building it fights, or where the hops ended
		int AnchorY = -1;
		int FightAt = -1;			// frame the fight began
		int Switches = 0;			// mode switches of this army
		int ProbeUntil = -1;		// frame a probe toward unseen fire ends
		int ProbeX = -1;
		int ProbeY = -1;
		int NewsWaited = 0;			// 1 once the belief made it wait for one more team
		int Belief = 0;				// what it believed of the target's defence when it left home
		int Turns = 0;				// times it turned away from an outmatched target (home or to another target)
		int AnswerAt = -1;			// frame it last answered a shooter on the march or while it waited
		int AnswerBy = -1;			// that shooter's AbstractClass::ID
		std::vector<int> Teams;		// TeamClass::AttackKey of each team it holds, in the order they joined
		std::vector<Unit> Units;	// its ground units, in the order they were first seen
	};

	struct Done
	{
		int Id = -1;
		int Left = -1;		// frame it left home
		int Arrived = -1;	// frame its teams were let go at the target
		int Size = 0;		// ground units when it left home
		int Present = 0;	// ground units at the last hop point then
		int Spread = -1;	// frames between the first and the last unit to reach the last hop point, -1 none reached it
		int Switches = 0;	// mode switches in its fight
	};

	struct Record
	{
		int NextId = 0;
		int GoNextAt = -1;		// frame the deadline came with no army at home: an army made within a few frames leaves at once
		Army Now;
		std::vector<Done> History;
		int Checks = 0;			// strength checks
		int Waits = 0;			// checks that found it outmatched
		int Answers = 0;		// shooters answered while it marched or waited
		int Early = 0;			// staging points left early under fire
		int Retreats = 0;		// armies that went home to wait for more
		int Retargets = 0;		// armies that picked another target
		// Step 2.
		int Sent = 0;			// armies that left home
		int Switches = 0;		// mode switches in fights
		int Probes = 0;			// parts of a wave sent toward fire from out of sight
		int RaidKey = -1;		// TeamClass::AttackKey of the raid led now, -1 none
		int RaidTarget = -1;	// AbstractClass::ID of its economic target
		int RaidAt = -1;		// frame it was sent
		int RaidArmy = -1;		// the army it was sent beside (one raid per army)
		int Raids = 0;
		int SensorState = SENSOR_NONE;
		int SensorType = -1;	// heap index of the unit type ordered (SENSOR_WANTED)
		int SensorId = -1;		// AbstractClass::ID of the unit built or held
		int SensorArmy = -1;	// the army it goes with
		int SensorX = -1;		// the cell it deploys on
		int SensorY = -1;
		int SensorOrders = 0;	// sensors ordered from a factory
		int SensorTaken = 0;	// sensors taken along
		int SensorDeploys = 0;
		int Caps = 0;			// armies whose teams went to their scripts after MaxTurns (outmatched once more)
	};

	/// The whole square root of a non-negative number, rounded down.
	inline int Isqrt(int64_t value)
	{
		if (value <= 0) {
			return(0);
		}
		int64_t root = 0;
		int64_t bit = (int64_t)1 << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= root + bit) {
				value -= root + bit;
				root = (root >> 1) + bit;
			} else {
				root >>= 1;
			}
			bit >>= 2;
		}
		return((int)root);
	}

	/// The straight distance between two cells, rounded down.
	inline int Straight(int x1, int y1, int x2, int y2)
	{
		int64_t const dx = x2 - x1;
		int64_t const dy = y2 - y1;
		return(Isqrt(dx * dx + dy * dy));
	}

	/// The point cells along the straight line from (fx,fy) toward (tx,ty); the end point itself when it is nearer.
	inline void Toward(int fx, int fy, int tx, int ty, int cells, int & x, int & y)
	{
		int const length = Straight(fx, fy, tx, ty);
		if (length <= 0 || cells >= length) {
			x = tx;
			y = ty;
			return;
		}
		cells = std::max(0, cells);
		x = fx + (int)((int64_t)(tx - fx) * cells / length);
		y = fy + (int)((int64_t)(ty - fy) * cells / length);
	}

	/// How many routes ground units take: one per cap units, at most MAX_ROUTES.
	inline int Route_Count(int ground, int cap)
	{
		cap = std::max(1, cap);
		return(std::clamp((ground + cap - 1) / cap, 1, MAX_ROUTES));
	}

	/// Which side of the line to the target route r takes, in steps of RouteSpread: 0, +1, -1, +2.
	inline int Route_Side(int route)
	{
		static int const sides[MAX_ROUTES] = { 0, 1, -1, 2 };
		return(sides[std::clamp(route, 0, MAX_ROUTES - 1)]);
	}

	/// The staging point of route r: distance cells short of the target on the line from home, moved side * spread
	/// cells across that line.
	inline void Stage_Point(int hx, int hy, int tx, int ty, int distance, int route, int spread, int & x, int & y)
	{
		Toward(tx, ty, hx, hy, distance, x, y);
		int const side = Route_Side(route);
		int const length = Straight(hx, hy, tx, ty);
		if (side == 0 || length <= 0) {
			return;
		}
		// Across the line: (-dy, dx) scaled to spread cells.
		int64_t const dx = tx - hx;
		int64_t const dy = ty - hy;
		x += (int)(-dy * spread * side / length);
		y += (int)(dx * spread * side / length);
	}

	/// The route of the index-th unit: round the routes in turn, so every route gets a share of each kind.
	inline int Route_Of(int index, int routes)
	{
		return(routes <= 1 ? 0 : index % routes);
	}

	// Does an army count an object's owner as an enemy? Not an ally, and outside the campaign not a passive house (the
	// civilians): their people, vehicles and structures are no wave target, fight focus or raid, as for every target scan.
	inline bool Enemy_Owner(bool allied, bool passive_owner, bool campaign)
	{
		return(!allied && (campaign || !passive_owner));
	}

	inline bool Arrived_Enough(int arrived, int count, int percent)
	{
		return(count > 0 && (int64_t)arrived * 100 >= (int64_t)count * std::clamp(percent, 0, 100));
	}

	/// Clearly outmatched: the defences seen are worth percent of the wave or more (and some defence was seen).
	inline bool Outmatched(int wave, int defence, int percent)
	{
		return(defence > 0 && (int64_t)defence * 100 >= (int64_t)std::max(0, wave) * std::max(1, percent));
	}

	/// Hops on the last leg: enough of hop cells to bring the longest route (distance cells) within strike cells; 0
	/// when it already is.
	inline int Hops_For(int distance, int hop, int strike)
	{
		int const leg = distance - std::max(0, strike);
		if (leg <= 0) {
			return(0);
		}
		hop = std::max(1, hop);
		return((leg + hop - 1) / hop);
	}

	/// The point of hop k of hops on a route from its staging point (sx,sy) toward the target: k/hops of the way to the
	/// spot strike cells short of the target.
	inline void Hop_Point(int sx, int sy, int tx, int ty, int strike, int k, int hops, int & x, int & y)
	{
		int const length = Straight(sx, sy, tx, ty);
		int const leg = length - std::max(0, strike);
		if (leg <= 0 || hops <= 0) {
			x = sx;
			y = sy;
			return;
		}
		k = std::clamp(k, 0, hops);
		Toward(sx, sy, tx, ty, (int)((int64_t)leg * k / hops), x, y);
	}

	/// The frame by which the nth unit had arrived (n from 1), -1 when fewer have.
	inline int Nth_Arrival(std::vector<Unit> const & units, int n)
	{
		std::vector<int> frames;
		for (Unit const & unit : units) {
			if (unit.Arrived >= 0) {
				frames.push_back(unit.Arrived);
			}
		}
		if (n <= 0 || n > (int)frames.size()) {
			return(-1);
		}
		std::sort(frames.begin(), frames.end());
		return(frames[n - 1]);
	}

	/// Frames between the first and the last arrival (-1 for none).
	inline int Spread(std::vector<Unit> const & units)
	{
		int first = -1;
		int last = -1;
		for (Unit const & unit : units) {
			if (unit.Arrived < 0) {
				continue;
			}
			first = first < 0 ? unit.Arrived : std::min(first, unit.Arrived);
			last = std::max(last, unit.Arrived);
		}
		return(first < 0 ? -1 : last - first);
	}

	inline int Arrived_Count(std::vector<Unit> const & units)
	{
		int count = 0;
		for (Unit const & unit : units) {
			count += unit.Arrived >= 0 ? 1 : 0;
		}
		return(count);
	}

	/// Starts a new point: no unit has arrived, no leaving time chosen.
	inline void New_Point(Army & army, int phase, int frame)
	{
		army.Phase = phase;
		army.PhaseAt = frame;
		army.LeaveAt = -1;
		army.FirstArrive = -1;
		for (Unit & unit : army.Units) {
			unit.Arrived = -1;
		}
	}

	/// Notes that a unit reached its point at frame (once).
	inline void Note_Arrival(Army & army, int index, int frame)
	{
		if (index < 0 || index >= (int)army.Units.size() || army.Units[index].Arrived >= 0) {
			return;
		}
		army.Units[index].Arrived = frame;
		if (army.FirstArrive < 0) {
			army.FirstArrive = frame;
		}
	}

	/// The route a unit that joins late takes: the one with the fewest units.
	inline int Least_Route(Army const & army)
	{
		int best = 0;
		int best_count = -1;
		for (int route = 0; route < std::max(1, army.Routes); route++) {
			int count = 0;
			for (Unit const & unit : army.Units) {
				count += unit.Route == route ? 1 : 0;
			}
			if (best_count < 0 || count < best_count) {
				best = route;
				best_count = count;
			}
		}
		return(best);
	}

	/// Is it time to leave home? The deadline's short gather is over or enough have arrived, or the join window has passed
	/// with enough units at the rally point, or the home wait is over.
	inline bool Home_Due(Army const & army, int frame, int count, Values const & values)
	{
		if (army.GoNow != 0) {
			// ai-567: a short gather at home, cut short once enough have arrived.
			return(frame - army.GoNow >= values.DeadlineGather || Arrived_Enough(Arrived_Count(army.Units), count, values.ArrivePercent));
		}
		if (frame - army.PhaseAt >= values.HomeWait) {
			return(true);
		}
		return(frame - army.Made >= values.JoinWait && Arrived_Enough(Arrived_Count(army.Units), count, values.ArrivePercent));
	}

	/// Is it time for the strength check at the staging point? Enough have arrived, or the stage wait after half of them
	/// arrived or the march wait is over, or a hit asked to leave early.
	inline bool Stage_Due(Army const & army, int frame, int count, Values const & values)
	{
		if (army.Shot == SHOT_EARLY) {
			return(true);
		}
		if (Arrived_Enough(Arrived_Count(army.Units), count, values.ArrivePercent)) {
			return(true);
		}
		int const half = Nth_Arrival(army.Units, (count + 1) / 2);
		if (half >= 0 && frame - half >= values.StageWait) {
			return(true);
		}
		return(frame - army.PhaseAt >= values.MarchWait);
	}

	/// Is the next hop due? Enough have reached this one, or its wait is over.
	inline bool Hop_Due(Army const & army, int frame, int count, Values const & values)
	{
		return(Arrived_Enough(Arrived_Count(army.Units), count, values.ArrivePercent) || frame - army.PhaseAt >= values.HopWait);
	}

	/// Was the army shot at within the hit memory?
	inline bool Engaged(Army const & army, int frame, Values const & values)
	{
		return(army.HitAt >= 0 && frame - army.HitAt <= values.HitMemory);
	}

	/// Does a unit of the army that has a target keep it at this step? A unit near its point (within the answer leash)
	/// fights what comes, as before. Away from it, on the march or while the army waits, a unit that answered a shooter
	/// keeps it while the army is shot at (engaged) and the target stands within the leash of the unit itself
	/// (target_distance in cells, -1 unknown), not of the staging point; otherwise it is recalled to its point.
	inline bool Keep_Target(int phase, bool engaged, int away_from_point, int target_distance, Values const & values)
	{
		int const leash = values.AnswerCells + values.ArriveCells;
		if (away_from_point <= leash) {
			return(true);
		}
		if (phase != PHASE_MARCH && phase != PHASE_WAIT) {
			return(false);
		}
		return(engaged && target_distance >= 0 && target_distance <= leash);
	}

	/// May the army answer shooter now? Never a shooter it still fights (last_engaged: a unit of the army still has the
	/// shooter it answered last as its target); at most one new answer per HitMemory frames, unless the shooter answered
	/// last is no longer fought (dead, or its answer recalled beyond the leash).
	inline bool Answer_Due(Army const & army, int frame, int shooter, bool last_engaged, Values const & values)
	{
		if (last_engaged && shooter == army.AnswerBy) {
			return(false);
		}
		if (army.AnswerAt < 0 || frame - army.AnswerAt >= values.HitMemory) {
			return(true);
		}
		return(!last_engaged && shooter != army.AnswerBy);
	}

	/// What a hit on a unit of the army does; only on the march or while it waits. A shooter seen before its shot and
	/// within AnswerCells of the hit unit is answered when an answer is due (else nothing). Any other hit counts only when
	/// the hit unit stands at its staging point (arrived, or within AnswerCells of it): on the march the army leaves the
	/// staging point early, while it waits it turns away. A hit far from the staging point changes nothing.
	inline int Hit_Reaction(int phase, bool seen, bool close, bool answer_due, bool near_point)
	{
		if (phase != PHASE_MARCH && phase != PHASE_WAIT) {
			return(HIT_NONE);
		}
		if (seen && close) {
			return(answer_due ? HIT_ANSWER : HIT_NONE);
		}
		if (!near_point) {
			return(HIT_NONE);
		}
		return(phase == PHASE_MARCH ? HIT_EARLY : HIT_RETREAT);
	}

	/// The step of an army that waits outmatched: a hit it could not answer turns it away; else a strength check every
	/// OutmatchRecheck frames (teams join it meanwhile); after OutmatchWait it turns away; else it stays.
	inline int Wait_Step(Army const & army, int frame, Values const & values)
	{
		if (army.Shot == SHOT_RETREAT) {
			return(STEP_SHOT);
		}
		if (army.CheckAt < 0 || frame - army.CheckAt >= std::max(1, values.OutmatchRecheck)) {
			return(STEP_RECHECK);
		}
		if (army.WaitSince < 0 || frame - army.WaitSince >= values.OutmatchWait) {
			return(STEP_TIMEOUT);
		}
		return(STEP_STAY);
	}

	/// Where an army that stops waiting outmatched turns. After MaxTurns turns its teams go to their scripts, so the cycle
	/// of home, march and wait is bounded; else to another found base it is not outmatched at (other_target; not when a
	/// hit sent it away), else home to wait for more teams.
	inline int Turn_Away(Army const & army, bool shot, bool other_target, Values const & values)
	{
		if (army.Turns >= std::max(0, values.MaxTurns)) {
			return(TURN_RELEASE);
		}
		return(!shot && other_target ? TURN_RETARGET : TURN_HOME);
	}

	inline bool Holds(Army const & army, int key)
	{
		if (army.Phase == PHASE_NONE || key < 0) {
			return(false);
		}
		return(std::find(army.Teams.begin(), army.Teams.end(), key) != army.Teams.end());
	}

	/// Is the team in an army that still gathers at home for the first time? Not one that came home again: its teams left.
	inline bool Gathers_Home(Army const & army, int key)
	{
		return(army.Phase == PHASE_HOME && army.Left < 0 && Holds(army, key));
	}

	/// Takes a unit that left its team off the army's list. False when the army did not have it.
	inline bool Drop_Unit(Army & army, int id)
	{
		for (auto unit = army.Units.begin(); unit != army.Units.end(); ++unit) {
			if (unit->Id == id) {
				army.Units.erase(unit);
				return(true);
			}
		}
		return(false);
	}

	/// Keeps an arrived army for the summary (the oldest goes when the list is full).
	inline void Add_Done(Record & record, Done const & done)
	{
		if ((int)record.History.size() >= MAX_HISTORY) {
			record.History.erase(record.History.begin());
		}
		record.History.push_back(done);
	}

	/// The median of whole numbers (for an even count the two middles averaged, rounded down), -1 for none.
	inline int Median(std::vector<int> values)
	{
		if (values.empty()) {
			return(-1);
		}
		std::sort(values.begin(), values.end());
		return((values[(values.size() - 1) / 2] + values[values.size() / 2]) / 2);
	}

	/// The kind value of a building target; the construction yard comes late except for Steamroller.
	inline int Kind_Value(int kind, bool steamroller, Values const & values)
	{
		switch (kind) {
			case KIND_DEFENCE: return(values.ScoreDefence);
			case KIND_FACTORY: return(values.ScoreFactory);
			case KIND_ECONOMY: return(values.ScoreEconomy);
			case KIND_YARD: return(steamroller ? values.ScoreYardSteamroller : values.ScoreYard);
			default: return(values.ScoreOther);
		}
	}

	/// The score of a target: its value (a building's kind value, a unit's threat to the wave) as far as the wave's
	/// weapons hurt it (verses: the engine's Verses table, whole percent, averaged over the wave), more for damage already
	/// done (health in percent), less for distance (cells) and for the defences seen around it (credits); the current
	/// target keeps a bonus so a kiting unit cannot flip the choice.
	inline int Score(int value, int verses, int health, int distance, int defence, bool current, Values const & values)
	{
		int64_t score = (int64_t)std::max(0, value) * std::clamp(verses, 0, 300) / 100;
		score += score * (100 - std::clamp(health, 0, 100)) / 200;
		score -= (int64_t)std::max(0, distance) * 10;
		score -= std::max(0, defence) / 50;
		if (current) {
			score += (score > 0 ? score : -score) * std::max(0, values.TargetBonus) / 100 + 1;
		}
		return((int)std::clamp<int64_t>(score, -1000000000, 1000000000));
	}

	/// Frames for damage of rate (thousandths of a hit point per frame) to take hp hit points; a large number for no rate.
	inline int Frames_To(int hp, int64_t rate)
	{
		if (rate <= 0) {
			return(1000000000);
		}
		return((int)std::min<int64_t>(1000000000, (int64_t)std::max(0, hp) * 1000 / rate));
	}

	/// Should the wave fight units? When they block its path, or when the units shooting it would kill the quarter of it
	/// (quarter_frames) before its building falls (building_frames).
	inline bool Want_Units(bool threats, int quarter_frames, int building_frames, bool blocked)
	{
		return(threats && (blocked || quarter_frames < building_frames));
	}

	/// The mode after this step: a switch only after the mode's minimum time (frame - mode_at >= hold).
	inline int Next_Mode(int mode, bool want_units, int frame, int mode_at, int hold)
	{
		int const want = want_units ? MODE_UNITS : MODE_BUILDINGS;
		if (want == mode || (mode_at >= 0 && frame - mode_at < hold)) {
			return(mode);
		}
		return(want);
	}

	/// May a team ready at home end the army's fight (its teams' scripts take over, the team makes the next army)? Only
	/// after FightMin frames of fight; before that it waits at home.
	inline bool Fight_Yields(Army const & army, int frame, Values const & values)
	{
		return(army.Phase == PHASE_FIGHT && army.FightAt >= 0 && frame - army.FightAt >= values.FightMin);
	}

	/// How many units of a wave go toward fire from out of sight: percent of them, at least one, never all of a wave
	/// of two or more.
	inline int Probe_Count(int members, int percent)
	{
		if (members <= 0) {
			return(0);
		}
		int const count = std::max(1, (int)((int64_t)members * std::clamp(percent, 0, 100) / 100));
		return(members >= 2 ? std::min(count, members - 1) : count);
	}

	/// What the house believes of a base's defence it cannot see now: the strength last seen, and an allowance for the
	/// factories it saw there that grows with the age of the sighting (to a cap).
	inline int Belief(int defence, int age, int factories, Values const & values)
	{
		int64_t const grown = (int64_t)std::max(0, factories) * std::max(0, values.NewsFactory) * std::clamp(age, 0, std::max(0, values.NewsAgeCap)) / 1000;
		return((int)std::min<int64_t>(1000000000, (int64_t)std::max(0, defence) + grown));
	}

	/// Should an army at home that is due to leave wait for one more team? Only once, only when the belief outmatches
	/// it, never on the deadline and never past a first-wave deadline still ahead (deadline -1: none).
	inline bool News_Wait(Army const & army, int wave, int belief, int frame, int deadline, Values const & values)
	{
		if (army.GoNow != 0 || army.NewsWaited != 0 || values.NewsWait <= 0 || !Outmatched(wave, belief, values.Outmatch)) {
			return(false);
		}
		return(deadline < 0 || frame + values.NewsWait <= deadline);
	}

	/// The point of a straight line from (fx,fy) to (tx,ty) nearest (px,py), and the distance to it in cells.
	inline int Line_Distance(int fx, int fy, int tx, int ty, int px, int py)
	{
		int64_t const dx = tx - fx;
		int64_t const dy = ty - fy;
		int64_t const length2 = dx * dx + dy * dy;
		if (length2 <= 0) {
			return(Straight(fx, fy, px, py));
		}
		int64_t t = (int64_t)(px - fx) * dx + (int64_t)(py - fy) * dy;
		t = std::clamp<int64_t>(t, 0, length2);
		int const nx = fx + (int)(dx * t / length2);
		int const ny = fy + (int)(dy * t / length2);
		return(Straight(nx, ny, px, py));
	}

	inline void Write(Record const & record, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		out.Put_Int(record.NextId);
		out.Put_Int(record.GoNextAt);
		Army const & army = record.Now;
		int const fields[] = { army.Id, army.Phase, army.Made, army.PhaseAt, army.Left, army.TargetX, army.TargetY, army.TargetOwner, army.HomeX,
			army.HomeY, army.Routes, army.Hop, army.Hops, army.LeaveAt, army.FirstArrive, army.Value, army.Defence, army.CheckAt, army.WaitSince,
			army.HitAt, army.HitBy, army.Shot, army.GoNow, army.Sent, army.Mode, army.ModeAt, army.Focus, army.AnchorX, army.AnchorY, army.FightAt,
			army.Switches, army.ProbeUntil, army.ProbeX, army.ProbeY, army.NewsWaited, army.Belief, army.Turns, army.AnswerAt, army.AnswerBy };
		for (int field : fields) {
			out.Put_Int(field);
		}
		for (int route = 0; route < MAX_ROUTES; route++) {
			out.Put_Int(army.StageX[route]);
			out.Put_Int(army.StageY[route]);
		}
		out.Put((uint32_t)army.Teams.size());
		for (int key : army.Teams) {
			out.Put_Int(key);
		}
		out.Put((uint32_t)army.Units.size());
		for (Unit const & unit : army.Units) {
			out.Put_Int(unit.Id);
			out.Put_Int(unit.Route);
			out.Put_Int(unit.Arrived);
			out.Put_Int(unit.Probe);
		}
		out.Put((uint32_t)record.History.size());
		for (Done const & done : record.History) {
			out.Put_Int(done.Id);
			out.Put_Int(done.Left);
			out.Put_Int(done.Arrived);
			out.Put_Int(done.Size);
			out.Put_Int(done.Present);
			out.Put_Int(done.Spread);
			out.Put_Int(done.Switches);
		}
		out.Put_Int(record.Checks);
		out.Put_Int(record.Waits);
		out.Put_Int(record.Answers);
		out.Put_Int(record.Early);
		out.Put_Int(record.Retreats);
		out.Put_Int(record.Retargets);
		int const more[] = { record.Sent, record.Switches, record.Probes, record.RaidKey, record.RaidTarget, record.RaidAt, record.RaidArmy, record.Raids,
			record.SensorState, record.SensorType, record.SensorId, record.SensorArmy, record.SensorX, record.SensorY, record.SensorOrders,
			record.SensorTaken, record.SensorDeploys, record.Caps };
		for (int field : more) {
			out.Put_Int(field);
		}
	}

	/// Reads what Write wrote. False (and the record empty) if the bytes are short or the version unknown.
	inline bool Read(Record & record, AIBlock::Reader & in)
	{
		record = Record{};
		uint32_t version = 0;
		bool ok = in.Get(version) && version == RECORD_VERSION && in.Get_Int(record.NextId) && in.Get_Int(record.GoNextAt);
		Army & army = record.Now;
		int * const fields[] = { &army.Id, &army.Phase, &army.Made, &army.PhaseAt, &army.Left, &army.TargetX, &army.TargetY, &army.TargetOwner,
			&army.HomeX, &army.HomeY, &army.Routes, &army.Hop, &army.Hops, &army.LeaveAt, &army.FirstArrive, &army.Value, &army.Defence,
			&army.CheckAt, &army.WaitSince, &army.HitAt, &army.HitBy, &army.Shot, &army.GoNow, &army.Sent, &army.Mode, &army.ModeAt, &army.Focus,
			&army.AnchorX, &army.AnchorY, &army.FightAt, &army.Switches, &army.ProbeUntil, &army.ProbeX, &army.ProbeY, &army.NewsWaited, &army.Belief,
			&army.Turns, &army.AnswerAt, &army.AnswerBy };
		for (int * field : fields) {
			ok = ok && in.Get_Int(*field);
		}
		for (int route = 0; ok && route < MAX_ROUTES; route++) {
			ok = in.Get_Int(army.StageX[route]) && in.Get_Int(army.StageY[route]);
		}
		uint32_t teams = 0;
		ok = ok && in.Get(teams) && teams <= (uint32_t)MAX_TEAMS;
		for (uint32_t index = 0; ok && index < teams; index++) {
			int key = -1;
			ok = in.Get_Int(key);
			if (ok) {
				army.Teams.push_back(key);
			}
		}
		uint32_t units = 0;
		ok = ok && in.Get(units) && units <= (uint32_t)MAX_UNITS;
		for (uint32_t index = 0; ok && index < units; index++) {
			Unit unit;
			ok = in.Get_Int(unit.Id) && in.Get_Int(unit.Route) && in.Get_Int(unit.Arrived) && in.Get_Int(unit.Probe);
			if (ok) {
				army.Units.push_back(unit);
			}
		}
		uint32_t history = 0;
		ok = ok && in.Get(history) && history <= (uint32_t)MAX_HISTORY;
		for (uint32_t index = 0; ok && index < history; index++) {
			Done done;
			ok = in.Get_Int(done.Id) && in.Get_Int(done.Left) && in.Get_Int(done.Arrived) && in.Get_Int(done.Size) && in.Get_Int(done.Present)
				&& in.Get_Int(done.Spread) && in.Get_Int(done.Switches);
			if (ok) {
				record.History.push_back(done);
			}
		}
		ok = ok && in.Get_Int(record.Checks) && in.Get_Int(record.Waits) && in.Get_Int(record.Answers) && in.Get_Int(record.Early)
			&& in.Get_Int(record.Retreats) && in.Get_Int(record.Retargets);
		int * const more[] = { &record.Sent, &record.Switches, &record.Probes, &record.RaidKey, &record.RaidTarget, &record.RaidAt, &record.RaidArmy,
			&record.Raids, &record.SensorState, &record.SensorType, &record.SensorId, &record.SensorArmy, &record.SensorX, &record.SensorY,
			&record.SensorOrders, &record.SensorTaken, &record.SensorDeploys, &record.Caps };
		for (int * field : more) {
			ok = ok && in.Get_Int(*field);
		}
		ok = ok && army.Phase >= PHASE_NONE && army.Phase <= PHASE_FIGHT && army.Routes >= 0 && army.Routes <= MAX_ROUTES;
		if (!ok) {
			record = Record{};
			return(false);
		}
		return(true);
	}

	inline bool Empty(Record const & record)
	{
		return(record.NextId == 0 && record.GoNextAt < 0 && record.Now.Phase == PHASE_NONE && record.History.empty() && record.Checks == 0
			&& record.Answers == 0 && record.Early == 0 && record.Retreats == 0 && record.Retargets == 0 && record.Sent == 0 && record.RaidKey < 0
			&& record.Raids == 0 && record.SensorState == SENSOR_NONE && record.SensorOrders == 0 && record.SensorTaken == 0
			&& record.Caps == 0);
	}

	/// The record's part of the frame check: a function of its contents alone, 0 for an empty record.
	inline uint32_t Digest(Record const & record)
	{
		if (Empty(record)) {
			return(0);
		}
		AIBlock::Writer out;
		Write(record, out);
		uint32_t digest = 0x41524D59u;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at] | ((uint32_t)out.Bytes[at + 1] << 8) |
				((uint32_t)out.Bytes[at + 2] << 16) | ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1 : digest);
	}
}
