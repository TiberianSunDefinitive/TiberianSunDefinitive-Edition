/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "do.hh"
#include "tc32/tc_look.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

/*
 * The picture an infantry soldier is drawn with between simulation ticks, and the in-between pictures a side's
 * sheet may carry for it (INFFRAMES.INI). Pure presentation logic: it reads recorded stages and never writes any.
 *
 * A sheet keeps the stock pictures first, in stock order, and its in-betweens after them; the second half of the
 * file holds the shadows of both, as in every soldier sheet. One section per sheet names them:
 *
 *   [E1GDI]
 *   Stock=292        pictures of the stock sheet (half its frame count)
 *   Walk=292,4       first in-between, and into how many parts each stage is split
 *
 * In-between s (1 .. sub - 1) after stage k of facing slot d is first + (d * count + k) * (sub - 1) + (s - 1).
 */
namespace InfantryFrames
{
	/*
	 * What the HD sheets of a type are named after. Mostly that is its picture (SLAVHD.SHP for SLAV), but the original art
	 * lends four pictures to other characters, and maps give a type a new part by a Name= of their own. Those have sheets
	 * of their own. The names in the maps are the original English ones.
	 */
	struct SheetName
	{
		std::string Stem;
		bool Split = false;		// A sheet per side, <stem>GDI.SHP and <stem>NOD.SHP, in place of <stem>HD.SHP.
	};

	inline SheetName Sheet_Of(std::string_view picture, std::string_view type, std::string_view name)
	{
		auto const upper = [](char c) { return(char(std::toupper((unsigned char)c))); };
		auto const starts = [&](std::string_view text, std::string_view with) {
			return(text.size() >= with.size() && std::equal(with.begin(), with.end(), text.begin(), [&](char a, char b) { return(a == upper(b)); }));
		};
		auto const is = [&](std::string_view text, std::string_view what) {
			return(text.size() == what.size() && starts(text, what));
		};

		if (is(picture, "SLAV")) {
			if (is(type, "SLAV") && starts(name, "SLAVI")) return{std::string(picture)};	// Slavik himself.
			struct Part { std::string_view Name; char const * Stem; };
			static constexpr Part PARTS[] = {
				{"RIOT", "RIOT"},					// GDI's riot infantry.
				{"COMMANDER", "MICHAEL"},			// GDI's commander.
				{"CAPTURED COMMANDER", "CMDNOD"},	// Nod's.
				{"HASSAN", "HASSAN"},
				{"TOXIN", "TOXIN"},
				{"PRIEST", "PRIEST"},
			};
			for (Part const & part : PARTS) {
				if (starts(name, part.Name)) return{part.Stem};
			}
			return{"ELITE"};						// The Elite Cadre and everyone else with his picture.
		}
		if (is(picture, "MUTANT") && starts(name, "JAKE")) return{"JAKE"};
		if (is(picture, "CIV2") && starts(name, "MORTIMER")) return{"MORTIMER"};
		if (is(picture, "CIV3") && is(type, "CTECH") && !starts(name, "BELIEVER")) return{"TECH", true};
		return{std::string(picture)};
	}


	/*
	 * Which soldiers glide between ticks. A soldier drawn from the six stock walk pictures slides under held legs
	 * while its body glides, so only sheets with in-betweens do; every other soldier steps with the tick.
	 */
	enum class GlideRule { NONE, WITH_IN_BETWEENS, EVERYONE };
	inline constexpr GlideRule GLIDE_RULE = GlideRule::WITH_IN_BETWEENS;

	inline constexpr bool Glides(bool in_betweens, GlideRule rule = GLIDE_RULE)
	{
		return(rule == GlideRule::EVERYONE || (rule == GlideRule::WITH_IN_BETWEENS && in_betweens));
	}


	enum RunType { RUN_WALK, RUN_CRAWL, RUN_FIRE_UP, RUN_FIRE_PRONE, RUN_LIE_DOWN, RUN_GET_UP, RUN_IDLE1, RUN_IDLE2, RUN_DIE1, RUN_DIE2, RUN_DIE5, RUN_FLY, RUN_HOVER, RUN_FIRE_FLY, RUN_TUMBLE, RUN_TURN, RUN_COUNT, RUN_NONE = -1 };

	inline char const * const RUN_NAMES[RUN_COUNT] = {
		"Walk", "Crawl", "FireUp", "FireProne", "LieDown", "GetUp", "Idle1", "Idle2", "Die1", "Die2", "Die5", "Fly", "Hover", "FireFly", "Tumble", "Turn"
	};

	inline constexpr int SLOTS = 8;			// Facings of a soldier sheet.
	inline constexpr int MAX_SUB = 16;

	inline RunType Run_Of(DoType doing)
	{
		switch (doing) {
			case DO_WALK:				return(RUN_WALK);
			case DO_CRAWL:				return(RUN_CRAWL);
			case DO_FIRE_WEAPON:		return(RUN_FIRE_UP);
			case DO_FIRE_PRONE:			return(RUN_FIRE_PRONE);
			case DO_LIE_DOWN:			return(RUN_LIE_DOWN);
			case DO_GET_UP:				return(RUN_GET_UP);
			case DO_IDLE1:				return(RUN_IDLE1);
			case DO_IDLE2:				return(RUN_IDLE2);
			case DO_GUN_DEATH:			return(RUN_DIE1);
			case DO_EXPLOSION_DEATH:	return(RUN_DIE2);
			case DO_FIRE_DEATH:			return(RUN_DIE5);
			case DO_FLY:				return(RUN_FLY);
			case DO_HOVER:				return(RUN_HOVER);
			case DO_FIREFLY:			return(RUN_FIRE_FLY);
			case DO_TUMBLE:				return(RUN_TUMBLE);
			default:					return(RUN_NONE);
		}
	}

	inline bool Is_Looping(DoType doing)
	{
		return(doing == DO_WALK || doing == DO_CRAWL || doing == DO_FLY || doing == DO_HOVER);
	}

	inline bool Is_Standing_Idle(DoType doing)
	{
		return(doing == DO_IDLE1 || doing == DO_IDLE2 || doing == DO_STAND_GUARD);
	}


	inline bool Turns_On_Spot(DoType doing)
	{
		return(doing == DO_NOTHING || doing == DO_STAND_READY || Is_Standing_Idle(doing));
	}


	inline bool Plays_On(DoType doing)
	{
		return(Is_Looping(doing) || doing == DO_LIE_DOWN || doing == DO_GET_UP || Is_Standing_Idle(doing));
	}


	struct Run
	{
		int First = 0;
		int Sub = 0;	// 0: the sheet has none for this action.
	};

	struct Table
	{
		int Stock = 0;	// 0: no usable section.
		Run Runs[RUN_COUNT];
	};

	// The part of an action's sequence entry (DoInfoStruct) the lookup needs.
	struct Sequence
	{
		int Frame = 0;
		int Count = 0;
		int Jump = 0;
	};

	// Reads "first,sub". False, leaving run alone, when it is not two sensible numbers.
	inline bool Parse_Run(char const * text, Run & run)
	{
		int first = 0;
		int sub = 0;
		char rest = '\0';
		if (text == nullptr || std::sscanf(text, "%d ,%d %c", &first, &sub, &rest) != 2 || first < 0 || first > 32767 || sub < 1 || sub > MAX_SUB) {
			return(false);
		}
		run.First = first;
		run.Sub = sub;
		return(true);
	}

	// How many in-betweens a run holds.
	inline int Run_Length(RunType type, Run const & run, Sequence const & sequence)
	{
		if (run.Sub <= 1) {
			return(0);
		}
		int const stages = (type == RUN_TURN) ? SLOTS : std::max(sequence.Count, 0) * (sequence.Jump > 0 ? SLOTS : 1);
		return(stages * (run.Sub - 1));
	}

	/*
	 * May a sheet with this many pictures (half its frame count) be drawn by this table? Every run must lie
	 * between the stock pictures and the sheet's end. sequences is indexed by DoType.
	 */
	inline bool Fits(Table const & table, int stock_pictures, int sheet_pictures, Sequence const (& sequences)[DO_COUNT])
	{
		if (table.Stock <= 0 || table.Stock != stock_pictures || sheet_pictures <= stock_pictures) {
			return(false);
		}
		bool any = false;
		for (int doing = DO_FIRST; doing <= DO_COUNT; doing++) {
			RunType const type = (doing == DO_COUNT) ? RUN_TURN : Run_Of(DoType(doing));
			if (type == RUN_NONE) continue;
			int const length = Run_Length(type, table.Runs[type], sequences[type == RUN_TURN ? DO_STAND_READY : doing]);
			if (length == 0) continue;
			if (table.Runs[type].First < table.Stock || table.Runs[type].First + length > sheet_pictures) {
				return(false);
			}
			any = true;
		}
		return(any);
	}


	/*
	 * Which of a soldier's HD sheets (0 for NAMEHD.SHP, 1 for NAMEHD_2.SHP) the object with this number is drawn from,
	 * or -1 for the stock picture. usable says which sheets there are. Where the stock picture has several looks, an
	 * object keeps the look it has there (stock_look); else it wears one of the usable sheets for as long as it exists.
	 * first_look is the look the first sheet shows this object: not 0 only where that sheet has several true-colour files.
	 */
	inline int Pick_Sheet(unsigned int object, int stock_looks, int stock_look, int first_look, bool const (& usable)[tc32::kMaxLooks])
	{
		if (stock_looks > 1) {
			if (first_look == stock_look && usable[0]) return(0);
			return(stock_look > 0 && stock_look < tc32::kMaxLooks && usable[stock_look] ? stock_look : -1);
		}
		int sheets[tc32::kMaxLooks];
		int count = 0;
		for (int look = 0; look < tc32::kMaxLooks; look++) {
			if (usable[look]) sheets[count++] = look;
		}
		return(count > 0 ? sheets[tc32::LookOf(object, count)] : -1);
	}


	// May this HD sheet stand in for an animation's stock sheet? The game counts the stages, so the pictures must be as many.
	inline constexpr bool Fits_Anim(int stock_width, int stock_height, int stock_count, int width, int height, int count)
	{
		return(count > 1 && count == stock_count && width >= stock_width && height >= stock_height);
	}


	// What a soldier was doing at the end of one simulation tick.
	struct Moment
	{
		DoType Doing = DO_NOTHING;
		int Stage = 0;
		int Timer = 0;
		int Rate = 0;
		int Slot = 0;		// Facing slot of the sheet, 0 .. 7.
		float Turn = 0.0f;	// Facing slot shown while standing ready, between slots in a turn; 0 up to 8.
		float Walked = 0.0f;	// How often he has gone through the walk since he set off, 0 when he is not on his way,
		float Crawled = 0.0f;	// and through the crawl;
		float WalkPace = 0.0f;	// and by how much of each a tick takes him on.
		float CrawlPace = 0.0f;
	};

	// How often that is a share of a tick after a moment: on the way to the next one, or to the end of the tick he stops in.
	inline float Cycles_At(float now, float next, float pace, float share)
	{
		return(next > 0.0f ? std::lerp(now, next, share) : now > 0.0f ? now + pace * share : 0.0f);
	}

	// Each man's own place in the walk, 0 up to 1, so that a group does not go in one step.
	inline float Own_Place(int object)
	{
		double const place = double(unsigned(object)) * 0.6180339887498949;
		return(float(place - std::floor(place)));
	}

	/*
	 * How far the picture lies inside the recorded stage, 0 to just under 1. A stage's timer reads rate - 1 at the
	 * end of the tick that began it and 0 at the end of its last; share is the part of the next tick already shown.
	 */
	inline float Stage_Share(int rate, int timer, float share)
	{
		if (rate <= 0) {
			return(0.0f);
		}
		float const run = float(rate - 1 - std::clamp(timer, 0, rate - 1)) + std::clamp(share, 0.0f, 1.0f);
		return(std::clamp(run / float(rate), 0.0f, 0.9999f));
	}

	// Fractional periods alternate adjacent integer delays. A boosted crawl can
	// cross more than one picture per tick. No additional saved timer is needed.
	struct WalkTiming { int Delay, Advance; };
	inline WalkTiming Walk_Timing(DoType action, int speed, int nominal, unsigned tick)
	{
		int const base = action == DO_CRAWL ? 1 : 3;
		int const ratio = std::clamp(1000 * speed / std::max(nominal, 1), 500, 2200);
		// Count ticks to the next crossing, even when consecutive delays differ.
		unsigned const period = unsigned(base * 1000);
		unsigned const elapsed = (tick % period) * unsigned(ratio) % period;
		if (unsigned(ratio) > period) return { 1, int((elapsed + ratio) / period) };
		return { int((period - elapsed + ratio - 1) / ratio), 1 };
	}

	// The stock picture of a recorded moment, as InfantryClass::Shape_Number picks it.
	inline int Stock_Picture(Moment const & moment, Sequence const & sequence)
	{
		int const stage = moment.Stage % std::max(sequence.Count, 1);
		return(sequence.Frame + stage + (sequence.Jump > 0 ? moment.Slot * sequence.Jump : 0));
	}

	/*
	 * The picture to draw for a moment, share of a tick later. Without a table, or where the table has nothing for
	 * the action, this is the stock picture. The last stage holds its picture unless the action plays on.
	 */
	inline int Picture(Table const * table, Moment const & moment, float share, Sequence const & sequence)
	{
		int const stock = Stock_Picture(moment, sequence);
		RunType const type = Run_Of(moment.Doing);
		if (table == nullptr || type == RUN_NONE || table->Runs[type].Sub <= 1 || sequence.Count <= 0 || moment.Stage < 0) {
			return(stock);
		}
		Run const & run = table->Runs[type];
		int const stage = moment.Stage % sequence.Count;
		int const part = int(Stage_Share(moment.Rate, moment.Timer, share) * float(run.Sub));
		if (part <= 0 || (stage == sequence.Count - 1 && !Plays_On(moment.Doing))) {
			return(stock);
		}
		int const slot = sequence.Jump > 0 ? moment.Slot : 0;
		return(run.First + (slot * sequence.Count + stage) * (run.Sub - 1) + std::min(part, run.Sub - 1) - 1);
	}


	// A turn on the spot shows a slot (45 degrees) in two ticks; the simulation itself turns at once.
	inline constexpr float TURN_SLOTS_PER_TICK = 0.5f;

	inline float Wrap_Turn(float turn)
	{
		float const wrapped = turn - std::floor(turn / float(SLOTS)) * float(SLOTS);
		return(wrapped < float(SLOTS) ? wrapped : 0.0f);
	}

	// The short way round from one slot position to another, -4 up to 4.
	inline float Turn_Difference(float from, float to)
	{
		return(Wrap_Turn(to - from + float(SLOTS / 2)) - float(SLOTS / 2));
	}

	inline float Turn_Step(Moment const & before, DoType doing, int slot)
	{
		if (!Turns_On_Spot(before.Doing) || !Turns_On_Spot(doing)) {
			return(float(slot));
		}
		float const left = Turn_Difference(before.Turn, float(slot));
		return(std::fabs(left) <= TURN_SLOTS_PER_TICK ? float(slot) : Wrap_Turn(before.Turn + std::copysign(TURN_SLOTS_PER_TICK, left)));
	}

	// The picture of a soldier standing ready at a turn position. ready is that pose's sequence: one picture a facing.
	inline int Turn_Picture(Table const & table, float turn, Sequence const & ready)
	{
		Run const & run = table.Runs[RUN_TURN];
		if (run.Sub <= 1) {
			int const nearest = int(std::lround(Wrap_Turn(turn))) & (SLOTS - 1);
			return(ready.Frame + nearest * ready.Jump);
		}
		int const parts = int(std::lround(Wrap_Turn(turn) * float(run.Sub))) % (SLOTS * run.Sub);
		int const slot = parts / run.Sub;
		int const part = parts % run.Sub;
		return(part == 0 ? ready.Frame + slot * ready.Jump : run.First + slot * (run.Sub - 1) + part - 1);
	}
}
