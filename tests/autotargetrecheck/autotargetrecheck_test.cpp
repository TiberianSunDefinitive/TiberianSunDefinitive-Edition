#include "autotarget.h"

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

AutoTarget::TargetContext Base_Legal_Context()
{
	AutoTarget::TargetContext ctx;
	ctx.HasTarget = true;
	ctx.TargetOnGround = true;
	ctx.RequireRange = false;
	ctx.Primary.Equipped = true;
	ctx.Primary.AntiGround = true;
	ctx.Primary.InRange = false;
	return ctx;
}

}

int main()
{
	using namespace AutoTarget;

	// Staggered cadence fires exactly once per PERIODIC_RECHECK_INTERVAL for each ID
	int const ids[] = { 0, 1, 7, 14, 15, 1024 };
	for (int id : ids) {
		int hits = 0;
		for (unsigned frame = 0; frame < PERIODIC_RECHECK_INTERVAL; ++frame) {
			if (Should_Run_Periodic_Recheck(frame, id, true, false, false)) {
				++hits;
			}
		}
		Expect(hits == 1, "staggered recheck hits exactly once per interval");
	}

	// Negative object ID uses zero offset safely
	Expect(Should_Run_Periodic_Recheck(0u, -5, true, false, false), "negative id offset 0 matches frame 0");
	Expect(!Should_Run_Periodic_Recheck(1u, -5, true, false, false), "negative id offset 0 skips frame 1");

	// Guard conditions skip periodic recheck
	Expect(!Should_Run_Periodic_Recheck(0u, 0, false, false, false), "no target skips recheck");
	Expect(!Should_Run_Periodic_Recheck(0u, 0, true, true, false), "player attack keeps target");
	Expect(!Should_Run_Periodic_Recheck(0u, 0, true, false, true), "exempt mission skips recheck");

	// Exempt mission helper
	Expect(!Is_Exempt_Mission(false, false, false), "ordinary mission not exempt");
	Expect(Is_Exempt_Mission(true, false, false), "capture exempt");
	Expect(Is_Exempt_Mission(false, true, false), "sabotage exempt");
	Expect(Is_Exempt_Mission(false, false, true), "unload exempt");

	// Legal target survives out-of-range (approach / reload / busy) when RequireRange is false
	{
		TargetContext ctx = Base_Legal_Context();
		Expect(Can_Retain_Auto_Target(ctx), "legal target survives out-of-range periodic check");
		ctx.RequireRange = true;
		Expect(!Can_Retain_Auto_Target(ctx), "out-of-range dropped when RequireRange is true");
	}

	// Lasting permission loss drops target
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.Truce = true;
		Expect(!Can_Retain_Auto_Target(ctx), "truce drops auto target");
	}
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.UnsensedCloak = true;
		Expect(!Can_Retain_Auto_Target(ctx), "unsensed cloak drops auto target");
	}
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.HealedFriendly = true;
		Expect(!Can_Retain_Auto_Target(ctx), "healed friendly drops auto target");
	}
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.IonStormActive = true;
		ctx.Primary.IonSensitive = true;
		Expect(!Can_Retain_Auto_Target(ctx), "ion storm drops ion-sensitive primary target");
		ctx.Secondary.Equipped = true;
		ctx.Secondary.AntiGround = true;
		ctx.Secondary.IonSensitive = false;
		Expect(Can_Retain_Auto_Target(ctx), "non-ion-sensitive secondary keeps target during ion storm");
	}
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.TargetOnGround = false;
		ctx.TargetInAir = true;
		ctx.Primary.AntiAir = false;
		Expect(!Can_Retain_Auto_Target(ctx), "ground-only weapon drops air target");
		ctx.CheckTertiary = true;
		ctx.Tertiary.Equipped = true;
		ctx.Tertiary.AntiAir = true;
		Expect(Can_Retain_Auto_Target(ctx), "AA tertiary keeps air target");
	}
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.Primary.AntiGround = false;
		ctx.Primary.AntiAir = true;
		Expect(!Can_Retain_Auto_Target(ctx), "AA-only weapon drops ground target");
	}

	// Explicit player attack overrides lasting restrictions
	{
		TargetContext ctx = Base_Legal_Context();
		ctx.KeepsPlayerAttack = true;
		ctx.Truce = true;
		ctx.UnsensedCloak = true;
		ctx.IonStormActive = true;
		ctx.Primary.IonSensitive = true;
		Expect(Can_Retain_Auto_Target(ctx), "player attack preserved");
	}

	return failures == 0 ? 0 : 1;
}
