/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "speechenvelope.h"

#include "soscomp.h"
#include "sosseek.h"
#include "vox.h"

#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// The control bytes at the head of an AUD sample (AUDHeaderType in audio.h).
#pragma pack(push, 1)
struct AudHeader {
	uint16_t Rate;
	int32_t Size;
	int32_t UncompSize;
	uint8_t Flags;
	uint8_t Compression;
};
#pragma pack(pop)
static_assert(sizeof(AudHeader) == 12, "AUD header is 12 bytes");

constexpr uint8_t FLAG_STEREO = 1;
constexpr uint8_t FLAG_16BIT = 2;
constexpr uint8_t COMP_NONE = 0;
constexpr uint8_t COMP_SOS = 99;
constexpr int32_t FRAME_MAGIC = 0xDEAF;


int Playback_Rate(int rate)
{
	// DSAudio plays anything between 20 and 24 kHz at 22050 Hz.
	return((rate > 20000 && rate < 24000) ? 22050 : rate);
}


void Append_Pcm(std::vector<int16_t> & out, unsigned char const * bytes, size_t count, bool sixteen)
{
	if (sixteen) {
		size_t const samples = count / 2;
		size_t const at = out.size();
		out.resize(at + samples);
		std::memcpy(out.data() + at, bytes, samples * 2);
	} else {
		for (size_t i = 0; i < count; i++) {
			out.push_back((int16_t)((int(bytes[i]) - 128) << 8));
		}
	}
}

}


SpeechEnvelope::Envelope SpeechEnvelope::From_Pcm16(int16_t const * samples, size_t frames, int channels, int rate, Tuning const & tuning)
{
	Envelope envelope;
	if (samples == nullptr || channels < 1 || rate <= 0) return(envelope);
	envelope.Known = true;
	envelope.Seconds = (float)frames / (float)rate;

	size_t const window = std::max<size_t>(1, (size_t)std::lround(tuning.WindowSeconds * rate));
	size_t const count = (frames + window - 1) / window;
	std::vector<float> level(count, -200.0f);
	float loudest = -200.0f;
	for (size_t w = 0; w < count; w++) {
		size_t const first = w * window;
		size_t const last = std::min(frames, first + window);
		double sum = 0.0;
		for (size_t f = first; f < last; f++) {
			double mix = 0.0;
			for (int c = 0; c < channels; c++) mix += samples[f * channels + c];
			mix /= (channels * 32768.0);
			sum += mix * mix;
		}
		double const rms = std::sqrt(sum / std::max<size_t>(1, last - first));
		level[w] = (rms > 1e-10) ? (float)(20.0 * std::log10(rms)) : -200.0f;
		loudest = std::max(loudest, level[w]);
	}

	float const threshold = std::max(loudest + tuning.RelativeDb, tuning.FloorDb);
	float const step = (float)window / (float)rate;
	for (size_t w = 0; w < count; w++) {
		if (level[w] < threshold) continue;
		float const begin = w * step;
		float const end = std::min((w + 1) * step, envelope.Seconds);
		if (!envelope.Spans.empty() && begin - envelope.Spans.back().End < tuning.BridgeSeconds) {
			envelope.Spans.back().End = end;
		} else {
			envelope.Spans.push_back(Span{begin, end});
		}
	}
	return(envelope);
}


bool SpeechEnvelope::Decode_Aud_Sample(void const * data, size_t size, std::vector<int16_t> & pcm, int & channels, int & rate)
{
	pcm.clear();
	if (data == nullptr || size < sizeof(AudHeader)) return(false);
	AudHeader header;
	std::memcpy(&header, data, sizeof(header));
	bool const stereo = (header.Flags & FLAG_STEREO) != 0;
	bool const sixteen = (header.Flags & FLAG_16BIT) != 0;
	channels = stereo ? 2 : 1;
	if (header.Size <= 0 || header.Rate == 0) return(false);

	unsigned char const * at = static_cast<unsigned char const *>(data) + sizeof(header);
	size_t left = std::min<size_t>(size - sizeof(header), (size_t)header.Size);

	if (header.Compression == COMP_NONE) {
		Append_Pcm(pcm, at, left - left % (size_t)(channels * (sixteen ? 2 : 1)), sixteen);
	} else if (header.Compression == COMP_SOS) {
		SosCompressInfo info;
		std::memset(&info, 0, sizeof(info));
		SosSeek::Start(info, stereo, sixteen);
		std::vector<unsigned char> frame;
		while (left >= sizeof(SosSeek::FrameHeader)) {
			SosSeek::FrameHeader fh;
			std::memcpy(&fh, at, sizeof(fh));
			if (fh.Magic != FRAME_MAGIC || fh.FrameSize == 0 || left - sizeof(fh) < fh.FrameSize) break;
			at += sizeof(fh);
			left -= sizeof(fh);
			frame.assign(fh.DataSize, 0);
			if (fh.FrameSize == fh.DataSize) {
				std::memcpy(frame.data(), at, fh.DataSize);
			} else if (!sosCODECDecodeFrame(&info, at, fh.FrameSize, fh.DataSize, frame.data())) {
				break;
			}
			Append_Pcm(pcm, frame.data(), frame.size(), sixteen);
			at += fh.FrameSize;
			left -= fh.FrameSize;
		}
	} else {
		return(false);
	}
	rate = Playback_Rate(header.Rate);
	return(true);
}


SpeechEnvelope::Envelope SpeechEnvelope::From_Aud_Sample(void const * data, size_t size, Tuning const & tuning)
{
	std::vector<int16_t> pcm;
	int channels = 0;
	int rate = 0;
	if (!Decode_Aud_Sample(data, size, pcm, channels, rate)) return(Envelope());
	return(From_Pcm16(pcm.data(), pcm.size() / channels, channels, rate, tuning));
}


SpeechEnvelope::Envelope SpeechEnvelope::From_File_Image(void const * data, size_t size, Tuning const & tuning)
{
	if (data == nullptr || size < 12) return(Envelope());
	unsigned char const * bytes = static_cast<unsigned char const *>(data);
	bool const is_riff = std::memcmp(bytes, "RIFF", 4) == 0;
	bool const is_ogg = std::memcmp(bytes, "OggS", 4) == 0;
	bool const is_flac = std::memcmp(bytes, "fLaC", 4) == 0;
	if (!is_riff && !is_ogg && !is_flac) {
		return(From_Aud_Sample(data, size, tuning));
	}
	if (is_riff) {
		unsigned rate = 0;
		unsigned channels = 0;
		unsigned bits = 0;
		size_t offset = 0;
		size_t length = 0;
		if (Parse_Speech_WAV_Memory(bytes, size, size, rate, channels, bits, offset, length)) {
			std::vector<int16_t> pcm;
			Append_Pcm(pcm, bytes + offset, length, bits == 16);
			return(From_Pcm16(pcm.data(), pcm.size() / channels, (int)channels, Playback_Rate((int)rate), tuning));
		}
	}

	ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
	ma_decoder decoder;
	if (ma_decoder_init_memory(data, size, &config, &decoder) != MA_SUCCESS) {
		return(Envelope());
	}
	int channels = static_cast<int>(decoder.outputChannels);
	int rate = static_cast<int>(decoder.outputSampleRate);
	if (channels > 2) {
		ma_decoder_uninit(&decoder);
		config = ma_decoder_config_init(ma_format_s16, 2, 0);
		if (ma_decoder_init_memory(data, size, &config, &decoder) != MA_SUCCESS) {
			return(Envelope());
		}
		channels = static_cast<int>(decoder.outputChannels);
		rate = static_cast<int>(decoder.outputSampleRate);
	}
	std::vector<int16_t> pcm;
	if ((channels == 1 || channels == 2) && rate >= 4000) {
		int16_t chunk[4096];
		size_t const max_samples = 32u * 1024u * 1024u;
		while (pcm.size() < max_samples) {
			ma_uint64 got = 0;
			ma_decoder_read_pcm_frames(&decoder, chunk, 4096 / static_cast<ma_uint64>(channels), &got);
			if (got == 0) break;
			size_t const count = std::min(static_cast<size_t>(got) * static_cast<size_t>(channels), max_samples - pcm.size());
			pcm.insert(pcm.end(), chunk, chunk + count);
		}
	}
	ma_decoder_uninit(&decoder);
	if (pcm.empty() || channels < 1 || channels > 2 || rate < 4000) {
		return(Envelope());
	}
	return(From_Pcm16(pcm.data(), pcm.size() / static_cast<size_t>(channels), channels, Playback_Rate(rate), tuning));
}


bool SpeechEnvelope::Audible(Envelope const & envelope, float seconds)
{
	if (!envelope.Known) return(true);
	for (Span const & span : envelope.Spans) {
		if (seconds < span.Begin) return(false);
		if (seconds < span.End) return(true);
	}
	return(false);
}


float SpeechEnvelope::Head_Silence(Envelope const & envelope)
{
	return(envelope.Spans.empty() ? envelope.Seconds : envelope.Spans.front().Begin);
}


float SpeechEnvelope::Tail_Silence(Envelope const & envelope)
{
	return(envelope.Spans.empty() ? envelope.Seconds : envelope.Seconds - envelope.Spans.back().End);
}
