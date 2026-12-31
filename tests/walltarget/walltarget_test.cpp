#include "walltarget.h"

#include <cstdio>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

}

int main()
{
	using namespace WallTarget;

	// Owner index bounds
	Expect(!Owner_Index_Valid(-1, 4), "negative owner invalid");
	Expect(!Owner_Index_Valid(-100, 4), "far negative owner invalid");
	Expect(Owner_Index_Valid(0, 4), "index 0 valid");
	Expect(Owner_Index_Valid(3, 4), "last index valid");
	Expect(!Owner_Index_Valid(4, 4), "count index invalid");
	Expect(!Owner_Index_Valid(0, 0), "empty house array invalid");

	// Wall destruction rules including null warhead
	Expect(!Can_Destroy_Wall(false, true, true, true), "null warhead cannot destroy wall");
	Expect(!Can_Destroy_Wall(false, false, false, false), "null warhead false");
	Expect(Can_Destroy_Wall(true, true, false, false), "Wall=yes destroys concrete wall");
	Expect(Can_Destroy_Wall(true, true, false, true), "Wall=yes destroys wood wall");
	Expect(!Can_Destroy_Wall(true, false, false, false), "Wall=no cannot destroy concrete wall");
	Expect(!Can_Destroy_Wall(true, false, false, true), "Wall=no Wood=no cannot destroy wood wall");
	Expect(Can_Destroy_Wall(true, false, true, true), "Wood=yes destroys wood wall");
	Expect(!Can_Destroy_Wall(true, false, true, false), "Wood=yes cannot destroy non-wood wall");

	// Firing layer checks including null weapon and null bullet
	Expect(!Can_Fire_At_Layer(false, true, true, true, true, false), "null weapon rejected");
	Expect(!Can_Fire_At_Layer(true, false, true, true, true, false), "null bullet rejected for air");
	Expect(!Can_Fire_At_Layer(true, false, true, true, false, true), "null bullet rejected for ground");
	Expect(!Can_Fire_At_Layer(true, false, true, true, false, false), "null bullet rejected even neither");
	Expect(!Can_Fire_At_Layer(true, true, false, true, true, false), "ground-only rejects air target");
	Expect(Can_Fire_At_Layer(true, true, true, false, true, false), "AA-only accepts air target");
	Expect(!Can_Fire_At_Layer(true, true, true, false, false, true), "AA-only rejects ground target");
	Expect(Can_Fire_At_Layer(true, true, false, true, false, true), "ground-only accepts ground target");
	Expect(Can_Fire_At_Layer(true, true, true, true, true, true), "dual-layer accepts both");
	Expect(Can_Fire_At_Layer(true, true, false, false, false, false), "neither air nor ground allowed if bullet exists");

	// Cell wall targeting matrix
	Expect(Can_Target_Wall_Cell(true, true, false, false, true, false, false, false, false), "Ctrl overrides null warhead");
	Expect(Can_Target_Wall_Cell(false, false, false, false, false, false, false, false, false), "no overlay targets normally");
	Expect(Can_Target_Wall_Cell(false, true, true, false, true, false, false, false, false), "veinhole monster overrides wall/warhead");
	Expect(!Can_Target_Wall_Cell(false, true, false, true, true, false, true, true, true), "hostile wall with null warhead refused");
	Expect(!Can_Target_Wall_Cell(false, true, false, false, true, true, true, true, true), "allied/neutral/invalid owner wall refused");
	Expect(!Can_Target_Wall_Cell(false, true, false, true, false, true, true, true, true), "non-wall overlay refused without ctrl/vein");
	Expect(Can_Target_Wall_Cell(false, true, false, true, true, true, true, false, false), "hostile wall with Wall=yes targeted");
	Expect(Can_Target_Wall_Cell(false, true, false, true, true, true, false, true, true), "hostile wood wall with Wood=yes targeted");
	Expect(!Can_Target_Wall_Cell(false, true, false, true, true, true, false, true, false), "hostile concrete wall with Wood=yes refused");

	// Anti_Armor / Anti_Infantry evaluation guard
	Expect(!Can_Evaluate_Anti_Value(false, true, true, true, 60), "null weapon skipped");
	Expect(!Can_Evaluate_Anti_Value(true, false, true, true, 60), "null bullet skipped");
	Expect(!Can_Evaluate_Anti_Value(true, true, false, true, 60), "null warhead skipped");
	Expect(!Can_Evaluate_Anti_Value(true, true, true, false, 60), "non-AG weapon skipped");
	Expect(!Can_Evaluate_Anti_Value(true, true, true, true, 0), "ROF 0 skipped");
	Expect(!Can_Evaluate_Anti_Value(true, true, true, true, -5), "negative ROF skipped");
	Expect(Can_Evaluate_Anti_Value(true, true, true, true, 60), "valid AG weapon evaluated");

	// House bit test bounds (#102)
	Expect(!Can_House_Bit_Test(-1), "negative house id rejected for bit test");
	Expect(!Can_House_Bit_Test(-100), "far negative house id rejected for bit test");
	Expect(Can_House_Bit_Test(0), "house id 0 valid for bit test");
	Expect(Can_House_Bit_Test(31), "house id 31 valid for bit test");
	Expect(!Can_House_Bit_Test(32), "house id 32 rejected for bit test");
	Expect(!Can_House_Bit_Test(100), "house id 100 rejected for bit test");

	// Wall weapon evaluation guard (#102)
	Expect(!Can_Evaluate_Wall_Weapon(false, true, true, true, true), "null weapon cannot evaluate wall");
	Expect(!Can_Evaluate_Wall_Weapon(true, false, true, true, true), "null warhead cannot evaluate wall");
	Expect(!Can_Evaluate_Wall_Weapon(true, true, false, true, true), "non-wall-destroyer cannot evaluate wall");
	Expect(!Can_Evaluate_Wall_Weapon(true, true, true, true, false), "non-AG bullet cannot evaluate wall");
	Expect(Can_Evaluate_Wall_Weapon(true, true, true, true, true), "AG wall-destroyer can evaluate wall");
	Expect(Can_Evaluate_Wall_Weapon(true, true, true, false, false), "null bullet falls back to warhead wall flag");

	// Cell-as-ground and weapon-layer helpers (Build 2 B2-01)
	Expect(!Target_On_Ground(false, false), "neither ground nor cell stays false");
	Expect(Target_On_Ground(true, false), "ground object counts as ground");
	Expect(Target_On_Ground(false, true), "bare cell counts as ground");
	Expect(!Weapon_May_Hit_Layer(false, false, true, true, true, false, false, true), "missing weapon cannot hit cell");
	Expect(!Weapon_May_Hit_Layer(true, false, true, true, false, false, false, true), "AA-only rejects bare cell");
	Expect(Weapon_May_Hit_Layer(true, false, true, false, true, false, false, true), "ground-only accepts bare cell");
	Expect(!Weapon_May_Hit_Layer(true, false, true, false, true, true, false, false), "ground-only rejects flyer");
	Expect(Weapon_May_Hit_Layer(true, false, true, true, false, true, false, false), "AA-only accepts flyer");
	Expect(Weapon_May_Hit_Layer(true, true, false, false, false, false, true, false), "spawner without bullet stays allowed");
	Expect(!May_Never_Hit_Slots(true, true, false, false, false, false, false, false), "hunter-seeker exempt");
	Expect(!May_Never_Hit_Slots(false, false, false, false, false, false, false, false), "unarmed unit never flagged");
	Expect(May_Never_Hit_Slots(false, true, false, false, false, false, false, false), "ground-only armed unit cannot hit flyer");
	Expect(May_Never_Hit_Slots(false, true, false, false, false, false, true, true), "independent tertiary slot ignored");
	Expect(!May_Never_Hit_Slots(false, true, false, false, false, true, true, true), "dependent tertiary AA slot allows hitting flyer");

	return(failures == 0 ? 0 : 1);
}
