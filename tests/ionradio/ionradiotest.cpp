/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the ion storm radio stage: no storm leaves samples bit for bit, a fixed seed repeats exactly,
// silence never turns into unbounded noise and a storm changes a tone without leaving full scale.

#include "ionradio.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::vector<float> Tone(int frames, int channels, int rate, float level)
{
	std::vector<float> pcm(static_cast<size_t>(frames) * channels);
	for (int f = 0; f < frames; f++) {
		float const v = level * std::sin(6.2831853f * 440.0f * static_cast<float>(f) / static_cast<float>(rate));
		for (int c = 0; c < channels; c++) {
			pcm[static_cast<size_t>(f) * channels + c] = v;
		}
	}
	return pcm;
}


float Peak(std::vector<float> const & pcm, size_t from, size_t to)
{
	float peak = 0.0f;
	for (size_t i = from; i < to && i < pcm.size(); i++) {
		peak = std::max(peak, std::fabs(pcm[i]));
	}
	return peak;
}

}


int main()
{
	int const rate = 22050;
	int const frames = rate * 2;

	for (int bus = ION_RADIO_VOICE; bus <= ION_RADIO_MUSIC; bus++) {
		IonRadioState state;
		state.Reset(1234);
		std::vector<float> pcm = Tone(frames, 2, rate, 0.5f);
		std::vector<float> const before = pcm;
		Ion_Radio_Process(state, static_cast<IonRadioBusType>(bus), pcm.data(), frames, 2, rate, 0.0f, 0.0f);
		Check(std::memcmp(pcm.data(), before.data(), pcm.size() * sizeof(float)) == 0, "no storm: float samples unchanged bit for bit");
	}
	{
		IonRadioState state;
		state.Reset(99);
		std::vector<short> pcm(4096);
		for (size_t i = 0; i < pcm.size(); i++) {
			pcm[i] = static_cast<short>((i * 7919) & 0xFFFF);
		}
		std::vector<short> const before = pcm;
		Ion_Radio_Process(state, ION_RADIO_VOICE, pcm.data(), 4096, 1, rate, 0.0f, 0.0f);
		Check(pcm == before, "no storm: 16-bit samples unchanged bit for bit");
	}

	{
		IonRadioState a;
		IonRadioState b;
		a.Reset(42);
		b.Reset(42);
		std::vector<float> x = Tone(frames, 1, rate, 0.4f);
		std::vector<float> y = x;
		Ion_Radio_Process(a, ION_RADIO_VOICE, x.data(), frames, 1, rate, 0.8f, 0.5f);
		Ion_Radio_Process(b, ION_RADIO_VOICE, y.data(), frames, 1, rate, 0.8f, 0.5f);
		Check(std::memcmp(x.data(), y.data(), x.size() * sizeof(float)) == 0, "same seed and input: identical output");
		IonRadioState c;
		c.Reset(43);
		std::vector<float> z = Tone(frames, 1, rate, 0.4f);
		Ion_Radio_Process(c, ION_RADIO_VOICE, z.data(), frames, 1, rate, 0.8f, 0.5f);
		Check(std::memcmp(x.data(), z.data(), x.size() * sizeof(float)) != 0, "another seed: different output");
	}

	for (int bus = ION_RADIO_VOICE; bus <= ION_RADIO_MUSIC; bus++) {
		IonRadioState state;
		state.Reset(7);
		std::vector<float> pcm(static_cast<size_t>(frames) * 2, 0.0f);
		Ion_Radio_Process(state, static_cast<IonRadioBusType>(bus), pcm.data(), frames, 2, rate, 1.0f, 1.0f);
		Check(Peak(pcm, 0, pcm.size()) <= 0.6f, "silence in at a full storm: bounded output");
	}
	{
		IonRadioState state;
		state.Reset(8);
		int const half = frames / 2;
		std::vector<float> pcm = Tone(frames, 1, rate, 0.7f);
		std::fill(pcm.begin() + half, pcm.end(), 0.0f);
		Ion_Radio_Process(state, ION_RADIO_VOICE, pcm.data(), frames, 1, rate, 1.0f, 1.0f);
		Check(Peak(pcm, static_cast<size_t>(half), pcm.size()) <= 0.6f, "silence after a line: bounded static tail");
		Check(Peak(pcm, static_cast<size_t>(frames - rate / 10), pcm.size()) <= 0.02f, "silence after a line: static dies away");
	}

	for (int bus = ION_RADIO_VOICE; bus <= ION_RADIO_MUSIC; bus++) {
		IonRadioState state;
		state.Reset(5);
		std::vector<float> pcm = Tone(frames, 2, rate, 0.9f);
		std::vector<float> const before = pcm;
		Ion_Radio_Process(state, static_cast<IonRadioBusType>(bus), pcm.data(), frames, 2, rate, 1.0f, 0.0f);
		double diff = 0.0;
		for (size_t i = 0; i < pcm.size(); i++) {
			diff += std::fabs(pcm[i] - before[i]);
		}
		Check(diff / static_cast<double>(pcm.size()) > 0.01, "full storm: a tone is audibly changed");
		Check(Peak(pcm, 0, pcm.size()) <= 1.0f, "full storm: output stays within full scale");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
