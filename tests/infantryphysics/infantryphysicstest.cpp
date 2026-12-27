/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "infantryphysics.h"

#include <cstdio>

namespace
{
	int Failures = 0;

	void Check(bool cond, char const * what)
	{
		std::printf("%-72s %s\n", what, cond ? "ok" : "FAILED");
		if (!cond) {
			Failures++;
		}
	}

	int Simulate_Slide_Distance(bool is_ice, int wet_or_snow)
	{
		InfantryPhysics::KnockbackState s;
		s.VxQ8 = 18 * InfantryPhysics::Q8;
		s.Phase = InfantryPhysics::PHASE_SLIDE;
		s.Mode = InfantryPhysics::MODE_IMPACT;
		s.MaxTicks = InfantryPhysics::MAX_KNOCKBACK_TICKS;
		InfantryPhysics::StepTerrain t;
		t.GroundZ = 0;
		t.IsIce = is_ice;
		t.WetOrSnow01024 = wet_or_snow;
		int x = 0;
		int y = 0;
		int z = 0;
		while (s.Phase != InfantryPhysics::PHASE_DONE) {
			auto r = InfantryPhysics::Step_Knockback_Tick(s, x, y, z, t);
			x = r.NewX;
			y = r.NewY;
			z = r.NewZ;
		}
		return(x);
	}
}

int main()
{
	using namespace InfantryPhysics;

	// Heading_Unit_Q12 matches TS Dir256 world axes.
	int fx = 0, fy = 0;
	Heading_Unit_Q12(0, fx, fy);
	Check(fx == 0 && fy == -Q12, "Dir256 north points (0, -Q12)");
	Heading_Unit_Q12(64, fx, fy);
	Check(fx == Q12 && fy == 0, "Dir256 east points (Q12, 0)");
	Heading_Unit_Q12(128, fx, fy);
	Check(fx == 0 && fy == Q12, "Dir256 south points (0, Q12)");
	Heading_Unit_Q12(192, fx, fy);
	Check(fx == -Q12 && fy == 0, "Dir256 west points (-Q12, 0)");

	// Mass overrides avoid HARV Weight=1 and Bike-vs-Mammoth paradoxes.
	int const harv_mass = Effective_Vehicle_Mass(100, 1000, false, true, true, false);
	int const mcv_mass = Effective_Vehicle_Mass(150, 1000, false, true, true, false);
	int const titan_mass = Effective_Vehicle_Mass(300, 400, false, false, true, true);
	int const bike_mass = Effective_Vehicle_Mass(50, 150, false, false, false, false);
	int const train_mass = Effective_Vehicle_Mass(390, 2000, true, false, true, false);
	Check(harv_mass >= 3800 && mcv_mass >= 3800 && titan_mass > bike_mass && train_mass == 5000,
		"effective mass orders train > harv/mcv > titan > bike");

	// Heavy crusher centerline hit is a reliable one-pass kill.
	VehicleContactInput center;
	center.VehX = 1000;
	center.VehY = 1000;
	center.Dir256 = 64; // East
	center.SpeedLpt = 6;
	center.VehMass = titan_mass;
	center.IsCrusher = true;
	center.SolX = 1060;
	center.SolY = 1010;
	center.SolMaxHp = 125;
	center.SolCurHp = 125;
	ContactResult const center_res = Evaluate_Vehicle_Contact(center);
	Check(center_res.Kind == ContactKind::UnderHullCrush && center_res.Damage >= center.SolCurHp && center_res.IsUnderHull,
		"crusher centerline overrun yields lethal under-hull crush");

	// Heavy crusher fender hit deflects laterally and leaves full-HP E1 alive.
	VehicleContactInput fender = center;
	fender.SolY = 1095; // +95 right of East travel axis
	ContactResult const fender_res = Evaluate_Vehicle_Contact(fender);
	Check(fender_res.Kind == ContactKind::KineticRam && fender_res.Damage > 0 && fender_res.Damage < fender.SolCurHp
		&& fender_res.Impulse.VyQ8 > std::abs(fender_res.Impulse.VxQ8),
		"crusher fender strike deflects laterally without 1-hit kill");

	// Fast non-crusher Bike rams E1 laterally with recoil, and bounces off Cyborg.
	VehicleContactInput bike_e1;
	bike_e1.VehX = 1000;
	bike_e1.VehY = 1000;
	bike_e1.Dir256 = 64;
	bike_e1.SpeedLpt = 12;
	bike_e1.VehMass = bike_mass;
	bike_e1.SolX = 1080;
	bike_e1.SolY = 1020;
	bike_e1.SolMaxHp = 125;
	bike_e1.SolCurHp = 125;
	ContactResult const bike_e1_res = Evaluate_Vehicle_Contact(bike_e1);
	Check(bike_e1_res.Kind == ContactKind::KineticRam && bike_e1_res.Damage >= 25 && bike_e1_res.Damage <= 55
		&& bike_e1_res.VehicleSpeedKeepPermille >= 680 && bike_e1_res.VehicleSpeedKeepPermille <= 750
		&& bike_e1_res.RockPermille >= 700,
		"fast bike rams infantry laterally with speed dip and rock");

	VehicleContactInput bike_cyb = bike_e1;
	bike_cyb.IsCrushable = false;
	bike_cyb.IsCyborg = true;
	bike_cyb.SolMaxHp = 300;
	bike_cyb.SolCurHp = 300;
	ContactResult const bike_cyb_res = Evaluate_Vehicle_Contact(bike_cyb);
	Check(bike_cyb_res.Kind == ContactKind::KineticRam && bike_cyb_res.Damage <= 18
		&& bike_cyb_res.VehicleSpeedKeepPermille == 450 && bike_cyb_res.RockPermille == 1000,
		"light vehicle bounces hard off uncrushable cyborg");

	VehicleContactInput bike_slow = bike_e1;
	bike_slow.SpeedLpt = 2;
	Check(Evaluate_Vehicle_Contact(bike_slow).Kind == ContactKind::None, "slow non-crusher does not ram enemy");

	// Heavy crusher shoves Cyborg rather than instant-deleting.
	VehicleContactInput tank_cyb = center;
	tank_cyb.IsCrushable = false;
	tank_cyb.IsCyborg = true;
	tank_cyb.SolMaxHp = 300;
	tank_cyb.SolCurHp = 300;
	ContactResult const tank_cyb_res = Evaluate_Vehicle_Contact(tank_cyb);
	Check(tank_cyb_res.Kind == ContactKind::KineticRam && tank_cyb_res.Damage >= 35 && tank_cyb_res.Damage <= 75
		&& tank_cyb_res.Impulse.StunFrames >= 20,
		"crusher shoves and stuns cyborg instead of instant kill");

	// Allied nudge produces zero damage and zero stun.
	VehicleContactInput ally = center;
	ally.IsAlly = true;
	ally.SolX = 1064;
	ally.SolY = 1000;
	ContactResult const ally_res = Evaluate_Vehicle_Contact(ally);
	Check(ally_res.Kind == ContactKind::AlliedNudge && ally_res.Damage == 0 && ally_res.Impulse.StunFrames == 0
		&& ally_res.Impulse.Mode == MODE_NUDGE && ally_res.Impulse.Phase == PHASE_SLIDE
		&& ally_res.Impulse.VzQ8 == 0 && ally_res.Impulse.VyQ8 != 0,
		"allied vehicle nudge deals zero damage and shifts laterally");

	// Allied nudge runs grounded across multiple ticks with no teleport jump.
	KnockbackState nudge_sim = ally_res.Impulse;
	StepTerrain nudge_flat;
	int nx = 0, ny = 0, nz = 0;
	int nudge_ticks = 0, max_step_xy = 0;
	bool all_grounded = true;
	while (nudge_sim.Phase != PHASE_DONE && nudge_ticks < 64) {
		StepResult const r = Step_Knockback_Tick(nudge_sim, nx, ny, nz, nudge_flat);
		int const sdx = r.NewX - nx;
		int const sdy = r.NewY - ny;
		int const step_xy = Isqrt(int64_t(sdx) * sdx + int64_t(sdy) * sdy);
		if (step_xy > max_step_xy) max_step_xy = step_xy;
		if (r.NewZ != 0) all_grounded = false;
		nx = r.NewX;
		ny = r.NewY;
		nz = r.NewZ;
		nudge_ticks++;
	}
	int const total_lat = std::abs(ny);
	Check(nudge_ticks >= 10 && max_step_xy <= 16 && all_grounded && total_lat >= 70 && total_lat <= 180,
		"allied nudge steps smoothly on the ground without teleporting");

	// Blast knockback eligibility and deterministic zero-distance tie-break.
	KnockbackState blast_he{};
	BlastInput he;
	he.IsRocker = true;
	he.RawStrength = 100;
	he.DistanceLeptons = 64;
	he.RangeLeptons = 256;
	he.Dx = 64;
	he.Dy = 0;
	Check(Evaluate_Blast_Impulse(he, blast_he) && blast_he.VxQ8 > 0 && blast_he.VyQ8 == 0,
		"rocker HE blast pushes soldier radially outward");

	BlastInput he_far = he;
	he_far.DistanceLeptons = 256;
	KnockbackState blast_far{};
	Check(Evaluate_Blast_Impulse(he_far, blast_far) && blast_far.VxQ8 < blast_he.VxQ8,
		"blast knockback falls off with distance");

	BlastInput he_zero = he;
	he_zero.Dx = 0;
	he_zero.Dy = 0;
	he_zero.TieSeed = 11;
	KnockbackState z1{}, z2{};
	Check(Evaluate_Blast_Impulse(he_zero, z1) && Evaluate_Blast_Impulse(he_zero, z2) && z1.VxQ8 == z2.VxQ8 && z1.VyQ8 == z2.VyQ8,
		"zero-distance blast tie-break is deterministic");

	BlastInput rifle;
	rifle.IsOrganic = true;
	rifle.RawStrength = 25;
	KnockbackState rifle_out{};
	Check(!Evaluate_Blast_Impulse(rifle, rifle_out), "organic rifle splash does not knock back");

	BlastInput fire = he;
	fire.IsFire = true;
	Check(!Evaluate_Blast_Impulse(fire, rifle_out), "fire warhead excluded from auto knockback");

	BlastInput emp = he;
	emp.IsEM = true;
	Check(!Evaluate_Blast_Impulse(emp, rifle_out), "EMP warhead excluded from auto knockback");

	// Wall slam and cliff fall damage.
	Check(Compute_Wall_Slam_Damage(16 * Q8, MODE_IMPACT, 1000) > 0 && Compute_Wall_Slam_Damage(16 * Q8, MODE_NUDGE, 1000) == 0,
		"wall slam hurts impacts and spares allied nudges");
	Check(Compute_Fall_Damage(LEVEL_LEPTONS, LEVEL_LEPTONS, 125) == 0
		&& Compute_Fall_Damage(2 * LEVEL_LEPTONS, LEVEL_LEPTONS, 125) > 0
		&& Compute_Fall_Damage(4 * LEVEL_LEPTONS, LEVEL_LEPTONS, 125) >= 125,
		"cliff fall damage scales across 1, 2, and 4 levels");

	// Surface slide ordering: ice > mud/snow > dry.
	int const dry_dist = Simulate_Slide_Distance(false, 0);
	int const mud_dist = Simulate_Slide_Distance(false, 512);
	int const ice_dist = Simulate_Slide_Distance(true, 0);
	Check(ice_dist > mud_dist && mud_dist > dry_dist, "slide distance orders ice > mud > dry");

	// Termination bound.
	KnockbackState bound;
	bound.VxQ8 = 34 * Q8;
	bound.VzQ8 = 16 * Q8;
	bound.Phase = PHASE_AIR;
	bound.Mode = MODE_BLAST;
	bound.MaxTicks = 48;
	StepTerrain flat;
	int steps = 0;
	int x = 0, y = 0, z = 0;
	while (bound.Phase != PHASE_DONE && steps < 64) {
		auto r = Step_Knockback_Tick(bound, x, y, z, flat);
		x = r.NewX;
		y = r.NewY;
		z = r.NewZ;
		steps++;
	}
	Check(bound.Phase == PHASE_DONE && steps <= MAX_KNOCKBACK_TICKS, "knockback terminates within MAX_KNOCKBACK_TICKS");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
