#include "aaproximity.h"

#include <cstdio>

namespace {

int failures = 0;
constexpr int CELL = 256;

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
	// Non-AA or missing target never triggers proximity detonation.
	Check(!AAProximity::Should_Explode_Near_Target(false, true, true, false, false, 100, true, 10, CELL), "non-AA never explodes");
	Check(!AAProximity::Should_Explode_Near_Target(true, false, true, false, false, 100, true, 10, CELL), "null target never explodes");

	// Strict boundary around CELL_LEPTON / 2 (128).
	Check(AAProximity::Should_Explode_Near_Target(true, true, true, false, false, 100, true, 127, CELL), "aircraft at 127 explodes");
	Check(!AAProximity::Should_Explode_Near_Target(true, true, true, false, false, 100, true, 128, CELL), "aircraft at 128 does not explode");
	Check(!AAProximity::Should_Explode_Near_Target(true, true, true, false, false, 100, true, 129, CELL), "aircraft at 129 does not explode");

	// Landed aircraft remains eligible.
	Check(AAProximity::Should_Explode_Near_Target(true, true, true, false, false, 0, false, 100, CELL), "landed aircraft remains eligible");

	// Flying-capable infantry (jumpjet / flyer / levitate).
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, true, false, 0, false, 100, CELL), "grounded flying-capable infantry skipped");
	Check(AAProximity::Should_Explode_Near_Target(true, true, false, true, false, 1, false, 100, CELL), "low flying-capable infantry explodes");
	Check(AAProximity::Should_Explode_Near_Target(true, true, false, true, false, 200, true, 100, CELL), "high flying-capable infantry explodes");
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, true, false, 200, true, 128, CELL), "high flying-capable infantry at 128 skipped");

	// Flying-capable vehicle.
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, false, true, 0, false, 100, CELL), "grounded flying-capable unit skipped");
	Check(AAProximity::Should_Explode_Near_Target(true, true, false, false, true, 1, false, 100, CELL), "low flying-capable unit explodes");
	Check(AAProximity::Should_Explode_Near_Target(true, true, false, false, true, 250, true, 100, CELL), "high flying-capable unit explodes");
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, false, true, 250, true, 128, CELL), "high flying-capable unit at 128 skipped");

	// Other airborne object via In_Air().
	Check(AAProximity::Should_Explode_Near_Target(true, true, false, false, false, 50, true, 127, CELL), "generic airborne object explodes");
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, false, false, 50, true, 128, CELL), "generic airborne object at 128 skipped");

	// Grounded non-flying object stays ineligible.
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, false, false, 0, false, 10, CELL), "grounded non-flying object skipped");
	Check(!AAProximity::Should_Explode_Near_Target(true, true, false, false, false, 50, false, 10, CELL), "elevated non-flying grounded object skipped");

	if (failures == 0) {
		std::printf("AAProximityTest: all checks passed\n");
		return 0;
	}
	std::printf("AAProximityTest: %d failure(s)\n", failures);
	return 1;
}
