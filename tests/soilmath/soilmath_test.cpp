/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Soil collapse and raise helpers (soilmath.h): looks by cause, the old surface's drop, the heave and settle, the dust bank.

#include "soilmath.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace SoilMath;

	Check(Mean_Level(3, 0) == 3.0f, "a flat cell's mean is its height");
	Check(Mean_Level(3, 1) == 3.5f, "a standard ramp lifts the mean by half a level");
	Check(Mean_Level(3, 5) == 3.25f && Mean_Level(3, 9) == 3.75f, "outside and inside corners lift a quarter and three quarters");
	Check(Mean_Level(3, 13) == 4.0f, "a steep ramp lifts it by a level");
	Check(Mean_Level(2, 99) == 2.0f && Mean_Level(2, -1) == 2.0f, "a ramp outside the table counts as flat");

	Check(Corner_Mask(10, 0, 9, 0) == 15, "full crater floor cell marks all four corners");
	Check(Corner_Mask(10, 0, 9, 9) == 1, "one-corner crater rim (10.0 -> 9.75) marks only the dropped corner");
	Check(Corner_Mask(10, 0, 9, 1) == 9, "two-corner crater wall marks only the two dropped corners");
	Check(Corner_Mask(10, 0, 10, 0) == 15, "unchanged fallback returns full mask");

	bool ghost_flags_ok = true;
	for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
		for (int qv = 0; qv <= CliffMath::Look::Q_STEPS; ++qv) {
			float const sf = Soil_Ghost_Flag(k, qv);
			int dk = -1, dq = -1;
			bool is_soil = false;
			ghost_flags_ok = ghost_flags_ok && sf <= 16777216.0f && Soil_Ghost_Decode(sf, dk, dq, is_soil) && is_soil && dk == k && dq == qv;
			float const cf = CliffMath::Ghost_Flag(k, qv);
			ghost_flags_ok = ghost_flags_ok && Soil_Ghost_Decode(cf, dk, dq, is_soil) && !is_soil && dk == k && dq == qv;
		}
	}
	Check(ghost_flags_ok, "soil and cliff ghost flags round-trip exactly in 24-bit float integers");

	Check(Look_Of(CAUSE_EXPLOSION, 4.0f, 3.0f) == LOOK_COLLAPSE, "a crater that lowers the ground collapses");
	Check(Look_Of(CAUSE_STORM, 4.0f, 3.75f) == LOOK_COLLAPSE, "a storm bolt's crater collapses");
	Check(Look_Of(CAUSE_METEOR, 4.0f, 3.5f) == LOOK_COLLAPSE, "a meteor's crater collapses");
	Check(Look_Of(CAUSE_EXPLOSION, 3.0f, 3.5f) == LOOK_RAISE, "ground that rises gets the raise look");
	Check(Look_Of(CAUSE_LEVEL, 3.0f, 4.0f) == LOOK_RAISE, "levelling up settles");
	Check(Look_Of(CAUSE_LEVEL, 4.0f, 3.0f) == LOOK_RAISE, "levelling down settles too");
	Check(std::string_view(Cause_Name(CAUSE_STORM)) == "storm" && std::string_view(Cause_Name(CAUSE_LEVEL)) == "level"
		&& std::string_view(Cause_Name(CAUSE_METEOR)) == "meteor" && std::string_view(Cause_Name(CAUSE_EXPLOSION)) == "explosion"
		&& std::string_view(Cause_Name(CAUSE_VEINHOLE)) == "veinhole", "cause names for the log");
	Check(Look_Of(CAUSE_VEINHOLE, 4.0f, 3.0f) == LOOK_COLLAPSE, "a veinhole's pit collapses");

	Check(Joins(0, 0, 0) && Joins(Look::JOIN_CELLS, -Look::JOIN_CELLS, Look::JOIN_FRAMES), "a change near and soon after joins the event");
	Check(Joins(1, 1, 5), "a crater's deferred half (5 frames later) joins its first half");
	Check(!Joins(Look::JOIN_CELLS + 1, 0, 0) && !Joins(0, 0, Look::JOIN_FRAMES + 1) && !Joins(0, 0, -1), "far or late changes start a new event");
	Check(Event_Scale(1) >= 0.8f && Event_Scale(1) < Event_Scale(25) && Event_Scale(10000) <= 2.2f, "the event grows with its cells, within bounds");

	// Lowered ground: the old surface trembles, then each slab drops straight down by the height it lost, and is gone.
	unsigned const seed = Mix(1234u, 77u);
	float const drop_px = 15.0f;
	int dx = 0;
	int dy = 0;
	Drop_Offset(-0.1f, seed, 3, drop_px, dx, dy);
	Check(dx == 0 && dy == 0, "nothing moves before the change");
	bool tremble_small = true;
	for (float a = 0.0f; a < Look::SHUDDER_S; a += 0.01f) {
		Drop_Offset(a, seed, 3, drop_px, dx, dy);
		tremble_small = tremble_small && std::abs(dx) <= 1 && std::abs(dy) <= 1;
	}
	Check(tremble_small, "the lead-in trembles by a pixel at most");
	bool monotonic = true;
	bool all_dropped = true;
	for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
		int last = -1;
		for (float a = Look::SHUDDER_S + Look::RELEASE_SPREAD_S; a <= Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::SLAB_DROP_S + 0.05f; a += 0.02f) {
			Drop_Offset(a, seed, k, drop_px, dx, dy);
			monotonic = monotonic && dy >= last;
			last = dy;
		}
		all_dropped = all_dropped && last == static_cast<int>(drop_px);
	}
	Check(monotonic, "a released slab only ever moves down");
	Check(all_dropped, "every slab ends the drop at the new ground (the height it lost)");
	Drop_Offset(Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::SLAB_DROP_S, seed, 0, 0.0f, dx, dy);
	Check(dy == static_cast<int>(Look::DROP_MIN_PX), "a ramp-only change still drops by the minimum");

	bool q_ok = true;
	for (float a = 0.0f; a < 2.0f; a += 0.01f) {
		for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
			int const q = Drop_Q(a, seed, k);
			q_ok = q_ok && q >= 0 && q <= CliffMath::Look::Q_STEPS;
			if (a < Look::SHUDDER_S) {
				q_ok = q_ok && q <= CliffMath::Look::Q_SHUDDER_TOP;
			}
		}
	}
	Check(q_ok, "slab codes stay in the shader's range; the lead-in only opens cracks");
	Check(Drop_Q(Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::SLAB_DROP_S, seed, 0) == CliffMath::Look::Q_STEPS, "a slab at the end of its drop is eroded away");
	Check(Old_Surface_Shown(0.0f) && !Old_Surface_Shown(Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::SLAB_DROP_S + 0.01f), "the old surface goes once the last slab has dropped");

	// The dust bank gathers after the drop starts, drifts further in a gale, and is gone at the end.
	Check(Bank_Level(0.0f, 1.0f) == 0.0f, "no bank before the drop");
	Check(Bank_Level(2.0f, 1.0f) > 0.3f, "the bank hangs over the hole two seconds on");
	Check(Bank_Level(Look::BANK_S, 1.0f) == 0.0f && Bank_Level(Look::BANK_S * 1.2f, 1.25f) > 0.0f, "it thins out over BANK_S (longer for powder)");
	Check(Bank_Drift(4.0f, 1.0f) > Bank_Drift(4.0f, 0.0f) && Bank_Drift(4.0f, 0.0f) > Bank_Drift(1.0f, 0.0f), "the bank drifts on with the wind, faster in a gale");
	Check(Bank_Puffs(1) == Look::BANK_MIN + Look::BANK_PER_CELL && Bank_Puffs(1000) == Look::BANK_MAX, "bank puffs grow with the cells, within bounds");

	// Raised ground: the surface pushes up, settles with a small rebound, never sinks below its place, and stops.
	Check(Heave_Share(0.0f, seed, 0) == 0.0f, "the heave starts at the ground's new place");
	float peak = 0.0f;
	bool never_below = true;
	bool rebounds = false;
	float last_share = 0.0f;
	bool falling = false;
	for (float a = 0.0f; a < Look::SETTLE_S + Look::SLAB_LAG_S; a += 0.005f) {
		float const s = Heave_Share(a, seed, 2);
		peak = std::max(peak, s);
		never_below = never_below && s >= 0.0f && s <= 1.0f;
		if (s < last_share) {
			falling = true;
		} else if (falling && s > last_share + 0.01f) {
			rebounds = true;
		}
		last_share = s;
	}
	Check(peak > 0.95f, "the heave reaches its crest");
	Check(never_below, "the raised surface never shows below its place");
	Check(rebounds, "it settles with a rebound");
	Check(Heave_Share(Look::SETTLE_S + Look::SLAB_LAG_S, seed, 2) == 0.0f && !Heave_Shown(Look::SETTLE_S + Look::SLAB_LAG_S), "it has settled by SETTLE_S");
	Check(Heave_Amplitude(0.25f) == Look::HEAVE_MIN_PX && Heave_Amplitude(-1.0f) == Look::HEAVE_PX_PER_LEVEL && Heave_Amplitude(9.0f) == Look::HEAVE_MAX_PX, "the crest follows the change, within bounds");
	int q = 0;
	bool up_only = true;
	bool cracks_ok = true;
	for (float a = 0.0f; a < 1.4f; a += 0.01f) {
		for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
			Heave_Offset(a, seed, k, Look::HEAVE_MAX_PX, dx, dy, q);
			up_only = up_only && dy <= 0 && dy >= -static_cast<int>(Look::HEAVE_MAX_PX * 1.3f + 1.0f) && dx == 0;
			cracks_ok = cracks_ok && q >= 0 && q <= Look::Q_HEAVE_TOP;
		}
	}
	Check(up_only, "a heaving slab only moves up the screen, by the crest at most");
	Check(cracks_ok, "the heave only uses the lead-in crack codes");

	Check(End_S(LOOK_COLLAPSE) >= Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::SLAB_DROP_S && End_S(LOOK_COLLAPSE) >= Look::BANK_S, "a collapse record outlives its drop and its bank");
	Check(End_S(LOOK_RAISE) >= Look::SETTLE_S + Look::SLAB_LAG_S && End_S(LOOK_RAISE) >= Look::SKIRT_LIFE_S, "a raise record outlives its settle and its skirt");

	int dx2 = 0;
	int dy2 = 0;
	Drop_Offset(0.9f, seed, 5, drop_px, dx, dy);
	Drop_Offset(0.9f, seed, 5, drop_px, dx2, dy2);
	Check(dx == dx2 && dy == dy2 && Heave_Share(0.4f, seed, 1) == Heave_Share(0.4f, seed, 1), "the same inputs give the same picture");

	std::printf("%s\n", Failures == 0 ? "soilmath: all checks passed" : "soilmath: FAILURES");
	return Failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
