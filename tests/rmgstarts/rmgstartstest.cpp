/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the spacing and shared-zone checks the random map generator applies to player starts.

#include "rmgstarts.h"

#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	using RMGStarts::Point;

	Check(RMGStarts::Integer_Sqrt(0) == 0, "square root of 0");
	Check(RMGStarts::Integer_Sqrt(1250) == 35, "square root of 1250 rounds down");
	Check(RMGStarts::Integer_Sqrt(1296) == 36, "square root of a perfect square");

	// Smallest 2-player map (50 x 50): sqrt(1250) / 3 = 11.
	Check(RMGStarts::Min_Spacing(50, 50, 2) == 11, "small 2-player map keeps 11 cells");
	// Largest 2-player map (100 x 100) is capped at the strict pass's 16 cells.
	Check(RMGStarts::Min_Spacing(100, 100, 2) == 16, "large 2-player map capped at 16 cells");
	Check(RMGStarts::Min_Spacing(20, 20, 8) == 10, "tiny crowded map held at the 10-cell floor");
	Check(RMGStarts::Min_Spacing(50, 50, 0) == 16, "zero players counts as one");
	for (int players = 2; players <= 8; players++) {
		for (int size = 50; size <= 175; size += 25) {
			int const spacing = RMGStarts::Min_Spacing(size, size, players);
			if (spacing < RMGStarts::MIN_SPACING_FLOOR || spacing > RMGStarts::MIN_SPACING_CEILING) {
				Check(false, "spacing stays within floor and ceiling");
			}
		}
	}
	Check(RMGStarts::Min_Spacing(50, 50, 4) <= RMGStarts::Min_Spacing(100, 100, 4), "a larger map never asks for less spacing");

	{
		Point const starts[4] = {{10, 10}, {40, 10}, {10, 40}, {40, 40}};
		int const zones[4] = {3, 3, 3, 3};
		Check(RMGStarts::Count_Acceptable(starts, zones, 4, 16) == 4, "four spread starts in one zone all pass");
	}
	{
		// The relaxed symmetric pass could accept starts 6 cells apart.
		Point const starts[2] = {{20, 20}, {26, 20}};
		int const zones[2] = {1, 1};
		Check(RMGStarts::Count_Acceptable(starts, zones, 2, 16) == 1, "starts 6 cells apart are refused");
		Check(RMGStarts::Count_Acceptable(starts, zones, 2, 6) == 2, "spacing equal to the floor passes");
	}
	{
		Point const starts[3] = {{10, 10}, {60, 60}, {10, 60}};
		int const zones[3] = {1, 2, 1};
		Check(RMGStarts::Count_Acceptable(starts, zones, 3, 16) == 2, "a start on another island is refused");
	}
	{
		Point const starts[3] = {{10, 10}, {12, 10}, {40, 10}};
		int const zones[3] = {1, 1, 1};
		Check(RMGStarts::Count_Acceptable(starts, zones, 3, 16) == 2, "a refused start does not block a later one");
	}
	{
		Point const starts[1] = {{5, 5}};
		int const zones[1] = {7};
		Check(RMGStarts::Count_Acceptable(starts, zones, 1, 16) == 1, "a single start always passes");
		Check(RMGStarts::Count_Acceptable(starts, zones, 0, 16) == 0, "no starts count as none");
	}

	// Fallback seeds for a fixed-seed battlefield.
	Check(RMGStarts::Fallback_Seed(20011, 0) == 20011, "the first try is the seed itself");
	Check(RMGStarts::Fallback_Seed(20011, 1) == 27930, "the second try is 7919 on");
	Check(RMGStarts::Fallback_Seed(65000, 1) == (65000 + 7919) - 65536, "fallback seeds wrap inside 0-65535");
	{
		bool distinct = true;
		bool in_range = true;
		for (int seed = 0; seed <= 65535 && distinct && in_range; seed += 37) {
			for (int a = 0; a < RMGStarts::FALLBACK_TRIES; a++) {
				int const value = RMGStarts::Fallback_Seed(seed, a);
				in_range = in_range && value >= 0 && value <= 65535;
				for (int b = 0; b < a; b++) {
					distinct = distinct && RMGStarts::Fallback_Seed(seed, b) != value;
				}
			}
		}
		Check(in_range, "fallback seeds stay within 0-65535");
		Check(distinct, "a seed's fallback tries are all different");
	}

	// Terrain seeds of the builds of one map whose starts do not fit.
	Check(RMGStarts::Terrain_Seed(20011, 0) == 20011u, "the first build lays out the map's own seed");
	Check(RMGStarts::Terrain_Seed(0, 0) == 0u && RMGStarts::Terrain_Seed(65535, 0) == 65535u, "every panel seed builds first on itself");
	Check(RMGStarts::Terrain_Seed(20011, 1) == 20011u + 65536u, "a retry is 65536 on per retry");
	Check(RMGStarts::Terrain_Seed(20011, 4) == 20011u + 4u * 65536u, "the last retry is fixed arithmetic too");
	Check(RMGStarts::Terrain_Seed(-1, 1) == 65535u, "a negative seed wraps alike on every machine");
	Check(RMGStarts::TERRAIN_RETRIES >= 1 && RMGStarts::TERRAIN_RETRIES <= 8, "a small fixed number of retries");
	{
		bool fresh = true;
		for (int seed = 0; seed <= 65535 && fresh; seed += 13) {
			for (int retry = 1; retry <= RMGStarts::TERRAIN_RETRIES; retry++) {
				unsigned const value = RMGStarts::Terrain_Seed(seed, retry);
				fresh = fresh && value > 65535u;
				for (int other = 0; other < retry; other++) {
					fresh = fresh && RMGStarts::Terrain_Seed(seed, other) != value;
				}
			}
		}
		Check(fresh, "a retry's terrain is no panel seed's terrain and no earlier retry's");
	}

	// Players a generated map may be set for, and the starts it is built with.
	Check(RMGStarts::Player_Limit(false, 16) == 8, "a mode with start positions stops at eight");
	Check(RMGStarts::Player_Limit(false, 4) == 8, "other modes stay at eight whatever they seat");
	Check(RMGStarts::Player_Limit(true, 16) == 16, "Sole Survivor goes to sixteen");
	Check(RMGStarts::Player_Limit(true, 12) == 12, "Sole Survivor follows the mode's seats");
	Check(RMGStarts::Player_Limit(true, 4) == 8, "an open-ground mode never drops below eight");
	Check(RMGStarts::Player_Limit(true, 40) == 16, "no mode goes past sixteen");
	Check(RMGStarts::Start_Count(2) == 2, "two players get two starts");
	Check(RMGStarts::Start_Count(8) == 8, "eight players get eight starts");
	Check(RMGStarts::Start_Count(9) == 8 && RMGStarts::Start_Count(16) == 8, "past eight players the map keeps eight starts");
	Check(RMGStarts::Start_Count(-3) == 0, "a negative count places nothing");
	for (int players = 2; players <= 16; players++) {
		int const starts = RMGStarts::Start_Count(players);
		Check(starts >= 2 && starts <= 8 && starts <= players, "every settable count builds two to eight starts");
	}

	if (Failures != 0) {
		std::printf("%d check(s) FAILED\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
