/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "signinterference.h"

#include <cmath>
#include <cstdio>

namespace
{
	int _Failures = 0;

	void Check(bool cond, char const * msg)
	{
		if (!cond) {
			std::fprintf(stderr, "FAIL: %s\n", msg);
			++_Failures;
		}
	}
}

int main()
{
	using namespace SignInterference;

	// 1. Calm clear weather with no EMP or Ion Blast -> zero disturbance.
	{
		Inputs in;
		State const st = Evaluate(in);
		Check(st.Strength == 0.0f && !st.IsEmp, "calm weather has zero interference");
	}

	// 2. Gathering Ion storm ramps smoothly above ION_LEVEL_START.
	{
		Inputs in;
		in.IonLevel = 600;
		State const st = Evaluate(in);
		Check(st.Strength > 0.45f && st.Strength < 0.70f && !st.IsEmp, "gathering ion level ramps smoothly");
	}

	// 3. Full active Ion Storm produces strong non-EMP interference.
	{
		Inputs in;
		in.IonStormActive = true;
		in.IonLevel = 1024;
		State const st = Evaluate(in);
		Check(st.Strength >= 0.85f && !st.IsEmp, "active ion storm yields strong ion disturbance");
	}

	// 4. Nearby Ion Cannon blast triggers strong surge even in clear skies.
	{
		Inputs in;
		in.IonBlastDistCells = 4.0f;
		State const st = Evaluate(in);
		Check(st.Strength > 0.80f && !st.IsEmp, "nearby ion blast triggers interference surge");
	}

	// 5. Direct EMP stun dominates with IsEmp=true and full 1.0 strength.
	{
		Inputs in;
		in.IonStormActive = true;
		in.BuildingStunFrames = 120;
		State const st = Evaluate(in);
		Check(st.Strength == 1.0f && st.IsEmp, "direct EMP stun dominates at 1.0");
	}

	// 6. Active EMP bubble catches neutral/nearby buildings within Spread + edge cells.
	{
		Inputs in;
		in.EmpDistCells = 5.0f;
		in.EmpSpreadCells = 6.0f;
		State const st = Evaluate(in);
		Check(st.Strength >= 0.90f && st.IsEmp, "EMP bubble inside radius triggers IsEmp");

		in.EmpDistCells = 7.5f;
		State const edge = Evaluate(in);
		Check(edge.Strength > 0.50f && edge.Strength < 0.95f && edge.IsEmp, "EMP bubble edge falls off smoothly");

		in.EmpDistCells = 12.0f;
		State const far_st = Evaluate(in);
		Check(far_st.Strength == 0.0f && !far_st.IsEmp, "outside EMP radius has zero disturbance");
	}

	// 7. Packing encodes strength, EMP (+2), and ReduceFlashes (+4) cleanly without colliding.
	{
		State st;
		st.Strength = 0.75f;
		st.IsEmp = true;
		float const p_norm = Pack_Param(st, false);
		float const p_red = Pack_Param(st, true);
		Check(std::fabs(p_norm - 2.75f) < 1e-4f, "pack EMP without ReduceFlashes");
		Check(std::fabs(p_red - 6.75f) < 1e-4f, "pack EMP with ReduceFlashes");
	}

	// 8. Calm-night IdleLive micro-life requires night darkness, active power, and zero EMP stun.
	{
		Inputs in;
		in.NightLevel = 0.0f;
		in.Powered = true;
		State const day = Evaluate(in);
		Check(day.IdleLive == 0.0f && !Should_Tag(day), "daytime calm signage has zero IdleLive");

		in.NightLevel = 0.85f;
		State const night_on = Evaluate(in);
		Check(std::fabs(night_on.IdleLive - 1.0f) < 1e-4f && Should_Tag(night_on), "powered night signage activates IdleLive");

		in.Powered = false;
		State const night_unpowered = Evaluate(in);
		Check(night_unpowered.IdleLive == 0.0f && !Should_Tag(night_unpowered), "unpowered night signage disables IdleLive");

		in.Powered = true;
		in.BuildingStunFrames = 45;
		State const night_stunned = Evaluate(in);
		Check(night_stunned.IdleLive == 0.0f && night_stunned.IsEmp, "EMP-stunned signage suppresses IdleLive");
	}

	// 9. Loop bounds treat LoopStart/LoopEnd as absolute indices (no Start double-count), preserve HD overrides, and clamp safely.
	{
		LoopBounds const nz_loop = Resolve_Loop_Bounds(6, 6, 6, 12, 12);
		Check(nz_loop.First == 6 && nz_loop.Last == 12, "nonzero Start with LoopStart/LoopEnd uses absolute [6, 12) without double-counting Start");

		LoopBounds const intro_loop = Resolve_Loop_Bounds(0, 12, 4, 12, 12);
		Check(intro_loop.First == 4 && intro_loop.Last == 12, "intro + loop uses absolute [4, 12)");

		LoopBounds const non_loop = Resolve_Loop_Bounds(4, 6, 0, 0, 12);
		Check(non_loop.First == 4 && non_loop.Last == 10, "non-looped nonzero Start uses [Start, Start + Stages)");

		LoopBounds const hd_rep = Resolve_Loop_Bounds(4, 4, 4, 8, 24, true, 0, 24);
		Check(hd_rep.First == 0 && hd_rep.Last == 24, "HD replacement frame bounds override 1999 loop bounds");

		LoopBounds const clamped = Resolve_Loop_Bounds(4, 20, 4, 20, 10);
		Check(clamped.First == 4 && clamped.Last == 10, "out-of-range LoopEnd clamps safely to frame_count");

		LoopBounds const past_end = Resolve_Loop_Bounds(18, 6, 18, 24, 12);
		Check(past_end.First == 12 && past_end.Last == 12, "bounds completely past frame_count clamp to empty range");
	}

	// 10. Steady neon / calm screen playback honors nonzero Start bounds, power loss, short ranges, and ReduceFlashes.
	{
		uint32_t const h = Instance_Hash(17, 42, 1024, 2048, 0);
		LoopBounds const b = Resolve_Loop_Bounds(6, 6, 6, 12, 12);
		bool saw_advance = false;
		int first_seen = -1;
		for (int step = 0; step < 30; ++step) {
			Playback const p = Evaluate_Playback(true, false, true, b.First, b.Last, step * 0.05, h, false);
			Check(p.Active && p.Frame >= 6 && p.Frame < 12 && p.NextFrame == -1 && p.Mix == 0.0f,
				"neon playback stays stepped within nonzero-Start [6, 12)");
			if (first_seen < 0) first_seen = p.Frame;
			if (p.Frame != first_seen) saw_advance = true;
		}
		Check(!saw_advance && first_seen == 6, "neon playback holds steadily on first_frame without scanning");

		Playback const led = Evaluate_Playback(false, true, true, 4, 10, 0.37, h, false);
		Check(led.Active && led.Frame >= 4 && led.Frame < 10
			&& (led.NextFrame == -1 || (led.NextFrame >= 4 && led.NextFrame < 10))
			&& led.Mix >= 0.0f && led.Mix <= 1.0f,
			"screen playback stays smoothly within [4, 10)");

		Playback const unpowered = Evaluate_Playback(true, false, false, 6, 12, 1.25, h, false);
		Check(!unpowered.Active, "power loss disables accelerated sign playback");

		Playback const short_span = Evaluate_Playback(true, false, true, 6, 8, 1.25, h, false);
		Check(!short_span.Active, "fewer than 3 frames disables accelerated playback");

		Playback const red_neon = Evaluate_Playback(true, false, true, 6, 12, 1.25, h, true);
		Playback const red_led = Evaluate_Playback(false, true, true, 4, 10, 1.25, h, true);
		Check(red_neon.Active && red_neon.Frame == 6 && red_neon.NextFrame == -1 && red_neon.Mix == 0.0f,
			"ReduceFlashes keeps neon playback steady on first_frame");
		Check(red_led.Active && red_led.Frame >= 4 && red_led.Frame < 10 && red_led.NextFrame == -1 && red_led.Mix == 0.0f,
			"ReduceFlashes keeps screen playback stepped without falling back to fast INI Rate");
	}

	// 11. Tokyo billboards cycle at a calm advertising cadence with crisp holds and brief tail dissolves.
	{
		uint32_t const h = Instance_Hash(17, 42, 1024, 2048, 0);
		int changes_in_1s = 0;
		int prev_frame = -1;
		for (int step = 0; step <= 20; ++step) {
			Playback const led = Evaluate_Playback(false, true, true, 0, 24, step * 0.05, h, false);
			Check(led.Active && led.Frame >= 0 && led.Frame < 24 && led.Mix >= 0.0f && led.Mix <= 1.0f,
				"billboard playback stays within [0, 24)");
			if (prev_frame >= 0 && led.Frame != prev_frame) {
				++changes_in_1s;
			}
			prev_frame = led.Frame;
		}
		Check(changes_in_1s <= 1, "billboard cycles calmly (at most 1 frame transition per second)");

		bool saw_advance_slow = false;
		bool saw_crisp_hold = false;
		bool saw_tail_blend = false;
		int first_screen = -1;
		for (int step = 0; step < 80; ++step) {
			Playback const led = Evaluate_Playback(false, true, true, 4, 10, step * 0.1, h, false);
			if (first_screen < 0) first_screen = led.Frame;
			if (led.Frame != first_screen) saw_advance_slow = true;
			if (led.Mix == 0.0f && led.NextFrame == -1) saw_crisp_hold = true;
			if (led.Mix > 0.0f && led.NextFrame >= 4 && led.NextFrame < 10) saw_tail_blend = true;
		}
		Check(saw_advance_slow && saw_crisp_hold && saw_tail_blend,
			"billboard advances over multi-second spans with crisp holds and brief tail dissolves");

		int red_changes_in_2s = 0;
		int red_prev = -1;
		for (int step = 0; step <= 20; ++step) {
			Playback const red_led = Evaluate_Playback(false, true, true, 4, 10, step * 0.1, h, true);
			if (red_prev >= 0 && red_led.Frame != red_prev) {
				++red_changes_in_2s;
			}
			red_prev = red_led.Frame;
		}
		Check(red_changes_in_2s <= 1, "ReduceFlashes billboard advances at most once per 2 seconds");
	}

	if (_Failures != 0) {
		return 1;
	}
	std::printf("SignInterferenceTest: PASS\n");
	return 0;
}
