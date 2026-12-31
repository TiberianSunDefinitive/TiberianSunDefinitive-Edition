/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a vehicle is drawn on its way over the cells.

#include "evenway.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <utility>
#include <vector>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-90s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


double const PI = 3.14159265358979323846;
double const PIXEL = 256.0 / 33.9411255;		// Leptons.
double const UNSEEN = PIXEL / 3.0;
int const SLOWEST = 5;							// What the vehicles of the game drive in a tick,
int const QUICKEST = 25;
int const HOVERS = 20;							// and the quickest hovercraft,
int const TRUDGES = 7;							// the slowest machine on legs
int const STRIDES = 17;							// and the quickest.


// Straight on over a cell in steps of so many leptons, with what is left at the end.
EvenWay::Table Straight(int to_x, int to_y, int step, int faces)
{
	EvenWay::Table table;
	for (int left = 256 - step; left > 0; left -= step) {
		table.Step_To(-to_x * left, -to_y * left, faces);
	}
	return(table);
}


// A quarter of a circle to the right, from north to east or with other headings.
EvenWay::Table Curve(int faces = 0)
{
	EvenWay::Table table;
	for (double along = 11.0; along < 0.5 * PI * 256.0; along += 11.0) {
		double const turned = along / 256.0;
		table.Step_To(static_cast<int>(std::lround(-256.0 * std::cos(turned))), static_cast<int>(std::lround(256.0 - 256.0 * std::sin(turned))),
			(faces + static_cast<int>(std::lround(turned * 128.0 / PI))) & 255);
	}
	return(table);
}


struct Moment
{
	double X, Y, Faces;						// The simulation's,
	double DrawnX, DrawnY, DrawnFaces;		// and the picture's.
	int Drove;
};


// How far it came from the tick before to this one.
double Way(std::vector<Moment> const & ticks, size_t tick, bool drawn)
{
	Moment const & a = ticks[tick - 1];
	Moment const & b = ticks[tick];
	return(drawn ? std::hypot(b.DrawnX - a.DrawnX, b.DrawnY - a.DrawnY) : std::hypot(b.X - a.X, b.Y - a.Y));
}


// How much farther or less far than on the average it goes in the worst tick, for what it drives; without the first and the last.
double Worst(std::vector<Moment> const & ticks, bool drawn)
{
	double way = 0.0;
	double drove = 0.0;
	for (size_t tick = 2; tick + 1 < ticks.size(); tick++) {
		way += Way(ticks, tick, drawn);
		drove += ticks[tick].Drove;
	}
	double worst = 0.0;
	for (size_t tick = 2; tick + 1 < ticks.size(); tick++) {
		worst = std::max(worst, std::fabs(Way(ticks, tick, drawn) - ticks[tick].Drove * way / drove));
	}
	return(worst);
}


// How far from its place it is drawn at the most.
double Farthest(std::vector<Moment> const & ticks)
{
	double farthest = 0.0;
	for (Moment const & at : ticks) {
		farthest = std::max(farthest, std::hypot(at.DrawnX - at.X, at.DrawnY - at.Y));
	}
	return(farthest);
}


// The simulation's part (DriveLocomotionClass::While_Moving): it drives one table after the other in whole steps.
struct Vehicle
{
	std::vector<EvenWay::Table const *> Route;
	std::vector<Moment> Ticks;
	EvenWay::Drive Drawn;
	EvenWay::Table const * On = nullptr;
	int EndX = 0, EndY = 0;
	int Step = 0;
	int Part = 0;
	int X = 0, Y = 0;
	int Faces = 0;
	int Knocked = 0;		// Something else has turned the hull so far.
	bool Turns;				// Where its route ends it is turned on the spot to go on.

	explicit Vehicle(std::vector<EvenWay::Table const *> route, bool turns = false) : Route(std::move(route)), Turns(turns)
	{
		Take_Next(0);
		Faces = On->Faces[0];
		Ticks.push_back(Moment{ 0.0, 0.0, double(Faces), 0.0, 0.0, double(Faces), 0 });
	}

	void Take_Next(int step)
	{
		On = Route.empty() ? nullptr : Route.front();
		if (On != nullptr) {
			Route.erase(Route.begin());
			Step = step;
			EndX = X - On->X[step];
			EndY = Y - On->Y[step];
		}
	}

	void Drive(int speed)
	{
		int units = Part + speed;
		while (On != nullptr && units > 7) {
			units -= 7;
			if (Step < On->Steps) {
				Step++;
				X = EndX + On->X[Step];
				Y = EndY + On->Y[Step];
				Faces = On->Faces[Step];
				if (Step == On->Leaves && !Route.empty()) {
					Take_Next(Route.front()->Enters);
				}
			} else {
				units += static_cast<int>((1.0 - (std::abs(EndX - X) + std::abs(EndY - Y)) / 11.0) * 7.0);
				X = EndX;
				Y = EndY;
				Take_Next(0);
			}
		}
		Part = units;
		if (On != nullptr && Step < On->Steps && Part > 0) {
			X += static_cast<int>((EndX + On->X[Step + 1] - X) * (Part / 7.0));
			Y += static_cast<int>((EndY + On->Y[Step + 1] - Y) * (Part / 7.0));
		}

		EvenWay::Place aside;
		if (On != nullptr) {
			aside = Drawn.Tick(*On, EndX, EndY, Step, Part, Turns && Route.empty(), EvenWay::Place{ double(X - EndX), double(Y - EndY), double(Faces + Knocked) });
		} else {
			Drawn.Reset();
		}
		Ticks.push_back(Moment{ double(X), double(Y), double(Faces + Knocked),
			double(X + std::lround(aside.X)), double(Y + std::lround(aside.Y)), Faces + Knocked + aside.Faces, speed });
	}

	// To the end of its route.
	Vehicle & Arrive(int speed)
	{
		while (On != nullptr && Ticks.size() < 10000) {
			Drive(speed);
		}
		return(*this);
	}
};


// The simulation's part (HoverLocomotionClass::Process): from the middle it reaches it goes on by a whole tick's way.
struct Hovercraft
{
	std::vector<Moment> Ticks;
	EvenWay::Glide Drawn;
	int Cells;
	int ToX, ToY;
	int X = 128, Y = 128;
	int HeadX, HeadY;

	Hovercraft(int to_x, int to_y, int cells) : Cells(cells), ToX(to_x), ToY(to_y), HeadX(X + 256 * to_x), HeadY(Y + 256 * to_y)
	{
		Ticks.push_back(Moment{ double(X), double(Y), 0.0, double(X), double(Y), 0.0, 0 });
	}

	double Left(void) const { return(std::hypot(double(HeadX - X), double(HeadY - Y))); }

	void Hover(int speed)
	{
		if (speed >= static_cast<int>(Left())) {
			X = HeadX;
			Y = HeadY;
			if (--Cells > 0) {
				HeadX += 256 * ToX;
				HeadY += 256 * ToY;
			}
		}
		EvenWay::Place aside;
		if (Cells > 0) {
			double const left = Left();
			X = static_cast<int>(X + (HeadX - X) / left * speed);
			Y = static_cast<int>(Y + (HeadY - Y) / left * speed);
			aside = Drawn.Tick(X, Y, HeadX, HeadY, Cells == 1);
		} else {
			Drawn.Reset();
		}
		Ticks.push_back(Moment{ double(X), double(Y), 0.0, double(X + std::lround(aside.X)), double(Y + std::lround(aside.Y)), 0.0, speed });
	}

	Hovercraft & Arrive(int speed)
	{
		while (Cells > 0 && Ticks.size() < 10000) {
			Hover(speed);
		}
		return(*this);
	}
};


// The simulation's part (MechLocomotionClass::Movement_AI): from nearby it is put on the middle, and there it stands for the tick in which
// it chooses its next step, or for more if it has to be turned back into its line. To go another way it is turned on the spot first.
struct Walker
{
	struct Step
	{
		int X, Y;
		bool operator==(Step const & other) const { return(X == other.X && Y == other.Y); }
	};

	std::vector<Step> Route;
	std::vector<Moment> Ticks;
	EvenWay::March Drawn;
	Step Faces;
	int X = 128, Y = 128;
	int HeadX = 0, HeadY = 0;
	int Stands = 1;
	int Turning = 0;
	bool Walks = false;		// It has chosen its next step.
	bool Held = false;		// The next cell is taken.

	explicit Walker(std::vector<Step> route) : Route(std::move(route)), Faces(Route.front())
	{
		Ticks.push_back(Moment{ double(X), double(Y), 0.0, double(X), double(Y), 0.0, 0 });
	}

	void Walk(int speed)
	{
		double const left = std::hypot(double(HeadX - X), double(HeadY - Y));
		if (Turning > 0) {
			Turning--;
		} else if (!Walks) {
			if (!Held && !Route.empty()) {
				Walks = true;
				HeadX = X + 256 * Route.front().X;
				HeadY = Y + 256 * Route.front().Y;
				Turning = (Faces == Route.front()) ? Stands - 1 : 9;
				Faces = Route.front();
			}
		} else if (left < 16.0) {
			X = HeadX;
			Y = HeadY;
			Walks = false;
			Route.erase(Route.begin());
		} else {
			X = static_cast<int>(X + (HeadX - X) / left * speed);
			Y = static_cast<int>(Y + (HeadY - Y) / left * speed);
		}
		int const head_x = Walks ? HeadX : X;
		int const head_y = Walks ? HeadY : Y;
		size_t const next = Drawn.Put_There(X, Y, head_x, head_y) ? 0 : 1;
		Step const on = (next < Route.size()) ? Route[next] : Step{ 0, 0 };
		EvenWay::Place const aside = Drawn.Tick(X, Y, head_x, head_y, head_x + 256 * on.X, head_y + 256 * on.Y, Stands);
		Ticks.push_back(Moment{ double(X), double(Y), 0.0, double(X + std::lround(aside.X)), double(Y + std::lround(aside.Y)), 0.0, speed });
	}

	Walker & Arrive(int speed)
	{
		while (!Route.empty() && Ticks.size() < 10000) {
			Walk(speed);
		}
		return(*this);
	}
};


bool Same(double a, double b)
{
	return(std::fabs(a - b) < 1.0e-6);
}


// It is drawn at its goal when the simulation has it there, was never drawn beyond and never went back.
bool Comes_In(std::vector<Moment> const & ticks, int to_x, int to_y)
{
	Moment const & end = ticks.back();
	bool good = Same(end.DrawnX, end.X) && Same(end.DrawnY, end.Y);
	for (size_t tick = 1; tick < ticks.size(); tick++) {
		Moment const & a = ticks[tick - 1];
		Moment const & b = ticks[tick];
		good = good && (b.DrawnX - a.DrawnX) * to_x + (b.DrawnY - a.DrawnY) * to_y > -0.5 && (end.X - b.DrawnX) * to_x + (end.Y - b.DrawnY) * to_y > -0.5;
	}
	return(good);
}


// And it is there in that very tick, not before.
bool Rolls_In(std::vector<Moment> const & ticks, int to_x, int to_y)
{
	return(Comes_In(ticks, to_x, to_y) && Way(ticks, ticks.size() - 1, true) > 0.0);
}

}


int main()
{
	EvenWay::Table const north = Straight(0, -1, 11, 0);
	EvenWay::Table const east = Straight(1, 0, 11, 64);
	EvenWay::Table const slant = Straight(1, -1, 8, 32);
	EvenWay::Table const curve = Curve();

	double before = 0.0, on = 0.0, off = 0.0;
	double slant_before = 0.0, slant_on = 0.0;
	double curve_before = 0.0, curve_on = 0.0, sharpest = 0.0;
	bool sets_out = true, rolls_in = true;
	for (int speed = SLOWEST; speed <= QUICKEST; speed++) {
		Vehicle const straight = Vehicle({ &east, &east, &east, &east, &east }).Arrive(speed);
		before = std::max(before, Worst(straight.Ticks, false));
		on = std::max(on, Worst(straight.Ticks, true));

		Vehicle const slanting = Vehicle({ &slant, &slant, &slant, &slant }).Arrive(speed);
		slant_before = std::max(slant_before, Worst(slanting.Ticks, false));
		slant_on = std::max(slant_on, Worst(slanting.Ticks, true));

		Vehicle const round = Vehicle({ &north, &north, &curve, &east, &east }).Arrive(speed);
		curve_before = std::max(curve_before, Worst(round.Ticks, false));
		curve_on = std::max(curve_on, Worst(round.Ticks, true));
		for (size_t tick = 1; tick < round.Ticks.size(); tick++) {
			double const turn = EvenWay::Turn_To(round.Ticks[tick - 1].DrawnFaces, round.Ticks[tick].DrawnFaces);
			sharpest = std::max(sharpest, (turn < -1.0e-6) ? 256.0 : turn / speed);
		}

		off = std::max({ off, Farthest(straight.Ticks), Farthest(slanting.Ticks), Farthest(round.Ticks) });
		for (Vehicle const * vehicle : { &straight, &slanting, &round }) {
			Moment const & first = vehicle->Ticks[1];
			sets_out = sets_out && Same(first.DrawnX, first.X) && Same(first.DrawnY, first.Y) && Way(vehicle->Ticks, 1, true) > 0.0;
		}
		rolls_in = rolls_in && Rolls_In(straight.Ticks, 1, 0) && Rolls_In(slanting.Ticks, 1, -1);
	}
	std::printf("worst tick, leptons: straight %.1f -> %.1f, aslant %.1f -> %.1f, round a corner %.1f -> %.1f; from its place %.1f\n",
		before, on, slant_before, slant_on, curve_before, curve_on, off);
	Check(before > PIXEL && on < UNSEEN, "straight on it goes as far in every tick, over the borders of the cells too");
	Check(slant_before > PIXEL && slant_on < UNSEEN, "so it does from corner to corner");
	Check(curve_before > PIXEL && curve_on < UNSEEN, "and round a corner");
	Check(sharpest * 11.0 / 7.0 < 5.0, "where it comes round steadily");
	Check(off <= 1.5 * PIXEL, "it is never drawn more than a pixel and a half from its place");
	Check(sets_out, "it sets out in the tick in which the simulation does, and as far");
	Check(rolls_in, "it is at its goal in the same tick, never beyond it and never goes back");

	bool falters = false;
	rolls_in = true;
	for (int speed = SLOWEST; speed <= QUICKEST; speed++) {
		std::vector<Moment> const ticks = Vehicle({ &east, &east, &slant }, true).Arrive(speed).Ticks;
		size_t const last = ticks.size() - 1;
		falters = falters || std::min(Way(ticks, last, true), Way(ticks, last - 1, true)) < Way(ticks, last - 2, true) / 3.0;
		rolls_in = rolls_in && Same(ticks[last].DrawnX, ticks[last].X) && Same(ticks[last].DrawnY, ticks[last].Y);
	}
	Check(!falters && rolls_in, "before it is turned on the spot it comes in without faltering, in the same tick");

	Vehicle slows({ &east, &east, &east });
	for (int tick = 0; tick < 20; tick++) {
		slows.Drive(12);
	}
	double const full = Way(slows.Ticks, 20, true);
	slows.Drive(6);
	Check(std::fabs(Way(slows.Ticks, 21, true) - 0.5 * full) < 1.5, "at half the speed it goes half as far in that very tick");
	slows.Drive(0);
	slows.Drive(0);
	Check(Way(slows.Ticks, 22, true) == 0.0 && Way(slows.Ticks, 23, true) == 0.0, "it stands when it is brought to a stand anywhere");
	slows.Drive(12);
	Check(std::fabs(Way(slows.Ticks, 24, true) - full) < 1.5, "and goes on at once");

	Vehicle late({ &east, &east, &east });
	for (int tick = 0; tick < 9; tick++) {
		late.Drive(12);
	}
	late.Drawn.Reset();
	late.Ticks.erase(late.Ticks.begin(), late.Ticks.end() - 1);
	late.Arrive(12);
	Check(Same(late.Ticks[1].DrawnX, late.Ticks[1].X) && Rolls_In(late.Ticks, 1, 0), "met in the middle of a cell, as in a loaded game, it is drawn at its place first");
	Check(Worst(std::vector<Moment>(late.Ticks.begin() + 256 / 12, late.Ticks.end()), true) < UNSEEN, "and goes evenly from the next cell on");

	Vehicle knocked({ &north, &curve, &east });
	knocked.Knocked = 20;
	knocked.Arrive(12);
	Check(std::all_of(knocked.Ticks.begin() + 1, knocked.Ticks.end(), [](Moment const & at) { return(at.DrawnFaces == at.Faces); }),
		"a hull that something else turns is drawn as it stands");

	EvenWay::Table const over_north = Curve(224);
	Vehicle const turning = Vehicle({ &over_north }).Arrive(10);
	double turned = 0.0;
	bool steady = true;
	for (size_t tick = 1; tick < turning.Ticks.size(); tick++) {
		double const turn = EvenWay::Turn_To(turning.Ticks[tick - 1].DrawnFaces, turning.Ticks[tick].DrawnFaces);
		steady = steady && turn > -1.0e-6 && turn < 8.0;
		turned += turn;
	}
	Check(steady && std::fabs(turned - 64.0) < 4.0, "it turns the short way through north");

	EvenWay::Table leaves = Straight(1, 0, 11, 64);
	EvenWay::Table enters = leaves;
	leaves.Leaves = 14;
	enters.Enters = 5;
	double train = 0.0;
	for (int speed = SLOWEST; speed <= QUICKEST; speed++) {
		Vehicle const over = Vehicle({ &east, &leaves, &enters, &east }).Arrive(speed);
		train = std::max({ train, Worst(over.Ticks, true), Rolls_In(over.Ticks, 1, 0) ? 0.0 : 256.0 });
	}
	Check(train < UNSEEN, "a train goes over from one curve to another without a jerk");

	before = on = off = 0.0;
	sets_out = rolls_in = true;
	for (int speed = SLOWEST; speed <= HOVERS; speed++) {
		for (int to_y : { 0, 1 }) {
			Hovercraft const craft = Hovercraft(1, to_y, 5).Arrive(speed);
			before = std::max(before, Worst(craft.Ticks, false));
			on = std::max(on, Worst(craft.Ticks, true));
			off = std::max(off, Farthest(craft.Ticks));
			sets_out = sets_out && Same(craft.Ticks[1].DrawnX, craft.Ticks[1].X) && Same(craft.Ticks[1].DrawnY, craft.Ticks[1].Y);
			rolls_in = rolls_in && Rolls_In(craft.Ticks, 1, to_y);
		}
	}
	std::printf("hovercraft, worst tick, leptons: %.1f -> %.1f; from its place %.1f\n", before, on, off);
	Check(before > PIXEL && on < UNSEEN, "a hovercraft does not leap at the middle of a cell");
	Check(off <= 1.5 * PIXEL, "and is drawn as near to its place");
	Check(sets_out && rolls_in, "it sets out and arrives as in the simulation");

	Hovercraft held(1, 0, 4);
	for (int tick = 0; tick < 30; tick++) {
		held.Hover(14);
	}
	held.Hover(0);
	held.Hover(0);
	Check(Way(held.Ticks, 31, true) == 0.0 && Way(held.Ticks, 32, true) == 0.0, "it stands when it is held up");

	before = on = off = 0.0;
	double quickest = 0.0;
	sets_out = rolls_in = true;
	for (int speed = TRUDGES; speed <= STRIDES; speed++) {
		for (Walker::Step const to : { Walker::Step{ 1, 0 }, Walker::Step{ 0, -1 }, Walker::Step{ 1, 1 }, Walker::Step{ -1, -1 }, Walker::Step{ 1, -1 } }) {
			Walker const walker = Walker({ to, to, to, to, to }).Arrive(speed);
			double & worst = (speed <= 14) ? on : quickest;
			before = std::max(before, Worst(walker.Ticks, false));
			worst = std::max(worst, Worst(walker.Ticks, true));
			off = std::max(off, Farthest(walker.Ticks));
			sets_out = sets_out && std::fabs(Way(walker.Ticks, 2, true) - Way(walker.Ticks, 2, false)) < 1.5;
			rolls_in = rolls_in && Comes_In(walker.Ticks, to.X, to.Y);
		}
	}
	std::printf("on legs, worst tick, leptons: %.1f -> %.1f, the quickest %.1f; from its place %.1f\n", before, on, quickest, off);
	Check(before > PIXEL && on < UNSEEN, "a machine on legs does not stand still on the middle of every cell");
	Check(quickest < 0.6 * PIXEL, "the quickest hardly falters there");
	Check(off <= 1.5 * PIXEL, "and is drawn as near to its place");
	Check(sets_out && rolls_in, "it sets out and arrives as in the simulation");

	bool walks_on = true;
	for (auto const & [speed, stands] : { std::pair{ 7, 3 }, std::pair{ 7, 4 }, std::pair{ 10, 2 }, std::pair{ 12, 2 } }) {
		Walker walker(std::vector<Walker::Step>(6, Walker::Step{ 1, -1 }));
		walker.Stands = stands;
		walker.Walk(speed);
		while (walker.Turning > 0) {
			walker.Walk(speed);
		}
		size_t const first = walker.Ticks.size();
		walker.Arrive(speed);
		for (size_t tick = first; tick + 1 < walker.Ticks.size(); tick++) {
			walks_on = walks_on && Way(walker.Ticks, tick, true) > 0.4 * speed;
		}
		walks_on = walks_on && Farthest(walker.Ticks) <= 1.5 * PIXEL && Comes_In(walker.Ticks, 1, -1);
	}
	Check(walks_on, "where it has to be turned back into its line on every middle it walks on too");

	int const PULSE[] = { 0, 1, 1, 0, 0, -1, 1, -1 };		// Of its gait: it does not go on at the same pace.
	double bent = 0.0;
	for (int speed = TRUDGES; speed <= STRIDES; speed++) {
		for (int cells = 1; cells <= 8; cells++) {
			Walker walker(std::vector<Walker::Step>(cells, Walker::Step{ 1, cells % 2 }));
			while (!walker.Route.empty() && walker.Ticks.size() < 10000) {
				walker.Walk(speed + PULSE[walker.Ticks.size() % std::size(PULSE)]);
				if (walker.Walks && Way(walker.Ticks, walker.Ticks.size() - 1, false) > 0.0) {
					bent = std::max(bent, std::fabs(Way(walker.Ticks, walker.Ticks.size() - 1, true) - Way(walker.Ticks, walker.Ticks.size() - 1, false)));
				}
			}
		}
	}
	std::printf("with the pulse of its gait, a step of its own is drawn at most %.1f longer or shorter\n", bent);
	Check(bent < 0.5 * PIXEL, "between the middles it keeps the pulse of its gait");

	rolls_in = true;
	for (int speed = STRIDES; speed <= 24; speed++) {
		// It comes into view anywhere on its way.
		for (int met = 0; met * speed < 200; met++) {
			Walker quick({ { 1, 0 } });
			for (int tick = 0; tick <= met; tick++) {
				quick.Walk(speed);
			}
			quick.Drawn.Reset();
			quick.Ticks.erase(quick.Ticks.begin(), quick.Ticks.end() - 1);
			quick.Ticks.front().DrawnX = quick.X;
			rolls_in = rolls_in && Comes_In(quick.Arrive(speed).Ticks, 1, 0);
		}
	}
	Check(rolls_in, "so quick that the simulation steps past its goal and back, it is not drawn beyond");

	bool on_the_spot = true;
	for (int speed = TRUDGES; speed <= STRIDES; speed++) {
		Walker turns({ { 1, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } });
		while (!turns.Route.empty() && turns.Ticks.size() < 10000) {
			turns.Walk(speed);
			Moment const & at = turns.Ticks.back();
			on_the_spot = on_the_spot && (turns.Turning == 0 || (Same(at.DrawnX, at.X) && Same(at.DrawnY, at.Y)));
		}
	}
	Check(on_the_spot, "where it is turned it stands on the middle of the cell");

	Walker stops({ { 1, 0 }, { 1, 0 }, { 1, 0 }, { 1, 0 } });
	for (int tick = 0; tick < 40; tick++) {
		stops.Walk(10);
	}
	stops.Walk(0);
	stops.Walk(0);
	Check(Way(stops.Ticks, 41, true) == 0.0 && Way(stops.Ticks, 42, true) == 0.0, "it stands when it is brought to a stand on its way");
	stops.Walk(5);
	Check(std::fabs(Way(stops.Ticks, 43, true) - 5.0) < 1.5, "and goes on at once, as far as it does");

	bool waits = true;
	sets_out = true;
	for (int speed = TRUDGES; speed <= STRIDES; speed++) {
		// It comes into view anywhere on its way there, or was in view from the start.
		for (size_t met = 2; met < 90; met++) {
			Walker walker({ { 1, 0 }, { 1, 0 }, { 1, 0 } });
			while (walker.Route.size() > 1) {
				if (walker.Ticks.size() == met) {
					walker.Drawn.Reset();
				}
				walker.Walk(speed);
			}
			size_t const comes = walker.Ticks.size() - 1;
			walker.Held = true;
			for (int tick = 0; tick < 5; tick++) {
				walker.Walk(speed);
			}
			waits = waits && walker.Ticks[comes].DrawnX < walker.X + 0.5 && Same(walker.Ticks[comes + 1].DrawnX, walker.X)
				&& Same(walker.Ticks.back().DrawnX, walker.X);
			walker.Held = false;
			walker.Walk(speed);
			walker.Walk(speed);
			sets_out = sets_out && Way(walker.Ticks, walker.Ticks.size() - 1, true) > speed - 1.5;
		}
	}
	Check(waits, "before a cell that is taken it stands on the middle, a tick later at the most, not beyond");
	Check(sets_out, "and sets out in the same tick as the simulation");

	Walker met({ { 1, 0 }, { 1, 0 }, { 1, 0 }, { 1, 0 } });
	for (int tick = 0; tick < 15; tick++) {
		met.Walk(10);
	}
	met.Drawn.Reset();
	met.Ticks.erase(met.Ticks.begin(), met.Ticks.end() - 1);
	met.Arrive(10);
	Check(Same(met.Ticks[1].DrawnX, met.Ticks[1].X) && Comes_In(met.Ticks, 1, 0), "met on its way, as in a loaded game, it is drawn at its place first");
	Check(Worst(met.Ticks, true) < 0.6 * PIXEL, "and hardly falters on the middles after that");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
