#include "combatspread.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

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

bool Near(double a, double b, double eps = 1e-6)
{
	return std::fabs(a - b) <= eps;
}

}

int main()
{
	double const nan = std::numeric_limits<double>::quiet_NaN();
	double const inf = std::numeric_limits<double>::infinity();

	// Sanitization and legacy fallback (#310).
	Check(!CombatSpread::Use_Cell_Spread(-1.0), "CellSpread=-1 uses legacy Spread");
	Check(!CombatSpread::Use_Cell_Spread(-0.01), "negative CellSpread uses legacy Spread");
	Check(CombatSpread::Sanitize_Cell_Spread(nan) == -1.0, "NaN CellSpread sanitizes to -1");
	Check(CombatSpread::Sanitize_Cell_Spread(inf) == -1.0, "Inf CellSpread sanitizes to -1");
	Check(CombatSpread::Use_Cell_Spread(0.0), "CellSpread=0 enables CellSpread");
	Check(CombatSpread::Use_Cell_Spread(2.5), "CellSpread=2.5 enables CellSpread");
	Check(Near(CombatSpread::Sanitize_Percent_At_Max(-0.5), 1.0), "negative PercentAtMax defaults to 1.0");
	Check(Near(CombatSpread::Sanitize_Percent_At_Max(nan), 1.0), "NaN PercentAtMax defaults to 1.0");
	Check(Near(CombatSpread::Sanitize_Chance(1.5), 1.0), "chance > 1 clamps to 1");
	Check(Near(CombatSpread::Sanitize_Chance(-0.2), 0.0), "chance < 0 clamps to 0");
	Check(Near(CombatSpread::Sanitize_Chance(nan), 0.0), "NaN chance clamps to 0");

	// Range and search radius.
	Check(CombatSpread::Range_Leptons(-1.0, CELL) == 384, "legacy range is 1.5 cells");
	Check(CombatSpread::Range_Leptons(0.0, CELL) == 0, "CellSpread=0 range is 0");
	Check(CombatSpread::Range_Leptons(2.5, CELL) == 640, "CellSpread=2.5 range is 640");
	Check(CombatSpread::Search_Cell_Radius(0, CELL) == 0, "range 0 searches radius 0");
	Check(CombatSpread::Search_Cell_Radius(1, CELL) == 1, "range 1 searches radius 1");
	Check(CombatSpread::Search_Cell_Radius(256, CELL) == 1, "range 256 searches radius 1");
	Check(CombatSpread::Search_Cell_Radius(257, CELL) == 2, "range 257 searches radius 2");
	Check(CombatSpread::Search_Cell_Radius(640, CELL) == 3, "range 640 searches radius 3");

	// CellSpread linear falloff, PercentAtMax, truncation, MinDamage, MaxDamage.
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 0, 1.0) == 100, "PercentAtMax=1.0 keeps full damage");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 0, 0.5) == 100, "center damage at PercentAtMax=0.5 is full");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 256, 0.5) == 75, "midpoint damage at PercentAtMax=0.5 is 75");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 512, 0.5) == 50, "edge damage at PercentAtMax=0.5 is 50");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 256, 0.25) == 62, "truncation rounding 62.5 -> 62");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 512, 0.0) == 0, "PercentAtMax=0.0 reaches 0 at edge");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 512, 700, 0.0) == 0, "past edge clamps to 0");
	Check(CombatSpread::Scale_Damage_By_Cell_Spread(100, 0, 0, 0.0) == 100, "zero radius keeps full damage");
	Check(CombatSpread::Apply_Cell_Spread_Damage(100, 2.0, 0.5, 0.5, 512, CELL, 1, 1000) == 25, "armor applied after falloff");
	Check(CombatSpread::Apply_Cell_Spread_Damage(100, 2.0, 0.0, 1.0, 512, CELL, 5, 1000) == 5, "MinDamage floor enforced");
	Check(CombatSpread::Apply_Cell_Spread_Damage(2000, 2.0, 1.0, 1.0, 0, CELL, 1, 1000) == 1000, "MaxDamage cap enforced");

	// Multi-cell building nearest occupied cell distance helper.
	int const dists[] = {700, 210, 480};
	Check(CombatSpread::Nearest_Occupied_Cell_Distance(3, [&](int i) { return dists[i]; }, 999) == 210, "nearest occupied cell picked");
	Check(CombatSpread::Nearest_Occupied_Cell_Distance(0, [&](int) { return 1; }, 999) == 999, "empty occupy list uses fallback");

	// Cell smudge/anim chances (#313): zero chances invoke RNG zero times.
	{
		int rolls = 0;
		auto const out = CombatSpread::Evaluate_Cell_Effects(0.0, 0.0, 0.0, true, [&](double) {
			rolls++;
			return true;
		});
		Check(!out.SpawnScorch && !out.SpawnCrater && !out.SpawnAnim, "zero chances spawn nothing");
		Check(rolls == 0, "zero chances consume zero RNG calls");
	}

	// Scorch excludes crater, anim rolls independently.
	{
		std::vector<double> seen;
		auto const out = CombatSpread::Evaluate_Cell_Effects(0.5, 0.8, 0.3, true, [&](double p) {
			seen.push_back(p);
			return true;
		});
		Check(out.SpawnScorch && !out.SpawnCrater && out.SpawnAnim, "scorch blocks crater, anim still rolls");
		Check(seen.size() == 2 && Near(seen[0], 0.5) && Near(seen[1], 0.3), "exactly scorch and anim rolled");
	}

	// Crater rolls when scorch misses.
	{
		std::vector<double> seen;
		int idx = 0;
		auto const out = CombatSpread::Evaluate_Cell_Effects(0.5, 0.8, 0.3, true, [&](double p) {
			seen.push_back(p);
			return (idx++ == 1);
		});
		Check(!out.SpawnScorch && out.SpawnCrater && !out.SpawnAnim, "crater spawns when scorch misses");
		Check(seen.size() == 3, "scorch, crater, and anim all rolled");
	}

	// Empty anim candidate list skips anim RNG roll.
	{
		int rolls = 0;
		auto const out = CombatSpread::Evaluate_Cell_Effects(0.0, 0.0, 0.9, false, [&](double) {
			rolls++;
			return true;
		});
		Check(!out.SpawnAnim && rolls == 0, "empty anim list skips RNG");
	}

	// Chance falloff and zero-radius behavior.
	Check(Near(CombatSpread::Effective_Cell_Chance(0.8, 512, 0, 0.25), 0.8), "chance at center is full");
	Check(Near(CombatSpread::Effective_Cell_Chance(0.8, 512, 256, 0.25), 0.5), "chance at midpoint falls linearly");
	Check(Near(CombatSpread::Effective_Cell_Chance(0.8, 512, 512, 0.25), 0.2), "chance at edge matches PercentAtMax");
	Check(Near(CombatSpread::Effective_Cell_Chance(0.8, 0, 0, 0.0), 0.8), "zero radius keeps full chance");
	Check(Near(CombatSpread::Effective_Cell_Chance(0.0, 512, 0, 0.0), 0.0), "zero base chance stays 0");
	Check(Near(CombatSpread::Effective_Cell_Chance(nan, 512, 0, 1.0), 0.0), "NaN base chance stays 0");

	// SnapToCellCenter (#314) aligns XY and preserves Z.
	{
		int x1 = CELL * 5 + 10;
		int y1 = CELL * 8 + 20;
		int x2 = CELL * 5 + 250;
		int y2 = CELL * 8 + 240;
		CombatSpread::Snap_XY_To_Cell_Center(x1, y1, CELL, CELL);
		CombatSpread::Snap_XY_To_Cell_Center(x2, y2, CELL, CELL);
		Check(x1 == CELL * 5 + 128 && y1 == CELL * 8 + 128, "first point snaps to cell center");
		Check(x1 == x2 && y1 == y2, "different points in same cell snap identically");
	}

	// Volumetric (#315) matrix.
	Check(!CombatSpread::Should_Collect_Airborne(false, 100, 99), "non-volumetric below ground skips air");
	Check(!CombatSpread::Should_Collect_Airborne(false, 100, 100), "non-volumetric at ground skips air");
	Check(CombatSpread::Should_Collect_Airborne(false, 100, 101), "non-volumetric above ground collects air");
	Check(CombatSpread::Should_Collect_Airborne(true, 100, 99), "volumetric below ground collects air");
	Check(CombatSpread::Should_Collect_Airborne(true, 100, 100), "volumetric at ground collects air");
	Check(CombatSpread::Should_Collect_Airborne(true, 100, 101), "volumetric above ground collects air");

	// Aircraft distance halving & explosion edge boundary (#319).
	Check(CombatSpread::Scale_Aircraft_Distance(300, true, false, false) == 150, "legacy halves landed aircraft");
	Check(CombatSpread::Scale_Aircraft_Distance(300, true, true, false) == 150, "legacy halves airborne aircraft");
	Check(CombatSpread::Scale_Aircraft_Distance(300, true, false, true) == 300, "airborne-only leaves landed aircraft unhalved");
	Check(CombatSpread::Scale_Aircraft_Distance(300, true, true, true) == 150, "airborne-only halves airborne aircraft");
	Check(CombatSpread::Scale_Aircraft_Distance(300, false, true, false) == 300, "non-aircraft never halved");
	Check(CombatSpread::Scale_Aircraft_Distance(300, false, true, true) == 300, "non-aircraft never halved airborne-only");

	Check(CombatSpread::Within_Explosion_Range(383, 384, false, false), "strict accepts < range");
	Check(!CombatSpread::Within_Explosion_Range(384, 384, false, false), "strict rejects == range");
	Check(!CombatSpread::Within_Explosion_Range(385, 384, false, false), "strict rejects > range");
	Check(CombatSpread::Within_Explosion_Range(384, 384, false, true), "inclusive accepts == range");
	Check(!CombatSpread::Within_Explosion_Range(385, 384, false, true), "inclusive rejects > range");
	Check(CombatSpread::Within_Explosion_Range(384, 384, true, false), "CellSpread accepts == range");
	Check(!CombatSpread::Within_Explosion_Range(385, 384, true, false), "CellSpread rejects > range");

	if (failures == 0) {
		std::printf("CombatSpreadTest: all checks passed\n");
		return 0;
	}
	std::printf("CombatSpreadTest: %d failure(s)\n", failures);
	return 1;
}
