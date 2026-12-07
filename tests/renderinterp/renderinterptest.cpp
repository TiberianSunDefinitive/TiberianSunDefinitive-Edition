#include "framesmooth.h"
#include "rtti.hh"
#include "shaderfx.h"

#include <cstdio>
#include <cstdlib>

namespace {

int _failures = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		_failures++;
	}
}

void Test_Is_Interpolated_Kind()
{
	Check(!FrameSmooth::Is_Interpolated_Kind(RTTI_INFANTRY), "infantry is not motion-interpolated");
	Check(FrameSmooth::Is_Interpolated_Kind(RTTI_UNIT), "units are motion-interpolated");
	Check(FrameSmooth::Is_Interpolated_Kind(RTTI_AIRCRAFT), "aircraft are motion-interpolated");
	Check(FrameSmooth::Is_Interpolated_Kind(RTTI_BULLET), "bullets are motion-interpolated");
	Check(!FrameSmooth::Is_Interpolated_Kind(RTTI_BUILDING), "buildings are not motion-interpolated");
	Check(!FrameSmooth::Is_Interpolated_Kind(RTTI_TERRAIN), "terrain is not motion-interpolated");
	Check(!FrameSmooth::Is_Interpolated_Kind(RTTI_ANIM), "anims are not motion-interpolated");
	Check(!FrameSmooth::Is_Interpolated_Kind(RTTI_NONE), "none is not motion-interpolated");
}

void Test_Classify_Shell()
{
	// Direct projectile matches (also covers mid-flight save/load when firer/weapon are null).
	Check(ShaderFX::Classify_Shell("Ballistic", false, true, false, false, nullptr, false, false, false, false, nullptr) == 1,
		"Ballistic projectile classifies as Arty shell (1)");
	Check(ShaderFX::Classify_Shell("Ballistic2", false, true, false, false, nullptr, false, false, false, false, nullptr) == 2,
		"Ballistic2 projectile classifies as Juggernaut shell (2)");
	Check(ShaderFX::Classify_Shell("ballistic", false, false, false, false, nullptr, false, false, false, false, nullptr) == 1,
		"Ballistic match is case-insensitive");
	Check(ShaderFX::Classify_Shell("BALLISTIC2", false, false, false, false, nullptr, false, false, false, false, nullptr) == 2,
		"Ballistic2 match is case-insensitive");

	// Invisible projectiles are never shader-drawn.
	Check(ShaderFX::Classify_Shell("Ballistic", true, true, true, false, "ART2", false, false, true, false, "155mm") == 0,
		"Invisible Ballistic shell is ignored");
	Check(ShaderFX::Classify_Shell("Ballistic2", true, true, false, true, "DJUGG", false, true, false, false, "Jugg90mm") == 0,
		"Invisible Ballistic2 shell is ignored");

	// Deployed buildings (GAARTY, DJUGG) and mobile units (ART2, JUGG) via weapon or unit/building attributes.
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, false, true, "GAARTY", true, false, false, false, "155mm") == 1,
		"Deployed GAARTY building 155mm classifies as Arty shell (1)");
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, true, false, "ART2", false, false, true, false, "155mm") == 1,
		"Mobile ART2 unit 155mm classifies as Arty shell (1)");
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, false, true, "GAARTY", false, false, false, false, "AltWeapon") == 1,
		"GAARTY INI name fallback classifies as Arty shell (1)");
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, true, false, "ART2MOD", false, false, true, false, "AltWeapon") == 1,
		"DeploysInto artillery flag classifies as Arty shell (1)");

	Check(ShaderFX::Classify_Shell("CustomArc", false, true, false, true, "DJUGG", false, true, false, false, "Jugg90mm") == 2,
		"Deployed DJUGG building Jugg90mm classifies as Juggernaut shell (2)");
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, true, false, "JUGG", false, false, false, true, "Jugg90mm") == 2,
		"Mobile JUGG unit Jugg90mm classifies as Juggernaut shell (2)");
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, false, true, "DJUGG", false, false, false, false, "AltWeapon") == 2,
		"DJUGG INI name fallback classifies as Juggernaut shell (2)");
	Check(ShaderFX::Classify_Shell("CustomArc", false, true, true, false, "JUGGMOD", false, false, false, true, "AltWeapon") == 2,
		"DeploysInto Juggernaut flag classifies as Juggernaut shell (2)");

	// Unrelated projectiles stay 0.
	Check(ShaderFX::Classify_Shell("HVR", false, false, true, false, "HVR", false, false, false, false, "HoverMissile") == 0,
		"Hover missile does not classify as ballistic shell");
	Check(ShaderFX::Classify_Shell("Cannon", false, false, true, false, "TNK", false, false, false, false, "90mm") == 0,
		"Direct cannon shell returns 0");
	Check(ShaderFX::Classify_Shell("Lobbed", false, true, true, false, "GREN", false, false, false, false, "Grenade") == 0,
		"Other arcing weapons return 0");
	Check(ShaderFX::Classify_Shell("Normal", false, false, false, true, "GAARTY", true, false, false, false, "155mm") == 0,
		"Non-arcing non-Ballistic shell from GAARTY returns 0");
}

void Test_Is_Underground_Or_Buried()
{
	Check(ShaderFX::Is_Underground_Or_Buried(true, -80), "underground layer with negative AGL is suppressed");
	Check(ShaderFX::Is_Underground_Or_Buried(true, 0), "underground layer with zero AGL is suppressed");
	Check(ShaderFX::Is_Underground_Or_Buried(true, 16), "underground layer with positive AGL is suppressed");
	Check(ShaderFX::Is_Underground_Or_Buried(false, -1), "buried height (< 0 AGL) on ground layer is suppressed");
	Check(ShaderFX::Is_Underground_Or_Buried(false, -50), "surfacing height (< 0 AGL) is still suppressed");
	Check(!ShaderFX::Is_Underground_Or_Buried(false, 0), "surface unit at 0 AGL is allowed");
	Check(!ShaderFX::Is_Underground_Or_Buried(false, 16), "slightly elevated ground unit is allowed");
}

}  // namespace

int main()
{
	Test_Is_Interpolated_Kind();
	Test_Classify_Shell();
	Test_Is_Underground_Or_Buried();
	if (_failures != 0) {
		std::printf("%d test(s) failed\n", _failures);
		return EXIT_FAILURE;
	}
	std::printf("renderinterp tests passed\n");
	return EXIT_SUCCESS;
}
