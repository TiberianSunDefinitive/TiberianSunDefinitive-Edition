/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a harvester comes onto the pad of its refinery (harvdock.h), from everywhere about it and past all kinds of obstacles.

#include "harvdock.h"

#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <vector>


namespace {

using namespace HarvDock;
using BackOut::Bend;
using BackOut::Is_Step;
using BackOut::Off;
using BackOut::Opposite;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-110s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int const ROUTE = 24;
int const REACH = 12;
int const SIDE = 2 * REACH + 1;

// The ground about a pad. The refinery stands on it but for the pad and the column before it, four cells wide or three.
struct Ground
{
	bool Shut[SIDE][SIDE] = {};
	int Mouth = 0;

	explicit Ground(int width = 4) : Mouth(width - 3)
	{
		for (int y = -1; y <= 1; y++) {
			for (int x = -2; x < width - 2; x++) {
				Close({ x, y }, x != width - 3 && !(x == 0 && y == 0));
			}
		}
	}

	void Close(Spot at, bool shut = true) { Shut[at.Y + REACH][at.X + REACH] = shut; }
	bool Open(Spot at) const { return std::abs(at.X) <= REACH && std::abs(at.Y) <= REACH && !Shut[at.Y + REACH][at.X + REACH]; }
};

struct Harvester
{
	Ground const & On;
	Spot At;
	FacingType Hull;
	FacingType Path[ROUTE];
	int Forward = 0, Backed = 0, TurnedOut = 0, TurnedOnPad = 0, Starts = 0;
	bool Broke = false;

	Harvester(Ground const & on, Spot at, FacingType hull) : On(on), At(at), Hull(hull) { std::fill(std::begin(Path), std::end(Path), FACING_NONE); }

	bool Search(void)
	{
		std::fill(std::begin(Path), std::end(Path), FACING_NONE);
		int came[SIDE][SIDE];
		int cost[SIDE][SIDE];
		std::memset(came, -1, sizeof(came));
		std::fill(&cost[0][0], &cost[0][0] + SIDE * SIDE, 1 << 28);
		std::deque<Spot> open{ At };
		cost[At.Y + REACH][At.X + REACH] = 0;
		while (!open.empty()) {
			Spot const now = open.front();
			open.pop_front();
			for (int i = FACING_FIRST; i < FACING_COUNT; i++) {
				Spot const next = Next(now, static_cast<FacingType>(i));
				if (!On.Open(next)) {
					continue;
				}
				int const spent = cost[now.Y + REACH][now.X + REACH] + ((i & 1) ? SLANT : STRAIGHT);
				if (spent < cost[next.Y + REACH][next.X + REACH]) {
					cost[next.Y + REACH][next.X + REACH] = spent;
					came[next.Y + REACH][next.X + REACH] = i;
					open.push_back(next);
				}
			}
		}
		std::vector<FacingType> steps;
		for (Spot back; !(back == At);) {
			int const step = came[back.Y + REACH][back.X + REACH];
			if (step < 0) {
				return false;
			}
			steps.push_back(static_cast<FacingType>(step));
			back = Next(back, Opposite(static_cast<FacingType>(step)));
		}
		for (int i = 0; i < ROUTE && i < static_cast<int>(steps.size()); i++) {
			Path[i] = steps[steps.size() - 1 - i];
		}
		return true;
	}

	// One start of the driver, as DriveLocomotionClass::Start_Of_Move goes about it.
	void Start(void)
	{
		auto const open = [this](Spot from, FacingType step) { Spot const to = Next(from, step); return to == At || On.Open(to); };
		Starts++;
		Lay(Path, ROUTE, At, On.Mouth, Hull * 0x2000, open);
		bool const backs = Backs_From(At, On.Mouth, Hull * 0x2000, Path, ROUTE, open);
		FacingType const body = backs ? Opposite(Path[0]) : Path[0];
		if (Hull != body) {
			TurnedOut += backs ? Bend(Hull, body) : 0;
			Hull = body;
			return;
		}
		int const bend = Is_Step(Path[1]) ? Bend(Path[0], Path[1]) : 0;
		bool const curve = !backs && (bend == 1 || bend == 2) && !Backs_From(Next(At, Path[0]), On.Mouth, Path[0] * 0x2000, Path + 1, ROUTE - 1, open);
		int const steps = curve ? 2 : 1;
		for (int i = 0; i < steps; i++) {
			At = Next(At, Path[i]);
			Broke = Broke || !On.Open(At);
			Hull = backs ? Opposite(Path[i]) : Path[i];
		}
		(backs ? Backed : Forward) += steps;
		std::memmove(Path, Path + steps, (ROUTE - steps) * sizeof(Path[0]));
		std::fill(std::end(Path) - steps, std::end(Path), FACING_NONE);
	}

	bool Dock(void)
	{
		for (int i = 0; i < 80 && !(At == Spot{}); i++) {
			if (Path[0] == FACING_NONE && !Search()) {
				return false;
			}
			Start();
		}
		TurnedOnPad = Bend(Hull, FACING_E);
		return At == Spot{};
	}
};

void Scenes(void)
{
	Ground const plain;
	{
		Harvester it(plain, { 9, 0 }, FACING_W);
		Check(it.Dock() && it.Backed == 3 && it.TurnedOut == 4 && it.TurnedOnPad == 0, "straight toward the dock: it comes round three cells in front of the pad and backs in");
	}
	{
		Harvester it(plain, { 1, -8 }, FACING_S);
		Check(it.Dock() && it.Backed >= 2 && it.TurnedOut <= 1 && it.TurnedOnPad == 0, "from the north: it swings out past the dock and backs in, with next to no turning on the spot");
	}
	{
		Harvester it(plain, { 1, 8 }, FACING_N);
		Check(it.Dock() && it.Backed >= 2 && it.TurnedOut <= 1 && it.TurnedOnPad == 0, "from the south the same");
	}
	{
		Harvester it(plain, { 6, 0 }, FACING_E);
		Check(it.Dock() && it.Backed == 6 && it.TurnedOut == 0 && it.TurnedOnPad == 0, "its tail to the dock already: it backs all the way");
	}
	{
		Harvester it(plain, { 1, 0 }, FACING_W);
		Check(it.Dock() && it.Backed == 0 && it.TurnedOnPad == 4, "right before the pad: it drives on and turns there");
	}
	{
		Ground const small(3);
		Harvester it(small, { 0, -7 }, FACING_S);
		Check(it.Dock() && it.TurnedOnPad == 0 && !it.Broke, "a dock of three cells, the waste facility: it backs in there too");
	}

	Ground cliff;
	for (int y = -REACH; y <= REACH; y++) {
		cliff.Close({ 2, y });
	}
	{
		Harvester it(cliff, { 1, -8 }, FACING_S);
		Check(it.Dock() && it.Backed == 0 && !it.Broke, "a cliff right before the dock: as ever, onto the pad and round there");
	}
	Ground narrow;
	for (int x = 2; x <= REACH; x++) {
		narrow.Close({ x, -1 });
		narrow.Close({ x, 1 });
	}
	{
		Harvester it(narrow, { 9, 0 }, FACING_W);
		Check(it.Dock() && it.Backed == 0 && it.TurnedOnPad == 4 && !it.Broke, "a lane between two walls has no room to come round: as ever");
	}
	Ground one_side = Ground();
	for (int x = 2; x <= REACH; x++) {
		one_side.Close({ x, 1 });
	}
	{
		int side = 0;
		auto const open = [&](Spot from, FacingType step) { return one_side.Open(Next(from, step)); };
		Check(Has_Room({ 3, 0 }, FACING_W, open, side) && side == -1, "a wall along the south: it comes round to the north");
		Harvester it(one_side, { 9, 0 }, FACING_W);
		Check(it.Dock() && it.Backed == 3 && it.TurnedOnPad == 0, "and backs in");
	}
	Ground near;
	near.Close({ 4, 0 });
	{
		Harvester it(near, { 9, 0 }, FACING_W);
		Check(it.Dock() && !it.Broke && it.TurnedOnPad == 0, "something stands four cells before the pad: it comes round nearer or beside it");
	}
	{
		FacingType path[ROUTE];
		std::fill(std::begin(path), std::end(path), FACING_NONE);
		std::fill(path, path + 3, FACING_W);
		auto const blocked = [&](Spot from, FacingType step) { return !(Next(from, step) == Spot{ 1, 0 }); };
		Check(!Backs_From({ 3, 0 }, 1, FACING_W * 0x2000, path, ROUTE, blocked), "something in the way at the dock: it does not come round before it");
		Check(Backs_From({ 3, 0 }, 1, FACING_E * 0x2000, path, ROUTE, blocked), "one that has come round already waits for it with its tail first");
	}
}

void Everywhere(void)
{
	bool all = true, backed = true, bounded = true;
	int turns = 0, count = 0;
	for (int width : { 4, 3 }) {
		Ground const plain(width);
		for (int y = -REACH; y <= REACH; y++) {
			for (int x = -REACH; x <= REACH; x++) {
				for (int hull = FACING_FIRST; hull < FACING_COUNT; hull++) {
					Spot const at{ x, y };
					if (!plain.Open(at) || std::max(std::abs(x), std::abs(y)) < 5) {
						continue;
					}
					Harvester it(plain, at, static_cast<FacingType>(hull));
					all = all && it.Dock() && !it.Broke;
					backed = backed && it.TurnedOnPad == 0 && it.Backed >= plain.Mouth + NEAREST;
					bounded = bounded && it.Starts < 40;
					turns += it.TurnedOnPad;
					count++;
				}
			}
		}
	}
	Check(all, "from everywhere, whichever way it points, it gets onto the pad");
	Check(backed, "on open ground always with its tail first, from outside the building");
	Check(bounded && turns == 0, "and it never goes to and fro");
	std::printf("  %d ways\n", count);

	std::mt19937 random(20261230);
	bool same = true, whole = true;
	int docked = 0, tail_first = 0, shut = 0;
	for (int round = 0; round < 40000; round++) {
		Ground wild((round & 1) ? 4 : 3);
		int const share = random() % 45;
		for (int y = -REACH; y <= REACH; y++) {
			for (int x = -REACH; x <= REACH; x++) {
				Spot const at{ x, y };
				if (!(at == Spot{}) && static_cast<int>(random() % 100) < share) {
					wild.Close(at);
				}
			}
		}
		Spot const from{ static_cast<int>(random() % SIDE) - REACH, static_cast<int>(random() % SIDE) - REACH };
		if (!wild.Open(from) || from == Spot{}) {
			continue;
		}
		Harvester it(wild, from, static_cast<FacingType>(random() % 8));
		if (!it.Search()) {
			shut++;
			continue;
		}
		bool const there = it.Dock();
		same = same && there;
		whole = whole && !it.Broke;
		docked++;
		tail_first += it.Backed > 0;
	}
	Check(same, "among random obstacles it gets there whenever there is a way at all");
	Check(whole, "and never leads its route through one of them");
	std::printf("  %d docked, %d of them with the tail first, %d had no way\n", docked, tail_first, shut);
}

// Others come and go in front of the dock while it is on its way: it may wait or change its way, but it gets there.
void Traffic(void)
{
	std::mt19937 random(17);
	bool there = true;
	int most = 0;
	for (int round = 0; round < 5000; round++) {
		Ground on;
		Harvester it(on, { static_cast<int>(random() % 8) + 4, static_cast<int>(random() % 17) - 8 }, static_cast<FacingType>(random() % 8));
		int starts = 0;
		while (!(it.At == Spot{}) && starts < 200) {
			starts++;
			Ground now;
			for (int i = 0; i < 4; i++) {
				Spot const at{ static_cast<int>(random() % 5) + 1, static_cast<int>(random() % 5) - 2 };
				if (!(at == it.At) && now.Open(at)) {
					now.Close(at);
				}
			}
			on = now;
			if (it.Path[0] == FACING_NONE || !on.Open(Next(it.At, it.Path[0]))) {
				if (!it.Search()) {
					continue;
				}
			}
			it.Start();
		}
		there = there && it.At == Spot{};
		most = std::max(most, starts);
	}
	Check(there, "with others about in front of the dock it still gets in");
	std::printf("  %d starts at the most\n", most);
}

}	// namespace


int main(void)
{
	Scenes();
	Everywhere();
	Traffic();
	std::printf(Failures ? "%d FAILED\n" : "all passed\n", Failures);
	return Failures ? 1 : 0;
}
