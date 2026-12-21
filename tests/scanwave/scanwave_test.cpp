/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The radar scan's reveal wave (scanwave.h). The cells MapClass::Sight_From opens at a radius are worked out here
// from the engine's own sight tables, read from code/map.cpp, with Sight_From's own tests (the table prefix for the
// radius, the column limit and the truncated length). For every reveal radius and wave length: each frame's set is
// inside the final set, the sets only grow, every opened cell lies inside the front, and the last frame's set is the
// set the instant scan opened.

#include "scanwave.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#ifndef SCANWAVE_MAP_CPP
#error SCANWAVE_MAP_CPP names code/map.cpp
#endif

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::vector<std::pair<int, int>> Offsets;
int Counts[11] = {};

std::string Between(std::string const & text, char const * from, char const * to)
{
	size_t const start = text.find(from);
	if (start == std::string::npos) {
		return(std::string());
	}
	size_t const end = text.find(to, start);
	return(end == std::string::npos ? std::string() : text.substr(start, end - start));
}

bool Read_Tables(void)
{
	std::ifstream file(SCANWAVE_MAP_CPP);
	std::stringstream buffer;
	buffer << file.rdbuf();
	std::string const text = buffer.str();

	std::string const offsets = Between(text, "MapClass::RadiusOffset[] = {", "};");
	std::regex const cell(R"(Cell\((-?\d+),(-?\d+)\))");
	for (std::sregex_iterator it(offsets.begin(), offsets.end(), cell), end; it != end; ++it) {
		Offsets.emplace_back(std::atoi((*it)[1].str().c_str()), std::atoi((*it)[2].str().c_str()));
	}

	std::string const counts = Between(text, "MapClass::RadiusCount[] = {", "};");
	std::regex const row(R"(/\*\s*(\d+)\s*\*/\s*([0-9+ ]+),?)");
	int rows = 0;
	for (std::sregex_iterator it(counts.begin(), counts.end(), row), end; it != end; ++it) {
		int const index = std::atoi((*it)[1].str().c_str());
		std::string const sum = (*it)[2].str();
		int total = 0;
		std::regex const number(R"(\d+)");
		for (std::sregex_iterator n(sum.begin(), sum.end(), number), nend; n != nend; ++n) {
			total += std::atoi(n->str().c_str());
		}
		if (index >= 0 && index <= 10) {
			Counts[index] = total;
			rows++;
		}
	}
	return(rows == 11 && (int)Offsets.size() == Counts[10]);
}

// The offsets Sight_From visits and marks at a radius, about a centre cell at 0,0 (map edges and heights aside).
std::set<std::pair<int, int>> Sight_Set(int radius)
{
	std::set<std::pair<int, int>> cells;
	if (radius <= 0) {
		return(cells);
	}
	radius = std::min(radius, 10);
	for (int index = 0; index < Counts[radius]; index++) {
		int const dx = Offsets[index].first;
		int const dy = Offsets[index].second;
		if (std::abs(dx) > radius) {
			continue;
		}
		int const length = (int)(short)std::sqrt((double)dx * (double)dx + (double)dy * (double)dy);
		if (length > radius) {
			continue;
		}
		cells.emplace(dx, dy);
	}
	return(cells);
}

bool Includes(std::set<std::pair<int, int>> const & outer, std::set<std::pair<int, int>> const & inner)
{
	for (auto const & cell : inner) {
		if (outer.count(cell) == 0) {
			return(false);
		}
	}
	return(true);
}

}

static_assert(ScanWave::Revealed_Radius(0, 8, 30) == 0, "nothing opens on the landing frame");
static_assert(ScanWave::Revealed_Radius(30, 8, 30) == 8, "the full radius opens when the wave ends");
static_assert(ScanWave::Revealed_Radius(29, 8, 30) < 8, "the full radius is not reached early");
static_assert(ScanWave::Revealed_Radius(0, 8, 0) == 8, "no wave opens everything at once");

int main()
{
	Check(Read_Tables(), "the sight tables of map.cpp are read (309 offsets in 11 rings)");
	Check(Counts[10] == 309 && Counts[1] == 9, "the ring totals are the engine's");

	bool subset = true;
	bool grows = true;
	bool last = true;
	bool behind = true;
	bool sequence = true;
	bool radius_grows = true;
	bool opens = true;
	for (int reveal = 1; reveal <= 10; reveal++) {
		std::set<std::pair<int, int>> const today = Sight_Set(reveal);
		for (int duration = 1; duration <= 120; duration++) {
			std::set<std::pair<int, int>> previous;
			std::set<std::pair<int, int>> opened;
			int previous_radius = 0;
			for (int elapsed = 0; elapsed <= duration; elapsed++) {
				int const radius = ScanWave::Revealed_Radius(elapsed, reveal, duration);
				std::set<std::pair<int, int>> const now = Sight_Set(radius);
				subset = subset && Includes(today, now);
				grows = grows && Includes(now, previous);
				radius_grows = radius_grows && radius >= previous_radius;
				// What the engine does: Scan_Wave_AI reveals only when the radius grows, Scan_Wave_Finish at the end.
				if (ScanWave::Is_Done(elapsed, duration)) {
					std::set<std::pair<int, int>> const full = Sight_Set(reveal);
					opened.insert(full.begin(), full.end());
				} else if (radius > ScanWave::Revealed_Radius(elapsed - 1, reveal, duration)) {
					opened.insert(now.begin(), now.end());
				}
				sequence = sequence && opened == now;
				if (elapsed < duration) {
					long long const front = (long long)(reveal + 1) * elapsed;
					for (auto const & cell : now) {
						long long const d2 = (long long)cell.first * cell.first + (long long)cell.second * cell.second;
						behind = behind && d2 * duration * duration < front * front;
					}
				}
				previous = now;
				previous_radius = radius;
			}
			last = last && previous == today && opened == today;
			opens = opens && !today.empty();
		}
	}
	Check(opens, "every reveal radius opens some cells");
	Check(radius_grows, "the revealed radius never shrinks from one frame to the next");
	Check(subset, "every frame's set is inside the set the instant scan opens");
	Check(grows, "each frame's set contains the frame before's");
	Check(sequence, "the cells opened so far are always the current frame's set");
	Check(behind, "every opened cell lies inside the front");
	Check(last, "the last frame's set is the set the instant scan opens");

	Check(ScanWave::Revealed_Radius(7, 8, 140) == ScanWave::Revealed_Radius(7, 8, 140),
		"the schedule is a pure function of whole numbers");

	// The length in seconds, turned into game frames at the speed in force when the scan lands.
	Check(ScanWave::Frames_For_Ms(1000, 0, false) == 140, "1 s at the fastest speed, campaign or skirmish: 140 frames (the pacer's 140 a second)");
	Check(ScanWave::Frames_For_Ms(1000, 1, false) == 63, "1 s at speed 1: 63 frames (16 ms a frame, 62.5 a second)");
	Check(ScanWave::Frames_For_Ms(1000, 3, false) == 21, "1 s at speed 3: 21 frames (48 ms a frame)");
	Check(ScanWave::Frames_For_Ms(1000, 6, false) == 10, "1 s at speed 6: 10 frames (96 ms a frame)");
	Check(ScanWave::Frames_For_Ms(1000, 0, true) == 60 && ScanWave::Frames_For_Ms(1000, 1, true) == 45
		&& ScanWave::Frames_For_Ms(1000, 3, true) == 20 && ScanWave::Frames_For_Ms(1000, 4, true) == 15,
		"1 s in network play: the frame rate the lockstep runs at (60, 45, 60 / speed)");
	{
		bool about_one_second = true;
		bool positive = true;
		for (int speed = 0; speed <= ScanWave::SPEED_MAX; speed++) {
			for (int network = 0; network < 2; network++) {
				ScanWave::Rate const rate = ScanWave::Nominal_Rate(speed, network != 0);
				int const frames = ScanWave::Frames_For_Ms(1000, speed, network != 0);
				// The frames last within half a frame of one second at the speed's own frame rate.
				long long const twice_ms = 2000LL * frames * rate.Den;
				about_one_second = about_one_second && std::llabs(twice_ms - 2000LL * rate.Num) <= 1000LL * rate.Den;
				for (int ms = 1; ms <= ScanWave::MS_MAX; ms += 7) {
					positive = positive && ScanWave::Frames_For_Ms(ms, speed, network != 0) >= 1;
				}
			}
		}
		Check(about_one_second, "at every speed, single or network, 1 s is the nearest whole number of frames to 1 s");
		Check(positive, "any length above 0 takes at least one frame");
	}
	Check(ScanWave::Frames_For_Ms(0, 0, false) == 0 && ScanWave::Frames_For_Ms(-50, 3, false) == 0,
		"0 s is the instant reveal");
	{
		bool capped = true;
		for (int speed = -1; speed <= ScanWave::SPEED_MAX + 1; speed++) {
			for (int network = 0; network < 2; network++) {
				int const at_cap = ScanWave::Frames_For_Ms(ScanWave::MS_MAX, speed, network != 0);
				capped = capped && ScanWave::Frames_For_Ms(100000, speed, network != 0) == at_cap
					&& ScanWave::Frames_For_Ms(ScanWave::MS_MAX + 1, speed, network != 0) == at_cap;
				ScanWave::Rate const rate = ScanWave::Nominal_Rate(speed, network != 0);
				// at_cap frames last at most 3 s plus half a frame.
				capped = capped && 2000LL * at_cap * rate.Den <= 2LL * ScanWave::MS_MAX * rate.Num + 1000LL * rate.Den;
			}
		}
		Check(capped, "the length stops at three seconds at every speed");
	}
	Check(ScanWave::Frames_For_Ms(3000, 0, false) == 420 && ScanWave::Frames_For_Ms(3000, 6, false) == 31,
		"three seconds: 420 frames at the fastest speed, 31 at speed 6");
	Check(ScanWave::Frames_For_Ms(1000, -3, false) == 140 && ScanWave::Frames_For_Ms(1000, 9, false) == 10,
		"a speed out of range reads as the nearest speed");
	Check(ScanWave::Wave_Frames(ScanWave::FRAMES_UNSET, ScanWave::DEFAULT_MS, 0, false) == 140
		&& ScanWave::Wave_Frames(ScanWave::FRAMES_UNSET, ScanWave::DEFAULT_MS, 3, false) == 21,
		"no RevealWaveFrames=: the default second at the speed");
	Check(ScanWave::Wave_Frames(30, ScanWave::DEFAULT_MS, 0, false) == 30 && ScanWave::Wave_Frames(30, 2500, 6, true) == 30
		&& ScanWave::Wave_Frames(0, 2500, 3, false) == 0 && ScanWave::Wave_Frames(1000, 500, 3, false) == ScanWave::FRAMES_MAX,
		"RevealWaveFrames= overrides the seconds with that many frames, 0 to 300, at every speed");

	// RevealWaveSeconds= is read as text into milliseconds, without floating point.
	Check(ScanWave::Parse_Ms("1", -7) == 1000 && ScanWave::Parse_Ms("1.0", -7) == 1000 && ScanWave::Parse_Ms("0.75", -7) == 750
		&& ScanWave::Parse_Ms(".5", -7) == 500 && ScanWave::Parse_Ms("2.", -7) == 2000 && ScanWave::Parse_Ms(" 1.25 ", -7) == 1250
		&& ScanWave::Parse_Ms("0.1234", -7) == 123 && ScanWave::Parse_Ms("0", -7) == 0 && ScanWave::Parse_Ms("3.000", -7) == 3000,
		"RevealWaveSeconds= values read as milliseconds");
	Check(ScanWave::Parse_Ms("", -7) == -7 && ScanWave::Parse_Ms(nullptr, -7) == -7 && ScanWave::Parse_Ms("-1", -7) == -7
		&& ScanWave::Parse_Ms("abc", -7) == -7 && ScanWave::Parse_Ms("1.2.3", -7) == -7 && ScanWave::Parse_Ms(".", -7) == -7
		&& ScanWave::Parse_Ms("1e3", -7) == -7,
		"an empty or malformed RevealWaveSeconds= keeps the value before it");
	Check(ScanWave::Parse_Ms("99999999999999", -7) > ScanWave::MS_MAX, "a huge value stays positive, for the clamp to three seconds");
	Check(ScanWave::Revealed_Radius(1000, 8, 30) == 8 && ScanWave::Is_Done(30, 30) && !ScanWave::Is_Done(29, 30),
		"the wave ends on its last frame");
	Check(ScanWave::Front_Leptons(30.0f, 8, 30) == 9.0f * 256.0f && ScanWave::Front_Leptons(0.0f, 8, 30) == 0.0f,
		"the front runs from the target out to the edge of the last ring");
	Check(ScanWave::Front_Alpha(20.0f, 30) == 0.0f, "the pulse fades before the reveal ends");
	Check(ScanWave::Front_Alpha(30.0f, 30) == 0.0f && ScanWave::Front_Alpha(10.0f, 30) == 1.0f,
		"the front fades out as the wave ends");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
