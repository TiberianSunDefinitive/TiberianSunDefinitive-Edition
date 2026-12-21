#include "terrainlight.h"

#include <cstdio>
#include <limits>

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
	double const nan = std::numeric_limits<double>::quiet_NaN();
	double const inf = std::numeric_limits<double>::infinity();

	Check(TerrainLight::Scale_Light_Float(0.0, 1000) == 0, "0.0 scales to 0");
	Check(TerrainLight::Scale_Light_Float(1.0, 1000) == 1000, "1.0 scales to 1000");
	Check(TerrainLight::Scale_Light_Float(0.5, 1000) == 500, "0.5 scales to 500");
	Check(TerrainLight::Scale_Light_Float(-0.25, 1000) == -250, "-0.25 scales to -250");
	Check(TerrainLight::Scale_Light_Float(nan, 1000) == 0, "NaN scales to 0");
	Check(TerrainLight::Scale_Light_Float(inf, 1000) == 0, "Inf scales to 0");

	Check(!TerrainLight::Should_Emit_Light(false, 500, 5000), "disabled terrain light does not emit");
	Check(!TerrainLight::Should_Emit_Light(true, 0, 5000), "zero intensity does not emit");
	Check(!TerrainLight::Should_Emit_Light(true, -100, 5000), "negative intensity does not emit");
	Check(!TerrainLight::Should_Emit_Light(true, 500, 0), "zero visibility does not emit");
	Check(!TerrainLight::Should_Emit_Light(true, 500, -10), "negative visibility does not emit");
	Check(TerrainLight::Should_Emit_Light(true, 500, 5000), "enabled positive light emits");

	Check(!TerrainLight::Has_Non_Default_Light_Config(false, 5000, 0, 1000, 1000, 1000), "defaults detected as default");
	Check(TerrainLight::Has_Non_Default_Light_Config(true, 5000, 0, 1000, 1000, 1000), "IsLightEnabled marks non-default");
	Check(TerrainLight::Has_Non_Default_Light_Config(false, 4000, 0, 1000, 1000, 1000), "visibility change marks non-default");
	Check(TerrainLight::Has_Non_Default_Light_Config(false, 5000, 100, 1000, 1000, 1000), "intensity change marks non-default");
	Check(TerrainLight::Has_Non_Default_Light_Config(false, 5000, 0, 900, 1000, 1000), "red tint change marks non-default");
	Check(TerrainLight::Has_Non_Default_Light_Config(false, 5000, 0, 1000, 900, 1000), "green tint change marks non-default");
	Check(TerrainLight::Has_Non_Default_Light_Config(false, 5000, 0, 1000, 1000, 900), "blue tint change marks non-default");

	if (failures == 0) {
		std::printf("TerrainLightTest: all checks passed\n");
		return 0;
	}
	std::printf("TerrainLightTest: %d failure(s)\n", failures);
	return 1;
}
