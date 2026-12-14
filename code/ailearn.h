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
#include <cstdio>
#include <vector>

/*
 * Stage 6 of the computer-player overhaul, learning within a match (modernization/docs/_triage/plan-ai-overhaul-v2.md,
 * "Stage 6"), free of engine types so that tests/ailearn runs it alone. A "new" computer house notices only what its
 * own units met or saw, and moves within limits:
 *
 *   kinds    what killed its units (infantry, vehicles, aircraft, defences) moves the weight of the team types that
 *            answer that kind: data value x evidence factor (half to double) + stage 3's result offset. The factors
 *            are set per draw for each group (attack, defence) of the triggers that can be drawn, against the group's
 *            mean answer weighted by the data values, and scaled down together until all lie within the bounds, so
 *            that the sum of data value x (factor - 100) of a group is 0: weight moves between teams of a group and
 *            how often it attacks is not touched (Draw_Factors);
 *   side     where attacks on its base came from moves where its idle defenders wait, and adds a tower toward that
 *            side only when what came that way was worth more than the tower (at most Towers);
 *   crossing a wave that died on its way after taking one crossing (bridge or tunnel; taken = members came near both of
 *            its ends) twice makes the next wave take another; with no other, the next wave leaves a little later;
 *   weak     within a base, the army aims at the spot it has seen least guarded;
 *   when     after two attacks on its base, an army due to leave around the time the next is expected stays home
 *            until that time has passed; FadeEvents waves sent without an attack clear the attack times;
 *   sensor   losses to units that cloak, once worth more than a mobile sensor array, put one array at home where it
 *            covers the yard and the factories (needs a radar; one at a time; replaced only while the evidence lasts).
 *
 * Evidence fades by events, not by time: after FadeEvents waves sent or attacks on it with no such loss, it halves.
 * The level sets the speed (Easy slow, Medium half, Hard full). The record is the LERN record of the computer memory
 * block (aimemory.h). Whole numbers only.
 */
namespace AILearn
{
	constexpr uint32_t RECORD_VERSION = 2;	// 2: WhenQuiet and the crossing ends seen (fix round of the review)
	constexpr int KINDS = 4;
	constexpr int SIDES = 8;
	constexpr int LEVELS = 3;			// Easy, Medium, Hard (computerlevel.h)
	constexpr int MAX_ATTACKS = 6;		// frames of the latest attacks on its base kept
	constexpr int MAX_CROSSINGS = 16;	// crossings with a result kept (the oldest goes first)
	constexpr int MAX_ADAPTS = 16;		// adaptations kept for the score screen and the summary
	constexpr int MAX_ROUTES = 4;		// as AIArmy::MAX_ROUTES
	constexpr int MAX_NEAR = 8;			// crossing ends a marching wave came near, kept until it takes a crossing
	constexpr int EVIDENCE_CAP = 1000000;	// credits; keeps the sums far from overflow
	constexpr int START_CAP = 1000000;	// a trigger's data value as the per-draw factors count it
	constexpr int GAIN_CAP = 100000;	// percent
	constexpr int FACTOR_CAP = 1000;	// percent: FactorMax at most

	// What killed a unit of the house (by the killer).
	enum : int { KIND_INFANTRY = 0, KIND_VEHICLE = 1, KIND_AIRCRAFT = 2, KIND_DEFENCE = 3 };

	// Kinds of adaptation (for the score screen and the summary).
	enum : int { ADAPT_KIND = 0, ADAPT_SIDE = 1, ADAPT_TOWER = 2, ADAPT_CROSS = 3, ADAPT_WHEN = 4, ADAPT_SENSOR = 5 };

	// The sensor at home.
	enum : int { SENSOR_NONE = 0, SENSOR_WANTED = 1, SENSOR_BUILT = 2, SENSOR_HELD = 3 };

	// The rules values (RulesClass::Learn); see rules.cpp for the keys. Credits, percents, cells and frames.
	struct Values
	{
		int Full = 3000;			// credits lost to one kind at which its evidence is full
		int Gain = 200;				// percent: how far one point of answer above the group's mean moves the factor at full evidence
		int FactorMin = 50;			// percent: the evidence factor's bounds (plan: half to double)
		int FactorMax = 200;
		int FadeEvents = 2;			// waves sent or attacks on its base with no such loss after which evidence halves
		int Level[LEVELS] = { 25, 50, 100 };	// percent of the learning speed at Easy, Medium, Hard
		int SideMin = 1000;			// credits of attackers from one side before its defenders wait there
		int SideShare = 50;			// percent of all attackers' value that side must hold
		int SideCells = 7;			// cells from home toward that side where idle defenders wait
		int SidePeriod = 450;		// frames between two passes that move idle defenders
		int Towers = 2;				// new towers toward a side at most (plan: 2 or 3)
		int CrossFails = 2;			// waves lost after one crossing before the next takes another (plan: two results)
		int CrossNear = 3;			// cells from a crossing's end within which a unit counts as taking it
		int CrossDetour = 175;		// percent of the straight way from home to the target a way through another crossing may be
		int CrossTarget = 20;		// cells: a result at a crossing counts for targets this close to the one it was taken for
		int CrossWait = 900;		// frames the next wave waits at home when no other crossing will do
		int WeakRange = 10;			// cells from the base's centre within which a less guarded spot is taken
		int WeakRadius = 6;			// cells around a spot whose seen defences count
		int WeakShare = 50;			// percent of the centre's defence a spot must stay under
		int WhenAttacks = 2;		// attacks on its base before it keeps the army home around their time (plan: after two)
		int WhenWindow = 600;		// frames either side of the expected attack
		int Sensor = 1;				// a mobile sensor array at home after losses to units that cloak
		int SensorReach = 4;		// cells around the spot that covers the yard and the factories it may deploy within
		int SensorRetry = 1800;		// frames before it tries again after a sensor could not deploy
	};

	struct Crossing
	{
		int X = -1;			// the crossing's first end (ZoneConnectionClass::From), its key
		int Y = -1;
		int TargetX = -1;	// the target of the wave whose result this is
		int TargetY = -1;
		int Fails = 0;		// waves lost after taking it since its last success
	};

	struct Adapt
	{
		int Frame = -1;
		int What = ADAPT_KIND;
		int Detail = 0;		// the kind, the side
		int Count = 0;		// losses, credits, waves: what the line names
	};

	struct Record
	{
		// kinds
		int Evidence[KINDS] = {};	// credits lost to each kind (times the level's percent), fading
		int Losses[KINDS] = {};		// units lost to each kind since its evidence was last empty
		int Quiet[KINDS] = {};		// events since the last loss to each kind
		int Noted = 0;				// bits: kinds whose adaptation was named (cleared when the evidence fades below a quarter)
		// sensor at home
		int Cloak = 0;				// credits lost to units that cloak (times the level's percent), fading
		int CloakLosses = 0;
		int CloakQuiet = 0;
		int SensorState = SENSOR_NONE;
		int SensorType = -1;		// UnitTypes index ordered (SENSOR_WANTED)
		int SensorId = -1;			// AbstractClass::ID of the unit built or held
		int SensorNext = -1;		// frame before which it does not try again
		int SensorOrders = 0;
		int SensorDeploys = 0;
		// side
		int Side[SIDES] = {};		// credits of attackers on its base from each side, fading
		int SideQuiet[SIDES] = {};
		int Watch = -1;				// the side its idle defenders wait toward, -1 none
		int Watches = 0;			// passes that moved defenders
		int Moved = 0;				// defenders moved
		int Towers = 0;				// towers placed toward a side
		int TowerPending = -1;		// the side of a tower whose node waits for the base planner, -1 none
		// crossing
		int ArmyId = -1;			// the army whose crossing is being watched
		int ArmyCrossX = -1;		// the crossing it took (its key), -1 none seen
		int ArmyCrossY = -1;
		int ArmyTargetX = -1;
		int ArmyTargetY = -1;
		int Nears = 0;				// crossing ends its members came near so far (a crossing is taken at its other end)
		int NearX[MAX_NEAR] = {};
		int NearY[MAX_NEAR] = {};
		int ViaArmy = -1;			// the army sent through another crossing, -1 none
		int ViaX = -1;				// its point at the crossing
		int ViaY = -1;
		int StageX[MAX_ROUTES] = {};	// its staging points, kept while it goes to the crossing first
		int StageY[MAX_ROUTES] = {};
		int WaitArmy = -1;			// the army that was given the extra wait (once per army)
		int Vias = 0;				// waves sent through another crossing
		int CrossWaits = 0;			// waves that waited for want of another crossing
		std::vector<Crossing> Crossings;
		// when
		std::vector<int> Attacks;	// frames of the latest attacks on its base (incidents opened), oldest first
		int WhenQuiet = 0;			// waves sent since the last attack on its base (FadeEvents of them clear Attacks)
		int Holds = 0;				// armies kept home around an expected attack
		// weak
		int Weak = 0;				// armies aimed at a less guarded spot of a base
		// the record of what changed
		int Events = 0;				// waves sent and attacks on its base
		std::vector<Adapt> Adapts;
	};

	/// The share of a level's learning speed, percent (level 0 Easy .. 2 Hard).
	inline int Level_Percent(int level, Values const & values)
	{
		return(std::clamp(values.Level[std::clamp(level, 0, LEVELS - 1)], 0, 100));
	}

	/// How many results a rule that needs base results at full speed needs at percent of the speed; INT_MAX at 0.
	inline int Needed(int base, int percent)
	{
		if (percent <= 0) {
			return(INT_MAX);
		}
		base = std::max(1, base);
		return((int)(((int64_t)base * 100 + percent - 1) / percent));
	}

	/// A loss of value credits to a killer of kind: the evidence grows by the level's percent of it.
	inline void Note_Loss(Record & record, int kind, int value, int percent)
	{
		if (kind < 0 || kind >= KINDS || value <= 0 || percent <= 0) {
			return;
		}
		record.Evidence[kind] = (int)std::min<int64_t>(EVIDENCE_CAP, (int64_t)record.Evidence[kind] + (int64_t)value * percent / 100);
		record.Losses[kind]++;
		record.Quiet[kind] = 0;
	}

	/// A loss to a unit that cloaks.
	inline void Note_Cloak_Loss(Record & record, int value, int percent)
	{
		if (value <= 0 || percent <= 0) {
			return;
		}
		record.Cloak = (int)std::min<int64_t>(EVIDENCE_CAP, (int64_t)record.Cloak + (int64_t)value * percent / 100);
		record.CloakLosses++;
		record.CloakQuiet = 0;
	}

	/// One more event without a loss for a piece of evidence: at fade events it halves (and its count with it); true when it
	/// halved.
	inline bool Fade_One(int & evidence, int & quiet, int & losses, int fade)
	{
		if (evidence <= 0) {
			quiet = 0;
			losses = 0;
			evidence = 0;
			return(false);
		}
		quiet++;
		if (quiet < std::max(1, fade)) {
			return(false);
		}
		quiet = 0;
		evidence /= 2;
		losses = evidence > 0 ? (losses + 1) / 2 : 0;
		return(true);
	}

	/// A wave left or its base was attacked: every piece of evidence not renewed for fade events halves. Returns a bit per
	/// kind that halved (bit KINDS: the cloak evidence; bits KINDS+1 ..: the sides).
	inline int Note_Event(Record & record, Values const & values)
	{
		record.Events++;
		int halved = 0;
		for (int kind = 0; kind < KINDS; kind++) {
			if (Fade_One(record.Evidence[kind], record.Quiet[kind], record.Losses[kind], values.FadeEvents)) {
				halved |= 1 << kind;
			}
		}
		if (Fade_One(record.Cloak, record.CloakQuiet, record.CloakLosses, values.FadeEvents)) {
			halved |= 1 << KINDS;
		}
		for (int side = 0; side < SIDES; side++) {
			int none = 0;
			if (Fade_One(record.Side[side], record.SideQuiet[side], none, values.FadeEvents)) {
				halved |= 1 << (KINDS + 1 + side);
			}
		}
		return(halved);
	}

	/// How full the evidence of a kind is, percent (0 to 100).
	inline int Pressure(Record const & record, int kind, Values const & values)
	{
		if (kind < 0 || kind >= KINDS || values.Full <= 0) {
			return(0);
		}
		return((int)std::min<int64_t>(100, (int64_t)record.Evidence[kind] * 100 / values.Full));
	}

	/// a x b / c rounded toward zero, the product taken in 128 bits (c != 0); held within the 64-bit range.
	inline int64_t Mul_Div(int64_t a, int64_t b, int64_t c)
	{
		if (a == 0 || b == 0 || c == 0) {
			return(0);
		}
		bool const negative = ((a < 0) != (b < 0)) != (c < 0);
		uint64_t const ua = a < 0 ? 0 - (uint64_t)a : (uint64_t)a;
		uint64_t const ub = b < 0 ? 0 - (uint64_t)b : (uint64_t)b;
		uint64_t const uc = c < 0 ? 0 - (uint64_t)c : (uint64_t)c;
		uint64_t const mask = 0xFFFFFFFFu;
		uint64_t const p0 = (ua & mask) * (ub & mask);
		uint64_t const p1 = (ua & mask) * (ub >> 32);
		uint64_t const p2 = (ua >> 32) * (ub & mask);
		uint64_t const p3 = (ua >> 32) * (ub >> 32);
		uint64_t const mid = (p0 >> 32) + (p1 & mask) + (p2 & mask);
		uint64_t const lo = (p0 & mask) | (mid << 32);
		uint64_t const hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
		uint64_t q_hi = 0;
		uint64_t q_lo = 0;
		uint64_t rest = 0;
		for (int bit = 127; bit >= 0; bit--) {
			uint64_t const next = bit >= 64 ? (hi >> (bit - 64)) & 1u : (lo >> bit) & 1u;
			bool const carry = (rest >> 63) != 0;
			rest = (rest << 1) | next;
			if (carry || rest >= uc) {
				rest -= uc;
				if (bit >= 64) {
					q_hi |= (uint64_t)1 << (bit - 64);
				} else {
					q_lo |= (uint64_t)1 << bit;
				}
			}
		}
		if (q_hi != 0 || q_lo > (uint64_t)INT64_MAX) {
			return(negative ? -INT64_MAX : INT64_MAX);
		}
		return(negative ? -(int64_t)q_lo : (int64_t)q_lo);
	}

	/// A trigger that can be drawn now, as the per-draw factors see it.
	struct Drawable
	{
		int Start = 0;				// its data value (the rules' weight)
		int Own = 0;				// stage 3's weight (the data value and the result offset)
		bool Defence = false;		// its group: base defence or attack
		int Answer[KINDS] = {};		// its answer to each kind, whole percents
	};

	/*
	 * The evidence factors of one draw (the plan's formula: data value x evidence factor + result offset), per group of
	 * the triggers that can be drawn (attack, defence), so that the group's total stays as it was:
	 *
	 *   w_i       the data value (held within 0 .. START_CAP); W the sum over the group, S_k the sum of w_i x answer_ik;
	 *   m_k       S_k / W, the mean answer weighted by the data values;
	 *   d_i       sum over kinds of pressure_k x (answer_ik - m_k) x Gain / 10000, the factor's move in percent;
	 *   s         the largest scale (0 .. 10000, in hundredths of a percent) that keeps every 100 + d_i x s / 10000
	 *             within FactorMin .. FactorMax;
	 *   factor_i  100 + d_i x s / 10000;  delta_i = w_i x (factor_i - 100) / 100, the weight it gains or gives (from the
	 *             unrounded factor).
	 *
	 * sum of w_i x d_i is 0 by the choice of m_k (computed exactly: d_i x W x 10000 is a whole number), so the sum of the
	 * deltas is 0 but for rounding toward zero, less than 1 per trigger. A trigger joins its group only when its own
	 * weight can give the largest cut and keep 1 (stage 3 holds it lower already): no weight is ever held up at 1, which
	 * would add to the total. Others keep factor 100 and delta 0. factor and delta: one entry per draw, in its order.
	 */
	inline void Draw_Factors(std::vector<Drawable> const & draws, int const pressure[KINDS], Values const & values, std::vector<int> & factor,
		std::vector<int> & delta)
	{
		factor.assign(draws.size(), 100);
		delta.assign(draws.size(), 0);
		int64_t const gain = std::clamp(values.Gain, 0, GAIN_CAP);
		int64_t const low = std::clamp(std::min(values.FactorMin, values.FactorMax), 1, 100);
		int64_t const high = std::clamp(values.FactorMax, 100, FACTOR_CAP);
		int64_t press[KINDS] = {};
		bool any = false;
		for (int kind = 0; kind < KINDS; kind++) {
			press[kind] = std::clamp(pressure[kind], 0, 100);
			any = any || press[kind] > 0;
		}
		if (gain <= 0 || !any || (low == 100 && high == 100)) {
			return;
		}
		for (int group = 0; group < 2; group++) {
			std::vector<size_t> members;
			int64_t total = 0;
			int64_t sums[KINDS] = {};
			for (size_t index = 0; index < draws.size(); index++) {
				Drawable const & draw = draws[index];
				int64_t const w = std::clamp<int64_t>(draw.Start, 0, START_CAP);
				if ((draw.Defence ? 1 : 0) != group || w <= 0 || (int64_t)draw.Own - 1 < w * (100 - low) / 100) {
					continue;
				}
				members.push_back(index);
				total += w;
				for (int kind = 0; kind < KINDS; kind++) {
					sums[kind] += w * std::clamp(draw.Answer[kind], 0, 100);
				}
			}
			if (members.size() < 2 || total <= 0 || total > (int64_t)10000000000) {
				continue;
			}
			// e_i = d_i x W x 10000 / Gain, a whole number; the bounds give the scale s. Then
			// factor_i - 100 = e_i x Gain x s / (W x 10^8) and delta_i = w_i x e_i x Gain x s / (W x 10^10), each divided in
			// two steps (one rounding toward zero, as one division would).
			std::vector<int64_t> moves(members.size(), 0);
			int64_t scale = 10000;
			for (size_t at = 0; at < members.size(); at++) {
				Drawable const & draw = draws[members[at]];
				int64_t move = 0;
				for (int kind = 0; kind < KINDS; kind++) {
					move += press[kind] * ((int64_t)std::clamp(draw.Answer[kind], 0, 100) * total - sums[kind]);
				}
				moves[at] = move;
				if (move > 0) {
					scale = std::min(scale, Mul_Div((high - 100) * 100000000, total, move) / gain);
				} else if (move < 0) {
					scale = std::min(scale, Mul_Div((100 - low) * 100000000, total, -move) / gain);
				}
			}
			if (scale <= 0) {
				continue;
			}
			for (size_t at = 0; at < members.size(); at++) {
				size_t const index = members[at];
				int64_t const w = std::clamp<int64_t>(draws[index].Start, 0, START_CAP);
				factor[index] = 100 + (int)(Mul_Div(moves[at], gain * scale, total) / 100000000);
				delta[index] = (int)(Mul_Div(moves[at], w * gain * scale, total) / 10000000000);
			}
		}
	}

	/// A trigger's weight in the draw: own (stage 3's) plus what learning moved to it. Never below 0; a trigger with weight
	/// keeps at least 1 (Draw_Factors never asks for less).
	inline int Learned_Weight(int own, int delta)
	{
		int const result = (int)std::clamp<int64_t>((int64_t)own + delta, 0, 1000000000);
		return(own >= 1 ? std::max(1, result) : result);
	}

	/// A team's answer to each kind from its members: the cost-weighted mean of each member's answer (whole percents).
	/// costs[i] the member's cost times its count; answers[i][kind] its answer.
	inline void Team_Answer(std::vector<int> const & costs, std::vector<std::vector<int>> const & answers, int out[KINDS])
	{
		int64_t total = 0;
		int64_t sum[KINDS] = {};
		for (size_t index = 0; index < costs.size() && index < answers.size(); index++) {
			int64_t const cost = std::max(0, costs[index]);
			total += cost;
			for (int kind = 0; kind < KINDS && kind < (int)answers[index].size(); kind++) {
				sum[kind] += cost * std::clamp(answers[index][kind], 0, 100);
			}
		}
		for (int kind = 0; kind < KINDS; kind++) {
			out[kind] = total > 0 ? (int)(sum[kind] / total) : 0;
		}
	}

	/*
	 * Sides are the eight compass points of the screen: 0 north (up), 1 north-east, 2 east, ... 7 north-west. A cell
	 * offset (dx, dy) lies on the screen at (dx - dy, dx + dy): x grows to the lower right, y to the lower left.
	 */

	/// The side of a cell offset from home; -1 for none.
	inline int Side_Of(int dx, int dy)
	{
		int64_t const sx = (int64_t)dx - dy;
		int64_t const sy = (int64_t)dx + dy;
		if (sx == 0 && sy == 0) {
			return(-1);
		}
		int64_t const ax = sx < 0 ? -sx : sx;
		int64_t const ay = sy < 0 ? -sy : sy;
		// tan(22.5 degrees) is about 414/1000.
		if (ax * 1000 <= ay * 414) {
			return(sy < 0 ? 0 : 4);
		}
		if (ay * 1000 <= ax * 414) {
			return(sx > 0 ? 2 : 6);
		}
		if (sx > 0) {
			return(sy < 0 ? 1 : 3);
		}
		return(sy > 0 ? 5 : 7);
	}

	/// The cell offset of length about 100 toward a side.
	inline void Side_Vector(int side, int & dx, int & dy)
	{
		static int const xs[SIDES] = { -71, 0, 71, 100, 71, 0, -71, -100 };
		static int const ys[SIDES] = { -71, -100, -71, 0, 71, 100, 71, 0 };
		side = std::clamp(side, 0, SIDES - 1);
		dx = xs[side];
		dy = ys[side];
	}

	inline char const * Side_Name(int side)
	{
		static char const * const names[SIDES] = { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" };
		return(side >= 0 && side < SIDES ? names[side] : "none");
	}

	/// An attacker worth value credits hit its base from side.
	inline void Note_Side(Record & record, int side, int value, int percent)
	{
		if (side < 0 || side >= SIDES || value <= 0 || percent <= 0) {
			return;
		}
		record.Side[side] = (int)std::min<int64_t>(EVIDENCE_CAP, (int64_t)record.Side[side] + (int64_t)value * percent / 100);
		record.SideQuiet[side] = 0;
	}

	/// The side its defenders wait toward: the side with the most attackers' value, when that is at least SideMin and
	/// SideShare percent of all sides (the lower side on a tie); -1 none.
	inline int Favoured_Side(Record const & record, Values const & values)
	{
		int64_t total = 0;
		int best = -1;
		for (int side = 0; side < SIDES; side++) {
			total += record.Side[side];
			if (record.Side[side] > 0 && (best < 0 || record.Side[side] > record.Side[best])) {
				best = side;
			}
		}
		if (best < 0 || record.Side[best] < std::max(1, values.SideMin) || (int64_t)record.Side[best] * 100 < total * std::clamp(values.SideShare, 0, 100)) {
			return(-1);
		}
		return(best);
	}

	/// Is a tower toward side due? A side is favoured, no tower waits for the planner, fewer than Towers were placed, and
	/// what came from that side is worth more than one tower more than those placed (tower: its cost).
	inline bool Tower_Due(Record const & record, int side, int tower, Values const & values)
	{
		if (side < 0 || side >= SIDES || record.TowerPending >= 0 || record.Towers >= std::max(0, values.Towers) || tower <= 0) {
			return(false);
		}
		return((int64_t)record.Side[side] > (int64_t)tower * (record.Towers + 1));
	}

	/// The straight distance between two cells, rounded down.
	inline int Straight(int x1, int y1, int x2, int y2)
	{
		int64_t const dx = (int64_t)x2 - x1;
		int64_t const dy = (int64_t)y2 - y1;
		int64_t value = dx * dx + dy * dy;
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

	inline int Find_Crossing(Record const & record, int x, int y, int tx, int ty, Values const & values)
	{
		for (int index = 0; index < (int)record.Crossings.size(); index++) {
			Crossing const & crossing = record.Crossings[index];
			if (crossing.X == x && crossing.Y == y && Straight(crossing.TargetX, crossing.TargetY, tx, ty) <= values.CrossTarget) {
				return(index);
			}
		}
		return(-1);
	}

	/// The result of a wave that took the crossing at (x,y) toward (tx,ty): a loss on the way counts one more failure, a
	/// success resets the count.
	inline void Note_Crossing(Record & record, int x, int y, int tx, int ty, bool success, Values const & values)
	{
		int at = Find_Crossing(record, x, y, tx, ty, values);
		if (at < 0) {
			if (success) {
				return;
			}
			if ((int)record.Crossings.size() >= MAX_CROSSINGS) {
				record.Crossings.erase(record.Crossings.begin());
			}
			Crossing crossing;
			crossing.X = x;
			crossing.Y = y;
			crossing.TargetX = tx;
			crossing.TargetY = ty;
			record.Crossings.push_back(crossing);
			at = (int)record.Crossings.size() - 1;
		}
		if (success) {
			record.Crossings.erase(record.Crossings.begin() + at);
			return;
		}
		record.Crossings[at].Fails++;
	}

	/// Is the crossing at (x,y) to be avoided for a target at (tx,ty)? needed failures (Needed of CrossFails at the level).
	inline bool Avoided(Record const & record, int x, int y, int tx, int ty, int needed, Values const & values)
	{
		int const at = Find_Crossing(record, x, y, tx, ty, values);
		return(at >= 0 && record.Crossings[at].Fails >= needed);
	}

	struct Way
	{
		int FromX;			// the two ends of a passable crossing
		int FromY;
		int ToX;
		int ToY;
		bool Avoid;			// a crossing this target avoids
	};

	/// Another crossing for a wave from home (hx,hy) to the target (tx,ty): the shortest way through a crossing it does not
	/// avoid, no longer than detour percent of the straight way; -1 none. near: the end nearer home (its point).
	inline int Pick_Way(std::vector<Way> const & ways, int hx, int hy, int tx, int ty, int detour, int & near_x, int & near_y)
	{
		int64_t const straight = Straight(hx, hy, tx, ty);
		int best = -1;
		int64_t best_length = 0;
		for (int index = 0; index < (int)ways.size(); index++) {
			Way const & way = ways[index];
			if (way.Avoid) {
				continue;
			}
			bool const from_first = Straight(hx, hy, way.FromX, way.FromY) <= Straight(hx, hy, way.ToX, way.ToY);
			int const ax = from_first ? way.FromX : way.ToX;
			int const ay = from_first ? way.FromY : way.ToY;
			int const bx = from_first ? way.ToX : way.FromX;
			int const by = from_first ? way.ToY : way.FromY;
			int64_t const length = (int64_t)Straight(hx, hy, ax, ay) + Straight(ax, ay, bx, by) + Straight(bx, by, tx, ty);
			if (length * 100 > straight * std::max(100, detour)) {
				continue;
			}
			if (best < 0 || length < best_length) {
				best = index;
				best_length = length;
				near_x = ax;
				near_y = ay;
			}
		}
		return(best);
	}

	struct Spot
	{
		int X;
		int Y;
	};

	/// The cells around a crossing's end within which a unit counts as near it: within, less for a short crossing so that no
	/// cell is near both ends (Straight rounds down).
	inline int End_Reach(Way const & way, int within)
	{
		int const length = Straight(way.FromX, way.FromY, way.ToX, way.ToY);
		return(std::max(0, std::min(within, (length - 2) / 2)));
	}

	inline bool Near_Seen(Record const & record, int x, int y)
	{
		for (int index = 0; index < std::clamp(record.Nears, 0, MAX_NEAR); index++) {
			if (record.NearX[index] == x && record.NearY[index] == y) {
				return(true);
			}
		}
		return(false);
	}

	/// One step of a marching wave: the crossing ends its members (cells) are near are kept (the oldest goes when the list
	/// is full); a crossing counts as taken once members have been near both of its ends, in either order. Returns the
	/// index in ways of the first crossing taken, -1 none yet; changed is set when the record changed.
	inline int Cross_Step(Record & record, std::vector<Way> const & ways, std::vector<Spot> const & cells, int within, bool & changed)
	{
		changed = false;
		record.Nears = std::clamp(record.Nears, 0, MAX_NEAR);
		auto keep = [&](int x, int y) {
			if (Near_Seen(record, x, y)) {
				return;
			}
			if (record.Nears >= MAX_NEAR) {
				for (int index = 1; index < MAX_NEAR; index++) {
					record.NearX[index - 1] = record.NearX[index];
					record.NearY[index - 1] = record.NearY[index];
				}
				record.Nears = MAX_NEAR - 1;
			}
			record.NearX[record.Nears] = x;
			record.NearY[record.Nears] = y;
			record.Nears++;
			changed = true;
		};
		for (Way const & way : ways) {
			int const reach = End_Reach(way, within);
			for (Spot const & cell : cells) {
				if (Straight(cell.X, cell.Y, way.FromX, way.FromY) <= reach) {
					keep(way.FromX, way.FromY);
				}
				if (Straight(cell.X, cell.Y, way.ToX, way.ToY) <= reach) {
					keep(way.ToX, way.ToY);
				}
			}
		}
		if (!changed) {
			return(-1);	// nothing new near: no crossing can have been completed now
		}
		for (int index = 0; index < (int)ways.size(); index++) {
			Way const & way = ways[index];
			if (Near_Seen(record, way.FromX, way.FromY) && Near_Seen(record, way.ToX, way.ToY)) {
				return(index);
			}
		}
		return(-1);
	}

	/// Notes an attack on its base at frame (an incident opened); the oldest goes when the list is full. The waves counted
	/// toward the fading of the attack times start again.
	inline void Note_Attack(Record & record, int frame)
	{
		record.WhenQuiet = 0;
		if (!record.Attacks.empty() && frame < record.Attacks.back()) {
			return;
		}
		if ((int)record.Attacks.size() >= MAX_ATTACKS) {
			record.Attacks.erase(record.Attacks.begin());
		}
		record.Attacks.push_back(frame);
	}

	/// The usual time between attacks on its base (the median gap), -1 with fewer than needed attacks.
	inline int Attack_Interval(Record const & record, int needed)
	{
		if ((int)record.Attacks.size() < std::max(2, needed)) {
			return(-1);
		}
		std::vector<int> gaps;
		for (size_t index = 1; index < record.Attacks.size(); index++) {
			gaps.push_back(record.Attacks[index] - record.Attacks[index - 1]);
		}
		std::sort(gaps.begin(), gaps.end());
		int const gap = (gaps[(gaps.size() - 1) / 2] + gaps[gaps.size() / 2]) / 2;
		return(std::max(1, gap));
	}

	/// Frames an army due to leave home now should wait because an attack on its base is expected around now (at the last
	/// attack plus a whole number of usual gaps): until the expected time plus the window has passed; 0 when none is
	/// expected (fewer than needed attacks, or none due within the window). The attack times fade by waves (When_Wave),
	/// never by time.
	inline int When_Wait(Record const & record, int frame, int needed, Values const & values)
	{
		int const interval = Attack_Interval(record, needed);
		if (interval < 0 || values.WhenWindow <= 0) {
			return(0);
		}
		int const last = record.Attacks.back();
		int64_t const since = (int64_t)frame - last;
		int64_t step = (since + values.WhenWindow) / interval;
		step = std::max<int64_t>(1, step);
		int64_t const expected = (int64_t)last + step * interval;
		if (frame < expected - values.WhenWindow || frame > expected + values.WhenWindow) {
			return(0);
		}
		return((int)(expected + values.WhenWindow - frame));
	}

	/// A wave was sent: one more without an attack on its base since the last; at FadeEvents of them the attack times are
	/// cleared (true when they were).
	inline bool When_Wave(Record & record, Values const & values)
	{
		if (record.Attacks.empty()) {
			record.WhenQuiet = 0;
			return(false);
		}
		record.WhenQuiet++;
		if (record.WhenQuiet < std::max(1, values.FadeEvents)) {
			return(false);
		}
		record.WhenQuiet = 0;
		record.Attacks.clear();
		return(true);
	}

	/// Is a spot whose seen defence is spot less guarded enough than the base's centre (centre) to be aimed at instead?
	inline bool Weaker(int spot, int centre, Values const & values)
	{
		return(centre > 0 && (int64_t)std::max(0, spot) * 100 < (int64_t)centre * std::clamp(values.WeakShare, 0, 100));
	}

	/// Keeps an adaptation (the oldest goes when the list is full).
	inline void Add_Adapt(Record & record, int frame, int what, int detail, int count)
	{
		if ((int)record.Adapts.size() >= MAX_ADAPTS) {
			record.Adapts.erase(record.Adapts.begin());
		}
		Adapt adapt;
		adapt.Frame = frame;
		adapt.What = what;
		adapt.Detail = detail;
		adapt.Count = count;
		record.Adapts.push_back(adapt);
	}

	inline char const * Kind_Name(int kind)
	{
		static char const * const names[KINDS] = { "infantry", "vehicles", "aircraft", "defences" };
		return(kind >= 0 && kind < KINDS ? names[kind] : "none");
	}

	/// The answer a kind calls for, as the score screen names it.
	inline char const * Answer_Name(int kind)
	{
		static char const * const names[KINDS] = { "anti-infantry", "anti-armour", "anti-air", "anti-structure" };
		return(kind >= 0 && kind < KINDS ? names[kind] : "none");
	}

	/// The score screen's line for an adaptation ("Adapted: more anti-air after 6 losses to aircraft").
	inline void Adapt_Text(Adapt const & adapt, char * buffer, int size)
	{
		if (buffer == nullptr || size <= 0) {
			return;
		}
		switch (adapt.What) {
			case ADAPT_KIND:
				std::snprintf(buffer, (size_t)size, "Adapted: more %s after %d %s to %s", Answer_Name(adapt.Detail), adapt.Count,
					adapt.Count == 1 ? "loss" : "losses", Kind_Name(adapt.Detail));
				return;
			case ADAPT_SIDE:
				std::snprintf(buffer, (size_t)size, "Adapted: defenders wait to the %s, where attacks came from", Side_Name(adapt.Detail));
				return;
			case ADAPT_TOWER:
				std::snprintf(buffer, (size_t)size, "Adapted: a tower to the %s after attacks worth %d credits", Side_Name(adapt.Detail), adapt.Count);
				return;
			case ADAPT_CROSS:
				std::snprintf(buffer, (size_t)size, "Adapted: a wave takes another crossing after %d lost at one", adapt.Count);
				return;
			case ADAPT_WHEN:
				std::snprintf(buffer, (size_t)size, "Adapted: keeps its army home around the time attacks came (%d seen)", adapt.Count);
				return;
			case ADAPT_SENSOR:
				std::snprintf(buffer, (size_t)size, "Adapted: a sensor array at home after %d %s to units that cloak", adapt.Count,
					adapt.Count == 1 ? "loss" : "losses");
				return;
			default:
				std::snprintf(buffer, (size_t)size, "Adapted");
				return;
		}
	}

	inline void Write(Record const & record, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		for (int kind = 0; kind < KINDS; kind++) {
			out.Put_Int(record.Evidence[kind]);
			out.Put_Int(record.Losses[kind]);
			out.Put_Int(record.Quiet[kind]);
		}
		for (int side = 0; side < SIDES; side++) {
			out.Put_Int(record.Side[side]);
			out.Put_Int(record.SideQuiet[side]);
		}
		for (int route = 0; route < MAX_ROUTES; route++) {
			out.Put_Int(record.StageX[route]);
			out.Put_Int(record.StageY[route]);
		}
		for (int index = 0; index < MAX_NEAR; index++) {
			out.Put_Int(record.NearX[index]);
			out.Put_Int(record.NearY[index]);
		}
		int const fields[] = { record.Noted, record.Cloak, record.CloakLosses, record.CloakQuiet, record.SensorState, record.SensorType, record.SensorId,
			record.SensorNext, record.SensorOrders, record.SensorDeploys, record.Watch, record.Watches, record.Moved, record.Towers, record.TowerPending,
			record.ArmyId, record.ArmyCrossX, record.ArmyCrossY, record.ArmyTargetX, record.ArmyTargetY, record.ViaArmy, record.ViaX, record.ViaY,
			record.WaitArmy, record.Vias, record.CrossWaits, record.Holds, record.Weak, record.Events, record.Nears, record.WhenQuiet };
		for (int field : fields) {
			out.Put_Int(field);
		}
		out.Put((uint32_t)record.Crossings.size());
		for (Crossing const & crossing : record.Crossings) {
			out.Put_Int(crossing.X);
			out.Put_Int(crossing.Y);
			out.Put_Int(crossing.TargetX);
			out.Put_Int(crossing.TargetY);
			out.Put_Int(crossing.Fails);
		}
		out.Put((uint32_t)record.Attacks.size());
		for (int frame : record.Attacks) {
			out.Put_Int(frame);
		}
		out.Put((uint32_t)record.Adapts.size());
		for (Adapt const & adapt : record.Adapts) {
			out.Put_Int(adapt.Frame);
			out.Put_Int(adapt.What);
			out.Put_Int(adapt.Detail);
			out.Put_Int(adapt.Count);
		}
	}

	/// Reads what Write wrote. False (and the record empty) if the bytes are short or the version unknown.
	inline bool Read(Record & record, AIBlock::Reader & in)
	{
		record = Record{};
		uint32_t version = 0;
		bool ok = in.Get(version) && version == RECORD_VERSION;
		for (int kind = 0; ok && kind < KINDS; kind++) {
			ok = in.Get_Int(record.Evidence[kind]) && in.Get_Int(record.Losses[kind]) && in.Get_Int(record.Quiet[kind]);
		}
		for (int side = 0; ok && side < SIDES; side++) {
			ok = in.Get_Int(record.Side[side]) && in.Get_Int(record.SideQuiet[side]);
		}
		for (int route = 0; ok && route < MAX_ROUTES; route++) {
			ok = in.Get_Int(record.StageX[route]) && in.Get_Int(record.StageY[route]);
		}
		for (int index = 0; ok && index < MAX_NEAR; index++) {
			ok = in.Get_Int(record.NearX[index]) && in.Get_Int(record.NearY[index]);
		}
		int * const fields[] = { &record.Noted, &record.Cloak, &record.CloakLosses, &record.CloakQuiet, &record.SensorState, &record.SensorType,
			&record.SensorId, &record.SensorNext, &record.SensorOrders, &record.SensorDeploys, &record.Watch, &record.Watches, &record.Moved, &record.Towers,
			&record.TowerPending, &record.ArmyId, &record.ArmyCrossX, &record.ArmyCrossY, &record.ArmyTargetX, &record.ArmyTargetY, &record.ViaArmy,
			&record.ViaX, &record.ViaY, &record.WaitArmy, &record.Vias, &record.CrossWaits, &record.Holds, &record.Weak, &record.Events, &record.Nears,
			&record.WhenQuiet };
		for (int * field : fields) {
			ok = ok && in.Get_Int(*field);
		}
		uint32_t crossings = 0;
		ok = ok && in.Get(crossings) && crossings <= (uint32_t)MAX_CROSSINGS;
		for (uint32_t index = 0; ok && index < crossings; index++) {
			Crossing crossing;
			ok = in.Get_Int(crossing.X) && in.Get_Int(crossing.Y) && in.Get_Int(crossing.TargetX) && in.Get_Int(crossing.TargetY) && in.Get_Int(crossing.Fails);
			if (ok) {
				record.Crossings.push_back(crossing);
			}
		}
		uint32_t attacks = 0;
		ok = ok && in.Get(attacks) && attacks <= (uint32_t)MAX_ATTACKS;
		for (uint32_t index = 0; ok && index < attacks; index++) {
			int frame = 0;
			ok = in.Get_Int(frame);
			if (ok) {
				record.Attacks.push_back(frame);
			}
		}
		uint32_t adapts = 0;
		ok = ok && in.Get(adapts) && adapts <= (uint32_t)MAX_ADAPTS;
		for (uint32_t index = 0; ok && index < adapts; index++) {
			Adapt adapt;
			ok = in.Get_Int(adapt.Frame) && in.Get_Int(adapt.What) && in.Get_Int(adapt.Detail) && in.Get_Int(adapt.Count);
			if (ok) {
				record.Adapts.push_back(adapt);
			}
		}
		ok = ok && record.SensorState >= SENSOR_NONE && record.SensorState <= SENSOR_HELD && record.Nears >= 0 && record.Nears <= MAX_NEAR;
		if (!ok) {
			record = Record{};
			return(false);
		}
		return(true);
	}

	inline bool Empty(Record const & record)
	{
		AIBlock::Writer empty;
		Write(Record{}, empty);
		AIBlock::Writer mine;
		Write(record, mine);
		return(empty.Bytes == mine.Bytes);
	}

	/// The record's part of the frame check: a function of its contents alone, 0 for an empty record.
	inline uint32_t Digest(Record const & record)
	{
		AIBlock::Writer out;
		Write(record, out);
		AIBlock::Writer empty;
		Write(Record{}, empty);
		if (out.Bytes == empty.Bytes) {
			return(0);
		}
		uint32_t digest = 0x4C45524Eu;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at] | ((uint32_t)out.Bytes[at + 1] << 8) |
				((uint32_t)out.Bytes[at + 2] << 16) | ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1 : digest);
	}
}
