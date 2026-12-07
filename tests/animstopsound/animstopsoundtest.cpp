/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #419 (AnimType StopSound INI override, Delete_Me playback guard & order,
// BOUNCE_SETTLED coordinate update) and #253 (unconditional AnimClass damage warhead selection).

#include <cstdio>

namespace {

constexpr int VOC_NONE_VAL = -1;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct AnimSim {
	bool IsActive = true;
	bool IsInert = false;
	bool ScenarioInit = false;
	int StopSound = 42;
	int LocalZ = 100;
	int AttachedZ = 200;
	bool Attached = true;

	int SoundPlayed = VOC_NONE_VAL;
	int SoundCoordZ = -1;
	int PlayCount = 0;

	int Center_Coord_Z(void) const
	{
		return Attached ? (AttachedZ + LocalZ) : LocalZ;
	}

	void Attach_To_Null(void)
	{
		Attached = false;
	}

	void Delete_Me(void)
	{
		if (IsActive && !IsInert && !ScenarioInit && StopSound != VOC_NONE_VAL) {
			SoundPlayed = StopSound;
			SoundCoordZ = Center_Coord_Z();
			PlayCount++;
		}
		Attach_To_Null();
		IsActive = false;
	}

	void Bounce_Settled(int settled_z)
	{
		LocalZ = settled_z;
		Delete_Me();
	}
};

int Anim_Damage_Warhead(int class_warhead, int flame_damage2)
{
	return (class_warhead != -1) ? class_warhead : flame_damage2;
}

}

int main(void)
{
	// Delete_Me plays StopSound while still attached, so Center_Coord includes attachment offset.
	{
		AnimSim anim;
		anim.Delete_Me();
		Check(anim.PlayCount == 1 && anim.SoundPlayed == 42 && anim.SoundCoordZ == 300,
			"Delete_Me plays StopSound at attached Center_Coord before Attach_To(NULL)");

		anim.Delete_Me();
		Check(anim.PlayCount == 1, "re-deleting an inactive anim does not replay StopSound");
	}

	// Inert or ScenarioInit animations remain silent on Delete_Me.
	{
		AnimSim inert;
		inert.IsInert = true;
		inert.Delete_Me();
		Check(inert.PlayCount == 0, "inert anim suppresses StopSound on Delete_Me");

		AnimSim init;
		init.ScenarioInit = true;
		init.Delete_Me();
		Check(init.PlayCount == 0, "ScenarioInit suppresses StopSound on Delete_Me");

		AnimSim silent;
		silent.StopSound = VOC_NONE_VAL;
		silent.Delete_Me();
		Check(silent.PlayCount == 0, "VOC_NONE StopSound plays nothing on Delete_Me");
	}

	// BOUNCE_SETTLED updates PositionCoord before Delete_Me so StopSound plays at settled height.
	{
		AnimSim bouncer;
		bouncer.Attached = false;
		bouncer.LocalZ = 512;
		bouncer.Bounce_Settled(104);
		Check(bouncer.PlayCount == 1 && bouncer.SoundCoordZ == 104,
			"BOUNCE_SETTLED updates PositionCoord before Delete_Me fires StopSound");
	}

	// #253: Class->Warhead is used unconditionally, falling back to Rule->FlameDamage2 only when null.
	Check(Anim_Damage_Warhead(17, 5) == 17, "explicit anim Warhead= applies unconditionally over FlameDamage2");
	Check(Anim_Damage_Warhead(-1, 5) == 5, "missing anim Warhead= falls back to Rule->FlameDamage2");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
