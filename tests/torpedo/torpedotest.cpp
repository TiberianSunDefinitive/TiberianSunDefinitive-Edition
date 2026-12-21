#include "torpedo.h"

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
	// Firing restriction.
	Check(Torpedo::Can_Fire_At_Land(false, false), "ordinary projectile fires at land");
	Check(Torpedo::Can_Fire_At_Land(false, true), "ordinary projectile fires at water");
	Check(!Torpedo::Can_Fire_At_Land(true, false), "torpedo refused on land");
	Check(Torpedo::Can_Fire_At_Land(true, true), "torpedo allowed on water");

	// Automatic target filtering keeps team exception.
	Check(Torpedo::Allows_Auto_Target(false, false, false), "ordinary projectile auto-targets land solo");
	Check(Torpedo::Allows_Auto_Target(true, true, false), "torpedo auto-targets water solo");
	Check(!Torpedo::Allows_Auto_Target(true, false, false), "torpedo skips land solo");
	Check(Torpedo::Allows_Auto_Target(true, false, true), "torpedo keeps team exception for land target");

	// 2D subcell center distance ignores full cell offset and Z.
	Check(Torpedo::Subcell_Center_Distance_2D(128, 128, CELL, CELL) == 0, "exact cell center distance is 0");
	Check(Torpedo::Subcell_Center_Distance_2D(CELL * 10 + 128, CELL * 5 + 128, CELL, CELL) == 0, "offset cell center distance is 0");
	Check(Torpedo::Subcell_Center_Distance_2D(CELL * 2 + 128 + 30, CELL * 3 + 128 + 40, CELL, CELL) == 50, "3-4-5 subcell offset is 50");
	Check(Torpedo::Subcell_Center_Distance_2D(CELL + 0, CELL + 128, CELL, CELL) == 128, "edge midpoint distance is 128");

	// Non-torpedo never triggers forced torpedo explosion.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(false, false, true, 0, true, false, true, true, 0, CELL);
		Check(!r.Explode && r.Snap == Torpedo::DetonationSnap::None, "non-torpedo untouched");
	}

	// Open water with no objects keeps flying.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(true, true, false, 0, false, false, false, false, 0, CELL);
		Check(!r.Explode && r.Snap == Torpedo::DetonationSnap::None, "open water keeps travelling");
	}

	// Leaving water explodes without snapping.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(true, false, false, 0, false, false, false, false, 0, CELL);
		Check(r.Explode && r.Snap == Torpedo::DetonationSnap::None, "land exit explodes with no snap");
	}

	// Meeting a bridge over water explodes and snaps to cell center.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(true, true, true, 200, false, false, false, false, 0, CELL);
		Check(r.Explode && r.Snap == Torpedo::DetonationSnap::CellCenter, "bridge snaps to cell center");
	}

	// Same-cell close enemy (< CELL/3) explodes without snapping.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3 - 1, true, false, false, false, CELL * 3, CELL);
		Check(r.Explode && r.Snap == Torpedo::DetonationSnap::None, "close same-cell enemy (< CELL/3) explodes");
	}

	// Same-cell close ally at far distance is ignored.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(true, true, false, 0, true, true, false, false, CELL * 3, CELL);
		Check(!r.Explode, "same-cell ally ignored when not target");
	}

	// Same-cell TarCom (even if ally or far) snaps to TargetCoord for units and CellCenter for buildings.
	{
		auto const unit = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 2, true, true, true, false, CELL * 4, CELL);
		Check(unit.Explode && unit.Snap == Torpedo::DetonationSnap::TargetCoord, "unit TarCom snaps to TargetCoord");
		auto const bldg = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 2, true, true, true, true, CELL * 4, CELL);
		Check(bldg.Explode && bldg.Snap == Torpedo::DetonationSnap::CellCenter, "building TarCom snaps to CellCenter");
	}

	// Proximity check within 2 cells (strictly < 2 * CELL).
	{
		auto const near_enemy = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3, true, false, false, false, CELL * 2 - 1, CELL);
		Check(near_enemy.Explode && near_enemy.Snap == Torpedo::DetonationSnap::TargetCoord, "enemy < 2 cells explodes at TargetCoord");
		auto const near_bldg = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3, true, false, false, true, CELL * 2 - 1, CELL);
		Check(near_bldg.Explode && near_bldg.Snap == Torpedo::DetonationSnap::CellCenter, "enemy building < 2 cells explodes at CellCenter");
		auto const edge_enemy = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3, true, false, false, false, CELL * 2, CELL);
		Check(!edge_enemy.Explode, "enemy at exact 2 cells does not trigger proximity");
		auto const far_enemy = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3, true, false, false, false, CELL * 2 + 10, CELL);
		Check(!far_enemy.Explode, "enemy beyond 2 cells ignored");
		auto const near_ally = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3, true, true, false, false, 10, CELL);
		Check(!near_ally.Explode, "close ally ignored");
	}

	// Payback == nullptr treated by caller as non-ally (cell_techno_is_ally == false) explodes.
	{
		auto const r = Torpedo::Evaluate_Forced_Explosion(true, true, false, CELL / 3, true, false, false, false, 50, CELL);
		Check(r.Explode && r.Snap == Torpedo::DetonationSnap::TargetCoord, "unowned torpedo hits techno");
	}

	if (failures == 0) {
		std::printf("TorpedoTest: all checks passed\n");
		return 0;
	}
	std::printf("TorpedoTest: %d failure(s)\n", failures);
	return 1;
}
