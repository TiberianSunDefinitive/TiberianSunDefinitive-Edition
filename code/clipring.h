/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Optional rolling instant-replay clip buffer (Shift+F10, OFF by default).
// Stores compressed H.264 + AAC packets in a RAM ring with IDR-keyframe alignment,
// duration pruning (15/30/60 s), and a strict 128 MB hard memory cap.
// On save, remuxes the selected window into a faststart MP4 via IMFSinkWriter
// stream pass-through with zero re-encoding.

#pragma once

#include "clippacing.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace ClipRing {

inline constexpr std::size_t MAX_RING_RAM_BYTES = 128u * 1024u * 1024u;
inline constexpr int BUFFER_OPTION_COUNT = 4;

inline int Sanitize_Buffer_Seconds(int seconds)
{
	if (seconds == 15 || seconds == 30 || seconds == 60) {
		return(seconds);
	}
	return(0);
}

inline int Buffer_Seconds_To_Index(int seconds)
{
	switch (Sanitize_Buffer_Seconds(seconds)) {
		case 15: return(1);
		case 30: return(2);
		case 60: return(3);
		default: return(0);
	}
}

inline int Buffer_Index_To_Seconds(int index)
{
	static int const table[BUFFER_OPTION_COUNT] = {0, 15, 30, 60};
	int const clamped = ((index % BUFFER_OPTION_COUNT) + BUFFER_OPTION_COUNT) % BUFFER_OPTION_COUNT;
	return(table[clamped]);
}

inline char const * Buffer_Seconds_Label(int seconds)
{
	switch (Sanitize_Buffer_Seconds(seconds)) {
		case 15: return("15 s");
		case 30: return("30 s");
		case 60: return("60 s");
		default: return("Off");
	}
}

struct EncodedVideoPacket
{
	std::vector<std::uint8_t> Data;
	std::int64_t PtsHns = 0;
	std::int64_t DurHns = 0;
	bool IsKeyframe = false;
};

struct EncodedAudioPacket
{
	std::vector<std::uint8_t> Data;
	std::int64_t PtsHns = 0;
	std::int64_t DurHns = 0;
};

struct VideoStreamFormat
{
	int Width = 1920;
	int Height = 1080;
	int Fps = 30;
	int VideoBitrate = 10000000;
	std::vector<std::uint8_t> SequenceHeader;	// Annex-B SPS+PPS for MF_MT_MPEG_SEQUENCE_HEADER
};

struct AudioStreamFormat
{
	bool Present = false;
	int SampleRate = 48000;
	int Channels = 2;
	int Bitrate = 160000;
	std::vector<std::uint8_t> UserData;			// MF_MT_USER_DATA (HEAACWAVEINFO + AudioSpecificConfig)
};

struct RingSnapshot
{
	VideoStreamFormat VideoFormat;
	AudioStreamFormat AudioFormat;
	std::vector<EncodedVideoPacket> Video;
	std::vector<EncodedAudioPacket> Audio;
};

// Scans an Annex-B H.264 access unit for IDR slice (NAL type 5) and optional SPS(7)/PPS(8) headers.
struct AnnexBScanResult
{
	bool HasIdr = false;
	std::vector<std::uint8_t> SpsPps;
};

inline AnnexBScanResult Scan_H264_AnnexB(std::uint8_t const * data, std::size_t size)
{
	AnnexBScanResult res;
	if (data == nullptr || size < 4) {
		return(res);
	}

	auto find_start_code = [&](std::size_t from, std::size_t & code_pos, std::size_t & code_len) -> bool {
		for (std::size_t i = from; i + 3 <= size; ++i) {
			if (data[i] == 0 && data[i + 1] == 0) {
				if (data[i + 2] == 1) {
					code_pos = i;
					code_len = 3;
					return(true);
				}
				if (i + 3 < size && data[i + 2] == 0 && data[i + 3] == 1) {
					code_pos = i;
					code_len = 4;
					return(true);
				}
			}
		}
		return(false);
	};

	std::size_t pos = 0;
	std::size_t sc_pos = 0;
	std::size_t sc_len = 0;
	std::vector<std::uint8_t> sps;
	std::vector<std::uint8_t> pps;

	if (!find_start_code(0, sc_pos, sc_len)) {
		return(res);
	}
	while (true) {
		std::size_t const nal_start = sc_pos + sc_len;
		std::size_t next_pos = size;
		std::size_t next_len = 0;
		bool const has_next = (nal_start < size) && find_start_code(nal_start, next_pos, next_len);
		std::size_t const nal_end = has_next ? next_pos : size;
		if (nal_start < nal_end) {
			std::uint8_t const nal_type = static_cast<std::uint8_t>(data[nal_start] & 0x1Fu);
			if (nal_type == 5) {
				res.HasIdr = true;
			} else if (nal_type == 7 && sps.empty()) {
				sps.assign(data + nal_start, data + nal_end);
			} else if (nal_type == 8 && pps.empty()) {
				pps.assign(data + nal_start, data + nal_end);
			}
		}
		if (!has_next) {
			break;
		}
		sc_pos = next_pos;
		sc_len = next_len;
		pos = nal_start;
		(void)pos;
	}

	if (!sps.empty() && !pps.empty()) {
		static std::uint8_t const sc4[4] = {0, 0, 0, 1};
		res.SpsPps.reserve(8 + sps.size() + pps.size());
		res.SpsPps.insert(res.SpsPps.end(), sc4, sc4 + 4);
		res.SpsPps.insert(res.SpsPps.end(), sps.begin(), sps.end());
		res.SpsPps.insert(res.SpsPps.end(), sc4, sc4 + 4);
		res.SpsPps.insert(res.SpsPps.end(), pps.begin(), pps.end());
	}
	return(res);
}

// Pure compressed packet ring buffer with IDR-keyframe boundary preservation,
// duration pruning, and a hard RAM ceiling (128 MB default).
class PacketRing
{
	public:
		explicit PacketRing(int window_sec = 30, std::size_t max_bytes = MAX_RING_RAM_BYTES)
			: WindowSec(std::max(1, window_sec))
			, MaxBytes(max_bytes)
		{}

		void Configure(int window_sec, std::size_t max_bytes = MAX_RING_RAM_BYTES)
		{
			WindowSec = std::max(1, window_sec);
			MaxBytes = max_bytes;
			Prune();
		}

		void Set_Window_Seconds(int window_sec)
		{
			WindowSec = std::max(1, window_sec);
			Prune();
		}

		void Clear(void)
		{
			Video.clear();
			Audio.clear();
			TotalBytes = 0;
		}

		std::size_t Memory_Bytes(void) const { return(TotalBytes); }
		std::size_t Max_Memory_Bytes(void) const { return(MaxBytes); }
		std::size_t Video_Count(void) const { return(Video.size()); }
		std::size_t Audio_Count(void) const { return(Audio.size()); }
		int Window_Seconds(void) const { return(WindowSec); }

		bool Push_Video(EncodedVideoPacket pkt)
		{
			if (pkt.Data.empty() || pkt.Data.size() > MaxBytes) {
				return(false);
			}
			// Drop leading non-keyframes before the very first IDR arrives so the ring always begins on a clean IDR.
			if (Video.empty() && !pkt.IsKeyframe) {
				return(false);
			}
			TotalBytes += pkt.Data.size();
			Video.push_back(std::move(pkt));
			Prune();
			return(true);
		}

		bool Push_Audio(EncodedAudioPacket pkt)
		{
			if (pkt.Data.empty() || pkt.Data.size() > MaxBytes) {
				return(false);
			}
			TotalBytes += pkt.Data.size();
			Audio.push_back(std::move(pkt));
			Prune();
			return(true);
		}

		// Extracts the last `window_sec` seconds starting strictly on an IDR keyframe,
		// rebasing all video and audio PTS to start cleanly at 0.
		bool Snapshot(int window_sec, std::vector<EncodedVideoPacket> & out_video, std::vector<EncodedAudioPacket> & out_audio) const
		{
			out_video.clear();
			out_audio.clear();
			if (Video.empty()) {
				return(false);
			}

			int const clamped_sec = std::max(1, window_sec);
			std::int64_t const window_hns = static_cast<std::int64_t>(clamped_sec) * ClipPacing::HNS_PER_SECOND;
			std::int64_t const latest_pts = Video.back().PtsHns;
			std::int64_t const target_pts = latest_pts - window_hns;

			// Find the latest IDR keyframe at or before target_pts; if the buffer is shorter than
			// window_sec, fall back to the earliest IDR keyframe available.
			std::size_t chosen = Video.size();
			std::size_t first_idr = Video.size();
			for (std::size_t i = 0; i < Video.size(); ++i) {
				if (Video[i].IsKeyframe) {
					if (first_idr == Video.size()) {
						first_idr = i;
					}
					if (Video[i].PtsHns <= target_pts) {
						chosen = i;
					}
				}
			}
			if (chosen == Video.size()) {
				chosen = first_idr;
			}
			if (chosen == Video.size()) {
				return(false);
			}

			std::int64_t const base_pts = Video[chosen].PtsHns;
			out_video.reserve(Video.size() - chosen);
			std::int64_t prev_vpts = -1;
			for (std::size_t i = chosen; i < Video.size(); ++i) {
				EncodedVideoPacket copy = Video[i];
				copy.PtsHns = std::max<std::int64_t>(0, copy.PtsHns - base_pts);
				if (prev_vpts >= 0 && copy.PtsHns <= prev_vpts) {
					copy.PtsHns = prev_vpts + std::max<std::int64_t>(1, copy.DurHns);
				}
				prev_vpts = copy.PtsHns;
				out_video.push_back(std::move(copy));
			}

			std::int64_t prev_apts = -1;
			for (EncodedAudioPacket const & a : Audio) {
				if (a.PtsHns < base_pts) {
					continue;
				}
				EncodedAudioPacket copy = a;
				copy.PtsHns = std::max<std::int64_t>(0, copy.PtsHns - base_pts);
				if (prev_apts >= 0 && copy.PtsHns <= prev_apts) {
					copy.PtsHns = prev_apts + std::max<std::int64_t>(1, copy.DurHns);
				}
				prev_apts = copy.PtsHns;
				out_audio.push_back(std::move(copy));
			}
			return(!out_video.empty() && out_video[0].IsKeyframe);
		}

	private:
		std::size_t Find_Next_Keyframe(std::size_t start_after) const
		{
			for (std::size_t i = start_after; i < Video.size(); ++i) {
				if (Video[i].IsKeyframe) {
					return(i);
				}
			}
			return(Video.size());
		}

		void Drop_Video_Prefix(std::size_t count)
		{
			count = std::min(count, Video.size());
			for (std::size_t i = 0; i < count; ++i) {
				TotalBytes -= Video.front().Data.size();
				Video.pop_front();
			}
		}

		void Drop_Audio_Before(std::int64_t cutoff_pts)
		{
			while (!Audio.empty() && Audio.front().PtsHns < cutoff_pts) {
				TotalBytes -= Audio.front().Data.size();
				Audio.pop_front();
			}
		}

		void Prune(void)
		{
			// 1. Duration pruning on clean GOP (IDR keyframe) boundaries so the full window
			//    always remains backed by a leading keyframe.
			if (!Video.empty()) {
				std::int64_t const window_hns = static_cast<std::int64_t>(WindowSec) * ClipPacing::HNS_PER_SECOND;
				std::int64_t const keep_from = Video.back().PtsHns - window_hns;
				while (Video.size() > 1) {
					std::size_t const next_kf = Find_Next_Keyframe(1);
					if (next_kf >= Video.size()) {
						break;
					}
					if (Video[next_kf].PtsHns <= keep_from) {
						Drop_Video_Prefix(next_kf);
					} else {
						break;
					}
				}
				Drop_Audio_Before(Video.front().PtsHns);
			} else if (!Audio.empty()) {
				std::int64_t const window_hns = static_cast<std::int64_t>(WindowSec) * ClipPacing::HNS_PER_SECOND;
				std::int64_t const keep_from = Audio.back().PtsHns - window_hns;
				Drop_Audio_Before(keep_from);
			}

			// 2. Hard memory cap enforcement (128 MB default): drop whole oldest GOPs first,
			//    then oldest audio, then front video packets so TotalBytes NEVER exceeds MaxBytes.
			while (TotalBytes > MaxBytes) {
				if (Video.size() > 1) {
					std::size_t const next_kf = Find_Next_Keyframe(1);
					if (next_kf < Video.size()) {
						Drop_Video_Prefix(next_kf);
						if (!Video.empty()) {
							Drop_Audio_Before(Video.front().PtsHns);
						}
						continue;
					}
				}
				if (!Audio.empty()) {
					TotalBytes -= Audio.front().Data.size();
					Audio.pop_front();
					continue;
				}
				if (!Video.empty()) {
					Drop_Video_Prefix(1);
					// Advance to next keyframe if any remains so the front stays IDR-aligned when possible.
					std::size_t const next_kf = Find_Next_Keyframe(0);
					if (next_kf > 0 && next_kf < Video.size()) {
						Drop_Video_Prefix(next_kf);
					}
					continue;
				}
				break;
			}
		}

		int WindowSec = 30;
		std::size_t MaxBytes = MAX_RING_RAM_BYTES;
		std::size_t TotalBytes = 0;
		std::deque<EncodedVideoPacket> Video;
		std::deque<EncodedAudioPacket> Audio;
};

struct RingEncoderConfig
{
	int Width = 1920;
	int Height = 1080;
	int Fps = 30;
	int VideoBitrate = 10000000;
	bool IncludeAudio = true;
	int AudioSampleRate = 48000;
	int AudioChannels = 2;
	int AudioBitrate = 160000;
	bool PreferHardware = true;
	int WindowSeconds = 30;
	std::size_t MaxRamBytes = MAX_RING_RAM_BYTES;
};

struct RingRemuxConfig
{
	std::string OutputPath;
	std::string ClipsDir;
	std::uint64_t MinFreeDiskBytes = ClipPacing::MIN_FREE_DISK_BYTES;
};

// Media Foundation IMFTransform-based live H.264 + AAC packet encoder feeding a PacketRing.
class LiveRingEncoder
{
	public:
		LiveRingEncoder(void);
		~LiveRingEncoder(void);

		LiveRingEncoder(LiveRingEncoder const &) = delete;
		LiveRingEncoder & operator=(LiveRingEncoder const &) = delete;

		bool Open(RingEncoderConfig const & config, std::string * out_error = nullptr);
		void Close(void);

		bool Is_Open(void) const;
		bool Used_Hardware_Encoder(void) const;
		void Set_Window_Seconds(int seconds);

		bool Encode_Video_Nv12(std::uint8_t const * nv12_data, std::size_t nv12_bytes, std::int64_t pts_hns, std::int64_t duration_hns);
		bool Encode_Audio_Pcm_S16(std::int16_t const * pcm_data, std::size_t frame_count, std::int64_t pts_hns);
		bool Flush(void);

		bool Snapshot(int window_sec, RingSnapshot & out_snapshot) const;
		std::size_t Ring_Memory_Bytes(void) const;
		std::size_t Ring_Video_Count(void) const;

	private:
		struct Impl;
		std::unique_ptr<Impl> Data;
};

// Pass-through faststart MP4 remuxer: writes a RingSnapshot straight into an MP4 file
// via IMFSinkWriter without re-encoding video or audio, enforces faststart (moov before mdat),
// tracks .mp4.part ownership in .opents_active_part, and renames atomically.
bool Remux_Snapshot_To_Mp4(RingSnapshot const & snapshot, RingRemuxConfig const & config, std::string * out_error = nullptr, bool * out_low_disk = nullptr);

}	// namespace ClipRing
