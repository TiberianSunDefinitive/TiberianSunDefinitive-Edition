/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "healertriage.h"

#include <cstdio>

namespace
{

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Classification()
{
	using namespace HealerTriage;

	Check(Classify(false, true, true, true, true) == KIND_NONE, "combat weapons do not classify as healers");
	unsigned char const medic = Classify(true, true, true, false, true);
	Check(medic == KIND_ORGANIC, "medic organic warhead classifies as organic healer");
	Check(Can_Treat_Kind(medic, true, false, false, true, false, false), "medic treats infantry");
	Check(!Can_Treat_Kind(medic, false, false, true, true, false, false), "medic rejects ground vehicles");

	unsigned char const repair = Classify(true, true, false, true, false);
	Check(repair == KIND_MECHANICAL, "mechanical repair warhead classifies as mechanical healer");
	Check(Can_Treat_Kind(repair, false, false, true, true, false, false), "repair vehicle treats ground vehicles");
	Check(!Can_Treat_Kind(repair, false, false, true, false, false, false), "repair vehicle skips burrowed vehicles");
	Check(Can_Treat_Kind(repair, false, true, true, true, true, false), "repair vehicle treats landed aircraft off buildings");
	Check(!Can_Treat_Kind(repair, false, true, true, true, true, true), "repair vehicle skips aircraft parked on buildings");
	Check(!Can_Treat_Kind(repair, false, true, true, true, false, false), "repair vehicle skips airborne aircraft");

	unsigned char const medic_ifv = Classify(true, true, true, false, false);
	Check(medic_ifv == KIND_ORGANIC, "medic inside an IFV classifies from its organic warhead, not unit RTTI");
	Check(Can_Treat_Kind(medic_ifv, true, false, false, true, false, false), "medic-IFV treats infantry");
	Check(!Can_Treat_Kind(medic_ifv, false, false, true, true, false, false), "medic-IFV does not target vehicles");

	unsigned char const omni = Classify(true, true, true, true, false);
	Check(Can_Treat_Kind(omni, true, false, false, true, false, false)
		&& Can_Treat_Kind(omni, false, false, true, true, false, false),
		"dual-modifier heal warhead treats both infantry and vehicles");

	unsigned char const tib_medic = Classify(true, true, true, false, true, true);
	Check(tib_medic == KIND_TIBERIUM_ORGANIC, "TiberiumHealOnly organic warhead classifies as Tiberium-only healer");
	Check(Treats_Infantry(medic) && Treats_Infantry(tib_medic) && !Treats_Infantry(repair) && !Treats_Infantry(KIND_NONE),
		"Treats_Infantry includes both regular and Tiberium-only organic healers");
	Check(Can_Treat_Kind(tib_medic, true, false, false, true, false, false, true),
		"Tiberium medic treats Tiberium-healable infantry");
	Check(!Can_Treat_Kind(tib_medic, true, false, false, true, false, false, false),
		"Tiberium medic refuses non-Tiberium-healable infantry");
	Check(!Can_Treat_Kind(tib_medic, false, false, true, true, false, false, true),
		"Tiberium medic rejects vehicles even if Tiberium-healable");
	Check(Can_Treat_Kind(medic, true, false, false, true, false, false, false)
		&& Can_Treat_Kind(medic, true, false, false, true, false, false, true),
		"regular medic treats both human and Tiberium-healable infantry");
}


void Test_Triage_Scoring()
{
	using namespace HealerTriage;

	Patient healthy;
	healthy.Strength = 125;
	healthy.MaxStrength = 125;
	Check(Patient_Score(healthy) == 0, "uninjured friendly scores zero");

	Patient scratched_close;
	scratched_close.Strength = 112;
	scratched_close.MaxStrength = 125;
	scratched_close.DistanceLeptons = 256;
	scratched_close.WeaponRangeLeptons = 724;
	scratched_close.Cost = 120;

	Patient critical_nearby;
	critical_nearby.Strength = 20;
	critical_nearby.MaxStrength = 125;
	critical_nearby.DistanceLeptons = 768;
	critical_nearby.WeaponRangeLeptons = 724;
	critical_nearby.Cost = 120;
	critical_nearby.IsConditionRed = true;
	critical_nearby.IsConditionYellow = true;
	critical_nearby.Engaged = true;

	Check(Patient_Score(critical_nearby) > Patient_Score(scratched_close),
		"dying soldier three cells away outranks a lightly scratched soldier at one cell");

	Patient idle_hurt = scratched_close;
	idle_hurt.Strength = 70;
	Patient fighting_hurt = idle_hurt;
	fighting_hurt.Engaged = true;
	Check(Patient_Score(fighting_hurt) > Patient_Score(idle_hurt),
		"engaged front-line patient outranks idle patient at equal health and distance");

	Patient rookie_chaff;
	rookie_chaff.Strength = 100;
	rookie_chaff.MaxStrength = 200;
	rookie_chaff.DistanceLeptons = 512;
	rookie_chaff.WeaponRangeLeptons = 665;
	rookie_chaff.Cost = 300;
	rookie_chaff.IsConditionYellow = true;

	Patient elite_heavy = rookie_chaff;
	elite_heavy.Strength = 400;
	elite_heavy.MaxStrength = 800;
	elite_heavy.Cost = 1800;
	elite_heavy.VeteranRank = 2;
	Check(Patient_Score(elite_heavy) > Patient_Score(rookie_chaff),
		"elite heavy vehicle outranks rookie light vehicle at equal missing-health ratio");

	Patient safe_soldier;
	safe_soldier.Strength = 60;
	safe_soldier.MaxStrength = 125;
	safe_soldier.DistanceLeptons = 900;
	safe_soldier.WeaponRangeLeptons = 724;
	safe_soldier.IsConditionYellow = true;

	Patient tiberium_soldier = safe_soldier;
	tiberium_soldier.OnDamagingHazard = true;
	Check(Patient_Score(safe_soldier) > Patient_Score(tiberium_soldier),
		"medic prefers safe wounded soldier over walking toward Tiberium");

	Patient in_range_tiberium = tiberium_soldier;
	in_range_tiberium.DistanceLeptons = 600;
	Patient in_range_safe = safe_soldier;
	in_range_safe.DistanceLeptons = 600;
	Check(Patient_Score(in_range_tiberium) == Patient_Score(in_range_safe),
		"patient on Tiberium already inside stand-off heal range incurs no walk-in penalty");
}


void Test_Preemption()
{
	using namespace HealerTriage;

	Patient current;
	current.Strength = 95;
	current.MaxStrength = 125;
	current.DistanceLeptons = 400;
	current.WeaponRangeLeptons = 724;

	Patient slightly_worse = current;
	slightly_worse.Strength = 85;
	Check(!Should_Preempt(current, Patient_Score(current), slightly_worse, Patient_Score(slightly_worse)),
		"hysteresis prevents ping-ponging between similarly hurt teammates");

	Patient emergency;
	emergency.Strength = 18;
	emergency.MaxStrength = 125;
	emergency.DistanceLeptons = 512;
	emergency.WeaponRangeLeptons = 724;
	emergency.IsConditionRed = true;
	emergency.IsConditionYellow = true;
	emergency.Engaged = true;

	Check(Should_Preempt(current, Patient_Score(current), emergency, Patient_Score(emergency)),
		"ConditionRed emergency preempts topping off a healthy patient");

	Patient red_in_range = emergency;
	red_in_range.DistanceLeptons = 400;
	Patient red_farther = emergency;
	red_farther.Strength = 12;
	red_farther.DistanceLeptons = 900;
	Check(!Should_Preempt(red_in_range, Patient_Score(red_in_range), red_farther, Patient_Score(red_farther)),
		"healer finishes saving an in-range ConditionRed patient before chasing another");
	Check(Should_Preempt(red_farther, Patient_Score(red_farther), red_in_range, Patient_Score(red_in_range)),
		"healer switches from an out-of-range ConditionRed target to an in-range ConditionRed patient");
}


void Test_Escort_Post()
{
	using namespace HealerTriage;

	MemberSample fighting[2] = {};
	fighting[0].Position = {2560, 2560};
	fighting[0].HasThreat = true;
	fighting[0].Threat = {3584, 3072};
	fighting[1].Position = {2560, 2560};
	fighting[1].HasThreat = true;
	fighting[1].Threat = {3584, 2048};

	Point const post_threat = Compute_Escort_Post({2300, 2560}, fighting, 2, 3 * 256);
	Check(post_threat.X == 2560 - 3 * 256 && post_threat.Y == 2560,
		"escort post stands opposite the centroid of multiple threats");

	MemberSample marching[2] = {};
	marching[0].Position = {2560, 2560};
	marching[0].HasHeading = true;
	marching[0].Heading = {2560, 4608};
	marching[1].Position = {2816, 2560};
	marching[1].HasHeading = true;
	marching[1].Heading = {2816, 4608};

	Point const post_march = Compute_Escort_Post({2688, 2048}, marching, 2, 3 * 256);
	Check(post_march.Y == 2560 - 3 * 256,
		"unengaged Attack-Move escort trails behind the march heading instead of running ahead");

	MemberSample with_straggler[3] = {};
	with_straggler[0].Position = {5120, 5120};
	with_straggler[0].HasThreat = true;
	with_straggler[0].Threat = {6144, 5120};
	with_straggler[1].Position = {5120, 5376};
	with_straggler[1].HasThreat = true;
	with_straggler[1].Threat = {6144, 5376};
	with_straggler[2].Position = {256, 256}; // Retreating tank 20+ cells back at depot.

	Point const post_cluster = Compute_Escort_Post({4864, 5248}, with_straggler, 3, 3 * 256);
	Check(post_cluster.X > 4000 && post_cluster.Y > 4800,
		"distant retreating outlier does not drag escort healer away from the fighting cluster");
}

}


int main()
{
	Test_Classification();
	Test_Triage_Scoring();
	Test_Preemption();
	Test_Escort_Post();
	if (Failures > 0) {
		std::printf("%d checks failed\n", Failures);
		return(1);
	}
	std::printf("All HealerTriage checks passed.\n");
	return(0);
}
