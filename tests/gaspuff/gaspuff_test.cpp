/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The gas from the mouths of Tiberium growth (gaspuff.h): the turns of a colony, its mouths, the life of a puff and the lines of mouths.txt.

#include "gaspuff.h"

#include <cstdio>
#include <cstdlib>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::vector<GasPuff::Turn> Turns(uint32_t key, float haste, double from, double to)
{
	std::vector<GasPuff::Turn> turns;
	GasPuff::Turn turn = GasPuff::Turn_Before(key, to, haste);
	for (int back = 1; turn.Start >= from; ++back) {
		turns.insert(turns.begin(), turn);
		turn = GasPuff::Turn_Before(key, to, haste, back);
	}
	return(turns);
}


void Test_Turns(void)
{
	double shortest = 1.0e9;
	double longest = 0.0;
	double sum = 0.0;
	int gaps = 0;
	int asleep = 0;
	int turns_all = 0;
	int naps = 0;
	bool uneven = true;
	for (int colony = 0; colony < 300; ++colony) {
		uint32_t const key = GasPuff::Colony_Key(30 + colony * 3, 190 - colony, colony % 5);
		std::vector<GasPuff::Turn> const turns = Turns(key, 1.0f, 100.0, 4000.0);
		double least = 1.0e9;
		double most = 0.0;
		for (size_t i = 0; i < turns.size(); ++i) {
			turns_all++;
			asleep += turns[i].IsAwake ? 0 : 1;
			if (i > 0) {
				double const gap = turns[i].Start - turns[i - 1].Start;
				least = std::min(least, gap);
				most = std::max(most, gap);
				sum += gap;
				gaps++;
				naps += (!turns[i].IsAwake && turns[i - 1].IsAwake) ? 1 : 0;
			}
		}
		uneven = uneven && most - least > 12.0;
		shortest = std::min(shortest, least);
		longest = std::max(longest, most);
	}
	Check(shortest >= 15.0 && longest <= 60.0, "15 to 60 seconds from turn to turn");
	Check(shortest < 18.0 && longest > 55.0, "... and the whole of that range is used");
	Check(sum / gaps > 33.0 && sum / gaps < 37.0, "35 seconds on average");
	Check(uneven, "no colony keeps a beat");
	double const share = double(asleep) / turns_all;
	Check(share > 0.17 && share < 0.27 && naps > 300, "a fifth of the turns falls into a sleep");

	uint32_t const key = GasPuff::Colony_Key(101, 76, 0);
	bool same = true;
	int64_t last = 0;
	bool orderly = true;
	for (double clock = 50.0; clock < 900.0; clock += 0.05) {
		GasPuff::Turn const turn = GasPuff::Turn_Before(key, clock, 1.0f);
		GasPuff::Turn const again = GasPuff::Turn_Before(key, turn.Start + 0.001, 1.0f);
		same = same && again.Number == turn.Number && again.Start == turn.Start && again.IsAwake == turn.IsAwake && turn.Start <= clock;
		orderly = orderly && (last == 0 || turn.Number == last || turn.Number == last + 1);
		last = turn.Number;
	}
	Check(same, "a turn is the same whenever it is asked for");
	Check(orderly, "no turn is left out");

	auto const count = [](unsigned conditions) {
		size_t n = 0;
		for (int colony = 0; colony < 200; ++colony) {
			n += Turns(GasPuff::Colony_Key(colony, 50, 0), GasPuff::Haste(conditions), 0.0, 3000.0).size();
		}
		return(double(n));
	};
	double const day = count(0);
	Check(std::fabs(count(GasPuff::CONDITION_NIGHT) / day - 1.6) < 0.05, "1.6 times as often at night");
	Check(std::fabs(count(GasPuff::CONDITION_TIBERIUM) / day - 1.5) < 0.05, "1.5 times near Tiberium");
	Check(std::fabs(count(GasPuff::CONDITION_ION_STORM) / day - 2.0) < 0.06, "twice in an ion storm");
	Check(std::fabs(count(GasPuff::CONDITION_HEAVY_RAIN) / day - 0.6) < 0.03, "0.6 times in heavy rain");
	Check(std::fabs(GasPuff::Haste(GasPuff::CONDITION_NIGHT | GasPuff::CONDITION_TIBERIUM) - 2.4f) < 1.0e-5f, "both together multiply");
}


void Test_Mouths(void)
{
	int counts[5] = {};
	bool delays = true;
	bool few = true;
	for (int i = 0; i < 20000; ++i) {
		uint32_t const turn = GasPuff::Turn_Key(GasPuff::Colony_Key(i, 7, 1), i / 3);
		int const n = GasPuff::Mouths_Of_Turn(turn, 9);
		counts[std::clamp(n, 0, 4)]++;
		few = few && n >= 1 && n <= 4 && GasPuff::Mouths_Of_Turn(turn, 2) <= 2 && GasPuff::Mouths_Of_Turn(turn, 1) == 1;
		for (int k = 1; k < 4; ++k) {
			float const step = GasPuff::Delay(turn, k) - GasPuff::Delay(turn, k - 1);
			delays = delays && step >= 0.299f && step <= 1.201f;
		}
	}
	Check(few && counts[1] > 0 && counts[2] > 0 && counts[3] > 0 && counts[4] > 0, "one to four mouths, never more than there are");
	Check(counts[1] + counts[2] > counts[3] + counts[4], "mostly one or two");
	Check(delays, "the next one 0.3 to 1.2 seconds later");

	std::vector<GasPuff::Source> mouths(5);
	float const radii[5] = { 0.5f, 1.3f, 0.9f, 1.1f, 2.0f };
	for (int i = 0; i < 5; ++i) {
		mouths[size_t(i)].Radius = radii[i];
		mouths[size_t(i)].X = float(i);
	}
	GasPuff::Settle(mouths);
	Check(mouths.size() == 3 && mouths[0].Radius == 2.0f && mouths[1].Radius == 1.3f && mouths[2].Radius == 1.1f, "the biggest first, the small ones only glow");
	mouths.assign(4, GasPuff::Source());
	for (int i = 0; i < 4; ++i) {
		mouths[size_t(i)].Radius = 0.45f;
		mouths[size_t(i)].X = float(i);
		mouths[size_t(i)].Z = 2.0f;
		mouths[size_t(i)].WayX = (i < 2) ? 1.0f : 0.0f;
		mouths[size_t(i)].WayY = (i < 2) ? 0.0f : -1.0f;
	}
	GasPuff::Settle(mouths);
	Check(mouths.size() == 1 && std::fabs(mouths[0].X - 1.5f) < 1.0e-5f && std::fabs(mouths[0].Z - 2.0f) < 1.0e-5f, "a colony of tiny mouths gives one breath from its middle");
	Check(mouths[0].Thick < 1.0f && mouths[0].Radius > 0.45f && std::fabs(mouths[0].WayX - 0.7071f) < 1.0e-3f && std::fabs(mouths[0].WayY + 0.7071f) < 1.0e-3f, "... a thin one, their common way");
	mouths.clear();
	GasPuff::Settle(mouths);
	Check(mouths.empty(), "no mouths, no gas");
}


void Test_Life(void)
{
	float const radius = 1.2f;
	bool life = true;
	bool width = true;
	bool thick = true;
	bool light = true;
	bool quick = true;
	bool rises = true;
	bool smooth = true;
	bool frames = true;
	for (int i = 0; i < 4000; ++i) {
		GasPuff::Puff const p = GasPuff::Puff_Of(GasPuff::Mix(uint32_t(i)), i % 4, radius);
		life = life && p.Life >= 3.0f && p.Life <= 5.0f;
		GasPuff::Pose const first = GasPuff::Pose_Of(p, radius, 0.0f, 0.6f, -0.8f, 1.0f, 0.0f);
		GasPuff::Pose const last = GasPuff::Pose_Of(p, radius, p.Life * 0.9999f, 0.6f, -0.8f, 1.0f, 0.0f);
		width = width && std::fabs(first.Radius - radius) < 1.0e-4f && last.Radius >= radius * 5.99f && last.Radius <= radius * 9.01f;
		auto const glow = [&](float age) { return(GasPuff::Pose_Of(p, radius, age, 0.6f, -0.8f, 1.0f, 0.0f).Glow); };
		light = light && glow(0.1f) > 0.95f && glow(1.0f) > 0.7f && glow(GasPuffLook::GLOW_SECONDS) == GasPuffLook::EMBER && glow(2.9f) == GasPuffLook::EMBER;
		GasPuff::Pose const soon = GasPuff::Pose_Of(p, radius, 0.3f, 0.6f, -0.8f, 0.0f, 0.0f);
		GasPuff::Pose const then = GasPuff::Pose_Of(p, radius, 0.6f, 0.6f, -0.8f, 0.0f, 0.0f);
		quick = quick && std::hypot(soon.X, soon.Y) > 2.0f * std::hypot(then.X - soon.X, then.Y - soon.Y);
		GasPuff::Pose const late = GasPuff::Pose_Of(p, radius, 2.9f, 0.6f, -0.8f, 1.0f, 0.0f);
		rises = rises && late.Y < soon.Y - 1.0f && late.X > soon.X + 1.0f;
		GasPuff::Pose before = first;
		for (float age = 0.0f; age < p.Life; age += 0.02f) {
			GasPuff::Pose const now = GasPuff::Pose_Of(p, radius, age, 0.6f, -0.8f, 1.0f, 0.0f);
			thick = thick && now.Thick >= 0.0f && now.Thick <= 1.0f && now.Torn >= 0.0f && now.Torn <= 1.0f && now.Motes >= 0.0f && now.Motes <= 1.0f && now.Body >= now.Thick && now.Body <= 1.0f;
			smooth = smooth && std::hypot(now.X - before.X, now.Y - before.Y) < 1.6f && std::fabs(now.Thick - before.Thick) < 0.30f && std::fabs(now.Body - before.Body) < 0.30f;
			frames = frames && now.Frame >= before.Frame && now.Frame <= 1.0f;
			before = now;
		}
		thick = thick && first.Thick == 0.0f && last.Thick < 0.01f && first.Body == 0.0f && last.Body < 0.01f;
		frames = frames && first.Frame == 0.0f && last.Frame == 1.0f;
	}
	Check(frames, "its rendered frames run forward from the first to the last");
	Check(life, "a puff lasts 3 to 5 seconds");
	Check(width, "from the width of its mouth to 6 to 9 times of it");
	Check(quick, "fast for 0.3 seconds, then it hangs");
	Check(rises, "... rises and goes with the wind");
	Check(thick, "it comes out of nothing and thins out to nothing");
	Check(smooth, "it does not jump");
	Check(light, "its mouth lights it for a second and a half, then it keeps an ember");
	GasPuff::Puff const p = GasPuff::Puff_Of(1u, 0, radius);
	Check(GasPuff::Pose_Of(p, radius, -0.1f, 0.0f, -1.0f, 1.0f, 0.0f).Thick == 0.0f && GasPuff::Pose_Of(p, radius, 5.0f, 0.0f, -1.0f, 1.0f, 0.0f).Thick == 0.0f, "nothing before and after");
	Check(GasPuffLook::LONGEST >= 3.0 * 1.2 + 5.0, "the last puff of a turn is over within LONGEST");

	bool thin = GasPuff::Share(0.0f) == 1.0f;
	for (int n = 2; n <= 4; ++n) {
		float through = 1.0f;
		for (int i = 0; i < n; ++i) {
			through *= 1.0f - GasPuffLook::THICK * GasPuff::Share(float(n - 1));
		}
		thin = thin && 1.0f - through < 0.5f && GasPuff::Share(float(n - 1)) < GasPuff::Share(float(n - 2));
	}
	Check(thin, "all puffs of a turn in one place hide less than half of what is behind them");
	Check(GasPuff::Overlap(0.0f, 9.0f, 9.0f) == 1.0f && GasPuff::Overlap(0.0f, 9.0f, 16.0f) == 1.0f && GasPuff::Overlap(18.0f, 9.0f, 9.0f) == 0.0f && GasPuff::Overlap(40.0f, 9.0f, 9.0f) == 0.0f,
		"puffs in one place lie over one another, those apart do not");
	Check(GasPuff::Overlap(0.0f, 16.0f, 2.0f) < 0.02f && GasPuff::Overlap(9.0f, 9.0f, 9.0f) > 0.3f && GasPuff::Overlap(9.0f, 9.0f, 9.0f) < 0.7f, "a small one hardly changes a large one it lies over");

	bool small = true;
	for (uint32_t i = 0; i < 200; ++i) {
		small = small && 3.8f * GasPuff::Puff_Of(GasPuff::Mix(i), 0, 3.8f).Swell <= GasPuffLook::WIDEST + 0.001f && 1.2f * GasPuff::Puff_Of(GasPuff::Mix(i), 0, 1.2f).Swell >= 1.2f * 6.0f;
	}
	Check(small && 1.6f * GasPuff::Vent_Puff_Of(77u, 1.6f).Swell > 1.4f * GasPuffLook::WIDEST, "even a wide mouth lets off less than a vent that hurts");

	GasPuff::Puff const vent = GasPuff::Vent_Puff_Of(77u, 1.6f);
	Check(vent.Life >= 4.0f && vent.Life <= 5.0f && vent.Swell >= 2.0f * 6.0f, "a vent's puff is twice as large and lasts as long as it hurts");
}


void Test_Lines(void)
{
	std::string name;
	GasPuff::Mouth m;
	Check(GasPuff::Read_Line("CLIFF06~2d 2 1.108 0.243 2.618 0.68 -0.86 -0.51 0.40 0 7", name, m) == GasPuff::LINE_MOUTH && name == "CLIFF06~2D", "a line as the art lane writes it");
	Check(m.Slot == 2 && std::fabs(m.X - 1.108f) < 1.0e-5f && std::fabs(m.Height - 2.618f) < 1.0e-5f && m.Colony == 7 && std::fabs(m.WayX * m.WayX + m.WayY * m.WayY - 1.0f) < 1.0e-5f, "... with all its values");
	Check(GasPuff::Read_Line("; a comment", name, m) == GasPuff::LINE_NOTHING && GasPuff::Read_Line("", name, m) == GasPuff::LINE_NOTHING && GasPuff::Read_Line(" \t\r", name, m) == GasPuff::LINE_NOTHING, "comments and empty lines");
	Check(GasPuff::Read_Line("PVENT01 0 0 0 0.4 1.6 0 0 1 0 0 ; the vent\r", name, m) == GasPuff::LINE_MOUTH && m.WayY == -1.0f, "a comment behind a line, no way of its own: up");
	char const * const bad[] = {
		"CLIFF06 2 1.1 0.2 2.6 0.68 -0.8 -0.5 0.4 0",				// one value short
		"CLIFF06 2 1.1 0.2 2.6 0.68 -0.8 -0.5 0.4 0 0 0",			// one too many
		"CLIFF06 2 1.1 0.2 2.6 zero -0.8 -0.5 0.4 0 0",
		"CLIFF06 2 1.1 0.2 2.6 nan -0.8 -0.5 0.4 0 0",
		"CLIFF06 2 1.1 0.2 2.6 1e9 -0.8 -0.5 0.4 0 0",
		"CLIFF06 -1 1.1 0.2 2.6 0.6 -0.8 -0.5 0.4 0 0",
		"CLIFF06 2 99 0.2 2.6 0.6 -0.8 -0.5 0.4 0 0",
		"CLIFF06 2 1.1 0.2 2.6 0.6 -0.8 -0.5 0.4 3 0",
		"CLIFF06 2 1.1 0.2 2.6 0.6 -0.8 -0.5 0.4 0 4000",
		"ANAMETHATISMUCHTOOLONGFORAPICTURE 2 1.1 0.2 2.6 0.6 -0.8 -0.5 0.4 0 0",
	};
	bool refused = true;
	for (char const * line : bad) {
		refused = refused && GasPuff::Read_Line(line, name, m) == GasPuff::LINE_BAD;
	}
	Check(refused, "bad lines are told apart");
}

}


int main()
{
	Test_Turns();
	Test_Mouths();
	Test_Life();
	Test_Lines();
	std::printf(Failures == 0 ? "gaspuff: all checks passed\n" : "gaspuff: %d checks failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
