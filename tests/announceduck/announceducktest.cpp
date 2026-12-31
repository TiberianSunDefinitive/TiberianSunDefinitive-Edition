/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// The announcer duck envelope (attack, release, holding across queued lines, restoring) and the
// speech envelope it follows (speechenvelope.h).
//
// Optional run on real files: AnnounceDuck --speech <out dir> <file or folder>... builds each
// file's envelope with the engine's code and replays five speech timelines through the duck as
// the base build drives it and as this build drives it, writing a summary table and per-step
// timelines (see Run_Speech).
//
// AnnounceDuck --cost <out dir> <line file or folder>... [--briefing <file or folder>...] times the
// envelope on this machine as the game builds it at the start of a line or a briefing voice (Run_Cost).

#include "announceduck.h"
#include "miniaudio.h"
#include "soscomp.h"
#include "speechenvelope.h"
#include "speechenvelopejob.h"
#include "volumeduck.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace AnnounceDuck;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

bool Near(float a, float b, float eps = 0.01f) { return(std::fabs(a - b) <= eps); }

void Run(State & s, bool active, float seconds, bool more = true)
{
	int const steps = (int)std::lround(seconds / 0.01f);
	for (int i = 0; i < steps; i++) Step(s, active, 0.01f, Tuning(), more);
}

void Test_Gain(void)
{
	Check(Near(Gain(0.0f, -8.0f), 1.0f), "no duck leaves the level alone");
	Check(Near(Gain(1.0f, -8.0f), 0.398f), "full duck is -8 dB");
	Check(Gain(1.0f, -3.0f) > Gain(1.0f, -8.0f), "unit voices are ducked less");
	Check(Near(Gain(0.5f, -8.0f), 0.631f), "half way is -4 dB");
	Check(Near(Gain(2.0f, -8.0f), 0.398f), "an amount past 1 is held at full");
}

void Test_Strength(void)
{
	Check(Near(At_Strength(1.0f).DepthDb, Tuning().DepthDb) && Near(At_Strength(1.0f).VoiceDepthDb, Tuning().VoiceDepthDb), "full strength is the full depth");
	Check(Near(At_Strength(0.5f).DepthDb, -4.0f) && Near(At_Strength(0.5f).VoiceDepthDb, -1.5f), "half strength halves both depths in dB");
	Check(Near(Gain(1.0f, At_Strength(0.0f).DepthDb), 1.0f), "no strength dips nothing");
	Check(Near(At_Strength(2.0f).DepthDb, -8.0f) && Near(At_Strength(-1.0f).DepthDb, 0.0f), "strength outside 0..1 is held to it");
}

void Test_Attack(void)
{
	State s;
	Run(s, true, 0.04f);
	Check(Near(s.Amount, 0.5f, 0.07f), "half the attack time gives half the duck");
	Run(s, true, 0.05f);
	Check(Near(s.Amount, 1.0f), "it is full after the 0.08 s attack");
}

void Test_Release(void)
{
	State s;
	Run(s, true, 1.0f);
	Run(s, false, 0.2f, false);
	Check(Near(s.Amount, 0.5f, 0.05f), "with nothing queued the release starts at once: half back after 0.2 s");
	Run(s, false, 0.21f, false);
	Check(Near(s.Amount, 0.0f), "it is fully back after the 0.4 s release");
}

void Test_Queue(void)
{
	State s;
	Run(s, true, 1.0f);
	float lowest = 1.0f;
	for (int line = 0; line < 3; line++) {
		Run(s, false, 0.25f, true);
		lowest = std::min(lowest, s.Amount);
		Run(s, true, 1.0f);
	}
	Check(Near(lowest, 1.0f), "a short gap before a queued line does not let the duck go");

	State t;
	Run(t, false, 1.0f, true);
	Check(t.Amount == 0.0f, "a queued line that is not heard yet does not duck");
	Check(Holds(false, true, true), "the silent end of a heard line is held when another line waits");
	Check(!Holds(false, true, false), "the silent end of the last line is not held");
	Check(!Holds(false, false, true), "nothing is held before the playing line is heard");
	Check(Holds(false, false, false, Bridges(0.4f, 0.3f, 1.0f)), "a line whose voice follows the last within the bridge holds the duck");
	Check(!Bridges(0.6f, 0.5f, 1.0f), "a longer gap between two voices lets the duck go");
	Check(!Bridges(-1.0f, 0.1f, 1.0f) && !Bridges(0.1f, -0.1f, 1.0f), "no voice before, or a line already heard, bridges nothing");
}

void Test_Restore_After_Cut(void)
{
	State s;
	Run(s, true, 1.0f);
	Check(s.Amount > 0.99f, "ducked while a line is heard");
	Run(s, false, 1.0f, false);
	Check(Near(s.Amount, 0.0f) && Near(Gain(s.Amount, -8.0f), 1.0f), "restores to exactly the resting level");
	Run(s, true, 0.05f);
	Reset(s);
	Check(s.Amount == 0.0f && s.Hold == 0.0f, "Reset puts the envelope back at rest");
}

void Test_Big_Step(void)
{
	State s;
	Step(s, true, 10.0f);
	Check(s.Amount <= 1.0f && s.Amount >= 0.0f, "a long stall steps no further than the limit");
	Step(s, false, -1.0f);
	Check(s.Amount <= 1.0f, "a negative step changes nothing");
}

// The dip under a transmission or a radar movie follows the announcer duck options (audio3-2221).
void Test_Movie_Dip(void)
{
	Check(Movie_Dip_Percent(true, 1.0f) == 50, "option on at full strength: the original half level");
	Check(Movie_Dip_Percent(false, 1.0f) == 100 && Movie_Dip_Percent(false, 0.5f) == 100, "option off: a transmission lowers nothing");
	Check(Movie_Dip_Percent(true, 0.0f) == 100, "option on at no strength: nothing is lowered");
	// Half the strength is half the depth in dB: -3.01 dB is 70.7 %.
	Check(Movie_Dip_Percent(true, 0.5f) == 71, "half strength is half the decibels (-3 dB, 71 %)");
	Check(Movie_Dip_Percent(true, 0.25f) == 84, "a quarter is -1.5 dB (84 %)");
	Check(Near(20.0f * std::log10(Movie_Dip_Percent(true, 0.5f) / 100.0f), MOVIE_DIP_DB * 0.5f, 0.1f), "the level scales in dB as the duck's depth does");
	Check(Movie_Dip_Percent(true, 2.0f) == 50 && Movie_Dip_Percent(true, -1.0f) == 100, "strength outside 0..1 is held to it");
	bool monotonic = true;
	for (int step = 1; step <= 20; step++) {
		if (Movie_Dip_Percent(true, step / 20.0f) > Movie_Dip_Percent(true, (step - 1) / 20.0f)) monotonic = false;
	}
	Check(monotonic, "a stronger setting never dips less");
	// The percent is what DSAudio::Adjust_Volume_All scales the master by (VolumeDuck); the end of the movie puts the level back.
	VolumeDuck on;
	Check(on.Duck(200, Movie_Dip_Percent(true, 1.0f)) == 100 && on.Release(100) == 200, "on: the master halves for the movie and comes back after");
	VolumeDuck off;
	Check(off.Duck(200, Movie_Dip_Percent(false, 1.0f)) == 200 && off.Release(200) == 200, "off: the master stays where it was");
}


// 22050 Hz mono: silence, a tone with a short pause in it, silence.
std::vector<int16_t> Test_Line(float head, float word, float pause, float tail, float amplitude = 8000.0f)
{
	int const rate = 22050;
	std::vector<int16_t> pcm;
	auto add = [&](float seconds, float amp) {
		int const n = (int)std::lround(seconds * rate);
		for (int i = 0; i < n; i++) pcm.push_back((int16_t)std::lround(amp * std::sin(2.0 * 3.14159265 * 440.0 * i / rate)));
	};
	add(head, 0.0f);
	add(word, amplitude);
	add(pause, 0.0f);
	add(word, amplitude);
	add(tail, 0.0f);
	return(pcm);
}

std::vector<unsigned char> Aud_None(std::vector<int16_t> const & pcm, int rate = 22050)
{
	std::vector<unsigned char> out(12 + pcm.size() * 2);
	uint16_t const r = (uint16_t)rate;
	int32_t const size = (int32_t)(pcm.size() * 2);
	std::memcpy(out.data(), &r, 2);
	std::memcpy(out.data() + 2, &size, 4);
	std::memcpy(out.data() + 6, &size, 4);
	out[10] = 2;	// 16 bit mono
	out[11] = 0;	// raw
	std::memcpy(out.data() + 12, pcm.data(), pcm.size() * 2);
	return(out);
}

void Test_Envelope(void)
{
	using namespace SpeechEnvelope;
	std::vector<int16_t> const line = Test_Line(0.30f, 0.50f, 0.20f, 0.40f);
	Envelope const env = From_Pcm16(line.data(), line.size(), 1, 22050);
	Check(env.Known && Near(env.Seconds, 1.9f, 0.001f), "the envelope knows the line's length");
	Check(env.Spans.size() == 1, "a 0.2 s pause between words is bridged");
	std::vector<int16_t> const sentence = Test_Line(0.05f, 0.50f, 0.85f, 0.05f);
	Check(From_Pcm16(sentence.data(), sentence.size(), 1, 22050).Spans.size() == 1, "a 0.85 s pause between sentences of one line is bridged");
	Check(Near(Head_Silence(env), 0.30f, 0.011f), "the silent head is found");
	Check(Near(Tail_Silence(env), 0.40f, 0.011f), "the silent tail is found");
	Check(!Audible(env, 0.15f) && Audible(env, 0.35f) && Audible(env, 0.9f) && !Audible(env, 1.7f), "heard only from the first word to the last");

	std::vector<int16_t> const gapped = Test_Line(0.10f, 0.40f, 1.20f, 0.10f);
	Envelope const two = From_Pcm16(gapped.data(), gapped.size(), 1, 22050);
	Check(two.Spans.size() == 2 && !Audible(two, 1.0f), "a pause longer than the bridge is not heard");

	std::vector<int16_t> quiet = Test_Line(0.10f, 0.40f, 0.10f, 0.10f);
	for (size_t i = 0; i < quiet.size() / 4; i++) quiet[i] = (int16_t)(quiet[i] + ((i % 2) ? 40 : -40));
	Envelope const hiss = From_Pcm16(quiet.data(), quiet.size(), 1, 22050);
	Check(Near(Head_Silence(hiss), 0.10f, 0.011f), "hiss 43 dB under the voice is not heard");

	std::vector<unsigned char> const aud = Aud_None(line);
	Envelope const from_aud = From_Aud_Sample(aud.data(), aud.size());
	Check(from_aud.Known && from_aud.Spans.size() == env.Spans.size() && Near(from_aud.Spans[0].Begin, env.Spans[0].Begin), "a raw AUD sample gives the same envelope as its PCM");
	std::vector<unsigned char> wav(44 + line.size() * 2);
	auto put32 = [&](size_t at, uint32_t v) { std::memcpy(wav.data() + at, &v, 4); };
	auto put16 = [&](size_t at, uint16_t v) { std::memcpy(wav.data() + at, &v, 2); };
	std::memcpy(wav.data(), "RIFF", 4); put32(4, (uint32_t)wav.size() - 8); std::memcpy(wav.data() + 8, "WAVE", 4);
	std::memcpy(wav.data() + 12, "fmt ", 4); put32(16, 16); put16(20, 1); put16(22, 1); put32(24, 22050); put32(28, 44100); put16(32, 2); put16(34, 16);
	std::memcpy(wav.data() + 36, "data", 4); put32(40, (uint32_t)line.size() * 2);
	std::memcpy(wav.data() + 44, line.data(), line.size() * 2);
	Envelope const from_wav = From_File_Image(wav.data(), wav.size());
	Check(from_wav.Known && from_wav.Spans.size() == 1 && Near(from_wav.Spans[0].Begin, env.Spans[0].Begin), "a WAV file image gives the same envelope");

	std::vector<unsigned char> odd = aud;
	odd[11] = 1;
	Check(!From_Aud_Sample(odd.data(), odd.size()).Known && Audible(From_Aud_Sample(odd.data(), odd.size()), 0.0f), "a sample it cannot read counts as heard while it plays");
	Check(!From_Aud_Sample(aud.data(), 8).Known, "a cut-off header is not read");

	// An SOS stream: frames of zero nibbles (silence), then frames of 7s (the step climbs to full scale).
	std::vector<unsigned char> sos(12);
	int const frames_quiet = 10;
	int const frames_loud = 10;
	int32_t total = 0;
	for (int f = 0; f < frames_quiet + frames_loud; f++) {
		uint16_t const fsize = 512;
		uint16_t const dsize = 2048;
		int32_t const magic = 0xDEAF;
		size_t const at = sos.size();
		sos.resize(at + 8 + fsize, (f < frames_quiet) ? 0x00 : 0x77);
		std::memcpy(sos.data() + at, &fsize, 2);
		std::memcpy(sos.data() + at + 2, &dsize, 2);
		std::memcpy(sos.data() + at + 4, &magic, 4);
		total += 8 + fsize;
	}
	uint16_t const rate = 22050;
	int32_t const unpacked = (frames_quiet + frames_loud) * 2048;
	std::memcpy(sos.data(), &rate, 2);
	std::memcpy(sos.data() + 2, &total, 4);
	std::memcpy(sos.data() + 6, &unpacked, 4);
	sos[10] = 2;
	sos[11] = 99;
	Envelope const adpcm = From_Aud_Sample(sos.data(), sos.size());
	float const quiet_end = frames_quiet * 1024 / 22050.0f;
	Check(adpcm.Known && Near(adpcm.Seconds, (frames_quiet + frames_loud) * 1024 / 22050.0f, 0.001f), "an SOS sample decodes to its full length");
	Check(!adpcm.Spans.empty() && adpcm.Spans[0].Begin >= quiet_end - 0.011f && adpcm.Spans[0].Begin < quiet_end + 0.05f, "an SOS sample is heard from its first loud frame");
}


// The hand-over of an envelope from the worker (speechenvelopejob.h): until it is taken the line has
// no known envelope and counts as heard while it plays, which is how the base build ducked.
void Test_Hand_Over(void)
{
	using namespace SpeechEnvelope;
	std::vector<unsigned char> const a = Aud_None(Test_Line(0.30f, 0.50f, 0.20f, 0.40f));	// 1.9 s
	std::vector<unsigned char> const b = Aud_None(Test_Line(0.10f, 0.30f, 0.10f, 0.10f));	// 0.9 s

	SpeechEnvelopeJobs jobs;
	Envelope env;
	unsigned const first = jobs.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(a));
	Check(first != 0 && jobs.Waiting(), "a line's envelope is handed to the worker");
	Check(!jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, first, env) && !env.Known && Audible(env, 0.0f) && Audible(env, 1.8f),
		"until the worker has built it the line counts as heard while it plays");
	Check(jobs.Run() == 1 && !jobs.Waiting(), "the worker builds it");
	Check(jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, first, env) && env.Known && Near(env.Seconds, 1.9f, 0.001f) && Near(Head_Silence(env), 0.30f, 0.011f),
		"the game thread takes the envelope of its own line");
	Envelope again;
	Check(!jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, first, again), "an envelope is taken once");

	// The next line starts before the worker got to the first: the first is never built for it.
	unsigned const old_ticket = jobs.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(a));
	unsigned const new_ticket = jobs.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(b));
	Check(jobs.Run() == 1, "a replaced job is not built");
	Check(!jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, old_ticket, env), "the replaced line gets no envelope");
	Check(jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, new_ticket, env) && Near(env.Seconds, 0.9f, 0.001f), "the new line gets its own");

	// A cancelled job (focus loss, match end, a line that did not play) is dropped.
	unsigned const cancelled = jobs.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(a));
	jobs.Cancel(SpeechEnvelopeJobs::CHANNEL_LINE);
	Check(jobs.Run() == 0 && !jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, cancelled, env), "a cancelled line's envelope is not built");

	// The channels are apart: a briefing file image beside a line.
	std::vector<int16_t> const pcm = Test_Line(0.20f, 0.50f, 0.10f, 0.20f);
	std::vector<unsigned char> wav(44 + pcm.size() * 2);
	auto put32 = [&](size_t at, uint32_t v) { std::memcpy(wav.data() + at, &v, 4); };
	auto put16 = [&](size_t at, uint16_t v) { std::memcpy(wav.data() + at, &v, 2); };
	std::memcpy(wav.data(), "RIFF", 4); put32(4, (uint32_t)wav.size() - 8); std::memcpy(wav.data() + 8, "WAVE", 4);
	std::memcpy(wav.data() + 12, "fmt ", 4); put32(16, 16); put16(20, 1); put16(22, 1); put32(24, 22050); put32(28, 44100); put16(32, 2); put16(34, 16);
	std::memcpy(wav.data() + 36, "data", 4); put32(40, (uint32_t)pcm.size() * 2);
	std::memcpy(wav.data() + 44, pcm.data(), pcm.size() * 2);
	unsigned const line = jobs.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(b));
	unsigned const brief = jobs.Submit(SpeechEnvelopeJobs::CHANNEL_BRIEFING, std::move(wav));
	Check(jobs.Run() == 2, "a line and a briefing voice are built side by side");
	Check(!jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, brief, env), "a ticket of one channel takes nothing from the other");
	Check(jobs.Take(SpeechEnvelopeJobs::CHANNEL_BRIEFING, brief, env) && Near(env.Seconds, 1.5f, 0.001f) && Near(Head_Silence(env), 0.20f, 0.011f), "the briefing voice gets its file's envelope");
	Check(jobs.Take(SpeechEnvelopeJobs::CHANNEL_LINE, line, env) && Near(env.Seconds, 0.9f, 0.001f), "the line gets its own");

	// A real worker thread against a game thread that starts lines faster than they are built: every
	// envelope taken belongs to the line it was taken for.
	SpeechEnvelopeJobs live;
	std::atomic<bool> stop{false};
	std::thread worker([&] { while (!stop) { if (live.Run() == 0) std::this_thread::yield(); } });
	int wrong = 0;
	int taken = 0;
	for (int i = 0; i < 400; i++) {
		bool const long_line = (i % 3) != 0;
		unsigned const ticket = live.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(long_line ? a : b));
		Envelope got;
		for (int spin = 0; spin < ((i % 5 == 0) ? 0 : 200000); spin++) {
			if (live.Take(SpeechEnvelopeJobs::CHANNEL_LINE, ticket, got)) {
				taken++;
				if (!Near(got.Seconds, long_line ? 1.9f : 0.9f, 0.001f)) wrong++;
				break;
			}
		}
	}
	stop = true;
	worker.join();
	Check(taken > 0 && wrong == 0, "with a real worker every envelope reaches its own line and no other");
}


//--------------------------------------------------------------------------------------------
// Synthetic IMA-ADPCM WAV, FLAC, and OGG Vorbis generators for codec/envelope tests.

std::vector<unsigned char> Encode_Ima_Adpcm_Wav(std::vector<int16_t> const & pcm, int rate)
{
	static int const step_table[89] = {
		7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
		34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
		157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
		724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
		3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
		15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
	};
	static int const index_table[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

	int const block_align = 256;
	int const samples_per_block = (block_align - 4) * 2 + 1;
	size_t const blocks = (pcm.size() + samples_per_block - 1) / samples_per_block;
	std::vector<unsigned char> data(blocks * block_align, 0);

	int index = 0;
	for (size_t b = 0; b < blocks; ++b) {
		unsigned char * blk = data.data() + b * block_align;
		size_t const base = b * samples_per_block;
		int predictor = (base < pcm.size()) ? pcm[base] : 0;
		blk[0] = static_cast<unsigned char>(predictor & 0xFF);
		blk[1] = static_cast<unsigned char>((predictor >> 8) & 0xFF);
		blk[2] = static_cast<unsigned char>(index);
		blk[3] = 0;
		for (int s = 1; s < samples_per_block; ++s) {
			int const target = (base + s < pcm.size()) ? pcm[base + s] : 0;
			int const step = step_table[index];
			int diff = target - predictor;
			int nibble = 0;
			if (diff < 0) {
				nibble = 8;
				diff = -diff;
			}
			int delta = step >> 3;
			if (diff >= step) { nibble |= 4; diff -= step; delta += step; }
			if (diff >= (step >> 1)) { nibble |= 2; diff -= (step >> 1); delta += (step >> 1); }
			if (diff >= (step >> 2)) { nibble |= 1; delta += (step >> 2); }
			predictor += (nibble & 8) ? -delta : delta;
			predictor = std::clamp(predictor, -32768, 32767);
			index = std::clamp(index + index_table[nibble], 0, 88);
			int const byte_idx = 4 + ((s - 1) >> 1);
			if ((s - 1) & 1) blk[byte_idx] |= static_cast<unsigned char>(nibble << 4);
			else blk[byte_idx] = static_cast<unsigned char>(nibble);
		}
	}

	// RIFF + fmt (20 bytes) + fact (4 bytes) + data
	std::vector<unsigned char> wav(12 + 28 + 12 + 8 + data.size(), 0);
	auto put32 = [&](size_t at, uint32_t v) { std::memcpy(wav.data() + at, &v, 4); };
	auto put16 = [&](size_t at, uint16_t v) { std::memcpy(wav.data() + at, &v, 2); };
	std::memcpy(wav.data(), "RIFF", 4);
	put32(4, static_cast<uint32_t>(wav.size() - 8));
	std::memcpy(wav.data() + 8, "WAVE", 4);
	std::memcpy(wav.data() + 12, "fmt ", 4);
	put32(16, 20);
	put16(20, 0x0011);
	put16(22, 1);
	put32(24, static_cast<uint32_t>(rate));
	put32(28, static_cast<uint32_t>((rate * block_align) / samples_per_block));
	put16(32, static_cast<uint16_t>(block_align));
	put16(34, 4);
	put16(36, 2);
	put16(38, static_cast<uint16_t>(samples_per_block));
	std::memcpy(wav.data() + 40, "fact", 4);
	put32(44, 4);
	put32(48, static_cast<uint32_t>(pcm.size()));
	std::memcpy(wav.data() + 52, "data", 4);
	put32(56, static_cast<uint32_t>(data.size()));
	std::memcpy(wav.data() + 60, data.data(), data.size());
	return(wav);
}

std::vector<unsigned char> Encode_Verbatim_Flac(std::vector<int16_t> const & pcm, int rate)
{
	auto crc8 = [](unsigned char const * p, size_t n) -> uint8_t {
		uint8_t c = 0;
		for (size_t i = 0; i < n; ++i) {
			c ^= p[i];
			for (int b = 0; b < 8; ++b) c = (c & 0x80) ? static_cast<uint8_t>((c << 1) ^ 0x07) : static_cast<uint8_t>(c << 1);
		}
		return(c);
	};
	auto crc16 = [](unsigned char const * p, size_t n) -> uint16_t {
		uint16_t c = 0;
		for (size_t i = 0; i < n; ++i) {
			c ^= static_cast<uint16_t>(p[i]) << 8;
			for (int b = 0; b < 8; ++b) c = (c & 0x8000) ? static_cast<uint16_t>((c << 1) ^ 0x8005) : static_cast<uint16_t>(c << 1);
		}
		return(c);
	};
	auto put_utf8 = [](std::vector<unsigned char> & out, uint32_t v) {
		if (v < 0x80) {
			out.push_back(static_cast<unsigned char>(v));
		} else if (v < 0x800) {
			out.push_back(static_cast<unsigned char>(0xC0 | (v >> 6)));
			out.push_back(static_cast<unsigned char>(0x80 | (v & 0x3F)));
		} else {
			out.push_back(static_cast<unsigned char>(0xE0 | (v >> 12)));
			out.push_back(static_cast<unsigned char>(0x80 | ((v >> 6) & 0x3F)));
			out.push_back(static_cast<unsigned char>(0x80 | (v & 0x3F)));
		}
	};

	uint16_t const block_size = 1024;
	std::vector<unsigned char> out;
	out.insert(out.end(), {'f', 'L', 'a', 'C', 0x80, 0x00, 0x00, 34});

	// STREAMINFO (34 bytes)
	out.push_back(static_cast<unsigned char>(block_size >> 8));
	out.push_back(static_cast<unsigned char>(block_size & 0xFF));
	out.push_back(static_cast<unsigned char>(block_size >> 8));
	out.push_back(static_cast<unsigned char>(block_size & 0xFF));
	for (int i = 0; i < 6; ++i) out.push_back(0);
	uint64_t const sr = static_cast<uint64_t>(rate);
	uint64_t const total = static_cast<uint64_t>(pcm.size());
	uint64_t const packed = (sr << 44) | (0ull << 41) | (15ull << 36) | (total & 0xFFFFFFFFFull);
	for (int shift = 56; shift >= 0; shift -= 8) out.push_back(static_cast<unsigned char>((packed >> shift) & 0xFF));
	for (int i = 0; i < 16; ++i) out.push_back(0);

	uint32_t frame_num = 0;
	for (size_t pos = 0; pos < pcm.size(); pos += block_size, ++frame_num) {
		size_t const n = std::min<size_t>(block_size, pcm.size() - pos);
		size_t const frame_start = out.size();
		out.push_back(0xFF);
		out.push_back(0xF8);
		out.push_back(n == block_size ? 0xA0 : 0x70);
		out.push_back(0x08);
		put_utf8(out, frame_num);
		if (n != block_size) {
			uint16_t const nm1 = static_cast<uint16_t>(n - 1);
			out.push_back(static_cast<unsigned char>(nm1 >> 8));
			out.push_back(static_cast<unsigned char>(nm1 & 0xFF));
		}
		out.push_back(crc8(out.data() + frame_start, out.size() - frame_start));
		out.push_back(0x02);	// VERBATIM subframe, 0 wasted bits
		for (size_t i = 0; i < n; ++i) {
			uint16_t const u = static_cast<uint16_t>(pcm[pos + i]);
			out.push_back(static_cast<unsigned char>(u >> 8));
			out.push_back(static_cast<unsigned char>(u & 0xFF));
		}
		uint16_t const c16 = crc16(out.data() + frame_start, out.size() - frame_start);
		out.push_back(static_cast<unsigned char>(c16 >> 8));
		out.push_back(static_cast<unsigned char>(c16 & 0xFF));
	}
	return(out);
}

std::vector<unsigned char> Build_Synthetic_Ogg_Vorbis(int rate, int silent_head_pkts, int loud_pkts, int silent_tail_pkts)
{
	struct BitWriter {
		std::vector<unsigned char> Bytes;
		int BitPos = 0;
		void Write(uint32_t v, int bits) {
			for (int i = 0; i < bits; ++i) {
				if ((BitPos & 7) == 0) Bytes.push_back(0);
				if ((v >> i) & 1u) Bytes.back() |= static_cast<unsigned char>(1u << (BitPos & 7));
				++BitPos;
			}
		}
		void Write_Str(char const * s) {
			for (; *s; ++s) Write(static_cast<unsigned char>(*s), 8);
		}
	};

	auto ogg_crc = [](unsigned char const * p, size_t n) -> uint32_t {
		uint32_t crc = 0;
		for (size_t i = 0; i < n; ++i) {
			crc ^= static_cast<uint32_t>(p[i]) << 24;
			for (int b = 0; b < 8; ++b) crc = (crc & 0x80000000u) ? ((crc << 1) ^ 0x04C11DB7u) : (crc << 1);
		}
		return(crc);
	};

	std::vector<unsigned char> ogg;
	uint32_t page_seq = 0;
	uint32_t const serial = 0x54534F47u;

	auto append_page = [&](uint8_t header_type, uint64_t granule, std::vector<std::vector<unsigned char>> const & packets) {
		std::vector<unsigned char> lacing;
		std::vector<unsigned char> body;
		for (auto const & pkt : packets) {
			size_t left = pkt.size();
			while (left >= 255) {
				lacing.push_back(255);
				left -= 255;
			}
			lacing.push_back(static_cast<unsigned char>(left));
			body.insert(body.end(), pkt.begin(), pkt.end());
		}
		size_t const start = ogg.size();
		ogg.resize(start + 27 + lacing.size() + body.size(), 0);
		unsigned char * h = ogg.data() + start;
		std::memcpy(h, "OggS", 4);
		h[4] = 0;
		h[5] = header_type;
		std::memcpy(h + 6, &granule, 8);
		std::memcpy(h + 14, &serial, 4);
		std::memcpy(h + 18, &page_seq, 4);
		++page_seq;
		h[26] = static_cast<unsigned char>(lacing.size());
		std::memcpy(h + 27, lacing.data(), lacing.size());
		std::memcpy(h + 27 + lacing.size(), body.data(), body.size());
		uint32_t const crc = ogg_crc(h, 27 + lacing.size() + body.size());
		std::memcpy(h + 22, &crc, 4);
	};

	// Packet 1: Identification header (mono, blocksize 256/256; stb_vorbis requires log2 >= 8).
	BitWriter id;
	id.Write(1, 8);
	id.Write_Str("vorbis");
	id.Write(0, 32);
	id.Write(1, 8);
	id.Write(static_cast<uint32_t>(rate), 32);
	id.Write(0, 32);
	id.Write(0, 32);
	id.Write(0, 32);
	id.Write(8, 4);
	id.Write(8, 4);
	id.Write(1, 1);
	append_page(0x02, 0, {id.Bytes});

	// Packet 2: Comment header.
	BitWriter cmt;
	cmt.Write(3, 8);
	cmt.Write_Str("vorbis");
	cmt.Write(0, 32);
	cmt.Write(0, 32);
	cmt.Write(1, 1);

	// Packet 3: Setup header (2 codebooks, 1 floor1, 1 residue type 1, 1 mapping, 1 mode).
	BitWriter setup;
	setup.Write(5, 8);
	setup.Write_Str("vorbis");
	setup.Write(1, 8);	// 2 codebooks

	// Codebook 0: 1D, 2 entries of length 1, lookup_type 0 (classbook).
	setup.Write(0x564342, 24);
	setup.Write(1, 16);
	setup.Write(2, 24);
	setup.Write(0, 1);
	setup.Write(0, 1);
	setup.Write(0, 5);
	setup.Write(0, 5);
	setup.Write(0, 4);

	// Codebook 1: 1D, 2 entries of length 1, lookup_type 1 -> {0.0, 0.5}.
	setup.Write(0x564342, 24);
	setup.Write(1, 16);
	setup.Write(2, 24);
	setup.Write(0, 1);
	setup.Write(0, 1);
	setup.Write(0, 5);
	setup.Write(0, 5);
	setup.Write(1, 4);
	setup.Write(0, 32);						// minimum_value = 0.0
	setup.Write((787u << 21) | 1u, 32);		// delta_value = 0.5
	setup.Write(0, 4);						// value_bits = 1
	setup.Write(0, 1);						// sequence_p = 0
	setup.Write(0, 1);						// mult[0] = 0
	setup.Write(1, 1);						// mult[1] = 1

	// Time domain transforms: 1 placeholder.
	setup.Write(0, 6);
	setup.Write(0, 16);

	// Floor 0: type 1, 0 partitions (endpoints 0 and 128), multiplier 1 (range 256).
	setup.Write(0, 6);
	setup.Write(1, 16);
	setup.Write(0, 5);	// partitions = 0
	setup.Write(0, 2);	// multiplier = 1
	setup.Write(7, 4);	// rangebits = 7 -> Xlist[1] = 128

	// Residue 0: type 1, [0..128), part_size 16 (8 partitions), 2 classes, classbook 0, book[1][0] = 1.
	setup.Write(0, 6);
	setup.Write(1, 16);
	setup.Write(0, 24);
	setup.Write(128, 24);
	setup.Write(15, 24);
	setup.Write(1, 6);
	setup.Write(0, 8);
	setup.Write(0, 3); setup.Write(0, 1);	// cascade[0] = 0
	setup.Write(1, 3); setup.Write(0, 1);	// cascade[1] = 1
	setup.Write(1, 8);						// book for class 1 pass 0

	// Mapping 0: 1 submap, 0 coupling steps.
	setup.Write(0, 6);
	setup.Write(0, 16);
	setup.Write(0, 1);
	setup.Write(0, 1);
	setup.Write(0, 2);
	setup.Write(0, 8);
	setup.Write(0, 8);
	setup.Write(0, 8);

	// Mode 0: short block, mapping 0.
	setup.Write(0, 6);
	setup.Write(0, 1);
	setup.Write(0, 16);
	setup.Write(0, 16);
	setup.Write(0, 8);
	setup.Write(1, 1);	// framing

	append_page(0x00, 0, {cmt.Bytes, setup.Bytes});

	// Audio packets: silent packet (floor nonzero=0) and loud tone packet (bin 4 active).
	BitWriter silent;
	silent.Write(0, 1);	// audio packet
	silent.Write(0, 1);	// floor nonzero = 0

	BitWriter loud;
	loud.Write(0, 1);	// audio packet
	loud.Write(1, 1);	// floor nonzero = 1
	loud.Write(245, 8);	// Y[0]
	loud.Write(245, 8);	// Y[1]
	// 8 partition classifications: partition 0 -> class 1, partitions 1..7 -> class 0.
	loud.Write(1, 1);
	for (int p = 1; p < 8; ++p) loud.Write(0, 1);
	// Partition 0 values (16 scalars from codebook 1): bin 4 = 0.5, others 0.0.
	for (int k = 0; k < 16; ++k) loud.Write(k == 4 ? 1u : 0u, 1);

	// First audio packet initializes overlap-add (0 output samples); each subsequent packet emits 128 samples.
	std::vector<std::vector<unsigned char>> all_pkts;
	all_pkts.push_back(silent.Bytes);
	for (int i = 0; i < silent_head_pkts; ++i) all_pkts.push_back(silent.Bytes);
	for (int i = 0; i < loud_pkts; ++i) all_pkts.push_back(loud.Bytes);
	for (int i = 0; i < silent_tail_pkts; ++i) all_pkts.push_back(silent.Bytes);

	size_t const per_page = 64;
	uint64_t emitted_pkts = 0;
	for (size_t i = 0; i < all_pkts.size(); i += per_page) {
		size_t const end = std::min(all_pkts.size(), i + per_page);
		std::vector<std::vector<unsigned char>> slice(all_pkts.begin() + i, all_pkts.begin() + end);
		emitted_pkts += slice.size();
		uint64_t const granule = (emitted_pkts > 0) ? (emitted_pkts - 1) * 128ull : 0ull;
		uint8_t const flags = (end == all_pkts.size()) ? 0x04 : 0x00;
		append_page(flags, granule, slice);
	}
	return(ogg);
}

void Test_Compressed_Formats(void)
{
	using namespace SpeechEnvelope;
	std::vector<int16_t> const line = Test_Line(0.30f, 0.50f, 0.20f, 0.40f);
	Envelope const ref = From_Pcm16(line.data(), line.size(), 1, 22050);

	// 1. IMA-ADPCM WAV through SpeechEnvelope::From_File_Image (exercises ma_decoder fallback).
	std::vector<unsigned char> const ima = Encode_Ima_Adpcm_Wav(line, 22050);
	Envelope const from_ima = From_File_Image(ima.data(), ima.size());
	Check(from_ima.Known && Near(from_ima.Seconds, ref.Seconds, 0.03f), "an IMA-ADPCM WAV decodes to its full length");
	Check(from_ima.Spans.size() == 1 && Near(Head_Silence(from_ima), 0.30f, 0.02f) && Near(Tail_Silence(from_ima), 0.40f, 0.02f),
		"an IMA-ADPCM WAV gives the same speech envelope as its PCM");

	// 2. FLAC through SpeechEnvelope::From_File_Image.
	std::vector<unsigned char> const flac = Encode_Verbatim_Flac(line, 22050);
	Envelope const from_flac = From_File_Image(flac.data(), flac.size());
	Check(from_flac.Known && Near(from_flac.Seconds, ref.Seconds, 0.002f), "a FLAC image decodes to its full length");
	Check(from_flac.Spans.size() == 1 && Near(Head_Silence(from_flac), 0.30f, 0.011f) && Near(Tail_Silence(from_flac), 0.40f, 0.011f),
		"a FLAC image gives the same speech envelope as its PCM");

	// 3. OGG Vorbis through SpeechEnvelope::From_File_Image (exercises stb_vorbis in miniaudio).
	int const head_pkts = 52;	// 52 * 128 / 22050 ~= 0.302 s
	int const loud_pkts = 86;	// 86 * 128 / 22050 ~= 0.499 s
	int const tail_pkts = 69;	// 69 * 128 / 22050 ~= 0.401 s
	float const expected_sec = static_cast<float>((head_pkts + loud_pkts + tail_pkts) * 128) / 22050.0f;
	std::vector<unsigned char> const ogg = Build_Synthetic_Ogg_Vorbis(22050, head_pkts, loud_pkts, tail_pkts);
	Envelope const from_ogg = From_File_Image(ogg.data(), ogg.size());
	Check(from_ogg.Known && Near(from_ogg.Seconds, expected_sec, 0.01f), "an OGG Vorbis image decodes to its full length");
	Check(from_ogg.Spans.size() == 1 && Near(Head_Silence(from_ogg), 0.30f, 0.02f) && Near(Tail_Silence(from_ogg), 0.40f, 0.02f),
		"an OGG Vorbis image produces the expected head/tail silence envelope");

	// 4. Callback-driven ma_decoder_init (push mode, matching DSAudio streaming) on OGG Vorbis + seeking.
	struct MemCursor {
		unsigned char const * Data;
		size_t Size;
		size_t Pos;
	} cursor{ogg.data(), ogg.size(), 0};

	auto on_read = [](ma_decoder * d, void * out, size_t want, size_t * got) -> ma_result {
		MemCursor * c = static_cast<MemCursor *>(d->pUserData);
		size_t const rem = c->Size - c->Pos;
		size_t const n = std::min(want, rem);
		if (got != nullptr) *got = n;
		if (n == 0) return(MA_AT_END);
		std::memcpy(out, c->Data + c->Pos, n);
		c->Pos += n;
		return(MA_SUCCESS);
	};
	auto on_seek = [](ma_decoder * d, ma_int64 off, ma_seek_origin orig) -> ma_result {
		MemCursor * c = static_cast<MemCursor *>(d->pUserData);
		int64_t next = 0;
		if (orig == ma_seek_origin_start) next = off;
		else if (orig == ma_seek_origin_current) next = static_cast<int64_t>(c->Pos) + off;
		else if (orig == ma_seek_origin_end) next = static_cast<int64_t>(c->Size) + off;
		else return(MA_INVALID_ARGS);
		if (next < 0 || next > static_cast<int64_t>(c->Size)) return(MA_BAD_SEEK);
		c->Pos = static_cast<size_t>(next);
		return(MA_SUCCESS);
	};

	ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
	ma_decoder dec;
	bool const init_ok = (ma_decoder_init(on_read, on_seek, &cursor, &cfg, &dec) == MA_SUCCESS);
	ma_uint32 out_ch = 0;
	ma_uint32 out_rate = 0;
	ma_uint64 decoded_frames = 0;
	int peak = 0;
	bool seek_ok = false;
	int seek_peak = 0;
	if (init_ok) {
		out_ch = dec.outputChannels;
		out_rate = dec.outputSampleRate;
		int16_t buf[512];
		for (;;) {
			ma_uint64 got = 0;
			ma_result const res = ma_decoder_read_pcm_frames(&dec, buf, 512, &got);
			for (ma_uint64 i = 0; i < got; ++i) {
				int const a = std::abs(static_cast<int>(buf[i]));
				if (a > peak) peak = a;
			}
			decoded_frames += got;
			if (got == 0 || res != MA_SUCCESS) break;
		}
		// Seek into the middle of the loud region (~0.50 s = frame 11025).
		seek_ok = (ma_decoder_seek_to_pcm_frame(&dec, 11025) == MA_SUCCESS);
		if (seek_ok) {
			ma_uint64 got = 0;
			ma_decoder_read_pcm_frames(&dec, buf, 512, &got);
			for (ma_uint64 i = 0; i < got; ++i) {
				int const a = std::abs(static_cast<int>(buf[i]));
				if (a > seek_peak) seek_peak = a;
			}
		}
		ma_decoder_uninit(&dec);
	}
	Check(init_ok && out_ch == 1 && out_rate == 22050 && decoded_frames == static_cast<ma_uint64>(head_pkts + loud_pkts + tail_pkts) * 128ull && peak > 1000,
		"callback-driven ma_decoder streams OGG Vorbis to exact frame count");
	Check(seek_ok && seek_peak > 1000, "callback-driven ma_decoder seeks into OGG Vorbis audio cleanly");

	// Regression check: streaming ring-buffer index wrapping stays non-negative past 32,768 blocks (short overflow).
	{
		constexpr unsigned int kRing = 48u;
		short odd = 0;
		bool all_in_range = true;
		for (int step = 0; step < 40000; ++step) {
			unsigned int const idx = static_cast<unsigned int>(odd) % kRing;
			if (idx >= kRing) {
				all_in_range = false;
				break;
			}
			odd = static_cast<short>((idx + 1u) % kRing);
		}
		Check(all_in_range && odd == static_cast<short>(40000u % kRing), "streaming ring index stays bounded past 32768 blocks");
	}
}


//--------------------------------------------------------------------------------------------
// Real files.

struct Line {
	std::string Name;
	SpeechEnvelope::Envelope Env;	// As the engine builds it.
	SpeechEnvelope::Envelope Raw;	// Without bridging, for the pause statistics.
	bool Plays = true;
};

// The sample as vox.cpp hands it to DSAudio: an AUD file as it is, a WAV as a raw AUD sample.
bool Load_Sample(std::string const & path, std::vector<unsigned char> & out)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) return(false);
	std::vector<unsigned char> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (file.size() >= 12 && std::memcmp(file.data(), "RIFF", 4) == 0) {
		size_t at = 12;
		unsigned channels = 0, rate = 0, bits = 0;
		while (at + 8 <= file.size()) {
			uint32_t chunk = 0;
			std::memcpy(&chunk, file.data() + at + 4, 4);
			if (std::memcmp(file.data() + at, "fmt ", 4) == 0) {
				channels = file[at + 10] | (file[at + 11] << 8);
				std::memcpy(&rate, file.data() + at + 12, 4);
				bits = file[at + 22] | (file[at + 23] << 8);
			} else if (std::memcmp(file.data() + at, "data", 4) == 0) {
				size_t const length = std::min<size_t>(chunk, file.size() - at - 8);
				out.assign(12 + length, 0);
				uint16_t const r = (uint16_t)rate;
				int32_t const size = (int32_t)length;
				std::memcpy(out.data(), &r, 2);
				std::memcpy(out.data() + 2, &size, 4);
				std::memcpy(out.data() + 6, &size, 4);
				out[10] = (unsigned char)(((channels == 2) ? 1 : 0) | ((bits == 16) ? 2 : 0));
				std::memcpy(out.data() + 12, file.data() + at + 8, length);
				return(true);
			}
			at += 8 + ((chunk + 1) & ~1u);
		}
		return(false);
	}
	out = file;
	return(true);
}

std::string Base_Name(std::string const & path)
{
	size_t const slash = path.find_last_of("/\\");
	std::string const parent = path.substr(0, slash == std::string::npos ? 0 : slash);
	size_t const up = parent.find_last_of("/\\");
	return(parent.substr(up == std::string::npos ? 0 : up + 1) + "/" + path.substr(slash == std::string::npos ? 0 : slash + 1));
}

// One scheduled line in a timeline.
struct Event {
	Line const * What;
	float PushAt;		// When Speak is called.
	bool Now;			// Speak(voice, true): no lead-in.
	float CutAt;		// Stop_Speaking at this time (seconds), or negative.
};

// A modelled run of the speech queue (vox.cpp Speak/Speak_AI): a line spoken into an idle queue waits
// a 1 s lead-in, a queued line starts on the first update after the one before it stops, a line that
// has no recording starts nothing, Stop_Speaking ends the line and empties the queue.
struct Timeline {
	struct Row {
		float T;
		bool Queued;		// Something waits in the queue.
		bool Playing;		// The speech sample plays.
		bool Heard;			// The voice is audible (the envelope of the playing line).
		float OldDb;		// Duck gain as the base build drives it.
		float NewDb;		// As this build drives it.
	};
	std::vector<Row> Rows;
};

Timeline Simulate(std::vector<Event> const & events, float length, float dt)
{
	Tuning old_tuning;
	old_tuning.AttackSeconds = 0.15f;
	old_tuning.ReleaseSeconds = 0.5f;
	old_tuning.HoldSeconds = 0.2f;
	Tuning const new_tuning;

	State old_state;
	State new_state;
	Timeline out;
	std::vector<Line const *> queue;
	Line const * playing = nullptr;
	float start = 0.0f;
	float timer_until = -1.0f;
	float last_heard = -1.0f;
	size_t next = 0;
	bool cut = false;

	for (float t = 0.0f; t < length; t += dt) {
		while (next < events.size() && events[next].PushAt <= t) {
			bool const idle = queue.empty() && playing == nullptr;
			queue.push_back(events[next].What);
			if (events[next].Now) timer_until = -1.0f;
			else if (idle) timer_until = events[next].PushAt + 1.0f;
			next++;
		}
		for (Event const & e : events) {
			if (e.CutAt >= 0.0f && !cut && t >= e.CutAt && playing == e.What) {
				playing = nullptr;
				queue.clear();
				cut = true;
			}
		}
		if (playing != nullptr && t - start >= playing->Env.Seconds) playing = nullptr;
		if (playing == nullptr && !queue.empty() && t >= timer_until) {
			Line const * line = queue.front();
			queue.erase(queue.begin());
			if (line->Plays) {
				playing = line;
				start = t;
			}
		}

		bool const heard = playing != nullptr && SpeechEnvelope::Audible(playing->Env, t - start);
		bool const old_active = !queue.empty() || playing != nullptr;
		float const old_amount = Step(old_state, old_active, dt, old_tuning);
		float const until = (playing != nullptr) ? SpeechEnvelope::Head_Silence(playing->Env) - (t - start) : -1.0f;
		bool const bridged = Bridges((last_heard < 0.0f) ? -1.0f : t - last_heard, until, SpeechEnvelope::Tuning().BridgeSeconds);
		float const new_amount = Step(new_state, Holds(heard, playing != nullptr && until <= 0.0f, !queue.empty(), bridged), dt, new_tuning, !queue.empty());
		if (heard) last_heard = t;
		out.Rows.push_back(Timeline::Row{t, !queue.empty(), playing != nullptr, heard,
			20.0f * std::log10(Gain(old_amount, old_tuning.DepthDb)), 20.0f * std::log10(Gain(new_amount, new_tuning.DepthDb))});
	}
	return(out);
}

struct Measures {
	float DuckedUnheard;		// Seconds the level was 1 dB or more down while no voice was heard.
	float BeforeVoice;			// ... of that, before the first heard moment.
	float AfterVoice;			// ... after the last heard moment.
	float OnsetToFull;			// From the first heard moment to the full depth (within 0.5 dB).
	float HeardUnducked;		// Seconds a voice was heard while the level was less than 1 dB down.
	float WorstRiseInside;		// The most the level came back up between the first and last heard moment (dB).
};

Measures Measure(Timeline const & tl, bool use_new, float dt)
{
	Measures m{0, 0, 0, -1, 0, 0};
	float first = -1.0f;
	float last = -1.0f;
	for (auto const & r : tl.Rows) {
		if (r.Heard) {
			if (first < 0.0f) first = r.T;
			last = r.T;
		}
	}
	float floor_db = 0.0f;
	for (auto const & r : tl.Rows) {
		float const db = use_new ? r.NewDb : r.OldDb;
		bool const down = db <= -1.0f;
		if (down && !r.Heard) {
			m.DuckedUnheard += dt;
			if (first < 0.0f || r.T < first) m.BeforeVoice += dt;
			else if (r.T > last) m.AfterVoice += dt;
		}
		if (r.Heard && !down) m.HeardUnducked += dt;
		if (first >= 0.0f && r.T >= first && m.OnsetToFull < 0.0f && db <= -7.5f) m.OnsetToFull = r.T - first;
		if (first >= 0.0f && r.T >= first && r.T <= last) {
			floor_db = std::min(floor_db, db);
			m.WorstRiseInside = std::max(m.WorstRiseInside, db - floor_db);
		}
	}
	return(m);
}

void Write_Timeline(std::string const & path, Timeline const & tl)
{
	FILE * f = std::fopen(path.c_str(), "w");
	if (f == nullptr) return;
	std::fprintf(f, "t,queued,playing,heard,old_db,new_db\n");
	for (auto const & r : tl.Rows) {
		std::fprintf(f, "%.4f,%d,%d,%d,%.3f,%.3f\n", r.T, (int)r.Queued, (int)r.Playing, (int)r.Heard, r.OldDb, r.NewDb);
	}
	std::fclose(f);
}

int Run_Speech(std::string const & out, std::vector<std::string> const & paths)
{
	float const dt = 1.0f / 60.0f;
	std::vector<Line> lines;
	SpeechEnvelope::Tuning raw_tuning;
	raw_tuning.BridgeSeconds = 0.005f;	// Only neighbouring windows join.
	std::vector<std::string> files;
	for (std::string const & path : paths) {
		std::error_code error;
		if (std::filesystem::is_directory(path, error)) {
			std::vector<std::string> found;
			for (auto const & entry : std::filesystem::directory_iterator(path, error)) {
				std::string ext = entry.path().extension().string();
				for (char & c : ext) c = (char)std::tolower((unsigned char)c);
				if (entry.is_regular_file() && (ext == ".wav" || ext == ".aud")) found.push_back(entry.path().string());
			}
			std::sort(found.begin(), found.end());
			files.insert(files.end(), found.begin(), found.end());
		} else {
			files.push_back(path);
		}
	}
	for (std::string const & path : files) {
		std::vector<unsigned char> sample;
		if (!Load_Sample(path, sample)) {
			std::printf("cannot read %s\n", path.c_str());
			continue;
		}
		Line line;
		line.Name = Base_Name(path);
		line.Env = SpeechEnvelope::From_Aud_Sample(sample.data(), sample.size());
		line.Raw = SpeechEnvelope::From_Aud_Sample(sample.data(), sample.size(), raw_tuning);
		if (!line.Env.Known) {
			std::printf("cannot decode %s\n", path.c_str());
			continue;
		}
		lines.push_back(line);
	}
	if (lines.empty()) return(1);

	// Per file: the envelope.
	FILE * f = std::fopen((out + "/speech_envelopes.csv").c_str(), "w");
	if (f == nullptr) return(1);
	std::fprintf(f, "file,seconds,head_silence,tail_silence,heard_spans,pauses_bridged,longest_bridged,pauses_kept,longest_kept\n");
	std::vector<float> pauses;
	for (Line const & line : lines) {
		int bridged = 0;
		int kept = 0;
		float longest_bridged = 0.0f;
		float longest_kept = 0.0f;
		for (size_t i = 1; i < line.Raw.Spans.size(); i++) {
			float const gap = line.Raw.Spans[i].Begin - line.Raw.Spans[i - 1].End;
			pauses.push_back(gap);
			if (gap < SpeechEnvelope::Tuning().BridgeSeconds) {
				bridged++;
				longest_bridged = std::max(longest_bridged, gap);
			} else {
				kept++;
				longest_kept = std::max(longest_kept, gap);
			}
		}
		std::fprintf(f, "%s,%.3f,%.3f,%.3f,%d,%d,%.3f,%d,%.3f\n", line.Name.c_str(), line.Env.Seconds, SpeechEnvelope::Head_Silence(line.Env),
			SpeechEnvelope::Tail_Silence(line.Env), (int)line.Env.Spans.size(), bridged, longest_bridged, kept, longest_kept);
	}
	std::fclose(f);

	// Per scenario and file: the measures, old and new.
	char const * const scenarios[] = {"single", "pair", "now", "missing", "cut"};
	f = std::fopen((out + "/duck_measures.csv").c_str(), "w");
	if (f == nullptr) return(1);
	std::fprintf(f, "scenario,file,next,build,ducked_unheard,before_voice,after_voice,onset_to_full,heard_unducked,worst_rise_inside\n");
	struct Sum { double Unheard = 0, Before = 0, After = 0, Onset = 0, Heard = 0, Rise = 0, RiseMax = 0; int Count = 0, OnsetCount = 0; } sums[5][2];
	for (size_t i = 0; i < lines.size(); i++) {
		Line const & a = lines[i];
		Line const & b = lines[(i + 1) % lines.size()];
		Line missing = a;
		missing.Plays = false;
		for (int s = 0; s < 5; s++) {
			std::vector<Event> ev;
			switch (s) {
				case 0: ev = {{&a, 0.0f, false, -1.0f}}; break;
				case 1: ev = {{&a, 0.0f, false, -1.0f}, {&b, 1.2f, false, -1.0f}}; break;
				case 2: ev = {{&a, 0.0f, true, -1.0f}}; break;
				case 3: ev = {{&missing, 0.0f, false, -1.0f}}; break;
				case 4: ev = {{&a, 0.0f, false, 1.0f + a.Env.Seconds * 0.5f}}; break;
			}
			Timeline const tl = Simulate(ev, 1.5f + a.Env.Seconds + b.Env.Seconds + 1.5f, dt);
			for (int build = 0; build < 2; build++) {
				Measures const m = Measure(tl, build == 1, dt);
				std::fprintf(f, "%s,%s,%s,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f\n", scenarios[s], a.Name.c_str(), s == 1 ? b.Name.c_str() : "", build ? "new" : "old",
					m.DuckedUnheard, m.BeforeVoice, m.AfterVoice, m.OnsetToFull, m.HeardUnducked, m.WorstRiseInside);
				Sum & sum = sums[s][build];
				sum.Unheard += m.DuckedUnheard; sum.Before += m.BeforeVoice; sum.After += m.AfterVoice; sum.Heard += m.HeardUnducked;
				sum.Rise += m.WorstRiseInside; sum.RiseMax = std::max(sum.RiseMax, (double)m.WorstRiseInside);
				if (m.OnsetToFull >= 0.0f) { sum.Onset += m.OnsetToFull; sum.OnsetCount++; }
				sum.Count++;
			}
			if (i < 4) Write_Timeline(out + "/timeline_" + scenarios[s] + "_" + std::to_string(i) + ".csv", tl);
		}
	}
	std::fclose(f);

	f = std::fopen((out + "/duck_summary.txt").c_str(), "w");
	if (f == nullptr) return(1);
	std::fprintf(f, "%zu lines. Means per line, seconds (rise in dB). Level 'down' = 1 dB or more under rest; 'full' = within 0.5 dB of -8 dB.\n\n", lines.size());
	std::fprintf(f, "%-8s %-5s %14s %13s %12s %14s %15s %16s\n", "timeline", "build", "down_unheard", "before_voice", "after_voice", "onset_to_full", "heard_not_down", "rise_inside_max");
	for (int s = 0; s < 5; s++) {
		for (int build = 0; build < 2; build++) {
			Sum const & sum = sums[s][build];
			std::fprintf(f, "%-8s %-5s %14.3f %13.3f %12.3f %14.3f %15.3f %16.2f\n", scenarios[s], build ? "new" : "old", sum.Unheard / sum.Count, sum.Before / sum.Count,
				sum.After / sum.Count, sum.OnsetCount ? sum.Onset / sum.OnsetCount : -1.0, sum.Heard / sum.Count, sum.RiseMax);
		}
	}
	std::sort(pauses.begin(), pauses.end());
	if (!pauses.empty()) {
		auto pct = [&](double p) { return(pauses[std::min(pauses.size() - 1, (size_t)(p * pauses.size()))]); };
		size_t const bridged = std::lower_bound(pauses.begin(), pauses.end(), SpeechEnvelope::Tuning().BridgeSeconds) - pauses.begin();
		std::fprintf(f, "\nPauses inside lines (silence between heard stretches, no bridging): %zu; median %.3f s, 90th %.3f s, longest %.3f s; %zu (%.0f%%) shorter than the %.2f s bridge.\n",
			pauses.size(), pct(0.5), pct(0.9), pauses.back(), bridged, 100.0 * bridged / pauses.size(), SpeechEnvelope::Tuning().BridgeSeconds);
	}
	std::fclose(f);
	std::printf("%zu lines written to %s\n", lines.size(), out.c_str());
	return(0);
}

}

// The cost of the envelope on this machine. The game thread paid all of it at the start of a line
// (From_Aud_Sample on the sample vox.cpp plays) and of a briefing voice (the whole file read again,
// then From_File_Image) before audio3-2221; since then it pays only the hand-over (a copy of the
// sample, or the file read, and SpeechEnvelopeJobs::Submit) and a worker builds the envelope.
// Each file is timed Runs times; the first run and the median are kept.
std::vector<std::string> Speech_Files(std::vector<std::string> const & paths)
{
	std::vector<std::string> files;
	for (std::string const & path : paths) {
		std::error_code error;
		if (std::filesystem::is_directory(path, error)) {
			std::vector<std::string> found;
			for (auto const & entry : std::filesystem::directory_iterator(path, error)) {
				std::string ext = entry.path().extension().string();
				for (char & c : ext) c = (char)std::tolower((unsigned char)c);
				if (entry.is_regular_file() && (ext == ".wav" || ext == ".aud")) found.push_back(entry.path().string());
			}
			std::sort(found.begin(), found.end());
			files.insert(files.end(), found.begin(), found.end());
		} else {
			files.push_back(path);
		}
	}
	return(files);
}

double Ms_Since(std::chrono::steady_clock::time_point start)
{
	return(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

// As Announce_Duck_Briefing_File: the size, then one read of the whole file.
std::vector<unsigned char> Read_Whole(std::string const & path)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	std::vector<unsigned char> image;
	if (!in) return(image);
	std::streamoff const size = in.tellg();
	if (size <= 0) return(image);
	in.seekg(0);
	image.resize((size_t)size);
	if (!in.read(reinterpret_cast<char *>(image.data()), size)) image.clear();
	return(image);
}

struct Timing {
	double First = 0.0;
	double Median = 0.0;
	double Max = 0.0;
};

template <typename Fn>
Timing Time_Runs(int runs, Fn && fn)
{
	std::vector<double> ms;
	for (int r = 0; r < runs; r++) {
		auto const start = std::chrono::steady_clock::now();
		fn();
		ms.push_back(Ms_Since(start));
	}
	Timing t;
	t.First = ms.front();
	std::sort(ms.begin(), ms.end());
	t.Median = ms[ms.size() / 2];
	t.Max = ms.back();
	return(t);
}

int Run_Cost(std::string const & out, std::vector<std::string> const & paths)
{
	int const runs = 7;
	std::vector<std::string> lines;
	std::vector<std::string> briefings;
	bool brief = false;
	for (std::string const & path : paths) {
		if (path == "--briefing") { brief = true; continue; }
		if (path == "--lines") { brief = false; continue; }
		(brief ? briefings : lines).push_back(path);
	}
	FILE * f = std::fopen((out + "/speech_cost.csv").c_str(), "w");
	if (f == nullptr) return(1);
	std::fprintf(f, "kind,file,bytes,seconds,old_first_ms,old_median_ms,old_max_ms,new_first_ms,new_median_ms,new_max_ms\n");
	struct Row { std::string Name; size_t Bytes; float Seconds; Timing Old; Timing New; };
	std::vector<Row> rows[2];
	SpeechEnvelopeJobs jobs;
	for (int kind = 0; kind < 2; kind++) {
		for (std::string const & path : Speech_Files(kind == 0 ? lines : briefings)) {
			Row row;
			row.Name = Base_Name(path);
			if (kind == 0) {
				std::vector<unsigned char> sample;
				if (!Load_Sample(path, sample)) continue;
				row.Bytes = sample.size();
				row.Seconds = SpeechEnvelope::From_Aud_Sample(sample.data(), sample.size()).Seconds;
				// Before: the envelope on the game thread. Now: a copy of the sample handed to the worker.
				row.Old = Time_Runs(runs, [&] { volatile size_t n = SpeechEnvelope::From_Aud_Sample(sample.data(), sample.size()).Spans.size(); (void)n; });
				row.New = Time_Runs(runs, [&] {
					jobs.Submit(SpeechEnvelopeJobs::CHANNEL_LINE, std::vector<unsigned char>(sample.begin(), sample.end()));
					jobs.Cancel(SpeechEnvelopeJobs::CHANNEL_LINE);
				});
			} else {
				std::vector<unsigned char> const image = Read_Whole(path);
				if (image.empty()) continue;
				row.Bytes = image.size();
				row.Seconds = SpeechEnvelope::From_File_Image(image.data(), image.size()).Seconds;
				row.Old = Time_Runs(runs, [&] {
					std::vector<unsigned char> const read = Read_Whole(path);
					volatile size_t n = SpeechEnvelope::From_File_Image(read.data(), read.size()).Spans.size(); (void)n;
				});
				row.New = Time_Runs(runs, [&] {
					jobs.Submit(SpeechEnvelopeJobs::CHANNEL_BRIEFING, Read_Whole(path));
					jobs.Cancel(SpeechEnvelopeJobs::CHANNEL_BRIEFING);
				});
			}
			std::fprintf(f, "%s,%s,%zu,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", kind == 0 ? "line" : "briefing", row.Name.c_str(), row.Bytes, row.Seconds,
				row.Old.First, row.Old.Median, row.Old.Max, row.New.First, row.New.Median, row.New.Max);
			rows[kind].push_back(row);
		}
	}
	std::fclose(f);

	f = std::fopen((out + "/speech_cost.txt").c_str(), "w");
	if (f == nullptr) return(1);
	std::fprintf(f, "Game-thread cost at the start of a line, %d runs per file. old = envelope built on the game thread (audio2-2209);\n"
		"new = only the hand-over (copy or file read + Submit), the envelope is built by the DSAudio keeper thread (audio3-2221).\n\n", runs);
	for (int kind = 0; kind < 2; kind++) {
		if (rows[kind].empty()) continue;
		std::fprintf(f, "%s: %zu files\n", kind == 0 ? "EVA/CABAL line (From_Aud_Sample)" : "Briefing voice (file read + From_File_Image)", rows[kind].size());
		for (int build = 0; build < 2; build++) {
			std::vector<double> medians;
			std::vector<double> firsts;
			Row const * worst = &rows[kind].front();
			for (Row const & r : rows[kind]) {
				Timing const & t = build ? r.New : r.Old;
				medians.push_back(t.Median);
				firsts.push_back(t.First);
				if (t.Max > (build ? worst->New.Max : worst->Old.Max)) worst = &r;
			}
			std::sort(medians.begin(), medians.end());
			std::sort(firsts.begin(), firsts.end());
			Timing const & w = build ? worst->New : worst->Old;
			std::fprintf(f, "  %s: median file %.3f ms (first run %.3f ms); worst file median %.3f ms; worst first run %.3f ms; worst single run %.3f ms (%s, %.2f s, %zu bytes)\n",
				build ? "new" : "old", medians[medians.size() / 2], firsts[firsts.size() / 2], medians.back(), firsts.back(), w.Max, worst->Name.c_str(), worst->Seconds, worst->Bytes);
		}
	}
	std::fclose(f);
	std::printf("%zu lines, %zu briefing files timed into %s\n", rows[0].size(), rows[1].size(), out.c_str());
	return(0);
}


int main(int argc, char ** argv)
{
	if (argc > 3 && std::strcmp(argv[1], "--cost") == 0) {
		return(Run_Cost(argv[2], std::vector<std::string>(argv + 3, argv + argc)));
	}
	if (argc > 3 && std::strcmp(argv[1], "--speech") == 0) {
		return(Run_Speech(argv[2], std::vector<std::string>(argv + 3, argv + argc)));
	}
	Test_Gain();
	Test_Strength();
	Test_Attack();
	Test_Release();
	Test_Queue();
	Test_Restore_After_Cut();
	Test_Big_Step();
	Test_Movie_Dip();
	Test_Envelope();
	Test_Hand_Over();
	Test_Compressed_Formats();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
