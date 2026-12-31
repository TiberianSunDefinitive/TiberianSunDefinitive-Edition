/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The schedule and the curves of the vehicle idle animations.

#include "idleanim.h"

#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


double Mean_Period(uint32_t id, double pmin, double pmax, uint32_t salt, double span)
{
	using namespace IdleAnim;
	int starts = 0;
	long long last = Slot_At(id, 0.0, pmin, pmax, salt).Index - 1;
	for (double clock = 0.0; clock < span; clock += 0.5) {
		Slot const slot = Slot_At(id, clock, pmin, pmax, salt);
		if (slot.Index != last && clock >= slot.Start) {
			starts++;
			last = slot.Index;
		}
	}
	return(starts > 0 ? span / starts : span);
}


bool Near_Rest(IdleAnim::Pose const & p)
{
	using namespace IdleAnim;
	float const walk = p.Walk ? std::fabs(p.WalkPhase - std::round(p.WalkPhase)) : 0.0f;
	return(std::fabs(Wrap_Angle(p.BodyYaw)) < 0.02f && std::fabs(Wrap_Angle(p.TurretYaw)) < 0.02f
		&& std::fabs(p.Pitch) < 0.02f && std::fabs(p.Roll) < 0.02f
		&& std::fabs(p.Forward) < 1.0f && std::fabs(p.Side) < 1.0f && std::fabs(p.Lift) < 0.2f && std::fabs(p.GunPitch) < 0.02f && walk < 0.02f);
}

}	// namespace


int main(void)
{
	using namespace IdleAnim;

	bool same = true;
	for (uint32_t id = 1; id < 2000; id += 7) {
		for (double clock = 0.0; clock < 5000.0; clock += 123.25) {
			Slot const a = Slot_At(id, clock, 30.0, 45.0, SALT_SUBTLE);
			Slot const b = Slot_At(id, clock, 30.0, 45.0, SALT_SUBTLE);
			if (a.Index != b.Index || a.Start != b.Start || Anim_Seed(id, a.Index) != Anim_Seed(id, b.Index)) {
				same = false;
			}
		}
	}
	Check(same, "the schedule is the same for the same ID and clock");

	bool inside = true;
	for (uint32_t id = 1; id < 2000; id += 3) {
		for (double clock = 0.0; clock < 3000.0; clock += 17.0) {
			Slot const s = Slot_At(id, clock, 30.0, 45.0, SALT_SUBTLE);
			double const period = Period(id, 30.0, 45.0, SALT_SUBTLE);
			Slot const next = Slot_At(id, s.Start + period * 0.95, 30.0, 45.0, SALT_SUBTLE);
			if (next.Start - s.Start < period * 0.35) {
				inside = false;
			}
		}
	}
	Check(inside, "two starts of one unit are at least a third of its period apart");

	bool subtle = true;
	bool character = true;
	double subtle_sum = 0.0;
	double character_sum = 0.0;
	int const units = 200;
	for (uint32_t id = 1; id <= (uint32_t)units; id++) {
		double const s = Mean_Period(id, 30.0, 45.0, SALT_SUBTLE, 36000.0);
		double const c = Mean_Period(id, 180.0, 300.0, SALT_CHARACTER, 360000.0);
		subtle_sum += s;
		character_sum += c;
		if (s < 29.5 || s > 45.5) subtle = false;
		if (c < 178.0 || c > 302.0) character = false;
	}
	Check(subtle, "each unit starts a subtle animation every 30 to 45 s on average");
	Check(character, "each unit starts a character animation every 3 to 5 min on average");
	Check(subtle_sum / units > 30.0 && subtle_sum / units < 45.0, "the subtle rate over all units falls in the range");
	Check(character_sum / units > 180.0 && character_sum / units < 300.0, "the character rate over all units falls in the range");

	int together = 0;
	for (uint32_t id = 1; id <= 500; id++) {
		Slot const a = Slot_At(id, 1000.0, 30.0, 45.0, SALT_SUBTLE);
		Slot const b = Slot_At(id + 1, a.Start, 30.0, 45.0, SALT_SUBTLE);
		if (std::fabs(b.Start - a.Start) < 0.25) {
			together++;
		}
	}
	Check(together < 20, "neighbouring IDs seldom start in the same quarter second");

	bool ends = true;
	bool bounded = true;
	bool named = true;
	for (int anim = 0; anim < IDLE_COUNT; anim++) {
		AnimInfo const & info = Info(anim);
		if (Find(info.Name) != anim) {
			named = false;
		}
		for (uint32_t seed = 0; seed < 64; seed++) {
			if (!Is_Rest(Evaluate(anim, 0.0f, seed)) || !Is_Rest(Evaluate(anim, info.Duration, seed))) {
				ends = false;
			}
			if (!Near_Rest(Evaluate(anim, 0.001f, seed)) || !Near_Rest(Evaluate(anim, info.Duration - 0.001f, seed))) {
				ends = false;
				std::printf("  %s does not ease to rest at its ends (seed %u)\n", info.Name, seed);
			}
			for (float t = 0.0f; t <= info.Duration; t += 0.01f) {
				Pose const p = Evaluate(anim, t, seed);
				bool ok = std::fabs(p.Forward) <= MAX_SLIDE && std::fabs(p.Side) <= MAX_SLIDE && std::fabs(p.Lift) <= MAX_LIFT
					&& std::fabs(p.Pitch) <= MAX_TILT && std::fabs(p.Roll) <= MAX_TILT && std::fabs(p.GunPitch) <= MAX_GUN;
				if (!info.Character) {
					ok = ok && std::fabs(p.BodyYaw) <= Deg(45.5f) && std::fabs(p.TurretYaw) <= Deg(45.5f) && std::fabs(p.Lift) <= 1.0f;
				}
				if (!ok) {
					bounded = false;
				}
			}
		}
	}
	Check(named, "every animation is found by its name");
	Check(ends, "every curve starts and ends at the rest pose");
	Check(bounded, "slides, lift and tilt stay inside the bounds (subtle yaw within 45 degrees)");
	Check(Find("JOG") == IDLE_JOG && Find("jogging") == IDLE_NONE && Find(nullptr) == IDLE_NONE, "names match whole and in any case");

	Pose big;
	big.BodyYaw = Deg(300.0f);
	big.TurretYaw = Deg(-170.0f);
	big.Pitch = Deg(12.0f);
	big.Forward = -70.0f;
	big.Lift = 4.0f;
	big.Walk = true;
	big.WalkPhase = 1.3f;
	Check(CANCEL_MS >= 150.0 && CANCEL_MS <= 250.0, "a cancel takes about 200 ms of real time, at every game speed");
	Check(Is_Rest(Cancelled(big, CANCEL_MS)) && Is_Rest(Cancelled(big, 1000.0)), "a cancelled pose is at rest once the cancel time has passed");
	Check(!Cancelled(big, 0.0).Walk && std::fabs(Cancelled(big, 0.0).BodyYaw - Deg(-60.0f)) < 0.001f, "a cancel stops walking and turns back the short way");
	bool falling = true;
	for (double since = 0.0; since < CANCEL_MS; since += 10.0) {
		if (Cancel_Weight(since + 10.0) > Cancel_Weight(since)) {
			falling = false;
		}
	}
	Check(falling && Cancel_Weight(0.0) == 1.0f, "the cancel weight falls from one to zero");

	Pose const lies = Grounded(big, Float_Share(0.0f));
	Check(lies.BodyYaw == 0.0f && lies.Pitch == 0.0f && lies.Forward == 0.0f && lies.TurretYaw == big.TurretYaw, "a hovering craft on the ground moves only its launcher");
	Check(Float_Share(75.0f) == 1.0f && Grounded(big, 1.0f).Pitch == big.Pitch, "and all of itself on its cushion");
	Check(Float_Share(30.0f) > 0.0f && Float_Share(30.0f) < 1.0f, "with nothing sudden between");
	Check(Plays_On_Ground(IDLE_SWEEP) && Plays_On_Ground(IDLE_LIFT) && !Plays_On_Ground(IDLE_PIROUETTE) && !Plays_On_Ground(IDLE_DRIFT), "a turn or a drift is not begun on the ground");

	Pose turret;
	turret.TurretYaw = 1.0f;
	turret.Pitch = 0.1f;
	turret.Lift = 2.0f;
	turret.Walk = true;
	Pose const masked = Mask(turret, CAN_TURRET);
	Check(masked.TurretYaw == 1.0f && masked.Pitch == 0.0f && masked.Lift == 0.0f && !masked.Walk, "a drawing that cannot show a part drops it");
	Pose gun;
	gun.GunPitch = 0.1f;
	Check(Mask(gun, CAN_TURRET).GunPitch == 0.0f && Mask(gun, CAN_TURRET | CAN_GUN).GunPitch == 0.1f, "a gun lift needs a voxel turret");
	Check(Can_Play(IDLE_SWEEP, CAN_TURRET) && !Can_Play(IDLE_LIFT, CAN_TURRET) && Can_Play(IDLE_LIFT, CAN_GUN), "sweep needs a turret, lift a gun");
	Check(Can_Play(IDLE_TURRETSPIN, CAN_TURRET | CAN_CIRCLE) && !Can_Play(IDLE_TURRETSPIN, CAN_TURRET | CAN_GUN) && Can_Play(IDLE_WAVE, CAN_TURRET), "a turret with an arc looks about but never spins");
	bool sweep_left = false;
	bool sweep_right = false;
	for (float t = 0.0f; t <= Info(IDLE_SWEEP).Duration; t += 0.05f) {
		float const yaw = Evaluate(IDLE_SWEEP, t, 7).TurretYaw;
		sweep_left = sweep_left || yaw > Deg(20.0f);
		sweep_right = sweep_right || yaw < -Deg(20.0f);
	}
	Check(sweep_left && sweep_right, "a sweep looks out to both sides");
	Check(Evaluate(IDLE_LIFT, 1.6f, 3).GunPitch > Deg(5.0f) && Evaluate(IDLE_LIFT, 1.6f, 3).TurretYaw == 0.0f, "a lift raises the gun and turns nothing");
	Check(Cancelled(Evaluate(IDLE_LIFT, 1.6f, 3), 0.0).GunPitch > 0.0f && Is_Rest(Cancelled(Evaluate(IDLE_LIFT, 1.6f, 3), CANCEL_MS)), "a cancelled lift eases back");
	Check(Can_Play(IDLE_JOG, CAN_WALK) && !Can_Play(IDLE_JOG, CAN_ROTATE) && Can_Play(IDLE_SWAY, 0), "an animation plays only where its parts can be drawn");

	DrawPose walk;
	walk.Walk = true;
	walk.WalkPhase = 0.5f;
	Check(walk.Walk_Frame(12) == 6 && walk.Walk_Frame(1) == -1, "a walk phase picks the frame of the cycle");
	walk.WalkPhase = -0.25f;
	Check(walk.Walk_Frame(12) == 9, "a walk phase before the rest frame counts back round the cycle");

	CharacterLanes lanes;
	Check(lanes.Free(0.0, 8.0), "a fresh lane set is free");
	int const first = lanes.Take(10.0);
	Check(lanes.Free(1.0, 8.0), "a second character piece may run beside the first");
	int const second = lanes.Take(12.0);
	Check(first != second && !lanes.Free(15.0, 8.0), "with every lane busy or in its gap no piece starts");
	Check(lanes.Free(18.5, 8.0) && !lanes.Free(17.9, 8.0), "a lane frees once its gap after the end has passed");
	lanes.Release(second, 13.0);
	lanes.Release(first, 20.0);
	Check(lanes.End[first] == 10.0 && lanes.End[second] == 12.0, "releasing never extends a lane");
	lanes.Release(first, 5.0);
	Check(lanes.End[first] == 5.0 && lanes.Take(30.0) == first, "a cancelled piece frees its lane, which is given out next");
	lanes.Reset();
	Check(lanes.Free(-1.0e8, 100.0), "reset frees both lanes");

	bool lift_ok = true;
	int lifted = 0;
	int const samples = 20 * 15 * 60;
	for (uint32_t id = 1; id <= 50; id++) {
		for (int i = 0; i < samples; i++) {
			int const lift = Infantry_Lift(id, i / 15.0);
			if (lift < 0 || lift > 1) lift_ok = false;
			lifted += lift;
		}
	}
	double const share = (double)lifted / (50.0 * samples);
	Check(lift_ok, "the infantry weight shift is zero or one pixel");
	Check(share > 0.01 && share < 0.08, "a standing infantry unit is raised a few percent of the time");

	bool glance_ok = true;
	int left = 0;
	int right = 0;
	for (uint32_t id = 1; id <= 50; id++) {
		for (int i = 0; i < samples; i++) {
			int const glance = Infantry_Glance(id, i / 15.0);
			if (glance < -1 || glance > 1) glance_ok = false;
			if (glance < 0) left++;
			if (glance > 0) right++;
		}
	}
	double const glancing = (double)(left + right) / (50.0 * samples);
	Check(glance_ok, "the infantry glance is one facing step to either side or none");
	Check(left > 0 && right > 0, "infantry glance to both sides");
	Check(glancing > 0.04 && glancing < 0.13, "a standing infantry unit glances aside a small part of the time");
	Check(Infantry_Glance(7, 1234.5) == Infantry_Glance(7, 1234.5), "the glance is a function of ID and clock");

	bool turn_ok = true;
	bool turned = false;
	for (uint32_t id = 1; id <= 50; id++) {
		for (int i = 0; i < samples; i++) {
			int const glance = Infantry_Glance(id, i / 15.0);
			float const turn = Infantry_Glance_Turn(id, i / 15.0);
			if (glance == 0 ? turn != 0.0f : (turn * glance < 0.0f || turn * glance > 1.0f)) turn_ok = false;
			if (turn * glance == 1.0f) turned = true;
		}
	}
	Check(turn_ok && turned, "the eased glance turns to the same side, up to the whole step");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
