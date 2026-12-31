/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a vehicle on tracks or wheels is drawn that the simulation turns on the spot (driveturn.h): it rolls round, it never spins like a plate.

#include "driveturn.h"

#include <algorithm>
#include <cmath>
#include <cstdio>


namespace {

using namespace DriveTurn;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

double const ROT = 5.0 * 2.0 * PI / 256.0;		// What a vehicle of ROT 5 comes round in a tick.
double const FULL = 24.0;						// Leptons a tick.
Gear const TANK{ 70.0, 0.0 };
Gear const CAR{ 105.0, 55.0 };					// It rolls about its rear axle.

// The simulation's side: it turns on the spot and then drives, getting up to speed; and what is drawn of it.
struct Machine
{
	Gear Runs;
	double Rot = ROT;
	double Full = FULL;
	bool HasRoom = true;
	int Asked = 0;					// Times it has looked for room.
	double RoomBeside = 1.0e6;		// Free ground from its true place, to either side of where it looks at the start.
	Rolling Drawn;
	double X = 0.0, Y = 0.0, Heading = 0.0, Speed = 0.0;

	double Farthest = 0.0;		// It is ever drawn from its true place.
	double Sideways = 0.0;		// Farthest its axle has slid across its own heading in a tick,
	double Spun = 0.0;			// and most it has come round in a tick in which that did not roll as far as the turn takes, radians.
	double Quickest = 0.0;		// Most it has come round in a tick.
	double Jerk = 0.0;			// Most its pace has changed in a tick.
	int Unforeseen = 0;			// Times it has asked for a curve that Begins had not told of.

	explicit Machine(Gear const & gear) : Runs(gear) {}

	double Drawn_Heading(void) const { return Heading + Drawn.Veer; }
	void Axle(double & x, double & y) const
	{
		double const h = Drawn_Heading();
		double const axle = Runs.Axle * Drawn.Tight;
		x = X + Drawn.X - axle * std::sin(h);
		y = Y + Drawn.Y + axle * std::cos(h);
	}

	void Tick(double x, double y, double heading, bool rolls, bool back, bool moving, double whole)
	{
		double const h0 = Drawn_Heading();
		double const pace = Drawn.Pace;
		double const tight0 = Drawn.Tight;
		double const px = X + Drawn.X;
		double const py = Y + Drawn.Y;
		Round round;
		bool const begins = Drawn.Begins(Runs, Heading, heading, rolls, back, whole, round);
		Drawn.Tick(Runs, x - X, y - Y, Heading, heading, rolls, back, moving, whole,
			[&](double from_x, double from_y, double tight, double from, double turned, double way) {
				Asked++;
				if (!begins || tight > round.Widest || from != round.From || turned != round.Turned || way != round.Way || from_x != round.X || from_y != round.Y) {
					Unforeseen++;
				}
				double wx, wy;
				Way_Round(Runs, tight, from, turned, way, wx, wy);
				return HasRoom && std::hypot(from_x + wx, from_y + wy) <= RoomBeside;
			});
		X = x;
		Y = y;
		Heading = heading;
		double const h1 = Drawn_Heading();
		double const bend = std::remainder(h1 - h0, 2.0 * PI);
		double const axle = Runs.Axle * Drawn.Tight;
		double const dx = X + Drawn.X - axle * std::sin(h1) - (px - axle * std::sin(h0));
		double const dy = Y + Drawn.Y + axle * std::cos(h1) - (py + axle * std::cos(h0));
		double const mid = h0 + 0.5 * bend;
		double const along = dx * std::sin(mid) - dy * std::cos(mid);
		Farthest = std::max(Farthest, std::hypot(Drawn.X, Drawn.Y));
		Quickest = std::max(Quickest, std::fabs(bend));
		if (moving && Drawn.Tight > 0.0 && Drawn.Tight == tight0) {
			Sideways = std::max(Sideways, std::fabs(dx * std::cos(mid) + dy * std::sin(mid)));
			if (std::fabs(along) < 0.85 * std::fabs(bend) * Runs.Radius * Drawn.Tight - 0.5) Spun = std::max(Spun, std::fabs(bend));
			Jerk = std::max(Jerk, std::fabs(std::fabs(Drawn.Pace) - std::fabs(pace)));
		}
	}

	void Turn(double by, bool back = false)
	{
		Speed = 0.0;
		for (double left = by; std::fabs(left) > 1.0e-9; ) {
			double const step = std::copysign(std::min(Rot, std::fabs(left)), left);
			Tick(X, Y, Heading + step, true, back, true, left);
			left -= step;
		}
	}
	// So many ticks of a turn that goes on for longer.
	void Begin_Turn(double by, int ticks)
	{
		Speed = 0.0;
		for (int i = 0; i < ticks; ++i) {
			double const step = std::copysign(Rot, by);
			Tick(X, Y, Heading + step, true, false, true, by);
			by -= step;
		}
	}
	void Drive(int ticks, bool back = false)
	{
		for (int i = 0; i < ticks; ++i) {
			Speed = std::min(Speed + Full / 14.0, Full);
			double const go = back ? -Speed : Speed;
			Tick(X + go * std::sin(Heading), Y - go * std::cos(Heading), Heading, false, back, true, 0.0);
		}
	}
	void Stand(int ticks, bool waits = false)
	{
		Speed = 0.0;
		for (int i = 0; i < ticks; ++i) Tick(X, Y, Heading, false, false, waits, 0.0);
	}
	double Off(void) const { return std::hypot(Drawn.X, Drawn.Y); }
};

void Test_Turns(Gear const & gear, char const * who)
{
	char line[160];
	auto const check = [&](bool condition, char const * what) {
		std::snprintf(line, sizeof(line), "%s: %s", who, what);
		Check(condition, line);
	};

	double farthest = 0.0, sideways = 0.0, spun = 0.0, quickest = 0.0, left = 0.0, crept = 0.0;
	bool moves_at_once = true, back_on_path = true;
	for (int degrees = -180; degrees <= 180; degrees += 15) {
		for (int came = 0; came < 2; ++came) {
			for (int back = 0; back < 2; ++back) {
				if (degrees == 0) continue;
				Machine m(gear);
				if (came) m.Drive(20, back != 0); else m.Stand(3);
				double const by = degrees * PI / 180.0;
				// The first tick of the turn already rolls it on.
				Machine first = m;
				first.Speed = 0.0;
				first.Tick(first.X, first.Y, first.Heading + std::copysign(std::min(ROT, std::fabs(by)), by), true, back != 0, true, by);
				moves_at_once = moves_at_once && std::hypot(first.Drawn.X, first.Drawn.Y) > 0.5;
				m.Turn(by, back != 0);
				m.Drive(110, back != 0);
				back_on_path = back_on_path && !m.Drawn.On && m.Drawn.X == 0.0 && m.Drawn.Y == 0.0 && m.Drawn.Veer == 0.0;
				farthest = std::max(farthest, m.Farthest);
				sideways = std::max(sideways, m.Sideways);
				spun = std::max(spun, m.Spun);
				quickest = std::max(quickest, m.Quickest);
				// Stopped at once after the turn it is brought close to its true place.
				Machine s(gear);
				s.Turn(by, back != 0);
				s.Drive(4, back != 0);
				for (int i = 0; i < 160; ++i) {
					double const x = s.Drawn.X, y = s.Drawn.Y, h = s.Drawn_Heading();
					s.Stand(1);
					crept = std::max(crept, std::fabs((s.Drawn.X - x) * std::cos(h) + (s.Drawn.Y - y) * std::sin(h)));
				}
				left = std::max(left, s.Off());
			}
		}
	}
	std::printf("  %s: farthest %.0f leptons from its place, across its heading %.2f, comes round at most %.3f of %.3f a tick, stands %.0f off, at most %.2f a tick across\n",
		who, farthest, sideways, quickest, ROT, left, crept);
	check(moves_at_once, "the first tick of a turn moves it");
	check(spun == 0.0, "it never comes round farther than it rolls");
	check(sideways < 1.0, "neither tracks nor wheels slide sideways");
	check(quickest <= ROT + 1.0e-9, "it never comes round faster than the simulation turns it");
	check(farthest <= FARTHEST + 30.0, "it stays near its true place");
	check(back_on_path, "three cells on it is back where the simulation has it");
	check(left <= REST_OFF + 1.0, "stopped, it is brought close to its place");
	check(crept <= REST_CREEP + 0.5, "and never slides there across its heading");
}

}	// namespace


int main()
{
	Test_Turns(TANK, "on tracks");
	Test_Turns(CAR, "on wheels");

	{
		Machine m(TANK);
		m.HasRoom = false;
		m.Turn(0.5 * PI);
		Check(m.Farthest == 0.0 && std::fabs(m.Drawn.Veer) < 1.0e-9, "without room it turns on the spot, as the simulation has it");
	}
	{
		// Others stand about it: what it tells them of the end of its turn is where that leaves it, and no farther than there is room.
		bool kept = true;
		double off = 0.0;		// Farthest it ends from where it said, at most what it rolls in a tick.
		for (int degrees = -180; degrees <= 180; degrees += 45) {
			if (degrees == 0) continue;
			Machine m(TANK);
			m.RoomBeside = 60.0;
			double const by = degrees * PI / 180.0;
			m.Tick(m.X, m.Y, m.Heading + std::copysign(ROT, by), true, false, true, by);
			double ex, ey;
			m.Drawn.Goes_To(ex, ey);
			kept = kept && std::hypot(ex, ey) <= 60.0;
			// The hull is still coming round as the simulation is done: to the end of its curve it goes by itself.
			Rolling r = m.Drawn;
			double h = m.Heading;
			for (int i = 0; i < 200 && std::fabs(by - h - r.Veer) > 1.0e-9; ++i) {
				r.Tick(TANK, 0.0, 0.0, h, h + ((h < by) ? 1.0e-5 : -1.0e-5), true, false, true, by - h, [](double, double, double, double, double, double) { return true; });
				h += (h < by) ? 1.0e-5 : -1.0e-5;
			}
			off = std::max(off, std::hypot(r.X - ex, r.Y - ey));
		}
		std::printf("  beside others: %.1f leptons from where it said its turn would leave it\n", off);
		Check(kept && off < 8.0, "beside others it rolls round in the room there is, and tells them where that leaves it");
	}
	{
		// The slow and heavy: the MCV does 5 leptons a tick, the Mammoth tank 6 or 7, and that is slower than they roll round.
		double left = 0.0, slowest = 1.0;
		bool back = true;
		for (double full : { 4.0, 5.0, 7.0, 10.0, 17.0 }) {
			for (double rot : { ROT, ROT * 8.0 / 5.0 }) {
				for (int degrees : { 45, 90, 135, 180 }) {
					for (Gear const & gear : { Gear{ 98.0, 0.0 }, Gear{ 68.0, 0.0 }, Gear{ 105.6, 37.7 } }) {
						Machine m(gear);
						m.Full = full;
						m.Rot = rot;
						m.Turn(degrees * PI / 180.0);
						m.Drive(20);
						for (int i = 0; i < 300; ++i) {
							m.Drive(1);
							slowest = std::min(slowest, std::fabs(m.Drawn.Pace) / m.Speed);
							if (i == 41) left = std::max(left, m.Off());
						}
						back = back && !m.Drawn.On;
					}
				}
			}
		}
		std::printf("  slow ones: at most %.0f leptons from their place a second after the turn, never below %.2f of their speed\n", left, slowest);
		Check(back && left < 95.0, "a slow vehicle finds back to its place too");
		Check(slowest > SLOWEST - 0.03, "and does not stop to wait for it");
	}
	{
		// Another order in the middle of a turn.
		bool asked = true, near_by = true, told = true, on_the_spot = true, foreseen = true;
		for (Gear const & gear : { TANK, CAR }) {
			for (int at : { 3, 6, 10, 15, 20 }) {
				for (int degrees : { -170, -90, 90, 170 }) {
					Machine m(gear);
					m.Begin_Turn(170.0 * PI / 180.0, at);
					int const before = m.Asked;
					Machine full = m;
					m.Turn(degrees * PI / 180.0);
					asked = asked && m.Asked > before;
					foreseen = foreseen && m.Unforeseen == 0;
					near_by = near_by && m.Farthest <= FARTHEST + 45.0;
					m.Drive(110);
					told = told && !m.Drawn.On;
					// Where the new way has no room it goes no farther than it rolls out.
					full.HasRoom = false;
					double const x = full.Drawn.X, y = full.Drawn.Y;
					full.Turn(degrees * PI / 180.0);
					on_the_spot = on_the_spot && std::hypot(full.Drawn.X - x, full.Drawn.Y - y) < 12.0;
				}
			}
		}
		Check(asked, "another order in mid turn: it looks again whether there is room");
		Check(foreseen, "and which curve it will ask for can be told before the tick");
		Check(near_by && told, "stays near its place and finds back");
		Check(on_the_spot, "and without room turns where it is");
		double farthest = 0.0, veer = 0.0;
		for (int every : { 3, 5, 8, 12 }) {
			for (int degrees : { 90, 170 }) {
				Machine to_and_fro(TANK), round(CAR);
				for (int i = 0; i < 16; ++i) {
					to_and_fro.Begin_Turn(((i & 1) ? -degrees : degrees) * PI / 180.0, every);
					round.Begin_Turn(170.0 * PI / 180.0, every);
					veer = std::max({ veer, std::fabs(to_and_fro.Drawn.Veer), std::fabs(round.Drawn.Veer) });
				}
				farthest = std::max({ farthest, to_and_fro.Farthest, round.Farthest });
			}
		}
		std::printf("  sixteen orders in one turn: farthest %.0f leptons from its place, %.0f degrees behind\n", farthest, veer * 180.0 / PI);
		Check(farthest <= FARTHEST + 45.0 && veer < 0.5 * PI, "however many come, it goes no farther and falls no farther behind");
	}
	{
		// Held up behind another after its turn: it does not stand beside its place for as long as that lasts, and it does not slide there.
		double left = 0.0, across = 0.0;
		for (Gear const & gear : { TANK, CAR }) {
			for (int degrees : { 90, -135, 180 }) {
				Machine m(gear);
				m.Turn(degrees * PI / 180.0);
				m.Stand(HELD_UP_TICKS, true);
				double const was = m.Off();
				m.Sideways = 0.0;
				m.Stand(220, true);
				left = std::max(left, m.Off());
				across = std::max(across, m.Sideways);
				Check(was > REST_OFF, "a short wait leaves it where its turn has brought it");
			}
		}
		std::printf("  held up: %.0f leptons from its place in the end, %.2f a tick across its heading\n", left, across);
		Check(left <= REST_OFF + 1.0 && across <= REST_CREEP + 0.05, "held up for long it is brought close to its place, too slowly to be seen as a slide");
	}
	{
		double const a = Rolling::Between(3.0, -3.0, 0.5);
		Check(std::fabs(std::fabs(a) - PI) < 1.0e-9 && Rolling::Between(0.2, 0.4, 0.5) == 0.30000000000000004, "between two ticks it is drawn the short way round");
	}
	{
		Machine m(TANK);
		m.Drive(40);
		Check(!m.Drawn.On && m.Farthest == 0.0, "driving straight on it is drawn where it is");
	}
	{
		// One order after the other.
		Machine m(CAR);
		static int const WAYS[8] = { 2, -3, 1, 4, -2, 3, -1, -4 };
		for (int i = 0; i < 24; ++i) {
			m.Turn(WAYS[i % 8] * 0.25 * PI);
			m.Drive(4 + i % 5);
		}
		std::printf("  under many orders: farthest %.0f leptons from its place\n", m.Farthest);
		Check(m.Farthest <= FARTHEST + 60.0, "under one order after the other it stays near its place");
		Check(m.Quickest <= ROT + 1.0e-9 && m.Spun == 0.0, "and still rolls round");
		m.Drive(110);
		Check(!m.Drawn.On, "and finds back");
	}
	{
		Machine m(TANK);
		m.Turn(0.5 * PI);
		double was = std::hypot(m.Drawn.X, m.Drawn.Y);
		bool closer = was > 0.0;
		int ticks = 0;
		while (m.Drawn.On && ticks < 60) {
			m.Drawn.Give_Up();
			double const now = std::hypot(m.Drawn.X, m.Drawn.Y);
			closer = closer && now < was;
			was = now;
			++ticks;
		}
		Check(closer && ticks < 20, "taken hold of by something else, it is soon in its true place");
	}

	std::printf("%d failures\n", Failures);
	return Failures;
}
