#include "animext.h"

#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void Check(bool ok, char const * label)
{
	if (!ok) {
		std::printf("FAIL: %s\n", label);
		failures++;
	}
}

}

int main()
{
	// #299 DamageRate parsing and delay resolution.
	Check(AnimExt::Parse_Damage_Rate(-1, 900) == -1, "negative DamageRate follows visual rate");
	Check(AnimExt::Parse_Damage_Rate(-5, 900) == -1, "any negative DamageRate follows visual rate");
	Check(AnimExt::Parse_Damage_Rate(0, 900) == 0, "DamageRate=0 disables periodic damage");
	Check(AnimExt::Parse_Damage_Rate(15, 900) == 60, "DamageRate=15 yields delay 60");
	Check(AnimExt::Parse_Damage_Rate(900, 900) == 1, "DamageRate=900 yields delay 1");
	Check(AnimExt::Parse_Damage_Rate(1500, 900) == 1, "high DamageRate clamps to delay 1");
	Check(AnimExt::Effective_Damage_Delay(-1, 12) == 12, "unset damage delay follows visual rate");
	Check(AnimExt::Effective_Damage_Delay(0, 12) == 0, "zero damage delay disables periodic damage");
	Check(AnimExt::Effective_Damage_Delay(5, 12) == 5, "explicit damage delay overrides visual rate");

	// #300 ExplosionDamage gating.
	Check(AnimExt::Sanitize_Explosion_Damage(-10) == 0, "negative ExplosionDamage clamps to 0");
	Check(AnimExt::Sanitize_Explosion_Damage(0) == 0, "zero ExplosionDamage stays 0");
	Check(AnimExt::Sanitize_Explosion_Damage(75) == 75, "positive ExplosionDamage preserved");
	Check(AnimExt::Should_Trigger_Middle_Explosion(50, true), "positive damage with warhead explodes");
	Check(!AnimExt::Should_Trigger_Middle_Explosion(0, true), "zero damage skips explosion");
	Check(!AnimExt::Should_Trigger_Middle_Explosion(50, false), "missing warhead skips explosion");

	// #301 StartAnims/MiddleAnims/EndAnims count, bounds, delay, and list fallbacks.
	{
		int rng_calls = 0;
		int const c = AnimExt::Resolve_Child_Count(true, 4, 1, 9, [&](int, int) { rng_calls++; return 9; });
		Check(c == 4 && rng_calls == 0, "explicit count wins with zero RNG calls");
		Check(AnimExt::Resolve_Child_Count(true, -2, 1, 3, [&](int, int) { rng_calls++; return 1; }) == 0 && rng_calls == 0, "negative explicit count clamps to 0");
		int const eq = AnimExt::Resolve_Child_Count(false, 0, 3, 3, [&](int, int) { rng_calls++; return 3; });
		Check(eq == 3 && rng_calls == 0, "equal min/max skips RNG");
		int seen_lo = -1, seen_hi = -1;
		int const swapped = AnimExt::Resolve_Child_Count(false, 0, 5, 2, [&](int lo, int hi) { rng_calls++; seen_lo = lo; seen_hi = hi; return lo; });
		Check(swapped == 2 && seen_lo == 2 && seen_hi == 5 && rng_calls == 1, "reversed min/max swaps cleanly");
		int const clamped = AnimExt::Resolve_Child_Count(false, 0, -4, 3, [&](int lo, int hi) { seen_lo = lo; seen_hi = hi; return hi; });
		Check(clamped == 3 && seen_lo == 0 && seen_hi == 3, "negative min/max clamps to 0");
	}
	Check(AnimExt::Resolve_Child_Delay(-2, 4) == 0, "negative delay becomes 0");
	Check(AnimExt::Resolve_Child_Delay(0, 4) == 0, "zero delay stays 0");
	Check(AnimExt::Resolve_Child_Delay(3, 4) == 12, "positive delay scales by parent rate");
	Check(AnimExt::Resolve_Child_Delay(3, 0) == 3, "zero parent rate preserves positive delay");
	{
		int const vals[] = { 7, 8 };
		Check(AnimExt::List_Value_Or(1, 2, [&](int i) { return vals[i]; }, 1) == 8, "in-range list entry read");
		Check(AnimExt::List_Value_Or(2, 2, [&](int i) { return vals[i]; }, 1) == 1, "short list uses fallback");
	}

	// #317 MiddleFrame sanitization, resolution, start/step firing, unchanged/loop/reverse/skip/bounce.
	{
		std::vector<int> const raw = AnimExt::Sanitize_Raw_Middle_Frames({ -3, 0, 2, 2, -1, -1, 5 });
		Check(raw == std::vector<int>({ 0, 2, -1, 5 }), "raw sanitizer drops <-1 and deduplicates");

		std::vector<int> const r10 = AnimExt::Resolve_Middle_Frames({ 0, 2, 2, -1 }, 10);
		Check(r10 == std::vector<int>({ 0, 2, 5 }), "0,2,2,-1 resolves to 0,2,5 on 10 frames");

		std::vector<int> const r0 = AnimExt::Resolve_Middle_Frames({ 0, 2, 2, -1 }, 0);
		Check(r0 == std::vector<int>({ 0, 2 }), "unloaded image omits -1 while retaining valid frames");

		std::vector<int> const r5 = AnimExt::Resolve_Middle_Frames({ 0, 2, 9, -1 }, 5);
		Check(r5 == std::vector<int>({ 0, 2 }), "out-of-range frames dropped and -1 deduped with 2");

		std::vector<int> const empty = AnimExt::Resolve_Middle_Frames({}, 10);
		Check(empty.empty(), "empty explicit list stays empty");

		// Start Middle firing.
		Check(AnimExt::Should_Fire_Start_Middle(false, {}, 0, false), "legacy Biggest==0 fires on start");
		Check(!AnimExt::Should_Fire_Start_Middle(false, {}, 2, false), "legacy Biggest>0 skips start");
		Check(!AnimExt::Should_Fire_Start_Middle(false, {}, 0, true), "already-fired frame 0 suppressed");
		Check(AnimExt::Should_Fire_Start_Middle(true, r10, 3, false), "explicit list with 0 fires on start");
		Check(!AnimExt::Should_Fire_Start_Middle(true, r10, 0, true), "explicit frame 0 does not repeat");
		Check(!AnimExt::Should_Fire_Start_Middle(true, empty, 0, false), "empty explicit list disables frame 0");
		Check(!AnimExt::Should_Fire_Start_Middle(true, { 2, 5 }, 0, false), "explicit list without 0 skips start");

		// Step Middle firing: unchanged frame, loop return, reverse play, skip, bouncing.
		int last = -1;
		bool fire = AnimExt::Should_Fire_Step_Middle(true, r10, 0, 2, last, false);
		Check(fire, "first arrival at frame 2 fires");
		last = AnimExt::Updated_Last_Middle_Frame(2, last, fire);
		Check(last == 2, "last middle frame records 2");
		fire = AnimExt::Should_Fire_Step_Middle(true, r10, 0, 2, last, false);
		Check(!fire, "unchanged frame 2 does not repeat");
		last = AnimExt::Updated_Last_Middle_Frame(2, last, fire);
		Check(last == 2, "unchanged frame 2 retains guard");
		// Skipped frame 5, moved directly to 6.
		fire = AnimExt::Should_Fire_Step_Middle(true, r10, 0, 6, last, false);
		Check(!fire, "skipped frame 5 produces no catch-up event");
		last = AnimExt::Updated_Last_Middle_Frame(6, last, fire);
		Check(last == -1, "leaving frame clears guard");
		// Reverse or loop back to 2 fires again.
		fire = AnimExt::Should_Fire_Step_Middle(true, r10, 0, 2, last, false);
		Check(fire, "re-entering frame 2 on loop or reverse fires again");
		// Bouncing anim suppressed.
		Check(!AnimExt::Should_Fire_Step_Middle(true, r10, 0, 2, -1, true), "bouncing anim skips Middle");
		Check(!AnimExt::Should_Fire_Step_Middle(false, {}, 2, 2, -1, true), "legacy bouncing anim skips Middle");
		// Empty explicit list disables step Middle.
		Check(!AnimExt::Should_Fire_Step_Middle(true, empty, 2, 2, -1, false), "empty explicit list skips step Middle");
		// Legacy mode checks Biggest > 0 && current_frame == Biggest.
		Check(AnimExt::Should_Fire_Step_Middle(false, {}, 4, 4, -1, false), "legacy fires at Biggest");
		Check(!AnimExt::Should_Fire_Step_Middle(false, {}, 0, 0, -1, false), "legacy skips 0 in step");

		// Rect frame resolution.
		Check(AnimExt::Resolve_Middle_Rect_Frame(true, 5, 2, 10) == 5, "explicit event frame selects rect");
		Check(AnimExt::Resolve_Middle_Rect_Frame(false, 5, 2, 10) == 2, "legacy uses Biggest for rect");
		Check(AnimExt::Resolve_Middle_Rect_Frame(true, 10, 2, 10) == -1, "out-of-range rect frame returns -1");
	}

	// #340 ForceBigCraters.
	{
		auto const normal = AnimExt::Resolve_Crater_Params(false, 48, 36);
		Check(normal.Width == 48 && normal.Height == 36 && !normal.Large, "normal crater preserves dimensions");
		auto const big = AnimExt::Resolve_Crater_Params(true, 48, 36);
		Check(big.Width == 300 && big.Height == 300 && big.Large, "ForceBigCraters uses 300x300 large");
	}

	// #341 HideIfNoTiberium.
	Check(!AnimExt::Should_Hide_For_Tiberium(false, false, 0), "disabled HideIfNoTiberium never hides");
	Check(AnimExt::Should_Hide_For_Tiberium(true, false, 10), "missing cell hides when enabled");
	Check(AnimExt::Should_Hide_For_Tiberium(true, true, 0), "zero tiberium value hides when enabled");
	Check(AnimExt::Should_Hide_For_Tiberium(true, true, -1), "negative tiberium value hides when enabled");
	Check(!AnimExt::Should_Hide_For_Tiberium(true, true, 1), "positive tiberium value stays visible");

	// #344 SpawnsParticle / NumParticles.
	Check(AnimExt::Sanitize_Particle_Count(-3) == 0, "negative NumParticles clamps to 0");
	Check(AnimExt::Sanitize_Particle_Count(0) == 0, "zero NumParticles stays 0");
	Check(AnimExt::Sanitize_Particle_Count(4) == 4, "positive NumParticles preserved");
	Check(AnimExt::Is_Gas_System_Compatible_Behavior(0, 0, 1, 2), "gas accepted");
	Check(AnimExt::Is_Gas_System_Compatible_Behavior(1, 0, 1, 2), "weakgas accepted");
	Check(AnimExt::Is_Gas_System_Compatible_Behavior(2, 0, 1, 2), "smoke accepted");
	Check(!AnimExt::Is_Gas_System_Compatible_Behavior(3, 0, 1, 2), "other behaviors rejected");
	Check(AnimExt::Should_Spawn_Middle_Particles(true, true, true, 2), "valid particle setup spawns");
	Check(!AnimExt::Should_Spawn_Middle_Particles(false, true, true, 2), "null GasSystem skips spawn");
	Check(!AnimExt::Should_Spawn_Middle_Particles(true, false, true, 2), "null ParticleType skips spawn");
	Check(!AnimExt::Should_Spawn_Middle_Particles(true, true, false, 2), "incompatible behavior skips spawn");
	Check(!AnimExt::Should_Spawn_Middle_Particles(true, true, true, 0), "zero NumParticles skips spawn");

	if (failures == 0) {
		std::printf("AnimExtTest: all checks passed\n");
		return 0;
	}
	std::printf("AnimExtTest: %d failure(s)\n", failures);
	return 1;
}
