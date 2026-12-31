/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>

/*
 * How a vehicle that drives along the tables of drive.h is drawn on its way over the cells. The simulation takes a table in whole steps and
 * shows what is left over as a part of the next one, but not of the last one, to the table's end: there the vehicle stands until it has driven
 * enough for a whole step more, and what that was too much shows at once on the next table. That is a jerk in every cell it crosses.
 *
 * Here it goes evenly, by what it has driven, from where it came onto a table to the table's end, and is there in the tick in which the
 * simulation is. Nothing is averaged over time and nothing is guessed ahead: it starts, stops and changes its speed in the tick in which the
 * simulation does, and is never drawn beyond the cell it has reached.
 *
 * Pure presentation, one step a tick (RenderInterp::Capture); nothing of the simulation reads it. Lengths are leptons, headings 256 to the
 * circle.
 */
namespace EvenWay
{

inline constexpr double STEP = 7.0;			// So much driven is one step of a table (DriveLocomotionClass::While_Moving),
inline constexpr double SPAN = 11.0;		// and the last step costs so much less as it is shorter than this.
inline constexpr double FARTHEST = 10.6;	// It is drawn no farther than this from its place: once in whole leptons, a pixel and a half.
inline constexpr double ASTRAY = 3.0;		// A hull that heads farther than this from its table is being turned by something else.


// From one heading to another the short way round.
inline double Turn_To(double from, double to)
{
	return(std::remainder(to - from, 256.0));
}


// A place on a table, seen from the table's end, and the heading there.
struct Place
{
	double X = 0.0;
	double Y = 0.0;
	double Faces = 0.0;
};


// One of the simulation's tables as it lies on the map: where the vehicle is after each step, and how far it has come.
struct Table
{
	static constexpr int MOST = 72;

	int Steps = 0;				// Without the last one, to the end.
	int Leaves = 0;				// After this step a train may go over to another table,
	int Enters = 0;				// and after this one it comes onto this table; 0 for never.
	short X[MOST] = {};
	short Y[MOST] = {};
	short Faces[MOST] = {};
	float Way[MOST] = {};

	// The next step. The first one sets out from the middle of a cell, which the table does not name.
	void Step_To(int x, int y, int faces)
	{
		if (Steps == 0) {
			Put(0, Middle(x), Middle(y), faces);
		}
		if (Steps + 2 < MOST) {
			Put(++Steps, x, y, faces);
			Put(Steps + 1, 0, 0, faces);
		}
	}

	double Length(void) const { return(Way[Steps + 1]); }

	// The simulation is at the end as soon as the vehicle has driven more than this on it,
	double Ends(void) const { return(STEP * Steps + STEP + 0.5); }

	// and takes so much of that over to the next table.
	double Spare(void) const
	{
		return(0.5 + static_cast<int>((1.0 - (std::abs(X[Steps]) + std::abs(Y[Steps])) / SPAN) * STEP));
	}

	Place At(double along) const
	{
		int step = 0;
		while (step < Steps && along >= Way[step + 1]) {
			step++;
		}
		double const size = Way[step + 1] - Way[step];
		double const share = (size > 0.0) ? std::clamp((along - Way[step]) / size, 0.0, 1.0) : 0.0;
		return(Place{ X[step] + (X[step + 1] - X[step]) * share, Y[step] + (Y[step + 1] - Y[step]) * share,
			Faces[step] + Turn_To(Faces[step], Faces[step + 1]) * share });
	}

	// How far along the table a place is that lies between this step and the next.
	double Along(int step, double x, double y) const
	{
		double const dx = X[step + 1] - X[step];
		double const dy = Y[step + 1] - Y[step];
		double const size = std::hypot(dx, dy);
		return(Way[step] + ((size > 0.0) ? std::clamp(((x - X[step]) * dx + (y - Y[step]) * dy) / size, 0.0, size) : 0.0));
	}

private:
	static int Middle(int at) { return(static_cast<int>(std::lround(at / 256.0)) * 256); }

	void Put(int step, int x, int y, int faces)
	{
		X[step] = static_cast<short>(x);
		Y[step] = static_cast<short>(y);
		Faces[step] = static_cast<short>(faces);
		Way[step] = (step > 0) ? Way[step - 1] + static_cast<float>(std::hypot(double(x - X[step - 1]), double(y - Y[step - 1]))) : 0.0f;
	}
};


// A vehicle on its way from one table to the next.
struct Drive
{
	Table const * On = nullptr;
	int EndX = 0, EndY = 0;		// Where the table ends.
	double Driven = 0.0;		// What the vehicle has driven on it,
	double Way = 0.0;			// and how far along it it is drawn.

	void Reset(void) { *this = Drive(); }

	/*
	 * One tick later: it has done so many whole steps of this table and driven so much of the next one, and the simulation has it here.
	 * turns: at the table's end it will be turned on the spot. Returns how far from here it is drawn, and how much farther round.
	 */
	Place Tick(Table const & table, int end_x, int end_y, int steps, int part, bool turns, Place const & here)
	{
		steps = std::clamp(steps, 0, table.Steps);
		double const driven = STEP * steps + part;
		double const stands = table.Along(steps, here.X, here.Y);
		double from = Driven;
		if (On == nullptr) {
			// It sets out: the first picture is the simulation's.
			Way = stands;
			from = driven;
		} else if (On != &table || EndX != end_x || EndY != end_y) {
			if (table.Enters > 0 && driven >= STEP * table.Enters) {
				// A train goes over from curve to curve, and stays as far ahead or behind as it was.
				Go(*On, Driven, STEP * On->Leaves);
				Way += table.Way[table.Enters] - On->Way[On->Leaves];
				from = STEP * table.Enters;
			} else {
				Way = 0.0;
				from = On->Spare();
			}
		}
		// Before a turn on the spot the last tick would go only what is left over, and the roll round after it is faster again (driveturn.h).
		// So the last two ticks share that way.
		Go(table, from, driven, turns ? 0.5 : 1.0);
		Way = std::clamp(std::clamp(Way, stands - FARTHEST, stands + FARTHEST), 0.0, table.Length());
		On = &table;
		EndX = end_x;
		EndY = end_y;
		Driven = driven;

		Place const drawn = table.At(Way);
		Place const place = table.At(stands);
		bool const astray = std::abs(Turn_To(table.Faces[steps], here.Faces)) > ASTRAY;
		return(Place{ drawn.X - place.X, drawn.Y - place.Y, astray ? 0.0 : Turn_To(here.Faces, drawn.Faces) });
	}

private:
	void Go(Table const & table, double from, double to, double most = 1.0)
	{
		double const left = table.Ends() - from;
		if (left > 0.0) {
			Way += (table.Length() - Way) * std::clamp((to - from) / left, 0.0, most);
		}
	}
};


/*
 * A hovercraft on its way from one cell to the next. In the tick in which it reaches the middle of a cell, the simulation has it go a whole
 * tick's way on from there (HoverLocomotionClass::Process): it leaps by what was left to the middle. Here it goes that much farther over the
 * whole cell instead, ahead of its place by up to half of it before the middle and behind by as much after it.
 */
struct Glide
{
	bool On = false;
	int HeadX = 0, HeadY = 0;	// The middle it goes to,
	double X = 0.0, Y = 0.0;	// where it was in the last tick,
	double Pace = 0.0;			// how far it had come in that one,
	double Ahead = 0.0;			// and how far ahead of its place it was drawn.

	void Reset(void) { *this = Glide(); }

	/*
	 * One tick later the simulation has it here, on its way to this middle, where it stops or goes on. Returns how far from there it is drawn.
	 */
	Place Tick(double x, double y, int head_x, int head_y, bool stops)
	{
		double const left = std::hypot(head_x - x, head_y - y);
		if (left < 0.5) {
			Reset();
			return(Place());
		}
		double went = On ? std::hypot(x - X, y - Y) : 0.0;
		if (On && (HeadX != head_x || HeadY != head_y)) {
			double const rest = std::hypot(HeadX - X, HeadY - Y);
			if (rest <= Pace + 3.0) {
				Ahead -= rest;
				went = std::hypot(x - HeadX, y - HeadY);
			} else {
				Ahead = 0.0;		// Sent elsewhere on its way.
			}
		}
		if (went > 0.5) {
			// It leaps as soon as no more than its speed is left, both in whole leptons; the way of one tick falls short of that by a fraction.
			double const ticks = std::max(std::floor((left - std::ceil(went - 0.01) - 1.0) / went) + 1.0, 0.0);
			double const leap = stops ? 0.0 : left - ticks * went;
			Ahead += (0.5 * leap - Ahead) / (ticks + 2.0);
		}
		Ahead = std::clamp(Ahead, -FARTHEST, std::min(FARTHEST, left));
		On = true;
		HeadX = head_x;
		HeadY = head_y;
		X = x;
		Y = y;
		Pace = went;
		return(Place{ (head_x - x) / left * Ahead, (head_y - y) / left * Ahead, 0.0 });
	}
};


/*
 * A machine on legs on its way from one cell to the next. The simulation puts it on the middle of a cell as soon as it is near enough, and
 * there it stands for the whole next tick, in which it only chooses its next step (MechLocomotionClass::Movement_AI), while its legs walk
 * on. To the north-east and south-west it stands longer: Move_Coord cuts off fractions, and it is turned back into its line first. Here the
 * other ticks of the cell go that much less far instead: it is behind its place by up to half of it before the middle and ahead by as much
 * after it.
 */
struct March
{
	static constexpr double NEARBY = 16.0;	// From nearer than this the simulation puts it on the middle.
	static constexpr double GENTLY = 2.0;	// No tick on the way there is made longer or shorter by more than this.

	bool On = false;				// It is on its way
	int HeadX = 0, HeadY = 0;		// to this middle,
	double ToX = 0.0, ToY = 0.0;	// in this direction, one lepton of it.
	int Stands = 0;					// So many ticks it will still stand on the one it was put on.
	double X = 0.0, Y = 0.0;		// Where it was in the last tick,
	double Pace = 0.0;				// how far it goes in one,
	double Ahead = 0.0;				// and how far ahead of its place it was drawn.

	void Reset(void) { *this = March(); }

	// In this tick it was put on the middle it went to: a step of its own that ends just there is no shorter than NEARBY.
	bool Put_There(double x, double y, int head_x, int head_y) const
	{
		return(On && x == head_x && y == head_y && std::hypot(x - X, y - Y) < NEARBY);
	}

	/*
	 * One tick later the simulation has it here, on its way to this middle or on it, and from there it goes on to the one after, which is
	 * the same if it stops, when it has stood for so many ticks. Returns how far from here it is drawn.
	 */
	Place Tick(double x, double y, int head_x, int head_y, int after_x, int after_y, int stands = 1)
	{
		bool const same = On && HeadX == head_x && HeadY == head_y;
		double const to_x = head_x - x;
		double const to_y = head_y - y;
		double const away = std::hypot(to_x, to_y);
		if (away == 0.0 && (!same || Stands > 0)) {
			Reset();		// It stays there.
			return(Place());
		}
		if (!same) {
			if (Stands > 0 && to_x * ToX + to_y * ToY > 0.99 * away) {
				Stand();	// It has chosen its next step.
			} else {
				Reset();	// It sets out, or will be turned first.
			}
			On = true;
			HeadX = head_x;
			HeadY = head_y;
			ToX = to_x / away;
			ToY = to_y / away;
		} else {
			double const went = (x - X) * ToX + (y - Y) * ToY;
			double const on_x = after_x - head_x;
			double const on_y = after_y - head_y;
			double const on = std::hypot(on_x, on_y);
			bool const goes_on = on > 0.0 && on_x * ToX + on_y * ToY > 0.99 * on;		// The same way as it came.
			if (away == 0.0 && !goes_on) {
				Ahead = 0.0;
				Stands = 1;
			} else if (Put_There(x, y, head_x, head_y)) {
				// This tick and those in which it stands share what is left of the way, but it is not beyond the middle yet.
				Stands = std::max(stands, 1);
				Ahead = std::min(Ahead - went + std::min(Pace, (FARTHEST + went - Ahead) / (Stands + 1)), 0.0);
			} else if (went > 0.0) {
				Stands = 0;
				Pace = (Pace > 0.0) ? Pace + (went - Pace) / 8.0 : went;
				double const left = to_x * ToX + to_y * ToY;		// A quick one may be past the middle for a tick.
				double const ticks = (left < NEARBY) ? 0.0 : std::floor((left - NEARBY) / Pace) + 1.0;		// Until it is near enough.
				double const rest = left - ticks * Pace;
				// Where it stops the last tick is a whole one, or there is none.
				double const goal = goes_on ? 0.5 * rest - Pace : ((rest > 0.5 * Pace) ? rest - Pace : rest);
				Ahead += std::clamp((std::max(goal, -FARTHEST) - Ahead) / (ticks + 1.0), -GENTLY, GENTLY);
				Ahead = std::min(Ahead, left);
			} else if (Stands > 0) {
				Stand();	// It is still being turned.
			}
		}
		Ahead = std::clamp(Ahead, -FARTHEST, FARTHEST);
		X = x;
		Y = y;
		return(Place{ ToX * Ahead, ToY * Ahead, 0.0 });
	}

private:
	// One tick of standing, with its share of the way that is left.
	void Stand(void)
	{
		Ahead += std::min(Pace, (FARTHEST - Ahead) / Stands);
		Stands--;
	}
};

}	// namespace EvenWay
