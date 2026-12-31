/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgsize.h"
#include "seatlimit.h"

// Pure checks the random map generator applies to a set of player starts.

namespace RMGStarts
{
	struct Point
	{
		int X = 0;
		int Y = 0;
	};

	constexpr int MIN_SPACING_FLOOR = 10;

	// The generator's strict start pass keeps starts 16 cells apart, so no start it accepts is refused.
	constexpr int MIN_SPACING_CEILING = 16;

	constexpr int Integer_Sqrt(int value)
	{
		if (value <= 0) return(0);
		int root = 0;
		while ((root + 1) * (root + 1) <= value) {
			root++;
		}
		return(root);
	}

	// Least distance, in cells, kept between any two starts on a playfield of the given local size.
	constexpr int Min_Spacing(int local_width, int local_height, int num_players)
	{
		if (num_players < 1) num_players = 1;
		int const per_player = (local_width * local_height) / num_players;
		int const spacing = Integer_Sqrt(per_player) / 3;
		if (spacing < MIN_SPACING_FLOOR) return(MIN_SPACING_FLOOR);
		if (spacing > MIN_SPACING_CEILING) return(MIN_SPACING_CEILING);
		return(spacing);
	}

	// The spacing asked for on the attempt'th of a terrain's attempts to place the starts: from half the side of the
	// square each player would have to themselves down to a quarter, so that rivals are close only where the ground
	// leaves no other choice.
	constexpr int WIDE_ATTEMPTS = 10;

	constexpr int Wide_Spacing(int local_width, int local_height, int num_players, int attempt)
	{
		if (num_players < 1) num_players = 1;
		if (attempt < 0) attempt = 0;
		if (attempt > WIDE_ATTEMPTS) attempt = WIDE_ATTEMPTS;
		int const side = Integer_Sqrt((local_width * local_height) / num_players);
		int const spacing = side * (2 * WIDE_ATTEMPTS - attempt) / (4 * WIDE_ATTEMPTS);
		int const least = Min_Spacing(local_width, local_height, num_players);
		return(spacing < least ? least : spacing);
	}

	// What a start should reach of Tiberium when the others reach these amounts: three fifths of the best, but no
	// more than twice the average, so that one very rich start does not cover the map with fields.
	inline int Fair_Tiberium(int const amounts[], int count)
	{
		long long total = 0;
		long long best = 0;
		for (int i = 0; i < count; i++) {
			total += amounts[i];
			if (amounts[i] > best) best = amounts[i];
		}
		if (count <= 0) return(0);
		long long const share = best * 3 / 5;
		long long const twice = total * 2 / count;
		return((int)(share < twice ? share : twice));
	}

	// Counts the starts, from the first on, that lie in the given movement zone and keep the
	// spacing from every start counted before them. All starts pass when this equals count.
	inline int Count_Acceptable(Point const starts[], int const zones[], int count, int min_spacing, int zone)
	{
		int const min_d2 = min_spacing * min_spacing;
		int accepted[64];
		int accepted_count = 0;
		for (int i = 0; i < count && accepted_count < 64; i++) {
			if (zones[i] != zone) continue;
			bool spaced = true;
			for (int k = 0; k < accepted_count && spaced; k++) {
				int const dx = starts[i].X - starts[accepted[k]].X;
				int const dy = starts[i].Y - starts[accepted[k]].Y;
				spaced = dx * dx + dy * dy >= min_d2;
			}
			if (spaced) {
				accepted[accepted_count++] = i;
			}
		}
		return(accepted_count);
	}

	// The same with the first start's movement zone.
	inline int Count_Acceptable(Point const starts[], int const zones[], int count, int min_spacing)
	{
		return(count <= 0 ? 0 : Count_Acceptable(starts, zones, count, min_spacing, zones[0]));
	}

	// A map is laid out again when more than this share of its ground cannot be driven to, in percent.
	constexpr int CUT_OFF_PERCENT = 8;

	// That share in hundredths of a percent, 0 where it is let pass.
	constexpr int Land_Lost(int ground_cells, int main_cells)
	{
		long long const lost = (long long)(ground_cells - main_cells);
		return(lost * 100 > (long long)ground_cells * CUT_OFF_PERCENT ? (int)(lost * 10000 / ground_cells) : 0);
	}

	// How many times a map whose starts do not all fit is laid out again on fresh terrain before the generator gives up.
	constexpr int TERRAIN_RETRIES = 4;

	// What stays bare after the last pass is as a rule a slit beside a bridge. One hole of this many pixels, or this many
	// in all on a map of the reference size, is more than that.
	constexpr int BARE_PIXELS = 200;

	constexpr int Too_Bare(int pixels, int largest, int cells)
	{
		return(largest >= BARE_PIXELS || pixels > RMGSize::Scaled(BARE_PIXELS, cells) ? pixels : 0);
	}

	// So many straight cuts through its shores are too many for a map; one or two hardly show.
	constexpr int SHORE_CUTS = 3;

	constexpr int Too_Cut(int cuts)
	{
		return(cuts >= SHORE_CUTS ? cuts : 0);
	}

	// Holes show only on a finished map, so the largest maps are laid out again for them less often.
	constexpr int Bare_Retries(int cells)
	{
		int const retries = 2 * TERRAIN_RETRIES * RMGSize::REFERENCE_CELLS / (cells < RMGSize::REFERENCE_CELLS ? RMGSize::REFERENCE_CELLS : cells);
		return(retries < TERRAIN_RETRIES ? retries : TERRAIN_RETRIES);
	}

	// Lost land shows early, before the starts are placed, so the largest maps too are laid out again for it twice.
	constexpr int Land_Retries(int cells)
	{
		int const least = 2;
		int const retries = Bare_Retries(cells);
		return(retries > least ? retries : least);
	}

	/*
	 * What one terrain came to, and the one rule for laying a map out again. A terrain without a fault is taken at once.
	 * When there is none, the best one is built after all: every start joined to the main land comes before all else, then
	 * the least land lost, then the least bare ground, then the fewest cuts in the shores, then the earlier terrain. A terrain refused for its land before its
	 * starts were placed counts as one whose starts are joined; when its build shows otherwise, the best is looked for
	 * again (Is_Kept). All builds are on the same seeds everywhere.
	 */
	struct Verdict
	{
		bool HasStarts = false;		// Every start found its place.
		int StartsOff = 0;			// Starts that cannot reach the main land.
		int LandLost = 0;			// Ground that cannot be driven to, where it is too much (Land_Lost).
		int BarePixels = 0;			// Bare ground, where it is too much (Too_Bare).
		int ShoreCuts = 0;			// Straight cuts through shores, where they are too many (Too_Cut).
	};

	constexpr bool Are_Starts_Joined(Verdict const & verdict)
	{
		return(verdict.HasStarts && verdict.StartsOff == 0);
	}

	constexpr bool Is_Better(Verdict const & verdict, Verdict const & than)
	{
		if (verdict.HasStarts != than.HasStarts) return(verdict.HasStarts);
		if (verdict.StartsOff != than.StartsOff) return(verdict.StartsOff < than.StartsOff);
		if (verdict.LandLost != than.LandLost) return(verdict.LandLost < than.LandLost);
		if (verdict.BarePixels != than.BarePixels) return(verdict.BarePixels < than.BarePixels);
		return(verdict.ShoreCuts < than.ShoreCuts);
	}

	// Is no other terrain tried after this one? With all starts joined fewer are.
	constexpr bool Is_Last(Verdict const & verdict, int retry, int cells)
	{
		if (retry >= TERRAIN_RETRIES) return(true);
		return(Are_Starts_Joined(verdict) && retry >= (verdict.LandLost > 0 ? Land_Retries(cells) : Bare_Retries(cells)));
	}

	constexpr bool Is_Taken(Verdict const & verdict, Verdict const & best, int retry, int cells)
	{
		if (Are_Starts_Joined(verdict) && verdict.LandLost == 0 && verdict.BarePixels == 0 && verdict.ShoreCuts == 0) return(true);
		return(Is_Last(verdict, retry, cells) && Is_Better(verdict, best));
	}

	// The terrain to build when every one had a fault, or -1 when the starts fit on none.
	constexpr int Best_Of(Verdict const verdicts[], int count)
	{
		int best = -1;
		for (int i = 0; i < count; i++) {
			if (verdicts[i].HasStarts && (best < 0 || Is_Better(verdicts[i], verdicts[best]))) best = i;
		}
		return(best);
	}

	// Is the best terrain, built again, kept with the starts it turned out to have? Not while another promises more of them
	// joined. Each build replaces a promise by what came of it, so there is an end to it.
	constexpr bool Is_Kept(Verdict const & verdict, Verdict const verdicts[], int count, int index)
	{
		if (!verdict.HasStarts) return(false);
		for (int i = 0; i < count; i++) {
			if (i != index && verdicts[i].HasStarts && verdicts[i].StartsOff < verdict.StartsOff) return(false);
		}
		return(true);
	}

	/*
	 * Most players a generated map can be set for: one per start position (eight), or, in a mode that
	 * starts every player on open ground instead of at the map's start positions (Sole Survivor), as
	 * many as the mode seats. Every machine reads the same mode, so every machine clamps alike.
	 */
	constexpr int Player_Limit(bool open_ground, int mode_max)
	{
		if (!open_ground) return(SeatLimit::START_POSITIONS);
		if (mode_max < SeatLimit::START_POSITIONS) return(SeatLimit::START_POSITIONS);
		if (mode_max > SeatLimit::MAX_SEATS) return(SeatLimit::MAX_SEATS);
		return(mode_max);
	}

	// Start positions the generator places for a player count: one per player, at most eight. A
	// count above eight (Sole Survivor only) builds the eight-player map; the mode seats the rest.
	constexpr int Start_Count(int num_players)
	{
		if (num_players > SeatLimit::START_POSITIONS) return(SeatLimit::START_POSITIONS);
		return(num_players < 0 ? 0 : num_players);
	}

	// How many seeds a fixed-seed battlefield (a tour territory) tries before it gives up: its own and the next ones.
	constexpr int FALLBACK_TRIES = 8;

	// The seed a fixed-seed battlefield tries on its attempt'th go: the seed itself first, then seeds
	// spread through 0-65535 that every machine derives alike.
	constexpr int Fallback_Seed(int seed, int attempt)
	{
		return((int)(((unsigned)seed + (unsigned)attempt * 7919u) & 0xFFFFu));
	}


	// The seed the terrain of build 'retry' is laid out from: the map's seed itself for the first build, so a map that
	// builds at once is the map it always was; then the seed plus 65536 per retry, which no seed of the panel's range
	// 0-65535 reaches. Unsigned arithmetic wraps alike on every machine.
	constexpr unsigned Terrain_Seed(int seed, int retry)
	{
		return((unsigned)seed + (unsigned)(retry < 0 ? 0 : retry) * 65536u);
	}
}
