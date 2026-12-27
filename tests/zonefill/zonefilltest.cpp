/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The zone fill on its own stack against the recursive one it replaced: same zone numbers, links and spans.

#include "zonefill.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct TestCell
{
	int ZoneID = 0;
	unsigned char Passability = 0;
	unsigned char Height = 0;
};

int const PASSABLE_NONE = 6;		// The type whose links do not ask for the height.
int const OUTSIDE = 7;


// The recursive MapClass::Zone_Span of the original, with its members as parameters.
struct OldFill
{
	std::vector<std::pair<int, int>> * Links;
	int Last;
	int Stride;
	int Depth = 0;
	int Deepest = 0;

	void Link(int from, int to)
	{
		Links->emplace_back(from, to);
		Last = from;
	}

	int Zone_Span(TestCell * data, int zone, int & skip)
	{
		Depth++;
		Deepest = Depth > Deepest ? Depth : Deepest;
		int passability = data->Passability;
		bool nopass = passability == PASSABLE_NONE;
		int cell_height = data->Height;
		TestCell * begin = data;
		TestCell * end = data;

		while (begin->Passability == passability) {
			if (abs(begin->Height - cell_height) >= 2) {
				break;
			}
			begin->ZoneID = zone;
			cell_height = begin->Height;
			begin--;
		}
		int begin_zone = begin->ZoneID;
		if (begin_zone != 0 && (abs(begin->Height - cell_height) < 2 || nopass) && begin_zone != Last && begin_zone != zone) {
			Link(begin_zone, zone);
		}
		while (end->Passability == passability) {
			if (abs(end->Height - cell_height) >= 4) {
				break;
			}
			end->ZoneID = zone;
			cell_height = end->Height;
			end++;
		}
		int end_zone = end->ZoneID;
		if (end_zone != 0 && (abs(end->Height - cell_height) < 2 || nopass) && end_zone != Last && end_zone != zone) {
			Link(end_zone, zone);
		}

		int filled = int(end - begin - 1);
		begin++;
		int skip1 = 0;
		int skip2 = 0;
		skip = int(end - data - 1);
		end--;

		int stride = Stride;
		int diag = stride + 1;
		TestCell * fbegin = begin - diag;
		TestCell * fbegin2 = begin + stride - 1;
		TestCell * fend2 = end + diag;
		TestCell * fend = end - stride + 1;

		while (fbegin <= fend) {
			int zzone = fbegin->ZoneID;
			TestCell * adjacent;
			if (fbegin < fend - 1) {
				adjacent = fbegin + diag;
			} else {
				adjacent = fbegin == fend - 1 ? fbegin + stride : fbegin - 1 + stride;
			}
			if (zzone == 0) {
				if (fbegin->Passability == passability && abs(fbegin->Height - adjacent->Height) < 2) {
					filled += Zone_Span(fbegin, zone, skip1);
					fbegin += skip1;
				} else {
					fbegin++;
				}
			} else {
				if (zzone != zone && zzone != Last && (abs(fbegin->Height - adjacent->Height) < 2 || nopass)) {
					Link(zzone, zone);
				}
				fbegin++;
			}
		}
		while (fbegin2 <= fend2) {
			int id = fbegin2->ZoneID;
			TestCell * adjacent;
			if (fbegin2 < fend2 - 1) {
				adjacent = fbegin2 - stride + 1;
			} else {
				adjacent = fbegin2 == fend2 - 1 ? fbegin2 - stride : fbegin2 - diag;
			}
			if (id == 0) {
				if (fbegin2->Passability == passability && abs(fbegin2->Height - adjacent->Height) < 2) {
					filled += Zone_Span(fbegin2, zone, skip2);
					fbegin2 += skip2;
				} else {
					fbegin2++;
				}
			} else {
				if (id != zone && id != Last && (abs(fbegin2->Height - adjacent->Height) < 2 || nopass)) {
					Link(id, zone);
				}
				fbegin2++;
			}
		}
		Depth--;
		return(filled);
	}
};


struct Rng
{
	uint32_t State;
	uint32_t Next(uint32_t range)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return(State % range);
	}
};


// The cell zone table of a map: the diamond of its cells in a square, everything else outside.
std::vector<TestCell> Terrain(int width, int height, int obstacle_percent, int levels, uint32_t seed)
{
	int const stride = width + height + 1;
	std::vector<TestCell> cells((size_t)stride * stride);
	Rng rng = {seed};
	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			TestCell & cell = cells[(size_t)y * stride + x];
			bool const on_map = x + y > width && x - y < width && y - x < width && x + y <= width + 2 * height;
			cell.Passability = !on_map ? OUTSIDE : (int)rng.Next(100) < obstacle_percent ? (unsigned char)(1 + rng.Next(6)) : 0;
			// Plateaus of 8 by 8 cells with single cells raised or lowered on them.
			cell.Height = levels == 0 ? 0 : (unsigned char)(((x / 8 * 7 + y / 8 * 13) % levels) + (rng.Next(8) == 0 ? rng.Next(3) : 0));
		}
	}
	return(cells);
}


struct Outcome
{
	std::vector<int> Zones;
	std::vector<std::pair<int, int>> Links;
	std::vector<int> Spans;
	size_t Deepest = 0;

	bool Same(Outcome const & other) const { return(Zones == other.Zones && Links == other.Links && Spans == other.Spans); }
};


// The scan of MapClass::Zone_Reset over either fill.
Outcome Number_Zones(std::vector<TestCell> cells, int stride, bool is_old)
{
	Outcome outcome;
	OldFill old = {&outcome.Links, 0, stride};
	ZoneFill<TestCell> fill;
	TestCell * cell = cells.data();
	TestCell * const end = cell + cells.size();
	int zone = 1;
	int skip = 0;
	while (cell < end) {
		if (cell->Passability != OUTSIDE && cell->ZoneID == 0) {
			int filled = 0;
			if (is_old) {
				old.Last = 0;
				filled = old.Zone_Span(cell, zone, skip);
			} else {
				int last = 0;
				ZoneFill<TestCell>::Result const result = fill.Run(cell, zone, stride, PASSABLE_NONE, last, [&](int from, int to) {outcome.Links.emplace_back(from, to);});
				filled = result.Filled;
				skip = result.Skip;
			}
			outcome.Spans.push_back(filled);
			outcome.Spans.push_back(skip);
			zone++;
			cell += skip;
		} else {
			cell++;
		}
	}
	for (TestCell const & each : cells) {
		outcome.Zones.push_back(each.ZoneID);
	}
	outcome.Deepest = is_old ? (size_t)old.Deepest : fill.Deepest();
	return(outcome);
}

}


int main()
{
	bool same = true;
	uint32_t seed = 1;
	for (int obstacles : {0, 3, 5, 15, 30, 60}) {
		for (int levels : {0, 3, 12}) {
			for (int size = 0; size < 4; size++) {
				int const width = 3 + size * 19;
				int const height = 60 - size * 13;
				std::vector<TestCell> const cells = Terrain(width, height, obstacles, levels, 7919 * seed++);
				same = same && Number_Zones(cells, width + height + 1, true).Same(Number_Zones(cells, width + height + 1, false));
			}
		}
	}
	Check(same, "72 random terrains get the zone numbers, links and spans of the old fill");

	// The new fill runs here, on the program stack of 1 MB; the old one needs more on such maps.
	bool large_same = true;
	for (int obstacles : {5, 15, 30}) {
		for (int levels : {0, 12}) {
			std::vector<TestCell> const cells = Terrain(499, 500, obstacles, levels, 104729u * (uint32_t)(obstacles + levels));
			Outcome const now = Number_Zones(cells, 1000, false);
			std::vector<int> const zones = now.Zones;
			size_t numbered = 0;
			for (int zone : zones) {
				numbered += zone != 0 ? 1 : 0;
			}
			large_same = large_same && numbered == 500u * (2 * 499 - 1);
			std::printf("499 x 500, %d%% obstacles, %d levels: %d zones, %zu spans deep\n", obstacles, levels, (int)now.Spans.size() / 2, now.Deepest);
		}
	}
	Check(large_same, "maps of 499 by 500 are numbered whole within the program's stack");

	bool middle_same = true;
	for (int obstacles : {5, 15, 30}) {
		std::vector<TestCell> const cells = Terrain(120, 120, obstacles, 12, 15485863u * (uint32_t)obstacles);
		Outcome const old = Number_Zones(cells, 241, true);
		Outcome const now = Number_Zones(cells, 241, false);
		middle_same = middle_same && old.Same(now) && old.Deepest == now.Deepest;
	}
	Check(middle_same, "maps of 120 by 120 agree with the old fill, level for level");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
