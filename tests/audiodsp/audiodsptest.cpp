/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "audiodsp.h"
#include "musictrace.h"

#include <algorithm>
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

void Test_Music_Trace(void)
{
	constexpr int step = MusicTrace::FRAMES_PER_POINT;
	constexpr int end = MusicTrace::POINTS - 1;
	MusicTrace::Monitor monitor;
	MusicTrace::Wave trace{};
	std::vector<float> input(step * 2 * 4, 0.0f);
	for (int i = 0; i < step; i++) {
		float const level = (i & 1) ? 0.25f : -0.25f;
		input[2 * i] = level;
		input[2 * i + 1] = -level;
	}
	input[2 * step + 5] = 1.0f;
	std::fill(input.begin() + 6 * step, input.end(), 0.5f);

	monitor.Poll(trace, true);
	monitor.Capture(input.data(), step - 1);
	Check(!monitor.Poll(trace, false) && trace == MusicTrace::Wave{}, "the UI never sees a partial music bin");
	monitor.Capture(input.data() + 2 * (step - 1), step * 3 + 1);
	Check(monitor.Poll(trace, false) && trace[end - 3] == 0.25f, "opposite phase and fast oscillations retain their energy");
	Check(std::fabs(trace[end - 2] - std::sqrt(1.0f / (step * 2))) < 1e-6f && trace[end - 1] == 0 && trace[end] == 0.5f,
		"a short hit, silence and a louder passage between draws appear in playback order");
	auto const held = trace;
	Check(!monitor.Poll(trace, false) && trace == held, "redrawing without new audio holds the trace");
	monitor.Capture(input.data(), step);
	monitor.Poll(trace, false);
	Check(trace[end] == 0.25f && trace[end - 1] == 0.5f, "music scrolls by elapsed samples");

	monitor.Capture(input.data(), step + step / 2);
	monitor.Poll(trace, true);
	monitor.Capture(input.data() + 6 * step, step);
	Check(monitor.Poll(trace, false) && trace.back() == 0.5f &&
		std::all_of(trace.begin(), trace.end() - 1, [](float point) {return point == 0.0f;}),
		"seek discards old pending audio and incomplete bins");
	for (int i = 0; i < MusicTrace::POINTS; i++) monitor.Capture(input.data(), step);
	monitor.Capture(input.data() + 6 * step, step);
	Check(monitor.Poll(trace, false) && trace.front() == 0.25f && trace[end] == 0.5f,
		"slow draws recover the latest complete music history");
	for (int i = 0; i < 600; i++) {
		monitor.Capture(input.data() + (i & 1) * 6 * step, step);
		monitor.Poll(trace, false);
	}
	Check(trace[end] == 0.5f && trace[end - 1] == 0.25f && trace.front() == 0.25f,
		"music history stays in order through queue wraparound");

	trace = {};
	Check(MusicTrace::Contour(trace) == std::array<float, MusicTrace::VISIBLE>{}, "silence draws a flat line");
	trace[MusicTrace::BASELINE + 50] = 0.08f;
	auto const pulse = MusicTrace::Contour(trace);
	Check(pulse[50] > 0.6f && pulse[56] < 0.0f && pulse[71] == 0.0f, "a short hit has a visible rise and release");
	std::move(trace.begin() + 50, trace.end(), trace.begin());
	Check(MusicTrace::Contour(trace).front() == pulse[50], "a hit holds its shape at the edge of the display");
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
		snow_e += double(sbuf[f * 2]) * double(sbuf[f * 2]);
		cave_e += double(cbuf[f * 2]) * double(cbuf[f * 2]);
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

double Goertzel_Mag(std::vector<float> const & stereo, int start_frame, int count, double freq_hz, double sr)
{
	double re = 0.0;
	double im = 0.0;
	double const step = 2.0 * static_cast<double>(PI) * freq_hz / sr;
	for (int i = 0; i < count; i++) {
		double const s = 0.5 * (stereo[(start_frame + i) * 2] + stereo[(start_frame + i) * 2 + 1]);
		double const ang = step * i;
		re += s * std::cos(ang);
		im -= s * std::sin(ang);
	}
	return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(count);
}

void Test_Classic_Music_Enhancer(void)
{
	Check(Is_Classic_Music_Source(1, 22050) && Is_Classic_Music_Source(1, 44100) && Is_Classic_Music_Source(2, 22050),
		"classic music classifier catches mono and <= 24 kHz sources");
	Check(!Is_Classic_Music_Source(2, 44100) && !Is_Classic_Music_Source(2, 48000),
		"classic music classifier bypasses modern 44.1/48 kHz stereo tracks");

	// Off mode is exact gain-scaled passthrough.
	ClassicMusicEnhancerState off_dsp;
	off_dsp.Reset(22050, 1);
	std::vector<float> off_buf(2048 * 2, 0.0f);
	for (int f = 0; f < 2048; f++) {
		float const v = std::sin(TWO_PI * 1000.0f * f / 48000.0f) * 0.4f;
		off_buf[f * 2] = off_buf[f * 2 + 1] = v;
	}
	std::vector<float> off_ref = off_buf;
	off_dsp.Process(off_buf.data(), 2048, 2, 48000, CLASSIC_MUSIC_OFF, 0.5f, true);
	float off_err = 0.0f;
	for (size_t i = 0; i < off_buf.size(); i++) {
		off_err = std::max(off_err, std::fabs(off_buf[i] - off_ref[i] * 0.5f));
	}
	Check(off_err < 1e-6f, "classic music Off mode is transparent gain-scaled passthrough");

	// Midrange mono input gets balanced stereo width (Rich > Subtle) with clean mono sum.
	auto measure_width = [](ClassicMusicMode mode, float freq_hz, double & mid_rms_out) {
		ClassicMusicEnhancerState dsp;
		dsp.Reset(22050, 1);
		int const total = 24000;
		std::vector<float> buf(total * 2, 0.0f);
		for (int f = 0; f < total; f++) {
			float const v = std::sin(TWO_PI * freq_hz * f / 48000.0f) * 0.25f;
			buf[f * 2] = buf[f * 2 + 1] = v;
		}
		dsp.Process(buf.data(), total, 2, 48000, mode, 1.0f, true);
		double mid_sq = 0.0, side_sq = 0.0;
		int const n = total - 8000;
		for (int f = 8000; f < total; f++) {
			double const m = 0.5 * (buf[f * 2] + buf[f * 2 + 1]);
			double const s = 0.5 * (buf[f * 2] - buf[f * 2 + 1]);
			mid_sq += m * m;
			side_sq += s * s;
		}
		mid_rms_out = std::sqrt(mid_sq / n);
		return std::sqrt(side_sq / std::max(mid_sq, 1e-12));
	};

	double mid_subtle = 0.0, mid_rich = 0.0, bass_mid = 0.0;
	double const w_subtle = measure_width(CLASSIC_MUSIC_SUBTLE, 1000.0f, mid_subtle);
	double const w_rich = measure_width(CLASSIC_MUSIC_RICH, 1000.0f, mid_rich);
	double const w_bass_rich = measure_width(CLASSIC_MUSIC_RICH, 60.0f, bass_mid);
	Check(w_subtle > 0.25 && w_subtle < 0.85 && w_rich > w_subtle * 1.3 && mid_subtle > 0.10 && mid_rich > 0.08,
		"classic music widens midrange mono (Rich > Subtle) with strong mono sum");
	Check(w_bass_rich < 0.22 && bass_mid > 0.15,
		"classic music keeps 60 Hz sub-bass tightly centered in mono");

	// Anti-imaging LPF rejects 15 kHz resampling mirror images on 22.05 kHz sources.
	{
		ClassicMusicEnhancerState dsp;
		dsp.Reset(22050, 1);
		std::vector<float> img(12000 * 2, 0.0f);
		for (int f = 0; f < 12000; f++) {
			float const v = std::sin(TWO_PI * 15000.0f * f / 48000.0f) * 0.25f;
			img[f * 2] = img[f * 2 + 1] = v;
		}
		dsp.Process(img.data(), 12000, 2, 48000, CLASSIC_MUSIC_SUBTLE, 1.0f, true);
		double const residual = Goertzel_Mag(img, 4000, 8000, 15000.0, 48000.0);
		Check(residual < 0.04, "anti-imaging LPF strongly suppresses 15 kHz mirror images");
	}

	// Noise-gated exciter synthesizes 12 kHz air from loud 6 kHz tone, not quiet ADPCM floor.
	auto measure_air = [](ClassicMusicMode mode, float amp) {
		ClassicMusicEnhancerState dsp;
		dsp.Reset(22050, 1);
		std::vector<float> buf(16000 * 2, 0.0f);
		for (int f = 0; f < 16000; f++) {
			float const v = std::sin(TWO_PI * 6000.0f * f / 48000.0f) * amp;
			buf[f * 2] = buf[f * 2 + 1] = v;
		}
		dsp.Process(buf.data(), 16000, 2, 48000, mode, 1.0f, true);
		return Goertzel_Mag(buf, 8000, 8000, 12000.0, 48000.0);
	};
	double const air_off = measure_air(CLASSIC_MUSIC_OFF, 0.25f);
	double const air_subtle = measure_air(CLASSIC_MUSIC_SUBTLE, 0.25f);
	double const air_rich = measure_air(CLASSIC_MUSIC_RICH, 0.25f);
	double const air_noise = measure_air(CLASSIC_MUSIC_RICH, 0.0018f);
	Check(air_off < 1e-4 && air_subtle > 0.005 && air_rich > air_subtle * 1.3 && air_noise < 1e-4,
		"noise-gated exciter restores 12 kHz harmonic air without amplifying quiet floor");

	// Loudness leveler lifts quiet classic audio and is invariant to post_gain (Music slider).
	{
		ClassicMusicEnhancerState dsp_full, dsp_scaled;
		dsp_full.Reset(22050, 1);
		dsp_scaled.Reset(22050, 1);
		int const total = 96000; // 2 seconds
		std::vector<float> full(total * 2, 0.0f);
		for (int f = 0; f < total; f++) {
			float const v = (std::sin(TWO_PI * 440.0f * f / 48000.0f) + 0.5f * std::sin(TWO_PI * 1200.0f * f / 48000.0f)) * 0.09f;
			full[f * 2] = full[f * 2 + 1] = v;
		}
		std::vector<float> scaled = full;
		double in_sq = 0.0;
		for (int f = 48000; f < total; f++) in_sq += double(full[f * 2]) * double(full[f * 2]);
		double const in_rms = std::sqrt(in_sq / 48000.0);

		dsp_full.Process(full.data(), total, 2, 48000, CLASSIC_MUSIC_SUBTLE, 1.0f, true);
		dsp_scaled.Process(scaled.data(), total, 2, 48000, CLASSIC_MUSIC_SUBTLE, 0.25f, true);

		double out_sq = 0.0;
		float max_scale_diff = 0.0f;
		for (int f = 48000; f < total; f++) {
			out_sq += 0.5 * (double(full[f * 2]) * double(full[f * 2]) + double(full[f * 2 + 1]) * double(full[f * 2 + 1]));
			max_scale_diff = std::max(max_scale_diff, std::fabs(scaled[f * 2] - full[f * 2] * 0.25f));
			max_scale_diff = std::max(max_scale_diff, std::fabs(scaled[f * 2 + 1] - full[f * 2 + 1] * 0.25f));
		}
		double const out_rms = std::sqrt(out_sq / 48000.0);
		Check(out_rms > in_rms * 1.25 && max_scale_diff < 1e-5f,
			"classic music loudness leveling lifts quiet tracks and stays invariant to volume slider");
	}

	// Peak protection caps hot transients and live Off -> Subtle -> Rich -> Off stays finite.
	{
		ClassicMusicEnhancerState dsp;
		dsp.Reset(22050, 1);
		std::vector<float> hot(4096 * 2, 0.0f);
		for (int f = 0; f < 4096; f++) {
			float const v = std::sin(TWO_PI * 500.0f * f / 48000.0f) * 2.0f;
			hot[f * 2] = hot[f * 2 + 1] = v;
		}
		dsp.Process(hot.data(), 4096, 2, 48000, CLASSIC_MUSIC_RICH, 1.0f, true);
		float rich_peak = 0.0f;
		bool all_finite = true;
		for (float v : hot) {
			if (!std::isfinite(v)) all_finite = false;
			rich_peak = std::max(rich_peak, std::fabs(v));
		}

		// Live mode switches across Off -> Subtle -> Rich -> Off in 10 ms audio blocks settle back to exact bypass.
		ClassicMusicEnhancerState sw;
		sw.Reset(22050, 1);
		int const total = 24000;
		std::vector<float> prog(total * 2, 0.0f);
		for (int f = 0; f < total; f++) {
			float const v = std::sin(TWO_PI * 500.0f * f / 48000.0f) * 0.4f;
			prog[f * 2] = prog[f * 2 + 1] = v;
		}
		std::vector<float> tail_ref(prog.end() - 2048 * 2, prog.end());
		for (int pos = 0; pos < total; pos += 480) {
			int const n = std::min(480, total - pos);
			ClassicMusicMode m = CLASSIC_MUSIC_OFF;
			if (pos >= 2400 && pos < 7200) m = CLASSIC_MUSIC_SUBTLE;
			else if (pos >= 7200 && pos < 12000) m = CLASSIC_MUSIC_RICH;
			sw.Process(prog.data() + pos * 2, n, 2, 48000, m, 1.0f, pos == 0);
		}
		float tail_err = 0.0f;
		for (int f = 0; f < 2048; f++) {
			tail_err = std::max(tail_err, std::fabs(prog[(total - 2048 + f) * 2] - tail_ref[f * 2]));
			if (!std::isfinite(prog[(total - 2048 + f) * 2])) all_finite = false;
		}
		Check(all_finite && rich_peak <= 0.925f && tail_err < 1e-6f,
			"classic music peak protector caps hot signals and mode switches settle cleanly");
	}
}

} // namespace

int main(void)
{
	Test_Music_Trace();
	Test_Doppler_And_Propagation();
	Test_Presets();
	Test_SmoothLpf_And_Comms();
	Test_BiomeReverb();
	Test_Crossfeed_Concussion_Scoop_Limiter();
	Test_Classic_Music_Enhancer();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
