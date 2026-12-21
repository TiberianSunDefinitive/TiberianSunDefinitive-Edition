/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "audiodsp.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using namespace AudioDsp;

int Failures = 0;

void Check(bool ok, char const * what)
{
	std::printf("%-70s %s\n", what, ok ? "ok" : "FAILED");
	if (!ok) Failures++;
}

void Test_Doppler_And_Propagation(void)
{
	Check(std::fabs(World_Doppler_Pitch(0.0f, 0.0f, 100.0f, 0.0f, 0.25f) - 1.0f) < 1e-6f,
		"stationary emitter has zero doppler shift even off center");
	float const toward = World_Doppler_Pitch(600.0f, 0.0f, 100.0f, 0.0f, 0.35f);
	float const away = World_Doppler_Pitch(-600.0f, 0.0f, 100.0f, 0.0f, 0.35f);
	float const perp = World_Doppler_Pitch(0.0f, 600.0f, 100.0f, 0.0f, 0.35f);
	Check(toward > 1.0f && away < 1.0f && std::fabs(perp - 1.0f) < 1e-5f,
		"doppler rises approaching, falls receding, neutral perpendicular");
	Check(World_Doppler_Pitch(50000.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.08f) <= 1.0801f,
		"doppler shift clamps to max_shift");

	Check(Propagation_Delay_Ms(0.0f, 1850.0f, 380) == 0,
		"on-screen sound has zero propagation delay");
	Check(Propagation_Delay_Ms(925.0f, 1850.0f, 380) == 190,
		"half-range off-screen delay scales linearly");
	Check(Propagation_Delay_Ms(5000.0f, 1850.0f, 380) == 380,
		"propagation delay clamps at max_delay_ms");

	float h0 = 0.0f, c0 = 0.0f, h1 = 0.0f, c1 = 0.0f;
	Elevation_Adjust(0, h0, c0);
	Elevation_Adjust(1024, h1, c1);
	Check(h1 > h0 && c1 > c0, "higher altitude boosts height and opens cutoff");
}

void Test_Presets(void)
{
	MixPresetParams const std_p = Preset_Params(MIX_STANDARD);
	MixPresetParams const cin = Preset_Params(MIX_CINEMATIC);
	MixPresetParams const comp = Preset_Params(MIX_COMPETITIVE);
	MixPresetParams const hp = Preset_Params(MIX_HEADPHONES_NIGHT);
	Check(cin.ReverbScale > std_p.ReverbScale && comp.ReverbScale < std_p.ReverbScale,
		"cinematic increases reverb and competitive reduces reverb");
	Check(hp.CrossfeedOn && !std_p.CrossfeedOn && comp.BiomeDuckDb < std_p.BiomeDuckDb,
		"headphones enables crossfeed and competitive ducks ambience deeper");
}

void Test_SmoothLpf_And_Comms(void)
{
	SmoothLpfState lpf;
	lpf.Reset(1000.0f);
	lpf.Set_Target(6000.0f);
	std::vector<float> buf(4800 * 2, 0.0f);
	for (int f = 0; f < 4800; f++) {
		float const v = std::sin(TWO_PI * 3000.0f * f / 48000.0f);
		buf[f * 2] = v;
		buf[f * 2 + 1] = v;
	}
	lpf.Process(buf.data(), 4800, 2, 48000);
	Check(lpf.CutCurrent > 3000.0f && lpf.CutCurrent <= 6000.5f,
		"smooth LPF slews smoothly toward target cutoff");

	// Low rumble at 60 Hz should be attenuated heavily by CommsFilterState.
	CommsFilterState comms;
	comms.Reset();
	std::vector<float> low(4800 * 2, 0.0f);
	for (int f = 0; f < 4800; f++) {
		float const v = std::sin(TWO_PI * 60.0f * f / 48000.0f) * 0.5f;
		low[f * 2] = low[f * 2 + 1] = v;
	}
	comms.Process(low.data(), 4800, 2, 48000, true);
	float peak = 0.0f;
	for (int f = 2400; f < 4800; f++) peak = std::max(peak, std::fabs(low[f * 2]));
	Check(peak < 0.08f, "comms filter removes low 60 Hz rumble");
}

void Test_BiomeReverb(void)
{
	BiomeReverbState rev_snow, rev_cave;
	rev_snow.Reset(SPACE_SNOW);
	rev_cave.Reset(SPACE_CAVE);
	std::vector<float> sbuf(24000 * 2, 0.0f);
	std::vector<float> cbuf(24000 * 2, 0.0f);
	sbuf[0] = sbuf[1] = 1.0f;
	cbuf[0] = cbuf[1] = 1.0f;
	rev_snow.Process(sbuf.data(), 24000, 2, 48000, SPACE_SNOW, 0.0f, 1.0f);
	rev_cave.Process(cbuf.data(), 24000, 2, 48000, SPACE_CAVE, 0.0f, 1.0f);
	double snow_e = 0.0, cave_e = 0.0;
	for (int f = 4000; f < 24000; f++) {
		snow_e += sbuf[f * 2] * sbuf[f * 2];
		cave_e += cbuf[f * 2] * cbuf[f * 2];
	}
	Check(cave_e > snow_e * 3.0 && std::isfinite(cave_e), "cave reverb tail sustains far longer than snow");
	// Wet scale 0 produces silence.
	std::vector<float> zero(256 * 2, 0.5f);
	rev_snow.Process(zero.data(), 256, 2, 48000, SPACE_SNOW, 0.0f, 0.0f);
	bool silent = true;
	for (float v : zero) if (v != 0.0f) silent = false;
	Check(silent, "reverb with zero wet scale outputs silence");
}

void Test_Crossfeed_Concussion_Scoop_Limiter(void)
{
	HeadphoneCrossfeedState xf;
	xf.Reset();
	std::vector<float> lr(128 * 2, 0.0f);
	lr[0] = 1.0f; // hard left impulse
	xf.Process(lr.data(), 128, 2, 48000, true, -1.0f);
	float right_bleed = 0.0f;
	for (int f = 1; f < 64; f++) right_bleed = std::max(right_bleed, std::fabs(lr[f * 2 + 1]));
	Check(right_bleed > 0.01f && lr[1] == 0.0f, "crossfeed adds delayed bleed to opposite ear");

	ConcussionState conc;
	conc.Reset();
	conc.Trigger(1.0f);
	std::vector<float> thump(2048 * 2, 0.0f);
	conc.Process(thump.data(), 2048, 2, 48000, true);
	float thump_peak = 0.0f;
	for (float v : thump) thump_peak = std::max(thump_peak, std::fabs(v));
	Check(thump_peak > 0.1f && conc.Env < 1.0f, "concussion produces sub-bass thump and decays");

	MidScoopState scoop;
	scoop.Reset();
	std::vector<float> mid(4800 * 2, 0.0f);
	for (int f = 0; f < 4800; f++) {
		float const v = std::sin(TWO_PI * 2200.0f * f / 48000.0f) * 0.5f;
		mid[f * 2] = mid[f * 2 + 1] = v;
	}
	scoop.Process(mid.data(), 4800, 2, 48000, -5.5f);
	float mid_peak = 0.0f;
	for (int f = 3000; f < 4800; f++) mid_peak = std::max(mid_peak, std::fabs(mid[f * 2]));
	Check(mid_peak < 0.36f, "mid-scoop attenuates 2.2 kHz presence band");

	MasterLimiterState lim;
	lim.Reset();
	std::vector<float> hot(1024 * 2, 3.5f);
	lim.Process(hot.data(), 1024, 2, 48000, -3.0f, 3.5f);
	float max_out = 0.0f;
	for (float v : hot) max_out = std::max(max_out, std::fabs(v));
	Check(max_out <= 0.945f, "master limiter holds output below -0.5 dBFS ceiling");
}

} // namespace

int main(void)
{
	Test_Doppler_And_Propagation();
	Test_Presets();
	Test_SmoothLpf_And_Comms();
	Test_BiomeReverb();
	Test_Crossfeed_Concussion_Scoop_Limiter();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
