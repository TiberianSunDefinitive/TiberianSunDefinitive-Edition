/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The weapon table and the arithmetic of the sharp sparks off struck vehicles and structures.

#include "hitsparksmath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>


namespace {

using namespace HitSparksMath;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


Shot Laser(bool big)
{
	Shot s;
	s.Laser = true;
	s.BigLaser = big;
	s.Sparky = true;
	s.Damage = big ? 250 : 30;
	return s;
}


Shot Cannon(int damage)
{
	Shot s;
	s.Conventional = true;
	s.Damage = damage;
	return s;
}


void Test_Table(void)
{
	Check(Kind_Of(Laser(false)) == KIND_FIRE, "a laser turret's beam throws hot metal sparks");
	Check(Kind_Of(Laser(true)) == KIND_BOTH, "an Obelisk's beam throws metal sparks and arcs");
	Shot rail;
	rail.Railgun = true;
	Check(Kind_Of(rail) == KIND_BOTH, "a railgun slug throws both");
	Check(Kind_Of(Cannon(70)) == KIND_FIRE, "a tank shell throws metal sparks");
	Check(Kind_Of(Cannon(20)) == KIND_NONE, "a light conventional round does not");
	Shot missile = Cannon(30);
	missile.Homing = true;
	Check(Kind_Of(missile) == KIND_NONE, "a rocket or missile does not (its blast covers it)");
	Shot bullet;
	bullet.Damage = 40;
	Check(Kind_Of(bullet) == KIND_NONE, "bullets keep the ricochets they have");
	Shot flame;
	flame.FireStream = true;
	flame.Fire = true;
	flame.Sparky = true;
	Check(Kind_Of(flame) == KIND_NONE, "flame gives none");
	Shot chem;
	chem.FireStream = true;
	Check(Kind_Of(chem) == KIND_NONE, "chemical spray gives none");
	Shot grenade = Cannon(40);
	grenade.Sparky = true;
	Check(Kind_Of(grenade) == KIND_NONE, "a grenade (high explosive) gives none");
	Shot ion;
	ion.IonCannon = true;
	Check(Kind_Of(ion) == KIND_ELECTRIC, "the Ion Cannon crackles");
	Shot ion_rules = ion;		// rules.ini [IonCannonWH]: Fire=yes, Sparky=yes.
	ion_rules.Fire = true;
	ion_rules.Sparky = true;
	ion_rules.Damage = 751;
	Check(Kind_Of(ion_rules) == KIND_ELECTRIC, "the Ion Cannon crackles with its real warhead (Fire=yes)");
	Shot fireball;				// rules.ini [Fire]: the Devil's Tongue's warhead, not a stream.
	fireball.Fire = true;
	fireball.Damage = 30;
	Check(Kind_Of(fireball) == KIND_NONE, "an incendiary warhead still gives none");
	Shot napalm = Cannon(100);	// rules.ini [ORCAHE]: Fire=yes.
	napalm.Fire = true;
	Check(Kind_Of(napalm) == KIND_NONE, "a firebomb gives none");
	Shot emp;
	emp.Emp = true;
	Check(Kind_Of(emp) == KIND_ELECTRIC, "an EMP crackles");
	Shot wall;
	wall.Firestorm = true;
	Check(Kind_Of(wall) == KIND_ELECTRIC, "the Firestorm wall crackles");
	Shot floater;
	floater.Discharge = true;
	floater.Sparky = true;
	Check(Kind_Of(floater) == KIND_ELECTRIC, "a Floater's discharge crackles");
	Shot plasma;
	plasma.Sparky = true;
	plasma.Damage = 120;
	Check(Kind_Of(plasma) == KIND_BOTH, "plasma throws both");
	Shot heal = Laser(false);
	heal.Repair = true;
	Check(Kind_Of(heal) == KIND_NONE, "a repair never sparks");
	Shot sonic;
	sonic.Sonic = true;
	Check(Kind_Of(sonic) == KIND_NONE, "a sonic wave gives none");
}


void Test_Plan(void)
{
	Check(Plan_For(Laser(true), 15, false, 0).Kind == KIND_NONE, "off draws nothing");
	Plan const turret = Plan_For(Laser(false), 15, false, 1);
	Check(turret.Fire > 0 && turret.Arcs == 0 && turret.Hold == 15, "a held laser keeps sparking for the beam's life");
	Check(Bursts(turret.Hold) == 8, "a 15-frame beam throws a burst every 2 frames");
	Check(Bursts(1) == 1 && Bursts(2) == 1 && Bursts(3) == 2, "bursts count from the first frame");
	Plan const obelisk = Plan_For(Laser(true), 15, true, 1);
	Check(obelisk.Fire > turret.Fire && obelisk.Arcs > 0, "an Obelisk on a structure sparks more and arcs");
	Plan const strong = Plan_For(Laser(true), 15, true, 2);
	Check(strong.Fire > obelisk.Fire && strong.Arcs > obelisk.Arcs && strong.Life > obelisk.Life, "strong throws more, longer");
	Check(Plan_For(Laser(true), 200, false, 1).Hold == MAX_HOLD, "a long beam's hold is capped");
	Check(Plan_For(Cannon(70), 0, false, 1).Hold == 1, "a cannon shell sparks once");
	Shot ion;
	ion.IonCannon = true;
	Plan const ip = Plan_For(ion, 0, false, 1);
	Check(ip.Fire == 0 && ip.Arcs > 0, "electric only: arcs, no fire streaks");
}


float Dist(float x, float y, float cx, float cy)
{
	return std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
}


void Test_Placement(void)
{
	float const radius = 80.0f;	// A vehicle (shaderfx.cpp Hit_Prepare).
	// A laser from the west ending on the vehicle's centre: the hit is on its west side, inside the body.
	Spot const lit = Place_Hit(0.0f, 0.0f, radius, -1000.0f, 0.0f, 0.0f, 0.0f, false, false);
	Check(lit.Show && lit.X < 0.0f && std::fabs(Dist(lit.X, lit.Y, 0.0f, 0.0f) - radius * BODY_REACH) < 0.5f,
		"a direct hit sits on the body's side facing the shot");
	// A ground attack on the cell next to the vehicle (the review's tick tank and Obelisk scenes): nothing at all.
	Spot const beside = Place_Hit(0.0f, 0.0f, radius, -1000.0f, -900.0f, 0.0f, 256.0f, false, false);
	Check(!beside.Show, "a splash victim beside an empty-cell blast shows nothing");
	// A shot whose line passes through the body but ends a cell beyond it still did not end on it.
	Spot const through = Place_Hit(0.0f, 0.0f, radius, -1000.0f, 0.0f, 256.0f, 0.0f, false, false);
	Check(!through.Show, "a shot that ends past the body is not a hit on it");
	// A structure whose footprint took the blast at a corner cell: struck, and the point is on the line to the blast.
	Spot const corner = Place_Hit(0.0f, 0.0f, 215.0f, -1200.0f, 300.0f, 250.0f, 250.0f, true, false);
	Check(corner.Show && corner.T >= 0.0f && corner.T <= 1.0f, "a blast on a structure's footprint strikes it");
	// Point blank: the muzzle is inside the body's core.
	Spot const blank = Place_Hit(0.0f, 0.0f, radius, 10.0f, 0.0f, 0.0f, 0.0f, false, false);
	Check(blank.Show && blank.T == 0.0f, "a point-blank shot hits where it starts");
	// An Ion Cannon strike a cell away: struck on the side facing the blast, never at the blast.
	Spot const ion = Place_Hit(0.0f, 0.0f, radius, 0.0f, 256.0f, 0.0f, 256.0f, false, true);
	Check(ion.Show && ion.Splash && ion.Y > 0.0f && std::fabs(Dist(ion.X, ion.Y, 0.0f, 0.0f) - radius * BODY_REACH) < 0.5f,
		"an area strike's victim crackles on its side facing the blast");
	// Sweep: a shot that ends off the body never shows (so never at the blast point), and a shown hit lies in the body.
	int wrong = 0;
	int shown = 0;
	for (int i = 0; i < 4000; i++) {
		float const sx = (Hash(static_cast<uint32_t>(i), 1u) * 2.0f - 1.0f) * 2000.0f;
		float const sy = (Hash(static_cast<uint32_t>(i), 2u) * 2.0f - 1.0f) * 2000.0f;
		float const ex = (Hash(static_cast<uint32_t>(i), 3u) * 2.0f - 1.0f) * 400.0f;
		float const ey = (Hash(static_cast<uint32_t>(i), 4u) * 2.0f - 1.0f) * 400.0f;
		Spot const s = Place_Hit(0.0f, 0.0f, radius, sx, sy, ex, ey, false, false);
		bool const ended = Dist(ex, ey, 0.0f, 0.0f) <= radius;
		if (s.Show != ended || (s.Show && Dist(s.X, s.Y, 0.0f, 0.0f) > radius + 0.5f)) {
			wrong++;
		}
		Spot const a = Place_Hit(0.0f, 0.0f, radius, sx, sy, ex, ey, false, true);
		if (!a.Show || Dist(a.X, a.Y, 0.0f, 0.0f) > radius + 0.5f) {
			wrong++;
		}
		shown += s.Show ? 1 : 0;
	}
	Check(wrong == 0 && shown > 0, "no hit is ever placed off the body it struck");
}


void Test_Streaks(void)
{
	float const facing = 0.0f;	// The shot came from +X.
	Streak const a = Fire_Streak(1234u, 0, 3.0f, facing, 1.0f, 1.0f);
	Streak const b = Fire_Streak(1234u, 0, 3.0f, facing, 1.0f, 1.0f);
	Check(a.Live && a.Head.X == b.Head.X && a.Head.Z == b.Head.Z, "the same seed gives the same spark (no random generator)");
	int toward = 0;
	int falls = 0;
	int ends = 0;
	int count = 0;
	for (unsigned seed = 1; seed < 200; seed++) {
		for (int i = 0; i < 6; i++) {
			Streak const early = Fire_Streak(seed, i, 1.0f, facing, 1.0f, 1.0f);
			Streak const late = Fire_Streak(seed, i, 5.5f, facing, 1.0f, 1.0f);
			Streak const gone = Fire_Streak(seed, i, FIRE_LIFE_MAX + 0.01f, facing, 1.0f, 1.0f);
			count++;
			toward += (early.Live && early.Head.X > 0.0f) ? 1 : 0;
			falls += (early.Live && late.Live && (late.Head.Z - late.Tail.Z) < (early.Head.Z - early.Tail.Z)) ? 1 : 0;
			ends += gone.Live ? 0 : 1;
		}
	}
	Check(toward > count * 8 / 10, "sparks fly back off the side the shot struck");
	Check(falls == count, "every spark curves down under gravity");
	Check(ends == count, "every spark is gone by the end of its life");
	Streak const s = Fire_Streak(77u, 2, 4.0f, facing, 1.0f, 1.0f);
	float const len = std::sqrt((s.Head.X - s.Tail.X) * (s.Head.X - s.Tail.X) + (s.Head.Y - s.Tail.Y) * (s.Head.Y - s.Tail.Y));
	Check(len > 20.0f && len < 100.0f, "a streak is a short sharp line, not a dot or a beam");
	Check(!Fire_Streak(77u, 2, -0.5f, facing, 1.0f, 1.0f).Live, "nothing before the burst");
}


void Test_Arcs(void)
{
	Point3 a[ARC_POINTS];
	Point3 b[ARC_POINTS];
	int lit = 0;
	int changed = 0;
	for (int tick = 0; tick < 100; tick++) {
		bool const on = Arc_Shape(99u, 0, tick, 1.0f, a);
		lit += on ? 1 : 0;
		if (on && Arc_Shape(99u, 0, tick + 1, 1.0f, b)) {
			changed += (a[ARC_POINTS - 1].X != b[ARC_POINTS - 1].X) ? 1 : 0;
		}
	}
	Check(lit > 60 && lit < 95, "an arc crackles: dark now and then");
	Check(changed > 40, "it takes a new shape every game frame");
	Arc_Shape(5u, 1, 3, 0.0f, a);
	Arc_Shape(5u, 1, 3, 0.0f, b);
	Check(a[3].Y == b[3].Y, "the same frame gives the same shape (a paused game holds still)");
	Check(a[0].X == 0.0f && a[0].Y == 0.0f && a[0].Z == 0.0f, "an arc starts at the hit");
	float const reach = std::sqrt(a[ARC_POINTS - 1].X * a[ARC_POINTS - 1].X + a[ARC_POINTS - 1].Y * a[ARC_POINTS - 1].Y);
	Check(reach > ARC_REACH_MIN * 0.5f && reach < ARC_REACH_MAX * 1.5f, "an arc stays close round the hit");
}

}


int main(void)
{
	Test_Table();
	Test_Plan();
	Test_Placement();
	Test_Streaks();
	Test_Arcs();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
