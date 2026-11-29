/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "ionradio.h"

#include <algorithm>
#include <cmath>

namespace {

struct BusShape {
	float HpFrom, HpTo;			// High-pass corner (Hz) at no storm and at a full storm.
	float LpFrom, LpTo;			// Low-pass corner (Hz).
	float WetGain;				// How fast the filtered signal takes over as the storm rises.
	float Warble;				// Level dip of the warble at a full storm.
	float Hiss;					// Steady static under the signal at a full storm (full scale 1).
	float BurstRate, BurstRateK;	// Static bursts a second: base and added at a full storm.
	float BurstAmp, BurstAmpK;
	int BurstMinMs, BurstMaxMs;
	float DropRate, DropRateK;	// Dropouts a second.
	float DropDepth, DropDepthK;
	int DropMinMs, DropMaxMs;
	float GarbleRate, GarbleRateK;	// Garbles a second (crushed, held samples); zero for music.
	int GarbleMinMs, GarbleMaxMs;
	float Scale;				// The storm as this bus hears it.
};

BusShape const Shapes[3] = {
	// Unit voices.
	{ 90.0f, 450.0f, 9000.0f, 2600.0f, 3.0f, 0.10f, 0.016f, 0.6f, 2.4f, 0.06f, 0.16f, 25, 160, 0.2f, 1.6f, 0.50f, 0.45f, 15, 110, 0.1f, 0.9f, 60, 250, 1.0f },
	// EVA and CABAL.
	{ 90.0f, 400.0f, 9000.0f, 3000.0f, 3.0f, 0.06f, 0.012f, 0.5f, 1.6f, 0.05f, 0.12f, 25, 130, 0.1f, 0.9f, 0.40f, 0.40f, 15, 80, 0.05f, 0.5f, 60, 180, 0.7f },
	// Music.
	{ 40.0f, 260.0f, 14000.0f, 4200.0f, 2.0f, 0.22f, 0.010f, 0.3f, 1.2f, 0.03f, 0.08f, 30, 120, 0.1f, 0.7f, 0.35f, 0.50f, 15, 70, 0.0f, 0.0f, 0, 0, 1.0f },
};


uint32_t Next(uint32_t & r)
{
	r ^= r << 13;
	r ^= r >> 17;
	r ^= r << 5;
	return r;
}


float Unit(uint32_t & r)
{
	return static_cast<float>(Next(r) >> 8) * (1.0f / 16777216.0f);
}


float Signed(uint32_t & r)
{
	return Unit(r) * 2.0f - 1.0f;
}


int Frames_Between(uint32_t & r, int rate, int min_ms, int max_ms)
{
	int const ms = min_ms + static_cast<int>(Unit(r) * static_cast<float>(std::max(max_ms - min_ms, 0)));
	return std::max(1, ms * rate / 1000);
}


float Pole(float hz, int rate)
{
	float const w = 6.2831853f * hz / static_cast<float>(rate);
	return std::clamp(w / (1.0f + w), 0.0f, 1.0f);
}


template<class Sample, class Load, class Store>
void Process(IonRadioState & s, IonRadioBusType bus, Sample * pcm, int frames, int channels, int rate, float intensity, float crackle, Load load, Store store)
{
	if (!(intensity > 0.0f) && !(crackle > 0.0f)) {
		return;
	}
	if (pcm == nullptr || frames <= 0 || rate <= 0 || channels <= 0) {
		return;
	}
	BusShape const & p = Shapes[std::clamp(static_cast<int>(bus), 0, 2)];
	int const used = std::min(channels, 2);
	float const k = std::clamp(intensity, 0.0f, 1.0f) * p.Scale;
	float const c = std::clamp(crackle, 0.0f, 1.0f);
	float const line = (bus == ION_RADIO_EVA) ? std::min(s.Line, 1.0f) : s.Line;
	float const kl = std::clamp(k * line, 0.0f, 1.3f);
	float const wet = std::min(1.0f, std::max(k, 0.5f * c) * p.WetGain);
	float const fr = static_cast<float>(rate);

	float const a_hp = Pole(p.HpFrom + (p.HpTo - p.HpFrom) * k, rate);
	float const lp_hz = p.LpFrom + (p.LpTo - p.LpFrom) * k;
	float const env_rise = Pole(400.0f, rate);
	float const env_fall = Pole(2.0f, rate);
	float const gate_step = Pole(300.0f, rate);
	float const burst_chance = (p.BurstRate + p.BurstRateK * k) * line / fr;
	float const drop_chance = (p.DropRate + p.DropRateK * k) * line / fr;
	float const garble_chance = (p.GarbleRate + p.GarbleRateK * k) * line / fr;
	float const drop_floor = 1.0f - std::clamp(p.DropDepth + p.DropDepthK * k, 0.0f, 0.95f);
	float const hiss = p.Hiss * kl;
	float const warble_rate = (bus == ION_RADIO_MUSIC ? 4.5f : 6.5f) / fr;
	float const warble_depth = p.Warble * k;
	int const steady_hold = (bus == ION_RADIO_MUSIC) ? 1 : 1 + static_cast<int>(kl * 1.2f);
	float const steady_step = (bus == ION_RADIO_MUSIC) ? 0.0f : 1.0f / static_cast<float>(1 << std::clamp(static_cast<int>(15.0f - 6.0f * kl), 8, 15));

	for (int f = 0; f < frames; f++) {
		Sample * frame = pcm + f * channels;

		float peak = 0.0f;
		for (int ch = 0; ch < used; ch++) {
			peak = std::max(peak, std::fabs(load(frame[ch])));
		}
		s.Env += (peak > s.Env ? env_rise : env_fall) * (peak - s.Env);
		float const open = std::clamp((s.Env - 0.002f) * 25.0f, 0.0f, 1.0f);

		if (s.LineLeft > 0 && --s.LineLeft == 0) {
			s.Line = 0.6f + 0.7f * Unit(s.Rng);
			s.LineLeft = Frames_Between(s.Rng, rate, 400, 1600);
		}
		if (s.BurstLeft > 0) {
			s.BurstLeft--;
		} else if (Unit(s.Rng) < burst_chance) {
			s.BurstLeft = Frames_Between(s.Rng, rate, p.BurstMinMs, p.BurstMaxMs);
			s.BurstAmp = (p.BurstAmp + p.BurstAmpK * k) * (0.5f + Unit(s.Rng));
		}
		if (s.DropLeft > 0) {
			s.DropLeft--;
		} else if (Unit(s.Rng) < drop_chance) {
			s.DropLeft = Frames_Between(s.Rng, rate, p.DropMinMs, p.DropMaxMs);
		}
		if (s.GarbleLeft > 0) {
			s.GarbleLeft--;
		} else if (Unit(s.Rng) < garble_chance) {
			s.GarbleLeft = Frames_Between(s.Rng, rate, p.GarbleMinMs, p.GarbleMaxMs);
		}

		s.Phase += warble_rate;
		if (s.Phase >= 1.0f) {
			s.Phase -= 1.0f;
		}
		float const wave = 0.5f + 0.5f * std::sin(6.2831853f * s.Phase);
		float const a_lp = Pole(lp_hz * (1.0f - 0.3f * warble_depth * wave * 4.0f), rate);
		float const level = 1.0f - warble_depth * wave;

		float const noise_amp = open * (hiss + (s.BurstLeft > 0 ? s.BurstAmp : 0.0f) + 0.25f * c);
		float const pop = (c > 0.0f && Unit(s.Rng) < 0.004f * c) ? 0.5f * c * open : 0.0f;

		s.Gate += gate_step * ((s.DropLeft > 0 ? drop_floor : 1.0f) - s.Gate);

		bool const garbled = s.GarbleLeft > 0;
		int const hold = garbled ? 4 : steady_hold;
		float const step = garbled ? 1.0f / 32.0f : steady_step;
		bool const take = --s.HoldLeft <= 0;
		if (take) {
			s.HoldLeft = hold;
		}

		for (int ch = 0; ch < used; ch++) {
			float const x = load(frame[ch]);
			float in = x + noise_amp * Signed(s.Rng) + pop * Signed(s.Rng);
			s.Low[ch] += a_hp * (in - s.Low[ch]);
			float const h = in - s.Low[ch];
			s.LpA[ch] += a_lp * (h - s.LpA[ch]);
			s.LpB[ch] += a_lp * (s.LpA[ch] - s.LpB[ch]);
			float y = s.LpB[ch] * level;
			if (take) {
				s.Hold[ch] = (step > 0.0f) ? std::round(y / step) * step : y;
			}
			if (hold > 1 || step > 0.0f) {
				y = s.Hold[ch];
			}
			y *= s.Gate;
			store(frame[ch], x + (y - x) * wet);
		}
	}
}

}


void IonRadioState::Reset(uint32_t seed)
{
	*this = IonRadioState();
	Rng = seed != 0 ? seed : 0x2545F491u;
	Next(Rng);
	Line = 0.6f + 0.7f * Unit(Rng);
	LineLeft = 0;
}


void Ion_Radio_Process(IonRadioState & state, IonRadioBusType bus, float * pcm, int frames, int channels, int rate, float intensity, float crackle)
{
	Process(state, bus, pcm, frames, channels, rate, intensity, crackle,
		[](float v) { return v; },
		[](float & d, float v) { d = std::clamp(v, -1.0f, 1.0f); });
}


void Ion_Radio_Process(IonRadioState & state, IonRadioBusType bus, short * pcm, int frames, int channels, int rate, float intensity, float crackle)
{
	Process(state, bus, pcm, frames, channels, rate, intensity, crackle,
		[](short v) { return static_cast<float>(v) * (1.0f / 32768.0f); },
		[](short & d, float v) { d = static_cast<short>(std::lround(std::clamp(v * 32768.0f, -32768.0f, 32767.0f))); });
}
