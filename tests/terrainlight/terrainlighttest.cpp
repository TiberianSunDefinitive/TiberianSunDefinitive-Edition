#include "terrainlight.h"

#include <algorithm>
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

	Check(TerrainLight::Parking_Pool("PAVE04.TEM") && TerrainLight::Parking_Pool("PAVE14~0D.SNO")
		&& TerrainLight::Parking_Pool("PAVE09.SNO") && TerrainLight::Parking_Pool("PAVE12~0B.TEM")
		&& TerrainLight::Parking_Pool("pave04.tem") && TerrainLight::Parking_Pool("Pave14~0d.Sno"), "stock parking tile and variants omit fixed pools (case-insensitive)");
	Check(!TerrainLight::Parking_Pool("PAVE03.SNO") && !TerrainLight::Parking_Pool("PAVE15.TEM")
		&& !TerrainLight::Parking_Pool("PAVE12.TKY") && !TerrainLight::Parking_Pool("PAVE12X.SNO")
		&& !TerrainLight::Parking_Pool("ROAD09.SNO") && !TerrainLight::Parking_Pool(""), "other terrain glow maps stay in use");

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

	Check(TerrainLight::Night_Of_Ambient(100) == 0 && TerrainLight::Night_Of_Ambient(80) == 0, "a bright map is no night");
	Check(TerrainLight::Night_Of_Ambient(50) == TerrainLight::FULL_NIGHT && TerrainLight::Night_Of_Ambient(0) == TerrainLight::FULL_NIGHT, "a dark map is night");
	Check(TerrainLight::Night_Of_Ambient(65) == TerrainLight::FULL_NIGHT / 2, "halfway between");

	Check(TerrainLight::Is_Night_Building_Light(true, false, 120, 140, 80, 40), "visible positive building light is night-gated on IsNightLamps theatres");
	Check(!TerrainLight::Is_Night_Building_Light(false, false, 120, 140, 80, 40), "building light stays 24/7 on non-IsNightLamps theatres");
	Check(!TerrainLight::Is_Night_Building_Light(true, true, 120, 140, 80, 40), "invisible scenario mood lamps (INGALITE) stay 24/7");
	Check(!TerrainLight::Is_Night_Building_Light(true, false, -100, 0, 0, 0)
		&& !TerrainLight::Is_Night_Building_Light(true, false, 120, -50, 0, 0), "negative building lights stay ungated");

	TerrainLight::NightLamp const street = TerrainLight::Night_Lamp(2400, 300, 160, 100, 20);
	TerrainLight::NightLamp const plant = TerrainLight::Night_Lamp(900, 10, 50, 110, 80);
	Check(std::fabs(street.Reach - 2.2f) < 0.02f && std::fabs(plant.Reach - 1.1f) < 0.02f, "a lamp reaches twice as far as a plant");
	Check(street.Strength > plant.Strength && plant.Strength > 0.1f && street.Strength <= 1.0f, "a lamp is stronger than a plant");
	Check(street.Red == 1.0f && street.Red > street.Green && street.Green > street.Blue && street.Green > 0.6f && street.Blue > 0.15f, "a lamp is warm, not deep orange");
	Check(plant.Green == 1.0f && plant.Blue > plant.Red, "a plant keeps its own colour");
	TerrainLight::NightLamp const none = TerrainLight::Night_Lamp(0, 0, -100, 0, 0);
	Check(none.Strength == 0.0f && none.Red == 0.0f, "a light without colour gives none");

	int x = 5;
	int y = 5;
	Check(TerrainLight::Lamp_Arm("PNWLAMP01", x, y) && x == 1 && y == 0, "the first lamp looks to +X");
	Check(TerrainLight::Lamp_Arm("PNWLAMP06", x, y) && x == 0 && y == -1, "the sixth to -Y");
	Check(TerrainLight::Lamp_Arm("pnwlamp11", x, y) && x == -1 && y == 0, "the eleventh to -X, in small letters too");
	Check(TerrainLight::Lamp_Arm("PNWLAMP16", x, y) && x == 0 && y == 1, "the last to +Y");
	Check(TerrainLight::Lamp_Arm("TKYLAMP01", x, y) && x == 1 && y == 0, "the first Tokyo lamp looks to +X");
	Check(TerrainLight::Lamp_Arm("tkylamp06", x, y) && x == 0 && y == -1, "the sixth Tokyo lamp to -Y in lowercase");
	Check(TerrainLight::Lamp_Arm("TKYLAMP11", x, y) && x == -1 && y == 0, "the eleventh Tokyo lamp to -X");
	Check(TerrainLight::Lamp_Arm("TKYLAMP16", x, y) && x == 0 && y == 1, "the last Tokyo lamp to +Y");
	Check(!TerrainLight::Lamp_Arm("PNWLAMP17", x, y) && !TerrainLight::Lamp_Arm("TKYLAMP17", x, y) && !TerrainLight::Lamp_Arm("TKYLAMP", x, y)
		&& !TerrainLight::Lamp_Arm("PNWLAMP", x, y) && !TerrainLight::Lamp_Arm("PFUNG01TC", x, y)
		&& !TerrainLight::Lamp_Arm("", x, y) && !TerrainLight::Lamp_Arm(nullptr, x, y), "nothing else has an arm");

	Check(TerrainLight::Is_High_Mast_Flood("TKPFLG01") && TerrainLight::Is_High_Mast_Flood("TKAFLG01"),
		"high-mast floodlight helper matches Tokyo Port and Airport towers");
	Check(TerrainLight::Is_High_Mast_Flood("tkpflg01") && TerrainLight::Is_High_Mast_Flood("tkaflg01")
		&& TerrainLight::Is_High_Mast_Flood("TkPfLg01"),
		"high-mast floodlight helper matches case-insensitively");
	Check(!TerrainLight::Is_High_Mast_Flood("PNWLAMP01") && !TerrainLight::Is_High_Mast_Flood("TKYLAMP01")
		&& !TerrainLight::Is_High_Mast_Flood("TKAWND01") && !TerrainLight::Is_High_Mast_Flood("TKPFLG010")
		&& !TerrainLight::Is_High_Mast_Flood("") && !TerrainLight::Is_High_Mast_Flood(nullptr),
		"high-mast floodlight helper rejects street lamps, other props, and null");
	Check(TerrainLight::NightLampLook::MAST_ROWS > TerrainLight::NightLampLook::HEAD_ROWS
		&& TerrainLight::NightLampLook::MAST_GAIN > 0.2f
		&& TerrainLight::NightLampLook::MAST_START > 0.0f
		&& TerrainLight::NightLampLook::MAST_BEAM_W0 > 32.0f
		&& TerrainLight::NightLampLook::MAST_BEAM_SPREAD > 0.1f
		&& TerrainLight::NightLampLook::MAST_BLOOM_HALO > TerrainLight::NightLampLook::MAST_BLOOM_CORE,
		"high-mast floodlight elevation, directional beam geometry, and bloom radii are well-formed");

	// Ten minutes of two worn lamps in steps of 5 milliseconds.
	int failures_seen = 0;
	int out_steps = 0;
	int apart = 0;
	int length = 0;
	int longest = 0;
	int shortest = 1000000;
	int const steps = 120000;
	for (int step = 0; step < steps; step++) {
		float const one = TerrainLight::Flicker(40, 61, step * 0.005);
		apart += (one != TerrainLight::Flicker(41, 61, step * 0.005)) ? 1 : 0;
		if (one < 1.0f) {
			Check(one == TerrainLight::FlickerLook::REST, "a failing lamp keeps a small rest");
			out_steps++;
			length++;
		} else if (length > 0) {
			failures_seen++;
			longest = std::max(longest, length);
			shortest = std::min(shortest, length);
			length = 0;
		}
	}
	Check(failures_seen > 60 && failures_seen < 220, "a worn lamp fails now and then");
	Check(out_steps < steps / 10, "and shines most of the time");
	Check(shortest >= 9 && longest <= 81, "each failure lasts 0.05 to 0.4 seconds");
	Check(apart > 0, "two lamps do not fail together");
	Check(TerrainLight::Flicker(40, 61, 12.34) == TerrainLight::Flicker(40, 61, 12.34), "the same clock gives the same light");

	if (failures == 0) {
		std::printf("TerrainLightTest: all checks passed\n");
		return 0;
	}
	std::printf("TerrainLightTest: %d failure(s)\n", failures);
	return 1;
}
