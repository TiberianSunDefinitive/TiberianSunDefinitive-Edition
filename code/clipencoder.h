/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Standalone Windows Media Foundation MP4 clip encoder (NV12 -> H.264 yuv420p,
// 48 kHz stereo PCM -> AAC-LC, faststart moov-before-mdat, atomic .mp4.part rename).
// Hardware MFT first with automatic software fallback; fails cleanly when Media Foundation
// is unavailable (e.g. Windows N without Media Feature Pack).

#pragma once

#include "clippacing.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

struct ClipEncoderConfig
{
	std::string OutputPath;
	std::string ClipsDir;
	int Width = 1920;
	int Height = 1080;
	int Fps = 30;
	int VideoBitrate = 10000000;
	bool IncludeAudio = true;
	int AudioSampleRate = 48000;
	int AudioChannels = 2;
	int AudioBitrate = 160000;
	bool PreferHardware = true;
	std::uint64_t MinFreeDiskBytes = ClipPacing::MIN_FREE_DISK_BYTES;
	int MaxDurationSec = ClipPacing::DEFAULT_MAX_DURATION_SEC;
};

struct ClipEncoderStats
{
	std::uint64_t VideoFramesWritten = 0;
	std::uint64_t AudioFramesWritten = 0;
	bool UsedHardwareEncoder = false;
	bool FinalizedOk = false;
	bool LowDiskTriggered = false;
	std::string FailureReason;
};

// Probes Media Foundation for a hardware H.264 encoder MFT (cached; returns false on SW-only or Windows N).
bool ClipEncoder_Probe_Hardware_H264(void);

// Checks free space on the volume containing dir_or_file.
bool ClipEncoder_Check_Disk_Space(char const * dir_or_file, std::uint64_t min_free_bytes, std::uint64_t * out_free_bytes = nullptr);

// Startup cleanup: removes ONLY leftover .mp4.part files in clips_dir recorded by this tool itself.
int ClipEncoder_Cleanup_Orphaned_Parts(char const * clips_dir);

// Records or clears a tool-owned .mp4.part basename in Clips\.opents_active_part for crash cleanup.
void ClipEncoder_Track_Active_Part(char const * clips_dir, char const * part_basename, bool add);

// Rewrites an MP4 file in-place via a sibling temp file if moov lies after mdat, guaranteeing faststart.
bool ClipEncoder_Ensure_Faststart_File(char const * path);

class ClipEncoder
{
	public:
		ClipEncoder(void);
		~ClipEncoder(void);

		ClipEncoder(ClipEncoder const &) = delete;
		ClipEncoder & operator=(ClipEncoder const &) = delete;

		bool Open(ClipEncoderConfig const & config, std::string * out_error = nullptr);
		bool Write_Video_Nv12(std::uint8_t const * nv12_data, std::size_t nv12_bytes, std::int64_t pts_hns, std::int64_t duration_hns);
		bool Write_Audio_Pcm_S16(std::int16_t const * pcm_data, std::size_t frame_count, std::int64_t pts_hns);
		bool Write_Audio_Float32(float const * interleaved, std::size_t frame_count, std::int64_t pts_hns);
		bool Finalize(std::string * out_error = nullptr);
		void Abort(void);

		bool Is_Open(void) const;
		bool Is_Low_Disk(void) const;
		ClipEncoderStats Get_Stats(void) const;

	private:
		struct Impl;
		std::unique_ptr<Impl> Data;
};
