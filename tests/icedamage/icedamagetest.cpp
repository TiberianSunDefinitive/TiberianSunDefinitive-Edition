#include "icedamage.h"

#include <cstdio>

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
	// Sanitization.
	Check(IceDamage::Sanitize_Ice_Strength(-10) == 0, "negative IceStrength sanitizes to 0");
	Check(IceDamage::Sanitize_Ice_Strength(0) == 0, "zero IceStrength stays 0");
	Check(IceDamage::Sanitize_Ice_Strength(200) == 200, "positive IceStrength stays unchanged");

	// Gate checks.
	Check(IceDamage::Can_Explosion_Attempt_Crack(true, true, true, false), "eligible explosion attempts crack");
	Check(!IceDamage::Can_Explosion_Attempt_Crack(false, true, true, false), "IceDestructionEnabled=no blocks cracking");
	Check(!IceDamage::Can_Explosion_Attempt_Crack(true, false, true, false), "far from ground blocks cracking");
	Check(!IceDamage::Can_Explosion_Attempt_Crack(true, true, false, false), "non-wall/non-fire warhead blocks cracking");
	Check(!IceDamage::Can_Explosion_Attempt_Crack(true, true, true, true), "high bridge blocks cracking");

	// Roll behavior.
	Check(!IceDamage::Needs_Strength_Roll(0), "IceStrength=0 needs no roll");
	Check(!IceDamage::Needs_Strength_Roll(-5), "negative IceStrength needs no roll");
	Check(IceDamage::Needs_Strength_Roll(1), "positive IceStrength needs roll");

	Check(IceDamage::Roll_Cracks_Ice(0, 0, 0), "IceStrength=0 always cracks even with strength 0");
	Check(IceDamage::Roll_Cracks_Ice(-1, 0, 100), "negative IceStrength always cracks");

	Check(IceDamage::Roll_Cracks_Ice(100, 50, 0), "roll 0 < strength 50 cracks");
	Check(IceDamage::Roll_Cracks_Ice(100, 50, 49), "roll 49 < strength 50 cracks");
	Check(!IceDamage::Roll_Cracks_Ice(100, 50, 50), "roll == strength does not crack");
	Check(!IceDamage::Roll_Cracks_Ice(100, 50, 51), "roll > strength does not crack");
	Check(!IceDamage::Roll_Cracks_Ice(100, 0, 0), "strength 0 does not crack with positive IceStrength");
	Check(IceDamage::Roll_Cracks_Ice(100, 150, 100), "strength > IceStrength cracks at max roll");

	if (failures == 0) {
		std::printf("IceDamageTest: all checks passed\n");
		return 0;
	}
	std::printf("IceDamageTest: %d failure(s)\n", failures);
	return 1;
}
