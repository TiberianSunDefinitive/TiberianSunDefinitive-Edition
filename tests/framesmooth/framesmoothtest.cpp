/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Draw-time frame smoothing: blend factor, next stage, walk phase from distance and the sidecar pack lookup.

#include "framesmooth.h"
#include "gameclock.h"
#include "wheelspin.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.005f);
}


void Put16(std::vector<unsigned char> & v, int value)
{
	v.push_back((unsigned char)(value & 255));
	v.push_back((unsigned char)(value >> 8));
}


std::vector<unsigned char> Pack_Bytes(char const * name, int sim, int sub, int first)
{
	std::vector<unsigned char> v = { 'O', 'T', 'S', 'F' };
	Put16(v, 1);
	Put16(v, 1);
	char field[16] = {};
	std::strncpy(field, name, 15);
	v.insert(v.end(), field, field + 16);
	Put16(v, sim);
	Put16(v, sub);
	Put16(v, first);
	Put16(v, 0);
	return(v);
}


/*
 * The paced main loop of mainloop.cpp, played on a model clock: each tick starts, the frame is drawn first when
 * Paced_Draw_Due says so (up to three ticks in a row go undrawn while a tick behind), the tick's logic runs and is
 * captured, then Sync_Delay draws frames at the render rate until the next tick is due. Frame and logic costs
 * vary by a fixed pseudo-random pattern. For every drawn frame it records the time and the tick shown by the old
 * rule (tick before the latest plus time since its start over the nominal tick) and by the presentation clock.
 */
struct PaceResult
{
	std::vector<double> Time;
	std::vector<double> Old;
	std::vector<double> New;
	double MaxBehind = 0.0;
	bool Backwards = false;
	long long Ticks = 0;
};

PaceResult Simulate_Pacing(double tick_ms, double render_ms, double logic_ms, int ticks)
{
	FrameSmooth::PresentClock clock;
	PaceResult result;
	unsigned seed = 12345u;
	auto jitter = [&seed](double value) {
		seed = seed * 1103515245u + 12345u;
		double const u = double((seed >> 8) & 0xFFFF) / 65535.0;
		return(value * (0.8 + 0.4 * u));
	};
	double now = 0.0, due = 0.0, last_render = -1000.0, latest_start = 0.0;
	long long latest = 0;
	int undrawn = 0;
	bool any = false;
	double const interval = 1000.0 / 60.0;
	auto draw = [&](void) {
		double const behind = FrameSmooth::Present_Frame(clock, now);
		double const shown = double(latest) - behind;
		if (!result.New.empty() && shown < result.New.back() - 1e-9) {
			result.Backwards = true;
		}
		result.MaxBehind = std::max(result.MaxBehind, behind);
		result.Time.push_back(now);
		result.New.push_back(shown);
		result.Old.push_back(any ? double(latest) - 1.0 + std::clamp((now - latest_start) / tick_ms, 0.0, 1.0) : 0.0);
		now += jitter(render_ms);
	};
	for (int n = 0; n < ticks; ++n) {
		double const tick_start = now;
		bool draw_now = true;
		if (due != 0.0) {
			double const late = now - due;
			if (late >= tick_ms && late <= 250.0 && undrawn < 3) {
				undrawn++;
				draw_now = false;
			} else {
				undrawn = 0;
			}
		}
		if (draw_now) {
			draw();
			last_render = now;
		}
		now += jitter(logic_ms);
		latest++;
		latest_start = tick_start;
		any = true;
		FrameSmooth::Present_Capture(clock, latest, tick_start, tick_ms, false);
		if (due == 0.0 || now - due > 250.0) {
			due = now;
		}
		due += tick_ms;
		while (now < due) {
			if (now - last_render >= interval) {
				last_render = now;
				draw();
			}
			if (now < due) {
				now = std::min(now + 1.0, std::max(due, now));
			}
		}
	}
	result.Ticks = latest;
	return(result);
}


// How uneven the picture's motion is: the spread of ticks shown per millisecond between frames, over its mean.
double Motion_Spread(std::vector<double> const & time, std::vector<double> const & shown, size_t skip)
{
	std::vector<double> rate;
	for (size_t i = skip + 1; i < shown.size(); ++i) {
		double const dt = time[i] - time[i - 1];
		if (dt > 0.0) {
			rate.push_back((shown[i] - shown[i - 1]) / dt);
		}
	}
	if (rate.size() < 2) {
		return(0.0);
	}
	double mean = 0.0;
	for (double r : rate) mean += r;
	mean /= double(rate.size());
	double var = 0.0;
	for (double r : rate) var += (r - mean) * (r - mean);
	var /= double(rate.size());
	return(mean > 0.0 ? std::sqrt(var) / mean : 0.0);
}

}


int main()
{
	using namespace FrameSmooth;

	// Blend factor: the timer counts rate - 1 down to 0, alpha is the position inside the tick.
	Check(Near(Blend_Share(4, 3, 0.0f, false), 0.0f), "first tick of a 4-tick stage starts at 0");
	Check(Near(Blend_Share(4, 3, 1.0f, false), 0.25f), "end of the first tick is a quarter");
	Check(Near(Blend_Share(4, 0, 1.0f, false), 1.0f), "end of the last tick reaches 1");
	Check(Near(Blend_Share(4, 1, 0.5f, false), 0.625f), "mid third tick");
	Check(Near(Blend_Share(1, 0, 0.5f, false), 0.5f), "one-tick stage follows alpha");
	Check(Near(Blend_Share(4, 1, 0.5f, true), 0.75f), "disabled takes no render phase");
	Check(Near(Blend_Share(4, 0, 1.0f, false, 0.5f), 0.5f), "strength scales the share");
	Check(Blend_Share(0, 0, 1.0f, false) == 0.0f, "no rate, no blend");
	Check(Blend_Share(4, 9, 1.0f, false) <= 1.0f && Blend_Share(4, -3, 1.0f, false) <= 1.0f, "out-of-range timer stays in 0..1");
	float const q = Blend_Share(7, 2, 0.37f, false);
	Check(std::fabs(q * 255.0f - std::round(q * 255.0f)) < 1e-3f, "share is a whole 8-bit step");

	// Next stage.
	Check(Next_Stage(3, 1, 10, 0, 10, false, false) == 4, "plain step");
	Check(Next_Stage(9, 1, 10, 0, 10, false, false) == -1, "last stage of a one-shot has no next");
	Check(Next_Stage(9, 1, 10, 2, 10, false, true) == 2, "looping animation wraps to the loop start");
	Check(Next_Stage(0, -1, 10, 0, 10, false, false) == -1, "reverse past the start ends");
	Check(Next_Stage(9, 1, 10, 0, 10, true, false) == 8, "ping-pong turns at the end");
	Check(Next_Stage(0, -1, 10, 0, 10, true, false) == 1, "ping-pong turns at the start");

	// Which animations are soft.
	Check(Is_Soft_Anim("smokey2") && Is_Soft_Anim("STEAMPUF"), "smoke and steam are soft");
	Check(!Is_Soft_Anim("EXPLOSML") && !Is_Soft_Anim("GARADR_A") && !Is_Soft_Anim("SMOKE") && !Is_Soft_Anim(nullptr), "explosions, dishes and unknown names are not");

	// Sprite walker stride: a Titan-like walker, 15 frames, counter step every 2 ticks, 10 leptons a tick.
	{
		int const cycle = 15;
		StrideTrack w;
		int counter = 7;
		Stride_Start(w, counter, 0);
		Check(Stride_Frame(w, cycle) == 0, "a walker starts from the pose it stood on");
		for (int tick = 1; tick <= 4; ++tick) {
			if (tick % 2 == 0) {
				++counter;
			}
			Stride_Advance(w, counter, 10.0, 10.0, false, false, cycle);
		}
		Check(w.StepLength == 0.0 && Stride_Frame(w, cycle) == 2, "until a step is measured the frame follows the counter");
		for (int tick = 5; tick <= 4 + 2 * 2 * cycle; ++tick) {
			if (tick % 2 == 0) {
				++counter;
			}
			Stride_Advance(w, counter, 10.0, 10.0, false, false, cycle);
		}
		Check(std::fabs(w.StepLength - 20.0) < 1e-9, "a full cycle at full speed measures the step");
		double const before = w.Phase;
		int const counter_before = counter;
		for (int tick = 1; tick <= 2 * cycle; ++tick) {
			if (tick % 2 == 0) {
				++counter;
			}
			Stride_Advance(w, counter, 5.0, 5.0, false, false, cycle);
		}
		Check(counter - counter_before == cycle && w.Phase - before >= 7.5 && w.Phase - before < 8.0, "a slow cycle eases toward the shorter step");
		Check(w.StepLength < 20.0 && w.StepLength > 10.0, "a slow cycle gradually forgets the old maximum");
		double const eased = w.StepLength;

		double const turn_start = w.Phase;
		Stride_Advance(w, counter + 1, 0.0, 0.0, false, true, cycle);
		Check(std::fabs(w.Phase - turn_start - 1.0) < 1e-9, "turning on the spot steps with the counter");
		++counter;

		double const back_start = w.Phase;
		for (int tick = 1; tick <= 4; ++tick) {
			if (tick % 4 == 0) {
				--counter;
			}
			Stride_Advance(w, counter, 40.0, 40.0, true, false, cycle);
		}
		Check(std::fabs(w.Phase - (back_start - 160.0 / eased)) < 1e-9 && w.StepLength == eased, "reversing runs the legs backwards by distance and measures nothing");

		StrideTrack n;
		n.Phase = -1.0;
		Check(Stride_Frame(n, cycle) == cycle - 1 && Stride_Frame(n, 1) == 0, "a phase below zero wraps to the cycle's end");
		n.Phase = 31.5;
		Check(Stride_Frame(n, cycle) == 1, "a phase past the cycle wraps");

		StrideTrack stall;
		Stride_Start(stall, 0, 0);
		Stride_Advance(stall, 1, 0.0, 0.0, false, false, 2);
		Stride_Advance(stall, 3, 0.5, 0.5, false, false, 2);
		Check(stall.StepLength == 0.0, "a stalled cycle is not taken as a step");
	}

	// A boosted walker (speed crate, veteran, house bias, downhill) measures the type's nominal step, so the step a
	// type shares never grows and a normal-speed walker keeps its legs in time with the ground.
	{
		Check(std::fabs(Stride_Boost(1.0, 1.0, 1.0, 1.0) - 1.0) < 1e-12, "no boost is 1");
		Check(std::fabs(Stride_Boost(1.0, 1.7, 1.0, 1.0) - 1.7) < 1e-12, "the speed crate is a boost");
		Check(std::fabs(Stride_Boost(1.0, 1.0, 1.0, 1.2) - 1.2) < 1e-12, "a downhill throttle above 1 is a boost");
		Check(std::fabs(Stride_Boost(1.2, 1.7, 1.5, 1.0) - 1.2 * 1.7 * 1.5) < 1e-12, "house bias, crate and veteran multiply");
		Check(std::fabs(Stride_Boost(1.0, 1.0, 1.0, 0.5) - 1.0) < 1e-12, "a throttle below 1 is not divided out");
		Check(Stride_Boost(0.0, -1.0, 0.0, 0.0) > 0.0, "the boost is never zero or negative");

		int const cycle = 12;
		auto run_cycles = [&](StrideTrack & w, int & counter, double per_tick, double boost, int cycles) {
			for (int tick = 1; tick <= 2 * cycle * cycles; ++tick) {
				if (tick % 2 == 0) {
					++counter;
				}
				Stride_Advance(w, counter, per_tick, per_tick, false, false, cycle, boost);
			}
		};
		double shared = 0.0;	// What unit.cpp keeps per type: the longest step any walker of the type measured.

		StrideTrack fast;
		int fast_counter = 0;
		Stride_Start(fast, fast_counter, 0);
		run_cycles(fast, fast_counter, 17.0, 1.7, 3);	// Crate: 10 leptons a tick x 1.7.
		Check(std::fabs(fast.StepLength - 20.0) < 1e-9, "a crate-boosted walker measures the nominal step");
		shared = std::max(shared, fast.StepLength);

		StrideTrack hill;
		int hill_counter = 0;
		Stride_Start(hill, hill_counter, 0);
		run_cycles(hill, hill_counter, 12.0, 1.2, 2);	// Drive walker downhill: throttle 1.2.
		Check(std::fabs(hill.StepLength - 20.0) < 1e-9, "a downhill cycle measures the nominal step");
		shared = std::max(shared, hill.StepLength);
		Check(std::fabs(shared - 20.0) < 1e-9, "a faster sample does not lengthen the shared step");

		StrideTrack plain;
		int plain_counter = 0;
		Stride_Start(plain, plain_counter, 0);
		plain.StepLength = shared;	// A new walker takes the type's step at once.
		double const before = plain.Phase;
		run_cycles(plain, plain_counter, 10.0, 1.0, 1);
		Check(plain_counter == cycle && std::fabs((plain.Phase - before) - double(cycle)) < 1e-9, "a normal-speed walker on flat ground steps with the counter");

		double const fast_before = fast.Phase;
		int const fast_counter_before = fast_counter;
		run_cycles(fast, fast_counter, 17.0, 1.7, 1);
		Check(std::fabs((fast.Phase - fast_before) - 1.7 * double(fast_counter - fast_counter_before)) < 1e-9, "the boosted walker moves its legs faster, not further");

		// Without dividing the boost out the old longest-sample rule took the boosted step.
		StrideTrack old_rule;
		int old_counter = 0;
		Stride_Start(old_rule, old_counter, 0);
		run_cycles(old_rule, old_counter, 17.0, 1.0, 2);
		Check(std::fabs(old_rule.StepLength - 34.0) < 1e-9, "an undivided crate sample overstates the step (the fault fixed here)");
	}

	// Turning wheels.
	{
		double const r = 36.0;
		double const turn = 2.0 * 3.14159265358979323846 * r;
		Check(WheelSpin::Radius_Leptons("bggy") == 36.0 && WheelSpin::Radius_Leptons("4TNK") == 0.0 && WheelSpin::Radius_Leptons(nullptr) == 0.0, "only listed models turn their wheels");
		Check(WheelSpin::Variant(0.0, r, 16) == 0 && WheelSpin::Variant(turn * 0.25, r, 16) == 4, "a quarter turn of rolling is a quarter of the variants");
		Check(WheelSpin::Variant(turn * 3.0 + 1.0, r, 16) == 0, "whole turns come back to the stock model");
		Check(WheelSpin::Variant(-1.0, r, 16) == 15, "rolling backwards turns the wheels the other way");
		Check(WheelSpin::Variant(500.0, r, 1) == 0 && WheelSpin::Variant(500.0, 0.0, 16) == 0, "no variants or no radius draws the stock model");
	}

	// Sidecar pack.
	FramePack pack;
	Check(!pack.Parse(nullptr, 0), "no data is no pack");
	std::vector<unsigned char> good = Pack_Bytes("SMOKEY", 11, 2, 40);
	Check(pack.Parse(good.data(), good.size()) && !pack.Empty(), "well-formed pack parses");
	Check(pack.Lookup("smokey", 3, 0.0f) == -1, "fraction 0 is the stock frame");
	Check(pack.Lookup("SMOKEY", 3, 0.4f) == 40 + 3 * 2, "first in-between of stage 3");
	Check(pack.Lookup("SMOKEY", 3, 0.7f) == 40 + 3 * 2 + 1, "second in-between of stage 3");
	Check(pack.Lookup("SMOKEY", 11, 0.5f) == -1 && pack.Lookup("FIRE1", 3, 0.5f) == -1, "stage past the sheet and unlisted names give no frame");
	std::vector<unsigned char> bad = good;
	bad.pop_back();
	Check(!pack.Parse(bad.data(), bad.size()) && pack.Empty(), "truncated pack is refused and leaves nothing");
	bad = good;
	bad[0] = 'X';
	Check(!pack.Parse(bad.data(), bad.size()), "wrong magic is refused");
	Check(!pack.Load_File("no such file.otsf") && pack.Empty(), "missing file leaves the pack empty");
	Check(Extra_Frame("SMOKEY", 3, 0.5f) == -1, "no pack is loaded by default, so the hook gives the stock frame");

	// Fade phase behind the latest tick (owner answer 5: the same cross-fade at every game speed).
	{
		FadePhase const a = Fade_Phase(4, 1, 0.5, false);
		Check(a.Back == 0 && Near(a.Share, Blend_Share(4, 1, 0.5f, false)), "behind 1 - alpha gives Blend_Share's share");
		FadePhase const b = Fade_Phase(1, 0, 1.5, false);
		Check(b.Back == 1 && Near(b.Share, 0.5f), "a one-tick stage drawn 1.5 ticks back is half way through the stage before");
		FadePhase const c = Fade_Phase(2, 1, 2.25, false);
		Check(c.Back == 1 && Near(c.Share, 0.375f), "2.25 ticks back in a 2-tick stage on its first tick");
		FadePhase const d = Fade_Phase(3, 0, 0.0, false);
		Check(d.Back == 0 && Near(d.Share, 1.0f), "not behind at the end of a stage is the next frame");
		FadePhase const e = Fade_Phase(4, 1, 3.0, true);
		Check(e.Back == 0 && Near(e.Share, 0.75f), "a disabled animation takes no render phase");
		Check(Fade_Phase(0, 0, 1.0, false).Share == 0.0f, "no rate, no fade");
		// The drawn position, stages back plus share, moves evenly as the picture lags more.
		double last = 1.0e9;
		bool even = true;
		for (int k = 0; k <= 40; ++k) {
			double const behind = k * 0.1;
			FadePhase const p = Fade_Phase(2, 0, behind, false);
			double const pos = double(-p.Back) + double(p.Share);
			if (k > 0 && std::fabs((last - pos) - 0.05) > 0.01) {
				even = false;
			}
			last = pos;
		}
		Check(even, "fade position falls by 0.05 stage per 0.1 tick behind (2-tick stage)");
	}
	Check(Prev_Stage(4, 1, 10, 0, 10, false) == 3, "previous stage of a plain step");
	Check(Prev_Stage(0, 1, 10, 0, 10, false) == -1, "nothing before the first stage");
	Check(Prev_Stage(2, 1, 10, 2, 10, false) == -1, "a loop's first stage may have come from either side: unknown");
	Check(Prev_Stage(9, -1, 10, 0, 10, false) == -1, "reverse: nothing after the last stage");
	Check(Prev_Stage(0, -1, 10, 0, 10, true) == 1, "ping-pong at the start came back from stage 1");

	// Wider soft list (owner answer 7): explosion tails, dust plumes, water spray; never the flash.
	Check(Is_Soft_Stage("EXPLOSML", 5) && !Is_Soft_Stage("EXPLOSML", 4), "small explosion fades from its tail only");
	Check(Is_Soft_Stage("explolrg", 12) && !Is_Soft_Stage("EXPLOLRG", 3), "large explosion: tail yes, fireball no");
	Check(Is_Soft_Stage("DIRTEXPL", 3) && Is_Soft_Stage("CLDRNGL1", 0) && Is_Soft_Stage("PODRING", 0), "dust plumes and rings fade");
	Check(Is_Soft_Stage("SMOKEY", 0) && !Is_Soft_Stage("DBRIS1LG", 9) && !Is_Soft_Stage("GARADR_A", 3), "smoke yes; debris and dishes not in this list");
	Check(Soft_Anim_From("H2O_EXP2") == 7 && Soft_Anim_From("E1") == -1 && Soft_Anim_From(nullptr) == -1, "first soft stage per name");

	// Presentation clock against the paced main loop.
	{
		// Fastest (140 ticks a second) with frames slower than a tick: the 3840x2160 case.
		PaceResult const fast = Simulate_Pacing(1000.0 / 140.0, 10.0, 1.5, 2000);
		double const old_spread = Motion_Spread(fast.Time, fast.Old, 50);
		double const new_spread = Motion_Spread(fast.Time, fast.New, 50);
		std::printf("  Fastest, 10 ms frames: %zu frames for %lld ticks, motion spread old %.3f new %.3f, max behind %.2f\n",
			fast.Time.size(), fast.Ticks, old_spread, new_spread, fast.MaxBehind);
		Check(old_spread > 0.15, "old rule at Fastest: the picture jumps one tick, then two");
		Check(new_spread < 0.1 && new_spread < old_spread * 0.5, "presentation clock at Fastest: even motion frame to frame");
		Check(!fast.Backwards && fast.MaxBehind <= PRESENT_MAX_BEHIND + 1e-9, "never backwards, never past the kept history");

		PaceResult const heavy = Simulate_Pacing(1000.0 / 140.0, 16.0, 2.0, 2000);
		double const heavy_spread = Motion_Spread(heavy.Time, heavy.New, 50);
		std::printf("  Fastest, 16 ms frames: motion spread old %.3f new %.3f, max behind %.2f\n",
			Motion_Spread(heavy.Time, heavy.Old, 50), heavy_spread, heavy.MaxBehind);
		Check(heavy_spread < 0.1 && !heavy.Backwards && heavy.MaxBehind <= PRESENT_MAX_BEHIND + 1e-9, "heavier frames: still even, still inside the history");

		// Normal speed 4 (64 ms ticks, 60 Hz frames between them): the old rule was already smooth; the clock matches it.
		PaceResult const slow = Simulate_Pacing(64.0, 6.0, 1.5, 300);
		double const slow_old = Motion_Spread(slow.Time, slow.Old, 20);
		double const slow_new = Motion_Spread(slow.Time, slow.New, 20);
		double drift = 0.0;
		for (size_t i = 20; i < slow.New.size(); ++i) {
			drift = std::max(drift, std::fabs(slow.New[i] - slow.Old[i]));
		}
		std::printf("  Speed 4, 6 ms frames: motion spread old %.3f new %.3f, largest difference from old %.3f ticks, max behind %.2f\n",
			slow_old, slow_new, drift, slow.MaxBehind);
		Check(slow_new <= slow_old + 0.01 && slow.MaxBehind <= 1.0 + 1e-6, "speed 4: as even as before, never more than a tick behind");
		Check(drift < 0.1, "speed 4: within a tenth of a tick of the old picture");

		PaceResult const s6 = Simulate_Pacing(96.0, 6.0, 1.5, 200);
		Check(Motion_Spread(s6.Time, s6.New, 20) <= Motion_Spread(s6.Time, s6.Old, 20) + 0.01 && s6.MaxBehind <= 1.0 + 1e-6, "speed 6 (slowest): as even as before and within a tick");

		// Speed 2 (32 ms ticks) with 10 ms frames: frames fall unevenly against ticks under the old rule too.
		PaceResult const s2 = Simulate_Pacing(32.0, 10.0, 1.5, 600);
		double const s2_old = Motion_Spread(s2.Time, s2.Old, 50);
		double const s2_new = Motion_Spread(s2.Time, s2.New, 50);
		std::printf("  Speed 2, 10 ms frames: motion spread old %.3f new %.3f\n", s2_old, s2_new);
		Check(s2_old > 0.25 && s2_new < 0.1, "speed 2 with slow frames: even under the clock, uneven under the old rule");

		// Benchmark runs: unpaced ticks back to back (one per 10 ms frame) against a nominal 66 ms tick.
		{
			PresentClock bench;
			double t = 0.0, last_shown = 0.0, worst = 0.0, max_behind = 0.0;
			bool steady = true;
			for (long long k = 1; k <= 400; ++k) {
				if (k > 1) {
					double const behind = Present_Frame(bench, t);
					double const shown = double(k - 1) - behind;
					if (k > 150) {
						worst = std::max(worst, std::fabs((shown - last_shown) - 1.0));
						max_behind = std::max(max_behind, behind);
					}
					last_shown = shown;
					t += 8.5;
				}
				Present_Capture(bench, k, t, 66.0, false);
				t += 1.5;
			}
			steady = worst < 0.05 && max_behind < 2.0;
			std::printf("  Unpaced bench: per-frame step off by at most %.3f ticks, max behind %.2f\n", worst, max_behind);
			Check(steady, "unpaced benchmark ticks: one tick per frame, evenly, a tick or two behind");
		}

		// Paused: the picture settles on the latest tick.
		PresentClock pause;
		Present_Capture(pause, 10, 0.0, 7.0, false);
		Present_Capture(pause, 11, 7.0, 7.0, false);
		double behind = 1.0;
		for (int f = 0; f < 60; ++f) {
			behind = Present_Frame(pause, 10.0 + f * 16.0);
		}
		Check(behind < 0.01, "no ticks arriving: the picture comes to rest on the latest tick");
		PresentClock off;
		Present_Capture(off, 5, 0.0, 0.0, false);
		Check(Present_Frame(off, 3.0) == 0.0, "unpaced ticks: the latest tick as is");
		// The same ticks still have a length: a walking machine has to know how fast it goes in a replay or a benchmark run as well.
		{
			TickLength length;
			Check(length.Ms == 0.0, "no tick has run: their length is not known");
			unsigned clock = 0xFFFFFF00u;		// Across the wrap.
			for (int k = 0; k < 200; ++k, clock += 16u) length.Tick(clock, k == 0);
			Check(std::fabs(length.Ms - 16.0) < 1.0e-9, "ticks that are not paced are measured");
			for (int k = 0; k < 100; ++k, clock += 66u) length.Tick(clock, false);
			Check(std::fabs(length.Ms - 66.0) < 0.5, "and measured again when they change");
			length.Tick(clock + 5000u, false);
			Check(std::fabs(length.Ms - 66.0) < 0.5, "a pause is no tick");
		}
		PresentClock jump;
		Present_Capture(jump, 5, 0.0, 7.0, false);
		Present_Capture(jump, 9, 30.0, 7.0, false);
		Check(Present_Frame(jump, 31.0) == 0.0, "a tick that does not follow on snaps the clock");
	}

	// World effects' game clock: game seconds per real second follow GameSpeed.
	{
		struct Speed { char const * Name; double TickMs; double Render; };
		Speed const speeds[] = {
			{ "speed 0 (Fastest, 140/s)", 1000.0 / 140.0, 10.0 },
			{ "speed 3 (48 ms)", 48.0, 6.0 },
			{ "speed 6 (96 ms)", 96.0, 6.0 },
		};
		for (Speed const & speed : speeds) {
			PaceResult const run = Simulate_Pacing(speed.TickMs, speed.Render, 1.5, int(6000.0 / speed.TickMs));
			double held = 0.0, first = -1.0, prev = 0.0, t0 = 0.0;
			bool backwards = false;
			for (size_t i = 10; i < run.New.size(); ++i) {
				double const s = GameClock::Seconds(GameClock::Advance(held, true, run.New[i], run.Ticks));
				if (first < 0.0) {
					first = s;
					t0 = run.Time[i];
				}
				backwards = backwards || s < prev;
				prev = s;
			}
			double const real = (run.Time.back() - t0) / 1000.0;
			double const rate = (prev - first) / real;
			double const want = (1000.0 / speed.TickMs) / 15.0;
			// At Fastest the model loop may run a little under the nominal rate: the clock follows the ticks that ran.
			double const ran = double(run.Ticks) / (run.Time.back() / 1000.0) / 15.0;
			char line[128];
			std::snprintf(line, sizeof(line), "game clock %s: %.2f game s per real s (nominal %.2f, ran %.2f)", speed.Name, rate, want, ran);
			Check(std::fabs(rate - ran) < 0.05 * ran && std::fabs(ran - want) < 0.1 * want && !backwards, line);
		}

		// Paused: frames go on, no ticks come; the clock settles on the latest tick and stands still.
		PresentClock pause;
		double held = 0.0;
		for (long long k = 1; k <= 30; ++k) {
			Present_Capture(pause, k, double(k) * 64.0, 64.0, false);
			Present_Frame(pause, double(k) * 64.0 + 20.0);
			GameClock::Advance(held, pause.Valid, pause.Pos, k);
		}
		double settled = 0.0;
		for (int f = 0; f < 120; ++f) {
			Present_Frame(pause, 30.0 * 64.0 + 40.0 + f * 16.0);
			GameClock::Advance(held, pause.Valid, pause.Pos, 30);
			if (f == 60) {
				settled = held;
			}
		}
		Check(settled <= 30.0 + 1e-9 && held == settled, "game clock paused: stands still on the latest tick");

		// Unpaced ticks (no presentation clock) count whole ticks; a reset never runs the clock back.
		double unpaced = 0.0;
		GameClock::Advance(unpaced, false, 0.0, 45);
		Check(GameClock::Seconds(unpaced) == 3.0, "game clock unpaced: 45 ticks are 3 game seconds");
		GameClock::Advance(unpaced, true, 40.0, 46);
		Check(unpaced == 45.0, "game clock: a clock reset does not run it backwards");
		GameClock::Advance(unpaced, true, 52.0, 50);
		Check(unpaced == 50.0, "game clock: never past the latest tick");

		// What runs by itself keeps to the clock on the wall when the game is faster than that.
		double spare = 0.0;
		double slow = 0.0;
		double even = 0.0;
		double fast = 0.0;
		for (int i = 0; i < 100; ++i) slow += GameClock::Seen_Step(spare, 0.004, 0.01);
		Check(std::fabs(slow - 0.4) < 1e-9, "seen clock: a slow game keeps its own pace");
		spare = 0.1;
		for (int i = 0; i < 100; ++i) even += GameClock::Seen_Step(spare, (i & 1) ? 0.015 : 0.005, 0.01);
		Check(std::fabs(even - 1.0) < 1e-9, "seen clock: uneven frames lose no time");
		spare = 0.0;
		for (int i = 0; i < 100; ++i) fast += GameClock::Seen_Step(spare, 0.0417, 0.01);
		Check(std::fabs(fast - 1.0) < 1e-9, "seen clock: a fast game moves nothing faster than the wall's");
	}

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
