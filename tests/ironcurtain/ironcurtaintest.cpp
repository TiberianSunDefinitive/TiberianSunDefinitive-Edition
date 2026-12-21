#include "ironcurtain.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <limits>

namespace {

int Failures = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-72s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

}

int main()
{
	Check(IronCurtain::DEFAULT_DURATION == 675, "default Iron Curtain duration is 675 frames");
	Check(IronCurtain::DEFAULT_RECHARGE_FRAMES == 9900, "default Iron Curtain recharge is 9900 frames");
	Check(IronCurtain::Clamp_Duration(500) == 500, "positive duration passes through");
	Check(IronCurtain::Clamp_Duration(0) == 0, "zero duration stays zero");
	Check(IronCurtain::Clamp_Duration(-42) == 0, "negative duration clamps to zero");

	Check(IronCurtain::Parse_Recharge_Frames(1.5, 9900) == 1350, "1.5 minutes converts to 1350 frames");
	Check(IronCurtain::Parse_Recharge_Frames(0.0, 9900) == 0, "0.0 minutes sets instant recharge");
	Check(IronCurtain::Parse_Recharge_Frames(-1.0, 9900) == 9900, "negative recharge keeps current value");
	Check(IronCurtain::Parse_Recharge_Frames(std::numeric_limits<double>::quiet_NaN(), 777) == 777, "NaN recharge keeps current value");
	Check(IronCurtain::Parse_Recharge_Frames(std::numeric_limits<double>::infinity(), 777) == 777, "infinite recharge keeps current value");
	Check(IronCurtain::Parse_Recharge_Frames(1e20, 777) == INT_MAX, "huge recharge clamps to INT_MAX");

	for (int r = 0; r <= 1; ++r) {
		for (int p = 0; p <= 1; ++p) {
			for (int b = 0; b <= 1; ++b) {
				for (int f = 0; f <= 1; ++f) {
					bool const expected = (f != 0) || (r == 0 && p != 0 && b != 0);
					Check(IronCurtain::Can_House_Activate(r * 100, p != 0, b != 0, f != 0) == expected, "Can_House_Activate truth table entry");
				}
			}
		}
	}

	Check(IronCurtain::Should_Block_Damage(true, 100, false), "protected positive unforced damage is blocked");
	Check(!IronCurtain::Should_Block_Damage(true, 100, true), "forced damage bypasses protection");
	Check(!IronCurtain::Should_Block_Damage(true, 0, false), "zero damage passes through");
	Check(!IronCurtain::Should_Block_Damage(true, -50, false), "negative healing damage passes through");
	Check(!IronCurtain::Should_Block_Damage(false, 100, false), "unprotected unit takes damage");

	Check(IronCurtain::Should_Auto_Protect(true, false, 50, false, 100, 100, 0.5, true), "auto-protect triggers at exact ConditionYellow");
	Check(IronCurtain::Should_Auto_Protect(true, false, 60, false, 100, 100, 0.5, true), "auto-protect triggers below ConditionYellow");
	Check(!IronCurtain::Should_Auto_Protect(true, false, 49, false, 100, 100, 0.5, true), "auto-protect does not trigger above ConditionYellow");
	Check(!IronCurtain::Should_Auto_Protect(false, false, 60, false, 100, 100, 0.5, true), "non-priority unit does not auto-protect");
	Check(!IronCurtain::Should_Auto_Protect(true, true, 60, false, 100, 100, 0.5, true), "already protected unit does not retrigger");
	Check(!IronCurtain::Should_Auto_Protect(true, false, 60, true, 100, 100, 0.5, true), "forced damage does not auto-protect");
	Check(!IronCurtain::Should_Auto_Protect(true, false, -10, false, 100, 100, 0.5, true), "healing does not auto-protect");
	Check(!IronCurtain::Should_Auto_Protect(true, false, 60, false, 100, 0, 0.5, true), "zero max strength is safe");
	Check(!IronCurtain::Should_Auto_Protect(true, false, 60, false, 0, 100, 0.5, true), "zero strength does not auto-protect");
	Check(!IronCurtain::Should_Auto_Protect(true, false, 60, false, 100, 100, 0.5, false), "unready house does not auto-protect");

	Check(IronCurtain::Activate_Duration(0, 675) == 675, "fresh activation sets duration");
	Check(IronCurtain::Activate_Duration(200, 675) == 675, "longer activation extends remaining");
	Check(IronCurtain::Activate_Duration(900, 675) == 900, "shorter activation never reduces remaining");
	Check(IronCurtain::Activate_Duration(10, 0) == 10, "zero activation keeps existing timer");
	Check(IronCurtain::Tick_Timer(3) == 2 && IronCurtain::Tick_Timer(0) == 0, "timer ticks down and floors at zero");

	int const * tbl = IronCurtain::DEFAULT_PULSE_TABLE.data();
	Check(IronCurtain::Apply_Pulse_Brightness(1000, 0, 8, 50, tbl, 8) == 1000, "inactive pulse returns base brightness");
	Check(IronCurtain::Apply_Pulse_Brightness(1000, 80, 8, 50, nullptr, 0) == 1000, "empty pulse table returns base brightness");
	Check(IronCurtain::Apply_Pulse_Brightness(1000, 80, 0, 50, tbl, 8) == 200, "zero flash rate guards divide-by-zero");
	Check(IronCurtain::Apply_Pulse_Brightness(1000, 16, 8, 50, tbl, 8) == 300, "phase 2 uses -14 * 50 = -700");
	Check(IronCurtain::Apply_Pulse_Brightness(100, 8, 8, 50, tbl, 8) == 0, "pulse brightness clamps low at 0");
	int const bright_tbl[1] = {50};
	Check(IronCurtain::Apply_Pulse_Brightness(1500, 8, 8, 50, bright_tbl, 1) == 2000, "pulse brightness clamps high at 2000");

	auto d1 = IronCurtain::Decide_Trigger_Action(true, 0, true, true, false);
	Check(d1.Outcome == IronCurtain::TriggerOutcome::Applied && d1.ShouldRestartRecharge && d1.ShouldProtectAttached, "ready trigger applies and restarts recharge");
	auto d2 = IronCurtain::Decide_Trigger_Action(true, 50, true, true, false);
	Check(d2.Outcome == IronCurtain::TriggerOutcome::RefusedNotReady && !d2.ShouldRestartRecharge && !d2.ShouldProtectAttached, "recharging trigger refuses without restart");
	auto d3 = IronCurtain::Decide_Trigger_Action(true, 50, false, false, true);
	Check(d3.Outcome == IronCurtain::TriggerOutcome::Applied && d3.ShouldRestartRecharge && d3.ShouldProtectAttached, "forced trigger bypasses checks and restarts recharge");
	auto d4 = IronCurtain::Decide_Trigger_Action(false, 0, false, false, false);
	Check(d4.Outcome == IronCurtain::TriggerOutcome::RefusedNoHouse && !d4.ShouldRestartRecharge && !d4.ShouldProtectAttached, "no-house unforced trigger refuses safely");
	auto d5 = IronCurtain::Decide_Trigger_Action(false, 0, false, false, true);
	Check(d5.Outcome == IronCurtain::TriggerOutcome::Applied && !d5.ShouldRestartRecharge && d5.ShouldProtectAttached, "no-house forced trigger applies without recharge");

	std::printf("\n%s (%d failures)\n", Failures == 0 ? "PASSED" : "FAILED", Failures);
	return(Failures == 0 ? 0 : 1);
}
