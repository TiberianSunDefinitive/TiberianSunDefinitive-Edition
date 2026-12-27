/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The ground vents of the simulation (gasvent.h): when they puff, whom a puff hurts and how much.

#include "gasvent.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::vector<int> Begins(int cell_x, int cell_y, int rate, int frames)
{
	std::vector<int> begins;
	for (int frame = 0; frame < frames; ++frame) {
		if (GasVent::Since_Puff(frame, cell_x, cell_y, rate) == 0) {
			begins.push_back(frame);
		}
	}
	return(begins);
}


void Test_Moments(void)
{
	int const rate = 45;
	int const stretch = rate * GasVent::FRAMES_PER_SECOND;
	bool spaced = true;
	bool whole = true;
	bool steady = true;
	int shortest = 1 << 30;
	int longest = 0;
	double sum = 0.0;
	int gaps = 0;
	for (int vent = 0; vent < 60; ++vent) {
		int const x = 40 + vent * 7;
		int const y = 210 - vent * 3;
		std::vector<int> const begins = Begins(x, y, rate, stretch * 30);
		for (size_t i = 1; i < begins.size(); ++i) {
			int const gap = begins[i] - begins[i - 1];
			shortest = std::min(shortest, gap);
			longest = std::max(longest, gap);
			sum += gap;
			gaps++;
		}
		for (int begin : begins) {
			for (int k = 0; k < GasVent::PUFF_FRAMES; ++k) {
				whole = whole && (begin + k >= stretch * 30 || GasVent::Since_Puff(begin + k, x, y, rate) == k);
			}
		}
		steady = steady && begins.size() >= 29 && begins.size() <= 31;
	}
	spaced = shortest >= stretch / 2 && longest <= stretch * 3 / 2;
	Check(spaced, "from one puff to the next 0.5 to 1.5 times the rate");
	Check(shortest < stretch * 3 / 4 && longest > stretch * 5 / 4, "... and the whole of that range is used");
	Check(sum / gaps > stretch * 0.98 && sum / gaps < stretch * 1.02, "... the rate on average");
	Check(whole, "a puff that has begun is counted on to its end");
	Check(steady, "every vent puffs");

	std::vector<int> const one = Begins(100, 100, rate, stretch * 12);
	std::vector<int> const two = Begins(101, 100, rate, stretch * 12);
	Check(one != two, "neighbours keep their own time");
	Check(one == Begins(100, 100, rate, stretch * 12), "the same frame and cell give the same answer");

	bool fits = true;
	int const least = GasVent::Sanitize({ 4, 0, 307, 30 }).Rate;
	for (int vent = 0; vent < 200; ++vent) {
		std::vector<int> const begins = Begins(vent, 3 * vent, least, least * GasVent::FRAMES_PER_SECOND * 6);
		for (size_t i = 1; i < begins.size(); ++i) {
			fits = fits && begins[i] - begins[i - 1] >= GasVent::PUFF_FRAMES;
		}
	}
	Check(fits, "at the lowest rate a puff is over before the next begins");
	int const late = 2147483000;
	Check(GasVent::Since_Puff(late, 255, 255, 3600) < 3600 * GasVent::FRAMES_PER_SECOND, "a match of years does not run over");
}


void Test_Hits(void)
{
	int hits = 0;
	int last = -1;
	bool second = true;
	for (int since = -5; since < 500; ++since) {
		if (GasVent::Is_Hit(since)) {
			second = second && (last < 0 || since - last == GasVent::FRAMES_PER_SECOND);
			last = since;
			hits++;
		}
	}
	Check(hits == 4 && second, "a puff hurts four times, a second apart");
	Check(!GasVent::Is_Hit(-1) && last < GasVent::PUFF_FRAMES, "... and never outside it");

	int const reach = 307;
	Check(GasVent::Is_In_Reach(0, 0, 0, reach) && GasVent::Is_In_Reach(307, 0, 0, reach) && !GasVent::Is_In_Reach(308, 0, 0, reach), "1.2 cells far");
	Check(!GasVent::Is_In_Reach(230, 230, 0, reach), "... as a circle, not a square");
	Check(!GasVent::Is_In_Reach(0, 0, 416, reach) && !GasVent::Is_In_Reach(0, 0, -104, reach), "not on a bridge, not a level below");
	Check(GasVent::Is_In_Reach(0, 0, 30, reach) && !GasVent::Is_In_Reach(0, 0, 200, reach), "not in the air");
	Check(!GasVent::Is_In_Reach(60000, 60000, 0, 5 * 256), "far corners of a map do not run over");
}


void Test_Who(void)
{
	GasVent::Breather soldier;
	soldier.IsInfantry = true;
	Check(GasVent::Is_Hurt(soldier), "a soldier");
	Check(!GasVent::Is_Hurt(GasVent::Breather()), "no vehicle, aircraft or structure");
	GasVent::Breather safe = soldier;
	safe.IsCyborg = true;
	Check(!GasVent::Is_Hurt(safe), "no cyborg");
	safe = soldier;
	safe.IsTiberiumSafe = true;
	Check(!GasVent::Is_Hurt(safe), "nobody Tiberium cannot hurt");
	safe = soldier;
	safe.IsAnimal = true;
	Check(!GasVent::Is_Hurt(safe), "no animal of the land");
}


void Test_Loss(void)
{
	GasVent::Settings s;
	Check(s.Damage == 0 && GasVent::Loss(125, 125, s) == 0, "off without a section, and Damage=0 takes nothing");
	s.Damage = 4;
	Check(GasVent::Loss(125, 125, s) == 4, "a hit takes Damage");
	Check(GasVent::Loss(40, 125, s) == 2 && GasVent::Loss(38, 125, s) == 0 && GasVent::Loss(5, 125, s) == 0, "down to 30 percent and no further");
	int strength = 125;
	for (int i = 0; i < 10000; ++i) {
		strength -= GasVent::Loss(strength, 125, s);
	}
	Check(strength == 38, "... however long he stands there");
	bool alive = true;
	for (int most = 1; most < 400; ++most) {
		for (int left = 1; left <= most; ++left) {
			GasVent::Settings hard = GasVent::Sanitize({ 100000, 45, 307, 0 });
			alive = alive && left - GasVent::Loss(left, most, hard) >= 1;
		}
	}
	Check(alive, "no puff kills, whatever the file says");
}

}


int main()
{
	Test_Moments();
	Test_Hits();
	Test_Who();
	Test_Loss();
	std::printf(Failures == 0 ? "gasvent: all checks passed\n" : "gasvent: %d checks failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
