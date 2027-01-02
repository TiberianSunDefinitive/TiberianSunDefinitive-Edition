/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "dsaudio.h"
#include "perfmon.h"

#include "audiodsp.h"
#include "audioengine.h"
#include "ccfile.h"
#include "cputopo.h"
#include "data.h"
#include "dbgprint.h"
#include "globals.h" // for GameInFocus
#include "ion.h"
#include "goptions.h"
#include "language/language.h"
#include "soscomp.h"
#include "sosseek.h"
#include "speechenvelopejob.h"
#include "winfix.h"

#include "miniaudio.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <new>
#include <string.h>
#include <math.h> // for log10f
#include <vector>

static constexpr int DSBVOLUME_MIN = -10000;
static constexpr int DSBVOLUME_MAX = 0;
static constexpr int DSBPAN_LEFT = -10000;
static constexpr int DSBPAN_RIGHT = 10000;
static constexpr int DSBFREQUENCY_MIN = 100;
static constexpr int DSBFREQUENCY_MAX = 200000;


/*
**	If this is defined, then the streaming audio buffer will be filled
**	to maximum whenever filling is to occur. If undefined, it will fill
**	the streaming buffer in smaller chunks.
*/
#define SIMPLE_FILLING

/*
**	This is the number of times per sec that the maintenance callback gets called.
**	100 Hz (10 ms) matches TIMER_TARGET_RESOLUTION for silk-smooth volume fades and buffer servicing.
*/
#define MAINTENANCE_RATE                        100	//100 times per sec (10 ms tick)

/*
**	Size of the temporary buffer in XMS/EMS that direct file
**	streaming of sounds will allocate.
*/
//#define STREAM_BUFFER_SIZE              (128L*1024L)
#define STREAM_BUFFER_SIZE              (128L*1024L)

/*
**	Define the number of "StreamBufferSize" blocks that are read in
**	at a minimum when the streaming sample load callback routine
**	is called.  We will IGNORE loads that are less that this in order
**	to avoid constant seeking on the CD.
*/
#define STREAM_CUSHION_BLOCKS   4


/*
**	This is the maximum size that a sonarc block can be.  All sonarc blocks
**	must be either a multiple of this value or a binary root of this value.
*/
#define LARGEST_SONARC_BLOCK            2048


static void End_Keeper(void);
static void Ensure_Keeper_Running_And_Wake(void);
static DWORD _KeeperThreadId = 0;
static bool _KeeperAsyncPass = false;

/*
**	The streams are fed by whichever of the two gets there first, never both at once.
*/
struct ServiceGate {
	std::mutex Lock;
	std::mutex WakeMutex;
	std::condition_variable WakeCv;
	std::atomic<bool> Ending{false};
	bool WakePending = false;
};
static auto const _Service = std::make_shared<ServiceGate>();
static std::atomic<DWORD> _LastService{0};
static std::atomic<bool> _KeepUnfocused{false};

struct MaStreamDecoder {
	ma_decoder Decoder;
	std::FILE * LooseFile = nullptr;
	int64_t LooseSize = 0;
	int FrameBytes = 4;
	bool Eof = false;
};

struct AsyncStreamOpen {
	bool Pending = false;
	bool InProgress = false;
	uint64_t Gen = 0;
	std::string LoosePath;
	float SeekFraction = 0.0f;
};

static AsyncStreamOpen _AsyncOpens[MAX_SFX];
static uint64_t _AsyncOpenNextGen = 1u;

static ma_result Ma_Loose_Read(ma_decoder * decoder, void * buffer_out, size_t bytes_to_read, size_t * bytes_read)
{
	if (bytes_read != nullptr) *bytes_read = 0;
	if (decoder == nullptr || decoder->pUserData == nullptr) return(MA_INVALID_ARGS);
	if (bytes_to_read == 0) return(MA_SUCCESS);
	MaStreamDecoder * const dec = static_cast<MaStreamDecoder *>(decoder->pUserData);
	if (dec->LooseFile == nullptr) return(MA_ERROR);
	size_t const got = std::fread(buffer_out, 1, bytes_to_read, dec->LooseFile);
	if (bytes_read != nullptr) *bytes_read = got;
	if (got == 0) {
		return(std::ferror(dec->LooseFile) ? MA_ERROR : MA_AT_END);
	}
	return(MA_SUCCESS);
}

static ma_result Ma_Loose_Seek(ma_decoder * decoder, ma_int64 byte_offset, ma_seek_origin origin)
{
	if (decoder == nullptr || decoder->pUserData == nullptr) return(MA_INVALID_ARGS);
	MaStreamDecoder * const dec = static_cast<MaStreamDecoder *>(decoder->pUserData);
	if (dec->LooseFile == nullptr) return(MA_ERROR);
	int64_t base = 0;
	if (origin == ma_seek_origin_start) {
		base = 0;
	} else if (origin == ma_seek_origin_current) {
		int64_t const cur = _ftelli64(dec->LooseFile);
		if (cur < 0) return(MA_ERROR);
		base = cur;
	} else if (origin == ma_seek_origin_end) {
		base = dec->LooseSize;
	} else {
		return(MA_INVALID_ARGS);
	}
	if (byte_offset < -base || byte_offset > dec->LooseSize - base) return(MA_BAD_SEEK);
	int64_t const target = base + byte_offset;
	if (_fseeki64(dec->LooseFile, target, SEEK_SET) != 0) return(MA_BAD_SEEK);
	return(MA_SUCCESS);
}

static ma_uint64 Read_Ogg_Total_Frames_Loose(std::FILE * fp, int64_t file_size)
{
	if (fp == nullptr || file_size < 27) return(0);
	int64_t const saved_pos = _ftelli64(fp);
	if (saved_pos < 0) return(0);
	unsigned char bos[27];
	if (_fseeki64(fp, 0, SEEK_SET) != 0 || std::fread(bos, 1, sizeof(bos), fp) != sizeof(bos)
		|| std::memcmp(bos, "OggS", 4) != 0 || bos[4] != 0) {
		_fseeki64(fp, saved_pos, SEEK_SET);
		return(0);
	}
	uint32_t serial = 0;
	std::memcpy(&serial, bos + 14, 4);

	int64_t const tail_len64 = std::min<int64_t>(file_size, 131072);
	int const tail_len = static_cast<int>(tail_len64);
	int64_t const tail_start = file_size - tail_len64;
	std::vector<unsigned char> tail(static_cast<size_t>(tail_len));
	int got = 0;
	if (_fseeki64(fp, tail_start, SEEK_SET) == 0) {
		got = static_cast<int>(std::fread(tail.data(), 1, static_cast<size_t>(tail_len), fp));
	}
	_fseeki64(fp, saved_pos, SEEK_SET);
	if (got < 27) return(0);

	ma_uint64 fallback_granule = 0;
	for (int i = got - 27; i >= 0; --i) {
		if (tail[static_cast<size_t>(i)] != 'O' ||
			tail[static_cast<size_t>(i + 1)] != 'g' ||
			tail[static_cast<size_t>(i + 2)] != 'g' ||
			tail[static_cast<size_t>(i + 3)] != 'S') {
			continue;
		}
		if (tail[static_cast<size_t>(i + 4)] != 0 || (tail[static_cast<size_t>(i + 5)] & ~0x07u) != 0) {
			continue;
		}
		uint32_t page_serial = 0;
		std::memcpy(&page_serial, tail.data() + i + 14, 4);
		if (page_serial != serial) continue;

		int const seg_count = tail[static_cast<size_t>(i + 26)];
		if (i + 27 + seg_count > got) continue;
		int body_len = 0;
		for (int s = 0; s < seg_count; ++s) {
			body_len += tail[static_cast<size_t>(i + 27 + s)];
		}
		if (i + 27 + seg_count + body_len > got) continue;

		int64_t granule = 0;
		std::memcpy(&granule, tail.data() + i + 6, 8);
		if (granule > 0) {
			bool const is_eos = (tail[static_cast<size_t>(i + 5)] & 0x04u) != 0;
			if (is_eos) return(static_cast<ma_uint64>(granule));
			if (fallback_granule == 0) fallback_granule = static_cast<ma_uint64>(granule);
		}
	}
	return(fallback_granule);
}

static bool Init_Ma_Loose_Decoder(MaStreamDecoder * dec, ma_uint64 & total_frames_out)
{
	total_frames_out = 0;
	if (dec == nullptr || dec->LooseFile == nullptr) return(false);
	_fseeki64(dec->LooseFile, 0, SEEK_SET);
	ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
	if (ma_decoder_init(Ma_Loose_Read, Ma_Loose_Seek, dec, &config, &dec->Decoder) != MA_SUCCESS) {
		return(false);
	}
	ma_uint32 const orig_channels = dec->Decoder.outputChannels;
	ma_uint32 const orig_rate = dec->Decoder.outputSampleRate;
	if (orig_channels == 0 || orig_rate < 4000 || orig_rate > 384000) {
		ma_decoder_uninit(&dec->Decoder);
		return(false);
	}
	if (orig_channels > 2 || orig_rate > 65535) {
		ma_uint32 const want_ch = (orig_channels > 2) ? 2u : orig_channels;
		ma_uint32 const want_rate = (orig_rate > 65535) ? 48000u : orig_rate;
		ma_decoder_uninit(&dec->Decoder);
		_fseeki64(dec->LooseFile, 0, SEEK_SET);
		config = ma_decoder_config_init(ma_format_s16, want_ch, want_rate);
		if (ma_decoder_init(Ma_Loose_Read, Ma_Loose_Seek, dec, &config, &dec->Decoder) != MA_SUCCESS) {
			return(false);
		}
	}
	dec->FrameBytes = static_cast<int>(dec->Decoder.outputChannels) * 2;
	dec->Eof = false;

	ma_decoder_get_length_in_pcm_frames(&dec->Decoder, &total_frames_out);
	if (total_frames_out == 0) {
		ma_uint64 const ogg_frames = Read_Ogg_Total_Frames_Loose(dec->LooseFile, dec->LooseSize);
		ma_uint64 const max_frames = static_cast<ma_uint64>(orig_rate) * 86400ull;
		if (ogg_frames > 0 && ogg_frames <= max_frames) {
			total_frames_out = (orig_rate == dec->Decoder.outputSampleRate)
				? ogg_frames
				: static_cast<ma_uint64>((static_cast<double>(ogg_frames) * static_cast<double>(dec->Decoder.outputSampleRate)) / static_cast<double>(orig_rate));
		}
	}
	return(true);
}


static ma_result Ma_File_Read(ma_decoder * decoder, void * buffer_out, size_t bytes_to_read, size_t * bytes_read)
{
	if (bytes_read != nullptr) *bytes_read = 0;
	if (decoder == nullptr || decoder->pUserData == nullptr) return(MA_INVALID_ARGS);
	if (bytes_to_read == 0) return(MA_SUCCESS);
	FileClass * fh = static_cast<FileClass *>(decoder->pUserData);
	int const chunk = (bytes_to_read > static_cast<size_t>(INT_MAX)) ? INT_MAX : static_cast<int>(bytes_to_read);
	int const got = fh->Read(buffer_out, chunk);
	if (got < 0) return(MA_ERROR);
	if (bytes_read != nullptr) *bytes_read = static_cast<size_t>(got);
	return(got == 0 ? MA_AT_END : MA_SUCCESS);
}


static ma_result Ma_File_Seek(ma_decoder * decoder, ma_int64 byte_offset, ma_seek_origin origin)
{
	if (decoder == nullptr || decoder->pUserData == nullptr) return(MA_INVALID_ARGS);
	FileClass * fh = static_cast<FileClass *>(decoder->pUserData);
	int const size = fh->Size();
	if (size < 0) return(MA_ERROR);
	int64_t base = 0;
	if (origin == ma_seek_origin_start) {
		base = 0;
	} else if (origin == ma_seek_origin_current) {
		int const cur = fh->Seek(0, SEEK_CUR);
		if (cur < 0) return(MA_ERROR);
		base = static_cast<int64_t>(cur);
	} else if (origin == ma_seek_origin_end) {
		base = static_cast<int64_t>(size);
	} else {
		return(MA_INVALID_ARGS);
	}
	if (byte_offset < -base || byte_offset > static_cast<int64_t>(size) - base) return(MA_BAD_SEEK);
	int const target = static_cast<int>(base + byte_offset);
	int const actual = fh->Seek(target, SEEK_SET);
	if (actual != target) return(MA_BAD_SEEK);
	return(MA_SUCCESS);
}


// Push-mode stb_vorbis cannot report stream length via ma_decoder; read the final OggS page granule position.
static ma_uint64 Read_Ogg_Total_Frames(FileClass & fh)
{
	int const file_size = fh.Size();
	if (file_size < 27) return(0);

	int const saved_pos = fh.Seek(0, SEEK_CUR);
	if (saved_pos < 0) return(0);
	unsigned char bos[27];
	fh.Seek(0, SEEK_SET);
	if (fh.Read(bos, sizeof(bos)) != sizeof(bos) || std::memcmp(bos, "OggS", 4) != 0 || bos[4] != 0) {
		fh.Seek(saved_pos, SEEK_SET);
		return(0);
	}

	uint32_t serial = 0;
	std::memcpy(&serial, bos + 14, 4);

	int const tail_len = std::min(file_size, 131072);
	int const tail_start = file_size - tail_len;
	std::vector<unsigned char> tail(static_cast<size_t>(tail_len));
	fh.Seek(tail_start, SEEK_SET);
	int const got = fh.Read(tail.data(), tail_len);
	fh.Seek(saved_pos, SEEK_SET);
	if (got < 27) return(0);

	ma_uint64 fallback_granule = 0;
	for (int i = got - 27; i >= 0; --i) {
		if (tail[static_cast<size_t>(i)] != 'O' ||
			tail[static_cast<size_t>(i + 1)] != 'g' ||
			tail[static_cast<size_t>(i + 2)] != 'g' ||
			tail[static_cast<size_t>(i + 3)] != 'S') {
			continue;
		}
		if (tail[static_cast<size_t>(i + 4)] != 0 || (tail[static_cast<size_t>(i + 5)] & ~0x07u) != 0) {
			continue;
		}
		uint32_t page_serial = 0;
		std::memcpy(&page_serial, tail.data() + i + 14, 4);
		if (page_serial != serial) continue;

		int const seg_count = tail[static_cast<size_t>(i + 26)];
		if (i + 27 + seg_count > got) continue;
		int body_len = 0;
		for (int s = 0; s < seg_count; ++s) {
			body_len += tail[static_cast<size_t>(i + 27 + s)];
		}
		if (i + 27 + seg_count + body_len > got) continue;

		int64_t granule = 0;
		std::memcpy(&granule, tail.data() + i + 6, 8);
		if (granule > 0) {
			bool const is_eos = (tail[static_cast<size_t>(i + 5)] & 0x04u) != 0;
			if (is_eos) return(static_cast<ma_uint64>(granule));
			if (fallback_granule == 0) fallback_granule = static_cast<ma_uint64>(granule);
		}
	}
	return(fallback_granule);
}


static bool Init_Ma_Stream_Decoder(FileClass * fh, MaStreamDecoder * dec, ma_uint64 & total_frames_out)
{
	total_frames_out = 0;
	fh->Seek(0, SEEK_SET);
	ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
	if (ma_decoder_init(Ma_File_Read, Ma_File_Seek, fh, &config, &dec->Decoder) != MA_SUCCESS) {
		return(false);
	}
	ma_uint32 const orig_channels = dec->Decoder.outputChannels;
	ma_uint32 const orig_rate = dec->Decoder.outputSampleRate;
	if (orig_channels == 0 || orig_rate < 4000 || orig_rate > 384000) {
		ma_decoder_uninit(&dec->Decoder);
		return(false);
	}
	if (orig_channels > 2 || orig_rate > 65535) {
		ma_uint32 const want_ch = (orig_channels > 2) ? 2u : orig_channels;
		ma_uint32 const want_rate = (orig_rate > 65535) ? 48000u : orig_rate;
		ma_decoder_uninit(&dec->Decoder);
		fh->Seek(0, SEEK_SET);
		config = ma_decoder_config_init(ma_format_s16, want_ch, want_rate);
		if (ma_decoder_init(Ma_File_Read, Ma_File_Seek, fh, &config, &dec->Decoder) != MA_SUCCESS) {
			return(false);
		}
	}
	dec->FrameBytes = static_cast<int>(dec->Decoder.outputChannels) * 2;
	dec->Eof = false;

	ma_decoder_get_length_in_pcm_frames(&dec->Decoder, &total_frames_out);
	if (total_frames_out == 0) {
		ma_uint64 const ogg_frames = Read_Ogg_Total_Frames(*fh);
		ma_uint64 const max_frames = static_cast<ma_uint64>(orig_rate) * 86400ull;
		if (ogg_frames > 0 && ogg_frames <= max_frames) {
			total_frames_out = (orig_rate == dec->Decoder.outputSampleRate)
				? ogg_frames
				: static_cast<ma_uint64>((static_cast<double>(ogg_frames) * static_cast<double>(dec->Decoder.outputSampleRate)) / static_cast<double>(orig_rate));
		}
	}
	return(true);
}


static int Decode_Ma_Bytes(MaStreamDecoder * dec, void * dest, int max_bytes)
{
	if (dec == nullptr || dec->Eof || max_bytes < dec->FrameBytes) {
		return(0);
	}
	ma_uint64 const want_frames = static_cast<ma_uint64>(max_bytes / dec->FrameBytes);
	ma_uint64 total_frames = 0;
	char * out = static_cast<char *>(dest);
	while (total_frames < want_frames) {
		ma_uint64 got = 0;
		ma_result const res = ma_decoder_read_pcm_frames(
			&dec->Decoder,
			out + total_frames * static_cast<ma_uint64>(dec->FrameBytes),
			want_frames - total_frames,
			&got);
		total_frames += got;
		if (got == 0 || res != MA_SUCCESS) {
			dec->Eof = true;
			break;
		}
	}
	return(static_cast<int>(total_frames * static_cast<ma_uint64>(dec->FrameBytes)));
}


void DSAudio::Close_Stream_Decoder(int handle)
{
	if ((unsigned)handle < MAX_SFX && StreamDecoders[handle] != nullptr) {
		ma_decoder_uninit(&StreamDecoders[handle]->Decoder);
		if (StreamDecoders[handle]->LooseFile != nullptr) {
			std::fclose(StreamDecoders[handle]->LooseFile);
			StreamDecoders[handle]->LooseFile = nullptr;
		}
		delete StreamDecoders[handle];
		StreamDecoders[handle] = nullptr;
	}
}


void DSAudio::Cleanup_Failed_Stream_Slot(int handle)
{
	if ((unsigned)handle >= MAX_SFX) return;
	SampleTrackerType * const st = &SampleTracker[handle];
	_AsyncOpens[handle].Pending = false;
	++_AsyncOpens[handle].Gen;
	Close_Stream_Decoder(handle);
	if (st->FileHandle != NULL) {
		st->FileHandle->Close();
		delete st->FileHandle;
		st->FileHandle = NULL;
	}
	if (st->FileBuffer != NULL) {
		if (st->FileBuffer != FileStreamBuffer) {
			delete [] static_cast<char *>(st->FileBuffer);
		} else {
			IsStreamBufferClaimed = false;
		}
		st->FileBuffer = NULL;
	}
	st->Active = FALSE;
	st->Loading = FALSE;
	st->IsScore = FALSE;
	st->MoreSource = FALSE;
	st->Service = FALSE;
	st->OneShot = FALSE;
	st->Reducer = 0;
	st->Increaser = 0;
	st->TargetVolume = 0;
	st->WavBytesRemaining = -1;
	st->Priority = 0;
	st->Odd = 0;
	st->FilePending = 0;
	st->FilePendingSize = 0;
	st->QueueBuffer = NULL;
	st->QueueSize = 0;
	st->Callback = NULL;
	st->SosSeeded = false;
}

#define LOCK_GLOBAL_MUTEX() \
	if (!Lock_Global_Mutex()) { \
		DebugString("Warning: Probable deadlock occurred on GlobalAudioMutex. %s, line %d\n", __FILE__, __LINE__); \
	} \

#define UNLOCK_GLOBAL_MUTEX() Unlock_Global_Mutex()


#define LOCK_SECONDARY_MUTEX(_handle) \
	if (WaitForSingleObject(SecondaryBufferMutexes[_handle], MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on secondary buffer mutex %d. %s, line %d\n", _handle, __FILE__, __LINE__); \
	} \

#define UNLOCK_SECONDARY_MUTEX(_handle) ReleaseMutex(SecondaryBufferMutexes[_handle]);


#define LOCK_STREAMING_SECONDARY_MUTEX(_handle) \
	if (WaitForSingleObject(SecondaryBufferMutexes[_handle], MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on streaming secondary buffer mutex %d. %s, line %d\n", _handle, __FILE__, __LINE__); \
	} \

#define UNLOCK_STREAMING_SECONDARY_MUTEX(_handle) ReleaseMutex(SecondaryBufferMutexes[_handle]);


#define _LOCK_SECONDARY_MUTEX(_handle) \
	if (WaitForSingleObject(Audio.SecondaryBufferMutexes[_handle], DSAudio::MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on secondary buffer mutex %d. %s, line %d\n", _handle, __FILE__, __LINE__); \
	} \

#define _UNLOCK_SECONDARY_MUTEX(_handle) ReleaseMutex(Audio.SecondaryBufferMutexes[_handle]);


#define LOCK_ALL_MUTEX() \
	if (WaitForMultipleObjects(MUTEX_COUNT, AllAudioMutexes, true, DSAudio::MUTEX_TIMEOUT) == WAIT_TIMEOUT) { \
		DebugString("Warning: Probable deadlock occurred on multiple audio mutexes. %s, line %d\n", __FILE__, __LINE__); \
	} \


/***********************************************************************************************
 * Convert_HMI_To_Direct_Sound_Volume -- Converts a linear volume value into an expotential    *
 *                                        value                                                *
 *                                                                                             *
 * This function converts a linear C&C volume in the range 0-255 (255 loudest) to a direct     *
 *  sound volume in the range 0 to -10000 (with 0 being the loadest)                           *
 *                                                                                             *
 * INPUT:    volume in range 0-255                                                             *
 *                                                                                             *
 * OUTPUT:   volume in range -10000 to 0                                                       *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * Note: The 27.685 value comes from 255 divided by the log of 10001                           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    9/18/96 11:36AM ST : Created                                                             *
 *=============================================================================================*/
int Convert_HMI_To_Direct_Sound_Volume(int volume)
{
	if (volume <= 0) return(DSBVOLUME_MIN);
	if (volume >= 255) return(DSBVOLUME_MAX);

	float vol = (float)volume;
	float retval = float(log10f(vol / 255.0f) * ((-DSBVOLUME_MIN) / 300.0f)) * 100.0f;

	if (retval < DSBVOLUME_MIN) {
		retval = DSBVOLUME_MIN;
	}
	if (retval > DSBVOLUME_MAX) {
		retval = DSBVOLUME_MAX;
	}
	return((int)retval);
}


/// <summary>
/// Converts a 15-bit internal sample volume (0..32640) and 8-bit master volume (0..255)
/// directly to DirectSound attenuation (-10000..0 hundredths of a dB) without 8-bit quantization.
/// </summary>
static int Convert_Internal_To_Direct_Sound_Volume(int internal_vol, float master_vol)
{
	if (internal_vol <= 0 || master_vol <= 0) return(DSBVOLUME_MIN);

	float norm = ((float)internal_vol / 32640.0f) * (master_vol / 255.0f);
	if (norm <= 0.00003f) return(DSBVOLUME_MIN);
	if (norm >= 1.0f) return(DSBVOLUME_MAX);

	float retval = log10f(norm) * (((float)(-DSBVOLUME_MIN)) / 3.0f);
	if (retval < (float)DSBVOLUME_MIN) {
		retval = (float)DSBVOLUME_MIN;
	}
	if (retval > (float)DSBVOLUME_MAX) {
		retval = (float)DSBVOLUME_MAX;
	}
	return((int)retval);
}


static float Internal_To_Linear_Gain(int internal_vol, float master_vol)
{
	int const ds = Convert_Internal_To_Direct_Sound_Volume(internal_vol, master_vol);
	if (ds <= DSBVOLUME_MIN) {
		return 0.0f;
	}
	return std::clamp(AudioDsp::Db_To_Gain(static_cast<float>(ds) / 100.0f), 0.0f, 1.0f);
}


/// <summary>
/// Brings the last couple of milliseconds of a decoded sample down to silence.
/// Many of the short effects end on a non-zero value (the credit down tick ends at 7% of full
/// scale), and the step to the zeros that follow is heard as a click.
/// </summary>
/// <param name="pcm">The start of the decoded sample data.</param>
/// <param name="bytes">How many bytes of sample data were decoded.</param>
/// <param name="is_16bit">True for signed 16 bit data, false for unsigned 8 bit data.</param>
/// <param name="channels">The number of interleaved channels.</param>
/// <param name="rate">The sample rate in frames per second.</param>
static void Fade_Sample_Tail(void * pcm, int bytes, bool is_16bit, int channels, int rate)
{
	int const frame_bytes = (is_16bit ? 2 : 1) * channels;
	int const frames = bytes / frame_bytes;
	int ramp = std::min(rate * 5 / 2000, frames / 4);
	if (ramp < 2) return;

	char * tail = (char *)pcm + (frames - ramp) * frame_bytes;
	for (int i = 0; i < ramp; i++) {
		int const gain = ramp - i;
		for (int c = 0; c < channels; c++) {
			if (is_16bit) {
				short * s = (short *)tail + i * channels + c;
				*s = (short)((*s * gain) / (ramp + 1));
			} else {
				unsigned char * s = (unsigned char *)tail + i * channels + c;
				*s = (unsigned char)(128 + ((*s - 128) * gain) / (ramp + 1));
			}
		}
	}
}


// Track which voices are radio responses (routed to BUS_SAMPLE_RADIO and ducked by DuckVoice)
// or announcements (never ducked). Ion storm radio interference runs live inside AudioEngine.
static bool _RadioVoice[MAX_SFX];
static bool _Announcement[MAX_SFX];
static thread_local bool _RadioNext = false;


/// <summary>
/// Marks the next sample this thread starts as a radio voice (a unit's spoken response), which an
/// ion storm breaks up. The mark is used or cleared by the next start.
/// </summary>
void DSAudio::Mark_Next_Radio(bool radio)
{
	_RadioNext = radio;
}


bool Audio_Available(void)
{
	return Audio.AudioInitialized && !Audio.AudioDone && AudioEngine::Is_Available();
}


/***************************************************************************
 * ADD_LONG_TO_POINTER -- Adds an offset to a ptr casted void              *
 *                                                                         *
 * INPUT:      void * ptr - the pointer to add to                          *
 *               long size  - the size to add to it                        *
 *                                                                         *
 * OUTPUT:     void * ptr - the new location it will point to              *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/23/1995 PWG : Created.                                             *
 *=========================================================================*/

static void *Audio_Add_Long_To_Pointer(void const *ptr, int size)
{
	return((void *) ( (char const *) ptr + size));
}


/// <summary>
/// Constructor for the sound driver.
/// This routine allocates the file streaming buffer and creates the mutexes that guard
/// the sample trackers. The sound hardware itself is not touched until Init is called.
/// </summary>
DSAudio::DSAudio(void)
{
	Audio_Focus_Loss_Function = NULL;

	StreamLowImpact = false;

	MagicNumber = 0xDEAF;

	StreamBufferSize = (SECONDARY_BUFFER_SIZE / 4) + 128;
	FileStreamBuffer = new char[StreamBufferSize * STREAM_BUFFER_COUNT];

	IsStreamBufferClaimed = false;

	SoundVolume = 255;

	AudioInitialized = false;
	SoundTimerHandle = NULL;

	TimerResolution = 0;

	TimerMutex = CreateMutex(0, 0, 0);
	GlobalAudioMutex = CreateMutex(0, 0, 0);

	memset(SampleTracker, 0, sizeof(SampleTracker));
	memset(StreamDecoders, 0, sizeof(StreamDecoders));

	for (int index = 0; index < MAX_SFX; index++) {
		SecondaryBufferMutexes[index] = CreateMutex(NULL, 0, NULL);
	}

	AudioDone = false;
}


/// <summary>
/// Destructor for the sound driver.
/// This routine shuts the audio system down if it is still running, then gives back the
/// working buffers and every mutex the driver created.
/// </summary>
DSAudio::~DSAudio(void)
{
	if (!AudioDone) {
		End();
	}

	LOCK_ALL_MUTEX();

	if (FileStreamBuffer != NULL) {
		delete [] (char *)FileStreamBuffer;
		FileStreamBuffer = NULL;
	}

	for (int index = 0; index < MAX_SFX; index++) {
		ReleaseMutex(SecondaryBufferMutexes[index]);
		CloseHandle(SecondaryBufferMutexes[index]);
	}

	Unlock_Global_Mutex();
	CloseHandle(GlobalAudioMutex);
	CloseHandle(TimerMutex);
}


/***********************************************************************************************
 * Audio_Init -- Initialise the sound system                                                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    window - window to send callback messages to                                      *
 *           maximum bits_per_sample - 8 or 16                                                 *
 *           stereo - will stereo samples be played                                            *
 *           rate - maximum sample rate required                                               *
 *           reverse_channels                                                                  *
 *                                                                                             *
 * OUTPUT:   TRUE if correctly initialised                                                     *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   Unknown....                                                                               *
 *   08-24-95 10:01am ST : Modified for Windows 95 Direct Sound                                *
 *=============================================================================================*/

bool DSAudio::Init( HWND window , int bits_per_sample, bool stereo , int rate )
{
	(void)window;
	if (!AudioInitialized) {
		LOCK_GLOBAL_MUTEX();

		if (!AudioEngine::Is_Initialized()) {
			if (!AudioEngine::Init(false)) {
				UNLOCK_GLOBAL_MUTEX();
				return(FALSE);
			}
		}

		TIMECAPS tc;
		if (timeGetDevCaps(&tc, sizeof(tc)) != TIMERR_NOERROR) {
			DebugString("Error - Failed to obtain timer resolution caps\n");
			TimerResolution = TIMER_WORST_RESOLUTION;
		} else {
			TimerResolution = std::min(std::max(tc.wPeriodMin, (unsigned int)TIMER_TARGET_RESOLUTION), tc.wPeriodMax);
		}

		DebugString("Audio timer resolution is %d milliseconds (AudioEngine backend)\n", TimerResolution);
		timeBeginPeriod(TimerResolution);

		SoundTimerHandle = timeSetEvent(1000 / MAINTENANCE_RATE, 1, Sound_Timer_Callback, 0, TIME_PERIODIC | TIME_KILL_SYNCHRONOUS);
		AudioDone = FALSE;
		AudioInitialized = TRUE;

		for (int index = 0; index < MAX_SFX; index++) {
			SampleTrackerType * st = &SampleTracker[index];
			st->PlayBuffer = NULL;
			st->PlaybackRate = rate;
			st->Stereo = (stereo) ? AUD_FLAG_STEREO : 0;
			st->BitSize = (bits_per_sample == 16) ? AUD_FLAG_16BIT : 0;
			st->FileHandle = NULL;
			st->QueueBuffer = NULL;
			st->FileBuffer = NULL;
			st->WavBytesRemaining = -1;
			StreamDecoders[index] = nullptr;
		}

		UNLOCK_GLOBAL_MUTEX();
	}

	return(TRUE);
}


/***********************************************************************************************
 * Sound_End -- Uninitializes the sound driver.                                                *
 *                                                                                             *
 *    This routine will uninitialize the sound driver (if any was                              *
 *    installed).  This routine must be called at program termination                          *
 *    time.                                                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/23/1991 JLB : Created.                                                                 *
 *   11/02/1995 ST  : Modified for Direct Sound                                                *
 *=============================================================================================*/
void DSAudio::End(void)
{
	End_Keeper();

	if (WaitForSingleObject(TimerMutex, MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
		DebugString("Warning: Probable deadlock occurred on TimerMutex. %s, line %d\n", __FILE__, __LINE__);
	}

	if (SoundTimerHandle) {
		timeKillEvent(SoundTimerHandle);
		SoundTimerHandle = 0;
		timeEndPeriod(TimerResolution);
	}

	if (AudioInitialized) {
		if (WaitForMultipleObjects(MAX_SFX, SecondaryBufferMutexes, true, MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
			DebugString("Warning: Probable deadlock occurred on secondary sound buffer mutexes. %s, line %d\n", __FILE__, __LINE__);
		}

		for (int index = 0; index < MAX_SFX; index++) {
			SampleTrackerType * st = &SampleTracker[index];
			_AsyncOpens[index].Pending = false;
			++_AsyncOpens[index].Gen;
			if (st->PlayBuffer != NULL) {
				AudioEngine::Destroy_Stream(st->PlayBuffer);
				st->PlayBuffer = NULL;
			}
			st->Active = FALSE;
			st->Loading = FALSE;
			Close_Stream_Decoder(index);
			if (st->FileHandle != NULL) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}
			if (st->FileBuffer != NULL && st->FileBuffer != FileStreamBuffer) {
				delete [] (char *)st->FileBuffer;
			}
			st->FileBuffer = NULL;
			ReleaseMutex(SecondaryBufferMutexes[index]);
		}
	}

	LOCK_GLOBAL_MUTEX();

	if (FileStreamBuffer != NULL) {
		delete [] (char *)FileStreamBuffer;
		FileStreamBuffer = NULL;
	}

	IsStreamBufferClaimed = false;
	AudioInitialized = false;
	AudioDone = true;

	UNLOCK_GLOBAL_MUTEX();
	ReleaseMutex(TimerMutex);
}


/***********************************************************************************************
 * Stop_Sample -- Stops any currently playing sampled sound.                                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1992 JLB : Created.                                                                 *
 *   11/2/95 4:09PM ST : Modified for Direct Sound                                             *
 *=============================================================================================*/
void DSAudio::Stop_Sample(int handle)
{
	if (AudioInitialized && !AudioDone && (unsigned)handle < MAX_SFX) {
		LOCK_SECONDARY_MUTEX(handle);
		SampleTrackerType * st = &SampleTracker[handle];

		if (st->Active || st->Loading || st->FileHandle != NULL || StreamDecoders[handle] != nullptr || _AsyncOpens[handle].Pending) {
			_AsyncOpens[handle].Pending = false;
			++_AsyncOpens[handle].Gen;
			st->Active = FALSE;

			if (st->PlayBuffer != NULL) {
				AudioEngine::Destroy_Stream(st->PlayBuffer);
				st->PlayBuffer = NULL;
			}

			Close_Stream_Decoder(handle);
			if (st->FileHandle != NULL) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}

			if (st->FileBuffer != NULL) {
				if (st->FileBuffer != FileStreamBuffer) {
					delete [] (char *)st->FileBuffer;
				} else {
					IsStreamBufferClaimed = false;
				}
				st->FileBuffer = NULL;
			}
			st->Loading = false;
			st->SosSeeded = false;
			st->Reducer = 0;
			st->Increaser = 0;
			st->TargetVolume = 0;
			st->WavBytesRemaining = -1;
			st->Priority = 0;
			st->FilePending = 0;
			st->FilePendingSize = 0;
			st->QueueBuffer = NULL;
			st->Callback = NULL;
		}
		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


void DSAudio::Stop_Effects(void)
{
	if (!AudioInitialized || AudioDone) return;

	for (int id = 0; id < MAX_SFX; id++) {
		SampleTrackerType * st = &SampleTracker[id];
		bool stop = false;

		LOCK_SECONDARY_MUTEX(id);
		if ((st->Active || st->Loading) && st->IsScore != TRUE) {
			stop = true;
		}
		UNLOCK_SECONDARY_MUTEX(id);

		if (stop) {
			Stop_Sample(id);
		}
	}
}


bool DSAudio::Sample_Status(int handle)
{
	if (!AudioInitialized || AudioDone) return(FALSE);
	if ((unsigned)handle >= MAX_SFX) return(FALSE);

	LOCK_SECONDARY_MUTEX(handle);
	bool const active = SampleTracker[handle].Loading ||
		(SampleTracker[handle].Active && SampleTracker[handle].PlayBuffer != NULL &&
		!AudioEngine::Stream_Is_Finished(SampleTracker[handle].PlayBuffer));
	UNLOCK_SECONDARY_MUTEX(handle);
	return(active);
}


/***********************************************************************************************
 * Is_Sample_Playing -- returns the play state of a sample                                     *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to sample data                                                                *
 *                                                                                             *
 * OUTPUT:   TRUE if sample is currently playing                                               *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:11PM ST : Commented                                                            *
 *=============================================================================================*/

bool DSAudio::Is_Sample_Playing(void const * sample)
{
	int index;

//	if (AudioDone) return (FALSE);

	//EnterCriticalSection(&GlobalAudioCriticalSection);

	if (!sample) {
		//LeaveCriticalSection(&GlobalAudioCriticalSection);
		return(FALSE);
	}
	for (index = 0; index < MAX_SFX; index++) {
		if (SampleTracker[index].Original == sample && Sample_Status(index)) {
			//LeaveCriticalSection(&GlobalAudioCriticalSection);
			return(TRUE);
		}
	}
	//LeaveCriticalSection(&GlobalAudioCriticalSection);
	return(FALSE);
}


/***********************************************************************************************
 * Stop_Sample_Playing -- stops a playing sample                                               *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    ptr to sample data                                                                *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:13PM ST : Commented                                                            *
 *=============================================================================================*/

void DSAudio::Stop_Sample_Playing(void const * sample)
{
	int index;

	if (sample) {
		for (index = 0; index < MAX_SFX; index++) {
			if (SampleTracker[index].Original == sample && Sample_Status(index)) {
				Stop_Sample(index);
			}
		}
	}
}


/***********************************************************************************************
 * Get_Free_Sample_Handle -- finds a free slot in which to play a new sample                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    priority of sample we want to play                                                *
 *                                                                                             *
 * OUTPUT:   Handle or -1 if none free                                                         *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:14PM ST : Added function header                                                *
 *=============================================================================================*/

int DSAudio::Get_Free_Sample_Handle(int priority)
{
	int	id;

	/*
	**	Find a free SFX holding buffer slot.
	*/
	for (id = MAX_SFX - 1; id >= 0; id--) {
		SampleTrackerType *st = &SampleTracker[id];

		LOCK_SECONDARY_MUTEX(id);

		if (!st->Active && !st->Loading) {
			UNLOCK_SECONDARY_MUTEX(id);
			break;
		}
		UNLOCK_SECONDARY_MUTEX(id);
	}

	if (id < 0) {
		for (id = 0; id < MAX_SFX; id++) {
			SampleTrackerType *st = &SampleTracker[id];

			LOCK_SECONDARY_MUTEX(id);

			if (st->IsScore != TRUE && st->Priority < priority) {
				UNLOCK_SECONDARY_MUTEX(id);
				break;
			}
			UNLOCK_SECONDARY_MUTEX(id);
		}

		if (id == MAX_SFX) {
			return(-1);		// Cannot play!
		}
		Stop_Sample(id);		// This sample gets clobbered.
	}

	if (id == -1) {
		return(-1);
	}

	LOCK_SECONDARY_MUTEX(id);

	Cleanup_Failed_Stream_Slot(id);
	_Announcement[id] = false;

	UNLOCK_SECONDARY_MUTEX(id);

	return(id);
}


/// <summary>
/// Plays a sample at the volume specified.
/// This routine finds a free sample tracker to play the sample on and then starts it. It is
/// the ordinary way the game plays a sound effect; use Play_Sample_Handle when the tracker
/// to play on has already been chosen.
/// </summary>
/// <param name="priority">The priority of the sample. A higher priority sample may steal the
/// channel of a lower priority one that is already playing.</param>
/// <param name="volume">The volume to play at, in the range 0 to 255.</param>
/// <returns>Returns with the handle the sample is playing on, or -1 if it could not be
/// played.</returns>
int DSAudio::Play_Sample(void const *sample, int priority, int volume, int pan, int freq_scale_permille)
{
	return(Play_Sample_Handle(sample, priority, volume, Get_Free_Sample_Handle(priority), pan, freq_scale_permille));
}


/***********************************************************************************************
 * Play_Sample_Vol -- Plays a digitized sample.                                                *
 *                                                                                             *
 *    Use this routine to play a previously loaded digitized sample.                           *
 *                                                                                             *
 * INPUT:   sample   -- Sample pointer as returned from Load_Sample.                           *
 *                                                                                             *
 *          volume   -- The volume to play (0..255 with 255=loudest).                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/17/1992 JLB : Created.                                                                 *
 *   05/24/1992 JLB : Volume support -- Soundblaster Pro                                       *
 *   04/22/1994 JLB : Multiple sample playback rates.                                          *
 *   11/02/1995 ST  : Windows Direct Sound support                                             *
 *=============================================================================================*/
int DSAudio::Play_Sample_Handle(void const *sample, int priority, int volume, int id, int pan, int freq_scale_permille)
{
	AUDHeaderType RawHeader;
	SampleTrackerType * st = NULL;

	if (id == -1 || !AudioInitialized || AudioDone || !sample || !AudioEngine::Is_Available()) {
		return(-1);
	}

	LOCK_SECONDARY_MUTEX(id);

	st = &SampleTracker[id];
	bool preserve_stream_fade = (st->IsScore == TRUE) && (st->Increaser > 0 || st->Reducer > 0);

	// Never replay cached PCM: callers such as the EVA staging buffer reuse one pointer for different samples.
	memcpy((void *)&RawHeader, (void *)sample, sizeof(RawHeader));
	if (RawHeader.Rate < 24000 && RawHeader.Rate > 20000) RawHeader.Rate = 22050;

	st->Compression = (SCompressType)((unsigned char)RawHeader.Compression);
	st->Original = sample;
	_RadioVoice[id] = _RadioNext;
	_RadioNext = false;
	st->Priority = (short)priority;
	st->Odd = 0;
	if (!preserve_stream_fade) {
		st->Reducer = 0;
		st->Increaser = 0;
		st->TargetVolume = 0;
	}
	st->QueueBuffer = NULL;
	st->QueueSize = NULL;
	st->Remainder = RawHeader.Size;
	st->Source = Audio_Add_Long_To_Pointer((void *)sample, sizeof(RawHeader));
	st->Service = FALSE;
	st->Active = FALSE;

	if (st->Compression == SCOMP_SOS) {
		st->sosinfo.ChannelCount = (RawHeader.Flags & AUD_FLAG_STEREO) ? 2 : 1;
		st->sosinfo.BitSize = (RawHeader.Flags & AUD_FLAG_16BIT) ? 16 : 8;
		st->sosinfo.CompSize = RawHeader.Size;
		st->sosinfo.UnCompSize = RawHeader.Size * (st->sosinfo.BitSize / 4);
		if (st->sosinfo.BitSize == 16 && st->sosinfo.ChannelCount == 1) {
			sosCODECInitStream(&st->sosinfo);
		} else {
			General_sosCODECInitStream(&st->sosinfo);
		}
		if (st->SosSeeded) {
			st->sosinfo.Channels[0] = st->SosSeed[0];
			st->sosinfo.Channels[1] = st->SosSeed[1];
		}
	}
	st->SosSeeded = false;

	if (st->PlayBuffer != NULL) {
		AudioEngine::Destroy_Stream(st->PlayBuffer);
		st->PlayBuffer = NULL;
	}

	bool const is_16bit = (RawHeader.Flags & AUD_FLAG_16BIT) != 0;
	int const channels = (RawHeader.Flags & AUD_FLAG_STEREO) ? 2 : 1;
	int const frame_bytes = (is_16bit ? 2 : 1) * channels;
	int const rate = std::clamp<int>(RawHeader.Rate, 4000, 96000);
	bool const is_streaming = (st->FileHandle != NULL || StreamDecoders[id] != nullptr || st->Callback != NULL);
	bool const whole_sample = (!is_streaming && RawHeader.UncompSize < SECONDARY_BUFFER_SIZE * 3 / 4);

	// A tracker's gain is the whole gain (Master_Of), so the buses that carry the effects slider themselves are not for it.
	AudioEngine::Bus bus = AudioEngine::BUS_SAMPLE;
	if (st->IsScore != 0) {
		bus = AudioEngine::BUS_MUSIC;
	} else if ((st->Original != NULL && st->Original == SpeechBuffer[0]) || _Announcement[id]) {
		bus = AudioEngine::BUS_ANNOUNCER;
	} else if (_RadioVoice[id]) {
		bus = AudioEngine::BUS_SAMPLE_RADIO;
	}

	int const target_bytes = whole_sample ? std::max(frame_bytes, RawHeader.UncompSize) : (SECONDARY_BUFFER_SIZE / 4);
	int const aligned_target = std::max(frame_bytes, (target_bytes / frame_bytes) * frame_bytes);
	int const ring_bytes = whole_sample
		? std::clamp(aligned_target + frame_bytes * 64, 1024, SECONDARY_BUFFER_SIZE * 2)
		: SECONDARY_BUFFER_SIZE;

	st->PlaybackRate = rate;
	st->Stereo = RawHeader.Flags & AUD_FLAG_STEREO;
	st->BitSize = RawHeader.Flags & AUD_FLAG_16BIT;

	st->PlayBuffer = AudioEngine::Create_Stream(
		bus,
		is_16bit ? AudioEngine::PCM_S16 : AudioEngine::PCM_U8,
		channels,
		rate,
		ring_bytes);

	if (st->PlayBuffer == NULL) {
		DebugString("DSAudio: Failed to create AudioEngine stream for slot %d!\n", id);
		Cleanup_Failed_Stream_Slot(id);
		UNLOCK_SECONDARY_MUTEX(id);
		return(-1);
	}

	Prefetch_Audio_Buffer((char *)st->Source, st->Remainder);

	std::vector<char> initial_buf(static_cast<size_t>(aligned_target));
	int const decoded = Sample_Copy(
		st,
		&st->Source,
		&st->Remainder,
		&st->QueueBuffer,
		&st->QueueSize,
		initial_buf.data(),
		aligned_target,
		st->Compression);
	st->DestPtr = NULL;

	bool file_eof = false;
	if (st->FileHandle != NULL || StreamDecoders[id] != nullptr) {
		if (StreamDecoders[id] != nullptr) {
			file_eof = (StreamDecoders[id]->Eof && st->FilePending == 0);
		} else if (st->WavBytesRemaining >= 0) {
			file_eof = (st->WavBytesRemaining == 0 && st->FilePending == 0);
		} else if (st->FileHandle != NULL) {
			file_eof = (!st->FileHandle->Is_Open() || (st->FileHandle->Seek(0, SEEK_CUR) >= st->FileHandle->Size() && st->FilePending == 0));
		}
	}

	if ((int)st->Remainder > 0 || (is_streaming && !file_eof)) {
		if (decoded > 0) {
			AudioEngine::Stream_Write(st->PlayBuffer, initial_buf.data(), decoded);
		}
		st->MoreSource = TRUE;
		st->Service = TRUE;
		st->OneShot = FALSE;
	} else {
		if (decoded > 0) {
			Fade_Sample_Tail(initial_buf.data(), decoded, is_16bit, channels, rate);
			AudioEngine::Stream_Write(st->PlayBuffer, initial_buf.data(), decoded);
		}
		AudioEngine::Stream_Mark_Eof(st->PlayBuffer);
		st->MoreSource = FALSE;
		st->OneShot = TRUE;
		st->Service = TRUE;
	}

	volume = std::clamp(volume, 0, 255);
	if (!preserve_stream_fade) {
		st->StartVolume = volume;
		st->Volume = volume << 7;
	}
	AudioEngine::Stream_Set_Volume(st->PlayBuffer, Internal_To_Linear_Gain(st->Volume, Master_Of(*st)));
	// Hundredths of a decibel by which the far side is quieter; the engine takes the share it loses.
	float const lost = 1.0f - std::pow(10.0f, static_cast<float>(-std::min(std::abs(pan), DSBPAN_RIGHT)) / 2000.0f);
	AudioEngine::Stream_Set_Pan(st->PlayBuffer, pan < 0 ? -lost : lost);

	if (st->PlaybackRate > 0 && !st->IsScore && freq_scale_permille != 1000 && freq_scale_permille > 0) {
		float const pitch = static_cast<float>(std::clamp(freq_scale_permille, 100, 4000)) / 1000.0f;
		AudioEngine::Stream_Set_Pitch(st->PlayBuffer, pitch);
	}

	if (!Start_Primary_Sound_Buffer(FALSE)) {
		AudioEngine::Destroy_Stream(st->PlayBuffer);
		st->PlayBuffer = NULL;
		Cleanup_Failed_Stream_Slot(id);
		UNLOCK_SECONDARY_MUTEX(id);
		return(-1);
	}

	if (AudioEngine::Stream_Start(st->PlayBuffer)) {
		st->Active = TRUE;
		st->Handle = (int)id;
		UNLOCK_SECONDARY_MUTEX(id);
		return(st->Handle);
	}

	AudioEngine::Destroy_Stream(st->PlayBuffer);
	st->PlayBuffer = NULL;
	Cleanup_Failed_Stream_Slot(id);
	UNLOCK_SECONDARY_MUTEX(id);
	return(-1);
}


/// <summary>
/// Takes ownership of the global audio mutex.
/// This is the mutex that guards the driver's shared state against the sound threads. The
/// wait gives up after a while rather than blocking the game forever.
/// </summary>
/// <returns>bool; Was the global audio mutex acquired?</returns>
/// <remarks>Every successful call must be paired with a call to Unlock_Global_Mutex.</remarks>
bool DSAudio::Lock_Global_Mutex(void)
{
	return(WaitForSingleObject(GlobalAudioMutex, MUTEX_TIMEOUT) != WAIT_TIMEOUT ? true : false);
}


/// <summary>
/// Releases the global audio mutex.
/// </summary>
void DSAudio::Unlock_Global_Mutex(void)
{
	ReleaseMutex(GlobalAudioMutex);
}


/// <summary>
/// Takes ownership of every audio mutex.
/// Use this routine to shut the sound timer and the maintenance callback out while the audio
/// system is being reconfigured or torn down. If any one of the mutexes cannot be had, the
/// ones already taken are given back, so the caller never ends up holding a partial set.
/// </summary>
/// <returns>bool; Were all of the audio mutexes acquired?</returns>
/// <remarks>Every successful call must be paired with a call to Unlock_Mutex.</remarks>
bool DSAudio::Lock_Mutex(void)
{
	DebugString("Taking ownership of all audio mutexes\n");

	if (WaitForSingleObject(TimerMutex, MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
		return(false);
	}

	int index = 0;
	while (true) {
		if (WaitForSingleObject(SecondaryBufferMutexes[index], MUTEX_TIMEOUT) == WAIT_TIMEOUT) {
			while (index >= 0) {
				UNLOCK_SECONDARY_MUTEX(index);
				index--;
			}

			ReleaseMutex(TimerMutex);

			return(false);
		}
		index++;

		if (index >= MAX_SFX) {
			break;
		}
	}

	if (!Lock_Global_Mutex()) {
		for (index = 0; index < MAX_SFX; index++) {
			UNLOCK_SECONDARY_MUTEX(index);
		}

		ReleaseMutex(TimerMutex);
		return(false);
	}

	return(true);
}


/// <summary>
/// Releases ownership of every audio mutex.
/// Use this routine to let the sound timer and the maintenance callback run again after a
/// region of code protected by Lock_Mutex.
/// </summary>
void DSAudio::Unlock_Mutex(void)
{
	Unlock_Global_Mutex();

	for (int index = 0; index < MAX_SFX; index++) {
		UNLOCK_SECONDARY_MUTEX(index);
	}

	ReleaseMutex(TimerMutex);

	DebugString("Released ownership of all audio mutexes\n");
}


/***********************************************************************************************
 * Sound_Timer_Callback -- windows timer callback for sound maintenance                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:01PM ST : Created                                                              *
 *=============================================================================================*/

void CALLBACK DSAudio::Sound_Timer_Callback ( UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR )
{
	HANDLE mutex = Audio.TimerMutex;
	if (WaitForSingleObject(mutex, 0) == 0) {
		Audio.maintenance_callback();
		mutex = Audio.TimerMutex;
		ReleaseMutex(mutex);
	}
}


/***********************************************************************************************
 * maintenance_callback -- routine to service the direct play secondary buffers                *
 *                         and other stuff..?                                                  *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *     ....Unknown                                                                             *
 *    10/17/95 10:15PM ST : tidied up a tad for direct sound                                   *
 *=============================================================================================*/
void DSAudio::maintenance_callback(void)
{
	static char _stage[SECONDARY_BUFFER_SIZE / 4];

	for (int index = 0; index < MAX_SFX; index++) {
		if (WaitForSingleObject(SecondaryBufferMutexes[index], 0)) continue;

		SampleTrackerType * st = &SampleTracker[index];

		if (st->Active && st->PlayBuffer != NULL) {
			if (st->Service) {
				bool const is_16bit = (st->BitSize & AUD_FLAG_16BIT) != 0;
				int const channels = (st->Stereo & AUD_FLAG_STEREO) ? 2 : 1;
				int const frame_bytes = (is_16bit ? 2 : 1) * channels;
				int const quarter = ((SECONDARY_BUFFER_SIZE / 4) / frame_bytes) * frame_bytes;

				if (st->MoreSource) {
					while (AudioEngine::Stream_Available_Write_Bytes(st->PlayBuffer) >= quarter) {
						int const bytes_copied = Sample_Copy(
							st,
							&st->Source,
							&st->Remainder,
							&st->QueueBuffer,
							&st->QueueSize,
							_stage,
							quarter,
							st->Compression);

						if (bytes_copied != quarter) {
							bool const exhausted = (st->FileHandle == NULL && StreamDecoders[index] == nullptr && st->Remainder <= 0 && !st->QueueBuffer && st->FilePending == 0);
							if (exhausted) {
								if (bytes_copied > 0) {
									Fade_Sample_Tail(_stage, bytes_copied, is_16bit, channels, st->PlaybackRate);
									AudioEngine::Stream_Write(st->PlayBuffer, _stage, bytes_copied);
								}
								st->MoreSource = FALSE;
								AudioEngine::Stream_Mark_Eof(st->PlayBuffer);
							} else if (bytes_copied > 0) {
								AudioEngine::Stream_Write(st->PlayBuffer, _stage, bytes_copied);
							}
							break;
						}
						AudioEngine::Stream_Write(st->PlayBuffer, _stage, bytes_copied);
					}
				} else {
					if (AudioEngine::Stream_Is_Finished(st->PlayBuffer)) {
						if (st->FileHandle != NULL || StreamDecoders[index] != nullptr) {
							st->MoreSource = TRUE;
							st->OneShot = FALSE;
							st->Service = TRUE;
						} else {
							st->Service = FALSE;
							Stop_Sample(index);
						}
					}
				}
			}

			if (st->Active && !st->QueueBuffer && st->FilePending > 0) {
				unsigned int const odd_idx = static_cast<unsigned int>(st->Odd) % static_cast<unsigned int>(STREAM_BUFFER_COUNT);
				st->QueueBuffer = Audio_Add_Long_To_Pointer(st->FileBuffer, static_cast<int>(odd_idx) * (int)StreamBufferSize);
				st->FilePending--;
				st->Odd = static_cast<short>((odd_idx + 1u) % static_cast<unsigned int>(STREAM_BUFFER_COUNT));
				st->QueueSize = (!st->FilePending) ? st->FilePendingSize : StreamBufferSize;
			}

			if (st->Active && st->Reducer > 0 && st->Volume > 0) {
				if (st->Reducer >= st->Volume) {
					st->Volume = 0;
				} else {
					st->Volume -= st->Reducer;
				}
				AudioEngine::Stream_Set_Volume(st->PlayBuffer, Internal_To_Linear_Gain(st->Volume, Master_Of(*st)));
			} else if (st->Active && st->Increaser > 0) {
				if (st->Volume + st->Increaser >= st->TargetVolume) {
					st->Volume = st->TargetVolume;
					st->Increaser = 0;
				} else {
					st->Volume += st->Increaser;
				}
				AudioEngine::Stream_Set_Volume(st->PlayBuffer, Internal_To_Linear_Gain(st->Volume, Master_Of(*st)));
			}
		}
		UNLOCK_SECONDARY_MUTEX(index);
	}
}


/***************************************************************************
 * STREAM_SAMPLE_VOLUME -- generic streaming sample playback init          *
 *                                                                         *
 * INPUT:                                                                  *
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   07/17/1995 PWG : Created.                                             *
 *=========================================================================*/
int DSAudio::Stream_Sample_Vol(void *buffer, int size, bool (*callback)(short id, short int *odd, void **buffer, int *size), int volume, int handle)
{
	int								playid=-1;      // Sample play ID.
/*
 * SampleTrackerType               *st;                    // Working pointer to sample control structure.
 */
	int							oldsize;                // Copy of original sound size.
	AUDHeaderType                   *header;

	if (buffer && size > 0 && AudioInitialized && !AudioDone) {

		/*
	 	**	Start the first section of the sound playing.
	 	*/
	 	header = (AUDHeaderType *)buffer;
	 	oldsize = header->Size;
		int olduncomp = header->UncompSize;
	 	header->Size = size-sizeof(*header);
		if (oldsize > header->Size && header->UncompSize < SECONDARY_BUFFER_SIZE) {
			header->UncompSize = SECONDARY_BUFFER_SIZE;
		}
	 	playid = Play_Sample_Handle(buffer, 0xFF, volume, handle);
		// Play_Sample_Handle frees st->FileBuffer on failure; only restore header when startup succeeded.
		if (playid != -1) {
			header->Size = oldsize;
			header->UncompSize = olduncomp;

			LOCK_STREAMING_SECONDARY_MUTEX(playid);

			SampleTracker[playid].Callback = callback;
			SampleTracker[playid].Odd = 0;
			if (SampleTracker[playid].FileHandle != NULL || StreamDecoders[playid] != nullptr || SampleTracker[playid].Callback != NULL) {
				SampleTracker[playid].MoreSource = TRUE;
				SampleTracker[playid].OneShot = FALSE;
				SampleTracker[playid].Service = TRUE;
			}

			UNLOCK_STREAMING_SECONDARY_MUTEX(playid);
		}
		return(playid);
	}
	return(playid);
}


/***************************************************************************
 * FILE_STREAM_PRELOAD -- Handles initial proload of streaming samples     *
 *                                                                         *
 * This function is called before a sample which streams from disk is      *
 * started.  It can be called to either fill the buffer in small chunks    *
 * from the call back routine or to fill the entire buffer at once.  This  *
 * is wholely dependant on whether the Loading bit is set within the       *
 * sample tracker.                                                         *
 *                                                                         *
 * INPUT:LockedData.SampleTracker * to the header which tracks this samples*
 *                                                              processing.*
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/05/1995 PWG : Created.                                             *
 *=========================================================================*/

void DSAudio::File_Stream_Preload(int handle)
{
	LOCK_STREAMING_SECONDARY_MUTEX(handle);

	SampleTrackerType	*st		= &SampleTracker[handle];
//	int					fh			= st->FileHandle;
	int					maxnum	= (STREAM_BUFFER_COUNT >> 1) + STREAM_CUSHION_BLOCKS;
	void					*buffer	= st->FileBuffer;
	int					num;

	/*
	**	Figure just how much we need to load.  If we are doing the load in progress
	**	then we will only load two blocks.
	*/
	if (st->Loading) {
		num = st->FilePending + 2;
	   num = std::min(num, maxnum);
	} else {
		num = maxnum;
	}

	//EnterCriticalSection(&GlobalAudioCriticalSection);

	/*
	**	Loop through the blocks and load up the number we need.
	*/
	int index = st->FilePending;
	if (st->FileHandle != NULL || StreamDecoders[handle] != nullptr) {
		for (index = st->FilePending; index < num; index++) {
			if (StreamDecoders[handle] != nullptr) {
				if (StreamDecoders[handle]->Eof) {
					break;
				}
				int s = Decode_Ma_Bytes(StreamDecoders[handle], Audio_Add_Long_To_Pointer(buffer, (int)index * (int)StreamBufferSize), StreamBufferSize);
				if (s > 0) {
					st->FilePendingSize = s;
					st->FilePending++;
				}
				if (s < StreamBufferSize || StreamDecoders[handle]->Eof) break;
			} else if (st->FileHandle != NULL) {
				if (st->WavBytesRemaining == 0) {
					break;
				}
				int req = (st->WavBytesRemaining > 0) ? std::min<int>(StreamBufferSize, st->WavBytesRemaining) : StreamBufferSize;
				int s = st->FileHandle->Read(Audio_Add_Long_To_Pointer(buffer, (int)index * (int)StreamBufferSize), req);
				if (s > 0) {
					if (st->WavBytesRemaining > 0) {
						st->WavBytesRemaining -= s;
					}
					st->FilePendingSize = s;
					st->FilePending++;
				}
				if (s < StreamBufferSize || st->WavBytesRemaining == 0) break;
			}
		}
	}

//	Sound_Timer_Callback(0,0,0,0,0);	//Shouldnt block as we are calling it from the same thread



	/*
	**	If the last block was incomplete (ie. it didn't completely fill the buffer) or
	**	we have now filled up as much of the Streaming Buffer as we need to, then now is
	**	the time to kick off the sample.
	*/
	bool const ma_eof = (StreamDecoders[handle] != nullptr && StreamDecoders[handle]->Eof);
	if (st->FilePendingSize < StreamBufferSize || st->WavBytesRemaining == 0 || ma_eof || index == maxnum) {

		/*
		**	Actually start the sample playing, and don't worry about the file callback
		**	it won't be called for a while.
		*/
		int size						= (st->FilePending == 1) ? st->FilePendingSize : StreamBufferSize;
		if (Stream_Sample_Vol(buffer, size, File_Callback, (int)st->Volume >> 7, handle) == -1) {
			Cleanup_Failed_Stream_Slot(handle);
			UNLOCK_STREAMING_SECONDARY_MUTEX(handle);
			return;
		}

		/*
		**	The Sample is finished loading (if it was loading in small pieces) so record that
		**	so that it will now use the active logic in the file call back.
		*/
		st->Loading					= FALSE;

		/*
		**	Decrement the file pending because the first block is already playing thanks
		**	to the play sample call above.
		*/
		if (st->FilePending > 0) {
			st->FilePending--;
		}

		/*
		**	If File pending is now a zero, then we only preloaded one block and there
		**	is nothing more to play.  So clear the sample tracing structure of the
		**	information it no longer needs, provided EOF has actually been reached.
		*/
		bool reached_eof = false;
		if (st->FileHandle != NULL || StreamDecoders[handle] != nullptr) {
			if (StreamDecoders[handle] != nullptr) {
				reached_eof = StreamDecoders[handle]->Eof;
			} else if (st->WavBytesRemaining >= 0) {
				reached_eof = (st->WavBytesRemaining == 0);
			} else if (st->FileHandle != NULL) {
				reached_eof = (!st->FileHandle->Is_Open() || st->FileHandle->Seek(0, SEEK_CUR) >= st->FileHandle->Size());
			}
		}

		if (!st->FilePending && reached_eof) {
			st->Odd					= 0;
			st->QueueBuffer		= 0;
			st->QueueSize			= 0;
			st->FilePendingSize	= 0;
			st->Callback			= NULL;
			Close_Stream_Decoder(handle);
			if (st->FileHandle != NULL) {
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
			}
		} else {
			/*
			**	The QueueBuffer counts as an already played block so remove it from the total.
			**	Note: We didn't remove it before because there might not have been one.
			*/
			if (st->FilePending > 0) {
				st->FilePending--;
			}

			/*
			**	When we start loading we need to start past the first two blocks.  Why this
			**	is called Odd, I haven't got the slightest.
			*/
			st->Odd = 2;

			/*
			**	If the file pending size is less than the stream buffer, then the last block
			**	we loaded was the last block period.  So close the file and reset the handle.
			*/
			bool const close_now = (StreamDecoders[handle] != nullptr)
				? StreamDecoders[handle]->Eof
				: ((st->FilePendingSize != StreamBufferSize && st->WavBytesRemaining < 0) || st->WavBytesRemaining == 0);
			if (close_now && (st->FileHandle != NULL || StreamDecoders[handle] != nullptr)) {
				Close_Stream_Decoder(handle);
				if (st->FileHandle != NULL) {
					st->FileHandle->Close();
					delete st->FileHandle;
					st->FileHandle = NULL;
				}
			}

			/*
			**	The Queue buffer needs to point at the next block to be processed.  The size
			**	of the queue is dependant on how many more blocks there are.
			*/
			st->QueueBuffer = Audio_Add_Long_To_Pointer(buffer, StreamBufferSize);
			if (!st->FilePending) {
				st->QueueSize = st->FilePendingSize;
			} else {
				st->QueueSize = StreamBufferSize;
			}
		}

		if (st->FileHandle != NULL || StreamDecoders[handle] != nullptr || st->Callback != NULL) {
			st->MoreSource = TRUE;
			st->OneShot = FALSE;
			st->Service = TRUE;
		}
	}
	//LeaveCriticalSection(&GlobalAudioCriticalSection);
	UNLOCK_STREAMING_SECONDARY_MUTEX(handle);

}


/***********************************************************************************************
 * File_Stream_Sample_Vol -- Streams a sample directly from a file.                            *
 *                                                                                             *
 *    This will take the file specified and play it directly from disk.                        *
 *    It performs this by allocating a temporary buffer in XMS/EMS and                         *
 *    then keeping this buffer filled by the Sound_Callback() routine.                         *
 *                                                                                             *
 * INPUT:   filename -- The name of the file to play.                                          *
 *                                                                                             *
 * OUTPUT:  Returns the handle to the sound -- just like Play_Sample().                        *
 *                                                                                             *
 * WARNINGS:   The temporary buffer is allocated when this routine is                          *
 *             called and then freed when the sound is finished.  Keep                         *
 *             this in mind.                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *=============================================================================================*/

/// <summary>
/// Parses a standard RIFF WAVE PCM file header if present, positioning the file stream
/// at the beginning of the raw PCM payload and populating an equivalent AUDHeaderType.
/// If the file is not a RIFF WAVE stream, rewinds to offset 0 and returns false.
/// </summary>
static bool Parse_WAV_Stream_Header(CCFileClass *fh, AUDHeaderType &out_header, int &out_data_bytes)
{
	unsigned char riff_hdr[12];
	if (fh->Read(riff_hdr, 12) != 12) {
		fh->Seek(0, SEEK_SET);
		return(false);
	}
	if (memcmp(riff_hdr, "RIFF", 4) != 0 || memcmp(riff_hdr + 8, "WAVE", 4) != 0) {
		fh->Seek(0, SEEK_SET);
		return(false);
	}

	bool got_fmt = false;
	unsigned short fmt_tag = 0;
	unsigned short fmt_channels = 1;
	unsigned int fmt_rate = 22050;
	unsigned short fmt_bits = 16;

	int const file_size = fh->Size();
	if (file_size < 12) {
		fh->Seek(0, SEEK_SET);
		return(false);
	}
	int64_t pos = 12;
	unsigned char chunk_hdr[8];
	while (pos + 8 <= static_cast<int64_t>(file_size) && fh->Read(chunk_hdr, 8) == 8) {
		uint32_t chunk_size = 0;
		std::memcpy(&chunk_size, chunk_hdr + 4, 4);
		int64_t const payload_pos = pos + 8;
		int64_t const remaining64 = static_cast<int64_t>(file_size) - payload_pos;
		if (memcmp(chunk_hdr, "fmt ", 4) == 0) {
			if (chunk_size < 16 || static_cast<int64_t>(chunk_size) > remaining64) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			unsigned char fmt_buf[16];
			if (fh->Read(fmt_buf, 16) != 16) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			std::memcpy(&fmt_tag, fmt_buf + 0, 2);
			std::memcpy(&fmt_channels, fmt_buf + 2, 2);
			std::memcpy(&fmt_rate, fmt_buf + 4, 4);
			std::memcpy(&fmt_bits, fmt_buf + 14, 2);
			// WAVE_FORMAT_EXTENSIBLE: the real format tag is the first word of the sub-format GUID
			// (cbSize 2, valid bits 2, channel mask 4, then the GUID).
			if (fmt_tag == 0xFFFE && chunk_size >= 40) {
				unsigned char ext_buf[24];
				if (fh->Read(ext_buf, 24) == 24) {
					std::memcpy(&fmt_tag, ext_buf + 8, 2);
				}
			}
			int64_t const next_pos = payload_pos + static_cast<int64_t>(chunk_size) + static_cast<int64_t>(chunk_size & 1u);
			if (next_pos <= pos || next_pos > static_cast<int64_t>(file_size)) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			if (fh->Seek(static_cast<int>(next_pos), SEEK_SET) != static_cast<int>(next_pos)) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			pos = next_pos;
			got_fmt = true;
		} else if (memcmp(chunk_hdr, "data", 4) == 0) {
			if (!got_fmt || fmt_tag != WAVE_FORMAT_PCM || (fmt_channels != 1 && fmt_channels != 2) || (fmt_bits != 8 && fmt_bits != 16)) {
				DebugString("DSAudio: unsupported WAV (tag %u, %u ch, %u bit, %u Hz)\n", (unsigned)fmt_tag, (unsigned)fmt_channels, (unsigned)fmt_bits, fmt_rate);
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			// A streamed or truncated file may declare a bogus data size; never trust it past EOF.
			int remaining = static_cast<int>(remaining64);
			if (remaining < 0) remaining = 0;
			if (chunk_size == 0 || chunk_size > (unsigned int)remaining) {
				chunk_size = (unsigned int)remaining;
			}
			unsigned int block_align = (unsigned int)fmt_channels * (fmt_bits / 8u);
			chunk_size -= chunk_size % block_align;
			if (chunk_size == 0) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			memset(&out_header, 0, sizeof(out_header));
			out_header.Rate = (unsigned short)std::clamp<unsigned int>(fmt_rate, 8000u, 65535u);
			out_header.Size = (int)chunk_size;
			out_header.UncompSize = (int)chunk_size;
			out_header.Flags = ((fmt_channels == 2) ? AUD_FLAG_STEREO : 0) | ((fmt_bits == 16) ? AUD_FLAG_16BIT : 0);
			out_header.Compression = SCOMP_NONE;
			out_data_bytes = (int)chunk_size;
			return(true);
		} else {
			int64_t const next_pos = payload_pos + static_cast<int64_t>(chunk_size) + static_cast<int64_t>(chunk_size & 1u);
			if (next_pos <= pos || next_pos > static_cast<int64_t>(file_size)) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			if (fh->Seek(static_cast<int>(next_pos), SEEK_SET) != static_cast<int>(next_pos)) {
				fh->Seek(0, SEEK_SET);
				return(false);
			}
			pos = next_pos;
		}
	}

	fh->Seek(0, SEEK_SET);
	return(false);
}


int DSAudio::File_Stream_Sample_Vol(char const *filename, int volume, bool real_time_start, float seek_fraction)
{
	SampleTrackerType       *st;
	CCFileClass *fh;
	int     handle = -1;

	if (AudioInitialized && !AudioDone && filename && CCFileClass(filename).Is_Available()) {


		/*
		**	Reserve a handle so that we can fill in the sample tracker
		**	with the needed information.  If we dont get valid handle then
		**	we might as well give up.
		*/
		handle = Get_Free_Sample_Handle(0xFF);
		if (handle == -1) {
			return(-1);
		}

		char const * ext = strrchr(filename, '.');
		bool const is_ogg_or_flac_ext = (ext != NULL && (stricmp(ext, ".OGG") == 0 || stricmp(ext, ".FLAC") == 0));
		bool const is_wav_ext = (ext != NULL && stricmp(ext, ".WAV") == 0);

		// Loose .OGG/.FLAC music streams open, seek, and decode their first blocks on Audio_Keeper
		// without calling MixFileClass/CCFileClass off the main thread.
		if (real_time_start && is_ogg_or_flac_ext) {
			CDFileClass loose(filename);
			if (loose.Is_Available() && loose.File_Name() != NULL && loose.File_Name()[0] != '\0') {
				std::string loose_path(loose.File_Name());
				void * const buffer = new (std::nothrow) char[StreamBufferSize * STREAM_BUFFER_COUNT];
				if (buffer == NULL) {
					DebugString("DSAudio[%d]: ***ERROR*** Unable to obtain streaming buffer\n", handle);
					return(-1);
				}

				LOCK_STREAMING_SECONDARY_MUTEX(handle);
				Close_Stream_Decoder(handle);
				volume = std::clamp(volume, 0, 255);
				st = &SampleTracker[handle];
				st->IsScore = TRUE;
				st->Active = FALSE;
				st->Loading = TRUE;
				st->FilePending = 0;
				st->FilePendingSize = 0;
				st->StartVolume = volume;
				st->Volume = volume << 7;
				st->Reducer = 0;
				st->Increaser = 0;
				st->TargetVolume = 0;
				st->WavBytesRemaining = -1;
				st->SosSeeded = false;
				st->FileHandle = NULL;
				st->FileBuffer = buffer;
				st->QueueBuffer = NULL;
				st->QueueSize = 0;
				st->Callback = NULL;
				_AsyncOpens[handle].Pending = true;
				_AsyncOpens[handle].InProgress = false;
				_AsyncOpens[handle].Gen = ++_AsyncOpenNextGen;
				_AsyncOpens[handle].LoosePath = std::move(loose_path);
				_AsyncOpens[handle].SeekFraction = seek_fraction;
				UNLOCK_STREAMING_SECONDARY_MUTEX(handle);

				Ensure_Keeper_Running_And_Wake();
				return(handle);
			}
		}

		/*
		**	Lets see if we can sucessfully open up the file.  If we can't,
		**	then there is no point in going any farther.
		*/
		fh = new CCFileClass(filename);
		if (!fh->Is_Available() || !fh->Open()) {
			DebugString("DSAudio[%d]: ***ERROR*** Unable to open file %s\n", handle, filename);
			delete fh;
			return(-1);
		}

		void *buffer;

		/*
		**	Check the header first: plain PCM .WAV streams directly, while .OGG, .FLAC, and
		**	non-PCM .WAV (such as IMA-ADPCM) decode through miniaudio; unrecognized files of
		**	those formats are rejected rather than streamed as raw AUD.
		*/

		AUDHeaderType wav_header;
		int wav_data_bytes = -1;
		bool is_wav = false;
		if (!is_ogg_or_flac_ext) {
			is_wav = Parse_WAV_Stream_Header(fh, wav_header, wav_data_bytes);
		}

		bool try_ma = false;
		if (!is_wav) {
			if (is_ogg_or_flac_ext || is_wav_ext) {
				try_ma = true;
			} else {
				unsigned char magic[4] = {};
				int const got = fh->Read(magic, 4);
				fh->Seek(0, SEEK_SET);
				if (got == 4 && (memcmp(magic, "OggS", 4) == 0 || memcmp(magic, "fLaC", 4) == 0 || memcmp(magic, "RIFF", 4) == 0)) {
					try_ma = true;
				}
			}
		}

		MaStreamDecoder * ma_dec = nullptr;
		AUDHeaderType ma_header{};
		if (try_ma) {
			ma_dec = new (std::nothrow) MaStreamDecoder();
			ma_uint64 total_frames = 0;
			if (ma_dec == nullptr || !Init_Ma_Stream_Decoder(fh, ma_dec, total_frames)) {
				DebugString("DSAudio[%d]: ***ERROR*** %s is not a playable audio stream\n", handle, filename);
				delete ma_dec;
				fh->Close();
				delete fh;
				return(-1);
			}
			ma_uint64 remaining_frames = total_frames;
			if (seek_fraction > 0.0f && total_frames > 0) {
				float const clamped = std::clamp(seek_fraction, 0.0f, 0.995f);
				ma_uint64 const target_frame = static_cast<ma_uint64>(static_cast<double>(total_frames) * static_cast<double>(clamped));
				if (target_frame > 0 && target_frame < total_frames) {
					if (ma_decoder_seek_to_pcm_frame(&ma_dec->Decoder, target_frame) == MA_SUCCESS) {
						remaining_frames = total_frames - target_frame;
					} else {
						ma_decoder_uninit(&ma_dec->Decoder);
						ma_uint64 retry_frames = 0;
						if (!Init_Ma_Stream_Decoder(fh, ma_dec, retry_frames)) {
							delete ma_dec;
							fh->Close();
							delete fh;
							return(-1);
						}
						remaining_frames = retry_frames;
					}
				}
			}
			ma_header.Rate = static_cast<unsigned short>(std::clamp<ma_uint32>(ma_dec->Decoder.outputSampleRate, 4000, 65535));
			ma_uint64 const rem_bytes64 = remaining_frames * static_cast<ma_uint64>(ma_dec->FrameBytes);
			int const header_bytes = (rem_bytes64 > 0 && rem_bytes64 <= static_cast<ma_uint64>(INT_MAX))
				? static_cast<int>(rem_bytes64)
				: ((rem_bytes64 > static_cast<ma_uint64>(INT_MAX)) ? INT_MAX : SECONDARY_BUFFER_SIZE);
			ma_header.Size = header_bytes;
			ma_header.UncompSize = header_bytes;
			ma_header.Flags = static_cast<unsigned char>(((ma_dec->Decoder.outputChannels == 2) ? AUD_FLAG_STEREO : 0) | AUD_FLAG_16BIT);
			ma_header.Compression = SCOMP_NONE;
		}

		if (IsStreamBufferClaimed) {
			buffer = new (std::nothrow) char[StreamBufferSize * STREAM_BUFFER_COUNT];
		} else {
			buffer = FileStreamBuffer;
			IsStreamBufferClaimed = 1;
		}

		if (buffer == NULL) {
			if (ma_dec != nullptr) {
				ma_decoder_uninit(&ma_dec->Decoder);
				delete ma_dec;
			}
			fh->Close();
			delete fh;
			DebugString("DSAudio[%d]: ***ERROR*** Unable to obtain streaming buffer\n", handle);
			return(-1);
		}

		LOCK_STREAMING_SECONDARY_MUTEX(handle);
		Close_Stream_Decoder(handle);

		/*
		**	Now lets get a pointer to the proper sample handler and start
		**	our manipulations.
		*/
		volume = std::clamp(volume, 0, 255);
		st							= &SampleTracker[handle];
		st->IsScore				= TRUE;
		st->FilePending		= 0;
		st->FilePendingSize	= 0;
		st->Loading				= real_time_start;
		st->StartVolume			= volume;
		st->Volume				= volume << 7;
		st->Reducer				= 0;
		st->Increaser			= 0;
		st->TargetVolume		= 0;
		st->WavBytesRemaining	= -1;
		st->SosSeeded			= false;
		st->FileHandle			= fh;
		st->FileBuffer			= buffer;
		StreamDecoders[handle]	= ma_dec;

		if (ma_dec != nullptr) {
			memcpy(buffer, &ma_header, sizeof(AUDHeaderType));
			int const first_payload_max = StreamBufferSize - static_cast<int>(sizeof(AUDHeaderType));
			int const got = Decode_Ma_Bytes(ma_dec, static_cast<char *>(buffer) + sizeof(AUDHeaderType), first_payload_max);
			if (got <= 0) {
				Close_Stream_Decoder(handle);
				st->FileHandle->Close();
				delete st->FileHandle;
				st->FileHandle = NULL;
				if (st->FileBuffer != NULL) {
					if (st->FileBuffer != FileStreamBuffer) {
						delete [] static_cast<char *>(st->FileBuffer);
					} else {
						IsStreamBufferClaimed = false;
					}
					st->FileBuffer = NULL;
				}
				st->Loading = false;
				st->IsScore = FALSE;
				UNLOCK_STREAMING_SECONDARY_MUTEX(handle);
				return(-1);
			}
			st->FilePending = 1;
			st->FilePendingSize = static_cast<int>(sizeof(AUDHeaderType)) + got;
		} else if (is_wav) {
			if (seek_fraction > 0.0f && wav_data_bytes > 0) {
				float clamped = std::clamp(seek_fraction, 0.0f, 0.995f);
				int block_align = ((wav_header.Flags & AUD_FLAG_STEREO) ? 2 : 1) * ((wav_header.Flags & AUD_FLAG_16BIT) ? 2 : 1);
				int skip = (int)(((double)wav_data_bytes * (double)clamped) / block_align) * block_align;
				if (skip > 0 && skip < wav_data_bytes) {
					fh->Seek(skip, SEEK_CUR);
					wav_data_bytes -= skip;
					wav_header.Size = wav_data_bytes;
					wav_header.UncompSize = wav_data_bytes;
				}
			}
			memcpy(buffer, &wav_header, sizeof(AUDHeaderType));
			int first_payload_max = StreamBufferSize - (int)sizeof(AUDHeaderType);
			int to_read = std::min(first_payload_max, wav_data_bytes);
			int got = (to_read > 0) ? fh->Read((char *)buffer + sizeof(AUDHeaderType), to_read) : 0;
			if (got < 0) got = 0;
			st->FilePending = 1;
			st->FilePendingSize = (int)sizeof(AUDHeaderType) + got;
			st->WavBytesRemaining = wav_data_bytes - got;
		} else if (seek_fraction > 0.0f) {
			AUDHeaderType aud_header;
			if (fh->Read(&aud_header, sizeof(AUDHeaderType)) == sizeof(AUDHeaderType)) {
				float clamped = std::clamp(seek_fraction, 0.0f, 0.995f);
				if (aud_header.Compression == SCOMP_NONE && aud_header.Size > 0) {
					int block_align = ((aud_header.Flags & AUD_FLAG_STEREO) ? 2 : 1) * ((aud_header.Flags & AUD_FLAG_16BIT) ? 2 : 1);
					int skip = (int)(((double)aud_header.Size * (double)clamped) / block_align) * block_align;
					if (skip > 0 && skip < aud_header.Size) {
						fh->Seek(skip, SEEK_CUR);
						aud_header.Size -= skip;
						aud_header.UncompSize -= skip;
					}
				} else if (aud_header.Compression == SCOMP_SOS && aud_header.UncompSize > 0) {
					struct FileReader {
						FileClass * File;
						int Read(void * buffer, int bytes) { return(File->Read(buffer, bytes)); }
						void Skip(int bytes) { File->Seek(bytes, SEEK_CUR); }
					} reader{fh};

					/*
					**	The score was packed as one continuous ADPCM stream, so the frames skipped here are
					**	decoded to reach the state the first played frame needs.
					*/
					SosCompressInfo walk{};
					SosSeek::Start(walk, (aud_header.Flags & AUD_FLAG_STEREO) != 0, (aud_header.Flags & AUD_FLAG_16BIT) != 0);
					int target_uncomp = (int)((double)aud_header.UncompSize * (double)clamped);
					SosSeek::Result skipped = SosSeek::Walk(reader, walk, target_uncomp, MagicNumber);
					if (skipped.SkippedPacked > 0 && skipped.SkippedPacked < aud_header.Size) {
						aud_header.Size -= skipped.SkippedPacked;
						aud_header.UncompSize -= skipped.SkippedUnpacked;
						st->SosSeed[0] = walk.Channels[0];
						st->SosSeed[1] = walk.Channels[1];
						st->SosSeeded = true;
					}
				}
				memcpy(buffer, &aud_header, sizeof(AUDHeaderType));
				int first_payload_max = StreamBufferSize - (int)sizeof(AUDHeaderType);
				int got = (first_payload_max > 0) ? fh->Read((char *)buffer + sizeof(AUDHeaderType), first_payload_max) : 0;
				if (got < 0) got = 0;
				st->FilePending = 1;
				st->FilePendingSize = (int)sizeof(AUDHeaderType) + got;
			} else {
				fh->Seek(0, SEEK_SET);
			}
		}

		UNLOCK_STREAMING_SECONDARY_MUTEX(handle);

		/*
		**	Now that we have setup our initial data properly, let load up
		**	the beginning of the sample we intend to stream.
		*/
		File_Stream_Preload(handle);

		LOCK_STREAMING_SECONDARY_MUTEX(handle);
		bool const failed_start = (!st->Active && !st->Loading);
		if (!failed_start && (st->FileHandle != NULL || st->Callback != NULL)) {
			st->MoreSource = TRUE;
			st->OneShot = FALSE;
			st->Service = TRUE;
		}
		UNLOCK_STREAMING_SECONDARY_MUTEX(handle);
		if (failed_start) {
			return(-1);
		}
	}

	return(handle);
}


/// <summary>
/// Starts streaming an audio file (.WAV or .AUD) from silence and smoothly fades its
/// volume up to target_volume over fade_ticks (measured in 60 Hz TIMER_SECOND ticks).
/// </summary>
int DSAudio::File_Stream_Sample_Fade_In(char const *filename, int target_volume, int fade_ticks, bool real_time_start, float seek_fraction)
{
	target_volume = std::clamp(target_volume, 0, 255);
	if (fade_ticks <= 0 || target_volume == 0) {
		return(File_Stream_Sample_Vol(filename, target_volume, real_time_start, seek_fraction));
	}

	int handle = File_Stream_Sample_Vol(filename, 0, real_time_start, seek_fraction);
	if (handle != -1) {
		Fade_In_Sample(handle, target_volume, fade_ticks);
	}
	return(handle);
}


/***********************************************************************************************
 * Sound_Callback -- Audio driver callback function.                                           *
 *                                                                                             *
 *    Maintains the audio buffers.  This routine must be called at least                       *
 *    11 times per second or else audio glitches will occur.                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   If this routine is not called often enough then audio                           *
 *             glitches will occur.                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/06/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void DSAudio::Sound_Callback(void)
{
	int					index;
	SampleTrackerType	*st;

	if (AudioInitialized && !AudioDone) {

		// Keeper async pass: open, seek, and decode initial blocks of loose .OGG/.FLAC streams off the main thread.
		if (_KeeperThreadId != 0 && GetCurrentThreadId() == _KeeperThreadId && _KeeperAsyncPass) {
			int const block_size = StreamBufferSize;
			if (block_size <= static_cast<int>(sizeof(AUDHeaderType))) {
				return;
			}
			constexpr int INITIAL_BLOCKS = 4;
			for (int handle = 0; handle < MAX_SFX; ++handle) {
				uint64_t my_gen = 0;
				std::string loose_path;
				float seek_fraction = 0.0f;
				{
					LOCK_SECONDARY_MUTEX(handle);
					AsyncStreamOpen & req = _AsyncOpens[handle];
					if (!req.Pending) {
						UNLOCK_SECONDARY_MUTEX(handle);
						continue;
					}
					req.Pending = false;
					req.InProgress = true;
					my_gen = req.Gen;
					loose_path = std::move(req.LoosePath);
					seek_fraction = req.SeekFraction;
					UNLOCK_SECONDARY_MUTEX(handle);
				}

				MaStreamDecoder * ma_dec = new (std::nothrow) MaStreamDecoder();
				std::vector<char> decoded_blocks;
				int blocks_filled = 0;
				int last_block_size = 0;
				bool decoder_ready = false;
				bool ok = false;

				if (ma_dec != nullptr) {
					ma_dec->LooseFile = std::fopen(loose_path.c_str(), "rb");
					if (ma_dec->LooseFile != nullptr && _fseeki64(ma_dec->LooseFile, 0, SEEK_END) == 0) {
						ma_dec->LooseSize = _ftelli64(ma_dec->LooseFile);
						_fseeki64(ma_dec->LooseFile, 0, SEEK_SET);
					}
					ma_uint64 total_frames = 0;
					if (ma_dec->LooseFile != nullptr && ma_dec->LooseSize > 0 && Init_Ma_Loose_Decoder(ma_dec, total_frames)) {
						decoder_ready = true;
						ma_uint64 remaining_frames = total_frames;
						bool seek_ok = true;
						if (seek_fraction > 0.0f && total_frames > 0) {
							float const clamped = std::clamp(seek_fraction, 0.0f, 0.995f);
							ma_uint64 const target_frame = static_cast<ma_uint64>(static_cast<double>(total_frames) * static_cast<double>(clamped));
							if (target_frame > 0 && target_frame < total_frames) {
								if (ma_decoder_seek_to_pcm_frame(&ma_dec->Decoder, target_frame) == MA_SUCCESS) {
									remaining_frames = total_frames - target_frame;
								} else {
									ma_decoder_uninit(&ma_dec->Decoder);
									decoder_ready = false;
									ma_uint64 retry_frames = 0;
									if (Init_Ma_Loose_Decoder(ma_dec, retry_frames)) {
										decoder_ready = true;
										remaining_frames = retry_frames;
									} else {
										seek_ok = false;
									}
								}
							}
						}
						if (seek_ok && decoder_ready) {
							AUDHeaderType ma_header{};
							ma_header.Rate = static_cast<unsigned short>(std::clamp<ma_uint32>(ma_dec->Decoder.outputSampleRate, 4000, 65535));
							ma_uint64 const rem_bytes64 = remaining_frames * static_cast<ma_uint64>(ma_dec->FrameBytes);
							int const header_bytes = (rem_bytes64 > 0 && rem_bytes64 <= static_cast<ma_uint64>(INT_MAX))
								? static_cast<int>(rem_bytes64)
								: ((rem_bytes64 > static_cast<ma_uint64>(INT_MAX)) ? INT_MAX : SECONDARY_BUFFER_SIZE);
							ma_header.Size = header_bytes;
							ma_header.UncompSize = header_bytes;
							ma_header.Flags = static_cast<unsigned char>(((ma_dec->Decoder.outputChannels == 2) ? AUD_FLAG_STEREO : 0) | AUD_FLAG_16BIT);
							ma_header.Compression = SCOMP_NONE;

							decoded_blocks.resize(static_cast<size_t>(block_size) * INITIAL_BLOCKS);
							std::memcpy(decoded_blocks.data(), &ma_header, sizeof(AUDHeaderType));
							int const first_max = block_size - static_cast<int>(sizeof(AUDHeaderType));
							int const got0 = Decode_Ma_Bytes(ma_dec, decoded_blocks.data() + sizeof(AUDHeaderType), first_max);
							if (got0 > 0) {
								blocks_filled = 1;
								last_block_size = static_cast<int>(sizeof(AUDHeaderType)) + got0;
								ok = true;
								for (int b = 1; b < INITIAL_BLOCKS && !ma_dec->Eof; ++b) {
									int const got = Decode_Ma_Bytes(ma_dec, decoded_blocks.data() + static_cast<size_t>(b) * static_cast<size_t>(block_size), block_size);
									if (got <= 0) break;
									blocks_filled++;
									last_block_size = got;
									if (got < block_size) break;
								}
							}
						}
					}
					if (!ok) {
						if (decoder_ready) {
							ma_decoder_uninit(&ma_dec->Decoder);
						}
						if (ma_dec->LooseFile != nullptr) {
							std::fclose(ma_dec->LooseFile);
							ma_dec->LooseFile = nullptr;
						}
						delete ma_dec;
						ma_dec = nullptr;
					}
				}

				std::lock_guard<std::mutex> svc_lock(_Service->Lock);
				LOCK_SECONDARY_MUTEX(handle);
				_AsyncOpens[handle].InProgress = false;
				SampleTrackerType * const slot = &SampleTracker[handle];
				if (_Service->Ending.load(std::memory_order_acquire) || !AudioInitialized || AudioDone || _AsyncOpens[handle].Gen != my_gen || !slot->Loading || slot->FileBuffer == NULL) {
					if (ma_dec != nullptr) {
						ma_decoder_uninit(&ma_dec->Decoder);
						if (ma_dec->LooseFile != nullptr) {
							std::fclose(ma_dec->LooseFile);
						}
						delete ma_dec;
					}
					UNLOCK_SECONDARY_MUTEX(handle);
					continue;
				}
				if (!ok || ma_dec == nullptr) {
					DebugString("DSAudio[%d]: ***ERROR*** %s is not a playable audio stream\n", handle, loose_path.c_str());
					Cleanup_Failed_Stream_Slot(handle);
					UNLOCK_SECONDARY_MUTEX(handle);
					continue;
				}

				std::memcpy(slot->FileBuffer, decoded_blocks.data(), static_cast<size_t>(blocks_filled) * static_cast<size_t>(block_size));
				StreamDecoders[handle] = ma_dec;
				slot->FilePending = blocks_filled;
				slot->FilePendingSize = last_block_size;

				int const first_size = (slot->FilePending == 1) ? slot->FilePendingSize : block_size;
				if (Stream_Sample_Vol(slot->FileBuffer, first_size, File_Callback, (int)slot->Volume >> 7, handle) == -1) {
					Cleanup_Failed_Stream_Slot(handle);
					UNLOCK_SECONDARY_MUTEX(handle);
					continue;
				}
				slot->Loading = FALSE;
				if (slot->FilePending > 0) {
					slot->FilePending--;
				}
				bool const reached_eof = (StreamDecoders[handle] == nullptr || StreamDecoders[handle]->Eof);
				if (!slot->FilePending && reached_eof) {
					slot->Odd = 0;
					slot->QueueBuffer = NULL;
					slot->QueueSize = 0;
					slot->FilePendingSize = 0;
					slot->Callback = NULL;
					Close_Stream_Decoder(handle);
				} else {
					if (slot->FilePending > 0) {
						slot->FilePending--;
					}
					slot->Odd = 2;
					if (reached_eof) {
						Close_Stream_Decoder(handle);
					}
					slot->QueueBuffer = Audio_Add_Long_To_Pointer(slot->FileBuffer, block_size);
					slot->QueueSize = (!slot->FilePending) ? slot->FilePendingSize : block_size;
				}
				if (StreamDecoders[handle] != nullptr || slot->Callback != NULL) {
					slot->MoreSource = TRUE;
					slot->OneShot = FALSE;
					slot->Service = TRUE;
				}
				UNLOCK_SECONDARY_MUTEX(handle);
			}
			return;
		}

		/*
		**	Call the timer callback now as we may block it in this function
		*/
		//Sound_Timer_Callback(0,0,0,0,0);

		for (index = 0; index < MAX_SFX; index++) {
			st = &SampleTracker[index];

			LOCK_SECONDARY_MUTEX(index);

			if (st->Loading) {
				if (!_AsyncOpens[index].Pending && !_AsyncOpens[index].InProgress) {
					File_Stream_Preload(index);
				}
			} else {
				/*
				**	General service routine to handle moving small blocks from the
				**	source into the low RAM staging buffers.
				*/

				if (st->Active) {

					/*
					**	Special check to see if the sample is a fading one AND
					**	it has faded to silence, then stop it here.
					*/
					if (st->Reducer > 0 && !st->Volume) {
						//EnterCriticalSection(&GlobalAudioCriticalSection);
						Stop_Sample(index);
						//LeaveCriticalSection(&GlobalAudioCriticalSection);
					} else {

						/*
						**	Fill the queuebuffer if it is currently empty
						**	and there is a callback function defined to fill it.
						**
						**	PWG/CDY & CO: We should be down by at least two blocks
						**	before we bother with this
						*/

						if ((st->Callback && !st->QueueBuffer) ||
							((st->FileHandle || StreamDecoders[index] != nullptr) && st->FilePending < STREAM_BUFFER_COUNT-3)
							) {

							if (!st->Callback((short)index, (short int *)&st->Odd, &st->QueueBuffer, &st->QueueSize)) {
									st->Callback = NULL;
							}
			 			}
		  			}
				}
			}

			UNLOCK_SECONDARY_MUTEX(index);
			/*
			**	Advance to the next sample control structure.
			*/
			st++;
		}

	}
}


/***************************************************************************
 * FILE_CALLBACK -- called to fill queue buffer for streaming sample       *
 *                                                                         *
 * This callback is called whenever the queue buffer playback has begun    *
 * and another buffer is needed for queuing up.  Returns TRUE if there     *
 * is more data to read from the file.                                     *
 *                                                                         *
 * INPUT:   WORD id         - the sample id number                         *
 *            WORD *odd      - which sample buffer to put info in          *
 *            VOID **buffer   - the buffer pointer to load data into       *
 *            LONG *size      - the amount to load                         *
 *                                                                         *
 * OUTPUT:  BOOL true if more data to load, FALSE if done loading          *
 *                                                                         *
 * HISTORY:                                                                *
 *   07/17/1995 PWG : Created.                                             *
 *=========================================================================*/
bool DSAudio::File_Callback(short id, short *odd, void **buffer, int *size)
{
	SampleTrackerType       *st;            // Pointer to sample playback control struct.
	void                    *ptr;           // Pointer to working portion of file buffer.

	if (id != -1) {

		_LOCK_SECONDARY_MUTEX(id);

		st = &Audio.SampleTracker[id];
	 	ptr = st->FileBuffer;
	 	if (st->Active == true && ptr) {

	 	  	/*
	 	  	**	Move the next pending block into the primary
	 	  	**	position.  Do this only if the queue pointer is
	 	  	**	null.
	 	  	*/

			if (!*buffer && st->FilePending > 0) {
				unsigned int const odd_idx = static_cast<unsigned int>(*odd) % static_cast<unsigned int>(STREAM_BUFFER_COUNT);
				*buffer = Audio_Add_Long_To_Pointer(ptr, static_cast<int>(odd_idx) * (int)Audio.StreamBufferSize);
				st->FilePending--;
				*odd = static_cast<short>((odd_idx + 1u) % static_cast<unsigned int>(STREAM_BUFFER_COUNT));
				if (!st->FilePending) {
					*size = st->FilePendingSize;
				} else {
					*size = Audio.StreamBufferSize;
				}
			}

	 	  	/*
	 	  	**	If the file handle is still valid, then read in the next
	 	  	**	block and add it to the next pending slot available.
	 	  	*/
	 	  	if (st->FilePending <
	 	  		(true/*Audio.StreamLowImpact*/ ? (STREAM_BUFFER_COUNT>>1) : ((STREAM_BUFFER_COUNT-3))) && (st->FileHandle != NULL || Audio.StreamDecoders[id] != nullptr)) {


	 	  		int num_empty_buffers;

#ifdef SIMPLE_FILLING
				num_empty_buffers = (STREAM_BUFFER_COUNT-2) - st->FilePending;
#else

				//
				// num_empty_buffers will be from 1 to STREAM_BUFFER_COUNT
				//
				if (StreamLowImpact) {
					num_empty_buffers = std::min((STREAM_BUFFER_COUNT >> 1)+STREAM_CUSHION_BLOCKS, (STREAM_BUFFER_COUNT - 2) - st->FilePending);
				}
				else {
					num_empty_buffers = (STREAM_BUFFER_COUNT - 2) - st->FilePending;
				}
#endif

				while (num_empty_buffers && (st->FileHandle != NULL || Audio.StreamDecoders[id] != nullptr)) {
					unsigned int const tofill = (static_cast<unsigned int>(*odd) + static_cast<unsigned int>(st->FilePending)) % static_cast<unsigned int>(STREAM_BUFFER_COUNT);
					ptr = Audio_Add_Long_To_Pointer(st->FileBuffer, static_cast<int>(tofill) * (int)Audio.StreamBufferSize);
					int psize = 0;
					bool reached_eof = false;

					if (Audio.StreamDecoders[id] != nullptr) {
						psize = Decode_Ma_Bytes(Audio.StreamDecoders[id], ptr, Audio.StreamBufferSize);
						reached_eof = (psize != Audio.StreamBufferSize || Audio.StreamDecoders[id]->Eof);
					} else if (st->FileHandle != NULL) {
						int req = (st->WavBytesRemaining >= 0) ? std::min<int>(Audio.StreamBufferSize, st->WavBytesRemaining) : Audio.StreamBufferSize;
						psize = (req > 0) ? st->FileHandle->Read(ptr, req) : 0;
						if (psize < 0) psize = 0;
						if (st->WavBytesRemaining >= 0 && psize > 0) {
							st->WavBytesRemaining -= psize;
						}
						reached_eof = (psize != Audio.StreamBufferSize || st->WavBytesRemaining == 0);
					}

					/*
					**	If less than the requested amount of data was read, this
					**	indicates that the source file is exhausted.  Flag the source
					**	file as closed so that no further reading is attempted.
					*/
					if (reached_eof) {
						Audio.Close_Stream_Decoder(id);
						if (st->FileHandle != NULL) {
							st->FileHandle->Close();
							delete st->FileHandle;
							st->FileHandle = NULL;
						}
					}

					/*
					**	If any real data went into the pending buffer, then flag
					**	that this buffer is valid.
					*/
					if (psize) {
						st->FilePendingSize = psize;
						st->FilePending++;
					}
					num_empty_buffers--;
				}

				/*
				**	After filling all pending buffers, check to see if the queue buffer
				**	is empty.  If so, then assign the first available pending buffer to the
				**	queue.
				*/
				if (!st->QueueBuffer && st->FilePending > 0) {
					unsigned int const odd_idx = static_cast<unsigned int>(st->Odd) % static_cast<unsigned int>(STREAM_BUFFER_COUNT);
					st->QueueBuffer = Audio_Add_Long_To_Pointer(st->FileBuffer, static_cast<int>(odd_idx) * (int)Audio.StreamBufferSize);
					st->FilePending--;
					st->Odd = static_cast<short>((odd_idx + 1u) % static_cast<unsigned int>(STREAM_BUFFER_COUNT));
					if (!st->FilePending) {
						st->QueueSize = st->FilePendingSize;
					} else {
						st->QueueSize = Audio.StreamBufferSize;
					}
				}
			}

			/*
			**	If there are no more buffers that the callback routine
			**	can slot into the primary position, then signal that
			**	no furthur callbacks are needed.
			*/
			if (st->FilePending > 0) {
				//LeaveCriticalSection(&GlobalAudioCriticalSection);
				_UNLOCK_SECONDARY_MUTEX(id);
				return(TRUE);
			}
		}
		//LeaveCriticalSection(&GlobalAudioCriticalSection);
		_UNLOCK_SECONDARY_MUTEX(id);

	}
  return(FALSE);
}


/***********************************************************************************************
 * Print_Sound_Error -- show error messages from failed sound initialisation                   *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    error text                                                                        *
 *           handle to window                                                                  *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    2/7/96 10:17AM ST : Created                                                              *
 *=============================================================================================*/

void DSAudio::Print_Sound_Error(char const *sound_error, HWND window)
{
	char buf[512];
	sprintf(buf, "%s\n\n%s", sound_error, Fetch_String(TXT_DSOUND_PROCEED));
	MessageBox(window, buf, Fetch_String(TXT_SHORT_TITLE), MB_ICONEXCLAMATION|MB_OK);
}


/***********************************************************************************************
 * Set_Primary_Buffer_Format -- set the format of the primary sound buffer                     *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   TRUE if successfully set                                                          *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    12/22/95 4:06PM ST : Created                                                             *
 *=============================================================================================*/

bool DSAudio::Set_Primary_Buffer_Format(void)
{
	return(AudioInitialized && !AudioDone);
}


void DSAudio::Restore_Sound_Buffers(void)
{
	AudioEngine::Update();
}


/// <summary>
/// Sets the master sound volume.
/// This routine sets the volume that every sample is mixed against and brings the samples
/// already playing into line with it. The options screen calls this routine when the player
/// drags the sound volume slider.
/// </summary>
/// <param name="volume">The master volume to use, in the range 0 to 255.</param>
void DSAudio::Set_Volume_All(int volume)
{
	SoundVolume = std::clamp(volume, 0, 255);
	Duck.Set(static_cast<int>(SoundVolume));

	for (int index = 0; index < MAX_SFX; index++) {
		if (Sample_Status(index)) {
			LOCK_SECONDARY_MUTEX(index);
			SampleTrackerType &st = SampleTracker[index];
			if (!st.Loading && st.PlayBuffer != NULL) {
				AudioEngine::Stream_Set_Volume(st.PlayBuffer, Internal_To_Linear_Gain(st.Volume, Master_Of(st)));
			}
			UNLOCK_SECONDARY_MUTEX(index);
		}
	}
}


/// <summary>
/// Adjusts the master sound volume by a percentage.
/// This routine scales the master volume and brings every sample currently playing into line
/// with the new setting. It is used to duck the sound effects while a movie or a briefing is
/// speaking.
/// </summary>
/// <param name="percent">The percentage of the current master volume to scale to.</param>
/// <returns>Returns with the master volume that was in effect before the adjustment.</returns>
int DSAudio::Adjust_Volume_All(int percent)
{
	int volume = SoundVolume;
	SoundVolume = Duck.Duck(volume, percent);

	for (int index = 0; index < MAX_SFX; index++) {
		if (Sample_Status(index)) {
			LOCK_SECONDARY_MUTEX(index);
			SampleTrackerType &st = SampleTracker[index];
			if (!st.Loading && st.PlayBuffer != NULL) {
				AudioEngine::Stream_Set_Volume(st.PlayBuffer, Internal_To_Linear_Gain(st.Volume, Master_Of(st)));
			}
			UNLOCK_SECONDARY_MUTEX(index);
		}
	}
	return(volume);
}


/// <summary>
/// Sets the volume of the sample playing on the handle specified.
/// The volume given is remembered as the sample's own volume, so it survives any later
/// change to the master sound volume.
/// </summary>
/// <param name="volume">The volume to play at, in the range 0 to 255.</param>
void DSAudio::Set_Handle_Volume(int handle, int volume)
{
	if (Sample_Status(handle)) {

		LOCK_SECONDARY_MUTEX(handle);

		volume = std::clamp(volume, 0, 255);
		SampleTrackerType &st = SampleTracker[handle];
		st.StartVolume = volume;

		if (st.Increaser > 0) {
			st.TargetVolume = volume << 7;
			if (st.Volume > st.TargetVolume) {
				st.Volume = st.TargetVolume;
				st.Increaser = 0;
			}
		} else {
			st.Volume = volume << 7;
		}

		if (!st.Loading && st.PlayBuffer != NULL) {
			AudioEngine::Stream_Set_Volume(st.PlayBuffer, Internal_To_Linear_Gain(st.Volume, Master_Of(st)));
		}

		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


/// <summary>
/// Sets the volume of a sample that is playing.
/// This routine is a convenience for callers that hold the sample data rather than the
/// handle it was started on. A sample that is not playing is quietly ignored.
/// </summary>
/// <param name="volume">The volume to play at, in the range 0 to 255.</param>
void DSAudio::Set_Sample_Volume(void const *sample, int volume)
{
	int handle = Get_Playing_Sample_Handle(sample);
	if (handle != -1) {
		Set_Handle_Volume(handle, volume);
	}
}


/// <summary>
/// Adjusts the volume of a playing sample.
/// This routine scales the volume the sample is currently playing at rather than setting it
/// outright, so successive adjustments compound. Restore_Sample_Handle_Volume undoes them.
/// </summary>
/// <param name="percent">The percentage of the current volume to scale to.</param>
void DSAudio::Adjust_Sample_Handle_Volume(int handle, int percent)
{
	if (Sample_Status(handle)) {
		LOCK_SECONDARY_MUTEX(handle);
		SampleTrackerType &st = SampleTracker[handle];
		st.Volume = std::clamp((percent * st.Volume) / 100, 0, 255 << 7);
		if (!st.Loading && st.PlayBuffer != NULL) {
			AudioEngine::Stream_Set_Volume(st.PlayBuffer, Internal_To_Linear_Gain(st.Volume, Master_Of(st)));
		}
		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


/// <summary>
/// Restores a playing sample to its original volume.
/// Use this routine to undo the effect of an earlier volume adjustment. The volume the
/// sample was started with is put back into effect.
/// </summary>
void DSAudio::Restore_Sample_Handle_Volume(int handle)
{
	if (Sample_Status(handle)) {
		LOCK_SECONDARY_MUTEX(handle);
		SampleTrackerType &st = SampleTracker[handle];
		int vol = std::clamp(st.StartVolume, 0, 255);
		st.Volume = vol << 7;
		if (!st.Loading && st.PlayBuffer != NULL) {
			AudioEngine::Stream_Set_Volume(st.PlayBuffer, Internal_To_Linear_Gain(st.Volume, Master_Of(st)));
		}
		UNLOCK_SECONDARY_MUTEX(handle);
	}
}


/***********************************************************************************************
 * Fade_Sample -- Start a sample fading                                                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Sample handle                                                                     *
 *           fade rate                                                                         *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    11/2/95 4:21PM ST : Added function header                                                *
 *=============================================================================================*/

void DSAudio::Fade_Sample(int handle, int ticks)
{
	if ((unsigned)handle >= MAX_SFX) return;

	_LOCK_SECONDARY_MUTEX(handle);

	if (Sample_Status(handle) == true || SampleTracker[handle].IsScore || SampleTracker[handle].FileHandle != NULL) {
		SampleTrackerType *st = &SampleTracker[handle];
		st->Increaser = 0;
		st->TargetVolume = 0;
		if (ticks <= 0 || (st->Loading && st->Volume <= 0)) {
			Stop_Sample(handle);
		} else {
			int maint_ticks = std::max(1, (ticks * MAINTENANCE_RATE) / 60);
			st->Reducer = (int)((st->Volume / maint_ticks) + 1);
		}
	}
	UNLOCK_SECONDARY_MUTEX(handle);
}


/// <summary>
/// Smoothly ramps a playing or loading sample up to target_volume over ticks (60 Hz units).
/// </summary>
void DSAudio::Fade_In_Sample(int handle, int target_volume, int ticks)
{
	if ((unsigned)handle >= MAX_SFX) return;

	_LOCK_SECONDARY_MUTEX(handle);

	if (Sample_Status(handle) == true || SampleTracker[handle].IsScore || SampleTracker[handle].FileHandle != NULL) {
		SampleTrackerType *st = &SampleTracker[handle];
		target_volume = std::clamp(target_volume, 0, 255);
		st->StartVolume = target_volume;
		st->Reducer = 0;
		int target_internal = target_volume << 7;

		if (ticks <= 0 || st->Volume >= target_internal) {
			st->Volume = target_internal;
			st->TargetVolume = target_internal;
			st->Increaser = 0;
			if (!st->Loading && st->PlayBuffer != NULL) {
				AudioEngine::Stream_Set_Volume(st->PlayBuffer, Internal_To_Linear_Gain(st->Volume, Master_Of(*st)));
			}
		} else {
			int maint_ticks = std::max(1, (ticks * MAINTENANCE_RATE) / 60);
			st->TargetVolume = target_internal;
			st->Increaser = std::max(1, (target_internal - st->Volume) / maint_ticks);
		}
	}

	UNLOCK_SECONDARY_MUTEX(handle);
}


/// <summary>
/// Queries whether a sample handle is currently executing a fade-out ramp.
/// </summary>
bool DSAudio::Is_Handle_Fading_Out(int handle)
{
	if ((unsigned)handle >= MAX_SFX) return(false);
	return(Sample_Status(handle) && SampleTracker[handle].Reducer > 0);
}


/// <summary>
/// Reports a sample that is fading in: the volume (0-255) it has reached and the ticks (1/60 s)
/// of the fade still to run. False when it is not fading in.
/// </summary>
bool DSAudio::Fade_In_Remaining(int handle, int & level, int & ticks)
{
	if ((unsigned)handle >= MAX_SFX || !Sample_Status(handle)) return(false);
	LOCK_SECONDARY_MUTEX(handle);
	SampleTrackerType const & st = SampleTracker[handle];
	bool const fading = st.Increaser > 0 && st.TargetVolume > st.Volume;
	if (fading) {
		int const steps = (st.TargetVolume - st.Volume + st.Increaser - 1) / st.Increaser;
		level = st.Volume >> 7;
		ticks = std::max(1, (steps * 60) / MAINTENANCE_RATE);
	}
	UNLOCK_SECONDARY_MUTEX(handle);
	return(fading);
}


/// <summary>
/// Fetches the handle that a sample is playing on.
/// This routine is used by the volume routines to find the sample tracker that a piece of
/// raw sample data is being played through.
/// </summary>
/// <param name="sample">Pointer to the sample data to search for.</param>
/// <returns>Returns with the handle the sample is playing on, or -1 if it is not playing.</returns>
int DSAudio::Get_Playing_Sample_Handle(void const *sample)
{
	if (sample == NULL) {
		return(-1);
	}

	for (int index = 0; index < MAX_SFX; index++) {
		if (SampleTracker[index].Original == sample && Sample_Status(index) ) {
			return(index);
		}
	}

	return(-1);
}


/***********************************************************************************************
 * Start_Primary_Sound_Buffer -- start the primary sound buffer playing                        *
 *                                                                                             *
 *                                                                                             *
 *                                                                                             *
 * INPUT:    Nothing                                                                           *
 *                                                                                             *
 * OUTPUT:   Nothing                                                                           *
 *                                                                                             *
 * WARNINGS: None                                                                              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *    2/1/96 12:28PM ST : Created                                                              *
 *=============================================================================================*/
bool DSAudio::Start_Primary_Sound_Buffer(bool forced)
{
	(void)forced;
	if (AudioInitialized && !AudioDone && AudioEngine::Is_Initialized() && (GameInFocus || Audio_Kept_Unfocused())) {
		AudioEngine::Suspend(false);
		return(TRUE);
	}
	return(FALSE);
}


void DSAudio::Stop_Primary_Sound_Buffer(void)
{
	LOCK_GLOBAL_MUTEX();
	for (int index = 0; index < MAX_SFX; index++) {
		Stop_Sample(index);
	}
	AudioEngine::Suspend(true);
	UNLOCK_GLOBAL_MUTEX();
}


/***************************************************************************
 * SIMPLE_COPY -- Copyies 1 or 2 source chuncks to a dest                  *
 *                                                                         *
 * INPUT:                                                                  *
 *                                                                         *
 * OUTPUT:                                                                 *
 *                                                                         *
 * WARNINGS:                                                               *
 *                                                                         *
 * HISTORY:                                                                *
 *   06/23/1995 PWG : Created.                                             *
 *=========================================================================*/
int DSAudio::Simple_Copy(void ** source, int * ssize, void ** alternate, int * altsize, void **dest, int size)
{


	int	out = 0;		// Number of bytes copied to the destination.

	/*
	**	It could happen that entering this routine, the source buffer
	**	has been exhausted, but the alternate buffer is still valid.
	**	Move the alternate into the primary position before proceeding.
	*/
	if (!(*ssize)) {
		*source = *alternate;
		*ssize = *altsize;
		*alternate = NULL;
		*altsize = 0;
	}

	if (*source && *ssize > 0) {
		int	s;				// Scratch length var.

		/*
		**	Copy as much as possible from the primary source, but no
		**	more than the primary source has to offer.
		*/
		s = size;
		if (*ssize < s) s = *ssize;
		memmove(*dest, *source, s);//Mem_Copy(*source, *dest, s);
		*source = Audio_Add_Long_To_Pointer(*source, s);
		*ssize -= s;
		*dest = Audio_Add_Long_To_Pointer(*dest, s);
		size -= s;
		out += s;

		/*
		**	If the primary source was insufficient to fill the request, then
		**	move the alternate into the primary position and try again.
		*/
		if (size > 0) {
			*source = *alternate;
			*ssize = *altsize;
			*alternate = 0;
			*altsize = 0;
			out += Simple_Copy(source, ssize, alternate, altsize, dest, size);
		}
	}

	return(out);
}


/***********************************************************************************************
 * Sample_Copy -- Copies sound data from source format to raw format.                          *
 *                                                                                             *
 *    This routine is used to copy the sound data (possibly compressed) to the destination     *
 *    buffer in raw format.                                                                    *
 *                                                                                             *
 * INPUT:   source   -- Pointer to the source data (possibly compressed).                      *
 *                                                                                             *
 *          dest     -- Pointer to the destination buffer.                                     *
 *                                                                                             *
 *          size     -- The size of the destination buffer.                                    *
 *                                                                                             *
 * OUTPUT:  Returns with the number of bytes placed into the output buffer.  This is usually   *
 *          the number of bytes requested except in the case when the source is exhausted.     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/03/1994 JLB : Created.                                                                 *
 *   09/04/1994 JLB : Revamped entirely.                                                       *
 *=============================================================================================*/
int DSAudio::Sample_Copy(SampleTrackerType *st, void ** source, int * ssize, void ** alternate, int * altsize, void * dest, int size, SCompressType scomp)
{

	int	s;
	int	datasize = 0;		// Output bytes.
	char	staging[LARGEST_SONARC_BLOCK + 50];

	if (scomp == SCOMP_NONE || scomp != SCOMP_SOS) {
		datasize = Simple_Copy(source, ssize, alternate, altsize, &dest, size);
	} else

	switch (scomp) {

//		default:

//		case SCOMP_NONE:
//			datasize = Simple_Copy(source, ssize, alternate, altsize, &dest, size);
//			break;

//		case SCOMP_WESTWOOD:
		case SCOMP_SOS:
			while (size > 0) {

				/*
				**	The block spans two buffers.  It must be copied down to
				**	a staging area before it can be decompressed.
				*/
				{
					int magic;
					unsigned short fsize;
					unsigned short dsize;
					void *fptr;
					void *dptr;
					void *mptr;

					fptr = &fsize;
					dptr = &dsize;
					mptr = &magic;

					s = Simple_Copy(source, ssize, alternate, altsize, &fptr, sizeof(fsize));
					if (s < sizeof(fsize)) {
						return(datasize);
					}
					s = Simple_Copy(source, ssize, alternate, altsize, &dptr, sizeof(dsize));
					if (s < sizeof(dsize) || size < dsize) {
						return(datasize);
					}

					s = Simple_Copy(source, ssize, alternate, altsize, &mptr, sizeof(magic));
					if (s < sizeof(magic) || magic != MagicNumber) {
						return(datasize);
					}

					/*
					**	If the frame and uncompressed data size are identical, then this
					**	indicates that the frame is not compressed.  Just copy it directly
					**	to the destination buffer in this case.
					*/
					if (fsize == dsize) {
						s = Simple_Copy(source, ssize, alternate, altsize, &dest, fsize);
						if (s < dsize) {
							return(datasize);
						}
					} else {

						/*
						**	The frame was compressed, so copy it to the staging buffer, and then
						**	uncompress it into the final destination buffer.
						*/
						// The decoder reads a quarter of dsize for 16 bit and half of it for 8 bit.
						if (fsize > sizeof(staging) || dsize > sizeof(staging) * (st->sosinfo.BitSize / 4)) {
							return(datasize);
						}
						fptr = staging;
						s = Simple_Copy(source, ssize, alternate, altsize, &fptr, fsize);
						if (s < fsize) {
							return(datasize);
						}
						// A frame whose size is not a multiple of four decodes one sample past its data.
						memset(staging + fsize, 0, std::min<size_t>(8, sizeof(staging) - fsize));
						st->sosinfo.Source = staging;
						st->sosinfo.Dest   = (char *)dest;
						if (st->sosinfo.BitSize==16 && st->sosinfo.ChannelCount==1){
							sosCODECDecompressData(&st->sosinfo, dsize);
						} else {
							General_sosCODECDecompressData(&st->sosinfo, dsize);
						}
						dest = Audio_Add_Long_To_Pointer(dest, dsize);
					}
					datasize += dsize;
					size -= dsize;
				}
			}

			break;
	}
	return(datasize);
}


/*
**	The thread of Audio_Keeper. It comes after the lock it takes, so that it has ended before that goes.
*/
static struct KeeperStruct {
	std::thread Thread;

	~KeeperStruct() { End_Keeper(); }
} _Keeper;

DSAudio Audio;


void Audio_Keep_Unfocused(bool keep)
{
	_KeepUnfocused = keep;
}


bool Audio_Kept_Unfocused(void)
{
	return(_KeepUnfocused);
}


static void Audio_Keeper(std::shared_ptr<ServiceGate> service)
{
	_KeeperThreadId = GetCurrentThreadId();
	CpuTopo::Set_Thread_Name(L"Audio_Keeper");
	PerfMon::Name_Current_Thread(L"OpenTS Audio");
	while (!service->Ending) {
		{
			std::unique_lock<std::mutex> wlock(service->WakeMutex);
			service->WakeCv.wait_for(wlock, std::chrono::milliseconds(25), [&service] {
				return(service->Ending.load(std::memory_order_acquire) || service->WakePending);
			});
			service->WakePending = false;
		}
		if (service->Ending) break;
		if (Audio_Available() && (GameInFocus || _KeepUnfocused)) {
			_KeeperAsyncPass = true;
			Audio.Sound_Callback();
			_KeeperAsyncPass = false;
		}
		// The announcer duck's speech envelopes are built here, off the game thread.
		Speech_Envelope_Jobs_Service();
		std::lock_guard<std::mutex> lock(service->Lock);
		if (service->Ending) break;
		if (!Audio_Available() || !(GameInFocus || _KeepUnfocused)) continue;
		if (GetTickCount() - _LastService < 60) continue;
		Audio.Sound_Callback();
		_LastService = GetTickCount();
	}
	_KeeperThreadId = 0;
}


static void Ensure_Keeper_Started_Locked(void)
{
	if (!_Keeper.Thread.joinable()) {
		_Service->Ending = false;
		_Keeper.Thread = std::thread(Audio_Keeper, _Service);
	}
}


static void Ensure_Keeper_Running_And_Wake(void)
{
	{
		std::lock_guard<std::mutex> lock(_Service->Lock);
		Ensure_Keeper_Started_Locked();
	}
	{
		std::lock_guard<std::mutex> wlock(_Service->WakeMutex);
		_Service->WakePending = true;
	}
	_Service->WakeCv.notify_all();
}


/// <summary>
/// Ends the thread that feeds the sound streams and waits for it, so that nothing it reads is taken away under it. The wait
/// is not without limit: a program that has to close must not hang on a line being decoded.
/// </summary>
static void End_Keeper(void)
{
	enum { LONGEST_WAIT = 3000 };		// Milliseconds.
	_Service->Ending = true;
	{
		std::lock_guard<std::mutex> wlock(_Service->WakeMutex);
		_Service->WakePending = true;
	}
	_Service->WakeCv.notify_all();
	if (!_Keeper.Thread.joinable()) {
		return;
	}
	if (_Keeper.Thread.get_id() != std::this_thread::get_id() && WaitForSingleObject(_Keeper.Thread.native_handle(), LONGEST_WAIT) == WAIT_OBJECT_0) {
		_Keeper.Thread.join();
	} else {
		bool const self = _Keeper.Thread.get_id() == std::this_thread::get_id();
		_Keeper.Thread.detach();
		if (!self) {
			std::lock_guard<std::mutex> drain(_Service->Lock);
		}
	}
}


void Audio_Service_Streams(void)
{
	AudioEngine::Update();
	if (!Audio_Available()) return;
	std::lock_guard<std::mutex> lock(_Service->Lock);
	Ensure_Keeper_Started_Locked();
	Audio.Sound_Callback();
	_LastService = GetTickCount();
}


/// <summary>
/// Puts the master sound volume back to what it was before the outermost duck. A movie or
/// briefing that is cut short when a match ends never restores its own duck, so the match
/// teardown calls this.
/// </summary>
void DSAudio::Release_Volume_Duck(void)
{
	Set_Volume_All(Duck.Release(static_cast<int>(SoundVolume)));
	Set_Announcer_Duck(1.0f, 1.0f, 1.0f);
}


/// <summary>
/// The master volume a sample is mixed against: the master sound volume less the announcer duck
/// for the kind of sound it is. Announcements themselves are not ducked.
/// </summary>
float DSAudio::Master_Of(SampleTrackerType const & st) const
{
	int const id = int(&st - SampleTracker);
	float duck = DuckEffects.load();
	if ((st.Original != NULL && st.Original == SpeechBuffer[0]) || (id >= 0 && id < MAX_SFX && _Announcement[id])) {
		duck = 1.0f;
	} else if (st.IsScore != 0) {
		duck = DuckMusic.load();
	} else if (id >= 0 && id < MAX_SFX && _RadioVoice[id]) {
		duck = DuckVoice.load();
	}
	return((float)SoundVolume * duck);
}


void DSAudio::Set_Announcer_Duck(float music, float effects, float voice)
{
	music = std::clamp(music, 0.0f, 1.0f);
	effects = std::clamp(effects, 0.0f, 1.0f);
	voice = std::clamp(voice, 0.0f, 1.0f);
	if (std::fabs(music - DuckMusic.load()) < 0.004f && std::fabs(effects - DuckEffects.load()) < 0.004f && std::fabs(voice - DuckVoice.load()) < 0.004f
			&& !(music == 1.0f && DuckMusic.load() != 1.0f) && !(effects == 1.0f && DuckEffects.load() != 1.0f) && !(voice == 1.0f && DuckVoice.load() != 1.0f)) {
		return;
	}
	DuckMusic = music;
	DuckEffects = effects;
	DuckVoice = voice;

	for (int index = 0; index < MAX_SFX; index++) {
		if (Sample_Status(index)) {
			LOCK_SECONDARY_MUTEX(index);
			SampleTrackerType &st = SampleTracker[index];
			if (!st.Loading && st.PlayBuffer != NULL) {
				AudioEngine::Stream_Set_Volume(st.PlayBuffer, Internal_To_Linear_Gain(st.Volume, Master_Of(st)));
			}
			UNLOCK_SECONDARY_MUTEX(index);
		}
	}
}


/// <summary>
/// Marks the sample playing on a handle as an announcement, which the announcer duck leaves alone.
/// The mark ends with the sample.
/// </summary>
void DSAudio::Mark_Announcement(int handle)
{
	if ((unsigned)handle < (unsigned)MAX_SFX) _Announcement[handle] = true;
}
