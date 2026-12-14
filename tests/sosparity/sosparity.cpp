/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Holds the SOS ADPCM decoders in soscodec.cpp to the output the assembly they replaced
// produced. The vectors in sosgolden.h were recorded from that assembly before it was
// removed; this replays each one and compares the decoded bytes and the stream state left
// behind. Needs no game data.

#include "soscomp.h"
#include "sosseek.h"
#include "vqalib/cmp.h"

#include "sosgolden.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int const SRCMAX = 8192;
int const DSTMAX = 65536;
unsigned char const GUARD = 0xA5;

unsigned char SourceStore[SRCMAX + 16];
unsigned char DestStore[DSTMAX];

unsigned int Seed = 0;

int Failures = 0;
int Checked = 0;


unsigned int Next_Random(void)
{
	Seed = Seed * 1103515245u + 12345u;
	return(Seed >> 8);
}


// Must reproduce the generator's pattern exactly or every vector misses.
void Fill_Source(unsigned int seed)
{
	Seed = seed;
	for (int i = 0; i < SRCMAX + 16; i++) {
		SourceStore[i] = (unsigned char)(Next_Random() & 0xFF);
	}
}


unsigned long long Hash(unsigned char const * data, int size)
{
	unsigned long long hash = 1469598103934665603ULL;
	for (int i = 0; i < size; i++) {
		hash ^= (unsigned long long)data[i];
		hash *= 1099511628211ULL;
	}
	return(hash);
}


unsigned long long Dest_Hash(int bytes)
{
	return(Hash(DestStore, bytes + 64));
}


void Report(SosGoldenCase const & test, char const * what, long long expected, long long got)
{
	char const * name = "sosCODEC";

	if (test.Codec == 1) {
		name = "General_sosCODEC";
	} else if (test.Codec == 2) {
		name = "VQA_sosCODEC";
	}

	std::printf("FAILED %s %d bit %d channel %d bytes align %d: %s expected %lld, got %lld\n",
		name, test.BitSize, test.Channels, test.Bytes, test.SourceAlign, what, expected, got);
	Failures++;
}


void Check(SosGoldenCase const & test, char const * what, long long expected, long long got)
{
	if (expected != got) {
		Report(test, what, expected, got);
	}
}


void Run_Case(SosGoldenCase const & test)
{
	Fill_Source(test.Seed);
	std::memset(DestStore, GUARD, sizeof(DestStore));

	if (test.Codec == 2) {
		_VQA_SOS_COMPRESS_INFO info;
		std::memset(&info, 0, sizeof(info));
		VQA_sosCODECInitStream(&info);

		VQA_sosCODECDecompressData(SourceStore, DestStore, (unsigned short)test.BitSize, (unsigned short)test.Channels, (unsigned long)test.Bytes, &info);

		Check(test, "hash", (long long)test.Hash, (long long)Dest_Hash(test.Bytes));
		Check(test, "predicted", test.Predicted, info.dwPredicted);
		Check(test, "index", test.Index, info.wIndex);
		Check(test, "predicted2", test.Predicted2, info.dwPredicted2);
		Check(test, "index2", test.Index2, info.wIndex2);
		Checked++;
		return;
	}

	SosCompressInfo info;
	std::memset(&info, 0, sizeof(info));
	info.BitSize = (short)test.BitSize;
	info.ChannelCount = (short)test.Channels;

	if (test.Codec == 0) {
		sosCODECInitStream(&info);
	} else {
		General_sosCODECInitStream(&info);
	}

	info.BitSize = (short)test.BitSize;
	info.ChannelCount = (short)test.Channels;
	info.Source = (char *)(SourceStore + test.SourceAlign);
	info.Dest = (char *)DestStore;

	unsigned long returned = 0;

	if (test.Codec == 0) {
		returned = sosCODECDecompressData(&info, (unsigned long)test.Bytes);
	} else {
		returned = General_sosCODECDecompressData(&info, (unsigned long)test.Bytes);
	}

	Check(test, "hash", (long long)test.Hash, (long long)Dest_Hash(test.Bytes));
	Check(test, "return", (long long)test.Returned, (long long)returned);
	Check(test, "predicted", test.Predicted, info.Channels[0].Predicted);
	Check(test, "index", test.Index, info.Channels[0].Index);
	Check(test, "predicted2", test.Predicted2, info.Channels[1].Predicted);
	Check(test, "index2", test.Index2, info.Channels[1].Index);
	Checked++;
}

}	// namespace


namespace {

// The assembly's countdown was tested only after being decremented, so these requests never
// reached zero and ran away through both buffers. They must now decode nothing and return.
void Check_Runaway_Inputs(void)
{
	int const bits[] = {8, 8, 16, 16, 8, 16};
	int const channels[] = {1, 2, 1, 2, 2, 2};
	int const bytes[] = {0, 0, 0, 0, 3, 2};

	for (int i = 0; i < 6; i++) {
		Fill_Source(999u);
		std::memset(DestStore, GUARD, sizeof(DestStore));

		SosCompressInfo info;
		std::memset(&info, 0, sizeof(info));
		info.BitSize = (short)bits[i];
		info.ChannelCount = (short)channels[i];
		General_sosCODECInitStream(&info);
		info.BitSize = (short)bits[i];
		info.ChannelCount = (short)channels[i];
		info.Source = (char *)SourceStore;
		info.Dest = (char *)DestStore;

		General_sosCODECDecompressData(&info, (unsigned long)bytes[i]);

		bool untouched = true;
		for (int b = 0; b < 256; b++) {
			if (DestStore[b] != GUARD) {
				untouched = false;
				break;
			}
		}

		if (!untouched) {
			std::printf("FAILED General_sosCODEC %d bit %d channel %d bytes wrote to the destination\n",
				bits[i], channels[i], bytes[i]);
			Failures++;
		}

		Checked++;
	}
}

}	// namespace


namespace {

int32_t const FRAME_MAGIC = 0xDEAF;

struct MemoryReader {
	unsigned char const * Data;
	int Size;
	int Position;

	int Read(void * buffer, int bytes)
	{
		int const count = std::max(0, std::min(bytes, Size - Position));
		std::memcpy(buffer, Data + Position, (size_t)count);
		Position += count;
		return(count);
	}

	void Skip(int bytes) { Position += bytes; }
};


struct Frame {
	int Offset;		// Of the frame header in the stream.
	int FrameSize;
	int DataSize;
	int PcmOffset;	// Of the frame's first unpacked byte in a straight decode.
};


void Parse_Frames(std::vector<unsigned char> const & stream, std::vector<Frame> & frames, int & pcmbytes)
{
	frames.clear();
	pcmbytes = 0;
	size_t at = 0;
	while (at + sizeof(SosSeek::FrameHeader) <= stream.size()) {
		SosSeek::FrameHeader header;
		std::memcpy(&header, stream.data() + at, sizeof(header));
		if (header.Magic != FRAME_MAGIC || header.FrameSize == 0 || at + sizeof(header) + header.FrameSize > stream.size()) {
			break;
		}
		frames.push_back({(int)at, header.FrameSize, header.DataSize, pcmbytes});
		pcmbytes += header.DataSize;
		at += sizeof(header) + header.FrameSize;
	}
}


// A straight play: the frames in order through the decoders themselves, as DSAudio::Sample_Copy feeds them.
std::vector<unsigned char> Straight_Decode(std::vector<unsigned char> const & stream, bool stereo, bool sixteen)
{
	std::vector<Frame> frames;
	int pcmbytes = 0;
	Parse_Frames(stream, frames, pcmbytes);

	std::vector<unsigned char> pcm((size_t)pcmbytes + 64);
	SosCompressInfo info{};
	SosSeek::Start(info, stereo, sixteen);

	std::vector<unsigned char> staging;
	for (Frame const & frame : frames) {
		unsigned char const * body = stream.data() + frame.Offset + sizeof(SosSeek::FrameHeader);
		if (frame.FrameSize == frame.DataSize) {
			std::memcpy(pcm.data() + frame.PcmOffset, body, (size_t)frame.DataSize);
			continue;
		}
		staging.assign(body, body + frame.FrameSize);
		staging.resize(staging.size() + 8, 0);
		info.Source = (char *)staging.data();
		info.Dest = (char *)pcm.data() + frame.PcmOffset;
		if (info.BitSize == 16 && info.ChannelCount == 1) {
			sosCODECDecompressData(&info, (uint32_t)frame.DataSize);
		} else {
			General_sosCODECDecompressData(&info, (uint32_t)frame.DataSize);
		}
	}

	pcm.resize((size_t)pcmbytes);
	return(pcm);
}


// What a stream started at the reader's stop plays: Play_Sample_Handle's set-up, then the seed if there is one.
std::vector<unsigned char> Decode_From(std::vector<unsigned char> const & stream, int position, bool stereo, bool sixteen, SosChannel const * seed)
{
	SosCompressInfo info{};
	SosSeek::Start(info, stereo, sixteen);
	if (seed != nullptr) {
		info.Channels[0] = seed[0];
		info.Channels[1] = seed[1];
	}

	std::vector<unsigned char> pcm;
	std::vector<unsigned char> out;
	size_t at = (size_t)position;
	while (at + sizeof(SosSeek::FrameHeader) <= stream.size()) {
		SosSeek::FrameHeader header;
		std::memcpy(&header, stream.data() + at, sizeof(header));
		if (header.Magic != FRAME_MAGIC || header.FrameSize == 0 || at + sizeof(header) + header.FrameSize > stream.size()) {
			break;
		}
		out.assign(header.DataSize, 0);
		if (!sosCODECDecodeFrame(&info, stream.data() + at + sizeof(header), header.FrameSize, header.DataSize, out.data())) {
			break;
		}
		pcm.insert(pcm.end(), out.begin(), out.end());
		at += sizeof(header) + header.FrameSize;
	}
	return(pcm);
}


void Append_Frame(std::vector<unsigned char> & stream, unsigned char const * body, int fsize, int dsize)
{
	SosSeek::FrameHeader header{(uint16_t)fsize, (uint16_t)dsize, FRAME_MAGIC};
	unsigned char const * raw = (unsigned char const *)&header;
	stream.insert(stream.end(), raw, raw + sizeof(header));
	stream.insert(stream.end(), body, body + fsize);
}


/*
 * A score is one ADPCM stream cut into frames, so a stream started at a later frame has to begin
 * with the state the straight play has there. The walk must find that state; a cleared state,
 * which is what resuming did before, must not pass the same check.
 */
void Check_Seek_State(char const * name, bool stereo, bool sixteen)
{
	int const unpack = sixteen ? 4 : 2;
	int const fsize = 512;

	std::vector<unsigned char> stream;
	std::vector<unsigned char> body((size_t)fsize);
	Seed = stereo ? 77u : (sixteen ? 31u : 53u);
	for (int f = 0; f < 12; f++) {
		for (int i = 0; i < fsize; i++) {
			body[(size_t)i] = (unsigned char)(Next_Random() & 0xFF);
		}
		if (f == 5) {
			Append_Frame(stream, body.data(), 64, 64);
		} else {
			Append_Frame(stream, body.data(), fsize - (f % 3) * 4, (fsize - (f % 3) * 4) * unpack);
		}
	}

	std::vector<Frame> frames;
	int pcmbytes = 0;
	Parse_Frames(stream, frames, pcmbytes);
	std::vector<unsigned char> const straight = Straight_Decode(stream, stereo, sixteen);

	int const targets[] = {1, frames[3].PcmOffset, frames[3].PcmOffset + 100, frames[6].PcmOffset - 1, frames[6].PcmOffset, frames[10].PcmOffset + 7};
	for (int target : targets) {
		int boundary = 0;
		int expectedpos = 0;
		for (Frame const & frame : frames) {
			if (frame.PcmOffset + frame.DataSize > target) {
				expectedpos = frame.Offset;
				break;
			}
			boundary = frame.PcmOffset + frame.DataSize;
		}

		MemoryReader reader{stream.data(), (int)stream.size(), 0};
		SosCompressInfo walk{};
		SosSeek::Start(walk, stereo, sixteen);
		SosSeek::Result const result = SosSeek::Walk(reader, walk, target, FRAME_MAGIC);

		Checked++;
		if (result.SkippedUnpacked != boundary || result.SkippedPacked != expectedpos || reader.Position != expectedpos) {
			std::printf("FAILED seek %s to %d: skipped %d/%d, reader at %d, expected %d/%d\n", name, target,
				result.SkippedUnpacked, result.SkippedPacked, reader.Position, boundary, expectedpos);
			Failures++;
			continue;
		}

		std::vector<unsigned char> const tail(straight.begin() + boundary, straight.end());
		std::vector<unsigned char> const seeded = Decode_From(stream, reader.Position, stereo, sixteen, walk.Channels);

		Checked++;
		if (seeded != tail) {
			std::printf("FAILED seek %s to %d: resumed decode differs from the straight play\n", name, target);
			Failures++;
		}

		if (boundary == 0) {
			continue;
		}

		std::vector<unsigned char> const cleared = Decode_From(stream, reader.Position, stereo, sixteen, nullptr);
		Checked++;
		if (cleared == tail || (walk.Channels[0].Predicted == 0 && walk.Channels[0].Index == 0)) {
			std::printf("FAILED seek %s to %d: the check cannot tell a cleared state from the right one\n", name, target);
			Failures++;
		}
	}

	// The frame-level decode the walk uses must equal the straight play from the start.
	Checked++;
	if (Decode_From(stream, 0, stereo, sixteen, nullptr) != straight) {
		std::printf("FAILED %s: sosCODECDecodeFrame differs from the decoders it dispatches to\n", name);
		Failures++;
	}
}


/*
 * Optional check on real files: SosParity --aud <file.aud>... resumes each at 20, 40, 60 and 80
 * percent and compares the first seconds with a straight play.
 */
double Ac_Level(short const * samples, int count)
{
	if (count <= 0) {
		return(0.0);
	}
	double mean = 0.0;
	for (int i = 0; i < count; i++) {
		mean += samples[i];
	}
	mean /= count;
	double sum = 0.0;
	for (int i = 0; i < count; i++) {
		sum += (samples[i] - mean) * (samples[i] - mean);
	}
	return(std::sqrt(sum / count));
}


char const * Base_Name(char const * path)
{
	char const * name = path;
	for (char const * at = path; *at != '\0'; at++) {
		if (*at == '/' || *at == '\\') {
			name = at + 1;
		}
	}
	return(name);
}


int Check_Aud_File(char const * path)
{
	FILE * file = std::fopen(path, "rb");
	if (file == nullptr) {
		std::printf("%s: cannot open\n", path);
		return(1);
	}
	std::vector<unsigned char> data;
	unsigned char chunk[65536];
	size_t got = 0;
	while ((got = std::fread(chunk, 1, sizeof(chunk), file)) > 0) {
		data.insert(data.end(), chunk, chunk + got);
	}
	std::fclose(file);

	if (data.size() < 12) {
		std::printf("%s: too short\n", path);
		return(1);
	}
	uint16_t rate = 0;
	int32_t unpacked = 0;
	std::memcpy(&rate, data.data(), 2);
	std::memcpy(&unpacked, data.data() + 6, 4);
	unsigned char const flags = data[10];
	unsigned char const compression = data[11];
	if (compression != 99) {
		std::printf("%s: not an SOS stream (compression %d)\n", path, compression);
		return(1);
	}
	bool const stereo = (flags & 1) != 0;
	bool const sixteen = (flags & 2) != 0;
	if (!sixteen || stereo) {
		std::printf("%s: level check covers 16 bit mono only\n", path);
		return(1);
	}

	std::vector<unsigned char> const stream(data.begin() + 12, data.end());
	std::vector<unsigned char> const straight = Straight_Decode(stream, stereo, sixteen);
	int const second = (int)rate * 2;
	int bad = 0;

	for (int percent = 20; percent <= 80; percent += 20) {
		MemoryReader reader{stream.data(), (int)stream.size(), 0};
		SosCompressInfo walk{};
		SosSeek::Start(walk, stereo, sixteen);
		int const target = (int)((double)unpacked * (percent / 100.0));
		auto const started = std::chrono::steady_clock::now();
		SosSeek::Result const result = SosSeek::Walk(reader, walk, target, FRAME_MAGIC);
		double const walkms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();

		std::vector<unsigned char> const tail(straight.begin() + result.SkippedUnpacked, straight.end());
		std::vector<unsigned char> const seeded = Decode_From(stream, reader.Position, stereo, sixteen, walk.Channels);
		std::vector<unsigned char> const cleared = Decode_From(stream, reader.Position, stereo, sixteen, nullptr);

		auto level = [&](std::vector<unsigned char> const & pcm, int from, int to) {
			int const end = std::min(to, (int)std::min(pcm.size(), tail.size()));
			if (end <= from) {
				return(0.0);
			}
			double const ref = Ac_Level((short const *)(tail.data() + from), (end - from) / 2);
			return(ref > 0.0 ? 100.0 * Ac_Level((short const *)(pcm.data() + from), (end - from) / 2) / ref : 0.0);
		};

		bool const exact = (seeded == tail);
		if (!exact) {
			bad++;
		}
		std::printf("%-12s %3d%%  %6.1f s  resumed %5.0f%% %5.0f%%  %-9s  cleared state %5.0f%% %5.0f%%  walk %.2f ms\n",
			Base_Name(path), percent, result.SkippedUnpacked / (double)second, level(seeded, 0, second), level(seeded, second, second * 3),
			exact ? "identical" : "DIFFERS", level(cleared, 0, second), level(cleared, second, second * 3), walkms);
	}
	return(bad);
}

}	// namespace


int main(int argc, char ** argv)
{
	if (argc > 2 && std::strcmp(argv[1], "--aud") == 0) {
		std::printf("%-12s resume  at        level 0-1 s, 1-3 s, samples   with a cleared state (before)\n", "file");
		int bad = 0;
		for (int i = 2; i < argc; i++) {
			bad += Check_Aud_File(argv[i]);
		}
		return(bad == 0 ? 0 : 1);
	}

	for (int i = 0; i < SosGoldenCaseCount; i++) {
		Run_Case(SosGoldenCases[i]);
	}

	Check_Runaway_Inputs();
	Check_Seek_State("16 bit mono", false, true);
	Check_Seek_State("16 bit stereo", true, true);
	Check_Seek_State("8 bit mono", false, false);

	std::printf("%-52s %s\n", "SOS ADPCM decode matches the recorded assembly", Failures == 0 ? "ok" : "FAILED");
	std::printf("checked %d cases, %d mismatches\n", Checked, Failures);

	return(Failures == 0 ? 0 : 1);
}
