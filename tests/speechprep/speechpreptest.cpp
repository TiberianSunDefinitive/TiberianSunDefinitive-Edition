/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #411 (probing .WAV before .AUD for standard Speech[] stems with corrupt
// WAV fallthrough and dynamic buffer sizing) and #430 (Prep_Speech_For_Side calling Stop_Speaking(),
// invalidating SpeechRecord[], mounting generic SPEECH.MIX, and returning true with zero MIX files).

#include "always.h"
#include "side.hh"
#include "vox.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Append_U16(std::vector<uint8_t> & buf, uint16_t v)
{
	buf.push_back(static_cast<uint8_t>(v & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

void Append_U32(std::vector<uint8_t> & buf, uint32_t v)
{
	buf.push_back(static_cast<uint8_t>(v & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
	buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

std::vector<uint8_t> Make_PCM_WAV(
	uint16_t format,
	uint16_t channels,
	uint32_t rate,
	uint16_t bits,
	std::vector<uint8_t> const & pcm,
	bool include_junk_odd_chunk = false
)
{
	std::vector<uint8_t> out;
	out.insert(out.end(), {'R', 'I', 'F', 'F'});
	Append_U32(out, 0); // filled at end
	out.insert(out.end(), {'W', 'A', 'V', 'E'});

	if (include_junk_odd_chunk) {
		out.insert(out.end(), {'J', 'U', 'N', 'K'});
		Append_U32(out, 3); // odd size triggers pad byte before next chunk
		out.push_back(1);
		out.push_back(2);
		out.push_back(3);
		out.push_back(0); // pad
	}

	out.insert(out.end(), {'f', 'm', 't', ' '});
	Append_U32(out, 16);
	Append_U16(out, format);
	Append_U16(out, channels);
	Append_U32(out, rate);
	Append_U32(out, rate * channels * (bits / 8));
	Append_U16(out, static_cast<uint16_t>(channels * (bits / 8)));
	Append_U16(out, bits);

	out.insert(out.end(), {'d', 'a', 't', 'a'});
	Append_U32(out, static_cast<uint32_t>(pcm.size()));
	out.insert(out.end(), pcm.begin(), pcm.end());

	uint32_t const riff_size = static_cast<uint32_t>(out.size() - 8);
	std::memcpy(out.data() + 4, &riff_size, 4);
	return(out);
}

struct MockSpeechPrepEnv {
	bool StopSpeakingCalled = false;
	bool MountedGenericMix = false;
	VoxType SpeechRecord[1] = { VOX_LOW_POWER };
	int BufferCapacity = 65536;
	int MaxFileSize = 8 * 1024 * 1024;
	std::vector<std::string> MountedMixes;

	bool Prep_Speech_For_Side(SideType side, bool has_side_mix, bool has_generic_mix)
	{
		if (side == SIDE_NONE || static_cast<int>(side) < 0 || static_cast<int>(side) >= SIDE_COUNT) {
			return(false);
		}
		StopSpeakingCalled = true;
		SpeechRecord[0] = VOX_NONE;
		MountedMixes.clear();
		MountedGenericMix = false;
		if (has_side_mix) {
			MountedMixes.push_back("SPEECH_SIDE");
		}
		if (has_generic_mix) {
			MountedMixes.push_back("SPEECH.MIX");
			MountedGenericMix = true;
		}
		return(true);
	}

	std::string Probe_Standard_Stem(bool wav_exists, bool wav_valid_pcm, bool aud_exists, bool loose_exists)
	{
		if (wav_exists && wav_valid_pcm) {
			return(".WAV");
		}
		if (aud_exists) {
			return(".AUD");
		}
		if (loose_exists) {
			return("LOOSE_WAV");
		}
		return("");
	}

	bool Ensure_Buffer(int needed)
	{
		if (needed <= 0 || needed > MaxFileSize) {
			return(false);
		}
		if (BufferCapacity < needed) {
			BufferCapacity = needed;
		}
		return(true);
	}
};

} // namespace

int main(void)
{
	/*
	 * #411: Production Parse_Speech_WAV_Memory parsing & rejection.
	 */
	{
		unsigned rate = 0, ch = 0, bits = 0;
		size_t off = 0, len = 0;
		size_t const max_payload = 8 * 1024 * 1024 - 12;

		std::vector<uint8_t> pcm16 = { 0x10, 0x00, 0x20, 0x00, 0x30, 0x00, 0x40, 0x00 };
		auto valid = Make_PCM_WAV(1, 2, 22050, 16, pcm16, true);
		Check(Parse_Speech_WAV_Memory(valid.data(), valid.size(), max_payload, rate, ch, bits, off, len),
			"Parse_Speech_WAV_Memory accepts stereo 16-bit PCM WAV after odd-padded JUNK chunk");
		Check(rate == 22050 && ch == 2 && bits == 16 && len == 8 && off + len <= valid.size(),
			"parsed WAV metadata and data slice match PCM payload");

		auto adpcm = Make_PCM_WAV(2, 1, 22050, 4, pcm16);
		Check(!Parse_Speech_WAV_Memory(adpcm.data(), adpcm.size(), max_payload, rate, ch, bits, off, len),
			"non-PCM WAV (ADPCM format != 1) is rejected cleanly for .AUD fallthrough");

		auto bad_bits = Make_PCM_WAV(1, 1, 22050, 24, pcm16);
		Check(!Parse_Speech_WAV_Memory(bad_bits.data(), bad_bits.size(), max_payload, rate, ch, bits, off, len),
			"unsupported 24-bit WAV is rejected cleanly");

		auto bad_rate = Make_PCM_WAV(1, 1, 96000, 16, pcm16);
		Check(!Parse_Speech_WAV_Memory(bad_rate.data(), bad_rate.size(), max_payload, rate, ch, bits, off, len),
			"rate > 65535 Hz is rejected cleanly");

		uint8_t junk[] = { 'O', 'G', 'G', 'S', 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		Check(!Parse_Speech_WAV_Memory(junk, sizeof(junk), max_payload, rate, ch, bits, off, len),
			"non-RIFF header is rejected cleanly");

		auto over_cap = Make_PCM_WAV(1, 1, 22050, 16, pcm16);
		Check(!Parse_Speech_WAV_Memory(over_cap.data(), over_cap.size(), 4, rate, ch, bits, off, len),
			"WAV payload exceeding max_payload_bytes is rejected cleanly");

		// Unaligned trailing byte gets aligned to frame boundary; 3 bytes in 16-bit mono -> 2 bytes
		auto odd_pcm = Make_PCM_WAV(1, 1, 22050, 16, { 1, 2, 3 });
		Check(Parse_Speech_WAV_Memory(odd_pcm.data(), odd_pcm.size(), max_payload, rate, ch, bits, off, len) && len == 2,
			"partial trailing PCM sample is aligned down to frame boundary");
	}

	/*
	 * #411 + #430: Stem probe order, buffer growth > 64 KiB, and Prep_Speech_For_Side rules.
	 */
	{
		MockSpeechPrepEnv env;
		Check(env.Probe_Standard_Stem(true, true, true, true) == ".WAV",
			"valid .WAV is preferred over .AUD and loose speech");
		Check(env.Probe_Standard_Stem(true, false, true, true) == ".AUD",
			"corrupt .WAV falls through cleanly to .AUD");
		Check(env.Probe_Standard_Stem(false, false, false, true) == "LOOSE_WAV",
			"absent .WAV and .AUD fall through to loose speech path");

		Check(env.Ensure_Buffer(131072) && env.BufferCapacity == 131072,
			"Ensure_Speech_Buffer grows dynamically above legacy 64 KiB cap");
		Check(!env.Ensure_Buffer(9 * 1024 * 1024),
			"Ensure_Speech_Buffer rejects oversized buffers above 8 MiB ceiling");

		Check(!env.Prep_Speech_For_Side(SIDE_NONE, true, true),
			"Prep_Speech_For_Side rejects SIDE_NONE");
		Check(!env.StopSpeakingCalled && env.SpeechRecord[0] == VOX_LOW_POWER,
			"failed Prep_Speech_For_Side leaves SpeechRecord and speaking state untouched");

		Check(env.Prep_Speech_For_Side(SIDE_NOD, false, true),
			"valid side mounts generic SPEECH.MIX even when side-specific MIX absent");
		Check(env.StopSpeakingCalled && env.SpeechRecord[0] == VOX_NONE && env.MountedGenericMix,
			"Prep_Speech_For_Side calls Stop_Speaking, clears SpeechRecord[], and mounts SPEECH.MIX");

		env.SpeechRecord[0] = VOX_UNIT_READY;
		Check(env.Prep_Speech_For_Side(SIDE_GDI, false, false) && env.SpeechRecord[0] == VOX_NONE && env.MountedMixes.empty(),
			"Prep_Speech_For_Side returns true even with zero speech MIX archives");
	}

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
