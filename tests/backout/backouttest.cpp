/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a vehicle sets off on a route that begins behind it (backout.h), alone and in thousands of random mazes.

#include "backout.h"
#include "backtime.h"
#include "driveturn.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>


namespace {

using namespace BackOut;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-100s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int const ROUTE = 24;
int const DX[FACING_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 };
int const DY[FACING_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };

struct Place
{
	int X = 0, Y = 0;
	bool operator==(Place const & other) const { return X == other.X && Y == other.Y; }
};

Place Next(Place from, FacingType step)
{
	return Place{from.X + DX[step], from.Y + DY[step]};
}

struct World
{
	int Wide, High;
	std::vector<Ground> Cells;

	World(int wide, int high, Ground all) : Wide(wide), High(high), Cells(wide * high, all) {}

	explicit World(std::vector<char const *> rows) : Wide(0), High(static_cast<int>(rows.size()))
	{
		for (char const * row : rows) {
			Wide = 0;
			for (; row[Wide] != '\0'; Wide++) {
				Cells.push_back(row[Wide] == '#' ? Ground::SHUT : row[Wide] == '~' ? Ground::BUSY : Ground::FREE);
			}
		}
	}

	Ground At(Place at) const
	{
		return (at.X < 0 || at.Y < 0 || at.X >= Wide || at.Y >= High) ? Ground::SHUT : Cells[at.Y * Wide + at.X];
	}
};

struct Vehicle
{
	World const * On;
	Place At;
	Place Goal;
	FacingType Hull = FACING_N;
	FacingType Path[ROUTE];
	bool MayArrive = true;
	bool Backing = false;
	int Farthest = LONG_WAY;
	Pace const * Engine = nullptr;		// Without one no time is compared.

	int Spins = 0, Rounds = 0, Backed = 0, Driven = 0, Waits = 0;
	int Smallest = 0;			// Largest turn on the spot before it backed, 16 bit angle.
	bool Broke = false;

	Vehicle(World const & world, Place at, Place goal, FacingType hull) : On(&world), At(at), Goal(goal), Hull(hull)
	{
		std::fill(std::begin(Path), std::end(Path), FACING_NONE);
	}

	// Breadth first; like the game's own search it passes between two corners.
	bool Search(void)
	{
		std::fill(std::begin(Path), std::end(Path), FACING_NONE);
		std::vector<int> came(static_cast<size_t>(On->Wide) * static_cast<size_t>(On->High), -1);
		std::deque<Place> open{At};
		came[At.Y * On->Wide + At.X] = FACING_COUNT;
		while (!open.empty()) {
			Place const now = open.front();
			open.pop_front();
			if (now == Goal) {
				std::vector<FacingType> steps;
				for (Place back = now; !(back == At); ) {
					FacingType const step = static_cast<FacingType>(came[back.Y * On->Wide + back.X]);
					steps.push_back(step);
					back = Next(back, Opposite(step));
				}
				for (int i = 0; i < ROUTE && i < static_cast<int>(steps.size()); i++) {
					Path[i] = steps[steps.size() - 1 - i];
				}
				return true;
			}
			for (int turn : { 0, 2, 4, 6, 1, 3, 5, 7 }) {
				FacingType const step = static_cast<FacingType>(turn);
				Place const next = Next(now, step);
				if (On->At(next) != Ground::SHUT && came[next.Y * On->Wide + next.X] < 0) {
					came[next.Y * On->Wide + next.X] = step;
					open.push_back(next);
				}
			}
		}
		return false;
	}

	Ground Look(int along, FacingType side) const
	{
		Place at = At;
		for (int i = 0; i < along; i++) {
			at = Next(at, Path[i]);
		}
		return On->At(Next(at, side));
	}

	bool Has_Room(void) const
	{
		return BackOut::Has_Room(Hull * 0x2000, Path[0], false, [&](FacingType side) { return Look(0, side) != Ground::SHUT; });
	}

	Course Decide(void)
	{
		Place at = At;
		for (int i = 0; i < ROUTE && Is_Step(Path[i]); i++) {
			at = Next(at, Path[i]);
		}
		if (Backing && MayArrive && at == Goal && Is_Short_Way_Back(Hull * 0x2000, Path, ROUTE)) {
			return Course::BACK;		// As DriveLocomotionClass::Start_Of_Move has it.
		}
		return Choose(Hull * 0x2000, Path, ROUTE, MayArrive && at == Goal, Farthest,
			[&](int along, FacingType side) { return Look(along, side); }, [&] { return Has_Room(); },
			[&] { return Engine != nullptr && Is_Sooner_Back(*Engine, Hull * 0x2000, Path, Length(Path, ROUTE), false); });
	}

	void Enter(FacingType step)
	{
		At = Next(At, step);
		if (On->At(At) == Ground::SHUT) {
			Broke = true;
		}
	}

	// One start of the driver: a turn on the spot, or a cell or a curve of two.
	bool Go(void)
	{
		if (Path[0] == FACING_NONE && !Search()) {
			return false;
		}
		Course const course = Decide();
		if (!Is_Step(Path[0])) {
			return true;
		}
		if (course == Course::WAIT) {
			Waits++;
			return true;
		}
		bool const backs = course == Course::BACK;
		Backing = backs;
		FacingType const body = backs ? Opposite(Path[0]) : Path[0];
		if (Hull != body) {
			if (backs) {
				Smallest = std::max(Smallest, Off(Hull * 0x2000, body));
			} else if (course != Course::AHEAD) {
				(course == Course::ROUND ? Rounds : Spins)++;
			}
			Hull = body;
			return true;
		}
		int const bend = Is_Step(Path[1]) ? Bend(Path[0], Path[1]) : 0;
		int const steps = (bend == 1 || bend == 2) ? 2 : 1;
		FacingType const last = Path[steps - 1];
		for (int i = 0; i < steps; i++) {
			Enter(Path[i]);
		}
		std::memmove(Path, Path + steps, (ROUTE - steps) * sizeof(Path[0]));
		std::fill(std::end(Path) - steps, std::end(Path), FACING_NONE);
		Hull = backs ? Opposite(last) : last;
		(backs ? Backed : Driven) += steps;
		return true;
	}

	bool Drive(int most)
	{
		for (int i = 0; i < most && !(At == Goal && Path[0] == FACING_NONE); i++) {
			if (At == Goal) {
				std::fill(std::begin(Path), std::end(Path), FACING_NONE);
				break;
			}
			if (!Go()) {
				return false;
			}
		}
		return At == Goal;
	}
};


void Arithmetic(void)
{
	Check(Bend(FACING_N, FACING_S) == 4 && Bend(FACING_NW, FACING_NE) == 2 && Bend(FACING_E, FACING_NE) == 1 && Bend(FACING_W, FACING_W) == 0,
		"the bend between two directions is the short way round");
	Check(Off(0, FACING_S) == 0x8000 && Off(0x2000, FACING_S) == 0x6000 && Off(0xF000, FACING_N) == 0x1000 && Off(0x4000, FACING_SE) == 0x2000,
		"a step lies so far off a heading");

	FacingType path[6] = { FACING_S, FACING_S, FACING_SE, FACING_E, FACING_E, FACING_NONE };
	Put_Swing_In(path, 6, 1, FACING_W);
	Check(path[0] == FACING_S && path[1] == FACING_W && path[2] == FACING_E && path[3] == FACING_S && path[4] == FACING_SE && path[5] == FACING_E,
		"a swing goes in where it belongs, and the end drops out");
	Check(Swing_At(path, Length(path, 6)) == 1, "and is found again");
	Take_Swing_Out(path, 6, 1);
	Check(path[0] == FACING_S && path[1] == FACING_S && path[2] == FACING_SE && path[3] == FACING_E && path[4] == FACING_NONE && path[5] == FACING_NONE,
		"and comes out");

	FacingType on[4] = { FACING_S, FACING_W, FACING_E, FACING_S };
	Check(Backs_On(FACING_S, on, 4) && Backs_On(FACING_S, on + 1, 3) && !Backs_On(FACING_W, on + 2, 2),
		"it backs on to the end of the swing and changes gear there");
	FacingType away[5] = { FACING_N, FACING_N, FACING_NONE, FACING_NONE, FACING_NONE };
	Check(!Backs_On(FACING_S, away, 5), "a new order the other way ends the backing");
	Check(Stopping_Speed(200.0) == 1.0 && Stopping_Speed(0.0) == 0.0 && Stopping_Speed(24.0) == 0.5, "it brakes evenly to a stand");
}


void Scenes(void)
{
	World const plain(21, 21, Ground::FREE);
	{
		bool good = true;
		for (int hull = 0; hull < FACING_COUNT; hull++) {
			for (int far_off = 1; far_off <= 8; far_off++) {
				FacingType const back = Opposite(static_cast<FacingType>(hull));
				Vehicle tank(plain, {10, 10}, {10 + DX[back] * far_off, 10 + DY[back] * far_off}, static_cast<FacingType>(hull));
				good = good && tank.Drive(20) && tank.Hull == back && tank.Rounds == 1 && tank.Backed == 0;
			}
		}
		Check(good, "with no time to win it comes round in the open for every goal behind it, one cell away or eight");
	}
	{
		World wall(21, 21, Ground::FREE);
		for (int x = 0; x < 21; x++) {
			wall.Cells[9 * wall.Wide + x] = Ground::SHUT;
		}
		Vehicle tank(wall, {10, 10}, {10, 12}, FACING_N);
		Check(tank.Drive(20) && tank.Rounds == 1 && tank.Backed == 0, "its nose to a wall: it comes round beside it");
		wall.Cells[10 * wall.Wide + 9] = Ground::SHUT;
		tank = Vehicle(wall, {10, 10}, {10, 12}, FACING_N);
		Check(tank.Drive(20) && tank.Rounds == 1 && tank.Backed == 0, "one side shut as well: it takes the other");
		wall.Cells[10 * wall.Wide + 11] = Ground::BUSY;
		tank = Vehicle(wall, {10, 10}, {10, 12}, FACING_N);
		Check(tank.Drive(20) && tank.Rounds == 1 && tank.Backed == 0, "traffic beside it is no wall");
		wall.Cells[10 * wall.Wide + 11] = Ground::SHUT;
		tank = Vehicle(wall, {10, 10}, {10, 13}, FACING_N);
		Check(tank.Drive(20) && tank.Hull == FACING_N && tank.Spins + tank.Rounds == 0 && tank.Backed == 3,
			"both sides shut and three cells to go: it backs them all, also past the first free cell beside it");
	}
	{
		Vehicle tank(plain, {10, 10}, {10, 12}, FACING_N);
		tank.MayArrive = false;
		Check(tank.Drive(20) && tank.Rounds == 1 && tank.Backed == 0, "two cells back where it has to arrive forwards: it comes round");
	}
	{
		Vehicle tank(plain, {10, 10}, {16, 10}, FACING_N);
		Check(tank.Drive(20) && tank.Backed == 0 && tank.Rounds + tank.Spins == 0, "a route to its side is none of this");
	}

	World const pocket({
		"#########",
		"####.####",
		"#.......#",
		"#.......#",
		"#.......#",
		"#.......#",
		"#.......#",
		"#.......#",
		"#########" });
	{
		Vehicle tank(pocket, {4, 1}, {4, 7}, FACING_N);
		tank.Search();
		Check(tank.Decide() == Course::BACK && Swing_At(tank.Path, ROUTE) == 1 && tank.Path[0] == FACING_S, "boxed in: it backs out and swings beside the mouth");
		Check(tank.Drive(30) && tank.Spins + tank.Rounds == 0 && tank.Hull == FACING_S && tank.Backed == 2 && !tank.Broke, "and drives off forwards from there");
	}
	{
		Vehicle tank(pocket, {4, 1}, {7, 7}, FACING_NE);
		Check(tank.Drive(30) && tank.Spins + tank.Rounds == 0 && !tank.Broke && tank.Smallest <= 0x2000, "one that stands askew lines up first, an eighth of a circle");
	}
	{
		Vehicle tank(pocket, {4, 1}, {4, 7}, FACING_E);
		Check(tank.Drive(30) && tank.Backed == 0, "one that stands across its way out turns, for backing gains it nothing");
	}

	World const lane({
		"###########",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"#####..####",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"#####.#####",
		"###########" });
	{
		Vehicle tank(lane, {5, 1}, {5, 12}, FACING_N);
		Check(tank.Drive(40) && tank.Spins + tank.Rounds == 0 && tank.Hull == FACING_S && tank.Backed == 5 && !tank.Broke, "a long lane: it backs as far as the first cell beside it");
	}
	{
		Vehicle tank(lane, {5, 6}, {5, 12}, FACING_N);
		Check(tank.Drive(40) && tank.Spins == 0 && tank.Backed == 6 && tank.Hull == FACING_N, "a lane without one, and its goal in it: it backs all the way");
		tank = Vehicle(lane, {5, 6}, {5, 12}, FACING_N);
		tank.MayArrive = false;
		Check(tank.Drive(40) && tank.Spins == 1 && tank.Backed == 0, "it may not arrive backwards: only then it turns on the spot");
	}

	World busy({
		"#####",
		"##.##",
		"#~.~#",
		"##.##",
		"##.##",
		"##.##",
		"##.##",
		"##.##",
		"##.##",
		"##.##",
		"##.##",
		"#...#",
		"#####" });
	{
		Vehicle tank(busy, {2, 1}, {2, 11}, FACING_N);
		tank.Search();
		Check(tank.Decide() == Course::WAIT && Swing_At(tank.Path, ROUTE) < 0, "traffic in the only cell beside its way: it waits");
		busy.Cells[2 * busy.Wide + 1] = Ground::FREE;
		Check(tank.Decide() == Course::BACK && tank.Path[1] == FACING_W, "and goes when one is free");
		busy.Cells[2 * busy.Wide + 1] = Ground::SHUT;
		busy.Cells[2 * busy.Wide + 3] = Ground::FREE;
		Check(tank.Decide() == Course::BACK && tank.Path[1] == FACING_E, "that one was taken after all: it swings to the other side");
	}
	{
		Vehicle tank(lane, {5, 1}, {5, 12}, FACING_N);
		tank.Farthest = 3;
		tank.Search();
		Check(tank.Decide() == Course::ABOUT, "it plans no swing farther along than it is told");
	}
}


/*
 * Where the rule finds room to the shorter side, the picture (renderinterp.cpp, Is_Open_Ground) finds a curve that is no narrow one, for
 * every hull, every undercarriage and whatever else about it is shut.
 */
void Curves(void)
{
	double const HALF_WIDE = 88.0;		// As in Is_Open_Ground.
	double least = 1.0e9;
	int tried = 0;
	int none = 0;
	for (int shut = 0; shut < 256; shut++) {
		for (int hull = 0; hull < FACING_COUNT; hull++) {
			for (int turn : { -4, -3, 3, 4 }) {
				bool const right = turn > 0;
				for (auto const & gear : { DriveTurn::Gear{68.0, 0.0}, DriveTurn::Gear{80.0, 0.0}, DriveTurn::Gear{98.0, 0.0}, DriveTurn::Gear{105.6, 37.7} }) {
					bool const sweeps = gear.Axle > 0.0 && std::abs(turn) == 4;
					if (!Has_Room_On(static_cast<FacingType>(hull), right, sweeps, [&](FacingType side) { return (shut >> side & 1) == 0; })) {
						continue;
					}
					double const from = hull * DriveTurn::PI / 4.0;
					double const whole = turn * DriveTurn::PI / 4.0;
					double const widest = std::min(1.0, DriveTurn::FARTHEST_BESIDE / (gear.Radius * (1.0 - std::cos(whole))));
					double found = 0.0;
					for (double tight = widest; tight >= DriveTurn::TIGHTEST && found == 0.0; tight -= DriveTurn::TIGHTER) {
						bool open = true;
						for (int step = 1; step <= 4; step++) {
							double x, y;
							DriveTurn::Way_Round(gear, tight, from, whole * step / 4.0, 1.0, x, y);
							double const beside = std::hypot(x, y);
							for (double const out : { 1.0, 1.0 + HALF_WIDE / std::max(beside, 1.0) }) {
								int const dx = static_cast<int>(std::floor((x * out + 128.0) / 256.0));
								int const dy = static_cast<int>(std::floor((y * out + 128.0) / 256.0));
								for (int side = 0; side < FACING_COUNT; side++) {
									open = open && !(DX[side] == dx && DY[side] == dy && (shut >> side & 1) != 0);
								}
								open = open && std::abs(dx) <= 1 && std::abs(dy) <= 1;
							}
						}
						if (open) {
							found = tight * gear.Radius;
						}
					}
					tried++;
					none += (found == 0.0) ? 1 : 0;
					least = std::min(least, found);
				}
			}
		}
	}
	std::printf("%d curves, the narrowest of a radius of %.0f leptons\n", tried, least);
	Check(tried > 1000 && none == 0 && least >= 40.0, "with room on the side it turns to it is drawn in a curve, and not in a narrow one");

	auto const all = [](FacingType) { return true; };
	Check(Has_Room(0, FACING_S, false, all) && Has_Room(0x2000, FACING_SW, true, all), "in the open there is room");
	auto const but = [](int side) { return [side](FacingType at) { return at != side; }; };
	Check(Has_Room(0, FACING_S, false, but(FACING_W)) && Has_Room(0, FACING_S, true, but(FACING_E)) && Has_Room(0, FACING_S, false, but(FACING_N)), "one shut cell is no obstacle to half a turn");
	Check(!Has_Room(0, FACING_SW, false, [](FacingType at) { return at == FACING_E; }) && Has_Room(0, FACING_SW, false, but(FACING_W)) && Has_Room(0, FACING_SW, false, [](FacingType at) { return at == FACING_W; }),
		"the longer way counts in the open only");
}


// The vehicles of the game as its rules have them.
Pace Engine_Of(int speed, int rate, double weight, bool accelerates, bool dynamics, bool car = false)
{
	Pace pace;
	pace.Full = speed * 256 / 100;
	pace.Reverse = 0.75;
	pace.TurnRate = rate;
	pace.Accelerates = accelerates;
	pace.Acceleration = 0.03;
	pace.Deceleration = 0.002;
	pace.Slowdown = 500;
	pace.Dynamics = dynamics;
	pace.Weight = static_cast<int>(weight * VehicleDynamics::Q8);
	pace.Car = car;
	if (car) {
		pace.Chassis = weight >= 2.2 ? VehicleDynamics::ChassisKind::HeavyWheeled : VehicleDynamics::ChassisKind::LightWheeled;
	}
	return pace;
}


void Times(void)
{
	Check(Turn_Ticks(5, 0x8000) == 25 && Turn_Ticks(5, -0x8000) == 25 && Turn_Ticks(2, 0x8000) == 64 && Turn_Ticks(0, 0x8000) == 0, "a turn takes the ticks FacingClass gives it");

	Pace const steady = Engine_Of(5, 4, 3.5, false, true);
	FacingType const back[LONG_WAY] = { FACING_S, FACING_S, FACING_S, FACING_S, FACING_S, FACING_S, FACING_S, FACING_S };
	Check(Way_Ticks(steady, Way_Units(back, 1), false, 0.0) == 14 && Way_Ticks(steady, Way_Units(back, 1), true, 0.0) == 19, "a cell takes 163 speed units, at 12 a tick and 9 in reverse");
	int one = 0, round = 0;
	Check(Is_Sooner_Back(steady, 0, back, 1, false, &one, &round) && one == 19 && round == 46, "the Disruptor, slow to turn and at once under way: 19 ticks against 46, it backs one cell");
	Check(!Is_Sooner_Back(steady, 0, back, 2, false, &one, &round) && one == 37 && round == 60, "two cells, 37 ticks against 60, are not clearly sooner");
	Pace crate = steady;
	crate.Full = steady.Full * 17 / 10;
	Check(Is_Sooner_Back(crate, 0, back, 1, false) && !Is_Sooner_Back(crate, 0, back, 2, false, &one, &round) && one * SOONER_ROUND <= round * SOONER_BACK,
		"with a speed crate two cells would be clearly sooner as well, and it still backs one only");
	Pace driving = steady;
	driving.Now = 1.0;
	Is_Sooner_Back(driving, 0, back, 1, false, &one, nullptr);
	Check(one == 24, "one that is driving loses the time it needs to stop");
	Pace heavy = Engine_Of(6, 5, 3.5, true, true);
	int standing = 0, rolling = 0;
	Is_Sooner_Back(heavy, 0, back, 2, false, nullptr, &standing);
	heavy.Now = 1.0;
	Is_Sooner_Back(heavy, 0, back, 2, false, nullptr, &rolling);
	Check(rolling < standing, "and rolls on after it has come round");
	Check(!Is_Sooner_Back(steady, 0, back, 0, false), "without a way there is nothing to compare");

	// Speed, ROT, Weight, Accelerates, car. The third is the elite Disruptor.
	struct { int Speed, Rate; double Weight; bool Accelerates, Car; } const all[] = {
		{ 6, 5, 3.5, true, false }, { 5, 4, 3.5, false, false }, { 6, 4, 3.5, false, false }, { 5, 5, 1.0, true, false }, { 8, 5, 1.0, true, false }, { 5, 2, 3.5, true, false }, { 7, 5, 3.5, true, false },
		{ 4, 5, 3.5, true, false }, { 3, 5, 3.5, true, false }, { 10, 8, 1.0, true, true }, { 4, 5, 2.0, true, true }, { 8, 5, 3.9, true, true }, { 8, 5, 1.0, true, true } };
	int hops = 0, farther = 0, slow = 0;
	for (int percent : { 100, 130, 170, 221 }) {		// As it is, with a rank, with a speed crate, with both.
		for (auto const & one_of : all) {
			for (bool dynamics : { false, true }) {
				for (int hull = 0; hull < FACING_COUNT; hull++) {
					for (int now = 0; now <= 4; now++) {
						Pace pace = Engine_Of(one_of.Speed, one_of.Rate, one_of.Weight, one_of.Accelerates, dynamics, one_of.Car);
						pace.Full = pace.Full * percent / 100;
						pace.Now = now / 4.0;
						FacingType path[LONG_WAY];
						std::fill(std::begin(path), std::end(path), Opposite(static_cast<FacingType>(hull)));
						for (int cells = 1; cells <= LONG_WAY; cells++) {
							int b = 0, r = 0;
							if (Is_Sooner_Back(pace, hull * 0x2000, path, cells, one_of.Car && (hull & 1) == 0, &b, &r)) {
								(cells == 1 ? hops : farther)++;
							}
							slow += (b >= MOST_TICKS || r >= MOST_TICKS || b <= 0 || r <= 0) ? 1 : 0;
						}
					}
				}
			}
		}
	}
	std::printf("%d single cells backed in the open, %d longer ways\n", hops, farther);
	Check(hops > 0 && farther == 0 && slow == 0, "in the open no vehicle of the game backs farther than one cell, however fast rank and crate make it");

	World const plain(21, 21, Ground::FREE);
	bool good = true;
	for (int hull = 0; hull < FACING_COUNT; hull++) {
		for (int far_off = 1; far_off <= 8; far_off++) {
			FacingType const behind = Opposite(static_cast<FacingType>(hull));
			Vehicle tank(plain, {10, 10}, {10 + DX[behind] * far_off, 10 + DY[behind] * far_off}, static_cast<FacingType>(hull));
			tank.Engine = &steady;
			good = good && tank.Drive(20) && tank.Backed == (far_off == 1 ? 1 : 0) && tank.Rounds == (far_off == 1 ? 0 : 1);
		}
	}
	Check(good, "the Disruptor backs one cell and comes round for every other goal behind it");
	Vehicle tank(plain, {10, 10}, {10, 11}, FACING_N);
	tank.Engine = &steady;
	tank.MayArrive = false;
	Check(tank.Drive(20) && tank.Backed == 0 && tank.Rounds == 1, "not where it has to arrive forwards");
}


unsigned Seed = 12345;

int Dice(int sides)
{
	Seed = Seed * 1103515245u + 12345u;
	return static_cast<int>((Seed >> 16) % static_cast<unsigned>(sides));
}


void Mazes(void)
{
	int runs = 0, lost = 0, broke = 0, long_way = 0, turned_far = 0, needless = 0, spins = 0, backed = 0;
	for (int round = 0; round < 40000; round++) {
		World world(14, 14, Ground::FREE);
		int const rocks = 10 + Dice(50);
		for (Ground & cell : world.Cells) {
			if (Dice(100) < rocks) {
				cell = Ground::SHUT;
			}
		}
		Place const at{Dice(14), Dice(14)};
		Place const goal{Dice(14), Dice(14)};
		world.Cells[at.Y * world.Wide + at.X] = Ground::FREE;
		world.Cells[goal.Y * world.Wide + goal.X] = Ground::FREE;
		Vehicle tank(world, at, goal, static_cast<FacingType>(Dice(8)));
		tank.MayArrive = Dice(2) != 0;
		if (at == goal || !tank.Search()) {
			continue;
		}
		int const shortest = Length(tank.Path, ROUTE);
		if (shortest == ROUTE) {
			continue;
		}
		runs++;

		// It turns on the spot only if no cell beside the smooth part of its way would do.
		FacingType const hull = tank.Hull;
		Course const first = tank.Decide();
		if (first == Course::ABOUT) {
			Vehicle look(world, at, goal, hull);
			look.Search();
			for (int along = 1; along <= LONG_WAY && along < shortest && Is_Smooth(look.Path, along, SMOOTH); along++) {
				for (int side = 0; side < FACING_COUNT; side++) {
					FacingType const way = static_cast<FacingType>(side);
					if (Bend(look.Path[along - 1], way) <= SMOOTH && Bend(Opposite(way), look.Path[along]) <= SMOOTH && look.Look(along, way) == Ground::FREE) {
						needless++;
					}
				}
			}
		}

		lost += tank.Drive(200) ? 0 : 1;
		broke += tank.Broke ? 1 : 0;
		turned_far += tank.Smallest > 0x2000 ? 1 : 0;
		long_way += (tank.Backed + tank.Driven > shortest + 2) ? 1 : 0;
		spins += tank.Spins;
		backed += tank.Backed;
	}
	std::printf("%d mazes: %d turns on the spot, %d cells backed\n", runs, spins, backed);
	Check(runs > 10000 && backed > 1000, "there was something to try");
	Check(lost == 0, "every one arrives");
	Check(broke == 0, "none enters a cell that is shut");
	Check(long_way == 0, "a swing costs two cells and no more");
	Check(turned_far == 0, "none turns more than an eighth of a circle to back off");
	Check(needless == 0, "none turns on the spot that could have backed out");
}

}


int main(void)
{
	Arithmetic();
	Scenes();
	Curves();
	Times();
	Mazes();
	std::printf("%d failed\n", Failures);
	return Failures != 0;
}
