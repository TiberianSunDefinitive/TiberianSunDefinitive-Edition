/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Plays every VQA file in a folder through VQALib without sound or a display, and checks each
// colour mode 4 frame two ways: the delta decoder's picture against the raw frame path of
// vqaraw.cpp applied to the same codebook. Prints one line per file and a total.
//
//   VqaCorpus <folder>
//
// This reads game data, so it is built with the tests but never registered with CTest.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "ahandle.h"
#include "vqaplay.h"
#include "vqaplayp.h"
#include "vqaraw.h"
#include "_vqa.h"

struct _VQA_SOS_COMPRESS_INFO;

// The table decoders are linked but never selected for colour mode 4.
unsigned short * HicolorTable = nullptr;

namespace {

struct FileState {
	FILE * File = nullptr;
	std::vector<uint16_t> Legacy;
	std::vector<uint16_t> Raw;
	std::vector<uint16_t> Codebook;
	int Width = 0;
	int Height = 0;
	int Guard = 64;
	uint32_t Frames = 0;
	uint32_t Mismatched = 0;
	uint32_t Overruns = 0;
	uint32_t Notices = 0;
	bool Pending = false;
	bool Raw4 = false;
};

FileState State;
unsigned long Clock = 0;

intptr_t __cdecl Stream_Handler(VQAHandle *, long action, void * buffer, long nbytes)
{
	switch (action) {
		case VQACMD_OPEN:
			State.File = std::fopen((char const *)buffer, "rb");
			return(State.File == nullptr ? 1 : 0);

		case VQACMD_READ:
			return(std::fread(buffer, 1, (size_t)nbytes, State.File) == (size_t)nbytes ? 0 : 1);

		case VQACMD_SEEK:
			return(std::fseek(State.File, nbytes, (int)(intptr_t)buffer) != 0 ? 1 : 0);

		case VQACMD_SIZE: {
			long const here = std::ftell(State.File);
			std::fseek(State.File, 0, SEEK_END);
			*((int *)buffer) = (int)std::ftell(State.File);
			std::fseek(State.File, here, SEEK_SET);
			return(0);
		}

		case VQACMD_CLOSE:
			if (State.File != nullptr) {
				std::fclose(State.File);
				State.File = nullptr;
			}
			return(0);

		case VQACMD_WRITE:
			return(1);

		default:
			return(0);
	}
}

intptr_t __cdecl Memory_Handler(VQAHandle *, long action, void * buffer, long nbytes)
{
	switch (action) {
		case VQAMEM_ALLOC:
			return((intptr_t)std::malloc((size_t)nbytes));
		case VQAMEM_FREE:
			std::free(buffer);
			return(0);
		case VQAMEM_LOCK:
		case VQAMEM_UNLOCK:
			return((intptr_t)buffer);
		case VQAMEM_QUERYSIZE:
			*((int *)buffer) = -1;
			return(0);
		default:
			return(0);
	}
}

intptr_t __cdecl Event_Handler(VQAHandle *, long action, void * buffer, long nbytes)
{
	switch (action) {
		case VQAEVENT_CODEBOOK: {
			uint16_t const * words = (uint16_t const *)buffer;
			State.Codebook.assign(words, words + (nbytes >> 1));
			return(0);
		}

		case VQAEVENT_LOCK:
			return((intptr_t)State.Legacy.data());

		case VQAEVENT_FRAMEPTRS: {
			VQAFramePtrs const & p = *(VQAFramePtrs const *)buffer;
			Vqa_Raw_Apply_555(State.Raw.data(), State.Width, State.Codebook.data(), (int)p.BlockWidth, (int)p.BlockHeight,
				(int)p.BlocksPerRow, (int)p.NumRows, p.Entries, p.Masked);
			State.Pending = true;
			return(0);
		}

		case VQAEVENT_UNLOCK: {
			if (State.Raw4 && State.Pending) {
				size_t const size = (size_t)State.Width * (size_t)State.Height;
				if (std::memcmp(State.Legacy.data(), State.Raw.data(), size * 2) != 0) {
					State.Mismatched++;
				}
				for (int i = 0; i < State.Guard; i++) {
					if (State.Legacy[size + (size_t)i] != 0xA5A5) {
						State.Overruns++;
						break;
					}
				}
				State.Frames++;
			}
			State.Pending = false;
			return(0);
		}

		default:
			return(0);
	}
}

unsigned long __cdecl Timer_Callback(VQAHandle *)
{
	Clock += 100;
	return(Clock);
}

}	// namespace


// The player's own diagnostics and the engine's sound handlers, which the library reaches for
// by name. A rejected frame or codebook is announced through DebugString.
void __cdecl DebugString(char const * string, ...)
{
	if (std::strstr(string, "skipped") != nullptr || std::strstr(string, "damaged") != nullptr) {
		State.Notices++;
	}
}

void __cdecl DebugStringNoPrefix(char const *, ...)
{
}

unsigned long __cdecl Simple_Timer_Callback_Audio_Handler(VQAHandle *) { return(0); }
unsigned long __cdecl Timer_Callback_Audio_Handler(VQAHandle *) { return(0); }
long __cdecl Lock_Audio_Handler(void) { return(0); }
long __cdecl Unlock_Audio_Handler(void) { return(0); }
intptr_t __cdecl Stream_Audio_Handler(VQAHandle *, long, void *, long) { return(0); }
void __cdecl VQA_sosCODECInitStream(_VQA_SOS_COMPRESS_INFO *) {}
void __cdecl VQA_sosCODECDecompressData(void *, void *, unsigned short, unsigned short, uint32_t, _VQA_SOS_COMPRESS_INFO *) {}


int main(int argc, char ** argv)
{
	if (argc < 2) {
		std::printf("usage: VqaCorpus <folder>\n");
		return(2);
	}

	std::vector<std::filesystem::path> files;
	for (auto const & entry : std::filesystem::recursive_directory_iterator(argv[1])) {
		std::string ext = entry.path().extension().string();
		for (char & c : ext) {
			c = (char)std::tolower((unsigned char)c);
		}
		if (entry.is_regular_file() && ext == ".vqa") {
			files.push_back(entry.path());
		}
	}

	uint32_t total_files = 0;
	uint32_t rejected = 0;
	uint32_t mismatched_frames = 0;
	uint32_t total_frames = 0;
	uint32_t other = 0;

	for (auto const & path : files) {
		State = FileState();
		Clock = 0;
		total_files++;

		VQAConfig config;
		VQA_DefaultConfig(&config);
		unsigned char dummy = 0;
		config.ImageBuf = &dummy;
		config.DrawFlags = VQACFGF_BUFFER | VQACFGF_NOSKIP;
		config.OptionFlags = VQAOPTF_PALOFF;
		config.ImageWidth = -1;
		config.ImageHeight = -1;
		config.X1 = 0;
		config.Y1 = 0;
		config.FrameRate = -1;
		config.DrawRate = -1;
		config.NumFrameBufs = 1;
		config.NumCBBufs = -1;
		config.StreamHandler = Stream_Handler;
		config.MemoryHandler = Memory_Handler;
		config.EventHandler = Event_Handler;
		config.TimerCallback = Timer_Callback;
		config.RefreshRate = 60;
		config.AudioHandler = Stream_Audio_Handler;
		config.HMIBufSize = 8192;

		std::string const name = path.string();
		VQAHandle * handle = nullptr;
		if (VQA_Open(name.c_str(), &config, &handle) != VQAERR_NONE || handle == nullptr) {
			std::printf("%-20s REJECTED open failed\n", path.filename().string().c_str());
			rejected++;
			continue;
		}

		VQAHandleP * vqap = (VQAHandleP *)handle;
		State.Width = vqap->ImageWidth;
		State.Height = vqap->ImageHeight;
		State.Raw4 = (vqap->ColorMode == 4);
		State.Legacy.assign((size_t)State.Width * (size_t)State.Height + (size_t)State.Guard, 0xA5A5);
		std::fill(State.Legacy.begin(), State.Legacy.begin() + (ptrdiff_t)State.Width * State.Height, (uint16_t)0);
		State.Raw.assign((size_t)State.Width * (size_t)State.Height, 0);

		long const frames = vqap->NumFrames;
		long result = 0;
		long drawn = 0;
		long spins = 0;

		while (spins++ < 20000000) {
			result = VQA_Play(handle, VQAMODE_WALK, 0);
			if (result >= VQAERR_OK) {
				drawn++;
				continue;
			}
			if (result == VQAERR_NOT_TIME || result == VQAERR_NOBUFFER || result == VQAERR_SLEEPING || result == VQAERR_NONE) {
				continue;
			}
			break;
		}

		VQA_Close(handle);

		bool const bad = State.Notices != 0 || (result != VQAERR_EOF && result != VQAERR_NONE) || drawn < frames;
		if (bad) {
			rejected++;
		}
		mismatched_frames += State.Mismatched + State.Overruns;
		total_frames += State.Frames;
		if (!State.Raw4) {
			other++;
		}

		std::printf("%-20s %4dx%-4d frames=%ld drawn=%ld mode=%d checked=%u mismatched=%u overruns=%u notices=%u %s\n",
			path.filename().string().c_str(), State.Width, State.Height, frames, drawn, State.Raw4 ? 4 : -1,
			State.Frames, State.Mismatched, State.Overruns, State.Notices, bad ? "REJECTED" : "ok");
	}

	std::printf("files=%u rejected=%u mismatched_frames=%u checked_frames=%u not_mode4=%u\n",
		total_files, rejected, mismatched_frames, total_frames, other);
	return((rejected == 0 && mismatched_frames == 0) ? 0 : 1);
}
