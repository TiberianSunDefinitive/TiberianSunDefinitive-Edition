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
#include <deque>
#include <vector>

/*
 * The search record of a "new" computer house (stage 1a of modernization/docs/_triage/plan-ai-overhaul-v2.md) and
 * the rules that change it, free of engine types so that tests/aisearch runs them alone. The engine side, which
 * feeds it from the house's sight and saves it in the memory block as record SRCH, is aisearch.cpp.
 *
 * Positions are cells, frames are full frame numbers, owners are house slots (HeapID), units are AbstractClass::ID.
 * Nothing here reads which start an enemy took: a start changes state only through what the house saw.
 */
namespace AISearch
{
	// The state of a possible start.
	enum : int
	{
		START_UNKNOWN = 0,		// nobody looked yet
		START_UNCONFIRMED = 1,	// looked at by a unit whose sight walls or stealth could have stopped; nothing seen
		START_PROBABLY = 2,		// an enemy wall seen near it, the house shot from near it or a scout died near it
		START_EMPTY = 3,		// looked at in clear sight and nothing seen
		START_TAKEN = 4,		// an enemy building seen near it
	};

	enum : int
	{
		BASE_FOUND = 0,
		BASE_CLOAKED = 1,		// its buildings vanished without being seen destroyed: still counts as found
		BASE_GONE = 2,			// seen destroyed, or a sensor looked and saw nothing
	};

	enum : int { LOSS_DIED = 0, LOSS_TURNED_BACK = 1 };

	// Who a unit in the scout list is: a looker of step 1 or the scout the house holds in its own one-unit team.
	enum : int { SCOUT_LOOKER = 0, SCOUT_DEDICATED = 1 };

	// A scout's target when it heads for no start: other ground, or a re-check of a found base.
	constexpr int TARGET_REST = -1;
	constexpr int TARGET_RECHECK = -2;

	// What the next scout is: a fast unit, or (after losses on one approach) a hover unit, an aircraft or a group.
	enum : int { MEANS_FAST = 0, MEANS_STRONG = 1 };

	// What a look at a start could not settle, so that a second look by another kind of unit is wanted (plan lines
	// 369 to 374): walls stood between the looker and the start (an aircraft or a unit that sees over walls settles
	// it), or a cloak was possible there (a sensor settles it).
	enum : int { NEED_OVER_WALLS = 1, NEED_SENSOR = 2 };

	// The role of a scout sent for a second look (a "seer"); the plain scouts hold roles 0 and 1.
	constexpr int SEER_ROLE = 8;

	constexpr int MAX_STARTS = 8;
	constexpr int MAX_BASES = 16;
	constexpr int MAX_SCOUTS = 8;
	constexpr int MAX_LOSSES = 16;
	constexpr int HOUSE_BITS = 32;
	constexpr int MAX_GOALS = 16;
	constexpr int MAX_BACKOFF = 3;

	// The record's own layout version, the first word of its body; a body of another version loads as empty.
	constexpr uint32_t RECORD_VERSION = 3;

	struct Start
	{
		int Spot = -1;			// the map's start waypoint, 0 to 7
		int X = 0;
		int Y = 0;
		int State = START_UNKNOWN;
		int Owner = -1;			// the house slot whose building made it taken
		int Changed = -1;		// frame of the last change of State
		bool Looked = false;	// looked at in this round of the search
		bool LookedClear = false;	// looked at in clear sight in this round
		int Need = 0;			// NEED_ bits: what the looks so far could not settle
	};

	struct Base
	{
		int Owner = -1;
		int X = 0;
		int Y = 0;
		int Found = -1;			// frame of the first building seen
		int LastSeen = -1;
		int State = BASE_FOUND;
		int NextRecheck = -1;	// frame a scout should look again
		int Killed = -1;		// frame one of its buildings was last seen destroyed
		int Checked = -1;		// starts looked at or ruled out when it was found (the summary)
	};

	struct Scout
	{
		int ID = -1;
		int Role = 0;			// 0 takes the nearest start first, 1 the other way round
		int Target = -1;		// start spot it was sent to, TARGET_REST or TARGET_RECHECK
		int Sent = -1;
		int Kind = SCOUT_LOOKER;
		int Back = -1;			// frame a dedicated scout was hit and turned back, -1 while it scouts
		int Leg = -1;			// frame the current leg of a dedicated scout was ordered
		int Does = 0;			// NEED_ bits a seer settles; 0 for the plain scout
		int Repeat = 0;			// legs given to the same start running, beyond the first
		int MovedAt = -1;		// frame the scout was last seen on another cell
		int LastX = -1;
		int LastY = -1;
	};

	struct Loss
	{
		int X = 0;
		int Y = 0;
		int Frame = -1;
		int Kind = LOSS_DIED;
		int Target = TARGET_REST;	// the approach: the target the scout had
		bool Dedicated = false;
		bool News = false;		// the loss counted as news (the back-off went back to its first step)
		int ID = -1;			// the unit (a dedicated scout's), so a scout let go as stuck is not taken again
	};

	// A start a team of the house heads for as its best guess, so that the next team takes another.
	struct TeamGoal
	{
		int Team = -1;			// the team's AbstractClass::ID
		int Spot = -1;
		int Frame = -1;
	};

	struct Record
	{
		bool Started = false;
		int Home = -1;			// own start spot, -1 when it holds none
		int HomeX = 0;
		int HomeY = 0;
		int Enemies = 0;		// enemy houses at the start (the setup shows how many)
		std::vector<Start> Starts;
		int Travel[MAX_STARTS][MAX_STARTS];	// ground travel in cells between start spots, -1 unreachable or unknown
		std::vector<Base> Bases;
		uint32_t Found = 0;		// bit per house slot whose base was found
		std::vector<Scout> Scouts;
		std::deque<Loss> Losses;
		int ReplaceAt = -1;		// frame the next scout may be sent (step 2 drives it)
		int Backoff = 0;		// steps of the replacement back-off taken
		int Guess = -1;			// start spot of the best guess
		int Enemy = -1;			// house slot of the enemy the search picked
		int Rounds = 0;			// times every start went back to unconfirmed
		int News = -1;			// frame the search last learned something (a start changed, a base was found)
		int Want = -1;			// heap ID of the scout type ordered from a factory, -1 for none
		bool WantAir = false;	// Want is an aircraft type
		int Pending = -1;		// ID of the ordered scout that was built, kept back until the next pass takes it
		int Means = MEANS_FAST;
		int NextTry = -1;		// frame of the next attempt to find or order a scout
		int NextRest = -1;		// frame the scout may next look at the rest of the map once a base is found
		int Sent = 0;			// dedicated scouts sent
		int Lost = 0;			// dedicated scouts that died
		int TurnedBack = 0;		// dedicated scouts that turned back
		int NoScout = 0;		// frames with no dedicated scout out while an enemy was unfound
		std::vector<TeamGoal> Goals;
		bool CloakPossible = false;	// an enemy is or may be of a side that can own a stealth generator (the setup)
		int Begun = -1;			// frame the search started (the first pass: the house's units then are its starting units)
		int WantFor = 0;		// NEED_ bits the unit ordered (Want) settles: 0 for the plain scout, else a seer
		int PendingFor = 0;		// the same for the built unit kept back (Pending)
		int RoundAt = -1;		// frame the current round began (-1: the first round)

		Record(void) { Clear_Travel(); }

		void Clear_Travel(void)
		{
			for (int a = 0; a < MAX_STARTS; a++) {
				for (int b = 0; b < MAX_STARTS; b++) {
					Travel[a][b] = -1;
				}
			}
		}
	};

	inline char const * State_Name(int state)
	{
		switch (state) {
			case START_UNKNOWN: return("unknown");
			case START_UNCONFIRMED: return("unconfirmed");
			case START_PROBABLY: return("probably_taken");
			case START_EMPTY: return("empty");
			case START_TAKEN: return("taken");
			default: return("?");
		}
	}

	// Whole-number distance in cells, as the engine's ::Distance of two cells: the longer axis plus half the shorter.
	constexpr int Cell_Distance(int x1, int y1, int x2, int y2)
	{
		int const dx = x1 > x2 ? x1 - x2 : x2 - x1;
		int const dy = y1 > y2 ? y1 - y2 : y2 - y1;
		return(dx > dy ? dx + dy / 2 : dy + dx / 2);
	}

	// A deterministic value from two words, for spreading choices without a random draw.
	constexpr uint32_t Jitter(uint32_t seed, uint32_t key)
	{
		return(AIBlock::Entry_Hash(0x4A495454u, seed, key));
	}

	// Does a governed computer house whose slot the vision memory cannot hold know every object? A new house does
	// not: it knows only its own and its allies' (the 26.12.13 computer, classic, was told everything).
	constexpr bool Slot_Knows_All(bool new_house)
	{
		return(!new_house);
	}

	/*
	 * Does a look at a start count as clear, i.e. can it prove the start empty? A sensor's range always does. A unit
	 * walls do not stop does only where no enemy that could be there can hide a base under a stealth generator
	 * (cloak_possible: an enemy is, or may be as far as the setup shows, of a side that owns one); with needs_sensor
	 * only a sensor's range counts. Any other look leaves the start unconfirmed.
	 */
	constexpr bool Clear_Look(bool walls_stop, bool sensor, bool needs_sensor, bool cloak_possible)
	{
		return(sensor || (!needs_sensor && !walls_stop && !cloak_possible));
	}

	/*
	 * What one look at a start leaves unsettled (NEED_ bits; 0 = a clear look, which can prove the start empty):
	 * over walls when walls stood between the looker and the start and no sensor covers it; a sensor when a cloak is
	 * possible there now (or the rules want a sensor for every empty start) and no sensor covers it.
	 */
	constexpr int Look_Leaves(bool blocked, bool sensor, bool needs_sensor, bool cloak_now)
	{
		return(sensor ? 0 : ((blocked ? NEED_OVER_WALLS : 0) | ((needs_sensor || cloak_now) ? NEED_SENSOR : 0)));
	}

	// What one look settles of what earlier looks left: a look past no wall settles the walls, a sensor everything.
	constexpr int Look_Settles(bool blocked, bool sensor)
	{
		return(sensor ? (NEED_OVER_WALLS | NEED_SENSOR) : (blocked ? 0 : NEED_OVER_WALLS));
	}

	// The cells from a looker within which a start counts as looked at: its sight less the margin, but never less
	// than half its sight (an aircraft sees 2 cells; with the margin of 3 it could never look at anything).
	constexpr int Look_Reach(int range, int margin)
	{
		return(range - (margin < range / 2 ? margin : range / 2));
	}

	// A cloak is possible at a start: an enemy may own a stealth generator (the setup) and the game time is past the
	// shortest build path to one.
	constexpr bool Cloak_Now(bool cloak_possible, int frame, int cloak_frame)
	{
		return(cloak_possible && frame >= cloak_frame);
	}

	// The cloak frame at this match's build speed: the key's frame is measured at the reference build speed, both in
	// thousandths ([General] BuildSpeed, minutes per 1,000 credits), so a faster build brings it earlier in proportion
	// (8,000 at .8 is 3,000 at .3). A build speed or reference of zero or less keeps the key's frame.
	constexpr int Cloak_Frame(int key_frame, int build_permille, int reference_permille)
	{
		return((build_permille <= 0 || reference_permille <= 0) ? key_frame : (int)((long long)key_frame * build_permille / reference_permille));
	}

	inline int Find_Start(Record const & record, int spot)
	{
		for (size_t index = 0; index < record.Starts.size(); index++) {
			if (record.Starts[index].Spot == spot) {
				return((int)index);
			}
		}
		return(-1);
	}

	inline int Unknown_Count(Record const & record)
	{
		int count = 0;
		for (Start const & start : record.Starts) {
			count += start.State == START_UNKNOWN ? 1 : 0;
		}
		return(count);
	}

	// Bases that count as found (found, or found and possibly cloaked).
	inline int Live_Bases(Record const & record)
	{
		int count = 0;
		for (Base const & base : record.Bases) {
			count += base.State != BASE_GONE ? 1 : 0;
		}
		return(count);
	}

	inline int Found_Enemies(Record const & record)
	{
		uint32_t houses = 0;
		for (Base const & base : record.Bases) {
			if (base.State != BASE_GONE && base.Owner >= 0 && base.Owner < HOUSE_BITS) {
				houses |= 1u << base.Owner;
			}
		}
		int count = 0;
		for (; houses != 0; houses &= houses - 1) {
			count++;
		}
		return(count);
	}

	// Changes a start's state; true if it changed.
	inline bool Set_State(Start & start, int state, int frame)
	{
		if (start.State == state) {
			return(false);
		}
		start.State = state;
		start.Changed = frame;
		return(true);
	}

	/*
	 * An enemy building of house owner seen at x,y. Every start within start_reach cells becomes taken; the
	 * building joins the owner's found base within base_reach cells or founds a new one (base_index says which,
	 * new_base whether it is new). Returns a bit per start index that changed.
	 */
	inline unsigned Note_Building(Record & record, int x, int y, int owner, int frame, int start_reach, int base_reach,
		int recheck_wait, int & base_index, bool & new_base)
	{
		unsigned changed = 0;
		for (size_t index = 0; index < record.Starts.size(); index++) {
			Start & start = record.Starts[index];
			if (Cell_Distance(x, y, start.X, start.Y) <= start_reach) {
				bool const moved = Set_State(start, START_TAKEN, frame);
				if (moved || start.Owner != owner) {
					start.Owner = owner;
					changed |= 1u << index;
				}
			}
		}
		new_base = false;
		base_index = -1;
		int best = base_reach + 1;
		for (size_t index = 0; index < record.Bases.size(); index++) {
			Base const & base = record.Bases[index];
			int const distance = Cell_Distance(x, y, base.X, base.Y);
			if (base.Owner == owner && distance < best) {
				best = distance;
				base_index = (int)index;
			}
		}
		if (base_index >= 0) {
			Base & base = record.Bases[base_index];
			base.LastSeen = frame;
			if (base.State != BASE_FOUND) {
				base.State = BASE_FOUND;
				new_base = true;
			}
		} else if ((int)record.Bases.size() < MAX_BASES) {
			Base base;
			base.Owner = owner;
			base.X = x;
			base.Y = y;
			base.Found = frame;
			base.LastSeen = frame;
			base.State = BASE_FOUND;
			base.NextRecheck = frame + recheck_wait;
			record.Bases.push_back(base);
			base_index = (int)record.Bases.size() - 1;
			new_base = true;
		}
		if (owner >= 0 && owner < HOUSE_BITS) {
			record.Found |= 1u << owner;
		}
		return(changed);
	}

	// A sign of an enemy near x,y without a building (a wall, a shot, a scout's death): every start within reach
	// that is not taken becomes probably taken. Returns a bit per start index that changed.
	inline unsigned Note_Probable(Record & record, int x, int y, int reach, int frame)
	{
		unsigned changed = 0;
		for (size_t index = 0; index < record.Starts.size(); index++) {
			Start & start = record.Starts[index];
			if (start.State != START_TAKEN && Cell_Distance(x, y, start.X, start.Y) <= reach) {
				if (Set_State(start, START_PROBABLY, frame)) {
					changed |= 1u << index;
				}
			}
		}
		return(changed);
	}

	/*
	 * A unit of the house had the start in sight and nothing seen there made it taken. A clear look (a unit walls
	 * do not stop, or a sensor's range) makes an unknown or unconfirmed start empty, any other look unconfirmed.
	 * Returns true when the state changed.
	 */
	inline bool Note_Look(Record & record, int index, bool clear, int frame)
	{
		if (index < 0 || index >= (int)record.Starts.size()) {
			return(false);
		}
		Start & start = record.Starts[index];
		start.Looked = true;
		start.LookedClear = start.LookedClear || clear;
		if (start.State == START_UNKNOWN || start.State == START_UNCONFIRMED) {
			return(Set_State(start, clear ? START_EMPTY : START_UNCONFIRMED, frame));
		}
		return(false);
	}

	// The ground travel distance between two start spots; the straight distance for a flying scout or a position
	// that is no start, and twice it where the table has no entry (whether ground gets there at all is the
	// caller's zone check).
	inline int Start_Travel(Record const & record, int from_spot, int fx, int fy, Start const & to, bool flying)
	{
		int const straight = Cell_Distance(fx, fy, to.X, to.Y);
		if (!flying && from_spot >= 0 && from_spot < MAX_STARTS && to.Spot >= 0 && to.Spot < MAX_STARTS) {
			int const travel = record.Travel[from_spot][to.Spot];
			return(travel >= 0 ? travel : straight * 2);
		}
		return(straight);
	}

	/*
	 * The looks of one vision pass at a start: settles is what they settled (Look_Settles, or-ed), leaves what they
	 * left (Look_Leaves, or-ed). The start's needs become the old ones less what was settled, plus what was left and
	 * not settled by another looker; the look is clear when no need remains. An unknown or unconfirmed start becomes
	 * empty on a clear look, else unconfirmed; a taken or probably taken one keeps its state (a clear look only settles
	 * its needs). Returns true when the state or the needs changed; state_changed says whether the state did.
	 */
	inline bool Apply_Look(Record & record, int index, int settles, int leaves, int frame, bool & state_changed)
	{
		state_changed = false;
		if (index < 0 || index >= (int)record.Starts.size()) {
			return(false);
		}
		Start & start = record.Starts[index];
		int const need = (start.Need & ~settles) | (leaves & ~settles);
		bool const clear = need == 0;
		bool const changed = need != start.Need || !start.Looked || (clear && !start.LookedClear);
		start.Need = need;
		start.Looked = true;
		start.LookedClear = start.LookedClear || clear;
		if (start.State == START_UNKNOWN || start.State == START_UNCONFIRMED) {
			state_changed = Set_State(start, clear ? START_EMPTY : START_UNCONFIRMED, frame);
		}
		if (start.State == START_EMPTY || start.State == START_TAKEN) {
			start.Need = 0;
		}
		return(changed || state_changed);
	}

	/*
	 * Can ground units of the house reach the start: a fact of the map at the match start, read from the travel
	 * table made then, so that walls, gates and buildings put up later never take a start out of the search. 1 yes,
	 * 0 no, -1 unknown (the house holds no start, or the table has no row for it): the caller asks the live zone.
	 */
	inline int Ground_Reach(Record const & record, int spot)
	{
		if (record.Home < 0 || record.Home >= MAX_STARTS || spot < 0 || spot >= MAX_STARTS) {
			return(-1);
		}
		bool any = false;
		for (int other = 0; other < MAX_STARTS; other++) {
			any = any || (other != record.Home && record.Travel[record.Home][other] >= 0);
		}
		if (!any) {
			return(-1);
		}
		return(record.Travel[record.Home][spot] >= 0 ? 1 : 0);
	}

	// What a unit settles as a seer: an aircraft or a type whose sight walls do not stop settles walls; a sensor a cloak.
	constexpr int Seer_Does(bool aircraft, bool sees_over_walls, bool sensor)
	{
		return(((aircraft || sees_over_walls) ? NEED_OVER_WALLS : 0) | (sensor ? NEED_SENSOR : 0));
	}

	// Is a base the house found (and has not seen gone) within reach cells of the start?
	inline bool Base_Near(Record const & record, Start const & start, int reach)
	{
		for (Base const & base : record.Bases) {
			if (base.State != BASE_GONE && Cell_Distance(base.X, base.Y, start.X, start.Y) <= reach) {
				return(true);
			}
		}
		return(false);
	}

	// Does the start want a second look: unconfirmed or probably taken, with a need, and no found base near it?
	inline bool Wants_Seer(Record const & record, Start const & start, int reach)
	{
		return((start.State == START_UNCONFIRMED || start.State == START_PROBABLY) && start.Need != 0 && !Base_Near(record, start, reach));
	}

	// The NEED_ bits some start wants a second look for (0 when none does).
	inline int Seer_Need(Record const & record, int reach)
	{
		int need = 0;
		for (Start const & start : record.Starts) {
			need |= Wants_Seer(record, start, reach) ? start.Need : 0;
		}
		return(need);
	}

	/*
	 * The start a seer that settles does goes to: one that wants a second look the seer can give, nearest by travel
	 * from where it stands (as Next_Start). allowed(index) rules out starts it cannot reach. -1 when none.
	 */
	template<typename Allowed>
	int Next_Seer_Start(Record const & record, int does, int from_spot, int fx, int fy, int reach, bool flying, Allowed && allowed)
	{
		int best = -1;
		int bestdistance = 0;
		for (size_t index = 0; index < record.Starts.size(); index++) {
			Start const & start = record.Starts[index];
			if (!Wants_Seer(record, start, reach) || (start.Need & does) == 0 || !allowed((int)index)) {
				continue;
			}
			int const distance = Start_Travel(record, from_spot, fx, fy, start, flying);
			if (best < 0 || distance < bestdistance) {
				best = (int)index;
				bestdistance = distance;
			}
		}
		return(best);
	}

	/*
	 * Is a dedicated scout stuck: given the same leg same_legs times running (repeat counts the legs beyond the first),
	 * or on one cell for stuck_frames while a leg is open?
	 */
	constexpr bool Is_Stuck(int repeat, int same_legs, bool leg_open, int moved_at, int frame, int stuck_frames)
	{
		return((same_legs > 0 && repeat + 1 >= same_legs) || (leg_open && moved_at >= 0 && frame - moved_at >= stuck_frames));
	}

	/*
	 * When no base is found and every start was looked at in this round, every start goes back to unconfirmed and
	 * a new round begins. A round lasts at least min_frames, so that lookers that stand by starts for good (the house's
	 * own base, a deployed sensor) do not begin a new round on every pass. True when that happened.
	 */
	inline bool End_Round(Record & record, int frame, int min_frames = 0)
	{
		if (record.Starts.empty() || Live_Bases(record) > 0) {
			return(false);
		}
		if (record.RoundAt >= 0 && frame - record.RoundAt < min_frames) {
			return(false);
		}
		for (Start const & start : record.Starts) {
			if (!start.Looked && start.State != START_TAKEN) {
				return(false);
			}
		}
		for (Start & start : record.Starts) {
			Set_State(start, START_UNCONFIRMED, frame);
			start.Owner = -1;
			start.Looked = false;
			start.LookedClear = false;
		}
		record.Rounds++;
		record.RoundAt = frame;
		return(true);
	}

	/*
	 * Is the start still worth a look by this scout in the current round? One not looked at yet is. One looked at is
	 * worth another look only by a scout whose look can settle what it still needs: a scout walls do not stop (an
	 * aircraft, a unit that sees over walls) settles a look over walls, never a sensor's (a cloak possible there).
	 */
	inline bool Is_Candidate(Start const & start, bool clear_scout)
	{
		if (start.State == START_TAKEN || start.State == START_EMPTY) {
			return(false);
		}
		if (!start.Looked) {
			return(true);
		}
		return(clear_scout && !start.LookedClear && (start.Need & NEED_OVER_WALLS) != 0);
	}

	// What the scout control does with a unit a factory built for the search and kept back (Pending).
	enum : int { PENDING_NONE = 0, PENDING_TAKE_SCOUT = 1, PENDING_TAKE_SEER = 2, PENDING_RELEASE = 3 };

	/*
	 * A unit built for the plain scout is taken while fewer plain scouts are out than wanted, else let go. One built
	 * for a second look (pending_for, its NEED_ bits) is taken at the next pass whatever the plain scouts do, while no
	 * seer is out and some start still wants what it settles; else let go, so it never holds back the plain scout.
	 */
	constexpr int Pending_Use(bool pending, int pending_for, int scouts_out, int scouts_wanted, int seers_out, int seer_need)
	{
		return(!pending ? PENDING_NONE
			: (pending_for == 0 ? (scouts_out >= scouts_wanted ? PENDING_RELEASE : PENDING_TAKE_SCOUT)
				: ((seers_out > 0 || (seer_need & pending_for) == 0) ? PENDING_RELEASE : PENDING_TAKE_SEER)));
	}

	// What a seer does with a start it went to and cannot stand on (walls closed it off) once it stands as near as it got.
	enum : int { SEER_OUTSIDE_SETTLES = 0, SEER_OUTSIDE_DROPS = 1 };

	/*
	 * A seer that sees over walls and has the start within its whole sight settles the walls from there; any other
	 * seer cannot settle it from there: the need it was sent for is left to the round reset (no loss is counted).
	 */
	constexpr int Seer_Outside(int does, int distance, int sight)
	{
		return(((does & NEED_OVER_WALLS) != 0 && distance <= sight) ? SEER_OUTSIDE_SETTLES : SEER_OUTSIDE_DROPS);
	}

	// Takes bits off a start's needs (a seer could not settle them from where it got). True when the needs changed.
	inline bool Drop_Need(Record & record, int index, int bits)
	{
		if (index < 0 || index >= (int)record.Starts.size() || (record.Starts[index].Need & bits) == 0) {
			return(false);
		}
		record.Starts[index].Need &= ~bits;
		return(true);
	}

	// The start spot nearest to a position within reach cells, -1 when none: where a scout "stands".
	inline int Spot_At(Record const & record, int x, int y, int reach)
	{
		int best = -1;
		int bestdistance = reach + 1;
		for (Start const & start : record.Starts) {
			int const distance = Cell_Distance(x, y, start.X, start.Y);
			if (distance < bestdistance) {
				bestdistance = distance;
				best = start.Spot;
			}
		}
		if (record.Home >= 0 && Cell_Distance(x, y, record.HomeX, record.HomeY) < bestdistance) {
			best = record.Home;
		}
		return(best);
	}

	/*
	 * The start a scout looks at next, as an index into record.Starts, or -1 when none is left in this round. A scout
	 * of role 0 takes the nearest by travel from where it stands (from_spot, the start it stands at, or its cell);
	 * a scout of role 1, while more than three starts are unknown, takes the last start of the nearest-first tour
	 * from home, so the two go round the other way from each other. allowed(index) rules out starts the scout cannot
	 * reach or another scout already heads for.
	 */
	template<typename Allowed>
	int Next_Start(Record const & record, int from_spot, int fx, int fy, int role, bool clear_scout, bool flying, Allowed && allowed)
	{
		std::vector<int> candidates;
		for (size_t index = 0; index < record.Starts.size(); index++) {
			Start const & start = record.Starts[index];
			if (Is_Candidate(start, clear_scout) && allowed((int)index)) {
				candidates.push_back((int)index);
			}
		}
		if (candidates.empty()) {
			return(-1);
		}

		if (role == 1 && Unknown_Count(record) > 3 && candidates.size() > 1) {
			int at_spot = record.Home;
			int ax = record.HomeX;
			int ay = record.HomeY;
			int last = -1;
			std::vector<int> left = candidates;
			while (!left.empty()) {
				int pick = -1;
				int pickdistance = 0;
				for (size_t i = 0; i < left.size(); i++) {
					Start const & start = record.Starts[left[i]];
					int const distance = Start_Travel(record, at_spot, ax, ay, start, flying);
					if (distance < 0) {
						continue;
					}
					if (pick < 0 || distance < pickdistance) {
						pick = (int)i;
						pickdistance = distance;
					}
				}
				if (pick < 0) {
					break;
				}
				last = left[pick];
				at_spot = record.Starts[last].Spot;
				ax = record.Starts[last].X;
				ay = record.Starts[last].Y;
				left.erase(left.begin() + pick);
			}
			if (last >= 0) {
				return(last);
			}
		}

		int best = -1;
		int bestdistance = 0;
		for (int index : candidates) {
			Start const & start = record.Starts[index];
			int const distance = Start_Travel(record, from_spot, fx, fy, start, flying);
			if (distance < 0) {
				continue;
			}
			if (best < 0 || distance < bestdistance) {
				best = index;
				bestdistance = distance;
			}
		}
		return(best);
	}

	/*
	 * The best guess while nobody is found: the nearest start from home that is not ruled out (not empty); a taken
	 * or probably taken start before any other. With one start left that is the guess by elimination; it is not a
	 * find. Starts whose spot bit is in excluded are passed over. -1 when every start is ruled out.
	 */
	inline int Guess_Excluding(Record const & record, unsigned excluded)
	{
		int best = -1;
		int bestrank = 0;
		int bestdistance = 0;
		for (Start const & start : record.Starts) {
			if (start.State == START_EMPTY || (start.Spot >= 0 && start.Spot < 32 && ((excluded >> start.Spot) & 1u) != 0)) {
				continue;
			}
			int const rank = start.State == START_TAKEN ? 0 : (start.State == START_PROBABLY ? 1 : 2);
			int distance = Start_Travel(record, record.Home, record.HomeX, record.HomeY, start, false);
			if (distance < 0) {
				distance = 0x3FFFFFFF;
			}
			if (best < 0 || rank < bestrank || (rank == bestrank && distance < bestdistance)) {
				best = start.Spot;
				bestrank = rank;
				bestdistance = distance;
			}
		}
		return(best);
	}

	inline int Best_Guess(Record const & record)
	{
		return(Guess_Excluding(record, 0));
	}

	/*
	 * The guessed start a team heads for: the best guess that no other team of the house claimed within
	 * claim_frames, else the best guess (with every start claimed, teams share). A team keeps its own claim while
	 * that start is not ruled out. Starts in unreachable (a bit per spot: the team's ground units cannot get there)
	 * are never picked; -1 when no start is left.
	 */
	inline int Team_Guess(Record const & record, int team, int frame, int claim_frames, unsigned unreachable = 0)
	{
		unsigned claimed = 0;
		int own = -1;
		for (TeamGoal const & goal : record.Goals) {
			if (goal.Spot < 0 || goal.Spot >= 32 || frame - goal.Frame >= claim_frames) {
				continue;
			}
			if (goal.Team == team) {
				own = goal.Spot;
			} else {
				claimed |= 1u << goal.Spot;
			}
		}
		if (own >= 0) {
			int const index = Find_Start(record, own);
			if (index >= 0 && record.Starts[index].State != START_EMPTY && ((claimed >> own) & 1u) == 0 && ((unreachable >> own) & 1u) == 0) {
				return(own);
			}
		}
		int const guess = Guess_Excluding(record, claimed | unreachable);
		return(guess >= 0 ? guess : Guess_Excluding(record, unreachable));
	}

	// Notes that a team heads for a guessed start (the oldest claim goes when the list is full).
	inline void Claim_Goal(Record & record, int team, int spot, int frame)
	{
		for (TeamGoal & goal : record.Goals) {
			if (goal.Team == team) {
				goal.Spot = spot;
				goal.Frame = frame;
				return;
			}
		}
		if ((int)record.Goals.size() >= MAX_GOALS) {
			record.Goals.erase(record.Goals.begin());
		}
		TeamGoal goal;
		goal.Team = team;
		goal.Spot = spot;
		goal.Frame = frame;
		record.Goals.push_back(goal);
	}

	// Drops claims older than claim_frames; true when one went.
	inline bool Prune_Goals(Record & record, int frame, int claim_frames)
	{
		size_t const before = record.Goals.size();
		for (size_t index = record.Goals.size(); index-- > 0; ) {
			if (frame - record.Goals[index].Frame >= claim_frames) {
				record.Goals.erase(record.Goals.begin() + index);
			}
		}
		return(record.Goals.size() != before);
	}

	// The found base nearest home (index into record.Bases), -1 when none counts as found.
	inline int Nearest_Base(Record const & record)
	{
		int best = -1;
		int bestdistance = 0;
		for (size_t index = 0; index < record.Bases.size(); index++) {
			Base const & base = record.Bases[index];
			if (base.State == BASE_GONE) {
				continue;
			}
			int const distance = Cell_Distance(record.HomeX, record.HomeY, base.X, base.Y);
			if (best < 0 || distance < bestdistance) {
				best = (int)index;
				bestdistance = distance;
			}
		}
		return(best);
	}

	// The found base whose re-check is due first at this frame, -1 when none is due.
	inline int Due_Recheck(Record const & record, int frame)
	{
		int best = -1;
		for (size_t index = 0; index < record.Bases.size(); index++) {
			Base const & base = record.Bases[index];
			if (base.State == BASE_GONE || base.NextRecheck < 0 || base.NextRecheck > frame) {
				continue;
			}
			if (best < 0 || base.NextRecheck < record.Bases[best].NextRecheck) {
				best = (int)index;
			}
		}
		return(best);
	}

	// The wait before a base's next re-check: from low to high frames, spread by salt without a random draw.
	constexpr int Recheck_Wait(int low, int high, uint32_t salt)
	{
		uint32_t const span = (uint32_t)high - (uint32_t)low + 1u;		// 0 when the two are the ends of the whole range.
		return(high <= low || span == 0 ? low : (int)((uint32_t)low + Jitter(salt, (uint32_t)low) % span));
	}

	/*
	 * The point a re-check looks from: on the line from the base toward home, standoff cells from the base (the
	 * reach of the defences seen there plus a margin). The base itself when home is on top of it.
	 */
	inline void Standoff_Point(int bx, int by, int hx, int hy, int standoff, int & x, int & y)
	{
		int const distance = Cell_Distance(bx, by, hx, hy);
		if (distance <= 0 || standoff <= 0) {
			x = bx;
			y = by;
			return;
		}
		if (standoff >= distance) {
			x = hx;
			y = hy;
			return;
		}
		x = bx + (hx - bx) * standoff / distance;
		y = by + (hy - by) * standoff / distance;
	}

	// Adds a unit to the scouts or updates it; returns its role. A new scout takes the lowest role nobody holds.
	inline int Note_Scout(Record & record, int id, int target, int frame, int kind = SCOUT_LOOKER)
	{
		for (Scout & scout : record.Scouts) {
			if (scout.ID == id) {
				scout.Target = target;
				scout.Sent = frame;
				return(scout.Role);
			}
		}
		int role = 0;
		for (bool taken = true; taken; ) {
			taken = false;
			for (Scout const & scout : record.Scouts) {
				if (scout.Role == role && scout.Kind == kind) {
					taken = true;
					role++;
					break;
				}
			}
		}
		if ((int)record.Scouts.size() >= MAX_SCOUTS) {
			// The oldest looker makes room; dedicated scouts stay.
			size_t drop = 0;
			while (drop + 1 < record.Scouts.size() && record.Scouts[drop].Kind == SCOUT_DEDICATED) {
				drop++;
			}
			record.Scouts.erase(record.Scouts.begin() + drop);
		}
		Scout scout;
		scout.ID = id;
		scout.Role = role;
		scout.Target = target;
		scout.Sent = frame;
		scout.Kind = kind;
		record.Scouts.push_back(scout);
		return(role);
	}

	// Takes a unit off the scouts; the scout it was, or one with ID -1 when it was none.
	inline Scout Remove_Scout(Record & record, int id)
	{
		for (size_t index = 0; index < record.Scouts.size(); index++) {
			if (record.Scouts[index].ID == id) {
				Scout const scout = record.Scouts[index];
				record.Scouts.erase(record.Scouts.begin() + index);
				return(scout);
			}
		}
		return(Scout());
	}

	inline void Note_Loss(Record & record, int x, int y, int frame, int kind)
	{
		if ((int)record.Losses.size() >= MAX_LOSSES) {
			record.Losses.pop_front();
		}
		Loss loss;
		loss.X = x;
		loss.Y = y;
		loss.Frame = frame;
		loss.Kind = kind;
		record.Losses.push_back(loss);
	}

	// How many dedicated scouts the house wants out: one; a second while no base is found and more than three
	// starts are unknown (it goes the other way round).
	inline int Scouts_Wanted(Record const & record)
	{
		return((Live_Bases(record) == 0 && Unknown_Count(record) > 3) ? 2 : 1);
	}

	// The plain dedicated scouts out (not turned back; seers not counted).
	inline int Scouts_Out(Record const & record)
	{
		int count = 0;
		for (Scout const & scout : record.Scouts) {
			count += (scout.Kind == SCOUT_DEDICATED && scout.Back < 0 && scout.Does == 0) ? 1 : 0;
		}
		return(count);
	}

	// Was the unit a dedicated scout the house lost (turned back or let go as stuck) among the losses remembered?
	inline bool Was_Lost(Record const & record, int id)
	{
		for (Loss const & loss : record.Losses) {
			if (loss.Dedicated && loss.ID == id) {
				return(true);
			}
		}
		return(false);
	}

	// The seers out (not turned back).
	inline int Seers_Out(Record const & record)
	{
		int count = 0;
		for (Scout const & scout : record.Scouts) {
			count += (scout.Kind == SCOUT_DEDICATED && scout.Back < 0 && scout.Does != 0) ? 1 : 0;
		}
		return(count);
	}

	inline Scout * Find_Scout(Record & record, int id)
	{
		for (Scout & scout : record.Scouts) {
			if (scout.ID == id) {
				return(&scout);
			}
		}
		return(nullptr);
	}

	/*
	 * What became of a dedicated scout that no scout team holds any more. A unit's team lets go of it when its
	 * strength reaches 0, before the object is deleted (at the end of the frame, or after a death animation or a
	 * crash), so a dying scout still exists: its death is counted now, and the deletion later finds no entry. A living
	 * unit left the team in another way (a path failure, limbo, the end-game hunt): the house lets go of it.
	 */
	enum : int { ORPHAN_GONE = 0, ORPHAN_DIED = 1, ORPHAN_LEFT = 2 };

	constexpr int Orphan_Fate(bool exists, int strength, bool active)
	{
		return(!exists ? ORPHAN_GONE : ((strength <= 0 || !active) ? ORPHAN_DIED : ORPHAN_LEFT));
	}

	// The lowest role no dedicated scout holds.
	inline int Free_Role(Record const & record)
	{
		for (int role = 0; ; role++) {
			bool taken = false;
			for (Scout const & scout : record.Scouts) {
				taken = taken || (scout.Kind == SCOUT_DEDICATED && scout.Role == role);
			}
			if (!taken) {
				return(role);
			}
		}
	}

	// A rules Speed= value (0 to 100) as the engine keeps it (MPHType, 0 to 255), as TechnoTypeClass reads it.
	constexpr int Speed_Scaled(int speed)
	{
		return((speed < 0 ? 0 : (speed > 100 ? 100 : speed)) * 256 / 100 > 255 ? 255 : (speed < 0 ? 0 : (speed > 100 ? 100 : speed)) * 256 / 100);
	}

	// The wait before the replacement at back-off step: at once, then the three waits; later steps keep the last.
	constexpr int Backoff_Wait(int step, int wait1, int wait2, int wait3)
	{
		return(step <= 0 ? 0 : (step == 1 ? wait1 : (step == 2 ? wait2 : wait3)));
	}

	/*
	 * Does the loss of a dedicated scout at x,y count as news? Yes when the search learned something since it was
	 * sent, or when it was lost within sight cells of a possible start or a found base (it saw what shot it); never
	 * for a scout on a re-check, which counts toward the back-off whatever it saw.
	 */
	inline bool Loss_Is_News(Record const & record, Scout const & scout, int x, int y, int sight)
	{
		if (scout.Target == TARGET_RECHECK) {
			return(false);
		}
		if (record.News >= 0 && scout.Sent >= 0 && record.News >= scout.Sent) {
			return(true);
		}
		for (Start const & start : record.Starts) {
			if (Cell_Distance(x, y, start.X, start.Y) <= sight) {
				return(true);
			}
		}
		for (Base const & base : record.Bases) {
			if (base.State != BASE_GONE && Cell_Distance(x, y, base.X, base.Y) <= sight) {
				return(true);
			}
		}
		return(false);
	}

	// The means of the next scout: strong once the newest dedicated loss's approach (a start or a re-check) has
	// cost at least losses scouts among the losses remembered.
	inline int Means_After(Record const & record, int losses)
	{
		int target = TARGET_REST;
		bool any = false;
		for (size_t index = record.Losses.size(); index-- > 0; ) {
			if (record.Losses[index].Dedicated) {
				target = record.Losses[index].Target;
				any = true;
				break;
			}
		}
		if (!any || target == TARGET_REST) {
			return(MEANS_FAST);
		}
		int count = 0;
		for (Loss const & loss : record.Losses) {
			count += (loss.Dedicated && loss.Target == target) ? 1 : 0;
		}
		return(count >= losses ? MEANS_STRONG : MEANS_FAST);
	}

	// The means a scout is sought by now: the strong means only while the house has an idle unit of it or a factory that
	// can build one; else the plain (fast) scout at once, and the strong means again once it can be had.
	// A found base with no known building left, one of whose buildings was seen destroyed, is gone once every sector of
	// its area was seen since that kill (oldest_seen: the oldest last-seen frame of those sectors, -1 never), or once
	// wait frames passed since the kill (an area some sector of which no unit can see). Not before: an unseen building may
	// stand there.
	constexpr bool Gone_After_Kill(int killed, int oldest_seen, int frame, int wait)
	{
		return(killed >= 0 && (oldest_seen >= killed || frame - killed >= wait));
	}

	constexpr int Means_Now(int means, bool strong_to_be_had)
	{
		return((means == MEANS_STRONG && !strong_to_be_had) ? MEANS_FAST : means);
	}

	/*
	 * A dedicated scout was lost (died or turned back) at x,y: notes the loss and sets the replacement timer and the
	 * means of the next scout. Returns the wait before the replacement.
	 */
	inline int Note_Dedicated_Loss(Record & record, Scout const & scout, int x, int y, int frame, int kind, bool news,
		int wait1, int wait2, int wait3, int losses_for_means)
	{
		Note_Loss(record, x, y, frame, kind);
		Loss & loss = record.Losses.back();
		loss.Target = scout.Target;
		loss.ID = scout.ID;
		loss.Dedicated = true;
		loss.News = news;
		if (kind == LOSS_DIED) {
			record.Lost++;
		} else {
			record.TurnedBack++;
		}
		if (news) {
			record.Backoff = 0;
		}
		int const wait = Backoff_Wait(record.Backoff, wait1, wait2, wait3);
		record.Backoff = record.Backoff < MAX_BACKOFF ? record.Backoff + 1 : MAX_BACKOFF;
		record.ReplaceAt = frame + wait;
		record.Means = Means_After(record, losses_for_means);
		return(wait);
	}

	/*
	 * Ground travel from one cell to every cell of a width x height grid, in steps to the eight neighbours:
	 * dist[y * width + x] is the step count, -1 where the walk cannot get. can_step(x1, y1, x2, y2) says whether one
	 * step between neighbours is allowed. Neighbours are taken in a fixed order, so the result is the same on every
	 * machine.
	 */
	template<typename CanStep>
	void Travel_From(int width, int height, int sx, int sy, std::vector<int> & dist, CanStep && can_step)
	{
		dist.assign((size_t)width * height, -1);
		if (sx < 0 || sy < 0 || sx >= width || sy >= height) {
			return;
		}
		static constexpr int DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		static constexpr int DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		std::vector<int> queue;
		queue.reserve(4096);
		dist[(size_t)sy * width + sx] = 0;
		queue.push_back(sy * width + sx);
		for (size_t head = 0; head < queue.size(); head++) {
			int const at = queue[head];
			int const x = at % width;
			int const y = at / width;
			int const next = dist[at] + 1;
			for (int dir = 0; dir < 8; dir++) {
				int const nx = x + DX[dir];
				int const ny = y + DY[dir];
				if (nx < 0 || ny < 0 || nx >= width || ny >= height) {
					continue;
				}
				int const to = ny * width + nx;
				if (dist[to] >= 0 || !can_step(x, y, nx, ny)) {
					continue;
				}
				dist[to] = next;
				queue.push_back(to);
			}
		}
	}

	/*
	 * The steps of Travel_From to a few targets only, over a map of heights: a step goes to ground of the same height or one
	 * level apart. ground has a border of NO_GROUND one cell wide, and the walk uses it up; stride is its row length. The walk
	 * over a map of 460,000 cells runs within one frame, so it reads one byte a cell and ends at the last target.
	 */
	static constexpr unsigned char NO_GROUND = 255;

	inline unsigned char Ground_Level(int height)
	{
		return((unsigned char)std::clamp(height + 64, 0, 200));
	}

	inline void Travel_Steps(int stride, std::vector<unsigned char> & ground, int from, std::vector<int> const & targets, std::vector<int> & steps)
	{
		steps.assign(targets.size(), -1);
		size_t open = 0;
		for (int target : targets) {
			open += (target == from || ground[target] != NO_GROUND) ? 1 : 0;
		}
		std::vector<int> closed;	// Targets off the ground, which look like visited cells to the walk.
		for (size_t index = 0; index < targets.size(); index++) {
			if (targets[index] != from && ground[targets[index]] == NO_GROUND) {
				closed.push_back((int)index);
			}
		}
		int const around[8] = { -stride - 1, -stride, -stride + 1, -1, 1, stride - 1, stride, stride + 1 };
		std::vector<uint32_t> ring;
		std::vector<uint32_t> next;
		ring.push_back(((uint32_t)from << 8) | ground[from]);
		ground[from] = NO_GROUND;
		for (int step = 0; !ring.empty() && open > 0; step++) {
			for (size_t index = 0; index < targets.size(); index++) {
				if (steps[index] < 0 && ground[targets[index]] == NO_GROUND && std::find(closed.begin(), closed.end(), (int)index) == closed.end()) {
					steps[index] = step;
					open--;
				}
			}
			next.clear();
			for (uint32_t const at : ring) {
				int const cell = (int)(at >> 8);
				int const level = (int)(at & 255u);
				for (int const offset : around) {
					unsigned char & to = ground[cell + offset];
					if ((unsigned)((int)to - level + 1) <= 2u) {
						next.push_back(((uint32_t)(cell + offset) << 8) | to);
						to = NO_GROUND;
					}
				}
			}
			ring.swap(next);
		}
	}

	inline void Write_Record(Record const & record, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		out.Put(record.Started ? 1u : 0u);
		if (!record.Started) {
			return;
		}
		out.Put_Int(record.Home);
		out.Put_Int(record.HomeX);
		out.Put_Int(record.HomeY);
		out.Put_Int(record.Enemies);
		out.Put((uint32_t)record.Starts.size());
		for (Start const & start : record.Starts) {
			out.Put_Int(start.Spot);
			out.Put_Int(start.X);
			out.Put_Int(start.Y);
			out.Put_Int(start.State);
			out.Put_Int(start.Owner);
			out.Put_Int(start.Changed);
			out.Put((start.Looked ? 1u : 0u) | (start.LookedClear ? 2u : 0u));
			out.Put_Int(start.Need);
		}
		for (int a = 0; a < MAX_STARTS; a++) {
			for (int b = 0; b < MAX_STARTS; b++) {
				out.Put_Int(record.Travel[a][b]);
			}
		}
		out.Put((uint32_t)record.Bases.size());
		for (Base const & base : record.Bases) {
			out.Put_Int(base.Owner);
			out.Put_Int(base.X);
			out.Put_Int(base.Y);
			out.Put_Int(base.Found);
			out.Put_Int(base.LastSeen);
			out.Put_Int(base.State);
			out.Put_Int(base.NextRecheck);
			out.Put_Int(base.Killed);
			out.Put_Int(base.Checked);
		}
		out.Put(record.Found);
		out.Put((uint32_t)record.Scouts.size());
		for (Scout const & scout : record.Scouts) {
			out.Put_Int(scout.ID);
			out.Put_Int(scout.Role);
			out.Put_Int(scout.Target);
			out.Put_Int(scout.Sent);
			out.Put_Int(scout.Kind);
			out.Put_Int(scout.Back);
			out.Put_Int(scout.Leg);
			out.Put_Int(scout.Does);
			out.Put_Int(scout.Repeat);
			out.Put_Int(scout.MovedAt);
			out.Put_Int(scout.LastX);
			out.Put_Int(scout.LastY);
		}
		out.Put((uint32_t)record.Losses.size());
		for (Loss const & loss : record.Losses) {
			out.Put_Int(loss.X);
			out.Put_Int(loss.Y);
			out.Put_Int(loss.Frame);
			out.Put_Int(loss.Kind);
			out.Put_Int(loss.Target);
			out.Put((loss.Dedicated ? 1u : 0u) | (loss.News ? 2u : 0u));
			out.Put_Int(loss.ID);
		}
		out.Put_Int(record.ReplaceAt);
		out.Put_Int(record.Backoff);
		out.Put_Int(record.Guess);
		out.Put_Int(record.Enemy);
		out.Put_Int(record.Rounds);
		out.Put_Int(record.News);
		out.Put_Int(record.Want);
		out.Put(record.WantAir ? 1u : 0u);
		out.Put_Int(record.Pending);
		out.Put_Int(record.Means);
		out.Put_Int(record.NextTry);
		out.Put_Int(record.NextRest);
		out.Put_Int(record.Sent);
		out.Put_Int(record.Lost);
		out.Put_Int(record.TurnedBack);
		out.Put_Int(record.NoScout);
		out.Put(record.CloakPossible ? 1u : 0u);
		out.Put_Int(record.Begun);
		out.Put_Int(record.WantFor);
		out.Put_Int(record.PendingFor);
		out.Put_Int(record.RoundAt);
		out.Put((uint32_t)record.Goals.size());
		for (TeamGoal const & goal : record.Goals) {
			out.Put_Int(goal.Team);
			out.Put_Int(goal.Spot);
			out.Put_Int(goal.Frame);
		}
	}

	// Reads what Write_Record wrote. False, with the record left empty, for a body cut short, of another version
	// or holding counts out of range.
	inline bool Read_Record(AIBlock::Reader & in, Record & record)
	{
		record = Record();
		Record read;
		uint32_t version = 0;
		uint32_t started = 0;
		if (!in.Get(version) || version != RECORD_VERSION || !in.Get(started)) {
			return(false);
		}
		if (started == 0) {
			return(true);
		}
		read.Started = true;
		uint32_t count = 0;
		bool ok = in.Get_Int(read.Home) && in.Get_Int(read.HomeX) && in.Get_Int(read.HomeY) && in.Get_Int(read.Enemies) && in.Get(count);
		if (!ok || count > MAX_STARTS) {
			return(false);
		}
		for (uint32_t index = 0; ok && index < count; index++) {
			Start start;
			uint32_t flags = 0;
			ok = in.Get_Int(start.Spot) && in.Get_Int(start.X) && in.Get_Int(start.Y) && in.Get_Int(start.State)
				&& in.Get_Int(start.Owner) && in.Get_Int(start.Changed) && in.Get(flags) && in.Get_Int(start.Need);
			start.Looked = (flags & 1u) != 0;
			start.LookedClear = (flags & 2u) != 0;
			read.Starts.push_back(start);
		}
		for (int a = 0; ok && a < MAX_STARTS; a++) {
			for (int b = 0; ok && b < MAX_STARTS; b++) {
				ok = in.Get_Int(read.Travel[a][b]);
			}
		}
		ok = ok && in.Get(count) && count <= MAX_BASES;
		for (uint32_t index = 0; ok && index < count; index++) {
			Base base;
			ok = in.Get_Int(base.Owner) && in.Get_Int(base.X) && in.Get_Int(base.Y) && in.Get_Int(base.Found)
				&& in.Get_Int(base.LastSeen) && in.Get_Int(base.State) && in.Get_Int(base.NextRecheck) && in.Get_Int(base.Killed)
				&& in.Get_Int(base.Checked);
			read.Bases.push_back(base);
		}
		ok = ok && in.Get(read.Found) && in.Get(count) && count <= MAX_SCOUTS;
		for (uint32_t index = 0; ok && index < count; index++) {
			Scout scout;
			ok = in.Get_Int(scout.ID) && in.Get_Int(scout.Role) && in.Get_Int(scout.Target) && in.Get_Int(scout.Sent)
				&& in.Get_Int(scout.Kind) && in.Get_Int(scout.Back) && in.Get_Int(scout.Leg) && in.Get_Int(scout.Does)
				&& in.Get_Int(scout.Repeat) && in.Get_Int(scout.MovedAt) && in.Get_Int(scout.LastX) && in.Get_Int(scout.LastY);
			read.Scouts.push_back(scout);
		}
		ok = ok && in.Get(count) && count <= MAX_LOSSES;
		for (uint32_t index = 0; ok && index < count; index++) {
			Loss loss;
			uint32_t flags = 0;
			ok = in.Get_Int(loss.X) && in.Get_Int(loss.Y) && in.Get_Int(loss.Frame) && in.Get_Int(loss.Kind)
				&& in.Get_Int(loss.Target) && in.Get(flags) && in.Get_Int(loss.ID);
			loss.Dedicated = (flags & 1u) != 0;
			loss.News = (flags & 2u) != 0;
			read.Losses.push_back(loss);
		}
		ok = ok && in.Get_Int(read.ReplaceAt) && in.Get_Int(read.Backoff) && in.Get_Int(read.Guess) && in.Get_Int(read.Enemy)
			&& in.Get_Int(read.Rounds);
		uint32_t want_air = 0;
		ok = ok && in.Get_Int(read.News) && in.Get_Int(read.Want) && in.Get(want_air) && in.Get_Int(read.Pending) && in.Get_Int(read.Means)
			&& in.Get_Int(read.NextTry) && in.Get_Int(read.NextRest) && in.Get_Int(read.Sent) && in.Get_Int(read.Lost)
			&& in.Get_Int(read.TurnedBack) && in.Get_Int(read.NoScout);
		uint32_t cloak = 0;
		ok = ok && in.Get(cloak) && in.Get_Int(read.Begun) && in.Get_Int(read.WantFor) && in.Get_Int(read.PendingFor)
			&& in.Get_Int(read.RoundAt) && in.Get(count) && count <= MAX_GOALS;
		read.CloakPossible = cloak != 0;
		read.WantAir = want_air != 0;
		for (uint32_t index = 0; ok && index < count; index++) {
			TeamGoal goal;
			ok = in.Get_Int(goal.Team) && in.Get_Int(goal.Spot) && in.Get_Int(goal.Frame);
			read.Goals.push_back(goal);
		}
		if (!ok) {
			return(false);
		}
		record = read;
		return(true);
	}

	// The record's part of the frame check: 0 for a record that never started, else a hash of its bytes.
	inline uint32_t Digest(Record const & record)
	{
		if (!record.Started) {
			return(0);
		}
		AIBlock::Writer out;
		Write_Record(record, out);
		uint32_t digest = 0x53524348u;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at] | ((uint32_t)out.Bytes[at + 1] << 8) | ((uint32_t)out.Bytes[at + 2] << 16) | ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1u : digest);
	}

	// --- tactics-2441: Stage 1b Tiberium fields, crossings, between-base middle, and age-weighed secondary search ---

	enum : int
	{
		LANDMARK_FIELD = 0,
		LANDMARK_CROSSING = 1,
		LANDMARK_MIDDLE = 2,
	};

	struct FieldPoint
	{
		int X = 0;
		int Y = 0;
		int Cells = 0;

		bool operator==(FieldPoint const & other) const = default;
	};

	struct Landmark
	{
		int Kind = LANDMARK_FIELD;
		int X = 0;
		int Y = 0;
		int SeenFrame = -1;
		bool ClaimedByOwn = false;
		bool ClaimedByAlly = false;
	};

	/*
	 * Clusters map Tiberium cells once at match start into at most max_fields compact field centres.
	 * Clusters smaller than min_cells are ignored; each centre snaps to the Tiberium cell of its cluster
	 * nearest the integer centroid, sorted largest field first (ties by Y then X).
	 */
	inline std::vector<FieldPoint> Cluster_Fields(std::vector<std::pair<int, int>> const & cells, int merge_radius,
		int min_cells, int max_fields)
	{
		std::vector<FieldPoint> fields;
		if (cells.empty() || max_fields <= 0) {
			return(fields);
		}
		merge_radius = std::max(1, merge_radius);
		min_cells = std::max(1, min_cells);
		// In row order the search for a field's cells can end at the first row below its reach: no later cell is
		// nearer, and without a new member the middle of the field stays where it is.
		bool const by_rows = std::is_sorted(cells.begin(), cells.end(), [](auto const & a, auto const & b) { return(a.second < b.second); });
		std::vector<unsigned char> used(cells.size(), 0);
		std::vector<size_t> members;
		for (size_t seed = 0; seed < cells.size(); seed++) {
			if (used[seed] != 0) {
				continue;
			}
			members.clear();
			used[seed] = 1;
			members.push_back(seed);
			int64_t sum_x = cells[seed].first;
			int64_t sum_y = cells[seed].second;
			int cx = cells[seed].first;
			int cy = cells[seed].second;
			for (size_t other = seed + 1; other < cells.size(); other++) {
				if (by_rows && cells[other].second > cy + merge_radius) {
					break;
				}
				if (used[other] != 0) {
					continue;
				}
				if (Cell_Distance(cx, cy, cells[other].first, cells[other].second) <= merge_radius) {
					used[other] = 1;
					members.push_back(other);
					sum_x += cells[other].first;
					sum_y += cells[other].second;
					cx = (int)(sum_x / (int64_t)members.size());
					cy = (int)(sum_y / (int64_t)members.size());
				}
			}
			if ((int)members.size() < min_cells) {
				continue;
			}
			int const avg_x = (int)(sum_x / (int64_t)members.size());
			int const avg_y = (int)(sum_y / (int64_t)members.size());
			size_t best_member = members[0];
			int best_dist = Cell_Distance(avg_x, avg_y, cells[best_member].first, cells[best_member].second);
			for (size_t idx : members) {
				int const d = Cell_Distance(avg_x, avg_y, cells[idx].first, cells[idx].second);
				if (d < best_dist) {
					best_dist = d;
					best_member = idx;
				}
			}
			fields.push_back(FieldPoint{ cells[best_member].first, cells[best_member].second, (int)members.size() });
		}
		std::sort(fields.begin(), fields.end(), [](FieldPoint const & a, FieldPoint const & b) {
			if (a.Cells != b.Cells) {
				return(a.Cells > b.Cells);
			}
			return(a.Y != b.Y ? a.Y < b.Y : a.X < b.X);
		});
		if ((int)fields.size() > max_fields) {
			fields.resize((size_t)max_fields);
		}
		return(fields);
	}

	/// True when (px,py) lies roughly between home (hx,hy) and at least one anchor (found base or unruled start).
	inline bool Between_Bases(int hx, int hy, std::vector<std::pair<int, int>> const & anchors, int px, int py, int margin = 12)
	{
		margin = std::max(0, margin);
		for (auto const & [ax, ay] : anchors) {
			int const direct = Cell_Distance(hx, hy, ax, ay);
			if (direct <= 0) {
				continue;
			}
			int const via = Cell_Distance(hx, hy, px, py) + Cell_Distance(px, py, ax, ay);
			if (via <= direct + margin) {
				return(true);
			}
		}
		return(false);
	}

	/*
	 * Picks the highest-value secondary landmark (Tiberium field, bridge/tunnel crossing, or between-bases middle).
	 * Pass 0 avoids landmarks claimed by an allied computer's scout so allies split unvisited fields; pass 1 allows
	 * sharing only when no unclaimed landmark remains.
	 */
	inline int Pick_Secondary_Landmark(std::vector<Landmark> const & landmarks, int sx, int sy, int hx, int hy,
		std::vector<std::pair<int, int>> const & anchors, int now, int revisit_frames, int age_frames_per_cell)
	{
		age_frames_per_cell = std::max(1, age_frames_per_cell);
		revisit_frames = std::max(0, revisit_frames);
		for (int pass = 0; pass < 2; pass++) {
			int best = -1;
			int best_score = -0x3FFFFFFF;
			for (int index = 0; index < (int)landmarks.size(); index++) {
				Landmark const & lm = landmarks[index];
				if (lm.ClaimedByOwn || (pass == 0 && lm.ClaimedByAlly)) {
					continue;
				}
				if (lm.SeenFrame >= 0 && now - lm.SeenFrame < revisit_frames) {
					continue;
				}
				int score = -Cell_Distance(sx, sy, lm.X, lm.Y);
				if (lm.SeenFrame < 0) {
					score += 300;
				} else {
					score += std::min(300, std::max(0, now - lm.SeenFrame) / age_frames_per_cell);
				}
				switch (lm.Kind) {
					case LANDMARK_FIELD: score += 60; break;
					case LANDMARK_CROSSING: score += 45; break;
					default: score += 30; break;
				}
				if (Between_Bases(hx, hy, anchors, lm.X, lm.Y)) {
					score += 80;
				}
				if (best < 0 || score > best_score) {
					best = index;
					best_score = score;
				}
			}
			if (best >= 0) {
				return(best);
			}
		}
		return(-1);
	}

	/*
	 * Lower-is-better sector score for secondary map exploration: never-seen sectors come first by distance,
	 * then seen sectors weighed continuously by how long each has gone unseen against distance.
	 */
	constexpr int Sector_Age_Score(int distance, int seen_frame, int now, int age_frames_per_cell, int jitter)
	{
		int const step = age_frames_per_cell > 0 ? age_frames_per_cell : 1;
		if (seen_frame < 0) {
			return(distance + jitter - 10000);
		}
		int const age = now > seen_frame ? now - seen_frame : 0;
		int const credit = age / step > 600 ? 600 : age / step;
		return(distance - credit + jitter);
	}
}
