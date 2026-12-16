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
#include <utility>
#include <vector>

/*
 * The arithmetic of the Horde Defence mode (horde.cpp), free of engine types so that
 * tests/hordewave runs it alone: how many soldiers a level brings, how they split between
 * types, how many are veterans and elites, and the pay for a level cleared. Integer only, so
 * every machine of a network game gets the same answer.
 */
namespace HordeWave
{
	/*
	 * The count formula: round(D x Base x (1 + GrowthPerMille / 1000)^(L - 1) x (1 + PlayerScale% x (P - 1))),
	 * compounded one level at a time. GrowthPerMille 0 keeps the older polynomial
	 * round(D x (Base + PerLevel x L + SquarePerMille x L^2 / 1000) x (1 + PlayerScale% x (P - 1))).
	 */
	struct CountRulesType
	{
		int Base = 16;
		int GrowthPerMille = 120;	// +12% a level.
		int PerLevel = 5;			// Polynomial only.
		int SquarePerMille = 100;	// Polynomial only: L^2 / 10.
		int PlayerScalePct = 65;	// Each player past the first adds this much.
	};

	// The most soldiers or vehicles a level brings; compound growth stops here in Endless.
	constexpr int COUNT_LIMIT = 1000000;
	constexpr int GROWTH_LIMIT = 1000;	// Per mille: +100% a level.

	/// value x (1 + growth_per_mille / 1000)^steps, one rounding (half up) per step, in 64-bit
	/// integers; the result never exceeds limit, which must be below 4 x 10^15.
	inline long long Compound(long long value, long long steps, int growth_per_mille, long long limit)
	{
		if (value <= 0) return(0);
		growth_per_mille = std::clamp(growth_per_mille, 0, GROWTH_LIMIT);
		for (long long s = 0; s < steps && value < limit; s++) {
			long long const next = (value * (1000 + growth_per_mille) + 500) / 1000;
			if (next == value) break;
			value = next;
		}
		return(value > limit ? limit : value);
	}

	/// round(D% x base x (1 + growth_per_mille / 1000)^steps x (1 + player_scale% x (P - 1))), P in
	/// tenths, at most COUNT_LIMIT; 0 while steps is below 0.
	inline int Compound_Count(long long steps, int base, int growth_per_mille, int difficulty_pct, int players_tenths, int player_scale_pct)
	{
		if (steps < 0 || base <= 0 || difficulty_pct <= 0) return(0);
		long long players = 1000 + (long long)std::clamp(player_scale_pct, 0, 400) * (std::clamp(players_tenths, 1, 1000) - 10);
		if (players < 1) players = 1;
		long long const den = 100LL * 1000 * 1000;	// Percent, per mille players, and 1000 for precision.
		long long const limit = (long long)COUNT_LIMIT * den;
		long long const start = (long long)std::min(base, 1000) * std::min(difficulty_pct, 1000) * players * 1000;
		long long const value = Compound(start > limit ? limit : start, steps, growth_per_mille, limit);
		return((int)((value + den / 2) / den));
	}

	// Players in tenths: a human counts 10, a computer ally ComputerSharePct / 10.
	inline int Players_Tenths(int humans, int computers, int computer_share_pct)
	{
		int const tenths = humans * 10 + (computers * computer_share_pct + 5) / 10;
		return(tenths < 1 ? 1 : tenths);
	}

	/// Soldiers at a level. difficulty_pct is 75, 100, 130 or 170 by default (Easy, Normal, Hard, Brutal).
	inline int Count(int level, int difficulty_pct, int players_tenths, CountRulesType const & rules)
	{
		if (level < 1 || difficulty_pct <= 0) return(0);
		if (rules.GrowthPerMille > 0) {
			return(Compound_Count(level - 1, rules.Base, rules.GrowthPerMille, difficulty_pct, players_tenths, rules.PlayerScalePct));
		}
		long long const l = level;
		long long const per_level = (long long)rules.Base * 1000 + (long long)rules.PerLevel * 1000 * l + (long long)rules.SquarePerMille * l * l;
		long long players = 1000 + (long long)rules.PlayerScalePct * (players_tenths - 10);
		if (players < 1) players = 1;
		long long const num = per_level * difficulty_pct * players;
		long long const den = 1000LL * 100 * 1000;
		if (num <= 0) return(0);
		return((int)((num + den / 2) / den));
	}

	/// Splits count between kinds by their shares, largest remainder first; a tie goes to the kind
	/// listed first. The counts add up to count whenever any share is positive.
	inline void Mix(int count, int const * shares, int kinds, int * out)
	{
		long long total = 0;
		for (int k = 0; k < kinds; k++) {
			out[k] = 0;
			if (shares[k] > 0) total += shares[k];
		}
		if (total <= 0 || count <= 0) return;
		int given = 0;
		for (int k = 0; k < kinds; k++) {
			if (shares[k] <= 0) continue;
			out[k] = (int)((long long)count * shares[k] / total);
			given += out[k];
		}
		// Fewer are left over than there are kinds with a share, so each kind gets at most one.
		bool topped[64] = {};
		while (given < count) {
			int best = -1;
			long long best_rem = -1;
			for (int k = 0; k < kinds && k < 64; k++) {
				if (shares[k] <= 0 || topped[k]) continue;
				long long const rem = ((long long)count * shares[k]) % total;
				if (rem > best_rem) {
					best_rem = rem;
					best = k;
				}
			}
			if (best < 0) break;
			topped[best] = true;
			out[best]++;
			given++;
		}
	}

	// The veterancy curve: veteran share = (L - VeteranStart) x Step%, elite share =
	// (L - EliteStart) x Step%, each 0-100%, elites taken out of the veterans. Easy starts both
	// DifficultyShift levels later, Hard as many earlier. L is the band level (Band_Level).
	struct VeterancyRulesType
	{
		int VeteranStart = 8;
		int EliteStart = 18;
		int StepPct = 10;
		int DifficultyShift = 5;
	};

	inline int Clamp_Pct(int value)
	{
		return(value < 0 ? 0 : (value > 100 ? 100 : value));
	}

	/// Shares in percent for a level; difficulty is 0 (Easy), 1 (Normal), 2 (Hard) or 3 (Brutal).
	inline void Veterancy_Shares(int level, int difficulty, VeterancyRulesType const & rules, int & veteran_pct, int & elite_pct)
	{
		int const shift = (difficulty - 1) * rules.DifficultyShift;
		int const promoted = Clamp_Pct((level + shift - rules.VeteranStart) * rules.StepPct);
		elite_pct = Clamp_Pct((level + shift - rules.EliteStart) * rules.StepPct);
		if (elite_pct > promoted) elite_pct = promoted;
		veteran_pct = promoted - elite_pct;
	}

	/// How many of total soldiers are veterans and how many elites; never more than total.
	inline void Veterancy_Counts(int total, int veteran_pct, int elite_pct, int & veterans, int & elites)
	{
		if (total < 0) total = 0;
		elites = (total * Clamp_Pct(elite_pct) + 50) / 100;
		int promoted = (total * Clamp_Pct(veteran_pct + elite_pct) + 50) / 100;
		if (promoted > total) promoted = total;
		if (elites > promoted) elites = promoted;
		veterans = promoted - elites;
	}

	/// Credits each player still holding a Construction Yard is paid for clearing a level.
	inline int Wave_Pay(int level, int base, int per_level)
	{
		int const pay = base + per_level * level;
		return(pay < 0 ? 0 : pay);
	}

	/// Credits to a killer's owner for a horde soldier worth cost: bounty_pct of it, rounded down.
	inline int Bounty(int cost, int bounty_pct)
	{
		if (cost <= 0 || bounty_pct <= 0) return(0);
		return((int)((long long)cost * bounty_pct / 100));
	}

	/// Credits each player gets for a rest cut short: per_second for every whole second skipped.
	inline int Skip_Pay(long long ms_left, int per_second)
	{
		if (ms_left <= 0 || per_second <= 0) return(0);
		return((int)(ms_left / 1000) * per_second);
	}

	/// The players' tech level once level cleared is cleared: start, plus one every every levels,
	/// never above ceiling (the lobby's tech level), which also wins when it is below start.
	inline int Tech_Level(int cleared, int start, int every, int ceiling)
	{
		int level = start;
		if (every > 0 && cleared > 0) level += cleared / every;
		return(level > ceiling ? ceiling : level);
	}

	/// The level of the band table a level plays with a level cap other than the table's own
	/// (the table is written for design_cap levels).
	inline int Band_Level(int level, int cap, int design_cap)
	{
		if (cap <= 0 || cap == design_cap) return(level);
		int const scaled = (level * design_cap + cap / 2) / cap;
		return(scaled < 1 ? 1 : scaled);
	}

	/// Index of the band a level falls in: the last band whose first level is at or below it.
	/// starts must ascend; -1 when there is none.
	inline int Band_Of(int level, int const * starts, int bands)
	{
		int found = -1;
		for (int b = 0; b < bands; b++) {
			if (starts[b] <= level) found = b;
		}
		return(found);
	}

	/// Spawn segments each player has open at a (band) level: 1, then 2 from second_level, 3
	/// from third_level.
	inline int Active_Segments(int level, int second_level, int third_level)
	{
		return(level >= third_level ? 3 : (level >= second_level ? 2 : 1));
	}

	/// Horde soldiers alive at once: base, plus per_player for each player past the first, at most max.
	inline int Living_Cap(int players_tenths, int base, int per_player, int max)
	{
		int cap = base + (per_player * (players_tenths - 10)) / 10;
		if (cap > max) cap = max;
		return(cap < 1 ? 1 : cap);
	}

	/*
	 * What the lobby's Horde difficulty scales beyond the count, one value per difficulty (Easy,
	 * Normal, Hard, Brutal): the living caps, the group size, the time between groups, how many
	 * band levels early vehicles and raids come, and the horde house's armour and firepower.
	 */
	struct DifficultyRulesType
	{
		int LivingCapPct[4] = {100, 100, 130, 180};
		int GroupSizePct[4] = {100, 100, 125, 160};
		int GroupTimePct[4] = {100, 100, 85, 65};
		int EarlyBands[4] = {0, 0, 3, 7};
		int StrengthPct[4] = {100, 100, 115, 140};
		int DamagePct[4] = {100, 100, 110, 125};
	};

	/// value x pct / 100, rounded half up.
	inline int Scale_Pct(int value, int pct)
	{
		long long const scaled = ((long long)value * pct + 50) / 100;
		return((int)(scaled < 0 ? 0 : scaled));
	}

	/// The living cap with base, per_player and max scaled by pct, never above limit (the table size).
	inline int Scaled_Living_Cap(int players_tenths, int base, int per_player, int max, int pct, int limit)
	{
		int const cap = Living_Cap(players_tenths, Scale_Pct(base, pct), Scale_Pct(per_player, pct), Scale_Pct(max, pct));
		return(cap > limit ? limit : cap);
	}

	/// The time between groups scaled by pct, at least half a second.
	inline long long Group_Ms(long long ms, int pct)
	{
		long long const scaled = (ms * pct + 50) / 100;
		return(scaled < 500 ? 500 : scaled);
	}

	/// The band level a vehicle or air table is read at: shift band levels ahead (none below 0).
	inline int Early_Band_Level(int band_level, int shift)
	{
		return(band_level + (shift > 0 ? shift : 0));
	}

	/// Picks count of a player's segments (bit i is segment i of n, n at most 64) with the
	/// synchronised random numbers: rand(limit) returns 0 to limit - 1. When more segments exist
	/// than are picked, the result never equals previous.
	template<class RandomType>
	unsigned long long Choose_Segments(int n, int count, unsigned long long previous, RandomType && rand)
	{
		if (n <= 0) return(0);
		if (n > 64) n = 64;
		if (count > n) count = n;
		if (count < 1) count = 1;
		int order[64];
		for (int i = 0; i < n; i++) order[i] = i;
		unsigned long long mask = 0;
		for (int i = 0; i < count; i++) {
			int const j = i + rand(n - i);
			int const swap = order[i];
			order[i] = order[j];
			order[j] = swap;
			mask |= 1ULL << order[i];
		}
		if (mask == previous && count < n) {
			int const out = order[rand(count)];
			int const in = order[count + rand(n - count)];
			mask = (mask & ~(1ULL << out)) | (1ULL << in);
		}
		return(mask);
	}

	/// Moves soldiers from the other kinds into the destroyer kinds until at least pct percent of
	/// the total are destroyers: each step takes one from the largest other kind and gives it to
	/// the largest destroyer kind (the first listed on a tie). The total stays the same; nothing
	/// moves when no kind is a destroyer.
	inline void Destroyer_Share(int * counts, bool const * destroyer, int kinds, int pct)
	{
		int total = 0;
		int have = 0;
		int to = -1;
		for (int k = 0; k < kinds; k++) {
			total += counts[k];
			if (!destroyer[k]) continue;
			have += counts[k];
			if (to < 0 || counts[k] > counts[to]) to = k;
		}
		if (to < 0) return;
		int const need = (total * Clamp_Pct(pct) + 99) / 100;
		while (have < need) {
			int from = -1;
			for (int k = 0; k < kinds; k++) {
				if (!destroyer[k] && counts[k] > 0 && (from < 0 || counts[k] > counts[from])) from = k;
			}
			if (from < 0) break;
			counts[from]--;
			counts[to]++;
			have++;
		}
	}

	/// Soldiers a group brings: lowest plus roll (a draw of 0 to highest - lowest), within lowest to highest.
	inline int Group_Size(int lowest, int highest, int roll)
	{
		if (highest < lowest) highest = lowest;
		int const size = lowest + (roll < 0 ? 0 : roll);
		return(size > highest ? highest : (size < 1 ? 1 : size));
	}

	/// Moves soldiers one at a time from the largest source kind to the largest target kind until
	/// the target kinds hold need, or no source kind has any left. Returns what the targets hold.
	inline int Shift_To(int * counts, bool const * target, bool const * source, int kinds, int need)
	{
		int have = 0;
		int to = -1;
		for (int k = 0; k < kinds; k++) {
			if (!target[k]) continue;
			have += counts[k];
			if (to < 0 || counts[k] > counts[to]) to = k;
		}
		if (to < 0) return(0);
		while (have < need) {
			int from = -1;
			for (int k = 0; k < kinds; k++) {
				if (!target[k] && source[k] && counts[k] > 0 && (from < 0 || counts[k] > counts[from])) from = k;
			}
			if (from < 0) break;
			counts[from]--;
			counts[to]++;
			have++;
		}
		return(have);
	}

	/// Flyers in an air-only base's share: all of it when no ship can land, else pct of it
	/// (rounded half up) once the band carries a flying type, else none.
	inline int Air_Flyers(int share, int pct, bool band_flies, bool ships_land)
	{
		if (share <= 0) return(0);
		if (!ships_land) return(share);
		if (!band_flies) return(0);
		int const flyers = (share * Clamp_Pct(pct) + 50) / 100;
		return(flyers > share ? share : flyers);
	}

	/// Vehicles or air raids a level brings once its band level is steps past the first band
	/// that has them (none while steps is below 0): round(D% x (base + per_mille x steps / 1000)
	/// x (1 + player_scale% x (P - 1))), P in tenths as for Count.
	inline int Band_Count(int steps, int base, int per_mille, int difficulty_pct, int players_tenths, int player_scale_pct)
	{
		if (steps < 0 || difficulty_pct <= 0) return(0);
		long long const per_level = (long long)base * 1000 + (long long)per_mille * steps;
		long long players = 1000 + (long long)player_scale_pct * (players_tenths - 10);
		if (players < 1) players = 1;
		long long const num = per_level * difficulty_pct * players;
		long long const den = 1000LL * 100 * 1000;
		if (num <= 0) return(0);
		return((int)((num + den / 2) / den));
	}

	/// The first level, 1 to last, whose band level (Band_Level, then early bands ahead) reaches
	/// start; -1 when none does.
	inline int First_Band_Level(int start, int cap, int design_cap, int early, int last)
	{
		for (int level = 1; level <= last; level++) {
			if (Early_Band_Level(Band_Level(level, cap, design_cap), early) >= start) return(level);
		}
		return(-1);
	}

	/*
	 * The lobby's Horde settings in one number (GameOptionsType::HordeSetup): bits 0-1 the
	 * difficulty (0 Easy to 3 Brutal), bit 2 Versus, bits 3-10 the levels (0 Endless, else the
	 * level cap). Below 0 is the mode's own: Normal, its LevelCap, co-op.
	 */
	constexpr int DIFFICULTY_COUNT = 4;
	constexpr int MAX_LEVELS = 255;

	inline int Setup_Pack(int difficulty, int levels, bool versus)
	{
		difficulty = difficulty < 0 ? 0 : (difficulty >= DIFFICULTY_COUNT ? DIFFICULTY_COUNT - 1 : difficulty);
		levels = levels < 0 ? 0 : (levels > MAX_LEVELS ? MAX_LEVELS : levels);
		return(difficulty | (versus ? 4 : 0) | (levels << 3));
	}

	inline int Setup_Difficulty(int setup, int fallback)
	{
		return(setup < 0 ? fallback : (setup & 3));
	}

	inline bool Setup_Versus(int setup)
	{
		return(setup >= 0 && (setup & 4) != 0);
	}

	/// The level cap the setup plays to, 0 for Endless.
	inline int Setup_Levels(int setup, int fallback)
	{
		return(setup < 0 ? fallback : ((setup >> 3) & MAX_LEVELS));
	}

	/// The next of choices (0 Endless) after current in the step's direction, wrapping; the first
	/// when current is not one of them.
	inline int Next_Choice(int current, int const * choices, int count, int step)
	{
		if (count <= 0) return(current);
		int at = -1;
		for (int i = 0; i < count; i++) {
			if (choices[i] == current) at = i;
		}
		if (at < 0) return(choices[0]);
		return(choices[((at + (step < 0 ? -1 : 1)) % count + count) % count]);
	}

	/// A vote to raise the difficulty passes once every human player still in has said yes.
	inline bool Vote_Passes(int yes, int needed)
	{
		return(needed > 0 && yes >= needed);
	}

	/// The difficulty a passed vote raises to: one step, never above Brutal.
	inline int Raised(int difficulty)
	{
		return(difficulty + 1 >= DIFFICULTY_COUNT ? DIFFICULTY_COUNT - 1 : (difficulty < 0 ? 0 : difficulty + 1));
	}

	// What the stuck check does with a horde unit that made no progress for the stuck time.
	enum StuckStepType {
		STUCK_REROUTE,	// Sent at the nearest player structure it can reach from where it stands.
		STUCK_RESEND,	// Back to the queue, to come again by another way in.
		STUCK_REMOVE	// Taken off the map; it no longer holds the level.
	};

	/// The first time (strikes 0) a unit is re-routed in place when it still reaches a player
	/// structure, else sent again when resend allows it; a unit stuck again is removed.
	inline StuckStepType Stuck_Step(int strikes, bool reaches, bool resend)
	{
		if (strikes > 0) return(STUCK_REMOVE);
		if (reaches) return(STUCK_REROUTE);
		return(resend ? STUCK_RESEND : STUCK_REMOVE);
	}

	/// A horde vehicle that found every free route cell taken goes back to the queue while the
	/// level's busy count (re-queues so far) is under its vehicle count (at least 1); past that it
	/// is dropped, so units kept on the map edge cannot hold a level.
	inline bool Busy_Requeue(int busy, int vehicles)
	{
		return(busy < std::max(1, vehicles));
	}

	/// Up to count of the cells (indices of a grid width wide) nearest the point x, y, nearest
	/// first; a tie goes to the cell listed first.
	inline std::vector<int> Nearest_First(int const * cells, int n, int width, int x, int y, int count)
	{
		std::vector<std::pair<long long, int>> order;
		if (cells == nullptr || n <= 0 || width <= 0 || count <= 0) return(std::vector<int>());
		order.reserve(n);
		for (int i = 0; i < n; i++) {
			long long const dx = cells[i] % width - x;
			long long const dy = cells[i] / width - y;
			order.emplace_back(dx * dx + dy * dy, i);
		}
		int const take = std::min(count, n);
		std::partial_sort(order.begin(), order.begin() + take, order.end());
		std::vector<int> out;
		for (int i = 0; i < take; i++) {
			out.push_back(cells[order[i].second]);
		}
		return(out);
	}

	/// The level is the last: never in Endless (cap 0).
	inline bool Is_Last_Level(int level, int cap)
	{
		return(cap > 0 && level >= cap);
	}

	/*
	 * Continuous play: what is left of the earlier levels joins the new level's queue. Each earlier
	 * kind adds its count to the new kind of the same type, or takes a free slot; with no slot left
	 * it goes to kind 0. remap[k] is the new index of earlier kind k. Returns the count carried.
	 */
	inline int Carry_Queue(int * types, int * queue, int & count, int max, int const * old_types, int const * old_queue, int old_count, int * remap)
	{
		int carried = 0;
		for (int k = 0; k < old_count; k++) {
			int at = 0;
			while (at < count && types[at] != old_types[k]) at++;
			if (at == count) {
				if (count < max) {
					types[count] = old_types[k];
					queue[count] = 0;
					count++;
				} else {
					at = 0;
				}
			}
			if (count == 0) {
				remap[k] = 0;
				continue;
			}
			remap[k] = at;
			queue[at] += old_queue[k];
			carried += old_queue[k];
		}
		return(carried);
	}

	/// Continuous play: when the next level starts, on its clock or sooner once the field is clear.
	inline long long Next_Level_Ms(long long due, long long now, long long cleared_ms, bool field_clear)
	{
		return(field_clear ? std::min(due, now + cleared_ms) : due);
	}

	/// The mode's clock: game time in ms after frames game frames at ticks_per_second, whatever the game speed.
	inline long long Game_Ms(long long frames, int ticks_per_second)
	{
		return(ticks_per_second > 0 ? frames * 1000 / ticks_per_second : 0);
	}

	/// A time moved by delta ms between game time and the modes' clock (saves); the idle mark -1 stays.
	inline long long Shift_Mark(long long mark, long long delta)
	{
		return(mark == -1 ? mark : mark + delta);
	}

	/// Chebyshev cells between two cells: the leash and the chase log measure in it.
	inline int Cells_Apart(int x1, int y1, int x2, int y2)
	{
		int const dx = x1 > x2 ? x1 - x2 : x2 - x1;
		int const dy = y1 > y2 ? y1 - y2 : y2 - y1;
		return(dx > dy ? dx : dy);
	}

	/// With more than one defending house a horde unit keeps a target beyond its leash only while
	/// that target shoots at it; with one house it keeps any (the mode as before).
	inline bool Keeps_Target(bool leashed, int cells, int leash, bool shoots_back)
	{
		return(!leashed || cells <= leash || shoots_back);
	}

	/// A leashed horde unit in range of its target: whether its stuck clock starts again, that is
	/// when the target is another one than at the last sample or weaker than it was then. The same
	/// target no weaker (repairs keep up) is no progress, and the stuck clock runs on.
	inline bool Hold_Renews(int held_id, int held_strength, int id, int strength)
	{
		return(id != held_id || strength < held_strength);
	}

	/// What becomes of a leashed medic, or an engineer, that stands still while its group may fight on.
	enum GroupKeepType {
		GROUP_KEEPS_NOT,	// The stuck rule as it is.
		GROUP_KEEPS_THERE,	// As far as it goes: neither sent on nor removed.
		GROUP_KEEPS_SHORT	// Held up on its march: sent on once, not removed.
	};

	/// fights: an armed soldier of its group lives. takes: it is an engineer with a structure to
	/// take. there: it stands by the structure it marches on.
	inline GroupKeepType Group_Keeps(bool fights, bool takes, bool there)
	{
		if (!fights || takes) return(GROUP_KEEPS_NOT);
		return(there ? GROUP_KEEPS_THERE : GROUP_KEEPS_SHORT);
	}

	/// Whether its stuck clock starts again in this pass, so that the time to its removal runs
	/// from the end of the group's last armed soldier.
	inline bool Group_Restarts(GroupKeepType keeps, int strikes)
	{
		return(keeps == GROUP_KEEPS_THERE || (keeps == GROUP_KEEPS_SHORT && strikes > 0));
	}

	/// A structure a leashed horde engineer or unarmed soldier may go for.
	struct GoalType {
		int Rank = 0;				// How good a kind of structure it is for the soldier.
		bool Held = false;			// The one it went for before.
		long long Distance = 0;		// From the soldier.
	};

	/// Whether goal beats best: the better kind first, then the one held, then the nearer.
	inline bool Better_Goal(GoalType const & goal, GoalType const & best)
	{
		if (goal.Rank != best.Rank) return(goal.Rank > best.Rank);
		if (goal.Held != best.Held) return(goal.Held);
		return(goal.Distance < best.Distance);
	}
}
