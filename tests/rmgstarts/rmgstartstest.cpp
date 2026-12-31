/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the spacing and shared-zone checks the random map generator applies to player starts, and the check that
// nothing it puts down shuts the way between them.

#include "rmgstarts.h"
#include "rmgway.h"

#include <cstdio>
#include <string>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// May the cells marked X be closed on this map? A # is rock, every other mark is open ground.
bool May_Close(std::vector<std::string> const & rows)
{
	int const width = (int)rows[0].size();
	int const height = (int)rows.size();
	std::vector<RMGStarts::Point> closed;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (rows[y][x] == 'X') {
				closed.push_back(RMGStarts::Point{x, y});
			}
		}
	}
	return(RMGWay::Is_Way_Round_Left(closed, width * height,
		[&](RMGStarts::Point const & at) { return(at.Y * width + at.X); },
		[&](RMGStarts::Point const & at) { return(at.X >= 0 && at.X < width && at.Y >= 0 && at.Y < height); },
		[](RMGStarts::Point const & at, int dir) {
			static int const across[8] = {0, 1, 1, 1, 0, -1, -1, -1};
			static int const down[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
			return(RMGStarts::Point{at.X + across[dir], at.Y + down[dir]});
		},
		[&](RMGStarts::Point const &, RMGStarts::Point const & to) { return(rows[to.Y][to.X] != '#'); }));
}


// Two rooms of the given width and nine rows, joined by a passage through the rock between them.
std::vector<std::string> Two_Rooms(int left, int right, std::string const & passage_1, std::string const & passage_2)
{
	std::vector<std::string> rows(9, std::string(left, '.') + std::string(passage_1.size(), '#') + std::string(right, '.'));
	rows[4].replace(left, passage_1.size(), passage_1);
	rows[5].replace(left, passage_2.size(), passage_2);
	return(rows);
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

	{
		Point const starts[3] = {{10, 10}, {60, 60}, {10, 60}};
		int const zones[3] = {4, 4, 9};
		Check(RMGStarts::Count_Acceptable(starts, zones, 3, 16, 4) == 2, "starts are compared with the main land");
		Check(RMGStarts::Count_Acceptable(starts, zones, 3, 16, 9) == 1, "a first start off the main land is refused too");
		Check(RMGStarts::Count_Acceptable(starts, zones, 3, 16, 7) == 0, "no start on the main land counts as none");
	}
	Check(RMGStarts::Land_Lost(10000, 9200) == 0, "eight percent of the ground cut off is let pass");
	Check(RMGStarts::Land_Lost(10000, 9199) == 801 && RMGStarts::Land_Lost(1000000, 100000) == 9000, "more than that is a fault, told by its share");
	Check(RMGStarts::Land_Lost(0, 0) == 0, "a map without ground is not cut off");
	// The one rule for laying a map out again.
	{
		using RMGStarts::Verdict;
		int const cells = 175 * 175;
		int const last = RMGStarts::TERRAIN_RETRIES;
		Verdict const none;
		Verdict const good{true, 0, 0, 0};
		Verdict const bare{true, 0, 0, 300};
		Verdict const barer{true, 0, 0, 900};
		Verdict const lost{true, 0, 900, 0};
		Verdict const off{true, 1, 0, 0};
		Verdict const more_off{true, 2, 0, 0};
		Check(RMGStarts::Is_Taken(good, none, 0, cells), "a terrain without a fault is taken at once");
		bool refused = true;
		for (int retry = 0; retry < last; retry++) {
			refused = refused && !RMGStarts::Is_Taken(off, none, retry, cells) && !RMGStarts::Is_Taken(bare, none, retry, cells) && !RMGStarts::Is_Taken(lost, none, retry, cells);
		}
		Check(refused, "one with a fault is not, as long as another is left");
		Check(RMGStarts::Is_Taken(off, none, last, cells) && RMGStarts::Is_Taken(off, more_off, last, cells), "on the last one a start cut off is taken for want of better");
		Check(!RMGStarts::Is_Taken(off, barer, last, cells) && !RMGStarts::Is_Taken(off, lost, last, cells), "but never against bare ground or lost land");
		Check(RMGStarts::Is_Taken(bare, off, last, cells) && RMGStarts::Is_Taken(bare, lost, last, cells) && RMGStarts::Is_Taken(bare, barer, last, cells), "the least bare terrain with all starts joined goes first");
		Check(!RMGStarts::Is_Better(bare, bare) && !RMGStarts::Is_Better(none, none), "of two alike the earlier one stays");
		Check(!RMGStarts::Is_Taken(none, none, last, cells), "a terrain the starts do not fit on is never taken");
		Check(RMGStarts::Too_Bare(200, 199, cells) == 0 && RMGStarts::Too_Bare(201, 60, cells) == 201 && RMGStarts::Too_Bare(200, 200, cells) == 200, "slits are let pass, a large hole is not");
		Check(RMGStarts::Too_Bare(700, 60, 350 * 350) == 0 && RMGStarts::Too_Bare(200, 200, 350 * 350) == 200, "a larger map may have more slits, but no larger one");
		Verdict const cut{true, 0, 0, 0, 4};
		Check(RMGStarts::Too_Cut(2) == 0 && RMGStarts::Too_Cut(3) == 3, "two cuts through the shores are let pass, three are not");
		Check(!RMGStarts::Is_Taken(cut, none, 0, cells) && RMGStarts::Is_Better(cut, bare) && RMGStarts::Is_Better(good, cut), "cuts in the shores count less than bare ground");
		int const huge = RMGStarts::Bare_Retries(350 * 350);
		Check(RMGStarts::Bare_Retries(60 * 60) == last && RMGStarts::Bare_Retries(cells) == last && huge < last && huge > 0, "larger maps are laid out again for holes less often");
		Check(RMGStarts::Is_Taken(bare, none, huge, 350 * 350) && !RMGStarts::Is_Taken(off, none, huge, 350 * 350), "which does not hold for a start cut off");
		int const colossal = 480 * 480;
		Check(!RMGStarts::Is_Taken(lost, none, 1, colossal) && RMGStarts::Is_Taken(lost, none, 2, colossal), "for lost land every size is laid out again twice");

		// Territory 0 of the tour: 27.3, 8.4 and 46.7 percent of the ground out of reach.
		Verdict shares[RMGStarts::TERRAIN_RETRIES + 1] = {
			{true, 0, RMGStarts::Land_Lost(6623, 6623 - 1809), 0}, {true, 0, RMGStarts::Land_Lost(6175, 6175 - 520), 0}, {true, 0, RMGStarts::Land_Lost(6011, 6011 - 2806), 0}};
		Check(shares[0].LandLost == 2731 && shares[1].LandLost == 842 && shares[2].LandLost == 4668, "the shares of three terrains");
		Check(!RMGStarts::Is_Taken(shares[2], shares[1], 2, cells) && !RMGStarts::Is_Last(shares[1], 2, cells), "the third terrain is refused for its land too, and two are left");
		Check(RMGStarts::Is_Taken(good, shares[1], 3, cells), "a sound one after it is taken");
		Check(!RMGStarts::Is_Taken(shares[2], shares[1], last, cells) && RMGStarts::Is_Taken(shares[1], shares[0], last, cells), "the last one only with less land lost than any before");
		Check(RMGStarts::Best_Of(shares, 3) == 1 && RMGStarts::Best_Of(shares, 1) == 0 && RMGStarts::Best_Of(shares, 0) == -1, "the least land lost is built");
		Check(RMGStarts::Is_Kept(shares[1], shares, 3, 1), "and kept when its starts are joined");
		Verdict built = shares[1];
		built.StartsOff = 1;
		Check(!RMGStarts::Is_Kept(built, shares, 3, 1), "but not with a start cut off while another terrain promises better");
		shares[1] = built;
		Check(RMGStarts::Best_Of(shares, 3) == 0, "which is then built");
		shares[0].HasStarts = shares[2].HasStarts = false;
		Check(RMGStarts::Best_Of(shares, 3) == 1 && RMGStarts::Is_Kept(built, shares, 3, 1), "when the starts fit on no other the start cut off is let pass");
		Check(!RMGStarts::Is_Kept(none, shares, 3, 1), "a map without its starts is not");
		shares[1].HasStarts = false;
		Check(RMGStarts::Best_Of(shares, 3) == -1, "no terrain is left when the starts fit on none");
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

	// Starts of the size steps past Extra large.
	Check(RMGStarts::Wide_Spacing(230, 230, 8, 10) == 20, "Huge keeps eight starts 20 cells apart");
	Check(RMGStarts::Wide_Spacing(480, 480, 8, 10) == 42, "Colossal keeps eight starts 42 cells apart");
	Check(RMGStarts::Wide_Spacing(480, 480, 2, 10) == 84, "Colossal keeps two starts 84 cells apart");
	Check(RMGStarts::Min_Spacing(480, 480, 8) == 16, "the spacing of the first four steps keeps its ceiling");

	// Spacing that begins wide and gives way.
	Check(RMGStarts::Wide_Spacing(175, 175, 8, 0) == 30, "eight starts on Extra large first ask for 30 cells");
	Check(RMGStarts::Wide_Spacing(175, 175, 8, 10) == 16, "and settle for the least spacing in the end");
	Check(RMGStarts::Wide_Spacing(100, 100, 2, 0) == 35, "two starts on 100 cells first ask for 35");

	for (int players = 2; players <= 8; players++) {
		for (int attempt = 0; attempt < 20; attempt++) {
			Check(RMGStarts::Wide_Spacing(230, 230, players, attempt + 1) <= RMGStarts::Wide_Spacing(230, 230, players, attempt)
				&& RMGStarts::Wide_Spacing(50, 50, players, attempt) >= RMGStarts::Min_Spacing(50, 50, players), "the spacing only ever gives way, and not past the least");
		}
	}

	// The Tiberium a poor start is raised to.
	{
		int const even[3] = {1000, 1000, 1000};
		int const poor[4] = {1000, 900, 800, 100};
		int const rich[4] = {5000, 100, 100, 100};
		Check(RMGStarts::Fair_Tiberium(even, 3) == 600, "even starts are left alone");
		Check(RMGStarts::Fair_Tiberium(poor, 4) == 600, "a poor start is raised to three fifths of the best");
		Check(RMGStarts::Fair_Tiberium(rich, 4) == 2650, "one very rich start raises the others to twice the average");
		Check(RMGStarts::Fair_Tiberium(even, 0) == 0, "no starts ask for nothing");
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

	// Whether something the generator puts down leaves a way round.
	Check(May_Close(Two_Rooms(20, 20, "..X..", ".....")), "half of a passage of two cells may be closed");
	Check(!May_Close(Two_Rooms(20, 20, "..X..", "..X..")), "the whole of it may not");
	Check(!May_Close(Two_Rooms(20, 20, "..X..", "#####")), "nor the only cell of a narrow one");
	Check(May_Close(Two_Rooms(20, 20, "X....", ".X...")), "between two that touch at a corner a unit still steps across");
	Check(May_Close(Two_Rooms(20, 20, "##X##", "#####")), "a cell that joins nothing may be closed");
	Check(May_Close(Two_Rooms(20, 6, "..X..", "#####")), "a corner of 54 cells may be shut in");
	Check(May_Close(Two_Rooms(6, 20, "..X..", "#####")), "on either side");
	Check(!May_Close(Two_Rooms(20, 7, "X....", "#####")), "a piece of 68 cells may not");
	Check(!May_Close(Two_Rooms(7, 20, "....X", "#####")), "whichever side is looked at first");
	{
		std::vector<std::string> ring = Two_Rooms(20, 20, "..X..", "#####");
		ring.push_back(std::string(45, '.'));
		Check(May_Close(ring), "a passage may be closed when there is another way");
		ring[9][22] = 'X';
		Check(!May_Close(ring), "but not both ways at once");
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
